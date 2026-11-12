/**
 * Name: Philip Marino
 * Date: October 14, 2026
 * Synopsis: The branch target buffer for a HART. Each entry
 *  stores the branch PC and the last two taken/not taken results using 2 bits.
 *  New results shift in from the right. If a PC isn't found, it uses
 *  the default from -bpD. If table is empty prediction is disabled.
 */

#pragma once

#include <vector>
#include <cstdint>

class BranchPredictor
{
public:
    BranchPredictor(uint32_t rows, uint8_t default_history)
        : table(rows),
          initial(default_history & HISTORY_MASK)
    {
    }

    // -bp 0 means no table at all, so prediction is turned off
    bool is_enabled() const
    {
        return table.size() > 0;
    }

    uint32_t row_count() const
    {
        return static_cast<uint32_t>(table.size());
    }

    // looks up the 2-bit history for a branch pc.
    // pc not in the table reads back the -bpd default
    uint8_t predict(uint32_t pc) const
    {
        if (!is_enabled())
        {
            return initial;
        }

        uint32_t index = row_for(pc);
        if (!table[index].valid || table[index].pc != pc)
        {
            return initial;
        }

        return table[index].history;
    }

    // records whether a branch was taken
    // if the row holds a different pc, that entry is replaced with this pc
    void update(uint32_t pc, bool taken)
    {
        if (!is_enabled())
        {
            return;
        }

        uint32_t index = row_for(pc);

        // a row holding some other branch gets handed over to this one
        if (!table[index].valid || table[index].pc != pc)
        {
            table[index].valid = true;
            table[index].pc = pc;
            table[index].history = initial;
        }

        table[index].history = shift_in(table[index].history, taken);
    }

    // upper of the two bits says whether the branch is predicted taken or not taken
    // 10 and 11 are taken while 00 and 01 are not taken
    bool predicts_taken(uint32_t pc) const
    {
        // with no table every branch is predicted not taken
        if (!is_enabled())
        {
            return false;
        }
        return (predict(pc) >> 1) != 0;
    }

private:
    // two bits of history so stored value runs 0 through 3
    static const uint8_t HISTORY_MASK = 0x3;

    struct Row
    {
        bool valid;      // false until some branch claims this row
        uint32_t pc;     // the branch instruction's address
        uint8_t history; // the 2-bit shift register

        Row()
            : valid(false),
              pc(0),
              history(0)
        {
        }
    };

    std::vector<Row> table;
    uint8_t initial;

    // shifts an outcome into the 2 bit register and drops the bit that
    // falls off the top.
    // Taken shifts in a 1, not taken shifts in a 0
    static uint8_t shift_in(uint8_t history, bool taken)
    {
        uint8_t outcome = static_cast<uint8_t>(taken);
        return static_cast<uint8_t>(((history << 1) | outcome) & HISTORY_MASK);
    }

    // picks the row a PC belongs to
    uint32_t row_for(uint32_t pc) const
    {
        return (pc >> 2) % static_cast<uint32_t>(table.size());
    }
};