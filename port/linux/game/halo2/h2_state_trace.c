/*
H2_STATE_TRACE.C

port: a per-tick state trace of a Halo 2 / Halo 3 mode game (verification,
tests only), in the plain CSV format that the replay check
(scripts/verify/replay_check.sh) and the emulator traces (xemu / Xenia
memory reads, written by the gameplay rounds' tools) share, so that two runs
of this build, or this build and the original game in an emulator, can be
set side by side tick by tick (tools/state_trace_diff.py; the format is
documented there and in docs/verify/state_trace.md).

HALO_STATE_TRACE=<file>      write the trace (off without it)
HALO_STATE_TRACE_EVERY=<N>   one tick in N (default 1: every tick)
HALO_STATE_TRACE_LABEL=<s>   a "# label=" line (the harness's name for the run)
HALO_STATE_TRACE_OBJECTS=<file>  also every object, a row each tick (finding which object a
                             digest difference comes from): tick,object,tag,parent,x,y,z,
                             vx,vy,vz,body,shield,yaw,pitch,roll (the same CSV rules; "object" keys the rows;
                             vehphys1: yaw/pitch/roll radians, roll = left side up)
HALO_STATE_TRACE_ACTORS=<file>   also every AI actor, a row each tick. Halo 3 levels (with
                             HALO_STATE_TRACE; AI behaviour against an emulator's: docs/verify.md
                             "actors table"): tick,actor,unit,char,team,x,y,z,body,shield,dead,
                             action,combat,target,target_dist,fire,mag,heat,gthrow,cover,flee,
                             berserk,vehicle,seat ("actor" keys the rows). Halo 2 levels (works
                             without HALO_STATE_TRACE): tick,actor,character,squad,team,x,y,z,
                             speed,status,beh,action,target,distance,body,shield,fire,unit,crouch -
                             status on the spec's 0..9 scale, beh the spec's behaviour name
                             (h2_ai_spec.inc). The header is written with the first row, once
                             the game (and so the table's kind) is known
HALO_STATE_TRACE_EVENTS=<file>   (Halo 2 levels) events as they happen:
                             tick,kind,id,other,a,b,c,d,text - status (actor, target, old,
                             new), beh (actor, -, old, new, shield, body, "old>new who"),
                             tell (actor told, source, delay), fire (actor, weapon object,
                             text weapon), damage (object, owner, shield before/after, body
                             before/after in points, text effect|victim|max shield|max body)

Each tick, after it has run (determinism_check.c's tick end, the same place
the determinism check hashes the state), one row per player with a unit:

  tick,player,x,y,z,vx,vy,vz,yaw,pitch,body,shield,dead,weapon,mag,reserve,
  frags,plasmas,objects,actors,rng,h_objects,h_actors,h_unit

(velocities in world units a second, vitality as fractions of the maximum,
angles in radians; floats printed so that they read back to the same bits).
A tick with no player unit gets one row with player -1 and the globals.
The main menu's ticks are left out, as the determinism check's are.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "items/weapons.h"
#include "ai/actors.h"
#include "ai/props.h"
#include "main/main.h"
#include "math/real_math.h"
#include "interface/ui_widget.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the trace is the test's file, by host path (as determinism_check.c's) */
#ifdef fopen
#undef fopen
#endif

boolean halo2_mode_active(void);
boolean halo3_mode_active(void);
void platform_log(char const *format, ...);

#define STATE_TRACE_VERSION 1

static struct
{
	boolean read;
	FILE *file;
	FILE *objects;
	FILE *actors;
	FILE *events;
	boolean actors_header;
	long every;
	long rows;
} state_trace_globals;

static void state_trace_close(
	void)
{
	if (state_trace_globals.file)
	{
		fclose(state_trace_globals.file);
		state_trace_globals.file = NULL;
	}
	if (state_trace_globals.objects)
	{
		fclose(state_trace_globals.objects);
		state_trace_globals.objects = NULL;
	}
	if (state_trace_globals.actors)
	{
		fclose(state_trace_globals.actors);
		state_trace_globals.actors = NULL;
	}
	if (state_trace_globals.events)
	{
		fclose(state_trace_globals.events);
		state_trace_globals.events = NULL;
	}
}

