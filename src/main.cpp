/**
 * Name: Philip Marino
 * Date: September 13, 2026
 * Synopsis: Entry point for the virtual machine. Resolves the machine
 *           configuration from the command line and the configuration
 *           file, builds the machine from it, loads the ELF file into the
 *           machine's memory, and starts every HART at the ELF's entry
 *           point. Any fatal error is reported and stops the program.
 */

#include "machine.cpp"
#include "elf.cpp"
#include "resolve_config.cpp"

#include <iomanip>
#include <iostream>
#include <string>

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

    // each Hart starts at the entry point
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
                  << " x0=" << h.registers().read(0)
                  << "\n";
    }

    return 0;
}