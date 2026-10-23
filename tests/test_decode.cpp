/**
 * Name: Philip Marino
 * Date: October 23, 2026
 * Synopsis: Unit tests for the decode stage. Verifies opcode extraction
 *           and type classification, field positions, immediate
 *           reconstruction for every type including the scrambled B and J
 *           layouts, ALU operation selection with funct7 breaking the
 *           ties, operand selection per type, and the special handling
 *           LUI, AUIPC, JAL, and JALR need.
 */

#include "../src/decode.cpp"
#include "../src/fetch.cpp"

#include <cstdint>
#include <iostream>

static uint32_t failures = 0;

static void check(bool condition, const char *label)
{
    if (condition)
    {
        std::cout << "PASS: " << label << "\n";
    }
    else
    {
        std::cout << "FAIL: " << label << "\n";
        failures += 1;
    }
}

/*
 * The builders below assemble an instruction word the way an assembler
 * would, so a test can say what it means rather than what the bits are.
 */

static uint32_t make_r(uint32_t funct7, uint32_t rs2, uint32_t rs1,
                       uint32_t funct3, uint32_t rd, uint32_t opcode)
{
    return (funct7 << 25) | (rs2 << 20) | (rs1 << 15) |
           (funct3 << 12) | (rd << 7) | opcode;
}

static uint32_t make_i(uint32_t imm, uint32_t rs1, uint32_t funct3,
                       uint32_t rd, uint32_t opcode)
{
    return ((imm & 0xFFF) << 20) | (rs1 << 15) |
           (funct3 << 12) | (rd << 7) | opcode;
}

static uint32_t make_s(uint32_t imm, uint32_t rs2, uint32_t rs1,
                       uint32_t funct3, uint32_t opcode)
{
    uint32_t high = (imm >> 5) & 0x7F;
    uint32_t low = imm & 0x1F;

    return (high << 25) | (rs2 << 20) | (rs1 << 15) |
           (funct3 << 12) | (low << 7) | opcode;
}

static uint32_t make_b(uint32_t imm, uint32_t rs2, uint32_t rs1,
                       uint32_t funct3, uint32_t opcode)
{
    uint32_t bit12 = (imm >> 12) & 0x1;
    uint32_t bits10_5 = (imm >> 5) & 0x3F;
    uint32_t bits4_1 = (imm >> 1) & 0xF;
    uint32_t bit11 = (imm >> 11) & 0x1;

    return (bit12 << 31) | (bits10_5 << 25) | (rs2 << 20) | (rs1 << 15) |
           (funct3 << 12) | (bits4_1 << 8) | (bit11 << 7) | opcode;
}

static uint32_t make_u(uint32_t imm, uint32_t rd, uint32_t opcode)
{
    return (imm & 0xFFFFF000) | (rd << 7) | opcode;
}

static uint32_t make_j(uint32_t imm, uint32_t rd, uint32_t opcode)
{
    uint32_t bit20 = (imm >> 20) & 0x1;
    uint32_t bits10_1 = (imm >> 1) & 0x3FF;
    uint32_t bit11 = (imm >> 11) & 0x1;
    uint32_t bits19_12 = (imm >> 12) & 0xFF;

    return (bit20 << 31) | (bits10_1 << 21) | (bit11 << 20) |
           (bits19_12 << 12) | (rd << 7) | opcode;
}

// Builds a one HART machine for a test to decode in.
static MachineConfig small_machine()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 1;

    return config;
}

/*
 * Runs one instruction through decode and hands back what came out. The
 * instruction is put into a latch the way fetch would have, with the
 * address it came from.
 */
static Instruction decode_one(Hart &hart, uint32_t inst, uint32_t pc, bool rv32m,
                              bool &illegal)
{
    Instruction from_fetch;
    from_fetch.inst = inst;
    from_fetch.pc = pc;

    PipelineLatch in;
    in.write(from_fetch);
    in.swap();

    PipelineLatch out;
    Decode decode(hart, rv32m);

    decode.rising(in);
    decode.falling(out);
    out.swap();

    illegal = decode.had_illegal_instruction();
    return out.read();
}

static void test_opcode_extraction()
{
    check(opcode_of(0x000FE117) == OPCODE_AUIPC, "an AUIPC word gives the AUIPC opcode");
    check(opcode_of(0xB1010113) == OPCODE_OP_IMM, "an ADDI word gives the OP-IMM opcode");
    check(opcode_of(0xFFFFFFFF) == 0x7F, "the opcode is only the low seven bits");
}

