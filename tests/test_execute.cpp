/**
 * Name: Philip Marino
 * Date: November 5, 2026
 * Synopsis: Unit tests for the execute stage. Covers all thirteen ALU
 *           operations, the signed and unsigned splits, the divide cases
 *           RISC-V defines where C++ leaves them undefined, shift amounts
 *           past 31, the NZCV flags off the wide add, the six branch
 *           conditions and set-less-than at the unsigned boundary, operand
 *           forwarding from both latches, and branch resolution.
 */

#include "../src/execute.cpp"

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

// builds an instruction the way decode would have left it
static Instruction make_op(uint8_t aluop, uint32_t left, uint32_t right,
                           uint32_t inst_word)
{
    Instruction in;
    in.aluop = aluop;
    in.left = left;
    in.right = right;
    in.inst = inst_word;

    return in;
}

// an R type word with no register numbers, for the plain ALU tests
static uint32_t r_word(uint32_t funct7, uint32_t funct3)
{
    return (funct7 << 25) | (funct3 << 12) | OPCODE_OP;
}

// an R type word with real register numbers, for the forwarding tests
static uint32_t r_type(uint32_t funct7, uint32_t rs2, uint32_t rs1,
                       uint32_t funct3, uint32_t rd)
{
    return (funct7 << 25) | (rs2 << 20) | (rs1 << 15) |
           (funct3 << 12) | (rd << 7) | OPCODE_OP;
}

// a branch word
static uint32_t b_type(uint32_t rs2, uint32_t rs1, uint32_t funct3)
{
    return (rs2 << 20) | (rs1 << 15) | (funct3 << 12) | OPCODE_BRANCH;
}

// runs the ALU and hands back just the result
static uint32_t run(uint8_t aluop, uint32_t left, uint32_t right, uint32_t inst_word)
{
    Instruction in = make_op(aluop, left, right, inst_word);
    Flags flags;

    return alu_execute(in, flags);
}

// runs the ALU and hands back the flags
static Flags run_flags(uint8_t aluop, uint32_t left, uint32_t right, uint32_t inst_word)
{
    Instruction in = make_op(aluop, left, right, inst_word);
    Flags flags;

    alu_execute(in, flags);
    return flags;
}

// a one HART machine for the stage tests
static MachineConfig small_machine()
{
    MachineConfig config;
    config.memory_size = 4096;
    config.hart_count = 1;

    return config;
}

// puts an instruction into a latch the way a stage would have
static void load_latch(PipelineLatch &latch, const Instruction &in)
{
    latch.write(in);
    latch.swap();
}

// an instruction that already ran, sitting in a latch ahead of execute
static Instruction finished(uint32_t inst, uint8_t rd, uint32_t result)
{
    Instruction in;
    in.inst = inst;
    in.rd = rd;
    in.result = result;

    return in;
}

static void test_add()
{
    uint32_t word = r_word(F7_BASE, F3_ADD_SUB);

    check(run(ALU_ADD, 2, 3, word) == 5, "two plus three");
    check(run(ALU_ADD, 0, 0, word) == 0, "zero plus zero");
    check(run(ALU_ADD, 0xFFFFFFFF, 1, word) == 0, "adding one to all ones wraps to zero");
    check(run(ALU_ADD, 100, 0xFFFFFF9C, word) == 0, "adding a negative");
}

static void test_sub()
{
    uint32_t word = r_word(F7_ALT, F3_ADD_SUB);

    check(run(ALU_SUB, 5, 3, word) == 2, "five minus three");
    check(run(ALU_SUB, 3, 5, word) == 0xFFFFFFFE, "three minus five is negative two");
    check(run(ALU_SUB, 0, 0, word) == 0, "zero minus zero");
    check(run(ALU_SUB, 0, 1, word) == 0xFFFFFFFF, "zero minus one wraps");
}

