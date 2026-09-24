/**
 * Name: Philip Marino
 * Date: September 23, 2026
 * Synopsis: Checks the ELF loader against the real test file and memory
 *           dump from the course directory. The loader's parsed values are
 *           compared to what the viewelf utility reported, and the bytes
 *           it puts in memory are compared to the dump viewelf produced.
 *           Only the loaded ranges are compared, since memory outside them
 *           is uninitialized here and zero in the reference dump.
 */

#include "../src/elf.cpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static uint32_t failures = 0;

static const char *ELF_PATH = "tests/data/stdio.elf";
static const char *DUMP_PATH = "tests/data/memdump.bin";

// viewelf reports these three loadable segments for stdio.elf
struct Segment
{
    uint32_t offset;
    uint32_t vaddr;
    uint32_t filesz;
    uint32_t memsz;
};

static const uint32_t MACHINE_MEMORY = 1048576; // the 1 MiB machine viewelf dumps
static const uint32_t EXPECTED_ENTRY = 0x000024F0;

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

// Reads a whole file into a byte buffer. Returns false if it is not there.
static bool slurp(const char *path, std::vector<uint8_t> &buffer)
{
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open())
    {
        return false;
    }

    file.seekg(0, std::ios::end);
    std::streamoff length = file.tellg();
    file.seekg(0, std::ios::beg);

    buffer.resize(static_cast<uint32_t>(length));
    if (length > 0)
    {
        file.read(reinterpret_cast<char *>(&buffer[0]), length);
    }

    return true;
}

// The three loadable segments viewelf reported, in the order it listed them.
static std::vector<Segment> expected_segments()
{
    std::vector<Segment> segments;

    Segment one;
    one.offset = 0x1000;
    one.vaddr = 0x0000;
    one.filesz = 13796;
    one.memsz = 13796;
    segments.push_back(one);

    Segment two;
    two.offset = 0x4708;
    two.vaddr = 0x3708;
    two.filesz = 2628;
    two.memsz = 2628;
    segments.push_back(two);

    Segment three;
    three.offset = 0x4600;
    three.vaddr = 0x3600;
    three.filesz = 262;
    three.memsz = 262;
    segments.push_back(three);

    return segments;
}

static void test_header_matches_viewelf()
{
    std::vector<uint8_t> file;
    if (!slurp(ELF_PATH, file))
    {
        check(false, "stdio.elf is present in tests/data");
        return;
    }

    ElfHeader header;
    std::string error;

    check(parse_elf_header(file, header, error), "stdio.elf passes every header check");
    check(header.entry == EXPECTED_ENTRY, "the entry point is 0x24f0 as viewelf reports");
    check(header.phentsize == PH_SIZE, "each program header is 32 bytes");
    check(header.phnum == 5, "the file has five program headers");
}

static void test_program_headers_match_viewelf()
{
    std::vector<uint8_t> file;
    if (!slurp(ELF_PATH, file))
    {
        check(false, "stdio.elf is present in tests/data");
        return;
    }

    ElfHeader header;
    std::string error;
    parse_elf_header(file, header, error);

    std::vector<Segment> expected = expected_segments();
    std::vector<Segment> found;
    uint32_t skipped = 0;

    for (uint32_t i = 0; i < header.phnum; i += 1)
    {
        uint32_t entry_offset = header.phoff + header.phentsize * i;

        ProgramHeader ph;
        if (!parse_program_header(file, entry_offset, ph, error))
        {
            check(false, "every program header parses");
            return;
        }

        if (ph.type != PT_LOAD)
        {
            skipped += 1;
            continue;
        }

        Segment segment;
        segment.offset = ph.offset;
        segment.vaddr = ph.vaddr;
        segment.filesz = ph.filesz;
        segment.memsz = ph.memsz;
        found.push_back(segment);
    }

    check(skipped == 2, "two headers are skipped as non-loadable");
    check(found.size() == 3, "three loadable segments are found");

    if (found.size() != 3)
    {
        return;
    }

    bool all_match = true;
    for (uint32_t i = 0; i < 3; i += 1)
    {
        if (found[i].offset != expected[i].offset ||
            found[i].vaddr != expected[i].vaddr ||
            found[i].filesz != expected[i].filesz ||
            found[i].memsz != expected[i].memsz)
        {
            all_match = false;

            std::cout << "  segment " << i << " differs:\n";
            std::cout << "    expected offset " << expected[i].offset
                      << " vaddr " << expected[i].vaddr
                      << " filesz " << expected[i].filesz
                      << " memsz " << expected[i].memsz << "\n";
            std::cout << "    found    offset " << found[i].offset
                      << " vaddr " << found[i].vaddr
                      << " filesz " << found[i].filesz
                      << " memsz " << found[i].memsz << "\n";
        }
    }

    check(all_match, "every segment's fields match what viewelf reported");
}

