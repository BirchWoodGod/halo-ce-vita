/*
DETERMINISM_CHECK.C

An input-replay check of the simulation (debug.determinism in config.toml,
HALO_DETERMINISM), for tools/test_determinism.py:

- "record:<file>" writes each game tick's player actions (every player's,
  as players_update_before_game takes them from the update queue) to <file>;
- "replay:<file>" plays a recording's actions back in place of the queue's,
  tick by tick, so the same game runs again without anyone's input.

Either way the game's random seed is debug.determinism_seed (written in the
recording, and taken from it on replay), as are the host's rules that change
the simulation (network.air_turn_aim: a replay plays by the recording's,
whatever its own config.toml says; a recording from before them, "HDET1",
by the Xbox's), the menus' ticks are left out (the
first game past the main menu is the one checked), and once a tick has run
a line of hashes of the simulation's state goes to debug.determinism_hashes:

    <tick> <all> rng=<seed> players=<hash> objects=<hash> scores=<hash> count=<objects>

players: each player's unit, team, respawn timer, kills, deaths and score;
objects: each object's index, tag, parent, position, velocities, facing and
vitality (raw bits: the same build on the same machine must match exactly);
scores: the game type's score of each player and whether it can score.

With debug.determinism_positions, each player's unit also gets a line after
each tick (for checking that movement tricks such as a grenade jump still
work):

    <tick> <player> <unit> <x> <y> <z> <vx> <vy> <vz> <body> <shield> <frags> <plasmas>

After debug.determinism_ticks ticks (0: never) the game quits; a replay also
quits when its recording runs out. Off by default; nothing of it runs
without the setting. A console's build leaves it out (halo_port_features.h:
HALO_CONSOLE_NO_NETWORK_TEST, and a build with the network test for menus alone).

Called from players_update_before_game (players.c), game_load (game.c) and
the tick loop (game_time.c).
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "interface/ui_widget.h"
#include "host_rules.h"
#include "math/real_math.h"

#ifndef HALO_CONSOLE_NO_DRAW_HASH
/* debug.fixed_step (xbox_kernel.c, for debug.draw_hash): each game of a
repeatable run starts from the same random numbers: the game's seed
(debug.determinism_seed, as a determinism check's games) and the effects'
local seed, which the game takes from the clock when it starts
(random_math.c) and the menus and loading screens then use up over a number
of frames that differs from run to run */
static void determinism_fixed_step_seeds(
	unsigned long *random_seed)
{
	extern int platform_fixed_step(void);
	extern unsigned long *get_global_local_random_seed_address(void);
	extern long config_integer(char const *name);

	if (!platform_fixed_step())
		return;
	*random_seed = (unsigned long)config_integer("debug.determinism_seed");
	*get_global_local_random_seed_address() = 0x2342;
}
#endif

#if !defined(HALO_CONSOLE_NO_NETWORK_TEST) && !defined(HALO_CONSOLE_NETWORK_TEST_MENU_ONLY)

#include "main/main.h"
#include "saved games/game_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the check's files are the test's, by host path: not the game's Xbox paths
(port/linux/include/stdio.h sends fopen through xbox_files.c, which puts
every path under the data root) */
#ifdef fopen
#undef fopen
#endif

/* the platform layer's (port/linux/src/port_config.c) */
int config_boolean(char const *name);
const char *config_string(char const *name);
long config_integer(char const *name);
void platform_log(char const *format, ...);

#define DETERMINISM_MAGIC "HDET2"
/* (a recording from before the host's rules were in it: the Xbox's rules) */
#define DETERMINISM_MAGIC_1 "HDET1"

/* the host's rules a recording keeps (after its seed, one long) */
enum
{
	_determinism_rule_air_turn_aim_bit = 0,
};

enum
{
	_determinism_off,
	_determinism_record,
	_determinism_replay,
};

/* a tick of a recording: its time, whether the queue had an update, and
the actions of the players there were */
struct determinism_tick_header
{
	long tick;
	long dequeued;
	long action_count;
};

