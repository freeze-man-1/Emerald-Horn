R"js(
// What a mod's files find when they run: the calls that describe a script, and `on` for the live rules.
// A script described here becomes the game's own bytecode, so nothing of JavaScript is left while a scene runs.
// `__` marks what the program around this lends us (js_mods.cpp).
"use strict";
((native) => {
const {commands, unnamed, variables, operators, byteVariables, ownByte, ownBytes, ownWord, ownWords, textBytes, addScript, hook, original} = native;
const wrong = (text) => { throw new Error(text); };
const whole = (n, low, high, what) => Number.isInteger(n) && n >= low && n <= high ? n : wrong(`${what}: ${n} is not a whole number from ${low} to ${high}`);

// ---------------------------------------------------------------- values: small trees that know their bytes

class Value { constructor(bytes, jump = false) { this.bytes = bytes; this.far = jump; } }
const word = (n) => [n & 255, n >> 8 & 255];
const number = (n) => { n = whole(n, -32768, 65535, "a number"); if (n < 0) n += 65536; return n < 14 ? [0xC0 + n] : n < 256 ? [0xCE, n] : [0xCF, ...word(n)]; };
const bytesOf = (v) => v instanceof Value ? v.bytes : typeof v === "number" ? number(v) : typeof v === "boolean" ? number(+v)
    : wrong(typeof v === "function" ? "a value is missing its ( )" : `${v} is no value: it takes a number, get("..."), storyFlag(...) and the like`);

const place = (name) => {
    const known = variables[name]; if (known) return known;
    const m = /^(t|tt|b|w)([0-9]+)$/.exec(name); const n = m ? +m[2] : -1;
    if (m) switch (m[1]) {
        case "t": if (n < ownBytes) return {number: ownByte + n, wide: false}; break;
        case "tt": if (n < ownWords) return {number: ownWord + n, wide: true}; break;
        case "b": if (n < byteVariables) return {number: n, wide: false}; break;
        case "w": if (n < native.wordVariables) return {number: n, wide: true}; break;
    }
    return wrong(`there is no variable called "${name}"`);
};
const variable = (what) => (name) => { const p = place(name); return new Value([0xD0 + what + (p.wide ? 8 : 0), p.number]); };
const values = {
    get: variable(0), addOne: variable(1), thenAddOne: variable(2), takeOne: variable(3), thenTakeOne: variable(4),
    assign: (name, v) => { const p = place(name); return new Value([...bytesOf(v), 0xD5 + (p.wide ? 8 : 0), p.number]); },
    not: (v) => new Value([...bytesOf(v), 0xE1], v.far), negative: (v) => new Value([...bytesOf(v), 0xE2]),
    result: () => new Value([0xB8]), keepResult: (v) => new Value([...bytesOf(v), 0xB9]),
    storyFlag: (n) => new Value([0xAC, whole(n, 0, 255, "a story flag")]), areaFlag: (n) => new Value([0xAD, whole(n, 0, 255, "an area flag")]),
    roomFlag: (n) => new Value([0xAE, whole(n, 0, 255, "a room flag")]), resultFlag: (n = 0) => new Value([0xAF, n]),
    // Only for how the original wrote something: numbers with more bytes than they need, a value that is there already, a jump with more reach.
    byte: (n) => new Value([0xCE, whole(n, 0, 255, "a byte")]), word: (n) => new Value([0xCF, ...word(whole(n, 0, 65535, "a word"))]),
    small: (n) => new Value([0xC0 + whole(n, 0, 13, "a small number")]), popped: new Value([]),
    far: (v) => new Value(bytesOf(v), true),
};
// and(a, b, c) reads better than and(and(a, b), c)
for (const [name, code] of operators) values[name] = (a, b, ...more) => { if (b === undefined) wrong(`${name} takes two values`); return more.reduce((x, y) => new Value([...bytesOf(x), ...bytesOf(y), code]), new Value([...bytesOf(a), ...bytesOf(b), code])); };
const me = 0xFF, leader = 0x80;                                     // whoever the script belongs to; whom the player leads

const operandBytes = ({name, operands}, given) => {
    if (given.length !== operands.length) wrong(`${name} takes ${operands.length} number${operands.length === 1 ? "" : "s"}, not ${given.length}`);
    return [...operands].flatMap((kind, i) => kind === "w" ? word(whole(given[i], 0, 65535, `${name}, number ${i + 1}`)) : [whole(given[i], 0, 255, `${name}, number ${i + 1}`)]);
};
for (const c of commands) if (c.gives) values[c.name] = (...given) => new Value([c.code, ...operandBytes(c, given)]);

// ---------------------------------------------------------------- a script: a list of pieces, put together at the end

// Leftovers that the game never uses: they jump to an address of the console's code (2d, 4c), let a script behave as if it were
// somebody walking about (59), or need data that isn't on the disc (1e, 54, 55).
const machineCode = new Set([0x1e, 0x2d, 0x4c, 0x54, 0x55, 0x59]);

class Script {
    #pieces = []; #labels = 0; #open = true;
    #add(piece) { if (!this.#open) wrong("this script is finished: use s only inside its own function"); this.#pieces.push(piece); }
    #code(...bytes) { this.#add({kind: "code", bytes}); }
    #fresh() { return `.${++this.#labels}`; }
    #branch(v, sense, label) { const far = v instanceof Value && v.far; this.#code(...bytesOf(v)); this.#add({kind: "jump", when: sense, label, far}); }
    #block(body, ...given) { if (typeof body !== "function") wrong("here it takes a function: () => { ... }"); return body(...given); }

    // Conditions. More pairs of condition and function may follow, and last a function for "else".
    #choose(sense, parts) {
        const end = this.#fresh();
        for (let i = 0; i < parts.length; i += 2) {
            if (i + 1 === parts.length) { this.#block(parts[i]); break; }
            const next = this.#fresh(), last = i + 2 >= parts.length;
            this.#branch(parts[i], i ? false : sense, next); this.#block(parts[i + 1]);
            if (!last) { const short = this.#pieces.at(-1)?.kind === "short" && this.#pieces.pop(); this.#add({kind: "jump", when: null, label: end, far: !short}); }
            this.#add({kind: "label", name: next});
        }
        this.#add({kind: "label", name: end});
    }
    if(...parts) { this.#choose(false, parts); }
    unless(...parts) { this.#choose(true, parts); }
    ifFlag(n, yes, no) { this.if(values.storyFlag(n), yes, ...(no ? [no] : [])); }
    while(v, body) { const top = this.#fresh(), out = this.#fresh(); this.label(top); this.#branch(v, false, out); this.#block(body); this.jump(top); this.label(out); }
    loop(body) { const top = this.#fresh(); this.label(top); this.#block(body); this.jump(top); }
    doWhile(body) {                                                  // the function returns whether to go round again
        const top = this.#fresh(), out = this.#fresh(); this.label(top); const again = this.#block(body);
        if (again === undefined) wrong("the function of doWhile has to return a value: whether to go round again");
        this.#code(...bytesOf(again)); this.#add({kind: "jump", when: false, label: out, far: false}); this.jump(top); this.label(out);
    }
    label(name) { this.#add({kind: "label", name}); }
    jump(label) { this.#add({kind: "jump", when: null, label, far: true}); }
    shortJump(label) { this.#add({kind: "jump", when: null, label, far: false}); }
    jumpIf(v, label) { this.#branch(v, true, label); }
    jumpUnless(v, label) { this.#branch(v, false, label); }
    goOnAt(label) { this.#add({kind: "goOn", label}); }              // the original simply runs on into another part
    short() { this.#add({kind: "short"}); }                          // the original left this branch with a short jump
    end() { this.#code(0xB0); }

    // Values, variables and flags.
    push(v) { this.#code(...bytesOf(v)); }
    drop(v) { this.#code(...bytesOf(v), 0xE0); }
    set(name, v) { this.drop(values.assign(name, v)); }
    setResult(v) { this.drop(values.keepResult(v)); }
    setStoryFlag(n) { this.#code(0xA4, whole(n, 0, 255, "a story flag")); } clearStoryFlag(n) { this.#code(0xA8, whole(n, 0, 255, "a story flag")); }
    setAreaFlag(n) { this.#code(0xA5, whole(n, 0, 255, "an area flag")); } clearAreaFlag(n) { this.#code(0xA9, whole(n, 0, 255, "an area flag")); }
    setRoomFlag(n) { this.#code(0xA6, whole(n, 0, 255, "a room flag")); } clearRoomFlag(n) { this.#code(0xAA, whole(n, 0, 255, "a room flag")); }
    setResultFlag(n = 0) { this.#code(0xA7, n); } clearResultFlag(n = 0) { this.#code(0xAB, n); }
    setFlag(n) { this.setStoryFlag(n); } clearFlag(n) { this.clearStoryFlag(n); }

    #captioned() { return this.#pieces.at(-1)?.kind === "caption" && !!this.#pieces.pop(); }
    // Texts. say(12, "...") is line 12 of this room; without a number the text is the mod's own.
    #text(code, given) {
        if (given.length === 1 && typeof given[0] === "number") return this.#code(...(this.#captioned() ? [0xB5] : []), code, whole(given[0], 0, 255, "the number of a text"));      // whatever that line says
        const own = given.length === 1, line = own ? 255 : whole(given[0], 0, 255, "the number of a text"), text = given.at(-1);
        if (given.length > 2 || typeof text !== "string") wrong('it takes a text: s.say("..."), or the number of a line and its text');
        this.#add({kind: "text", code, line, text, own, bytes: original ? [] : textBytes(text), caption: this.#captioned()});
    }
    say(...given) { this.#text(0xA1, given); }
    sayAndWait(...given) { this.#text(0xA3, given); }
    caption() { this.#add({kind: "caption"}); }                      // comes right before say: the text also as a subtitle
    clear() { this.textCode(12); }                                   // empties the window, if one is open
    talk(name, text) { this.clear(); this.say(`{b}{c2}${name}{/c}{/b}\n${text}{wait}`); }

    joins(n) { this.partyChange(whole(n, 0, 127, "somebody")); } leaves(n) { this.partyChange(whole(n, 0, 127, "somebody") | 0x80); }
    command(code, ...bytes) {
        if (machineCode.has(code)) wrong(`command 0x${code.toString(16)} is a leftover that only the console's own code could run`);
        const length = unnamed[code] ?? commands.find((c) => c.code === code)?.length ?? wrong(`the game has no command 0x${Number(code).toString(16)} below 0xa0`);
        if (bytes.length !== length - 1) wrong(`command 0x${code.toString(16)} has ${length - 1} bytes, not ${bytes.length}`);
        this.#code(code, ...bytes.map((b) => whole(b, 0, 255, "a byte")));
    }

    // Several commands in one, for things that every mod wants.
    #sum(n) {
        whole(n, 0, 99999999, "a sum"); let zeros = 0, digits = n; while (digits && digits % 10 === 0 && digits > 255) { digits /= 10; ++zeros; }
        if (digits < 256) this.amount(digits, zeros); else if (n < 65536) { this.amount(0, 0); this.set("sum", n); } else wrong("a sum above 65535 has to be up to 255 with zeros behind it");
    }
    giveMoney(n) { this.#sum(n); this.earn(); }
    takeMoney(n) { this.#sum(n); this.pay(); }
    hasMoney(n) { this.#sum(n); return values.enoughMoney(); }
    give(item, who = 0) { this.set("who", who); this.set("item", item); this.drop(values.giveItem()); }      // 0: whoever has room
    take(item, who = 0) { this.set("who", who); this.set("item", item); this.if(values.findItem(), () => this.drop(values.takeFromBag())); }
    has(item, who = 0) { this.set("who", who); this.set("item", item); return values.findItem(); }
    warp(area, room, entrance) { this.set("area", area); this.set("room", room); this.set("entrance", entrance); this.changeArea(); this.end(); }
    call(name) { this.#add({kind: "call", name}); }                  // a script that a mod has added under a name
    original() { this.#add({kind: "original"}); }                    // what stood here before, then on with this one

    // ---- putting it together
    static finish(script, starts_at) {
        script.#open = false; const pieces = script.#pieces, last = pieces.at(-1);
        const stops = last && ((last.kind === "code" && last.bytes.at(-1) === 0xB0 && last.bytes.length === 1) || (last.kind === "jump" && last.when === null) || last.kind === "goOn");
        if (!stops) pieces.push({kind: "code", bytes: [0xB0]});
        for (const p of pieces) if (p.kind === "caption") wrong("s.caption() has to stand right before s.say(...)");
        return original ? asBefore(pieces, starts_at) : relocatable(pieces);
    }
}
for (const c of commands) Script.prototype[c.name] = c.gives
    ? function (...given) { this.drop(values[c.name](...given)); }
    : function (...given) { this.command(c.code, ...operandBytes(c, given)); };

const find = (labels, name) => labels.get(name) ?? wrong(`there is no label "${name}" in this script`);
const mark = (labels, name, at) => { if (labels.has(name)) wrong(`the label "${name}" is there twice`); labels.set(name, at); };

// The same bytes as on the disc, for the developers' check that nothing is lost. Labels that were written
// out are called after their address there: "x1a2c".
const asBefore = (pieces, at) => {
    const size = (p) => p.kind === "code" ? p.bytes.length : p.kind === "text" ? 2 + p.caption : p.kind === "jump" ? (p.when === null ? (p.far ? 3 : 2) : p.far ? 5 : 2) : p.kind === "short" ? wrong("s.short() has no branch to end") : 0;
    const labels = new Map(), parts = []; let pc = at;
    for (const p of pieces) { if (p.kind === "label") { const m = /^x([0-9a-f]{4,5})$/.exec(p.name); if (m) pc = parseInt(m[1], 16); mark(labels, p.name, pc); } p.at = pc; pc += size(p); }
    for (const p of pieces) {
        let bytes = [];
        if (p.kind === "code") bytes = p.bytes;
        else if (p.kind === "text") bytes = [...(p.caption ? [0xB5] : []), p.code, p.line];
        else if (p.kind === "goOn") { if (find(labels, p.label) !== p.at) wrong(`goOnAt("${p.label}") isn't there`); }
        else if (p.kind === "jump") {
            const to = find(labels, p.label);
            if (!p.far && Math.abs(to - p.at) > 127) wrong("a short jump goes too far");
            bytes = p.when === null ? (p.far ? [0xB1, ...word(to)] : [0xB2, to - p.at & 255]) : p.far ? [p.when ? 0xB3 : 0xB4, 5, 0xB1, ...word(to)] : [p.when ? 0xB4 : 0xB3, to - p.at & 255];
        }
        if (bytes.length) parts.push([p.at, ...bytes]);
    }
    return {parts, texts: pieces.filter((p) => p.kind === "text").map((p) => [p.line, p.text])};
};

// The bytes for a mod's own room in memory. They work at any address: jumps say how far, and the commands
// 0xfe, which the game doesn't have, are for what it can't do by itself (see mod_script in rules/script.cpp).
const relocatable = (pieces) => {
    for (const p of pieces) if (p.kind === "jump") p.far = false;
    const size = (p) => p.kind === "code" ? p.bytes.length : p.kind === "text" ? 8 + p.caption : p.kind === "goOn" ? 4 : p.kind === "call" || p.kind === "original" ? 6
        : p.kind === "jump" ? (p.when === null ? (p.far ? 4 : 2) : p.far ? 6 : 2) : 0;
    let labels, length;
    for (let again = true; again;) {                                 // a jump that turns out too long makes others longer
        again = false; labels = new Map(); length = 0;
        for (const p of pieces) { p.at = length; if (p.kind === "label") mark(labels, p.name, length); length += size(p); }
        for (const p of pieces) if (p.kind === "jump" && !p.far && Math.abs(find(labels, p.label) - p.at) > 127) { p.far = true; again = true; }
    }
    if (length > 0x1F00) wrong(`the script is too long: ${length} bytes, and ${0x1F00} fit. Put a part of it into a script of its own: add("name", ...) and s.call("name")`);
    const out = [], originals = [], calls = []; let text_at = length; const texts = [];
    const jump = (from, to) => [0xFE, 0, ...word(to - from & 0xFFFF)];
    for (const p of pieces) {
        if (p.kind === "code") out.push(...p.bytes);
        else if (p.kind === "text") {
            out.push(0xFE, 2, ...word(text_at - p.at), p.line, p.caption ? 2 : 1, ...(p.caption ? [0xB5] : []), p.code, p.line);
            texts.push(...p.bytes); text_at += p.bytes.length;
        }
        else if (p.kind === "goOn") out.push(...jump(p.at, find(labels, p.label)));
        else if (p.kind === "call") { calls.push([p.at + 2, p.name]); out.push(0xFE, 1, 0, 0, 0, 0); }
        else if (p.kind === "original") { originals.push(p.at); out.push(0xFE, 5, 0, 0, 0, 0); }
        else if (p.kind === "jump") {
            const to = find(labels, p.label);
            if (p.when === null) out.push(...(p.far ? jump(p.at, to) : [0xB2, to - p.at & 255]));
            else out.push(...(p.far ? [p.when ? 0xB3 : 0xB4, 6, ...jump(p.at + 2, to)] : [p.when ? 0xB4 : 0xB3, to - p.at & 255]));
        }
    }
    if (text_at > 0x7FFF) wrong("the texts of this script are too long together");
    return {bytes: [...out, ...texts], originals, calls};
};

// ---------------------------------------------------------------- what a file can say

Math.random = native.random;                                         // the same again after a saved state is loaded
const describe = (name, body) => { if (typeof name !== "string" || typeof body !== "function") wrong('it takes a name and a function: replace("03/13/02/2a", s => { ... })'); const s = new Script(); body(s); return s; };
const tidy = (id) => {                                               // 03/13/2/2A -> 03/13/02/2a
    const m = /^([0-9a-f]{1,2})\/([0-9a-f]{1,2})\/([0-9a-f]{1,2})\/([0-9a-f]{1,2})$/i.exec(id);
    return m ? m.slice(1).map((n) => n.toLowerCase().padStart(2, "0")).join("/") : null;
};
const placed = (id) => tidy(id) ?? wrong(`"${id}" is no place of a script: it takes area/group/person/number, such as "03/13/02/2a"`);
const keep = (kind, id, body) => addScript(kind, id, Script.finish(describe(id, body), original ? native.startOf(id) : 0));
const file = {
    replace: (id, body) => keep("replace", placed(id), body),
    add: (id, body) => keep("add", tidy(id) ?? (/^[\w .-]+(\/[\w .-]+)*$/.test(id) ? id : wrong(`"${id}" is no good name`)), body),
    before: (id, body) => keep("around", placed(id), (s) => { body(s); s.original(); }),
    after: (id, body) => keep("around", placed(id), (s) => { s.original(); body(s); }),
    on: (event, body) => { if (typeof body !== "function") wrong("on takes the name of an event and a function"); hook(event, body); },
    me, leader, right: 0, down: 2, left: 4, up: 6,
};
for (const [name, what] of Object.entries({...values, ...file})) Object.defineProperty(globalThis, name, {value: what, enumerable: true, configurable: true});
})
)js"
