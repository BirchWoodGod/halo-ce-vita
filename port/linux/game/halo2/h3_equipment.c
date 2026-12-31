/*
H3_EQUIPMENT.C

port: Halo 3's equipment picked up, carried and deployed on a Halo 3 level
(h3_equipment.h).

What is read of the player's map (MCC's layouts; the field names are the
H3EK's own tag files' - they describe themselves -, the offsets found by
their values in the retail guardian.map):
- equipment ('eqip'): the object's bounding radius 4, its model 0x34, the
  multiplayer object block 0xE0 (its spawn time a short at 8); duration
  0x18C, phantom volume activation time 0x190, charges 0x194, flags 0x196
  (bit 0 pathfinding obstacle, 1 gravity lift collision group, 3 protects
  parent from AOE), danger radius 0x198, awareness time 0x1A0; the spawner
  block 0x1BC (spawned object 0, spawn radius 0x20, spawn z offset 0x24,
  spawn area radius 0x28, spawn velocity 0x2C); the proximity mine block
  0x1C8 (explosion effect 0, explosion damage effect 0x10, arm time 0x20,
  self destruct time 0x24, trigger time 0x28, trigger velocity 0x2C); the
  motion tracker noise block 0x1D4 (arm time 0, noise radius 4, noise count
  8, flash radius 0xC); the tree of life block 0x204; the chud interface
  0x21C;
- physics model ('phmo', the model's at hlmt 0x30): phantom types 0x34 (0x68:
  flags 0, centre acceleration 0x20 and its most speed 0x24, axis
  acceleration 0x28 and speed 0x2C, direction acceleration 0x30 and speed
  0x34), materials 0x64 (0xC: name 0, phantom type a short at 8), spheres
  0x70 (0xA0: material a short at 4, radius 0x40, translation 0x90), pills
  0x88 (0x70: material 4, radius 0x40, bottom 0x50, top 0x60);
- damage effect ('jpt!'): radius 0 and 4, core radius 0x18, damage 0x1C
  (lower), 0x20 (upper), instantaneous acceleration 0x40, EMP radius 0x6C;
- collision model ('coll', hlmt 0x10): the bubble's sphere from its BSPs'
  vertices (regions 0x20, 0x10 each; permutations 4, 0x28 each; BSPs 4,
  0x64 each; vertices the eighth block, 0x10 each; a permutation's BSPs at 4).

What each deployed object does, and where its numbers are from:
- its life: it works until the proximity mine block's self destruct time
  (then its explosion, where that block names a damage effect) and is gone
  when the equipment's duration is up. The tag test (objects dropped with
  its drop command, frames timed, +-0.2 s): the bubble shield's collapse
  begins 20.2 s after it appears and it is gone by 21.3 (self destruct 20,
  duration 21); the regenerator shuts down at 15.2 (15) and is gone by 16
  (16); the power drainer explodes at 6.5 (6.5);
- deployable cover: its collision model (h3_level.c makes it the object's);
- bubble shield: a sphere (the collision model's: 1.53 world units about a
  point 0.09 over the device) no projectile crosses (projectiles.c asks
  h3_equipment_projectile_line) and no explosion reaches across (damage.c
  asks h3_equipment_shields); units walk through;
- regenerator: a unit in its physics model's phantom sphere (2.2) has no
  shield stun: its shields recharge at once, at its own rate. The tag test:
  0.52 of the shields a second in the regenerator, 0.53 a second in a plain
  recharge - the same rate, no number of the regenerator's own;
- power drainer: its effect's damage (powerdrain_field: 3 to 1.5 points
  from the core radius 1.5 to 3.0) taken from the shields of every unit in
  reach every sixtieth of a second, from 1.2 s after it appears (the
  effect's first events: 1 s, then a delay of 0.2 s). The tag test: 0.61 of
  a Spartan's shields gone in 0.25 s (3 points sixty times a second of 70:
  0.64); then its explosion (40..80 points, 1.25..1.75);
- trip mine: armed after the arm time (1 s); a biped in its phantom sphere
  (0.75) or a vehicle in the other (1.75) moving faster than the trigger
  velocity (1.25 world units a second) for the trigger time (0.1 s) sets it
  off: its explosion (70..160 points, 2..3.5);
- grav lift: after the phantom volume activation time (0.5 s) a unit in its
  phantom pill (0.4 wide, 0.33 to 1.83 above it) is accelerated along the
  lift's up by the phantom type's direction acceleration (16 world units a
  second squared) up to its speed (4), and toward its axis (0.8, 0.8);
- radar jammer: after its arm time (1 s) a player within the noise radius
  (20) has the noise count (20) of false contacts on the motion sensor;
- its own effects: its object attachments' effects (the bubble's spark
  burst and core, the grav lift's beam and glow, the regenerator's green
  pulse, the power drainer's blue field, the flare's rays; obje 0xBC) and its
  creation effect, made by h3_effects.inc ("h3\\<the effect's name>"),
  played on it as it appears at its Halo 3 render model's markers (read
  here: the made object has none; a location no marker names is its origin,
  facing up). An effect that loops (the grav lift's: its loop start) is
  played once and then its loop alone ("... loop", made too) again each time
  it ends, while it works; at its self destruct time they stop. The trip
  mine and the jammer have no effect attachments (their lights and sounds
  only). HALO_H3_EQUIPMENT_FX=0: none made or played (as before);
- flare: its look is an area screen effect (reach 20, 5 s, an exposure
  boost of 5 stops, desaturation 0.65, gamma, each along a curve of
  distance, time and angle) this renderer has no pass for and whose curves
  are not read. With HALO_H3_EQUIPMENT_FLARE=1 (off by default: a stand-in)
  a player within its reach has a white screen flash of 1 - 2^-(stops x (1 -
  distance / reach)) for its lifetime.

Not Halo 3's, stated: a deployed object flies as a point under this
engine's gravity and stops where it first meets the level (no bounce, no
roll: Halo 3's is a rigid body); it stands upright; it cannot be shot or
destroyed; its sounds are not made; AI does not use equipment. (The power
drainer's field stalls the vehicles in it: h3_vehicle_stall.c.) (its model's animations are
played - h3e_animate -: shut while it flies, its deploy as it lands - the
bubble's legs and arms open, the grav lift unfolds -, then its emitting
loop. The bubble's dome - its model's "physical" region, on a node
h3_level.c adds - is hidden while it flies, grows over half a second as it
lands and, at its self destruct time, collapses in a quarter second (a made
"any:collapse": Halo 3's graph has none; its effect's sphere particles do it
there); its sphere to projectiles grows with it. HALO_H3_BUBBLE_DOME=0: the
dome whole throughout, as before.) The bubble is, to a projectile, a surface of this engine's
force field material: what the projectile does there (ends, bounces) is its
own response to that material.

In a network game the host decides (pass 23; before it each machine played
its own, and a joiner's bubble could stand where the host had none): the
pickups taken and back, what each player carries, each deploy - a joiner's
button reaches the host with its input, as every button does -, where the
deployed object flies and lands, a mine set off, each explosion and each end.
The host tells its clients (_distributed_message_h3_equipment, "the network"
below); a client that has heard its host decides none of these and follows:
its pickups, its players' carried kinds and its deployed objects are made,
moved and ended on the host's word, and what a deployed object does to the
units by it (the lift's push, its own effects and animations) runs on its
copy. The host deals every equipment explosion itself, whoever deployed it
(a client's report of one is not a weapon's, and was refused), and takes no
client's hit that crosses one of its bubbles. A host without the message (an
older build) is not heard: its client plays its own, as before; an older
client drops the kind and plays its own, as before. The deployable cover's
damage is each machine's own still. HALO_H3_EQUIPMENT_NET=0: nothing sent,
nothing followed (as before).
*/

#include "cseries.h"
#include "h3_equipment.h"
#include "h3_grenades.h"
#include "h3_gameplay.h"
#include "h3_campaign.h"
#include "h3_anim.h"
#include "h2_make_state.h"
#include "made_bind.h"
#include "h3_import.h"

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)

#include "h3_cache.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/players.h"
#include "effects/effects.h"
#include "effects/player_effects.h"
#include "items/projectiles.h"
#include "items/projectile_definitions.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "memory/data.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "objects/scenery.h"
#include "models/model_animation_definitions.h"
#include "objects/object_definitions.h"
#include "models/model_definitions.h"
#include "physics/collisions.h"
#include "physics/physics.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "game/game_engine.h"
#include "h3_level.h"
#include "network_distributed.h"
#include "h3_vehicle_stall.h"
#include "h3_frame.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);
boolean network_game_distributed_client(void);
void network_damage_host_area(struct damage_data *damage, long ignore_object_index);
extern struct data_array *effect_data;

/* ---------- constants */

enum
{
	H3E_MAXIMUM_KINDS = 16,
	H3E_MAXIMUM_PICKUPS = 64,
	H3E_MAXIMUM_DEPLOYED = 24,
	H3E_MAXIMUM_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,  /* (every player the build can hold, not Halo 3's 16) */
	H3E_MAXIMUM_EFFECTS = 8,
	H3E_MAXIMUM_MARKERS = 24,

	H3E_EQIP_RADIUS = 0x4,
	H3E_EQIP_MODEL = 0x34,
	H3E_EQIP_MULTIPLAYER = 0xE0,
	H3E_EQIP_DURATION = 0x18C,
	H3E_EQIP_PHANTOM_TIME = 0x190,
	H3E_EQIP_CHARGES = 0x194,
	H3E_EQIP_FLAGS = 0x196,
	H3E_EQIP_DANGER_RADIUS = 0x198,
	H3E_EQIP_SPAWNER = 0x1BC,
	H3E_EQIP_MINE = 0x1C8,
	H3E_EQIP_NOISE = 0x1D4,
	H3E_EQIP_TREE = 0x204,

	H3E_FLAG_OBSTACLE = 1 << 0,
	H3E_FLAG_LIFT_GROUP = 1 << 1,
	H3E_FLAG_PROTECTS_FROM_AOE = 1 << 3,

	/* (the power drainer's effect: its damage every sixtieth of a second;
	its first events' second and their delay before it: the effect tag's) */
	H3E_FIELD_HITS_A_SECOND = 60
};
#define H3E_FIELD_BEGINS 1.2f

/* ---------- structures */

struct h3e_damage
{
	boolean valid;
	float radius[2], core, lower, upper, acceleration, emp_radius;
};

struct h3e_kind
{
	long pickup_tag;                 /* (the cache's) */
	char name[48];                   /* the deployed object's ("bubbleshield") */
	char pickup_name[48];            /* the pickup's ("bubbleshield_equipment": the HUD's key) */
	char made[2][40];                /* the made tags: the pickup's, the deployed object's */
	unsigned long made_group[2];
	long made_tag[2];                /* (found as the level is played; NONE: not made) */
	float made_radius[2];
	short spawn_seconds;
	/* the pickup's spawner */
	float spawn_radius, spawn_z, spawn_velocity;
	/* the deployed object */
	unsigned short flags;
	float duration, phantom_time, danger_radius;
	boolean mine;
	float arm_time, self_destruct, trigger_time, trigger_velocity;
	struct h3e_damage explosion, field;
	boolean noise;
	float noise_arm, noise_radius, noise_flash_radius;
	long noise_count;
	boolean tree;
	/* its physics model's phantoms: a sphere for bipeds ([0]) and one for
	vehicles ([1]; one sphere: both), the lift's pill and accelerations */
	float sphere_radius[2], sphere_centre[3];
	boolean lift;
	float pill_radius, pill_bottom[3], pill_top[3];
	float axis_acceleration, axis_speed, direction_acceleration, direction_speed;
	/* its area screen effect (found beside it): how far it reaches, how
	long, its exposure boost in stops (the flare's: 20, 5 s, 5) */
	float screen_distance, screen_lifetime, screen_exposure;
	/* the bubble's sphere */
	boolean bubble;
	float bubble_radius, bubble_centre[3];
	/* its own effects (h3_effects.inc made them, "h3\\<name>"): its
	attachments' (played as it appears; one that loops, its loop again while
	it works), its creation effect, its explosion's; NONE where not made */
	short effect_count;
	char effect_name[H3E_MAXIMUM_EFFECTS][96];
	long effect_tag[H3E_MAXIMUM_EFFECTS];
	long loop_tag[H3E_MAXIMUM_EFFECTS];      /* (its loop alone, "h3\\<name> loop": NONE, one that loops not) */
	/* its render model's markers where its effects play (the made object has
	none): the first "" - its origin, up -, then each (spaced names, in the
	object's space, its default pose) */
	short marker_count;
	char marker_name[H3E_MAXIMUM_MARKERS][32];
	real_point3d marker_point[H3E_MAXIMUM_MARKERS];
	real_vector3d marker_forward[H3E_MAXIMUM_MARKERS];
	char creation_name[96], explosion_name[96];
	long creation_tag, explosion_tag;
	char blast_name[96];             /* (its device's own small explosion as it is destroyed at its end) */
	long blast_tag;
	/* the deployable cover's shield, its model's (hlmt 0x88 new damage info, MCC's 0xA4 each):
	the body's and the shield's most vitality (45 and 200), the shield's stun (5 s) and recharge time
	(0.1 s), its depleted and recharging effects (fx\shield_collapse, fx\shield_recharge: h3_effects.inc
	makes them, "h3\<name>"); its render model's "shield" region and its "inactive" / "active"
	permutations (as the made model has them, by name: NONE where not) */
	float cover_body, cover_shield, cover_stun, cover_recharge;
	char cover_depleted_name[96], cover_recharging_name[96];
	long cover_depleted_tag, cover_recharging_tag;
	short cover_region, cover_inactive, cover_active;
};

struct h3e_pickup
{
	short kind;
	long object_index;               /* (NONE: taken) */
	real_point3d position;
	real_vector3d forward, up;
	long respawn_tick;               /* (NONE: never - one a player dropped) */
	boolean dropped;
};

struct h3e_deployed
{
	short kind;
	long object_index;
	long owner_unit_index;
	long born_tick;
	real_vector3d velocity;          /* (world units a tick) */
	boolean resting, exploded, effects_stopped, ended;
	boolean forced;                  /* (a test's "@equip setoff": set off as if someone moved by it) */
	short trigger_ticks;
	long effects[H3E_MAXIMUM_EFFECTS];   /* (its effects' indices, NONE) */
	short animation;                 /* (what its model plays - h3e_animate's H3E_ANIMATION_*) */
	long rest_tick;                  /* (when it came to rest - the bubble's dome grows from then) */
	/* (the deployable cover) its shield down (depleted, its collapse played), the shield's
	vitality last tick and the tick it last took damage (its stun counts from it) */
	boolean cover_set, cover_down;
	float cover_last_shield;
	long cover_hit_tick;
	/* (the network) the host's number for this deploy, which a client's copy has too */
	unsigned short net_id;
};

static struct
{
	boolean any, resolved;
	long serial;                     /* (a level's make) */
	short kind_count;
	struct h3e_kind kinds[H3E_MAXIMUM_KINDS];
	short pickup_count;
	struct h3e_pickup pickups[H3E_MAXIMUM_PICKUPS];
	struct h3e_deployed deployed[H3E_MAXIMUM_DEPLOYED];
	short carried[H3E_MAXIMUM_PLAYERS];      /* (a kind; NONE) */
	long carried_unit[H3E_MAXIMUM_PLAYERS];
	unsigned long buttons[H3E_MAXIMUM_PLAYERS];
	boolean want_deploy[H3E_MAXIMUM_PLAYERS];
	short bubbles;                   /* (deployed bubble shields alive) */
	unsigned short next_net_id;      /* (the network: the last deploy's number) */
	long base_damage_tag;            /* a loaded damage effect an explosion borrows */
} h3e;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3e);

static void h3e_cover_regions(struct h3e_kind *kind);
static boolean h3e_follows(void);
static void h3e_net_reset(boolean told_too);
static void h3e_net_ended(struct h3e_deployed const *d);
static void h3e_net_client_apply(void);

/* ---------- private code: settings, bytes */

static boolean h3e_setting_off_of(char const *value)
{
	return value && !atoi(value);
}

/* (a setting's text is read from the environment once, and again when the
settings change, by the line that asks: HALO_ENV_TICK. The name is a string
literal) */
#define h3e_setting_off(name) h3e_setting_off_of(HALO_ENV_TICK("" name))

static boolean h3e_log(void)
{
	return getenv("HALO_H3_EQUIPMENT_LOG") != NULL;
}

static char const *h3e_last_name(char const *path)
{
	char const *last = path ? strrchr(path, '\\') : NULL;

	return last ? last + 1 : path ? path : "";
}

/* ---------- private code: the level's make */

static void h3e_damage_read(struct h3_cache *cache, long tag, struct h3e_damage *damage)
{
	struct h3_cache_tag t;

	memset(damage, 0, sizeof(*damage));
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'jpt!' || !t.address)
		return;
	damage->radius[0] = h3_cache_readf(cache, t.address);
	damage->radius[1] = h3_cache_readf(cache, t.address + 4);
	damage->core = h3_cache_readf(cache, t.address + 0x18);
	damage->lower = h3_cache_readf(cache, t.address + 0x1C);
	damage->upper = h3_cache_readf(cache, t.address + 0x20);
	damage->acceleration = h3_cache_readf(cache, t.address + 0x40);
	damage->emp_radius = h3_cache_readf(cache, t.address + 0x6C);
	damage->valid = damage->radius[1] > 0.0f && damage->upper > 0.0f;
}

/* the deployed object's physics model's phantoms */
static void h3e_physics_read(struct h3_cache *cache, long model_tag, struct h3e_kind *kind)
{
	struct h3_cache_tag h, p;
	long type_count, material_count, count, i;
	unsigned long types, materials, elements;

	if (!h3_cache_tag_get(cache, model_tag, &h) || !h3_cache_tag_get(cache, h3_cache_reference(cache, h.address + 0x30), &p) ||
		p.group_tag != 'phmo' || !p.address)
	{
		return;
	}
	if (!h3_cache_block(cache, p.address + 0x34, 0x68, &type_count, &types))
		type_count = 0;
	if (!h3_cache_block(cache, p.address + 0x64, 0xC, &material_count, &materials))
		material_count = 0;
	if (h3_cache_block(cache, p.address + 0x70, 0xA0, &count, &elements))
	{
		for (i = 0; i < count; i++)
		{
			short material = h3_cache_read16(cache, elements + 0xA0 * i + 4);
			short type = material >= 0 && material < material_count ? h3_cache_read16(cache, materials + 0xC * material + 8) : NONE;
			char const *name = material >= 0 && material < material_count ?
				h3_cache_string(cache, h3_cache_read32(cache, materials + 0xC * material)) : "";
			float radius = h3_cache_readf(cache, elements + 0xA0 * i + 0x40);
			int k;

			if (type < 0 || type >= type_count || !(radius > 0.0f))
				continue;
			if (strstr(name, "vehicle"))
				kind->sphere_radius[1] = radius;
			else
			{
				kind->sphere_radius[0] = radius;
				for (k = 0; k < 3; k++)
					kind->sphere_centre[k] = h3_cache_readf(cache, elements + 0xA0 * i + 0x90 + 4 * k);
			}
		}
		if (kind->sphere_radius[1] <= 0.0f)
			kind->sphere_radius[1] = kind->sphere_radius[0];
	}
	if (h3_cache_block(cache, p.address + 0x88, 0x70, &count, &elements))
	{
		for (i = 0; i < count; i++)
		{
			short material = h3_cache_read16(cache, elements + 0x70 * i + 4);
			short type = material >= 0 && material < material_count ? h3_cache_read16(cache, materials + 0xC * material + 8) : NONE;
			float acceleration;
			int k;

			if (type < 0 || type >= type_count)
				continue;
			acceleration = h3_cache_readf(cache, types + 0x68 * type + 0x30);
			if (!(acceleration > 0.0f))
				continue;
			kind->lift = TRUE;
			kind->pill_radius = h3_cache_readf(cache, elements + 0x70 * i + 0x40);
			for (k = 0; k < 3; k++)
			{
				kind->pill_bottom[k] = h3_cache_readf(cache, elements + 0x70 * i + 0x50 + 4 * k);
				kind->pill_top[k] = h3_cache_readf(cache, elements + 0x70 * i + 0x60 + 4 * k);
			}
			kind->axis_acceleration = h3_cache_readf(cache, types + 0x68 * type + 0x28);
			kind->axis_speed = h3_cache_readf(cache, types + 0x68 * type + 0x2C);
			kind->direction_acceleration = acceleration;
			kind->direction_speed = h3_cache_readf(cache, types + 0x68 * type + 0x34);
		}
	}
}

