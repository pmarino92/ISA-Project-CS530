/**
 * Name: Philip Marino
 * Date: November 3, 2026
 * Synopsis: The decode stage. Takes the instruction word fetch handed
 *           over, works out what type it is from the opcode, pulls the
 *           register and funct fields out of it, rebuilds the immediate,
 *           reads the operands out of the register file, and picks the
 *           ALU operation. An opcode the machine does not support is
 *           flagged as illegal.
 */

#pragma once

#include "instruction.cpp"
#include "machine.cpp"
#include "util.cpp"

#include <cstdint>

// six instruction types plus a seventh for anything machine does not support
enum InstructionType
{
    TYPE_R,
    TYPE_I,
    TYPE_S,
    TYPE_B,
    TYPE_U,
    TYPE_J,
    TYPE_ILLEGAL
};

// opcodes that the machine supports
const uint32_t OPCODE_LOAD = 0x03;   // 00_000_11, I type
const uint32_t OPCODE_OP_IMM = 0x13; // 00_100_11, I type
const uint32_t OPCODE_AUIPC = 0x17;  // 00_101_11, U type
const uint32_t OPCODE_STORE = 0x23;  // 01_000_11, S type
const uint32_t OPCODE_AMO = 0x2F;    // 01_011_11, R type
const uint32_t OPCODE_OP = 0x33;     // 01_100_11, R type
const uint32_t OPCODE_LUI = 0x37;    // 01_101_11, U type
const uint32_t OPCODE_BRANCH = 0x63; // 11_000_11, B type
const uint32_t OPCODE_JALR = 0x67;   // 11_001_11, I type, not J
const uint32_t OPCODE_JAL = 0x6F;    // 11_011_11, J type
const uint32_t OPCODE_SYSTEM = 0x73; // 11_100_11, I type

// field positions are the same in every instruction type
const uint32_t OPCODE_SHIFT = 0;
const uint32_t OPCODE_MASK = 0x7F; // bits 6-0

const uint32_t RD_SHIFT = 7;
const uint32_t RD_MASK = 0x1F; // bits 11-7

const uint32_t FUNCT3_SHIFT = 12;
const uint32_t FUNCT3_MASK = 0x7; // bits 14-12

const uint32_t RS1_SHIFT = 15;
const uint32_t RS1_MASK = 0x1F; // bits 19-15

const uint32_t RS2_SHIFT = 20;
const uint32_t RS2_MASK = 0x1F; // bits 24-20

const uint32_t FUNCT7_SHIFT = 25;
const uint32_t FUNCT7_MASK = 0x7F; // bits 31-25

// an AMO instruction splits funct7 into a five bit operation plus the two
// ordering bits aq and rl, which decode does not need to look at
const uint32_t FUNCT5_SHIFT = 27;
const uint32_t FUNCT5_MASK = 0x1F; // bits 31-27

// a shift amount is five bits, since a 32-bit value can shift 0 to 31
const uint32_t SHAMT_MASK = 0x1F;

// funct3 values
// these repeat across opcodes so same number means different things depending on opcode
const uint32_t F3_ADD_SUB = 0x0; // also MUL when funct7 says so
const uint32_t F3_SLL = 0x1;
const uint32_t F3_SLT = 0x2;
const uint32_t F3_SLTU = 0x3;
const uint32_t F3_XOR = 0x4;
const uint32_t F3_SRL_SRA = 0x5;
const uint32_t F3_OR = 0x6;
const uint32_t F3_AND = 0x7;

// funct7 values for R type instructions
const uint32_t F7_BASE = 0x00;
const uint32_t F7_ALT = 0x20; // turns ADD into SUB and SRL into SRA
const uint32_t F7_MULDIV = 0x01;

// the M extension funct3 values under funct7 0x01
const uint32_t F3_MUL = 0x0;
const uint32_t F3_MULH = 0x1;
const uint32_t F3_MULHSU = 0x2;
const uint32_t F3_MULHU = 0x3;
const uint32_t F3_DIV = 0x4;
const uint32_t F3_DIVU = 0x5;
const uint32_t F3_REM = 0x6;
const uint32_t F3_REMU = 0x7;

// memory access sizes
const uint32_t F3_BYTE = 0x0;          // LB, SB
const uint32_t F3_HALFWORD = 0x1;      // LH, SH
const uint32_t F3_WORD = 0x2;          // LW, SW
const uint32_t F3_BYTE_UNSIGNED = 0x4; // LBU
const uint32_t F3_HALF_UNSIGNED = 0x5; // LHU

