# Mods in JavaScript

A mod can change what people say and do, add scenes, and change rules while the game runs.
It is a folder in `mods/`:

    mods/my-mod/
        mod.json            what the menu shows: name, author, version, description
        scripts/*.js        read in the order of their names

`mod.json` can be left out:

```json
{ "name": "My mod", "author": "Me", "version": "1", "description": "What it does." }
```

Everything about mods is in the menu: **F1 > Mods**. Switch yours on there. After changing a
file, choose **Reload mods**; the game goes on where it was. If something is wrong, the page says
in which file and line, and only that mod is off. The same goes into `data/mods-log.txt`.

`mods/example-javascript` is a small mod to copy.

The other files a mod folder can have (`battle-rules.txt`, `game-data.txt`, `text.txt`, music ...)
are described in `mods/README.txt`. They still count from the next start.

## The game's own scripts

**F1 > Mods > Write out the game's scripts** reads your disc and makes `mods/game-scripts/`: one
file for each area with every script in it, in the form described here. These files are for reading
and copying from. They are never loaded, and they are the game's story: keep them for yourself, and
share only what you have written.

Above each script stands what it is for and who speaks. Its id has four parts, as hexadecimal numbers:

    03/15/01/2a
    |  |  |  what for: 2a looked at or spoken to, 28 puts somebody into the room, 29 takes them away,
    |  |  |            2c pushed, 01-25 arriving at that entrance, 26 when the room is there, 27 at every step;
    |  |  |            the others are run by scripts
    |  |  person or thing in the room; 00 is the room itself
    |  room; below 13 these are lists for the whole area
    area

An area can have several forms, one for each part of the story. Those are different areas here.

## Changing and adding scripts

```js
// Something else instead
replace("03/15/01/2a", s => {
    s.talk("Somebody", "Lovely weather.");
});

// Something more, before or after what stands there
before("03/15/02/2a", s => s.setAreaFlag(200));
after("03/15/02/2a", s => { s.clear(); s.say("And one more thing.{wait}"); });

// A script of your own under a name, for s.call("my-mod/gift") or game.runScript("my-mod/gift")
add("my-mod/gift", s => { s.giveMoney(100); });

// A script that somebody in the game doesn't have yet
add("03/15/02/2c", s => s.talk("Somebody", "Don't push!"));
```

Inside `replace`, `s.original()` runs what was there before. If several mods change the same script,
the later one in the menu's order wins, and the menu says so. Its `s.original()`, `before` and
`after` run the version of the earlier mod.

The function runs **once, when the mod is loaded**. It describes the script; it doesn't play it. So
`s.if(...)` is a question the game asks later, while a JavaScript `if` or `for` is decided while
loading. What comes out is the game's own bytecode.

### Conditions, loops, values

```js
s.if(storyFlag(12), () => { ... });
s.if(same(get("t0"), 3), () => { ... }, above(get("t0"), 7), () => { ... }, () => { /* else */ });
s.unless(areaFlag(5), () => { ... });          s.ifFlag(12, () => { ... }, () => { /* else */ });
s.while(below(get("t0"), 10), () => { ... });  s.doWhile(() => { ...; return get("t1"); });
s.loop(() => { ... });   s.end();              // s.end() leaves the script
s.label("again"); s.jump("again"); s.jumpIf(value, "again"); s.jumpUnless(value, "again");
```

| Values | |
|---|---|
| numbers | 0 to 65535. There are no fractions, and below 0 it goes on from 65535 |
| `get("name")` | a variable |
| `storyFlag(n)` `areaFlag(n)` `roomFlag(n)` | notes of 0 or 1, with n from 0 to 255 |
| `same differ above below atLeast atMost` | compare two |
| `and or not` `plus minus mul div` `bitAnd bitOr bitXor negative` | |
| `random(n)` | 0 to n - 1 |
| `leaderAt(x, y)` `leaderInside(x1, x2, y1, y2)` ... | where the party is |
| `result()` | what the last question found |

`s.set("name", value)` changes a variable. `t0` to `t31` are free for the script that is running
(`gift` is `t14`); they are shared by all scripts, so don't expect them to last. To remember
something for good, use a flag: `s.setStoryFlag(n)`, `s.clearStoryFlag(n)` and the same for `Area` and
`Room`. Look for a number that no script uses: search the files of `game-scripts`.

Named variables include `area room entrance leaderX leaderY leaderWay personX personY personLook personWay
who item gift sum speed enemy enemyCount windowLeft windowTop windowWidth windowHeight`. The others
have a number: `b22` is byte 22, `w35` word 35.

### Commands

| | |
|---|---|
| `s.talk(name, text)` | somebody says something, then a button is awaited |
| `s.say(text)` | the text alone, exactly as written |
| `s.say(12, text)` | line 12 of this room. As long as the text is the game's, translations still work; changed, it is yours. `s.say(12)` says it as it is |
| `s.clear()` | empties the window between two texts; `talk` does it by itself |
| `s.sayAndWait(text)` | the same as `say`. The game knows this command but never uses it. A text needs no open window: one opens by itself, whichever way the script was started |
| `s.ask(0)` | lets the player choose among the `{choice}`s of the text before it; `result()` is then the number |
| `s.give(item)` `s.take(item)` `s.has(item)` | things by number. `s.if(s.has(9), ...)` works |
| `s.giveMoney(n)` `s.takeMoney(n)` `s.hasMoney(n)` | |
| `s.joins(n)` `s.leaves(n)` | somebody and the party |
| `s.warp(area, room, entrance)` | to another place; the script ends there |
| `s.face(who, way)` `s.walk(who, way, steps)` `s.walkUntil(who, way, x or y)` | ways: `right down left up`. `who`: a number, `me` or `leader` |
| `s.enter()` `s.leave()` | `me` comes into the room or leaves it, see any script 28 and 29 |
| `s.run(number, person)` `s.runBeside(number, person)` | a script of somebody in the room; beside: both go on |
| `s.pause(frames, times)` `s.music(n)` `s.sound(n)` `s.playFilm(n)` `s.transition(kind)` | |
| `s.startFight()` `s.addFighter()` `s.enemyStrength(...)` | see list 12 of an area for how enemies are set up |

There are about 110 commands. All have the same names in the files of `game-scripts`, which are the best
place to see how they are used; the full list is `src/modding/script_words.hpp`. What nobody has
worked out is `s.command(0x67, 1, 2)`. Commands 1e, 2d, 4c, 54, 55 and 59 are leftovers that nothing can run; the game says so if a mod uses one. `far(...)`, `s.short()`, `byte(...)`, `word(...)` and `popped`
only say how the original wrote something down. You never need them.

### Texts

`{b}{c2}Name{/c}{/b}` is a name in yellow, `{wait}` waits for a button, `\n` is a new line, `{pause 30}`
waits half a second. The whole list is in `languages/README.txt`. The letters are those of English. About
250 letters fit into one text, more if common letters stand together.

### What fits

One script has room for about 8,000 bytes, which is several hundred commands; put more into scripts of
their own and use `s.call`.

## Live rules

```js
on("damage", d => { if (d.attacker.isEnemy) d.amount /= 2; });
on("fightWon", () => { for (const member of game.party) member.hp += 10; });
```

| Event | When | What it is told |
|---|---|---|
| `areaEntered` | another room can be seen | `area`, `room` |
| `fightStarted` | | `game.enemies` is still empty then; use `frame` or `damage` |
| `fightWon` `fightLost` `fightLeft` | the fight is over | |
| `damage` | somebody is hit, before it counts | `amount` (change it), `magic`, `attacker`, `target` |
| `itemUsed` | in a fight or from the menu | `item`, `who` |
| `levelUp` | once for each level; the higher numbers follow a moment later | `who`, `level` |
| `frame` | every picture, 60 times a second | keep it short |

| `game` | |
|---|---|
| `party` `enemies` | lists; each has `name id level hp maxHp attack defense intelligence agility actionPoints exp items isDown isEnemy slot` |
| `money` `area` `room` `entrance` `x` `y` `placeName` `minutesPlayed` `fighting` | only `money` can be changed; for another place see `runScript` |
| `flag(n)` `setFlag(n, on)` and `areaFlag setAreaFlag roomFlag setRoomFlag` | the same notes as in scripts |
| `give(item)` `take(item)` `has(item)` `count(item)` `itemName(item)` | give is false if there is no room |
| `message(text)` | a note in the corner |
| `runScript("my-mod/gift")` | the script begins when the party takes its next step |
| `random(n)` | 0 to n - 1, the same again after loading a saved state |
| `log(...)` | a line in `data/mods-log.txt` |
| `memory.read(at)` `memory.write(at, value)` | bytes by the original's addresses, see `docs/battle-map.md` |

Good to know:

- `hp` stops at 1 and at `maxHp`. Only a hit can bring somebody down.
- Changes of `attack`, `defense` and the like during a fight are gone after it, as with the game's own magic.
- During `damage` the turn is still being worked out: change `d.amount`, nothing else.
- Variables of your file are not part of saves, quick saves or rewinding. What has to last belongs in a flag.
- There are no files, no network and no clock. A hook that takes too long is stopped, and its mod switched off.

## Saves

A mod changes no save format. A quick save taken in the middle of a scene of your mod has that scene
inside: it plays to its end even without the mod. Ordinary saves hold only what your scripts have
changed, such as flags, things and money.

## Limits

- Scripts are for the English version. In the Japanese one they are left out; hooks work.
- The maps, the next goal and the field guide read the game's own scripts. They don't know about ways,
  chests or enemies that a mod adds.
- A room can't get more people than its list has. New pictures or maps aren't possible this way.

## For developers

`scripts/check-scripts.sh` runs the tests of the engine. With the path of the disc's data track it also
writes out every script of the game, runs the JavaScript, puts it together again and compares each byte
with the disc. How scripts of mods are run: `src/port/mod_scripts.hpp`.
