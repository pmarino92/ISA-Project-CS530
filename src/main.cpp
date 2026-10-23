/**
 * Name: Philip Marino
 * Date: October 23, 2026
 * Synopsis: Entry point for the virtual machine. Resolves the machine
 *           configuration from the command line and the configuration
 *           file, builds the machine from it, loads the ELF file into
 *           memory, and starts every HART at the ELF's entry point. It
 *           then runs the fetch and decode stages together for a few
 *           clocks on HART 0 and prints what came out of each, so both
 *           stages can be seen working until the rest of the pipeline is
 *           built.
 */

#include "machine.cpp"
#include "resolve_config.cpp"
#include "elf.cpp"
#include "fetch.cpp"
#include "decode.cpp"

#include <iomanip>
#include <iostream>
#include <string>

// how many clocks to run, until the rest of the pipeline exists
const uint32_t DEMO_CLOCKS = 8;

// names for the ALU operations, so the demo output is readable
static const char *aluop_name(uint8_t op)
{
    if (op == ALU_ADD)
    {
        return "add";
    }
    if (op == ALU_SUB)
    {
        return "sub";
    }
    if (op == ALU_MUL)
    {
        return "mul";
    }
    if (op == ALU_DIV)
    {
        return "div";
    }
    if (op == ALU_DIVU)
    {
        return "divu";
    }
    if (op == ALU_REM)
    {
        return "rem";
    }
    if (op == ALU_REMU)
    {
        return "remu";
    }
    if (op == ALU_LEFT_SHIFT)
    {
        return "sll";
    }
    if (op == ALU_RIGHT_SHIFT_A)
    {
        return "sra";
    }
    if (op == ALU_RIGHT_SHIFT_L)
    {
        return "srl";
    }
    if (op == ALU_OR)
    {
        return "or";
    }
    if (op == ALU_XOR)
    {
        return "xor";
    }

    return "and";
}

// names for the instruction types
static const char *type_name(InstructionType type)
{
    if (type == TYPE_R)
    {
        return "R";
    }
    if (type == TYPE_I)
    {
        return "I";
    }
    if (type == TYPE_S)
    {
        return "S";
    }
    if (type == TYPE_B)
    {
        return "B";
    }
    if (type == TYPE_U)
    {
        return "U";
    }
    if (type == TYPE_J)
    {
        return "J";
    }

    return "illegal";
}

int main(int argc, char *argv[])
{
    MachineConfig config;
    std::string error;

    if (!resolve_config(argc, argv, config, error))
    {
        std::cerr << "error: " << error << "\n";
        return 1;
    }

    Machine machine(config);

    uint32_t entry = 0;
    if (!load_elf(config.input_file, machine.memory(), entry, error))
    {
        std::cerr << "error: " << error << "\n";
        return 1;
    }

    // every HART starts at the entry point, and the start code in the
    // library reads mhartid to decide which ones keep running
    for (uint32_t i = 0; i < machine.hart_count(); i += 1)
    {
        machine.hart(i).set_program_counter(entry);
    }

    std::cout << "input file:    " << config.input_file << "\n";
    std::cout << "output file:   " << config.output_file << "\n";
    std::cout << "memory size:   " << machine.memory().size() << " bytes\n";
    std::cout << "harts:         " << machine.hart_count() << "\n";
    std::cout << "frequency:     " << config.frequency << " Hz\n";
    std::cout << "RV32M:         " << (config.rv32m_enabled ? "on" : "off") << "\n";
    std::cout << "RV32A:         " << (config.rv32a_enabled ? "on" : "off") << "\n";
    std::cout << "MMU:           " << (config.mmu_enabled ? "on" : "off") << "\n";
    std::cout << "bp rows:       " << config.bp_rows << "\n";
    std::cout << "bp default:    " << config.bp_default << "\n";

    std::cout << "\n";

    for (uint32_t i = 0; i < machine.hart_count(); i += 1)
    {
        Hart &h = machine.hart(i);

        uint32_t hart_id = 0;
        uint32_t satp = 0;
        h.control_registers().read(CSR_MHARTID, hart_id);
        h.control_registers().read(CSR_SATP, satp);

        std::cout << "hart " << i
                  << ": mhartid=" << hart_id
                  << " pc=0x" << std::hex << std::setw(8) << std::setfill('0')
                  << h.program_counter() << std::dec << std::setfill(' ')
                  << " satp=" << satp
                  << "\n";
    }

    /*
     * Run fetch and decode together for a few clocks. Every stage does its
     * rising edge first, then every stage does its falling edge, and the
     * latches swap at the end. That ordering is what keeps a stage from
     * reading a latch another stage is partway through writing.
     *
     * Decode runs a clock behind fetch, since it works on whatever fetch
     * put in the latch the clock before.
     */
    Hart &hart = machine.hart(0);

    Fetch fetch(hart, config.bp_rows, static_cast<uint8_t>(config.bp_default));
    Decode decode(hart, config.rv32m_enabled);

    PipelineLatch to_decode;
    PipelineLatch to_execute;

    std::cout << "\nfetch and decode on hart 0 for " << DEMO_CLOCKS << " clocks:\n";

    for (uint32_t i = 0; i < DEMO_CLOCKS; i += 1)
    {
        // rising edge for every stage
        fetch.rising();
        decode.rising(to_decode);

        // falling edge for every stage
        fetch.falling(to_decode);
        decode.falling(to_execute);

        // and the latches trade places
        to_decode.swap();
        to_execute.swap();

        const Instruction &fetched = to_decode.read();
        const Instruction &out = to_execute.read();

        std::cout << "  clock " << i << "\n";

        std::cout << "    fetched  0x" << std::hex << std::setw(8) << std::setfill('0')
                  << fetched.pc << ": 0x" << std::setw(8) << fetched.inst
                  << std::dec << std::setfill(' ');

        if (fetch.had_fault())
        {
            std::cout << "  (fetch faulted, NOP substituted)";
        }

        std::cout << "\n";

        // the first clock has nothing in the decode latch yet, so what it
        // decodes is the NOP the latch started out holding
        InstructionType type = type_of(opcode_of(out.inst));

        std::cout << "    decoded  0x" << std::hex << std::setw(8) << std::setfill('0')
                  << out.pc << ": 0x" << std::setw(8) << out.inst
                  << std::dec << std::setfill(' ')
                  << "  type=" << type_name(type)
                  << " aluop=" << aluop_name(out.aluop)
                  << " rd=x" << static_cast<uint32_t>(out.rd)
                  << " left=0x" << std::hex << out.left
                  << " right=0x" << out.right
                  << " disp=0x" << out.disp
                  << std::dec;

        if (decode.had_illegal_instruction())
        {
            std::cout << "  (illegal instruction)";
        }

        std::cout << "\n";
    }

    return 0;
}