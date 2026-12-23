"""Reads the areas, text and event scripts from the Emerald Dragon data track."""
import re

SECTOR = 2048
WORD_COUNT = 0x80


class Module:
    """One area: a header of 3-byte pointers (bank, address), then its data.

    Pointer 3 leads to the event scripts, pointer 4 to the text.
    """
    def __init__(self, image, offset):
        self.offset = offset
        self.data = image[offset:offset + 0x20000]
        self.scripts = self.pointer(3)
        self.text = self.pointer(4)

    def word(self, at):
        return self.data[at] | self.data[at + 1] << 8

    def pointer(self, number):
        return self.data[number * 3] * 0x2000 + self.word(number * 3 + 1)

    def group_starts(self, table):
        """The table of 16-bit offsets ends where the first group begins."""
        bank = table - self.word(10 if table == self.scripts else 13)
        starts, at, end = [], table, table + 512
        while at < end:
            value = self.word(at)
            starts.append(value + bank if value else None)
            if value:
                end = min(end, max(value + bank, at + 2))
            at += 2
        return starts


def modules(image):
    for offset in range(0, len(image), SECTOR):
        head = image[offset:offset + 15]
        if len(head) == 15 and head[0] == head[3] == head[6] == 0x4C and head[2] >> 5 == 3 == head[5] >> 5:
            m = Module(image, offset)
            if 15 < m.scripts < m.text < 0x18000:
                yield m


def unpack(data, at, strings=None):
    """The text compression: LZSS with a 256-byte window that starts out as zeros.

    Eight flags per byte, highest first. 1 = a plain byte, 0 = copy from the
    window: a position, then a length of 2-17 in the next half byte.
    """
    window, here = bytearray(256), 0xEF
    flags, left, spare = 0, 0, None
    while True:
        if not left:
            flags, left = data[at], 8
            at += 1
        left -= 1
        plain = flags >> left & 1
        source = data[at]
        at += 1
        if plain:
            count = 1
        else:
            if spare is None:
                count, spare = (data[at] >> 4) + 2, data[at] & 15
                at += 1
            else:
                count, spare = spare + 2, None
        for i in range(count):
            byte = source if plain else window[(source + i) & 255]
            window[here] = byte
            here = here + 1 & 255
            yield byte


def strings(data, at, most):
    """Up to `most` zero-terminated strings."""
    out, current = [], bytearray()
    for byte in unpack(data, at):
        if byte:
            current.append(byte)
            if len(current) > 1500:
                return out
            continue
        out.append(bytes(current))
        current = bytearray()
        if len(out) >= most:
            return out


class Words:
    """Codes from 0x80 up stand for common letter groups, possibly nested."""
    def __init__(self, image):
        marker = image.find(b'\0\0ar\0\0on\0\0')
        if marker < 0:
            raise SystemExit('This does not look like the English data track.')
        self.image, self.base = image, marker + 2 - (0x96 - 0x80) * 4

    def expand(self, data, depth=0):
        out = ''
        i = 0
        while i < len(data):
            c = data[i]
            if c >= 0x80 and depth < 6:
                entry = self.base + (c - 0x80) * 4
                out += self.expand(self.image[entry:entry + 4].split(b'\0')[0], depth + 1)
            elif 32 <= c < 127:
                out += chr(c)
            else:
                out += f'<{c:02x}>'
            i += 1
        return out


def prepare(raw, shared):
    """The codes as the text box sees them; the same work as prepare_text in src/rules/text.cpp."""
    out, name_open, quote_open = bytearray(), False, False
    data, i = list(raw) + [0], 0
    colours = {0x16: 2, 0x17: 4, 0x18: 3, 0x19: 5, 0x1A: 1, 0x1B: 7}
    while i < len(data):
        c = data[i]
        i += 1
        if c == 0:
            if name_open:
                out.append(0x0C)
            break
        if c in (0x02, 0x03, 0x10, 0x11, 0x15, 0x1C):
            number = 0
            while 48 <= data[i] <= 57:
                number = number * 10 + data[i] - 48 & 255
                i += 1
            out += bytes((0x13 if c == 0x1C else c, number))
            continue
        if c == 0x1F:
            data[i:i + 1] = shared(data[i])
            continue
        if c == 0x13:
            name_open = True
            out.append(0x12)
            continue
        if c in (0x1D, 0x1E):
            if 48 <= data[i] <= 57:
                out += bytes((c, data[i] - 48))
                i += 1
            else:
                out.append(c - 3)
                continue
        elif c in colours:
            out += bytes((0x15, colours[c]))
        elif c == 0x07:
            out.append(7 if quote_open else 6)
            quote_open = not quote_open
        elif c == 0x0D:
            out.append(0x0C if name_open else 0x0D)
        else:
            out.append(c)
        name_open = False
    return bytes(out)


def areas(image):
    """The areas in use. The disc's second half repeats everything (untranslated in
    the English version), and a few modules hold pictures instead of text."""
    for module in modules(image):
        if module.offset % 0x40000 == 0x1000 and module.offset < 0x1800000 and module.offset != 0x13C1000:
            yield module


class AreaText:
    """Every line of text of one area, by group and number."""
    def __init__(self, module, words):
        self.module, self.words = module, words
        self.starts = module.group_starts(module.text)
        self.lines = {}

    def shared(self, number):
        at = self.starts[1]
        for _ in range(number - 1):
            at = self.module.data.index(b'\0', at) + 1
        return self.module.data[at:self.module.data.index(b'\0', at)]

    def group(self, number):
        """Its lines, ready to print. Several groups may share the same ones."""
        if number in self.lines:
            return self.lines[number]
        start = self.starts[number] if 1 < number < len(self.starts) else None
        out = []
        if start is not None:
            later = [s for s in self.starts if s is not None and s > start]
            end = min(later) if later else start + 0x3000
            for raw in strings_between(self.module.data, start, end):
                line = prepare(raw, self.shared)
                # The last group's length isn't stored: what follows it isn't text.
                if not later and (len(line) > 230 or any(c in raw for c in (4, 5, 6, 8, 9, 11, 12))):
                    break
                out.append(self.words.expand(line))
            while out and not out[-1]:
                out.pop()
        self.lines[number] = out
        return out


def strings_between(data, start, end):
    """The strings whose packed bytes lie between two places."""
    place = [start]

    class Counted:
        def __getitem__(self, at):
            place[0] = at
            return data[at]
    current = bytearray()
    try:
        for byte in unpack(Counted(), start):
            if place[0] >= end or len(current) > 1500:
                return
            if byte:
                current.append(byte)
            else:
                yield bytes(current)
                current = bytearray()
    except (IndexError, ValueError):
        return
