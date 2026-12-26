"""Makes the table at the end of src/port/connecting_*.hpp from the lines
"// @bank:address name" above its functions.

    python tools/make_entries.py ed_en_02.iso [recorded files of ED_STRICT...]

The first eight bytes at every address are taken from the disc, so that a routine is
only used where that code is. "~1" behind a name: byte 1 of them changes while playing.
"  !": also while the System Card is shown, as in interrupts and before the game runs.
"""
import re
import sys

FILES = {'src/port/connecting_routines.hpp': 'live_table', 'src/port/connecting_menus.hpp': 'menu_live_table', 'src/port/connecting_story.hpp': 'story_live_table', 'src/port/connecting_map.hpp': 'map_live_table', 'src/port/connecting_start.hpp': 'start_live_table', 'src/port/connecting_rest.hpp': 'rest_live_table'}


def main():
    disc = open(sys.argv[1], 'rb').read(0x80000)
    seen = {}
    for name in sys.argv[2:]:
        for line in open(name):
            place, pc, _, code = line.split()
            seen.setdefault((int(place, 16) >> 13, int(pc, 16)), bytes.fromhex(code))
    for file, table in FILES.items():
        make(file, table, disc, seen)


def make(file, name_of_table, disc, seen):
    text = open(file).read()
    head = text[:text.index('// table made by')]
    rows, waiting = [], []
    for line in head.split('\n'):
        note = re.match(r'// @(\w\w):(\w{4}) (.+?)(?:  (?:~([\d,]+)|(!)|.*))?$', line)
        if note:
            waiting.append(note.groups())
            continue
        function = re.match(r'(?:template .*> )?inline bool (\w+)\(Core& m\)', line)
        if function and waiting:
            for bank, address, name, changes, always in waiting:
                bank, address = int(bank, 16), int(address, 16)
                at = 0x41000 + (bank - 0x68) * 0x2000 + (address & 0x1FFF)
                code = disc[at:at + 8] if 0x68 <= bank < (0x74 if name_of_table == 'start_live_table' else 0x73) else seen.get((bank, address))
                if not code:
                    print(f'no code known for {bank:02x}:{address:04x} {name}')
                    continue
                bytes_ = ','.join('0x%02X' % b for b in code)
                more = f', false, {changes}' if changes else ', true' if always else ''
                rows.append(f'    {{"{name}", 0x{bank:02X}, 0x{address:04X}, {{{bytes_}}}, kernel::live<{function[1]}>{more}}},')
            waiting = []
    assert not waiting, waiting
    table = '// table made by tools/make_entries.py\ninline constexpr LiveRoutine ' + name_of_table + '[] = {\n' + '\n'.join(rows) + '\n};\n\n} // namespace ed::links\n'
    open(file, 'w').write(head + table)
    print(file, len(rows), 'entries')


if __name__ == '__main__':
    main()