static void test_type_classification()
{
    check(type_of(OPCODE_OP) == TYPE_R, "OP is R type");
    check(type_of(OPCODE_AMO) == TYPE_R, "AMO is R type");

    check(type_of(OPCODE_LOAD) == TYPE_I, "LOAD is I type");
    check(type_of(OPCODE_OP_IMM) == TYPE_I, "OP-IMM is I type");
    check(type_of(OPCODE_SYSTEM) == TYPE_I, "SYSTEM is I type");

    check(type_of(OPCODE_STORE) == TYPE_S, "STORE is S type");
    check(type_of(OPCODE_BRANCH) == TYPE_B, "BRANCH is B type");

    check(type_of(OPCODE_LUI) == TYPE_U, "LUI is U type");
    check(type_of(OPCODE_AUIPC) == TYPE_U, "AUIPC is U type");

    check(type_of(OPCODE_JAL) == TYPE_J, "JAL is J type");
}

static void test_jalr_is_i_type_not_j()
{
    // JALR jumps like JAL does, but its target is a register plus an
    // immediate rather than a PC-relative displacement, so it is I type.
    check(type_of(OPCODE_JALR) == TYPE_I, "JALR is I type, not J type");
    check(type_of(OPCODE_JALR) != TYPE_J, "and is not classified as a jump type");
}

static void test_unknown_opcodes_are_illegal()
{
    check(type_of(0x00) == TYPE_ILLEGAL, "a zero opcode is illegal");
    check(type_of(0x7F) == TYPE_ILLEGAL, "an all ones opcode is illegal");
    check(type_of(0x0B) == TYPE_ILLEGAL, "a custom opcode is illegal");
    check(type_of(0x53) == TYPE_ILLEGAL, "a floating point opcode is illegal");
}

static void test_field_positions()
{
    // rd is 5 bits at 11:7, funct3 3 bits at 14:12, rs1 5 bits at 19:15,
    // rs2 5 bits at 24:20, funct7 7 bits at 31:25.
    uint32_t inst = make_r(0x20, 0x1F, 0x15, 0x5, 0x0A, OPCODE_OP);

    check(funct7_of(inst) == 0x20, "funct7 comes from bits 31:25");
    check(rs2_of(inst) == 0x1F, "rs2 comes from bits 24:20");
    check(rs1_of(inst) == 0x15, "rs1 comes from bits 19:15");
    check(funct3_of(inst) == 0x5, "funct3 comes from bits 14:12");
    check(rd_of(inst) == 0x0A, "rd comes from bits 11:7");
    check(opcode_of(inst) == OPCODE_OP, "the opcode comes from bits 6:0");
}

static void test_i_immediate()
{
    uint32_t positive = make_i(0x7FF, 1, F3_ADD_SUB, 2, OPCODE_OP_IMM);
    check(immediate_i(positive) == 0x7FF, "the largest positive I immediate");

    uint32_t negative = make_i(0xFFF, 1, F3_ADD_SUB, 2, OPCODE_OP_IMM);
    check(immediate_i(negative) == 0xFFFFFFFF, "an I immediate of -1 sign extends");

    uint32_t most_negative = make_i(0x800, 1, F3_ADD_SUB, 2, OPCODE_OP_IMM);
    check(immediate_i(most_negative) == 0xFFFFF800, "the most negative I immediate");
}

static void test_s_immediate()
{
    uint32_t positive = make_s(0x7FF, 2, 1, F3_WORD, OPCODE_STORE);
    check(immediate_s(positive) == 0x7FF, "the largest positive S immediate");

    uint32_t negative = make_s(0xFFF, 2, 1, F3_WORD, OPCODE_STORE);
    check(immediate_s(negative) == 0xFFFFFFFF, "an S immediate of -1 sign extends");

    // The two halves sit in different parts of the word, so a value with
    // bits in both is worth checking.
    uint32_t split = make_s(0x555, 2, 1, F3_WORD, OPCODE_STORE);
    check(immediate_s(split) == 0x555, "an S immediate reassembles from both halves");
}