// every A extension instruction this machine supports works on a word
const uint32_t F3_AMO_WORD = 0x2;

// the funct5 values that name each atomic operation
const uint32_t F5_AMOADD = 0x00;
const uint32_t F5_AMOSWAP = 0x01;
const uint32_t F5_LR = 0x02;
const uint32_t F5_SC = 0x03;
const uint32_t F5_AMOXOR = 0x04;
const uint32_t F5_AMOOR = 0x08;
const uint32_t F5_AMOAND = 0x0C;
const uint32_t F5_AMOMIN = 0x10;
const uint32_t F5_AMOMAX = 0x14;
const uint32_t F5_AMOMINU = 0x18;
const uint32_t F5_AMOMAXU = 0x1C;

// funct3 values under the SYSTEM opcode
const uint32_t F3_PRIV = 0x0; // ECALL and SFENCE.VMA
const uint32_t F3_CSRRW = 0x1;
const uint32_t F3_CSRRS = 0x2;
const uint32_t F3_CSRRC = 0x3;
const uint32_t F3_CSRRWI = 0x5;
const uint32_t F3_CSRRSI = 0x6;
const uint32_t F3_CSRRCI = 0x7;

// the whole upper twelve bits name which privileged instruction it is
const uint32_t SYSTEM_ECALL = 0x000;
const uint32_t F7_SFENCE_VMA = 0x09;

// pulls the opcode out of the instruction
uint32_t opcode_of(uint32_t inst)
{
    return (inst >> OPCODE_SHIFT) & OPCODE_MASK;
}

uint32_t rd_of(uint32_t inst)
{
    return (inst >> RD_SHIFT) & RD_MASK;
}

uint32_t funct3_of(uint32_t inst)
{
    return (inst >> FUNCT3_SHIFT) & FUNCT3_MASK;
}

uint32_t rs1_of(uint32_t inst)
{
    return (inst >> RS1_SHIFT) & RS1_MASK;
}

uint32_t rs2_of(uint32_t inst)
{
    return (inst >> RS2_SHIFT) & RS2_MASK;
}

uint32_t funct7_of(uint32_t inst)
{
    return (inst >> FUNCT7_SHIFT) & FUNCT7_MASK;
}

// the five bits of an AMO instruction that name the operation
uint32_t funct5_of(uint32_t inst)
{
    return (inst >> FUNCT5_SHIFT) & FUNCT5_MASK;
}

// the upper twelve bits, which name a privileged instruction under SYSTEM
uint32_t system_imm_of(uint32_t inst)
{
    return (inst >> 20) & 0xFFF;
}

// works out the instruction type from its opcode
// if its an opcode that machine does not support it comes back illegal and parks the hart
InstructionType type_of(uint32_t opcode)
{
    if (opcode == OPCODE_OP || opcode == OPCODE_AMO)
    {
        return TYPE_R;
    }

    if (opcode == OPCODE_LOAD || opcode == OPCODE_OP_IMM ||
        opcode == OPCODE_JALR || opcode == OPCODE_SYSTEM)
    {
        return TYPE_I;
    }

    if (opcode == OPCODE_STORE)
    {
        return TYPE_S;
    }

    if (opcode == OPCODE_BRANCH)
    {
        return TYPE_B;
    }

    if (opcode == OPCODE_LUI || opcode == OPCODE_AUIPC)
    {
        return TYPE_U;
    }

    if (opcode == OPCODE_JAL)
    {
        return TYPE_J;
    }

    return TYPE_ILLEGAL;
}

// rebuilds the immediate for each instruction type
// the bits are scattered differently in each format so each type gets its own function

// I-type
uint32_t immediate_i(uint32_t inst)
{
    uint32_t imm = (inst >> 20) & 0xFFF;
    return sign_extend(imm, 11);
}

// S-type
uint32_t immediate_s(uint32_t inst)
{
    uint32_t high = (inst >> 25) & 0x7F; // imm[11-5]
    uint32_t low = (inst >> 7) & 0x1F;   // imm[4-0]

    uint32_t imm = (high << 5) | low;
    return sign_extend(imm, 11);
}

// B-type
uint32_t immediate_b(uint32_t inst)
{
    uint32_t bit12 = (inst >> 31) & 0x1;     // imm[12]
    uint32_t bits10_5 = (inst >> 25) & 0x3F; // imm[10-5]
    uint32_t bits4_1 = (inst >> 8) & 0xF;    // imm[4-1]
    uint32_t bit11 = (inst >> 7) & 0x1;      // imm[11]

    uint32_t imm = (bit12 << 12) | (bit11 << 11) | (bits10_5 << 5) | (bits4_1 << 1);
    return sign_extend(imm, 12);
}

