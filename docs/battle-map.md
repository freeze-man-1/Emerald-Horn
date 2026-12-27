# Emerald Dragon (PC Engine): battle code map

Static read of the RAM snapshot in atk.trc plus execution traces atk/b1/b2. Addresses are `bank:logical`.

Confidence: **T** = seen executing in a trace with registers matching the description. **R** = read from code, not (or not fully) exercised in a trace. **G** = guess.

The original traces cover Atrushan (slot 0) against two enemies (types $70, $71). Build-22 outcome tests exercise a forced victory, defeat and escape, including the reward/level-up and recovery paths. A fresh current-build encounter now also covers the interactive battle item menu: cancel, an unusable healing item, and a successful Heal Potion use, with the successful item pass checked against the C++ rules. This is focused coverage, not broad proof of every item, target scan, status or multi-member branch.

Conventions
- Slot 0-4 = party, 5-12 = enemies. `$ae` = actor, `$af` = target. rnd(n) = 68:4a84 = floor(random byte * n / 256), so 0..n-1. rnd8 = 68:4a94 = 0..255.
- Many handlers return carry clear = "done" and carry set = "could not do it".
- 68:54c4 yields to the scheduler (cooperative tasks); 68:4b16 starts a task whose address is in the inline `BIT $addr` after the call. `JSR $500a / $7e73 / $7e8f / $7ea8 / $7ec5` also take an inline `BIT $addr` argument. That is data, not an instruction to translate.
- Operands are patched as variables all over (noted "self-mod"). A readable port must turn these into named variables.

## 1. Routines

### Battle life cycle and turn loop
| Address | Name | What it does | Called from | Conf |
|---|---|---|---|---|
| 6f:603b-6130 | battle_setup | Transition, enemy count, party placement, stat backup, enemy spawn, then initiative | task | R |
| 6f:6246 | roll_enemy_count | n = party members present (6f:6274). count = rnd(T[n]) + 1, max 8, T[1..5] = 2,4,8,8,8 (6f:6269/626e). Written to $35aa. Whether scripted fights bypass it: not checked | 6f:60a3 | R |
| 6f:628d | place_party | Copies ids $e80a to $eb57. An id with bit 7 is zeroed (sits out). Position from $e8f4, $e901 + 11 | 6f:60bf | R |
| 6f:62d2 | spawn_enemies | Clears EXP/gold totals, fills slots 5-12 while the count lasts, runs script $28 per enemy | 6f:60d1 | R |
| 6f:6317 | random_enemy_pos | x = rnd(19), y = rnd(8), re-rolled until a 2x2 box overlaps nobody | 6f:62fb | R |
| 70:6ba4 | init_combatant | Fills a slot from script variables $347a-$348c; clears statuses, sticky target = $ff. Falls into 70:6cb0, which adds the enemy's EXP and gold to the totals (cap 65535) **at spawn, not on kill** | script opcode $80 (6e:7a40) | R |
| 6e:7a49, 6e:7a7d | script opcodes $81, $82 | Read int, agi, AP, attack, defense, HP; read 4 action ids. Matches slots 5 and 6 in the snapshot (data at 73:7f9f on) | script VM 6e:688a | R |
| 70:6864 / 70:68ac | backup_stats / restore_stats | Save / restore int, attack, defense, agility, AP, max HP for slots 0-4. Restore clamps HP to max. So in-battle boosts are temporary | 6f:60c2 / 6f:6198, 6223 | R |
| 70:6912 | start_round | Initiative for all 13 slots (section 3); resets party cursor $35b0 | 6f:612a, 70:6974 | T |
| 70:6976 | pick_next_actor | Section 3. Sets $ae, $35b1 = AP, $35b4 = type id, $35b5 = weapon range. Starts a new round when nobody has initiative left | 6f:6130 | T |
| 6f:6130-6141 | battle_main_loop | pick_next_actor, run turn task, wait, repeat until $35b6 != 0 | | T |
| 6f:63a5 | turn_start | Status upkeep, then dispatch: party 6f:64cb, enemy 6f:6694 | task from 6f:639c | T |
| 6f:640b | turn_end | Ends the turn task. Unspent AP is lost (AP is reloaded at the next pick) | several | T |
| 70:67d4 | check_battle_over | Run after each defeat. Leader = slot 0, or slot 1 if slot 0 is empty. Leader HP 0 -> $35b6 = 2 (loss). No enemy left that is present, not defeated and not type $7f -> $35b6 = 1 (win) | 6f:7dbd | T; win/loss outcomes verified in build 22 |
| 6f:6146 | battle_exit | $35b6: 1 win -> 6f:61e1; 3 escaped -> restore stats; 2 loss -> 6b:79cf (reloads encoded party state) | main loop | build-22 win/loss/escape verify |
| 6f:61e1 | victory | Adds gold and EXP, shows totals, restores stats, runs the level-up task | | build-22 victory verify |
| 70:69bb | post_battle_cleanup | Slots 0-4: statuses cleared; HP 0 becomes HP 1 | 6f:61a6 | R |

### AP and movement
| Address | Name | What it does | Callers | Conf |
|---|---|---|---|---|
| 6f:7d76 | spend_ap(A) | AP -= A; if that would go negative, AP = 0 and carry set | 6f:648a, 7160, 7d6c, 66e9, 6a93 | T |
| 6f:7d74 / 6f:7d6c | spend_1 / spend_action_cost | A = 1 / A = $35b2, then $35b2 = 0 | many / 6f:72fd, 782b | T |
| 6b:70a6 | (duplicate AP subtract) | Same maths; wrapper 6f:6ccb has no caller found | none found | R |
| 6f:6439 | player_input_turn | Polls 8-way pad. Free square: step, 1 AP. Enemy in the way: attack, cost $eafc. Button bit 1: menu | 6f:650b | T |
| 6f:6c3b | step_blocked(dir, slot) | Field is 20 x 18 cells (x + w <= 20, y + h <= 18). Returns carry + blocking slot, or $ff for the edge | 6f:6476, 7926 | T |
| 68:533f | box_overlap | Rectangle ($5340,$5356 size $5350,$5366, self-mod) against a combatant's box | 6f:6908, 6c96, 6967, 633b | T |
| 70:7726 | flood_fill | 8-way breadth-first distance map from the actor in page $c000 on, honouring actor size; depth limit $35b2 | 70:74f4, 7721 | T |
| 70:74e2 | plan_retreat | Reachable cell with the **largest** opponent-distance score. Ties: party prefers larger y, enemies smaller y | 6f:65c7, 6736 | T |
| 70:7543 | plan_approach | Same with the **smallest** score | 6f:6807 | T |
| 70:78f3 | distance_score | Section 3 | 70:7866, 787c | T |
| 70:75f4 | plan_path_to_target | Nearest reachable cell around `$af`, widening rings; coin flip on some ties | 6f:65a8, 66fa, 67e2 | T |
| 70:75a1 / 70:75a4 | plan_wander | Random x = rnd(19); y = rnd(5) + 12 (party) / rnd(5) (enemy) | 6f:64f1 / 6708 | R |
| 70:7885 | extract_path | Walks the map back; directions to $35be, length $35bd | the planners | T |
| 6f:6852 / 6f:6841 | walk_path / walk_until_range(A) | One step per AP until path or AP runs out / stop A-1 steps short | AI code | T / R |
| 70:6d9c | apply_step | Adds the direction to $e817/$e824 | 70:7f90 | T |

