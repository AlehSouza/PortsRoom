#!/usr/bin/env python3
"""PortsRoom: packs the owner's N64 ROM for a PRIVATE build (never publish the result).

Zelda-style ROMs (OoT/MM) keep most files Yaz0-compressed, which hides redundancy from a general
compressor. This tool decompresses every file listed in the ROM's dmadata table, marks them as
uncompressed in that table, fixes the CIC-6105 boot checksum and writes the whole ROM as .xz.
That makes the private .exe small enough to copy around (OoT: 32 MB ROM -> about 18 MB).
ROMs without such a table are just compressed as they are.
Usage: preparar_rom_privada.py rom.z64 out.xz
"""
import lzma, struct, sys

def yaz0(src):
    size = struct.unpack('>I', src[4:8])[0]
    dst = bytearray(); s = 16
    while len(dst) < size:
        code = src[s]; s += 1
        for bit in range(8):
            if len(dst) >= size:
                break
            if code & (0x80 >> bit):
                dst.append(src[s]); s += 1
            else:
                b1, b2 = src[s], src[s + 1]; s += 2
                dist = ((b1 & 0xF) << 8 | b2) + 1; n = b1 >> 4
                if n == 0:
                    n = src[s] + 0x12; s += 1
                else:
                    n += 2
                for _ in range(n):
                    dst.append(dst[-dist])
    return bytes(dst)

def crc_6105(rom):
    M = 0xFFFFFFFF; t1 = t2 = t3 = t4 = t5 = t6 = 0xDF26F436
    for i in range(0x1000, 0x101000, 4):
        d = struct.unpack('>I', rom[i:i + 4])[0]
        if (t6 + d) & M < t6: t4 = (t4 + 1) & M
        t6 = (t6 + d) & M; t3 ^= d
        r = ((d << (d & 0x1F)) | (d >> (32 - (d & 0x1F)))) & M if d & 0x1F else d
        t5 = (t5 + r) & M
        t2 = t2 ^ r if t2 > d else t2 ^ t6 ^ d
        t1 = (t1 + (struct.unpack('>I', rom[0x750 + (i & 0xFF):0x754 + (i & 0xFF)])[0] ^ d)) & M
    return (t6 ^ t4 ^ t3) & M, (t5 ^ t2 ^ t1) & M

def to_big_endian(rom):
    magic = rom[:4]
    if magic == b'\x37\x80\x40\x12':
        b = bytearray(rom); b[0::2], b[1::2] = rom[1::2], rom[0::2]; return bytes(b)
    if magic == b'\x40\x12\x37\x80':
        b = bytearray(len(rom))
        for k in range(4): b[k::4] = rom[3 - k::4]
        return bytes(b)
    return rom

def decompress(rom):
    dma = rom.find(struct.pack('>4I', 0, 0x1060, 0, 0))
    if dma < 0 or dma > 0x20000:
        return None
    entries = []
    while True:
        e = struct.unpack('>4I', rom[dma + 16 * len(entries):dma + 16 * len(entries) + 16])
        if entries and e[0] == 0 and e[1] == 0:
            break
        entries.append(e)
    out = bytearray(max(e[1] for e in entries))
    for vs, ve, ps, pe in entries:
        if ps == 0xFFFFFFFF:
            continue
        data = yaz0(rom[ps:pe]) if pe else rom[ps:ps + ve - vs]
        out[vs:vs + (ve - vs)] = data[:ve - vs]
    for k, (vs, ve, ps, pe) in enumerate(entries):
        out[dma + 16 * k:dma + 16 * k + 16] = struct.pack('>4I', vs, ve, 0xFFFFFFFF if ps == 0xFFFFFFFF else vs, 0)
    if len(out) % 0x100000:
        out += bytes(0x100000 - len(out) % 0x100000)
    return out

def main():
    rom = to_big_endian(open(sys.argv[1], 'rb').read())
    dec = decompress(rom)
    if dec is not None and struct.unpack('>II', rom[0x10:0x18]) == crc_6105(rom):
        dec[0x10:0x18] = struct.pack('>II', *crc_6105(dec))
        rom = bytes(dec)
        print('>> ROM decompressed to %d MB for packing' % (len(rom) >> 20))
    with open(sys.argv[2], 'wb') as f:
        f.write(lzma.compress(rom, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC32,
                              filters=[{'id': lzma.FILTER_LZMA2, 'preset': 9 | lzma.PRESET_EXTREME,
                                        'dict_size': 64 << 20}]))

main()
