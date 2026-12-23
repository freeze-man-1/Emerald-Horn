"""Lists every item and enemy on YOUR disc, as lines ready for mods/game-data.txt.

    python3 list_game_data.py data/ed_en_02.iso > my-list.txt

The output is the game's own data: keep it to yourself, don't commit it.
"""
import re, sys
from disc import AreaText, Words, areas
from list_scripts import variable_names
from scripts import Scripts

ITEM_COUNT = 101
# Item names sit this far before the text compression dictionary, which has
# four bytes per code from 0x80 up.
NAMES_BEFORE_DICTIONARY = 0x6E74 - 0x65C8


def find_code(iso):
    """The item table's price column is unique on the disc."""
    prices = bytes.fromhex('0064c858dca0584884b80058')
    at = iso.find(prices)
    if at < 0:
        sys.exit('This does not look like the Emerald Dragon data track.')
    return at - 3 * ITEM_COUNT


def words(iso):
    names = iso.find(b'Unk')                       # only used to fail early on a Japanese disc
    marker = iso.find(b'\x00\x00ar\x00\x00on\x00\x00') + 2
    if names < 0 or marker < 2:
        return None
    base = marker - (0x96 - 0x80) * 4

    def expand(data, depth=0):
        out = ''
        for c in data:
            if c >= 0x80 and depth < 6:
                entry = base + (c - 0x80) * 4
                out += expand(iso[entry:entry + 4].replace(b'\0', b''), depth + 1)
            elif 32 <= c < 127:
                out += chr(c)
        return out
    table = base - NAMES_BEFORE_DICTIONARY
    return [expand(x) for x in iso[table:table + 0x900].split(b'\0')[:ITEM_COUNT]]


def signed(value, bits):
    return value - (1 << bits) if value >> (bits - 1) else value


def items(iso):
    base, names = find_code(iso), words(iso)
    column = lambda n, i: iso[base + n * ITEM_COUNT + i]
    kinds = {1: 'weapon', 2: 'armor', 4: 'shield', 8: 'helmet'}
    print('# Items')
    for i in range(1, ITEM_COUNT):
        effect = column(5, i)
        fields = [f'price={column(3, i) | column(4, i) << 8}']
        if effect in (1, 2):
            fields.append(f"{'attack' if effect == 1 else 'defense'}={signed(column(6, i) | column(7, i) << 8, 16)}")
        for n, name in ((8, 'intelligence'), (9, 'agility'), (10, 'action_points')):
            if column(n, i):
                fields.append(f'{name}={signed(column(n, i), 8)}')
        if column(0, i) & 1:
            fields += [f'attack_cost={column(11, i)}', f'range={column(12, i)}']
        note = ' '.join(x for x in (names[i] if names else '', f'({kinds[column(0, i)]})' if column(0, i) in kinds else '') if x)
        print(f'# item 0x{i:02X} {" ".join(fields)}'.ljust(100) + f' # {note}')


def number(code):
    """A constant in the script language: c0-cd are small numbers, ce a byte, cf a word."""
    if code[0] == 0xCF:
        return code[1] | code[2] << 8, 3
    if code[0] == 0xCE:
        return code[1], 2
    return code[0] - 0xC0, 1


def enemy_names(iso):
    """An encounter script picks a line of its area's text as the name, then calls
    the script that sets the enemy's numbers up."""
    words, variables, names = Words(iso), variable_names(iso), {}
    for module in areas(iso):
        text = AreaText(module, words)
        scripts = Scripts(module, text, variables)

        def kind_at(table):
            at = scripts.base + table
            while module.data[at]:
                if module.data[at] == 0x39:
                    for _, line in scripts.listing(0, scripts.word(at + 1))[0]:
                        if line.startswith('$322f = ') and line[8:].isdigit():
                            return int(line[8:])
                at += 3
        for group in range(6, len(scripts.starts)):
            for _, entries in scripts.tables(group):
                for _, start in entries:
                    name = None
                    for _, line in scripts.listing(group, start)[0]:
                        if line.startswith('$348c = ') and line[8:].isdigit():
                            number, lines = int(line[8:]), text.group(group)
                            name = lines[number] if number < len(lines) and '<' not in lines[number] else None
                        elif name and (call := re.match('call 39 of table ([0-9a-f]+)', line)):
                            kind = kind_at(int(call[1], 16))
                            if kind is not None:
                                names.setdefault(kind, {})[name] = 1
                                name = None
    return names


def enemies(iso):
    seen, names = {}, enemy_names(iso)
    for m in re.finditer(rb'\xce(.)\xd5\x05\xe0\x81(.{9})\x82(.{4})\xa0...', iso, re.S):
        code, extra = iso[m.end():m.end() + 24], []
        for ending in (b'\xdd\x28\xe0', b'\xdd\x29\xe0', b'\xd5\x70\xe0'):
            if not 0xC0 <= code[0] <= 0xCF:
                break
            value, size = number(code)
            if code[size:size + 3] != ending:
                break
            extra.append(value); code = code[size + 3:]
        if len(extra) == 3:
            seen.setdefault((m[1][0], m[2], m[3], tuple(extra)), 0)
    print('\n# Enemies. Some appear twice with different numbers: a change applies to both.')
    for (kind, s, actions, (exp, gold, habits)) in sorted(seen):
        print(f'# enemy 0x{kind:02X} hp={s[7] | s[8] << 8} attack={s[3] | s[4] << 8} defense={s[5] | s[6] << 8} intelligence={s[0]} '
              f'agility={s[1]} action_points={s[2]} exp={exp} gold={gold} habits={habits}'.ljust(130) + ' # ' + (', '.join(names.get(kind, ())) or '(name not found)') + '; actions ' + ' '.join(f'{a:02X}' for a in actions))


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    image = open(sys.argv[1], 'rb').read()
    items(image)
    enemies(image)