// U-type
uint32_t immediate_u(uint32_t inst)
{
    return inst & 0xFFFFF000;
}

// J-type
uint32_t immediate_j(uint32_t inst)
{
    uint32_t bit20 = (inst >> 31) & 0x1;      // imm[20]
    uint32_t bits19_12 = (inst >> 12) & 0xFF; // imm[19-12]
    uint32_t bit11 = (inst >> 20) & 0x1;      // imm[11]
    uint32_t bits10_1 = (inst >> 21) & 0x3FF; // imm[10-1]

    uint32_t imm = (bit20 << 20) | (bits19_12 << 12) | (bit11 << 11) | (bits10_1 << 1);
    return sign_extend(imm, 20);
}

// picks the right immediate for a type
uint32_t immediate_of(uint32_t inst, InstructionType type)
{
    if (type == TYPE_I)
    {
        return immediate_i(inst);
    }

    if (type == TYPE_S)
    {
        return immediate_s(inst);
    }

    if (type == TYPE_B)
    {
        return immediate_b(inst);
    }

    if (type == TYPE_U)
    {
        return immediate_u(inst);
    }

    if (type == TYPE_J)
    {
        return immediate_j(inst);
    }

    return 0;
}

/*
 * Picks the ALU operation for an R type instruction under OP.
 *
 * funct3 alone is not enough here: ADD and SUB share one, SRL and SRA
 * share another, and the M extension reuses every one of them. funct7 is
 * what tells them apart.
 *
 * The four multiply instructions all come back as Mul, since the ALU table
 * has one multiply operation. The execute stage reads funct3 to work out
 * which half of the product it wants. SLT and SLTU come back as Sub for
 * the same reason, since a comparison is a subtraction.
 */
bool aluop_for_r_type(uint32_t funct3, uint32_t funct7, bool rv32m, uint8_t &out)
{
    if (funct7 == F7_MULDIV)
    {
        if (!rv32m)
        {
            return false;
        }

        // MUL, MULH, MULHSU, and MULHU all multiply; which part of the
        // product they keep is a funct3 question for the execute stage
        if (funct3 == F3_MUL || funct3 == F3_MULH ||
            funct3 == F3_MULHSU || funct3 == F3_MULHU)
        {
            out = ALU_MUL;
            return true;
        }

        if (funct3 == F3_DIV)
        {
            out = ALU_DIV;
            return true;
        }

        if (funct3 == F3_DIVU)
        {
            out = ALU_DIVU;
            return true;
        }

        if (funct3 == F3_REM)
        {
            out = ALU_REM;
            return true;
        }

        if (funct3 == F3_REMU)
        {
            out = ALU_REMU;
            return true;
        }

        return false;
    }

    if (funct3 == F3_ADD_SUB)
    {
        // the only difference between ADD and SUB is funct7
        if (funct7 == F7_ALT)
        {
            out = ALU_SUB;
            return true;
        }

        if (funct7 == F7_BASE)
        {
            out = ALU_ADD;
            return true;
        }

        return false;
    }

    if (funct3 == F3_SRL_SRA)
    {
        // and the same for the two right shifts
        if (funct7 == F7_ALT)
        {
            out = ALU_RIGHT_SHIFT_A;
            return true;
        }

        if (funct7 == F7_BASE)
        {
            out = ALU_RIGHT_SHIFT_L;
            return true;
        }

        return false;
    }

    if (funct7 != F7_BASE)
    {
        return false;
    }

    if (funct3 == F3_SLL)
    {
        out = ALU_LEFT_SHIFT;
        return true;
    }

    // SLT and SLTU compare by subtracting, the same way a branch does.
    // The execute stage reads funct3 to know which comparison it is.
    if (funct3 == F3_SLT || funct3 == F3_SLTU)
    {
        out = ALU_SUB;
        return true;
    }

    if (funct3 == F3_XOR)
    {
        out = ALU_XOR;
        return true;
    }

    if (funct3 == F3_OR)
    {
        out = ALU_OR;
        return true;
    }

    if (funct3 == F3_AND)
    {
        out = ALU_AND;
        return true;
    }

    return false;
}

