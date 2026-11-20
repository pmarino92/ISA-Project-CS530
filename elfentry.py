#!/usr/bin/env python3
"""
Prints the entry point, the loadable segments, the symbols near the
entry, and the first instruction words at the entry address.

    python3 elfentry.py stdio.elf
"""

import struct
import sys


def u16(d, at):
    return struct.unpack_from("<H", d, at)[0]


def u32(d, at):
    return struct.unpack_from("<I", d, at)[0]


def sections(d):
    shoff = u32(d, 0x20)
    shentsize = u16(d, 0x2E)
    shnum = u16(d, 0x30)

    out = []
    for i in range(shnum):
        at = shoff + i * shentsize
        out.append({
            "type": u32(d, at + 0x04),
            "offset": u32(d, at + 0x10),
            "size": u32(d, at + 0x14),
            "link": u32(d, at + 0x18),
            "entsize": u32(d, at + 0x24),
        })
    return out


def all_symbols(d):
    secs = sections(d)
    out = []

    for s in secs:
        if s["type"] != 2:
            continue

        strtab = secs[s["link"]]
        count = s["size"] // s["entsize"]

        for i in range(count):
            at = s["offset"] + i * s["entsize"]
            name_off = u32(d, at + 0x00)
            value = u32(d, at + 0x04)
            size = u32(d, at + 0x08)
            info = d[at + 0x0C]

            start = strtab["offset"] + name_off
            end = d.index(b"\0", start)
            name = d[start:end].decode("utf-8", "replace")

            if name:
                out.append((value, size, info & 0xF, name))

    out.sort()
    return out


def segments(d):
    phoff = u32(d, 0x1C)
    phentsize = u16(d, 0x2A)
    phnum = u16(d, 0x2C)

    out = []
    for i in range(phnum):
        at = phoff + i * phentsize
        out.append({
            "type": u32(d, at + 0x00),
            "offset": u32(d, at + 0x04),
            "vaddr": u32(d, at + 0x08),
            "filesz": u32(d, at + 0x10),
            "memsz": u32(d, at + 0x14),
        })
    return out


def main():
    with open(sys.argv[1], "rb") as handle:
        d = handle.read()

    entry = u32(d, 0x18)
    print("entry point: 0x%x" % entry)
    print()

    print("loadable segments:")
    for s in segments(d):
        if s["type"] != 1:
            continue
        print("  offset 0x%-6x vaddr 0x%-6x filesz %-6d memsz %d"
              % (s["offset"], s["vaddr"], s["filesz"], s["memsz"]))
    print()

    print("symbols named _start or park, and anything within 64 bytes of the entry:")
    for value, size, kind, name in all_symbols(d):
        near = abs(value - entry) <= 64
        named = name in ("_start", "park")
        if near or named:
            print("  0x%08x  size %-5d type %d  %s" %
                  (value, size, kind, name))
    print()

    # map the entry back to a file offset through its segment
    for s in segments(d):
        if s["type"] != 1:
            continue
        if s["vaddr"] <= entry < s["vaddr"] + s["filesz"]:
            at = s["offset"] + (entry - s["vaddr"])
            print("first 20 words at the entry (file offset 0x%x):" % at)
            for i in range(20):
                word = int.from_bytes(d[at + i * 4:at + i * 4 + 4], "little")
                print("  0x%08x: 0x%08x" % (entry + i * 4, word))
            return 0

    print("the entry is not inside any loadable segment")
    return 0


if __name__ == "__main__":
    sys.exit(main())
