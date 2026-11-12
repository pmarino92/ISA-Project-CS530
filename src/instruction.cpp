/**
 * Name: Philip Marino
 * Date: October 12, 2026
 * Synopsis: The per-instruction structure that moves between pipeline
 *           stages. Each stage fills in more of it as the instruction
 *           works its way down the pipeline; fetch only sets inst. The
 *           PipelineLatch below keeps two copies of it, since a stage
 *           reads the current one on the rising edge and writes the next
 *           one on the falling edge.
 */

#pragma once

#include <cstdint>

// operations the ALU can perform
enum AluOp
{
    ALU_ADD,           // signed addition
    ALU_SUB,           // signed subtraction, or comparison for BRANCH
    ALU_MUL,           // signed multiplication
    ALU_DIV,           // signed division
    ALU_DIVU,          // unsigned division
    ALU_REM,           // signed remainder
    ALU_REMU,          // unsigned remainder
    ALU_LEFT_SHIFT,    // logical left shift
    ALU_RIGHT_SHIFT_A, // arithmetic right shift
    ALU_RIGHT_SHIFT_L, // logical right shift
    ALU_OR,            // bitwise inclusive OR
    ALU_XOR,           // bitwise exclusive OR
    ALU_AND            // bitwise AND
};

/*
 * Below, memop says whether the instruction touches memory and how much.
 * 0 is no memory operation. Otherwise the upper bit picks load or store
 * and the low two bits pick the size.
 */
const uint8_t MEMOP_NONE = 0x0;

const uint8_t MEMOP_LOAD = 0x0;
const uint8_t MEMOP_STORE = 0x4;

const uint8_t MEMOP_BYTE = 0x1;
const uint8_t MEMOP_HALFWORD = 0x2;
const uint8_t MEMOP_WORD = 0x3;

// A NOP is addi x0, x0, 0
const uint32_t NOP_INSTRUCTION = 0x00000013;

/*
 * One instruction's worth of pipeline state. Fetch fills in inst; the
 * later stages fill in the rest as they are built.
 */
struct Instruction
{
    uint32_t inst; // the four-byte instruction word
    uint32_t pc;
    uint32_t left;        // left operand into the ALU
    uint32_t right;       // right operand into the ALU
    uint32_t result;      // output of the ALU
    uint32_t disp;        // branch/jump displacement, or the value a store writes
    uint8_t rd;           // destination register index
    uint8_t memop;        // no memory op, or a load or store of a given size
    uint8_t aluop;        // which ALU operation to run, from enum AluOp above
    bool predicted_taken; // what fetch guessed so execute can check it

    Instruction()
        : inst(NOP_INSTRUCTION),
          pc(0),
          left(0),
          right(0),
          result(0),
          disp(0),
          rd(0),
          memop(MEMOP_NONE),
          aluop(ALU_ADD),
          predicted_taken(false)
    {
    }
};

/*
 * The register sitting between two pipeline stages.
 *
 * Holds two copies of the instruction. A stage reads the current copy on
 * the rising edge and writes the next copy on the falling edge, so no two
 * stages ever touch the same copy in the same phase. The copies trade
 * places at the end of the clock.
 */
class PipelineLatch
{
public:
    PipelineLatch()
        : current(),
          next()
    {
    }

    // what a stage reads during the rising edge
    const Instruction &read() const
    {
        return current;
    }

    // what a stage writes during the falling edge
    void write(const Instruction &value)
    {
        next = value;
    }

    // called once at the end of the clock, after both phases are done
    void swap()
    {
        current = next;
    }

private:
    Instruction current;
    Instruction next;
};