static void test_b_immediate()
{
    // A branch target is always even, so bit 0 is never stored.
    uint32_t forward = make_b(8, 2, 1, F3_ADD_SUB, OPCODE_BRANCH);
    check(immediate_b(forward) == 8, "a short forward branch");

    uint32_t backward = make_b(0x1FF8, 2, 1, F3_ADD_SUB, OPCODE_BRANCH);
    check(immediate_b(backward) == 0xFFFFFFF8, "a short backward branch sign extends");

    uint32_t largest = make_b(0x0FFE, 2, 1, F3_ADD_SUB, OPCODE_BRANCH);
    check(immediate_b(largest) == 0x0FFE, "the largest forward branch");

    uint32_t most_negative = make_b(0x1000, 2, 1, F3_ADD_SUB, OPCODE_BRANCH);
    check(immediate_b(most_negative) == 0xFFFFF000, "the furthest backward branch");

    // This one has a bit set in every scattered piece.
    uint32_t scattered = make_b(0x15AA, 2, 1, F3_ADD_SUB, OPCODE_BRANCH);
    check(immediate_b(scattered) == 0xFFFFF5AA, "every scattered piece lands in place");
}

static void test_b_immediate_bit_zero_is_always_clear()
{
    uint32_t inst = make_b(0x0FFE, 2, 1, F3_ADD_SUB, OPCODE_BRANCH);
    check((immediate_b(inst) & 0x1) == 0, "a branch displacement is always even");
}

static void test_u_immediate()
{
    uint32_t inst = make_u(0x12345000, 1, OPCODE_LUI);
    check(immediate_u(inst) == 0x12345000, "a U immediate stays in the upper twenty bits");

    uint32_t top = make_u(0xFFFFF000, 1, OPCODE_LUI);
    check(immediate_u(top) == 0xFFFFF000, "the largest U immediate");

    // The low twelve bits are not part of the immediate at all.
    check((immediate_u(inst) & 0xFFF) == 0, "the low twelve bits are zero");
}

static void test_j_immediate()
{
    uint32_t forward = make_j(0x10, 1, OPCODE_JAL);
    check(immediate_j(forward) == 0x10, "a short forward jump");

    uint32_t backward = make_j(0x1FFFF0, 1, OPCODE_JAL);
    check(immediate_j(backward) == 0xFFFFFFF0, "a short backward jump sign extends");

    uint32_t largest = make_j(0x0FFFFE, 1, OPCODE_JAL);
    check(immediate_j(largest) == 0x0FFFFE, "the largest forward jump");

    uint32_t most_negative = make_j(0x100000, 1, OPCODE_JAL);
    check(immediate_j(most_negative) == 0xFFF00000, "the furthest backward jump");

    uint32_t scattered = make_j(0x0ABCDE, 1, OPCODE_JAL);
    check(immediate_j(scattered) == 0x0ABCDE, "every scattered piece lands in place");
}

static void test_j_immediate_bit_zero_is_always_clear()
{
    uint32_t inst = make_j(0x0FFFFE, 1, OPCODE_JAL);
    check((immediate_j(inst) & 0x1) == 0, "a jump displacement is always even");
}

static void test_r_type_aluops()
{
    uint8_t op = 0;

    check(aluop_for_r_type(F3_ADD_SUB, F7_BASE, true, op) && op == ALU_ADD, "ADD");
    check(aluop_for_r_type(F3_ADD_SUB, F7_ALT, true, op) && op == ALU_SUB, "SUB");
    check(aluop_for_r_type(F3_SLL, F7_BASE, true, op) && op == ALU_LEFT_SHIFT, "SLL");
    check(aluop_for_r_type(F3_SRL_SRA, F7_BASE, true, op) && op == ALU_RIGHT_SHIFT_L, "SRL");
    check(aluop_for_r_type(F3_SRL_SRA, F7_ALT, true, op) && op == ALU_RIGHT_SHIFT_A, "SRA");
    check(aluop_for_r_type(F3_XOR, F7_BASE, true, op) && op == ALU_XOR, "XOR");
    check(aluop_for_r_type(F3_OR, F7_BASE, true, op) && op == ALU_OR, "OR");
    check(aluop_for_r_type(F3_AND, F7_BASE, true, op) && op == ALU_AND, "AND");
}