### Player menu (6f:6a03, table 6f:6a44)
| Address | Name | What it does | Conf |
|---|---|---|---|
| 6f:6aa7 | menu_item | Pick member and item, dispatch through 14-entry table 6f:6bd4, remove item (6e:6d28). **No AP is charged** (6f:72f8 skips the charge when $6e2d is set) | R |
| 6f:6a4e | menu_order | Swap marching order $3226; needs and costs 2 AP | R |
| 6f:6b5b | menu_escape | AP = 0, then escape roll (section 3). If zero-page flag $86 bit 7 is set, a menu offers the outcome directly (1 win / 2 lose / 3 flee): looks like a leftover debug menu (G) | R |
| 6f:6b55 | menu_pass | AP = 0 | R |

The shared panel/menu cursor is already implemented in `src/port/menu_routines.hpp`: `6d:7662` (`cursor_appears`), `6d:767e` (`cursor`), with `6d:76bc` (`move_cursor`) in `src/port/save_routines.hpp`. A build-22 verify run from `preatk.pcec` exercised the battle UI for 40 turn passes: 63 cursor passes, 15,001 total rule steps, **0 rule mismatches, 0 unchecked passes, and 0 original-code recorder entries**. A separate fresh-current-build item-menu verify pass is documented below.

### AI
| Address | Name | What it does | Conf |
|---|---|---|---|
| 6f:64ff | manual-or-AI test | **Only type id 1 (Atrushan) with $35b7 = 0 is player-controlled. Everyone else in the party is AI.** | T (manual side) |
| 6f:650e-65cf | party_ai | See below | R |
| 6f:669d-6828 | enemy_ai | See below | T for flags 01/04/08, R for the rest |
| 6f:697d | find_target_in_range(A, test) | Grows the actor's box one cell per ring up to A rings; first ring with a hit wins, lowest slot first. So: nearest target, square (Chebyshev) range | T |
| 6f:68e7 / 6f:6940 | target tests: party / enemies | Use the sticky target $e942 if valid, else scan. Skip defeated and invisible. Invisibility is ignored by actors with type id >= $80 (party test) or at range >= 10 (enemy test) | T / R |
| 6f:68a2 | random_party_slot | One try: rnd(5); carry set if empty, defeated or invisible | T |
| 6f:663b | random_enemy_slot | One try over slots 5-12 | R |
| 6f:667b | validate_sticky_target | Resets $e942 to $ff if that member is absent, defeated or invisible | T |
| 6f:6e2e | try_random_action | One of the actor's 4 action ids at random (25% each) | T |
| 6f:6e5b | run_action(id) | 6-byte record at 6f:6fea + 6*id. Cost 0 means "all remaining AP". Too dear: spend 1 AP, fail | T |
| 6f:6ed9 | try_heal | Healing ids 2-4 from the caster's slots, aimed by neediest_member | R |
| 6f:6f57 | neediest_member | First member with HP <= 1/4 max, else <= 1/2, else <= 3/4 | R |

**Enemy AI, per pass** (6f:669d, repeats until AP = 0; 32 passes without AP change ends the turn):
1. Defeated: end. Confused: attack another enemy at range 1 for 2 AP, else walk to one, else wander.
2. `$e928` bit $10: re-pick a random sticky target, kept only if within 4.
3. Bit $02 (caster): party member within 3 -> retreat. Else 102/256 chance of a random action. Then someone within 6 -> back off up to 3 cells; otherwise spend 1 AP.
4. Others: try a random action; then 120/256 chance to go straight to the next pass.
5. Bit $08 (one-shot): choose a random party member as sticky target, then clear the bit. A failed pick costs 1 AP.
6. Bit $01 with `$e94f` bit $40 set by a previous attack: clear it and retreat (hit and run).
7. Bit $04 (one-shot): clear the bit, plan_approach.
8. Otherwise walk to the nearest or sticky target within 20 rings. Bit $20: stop about 3 cells short.

The two traced enemies have flags $0c (type $70) and $09 (type $71), set by their scripts (73:7f9f on). b2 shows exactly steps 5, 7, 8 and 5, 6, 8.

**Party AI, per pass** (6f:64cb): confused -> wander. Try healing. *Casters* (first action id >= 2): enemy within 3 -> chance to retreat by distance 1..5 = 250,125,63,32,16 /256 (6f:65e7); 6/256 chance to idle with a quip and lose all AP (6f:65ed); 192/256 chance of a random action; HP <= 1/4 -> retreat; else reposition. *Fighters*: retreat after a miss if weapon range >= AP; random action; HP <= 1/4 -> retreat; enemy already in range -> spend 1 AP; else walk to within weapon range.

### Physical attack, start to finish
| Address | Name | What it does | Conf |
|---|---|---|---|
| 6f:71bb | player_melee | Message ($47 with no weapon, $11 otherwise), then resolve_attack | T |
| 6f:7145 | party_ai_attack (action 1) | At HP <= 1/4, 160/256 chance to decline. Target within weapon range, spend $eafc. Range >= 10 or weapon $24: projectile branch that sets $35b3 = 0, which only skips the message: the hit check still runs. Weapon $24 with flag `$ecff` bit 1 set hits every enemy its beam touched (`$e94f` bit 0, 6f:71d1) | R |
| 6f:7807 | enemy_attack (actions $1f-$22) | Costs 6, 3, 4, 5 AP. If flag $04 is still set, 64/256 chance to refuse. Range 1, or 3 with flag $20. With flag $01: 92/256 plain attack, else mark hit-and-run and continue. Without it, or after marking: type >= $5b tries the area attack, lower types attack normally (784c) | T |
| 6f:7863 | resolve_attack | $35b3 = 0 skips the hit check; else 6f:6cb0 -> 6b:6f65. Miss: 6f:78b7. Hit: 6b:6f95 damage, message, sound, 6f:7cd5 | T |
| 6f:78b7 | attack_missed | Sets `$e94f` bit $02 on the **attacker** | T |
| 6f:78d0 | area_attack | Each visible living member within 1: own hit check and damage, then knocked back one cell if free (direction from 6b:713e) | T for misses, R for hits |
| 6f:7cd5 | apply_damage_and_react | 6b:7087, HP panel, hit animation, defeat test | T |
| 6f:7cfa | auto_revive | Party member at 0 HP and item $63 in **any** present member's bag: item consumed, HP = max, initiative = 0 | R |
| 6f:7d89 | defeat | `$e95c` = $80 (all other statuses dropped), message $18 or $19, sprite freed (70:6cea), check_battle_over | T |

### Hit checks and everything using 6b:6f35
| Address | Name | Conf |
|---|---|---|
| 6b:6f65 | physical_hit_check (agility $e899). Only caller: 6f:6cb0 | T |
| 6b:6f35 | magic_hit_check (intelligence $e831). Only caller: 6f:6ca9 | R |
| 6f:7cc3 | magic_damage: hit check (skipped for items), then fixed $35b8/9 damage via 7cd5. A failed check does nothing further: no miss message in this routine | R |

6f:6ca9 is called at: 6f:74ae confuse one, 74ec sleep all, 7532 slow all, 79c4 freeze one, 79ff sleep all, 7a3a confuse all, 7b2c seal magic, 7cc8 magic damage. Healing, buffs, cures and self-applied states never roll.

### Actions (6f:6fea, ids $00-$38)
Cost in AP. Names of $02-$16 come from the name list in 71:7090 on, aligned by id + $6c; the fit matches the effects (Dia heals, Strupp raises strength, Liqueur cures). The font merges letter pairs, so spellings marked ~ are uncertain.

