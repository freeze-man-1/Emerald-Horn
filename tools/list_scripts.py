"""Prints the event scripts of the game in a readable form.

    python tools/list_scripts.py ed_en_02.iso             every area (long)
    python tools/list_scripts.py ed_en_02.iso 03          one area

Commands nobody has worked out yet show as "command 3b 39 4".
"""
import sys
from disc import AreaText, Words, areas
from scripts import NAMES, Scripts


def variable_names(image):
    """The engine keeps the addresses of the variables in four tables."""
    # Byte variables 1-3 are area, room and entrance: $263A, $263B, $263C.
    at = image.find(b'\x3a\x3b\x3c')
    while at >= 0:
        low = at - 1
        if image[low + 0x73 + 1:low + 0x73 + 4] == b'\x26\x26\x26':
            break
        at = image.find(b'\x3a\x3b\x3c', at + 1)
    else:
        return lambda number, wide: f'{"word" if wide else "byte"}{number}'

    def name(number, wide):
        first, count = (low + 0xE6, 0x31) if wide else (low, 0x73)
        if number >= count:
            return f'variable{number}'
        address = image[first + number] | image[first + count + number] << 8
        return NAMES.get(address, f'${address:04x}')
    return name


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    image = open(sys.argv[1], 'rb').read()
    words, names = Words(image), variable_names(image)
    wanted = int(sys.argv[2], 16) if len(sys.argv) == 3 else None
    for module in areas(image):
        if wanted not in (None, module.offset >> 18):
            continue
        print(f'\n======== area {module.offset >> 18:02x}')
        scripts = Scripts(module, AreaText(module, words), names)
        for group in range(6, len(scripts.starts)):
            if scripts.starts[group] is None or scripts.starts[group] in scripts.starts[group + 1:]:
                continue
            for number, (table, entries) in enumerate(scripts.tables(group)):
                for script, start in entries:
                    print(f'\n-- group {group:02x}, table {number} at {table:04x}, script {script:02x}')
                    lines, targets = scripts.listing(group, start)
                    for place, text in lines:
                        print(f'{place:04x}{":" if place in targets else " "} {text}')


if __name__ == '__main__':
    main()