/* the bubble's sphere: about the middle of the collision BSP of the most
vertices, as far as its farthest vertex */
static void h3e_bubble_read(struct h3_cache *cache, long model_tag, struct h3e_kind *kind)
{
	struct h3_cache_tag h, c;
	long region_count, r, best_count = 0;
	unsigned long regions, best = 0;

	if (!h3_cache_tag_get(cache, model_tag, &h) || !h3_cache_tag_get(cache, h3_cache_reference(cache, h.address + 0x10), &c) ||
		c.group_tag != 'coll' || !c.address || !h3_cache_block(cache, c.address + 0x20, 0x10, &region_count, &regions))
	{
		return;
	}
	for (r = 0; r < region_count; r++)
	{
		long permutation_count, bsp_count, b;
		unsigned long permutations, bsps;

		if (!h3_cache_block(cache, regions + 0x10 * r + 4, 0x28, &permutation_count, &permutations) || permutation_count < 1 ||
			!h3_cache_block(cache, permutations + 4, 0x64, &bsp_count, &bsps))
		{
			continue;
		}
		for (b = 0; b < bsp_count; b++)
		{
			long count;
			unsigned long vertices;

			if (h3_cache_block(cache, bsps + 0x64 * b + 4 + 12 * 7, 0x10, &count, &vertices) && count > best_count)
				best_count = count, best = vertices;
		}
	}
	if (best_count >= 8)
	{
		float low[3] = { 1e9f, 1e9f, 1e9f }, high[3] = { -1e9f, -1e9f, -1e9f }, most = 0.0f;
		long i;
		int k;

		for (i = 0; i < best_count; i++)
		{
			for (k = 0; k < 3; k++)
			{
				float v = h3_cache_readf(cache, best + 0x10 * i + 4 * k);

				if (v < low[k]) low[k] = v;
				if (v > high[k]) high[k] = v;
			}
		}
		for (k = 0; k < 3; k++)
			kind->bubble_centre[k] = 0.5f * (low[k] + high[k]);
		for (i = 0; i < best_count; i++)
		{
			float d = 0.0f;

			for (k = 0; k < 3; k++)
			{
				float v = h3_cache_readf(cache, best + 0x10 * i + 4 * k) - kind->bubble_centre[k];

				d += v * v;
			}
			if (d > most)
				most = d;
		}
		kind->bubble_radius = sqrtf(most);
		kind->bubble = kind->bubble_radius > 0.5f;
	}
}

/* ---------- public code: the level's make */

/* the deployed object's render model's markers (the model's render model
at hlmt 0; mode nodes 0x30, 0x60 each - the inverse of its default pose at
0x2C: forward, left, up, position -, marker groups 0x3C, 0x10 each: the
name, markers at 4, 0x24 each: node 2, translation 4, rotation 0x10), in
the object's space: the node's transform the transpose of its inverse, as
h2_level.c's model_markers_write */
static void h3e_markers_read(struct h3_cache *cache, long model_tag, struct h3e_kind *kind)
{
	struct h3_cache_tag hlmt, mode;
	long node_count = 0, group_count = 0, g, n;
	unsigned long nodes = 0, groups = 0;

	kind->marker_count = 1;
	kind->marker_name[0][0] = 0;
	kind->marker_point[0].x = kind->marker_point[0].y = kind->marker_point[0].z = 0.0f;
	kind->marker_forward[0].i = kind->marker_forward[0].j = 0.0f;
	kind->marker_forward[0].k = 1.0f;
	if (!h3_cache_tag_get(cache, model_tag, &hlmt) || !hlmt.address || !h3_cache_tag_get(cache, h3_cache_reference(cache, hlmt.address), &mode) ||
		!mode.address || !h3_cache_block(cache, mode.address + 0x3C, 0x10, &group_count, &groups))
	{
		return;
	}
	h3_cache_block(cache, mode.address + 0x30, 0x60, &node_count, &nodes);
	for (g = 0; g < group_count; g++)
	{
		long count = 0;
		unsigned long markers = 0;
		char name[32], *c;

		snprintf(name, sizeof(name), "%s", h3_cache_string(cache, h3_cache_read32(cache, groups + 0x10 * (unsigned long)g)));
		for (c = name; *c; c++)
		{
			if (*c == '_')
				*c = ' ';
		}
		if (!name[0] || !h3_cache_block(cache, groups + 0x10 * (unsigned long)g + 4, 0x24, &count, &markers))
			continue;
		for (n = 0; n < count && kind->marker_count < H3E_MAXIMUM_MARKERS; n++)
		{
			unsigned long e = markers + 0x24 * (unsigned long)n;
			unsigned char const *bytes = h3_cache_at(cache, e, 0x24);
			long node = bytes ? (long)bytes[2] : 0;
			real_point3d point;
			real_quaternion q;
			real_matrix4x3 turn;
			float m[12], v[3], f[3];
			int a, k = kind->marker_count;

			point.x = h3_cache_readf(cache, e + 4);
			point.y = h3_cache_readf(cache, e + 8);
			point.z = h3_cache_readf(cache, e + 0xC);
			q.v.i = h3_cache_readf(cache, e + 0x10);
			q.v.j = h3_cache_readf(cache, e + 0x14);
			q.v.k = h3_cache_readf(cache, e + 0x18);
			q.w = h3_cache_readf(cache, e + 0x1C);
			if (q.v.i * q.v.i + q.v.j * q.v.j + q.v.k * q.v.k + q.w * q.w < 0.5f)
				q.v.i = q.v.j = q.v.k = 0.0f, q.w = 1.0f;
			/* (Halo 3's turn is this engine's quaternion's inverse: the grav
			lift's main emitter and the bubble's top face up so) */
			q.v.i = -q.v.i, q.v.j = -q.v.j, q.v.k = -q.v.k;
			{
				real_point3d zero = { 0.0f, 0.0f, 0.0f };

				matrix4x3_from_point_and_quaternion(&turn, &zero, &q);
			}
			v[0] = point.x, v[1] = point.y, v[2] = point.z;
			f[0] = turn.forward.i, f[1] = turn.forward.j, f[2] = turn.forward.k;
			if (node > 0 && node < node_count)
			{
				for (a = 0; a < 12; a++)
					m[a] = h3_cache_readf(cache, nodes + 0x60 * (unsigned long)node + 0x2C + 4 * (unsigned long)a);
				for (a = 0; a < 3; a++)
				{
					float tr = -(m[3 * a] * m[9] + m[3 * a + 1] * m[10] + m[3 * a + 2] * m[11]);

					(&point.x)[a] = m[3 * a] * v[0] + m[3 * a + 1] * v[1] + m[3 * a + 2] * v[2] + tr;
					(&turn.forward.i)[a] = m[3 * a] * f[0] + m[3 * a + 1] * f[1] + m[3 * a + 2] * f[2];
				}
			}
			snprintf(kind->marker_name[k], sizeof(kind->marker_name[k]), "%s", name);
			kind->marker_point[k] = point;
			kind->marker_forward[k] = turn.forward;
			kind->marker_count++;
			if (h3e_log())
				platform_log("h3 equipment: %s: marker '%s' (node %ld) at %.3f %.3f %.3f, forward %.2f %.2f %.2f", kind->name, name, node,
					point.x, point.y, point.z, turn.forward.i, turn.forward.j, turn.forward.k);
		}
	}
}

/* the small explosion a deployed device ends in: its model's damage information (hlmt 0x88, its sections at 0x68:
0x2C each, their responses at 0xC: 0x88 each - as h3_cache.c gives the tag, not the disc's places) destroys it as its
time runs out, and the response to that names two
effects, a blast (0x10) and the device's own transition (0x20: its explosion_name). NONE where the first section's
response names no two (the deployable cover's). HALO_H3_EQUIPMENT_BLAST=0: NONE */
long h3_equipment_blast(struct h3_cache *cache, long model_tag)
{
	struct h3_cache_tag model;
	unsigned long info, sections, responses;
	long count;

	if (h3e_setting_off("HALO_H3_EQUIPMENT_BLAST") || !h3_cache_tag_get(cache, model_tag, &model) || model.group_tag != 'hlmt' || !model.address ||
		!h3_cache_block(cache, model.address + 0x88, 0xA4, &count, &info) || count < 1 ||
		!h3_cache_block(cache, info + 0x68, 0x2C, &count, &sections) || count < 1 ||
		!h3_cache_block(cache, sections + 0xC, 0x88, &count, &responses) || count < 1 ||
		h3_cache_read32(cache, responses + 0x10) != 'effe' || h3_cache_read32(cache, responses + 0x20) != 'effe')
	{
		return NONE;
	}
	return h3_cache_reference(cache, responses + 0x10);
}

/* the deployed object's own effects' names (h3_effects.inc makes each
"h3\\<its tag's name>": h3fx_equipment_purposes) - its attachments'
effects (obje 0xBC, 0x20 each: the reference at 0), its creation effect
(0x70), its proximity mine block's explosion effect. HALO_H3_EQUIPMENT_FX=0:
none played */
static void h3e_effects_read(struct h3_cache *cache, struct h3_cache_tag const *d, long deployed, struct h3e_kind *kind)
{
	long count, k;
	unsigned long elements;

	kind->effect_count = 0;
	kind->creation_name[0] = kind->explosion_name[0] = kind->blast_name[0] = 0;
	kind->blast_tag = NONE;
	if (h3e_setting_off("HALO_H3_EQUIPMENT_FX"))
		return;
	{
		long blast = h3_equipment_blast(cache, h3_cache_reference(cache, d->address + H3E_EQIP_MODEL));

		if (blast != NONE && h3_cache_tag_name(cache, blast))
			snprintf(kind->blast_name, sizeof(kind->blast_name), "h3\\%s", h3_cache_tag_name(cache, blast));
	}
	if (h3_cache_block(cache, d->address + 0xBC, 0x20, &count, &elements))
	{
		for (k = 0; k < count && kind->effect_count < H3E_MAXIMUM_EFFECTS; k++)
		{
			unsigned long a = elements + 0x20 * (unsigned long)k;

			if (h3_cache_read32(cache, a) == 'effe' && h3_cache_tag_name(cache, h3_cache_reference(cache, a)))
				snprintf(kind->effect_name[kind->effect_count++], sizeof(kind->effect_name[0]), "h3\\%s",
					h3_cache_tag_name(cache, h3_cache_reference(cache, a)));
		}
	}
	/* (its attached lights and lens flares: h3_effects.inc made each an
	effect of its own, "h3\\<its name> attachment <k>") */
	if (h3_cache_block(cache, d->address + 0xBC, 0x20, &count, &elements))
	{
		char const *deployed_name = h3_cache_tag_name(cache, deployed);

		for (k = 0; k < count && kind->effect_count < H3E_MAXIMUM_EFFECTS && deployed_name; k++)
		{
			unsigned long group = h3_cache_read32(cache, elements + 0x20 * (unsigned long)k);

			if (group == 'ligh' || group == 'lens')
				snprintf(kind->effect_name[kind->effect_count++], sizeof(kind->effect_name[0]), "h3\\%s attachment %ld", deployed_name, k);
		}
	}
	h3e_markers_read(cache, h3_cache_reference(cache, d->address + H3E_EQIP_MODEL), kind);
	/* (its model's new damage info - the deployable cover's shield) */
	{
		struct h3_cache_tag model;
		unsigned long info;

		kind->cover_body = kind->cover_shield = kind->cover_stun = kind->cover_recharge = 0.0f;
		kind->cover_depleted_name[0] = kind->cover_recharging_name[0] = 0;
		if (h3_cache_tag_get(cache, h3_cache_reference(cache, d->address + H3E_EQIP_MODEL), &model) && model.address &&
			h3_cache_block(cache, model.address + 0x88, 0xA4, &count, &info) && count > 0)
		{
			char const *name;

			kind->cover_body = h3_cache_readf(cache, info + 0xC);
			kind->cover_shield = h3_cache_readf(cache, info + 0x20);
			kind->cover_stun = h3_cache_readf(cache, info + 0x2C);
			kind->cover_recharge = h3_cache_readf(cache, info + 0x30);
			if (h3_cache_read32(cache, info + 0x48) == 'effe' && (name = h3_cache_tag_name(cache, h3_cache_reference(cache, info + 0x48))) != NULL)
				snprintf(kind->cover_depleted_name, sizeof(kind->cover_depleted_name), "h3\\%s", name);
			if (h3_cache_read32(cache, info + 0x58) == 'effe' && (name = h3_cache_tag_name(cache, h3_cache_reference(cache, info + 0x58))) != NULL)
				snprintf(kind->cover_recharging_name, sizeof(kind->cover_recharging_name), "h3\\%s", name);
		}
	}
	if (h3_cache_read32(cache, d->address + 0x70) == 'effe' && h3_cache_tag_name(cache, h3_cache_reference(cache, d->address + 0x70)))
		snprintf(kind->creation_name, sizeof(kind->creation_name), "h3\\%s", h3_cache_tag_name(cache, h3_cache_reference(cache, d->address + 0x70)));
	if (h3_cache_block(cache, d->address + H3E_EQIP_MINE, 0x30, &count, &elements) && count > 0 && h3_cache_read32(cache, elements) == 'effe' &&
		h3_cache_tag_name(cache, h3_cache_reference(cache, elements)))
	{
		snprintf(kind->explosion_name, sizeof(kind->explosion_name), "h3\\%s", h3_cache_tag_name(cache, h3_cache_reference(cache, elements)));
	}
	/* (no explosion effect named - the trip mine's, the power drainer's:
	their mine block's is empty -: the one beside it by name, <its
	folder>\\fx\\detonation, else \\fx\\transition - h3_effects.inc made it
	too; also played as a bubble shield collapses) */
	if (!kind->explosion_name[0] && h3_cache_tag_name(cache, deployed))
	{
		char path[160], *slash;
		long end;

		snprintf(path, sizeof(path), "%s", h3_cache_tag_name(cache, deployed));
		slash = strrchr(path, '\\');
		if (slash && (size_t)(slash - path) + 20 < sizeof(path))
		{
			snprintf(slash, sizeof(path) - (size_t)(slash - path), "\\fx\\detonation");
			end = h3_cache_find_tag(cache, 'effe', path);
			if (end == NONE)
			{
				snprintf(slash, sizeof(path) - (size_t)(slash - path), "\\fx\\transition");
				end = h3_cache_find_tag(cache, 'effe', path);
			}
			if (end != NONE)
				snprintf(kind->explosion_name, sizeof(kind->explosion_name), "h3\\%s", path);
		}
	}
}

void h3_equipment_clear(void)
{
	long serial = h3e.serial + 1;
	int i;

	h3e_net_reset(TRUE);
	memset(&h3e, 0, sizeof(h3e));
	h3e.serial = serial;
	/* (the spike's and firebomb's detonations, h3_grenades.c) */
	h3_grenades_clear();
	h3e.base_damage_tag = NONE;
	for (i = 0; i < H3E_MAXIMUM_PLAYERS; i++)
		h3e.carried[i] = NONE, h3e.carried_unit[i] = NONE;
	for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
		h3e.deployed[i].kind = NONE;
}

short h3_equipment_gather(
	struct h3_cache *cache,
	long pickup_tag,
	long *deployed_tag)
{
	struct h3_cache_tag t, d;
	struct h3e_kind *kind;
	long count, deployed;
	unsigned long elements;
	short k;

	*deployed_tag = NONE;
	if (h3e_setting_off("HALO_H3_EQUIPMENT_USE"))
		return NONE;
	for (k = 0; k < h3e.kind_count; k++)
	{
		if (h3e.kinds[k].pickup_tag == pickup_tag)
			return k;
	}
	if (h3e.kind_count >= H3E_MAXIMUM_KINDS || !h3_cache_tag_get(cache, pickup_tag, &t) || t.group_tag != 'eqip' || !t.address ||
		!h3_cache_block(cache, t.address + H3E_EQIP_SPAWNER, 0x34, &count, &elements) || count < 1)
	{
		return NONE;
	}
	deployed = h3_cache_reference(cache, elements);
	/* (what it spawns is equipment itself: the auto turret's vehicle is not this file's) */
	if (!h3_cache_tag_get(cache, deployed, &d) || d.group_tag != 'eqip' || !d.address)
		return NONE;
	kind = &h3e.kinds[h3e.kind_count];
	memset(kind, 0, sizeof(*kind));
	kind->pickup_tag = pickup_tag;
	kind->made_tag[0] = kind->made_tag[1] = NONE;
	snprintf(kind->pickup_name, sizeof(kind->pickup_name), "%s", h3e_last_name(h3_cache_tag_name(cache, pickup_tag)));
	snprintf(kind->name, sizeof(kind->name), "%s", h3e_last_name(h3_cache_tag_name(cache, deployed)));
	kind->spawn_radius = h3_cache_readf(cache, elements + 0x20);
	kind->spawn_z = h3_cache_readf(cache, elements + 0x24);
	kind->spawn_velocity = h3_cache_readf(cache, elements + 0x2C);
	if (h3_cache_block(cache, t.address + H3E_EQIP_MULTIPLAYER, 0xC, &count, &elements) && count > 0)
		kind->spawn_seconds = h3_cache_read16(cache, elements + 8);
	kind->flags = (unsigned short)h3_cache_read16(cache, d.address + H3E_EQIP_FLAGS);
	kind->duration = h3_cache_readf(cache, d.address + H3E_EQIP_DURATION);
	kind->phantom_time = h3_cache_readf(cache, d.address + H3E_EQIP_PHANTOM_TIME);
	kind->danger_radius = h3_cache_readf(cache, d.address + H3E_EQIP_DANGER_RADIUS);
	if (h3_cache_block(cache, d.address + H3E_EQIP_MINE, 0x30, &count, &elements) && count > 0)
	{
		kind->arm_time = h3_cache_readf(cache, elements + 0x20);
		kind->self_destruct = h3_cache_readf(cache, elements + 0x24);
		kind->trigger_time = h3_cache_readf(cache, elements + 0x28);
		kind->trigger_velocity = h3_cache_readf(cache, elements + 0x2C);
		h3e_damage_read(cache, h3_cache_reference(cache, elements + 0x10), &kind->explosion);
		/* (a mine: something sets it off - the grav lift's trigger velocity is 10000) */
		kind->mine = kind->explosion.valid && kind->trigger_time > 0.0f && kind->trigger_velocity > 0.0f && kind->trigger_velocity < 1000.0f;
	}
	if (h3_cache_block(cache, d.address + H3E_EQIP_NOISE, 0x10, &count, &elements) && count > 0)
	{
		kind->noise = TRUE;
		kind->noise_arm = h3_cache_readf(cache, elements);
		kind->noise_radius = h3_cache_readf(cache, elements + 4);
		kind->noise_count = (long)h3_cache_read32(cache, elements + 8);
		kind->noise_flash_radius = h3_cache_readf(cache, elements + 0xC);
	}
	if (h3_cache_block(cache, d.address + H3E_EQIP_TREE, 4, &count, &elements) && count > 0)
		kind->tree = TRUE;
	h3e_effects_read(cache, &d, deployed, kind);
	h3e_physics_read(cache, h3_cache_reference(cache, d.address + H3E_EQIP_MODEL), kind);
	if (kind->flags & H3E_FLAG_PROTECTS_FROM_AOE)
		h3e_bubble_read(cache, h3_cache_reference(cache, d.address + H3E_EQIP_MODEL), kind);
	/* (the power drainer's field: the damage effect its effect applies, the
	one named so beside its explosion's) */
	{
		char const *deployed_name = h3_cache_tag_name(cache, deployed);
		char folder[160];
		long tag_count = h3_cache_tag_count(cache), i;
		char *slash;

		snprintf(folder, sizeof(folder), "%s", deployed_name ? deployed_name : "");
		slash = strrchr(folder, '\\');
		if (slash)
			*slash = 0;
		for (i = 0; i < tag_count && folder[0] && !kind->field.valid; i++)
		{
			struct h3_cache_tag j;
			char const *name;

			if (!h3_cache_tag_get(cache, i, &j) || j.group_tag != 'jpt!' || !(name = h3_cache_tag_name(cache, i)) ||
				strncmp(name, folder, strlen(folder)) || !strstr(name, "_field"))
			{
				continue;
			}
			h3e_damage_read(cache, i, &kind->field);
		}
		for (i = 0; i < tag_count && folder[0] && kind->screen_distance <= 0.0f; i++)
		{
			struct h3_cache_tag j;
			char const *name;
			long effect_count;
			unsigned long effects;

			if (!h3_cache_tag_get(cache, i, &j) || j.group_tag != 'sefc' || !j.address || !(name = h3_cache_tag_name(cache, i)) ||
				strncmp(name, folder, strlen(folder)) || !h3_cache_block(cache, j.address, 0x78, &effect_count, &effects) || effect_count < 1)
			{
				continue;
			}
			kind->screen_distance = h3_cache_readf(cache, effects + 8);
			kind->screen_lifetime = h3_cache_readf(cache, effects + 0x20);
			kind->screen_exposure = h3_cache_readf(cache, effects + 0x4C);
		}
	}
	platform_log("h3 equipment: %s deploys %s: thrown %.1f wu/s from %.2f (%+.2f up), lasts %.1f s (self destruct %.1f, arms %.1f)%s%s%s%s%s%s%s",
		kind->pickup_name, kind->name, kind->spawn_velocity, kind->spawn_radius, kind->spawn_z, kind->duration, kind->self_destruct,
		kind->arm_time, kind->bubble ? ", bubble" : "", kind->tree ? ", regenerator" : "", kind->field.valid ? ", drain field" : "",
		kind->mine ? ", mine" : "", kind->lift ? ", lift" : "", kind->noise ? ", jammer" : "",
		h3_equipment_deployed_collides(h3e.kind_count) ? ", cover" : "");
	if (h3e_log())
	{
		platform_log("h3 equipment: %s: flags %x, spawn time %d s, bubble %.2f at %.2f %.2f %.2f, spheres %.2f / %.2f at %.2f %.2f %.2f, "
			"pill %.2f from %.2f to %.2f: direction %.1f up to %.1f, axis %.1f up to %.1f; mine %.2f s at %.2f wu/s; explosion %.0f..%.0f in %.2f..%.2f; "
			"field %.1f..%.1f in %.2f..%.2f (core %.2f); noise %ld in %.0f after %.1f s", kind->name, (unsigned)kind->flags, (int)kind->spawn_seconds,
			kind->bubble_radius, kind->bubble_centre[0], kind->bubble_centre[1], kind->bubble_centre[2], kind->sphere_radius[0], kind->sphere_radius[1],
			kind->sphere_centre[0], kind->sphere_centre[1], kind->sphere_centre[2], kind->pill_radius, kind->pill_bottom[2], kind->pill_top[2],
			kind->direction_acceleration, kind->direction_speed, kind->axis_acceleration, kind->axis_speed, kind->trigger_time, kind->trigger_velocity,
			kind->explosion.lower, kind->explosion.upper, kind->explosion.radius[0], kind->explosion.radius[1], kind->field.lower, kind->field.upper,
			kind->field.radius[0], kind->field.radius[1], kind->field.core, kind->noise_count, kind->noise_radius, kind->noise_arm);
	}
	*deployed_tag = deployed;
	h3e.any = TRUE;
	return h3e.kind_count++;
}

