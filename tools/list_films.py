"""Prints the scripts of the films (the opening and the scenes told in pictures).

    python tools/list_films.py ed_en_02.iso          every film
    python tools/list_films.py ed_en_02.iso 25       one of them, by program number

A film is a program of its own on the disc. All of them carry the same player,
which src/rules/film.hpp explains. Numbers are hexadecimal in addresses and
decimal elsewhere. Subtitles exist only in the English version.
"""
import sys

PROGRAM, BASE = 0x40000, 0x4000                                        # size on the disc, where it is loaded

# Number / 2: words, bytes of operands. {0} is an operand byte, {w0} a word, {s0}
# a speed in pixels per frame, {a0} an address.
FILM = [
    ('{call}', 5), ('new figure {n3}: loaded at {a0}, palette {2}, pictures {4}, number {half5}, {seen5}, priority {6}, at {w7}, {w9}{still3}', 11),
    ('start task {a1}, priority {0}', 3), ('remove all figures', 0), ('remove figure {0}', 1), ('{0} more times: go to {t1}', 3), ('go to {t0}', 2),
    ('script state {0}', 1), ('wait {0}', 1), ('figure {0} walks {s1}, {s3} for {w5} frames', 7), ('{call}', 2),
    ('animate figure {3}: script {t0}, pictures {2}{off4}', 5), ('{fade0} from step {2}, {3} frames each, after {1}, palettes {p4}', 8),
    ('wait until {a0} is {2}', 3), ('load picture {3}, {4} blocks, remember where in {a0}{part2}', 5), ('forget picture {a0}', 2), ('reserve {2} blocks for {a0}', 3),
    ('load picture {3} where {a0} is{part2}', 5), ('nothing', 2), ('{fade0} to colours {t4}, from step {2}, {3} frames each, after {1}', 6),
    ('background {7} from {a0}: at {2}, {3}, size {4} x {5}, palette {6}', 8), ('colours {0} from palette {1}, from the store', 2),
    ('background at {w0}, {w2}', 4), ('scroll {s0}, {s2} for {w4} frames', 6), ('background {7} from {a0}: at {2}, {3}, size {4} x {5}, palette {6}, from the store', 8),
    ('width {0} tiles', 1), ('height {0} lines', 1), ('{console}', 2), ('figure {0} at {w1}, {w3}', 5), ('{a0} = {2}', 3), ('figure {0} {seen1}', 2),
    ('wait for pictures', 0), ('colours {0} from palette {1}', 2),
]
ANIMATION = [
    ('picture {0}, shifted by {b1}, {b2}{rest3}', 4), ('palette {0}', 1), ('picture {0}{rest1}', 2), ('{times0}go to {t1}', 3), ('wait {0}', 1), ('{seen0}', 1),
    ('shift back', 0), ('shift to {b1}, {b0}', 2), ('go to {t0}', 2), ('shift by {b1}, {b0}{rest2}', 3), ('wait up to {0}', 1), ('shake by {b0}, {b1}', 2),
    ('{seen0}, wait {1}', 2), ('{times0}go to {t1}', 3), ('walk {s0}, {s2} for {w4} frames', 6),
]
FADES = ('colours in steps', 'end at once', 'fade to black', 'fade from black', 'colours in steps, back', 'mix colours', 'fade to white', 'fade from white', 'fade across')
CONSOLE = {0xE081: 'raster effects off', 0xE084: 'interrupts on', 0xE08A: 'background on', 0xE08D: 'background off', 0xE090: 'figures on', 0xE093: 'figures off',
           0xE096: 'screen on', 0xE099: 'screen off'}
VARIABLES = {0xE261: 'fades running', 0xE23A: 'pictures loading', 0x202F: 'picture file', 0x2030: 'background file'}

PIECES = [
    ('show the colours', '20....4c574e'), ('show the colours', '20....4ce24e'), ('show the colours', '20....4cf54e'), ('show the colours', '20....4c014f'),
    ('all white', 'a9ff8d3ce2a9ff8d3de2'), ('stop scrolling', 'a64fa9009d162760'), ('freeze the figures', 'ee6240ee6f4060'), ('figures go on', '9c62409c6f4060'),
    ('mouth {1} may move', 'a9019d....8e....60'), ('mouth {1} stops', '9e....60'), ('voice {0}', '48a9..8525a9..8526a92020c641689df62660'), ('load voice {0} and play it', '0aaadabd....85febd....85fd64fabd'),
    ('load voice {0} and play it', '48da5a200f3b7afa680aaada'), ('two sets of colours in turn: {1} and {2}, {0} frames each', '860084018502a9..8525a9..8526a91420c641a5009df626a5019d1627a5029d3627'),
    ('move mouth: script {0} at {1}, {2}', '850086018402a9..8525a9..8526a91420c641a5000aa8b9'), ('load file {0} from the disc', '20093ba90485ffa9..18652185fa201e3b2c09e060'),
    ('load file from the disc', 'a9..20093ba90485ff'), ('sound {0}', 'da5aa830'), ('copy picture {0} to {1}, {2}', '0a0a8500641198'), ('music driver on', '64f862'), ('music: beat', 'a9014c243b'),
]
LETTERS = str.maketrans({'^': '...', '{': '"', '}': '"'})                 # drawn differently by the game