static void test_bitwise()
{
    check(run(ALU_AND, 0xF0F0F0F0, 0xFF00FF00, r_word(F7_BASE, F3_AND)) == 0xF000F000,
          "bitwise and");

    check(run(ALU_OR, 0xF0F0F0F0, 0x0F0F0F0F, r_word(F7_BASE, F3_OR)) == 0xFFFFFFFF,
          "bitwise or");

    check(run(ALU_XOR, 0xFFFFFFFF, 0x0F0F0F0F, r_word(F7_BASE, F3_XOR)) == 0xF0F0F0F0,
          "bitwise xor");
}

static void test_left_shift()
{
    uint32_t word = r_word(F7_BASE, F3_SLL);

    check(run(ALU_LEFT_SHIFT, 1, 0, word) == 1, "shifting by zero leaves it alone");
    check(run(ALU_LEFT_SHIFT, 1, 4, word) == 16, "one shifted left four times");
    check(run(ALU_LEFT_SHIFT, 1, 31, word) == 0x80000000, "shifting into the sign bit");
    check(run(ALU_LEFT_SHIFT, 0xFFFFFFFF, 4, word) == 0xFFFFFFF0, "bits fall off the top");
}

static void test_logical_right_shift()
{
    uint32_t word = r_word(F7_BASE, F3_SRL_SRA);

    check(run(ALU_RIGHT_SHIFT_L, 16, 4, word) == 1, "sixteen shifted right four times");
    check(run(ALU_RIGHT_SHIFT_L, 0x80000000, 31, word) == 1, "the sign bit walks down");

    // a logical shift brings in zeros no matter what the sign bit was
    check(run(ALU_RIGHT_SHIFT_L, 0xFFFFFFFF, 4, word) == 0x0FFFFFFF,
          "a logical shift fills with zeros");
}

static void test_arithmetic_right_shift()
{
    uint32_t word = r_word(F7_ALT, F3_SRL_SRA);

    check(run(ALU_RIGHT_SHIFT_A, 16, 4, word) == 1, "a positive value shifts like any other");

    // an arithmetic shift copies the sign bit down
    check(run(ALU_RIGHT_SHIFT_A, 0xFFFFFFFF, 4, word) == 0xFFFFFFFF,
          "negative one stays negative one");

    check(run(ALU_RIGHT_SHIFT_A, 0x80000000, 4, word) == 0xF8000000,
          "the sign bit fills in behind");

    check(run(ALU_RIGHT_SHIFT_A, 0x80000000, 31, word) == 0xFFFFFFFF,
          "shifting all the way leaves all ones");

    check(run(ALU_RIGHT_SHIFT_A, 0xFFFFFFF0, 0, word) == 0xFFFFFFF0,
          "shifting by zero leaves it alone");
}

static void test_shift_amounts_are_masked()
{
    // only the low five bits of the amount are used, so shifting by 32 is
    // the same as not shifting at all
    check(run(ALU_LEFT_SHIFT, 1, 32, r_word(F7_BASE, F3_SLL)) == 1,
          "a left shift of 32 is a shift of 0");

    check(run(ALU_LEFT_SHIFT, 1, 36, r_word(F7_BASE, F3_SLL)) == 16,
          "a left shift of 36 is a shift of 4");

    check(run(ALU_RIGHT_SHIFT_L, 16, 32, r_word(F7_BASE, F3_SRL_SRA)) == 16,
          "a logical right shift of 32 is a shift of 0");

    check(run(ALU_RIGHT_SHIFT_A, 0xFFFFFFF0, 32, r_word(F7_ALT, F3_SRL_SRA)) == 0xFFFFFFF0,
          "an arithmetic right shift of 32 is a shift of 0");
}

