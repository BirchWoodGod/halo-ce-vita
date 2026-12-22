/*
H3_ANIM.C

port: Halo 3's animation rules that change play, from the written Halo 3
behaviour specs (clean-room builder, animation round 1: spec h3/animation.md,
animation-graphs.md, animation-gameplay.md). On a Halo 3 level only;
HALO_H3_ANIM_SPEC=0 turns every rule here off (the engine's own timing, as
before this round). The animations' lengths and key frames are the made
graphs' own (h3_animation.c reads them from the disc's graphs).

- grenade: in the hand in update 1, let go on the third-person key frame
  (update 8), the weapon back on the throw's last frame (37)  (AN-8, A-3, A-7)
- melee: ready again at max(first-person, third-person - 1) frames  (AN-7, A-9)
- reload: usable at the first-person allow-interrupt frame or the
  third-person reload's end, the earlier  (AN-6, A-8; h3_gameplay.c's reload)
- switch: begins on Y's release; put-away, then in the hand, then ready
  (25 / 24 updates)  (AN-9, A-10; player_control.c, units.c)
- seats: the exit animation from its frame 0, the unit let go on its last
  frame  (AN-14, A-11)
- movement: the move cycle's playback rate by speed (AN-1 table), crouching
  at a full stick (AN-2), turning in place past 80 degrees (AN-3)
- poses: the upper body 60 degrees off the body running forward, the head
  45 (AN-4, pose only)
- hits: Spartans never flinch (AN-11)
- AI: an AI biped moves at its move animation's own speed (AN-16)

Logs: HALO_H3_ANIM_LOG=1 (2: also the AI's speeds).

The animation trace (tests only): HALO_H3_ANIM_TRACE=FILE writes a CSV row
per tick per player unit (HALO_H3_ANIM_TRACE_AI=1: every biped) - the unit's
animation state, its base / action / overlay animations and frames, its
speed, facing, aim and look relative to the body, its weapon's state and the
grenade/melee/seat state, its soft ping. A row is written before the tick's
objects update: the animations are those after the update before, the
control flags this tick's.

The probe (HALO_TEST_COMMANDS, through h3_equipment.c's "@equip"):
  @equip an script FILE    FILE's "TICKS COMMAND" lines, on the tick, from
                           when the player first holds a weapon
  @equip an press B N [LX LY RX RY]  pad buttons (1 RT, 2 LT, 4 LS, 8 A, 16 B,
                           64 Y, 128 X, 512 RB) and sticks held N ticks
  @equip an give NAME      a weapon added to the player's
  @equip an screens        the player's aim/look screens
  @equip an movespeeds     each biped kind's move animations' own speeds
*/

#include "cseries.h"
#include "h3_anim.h"

#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "units/units.h"
#include "units/unit_definitions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

#define AN_UNITS 2048

enum
{
	AN_KIND_OTHER = 0,
	AN_KIND_GRUNT,
	AN_KIND_JACKAL,
	AN_KIND_BRUTE,
	AN_KIND_HUNTER,
	AN_KIND_HUMAN,
	AN_KIND_ELITE,
	AN_KIND_SPARTAN,
};

static int an_kind(struct unit_datum *unit);

/* ---------- the switch */

boolean h3_anim_spec(void)
{
	static int asked = -1;

	if (asked < 0)
	{
		char const *value = getenv("HALO_H3_ANIM_SPEC");

		asked = !(value && value[0] == '0');
	}
	return asked && h3_level_direct_loaded();
}

/* (diagnosis) HALO_H3_ANIM_SKIP=a,b,...: these rules left off - throw,
melee, reload, switch, seats, cycles, crouch, turn, poses, flinch, ai,
push (round 3: a round's push on a living biped, no turn or lift).
Combined build, the Fable anim1/camp5 audit's A3: switch (stacks with
h3_spec_player.c's W-13 gate: every switch 3-4 updates slow; A-1/A-5),
cycles (the playback rate re-fires and skips frame events: A-2) and poses
(never shown to do anything) are OFF by default; HALO_H3_ANIM_ON=a,b,...
turns them on. The environment is read once (A-8) */
#define AN_OFF_BY_DEFAULT "blend", "poses", "enterside"

static boolean an_on(char const *rule)
{
	static int read;
	static char skip[128], on[128];

	if (!read)
	{
		char const *value = getenv("HALO_H3_ANIM_SKIP");

		snprintf(skip, sizeof(skip), "%s", value ? value : "");
		value = getenv("HALO_H3_ANIM_ON");
		snprintf(on, sizeof(on), "%s", value ? value : "");
		read = 1;
	}
	if (!h3_anim_spec() || (skip[0] && strstr(skip, rule)))
		return FALSE;
	/* (animation round 2: the groups OFF by default, each until its tests
	pass on one committed binary - work notes, not the spec) */
	{
		static char const *const off_by_default[] = { AN_OFF_BY_DEFAULT };
		size_t k;

		for (k = 0; k < NUMBEROF(off_by_default); k++)
		{
			if (off_by_default[k][0] && !strcmp(rule, off_by_default[k]))
				return on[0] && strstr(on, rule) != NULL;
		}
	}
	return TRUE;
}

/* ---------- names */

static char const *an_short_name(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "-";
}

static struct animation const *an_animation(long graph_index, short animation_index)
{
	struct animation_graph *graph;

	if (graph_index == NONE || animation_index == NONE)
		return NULL;
	graph = animation_graph_definition_get(graph_index);
	if (!graph || animation_index < 0 || animation_index >= graph->animations.count)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&graph->animations, animation_index, struct animation);
}

/* ---------- the unit's animations by the engine's lookup (its stance:
seat, weapon class, weapon type), h3_animation.c's graph made from the
disc's */

static struct animation_graph_weapon_class *an_weapon_class(struct unit_datum *unit, struct animation_graph **graph_out)
{
	long graph_index = unit_definition_get(unit->definition_index)->object.animation_graph.index;
	struct animation_graph *graph;
	struct animation_graph_unit_seat *seat;

	if (graph_index == NONE)
		return NULL;
	graph = animation_graph_definition_get(graph_index);
	if (unit->unit.animation.seat_index < 0 || unit->unit.animation.seat_index >= graph->unit_seats.count)
		return NULL;
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	if (unit->unit.animation.weapon_index < 0 || unit->unit.animation.weapon_index >= seat->weapon_classes.count)
		return NULL;
	*graph_out = graph;
	return TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index, struct animation_graph_weapon_class);
}

/* the frame count of the stance's weapon class animation (units.h
_unit_weapon_class_animation_...), 0 none */
static short an_class_frames(struct unit_datum *unit, short which)
{
	struct animation_graph *graph = NULL;
	struct animation_graph_weapon_class *weapon_class = an_weapon_class(unit, &graph);
	short index;

	if (!weapon_class || which >= weapon_class->animations.count)
		return 0;
	index = animation_graph_animation_index_get(&weapon_class->animations)[which].animation_index;
	if (index == NONE || index >= graph->animations.count)
		return 0;
	return TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation)->frame_count;
}

/* the same of the stance's weapon type animation (0 reload, 8 melee) */
static short an_type_frames(struct unit_datum *unit, short which)
{
	struct animation_graph *graph = NULL;
	struct animation_graph_weapon_class *weapon_class = an_weapon_class(unit, &graph);
	struct animation_graph_weapon_type *weapon_type;
	short index;

	if (!weapon_class || unit->unit.animation.weapon_type_index < 0 ||
		unit->unit.animation.weapon_type_index >= weapon_class->weapon_types.count)
		return 0;
	weapon_type = TAG_BLOCK_GET_ELEMENT(&weapon_class->weapon_types, unit->unit.animation.weapon_type_index, struct animation_graph_weapon_type);
	if (which >= weapon_type->animations.count)
		return 0;
	index = animation_graph_animation_index_get(&weapon_type->animations)[which].animation_index;
	if (index == NONE || index >= graph->animations.count)
		return 0;
	return TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation)->frame_count;
}

/* the stance's weapon class animation started on the action layer as
unit_animation_start_action does it, without its random choice of a
variation (ready and put-away have none here; the choice draws on the
game's random numbers and would shift everything after it) */
static boolean an_start_class_action(long unit_index, short which, char action)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct animation_graph *graph = NULL;
	struct animation_graph_weapon_class *weapon_class = unit ? an_weapon_class(unit, &graph) : NULL;
	short index;

	if (!weapon_class || which >= weapon_class->animations.count)
		return FALSE;
	index = animation_graph_animation_index_get(&weapon_class->animations)[which].animation_index;
	if (index == NONE || index >= graph->animations.count)
		return FALSE;
	unit->unit.animation.action_animation.index = index;
	unit->unit.animation.action_animation.frame_index = 0;
	unit->unit.animation.action = action;
	return TRUE;
}

static int an_log(void)
{
	static int asked = -1;

	if (asked < 0)
		asked = getenv("HALO_H3_ANIM_LOG") ? atoi(getenv("HALO_H3_ANIM_LOG")) : 0;
	return asked;
}

/* ---------- player weapon actions (spec h3/animation.md AN-6..AN-9,
animation-gameplay.md A-3, A-7..A-10) */

/* spec h3/animation-gameplay.md A-3, animation.md AN-8: on a Halo 3 level
the grenade is in the hand in update 1 and leaves it on the third-person
throw's key frame (update 8, frame 8 of 38) - this engine made it in update
2 and let go on the update before the key frame was shown (7) */
boolean h3_anim_throw_rules(long unit_index)
{
	(void)unit_index;
	return an_on("throw");
}

boolean h3_anim_throw_release(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct animation const *animation;

	if (!unit || !an_on("throw") || unit->unit.animation.state != _unit_state_throw_grenade)
		return FALSE;
	animation = an_animation(unit->object.animation.animation_graph_index, unit->object.animation.state.index);
	if (!animation || animation->private_key_frame_index <= 0 ||
		unit->object.animation.state.frame_index < animation->private_key_frame_index)
	{
		return FALSE;
	}
	if (an_log())
		platform_log("h3 anim %ld: unit %lx lets go of the grenade at frame %d (key %d)", (long)game_time_get(),
			(unsigned long)unit_index, (int)unit->object.animation.state.frame_index, (int)animation->private_key_frame_index);
	return TRUE;
}

/* spec h3/animation.md AN-7, animation-gameplay.md A-9: the weapon is
ready again in update max(first-person strike frames, third-person strike
frames - 1) - AR 30, magnum 29 -; this engine's player melee ran 3/4 of the
first-person strike (AR 23). The strike's hit keeps its update (the ticks
before the attack tick stay as they were). The busy ticks end the update
before the weapon fires (ticks N: the first round in update N + 1). */
void h3_anim_player_melee(long biped_index, long weapon_index, char *ticks, char *attack_tick)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);
	short first_person, third_person = 0, ready, hit;

	if (!unit || !an_on("melee") || weapon_index == NONE)
		return;
	first_person = weapon_get_first_person_animation_time(weapon_index, _weapon_first_person_animation_time_frame_count,
		_first_person_weapon_animation_melee, NONE);
	if (unit->unit.animation.action == 7)
	{
		struct animation const *animation = an_animation(unit_definition_get(unit->definition_index)->object.animation_graph.index,
			unit->unit.animation.action_animation.index);

		if (animation)
			third_person = animation->frame_count;
	}
	ready = MAX(first_person, (short)(third_person - 1));
	if (ready <= 1 || ready > 127)
		return;
	hit = (short)(*ticks - *attack_tick);
	*ticks = (char)(ready - 1);
	*attack_tick = (char)MAX(0, *ticks - hit);
	if (an_log())
		platform_log("h3 anim %ld: unit %lx melee: first person %d, third person %d frames: ready in update %d (hit %d)",
			(long)game_time_get(), (unsigned long)biped_index, (int)first_person, (int)third_person, (int)ready, (int)hit);
}

/* spec h3/animation.md AN-6, animation-gameplay.md A-8: a reload lets the
weapon fire at the first-person allow-interrupt frame (FIRE) or at the end
of the holder's third-person reload, whichever comes first (AR/BR: frame 52
and a 51-frame reload: 51; the magnum 47 of 51, sniper 55 of 73 ...) */
short h3_anim_reload_ready_cap(long weapon_index, short fire)
{
	struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;
	struct unit_datum *unit = weapon && weapon->object.parent_object_index != NONE ?
		unit_try_and_get(weapon->object.parent_object_index) : NULL;
	short third_person;

	if (!unit || !an_on("reload"))
		return fire;
	third_person = an_type_frames(unit, 0);
	if (third_person > 0 && third_person < fire)
	{
		if (an_log())
			platform_log("h3 anim %ld: reload ready at %d (third person's end) not %d", (long)game_time_get(), (int)third_person, (int)fire);
		return third_person;
	}
	return fire;
}

/* spec h3/animation.md AN-9, animation-gameplay.md A-10: a switch puts the
old weapon away (the stance's put_away, rifle 6 / pistol 5 frames) and the
new one is in the hand when that ends; it fires once the new stance's ready
(19 frames) is over: 25 updates rifle -> pistol, 24 pistol -> rifle from the
update the switch began (player_control.c: Y's release). This engine
swapped at once and readied by the weapon's own first-person ready (the
magnum 22). Players only (the rules were measured on the player). */
#define AN_SWITCHERS 16