boolean h3_equipment_pickup_known(
	char const *pickup_name)
{
	short k;

	for (k = 0; pickup_name && k < h3e.kind_count; k++)
	{
		if (!strcmp(h3e.kinds[k].pickup_name, pickup_name))
			return TRUE;
	}
	return FALSE;
}

boolean h3_equipment_deployed_collides(
	short kind)
{
	return kind >= 0 && kind < H3E_MAXIMUM_KINDS && (h3e.kinds[kind].flags & H3E_FLAG_OBSTACLE) &&
		!(h3e.kinds[kind].flags & H3E_FLAG_LIFT_GROUP);
}

void h3_equipment_made(
	short kind,
	short role,
	unsigned long group,
	char const *name,
	float radius)
{
	if (kind < 0 || kind >= h3e.kind_count || role < 0 || role > 1)
		return;
	snprintf(h3e.kinds[kind].made[role], sizeof(h3e.kinds[kind].made[role]), "%s", name);
	h3e.kinds[kind].made_group[role] = group;
	h3e.kinds[kind].made_radius[role] = radius;
}

/* ---------- private code: the game */

static float h3e_seconds(struct h3e_deployed const *d)
{
	return (float)(game_time_get() - d->born_tick) / (float)TICKS_PER_SECOND;
}

/* whether a deployed object still works: until its self destruct time (it
stays, shut down, until its duration is up) */
static boolean h3e_working(struct h3e_deployed const *d)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];

	return !(kind->self_destruct > 0.0f) || h3e_seconds(d) < kind->self_destruct;
}

/* the made tags found, the level's pickups listed */
static void h3e_resolve(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short k;

	h3e.resolved = TRUE;
	for (k = 0; k < h3e.kind_count; k++)
	{
		int role;

		for (role = 0; role < 2; role++)
			h3e.kinds[k].made_tag[role] = h3e.kinds[k].made[role][0] ? tag_loaded((long)h3e.kinds[k].made_group[role], h3e.kinds[k].made[role]) : NONE;
		if (h3e.kinds[k].made_tag[0] == NONE || h3e.kinds[k].made_tag[1] == NONE)
			platform_log("h3 equipment: %s: %s not made in this level: it cannot be used", h3e.kinds[k].pickup_name,
				h3e.kinds[k].made_tag[0] == NONE ? "the pickup" : "what it deploys");
		/* (its own effects, as made: a name not made is not played) */
		{
			struct h3e_kind *kind = &h3e.kinds[k];
			int e, found = 0;

			for (e = 0; e < kind->effect_count; e++)
			{
				char loop[112];

				found += (kind->effect_tag[e] = tag_loaded('effe', kind->effect_name[e])) != NONE;
				snprintf(loop, sizeof(loop), "%s loop", kind->effect_name[e]);
				kind->loop_tag[e] = kind->effect_tag[e] != NONE ? tag_loaded('effe', loop) : NONE;
			}
			kind->creation_tag = kind->creation_name[0] ? tag_loaded('effe', kind->creation_name) : NONE;
			kind->explosion_tag = kind->explosion_name[0] ? tag_loaded('effe', kind->explosion_name) : NONE;
			kind->blast_tag = kind->blast_name[0] ? tag_loaded('effe', kind->blast_name) : NONE;
			/* (the cover's shield's effects, and its model's shield region by name) */
			kind->cover_depleted_tag = kind->cover_depleted_name[0] ? tag_loaded('effe', kind->cover_depleted_name) : NONE;
			kind->cover_recharging_tag = kind->cover_recharging_name[0] ? tag_loaded('effe', kind->cover_recharging_name) : NONE;
			h3e_cover_regions(kind);
			if (kind->cover_shield > 0.0f)
				platform_log("h3 equipment: %s: a shield of %.0f (body %.0f), stunned %.1f s, recharged in %.1f s; collapse %s, recharge %s; "
					"its shield region %d (inactive %d, active %d)", kind->name, kind->cover_shield, kind->cover_body, kind->cover_stun,
					kind->cover_recharge, kind->cover_depleted_tag != NONE ? "made" : "not made", kind->cover_recharging_tag != NONE ? "made" : "not made",
					(int)kind->cover_region, (int)kind->cover_inactive, (int)kind->cover_active);
			if (kind->effect_count || kind->creation_name[0] || kind->explosion_name[0])
				platform_log("h3 equipment: %s: %d of its %d effects made%s%s", kind->name, found, (int)kind->effect_count,
					kind->creation_tag != NONE ? ", its creation effect" : "", kind->explosion_tag != NONE ? ", its explosion's" : "");
		}
	}
	object_iterator_new(&iterator, _object_mask_scenery, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		for (k = 0; k < h3e.kind_count; k++)
		{
			if (object->definition_index == h3e.kinds[k].made_tag[0] && h3e.kinds[k].made_tag[1] != NONE &&
				h3e.pickup_count < H3E_MAXIMUM_PICKUPS)
			{
				struct h3e_pickup *pickup = &h3e.pickups[h3e.pickup_count++];

				memset(pickup, 0, sizeof(*pickup));
				pickup->kind = k;
				pickup->object_index = iterator.index;
				pickup->position = object->object.position;
				pickup->forward = object->object.forward;
				pickup->up = object->object.up;
				pickup->respawn_tick = NONE;
			}
		}
	}
	/* a loaded damage effect an explosion borrows the rest of (its screen
	shake, its materials): the widest of the level's frag grenade's that deals damage. (The widest of them all is
	the kit's frag "shock wave", which deals none: its material modifiers are 0, so every equipment explosion - the
	trip mine's, the power drainer's - stunned and pushed the units in reach and took nothing from them.
	HALO_H3_EQUIPMENT_BLAST_DAMAGING=0: the widest whatever it deals, as before) */
	{
		struct tag_iterator tags;
		long tag;
		float widest = 0.0f;
		boolean damaging = !h3e_setting_off("HALO_H3_EQUIPMENT_BLAST_DAMAGING");

		tag_iterator_new(&tags, DAMAGE_EFFECT_DEFINITION_TAG);
		while ((tag = tag_iterator_next(&tags)) != NONE)
		{
			struct damage_effect_definition *definition = damage_effect_definition_get(tag);
			char const *name = tag_get_name(tag);

			/* (and not the one a grenade stuck to a unit deals that unit) */
			if (damaging && (!(definition->damage.damage_upper_bound > 0.0f) || (name && strstr(name, "attached"))))
				continue;
			if (definition->cutoff_radius > widest && name && strstr(name, "frag"))
				widest = definition->cutoff_radius, h3e.base_damage_tag = tag;
		}
		tag_iterator_new(&tags, DAMAGE_EFFECT_DEFINITION_TAG);
		while (h3e.base_damage_tag == NONE && (tag = tag_iterator_next(&tags)) != NONE)
		{
			if (damage_effect_definition_get(tag)->cutoff_radius > 0.5f)
				h3e.base_damage_tag = tag;
		}
	}
	platform_log("h3 equipment: %d kinds, %d pickups in the level; explosions through %s (damage %.1f, material modifiers %.2f %.2f %.2f %.2f)",
		(int)h3e.kind_count, (int)h3e.pickup_count,
		h3e.base_damage_tag != NONE ? tag_get_name(h3e.base_damage_tag) : "nothing (no damage effect loaded)",
		h3e.base_damage_tag != NONE ? damage_effect_definition_get(h3e.base_damage_tag)->damage.damage_upper_bound : 0.0f,
		h3e.base_damage_tag != NONE ? damage_effect_definition_get(h3e.base_damage_tag)->damage.material_modifiers[0] : 0.0f,
		h3e.base_damage_tag != NONE ? damage_effect_definition_get(h3e.base_damage_tag)->damage.material_modifiers[1] : 0.0f,
		h3e.base_damage_tag != NONE ? damage_effect_definition_get(h3e.base_damage_tag)->damage.material_modifiers[2] : 0.0f,
		h3e.base_damage_tag != NONE ? damage_effect_definition_get(h3e.base_damage_tag)->damage.material_modifiers[3] : 0.0f);
}

static long h3e_object_make(long definition, real_point3d const *position, real_vector3d const *forward, real_vector3d const *up)
{
	struct object_placement_data placement;

	if (definition == NONE)
		return NONE;
	object_placement_data_new(&placement, definition, NONE);
	placement.position = *position;
	placement.forward = *forward;
	placement.up = *up;
	return object_new(&placement);
}

/* an explosion at a point: the level's borrowed damage effect with this
one's radii, damage and push for the call */
static void h3e_explode(struct h3e_damage const *damage, real_point3d const *at, long owner_unit_index, long ignore_object_index)
{
	struct damage_effect_definition *definition, saved;
	struct damage_data data;

	if (!damage->valid || h3e.base_damage_tag == NONE)
		return;
	definition = damage_effect_definition_get(h3e.base_damage_tag);
	saved = *definition;
	definition->falloff_radius = damage->radius[0];
	definition->cutoff_radius = damage->radius[1];
	definition->damage.area_of_effect_core_radius = damage->core;
	definition->damage.damage_minimum = damage->lower;
	definition->damage.damage_lower_bound = damage->upper;
	definition->damage.damage_upper_bound = damage->upper;
	definition->damage.instantaneous_acceleration = damage->acceleration;
	damage_data_new(&data, h3e.base_damage_tag);
	data.origin = *at;
	data.epicenter = *at;
	data.owner_object_index = owner_unit_index != NONE && object_try_and_get(owner_unit_index) ? owner_unit_index : NONE;
	if (data.owner_object_index != NONE)
	{
		struct object_datum *owner = object_get(data.owner_object_index);

		data.owner_team_index = owner->object.owner_team_index;
		data.owner_player_index = owner->object.owner_player_index;
	}
	data.scale = 1.0f;
	data.multiplier = 1.0f;
	{
		struct collision_result unused;
		real_vector3d down = { 0.0f, 0.0f, -0.01f };

		/* (the place's location) */
		memset(&unused, 0, sizeof(unused));
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_try_to_keep_location_valid_bit), at, &down, NONE, &unused) || unused.start_location.cluster_index != NONE)
		{
			data.location = unused.start_location;
		}
	}
	/* (a network game: the host deals it, whoever deployed it - left to the deployer's machine to
	report, as a weapon's hit is, it was dealt by no one; a client that follows its host deals none and
	shows the host's) */
	if (h3e_follows())
		;
	else if (game_connection() == _game_connection_network_server && !h3e_setting_off("HALO_H3_EQUIPMENT_NET"))
		network_damage_host_area(&data, ignore_object_index);
	else
		area_of_effect_cause_damage(&data, ignore_object_index);
	*definition = saved;
}

/* (the tests' "@equip hurt") so many points of damage on an object, as a shot's would land on it
(the level's borrowed damage effect, its damage set for the call) */
static void h3e_hurt(long object_index, float points)
{
	struct damage_effect_definition *definition, saved;
	struct damage_data data;
	struct object_datum *object = object_try_and_get(object_index);

	if (!object || h3e.base_damage_tag == NONE)
		return;
	definition = damage_effect_definition_get(h3e.base_damage_tag);
	saved = *definition;
	definition->damage.damage_minimum = points;
	definition->damage.damage_lower_bound = points;
	definition->damage.damage_upper_bound = points;
	definition->damage.instantaneous_acceleration = 0.0f;
	{
		int m;

		for (m = 0; m < (int)NUMBEROF(definition->damage.material_modifiers); m++)
			definition->damage.material_modifiers[m] = 1.0f;
	}
	damage_data_new(&data, h3e.base_damage_tag);
	data.origin = data.epicenter = object->object.position;
	data.location = object->object.location;
	data.scale = 1.0f;
	data.multiplier = 1.0f;
	object_cause_damage(&data, object_index, NONE, NONE, NONE, NULL);
	if (h3e_log())
		platform_log("h3 equipment: hurt %08lx (%s): coll %ld, damage flags %x, definition flags %x, category %d, modifier %.2f, shield %.3f body %.3f",
			(unsigned long)object_index, tag_get_name(object->definition_index),
			(long)object_definition_get(object->definition_index)->object.collision_model.index, (unsigned)object->object.damage_flags,
			(unsigned)definition->damage.flags, (int)definition->damage.category, definition->damage.material_modifiers[0],
			object->object.shield_vitality, object->object.body_vitality);
	*definition = saved;
}

/* the deployable cover's shield region and its permutations in the made model, by name
("shield": "inactive", "active"); NONE where it has none */
static void h3e_cover_regions(struct h3e_kind *kind)
{
	long model_tag;
	struct model *model;
	short r, p;

	kind->cover_region = kind->cover_inactive = kind->cover_active = NONE;
	if (kind->cover_shield <= 0.0f || kind->made_tag[1] == NONE)
		return;
	model_tag = object_definition_get(kind->made_tag[1])->object.model.index;
	if (model_tag == NONE || !(model = model_definition_get(model_tag)))
		return;
	for (r = 0; r < model->regions.count && r < MAXIMUM_REGIONS_PER_OBJECT; r++)
	{
		struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, r, struct model_region);

		if (h3e_log())
		{
			for (p = 0; p < region->permutations.count; p++)
				platform_log("h3 equipment: %s: made model region %d '%s' permutation %d '%s'", kind->name, (int)r, region->name, (int)p,
					TAG_BLOCK_GET_ELEMENT(&region->permutations, p, struct model_region_permutation)->name);
		}
		if (strcmp(region->name, "shield"))
			continue;
		kind->cover_region = r;
		for (p = 0; p < region->permutations.count; p++)
		{
			struct model_region_permutation *permutation = TAG_BLOCK_GET_ELEMENT(&region->permutations, p, struct model_region_permutation);

			if (!strcmp(permutation->name, "inactive"))
				kind->cover_inactive = p;
			else if (!strcmp(permutation->name, "active"))
				kind->cover_active = p;
		}
	}
}

/* an effect of its own played on it at its render model's markers (the
made object has none: a location's marker not among them is its origin) */
static long h3e_effect_play(struct h3e_deployed const *d, long tag)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];
	char const *names[H3E_MAXIMUM_MARKERS];
	real_point3d points[H3E_MAXIMUM_MARKERS];
	real_vector3d forwards[H3E_MAXIMUM_MARKERS];
	real_matrix4x3 const *node;
	int k;

	if (tag == NONE || !object_try_and_get(d->object_index))
		return NONE;
	/* (the markers are the model's own, about its root; an attached effect takes them where they are in the
	level and keeps them on the node from there. Handed over as the model's they put the effect at the
	level's origin: none of it was seen. HALO_H3_EQUIPMENT_FX_PLACE=0: as before) */
	node = h3e_setting_off("HALO_H3_EQUIPMENT_FX_PLACE") ? NULL : object_get_node_matrix(d->object_index, 0);
	for (k = 0; k < kind->marker_count; k++)
	{
		names[k] = kind->marker_name[k];
		points[k] = kind->marker_point[k];
		forwards[k] = kind->marker_forward[k];
		if (node)
		{
			matrix4x3_transform_point(node, &kind->marker_point[k], &points[k]);
			matrix4x3_transform_normal(node, &kind->marker_forward[k], &forwards[k]);
			if (normalize3d(&forwards[k]) == 0.0f)
				forwards[k] = kind->marker_forward[k];
		}
	}
	return effect_new_attached_from_markers(tag, d->object_index, d->object_index, 0, kind->marker_count, names, points, forwards, 1.0f, 1.0f,
		NULL, NULL);
}

/* its own effects started on it (h3_effects.inc's made of its attachments
and creation effect) - once each: an effect that loops, its loop again as
it ends (h3e_effects_update) */
static void h3e_effects_start(struct h3e_deployed *d)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];
	int e;

	for (e = 0; e < H3E_MAXIMUM_EFFECTS; e++)
		d->effects[e] = NONE;
	for (e = 0; e < kind->effect_count; e++)
	{
		d->effects[e] = h3e_effect_play(d, kind->effect_tag[e]);
		if (h3e_log())
			platform_log("h3 equipment: %s: effect %s: %08lx", kind->name, kind->effect_name[e], (unsigned long)d->effects[e]);
	}
	h3e_effect_play(d, kind->creation_tag);
}

/* (while it works) an effect's loop played again as it ends */
static void h3e_effects_update(struct h3e_deployed *d)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];
	int e;

	if (d->effects_stopped)
		return;
	for (e = 0; e < kind->effect_count; e++)
	{
		if (kind->loop_tag[e] != NONE && (d->effects[e] == NONE || !datum_try_and_get(effect_data, d->effects[e])))
			d->effects[e] = h3e_effect_play(d, kind->loop_tag[e]);
	}
}

/* (as it shuts down - its self destruct time -) its looping effects stopped:
what they have out fades as it would */
static void h3e_effects_stop(struct h3e_deployed *d)
{
	int e;

	d->effects_stopped = TRUE;
	for (e = 0; e < H3E_MAXIMUM_EFFECTS; e++)
	{
		if (d->effects[e] != NONE && datum_try_and_get(effect_data, d->effects[e]))
			effect_stop(d->effects[e], FALSE);
		d->effects[e] = NONE;
	}
}

/* its end's effect (its explosion's, or the one beside it by name: the
trip mine's and drainer's detonation, the bubble's collapse) played where it
is, facing its up - once */
static void h3e_end_effect(struct h3e_deployed *d, struct object_datum const *object)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];
	char const *markers[1] = { "" };
	real_point3d at = object->object.position;
	real_vector3d up = object->object.up;

	if (d->ended || (kind->explosion_tag == NONE && kind->blast_tag == NONE))
		return;
	d->ended = TRUE;
	if (kind->blast_tag != NONE)
		effect_new_unattached_from_markers(kind->blast_tag, NONE, NULL, 1, markers, &at, &up, 1.0f, 1.0f, NULL, NULL, FALSE);
	if (kind->explosion_tag == NONE)
		return;
	effect_new_unattached_from_markers(kind->explosion_tag, NONE, NULL, 1, markers, &at, &up, 1.0f, 1.0f, NULL, NULL, FALSE);
	if (h3e_log())
		platform_log("h3 equipment: %s: its end effect %s at %.2f %.2f %.2f", kind->name, kind->explosion_name, at.x, at.y, at.z);
}

static void h3e_deployed_delete(struct h3e_deployed *d)
{
	struct object_datum *object = d->object_index != NONE ? object_try_and_get(d->object_index) : NULL;

	if (d->kind != NONE)
		h3e_net_ended(d);
	if (d->kind != NONE && h3e.kinds[d->kind].bubble && h3e.bubbles > 0)
		h3e.bubbles--;
	if (object)
	{
		/* (its animation stopped first: a deleted object is still updated until the tick's end, and the trip mine's
		one-frame animation ending there leaves an index that halts the game - h3e_animation_time) */
		if (object->object.type == _object_type_scenery)
			((struct scenery_datum *)object)->flags &= ~FLAG(0);
		object_delete(d->object_index);
	}
	d->kind = NONE;
	d->object_index = NONE;
}

