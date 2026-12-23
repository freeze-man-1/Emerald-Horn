"""Puts the names of items, places and people from YOUR disc into the save editor.

    python tools/make_save_editor.py ed_en_02.iso save-editor.html

Without this step the editor works too, but shows numbers. Don't share the result.
"""
import json
import pathlib
import re
import sys
from disc import AreaText, Words, areas
from list_game_data import words

if len(sys.argv) != 3:
    raise SystemExit(__doc__)
image = open(sys.argv[1], 'rb').read()
letters = Words(image)
# Places sit in the same block as the letter groups.
start = letters.base + 0x6BCF - 0x6E74
places = [letters.expand(x) for x in image[start:letters.base].split(b'\0')]
places = places[:next((i for i, x in enumerate(places) if not x or '<' in x), None)]
debug = next(line for group in range(2, 0x20) for line in AreaText(next(areas(image)), letters).group(group) if line.startswith('Who will join'))
people = ['', 'Atrushan'] + [x.strip() for x in re.split('<..>', debug)[1:] if x.strip()]
people = [re.sub(r' \d$', '', x) for x in people] + ['Atrushan'] * 4
template = pathlib.Path(__file__).with_name('save-editor.html').read_text(encoding='utf-8')
names = json.dumps({'items': words(image), 'places': places, 'people': people})
pathlib.Path(sys.argv[2]).write_text(template.replace('/*NAMES*/null/*END*/', names), encoding='utf-8')
print(f'{len(places)} places, {len(people)} people')
