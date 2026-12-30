/* Not yet confirmed against the original game. The rule below was
taken from Halo 2 decompilations; their citations are gone and each rule
is kept as it is until it is derived again from what can be observed -
the real game (MCC, or the H2EK's tag test run as a program) against
this port on the retail maps.
  The BSP switch for placed objects: an unparented placed object stays
        when its policy says so (its own BSP, the manual BSPs, any) or a
        player is in it; else a persistent kind (bipeds, vehicles, weapons,
        equipment, garbage, machines, controls, crates, creatures) is hidden
        and comes back when its BSP loads again. Observe: which placed
        objects stay, go and come back over a mission's BSP switches in MCC
        (08b's walkways over the boss room, 03b, 05a), and a Warthog driven
        through a switch.
The placement policy bit the level builder writes is in h2_level.c. */

/*
H2_CAMPAIGN.C

port: a Halo 2 campaign level's structure BSPs and its objects' places
in them (h2_campaign.h).
*/

#include "cseries.h"
#include "cseries/errors.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"

void platform_log(char const *format, ...);
#include "h2_rules.h"
#include "h2_campaign.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "units/units.h"

#include <stdlib.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>

boolean h2_campaign_placement_bsps(
	struct scenario_object_datum const *placement,
	unsigned short *bsps)
{
	byte const *bytes = (byte const *)placement;

	if (!placement || bytes[H2_CAMPAIGN_PLACEMENT_MARK_OFFSET] != H2_CAMPAIGN_PLACEMENT_MARK || !h2_rules_level())
		return FALSE;
	memcpy(bsps, bytes + H2_CAMPAIGN_PLACEMENT_BSPS_OFFSET, sizeof(*bsps));

	return TRUE;
}

/* a placement of a level's instanced geometry is placed in its
own BSP only. The level builder makes each BSP's instances placements of
their own, marked with that BSP (h2_level.c); object_types.c gave every
model-less object with collision every BSP it processed - the structure's
open-space test fails for them -, so the first BSP held every BSP's
instances: 01b's BSP 2 seals its doorway at 57.3 -37.3 behind the player
with a closed door (h2\instances\145, int_door_hab_large_closed_19, the
doors_large_poop shader) where BSP 0 has the open door the player walks
through, and that closed door stood in BSP 0's open doorway. Retail RAM there
shows only the door machines (the Xbox game). HALO_H2_INSTANCES_EVERY_BSP=1:
as before */
boolean h2_campaign_instance_off_bsp(
	struct scenario_object_datum const *placement,
	long definition_index,
	short structure_bsp_index)
{
	unsigned short bsps;
	static int old = -1;

	if (old < 0)
		old = getenv("HALO_H2_INSTANCES_EVERY_BSP") && atoi(getenv("HALO_H2_INSTANCES_EVERY_BSP")) ? 1 : 0;
	if (old || structure_bsp_index < 0 || structure_bsp_index >= 15 || definition_index == NONE ||
		strncmp(tag_get_name(definition_index), "h2\\instances\\", 13) || !h2_campaign_placement_bsps(placement, &bsps) ||
		(bsps & H2_CAMPAIGN_PLACEMENT_STAYS))
	{
		return FALSE;
	}
	return !TEST_FLAG(bsps, structure_bsp_index);
}

/* (objects.c's object_reconnect_to_map) a level's instanced-geometry
object whose sphere's middle and origin are both outside the structure's
open space - set in a wall or floor - is connected from a point in the
open beside it, else stays outside the map. Outside the map it is in no
cluster and no collision test finds it: 01b's upside-down stairwell was so
(fixed in the level builder), and 13 of BSP 0's instances still
were (the play harness's census).
The point: of the six half its radius from its middle along its
forward, left and up (each way), the first in the open from which a ray -
at its middle, at its origin, down or up - meets a front face of its own
collision - the side its surfaces face, where a player is. Taking the first in the open,
which for a piece set in a wall between two spaces can be the far side.
None such: it stays outside the map (said with HALO_H2_INSTANCE_LOG).
After the six, its sphere's middle and its origin, as the census
tries them (HALO_H2_INSTANCE_LOCATION_SIX=1: the six alone).
HALO_H2_INSTANCE_LOCATION_ANY_SIDE=1: the first point in the open;
HALO_H2_INSTANCE_LOCATION_OLD=1: none */
#include "physics/collision_models.h"
#include "physics/collision_bsp.h"
#include "physics/collisions.h"

void h2_instance_location_fallback(
	long object_index,
	struct location *location)
{
	struct object_datum *object = object_get(object_index);
	struct collision_model_instance model;
	boolean have_model;
	real_vector3d left;
	real_vector3d const *axes[3];
	int a, sign;
	static int old = -1, any_side = -1, log = -1, six = -1;

