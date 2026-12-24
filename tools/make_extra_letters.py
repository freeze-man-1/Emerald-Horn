"""Makes src/rules/extra_letters.inc: dots for letters that the game's fonts don't have.

    python tools/make_extra_letters.py fonts/MPLUS1p-Medium.ttf > src/rules/extra_letters.inc

Needs Pillow. Letters with accents aren't in it, they are put together from the game's
own letters (src/rules/translation.cpp). Rows count from the top of the capitals, the
ninth stands on the line, two more go below it.
"""
import sys
from PIL import Image, ImageDraw, ImageFont

LATIN = 'ßæœøłđðþıŋħŧÆŒØŁĐÐÞŊĦ¿¡«»„‚•°ºª§€£¥©®™×÷±²³½¼¾№'
MORE = '"#$%&*+=@|~'
GREEK = 'ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩαβγδεζηθικλμνξοπρςστυφχψωάέήίόύώΆΈΉΊΌΎΏϊϋΐΰ'
CYRILLIC = 'АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмнопрстуфхцчшщъыьэюяЁёЂЃЄІЇЈЉЊЋЌЎЏђѓєіїјљњћќўџҐґ'
# Letters that look just like one of the game's own.
SAME = dict(zip('ΑΒΕΖΗΙΚΜΝΟΡΤΥΧοАВЕЅІЈКМНОРСТХаеорсухіјѕ', 'ABEZHIKMNOPTYXoABESIJKMHOPCTXaeopcyxijs'))


def dots(font, letter):
    """Eleven rows of up to eight dots, and how wide it is with the gap after it."""
    scale = 8
    image = Image.new('L', (16 * scale, 16 * scale), 0)
    ImageDraw.Draw(image).text((2 * scale, 11 * scale), letter, 255, font, anchor='ls')
    small = image.resize((16, 16), Image.BOX)
    rows = [[small.getpixel((x, y)) for x in range(16)] for y in range(2, 13)]
    level = 105
    on = [[v >= level for v in row] for row in rows]
    used = [x for x in range(16) if any(row[x] for row in on)]
    if not used:
        return None
    left, right = used[0], min(used[-1], used[0] + 7)
    return [sum(1 << 7 - (x - left) for x in range(left, right + 1) if row[x]) for row in on], right - left + 2


def main():
    font = ImageFont.truetype(sys.argv[1], int(8 * 12.2))
    print('// Made by tools/make_extra_letters.py from M PLUS 1p (SIL Open Font License 1.1).')
    print('// Unicode, one of the game\'s letters that looks the same or 0, width, eleven rows.')
    for letter in dict.fromkeys(LATIN + MORE + GREEK + CYRILLIC):
        same = SAME.get(letter)
        made = ([0] * 11, 0) if same else dots(font, letter)
        if made:
            print('{0x%04X, %s, %d, {%s}},' % (ord(letter), "'%s'" % same if same else 0, made[1], ','.join('0x%02X' % r for r in made[0])))


if __name__ == '__main__':
    main()
