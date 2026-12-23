"""Prints the music and sound effects of the game as readable notes.

    python tools/list_songs.py ed_en_02.iso             one line for every song of every area
    python tools/list_songs.py ed_en_02.iso 16          every song of area 16 in full (hexadecimal, like list_scripts.py)
    python tools/list_songs.py ed_en_02.iso 16 29       only song 29 of it
    python tools/list_songs.py game.ram [SONG]          the songs in a snapshot of the console's memory (2 MB)

Notes are written with their length in ticks: "C# 24". At tempo t there are 96 * t
ticks in a minute. "r" is a rest, "~" after a note ties it to the next one, "O4" is
the octave, "[ ... ]x3" a part played three times, "{mark 1}" a place that is gone
back to. src/rules/music.hpp explains the rest. A drum track's notes are drum sounds,
numbered from 0. The console's own waves and envelopes are "own 5", the game's "5".
"""
import sys
from disc import areas

KEYS = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
WITH_NUMBER = {0xDC: 'volume', 0xDD: 'pan', 0xDE: 'gate', 0xDF: 'volume', 0xE5: 'wave', 0xE6: 'envelope', 0xE7: 'vibrato', 0xE8: 'vibrato-delay',
               0xE9: 'bend-octave', 0xEA: 'bend', 0xEB: 'bend-delay', 0xEC: 'detune', 0xED: 'sweep', 0xEE: 'sweep-time', 0xF2: 'transpose', 0xF3: 'transpose-by',
               0xF4: 'transpose-all', 0xF5: 'volume-slide', 0xF6: 'pan-right-slide', 0xF7: 'pan-left-slide', 0xF8: 'mode', 0xFE: 'fade-out'}
SIGNED = {0xDF, 0xEC, 0xED, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7}
FIRST_FREE = {0xE5: 45, 0xE6: 16}                 # below this they are the console's own


def signed(value):
    return value - 256 if value > 127 else value


class SongSet:
    """`data` is the 16 KB the console sees from address $8000 on, `songs` the address
    of the list of songs. It ends where the first song or one of the `others` begins."""
    def __init__(self, data, songs, others):
        self.data, self.songs = data, songs
        self.count = 0
        first = min([0xC000] + [other for other in others if other > songs])
        while self.songs + self.count * 2 < first and self.fits(self.word(songs + self.count * 2)):
            first = min(first, self.word(songs + self.count * 2))
            self.count += 1

    def fits(self, address):
        return 0x8000 <= address < 0x8000 + len(self.data)

    def byte(self, at):
        return self.data[at - 0x8000] if self.fits(at) else 0xFF

    def word(self, at):
        return self.byte(at) | self.byte(at + 1) << 8

    def tracks(self, number):
        """The channels of a song with the address of each one's notes, and whether it is a sound effect."""
        at = self.word(self.songs + number * 2)
        header = self.byte(at)
        channels = [c for c in range(6) if header >> c & 1]
        return {c: self.word(at + 1 + 2 * i) for i, c in enumerate(channels)}, bool(header & 0x80)

    def read(self, start, effect, base=0):
        """The commands of a track: (address, code, arguments), up to where it ends or goes back.
        Also the places it jumps to, and the parts it calls."""
        out, at, seen, targets, parts, mark = [], start, set(), set(), [], start
        while self.fits(at) and at not in seen and len(out) < 6000:
            seen.add(at)
            code, here = self.byte(at), at
            at += 1
            if code < 0xD0:
                if base:
                    ticks = (code % 16 + 1) * base
                else:
                    ticks, at = self.byte(at) or 256, at + 1
                out.append((here, code, ticks))
            elif code == 0xD0:
                base, at = self.byte(at) & 15, at + 1
                out.append((here, code, None))
            elif code == 0xEF:
                to = self.word(at)
                out.append((here, code, to))
                targets.add(to)
                if to in seen:
                    break
                at = to
            elif code == 0xF0:
                out.append((here, code, self.word(at)))
                parts.append((self.word(at), base))
                at += 2
            elif code in WITH_NUMBER or code == 0xE3 or code == 0xDB and not effect:
                out.append((here, code, self.byte(at)))
                at += 1
            else:
                out.append((here, code, None))
                if code == 0xE2:
                    mark = at
                if code == 0xE1:
                    targets.add(mark)
                    out[-1] = (here, code, mark)
                if code in (0xE1, 0xF1, 0xFF):
                    break
        return out, targets, parts

    def words(self, start, effect, base, marks):
        """The text of one track or part."""
        commands, targets, parts = self.read(start, effect, base)
        words, drums, repeats = [], False, []
        for target in sorted(targets):
            marks.setdefault(target, f'mark {len(marks) + 1}')
        for at, code, value in commands:
            if at in targets:
                words.append('{' + marks[at] + '}')
            if code < 0xD0:
                key = code >> 4
                words.append(f'{"r" if not key else f"drum{key - 1}" if drums else KEYS[(key - 1) % 12]} {value}')
            elif code == 0xD0:
                pass                              # lengths are printed in ticks
            elif code <= 0xD7:
                words.append(f'O{code & 7}')
            elif code in (0xD8, 0xD9):
                words.append('O+' if code == 0xD8 else 'O-')
            elif code == 0xDA:
                words.append('~')
            elif code == 0xDB:
                words.append(f'tempo {value}' if value is not None else 'tempo')
            elif code == 0xE1 or code == 0xEF:
                words.append(f'go to {marks[value]}')
            elif code == 0xE3:
                repeats.append(value or 2)
                words.append('[')
            elif code == 0xE4:
                words.append(f']x{repeats.pop() if repeats else "?"}')
            elif code == 0xF0:
                words.append('play ' + marks.setdefault(value, f'part {len(marks) + 1}'))
            elif code in WITH_NUMBER:
                if code == 0xF8:
                    drums = value & 15 == 1
                if code == 0xDC:
                    value &= 31
                if code in FIRST_FREE:
                    value = f'own {value}' if value < FIRST_FREE[code] else value - FIRST_FREE[code]
                elif code == 0xDD:
                    value = f'{value >> 4}:{value & 15}'
                elif code in SIGNED:
                    value = f'{signed(value):+d}'
                words.append(f'{WITH_NUMBER[code]} {value}')
            elif code in (0xFF, 0xF1):
                words.append('end')
        return words, parts

    def ticks(self, start, effect):
        """How long a track plays until it ends or goes back, and how much of that is repeated."""
        at, base, total, stack, seen = start, 0, 0, [], {}
        mark = start
        for _ in range(200000):
            if not stack:
                seen.setdefault(at, total)
            code = self.byte(at)
            at += 1
            if code < 0xD0:
                if base:
                    total += (code % 16 + 1) * base
                else:
                    total, at = total + (self.byte(at) or 256), at + 1
            elif code == 0xD0:
                base, at = self.byte(at) & 15, at + 1
            elif code == 0xE1 or code == 0xEF:
                to = mark if code == 0xE1 else self.word(at)
                if to in seen:
                    return total, total - seen[to]
                at = to
            elif code == 0xE2:
                mark = at
            elif code == 0xE3:
                stack.append([at + 1, self.byte(at) or 2])
                at += 1
            elif code == 0xE4 and stack:
                stack[-1][1] -= 1
                if stack[-1][1]:
                    at = stack[-1][0]
                else:
                    stack.pop()
            elif code == 0xF0:
                stack.append([at + 2, 0])
                at = self.word(at)
            elif code == 0xF1 and stack:
                at = stack.pop()[0]
            elif code == 0xFF:
                return total, 0
            elif code in WITH_NUMBER or code == 0xDB and not effect:
                at += 1
        return total, 0

    def text(self, number):
        """A song in full. Places have names instead of addresses, so equal songs give equal texts."""
        tracks, effect = self.tracks(number)
        marks, parts, lines = {}, [], []
        for channel, start in tracks.items():
            words, called = self.words(start, effect, 0, marks)
            length, again = self.ticks(start, effect)
            lines += [f'  channel {channel} ({length} ticks' + (f', the last {again} for ever)' if again else ')')] + wrap(words)
            parts += called
        done = set()
        while parts:
            start, base = parts.pop(0)
            if start in done:
                continue
            done.add(start)
            words, called = self.words(start, effect, base, marks)
            lines += [f'  {marks.get(start, "part")}'] + wrap(words)
            parts += called
        return '\n'.join(lines)

    def summary(self, number):
        tracks, effect = self.tracks(number)
        if not tracks:
            return 'empty'
        lengths = [self.ticks(start, effect) for start in tracks.values()]
        longest, again = max(lengths)
        return f'{"effect" if effect else "music "} channels {"".join(map(str, tracks))}, {longest} ticks' + (', repeats' if again else '')