static void test_funct7_breaks_the_ties()
{
    uint8_t add = 0;
    uint8_t sub = 0;

    // ADD and SUB share a funct3, so only funct7 tells them apart.
    aluop_for_r_type(F3_ADD_SUB, F7_BASE, true, add);
    aluop_for_r_type(F3_ADD_SUB, F7_ALT, true, sub);
    check(add == ALU_ADD && sub == ALU_SUB, "funct7 separates ADD from SUB");

    uint8_t srl = 0;
    uint8_t sra = 0;

    aluop_for_r_type(F3_SRL_SRA, F7_BASE, true, srl);
    aluop_for_r_type(F3_SRL_SRA, F7_ALT, true, sra);
    check(srl == ALU_RIGHT_SHIFT_L && sra == ALU_RIGHT_SHIFT_A,
          "funct7 separates SRL from SRA");

    uint8_t mul = 0;

    // And the M extension reuses funct3 zero for MUL.
    aluop_for_r_type(F3_ADD_SUB, F7_MULDIV, true, mul);
    check(mul == ALU_MUL, "funct7 separates MUL from ADD");
}

static void test_m_extension_aluops()
{
    uint8_t op = 0;

    check(aluop_for_r_type(0x0, F7_MULDIV, true, op) && op == ALU_MUL, "MUL");
    check(aluop_for_r_type(0x4, F7_MULDIV, true, op) && op == ALU_DIV, "DIV");
    check(aluop_for_r_type(0x5, F7_MULDIV, true, op) && op == ALU_DIVU, "DIVU");
    check(aluop_for_r_type(0x6, F7_MULDIV, true, op) && op == ALU_REM, "REM");
    check(aluop_for_r_type(0x7, F7_MULDIV, true, op) && op == ALU_REMU, "REMU");
}

static void test_m_extension_can_be_turned_off()
{
    uint8_t op = 0;

    check(!aluop_for_r_type(0x0, F7_MULDIV, false, op), "MUL is unsupported with -m off");
    check(!aluop_for_r_type(0x4, F7_MULDIV, false, op), "DIV is unsupported with -m off");

    // The base instructions still work.
    check(aluop_for_r_type(F3_ADD_SUB, F7_BASE, false, op) && op == ALU_ADD,
          "ADD still works with -m off");
}

static void test_op_imm_aluops()
{
    uint8_t op = 0;

    uint32_t addi = make_i(5, 1, F3_ADD_SUB, 2, OPCODE_OP_IMM);
    check(aluop_for_op_imm(addi, F3_ADD_SUB, op) && op == ALU_ADD, "ADDI");

    uint32_t xori = make_i(5, 1, F3_XOR, 2, OPCODE_OP_IMM);
    check(aluop_for_op_imm(xori, F3_XOR, op) && op == ALU_XOR, "XORI");

    // SLLI, SRLI, and SRAI carry the funct7 bits above their five bit
    // shift amount, which is how SRAI is told from SRLI.
    uint32_t slli = make_i(0x005, 1, F3_SLL, 2, OPCODE_OP_IMM);
    check(aluop_for_op_imm(slli, F3_SLL, op) && op == ALU_LEFT_SHIFT, "SLLI");

    uint32_t srli = make_i(0x005, 1, F3_SRL_SRA, 2, OPCODE_OP_IMM);
    check(aluop_for_op_imm(srli, F3_SRL_SRA, op) && op == ALU_RIGHT_SHIFT_L, "SRLI");

    uint32_t srai = make_i(0x405, 1, F3_SRL_SRA, 2, OPCODE_OP_IMM);
    check(aluop_for_op_imm(srai, F3_SRL_SRA, op) && op == ALU_RIGHT_SHIFT_A, "SRAI");
}

static void test_loads_and_stores_force_add()
{
    uint8_t op = 0;

    uint32_t lw = make_i(16, 1, F3_WORD, 2, OPCODE_LOAD);
    check(aluop_of(lw, OPCODE_LOAD, TYPE_I, true, op) && op == ALU_ADD,
          "a load adds the base to the offset");

    uint32_t sw = make_s(16, 2, 1, F3_WORD, OPCODE_STORE);
    check(aluop_of(sw, OPCODE_STORE, TYPE_S, true, op) && op == ALU_ADD,
          "a store adds the base to the offset");

    // funct3 is the access size here, not an operation, so it must not
    // change which operation is chosen.
    uint32_t lb = make_i(16, 1, F3_BYTE, 2, OPCODE_LOAD);
    check(aluop_of(lb, OPCODE_LOAD, TYPE_I, true, op) && op == ALU_ADD,
          "a byte load still adds");
}