static struct
{
	long unit[AN_SWITCHERS];
	long until[AN_SWITCHERS];      /* the put-away's end (NONE: none playing) */
	short desired[AN_SWITCHERS];
	long next;
} an_switch;

static long an_switch_find(long unit_index, boolean create)
{
	long i;

	for (i = 0; i < AN_SWITCHERS; i++)
	{
		if (an_switch.unit[i] == unit_index && unit_index != 0)
			return i;
	}
	if (!create)
		return NONE;
	i = an_switch.next++ % AN_SWITCHERS;
	an_switch.unit[i] = unit_index;
	an_switch.until[i] = NONE;
	an_switch.desired[i] = NONE;
	return i;
}

/* spec h3/weapons.md W-13c, animation.md AN-9c: the put-away lasts 6
updates for an assault rifle, battle rifle, sniper rifle or shotgun being
put away, 5 for the magnum or the rocket launcher (other weapons: the
stance's own put_away, INFERRED); the new weapon's first round comes at the
19-update ready's end plus its own wait - AR/BR 0, sniper 1, magnum 2,
shotgun 3, rocket launcher 6 (others 0, INFERRED) */
static boolean an_weapon_is(long weapon_index, char const *name)
{
	struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;

	return weapon && strstr(an_short_name(weapon->definition_index), name) != NULL;
}

static short an_switch_put_away_updates(struct unit_datum *unit)
{
	short slot = unit->unit.current_weapon_index;
	long weapon_index = slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot] : NONE;

	if (an_weapon_is(weapon_index, "assault_rifle") || an_weapon_is(weapon_index, "battle_rifle") ||
		an_weapon_is(weapon_index, "sniper_rifle") || an_weapon_is(weapon_index, "shotgun"))
	{
		return 6;
	}
	if (an_weapon_is(weapon_index, "magnum") || an_weapon_is(weapon_index, "rocket_launcher"))
		return 5;
	return an_class_frames(unit, _unit_weapon_class_animation_put_away);
}

static short an_weapon_wait(long weapon_index)
{
	if (an_weapon_is(weapon_index, "sniper_rifle"))
		return 1;
	if (an_weapon_is(weapon_index, "magnum"))
		return 2;
	if (an_weapon_is(weapon_index, "shotgun"))
		return 3;
	if (an_weapon_is(weapon_index, "rocket_launcher"))
		return 6;
	return 0;
}

/* (h3_spec_player.c) the switch's timing is this file's when its rule is
on: h3_spec_player.c's W-13 gate (counted from the press) stands down, so
the two do not add up (the Fable anim1/camp5 audit's A-1) */
boolean h3_anim_switch_owns(void)
{
	return an_on("switch");
}

boolean h3_anim_switch_put_away(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	long now = (long)game_time_get(), i;

	if (!unit || !an_on("switch") || unit->unit.player_index == NONE || unit->unit.current_weapon_index == NONE)
		return FALSE;
	/* (combined build, the Fable anim1/camp5 audit's A-5: a new level or a revert - time going back - forgets every
	put-away, and one ending more than 60 ticks ahead is stale: it blocked switching until game time caught up) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long generation = ~0UL;
		static long last = -1;
		long k;

		if (generation != halo_map_generation || now < last)
		{
			for (k = 0; k < AN_SWITCHERS; k++)
			{
				an_switch.unit[k] = 0;
				an_switch.until[k] = NONE;
			}
		}
		generation = halo_map_generation;
		last = now;
	}
	i = an_switch_find(unit_index, TRUE);
	if (an_switch.until[i] != NONE && an_switch.until[i] > now + 60)
		an_switch.until[i] = NONE;
	if (an_switch.until[i] == NONE || an_switch.desired[i] != unit->unit.desired_weapon_index || now > an_switch.until[i] + 60)
	{
		short frames = an_switch_put_away_updates(unit);

		an_switch.until[i] = now + frames;
		an_switch.desired[i] = unit->unit.desired_weapon_index;
		if (frames > 0)
			an_start_class_action(unit_index, _unit_weapon_class_animation_put_away, 4);
		if (an_log())
			platform_log("h3 anim %ld: unit %lx switch: put-away %d frames", now, (unsigned long)unit_index, (int)frames);
	}
	return now < an_switch.until[i];
}

void h3_anim_switch_ready(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	long i = an_switch_find(unit_index, FALSE);
	short frames;
	struct weapon_datum *weapon;

	/* (only a switch whose put-away played: a spawn's or a pick-up's
	weapon keeps the engine's ready) */
	if (i == NONE || an_switch.until[i] == NONE)
		return;
	an_switch.until[i] = NONE;
	if (!unit || !an_on("switch") || unit->unit.player_index == NONE || unit->unit.current_weapon_index == NONE ||
		unit->unit.weapon_object_indices[unit->unit.current_weapon_index] == NONE)
	{
		return;
	}
	frames = an_class_frames(unit, _unit_weapon_class_animation_ready);
	weapon = weapon_try_and_get(unit->unit.weapon_object_indices[unit->unit.current_weapon_index]);
	if (frames <= 0 || !weapon)
		return;
	weapon->weapon.state_timer = (short)(frames + an_weapon_wait(unit->unit.weapon_object_indices[unit->unit.current_weapon_index]));
	an_start_class_action(unit_index, _unit_weapon_class_animation_ready, 3);
	if (an_log())
		platform_log("h3 anim %ld: unit %lx switch: in hand, ready %d frames + wait %d", (long)game_time_get(), (unsigned long)unit_index,
			(int)frames, (int)(weapon->weapon.state_timer - frames));
}

/* spec h3/weapons.md W-15: picking a weapon up while holding two, RB held
by it: the swap happens in the 12th update after RB is first seen (the
13th for the rocket launcher), the old weapon dropped with no put-away and
the new one in the hand with its ready under way; its first round with RT
held: battle rifle and SMG RB update + 31, shotgun + 35, rocket launcher +
39 - the swap's update + 19 + a wait of 0 / 4 / 7 (sniper 2, magnum 3:
INFERRED, W-13c's wait + 1 as the shotgun's and the rocket's). The
button's count is 1 in the update that first sees it (update 0): the swap
needs it at 13 (14). Players on a Halo 3 level, rule "pickup". */
#define AN_PICKUP_HELD 13

short h3_anim_swap_ticks_extra(long unit_index, short engine_ticks, short held)
{
	/* (the button's count here is the input layer's, from the wall clock:
	the rule counts game updates itself - the updates in a row it was down,
	1 in update 0) */
	static struct
	{
		long unit[4];
		long tick[4];
		short updates[4];
	} counts;
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	struct player_datum *player;
	short wanted = AN_PICKUP_HELD;
	long now = (long)game_time_get();
	int k;

	if (!unit || !an_on("pickup") || unit->unit.player_index == NONE)
		return 0;
	for (k = 0; k < 4 && counts.unit[k] != unit_index; k++)
		;
	if (k == 4)
	{
		for (k = 0; k < 4 && counts.unit[k] != 0; k++)
			;
		/* (all four in use: the one read longest ago - the Fable anim2
		audit's L-5: by tick & 3 a held count could be taken in split screen) */
		if (k == 4)
		{
			int j;

			for (k = 0, j = 1; j < 4; j++)
			{
				if (counts.tick[j] == NONE || (counts.tick[k] != NONE && counts.tick[j] < counts.tick[k]))
					k = j;
			}
		}
		counts.unit[k] = unit_index;
		counts.updates[k] = 0;
		counts.tick[k] = NONE;
	}
	if (counts.tick[k] != now)
	{
		/* (a gap - a revert, a tick missed - starts again) */
		/* (an update or two without a read - a busy frame - still counts as held) */
		counts.updates[k] = held > 0 ? (counts.updates[k] > 0 && counts.tick[k] != NONE && now - counts.tick[k] <= 3 && now > counts.tick[k] ?
			counts.updates[k] + (short)(now - counts.tick[k]) : 1) : 0;
		counts.tick[k] = now;
	}
	player = player_try_and_get(unit->unit.player_index);
	if (player && player->action_object_index != NONE && an_weapon_is(player->action_object_index, "rocket_launcher"))
		wanted++;
	if (an_log() > 2 && held > 0)
		platform_log("h3 anim %ld: action held %d updates (swap at %d)", now, (int)counts.updates[k], (int)wanted);
	/* (held >= engine + the value returned: true from the wanted update on) */
	return (short)((counts.updates[k] >= wanted ? held : 256) - engine_ticks);
}

void h3_anim_pickup_swapped(long unit_index, long weapon_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	short wait = 0;

	if (!unit || !weapon || !an_on("pickup") || unit->unit.player_index == NONE)
		return;
	if (an_weapon_is(weapon_index, "shotgun"))
		wait = 4;
	else if (an_weapon_is(weapon_index, "rocket_launcher"))
		wait = 7;
	else if (an_weapon_is(weapon_index, "sniper_rifle"))
		wait = 2;
	else if (an_weapon_is(weapon_index, "magnum"))
		wait = 3;
	weapon->weapon.state_timer = (short)(19 + wait);
	if (an_log())
		platform_log("h3 anim %ld: unit %lx picked up %s: first round in %d", (long)game_time_get(), (unsigned long)unit_index,
			an_short_name(weapon->definition_index), (int)weapon->weapon.state_timer);
}

/* (player_control.c, each read of a pad) spec h3/animation.md AN-9: the
switch begins in the first update that sees Y released, not on the press:
TRUE and *rotate (Y just let go) on a Halo 3 level, FALSE where this
engine's press rule stays */
boolean h3_anim_switch_on_release(short gamepad_index, byte held, boolean *rotate)
{
	static byte last[4];
	byte before;

	if (gamepad_index < 0 || gamepad_index >= 4)
		return FALSE;
	before = last[gamepad_index];
	last[gamepad_index] = held;
	if (!an_on("switch"))
		return FALSE;
	*rotate = before > 0 && held == 0;
	if (*rotate && an_log())
		platform_log("h3 anim %ld: pad %d: Y let go after %d", (long)game_time_get(), (int)gamepad_index, (int)before);
	return TRUE;
}

/* ---------- the trace */

static struct
{
	FILE *file;
	int asked;      /* -1 not yet */
	int all;        /* every biped, not only the players' */
	long last_tick;
} an_trace = { NULL, -1, 0, -1 };

static real an_yaw(real_vector3d const *v)
{
	return (real)atan2(v->j, v->i) * 57.29578f;
}

static real an_pitch(real_vector3d const *v)
{
	real h = sqrtf(v->i * v->i + v->j * v->j);

	return (real)atan2(v->k, h) * 57.29578f;
}

static real an_wrap(real degrees)
{
	while (degrees > 180.0f)
		degrees -= 360.0f;
	while (degrees < -180.0f)
		degrees += 360.0f;
	return degrees;
}

static void an_trace_animation(char *out, size_t size, long graph_index, struct animation_state const *state)
{
	struct animation const *animation = an_animation(graph_index, state->index);

	if (!animation)
		snprintf(out, size, "-,,");
	else
		snprintf(out, size, "%s,%d,%d", animation->name, (int)state->frame_index, (int)animation->frame_count);
}

static void an_trace_unit(long tick, long unit_index, struct unit_datum *unit)
{
	char base[96], action[96], overlay[96];
	long graph_index = unit_definition_get(unit->definition_index)->object.animation_graph.index;
	struct weapon_datum *weapon = NULL;
	short slot = unit->unit.current_weapon_index;
	real speed = sqrtf(unit->object.translational_velocity.i * unit->object.translational_velocity.i +
		unit->object.translational_velocity.j * unit->object.translational_velocity.j) * TICKS_PER_SECOND;
	real facing = an_yaw(&unit->object.forward);
	int melee_ticks = -1, airborne = -1;
	real crouch = 0.0f;

	if (slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT && unit->unit.weapon_object_indices[slot] != NONE)
		weapon = weapon_try_and_get(unit->unit.weapon_object_indices[slot]);
	if (unit->object.type == _object_type_biped)
	{
		struct biped_datum *biped = (struct biped_datum *)unit;

		melee_ticks = biped->biped.player_melee_ticks;
		airborne = biped->biped.airborne_ticks;
		crouch = biped->biped.crouch;
	}
	an_trace_animation(base, sizeof(base), unit->object.animation.animation_graph_index, &unit->object.animation.state);
	an_trace_animation(action, sizeof(action), graph_index, &unit->unit.animation.action_animation);
	an_trace_animation(overlay, sizeof(overlay), graph_index, &unit->unit.animation.overlay_action_animation);
	fprintf(an_trace.file,
		"%ld,%08lx,%s,%d,%d,%d,%d,%s,%s,%s,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%d,%d,%lx,%s\n",
		tick, (unsigned long)unit_index, an_short_name(unit->definition_index), unit->unit.player_index != NONE,
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? 1 : 0, (int)unit->unit.animation.state,
		(int)unit->unit.animation.action, base, action, overlay, speed, facing,
		an_wrap(an_yaw(&unit->unit.aiming_vector) - facing), an_pitch(&unit->unit.aiming_vector),
		an_wrap(an_yaw(&unit->unit.looking_vector) - facing), an_pitch(&unit->unit.looking_vector),
		an_wrap(an_yaw(&unit->unit.desired_aiming_vector) - facing),
		weapon ? an_short_name(weapon->definition_index) : "-", weapon ? (int)weapon->weapon.state : -1,
		weapon ? (int)weapon->weapon.state_timer : -1, weapon ? (int)weapon->weapon.magazines[0].state : -1,
		weapon ? (int)weapon->weapon.magazines[0].state_timer : -1, weapon ? (int)weapon->weapon.magazines[0].rounds_loaded : -1,
		(int)unit->unit.grenade_throw_state, melee_ticks, (int)unit->unit.parent_seat_index, airborne, crouch,
		(int)unit->unit.current_weapon_index, (int)unit->unit.desired_weapon_index, (unsigned long)unit->unit.control_flags,
		an_animation(graph_index, unit->unit.animation.soft_ping_animation.index) ?
			an_animation(graph_index, unit->unit.animation.soft_ping_animation.index)->name : "-");
}

