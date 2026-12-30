/*
GAME_MODES.H

The game modes layer (docs/modes.md): a rule set laid over a game engine, as
the gametype's further options say (the 16 bytes past the PC options,
network_rules.h: a mode byte, Hardcore, and each mode's own). The modes are
OpenCE's game types, played by their version 35 rules so that a game means
one thing on every machine: SWAT (no shields, a headshot kills) and Hardcore
(no motion sensor, no aim assist, a kill restores the killer) and
Headhunter (King of the Hill whose dead drop skulls to bring to a hill:
port/linux/game/headhunter.c), Gun Game (one weapon each, a kill for the
next) and Infection (humans against zombies, whose kills turn).

The options reach the game as the network game's variant does
(network_game_manager.c: the host's own, a client's from its host's record)
and are read here by everything that plays by them: the variant's overrides
at the game's start, the damage and kill rules, the HUD and the aim. With
no mode and no Hardcore, nothing here changes the game.
*/

#ifndef __HALO_GAME_MODES_H
#define __HALO_GAME_MODES_H

#ifdef HALO_GAME_BROWSER

struct game_variant;
struct game_variant_options;

/* the further options' size (network_rules.h's NETWORK_RULES_EXTENDED_OPTIONS_SIZE) */
#define GAME_MODE_OPTIONS_SIZE 16

/* the game's further options: set as its variant is (NULL: the defaults,
a game without them), sanitized; and what they are now */
void game_mode_options_set(byte const *options);
byte const *game_mode_options_get(void);
/* the further options of a game type that has none of its own */
void game_mode_options_default(byte *options);

/* the mode the game plays now (NETWORK_RULES_MODE_*: SWAT on the Slayer
engine, Headhunter on the King engine; none on any other, or with no
options), and whether Hardcore is on
(any engine but Bomb) */
long game_mode_active(void);
boolean game_mode_hardcore(void);
/* the game's starting grenades of a kind (_unit_grenade_human_fragmentation
or _covenant_plasma): its further options' byte, 0 for the game's own count,
else one more than the count (game_engine.h's _starting_grenades_game) */
byte game_mode_starting_grenades(long grenade_type);
/* the modes a game of the variant and options needs of every machine
(NETWORK_RULES_MODES_* bits; network_rules_modes_needed) */
unsigned long game_mode_needed(struct game_variant const *variant, byte const *options);
/* the kind byte of a listing (version 37) for the variant and options */
long game_mode_kind(struct game_variant const *variant, byte const *options);

/* the variant's forced settings at the game's start, on every machine
(SWAT: no shields), on the game's own copy of its variant */
void game_mode_variant_overrides(struct game_variant *variant);

/* SWAT (the host): whether a shot of the damage category on a player's
head kills, as if the damage could cause headshots */
boolean game_mode_swat_headshot(short damage_category);
/* Hardcore (every machine): no motion sensor, and no aim assist (neither
autoaim nor magnetism) for any input device */
boolean game_mode_hides_motion_sensor(void);
boolean game_mode_no_aim_assist(void);
/* Hardcore (the host): a player's kill of another restores the killer
(game_engine_player_killed) */
void game_mode_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire);

/* ---------- the layer's shared rules (docs/modes.md, "The layer")

What the modes and the Bomb game types have in common is asked here, and
the game's engine code calls only these: a mode's game on its map, its
tick, what a player starts with and is given by the host, what a unit may
pick up, the damage of a kill, and how teams change. With no mode and no
Bomb game type each one does nothing and answers as the plain game does. */

/* the game on its map (the scenario is loaded): the mode's own state, and
what the map makes of its rules, on the engine's copy of the variant */
void game_mode_new_map(struct game_variant *variant);
/* the game's tick, after its engine's: the host's upkeep of a mode's
players (their given weapons) */
void game_mode_update(void);
/* loadouts: a custom loadout was given to the unit (a melee-only Bomb
game's sword goes on top), and a player's unit is spawned and equipped (a
mode's own weapons in place of it all); the host's */
void game_mode_loadout_given(long unit_index);
void game_mode_player_spawned(long player_index);
/* host-given weapons: the unit's weapons gone and one of the definition in
its hands (the host's; FALSE when it could not be made or held), and
whether the layer is giving one now (its own gifts pass its pickup rules) */
boolean game_mode_give_weapon(long unit_index, long definition_index);
boolean game_mode_giving_weapon(void);
/* pickups, on every machine (the host decides; a client applies them to
its own player so it predicts nothing its host refuses): whether the unit
may take the weapon, by the mode's rule */
boolean game_mode_allow_pick_up(long unit_index, long weapon_index);
/* the damage category of the kill being counted (objects/damage.c, around
game_statistics_record_kill; NONE when none is), for the kill rules of
game_mode_player_killed */
void game_mode_kill_damage(short category);
/* team change (port/linux/game/team_change.c): whether a player's change
waits for their next respawn or the next round, so a round plays out (the
Bomb game types), and whether players may ask for one at all */
boolean game_mode_team_change_waits(void);
boolean game_mode_team_change_allowed(void);
/* traits: a player's by what they are in the game. A Bomb game type's come
from its engine (game_engine_bomb.c: a client's from its host's TRAITS, and
jump, gravity and melee reach only with bomb_movement on both ends), a
mode's from the mode (Infection's zombies: their shields, below). Whether
the game plays by traits; a player's damage scale from one player to
another; and a player's jump, gravity and melee reach multipliers (1 for
none) */
boolean game_mode_traits_active(void);
real game_mode_damage_multiplier(long damaging_player_index, long damaged_player_index);
real game_mode_jump_multiplier(long player_index);
real game_mode_gravity_multiplier(long player_index);
real game_mode_melee_reach_multiplier(long player_index);