static void test_memory_matches_the_dump()
{
    std::vector<uint8_t> dump;
    if (!slurp(DUMP_PATH, dump))
    {
        check(false, "memdump.bin is present in tests/data");
        return;
    }

    check(dump.size() == MACHINE_MEMORY, "the dump is one mebibyte");

    RAM memory(MACHINE_MEMORY);
    uint32_t entry = 0;
    std::string error;

    if (!load_elf(ELF_PATH, memory, entry, error))
    {
        std::cout << "  load failed: " << error << "\n";
        check(false, "stdio.elf loads");
        return;
    }

    check(entry == EXPECTED_ENTRY, "the loader reports the same entry point");

    // Only the loaded ranges are compared. Memory outside them is
    // uninitialized here, while the reference dump has zeros there.
    std::vector<Segment> segments = expected_segments();

    for (uint32_t s = 0; s < segments.size(); s += 1)
    {
        uint32_t start = segments[s].vaddr;
        uint32_t length = segments[s].memsz;

        uint32_t mismatches = 0;
        uint32_t first_bad = 0;

        for (uint32_t i = 0; i < length; i += 1)
        {
            uint32_t value = 0;
            memory.read(start + i, 1, value);

            if (static_cast<uint8_t>(value) != dump[start + i])
            {
                if (mismatches == 0)
                {
                    first_bad = start + i;
                }

                mismatches += 1;
            }
        }

        if (mismatches > 0)
        {
            std::cout << "  segment at 0x" << std::hex << start << std::dec
                      << " has " << mismatches << " differing bytes, first at 0x"
                      << std::hex << first_bad << std::dec << "\n";
        }

        if (s == 0)
        {
            check(mismatches == 0, "the first segment matches the dump byte for byte");
        }
        else if (s == 1)
        {
            check(mismatches == 0, "the second segment matches the dump byte for byte");
        }
        else
        {
            check(mismatches == 0, "the third segment matches the dump byte for byte");
        }
    }
}

static void test_first_bytes_match_the_hexdump()
{
    // The first sixteen bytes viewelf's hexdump shows at address 0.
    uint8_t expected[16];
    expected[0] = 0x13;
    expected[1] = 0x01;
    expected[2] = 0x01;
    expected[3] = 0xfa;
    expected[4] = 0x23;
    expected[5] = 0x2e;
    expected[6] = 0x11;
    expected[7] = 0x04;
    expected[8] = 0x23;
    expected[9] = 0x2c;
    expected[10] = 0x81;
    expected[11] = 0x04;
    expected[12] = 0x13;
    expected[13] = 0x04;
    expected[14] = 0x01;
    expected[15] = 0x06;

    RAM memory(MACHINE_MEMORY);
    uint32_t entry = 0;
    std::string error;

    if (!load_elf(ELF_PATH, memory, entry, error))
    {
        check(false, "stdio.elf loads");
        return;
    }

    bool all_match = true;
    for (uint32_t i = 0; i < 16; i += 1)
    {
        uint32_t value = 0;
        memory.read(i, 1, value);

        if (static_cast<uint8_t>(value) != expected[i])
        {
            all_match = false;
        }
    }

    check(all_match, "the first sixteen bytes match the hexdump in the writeup");
}

int main()
{
    test_header_matches_viewelf();
    test_program_headers_match_viewelf();
    test_memory_matches_the_dump();
    test_first_bytes_match_the_hexdump();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}