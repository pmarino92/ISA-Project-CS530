/**
 * Name: Philip Marino
 * Date: November 5, 2026
 * Synopsis: The execute stage. Runs the ALU operation decode picked and
 *           puts the answer in result. Every add and subtract goes through
 *           one wide 64-bit add so the NZCV flags all come off the same
 *           result. A few instructions share an aluop and are told apart
 *           by funct3: MUL covers the four multiplies, and SUB covers
 *           plain subtraction, the branches, and set-less-than.
 */

#pragma once

#include "decode.cpp"
#include "instruction.cpp"

#include <cstdint>

// the four status flags the ALU produces
struct Flags
{
    bool n; // result is negative
    bool z; // result is zero
    bool c; // carry out of bit 31. for subtract, 1 means no borrow
    bool v; // signed overflow

    Flags()
        : n(false),
          z(false),
          c(false),
          v(false)
    {
    }
};

// a shift only uses five bits since a 32-bit value can shift 0 to 31
uint32_t shift_amount(uint32_t value)
{
    return value & 0x1F;
}

// adds two values in 64 bits so the carry out of bit 31 survives
// then reads all four flags off the result
uint32_t wide_add(uint32_t a, uint32_t b, bool subtracting, Flags &flags)
{

    uint64_t wide = 0;

    if (subtracting)
    {
        wide = static_cast<uint64_t>(a) + static_cast<uint64_t>(~b) + 1;
    }
    else
    {
        wide = static_cast<uint64_t>(a) + static_cast<uint64_t>(b);
    }

    uint32_t r = static_cast<uint32_t>(wide);

    flags.n = ((r >> 31) & 1) != 0;
    flags.z = r == 0;
    flags.c = ((wide >> 32) & 1) != 0;

    // overflow on an add needs both operands the same sign
    // and on a subtract it needs them different
    if (subtracting)
    {
        flags.v = ((((a ^ b) & (a ^ r)) >> 31) & 1) != 0;
    }
    else
    {
        flags.v = (((~(a ^ b) & (a ^ r)) >> 31) & 1) != 0;
    }

    return r;
}

// upper 32 bits of a 64-bit multiply
// which one depends on whether each operand is signed or unsigned
uint32_t multiply_high(uint32_t a, uint32_t b, bool a_signed, bool b_signed)
{
    int64_t wide_a = a_signed ? static_cast<int64_t>(static_cast<int32_t>(a))
                              : static_cast<int64_t>(a);

    int64_t wide_b = b_signed ? static_cast<int64_t>(static_cast<int32_t>(b))
                              : static_cast<int64_t>(b);

    // multiplied as unsigned so it wraps instead of overflowing. the low 64
    // bits come out the same either way
    uint64_t product = static_cast<uint64_t>(wide_a) * static_cast<uint64_t>(wide_b);

    return static_cast<uint32_t>(product >> 32);
}

// signed division
uint32_t divide_signed(uint32_t a, uint32_t b)
{
    if (b == 0)
    {
        return 0xFFFFFFFF;
    }

    int32_t sa = static_cast<int32_t>(a);
    int32_t sb = static_cast<int32_t>(b);

    if (sa == INT32_MIN && sb == -1)
    {
        return a;
    }

    return static_cast<uint32_t>(sa / sb);
}

// unsigned division. dividing by zero gives all ones
uint32_t divide_unsigned(uint32_t a, uint32_t b)
{
    if (b == 0)
    {
        return 0xFFFFFFFF;
    }

    return a / b;
}

// signed remainder. dividing by zero gives the dividend
uint32_t remainder_signed(uint32_t a, uint32_t b)
{
    if (b == 0)
    {
        return a;
    }

    int32_t sa = static_cast<int32_t>(a);
    int32_t sb = static_cast<int32_t>(b);

    if (sa == INT32_MIN && sb == -1)
    {
        return 0;
    }

    return static_cast<uint32_t>(sa % sb);
}

// unsigned remainder. dividing by zero gives back the dividend
uint32_t remainder_unsigned(uint32_t a, uint32_t b)
{
    if (b == 0)
    {
        return a;
    }

    return a % b;
}

