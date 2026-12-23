"""Prints every line of text in the game.

    python tools/list_text.py ed_en_02.iso > text.txt

Copy a line to mods/text.txt, add " => " and your own version. Codes such as
<0d> (new line) and <12> (wait for a button) belong to the text: keep them.
"""
import sys
from disc import AreaText, Words, areas


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    image = open(sys.argv[1], 'rb').read()
    words, seen = Words(image), set()
    for module in areas(image):
        area, heading = AreaText(module, words), False
        for number in range(2, len(area.starts)):
            for line in area.group(number):
                if not line or line in seen:
                    continue
                seen.add(line)
                if not heading:
                    print(f'\n# area {module.offset >> 18:02x}, on the disc at {module.offset:#x}')
                    heading = True
                print(line)
    print(f'\n# {len(seen)} different lines')


if __name__ == '__main__':
    main()
