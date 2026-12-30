/*
NETWORK_RULES.H

The distributed netcode's rules that need no game to decide: what a client
does with the host's word on its own player standing on an elevator, which
datagrams are near enough in time to be taken, the bytes of the aim assist
policy message and of a player's input entry, which device a player aims
with, and what versions 33 to 38 changed (the game settings record's size by
the host's version, the gametype's further options, the host's shield effects
message, how near a static target's copy must be), and the layouts those
versions' facts make, which a signed legacy table extends for newer versions
(delta.h, "layouts"), a host's budget for its client machines' lobby
messages, and which machines a host's limit on machines of one address
refuses. network_distributed.c asks. Nothing here has
a dependency but the C library and delta.h's numbers; multi-byte values are
little-endian, as on every machine the game runs on.
*/

#ifndef __NETWORK_RULES_H
#define __NETWORK_RULES_H

#include <stddef.h>
#include <stdint.h>

struct delta_layout_fact;

/* ---------- constants */

/* how far (world units) the host's word on a client's own player may be
from where the client had it before the client moves it there */
#define NETWORK_RULES_LOCAL_CORRECTION_TOLERANCE 3.0f
/* how much of the height of that error a client discards while its player
stands on the same elevator as when it was recorded: the platform's travel
over a round trip */
#define NETWORK_RULES_ELEVATOR_PHASE_TOLERANCE 4.0f
/* the ticks a biped's elevator counter is set to on each tick that finds it
on an elevator (bipeds.c) */
#define NETWORK_RULES_ELEVATOR_CONTACT_TICKS 60

/* how far (ticks) the stamp of a datagram may be from the latest taken from
its sender, either way: 15 seconds of the game's 30 ticks a second */
#define NETWORK_RULES_TIME_WINDOW_TICKS 450

/* a distributed message's header: the message header word (size in bits
4 to 15, type in bits 2 and 3, flags in bits 0 and 1), the kind, the number
of entries and the sender's tick */
#define NETWORK_RULES_HEADER_SIZE 8
#define NETWORK_RULES_MESSAGE_TYPE_DATA 2

/* the host's policy on aiming assist for mouse and keyboard (message 90,
reliable, to a client): the header, then whether to block (0 or 1) as a
16-bit value and 16 bits that are 0 */
#define NETWORK_RULES_AIM_ASSIST_KIND 90
#define NETWORK_RULES_AIM_ASSIST_SIZE 12

/* a player's input entry in the host-bound message: its first 12 bytes, then
the 32-byte action and the buttons of four ticks (52 bytes in all) */
#define NETWORK_RULES_INPUT_HEAD_SIZE 12
#define NETWORK_RULES_INPUT_SIZE 52

/* ---------- prototypes/NETWORK_RULES.C */

/* whether a biped is in floor contact with its elevator: not in the air,
and its elevator counter just set (an elevator it remembers after a jump or
a step off is not contact). A support surface is not asked for: that is a
structure BSP's surface, and a biped standing on a machine's floor has none,
so asking for one left every rider out. */
int network_rules_floor_contact(int airborne, int elevator_ticks);

/* (the host) whether a unit rides an elevator, for taking a client's word on
where it is: its biped has an elevator that is a machine, and either that is
moving (its device's position velocity is not 0) or the unit is in floor
contact with it. An elevator remembered alone (after a jump or a step off a
stopped one) is not riding. */
int network_rules_riding_elevator(int elevator_is_machine, int elevator_moving, int floor_contact);

/* the host's word on a client's own player against the client's record of
the same tick: error is the host's position less the record's (x, y, z).
When the record has an elevator (recorded_elevator, -1 for none) and the
player now stands on that same one (current_elevator), the height of the
error is dropped, if the error across is within the correction tolerance and
the height within the phase tolerance (both ends included). Returns whether
what is left is further than the correction tolerance, so that the player is
moved by it (error as changed here); otherwise nothing is corrected. */
int network_rules_elevator_correction(int32_t recorded_elevator, int32_t current_elevator, float *error);

/* a datagram's stamp against the latest taken from its sender (*latest, -1
for none): returns 0 to drop it; 1 to take it; 2 to take it as a message
over the sender's own stream that is further than the window from the
latest, which moves *latest to the stamp (and the kinds' newest seen from the
sender are forgotten). A datagram within the window moves *latest forward
only. A message over the stream is taken whatever its stamp. The distance
is measured unsigned. */
int network_rules_stamp_window(int32_t *latest, int32_t stamp, int from_stream, uint32_t window);

/* whether a client's stamp of the host's tick (a hit report's) is one the
host can take at its tick now: not NONE (-1), not after now, and no more than
maximum_age ticks before it. The age is measured without wrapping, so a
stamp from long before the game began is refused as any old one is. */
int network_rules_report_stamp_taken(int32_t now, int32_t stamp, int32_t maximum_age);

/* writes the aim assist policy message (NETWORK_RULES_AIM_ASSIST_SIZE bytes,
a reliable data message of one entry): block is 0 or 1 */
void network_rules_aim_assist_write(uint8_t *message, int block, int32_t game_time);

/* checks a message that came from the host: exactly NETWORK_RULES_AIM_ASSIST_SIZE
bytes (the header's size too), the data type, kind 90, one entry, block 0 or 1,
the 16 bits after it 0, and (reliable) not from a datagram. Returns whether to
take it, and in *block what it says. */
int network_rules_aim_assist_read(uint8_t const *message, int size, int from_datagram, int *block);

/* the first 12 bytes of a player's input entry: its player (byte 0), the
structure BSP the client has loaded (1), whether this player plays a
network co-op game without friendly fire between players (2: 1, else 0;
always 0 outside co-op), a byte of padding (3: 0), the client's tick (4) and
the latest host tick it has had (8) */
void network_rules_input_head_write(uint8_t *head, int player, int structure_bsp, int no_friendly_fire, int32_t tick,
	int32_t host_time);
/* ... and what a host reads: a value other than 0 in byte 2 is a player
who has declined friendly fire */
void network_rules_input_head_read(uint8_t const *head, int *player, int *structure_bsp, int *no_friendly_fire,
	int32_t *tick, int32_t *host_time);

/* whether the mouse is the device a player aims with, by when (milliseconds,
0 for never) the mouse, the right stick and a touch screen last aimed: the
mouse when the stick never aimed or the mouse moved at or after it, unless
touch aimed at or after both. Before anything has aimed, it is the mouse
only when no controller is connected: a pad player who hasn't touched the
right stick yet keeps the stick's magnetism. Once something aims, a
connected controller changes nothing. */
int network_rules_mouse_is_aim_device(uint64_t mouse_ms, uint64_t stick_ms, uint64_t touch_ms,
	int gamepad_connected);

/* whether the host's policy blocks mouse magnetism now: only in a game in
progress, off the main menu's scene; on the host its own setting, on a client
what the host last said (blocked until it speaks), never otherwise */
int network_rules_aim_assist_blocks(int game_in_progress, int main_menu_active, int is_host, int is_client,
	int host_setting, int client_policy_blocked);

/* ---------- network versions 33 to 38 */

/* the versions that changed what a client does: 34 has shield-only scenery
and devices as static targets (every machine recharges them, a client
reports no damage one of them deals, and an event on a copy made during play
finds the nearest one); 35 has the gametype's further options, the game
settings record 16 bytes longer; 36 has the host's shield effects message */
#define NETWORK_RULES_STATIC_SHIELDS_VERSION 34
#define NETWORK_RULES_EXTENDED_OPTIONS_VERSION 35
#define NETWORK_RULES_SHIELD_EFFECTS_VERSION 36
/* (a host's version not known, as for a game joined by an invitation) */
#define NETWORK_RULES_VERSION_UNKNOWN 0xFFFF

