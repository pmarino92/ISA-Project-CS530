/**
 * Name: Philip Marino
 * Date: November 5, 2026
 * Synopsis: The writeback stage. For now it just holds what the
 *           memory stage handed over, so forwarding has something to read
 *           out of the MEM/WB latch.
 */

#pragma once

#include "instruction.cpp"
#include "machine.cpp"

#include <cstdint>

class WritebackStage
{
public:
    WritebackStage(Hart &owner)
        : held()
    {
        (void)owner;
    }

    // rising edge. picks up whatever the memory stage handed over
    void rising(const PipelineLatch &from_memory)
    {
        held = from_memory.read();
    }

    /*
     * Falling edge. The register file is written here rather than on the
     * rising edge, since decode reads it on the rising edge and the two
     * phases are what keep them apart.
     */
    void falling()
    {
        // Part 7 writes the register file here to my understanding
    }

    const Instruction &current() const
    {
        return held;
    }

private:
    Instruction held;
};