// picks ALU operation for I type instruction under OP-IMM
bool aluop_for_op_imm(uint32_t inst, uint32_t funct3, uint8_t &out)
{
    if (funct3 == F3_ADD_SUB)
    {
        // there is no SUBI, since the immediate can just be negative
        out = ALU_ADD;
        return true;
    }

    if (funct3 == F3_SLL)
    {
        // a left shift has no second form, so the bits above the shift
        // amount have to be zero
        if (funct7_of(inst) != F7_BASE)
        {
            return false;
        }

        out = ALU_LEFT_SHIFT;
        return true;
    }

    if (funct3 == F3_SRL_SRA)
    {
        uint32_t upper = funct7_of(inst);

        if (upper == F7_ALT)
        {
            out = ALU_RIGHT_SHIFT_A;
            return true;
        }

        if (upper == F7_BASE)
        {
            out = ALU_RIGHT_SHIFT_L;
            return true;
        }

        return false;
    }

    // SLTI and SLTIU compare by subtracting, same as their register forms
    if (funct3 == F3_SLT || funct3 == F3_SLTU)
    {
        out = ALU_SUB;
        return true;
    }

    if (funct3 == F3_XOR)
    {
        out = ALU_XOR;
        return true;
    }

    if (funct3 == F3_OR)
    {
        out = ALU_OR;
        return true;
    }

    if (funct3 == F3_AND)
    {
        out = ALU_AND;
        return true;
    }

    return false;
}

/*
 * Checks an A extension instruction.
 *
 * Every one this machine supports works on a word, so funct3 has to say
 * so, and the five bits above the ordering bits name the operation. The
 * atomics do their real work in the memory stage, which reads those same
 * five bits, so the ALU operation here is just the address calculation.
 */
bool aluop_for_amo(uint32_t inst, uint32_t funct3, bool rv32a, uint8_t &out)
{
    if (!rv32a)
    {
        return false;
    }

    if (funct3 != F3_AMO_WORD)
    {
        return false;
    }

    uint32_t funct5 = funct5_of(inst);

    bool known = funct5 == F5_AMOADD || funct5 == F5_AMOSWAP ||
                 funct5 == F5_LR || funct5 == F5_SC ||
                 funct5 == F5_AMOXOR || funct5 == F5_AMOOR ||
                 funct5 == F5_AMOAND || funct5 == F5_AMOMIN ||
                 funct5 == F5_AMOMAX || funct5 == F5_AMOMINU ||
                 funct5 == F5_AMOMAXU;

    if (!known)
    {
        return false;
    }

    // an atomic addresses memory straight from rs1 with no offset
    out = ALU_ADD;
    return true;
}

/*
 * Checks a SYSTEM instruction.
 *
 * funct3 of zero means a privileged instruction, named by the whole upper
 * twelve bits, and this machine supports ECALL and SFENCE.VMA there.
 * EBREAK is not supported. The other funct3 values are the six CSR
 * instructions, which do their work on the control and status registers
 * rather than in the ALU.
 */
bool aluop_for_system(uint32_t inst, uint32_t funct3, uint8_t &out)
{
    if (funct3 == F3_PRIV)
    {
        uint32_t imm = system_imm_of(inst);

        if (imm == SYSTEM_ECALL)
        {
            out = ALU_ADD;
            return true;
        }

        if (funct7_of(inst) == F7_SFENCE_VMA)
        {
            out = ALU_ADD;
            return true;
        }

        return false;
    }

    if (funct3 == F3_CSRRW || funct3 == F3_CSRRS || funct3 == F3_CSRRC ||
        funct3 == F3_CSRRWI || funct3 == F3_CSRRSI || funct3 == F3_CSRRCI)
    {
        out = ALU_ADD;
        return true;
    }

    // funct3 of four names nothing
    return false;
}

