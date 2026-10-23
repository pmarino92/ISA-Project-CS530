/**
 * Name: Philip Marino
 * Date: October 23, 2026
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
const uint32_t OPCODE_MASK = 0x7F; // bits 6:0

const uint32_t RD_SHIFT = 7;
const uint32_t RD_MASK = 0x1F; // bits 11:7

const uint32_t FUNCT3_SHIFT = 12;
const uint32_t FUNCT3_MASK = 0x7; // bits 14:12

const uint32_t RS1_SHIFT = 15;
const uint32_t RS1_MASK = 0x1F; // bits 19:15

const uint32_t RS2_SHIFT = 20;
const uint32_t RS2_MASK = 0x1F; // bits 24:20

const uint32_t FUNCT7_SHIFT = 25;
const uint32_t FUNCT7_MASK = 0x7F; // bits 31:25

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

// memory access sizes
const uint32_t F3_BYTE = 0x0;          // LB, SB
const uint32_t F3_HALFWORD = 0x1;      // LH, SH
const uint32_t F3_WORD = 0x2;          // LW, SW
const uint32_t F3_BYTE_UNSIGNED = 0x4; // LBU
const uint32_t F3_HALF_UNSIGNED = 0x5; // LHU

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
    uint32_t high = (inst >> 25) & 0x7F; // imm[11:5]
    uint32_t low = (inst >> 7) & 0x1F;   // imm[4:0]

    uint32_t imm = (high << 5) | low;
    return sign_extend(imm, 11);
}

// B-type
uint32_t immediate_b(uint32_t inst)
{
    uint32_t bit12 = (inst >> 31) & 0x1;     // imm[12]
    uint32_t bits10_5 = (inst >> 25) & 0x3F; // imm[10:5]
    uint32_t bits4_1 = (inst >> 8) & 0xF;    // imm[4:1]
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
    uint32_t bits19_12 = (inst >> 12) & 0xFF; // imm[19:12]
    uint32_t bit11 = (inst >> 20) & 0x1;      // imm[11]
    uint32_t bits10_1 = (inst >> 21) & 0x3FF; // imm[10:1]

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

// picks the ALU operation for an R type instruction
bool aluop_for_r_type(uint32_t funct3, uint32_t funct7, bool rv32m, uint8_t &out)
{
    if (funct7 == F7_MULDIV)
    {
        if (!rv32m)
        {
            return false;
        }

        // the M extension packs eight operations into the same funct3
        // values the base set uses
        if (funct3 == 0x0)
        {
            out = ALU_MUL;
            return true;
        }

        if (funct3 == 0x4)
        {
            out = ALU_DIV;
            return true;
        }

        if (funct3 == 0x5)
        {
            out = ALU_DIVU;
            return true;
        }

        if (funct3 == 0x6)
        {
            out = ALU_REM;
            return true;
        }

        if (funct3 == 0x7)
        {
            out = ALU_REMU;
            return true;
        }

        // MULH, MULHSU, and MULHU want the upper half of the product,
        // which is not one of the operations this ALU performs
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

    // SLT and SLTU compare by subtracting, the same way a branch does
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

// picks the ALU operation for a whole instruction
bool aluop_of(uint32_t inst, uint32_t opcode, InstructionType type, bool rv32m, uint8_t &out)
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

    // AMO and SYSTEM do their work somewhere other than the ALU
    if (opcode == OPCODE_AMO || opcode == OPCODE_SYSTEM)
    {
        out = ALU_ADD;
        return true;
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

    // a store has no unsigned form, so the unsigned funct3 values are not
    // legal for one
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
    Decode(Hart &owner, bool rv32m_on)
        : hart(owner),
          rv32m(rv32m_on),
          decoded(),
          illegal(false)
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

        if (type == TYPE_ILLEGAL)
        {
            illegal = true;
            return;
        }

        uint32_t funct3 = funct3_of(inst);
        uint32_t imm = immediate_of(inst, type);

        uint8_t op = ALU_ADD;
        if (!aluop_of(inst, opcode, type, rv32m, op))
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
    void falling(PipelineLatch &to_execute)
    {
        to_execute.write(decoded);
    }

    // true when the last rising edge found an instruction the machine
    // does not support, which parks the HART
    bool had_illegal_instruction() const
    {
        return illegal;
    }

    const Instruction &last_decoded() const
    {
        return decoded;
    }

private:
    Hart &hart;
    bool rv32m;

    Instruction decoded;
    bool illegal;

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