/* the game settings record at the network's 128 machines and 128 players:
11 to 34, and 35 on (the gametype's options grow from 0x1C to 0x2C bytes, in
front of the record's last 4, its local data) */
#define NETWORK_RULES_SETTINGS_SIZE 13120
#define NETWORK_RULES_EXTENDED_OPTIONS_SIZE 16
#define NETWORK_RULES_SETTINGS_EXTENDED_SIZE (NETWORK_RULES_SETTINGS_SIZE + NETWORK_RULES_EXTENDED_OPTIONS_SIZE)

/* the further options' bytes (0x1C to 0x2B of the gametype's options) */
enum
{
	NETWORK_RULES_OPTION_MODE = 0,
	NETWORK_RULES_OPTION_HARDCORE,
	NETWORK_RULES_OPTION_FIRST_ZOMBIES,
	NETWORK_RULES_OPTION_ZOMBIE_SPEED,
	NETWORK_RULES_OPTION_SKULL_DAMAGE,
	NETWORK_RULES_OPTION_ZOMBIE_RESPAWN,
	NETWORK_RULES_OPTION_COUNTDOWN,
	NETWORK_RULES_OPTION_ZOMBIE_SHIELDS,
	NETWORK_RULES_OPTION_WEAPON_ORDER,
	NETWORK_RULES_OPTION_MELEE_DEMOTES,
	/* (a byte of OpenCE's this build leaves 0) */
	NETWORK_RULES_OPTION_RESERVED_10,
	/* Item Options' FRAG GRENADES and PLASMA GRENADES: the grenades of each
	kind a player spawns with, as the count plus one, so the 0 an older
	build leaves is the game's own count (OpenCE's bytes for them). The host
	alone spawns players: a client reads them and does nothing with them */
	NETWORK_RULES_OPTION_FRAG_GRENADES,
	NETWORK_RULES_OPTION_PLASMA_GRENADES,
	/* (then 3 reserved bytes, 0) */
};

/* the starting grenades bytes' values: 0 the game's own count, else one
more than the count, 0 to 4 */
#define NETWORK_RULES_STARTING_GRENADES_GAME 0
#define NETWORK_RULES_STARTING_GRENADES_VALUES 6

/* the mode byte: OpenCE's game types played on the Slayer engine, and
Headhunter (OpenCE's 46: docs/modes.md) on the King engine */
enum
{
	NETWORK_RULES_MODE_NONE = 0,
	NETWORK_RULES_MODE_SWAT,
	NETWORK_RULES_MODE_INFECTION,
	NETWORK_RULES_MODE_GUN_GAME,
	NETWORK_RULES_MODE_HEADHUNTER,
	NETWORK_RULES_NUMBER_OF_MODES
};

/* whether this build plays Headhunter (port/linux/game/headhunter.c, with
the modes layer). It needs nothing of the other machines: a build without
it plays the game as King of the Hill, so it has no bit in the modes a game
needs, and a host of a build without it sends the mode as none */
#ifdef HALO_GAME_BROWSER
#define NETWORK_RULES_HEADHUNTER_PLAYED 1
#else
#define NETWORK_RULES_HEADHUNTER_PLAYED 0
#endif

/* the game modes as a build says them in its HELLO and WELCOME (Delta Peer's
modes field, docs/delta/peer.md, "Game modes"): a bit a game type it plays by
OpenCE's version 35 rules. A host's game needs the bits of its mode and of
Hardcore (network_rules_modes_needed); a machine without them is refused
(network_rules_mode_refusal). NETWORK_RULES_MODES_PLAYED is what this build
plays: SWAT, Hardcore, Gun Game and Infection where their rules are compiled
in (source/game/game_modes.c, HALO_GAME_BROWSER: docs/modes.md), none
elsewhere (the consoles, which leave such a game with the plain notice) */
enum
{
	NETWORK_RULES_MODES_SWAT = 0x01,
	NETWORK_RULES_MODES_HARDCORE = 0x02,
	NETWORK_RULES_MODES_GUN_GAME = 0x04,
	NETWORK_RULES_MODES_INFECTION = 0x08
};
#ifdef HALO_GAME_BROWSER
#define NETWORK_RULES_MODES_PLAYED \
	(NETWORK_RULES_MODES_SWAT | NETWORK_RULES_MODES_HARDCORE | NETWORK_RULES_MODES_GUN_GAME | NETWORK_RULES_MODES_INFECTION)
#else
#define NETWORK_RULES_MODES_PLAYED 0
#endif
/* the first OpenCE version whose record carries the modes (an OpenCE machine
of an older one reads a record without them) */
#define NETWORK_RULES_MODES_VERSION 35
/* the game engines, as the game's variant numbers them (1 CTF to 5 Race, 6
Bomb: a game type of ours that plays no mode and no Hardcore) */
#define NETWORK_RULES_ENGINE_SLAYER 2
#define NETWORK_RULES_ENGINE_KING 4
#define NETWORK_RULES_ENGINE_BOMB 6
/* the modes a game needs: its (sanitized) options' mode as it plays on the
variant's engine (1 CTF to 6 Bomb) and teams (network_rules_extended_options_mode),
and Hardcore; none on the Bomb engine */
unsigned network_rules_modes_needed(uint8_t const *options, int engine, int teams);
/* whether a build whose HELLO says played (NETWORK_RULES_MODES_PLAYED for
this one) plays a game that needs these bits */
int network_rules_modes_played(unsigned played, unsigned needed);
/* the mode and hardcore of a game, as the modes a game needs say them (the
mode 0 for none) */
int network_rules_modes_mode(unsigned needed, int *hardcore);
/* the further options a host of this build sends: sanitized, and a mode or
Hardcore this build does not play made none (an OpenCE machine plays what
the record says; a game this host cannot play is not sent) */
void network_rules_mode_options_host(uint8_t *options);
/* a built-in game type's further options: the defaults with its mode and
hardcore (spec 7.3) */
void network_rules_mode_options_builtin(int mode, int hardcore, uint8_t *options);
/* the kind byte of a listing or an advertisement (version 37): the mode in
the low 7 bits, Hardcore in bit 7; and the modes a listed game of a kind
needs (as network_rules_modes_needed: the mode on the Slayer engine alone, an
unknown mode none, Hardcore on any engine but Bomb) */
int network_rules_kind_byte(int mode, int hardcore);
/* the kind byte of a game of these (sanitized) options on the variant's
engine and teams: its mode by network_rules_extended_options_engine_mode
(Headhunter's 4 on the King engine, which needs no bit, included), and
Hardcore but on the Bomb engine */
int network_rules_kind_of(uint8_t const *options, int engine, int teams);
unsigned network_rules_kind_needed(int kind, int engine);
/* what a host does with a machine of its game when the game needs modes:
plays, or is refused for its build (a Delta machine without the capability
or the bits) or for its version (a machine without Delta, OpenCE's or an
older build's, when the host announces a number before 35: it would read a
record without the modes and desync). has_delta: the machine said HELLO;
has_capability: it agreed to game_modes; machine_modes: its HELLO's modes;
announce: the number the host announces. A game that needs none plays with
every machine */
enum
{
	NETWORK_RULES_MODE_PLAYS = 0,
	NETWORK_RULES_MODE_REFUSE_BUILD,
	NETWORK_RULES_MODE_REFUSE_VERSION
};
int network_rules_mode_refusal(unsigned needed, int has_delta, int has_capability, unsigned machine_modes,
	unsigned announce);
/* the name of a game a build does not play, for a notice: "SWAT",
"Hardcore", "Gun Game", "Infection" (the mode's before Hardcore's); "" for
a game that needs nothing */
char const *network_rules_modes_name(unsigned needed);
/* the name of what a game needs that this build does not play (the mode's
before Hardcore's), or NULL when it plays all of it: the reason a client of
this build leaves such a game */
char const *network_rules_modes_unplayed(unsigned needed);

/* ---------- the game modes' rules (docs/modes.md): Gun Game

OpenCE's version 35 rules, written from our own specification of them. What
needs no game to decide is here: Gun Game's weapon list, its levels, when
a weapon is spent and what a death does to a score.
source/game/game_modes.c asks. */

