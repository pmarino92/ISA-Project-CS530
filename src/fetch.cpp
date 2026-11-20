/**
 * Name: Philip Marino
 * Date: November 6, 2026
 * Synopsis: The fetch stage. Reads the four bytes at the HART's program
 *           counter on the rising edge, then on the falling edge hands
 *           the instruction to decode and steps the PC. When the branch
 *           predictor says a branch is taken, fetch works out the target
 *           from the immediate and jumps there instead of walking to the
 *           next instruction.
 */

#pragma once

#include "branch_predictor.cpp"
#include "instruction.cpp"
#include "machine.cpp"
#include "util.cpp"

#include <cstdint>

// every RV32IMA instruction is four bytes
const uint32_t INSTRUCTION_BYTES = 4;

// fetch needs these before decode runs, so it has its own copies
const uint32_t FETCH_OPCODE_MASK = 0x7F;
const uint32_t FETCH_OPCODE_BRANCH = 0x63;
const uint32_t FETCH_OPCODE_JAL = 0x6F;

class Fetch
{
public:
    Fetch(Hart &owner, uint32_t bp_rows, uint8_t bp_default)
        : hart(owner),
          predictor(bp_rows, bp_default),
          fetched(NOP_INSTRUCTION),
          fetched_pc(0),
          guessed_taken(false),
          next_pc(0),
          faulted(false)
    {
    }

    // reads the instruction at the pc and works out where to go next
    // reads the instruction at the pc and works out where to go next
    void rising()
    {
        uint32_t pc = hart.program_counter();

        fetched_pc = pc;
        guessed_taken = false;
        next_pc = pc;
        faulted = false;

        // a dormant HART reads nothing and its PC does not move. it just
        // feeds NOPs into the pipeline until something starts it again
        if (hart.is_parked())
        {
            fetched = NOP_INSTRUCTION;
            return;
        }

        next_pc = pc + INSTRUCTION_BYTES;

        uint32_t word = 0;

        // a refused read leaves a NOP in place of the instruction
        if (!hart.memory().read(pc, INSTRUCTION_BYTES, word))
        {
            fetched = NOP_INSTRUCTION;
            faulted = true;
            return;
        }

        fetched = word;

        choose_next_pc(word, pc);
    }

    // hands the instruction to decode and moves the pc
    void falling(PipelineLatch &to_decode)
    {
        Instruction out;
        out.inst = fetched;
        out.pc = fetched_pc;
        out.predicted_taken = guessed_taken;

        to_decode.write(out);

        hart.set_program_counter(next_pc);
    }

    // stalled, so the pc stays put and the latch is left alone
    void falling_frozen()
    {
    }

    // sends a NOP downstream instead of what it fetched
    void falling_bubble(PipelineLatch &to_decode)
    {
        Instruction bubble;
        to_decode.write(bubble);

        hart.set_program_counter(next_pc);
    }

    bool had_fault() const
    {
        return faulted;
    }

    uint32_t last_instruction() const
    {
        return fetched;
    }

    // true when fetch guessed the last branch it saw would be taken
    bool predicted_taken() const
    {
        return guessed_taken;
    }

    BranchPredictor &branch_predictor()
    {
        return predictor;
    }

    const BranchPredictor &branch_predictor_view() const
    {
        return predictor;
    }

private:
    Hart &hart;
    BranchPredictor predictor;

    uint32_t fetched;
    uint32_t fetched_pc;
    bool guessed_taken;
    uint32_t next_pc;
    bool faulted;

    // decides where the pc goes next. a jump always goes, and a branch
    // goes when the predictor says so
    void choose_next_pc(uint32_t word, uint32_t pc)
    {
        uint32_t opcode = word & FETCH_OPCODE_MASK;

        if (opcode == FETCH_OPCODE_JAL)
        {
            guessed_taken = true;
            next_pc = pc + jump_offset(word);
            return;
        }

        if (opcode != FETCH_OPCODE_BRANCH)
        {
            return;
        }

        if (!predictor.predicts_taken(pc))
        {
            return;
        }

        guessed_taken = true;
        next_pc = pc + branch_offset(word);
    }

    // the B type immediate, scattered across the word
    static uint32_t branch_offset(uint32_t word)
    {
        uint32_t bit12 = (word >> 31) & 0x1;
        uint32_t bits10_5 = (word >> 25) & 0x3F;
        uint32_t bits4_1 = (word >> 8) & 0xF;
        uint32_t bit11 = (word >> 7) & 0x1;

        uint32_t imm = (bit12 << 12) | (bit11 << 11) | (bits10_5 << 5) | (bits4_1 << 1);

        return sign_extend(imm, 12);
    }

    // the J type immediate, scattered a different way
    static uint32_t jump_offset(uint32_t word)
    {
        uint32_t bit20 = (word >> 31) & 0x1;
        uint32_t bits19_12 = (word >> 12) & 0xFF;
        uint32_t bit11 = (word >> 20) & 0x1;
        uint32_t bits10_1 = (word >> 21) & 0x3FF;

        uint32_t imm = (bit20 << 20) | (bits19_12 << 12) | (bit11 << 11) | (bits10_1 << 1);

        return sign_extend(imm, 20);
    }
};