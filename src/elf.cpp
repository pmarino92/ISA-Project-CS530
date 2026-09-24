/**
 * Name: Philip Marino
 * Date: September 23, 2026
 * Synopsis: The ELF loader. Reads a 32-bit little-endian RISC-V executable,
 *           checks that it is one, copies its loadable segments into the
 *           machine's memory, and reports the entry point address.
 *           Multi-byte fields are assembled byte by byte so the loader does
 *           not depend on the byte order of the machine it runs on.
 */

#pragma once

#include "ram.cpp"

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

// ELF header field offsets and the values they have to hold
const uint32_t EH_SIZE = 52;      // a 32-bit ELF header is exactly 52 bytes
const uint32_t EH_IDENT = 0;      // 4 bytes, spells \x7fELF
const uint32_t EH_BITSIZE = 4;    // 1 byte, 1 means 32-bit
const uint32_t EH_ENDIAN = 5;     // 1 byte, 1 means little-endian
const uint32_t EH_OSABI = 7;      // 1 byte, must be 0
const uint32_t EH_TYPE = 16;      // 2 bytes, 2 means executable
const uint32_t EH_MACHINE = 18;   // 2 bytes, 243 means RISC-V
const uint32_t EH_VERSION = 20;   // 4 bytes, must be 1
const uint32_t EH_ENTRY = 24;     // 4 bytes, address of the first instruction
const uint32_t EH_PHOFF = 28;     // 4 bytes, where the program headers start
const uint32_t EH_PHENTSIZE = 42; // 2 bytes, size of one program header
const uint32_t EH_PHNUM = 44;     // 2 bytes, how many program headers

const uint8_t ELF_MAGIC_0 = 0x7F;
const uint8_t ELF_MAGIC_1 = 'E';
const uint8_t ELF_MAGIC_2 = 'L';
const uint8_t ELF_MAGIC_3 = 'F';

const uint8_t ELF_CLASS_32 = 1;
const uint8_t ELF_LITTLE_ENDIAN = 1;
const uint16_t ELF_TYPE_EXECUTABLE = 2;
const uint16_t ELF_MACHINE_RISCV = 243;

// Program header field offsets
const uint32_t PH_SIZE = 32;   // a 32-bit program header is exactly 32 bytes
const uint32_t PH_TYPE = 0;    // 4 bytes, 1 means loadable
const uint32_t PH_OFFSET = 4;  // 4 bytes, where the data is in the file
const uint32_t PH_VADDR = 8;   // 4 bytes, where the data goes in memory
const uint32_t PH_FILESZ = 16; // 4 bytes, how many bytes to copy
const uint32_t PH_MEMSZ = 20;  // 4 bytes, how many bytes it takes in memory

const uint32_t PT_LOAD = 1;

/*
 * Reads the whole file into a buffer of bytes.
 * Returns false if the file cannot be opened.
 */

bool read_file(const std::string &path, std::vector<uint8_t> &buffer, std::string &error)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file.is_open())
    {
        error = "cannot open ELF file: " + path;
        return false;
    }

    // seeks to the end of the file to see how big the file is
    file.seekg(0, std::ios::end);
    std::streamoff length = file.tellg();
    file.seekg(0, std::ios::beg);

    if (length < 0)
    {
        error = "cannot determine the size of: " + path;
        return false;
    }

    buffer.resize(static_cast<uint32_t>(length));
    if (length > 0)
    {
        file.read(reinterpret_cast<char *>(&buffer[0]), length);
        if (!file)
        {
            error = "failed reading: " + path;
            return false;
        }
    }

    return true;
}

/*
 * The three field readers below pull a 1, 2, or 4 byte value out of the
 * buffer at a given offset. The bytes are put together little-endian.
 */
bool read_u8(const std::vector<uint8_t> &buffer, uint32_t offset, uint8_t &value)
{
    if (offset >= buffer.size())
    {
        return false;
    }

    value = buffer[offset];
    return true;
}

