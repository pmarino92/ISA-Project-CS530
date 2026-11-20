#!/usr/bin/env python3
"""
Prints the function symbols in a 32-bit ELF file, sorted by address.
Give it an address and it says which function that address falls in.

    python3 elfsym.py stdio.elf
    python3 elfsym.py stdio.elf 0x1990
"""

import struct
import sys


def read_u16(data, at):
    return struct.unpack_from("<H", data, at)[0]


def read_u32(data, at):
    return struct.unpack_from("<I", data, at)[0]


def section_headers(data):
    shoff = read_u32(data, 0x20)
    shentsize = read_u16(data, 0x2E)
    shnum = read_u16(data, 0x30)

    headers = []

    for i in range(shnum):
        at = shoff + i * shentsize
        headers.append({
            "name": read_u32(data, at + 0x00),
            "type": read_u32(data, at + 0x04),
            "offset": read_u32(data, at + 0x10),
            "size": read_u32(data, at + 0x14),
            "link": read_u32(data, at + 0x18),
            "entsize": read_u32(data, at + 0x24),
        })

    return headers


def symbols(data):
    found = []

    for header in section_headers(data):
        # 2 is SHT_SYMTAB
        if header["type"] != 2:
            continue

        strtab = section_headers(data)[header["link"]]
        count = header["size"] // header["entsize"]

        for i in range(count):
            at = header["offset"] + i * header["entsize"]

            name_offset = read_u32(data, at + 0x00)
            value = read_u32(data, at + 0x04)
            size = read_u32(data, at + 0x08)
            info = data[at + 0x0C]

            # the low four bits of info are the symbol type, 2 is a function
            if info & 0xF != 2:
                continue

            start = strtab["offset"] + name_offset
            end = data.index(b"\0", start)
            name = data[start:end].decode("utf-8", "replace")

            found.append((value, size, name))

    found.sort()
    return found


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1

    with open(sys.argv[1], "rb") as handle:
        data = handle.read()

    functions = symbols(data)

    if len(sys.argv) >= 3:
        wanted = int(sys.argv[2], 0)

        for value, size, name in functions:
            if value <= wanted and (size == 0 or wanted < value + size):
                offset = wanted - value
                print("0x%x is in %s (starts at 0x%x, +%d bytes)"
                      % (wanted, name, value, offset))
                return 0

        print("0x%x is not inside any function symbol" % wanted)
        return 0

    for value, size, name in functions:
        print("0x%08x  %6d  %s" % (value, size, name))

    return 0


if __name__ == "__main__":
    sys.exit(main())