/* Gun Game's weapons, strongest first: the eight a custom loadout names */
enum
{
	NETWORK_RULES_GUN_ROCKET_LAUNCHER = 0,
	NETWORK_RULES_GUN_SHOTGUN,
	NETWORK_RULES_GUN_SNIPER_RIFLE,
	NETWORK_RULES_GUN_PLASMA_RIFLE,
	NETWORK_RULES_GUN_ASSAULT_RIFLE,
	NETWORK_RULES_GUN_NEEDLER,
	NETWORK_RULES_GUN_PLASMA_PISTOL,
	NETWORK_RULES_GUN_PISTOL,
	NETWORK_RULES_GUN_GAME_WEAPONS
};
/* the weapon order byte */
enum
{
	NETWORK_RULES_WEAPON_ORDER_STRONGEST = 0,
	NETWORK_RULES_WEAPON_ORDER_WEAKEST,
	NETWORK_RULES_WEAPON_ORDER_RANDOM
};
/* a game's weapon list: of the eight, those the map has (has: a bit each,
by its number above), strongest first, or weakest first; a random game's is
the strongest first one, which its host then shuffles
(network_rules_gun_game_shuffle) and no other machine can know: only its
length counts there. Returns the length, 0 for a map with none of them */
int network_rules_gun_game_list(unsigned has, int order, uint8_t *list);
/* the host's shuffle of a random game's list: random(context, count) is a
number from 0 to count - 1, of a source the game's machines do not share */
void network_rules_gun_game_shuffle(uint8_t *list, int length, unsigned (*random)(void *context, unsigned count),
	void *context);
/* a player's level, by their Slayer score: 0 to the list's last */
int network_rules_gun_game_level(long score, int length);
/* whether the weapon in hand is spent, so the host gives another: one whose
magazines hold rounds with none loaded and none carried; one without (a
battery's) with the battery used up, once it is a second old (version 39) */
int network_rules_gun_game_spent(int holds_rounds, int rounds_loaded, int rounds_carried, float battery_used,
	long age_ticks, int ticks_per_second);
/* the dead player's score after a death, the host's: a melee kill by
another (no friendly fire) takes a score above 0 back one where the game's
option says so; and no score stays below 0 */
long network_rules_gun_game_death_score(long score, int melee, int friendly_fire, int suicide, int demotes);


/* ---------- Infection (docs/modes.md)

Team Slayer with the further options' mode byte 2: the humans are the red
team and the zombies the blue. The host runs the round and tells it in a
state of its own, which its game type's network state carries in place of
Slayer's; every machine makes of it each player's team, speed, colors and
shields, and what a zombie may not do. All of it as OpenCE's hosts and
clients have it since their version 35, from our own specification. */

/* the state: 1,556 bytes, little-endian whatever the machine */
#define NETWORK_RULES_INFECTION_SLOTS 128
#define NETWORK_RULES_INFECTION_HEADER_SIZE 0x14
#define NETWORK_RULES_INFECTION_ENTRY_SIZE 12
#define NETWORK_RULES_INFECTION_STATE_SIZE \
	(NETWORK_RULES_INFECTION_HEADER_SIZE + NETWORK_RULES_INFECTION_SLOTS * NETWORK_RULES_INFECTION_ENTRY_SIZE)
#define NETWORK_RULES_INFECTION_MAXIMUM_SCORE 1000000
#define NETWORK_RULES_INFECTION_NAME_UNITS 12
enum
{
	NETWORK_RULES_INFECTION_WAITING = 0,
	NETWORK_RULES_INFECTION_COUNTDOWN,
	NETWORK_RULES_INFECTION_ACTIVE,
	NETWORK_RULES_INFECTION_FINISHED,
	NETWORK_RULES_INFECTION_PHASES
};
enum
{
	NETWORK_RULES_INFECTION_NOBODY = 0,
	NETWORK_RULES_INFECTION_HUMAN,
	NETWORK_RULES_INFECTION_ZOMBIE,
	NETWORK_RULES_INFECTION_ROLES
};
/* (the winner: a role's team, humans 0 and zombies 1, or none) */
#define NETWORK_RULES_INFECTION_NO_WINNER (-1)

struct network_rules_infection_entry
{
	uint32_t identity;
	int32_t score;
	uint8_t role;
};

struct network_rules_infection_state
{
	/* the games-played count of the game it belongs to */
	int32_t game;
	/* raised by the host on every change */
	int32_t revision;
	int32_t phase;
	/* the game tick the phase began at */
	int32_t phase_tick;
	int32_t winner;
	struct network_rules_infection_entry entries[NETWORK_RULES_INFECTION_SLOTS];
};

/* a player's identity: a hash of its network player record's name (all 12
UTF-16 units as the record carries them, little-endian, what follows the
name's end included), machine, controller and place in the list; never 0 */
uint32_t network_rules_infection_identity(uint8_t const *name, unsigned machine, unsigned controller,
	unsigned list_index);
/* the state's bytes (NETWORK_RULES_INFECTION_STATE_SIZE of them) */
void network_rules_infection_write(struct network_rules_infection_state const *state, uint8_t *bytes);
/* a host's state as a client takes it: whole, or not at all. game: the
client's own games-played count; first: no state of this game taken yet;
last_revision: the last taken one's. 1 when every check passes */
int network_rules_infection_read(uint8_t const *bytes, size_t size, int32_t game, int first, int32_t last_revision,
	struct network_rules_infection_state *state);
/* a player's entry, if the slot's is theirs (a slot a newcomer took is not
the player who left it); NULL else */
struct network_rules_infection_entry const *network_rules_infection_entry_of(
	struct network_rules_infection_state const *state, int slot, uint32_t identity);
/* a team's score: the sum of its role's entries; a role's team (humans red,
0, zombies blue, 1; NONE, -1, for nobody) */
long network_rules_infection_team_score(struct network_rules_infection_state const *state, int role);
int network_rules_infection_role_team(int role);
/* the ticks left on the clock: the limit, less the time since the round
became active (the whole limit before it does; 0 for no limit) */
long network_rules_infection_ticks_left(struct network_rules_infection_state const *state, long limit_ticks,
	long tick);

/* a melee blow on a unit that rides a seat: the game's blow strikes the
vehicle it rides, but a zombie's with its skull, in the active round,
strikes a living human in a seat that shows. 1 when the blow is the
rider's */
struct network_rules_infection_blow
{
	int phase;
	int striker_role;
	int striker_holds_skull;
	int rider_role;
	int rider_alive;
	/* the rider is a biped in a seat of a vehicle */
	int rider_in_vehicle_seat;
	/* the seat is hidden (its definition's invisible flag) */
	int seat_hidden;
};
int network_rules_infection_blow_strikes_rider(struct network_rules_infection_blow const *blow);

/* the round, the host's. Its options are the game's further options (the
first zombies, the countdown) and the variant's time limit */
struct network_rules_infection_round
{
	struct network_rules_infection_state state;
	int first_zombies;
	long countdown_ticks;
	/* (0: none) */
	long limit_ticks;
};
/* what a tick of the round did */
enum
{
	NETWORK_RULES_INFECTION_NOTHING = 0,
	/* the countdown began */
	NETWORK_RULES_INFECTION_COUNTING,
	/* the first zombies were picked (picked: their slots): give them skulls */
	NETWORK_RULES_INFECTION_PICKED,
	/* the round is over (the state's winner) */
	NETWORK_RULES_INFECTION_OVER
};
void network_rules_infection_round_new(struct network_rules_infection_round *round, int32_t game, int first_zombies,
	int countdown_seconds, long limit_ticks, int ticks_per_second, long tick);
/* a player in (a human before the round is active, a zombie from then on)
and out (its entry cleared) */
void network_rules_infection_round_joined(struct network_rules_infection_round *round, int slot, uint32_t identity);
void network_rules_infection_round_left(struct network_rules_infection_round *round, int slot);
/* a death in the active round: a human killed by a zombie, by themselves or
by the world (killer_slot -1) turns; one killed by a human does not; a
killer of the other side scores 1. Returns whether the dead player turned */
int network_rules_infection_round_killed(struct network_rules_infection_round *round, int dead_slot,
	int killer_slot);
