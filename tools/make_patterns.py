"""Makes the table at the end of the files that hold the films' routines (moved_routine.hpp)
from the notes above its functions:

    // @20 68:4155+12 name          twelve bytes of the program of film 20 (hex) at that place
    // @= a9 .. 60 name             a pattern as it is

    python tools/make_patterns.py ed_en_02.iso

Addresses in the program's own code, or in the pieces of the English version, are left
open: every film has others. "~3,4" at the end leaves these bytes open as well, "!3" keeps one.
"!" in front of the name: also while the System Card is shown, as in an interrupt.
"""
import re
import sys

FILES = {'src/port/film_core_moved.hpp': 'core', 'src/port/film_scenes_moved.hpp': 'scenes'}
THREE = {0x0F, 0x0C, 0x0D, 0x0E}
SHORT = {0x00, 0x08, 0x0A, 0x0B}


def length(op):
    low, high = op & 15, op >> 4
    if op in (0x73, 0xC3, 0xD3, 0xE3, 0xF3): return 7
    if op in (0x93, 0xB3): return 4
    if op in (0x20, 0x83, 0xA3) or low in THREE: return 3
    if op in (0x40, 0x60, 0x02, 0x22, 0x42, 0x62, 0x82, 0xC2, 0xD4, 0x54, 0xF4) or low in (8, 10, 11): return 1
    if low == 9: return 3 if high & 1 else 2
    return 2


def pattern(code, open_, kept):
    out, i, card = [], 0, False
    while i < len(code):
        op, n = code[i], length(code[i])
        part = ['%02x' % b for b in code[i:i + n]]
        if n == 3 and i + 2 >= len(code) and i + 1 < len(code): part[1] = '..'
        if op == 0xA9 and (code[i + 2:i + 4] in (b'\x85\x25', b'\x85\x26') or code[i + 2:i + 5] in (b'\x8d\x6e\xe6', b'\x8d\x6f\xe6')): part[1] = '..'     # an address in two halves
        if n == 3 and (op & 15) != 15 and op != 0x83 and i + 2 < len(code):
            to = code[i + 1] | code[i + 2] << 8
            if 0x4000 <= to < 0xE000 or 0xF000 <= to < 0xFF00: part[1] = part[2] = '..'
        out += part
        i += n
    out = out[:len(code)]
    for i in open_: out[i] = '..'
    for i in kept: out[i] = '%02x' % code[i]
    return ' '.join(out)


def main():
    disc = open(sys.argv[1], 'rb')
    for file, space in FILES.items():
        text = open(file).read()
        head = text[:text.index('// table made by')] if '// table made by' in text else None
        if head is None: continue
        rows, waiting = [], []
        for line in head.split('\n'):
            note = re.match(r'// @(\S+) (.*)$', line)
            if note:
                where, rest = note.groups()
                marks = re.search(r'\s+((?:[~!][\d,]+\s*)+)$', rest)
                open_, kept = [], []
                if marks:
                    rest = rest[:marks.start()]
                    for kind, numbers in re.findall(r'([~!])([\d,]+)', marks[1]): (open_ if kind == '~' else kept).extend(int(n) for n in numbers.split(','))
                if where == '=':
                    always = rest.startswith('! ')
                    found = re.match(r'((?:(?:[0-9a-f]{2}|\.\.) )+)(.*)', rest[2 * always:])
                    code, name = found[1].strip(), '!' * always + found[2]
                else:
                    found = re.match(r'(\w\w):(\w{4})\+(\d+) (.*)', rest)
                    bank, address, size, name = int(found[1], 16), int(found[2], 16), int(found[3]), found[4]
                    disc.seek(int(where, 16) * 0x40000 + 0x1000 + (bank - 0x68) * 0x2000 + (address & 0x1FFF))
                    code = pattern(disc.read(size), open_, kept)
                assert 8 <= len(code.split()) <= 48, line
                waiting.append((name.lstrip('!').strip(), code, name.startswith('!')))
                continue
            function = re.match(r'(?:template .*> )?inline bool (\w+)\(Core& m\)', line)
            if function and waiting:
                for name, code, anywhere in waiting:
                    rows.append(f'    {{"film: {name}", {{"{code}"}}, kernel::live<{function[1]}>{", true" if anywhere else ""}}},')
                waiting = []
        assert not waiting, waiting
        open(file, 'w').write(head + '// table made by tools/make_patterns.py\ninline const std::vector<Routine> table{\n' + '\n'.join(rows) + '\n};\n\n} // namespace ed::moved::' + space + '\n')
        print(file, len(rows), 'entries')


if __name__ == '__main__':
    main()