	if (old < 0)
	{
		six = getenv("HALO_H2_INSTANCE_LOCATION_SIX") && atoi(getenv("HALO_H2_INSTANCE_LOCATION_SIX")) ? 1 : 0;
		old = getenv("HALO_H2_INSTANCE_LOCATION_OLD") && atoi(getenv("HALO_H2_INSTANCE_LOCATION_OLD")) ? 1 : 0;
		any_side = getenv("HALO_H2_INSTANCE_LOCATION_ANY_SIDE") && atoi(getenv("HALO_H2_INSTANCE_LOCATION_ANY_SIDE")) ? 1 : 0;
		log = getenv("HALO_H2_INSTANCE_LOG") ? 1 : 0;
	}
	/* (a campaign level's only: multiplayer maps not checked with it, left as they were) */
	if (old || !h2_rules_level() || global_scenario_index == NONE || global_scenario_get()->type != _scenario_type_solo ||
		strncmp(tag_get_name(object->definition_index), "h2\\instances\\", 13))
		return;
	have_model = collision_model_instance_new(&model, object_index);
	cross_product3d(&object->object.up, &object->object.forward, &left);
	axes[0] = &object->object.forward, axes[1] = &left, axes[2] = &object->object.up;
	/* (and then, as the census does, its sphere's middle and its
	origin themselves - a = 3, 4. The six points alone left pieces
	outside the map that a census ray from the middle or the origin finds
	on their facing side: 06a found 540 against 590 with the first point in the open) */
	for (a = 0; a < 5; a++)
	{
		for (sign = -1; sign <= 1; sign += 2)
		{
			real_point3d point;
			real reach = 0.5f * object->object.bounding_sphere_radius * (real)sign;
			struct location at;

			if (a >= 3 && (sign > 0 || any_side || six))
				continue;
			if (a == 3)
				point = object->object.bounding_sphere_center;
			else if (a == 4)
				point = object->object.position;
			else
			{
				point.x = object->object.bounding_sphere_center.x + axes[a]->i * reach;
				point.y = object->object.bounding_sphere_center.y + axes[a]->j * reach;
				point.z = object->object.bounding_sphere_center.z + axes[a]->k * reach;
			}
			scenario_location_from_point(&at, &point);
			if (at.cluster_index == NONE)
				continue;
			if (!any_side)
			{
				/* (rays from the point at its middle, at its origin - its middle is above its top, not in its geometry -,
				down and up: one meeting a front face of its own collision; the census's rays, h2_playtest.c) */
				int r;
				boolean facing = FALSE;

				for (r = 0; r < 4 && have_model && !facing; r++)
				{
					struct collision_model_test_vector_result hit;
					real_point3d const *target = r == 1 ? &object->object.position : &object->object.bounding_sphere_center;
					real_vector3d to;

					if (r < 2)
						to.i = 2.0f * (target->x - point.x), to.j = 2.0f * (target->y - point.y), to.k = 2.0f * (target->z - point.z);
					else
						to.i = 0.0f, to.j = 0.0f, to.k = (r == 2 ? -2.0f : 2.0f) * object->object.bounding_sphere_radius;
					if (to.i * to.i + to.j * to.j + to.k * to.k < 0.01f)
						continue;
					facing = collision_model_test_vector(&model, FLAG(_collision_test_front_facing_surfaces_bit), &point, &to, &hit);
				}
				if (!facing)
					continue;
			}
			*location = at;
			if (log)
				platform_log("h2 instances: %s at %.1f %.1f %.1f connected from %.1f %.1f %.1f (its %s, %s)", tag_get_name(object->definition_index),
					object->object.position.x, object->object.position.y, object->object.position.z, point.x, point.y, point.z,
					a == 0 ? "forward" : a == 1 ? "left" : a == 2 ? "up" : a == 3 ? "sphere's middle" : "origin", a >= 3 ? "itself" : sign < 0 ? "back" : "ahead");
			return;
		}
	}
	if (log)
		platform_log("h2 instances: %s at %.1f %.1f %.1f: no point in the open beside it facing its surfaces - outside the map",
			tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z);
}

/* an object made from a Halo 2 placement carries its placement's BSPs in
its unused scenery_idx word (game state: kept by checkpoints and saves):
the mark in the top byte, the BSPs in the low word, bit 16 set while the
switch rule below has it hidden, bits 17 and 18 its "cannot be activated"
and its invisibility from before that */
enum
{
	H2_PLACED_MARK = 0xB5000000UL,
	H2_PLACED_MARK_MASK = 0xFF000000UL,
	H2_PLACED_HIDDEN = 1UL << 16,
	H2_PLACED_WAS_INACTIVE = 1UL << 17,
	H2_PLACED_WAS_INVISIBLE = 1UL << 18,
};