/* a tick: alive is a byte a slot, non-zero for a player with a living
unit; has_ball whether the map has a skull to give; random as Gun Game's
shuffle's; picked takes up to 16 slots */
int network_rules_infection_round_tick(struct network_rules_infection_round *round, long tick,
	uint8_t const *alive, int has_ball, unsigned (*random)(void *context, unsigned count), void *context,
	uint8_t *picked, int *picked_count);
/* the round over with no winner (a skull that cannot be given) */
void network_rules_infection_round_abandon(struct network_rules_infection_round *round, long tick);

/* the host's shield effects (message 91, reliable, to a client): the header,
the effects as a 16-bit value (0 stock to 6; 6 leaves each machine its own player's look) and 16 bits that are 0 */
#define NETWORK_RULES_SHIELD_EFFECTS_KIND 91
#define NETWORK_RULES_SHIELD_EFFECTS_SIZE 12
#define NETWORK_RULES_SHIELD_EFFECTS_MAXIMUM 6

/* OpenCE's shield look permission (message 113, from their network version
46's 1.1.0c on, reliable, host to client, docs/opence-compat.md): the header,
a 16-bit value (1: the host lets each player draw their own shield look, 0:
the stock look) and 16 bits that are 0. A host that never sends it allows
none */
#define NETWORK_RULES_SHIELD_LOOK_KIND 113
#define NETWORK_RULES_SHIELD_LOOK_SIZE 12

/* OpenCE's kill feed policy (message 114, from their 1.1.1 on, still
network version 46, reliable, host to client, docs/opence-compat.md): the
header, a 16-bit value (1 lets each player's own display.kill_feed show
everyone's kills, 0 turns the feed off for everyone) and 16 bits that are
0, as 113. A host that never sends it leaves each player their own */
#define NETWORK_RULES_KILL_FEED_KIND 114
#define NETWORK_RULES_KILL_FEED_SIZE 12

/* how far (world units) past a static target's bounding sphere a host's
event on another copy of one reaches, before an area effect's cutoff */
#define NETWORK_RULES_STATIC_EVENT_REACH 2.0f
/* ... and a client's hit report on its own copy reaches past the host's
nearest one's (a host's matching) */
#define NETWORK_RULES_STATIC_REPORT_REACH 1.0f

/* the size of the game settings record a client takes from a host of the
version (the network's slots): 0 for a version not known, whose record
may be either */
int network_rules_settings_size(unsigned version);
/* whether a record whose pieces say total_size is the one a host of the
version sends: of a known version only its own size, of one not known
either size */
int network_rules_settings_size_taken(unsigned version, unsigned total_size);

/* the further options of a gametype that has none of its own (an older
host's, an older saved file's) */
void network_rules_extended_options_default(uint8_t *options);
/* the further options as every machine takes them: a mode past Gun Game
none, each flag 0 or 1, a ranged byte outside its range its default (not
held to the range), a weapon order past random strongest first, the
reserved bytes 0 */
void network_rules_extended_options_sanitize(uint8_t *options);
/* which of OpenCE's game types the (sanitized) options play on a variant:
the mode only on the Slayer engine (SWAT on any, Infection with teams alone,
Gun Game free for all alone), else NETWORK_RULES_MODE_NONE; hardcore (on any
engine) in *hardcore */
int network_rules_extended_options_mode(uint8_t const *options, int slayer, int teams, int *hardcore);
/* the same on the variant's engine (1 CTF to 6 Bomb): Slayer's modes on the
Slayer engine as above, Headhunter on the King engine alone (free for all
or teams), else none */
int network_rules_extended_options_engine_mode(uint8_t const *options, int engine, int teams, int *hardcore);
/* a game's kind byte in a listing or a LAN advertisement (version 37): the
low seven bits an OpenCE game type's number (0 none, 1 SWAT, 2 Infection,
3 Gun Game), bit 7 Hardcore. Its name for a list, in capitals, or NULL for
a game with no name of its own (a stock game). The mode counts only on the
Slayer engine (2 in the stock order, 1 CTF to 5 Race) and an unknown mode is
none; Hardcore on its own is "HARDCORE " and the engine's name (no name for
an engine outside 1 to 5). short_form: "HC SWAT" for "HARDCORE SWAT". The
name is the game types this build does not play, so a name is also the
reason to leave the game unjoined. Nothing here rejects a kind */
char const *network_rules_kind_name(int kind, int engine, int short_form);

/* a game type by its engine (1 CTF to 6 Bomb) and teams, as the server
browser and the game list name a game type without a name of its own:
"Slayer", "Team Slayer", "Team Bomb"; never "Team" before CTF (played in
teams alone); "" for an engine outside 1 to 6. Writes at most size - 1
characters and a terminator */
void network_rules_engine_name(int engine, int teams, char *text, size_t size);

/* a hosted game's game type as the game list's announcement names it
(browser.c's "gametype"): its variant's own name (printable ASCII, trimmed);
a co-op game's (engine 0 with a difficulty, 0 Easy to 3 Legendary; -1 for
none) that name, "Co-op" for none, and the difficulty after it ("Co-op
Legendary", as the list and the browser read it); else, for a variant
without a name (a built-in: "slayer" in a playlist), network_rules_engine_name's.
Writes at most size - 1 characters and a terminator */
void network_rules_gametype_name(const char *name, int engine, int teams, int difficulty, char *text, size_t size);

/* writes the shield effects message (NETWORK_RULES_SHIELD_EFFECTS_SIZE bytes,
a reliable data message of one entry); effects past the last are stock */
void network_rules_shield_effects_write(uint8_t *message, int effects, int32_t game_time);
/* checks a message that came from the host as network_rules_aim_assist_read
does: the size, the data type, kind 91, one entry, effects 0 to maximum (the
host's layout's, NETWORK_RULES_SHIELD_EFFECTS_MAXIMUM built in), the 16 bits
after them 0, not from a datagram. Returns whether to take it, and in
*effects what it says. */
int network_rules_shield_effects_read(uint8_t const *message, int size, int from_datagram, int maximum,
	int *effects);
/* checks the shield look permission from the host the same way: the size,
the data type, kind 113, one entry, the value 0 or 1, the 16 bits after it
0, not from a datagram. Returns whether to take it, and in *allowed what it
says. */
int network_rules_shield_look_read(uint8_t const *message, int size, int from_datagram, int *allowed);
/* writes the shield look permission (NETWORK_RULES_SHIELD_LOOK_SIZE bytes, a
reliable data message of one entry): 1 when allowed, else 0 */
void network_rules_shield_look_write(uint8_t *message, int allowed, int32_t game_time);
/* the kill feed policy (114), checked and written as the shield look
permission is: *allowed 1 when the host lets each player have the feed */
int network_rules_kill_feed_read(uint8_t const *message, int size, int from_datagram, int *allowed);
void network_rules_kill_feed_write(uint8_t *message, int allowed, int32_t game_time);

/* (a client) how far past a static target's bounding sphere the host's event
on another copy of one reaches: NETWORK_RULES_STATIC_EVENT_REACH, and an area
effect's cutoff radius (area: the damage is an area effect's, of a damage
effect definition) */
float network_rules_static_event_reach(int area, float cutoff_radius);
/* whether a copy at distance_squared from the point, of the bounding sphere
radius, is within the reach of it (both ends included) */
int network_rules_static_within(float distance_squared, float radius, float reach);

/* ---------- a host's side of network versions 34 and 35

A host announces one number (delta_legacy_announce), and an OpenCE machine
joins only a host of its own, so an OpenCE machine of the game is of that
number. A Delta machine says in its HELLO the newest version whose rules it
plays (DELTA_LEGACY_NEWEST; builds before 35 their own number, 32 or older),
and plays by the host's advertised number up to it. */

