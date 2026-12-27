// What the commands and variables of the game's event scripts are called in JavaScript.
// The dump (script_dump.cpp) and the builder that mods use (builder.js.inc) share this list,
// so that whatever the one writes the other can read. The commands themselves are explained
// in rules/script.cpp and port/direction_routines.hpp.
#pragma once
#include <cstdint>

namespace ed::modding {

// Operands: b a byte, w two bytes, p somebody (a number, or `me` or `leader`).
struct Command { std::uint8_t code; const char *name, *operands; bool gives = false; };      // gives: it leaves a value, to compare or to keep

inline constexpr Command commands[] = {
    {0x00, "loadMap", ""}, {0x01, "leaderArrives", ""}, {0x02, "changeArea", ""},
    {0x03, "leaderAt", "bb", true}, {0x04, "leaderAtFar", "ww", true}, {0x05, "leaderOnRow", "wwb", true}, {0x51, "leaderOnColumn", "wwb", true}, {0x0E, "leaderInside", "bbbb", true},
    {0x06, "usePictures", "b"}, {0x07, "partyEnters", ""}, {0x08, "partyLeaves", ""}, {0x09, "enter", ""}, {0x0A, "leave", ""}, {0x0C, "loadPortrait", ""}, {0x0D, "dropPortrait", ""},
    {0x0F, "randomBattle", "bb", true}, {0x10, "music", "b"}, {0x11, "startFight", ""}, {0x12, "partyChange", "b"}, {0x13, "saveGame", ""}, {0x14, "random", "b", true}, {0x15, "storeThings", ""},
    {0x16, "openWindow", ""}, {0x17, "closeWindow", "b"}, {0x18, "ask", "b", true}, {0x19, "joinsFirst", "b"}, {0x1A, "chooseItem", "", true}, {0x1C, "freePlaces", "", true}, {0x1D, "giveItem", "", true},
    {0x1F, "takeFromBag", "", true}, {0x20, "findItem", "", true}, {0x21, "menuAnswer", "", true}, {0x22, "fighter", "bb", true}, {0x23, "setFighter", "bb"}, {0x24, "groundMark", "b", true}, {0x25, "sitOut", "b"},
    {0x26, "nameInText", ""}, {0x27, "numberInText", "b"}, {0x29, "amount", "bb"}, {0x2A, "pay", ""}, {0x2B, "enoughMoney", "", true}, {0x2C, "earn", ""},
    {0x30, "face", "pb"}, {0x31, "pause", "bb"}, {0x32, "walk", "pbb"}, {0x3E, "walkAtSpeed", "pbb"}, {0x4D, "walkUntil", "pbw"}, {0x33, "figure", "bp", true}, {0x34, "setFigure", "bp"}, {0x44, "movement", "bp", true}, {0x4A, "setMovement", "bp"},
    {0x35, "textCode", "b"}, {0x39, "placeParty", ""}, {0x3A, "sound", "b"}, {0x3B, "stageColours", "bb"}, {0x3C, "fadeSomebody", "pb"}, {0x3D, "turnCamera", "bb"}, {0x3F, "sleep", ""},
    {0x41, "speak", "bbw"}, {0x42, "waitForVoice", ""}, {0x45, "transition", "b"}, {0x46, "storeRoom", "", true}, {0x47, "storePut", "", true}, {0x48, "storeTake", ""}, {0x49, "storeList", "", true}, {0x4B, "shopEquip", ""},
    {0x4E, "shopSell", "", true}, {0x4F, "playFilm", "b"}, {0x50, "stageAnew", ""}, {0x52, "nudgeCamera", "bb"}, {0x53, "negative", ""}, {0x56, "loadMusic", ""}, {0x57, "bagList", "", true}, {0x58, "canEquip", "", true},
    {0x5A, "drawAround", ""}, {0x5D, "shopForWhom", "", true}, {0x5F, "placeName", "b"}, {0x61, "shopShow", ""}, {0x62, "shopHide", ""}, {0x63, "portrait", ""}, {0x64, "showPortrait", ""}, {0x65, "closePortrait", "b"}, {0x66, "backToWindow", "b"},
    {0x68, "showMoney", ""}, {0x6A, "newShop", ""}, {0x6B, "sells", "b"}, {0x6C, "shop", "", true}, {0x6D, "shopWhose", "", true}, {0x6E, "nameForText", "b"}, {0x6F, "becomes", "bb"}, {0x70, "healOrHurt", "b"}, {0x72, "swapItem", ""},
    {0x73, "handOver", "", true}, {0x74, "giveAndEquip", ""}, {0x80, "addFighter", ""}, {0x81, "enemyStrength", "bbbbbbbbb"}, {0x82, "enemyActions", "bbbb"},
    {0xA0, "runFrom", "bw"}, {0xA2, "run", "bp"}, {0xB7, "sayResult", ""}, {0xBA, "runBeside", "bp"}, {0xBB, "stopScript", "w"},
};
// How long the commands without a name are, itself included; 0: the game has no such command.
inline constexpr struct { std::uint8_t code, length; } unnamed[] = {
    {0x0B, 4}, {0x1B, 1}, {0x1E, 2}, {0x28, 2}, {0x2D, 3}, {0x2E, 1}, {0x2F, 5}, {0x36, 2}, {0x37, 1}, {0x38, 1}, {0x40, 3}, {0x43, 3}, {0x4C, 3}, {0x54, 2}, {0x55, 5}, {0x59, 2}, {0x5B, 5}, {0x5C, 1}, {0x5E, 1}, {0x60, 2},
    {0x67, 3}, {0x69, 1}, {0x71, 2},
};

// The variables that scripts share, by number: there are bytes and words, counted apart.
struct Variable { std::uint8_t number; bool wide; const char* name; };
inline constexpr int byte_variables = 0x73, word_variables = 0x31;
inline constexpr Variable variables[] = {
    {0x00, false, "leaderWay"}, {0x01, false, "area"}, {0x02, false, "room"}, {0x03, false, "entrance"}, {0x05, false, "enemy"}, {0x06, false, "pictures"}, {0x0A, false, "personLook"}, {0x0B, false, "personWay"},
    {0x0D, false, "result"}, {0x0E, false, "resultHigh"}, {0x0F, false, "who"}, {0x15, false, "enemyCount"}, {0x17, false, "windowLeft"}, {0x18, false, "windowTop"}, {0x19, false, "windowWidth"}, {0x1A, false, "windowHeight"},
    {0x1B, false, "penX"}, {0x1C, false, "penY"}, {0x20, false, "group"}, {0x2F, false, "gift"}, {0x42, false, "bagPlace"}, {0x44, false, "item"}, {0x46, false, "speed"}, {0x4D, false, "ground"}, {0x4E, false, "areaRank"},
    {0x51, false, "placeNow"}, {0x5A, false, "actingAs"}, {0x63, false, "walkingSpeed"},
    {0x00, true, "mapTiles"}, {0x01, true, "mapColours"}, {0x02, true, "mapBlocks"}, {0x03, true, "mapHeights"}, {0x04, true, "mapSquares"}, {0x05, true, "leaderX"}, {0x06, true, "leaderY"},
    {0x07, true, "mapRight"}, {0x08, true, "mapLeft"}, {0x09, true, "mapBottom"}, {0x0A, true, "mapTop"}, {0x0B, true, "personX"}, {0x0C, true, "personY"}, {0x21, true, "cameraX"}, {0x22, true, "cameraY"},
    {0x28, true, "enemyExp"}, {0x29, true, "enemyGold"}, {0x30, true, "sum"},
};
// 32 bytes for whatever a script wants to count: "t0" to "t31". The same as words: "tt0" is t0 and t1, "tt1" is t2 and t3.
inline constexpr int first_own_byte = 0x21, own_bytes = 32, first_own_word = 0x0D, own_words = 16;

struct Operator { std::uint8_t code; const char* name; };
inline constexpr Operator operators[] = {
    {0xE3, "mul"}, {0xE4, "div"}, {0xE5, "plus"}, {0xE6, "minus"}, {0xE7, "and"}, {0xE8, "or"}, {0xE9, "bitAnd"}, {0xEA, "bitOr"}, {0xEB, "bitXor"},
    {0xEC, "same"}, {0xED, "differ"}, {0xEE, "atLeast"}, {0xEF, "above"}, {0xF0, "atMost"}, {0xF1, "below"},
};

} // namespace ed::modding