| Id | Cost | Handler | Effect |
|---|---|---|---|
| 00, 17-1e, 32, 36 | 0 | 7140 | Spend 1 AP, nothing else |
| 01 | 1* | 7145 | Party attack. *Record cost only gates it; the real spend is $eafc |
| 02 / 03 / 04 | 7 / 12 / 20 | 72d4 | Dia, ~Radia, ~Bradia: heal neediest member 50 / 120 / full |
| 05 / 07 | 5 / 8 | 7307 | ~Volt line: 100 / 350 magic damage to one enemy |
| 06 | 10 | 7324 | 120 magic damage to all enemies |
| 08 | 20 | 774a | 300 magic damage to all visible enemies |
| 09 | 16 | 75d5 | ~Rayverse, 2000 magic damage: only enemies touched by the beam (763f); if none can be lined up it repositions first (75e1) |
| 0a / 0b | 8 / 20 | 733d / 736d | AP +4 one / +5 all (cap 128) |
| 0c / 0d | 4 / 25 | 7391 / 73db | Strupp: attack + 1/4 of base, one (never slot 1) / all |
| 0e / 0f | 6 / 30 | 73fd / 744c | Defense + 1/2 of base one / **+ all of it** all |
| 10 | 8 | 746e | Invisible (bit $04), one member |
| 11 | 20 | 764e | Summon: creature in a free enemy slot with status $08, so it fights the enemies |
| 12 | all | 749d | Confuse one enemy, no timer |
| 13 | 20 | 74d8 | Zil: sleep all enemies, timer 2 |
| 14 | 10 | 751e | Aztec: agility -5 all enemies (floor 0) |
| 15 / 16 | 8 / 18 | 7572 / 75b0 | Liqueur / ~Valiqueur: clear bits $78, one / all |
| 1f-22 | 6,3,4,5 | 7807 | Enemy physical attacks |
| 23 / 25 / 2b | 5 / 10 / 10 | 7950 | 25 / 100 / 120 magic damage, random member |
| 24 | 7 | 796d | 50 magic damage, random member (lightning) |
| 26 / 27 | 10 / 20 | 7c99 / 7997 | 25 (visible members) / 40 (all members) |
| 28 | all | 79b6 | Freeze random member, timer 3 |
| 29 | all | 79e8 | Hypnosis: sleep all members, timer 2 |
| 2a | all | 7a20 | Terrifying aura: confuse all members, timer 3 |
| 2c / 30 | 10 / all | 7c42 / 7c5d | Clone self / revive a defeated enemy, in a free slot |
| 2d | all | 7af8 | Random ally enemy: defense x2, no flag set, so permanent and stackable |
| 2e / 2f | 8 / all | 7a5e / 7a89 | When some enemy is at <= 1/2 HP: heal it by 1/2 max / all enemies to full |
| 31 | 8 | 7ab9 | Needles: physical damage to random member, no hit check |
| 33 | all | 7ad6 | Guard: own defense x2 until its next turn (bit $02) |
| 34 | all | 7bbb | Self-destruct when 2+ members are within 2: own attack x2, physical damage without hit check |
| 35 | all | 7b17 | Seal magic of a random member who has magic, timer 4 |
| 37 | all | 7b56 | Random ally enemy invisible, timer 3 |
| 38 | 20 | 7b84 | 200 magic damage to members touched by the beam; only when own y is odd |

Sealed (bit $10) blocks ids $02-$1e and $23 up (6f:6e3e-6e53); $1f-$22 still work.

### Battle items (6f:6bd4). No AP, no hit check
| Item | Effect |
|---|---|
| 43 / 44 | Heal 50 / 120 (71fe picks the target itself: HP <= 1/4, 1/2, 3/4, then 7/8) |
| 46, 4f | Heal 6500 |
| 47 | 500 damage to all visible enemies |
| 4b | Cure, same as Liqueur |
| 4e | Sleep (timer 2) on one adjacent enemy of type < $5a |
| 57 / 58 / 59 | int +80 / attack +100 / defense +500, to the holder |
| 5a / 5b / 5c | max HP and HP +200 / agility +80 / AP +15, to the holder |
| 64 | Full HP for all living members |
| 63 | Automatic revive, see 7cfa (not in this table) |

57-5c use 6b:70b9-7122 and are undone by restore_stats.

### Battle command and item selection (6f:6a03)

The command menu is a separate original-code path from `BattleEngine::use_item`. It
uses a computed jump table, then runs the chosen command's own selection and
validation code. The dispatcher is not a safe single-hook replacement: it pops its
JSR return address, patches the indirect jump at `$6a44/$6a45`, and uses `$2a24,x`
for the menu answer. A negative answer waits for the menu-release bit and returns
to the caller; zero means keep waiting.

The item command (6f:6aa7) does the following:

1. Saves the acting member in `$6b1e`, then sets `$ae = $80` while the item menu is
   open. This is why the battle item pass parks `actor` at `$80`; `$6b1e` retains
   the real user.
2. Opens the member selector through the far call at 6f:6ab2. The selected
   formation position is translated through `$3226` (the marching-order array),
   and the resulting member slot is saved in `$6aa5`. A defeated holder is rejected.
3. Opens that member's bag selector through the far call at 6f:6ae0. The selected
   bag index is written directly into the immediate operand `$6afe`.
4. Computes `holder * 8 + bag index`, reads the item id from `$ea05`, and searches
   the six-byte records at 6f:6bd4. On a match, it copies the message id to `$35b3`
   and the amount to `$35b8/$35b9`, then jumps through the record's handler pointer.
   A missing record displays message `$5c`.
5. The handlers choose their own targets: healing scans party members, the full
   restore scans all living party members, the attack item scans enemies, and the
   sleep item searches for a reachable adjacent enemy. There is no generic
   recipient-selection screen in this command path.
6. A handler returning carry set leaves the item in the bag and returns to the
   item menu. Carry clear removes the selected item with 6e:6d28, restores `$ae`,
   and returns either to the command menu or to the next battle pass.

The table at 6f:6bd4 has 14 six-byte records: item id, message id, handler address,
and 16-bit amount. Its handler addresses are:

| Item(s) | Handler | Behaviour established from code |
|---|---:|---|
| 43, 44, 46, 4f | 71fe | Healing; searches party members and refuses use when nobody qualifies |
| 47 | 7747 | 500-damage effect against visible enemies |
| 4b | 756a | Clears the same status group as Liqueur |
| 4e | 778e | Searches for an eligible adjacent enemy, then applies sleep |
| 57 | 722b | Intelligence boost |
| 58 | 7236 | Attack boost |
| 59 | 7241 | Defense boost |
| 5a | 724c | Max HP and HP boost |
| 5b | 7257 | Agility boost |
| 5c | 7262 | Action-point boost |
| 64 | 726b | Restores the HP of all living party members |

### Shared target-iteration helpers

The item handlers rely on four callback-driven scans. `7edf` reads an inline
callback address from the caller's JSR return site and patches the operand of the
`JMP $0000` at 7ef8. The scan then calls that callback with each eligible slot in
`Y`. This is executable self-modifying code, not a static function pointer table.

