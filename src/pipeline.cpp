/**
 * Name: Philip Marino
 * Date: November 20, 2026
 * Synopsis: One HART's pipeline. Owns the five stages and the four
 *           latches between them, and handles stalls and branch
 *           redirects.
 *
 *           A clock is split into pieces a stage at a time, so the
 *           stages can either be run one after another on a single
 *           thread or each on a thread of its own meeting at a barrier.
 *           Both orders come out the same, since every stage reads on
 *           the rising edge and writes on the falling edge.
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

// which stage a thread is running
const uint32_t STAGE_FETCH = 0;
const uint32_t STAGE_DECODE = 1;
const uint32_t STAGE_EXECUTE = 2;
const uint32_t STAGE_MEMORY = 3;
const uint32_t STAGE_WRITEBACK = 4;
const uint32_t STAGE_COUNT = 5;

class Pipeline
{
public:
    Pipeline(Machine &owner, uint32_t id, const MachineConfig &config)
        : hart(owner.hart(id)),
          if_id(),
          id_ex(),
          ex_mem(),
          mem_wb(),
          fetch(hart, config.bp_rows, static_cast<uint8_t>(config.bp_default)),
          decode(hart, config.rv32m_enabled, config.rv32a_enabled, id_ex),
          execute(hart, ex_mem, mem_wb),
          memory_stage(hart),
          writeback(owner, id),
          stalled(false),
          waiting(false),
          squashed(false),
          redirected_to(0)
    {
    }

    /*
     * One whole clock on this thread. The machine runs the same pieces
     * across threads when it is running them in parallel.
     */
    void tick()
    {
        for (uint32_t stage = 0; stage < STAGE_COUNT; stage += 1)
        {
            rising_stage(stage);
        }

        service_side_effects();
        resolve_control();

        for (uint32_t stage = 0; stage < STAGE_COUNT; stage += 1)
        {
            falling_stage(stage);
        }

        end_of_clock();
    }

    /*
     * Rising edge for one stage. Every stage reads its input latch and
     * works into its own private state, so the five can run at once
     * without seeing each other's results.
     */
    void rising_stage(uint32_t stage)
    {
        if (stage == STAGE_FETCH)
        {
            fetch.rising();
            return;
        }

        if (stage == STAGE_DECODE)
        {
            decode.rising(if_id);
            return;
        }

        if (stage == STAGE_EXECUTE)
        {
            execute.rising(id_ex);
            return;
        }

        if (stage == STAGE_MEMORY)
        {
            memory_stage.rising(ex_mem);
            return;
        }

        writeback.rising(mem_wb);
    }

    /*
     * Runs whatever system call this HART reached. The machine calls
     * this for one HART at a time in ascending order, so the output of
     * two HARTs printing in the same clock is always the same.
     */
    void service_side_effects()
    {
        writeback.service_syscall();
    }

    /*
     * Decides what the falling edge is allowed to do. This needs every
     * stage's rising edge to have finished, so it runs once after they
     * all have.
     */
    void resolve_control()
    {
        waiting = memory_stage.busy();

        // memory holding on freezes everything behind it, and nothing
        // in front of it gets to make a decision this clock
        if (waiting)
        {
            stalled = false;
            squashed = false;
            return;
        }

        stalled = decode.needs_stall();
        squashed = check_misprediction();

        // an instruction the machine does not support parks the HART
        if (decode.had_illegal_instruction())
        {
            hart.park(PARK_ILLEGAL_INSTRUCTION);
        }
    }

    /*
     * Falling edge for one stage. Each stage writes only its own output
     * latch, so again the five can run at once.
     *
     * A squash beats a stall, since an instruction from the wrong path
     * is going away either way.
     */
    void falling_stage(uint32_t stage)
    {
        if (stage == STAGE_FETCH)
        {
            if (squashed)
            {
                Instruction bubble;
                if_id.write(bubble);
                return;
            }

            if (waiting || stalled)
            {
                fetch.falling_frozen();
                return;
            }

            fetch.falling(if_id);
            return;
        }

        if (stage == STAGE_DECODE)
        {
            if (squashed)
            {
                Instruction bubble;
                id_ex.write(bubble);
                return;
            }

            // decode holds what it has, and the latch keeps it
            if (waiting)
            {
                return;
            }

            if (stalled)
            {
                decode.falling_bubble(id_ex);
                return;
            }

            decode.falling(id_ex);
            return;
        }

        if (stage == STAGE_EXECUTE)
        {
            if (waiting)
            {
                return;
            }

            execute.falling(ex_mem);
            return;
        }

        // memory and writeback keep going while the front end waits, so
        // the back of the pipeline drains
        if (stage == STAGE_MEMORY)
        {
            memory_stage.falling(mem_wb);
            return;
        }

        writeback.falling();
    }

    /*
     * The end of a clock. Everything here needs every falling edge to
     * have finished, so it runs once after they all have.
     */
    void end_of_clock()
    {
        update_predictor();

        if (squashed)
        {
            hart.set_program_counter(redirected_to);
        }

        apply_start_request();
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

    // another HART's start_hart lands here rather than when it was
    // asked for, so this HART's own stages never see its PC change
    // partway through a clock. it starts fetching next rising edge
    void apply_start_request()
    {
        if (!hart.has_pending_start())
        {
            return;
        }

        hart.apply_pending_start();

        // whatever was in flight came from before the HART was dormant,
        // so none of it should run
        Instruction bubble;
        if_id.write(bubble);
        id_ex.write(bubble);
    }

    void swap_latches()
    {
        if_id.swap();
        id_ex.swap();
        ex_mem.swap();
        mem_wb.swap();
    }
};