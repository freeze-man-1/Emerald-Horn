R"js(
// `game`: what hooks can look at and change while somebody plays. It only knows addresses of the
// original's memory (docs/battle-map.md) and gives them names. `peek` and `poke` are lent by js_mods.cpp.
"use strict";
((native) => {
const {peek, poke} = native;
const wrong = (text) => { throw new Error(text); };
const whole = (n, low, high, what) => { if (typeof n !== "number" || Number.isNaN(n)) wrong(`${what} has to be a number`); return Math.min(Math.max(Math.trunc(n), low), high); };
const bytes = (at, count) => { let n = 0; for (let i = count - 1; i >= 0; --i) n = n * 256 + peek(at + i); return n; };
const setBytes = (at, count, n) => { for (let i = 0; i < count; ++i) { poke(at + i, n & 255); n = Math.floor(n / 256); } };

// Everybody in a fight has a column of numbers: 0 to 4 are the party, 5 to 12 the enemies.
const types = 0xE80A, party = 5, everybody = 13, bags = 0xEA05, bag = 8, store = 0xE7BD, stored = 64;
const present = (slot) => { const type = peek(types + slot); return type !== 0 && type < 0x7F; };
class Somebody {
    constructor(slot) { this.slot = slot; Object.freeze(this); }
    #get(low, high) { return peek(low + this.slot) | (high ? peek(high + this.slot) << 8 : 0); }
    #set(low, high, n, most, least = 0) { n = whole(n, least, most, "this"); poke(low + this.slot, n & 255); if (high) poke(high + this.slot, n >> 8); }
    get isEnemy() { return this.slot >= party; }
    get id() { return this.#get(types); }
    get name() { return this.isEnemy ? native.nameOf("enemy", this.slot) : native.nameOf("person", this.id); }
    get level() { return this.#get(0xE99D); }
    get exp() { return this.#get(0xE9AA) | peek(0xE9B7 + this.slot) << 8 | peek(0xE9C4 + this.slot) << 16; }
    get maxHp() { return this.#get(0xEABB, 0xEAC8); }          set maxHp(n) { this.#set(0xEABB, 0xEAC8, n, 65535, 1); }
    get hp() { return this.#get(0xE87F, 0xE88C); }             set hp(n) { this.#set(0xE87F, 0xE88C, n, this.maxHp, 1); }      // nobody falls by this: that takes a hit
    get attack() { return this.#get(0xE84B, 0xE858); }         set attack(n) { this.#set(0xE84B, 0xE858, n, 65535); }
    get defense() { return this.#get(0xE865, 0xE872); }        set defense(n) { this.#set(0xE865, 0xE872, n, 65535); }
    get intelligence() { return this.#get(0xE831, 0xE83E); }   set intelligence(n) { this.#set(0xE831, 0xE83E, n, 65535); }
    get agility() { return this.#get(0xE899, 0xE8A6); }        set agility(n) { this.#set(0xE899, 0xE8A6, n, 65535); }
    get actionPoints() { return this.#get(0xE8B3); }           set actionPoints(n) { this.#set(0xE8B3, 0, n, 255); }
    get isDown() { return (this.#get(0xE95C) & 0x80) !== 0; }
    get items() { return this.isEnemy ? [] : Array.from({length: bag}, (_, i) => peek(bags + this.slot * bag + i)).filter((n) => n); }
}
const all = Array.from({length: everybody}, (_, slot) => new Somebody(slot));

// The places where things lie. With "One bag for everybody" the storehouse is a part of it.
const places = () => {
    const out = []; for (let slot = 0; slot < party; ++slot) if (present(slot)) for (let i = 0; i < bag; ++i) out.push([bags + slot * bag + i, bags + slot * bag + bag]);
    if (native.sharedBag()) for (let i = 0; i < stored; ++i) out.push([store + i, store + stored]);
    return out;
};
const item = (n) => Number.isInteger(n) && n > 0 && n < 256 ? n : wrong(`${n} is no number of an item`);
const flags = (at, what) => [
    (n) => (peek(at + (whole(n, 0, 255, what) >> 3)) >> (n & 7) & 1) === 1,
    (n, on = true) => { const place = at + (whole(n, 0, 255, what) >> 3), bit = 1 << (n & 7); poke(place, on ? peek(place) | bit : peek(place) & ~bit); },
];
const [storyFlag, setStoryFlag] = flags(0xECF4, "a story flag"), [areaFlag, setAreaFlag] = flags(0xED14, "an area flag"), [roomFlag, setRoomFlag] = flags(0xED34, "a room flag");

const game = {
    get party() { return all.slice(0, party).filter((m) => present(m.slot)); },
    get enemies() { return game.fighting ? all.slice(party).filter((m) => present(m.slot)) : []; },
    get fighting() { return (peek(0x2083) & 1) === 1; },
    get money() { return bytes(0xE7AE, 3); }, set money(n) { setBytes(0xE7AE, 3, whole(n, 0, 0xFFFFFF, "money")); },
    get area() { return peek(0x263A); }, get room() { return peek(0x263B); }, get entrance() { return peek(0x263C); },
    get x() { return bytes(0x2068, 2); }, get y() { return bytes(0x206A, 2); },      // in tiles; s.warp in a script takes the party elsewhere
    get placeName() { return native.nameOf("place", peek(0x348D)); },
    get minutesPlayed() { return bytes(0x2635, 2); },
    storyFlag, setStoryFlag, areaFlag, setAreaFlag, roomFlag, setRoomFlag, flag: storyFlag, setFlag: setStoryFlag,
    count: (n) => { item(n); return places().filter(([at]) => peek(at) === n).length; },
    has: (n) => game.count(n) > 0,
    give: (n) => { item(n); const free = places().find(([at]) => !peek(at)); if (!free) return false; poke(free[0], n); return true; },
    take: (n) => {                                                   // the others move up, as the game does it
        item(n); const found = places().find(([at]) => peek(at) === n); if (!found) return false;
        let [at, end] = found; for (; at + 1 < end; ++at) poke(at, peek(at + 1)); poke(end - 1, 0); return true;
    },
    itemName: (n) => native.nameOf("item", item(n)),
    message: (text) => native.message(String(text)),                 // for the player, in a corner
    log: (...what) => native.log(what.map((w) => typeof w === "object" ? JSON.stringify(w) : String(w)).join(" ")),
    random: (n) => Math.floor(Math.random() * whole(n, 1, 0x7FFFFFFF, "random")),      // 0 to n - 1
    runScript: (name) => native.runScript(name),                     // add("name", ...) or the place of one; it begins with the next step
    memory: {read: peek, write: poke},                               // for whatever has no name here: 0x2000-0x3fff and 0xe000-0xffff
};
Object.freeze(game.memory); Object.defineProperty(globalThis, "game", {value: Object.freeze(game), enumerable: true});
return {somebody: (slot) => all[slot]};
})
)js"