| Address | Slots | Behaviour |
|---|---|---|
| 7e73 | 0-4 | Scan party slots; skip empty and defeated entries; stop when callback returns carry set |
| 7e8f | 0-4 | Scan all eligible party slots; do not stop on callback carry |
| 7ea8 | 5-12 | Scan enemy slots; skip empty and defeated entries; stop on callback carry |
| 7ec5 | 5-12 | Scan all eligible enemy slots; do not stop on callback carry |

`6f:6f45` is a party scan with a predicate that rejects status bits `$78`.
`6f:6f57` chains three callback tests used by the healing-item path. The sleep
item's `77d8` callback temporarily clears a member's current target, asks the
pathfinder whether an eligible enemy can be reached, restores the old target, and
rejects enemy types `$5a` and above. These helpers are shared by battle actions;
they should not be replaced independently until the inline callback convention,
carry behaviour, and all call-site state changes are modelled.

The C++ `BattleEngine::use_item` models the effects, while the menu, bag-slot
selection, target iteration and consumption sequence above still belongs to the
original dispatcher. `tests/verify_engine.cpp` compares 15 item ids against the
original item pass. For the sleep item the original stops at the first adjacent
eligible enemy, even if that one can't be moved; a rewrite that went on to the next
one was wrong and was taken back.
A separate live interactive test now exercises the real menu
and verifies one successful healing-item pass:

- The test starts from a fresh encounter checkpoint made with the current
  headless executable; older saved battle checkpoints were not reused because
  their binary/module/source/media/profile identity differs.
- Item `$43` (Heal Potion) was placed in Atrushan's first bag slot. With all party
  members at full HP, selecting it displayed `No` and left it in the bag. This is
  the original handler's no-eligible-target branch.
- Pressing II to cancel the item list returned to the battle command menu and
  left the potion in the bag.
- For the successful path, Tamin was set to 10/40 HP. The item cursor initially
  rested on an empty list row, so the test moved up to Heal Potion and confirmed.
  The handler selected Tamin automatically, restored HP to 40/40, and consumed
  the potion. No generic recipient-selection menu appeared.
- Repeating the successful path in `--battle-rules verify` produced one live
  turn/item pass and 887 total rule steps, **0 mismatches and 0 unchecked
  passes**. The run logged one item-details call, eight item-removal routine
  calls, one menu-cursor call, one window-close call, and zero original-code
  recorder entries.

This validates the tested Heal Potion success, no-target and cancel branches.
It does not yet validate the other 13 table entries or every callback-driven
party/enemy target scan.

### Status bits: `$e95c`
| Bit | Meaning | Set at | Effect |
|---|---|---|---|
| 80 | Defeated | 6f:7d9a, 7bf4 | Skipped everywhere |
| 40 | Frozen | 6f:79ce | Loses turn (6f:63ff) |
| 20 | Asleep | 6f:7a0b, 7510 | Loses turn (6f:6406). No code found that wakes on damage |
| 10 | Magic sealed | 6f:7b36 | Blocks most actions |
| 08 | Confused | 6f:74b8, 7a46, 7678 | Party wanders; enemy attacks enemies |
| 04 | Invisible | 6f:747c, 7b64 | Not targetable |
| 02 | Guard (enemies) | 6f:7ae6 | Defense halved again at next own turn (63cb) |
| 01 | Not seen used | | |

Upkeep at the actor's own turn start (6f:63a5-6406): invisible party member loses it when rnd8 >= $20 (87.5%); enemy guard removed; timer `$e969` decremented; at 0, party clears bits $78, **enemies clear only $24**. Then sleep and freeze are tested. A timer of N therefore costs N-1 turns. Confusion on an enemy lasts until defeat.

`$e94f`: $40 = attacked, retreat next (R/T). $02 = last attack missed (T). $01 = touched by the current projectile or beam: the animation task clears it for everyone (70:7ca0), then sets it on each living combatant whose box overlaps the effect (70:7c80-7c99, R); tested at 6f:71ec, 763f, 7bac.

`$e928`: enemy behaviour flags, listed under the enemy AI. One-shot bits $08 and $04 are cleared once used (T).

### EXP, gold, levels
| Address | Name | What it does | Conf |
|---|---|---|---|
| 70:6806 | add_gold | 24-bit $e7ae-b0 += $35de/f, cap $ffffff | R |
| 70:682d | add_exp | **Slots 0 and 1 only.** Each gets the full total (not split) unless empty or defeated; 24-bit, cap $ffffff | R |
| 70:6030 | level_from_exp | Section 3 | R |
| 70:6a09 | level_up_task | Slots 0 and 1, one level at a time, after stats are restored | R |
| 70:6383 | load_party | Rebuilds slots from ids $e7fd. Type 1-2: level from EXP, AP = floor(level/4) + base. Others: fixed 18-byte records at 70:64cc, then equipment (6b:68d0, 6924) | R |
| 70:668e | learn_actions | Slot 1's four action ids by level, table 70:66b3, 4 bytes per 4 levels | R |

Slots 2-4 never gain EXP or levels; their strength comes from the fixed record.

## 2. Stat arrays (bank 87, 13 bytes each)

lo/hi pairs are written together.

| Address | Name | Evidence | Conf |
|---|---|---|---|
| e80a | type id (0 = empty) | 70:69ae, every loop. 1 = Atrushan. $7f ignored for victory (70:67f0) | T |
| e817, e824 | x, y (cells) | 70:6d9c, 68:533f | T |
| e831/e83e | **intelligence** | Magic hit check 6b:6f35; level-up shows message 9 "Intelligence increased" (70:6a5c) | R |
| e84b/e858 | attack (strength) | 6b:6ffd; message $0a | T |
| e865/e872 | defense | 6b:701b; message $0b | T |
| e87f/e88c | HP | 6b:7087 | T |
| e899/e8a6 | **agility: both accuracy and evasion**, and turn order | 6b:6f65 uses it for attacker and target; 70:691e; message $0d. It is one 16-bit value, not two stats | T |
| e8b3 | action points per turn | Copied to $35b1 at 70:69a8; message $0e | T |
| e8c0, e8cd, e8da, e8e7 | four action ids | 6f:6e3b, loaded 70:64a0, 6c98 | T (all $1f) |
| e8f4, e901 | party formation x, y | 6f:62a3 | R |
| e90e/e91b | **backup of max HP**, not a live stat | Written 70:689f, read 70:68e4 only | R |
| e928 | enemy AI flags | 6f:6716-6811 | T/R |
| e935 | initiative this round | 70:6939, 6964 | T |
| e942 | sticky target ($ff = none) | 6f:678f, 68ea | T |
| e94f | attack state flags | above | T/R |
| e95c | status bits | above | T for $80, rest R |
| e969 | status timer | 6f:63db | R |
| e976 | bit $04 set when slowed; no reader found | 6f:7554 | R |
| e983, e990 | width, height (cells) | 68:5347, 535d; 70:6bdd | T |
| e99d | level | 70:63cb, 6a1d | R |
| e9aa/e9b7/e9c4 | EXP, 24-bit | 70:6030, 6832 | R |
| e9d1 | party: weapon id; enemies: name index | 6f:716a, 70:6410; 70:6c4a, 71:64f9 | R |
| e9de, e9eb, e9f8 | other equipment slots | 70:63f6-6405 | R |
| ea05 | bags, 8 item ids per member (not 13-wide) | 6f:6b03, 6a:68d8 | R |
| ea6d/7a, ea87/94, eaa1/ae, ead5/e2, eaef | backups: int, attack, defense, agility, AP. Attack and defense also serve as "base" for buffs | 70:6864 | R |
| eabb/eac8 | max HP | 6f:6fcf | R |
| eafc | AP cost of a weapon attack (default 3) | 6f:6487 (3 AP spent in atk.trc) | T |
| eb09 | weapon range (default 1) | 70:69b4, 6f:7154 | T value, R use |
| eb3d | permanent bonus bits (0 int+50, 1 attack+50, 2 defense+200, 3 max HP+100, 4 agility+50, 5 AP+5) | 6c:7d88, table 6c:7dc4 | R |
| eb4a | combatant -> animation task index | 6f:6452 | T |
| eb57 | backup of type ids | 6f:6294, 62c6 | R |

