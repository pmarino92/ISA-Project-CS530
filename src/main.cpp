/**
 * Name: Philip Marino
 * Date: September 7, 2026
 * Synopsis: Entry point for the virtual machine. Resolves the machine
 *           configuration from the command line and the configuration
 *           file, reporting any fatal error and stopping. The machine
 *           itself is built from the resolved configuration and never
 *           sees a raw configuration string.
 */

#include "util.cpp"
#include "config.cpp"
#include "config_file.cpp"
#include "command_line.cpp"
#include "config_convert.cpp"
#include "resolve_config.cpp"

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

    std::cout << "input file:    " << config.input_file << "\n";
    std::cout << "output file:   " << config.output_file << "\n";
    std::cout << "memory size:   " << config.memory_size << " bytes\n";
    std::cout << "harts:         " << config.hart_count << "\n";
    std::cout << "frequency:     " << config.frequency << " Hz\n";
    std::cout << "cache levels:  " << config.cache_levels << "\n";
    std::cout << "RV32M:         " << (config.rv32m_enabled ? "on" : "off") << "\n";
    std::cout << "RV32A:         " << (config.rv32a_enabled ? "on" : "off") << "\n";
    std::cout << "MMU:           " << (config.mmu_enabled ? "on" : "off") << "\n";

    return 0;
}