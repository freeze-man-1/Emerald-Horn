"""Makes the table at the end of src/port/film_*_moved.hpp from the lines
"// @OFFSET-END name" above its functions.

    python tools/make_scene_patterns.py FILE ed_en_02.iso [the Japanese track 2...]

OFFSET and END are places on the English disc (hexadecimal) where a routine that the
function replaces starts and ends. All other places with the same instructions are looked
for on the discs. Bytes that differ from place to place become ".." in the pattern, and are
listed, since the function has to read them from the code. The pattern gets as long as it
must be to fit nowhere else. "~3,4" behind a name: these bytes change while playing.
"fixed": only places with the same addresses, too.
"@= bytes  name" gives the pattern itself.
"any" behind a name: also used in interrupts, when the System Card is shown.
"""
import pickle
import re
import sys


def length(op):
    low, high = op & 15, op >> 4
    if op in (0x44, 0x03, 0x13, 0x23, 0x43, 0x53):
        return 2
    if op in (0x73, 0xC3, 0xD3, 0xE3, 0xF3):
        return 7
    if op in (0x93, 0xB3):
        return 4
    if op in (0x83, 0xA3, 0x20) or low == 15:
        return 3
    if op in (0x40, 0x60, 0x02, 0x22, 0x42, 0x62, 0x82, 0xC2, 0xD4, 0x54, 0xF4) or low in (8, 10, 11):
        return 1
    if low in (12, 13, 14):
        return 3
    if low == 9:
        return 3 if high & 1 else 2
    return 2


def instructions(code):
    at = 0
    while at < len(code):
        yield at, length(code[at])
        at += length(code[at])


def has_address(op, size):
    return size in (4, 7) or (size == 3 and op & 15 != 15 and op not in (0x83,))


def pattern(code, free):
    return b''.join(b'.' if i in free else re.escape(code[i:i + 1]) for i in range(len(code)))


def main():
    file, discs = sys.argv[1], [open(n, 'rb').read() for n in sys.argv[2:]]
    try:
        kept = pickle.load(open('/tmp/make_scene_patterns.cache', 'rb'))
    except OSError:
        kept = {}

    def find(expression):
        if expression not in kept:
            kept[expression] = [(d, m.start()) for d, disc in enumerate(discs) for m in re.finditer(expression, disc, re.S)]
        return kept[expression]

    text = open(file).read()
    head = text[:text.index('// table made by')]
    rows, waiting = [], []
    for line in head.split('\n'):
        note = re.match(r'// @(\w+)-(\w+) (.+)$', line)
        by_hand = re.match(r'// @= ([0-9A-Fa-f. ]+?)  (.+)$', line)       # code that is changed while playing: written out
        if by_hand:
            waiting.append((None, by_hand[1], by_hand[2]))
            continue
        if note:
            waiting.append((int(note[1], 16), int(note[2], 16), note[3]))
            continue
        function = re.match(r'(?:template .*> )?inline bool (\w+)\(Core& m\)', line)
        if not function or not waiting:
            continue
        for start, end, name in waiting:
            if start is None:
                rows.append(f'    {{"{name}", Pattern("{end}"), kernel::live<{function[1]}>{", true" if name.endswith("  any") else ""}}},'.replace('  any"', '"'))
                continue
            words = name.split('  ')
            name, extra = words[0], ' '.join(words[1:])
            changes = {int(x) for m in re.findall(r'~([\d,]+)', extra) for x in m.split(',')}
            code = discs[0][start:end]
            free = set(changes)
            parts = list(instructions(code))
            for at, size in parts:
                if has_address(code[at], size) and 'fixed' not in extra.split():
                    free |= set(range(at + 1, at + size))
                if at + size > len(code):
                    print(f'{name}: ends inside an instruction')
            if len(code) - len(free) < 4:                       # too few bytes to look for: all right wherever it fits
                shown = ' '.join('..' if i in free else '%02X' % code[i] for i in range(len(code))) + ' ..' * (8 - len(code))
                rows.append(f'    {{"{name}", Pattern("{shown}"), kernel::live<{function[1]}>{", true" if "any" in extra.split() else ""}}},')
                continue
            places = find(pattern(code, free))
            differ = {i for i in range(len(code)) if any(discs[d][p + i] != code[i] for d, p in places)} | changes
            for size in range(min(len(code), 8), min(len(code), 48) + 1):
                wild = {i for i in range(size) if i in differ}
                if len(find(pattern(code[:size], wild))) <= len(places):
                    break
            else:
                print(f'{name}: the pattern also fits elsewhere: {len(find(pattern(code[:size], wild)))} places, {len(places)} right')
            shown = ' '.join('..' if i in wild else '%02X' % code[i] for i in range(size)) + ' ..' * (8 - size)
            groups = ','.join(map(str, sorted(differ)))
            print(f'{function[1]:28s} {len(places):3d} places, {len(code):3d} bytes, pattern {size}' + (f', differ {groups}' if groups else ''))
            rows.append(f'    {{"{name}", Pattern("{shown}"), kernel::live<{function[1]}>{", true" if "any" in extra.split() else ""}}},')
        waiting = []
    if waiting:
        raise SystemExit(f'no function for {waiting}')
    pickle.dump(kept, open('/tmp/make_scene_patterns.cache', 'wb'))
    space = re.search(r'namespace (ed::moved::\w+) \{', head)[1]
    open(file, 'w').write(head + '// table made by tools/make_scene_patterns.py\ninline const std::vector<Routine> table{\n' + '\n'.join(rows) + '\n};\n\n} // namespace ' + space + '\n')


if __name__ == '__main__':
    main()
