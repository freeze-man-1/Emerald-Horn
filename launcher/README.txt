EMERALD DRAGON - PC PORT (static recompilation, build 46: a Linux version (AppImage), RecompLauncher support, .cue with several .bin files, a link to the translation, new icon; build 45: on after the ending; Teleposta in C++; dragon attacks as on the SNES; Manual or Auto for each character; no more slowdown with the live map and the goal's trail, full rooms, very long texts, a second beam and mods' rarer commands no longer run original code, mods can talk without an open window; since 39: one bag for everybody with counted items, mods in JavaScript)

SETUP (once)
1. Extract this whole folder somewhere you can write to, e.g. C:\Games.
   Setup needs about 1 GB free.
2. Run EmeraldDragon.exe, choose your Emerald Dragon (Japan)(Rev 1).bin (the whole
   file, not the halves; you can also drop it on the window) and press Set up
   the game.
Windows may warn about an unknown app, because the program is not signed.
Updating from an older build: copy your data folder over, and from the mods folder
your own files, as far as you have them: menu-choices.txt, field-guide.txt,
map-atlas.txt, map-notes.txt, song-names.txt, songs-heard.txt, films-seen.txt,
conversation-log.txt and the folder film-pictures.

ORIGINAL CODE
  Nearly the whole game is C++ now, with a few rare places left. F1 > Extras > Original code:
    Report  (as delivered) shows "Original code at ..." for three seconds now and
            then, and lists every place once in data\original-code.txt. The game
            goes on as always. That file is what helps to finish the port. Each build
            starts a new part in it, under its own name.
    Stop    the game ends at the first such place, as if that code were gone.
            Choose it in F1 after loading a save; the opening film ends it at once.
    Allow   says nothing.
  A note is no fault of the game.

SYSTEM CARD
  Not needed any more. Without one, a few instruments of the sound chip are
  this port's own and sound slightly different. To use yours, copy it (Super
  System Card 3.0 USA, or Super CD 3.1) into this folder before setup.
  With yours in place, the launcher lets you choose: Yours or Built in.
  Quick saves only load with the same choice. In-game saves always do.

CONTROLS
  Arrows  move            Z  button I  (talk, confirm)
  Enter   Run             X  button II (menu, cancel)
  Shift   Select          Hold Z while walking to run
  Gamepads work too: A = I, B = II, Start = Run, Back = Select.
  New game: in the launcher, below Play. Your saves stay until you save over one.
  (In the original: hold X while the game starts, for a list of saves with New game.)
  After the ending the original stays on its last picture for good. F1 > Extras >
  Game > After the ending: New game or load - button I, or a minute's wait, then
  leads to that list.
  If the D-pad walks the wrong way: Controls page, Gamepad, Up, Right, Down
  and Left; press the direction you want for each.

  M (hold) map while walking          N    atlas of the places you know
  B        put a note on the map where you stand
  L        what people said lately (conversation log)
  F5 / F9  quick save / quick load     Tab  fast-forward (hold)
  Backspace  go back in time (hold)
  F12      screenshot                  F8   mark a problem
  F1       settings
  F11      fullscreen (Enter to keep)  Space pause     Esc  quit
  Gamepad: hold Back, then RB save, LB load, RT fast-forward, LT go back,
           Y screenshot, X mark. X alone puts a note on the map,
           Y alone opens the conversation log.
  Page Controls puts saving, loading, fast-forward, going back, screenshots and the
  maps on any key or gamepad button you like, LT and RT too. The combinations with
  Back keep working. A button that the game itself uses has to be freed first.

  Mouse (F1 > Mouse switches it off):
  Hold the left button to walk towards the pointer. Click somebody or something
  right beside you to talk or open it, and click to go on in a conversation.
  In menus and shops point at a line and click. Right click is button II, for
  the menu and to go back. The wheel moves through lists.
  In battle hold on a square to walk there, and click an enemy: once you stand
  beside them, each click is one attack.