static void an_trace_update(void)
{
	long tick = (long)game_time_get();
	struct object_iterator iterator;
	struct unit_datum *unit;

	if (an_trace.asked < 0)
	{
		char const *path = getenv("HALO_H3_ANIM_TRACE");

		an_trace.asked = 1;
		an_trace.all = getenv("HALO_H3_ANIM_TRACE_AI") && atoi(getenv("HALO_H3_ANIM_TRACE_AI"));
		if (path && path[0])
		{
#undef fopen
			an_trace.file = fopen(path, "w");
			if (an_trace.file)
				fprintf(an_trace.file, "#chupa-h3-anim-trace 1\ntick,unit,def,player,dead,ustate,action,base,bframe,bcount,act,aframe,"
					"acount,ovl,oframe,ocount,speed,facing,aim_yaw,aim_pitch,look_yaw,look_pitch,daim_yaw,weapon,wstate,wtimer,"
					"mstate,mtimer,rounds,throw,melee,seat,air,crouch,slot,dslot,cflags,sping\n");
			platform_log("h3 anim: trace %s %s", path, an_trace.file ? "open" : "NOT open");
		}
	}
	if (!an_trace.file || tick == an_trace.last_tick)
		return;
	an_trace.last_tick = tick;
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((unit = (struct unit_datum *)object_iterator_next(&iterator)) != NULL)
	{
		if (!an_trace.all && unit->unit.player_index == NONE)
			continue;
		an_trace_unit(tick, iterator.index, unit);
	}
	if ((tick & 31) == 0)
		fflush(an_trace.file);
}

/* ---------- the probe's presses (tests only): "@equip an press B N [LX LY
RX RY]" holds the pad's buttons B ("@aim pad"'s: 1 RT, 2 LT, 8 A, 16 B, 64 Y,
128 X, 256 LB, 512 RB) and sticks N game ticks from the next; up to four at
once, their buttons together */

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);

#define AN_PRESSES 4

static struct
{
	long buttons[AN_PRESSES];
	long ticks[AN_PRESSES];
	float sticks[AN_PRESSES][4];
	boolean held;
} an_press;

static void an_press_update(void)
{
	long buttons = 0;
	float sticks[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	boolean any = FALSE;
	int i, k;

	for (i = 0; i < AN_PRESSES; i++)
	{
		if (an_press.ticks[i] <= 0)
			continue;
		an_press.ticks[i]--;
		any = TRUE;
		buttons |= an_press.buttons[i];
		for (k = 0; k < 4; k++)
		{
			if (an_press.sticks[i][k] != 0.0f)
				sticks[k] = an_press.sticks[i][k];
		}
	}
	if (any || an_press.held)
		test_input_hold_pad(sticks[0], sticks[1], sticks[2], sticks[3], (int)buttons, any ? 1000 : 0);
	an_press.held = any;
}

/* ---------- the probe's script (tests only): "@equip an script FILE" runs
FILE's "TICKS COMMAND" lines (test commands: "@equip ...") that many game
ticks after the player first holds a weapon (and the level is 30 ticks
old), on the tick */

#define AN_SCRIPT_LINES 512

static struct
{
	char path[256];
	boolean started;
	long count, next;
	long tick[AN_SCRIPT_LINES];
	char line[AN_SCRIPT_LINES][120];
} an_script;

boolean h3_equipment_test_command(char const *command);

static void an_script_update(void)
{
	long tick = (long)game_time_get();

	if (an_script.path[0] && !an_script.started)
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
#undef fopen
		FILE *file;
		char text[160];
		long delay;
		int used;

		if (!unit || unit->unit.current_weapon_index < 0 || tick <= 30)
			return;
		an_script.started = TRUE;
		an_script.count = an_script.next = 0;
		file = fopen(an_script.path, "r");
		while (file && fgets(text, sizeof(text), file) && an_script.count < AN_SCRIPT_LINES)
		{
			text[strcspn(text, "\r\n")] = 0;
			if (text[0] == '#' || sscanf(text, "%ld %n", &delay, &used) < 1 || !text[used])
				continue;
			an_script.tick[an_script.count] = tick + delay;
			snprintf(an_script.line[an_script.count], sizeof(an_script.line[0]), "%s", text + used);
			an_script.count++;
		}
		if (file)
			fclose(file);
		platform_log("h3 anim %ld: script %s: %ld commands from now", tick, an_script.path, an_script.count);
	}
	while (an_script.next < an_script.count && an_script.tick[an_script.next] <= tick)
	{
		platform_log("h3 anim %ld: script: %s", tick, an_script.line[an_script.next]);
		h3_equipment_test_command(an_script.line[an_script.next]);
		an_script.next++;
	}
}

/* ---------- turning in place (spec h3/animation.md AN-3) */

/* (bipeds.c, a standing biped's turn) the legs stay put while the aim
swings until aim - facing exceeds 80 degrees (the disc's Spartan
"stationary turning threshold"; this engine's made biped turned past 60),
then the 8-frame turn (90 degrees, 11.25 an update) plays. Players only
(measured on the Spartan); exact-facing turns keep the engine's. */
boolean h3_anim_turn_threshold(long biped_index, real *cosine_threshold)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);

	if (!unit || !an_on("turn") || unit->unit.player_index == NONE || *cosine_threshold > 0.98f)
		return FALSE;
	*cosine_threshold = 0.17364818f; /* cos 80 */
	return TRUE;
}

/* ---------- AI movement (spec h3/animation.md AN-16) */

/* an animation's own speed, wu/s at a frame an update: the root motion its
frame info carries (dx, dy a frame), over its frames; 0 none */
static real an_root_speed(long graph_index, short animation_index)
{
	static struct
	{
		long graph;
		short animation;
		real speed;
	} cache[256];
	struct animation const *animation = an_animation(graph_index, animation_index);
	unsigned slot;
	real dx = 0.0f, dy = 0.0f;
	short f, size;

	if (!animation || animation->frame_count <= 0)
		return 0.0f;
	/* (combined build, the Fable anim1/camp5 audit's A-6: forgotten on a new level, whose made graphs may reuse the
	tag indices) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long generation = ~0UL;

		if (generation != halo_map_generation)
		{
			memset(cache, 0, sizeof(cache));
			generation = halo_map_generation;
		}
	}
	slot = ((unsigned)graph_index * 31u + (unsigned)animation_index) & 255u;
	if (cache[slot].graph == graph_index && cache[slot].animation == animation_index && graph_index != 0)
		return cache[slot].speed;
	size = animation->frame_info_type == 1 ? 8 : animation->frame_info_type == 2 ? 12 : animation->frame_info_type == 3 ? 16 : 0;
	for (f = 0; size && f < animation->frame_count; f++)
	{
		real const *info = (real const *)animation_get_frame_info(animation, f, size);

		dx += info[0];
		dy += info[1];
	}
	cache[slot].graph = graph_index;
	cache[slot].animation = animation_index;
	cache[slot].speed = sqrtf(dx * dx + dy * dy) / animation->frame_count * TICKS_PER_SECOND;
	return cache[slot].speed;
}

/* (bipeds.c, an AI biped on this engine's player physics - Halo 3's made
characters) the AI's speed is its move animation's own, at playback rate 1
(AN-16: ODST run 1.59, Brute 1.64, Grunt var1 0.90 / var0 0.63, Grunt flee
run 1.74, Arbiter 2.08 ...): the playing move cycle's root motion (its
variation's), else the stance's move animation for the way the throttle
points. This engine moved them at the player's 2.25 / 2.0. Players keep
theirs (AN-1). */
/* (the move length at which an AI takes its situation's median speed:
INFERRED, tuned so the moving medians match AN-16c's) */
#ifndef AN_MOVE_TYPICAL
#define AN_MOVE_TYPICAL 3.0f
#endif

void h3_anim_ai_move_speeds(long biped_index, real *forward_speed, real *sideways_speed)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);
	long graph_index;
	short index = NONE;
	real speed;
	static long logged_tick = -1000;

	static int walk_old = -1, situation = -1, cap = -1;

	if (!unit || unit->unit.player_index != NONE)
		return;
	/* (animation round 3: a Grunt backing off (G-13) or running kamikaze
	(G-14) moves at the speed h3_spec_ai3.c set for it this update) */
	{
		boolean h3_ai3_move_speed(long unit_index, real *speed);
		real own;

		if (h3_ai3_move_speed(biped_index, &own))
		{
			*forward_speed = own;
			*sideways_speed = own;
			return;
		}
	}
	if (!an_on("ai"))
		return;
	/* (the environment read once: the Fable anim2 audit's L-4) */
	if (walk_old < 0)
	{
		walk_old = getenv("HALO_H3_ANIM_AI_WALK_OLD") && atoi(getenv("HALO_H3_ANIM_AI_WALK_OLD"));
		situation = !(getenv("HALO_H3_ANIM_AI_SITUATION") && !atoi(getenv("HALO_H3_ANIM_AI_SITUATION")));
		cap = !(getenv("HALO_H3_ANIM_AI_CAP") && !atoi(getenv("HALO_H3_ANIM_AI_CAP")));
	}
	/* (combined build, the Fable anim1/camp5 audit's A-3: the engine's calm walk - the alert-seat 0.512 - and any
	speed during a cinematic or a scripted move stay the engine's; the rule sets the run's speed only.
	HALO_H3_ANIM_AI_WALK_OLD=1: as round 1, every move at its cycle's speed) */
	if (!walk_old)
	{
		extern boolean cinematic_in_progress(void);

		if (unit->unit.animation.base_seat_index == _unit_base_seat_alert || cinematic_in_progress())
			return;
	}
	graph_index = unit_definition_get(unit->definition_index)->object.animation_graph.index;
	if (unit->unit.animation.state >= _unit_state_move_front && unit->unit.animation.state <= _unit_state_move_right)
		index = unit->object.animation.state.index;
	else
	{
		struct animation_graph *graph = NULL;
		struct animation_graph_weapon_class *weapon_class = an_weapon_class(unit, &graph);
		short which = fabsf(unit->unit.throttle.i) >= fabsf(unit->unit.throttle.j) ?
			(unit->unit.throttle.i >= 0.0f ? _unit_weapon_class_animation_moving_front : _unit_weapon_class_animation_moving_back) :
			(unit->unit.throttle.j >= 0.0f ? _unit_weapon_class_animation_moving_left : _unit_weapon_class_animation_moving_right);

		if (weapon_class && which < weapon_class->animations.count)
			index = animation_graph_animation_index_get(&weapon_class->animations)[which].animation_index;
	}
	speed = index != NONE ? an_root_speed(graph_index, index) : 0.0f;
	if (speed < 0.05f)
		return;
	*forward_speed = speed;
	*sideways_speed = speed;
	/* (round 2) spec h3/animation.md AN-16c: the speed is the AI's own choice
	by what it is doing, the animation follows (an_cycle_rate). This engine's
	actors move at a fixed top speed; round 2 set it to the situation's
	median - a hard cap (the Fable anim2 audit's L-2: a fighting Grunt never
	past 0.52, spec p90 1.13). Round 3: the speed is chosen per move from the
	situation's measured spread (median, p10-p90): AN-16c's one stated rule is
	that a short move is slower ("walks ~0.9 wu/s when the move is short") -
	so the median at a move of AN_MOVE_TYPICAL wu, scaled by the square root
	of the move's length (the path's original distance), held within the
	situation's p10-p90 (INFERRED: the spread is the spec's, the length rule
	a reading of it). Situations: Grunt fighting 0.52 (0.23-1.13),
	repositioning 0.81 (0.32-1.02), fleeing 1.75 (1.05-2.18); Jackal fighting
	0.40 (0.03-0.71), patrol 0.53 (0.27-0.61); Brute fighting or not
	berserk 1.15 (0.15-1.94, armoured; the spec gives no other Brute speed
	but the shield-less cycle "seen at 0.2-1.5": the same spread, INFERRED);
	ODST/Marine running to a position 1.61 (1.48-1.79), regrouping 1.59
	(0.90-1.76); others their cycle's own (round 1). Replaces the combined
	build's STAND-IN Grunt/Jackal caps. HALO_H3_ANIM_AI_SITUATION=0: round 1's
	cycle speeds with those caps; HALO_H3_ANIM_AI_MEDIAN=1: round 2's medians */
	if (situation)
	{
		struct actor_datum *actor = unit->unit.actor_index != NONE ? actor_try_and_get(unit->unit.actor_index) : NULL;
		int kind = an_kind(unit);
		short action = actor ? actor->state.action : NONE;
		boolean fighting = action == _actor_action_fight || action == _actor_action_charge;
		real median = 0.0f, low = 0.0f, high = 0.0f, wanted;
		static int medians = -1;

		if (medians < 0)
			medians = getenv("HALO_H3_ANIM_AI_MEDIAN") && atoi(getenv("HALO_H3_ANIM_AI_MEDIAN"));
		if (kind == AN_KIND_GRUNT)
		{
			if (action == _actor_action_flee)
				median = 1.75f, low = 1.05f, high = 2.18f;
			else if (fighting)
				median = 0.52f, low = 0.23f, high = 1.13f;
			else
				median = 0.81f, low = 0.32f, high = 1.02f;
		}
		else if (kind == AN_KIND_JACKAL)
		{
			if (fighting)
				median = 0.40f, low = 0.03f, high = 0.71f;
			else
				median = 0.53f, low = 0.27f, high = 0.61f;
		}
		else if (kind == AN_KIND_BRUTE && !(actor && actor->emotions.berserk))
		{
			/* (spec round 4, AN-16d: armoured fighting 1.0-1.4, p90 1.9; not fighting -
			searching - median 1.1-1.35, p90 1.6-1.9; p10 not given: round 3's 0.15) */
			if (fighting)
				median = 1.2f, low = 0.15f, high = 1.9f;
			else
				median = 1.22f, low = 0.15f, high = 1.75f;
		}
		else if (kind == AN_KIND_HUMAN)
		{
			if (fighting)
				median = 1.61f, low = 1.48f, high = 1.79f;
			else
				median = 1.59f, low = 0.90f, high = 1.76f;
		}
		if (median > 0.0f)
		{
			real length = actor ? actor->control.path.destination_original_distance : 0.0f;

			wanted = median;
			if (!medians && length > 0.01f)
				wanted = PIN(median * sqrtf(length / AN_MOVE_TYPICAL), low, high);
			*forward_speed = wanted;
			*sideways_speed = wanted;
			speed = wanted;
		}
	}
	else if (cap)
	{
		/* (combined build, the Fable anim1/camp5 audit's A-4, STAND-IN: Grunt 0.90 / 0.65, Jackal 0.78) */
		char const *name = an_short_name(unit->definition_index);

		if (strstr(name, "grunt"))
		{
			*forward_speed = MIN(*forward_speed, 0.90f);
			*sideways_speed = MIN(*sideways_speed, 0.65f);
		}
		else if (strstr(name, "jackal"))
		{
			*forward_speed = MIN(*forward_speed, 0.78f);
			*sideways_speed = MIN(*sideways_speed, 0.78f);
		}
	}
	if (an_log() > 1 && (long)game_time_get() - logged_tick >= 30)
	{
		logged_tick = (long)game_time_get();
		platform_log("h3 anim %ld: AI %lx (%s) moves at %.2f wu/s (its %s)", logged_tick, (unsigned long)biped_index,
			an_short_name(unit->definition_index), speed, an_animation(graph_index, index) ? an_animation(graph_index, index)->name : "-");
	}
}