static void state_trace_open(
	void)
{
	char const *path;
	char const *every;

	if (state_trace_globals.read)
		return;
	state_trace_globals.read = TRUE;
	/* (the actors and events tables work without HALO_STATE_TRACE: the Halo 2 AI spec's
	traces; the actors' header comes with the first row, state_trace_actors_header) */
	path = getenv("HALO_STATE_TRACE_ACTORS");
	if (path && path[0])
		state_trace_globals.actors = fopen(path, "w");
	path = getenv("HALO_STATE_TRACE_EVENTS");
	if (path && path[0] && (state_trace_globals.events = fopen(path, "w")) != NULL)
		fprintf(state_trace_globals.events, "# chupa-state-trace %d\n# source=chupathingy\n# kind=events\n# tick_rate=%d\n"
			"tick,kind,id,other,a,b,c,d,text\n", STATE_TRACE_VERSION, (int)TICKS_PER_SECOND);
	if (state_trace_globals.actors || state_trace_globals.events)
		atexit(state_trace_close);
	path = getenv("HALO_STATE_TRACE");
	if (!path || !path[0])
		return;
	state_trace_globals.file = fopen(path, "w");
	if (!state_trace_globals.file)
	{
		platform_log("state trace: can't write %s", path);
		return;
	}
	platform_log("state trace: writing %s", path);
	path = getenv("HALO_STATE_TRACE_OBJECTS");
	if (path && path[0])
	{
		state_trace_globals.objects = fopen(path, "w");
		if (state_trace_globals.objects)
			fprintf(state_trace_globals.objects, "# chupa-state-trace %d\n# source=chupathingy\n# kind=objects\n"
				"tick,object,tag,parent,x,y,z,vx,vy,vz,body,shield,yaw,pitch,roll\n", STATE_TRACE_VERSION);
	}
	every = getenv("HALO_STATE_TRACE_EVERY");
	state_trace_globals.every = every && atol(every) > 0 ? atol(every) : 1;
	if (!state_trace_globals.actors && !state_trace_globals.events)
		atexit(state_trace_close);
	fprintf(state_trace_globals.file, "# chupa-state-trace %d\n", STATE_TRACE_VERSION);
	fprintf(state_trace_globals.file, "# source=chupathingy\n# tick_rate=%d\n", (int)TICKS_PER_SECOND);
	platform_log("state trace: every %ld ticks%s", state_trace_globals.every,
		state_trace_globals.objects ? ", and every object" : "");
}

boolean h2_ai_spec_actor_row(long actor_index, char *out, size_t size);

/* (h2_ai.c, h2_ai_spec.inc) whether events are written */
boolean h2_state_trace_events_on(
	void)
{
	state_trace_open();
	return state_trace_globals.events != NULL;
}

/* (h2_ai.c, h2_ai_spec.inc) one event, at the tick being run (the actors' rows of the same tick carry the same
number); an actor id is its absolute index, as in the actors' rows */
void h2_state_trace_event(
	char const *kind,
	long id,
	long other,
	double a,
	double b,
	double c,
	double d,
	char const *text)
{
	char clean[200];
	size_t k;

	if (!h2_state_trace_events_on())
		return;
	snprintf(clean, sizeof(clean), "%s", text ? text : "");
	for (k = 0; clean[k]; k++)
	{
		if (clean[k] == ',' || clean[k] == '\n')
			clean[k] = ';';
	}
	fprintf(state_trace_globals.events, "%ld,%s,%ld,%ld,%.6g,%.6g,%.6g,%.6g,%s\n", (long)game_time_get(), kind,
		id != NONE && strcmp(kind, "damage") ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(id) : id,
		other, a, b, c, d, clean);
}

/* (HALO_STATE_TRACE_ACTORS) the table's header, with its first row: Halo 3's columns
or the Halo 2 AI spec's, by the game being played */
static void state_trace_actors_header(
	void)
{
	if (state_trace_globals.actors_header || !state_trace_globals.actors)
		return;
	state_trace_globals.actors_header = TRUE;
	if (halo3_mode_active())
		fprintf(state_trace_globals.actors, "# chupa-state-trace %d\n# source=chupathingy\n# kind=actors\n# tick_rate=%d\n"
			"tick,actor,unit,char,team,x,y,z,body,shield,dead,action,combat,target,target_dist,fire,mag,heat,gthrow,cover,flee,"
			"berserk,vehicle,seat\n", STATE_TRACE_VERSION, (int)TICKS_PER_SECOND);
	else
		fprintf(state_trace_globals.actors, "# chupa-state-trace %d\n# source=chupathingy\n# kind=actors\n# tick_rate=%d\n"
			"tick,actor,character,squad,team,x,y,z,speed,status,beh,action,target,distance,body,shield,fire,unit,crouch\n",
			STATE_TRACE_VERSION, (int)TICKS_PER_SECOND);
}