bool read_u16(const std::vector<uint8_t> &buffer, uint32_t offset, uint16_t &value)
{
    // checked in 64 bits so an offset near the top cannot wrap and look valid
    uint64_t last = static_cast<uint64_t>(offset) + 2;
    if (last > buffer.size())
    {
        return false;
    }

    value = static_cast<uint16_t>(buffer[offset]) |
            (static_cast<uint16_t>(buffer[offset + 1]) << 8);

    return true;
}

bool read_u32(const std::vector<uint8_t> &buffer, uint32_t offset, uint32_t &value)
{
    uint64_t last = static_cast<uint64_t>(offset) + 4;
    if (last > buffer.size())
    {
        return false;
    }

    value = static_cast<uint32_t>(buffer[offset]) |
            (static_cast<uint32_t>(buffer[offset + 1]) << 8) |
            (static_cast<uint32_t>(buffer[offset + 2]) << 16) |
            (static_cast<uint32_t>(buffer[offset + 3]) << 24);

    return true;
}

/*
 * The parts of the ELF header the loader actually uses. Every other field
 * is read and checked during parsing, then thrown away.
 */

struct ElfHeader
{
    uint32_t entry;     // program starts running here
    uint32_t phoff;     // program headers begin in the file here
    uint16_t phentsize; // number of bytes program header takes
    uint16_t phnum;     // number of program headers there are
};

/*
 * Reads and checks the 52-byte ELF header
 * Returns false with a message if the file is not a 32-bit little-endian
 */
bool parse_elf_header(const std::vector<uint8_t> &buffer, ElfHeader &header, std::string &error)
{
    if (buffer.size() < EH_SIZE)
    {
        error = "file is too small to hold a 32-bit ELF header";
        return false;
    }

    // first four bytes spell x7fELF on every elf file
    if (buffer[EH_IDENT] != ELF_MAGIC_0 ||
        buffer[EH_IDENT + 1] != ELF_MAGIC_1 ||
        buffer[EH_IDENT + 2] != ELF_MAGIC_2 ||
        buffer[EH_IDENT + 3] != ELF_MAGIC_3)
    {
        error = "not an ELF file";
        return false;
    }

    uint8_t bitsize = 0;
    if (!read_u8(buffer, EH_BITSIZE, bitsize) || bitsize != ELF_CLASS_32)
    {
        error = "not a 32-bit ELF file";
        return false;
    }

    uint8_t endian = 0;
    if (!read_u8(buffer, EH_ENDIAN, endian) || endian != ELF_LITTLE_ENDIAN)
    {
        error = "not a little-endian ELF file";
        return false;
    }

    uint8_t osabi = 0;
    if (!read_u8(buffer, EH_OSABI, osabi) || osabi != 0)
    {
        error = "unsupported OS ABI in ELF header";
        return false;
    }

    uint16_t type = 0;
    if (!read_u16(buffer, EH_TYPE, type) || type != ELF_TYPE_EXECUTABLE)
    {
        error = "ELF file is not an executable";
        return false;
    }

    uint16_t machine = 0;
    if (!read_u16(buffer, EH_MACHINE, machine) || machine != ELF_MACHINE_RISCV)
    {
        error = "ELF file does not target RISC-V";
        return false;
    }

    uint32_t version = 0;
    if (!read_u32(buffer, EH_VERSION, version) || version != 1)
    {
        error = "unsupported ELF version";
        return false;
    }

    // file passed all checks so pull out the fields loader needs
    if (!read_u32(buffer, EH_ENTRY, header.entry) ||
        !read_u32(buffer, EH_PHOFF, header.phoff) ||
        !read_u16(buffer, EH_PHENTSIZE, header.phentsize) ||
        !read_u16(buffer, EH_PHNUM, header.phnum))
    {
        error = "failed reading the ELF header fields";
        return false;
    }

    // the program header table has to sit inside the file
    uint64_t table_end = static_cast<uint64_t>(header.phoff) +
                         static_cast<uint64_t>(header.phentsize) * header.phnum;

    if (header.phnum > 0 && table_end > buffer.size())
    {
        error = "program header table runs past the end of the file";
        return false;
    }

    return true;
}