static void test_branches_use_sub()
{
    uint8_t op = 0;

    uint32_t beq = make_b(8, 2, 1, 0x0, OPCODE_BRANCH);
    check(aluop_of(beq, OPCODE_BRANCH, TYPE_B, true, op) && op == ALU_SUB,
          "a branch compares by subtracting");

    uint32_t blt = make_b(8, 2, 1, 0x4, OPCODE_BRANCH);
    check(aluop_of(blt, OPCODE_BRANCH, TYPE_B, true, op) && op == ALU_SUB,
          "every branch condition uses the same subtraction");
}

static void test_r_type_operands()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 100);
    hart.registers().write(6, 200);

    // add x7, x5, x6
    uint32_t inst = make_r(F7_BASE, 6, 5, F3_ADD_SUB, 7, OPCODE_OP);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(!illegal, "an R type instruction is legal");
    check(out.left == 100, "the left operand comes from rs1");
    check(out.right == 200, "the right operand comes from rs2");
    check(out.rd == 7, "rd is kept");
    check(out.aluop == ALU_ADD, "the operation is ADD");
    check(out.memop == MEMOP_NONE, "no memory is touched");
}

static void test_i_type_operands()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 100);
    hart.registers().write(6, 999);

    // addi x7, x5, -4
    uint32_t inst = make_i(0xFFC, 5, F3_ADD_SUB, 7, OPCODE_OP_IMM);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(!illegal, "an I type instruction is legal");
    check(out.left == 100, "the left operand comes from rs1");
    check(out.right == 0xFFFFFFFC, "the right operand is the sign extended immediate");
    check(out.right != 999, "and not a register value");
    check(out.rd == 7, "rd is kept");
}

static void test_shift_immediates_are_masked_to_five_bits()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 1);

    // srai x7, x5, 3 carries 0x400 in the upper immediate bits, which must
    // not end up in the shift amount
    uint32_t srai = make_i(0x403, 5, F3_SRL_SRA, 7, OPCODE_OP_IMM);

    bool illegal = false;
    Instruction out = decode_one(hart, srai, 0x1000, true, illegal);

    check(out.right == 3, "the shift amount is only the low five bits");
    check(out.aluop == ALU_RIGHT_SHIFT_A, "and the upper bits still choose SRAI");

    // A plain ADDI keeps all twelve bits of its immediate.
    uint32_t addi = make_i(0x403, 5, F3_ADD_SUB, 7, OPCODE_OP_IMM);
    out = decode_one(hart, addi, 0x1000, true, illegal);

    check(out.right == 0x403, "a non-shift immediate is not masked");
}

static void test_s_type_operands()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 0x2000); // base address
    hart.registers().write(6, 0xABCD); // value to store

    // sw x6, 16(x5)
    uint32_t inst = make_s(16, 6, 5, F3_WORD, OPCODE_STORE);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(!illegal, "an S type instruction is legal");
    check(out.left == 0x2000, "the base address comes from rs1");
    check(out.right == 16, "the offset is the immediate");
    check(out.disp == 0xABCD, "the value being stored comes from rs2");
    check(out.rd == 0, "rd is zeroed, since a store writes no register");
    check(out.memop == (MEMOP_STORE | MEMOP_WORD), "a word store");
}

static void test_store_value_comes_from_rs2_not_rs1()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 0x1111);
    hart.registers().write(6, 0x2222);

    uint32_t inst = make_s(0, 6, 5, F3_WORD, OPCODE_STORE);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(out.disp == 0x2222, "the stored value is rs2");
    check(out.left == 0x1111, "and the base is rs1, not the other way around");
}

static void test_b_type_operands()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 42);
    hart.registers().write(6, 42);

    // beq x5, x6, +16
    uint32_t inst = make_b(16, 6, 5, 0x0, OPCODE_BRANCH);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(!illegal, "a B type instruction is legal");
    check(out.left == 42, "the left operand comes from rs1");
    check(out.right == 42, "the right operand comes from rs2");
    check(out.disp == 16, "the displacement is the immediate");
    check(out.rd == 0, "rd is zeroed, since a branch writes no register");
    check(out.aluop == ALU_SUB, "a branch subtracts to compare");
}

static void test_lui_adds_to_zero()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // lui x7, 0x12345
    uint32_t inst = make_u(0x12345000, 7, OPCODE_LUI);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(!illegal, "LUI is legal");
    check(out.left == 0, "LUI adds the upper immediate to zero");
    check(out.right == 0x12345000, "and the immediate sits in the upper twenty bits");
    check(out.rd == 7, "rd is kept");
    check(out.aluop == ALU_ADD, "the operation is ADD");
}