static void test_multiply()
{
    uint32_t word = r_word(F7_MULDIV, F3_MUL);

    check(run(ALU_MUL, 6, 7, word) == 42, "six times seven");
    check(run(ALU_MUL, 0, 1000, word) == 0, "anything times zero");

    // MUL keeps the low 32 bits, so a product that overflows wraps
    check(run(ALU_MUL, 0x10000, 0x10000, word) == 0,
          "a product that overflows keeps the low half");

    check(run(ALU_MUL, 0xFFFFFFFF, 2, word) == 0xFFFFFFFE, "negative one times two");
}

static void test_multiply_high_signed()
{
    uint32_t word = r_word(F7_MULDIV, F3_MULH);

    // 0x10000 squared is 0x100000000, whose upper half is 1
    check(run(ALU_MUL, 0x10000, 0x10000, word) == 1, "the upper half of a product");

    // -1 times -1 is 1, so the upper half is 0
    check(run(ALU_MUL, 0xFFFFFFFF, 0xFFFFFFFF, word) == 0,
          "negative one times negative one has an empty upper half");

    // -1 times 2 is -2, whose upper half is all ones
    check(run(ALU_MUL, 0xFFFFFFFF, 2, word) == 0xFFFFFFFF,
          "a negative product has all ones above it");
}

static void test_multiply_high_unsigned()
{
    uint32_t word = r_word(F7_MULDIV, F3_MULHU);

    // read as unsigned, 0xFFFFFFFF squared has 0xFFFFFFFE on top
    check(run(ALU_MUL, 0xFFFFFFFF, 0xFFFFFFFF, word) == 0xFFFFFFFE,
          "the upper half of an unsigned product");

    check(run(ALU_MUL, 0x10000, 0x10000, word) == 1, "a small unsigned product");
}

static void test_multiply_high_signed_unsigned()
{
    uint32_t word = r_word(F7_MULDIV, F3_MULHSU);

    // -1 signed times 0xFFFFFFFF unsigned is a large negative number
    check(run(ALU_MUL, 0xFFFFFFFF, 0xFFFFFFFF, word) == 0xFFFFFFFF,
          "a signed times unsigned product");

    check(run(ALU_MUL, 2, 0x80000000, word) == 1,
          "two times a value with its top bit set");
}

static void test_signed_division()
{
    uint32_t word = r_word(F7_MULDIV, F3_DIV);

    check(run(ALU_DIV, 100, 7, word) == 14, "a hundred divided by seven");
    check(run(ALU_DIV, 0xFFFFFF9C, 7, word) == 0xFFFFFFF2, "a negative dividend");

    // -100 / -7 is 14
    check(run(ALU_DIV, 0xFFFFFF9C, 0xFFFFFFF9, word) == 14, "two negatives");
}

static void test_unsigned_division()
{
    uint32_t word = r_word(F7_MULDIV, F3_DIVU);

    check(run(ALU_DIVU, 100, 7, word) == 14, "a hundred divided by seven");

    // read as unsigned, 0xFFFFFFFF is huge rather than -1
    check(run(ALU_DIVU, 0xFFFFFFFF, 2, word) == 0x7FFFFFFF,
          "an unsigned divide treats the top bit as value");
}

static void test_division_by_zero()
{
    // RISC-V says dividing by zero gives all ones rather than trapping
    check(run(ALU_DIV, 100, 0, r_word(F7_MULDIV, F3_DIV)) == 0xFFFFFFFF,
          "a signed divide by zero gives all ones");

    check(run(ALU_DIVU, 100, 0, r_word(F7_MULDIV, F3_DIVU)) == 0xFFFFFFFF,
          "an unsigned divide by zero gives all ones");

    check(run(ALU_DIV, 0, 0, r_word(F7_MULDIV, F3_DIV)) == 0xFFFFFFFF,
          "even zero divided by zero");
}

static void test_division_overflow()
{
    // the most negative value divided by -1 has no positive answer, and
    // RISC-V says to give back the dividend
    check(run(ALU_DIV, 0x80000000, 0xFFFFFFFF, r_word(F7_MULDIV, F3_DIV)) == 0x80000000,
          "the most negative value divided by negative one");

    check(run(ALU_REM, 0x80000000, 0xFFFFFFFF, r_word(F7_MULDIV, F3_REM)) == 0,
          "and its remainder is zero");
}

