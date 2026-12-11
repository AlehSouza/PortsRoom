#!/usr/bin/env python3
"""PortsRoom: turns a game's translation (<game>/traducao/*.json, our own text) into the blob
that the N64 frontend links into the .exe (see src/zelda_texto.c). No game data is involved.

Each json file is a list of {"id": "0102", "h": "<11-byte header, hex>", "pt": "text"} in the
game's message table order; files are read in name order and must cover the whole table.
Text format: plain characters (the game font: ASCII, accented Latin letters, ã õ Ã Õ) and
{tags} for control codes: {n} new line (a real line break after it is ignored), colours
{c0} {red} {green} {blue} {yellow} {lblue} {pink} {silver} {orange}, {BOX} {BOX2} new box,
{PLAYER} the hero's name, {I}...{/I} instant text, {XX} any other code byte, {XX:YYYY} a code
with argument bytes, {{ a literal brace.
Usage: gerar_texto.py <traducao dir> out.bin
"""
import json, os, struct, sys

ACC = "ÀÁÂÄÇÈÉÊËÌÍÎÏÑÒÓÔÖÙÚÛÜßàáâäçèéêëìíîïñòóôöùúûü¡¿ª"
TILDE = {'Ã': 0x83, 'Õ': 0x91, 'ã': 0x9A, 'õ': 0xA8}  # drawn over Ä Ö ä ö at start-up
NAMES = {0x11: 'n', 0x10: 'BOX', 0x12: 'BOX2', 0x13: 'RST', 0x15: 'NOSKIP', 0x16: 'PLAYER',
         0x17: 'I', 0x18: '/I', 0x19: 'PERSIST', 0x1A: '1A', 0xBF: 'END', 0xC2: 'CHOICE2',
         0xC3: 'CHOICE3'}
COLORS = {0: 'c0', 1: 'red', 2: 'green', 3: 'blue', 4: 'yellow', 5: 'lblue', 6: 'pink',
          7: 'silver', 8: 'orange'}
RN = {v: k for k, v in NAMES.items()}
RC = {v: k for k, v in COLORS.items()}


def encode(s, where=''):
    out = bytearray()
    s = s.replace('{n}\n', '{n}')
    i = 0
    while i < len(s):
        ch = s[i]
        if ch == '{':
            if s[i + 1] == '{':
                out.append(ord('{'))
                i += 2
                continue
            j = s.index('}', i)
            t = s[i + 1:j]
            i = j + 1
            if t in RC:
                out.append(RC[t])
            elif t in RN:
                out.append(RN[t])
            elif ':' in t:
                a, v = t.split(':')
                out.append(int(a, 16))
                out += bytes.fromhex(v)
            else:
                out.append(int(t, 16))
            continue
        i += 1
        if ch == '\n':
            continue
        if ch in TILDE:
            out.append(TILDE[ch])
        elif ch in ACC:
            out.append(0x80 + ACC.index(ch))
        elif 0x20 <= ord(ch) < 0x7F:
            out.append(ord(ch))
        else:
            raise SystemExit(f'{where}: character not in the game font: {ch!r}')
    out.append(0xBF)
    return bytes(out)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    msgs = []
    for name in sorted(os.listdir(src)):
        if name.endswith('.json'):
            with open(os.path.join(src, name), encoding='utf-8') as f:
                msgs += json.load(f)
    ids = [int(m['id'], 16) for m in msgs]
    if ids != sorted(set(ids)):
        raise SystemExit('message ids must be unique and in table order')
    data = bytearray()
    offs = []
    for m in msgs:
        offs.append(len(data))
        hdr = bytes.fromhex(m['h'])
        assert len(hdr) == 11, m['id']
        body = hdr + encode(m['pt'], m['id'])
        if len(body) > 1264:
            raise SystemExit(f"{m['id']}: message too long for the game's buffer ({len(body)} bytes)")
        data += body
        while len(data) % 4:
            data.append(0)
    blob = bytearray(b'PRTX0001' + struct.pack('>II', len(msgs), len(data)))
    blob += b''.join(struct.pack('>H', i) for i in ids)
    while len(blob) % 4:
        blob.append(0)
    blob += b''.join(struct.pack('>I', o) for o in offs)
    blob += data
    with open(dst, 'wb') as f:
        f.write(blob)
    print(f'>> Translation: {len(msgs)} messages, {len(blob) // 1024} KB')


if __name__ == '__main__':
    main()