/* (a host) the size of the game settings record it sends a machine of its
game (13,120 or 13,136 bytes), of announce, the number it announces;
delta_version, the number the machine's HELLO said (0: none: an OpenCE
machine, or a Delta one whose HELLO has not come); waiting, whether a HELLO
may still come. 0: wait for it. A host of 34 or older sends every machine
the older record at once. */
int network_rules_host_settings_size(unsigned announce, unsigned delta_version, int waiting);
/* (a host) whether a machine's HELLO could change the record it takes: a
Delta machine says oldest or newer, and one below announce takes its own
version's record, which may be another size or layout than announce's. 0:
the record of announce is the one any machine takes, so none is waited for */
int network_rules_host_hello_matters(unsigned announce, unsigned oldest);
/* (a host) whether a machine's players report the damage a static target
deals (a tripmine's going off; network version 34): an OpenCE machine of a
host of 34 on does not, nor a Delta machine that takes 35's record from the
host (one that may be of 34 alone, joined by an invitation, is taken to
report: then the damage is lost, never dealt twice) */
int network_rules_host_static_damage_reported(unsigned announce, unsigned delta_version);

/* ---------- layouts: a host's version's facts, built in and from the table

What this build reads of a host of a network version as data: the game
settings record's size, the gametype's options' bytes in it (the record is
its first 0x3320 bytes, the options, its 4 bytes of local data, and from a
table's facts any bytes after them), the shield effects message's largest
value, and the distributed message kinds such a host sends that a machine
that does not know them drops. Built in: what versions 11 to
DELTA_LEGACY_NEWEST (delta.h) are, and for a newer version the newest's. A
signed legacy table's facts (delta.h's struct delta_layout_fact) extend a
version past DELTA_LEGACY_NEWEST only, and only within these limits (the
buffers every build has room for); a fact's field past them is not taken. */

/* the gametype's options in the record: to 34, and from 35 */
#define NETWORK_RULES_OPTIONS_SIZE 0x1C
#define NETWORK_RULES_OPTIONS_EXTENDED_SIZE (NETWORK_RULES_OPTIONS_SIZE + NETWORK_RULES_EXTENDED_OPTIONS_SIZE)
/* the record's bytes before the options */
#define NETWORK_RULES_SETTINGS_HEAD_SIZE (NETWORK_RULES_SETTINGS_SIZE - 4 - NETWORK_RULES_OPTIONS_SIZE)
/* how many bytes a table may add past 35's record (the options and the
bytes after the local data together) */
#define NETWORK_RULES_LAYOUT_GROWTH_MAXIMUM 128
#define NETWORK_RULES_SETTINGS_MAXIMUM (NETWORK_RULES_SETTINGS_EXTENDED_SIZE + NETWORK_RULES_LAYOUT_GROWTH_MAXIMUM)
/* the most the shield effects message's largest value may be raised to (a
value this build has no look for is drawn as stock) */
#define NETWORK_RULES_SHIELD_EFFECTS_LIMIT 15

/* network version 40: the client's join request is longer, by a pass and a
proof for OpenCE's own servers after the hardware id, which a host of 40 or
later needs to read the request at all (an older host reads the first 0x70
bytes and ignores the rest). This build never has a pass and sends zeros. */
#define NETWORK_RULES_JOIN_REQUEST_VERSION 40
#define NETWORK_RULES_JOIN_REQUEST_SIZE 0x70
#define NETWORK_RULES_JOIN_REQUEST_EXTRA 234
/* the most a table's fact may make it: the request, its version and type
bytes well within a message (HALO_PORT_MAXIMUM_NETWORK_MESSAGE_SIZE) */
#define NETWORK_RULES_JOIN_REQUEST_EXTRA_LIMIT 1024
/* network version 41: the vote messages a machine of 41 sends (78 and 79
laid out anew, 94 and 95 the map vote), none of which this build plays */
#define NETWORK_RULES_VOTES_VERSION 41
#define NETWORK_RULES_VOTE_REQUEST_KIND 78
#define NETWORK_RULES_VOTE_STATUS_KIND 79
#define NETWORK_RULES_MAP_VOTE_STATUS_KIND 94
#define NETWORK_RULES_MAP_VOTE_CHOICE_KIND 95
/* OpenCE's lobby kinds, between a network game's rounds: its chat there (108
a line up, 109 a line down, 110 the host's chat settings, which its hosts
send every client in the lobby, of any version: the chat bridge's) and
network version 46's lobby status (111 the host's, 112 a client's answer,
only on a connection whose join word asked for them, bit 13:
opence_wire_lobby.c). Each is one entry, the largest 111's */
#define NETWORK_RULES_LOBBY_FIRST_KIND 108
#define NETWORK_RULES_LOBBY_CHAT_LAST_KIND 110
#define NETWORK_RULES_LOBBY_STATUS_KIND 111
#define NETWORK_RULES_LOBBY_REPLY_KIND 112
#define NETWORK_RULES_LOBBY_LAST_KIND 112
#define NETWORK_RULES_LOBBY_ENTRY_LIMIT 264

struct network_rules_layout
{
	/* the host's version (NETWORK_RULES_VERSION_UNKNOWN: not known) */
	unsigned version;
	/* the record's bytes (0 for a version not known: either built-in size)
	and the options' bytes in it (0: by the record's size) */
	int settings_size;
	int options_size;
	int shield_effects_maximum;
	/* the kinds a machine that does not know them drops, a bit a kind */
	uint8_t dropped[32];
	/* the zero bytes a client sends after its join request's first
	NETWORK_RULES_JOIN_REQUEST_SIZE to a host of the version (0: none) */
	int join_request_extra;
	/* (chupa-43a's facts, network_rules_layout_apply; none built in) where
	in those bytes the client's network version goes (-1: nowhere); the
	bytes every distributed message's header has past its 8, and the kind of
	the host's checkpoint boundary when the first 4 are its epoch (0: no
	epoch); a unit state's further parts, by bit (their size, 0 for none,
	and DELTA_LAYOUT_PART_AFTER_UP or _LAST); riders leave a vehicle on the
	ground whose up's height is below rider_ejection_up thousandths (0: the
	built-in rule, upside down) */
	int join_request_version_at;
	int header_extra;
	int epoch_kind;
	uint8_t unit_part_size[8];
	uint8_t unit_part_at[8];
	int rider_ejection_up;
	/* how many of the table's facts' fields were taken, and how many were
	past the limits and were not */
	int learned;
	int refused;
};