Not 13-wide: $35b0 party turn cursor, $35b1 AP left, $35b2 action cost / search depth, $35b3 action message id (0 = no hit check in resolve_attack), $35b4 actor type, $35b5 weapon range, $35a8 area rank, $35b6 battle result, $35b7 non-zero = AI plays Atrushan too, $35b8/9 amount, $35bc action id, $35bd path length, $35be path, $35de/f gold total, $35e0/1 EXP total, $3226-322a marching order, $e7ae-b0 gold, $e7fd party ids.

## 3. Formulas (integers; >> and floor truncate)

**Initiative** (70:6912, T). No randomness:
```
if agi >= 256: init = 255
else:          init = min(255, agi + (25*agi >> 8) + 1)
empty or defeated: 0
```
Checked in atk and b2: agi 45 -> 50, 41 -> 46, 250 -> 255.

**Turn order** (70:6976, T for this party of one). The party candidate is the *next member in marching order* with initiative left, not the fastest. Enemies then replace it only if their initiative is strictly greater; among enemies, highest wins and ties go to the lower slot. The chosen actor's initiative becomes 0. All zero -> new round.

**Physical hit** (6b:6f65, T): `t = agi[att] + 160 - agi[tgt]`. t < 0: miss. t >= 256: hit. Otherwise hit if `rnd(200) < t`. Equal agility = 80%.

**Magic hit** (6b:6f35, R): same with intelligence and 100. Equal intelligence = 50%.

**Magic and item damage** (6f:7cc3, R): exactly the table amount. No variance, critical, defense or caster stat. HP floors at 0.

**Healing** (6f:6fb8, R): HP = min(max HP, HP + amount), also clamped on 16-bit overflow.

**Buffs** (R)
- Attack: `+= base >> 2` (6f:73b5). Defense, one member: `+= base >> 2` (6f:7429). Defense, all: `+= base >> 1` (6f:741d enters past one shift). They stack; on overflow 65535.
- AP: `+= 4` or `5`; if the result has bit 7 set, 128 (6f:735f). Takes effect from the target's next turn.
- Slow: agility = max(0, agility - 5) (6f:7532).
- Stat items: 16-bit add, on overflow 65535 (6b:712f). AP item: 8-bit add, no clamp (6b:7122).

**Critical counter** (6b:6f95, R; relevant when porting physical damage): one global byte, self-mod operand at 6b:6f9c. If c >= 50 and rnd8 < c - 50: critical, c = max(0, c - 100). Otherwise c += rnd8 & 7. Critical = x4 for party, + half for enemies.

**Escape** (6f:6b9c, R): `T = max(0, level[slot 0] - (4*$35a8 + 12))`; success if `rnd(25) < T`. Failing still costs the turn's AP. Script hook $30 can replace the roll (6f:6b81).

**Distance score** (70:78f3, T): per living opponent take the larger of the horizontal and vertical gaps d; add d for d < 2, 2 for 2-3, 3 for 4-7, 4 for 8-15, 5 for 16+; cap 255. The vertical gap uses the target's *width* ($e983, 70:7918), harmless while boxes are square.

**Level from EXP** (70:6030, R):
```
level = 1; need = 20; i = 0
while exp >= need and level < 140:
    level += 1
    need += STEP[i]                    # 70:60a6 low, 70:613a high
    if slot != 0: need += 5 * level    # uses the new level
    i += 1
```
STEP begins 30, 40, 60, 70, 85, 100, 130, 150, 200, 250.

**Level-up gains** (70:6a30, tables 70:6b5b, R): each gain is 1 + rnd(n).

| | int | attack | defense | max HP | agility |
|---|---|---|---|---|---|
| n, slot 0 | 2 | 8 | 6 | 10 | 3 |
| n, slot 1 | 3 | 4 | 6 | 8 | 2 |

Max HP caps at 999 and current HP rises by the same amount. AP +1 when the new level is a multiple of 4.

## 4. Open questions
1. (Solved) Beams: see `mark_beam_path` in `src/rules/actions.cpp`. They travel straight up (party) or down (enemies) from the caster. The $24 beam's width comes from the wrong sprite's flags (70:7c37 uses a Y clobbered by 70:7d05).

The C++ in `src/rules/` has been compared with the original turn by turn. Where this map and the code disagree, trust the code.
2. `$35a8` is the second operand of a script opcode (6e:6b53) and also script variable $4e. 6e:7cae turns encounters down when floor(level/4) - $35a8 >= 7, so it acts as an area difficulty rank. Values per area not collected.
3. Loss path 6b:79cf -> 731a decodes an encoded party state and rebuilds the party. When that state is saved was not traced.
4. (Solved: `tools/list_game_data.py`) Enemy stats live in script bytecode (records like `ce type d5 05 e0 81 ...`). The snapshot holds only this area's few enemies (bank 73); a full bestiary needs the disc files.
5. EXP/gold values: opcode path into $3487-$348a is read, but this battle awards 0, so nothing confirms it.
6. `$35aa` (enemy count) is also script variable $15, so scripts can read or set it; whether any scripted battle does was not checked.
7. `$35b7` is tested but no direct writer found in banks 68-87; its address also sits in the saved-state list at 6b:747b, so it is a saved setting. "Auto-battle" is inferred from its use only.
8. Traces needed to raise R to T: a multi-member fight with a spell, an item, a status, a kill that ends the battle, and a level-up.

## 5. Event scripts and text (bank 6e)
- Main loop 6e:6073, next command 6e:609d. Position $93, stack $2100 (used: $92), last result $99, thread $97, script bank $2abc,x.
- Commands: below $A0 the game's own (table 6e:6894, from $80 6e:7a3a); $A0-$BB calls, flags, jumps, messages; $C0-$CF constants; $D0-$DF variables; $E0-$F1 arithmetic. `tools/scripts.py` has every length.
- $A1 n says line n. Script group and text group have the same number ($327a).
- $12 n: character n joins, or leaves with bit 7. Command 2 changes area to $263a (area), $263b (room), $263c (entrance).
- Area n is on the disc at n * $40000 + $1000 of the data track. Pointer 3 leads to its scripts, pointer 4 to its text.
- Text: 6e:7d18. Letter groups at 71:6e74, item names at 71:65c8.
- Debug menu: bit 7 of $2086 (found by the writers of tcrf.net). Known original bug, also from there: starting the slot machine with 100-199 gold makes the money underflow.

## 6. Walking (bank 6d) and encounters (6e:7c94)
- 6d:69ec where a step leads (way in A, carry = blocked). Tile test 6d:6cc1: map byte & 8 is a wall, then people (6d:62d3).
- 6d:6432 pixels this frame: (speed + rest) / unit, at most 8; three quarters of the speed on diagonals. Unit is stored in the code at 6d:6458.
- 6d:6909 / 6d:6600 the trail at $e318/$e328 (head $2ff4) and following it. 6d:63d5 lines it up on arrival.
- 6d:6314 camera on arrival. Scrolling itself: 6d:6092-61d3.
- Speeds: $322d normal, $40 with button I held. The English patch removed the debug check in front of that (6a:60af), so running works for everyone.
- 6e:7c93 steps since the last battle; $35a9 ground, $35a8 rank.