static void test_auipc_adds_to_its_own_pc()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // auipc x7, 0x1000 sitting at address 0x24F0
    uint32_t inst = make_u(0x00001000, 7, OPCODE_AUIPC);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x24F0, true, illegal);

    check(!illegal, "AUIPC is legal");
    check(out.left == 0x24F0, "AUIPC adds to the address of the AUIPC itself");
    check(out.left != 0x24F4, "not the address of the instruction after it");
    check(out.right == 0x00001000, "the upper immediate is the other operand");
}

static void test_jal_is_pc_relative()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // jal x1, +256 sitting at address 0x1000
    uint32_t inst = make_j(256, 1, OPCODE_JAL);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(!illegal, "JAL is legal");
    check(out.left == 0x1000, "JAL works from its own address");
    check(out.disp == 256, "the displacement is the immediate");
    check(out.rd == 1, "the return address register is kept");
}

static void test_jalr_is_register_relative()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(1, 0x8000);

    // jalr x0, 4(x1) sitting at address 0x1000
    uint32_t inst = make_i(4, 1, 0x0, 0, OPCODE_JALR);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x1000, true, illegal);

    check(!illegal, "JALR is legal");
    check(out.left == 0x8000, "JALR works from rs1");
    check(out.left != 0x1000, "not from its own PC");
    check(out.right == 4, "and adds the immediate to it");
    check(out.aluop == ALU_ADD, "the target is a sum");
}

static void test_load_memop()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool illegal = false;

    uint32_t lb = make_i(0, 1, F3_BYTE, 2, OPCODE_LOAD);
    check(decode_one(hart, lb, 0, true, illegal).memop == (MEMOP_LOAD | MEMOP_BYTE),
          "LB is a byte load");

    uint32_t lh = make_i(0, 1, F3_HALFWORD, 2, OPCODE_LOAD);
    check(decode_one(hart, lh, 0, true, illegal).memop == (MEMOP_LOAD | MEMOP_HALFWORD),
          "LH is a halfword load");

    uint32_t lw = make_i(0, 1, F3_WORD, 2, OPCODE_LOAD);
    check(decode_one(hart, lw, 0, true, illegal).memop == (MEMOP_LOAD | MEMOP_WORD),
          "LW is a word load");

    uint32_t lbu = make_i(0, 1, F3_BYTE_UNSIGNED, 2, OPCODE_LOAD);
    check(decode_one(hart, lbu, 0, true, illegal).memop == (MEMOP_LOAD | MEMOP_BYTE),
          "LBU is a byte load too");
}

static void test_store_memop()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool illegal = false;

    uint32_t sb = make_s(0, 2, 1, F3_BYTE, OPCODE_STORE);
    check(decode_one(hart, sb, 0, true, illegal).memop == (MEMOP_STORE | MEMOP_BYTE),
          "SB is a byte store");

    uint32_t sh = make_s(0, 2, 1, F3_HALFWORD, OPCODE_STORE);
    check(decode_one(hart, sh, 0, true, illegal).memop == (MEMOP_STORE | MEMOP_HALFWORD),
          "SH is a halfword store");

    uint32_t sw = make_s(0, 2, 1, F3_WORD, OPCODE_STORE);
    check(decode_one(hart, sw, 0, true, illegal).memop == (MEMOP_STORE | MEMOP_WORD),
          "SW is a word store");
}

static void test_illegal_instructions_are_flagged()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    bool illegal = false;

    decode_one(hart, 0x00000000, 0, true, illegal);
    check(illegal, "an all zero word is illegal");

    decode_one(hart, 0xFFFFFFFF, 0, true, illegal);
    check(illegal, "an all ones word is illegal");

    // A floating point opcode is well formed but unsupported here.
    decode_one(hart, 0x00000053, 0, true, illegal);
    check(illegal, "an unsupported opcode is illegal");

    // And one that is supported is not.
    uint32_t nop = make_i(0, 0, F3_ADD_SUB, 0, OPCODE_OP_IMM);
    decode_one(hart, nop, 0, true, illegal);
    check(!illegal, "a NOP is legal");
}