/* ---------- chupa-43a's facts: generic, so that a version's layout of them
is a table row (docs/delta/versioning.md, "Layouts")

The join request's version word: 16 bits in the packet codec's order
(big-endian, as the request's other shorts), at a fact's offset
in the bytes past 0x70, the host's network version (a host that checks it
admits only its own). The distributed header's further bytes: after the 8
every message has (in a batch, the batch's and each message's, whose size
word counts them), zeros, but for a layout with an epoch, whose first 4 are
the checkpoint epoch (unsigned 32-bit): the host counts it up (never 0) at
each map and, in co-op, each revert, and sends a header alone of the
boundary kind over its stream to a client before its objects; a client
takes nothing of another epoch than the one it last took from a boundary,
and stamps its own messages with it. A unit state's further parts: passed
over by a reader (this build never writes them), where the fact says. */
/* OpenCE's 42 to 44, built in (DELTA_LEGACY_NEWEST): 42 the join request's
word (236 bytes past 0x70, the word at 234), the header's 4 further bytes
with the epoch and 96 its boundary, the scripted pose (bit 6, 30 bytes,
last), the settings record 13,200 bytes, the MCC-only kinds dropped; 43 also
the deck (bit 7, 28 bytes after the up), 107 dropped and riders thrown from
a vehicle on its side (0.2); 44 (their build-355) the number alone, 43's
layout and rules */
#define NETWORK_RULES_EPOCH_VERSION 42
#define NETWORK_RULES_DECK_VERSION 43
#define NETWORK_RULES_EPOCH_SETTINGS_SIZE 13200
#define NETWORK_RULES_EPOCH_JOIN_REQUEST_EXTRA 236
#define NETWORK_RULES_EPOCH_JOIN_VERSION_AT 234
#define NETWORK_RULES_EPOCH_HEADER_EXTRA 4
#define NETWORK_RULES_BOUNDARY_KIND 96
#define NETWORK_RULES_POSE_PART_BIT 6
#define NETWORK_RULES_POSE_PART_SIZE 30
#define NETWORK_RULES_DECK_PART_BIT 7
#define NETWORK_RULES_DECK_PART_SIZE 28
#define NETWORK_RULES_SIDE_EJECTION_UP 200
#define NETWORK_RULES_RIDING_KIND 107
#define NETWORK_RULES_HEADER_EXTRA_LIMIT 8
#define NETWORK_RULES_EPOCH_SIZE 4
/* the boundary's kind is past every kind this build knows or drops by name
(91 the newest; 92 OpenCE's client build) */
#define NETWORK_RULES_EPOCH_KIND_FIRST 93
/* a further part's most bytes, and the bits this build's own parts have */
#define NETWORK_RULES_UNIT_PART_LIMIT 64
#define NETWORK_RULES_UNIT_PARTS_BUILT_IN 0x3F
/* the most the riders' ejection may be raised to (thousandths of up) */
#define NETWORK_RULES_RIDER_EJECTION_LIMIT 999
/* the batch kind and a client's ready (network_distributed.h) */
#define NETWORK_RULES_BATCH_KIND 16
#define NETWORK_RULES_CLIENT_READY_KIND 9
#define NETWORK_RULES_INVENTORIES_KIND 4
#define NETWORK_RULES_OBJECT_CHANGES_KIND 5
#define NETWORK_RULES_OBJECTS_SYNCHRONIZED_KIND 8

/* the join request's bytes past NETWORK_RULES_JOIN_REQUEST_SIZE to a host
of the version (its layout's), into tail (room bytes): zeros, and the
version word where the layout says. Returns how many, or -1 if room is
too small */
int network_rules_join_request_tail(unsigned version, uint8_t *tail, int room);
/* ... the same with word in the version word's place (the OpenCE compatibility
wire's, source/networking/opence_wire.h: 45 with the features offered, to a
host that reads them) */
int network_rules_join_request_tail_word(unsigned version, unsigned word, uint8_t *tail, int room);
/* ... and a request's version word, read as a host of the version reads it
(tail_size bytes past 0x70); -1 when the version's layout has none or the
request is not of its length */
int network_rules_join_request_word(unsigned version, uint8_t const *tail, int tail_size);
/* (a host) whether a client machine's ready takes the full snapshot of the
host's objects (else "objects synchronized" alone): one it has never had,
one asked again (again_due: its count 1, the resend's wait over), one of
other players at its place, or (a layout with a checkpoint epoch) one last
sent at an older epoch than the host's: every client present at a co-op
revert takes the snapshot again at its next ready */
int network_rules_snapshot_due(int never_sent, int again_due, int players_changed, uint32_t sent_epoch,
	uint32_t epoch);

/* (a client) the host tells of an object this machine has at that index, of
that tag: kept as the same object, but (revives: Halo 2 mode) not a unit dead
here that the host has alive - the host's game went back to a checkpoint
from before its death, and the unit is made again in the body's place */
int network_rules_client_keeps_object(int revives, int unit, int dead_here, int dead_on_host);
/* (a host of a layout with a checkpoint epoch) whether it takes a client's
message (stripped: kind, size, count) stamped epoch: of its own epoch, or a
ready (the header alone, its count 0 or 1, over the client's stream and not
in a batch) of any */
int network_rules_host_takes(uint32_t epoch, uint32_t host_epoch, int kind, int size, int count, int from_stream,
	int in_batch);
/* (a client of a layout with a checkpoint epoch, not synchronized: after a
newer epoch, until the host's snapshot ends) whether it sends a message of
the kind: its ready alone */
int network_rules_client_held_back(int epoch_layout, int client, int synchronized, int kind);
/* ... and whether it takes one of the host's: the objects' changes, their
end, and units' inventories over the stream (not in a batch) alone */
int network_rules_client_takes_unsynchronized(int kind, int from_stream, int in_batch);
/* a reliable message too long for the wire's header bytes (size + extra past
maximum): the entries of its first part when it splits on its entries'
boundaries (count of entry_size each, nothing else after the header: a
kind whose entries are all one size), 0 when it fits as it is, -1 when it
can be neither (dropped) */
int network_rules_reliable_split(int size, int count, int entry_size, int extra, int maximum);
/* the bytes of a unit state record from its 3-byte head (player, flags,
parts) in a layout, no further than size bytes: the riding, placed, up,
predicted, damage, powerups, camouflage and killer parts, and the layout's
further ones; 0 for none that make one */
int network_rules_unit_state_length(struct network_rules_layout const *layout, uint8_t const *record, int size,
	int powerups);
/* (a host of a layout with a checkpoint epoch) whether a revert's boundary
goes to a machine now: a client machine (not the host's own) that has said
its ready this game; one that has not takes it at its ready */
int network_rules_revert_boundary_to(int client, int local, int ready);
/* (a client) the version whose game settings record it takes: the host's
own machine (hosting), which joined its game at home, always the number
it announces, whose record its server writes it at every send; another
machine its host's (joined, NETWORK_RULES_VERSION_UNKNOWN when not known) */
unsigned network_rules_client_settings_version(unsigned joined, int hosting, unsigned announce);
/* (a host's lobby) whether a team game's countdown waits for a player on
each team: always, but for a game that may start alone (start_alone,
game.start_with_one_player) while it has one player. Two players or more on
one team would start a game that ends at once, its only team left
(game_engine_should_end_game) */
int network_rules_lobby_needs_both_teams(int teams, int start_alone, long player_count);
/* (a client) the version to send its join request again as, once, when the
host was not told it (joined NETWORK_RULES_VERSION_UNKNOWN: an address
joined without an advertisement), it is not its own host's machine, and the
host has been silent for NETWORK_RULES_JOIN_RETRY_MS (waited, milliseconds):
the newest version a layout says, if that layout has a version word, which
such a host needs; 0 for none (a host of an older version answers the
first) */
#define NETWORK_RULES_JOIN_RETRY_MS 3000
unsigned network_rules_join_retry_version(unsigned joined, int hosting, unsigned long waited);
/* (a host announcing the version) whether it refuses a join request whose
bytes past NETWORK_RULES_JOIN_REQUEST_SIZE are tail (tail_size of them):
where the version's layout has a version word, any request without it (of
another length: an older build's or a console's, which can't play the
version) or with another number; a layout without one refuses none */
int network_rules_join_request_refused(unsigned version, uint8_t const *tail, int tail_size);
/* a distributed message (or a batch of them) of size bytes, its first word
the message header in this machine's order (the size in bits 4 to 15), as
a layout with extra further header bytes has it, into out (room bytes):
the epoch in the first 4 when has_epoch, zeros after. Returns the size, or
0 when it does not fit or the batch is malformed */
int network_rules_header_expand(uint8_t const *message, int size, uint8_t *out, int room, int extra, int has_epoch,
	uint32_t epoch);
/* ... and back: the message (or batch) without the further bytes, into out
(at least size bytes), its epoch (0 without one) in *epoch. In a batch, a
message of another epoch than want is left out, but one of keep_kind (0:
none); and *epoch is the batch's own (not checked). A batch is read to its
first size word past its end or shorter than a message's header (the
messages before it kept). Returns the size, or 0 when the message is
shorter than its header */
int network_rules_header_strip(uint8_t const *message, int size, uint8_t *out, int extra, int has_epoch, uint32_t want,
	int keep_kind, uint32_t *epoch);