// arithmetic right shift copies the sign bit down
uint32_t shift_right_arithmetic(uint32_t value, uint32_t amount)
{
    if (amount == 0)
    {
        return value;
    }

    uint32_t shifted = value >> amount;

    // the sign bit ends up at this index after shifting
    return sign_extend(shifted, 31 - amount);
}

// runs the ALU for one instruction and reports the flags it set
uint32_t alu_execute(const Instruction &in, Flags &flags)
{
    uint32_t a = in.left;
    uint32_t b = in.right;
    uint32_t funct3 = funct3_of(in.inst);
    uint32_t opcode = opcode_of(in.inst);

    flags = Flags();

    if (in.aluop == ALU_ADD)
    {
        return wide_add(a, b, false, flags);
    }

    if (in.aluop == ALU_SUB)
    {
        uint32_t difference = wide_add(a, b, true, flags);

        // SLT and SLTU want the comparison itself rather than the
        // difference, so the condition bit becomes the result
        bool is_slt = (opcode == OPCODE_OP || opcode == OPCODE_OP_IMM) &&
                      (funct3 == F3_SLT || funct3 == F3_SLTU);

        if (is_slt)
        {
            if (funct3 == F3_SLT)
            {
                return (flags.n != flags.v) ? 1u : 0u;
            }

            return (flags.c == false) ? 1u : 0u;
        }

        return difference;
    }

    if (in.aluop == ALU_MUL)
    {
        // all four multiplies share this op, and funct3 says which part of
        // the product the instruction wants
        if (funct3 == F3_MULH)
        {
            return multiply_high(a, b, true, true);
        }

        if (funct3 == F3_MULHSU)
        {
            return multiply_high(a, b, true, false);
        }

        if (funct3 == F3_MULHU)
        {
            return multiply_high(a, b, false, false);
        }

        return a * b;
    }

    if (in.aluop == ALU_DIV)
    {
        return divide_signed(a, b);
    }

    if (in.aluop == ALU_DIVU)
    {
        return divide_unsigned(a, b);
    }

    if (in.aluop == ALU_REM)
    {
        return remainder_signed(a, b);
    }

    if (in.aluop == ALU_REMU)
    {
        return remainder_unsigned(a, b);
    }

    if (in.aluop == ALU_LEFT_SHIFT)
    {
        return a << shift_amount(b);
    }

    if (in.aluop == ALU_RIGHT_SHIFT_L)
    {
        return a >> shift_amount(b);
    }

    if (in.aluop == ALU_RIGHT_SHIFT_A)
    {
        return shift_right_arithmetic(a, shift_amount(b));
    }

    if (in.aluop == ALU_OR)
    {
        return a | b;
    }

    if (in.aluop == ALU_XOR)
    {
        return a ^ b;
    }

    return a & b;
}
// true when an instruction reads rs1
bool reads_rs1(uint32_t inst)
{
    uint32_t opcode = opcode_of(inst);

    // a U type and a J type have no source registers at all, since those
    // bits are part of the immediate
    if (opcode == OPCODE_LUI || opcode == OPCODE_AUIPC || opcode == OPCODE_JAL)
    {
        return false;
    }

    return true;
}

// true when an instruction reads rs2 rather than an immediate
bool reads_rs2(uint32_t inst)
{
    uint32_t opcode = opcode_of(inst);

    return opcode == OPCODE_OP || opcode == OPCODE_BRANCH ||
           opcode == OPCODE_STORE || opcode == OPCODE_AMO;
}

// true when an instruction actually writes a register
bool writes_a_register(const Instruction &in)
{
    if (in.rd == 0)
    {
        return false;
    }

    uint32_t opcode = opcode_of(in.inst);

    // a system instruction's answer does not come from the ALU, so
    // there is nothing here worth forwarding
    if (opcode == OPCODE_SYSTEM)
    {
        return false;
    }

    // branches and stores write nothing, and decode already zeroed their
    // rd, but checking the opcode too costs nothing
    if (opcode == OPCODE_BRANCH || opcode == OPCODE_STORE)
    {
        return false;
    }

    return true;
}

/*
 * What execute worked out about a branch or jump, so the pipeline can tell
 * whether fetch guessed wrong.
 */
struct BranchOutcome
{
    bool is_branch; // true for a branch or jump
    bool taken;
    uint32_t target;

