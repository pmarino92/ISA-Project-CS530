/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: The memory stage. Only loads, stores, and atomics do anything
 *           here; everything else passes through.
 */

#pragma once

#include "decode.cpp"
#include "instruction.cpp"
#include "machine.cpp"
#include "util.cpp"

#include <cstdint>

class MemoryStage
{
public:
    MemoryStage(Hart &owner)
        : hart(owner),
          held(),
          remaining(0),
          started(false),
          faulted(false)
    {
    }

    // rising edge. starts an access if there is one, or counts down an
    // access already in progress
    void rising(const PipelineLatch &from_execute)
    {
        // an access already underway keeps the same instruction until it
        // finishes, so nothing new is picked up
        if (remaining > 0)
        {
            remaining -= 1;
            return;
        }

        if (started)
        {
            // the access finished last clock, so the stage is free again
            started = false;
        }

        held = from_execute.read();
        faulted = false;

        uint32_t opcode = opcode_of(held.inst);

        if (opcode == OPCODE_AMO)
        {
            run_atomic();
            return;
        }

        if (is_sfence(held.inst))
        {
            run_sfence();
            return;
        }

        if (held.memop == MEMOP_NONE)
        {
            return;
        }

        if ((held.memop & MEMOP_STORE) != 0)
        {
            run_store();
            return;
        }

        run_load();
    }

    // falling edge. hands it to writeback once the access is done
    void falling(PipelineLatch &to_writeback)
    {
        if (busy())
        {
            Instruction bubble;
            to_writeback.write(bubble);
            return;
        }

        to_writeback.write(held);
    }

    // sends a NOP downstream instead of what it held
    void falling_bubble(PipelineLatch &to_writeback)
    {
        Instruction bubble;
        to_writeback.write(bubble);
    }

    // true while an access still has cycles left to run
    bool busy() const
    {
        return remaining > 0;
    }

    // true when the last access could not be made
    bool had_fault() const
    {
        return faulted;
    }

    const Instruction &current() const
    {
        return held;
    }

private:
    Hart &hart;
    Instruction held;

    // cycles left before the access finishes
    uint32_t remaining;
    bool started;
    bool faulted;

    // how many bytes an access touches, from the low two bits of memop
    static uint32_t access_width(uint8_t memop)
    {
        uint8_t size = memop & 0x3;

        if (size == MEMOP_BYTE)
        {
            return 1;
        }

        if (size == MEMOP_HALFWORD)
        {
            return 2;
        }

        return 4;
    }

    // an access costs at least one cycle, and the rest is the stall
    void charge(uint32_t latency)
    {
        started = true;

        if (latency <= 1)
        {
            remaining = 0;
            return;
        }

        remaining = latency - 1;
    }

    // parks the HART for whatever went wrong
    void fail(SeamResult result, AccessKind kind)
    {
        faulted = true;
        remaining = 0;

        if (result == SEAM_ACCESS_FAULT)
        {
            hart.park(PARK_ACCESS_FAULT);
            return;
        }

        if (kind == ACCESS_STORE)
        {
            hart.park(PARK_STORE_PAGE_FAULT);
            return;
        }

        hart.park(PARK_LOAD_PAGE_FAULT);
    }

    // writes the store value to the address the ALU computed
    void run_store()
    {
        uint32_t width = access_width(held.memop);
        uint32_t latency = 0;

        SeamResult result = hart.memory_seam().write(held.result, width,
                                                     ACCESS_STORE, held.disp, latency);

        if (result != SEAM_OK)
        {
            fail(result, ACCESS_STORE);
            return;
        }

        charge(latency);
    }

    // reads from the address and puts what it found into result
    void run_load()
    {
        uint32_t width = access_width(held.memop);
        uint32_t value = 0;
        uint32_t latency = 0;

        SeamResult result = hart.memory_seam().read(held.result, width,
                                                    ACCESS_LOAD, value, latency);

        if (result != SEAM_OK)
        {
            fail(result, ACCESS_LOAD);
            return;
        }

        held.result = extend(value, width, funct3_of(held.inst));
        charge(latency);
    }