/* FNV-1a, 64 bits (as determinism_check.c's) */
static unsigned long long state_trace_hash(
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

#define TRACE_HASH_START 0xCBF29CE484222325ULL
#define TRACE_HASH(hash, field) ((hash) = state_trace_hash((hash), &(field), sizeof(field)))

/* (HALO_STATE_TRACE_ACTORS) one actor's row: its unit's character (the
unit's tag name, last part), team, position, vitality fractions, this
engine's action (actors.h _actor_action_*: 3 fight, 4 flee, 5 uncover, 6
guard, 7 search, 9 vehicle, 10 charge) and combat status, its target
(the target prop's object, -1 none) and distance, its fire state, the held
weapon's rounds loaded and heat (shots are the drops of one, the rises of
the other), the unit's grenade throw state (0 idle), whether it sought
cover in the last second, flees, berserks, and its vehicle and seat */
static void state_trace_actor_row(
	FILE *file,
	long tick,
	long actor_index,
	struct actor_datum *actor)
{
	struct unit_datum *unit = actor->meta.unit_index != NONE ? (struct unit_datum *)object_try_and_get(actor->meta.unit_index) : NULL;
	struct weapon_datum *weapon = NULL;
	char const *name = "";
	long target = NONE;
	real target_distance = -1.0f;
	long now = game_time_get();
	long cover_time;
	int mag = -1;
	real heat = 0.0f;

	if (!unit || !TEST_FLAG(_object_mask_unit, unit->object.type))
	{
		fprintf(file, "%ld,%ld,%ld,,%d,,,,,,,%d,%d,,,,,,,,,,,\n", tick, (long)actor_index, (long)actor->meta.unit_index,
			(int)actor->meta.team_index, (int)actor->state.action, (int)actor->state.combat_status);
		return;
	}
	{
		char const *tag = tag_get_name(unit->definition_index);
		char const *slash = tag ? strrchr(tag, '\\') : NULL;

		name = slash ? slash + 1 : tag ? tag : "";
	}
	if (actor->target.target_prop_index != NONE)
	{
		struct prop_datum *prop = prop_get(actor->target.target_prop_index);

		target = prop->unit_index;
		target_distance = prop->distance;
	}
	{
		short slot = unit->unit.current_weapon_index;

		if (slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT && unit->unit.weapon_object_indices[slot] != NONE)
			weapon = weapon_try_and_get(unit->unit.weapon_object_indices[slot]);
		if (weapon)
		{
			mag = weapon->weapon.magazines[0].rounds_loaded;
			heat = weapon->weapon.heat;
		}
	}
	cover_time = MAX(actor->emotions.last_defensive_cover_seeking_time, actor->emotions.last_active_cover_seeking_time);
	fprintf(file, "%ld,%ld,%ld,%s,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%d,%d,%d,%ld,%.9g,%d,%d,%.9g,%d,%d,%d,%d,%ld,%d\n",
		tick, (long)actor_index, (long)actor->meta.unit_index, name, (int)actor->meta.team_index,
		unit->object.position.x, unit->object.position.y, unit->object.position.z,
		unit->object.body_vitality, unit->object.shield_vitality,
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? 1 : 0,
		(int)actor->state.action, (int)actor->state.combat_status, target, target_distance,
		(int)actor->control.fire_state, mag, heat, (int)unit->unit.grenade_throw_state,
		cover_time > 0 && now - cover_time < TICKS_PER_SECOND ? 1 : 0,
		actor->state.action == _actor_action_flee ? 1 : 0, actor->emotions.berserk ? 1 : 0,
		(long)unit->object.parent_object_index, (int)unit->unit.parent_seat_index);
}

/* the tick loop's end, through determinism_check_tick_end (Halo 2 mode only) */
void h2_state_trace_tick(
	void)
{
	static boolean map_written = FALSE;
	FILE *file;
	long tick;
	unsigned long seed;
	unsigned long long objects_hash = TRACE_HASH_START;
	unsigned long long actors_hash = TRACE_HASH_START;
	long object_count = 0;
	long actor_count = 0;
	boolean any = FALSE;

	state_trace_open();
	if (state_trace_globals.actors && actor_data && !main_menu_is_active() && halo2_mode_active() &&
		!halo3_mode_active())
	{
		struct data_iterator iterator;
		char row[400];

		data_iterator_new(&iterator, actor_data);
		while (data_iterator_next(&iterator) != NULL)
		{
			if (h2_ai_spec_actor_row(iterator.datum_index, row, sizeof(row)))
			{
				state_trace_actors_header();
				fprintf(state_trace_globals.actors, "%ld,%ld,%s\n", (long)game_time_get() - 1,
					(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), row);
			}
		}
		if ((game_time_get() & 31) == 0)
			fflush(state_trace_globals.actors);
	}
	if (state_trace_globals.events && (game_time_get() & 31) == 0)
		fflush(state_trace_globals.events);
	file = state_trace_globals.file;
	if (!file || main_menu_is_active())
		return;
	tick = game_time_get() - 1;
	if (tick % state_trace_globals.every)
		return;
	if (!map_written)
	{
		char const *map = main_get_map_name();

		/* (the game and map once a game runs: the mode is known by then) */
		char const *label = getenv("HALO_STATE_TRACE_LABEL");

		/* (the game and map once a game runs: the mode is known by then.
		map is the engine's map - in Halo 3 mode the kit it is built on;
		label is the harness's name for the run) */
		fprintf(file, "# game=%s\n# map=%s\n# label=%s\n", halo3_mode_active() ? "halo3" : halo2_mode_active() ? "halo2" : "halo1",
			map ? map : "", label ? label : "");
		fprintf(file, "tick,player,x,y,z,vx,vy,vz,yaw,pitch,body,shield,dead,weapon,mag,reserve,frags,plasmas,"
			"objects,actors,rng,h_objects,h_actors,h_unit\n");
		map_written = TRUE;
	}
	seed = get_random_seed();
	{
		struct object_iterator objects;

		object_iterator_new(&objects, _object_mask_all, 0);
		while (object_iterator_next(&objects))
		{
			struct object_datum *object = object_get(objects.index);

			TRACE_HASH(objects_hash, objects.index);
			TRACE_HASH(objects_hash, object->definition_index);
			TRACE_HASH(objects_hash, object->object.parent_object_index);
			TRACE_HASH(objects_hash, object->object.position);
			TRACE_HASH(objects_hash, object->object.translational_velocity);
			TRACE_HASH(objects_hash, object->object.angular_velocity);
			TRACE_HASH(objects_hash, object->object.forward);
			TRACE_HASH(objects_hash, object->object.up);
			TRACE_HASH(objects_hash, object->object.body_vitality);
			TRACE_HASH(objects_hash, object->object.shield_vitality);
			if (state_trace_globals.objects)
			{
				char const *name = tag_get_name(object->definition_index);
				char const *slash = name ? strrchr(name, '\\') : NULL;

				/* (vehphys1: the orientation too - yaw of the forward vector, pitch (nose up +), roll (the left vector's
				height over the up vector's: left side up +), radians - so a vehicle's slide and body roll can be read) */
				real_vector3d const *fv = &object->object.forward, *uv = &object->object.up;
				real_vector3d lv;

				cross_product3d(uv, fv, &lv);
				fprintf(state_trace_globals.objects, "%ld,%ld,%s,%ld,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",
					tick, (long)objects.index, slash ? slash + 1 : name ? name : "", (long)object->object.parent_object_index,
					object->object.position.x, object->object.position.y, object->object.position.z,
					object->object.translational_velocity.i * TICKS_PER_SECOND,
					object->object.translational_velocity.j * TICKS_PER_SECOND,
					object->object.translational_velocity.k * TICKS_PER_SECOND,
					object->object.body_vitality, object->object.shield_vitality,
					atan2(fv->j, fv->i), asin(fv->k < -1.0f ? -1.0f : fv->k > 1.0f ? 1.0f : fv->k), atan2(lv.k, uv->k));
			}
			object_count++;
		}
	}
	if (actor_data)
	{
		struct data_iterator iterator;
		struct actor_datum *actor;

		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			TRACE_HASH(actors_hash, iterator.datum_index);
			TRACE_HASH(actors_hash, actor->meta.unit_index);
			TRACE_HASH(actors_hash, actor->meta.active);
			TRACE_HASH(actors_hash, actor->meta.dormant);
			TRACE_HASH(actors_hash, actor->meta.encounter_index);
			TRACE_HASH(actors_hash, actor->meta.squad_index);
			TRACE_HASH(actors_hash, actor->meta.team_index);
			TRACE_HASH(actors_hash, actor->state.mode);
			TRACE_HASH(actors_hash, actor->state.action);
			TRACE_HASH(actors_hash, actor->state.combat_status);
			if (state_trace_globals.actors && halo3_mode_active())
			{
				state_trace_actors_header();
				state_trace_actor_row(state_trace_globals.actors, tick, iterator.datum_index, actor);
			}
			actor_count++;
		}
	}
	{
		struct data_iterator iterator;
		struct player_datum *player;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *unit;
			struct weapon_datum *weapon = NULL;
			char const *weapon_name = "";
			short slot;
			real yaw;
			real pitch;
			int mag = -1;
			int reserve = -1;
			unsigned long long unit_control_hash;

			if (player->unit_index == NONE)
				continue;
			unit = unit_get(player->unit_index);
			slot = unit->unit.current_weapon_index;
			if (slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT && unit->unit.weapon_object_indices[slot] != NONE)
				weapon = weapon_try_and_get(unit->unit.weapon_object_indices[slot]);
			if (weapon)
			{
				char const *name = tag_get_name(weapon->definition_index);
				char const *slash = name ? strrchr(name, '\\') : NULL;

				weapon_name = slash ? slash + 1 : name ? name : "";
				mag = weapon->weapon.magazines[0].rounds_loaded;
				reserve = weapon->weapon.magazines[0].rounds_total;
			}
			{
				unsigned long long unit_hash = TRACE_HASH_START;

				TRACE_HASH(unit_hash, unit->unit.control_flags);
				TRACE_HASH(unit_hash, unit->unit.desired_facing_vector);
				TRACE_HASH(unit_hash, unit->unit.desired_aiming_vector);
				TRACE_HASH(unit_hash, unit->unit.aiming_vector);
				TRACE_HASH(unit_hash, unit->unit.desired_looking_vector);
				TRACE_HASH(unit_hash, unit->unit.looking_vector);
				TRACE_HASH(unit_hash, unit->unit.throttle);
				TRACE_HASH(unit_hash, unit->unit.primary_trigger);
				TRACE_HASH(unit_hash, unit->unit.animation.state);
				TRACE_HASH(unit_hash, unit->unit.current_weapon_index);
				unit_control_hash = unit_hash;
			}
			yaw = (real)atan2(unit->unit.aiming_vector.j, unit->unit.aiming_vector.i);
			pitch = (real)asin(fmax(-1.0, fmin(1.0, unit->unit.aiming_vector.k)));
			fprintf(file, "%ld,%ld,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d,%s,%d,%d,%d,%d,%ld,%ld,%08lx,%016llx,%016llx,%016llx\n",
				tick, (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index),
				unit->object.position.x, unit->object.position.y, unit->object.position.z,
				unit->object.translational_velocity.i * TICKS_PER_SECOND,
				unit->object.translational_velocity.j * TICKS_PER_SECOND,
				unit->object.translational_velocity.k * TICKS_PER_SECOND,
				yaw, pitch, unit->object.body_vitality, unit->object.shield_vitality,
				TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? 1 : 0, weapon_name, mag, reserve,
				(int)unit->unit.grenade_counts[0], (int)unit->unit.grenade_counts[1],
				object_count, actor_count, seed, objects_hash, actors_hash, unit_control_hash);
			any = TRUE;
		}
	}
	if (!any)
	{
		fprintf(file, "%ld,-1,,,,,,,,,,,,,,,,,%ld,%ld,%08lx,%016llx,%016llx,\n",
			tick, object_count, actor_count, seed, objects_hash, actors_hash);
	}
	if (++state_trace_globals.rows % 30 == 0)
		fflush(file);
}