static void test_signed_remainder()
{
    uint32_t word = r_word(F7_MULDIV, F3_REM);

    check(run(ALU_REM, 100, 7, word) == 2, "a hundred mod seven");

    // the remainder takes the sign of the dividend
    check(run(ALU_REM, 0xFFFFFF9C, 7, word) == 0xFFFFFFFE,
          "a negative dividend gives a negative remainder");

    check(run(ALU_REM, 100, 0xFFFFFFF9, word) == 2,
          "a negative divisor does not change the sign");
}

static void test_unsigned_remainder()
{
    uint32_t word = r_word(F7_MULDIV, F3_REMU);

    check(run(ALU_REMU, 100, 7, word) == 2, "a hundred mod seven");
    check(run(ALU_REMU, 0xFFFFFFFF, 2, word) == 1, "an unsigned remainder");
}

static void test_remainder_by_zero()
{
    // RISC-V says the remainder of a divide by zero is the dividend
    check(run(ALU_REM, 100, 0, r_word(F7_MULDIV, F3_REM)) == 100,
          "a signed remainder by zero gives back the dividend");

    check(run(ALU_REMU, 100, 0, r_word(F7_MULDIV, F3_REMU)) == 100,
          "and so does an unsigned one");
}

static void test_zero_flag()
{
    uint32_t add = r_word(F7_BASE, F3_ADD_SUB);
    uint32_t sub = r_word(F7_ALT, F3_ADD_SUB);

    check(run_flags(ALU_ADD, 0, 0, add).z, "zero plus zero sets Z");
    check(!run_flags(ALU_ADD, 1, 0, add).z, "a nonzero result clears Z");
    check(run_flags(ALU_SUB, 5, 5, sub).z, "subtracting equal values sets Z");
    check(!run_flags(ALU_SUB, 5, 4, sub).z, "and unequal ones clear it");
}

static void test_negative_flag()
{
    uint32_t add = r_word(F7_BASE, F3_ADD_SUB);
    uint32_t sub = r_word(F7_ALT, F3_ADD_SUB);

    check(run_flags(ALU_SUB, 3, 5, sub).n, "a negative difference sets N");
    check(!run_flags(ALU_SUB, 5, 3, sub).n, "a positive one clears it");
    check(run_flags(ALU_ADD, 0x7FFFFFFF, 1, add).n, "an add that lands in the sign bit sets N");
}

static void test_carry_flag_on_add()
{
    uint32_t add = r_word(F7_BASE, F3_ADD_SUB);

    check(run_flags(ALU_ADD, 0xFFFFFFFF, 1, add).c, "an add that wraps sets C");
    check(!run_flags(ALU_ADD, 1, 1, add).c, "one that does not leaves it clear");
    check(run_flags(ALU_ADD, 0x80000000, 0x80000000, add).c, "two large values carry out");
}

static void test_carry_flag_on_subtract()
{
    uint32_t sub = r_word(F7_ALT, F3_ADD_SUB);

    // C is set when there was no borrow, so a >= b unsigned
    check(run_flags(ALU_SUB, 5, 3, sub).c, "five minus three does not borrow");
    check(run_flags(ALU_SUB, 5, 5, sub).c, "neither does subtracting equals");
    check(!run_flags(ALU_SUB, 3, 5, sub).c, "three minus five does borrow");

    check(run_flags(ALU_SUB, 0xFFFFFFFF, 0, sub).c,
          "the largest unsigned value minus zero does not borrow");

    check(!run_flags(ALU_SUB, 0, 0xFFFFFFFF, sub).c,
          "but zero minus it does");
}

