"""Checks connecting_*.hpp: at every place it says a call is made from, the
original must have a call (JSR, $20) to the stated address.

    python tools/check_calls.py ed_en_02.iso [recorded files of ED_STRICT...]
"""
import re
import sys

disc = open(sys.argv[1], 'rb').read(0x80000)
seen = {}
for name in sys.argv[2:]:
    for line in open(name):
        place, pc, _, code = line.split()
        for i, b in enumerate(bytes.fromhex(code)):
            seen[(int(place, 16) >> 13, int(pc, 16) + i)] = b
FAR = {0x69: 0x4857, 0x6A: 0x485D, 0x6B: 0x4863, 0x6C: 0x4869, 0x6D: 0x486F, 0x6E: 0x4875, 0x6F: 0x487B, 0x70: 0x4881, 0x71: 0x4887}


def byte(bank, a):
    if 0x68 <= bank < 0x73:
        return disc[0x41000 + (bank - 0x68) * 0x2000 + (a & 0x1FFF)]
    return seen.get((bank, a))


bank, bad, good, unknown = None, 0, 0, 0
for line in [l for f in ('connecting_routines', 'connecting_menus', 'connecting_story', 'connecting_map', 'connecting_start') for l in open(f'src/port/{f}.hpp')]:
    note = re.match(r'// @(\w\w):', line)
    if note:
        bank = int(note[1], 16)
    for kind, at, to in re.findall(r'\b(short_call|call|other_bank|card|rest|ask_player|text|sound|message|level_line|ask_whose|card_call|card_until_done)\(m, 0x(\w{4})(?:, 0x(\w+))?', line):
        at = int(at, 16)
        code = [byte(bank, at + i) for i in range(3)]
        if None in code:
            unknown += 1
            continue
        target = code[1] | code[2] << 8
        want = int(to, 16) if to and kind == 'call' else FAR.get(int(to, 16)) if to and kind == 'other_bank' else {'card': 0x3B1E, 'ask_player': 0x3B24, 'text': 0x500A, 'sound': 0x4ACD, 'message': 0x6CD7, 'level_line': 0x6B97, 'ask_whose': 0x485D, 'card_call': 0x3CFF, 'card_until_done': 0x3CFB}.get(kind)
        if kind == "short_call":
            good += code[0] == 0x44
            continue
        if code[0] != 0x20 or (want and target != want):
            bad += 1
            print(f'{bank:02x}:{at:04x} {kind} wants {want or 0:04x}, there is', ' '.join('%02x' % c for c in code), '|', line.strip()[:70])
        else:
            good += 1
print(good, 'right,', bad, 'wrong,', unknown, 'not known')
