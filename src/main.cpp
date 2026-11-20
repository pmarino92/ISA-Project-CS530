/**
 * Name: Philip Marino
 * Date: November 20, 2026
 * Synopsis: Entry point for the virtual machine. Resolves the machine
 *           configuration, builds the machine, loads the ELF file into
 *           memory, starts every HART at the entry point, and runs them
 *           on their own threads until something exits or every HART
 *           has parked.
 */

#include "machine.cpp"
#include "resolve_config.cpp"
#include "elf.cpp"
#include "threaded_machine.cpp"

#include <cstdio>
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

    // putchar goes to standard output unless -o named a file
    FILE *output = 0;

    if (config.output_file != "-")
    {
        output = std::fopen(config.output_file.c_str(), "w");

        if (output == 0)
        {
            std::cerr << "error: cannot open " << config.output_file << "\n";
            return 1;
        }

        machine.set_output(output);
    }

    // every HART starts at the entry point and races. the program reads
    // mhartid and parks the ones it does not want
    for (uint32_t i = 0; i < machine.hart_count(); i += 1)
    {
        machine.hart(i).set_program_counter(entry);
    }

    ThreadedMachine runner(machine, config);
    runner.run();

    std::fflush(machine.output_file());

    if (output != 0)
    {
        std::fclose(output);
    }

    return machine.exit_code();
}