/* ---------- a round's push on a living biped (animation round 3, the
Fable anim2 audit's H-1)

(damage.c object_damage_aftermath, before biped_accelerate) Halo CE's
bullets carry no instantaneous acceleration, so only blasts ever reached
bipeds.c's biped_accelerate, which turns a living biped to face along the
push and marks it airborne and slipping (a thrown body). Halo 3's damage
effects made from the disc carry their own acceleration on rounds and
melee too: every AR round turned its living target to face along the
round's travel ("from behind"), lifted it off the ground (its next death
an airborne one), and a Brute shot in the chest turned its back and walked
away; the Chief's body snapped round on every AI hit. Halo 3's living units
are not turned or lifted by a round (spec h3/animation.md AN-29: a soft
overlay or a hard ping in place, the direction word the side the round came
from; J-8: a stopped round no stagger). So on a Halo 3 level a living
biped hit by anything but a blast keeps its facing and its footing: it gets
only the push's velocity (the engine's living halving kept; the ground
physics then brakes it at its own acceleration). The round that kills it
too: its death is AN-30's s_kill where it stands, not thrown airborne
(the dead bit is already set when the push comes; the body gets the
engine's full dead push, no spin). Blasts, bodies already dying and other
levels keep biped_accelerate. Rule group "push" (HALO_H3_ANIM_SKIP=push:
the old turn and lift). Halo 2 mode's made damage effects carry the disc's
acceleration as well (h2_weapons.c); it is not touched here. */
/* (build round 5, the Fable Milestone B audit: "the push rule covers every direct hit, not only bullets" - a rocket's or
a brute shot grenade's direct impact, a player's melee. AN-31 measured rounds only (AR, BR, magnum, SMG, spike rifle,
plasma pistol, shotgun, sniper, beam rifle): the rule now takes the round categories alone - bullet, sniper, mounted
weapon, plasma, needle, shotgun (the damage effect's own category); every other direct hit keeps the engine's push.
HALO_H3_ANIM_PUSH_ALL=1: round 3's every direct hit) */
static boolean an_push_is_round(long definition_index)
{
	static int all = -1;
	struct damage_effect_definition const *definition;
	short category;

	if (all < 0)
		all = getenv("HALO_H3_ANIM_PUSH_ALL") && atoi(getenv("HALO_H3_ANIM_PUSH_ALL"));
	if (all)
		return TRUE;
	definition = definition_index != NONE ? (struct damage_effect_definition const *)tag_get('jpt!', definition_index) : NULL;
	category = definition ? definition->damage.category : -1;
	return category == 2 || category == 5 || category == 8 || category == 10 || category == 11 || category == 12;
}

boolean h3_anim_bullet_push(long object_index, unsigned long damage_flags, long definition_index, real_vector3d const *acceleration)
{
	struct biped_datum *biped;
	static long logged;
	boolean dead, killed_now;
	real scale;

	if (!h3_level_direct_loaded() || TEST_FLAG(damage_flags, 0) /* (damage.h _damage_area_of_effect_bit) */ || !an_on("push") ||
		!an_push_is_round(definition_index))
		return FALSE;
	biped = (struct biped_datum *)object_try_and_get(object_index);
	if (!biped || biped->object.type != _object_type_biped)
		return FALSE;
	/* (a body already dying - a corpse shot - keeps the engine's push; the
	round that kills it is still a round: AN-30's bullet deaths play
	s_kill:<side> where the unit stands - not thrown airborne, not turned -
	with the round's full push on the body, as the engine's dead push) */
	dead = TEST_FLAG(biped->object.damage_flags, _object_dead_bit) != 0;
	killed_now = dead && biped->unit.animation.state != _unit_state_dying;
	if (dead && !killed_now)
		return FALSE;
	if (TEST_FLAG(unit_definition_get(biped->definition_index)->unit.flags, _unit_is_special_bit))
		return TRUE;
	/* (spec round 4, AN-31: bullets do not push, turn or lift a living biped
	at all - 0.00 wu/s along the round on 167 hits, 11 weapons; round 3 kept
	the push's velocity: no more. The round that kills it keeps the engine's
	dead push on the body) */
	scale = dead ? 1.0f : 0.0f;
	biped->object.translational_velocity.i += acceleration->i * scale;
	biped->object.translational_velocity.j += acceleration->j * scale;
	biped->object.translational_velocity.k += acceleration->k * scale;
	SET_FLAG(biped->object.flags, _object_at_rest_bit, FALSE);
	if (an_log() > 1 && logged < 400)
	{
		logged++;
		platform_log("h3 anim %ld: %s %lx pushed by a round%s: %.3f wu/s, facing kept %.1f, on the ground %d", (long)game_time_get(),
			an_short_name(biped->definition_index), (unsigned long)object_index, killed_now ? " that killed it" : "",
			magnitude3d(acceleration) * scale * TICKS_PER_SECOND,
			atan2f(biped->object.forward.j, biped->object.forward.i) * 57.29578f, !TEST_FLAG(biped->biped.flags, _biped_airborne_bit));
	}
	return TRUE;
}

/* ---------- hit reactions and deaths per character (spec h3/animation.md
AN-11c, AN-29, AN-30; ai-jackal.md J-9, ai-hunter.md H-7, ai-elite.md EL-5) */

/* the last hit of each unit (units.c unit_damage_aftermath, before its ping):
blast or not, its owner, when */
static struct
{
	long unit[AN_UNITS];
	long tick[AN_UNITS];
	boolean area[AN_UNITS];
	long owner[AN_UNITS];
	real shield[AN_UNITS], body[AN_UNITS];
	real_vector2d travel[AN_UNITS];
} an_hits;

/* each biped's facing as the tick began (h3_anim_update, before the objects'
update): the hit's side is read against it. (Round 2 found nearly every hit
read "from behind" and blamed a hard ping's or a death's alignment earlier
in the tick; the Fable anim2 audit's H-1 found the cause: every Halo 3 round
turned its target to face along it in bipeds.c's biped_accelerate - fixed at
the source in round 3, h3_anim_bullet_push. What is left for this rule: a
second hit in one tick after a hard ping's or a death's alignment.) */
static struct
{
	long unit[AN_UNITS];
	long tick[AN_UNITS];
	real_vector2d forward[AN_UNITS];
	/* (build round 5) the snapshot of the tick before (the facing one update earlier) and its tick */
	long earlier_tick[AN_UNITS];
	real_vector2d earlier[AN_UNITS];
} an_facings;

static void an_facings_update(void)
{
	struct object_iterator iterator;
	struct unit_datum *unit;
	long tick = (long)game_time_get();

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((unit = (struct unit_datum *)object_iterator_next(&iterator)) != NULL)
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index) & (AN_UNITS - 1);

		if (an_facings.unit[slot] == iterator.index && an_facings.tick[slot] == tick - 1)
		{
			an_facings.earlier_tick[slot] = an_facings.tick[slot];
			an_facings.earlier[slot] = an_facings.forward[slot];
		}
		else if (an_facings.unit[slot] != iterator.index || an_facings.tick[slot] != tick)
			an_facings.earlier_tick[slot] = NONE;
		an_facings.unit[slot] = iterator.index;
		an_facings.tick[slot] = tick;
		an_facings.forward[slot].i = unit->object.forward.i;
		an_facings.forward[slot].j = unit->object.forward.j;
	}
}

/* (h3_spec_ai3.c, spec round 4 J-8d) the unit's facing in the update before
this one's objects moved: FALSE when not known */
boolean h3_anim_facing_before(long unit_index, real *i, real *j)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);

	if (an_facings.unit[slot] != unit_index || (long)game_time_get() - an_facings.tick[slot] > 1)
		return FALSE;
	*i = an_facings.forward[slot].i;
	*j = an_facings.forward[slot].j;
	return TRUE;
}

/* (h3_spec_ai3.c, build round 5) the unit's facing one update earlier than h3_anim_facing_before's: as the tick before
this one began; FALSE when not known */
boolean h3_anim_facing_earlier(long unit_index, real *i, real *j)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);
	long tick = (long)game_time_get();

	if (an_facings.unit[slot] != unit_index || an_facings.earlier_tick[slot] == NONE || an_facings.tick[slot] != tick ||
		an_facings.earlier_tick[slot] != tick - 1)
		return FALSE;
	*i = an_facings.earlier[slot].i;
	*j = an_facings.earlier[slot].j;
	return TRUE;
}

void h3_ai3_unit_damaged(long unit_index, long owner_index, unsigned long being_damaged_flags, boolean area);

void h3_anim_hit_note(long unit_index, unsigned long damage_flags, long owner_index, unsigned long being_damaged_flags, real shield_damage,
	real body_damage, real_vector3d const *direction)
{
	long slot;
	struct object_datum *object = object_try_and_get(unit_index);

	if (an_log() > 2 && object)
		platform_log("h3 anim %ld (facing tick %ld): hit %lx: travel %.2f %.2f, forward %.2f %.2f (aim %.2f %.2f), from %.0f deg of the facing", (long)game_time_get(),
			an_facings.tick[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1)],
			(unsigned long)unit_index, direction->i, direction->j, object->object.forward.i, object->object.forward.j,
			((struct unit_datum *)object)->unit.aiming_vector.i, ((struct unit_datum *)object)->unit.aiming_vector.j,
			acosf(PIN(-(direction->i * object->object.forward.i + direction->j * object->object.forward.j) /
				MAX(1e-4f, sqrtf(direction->i * direction->i + direction->j * direction->j)), -1.0f, 1.0f)) * 57.29578f);

	if (!h3_level_direct_loaded())
		return;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);
	an_hits.unit[slot] = unit_index;
	an_hits.tick[slot] = (long)game_time_get();
	an_hits.area[slot] = TEST_FLAG(damage_flags, 0) != 0 /* (damage.h _damage_area_of_effect_bit) */ &&
		!__extension__ ({ boolean h3_phys_in_not_blast(void); h3_phys_in_not_blast(); }); /* (physics round 10, audit L-e: a melee blow or a ram is no blast death) */
	an_hits.owner[slot] = owner_index;
	an_hits.shield[slot] = shield_damage;
	an_hits.body[slot] = body_damage;
	an_hits.travel[slot].i = direction->i;
	an_hits.travel[slot].j = direction->j;
	h3_ai3_unit_damaged(unit_index, owner_index, being_damaged_flags, an_hits.area[slot]);
}