/* whether an epoch is newer (a signed 32-bit difference past 0) than current */
int network_rules_epoch_newer(uint32_t epoch, uint32_t current);
/* map sharing's messages (83 to 86, port/linux/game/map_share.h): a body
of a size its kind can have (a request 72 bytes, an offer 68 and 40 a file
up to 4, a list of sources 4 and 32 an entry, progress 12) */
int network_rules_share_body_valid(int kind, int body_size);
/* ... and the header one of them came with, where the game's layout adds
extra bytes: 8 + extra (OpenCE's, and ours from chupa-44a's fix on), or the
old 8 (chupa-43a's builds, which sent every layout the short form), told
apart by which leaves a body of its kind's size (the two differ by 4 bytes,
which no kind's sizes do); 0 for neither */
int network_rules_share_header_size(uint8_t const *message, int size, int extra);
/* the next epoch a host takes: one more, past 0 */
uint32_t network_rules_epoch_next(uint32_t current);
/* whether a boundary message (stripped: size and count its header's) is one
a client takes: from the host's stream, not in a batch, no entries, the
header alone, and newer than current */
int network_rules_boundary_taken(int size, int count, int from_stream, int in_batch, uint32_t epoch,
	uint32_t current);
/* a unit state's further parts in parts (the layout's bits) at where
(DELTA_LAYOUT_PART_...): their bytes; -1 when parts has a bit neither built
in nor described, or a part whose place the state does not have (after the
up and not alive and placed, last and not alive) */
int network_rules_unit_part_bytes(struct network_rules_layout const *layout, unsigned parts, int where, int alive,
	int placed);
/* the height of a vehicle's up below which its riders leave it on the
ground: 0 built in, or the layout's */
float network_rules_rider_ejection_up(struct network_rules_layout const *layout);

/* the built-in facts of a version */
void network_rules_layout_built_in(unsigned version, struct network_rules_layout *layout);
/* the zero bytes a client's join request carries after its first
NETWORK_RULES_JOIN_REQUEST_SIZE to a host of the version (its layout's: built
in, and past DELTA_LEGACY_NEWEST a signed table's facts): 234 from 40 on, none
before and none to a host whose version is not known (a game joined by an
invitation: an older host, a console's or the Xbox's, takes the short one) */
int network_rules_join_request_extra(unsigned version);
/* a table's facts (count of them, oldest first) applied to a layout from
network_rules_layout_built_in: each fact of a version past DELTA_LEGACY_NEWEST,
up to the layout's, in order; a size may only grow (the bytes after the local
data never shrink), to the limits; the shield effects' largest value only
rise, to NETWORK_RULES_SHIELD_EFFECTS_LIMIT; dropped kinds add; the join
request's length past 0x70 is set (to NETWORK_RULES_JOIN_REQUEST_EXTRA_LIMIT,
zeros alone); and chupa-43a's: the version word's place within that length,
the header's further bytes to NETWORK_RULES_HEADER_EXTRA_LIMIT, an epoch
with 4 of them and a kind from NETWORK_RULES_EPOCH_KIND_FIRST, a unit state's
parts of bits not built in, to NETWORK_RULES_UNIT_PART_LIMIT bytes, the
riders' ejection to NETWORK_RULES_RIDER_EJECTION_LIMIT */
void network_rules_layout_apply(struct network_rules_layout *layout, struct delta_layout_fact const *facts,
	int count);
/* where the table's facts come from (delta.c's delta_legacy_layouts, told
at start; none: the built-in facts alone, as on a build without the table) */
void network_rules_set_layout_source(int (*source)(struct delta_layout_fact *facts, int count));
/* a version's layout: built in, and the table's facts applied */
void network_rules_layout(unsigned version, struct network_rules_layout *layout);
/* the newest version whose layout this build reads: DELTA_LEGACY_NEWEST, or
the table's newest fact past it (a Delta client's HELLO says it) */
unsigned network_rules_layout_newest(void);
/* whether a layout says a host of it sends kind, a machine not knowing it
dropping it */
int network_rules_layout_drops(struct network_rules_layout const *layout, unsigned kind);

/* the options' bytes in a record of total_size from a host of the version
(of a version not known, by its size: 35's for the longer record) */
int network_rules_settings_options_size(unsigned version, unsigned total_size);
/* a record of a layout with options_size bytes of options (total_size bytes
as the wire has it, past NETWORK_RULES_SETTINGS_SIZE) made the older layout
in place: the 16 further option bytes 35 named into extended, the local data
moved up after the first 0x1C, the rest zeros (bytes this build has no use
for) */
void network_rules_settings_fold(uint8_t *record, int total_size, int options_size, uint8_t *extended);
/* (a host) the options' bytes of the record it sends a machine (as
network_rules_host_settings_size: a version's) */
int network_rules_host_settings_options(unsigned announce, unsigned delta_version);
/* the bytes offset to offset + length of the record of a layout with
options_size bytes of options made from the older one (record) and the 16
further option bytes 35 named (extended): the older record's bytes but its
last 4, the further ones, zeros for options this build has none of, the 4
bytes of local data, then zeros */
void network_rules_settings_layout_copy(uint8_t const *record, uint8_t const *extended, int options_size,
	int offset, int length, uint8_t *out);

/* ---------- other projects' hosts on an OpenCE number

Another project's build that announces an OpenCE number but writes some of
its own bytes: its plain games are played (its settings record read by its
own layout), its other games are refused before joining, with the reason in
the player's words. Each is a row of facts, told apart by its own marks:
its modded games' advertisement word in the version's place, and its plain
games' record, whose options are longer than the number's at the same
number. Nothing here reads an OpenCE host's or a Delta host's bytes any
differently: a row's marks are ones neither ever sends.

Content Evolved (halo-content-evolved, from its author's own code, by his
permission of 2026-11-24): a modded game (randomized, a campaign with
skulls, a Tag Injector profile's, and every Firefight game) advertises
0xFF00 | its mod version in the version's place and the OpenCE number at
the reserved bytes' 24 and 25; its flags 0x08 to 0x40 and bytes 3 to 23
then are the mod's (never our MCC flag, MCC version or Delta tag). Its
plain games advertise the OpenCE number as OpenCE does, and send a settings
record whose gametype options are 0x58 bytes (OpenCE's 0x2C, then 0x2C of
Firefight's), the record otherwise the number's: 13,244 bytes at 44. In
those options, the byte at 0x2B is its take on Infection or Gun Game (1
Floodfection, 2 Tag Gun Game); its engine 6 is Firefight (ours is Bomb).
In plain games its host also sends distributed kinds 160 to 167 (its third
person policy, game privacy and platforms among them), which a machine
without them drops. */
enum
{
	NETWORK_RULES_FORK_NONE = -1,
	NETWORK_RULES_FORK_CONTENT_EVOLVED = 0,
	NUMBER_OF_NETWORK_RULES_FORKS
};

/* a mark of a fork's game and what it is to a player */
struct network_rules_fork_mark
{
	/* the advertised flag bit (flags), the engine (engines), the options'
	byte's value (option_values); 0 ends a list */
	unsigned value;
	/* "Firefight", "skulls"... and whether it is said as many */
	char const *name;
	uint8_t plural;
};

struct network_rules_fork
{
	/* the project's name, as the player reads it */
	char const *name;
	/* its modded games' advertisement: the version word under mask is
	mark, the OpenCE number at base_version_at (a little-endian word) */
	unsigned modded_mask;
	unsigned modded_mark;
	int base_version_at;
	/* its plain games' record: at version alone (its hosts' number; another
	is not taken for it), the gametype options options_size bytes, the record
	otherwise the number's layout */
	unsigned version;
	int options_size;
	/* the distributed kinds its host sends that this build drops */
	unsigned dropped_first;
	unsigned dropped_last;
	/* its engines, modded flags (the most telling first) and the values of
	its options' byte (at option_at in the options) that this build does not
	play, each with its name */
	struct network_rules_fork_mark engines[2];
	struct network_rules_fork_mark flags[5];
	int option_at;
	struct network_rules_fork_mark option_values[3];
	/* a modded game of none of those marks */
	char const *modded_name;
};