    BranchOutcome()
        : is_branch(false),
          taken(false),
          target(0)
    {
    }
};

class Execute
{
public:
    Execute(Hart &owner, const PipelineLatch &ex_mem, const PipelineLatch &mem_wb)
        : to_memory(ex_mem),
          to_writeback(mem_wb),
          held(),
          flags(),
          outcome()
    {
        (void)owner;
    }

    /*
     * Rising edge. Takes what decode handed over, swaps in any newer value
     * still in flight, runs the ALU, and works out whether a branch goes.
     */
    void rising(const PipelineLatch &from_decode)
    {
        held = from_decode.read();

        if (reads_rs1(held.inst))
        {
            held.left = forward(rs1_of(held.inst), held.left);
        }

        if (reads_rs2(held.inst))
        {
            // a store or an atomic keeps its value in disp rather than
            // right, so that is the one that needs the newer value
            uint32_t opcode = opcode_of(held.inst);
            if (opcode == OPCODE_STORE || opcode == OPCODE_AMO)
            {
                held.disp = forward(rs2_of(held.inst), held.disp);
            }
            else
            {
                held.right = forward(rs2_of(held.inst), held.right);
            }
        }

        held.result = alu_execute(held, flags);

        resolve_branch();
    }

    // falling edge. hands the instruction to the memory stage
    void falling(PipelineLatch &out)
    {
        out.write(held);
    }

    // sends a NOP downstream instead of what it held
    void falling_bubble(PipelineLatch &out)
    {
        Instruction bubble;
        out.write(bubble);
    }

    const Instruction &current() const
    {
        return held;
    }

    const Flags &status_flags() const
    {
        return flags;
    }

    const BranchOutcome &branch_outcome() const
    {
        return outcome;
    }

private:
    // Hart &hart;

    // the two latches ahead of this stage, read for forwarding
    const PipelineLatch &to_memory;
    const PipelineLatch &to_writeback;

    Instruction held;
    Flags flags;
    BranchOutcome outcome;

    /*
     * Picks the value for one source register.
     *
     * An instruction still in flight may have produced a newer value than
     * the one decode read out of the register file. The nearer stage wins,
     * since it is the more recent producer.
     */
    uint32_t forward(uint32_t source, uint32_t from_register_file) const
    {
        // x0 is always zero, so nothing is ever forwarded for it
        if (source == 0)
        {
            return from_register_file;
        }

        const Instruction &nearer = to_memory.read();
        if (writes_a_register(nearer) && nearer.rd == source)
        {
            return nearer.result;
        }

        const Instruction &farther = to_writeback.read();
        if (writes_a_register(farther) && farther.rd == source)
        {
            return farther.result;
        }

        return from_register_file;
    }

    /*
     * Works out whether this instruction redirects the PC and where to.
     * A branch answers from the flags the ALU just set, and a jump always
     * goes.
     */
    void resolve_branch()
    {
        outcome = BranchOutcome();

        uint32_t opcode = opcode_of(held.inst);

        if (opcode == OPCODE_JAL)
        {
            outcome.is_branch = true;
            outcome.taken = true;
            outcome.target = held.pc + held.disp;
            return;
        }

        if (opcode == OPCODE_JALR)
        {
            // the target is rs1 plus the immediate, which the ALU just
            // added, with the low bit cleared
            outcome.is_branch = true;
            outcome.taken = true;
            outcome.target = held.result & 0xFFFFFFFE;
            return;
        }

        if (opcode != OPCODE_BRANCH)
        {
            return;
        }

        outcome.is_branch = true;
        outcome.target = held.pc + held.disp;
        outcome.taken = branch_condition(funct3_of(held.inst));
    }

    // the six branch conditions, each a combination of flags
    bool branch_condition(uint32_t funct3) const
    {
        if (funct3 == 0x0) // BEQ
        {
            return flags.z;
        }

        if (funct3 == 0x1) // BNE
        {
            return !flags.z;
        }

        if (funct3 == 0x4) // BLT
        {
            return flags.n != flags.v;
        }

        if (funct3 == 0x5) // BGE
        {
            return flags.n == flags.v;
        }

        if (funct3 == 0x6) // BLTU
        {
            return flags.c == false;
        }

        // BGEU
        return flags.c == true;
    }
};