void h2_campaign_placement_made(
	struct scenario_object_datum const *placement,
	long object_index)
{
	unsigned short bsps;
	struct object_datum *object;

	if (object_index == NONE || getenv("HALO_H2_BSP_HIDE_OLD") || !h2_campaign_placement_bsps(placement, &bsps) ||
		!(object = object_try_and_get(object_index)))
	{
		return;
	}
	object->object.scenery_idx = (long)(H2_PLACED_MARK | bsps);
}

/* (the BSP switch rule above) a unit a player is in, or one of its children's or
its children's children's */
static boolean h2_campaign_object_has_player(
	long object_index,
	short depth)
{
	struct object_datum *object = object_try_and_get(object_index);
	long child;

	if (!object)
		return FALSE;
	if (TEST_FLAG(_object_mask_unit, object->object.type) &&
		((struct unit_datum *)object)->unit.player_index != NONE)
	{
		return TRUE;
	}
	for (child = object->object.first_child_object_index; child != NONE && depth < 8; )
	{
		struct object_datum *c = object_try_and_get(child);

		if (!c)
			break;
		if (h2_campaign_object_has_player(child, (short)(depth + 1)))
			return TRUE;
		child = c->object.next_object_index;
	}
	return FALSE;
}

/* Halo 2's structure BSP switch for the placed objects (not yet confirmed): each placed
object with no parent stays when its BSP policy says so ("its own" - the
origin BSP -, "manual" - the manual BSPs -; "any" stays, h2_level.c's bit
15 - its cluster test is not made: it always stays here) or a player is in
it; else it goes: one of Halo 2's persistent kinds (mask 0x199f: bipeds, vehicles, weapons, equipment, garbage, machines, controls,
crates, creatures) is hidden - deactivated and taken off the map - and comes
back when its BSP is loaded again. Hidden
here as this engine hides an object and keeps it on the map (its moves
take it off and put it back, object_set_position): invisible (not drawn,
met by no collision test - collisions.c), deactivated and kept so. This
engine made them once and kept them in every BSP: 08b's two walkways
(control_walkway, origin BSP 2, a structure placement) stood over the boss
room's bridge (BSP 3) 0.37 wu above its floor - Johnson knelt on one and
his beam met its deck. Halo 2's other kinds (light fixtures, sound
scenery) it deletes and places again; left as they were here. Scenery is
this engine's own rule (removed and placed by BSP, object_types.c).
HALO_H2_BSP_HIDE_OLD=1: none hidden, as before */
void h2_campaign_bsp_switched(
	short structure_bsp_index)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long hidden = 0, shown = 0;

	if (!h2_rules_level() || structure_bsp_index < 0 || structure_bsp_index >= 15 || getenv("HALO_H2_BSP_HIDE_OLD"))
		return;
	object_iterator_new(&iterator, NONE, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long object_index = iterator.index;
		unsigned long mark = (unsigned long)object->object.scenery_idx;
		unsigned short bsps = (unsigned short)(mark & 0xFFFF);
		boolean stays;

		if ((mark & H2_PLACED_MARK_MASK) != H2_PLACED_MARK || object->object.parent_object_index != NONE ||
			!TEST_FLAG(FLAG(_object_type_biped) | FLAG(_object_type_vehicle) | FLAG(_object_type_weapon) |
				FLAG(_object_type_equipment) | FLAG(_object_type_garbage) | FLAG(_object_type_machine) |
				FLAG(_object_type_control), object->object.type))
		{
			continue;
		}
		stays = TEST_FLAG(bsps, structure_bsp_index) || (bsps & H2_CAMPAIGN_PLACEMENT_STAYS) ||
			h2_campaign_object_has_player(object_index, 0);
		if (mark & H2_PLACED_HIDDEN)
		{
			if (!stays)
				continue;
			/* (back) */
			if (!(mark & H2_PLACED_WAS_INACTIVE))
				SET_FLAG(object->object.flags, _object_cannot_be_activated_bit, FALSE);
			if (!(mark & H2_PLACED_WAS_INVISIBLE))
				object_set_visibility(object_index, TRUE);
			mark &= ~(H2_PLACED_HIDDEN | H2_PLACED_WAS_INACTIVE | H2_PLACED_WAS_INVISIBLE);
			object->object.scenery_idx = (long)mark;
			object_activate(object_index);
			shown++;
		}
		else if (!stays)
		{
			/* (gone: a persistent kind) */
			if (TEST_FLAG(object->object.flags, _object_cannot_be_activated_bit))
				mark |= H2_PLACED_WAS_INACTIVE;
			if (TEST_FLAG(object->object.flags, _object_invisible_bit))
				mark |= H2_PLACED_WAS_INVISIBLE;
			object->object.scenery_idx = (long)(mark | H2_PLACED_HIDDEN);
			object_set_visibility(object_index, FALSE);
			object_deactivate(object_index);
			SET_FLAG(object->object.flags, _object_cannot_be_activated_bit, TRUE);
			hidden++;
			if (getenv("HALO_H2_DEBUG"))
				platform_log("h2 placements: bsp %d: %s hidden (its BSPs %x)", (int)structure_bsp_index,
					tag_get_name(object->definition_index), (unsigned)bsps);
		}
	}
	if (hidden || shown)
		platform_log("h2 placements: bsp %d: %ld placed objects hidden, %ld back (Halo 2's switch rule)", (int)structure_bsp_index,
			hidden, shown);
}

