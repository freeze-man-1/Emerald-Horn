// The small pieces between the big routines of items in fights, story commands, the
// menu on the map, portraits and figures that fade in.
// connecting_routines.hpp explains how these work; tools/make_entries.py makes the table.
#pragma once
#include "../rules/mod_hooks.hpp"
#include "connecting_menus.hpp"

namespace ed::links {

inline bool yes(Core& m, bool answer, unsigned cycles = 12) { m.flag(pce::C, answer); return m.done(cycles); }

// @6f:6613 lines were told
// @6f:6cd1 points were given back
// @6f:6caf spell's chance is known
// @6f:6cb6 other spell's chance is known
// @6f:6cbd third spell's chance is known
// @6f:6eba caster was named
// @6f:6ed0 item was named
// @6f:6f48 somebody with a trouble was looked for
// @6f:6f6a wounded one was looked for
// @6f:6fb4 wounded enemy was looked for
// @68:526a name was added
// @68:4fb0 nothing more here
// @69:75be portrait was loaded
// @69:76d2 portrait was given back
// @6a:61d4 menu's text is there
// @6b:782c save was written
// @6e:7c20 portrait is closed
// @6e:7848 tile was read
inline bool all_done(Core& m) { return m.done(7); }

// ---------------------------------------------------------------- fights: looking for somebody (6F:7e73)

// The address of a test follows the call. It is asked for one after another who is there and
// not defeated, in y. Two of the four stop when it says yes (carry).
struct Search { int next, first, end; bool until_yes; };
inline constexpr Search members_until{0x7E83, 0, 5, true}, members_all{0x7E9F, 0, 5, false}, enemies_until{0x7EB9, 5, 13, true}, enemies_all{0x7ED6, 5, 13, false};
template <const Search& S> bool search_from(Core& m, int slot) {
    for (; slot < S.end; ++slot) if (m.spend(24), m.get(0xE80A + slot) && !(m.get(0xE95C + slot) & 0x80)) { m.cpu.y = std::uint8_t(slot); return call(m, S.next, 0x7EF8); }
    m.cpu.y = std::uint8_t(S.end); m.flag(pce::C, !S.until_yes); return m.done(10);
}
template <const Search& S> bool search(Core& m) {
    const int from = m.word(0x2101 + m.cpu.sp); m.word(0x203D, from); m.put(0x7EF9, m.get(from + 2)); m.put(0x7EFA, m.get(from + 3)); m.spend(70); return search_from<S>(m, S.first);
}
template <const Search& S> bool search_on(Core& m) { if (S.until_yes && (m.cpu.p & pce::C)) return m.done(10); return search_from<S>(m, m.cpu.y + 1); }
// @6f:7e73 search members
inline bool search_members(Core& m) { return search<members_until>(m); }
// @6f:7e86 search members, next
inline bool search_members_on(Core& m) { return search_on<members_until>(m); }
// @6f:7e8f all members
inline bool all_members(Core& m) { return search<members_all>(m); }
// @6f:7ea2 all members, next
inline bool all_members_on(Core& m) { return search_on<members_all>(m); }
// @6f:7ea8 search enemies
inline bool search_enemies(Core& m) { return search<enemies_until>(m); }
// @6f:7ebc search enemies, next
inline bool search_enemies_on(Core& m) { return search_on<enemies_until>(m); }
// @6f:7ec5 all enemies
inline bool all_enemies(Core& m) { return search<enemies_all>(m); }
// @6f:7ed9 all enemies, next
inline bool all_enemies_on(Core& m) { return search_on<enemies_all>(m); }
// @6f:7ef8 ask the test  ~1,2
inline bool ask_test(Core& m) { return m.jump(m.word(0x7EF9), 4); }

// The tests. For the wounded: are there no more points than this part of the most?
inline bool no_more_than(Core& m, int part) { m.put(0x2000, part); m.put(0x2001, part >> 8); const int points = m.get(0xE87F + m.cpu.y) | m.get(0xE88C + m.cpu.y) << 8; m.cpu.x = 0; return yes(m, (part & 0xFFFF) >= points, 90); }
inline int most_points(Core& m) { return m.get(0xEABB + m.cpu.y) | m.get(0xEAC8 + m.cpu.y) << 8; }
// @6f:6f4c test: a trouble
inline bool test_trouble(Core& m) { m.cpu.a = m.get(0xE95C + m.cpu.y); return yes(m, m.cpu.a & 0x78); }
// @6f:6f6e test: actor, a quarter left
inline bool test_actor(Core& m) { m.cpu.y = m.get(0x20AE); return no_more_than(m, most_points(m) >> 2); }
// @6f:6f70 test: a quarter left
inline bool test_quarter(Core& m) { return no_more_than(m, most_points(m) >> 2); }
// @6f:6f74 test: half left
inline bool test_half(Core& m) { return no_more_than(m, most_points(m) >> 1); }
// @6f:6f83 test: a quarter lost
inline bool test_quarter_lost(Core& m) { return no_more_than(m, most_points(m) - (most_points(m) >> 2)); }
// @6f:6f87 test: an eighth lost
inline bool test_eighth_lost(Core& m) { return no_more_than(m, most_points(m) - (most_points(m) >> 3)); }
// @6f:6f45 who has a trouble
inline bool who_has_trouble(Core& m) { return call(m, 0x6F45, 0x7E73); }
// @6f:6f57 who is wounded most
inline bool who_is_wounded(Core& m) { return call(m, 0x6F57, 0x7E73); }
// @6f:6f5a who is wounded, half
inline bool who_is_wounded_2(Core& m) { if (m.cpu.p & pce::C) return m.done(10); return call(m, 0x6F5F, 0x7E73); }
// @6f:6f62 who is wounded, a quarter lost
inline bool who_is_wounded_3(Core& m) { if (m.cpu.p & pce::C) return m.done(10); return call(m, 0x6F67, 0x7E73); }
// @6f:6fb1 which enemy is wounded
inline bool which_enemy_is_wounded(Core& m) { return call(m, 0x6FB1, 0x7EA8); }

// ---------------------------------------------------------------- fights: messages of spells and items

// @6f:6608 loot: told
inline bool loot(Core& m) { m.push(m.cpu.a); return other_bank(m, 0x6609, 0x6C); }
// @6f:660f loot: message
inline bool loot_message(Core& m) { m.cpu.a = m.pop(); return call(m, 0x6610, 0x6CD7); }
// @6f:6ccb give points
inline bool give_points(Core& m) { return other_bank(m, 0x6CCB, 0x6B); }
// @6f:6cd2 message about the target
inline bool message_target(Core& m) { m.cpu.a = m.get(0x35B3); m.cpu.y = m.get(0x20AF); return m.jump(0x6CD7, 9); }
// @6f:6cd5 this message about the target
inline bool message_target_this(Core& m) { m.cpu.y = m.get(0x20AF); return m.jump(0x6CD7, 4); }
// @6f:6ea5 name the spell
inline bool name_spell(Core& m) { const int spell = m.get(0x35BC); m.cpu.a = std::uint8_t(spell == 0xFB ? 9 : spell); m.cpu.x = 2; return call(m, 0x6EB0, 0x5258, 18); }
// @6f:6eb3 name the caster
inline bool name_caster(Core& m) { m.cpu.y = m.get(0x20AE); return message(m, 0x6EB7, 0x2E); }
// @6f:6ebb name the item, or the spell
inline bool name_item_or_spell(Core& m) { if (!m.get(0x6E2D)) return m.jump(0x6EA5, 9); m.cpu.a = m.get(0x6AA6); m.cpu.x = 1; return call(m, 0x6EC5, 0x5258, 18); }
// @6f:6ec0 name the item
inline bool name_item(Core& m) { m.cpu.a = m.get(0x6AA6); m.cpu.x = 1; return call(m, 0x6EC5, 0x5258); }
// @6f:6ec8 name the user
inline bool name_user(Core& m) { m.cpu.y = m.get(0x6AA5); return message(m, 0x6ECD, 0x5D); }
// @6f:6ed1 spell begins
inline bool spell_begins(Core& m) { return call(m, 0x6ED1, 0x7EFB); }
// @6f:6ed4 spell begins: name
inline bool spell_name(Core& m) { return short_call(m, 0x6ED4, 0x6EA5); }
// @6f:6ed6 spell begins: wait
inline bool spell_wait(Core& m) { return m.jump(0x7F10, 4); }
// A name for the next message: x says of what, a which.
// @68:5258 name for a message, first
inline bool first_name(Core& m) { m.put(0x20AC, 0); return m.jump(0x525A, 4); }
inline bool add_name(Core& m) {
    m.push(m.cpu.y); m.push(m.cpu.x); const int number = m.cpu.a, which = m.get(0x20AC); m.cpu.y = std::uint8_t(which);
    if (!which) { m.put(0x527A, 0); m.put(0x5281, 0xE2); }
    const int low = m.get(0x527A), high = m.get(0x5281); m.put(0x207E, low); m.put(0xEDDE + which, low); m.put(0x207F, high); m.put(0xEDE4 + which, high); m.add(0x20AC, 1);
    m.cpu.x = m.pop(); m.cpu.a = std::uint8_t(number); m.spend(95); return other_bank(m, 0x5261, 0x71);
}
// @68:525a name for a message
inline bool next_name(Core& m) { return add_name(m); }
// @68:5267 name for a message: where the next one goes
inline bool name_added(Core& m) { const int next = (m.get(0x207E) | m.get(0x207F) << 8) + 1; m.put(0x527A, next); m.put(0x5281, next >> 8); m.cpu.y = m.pop(); m.cpu.a = std::uint8_t(next >> 8); m.cpu.nz(m.cpu.y); return m.done(45); }
// @71:6472 name of what
inline bool name_of_what(Core& m) { m.cpu.x = std::uint8_t(m.cpu.x * 2); m.flag(pce::C, false); return m.jump(m.word(0x6478 + m.cpu.x), 15); }
// @71:6523 name is appended
inline bool name_appended(Core& m) { return m.jump(0x519B, 4); }

// ---------------------------------------------------------------- fights: what items and some spells do

// Everybody's face at the left shows the points anew.
inline bool panel_anew(Core& m, int slot) {
    m.cpu.x = std::uint8_t(slot); if (slot >= 5) { m.flag(pce::C, true); return m.done(14); }
    m.push(m.get(0x2073)); m.push(m.get(0x2074)); m.spend(20); return other_bank(m, 0x7E44, 0x6A);
}
// @6f:7e38 target's panel anew
inline bool target_panel(Core& m) { return panel_anew(m, m.get(0x20AF)); }
// @6f:7e3a panel anew
inline bool this_panel(Core& m) { return panel_anew(m, m.cpu.x); }
// @6f:7e4a panel is new
inline bool panel_is_new(Core& m) { m.put(0x2074, m.pop()); m.cpu.a = m.pop(); m.put(0x2073, m.cpu.a); m.bits(0x2080, 2, true); return m.done(28); }
template <int Way> bool target_does(Core& m) { m.cpu.a = Way; return m.jump(0x7F62, 6); }
// @6f:7f4c target is hit
inline bool target_is_hit(Core& m) { return target_does<14>(m); }
// @6f:7f50 target does 12
inline bool target_12(Core& m) { return target_does<12>(m); }
// Somebody is called to help. It is made ready first (the engine has its numbers).
// @6f:765f summoned: what is done
inline bool summoned(Core& m) { return call(m, 0x765F, 0x6EA5); }
// @6f:7662 summoned: its script
inline bool summoned_script(Core& m) { m.cpu.a = 0x0B; m.cpu.x = 0x43; return other_bank(m, 0x7666, 0x6E); }
// @6f:766c summoned: its pictures
inline bool summoned_pictures(Core& m) { m.cpu.a = m.get(0x2640); return other_bank(m, 0x766F, 0x6E); }
// @6f:7675 summoned: a moment
inline bool summoned_marked(Core& m) { m.cpu.y = m.get(0x3225); m.put(0xE95C + m.cpu.y, 8); m.cpu.a = 2; return call(m, 0x767F, 0x7E66, 20); }
// @6f:7682 summoned: sound
inline bool summoned_sound(Core& m) { m.cpu.a = 0x17; return call(m, 0x7684, 0x4ACD); }
// @6f:7687 summoned: flash
inline bool summoned_flash(Core& m) { m.cpu.a = m.get(0x3225); m.put(0x20AF, m.cpu.a); return call(m, 0x768C, 0x7F50); }
// @6f:768f summoned: message
inline bool summoned_message(Core& m) { return call(m, 0x768F, 0x6CD2); }
// @6f:7692 summoned: the flash ends
inline bool summoned_flash_ends(Core& m) { return call(m, 0x7692, 0x7F10); }
// @6f:7695 summoned: the turn goes on
inline bool summoned_done(Core& m) { return m.jump(0x72F8, 4); }
// An enemy makes another one: the message, its script, its figure, and a flash of both.
// @6f:7c74 newcomer: message
inline bool newcomer(Core& m) { return call(m, 0x7C74, 0x6CD2); }
// @6f:7c77 newcomer: its script
inline bool newcomer_script(Core& m) { m.cpu.a = 0x43; return other_bank(m, 0x7C79, 0x6E); }
// @6f:7c7f newcomer: a moment
inline bool newcomer_waits(Core& m) { m.cpu.a = 2; return call(m, 0x7C81, 0x7E66); }
// @6f:7c84 newcomer: sound
inline bool newcomer_sound(Core& m) { m.cpu.a = 0x16; return call(m, 0x7C86, 0x4ACD); }
// @6f:7c89 newcomer: flash
inline bool newcomer_flash(Core& m) { return call(m, 0x7C89, 0x7F50); }
// @6f:7c8c newcomer: it is there
inline bool newcomer_is_there(Core& m) { m.cpu.a = 0x58; return call(m, 0x7C8E, 0x6CD5); }
// @6f:7c91 newcomer: the flash ends
inline bool newcomer_flash_ends(Core& m) { return call(m, 0x7C91, m.word(0x7C92)); }           // the Japanese version always waits, 7F10
// @6f:7c94 newcomer: the turn goes on
inline bool newcomer_done(Core& m) { return m.jump(0x72F8, 4); }
// @6f:7f97 effects end, unless button I is held
inline bool effects_end(Core& m) { m.result(m.get(0x2228) >> 1); m.flag(pce::C, m.get(0x2228) & 1); return m.get(0x2228) & 1 ? m.done(30) : call(m, 0x7F9B, 0x7F10, 30); }
// @6f:7f9e effects have ended
inline bool effects_ended(Core& m) { return m.done(7); }
// @6f:7f54 target does 11
inline bool target_11(Core& m) { return target_does<11>(m); }
// @6f:7f58 target does 10
inline bool target_10(Core& m) { return target_does<10>(m); }
// @6f:7f5c target does 9
inline bool target_9(Core& m) { return target_does<9>(m); }
// @6f:7f60 target does 8
inline bool target_8(Core& m) { return target_does<8>(m); }
// @6f:7f3d target explodes  ~5
inline bool target_explodes(Core& m) { m.cpu.a = 13; return short_call(m, 0x7F3F, 0x7F62); }
// @6f:7f41 target explodes, how long  ~1,6
inline bool target_explodes_long(Core& m) { m.put(0x2882 + m.cpu.x, m.get(0x7F42)); m.cpu.a = m.get(0x7F47); m.put(0x28CE + m.cpu.x, m.cpu.a); return m.done(22); }
// @6f:7d6c spend what it costs
inline bool spend_cost(Core& m) { m.cpu.a = m.get(0x35B2); m.put(0x35B2, 0); return m.jump(0x7D76, 14); }
// @6f:7d74 spend one point
inline bool spend_one(Core& m) { m.cpu.a = 1; return m.jump(0x7D76, 2); }
// @6f:6fb8 heal the target
inline bool heal_target(Core& m) {
    const int slot = m.get(0x20AF), most = m.get(0xEABB + slot) | m.get(0xEAC8 + slot) << 8; m.cpu.y = std::uint8_t(slot);
    int points = (m.get(0xE87F + slot) | m.get(0xE88C + slot) << 8) + m.word(0x35B8); const bool enough = points >= most; if (enough) points = most;
    m.put(0xE87F + slot, points); m.put(0xE88C + slot, points >> 8); m.cpu.a = std::uint8_t(points >> 8); m.flag(pce::C, enough); return m.done(90);
}

// @6f:71fe item heals
inline bool item_heals(Core& m) { return call(m, 0x71FE, 0x7E53); }
// @6f:7201 item heals: whom
inline bool item_heals_whom(Core& m) { return call(m, 0x7201, 0x6F57); }
// @6f:7204 item heals: or somebody less wounded
inline bool item_heals_less(Core& m) { if (m.cpu.p & pce::C) return m.jump(0x7220, 6); return call(m, 0x7206, 0x7E73); }
// @6f:7209 item heals: or somebody hardly wounded
inline bool item_heals_hardly(Core& m) { if (m.cpu.p & pce::C) return m.jump(0x7220, 10); return call(m, 0x720E, 0x7E73); }
// @6f:7211 item heals: nobody
inline bool item_heals_nobody(Core& m) { if (m.cpu.p & pce::C) return m.jump(0x7220, 10); return message(m, 0x7218, 0x5A); }
// @6f:721b item heals: nobody, stays
// @6f:759d item cures: nobody, stays
inline bool item_stays(Core& m) { m.put(0x6E2D, 0); return yes(m, true); }
inline void item_shows(Core& m, int effect) { m.add(0x6E2D, 1); m.cpu.a = std::uint8_t(effect); m.put(0x35BC, effect); m.spend(15); }
// @6f:7220 item heals: this one
inline bool item_heals_this(Core& m) { item_shows(m, 2); return m.jump(0x72DC, 4); }
template <int From> bool item_raises(Core& m) { m.cpu.y = m.get(0x6AA5); return other_bank(m, From, 0x6B); }
// @6f:722b item raises intelligence
inline bool item_raises_1(Core& m) { return item_raises<0x722E>(m); }
// @6f:7236 item raises attack
inline bool item_raises_2(Core& m) { return item_raises<0x7239>(m); }
// @6f:7241 item raises defense
inline bool item_raises_3(Core& m) { return item_raises<0x7244>(m); }
// @6f:724c item raises HP
inline bool item_raises_4(Core& m) { return item_raises<0x724F>(m); }
// @6f:7257 item raises agility
inline bool item_raises_5(Core& m) { return item_raises<0x725A>(m); }
// @6f:7262 item raises action points
inline bool item_raises_6(Core& m) { return item_raises<0x7265>(m); }
// @6f:7234 item raised intelligence
// @6f:723f item raised attack
// @6f:724a item raised defense
// @6f:7255 item raised HP
// @6f:7260 item raised agility
inline bool item_raised(Core& m) { return m.jump(0x726B, 4); }
// @6f:726b item raised something
inline bool item_raised_something(Core& m) { item_shows(m, 2); return call(m, 0x7273, 0x7E53); }
// @6f:7276 item raised something: name
inline bool item_raised_name(Core& m) { return call(m, 0x7276, 0x6EBB); }
// @6f:7279 item raised something: message
inline bool item_raised_message(Core& m) { return m.jump(0x72E4, 4); }
// @6f:727b item heals all
inline bool heals_all(Core& m) { m.add(0x6E2D, 1); return call(m, 0x727E, 0x6EBB); }
// @6f:7281 item heals all: sound
inline bool heals_all_sound(Core& m) { return sound(m, 0x7283, 8); }
// @6f:7286 item heals all: points
inline bool heals_all_points(Core& m) {
    for (int i = 0; i < 5; ++i) if (m.get(0xE80A + i) && !(m.get(0xE95C + i) & 0x80)) { m.put(0xE87F + i, m.get(0xEABB + i)); m.put(0xE88C + i, m.get(0xEAC8 + i)); }
    m.cpu.x = 5; return call(m, 0x72A3, 0x6CD2, 230);
}
// @6f:72a6 item heals all: glow
inline bool heals_all_glow(Core& m) { item_shows(m, 2); return call(m, 0x72AE, 0x7E8F); }
// @6f:72b1 item heals all: text
inline bool heals_all_text(Core& m) { return call(m, 0x72B4, 0x6CDF); }
// @6f:72b7 item heals all: wait
inline bool heals_all_wait(Core& m) { return call(m, 0x72B7, 0x7E8F); }
// @6f:72ba item heals all: over
inline bool heals_all_over(Core& m) { return m.jump(0x72F8, 9); }
// @6f:72bf each: glows
inline bool each_glows(Core& m) { m.put(0x20AF, m.cpu.y); return call(m, 0x72C1, 0x7F09); }
// @6f:72c4 each: panel
inline bool each_panel(Core& m) { m.cpu.x = m.get(0x20AF); return call(m, 0x72C6, 0x7E3A); }
// @6f:72cc each: wait
inline bool each_waits(Core& m) { m.put(0x20AF, m.cpu.y); return call(m, 0x72CE, 0x7F10); }
// @6f:72c9 each: done
// @6f:72d1 each: waited
// @6f:7504 spell on one: done
// @6f:750c spell on one: no effect
// @6f:7560 poison: done
// @6f:75d2 each cured
// @6f:777a each burnt
// @6f:7789 each exploded
inline bool target_in_y(Core& m) { m.cpu.y = m.get(0x20AF); m.cpu.nz(m.cpu.y); return m.done(11); }
// @6f:72d4 spell heals
inline bool spell_heals(Core& m) { return call(m, 0x72D4, 0x7E53); }
// @6f:72d7 spell heals: whom
inline bool spell_heals_whom(Core& m) { return call(m, 0x72D7, 0x6F57); }
inline bool heal_him(Core& m) { m.put(0x20AF, m.cpu.y); return call(m, 0x72DE, 0x6FB8); }
// @6f:72da spell heals: this one
inline bool spell_heals_this(Core& m) { if (!(m.cpu.p & pce::C)) return yes(m, true); return heal_him(m); }
// @6f:72dc healing
inline bool healing(Core& m) { return heal_him(m); }
// @6f:72e1 healing: name
inline bool healing_name(Core& m) { return call(m, 0x72E1, 0x6EBB); }
// @6f:72e4 healing: message
inline bool healing_message(Core& m) { return call(m, 0x72E4, 0x6CD2); }
// @6f:72e7 healing: sound
inline bool healing_sound(Core& m) { return sound(m, 0x72E9, 8); }
// @6f:72ec healing: panel
inline bool healing_panel(Core& m) { return call(m, 0x72EC, 0x7E38); }
// @6f:72ef healing: glow
inline bool healing_glow(Core& m) { return call(m, 0x72EF, 0x7F09); }
// @6f:72f2 healing: text
inline bool healing_text(Core& m) { return call(m, 0x72F2, 0x6CDF); }
// @6f:72f5 healing: wait
inline bool healing_wait(Core& m) { return call(m, 0x72F5, 0x7F10); }
// @6f:7300 action over: paid
inline bool action_paid(Core& m) { m.put(0x6E2D, 0); return yes(m, false, 14); }
// @6f:72f8 action over
inline bool action_over(Core& m) { if (m.get(0x6E2D)) return action_paid(m); return call(m, 0x72FD, 0x7D6C); }

// @6f:74f3 spell on one
inline bool spell_on_one(Core& m) { const int slot = m.get(0x20AF); m.cpu.x = std::uint8_t(slot); if (m.get(0xE95C + slot) & 4) { m.cpu.a = 0x49; return call(m, 0x7509, 0x6CD5, 20); } return call(m, 0x74FB, 0x750E, 18); }
// @6f:750e target sleeps
inline bool target_sleeps(Core& m) { const int slot = m.get(0x20AF); m.cpu.y = std::uint8_t(slot); m.put(0xE95C + slot, m.get(0xE95C + slot) | 0x20); m.put(0xE969 + slot, 2); m.result(2); return m.done(30); }
// @6f:74fe spell on one: it shows
inline bool spell_on_one_shows(Core& m) { return call(m, 0x74FE, 0x7F5C); }
// @6f:7501 spell on one: message
inline bool spell_on_one_message(Core& m) { return call(m, 0x7501, 0x6CD2); }
// @6f:751e spell on all enemies
inline bool spell_on_all(Core& m) { return call(m, 0x751E, 0x6ED1); }
// @6f:7521 spell on all enemies: sound
inline bool spell_on_all_sound(Core& m) { return sound(m, 0x7523, 0x1A); }
// @6f:7526 spell on all enemies: each
inline bool spell_on_all_each(Core& m) { return call(m, 0x7526, 0x7EC5); }
// @6f:7529 spell on all enemies: wait
inline bool spell_on_all_wait(Core& m) { return call(m, 0x752C, 0x7F10); }
// @6f:752f spell on all enemies: over
// @6f:7590 item cures: over
// @6f:75c4 spell cures all: over
// @6f:7768 item burns: over
inline bool goes_to_over(Core& m) { return m.jump(0x72F8, 4); }
// @6f:7532 poison: does it work
inline bool poison(Core& m) { m.put(0x20AF, m.cpu.y); return call(m, 0x7534, 0x6CA9); }
// @6f:7537 poison
inline bool poison_works(Core& m) {
    if (!(m.cpu.p & pce::C)) { m.cpu.a = 0x49; return call(m, 0x7565, 0x6CD5); }
    const int slot = m.get(0x20AF); int agility = (m.get(0xE899 + slot) | m.get(0xE8A6 + slot) << 8) - 5; if (agility < 0) agility = 0;
    m.put(0xE899 + slot, agility); m.put(0xE8A6 + slot, agility >> 8); m.put(0xE976 + slot, m.get(0xE976 + slot) | 4); m.cpu.y = std::uint8_t(slot); return call(m, 0x755A, 0x7F5C, 60);
}
// @6f:755d poison: message
inline bool poison_message(Core& m) { return call(m, 0x755D, 0x6CD2); }
// @6f:7568 poison: no effect
inline bool poison_no_effect(Core& m) { return target_in_y(m); }
// @6f:756a item cures
inline bool item_cures(Core& m) { item_shows(m, 0x15); return call(m, 0x7572, 0x6F45); }
// @6f:7575 item cures: whom
inline bool item_cures_whom(Core& m) {
    if (m.cpu.p & pce::C) { m.put(0x20AF, m.cpu.y); return call(m, 0x7579, 0x75A2); }
    if (!m.get(0x6E2D)) return yes(m, true); return message(m, 0x759A, 0x5B);
}
// @6f:75a2 cured
inline bool cured(Core& m) { const int slot = m.get(0x20AF); m.cpu.x = std::uint8_t(slot); m.cpu.a = std::uint8_t(m.get(0xE95C + slot) & 0x87); m.put(0xE95C + slot, m.cpu.a); m.put(0xE969 + slot, 0); m.cpu.nz(m.cpu.a); return m.done(28); }
// @6f:757c item cures: panel
inline bool item_cures_panel(Core& m) { return call(m, 0x757C, 0x7E38); }
// @6f:757f item cures: sound
inline bool item_cures_sound(Core& m) { return sound(m, 0x7581, 8); }
// @6f:7584 item cures: glow
inline bool item_cures_glow(Core& m) { return call(m, 0x7584, 0x7F09); }
// @6f:7587 item cures: name
inline bool item_cures_name(Core& m) { return call(m, 0x7587, 0x6EBB); }
// @6f:758a item cures: message
inline bool item_cures_message(Core& m) { return call(m, 0x758A, 0x6CD2); }
// @6f:758d item cures: wait
inline bool item_cures_wait(Core& m) { return call(m, 0x758D, 0x7F10); }
// @6f:75b0 spell cures all
inline bool cures_all(Core& m) { return call(m, 0x75B0, 0x6ED1); }
// @6f:75b3 spell cures all: sound
inline bool cures_all_sound(Core& m) { return sound(m, 0x75B5, 8); }
// @6f:75b8 spell cures all: each
inline bool cures_all_each(Core& m) { return call(m, 0x75B8, 0x7E8F); }
// @6f:75bb spell cures all: message
inline bool cures_all_message(Core& m) { return call(m, 0x75BE, 0x6CD2); }
// @6f:75c1 spell cures all: wait
inline bool cures_all_wait(Core& m) { return call(m, 0x75C1, 0x7F10); }
// @6f:75c7 each is cured
inline bool each_cured(Core& m) { m.put(0x20AF, m.cpu.y); return call(m, 0x75C9, 0x75A2); }
// @6f:75cc each is cured: panel
inline bool each_cured_panel(Core& m) { return call(m, 0x75CC, 0x7E38); }
// @6f:75cf each is cured: glow
inline bool each_cured_glow(Core& m) { return call(m, 0x75CF, 0x7F09); }
// @6f:7747 item burns
inline bool item_burns(Core& m) { m.add(0x6E2D, 1); m.put(0x7F42, 3); m.put(0x7F47, 3); m.spend(22); return sound(m, 0x7756, 0x1C); }
// @6f:7759 item burns: explosions
inline bool item_burns_explosions(Core& m) { return call(m, 0x7759, 0x7EC5); }
// @6f:775c item burns: name
inline bool item_burns_name(Core& m) { return call(m, 0x775F, 0x6EBB); }
// @6f:7762 item burns: wait
inline bool item_burns_wait(Core& m) { return call(m, 0x7762, 0x7F10); }
// @6f:7765 item burns: damage
inline bool item_burns_damage(Core& m) { return call(m, 0x7765, 0x7EC5); }
inline bool unless_away(Core& m, int from, int to) { const int slot = m.cpu.y; m.put(0x20AF, slot); m.cpu.a = m.get(0xE95C + slot); if (m.cpu.a & 4) return m.done(26); return call(m, from, to, 22); }
// @6f:776e each: is burnt
inline bool each_burnt(Core& m) { return unless_away(m, 0x7777, 0x7CC3); }
// @6f:777d each: explodes
inline bool each_explodes(Core& m) { return unless_away(m, 0x7786, 0x7F3D); }
// @6f:778e item puts to sleep
inline bool item_sleep(Core& m) { m.cpu.y = m.get(0x6AA5); return short_call(m, 0x7791, 0x77D8); }
// The first one beside whom an enemy stands. If that enemy has nowhere to go, nothing happens.
inline bool sleep_this(Core& m) { m.put(0x20AF, m.cpu.y); m.put(0x35B2, 8); return other_bank(m, 0x77A4, 0x70); }
// @6f:7793 item sleep: or beside another
inline bool item_sleep_other(Core& m) { if (m.cpu.p & pce::C) return sleep_this(m); return call(m, 0x7795, 0x7E73); }
// @6f:7798 item sleep: anybody
inline bool item_sleep_anybody(Core& m) { if (m.cpu.p & pce::C) return sleep_this(m); return message(m, 0x77D3, 0x5E); }
// @6f:77aa item sleep: away with it
inline bool item_sleep_away(Core& m) { if (m.cpu.p & pce::C) return message(m, 0x77D3, 0x5E); const int back = (m.pop() | m.pop() << 8) + 1; m.put(0x77CF, back); m.put(0x77D0, back >> 8); return call(m, 0x77B9, 0x7F5C, 50); }
// @6f:77bc item sleep: name
inline bool item_sleep_name(Core& m) { return call(m, 0x77BC, 0x6EC0); }
// @6f:77bf item sleep: wait
inline bool item_sleep_wait(Core& m) { return call(m, 0x77BF, 0x7F10); }
// @6f:77c2 item sleep: walks
inline bool item_sleep_walks(Core& m) { m.cpu.y = m.get(0x20AF); return call(m, 0x77C4, 0x6854); }
// @6f:77c7 item sleep: sleeps
inline bool item_sleep_sleeps(Core& m) { return call(m, 0x77C7, 0x750E); }
// @6f:77ca item sleep: message
inline bool item_sleep_message(Core& m) { return call(m, 0x77CA, 0x6CD2, 8); }
// @6f:77cd item sleep: over  ~2,3
inline bool item_sleep_over(Core& m) { m.flag(pce::C, false); return m.jump(m.word(0x77CF), 6); }
// @6f:77d6 item sleep: nobody
inline bool item_sleep_nobody(Core& m) { return yes(m, true); }
// @6f:77d8 test: an enemy beside
inline bool test_enemy_beside(Core& m) { const int slot = m.cpu.y; m.put(0x20AF, slot); m.push(m.get(0xE942 + slot)); m.put(0xE942 + slot, 0xFF); m.cpu.a = 1; m.spend(24); return call(m, 0x77E5, 0x68DA); }
// @6f:77e8 test: one that sleeps
inline bool test_can_sleep(Core& m) {
    const int slot = m.get(0x20AF); m.put(0xE942 + slot, m.pop()); m.cpu.x = std::uint8_t(slot);
    if ((m.cpu.p & pce::C) && m.get(0xE80A + m.cpu.y) < 0x5A) return yes(m, true, 30);
    m.cpu.y = std::uint8_t(slot); return yes(m, false, 30);
}
// @6f:68da is anybody beside
inline bool anybody_beside(Core& m) {
    const int steps = m.cpu.a, slot = m.cpu.y, wanted = m.get(0xE942 + slot); m.put(0x69C5, 0x40); m.put(0x69C6, 0x69); m.put(0x68B9, steps); m.put(0x68B8, slot);
    int x = m.get(0xE817 + slot), y = m.get(0xE824 + slot), wide = m.get(0xE983 + slot), high = m.get(0xE990 + slot), left = steps, found = -1;
    const auto touches = [&](int i) {
        const int who = m.get(0xE80A + i); if (!who || who == 0x7F || (m.get(0xE95C + i) & (steps >= 10 ? 0x84 : 0x80))) return false;
        const auto apart = [](int here, int there, int size_there, int size_here) { const int gap = here - there; return gap >= 0 ? gap >= size_there : -gap >= size_here; };
        return !apart(x, m.get(0xE817 + i), m.get(0xE983 + i), wide) && !apart(y, m.get(0xE824 + i), m.get(0xE990 + i), high);
    };
    do {                                                             // one square more on every side each time
        if (x) { --x; wide += 2; } else ++wide; if (y) { --y; high += 2; } else ++high; m.spend(100);
        if (wanted >= 5 && wanted < 13) { if (touches(wanted)) found = wanted; } else for (int i = 5; i < 13 && found < 0; ++i) if (i != slot && touches(i)) found = i;
        m.spend(400);
    } while (found < 0 && --left);
    m.put(0x5340, x); m.put(0x5356, y); m.put(0x5350, wide); m.put(0x5366, high); m.put(0x69D0, left);
    m.cpu.x = std::uint8_t(steps); m.cpu.y = std::uint8_t(found >= 0 ? found : wanted >= 5 && wanted < 13 ? wanted : 13); return yes(m, found >= 0);
}
// @6f:6ca9 does the spell work
inline bool spell_works(Core& m) { return other_bank(m, 0x6CA9, 0x6B); }
// @6f:6cb0 does the other spell work
inline bool other_spell_works(Core& m) { return other_bank(m, 0x6CB0, 0x6B); }
// @6f:6cb7 does the third spell work
inline bool third_spell_works(Core& m) { return other_bank(m, 0x6CB7, 0x6B); }
// @6f:6cbe take points
inline bool take_points(Core& m) { return other_bank(m, 0x6CBE, 0x6B); }
// @6f:6cc4 take points: any left?
inline bool points_after(Core& m) { m.result(m.get(0xE88C + m.cpu.y) | m.get(0xE87F + m.cpu.y)); return m.done(17); }
inline bool burn(Core& m) { return call(m, 0x7CCD, 0x7E53); }
// @6f:7cc3 fire
inline bool fire(Core& m) { if (m.get(0x6E2D)) return burn(m); return call(m, 0x7CC8, 0x6CA9); }
// @6f:7ccb fire: does it work
inline bool fire_works(Core& m) { return m.cpu.p & pce::C ? burn(m) : yes(m, false, 20); }
// @6f:7cd0 fire: message
inline bool fire_message(Core& m) { return message(m, 0x7CD2, 0x16); }
// @6f:7cd5 fire: points
inline bool fire_points(Core& m) { return call(m, 0x7CD5, 0x6CBE); }
// @6f:7cd8 fire: panel
inline bool fire_panel(Core& m) { return call(m, 0x7CD8, 0x7E38); }
// @6f:7cdb fire: target
inline bool fire_target(Core& m) { return call(m, 0x7CDB, 0x7F54); }
// @6f:7cde fire: text
inline bool fire_text(Core& m) { return call(m, 0x7CDE, 0x6CDF); }
// @6f:7ce1 fire: wait
inline bool fire_wait(Core& m) { return call(m, 0x7CE1, 0x7F10); }
// @6f:7ce4 fire: defeated?
inline bool fire_defeated(Core& m) { const int slot = m.get(0x20AF); m.cpu.x = std::uint8_t(slot); if (m.get(0xE87F + slot) | m.get(0xE88C + slot)) return yes(m, false, 30); return call(m, 0x7CEE, 0x7CFA, 22); }
// @6f:7cf1 fire: really defeated
inline bool fire_really(Core& m) { if (m.cpu.p & pce::C) return yes(m, false); return call(m, 0x7CF3, 0x7D89); }
// @6f:7cf6 fire: over
// @6f:7cf8 fire: did nothing
inline bool fire_over(Core& m) { return yes(m, false, 9); }
// @6f:7cfa does something save him
inline bool saved_by_item(Core& m) { m.cpu.a = m.get(0x20AF); return m.cpu.a >= 5 && yes(m, false, 18); }

// Something that raises a member's number for this fight, $ffff at most.
template <int Low, int High> void raise(Core& m) { const int slot = m.cpu.y; int value = (m.get(Low + slot) | m.get(High + slot) << 8) + m.word(0x35B8); if (value > 0xFFFF) value = 0xFFFF; m.put(Low + slot, value); m.put(High + slot, value >> 8); m.cpu.a = m.cpu.x = std::uint8_t(value >> 8); m.spend(55); }
// @6b:70b9 raise intelligence
inline bool raise_1(Core& m) { m.put(0x20AF, m.cpu.y); raise<0xE831, 0xE83E>(m); return m.done(12); }
// @6b:70cb raise attack
inline bool raise_2(Core& m) { m.put(0x20AF, m.cpu.y); raise<0xE84B, 0xE858>(m); return m.done(12); }
// @6b:70dd raise defense
inline bool raise_3(Core& m) { m.put(0x20AF, m.cpu.y); raise<0xE865, 0xE872>(m); return m.done(12); }
// @6b:70ef raise HP
inline bool raise_4(Core& m) { m.put(0x20AF, m.cpu.y); raise<0xEABB, 0xEAC8>(m); raise<0xE87F, 0xE88C>(m); return m.done(12); }
// @6b:7110 raise agility
inline bool raise_5(Core& m) { m.put(0x20AF, m.cpu.y); raise<0xE899, 0xE8A6>(m); return m.done(12); }
// @6b:7122 raise action points
inline bool raise_6(Core& m) { const int slot = m.cpu.y; m.put(0x20AF, slot); m.add(0xE8B3 + slot, m.get(0x35B8)); m.cpu.a = m.get(0xE8B3 + slot); return m.done(28); }

// ---------------------------------------------------------------- fights: something flies or glows (70:79c4)

// @70:79c4 effect: its scripts
inline bool effect_scripts(Core& m) { m.put(0x35BC, m.get(0x272C + m.cpu.x)); m.cpu.a = 0x0B; m.cpu.x = 0x28; return other_bank(m, 0x79CE, 0x6E); }
// @70:79d4 effect: run them
inline bool effect_run(Core& m) { m.cpu.a = m.get(0x2640); return other_bank(m, 0x79D7, 0x6E); }
// @70:79dd effect: its figure
inline bool effect_figure(Core& m) { m.cpu.a = 0x10; return call(m, 0x79DF, 0x4D52); }
// @70:79e2 effect: figure is made
inline bool effect_figure_made(Core& m) { return m.jump(0x79EA, 4); }
// What an effect looks like: a table of five bytes each. Its speed is five while button I is held.
// @70:7d17 effect: how it looks
inline bool effect_looks(Core& m) {
    const int effect = m.get(0x35BC); int at = 0; while (at < 0x6E && m.get(0x7D53 + at) != effect) at += 5;
    m.cpu.y = std::uint8_t(at); m.spend(unsigned(10 + 5 * at)); if (at >= 0x6E) return m.done(7);
    m.put(0x3230, m.get(0x7D54 + at)); const int me = now(m); m.cpu.x = std::uint8_t(me);
    for (int i = 0; i < 2; ++i) m.put(0x2010 + i, m.get(0x7D55 + at + i));
    m.put(0x2B2E + me, m.get(0x7D55 + at)); m.put(0x2B08 + me, m.get(0x7D56 + at)); m.put(0x2AE2 + me, 0); m.put(0x2ABC + me, 0);
    const int speed = m.get(at::buttons) & 1 ? 5 : m.get(0x7D57 + at); m.put(0x28F4 + me, speed); m.put(0x7BA5, -(speed >> 1)); m.put(0x7BB1, speed >> 2); return m.done(170);
}
// @70:79ea effect has its figure
inline bool effect_has_figure(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.put(at::task_figure + m.cpu.x, m.cpu.a); return call(m, 0x79EF, 0x7D17, 18); }
// @70:79fe effect: goes to somebody
inline bool effect_goes_on(Core& m) { m.cpu.x = std::uint8_t(now(m)); return call(m, 0x7A00, 0x7A1D, 16); }
// @70:79f2 effect: which way
inline bool effect_way(Core& m) { m.cpu.x = std::uint8_t(m.get(0x285C + m.cpu.x) * 2); m.cpu.a = m.cpu.x; return m.jump(m.word(0x79FA + m.cpu.x), 18); }
// @70:7a00 effect: on somebody
inline bool effect_on(Core& m) { return call(m, 0x7A00, 0x7A1D); }
// @70:7a1d figure on somebody
inline bool figure_on(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.cpu.y = m.get(0x2810 + m.cpu.x); beside_figure(m, 0, 0); beside_figure(m, 1, 0); return m.jump(0x4F66, 80); }
// @70:7a03 effect: wait
inline bool effect_waits(Core& m) { return rest(m, 0x7A03); }
// @70:7a1a effect: over
inline bool effect_over(Core& m) { return m.jump(0x4B56, 4); }
// @70:7224 fighter waits
inline bool fighter_waits(Core& m) { return rest(m, 0x7224); }

// ---------------------------------------------------------------- story commands (6E)

// @6e:668a figure of somebody
inline bool figure_of(Core& m) { if (m.get(0x2083) & 1) return false; return short_call(m, 0x668D, 0x6697); }
// @6e:668f figure of somebody: this one
inline bool figure_of_this(Core& m) { m.cpu.y = m.get(at::task_figure + m.cpu.x); m.cpu.nz(m.cpu.y); return m.done(12); }
// @6e:6ae2 command: load portrait
inline bool command_load_portrait(Core& m) { return other_bank(m, 0x6AE2, 0x69); }
// @6e:6aeb command: give portrait back
inline bool command_give_portrait(Core& m) { return other_bank(m, 0x6AEB, 0x69); }
// @6e:6ae8 command over, portrait is loaded
// @6e:6af1 command over, portrait was given back
// @6e:6e5f command over, earned
// @6e:7388 command over, equipped
inline bool story_over_1(Core& m) { return next_command(m, 1); }
// @6e:6bb4 command over, window as it was
// @6e:74ce command over, portrait closed
// @6e:74db command over, joined
// @6e:74e6 command over, left
// @6e:74f1 command over, joined first
// @6e:781c command over, sits out
// @6e:782b command over, tile
inline bool story_over_2(Core& m) { return next_command(m, 2); }
// @6e:7163 command over, faded
// @6e:7182 command over, camera
// @6e:6f2c command over, pause
inline bool story_over_3(Core& m) { return next_command(m, 3); }
// @6e:6b00 command: song
inline bool command_song(Core& m) {
    const int song = operand(m, 1); m.cpu.a = std::uint8_t(song); if (song == 0xFE) return m.jump(0x6B25, 20); if (song == 0xFF) return short_call(m, 0x6B14, 0x6B2E, 18);
    if (song == 0xFD) { m.cpu.a = m.get(0x3277); m.cpu.x = m.get(0x3278); return call(m, 0x6B1F, 0x6B36, 30); }
    m.cpu.x = std::uint8_t(song); return short_call(m, 0x6B0F, 0x6B36, 28);
}
// @6e:6ba2 command: window as it was
inline bool window_as_it_was(Core& m) { const int left = m.get(0x3121) - operand(m, 1); if (left <= 0) return next_command(m, 2); m.cpu.y = std::uint8_t(left - 1); return other_bank(m, 0x6BAE, 0x6C); }
// @6e:6e59 command: earn, shown
inline bool earn_shown(Core& m) { return other_bank(m, 0x6E59, 0x6A); }
// @6e:6f09 command: pause
inline bool command_pause(Core& m) { return call(m, 0x6F09, 0x66DC); }
// @6e:6f0c pause: how long
inline bool pause_how_long(Core& m) {
    int time = operand(m, 1); if (time & 0x80) { if (!(m.get(0x2088) & 1)) return call(m, 0x6F29, 0x670A, 20); time &= 0x7F; }
    m.put(0x272C + m.cpu.x, time); m.put(0x2752 + m.cpu.x, operand(m, 2)); m.cpu.y = 2; m.cpu.a = std::uint8_t(time); return call(m, 0x6F21, 0x54BF, 45);
}
// @6e:6f2f command: walk until
inline bool walk_until(Core& m) { m.put(0x6FD6, 0x18); return call(m, 0x6F34, 0x66DC); }
// @6e:6f37 walk until: who
inline bool walk_until_who(Core& m) { m.cpu.a = std::uint8_t(operand(m, 1)); return call(m, 0x6F39, 0x6697); }
// @6e:6f3c walk until: how far
inline bool walk_until_far(Core& m) {
    const int who = m.cpu.x, script = m.get(0x2097), way = operand(m, 2) ^ 0x40; m.put(0x279E + script, m.get(0x2940 + who)); m.put(0x272C + script, who); m.put(0x2752 + script, way);
    m.put(0x2000, way); m.put(0x2002, operand(m, 3)); m.put(0x2003, operand(m, 4)); m.put(0x27C4 + script, 5); m.cpu.x = std::uint8_t(script); m.cpu.y = 4; m.cpu.a = 5; return call(m, 0x6F63, 0x6FF0, 85);
}
// @6e:6f66 walk until: begins
inline bool walk_until_begins(Core& m) { if (!(m.cpu.p & pce::C)) m.cpu.a = 0; m.put(0x2778 + m.cpu.x, m.cpu.a); return m.jump(0x6FBD, 12); }
// @6e:6f6e command: walk at this speed
inline bool walk_at_speed(Core& m) { const int speed = 0x18 * m.get(0x3283); m.put(0x2000, speed >> 12); m.put(0x2001, m.get(0x3283)); m.put(0x6FD6, speed >> 12 ? 0xFF : speed >> 4); m.spend(260); return call(m, 0x6F94, 0x66DC); }
// @6e:7145 command: fade somebody
inline bool fade_somebody(Core& m) { return call(m, 0x7145, 0x66DC); }
// @6e:7148 fade somebody: whom
inline bool fade_whom(Core& m) { m.push(operand(m, 1)); m.cpu.y = 2; m.cpu.a = std::uint8_t(operand(m, 2)); return call(m, 0x714E, 0x668A, 25); }
// @6e:7151 fade somebody: begins
inline bool fade_somebody_begins(Core& m) { m.cpu.a = m.pop(); return other_bank(m, 0x7152, 0x69); }
// @6e:7158 fade somebody: wait
inline bool fade_somebody_waits(Core& m) { return rest(m, 0x7158); }
// @6e:715b fade somebody: is it done?
inline bool fade_somebody_done(Core& m) { if (!m.get(at::task_answer + m.cpu.x)) return rest(m, 0x7158); m.cpu.a = m.get(at::task_answer + m.cpu.x); return call(m, 0x7160, 0x670A); }
// Turning the camera when the place of the script is kept by another task (a step of the leader set it off).
// @6e:7166 command: turn camera, kept by another
inline bool camera_command(Core& m) { return call(m, 0x7166, 0x66DC); }
// @6e:7169 command: turn camera, which way
inline bool camera_which_way(Core& m) { m.cpu.x = std::uint8_t(operand(m, 1)); m.cpu.a = std::uint8_t(operand(m, 2)); m.cpu.y = 0x18; return other_bank(m, 0x7171, 0x6D); }
// @6d:61d4 camera gets a task
inline bool camera_task(Core& m) { m.push(m.cpu.a); m.push(m.cpu.x); m.push(m.cpu.y); return call(m, 0x61D7, 0x4B16); }
// @6d:61dd camera has its task
inline bool camera_has_task(Core& m) { const int x = m.cpu.x; m.put(0x2940 + x, m.pop()); m.put(0x28F4 + x, m.pop()); m.put(0x2A4A + x, m.pop()); return m.jump(0x4B61, 40); }
// @6e:7177 camera waits
inline bool camera_waits(Core& m) { return rest(m, 0x7177); }
// @6e:7185 command: speak
inline bool command_speak(Core& m) { m.bits(0x2081, 0x80, true); if (!(m.get(0x2088) & 1)) return next_command(m, 5); if (language::is_japanese()) { m.cpu.y = 2; m.result(operand(m, 2)); return m.jump(0x718E, 28); } return m.jump(0x7EF7, 18); }
// @6e:7ef7 speak: where on the disc
inline bool speak_where(Core& m) { return call(m, 0x7EF7, 0x7203); }
// @6e:7efa speak: disc
inline bool speak_disc(Core& m) { return other_bank(m, 0x7EFA, 0x6C); }
// @6e:7f00 speak: how long
inline bool speak_long(Core& m) { m.cpu.y = 2; m.result(operand(m, 2)); return m.jump(0x718E, 13); }
// @6e:718e speak: from the disc itself
inline bool speak_from_disc(Core& m) { if (m.cpu.p & pce::N) return false; return m.jump(0x71C4, 4); }
// @6e:7382 equip: does it
inline bool equips(Core& m) { return other_bank(m, 0x7382, 0x6A); }
// @6e:74d1 command: join
inline bool command_join(Core& m) { const int who = operand(m, 1); if (who & 0x80) { m.cpu.a = who & 0x7F; return other_bank(m, 0x74E0, 0x70); } m.cpu.a = std::uint8_t(who); return other_bank(m, 0x74D5, 0x70); }
// @6e:74e9 command: join first
inline bool command_join_first(Core& m) { m.cpu.a = std::uint8_t(operand(m, 1)); return other_bank(m, 0x74EB, 0x70); }
// @6e:74f4 command: somebody becomes another
inline bool command_change_record(Core& m) { m.cpu.a = std::uint8_t(operand(m, 1)); return short_call(m, 0x74F6, 0x7506); }
// @6e:74f8 becomes another: who, and whom
inline bool change_record_whom(Core& m) { m.cpu.y = m.cpu.a; m.cpu.x = 2; m.cpu.a = std::uint8_t(operand(m, 2)); return other_bank(m, 0x74FD, 0x70); }
// @6e:7503 command over, is another
inline bool change_record_over(Core& m) { return next_command(m, 3); }
// @6e:6ff0 how far to go still, in the direction given by $00
inline bool way_to_go(Core& m) {
    const int who = m.cpu.y = m.get(0x272C + m.cpu.x), way = m.get(0x2000), goal = m.word(0x2002);
    const bool down = way & 2, backwards = way & 4;
    const int place = down ? m.get(0x279E + who) | m.get(0x27C4 + who) << 8 : m.get(0x2752 + who) | m.get(0x2778 + who) << 8;
    const int left = backwards ? place - goal : goal - place; m.flag(pce::C, left >= 0); return m.done(50, left & 0xFF);
}
// @6e:7557 command over, shop's new list
inline bool shop_list_new(Core& m) { m.put(0x755E, 0); return next_command(m, 1); }
// @6e:77f1 command: sit out
inline bool command_sit_out(Core& m) { m.push(m.cpu.y); m.cpu.a = m.get(0x3280); return call(m, 0x77F5, 0x7620); }
// @6e:77f8 sit out, or come back
inline bool sit_out_or_back(Core& m) { m.cpu.y = m.pop(); const int what = m.get(m.word(0x2093) + m.cpu.y); m.result(what); return m.jump(what & 0x80 ? 0x780A : 0x77FD, 15); }
// @6e:781f command: tile under the leader
inline bool command_tile(Core& m) { m.put(0x7827, operand(m, 1)); return short_call(m, 0x7824, 0x782E); }
// @6e:782e tile under the leader
inline bool tile_under(Core& m) { const int first = m.get(0xE80A), i = !first || (first & 0x80) ? 1 : 0; m.cpu.a = m.cpu.x = std::uint8_t(m.get(0x2FEF + i)); return other_bank(m, 0x783B, 0x6D); }
// @6e:7841 tile under the leader: read it
inline bool tile_read(Core& m) { m.cpu.x = m.get(0x2062); m.cpu.y = m.get(0x2064); return call(m, 0x7845, 0x4E8E); }
// @6e:7826 tile's mark  ~1
inline bool tile_mark(Core& m) { m.cpu.a = std::uint8_t(m.cpu.a & m.get(0x7827)); return call(m, 0x7828, 0x6471); }
// @6e:7849 command: item list
inline bool command_item_list(Core& m) { return other_bank(m, 0x7849, 0x69); }
// @6e:784f item list: is there any
inline bool item_list_any(Core& m) { if (m.cpu.p & pce::C) { m.cpu.a = 0xFF; return call(m, 0x785E, 0x6471); } return call(m, 0x7851, 0x4B16); }
// @6e:7857 item list: script waits
inline bool item_list_waits(Core& m) { m.add(0x20A1, 1); return next_command(m, 1); }
// @6e:7861 item list: nothing
inline bool item_list_nothing(Core& m) { return next_command(m, 1); }
// @6e:7396 command: save for a film
inline bool save_for_film(Core& m) { m.push(m.cpu.y); return other_bank(m, 0x7397, 0x6B); }
// @6e:739d save for a film: write
inline bool save_for_film_write(Core& m) { return other_bank(m, 0x739D, 0x6B); }
// @6e:7c01 portrait closes
inline bool portrait_closes(Core& m) { m.cpu.a = m.get(0x20A4); return other_bank(m, 0x7C03, 0x69); }
// @6e:7c14 portrait closes: background
inline bool portrait_closes_background(Core& m) { return other_bank(m, 0x7C14, 0x6C); }
// @6e:7c1a portrait closes: figures
inline bool portrait_closes_figures(Core& m) { return call(m, 0x7C1A, 0x4A64); }
// @6e:7c1d portrait closes: window
inline bool portrait_closes_window(Core& m) { return call(m, 0x7C1D, 0x7C66); }
// @6e:74cb command: close portrait
inline bool command_close_portrait(Core& m) { return call(m, 0x74CB, 0x7C01); }

// ---------------------------------------------------------------- the save, written aside (6B:7801)

inline void name_of_save(Core& m, int letter) { m.put(0x533D, letter); m.put(0x20F8, 0x32); m.put(0x20F9, 0x53); m.put(0x20FA, 0x90); m.put(0x20FB, 0x34); m.put(0x20FE, 0); m.put(0x20FF, 0); m.spend(50); }
inline void own_save(Core& m) { name_of_save(m, 0x5A); m.put(0x20FA, 0x85); m.put(0x20FB, 0x20); m.put(0x20FC, 4); m.put(0x20FD, 0); m.cpu.a = 0; m.spend(40); }
// @6b:7824 save aside: write
inline bool save_aside(Core& m) { own_save(m); return card(m, 0x7826); }
// @6b:7801 save aside: read
inline bool read_aside(Core& m) { own_save(m); return card(m, 0x7803); }
// @6b:7809 save aside: which one was it
inline bool read_aside_which(Core& m) { const int error = m.cpu.a, which = m.get(0x2085); if (error == 0xFF) return yes(m, true, 18); if (!error && which < 5) { m.cpu.a = std::uint8_t(which); return yes(m, false, 30); } m.put(0x2085, 0); return yes(m, true, 30); }
// @6b:7842 name of a save
inline bool save_name(Core& m) { name_of_save(m, m.cpu.a + 0x31); m.cpu.a = 0x34; m.flag(pce::C, false); return m.done(12); }

// ---------------------------------------------------------------- the menu on the map (6A:60c3)

inline bool field_menu_rest(Core& m) { return rest(m, 0x60C5); }
// @6a:60c3 Select on the map
inline bool select_on_map(Core& m) { m.bits(0x2080, 0x10, true); return field_menu_rest(m); }
// @6a:60c8 Select on the map: held
inline bool select_held(Core& m) {
    if (m.get(at::pressed_this_pass) & 4) { if (!(m.get(0x2086) & 0x80)) return field_menu_rest(m); return other_bank(m, 0x60DA, 0x69); }
    return m.get(at::buttons) & 8 ? field_menu_rest(m) : m.jump(0x6148, 25);
}
// @6a:60e0 hidden menu: wait
inline bool hidden_menu_waits(Core& m) { return rest(m, 0x60E0); }
// @6a:60e3 hidden menu: over
inline bool hidden_menu_over(Core& m) { if (!answer_here(m)) return rest(m, 0x60E0); return m.jump(0x6033, 14); }
// @6a:60eb file menu
inline bool file_menu(Core& m) { m.bits(0x2080, 0x10, true); return sound(m, 0x60EF, 2); }
// @6a:60f2 file menu: window  ~4
inline bool file_menu_window(Core& m) { return call(m, 0x60F2, 0x6177); }
// @6a:60f5 file menu: choose  ~1
inline bool file_menu_choose(Core& m) { m.cpu.a = m.get(0x60F6); m.cpu.y = m.get(0x60F8); return call(m, 0x60F9, 0x4AAA); }
// @6a:60fc file menu: wait
inline bool file_menu_waits(Core& m) { return rest(m, 0x60FC); }
// Where the colour of a line is written into the text: Confer, Save, Teleposta, and the code that ends the text before it.
inline int colour_of_confer() { return language::either(0x631C, 0x631A); }
inline int colour_of_save() { return language::either(0x632D, 0x6328); }
inline int colour_of_teleposta() { return language::either(0x6337, 0x6333); }
inline int before_teleposta() { return language::either(0x6333, 0x632F); }
// @6a:60ff file menu: chosen
inline bool file_menu_chosen(Core& m) {
    const int answer = answer_here(m); if (!answer) return rest(m, 0x60FC); m.put(0x60F6, answer); m.cpu.a = std::uint8_t(answer); if (answer & 0x80) return m.jump(0x6142, 20);
    const bool can = answer == 2 ? m.get(colour_of_confer()) == 1 : answer == 4 ? m.get(colour_of_teleposta()) == 0x81 : answer == 3 ? m.get(colour_of_save()) == 0x81 : true;   // the colour its line has
    m.spend(30); return can ? call(m, 0x6133, 0x4990) : sound(m, 0x6116, 6);
}
// @6a:6119 file menu: not that one
inline bool file_menu_not_that(Core& m) { return m.jump(0x60F5, 4); }
// @6a:6136 file menu: go there
inline bool file_menu_go(Core& m) { m.cpu.a = std::uint8_t(m.cpu.a - 1); return call(m, 0x6137, 0x4A76); }
// @6a:6142 file menu: windows close
inline bool file_menu_closes(Core& m) { return call(m, 0x6142, 0x4990); }
// @6a:6145 file menu: over
inline bool file_menu_over(Core& m) { return m.jump(0x627A, 4); }
// Is flag number a of row x set?
inline bool story_flag(Core& m, int row, int number) { m.cpu.x = std::uint8_t(row); m.cpu.a = std::uint8_t(number); here(m, kernel::flag_place_in_row); return m.cpu.a & m.get(0xECF4 + m.cpu.x); }
// @6a:6099 can one save here?
inline bool can_save(Core& m) { m.cpu.a = story_flag(m, 2, 0xAA) ? std::uint8_t(m.cpu.a & m.get(0xECF4 + m.cpu.x)) : 0; m.cpu.nz(m.cpu.a); return m.done(20); }
// @6a:6177 file menu: its lines
inline bool file_menu_lines(Core& m) {
    window_place(m, 8, 4, language::either(9, 7), 7); m.put(colour_of_confer(), m.get(0x323E) | m.get(0x323F) ? 1 : 4);
    const bool long_one = story_flag(m, 1, 0xCC); if (long_one) m.put(0x207A, 9); m.put(before_teleposta(), long_one ? 1 : 0);
    m.put(colour_of_teleposta(), story_flag(m, 2, 0x6C) ? 0x81 : 0x84); m.put(colour_of_save(), story_flag(m, 2, 0xAA) ? 0x84 : 0x81); m.spend(180); return call(m, 0x61CE, 0x4978);
}
// @6a:61d1 file menu: text
inline bool file_menu_text(Core& m) { return text(m, 0x61D1); }
// @6a:6148 Run on the map: scene
inline bool run_on_map(Core& m) { m.cpu.a = 7; m.cpu.x = 0x39; return other_bank(m, 0x614C, 0x6E); }
// @6a:6152 Run on the map: wait
inline bool run_waits(Core& m) { return rest(m, 0x6152); }
// @6a:6155 Run on the map: this place's scene
inline bool run_place(Core& m) { if (!answer_here(m)) return rest(m, 0x6152); m.cpu.a = m.get(0x2099); m.cpu.x = 0x39; return other_bank(m, 0x615E, 0x6E); }
// @6a:6164 Run on the map: wait again
inline bool run_waits_again(Core& m) { return rest(m, 0x6164); }
// @6a:6167 Run on the map: scripts of the room
inline bool run_room(Core& m) { if (!answer_here(m)) return rest(m, 0x6164); return other_bank(m, 0x616C, 0x6E); }
// @6a:6172 Run on the map: windows close
inline bool run_windows(Core& m) { return call(m, 0x6172, 0x49A0); }
// @6a:6175 Run on the map: over
// @6a:620a help was shown
inline bool run_over(Core& m) { return m.jump(0x6142, 4); }
// @6a:61d8 file menu: help
inline bool help(Core& m) {
    const int row = m.get(0x323F); const bool known = !row && !m.get(0x323E); m.spend(40); if (known) return m.jump(0x6142, 4);
    const bool other = row != 0xFF && (story_flag(m, row, m.get(0x323E)) || m.get(0x61F1)); return other ? other_bank(m, 0x61FC, 0x6C) : other_bank(m, 0x61F4, 0x6C);
}
// @6a:61fa help: begins
// @6a:6202 help: wait
inline bool help_waits(Core& m) { return rest(m, 0x6202); }
// @6a:6205 help: over
inline bool help_over(Core& m) { if (!answer_here(m)) return rest(m, 0x6202); return m.jump(0x6142, 14); }
// @6a:620d file menu: save
inline bool save_begins(Core& m) { return call(m, 0x620D, 0x70FB); }
// @6a:6210 save: stage
inline bool save_stage(Core& m) { return call(m, 0x6210, 0x49B1); }
// @6a:6213 save: list
inline bool save_opens_list(Core& m) { return call(m, 0x6213, 0x7BE3); }
// @6a:7be3 save list is a task
inline bool save_list_task(Core& m) { return call(m, 0x7BE3, 0x4B16); }
// @6a:7be9 save list will answer
inline bool save_list_answers(Core& m) { return m.jump(0x4B61, 4); }
// @6a:6216 save: wait
inline bool save_waits(Core& m) { return rest(m, 0x6216); }
// @6a:6219 save: panels close
inline bool save_panels(Core& m) { const int answer = answer_here(m); if (!answer) return rest(m, 0x6216); m.push(answer); m.cpu.a = std::uint8_t(answer); return other_bank(m, 0x621F, 0x6A); }
// @6a:6225 save: stage comes back
inline bool save_stage_back(Core& m) { return call(m, 0x6225, 0x4A2D); }
// @6a:6228 save: over
inline bool save_over(Core& m) { m.cpu.a = m.pop(); return m.jump(0x6142, 8); }
// @6a:72e9 number of the paper
inline bool paper_number(Core& m) { m.put(0x70FA, m.cpu.a); return m.done(12); }

// ---------------------------------------------------------------- the map (68:4deb)

inline void sixteenths(Core& m, int from, int to) { const int place = m.word(from) >> 4; m.put(to, place); m.cpu.a = std::uint8_t(place >> 8); }
inline int which_block(int x, int y) { return (x & 3) | (y & 3) << 2; }
// @68:4deb block of a place, x
inline bool block_x(Core& m) { sixteenths(m, 0x204C, 0x2050); m.flag(pce::C, m.get(0x204C) & 8); return m.done(50); }
// @68:4dfe block of a place, y
inline bool block_y(Core& m) { sixteenths(m, 0x204E, 0x2051); m.flag(pce::C, m.get(0x204E) & 8); return m.done(50); }
// @68:4e11 where the block is kept
inline bool block_kept(Core& m) { m.cpu.y = m.get(0x2051); m.cpu.a = std::uint8_t(which_block(m.get(0x2050), m.cpu.y)); m.put(0x4E25, m.get(0x2050) & 3); m.put(0x2052, m.cpu.a); return m.done(48); }
// @68:4e27 tile of a place
inline bool tile_place(Core& m) {
    const int x = m.word(0x204C), y = m.word(0x204E), block = which_block(x >> 4, y >> 4); m.put(0x2050, x >> 4); m.put(0x2051, y >> 4); m.put(0x4E25, x >> 4 & 3); m.put(0x2052, block);
    const int place = map_tile(m, x, y); m.word(0x204A, place); m.cpu.x = m.get(0x4E5E + (y & 15)); m.cpu.y = std::uint8_t(block); m.cpu.a = std::uint8_t(place >> 8); return m.done(230);
}
// @68:4e8e what the ground is like, counted from the camera; far away it is what the area says
inline bool ground_there(Core& m) {
    const auto close_by = [](int at) { return at >= 0xF8 || at < 0x28; };
    if (!close_by(m.cpu.x) || !close_by(m.cpu.y)) return m.done(30, m.get(0x2F5A));
    m.result(m.cpu.x); here(m, kernel::add_step<0x2046, 0x204C>); m.result(m.cpu.y); here(m, kernel::add_step<0x2048, 0x204E>); here(m, tile_place);
    m.cpu.mpr[6] = m.get(0x2042); return m.done(60, m.get(m.word(0x204A)));
}
// Sixteen blocks of the map are in memory. Is the one at $50/$51 where it belongs? If not, note it.
inline bool block_there(Core& m, bool look) {
    const int x = m.get(0x2050), y = m.get(0x2051), kept = which_block(x, y); m.put(0x4E25, x & 3); m.put(0x2052, kept); m.cpu.y = std::uint8_t(kept); m.spend(60);
    auto& column = m.ram(memory::in_code(0x69, std::uint32_t(0x620B + kept))); auto& row = m.ram(memory::in_code(0x69, std::uint32_t(0x621B + kept)));      // others call this, too
    if (look && row == y && column == x) { m.cpu.a = std::uint8_t(x); m.cpu.x = std::uint8_t(y); return yes(m, true, 30); }
    column = std::uint8_t(x | 0x80); row = std::uint8_t(y); m.cpu.x = m.cpu.a = std::uint8_t(y); return yes(m, false, 40);
}
// @69:645e is this block there?
inline bool is_block_there(Core& m) { return block_there(m, true); }
// @69:6474 this block is to be read
inline bool block_to_read(Core& m) { return block_there(m, false); }
// @68:4fb1 figure's place in the task
inline bool figure_in_task(Core& m) { m.cpu.x = m.pop(); const int figure = m.cpu.a; m.cpu.y = std::uint8_t(figure); m.put(at::task_figure + m.cpu.x, figure); m.put(0x2CA1 + figure, 0); m.put(0x2CC1 + figure, 0x8F); m.put(0x2D81 + figure, m.get(0x2BEC)); m.cpu.a = 0; m.cpu.nz(0); return m.done(45); }

// ---------------------------------------------------------------- figures that fade in or out (69:7174)

// Sixteen steps; each shows some more dots of every tile. The steps' masks are at $72a7.
// @69:7174 somebody fades
inline bool somebody_fades(Core& m) { m.push(m.cpu.a); m.push(m.cpu.y); return call(m, 0x7176, 0x4B16); }
// @69:717c somebody fades: who
inline bool somebody_fades_who(Core& m) { const int figure = m.pop(), me = m.cpu.x; m.put(0x272C + me, figure); m.cpu.y = std::uint8_t(figure); m.put(0x279E + me, m.get(0x2D81 + figure)); m.cpu.a = m.pop(); m.put(0x2752 + me, m.cpu.a); return m.jump(0x4B61, 40); }
inline bool fade_rests(Core& m, int step) { const int me = m.cpu.x; m.put(0x2778 + me, step); m.cpu.a = std::uint8_t(m.get(0x2752 + me) & 0x7F); return call(m, 0x71D4, 0x54BF, 25); }
// @69:71cb somebody fades: first step
inline bool fade_first(Core& m) { return fade_rests(m, 0); }
// @69:71d7 somebody fades: his pictures
inline bool fade_pictures(Core& m) {
    const int me = now(m), step = m.get(0x2778 + me) ^ (m.get(0x2752 + me) & 0x80 ? 15 : 0), set = m.get(0x279E + me); m.put(0x724F, m.get(0x72A7 + 2 * step)); m.put(0x7257, m.get(0x72A8 + 2 * step));
    m.cpu.x = std::uint8_t(me); m.cpu.y = std::uint8_t(set); m.cpu.a = m.get(0x2B98 + set); m.come_back_to(0x71DD); return m.jump(0x47FE, 80);
}
// Packed tiles, straight to the picture memory at `to`; `mask` lets only some dots through.
inline void show_packed_tiles(Core& m, int to, bool mask) {
    m.put(0x20F7, 0); m.video(0, 0); m.video_word(to); m.put(0x20F7, 2); m.video(0, 2);
    const int from = m.word(0x2010), count = m.word(from), start = from + 2; m.cpu.x = std::uint8_t(start); m.cpu.a = std::uint8_t(start >> 8); here(m, kernel::begin_unpacking);
    const bool two = count & 0x8000; if (two) { for (int i = 0; i < 256; ++i) m.put(0xE100 + i, 0); m.put(0x5666, 0xEF); m.put(0x5628, 0); m.spend(3000); }   // the second byte has a memory of its own
    const auto byte = [&](bool second) { here(m, [second](Core& c) { if (second) kernel::unpack_byte<0x5628, 0xE100>(c); else kernel::unpack_byte<0x5553, 0xE000>(c); }); return int(m.cpu.a); };
    int left = m.get(0x724F), right = m.get(0x7257);
    const auto next_bank = [&] { if (m.get(0x2032) >= 0xA0) { m.put(0x2032, m.get(0x2032) - 0x20); m.cpu.mpr[4] = std::uint8_t(m.cpu.mpr[4] + 1); m.cpu.mpr[5] = std::uint8_t(m.cpu.mpr[4] + 1); } };
    const auto some = [&](int words) {
        for (int i = 0; i < words; ++i) {
            const int low = byte(false), high = byte(two); m.video(1, mask ? low & left : low); m.video(2, mask ? high & right : high); m.spend(30);
            if (mask) { for (int k = 0; k < 3; ++k) { const int top = right >> 7 & 1, out = left >> 7 & 1; left = (left << 1 | top) & 0xFF; right = (right << 1 | out) & 0xFF; } m.spend(45); }
        }
        next_bank();
    };
    if (count & 0xFF) some(count & 0xFF); for (int i = 0; i < (count >> 8 & 0x7F); ++i) some(256);
    if (mask) { m.put(0x724F, left); m.put(0x7257, right); }
    m.put(0x2004, count); m.put(0x2005, 0); m.put(0x2001, 0); m.cpu.y = 0;
}
// @69:71dd somebody fades: shown
inline bool fade_shown(Core& m) {
    const int me = now(m), set = m.get(0x279E + me), low = m.get(0x2BED + set), high = m.get(0x2BFD + set), to = (((high << 8 | low) << 5) & 0xFFFF) | (m.cpu.p & pce::C ? 0x10 : 0); m.put(0x2BE9, to); m.put(0x2BEA, to >> 8);
    show_packed_tiles(m, to, true);
    const int figure = m.get(0x272C + me); m.bits(0x2CC1 + figure, 1, false); m.cpu.x = std::uint8_t(me); const int step = m.get(0x2778 + me) + 1; m.cpu.a = std::uint8_t(step); m.spend(120);
    return step < 16 ? fade_rests(m, step) : m.jump(0x4B6C, 4);
}

// ---------------------------------------------------------------- portraits (69:75bc)

// @69:75bc load a portrait
inline bool load_portrait(Core& m) { return short_call(m, 0x75BC, 0x75BF); }
// @69:7139 give a portrait back
inline bool give_portrait_back(Core& m) { const int left = m.get(0xEDFA + m.cpu.x) - 1; m.put(0xEDFA + m.cpu.x, left); if (left & 0xFF) return m.done(14); m.put(0xEDFD + m.cpu.x, 0xFF); m.cpu.a = m.get(0xEE00 + m.cpu.x); return call(m, 0x7146, 0x5777, 30); }
// @69:7149 give a portrait back: colours
inline bool give_portrait_colours(Core& m) { m.cpu.x = m.get(0xEDEA); m.result(m.get(0xEE03 + m.cpu.x)); if (!m.cpu.a) return m.done(20); return call(m, 0x7151, 0x58BA); }
// @69:7154 portrait was given back
inline bool portrait_given(Core& m) { return m.done(7); }
// @69:76cb give the picture back
inline bool give_picture_back(Core& m) { m.cpu.x = 0; return other_bank(m, 0x76CC, 0x69); }
// @69:7155 first tile of a portrait
inline bool portrait_tile(Core& m) { const int at = m.get(0xEE00 + m.cpu.x) << 4, value = at >> 8 | (m.get(0xEE03 + m.cpu.x) << 4 & 0xFF); m.put(0x2000, at); m.put(0x2001, value); m.cpu.a = std::uint8_t(value); return m.done(70); }

// ---------------------------------------------------------------- items used from the main menu (6C:7ad2)

enum : int { using_place = 0x7ACE, using_owner = 0x7ACF, using_item = 0x7AD0, using_whom = 0x7AD1 };

// @6a:756d items: window closes
inline bool items_close(Core& m) { m.cpu.a = 0x80; return call(m, 0x756F, 0x4990); }
// @6a:7572 items: over
inline bool items_over(Core& m) { return m.jump(0x4B6E, 4); }
// @6a:75aa items: whom, window closes
inline bool items_whom_close(Core& m) { return call(m, 0x75AA, 0x4990); }
// @6a:75ad items: whom
inline bool items_whom(Core& m) { if (m.cpu.p & pce::N) return items_close(m); return m.jump(0x75AF, 6); }
// @6a:75af items: on this one
inline bool items_on_this(Core& m) { const int place = (m.cpu.a - 1) & 0xFF; m.cpu.x = std::uint8_t(place); m.cpu.y = m.get(0x3226 + place); return m.jump(0x75B4, 15); }
// @6a:75b4 items: use it  ~1
inline bool items_use_it(Core& m) { m.cpu.a = m.get(0x75B5); return other_bank(m, 0x75B6, 0x6C); }
// @6a:75bc items: wait
inline bool items_wait(Core& m) { return rest(m, 0x75BC); }
// @6a:765c items: throw it away
inline bool items_throw(Core& m) { m.cpu.a = m.get(0x74F2); return other_bank(m, 0x765F, 0x6A); }
// @6a:7665 items: thrown away
inline bool items_thrown(Core& m) { return m.jump(0x756D, 4); }

// @6c:7ad2 use an item
inline bool use_item(Core& m) { m.put(using_whom, m.cpu.y); m.put(using_place, m.cpu.a); return call(m, 0x7AD8, 0x4B16); }
// @6c:7ade use an item: will answer
inline bool use_answers(Core& m) { return m.jump(0x4B61, 4); }
// @6c:7ae1 use an item: which
inline bool use_which(Core& m) { const int place = m.get(using_place); m.cpu.a = m.get(0xEA05 + place); m.put(using_item, m.cpu.a); m.put(using_owner, place >> 3); m.cpu.y = std::uint8_t(place >> 3); m.spend(45); return other_bank(m, 0x7AF5, 0x6B); }
// @6c:7afb use an item: sound
inline bool use_sound(Core& m) { return sound(m, 0x7AFD, 11); }
// @6c:7b00 use an item: told
inline bool use_told(Core& m) { return call(m, 0x7B00, 0x7DFB); }
inline bool answers(Core& m, int answer) { m.cpu.a = std::uint8_t(answer); return m.jump(0x4B6E, 8); }
// @6c:7b03 use an item: what it does
inline bool use_does(Core& m) {
    m.cpu.y = m.get(using_owner); const int kind = m.get(0x3246), what = m.get(0x3247); m.spend(35); if (kind != 3) return answers(m, 2);
    m.cpu.x = std::uint8_t((what >= 0xFE ? 8 : what) * 2); m.cpu.a = m.cpu.x; return m.jump(m.word(0x7B44 + m.cpu.x), 12);
}
// @6c:7b09 use an item: not outside
inline bool use_not_outside(Core& m) { return answers(m, 2); }
// @6c:7b0d use an item: is it one that lasts
inline bool use_lasts(Core& m) { m.cpu.x = m.get(using_place); m.cpu.a = m.get(0xEA05 + m.cpu.x); return call(m, 0x7B13, 0x7DDC); }
// @6c:7b16 use an item: it is gone
inline bool use_gone(Core& m) { mod_hooks::used(m.get(using_item), m.get(using_whom)); if (m.cpu.p & pce::C) { m.cpu.x = m.get(using_whom); m.put(0xEB3D + m.cpu.x, m.cpu.a | m.get(0xEB3D + m.cpu.x)); } m.cpu.a = m.get(using_place); m.spend(22); return other_bank(m, 0x7B24, 0x6A); }
// @6c:7b2a use an item: done
inline bool use_done(Core& m) { return answers(m, 1); }
// @6c:7b56 use: heal everybody
inline bool use_heal_all(Core& m) { return short_call(m, 0x7B56, 0x7B5B); }
// @6c:7b58 use: nothing more
// @6c:7d2a use: number was raised
// @6c:7d52 use: healed
inline bool use_nothing_more(Core& m) { return m.jump(0x7B0D, 4); }
// @6c:7b5b heal everybody
inline bool heal_all_outside(Core& m) { return short_call(m, 0x7B5B, 0x7BC4); }
// @6c:7b5d heal everybody: panels
inline bool heal_all_panels(Core& m) { return short_call(m, 0x7B5D, 0x7BB1); }
// @6c:7b5f heal everybody: sound
inline bool heal_all_sound(Core& m) { return sound(m, 0x7B61, 8); }
// @6c:7b64 heal everybody: text
inline bool heal_all_text(Core& m) { return text(m, 0x7B64); }
// @6c:7b67 heal everybody: told
// @6c:7b8d heal one: told
// @6c:7bad heal one fully: told
// @6c:7e1a use an item: was told
// @6c:7e25 name of the user was added
inline bool told(Core& m) { return m.done(12); }
// @6c:7b6b heal one
inline bool heal_one(Core& m) { m.push(m.cpu.a); m.cpu.x = m.get(using_whom); return short_call(m, 0x7B6F, 0x7BDE); }
// @6c:7b71 heal one: panels
inline bool heal_one_panels(Core& m) { return short_call(m, 0x7B71, 0x7BB1); }
// @6c:7b73 heal one: sound
inline bool heal_one_sound(Core& m) { return sound(m, 0x7B75, 8); }
// @6c:7b78 heal one: text
inline bool heal_one_text(Core& m) { m.put(0xEDBA, m.pop()); m.put(0xEDC3, 0); m.put(0xEDCC, 0); m.put(0xEDD5, m.get(0x7B83)); m.cpu.y = m.get(using_whom); m.spend(32); return text(m, 0x7B8A); }
// @6c:7b91 heal one fully
inline bool heal_one_fully(Core& m) { const int who = m.get(using_whom); m.put(0xE87F + who, m.get(0xEABB + who)); m.put(0xE88C + who, m.get(0xEAC8 + who)); m.cpu.x = std::uint8_t(who); m.spend(25); return short_call(m, 0x7BA0, 0x7BB1); }
// @6c:7ba2 heal one fully: sound
inline bool heal_one_fully_sound(Core& m) { return sound(m, 0x7BA4, 8); }
// @6c:7ba7 heal one fully: text
inline bool heal_one_fully_text(Core& m) { m.cpu.y = m.get(using_whom); return text(m, 0x7BAA); }
// @6c:7bb1 panels anew
inline bool panels_anew(Core& m) { m.push(m.get(0x2073)); m.push(m.get(0x2074)); m.spend(14); return other_bank(m, 0x7BB7, 0x6A); }
// @6c:7bbd panels are new
inline bool panels_are_new(Core& m) { m.put(0x2074, m.pop()); m.cpu.a = m.pop(); m.put(0x2073, m.cpu.a); return m.done(20); }
template <int From, int Raise> bool use_raises(Core& m) { m.cpu.y = m.get(using_whom); return short_call(m, From, Raise); }
template <int Text> bool use_raised(Core& m) { m.cpu.y = Text; return m.jump(0x7D1F, 6); }
// @6c:7c67 use: intelligence
inline bool use_1(Core& m) { return use_raises<0x7C6A, 0x7C71>(m); }
// @6c:7c6c use: intelligence was raised
inline bool used_1(Core& m) { return use_raised<9>(m); }
// @6c:7c84 use: attack
inline bool use_2(Core& m) { return use_raises<0x7C87, 0x7C8E>(m); }
// @6c:7c89 use: attack was raised
inline bool used_2(Core& m) { return use_raised<10>(m); }
// @6c:7ca1 use: defense
inline bool use_3(Core& m) { return use_raises<0x7CA4, 0x7CAB>(m); }
// @6c:7ca6 use: defense was raised
inline bool used_3(Core& m) { return use_raised<11>(m); }
// @6c:7cbe use: max HP
inline bool use_4(Core& m) { return use_raises<0x7CC1, 0x7CD9>(m); }
// @6c:7cc3 use: max HP, panel
inline bool used_4_panel(Core& m) { m.push(m.cpu.a); m.cpu.x = m.get(using_whom); return other_bank(m, 0x7CC7, 0x6A); }
// @6c:7ccd use: max HP, window
inline bool used_4_window(Core& m) { return other_bank(m, 0x7CCD, 0x6C); }
// @6c:7cd3 use: max HP was raised
inline bool used_4(Core& m) { m.cpu.a = m.pop(); return use_raised<12>(m); }
// @6c:7cec use: agility
inline bool use_5(Core& m) { return use_raises<0x7CEF, 0x7CF6>(m); }
// @6c:7cf1 use: agility was raised
inline bool used_5(Core& m) { return use_raised<13>(m); }
// @6c:7d09 use: action points
inline bool use_6(Core& m) { return use_raises<0x7D0C, 0x7D13>(m); }
// @6c:7d0e use: action points were raised
inline bool used_6(Core& m) { return use_raised<14>(m); }
// @6c:7d1f use: tell what was raised
inline bool use_tells(Core& m) { m.put(0xEDBA, m.cpu.a); for (const int at : {0xEDC3, 0xEDCC, 0xEDD5}) m.put(at, 0); m.push(m.cpu.y); m.cpu.a = m.pop(); m.spend(45); return other_bank(m, 0x7D24, language::either(0x6C, 0x70)); }
// What heals outside: five lines of item, points and what is done.
// @6c:7d3a use: something that heals
inline bool use_heals(Core& m) { int at = 0; while (at < 0x14 && m.get(0x7D5A + at) != m.get(using_item)) at += 4; m.cpu.x = std::uint8_t(at); m.spend(unsigned(20 + 6 * at)); if (at >= 0x14) return m.done(7); m.cpu.a = m.get(0x7D5B + at); return short_call(m, 0x7D50, 0x7D55); }
// @6c:7d55 use: that way
inline bool use_that_way(Core& m) { return m.jump(m.word(0x7D58 + m.cpu.x), 7); }
// @6c:7dfb tell who uses what
inline bool tells_who(Core& m) { m.put(0x7E1F, 0); m.cpu.a = 0; return call(m, 0x7DFF, 0x4972); }
inline void first_name_place(Core& m) { m.put(0x20AC, 1); m.cpu.y = 0; m.put(0x527A, 0); m.put(0x5281, 0xE2); m.put(0x207E, 0); m.put(0xEDDE, 0); m.put(0x207F, 0xE2); m.put(0xEDE4, 0xE2); m.spend(90); }
// @6c:7e02 tell who uses what: the user
inline bool tells_user(Core& m) { first_name_place(m); return short_call(m, 0x7E07, 0x7E1E); }
// @6c:7e09 tell who uses what: the item
inline bool tells_item(Core& m) { const int next = (m.get(0x207E) | m.get(0x207F) << 8) + 1; m.put(0x527A, next); m.put(0x5281, next >> 8); m.cpu.a = m.get(using_item); m.cpu.x = 1; m.spend(30); return call(m, 0x7E11, 0x525A); }
// @6c:7e14 tell who uses what: text
inline bool tells_text(Core& m) { m.cpu.y = m.get(using_owner); return text(m, 0x7E17); }
// @6c:7e1e name of the user
inline bool name_of_user(Core& m) { m.cpu.a = m.get(0x7E1F); return call(m, 0x7E22, 0x5173); }
// @68:5173 append this text
inline bool append_this(Core& m) { const int from = m.word(0x2101 + m.cpu.sp); m.word(0x203D, from); m.cpu.x = m.cpu.sp; m.put(0x207C, m.get(from + 2)); m.put(0x207D, m.get(from + 3)); m.cpu.y = 3; m.cpu.a = m.get(0x207D); return m.jump(0x519B, 50); }
inline void speech_place_of_window(Core& m) { const bool right = m.get(0x2080) & 0x20; window_place(m, right ? 10 : 1, 19, right ? 22 : 30, 9); }
// @68:4953 where the window for speech stands
inline bool place_speech_window(Core& m) { speech_place_of_window(m); m.cpu.x = m.get(0x2077); m.cpu.a = 9; return m.done(20); }
// @68:4972 open the window for speech
inline bool speech_window_opens(Core& m) { speech_place_of_window(m); return call(m, 0x4974, 0x4985, 20); }

// ---------------------------------------------------------------- names in texts (71:6495)

inline bool name_from(Core& m, int list, int number) { m.cpu.y = std::uint8_t(list >> 8); m.cpu.x = std::uint8_t(list); m.cpu.a = std::uint8_t(number); return call(m, 0x6520, 0x4582, 15); }
// @71:6495 name of a person
inline bool name_person(Core& m) { const int who = m.cpu.a; return who >= 0xFD ? name_from(m, 0x6595, who - 0xFD) : name_from(m, language::either(0x6BCF, 0x6D30), who >= 0x52 ? 0 : who); }
// @71:64dc name of an item
inline bool name_thing(Core& m) { return name_from(m, language::either(0x65C8, 0x65BD), m.cpu.a); }

// ---------------------------------------------------------------- escaping, and being defeated

// @6f:6b5b escape
inline bool escape(Core& m) { m.put(0x35B1, 0); if (m.get(0x2086) & 0x80) return message(m, 0x6B63, 4); m.put(0x20A4, 0); m.put(0x20A8, 0x30); m.cpu.a = 0x30; m.spend(20); return other_bank(m, 0x6B83, 0x6E); }
// @6f:6b89 escape: a scene instead?
inline bool escape_scene(Core& m) { if (!(m.cpu.p & pce::C)) return m.jump(0x6B9C, 4); return other_bank(m, 0x6B8B, 0x6E); }
// @6f:6b91 escape: wait for the scene
inline bool escape_scene_waits(Core& m) { return rest(m, 0x6B91); }
// The scenes of an area are a list: number, then where; 0 ends it.
inline bool look_up_scene(Core& m) { return call(m, 0x79B7, 0x475E); }
// @6e:79b5 scene of this number
inline bool scene_of_number(Core& m) { m.cpu.a = m.get(0x20A3); return look_up_scene(m); }
// @6e:79ba scene of this number: look for it
inline bool scene_look(Core& m) {
    m.put(0x20A3, m.cpu.a); const int list = m.word(0x20A2), wanted = m.get(0x20A8); int at = 0; while (at < 255 && m.get(list + at) && m.get(list + at) != wanted) at += 3;
    const int offset = (m.cpu.mpr[4] - m.get(0x2F49)) << 13 | (list & 0x1FFF);
    if (const auto other = mod_scripts::instead_of({m.bus.bytes->data(), m.bus.bytes->size()}, offset, wanted)) {
        m.cpu.mpr[4] = other->bank; m.cpu.mpr[5] = std::uint8_t(other->bank + 1); m.cpu.a = std::uint8_t(other->at); m.cpu.x = std::uint8_t(other->at >> 8); return yes(m, true);
    }
    m.spend(unsigned(20 + 9 * at)); m.cpu.y = std::uint8_t(at); if (at >= 255 || !m.get(list + at)) { m.cpu.a = 0; return yes(m, false); }
    m.cpu.y = std::uint8_t(at + 2); m.cpu.x = m.get(list + at + 1); m.cpu.a = m.get(list + at + 2); return call(m, 0x79D0, 0x475E, 25);
}
// @6e:79d3 scene was found
inline bool scene_found(Core& m) { std::swap(m.cpu.a, m.cpu.x); return yes(m, true); }
// @6e:79d8 scene of somebody
inline bool scene_of_somebody(Core& m) { const int who = m.get(0x20A4) * 2 & 0xFF; m.cpu.mpr[4] = m.get(0x20A7); m.cpu.mpr[5] = std::uint8_t(m.cpu.mpr[4] + 1); m.put(0x20A2, m.get(m.word(0x20A5) + who)); m.cpu.y = std::uint8_t(who + 1); m.cpu.a = m.get(m.word(0x20A5) + who + 1); m.spend(45); return look_up_scene(m); }
// @6f:7d89 somebody is defeated
inline bool is_defeated(Core& m) { const int slot = m.get(0x20AF); m.put(0x7DA8, slot && slot < 5 ? 0x19 : 0x18); m.put(0xE95C + slot, 0x80); m.cpu.y = std::uint8_t(slot); return call(m, 0x7DA1, 0x7E38, 45); }
// @6f:7da4 somebody is defeated: falls  ~4
inline bool defeated_falls(Core& m) { return call(m, 0x7DA4, 0x7F58); }
// @6f:7da7 somebody is defeated: text  ~1
inline bool defeated_text(Core& m) { m.cpu.a = m.get(0x7DA8); if (!m.cpu.a) return m.jump(0x7DAE, 6); return call(m, 0x7DAB, 0x6CD5); }
// @6f:7dae somebody is defeated: wait
inline bool defeated_waits(Core& m) { return call(m, 0x7DAE, 0x7F10); }

// table made by tools/make_entries.py
inline constexpr LiveRoutine story_live_table[] = {
    {"lines were told", 0x6F, 0x6613, {0x60,0x00,0x00,0x1A,0x08,0x00,0x00,0x22}, kernel::live<all_done>},
    {"points were given back", 0x6F, 0x6CD1, {0x60,0xAD,0xB3,0x35,0xA4,0xAF,0x82,0x20}, kernel::live<all_done>},
    {"spell's chance is known", 0x6F, 0x6CAF, {0x60,0x20,0x63,0x48,0x2C,0x65,0x6F,0x60}, kernel::live<all_done>},
    {"other spell's chance is known", 0x6F, 0x6CB6, {0x60,0x20,0x63,0x48,0x2C,0x95,0x6F,0x60}, kernel::live<all_done>},
    {"third spell's chance is known", 0x6F, 0x6CBD, {0x60,0x20,0x63,0x48,0x2C,0x87,0x70,0xB9}, kernel::live<all_done>},
    {"caster was named", 0x6F, 0x6EBA, {0x60,0xAD,0x2D,0x6E,0xF0,0xE5,0xAD,0xA6}, kernel::live<all_done>},
    {"item was named", 0x6F, 0x6ED0, {0x60,0x20,0xFB,0x7E,0x44,0xCF,0x4C,0x10}, kernel::live<all_done>},
    {"somebody with a trouble was looked for", 0x6F, 0x6F48, {0x2C,0x4C,0x6F,0x60,0xB9,0x5C,0xE9,0x89}, kernel::live<all_done>},
    {"wounded one was looked for", 0x6F, 0x6F6A, {0x2C,0x83,0x6F,0x60,0xA4,0xAE,0xA2,0x02}, kernel::live<all_done>},
    {"wounded enemy was looked for", 0x6F, 0x6FB4, {0x2C,0x74,0x6F,0x60,0xA4,0xAF,0xAD,0xB8}, kernel::live<all_done>},
    {"name was added", 0x68, 0x526A, {0x60,0xA4,0xAC,0xD0,0x0A,0xA9,0x00,0x8D}, kernel::live<all_done>},
    {"nothing more here", 0x68, 0x4FB0, {0x5B,0xFA,0x9D,0x8C,0x29,0xA8,0x62,0x99}, kernel::live<all_done>},
    {"portrait was loaded", 0x69, 0x75BE, {0x60,0x20,0xD3,0x76,0x44,0x25,0x20,0x6A}, kernel::live<all_done>},
    {"portrait was given back", 0x69, 0x76D2, {0x60,0x82,0x8E,0xEA,0xED,0xA9,0x7F,0x9D}, kernel::live<all_done>},
    {"menu's text is there", 0x6A, 0x61D4, {0x2C,0x11,0x63,0x60,0xAD,0x3E,0x32,0x0D}, kernel::live<all_done>},
    {"save was written", 0x6B, 0x782C, {0x60,0xA9,0x5A,0x44,0x14,0xA9,0x85,0x85}, kernel::live<all_done>},
    {"portrait is closed", 0x6E, 0x7C20, {0x60,0xA5,0xA4,0x20,0x57,0x48,0x2C,0x12}, kernel::live<all_done>},
    {"tile was read", 0x6E, 0x7848, {0x60,0x20,0x57,0x48,0x2C,0x50,0x79,0xB0}, kernel::live<all_done>},
    {"search members", 0x6F, 0x7E73, {0x20,0xDF,0x7E,0xC2,0xB9,0x0A,0xE8,0xF0}, kernel::live<search_members>},
    {"search members, next", 0x6F, 0x7E86, {0xB0,0x06,0xC8,0xC0,0x05,0x90,0xEA,0x18}, kernel::live<search_members_on>},
    {"all members", 0x6F, 0x7E8F, {0x20,0xDF,0x7E,0xC2,0xB9,0x0A,0xE8,0xF0}, kernel::live<all_members>},
    {"all members, next", 0x6F, 0x7EA2, {0xC8,0xC0,0x05,0x90,0xEC,0x60,0x20,0xDF}, kernel::live<all_members_on>},
    {"search enemies", 0x6F, 0x7EA8, {0x20,0xDF,0x7E,0xA0,0x05,0xB9,0x0A,0xE8}, kernel::live<search_enemies>},
    {"search enemies, next", 0x6F, 0x7EBC, {0xB0,0x06,0xC8,0xC0,0x0D,0x90,0xEA,0x18}, kernel::live<search_enemies_on>},
    {"all enemies", 0x6F, 0x7EC5, {0x20,0xDF,0x7E,0xA0,0x05,0xB9,0x0A,0xE8}, kernel::live<all_enemies>},
    {"all enemies, next", 0x6F, 0x7ED9, {0xC8,0xC0,0x0D,0x90,0xEC,0x60,0xBA,0xBD}, kernel::live<all_enemies_on>},
    {"ask the test", 0x6F, 0x7EF8, {0x4C,0x00,0x00,0x20,0x81,0x48,0x2C,0x58}, kernel::live<ask_test>, false, 1,2},
    {"test: a trouble", 0x6F, 0x6F4C, {0xB9,0x5C,0xE9,0x89,0x78,0xD0,0x02,0x18}, kernel::live<test_trouble>},
    {"test: actor, a quarter left", 0x6F, 0x6F6E, {0xA4,0xAE,0xA2,0x02,0x80,0x02,0xA2,0x01}, kernel::live<test_actor>},
    {"test: a quarter left", 0x6F, 0x6F70, {0xA2,0x02,0x80,0x02,0xA2,0x01,0x44,0x27}, kernel::live<test_quarter>},
    {"test: half left", 0x6F, 0x6F74, {0xA2,0x01,0x44,0x27,0xA5,0x00,0xD9,0x7F}, kernel::live<test_half>},
    {"test: a quarter lost", 0x6F, 0x6F83, {0xA2,0x02,0x80,0x02,0xA2,0x03,0x44,0x02}, kernel::live<test_quarter_lost>},
    {"test: an eighth lost", 0x6F, 0x6F87, {0xA2,0x03,0x44,0x02,0x80,0xEB,0x44,0x10}, kernel::live<test_eighth_lost>},
    {"who has a trouble", 0x6F, 0x6F45, {0x20,0x73,0x7E,0x2C,0x4C,0x6F,0x60,0xB9}, kernel::live<who_has_trouble>},
    {"who is wounded most", 0x6F, 0x6F57, {0x20,0x73,0x7E,0x2C,0x70,0x6F,0xB0,0x0E}, kernel::live<who_is_wounded>},
    {"who is wounded, half", 0x6F, 0x6F5A, {0x2C,0x70,0x6F,0xB0,0x0E,0x20,0x73,0x7E}, kernel::live<who_is_wounded_2>},
    {"who is wounded, a quarter lost", 0x6F, 0x6F62, {0x2C,0x74,0x6F,0xB0,0x06,0x20,0x73,0x7E}, kernel::live<who_is_wounded_3>},
    {"which enemy is wounded", 0x6F, 0x6FB1, {0x20,0xA8,0x7E,0x2C,0x74,0x6F,0x60,0xA4}, kernel::live<which_enemy_is_wounded>},
    {"loot: told", 0x6F, 0x6608, {0x48,0x20,0x69,0x48,0x2C,0xCB,0x66,0x68}, kernel::live<loot>},
    {"loot: message", 0x6F, 0x660F, {0x68,0x20,0xD7,0x6C,0x60,0x00,0x00,0x1A}, kernel::live<loot_message>},
    {"give points", 0x6F, 0x6CCB, {0x20,0x63,0x48,0x2C,0xA6,0x70,0x60,0xAD}, kernel::live<give_points>},
    {"message about the target", 0x6F, 0x6CD2, {0xAD,0xB3,0x35,0xA4,0xAF,0x82,0x20,0x87}, kernel::live<message_target>},
    {"this message about the target", 0x6F, 0x6CD5, {0xA4,0xAF,0x82,0x20,0x87,0x48,0x2C,0x80}, kernel::live<message_target_this>},
    {"name the spell", 0x6F, 0x6EA5, {0xAD,0xBC,0x35,0xC9,0xFB,0xD0,0x02,0xA9}, kernel::live<name_spell>},
    {"name the caster", 0x6F, 0x6EB3, {0xA4,0xAE,0xA9,0x2E,0x20,0xD7,0x6C,0x60}, kernel::live<name_caster>},
    {"name the item, or the spell", 0x6F, 0x6EBB, {0xAD,0x2D,0x6E,0xF0,0xE5,0xAD,0xA6,0x6A}, kernel::live<name_item_or_spell>},
    {"name the item", 0x6F, 0x6EC0, {0xAD,0xA6,0x6A,0xA2,0x01,0x20,0x58,0x52}, kernel::live<name_item>},
    {"name the user", 0x6F, 0x6EC8, {0xAC,0xA5,0x6A,0xA9,0x5D,0x20,0xD7,0x6C}, kernel::live<name_user>},
    {"spell begins", 0x6F, 0x6ED1, {0x20,0xFB,0x7E,0x44,0xCF,0x4C,0x10,0x7F}, kernel::live<spell_begins>},
    {"spell begins: name", 0x6F, 0x6ED4, {0x44,0xCF,0x4C,0x10,0x7F,0x20,0x23,0x6F}, kernel::live<spell_name>},
    {"spell begins: wait", 0x6F, 0x6ED6, {0x4C,0x10,0x7F,0x20,0x23,0x6F,0xE0,0x00}, kernel::live<spell_wait>},
    {"name for a message, first", 0x68, 0x5258, {0x64,0xAC,0x5A,0xDA,0x48,0x44,0x0C,0x68}, kernel::live<first_name>},
    {"name for a message", 0x68, 0x525A, {0x5A,0xDA,0x48,0x44,0x0C,0x68,0xFA,0x20}, kernel::live<next_name>},
    {"name for a message: where the next one goes", 0x68, 0x5267, {0x44,0x21,0x7A,0x60,0xA4,0xAC,0xD0,0x0A}, kernel::live<name_added>},
    {"name of what", 0x71, 0x6472, {0x22,0x0A,0x22,0x7C,0x78,0x64,0x32,0x65}, kernel::live<name_of_what>},
    {"name is appended", 0x71, 0x6523, {0x4C,0x9B,0x51,0x48,0x20,0x73,0x51,0x2C}, kernel::live<name_appended>},
    {"target's panel anew", 0x6F, 0x7E38, {0xA6,0xAF,0xE0,0x05,0xB0,0x14,0xA5,0x73}, kernel::live<target_panel>},
    {"panel anew", 0x6F, 0x7E3A, {0xE0,0x05,0xB0,0x14,0xA5,0x73,0x48,0xA5}, kernel::live<this_panel>},
    {"panel is new", 0x6F, 0x7E4A, {0x68,0x85,0x74,0x68,0x85,0x73,0x97,0x80}, kernel::live<panel_is_new>},
    {"target is hit", 0x6F, 0x7F4C, {0xA9,0x0E,0x80,0x12,0xA9,0x0C,0x80,0x0E}, kernel::live<target_is_hit>},
    {"target does 12", 0x6F, 0x7F50, {0xA9,0x0C,0x80,0x0E,0xA9,0x0B,0x80,0x0A}, kernel::live<target_12>},
    {"summoned: what is done", 0x6F, 0x765F, {0x20,0xA5,0x6E,0xA9,0x0B,0xA2,0x43,0x20}, kernel::live<summoned>},
    {"summoned: its script", 0x6F, 0x7662, {0xA9,0x0B,0xA2,0x43,0x20,0x75,0x48,0x2C}, kernel::live<summoned_script>},
    {"summoned: its pictures", 0x6F, 0x766C, {0xAD,0x40,0x26,0x20,0x75,0x48,0x2C,0x2A}, kernel::live<summoned_pictures>},
    {"summoned: a moment", 0x6F, 0x7675, {0xAC,0x25,0x32,0xA9,0x08,0x99,0x5C,0xE9}, kernel::live<summoned_marked>},
    {"summoned: sound", 0x6F, 0x7682, {0xA9,0x17,0x20,0xCD,0x4A,0xAD,0x25,0x32}, kernel::live<summoned_sound>},
    {"summoned: flash", 0x6F, 0x7687, {0xAD,0x25,0x32,0x85,0xAF,0x20,0x50,0x7F}, kernel::live<summoned_flash>},
    {"summoned: message", 0x6F, 0x768F, {0x20,0xD2,0x6C,0x20,0x10,0x7F,0x4C,0xF8}, kernel::live<summoned_message>},
    {"summoned: the flash ends", 0x6F, 0x7692, {0x20,0x10,0x7F,0x4C,0xF8,0x72,0x38,0x60}, kernel::live<summoned_flash_ends>},
    {"summoned: the turn goes on", 0x6F, 0x7695, {0x4C,0xF8,0x72,0x38,0x60,0xA4,0xAE,0xA6}, kernel::live<summoned_done>},
    {"newcomer: message", 0x6F, 0x7C74, {0x20,0xD2,0x6C,0xA9,0x43,0x20,0x75,0x48}, kernel::live<newcomer>},
    {"newcomer: its script", 0x6F, 0x7C77, {0xA9,0x43,0x20,0x75,0x48,0x2C,0x69,0x79}, kernel::live<newcomer_script>},
    {"newcomer: a moment", 0x6F, 0x7C7F, {0xA9,0x02,0x20,0x66,0x7E,0xA9,0x16,0x20}, kernel::live<newcomer_waits>},
    {"newcomer: sound", 0x6F, 0x7C84, {0xA9,0x16,0x20,0xCD,0x4A,0x20,0x50,0x7F}, kernel::live<newcomer_sound>},
    {"newcomer: flash", 0x6F, 0x7C89, {0x20,0x50,0x7F,0xA9,0x58,0x20,0xD5,0x6C}, kernel::live<newcomer_flash>},
    {"newcomer: it is there", 0x6F, 0x7C8C, {0xA9,0x58,0x20,0xD5,0x6C,0x20,0x97,0x7F}, kernel::live<newcomer_is_there>, false, -1, -1, 6},
    {"newcomer: the flash ends", 0x6F, 0x7C91, {0x20,0x97,0x7F,0x4C,0xF8,0x72,0x38,0x60}, kernel::live<newcomer_flash_ends>, false, 1},
    {"newcomer: the turn goes on", 0x6F, 0x7C94, {0x4C,0xF8,0x72,0x38,0x60,0xA9,0x1C,0x20}, kernel::live<newcomer_done>},
    {"effects end, unless button I is held", 0x6F, 0x7F97, {0x44,0xE7,0xB0,0x03,0x20,0x10,0x7F,0x60}, kernel::live<effects_end>},
    {"effects have ended", 0x6F, 0x7F9E, {0x60,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}, kernel::live<effects_ended>},
    {"target does 11", 0x6F, 0x7F54, {0xA9,0x0B,0x80,0x0A,0xA9,0x0A,0x80,0x06}, kernel::live<target_11>},
    {"target does 10", 0x6F, 0x7F58, {0xA9,0x0A,0x80,0x06,0xA9,0x09,0x80,0x02}, kernel::live<target_10>},
    {"target does 9", 0x6F, 0x7F5C, {0xA9,0x09,0x80,0x02,0xA9,0x08,0xA4,0xAF}, kernel::live<target_9>},
    {"target does 8", 0x6F, 0x7F60, {0xA9,0x08,0xA4,0xAF,0xBE,0x4A,0xEB,0x8D}, kernel::live<target_8>},
    {"target explodes", 0x6F, 0x7F3D, {0xA9,0x0D,0x44,0x21,0xA9,0x00,0x9D,0x82}, kernel::live<target_explodes>, false, 5},
    {"target explodes, how long", 0x6F, 0x7F41, {0xA9,0x00,0x9D,0x82,0x28,0xA9,0x00,0x9D}, kernel::live<target_explodes_long>, false, 1,6},
    {"spend what it costs", 0x6F, 0x7D6C, {0xAD,0xB2,0x35,0x9C,0xB2,0x35,0x80,0x02}, kernel::live<spend_cost>},
    {"spend one point", 0x6F, 0x7D74, {0xA9,0x01,0x49,0xFF,0x1A,0x18,0x6D,0xB1}, kernel::live<spend_one>},
    {"heal the target", 0x6F, 0x6FB8, {0xA4,0xAF,0xAD,0xB8,0x35,0x18,0x79,0x7F}, kernel::live<heal_target>},
    {"item heals", 0x6F, 0x71FE, {0x20,0x53,0x7E,0x20,0x57,0x6F,0xB0,0x1A}, kernel::live<item_heals>},
    {"item heals: whom", 0x6F, 0x7201, {0x20,0x57,0x6F,0xB0,0x1A,0x20,0x73,0x7E}, kernel::live<item_heals_whom>},
    {"item heals: or somebody less wounded", 0x6F, 0x7204, {0xB0,0x1A,0x20,0x73,0x7E,0x2C,0x83,0x6F}, kernel::live<item_heals_less>},
    {"item heals: or somebody hardly wounded", 0x6F, 0x7209, {0x2C,0x83,0x6F,0xB0,0x12,0x20,0x73,0x7E}, kernel::live<item_heals_hardly>},
    {"item heals: nobody", 0x6F, 0x7211, {0x2C,0x87,0x6F,0xB0,0x0A,0xA9,0x5A,0x20}, kernel::live<item_heals_nobody>},
    {"item heals: nobody, stays", 0x6F, 0x721B, {0x9C,0x2D,0x6E,0x38,0x60,0xEE,0x2D,0x6E}, kernel::live<item_stays>},
    {"item cures: nobody, stays", 0x6F, 0x759D, {0x9C,0x2D,0x6E,0x38,0x60,0xA6,0xAF,0xA9}, kernel::live<item_stays>},
    {"item heals: this one", 0x6F, 0x7220, {0xEE,0x2D,0x6E,0xA9,0x02,0x8D,0xBC,0x35}, kernel::live<item_heals_this>},
    {"item raises intelligence", 0x6F, 0x722B, {0xAC,0xA5,0x6A,0x20,0x63,0x48,0x2C,0xB9}, kernel::live<item_raises_1>},
    {"item raises attack", 0x6F, 0x7236, {0xAC,0xA5,0x6A,0x20,0x63,0x48,0x2C,0xCB}, kernel::live<item_raises_2>},
    {"item raises defense", 0x6F, 0x7241, {0xAC,0xA5,0x6A,0x20,0x63,0x48,0x2C,0xDD}, kernel::live<item_raises_3>},
    {"item raises HP", 0x6F, 0x724C, {0xAC,0xA5,0x6A,0x20,0x63,0x48,0x2C,0xEF}, kernel::live<item_raises_4>},
    {"item raises agility", 0x6F, 0x7257, {0xAC,0xA5,0x6A,0x20,0x63,0x48,0x2C,0x10}, kernel::live<item_raises_5>},
    {"item raises action points", 0x6F, 0x7262, {0xAC,0xA5,0x6A,0x20,0x63,0x48,0x2C,0x22}, kernel::live<item_raises_6>},
    {"item raised intelligence", 0x6F, 0x7234, {0x80,0x35,0xAC,0xA5,0x6A,0x20,0x63,0x48}, kernel::live<item_raised>},
    {"item raised attack", 0x6F, 0x723F, {0x80,0x2A,0xAC,0xA5,0x6A,0x20,0x63,0x48}, kernel::live<item_raised>},
    {"item raised defense", 0x6F, 0x724A, {0x80,0x1F,0xAC,0xA5,0x6A,0x20,0x63,0x48}, kernel::live<item_raised>},
    {"item raised HP", 0x6F, 0x7255, {0x80,0x14,0xAC,0xA5,0x6A,0x20,0x63,0x48}, kernel::live<item_raised>},
    {"item raised agility", 0x6F, 0x7260, {0x80,0x09,0xAC,0xA5,0x6A,0x20,0x63,0x48}, kernel::live<item_raised>},
    {"item raised something", 0x6F, 0x726B, {0xEE,0x2D,0x6E,0xA9,0x02,0x8D,0xBC,0x35}, kernel::live<item_raised_something>},
    {"item raised something: name", 0x6F, 0x7276, {0x20,0xBB,0x6E,0x80,0x69,0xEE,0x2D,0x6E}, kernel::live<item_raised_name>},
    {"item raised something: message", 0x6F, 0x7279, {0x80,0x69,0xEE,0x2D,0x6E,0x20,0xBB,0x6E}, kernel::live<item_raised_message>},
    {"item heals all", 0x6F, 0x727B, {0xEE,0x2D,0x6E,0x20,0xBB,0x6E,0xA9,0x08}, kernel::live<heals_all>},
    {"item heals all: sound", 0x6F, 0x7281, {0xA9,0x08,0x20,0xCD,0x4A,0x82,0xBD,0x0A}, kernel::live<heals_all_sound>},
    {"item heals all: points", 0x6F, 0x7286, {0x82,0xBD,0x0A,0xE8,0xF0,0x12,0xB3,0x80}, kernel::live<heals_all_points>},
    {"item heals all: glow", 0x6F, 0x72A6, {0xEE,0x2D,0x6E,0xA9,0x02,0x8D,0xBC,0x35}, kernel::live<heals_all_glow>},
    {"item heals all: text", 0x6F, 0x72B1, {0x2C,0xBF,0x72,0x20,0xDF,0x6C,0x20,0x8F}, kernel::live<heals_all_text>},
    {"item heals all: wait", 0x6F, 0x72B7, {0x20,0x8F,0x7E,0x2C,0xCC,0x72,0x80,0x39}, kernel::live<heals_all_wait>},
    {"item heals all: over", 0x6F, 0x72BA, {0x2C,0xCC,0x72,0x80,0x39,0x84,0xAF,0x20}, kernel::live<heals_all_over>},
    {"each: glows", 0x6F, 0x72BF, {0x84,0xAF,0x20,0x09,0x7F,0xA6,0xAF,0x20}, kernel::live<each_glows>},
    {"each: panel", 0x6F, 0x72C4, {0xA6,0xAF,0x20,0x3A,0x7E,0xA4,0xAF,0x60}, kernel::live<each_panel>},
    {"each: wait", 0x6F, 0x72CC, {0x84,0xAF,0x20,0x10,0x7F,0xA4,0xAF,0x60}, kernel::live<each_waits>},
    {"each: done", 0x6F, 0x72C9, {0xA4,0xAF,0x60,0x84,0xAF,0x20,0x10,0x7F}, kernel::live<target_in_y>},
    {"each: waited", 0x6F, 0x72D1, {0xA4,0xAF,0x60,0x20,0x53,0x7E,0x20,0x57}, kernel::live<target_in_y>},
    {"spell on one: done", 0x6F, 0x7504, {0xA4,0xAF,0x60,0xA9,0x49,0x20,0xD5,0x6C}, kernel::live<target_in_y>},
    {"spell on one: no effect", 0x6F, 0x750C, {0x80,0xF6,0xA4,0xAF,0xA9,0x20,0x19,0x5C}, kernel::live<target_in_y>},
    {"poison: done", 0x6F, 0x7560, {0xA4,0xAF,0x60,0xA9,0x49,0x20,0xD5,0x6C}, kernel::live<target_in_y>},
    {"each cured", 0x6F, 0x75D2, {0xA4,0xAF,0x60,0x20,0xD7,0x7D,0x90,0x63}, kernel::live<target_in_y>},
    {"each burnt", 0x6F, 0x777A, {0xA4,0xAF,0x60,0x84,0xAF,0xB9,0x5C,0xE9}, kernel::live<target_in_y>},
    {"each exploded", 0x6F, 0x7789, {0xA4,0xAF,0x60,0x38,0x60,0xAC,0xA5,0x6A}, kernel::live<target_in_y>},
    {"spell heals", 0x6F, 0x72D4, {0x20,0x53,0x7E,0x20,0x57,0x6F,0x90,0x29}, kernel::live<spell_heals>},
    {"spell heals: whom", 0x6F, 0x72D7, {0x20,0x57,0x6F,0x90,0x29,0x84,0xAF,0x20}, kernel::live<spell_heals_whom>},
    {"spell heals: this one", 0x6F, 0x72DA, {0x90,0x29,0x84,0xAF,0x20,0xB8,0x6F,0x20}, kernel::live<spell_heals_this>},
    {"healing", 0x6F, 0x72DC, {0x84,0xAF,0x20,0xB8,0x6F,0x20,0xBB,0x6E}, kernel::live<healing>},
    {"healing: name", 0x6F, 0x72E1, {0x20,0xBB,0x6E,0x20,0xD2,0x6C,0xA9,0x08}, kernel::live<healing_name>},
    {"healing: message", 0x6F, 0x72E4, {0x20,0xD2,0x6C,0xA9,0x08,0x20,0xCD,0x4A}, kernel::live<healing_message>},
    {"healing: sound", 0x6F, 0x72E7, {0xA9,0x08,0x20,0xCD,0x4A,0x20,0x38,0x7E}, kernel::live<healing_sound>},
    {"healing: panel", 0x6F, 0x72EC, {0x20,0x38,0x7E,0x20,0x09,0x7F,0x20,0xDF}, kernel::live<healing_panel>},
    {"healing: glow", 0x6F, 0x72EF, {0x20,0x09,0x7F,0x20,0xDF,0x6C,0x20,0x10}, kernel::live<healing_glow>},
    {"healing: text", 0x6F, 0x72F2, {0x20,0xDF,0x6C,0x20,0x10,0x7F,0xAD,0x2D}, kernel::live<healing_text>},
    {"healing: wait", 0x6F, 0x72F5, {0x20,0x10,0x7F,0xAD,0x2D,0x6E,0xD0,0x03}, kernel::live<healing_wait>},
    {"action over: paid", 0x6F, 0x7300, {0x9C,0x2D,0x6E,0x18,0x60,0x38,0x60,0x20}, kernel::live<action_paid>},
    {"action over", 0x6F, 0x72F8, {0xAD,0x2D,0x6E,0xD0,0x03,0x20,0x6C,0x7D}, kernel::live<action_over>},
    {"spell on one", 0x6F, 0x74F3, {0xA6,0xAF,0xB3,0x04,0x5C,0xE9,0xD0,0x0C}, kernel::live<spell_on_one>},
    {"target sleeps", 0x6F, 0x750E, {0xA4,0xAF,0xA9,0x20,0x19,0x5C,0xE9,0x99}, kernel::live<target_sleeps>},
    {"spell on one: it shows", 0x6F, 0x74FE, {0x20,0x5C,0x7F,0x20,0xD2,0x6C,0xA4,0xAF}, kernel::live<spell_on_one_shows>},
    {"spell on one: message", 0x6F, 0x7501, {0x20,0xD2,0x6C,0xA4,0xAF,0x60,0xA9,0x49}, kernel::live<spell_on_one_message>},
    {"spell on all enemies", 0x6F, 0x751E, {0x20,0xD1,0x6E,0xA9,0x1A,0x20,0xCD,0x4A}, kernel::live<spell_on_all>},
    {"spell on all enemies: sound", 0x6F, 0x7521, {0xA9,0x1A,0x20,0xCD,0x4A,0x20,0xC5,0x7E}, kernel::live<spell_on_all_sound>},
    {"spell on all enemies: each", 0x6F, 0x7526, {0x20,0xC5,0x7E,0x2C,0x32,0x75,0x20,0x10}, kernel::live<spell_on_all_each>},
    {"spell on all enemies: wait", 0x6F, 0x7529, {0x2C,0x32,0x75,0x20,0x10,0x7F,0x4C,0xF8}, kernel::live<spell_on_all_wait>},
    {"spell on all enemies: over", 0x6F, 0x752F, {0x4C,0xF8,0x72,0x84,0xAF,0x20,0xA9,0x6C}, kernel::live<goes_to_over>},
    {"item cures: over", 0x6F, 0x7590, {0x4C,0xF8,0x72,0xAD,0x2D,0x6E,0xF0,0x08}, kernel::live<goes_to_over>},
    {"spell cures all: over", 0x6F, 0x75C4, {0x4C,0xF8,0x72,0x84,0xAF,0x20,0xA2,0x75}, kernel::live<goes_to_over>},
    {"item burns: over", 0x6F, 0x7768, {0x2C,0x6E,0x77,0x4C,0xF8,0x72,0x84,0xAF}, kernel::live<goes_to_over>},
    {"poison: does it work", 0x6F, 0x7532, {0x84,0xAF,0x20,0xA9,0x6C,0x90,0x2A,0xA4}, kernel::live<poison>},
    {"poison", 0x6F, 0x7537, {0x90,0x2A,0xA4,0xAF,0xB9,0x99,0xE8,0x38}, kernel::live<poison_works>},
    {"poison: message", 0x6F, 0x755D, {0x20,0xD2,0x6C,0xA4,0xAF,0x60,0xA9,0x49}, kernel::live<poison_message>},
    {"poison: no effect", 0x6F, 0x7568, {0x80,0xF6,0xEE,0x2D,0x6E,0xA9,0x15,0x8D}, kernel::live<poison_no_effect>},
    {"item cures", 0x6F, 0x756A, {0xEE,0x2D,0x6E,0xA9,0x15,0x8D,0xBC,0x35}, kernel::live<item_cures>},
    {"item cures: whom", 0x6F, 0x7575, {0x90,0x1C,0x84,0xAF,0x20,0xA2,0x75,0x20}, kernel::live<item_cures_whom>},
    {"cured", 0x6F, 0x75A2, {0xA6,0xAF,0xA9,0x87,0x3D,0x5C,0xE9,0x9D}, kernel::live<cured>},
    {"item cures: panel", 0x6F, 0x757C, {0x20,0x38,0x7E,0xA9,0x08,0x20,0xCD,0x4A}, kernel::live<item_cures_panel>},
    {"item cures: sound", 0x6F, 0x757F, {0xA9,0x08,0x20,0xCD,0x4A,0x20,0x09,0x7F}, kernel::live<item_cures_sound>},
    {"item cures: glow", 0x6F, 0x7584, {0x20,0x09,0x7F,0x20,0xBB,0x6E,0x20,0xD2}, kernel::live<item_cures_glow>},
    {"item cures: name", 0x6F, 0x7587, {0x20,0xBB,0x6E,0x20,0xD2,0x6C,0x20,0x10}, kernel::live<item_cures_name>},
    {"item cures: message", 0x6F, 0x758A, {0x20,0xD2,0x6C,0x20,0x10,0x7F,0x4C,0xF8}, kernel::live<item_cures_message>},
    {"item cures: wait", 0x6F, 0x758D, {0x20,0x10,0x7F,0x4C,0xF8,0x72,0xAD,0x2D}, kernel::live<item_cures_wait>},
    {"spell cures all", 0x6F, 0x75B0, {0x20,0xD1,0x6E,0xA9,0x08,0x20,0xCD,0x4A}, kernel::live<cures_all>},
    {"spell cures all: sound", 0x6F, 0x75B3, {0xA9,0x08,0x20,0xCD,0x4A,0x20,0x8F,0x7E}, kernel::live<cures_all_sound>},
    {"spell cures all: each", 0x6F, 0x75B8, {0x20,0x8F,0x7E,0x2C,0xC7,0x75,0x20,0xD2}, kernel::live<cures_all_each>},
    {"spell cures all: message", 0x6F, 0x75BB, {0x2C,0xC7,0x75,0x20,0xD2,0x6C,0x20,0x10}, kernel::live<cures_all_message>},
    {"spell cures all: wait", 0x6F, 0x75C1, {0x20,0x10,0x7F,0x4C,0xF8,0x72,0x84,0xAF}, kernel::live<cures_all_wait>},
    {"each is cured", 0x6F, 0x75C7, {0x84,0xAF,0x20,0xA2,0x75,0x20,0x38,0x7E}, kernel::live<each_cured>},
    {"each is cured: panel", 0x6F, 0x75CC, {0x20,0x38,0x7E,0x20,0x09,0x7F,0xA4,0xAF}, kernel::live<each_cured_panel>},
    {"each is cured: glow", 0x6F, 0x75CF, {0x20,0x09,0x7F,0xA4,0xAF,0x60,0x20,0xD7}, kernel::live<each_cured_glow>},
    {"item burns", 0x6F, 0x7747, {0xEE,0x2D,0x6E,0xA9,0x03,0x8D,0x42,0x7F}, kernel::live<item_burns>},
    {"item burns: explosions", 0x6F, 0x7759, {0x20,0xC5,0x7E,0x2C,0x7D,0x77,0x20,0xBB}, kernel::live<item_burns_explosions>},
    {"item burns: name", 0x6F, 0x775C, {0x2C,0x7D,0x77,0x20,0xBB,0x6E,0x20,0x10}, kernel::live<item_burns_name>},
    {"item burns: wait", 0x6F, 0x7762, {0x20,0x10,0x7F,0x20,0xC5,0x7E,0x2C,0x6E}, kernel::live<item_burns_wait>},
    {"item burns: damage", 0x6F, 0x7765, {0x20,0xC5,0x7E,0x2C,0x6E,0x77,0x4C,0xF8}, kernel::live<item_burns_damage>},
    {"each: is burnt", 0x6F, 0x776E, {0x84,0xAF,0xB9,0x5C,0xE9,0x89,0x04,0xD0}, kernel::live<each_burnt>},
    {"each: explodes", 0x6F, 0x777D, {0x84,0xAF,0xB9,0x5C,0xE9,0x89,0x04,0xD0}, kernel::live<each_explodes>},
    {"item puts to sleep", 0x6F, 0x778E, {0xAC,0xA5,0x6A,0x44,0x45,0xB0,0x08,0x20}, kernel::live<item_sleep>},
    {"item sleep: or beside another", 0x6F, 0x7793, {0xB0,0x08,0x20,0x73,0x7E,0x2C,0xD8,0x77}, kernel::live<item_sleep_other>},
    {"item sleep: anybody", 0x6F, 0x7798, {0x2C,0xD8,0x77,0x90,0x34,0x84,0xAF,0xA9}, kernel::live<item_sleep_anybody>},
    {"item sleep: away with it", 0x6F, 0x77AA, {0xB0,0x25,0x68,0x18,0x69,0x01,0x8D,0xCF}, kernel::live<item_sleep_away>},
    {"item sleep: name", 0x6F, 0x77BC, {0x20,0xC0,0x6E,0x20,0x10,0x7F,0xA4,0xAF}, kernel::live<item_sleep_name>},
    {"item sleep: wait", 0x6F, 0x77BF, {0x20,0x10,0x7F,0xA4,0xAF,0x20,0x54,0x68}, kernel::live<item_sleep_wait>},
    {"item sleep: walks", 0x6F, 0x77C2, {0xA4,0xAF,0x20,0x54,0x68,0x20,0x0E,0x75}, kernel::live<item_sleep_walks>},
    {"item sleep: sleeps", 0x6F, 0x77C7, {0x20,0x0E,0x75,0x20,0xD2,0x6C,0x18,0x4C}, kernel::live<item_sleep_sleeps>},
    {"item sleep: message", 0x6F, 0x77CA, {0x20,0xD2,0x6C,0x18,0x4C,0x00,0x00,0xA9}, kernel::live<item_sleep_message>, false, -1, -1, 5},
    {"item sleep: over", 0x6F, 0x77CD, {0x18,0x4C,0x00,0x00,0xA9,0x5E,0x20,0xD7}, kernel::live<item_sleep_over>, false, 2,3},
    {"item sleep: nobody", 0x6F, 0x77D6, {0x38,0x60,0x84,0xAF,0xB9,0x42,0xE9,0x48}, kernel::live<item_sleep_nobody>},
    {"test: an enemy beside", 0x6F, 0x77D8, {0x84,0xAF,0xB9,0x42,0xE9,0x48,0xA9,0xFF}, kernel::live<test_enemy_beside>},
    {"test: one that sleeps", 0x6F, 0x77E8, {0x68,0xA6,0xAF,0x9D,0x42,0xE9,0x90,0x07}, kernel::live<test_can_sleep>},
    {"is anybody beside", 0x6F, 0x68DA, {0xA2,0x40,0x8E,0xC5,0x69,0xA2,0x69,0x8E}, kernel::live<anybody_beside>},
    {"does the spell work", 0x6F, 0x6CA9, {0x20,0x63,0x48,0x2C,0x35,0x6F,0x60,0x20}, kernel::live<spell_works>},
    {"does the other spell work", 0x6F, 0x6CB0, {0x20,0x63,0x48,0x2C,0x65,0x6F,0x60,0x20}, kernel::live<other_spell_works>},
    {"does the third spell work", 0x6F, 0x6CB7, {0x20,0x63,0x48,0x2C,0x95,0x6F,0x60,0x20}, kernel::live<third_spell_works>},
    {"take points", 0x6F, 0x6CBE, {0x20,0x63,0x48,0x2C,0x87,0x70,0xB9,0x8C}, kernel::live<take_points>},
    {"take points: any left?", 0x6F, 0x6CC4, {0xB9,0x8C,0xE8,0x19,0x7F,0xE8,0x60,0x20}, kernel::live<points_after>},
    {"fire", 0x6F, 0x7CC3, {0xAD,0x2D,0x6E,0xD0,0x05,0x20,0xA9,0x6C}, kernel::live<fire>},
    {"fire: does it work", 0x6F, 0x7CCB, {0x90,0x2B,0x20,0x53,0x7E,0xA9,0x16,0x20}, kernel::live<fire_works>},
    {"fire: message", 0x6F, 0x7CD0, {0xA9,0x16,0x20,0xD7,0x6C,0x20,0xBE,0x6C}, kernel::live<fire_message>},
    {"fire: points", 0x6F, 0x7CD5, {0x20,0xBE,0x6C,0x20,0x38,0x7E,0x20,0x54}, kernel::live<fire_points>},
    {"fire: panel", 0x6F, 0x7CD8, {0x20,0x38,0x7E,0x20,0x54,0x7F,0x20,0xDF}, kernel::live<fire_panel>},
    {"fire: target", 0x6F, 0x7CDB, {0x20,0x54,0x7F,0x20,0xDF,0x6C,0x20,0x10}, kernel::live<fire_target>},
    {"fire: text", 0x6F, 0x7CDE, {0x20,0xDF,0x6C,0x20,0x10,0x7F,0xA6,0xAF}, kernel::live<fire_text>},
    {"fire: wait", 0x6F, 0x7CE1, {0x20,0x10,0x7F,0xA6,0xAF,0xBD,0x7F,0xE8}, kernel::live<fire_wait>},
    {"fire: defeated?", 0x6F, 0x7CE4, {0xA6,0xAF,0xBD,0x7F,0xE8,0x1D,0x8C,0xE8}, kernel::live<fire_defeated>},
    {"fire: really defeated", 0x6F, 0x7CF1, {0xB0,0x03,0x20,0x89,0x7D,0x18,0x60,0x80}, kernel::live<fire_really>},
    {"fire: over", 0x6F, 0x7CF6, {0x18,0x60,0x80,0xFC,0xA5,0xAF,0xC9,0x05}, kernel::live<fire_over>},
    {"fire: did nothing", 0x6F, 0x7CF8, {0x80,0xFC,0xA5,0xAF,0xC9,0x05,0xB0,0x06}, kernel::live<fire_over>},
    {"does something save him", 0x6F, 0x7CFA, {0xA5,0xAF,0xC9,0x05,0xB0,0x06,0xA9,0x63}, kernel::live<saved_by_item>},
    {"raise intelligence", 0x6B, 0x70B9, {0x84,0xAF,0xB9,0x31,0xE8,0xBE,0x3E,0xE8}, kernel::live<raise_1>},
    {"raise attack", 0x6B, 0x70CB, {0x84,0xAF,0xB9,0x4B,0xE8,0xBE,0x58,0xE8}, kernel::live<raise_2>},
    {"raise defense", 0x6B, 0x70DD, {0x84,0xAF,0xB9,0x65,0xE8,0xBE,0x72,0xE8}, kernel::live<raise_3>},
    {"raise HP", 0x6B, 0x70EF, {0x84,0xAF,0xB9,0xBB,0xEA,0xBE,0xC8,0xEA}, kernel::live<raise_4>},
    {"raise agility", 0x6B, 0x7110, {0x84,0xAF,0xB9,0x99,0xE8,0xBE,0xA6,0xE8}, kernel::live<raise_5>},
    {"raise action points", 0x6B, 0x7122, {0x84,0xAF,0xB9,0xB3,0xE8,0x18,0x6D,0xB8}, kernel::live<raise_6>},
    {"effect: its scripts", 0x70, 0x79C4, {0xBD,0x2C,0x27,0x8D,0xBC,0x35,0xA9,0x0B}, kernel::live<effect_scripts>},
    {"effect: run them", 0x70, 0x79D4, {0xAD,0x40,0x26,0x20,0x75,0x48,0x2C,0x2A}, kernel::live<effect_run>},
    {"effect: its figure", 0x70, 0x79DD, {0xA9,0x10,0x20,0x52,0x4D,0x80,0x06,0x00}, kernel::live<effect_figure>},
    {"effect: figure is made", 0x70, 0x79E2, {0x80,0x06,0x00,0x81,0x00,0x00,0x00,0x00}, kernel::live<effect_figure_made>},
    {"effect: how it looks", 0x70, 0x7D17, {0xAD,0xBC,0x35,0xC2,0xD9,0x53,0x7D,0xF0}, kernel::live<effect_looks>},
    {"effect has its figure", 0x70, 0x79EA, {0xA6,0x2C,0x9D,0x8C,0x29,0x20,0x17,0x7D}, kernel::live<effect_has_figure>},
    {"effect: goes to somebody", 0x70, 0x79FE, {0xA6,0x2C,0x20,0x1D,0x7A,0x20,0xC4,0x54}, kernel::live<effect_goes_on>},
    {"effect: which way", 0x70, 0x79F2, {0xBD,0x5C,0x28,0x0A,0xAA,0x7C,0xFA,0x79}, kernel::live<effect_way>},
    {"effect: on somebody", 0x70, 0x7A00, {0x20,0x1D,0x7A,0x20,0xC4,0x54,0x20,0xC2}, kernel::live<effect_on>},
    {"figure on somebody", 0x70, 0x7A1D, {0xA6,0x2C,0xBC,0x10,0x28,0x62,0x20,0xB6}, kernel::live<figure_on>},
    {"effect: wait", 0x70, 0x7A03, {0x20,0xC4,0x54,0x20,0xC2,0x7C,0xDE,0xF4}, kernel::live<effect_waits>},
    {"effect: over", 0x70, 0x7A1A, {0x4C,0x56,0x4B,0xA6,0x2C,0xBC,0x10,0x28}, kernel::live<effect_over>},
    {"fighter waits", 0x70, 0x7224, {0x20,0xC4,0x54,0x4C,0xC2,0x7F,0x4C,0xC8}, kernel::live<fighter_waits>},
    {"figure of somebody", 0x6E, 0x668A, {0x8F,0x83,0x06,0x44,0x08,0xBC,0x8C,0x29}, kernel::live<figure_of>},
    {"figure of somebody: this one", 0x6E, 0x668F, {0xBC,0x8C,0x29,0x60,0x44,0x13,0xA8,0x60}, kernel::live<figure_of_this>},
    {"command: load portrait", 0x6E, 0x6AE2, {0x20,0x57,0x48,0x2C,0xBC,0x75,0x4C,0x63}, kernel::live<command_load_portrait>},
    {"command: give portrait back", 0x6E, 0x6AEB, {0x20,0x57,0x48,0x2C,0xCB,0x76,0x4C,0x63}, kernel::live<command_give_portrait>},
    {"command over, portrait is loaded", 0x6E, 0x6AE8, {0x4C,0x63,0x64,0x20,0x57,0x48,0x2C,0xCB}, kernel::live<story_over_1>},
    {"command over, portrait was given back", 0x6E, 0x6AF1, {0x4C,0x63,0x64,0xB1,0x93,0xAA,0xC8,0xB1}, kernel::live<story_over_1>},
    {"command over, earned", 0x6E, 0x6E5F, {0x4C,0x63,0x64,0x44,0x1B,0xB0,0x08,0xB1}, kernel::live<story_over_1>},
    {"command over, equipped", 0x6E, 0x7388, {0x4C,0x63,0x64,0x82,0xDD,0x26,0x32,0xD0}, kernel::live<story_over_1>},
    {"command over, window as it was", 0x6E, 0x6BB4, {0x4C,0x5D,0x64,0xB1,0x93,0x8D,0xCF,0x6B}, kernel::live<story_over_2>},
    {"command over, portrait closed", 0x6E, 0x74CE, {0x4C,0x5D,0x64,0xB1,0x93,0x30,0x09,0x20}, kernel::live<story_over_2>},
    {"command over, joined", 0x6E, 0x74DB, {0x4C,0x5D,0x64,0x29,0x7F,0x20,0x81,0x48}, kernel::live<story_over_2>},
    {"command over, left", 0x6E, 0x74E6, {0x4C,0x5D,0x64,0xB1,0x93,0x20,0x81,0x48}, kernel::live<story_over_2>},
    {"command over, joined first", 0x6E, 0x74F1, {0x4C,0x5D,0x64,0xB1,0x93,0x44,0x0E,0xAA}, kernel::live<story_over_2>},
    {"command over, sits out", 0x6E, 0x781C, {0x4C,0x5D,0x64,0xB1,0x93,0x8D,0x27,0x78}, kernel::live<story_over_2>},
    {"command over, tile", 0x6E, 0x782B, {0x4C,0x5D,0x64,0x82,0xAD,0x0A,0xE8,0xF0}, kernel::live<story_over_2>},
    {"command over, faded", 0x6E, 0x7163, {0x4C,0x57,0x64,0x20,0xDC,0x66,0xB1,0x93}, kernel::live<story_over_3>},
    {"command over, camera", 0x6E, 0x7182, {0x4C,0x57,0x64,0xF7,0x81,0x0F,0x88,0x76}, kernel::live<story_over_3>},
    {"command over, pause", 0x6E, 0x6F2C, {0x4C,0x57,0x64,0xA9,0x18,0x8D,0xD6,0x6F}, kernel::live<story_over_3>},
    {"command: song", 0x6E, 0x6B00, {0xB1,0x93,0xC9,0xFF,0xF0,0x0E,0xC9,0xFE}, kernel::live<command_song>},
    {"command: window as it was", 0x6E, 0x6BA2, {0xAD,0x21,0x31,0x38,0xF1,0x93,0x90,0x0A}, kernel::live<window_as_it_was>},
    {"command: earn, shown", 0x6E, 0x6E59, {0x20,0x5D,0x48,0x2C,0xB2,0x68,0x4C,0x63}, kernel::live<earn_shown>},
    {"command: pause", 0x6E, 0x6F09, {0x20,0xDC,0x66,0xB1,0x93,0x10,0x05,0x0F}, kernel::live<command_pause>},
    {"pause: how long", 0x6E, 0x6F0C, {0xB1,0x93,0x10,0x05,0x0F,0x88,0x16,0x29}, kernel::live<pause_how_long>},
    {"command: walk until", 0x6E, 0x6F2F, {0xA9,0x18,0x8D,0xD6,0x6F,0x20,0xDC,0x66}, kernel::live<walk_until>},
    {"walk until: who", 0x6E, 0x6F37, {0xB1,0x93,0x20,0x97,0x66,0xBD,0x40,0x29}, kernel::live<walk_until_who>},
    {"walk until: how far", 0x6E, 0x6F3C, {0xBD,0x40,0x29,0x02,0xA6,0x97,0x9D,0x9E}, kernel::live<walk_until_far>},
    {"walk until: begins", 0x6E, 0x6F66, {0xB0,0x01,0x62,0x9D,0x78,0x27,0x80,0x4F}, kernel::live<walk_until_begins>},
    {"command: walk at this speed", 0x6E, 0x6F6E, {0x5A,0xA9,0x18,0xAC,0x83,0x32,0x20,0xBB}, kernel::live<walk_at_speed>},
    {"command: fade somebody", 0x6E, 0x7145, {0x20,0xDC,0x66,0xB1,0x93,0x48,0xC8,0xB1}, kernel::live<fade_somebody>},
    {"fade somebody: whom", 0x6E, 0x7148, {0xB1,0x93,0x48,0xC8,0xB1,0x93,0x20,0x8A}, kernel::live<fade_whom>},
    {"fade somebody: begins", 0x6E, 0x7151, {0x68,0x20,0x57,0x48,0x2C,0x74,0x71,0x20}, kernel::live<fade_somebody_begins>},
    {"fade somebody: wait", 0x6E, 0x7158, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<fade_somebody_waits>},
    {"fade somebody: is it done?", 0x6E, 0x715B, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x0A,0x67}, kernel::live<fade_somebody_done>},
    {"command: turn camera, kept by another", 0x6E, 0x7166, {0x20,0xDC,0x66,0xB1,0x93,0xAA,0xC8,0xB1}, kernel::live<camera_command>},
    {"command: turn camera, which way", 0x6E, 0x7169, {0xB1,0x93,0xAA,0xC8,0xB1,0x93,0xA0,0x18}, kernel::live<camera_which_way>},
    {"camera gets a task", 0x6D, 0x61D4, {0x48,0xDA,0x5A,0x20,0x16,0x4B,0x2C,0xEC}, kernel::live<camera_task>},
    {"camera has its task", 0x6D, 0x61DD, {0x68,0x9D,0x40,0x29,0x68,0x9D,0xF4,0x28}, kernel::live<camera_has_task>},
    {"camera waits", 0x6E, 0x7177, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<camera_waits>},
    {"command: speak", 0x6E, 0x7185, {0xF7,0x81,0x0F,0x88,0x76,0x4C,0xF7,0x7E}, kernel::live<command_speak>},
    {"speak: where on the disc", 0x6E, 0x7EF7, {0x20,0x03,0x72,0x20,0x69,0x48,0x2C,0x50}, kernel::live<speak_where>},
    {"speak: disc", 0x6E, 0x7EFA, {0x20,0x69,0x48,0x2C,0x50,0x64,0xA0,0x02}, kernel::live<speak_disc>},
    {"speak: how long", 0x6E, 0x7F00, {0xA0,0x02,0xB1,0x93,0x4C,0x8E,0x71,0xFF}, kernel::live<speak_long>},
    {"speak: from the disc itself", 0x6E, 0x718E, {0x10,0x34,0xC8,0xB1,0x93,0x48,0x85,0xF8}, kernel::live<speak_from_disc>},
    {"equip: does it", 0x6E, 0x7382, {0x20,0x5D,0x48,0x2C,0xFD,0x68,0x4C,0x63}, kernel::live<equips>},
    {"command: join", 0x6E, 0x74D1, {0xB1,0x93,0x30,0x09,0x20,0x81,0x48,0x2C}, kernel::live<command_join>},
    {"command: join first", 0x6E, 0x74E9, {0xB1,0x93,0x20,0x81,0x48,0x2C,0xE2,0x61}, kernel::live<command_join_first>},
    {"command: becomes another", 0x6E, 0x74F4, {0xB1,0x93,0x44,0x0E,0xAA,0xC8,0xB1,0x93}, kernel::live<command_change_record>},
    {"becomes another: whom", 0x6E, 0x74F8, {0xAA,0xC8,0xB1,0x93,0x02,0x20,0x81,0x48}, kernel::live<change_record_whom>},
    {"command over, is another", 0x6E, 0x7503, {0x4C,0x57,0x64,0x82,0xDD,0xFD,0xE7,0xF0}, kernel::live<change_record_over>},
    {"how far to go still", 0x6E, 0x6FF0, {0xBC,0x2C,0x27,0x9F,0x00,0x1F,0xAF,0x00}, kernel::live<way_to_go>},
    {"command over, shop's new list", 0x6E, 0x7557, {0x9C,0x5E,0x75,0x4C,0x63,0x64,0xA2,0x00}, kernel::live<shop_list_new>, false, -1, -1, 6},
    {"command: sit out", 0x6E, 0x77F1, {0x5A,0xAD,0x80,0x32,0x20,0x20,0x76,0x7A}, kernel::live<command_sit_out>},
    {"sit out, or come back", 0x6E, 0x77F8, {0x7A,0xB1,0x93,0x30,0x0D,0xBD,0x0A,0xE8}, kernel::live<sit_out_or_back>},
    {"command: tile under the leader", 0x6E, 0x781F, {0xB1,0x93,0x8D,0x27,0x78,0x44,0x08,0x29}, kernel::live<command_tile>},
    {"tile under the leader", 0x6E, 0x782E, {0x82,0xAD,0x0A,0xE8,0xF0,0x02,0x10,0x01}, kernel::live<tile_under>},
    {"tile under the leader: read it", 0x6E, 0x7841, {0xA6,0x62,0xA4,0x64,0x20,0x8E,0x4E,0x60}, kernel::live<tile_read>},
    {"tile's mark", 0x6E, 0x7826, {0x29,0x02,0x20,0x71,0x64,0x4C,0x5D,0x64}, kernel::live<tile_mark>, false, 1},
    {"command: item list", 0x6E, 0x7849, {0x20,0x57,0x48,0x2C,0x50,0x79,0xB0,0x0B}, kernel::live<command_item_list>},
    {"item list: is there any", 0x6E, 0x784F, {0xB0,0x0B,0x20,0x16,0x4B,0x2C,0x63,0x78}, kernel::live<item_list_any>},
    {"item list: script waits", 0x6E, 0x7857, {0xE6,0xA1,0x4C,0x63,0x64,0xA9,0xFF,0x20}, kernel::live<item_list_waits>},
    {"item list: nothing", 0x6E, 0x7861, {0x80,0xF6,0x20,0x57,0x48,0x2C,0x13,0x79}, kernel::live<item_list_nothing>},
    {"command: save for a film", 0x6E, 0x7396, {0x5A,0x20,0x63,0x48,0x2C,0x9A,0x72,0x20}, kernel::live<save_for_film>},
    {"save for a film: write", 0x6E, 0x739D, {0x20,0x63,0x48,0x2C,0x24,0x78,0x7A,0xB1}, kernel::live<save_for_film_write>},
    {"portrait closes", 0x6E, 0x7C01, {0xA5,0xA4,0x20,0x57,0x48,0x2C,0x35,0x71}, kernel::live<portrait_closes>},
    {"portrait closes: background", 0x6E, 0x7C14, {0x20,0x69,0x48,0x2C,0xE9,0x78,0x20,0x64}, kernel::live<portrait_closes_background>},
    {"portrait closes: figures", 0x6E, 0x7C1A, {0x20,0x64,0x4A,0x20,0x66,0x7C,0x60,0xA5}, kernel::live<portrait_closes_figures>},
    {"portrait closes: window", 0x6E, 0x7C1D, {0x20,0x66,0x7C,0x60,0xA5,0xA4,0x20,0x57}, kernel::live<portrait_closes_window>},
    {"command: close portrait", 0x6E, 0x74CB, {0x20,0x01,0x7C,0x4C,0x5D,0x64,0xB1,0x93}, kernel::live<command_close_portrait>},
    {"save aside: write", 0x6B, 0x7824, {0x44,0x07,0x20,0x1E,0x3B,0x2C,0xF9,0x78}, kernel::live<save_aside>},
    {"save aside: read", 0x6B, 0x7801, {0x44,0x2A,0x20,0x1E,0x3B,0x2C,0x4E,0xE0}, kernel::live<read_aside>},
    {"save aside: which one was it", 0x6B, 0x7809, {0xC9,0xFF,0xF0,0x0C,0xC9,0x00,0xD0,0x06}, kernel::live<read_aside_which>},
    {"name of a save", 0x6B, 0x7842, {0x18,0x69,0x31,0x8D,0x3D,0x53,0xA9,0x32}, kernel::live<save_name>},
    {"Select on the map", 0x6A, 0x60C3, {0xC7,0x80,0x20,0xC4,0x54,0x93,0x04,0x34}, kernel::live<select_on_map>},
    {"Select on the map: held", 0x6A, 0x60C8, {0x93,0x04,0x34,0x26,0xD0,0x09,0x93,0x08}, kernel::live<select_held>},
    {"hidden menu: wait", 0x6A, 0x60E0, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<hidden_menu_waits>},
    {"hidden menu: over", 0x6A, 0x60E3, {0xBD,0x24,0x2A,0xF0,0xF8,0x4C,0x33,0x60}, kernel::live<hidden_menu_over>},
    {"file menu", 0x6A, 0x60EB, {0xC7,0x80,0xA9,0x02,0x20,0xCD,0x4A,0x20}, kernel::live<file_menu>},
    {"file menu: window", 0x6A, 0x60F2, {0x20,0x77,0x61,0xA9,0x01,0xA0,0x03,0x20}, kernel::live<file_menu_window>, false, 4},
    {"file menu: choose", 0x6A, 0x60F5, {0xA9,0x01,0xA0,0x03,0x20,0xAA,0x4A,0x20}, kernel::live<file_menu_choose>, false, 1},
    {"file menu: wait", 0x6A, 0x60FC, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<file_menu_waits>},
    {"file menu: chosen", 0x6A, 0x60FF, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0xF6,0x60}, kernel::live<file_menu_chosen>},
    {"file menu: not that one", 0x6A, 0x6119, {0x80,0xDA,0xC9,0x04,0xD0,0x09,0xAC,0x37}, kernel::live<file_menu_not_that>},
    {"file menu: go there", 0x6A, 0x6136, {0x3A,0x20,0x76,0x4A,0x48,0x61,0xD8,0x61}, kernel::live<file_menu_go>},
    {"file menu: windows close", 0x6A, 0x6142, {0x20,0x90,0x49,0x4C,0x7A,0x62,0xA9,0x07}, kernel::live<file_menu_closes>},
    {"file menu: over", 0x6A, 0x6145, {0x4C,0x7A,0x62,0xA9,0x07,0xA2,0x39,0x20}, kernel::live<file_menu_over>},
    {"can one save here?", 0x6A, 0x6099, {0xA2,0x02,0xA9,0xAA,0x20,0xDE,0x4A,0x3D}, kernel::live<can_save>},
    {"file menu: its lines", 0x6A, 0x6177, {0xA9,0x08,0x85,0x77,0xA9,0x04,0x85,0x78}, kernel::live<file_menu_lines>},
    {"file menu: text", 0x6A, 0x61D1, {0x20,0x0A,0x50,0x2C,0x11,0x63,0x60,0xAD}, kernel::live<file_menu_text>},
    {"Run on the map: scene", 0x6A, 0x6148, {0xA9,0x07,0xA2,0x39,0x20,0x75,0x48,0x2C}, kernel::live<run_on_map>},
    {"Run on the map: wait", 0x6A, 0x6152, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<run_waits>},
    {"Run on the map: this place's scene", 0x6A, 0x6155, {0xBD,0x24,0x2A,0xF0,0xF8,0xA5,0x99,0xA2}, kernel::live<run_place>},
    {"Run on the map: wait again", 0x6A, 0x6164, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<run_waits_again>},
    {"Run on the map: scripts of the room", 0x6A, 0x6167, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x75,0x48}, kernel::live<run_room>},
    {"Run on the map: windows close", 0x6A, 0x6172, {0x20,0xA0,0x49,0x80,0xCB,0xA9,0x08,0x85}, kernel::live<run_windows>},
    {"Run on the map: over", 0x6A, 0x6175, {0x80,0xCB,0xA9,0x08,0x85,0x77,0xA9,0x04}, kernel::live<run_over>},
    {"help was shown", 0x6A, 0x620A, {0x4C,0x42,0x61,0x20,0xFB,0x70,0x20,0xB1}, kernel::live<run_over>},
    {"file menu: help", 0x6A, 0x61D8, {0xAD,0x3E,0x32,0x0D,0x3F,0x32,0xF0,0x2A}, kernel::live<help>},
    {"help: begins", 0x6A, 0x61FA, {0x80,0x06,0x20,0x69,0x48,0x2C,0x21,0x72}, kernel::live<help_waits>},
    {"help: wait", 0x6A, 0x6202, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<help_waits>},
    {"help: over", 0x6A, 0x6205, {0xBD,0x24,0x2A,0xF0,0xF8,0x4C,0x42,0x61}, kernel::live<help_over>},
    {"file menu: save", 0x6A, 0x620D, {0x20,0xFB,0x70,0x20,0xB1,0x49,0x20,0xE3}, kernel::live<save_begins>},
    {"save: stage", 0x6A, 0x6210, {0x20,0xB1,0x49,0x20,0xE3,0x7B,0x20,0xC4}, kernel::live<save_stage>},
    {"save: list", 0x6A, 0x6213, {0x20,0xE3,0x7B,0x20,0xC4,0x54,0xBD,0x24}, kernel::live<save_opens_list>},
    {"save list is a task", 0x6A, 0x7BE3, {0x20,0x16,0x4B,0x2C,0xEC,0x7B,0x4C,0x61}, kernel::live<save_list_task>},
    {"save list will answer", 0x6A, 0x7BE9, {0x4C,0x61,0x4B,0x20,0x79,0x4B,0x93,0x03}, kernel::live<save_list_answers>},
    {"save: wait", 0x6A, 0x6216, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<save_waits>},
    {"save: panels close", 0x6A, 0x6219, {0xBD,0x24,0x2A,0xF0,0xF8,0x48,0x20,0x5D}, kernel::live<save_panels>},
    {"save: stage comes back", 0x6A, 0x6225, {0x20,0x2D,0x4A,0x68,0x4C,0x42,0x61,0x20}, kernel::live<save_stage_back>},
    {"save: over", 0x6A, 0x6228, {0x68,0x4C,0x42,0x61,0x20,0x57,0x48,0x2C}, kernel::live<save_over>},
    {"number of the paper", 0x6A, 0x72E9, {0x8D,0xFA,0x70,0x60,0xAD,0x45,0x73,0x60}, kernel::live<paper_number>},
    {"block of a place, x", 0x68, 0x4DEB, {0xA5,0x4C,0x85,0x50,0xA5,0x4D,0x4A,0x66}, kernel::live<block_x>},
    {"block of a place, y", 0x68, 0x4DFE, {0xA5,0x4E,0x85,0x51,0xA5,0x4F,0x4A,0x66}, kernel::live<block_y>},
    {"where the block is kept", 0x68, 0x4E11, {0xA5,0x50,0xA4,0x51,0x44,0x03,0x85,0x52}, kernel::live<block_kept>},
    {"what the ground is like", 0x68, 0x4E8E, {0xE0,0xF8,0xB0,0x04,0xE0,0x28,0xB0,0x1A}, kernel::live<ground_there>},
    {"tile of a place", 0x68, 0x4E27, {0x20,0xEB,0x4D,0x20,0xFE,0x4D,0x20,0x11}, kernel::live<tile_place>},
    {"is this block there?", 0x69, 0x645E, {0x20,0x11,0x4E,0xA4,0x52,0xA6,0x50,0xA5}, kernel::live<is_block_there>},
    {"this block is to be read", 0x69, 0x6474, {0x20,0x11,0x4E,0xA4,0x52,0xA5,0x50,0xA6}, kernel::live<block_to_read>},
    {"figure's place in the task", 0x68, 0x4FB1, {0xFA,0x9D,0x8C,0x29,0xA8,0x62,0x99,0xA1}, kernel::live<figure_in_task>},
    {"somebody fades", 0x69, 0x7174, {0x48,0x5A,0x20,0x16,0x4B,0x2C,0xCB,0x71}, kernel::live<somebody_fades>},
    {"somebody fades: who", 0x69, 0x717C, {0x68,0x9D,0x2C,0x27,0xA8,0xB9,0x81,0x2D}, kernel::live<somebody_fades_who>},
    {"somebody fades: first step", 0x69, 0x71CB, {0x62,0x9D,0x78,0x27,0xBD,0x52,0x27,0x29}, kernel::live<fade_first>},
    {"somebody fades: his pictures", 0x69, 0x71D7, {0x20,0x8B,0x72,0x20,0x8E,0x71,0x20,0x99}, kernel::live<fade_pictures>},
    {"somebody fades: shown", 0x69, 0x71DD, {0x20,0x99,0x71,0x20,0xF3,0x71,0x20,0xBD}, kernel::live<fade_shown>},
    {"load a portrait", 0x69, 0x75BC, {0x44,0x01,0x60,0x20,0xD3,0x76,0x44,0x25}, kernel::live<load_portrait>},
    {"give a portrait back", 0x69, 0x7139, {0xDE,0xFA,0xED,0xD0,0x16,0xA9,0xFF,0x9D}, kernel::live<give_portrait_back>},
    {"give a portrait back: colours", 0x69, 0x7149, {0xAE,0xEA,0xED,0xBD,0x03,0xEE,0xF0,0x03}, kernel::live<give_portrait_colours>},
    {"portrait was given back", 0x69, 0x7154, {0x60,0x64,0x00,0xBD,0x00,0xEE,0x4A,0x66}, kernel::live<portrait_given>},
    {"give the picture back", 0x69, 0x76CB, {0x82,0x20,0x57,0x48,0x2C,0x39,0x71,0x60}, kernel::live<give_picture_back>},
    {"first tile of a portrait", 0x69, 0x7155, {0x64,0x00,0xBD,0x00,0xEE,0x4A,0x66,0x00}, kernel::live<portrait_tile>},
    {"items: window closes", 0x6A, 0x756D, {0xA9,0x80,0x20,0x90,0x49,0x4C,0x6E,0x4B}, kernel::live<items_close>},
    {"items: over", 0x6A, 0x7572, {0x4C,0x6E,0x4B,0x7E,0x75,0xCE,0x75,0x37}, kernel::live<items_over>},
    {"items: whom, window closes", 0x6A, 0x75AA, {0x20,0x90,0x49,0x30,0xBE,0x3A,0xAA,0xBC}, kernel::live<items_whom_close>},
    {"items: whom", 0x6A, 0x75AD, {0x30,0xBE,0x3A,0xAA,0xBC,0x26,0x32,0xA9}, kernel::live<items_whom>},
    {"items: on this one", 0x6A, 0x75AF, {0x3A,0xAA,0xBC,0x26,0x32,0xA9,0x00,0x20}, kernel::live<items_on_this>, false, -1, -1, 6},
    {"items: use it", 0x6A, 0x75B4, {0xA9,0x00,0x20,0x69,0x48,0x2C,0xD2,0x7A}, kernel::live<items_use_it>, false, 1},
    {"items: wait", 0x6A, 0x75BC, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<items_wait>},
    {"items: throw it away", 0x6A, 0x765C, {0xAD,0xF2,0x74,0x20,0x5D,0x48,0x2C,0xD8}, kernel::live<items_throw>},
    {"items: thrown away", 0x6A, 0x7665, {0x4C,0x6D,0x75,0x20,0x63,0x48,0x2C,0xD0}, kernel::live<items_thrown>},
    {"use an item", 0x6C, 0x7AD2, {0x8C,0xD1,0x7A,0x8D,0xCE,0x7A,0x20,0x16}, kernel::live<use_item>},
    {"use an item: will answer", 0x6C, 0x7ADE, {0x4C,0x61,0x4B,0xAC,0xCE,0x7A,0xB9,0x05}, kernel::live<use_answers>},
    {"use an item: which", 0x6C, 0x7AE1, {0xAC,0xCE,0x7A,0xB9,0x05,0xEA,0x8D,0xD0}, kernel::live<use_which>},
    {"use an item: sound", 0x6C, 0x7AFB, {0xA9,0x0B,0x20,0xCD,0x4A,0x20,0xFB,0x7D}, kernel::live<use_sound>},
    {"use an item: told", 0x6C, 0x7B00, {0x20,0xFB,0x7D,0xAC,0xCF,0x7A,0x4C,0x2F}, kernel::live<use_told>},
    {"use an item: what it does", 0x6C, 0x7B03, {0xAC,0xCF,0x7A,0x4C,0x2F,0x7B,0xA9,0x02}, kernel::live<use_does>},
    {"use an item: not outside", 0x6C, 0x7B09, {0xA9,0x02,0x80,0x1F,0xAE,0xCE,0x7A,0xBD}, kernel::live<use_not_outside>},
    {"use an item: is it one that lasts", 0x6C, 0x7B0D, {0xAE,0xCE,0x7A,0xBD,0x05,0xEA,0x20,0xDC}, kernel::live<use_lasts>},
    {"use an item: it is gone", 0x6C, 0x7B16, {0x90,0x09,0xAE,0xD1,0x7A,0x1D,0x3D,0xEB}, kernel::live<use_gone>},
    {"use an item: done", 0x6C, 0x7B2A, {0xA9,0x01,0x4C,0x6E,0x4B,0xAD,0x46,0x32}, kernel::live<use_done>},
    {"use: heal everybody", 0x6C, 0x7B56, {0x44,0x03,0x4C,0x0D,0x7B,0x44,0x67,0x44}, kernel::live<use_heal_all>},
    {"use: nothing more", 0x6C, 0x7B58, {0x4C,0x0D,0x7B,0x44,0x67,0x44,0x52,0xA9}, kernel::live<use_nothing_more>},
    {"use: number was raised", 0x6C, 0x7D2A, {0x4C,0x0D,0x7B,0x8D,0xBA,0xED,0x9C,0xC3}, kernel::live<use_nothing_more>},
    {"use: healed", 0x6C, 0x7D52, {0x4C,0x0D,0x7B,0x7C,0x58,0x7D,0x6B,0x7B}, kernel::live<use_nothing_more>},
    {"heal everybody", 0x6C, 0x7B5B, {0x44,0x67,0x44,0x52,0xA9,0x08,0x20,0xCD}, kernel::live<heal_all_outside>},
    {"heal everybody: panels", 0x6C, 0x7B5D, {0x44,0x52,0xA9,0x08,0x20,0xCD,0x4A,0x20}, kernel::live<heal_all_panels>},
    {"heal everybody: sound", 0x6C, 0x7B5F, {0xA9,0x08,0x20,0xCD,0x4A,0x20,0x0A,0x50}, kernel::live<heal_all_sound>},
    {"heal everybody: text", 0x6C, 0x7B64, {0x20,0x0A,0x50,0x2C,0x3E,0x6F,0x60,0x48}, kernel::live<heal_all_text>},
    {"heal everybody: told", 0x6C, 0x7B67, {0x2C,0x3E,0x6F,0x60,0x48,0xAE,0xD1,0x7A}, kernel::live<told>},
    {"heal one: told", 0x6C, 0x7B8D, {0x2C,0x03,0x60,0x60,0xAE,0xD1,0x7A,0xBD}, kernel::live<told>},
    {"heal one fully: told", 0x6C, 0x7BAD, {0x2C,0x95,0x68,0x60,0xA5,0x73,0x48,0xA5}, kernel::live<told>},
    {"use an item: was told", 0x6C, 0x7E1A, {0x2C,0x35,0x64,0x60,0xA9,0x00,0x80,0x00}, kernel::live<told>, false, -1, -1, 4},
    {"name of the user was added", 0x6C, 0x7E25, {0x2C,0x1E,0x61,0x60,0x15,0x82,0x8E,0xA9}, kernel::live<told>},
    {"heal one", 0x6C, 0x7B6B, {0x48,0xAE,0xD1,0x7A,0x44,0x6D,0x44,0x3E}, kernel::live<heal_one>},
    {"heal one: panels", 0x6C, 0x7B71, {0x44,0x3E,0xA9,0x08,0x20,0xCD,0x4A,0x68}, kernel::live<heal_one_panels>},
    {"heal one: sound", 0x6C, 0x7B73, {0xA9,0x08,0x20,0xCD,0x4A,0x68,0x8D,0xBA}, kernel::live<heal_one_sound>},
    {"heal one: text", 0x6C, 0x7B78, {0x68,0x8D,0xBA,0xED,0x9C,0xC3,0xED,0x9C}, kernel::live<heal_one_text>},
    {"heal one fully", 0x6C, 0x7B91, {0xAE,0xD1,0x7A,0xBD,0xBB,0xEA,0x9D,0x7F}, kernel::live<heal_one_fully>},
    {"heal one fully: sound", 0x6C, 0x7BA2, {0xA9,0x08,0x20,0xCD,0x4A,0xAC,0xD1,0x7A}, kernel::live<heal_one_fully_sound>},
    {"heal one fully: text", 0x6C, 0x7BA7, {0xAC,0xD1,0x7A,0x20,0x0A,0x50,0x2C,0x95}, kernel::live<heal_one_fully_text>},
    {"panels anew", 0x6C, 0x7BB1, {0xA5,0x73,0x48,0xA5,0x74,0x48,0x20,0x5D}, kernel::live<panels_anew>},
    {"panels are new", 0x6C, 0x7BBD, {0x68,0x85,0x74,0x68,0x85,0x73,0x60,0xC2}, kernel::live<panels_are_new>},
    {"use: intelligence", 0x6C, 0x7C67, {0xAC,0xD1,0x7A,0x44,0x05,0xA0,0x09,0x4C}, kernel::live<use_1>},
    {"use: intelligence was raised", 0x6C, 0x7C6C, {0xA0,0x09,0x4C,0x1F,0x7D,0xA9,0x32,0x48}, kernel::live<used_1>},
    {"use: attack", 0x6C, 0x7C84, {0xAC,0xD1,0x7A,0x44,0x05,0xA0,0x0A,0x4C}, kernel::live<use_2>},
    {"use: attack was raised", 0x6C, 0x7C89, {0xA0,0x0A,0x4C,0x1F,0x7D,0xA9,0x32,0x48}, kernel::live<used_2>},
    {"use: defense", 0x6C, 0x7CA1, {0xAC,0xD1,0x7A,0x44,0x05,0xA0,0x0B,0x4C}, kernel::live<use_3>},
    {"use: defense was raised", 0x6C, 0x7CA6, {0xA0,0x0B,0x4C,0x1F,0x7D,0xA9,0xC8,0x48}, kernel::live<used_3>},
    {"use: max HP", 0x6C, 0x7CBE, {0xAC,0xD1,0x7A,0x44,0x16,0x48,0xAE,0xD1}, kernel::live<use_4>},
    {"use: max HP, panel", 0x6C, 0x7CC3, {0x48,0xAE,0xD1,0x7A,0x20,0x5D,0x48,0x2C}, kernel::live<used_4_panel>},
    {"use: max HP, window", 0x6C, 0x7CCD, {0x20,0x69,0x48,0x2C,0x77,0x66,0x68,0xA0}, kernel::live<used_4_window>},
    {"use: max HP was raised", 0x6C, 0x7CD3, {0x68,0xA0,0x0C,0x4C,0x1F,0x7D,0xA9,0x64}, kernel::live<used_4>},
    {"use: agility", 0x6C, 0x7CEC, {0xAC,0xD1,0x7A,0x44,0x05,0xA0,0x0D,0x4C}, kernel::live<use_5>},
    {"use: agility was raised", 0x6C, 0x7CF1, {0xA0,0x0D,0x4C,0x1F,0x7D,0xA9,0x32,0x48}, kernel::live<used_5>},
    {"use: action points", 0x6C, 0x7D09, {0xAC,0xD1,0x7A,0x44,0x05,0xA0,0x0E,0x4C}, kernel::live<use_6>},
    {"use: action points were raised", 0x6C, 0x7D0E, {0xA0,0x0E,0x4C,0x1F,0x7D,0xA9,0x05,0x48}, kernel::live<used_6>},
    {"use: tell what was raised", 0x6C, 0x7D1F, {0x5A,0x20,0x2D,0x7D,0x68,0x20,0x69,0x48}, kernel::live<use_tells>},
    {"use: something that heals", 0x6C, 0x7D3A, {0x82,0xBD,0x5A,0x7D,0xCD,0xD0,0x7A,0xF0}, kernel::live<use_heals>},
    {"use: that way", 0x6C, 0x7D55, {0x7C,0x58,0x7D,0x6B,0x7B,0x43,0x32,0x6B}, kernel::live<use_that_way>},
    {"tell who uses what", 0x6C, 0x7DFB, {0x62,0x8D,0x1F,0x7E,0x20,0x72,0x49,0x64}, kernel::live<tells_who>},
    {"tell who uses what: the user", 0x6C, 0x7E02, {0x64,0xAC,0x20,0x6B,0x52,0x44,0x15,0x20}, kernel::live<tells_user>},
    {"tell who uses what: the item", 0x6C, 0x7E09, {0x20,0x8A,0x52,0xAD,0xD0,0x7A,0xA2,0x01}, kernel::live<tells_item>},
    {"tell who uses what: text", 0x6C, 0x7E14, {0xAC,0xCF,0x7A,0x20,0x0A,0x50,0x2C,0x35}, kernel::live<tells_text>},
    {"name of the user", 0x6C, 0x7E1E, {0xA9,0x00,0x80,0x00,0x20,0x73,0x51,0x2C}, kernel::live<name_of_user>, false, 1},
    {"append this text", 0x68, 0x5173, {0xBA,0xBD,0x01,0x21,0x85,0x3D,0xBD,0x02}, kernel::live<append_this>},
    {"where the window for speech stands", 0x68, 0x4953, {0xDF,0x80,0x06,0xA2,0x01,0xA9,0x1E,0x80}, kernel::live<place_speech_window>},
    {"open the window for speech", 0x68, 0x4972, {0x44,0xDF,0x20,0x85,0x49,0x60,0x48,0xDA}, kernel::live<speech_window_opens>},
    {"name of a person", 0x71, 0x6495, {0xC9,0xFD,0x90,0x09,0x38,0xE9,0xFD,0xA0}, kernel::live<name_person>},
    {"name of an item", 0x71, 0x64DC, {0xA0,0x65,0xA2,0xC8,0x80,0x3E,0xE9,0x80}, kernel::live<name_thing>},
    {"escape", 0x6F, 0x6B5B, {0x9C,0xB1,0x35,0x7F,0x86,0x1C,0xA9,0x04}, kernel::live<escape>},
    {"escape: a scene instead?", 0x6F, 0x6B89, {0x90,0x11,0x20,0x75,0x48,0x2C,0x11,0x60}, kernel::live<escape_scene>},
    {"escape: wait for the scene", 0x6F, 0x6B91, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<escape_scene_waits>},
    {"scene of this number", 0x6E, 0x79B5, {0xA5,0xA3,0x20,0x5E,0x47,0x85,0xA3,0xA0}, kernel::live<scene_of_number>},
    {"scene of this number: look for it", 0x6E, 0x79BA, {0x85,0xA3,0xA0,0xFD,0xC8,0xC8,0xC8,0xB1}, kernel::live<scene_look>},
    {"scene was found", 0x6E, 0x79D3, {0x22,0x38,0x60,0x18,0x60,0xA5,0xA4,0x0A}, kernel::live<scene_found>},
    {"scene of somebody", 0x6E, 0x79D8, {0xA5,0xA4,0x0A,0xA8,0xA5,0xA7,0x53,0x10}, kernel::live<scene_of_somebody>},
    {"somebody is defeated", 0x6F, 0x7D89, {0xA9,0x18,0xA4,0xAF,0xC0,0x05,0xB0,0x06}, kernel::live<is_defeated>},
    {"somebody is defeated: falls", 0x6F, 0x7DA4, {0x20,0x58,0x7F,0xA9,0x00,0xF0,0x03,0x20}, kernel::live<defeated_falls>, false, 4},
    {"somebody is defeated: text", 0x6F, 0x7DA7, {0xA9,0x00,0xF0,0x03,0x20,0xD5,0x6C,0x20}, kernel::live<defeated_text>, false, 1},
    {"somebody is defeated: wait", 0x6F, 0x7DAE, {0x20,0x10,0x7F,0xA4,0xAF,0x20,0x81,0x48}, kernel::live<defeated_waits>},
};

} // namespace ed::links