def wrap(words, width=110):
    lines, line = [], '   '
    for word in words:
        if len(line) + len(word) > width:
            lines.append(line)
            line = '   '
        line += ' ' + word + ' '
    return lines + [line]


def from_area(module):
    """Pointer 6 of an area leads to six addresses: songs, envelopes, vibratos, bends, drums, waves."""
    at = module.data[18] * 0x2000
    data = module.data[at:at + 0x4000]
    head = module.word(19) - 0x8000
    lists = [data[head + i] | data[head + i + 1] << 8 for i in range(0, 12, 2)]
    return SongSet(data, lists[0], lists[1:])


def from_snapshot(memory):
    """Where the sound driver was told to look."""
    work = 0xF8 << 13
    banks = memory[work + 0x2EB], memory[work + 0x2EC]
    songs, *others = (memory[work + at] | memory[work + at + 1] << 8 for at in (0x2D0, 0x2D2, 0x2D5, 0x2D7, 0x2D9, 0x2DB))
    if not 0x8000 <= songs < 0xC000:
        raise SystemExit('No songs are loaded in this snapshot.')
    return SongSet(b''.join(memory[b << 13:(b + 1) << 13] for b in banks), songs, others)


def main():
    if len(sys.argv) not in (2, 3, 4):
        raise SystemExit(__doc__)
    image = open(sys.argv[1], 'rb').read()

    def show(songs, only=None):
        for number in range(songs.count) if only is None else [only]:
            print(f'\nsong {number}: {songs.summary(number)}')
            if songs.tracks(number)[0]:
                print(songs.text(number))
    if len(image) == 0x200000:
        return show(from_snapshot(image), int(sys.argv[2]) if len(sys.argv) > 2 else None)
    if len(sys.argv) > 2:
        for module in areas(image):
            if module.offset >> 18 == int(sys.argv[2], 16):
                show(from_area(module), int(sys.argv[3]) if len(sys.argv) > 3 else None)
        return
    known = {}
    for module in areas(image):
        area, songs = f'{module.offset >> 18:02x}', from_area(module)
        print(f'\n======== area {area}, {songs.count} songs')
        for number in range(songs.count):
            text = songs.text(number)
            first = known.setdefault(text, f'song {number} of area {area}')
            mine = first == f'song {number} of area {area}'
            print(f'{number:4} {songs.summary(number)}' + ('' if mine or not text else f', the same as {first}'))
    print(f'\n{len(known) - ("" in known)} different songs and effects')


if __name__ == '__main__':
    main()
