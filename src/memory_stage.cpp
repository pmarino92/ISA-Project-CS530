/**
 * Name: Philip Marino
 * Date: November 5, 2026
 * Synopsis: The memory stage. For now it passes its instruction along unchanged, so
 *           the EX/MEM and MEM/WB latches hold real instructions for
 *           forwarding to read.
 */

#pragma once

#include "instruction.cpp"
#include "machine.cpp"

#include <cstdint>

class MemoryStage
{
public:
    MemoryStage(Hart &owner)
        : held()
    {
        (void)owner;
    }

    // rising edge. picks up whatever execute handed over
    void rising(const PipelineLatch &from_execute)
    {
        held = from_execute.read();
    }

    // falling edge. hands it to writeback
    void falling(PipelineLatch &to_writeback)
    {
        to_writeback.write(held);
    }

    // writes a bubble downstream instead of what it held
    void falling_bubble(PipelineLatch &to_writeback)
    {
        Instruction bubble;
        to_writeback.write(bubble);
    }

    const Instruction &current() const
    {
        return held;
    }

private:
    // Hart &hart;
    Instruction held;
};