## 7. Save file and menus
- 6b:72a4 packs the game at A:X, 6b:7324 unpacks it (carry = checksum right). Tables of fields: 6b:7427 (whole bytes) and 6b:7481 (few bits each).
- Files in backup memory: EMEDORA.01 to .05, 274 bytes each, and EMEDORA.0Z for options ($2085-$2088: last file, switches, $88 text and walking speed).
- $348d is the place name shown in the file list (names at 71:6bcf), $2635 the minutes played.
- Menus: 6d:763c waits for a choice; the list of places is at $ec54 + $3251. 6d:76bc moves the cursor, up to 63 tiles, wrapping at 64.
- Main menu 6a:6256. Holding button II while the game starts opens a menu of saves.

## 8. Map and figures
- The map is $2f4f x $2f50 squares of 16 x 16 tiles. The list has two bytes per square: $FE and up fill it with one block, others point to packed data (64-byte window, optional ninth bits). Its address sits in the code at 69:662c, 6632 and 6636; the table of 2 x 2 tile blocks at 69:650c, 6512 and 64ea. Story changes: $2f5d-$2fbd, count $5d.
- Tile on screen: number + $54, look & $F1 + $55 (69:638b). Camera in tiles $46 and $48, in dots $25 and $26.
- Figures: list from $2c5d, picture $2ca1, flags $2cc1 (bits 0 and 4 hide it), place $2d01-$2d61, set $2d81. 68:5c98 turns them into sprites and leaves out what is beside the screen.
- Slot machine 69:629a (only loaded while playing): prize 0-5 in $2cfa.

## 9. Films
- Programs 20, 23-25, 27, 28, 2a, 2e, 31, 34, 37, 3a, 3f-41, 44, 47, 49-4e, on the disc at n * $40000 + $1000, loaded from bank 68. Pictures are in the programs between. Event script command $4F n starts program n.
- A film's end names the next program: 1 back to the game. Opening: 27 (makers, title), 23, 25, and round again. 0 is no program. 44 leads to 47.
- Addresses are for most films; 23, 28, 2a, 3a, 44 and 47 differ (`film_layouts`).
- Each frame 68:4190 runs up to 32 tasks by priority: next $2632, priority $2654, routine $2676/$2695, rest $26d6, own bytes from $2716.
- Script loop 68:5684, table 68:56cc (even numbers 00-40, FF ends), position $8a. Animation loop 68:5168, table 68:51c1, position $51.
- Figures: slots $53, animations $63; moved at 68:5401, drawn at 68:5501. Fades from 68:4a6d: shown colours $3400, wanted $e263, running $e261.
- Pictures: size, kind (bit 6 figure, bits 0-1 depth), count, then packed like the text. Unpacker 68:4341. Picture memory 68:4257/42b9.
- Colours and backgrounds "from the store" come from the voice chip's memory. Speech and music are one disc track.
- Subtitles: a separate script in bank 87 (film 25: commands $eb06, text from $fa87), timed in frames since the track began. Hook 69:6b8b (others in `film_subtitles`), every frame. Clock $e97e, track $e982, script position $f845, letters $f21b, widths $f5db.
- Mouths: flags from $e686 (3a: $e692). Loader task 68:4609. Backgrounds are stored as differences. $4062/$406f freeze the figures. Sprite list address: operands at 68:43dc/43e1.
- Film 37 copies its next subtitles from bank 7f while the disc is still loading over it, so its loading must not be sped up.

## 10. Letters and windows (bank 6c)
- Text loop 68:504d -> 71:6000; codes below $20: table 71:607e. Style $2b5b: bits 0-1 font (0 normal, 1 small, 2 narrow), bit 7 bold.
- Fonts, 10 bytes a letter from $20: normal 6b:7aa8 (widths 6b:7eb8+c, bold hints 6b:7e48+c), narrow 6c:699c (widths 69:7483+c). Small: System Card bank 1, digits 6c:68b1. The slot machine is loaded over the normal font.
- Pen $73/$74 in steps of 4 dots, rest 0-3 dots at 68:5ec6. Window $77-$7a: left, top, width, height in tiles.
- Letters are painted into tiles from a pool: pages $2ff5, used bits $3035/$3075, count $30b5. Pages come from $2da1/$2e01.
- Colour: operands at 6c:6210, 621d, 622a (0 = bit on, 3 = off). $84 bit 5: see-through paper.
- Frame: nine tiles from $311f/$3120, order 2 3 4 / 5 1 6 / 7 8 9. The map behind a window is kept in video page $7b.
- A word goes to the next line if x + width > 4 * (2 * window width - 1).

## 11. Tasks and people
- Tasks: 38 columns; list $2644, priority $266c, resume $2694/$26b9 (even/odd), bank $26e0, sleep $2706. A task gives way at 68:54c4.
- Waiting commands: 6e:66dc puts the return address and the script's place into the task; 6e:670a restores them.
- Person: x $2752/$2778, y $279e/$27c4, habit $28ce, way $28f4 (bit 6 scripted, $38 react), figure $298c. Script number -> task: $ed54.
- People: start 6d:6ddc, each frame 6d:6df4, step 6d:670a/6731. Leader 6838/6877/6897, follower 641e. Habits, table 6d:6efa: 0/3 look back, 1/4 stroll, 2 watch leader, $15 statue, bit 6 appears off screen.
- Masks: pieces $e3f8-$e6f8, outlines 6b:65fa, tile heights $f400. Drawn by 6b:61bf, freed next frame by 6b:6053.
- Fade: 69:6ca2, colours $f000 -> $3600, tables 6dad (black), 6ded (white).

- $206e: which bit of the ground means a wall. 6d:6d02 (someone joins the party on the map) sets it to 8 every time; films wipe it.

## 12. Music and sound effects
- Driver: System Card bank 2. Timer interrupt e6cc -> e6e8 -> effects cd12, music c2ef. Functions: e0d8, number in $ff, parameters $f8/$f9; the game's wrapper is 3b24.
- Area header pointer 6 (offset 18: bank, address) leads to six addresses: songs, envelopes, vibratos, bends, drums, waves. Mapped at 8000-bfff (22eb/22ec). Loaded by 6c:79f8; 6c:7a61 plays a song.
- Song: a byte of channel bits (bit 7 effect, bit 6 first wave from 22e2), then one track address per channel. Music and effects are separate groups; an effect hides the music's channel while it plays.
- Track bytes: 00-cf notes (high half 0 rest, 1-12 C to B), d0-ff commands: src/rules/music.hpp.
- State: 22d0-22dc list addresses and timer, 22df groups, 22e1 requested song (bit 7 none), 22ee-248a music, 248b-2615 effects, six bytes per value.
- A beat is 96 ticks: 96 * tempo ticks a minute. The game starts with tempo 76. Waves 0-44 and envelopes 0-15 are the card's, higher numbers the area's.