/*
 * The parts of a program header the loader uses.
 */

struct ProgramHeader
{
    uint32_t type;   // 1 means the segment should be loaded
    uint32_t offset; // where the segment's bytes are in the file
    uint32_t vaddr;  // where the segment goes in memory
    uint32_t filesz; // how many bytes to copy out of the file
    uint32_t memsz;  // how many bytes the segment takes in memory
};

// Reads one program header sitting at the given offset in the file
bool parse_program_header(const std::vector<uint8_t> &buffer, uint32_t offset, ProgramHeader &ph, std::string &error)
{
    if (!read_u32(buffer, offset + PH_TYPE, ph.type) ||
        !read_u32(buffer, offset + PH_OFFSET, ph.offset) ||
        !read_u32(buffer, offset + PH_VADDR, ph.vaddr) ||
        !read_u32(buffer, offset + PH_FILESZ, ph.filesz) ||
        !read_u32(buffer, offset + PH_MEMSZ, ph.memsz))
    {
        error = "program header runs past the end of the file";
        return false;
    }

    return true;
}

// Checks that a loadable segment makes sense before anything is copied
bool check_segment(const ProgramHeader &ph,
                   const std::vector<uint8_t> &buffer,
                   const RAM &memory,
                   std::string &error)
{
    // memsz smaller than filesz would mean copying more than the segment holds
    if (ph.memsz < ph.filesz)
    {
        error = "segment memory size is smaller than its file size";
        return false;
    }

    // the bytes being copied have to actually be in the file
    uint64_t file_end = static_cast<uint64_t>(ph.offset) + ph.filesz;
    if (file_end > buffer.size())
    {
        error = "segment data runs past the end of the file";
        return false;
    }

    // and the whole segment has to fit in memory
    uint64_t mem_end = static_cast<uint64_t>(ph.vaddr) + ph.memsz;
    if (mem_end > memory.size())
    {
        error = "segment does not fit in machine memory";
        return false;
    }

    return true;
}

/*
 * Loads an ELF file into the machine's memory.
 *
 * Checks the header, walks the program header table, and copies every
 * loadable segment into memory. The entry point address is written to
 * entry_out once all the segments are in place.
 */

bool load_elf(const std::string &path, RAM &memory, uint32_t &entry_out, std::string &error)
{
    std::vector<uint8_t> buffer;
    if (!read_file(path, buffer, error))
    {
        return false;
    }

    ElfHeader header;
    if (!parse_elf_header(buffer, header, error))
    {
        return false;
    }

    // entries smaller than 32 bytes would overlap and give garbo fields
    if (header.phentsize < PH_SIZE)
    {
        error = "program header entry size is too small";
        return false;
    }

    // steps through the table by the size the file says an entry takes
    for (uint32_t i = 0; i < header.phnum; i += 1)
    {
        uint64_t entry_offset = static_cast<uint64_t>(header.phoff) + static_cast<uint64_t>(header.phentsize) * i;
        if (entry_offset > buffer.size())
        {
            error = "program header runs past the end of the file";
            return false;
        }

        ProgramHeader ph;
        if (!parse_program_header(buffer, static_cast<uint32_t>(entry_offset), ph, error))
        {
            return false;
        }

        // anything that is not loadable is skipped
        if (ph.type != PT_LOAD)
        {
            continue;
        }

        if (!check_segment(ph, buffer, memory, error))
        {
            return false;
        }

        // copies exactly filesz # of bytes out of the file
        if (ph.filesz > 0)
        {
            if (!memory.write_block(ph.vaddr, &buffer[ph.offset], ph.filesz))
            {
                error = "failed copying a segment into memory";
                return false;
            }
        }

        // whatever memsz has beyond filesz is the .bss, and gets zeroed
        uint32_t zero_length = ph.memsz - ph.filesz;
        if (zero_length > 0)
        {
            if (!memory.zero_block(ph.vaddr + ph.filesz, zero_length))
            {
                error = "failed zeroing the rest of a segment";
                return false;
            }
        }
    }

    entry_out = header.entry;
    return true;
}