short h2_campaign_structure_bsp_index(
	char const *name)
{
	struct scenario *scenario = global_scenario_index != NONE ? global_scenario_get() : NULL;
	short index;

	if (!scenario || !name || !*name)
		return NONE;
	/* (a script's string may come quoted) */
	if (*name == '"')
		name++;
	for (index = 0; index < scenario->structure_bsp_references.count && index < MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO; index++)
	{
		struct scenario_structure_bsp_reference *reference = TAG_BLOCK_GET_ELEMENT(
			&scenario->structure_bsp_references, index, struct scenario_structure_bsp_reference);
		char const *tag_name = reference->structure_bsp.index != NONE ? tag_get_name(reference->structure_bsp.index) : NULL;
		char const *last;
		size_t length = strlen(name);

		if (!tag_name)
			continue;
		last = strrchr(tag_name, '\\');
		last = last ? last + 1 : tag_name;
		if (length && name[length - 1] == '"')
			length--;
		if (strlen(last) == length && !strncasecmp(last, name, length))
			return index;
	}

	return NONE;
}

boolean h2_campaign_switch_bsp_by_name(
	char const *name)
{
	short index = h2_campaign_structure_bsp_index(name);

	if (index == NONE)
	{
		error(_error_silent, "switch_bsp_by_name: this level has no structure bsp named '%s'", name ? name : "");
		return FALSE;
	}
	scenario_switch_structure_bsp(index);

	return TRUE;
}

/* ---------- a campaign level's scripts' functions (h2_scripts.c calls
them by name: h2_campaign_natives) */

#include "h2_scripts.h"
#include "h2_hud.h"
#include "h2_cache.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "hs/hs.h"
#include "memory/data.h"

#include <stdio.h>
#include <stdlib.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
long *hs_runtime_arguments_evaluate_all(long thread_index, short maximum, short *count, boolean initialize);
void hs_return(long thread_index, long value);
void hud_activate_nav_point_with_object(short nav_index, long player_index, long object_index, float vertical_offset);
void hud_activate_nav_point_with_flag(short nav_index, long player_index, short flag_index, float vertical_offset);
void hud_deactivate_nav_point_with_object(long player_index, long object_index);
void hud_deactivate_nav_point_with_flag(long player_index, short flag_index);
void hud_unit_activate_nav_point_with_object(short nav_index, long unit_index, long object_index, float vertical_offset);
void hud_unit_activate_nav_point_with_flag(short nav_index, long unit_index, short flag_index, float vertical_offset);
void hud_unit_deactivate_nav_point_with_object(long unit_index, long object_index);
void hud_unit_deactivate_nav_point_with_flag(long unit_index, short flag_index);
void hud_port_activate_nav_point_with_position(short nav_index, long position_index, float vertical_offset);
void hud_port_deactivate_nav_point_with_position(long position_index);

enum
{
	MAXIMUM_NAV_POINT_POSITIONS = 64,
};

/* the points scripts' nav points stand at (breadcrumbs_activate_team_nav_
point_position), by name: a nav point's reference is its index here. Kept
for the level (not game state: a name always stands for the same point,
so a revert finds its nav points' points here) */
static struct
{
	long scenario_index;
	short count;
	struct { char name[32]; real_point3d point; } points[MAXIMUM_NAV_POINT_POSITIONS];
	short logged;
} h2_nav;

union h2_campaign_value
{
	long l;
	short s;
	boolean b;
	real r;
};

static short value_short(long a) { union h2_campaign_value v; v.l = a; return v.s; }
static real value_real(long a) { union h2_campaign_value v; v.l = a; return v.r; }
static boolean value_boolean(long a) { union h2_campaign_value v; v.l = a; return v.b; }

/* (render_epoch.c: changes with every map and game state replaced) */
extern unsigned long halo_map_generation;

static void nav_points_for_level(void)
{
	static unsigned long generation;

	/* (the map's generation too: consecutive maps' scenarios can have the same tag index) */
	if (h2_nav.scenario_index != global_scenario_index || generation != halo_map_generation)
	{
		memset(&h2_nav, 0, sizeof(h2_nav));
		h2_nav.scenario_index = global_scenario_index;
		generation = halo_map_generation;
	}
}