static boolean an_hit_has_direction(long unit_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);

	return an_hits.unit[slot] == unit_index && an_hits.tick[slot] == (long)game_time_get() && !an_hits.area[slot] &&
		an_hits.travel[slot].i * an_hits.travel[slot].i + an_hits.travel[slot].j * an_hits.travel[slot].j > 0.01f;
}

static boolean an_hit_is_blast(long unit_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);

	return an_hits.unit[slot] == unit_index && an_hits.tick[slot] == (long)game_time_get() && an_hits.area[slot];
}

/* (builder round 7, h3_spec_physics.c's deaths by side) this update's hit on the unit was a blast */
boolean h3_anim_hit_was_blast(long unit_index)
{
	return an_hit_is_blast(unit_index);
}

/* (the unit's kind by its biped's tag name: h3_characters.c's "grunt
minor", "jackal minor", "brute ...", "hunter", "marine ...", "odst",
"elite"/"dervish" (the Arbiter); the player's "cyborg" / masterchief /
spartan, an Elite player's "elite") */


static int an_kind(struct unit_datum *unit)
{
	char const *name = an_short_name(unit->definition_index);

	if (strstr(name, "grunt"))
		return AN_KIND_GRUNT;
	if (strstr(name, "jackal"))
		return AN_KIND_JACKAL;
	if (strstr(name, "brute"))
		return AN_KIND_BRUTE;
	if (strstr(name, "hunter"))
		return AN_KIND_HUNTER;
	if (strstr(name, "marine") || strstr(name, "odst"))
		return AN_KIND_HUMAN;
	if (strstr(name, "elite") || strstr(name, "dervish") || strstr(name, "arbiter"))
		return AN_KIND_ELITE;
	if (unit->unit.player_index != NONE || strstr(name, "spartan") || strstr(name, "masterchief") || strstr(name, "cyborg"))
		return AN_KIND_SPARTAN;
	return AN_KIND_OTHER;
}

/* (units.c unit_ping_animation, after the engine chose: ping, hard_ping,
direction 0 front 1 left 2 right 3 back)
- AN-29 (aimed AR rounds): the Grunt plays a soft overlay on every hit and a
  hard one on a heavier round (carbine 0.40 of its body; AR 0.30 soft): hard
  past 0.35 of its body in one hit (INFERRED, the measured edge lies between);
  the Jackal a hard base reaction on every hit that reaches its body (J-9);
  (round 4, AN-29d: the Grunt's edge is 1/3 of its maximum body);
  the Brute, the ODST/Marine, the Elite and the Arbiter (EL-5), the Hunter on
  its open sides (H-7) a soft overlay on every hit; the campaign Master Chief
  soft on hits (AN-11c); the multiplayer Spartan none (AN-11), an Elite player
  soft. A blast that does not kill keeps the engine's choice (AN-17: airborne
  or a hard ping);
- AN-30: a Grunt killed from behind plays the right-side death (it has no
  back death).
Rule groups "reactions" and "deaths". */
void h3_anim_ping_rules(long unit_index, boolean killed, boolean *ping, boolean *hard_ping, short *damage_direction)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	int kind;
	real body, shield;

	if (!unit)
		return;
	kind = an_kind(unit);
	/* (the side the round came from, against the facing the tick began
	with: spec h3/animation.md AN-29 "direction word = side the round came
	from") */
	/* (not in multiplayer: the engine's own read - its head-shot kill
	falling left, units.c - stands there; the Fable anim2 audit's L-3) */
	if (an_on("sides") && !game_engine_running())
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);

		if (an_hits.unit[slot] == unit_index && an_hits.tick[slot] == (long)game_time_get() && an_facings.unit[slot] == unit_index &&
			(long)game_time_get() - an_facings.tick[slot] <= 1)
		{
			real_vector2d travel = an_hits.travel[slot], forward = an_facings.forward[slot];

			if (normalize2d(&travel) > 0.0f && normalize2d(&forward) > 0.0f)
			{
				real angle = signed_angle_between_vectors2d(&travel, &forward);
				short was = *damage_direction;

				/* (units.c's cones: within 45 deg of the facing's back, behind; past 123.75, in front) */
				*damage_direction = fabsf(angle) < 0.7853982f ? 3 : fabsf(angle) > 2.159845f ? 0 : angle > 0.0f ? 1 : 2;
				if (an_log() > 1 && was != *damage_direction)
					platform_log("h3 anim %ld: unit %lx hit from side %d (the engine read %d)", (long)game_time_get(), (unsigned long)unit_index,
						(int)*damage_direction, (int)was);
			}
		}
	}
	if (killed)
	{
		/* (AN-30, AN-17: a blast death is a hard kill - h_kill, then airborne_dead / landing_dead where the seat has them) */
		if (an_on("deaths") && an_hit_is_blast(unit_index) && unit->unit.player_index == NONE)
			*hard_ping = TRUE;
		/* (only a kill with a real direction across the ground: a script's
		kill, a fall or a kill volume reads "behind" with none - the Fable
		anim2 audit's M-5 - and keeps the engine's choice) */
		if (an_on("deaths") && kind == AN_KIND_GRUNT && *damage_direction == 3 && an_hit_has_direction(unit_index))
		{
			*damage_direction = 2;
			if (an_log())
				platform_log("h3 anim %ld: grunt %lx killed from behind: the right-side death", (long)game_time_get(), (unsigned long)unit_index);
		}
		/* (AN-46: the multiplayer Elite's graph has two falls for a round, to the left when hit from the front or the
		left, to the right from behind or the right) */
		if (an_on("deaths") && kind == AN_KIND_ELITE && !an_hit_is_blast(unit_index) &&
			strstr(tag_get_name(unit->definition_index), "mp_elite"))
		{
			*damage_direction = *damage_direction == 0 || *damage_direction == 1 ? 1 : 2;
		}
		return;
	}
	if (!an_on("reactions") || an_hit_is_blast(unit_index))
		return;
	/* (this hit's own share: units.c's current damage adds up the recent hits) */
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);
		boolean this_hit = an_hits.unit[slot] == unit_index && an_hits.tick[slot] == (long)game_time_get();

		body = this_hit ? an_hits.body[slot] / MAX(1.0f, unit->object.maximum_body_vitality) : unit->object.current_body_damage;
		shield = this_hit ? an_hits.shield[slot] / MAX(1.0f, unit->object.maximum_shield_vitality) : unit->object.current_shield_damage;
	}
	switch (kind)
	{
	case AN_KIND_GRUNT:
		*ping = body > 0.0f || shield > 0.0f;
		/* (spec round 4, AN-29d: from one third of its maximum body; round 2 used 0.35, INFERRED) */
		*hard_ping = body >= 0.333f;
		break;
	case AN_KIND_JACKAL:
		*ping = *hard_ping = body > 0.0f;
		break;
	case AN_KIND_BRUTE:
	case AN_KIND_HUMAN:
	case AN_KIND_ELITE:
	case AN_KIND_HUNTER:
		*ping = body > 0.0f || shield > 0.0f;
		*hard_ping = FALSE;
		break;
	case AN_KIND_SPARTAN:
		/* (the multiplayer Spartan: h3_anim_no_flinch; here the campaign's) */
		*ping = (body > 0.0f || shield > 0.0f) && !game_engine_running();
		*hard_ping = FALSE;
		break;
	default:
		return;
	}
	if (an_log() > 1)
		platform_log("h3 anim %ld: unit %lx (%s) hit: body %.3f shield %.3f dir %d -> %s", (long)game_time_get(), (unsigned long)unit_index,
			an_short_name(unit->definition_index), body, shield, (int)*damage_direction, *hard_ping ? "hard" : *ping ? "soft" : "none");
}

/* ---------- hits (spec h3/animation.md AN-11) */

/* a Spartan (a player's unit, a multiplayer bot's, the masterchief/
Spartan bipeds) plays no soft or hard ping when hit and not killed - 24
assault-rifle hits and blasts on a Spartan, none; the disc's Spartan ping
thresholds are 0 (none). This engine pinged it on any damage (a hard ping
replaces the base: it cut a throw or a melee). Deaths keep theirs. */
boolean h3_anim_no_flinch(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	char const *name;

	if (!unit || !an_on("flinch"))
		return FALSE;
	/* (round 2, spec h3/animation.md AN-11c: only the multiplayer Spartan;
	the campaign Master Chief and an Elite player flinch - h3_anim_ping_rules) */
	if (an_on("reactions"))
		return game_engine_running() && an_kind(unit) == AN_KIND_SPARTAN;
	if (unit->unit.player_index != NONE)
		return TRUE;
	name = tag_get_name(unit->definition_index);
	return name && (strstr(name, "spartan") || strstr(name, "masterchief") || strstr(name, "cyborg"));
}

/* ---------- aim and look poses (spec h3/animation.md AN-4) */

/* (units.c, as the pose is made: angles in radians, relative to the body -
the head's relative to the upper body's aim) the Spartan's upper body aims
at most 60 degrees off the body while running forward (the disc's
base60movefrontrifle screen; 90 standing, the graph's own), the head looks
at most 45 degrees (yaw and pitch, measured clamp 0.785 rad; this engine's
graph screen gave 90). The pose only: the unit's aim, the view and the
shots are not clamped here. Players only (measured on the Spartan). */
void h3_anim_pose_screen(long unit_index, real *yaw, real *pitch, boolean head)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);

	if (!unit || unit->unit.player_index == NONE || !an_on("poses"))
		return;
	real was_yaw = *yaw, was_pitch = *pitch;
	static long logged = -1000;

	static long aim_unit = NONE;
	static real aim_yaw, aim_pitch;
	real base = 0.0f, base_pitch = 0.0f;

	if (head)
	{
		/* (round 2, spec h3/animation.md AN-4c: the head's 45 deg is relative to
		the body, the aim's reference - the engine's head angles are relative to
		the upper body's aim as drawn (units.c takes the drawn aim off the look),
		so the aim's yaw (this unit's upper-body call just before) is added,
		clamped, and taken off again. Build round 5: the pitch the same way - it
		was clamped against the aim, not the body) */
		base = aim_unit == unit_index ? aim_yaw : 0.0f;
		base_pitch = aim_unit == unit_index ? aim_pitch : 0.0f;
		*yaw = PIN(*yaw + base, -0.7853982f, 0.7853982f) - base;
		*pitch = PIN(*pitch + base_pitch, -0.7853982f, 0.7853982f) - base_pitch;
		aim_unit = NONE;
	}
	else
	{
		if (unit->unit.animation.state == _unit_state_move_front)
			*yaw = PIN(*yaw, -1.0471976f, 1.0471976f);
		aim_unit = unit_index;
		aim_yaw = *yaw;
		aim_pitch = *pitch;
	}
	if ((*yaw != was_yaw || *pitch != was_pitch) && an_log() && (long)game_time_get() - logged >= 30)
	{
		logged = (long)game_time_get();
		platform_log("h3 anim %ld: unit %lx %s pose clamped: yaw %.1f -> %.1f, pitch %.1f -> %.1f deg (against the body: yaw %.1f -> %.1f, "
			"pitch %.1f -> %.1f)", logged, (unsigned long)unit_index, head ? "head" : "upper body", was_yaw * 57.29578f, *yaw * 57.29578f,
			was_pitch * 57.29578f, *pitch * 57.29578f, (was_yaw + base) * 57.29578f, (*yaw + base) * 57.29578f,
			(was_pitch + base_pitch) * 57.29578f, (*pitch + base_pitch) * 57.29578f);
	}
}

/* ---------- vehicle seats (spec h3/animation.md AN-13..AN-15,
animation-gameplay.md A-11) */

/* the units' animation states of the last tick (by the object's absolute
index) */

static struct
{
	char state[AN_UNITS];
	real_point3d last_position[AN_UNITS];
	unsigned long generation;
} an_units;