/* a kind's object deployed at a place, moving (world units a second): in a slot (a client's copy of its
host's, in the host's slot), or NULL: a free one, else the oldest's */
static struct h3e_deployed *h3e_deploy_in(struct h3e_deployed *d, short kind_index, real_point3d const *position,
	real_vector3d const *facing, real_vector3d const *velocity, long owner_unit_index)
{
	struct h3e_kind const *kind = &h3e.kinds[kind_index];
	real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };
	float flat;
	int i, oldest = 0;

	for (i = 0; !d && i < H3E_MAXIMUM_DEPLOYED; i++)
	{
		if (h3e.deployed[i].kind == NONE)
		{
			d = &h3e.deployed[i];
			break;
		}
		if (h3e.deployed[i].born_tick < h3e.deployed[oldest].born_tick)
			oldest = i;
	}
	if (!d)
		d = &h3e.deployed[oldest];
	if (d->kind != NONE)
		h3e_deployed_delete(d);
	flat = sqrtf(facing->i * facing->i + facing->j * facing->j);
	forward.i = flat > 0.001f ? facing->i / flat : 1.0f;
	forward.j = flat > 0.001f ? facing->j / flat : 0.0f;
	forward.k = 0.0f;
	memset(d, 0, sizeof(*d));
	d->object_index = h3e_object_make(kind->made_tag[1], position, &forward, &up);
	if (d->object_index == NONE)
	{
		d->kind = NONE;
		return NULL;
	}
	d->kind = kind_index;
	d->owner_unit_index = owner_unit_index;
	d->born_tick = game_time_get();
	d->velocity.i = velocity->i / (float)TICKS_PER_SECOND;
	d->velocity.j = velocity->j / (float)TICKS_PER_SECOND;
	d->velocity.k = velocity->k / (float)TICKS_PER_SECOND;
	/* (the network: this deploy's number, never 0) */
	if (!++h3e.next_net_id)
		h3e.next_net_id = 1;
	d->net_id = h3e.next_net_id;
	if (kind->bubble)
		h3e.bubbles++;
	h3e_effects_start(d);
	platform_log("h3 equipment: %s deployed at %.2f %.2f %.2f (object %08lx) at tick %ld", kind->name, position->x, position->y, position->z,
		(unsigned long)d->object_index, (long)game_time_get());
	return d;
}

static struct h3e_deployed *h3e_deploy_at(short kind_index, real_point3d const *position, real_vector3d const *facing,
	real_vector3d const *velocity, long owner_unit_index)
{
	return h3e_deploy_in(NULL, kind_index, position, facing, velocity, owner_unit_index);
}

/* a player's unit deploys what it carries: the spawner's place and speed
along its aim */
static boolean h3e_deploy(short player, long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct h3e_kind const *kind;
	real_point3d at;
	real_vector3d aim, velocity;

	if (!unit || h3e.carried[player] == NONE || unit->object.parent_object_index != NONE)
		return FALSE;
	kind = &h3e.kinds[h3e.carried[player]];
	unit_get_head_position(unit_index, &at);
	aim = unit->unit.aiming_vector;
	at.x += aim.i * kind->spawn_radius;
	at.y += aim.j * kind->spawn_radius;
	at.z += aim.k * kind->spawn_radius + kind->spawn_z;
	velocity.i = aim.i * kind->spawn_velocity + unit->object.translational_velocity.i * (float)TICKS_PER_SECOND;
	velocity.j = aim.j * kind->spawn_velocity + unit->object.translational_velocity.j * (float)TICKS_PER_SECOND;
	velocity.k = aim.k * kind->spawn_velocity + unit->object.translational_velocity.k * (float)TICKS_PER_SECOND;
	if (!h3e_deploy_at(h3e.carried[player], &at, &aim, &velocity, unit_index))
		return FALSE;
	h3e.carried[player] = NONE;
	return TRUE;
}

/* a pickup's object made where it lies */
static void h3e_pickup_show(struct h3e_pickup *pickup)
{
	pickup->object_index = h3e_object_make(h3e.kinds[pickup->kind].made_tag[0], &pickup->position, &pickup->forward, &pickup->up);
	pickup->respawn_tick = NONE;
}

/* what a player carried left where its unit was */
static void h3e_drop(short player, real_point3d const *at)
{
	struct h3e_pickup *pickup = NULL;
	short i;

	if (h3e.carried[player] == NONE)
		return;
	for (i = 0; i < h3e.pickup_count && !pickup; i++)
	{
		if (h3e.pickups[i].dropped && h3e.pickups[i].object_index == NONE)
			pickup = &h3e.pickups[i];
	}
	if (!pickup && h3e.pickup_count < H3E_MAXIMUM_PICKUPS)
		pickup = &h3e.pickups[h3e.pickup_count++];
	if (pickup)
	{
		memset(pickup, 0, sizeof(*pickup));
		pickup->kind = h3e.carried[player];
		pickup->position = *at;
		pickup->forward.i = 1.0f;
		pickup->up.k = 1.0f;
		pickup->dropped = TRUE;
		h3e_pickup_show(pickup);
	}
	h3e.carried[player] = NONE;
}

static void h3e_players_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		short p = (short)(iterator.datum_index & 0xFFFF), i;
		struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		unsigned long pressed;
		boolean alive;

		if (p < 0 || p >= H3E_MAXIMUM_PLAYERS)
			continue;
		/* (a network client that has heard its host: what a player carries, takes and deploys is the
		host's word - h3e_net_client_apply) */
		if (h3e_follows())
		{
			if (unit)
				h3e.carried_unit[p] = player->unit_index;
			h3e.want_deploy[p] = FALSE;
			continue;
		}
		alive = unit && unit->object.body_vitality > 0.0f && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
		if (!alive)
		{
			/* (dead: what it carried lies where it fell) */
			if (h3e.carried[p] != NONE)
			{
				struct object_datum *body = h3e.carried_unit[p] != NONE ? object_try_and_get(h3e.carried_unit[p]) : NULL;

				if (body)
					h3e_drop(p, &body->object.position);
				h3e.carried[p] = NONE;
			}
			h3e.buttons[p] = 0;
			h3e.want_deploy[p] = FALSE;
			continue;
		}
		h3e.carried_unit[p] = player->unit_index;
		pressed = unit->unit.control_flags & ~h3e.buttons[p];
		h3e.buttons[p] = unit->unit.control_flags;
		/* the flashlight's button deploys what is carried */
		if ((TEST_FLAG(pressed, _unit_control_integrated_light_bit) && !h3e_setting_off("HALO_H3_EQUIPMENT_BUTTON")) || h3e.want_deploy[p])
		{
			if (h3e.carried[p] != NONE)
				h3e_deploy(p, player->unit_index);
		}
		h3e.want_deploy[p] = FALSE;
		if (unit->object.parent_object_index != NONE)
			continue;
		/* a pickup in reach: taken with nothing carried; with something, on
		the action button, the two swapped */
		for (i = 0; i < h3e.pickup_count; i++)
		{
			struct h3e_pickup *pickup = &h3e.pickups[i];
			float dx, dy, dz, reach;

			if (pickup->object_index == NONE)
				continue;
			dx = pickup->position.x - unit->object.position.x;
			dy = pickup->position.y - unit->object.position.y;
			dz = pickup->position.z - unit->object.position.z;
			/* (the unit's own radius - a biped's collision radius - and the pickup's) */
			reach = h3e.kinds[pickup->kind].made_radius[0] + 0.2f;
			if (unit->object.type == _object_type_biped)
				reach = h3e.kinds[pickup->kind].made_radius[0] + biped_definition_get(unit->definition_index)->biped.collision_radius;
			if (dx * dx + dy * dy > reach * reach || dz < -0.3f || dz > 0.9f)
				continue;
			if (h3e.carried[p] != NONE && !TEST_FLAG(pressed, _unit_control_action_bit))
				continue;
			if (object_try_and_get(pickup->object_index))
				object_delete(pickup->object_index);
			pickup->object_index = NONE;
			pickup->respawn_tick = pickup->dropped || h3e.kinds[pickup->kind].spawn_seconds <= 0 ? NONE :
				game_time_get() + (long)h3e.kinds[pickup->kind].spawn_seconds * TICKS_PER_SECOND;
			{
				short taken = pickup->kind;

				if (h3e.carried[p] != NONE)
					h3e_drop(p, &pickup->position);
				h3e.carried[p] = taken;
			}
			platform_log("h3 equipment: player %d picked up %s at tick %ld", (int)p, h3e.kinds[h3e.carried[p]].pickup_name, (long)game_time_get());
			break;
		}
	}
}

static void h3e_pickups_update(void)
{
	short i;

	/* (a network client that has heard its host: the pickups are the host's - h3e_net_client_apply) */
	if (h3e_follows())
		return;

	/* (Halo 3 Forge: a pickup Forge spawns, or a
	layout played places, is one too - looked for twice a second, taken once
	and not back by itself (Forge's own respawn is the layout's); one Forge
	moves is taken where it is; one Forge deletes is gone for good.
	HALO_H3_EQUIPMENT_NEW_PICKUPS=0: the level's start's alone, as before) */
	if (!h3e_setting_off("HALO_H3_EQUIPMENT_NEW_PICKUPS"))
	{
		for (i = 0; i < h3e.pickup_count; i++)
		{
			struct h3e_pickup *pickup = &h3e.pickups[i];
			struct object_datum *object;

			if (pickup->object_index == NONE)
				continue;
			object = object_try_and_get(pickup->object_index);
			if (!object)
			{
				pickup->object_index = NONE;
				pickup->respawn_tick = NONE;
				pickup->dropped = TRUE;
				continue;
			}
			pickup->position = object->object.position;
			pickup->forward = object->object.forward;
			pickup->up = object->object.up;
		}
		if (game_time_get() % (TICKS_PER_SECOND / 2) == 0)
		{
			struct object_iterator iterator;
			struct object_datum *object;
			short k, j;

			object_iterator_new(&iterator, _object_mask_scenery, 0);
			while ((object = object_iterator_next(&iterator)) != NULL)
			{
				for (k = 0; k < h3e.kind_count; k++)
				{
					if (object->definition_index != h3e.kinds[k].made_tag[0] || h3e.kinds[k].made_tag[1] == NONE)
						continue;
					for (j = 0; j < h3e.pickup_count && h3e.pickups[j].object_index != iterator.index; j++)
						;
					if (j < h3e.pickup_count)
						break;
					/* (a slot of one gone for good, else a new one) */
					for (j = 0; j < h3e.pickup_count && !(h3e.pickups[j].dropped && h3e.pickups[j].object_index == NONE); j++)
						;
					if (j == h3e.pickup_count && h3e.pickup_count < H3E_MAXIMUM_PICKUPS)
						h3e.pickup_count++;
					if (j < h3e.pickup_count)
					{
						struct h3e_pickup *pickup = &h3e.pickups[j];

						memset(pickup, 0, sizeof(*pickup));
						pickup->kind = k;
						pickup->object_index = iterator.index;
						pickup->position = object->object.position;
						pickup->forward = object->object.forward;
						pickup->up = object->object.up;
						pickup->respawn_tick = NONE;
						pickup->dropped = TRUE;
						platform_log("h3 equipment: a new %s pickup at %.2f %.2f %.2f (placed in play: Forge's)", h3e.kinds[k].pickup_name,
							pickup->position.x, pickup->position.y, pickup->position.z);
					}
					break;
				}
			}
		}
	}
	for (i = 0; i < h3e.pickup_count; i++)
	{
		struct h3e_pickup *pickup = &h3e.pickups[i];

		if (pickup->object_index == NONE && pickup->respawn_tick != NONE && game_time_get() >= pickup->respawn_tick)
		{
			h3e_pickup_show(pickup);
			if (h3e_log())
				platform_log("h3 equipment: %s is back at %.2f %.2f %.2f", h3e.kinds[pickup->kind].pickup_name, pickup->position.x,
					pickup->position.y, pickup->position.z);
		}
	}
}

/* a deployed object's flight: a point under gravity, stopped where it
first meets the level or an object */
static void h3e_fly(struct h3e_deployed *d, struct object_datum *object)
{
	struct collision_result hit;
	real_point3d at = object->object.position;
	real_vector3d step;

	d->velocity.k -= global_gravity;
	step = d->velocity;
	memset(&hit, 0, sizeof(hit));
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&at, &step, d->object_index, &hit))
	{
		at = hit.point;
		at.x += hit.plane.n.i * 0.01f;
		at.y += hit.plane.n.j * 0.01f;
		at.z += hit.plane.n.k * 0.01f;
		if (hit.plane.n.k > 0.5f)
		{
			d->resting = TRUE, d->rest_tick = game_time_get();
			memset(&d->velocity, 0, sizeof(d->velocity));
		}
		else
		{
			/* (a wall: what of its speed went into it is gone) */
			float into = d->velocity.i * hit.plane.n.i + d->velocity.j * hit.plane.n.j + d->velocity.k * hit.plane.n.k;

			d->velocity.i -= into * hit.plane.n.i;
			d->velocity.j -= into * hit.plane.n.j;
			d->velocity.k -= into * hit.plane.n.k;
		}
	}
	else
	{
		at.x += step.i;
		at.y += step.j;
		at.z += step.k;
	}
	object_set_position(d->object_index, &at, NULL, NULL);
	/* (fallen out of the level) */
	if (at.z < -5000.0f)
		d->resting = TRUE, d->rest_tick = game_time_get();
}

static float h3e_distance(real_point3d const *a, float const *offset, real_point3d const *b)
{
	float dx = b->x - a->x - (offset ? offset[0] : 0.0f), dy = b->y - a->y - (offset ? offset[1] : 0.0f),
		dz = b->z - a->z - (offset ? offset[2] : 0.0f);

	return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* its model's animations (h3_level.c's prop_animate makes the deployed object's model
of its nodes and its graph's animations, Halo 3's names): shut ("any:idle") while it flies, its
deploy ("any:deploy": the bubble shield's petals open, the grav lift unfolds) once it lands, then
"any:emitting" again and again while it works; after its self destruct time it holds where it is.
HALO_H3_EQUIPMENT_ANIMATION=0: none (nor made) */
enum { H3E_ANIMATION_NONE, H3E_ANIMATION_IDLE, H3E_ANIMATION_DEPLOY, H3E_ANIMATION_EMITTING, H3E_ANIMATION_DONE, H3E_ANIMATION_COLLAPSE };

static boolean h3e_animation_start(struct h3e_deployed *d, char const *name)
{
	struct object_datum *object = object_try_and_get(d->object_index);
	long graph;

	if (!object || object->object.type != _object_type_scenery)
		return FALSE;
	graph = object_definition_get(object->definition_index)->object.animation_graph.index;
	if (graph == NONE || animation_graph_get_animation_by_name(graph, name) == NONE)
		return FALSE;
	scenery_animation_start(d->object_index, graph, name);
	if (getenv("HALO_H3_EQUIPMENT_LOG"))
		platform_log("h3 equipment: %s plays %s at tick %ld", h3e.kinds[d->kind].name, name, (long)game_time_get());
	return TRUE;
}

/* how long the deployed object's animation still has to run. One that ended with nothing to
follow it (the trip mine's and the radar jammer's: the engine's restart finds no animation,
and the next read of it would halt) is stopped here, the object held as it stands */
static short h3e_animation_time(struct h3e_deployed const *d)
{
	struct object_datum *object = object_try_and_get(d->object_index);
	struct scenery_datum *scenery = (struct scenery_datum *)object;

	if (!object || object->object.type != _object_type_scenery)
		return 0;
	if (TEST_FLAG(scenery->flags, 0))
	{
		long graph = object->object.animation.animation_graph_index;
		short index = object->object.animation.state.index;

		if (graph == NONE || index < 0 || index >= animation_graph_definition_get(graph)->animations.count)
		{
			scenery->flags &= ~FLAG(0);
			return 0;
		}
	}
	return scenery_get_animation_time(d->object_index);
}

static void h3e_animate(struct h3e_deployed *d)
{
	/* (every tick, whatever it plays: an idle that ends while the object still flies, too) */
	short left = h3e_animation_time(d);

	if (d->animation == H3E_ANIMATION_DONE)
		return;
	/* (the bubble's dome's collapse - h3_level.c's made "any:collapse" - played once, then held) */
	if (d->animation == H3E_ANIMATION_COLLAPSE)
	{
		if (left <= 0)
			d->animation = H3E_ANIMATION_DONE;
		return;
	}
	if (d->animation == H3E_ANIMATION_NONE)
	{
		d->animation = h3e_animation_start(d, "any:idle") ? H3E_ANIMATION_IDLE : H3E_ANIMATION_DONE;
		if (d->animation == H3E_ANIMATION_DONE && h3e_animation_start(d, "any:deploy"))
			d->animation = H3E_ANIMATION_DEPLOY;
		return;
	}
	if (d->animation == H3E_ANIMATION_IDLE && d->resting)
	{
		d->animation = h3e_animation_start(d, "any:deploy") ? H3E_ANIMATION_DEPLOY : H3E_ANIMATION_DONE;
		return;
	}
	if ((d->animation == H3E_ANIMATION_DEPLOY || d->animation == H3E_ANIMATION_EMITTING) && left <= 0)
	{
		if (!h3e_working(d) || !h3e_animation_start(d, "any:emitting"))
			d->animation = H3E_ANIMATION_DONE;
		else
			d->animation = H3E_ANIMATION_EMITTING;
	}
}

/* the bubble's dome's size, 0..1: none while it flies, grown over half a second from
where it came to rest (h3_level.c's prop_dome_growth, the deploy's first 15 frames), whole after;
whole always with HALO_H3_BUBBLE_DOME=0 or with no animations (as before) */
static float h3e_dome_size(struct h3e_deployed const *d)
{
	float t, u;

	if (h3e_setting_off("HALO_H3_BUBBLE_DOME") || d->animation == H3E_ANIMATION_NONE || d->animation == H3E_ANIMATION_DONE)
		return 1.0f;
	if (!d->resting)
		return 0.0f;
	t = (float)(game_time_get() - d->rest_tick) / 15.0f;
	if (t >= 1.0f)
		return 1.0f;
	u = 1.0f - t;
	return 1.0f - u * u * u;
}

/* a unit's middle (its bounding sphere's) */
static void h3e_unit_middle(struct object_datum const *unit, real_point3d *middle)
{
	*middle = unit->object.bounding_sphere_center;
}

static void h3e_effects(struct h3e_deployed *d, struct object_datum *object)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];
	float seconds = h3e_seconds(d);
	struct object_iterator iterator;
	struct object_datum *unit;
	boolean set_off = FALSE, moving_near = FALSE;
	real_point3d const *at = &object->object.position;

	/* (the flare's stand-in, off unless asked for: a white flash by distance) */
	if (kind->screen_exposure >= 1.0f && kind->screen_distance > 0.0f && seconds <= kind->screen_lifetime &&
		getenv("HALO_H3_EQUIPMENT_FLARE") && atoi(getenv("HALO_H3_EQUIPMENT_FLARE")))
	{
		struct data_iterator players;
		struct player_datum *player;

		data_iterator_new(&players, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&players)) != NULL)
		{
			struct object_datum *body = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
			float reach = body ? h3e_distance(at, NULL, &body->object.position) : kind->screen_distance;

			if (reach < kind->screen_distance)
			{
				struct screen_flash_definition flash;

				memset(&flash, 0, sizeof(flash));
				flash.type = 1;      /* (lighten) */
				flash.priority = 2;
				flash.duration = 0.2f;
				flash.max_intensity = 1.0f - powf(2.0f, -kind->screen_exposure * (1.0f - reach / kind->screen_distance));
				flash.screen_flash_color.alpha = 1.0f;
				flash.screen_flash_color.red = flash.screen_flash_color.green = flash.screen_flash_color.blue = 1.0f;
				player_effect_screen_flash(players.datum_index, &flash, 1.0f);
			}
		}
	}
	if ((!kind->tree && !kind->field.valid && !kind->mine && !kind->lift) || !h3e_working(d))
		return;
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((unit = object_iterator_next(&iterator)) != NULL)
	{
		boolean vehicle = unit->object.type == _object_type_vehicle;
		real_point3d middle;
		float distance;

		/* (a rider: its vehicle is what is there) */
		if (unit->object.parent_object_index != NONE || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		h3e_unit_middle(unit, &middle);
		distance = h3e_distance(at, kind->sphere_centre, &middle);
		/* the regenerator: no shield stun in its sphere */
		if (kind->tree && !vehicle && distance <= kind->sphere_radius[0] && unit->object.maximum_shield_vitality > 0.0f)
		{
			if (unit->object.shield_stun_ticks > 0 && h3e_log() && (game_time_get() % 15) == 0)
				platform_log("h3 equipment: regenerator: unit %08lx shields %.2f, stun %d ticks cleared", (unsigned long)iterator.index,
					unit->object.shield_vitality, (int)unit->object.shield_stun_ticks);
			unit->object.shield_stun_ticks = 0;
		}
		/* the power drainer: a vehicle whose hull is within its field's EMP radius (3; to the hull: half its bounding
		sphere in from the middle) has no power (h3_vehicle_stall.c) */
		if (kind->field.valid && kind->field.emp_radius > 0.0f && vehicle && seconds >= H3E_FIELD_BEGINS && !d->exploded &&
			h3e_distance(at, NULL, &middle) - 0.5f * unit->object.bounding_sphere_radius <= kind->field.emp_radius)
		{
			h3_vehicle_stall_begin(iterator.index);
		}
		/* the power drainer: its field's damage off the shields */
		if (kind->field.valid && seconds >= H3E_FIELD_BEGINS && !d->exploded && unit->object.maximum_shield_vitality > 0.0f)
		{
			float reach = h3e_distance(at, NULL, &middle);

			if (reach <= kind->field.radius[1])
			{
				float t = reach <= kind->field.core ? 1.0f : kind->field.radius[1] > kind->field.core ?
					1.0f - (reach - kind->field.core) / (kind->field.radius[1] - kind->field.core) : 0.0f;
				float points = (kind->field.lower + (kind->field.upper - kind->field.lower) * t) *
					((float)H3E_FIELD_HITS_A_SECOND / (float)TICKS_PER_SECOND);

				unit->object.shield_vitality -= points / unit->object.maximum_shield_vitality;
				if (unit->object.shield_vitality < 0.0f)
					unit->object.shield_vitality = 0.0f;
				/* (shields that are being drained do not recharge: this
				engine's stun, a second's worth kept up) */
				if (unit->object.shield_stun_ticks < TICKS_PER_SECOND)
					unit->object.shield_stun_ticks = TICKS_PER_SECOND;
			}
		}
		/* the mine: armed, someone moving in its sphere */
		if (kind->mine && seconds >= kind->arm_time && distance <= kind->sphere_radius[vehicle ? 1 : 0])
		{
			real_vector3d const *v = &unit->object.translational_velocity;
			float speed = sqrtf(v->i * v->i + v->j * v->j + v->k * v->k) * (float)TICKS_PER_SECOND;

			if (speed >= kind->trigger_velocity)
				moving_near = TRUE;
		}
		/* the lift: a unit in its pill pushed along its up, drawn to its axis */
		if (kind->lift && seconds >= kind->phantom_time)
		{
			real_vector3d const *up = &object->object.up;
			float rx = middle.x - at->x, ry = middle.y - at->y, rz = middle.z - at->z;
			float along = rx * up->i + ry * up->j + rz * up->k;
			float ox = rx - along * up->i, oy = ry - along * up->j, oz = rz - along * up->k;
			float off = sqrtf(ox * ox + oy * oy + oz * oz);
			float radius = kind->pill_radius + (vehicle ? unit->object.bounding_sphere_radius :
				biped_definition_get(unit->definition_index)->biped.collision_radius);
			/* (the unit's own sphere reaches into the pill from below and above) */
			float low = kind->pill_bottom[2] - kind->pill_radius - unit->object.bounding_sphere_radius;
			float high = kind->pill_top[2] + kind->pill_radius + unit->object.bounding_sphere_radius;

			if (off <= radius && along >= low && along <= high)
			{
				real_vector3d *v = &unit->object.translational_velocity;
				float tick = 1.0f / (float)TICKS_PER_SECOND;
				float speed = (v->i * up->i + v->j * up->j + v->k * up->k) / tick;
				float gain = kind->direction_speed - speed;

				if (gain > kind->direction_acceleration * tick)
					gain = kind->direction_acceleration * tick;
				if (gain > 0.0f)
				{
					v->i += up->i * gain * tick;
					v->j += up->j * gain * tick;
					v->k += up->k * gain * tick;
				}
				if (off > 0.01f)
				{
					float inward = -(v->i * ox + v->j * oy + v->k * oz) / off / tick;
					float pull = kind->axis_speed - inward;

					if (pull > kind->axis_acceleration * tick)
						pull = kind->axis_acceleration * tick;
					if (pull > 0.0f)
					{
						v->i -= ox / off * pull * tick;
						v->j -= oy / off * pull * tick;
						v->k -= oz / off * pull * tick;
					}
				}
				/* (a biped on the ground leaves it: this engine's bipeds
				keep to the ground they stand on) */
				if (!vehicle)
				{
					struct biped_datum *biped = (struct biped_datum *)unit;

					SET_FLAG(biped->biped.flags, _biped_airborne_bit, TRUE);
				}
			}
		}
	}
	/* (a network client that follows its host: the host's word sets it off) */
	if (kind->mine && !h3e_follows())
	{
		d->trigger_ticks = moving_near ? (short)(d->trigger_ticks + 1) : 0;
		set_off = (float)d->trigger_ticks / (float)TICKS_PER_SECOND >= kind->trigger_time || (d->forced && seconds >= kind->arm_time);
		if (set_off && !d->exploded)
		{
			d->exploded = TRUE;
			platform_log("h3 equipment: %s set off at tick %ld (%.1f s)", kind->name, (long)game_time_get(), seconds);
			h3e_end_effect(d, object);
			h3e_explode(&kind->explosion, at, d->owner_unit_index, d->object_index);
			h3e_deployed_delete(d);
		}
	}
}