boolean h2_campaign_nav_point_position(long index, real_point3d *position)
{
	nav_points_for_level();
	if (index < 0 || index >= h2_nav.count)
		return FALSE;
	*position = h2_nav.points[index].point;
	return TRUE;
}

/* a navpoint argument (Halo 2's: the HUD globals' waypoint arrow's index,
or its name's string id) as the level's HUD file's waypoint arrow */
static short navpoint_index(long value, char const *function)
{
	short count = h2_hud_waypoint_count(), index = NONE;
	short s = value_short(value);

	if (s >= 0 && s < count && (value & 0xFFFF0000UL) == 0)
		index = s;
	else
	{
		struct h2_cache *cache = h2_scripts_cache();
		char name[64];

		if (cache && h2_cache_string(cache, (unsigned long)value, name, sizeof(name)))
			index = h2_hud_waypoint_index(name);
	}
	if (h2_nav.logged++ < 16 || getenv("HALO_H2_NAV_LOG"))
		platform_log("h2 nav point: %s navpoint %08lx -> waypoint arrow %d (of %d)", function, (unsigned long)value, (int)index, (int)count);
	return index != NONE ? index : 0;
}

/* the point named name's index, added if new (NONE: no room) */
static long nav_point_position_index(char const *name, real_point3d const *point)
{
	short i;

	nav_points_for_level();
	for (i = 0; i < h2_nav.count; i++)
	{
		if (!strncmp(h2_nav.points[i].name, name, sizeof(h2_nav.points[i].name) - 1))
		{
			if (point)
				h2_nav.points[i].point = *point;
			return i;
		}
	}
	if (!point || h2_nav.count >= MAXIMUM_NAV_POINT_POSITIONS)
		return NONE;
	snprintf(h2_nav.points[h2_nav.count].name, sizeof(h2_nav.points[0].name), "%s", name);
	h2_nav.points[h2_nav.count].point = *point;
	return h2_nav.count++;
}

/* whether the scripts' nav points are shown: not, as the Xbox's Halo 2 never
shows one in its campaign (its comparison, every level: no waypoint, no
marker); HALO_H2_NAV_POINTS=1 shows them (tests) - logged once a level */
static boolean nav_points_shown(char const *function)
{
	static long logged_scenario = NONE;
	char const *setting = getenv("HALO_H2_NAV_POINTS");

	if (setting && !strcmp(setting, "1"))
		return TRUE;
	if (logged_scenario != global_scenario_index)
	{
		logged_scenario = global_scenario_index;
		platform_log("h2 campaign: %s: nav points not shown, as the Xbox's (HALO_H2_NAV_POINTS=1 shows them)", function);
	}
	return FALSE;
}

/* (activate_team_nav_point_object, breadcrumbs_activate_team_nav_point_object
<navpoint> <team> <object> <real>; _flag the same with a cutscene flag): the
local players' (a campaign's players are its one team: every local
player's, whatever team the script names) */
static void activate_team_nav_point(long thread_index, boolean initialize, boolean flag, char const *name)
{
	short count;
	long *a = hs_runtime_arguments_evaluate_all(thread_index, 4, &count, initialize);

	if (!a)
		return;
	if (count == 4 && nav_points_shown(name))
	{
		short nav = navpoint_index(a[0], name);

		struct data_iterator iterator;
		struct player_datum *player;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (player->local_player_index == NONE)
				continue;
			if (flag)
			{
				if (value_short(a[2]) >= 0)
					hud_activate_nav_point_with_flag(nav, iterator.datum_index, value_short(a[2]), value_real(a[3]));
			}
			else if (a[2] != NONE)
				hud_activate_nav_point_with_object(nav, iterator.datum_index, a[2], value_real(a[3]));
		}
	}
	hs_return(thread_index, 0);
}

H2_ALIGN static void activate_team_nav_point_object_evaluate(short function_index, long thread_index, boolean initialize)
{
	activate_team_nav_point(thread_index, initialize, FALSE, "activate_team_nav_point_object");
	(void)function_index;
}

H2_ALIGN static void activate_team_nav_point_flag_evaluate(short function_index, long thread_index, boolean initialize)
{
	activate_team_nav_point(thread_index, initialize, TRUE, "activate_team_nav_point_flag");
	(void)function_index;
}