/* spec h3/animation.md AN-15c/AN-15d: "enter" or "enter_a" by the side the
unit stands on - the Ghost from its left plays enter_a, from its right enter;
the Mongoose, Scorpion and Wraith drivers and the Mauler gunner seat from the
left enter, from the right enter_a; the Mauler driver from behind enter_a
(build round 5: AN-15d's table). Other seats keep the engine's. The side: where the unit stood the
update before it was attached, against the vehicle's facing. Rule "enterside" */
static void an_enter_side(long unit_index, struct unit_datum *unit, real_point3d const *before)
{
	struct object_datum *vehicle = unit->object.parent_object_index != NONE ? object_try_and_get(unit->object.parent_object_index) : NULL;
	long graph_index = unit->object.animation.animation_graph_index;
	struct animation const *animation = an_animation(graph_index, unit->object.animation.state.index);
	struct animation_graph *graph;
	char want[96];
	real dx, dy, side, ahead;
	boolean use_a;
	short a;
	char const *seat;

	if (!vehicle || !animation || !strstr(animation->name, ":enter"))
		return;
	dx = before->x - vehicle->object.position.x;
	dy = before->y - vehicle->object.position.y;
	side = vehicle->object.forward.i * dy - vehicle->object.forward.j * dx;    /* (> 0: on its left) */
	ahead = vehicle->object.forward.i * dx + vehicle->object.forward.j * dy;
	/* (build round 5, spec h3/animation.md AN-15d: by the side alone on every seat that has both, which side gets
	enter_a the seat's own - Ghost driver enter_a from its left; Mongoose, Scorpion and Wraith drivers and the Prowler
	gunner enter_a from their right; the Prowler driver from behind enter_a. Round 4's "Mongoose always enter_a" was
	round 1's board with no side) */
	if ((seat = strstr(animation->name, "ghost_d:")) != NULL)
		use_a = side > 0.0f;
	else if ((seat = strstr(animation->name, "mauler_g:")) != NULL || (seat = strstr(animation->name, "mongoose_d:")) != NULL ||
		(seat = strstr(animation->name, "scorpion_d:")) != NULL || (seat = strstr(animation->name, "wraith_d:")) != NULL)
		use_a = side < 0.0f;
	else if ((seat = strstr(animation->name, "mauler_d:")) != NULL)
		use_a = ahead < 0.0f && fabsf(ahead) > fabsf(side);
	else
		return;
	/* (the name with or without the "_a") */
	snprintf(want, sizeof(want), "%s", animation->name);
	{
		char *enter = strstr(want, ":enter");
		char tail[64];

		if (!enter)
			return;
		snprintf(tail, sizeof(tail), "%s", enter + 6 + (enter[6] == '_' && enter[7] == 'a' ? 2 : 0));
		snprintf(enter, sizeof(want) - (size_t)(enter - want), ":enter%s%s", use_a ? "_a" : "", tail);
	}
	if (!strcmp(want, animation->name))
		return;
	graph = animation_graph_definition_get(graph_index);
	for (a = 0; a < graph->animations.count; a++)
	{
		if (!strcmp(TAG_BLOCK_GET_ELEMENT(&graph->animations, a, struct animation)->name, want))
		{
			unit->object.animation.state.index = a;
			unit->object.animation.state.frame_index = 0;
			if (an_log())
				platform_log("h3 anim %ld: unit %lx enters from its %s: %s", (long)game_time_get(), (unsigned long)unit_index,
					side > 0.0f ? "left" : "right", want);
			return;
		}
	}
	if (an_log())
	{
		platform_log("h3 anim %ld: unit %lx: no %s in its graph", (long)game_time_get(), (unsigned long)unit_index, want);
		for (a = 0; a < graph->animations.count; a++)
		{
			char const *name = TAG_BLOCK_GET_ELEMENT(&graph->animations, a, struct animation)->name;

			if (!strncmp(name, want, 6) && strstr(name, "enter"))
				platform_log("h3 anim:   %s", name);
		}
	}
}

/* AN-14: the seat's exit animation starts in update 0 and the unit is let
go on its last frame, exit frames - 1 updates later (Warthog driver 26
frames: update 25). This engine showed the exit's frame 1 after update 0
and let go a frame early (update 24): an exit just begun starts again at
its frame 0. (The enter needs nothing: attached in the update of the
press's action, the seat idle frames - 1 updates later, as AN-13.) */
static void an_seats_update(void)
{
	extern unsigned long halo_map_generation;
	struct object_iterator iterator;
	struct unit_datum *unit;

	if (an_units.generation != halo_map_generation)
	{
		an_units.generation = halo_map_generation;
		memset(an_units.state, 0, sizeof(an_units.state));
	}
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((unit = (struct unit_datum *)object_iterator_next(&iterator)) != NULL)
	{
		long slot = iterator.absolute_index & (AN_UNITS - 1);
		char state = unit->unit.animation.state;

		if (state == _unit_state_exiting_seat && an_units.state[slot] != _unit_state_exiting_seat &&
			unit->object.animation.state.frame_index == 1)
		{
			unit->object.animation.state.frame_index = 0;
			if (an_log())
				platform_log("h3 anim %ld: unit %lx exit: from its frame 0", (long)game_time_get(), (unsigned long)iterator.index);
		}
		if (state == _unit_state_entering_seat && an_units.state[slot] != _unit_state_entering_seat && an_on("enterside"))
			an_enter_side(iterator.index, unit, &an_units.last_position[slot]);
		an_units.state[slot] = state;
		if (unit->object.parent_object_index == NONE)
			an_units.last_position[slot] = unit->object.position;
	}
}

/* ---------- movement cycles: playback rate and the walk/run blend (spec
h3/animation.md AN-1, AN-1c, AN-2, AN-16c)

One playback rate drives the move cycle (and the walk cycle blended in):
- the player forward by AN-1's table (speed -> rate, walk share), sideways
  and back by AN-1c's (right / left / back), crouched 0.90 wu/s at 1.10;
- an AI (AN-16c): rate = its speed over the cycle's own (down to 0.25, at
  most 1.0 - an AI faster than its cycle keeps rate 1), the walk share 1 at
  a slow speed, ~0.3 at 0.8-1.0 wu/s, ~0.05 at 1.4.
Round 1 set the frame each update from a running phase, so a frame was
entered several updates in a row at a slow walk (its footstep sounded each
time) and skipped at rates over 1 (the Fable anim1/camp5 audit's A-2). Now
the engine's own update steps the cycle by the whole frames the phase
crossed in the update - 0, 1 or 2 (units.c unit_animation_update) - so each
frame's events come once, none lost, and a wrap draws once. Rule "cycles";
the blend (drawing only: the walk cycle laid over the run cycle by the walk
share, units.c unit_preprocess_node_orientations) rule "blend". */
#define AN_CROUCH 0.82f

struct an_curve
{
	real speed, rate, walk;
};

static struct an_curve const an_forward[] = { { 0.0f, 0.25f, 1.0f }, { 0.15f, 0.25f, 1.0f }, { 0.30f, 0.30f, 0.85f }, { 0.75f, 0.59f, 0.50f },
	{ 1.05f, 0.73f, 0.32f }, { 1.53f, 0.88f, 0.14f }, { 2.23f, 1.00f, 0.0f } };
static struct an_curve const an_right[] = { { 0.0f, 0.25f, 1.0f }, { 0.13f, 0.25f, 1.0f }, { 0.27f, 0.38f, 1.0f }, { 0.67f, 0.68f, 0.64f },
	{ 0.93f, 0.80f, 0.39f }, { 1.47f, 0.96f, 0.08f }, { 2.00f, 1.05f, 0.0f } };
static struct an_curve const an_left[] = { { 0.0f, 0.25f, 1.0f }, { 0.13f, 0.25f, 1.0f }, { 0.26f, 0.34f, 1.0f }, { 0.66f, 0.66f, 0.67f },
	{ 0.92f, 0.79f, 0.42f }, { 1.45f, 0.95f, 0.10f }, { 1.97f, 1.01f, 0.0f } };
static struct an_curve const an_back[] = { { 0.0f, 0.25f, 0.98f }, { 0.13f, 0.25f, 0.98f }, { 0.27f, 0.31f, 0.84f }, { 0.66f, 0.61f, 0.48f },
	{ 0.93f, 0.76f, 0.30f }, { 1.46f, 0.95f, 0.06f }, { 1.99f, 1.05f, 0.0f } };
/* (builder round 7, spec h3/physics.md P-7: walk share and rate exact per
stick step - forward, back, right; left taken as right's mirror (only right
measured); switch "steps", h3_spec_physics.c) */
static struct an_curve const an_p7_forward[] = { { 0.0f, 0.25f, 1.0f }, { 0.146f, 0.250f, 0.995f }, { 0.299f, 0.298f, 0.860f },
	{ 0.597f, 0.494f, 0.620f }, { 0.747f, 0.580f, 0.515f }, { 0.897f, 0.660f, 0.416f }, { 1.047f, 0.731f, 0.329f },
	{ 1.347f, 0.846f, 0.188f }, { 1.495f, 0.891f, 0.133f }, { 1.644f, 0.928f, 0.088f }, { 1.793f, 0.957f, 0.052f },
	{ 1.942f, 0.979f, 0.025f }, { 2.241f, 1.000f, 0.0f } };
static struct an_curve const an_p7_back[] = { { 0.0f, 0.25f, 1.0f }, { 0.133f, 0.25f, 0.95f }, { 0.267f, 0.299f, 0.857f },
	{ 0.666f, 0.598f, 0.491f }, { 0.933f, 0.752f, 0.303f }, { 1.466f, 0.949f, 0.062f }, { 2.000f, 1.047f, 0.0f } };
static struct an_curve const an_p7_side[] = { { 0.0f, 0.25f, 1.0f }, { 0.133f, 0.30f, 1.0f }, { 0.267f, 0.368f, 1.000f },
	{ 0.666f, 0.677f, 0.645f }, { 0.933f, 0.801f, 0.398f }, { 1.466f, 0.959f, 0.082f }, { 2.000f, 1.050f, 0.0f } };
boolean h3_phys_steps(void);

/* (AN-16c's AI share; the rate is speed over the cycle's own) */
static struct an_curve const an_ai[] = { { 0.0f, 0.0f, 1.0f }, { 0.6f, 0.0f, 1.0f }, { 0.9f, 0.0f, 0.3f }, { 1.4f, 0.0f, 0.05f }, { 1.6f, 0.0f, 0.0f } };

static void an_curve_at(struct an_curve const *curve, int count, real speed, real *rate, real *walk)
{
	int i;

	for (i = 1; i < count; i++)
	{
		if (speed <= curve[i].speed)
		{
			real t = (speed - curve[i - 1].speed) / (curve[i].speed - curve[i - 1].speed);

			*rate = curve[i - 1].rate + (curve[i].rate - curve[i - 1].rate) * t;
			*walk = curve[i - 1].walk + (curve[i].walk - curve[i - 1].walk) * t;
			return;
		}
	}
	*rate = curve[count - 1].rate * (curve[count - 1].speed > 0.0f ? speed / curve[count - 1].speed : 1.0f);
	*walk = curve[count - 1].walk;
}

static struct
{
	long unit[AN_UNITS];
	short animation[AN_UNITS];
	real phase[AN_UNITS];           /* (whole frames + the fraction the rate has added) */
	real walk[AN_UNITS];            /* (this update's walk share) */
	long tick[AN_UNITS];
} an_cycles;

static real an_root_speed(long graph_index, short animation_index);

/* the unit's rate and walk share now (FALSE: not a moving cycle of the rule's) */
static boolean an_cycle_rate(struct unit_datum *unit, real *rate, real *walk)
{
	struct biped_datum *biped = (struct biped_datum *)unit;
	char state = unit->unit.animation.state;
	real speed;

	if (unit->object.type != _object_type_biped || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
		unit->unit.parent_seat_index != NONE || state < _unit_state_move_front || state > _unit_state_move_right)
	{
		return FALSE;
	}
	speed = sqrtf(unit->object.translational_velocity.i * unit->object.translational_velocity.i +
		unit->object.translational_velocity.j * unit->object.translational_velocity.j) * TICKS_PER_SECOND;
	if (unit->unit.player_index == NONE)
	{
		real own = an_root_speed(unit->object.animation.animation_graph_index, unit->object.animation.state.index);
		real ignored;

		if (!an_on("aicycles") || own < 0.05f)
			return FALSE;
		*rate = PIN(speed / own, 0.25f, 1.0f);
		an_curve_at(an_ai, NUMBEROF(an_ai), speed, &ignored, walk);
		return TRUE;
	}
	if (biped->biped.crouch > 0.5f)
	{
		*rate = PIN(speed / AN_CROUCH, 0.0f, 1.5f);
		*walk = 0.0f;
		return TRUE;
	}
	if (h3_phys_steps())
	{
		switch (state)
		{
		case _unit_state_move_front:
			an_curve_at(an_p7_forward, NUMBEROF(an_p7_forward), speed, rate, walk);
			break;
		case _unit_state_move_back:
			an_curve_at(an_p7_back, NUMBEROF(an_p7_back), speed, rate, walk);
			break;
		default:
			an_curve_at(an_p7_side, NUMBEROF(an_p7_side), speed, rate, walk);
			break;
		}
		if (an_log() > 1 && !((long)game_time_get() % 10))
			platform_log("h3 anim %ld: steps: state %d speed %.3f rate %.3f walk %.3f", (long)game_time_get(), (int)state, speed, *rate, *walk);
		return TRUE;
	}
	switch (state)
	{
	case _unit_state_move_front:
		an_curve_at(an_forward, NUMBEROF(an_forward), speed, rate, walk);
		break;
	case _unit_state_move_back:
		an_curve_at(an_back, NUMBEROF(an_back), speed, rate, walk);
		break;
	case _unit_state_move_left:
		an_curve_at(an_left, NUMBEROF(an_left), speed, rate, walk);
		break;
	default:
		an_curve_at(an_right, NUMBEROF(an_right), speed, rate, walk);
		break;
	}
	return TRUE;
}