static void test_overflow_flag_on_add()
{
    uint32_t add = r_word(F7_BASE, F3_ADD_SUB);

    // two positives adding to a negative overflowed
    check(run_flags(ALU_ADD, 0x7FFFFFFF, 1, add).v, "the largest positive plus one overflows");

    // two negatives adding to a positive also overflowed
    check(run_flags(ALU_ADD, 0x80000000, 0x80000000, add).v,
          "the most negative plus itself overflows");

    check(!run_flags(ALU_ADD, 1, 1, add).v, "a small add does not overflow");
    check(!run_flags(ALU_ADD, 0xFFFFFFFF, 1, add).v,
          "wrapping to zero is a carry, not an overflow");
}

static void test_overflow_flag_on_subtract()
{
    uint32_t sub = r_word(F7_ALT, F3_ADD_SUB);

    // a large positive minus a large negative overflows
    check(run_flags(ALU_SUB, 0x7FFFFFFF, 0xFFFFFFFF, sub).v,
          "the largest positive minus negative one overflows");

    check(run_flags(ALU_SUB, 0x80000000, 1, sub).v,
          "the most negative minus one overflows");

    check(!run_flags(ALU_SUB, 5, 3, sub).v, "a small subtract does not overflow");
    check(!run_flags(ALU_SUB, 3, 5, sub).v, "and neither does a negative result");
}

static void test_slt()
{
    uint32_t word = r_word(F7_BASE, F3_SLT);

    check(run(ALU_SUB, 3, 5, word) == 1, "three is less than five");
    check(run(ALU_SUB, 5, 3, word) == 0, "five is not");
    check(run(ALU_SUB, 5, 5, word) == 0, "and neither is a value against itself");

    check(run(ALU_SUB, 0xFFFFFFFF, 1, word) == 1, "negative one is less than one");
    check(run(ALU_SUB, 1, 0xFFFFFFFF, word) == 0, "one is not less than negative one");

    // the subtraction here overflows, which is what V is for
    check(run(ALU_SUB, 0x80000000, 1, word) == 1,
          "the most negative value is less than one");
}

static void test_sltu()
{
    uint32_t word = r_word(F7_BASE, F3_SLTU);

    check(run(ALU_SUB, 3, 5, word) == 1, "three is below five");
    check(run(ALU_SUB, 5, 3, word) == 0, "five is not");

    // unsigned, 0xFFFFFFFF is the largest value
    check(run(ALU_SUB, 1, 0xFFFFFFFF, word) == 1, "one is below the largest unsigned value");
    check(run(ALU_SUB, 0xFFFFFFFF, 1, word) == 0, "and it is not below one");

    check(run(ALU_SUB, 0, 1, word) == 1, "zero is below one");
    check(run(ALU_SUB, 0, 0, word) == 0, "and not below itself");
}

static void test_slti_and_sltiu()
{
    // the immediate forms work the same way, under a different opcode
    uint32_t slti = (F3_SLT << 12) | OPCODE_OP_IMM;
    uint32_t sltiu = (F3_SLTU << 12) | OPCODE_OP_IMM;

    check(run(ALU_SUB, 3, 5, slti) == 1, "SLTI compares signed");
    check(run(ALU_SUB, 0xFFFFFFFF, 1, slti) == 1, "SLTI sees negative one as small");

    check(run(ALU_SUB, 3, 5, sltiu) == 1, "SLTIU compares unsigned");
    check(run(ALU_SUB, 0xFFFFFFFF, 1, sltiu) == 0, "SLTIU sees it as large");
}

static void test_plain_sub_is_not_a_comparison()
{
    // a real SUB has funct3 of zero, so it gives back the difference
    uint32_t word = r_word(F7_ALT, F3_ADD_SUB);

    check(run(ALU_SUB, 3, 5, word) == 0xFFFFFFFE,
          "SUB gives the difference rather than a condition bit");
}

