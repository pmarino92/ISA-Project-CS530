/**
 * Name: Philip Marino
 * Date: November 13, 2026
 * Synopsis: One HART's pipeline. Owns the five stages and the four
 *           latches between them, runs the clock, and handles stalls and
 *           branch redirects.
 */

#pragma once

#include "decode.cpp"
#include "execute.cpp"
#include "fetch.cpp"
#include "instruction.cpp"
#include "machine.cpp"
#include "memory_stage.cpp"
#include "writeback_stage.cpp"

#include <cstdint>

class Pipeline
{
public:
    Pipeline(Hart &owner, const MachineConfig &config)
        : hart(owner),
          if_id(),
          id_ex(),
          ex_mem(),
          mem_wb(),
          fetch(owner, config.bp_rows, static_cast<uint8_t>(config.bp_default)),
          decode(owner, config.rv32m_enabled, config.rv32a_enabled, id_ex),
          execute(owner, ex_mem, mem_wb),
          memory_stage(owner),
          writeback(owner),
          stalled(false),
          waiting(false),
          squashed(false),
          redirected_to(0)
    {
    }

    // one clock: everything reads, then everything writes, then the
    // latches swap
    void tick()
    {
        rising_edge();
        falling_edge();
        swap_latches();
    }

    bool was_stalled() const
    {
        return stalled;
    }

    // true when memory could not finish in one tick
    bool was_waiting_on_memory() const
    {
        return waiting;
    }

    bool was_squashed() const
    {
        return squashed;
    }

    const PipelineLatch &fetch_latch() const
    {
        return if_id;
    }

    const PipelineLatch &decode_latch() const
    {
        return id_ex;
    }

    const PipelineLatch &execute_latch() const
    {
        return ex_mem;
    }

    const PipelineLatch &memory_latch() const
    {
        return mem_wb;
    }

    const Fetch &fetch_stage() const
    {
        return fetch;
    }

    const Decode &decode_stage() const
    {
        return decode;
    }

    const Execute &execute_stage() const
    {
        return execute;
    }

    const MemoryStage &memory_access_stage() const
    {
        return memory_stage;
    }

private:
    Hart &hart;

    // declared before the stages, since the stages take references to them
    PipelineLatch if_id;
    PipelineLatch id_ex;
    PipelineLatch ex_mem;
    PipelineLatch mem_wb;

    Fetch fetch;
    Decode decode;
    Execute execute;
    MemoryStage memory_stage;
    WritebackStage writeback;

    bool stalled;
    bool waiting;
    bool squashed;
    uint32_t redirected_to;

    void rising_edge()
    {
        memory_stage.rising(ex_mem);

        // memory holding on freezes everything behind it, so the stages
        // ahead of it are left alone this clock
        waiting = memory_stage.busy();

        if (waiting)
        {
            writeback.rising(mem_wb);

            stalled = false;
            squashed = false;
            return;
        }

        fetch.rising();
        decode.rising(if_id);
        execute.rising(id_ex);
        writeback.rising(mem_wb);

        stalled = decode.needs_stall();
        squashed = check_misprediction();
    }

    // compares what execute found against where fetch actually went
    bool check_misprediction()
    {
        const Instruction &in_execute = execute.current();
        const BranchOutcome &outcome = execute.branch_outcome();

        if (!outcome.is_branch)
        {
            return false;
        }

        uint32_t opcode = opcode_of(in_execute.inst);

        // JALR gets its target from a register, which fetch never has, so
        // it always redirects
        if (opcode == OPCODE_JALR)
        {
            redirected_to = outcome.target;
            return true;
        }

        if (outcome.taken)
        {
            // fetch already jumped, so there is nothing to fix
            if (in_execute.predicted_taken)
            {
                return false;
            }

            redirected_to = outcome.target;
            return true;
        }

        // an untaken one only misses if fetch guessed taken
        if (in_execute.predicted_taken)
        {
            redirected_to = in_execute.pc + INSTRUCTION_BYTES;
            return true;
        }

        return false;
    }

    // a squash beats a stall, since a stalled instruction from the wrong
    // path is going away anyway
    void falling_edge()
    {
        // nothing ahead of memory moves while it is still working
        if (waiting)
        {
            falling_edge_waiting();
            return;
        }

        update_predictor();

        if (squashed)
        {
            falling_edge_squashed();
            return;
        }

        if (stalled)
        {
            falling_edge_stalled();
            return;
        }

        fetch.falling(if_id);
        decode.falling(id_ex);
        execute.falling(ex_mem);
        memory_stage.falling(mem_wb);
        writeback.falling();
    }

    // memory is still working, so the front end holds everything it has
    // and a NOP goes to writeback so the back end keeps draining
    void falling_edge_waiting()
    {
        fetch.falling_frozen();
        memory_stage.falling(mem_wb);
        writeback.falling();
    }

    // fetch and decode hold still, and a NOP goes downstream so the rest
    // keeps draining
    void falling_edge_stalled()
    {
        fetch.falling_frozen();
        decode.falling_bubble(id_ex);

        execute.falling(ex_mem);
        memory_stage.falling(mem_wb);
        writeback.falling();
    }

    // throw away what fetch and decode were holding and start over at the
    // real target
    void falling_edge_squashed()
    {
        Instruction bubble;
        if_id.write(bubble);
        id_ex.write(bubble);

        execute.falling(ex_mem);
        memory_stage.falling(mem_wb);
        writeback.falling();

        hart.set_program_counter(redirected_to);
    }

    // runs on every branch, not just the mispredicted ones
    void update_predictor()
    {
        const Instruction &in_execute = execute.current();
        const BranchOutcome &outcome = execute.branch_outcome();

        if (!outcome.is_branch)
        {
            return;
        }

        // a jump always goes, so there is nothing to learn
        if (opcode_of(in_execute.inst) != OPCODE_BRANCH)
        {
            return;
        }

        fetch.branch_predictor().update(in_execute.pc, outcome.taken);
    }

    void swap_latches()
    {
        if_id.swap();
        id_ex.swap();
        ex_mem.swap();
        mem_wb.swap();
    }
};