/* (units.c unit_animation_update, each animation of each unit each update)
the whole frames the engine moves this animation on: 1 as ever, or by the
cycle's rate for a moving unit's base cycle (0 / 1 / 2) */
short h3_anim_base_steps(long unit_index, struct animation_state const *state)
{
	struct unit_datum *unit;
	long slot, tick;
	real rate, walk, before;
	short steps;

	if (!(unit = unit_try_and_get(unit_index)) || state != &unit->object.animation.state)
		return 1;
	/* spec h3/animation.md AN-30: an AI's death animation plays to its last
	frame (frames - 1 updates) and holds it - no relaxation pose. This engine's
	finished death (its "ignore translation" mark) steps on each update and is
	put back a frame - the frame before the last, held. Here a finished AI
	death is put on its last frame and not stepped again. Rule "deaths" (AI
	only: the player's Spartan hands over to its relaxation pose, AN-12). */
	if (unit->unit.player_index == NONE && unit->unit.animation.state == _unit_state_dying &&
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) &&
		TEST_FLAG(unit->unit.animation.flags, _unit_animation_ignore_translation_bit) && an_on("deaths"))
	{
		struct animation const *animation = an_animation(unit->object.animation.animation_graph_index, state->index);

		if (animation && animation->frame_count >= 2 && state->frame_index >= animation->frame_count - 2)
		{
			struct unit_definition *definition = unit_definition_get(unit->definition_index);

			if (state->frame_index == animation->frame_count - 2)
			{
				((struct animation_state *)state)->frame_index = (short)(animation->frame_count - 1);
				if (an_log())
					platform_log("h3 anim %ld: unit %lx holds its death's last frame %d", (long)game_time_get(), (unsigned long)unit_index,
						(int)animation->frame_count - 1);
			}
			/* (the Fable anim2 audit's M-6: the engine's finished death runs
			units.c's finish every update - a destroyed-after-dying unit
			destroyed once at rest or on the ground, a biped's limp body
			started again after a later blast stopped it. The hold skips the
			engine's update, so the same finish is run here) */
			if (TEST_FLAG(definition->unit.flags, _unit_is_destroyed_after_dying_bit))
			{
				struct biped_definition *biped_definition = unit->object.type == _object_type_biped ?
					biped_definition_get(unit->definition_index) : NULL;

				if (TEST_FLAG(unit->object.flags, _object_at_rest_bit) || unit->object.type != _object_type_biped ||
					!TEST_FLAG(((struct biped_datum *)unit)->biped.flags, _biped_airborne_bit) ||
					(biped_definition && TEST_FLAG(biped_definition->biped.flags, _biped_has_no_dying_airborne_bit)))
				{
					if (an_log())
						platform_log("h3 anim %ld: unit %lx destroyed after its death (held)", (long)game_time_get(), (unsigned long)unit_index);
					unit_destroy(unit_index);
					return 0;
				}
			}
			if (unit->object.type == _object_type_biped)
				biped_start_limp_body_physics(unit_index);
			return 0;
		}
	}
	if (!an_on("cycles"))
		return 1;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);
	if (!an_cycle_rate(unit, &rate, &walk))
	{
		an_cycles.animation[slot] = NONE;
		return 1;
	}
	tick = (long)game_time_get();
	if (an_cycles.unit[slot] != unit_index || an_cycles.animation[slot] != state->index || an_cycles.tick[slot] != tick - 1)
	{
		an_cycles.unit[slot] = unit_index;
		an_cycles.animation[slot] = state->index;
		an_cycles.phase[slot] = (real)state->frame_index;
	}
	an_cycles.tick[slot] = tick;
	an_cycles.walk[slot] = walk;
	before = an_cycles.phase[slot];
	an_cycles.phase[slot] += rate;
	steps = (short)(floorf(an_cycles.phase[slot]) - floorf(before));
	/* (the engine's frame is the phase's whole part: kept in step when it wraps) */
	if (steps > 0 && state->frame_index + steps >= an_animation(unit->object.animation.animation_graph_index, state->index)->frame_count)
		an_cycles.phase[slot] -= (real)an_animation(unit->object.animation.animation_graph_index, state->index)->frame_count;
	return (short)PIN(steps, 0, 2);
}

/* ---------- the walk/run blend (drawing only) */

static short an_walk_of(long graph_index, short run_index)
{
	static struct
	{
		long graph;
		short run, walk;
	} cache[128];
	extern unsigned long halo_map_generation;
	static unsigned long generation = ~0UL;
	struct animation const *run = an_animation(graph_index, run_index);
	struct animation_graph *graph;
	unsigned slot = ((unsigned)graph_index * 31u + (unsigned)run_index) & 127u;
	char name[96], *move;
	short a;

	if (generation != halo_map_generation)
	{
		memset(cache, 0, sizeof(cache));
		generation = halo_map_generation;
	}
	if (cache[slot].graph == graph_index && cache[slot].run == run_index && graph_index != 0)
		return cache[slot].walk;
	cache[slot].graph = graph_index;
	cache[slot].run = run_index;
	cache[slot].walk = NONE;
	if (!run)
		return NONE;
	/* (the same stance's walk_<direction>: "combat:rifle:move_front" -> "combat:rifle:walk_front") */
	snprintf(name, sizeof(name), "%s", run->name);
	move = strstr(name, "move_");
	if (!move)
		return NONE;
	memcpy(move, "walk_", 5);
	{
		char *variation = strstr(name, ":var");

		if (variation)
			*variation = 0;
	}
	graph = animation_graph_definition_get(graph_index);
	for (a = 0; a < graph->animations.count; a++)
	{
		if (!strcmp(TAG_BLOCK_GET_ELEMENT(&graph->animations, a, struct animation)->name, name))
		{
			cache[slot].walk = a;
			break;
		}
	}
	return cache[slot].walk;
}

void h3_anim_blend_walk(long unit_index, struct real_orientation *node_orientations)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct animation const *run, *walk;
	long slot, graph_index;
	short walk_index, node_count, i, frame;
	real share, t;
	static struct real_orientation blended[256];

	if (!unit || !an_on("blend"))
		return;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (AN_UNITS - 1);
	if (an_cycles.unit[slot] != unit_index || an_cycles.animation[slot] != unit->object.animation.state.index ||
		an_cycles.tick[slot] < (long)game_time_get() - 1 || an_cycles.walk[slot] <= 0.01f)
	{
		return;
	}
	graph_index = unit->object.animation.animation_graph_index;
	run = an_animation(graph_index, unit->object.animation.state.index);
	walk_index = an_walk_of(graph_index, unit->object.animation.state.index);
	walk = an_animation(graph_index, walk_index);
	if (!run || !walk || run->frame_count < 2 || walk->frame_count < 2)
		return;
	node_count = (short)MIN(animation_graph_definition_get(graph_index)->nodes.count, 256);
	if (walk->node_count != run->node_count || node_count <= 0)
		return;
	/* (the walk cycle at the same point of its cycle as the run's) */
	t = (an_cycles.phase[slot] - floorf(an_cycles.phase[slot] / run->frame_count) * run->frame_count) / run->frame_count;
	frame = (short)PIN((short)(t * walk->frame_count), 0, walk->frame_count - 1);
	memcpy(blended, node_orientations, sizeof(blended[0]) * node_count);
	replacement_animation_apply(walk, frame, blended);
	share = an_cycles.walk[slot];
	for (i = 0; i < node_count; i++)
	{
		real_quaternion *a = &node_orientations[i].rotation, *b = &blended[i].rotation;
		real dot = a->v.i * b->v.i + a->v.j * b->v.j + a->v.k * b->v.k + a->w * b->w, sign = dot < 0.0f ? -1.0f : 1.0f, length;

		a->v.i += (sign * b->v.i - a->v.i) * share;
		a->v.j += (sign * b->v.j - a->v.j) * share;
		a->v.k += (sign * b->v.k - a->v.k) * share;
		a->w += (sign * b->w - a->w) * share;
		length = sqrtf(a->v.i * a->v.i + a->v.j * a->v.j + a->v.k * a->v.k + a->w * a->w);
		if (length > 1e-6f)
		{
			a->v.i /= length;
			a->v.j /= length;
			a->v.k /= length;
			a->w /= length;
		}
		node_orientations[i].translation.x += (blended[i].translation.x - node_orientations[i].translation.x) * share;
		node_orientations[i].translation.y += (blended[i].translation.y - node_orientations[i].translation.y) * share;
		node_orientations[i].translation.z += (blended[i].translation.z - node_orientations[i].translation.z) * share;
	}
}


/* ---------- the probe's tracking aim (tests only; animation round 3, the
Fable anim2 audit's corrections 9-10): "@equip an track NAME TICKS [DZ]"
turns the first local player each game tick, for TICKS ticks, to the
nearest living biped whose tag name holds NAME (its bounding sphere's
centre, DZ wu higher), and logs every 15 ticks whether the line from the
player's eye to it is clear of the level ("@aim near" aims once, with no
line-of-fire check). "@equip an behind NAME D": the player put on the
ground D wu behind that biped (against its facing), turned to it */

#include "physics/collisions.h"

struct player_control *player_control_get(short local_player_index);

static struct
{
	char name[48];
	long ticks;
	real dz;
	long target;
} an_track = { "", 0, 0.0f, NONE };

static long an_track_find(char const *name, long player_unit, real_point3d const *from)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long best = NONE;
	real best_d = 1e9f;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real dx, dy, dz, d;

		if (iterator.index == player_unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			!strstr(an_short_name(object->definition_index), name))
		{
			continue;
		}
		dx = object->object.bounding_sphere_center.x - from->x;
		dy = object->object.bounding_sphere_center.y - from->y;
		dz = object->object.bounding_sphere_center.z - from->z;
		d = dx * dx + dy * dy + dz * dz;
		if (d < best_d)
		{
			best_d = d;
			best = iterator.index;
		}
	}
	return best;
}

static void an_track_update(void)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	struct object_datum *target;
	real_point3d eye, at;
	real_vector3d line;
	real yaw, pitch, distance;
	long tick = (long)game_time_get();
	struct player_control *control = player_control_get(0);

	if (an_track.ticks <= 0 || !unit || !control)
		return;
	an_track.ticks--;
	object_get_origin(player->unit_index, &eye);
	eye.z += 0.6f;
	an_track.target = an_track_find(an_track.name, player->unit_index, &eye);
	target = an_track.target != NONE ? object_try_and_get(an_track.target) : NULL;
	if (!target)
		return;
	at = target->object.bounding_sphere_center;
	at.z += an_track.dz;
	line.i = at.x - eye.x;
	line.j = at.y - eye.y;
	line.k = at.z - eye.z;
	distance = sqrtf(line.i * line.i + line.j * line.j + line.k * line.k);
	if (distance < 0.05f)
		return;
	yaw = atan2f(line.j, line.i);
	if (yaw < 0.0f)
		yaw += 2.0f * _pi;
	pitch = asinf(PIN(line.k / distance, -0.98f, 0.98f));
	control->desired_angles.yaw = yaw;
	control->desired_angles.pitch = pitch;
	if (tick % 15 == 0)
	{
		struct collision_result collision;
		/* (the projectiles' own test: what a round from the eye meets first) */
		boolean blocked = collision_test_vector(_collision_test_for_projectiles_flags | _collision_test_objects_all_types_flags,
			&eye, &line, player->unit_index, &collision);

		struct object_datum *blocker = blocked && collision.type == _collision_result_object && collision.object_index != an_track.target ?
			object_try_and_get(collision.object_index) : NULL;

		platform_log("h3 anim %ld: track %lx %s at %.2f wu, facing %.1f, the player's bearing from it %.1f: line %s%s%s", tick,
			(unsigned long)an_track.target, an_short_name(target->definition_index), distance,
			atan2f(target->object.forward.j, target->object.forward.i) * 57.29578f, atan2f(-line.j, -line.i) * 57.29578f,
			!blocked ? "clear" : collision.type == _collision_result_structure ? "blocked by the level" :
			collision.type == _collision_result_object && collision.object_index == an_track.target ? "reaches it" : "blocked by ",
			blocker ? tag_get_name(blocker->definition_index) : "",
			blocker && blocker->object.parent_object_index == an_track.target ? " (attached to it)" :
			blocker && blocker->object.parent_object_index != NONE ? " (attached to another)" : "");
	}
}

static void an_behind(char const *name, real d, real side)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	struct object_datum *target;
	long target_index;
	real_point3d top, at;
	real_vector3d down = { 0.0f, 0.0f, -4.0f }, forward, up = { 0.0f, 0.0f, 1.0f };
	struct collision_result collision;
	real fx, fy, length;

	if (!unit)
		return;
	target_index = an_track_find(name, player->unit_index, &unit->object.position);
	target = target_index != NONE ? object_try_and_get(target_index) : NULL;
	if (!target)
	{
		platform_log("h3 anim: behind %s: none", name);
		return;
	}
	fx = target->object.forward.i;
	fy = target->object.forward.j;
	length = sqrtf(fx * fx + fy * fy);
	if (length < 1e-3f)
		return;
	fx /= length;
	fy /= length;
	top.x = at.x = target->object.position.x - fx * d * side;
	top.y = at.y = target->object.position.y - fy * d * side;
	top.z = target->object.position.z + 2.0f;
	at.z = target->object.position.z;
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down, NONE, &collision))
		at.z = collision.point.z + 0.1f;
	forward.i = fx * side;
	forward.j = fy * side;
	forward.k = 0.0f;
	object_set_position(player->unit_index, &at, &forward, &up);
	unit->unit.aiming_vector = forward;
	platform_log("h3 anim %ld: %s %lx %s: the player at %.2f %.2f %.2f, %.2f wu %s it (its facing %.1f)", (long)game_time_get(),
		side > 0.0f ? "behind" : "front", (unsigned long)target_index, an_short_name(target->definition_index), at.x, at.y, at.z, d,
		side > 0.0f ? "behind" : "in front of", atan2f(fy, fx) * 57.29578f);
}