static void test_m_instructions_are_illegal_when_disabled()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // mul x7, x5, x6
    uint32_t mul = make_r(F7_MULDIV, 6, 5, 0x0, 7, OPCODE_OP);

    bool illegal = false;

    decode_one(hart, mul, 0, true, illegal);
    check(!illegal, "MUL is legal with the M extension on");

    decode_one(hart, mul, 0, false, illegal);
    check(illegal, "and illegal with it off");
}

static void test_instruction_and_pc_carry_forward()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    uint32_t inst = make_r(F7_BASE, 6, 5, F3_ADD_SUB, 7, OPCODE_OP);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0x24F0, true, illegal);

    check(out.inst == inst, "the instruction word carries through decode");
    check(out.pc == 0x24F0, "and so does the address it came from");
}

static void test_x0_reads_as_zero_through_decode()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    // add x7, x0, x0
    uint32_t inst = make_r(F7_BASE, 0, 0, F3_ADD_SUB, 7, OPCODE_OP);

    bool illegal = false;
    Instruction out = decode_one(hart, inst, 0, true, illegal);

    check(out.left == 0 && out.right == 0, "reading x0 through decode gives zero");
}

static void test_latch_is_not_written_until_the_falling_edge()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    uint32_t inst = make_r(F7_BASE, 6, 5, F3_ADD_SUB, 7, OPCODE_OP);

    Instruction from_fetch;
    from_fetch.inst = inst;
    from_fetch.pc = 0x1000;

    PipelineLatch in;
    in.write(from_fetch);
    in.swap();

    PipelineLatch out;
    Decode decode(hart, true);

    decode.rising(in);
    check(out.read().inst == NOP_INSTRUCTION,
          "what execute reads is unchanged during the rising edge");

    decode.falling(out);
    check(out.read().inst == NOP_INSTRUCTION, "and still unchanged until the swap");

    out.swap();
    check(out.read().inst == inst, "the decoded instruction appears after the swap");
}

static void test_fetch_and_decode_run_together()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    hart.registers().write(5, 10);
    hart.registers().write(6, 20);

    // add x7, x5, x6
    uint32_t inst = make_r(F7_BASE, 6, 5, F3_ADD_SUB, 7, OPCODE_OP);
    machine.memory().write(0x100, 4, inst);
    hart.set_program_counter(0x100);

    Fetch fetch(hart, 64, 0);
    Decode decode(hart, true);

    PipelineLatch to_decode;
    PipelineLatch to_execute;

    // first clock: fetch reads the instruction
    fetch.rising();
    decode.rising(to_decode);
    fetch.falling(to_decode);
    decode.falling(to_execute);
    to_decode.swap();
    to_execute.swap();

    // second clock: decode sees what fetch handed over
    fetch.rising();
    decode.rising(to_decode);
    fetch.falling(to_decode);
    decode.falling(to_execute);
    to_decode.swap();
    to_execute.swap();

    const Instruction &out = to_execute.read();

    check(out.inst == inst, "the instruction reaches execute two clocks later");
    check(out.left == 10, "with its operands read from the register file");
    check(out.right == 20, "both of them");
    check(out.pc == 0x100, "and the address it was fetched from");
}

int main()
{
    test_opcode_extraction();
    test_type_classification();
    test_jalr_is_i_type_not_j();
    test_unknown_opcodes_are_illegal();
    test_field_positions();

    test_i_immediate();
    test_s_immediate();
    test_b_immediate();
    test_b_immediate_bit_zero_is_always_clear();
    test_u_immediate();
    test_j_immediate();
    test_j_immediate_bit_zero_is_always_clear();

    test_r_type_aluops();
    test_funct7_breaks_the_ties();
    test_m_extension_aluops();
    test_m_extension_can_be_turned_off();
    test_op_imm_aluops();
    test_loads_and_stores_force_add();
    test_branches_use_sub();

    test_r_type_operands();
    test_i_type_operands();
    test_shift_immediates_are_masked_to_five_bits();
    test_s_type_operands();
    test_store_value_comes_from_rs2_not_rs1();
    test_b_type_operands();

    test_lui_adds_to_zero();
    test_auipc_adds_to_its_own_pc();
    test_jal_is_pc_relative();
    test_jalr_is_register_relative();

    test_load_memop();
    test_store_memop();

    test_illegal_instructions_are_flagged();
    test_m_instructions_are_illegal_when_disabled();
    test_instruction_and_pc_carry_forward();
    test_x0_reads_as_zero_through_decode();
    test_latch_is_not_written_until_the_falling_edge();
    test_fetch_and_decode_run_together();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}