MODS
A mod is a folder in here with any of these files in it:
  battle-rules.txt   settings (only the lines you want to change)
  game-data.txt      items, enemies and battle actions
  text.txt           what people say, and names
  colours.txt        more choices for "Colours" in the menu; mods/colours.txt
                     explains the lines
  scripts/*.js       new and changed scripts of the game, and live rules, in
                     JavaScript: MODDING.md in here (docs/modding.md in the
                     source), and the folder "example-javascript"
  mod.json           its name, author, version and description for the menu
  music/03.wav       plays instead of music track 3 (WAV, 44100 Hz, 16 bit).
                     Tracks are 3 to 31. A longer song stops where the
                     original starts over, a shorter one repeats.
Switch it on in the in-game menu (F1), or make a file called enabled.txt in
here with the folder's name in it, one per line. Scripts count at once, the
other files from the next time the game starts. When two mods change
the same thing, the later one in enabled.txt wins. The files directly in mods/
are read first, and what you choose in the menu (menu-choices.txt) wins over all.

F1 > Mods > "Write out the game's scripts" makes the folder "game-scripts" in here
from your own disc: every script of the game as JavaScript, to read and to copy
from. It is never loaded. Keep it for yourself, it is the game's story.