/* (deactivate_team_nav_point_object / _flag, breadcrumbs_deactivate_... <team>
<object or flag>) */
static void deactivate_team_nav_point(long thread_index, boolean initialize, boolean flag)
{
	short count;
	long *a = hs_runtime_arguments_evaluate_all(thread_index, 2, &count, initialize);

	if (!a)
		return;
	if (count == 2)
	{
		struct data_iterator iterator;
		struct player_datum *player;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (player->local_player_index == NONE)
				continue;
			if (flag)
				hud_deactivate_nav_point_with_flag(iterator.datum_index, value_short(a[1]));
			else if (a[1] != NONE)
				hud_deactivate_nav_point_with_object(iterator.datum_index, a[1]);
		}
	}
	hs_return(thread_index, 0);
}

H2_ALIGN static void deactivate_team_nav_point_object_evaluate(short function_index, long thread_index, boolean initialize)
{
	deactivate_team_nav_point(thread_index, initialize, FALSE);
	(void)function_index;
}

H2_ALIGN static void deactivate_team_nav_point_flag_evaluate(short function_index, long thread_index, boolean initialize)
{
	deactivate_team_nav_point(thread_index, initialize, TRUE);
	(void)function_index;
}

/* (activate_nav_point_object / _flag <navpoint> <unit> <object or flag>
<real>; deactivate_nav_point_object / _flag <unit> <object or flag>): a
player's unit's */
static void unit_nav_point(long thread_index, boolean initialize, boolean activate, boolean flag)
{
	short count;
	long *a = hs_runtime_arguments_evaluate_all(thread_index, activate ? 4 : 2, &count, initialize);

	if (!a)
		return;
	if (activate && count == 4 && a[1] != NONE && nav_points_shown("activate_nav_point"))
	{
		short nav = navpoint_index(a[0], "activate_nav_point");

		if (flag)
			hud_unit_activate_nav_point_with_flag(nav, a[1], value_short(a[2]), value_real(a[3]));
		else if (a[2] != NONE)
			hud_unit_activate_nav_point_with_object(nav, a[1], a[2], value_real(a[3]));
	}
	else if (!activate && count == 2 && a[0] != NONE)
	{
		if (flag)
			hud_unit_deactivate_nav_point_with_flag(a[0], value_short(a[1]));
		else if (a[1] != NONE)
			hud_unit_deactivate_nav_point_with_object(a[0], a[1]);
	}
	hs_return(thread_index, 0);
}

H2_ALIGN static void activate_nav_point_object_evaluate(short function_index, long thread_index, boolean initialize)
{
	unit_nav_point(thread_index, initialize, TRUE, FALSE);
	(void)function_index;
}

H2_ALIGN static void activate_nav_point_flag_evaluate(short function_index, long thread_index, boolean initialize)
{
	unit_nav_point(thread_index, initialize, TRUE, TRUE);
	(void)function_index;
}

H2_ALIGN static void deactivate_nav_point_object_evaluate(short function_index, long thread_index, boolean initialize)
{
	unit_nav_point(thread_index, initialize, FALSE, FALSE);
	(void)function_index;
}

H2_ALIGN static void deactivate_nav_point_flag_evaluate(short function_index, long thread_index, boolean initialize)
{
	unit_nav_point(thread_index, initialize, FALSE, TRUE);
	(void)function_index;
}

/* (breadcrumbs_activate_team_nav_point_position <navpoint> <team> <x> <y>
<z> <name> <real>) */
H2_ALIGN static void activate_team_nav_point_position_evaluate(short function_index, long thread_index, boolean initialize)
{
	short count;
	long *a = hs_runtime_arguments_evaluate_all(thread_index, 7, &count, initialize);

	if (!a)
		return;
	if (count == 7 && a[5] && nav_points_shown("breadcrumbs_activate_team_nav_point_position"))
	{
		real_point3d point;
		long index;

		point.x = value_real(a[2]);
		point.y = value_real(a[3]);
		point.z = value_real(a[4]);
		index = nav_point_position_index((char const *)xbox_pointer(a[5]), &point);
		if (index != NONE)
			hud_port_activate_nav_point_with_position(navpoint_index(a[0], "breadcrumbs_activate_team_nav_point_position"), index,
				value_real(a[6]));
	}
	hs_return(thread_index, 0);
	(void)function_index;
}

/* (breadcrumbs_deactivate_team_nav_point <team> <name>) */
H2_ALIGN static void deactivate_team_nav_point_position_evaluate(short function_index, long thread_index, boolean initialize)
{
	short count;
	long *a = hs_runtime_arguments_evaluate_all(thread_index, 2, &count, initialize);

	if (!a)
		return;
	if (count == 2 && a[1])
	{
		long index = nav_point_position_index((char const *)xbox_pointer(a[1]), NULL);

		if (index != NONE)
			hud_port_deactivate_nav_point_with_position(index);
	}
	hs_return(thread_index, 0);
	(void)function_index;
}