/* a mode's own state in place of its engine's (Infection's, in Slayer's):
the size written, 0 for none; and whether the mode took the read (read:
whether the state was one to take) */
long game_mode_network_state_write(byte *buffer, long size);
boolean game_mode_network_state_read(byte const *buffer, long size, boolean *read);
/* whether the mode keeps the engine's scores itself (Slayer counts no kill
and ends no game at a score), and ends the game itself (not the engine's
"one team left", nor the time limit's own end) */
boolean game_mode_owns_scores(void);
boolean game_mode_ends_own_game(void);
/* the ticks of the game's time limit played so far (the game's time, but in
Infection the active round's) */
long game_mode_time_played(void);
/* whether a player won, where the mode says: TRUE, FALSE, NONE for a game
nobody won; GAME_MODE_NO_VERDICT where the engine says */
#define GAME_MODE_NO_VERDICT (-2)
long game_mode_did_player_win(long player_index);
/* a dead player's respawn time in ticks, given the game type's */
long game_mode_respawn_ticks(long ticks);
/* whether the mode sets the teams itself (no auto team balance) */
boolean game_mode_sets_teams(void);
/* a player's shields by the traits: FALSE for none, TRUE for shields,
NONE where the game type says (a mode's rule over a Bomb game type's) */
long game_mode_player_shields(long player_index);
/* what a player may not do: pick up grenades and equipment, take a seat (a
unit's player), let go of a weapon */
boolean game_mode_refuses_equipment(long player_index);
boolean game_mode_refuses_seat(long unit_index);
boolean game_mode_keeps_weapon(long player_index, long weapon_index);
/* the mode's scale of a player's melee damage (the host's) */
real game_mode_melee_damage_multiplier(long player_index);
/* whether a unit's melee blow at a rider strikes the rider, not the
vehicle it rides (Infection's zombie with its skull at a human) */
boolean game_mode_melee_strikes_rider(long unit_index, long rider_index);
/* a flag weapon the mode may delete in a game (Infection's skulls) */
boolean game_mode_can_delete_flag(long weapon_index);
/* Infection, as this machine has it (the automated network test logs it):
a player's role (network_rules.h's NETWORK_RULES_INFECTION_*; NONE when the
game is no Infection), the round's phase and the player's score */
long game_mode_infection_report(long player_index, long *phase, long *score);

/* Gun Game, as the game has it now (the automated network test logs it,
port/linux/game/network_test.c): the weapon list's length on this map (0
when the game is no Gun Game), and the weapon definition of a player's
level (NONE with no list) */
long game_mode_gun_game_levels(void);
long game_mode_gun_game_weapon(long player_index);

/* the built-in game types of the layer (SWAT, Hardcore, HC CTF, HC Oddball,
HC King, Headhunter, Team Hunter, Gun Game: the names game_engine_get_variant_by_name
knows, "swat", "hardcore", "hc_ctf", "hc_oddball", "hc_king",
"headhunter", "team_headhunter", "gun_game", "infection"), in their order after the
Bomb game types: each one's PC options (the variant's defaults, and SWAT's
loadout) and further options */
#define NUMBER_OF_GAME_MODE_BUILTINS 9
struct game_mode_builtin
{
	char const *name;
	wchar_t const *title;
	struct game_variant *(*build)(struct game_variant *variant);
	/* (the mode and hardcore of its further options) */
	byte mode;
	byte hardcore;
};
struct game_mode_builtin const *game_mode_builtin(long index);
/* the built-in of a name (its index), or NONE */
long game_mode_builtin_named(char const *name);
/* a built-in's PC options and further options */
void game_mode_builtin_options(long index, struct game_variant const *variant, struct game_variant_options *options,
	byte *modes);
/* the further options a built-in's name gives (the defaults for a name
that is none of the layer's) */
void game_mode_options_of_builtin(char const *name, byte *modes);

#endif

#endif
