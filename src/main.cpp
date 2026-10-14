/**
 * Name: Philip Marino
 * Date: October 14, 2026
 * Synopsis: Entry point for the virtual machine. Resolves the machine
 *           configuration from the command line and the configuration
 *           file, builds the machine from it, loads the ELF file into
 *           memory, and starts every HART at the ELF's entry point. It
 *           then runs the fetch stage for a few clocks on HART 0 and
 *           prints what came out, so the stage can be seen working until
 *           the rest of the pipeline is built.
 */

#include "machine.cpp"
#include "resolve_config.cpp"
#include "elf.cpp"
#include "fetch.cpp"

#include <iomanip>
#include <iostream>
#include <string>

// how many instructions to fetch and print, until the rest of the pipeline
// exists to consume them
const uint32_t DEMO_CLOCKS = 8;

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

    // Run the fetch stage by itself for a few clocks. Each clock is a
    // rising edge that reads the instruction, a falling edge that hands it
    // to the decode latch and steps the PC, and a swap that makes the
    // written value visible.
    Hart &hart = machine.hart(0);
    Fetch fetch(hart, config.bp_rows, static_cast<uint8_t>(config.bp_default));
    PipelineLatch to_decode;

    std::cout << "\nfetching " << DEMO_CLOCKS << " instructions on hart 0:\n";

    for (uint32_t i = 0; i < DEMO_CLOCKS; i += 1)
    {
        uint32_t address = hart.program_counter();

        fetch.rising();
        fetch.falling(to_decode);
        to_decode.swap();

        std::cout << "  0x" << std::hex << std::setw(8) << std::setfill('0')
                  << address << ": 0x" << std::setw(8)
                  << to_decode.read().inst << std::dec << std::setfill(' ');

        if (fetch.had_fault())
        {
            std::cout << "  (fetch faulted, NOP substituted)";
        }

        std::cout << "\n";
    }

    return 0;
}