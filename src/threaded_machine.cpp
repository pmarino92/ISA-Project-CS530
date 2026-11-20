/**
 * Name: Philip Marino
 * Date: November 20, 2026
 * Synopsis: Runs the machine with every pipeline stage on its own
 *           thread. With five stages per HART there are five threads per
 *           HART, and they all meet at a barrier twice a clock: once
 *           when every rising edge has finished and once when every
 *           falling edge has.
 */

#pragma once

#include "machine.cpp"
#include "pipeline.cpp"

#include <atomic>
#include <barrier>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

// how many clocks to keep running after the last HART parks, so
// anything still in a pipeline finishes
const uint32_t DRAIN_CLOCKS = 8;

class ThreadedMachine
{
public:
    ThreadedMachine(Machine &owner, const MachineConfig &config)
        : machine(owner),
          pipelines(),
          threads(),
          stopping(false),
          clocks(0),
          draining(0),
          rising_gate(party_size(owner), AfterRising{this}),
          falling_gate(party_size(owner), AfterFalling{this})
    {
        pipelines.reserve(machine.hart_count());

        for (uint32_t i = 0; i < machine.hart_count(); i += 1)
        {
            pipelines.push_back(std::unique_ptr<Pipeline>(
                new Pipeline(machine, i, config)));
        }
    }

    /*
     * Starts every stage thread and waits for them all to finish.
     *
     * A thread only ever leaves its loop right after the falling
     * barrier, which every thread reaches together, so they all leave
     * on the same clock and none is left waiting on a barrier nobody
     * else will reach.
     */
    void run()
    {
        threads.reserve(machine.hart_count() * STAGE_COUNT);

        for (uint32_t hart = 0; hart < machine.hart_count(); hart += 1)
        {
            for (uint32_t stage = 0; stage < STAGE_COUNT; stage += 1)
            {
                threads.push_back(std::thread(&ThreadedMachine::stage_loop,
                                              this, hart, stage));
            }
        }

        for (uint32_t i = 0; i < threads.size(); i += 1)
        {
            threads[i].join();
        }

        threads.clear();
    }

    uint64_t clock_count() const
    {
        return clocks;
    }

    // how many threads the machine runs, which is five per HART whether
    // a HART is running or dormant
    uint32_t thread_count() const
    {
        return machine.hart_count() * STAGE_COUNT;
    }

private:
    Machine &machine;
    std::vector<std::unique_ptr<Pipeline>> pipelines;
    std::vector<std::thread> threads;

    std::atomic<bool> stopping;

    uint64_t clocks;
    uint32_t draining;

    // the barrier runs one of these once every thread has arrived, with
    // all of them still held, so whatever it does is on its own
    struct AfterRising
    {
        ThreadedMachine *owner;

        void operator()() noexcept
        {
            owner->after_rising();
        }
    };

    struct AfterFalling
    {
        ThreadedMachine *owner;

        void operator()() noexcept
        {
            owner->after_falling();
        }
    };

    std::barrier<AfterRising> rising_gate;
    std::barrier<AfterFalling> falling_gate;

    static std::ptrdiff_t party_size(const Machine &owner)
    {
        return static_cast<std::ptrdiff_t>(owner.hart_count() * STAGE_COUNT);
    }

    /*
     * What one stage thread does. A dormant HART's threads run this
     * too, since the stages themselves know to do nothing, and that
     * keeps the number of threads meeting the barrier the same no
     * matter what any HART is doing.
     */
    void stage_loop(uint32_t hart, uint32_t stage)
    {
        while (true)
        {
            pipelines[hart]->rising_stage(stage);
            rising_gate.arrive_and_wait();

            pipelines[hart]->falling_stage(stage);
            falling_gate.arrive_and_wait();

            // every thread checks this at the same point, having been
            // let go by the same barrier, so either all of them leave
            // or none of them do
            if (stopping.load())
            {
                return;
            }
        }
    }

    /*
     * Every rising edge has finished. System calls run here, one HART
     * at a time in ascending order, and then each pipeline works out
     * what its falling edge is allowed to do.
     */
    void after_rising() noexcept
    {
        for (uint32_t i = 0; i < pipelines.size(); i += 1)
        {
            pipelines[i]->service_side_effects();
        }

        for (uint32_t i = 0; i < pipelines.size(); i += 1)
        {
            pipelines[i]->resolve_control();
        }
    }

    /*
     * Every falling edge has finished. The latches trade places, and
     * the machine decides whether there is anything left to do.
     */
    void after_falling() noexcept
    {
        for (uint32_t i = 0; i < pipelines.size(); i += 1)
        {
            pipelines[i]->end_of_clock();
        }

        clocks += 1;

        // nothing is left to run, but instructions may still be in
        // flight, so give them a few clocks to finish
        if (machine.all_harts_parked())
        {
            draining += 1;

            if (draining >= DRAIN_CLOCKS)
            {
                machine.halt(0);
            }
        }
        else
        {
            draining = 0;
        }

        if (machine.is_halted())
        {
            stopping.store(true);
        }
    }
};