# How it works

For everyone who wants to read or change the code. How to play is in the [README](../README.md).

A PC port of *Emerald Dragon* (PC Engine Super CD-ROM2, 1994). The game's own code is
recompiled to native code, and its systems are being rewritten in readable C++ one at a
time. No game data is included: you need your own disc image. A System Card is not needed.

| Folder | What it holds |
|---|---|
| `src/rules/` | Game rules in plain C++, with no console code |
| `src/port/` | Connects those rules to the running game |
| `src/modding/`, `third_party/quickjs/` | Mods in JavaScript, and the engine that runs it |
| `mods/` | Settings players can edit, and four example mods |
| `tests/` | Runs the original code beside the C++ and compares results |
| `docs/` | How the original game works, and [how to make mods](modding.md) |
| `launcher/`, `toolkit/` | Launcher, and our patch to PC Engine Recomp |
| `tools/` | Lists text, scripts, items and enemies from your own disc; disassembler and trace reader |

## Rewritten so far

| System | Status |
|---|---|
| Random numbers, hit check, damage, criticals, HP loss | Matches the original |
| Turn order, rounds, action points | Matches the original |
| Battlefield steps, win and lose check | Matches the original |
| Enemy and party AI, path finding | Matches the original |
| Magic, techniques, battle items, status effects | Matches the original |
| Beams, escaping | Matches the original |
| Experience, levels, rewards, equipment | Matches the original |
| Bags, storage, shops' prices and payments, item use | Matches the original |
| Joining, leaving, rebuilding the party from a save | Matches the original |
| Enemies arriving: number, place, stats | Matches the original |
| Event scripts: the language itself, conditions, variables, flags | Matches the original |
| Text: unpacking, control codes, shared phrases | Matches the original |
| Walking, collisions, followers, random encounters | Matches the original |
| Save file, menu cursor | Matches the original |
| Map: unpacking, story changes to it | Matches the original |
| Slot machine odds | Matches the original |
| Letters, text windows and their frames | Matches the original |
| Script commands: people walking, figures, camera, fades | Matches the original |
| Films: their script language, figures, fades, picture unpacking | Matches the original |
| Music and sound effects | Matches the original driver |
| Core loop: tasks, frame interrupt, sprites, buttons | Matches the original |
| Main menu: equipment, items, status, order, settings | Matches the original |
| The picture of a fight, the player's turn | Matches the original |
| Messages in full, slot machine, shooting gallery | Matches the original |
| Shops, inns, storehouse | Matches the original |
| The picture: background, figures, colours | Drawn by `src/rules/picture.cpp`, the same dot for dot |
| System Card | Not needed: `src/port/system_card.cpp` |

Small routines are run beside the original on 100,000 random cases each
(`tests/verify_battle.cpp`). Whole turns are compared too, with every stat, random roll and
on-screen event in order (`tests/verify_engine.cpp`), and again in live battles. See `docs/progress/index.html` for the full list.

## Widescreen, menu and mods

| Part | Where |
|---|---|
| Wide picture: the original frame in the middle, more of the map and its people at the sides | `src/port/renderer.cpp` |
| The picture's connection to the toolkit, which keeps the screen's clock | `src/port/picture.hpp` |
| Every setting, for the files and for the in-game menu (F1) | `src/port/settings.hpp` |
| Mod folders, own music | `mods/README.txt` |
| Scripts of the game as JavaScript and back, live rules for mods | `docs/modding.md`, `src/modding/`, `src/port/mod_scripts.hpp` |
| Languages anybody can add: reading the files, letters the game hasn't, writing out all texts | `languages/README.txt`, `src/rules/translation.cpp`, `src/port/text_export.hpp` |
| Putting in the English translation's `.xdelta` patch, without any other program | `launcher/patch.hpp`, `tools/apply_patch.cpp` |
| Lists of films and songs | `tools/list_films.py`, `tools/list_songs.py` |

`--port-setting check=1` with a wide view also draws the middle and counts the dots that
differ from the original's frame.

Maps come up while you walk, without a pause (page Game): hold M (or press the left stick) for a
see-through map, or choose a small one in the corner. Closed and opened chests look different and
are counted. N (right stick) opens an atlas of the places you have been to. B (X on a gamepad) puts
a note of your own on the map (`src/rules/map_notes.*`, `src/port/own_notes.hpp`). How a plan is drawn is
in `src/rules/area_atlas.*`, what is read from the game's memory in `src/port/live_map.hpp`.

The maps can name the next goal of the story and draw the way there. The steps of the story are a
short list in `src/rules/next_goal.cpp`; doors, people and names are read from the player's own disc.

The conversation log (L, or Y on a gamepad) keeps what people said. `src/port/talk_log.hpp` listens where a text
begins and only reads the game's memory; what a line is and how the file looks is in
`src/rules/conversation.*`. The file `mods/conversation-log.txt` is made of the game's words: never commit it.

## Building

`scripts/build-windows.sh` builds the public Windows package on Linux, `scripts/build-linux.sh` the Linux one
(an AppImage). They contain no game
code: what has not been rewritten yet runs from the player's own disc. Run
`git config core.hooksPath .githooks` once, and git refuses commits with game data in them.

Pushing a tag such as `v0.46.0` makes GitHub build the package and put it on a release
(`.github/workflows/build.yml`).