class Film:
    def __init__(self, image, number):
        self.number, self.offset = number, number * PROGRAM + 0x1000
        self.data = image[self.offset:self.offset + 0x3E000]
        # The start of the script is an operand of the player's first routine.
        at = next(i for i in range(0x100) if self.data[i] == 0xA9 and self.data[i + 2:i + 6] == b'\x8d\x6e\xe6\xa9' and self.data[i + 7:i + 10] == b'\x8d\x6f\xe6')
        self.start = self.data[at + 1] | self.data[at + 6] << 8
        find = lambda code: BASE + self.data.index(bytes.fromhex(code))
        fades, scroll, figure = find('643cbd1628853b20') + 13, find('bd1627c901f0034c'), find('a001b27e857b8901') - 0x100
        moved = fades - 0x4A7A
        self.routines = {
            0x43EF: 'prepare colours', 0x424A: 'picture memory starts at block {0}', 0x47BE + moved: 'clear the graphics chip', 0x4937 + moved: 'clear the background',
            0x495A + moved: 'forget all pictures', 0x4D52 + moved: 'show the colours', 0x4D72 + moved: 'keep the colours shown', 0x4E57 + moved: 'colours changed',
            0x4EE3 + moved: 'normal screen', scroll - 0x18: 'stop scrolling', figure - 0x355: 'figure {2} shows picture {0} of {1}', figure - 0x34C: 'figure {1} palette {0}',
            figure - 0x35B: 'figure {1} visible: {0}', 0x3B18: 'play disc track {3}', 0x3B24: 'play music {1}'}

    def byte(self, at):
        return self.data[at - BASE]

    def word(self, at):
        return self.byte(at) | self.byte(at + 1) << 8

    def piece(self, at):
        """Pieces of code that look the same in every film that has them."""
        for text, pattern in PIECES:
            code = self.data[at - BASE:at - BASE + len(pattern) // 2]
            if len(code) * 2 == len(pattern) and all(pattern[i * 2] == '.' or int(pattern[i * 2:i * 2 + 2], 16) == b for i, b in enumerate(code)):
                return text
        return None

    def words(self, text, arg, start):
        """Fills in the operands."""
        value = lambda i: arg[i] | arg[i + 1] << 8
        signed = lambda v, top: v - 2 * top if v >= top else v
        out, i = '', 0
        while i < len(text):
            if text[i] != '{':
                out += text[i]
                i += 1
                continue
            end = text.index('}', i)
            field, i = text[i + 1:end], end + 1
            kind, n = field.rstrip('0123456789'), field[len(field.rstrip('0123456789')):]
            n = int(n) if n else 0
            if kind == '':
                out += str(arg[n])
            elif kind == 'n':
                out += str(arg[n] & 15)
            elif kind == 'still':
                out += ', moves with the background' if arg[n] & 0xF0 else ''
            elif kind == 'half':
                out += str(arg[n] >> 1)
            elif kind == 'seen':
                out += 'visible' if arg[n] & 1 else 'hidden'
            elif kind == 'off':
                out += '' if arg[n] else ' (off)'
            elif kind == 'b':
                out += str(signed(arg[n], 128))
            elif kind == 'w':
                out += str(signed(value(n), 32768))
            elif kind == 's':
                out += f'{signed(value(n), 32768) / 256:g}'
            elif kind == 't':
                out += f'{value(n):04x}'
            elif kind == 'a':
                out += VARIABLES.get(value(n), f'${value(n):04x}')
            elif kind == 'rest':
                out += '' if arg[n] == 255 else f', wait {arg[n]}'
            elif kind == 'times':
                out += '' if arg[n] == 255 else f'{arg[n]} times: '
            elif kind == 'part':
                out += f', {arg[n]} pieces per frame' if arg[n] else ', at once'
            elif kind == 'fade':
                out += FADES[arg[n] // 2] if arg[n] < 18 else f'fade {arg[n]}'
            elif kind == 'p':
                out += ' '.join(f'{b:02x}' for b in arg[n:n + 4])
            elif kind == 'console':
                out += CONSOLE.get(value(0), f'console routine {value(0):04x}')
            elif kind == 'call':
                known = self.routines.get(value(0)) or self.piece(value(0))
                # Handed over: the third operand in X, the fourth in Y, the fifth in A.
                a, x, y = (arg[4], arg[2], arg[3]) if len(arg) == 5 else (0, 0, 0)
                out += known.format(a, x, y, a + 1) if known else f'call {value(0):04x}' + (f' with {a}, {x}, {y}' if len(arg) == 5 else '')
        return out

    def listing(self, start, table):
        """({place: text}, targets, animations started)."""
        lines, targets, started, todo = {}, set(), [], [start]
        while todo:
            at = todo.pop()
            while at not in lines and BASE <= at < BASE + len(self.data) - 16:
                op = self.byte(at)
                if table is ANIMATION and op >= 0xFE:
                    lines[at] = 'end' if op == 0xFE else 'end, remove the figure'
                    break
                if table is FILM and op == 0xFF:
                    next_one = self.byte(at + 1)
                    lines[at] = 'end, ' + ({0: 'back to the title', 1: 'back to the game'}.get(next_one) or f'go on with program {next_one:02x}')
                    break
                if op & 1 or op // 2 >= len(table):
                    lines[at] = f'(unknown command {op:02x})'
                    break
                text, size = table[op // 2]
                arg = [self.byte(at + 1 + i) for i in range(size)]
                lines[at] = self.words(text, arg, at)
                if table is FILM and op == 0x16:
                    started.append(self.word(at + 1))
                jump = ({0x0A: 1, 0x0C: 0} if table is FILM else {0x06: 1, 0x1A: 1, 0x10: 0}).get(op)
                if jump is not None:
                    to = self.word(at + 1 + jump)
                    targets.add(to)
                    todo.append(to)
                    if jump == 0:
                        break
                at += 1 + size
        return lines, targets, started


class Subtitles:
    """The English version's own small script, which runs beside the film's.

    It counts frames from the moment a disc track starts. Bytes from 0x80 stand
    for pairs of letters.
    """
    PLACE, ADDRESS, LENGTH = 0x2C20D, 0xE800, 0x17F0
    SIZES = {1: 3, 2: 1, 3: 1, 4: 1, 5: 1, 6: 1, 7: 1, 8: 2, 9: 5, 10: 6, 11: 3, 12: 2, 13: 5, 14: 8, 15: 3, 16: 7, 17: 7, 18: 7, 19: 3, 20: 3, 21: 3, 22: 1, 23: 6, 24: 3}

    def __init__(self, film):
        self.data = film.data[self.PLACE:self.PLACE + self.LENGTH]
        # LDA pointer, STA $da, LDA pointer + 1, STA $db
        self.start = None
        for i in range(len(self.data) - 10):
            d = self.data[i:i + 10]
            if d[0] == 0xAD and d[3:6] == b'\x85\xda\xad' and d[8:10] == b'\x85\xdb':
                pointer = d[1] | d[2] << 8
                self.start = self.byte(pointer) | self.byte(pointer + 1) << 8
                break

    def byte(self, at):
        at -= self.ADDRESS
        return self.data[at] if 0 <= at < len(self.data) else 0

    def lines(self):
        """[(track number, frame, text)]; an empty text means that nothing is shown."""
        if self.start is None:
            return []
        out, text, at, track, frame, seen = [], '', self.start, 0, 0, set()
        while at not in seen and self.ADDRESS <= at < self.ADDRESS + self.LENGTH:
            seen.add(at)
            c = self.byte(at)
            word = self.byte(at + 1) | self.byte(at + 2) << 8
            if c >= 0x20:
                text += ''.join(chr(self.byte(self.ADDRESS + (c & 0x7F) * 2 + i)) for i in (0, 1)) if c >= 0x80 else chr(c)
                at += 1
                continue
            if c not in self.SIZES:
                break
            if c == 1:
                frame = word
            elif c in (2, 7):
                text += ' / ' if text and not text.endswith(' / ') else ''
            elif c in (5, 22, 4) and text:
                out.append((track, frame, text.strip(' /').translate(LETTERS)))
                text = ''
            elif c == 6 or c == 3:
                out.append((track, frame, ''))
            elif c == 12:
                track, frame = self.byte(at + 1), 0
            elif c == 19:
                out.append((track, word, ''))
            elif c == 15:
                at = at + word & 0xFFFF
                continue
            at += self.SIZES[c] + (word if c == 13 else 0)
        return out


def films(image):
    for number in range(0x20, min(0x80, len(image) // PROGRAM)):
        at = number * PROGRAM + 0x1000
        if image[at:at + 4] == b'\x64\x2e\xa9\x16':
            yield Film(image, number)


def show(lines, targets):
    for at in sorted(lines):
        print(f'{at:04x}{":" if at in targets else " "} {lines[at]}')


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    image = open(sys.argv[1], 'rb').read()
    wanted = int(sys.argv[2], 16) if len(sys.argv) == 3 else None
    found = [film for film in films(image) if wanted in (None, film.number)]
    if not found:
        raise SystemExit('No such film here.' if wanted is not None else 'This does not look like the data track of Emerald Dragon.')
    for film in found:
        print(f'\n======== film {film.number:02x}')
        lines, targets, started = film.listing(film.start, FILM)
        show(lines, targets)
        for start in sorted(set(started)):
            print(f'\n-- animation {start:04x}')
            show(*film.listing(start, ANIMATION)[:2])
        subtitles = Subtitles(film).lines()
        if subtitles:
            print('\n-- subtitles')
            for track, frame, text in subtitles:
                print(f'track {track}, {frame / 60:6.1f} s  {text or "(off)"}')


if __name__ == '__main__':
    main()
