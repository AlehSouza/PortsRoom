#!/usr/bin/env python3
# PortsRoom: packs the PPSSPP data files the PSP frontend needs into one .xz blob that goes
# inside the .exe (src/portsroom_sistema.S) and is unpacked into sistema/PPSSPP/ on first start.
# Format (before xz): repeated [u32 name length][name][u32 size][data], little endian.
# Usage: empacotar_sistema.py <ppsspp>/assets out.xz
import lzma, os, struct, sys

# compat.ini: per-game fixes (God of War has several). ppge_atlas: the PSP's own dialogs (save
# screens). flash0/font: the PSP system fonts, Latin ones only (the Japanese and Korean fonts are
# 6 MB and our games are Western releases). vfpu: tables for exact VFPU math.
WANTED_FILES = ['compat.ini', 'compatvr.ini', 'knownfuncs.ini', 'langregion.ini',
                'ppge_atlas.zim', 'ppge_atlas.meta']
WANTED_DIRS = ['flash0', 'vfpu']

def main():
    assets, out = sys.argv[1], sys.argv[2]
    names = [n for n in WANTED_FILES if os.path.isfile(os.path.join(assets, n))]
    for d in WANTED_DIRS:
        for root, _, files in os.walk(os.path.join(assets, d)):
            for f in sorted(files):
                if f.endswith('.pgf') and not f.startswith('ltn'):
                    continue
                names.append(os.path.relpath(os.path.join(root, f), assets).replace(os.sep, '/'))
    blob = bytearray()
    for n in names:
        with open(os.path.join(assets, n), 'rb') as f:
            data = f.read()
        nb = n.encode('utf-8')
        blob += struct.pack('<I', len(nb)) + nb + struct.pack('<I', len(data)) + data
    with open(out, 'wb') as f:
        f.write(lzma.compress(bytes(blob), format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC32,
                              filters=[{'id': lzma.FILTER_LZMA2, 'preset': 9 | lzma.PRESET_EXTREME}]))
    print('%d arquivos, %.1f MB -> %.1f MB' % (len(names), len(blob) / 1e6, os.path.getsize(out) / 1e6))

if __name__ == '__main__':
    main()