// picks the ALU operation for a whole instruction
bool aluop_of(uint32_t inst, uint32_t opcode, InstructionType type,
              bool rv32m, bool rv32a, uint8_t &out)
{
    uint32_t funct3 = funct3_of(inst);

    // the address is the register plus the offset
    if (opcode == OPCODE_LOAD || opcode == OPCODE_STORE)
    {
        out = ALU_ADD;
        return true;
    }

    // a branch compares by subtracting
    if (opcode == OPCODE_BRANCH)
    {
        // only six of the eight funct3 values name a branch
        if (funct3 == 0x2 || funct3 == 0x3)
        {
            return false;
        }

        out = ALU_SUB;
        return true;
    }

    // JALR is the only instruction under its opcode, so its funct3 has to
    // be zero. It adds rs1 to the immediate to get its target.
    if (opcode == OPCODE_JALR)
    {
        if (funct3 != 0)
        {
            return false;
        }

        out = ALU_ADD;
        return true;
    }

    // LUI adds to zero, AUIPC adds to the PC, and JAL adds a displacement
    if (opcode == OPCODE_LUI || opcode == OPCODE_AUIPC || opcode == OPCODE_JAL)
    {
        out = ALU_ADD;
        return true;
    }

    if (opcode == OPCODE_OP)
    {
        return aluop_for_r_type(funct3, funct7_of(inst), rv32m, out);
    }

    if (opcode == OPCODE_OP_IMM)
    {
        return aluop_for_op_imm(inst, funct3, out);
    }

    if (opcode == OPCODE_AMO)
    {
        return aluop_for_amo(inst, funct3, rv32a, out);
    }

    if (opcode == OPCODE_SYSTEM)
    {
        return aluop_for_system(inst, funct3, out);
    }

    (void)type;
    return false;
}

// works out the memop field from a load or store's funct3
bool memop_of(uint32_t opcode, uint32_t funct3, uint8_t &out)
{
    uint8_t size = 0;

    if (funct3 == F3_BYTE || funct3 == F3_BYTE_UNSIGNED)
    {
        size = MEMOP_BYTE;
    }
    else if (funct3 == F3_HALFWORD || funct3 == F3_HALF_UNSIGNED)
    {
        size = MEMOP_HALFWORD;
    }
    else if (funct3 == F3_WORD)
    {
        size = MEMOP_WORD;
    }
    else
    {
        return false;
    }

    if (opcode == OPCODE_LOAD)
    {
        out = static_cast<uint8_t>(MEMOP_LOAD | size);
        return true;
    }

    // a store has no unsigned form, so those funct3 values are not legal
    if (funct3 == F3_BYTE_UNSIGNED || funct3 == F3_HALF_UNSIGNED)
    {
        return false;
    }

    out = static_cast<uint8_t>(MEMOP_STORE | size);
    return true;
}

class Decode
{
public:
    Decode(Hart &owner, bool rv32m_on, bool rv32a_on, const PipelineLatch &id_ex)
        : hart(owner),
          rv32m(rv32m_on),
          rv32a(rv32a_on),
          to_execute(id_ex),
          decoded(),
          illegal(false),
          stall(false)
    {
    }
    /*
     * Rising edge. Reads the instruction fetch handed over, works out
     * everything about it, and reads the operands out of the register
     * file.
     *
     * The register file is read here rather than on the falling edge,
     * since writeback writes it on the falling edge and the two phases
     * are what keep them from colliding.
     */
    void rising(const PipelineLatch &from_fetch)
    {
        Instruction in = from_fetch.read();

        uint32_t inst = in.inst;
        uint32_t opcode = opcode_of(inst);
        InstructionType type = type_of(opcode);

        // start from what fetch filled in, so the instruction word and the
        // address it came from carry forward
        decoded = in;
        illegal = false;
        stall = check_load_use(inst);

        if (type == TYPE_ILLEGAL)
        {
            illegal = true;
            return;
        }

        uint32_t funct3 = funct3_of(inst);
        uint32_t imm = immediate_of(inst, type);

        uint8_t op = ALU_ADD;
        if (!aluop_of(inst, opcode, type, rv32m, rv32a, op))
        {
            illegal = true;
            return;
        }

        decoded.aluop = op;

        // only the types that write a register keep rd; a branch and a
        // store put other things in those bits
        if (type == TYPE_B || type == TYPE_S)
        {
            decoded.rd = 0;
        }
        else
        {
            decoded.rd = static_cast<uint8_t>(rd_of(inst));
        }

        // loads and stores say their size here, everything else touches
        // no memory at all
        if (opcode == OPCODE_LOAD || opcode == OPCODE_STORE)
        {
            uint8_t mem = MEMOP_NONE;
            if (!memop_of(opcode, funct3, mem))
            {
                illegal = true;
                return;
            }

            decoded.memop = mem;
        }
        else
        {
            decoded.memop = MEMOP_NONE;
        }

        select_operands(inst, opcode, type, imm);
    }

    /*
     * Falling edge. Hands what it worked out to the execute stage.
     */
    void falling(PipelineLatch &to_execute_latch)
    {
        to_execute_latch.write(decoded);
    }

    // sends a NOP downstream instead of what it decoded
    void falling_bubble(PipelineLatch &to_execute_latch)
    {
        Instruction bubble;
        to_execute_latch.write(bubble);
    }