/* (tests, build round 5) "bring NAME TARGET D": the living biped nearest the player whose tag name holds NAME put D wu in
front of the one whose name holds TARGET, facing it (an ally beside a Brute for the blow's test) */
static void an_bring(char const *name, char const *target_name, real d)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	struct object_datum *mover, *target;
	long mover_index, target_index;
	real_point3d top, at;
	real_vector3d down = { 0.0f, 0.0f, -4.0f }, forward, up = { 0.0f, 0.0f, 1.0f };
	struct collision_result collision;
	real fx, fy, length;

	if (!unit)
		return;
	target_index = an_track_find(target_name, player->unit_index, &unit->object.position);
	mover_index = an_track_find(name, player->unit_index, &unit->object.position);
	target = target_index != NONE ? object_try_and_get(target_index) : NULL;
	mover = mover_index != NONE ? object_try_and_get(mover_index) : NULL;
	if (!target || !mover || mover_index == target_index)
	{
		platform_log("h3 anim: bring %s to %s: none", name, target_name);
		return;
	}
	fx = target->object.forward.i;
	fy = target->object.forward.j;
	length = sqrtf(fx * fx + fy * fy);
	if (length < 1e-3f)
		return;
	fx /= length;
	fy /= length;
	top.x = at.x = target->object.position.x + fx * d;
	top.y = at.y = target->object.position.y + fy * d;
	top.z = target->object.position.z + 2.0f;
	at.z = target->object.position.z;
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down, NONE, &collision))
		at.z = collision.point.z + 0.1f;
	forward.i = -fx;
	forward.j = -fy;
	forward.k = 0.0f;
	object_set_position(mover_index, &at, &forward, &up);
	platform_log("h3 anim %ld: bring %s %lx to %.2f %.2f %.2f, %.2f wu in front of %s %lx", (long)game_time_get(), an_short_name(mover->definition_index),
		(unsigned long)mover_index, at.x, at.y, at.z, d, an_short_name(target->definition_index), (unsigned long)target_index);
}

/* ---------- public code */

void h3_anim_update(void)
{
	if (!h3_level_direct_loaded())
		return;
	an_facings_update();
	if (an_on("seats"))
		an_seats_update();
	an_script_update();
	an_press_update();
	an_track_update();
	an_trace_update();
}

boolean h3_anim_test_command(char const *command)
{
	if (strncmp(command, "@equip an ", 10))
		return FALSE;
	command += 10;
	if (!strncmp(command, "script ", 7))
	{
		snprintf(an_script.path, sizeof(an_script.path), "%s", command + 7);
		an_script.started = FALSE;
		platform_log("h3 anim: script %s (once the player holds a weapon)", an_script.path);
		return TRUE;
	}
	if (!strncmp(command, "track ", 6))
	{
		float dz = 0.0f;

		an_track.name[0] = 0;
		an_track.ticks = 0;
		sscanf(command + 6, "%47s %ld %f", an_track.name, &an_track.ticks, &dz);
		an_track.dz = dz;
		platform_log("h3 anim %ld: track %s for %ld ticks (dz %.2f)", (long)game_time_get(), an_track.name, an_track.ticks, dz);
		return TRUE;
	}
	if (!strncmp(command, "behind ", 7))
	{
		char name[48] = "";
		float d = 3.0f;

		sscanf(command + 7, "%47s %f", name, &d);
		an_behind(name, d, 1.0f);
		return TRUE;
	}
	if (!strncmp(command, "put ", 4))
	{
		/* ("put X Y Z YAW": the first local player put exactly there - no
		ground search: a spawn on a placed platform, which gp tp's search of
		the level's structure passes through) */
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		struct player_control *control = player_control_get(0);
		float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f;
		real_point3d at;
		real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

		if (!unit || sscanf(command + 4, "%f %f %f %f", &x, &y, &z, &yaw) != 4)
			return TRUE;
		at.x = x;
		at.y = y;
		at.z = z;
		forward.i = cosf(yaw * 0.017453292f);
		forward.j = sinf(yaw * 0.017453292f);
		forward.k = 0.0f;
		object_set_position(player->unit_index, &at, &forward, &up);
		unit->unit.aiming_vector = forward;
		if (control)
		{
			control->desired_angles.yaw = yaw * 0.017453292f + (yaw < 0.0f ? 2.0f * _pi : 0.0f);
			control->desired_angles.pitch = 0.0f;
		}
		platform_log("h3 anim %ld: put the player at %.2f %.2f %.2f yaw %.1f", (long)game_time_get(), x, y, z, yaw);
		return TRUE;
	}
	if (!strncmp(command, "heal ", 5))
	{
		/* (tests, build round 5) "heal NAME": every living biped whose tag name holds NAME back to full body and shield
		(a long arm-shield sample from one pair of Jackals) */
		char name[48] = "";
		struct object_iterator iterator;
		struct object_datum *object;
		long healed = 0;

		sscanf(command + 5, "%47s", name);
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || !strstr(an_short_name(object->definition_index), name))
				continue;
			object->object.body_vitality = 1.0f;
			object->object.shield_vitality = 1.0f;
			healed++;
		}
		if (an_log())
			platform_log("h3 anim %ld: heal %s: %ld", (long)game_time_get(), name, healed);
		return TRUE;
	}
	if (!strncmp(command, "at ", 3))
	{
		/* (tests, build round 5) "at NAME D ANGLE": the player put D wu from the biped NAME at ANGLE degrees off its
		facing (+ its left, 0 in front, 180 behind), facing it */
		char name[48] = "";
		float d = 3.0f, angle = 0.0f;
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		long target_index;
		struct object_datum *target;

		sscanf(command + 3, "%47s %f %f", name, &d, &angle);
		target_index = unit ? an_track_find(name, player->unit_index, &unit->object.position) : NONE;
		target = target_index != NONE ? object_try_and_get(target_index) : NULL;
		if (target)
		{
			real fx = target->object.forward.i, fy = target->object.forward.j, length = sqrtf(fx * fx + fy * fy);
			real c = cosf(angle * 0.017453292f), sn = sinf(angle * 0.017453292f), dx, dy;
			real_point3d top, at;
			real_vector3d down = { 0.0f, 0.0f, -4.0f }, forward, up = { 0.0f, 0.0f, 1.0f };
			struct collision_result collision;

			if (length > 1e-3f)
			{
				fx /= length;
				fy /= length;
				dx = fx * c - fy * sn;
				dy = fy * c + fx * sn;
				top.x = at.x = target->object.position.x + dx * d;
				top.y = at.y = target->object.position.y + dy * d;
				top.z = target->object.position.z + 2.0f;
				at.z = target->object.position.z;
				if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down, NONE, &collision))
					at.z = collision.point.z + 0.1f;
				forward.i = -dx;
				forward.j = -dy;
				forward.k = 0.0f;
				object_set_position(player->unit_index, &at, &forward, &up);
				unit->unit.aiming_vector = forward;
				{
					struct player_control *control = player_control_get(0);

					if (control)
					{
						real yaw = atan2f(-dy, -dx);

						control->desired_angles.yaw = yaw < 0.0f ? yaw + 2.0f * _pi : yaw;
						control->desired_angles.pitch = 0.0f;
					}
				}
				platform_log("h3 anim %ld: at %s %lx: the player %.2f wu at %.0f deg off its facing", (long)game_time_get(), name,
					(unsigned long)target_index, d, angle);
			}
		}
		return TRUE;
	}
	if (!strncmp(command, "bring ", 6))
	{
		char name[48] = "", target[48] = "";
		float d = 1.5f;

		sscanf(command + 6, "%47s %47s %f", name, target, &d);
		an_bring(name, target, d);
		return TRUE;
	}
	if (!strncmp(command, "front ", 6))
	{
		char name[48] = "";
		float d = 3.0f;

		sscanf(command + 6, "%47s %f", name, &d);
		an_behind(name, d, -1.0f);
		return TRUE;
	}
	if (!strncmp(command, "press ", 6))
	{
		long buttons = 0, ticks = 0;
		float sticks[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		int i;

		sscanf(command + 6, "%ld %ld %f %f %f %f", &buttons, &ticks, &sticks[0], &sticks[1], &sticks[2], &sticks[3]);
		for (i = 0; i < AN_PRESSES && an_press.ticks[i] > 0; i++)
			;
		if (i == AN_PRESSES)
			i = 0;
		an_press.buttons[i] = buttons;
		an_press.ticks[i] = ticks;
		memcpy(an_press.sticks[i], sticks, sizeof(sticks));
		platform_log("h3 anim %ld: press %ld for %ld ticks", (long)game_time_get(), buttons, ticks);
		return TRUE;
	}
	if (!strcmp(command, "movespeeds"))
	{
		/* (each biped kind's move animations: frame count, frame info kind,
		the speed their root motion carries, wu/s at a frame an update) */
		struct object_iterator iterator;
		struct unit_datum *unit;
		long seen[32];
		int seen_count = 0, i;

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((unit = (struct unit_datum *)object_iterator_next(&iterator)) != NULL)
		{
			long graph_index = unit_definition_get(unit->definition_index)->object.animation_graph.index;
			struct animation_graph *graph;
			short a;

			for (i = 0; i < seen_count && seen[i] != unit->definition_index; i++)
				;
			if (i < seen_count || seen_count == 32 || graph_index == NONE)
				continue;
			seen[seen_count++] = unit->definition_index;
			graph = animation_graph_definition_get(graph_index);
			for (a = 0; a < graph->animations.count; a++)
			{
				struct animation const *animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, a, struct animation);
				real dx = 0.0f, dy = 0.0f;
				short f, size = animation->frame_info_type == 1 ? 8 : animation->frame_info_type == 2 ? 12 : animation->frame_info_type == 3 ? 16 : 0;

				if (!strstr(animation->name, "move_") && !strstr(animation->name, "walk_"))
					continue;
				for (f = 0; size && f < animation->frame_count; f++)
				{
					real const *info = (real const *)animation_get_frame_info(animation, f, size);

					dx += info[0];
					dy += info[1];
				}
				platform_log("h3 anim: movespeeds: %s %s fr %d info %d speed %.3f", an_short_name(unit->definition_index), animation->name,
					(int)animation->frame_count, (int)animation->frame_info_type,
					animation->frame_count > 0 ? sqrtf(dx * dx + dy * dy) / animation->frame_count * TICKS_PER_SECOND : 0.0f);
			}
		}
		return TRUE;
	}
	if (!strcmp(command, "screens"))
	{
		/* (the first local player's aim and look screens, degrees: the
		animation's clamps on the upper body and the head) */
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;

		if (unit)
		{
			real_rectangle2d const *a = &unit->unit.animation.aiming_screen_bounds, *l = &unit->unit.animation.looking_screen_bounds;

			platform_log("h3 anim %ld: screens (state %d, euler %d/%d): aim yaw %.1f..%.1f pitch %.1f..%.1f, look yaw %.1f..%.1f pitch %.1f..%.1f",
				(long)game_time_get(), (int)unit->unit.animation.state, (int)unit->unit.animation.aiming_with_euler_screen,
				(int)unit->unit.animation.looking_with_euler_screen, a->x0 * 57.29578f, a->x1 * 57.29578f, a->y0 * 57.29578f,
				a->y1 * 57.29578f, l->x0 * 57.29578f, l->x1 * 57.29578f, l->y0 * 57.29578f, l->y1 * 57.29578f);
		}
		return TRUE;
	}
	if (!strncmp(command, "give ", 5))
	{
		/* ("give NAME": the weapon whose tag name ends in NAME added to the
		first local player's weapons, the one in hand kept) */
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		struct tag_iterator tags;
		long tag_index, found = NONE;

		tag_iterator_new(&tags, 'weap');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			if (!strcmp(an_short_name(tag_index), command + 5))
				found = tag_index;
		}
		if (found == NONE || !unit)
			platform_log("h3 anim: give %s: no %s", command + 5, unit ? "weapon" : "player");
		else
		{
			struct object_placement_data data;
			long weapon_index;

			object_placement_data_new(&data, found, NONE);
			data.position = unit->object.position;
			weapon_index = object_new(&data);
			if (weapon_index != NONE)
				platform_log("h3 anim %ld: give %s: %s", (long)game_time_get(), command + 5,
					unit_add_weapon_to_inventory(player->unit_index, weapon_index, FALSE) ? "given" : "not taken");
		}
		return TRUE;
	}
	platform_log("h3 anim: %s: unknown", command);
	return TRUE;
}