static void test_load_and_store_addresses()
{
    // decode forces both to ADD, so the ALU just adds the base to the
    // offset without looking at the instruction
    uint32_t lw = (F3_WORD << 12) | OPCODE_LOAD;
    check(run(ALU_ADD, 0x2000, 16, lw) == 0x2010, "a load address");

    uint32_t sw = (F3_WORD << 12) | OPCODE_STORE;
    check(run(ALU_ADD, 0x2000, 16, sw) == 0x2010, "a store address");

    // a negative offset walks backward
    check(run(ALU_ADD, 0x2000, 0xFFFFFFF0, lw) == 0x1FF0, "a negative offset");
}

static void test_flags_start_clean()
{
    // an operation that sets no flags should not leave old ones behind
    Flags flags = run_flags(ALU_AND, 0, 0, r_word(F7_BASE, F3_AND));

    check(!flags.n && !flags.z && !flags.c && !flags.v,
          "a bitwise operation leaves the flags alone");
}

static void test_no_forwarding_when_nothing_matches()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // an instruction writing x9, which this one does not read
    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 9), 9, 999));

    // add x7, x5, x6 with its operands already read
    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 10;
    in.right = 20;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 30, "the register file values are used");
}

static void test_forwards_from_the_nearer_latch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // the instruction one step ahead wrote x5
    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 5), 5, 100));

    // add x7, x5, x6, where decode read a stale x5
    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 0; // stale
    in.right = 20;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 120, "the newer value is used for rs1");
}

static void test_forwards_from_the_farther_latch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // nothing useful one step ahead, but two steps ahead wrote x6
    load_latch(mem_wb, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 6), 6, 50));

    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 10;
    in.right = 0; // stale
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 60, "the two step ahead value is used for rs2");
}

static void test_nearer_latch_wins()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // both wrote x5, and the nearer one is more recent
    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 5), 5, 100));
    load_latch(mem_wb, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 5), 5, 55));

    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 0;
    in.right = 0;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 100, "the nearer latch wins when both match");
    check(execute.current().result != 55, "the older value does not");
}

static void test_both_operands_can_forward()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 5), 5, 7));
    load_latch(mem_wb, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 6), 6, 3));

    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 0;
    in.right = 0;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 10, "both sources forward from different latches");
}

static void test_x0_never_forwards()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // an instruction whose rd is x0 produces nothing worth forwarding
    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 0), 0, 999));

    // add x7, x0, x6
    Instruction in;
    in.inst = r_type(F7_BASE, 6, 0, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 0;
    in.right = 5;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 5, "nothing is forwarded for x0");
}

static void test_branches_and_stores_do_not_forward()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // a branch sitting in the latch. its rd bits hold part of an
    // immediate rather than a register, so nothing forwards from it
    Instruction branch;
    branch.inst = b_type(6, 5, 0x0);
    branch.rd = 0;
    branch.result = 999;
    load_latch(ex_mem, branch);

    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 10;
    in.right = 20;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 30, "a branch forwards nothing");
}

static void test_immediate_operand_is_not_forwarded()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // addi x7, x5, 6 has the value 6 in the bits where rs2 would be, so
    // an instruction writing x6 must not be mistaken for a producer
    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 6), 6, 999));

    Instruction in;
    in.inst = (6 << 20) | (5 << 15) | (F3_ADD_SUB << 12) | (7 << 7) | OPCODE_OP_IMM;
    in.aluop = ALU_ADD;
    in.left = 10;
    in.right = 6; // the immediate
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().result == 16, "an immediate is left alone");
}

static void test_store_value_forwards()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // an instruction just wrote x6, which is the value this store writes
    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 6), 6, 0xABCD));

    // sw x6, 0(x5). the value lives in disp, not right
    Instruction in;
    in.inst = (6 << 20) | (5 << 15) | (F3_WORD << 12) | OPCODE_STORE;
    in.aluop = ALU_ADD;
    in.left = 0x2000;
    in.right = 0;
    in.disp = 0; // stale
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().disp == 0xABCD, "the stored value picks up the newer one");
    check(execute.current().result == 0x2000, "and the address is still the base plus offset");
}