[RecompLauncher](https://recomplauncher.com) reads `recomplauncher.json`. It is made from the list of settings
(`tools/make_recomplauncher.cpp`), and the checks on GitHub refuse one that is out of date.
`EmeraldDragon.exe --prepare --game=FILE --patch=FILE` does the setup without a window and prints its progress,
`--play` starts the game at once.

## How a turn runs

`BattleEngine` (`src/rules/engine.hpp`) decides a whole move at once and announces what
happens as cues: a message, a sound, a step, a flash. `TurnPlayer`
(`src/port/turn_player.hpp`) then plays the cues with the game's own drawing and sound
routines. A new front end only has to implement `Stage`.

| File | What it holds |
|---|---|
| `ai.cpp` | Who does what, for enemies and computer-controlled members |
| `actions.cpp` | The 57 actions, attacks, beams and items |
| `paths.cpp` | Path finding |
| `battle.cpp`, `turns.cpp` | Hit and damage formulas, turn order, points |

Summoned and copied creatures get their stats from the disc's event scripts.

## Characters and items

`PartyRules` (`src/rules/party.hpp`) holds levels, equipment, bags, storage and money. The
item, member and level tables aren't in the source code: they are read from the player's
own copy while the game runs (`src/port/party_memory.hpp`).

    EXP to finish level 1 = 20; each later level adds a table value,
    plus 5 x the new level for Tamrin
    both get the full EXP of a battle, unless they fell; nobody else levels up

`tests/verify_party.cpp` compares all of memory after every call. `mods/game-data.txt`
changes single items, enemies and actions; `tools/list_game_data.py` lists them from your
own disc.

## Event scripts and text

Towns, shops, story scenes and enemies are programs in a small language stored on the
disc. `ScriptMachine` (`src/rules/script.hpp`) runs it: a stack machine with calls, jumps,
flags for the story, the area and the room, and about 130 game commands. The commands that
ask or remember something are in `src/rules/`, those that draw, move people or make sound in
`src/port/`. Many small connecting pieces, above all in fights, shops and films, still use the original's code (`docs/battle-map.md`, 18).

    python tools/list_scripts.py ed_en_02.iso 16       # one area, readable
    python tools/list_text.py ed_en_02.iso             # all 3,868 different lines

`src/rules/text.hpp` unpacks a line (LZSS, 256-byte window) and turns its codes into what
the text box draws. `mods/text.txt` replaces lines.

`tests/verify_story.cpp` runs every script command on random states and prepares every
line of all 32 areas with both versions.

The developers left a debug menu in the game (travel, items, walk through walls).
`debug_menu = 1` in `mods/battle-rules.txt` turns it on: hold Run, press Select.

## Walking and random battles

`src/rules/walking.hpp`. Places are tiles of 8 x 8 pixels.

- `StepFinder` decides where a step leads. It slips around corners, slides along walls and
  tells people who are in the way.
- Everybody in line walks to one of the leader's last 16 places, at up to twice the speed
  when more than two tiles behind.
- Random battles: a counter goes up on every dangerous step. The battle starts when it
  passes `least + random(0..more)`, rolled again each step.

| Ground | least | more |
|---|---|---|
| 0 | 128 | 127 |
| 1 | 128 | 63 |
| 2 | 64 | 127 |
| 3 | 64 | 63 |

  None start when the leader's level / 4 is at least 7 above the area's rank.

`tests/verify_walking.cpp` builds random maps and crowds and compares all of memory.
Scrolling is in `src/port/`, with the drawing of the map's edges.

## The save file

`src/rules/save_file.hpp`. A save is 274 bytes: every value takes only as many bits as it
needs, highest bit first, with a checksum of the bits at the end (shift left, exclusive or
with `$A1` when a bit falls out). Only Atrushan's and Tamrin's stats are saved. Everyone
else is rebuilt from their record, equipment and boosts.

| Part | Bits |
|---|---|
| Marching order, one number from 0 to 119 | 7 |
| Party, battle formation, HP, the two heroes' stats and EXP | the high bits first, the low ones later |
| Flags for the story, the area and the room | 768 |
| Bags, storage | 320, 512 |
| Gold, equipment, place, minutes played | 24, 160, 49, 16 |

`tools/save-editor.html` edits saves in a browser, without sending them anywhere.
`tools/make_save_editor.py` adds the names from your own disc.
`tests/save-editor.test.js` checks it against saves packed by the original code.

The menus themselves are in `src/port/menu_routines.hpp`, built from the pieces in
`src/port/menu_screen.hpp`. Shops, inns and the storehouse are in
`src/port/shop_routines.hpp`; what is said there is in the game's scripts. The save list is in
`src/port/save_list.hpp`, the console's backup memory in `src/rules/backup_memory.hpp`. How a fight begins and ends is in
`src/port/fight_flow.hpp`, how one area follows another in `src/port/area_loading.hpp`, and the internal resolution with
its pixel styles in `src/rules/pixel_styles.cpp` (the styles) and `src/port/fine_picture.cpp` (the layers).

## Mistakes in the original

Kept by default, because they are part of how the game plays:

- The party's confusion spell works when its magic check fails, and the reverse. (`fix_confuse_spell`)
- The piercing arrow never widens as meant, and flies backwards when fired from the top
  row. (`fix_bow_beam`)
- After item 63 saves someone, the next spell that turn can't miss and costs nothing.
- With all 64 storage places full, storing someone's things wipes out the cheapest item
  for every empty equipment slot they have.
- Badly hurt casters mean to flee but usually just lose a point.
- On arriving somewhere the party is meant to stand behind the leader. That only works
  facing right, because a table has four ways where the game counts eight.
- Some event scripts ask for encounter ground 5, but only 0 to 3 exist, so they get 1.

One is not kept: an enemy that copies itself half outside the field can freeze the
original. Here it passes instead. In that situation other moves can differ slightly too.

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
and logs any difference. The tests need a private memory snapshot.

## License

The code of this project is under the [MIT license](../LICENSE). It covers our own code only: the game
and its translation belong to their owners, and nothing of them is in here. What others made is
listed in [licenses](../licenses/README.txt).
