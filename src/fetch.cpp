/**
 * Name: Philip Marino
 * Date: October 14, 2026
 * Synopsis: The fetch stage. On the rising edge it reads the four bytes
 *           sitting at the HART's program counter and assembles them into
 *           a 32-bit instruction word. On the falling edge it writes that
 *           word into the latch feeding the decode stage and steps the
 *           program counter forward by one instruction. The stage also
 *           owns this HART's branch target buffer.
 */

#pragma once

#include "branch_predictor.cpp"
#include "instruction.cpp"
#include "machine.cpp"

#include <cstdint>

// every RV32IMA instruction is four bytes
const uint32_t INSTRUCTION_BYTES = 4;

class Fetch
{
public:
    Fetch(Hart &owner, uint32_t bp_rows, uint8_t bp_default)
        : hart(owner),
          predictor(bp_rows, bp_default),
          fetched(NOP_INSTRUCTION),
          fetched_pc(0),
          faulted(false)
    {
    }

    // Rising edge, reads the instruction at the pc
    // read goes through the memory interface which assembles
    // the four bytes into little endia
    void rising()
    {
        uint32_t pc = hart.program_counter();
        uint32_t word = 0;

        fetched_pc = pc; // address is held onto because decode will need it

        // refused read leave a NOP in place of instruction
        if (!hart.memory().read(pc, INSTRUCTION_BYTES, word))
        {
            fetched = NOP_INSTRUCTION;
            faulted = true;
            return;
        }

        fetched = word;
        faulted = false;
    }

    // Falling edge hands the instruction to the decode stage
    // and steps pc forward
    void falling(PipelineLatch &to_decode)
    {
        Instruction out;
        out.inst = fetched;
        out.pc = fetched_pc;

        to_decode.write(out);

        hart.advance_program_counter();
    }

    // true when the last rising edge could not read an instruction
    bool had_fault() const
    {
        return faulted;
    }

    // the instruction word the last rising edge read
    uint32_t last_instruction() const
    {
        return fetched;
    }

    BranchPredictor &branch_predictor()
    {
        return predictor;
    }

private:
    Hart &hart;
    BranchPredictor predictor;

    // what the rising edge read, held until the falling edge writes it out
    uint32_t fetched;
    uint32_t fetched_pc;
    bool faulted;
};