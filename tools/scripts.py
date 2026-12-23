"""Turns the game's event scripts into something readable."""

# Bytes each command takes, itself included. Anything missing ends the listing.
LENGTH = {
    **{i: 1 for i in (0x00, 0x01, 0x02, 0x07, 0x08, 0x09, 0x0A, 0x0C, 0x0D, 0x11, 0x13, 0x15, 0x16, 0x1A, 0x1B, 0x1C, 0x1D, 0x1F, 0x20,
                       0x21, 0x26, 0x2A, 0x2B, 0x2C, 0x2E, 0x37, 0x38, 0x39, 0x3F, 0x42, 0x46, 0x47, 0x48, 0x49, 0x4B, 0x4E, 0x50, 0x53,
                       0x56, 0x57, 0x58, 0x5A, 0x5C, 0x5D, 0x5E, 0x61, 0x62, 0x63, 0x64, 0x68, 0x69, 0x6A, 0x6C, 0x6D, 0x72, 0x73, 0x74,
                       0x80, 0xB0, 0xB5, 0xB7, 0xB8, 0xB9)},
    **{i: 2 for i in (0x06, 0x10, 0x12, 0x14, 0x17, 0x18, 0x19, 0x1E, 0x24, 0x25, 0x27, 0x28, 0x35, 0x36, 0x3A, 0x45, 0x4F, 0x54, 0x59,
                      0x5F, 0x60, 0x65, 0x66, 0x6B, 0x6E, 0x70, 0x71, 0xA1, 0xB2, 0xB3, 0xB4, 0xA3)},
    **{i: 2 for i in range(0xA4, 0xB0)}, **{i: 2 for i in range(0xD0, 0xE0)},
    **{i: 3 for i in (0x03, 0x0F, 0x22, 0x23, 0x29, 0x2D, 0x30, 0x31, 0x33, 0x34, 0x3B, 0x3C, 0x3D, 0x40, 0x43, 0x44, 0x4A, 0x4C, 0x52,
                      0x67, 0x6F, 0xA2, 0xB1, 0xBA, 0xBB)},
    **{i: 4 for i in (0x0B, 0x32, 0x3E, 0xA0)}, **{i: 5 for i in (0x04, 0x0E, 0x2F, 0x41, 0x4D, 0x55, 0x5B, 0x82)},
    0x05: 6, 0x51: 6, 0x81: 10,
    **{i: 1 for i in range(0xC0, 0xCE)}, 0xCE: 2, 0xCF: 3, **{i: 1 for i in range(0xE0, 0xF2)},
}

# What is known about the commands. {0} is the first operand byte, {w0} a 16-bit one.
COMMANDS = {
    0x0F: 'random_battle(ground {0}, area rank {1})',
    0x02: 'change area', 0x14: 'random({0})', 0x21: 'menu_answer', 0x27: 'number for the message, {0} digits',
    0x29: 'amount = {0} * 10^{1}', 0x4F: 'load program {0}', 0x5F: 'place name for saves {0}', 0x6A: 'new shop list',
    0x6B: 'shop sells item {0:#04x}', 0x6C: 'open shop', 0x03: 'leader_at({0}, {1})', 0x04: 'leader_at({w0}, {w1})',
    0x05: 'leader_on_row({w0}, from {w1}, {4})', 0x51: 'leader_on_column({w0}, from {w1}, {4})',
    0x0E: 'leader_inside({0}, {1}, {2}, {3})', 0x81: 'enemy strength {0}, {1}, {2}, {3}, {4}, {5}, {6}, {7}, {8}',
    0x82: 'enemy rewards {0}, {1}, {2}, {3}',
}
PUSHES = {0x03, 0x04, 0x05, 0x0E, 0x0F, 0x14, 0x21, 0x51}             # these leave a value
NAMES = {0x2099: 'result', 0x263A: 'area', 0x263B: 'room', 0x263C: 'entrance', 0x2068: 'leader_x', 0x206A: 'leader_y'}
OPERATORS = {0xE3: '*', 0xE4: '/', 0xE5: '+', 0xE6: '-', 0xE7: 'and', 0xE8: 'or', 0xE9: '&', 0xEA: '|', 0xEB: '^', 0xEC: '==', 0xED: '!=',
             0xEE: '>=', 0xEF: '>', 0xF0: '<=', 0xF1: '<'}
FLAGS = ('story', 'area_flag', 'room_flag', 'flag_numbered_result')


