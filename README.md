<p align="center"><img src="docs/images/icon.png" width="160" alt=""></p>
<h1 align="center">Emerald Horn</h1>
<p align="center">A PC port of <em>Emerald Dragon</em> (PC Engine Super CD-ROM², 1994), rewritten in readable C++.</p>
<p align="center"><a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a></p>

The original game, with its own rules, on your PC. Everything added is an option, and the menu
shows what the original value is. **No part of the game is in here: you need your own disc.**

<!-- Screenshots go here. -->

## How to play

You need Windows or Linux (64 bit), about 1 GB of free space, and two files:

1. **Your own disc image of Emerald Dragon (Japan) (Rev 1)**: one large `.bin`, or the `.cue` with a
   `.bin` for each track beside it.
2. **The free English translation**, version 1.0 by Stargood Translations. Download it from
   [stargood.org](https://stargood.org/trans/emdr.php) and extract the zip. The right file is
   `Emerald Dragon EN [v1.0-iso-rev1].xdelta` in the folder `auto_patch`.

Then:

1. Get the download from [Releases](../../releases/latest).
   - **Windows:** extract the zip to a folder you can write to and start `EmeraldDragon.exe`.
   - **Linux:** put the `.AppImage` in a folder of its own, make it executable and start it. It makes a folder
     `EmeraldHorn` beside itself for your saves and mods.
2. Choose the two files.
3. Press **Set up the game**, then **Play**.

Windows may warn about an unknown app, because the program isn't signed. You don't need a System Card
or any other program. English and Japanese can both be chosen.

| | Keyboard | Gamepad |
|---|---|---|
| Move | Arrows | D-pad |
| Talk, confirm (hold: run) | Z | A |
| Menu, cancel | X | B |
| Settings | F1 | Back + Start |
| Map (hold), atlas | M, N | Left stick, right stick |
| Quick save, quick load | F5, F9 | Back + RB, Back + LB |
| Fast-forward, rewind (hold) | Tab, Backspace | Back + RT, Back + LT |

All of them can be changed. The rest is in the `README.txt` of the download.

## What it adds

- **Picture:** widescreen up to 32:9, two to four times finer dots in five styles, smooth letters, smooth motion
  on fast screens, and shaders from sharp to CRT. Colour-blind help and less flashing.
- **Maps:** see-through while you walk or small in a corner, with chests, your own notes, the next goal
  and the way there. An atlas of the places you know.
- **Battles:** enemy HP, faster battles, orders for every ally (or only some), difficulty to your taste.
- **Dragon attacks** in battle, as in the SNES version.
- **Less waiting:** always run, faster loading, instant text, fewer random battles.
- **Help:** shops that compare equipment, explanations of items and magic, a field guide, a conversation log,
  the story so far.
- **Saves:** quick saves, rewind, and going on where you quit.
- **More:** mouse control, a jukebox, the films to watch again, a randomizer.
- **Mods:** other numbers, texts, colours, music and languages, and [scripts in JavaScript](docs/modding.md).

A few are on at first, such as the map, rewind and the mouse. **Set everything to original** turns all of them off.

## Questions

**Where are my saves?** In the folder `data`, or `recompdata` with RecompLauncher. To update, keep that folder
and your own files in `mods` (listed in `README.txt`).

**Does it run on Linux or the Steam Deck?** Yes, there is a Linux version for PCs from 2022 on
(glibc 2.35). The Steam Deck isn't tested yet.

**Something is wrong?** Open an [issue](../../issues) and say where you were and what you did. A screenshot (F12)
helps. Please don't attach the game itself: no disc image, no quick saves.

## For developers

[How it works](docs/how-it-works.md) explains the code, the game's rules, and how to build.
`scripts/build-windows.sh` and `scripts/build-linux.sh` make the two versions, both on Linux.

## Thanks and license

Thanks to Stargood Translations for the English text, and to the authors of
[PC Engine Recomp](https://github.com/rages4calm/pcenginerecomp), on which this is built.

Our own code is under the [MIT license](LICENSE). The game and its translation belong to their owners, and nothing of
them is in here. This is a fan project, not connected with them. What others made is listed in
[licenses](licenses/README.txt).