static void test_atomic_value_forwards()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // an instruction just wrote x6, which is the value this atomic uses
    load_latch(ex_mem, finished(r_type(F7_BASE, 0, 0, F3_ADD_SUB, 6), 6, 0xABCD));

    // amoswap.w x7, x6, (x5). like a store, the value lives in disp
    Instruction in;
    in.inst = (0x01 << 27) | (6 << 20) | (5 << 15) | (F3_WORD << 12) | (7 << 7) | OPCODE_AMO;
    in.aluop = ALU_ADD;
    in.left = 0x2000;
    in.right = 0;
    in.disp = 0; // stale
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.current().disp == 0xABCD, "an atomic's value picks up the newer one");
    check(execute.current().result == 0x2000, "and its address is left alone");
}

static void test_taken_branch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // beq x5, x6, +16 with both registers equal
    Instruction in;
    in.inst = b_type(6, 5, 0x0);
    in.aluop = ALU_SUB;
    in.pc = 0x1000;
    in.left = 42;
    in.right = 42;
    in.disp = 16;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    const BranchOutcome &out = execute.branch_outcome();

    check(out.is_branch, "a branch is recognized");
    check(out.taken, "and this one is taken");
    check(out.target == 0x1010, "its target is its own PC plus the displacement");
}

static void test_untaken_branch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    Instruction in;
    in.inst = b_type(6, 5, 0x0);
    in.aluop = ALU_SUB;
    in.pc = 0x1000;
    in.left = 42;
    in.right = 43;
    in.disp = 16;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.branch_outcome().is_branch, "it is still a branch");
    check(!execute.branch_outcome().taken, "but it is not taken");
}

static void test_all_six_branch_conditions()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    struct Case
    {
        uint32_t funct3;
        uint32_t a;
        uint32_t b;
        bool expected;
        const char *label;
    };

    Case cases[] = {
        {0x0, 5, 5, true, "BEQ with equal values"},
        {0x0, 5, 6, false, "BEQ with different values"},
        {0x1, 5, 6, true, "BNE with different values"},
        {0x1, 5, 5, false, "BNE with equal values"},
        {0x4, 3, 5, true, "BLT with a smaller value"},
        {0x4, 5, 3, false, "BLT with a larger value"},
        {0x4, 0xFFFFFFFF, 1, true, "BLT sees negative one as small"},
        {0x5, 5, 3, true, "BGE with a larger value"},
        {0x5, 3, 5, false, "BGE with a smaller value"},
        {0x6, 3, 5, true, "BLTU with a smaller value"},
        {0x6, 0xFFFFFFFF, 1, false, "BLTU sees all ones as large"},
        {0x7, 0xFFFFFFFF, 1, true, "BGEU sees all ones as large"},
        {0x7, 1, 0xFFFFFFFF, false, "BGEU with a smaller value"},
    };

    for (uint32_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i += 1)
    {
        Instruction in;
        in.inst = b_type(6, 5, cases[i].funct3);
        in.aluop = ALU_SUB;
        in.pc = 0x1000;
        in.left = cases[i].a;
        in.right = cases[i].b;
        in.disp = 8;
        load_latch(id_ex, in);

        Execute execute(hart, ex_mem, mem_wb);
        execute.rising(id_ex);

        check(execute.branch_outcome().taken == cases[i].expected, cases[i].label);
    }
}

static void test_jal_is_always_taken()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    Instruction in;
    in.inst = (1 << 7) | OPCODE_JAL;
    in.aluop = ALU_ADD;
    in.pc = 0x1000;
    in.left = 0x1000;
    in.right = 0;
    in.disp = 256;
    in.rd = 1;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    const BranchOutcome &out = execute.branch_outcome();

    check(out.is_branch && out.taken, "a jump always goes");
    check(out.target == 0x1100, "its target is its own PC plus the displacement");
}