class Scripts:
    """The event scripts of one area, as text."""
    def __init__(self, module, area_text, variables):
        self.module, self.text, self.variables = module, area_text, variables
        self.base = module.scripts - module.word(10)
        self.starts = module.group_starts(module.scripts)

    def word(self, at):
        return self.module.data[at] | self.module.data[at + 1] << 8

    def tables(self, group):
        """[(table offset, [(script number, offset)])] of one group."""
        start = self.starts[group] if group < len(self.starts) else None
        out, at = [], start
        while start and len(out) < 64:
            table = self.word(at)
            if not 0 < table < 0x6000 or any(table == t for t, _ in out):
                break
            entries, e = [], self.base + table
            while self.module.data[e] and len(entries) < 85:
                entries.append((self.module.data[e], self.word(e + 1)))
                e += 3
            out.append((table, entries))
            at += 2
            if at >= self.base + min(t for t, _ in out):
                break
        return out

    def listing(self, group, start):
        """The lines of one script: [(offset, text)]."""
        lines, todo, done, targets = {}, [start], set(), set()
        while todo:
            pc, stack = todo.pop(), []

            def pop():
                return stack.pop() if stack else '?'

            def say(words):
                lines[here] = words
            here = pc
            while pc not in done and 0 <= pc < 0x8000:
                done.add(pc)
                if not stack:
                    here = pc
                data = self.module.data[self.base + pc:self.base + pc + 10]
                op = data[0]
                size = LENGTH.get(op)
                if not size:
                    say(f'(unknown command {op:02x})')
                    break
                arg = data[1:size]
                after = pc + size
                if op == 0xCE:
                    stack.append(str(arg[0]))
                elif op == 0xCF:
                    stack.append(str(arg[0] | arg[1] << 8))
                elif 0xC0 <= op < 0xCE:
                    stack.append(str(op & 15))
                elif 0xD0 <= op < 0xE0:
                    name = self.variables(arg[0], op & 8)
                    what = op & 7
                    if what == 5:
                        value = pop()
                        stack.append(f'{name} = {value}')
                    else:
                        stack.append((name, f'++{name}', f'{name}++', f'--{name}', f'{name}--', '', '?', '?')[what])
                elif op == 0xE0:
                    value = pop()
                    if value != '?':
                        say(value)
                elif op in (0xE1, 0xE2):
                    stack.append(('not ' if op == 0xE1 else '-') + self.wrap(pop()))
                elif 0xE3 <= op <= 0xF1:
                    b, a = pop(), pop()
                    stack.append(f'{self.wrap(a)} {OPERATORS[op]} {self.wrap(b)}')
                elif 0xA4 <= op <= 0xAF:
                    kind, flag = op >> 2 & 3, FLAGS[op & 3] + ('' if op & 3 == 3 else f'[{arg[0]}]')
                    if kind == 3:
                        stack.append(flag)
                    else:
                        say(('set ' if kind == 1 else 'clear ') + flag)
                elif op in (0xB2, 0xB3, 0xB4):
                    to = pc + (arg[0] ^ 128) - 128
                    targets.add(to)
                    todo.append(to)
                    if op == 0xB2:
                        say(f'go to {to:04x}')
                        break
                    say(f'if {"not " + self.wrap(value) if op == 0xB3 else value}: go to {to:04x}' if (value := pop()) else '')
                elif op == 0xB0:
                    say('end')
                    break
                elif op == 0xB1:
                    say(f'continue at {arg[0] | arg[1] << 8:04x}')
                    break
                elif op == 0xA0:
                    say(f'call {arg[0]:02x} of table {arg[1] | arg[2] << 8:04x}')
                elif op == 0xA2:
                    who = 'whoever the last result names' if arg[1] & 0x80 else f'person {arg[1]}'
                    say(f'call {arg[0]:02x} as {who}')
                elif op in (0xA1, 0xA3):
                    text = self.text.group(group)
                    say(f'{"say" if op == 0xA1 else "prepare"} {arg[0]}: {text[arg[0]] if arg[0] < len(text) else "(missing)"}')
                elif op == 0xB7:
                    say('say the line the last result names')
                elif op == 0xB8:
                    stack.append('result')
                elif op == 0xB9:
                    value = pop()
                    stack.append(f'result = {value}')
                elif op == 0x12:
                    say(f'character {arg[0] & 0x7F} {"leaves" if arg[0] & 0x80 else "joins"} the party')
                elif op in COMMANDS:
                    words = [arg[i] | arg[i + 1] << 8 for i in range(0, len(arg) - 1, 2)] + [0, 0]
                    text = COMMANDS[op].format(*arg, w0=words[0], w1=words[1])
                    if op in PUSHES:
                        stack.append(text)
                    else:
                        say(text)
                else:
                    say(' '.join([f'command {op:02x}'] + [f'{x}' for x in arg]))
                pc = after
        return sorted(lines.items()), targets

    @staticmethod
    def wrap(value):
        return f'({value})' if ' ' in value else value