LAUNCHER
  EmeraldDragon.exe opens a window in the style of the game's own menu, with your
  newest save at the left. Play starts the game. Every setting can be changed
  there, the keys too, and mods switched on. Arrows, Enter, Q and E for the pages,
  Esc; or the mouse; or a gamepad (LB and RB for the pages, Start plays).
  Skip this window starts the game at once from then on. To see the launcher
  again hold Shift while it starts, or use Back to the launcher in the game (F1).

IN-GAME MENU (F1)
  The same pages while you play: Play (quick saves, party, field guide,
  statistics, jukebox, language, back to the launcher), Picture, Sound, Controls,
  Game, Battle, Extras (randomizer, mistakes of the original) and Mods. Mods and
  some others say "next start". Gamepad: Back + Start.
  A small golden gem at the right of a line says that this is how the original
  game is. Below the list you read what the original has. On a bar, the golden
  tick is the original's place. Lines without either belong to something that
  only this port has. Not everything starts as in the original: smooth edges,
  rewind, the mouse, skipping spoken lines, the map, the next goal and the
  comparison in shops are switched on. "Set everything to original" (page Play,
  here and in the launcher) turns all of that back, after asking.
  "Recommended extras" (next to it) is the other way round: after showing a list it
  turns on smooth letters, finer dots, smooth motion, running, faster loading,
  explanations, the full comparison in shops, both maps and the next goal. It
  leaves the difficulty, the shader and widescreen as you have them.
  U (gamepad: X / Square) takes back your last change, press it again for the one
  before, on every page here and in the launcher. "Undo the last change" on page
  Play does the same. It remembers until you close the game.
  Before and after: while you change the look on page Picture (shader, internal
  resolution, pixel style, letters, colours ...) the menu shrinks to a strip. At
  the left is the game as it was when you opened that page, at the right as it is
  now. Q and E (LB and RB), or a click on a side, show one of them alone; Esc
  leads back to the list. "Before and after" (page Picture) switches it off.
  Your choices are kept in mods\menu-choices.txt. Delete it to forget them.
  Wait for the screen (on) keeps pictures from being torn in two. Pause in the
  background (page Game, on): with another window in use the game waits in silence.
  On Linux with Wine the port asks the desktop, a minute at a time, not to go dark.
  Smooth motion is for screens faster than 60 Hz. While you walk about, pictures
  between two steps are shown. Battles, menus and films stay as they were, and
  the picture comes about 1/60 second later. On a 60 Hz screen it does nothing.
  Letters: Smooth outlines draws the game's text as outlines that stay sharp at
  any window size, in English and Japanese. Original keeps the game's dots.
  Widescreen goes up to 32:9. Battles, menus and films keep their own width.
  Shader has old screens to choose from: fine lines, an old television with a
  bent screen, a handheld, an arcade screen, soft, and more. Shader strength
  makes the lines and grids weaker or stronger. They need a graphics card that
  can do it; otherwise the plain picture is shown. Three are the most careful:
    CRT, glowing        a flat tube with stripes in three colours, lines that get
                        wider where it is bright, and a glow (in the style of
                        CRT-Royale)
    CRT, curved glass   bent, with round corners and a slot mask (in the style of
                        CRT-Geom)
    LCD, coloured cells every dot is a red, a green and a blue cell with a dark
                        gap around it, as on a handheld (in the style of LCD-Grid)
  The CRTs are nearly as bright as the plain picture. All three look best full
  screen, from about 1080 lines on; at 4K their stripes get wider by themselves.
  Internal resolution (2x to 4x) draws the ground and every figure in more dots.
  Pixel style says how: Sharp squares (exactly the original's dots), Clean lines
  (finer steps, no new colours), Smooth edges (slanted lines), Rounded (corners
  and dots become round too), Painted (dot patterns become mixed colours, with
  soft shades), Long slopes (as Smooth edges, but lines that climb one dot in
  many become straight as well, which shows most in films and portraits; in the
  style of ScaleFX and xBRZ). Original is the original look. Windows of 960 x 720 and more
  show the difference best.
  Show enemy HP puts a bar, the number, or both under every enemy.
  Battle speed (2x to 4x) speeds up everyone's moves. The music, your own
  turn and the text stay as they are.
  Move your allies yourself: everyone in the party waits for you, with the
  same menu, magic included. Each one can be set to Manual (waits for you) or
  Auto (decides alone), Atrushan too: "Party", then "Control" in the game's
  menu, or "Control" on the menu in battle. A small word on everybody's panel
  shows which it is. With everybody on Auto, hold the menu button in battle.
  Select lets an ally decide just this turn.
  Dragon attacks (off in the original, which has none): as in the SNES game,
  Atrushan can turn into a dragon in battle, with the keepsakes the dragons
  give him in the story. "Dragon" on his menu lists the ones you own. He needs
  90% of his HP, it costs half of it or more, and works once in a battle.
  Every enemy gets a blow, then the dragon's own attack. The Black Dragon's
  is our own idea: it swallows every enemy that isn't a boss.
  "All, to try them" lists them without owning them.
  Allies get stronger too (under Rewards): in the original only Atrushan and
  Tamrin gain levels. With this on, the others keep growing once Atrushan has
  passed them.
  Controls (at the end of the menu): choose a button, press its new key.
  Colours: warm, cool, vivid, soft, or your own (mods\colours.txt).
  Colour-blind help shifts colours that are hard to tell apart: red-weak,
  green-weak or blue-weak.
  Less flashing makes full-screen flashes much fainter. It does not catch
  every effect and is no promise that the game is safe for people with
  photosensitive epilepsy. Pictures that appear at once fade in instead.
  Show play time puts the game's own clock in a corner.
  The story so far (page Play) tells what has happened in your game until now,
  chapter by chapter, with where you are, who is with you and the next goal, if
  you have help with that switched on. It never tells what is still to come.
  After a day without playing, the latest of it also shows up by itself when you
  load a save; any button closes it. Under Game you can have that every time,
  never, or no story at all. Our own words, in English: a language file or
  mods\text.txt can change them.
  Statistics counts time, battles, enemies, steps, money and saves. They are
  kept in data\play-stats.txt; delete it to start again.
  Jukebox plays the music on the disc and the sounds of the place you are in.
  Enter plays a song, Enter again pauses it. "After a song" can stop, go on to
  the next, repeat one or all, or shuffle (each song once before any comes
  again). Right on a song marks it as a favourite, Left takes the mark away, and
  F2 gives it a name of your own. The names are in mods\song-names.txt. The list
  also says where you have heard a song. "Play while walking" keeps the jukebox
  on outside the menu; battles and films keep their own music.
  Only music comes up by itself. The sound of the films, with voices, has a section
  of its own at the end of the list, to be chosen one by one. (It may tell what is
  still to come.)
  Otherwise your game waits and its music goes on afterwards.
  Film theater shows the films of the story again, with voices, music and
  subtitles: those you have seen, with a small picture; the others only say "Not
  seen yet". It also knows from your save which ones were before now. Enter
  plays one, Run skips it, X (B on a gamepad) or Esc leads back, F1 pauses it.
  "Play all" shows them one after the other. Your game waits meanwhile and goes
  on exactly where it was. The list is in mods\films-seen.txt, the pictures are
  in mods\film-pictures; both can be deleted.
  Field guide has a map of the place you are in, with you, the ways out and the
  chests, and a list of the enemies you have met. Arrows move the map, Enter
  shows it closer. It shows what you have seen; "Maps show" (page Game) can
  switch that to everything. Its notes are in mods\field-guide.txt.
  Enter on an enemy tells where you met them and how often; Enter on a place
  opens its map, and the atlas says who was met there. Places are noted from this
  build on; for enemies you met before, it says that the place isn't known yet.
  Maps (page Game) come up while you walk, without a pause:
    See-through, hold  as delivered. Hold M, or press the left stick in and keep
                       it there: the whole place is drawn over the picture.
    In the corner      a small map that goes with you. M makes it large.
    Both, or Off       Off is the original game.
    A golden chest is closed, a grey one with an open lid is opened. Green
    doors are ways out. N, or the right stick pressed in, opens the atlas with
    every place you have been to since this build, its parts and its chests.
    Maps show what you have seen; "Maps show: Everything" shows all. "Chests on
    the map" can show all chests or none.
    Next goal, on all three maps (F1 > Game > Maps):
      Name of the place    as delivered.
      Name and the way     dots lead to the right door or person, a star marks it.
      The game's own hint  what your party says about it when you press Start.
      Off
    It follows the main story, not the side stories.
    The maps are kept in mods\map-atlas.txt. The game's own map is unchanged.
    Your own notes: B (X on a gamepad) while you walk opens a note for the spot
    you stand on; press it again to keep it. Choose a sign and ready-made words,
    or write your own with the keyboard. In the atlas B brings up a pointer: move
    it with the arrows, the left stick or the mouse, and Enter puts a note there or
    changes the one that is there. E (RB) lists the notes of all places and leads
    to them. F1 > Game > Maps can keep them off the maps you see while walking.
    They are in mods\map-notes.txt, a line for each, to read or change in any
    editor. Lines the game doesn't understand are left alone.
  Conversation log (L, or Y on a gamepad, also in the middle of a talk, or F1 > Play):
  what people said lately, with their names, what you answered, the subtitles of
  films, and where it was. Good for a line that you skipped or that was gone too
  soon. The game waits meanwhile. Arrows, D-pad or wheel go line by line, Left and
  Right a page; Enter goes to the newest. It only listens: nothing in the game
  changes. After loading a save there is a line that says so; going back in time
  (Backspace) takes out what hasn't been said then. The Japanese version has no
  subtitles, so its films are not in it. The last 500 lines are in
  mods\conversation-log.txt. They are the game's own words, so please don't pass that
  file on. Page Game switches the log off.
  Widescreen shows more of the map to the left and right while walking about.
  Battles, menus and cutscenes keep the original picture. "Light up the
  sides" fills the black borders there with a soft glow.
  Explain items and magic: a line below the item lists says what a thing does,
  and the Status page lists a member's spells with their cost.
  Party (near the end of the menu): choose who walks in places 3 to 5, from
  those you have met or from everybody in the game. What the one who leaves
  carries goes to your other bags or the storehouse. If the story brings
  somebody and there is no place, a guest leaves. Some scenes expect their own
  people and may look odd, so keep an older save.
  Randomizer: choose a seed, best before a new game. Chests and gifts hold other
  things of about the same worth, shops sell other goods, and enemies are up to
  a third stronger or weaker. Things the story needs never change. The same
  seed always makes the same game; any number up to 999999999 can be set with
  random_seed in mods\battle-rules.txt.
  Shops and equipment (page Game, on): over the goods you see what a thing does,
  how many you have, and for everybody in the party what they wear now and how
  each number would change. The Equip menu shows the same for one member. Small
  is an older, shorter form for shops only; Original switches it off.
  Under Game, all off at first:
  Instant text: a page of words appears at once and waits for the button.
  Lines with a voice keep their pace.
  Skip voiced lines (on): button I ends a spoken line and goes to the next one.
  Without a press every line plays to its end, as in the original.
  Always run: you run without holding the button. Holding it walks.

LANGUAGE
  English, Japanese, or any language somebody has added: in the launcher under
  Play > Language, or in the game with F1 > Language... Added languages change at
  once, from the next text on. To or from Japanese the game starts again, so save in
  the game first. In-game saves work in all of them. Quick saves made in Japanese
  only load in Japanese.
  A language is one file (.po) in the folder languages: put it there, that's all.
  To make one, choose "Write out all texts" on the launcher's page Play. It writes
  every text of the game from your own disc into one file: conversations, names,
  menus, battles, films and this port's own menus. languages\README.txt says how to
  go on. Accents, Greek and Cyrillic work; Chinese, Korean and right-to-left don't yet.
  Installed before build 19? For Japanese, copy the disc image (.bin) into this folder
  again and start once. It isn't needed after that.
  In Japanese a few extras are missing: Compare in shops, changed texts from
  mods\text.txt, and hurrying fights along with button I.

SAVES
  In-game saves (Menu > System > Save) are in data\save.bram, written about a
  second after the game saves. The previous version is data\save.bram.bak.
  Hold X (button II) while the game starts to choose which save to load.
  save-editor.html changes gold, stats, items and more. Open it in your
  browser, choose data\save.bram, and put the new file in its place. Close
  the game first and keep a copy.
  Quick saves (F5, F9) keep the exact moment. There are twelve places for
  them: F1 > Save slots shows each with a picture, saves, loads, and chooses
  the one that F5 and F9 use.
  Hold Backspace to go back up to about 25 seconds, and let go where you want
  to play on. In a battle it goes back from move to move. F1 can switch it off.
  "Resume where you quit" (F1) starts the game at the moment you closed it.
  None of these changes your in-game saves.
  Quick saves only load in the exact build that made them. Use in-game saves
  for anything you want to keep across updates.

HELPING THE RECOMPILATION
  Scenes not reached yet still play, through the built-in interpreter. Each
  session writes those pieces of code to playlogs\play-NNNN.jsonl. Send those
  files back and they become native code in the next build. The logs contain
  game code, so do not post them publicly.

MODDING
  Whole battles now run on rewritten C++ rules: attacks, magic, items, enemy
  and party behaviour. Edit mods\battle-rules.txt to change damage, magic,
  hit chance, action points, turn order, escaping, EXP, gold, enemy strength,
  walking speed, sorted bags or how often random battles happen, then restart.
  It can also fix two mistakes in the original game.
  To change single items, enemies or spells, edit mods\game-data.txt.
  mods\game-data-list.txt shows every item and enemy with its number.
  To change what people say, or the name of an enemy, put a line in
  mods\text.txt. mods\all-text.txt has every line of the game to copy from.
  The values it ships with are the original game's. To use the game's own code
  instead, set --battle-rules original in options.txt.

  Three ready-made mods are in the mods folder: easy, hard and quick-battles.
  mods\README.txt says how to make your own.

  Scenes, conversations and live rules are written in JavaScript: F1 > Mods.
  "Write out the game's scripts" makes mods\game-scripts from your own disc, every
  script of the game to read and to copy from (keep those files for yourself).
  "Reload mods" reads your changes while the game runs, and a mistake is shown
  with its file and line. mods\MODDING.md explains it all; the folder
  mods\example-javascript is a small mod to start from.

DEBUG MENU
  The developers left a hidden menu in the game. Switch on
  "Developers' menu" in the settings (F1). While walking about, hold Run (Enter) and press
  Select (Shift). WARP travels anywhere, ITEM, GOLD and LVL give things,
  PATH OFF walks through walls, ENCNT OFF stops random battles.
  Pressing Select BEFORE Run resets the game instead. Keep a copy of
  data\save.bram first.

OPTIONS
  Edit options.txt (window size, aspect ratio, shader).

IF SOMETHING GOES WRONG
  Look at data\last-run.txt. To redo setup, delete data\ed_en.cue.

CREDITS
  English translation: Stargood Translations (Supper, cccmar, Oddoai-sama).
  Recompiler and runtime: PC Engine Recomp by rages4calm (MIT). SDL3 (zlib).
  The game is not included. The game program is compiled from
  the game's own code, so keep this build private.