/* the deployable cover's shield, as Halo 3's model has it (hlmt new damage info): the object takes
damage as the engine's own objects do - its body's and its shield's most vitality set on it as it appears
(the made collision model has none) -, the shield first. Depleted, its "shield" region shows its
"inactive" permutation and the shield's depleted effect (fx\shield_collapse) plays at the cover's markers;
not hit for the stun time (5 s), it comes back over its recharge time (0.1 s) - "active" again, the
recharging effect played. The body gone (45 points past the shield), the cover is gone with the collapse.
While it flies the shield is inactive; it rises as it comes to rest. Its collision is the whole model's
either way (the made collision model has no region for the shield alone). HALO_H3_COVER_SHIELD=0: as
before (the shield always drawn, nothing taken) */
static void h3e_cover_permutation(struct h3e_deployed const *d, short permutation)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];
	short count;
	byte *permutations;

	if (kind->cover_region == NONE || permutation == NONE || !object_try_and_get(d->object_index))
		return;
	permutations = object_get_region_permutations(d->object_index, &count);
	if (kind->cover_region < count)
		permutations[kind->cover_region] = (byte)permutation;
}

static boolean h3e_cover_update(struct h3e_deployed *d, struct object_datum *object)
{
	struct h3e_kind const *kind = &h3e.kinds[d->kind];
	long now = game_time_get();

	if (kind->cover_shield <= 0.0f || h3e_setting_off("HALO_H3_COVER_SHIELD"))
		return TRUE;
	if (!d->cover_set)
	{
		d->cover_set = TRUE;
		object->object.maximum_body_vitality = kind->cover_body > 0.0f ? kind->cover_body : 1.0f;
		object->object.maximum_shield_vitality = kind->cover_shield;
		object->object.body_vitality = 1.0f;
		object->object.shield_vitality = 1.0f;
		/* (a client that follows its host takes no damage on its copy: its shield is the host's - h3e_net_follow_deployed -
		and its end comes on the host's word) */
		SET_FLAG(object->object.damage_flags, _object_cannot_take_damage_bit, h3e_follows() && !h3e_setting_off("HALO_H3_COVER_NET"));
		d->cover_last_shield = 1.0f;
		d->cover_down = TRUE;
		h3e_cover_permutation(d, kind->cover_inactive);
	}
	if (!d->resting)
		return TRUE;
	/* (its body gone: the collapse, and gone - a following client's on the host's word alone) */
	if (object->object.body_vitality <= 0.0f && !(h3e_follows() && !h3e_setting_off("HALO_H3_COVER_NET")))
	{
		if (kind->cover_depleted_tag != NONE && !d->cover_down)
			h3e_effect_play(d, kind->cover_depleted_tag);
		platform_log("h3 equipment: %s destroyed at tick %ld (%.1f s)", kind->name, now, h3e_seconds(d));
		h3e_deployed_delete(d);
		return FALSE;
	}
	if (object->object.shield_vitality < d->cover_last_shield - 0.0001f)
		d->cover_hit_tick = now;
	/* (risen as it comes to rest, or recharged after its stun) */
	if (d->cover_down && !d->effects_stopped)
	{
		boolean first = !d->cover_hit_tick && object->object.shield_vitality >= 1.0f;

		if (!first && now - d->cover_hit_tick >= (long)(kind->cover_stun * TICKS_PER_SECOND))
		{
			object->object.shield_vitality = MIN(1.0f, object->object.shield_vitality +
				(kind->cover_recharge > 0.0f ? 1.0f / (kind->cover_recharge * TICKS_PER_SECOND) : 1.0f));
		}
		if (object->object.shield_vitality >= 1.0f)
		{
			d->cover_down = FALSE;
			h3e_cover_permutation(d, kind->cover_active);
			if (!first)
			{
				h3e_effect_play(d, kind->cover_recharging_tag);
				platform_log("h3 equipment: %s's shield back at tick %ld", kind->name, now);
			}
		}
	}
	else if (!d->cover_down && object->object.shield_vitality <= 0.0f)
	{
		d->cover_down = TRUE;
		h3e_cover_permutation(d, kind->cover_inactive);
		h3e_effect_play(d, kind->cover_depleted_tag);
		platform_log("h3 equipment: %s's shield down at tick %ld (%.1f s)", kind->name, now, h3e_seconds(d));
	}
	else if (!d->cover_down && d->cover_hit_tick && now - d->cover_hit_tick >= (long)(kind->cover_stun * TICKS_PER_SECOND))
	{
		object->object.shield_vitality = MIN(1.0f, object->object.shield_vitality +
			(kind->cover_recharge > 0.0f ? 1.0f / (kind->cover_recharge * TICKS_PER_SECOND) : 1.0f));
	}
	d->cover_last_shield = object->object.shield_vitality;
	return TRUE;
}

static void h3e_deployed_update(void)
{
	int i;

	for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
	{
		struct h3e_deployed *d = &h3e.deployed[i];
		struct object_datum *object;
		struct h3e_kind const *kind;
		float seconds;

		if (d->kind == NONE)
			continue;
		object = object_try_and_get(d->object_index);
		if (!object)
		{
			d->object_index = NONE;
			h3e_deployed_delete(d);
			continue;
		}
		kind = &h3e.kinds[d->kind];
		seconds = h3e_seconds(d);
		if (!d->resting)
			h3e_fly(d, object);
		h3e_animate(d);
		h3e_effects(d, object);
		if (d->kind == NONE)
			continue;
		/* (the deployable cover's shield) */
		if (!h3e_cover_update(d, object))
			continue;
		/* its explosion at the self destruct time; gone when its duration is up */
		if (!d->effects_stopped && kind->self_destruct > 0.0f && seconds >= kind->self_destruct)
		{
			h3e_effects_stop(d);
			/* (one that does not explode - the bubble shield -: its end's effect as it shuts down,
			and its dome's collapse, h3_level.c's, where its model has one) */
			if (!kind->explosion.valid)
			{
				/* (the cover's shield collapses at its end, its depleted effect) */
				if (kind->cover_shield > 0.0f && !d->cover_down && !h3e_setting_off("HALO_H3_COVER_SHIELD"))
				{
					d->cover_down = TRUE;
					h3e_cover_permutation(d, kind->cover_inactive);
					h3e_effect_play(d, kind->cover_depleted_tag);
				}
				h3e_end_effect(d, object);
				/* (its blast destroys it: gone with its dome and its glow, not held to the end of its duration) */
				if (kind->blast_tag != NONE)
				{
					platform_log("h3 equipment: %s destroyed at tick %ld (%.1f s)", kind->name, (long)game_time_get(), seconds);
					h3e_deployed_delete(d);
					continue;
				}
				if (d->animation != H3E_ANIMATION_NONE && h3e_animation_start(d, "any:collapse"))
					d->animation = H3E_ANIMATION_COLLAPSE;
			}
		}
		h3e_effects_update(d);
		/* (a network client that follows its host: its explosion and its end come on the host's word -
		h3e_net_client_apply -; one the host has not ended three seconds late is gone here) */
		if (h3e_follows())
		{
			float end = kind->duration > kind->self_destruct ? kind->duration : kind->self_destruct;

			if (end > 0.0f && seconds >= end + 3.0f)
				h3e_deployed_delete(d);
			continue;
		}
		if (kind->explosion.valid && kind->self_destruct > 0.0f && seconds >= kind->self_destruct && !d->exploded)
		{
			d->exploded = TRUE;
			platform_log("h3 equipment: %s explodes at tick %ld (%.1f s)", kind->name, (long)game_time_get(), seconds);
			h3e_end_effect(d, object);
			h3e_explode(&kind->explosion, &object->object.position, d->owner_unit_index, d->object_index);
			h3e_deployed_delete(d);
			continue;
		}
		if ((kind->duration > 0.0f || kind->self_destruct > 0.0f) &&
			seconds >= (kind->duration > kind->self_destruct ? kind->duration : kind->self_destruct))
		{
			platform_log("h3 equipment: %s gone at tick %ld (%.1f s)", kind->name, (long)game_time_get(), seconds);
			h3e_deployed_delete(d);
		}
	}
}

/* ---------- the network (_distributed_message_h3_equipment, network_distributed.c)

The host's word on the level's equipment, to its clients. Entries of 44 bytes, little endian, each whole by itself
(a message is any number of them, in any order; one of a kind not known is passed over):
	0	kind: 1 what a player carries, 2 a pickup, 3 a deployed object (4: a device group of a multiplayer level, below;
		5: a spike's or a firebomb's detonation, h3_grenades.c)
	1	which: the player (its index among the game's players), the pickup's or the deployed object's slot
	2	flags: bit 0 there (a player carries it, the pickup lies there, the object is deployed); a pickup's
		bit 1: one a player dropped; a deployed object's bit 1: at rest, bit 2 (not there): it ended in its
		explosion
	3	a deployable cover's shield, at rest: bit 7 down (collapsed, not yet back), bits 0-4 how much of it is left in
		31sts (0 for the rest)
	4	the equipment's kind: its deployed object's name's hash (FNV-1a, 32 bits; 0 none)
	8	its place (3 floats, world units)
	20	a deployed object's age (ticks)
	24	its owner (the unit's datum index, which a client's copy shares; -1 none)
	28	this deploy's number (16 bits, never 0; not there: the number of the one the slot held last)
	30	its facing about the level's up (16 bits: 32768 is half a turn)
	32	its velocity (3 floats, world units a tick), while it flies
The host sends an entry reliably when it changes - but for the age, and the place and velocity of one that flies
(a client flies its copy from its first place as the host does, and is put where the host's came to rest) - and a
dozen of them, round the lot, unreliably twice a second; a machine that has loaded is sent them all. A client
keeps the last of each and makes its own match (h3e_net_client_apply).

The message also carries the device groups a multiplayer level's switches set (h3_campaign_devices.inc: Orbital's base
doors), in messages of their own, whether or not the level has equipment: kind 4, byte 1 the group, byte 2's bit 0
whether a switch has set it this game, its value a float at 8. Reliably when one changes, all of them unreliably once
a second, and to a machine that has loaded. A campaign level's text its scripts raised (titles, the objective line,
objectives, navigation points: kinds 6 and 7, h3_campaign_text.c) goes the same way, in the same messages, and so does
each sound call its scripts play (kind 8, h3_campaign.c), reliably once as it plays, and a campaign level's machines'
positions and named objects' states (kinds 9 and 10, h3_campaign_devices.inc) and the looping sounds its scripts keep
playing (kind 11, h3_campaign.c) and the items it has out of the map (kind 12, h3_campaign.c).

A Halo 3 spike's or firebomb's detonation (kind 5: h3_grenades.c says its layout) goes in a message of its own, reliably
to every client as the grenade goes off, whether or not the level has equipment. */

enum
{
	H3E_NET_CARRIED = 1,
	H3E_NET_PICKUP = 2,
	H3E_NET_DEPLOYED = 3,
	H3E_NET_DEVICE_GROUP = 4,
	H3E_NET_DETONATION = 5,         /* (h3_grenades.c's) */
	H3E_NET_TEXT_STATE = 6,         /* (h3_campaign_text.c's) */
	H3E_NET_TEXT_NAV_POINT = 7,
	H3E_NET_SOUND_CALL = 8,         /* (h3_campaign.c's) */
	H3E_NET_MACHINES = 9,           /* (h3_campaign_devices.inc's) */
	H3E_NET_OBJECT_STATES = 10,
	H3E_NET_LOOP = 11,              /* (h3_campaign.c's: the scripts' looping sounds) */
	H3E_NET_PARKED = 12,            /* (h3_campaign.c's: the items out of the map) */
	H3E_NET_DEVICE_GROUPS = 64,     /* (the groups looked at) */
	H3E_NET_TEXT_ENTRIES = 17,      /* (then the campaign text's: its state and 16 navigation points) */
	H3E_NET_DEVICES_ENTRIES = 32,   /* (then a campaign level's machines and named objects) */
	H3E_NET_LOOP_ENTRIES = 16,      /* (then the scripts' looping sounds) */
	H3E_NET_LOOP_FIRST = H3E_NET_DEVICE_GROUPS + H3E_NET_TEXT_ENTRIES + H3E_NET_DEVICES_ENTRIES,
	H3E_NET_PARKED_ENTRIES = 64,    /* (then the items out of the map) */
	H3E_NET_PARKED_FIRST = H3E_NET_LOOP_FIRST + H3E_NET_LOOP_ENTRIES,
	H3E_NET_SOUND_ENTRIES = 16,     /* (then the scripts' sound calls, h3_campaign.c's: told once, never again) */
	H3E_NET_SOUND_FIRST = H3E_NET_PARKED_FIRST + H3E_NET_PARKED_ENTRIES,
	H3E_NET_LEVEL_ENTRIES = H3E_NET_SOUND_FIRST + H3E_NET_SOUND_ENTRIES,
	H3E_NET_DEVICE_REFRESH_TICKS = 30,
	H3E_NET_ENTRY_SIZE = 44,
	H3E_NET_ENTRIES = 24,           /* (a message's most: a datagram's worth) */
	H3E_NET_SLOTS = H3E_MAXIMUM_PLAYERS + H3E_MAXIMUM_PICKUPS + H3E_MAXIMUM_DEPLOYED,
	H3E_NET_REFRESH_TICKS = 15,
	H3E_NET_REFRESH_ENTRIES = 12,

	H3E_NET_THERE = 1 << 0,
	H3E_NET_DROPPED = 1 << 1,
	H3E_NET_RESTING = 1 << 1,
	H3E_NET_EXPLODED = 1 << 2
};

struct h3e_net_message
{
	struct distributed_message_header header;
	unsigned char entries[H3E_NET_ENTRIES][H3E_NET_ENTRY_SIZE];
};

static struct
{
	/* (the host) each entry as last sent (but for what is not compared), and whether it was */
	unsigned char sent[H3E_NET_SLOTS][H3E_NET_ENTRY_SIZE];
	boolean sent_known[H3E_NET_SLOTS];
	short refresh_next;
	long refresh_time;
	/* (the host) each deployed slot's last: its number, whether it exploded, where (and, on a client, whether one
	has ended there this level: a word of the host's about that number after it is stale) */
	unsigned short ended_id[H3E_MAXIMUM_DEPLOYED];
	boolean ended_known[H3E_MAXIMUM_DEPLOYED];
	boolean ended_exploded[H3E_MAXIMUM_DEPLOYED];
	real_point3d ended_at[H3E_MAXIMUM_DEPLOYED];
	/* (a client) its host heard this level; the host's last word on each entry, and whether it is yet to be
	followed; the host's pickup slots' pickups here (NONE), and which of this machine's are a slot's */
	boolean heard;
	unsigned char told[H3E_NET_SLOTS][H3E_NET_ENTRY_SIZE];
	boolean told_known[H3E_NET_SLOTS], told_fresh[H3E_NET_SLOTS];
	short pickup_of_slot[H3E_MAXIMUM_PICKUPS];
	boolean pickup_taken[H3E_MAXIMUM_PICKUPS];
	long messages, entries;
} h3e_net;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3e_net);

/* (the level's make: told_too) nothing sent, nothing heard; (a level begun again) the host tells all of it again,
and a client follows again all it was told */
static void h3e_net_reset(boolean told_too)
{
	int i;

	if (told_too)
		memset(&h3e_net, 0, sizeof(h3e_net));
	memset(h3e_net.sent_known, 0, sizeof(h3e_net.sent_known));
	memset(h3e_net.ended_id, 0, sizeof(h3e_net.ended_id));
	memset(h3e_net.ended_known, 0, sizeof(h3e_net.ended_known));
	memset(h3e_net.ended_exploded, 0, sizeof(h3e_net.ended_exploded));
	memset(h3e_net.pickup_taken, 0, sizeof(h3e_net.pickup_taken));
	for (i = 0; i < H3E_MAXIMUM_PICKUPS; i++)
		h3e_net.pickup_of_slot[i] = NONE;
	for (i = 0; i < H3E_NET_SLOTS; i++)
		h3e_net.told_fresh[i] = h3e_net.told_known[i];
}

static boolean h3e_net_on(void)
{
	return !h3e_setting_off("HALO_H3_EQUIPMENT_NET");
}

/* whether this machine is a network client that has heard its host's equipment this level: it decides none */
static boolean h3e_follows(void)
{
	return h3e_net.heard && network_game_distributed_client() && h3e_net_on();
}

/* (the host) a deployed object about to go: its slot's last */
static void h3e_net_ended(struct h3e_deployed const *d)
{
	long slot = (long)(d - h3e.deployed);
	struct object_datum *object;

	if (slot < 0 || slot >= H3E_MAXIMUM_DEPLOYED)
		return;
	h3e_net.ended_id[slot] = d->net_id;
	h3e_net.ended_known[slot] = TRUE;
	h3e_net.ended_exploded[slot] = d->exploded;
	if (d->object_index != NONE && (object = object_try_and_get(d->object_index)) != NULL)
		h3e_net.ended_at[slot] = object->object.position;
}

