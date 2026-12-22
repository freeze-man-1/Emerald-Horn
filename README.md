# Emerald Dragon PC port

A PC port of *Emerald Dragon* (PC Engine Super CD-ROM2, 1994). The game's own code is
recompiled to native code, and its systems are being rewritten in readable C++ one at a
time. No game data is included: you need your own disc image and System Card.

| Folder | What it holds |
|---|---|
| `src/rules/` | Game rules in plain C++, with no console code |
| `src/port/` | Connects those rules to the running game |
| `mods/` | Settings players can edit |
| `tests/` | Runs the original code beside the C++ and compares results |
| `docs/` | How the original game works |
| `launcher/`, `toolkit/` | Launcher, and our patch to PC Engine Recomp |
| `tools/` | Disassembler and trace reader |

## Rewritten so far

| System | Status |
|---|---|
| Random numbers, hit check, damage, criticals, HP loss | Matches the original |
| Turn order, rounds, action points | Matches the original |
| Battlefield steps, win and lose check | Matches the original |

Each routine is run beside the original on 100,000 random cases (`tests/verify_battle.cpp`)
and compared again in live battles. See `docs/progress/index.html` for the full list.

## Physical damage

    damage   = attack * attack / defense          (65535 at most)
    damage  += damage * random(0..127) / 256      (if 10 or less: + damage/2 + 1)
    critical = charge >= 50 and random(0..255) < charge - 50
               x4 for the party, x1.5 for enemies; charge drops by 100
               otherwise charge grows by random(0..7)
    hits when random(0..199) < 160 + attacker agility - target agility

## Turn order

    initiative = agility + agility * 25 / 256 + 1        (255 at most, no randomness)

The next party member in marching order acts, unless an enemy's initiative is strictly
higher. Points left over at the end of a turn are lost. Trying an action you cannot
afford also loses whatever points were left.

## Verifying

`--battle-rules original | native | verify`. `verify` runs both versions in the live game
and logs any difference. `tests/verify_battle.cpp` needs a private memory snapshot.
