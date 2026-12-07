#!/usr/bin/env python3
"""Fix up a Sega 32X ROM header: title fields, region and the MD checksum.

The Mega Drive boot ROM (and PicoDrive) validate the word at 0x18E against the
sum of every word from 0x200 to the end of the image.
"""
import sys


def patch_ascii(rom, offset, text, length):
    b = text.encode("ascii", "replace")[:length]
    b = b + b" " * (length - len(b))
    rom[offset:offset + length] = b


def main():
    path = sys.argv[1]
    title = sys.argv[2] if len(sys.argv) > 2 else "STAR FRAG 3D 32X"

    with open(path, "rb") as f:
        rom = bytearray(f.read())

    if len(rom) < 0x200:
        raise SystemExit("rom too small: %d bytes" % len(rom))

    # 0x100 console name must start with "SEGA 32X" for the adapter to engage
    patch_ascii(rom, 0x100, "SEGA 32X", 16)
    patch_ascii(rom, 0x120, title, 48)   # domestic name
    patch_ascii(rom, 0x150, title, 48)   # overseas name

    # ROM end address (last byte) at 0x1A4
    end = len(rom) - 1
    rom[0x1A4:0x1A8] = bytes([(end >> 24) & 255, (end >> 16) & 255, (end >> 8) & 255, end & 255])

    # checksum: sum of all words from 0x200 to EOF, 16-bit wrap
    checksum = 0
    for i in range(0x200, len(rom) - 1, 2):
        checksum = (checksum + ((rom[i] << 8) | rom[i + 1])) & 0xFFFF
    rom[0x18E] = (checksum >> 8) & 0xFF
    rom[0x18F] = checksum & 0xFF

    with open(path, "wb") as f:
        f.write(rom)

    print("romfix: title=%r checksum=0x%04X size=%d" % (title, checksum, len(rom)))


if __name__ == "__main__":
    main()