## 13. Starting without a System Card
- The disc's own start program is in its first data sector, loaded to $2800 and entered at $2b26. It compares the disc's label with the card's copy at 1f:1fb6, reads the program named in the second sector (at $3000) and jumps to it.
- The game never asks the card for a Japanese letter. From the card it takes: small letters (bank 1), note, tempo and envelope tables and 11 of the 45 waves (bank 2), and the version.
- Routines the toolkit lacks: ad_write e039, ad_play e03c, bm_format e048, 16 bit multiply e0c3, memory check e0de.

## 14. The core loop (bank 68)
- One pass: 40a1 waits for the frame, 40a4 buttons, 5446 runs the tasks, 6b:6053 removes the masks, 4ccf sorts the figures, 5c3c makes the sprite list.
- Tasks in the ordinary game: 38, chain $2644, priority $266c, bank $26e0, pause $2706 ($ff stopped), resume $2694/$26b9. In films: 32, chain $2632, switcher 4190, rest 420e, wait 4158.
- Frame interrupt 40da: colours, pads, clock $2635, scroll latched at 4157, counter $2241. Run+Select for 30 frames resets.
- Held directions repeat after 20 passes, then every 10.
- Bank calls: 4003+3n, return at 48b9, pile $2f29, depth $3c.
- The time taken by 47be, 4582 and tile loading matters: it shifts step animation and the random numbers of a fight.

## 15. Menus
- 68:500a prints the string after the call; its codes are explained in src/port/menu_screen.hpp.
- Per task: $29fe who asks, $2a24 the answer (bit 7 back, bit 6 edge of a list). $ec54+[$3251]: number of choices, then x,y pairs.
- $3121: open windows, places at 6c:77c2. 68:4a64 cuts the people behind windows again; needed after every window.
- $ebd4: item list, $3250 its length; 6a:6a26-6a2b rows, kinds, first, worn, last, owner.
- 6a:62b1: the main menu's screens. 6a:67e7: where Status finds its numbers.

## 16. The picture of a fight
- Fighter task: order $2752 (0-7 step, 8/9 sparks, 10 defeated, 11 hit, 12 appear, 13 shake, 14 thrown back, $ff none), who $272c, look $2836. Looks: table 70:6ee2. Shades 70:701b, sparks 70:6fa6.
- Effects running: $35e2. Table 70:7d53, five bytes each: action, size, pictures (2), frames. Holding button I shortens them. Flight: two dots a frame along the longer way, plus an arc.
- Arrow task 70:7e8e, action points as a picture at $0d40, drawn to $0d00. Panel rows 6d:78c2, highlight colours 6d:782f.
- Player's turn 6f:6447, path 6f:686a, Formation 6f:6d22, Orders 70:72aa.

## 17. Slot machine and shooting gallery
- Film programs 81 and 80, using the film core at its usual addresses.
- Objects: list $2d5e, frame $2de2, look $2e22, x $2ea2, y $2f62, palette $2fe2; $2b more in program 80. Gold: $ffd1.
- Slot machine: $2cf6 reels stopped, $2cfa prize, $2d0b reels standing.
- Shooting: $2cdf state, $2cde swing, $2cdd power, $2ce2 shots left, $2d28 hits, $2d35 prize. Prizes: 30000, 10000, 3000 (5, 4, 3 alike), 500 (no miss), 200 (one miss).
- A mistake in the original: the first kind's hit count isn't cleared before counting.

## 18. What still runs as original code
Build with the current sources and set `ED_STRICT=<file>`: every original instruction that runs is counted and written there (`src/port/original_code.hpp`).

Build 22 removes the background-figure code that dominated the walking and conversation traces from build 21:
- `68:488b` is now a C++ dynamic bank-call wrapper. It was compared with the original 25 times.
- `6b:6053` releases deferred mask chains through `Scene::forget_old_masks`; this exercises the `61ae` piece-chain cleanup and mask-sheet allocator release.
- `6b:6097` builds a masked figure's cover-piece chain through `Scene::outline`; this also replaces the internal `606c` cleanup and `6707` page allocation path.
- `6b:61bf` checks a masked figure against the map through `Scene::look_behind`; `Picture::draw_mask` replaces the `621b/6335/6369/64ac` VRAM-writing chain. The final VDC read address is restored as well.
- Both figure entry points begin with `BBS0 $84`. The C++ routines now check the corresponding work-RAM byte at `F8:0084` and leave the original path in control when it is busy. The first randomized comparison exposed this missing guard (9 mismatches in 90 figure-outline comparisons); the guard removed all of them.
- Differential matrix used four genuine 2 MiB snapshots exported from `gy1.pcec`, `graveyard.pcec`, `w090880.pcec` and `w098591.pcec`.
- Figure outline: 2,000 trials across two seeds; 470 C++ executions compared, 1,530 calls deliberately left to original code, 0 mismatches. Inputs varied all 16 cover records, both populated figure indices, masked/unmasked flags, busy/free entry states and frozen-stage states.
- Look behind one: 2,000 trials across two seeds; 441 C++ executions compared, 1,559 original fallbacks, 0 mismatches. The matrix explicitly injected 239 shape-6 pieces with the busy guard clear; these correctly declined to the original implementation. Masked/unmasked, busy/free and frozen-stage cases were also exercised.
- Deferred mask cleanup: 2,000 trials across two seeds, 2,000 comparisons, 0 mismatches. The test moved 6,378 valid figure chains into the old-mask list; 1,020 active-cleanup cases and 980 busy/no-op cases were exercised.
- Full scene and map pipeline: `look behind` 2,000 comparisons; `clear stage` 2,000; `restore stage` 1,998 (2 original fallbacks); `list sprites` 1,000; `draw everything` 1,000; `set up map` 998 (2 fallbacks); `set up map again` 998 (2 fallbacks). All reported 0 mismatches.
- Supporting figure/tile routines: `sort figures` 1,000; `reserve tiles` 980 (20 fallbacks); `release tiles` 1,000; `add figure` 1,000; `remove figure` 986 (14 fallbacks). All reported 0 mismatches.
- Comparisons cover persistent figure state, piece chains, deferred-mask lists, mask allocator state, working RAM, VRAM and CPU return state. Deliberate fallbacks are checked for no partial C++ mutation before the original routine takes over.
- Fresh native Build-22 live runs: walking reached frame 131,805 (5,203,296 rule steps); conversation reached frame 135,645 (10,729,693 rule steps). Both recorded **zero original game instructions**, zero rule mismatches and zero unchecked rules. The System Card still runs, as expected.

