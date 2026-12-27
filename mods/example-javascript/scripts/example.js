// An example of a mod in JavaScript. Copy the folder, give it another name and change what you like;
// F1 > Mods > "Reload mods" reads it again while the game runs. Everything there is: docs/modding.md

// ---- A hook: runs when something happens. This one gives everybody a tenth of their HP back.
on("fightWon", () => {
    for (const member of game.party)
        if (!member.isDown) member.hp += Math.ceil(member.maxHp / 10);
    game.message("You catch your breath");
});

// ---- A script of the game with something added: area 03, room 15, person 1, looked at or spoken to.
// F1 > Mods > "Write out the game's scripts" shows what stands there and where all the others are.
after("03/15/01/2a", s => {
    s.call("example/word");                     // our own, below
});

// ---- A script of our own, with a name. Any script can call it.
add("example/word", s => {
    s.talk("Example", "This was added by a mod.\nDo you want {c3}10 Pulse{/c} for reading it?");
    s.if(s.hasMoney(1000), () => {
        s.clear();                              // or the next text goes on where this one ended
        s.say("You have enough already.{wait}");
    }, () => {
        s.giveMoney(10);
        s.clear();
        s.say("Here you are.{wait}");
    });
});