/* (unit_add_equipment <unit> <starting profile> <reset> <primary>) a
player's unit given the starting profile's weapons and grenades
(players.c player_add_equipment: the level's profiles are Halo 2's, in its
order - h2_level.c); a unit not a player's is left as it is */
H2_ALIGN static void unit_add_equipment_evaluate(short function_index, long thread_index, boolean initialize)
{
	short count;
	long *a = hs_runtime_arguments_evaluate_all(thread_index, 4, &count, initialize);

	if (!a)
		return;
	if (count >= 3 && a[0] != NONE && global_scenario_index != NONE)
	{
		short profile = value_short(a[1]);
		struct scenario *scenario = global_scenario_get();
		struct object_datum *object = object_try_and_get_and_verify_type(a[0], _object_mask_unit);

		if (object && profile >= 0 && profile < scenario->starting_profiles.count &&
			player_index_from_unit_index(a[0]) != NONE)
		{
			player_add_equipment(a[0], profile, value_boolean(a[2]));
			platform_log("h2 campaign: unit_add_equipment: starting profile %d given (reset %d)", (int)profile, (int)value_boolean(a[2]));
		}
	}
	hs_return(thread_index, 0);
	(void)function_index;
}

static struct h2_scripts_native const campaign_natives[] =
{
	{ "unit_add_equipment", _hs_type_void, unit_add_equipment_evaluate, NONE, { 0 } },
	{ "activate_team_nav_point_object", _hs_type_void, activate_team_nav_point_object_evaluate, NONE, { 0 } },
	{ "activate_team_nav_point_flag", _hs_type_void, activate_team_nav_point_flag_evaluate, NONE, { 0 } },
	{ "breadcrumbs_activate_team_nav_point_object", _hs_type_void, activate_team_nav_point_object_evaluate, NONE, { 0 } },
	{ "breadcrumbs_activate_team_nav_point_flag", _hs_type_void, activate_team_nav_point_flag_evaluate, NONE, { 0 } },
	{ "deactivate_team_nav_point_object", _hs_type_void, deactivate_team_nav_point_object_evaluate, NONE, { 0 } },
	{ "deactivate_team_nav_point_flag", _hs_type_void, deactivate_team_nav_point_flag_evaluate, NONE, { 0 } },
	{ "breadcrumbs_deactivate_team_nav_point_object", _hs_type_void, deactivate_team_nav_point_object_evaluate, NONE, { 0 } },
	{ "breadcrumbs_deactivate_team_nav_point_flag", _hs_type_void, deactivate_team_nav_point_flag_evaluate, NONE, { 0 } },
	{ "activate_nav_point_object", _hs_type_void, activate_nav_point_object_evaluate, NONE, { 0 } },
	{ "activate_nav_point_flag", _hs_type_void, activate_nav_point_flag_evaluate, NONE, { 0 } },
	{ "deactivate_nav_point_object", _hs_type_void, deactivate_nav_point_object_evaluate, NONE, { 0 } },
	{ "deactivate_nav_point_flag", _hs_type_void, deactivate_nav_point_flag_evaluate, NONE, { 0 } },
	{ "breadcrumbs_activate_team_nav_point_position", _hs_type_void, activate_team_nav_point_position_evaluate, NONE, { 0 } },
	{ "breadcrumbs_deactivate_team_nav_point", _hs_type_void, deactivate_team_nav_point_position_evaluate, NONE, { 0 } },
};

H2_ALIGN struct h2_scripts_native const *h2_campaign_natives(
	long *count)
{
	*count = (long)NUMBEROF(campaign_natives);
	return campaign_natives;
}

/* Halo 2's campaign in order (its maps' names: no 02, which Halo 2 cut; Uprising
(08a) comes before High Charity (07b)) */
static char const *const h2_campaign_levels[] =
{
	"00a_introduction", "01a_tutorial", "01b_spacestation", "03a_oldmombasa", "03b_newmombasa", "04a_gasgiant",
	"04b_floodlab", "05a_deltaapproach", "05b_deltatowers", "06a_sentinelwalls", "06b_floodzone", "07a_highcharity",
	"08a_deltacliffs", "07b_forerunnership", "08b_deltacontrol",
};

long h2_campaign_level_count(
	void)
{
	return (long)NUMBEROF(h2_campaign_levels);
}

char const *h2_campaign_level_name(
	long index)
{
	return index >= 0 && index < (long)NUMBEROF(h2_campaign_levels) ? h2_campaign_levels[index] : NULL;
}

#include "../../include/halo_port_features.h"

/* (port) the length of a level's name less an MCC Workshop item's "@<item
id>" (h2_workshop_maps.h): an item's 04a_gasgiant is the campaign's
04a_gasgiant, the level its own scripts play */
static size_t h2_campaign_name_length(
	char const *last)
{
	char const *at = strrchr(last, '@');
	size_t k;

	if (!at || at == last || !at[1])
		return strlen(last);
	for (k = 1; at[k]; k++)
	{
		if (at[k] < '0' || at[k] > '9')
			return strlen(last);
	}
	return (size_t)(at - last);
}