static unsigned long h3e_net_hash(char const *name)
{
	unsigned long hash = 2166136261UL;

	for (; *name; name++)
		hash = ((hash ^ (unsigned char)*name) * 16777619UL) & 0xFFFFFFFFUL;
	return hash ? hash : 1;
}

static short h3e_net_kind(unsigned long hash)
{
	short k;

	for (k = 0; hash && k < h3e.kind_count; k++)
	{
		if (h3e_net_hash(h3e.kinds[k].name) == hash && h3e.kinds[k].made_tag[0] != NONE && h3e.kinds[k].made_tag[1] != NONE)
			return k;
	}
	return NONE;
}

static void h3e_net_put32(unsigned char *bytes, unsigned long value)
{
	bytes[0] = (unsigned char)value, bytes[1] = (unsigned char)(value >> 8), bytes[2] = (unsigned char)(value >> 16),
		bytes[3] = (unsigned char)(value >> 24);
}

static unsigned long h3e_net_get32(unsigned char const *bytes)
{
	return (unsigned long)bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 | (unsigned long)bytes[3] << 24;
}

static void h3e_net_put_real(unsigned char *bytes, float value)
{
	uint32_t bits;

	memcpy(&bits, &value, sizeof(bits));
	h3e_net_put32(bytes, bits);
}

static float h3e_net_get_real(unsigned char const *bytes)
{
	uint32_t bits = (uint32_t)h3e_net_get32(bytes);
	float value;

	memcpy(&value, &bits, sizeof(value));
	/* (a number the game can take) */
	return value == value && value > -100000.0f && value < 100000.0f ? value : 0.0f;
}

/* (the host) an entry of the lot (the players', then the pickups', then the deployed objects'), as it is now;
FALSE: none (a pickup slot never used) */
static boolean h3e_net_entry(int which, unsigned char *entry)
{
	memset(entry, 0, H3E_NET_ENTRY_SIZE);
	h3e_net_put32(entry + 24, (unsigned long)NONE);
	if (which < H3E_MAXIMUM_PLAYERS)
	{
		entry[0] = H3E_NET_CARRIED;
		entry[1] = (unsigned char)which;
		if (h3e.carried[which] != NONE)
		{
			entry[2] = H3E_NET_THERE;
			h3e_net_put32(entry + 4, h3e_net_hash(h3e.kinds[h3e.carried[which]].name));
		}
		return TRUE;
	}
	which -= H3E_MAXIMUM_PLAYERS;
	if (which < H3E_MAXIMUM_PICKUPS)
	{
		struct h3e_pickup const *pickup = &h3e.pickups[which];

		if (which >= h3e.pickup_count)
			return FALSE;
		entry[0] = H3E_NET_PICKUP;
		entry[1] = (unsigned char)which;
		entry[2] = (unsigned char)((pickup->object_index != NONE ? H3E_NET_THERE : 0) | (pickup->dropped ? H3E_NET_DROPPED : 0));
		h3e_net_put32(entry + 4, h3e_net_hash(h3e.kinds[pickup->kind].name));
		h3e_net_put_real(entry + 8, pickup->position.x);
		h3e_net_put_real(entry + 12, pickup->position.y);
		h3e_net_put_real(entry + 16, pickup->position.z);
		return TRUE;
	}
	which -= H3E_MAXIMUM_PICKUPS;
	{
		struct h3e_deployed const *d = &h3e.deployed[which];
		struct object_datum *object = d->kind != NONE ? object_try_and_get(d->object_index) : NULL;

		entry[0] = H3E_NET_DEPLOYED;
		entry[1] = (unsigned char)which;
		if (!object)
		{
			entry[2] = h3e_net.ended_exploded[which] ? H3E_NET_EXPLODED : 0;
			h3e_net_put_real(entry + 8, h3e_net.ended_at[which].x);
			h3e_net_put_real(entry + 12, h3e_net.ended_at[which].y);
			h3e_net_put_real(entry + 16, h3e_net.ended_at[which].z);
			entry[28] = (unsigned char)h3e_net.ended_id[which], entry[29] = (unsigned char)(h3e_net.ended_id[which] >> 8);
			return TRUE;
		}
		entry[2] = (unsigned char)(H3E_NET_THERE | (d->resting ? H3E_NET_RESTING : 0));
		/* (a deployable cover's shield, the host's: its clients' were each their own, so a cover the host's shots had
		brought down still stood whole on every client) */
		if (h3e.kinds[d->kind].cover_shield > 0.0f && d->resting && d->cover_set && !h3e_setting_off("HALO_H3_COVER_NET"))
		{
			float left = object->object.shield_vitality < 0.0f ? 0.0f : object->object.shield_vitality > 1.0f ? 1.0f : object->object.shield_vitality;

			entry[3] = (unsigned char)((d->cover_down ? 0x80 : 0) | (unsigned char)(left * 31.0f + 0.5f));
		}
		h3e_net_put32(entry + 4, h3e_net_hash(h3e.kinds[d->kind].name));
		h3e_net_put_real(entry + 8, object->object.position.x);
		h3e_net_put_real(entry + 12, object->object.position.y);
		h3e_net_put_real(entry + 16, object->object.position.z);
		h3e_net_put32(entry + 20, (unsigned long)(game_time_get() - d->born_tick));
		h3e_net_put32(entry + 24, (unsigned long)d->owner_unit_index);
		entry[28] = (unsigned char)d->net_id, entry[29] = (unsigned char)(d->net_id >> 8);
		{
			long turn = (long)(atan2f(object->object.forward.j, object->object.forward.i) * (32768.0f / 3.14159265f));

			entry[30] = (unsigned char)turn, entry[31] = (unsigned char)(turn >> 8);
		}
		if (!d->resting)
		{
			h3e_net_put_real(entry + 32, d->velocity.i);
			h3e_net_put_real(entry + 36, d->velocity.j);
			h3e_net_put_real(entry + 40, d->velocity.k);
		}
	}
	return TRUE;
}

/* (the host) an entry as it is compared with the last sent: not its age, nor - while it flies - where it is */
static void h3e_net_compared(unsigned char const *entry, unsigned char *compared)
{
	memcpy(compared, entry, H3E_NET_ENTRY_SIZE);
	if (entry[0] != H3E_NET_DEPLOYED)
		return;
	memset(compared + 20, 0, 4);
	if ((entry[2] & H3E_NET_THERE) && !(entry[2] & H3E_NET_RESTING))
	{
		memset(compared + 8, 0, 12);
		memset(compared + 32, 0, 12);
	}
}

static boolean h3e_net_host(void)
{
	return h3e.any && h3e.resolved && h3_level_direct_loaded() && game_connection() == _game_connection_network_server && h3e_net_on();
}

unsigned short h3_equipment_net_entry_size(void)
{
	return H3E_NET_ENTRY_SIZE;
}

/* (the host) entry 'which' of the level's own: a device group (0 to 63), the campaign text's, a campaign level's
machines' and named objects', else a scripted sound call's */
static boolean h3e_net_level_entry(int which, unsigned char *entry)
{
	if (which < H3E_NET_DEVICE_GROUPS)
		return h3_campaign_net_group_entry(which, entry);
	if (which < H3E_NET_DEVICE_GROUPS + H3E_NET_TEXT_ENTRIES)
		return h3_campaign_text_net_entry(which - H3E_NET_DEVICE_GROUPS, entry);
	if (which < H3E_NET_LOOP_FIRST)
		return h3_campaign_net_devices_entry(which - H3E_NET_DEVICE_GROUPS - H3E_NET_TEXT_ENTRIES, entry);
	if (which < H3E_NET_PARKED_FIRST)
		return h3_campaign_net_loop_entry(which - H3E_NET_LOOP_FIRST, entry);
	if (which < H3E_NET_SOUND_FIRST)
		return h3_campaign_net_park_entry(which - H3E_NET_PARKED_FIRST, entry);
	return h3_campaign_net_sound_entry(which - H3E_NET_SOUND_FIRST, entry);
}

/* (the host) a message of the level's own entries sent when full or done (count back to 0) */
static void h3e_net_level_flush(struct h3e_net_message *message, short *count, long machine_index, boolean reliably)
{
	if (!*count)
		return;
	if (machine_index != NONE)
		distributed_send_to_machine_reliably(machine_index, message, _distributed_message_h3_equipment, *count,
			(word)(sizeof(message->header) + (size_t)*count * H3E_NET_ENTRY_SIZE));
	else
		distributed_send(message, _distributed_message_h3_equipment, *count,
			(word)(sizeof(message->header) + (size_t)*count * H3E_NET_ENTRY_SIZE),
			reliably ? _distributed_to_clients_reliably : _distributed_to_clients);
	*count = 0;
}

/* (the host) a multiplayer level's device groups, a campaign level's text and its scripts' sound calls: machine_index
NONE - those that changed to every client, reliably, and the groups and text again once a second; else the groups and
text to that machine (a sound call is told once, as it plays) */
static void h3e_net_device_groups(long machine_index)
{
	static unsigned char sent[H3E_NET_LEVEL_ENTRIES][H3E_NET_ENTRY_SIZE];
	static boolean sent_known[H3E_NET_LEVEL_ENTRIES];
	static long sent_tick, refresh_tick;
	struct h3e_net_message message;
	long now = game_time_get();
	boolean refresh;
	short count = 0, all = 0;
	int which;

	if (!h3_level_direct_loaded() || game_connection() != _game_connection_network_server || !h3e_net_on())
		return;
	/* (a game begun again: everything told again) */
	if (now < sent_tick)
		memset(sent_known, 0, sizeof(sent_known));
	sent_tick = now;
	refresh = machine_index == NONE && (now - refresh_tick >= H3E_NET_DEVICE_REFRESH_TICKS || now < refresh_tick);
	for (which = 0; which < H3E_NET_LEVEL_ENTRIES; which++)
	{
		boolean sound = which >= H3E_NET_SOUND_FIRST;

		if ((sound && machine_index != NONE) || !h3e_net_level_entry(which, message.entries[count]))
			continue;
		if (!sound)
			all++;
		if (machine_index == NONE && sent_known[which] && !memcmp(sent[which], message.entries[count], H3E_NET_ENTRY_SIZE))
			continue;
		if (machine_index == NONE)
		{
			memcpy(sent[which], message.entries[count], H3E_NET_ENTRY_SIZE);
			sent_known[which] = TRUE;
			if (h3e_log() && which < H3E_NET_DEVICE_GROUPS)
				platform_log("h3 equipment: network: tick %ld: device group %d %s at %d (to every client)", now, which,
					(message.entries[count][2] & 1) ? "set" : "as the level starts it", (int)(message.entries[count][11] != 0));
		}
		if (++count == H3E_NET_ENTRIES)
			h3e_net_level_flush(&message, &count, machine_index, TRUE);
	}
	h3e_net_level_flush(&message, &count, machine_index, TRUE);
	if (!refresh || !all)
		return;
	refresh_tick = now;
	for (which = 0; which < H3E_NET_SOUND_FIRST; which++)
	{
		if (h3e_net_level_entry(which, message.entries[count]) && ++count == H3E_NET_ENTRIES)
			h3e_net_level_flush(&message, &count, NONE, FALSE);
	}
	h3e_net_level_flush(&message, &count, NONE, FALSE);
}

/* (the host, network_distributed.c's tick) what changed, reliably; a dozen of the lot, unreliably, twice a second */
void h3_equipment_net_host_tick(void)
{
	struct h3e_net_message message;
	unsigned char compared[H3E_NET_ENTRY_SIZE];
	short count = 0;
	int which, looked;

	h3e_net_device_groups(NONE);
	if (!h3e_net_host())
		return;
	for (which = 0; which < H3E_NET_SLOTS; which++)
	{
		if (!h3e_net_entry(which, message.entries[count]))
			continue;
		h3e_net_compared(message.entries[count], compared);
		if (h3e_net.sent_known[which] && !memcmp(compared, h3e_net.sent[which], H3E_NET_ENTRY_SIZE))
			continue;
		memcpy(h3e_net.sent[which], compared, H3E_NET_ENTRY_SIZE);
		h3e_net.sent_known[which] = TRUE;
		if (h3e_log())
			platform_log("h3 equipment: network: tick %ld: kind %d of %d %s (to every client)", (long)game_time_get(), (int)message.entries[count][0],
				(int)message.entries[count][1], (message.entries[count][2] & H3E_NET_THERE) ? "there" : "not there");
		if (++count == H3E_NET_ENTRIES)
		{
			distributed_send(&message, _distributed_message_h3_equipment, count,
				(word)(sizeof(message.header) + (size_t)count * H3E_NET_ENTRY_SIZE), _distributed_to_clients_reliably);
			count = 0;
		}
	}
	if (count)
		distributed_send(&message, _distributed_message_h3_equipment, count,
			(word)(sizeof(message.header) + (size_t)count * H3E_NET_ENTRY_SIZE), _distributed_to_clients_reliably);
	if (game_time_get() - h3e_net.refresh_time < H3E_NET_REFRESH_TICKS && game_time_get() >= h3e_net.refresh_time)
		return;
	h3e_net.refresh_time = game_time_get();
	for (count = 0, looked = 0; looked < H3E_NET_SLOTS && count < H3E_NET_REFRESH_ENTRIES; looked++)
	{
		which = h3e_net.refresh_next;
		h3e_net.refresh_next = (short)((h3e_net.refresh_next + 1) % H3E_NET_SLOTS);
		if (h3e_net_entry(which, message.entries[count]))
			count++;
	}
	if (count)
		distributed_send(&message, _distributed_message_h3_equipment, count,
			(word)(sizeof(message.header) + (size_t)count * H3E_NET_ENTRY_SIZE), _distributed_to_clients);
}

/* (the host) all of it to a machine that has loaded, reliably */
void h3_equipment_net_send_all(long machine_index)
{
	struct h3e_net_message message;
	short count = 0;
	int which;

	h3e_net_device_groups(machine_index);
	if (!h3e_net_host())
		return;
	for (which = 0; which < H3E_NET_SLOTS; which++)
	{
		if (!h3e_net_entry(which, message.entries[count]))
			continue;
		if (++count == H3E_NET_ENTRIES)
		{
			distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_h3_equipment, count,
				(word)(sizeof(message.header) + (size_t)count * H3E_NET_ENTRY_SIZE));
			count = 0;
		}
	}
	if (count)
		distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_h3_equipment, count,
			(word)(sizeof(message.header) + (size_t)count * H3E_NET_ENTRY_SIZE));
}

/* a message of the kind: the host's, on a client - kept, and followed at this machine's next tick */
static void h3e_net_point(unsigned char const *bytes, real_point3d *point);

void h3_equipment_net_handle(void const *entries, short count, long machine_index)
{
	unsigned char const *bytes = (unsigned char const *)entries;
	short index;

	if (machine_index != NONE || !network_game_distributed_client() || !h3_level_direct_loaded())
		return;
	/* (a grenade's detonation: h3_grenades.c's, whatever the equipment's switch) */
	if (count > 0 && bytes[0] == H3E_NET_DETONATION)
	{
		for (index = 0; index < count; index++)
		{
			if (bytes[(size_t)index * H3E_NET_ENTRY_SIZE] == H3E_NET_DETONATION)
				h3_grenades_net_told(bytes + (size_t)index * H3E_NET_ENTRY_SIZE);
		}
		return;
	}
	if (!h3e_net_on())
		return;
	/* (a multiplayer level's device groups and a campaign level's text come in messages of their own) */
	if (count > 0 && (bytes[0] == H3E_NET_DEVICE_GROUP || bytes[0] == H3E_NET_TEXT_STATE || bytes[0] == H3E_NET_TEXT_NAV_POINT ||
		bytes[0] == H3E_NET_SOUND_CALL || bytes[0] == H3E_NET_MACHINES || bytes[0] == H3E_NET_OBJECT_STATES || bytes[0] == H3E_NET_LOOP ||
		bytes[0] == H3E_NET_PARKED))
	{
		for (index = 0; index < count; index++)
		{
			unsigned char const *entry = bytes + (size_t)index * H3E_NET_ENTRY_SIZE;

			if (entry[0] == H3E_NET_DEVICE_GROUP)
				h3_campaign_net_group_told(entry);
			else if (entry[0] == H3E_NET_TEXT_STATE || entry[0] == H3E_NET_TEXT_NAV_POINT)
				h3_campaign_text_net_told(entry);
			else if (entry[0] == H3E_NET_SOUND_CALL)
				h3_campaign_net_sound_told(entry);
			else if (entry[0] == H3E_NET_MACHINES || entry[0] == H3E_NET_OBJECT_STATES)
				h3_campaign_net_devices_told(entry);
			else if (entry[0] == H3E_NET_LOOP)
				h3_campaign_net_loop_told(entry);
			else if (entry[0] == H3E_NET_PARKED)
				h3_campaign_net_park_told(entry);
		}
		return;
	}
	if (!h3e.any)
		return;
	if (!h3e_net.heard)
		platform_log("h3 equipment: network: the host's equipment heard: this machine follows it");
	h3e_net.heard = TRUE;
	h3e_net.messages++;
	for (index = 0; index < count; index++)
	{
		unsigned char const *entry = bytes + (size_t)index * H3E_NET_ENTRY_SIZE;
		int which;

		if (entry[0] == H3E_NET_CARRIED && entry[1] < H3E_MAXIMUM_PLAYERS)
			which = entry[1];
		else if (entry[0] == H3E_NET_PICKUP && entry[1] < H3E_MAXIMUM_PICKUPS)
			which = H3E_MAXIMUM_PLAYERS + entry[1];
		else if (entry[0] == H3E_NET_DEPLOYED && entry[1] < H3E_MAXIMUM_DEPLOYED)
			which = H3E_MAXIMUM_PLAYERS + H3E_MAXIMUM_PICKUPS + entry[1];
		else
			continue;
		/* (a place or a speed no world has, a damaged message's: dropped, as
		the other kinds' are - network_distributed.c) */
		if (entry[0] != H3E_NET_CARRIED)
		{
			real_point3d at, speed;

			h3e_net_point(entry + 8, &at);
			h3e_net_point(entry + 32, &speed);
			if (!distributed_point_valid(&at, UNIT_WORLD_BOUND) ||
				(entry[0] == H3E_NET_DEPLOYED && !distributed_point_valid(&speed, UNIT_WORLD_BOUND)))
			{
				continue;
			}
		}
		memcpy(h3e_net.told[which], entry, H3E_NET_ENTRY_SIZE);
		h3e_net.told_known[which] = h3e_net.told_fresh[which] = TRUE;
		h3e_net.entries++;
	}
}

static void h3e_net_point(unsigned char const *bytes, real_point3d *point)
{
	point->x = h3e_net_get_real(bytes);
	point->y = h3e_net_get_real(bytes + 4);
	point->z = h3e_net_get_real(bytes + 8);
}

/* (a client) a pickup as its host has it: this machine's own at that place (the level's, made as the host's was)
or a new one; there or taken */
static void h3e_net_client_pickup(unsigned char const *entry)
{
	short slot = entry[1], k = h3e_net_kind(h3e_net_get32(entry + 4)), c = h3e_net.pickup_of_slot[slot], i;
	struct h3e_pickup *pickup;
	real_point3d at;
	boolean moved;

	h3e_net_point(entry + 8, &at);
	if (c == NONE && k != NONE)
	{
		for (i = 0; i < h3e.pickup_count && c == NONE; i++)
		{
			if (!h3e_net.pickup_taken[i] && h3e.pickups[i].kind == k && h3e_distance(&h3e.pickups[i].position, NULL, &at) < 0.25f)
				c = i;
		}
		if (c == NONE && h3e.pickup_count < H3E_MAXIMUM_PICKUPS)
		{
			c = h3e.pickup_count++;
			memset(&h3e.pickups[c], 0, sizeof(h3e.pickups[c]));
			h3e.pickups[c].kind = k;
			h3e.pickups[c].object_index = NONE;
			h3e.pickups[c].position = at;
			h3e.pickups[c].forward.i = 1.0f;
			h3e.pickups[c].up.k = 1.0f;
		}
		if (c == NONE)
			return;
		h3e_net.pickup_of_slot[slot] = c;
		h3e_net.pickup_taken[c] = TRUE;
	}
	if (c == NONE)
		return;
	pickup = &h3e.pickups[c];
	if (pickup->object_index != NONE && !object_try_and_get(pickup->object_index))
		pickup->object_index = NONE;
	/* (the slot another kind's now - the host's dropped one made again -, or one this machine cannot make) */
	if (k == NONE || pickup->kind != k)
	{
		if (pickup->object_index != NONE)
			object_delete(pickup->object_index);
		pickup->object_index = NONE;
		if (k == NONE)
			return;
		pickup->kind = k;
		pickup->forward.i = 1.0f, pickup->forward.j = pickup->forward.k = 0.0f;
		pickup->up.i = pickup->up.j = 0.0f, pickup->up.k = 1.0f;
	}
	moved = h3e_distance(&pickup->position, NULL, &at) > 0.01f;
	pickup->position = at;
	pickup->dropped = (entry[2] & H3E_NET_DROPPED) != 0;
	pickup->respawn_tick = NONE;
	if (entry[2] & H3E_NET_THERE)
	{
		if (pickup->object_index == NONE)
		{
			h3e_pickup_show(pickup);
			if (h3e_log())
				platform_log("h3 equipment: network: tick %ld: pickup %d (%s) there at %.2f %.2f %.2f", (long)game_time_get(), (int)slot,
					h3e.kinds[k].pickup_name, at.x, at.y, at.z);
		}
		else if (moved)
			object_set_position(pickup->object_index, &at, NULL, NULL);
	}
	else if (pickup->object_index != NONE)
	{
		object_delete(pickup->object_index);
		pickup->object_index = NONE;
		if (h3e_log())
			platform_log("h3 equipment: network: tick %ld: pickup %d (%s) taken", (long)game_time_get(), (int)slot, h3e.kinds[k].pickup_name);
	}
}