/* a row (NULL for none), and its name ("" for none) */
struct network_rules_fork const *network_rules_fork_get(int fork);
char const *network_rules_fork_name(int fork);
/* the fork whose modded game an advertisement's reserved bytes (size of
them) say, its OpenCE number in *base_version (may be NULL); or
NETWORK_RULES_FORK_NONE */
int network_rules_fork_advertised(uint8_t const *reserved, int size, unsigned *base_version);
/* the fork whose plain game's record a host of the version (its row's
version exactly, never NETWORK_RULES_VERSION_UNKNOWN) sends as total_size
bytes, where the version's own layout has another size; or
NETWORK_RULES_FORK_NONE */
int network_rules_fork_settings(unsigned version, unsigned total_size);
/* the options' bytes of that record (0 for no fork), and where in them the
byte of its option_values is (-1 for none) */
int network_rules_fork_options_size(int fork);
int network_rules_fork_option_at(int fork);
/* whether a fork's host sends kind in its plain games, which this build drops */
int network_rules_fork_drops(int fork, unsigned kind);
/* why this build does not play a fork's game, as one sentence in text (size
bytes): its engine (-1 for not known), whether it is a modded one (its
advertisement's mark) and its advertised flags, and its options' byte (-1:
not read). Returns text, or NULL when it plays the game (a plain game of an
engine and option this build has) */
char const *network_rules_fork_refusal(int fork, long engine, int modded, unsigned flags, int option_value,
	char *text, int size);

/* ---------- a host's budget for a client machine's lobby messages */

/* the lobby messages a client machine may send its host in a burst (its
settings, its players' settings, a player added or removed), and how many
more each second after it: what four players on one machine send changing
their colors with a key held (a menu repeats a held key every 250
milliseconds: ui_widget.c, event_manager.c), and a burst for joining */
#define NETWORK_RULES_LOBBY_BURST 32
#define NETWORK_RULES_LOBBY_PER_SECOND 16

/* a machine's budget (zero: full, the next message its first) */
struct network_rules_lobby_budget
{
	/* the messages it may still send, in thousandths */
	uint32_t tokens;
	/* (milliseconds) when tokens was last brought up to date */
	uint32_t time;
	/* whether it was started (time and tokens set) */
	uint8_t started;
};

/* a budget as a machine has it when it joins */
void network_rules_lobby_budget_reset(struct network_rules_lobby_budget *budget);
/* whether a lobby message the machine sends at now (milliseconds, any
clock that wraps at 2^32) is in its budget, which it takes from: 0 if it
is over it (the message to drop) */
int network_rules_lobby_budget_take(struct network_rules_lobby_budget *budget, uint32_t now);

/* ---------- a host's budget for a client machine's "ready" */

/* a client says it is ready (loaded: the host's objects, please) once when
it has loaded, and again no sooner than a second later while the objects
have not all arrived (network_objects.c: CLIENT_READY_INTERVAL_TICKS,
CLIENT_RETRY_TICKS). Each one makes its host send it the game's state
again, so a host takes this many in a burst (asks that were sent apart and
arrive together) and one more each second after it */
#define NETWORK_RULES_READY_BURST 4
#define NETWORK_RULES_READY_PER_SECOND 1

/* whether a "ready" the machine sends at now (milliseconds, any clock that
wraps at 2^32) is in its budget (a lobby budget's fields, reset the same
way), which it takes from: 0 if it is over it (the message to drop; the
client asks again by itself) */
int network_rules_ready_budget_take(struct network_rules_lobby_budget *budget, uint32_t now);

/* ---------- a host's limit on the machines of one address */

/* the most a host's limit may be set to: a game's machines */
#define NETWORK_RULES_ADDRESS_LIMIT_MAXIMUM 16

/* whether an IPv4 address (host byte order: its first number the highest
byte) is one the limit leaves alone, a local network's: 0 (unknown),
loopback (127/8), the private ranges (10/8, 172.16/12, 192.168/16) and
link-local (169.254/16). Carrier NAT's 100.64/10 is not: the players of an
ISP's carrier NAT share a public address, and are counted by it */
int network_rules_address_is_local(uint32_t address);

/* whether a machine joining from address (host byte order) goes past the
limit maximum (0 or less: no limit), the addresses of the count machines in
the game already in others: 1 if maximum or more of them have its
address, it not a local network's */
int network_rules_address_full(uint32_t address, uint32_t const *others, int count, long maximum);

/* ---------- a game with a password: joins from the internet */

/* whether a machine joining from an IPv4 address (host byte order) is on a
network of the host's own, where a game with a password takes a join as a
LAN game does: a local network's (network_rules_address_is_local), or
100.64/10's: internet play's peers, who reached the host through its locked
invite, which only the password opens (p2p.c), and private networks such as
Tailscale's. Any other address is the internet's */
int network_rules_address_joins_as_lan(uint32_t address);

/* whether a host refuses a machine joining from address (host byte order)
for the password (_rejection_code_bad_password): the game has one
(has_password), and the machine came from the internet straight to the
game's port, not through the invite. A game without a password: never */
int network_rules_join_password_refused(uint32_t address, int has_password);

/* ---------- a game search from the internet */

/* a host's answers to the game searches of internet addresses: four at
once, then four a second, for all of them together */
#define NETWORK_RULES_SEARCH_BURST 4
#define NETWORK_RULES_SEARCH_PER_SECOND 4

/* the host's one budget for them (zero: full) */
struct network_rules_search_budget
{
	/* the answers it may still send, in thousandths */
	uint32_t tokens;
	/* (milliseconds) when tokens was last brought up to date */
	uint32_t time;
	/* whether it was started (time and tokens set) */
	uint8_t started;
};

/* whether a host answers, at the searcher's own address, a game search
from address (IPv4, host byte order) that came from a port other than the
game's client port (a second copy of the game on one computer, which the
broadcast answer does not reach), at now (milliseconds, any clock that
wraps at 2^32). A local network's search, or internet play's peer's
(network_rules_address_joins_as_lan), is answered as ever. An internet
address's only when the host allows it (direct_ip_host:
network.direct_ip_host, off by default), never a multicast or broadcast
address's, and within budget, which it takes from: 0 if the search goes
unanswered */
int network_rules_search_answered(uint32_t address, int direct_ip_host, uint32_t now,
	struct network_rules_search_budget *budget);

/* a split screen guest's name (a player on another player's Halo profile,
as Xbox Live's guests were): that profile's name, then " [guest]" (guest 1
to 9), the name cut to make room in size (letters, the ending 0 included).
Nothing changes for a guest outside 1 to 9 or a size under 5 */
void network_rules_guest_name(uint16_t *name, int size, int guest);

/* whether a host drops a machine in the game that has loaded its level:
silent (milliseconds since it was last heard) for longer than timeout, or,
in its first frames (since_loaded: milliseconds since it said it was
loaded, under grace), for longer than grace. Those frames make the map's
pipelines, which can take a slow GPU, a software renderer or a copy with no
pipeline cache more than the timeout */
int network_rules_loaded_machine_timed_out(uint32_t silence, uint32_t since_loaded, uint32_t timeout, uint32_t grace);

/* ... and the same for a machine whose first frames may not be over: until
the host has heard it steadily for a while since it loaded
(first_frames_over), and for at most window after it loaded, it may be
silent up to limit. A first frame of a map with many shaders can take a
software renderer or a slow GPU more than a minute, drawn in one go with
nothing sent; a machine that plays on as it should is out of them seconds
after it loaded, and has the rule above */
int network_rules_first_frames_timed_out(uint32_t silence, uint32_t since_loaded, int first_frames_over,
	uint32_t timeout, uint32_t grace, uint32_t limit, uint32_t window);

#endif /* __NETWORK_RULES_H */