struct determinism_action
{
	long player_absolute_index;
	struct player_action action;
};

static struct
{
	boolean campaign_requested;
	boolean checkpoint_loaded;
	long last_tick;
	boolean read;
	long mode;
	FILE *inputs;
	FILE *hashes;
	FILE *positions;
	unsigned long seed;
	long ticks_limit;
	long ticks_done;
	boolean started;
	boolean finished;
	/* The cameras consume this tick's aim after the next tick is read. */
	boolean replay_camera;
	boolean have_facing[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	real_euler_angles2d facing[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	/* a replay's next tick, read ahead */
	boolean have_next;
	struct determinism_tick_header next;
	struct determinism_action next_actions[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
} determinism_globals;

static void determinism_end(
	char const *reason,
	int status)
{
	if (determinism_globals.inputs)
		fclose(determinism_globals.inputs);
	if (determinism_globals.hashes)
		fclose(determinism_globals.hashes);
	if (determinism_globals.positions)
		fclose(determinism_globals.positions);
	determinism_globals.inputs = NULL;
	determinism_globals.hashes = NULL;
	determinism_globals.positions = NULL;
	determinism_globals.finished = TRUE;
	platform_log("determinism: %s after %ld ticks", reason, determinism_globals.ticks_done);
	exit(status);
}

/* the run ends as planned: the recording or replay's end, a revert or reload */
static void determinism_finish(
	char const *reason)
{
	determinism_end(reason, EXIT_SUCCESS);
}

/* the run couldn't start as asked (a campaign checkpoint that isn't one, or
wasn't loaded): a non-zero exit, so a tool sees it without reading the log */
static void determinism_fail(
	char const *reason)
{
	determinism_end(reason, EXIT_FAILURE);
}

static boolean determinism_read_next(
	void)
{
	FILE *file = determinism_globals.inputs;
	long index;

	determinism_globals.have_next = FALSE;
	if (!file ||
		fread(&determinism_globals.next, sizeof(determinism_globals.next), 1, file) != 1 ||
		determinism_globals.next.action_count < 0 ||
		determinism_globals.next.action_count > HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
	{
		return FALSE;
	}
	for (index = 0; index < determinism_globals.next.action_count; index++)
	{
		if (fread(&determinism_globals.next_actions[index], sizeof(determinism_globals.next_actions[index]), 1, file) != 1)
			return FALSE;
	}
	determinism_globals.have_next = TRUE;
	return TRUE;
}

static void determinism_read_settings(
	void)
{
	char const *setting;
	char const *hashes;
	char const *positions;

	if (determinism_globals.read)
		return;
	determinism_globals.read = TRUE;
	setting = config_string("debug.determinism");
	if (!setting || !setting[0])
		return;
	determinism_globals.seed = (unsigned long)config_integer("debug.determinism_seed");
	determinism_globals.ticks_limit = config_integer("debug.determinism_ticks");
	if (!strncmp(setting, "record:", 7))
	{
		char header[8] = DETERMINISM_MAGIC;
		unsigned long sizes[2] = { (unsigned long)sizeof(struct player_action), HALO_PORT_MAXIMUM_NETWORK_PLAYERS };

		determinism_globals.inputs = fopen(setting + 7, "wb");
		if (!determinism_globals.inputs)
		{
			platform_log("determinism: can't write %s", setting + 7);
			return;
		}
		fwrite(header, sizeof(header), 1, determinism_globals.inputs);
		fwrite(sizes, sizeof(sizes), 1, determinism_globals.inputs);
		fwrite(&determinism_globals.seed, sizeof(determinism_globals.seed), 1, determinism_globals.inputs);
		{
			long rules = host_rules_host_air_turn_aim() ? FLAG(_determinism_rule_air_turn_aim_bit) : 0;

			fwrite(&rules, sizeof(rules), 1, determinism_globals.inputs);
		}
		determinism_globals.mode = _determinism_record;
	}
	else if (!strncmp(setting, "replay:", 7))
	{
		char header[8];
		unsigned long sizes[2];
		long rules = 0;
		boolean first_version = FALSE;

		determinism_globals.inputs = fopen(setting + 7, "rb");
		if (determinism_globals.inputs &&
			fread(header, sizeof(header), 1, determinism_globals.inputs) == 1)
		{
			first_version = !strncmp(header, DETERMINISM_MAGIC_1, sizeof(header));
		}
		if (!determinism_globals.inputs ||
			(!first_version && strncmp(header, DETERMINISM_MAGIC, sizeof(header))) ||
			fread(sizes, sizeof(sizes), 1, determinism_globals.inputs) != 1 ||
			sizes[0] != sizeof(struct player_action) ||
			sizes[1] != HALO_PORT_MAXIMUM_NETWORK_PLAYERS ||
			fread(&determinism_globals.seed, sizeof(determinism_globals.seed), 1, determinism_globals.inputs) != 1 ||
			(!first_version && fread(&rules, sizeof(rules), 1, determinism_globals.inputs) != 1))
		{
			platform_log("determinism: %s is not a recording of this build", setting + 7);
			/* (stopped: a replay with nothing to replay played on with no
			input, its ticks never counted, until the check's time limit) */
			exit(2);
		}
		/* (the recording's rules, over this copy's config.toml) */
		host_rules_set_air_turn_aim(TEST_FLAG(rules, _determinism_rule_air_turn_aim_bit) ? TRUE : FALSE);
		if (config_boolean("debug.replay_camera"))
		{
			determinism_globals.replay_camera = TRUE;
			platform_log("determinism: replay camera enabled");
		}
		determinism_globals.mode = _determinism_replay;
		determinism_read_next();
	}
	else
	{
		platform_log("determinism: unknown setting \"%s\"", setting);
		return;
	}
	hashes = config_string("debug.determinism_hashes");
	if (hashes && hashes[0])
	{
		determinism_globals.hashes = fopen(hashes, "w");
		if (!determinism_globals.hashes)
			platform_log("determinism: can't write %s", hashes);
	}
	positions = config_string("debug.determinism_positions");
	if (positions && positions[0])
	{
		determinism_globals.positions = fopen(positions, "w");
		if (!determinism_globals.positions)
			platform_log("determinism: can't write %s", positions);
	}
	platform_log("determinism: %s, seed %lu, air_turn_aim %s",
		determinism_globals.mode == _determinism_record ? "recording" : "replaying",
		determinism_globals.seed, host_rules_host_air_turn_aim() ? "on" : "off");
}

static boolean determinism_active(
	void)
{
	determinism_read_settings();
	return determinism_globals.mode != _determinism_off && !determinism_globals.finished;
}

/* tools/bench.py stages a private copy under the isolated save root. */
boolean determinism_campaign_active(
	void)
{
	return determinism_globals.campaign_requested;
}

void determinism_campaign_update(
	boolean menu_loaded)
{
	struct game_state_header header;
	int config_boolean(char const *name);

	if (!menu_loaded || !determinism_active() || !config_boolean("debug.campaign_checkpoint"))
		return;
	if (determinism_globals.started)
		determinism_finish("returned to menu");
	if (determinism_globals.campaign_requested)
		return;
	determinism_globals.campaign_requested = TRUE;
	if (!game_state_read_persistent_storage_header(&header, sizeof(header)) ||
		!header.checksum || !memchr(header.map_name, 0, sizeof(header.map_name)) ||
		header.player_count != 1 || header.difficulty < 0 || header.difficulty >= NUMBER_OF_GAME_DIFFICULTY_LEVELS)
	{
		/* (it exits: main_set_map_name never sees a name with no end) */
		determinism_fail("invalid campaign checkpoint");
		return;
	}
	game_connection_set(_game_connection_local);
	main_set_difficulty(header.difficulty);
	main_set_map_name(header.map_name);
	main_menu_switch_to_single_player();
}

void determinism_campaign_loaded(
	boolean loaded)
{
	if (!determinism_campaign_active())
		return;
	if (!loaded)
		determinism_fail("checkpoint rejected");
	if (determinism_globals.started)
		determinism_finish("checkpoint reloaded");
	determinism_globals.checkpoint_loaded = TRUE;
	platform_log("determinism: campaign checkpoint loaded");
}

void determinism_campaign_revert(
	void)
{
	if (determinism_campaign_active() && determinism_globals.started)
		determinism_finish("checkpoint revert");
}

/* game_load: every game of the check plays from the same seed */
void determinism_check_game_load(
	unsigned long *random_seed)
{
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	determinism_fixed_step_seeds(random_seed);
#endif
	if (determinism_active())
	{
		void network_game_set_random_seed(long random_seed);

		memset(determinism_globals.have_facing, 0, sizeof(determinism_globals.have_facing));
		*random_seed = determinism_globals.seed;
		/* (and the network game's, which the host took from the clock: the
		multiplayer bots seed their own numbers from it as they join the
		game (mpbots.c's bot->random), and a replay's bots otherwise chose
		otherwise - a recording with bots went its own way from the bots'
		first random choice, about 5 s in on Guardian) */
		network_game_set_random_seed((long)determinism_globals.seed);
	}
#ifdef HALO_HALO2
	{
		/* a Halo 3 film's seed: kept, or the film's put back (halo2/h3_film.c) */
		void h3_film_game_load(unsigned long *random_seed);

		h3_film_game_load(random_seed);
	}
#endif
}

/* Only the view reads these angles. The controls and the actions the
simulation sees stay the same with the replay camera on or off. */
real_euler_angles2d const *determinism_camera_facing(
	short local_player_index)
{
	long player_index, slot;

	if (!determinism_globals.replay_camera || determinism_globals.finished || main_menu_is_active())
		return NULL;
	player_index = local_player_get_player_index(local_player_index);
	if (player_index == NONE)
		return NULL;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (slot < 0 || slot >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS || !determinism_globals.have_facing[slot])
		return NULL;
	return &determinism_globals.facing[slot];
}

/* players_update_before_game: the tick's actions recorded, or the
recording's put in their place; returns whether the tick has actions */
boolean determinism_check_actions(
	boolean dequeued,
	struct player_action *actions)
{
	long tick;

#if defined(HALO_HALO2) && !defined(HALO_RELEASE)
	{
		/* port (tests only): the Halo 3 probe's "gp act" buttons put in the
		first local player's action by the game tick (h3_gameplay.c) */
		void h3_gameplay_test_actions(boolean dequeued, struct player_action *actions);

		h3_gameplay_test_actions(dequeued, actions);
	}
#endif
#ifdef HALO_HALO2
	{
		/* a Halo 3 film's tick: recorded, or the film's in its place
		(halo2/h3_film.c) */
		boolean h3_film_dequeued(boolean dequeued);

		dequeued = h3_film_dequeued(dequeued);
	}
#endif
	if (!determinism_active() || main_menu_is_active())
		return dequeued;
	tick = game_time_get();
	if (determinism_campaign_active())
	{
		if (!determinism_globals.checkpoint_loaded)
			determinism_fail("checkpoint not loaded");
		if (determinism_globals.started && tick != determinism_globals.last_tick + 1)
			determinism_finish("campaign tick discontinuity");
		determinism_globals.last_tick = tick;
	}
	determinism_globals.started = TRUE;
	if (determinism_globals.mode == _determinism_record)
	{
		struct determinism_tick_header header;
		struct determinism_action recorded[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
		struct data_iterator iterator;
		struct player_datum *player;

		header.tick = tick;
		header.dequeued = dequeued ? 1 : 0;
		header.action_count = 0;
		if (dequeued)
		{
			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

				if (absolute_index < 0 || absolute_index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
					continue;
				recorded[header.action_count].player_absolute_index = absolute_index;
				recorded[header.action_count].action = actions[absolute_index];
				header.action_count++;
			}
		}
		fwrite(&header, sizeof(header), 1, determinism_globals.inputs);
		fwrite(recorded, sizeof(recorded[0]), (size_t)header.action_count, determinism_globals.inputs);
		return dequeued;
	}

	/* a replay: the recording's tick, which must be this one */
	if (!determinism_globals.have_next)
	{
		determinism_finish("the recording ran out");
		return dequeued;
	}
	if (determinism_globals.next.tick != tick)
	{
		platform_log("determinism: the recording's tick %ld is not the game's %ld", determinism_globals.next.tick, tick);
		if (determinism_globals.hashes)
			fprintf(determinism_globals.hashes, "# tick mismatch: recording %ld, game %ld\n", determinism_globals.next.tick, tick);
		determinism_finish("stopped");
		return dequeued;
	}
	{
		long index;

		/* Hold the last aim between queue updates. On an update forget
		players that left, so their slots can be reused. */
		if (determinism_globals.replay_camera && determinism_globals.next.dequeued)
			memset(determinism_globals.have_facing, 0, sizeof(determinism_globals.have_facing));
		for (index = 0; index < determinism_globals.next.action_count; index++)
		{
			long absolute_index = determinism_globals.next_actions[index].player_absolute_index;

			if (absolute_index >= 0 && absolute_index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
			{
				actions[absolute_index] = determinism_globals.next_actions[index].action;
				if (determinism_globals.replay_camera && determinism_globals.next.dequeued)
				{
					determinism_globals.facing[absolute_index] = actions[absolute_index].desired_facing;
					determinism_globals.have_facing[absolute_index] = TRUE;
				}
			}
		}
		dequeued = determinism_globals.next.dequeued ? TRUE : FALSE;
	}
	determinism_read_next();
	return dequeued;
}

/* FNV-1a, 64 bits */
static unsigned long long determinism_hash(
	unsigned long long hash,
	void const *data,
	size_t size)
{
	unsigned char const *bytes = (unsigned char const *)data;
	size_t index;

	for (index = 0; index < size; index++)
	{
		hash ^= bytes[index];
		hash *= 0x100000001B3ULL;
	}
	return hash;
}

#define DETERMINISM_HASH_START 0xCBF29CE484222325ULL
#define HASH_FIELD(hash, field) ((hash) = determinism_hash((hash), &(field), sizeof(field)))

/* every object's index, tag, parent, position, velocities, facing and
vitality, into hash; count, how many there are (a statement block: the
tick's check's) */
#define HASH_OBJECTS(hash, count) \
	{ \
		struct object_iterator objects; \
 \
		object_iterator_new(&objects, _object_mask_all, 0); \
		while (object_iterator_next(&objects)) \
		{ \
			struct object_datum *object = object_get(objects.index); \
 \
			HASH_FIELD(hash, objects.index); \
			HASH_FIELD(hash, object->definition_index); \
			HASH_FIELD(hash, object->object.parent_object_index); \
			HASH_FIELD(hash, object->object.position); \
			HASH_FIELD(hash, object->object.translational_velocity); \
			HASH_FIELD(hash, object->object.angular_velocity); \
			HASH_FIELD(hash, object->object.forward); \
			HASH_FIELD(hash, object->object.up); \
			HASH_FIELD(hash, object->object.body_vitality); \
			HASH_FIELD(hash, object->object.shield_vitality); \
			(count)++; \
		} \
	}

#ifdef HALO_HALO2
/* the hashes determinism_check_tick_end writes, for a Halo 3 film's checks
(halo2/h3_film.c): the whole state's, the random seed and the objects
counted. TRUE: hashed */
boolean determinism_check_state_hash(
	unsigned long long *all,
	unsigned long *seed,
	long *count)
{
	unsigned long long players_hash = DETERMINISM_HASH_START;
	unsigned long long objects_hash = DETERMINISM_HASH_START;
	unsigned long long scores_hash = DETERMINISM_HASH_START;
	unsigned long long all_hash = DETERMINISM_HASH_START;
	unsigned long random_seed = get_random_seed();
	long object_count = 0;
	struct data_iterator iterator;
	struct player_datum *player;
	boolean can_score = game_engine_running() ? game_engine_can_score() : FALSE;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long score = game_engine_running() && game_engine && game_engine->get_player_score ?
			game_engine->get_player_score(iterator.datum_index, _get_score_individual) : 0;

		HASH_FIELD(players_hash, iterator.datum_index);
		HASH_FIELD(players_hash, player->unit_index);
		HASH_FIELD(players_hash, player->team_index);
		HASH_FIELD(players_hash, player->respawn_timer);
		HASH_FIELD(players_hash, player->statistics.kills[0]);
		HASH_FIELD(players_hash, player->statistics.deaths);
		HASH_FIELD(scores_hash, iterator.datum_index);
		HASH_FIELD(scores_hash, score);
	}
	HASH_FIELD(scores_hash, can_score);
	HASH_OBJECTS(objects_hash, object_count)
	HASH_FIELD(all_hash, random_seed);
	HASH_FIELD(all_hash, players_hash);
	HASH_FIELD(all_hash, objects_hash);
	HASH_FIELD(all_hash, scores_hash);
	*all = all_hash;
	*seed = random_seed;
	*count = object_count;
	return TRUE;
}
#endif

/* the tick loop (game_time.c), after each tick */
void determinism_check_tick_end(
	void)
{
	unsigned long long players_hash = DETERMINISM_HASH_START;
	unsigned long long objects_hash = DETERMINISM_HASH_START;
	unsigned long long scores_hash = DETERMINISM_HASH_START;
	unsigned long long all_hash;
	unsigned long seed;
	long object_count = 0;
	long tick;

#ifdef HALO_HALO2
	/* (Halo 2 mode's per-tick state trace, HALO_STATE_TRACE: verification
	only, with or without the check - port/linux/game/halo2/h2_state_trace.c) */
	{ void h2_state_trace_tick(void); h2_state_trace_tick(); }
	/* (a Halo 3 film's check of the tick: halo2/h3_film.c) */
	{ void h3_film_tick_end(void); h3_film_tick_end(); }
#endif
	if (!determinism_active() || !determinism_globals.started || main_menu_is_active())
		return;
	/* (the tick just run: game_time_get has moved past it) */
	tick = game_time_get() - 1;
	seed = get_random_seed();
	{
		struct data_iterator iterator;
		struct player_datum *player;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long score = game_engine_running() && game_engine && game_engine->get_player_score ?
				game_engine->get_player_score(iterator.datum_index, _get_score_individual) : 0;

			HASH_FIELD(players_hash, iterator.datum_index);
			HASH_FIELD(players_hash, player->unit_index);
			HASH_FIELD(players_hash, player->team_index);
			HASH_FIELD(players_hash, player->respawn_timer);
			HASH_FIELD(players_hash, player->statistics.kills[0]);
			HASH_FIELD(players_hash, player->statistics.deaths);
			HASH_FIELD(scores_hash, iterator.datum_index);
			HASH_FIELD(scores_hash, score);
			if (determinism_globals.positions && player->unit_index != NONE)
			{
				struct unit_datum *unit = unit_get(player->unit_index);

				fprintf(determinism_globals.positions, "%ld %ld %ld %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %d %d\n",
					tick, (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), (long)player->unit_index,
					unit->object.position.x, unit->object.position.y, unit->object.position.z,
					unit->object.translational_velocity.i, unit->object.translational_velocity.j,
					unit->object.translational_velocity.k, unit->object.body_vitality, unit->object.shield_vitality,
					(int)unit->unit.grenade_counts[0], (int)unit->unit.grenade_counts[1]);
			}
		}
	}
	{
		boolean can_score = game_engine_running() ? game_engine_can_score() : FALSE;

		HASH_FIELD(scores_hash, can_score);
	}
	HASH_OBJECTS(objects_hash, object_count)
	all_hash = DETERMINISM_HASH_START;
	HASH_FIELD(all_hash, seed);
	HASH_FIELD(all_hash, players_hash);
	HASH_FIELD(all_hash, objects_hash);
	HASH_FIELD(all_hash, scores_hash);
	if (determinism_globals.hashes)
	{
		fprintf(determinism_globals.hashes, "%ld %016llx rng=%08lx players=%016llx objects=%016llx scores=%016llx count=%ld\n",
			tick, all_hash, seed, players_hash, objects_hash, scores_hash, object_count);
	}
	determinism_globals.ticks_done++;
	if (determinism_globals.ticks_limit > 0 && determinism_globals.ticks_done >= determinism_globals.ticks_limit)
		determinism_finish("done");
}

/* the ticks the check's game has run, -1 before it starts or without the
check (debug.frame_log's: the benchmark's frames counted from the same
tick on every build) */
long determinism_check_ticks_done(
	void)
{
	if (determinism_globals.mode == _determinism_off || !determinism_globals.started)
		return -1;
	return determinism_globals.ticks_done;
}

/* game_time.c (Halo 2 mode builds): whether the game runs one tick a frame -
a check's game, recorded or replayed, so that what the main loop does
between frames (a BSP switch, a cinematic's skip, a revert: main.c) comes
after the same tick in every run, not after however many ticks a frame ran
(01b's second BSP came a tick apart in a recording and its replay) */
boolean determinism_check_tick_a_frame(
	void)
{
	return determinism_active();
}

/* whether a check's game is on (player_control.c): a cutscene is not
skipped then. The skip is the A button, read outside the player actions a
recording holds, and its revert happens between frames: a recording whose
scripted bot pressed A skipped the opening cutscene that its replays played
through, so a campaign level differed from its first ticks */
boolean determinism_check_active(
	void)
{
	return determinism_active();
}

/* whether a replay is playing a recording now: render.c's render_tuning
lets the drawing knobs go as far as in a local game only then (a setting
naming no recording, or one that ran out, is no replay) */
boolean determinism_check_replaying(
	void)
{
	return determinism_active() && determinism_globals.mode == _determinism_replay;
}

#else

boolean determinism_check_tick_a_frame(
	void)
{
	return FALSE;
}

boolean determinism_check_active(
	void)
{
	return FALSE;
}

long determinism_check_ticks_done(
	void)
{
	return -1;
}

boolean determinism_check_replaying(
	void)
{
	return FALSE;
}

void determinism_check_game_load(
	unsigned long *random_seed)
{
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	determinism_fixed_step_seeds(random_seed);
#endif
	(void)random_seed;
}

boolean determinism_check_actions(
	boolean dequeued,
	struct player_action *actions)
{
	(void)actions;
	return dequeued;
}

void determinism_check_tick_end(
	void)
{
}

#ifdef HALO_HALO2
boolean determinism_check_state_hash(
	unsigned long long *all,
	unsigned long *seed,
	long *count)
{
	*all = 0;
	*seed = 0;
	*count = 0;
	return FALSE;
}
#endif

#ifndef HALO_CONSOLE_NO_NETWORK_TEST
/* a console's network test for its menus' games alone
(HALO_CONSOLE_NETWORK_TEST_MENU_ONLY, halo_port_features.h): the cameras, the
saved game and the test's update still ask these (observer.h's declaration is
the network test's), so they answer that nothing is checked */
boolean determinism_campaign_active(
	void)
{
	return FALSE;
}

void determinism_campaign_update(
	boolean menu_loaded)
{
	(void)menu_loaded;
}

real_euler_angles2d const *determinism_camera_facing(
	short local_player_index)
{
	(void)local_player_index;
	return NULL;
}

#endif

#endif