    static bool is_sfence(uint32_t inst)
    {
        return opcode_of(inst) == OPCODE_SYSTEM && funct3_of(inst) == F3_PRIV &&
               funct7_of(inst) == F7_SFENCE_VMA;
    }

    // SFENCE.VMA throws out remembered translations. with rs1 as x0 it
    // means every address, otherwise just the one in rs1. there are no
    // address space IDs here, so rs2 changes nothing
    void run_sfence()
    {
        if (rs1_of(held.inst) == 0)
        {
            hart.translator().flush_all();
            return;
        }

        hart.translator().flush_address(held.left);
    }

    // lb and lh sign extend, lbu and lhu fill with zeros, and lw is
    // already a full word
    static uint32_t extend(uint32_t value, uint32_t width, uint32_t funct3)
    {
        if (width == 4)
        {
            return value;
        }

        bool is_unsigned = funct3 == F3_BYTE_UNSIGNED || funct3 == F3_HALF_UNSIGNED;

        if (is_unsigned)
        {
            return value;
        }

        if (width == 1)
        {
            return sign_extend(value, 7);
        }

        return sign_extend(value, 15);
    }

    // an atomic reads a word, works on it, and writes the answer back.
    // the old value is what the instruction returns
    void run_atomic()
    {
        uint32_t address = held.result;
        uint32_t operand = held.disp;
        uint32_t funct5 = funct5_of(held.inst);

        uint32_t old_value = 0;
        uint32_t read_latency = 0;

        SeamResult read_result = hart.memory_seam().read(address, 4, ACCESS_STORE,
                                                         old_value, read_latency);

        if (read_result != SEAM_OK)
        {
            fail(read_result, ACCESS_STORE);
            return;
        }

        // a load reserved just reads, and leaves the reservation for a
        // later store conditional
        if (funct5 == F5_LR)
        {
            held.result = old_value;
            charge(read_latency);
            return;
        }

        uint32_t to_write = operand;

        // a store conditional writes its operand, and everything else
        // works on what was already there
        if (funct5 != F5_SC)
        {
            to_write = atomic_result(funct5, old_value, operand);
        }

        uint32_t write_latency = 0;
        SeamResult write_result = hart.memory_seam().write(address, 4, ACCESS_STORE,
                                                           to_write, write_latency);

        if (write_result != SEAM_OK)
        {
            fail(write_result, ACCESS_STORE);
            return;
        }

        // a store conditional reports whether it worked. with nothing
        // able to break the reservation yet it always does
        if (funct5 == F5_SC)
        {
            held.result = 0;
        }
        else
        {
            held.result = old_value;
        }

        charge(read_latency + write_latency);
    }

    // what an atomic writes back, from the operation in funct5
    static uint32_t atomic_result(uint32_t funct5, uint32_t old_value, uint32_t operand)
    {
        if (funct5 == F5_AMOSWAP)
        {
            return operand;
        }

        if (funct5 == F5_AMOADD)
        {
            return old_value + operand;
        }

        if (funct5 == F5_AMOXOR)
        {
            return old_value ^ operand;
        }

        if (funct5 == F5_AMOAND)
        {
            return old_value & operand;
        }

        if (funct5 == F5_AMOOR)
        {
            return old_value | operand;
        }

        if (funct5 == F5_AMOMIN)
        {
            int32_t a = static_cast<int32_t>(old_value);
            int32_t b = static_cast<int32_t>(operand);
            return (a < b) ? old_value : operand;
        }

        if (funct5 == F5_AMOMAX)
        {
            int32_t a = static_cast<int32_t>(old_value);
            int32_t b = static_cast<int32_t>(operand);
            return (a > b) ? old_value : operand;
        }

        if (funct5 == F5_AMOMINU)
        {
            return (old_value < operand) ? old_value : operand;
        }

        // AMOMAXU
        return (old_value > operand) ? old_value : operand;
    }
};