    // true when the last rising edge found an instruction the machine
    // does not support, which parks the HART
    bool had_illegal_instruction() const
    {
        return illegal;
    }

    /*
     * True when the instruction in execute is a load whose value this one
     * needs. Forwarding cannot cover that, since the load has not reached
     * memory yet, so the pipeline has to stall a cycle.
     */
    bool needs_stall() const
    {
        return stall;
    }

    const Instruction &last_decoded() const
    {
        return decoded;
    }

private:
    Hart &hart;
    bool rv32m;
    bool rv32a;

    // the latch feeding execute, checked for the load-use hazard
    const PipelineLatch &to_execute;

    Instruction decoded;
    bool illegal;
    bool stall;

    /*
     * Looks for a load in execute whose destination is one of this
     * instruction's sources.
     */
    bool check_load_use(uint32_t inst) const
    {
        const Instruction &in_execute = to_execute.read();

        // only a load has this problem, since its value is not ready until
        // after the memory stage
        if ((in_execute.memop & MEMOP_STORE) != 0 || in_execute.memop == MEMOP_NONE)
        {
            return false;
        }

        if (in_execute.rd == 0)
        {
            return false;
        }

        uint32_t opcode = opcode_of(inst);

        // a U type and a J type read no registers
        if (opcode == OPCODE_LUI || opcode == OPCODE_AUIPC || opcode == OPCODE_JAL)
        {
            return false;
        }

        if (rs1_of(inst) == in_execute.rd)
        {
            return true;
        }

        bool uses_rs2 = opcode == OPCODE_OP || opcode == OPCODE_BRANCH ||
                        opcode == OPCODE_STORE || opcode == OPCODE_AMO;

        if (uses_rs2 && rs2_of(inst) == in_execute.rd)
        {
            return true;
        }

        return false;
    }

    /*
     * Fills in the ALU inputs and the store value for one instruction.
     *
     * Which registers get read and what goes in the right operand depends
     * entirely on the type.
     */
    void select_operands(uint32_t inst, uint32_t opcode, InstructionType type, uint32_t imm)
    {
        RegisterFile &regs = hart.registers();

        if (type == TYPE_R)
        {
            // an atomic addresses memory from rs1 with no offset, and rs2
            // is the value it works with rather than an ALU input
            if (opcode == OPCODE_AMO)
            {
                decoded.left = regs.read(rs1_of(inst));
                decoded.right = 0;
                decoded.disp = regs.read(rs2_of(inst));
                return;
            }

            // both operands come out of the register file
            decoded.left = regs.read(rs1_of(inst));
            decoded.right = regs.read(rs2_of(inst));
            decoded.disp = 0;
            return;
        }

        if (type == TYPE_I)
        {
            decoded.left = regs.read(rs1_of(inst));

            // a shift only uses the low five bits of the immediate as its
            // amount, since a 32-bit value cannot shift further than 31
            uint32_t funct3 = funct3_of(inst);
            if (opcode == OPCODE_OP_IMM &&
                (funct3 == F3_SLL || funct3 == F3_SRL_SRA))
            {
                decoded.right = imm & SHAMT_MASK;
            }
            else
            {
                decoded.right = imm;
            }

            decoded.disp = 0;
            return;
        }

        if (type == TYPE_S)
        {
            // the address is the base register plus the offset, and the
            // value being stored comes from rs2
            decoded.left = regs.read(rs1_of(inst));
            decoded.right = imm;
            decoded.disp = regs.read(rs2_of(inst));
            return;
        }

        if (type == TYPE_B)
        {
            // the two registers are compared, and the immediate is the
            // displacement the writeback stage adds to the PC
            decoded.left = regs.read(rs1_of(inst));
            decoded.right = regs.read(rs2_of(inst));
            decoded.disp = imm;
            return;
        }

        if (type == TYPE_U)
        {
            // LUI adds the upper immediate to nothing, while AUIPC adds it
            // to the address of the AUIPC instruction itself
            if (opcode == OPCODE_AUIPC)
            {
                decoded.left = decoded.pc;
            }
            else
            {
                decoded.left = 0;
            }

            decoded.right = imm;
            decoded.disp = 0;
            return;
        }

        if (type == TYPE_J)
        {
            // JAL adds its displacement to its own address, and the ALU
            // has nothing to do with it
            decoded.left = decoded.pc;
            decoded.right = 0;
            decoded.disp = imm;
            return;
        }
    }
};