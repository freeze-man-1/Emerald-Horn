"""Makes src/rules/accents.inc: which letter and which mark an accented letter is made of.

    python tools/make_accents.py > src/rules/accents.inc
"""
import unicodedata

MARKS = {0x300: 'grave', 0x301: 'acute', 0x302: 'circumflex', 0x303: 'tilde', 0x304: 'macron', 0x306: 'breve', 0x307: 'dot', 0x308: 'two_dots', 0x309: 'hook', 0x30A: 'ring',
         0x30B: 'double_acute', 0x30C: 'caron', 0x323: 'dot_below', 0x326: 'comma_below', 0x327: 'cedilla', 0x328: 'ogonek'}
print("// Made by tools/make_accents.py from Unicode's own tables.")
for code in list(range(0xC0, 0x250)) + list(range(0x1E00, 0x1F00)):
    parts = unicodedata.normalize('NFD', chr(code))
    if len(parts) == 2 and parts[0].isascii() and ord(parts[1]) in MARKS:
        mark = MARKS[ord(parts[1])]
        if chr(code) in 'ģķļņŗĢĶĻŅŖ':
            mark = 'comma_below'
        if chr(code) in 'ďťľĽ':
            mark = 'beside'
        print("{0x%04X, '%s', Mark::%s}," % (code, parts[0], mark))