/* (a client) a deployed object as its host has it, in the host's slot: made (a new number), put where the host's
came to rest, ended - with its explosion's effect, where the host's exploded - */
static void h3e_net_client_deployed(unsigned char const *entry)
{
	struct h3e_deployed *d = &h3e.deployed[entry[1]];
	unsigned short id = (unsigned short)(entry[28] | entry[29] << 8);
	short k = h3e_net_kind(h3e_net_get32(entry + 4));
	struct object_datum *object = d->kind != NONE ? object_try_and_get(d->object_index) : NULL;
	real_point3d at;
	long age = (long)(int)h3e_net_get32(entry + 20);

	h3e_net_point(entry + 8, &at);
	if (!(entry[2] & H3E_NET_THERE) || k == NONE)
	{
		if (d->kind == NONE)
			return;
		if (object && (entry[2] & H3E_NET_EXPLODED) && d->net_id == id && !d->exploded)
		{
			d->exploded = TRUE;
			platform_log("h3 equipment: %s explodes at tick %ld (%.1f s; the host's word)", h3e.kinds[d->kind].name, (long)game_time_get(),
				h3e_seconds(d));
			object_set_position(d->object_index, &at, NULL, NULL);
			h3e_end_effect(d, object);
		}
		else
			platform_log("h3 equipment: %s gone at tick %ld (%.1f s; the host's word)", h3e.kinds[d->kind].name, (long)game_time_get(),
				h3e_seconds(d));
		h3e_deployed_delete(d);
		return;
	}
	if (age < 0)
		age = 0;
	if (!object || d->net_id != id || d->kind != k)
	{
		float turn = (float)(short)(entry[30] | entry[31] << 8) * (3.14159265f / 32768.0f);
		real_vector3d facing, velocity;
		float end = h3e.kinds[k].duration > h3e.kinds[k].self_destruct ? h3e.kinds[k].duration : h3e.kinds[k].self_destruct;

		/* (one this machine ended late, told once more before the host's end came) */
		if (end > 0.0f && (float)age / (float)TICKS_PER_SECOND >= end)
			return;
		/* (one this machine has ended already - at its self destruct, as the host does - told once more by a refresh
		the host sent before its end: made again, it stood a tick where the host's had been before it went, a
		regenerator on Construct. HALO_H3_EQUIPMENT_STALE=0: made again, as before) */
		if (!object && h3e_net.ended_known[entry[1]] && h3e_net.ended_id[entry[1]] == id && !h3e_setting_off("HALO_H3_EQUIPMENT_STALE"))
			return;
		facing.i = cosf(turn), facing.j = sinf(turn), facing.k = 0.0f;
		velocity.i = h3e_net_get_real(entry + 32) * (float)TICKS_PER_SECOND;
		velocity.j = h3e_net_get_real(entry + 36) * (float)TICKS_PER_SECOND;
		velocity.k = h3e_net_get_real(entry + 40) * (float)TICKS_PER_SECOND;
		if (!h3e_deploy_in(d, k, &at, &facing, &velocity, (long)(int)h3e_net_get32(entry + 24)))
			return;
		d->net_id = id;
		d->born_tick = game_time_get() - age;
		if (entry[2] & H3E_NET_RESTING)
		{
			d->resting = TRUE;
			d->rest_tick = d->born_tick;
			memset(&d->velocity, 0, sizeof(d->velocity));
		}
		return;
	}
	/* (its age the host's, where this machine's clock has it some ticks off) */
	if (game_time_get() - d->born_tick - age > 6 || game_time_get() - d->born_tick - age < -6)
		d->born_tick = game_time_get() - age;
	if (entry[2] & H3E_NET_RESTING)
	{
		if (!d->resting || h3e_distance(&object->object.position, NULL, &at) > 0.01f)
			object_set_position(d->object_index, &at, NULL, NULL);
		if (!d->resting)
		{
			d->resting = TRUE;
			d->rest_tick = game_time_get();
			memset(&d->velocity, 0, sizeof(d->velocity));
			platform_log("h3 equipment: %s at rest at %.2f %.2f %.2f at tick %ld (the host's word)", h3e.kinds[d->kind].name, at.x, at.y, at.z,
				(long)game_time_get());
		}
		/* (a deployable cover's shield, the host's: this machine's cover then goes down and comes back with it,
		h3e_cover_update - its own permutation and effects -, a client's shots dealing nothing it keeps) */
		if (h3e.kinds[d->kind].cover_shield > 0.0f && d->cover_set && entry[3] && !h3e_setting_off("HALO_H3_COVER_NET"))
		{
			float left = (float)(entry[3] & 0x1F) / 31.0f;
			boolean down = (entry[3] & 0x80) != 0;

			if (down && !d->cover_down)
				left = 0.0f;
			if (fabsf(object->object.shield_vitality - left) > 0.5f / 31.0f || (down && !d->cover_down) || (!down && d->cover_down && left >= 1.0f))
			{
				object->object.shield_vitality = left;
				if (h3e_log())
					platform_log("h3 equipment: %s's shield %.2f%s at tick %ld (the host's word)", h3e.kinds[d->kind].name, left,
						down ? " (down)" : "", (long)game_time_get());
			}
		}
	}
	else if (d->resting || h3e_distance(&object->object.position, NULL, &at) > 1.0f)
	{
		/* (the host's flies still, or flies elsewhere) */
		d->resting = FALSE;
		object_set_position(d->object_index, &at, NULL, NULL);
		d->velocity.i = h3e_net_get_real(entry + 32);
		d->velocity.j = h3e_net_get_real(entry + 36);
		d->velocity.k = h3e_net_get_real(entry + 40);
	}
}

/* (a client, each tick) the host's word it has not followed yet, followed */
static void h3e_net_client_apply(void)
{
	int which;

	if (!h3e_follows())
		return;
	for (which = 0; which < H3E_NET_SLOTS; which++)
	{
		unsigned char const *entry = h3e_net.told[which];

		if (!h3e_net.told_fresh[which])
			continue;
		h3e_net.told_fresh[which] = FALSE;
		switch (entry[0])
		{
		case H3E_NET_CARRIED:
		{
			short k = (entry[2] & H3E_NET_THERE) ? h3e_net_kind(h3e_net_get32(entry + 4)) : NONE;

			if (h3e.carried[entry[1]] != k)
				platform_log("h3 equipment: player %d %s %s at tick %ld (the host's word)", (int)entry[1], k != NONE ? "carries" : "no longer carries",
					h3e.kinds[k != NONE ? k : h3e.carried[entry[1]]].pickup_name, (long)game_time_get());
			h3e.carried[entry[1]] = k;
			break;
		}
		case H3E_NET_PICKUP:
			h3e_net_client_pickup(entry);
			break;
		case H3E_NET_DEPLOYED:
			h3e_net_client_deployed(entry);
			break;
		}
	}
}

/* (the host, network_damage.c: a client's hit report) whether one of the host's bubble shields stands between: a
shot's line from the shooter's head to where it hit crosses one's sphere, or an explosion is on one side of one and
its target on the other. The block is the host's: a client whose own copy let the shot through is not believed */
boolean h3_equipment_net_refuses_hit(long shooter_unit_index, boolean explosion, union real_point3d const *at,
	union real_point3d const *target)
{
	real_point3d from;
	int i;

	if (h3e.bubbles <= 0 || !h3e.any || !h3e.resolved || !h3_level_direct_loaded() || !h3e_net_on())
		return FALSE;
	if (explosion)
		from = *at;
	else if (shooter_unit_index != NONE && unit_try_and_get(shooter_unit_index))
		unit_get_head_position(shooter_unit_index, &from);
	else
		return FALSE;
	for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
	{
		struct h3e_deployed const *d = &h3e.deployed[i];
		struct object_datum *object;
		struct h3e_kind const *kind;
		real_point3d const *to = explosion ? target : at;
		float grown, radius, c[3], f[3], v[3], a, b, cc, disc, t0, t1;
		boolean from_in, to_in;

		if (d->kind == NONE || !h3e.kinds[d->kind].bubble || !h3e_working(d) || !(object = object_try_and_get(d->object_index)))
			continue;
		kind = &h3e.kinds[d->kind];
		grown = h3e_dome_size(d);
		if (grown < 0.5f)
			continue;
		/* (a little inside its surface: a hit at the surface itself is the bubble's own doubt) */
		radius = kind->bubble_radius * grown * 0.95f;
		c[0] = object->object.position.x + kind->bubble_centre[0] * grown;
		c[1] = object->object.position.y + kind->bubble_centre[1] * grown;
		c[2] = object->object.position.z + kind->bubble_centre[2] * grown;
		f[0] = from.x - c[0], f[1] = from.y - c[1], f[2] = from.z - c[2];
		v[0] = to->x - from.x, v[1] = to->y - from.y, v[2] = to->z - from.z;
		from_in = f[0] * f[0] + f[1] * f[1] + f[2] * f[2] < radius * radius;
		to_in = (to->x - c[0]) * (to->x - c[0]) + (to->y - c[1]) * (to->y - c[1]) + (to->z - c[2]) * (to->z - c[2]) < radius * radius;
		if (from_in != to_in)
			return TRUE;
		if (explosion || from_in)
			continue;
		/* (a shot from outside to outside: through it) */
		a = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
		b = 2.0f * (f[0] * v[0] + f[1] * v[1] + f[2] * v[2]);
		cc = f[0] * f[0] + f[1] * f[1] + f[2] * f[2] - radius * radius;
		disc = b * b - 4.0f * a * cc;
		if (a < 1e-12f || disc <= 0.0f)
			continue;
		t0 = (-b - sqrtf(disc)) / (2.0f * a);
		t1 = (-b + sqrtf(disc)) / (2.0f * a);
		if (t0 > 0.0f && t1 < 1.0f)
			return TRUE;
	}
	return FALSE;
}

/* ---------- team colours */

/* a team game's players in Halo 3's own team colours: the multiplayer globals' (h3_level.c reads
them with the level - red 0, blue 1, ...) as their armour's primary colour, the change colour this engine's
placement gives a player's unit (A) and the Spartan's and the Elite's multipurpose maps tint by the change
colour map's red. Their secondary colour stays the player's own, as Halo 3's team games keep it. Before:
this engine's own team red and blue (1 0 0, 0 0 1). HALO_H3_TEAM_COLOURS=0: as before */
static void h3_team_colours_update(void)
{
	static int on = -1;
	struct data_iterator iterator;
	struct player_datum *player;

	if (on < 0)
		on = !getenv("HALO_H3_TEAM_COLOURS") || atoi(getenv("HALO_H3_TEAM_COLOURS")) != 0;
	if (!on || h3_level_team_colour_count < 2 || !player_data || !game_engine_running() || !game_engine_has_teams())
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *object;
		real_rgb_color colour;

		if (player->unit_index == NONE || player->team_index < 0 || player->team_index >= h3_level_team_colour_count ||
			!(object = (struct object_datum *)object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit)))
		{
			continue;
		}
		/* (the tag's colours are linear light; this engine's textures and the change colour that multiplies
		them hold its square root) */
		colour.red = sqrtf(h3_level_team_colours[player->team_index][0]);
		colour.green = sqrtf(h3_level_team_colours[player->team_index][1]);
		colour.blue = sqrtf(h3_level_team_colours[player->team_index][2]);
		object->object.base_change_colors[0] = object->object.outgoing_change_colors[0] = colour;
		{
			static long said;

			if (said < 8 && HALO_ENV_TICK("HALO_H3_TEAM_COLOURS_LOG"))
			{
				said++;
				platform_log("h3 team colours: player %ld (team %d): its armour's primary %.2f %.2f %.2f", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index),
					(int)player->team_index, colour.red, colour.green, colour.blue);
			}
		}
	}
	/* the flags of a team game (Capture the Flag: the engine's flag objects, their owner team set
	as they are made) in their team's colour too, as Halo 3's flag takes its team's: the flag's change colour A.
	HALO_H3_FLAG_COLOURS=0: as before */
	if (!HALO_ENV_TICK("HALO_H3_FLAG_COLOURS") || atoi(HALO_ENV_TICK("HALO_H3_FLAG_COLOURS")))
	{
		struct object_iterator objects;
		struct object_datum *flag;

		object_iterator_new(&objects, _object_mask_weapon, 0);
		while ((flag = (struct object_datum *)object_iterator_next(&objects)) != NULL)
		{
			char const *name = tag_get_name(flag->definition_index);
			short team = flag->object.owner_team_index;
			real_rgb_color colour;

			if (team < 0 || team >= h3_level_team_colour_count || !name || !strstr(name, "flag\\flag"))
				continue;
			colour.red = sqrtf(h3_level_team_colours[team][0]);
			colour.green = sqrtf(h3_level_team_colours[team][1]);
			colour.blue = sqrtf(h3_level_team_colours[team][2]);
			flag->object.base_change_colors[0] = flag->object.outgoing_change_colors[0] = colour;
		}
	}
}

/* ---------- public code: the game */

/* ---------- the level's own effects */

/* (512: Halo 3: ODST's hub has 161 effect scenery placements of one to three effects each, made by its scripts a
folder at a time) */
enum { H3E_LEVEL_EFFECTS = 512 };

static struct
{
	long count, seen_scenario;
	boolean resolved;
	struct
	{
		char name[128];
		real_point3d point;
		real_vector3d forward;
		long tag, effect;
		/* (one a script makes: its object name's index and its editor folder; waits until it is made) */
		short object_name, folder;
		boolean waits;
	} places[H3E_LEVEL_EFFECTS];
} h3e_level;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3e_level);

void h3_level_effects_clear(void)
{
	memset(&h3e_level, 0, sizeof(h3e_level));
	h3e_level.seen_scenario = NONE;
}

void h3_level_effect_add(char const *effect, float const point[3], float const forward[3])
{
	long i = h3e_level.count;

	if (i >= H3E_LEVEL_EFFECTS || strlen(effect) >= sizeof(h3e_level.places[0].name))
		return;
	snprintf(h3e_level.places[i].name, sizeof(h3e_level.places[i].name), "%s", effect);
	h3e_level.places[i].point.x = point[0], h3e_level.places[i].point.y = point[1], h3e_level.places[i].point.z = point[2];
	h3e_level.places[i].forward.i = forward[0], h3e_level.places[i].forward.j = forward[1], h3e_level.places[i].forward.k = forward[2];
	h3e_level.places[i].tag = h3e_level.places[i].effect = NONE;
	h3e_level.places[i].object_name = h3e_level.places[i].folder = NONE;
	h3e_level.places[i].waits = FALSE;
	h3e_level.count++;
}

void h3_level_effect_add_scripted(char const *effect, float const point[3], float const forward[3], long object_name, long folder)
{
	long i = h3e_level.count;

	h3_level_effect_add(effect, point, forward);
	if (h3e_level.count == i)
		return;
	h3e_level.places[i].object_name = (short)object_name;
	h3e_level.places[i].folder = (short)folder;
	h3e_level.places[i].waits = TRUE;
}

void h3_level_effects_scripted(long object_name, long folder, boolean made)
{
	long i, changed = 0;

	for (i = 0; i < h3e_level.count; i++)
	{
		if (h3e_level.places[i].object_name == NONE && h3e_level.places[i].folder == NONE)
			continue;
		if ((object_name != NONE && h3e_level.places[i].object_name == object_name) || (folder != NONE && h3e_level.places[i].folder == folder))
		{
			changed += h3e_level.places[i].waits == made;
			h3e_level.places[i].waits = !made;
		}
	}
	if (changed && !h3e_setting_off("HALO_H3_LEVEL_FX"))
		platform_log("h3 level: %ld of the level's effect scenery %s by a script (object name %ld, folder %ld)", changed,
			made ? "made" : "destroyed", object_name, folder);
}

boolean h3_level_effect_forward_near(float const point[3], float distance, float forward[3])
{
	long i, nearest = NONE;
	real least = distance * distance, length;
	real_vector3d const *way;

	for (i = 0; i < h3e_level.count; i++)
	{
		real_point3d const *at = &h3e_level.places[i].point;
		real d;

		if (h3e_level.places[i].waits)
			continue;
		d = (point[0] - at->x) * (point[0] - at->x) + (point[1] - at->y) * (point[1] - at->y) + (point[2] - at->z) * (point[2] - at->z);
		if (d <= least)
			least = d, nearest = i;
	}
	if (nearest == NONE)
		return FALSE;
	way = &h3e_level.places[nearest].forward;
	length = square_root(way->i * way->i + way->j * way->j + way->k * way->k);
	if (!(length > 0.0001f))
		return FALSE;
	forward[0] = way->i / length, forward[1] = way->j / length, forward[2] = way->k / length;
	return TRUE;
}

/* each played again as it ends, for as long as the level is */
static void h3e_level_effects_update(void)
{
	char const *markers[1] = { "" };
	long i, found = 0;

	if (h3e_level.count == 0 || !h3_level_direct_loaded() || game_time_get() < 2 || h3e_setting_off("HALO_H3_LEVEL_FX"))
		return;
	if (!h3e_level.resolved || h3e_level.seen_scenario != global_scenario_index)
	{
		h3e_level.resolved = TRUE;
		h3e_level.seen_scenario = global_scenario_index;
		for (i = 0; i < h3e_level.count; i++)
		{
			h3e_level.places[i].tag = tag_loaded('effe', h3e_level.places[i].name);
			h3e_level.places[i].effect = NONE;
			found += h3e_level.places[i].tag != NONE;
		}
		platform_log("h3 level: %ld of the level's %ld own effects found", found, h3e_level.count);
	}
	for (i = 0; i < h3e_level.count; i++)
	{
		if (h3e_level.places[i].waits)
			continue;
		if (h3e_level.places[i].tag != NONE && (h3e_level.places[i].effect == NONE || !datum_try_and_get(effect_data, h3e_level.places[i].effect)))
			h3e_level.places[i].effect = effect_new_unattached_from_markers(h3e_level.places[i].tag, NONE, NULL, 1, markers,
				&h3e_level.places[i].point, &h3e_level.places[i].forward, 1.0f, 1.0f, NULL, NULL, FALSE);
	}
}

void h3_equipment_update(void)
{
	static long seen_serial = NONE;
	static long seen_scenario = NONE;

	/* (the gameplay probe, tests only: h3_gameplay.c) */
	h3_gameplay_update();
	/* (Halo 3's animation rules, h3_anim.c) */
	h3_anim_update();
	h3_team_colours_update();
	/* (the spike's and firebomb's detonations) */
	h3_grenades_update();
	h3e_level_effects_update();
	if (!h3e.any || !h3_level_direct_loaded())
		return;
	/* (a level begun again - a death in the campaign, a new round -: the
	objects are the new level's) */
	if (seen_serial != h3e.serial || seen_scenario != global_scenario_index || game_time_get() < 2)
	{
		int i;

		seen_serial = h3e.serial;
		seen_scenario = global_scenario_index;
		h3e.resolved = FALSE;
		h3e.pickup_count = 0;
		h3e.bubbles = 0;
		for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
			h3e.deployed[i].kind = NONE;
		for (i = 0; i < H3E_MAXIMUM_PLAYERS; i++)
			h3e.carried[i] = NONE, h3e.carried_unit[i] = NONE, h3e.buttons[i] = 0;
		/* (the network: the host tells all of it again; a client keeps what it was told) */
		h3e_net_reset(FALSE);
	}
	if (!h3e.resolved)
	{
		if (game_time_get() < 2)
			return;
		h3e_resolve();
	}
	h3e_net_client_apply();
	h3e_pickups_update();
	h3e_players_update();
	h3e_deployed_update();
}

char const *h3_equipment_carried(
	short local_player_index)
{
	long player_index;
	short p;

	if (!h3e.any || !h3e.resolved)
		return NULL;
	player_index = local_player_get_player_index(local_player_index);
	p = (short)(player_index & 0xFFFF);
	if (player_index == NONE || p < 0 || p >= H3E_MAXIMUM_PLAYERS || h3e.carried[p] == NONE)
		return NULL;
	return h3e.kinds[h3e.carried[p]].pickup_name;
}