static void test_jalr_target_comes_from_a_register()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // jalr x0, 4(x1) where x1 holds 0x8000
    Instruction in;
    in.inst = (4 << 20) | (1 << 15) | OPCODE_JALR;
    in.aluop = ALU_ADD;
    in.pc = 0x1000;
    in.left = 0x8000;
    in.right = 4;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    const BranchOutcome &out = execute.branch_outcome();

    check(out.is_branch && out.taken, "JALR always goes");
    check(out.target == 0x8004, "its target is the register plus the immediate");
    check(out.target != 0x1004, "not anything relative to its own PC");
}

static void test_jalr_clears_the_low_bit()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    // an odd sum has its low bit dropped, since an instruction address is
    // always even
    Instruction in;
    in.inst = (3 << 20) | (1 << 15) | OPCODE_JALR;
    in.aluop = ALU_ADD;
    in.pc = 0x1000;
    in.left = 0x8000;
    in.right = 3;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(execute.branch_outcome().target == 0x8002, "the low bit is cleared");
}

static void test_a_plain_instruction_is_not_a_branch()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 1;
    in.right = 2;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);
    execute.rising(id_ex);

    check(!execute.branch_outcome().is_branch, "an add redirects nothing");
}

static void test_latch_is_not_written_until_the_falling_edge()
{
    MachineConfig config = small_machine();
    Machine machine(config);
    Hart &hart = machine.hart(0);

    PipelineLatch ex_mem;
    PipelineLatch mem_wb;
    PipelineLatch id_ex;

    Instruction in;
    in.inst = r_type(F7_BASE, 6, 5, F3_ADD_SUB, 7);
    in.aluop = ALU_ADD;
    in.left = 1;
    in.right = 2;
    load_latch(id_ex, in);

    Execute execute(hart, ex_mem, mem_wb);

    execute.rising(id_ex);
    check(ex_mem.read().inst == NOP_INSTRUCTION,
          "what memory reads is unchanged during the rising edge");

    execute.falling(ex_mem);
    check(ex_mem.read().inst == NOP_INSTRUCTION, "and still unchanged until the swap");

    ex_mem.swap();
    check(ex_mem.read().result == 3, "the result appears after the swap");
}

int main()
{
    test_add();
    test_sub();
    test_bitwise();

    test_left_shift();
    test_logical_right_shift();
    test_arithmetic_right_shift();
    test_shift_amounts_are_masked();

    test_multiply();
    test_multiply_high_signed();
    test_multiply_high_unsigned();
    test_multiply_high_signed_unsigned();

    test_signed_division();
    test_unsigned_division();
    test_division_by_zero();
    test_division_overflow();
    test_signed_remainder();
    test_unsigned_remainder();
    test_remainder_by_zero();

    test_zero_flag();
    test_negative_flag();
    test_carry_flag_on_add();
    test_carry_flag_on_subtract();
    test_overflow_flag_on_add();
    test_overflow_flag_on_subtract();

    test_slt();
    test_sltu();
    test_slti_and_sltiu();
    test_plain_sub_is_not_a_comparison();

    test_load_and_store_addresses();
    test_flags_start_clean();

    test_no_forwarding_when_nothing_matches();
    test_forwards_from_the_nearer_latch();
    test_forwards_from_the_farther_latch();
    test_nearer_latch_wins();
    test_both_operands_can_forward();
    test_x0_never_forwards();
    test_branches_and_stores_do_not_forward();
    test_immediate_operand_is_not_forwarded();
    test_store_value_forwards();
    test_atomic_value_forwards();

    test_taken_branch();
    test_untaken_branch();
    test_all_six_branch_conditions();
    test_jal_is_always_taken();
    test_jalr_target_comes_from_a_register();
    test_jalr_clears_the_low_bit();
    test_a_plain_instruction_is_not_a_branch();
    test_latch_is_not_written_until_the_falling_edge();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}