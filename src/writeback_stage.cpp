/**
 * Name: Philip Marino
 * Date: November 20, 2026
 * Synopsis: The writeback stage. Commits an instruction's result to its
 *           destination register on the falling edge, and reads or writes
 *           a control register when the instruction is one of the CSR
 *           instructions.
 *
 *           A system call is noticed on the rising edge but not run
 *           there. Several HARTs can reach writeback in the same clock,
 *           and a call that prints a character or starts another HART
 *           has to happen in a fixed order for the machine to produce
 *           the same output twice. So the call waits until the machine
 *           services every HART in turn.
 */

#pragma once

#include "decode.cpp"
#include "instruction.cpp"
#include "machine.cpp"

#include <cstdint>
#include <cstdio>
#include <mutex>

// the ABI registers a system call uses. a0 lives in machine.cpp, since
// starting a HART writes it there too
const uint32_t REGISTER_A1 = 11;
const uint32_t REGISTER_A2 = 12;
const uint32_t REGISTER_A7 = 17;

// system call numbers
const uint32_t SYS_EXIT = 0x00;
const uint32_t SYS_PUTCHAR = 0x10;
const uint32_t SYS_GETCHAR = 0x11;
const uint32_t SYS_START_HART = 0x20;
const uint32_t SYS_STOP_HART = 0x21;
const uint32_t SYS_HART_STATUS = 0x22;

// what a system call nobody recognizes returns
const uint32_t SYSCALL_UNKNOWN = 0xDEADBEEF;

class WritebackStage
{
public:
    WritebackStage(Machine &owner, uint32_t id)
        : machine(owner),
          hart_index(id),
          held(),
          handled_here(false),
          syscall_waiting(false)
    {
    }

    /*
     * Rising edge. Picks up what the memory stage handed over.
     *
     * A CSR instruction is done here, since it only touches this HART's
     * own registers. A system call is only noted, and runs later when
     * the machine works through the HARTs in order.
     */
    void rising(const PipelineLatch &from_memory)
    {
        held = from_memory.read();
        handled_here = false;
        syscall_waiting = false;

        if (opcode_of(held.inst) != OPCODE_SYSTEM)
        {
            return;
        }

        uint32_t funct3 = funct3_of(held.inst);

        if (funct3 == F3_PRIV)
        {
            if (system_imm_of(held.inst) == SYSTEM_ECALL)
            {
                handled_here = true;
                syscall_waiting = true;
            }

            // sfence.vma and anything else privileged does its work
            // elsewhere, so there is nothing to commit for it either
            return;
        }

        handled_here = true;
        run_csr(funct3);
    }

    /*
     * Runs the system call this HART reached, if it reached one.
     *
     * The machine calls this for one HART at a time in ascending order,
     * so two HARTs printing in the same clock always print in the same
     * order.
     */
    void service_syscall()
    {
        if (!syscall_waiting)
        {
            return;
        }

        syscall_waiting = false;
        run_syscall();
    }

    /*
     * Falling edge. Writes the result to the destination register.
     *
     * Decode reads the register file on the rising edge, so writing here
     * is what keeps a read and a write from landing on the same register
     * at the same time.
     *
     * Every instruction writes, including the ones with no destination.
     * Those have an rd of zero, and x0 discards writes, so it comes to
     * the same thing as not writing at all.
     */
    void falling()
    {
        // a system call and a CSR instruction already wrote whatever
        // they had to write
        if (handled_here)
        {
            return;
        }

        hart().registers().write(held.rd, held.result);
    }

    bool executed_syscall() const
    {
        return handled_here;
    }

    const Instruction &current() const
    {
        return held;
    }

private:
    Machine &machine;
    uint32_t hart_index;

    Instruction held;
    bool handled_here;
    bool syscall_waiting;

    Hart &hart()
    {
        return machine.hart(hart_index);
    }

    uint32_t argument(uint32_t which)
    {
        return hart().registers().read(which);
    }

    // every system call leaves its answer here
    void set_return(uint32_t value)
    {
        hart().registers().write(REGISTER_A0, value);
    }