short h3_equipment_sensor_noise(
	short local_player_index,
	float (*points)[2],
	short maximum)
{
	long player_index;
	struct player_datum *player;
	struct object_datum *unit;
	short count = 0;
	int i;

	if (!h3e.any || !h3e.resolved)
		return 0;
	player_index = local_player_get_player_index(local_player_index);
	player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
	if (!unit)
		return 0;
	for (i = 0; i < H3E_MAXIMUM_DEPLOYED && count < maximum; i++)
	{
		struct h3e_deployed const *d = &h3e.deployed[i];
		struct h3e_kind const *kind;
		struct object_datum *object;
		long n;

		if (d->kind == NONE || !h3e.kinds[d->kind].noise || !h3e_working(d) || !(object = object_try_and_get(d->object_index)))
			continue;
		kind = &h3e.kinds[d->kind];
		if (h3e_seconds(d) < kind->noise_arm || h3e_distance(&object->object.position, NULL, &unit->object.position) > kind->noise_radius)
			continue;
		/* (where each false contact shows is not the tags': here each
		wanders the disc, a new place every third of a second) */
		for (n = 0; n < kind->noise_count && count < maximum; n++)
		{
			unsigned long seed = (unsigned long)(game_time_get() / 10) * 2654435761UL + (unsigned long)(n + 1) * 40503UL + (unsigned long)i * 977UL;
			float angle, radius;

			seed ^= seed >> 13;
			seed *= 1274126177UL;
			seed ^= seed >> 16;
			angle = (float)(seed & 0xFFFF) / 65536.0f * 6.2831853f;
			radius = sqrtf((float)((seed >> 16) & 0xFFFF) / 65536.0f);
			points[count][0] = radius * cosf(angle);
			points[count][1] = radius * sinf(angle);
			count++;
		}
	}
	return count;
}

boolean h3_equipment_projectile_line(
	union real_point3d const *from,
	union real_point3d const *to,
	boolean hit,
	struct collision_result *collision)
{
	boolean met = FALSE;
	int i;

	if (h3e.bubbles <= 0)
		return FALSE;
	for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
	{
		struct h3e_deployed const *d = &h3e.deployed[i];
		struct object_datum *object;
		struct h3e_kind const *kind;
		float c[3], f[3], v[3], a, b, cc, disc, t, grown;
		int k;

		if (d->kind == NONE || !h3e.kinds[d->kind].bubble || !h3e_working(d) || !(object = object_try_and_get(d->object_index)))
			continue;
		kind = &h3e.kinds[d->kind];
		/* (as large as its dome is drawn - grown from where it came to rest, as h3_level.c's
		deploy grows it, about the object's origin) */
		grown = h3e_dome_size(d);
		if (grown < 0.05f)
			continue;
		c[0] = object->object.position.x + kind->bubble_centre[0] * grown;
		c[1] = object->object.position.y + kind->bubble_centre[1] * grown;
		c[2] = object->object.position.z + kind->bubble_centre[2] * grown;
		f[0] = from->x - c[0], f[1] = from->y - c[1], f[2] = from->z - c[2];
		v[0] = to->x - from->x, v[1] = to->y - from->y, v[2] = to->z - from->z;
		a = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
		b = 2.0f * (f[0] * v[0] + f[1] * v[1] + f[2] * v[2]);
		cc = f[0] * f[0] + f[1] * f[1] + f[2] * f[2] - kind->bubble_radius * kind->bubble_radius * grown * grown;
		disc = b * b - 4.0f * a * cc;
		if (a < 1e-12f || disc < 0.0f)
			continue;
		/* (from outside: where it goes in; from inside: where it comes out) */
		t = cc > 0.0f ? (-b - sqrtf(disc)) / (2.0f * a) : (-b + sqrtf(disc)) / (2.0f * a);
		if (t < 0.0f || t > 1.0f || ((hit || met) && t >= collision->t))
			continue;
		{
			struct location start = collision->start_location;
			real_vector3d n;
			float length;

			if (!hit && !met)
				start = object->object.location;
			memset(collision, 0, sizeof(*collision));
			collision->type = _collision_result_structure;
			collision->start_location = start;
			collision->location = start;
			collision->t = t;
			collision->point.x = from->x + v[0] * t;
			collision->point.y = from->y + v[1] * t;
			collision->point.z = from->z + v[2] * t;
			/* (the sphere's normal there, toward the side it came from) */
			n.i = collision->point.x - c[0], n.j = collision->point.y - c[1], n.k = collision->point.z - c[2];
			length = sqrtf(n.i * n.i + n.j * n.j + n.k * n.k);
			for (k = 0; k < 1 && length > 0.0001f; k++)
				n.i /= length, n.j /= length, n.k /= length;
			if (cc <= 0.0f)
				n.i = -n.i, n.j = -n.j, n.k = -n.k;
			collision->plane.n = n;
			collision->plane.d = n.i * collision->point.x + n.j * collision->point.y + n.k * collision->point.z;
			collision->material_type = _material_force_field;
			collision->object_index = NONE;
			collision->region_index = NONE;
			collision->node_index = NONE;
			collision->bsp_index = NONE;
			collision->surface_index = NONE;
			collision->material_index = NONE;
			met = TRUE;
			if (h3e_log())
				platform_log("h3 equipment: bubble: a projectile stopped at %.2f %.2f %.2f, tick %ld", collision->point.x, collision->point.y,
					collision->point.z, (long)game_time_get());
		}
	}
	return met;
}

boolean h3_equipment_shields(
	union real_point3d const *epicenter,
	long object_index)
{
	struct object_datum *target;
	int i;

	if (h3e.bubbles <= 0 || !(target = object_try_and_get(object_index)))
		return FALSE;
	for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
	{
		struct h3e_deployed const *d = &h3e.deployed[i];
		struct object_datum *object;
		struct h3e_kind const *kind;

		if (d->kind == NONE || !h3e.kinds[d->kind].bubble || !h3e_working(d) || !(object = object_try_and_get(d->object_index)))
			continue;
		kind = &h3e.kinds[d->kind];
		if ((h3e_distance(&object->object.position, kind->bubble_centre, epicenter) < kind->bubble_radius) !=
			(h3e_distance(&object->object.position, kind->bubble_centre, &target->object.bounding_sphere_center) < kind->bubble_radius))
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* (main.c's "@equip cam") where the object deployed last is */
boolean h3_equipment_last_deployed(
	float *position)
{
	struct object_datum *object = NULL;
	long born = -1;
	int i;

	for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
	{
		struct object_datum *o = h3e.deployed[i].kind != NONE ? object_try_and_get(h3e.deployed[i].object_index) : NULL;

		if (o && h3e.deployed[i].born_tick > born)
			born = h3e.deployed[i].born_tick, object = o;
	}
	if (!object)
		return FALSE;
	position[0] = object->object.position.x;
	position[1] = object->object.position.y;
	position[2] = object->object.position.z;
	return TRUE;
}

boolean h3_equipment_test_command(
	char const *command)
{
	char name[64];
	int player = 0;
	short k;

	if (strncmp(command, "@equip", 6))
		return FALSE;
	if (h3_gameplay_test_command(command) || h3_anim_test_command(command) || h3_import_test_command(command))
		return TRUE;
	{
		extern boolean h3_hud_messages_test_command(char const *command);

		if (h3_hud_messages_test_command(command))
			return TRUE;
	}
	if (!h3e.any || !h3e.resolved)
	{
		platform_log("test command: %s: no Halo 3 equipment in this level", command);
		return TRUE;
	}
	/* (a network client that follows its host: nothing is given or deployed here) */
	if (h3e_follows() && (!strncmp(command, "@equip give", 11) || !strncmp(command, "@equip drop", 11) || !strncmp(command, "@equip place", 12) ||
		!strncmp(command, "@equip deploy", 13) || !strncmp(command, "@equip setoff", 13)))
	{
		platform_log("test command: %s: this machine follows its host's equipment", command);
		return TRUE;
	}
	if (sscanf(command, "@equip give %d %63s", &player, name) == 2 && player >= 0 && player < H3E_MAXIMUM_PLAYERS)
	{
		for (k = 0; k < h3e.kind_count; k++)
		{
			if (strstr(h3e.kinds[k].pickup_name, name) && h3e.kinds[k].made_tag[1] != NONE)
			{
				h3e.carried[player] = k;
				platform_log("test command: equip give: player %d carries %s", player, h3e.kinds[k].pickup_name);
				return TRUE;
			}
		}
		platform_log("test command: equip give: no usable equipment named %s in this level", name);
	}
	/* "@equip state": a line of the first local player's unit - where it is, how fast, its shields and body */
	else if (!strcmp(command, "@equip state"))
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *p = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = p && p->unit_index != NONE ? unit_try_and_get(p->unit_index) : NULL;

		if (unit)
			platform_log("equip state tick %ld: at %.2f %.2f %.2f, speed %.2f %.2f %.2f wu/s, shields %.3f (stun %d), body %.3f, carries %s",
				(long)game_time_get(), unit->object.position.x, unit->object.position.y, unit->object.position.z,
				unit->object.translational_velocity.i * TICKS_PER_SECOND, unit->object.translational_velocity.j * TICKS_PER_SECOND,
				unit->object.translational_velocity.k * TICKS_PER_SECOND, unit->object.shield_vitality, (int)unit->object.shield_stun_ticks,
				unit->object.body_vitality, h3e.carried[player_index & 0xFFFF] != NONE ? h3e.kinds[h3e.carried[player_index & 0xFFFF]].pickup_name : "nothing");
		else
			platform_log("equip state tick %ld: no unit", (long)game_time_get());
	}
	else if (!strncmp(command, "@equip deploy", 13))
	{
		sscanf(command + 13, "%d", &player);
		if (player >= 0 && player < H3E_MAXIMUM_PLAYERS)
			h3e.want_deploy[player] = TRUE;
		platform_log("test command: equip deploy: player %d (carries %s)", player,
			player >= 0 && player < H3E_MAXIMUM_PLAYERS && h3e.carried[player] != NONE ? h3e.kinds[h3e.carried[player]].pickup_name : "nothing");
	}
	/* "@equip throw <spike|firebomb> [speed [player]]": a Halo 3 grenade thrown by the first local player, or by the
	game's player of that index (a host's, a dedicated server's: h3_grenades.c) */
	else if (sscanf(command, "@equip throw %63s", name) == 1)
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *p;
		float speed = 10.0f;
		int which = -1;

		sscanf(command, "@equip throw %*s %f %d", &speed, &which);
		if (which >= 0)
		{
			long index;

			player_index = NONE;
			for (index = data_next_index(player_data, NONE); index != NONE && player_index == NONE; index = data_next_index(player_data, index))
			{
				if (DATUM_INDEX_TO_ABSOLUTE_INDEX(index) == which)
					player_index = index;
			}
		}
		p = player_index != NONE ? player_try_and_get(player_index) : NULL;
		if (!p || p->unit_index == NONE || !h3_grenades_test_throw(p->unit_index, name, speed))
			platform_log("test command: equip throw: no %s thrown", name);
	}
	/* "@equip hurt <points>": an explosion of that much damage (1 unit's reach) just in front of
	the object deployed last - the tests' way to wear down the deployable cover's shield */
	else if (sscanf(command, "@equip hurt %63s", name) == 1)
	{
		int i, last = -1;

		for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
		{
			if (h3e.deployed[i].kind != NONE && object_try_and_get(h3e.deployed[i].object_index) &&
				(last < 0 || h3e.deployed[i].born_tick > h3e.deployed[last].born_tick))
				last = i;
		}
		if (last >= 0)
		{
			struct object_datum *object = object_get(h3e.deployed[last].object_index);

			h3e_hurt(h3e.deployed[last].object_index, (float)atof(name));
			platform_log("test command: equip hurt: %s points at %s: shield %.3f of %.0f, body %.3f of %.0f", name,
				h3e.kinds[h3e.deployed[last].kind].name, object->object.shield_vitality, object->object.maximum_shield_vitality,
				object->object.body_vitality, object->object.maximum_body_vitality);
		}
	}
	/* "@equip setoff": every deployed mine set off (once armed) as if someone moved by it */
	else if (!strcmp(command, "@equip setoff"))
	{
		int i;

		for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
		{
			if (h3e.deployed[i].kind != NONE && h3e.kinds[h3e.deployed[i].kind].mine)
				h3e.deployed[i].forced = TRUE;
		}
	}
	/* "@equip place name x y z [player]": the deployed object itself at a place, no one's or that player's (a
	dedicated server's tests: it has no local player to drop one in front of; and another machine's player's
	mine, to see who deals its explosion) */
	else if (!strncmp(command, "@equip place ", 13))
	{
		real_point3d at;
		real_vector3d facing = { 1.0f, 0.0f, 0.0f }, still = { 0.0f, 0.0f, 0.0f };
		int fields = sscanf(command, "@equip place %63s %f %f %f %d", name, &at.x, &at.y, &at.z, &player);

		if (fields >= 4)
		{
			long owner = NONE;

			if (fields == 5)
			{
				struct data_iterator iterator;
				struct player_datum *p;

				data_iterator_new(&iterator, player_data);
				while ((p = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
				{
					if ((iterator.datum_index & 0xFFFF) == player)
						owner = p->unit_index;
				}
			}
			for (k = 0; k < h3e.kind_count; k++)
			{
				if (h3e.kinds[k].made_tag[1] != NONE && (!strcmp(h3e.kinds[k].name, name) || (strstr(h3e.kinds[k].name, name) && !strstr(h3e.kinds[k].name, "_mp"))))
				{
					h3e_deploy_at(k, &at, &facing, &still, owner);
					return TRUE;
				}
			}
		}
		platform_log("test command: equip place: no usable equipment named in this level: %s", command);
	}
	/* "@equip drop name [distance]": the deployed object itself in front of the first local player (the tag test's drop) */
	else if (sscanf(command, "@equip drop %63s", name) == 1)
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *p = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = p && p->unit_index != NONE ? unit_try_and_get(p->unit_index) : NULL;
		float distance = 1.0f;

		sscanf(command, "@equip drop %*s %f", &distance);
		for (k = 0; k < h3e.kind_count && unit; k++)
		{
			if (!strcmp(h3e.kinds[k].name, name) || (strstr(h3e.kinds[k].name, name) && !strstr(h3e.kinds[k].name, "_mp")))
			{
				real_point3d at = unit->object.position;
				real_vector3d still = { 0.0f, 0.0f, 0.0f };

				at.x += unit->unit.aiming_vector.i * distance;
				at.y += unit->unit.aiming_vector.j * distance;
				at.z += 0.3f;
				h3e_deploy_at(k, &at, &unit->unit.aiming_vector, &still, p->unit_index);
				return TRUE;
			}
		}
		platform_log("test command: equip drop: no equipment named %s in this level", name);
	}
	else
	{
		int i;

		for (k = 0; k < h3e.kind_count; k++)
			platform_log("equip kind %d: %s -> %s, made %s / %s", (int)k, h3e.kinds[k].pickup_name, h3e.kinds[k].name,
				h3e.kinds[k].made_tag[0] != NONE ? "yes" : "no", h3e.kinds[k].made_tag[1] != NONE ? "yes" : "no");
		for (k = 0; k < h3e.pickup_count; k++)
			platform_log("equip pickup %d: %s at %.2f %.2f %.2f%s", (int)k, h3e.kinds[h3e.pickups[k].kind].pickup_name, h3e.pickups[k].position.x,
				h3e.pickups[k].position.y, h3e.pickups[k].position.z, h3e.pickups[k].object_index == NONE ? " (taken)" : "");
		for (i = 0; i < H3E_MAXIMUM_PLAYERS; i++)
		{
			if (h3e.carried[i] != NONE)
				platform_log("equip player %d carries %s", i, h3e.kinds[h3e.carried[i]].pickup_name);
		}
		for (i = 0; i < H3E_MAXIMUM_DEPLOYED; i++)
		{
			struct object_datum *object = h3e.deployed[i].kind != NONE ? object_try_and_get(h3e.deployed[i].object_index) : NULL;

			if (object)
				platform_log("equip deployed %d: %s at %.2f %.2f %.2f, %.1f s old%s (number %d)", i, h3e.kinds[h3e.deployed[i].kind].name, object->object.position.x,
					object->object.position.y, object->object.position.z, h3e_seconds(&h3e.deployed[i]), h3e.deployed[i].resting ? ", resting" : "",
					(int)h3e.deployed[i].net_id);
		}
		platform_log("equip network: %s", game_connection() == _game_connection_network_server ? "the host: its word is sent" :
			h3e_follows() ? "a client following its host" : network_game_distributed_client() ? "a client, its host not heard: its own" : "a local game");
	}
	return TRUE;
}

/* (the bind, made_bind.h: a level loaded with no make) the equipment's kinds and pickups and the level's own effects
as the make left them; the players' carried equipment (as many as the build has players: not kept) and the network's
state begun again, its serial one on, as the make's clear (h3_equipment_clear) leaves them */
typedef __typeof__(h3e) equipment_bind_h3e_type;
static struct made_bind_field const equipment_bind_h3e_fields[] = {
	MADE_BIND_RUN(equipment_bind_h3e_type, any, deployed),
	MADE_BIND_SKIPPED(equipment_bind_h3e_type, carried, want_deploy),
	MADE_BIND_RUN(equipment_bind_h3e_type, bubbles, base_damage_tag),
};
static struct made_bind_layout const equipment_bind_h3e = MADE_BIND_LAYOUT(equipment_bind_h3e_type, equipment_bind_h3e_fields);

void h3_equipment_bind(struct made_bind *bind)
{
	equipment_bind_h3e_type *copy;
	int i;

	/* (the players' part - not kept, never put back - begun again here: runtime state, which a make after a refused
	bind begins again too) */
	if (!made_bind_writing(bind))
	{
		for (i = 0; i < H3E_MAXIMUM_PLAYERS; i++)
		{
			h3e.carried[i] = NONE;
			h3e.carried_unit[i] = NONE;
			h3e.buttons[i] = 0;
			h3e.want_deploy[i] = FALSE;
		}
		h3e_net_reset(TRUE);
	}
	copy = made_bind_table(bind, "h3e", &h3e, &equipment_bind_h3e, 1);
	if (copy && !made_bind_writing(bind))
		copy->serial = h3e.serial + 1;
	MADE_BIND_PLAIN(bind, h3e_level);
}

#else

void h3_equipment_bind(struct made_bind *bind)
{
	(void)bind;
}

void h3_equipment_clear(void)
{
}

void h3_level_effects_clear(void)
{
}

void h3_level_effect_add(char const *effect, float const point[3], float const forward[3])
{
	(void)effect;
	(void)point;
	(void)forward;
}

void h3_level_effect_add_scripted(char const *effect, float const point[3], float const forward[3], long object_name, long folder)
{
	(void)effect;
	(void)point;
	(void)forward;
	(void)object_name;
	(void)folder;
}

void h3_level_effects_scripted(long object_name, long folder, boolean made)
{
	(void)object_name;
	(void)folder;
	(void)made;
}

boolean h3_level_effect_forward_near(float const point[3], float distance, float forward[3])
{
	(void)point;
	(void)distance;
	(void)forward;
	return FALSE;
}

long h3_equipment_blast(struct h3_cache *cache, long model_tag)
{
	(void)cache;
	(void)model_tag;
	return NONE;
}

short h3_equipment_gather(
	struct h3_cache *cache,
	long pickup_tag,
	long *deployed_tag)
{
	(void)cache;
	(void)pickup_tag;
	*deployed_tag = NONE;
	return NONE;
}

boolean h3_equipment_pickup_known(
	char const *pickup_name)
{
	(void)pickup_name;
	return FALSE;
}

boolean h3_equipment_deployed_collides(
	short kind)
{
	(void)kind;
	return FALSE;
}

void h3_equipment_made(
	short kind,
	short role,
	unsigned long group,
	char const *name,
	float radius)
{
	(void)kind;
	(void)role;
	(void)group;
	(void)name;
	(void)radius;
}

void h3_equipment_update(void)
{
}

char const *h3_equipment_carried(
	short local_player_index)
{
	(void)local_player_index;
	return NULL;
}

short h3_equipment_sensor_noise(
	short local_player_index,
	float (*points)[2],
	short maximum)
{
	(void)local_player_index;
	(void)points;
	(void)maximum;
	return 0;
}

boolean h3_equipment_projectile_line(
	union real_point3d const *from,
	union real_point3d const *to,
	boolean hit,
	struct collision_result *collision)
{
	(void)from;
	(void)to;
	(void)hit;
	(void)collision;
	return FALSE;
}

boolean h3_equipment_shields(
	union real_point3d const *epicenter,
	long object_index)
{
	(void)epicenter;
	(void)object_index;
	return FALSE;
}

boolean h3_equipment_test_command(
	char const *command)
{
	(void)command;
	return FALSE;
}

unsigned short h3_equipment_net_entry_size(void)
{
	return 44;
}

void h3_equipment_net_host_tick(void)
{
}

void h3_equipment_net_send_all(long machine_index)
{
	(void)machine_index;
}

void h3_equipment_net_handle(void const *entries, short count, long machine_index)
{
	(void)entries;
	(void)count;
	(void)machine_index;
}

boolean h3_equipment_net_refuses_hit(long shooter_unit_index, boolean explosion, union real_point3d const *at,
	union real_point3d const *target)
{
	(void)shooter_unit_index;
	(void)explosion;
	(void)at;
	(void)target;
	return FALSE;
}

boolean h3_equipment_last_deployed(
	float *position)
{
	(void)position;
	return FALSE;
}

#endif
