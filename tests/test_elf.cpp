/**
 * Name: Philip Marino
 * Date: September 23, 2026
 * Synopsis: Unit tests for the ELF loader. Verifies that multi-byte fields
 *           are read little-endian, that reads past the end of the buffer
 *           are refused, that the header and program header offsets match
 *           the 32-bit ELF layout, that a file failing any required check
 *           is rejected with a message, and that loading copies exactly
 *           the file bytes of each loadable segment and zeros the rest.
 */

#include "../src/elf.cpp"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static uint32_t failures = 0;

static const char *TEST_ELF = "build/test_elf.tmp";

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

// Writes a 16-bit value into a buffer little-endian.
static void put_u16(std::vector<uint8_t> &buffer, uint32_t offset, uint16_t value)
{
    buffer[offset] = static_cast<uint8_t>(value & 0xFF);
    buffer[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
}

// Writes a 32-bit value into a buffer little-endian.
static void put_u32(std::vector<uint8_t> &buffer, uint32_t offset, uint32_t value)
{
    buffer[offset] = static_cast<uint8_t>(value & 0xFF);
    buffer[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
    buffer[offset + 2] = static_cast<uint8_t>((value >> 16) & 0xFF);
    buffer[offset + 3] = static_cast<uint8_t>((value >> 24) & 0xFF);
}

// Builds a minimal valid 32-bit RISC-V ELF header. Each rejection test
// starts from this and breaks exactly one thing.
static std::vector<uint8_t> make_header()
{
    std::vector<uint8_t> buffer;
    for (uint32_t i = 0; i < EH_SIZE; i += 1)
    {
        buffer.push_back(0);
    }

    buffer[EH_IDENT] = ELF_MAGIC_0;
    buffer[EH_IDENT + 1] = ELF_MAGIC_1;
    buffer[EH_IDENT + 2] = ELF_MAGIC_2;
    buffer[EH_IDENT + 3] = ELF_MAGIC_3;

    buffer[EH_BITSIZE] = ELF_CLASS_32;
    buffer[EH_ENDIAN] = ELF_LITTLE_ENDIAN;
    buffer[EH_OSABI] = 0;

    put_u16(buffer, EH_TYPE, ELF_TYPE_EXECUTABLE);
    put_u16(buffer, EH_MACHINE, ELF_MACHINE_RISCV);
    put_u32(buffer, EH_VERSION, 1);
    put_u16(buffer, EH_PHENTSIZE, PH_SIZE);

    return buffer;
}

// Builds a 32-byte program header for tests to modify.
static std::vector<uint8_t> make_program_header(uint32_t type,
                                                uint32_t offset,
                                                uint32_t vaddr,
                                                uint32_t filesz,
                                                uint32_t memsz)
{
    std::vector<uint8_t> buffer;
    for (uint32_t i = 0; i < PH_SIZE; i += 1)
    {
        buffer.push_back(0);
    }

    put_u32(buffer, PH_TYPE, type);
    put_u32(buffer, PH_OFFSET, offset);
    put_u32(buffer, PH_VADDR, vaddr);
    put_u32(buffer, PH_FILESZ, filesz);
    put_u32(buffer, PH_MEMSZ, memsz);

    return buffer;
}

// Builds a file buffer of the given size, filled with zeros.
static std::vector<uint8_t> make_file(uint32_t size)
{
    std::vector<uint8_t> buffer;
    for (uint32_t i = 0; i < size; i += 1)
    {
        buffer.push_back(0);
    }

    return buffer;
}

// Makes a block of bytes counting up from a starting value, so a test can
// tell one segment's data from another's.
static std::vector<uint8_t> make_bytes(uint32_t length, uint8_t start)
{
    std::vector<uint8_t> bytes;
    for (uint32_t i = 0; i < length; i += 1)
    {
        bytes.push_back(static_cast<uint8_t>(start + i));
    }

    return bytes;
}

/*
 * Builds a complete ELF file in memory: a header, then a program header
 * table, then the segment data. The table is sized up front so segment
 * data can be appended after it without moving anything.
 */
struct ElfBuilder
{
    std::vector<uint8_t> headers; // ELF header plus the program header table
    std::vector<uint8_t> data;    // everything after the table
    uint32_t data_start;          // file offset where data begins
    uint32_t ph_count;

    ElfBuilder(uint32_t max_headers)
    {
        ph_count = 0;
        data_start = EH_SIZE + PH_SIZE * max_headers;

        for (uint32_t i = 0; i < data_start; i += 1)
        {
            headers.push_back(0);
        }

        headers[EH_IDENT] = ELF_MAGIC_0;
        headers[EH_IDENT + 1] = ELF_MAGIC_1;
        headers[EH_IDENT + 2] = ELF_MAGIC_2;
        headers[EH_IDENT + 3] = ELF_MAGIC_3;

        headers[EH_BITSIZE] = ELF_CLASS_32;
        headers[EH_ENDIAN] = ELF_LITTLE_ENDIAN;
        headers[EH_OSABI] = 0;

        put_u16(headers, EH_TYPE, ELF_TYPE_EXECUTABLE);
        put_u16(headers, EH_MACHINE, ELF_MACHINE_RISCV);
        put_u32(headers, EH_VERSION, 1);
        put_u32(headers, EH_PHOFF, EH_SIZE);
        put_u16(headers, EH_PHENTSIZE, PH_SIZE);
    }

    void set_entry(uint32_t entry)
    {
        put_u32(headers, EH_ENTRY, entry);
    }

    // Adds a segment whose bytes come from the given block, and whose
    // memory size may be larger so the rest gets zeroed.
    void add_segment(uint32_t type,
                     uint32_t vaddr,
                     const std::vector<uint8_t> &bytes,
                     uint32_t memsz)
    {
        uint32_t offset = data_start + static_cast<uint32_t>(data.size());
        uint32_t table_slot = EH_SIZE + PH_SIZE * ph_count;

        put_u32(headers, table_slot + PH_TYPE, type);
        put_u32(headers, table_slot + PH_OFFSET, offset);
        put_u32(headers, table_slot + PH_VADDR, vaddr);
        put_u32(headers, table_slot + PH_FILESZ, static_cast<uint32_t>(bytes.size()));
        put_u32(headers, table_slot + PH_MEMSZ, memsz);

        for (uint32_t i = 0; i < bytes.size(); i += 1)
        {
            data.push_back(bytes[i]);
        }

        ph_count += 1;
        put_u16(headers, EH_PHNUM, static_cast<uint16_t>(ph_count));
    }

    // Writes the whole file to the temporary test path.
    void write() const
    {
        std::ofstream file(TEST_ELF, std::ios::binary);

        for (uint32_t i = 0; i < headers.size(); i += 1)
        {
            file.put(static_cast<char>(headers[i]));
        }

        for (uint32_t i = 0; i < data.size(); i += 1)
        {
            file.put(static_cast<char>(data[i]));
        }

        file.close();
    }
};

static void test_read_u8()
{
    std::vector<uint8_t> buffer;
    buffer.push_back(0x7F);
    buffer.push_back(0x45);
    buffer.push_back(0xFF);

    uint8_t value = 0;

    check(read_u8(buffer, 0, value) && value == 0x7F, "reads the first byte");
    check(read_u8(buffer, 2, value) && value == 0xFF, "reads the last byte");
}

static void test_read_u16_is_little_endian()
{
    std::vector<uint8_t> buffer;
    buffer.push_back(0x34);
    buffer.push_back(0x12);

    uint16_t value = 0;

    check(read_u16(buffer, 0, value) && value == 0x1234,
          "the byte at the offset is the least significant");
}

static void test_read_u32_is_little_endian()
{
    std::vector<uint8_t> buffer;
    buffer.push_back(0xEF);
    buffer.push_back(0xBE);
    buffer.push_back(0xAD);
    buffer.push_back(0xDE);

    uint32_t value = 0;

    check(read_u32(buffer, 0, value) && value == 0xDEADBEEF,
          "four bytes assemble little-endian");
}

static void test_reads_at_an_offset()
{
    std::vector<uint8_t> buffer = make_file(16);
    put_u32(buffer, 8, 0x12345678);

    uint32_t value = 0;

    check(read_u32(buffer, 8, value) && value == 0x12345678,
          "a field is read from the offset it sits at");
}

static void test_machine_field_value()
{
    // 243 stored little-endian is 0xF3 0x00
    std::vector<uint8_t> buffer;
    buffer.push_back(0xF3);
    buffer.push_back(0x00);

    uint16_t value = 0;

    check(read_u16(buffer, 0, value) && value == ELF_MACHINE_RISCV,
          "the RISC-V machine value reads back as 243");
}

static void test_reads_past_the_end_are_refused()
{
    std::vector<uint8_t> buffer;
    buffer.push_back(0x11);
    buffer.push_back(0x22);
    buffer.push_back(0x33);

    uint8_t byte_value = 0;
    uint16_t half_value = 0;
    uint32_t word_value = 0;

    check(!read_u8(buffer, 3, byte_value), "a byte read past the end is refused");
    check(!read_u16(buffer, 2, half_value), "a halfword straddling the end is refused");
    check(!read_u32(buffer, 0, word_value), "a word longer than the buffer is refused");

    check(read_u16(buffer, 1, half_value) && half_value == 0x3322,
          "a halfword ending exactly at the end is allowed");
}

static void test_empty_buffer()
{
    std::vector<uint8_t> buffer;

    uint8_t byte_value = 0;
    uint16_t half_value = 0;
    uint32_t word_value = 0;

    check(!read_u8(buffer, 0, byte_value), "no byte can be read from an empty buffer");
    check(!read_u16(buffer, 0, half_value), "no halfword either");
    check(!read_u32(buffer, 0, word_value), "no word either");
}

static void test_offset_near_the_top_does_not_wrap()
{
    std::vector<uint8_t> buffer = make_file(64);

    uint16_t half_value = 0;
    uint32_t word_value = 0;

    // Adding the size to an offset this high would wrap in 32 bits and
    // could look like it lands inside the buffer.
    check(!read_u16(buffer, 0xFFFFFFFF, half_value), "a halfword offset that would wrap is refused");
    check(!read_u32(buffer, 0xFFFFFFFE, word_value), "a word offset that would wrap is refused");
}

static void test_header_offsets_match_the_spec()
{
    // These come from the 32-bit ELF header table. A 64-bit header would
    // make e_entry eight bytes wide, which shifts everything after it.
    check(EH_SIZE == 52, "the header is 52 bytes");
    check(EH_IDENT == 0, "e_ident is at offset 0");
    check(EH_BITSIZE == 4, "e_bitsize is at offset 4");
    check(EH_ENDIAN == 5, "e_endian is at offset 5");
    check(EH_OSABI == 7, "e_osabi is at offset 7");
    check(EH_TYPE == 16, "e_type is at offset 16");
    check(EH_MACHINE == 18, "e_machine is at offset 18");
    check(EH_VERSION == 20, "e_version is at offset 20");
    check(EH_ENTRY == 24, "e_entry is at offset 24");
    check(EH_PHOFF == 28, "e_phoff is at offset 28");
    check(EH_PHENTSIZE == 42, "e_phentsize is at offset 42");
    check(EH_PHNUM == 44, "e_phnum is at offset 44");
}

static void test_program_header_offsets_match_the_spec()
{
    // p_flags sits at offset 24 in a 32-bit program header. A 64-bit one
    // moves it up to offset 4, which is the usual way this goes wrong.
    check(PH_SIZE == 32, "a program header is 32 bytes");
    check(PH_TYPE == 0, "p_type is at offset 0");
    check(PH_OFFSET == 4, "p_offset is at offset 4");
    check(PH_VADDR == 8, "p_vaddr is at offset 8");
    check(PH_FILESZ == 16, "p_filesz is at offset 16");
    check(PH_MEMSZ == 20, "p_memsz is at offset 20");
}

static void test_magic_bytes()
{
    check(ELF_MAGIC_0 == 0x7F, "the first magic byte is 0x7F");
    check(ELF_MAGIC_1 == 'E', "the second is E");
    check(ELF_MAGIC_2 == 'L', "the third is L");
    check(ELF_MAGIC_3 == 'F', "the fourth is F");
}

static void test_valid_header_parses()
{
    std::vector<uint8_t> buffer = make_header();
    put_u32(buffer, EH_ENTRY, 0x000024F0);
    put_u32(buffer, EH_PHOFF, 52);
    put_u16(buffer, EH_PHNUM, 0);

    ElfHeader header;
    std::string error;

    check(parse_elf_header(buffer, header, error), "a valid header parses");
    check(header.entry == 0x000024F0, "e_entry is read");
    check(header.phoff == 52, "e_phoff is read");
    check(header.phentsize == 32, "e_phentsize is read");
    check(header.phnum == 0, "e_phnum is read");
}

static void test_bad_magic_is_rejected()
{
    ElfHeader header;
    std::string error;

    std::vector<uint8_t> buffer = make_header();
    buffer[0] = 0x00;
    check(!parse_elf_header(buffer, header, error), "a bad first magic byte is rejected");

    buffer = make_header();
    buffer[1] = 'X';
    check(!parse_elf_header(buffer, header, error), "a bad second magic byte is rejected");

    buffer = make_header();
    buffer[3] = 'f';
    check(!parse_elf_header(buffer, header, error), "the magic check is case sensitive");
}

static void test_wrong_bitsize_is_rejected()
{
    std::vector<uint8_t> buffer = make_header();
    buffer[EH_BITSIZE] = 2; // 64-bit

    ElfHeader header;
    std::string error;

    check(!parse_elf_header(buffer, header, error), "a 64-bit ELF file is rejected");
}

static void test_wrong_endianness_is_rejected()
{
    std::vector<uint8_t> buffer = make_header();
    buffer[EH_ENDIAN] = 2; // big-endian

    ElfHeader header;
    std::string error;

    check(!parse_elf_header(buffer, header, error), "a big-endian ELF file is rejected");
}

static void test_wrong_osabi_is_rejected()
{
    std::vector<uint8_t> buffer = make_header();
    buffer[EH_OSABI] = 3;

    ElfHeader header;
    std::string error;

    check(!parse_elf_header(buffer, header, error), "an unsupported OS ABI is rejected");
}

static void test_wrong_type_is_rejected()
{
    ElfHeader header;
    std::string error;

    std::vector<uint8_t> buffer = make_header();
    put_u16(buffer, EH_TYPE, 1); // relocatable
    check(!parse_elf_header(buffer, header, error), "a relocatable file is rejected");

    buffer = make_header();
    put_u16(buffer, EH_TYPE, 3); // shared object
    check(!parse_elf_header(buffer, header, error), "a shared object is rejected");

    buffer = make_header();
    put_u16(buffer, EH_TYPE, 0); // none
    check(!parse_elf_header(buffer, header, error), "a file with no type is rejected");
}

static void test_wrong_machine_is_rejected()
{
    ElfHeader header;
    std::string error;

    std::vector<uint8_t> buffer = make_header();
    put_u16(buffer, EH_MACHINE, 62); // x86-64
    check(!parse_elf_header(buffer, header, error), "a file targeting x86-64 is rejected");

    buffer = make_header();
    put_u16(buffer, EH_MACHINE, 40); // ARM
    check(!parse_elf_header(buffer, header, error), "a file targeting ARM is rejected");
}

static void test_wrong_version_is_rejected()
{
    std::vector<uint8_t> buffer = make_header();
    put_u32(buffer, EH_VERSION, 2);

    ElfHeader header;
    std::string error;

    check(!parse_elf_header(buffer, header, error), "an unsupported ELF version is rejected");
}

static void test_short_file_is_rejected()
{
    ElfHeader header;
    std::string error;

    std::vector<uint8_t> buffer = make_header();
    buffer.resize(51);
    check(!parse_elf_header(buffer, header, error), "a file one byte short of the header is rejected");

    std::vector<uint8_t> empty;
    check(!parse_elf_header(empty, header, error), "an empty file is rejected");

    std::vector<uint8_t> tiny;
    tiny.push_back(ELF_MAGIC_0);
    tiny.push_back(ELF_MAGIC_1);
    check(!parse_elf_header(tiny, header, error), "a file holding only part of the magic is rejected");
}

static void test_program_header_table_must_fit()
{
    std::vector<uint8_t> buffer = make_header();
    put_u32(buffer, EH_PHOFF, 52);
    put_u16(buffer, EH_PHNUM, 10); // 320 bytes of headers past a 52 byte file

    ElfHeader header;
    std::string error;

    check(!parse_elf_header(buffer, header, error),
          "a program header table past the end of the file is rejected");
}

static void test_program_header_count_cannot_overflow()
{
    std::vector<uint8_t> buffer = make_header();
    put_u32(buffer, EH_PHOFF, 52);
    put_u16(buffer, EH_PHENTSIZE, 0xFFFF);
    put_u16(buffer, EH_PHNUM, 0xFFFF);

    ElfHeader header;
    std::string error;

    // The product of these two overflows 32 bits, so a check done in 32
    // bits would wrap to a small number and look like it fits.
    check(!parse_elf_header(buffer, header, error),
          "a header count that would overflow is rejected");
}

static void test_every_rejection_gives_a_message()
{
    ElfHeader header;
    std::string error;

    std::vector<uint8_t> buffer = make_header();
    buffer[0] = 0;
    parse_elf_header(buffer, header, error);
    check(!error.empty(), "a bad magic rejection comes with a message");

    error = "";
    buffer = make_header();
    put_u16(buffer, EH_MACHINE, 62);
    parse_elf_header(buffer, header, error);
    check(!error.empty(), "a wrong machine rejection comes with a message");
}

static void test_program_header_fields_are_read()
{
    std::vector<uint8_t> buffer =
        make_program_header(PT_LOAD, 0x1000, 0x0000, 13796, 13796);

    ProgramHeader ph;
    std::string error;

    check(parse_program_header(buffer, 0, ph, error), "a program header parses");
    check(ph.type == PT_LOAD, "p_type is read");
    check(ph.offset == 0x1000, "p_offset is read");
    check(ph.vaddr == 0x0000, "p_vaddr is read");
    check(ph.filesz == 13796, "p_filesz is read");
    check(ph.memsz == 13796, "p_memsz is read");
}

static void test_program_header_at_an_offset()
{
    // Two headers back to back; the second one starts 32 bytes in.
    std::vector<uint8_t> buffer = make_program_header(0, 0, 0, 0, 0);
    std::vector<uint8_t> second =
        make_program_header(PT_LOAD, 0x4708, 0x3708, 2628, 2628);

    for (uint32_t i = 0; i < second.size(); i += 1)
    {
        buffer.push_back(second[i]);
    }

    ProgramHeader ph;
    std::string error;

    check(parse_program_header(buffer, PH_SIZE, ph, error),
          "the second header parses at its own offset");
    check(ph.vaddr == 0x3708, "its fields come from the right place");
    check(ph.filesz == 2628, "and so do its sizes");
}

static void test_truncated_program_header_is_rejected()
{
    std::vector<uint8_t> buffer = make_program_header(PT_LOAD, 0, 0, 0, 0);
    buffer.resize(20);

    ProgramHeader ph;
    std::string error;

    check(!parse_program_header(buffer, 0, ph, error), "a header cut short is rejected");
    check(!error.empty(), "and comes with a message");
}

static void test_segment_must_fit_in_the_file()
{
    std::vector<uint8_t> file = make_file(100);
    RAM memory(4096);
    std::string error;

    ProgramHeader ok;
    ok.type = PT_LOAD;
    ok.offset = 50;
    ok.vaddr = 0;
    ok.filesz = 50;
    ok.memsz = 50;
    check(check_segment(ok, file, memory, error), "a segment ending at the end of the file is fine");

    ProgramHeader past;
    past.type = PT_LOAD;
    past.offset = 50;
    past.vaddr = 0;
    past.filesz = 51;
    past.memsz = 51;
    check(!check_segment(past, file, memory, error), "a segment running past the file is rejected");
}

static void test_segment_must_fit_in_memory()
{
    std::vector<uint8_t> file = make_file(1000);
    RAM memory(1024);
    std::string error;

    ProgramHeader ok;
    ok.type = PT_LOAD;
    ok.offset = 0;
    ok.vaddr = 0;
    ok.filesz = 100;
    ok.memsz = 1024;
    check(check_segment(ok, file, memory, error), "a segment ending at the end of memory is fine");

    ProgramHeader past;
    past.type = PT_LOAD;
    past.offset = 0;
    past.vaddr = 0;
    past.filesz = 100;
    past.memsz = 1025;
    check(!check_segment(past, file, memory, error), "a segment larger than memory is rejected");

    // The zero-filled part counts toward the memory check even though it
    // is not in the file.
    ProgramHeader bss;
    bss.type = PT_LOAD;
    bss.offset = 0;
    bss.vaddr = 1000;
    bss.filesz = 24;
    bss.memsz = 100;
    check(!check_segment(bss, file, memory, error),
          "a segment whose zero-fill spills past memory is rejected");
}

static void test_segment_sizes_cannot_wrap()
{
    std::vector<uint8_t> file = make_file(1000);
    RAM memory(4096);
    std::string error;

    // vaddr plus memsz overflows 32 bits, so a check done in 32 bits would
    // wrap to a small number and look like it fits.
    ProgramHeader wrapping;
    wrapping.type = PT_LOAD;
    wrapping.offset = 0;
    wrapping.vaddr = 0xFFFFFF00;
    wrapping.filesz = 0;
    wrapping.memsz = 0x200;
    check(!check_segment(wrapping, file, memory, error),
          "a segment whose address arithmetic would wrap is rejected");
}

static void test_memsz_smaller_than_filesz_is_rejected()
{
    std::vector<uint8_t> file = make_file(1000);
    RAM memory(4096);
    std::string error;

    ProgramHeader ph;
    ph.type = PT_LOAD;
    ph.offset = 0;
    ph.vaddr = 0;
    ph.filesz = 100;
    ph.memsz = 50;

    check(!check_segment(ph, file, memory, error),
          "a segment claiming less memory than file data is rejected");
}

static void test_empty_segment_is_allowed()
{
    std::vector<uint8_t> file = make_file(100);
    RAM memory(4096);
    std::string error;

    ProgramHeader ph;
    ph.type = PT_LOAD;
    ph.offset = 0;
    ph.vaddr = 0;
    ph.filesz = 0;
    ph.memsz = 0;

    check(check_segment(ph, file, memory, error), "a segment with no bytes is allowed");
}

static void test_loads_a_single_segment()
{
    ElfBuilder elf(4);
    elf.set_entry(0x100);
    elf.add_segment(PT_LOAD, 0x40, make_bytes(16, 0xA0), 16);
    elf.write();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    check(load_elf(TEST_ELF, memory, entry, error), "a one segment file loads");

    uint32_t value = 0;
    memory.read(0x40, 1, value);
    check(value == 0xA0, "the first byte lands at p_vaddr");

    memory.read(0x4F, 1, value);
    check(value == 0xAF, "the last byte lands at the end of the segment");
}

static void test_entry_point_is_set()
{
    ElfBuilder elf(4);
    elf.set_entry(0x000024F0);
    elf.add_segment(PT_LOAD, 0, make_bytes(8, 0x11), 8);
    elf.write();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    load_elf(TEST_ELF, memory, entry, error);

    check(entry == 0x000024F0, "the entry point comes from e_entry");
}

static void test_non_loadable_segments_are_skipped()
{
    ElfBuilder elf(4);
    elf.set_entry(0);

    // Type 0 is not loadable, so its bytes must never reach memory.
    elf.add_segment(0, 0x100, make_bytes(16, 0xFF), 16);
    elf.add_segment(PT_LOAD, 0x200, make_bytes(16, 0x50), 16);
    elf.write();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    check(load_elf(TEST_ELF, memory, entry, error), "a file with a skipped segment loads");

    uint32_t value = 0;
    memory.read(0x200, 1, value);
    check(value == 0x50, "the loadable segment is copied");

    // Write a marker first, then reload, to prove nothing overwrote it.
    memory.write(0x100, 1, 0x7E);
    load_elf(TEST_ELF, memory, entry, error);
    memory.read(0x100, 1, value);
    check(value == 0x7E, "the non-loadable segment is not copied");
}

static void test_multiple_segments_load()
{
    ElfBuilder elf(4);
    elf.set_entry(0);
    elf.add_segment(PT_LOAD, 0x000, make_bytes(32, 0x10), 32);
    elf.add_segment(PT_LOAD, 0x100, make_bytes(32, 0x40), 32);
    elf.add_segment(PT_LOAD, 0x080, make_bytes(32, 0x80), 32);
    elf.write();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    check(load_elf(TEST_ELF, memory, entry, error), "a three segment file loads");

    uint32_t value = 0;
    memory.read(0x000, 1, value);
    check(value == 0x10, "the first segment is in place");

    memory.read(0x100, 1, value);
    check(value == 0x40, "the second segment is in place");

    // The third sits at a lower address than the second, which is legal.
    memory.read(0x080, 1, value);
    check(value == 0x80, "a segment at a lower address than the one before it loads");
}

static void test_zero_fill_when_memsz_is_larger()
{
    ElfBuilder elf(4);
    elf.set_entry(0);

    // 8 bytes in the file but 32 in memory, so 24 bytes get zeroed.
    elf.add_segment(PT_LOAD, 0x200, make_bytes(8, 0xC1), 32);
    elf.write();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    // Fill the region with a marker first. Memory is uninitialized, so a
    // test that did not do this could pass by accident.
    for (uint32_t i = 0; i < 32; i += 1)
    {
        memory.write(0x200 + i, 1, 0xEE);
    }

    check(load_elf(TEST_ELF, memory, entry, error), "a file with a bss segment loads");

    uint32_t value = 0;
    memory.read(0x200, 1, value);
    check(value == 0xC1, "the file bytes are copied");

    memory.read(0x207, 1, value);
    check(value == 0xC8, "the last file byte is copied");

    bool all_zero = true;
    for (uint32_t i = 8; i < 32; i += 1)
    {
        memory.read(0x200 + i, 1, value);
        if (value != 0)
        {
            all_zero = false;
        }
    }

    check(all_zero, "the rest of the segment is written as zeros");
}

static void test_segment_that_is_entirely_bss()
{
    ElfBuilder elf(4);
    elf.set_entry(0);

    std::vector<uint8_t> nothing;
    elf.add_segment(PT_LOAD, 0x300, nothing, 16);
    elf.write();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    for (uint32_t i = 0; i < 16; i += 1)
    {
        memory.write(0x300 + i, 1, 0xEE);
    }

    check(load_elf(TEST_ELF, memory, entry, error), "a segment with no file bytes loads");

    uint32_t value = 0;
    bool all_zero = true;
    for (uint32_t i = 0; i < 16; i += 1)
    {
        memory.read(0x300 + i, 1, value);
        if (value != 0)
        {
            all_zero = false;
        }
    }

    check(all_zero, "the whole segment is zeroed");
}

static void test_only_filesz_bytes_are_copied()
{
    ElfBuilder elf(4);
    elf.set_entry(0);

    // The segment claims 8 file bytes but more data follows it in the
    // file. Copying memsz instead of filesz would pull that data in.
    elf.add_segment(PT_LOAD, 0x400, make_bytes(8, 0x01), 24);
    elf.add_segment(PT_LOAD, 0x500, make_bytes(16, 0xF0), 16);
    elf.write();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    load_elf(TEST_ELF, memory, entry, error);

    uint32_t value = 0;
    memory.read(0x408, 1, value);
    check(value == 0, "the byte after the file data is zero, not the next segment's data");

    bool all_zero = true;
    for (uint32_t i = 8; i < 24; i += 1)
    {
        memory.read(0x400 + i, 1, value);
        if (value != 0)
        {
            all_zero = false;
        }
    }

    check(all_zero, "no bytes past filesz are pulled out of the file");
}

static void test_segment_larger_than_memory_is_rejected()
{
    ElfBuilder elf(4);
    elf.set_entry(0);
    elf.add_segment(PT_LOAD, 0x0, make_bytes(16, 0x11), 16);
    elf.write();

    RAM memory(8);
    uint32_t entry = 0;
    std::string error;

    check(!load_elf(TEST_ELF, memory, entry, error),
          "a segment that does not fit in memory is rejected");
    check(!error.empty(), "and comes with a message");
}

static void test_missing_file_is_rejected()
{
    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    check(!load_elf("build/does_not_exist.elf", memory, entry, error),
          "a file that cannot be opened is rejected");
    check(!error.empty(), "and comes with a message");
}

static void test_non_elf_file_is_rejected()
{
    std::ofstream file(TEST_ELF, std::ios::binary);
    file << "this is not an ELF file at all, just some plain text bytes";
    file.close();

    RAM memory(4096);
    uint32_t entry = 0;
    std::string error;

    check(!load_elf(TEST_ELF, memory, entry, error), "a file that is not an ELF is rejected");
}

static void test_entry_is_untouched_when_loading_fails()
{
    ElfBuilder elf(4);
    elf.set_entry(0x1234);
    elf.add_segment(PT_LOAD, 0x0, make_bytes(64, 0x11), 64);
    elf.write();

    RAM memory(8);
    uint32_t entry = 0xABCD;
    std::string error;

    load_elf(TEST_ELF, memory, entry, error);

    check(entry == 0xABCD, "a failed load does not set the entry point");
}

int main()
{
    test_read_u8();
    test_read_u16_is_little_endian();
    test_read_u32_is_little_endian();
    test_reads_at_an_offset();
    test_machine_field_value();
    test_reads_past_the_end_are_refused();
    test_empty_buffer();
    test_offset_near_the_top_does_not_wrap();
    test_header_offsets_match_the_spec();
    test_program_header_offsets_match_the_spec();
    test_magic_bytes();

    test_valid_header_parses();
    test_bad_magic_is_rejected();
    test_wrong_bitsize_is_rejected();
    test_wrong_endianness_is_rejected();
    test_wrong_osabi_is_rejected();
    test_wrong_type_is_rejected();
    test_wrong_machine_is_rejected();
    test_wrong_version_is_rejected();
    test_short_file_is_rejected();
    test_program_header_table_must_fit();
    test_program_header_count_cannot_overflow();
    test_every_rejection_gives_a_message();

    test_program_header_fields_are_read();
    test_program_header_at_an_offset();
    test_truncated_program_header_is_rejected();
    test_segment_must_fit_in_the_file();
    test_segment_must_fit_in_memory();
    test_segment_sizes_cannot_wrap();
    test_memsz_smaller_than_filesz_is_rejected();
    test_empty_segment_is_allowed();

    test_loads_a_single_segment();
    test_entry_point_is_set();
    test_non_loadable_segments_are_skipped();
    test_multiple_segments_load();
    test_zero_fill_when_memsz_is_larger();
    test_segment_that_is_entirely_bss();
    test_only_filesz_bytes_are_copied();
    test_segment_larger_than_memory_is_rejected();
    test_missing_file_is_rejected();
    test_non_elf_file_is_rejected();
    test_entry_is_untouched_when_loading_fails();

    std::remove(TEST_ELF);

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}