    /*
     * One of the six CSR instructions. Each one hands the old value of
     * the control register back in rd and then changes it, so the read
     * always happens before the write.
     *
     * The source is a register for the first three and a five bit
     * immediate for the other three, which is why the rs1 field is read
     * two different ways.
     */
    void run_csr(uint32_t funct3)
    {
        uint32_t number = system_imm_of(held.inst);

        bool immediate_form = funct3 == F3_CSRRWI ||
                              funct3 == F3_CSRRSI ||
                              funct3 == F3_CSRRCI;

        uint32_t source_field = rs1_of(held.inst);
        uint32_t source = immediate_form ? source_field : argument(source_field);

        uint32_t old_value = 0;

        // a control register this machine does not have is an illegal
        // instruction, which parks the HART
        if (!hart().control_registers().read(number, old_value))
        {
            hart().park(PARK_ILLEGAL_INSTRUCTION);
            return;
        }

        hart().registers().write(held.rd, old_value);

        uint32_t new_value = old_value;
        bool writing = true;

        if (funct3 == F3_CSRRW || funct3 == F3_CSRRWI)
        {
            new_value = source;
        }
        else if (funct3 == F3_CSRRS || funct3 == F3_CSRRSI)
        {
            new_value = old_value | source;

            // a set with nothing to set is a plain read, and must not
            // touch the register at all
            writing = source_field != 0;
        }
        else
        {
            new_value = old_value & ~source;
            writing = source_field != 0;
        }

        if (!writing)
        {
            return;
        }

        hart().control_registers().write(number, new_value);

        // changing the page table means every translation remembered
        // from the old one is stale
        if (number == CSR_SATP)
        {
            hart().translator().flush_all();
        }
    }

    // picks the handler from the number in a7
    void run_syscall()
    {
        uint32_t number = argument(REGISTER_A7);

        if (number == SYS_EXIT)
        {
            do_exit();
            return;
        }

        if (number == SYS_PUTCHAR)
        {
            do_putchar();
            return;
        }

        if (number == SYS_GETCHAR)
        {
            do_getchar();
            return;
        }

        if (number == SYS_START_HART)
        {
            do_start_hart();
            return;
        }

        if (number == SYS_STOP_HART)
        {
            do_stop_hart();
            return;
        }

        if (number == SYS_HART_STATUS)
        {
            do_hart_status();
            return;
        }

        // anything else is not a system call this machine knows
        set_return(SYSCALL_UNKNOWN);
    }

    // stops the whole machine, not just this HART
    void do_exit()
    {
        machine.halt(static_cast<int32_t>(argument(REGISTER_A0)));
    }

    // writes the low byte of a0 wherever output goes
    void do_putchar()
    {
        uint32_t value = argument(REGISTER_A0);
        int character = static_cast<int>(value & 0xFF);

        {
            std::lock_guard<std::mutex> guard(machine.io_lock());
            std::fputc(character, machine.output_file());
        }

        set_return(0);
    }

    // reads one character, or -1 when there is none. this does not wait
    void do_getchar()
    {
        int character = 0;

        {
            std::lock_guard<std::mutex> guard(machine.io_lock());
            character = std::fgetc(stdin);
        }

        if (character == EOF)
        {
            set_return(0xFFFFFFFF);
            return;
        }

        set_return(static_cast<uint32_t>(character));
    }

    /*
     * Wakes another HART at a given PC with a given satp and argument.
     *
     * What it asks for is applied at the end of the clock rather than
     * here, since the target has stages of its own partway through.
     */
    void do_start_hart()
    {
        uint32_t requested = argument(REGISTER_A0);

        // a HART id arrives in a register, so a program asking for a
        // negative one shows up here as a very large number. reading it
        // as signed is what catches that
        int32_t as_signed = static_cast<int32_t>(requested);

        if (as_signed < 0)
        {
            set_return(0);
            return;
        }

        // there is no HART with that number
        if (requested >= machine.hart_count())
        {
            set_return(0);
            return;
        }

        // a HART that is already going is left alone
        if (!machine.hart(requested).is_parked())
        {
            set_return(0);
            return;
        }

        uint32_t satp_value = argument(REGISTER_A1);
        uint32_t entry_pc = argument(REGISTER_A2);
        uint32_t opaque = argument(REGISTER_A3);

        machine.hart(requested).request_start(entry_pc, satp_value, opaque);

        set_return(1);
    }

    // parks the HART that called it. a HART may stop itself
    void do_stop_hart()
    {
        hart().park(PARK_STOP_HART);
        set_return(0);
    }

    // reports what a HART is doing, or that it does not exist
    void do_hart_status()
    {
        uint32_t target = argument(REGISTER_A0);

        if (target >= machine.hart_count())
        {
            set_return(0xFFFFFFFF);
            return;
        }

        set_return(static_cast<uint32_t>(machine.hart(target).park_reason()));
    }
};