/**
 * Name: Philip Marino
 * Date: November 6, 2026
 * Synopsis: Entry point for the virtual machine. Resolves the machine
 *           configuration, builds the machine, loads the ELF file into
 *           memory, starts every HART at the entry point, and runs HART
 *           0's pipeline for a few clocks.
 */

#include "machine.cpp"
#include "resolve_config.cpp"
#include "elf.cpp"
#include "pipeline.cpp"

#include <iomanip>
#include <iostream>
#include <string>

const uint32_t DEMO_CLOCKS = 12;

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
    std::cout << "memory size:   " << machine.memory().size() << " bytes\n";
    std::cout << "harts:         " << machine.hart_count() << "\n";
    std::cout << "RV32M:         " << (config.rv32m_enabled ? "on" : "off") << "\n";
    std::cout << "RV32A:         " << (config.rv32a_enabled ? "on" : "off") << "\n";
    std::cout << "bp rows:       " << config.bp_rows << "\n";
    std::cout << "bp default:    " << config.bp_default << "\n";

    std::cout << "\n";

    Hart &hart = machine.hart(0);
    Pipeline pipeline(hart, config);

    std::cout << "running " << DEMO_CLOCKS << " clocks on hart 0:\n";

    for (uint32_t i = 0; i < DEMO_CLOCKS; i += 1)
    {
        pipeline.tick();

        const Instruction &executed = pipeline.execute_latch().read();

        std::cout << "  clock " << i
                  << "  0x" << std::hex << std::setw(8) << std::setfill('0')
                  << executed.pc << ": 0x" << std::setw(8) << executed.inst
                  << "  result=0x" << executed.result
                  << std::dec << std::setfill(' ');

        if (pipeline.was_stalled())
        {
            std::cout << "  stalled";
        }

        if (pipeline.was_squashed())
        {
            std::cout << "  squashed";
        }

        std::cout << "\n";
    }

    return 0;
}