long h2_campaign_level_index(
	char const *map_name)
{
	char const *last;
	size_t length;
	short k;

	if (!map_name)
		return NONE;
	/* (a scenario's path, a tag's name - "h2\\03a_oldmombasa" -, or the level's name) */
	last = strrchr(map_name, '\\');
	last = last ? last + 1 : map_name;
	length = h2_campaign_name_length(last);
	for (k = 0; k < (short)NUMBEROF(h2_campaign_levels); k++)
	{
		if (strlen(h2_campaign_levels[k]) == length && !strncasecmp(last, h2_campaign_levels[k], length))
			return k;
	}

	return NONE;
}

char const *h2_campaign_next_level(
	char const *map_name)
{
	static char next[128];
	char const *last;
	size_t length;
	short k;

	if (!map_name)
		return NULL;
	last = strrchr(map_name, '\\');
	last = last ? last + 1 : map_name;
	length = h2_campaign_name_length(last);
	for (k = 0; k + 1 < (short)NUMBEROF(h2_campaign_levels); k++)
	{
		if (strlen(h2_campaign_levels[k]) == length && !strncasecmp(last, h2_campaign_levels[k], length))
		{
#if HALO_MCC
			int steam_workshop_item_map(const char *item_id, const char *stem, int cut, char *path, unsigned long size);
			char item[1024];

			/* (as the Halo 2 menus start a level: its scenario's path; an
			MCC Workshop item's level's next its item's when it has one) */
			if (last[length] == '@' && strlen(last + length) + strlen(h2_campaign_levels[k + 1]) < 32 &&
				steam_workshop_item_map(last + length + 1, h2_campaign_levels[k + 1], 0, item, sizeof(item)) == 1)
			{
				snprintf(next, sizeof(next), "scenarios\\solo\\%s%s\\%s%s", h2_campaign_levels[k + 1], last + length,
					h2_campaign_levels[k + 1], last + length);
				return next;
			}
#endif
			snprintf(next, sizeof(next), "scenarios\\solo\\%s\\%s", h2_campaign_levels[k + 1], h2_campaign_levels[k + 1]);
			return next;
		}
	}

	return NULL;
}

/* (scenario.c) a Halo 2 trigger volume attached to an object's node (h2_level.c
writes the object name at its unused 0x26 and the node name's string id at
0x28): that node's matrix now, NULL while the object is not there. The node
is found by name in the object's model once a map */
#include "h2_cache.h"
#include "h2_scripts.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"

real_matrix4x3 const *h2_trigger_volume_node_matrix(
	short trigger_volume_index)
{
	enum { MAXIMUM_VOLUMES = 1024 };
	static void const *scenario_seen;
	static short nodes[MAXIMUM_VOLUMES];
	struct scenario *scenario = global_scenario_get();
	struct scenario_trigger_volume const *volume;
	short name_index;
	long object_index;

	if (!scenario || trigger_volume_index < 0 || trigger_volume_index >= scenario->trigger_volumes.count ||
		trigger_volume_index >= MAXIMUM_VOLUMES)
	{
		return NULL;
	}
	if (scenario_seen != scenario)
	{
		short k;

		scenario_seen = scenario;
		for (k = 0; k < MAXIMUM_VOLUMES; k++)
			nodes[k] = -2;
	}
	volume = TAG_BLOCK_GET_ELEMENT(&scenario->trigger_volumes, trigger_volume_index, struct scenario_trigger_volume);
	name_index = *(short const *)(volume->unused + 2);
	if (name_index < 0 || name_index >= scenario->object_names.count ||
		(object_index = object_index_from_name_index(name_index)) == NONE || !object_try_and_get(object_index))
	{
		return NULL;
	}
	if (nodes[trigger_volume_index] == -2)
	{
		struct object_definition *definition = object_definition_get(object_get(object_index)->definition_index);
		struct model *model = definition->object.model.index != NONE ? model_definition_get(definition->object.model.index) : NULL;
		char node_name[64];
		short n;

		nodes[trigger_volume_index] = 0;
		if (model && h2_scripts_cache() &&
			h2_cache_string(h2_scripts_cache(), *(unsigned long const *)(volume->unused + 4), node_name, sizeof(node_name)))
		{
			for (n = 0; n < model->nodes.count; n++)
			{
				if (!strcasecmp(TAG_BLOCK_GET_ELEMENT(&model->nodes, n, struct model_node)->name, node_name))
					nodes[trigger_volume_index] = n;
			}
		}
	}
	return object_get_node_matrix(object_index, nodes[trigger_volume_index]);
}