Recounted at the end of build 22 (original instructions in one scene, before and after):
- Walking, talking, menu, shop, inn, storehouse, armour shop, a fight and its three endings: 0. All of these ran 3,000 to 14,000 at the start of build 22.
- 48 areas entered one after another: 0, but for one entrance that only the test tool uses.
- Build 23, after a player's list of 1,178 places from 55 minutes: items in fights and from the menu, naming in messages, escaping, being defeated, the menu on the map, the map screen (`6c:721c`) and most story commands of that list. Fights with random use of items: 0 to 6 instructions before the last fixes, 0 expected.
- `connecting_story.hpp` and `connecting_map.hpp` hold them. One tile of the map screen has to take 57,000 cycles, or the map scrolls faster than in the original.
- Of that player's list still original: about 240 stretches of the ordinary program (the start `68:4000-409a`, `6a:6000`, title `73:6015-67b3`, portraits `69:75c2-7719`, subtitles of speech `71:794f-7f41`, `69:7ad6`, `6b:7971-7eca`), and the films.
- Build 24: the start, title, new game, save chooser, portraits and speech subtitles (`connecting_start.hpp`), the core of all films (`film_core_moved.hpp`), their effects and both mini games (`film_scenes_moved.hpp`). A new game, all films and the scenes above: 0 to 1 instruction; see `moved_routine.hpp` for how a film's routine is recognised at any address.
- Of the numbers 20 to 4e, 21, 22, 26, 29, 2b to 2d, 2f, 30 and 3d are picture files, not programs.
- Speed in the Windows version: the disc files were checked and opened again for every sector (75 a second with music). Under Wine that took most of a picture's time. They stay open now, and are checked every ten seconds.
- `src/port/connecting_menus.hpp` holds the pieces for menus and fights, `shimmer` there the colours that change by themselves.
- A mismatch "script command (F8:0093 is 67, C++ says 65)" in verify runs comes from the test tool: its waiting command `b2 00` is changed by the tool while the check is under way.
- The connecting-call check on the handover's complete strict recordings reports 317 right, 5 known intentional differences and 0 unknown. The table remains in `src/port/connecting_routines.hpp`; `tools/make_entries.py` builds it and `tools/check_calls.py` checks it.
- The `Game > Original code` setting is now connected: `Allow`, `Report` (default), and `Stop`. `Report` writes each newly found location to `data/original-code.txt` and shows it for three seconds. `Stop` pauses at the first original-code stretch and ends the run when the player dismisses the notice. In headless runs it ends with a diagnostic instead. `Allow` does not collect or report these locations unless `ED_STRICT` is explicitly set.
- The battle turn menu's AP getters at `6f:64be` and `6f:64c3` are now C++ (`points_left`, `points_left_if_known`). The second preserves the original `CMP #$ff` N/Z/C flags. Live comparison: 5 and 161 calls respectively, zero left-to-original cases. This removes the shared `6f:64ca` RTS path as well.
- A short `ED_SOAK=17` verify battle ran 31 turns with zero rule mismatches and zero unchecked passes. It exercised action ids `$12` (confuse), `$24` (lightning), `$28` (freeze) and `$29` (sleep). This is useful coverage, not proof of every spell, item or status path.
- Forced outcome tests (`fightend.py verify`, seed 5) now cover all three exits. Victory returned to area `0d:1b03`, awarded 777 gold and 42 EXP to the first recipient, and ran the level-up path; defeat returned through the loss recovery path to `16:1b02`; escape restored the party and returned to `0d:1b03`. Each run reported 0 rule mismatches and 0 original game instructions. Each ended with 8 pending/uncompleted rule checks, so these are focused outcome checks rather than exhaustive proofs.
- Runtime checks using the saved menu scene: `Allow` created no report; `Report` logged six locations and 30 instructions; `Stop` ended before the first original instruction at `6d:7662` could execute. The desktop pause overlay is implemented in the toolkit consumer patch but was not built or tested here because SDL3 is unavailable in this environment.

## 19. Shops, inns, storehouse (bank 6e)
- The conversation is a script: buying, selling and storing are shared sub-scripts of an area ("new shop list"). Its commands: 6a-6c the list, 68 money, 5d and 6d who, 4e what to sell, 49 and 57 storehouse and bag, 58 and 4b equip after buying, 62 and 61 hide and show the map, 3f a night at the inn.
- A command that asks starts a task (68:4b16), adds one to $20a1, and the task leaves its answer on the script's stack ($2100 + $2092): $ff back, $80 none or too dear, $81 worthless.
- On offer: numbers $ebd4, prices $ebe4/$ebec, places in the bags $ebdc. Selling pays price * $3283 / 256: 128 in most shops, 192 in one.
- $20ac counts the texts filled in for the code 1a: pointers $edde/$ede4, text from $e200.

## 20. The picture
- `src/rules/picture.hpp` explains tiles, figures and colours. The toolkit still counts lines and gives the frame and line interrupts; `ED_PICTURE_CHECK=1` compares every line with the toolkit's own drawing.
- Films show their subtitle bar with see-through parts that use up the 16 pieces a line can have. Without that limit the picture shows behind the bar.

## 21. Save list and the frame of a fight
- Save list: tasks 6b:759c (load) and 762d (save), started from 6a:7bfd / 7bec. The running game waits packed at $FE00. Moving the cursor unpacks that file over the party, so the panels at the left show it ($77a9: which one).
- Backup memory: src/rules/backup_memory.hpp. Our version is quicker: each of the card's routines waits for the screen twice.
- A fight is the task 6f:601c. $6000 flashes left, $69d4 step of the curtain, $62f5 enemies still to come, $eb57 the party's types from before, $35b6 result (1 won, 2 lost, 3 escaped).
- Messages: 68 gold, 69/6a EXP to go, 01 earned, 00 defeat, 42 came to, 08-0e a new level. 70:6b73 is 1 once the level window is open.
- Losing brings back the game that was packed at $FE00 when the area was entered; clock and options are kept.
- Collision view: people are the list at $e300 (length $2fe8), sizes $27ea and $2810 in tiles; walls are the map's look & $206e.

## 22. From area to area
- Task 69:668d. Wishes: $263a area, $263b room (0: chosen by script group 0f from the entrance), $263c entrance, $263d kind of change. $2643: the area in memory. Scripts 28 and 29 of group 0e belong to the way of leaving, scene 1 of the room builds it, scene n of the entrance (4b after a fight or a load) places the party, 26 runs on arrival.
- Transitions 69:685c, twice the kind plus 1 for coming back: 0 black, 1 white, 2 at once, 3 and 4 only the scenery, 5 and 6 half dark. $29b2/$29d8 keep the caller's address. $20ad counts running fades.
- Disc: area n begins at sector n * 128 + 2; $3c28 has the number of sectors. The first 80 go to bank $73 on, the rest into the voice chip's memory.
- Sets of tiles and figures may have numbers up to 255.

## Two languages

The Japanese original and the English translation differ in 1,599 of the 49,304
sectors of the data track. The music and voices are the same. The launcher keeps
the Japanese version of those sectors in `data/japanese.dif` (`src/rules/disc_difference.hpp`),
made on the player's machine, and `src/port/two_discs.hpp` lays it over the English disc.
Which language runs is read off the disc itself: byte $41102 of the data track.

Most of the code is the same. What the translation changed:
- letters: its own fonts, letter pairs and widths (banks $69, $6B, $6C), the printing at 68:51xx;
- menus, lists, shops and the victory text, laid out for those letters (6A, 6C, 6D, 6E, 6F, 70);
- names and messages (71);
- subtitles, with a call in the frame interrupt (68:40xx) and in the sprite list;
- button I hurries effects along in fights (6C:7F3F).

Both languages run in C++. Where the two differ:
- `language::either(english, japanese)` picks an address or a size; `menu::Text` holds both places of a string.
- `src/port/japanese_routines.hpp` has rows for routines whose first bytes differ, mostly only in the
  address of a text. Their names begin with "jp: ", which keeps them out of the English version.
- Letters: `letters::in_japanese` (twelve dots wide, eight, and the menus' small ones). A byte from
  $20 to $7f or $a0 to $df is a letter by itself, all others are Shift-JIS. The System Card's
  letters come from `card::twelve_dots`.
- Messages: `Storyteller::step_in_japanese`; the menus' strings: `Screen::print`.
- `ED_ORIGINAL="name,other*"` leaves routines to the original code, to find one that is wrong.

In-game saves have the same layout and the same meaning in both languages. Quick saves
belong to one language.
