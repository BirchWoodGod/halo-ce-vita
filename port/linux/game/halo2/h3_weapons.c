/*
H3_WEAPONS.C

Halo 3's weapons made into this engine's, as h2_weapons.c makes Halo 2's
(h2_level.c compiles this file after it, as a part of itself: it fills
h2_weapons.c's struct h2w_weapon and uses its models, graphs and tag
writing; built alone it is empty). On every Halo 3 level (h3w_level.on);
HALO_H3_WEAPONS=1 makes them for other levels too (PC for now, the Halo 3
maps read whole as h3_animation.c's).

What a Halo 3 weapon is made of, each from the player's own MCC Halo 3
maps (the map HALO_H3_WEAPONS_MAP names, else the first of H3_SPARTAN_MAPS
that holds the weapon; the pages of shared.map beside it):
- its world model and its first-person model: Halo 3 render models (mode)
  read on their own bones by h3_spartan.c's reader (h3_model_read) - the
  first-person model the Spartan's arms (mp_masterchief\fp\fp) and the
  weapon's own first-person model as one, as Halo 2's is made - their
  materials this engine's model shaders with the bitmaps h3_spartan.c
  makes (base, multipurpose, detail, bump);
- its first-person animations: the Spartan's graph for the weapon (the
  weap's first person block's jmad) opened as an h2_animation.h source
  (h3_animation_source_open: the animations' data gathered from the pages in
  one pass), each "first_person:<state>" animation decoded with h2_weapons.c's
  codec reader - Halo 3's codecs are Halo 2's - into this engine's frames
  (h2w_animation_make), in the slots first_person_weapons.c plays;
- the weapon itself: the kit stand-in the Halo 2 weapon of the same
  collection is made on, with Halo 3's values where they map: magazine,
  rate of fire, burst (shots a fire, recovery), error, zoom, aim assist,
  melee; its projectile the stand-in's with Halo 3's speed, range and damage
  (h3_weapons_damage_write: the impact damage's bounds and flags from the
  jpt!, the stand-in's material response kept).

Layouts (read against the retail zanzibar.map and guardian.map:
probes of the weapons' barrels, projectiles and damage effects
- the field names Halo 2's where every weapon's values
agree with Halo 2's meaning, else "?" and left alone):
- weap: 0x34 hlmt (its render model at the hlmt's 0); 0x240 melee pyramid
  (width, height, depth); 0x24C melee damage jpt!, 0x25C melee response;
  0x31E zoom levels, 0x320/0x324 magnification; 0x328 autoaim angle, 0x32C
  range, 0x334 magnetism angle, 0x338 range; 0x3DC weapon class sid, 0x3E0
  weapon name sid (the animation label); 0x3FC first person block (0x20: mode,
  jmad at 0x10; [0] the Spartan's); 0x424 magazines (0x80: 6 initial, 8
  maximum, 0xA loaded, 0xC reserve, 0x10 reload time, 0x14 reloaded); 0x430
  triggers (0x30: 6 behavior, 8 primary barrel); 0x43C barrels (0x130: 0
  flags, 4/8 rounds a second, 0xC/0x10 its rise and fall, 0x1C/0x1E shots a
  fire, 0x20 recovery, 0x24 soft recovery, 0x28 magazine, 0x2A rounds a shot,
  0x2E rounds between tracers, 0x38/0x3C error rise and fall, dual wielded
  0x54/0x58 error times, 0x64 minimum, 0x68/0x6C angles, 0x70 damage scale;
  0x74 distribution function, 0x76 projectiles a shot, 0x78 distribution
  angle, 0x7C minimum error, 0x80/0x84 error angle at 0 and 1, 0x98 proj,
  0xE0 illumination recovery, 0xE4 heat a round, 0xE8 age a round, 0xF4/0xF8
  recoil angles, 0xFC/0x100 times, 0x104 curve, 0x128 firing effects) - Halo
  2's barrel from its error on, 0xC further;
- proj: 0xF8 flags, 0xFC timer starts, 0x100 collision radius, 0x104 arming
  time, 0x108 danger radius, 0x10C/0x110 timer, 0x114 minimum velocity, 0x118
  maximum range (the rocket's 175, Halo 2's), 0x1F0 impact damage, 0x224 air
  gravity scale, 0x228/0x22C air damage range (the rocket's 0..150, Halo 2's),
  0x230 water gravity, 0x234/0x238 water damage range, 0x23C/0x240 initial and
  final velocity, 0x24C/0x250 guided angular velocity (the needler's 50 and
  60 degrees a second, the plasma rifle's and the spike rifle's none), 0x254
  a third such rate, 0x258/0x25C acceleration range (the spike rifle's
  0..6, the brute shot's 6..15) - Halo 2's projectile 0xC0 further but for
  these two pairs, 8 and 0xC more;
- jpt!: Halo 2's to 0x48 (0x14 flags - bit 1 headshots -, 0x1C minimum, 0x20
  and 0x24 bounds, 0x40 instantaneous acceleration), 0x50 category sid.
*/

#ifdef H2_LEVEL_INTERNAL

#include "h3_cache.h"
#include "h3_spartan.h"
#include "h3_animation.h"
#include "h3_grenades.h"
#include "h3_auto_turret.h"
#include "h3_vehicle_stall.h"
#include "h3_gren1.h"
#include "h3_forge_ui.h"
#include "h3_spec_rules.h"
#include "h2_make_state.h"
#include "../halo3/h3_damage_response.h"

/* ---------- constants */

enum
{
	H3W_WEAP_MODEL = 0x34,
	/* (the weapon's flags: bit 16 "can be dual wielded" - the SMG, plasma
	rifle, plasma pistol, spiker, mauler and magnum have it, the needler,
	carbine and rifles not: Halo 3's dual set) */
	H3W_WEAP_FLAGS_H3 = 0x18C,
	H3W_WEAP_DUAL_WIELD_BIT = 16,
	/* (the flags only Halo 3's support weapons have - the machine gun turret, the plasma cannon, the missile pod and
	the flamethrower: 0x9100 on each, on no other weapon of the multiplayer maps. Halo 3 carries a support weapon on
	top of the two weapons, in hand alone, and drops it on a switch. Which of the three bits names that is not read
	here: the three together stand in for it) */
	H3W_WEAP_SUPPORT_FLAGS = 0x9100,
	/* (its heat: seven reals as Halo 2's at 0x150 - recovery threshold 0.1,
	overheated threshold 1, detonation threshold, detonation fraction, loss
	a second (plasma rifle 0.8525, plasma pistol 0.6, laser 1, flamethrower
	0.5), illumination 1, loss a second overheated; 0 on the rest) */
	H3W_WEAP_HEAT_H3 = 0x1C4,
	H3W_WEAP_MELEE_PYRAMID_H3 = 0x240,
	H3W_WEAP_MELEE_DAMAGE_H3 = 0x24C,
	H3W_WEAP_MELEE_RESPONSE_H3 = 0x25C,
	/* (the seventh melee pair: a melee weapon's lunge - the sword's
	dash_melee and the hammer's crush_melee with globals\trigger_lunge; the
	sniper's smash_melee_response sits there too, read on sword kinds only) */
	H3W_WEAP_LUNGE_DAMAGE_H3 = 0x2AC,
	H3W_WEAP_ZOOM_LEVELS_H3 = 0x31E,
	H3W_WEAP_ZOOM_H3 = 0x320,
	H3W_WEAP_AUTOAIM_H3 = 0x328,
	/* how much of a camouflaged holder's camouflage a round fired takes, and how fast it comes back (0: the usual) */
	H3W_WEAP_CAMO_DING_H3 = 0x3D0,
	H3W_WEAP_CLASS_H3 = 0x3DC,
	H3W_WEAP_LABEL_H3 = 0x3E0,
	H3W_WEAP_FIRST_PERSON_H3 = 0x3FC,
	H3W_FIRST_PERSON_SIZE = 0x20,
	H3W_WEAP_MAGAZINES_H3 = 0x424,
	H3W_MAGAZINE_SIZE = 0x80,
	H3W_WEAP_TRIGGERS_H3 = 0x430,
	/* (a trigger: 0 flags, 4 input, 6 behavior - 0 spew, 1 latch, 2 the
	plasma pistol's charge, 4 latch zoom, 6 the laser's charge -, 8 primary
	barrel, 0xA secondary barrel, 0x10/0x14 autofire time and throw, 0x18
	secondary action, 0x1C charging time (plasma pistol 0.8 s, laser 2.5 s),
	0x20 charged time, 0x24 overcharged action (laser 2: discharge - it fires
	when charged; plasma pistol 0: held), 0x28 charged illumination 1, 0x2C
	spew time: Halo 2's trigger's order; its charging and discharging
	effects follow, 0x30 and 0x64, and a trigger is 0x90 long - read at
	0x30, a second trigger was garbage: the Banshee's bomb trigger and the
	Hornet's missile trigger, both primary barrel 1, read as barrel 0) */
	H3W_TRIGGER_SIZE = 0x90,
	H3W_TRIGGER_INPUT = 0x4,
	H3W_TRIGGER_SECONDARY_BARREL = 0xA,
	H3W_TRIGGER_CHARGING_TIME = 0x1C,
	H3W_TRIGGER_CHARGED_TIME = 0x20,
	H3W_TRIGGER_OVERCHARGED_ACTION = 0x24,
	H3W_TRIGGER_CHARGED_ILLUMINATION = 0x28,
	H3W_TRIGGER_SPEW_TIME = 0x2C,
	H3W_WEAP_BARRELS_H3 = 0x43C,
	/* (0x134: its firing effects block - count, address, pad - ends it at
	0x128 + 12; a second barrel read at 0x130 was four bytes early) */
	H3W_BARREL_SIZE = 0x134,
	H3W_BARREL_SHOTS = 0x1C,
	H3W_BARREL_PROJECTILE = 0x98,
	H3W_BARREL_HEAT = 0xE4,
	H3W_BARREL_AGE = 0xE8,
	H3W_FIRING_EFFECTS = 0x128,
	H3W_FIRING_EFFECT_SIZE = 0x44,

	H3W_PROJ_FLAGS_H3 = 0xF8,
	H3W_PROJ_TIMER_STARTS_H3 = 0xFC,
	H3W_PROJ_COLLISION_RADIUS_H3 = 0x100,
	H3W_PROJ_ARMING_TIME_H3 = 0x104,
	H3W_PROJ_DANGER_RADIUS_H3 = 0x108,
	H3W_PROJ_TIMER_H3 = 0x10C,
	H3W_PROJ_MINIMUM_VELOCITY_H3 = 0x114,
	H3W_PROJ_MAXIMUM_RANGE_H3 = 0x118,
	/* (its damage effects: 0x148 detonation effect, 0x158 detonation damage,
	0x168 attached detonation damage, 0x178 super detonation effect, 0x188
	super detonation damage, 0x1AC attached super detonation damage, 0x1F0
	impact damage - the rocket's explosion at 0x158, the plasma grenade's
	stuck one at 0x168, the needler's supercombine at 0x188/0x1AC with proj
	flag bit 3 as Halo 2's) */
	H3W_PROJ_DETONATION_DAMAGE_H3 = 0x158,
	H3W_PROJ_ATTACHED_DAMAGE_H3 = 0x168,
	H3W_PROJ_SUPER_DAMAGE_H3 = 0x188,
	H3W_PROJ_ATTACHED_SUPER_DAMAGE_H3 = 0x1AC,
	H3W_PROJ_IMPACT_DAMAGE_H3 = 0x1F0,
	H3W_PROJ_AIR_GRAVITY_H3 = 0x224,
	H3W_PROJ_AIR_DAMAGE_RANGE_H3 = 0x228,
	H3W_PROJ_WATER_GRAVITY_H3 = 0x230,
	H3W_PROJ_WATER_DAMAGE_RANGE_H3 = 0x234,
	H3W_PROJ_VELOCITY_H3 = 0x23C,
	H3W_PROJ_GUIDED_H3 = 0x24C,
	H3W_PROJ_ACCELERATION_RANGE_H3 = 0x258,

	/* (a damage effect: 0/4 its radius - falloff, cutoff -, 0x18 its core
	radius, as Halo 2's and this engine's) */
	H3W_JPT_RADIUS = 0x0,
	H3W_JPT_CORE_RADIUS = 0x18,
	H3W_JPT_FLAGS = 0x14,
	H3W_JPT_DAMAGE = 0x1C,
	H3W_JPT_ACCELERATION = 0x40,
	H3W_JPT_CATEGORY = 0x50,

	/* Halo 3's render model (h3_spartan.c's MODE_* and its nodes: 0x60 each,
	name, parent at 4, default translation 0xC, rotation 0x18, scale 0x28, the
	inverse of its default 0x2C - forward, left, up, position; marker groups
	0x3C, 0x10 each, markers 0x24 each: node at 2, translation 4, rotation 0x10) */
	H3W_MODE_NODES = 0x30,
	H3W_MODE_NODE_SIZE = 0x60,
	H3W_MODE_MARKER_GROUPS = 0x3C,
	H3W_MODE_MARKER_GROUP_SIZE = 0x10,
	H3W_MODE_MARKER_SIZE = 0x24,

	H3W_MAXIMUM_BITMAPS = 256,
};

/* Halo 3: ODST. An object tag of an ODST map has 0x10 bytes more
before its own fields than Halo 3's (the kit: "health packs" and
"simulation interpolation" added to the object), so every weapon and
projectile field from 0xF8 on lies 0x10 higher - checked in sc100.map
against guardian.map's assault rifle, plasma pistol and their projectiles:
flags 0x19C, melee damage 0x25C, autoaim 0x338, first person 0x40C,
magazines 0x434, triggers 0x440, barrels 0x44C; a projectile's impact
damage 0x200, velocity 0x24C. The blocks' own layouts are Halo 3's.
Whether a map is ODST's is asked of the map read (its tag groups), not of
the level: a weapon may come from another map. HALO_ODST_WEAPONS=0: read
as Halo 3's (no weapon of an ODST map is made, as before). */
H2_ALIGN static unsigned long h3w_object_shift(struct h3_cache *cache)
{
#if !defined(HALO_GXM_NULL)
	static struct h3_cache *known;
	static char known_name[64];
	static unsigned long shift;

	/* (asked once a map: its address and its name, as a later map may lie where an earlier one did) */
	if (cache != known || (cache && strcmp(known_name, h3_cache_name(cache))))
	{
		known = cache;
		snprintf(known_name, sizeof(known_name), "%s", cache ? h3_cache_name(cache) : "");
		shift = cache && (h3_cache_find_tag(cache, 'achi', NULL) != NONE || h3_cache_find_tag(cache, 'aigl', NULL) != NONE) &&
			!(getenv("HALO_ODST_WEAPONS") && !atoi(getenv("HALO_ODST_WEAPONS"))) ? 0x10 : 0;
	}
	return shift;
#else
	(void)cache;
	return 0;
#endif
}
#define H3W_WEAP_FLAGS (H3W_WEAP_FLAGS_H3 + h3w_object_shift(cache))
#define H3W_WEAP_HEAT (H3W_WEAP_HEAT_H3 + h3w_object_shift(cache))
#define H3W_WEAP_MELEE_PYRAMID (H3W_WEAP_MELEE_PYRAMID_H3 + h3w_object_shift(cache))
#define H3W_WEAP_MELEE_DAMAGE (H3W_WEAP_MELEE_DAMAGE_H3 + h3w_object_shift(cache))
#define H3W_WEAP_MELEE_RESPONSE (H3W_WEAP_MELEE_RESPONSE_H3 + h3w_object_shift(cache))
#define H3W_WEAP_LUNGE_DAMAGE (H3W_WEAP_LUNGE_DAMAGE_H3 + h3w_object_shift(cache))
#define H3W_WEAP_ZOOM_LEVELS (H3W_WEAP_ZOOM_LEVELS_H3 + h3w_object_shift(cache))
#define H3W_WEAP_ZOOM (H3W_WEAP_ZOOM_H3 + h3w_object_shift(cache))
#define H3W_WEAP_AUTOAIM (H3W_WEAP_AUTOAIM_H3 + h3w_object_shift(cache))
#define H3W_WEAP_CLASS (H3W_WEAP_CLASS_H3 + h3w_object_shift(cache))
#define H3W_WEAP_LABEL (H3W_WEAP_LABEL_H3 + h3w_object_shift(cache))
#define H3W_WEAP_CAMO_DING (H3W_WEAP_CAMO_DING_H3 + h3w_object_shift(cache))
#define H3W_WEAP_FIRST_PERSON (H3W_WEAP_FIRST_PERSON_H3 + h3w_object_shift(cache))
#define H3W_WEAP_MAGAZINES (H3W_WEAP_MAGAZINES_H3 + h3w_object_shift(cache))
#define H3W_WEAP_TRIGGERS (H3W_WEAP_TRIGGERS_H3 + h3w_object_shift(cache))
#define H3W_WEAP_BARRELS (H3W_WEAP_BARRELS_H3 + h3w_object_shift(cache))
#define H3W_PROJ_FLAGS (H3W_PROJ_FLAGS_H3 + h3w_object_shift(cache))
#define H3W_PROJ_TIMER_STARTS (H3W_PROJ_TIMER_STARTS_H3 + h3w_object_shift(cache))
#define H3W_PROJ_COLLISION_RADIUS (H3W_PROJ_COLLISION_RADIUS_H3 + h3w_object_shift(cache))
#define H3W_PROJ_ARMING_TIME (H3W_PROJ_ARMING_TIME_H3 + h3w_object_shift(cache))
#define H3W_PROJ_DANGER_RADIUS (H3W_PROJ_DANGER_RADIUS_H3 + h3w_object_shift(cache))
#define H3W_PROJ_TIMER (H3W_PROJ_TIMER_H3 + h3w_object_shift(cache))
#define H3W_PROJ_MINIMUM_VELOCITY (H3W_PROJ_MINIMUM_VELOCITY_H3 + h3w_object_shift(cache))
#define H3W_PROJ_MAXIMUM_RANGE (H3W_PROJ_MAXIMUM_RANGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_DETONATION_DAMAGE (H3W_PROJ_DETONATION_DAMAGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_ATTACHED_DAMAGE (H3W_PROJ_ATTACHED_DAMAGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_SUPER_DAMAGE (H3W_PROJ_SUPER_DAMAGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_ATTACHED_SUPER_DAMAGE (H3W_PROJ_ATTACHED_SUPER_DAMAGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_IMPACT_DAMAGE (H3W_PROJ_IMPACT_DAMAGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_AIR_GRAVITY (H3W_PROJ_AIR_GRAVITY_H3 + h3w_object_shift(cache))
#define H3W_PROJ_AIR_DAMAGE_RANGE (H3W_PROJ_AIR_DAMAGE_RANGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_WATER_GRAVITY (H3W_PROJ_WATER_GRAVITY_H3 + h3w_object_shift(cache))
#define H3W_PROJ_WATER_DAMAGE_RANGE (H3W_PROJ_WATER_DAMAGE_RANGE_H3 + h3w_object_shift(cache))
#define H3W_PROJ_VELOCITY (H3W_PROJ_VELOCITY_H3 + h3w_object_shift(cache))
#define H3W_PROJ_GUIDED (H3W_PROJ_GUIDED_H3 + h3w_object_shift(cache))
#define H3W_PROJ_ACCELERATION_RANGE (H3W_PROJ_ACCELERATION_RANGE_H3 + h3w_object_shift(cache))


/* (the last: the ODST's arms, an ODST map's - it has no Spartan) */
#define H3W_ARMS_MODES { "objects\\characters\\masterchief\\mp_masterchief\\fp\\fp", "objects\\characters\\masterchief\\fp\\fp", \
	"objects\\characters\\odst_recon\\fp\\fp" }

/* ---------- structures */

/* the Halo 3 weapons made: the collection (h2w_kinds') each stands in
for - what a Halo 2 level hands out and what the multiplayer start gives;
the kit stand-in, label and sword flag of that row - and Halo 3's weapon.
(A Halo 3 level's own placements are the direct level make's, through
h3_weapons_for.) Halo 3's twenty-two multiplayer weapons: the eight of no
Halo 2 twin have rows of their own in h2w_kinds (h2_weapons.c's end) */
static struct
{
	char const *collection;
	char const *h3;
} const h3w_kinds[] =
{
	{ "assault_rifle", "objects\\weapons\\rifle\\assault_rifle\\assault_rifle" },
	{ "battle_rifle", "objects\\weapons\\rifle\\battle_rifle\\battle_rifle" },
	{ "magnum", "objects\\weapons\\pistol\\magnum\\magnum" },
	{ "smg", "objects\\weapons\\rifle\\smg\\smg" },
	{ "plasma_rifle", "objects\\weapons\\rifle\\plasma_rifle\\plasma_rifle" },
	{ "brute_plasma_rifle", "objects\\weapons\\rifle\\plasma_rifle_red\\plasma_rifle_red" },
	{ "plasma_pistol", "objects\\weapons\\pistol\\plasma_pistol\\plasma_pistol" },
	{ "needler", "objects\\weapons\\pistol\\needler\\needler" },
	{ "carbine", "objects\\weapons\\rifle\\covenant_carbine\\covenant_carbine" },
	{ "shotgun", "objects\\weapons\\rifle\\shotgun\\shotgun" },
	{ "sniper_rifle", "objects\\weapons\\rifle\\sniper_rifle\\sniper_rifle" },
	{ "beam_rifle", "objects\\weapons\\rifle\\beam_rifle\\beam_rifle" },
	{ "spike_rifle", "objects\\weapons\\rifle\\spike_rifle\\spike_rifle" },
	{ "excavator", "objects\\weapons\\pistol\\excavator\\excavator" },
	{ "brute_shot", "objects\\weapons\\support_low\\brute_shot\\brute_shot" },
	{ "rocket_launcher", "objects\\weapons\\support_high\\rocket_launcher\\rocket_launcher" },
	{ "flak_cannon", "objects\\weapons\\support_high\\flak_cannon\\flak_cannon" },
	{ "spartan_laser", "objects\\weapons\\support_high\\spartan_laser\\spartan_laser" },
	{ "sentinel_beam", "objects\\weapons\\support_low\\sentinel_gun\\sentinel_gun" },
	{ "energy_sword", "objects\\weapons\\melee\\energy_blade\\energy_blade" },
	{ "gravity_hammer", "objects\\weapons\\melee\\gravity_hammer\\gravity_hammer" },
	{ "flamethrower", "objects\\weapons\\turret\\flamethrower\\flamethrower" },
	{ "missile_pod", "objects\\weapons\\turret\\missile_pod\\missile_pod" },
	{ "machinegun_turret", "objects\\weapons\\turret\\machinegun_turret\\machinegun_turret" },
	{ "plasma_cannon", "objects\\weapons\\turret\\plasma_cannon\\plasma_cannon" },
	{ "smg_silenced", "objects\\weapons\\rifle\\smg_silenced\\smg_silenced" },
	/* (the Collection's: named by its later maps' Forge palettes; made where the level's map holds them) */
	{ "automag", "objects\\weapons\\pistol\\automag\\automag" },
	{ "golf_club", "objects\\levels\\dlc\\shared\\golf_club\\golf_club" },
	/* (h3pc7) the Hunter's particle cannon, an AI's only (h2w_kinds'
	ai_only row: Halo 2's Hunter weapon of the same name): no world or
	first-person model - the cannon is the Hunter's own arm, its bolts fired
	from the Hunter's markers - Halo 3's rate, burst, projectile and damage
	on the stand-in. Made on a Halo 3 level whose characters carry it;
	HALO_H3_HUNTER_CANNON=0: not (the Hunters unarmed, as before) */
	{ "h3_hunter_particle_cannon", "objects\\characters\\hunter\\hunter_particle_cannon\\hunter_particle_cannon" },
};
#define H3W_KIND_COUNT ((long)(sizeof(h3w_kinds) / sizeof(h3w_kinds[0])))

/* a Halo 3 damage effect (jpt!) read: its radii (falloff, cutoff, core),
its damage (minimum, lower and upper bound), its instantaneous
acceleration, flags, side effect (3: emp - the plasma pistol's overcharge),
its category's name; valid FALSE: none */
struct h3w_jpt
{
	boolean valid;
	long tag;
	float radius[3];
	float damage[3];
	float acceleration;
	unsigned long flags;
	short side_effect;
	char category[32];
	char name[64];
	/* Halo 3's damage table's multiplier for it on a
	Spartan's shield [0] and body [1] (h3w_spartan_multipliers) */
	float spartan[2];
	/* its multiplier on every armor class (h3w_armor_classes) */
	boolean classes_read;
	float classes[H2_MAXIMUM_ARMOR_CLASSES];
	/* what it shows the player it hits: its damage response's classes (h3_damage_response.h) */
	struct h3_damage_response response;
};

/* what a Halo 3 weapon keeps beside h2w_weapon's fields */
struct h3w_weapon
{
	long h3_kind;
	char label[32];             /* its animation label (the weap's weapon name sid; a melee weapon's its class's) */
	char class_name[32];        /* its weapon class sid (rifle, pistol, missile, support, sword, hammer, turret) */
	char h3_name[64];
	unsigned long flags;        /* the weap's flags (H3W_WEAP_FLAGS) */
	float camo_ding, camo_regrowth; /* (H3W_WEAP_CAMO_DING) */
	/* its melee's [0] and its lunge's [1] damage on the Spartan: the damage
	table's multipliers for the shield and the body (h3w_spartan_multipliers);
	-1: none read */
	float hit_spartan[2][2];
	/* its melee's [0] and its lunge's [1] damage responses (h3_damage_response.h) */
	struct h3_damage_response hit_response[2];
	/* its barrels' projectiles' damage effects (the jpt!s): [0] the primary
	barrel's, [1] the secondary's (the charged bolt's, the laser beam's) -
	the impact's, the detonation's (the rocket's, grenade's, beam's
	explosion), the attached detonation's, the super detonation's and the
	attached super detonation's (the needler's supercombine) */
	struct h3w_jpt impact[2], detonation[2], attached[2], super_[2], attached_super[2];
	float maximum_range;
	/* the barrels' shots a fire, heat and age a round ([1] the second's:
	the laser's beam fires five rounds of 0.04 battery, the charged bolt one
	of 0.15), and whether a barrel's firing effects fire no shot (the laser's
	first: its aiming tracer, shot count 0..0) */
	short shots[2];
	float heat[2], age[2];
	boolean fires_nothing[2];
	/* its trigger's charge (the plasma pistol's, the laser's): charging and
	charged time, the overcharged action, the charged illumination, the spew
	time; charges FALSE: none */
	boolean charges;
	float charging_time, charged_time, charged_illumination, spew_time;
	short overcharged_action;
	/* a melee weapon's strike explosion (the gravity hammer's
	gravity_hammer_explosion, the damage part of its impact effect);
	area.valid FALSE: none */
	struct h3w_jpt area;
};

/* a bitmap made for the build from a Halo 3 one, by name (the same map on the
first-person and the world model made once) */
static struct
{
	long count;
	struct { char name[H3_SPARTAN_NAME_SIZE]; long bitmap; } made[H3W_MAXIMUM_BITMAPS];
} h3w_bitmaps;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3w_bitmaps);
/* (h3_sandbox.c) the bytes the build's DXT-encoded multipurpose maps would
have had as A8R8G8B8, less theirs: what its maps would have come to
gathered without h3_spartan_multipurpose_compact */
static unsigned long h3w_compact_saved;

/* (h3_sandbox.c: a Halo 3 level made from its own map) the level being
made: on, its map, and the tag paths its scenario's palettes name - what it
can place; the weapons and vehicles made are these (and the players' start)
from that map, no Halo 2 level's rules */
static struct
{
	boolean on;
	char directory[256];
	char name[64];
	char const *const *paths;
	long path_count;
	struct h3_cache *cache;     /* the level's own map, open (borrowed: not closed here); NULL opens it */
} h3w_level;

/* ---------- private code: helpers */

H2_ALIGN static boolean h3_weapons_on(void)
{
	char const *setting = getenv("HALO_H3_WEAPONS");

	return h3w_level.on || (setting && atoi(setting) > 0);
}

/* (a Halo 3 level) whether its palettes name the tag path (a weap's or a
vehi's full path) */
H2_ALIGN static boolean h3w_level_names(char const *path)
{
	long i;

	for (i = 0; path && i < h3w_level.path_count; i++)
	{
		if (h3w_level.paths[i] && !strcmp(h3w_level.paths[i], path))
			return TRUE;
	}
	return FALSE;
}

/* (a Halo 3 level) whether the weapon of a collection is made for it: one
its palettes name, or the players' starting weapons (Halo 3's default start,
the assault rifle and the magnum: h3_weapons_start), or every one
(HALO_H2_ALL_WEAPONS) */
H2_ALIGN static boolean h3w_level_wants(char const *h3_path, char const *collection)
{
	return h3w_level_names(h3_path) || !strcmp(collection, "assault_rifle") || !strcmp(collection, "magnum") ||
		getenv("HALO_H2_ALL_WEAPONS") != NULL;
}

/* (h3_sandbox.c) the Halo 3 level being made named, and let go */
H2_ALIGN static void h3_weapons_level_begin(char const *directory, char const *name, char const *const *paths, long path_count,
	struct h3_cache *cache)
{
	memset(&h3w_level, 0, sizeof(h3w_level));
	h3w_level.on = TRUE;
	h3w_level.cache = cache;
	snprintf(h3w_level.directory, sizeof(h3w_level.directory), "%s", directory ? directory : "");
	snprintf(h3w_level.name, sizeof(h3w_level.name), "%s", name ? name : "");
	h3w_level.paths = paths;
	h3w_level.path_count = path_count;
}

H2_ALIGN static void h3_weapons_level_end(void)
{
	memset(&h3w_level, 0, sizeof(h3w_level));
}

/* (h2_weapons.c) whether a Halo 3 level is being made */
H2_ALIGN static boolean h3_weapons_level_on(void)
{
	return h3w_level.on;
}

/* this engine's marker and node names are spaced, Halo 3's underscored */
H2_ALIGN static void h3w_name(struct h3_cache *cache, unsigned long sid, char *out, long size)
{
	char const *text = h3_cache_string(cache, sid);
	char *p;

	snprintf(out, (size_t)size, "%s", text && text[0] ? text : "node");
	for (p = out; *p; p++)
	{
		if (*p == '_')
			*p = ' ';
	}
}

/* the Halo 3 map read: HALO_H3_WEAPONS_MAP's, else HALO_H3_ANIMATION_MAP's,
else the first of H3_SPARTAN_MAPS that holds the first weapon */
H2_ALIGN static struct h3_cache *h3w_cache_open(char *why, long why_size)
{
	static char const *const maps[] = H3_SPARTAN_MAPS;
	char directory[256];
	char const *named = getenv("HALO_H3_WEAPONS_MAP");
	unsigned long i;

	if (!named)
		named = getenv("HALO_H3_ANIMATION_MAP");
	/* (a Halo 3 level: its own map, whatever it holds - the level's open one) */
	if (h3w_level.on)
		return h3w_level.cache ? h3w_level.cache : h3_cache_open(h3w_level.directory, h3w_level.name, why, why_size);
	if (!h3_spartan_maps_directory(directory, sizeof(directory)))
	{
		snprintf(why, (size_t)why_size, "no Halo 3 maps in the content folder");
		return NULL;
	}
	for (i = 0; i < (named ? 1 : sizeof(maps) / sizeof(maps[0])); i++)
	{
		struct h3_cache *cache = h3_cache_open(directory, named ? named : maps[i], why, why_size);

		if (cache && h3_cache_find_tag(cache, 'weap', h3w_kinds[0].h3) != NONE)
			return cache;
		if (cache)
			h3_cache_close(cache);
	}
	snprintf(why, (size_t)why_size, "no Halo 3 map found holds the weapons");
	return NULL;
}

/* ---------- private code: models */

/* a material of a Halo 3 model (h3_spartan.c's) as one of the build's
shaders: this engine's model shader with its maps (made the build's bitmaps,
one a name), its detail and bump scales, its highlight; NONE if there is no
room */
H2_ALIGN static long h3w_bitmap(struct build *build, struct h3_spartan *sp, short index)
{
	struct h3_spartan_bitmap *b;
	unsigned char *pixels;
	char path[256];
	long i, made;

	if (index < 0 || index >= sp->bitmap_count)
		return NONE;
	b = &sp->bitmaps[index];
	for (i = 0; i < h3w_bitmaps.count; i++)
	{
		if (!strcmp(h3w_bitmaps.made[i].name, b->name))
			return h3w_bitmaps.made[i].bitmap;
	}
	if ((!b->pixels && b->memo != H3_SPARTAN_MEMO_TAKEN) || !b->size)
		return NONE;
	/* (h3vita) the model's pixels handed over to the build's bitmap, not
	copied - a Guardian sandbox at the Vita's 256 held 50 MB of them twice at
	the make's peak - when the name is remembered (a second ask for the same
	map finds the bitmap by its name; the model keeps none). The kept arms
	model's maps go the same way: their names are remembered first */
	/* (a map taken from the level's pixel pack has none to hand over or copy:
	the build's bitmap is the pack's bytes too) */
	if (b->memo == H3_SPARTAN_MEMO_TAKEN)
		pixels = NULL;
	else if (h3w_bitmaps.count < H3W_MAXIMUM_BITMAPS)
	{
		pixels = b->pixels;
		b->pixels = NULL;
	}
	else
	{
		if (!(pixels = malloc(b->size)))
			return NONE;
		memcpy(pixels, b->pixels, b->size);
	}
	snprintf(path, sizeof(path), "h3\\bitmaps\\%s", b->name);
	made = bitmap_made(build, path, b->width, b->height, b->format, b->mipmaps, 0, pixels, b->size);
	/* (h3_sandbox.c's budget: a DXT-encoded multipurpose map's bytes as A8R8G8B8) */
	if (made != NONE && b->full_size > b->size)
		h3w_compact_saved += b->full_size - b->size;
	if (made != NONE && b->memo)
	{
		build->bitmaps[made].memo = b->memo == H3_SPARTAN_MEMO_TAKEN ? BITMAP_MEMO_TAKEN : BITMAP_MEMO_NOTED;
		memcpy(build->bitmaps[made].memo_key, b->memo_key, sizeof(b->memo_key));
		build->bitmaps[made].memo_pack_offset = b->pack_offset;
	}
	if (made != NONE && h3w_bitmaps.count < H3W_MAXIMUM_BITMAPS)
	{
		snprintf(h3w_bitmaps.made[h3w_bitmaps.count].name, H3_SPARTAN_NAME_SIZE, "%s", b->name);
		h3w_bitmaps.made[h3w_bitmaps.count++].bitmap = made;
	}
	return made;
}

H2_ALIGN static short h3w_shader(struct build *build, struct h3_spartan *sp, short material)
{
	struct h3_spartan_material const *m = &sp->materials[material];
	struct shader *sh;
	long base, k;
	char path[256];

	snprintf(path, sizeof(path), "h3\\shaders\\%s", m->name);
	/* (one a name: the first-person and the world model share most) */
	for (k = 0; k < build->shader_count; k++)
	{
		if (build->shaders[k].h2_tag == NONE && !strcmp(build->shaders[k].path, path))
			return (short)k;
	}
	if (build->shader_count >= BUILD_SHADER_ROOM(build))
		return NONE;
	base = h3w_bitmap(build, sp, m->base_bitmap);
	if (base == NONE)
		return NONE;
	sh = &build->shaders[build->shader_count];
	memset(sh, 0, sizeof(*sh));
	sh->h2_tag = NONE;
	sh->group = 'senv';
	sh->rendered = TRUE;
	sh->bitmap = base;
	sh->alpha_bitmap = sh->ripple_bitmap = sh->reflection_bitmap = NONE;
	if (m->illum_only)
	{
		/* (a material of its self-illumination alone - an assault rifle's
		display: its map, tinted, added; as h2w_digit_shader's) */
		sh->group = 'schi';
		sh->blend = m->plasma ? 0 : 3;
		snprintf(sh->path, sizeof(sh->path), "%s", path);
		return (short)build->shader_count++;
	}
	sh->detail_bitmap[0] = sh->detail_bitmap[1] = NONE;
	sh->bump_bitmap = sh->cube_bitmap = sh->illum_bitmap = sh->multipurpose_bitmap = NONE;
	sh->illum_three_tag = sh->specular_multipurpose = sh->scope_overlay_bitmap = sh->texture_camera_white = sh->sky_bitmap2 = NONE;
	sh->plasma_illum_bitmap = NONE;
	for (k = 0; k < 4; k++)
		sh->plasma_bitmap[k] = NONE, sh->waves[k].bitmap = NONE;
	sh->glass_specular_bitmap = NONE;
	sh->detail_alpha = -1.0f;
	sh->multipurpose_bitmap = h3w_bitmap(build, sp, m->multipurpose_bitmap);
	/* (h3pc5: its change color, by the multipurpose map's mask: a Halo 3
	character's armor, white without. HALO_H3_CHANGE_COLORS=0: none) */
	sh->h3_change_colour = m->change_colour && sh->multipurpose_bitmap != NONE &&
		!(getenv("HALO_H3_CHANGE_COLORS") && !atoi(getenv("HALO_H3_CHANGE_COLORS")));
	sh->detail_bitmap[0] = h3w_bitmap(build, sp, m->detail_bitmap);
	/* (HALO_H3_WEAPON_NO_BUMP=1: no bump map on a Halo 3 weapon's or arms'
	material - for finding the red/green world bug) */
	sh->bump_bitmap = getenv("HALO_H3_WEAPON_NO_BUMP") ? NONE : h3w_bitmap(build, sp, m->bump_bitmap);
	sh->detail_scale[0] = m->detail_scale[0];
	sh->detail_scale[1] = m->detail_scale[1];
	sh->bump_scale = m->bump_scale[0];
	memcpy(sh->illum_color, m->illum_color, sizeof(sh->illum_color));
	/* (Halo 2's material record: what the soso writer and the per-pixel pass
	read - its detail and bump scales, its highlight's colours and curve.
	OFF by default for now - a STAND-IN look, the plain model shader -:
	with it, once a Halo 3 weapon is made again after the spawn's (a death,
	a pickup, "@weapon") the world draws through the weapon's maps - red/green
	bump bands, or black - until the level is left: a texture stage the
	per-pixel model pass leaves set that the environment pass inherits
	(HALO_H2_MATERIALS_OLD=1 clears it;
	the renderer's fix belongs to the lighting code). HALO_H3_WEAPON_MATERIALS=1
	brings the record back) */
	sh->material.known = getenv("HALO_H3_WEAPON_MATERIALS") && atoi(getenv("HALO_H3_WEAPON_MATERIALS")) > 0;
	sh->material.bump_tag = sh->material.base_tag = sh->material.detail_tag = sh->material.secondary_tag = NONE;
	sh->material.cube_tag = sh->material.change_colour_tag = NONE;
	sh->material.bump_scale[0] = m->bump_scale[0];
	sh->material.bump_scale[1] = m->bump_scale[1];
	sh->material.detail_scale[0] = m->detail_scale[0];
	sh->material.detail_scale[1] = m->detail_scale[1];
	sh->material.base_scale[0] = sh->material.base_scale[1] = 1.0f;
	sh->material.specular_color = m->specular_color;
	sh->material.specular_glancing_color = m->specular_glancing_color;
	sh->material.shader_specular_type = (signed char)m->specular_type;
	sh->material.shader_lightmap_type = -1;
	sh->material.lightmap_specular_brightness = -1.0f;
	/* (its render method, for the level's record of it - h3_obj8.inc) */
	sh->h3_method_plus_one = m->render_method != NONE ? m->render_method + 1 : 0;
	snprintf(sh->path, sizeof(sh->path), "%s", path);
	return (short)build->shader_count++;
}

/* a Halo 3 weapon's counter's digits (its materials 'tens' and 'ones', their
image the numbers bitmap's by the weapon's rounds): twenty added shaders of
the model's ten digit bitmaps, the tens' 0..9 then the ones', named as
h2w_digit_shader names Halo 2's - h2_weapon_counter.c finds them by name and
draws the one the rounds pick; the first's index of place (0 tens, 1 ones),
NONE if they cannot be made */
H2_ALIGN static short h3w_digit_shader(struct build *build, struct h3_spartan *sp, int place)
{
	long d;
	int p;

	if (build->h2w_digit_tried)
		return build->h2w_digit_first == NONE ? NONE : (short)(build->h2w_digit_first + 10 * place);
	for (d = 0; d < 10; d++)
	{
		if (sp->digit_bitmaps[d] == NONE)
		{
			if (getenv("HALO_H3_DISPLAY_LOG"))
				platform_log("h3 weapons: the counter's digit %ld has no bitmap", d);
			return NONE;
		}
	}
	build->h2w_digit_tried = TRUE;
	build->h2w_digit_first = NONE;
	if (build->shader_count + 20 > BUILD_SHADER_ROOM(build))
		return NONE;
	for (p = 0; p < 2; p++)
	{
		for (d = 0; d < 10; d++)
		{
			long b = h3w_bitmap(build, sp, sp->digit_bitmaps[d]);
			struct shader *sh = &build->shaders[build->shader_count];

			if (b == NONE)
			{
				build->h2w_digit_first = NONE;
				return NONE;
			}
			memset(sh, 0, sizeof(*sh));
			sh->h2_tag = NONE;
			sh->bitmap = b;
			sh->alpha_bitmap = sh->ripple_bitmap = sh->reflection_bitmap = NONE;
			sh->group = 'schi';
			sh->blend = 3;
			sh->rendered = TRUE;
			snprintf(sh->path, sizeof(sh->path), "h2\\shaders\\digits %s %ld", p ? "ones" : "tens", d);
			if (build->h2w_digit_first == NONE)
				build->h2w_digit_first = (short)build->shader_count;
			build->shader_count++;
		}
	}
	return (short)(build->h2w_digit_first + 10 * place);
}

/* a Halo 3 weapon's compass (the assault rifle's): eight added shaders of
the model's compass bitmaps, "h2\shaders\compass 0..7" - h2_weapon_counter.c draws the one the holder's facing
picks; the first's index, NONE if they cannot be made (the compass drawn as its first image then, as before) */
H2_ALIGN static short h3w_compass_shader(struct build *build, struct h3_spartan *sp)
{
	long d;

	if (build->h3w_compass_tried)
		return build->h3w_compass_first;
	build->h3w_compass_tried = TRUE;
	build->h3w_compass_first = NONE;
	for (d = 0; d < 8; d++)
	{
		if (sp->compass_bitmaps[d] == NONE)
			return NONE;
	}
	if (build->shader_count + 8 > BUILD_SHADER_ROOM(build))
		return NONE;
	for (d = 0; d < 8; d++)
	{
		long b = h3w_bitmap(build, sp, sp->compass_bitmaps[d]);
		struct shader *sh = &build->shaders[build->shader_count];

		if (b == NONE)
		{
			build->h3w_compass_first = NONE;
			return NONE;
		}
		memset(sh, 0, sizeof(*sh));
		sh->h2_tag = NONE;
		sh->bitmap = b;
		sh->alpha_bitmap = sh->ripple_bitmap = sh->reflection_bitmap = NONE;
		sh->group = 'schi';
		sh->blend = 3;
		sh->rendered = TRUE;
		snprintf(sh->path, sizeof(sh->path), "h2\\shaders\\compass %ld", d);
		if (build->h3w_compass_first == NONE)
			build->h3w_compass_first = (short)build->shader_count;
		build->shader_count++;
	}
	return build->h3w_compass_first;
}

/* a Halo 3 render model added to m (as h2w_model_add adds a Halo 2 one): its
nodes by name - one there already is shared -, its markers, its parts of
the look's permutations (h3_model_read: the first-person arms' and the
weapon's own), their materials the build's shaders; FALSE if nothing of it
was drawn. skip: a material name part not drawn (NULL none); offset: where
the model's origin is in m (NULL: at m's - a vehicle's child object at its
marker, h3_vehicles.c: its positions and its nodes' inverses moved, as
h2w_model_add_renamed moves a Halo 2 piece's) */
/* the first-person arms' model kept read between the weapons (every
first-person model is the arms and the weapon's own: the arms' read, its
pages inflated, took a second each of the twenty); let go after the gather */
enum { H3W_MODELS_KEPT = 2 };   /* (the Spartan's arms and the Elite's) */
static struct
{
	struct h3_cache *cache;
	long mode_tag;
	struct h3_spartan *sp;
} h3w_model_kept[H3W_MODELS_KEPT];

H2_ALIGN static void h3w_model_kept_free(void)
{
	long k;

	for (k = 0; k < H3W_MODELS_KEPT; k++)
	{
		if (h3w_model_kept[k].sp)
			h3_spartan_free(h3w_model_kept[k].sp);
	}
	memset(h3w_model_kept, 0, sizeof(h3w_model_kept));
}

/* the model kept, NULL if it is not */
H2_ALIGN static struct h3_spartan *h3w_model_kept_find(struct h3_cache *cache, long mode_tag)
{
	long k;

	for (k = 0; k < H3W_MODELS_KEPT; k++)
	{
		if (h3w_model_kept[k].sp && h3w_model_kept[k].cache == cache && h3w_model_kept[k].mode_tag == mode_tag)
			return h3w_model_kept[k].sp;
	}
	return NULL;
}

/* a model read done with: kept if it is a pair of arms (not kept already),
else let go unless it is a kept one */
H2_ALIGN static void h3w_model_done(struct h3_cache *cache, long mode_tag, struct h3_spartan *sp)
{
	char const *name = h3_cache_tag_name(cache, mode_tag);
	size_t length = name ? strlen(name) : 0;
	long k;

	for (k = 0; k < H3W_MODELS_KEPT; k++)
	{
		if (sp == h3w_model_kept[k].sp)
			return;
	}
	if (name && length > 6 && !strcmp(name + length - 6, "\\fp\\fp"))
	{
		for (k = 0; k < H3W_MODELS_KEPT - 1 && h3w_model_kept[k].sp; k++)
			;
		if (h3w_model_kept[k].sp)
			h3_spartan_free(h3w_model_kept[k].sp);
		h3w_model_kept[k].cache = cache;
		h3w_model_kept[k].mode_tag = mode_tag;
		h3w_model_kept[k].sp = sp;
		return;
	}
	h3_spartan_free(sp);
}

/* the most nodes a first-person arms model may keep so that the gun's own (render model tag gun) all fit after them: the
Spartan's 37 and the needler's 15, a needle each, are more than this engine skins, and a node past its last has none - its
needle flew off. The arms' fingertips move with their fingers instead */
H2_ALIGN static long h3w_arms_node_limit(struct h3_cache *cache, long gun)
{
	struct h3_cache_tag t;
	long count = 0;
	unsigned long nodes = 0;

	if (getenv("HALO_H3_ARMS_FOLD") && !atoi(getenv("HALO_H3_ARMS_FOLD")))
		return 0;
	if (!h3_cache_tag_get(cache, gun, &t) || t.group_tag != 'mode' ||
		!h3_cache_block(cache, t.address + H3W_MODE_NODES, H3W_MODE_NODE_SIZE, &count, &nodes) || count < 1 || count >= H2W_MAXIMUM_NODES)
	{
		return 0;
	}
	return H2W_MAXIMUM_NODES - count;
}

/* a Halo 3 render model's nodes and markers added to m (h3w_model_add_look; h3_players.inc: the Elite's own), node_map
each of its nodes' in m; node_limit as below */
H2_ALIGN static void h3w_model_nodes_add(struct h2w_model *m, struct h3_cache *cache, long mode_tag, unsigned long address, unsigned long nodes,
	long node_count, float const *offset, long node_limit, short *node_map)
{
	long i, group_count = 0;
	unsigned long groups = 0;
	boolean dropped[H3_SPARTAN_MAXIMUM_NODES];

	/* (a model of more nodes than the limit: leaves let go until it fits -
	the fingers and toes first, then the deepest) */
	{
		short parents[H3_SPARTAN_MAXIMUM_NODES];
		long kept = m->node_count + node_count;

		for (i = 0; i < node_count; i++)
		{
			unsigned char const *c = h3_cache_at(cache, nodes + H3W_MODE_NODE_SIZE * (unsigned long)i, H3W_MODE_NODE_SIZE);

			parents[i] = c ? read16(c + 4) : NONE;
			dropped[i] = FALSE;
			/* (h3pc6: a node m has already - a model read again for another of
			its regions, h3_characters.c - is no new one: counted, it let the
			read's head and hands go to their parents, a Marine's helmet left
			on his neck) */
			if (c && !(HALO_ENV_TICK("HALO_H3_DAMAGE_REGIONS") && !atoi(HALO_ENV_TICK("HALO_H3_DAMAGE_REGIONS"))))
			{
				char name[32];

				h3w_name(cache, read32(c), name, sizeof(name));
				if (h2w_model_node(m, name) != NONE)
					kept--;
			}
		}
		while (node_limit > 0 && kept > node_limit)
		{
			long best = NONE, best_score = -1;

			for (i = 1; i < node_count; i++)
			{
				unsigned char const *c;
				char name[32];
				long k, depth = 0, score;

				if (dropped[i])
					continue;
				for (k = i + 1; k < node_count && (dropped[k] || parents[k] != i); k++)
					;
				if (k < node_count)
					continue;
				if (!(c = h3_cache_at(cache, nodes + H3W_MODE_NODE_SIZE * (unsigned long)i, H3W_MODE_NODE_SIZE)))
					continue;
				h3w_name(cache, read32(c), name, sizeof(name));
				for (k = i; k > 0 && parents[k] >= 0 && parents[k] < k && depth < 64; k = parents[k])
					depth++;
				score = depth + (strstr(name, "finger") || strstr(name, "thumb") || strstr(name, "index") || strstr(name, "middle") ||
					strstr(name, "ring") || strstr(name, "pinky") || strstr(name, "toe") ? 1000 : 0);
				if (score >= best_score)
					best_score = score, best = i;
			}
			if (best == NONE)
				break;
			dropped[best] = TRUE;
			kept--;
		}
	}
	/* nodes */
	for (i = 0; i < node_count; i++)
	{
		unsigned char const *c = h3_cache_at(cache, nodes + H3W_MODE_NODE_SIZE * (unsigned long)i, H3W_MODE_NODE_SIZE);
		char name[32];
		short n, parent;

		node_map[i] = NONE;
		if (!c)
			continue;
		h3w_name(cache, read32(c), name, sizeof(name));
		parent = read16(c + 4);
		if (dropped[i])
		{
			node_map[i] = parent >= 0 && parent < i ? node_map[parent] : 0;
			continue;
		}
		n = h2w_model_node(m, name);
		if (n == NONE && m->node_count < H2W_MAXIMUM_NODES)
		{
			struct h2w_node *o = &m->nodes[m->node_count];

			memset(o, 0, sizeof(*o));
			snprintf(o->name, sizeof(o->name), "%s", name);
			o->parent = parent >= 0 && parent < i ? node_map[parent] : NONE;
			memcpy(o->translation, c + 0xC, 12);
			memcpy(o->rotation, c + 0x18, 16);
			memcpy(&o->scale, c + 0x28, 4);
			memcpy(o->inverse, c + 0x2C, 48);
			if (offset)
			{
				int a;

				for (a = 0; a < 3; a++)
					o->inverse[9 + a] -= o->inverse[a] * offset[0] + o->inverse[3 + a] * offset[1] + o->inverse[6 + a] * offset[2];
				if (o->parent == NONE)
				{
					for (a = 0; a < 3; a++)
						o->translation[a] += offset[a];
				}
			}
			n = (short)m->node_count++;
		}
		node_map[i] = n;
		if (HALO_ENV_TICK("HALO_H3_NODE_LOG") && strstr(h3_cache_tag_name(cache, mode_tag), HALO_ENV_TICK("HALO_H3_NODE_LOG")))
		{
			float const *q = (float const *)(c + 0x18), *tr = (float const *)(c + 0xC);

			platform_log("h3 weapons: %s node %ld '%s' parent %d -> %d: t %.3f %.3f %.3f q %.3f %.3f %.3f %.3f scale %.3f",
				h3_cache_tag_name(cache, mode_tag), i, name, (int)parent, (int)n, tr[0], tr[1], tr[2], q[0], q[1], q[2], q[3],
				*(float const *)(c + 0x28));
		}
	}
	/* markers */
	if (h3_cache_block(cache, address + H3W_MODE_MARKER_GROUPS, H3W_MODE_MARKER_GROUP_SIZE, &group_count, &groups))
	{
		for (i = 0; i < group_count; i++)
		{
			long marker_count = 0, k;
			unsigned long markers = 0;
			char name[32];

			h3w_name(cache, h3_cache_read32(cache, groups + H3W_MODE_MARKER_GROUP_SIZE * (unsigned long)i), name, sizeof(name));
			if (!h3_cache_block(cache, groups + H3W_MODE_MARKER_GROUP_SIZE * (unsigned long)i + 4, H3W_MODE_MARKER_SIZE, &marker_count, &markers))
				continue;
			for (k = 0; k < marker_count && m->marker_count < H2W_MAXIMUM_MARKERS; k++)
			{
				unsigned char const *c = h3_cache_at(cache, markers + H3W_MODE_MARKER_SIZE * (unsigned long)k, H3W_MODE_MARKER_SIZE);
				struct h2w_marker *o = &m->markers[m->marker_count];
				int node = c ? c[2] : -1;

				if (!c || node < 0 || node >= node_count || node_map[node] == NONE)
					continue;
				snprintf(o->name, sizeof(o->name), "%s", name);
				o->node = node_map[node];
				memcpy(o->translation, c + 4, 12);
				memcpy(o->rotation, c + 0x10, 16);
				/* (one marker each of a region's permutations at one place - the Warthog chaingun's "primary trigger" three
				times, its gun's undamaged, damaged and destroyed -: one kept. Written on every permutation, all three were
				found and a vehicle gun fired a round from each, three a shot. HALO_H3_MARKER_COPIES=1: all kept) */
				{
					long q;
					boolean copy = FALSE;

					for (q = 0; q < m->marker_count && !copy && !(HALO_ENV_TICK("HALO_H3_MARKER_COPIES") && atoi(HALO_ENV_TICK("HALO_H3_MARKER_COPIES"))); q++)
						copy = m->markers[q].node == o->node && !strcmp(m->markers[q].name, o->name) &&
							!memcmp(m->markers[q].translation, o->translation, sizeof(o->translation)) &&
							!memcmp(m->markers[q].rotation, o->rotation, sizeof(o->rotation));
					if (copy)
						continue;
				}
				m->marker_count++;
				/* (this engine's names for the hand a biped's left hand takes,
				as h2w_model_add gives them) */
				if (!strcmp(name, "left hand") && m->marker_count + 1 < H2W_MAXIMUM_MARKERS)
				{
					m->markers[m->marker_count] = *o;
					snprintf(m->markers[m->marker_count++].name, 32, "left hand cyborg");
					m->markers[m->marker_count] = *o;
					snprintf(m->markers[m->marker_count++].name, 32, "left hand marine");
				}
			}
		}
	}
}

/* a section's arrays for vertices and indices made (h3w_section_allocated: all of them) */
H2_ALIGN static void h3w_section_alloc(struct h2w_section *s, long vertices, long indices, long parts)
{
	s->positions = malloc(((unsigned long)vertices + 1) * 3 * sizeof(float));
	s->coordinates = malloc(((unsigned long)vertices + 1) * 2 * sizeof(float));
	s->packed = malloc(((unsigned long)vertices + 1) * 3 * sizeof(unsigned long));
	s->nodes = malloc(((unsigned long)vertices + 1) * 4);
	s->weights = malloc(((unsigned long)vertices + 1) * 4);
	s->indices = malloc(((unsigned long)indices + 1) * sizeof(unsigned short));
	s->parts = calloc((unsigned long)parts + 1, sizeof(*s->parts));
}

H2_ALIGN static boolean h3w_section_allocated(struct h2w_section const *s)
{
	return s->positions && s->coordinates && s->packed && s->nodes && s->weights && s->indices && s->parts;
}

/* ---------- the sandbox's models' pieces in the level's pixel pack

A model's piece - one read model's parts added to an h2w_model
(h3w_model_add_look; h3_players.inc's h3p_add, a slot's choice) - is made
from the read model's meshes (their pages, h3_spartan.c's reader) by
h2w_model_add_section, and held until the level's tags are written: on
Guardian 12 MB of the make's heap at its most, and the meshes' pages read
and inflated each time. A pack written by a run that writes it
(HALO_H3_PIXEL_PACK_WRITE=1, h3_level.c) keeps, beside the made maps:

- a read's memo (its key: the reader's kind, the model's tag name, the look,
  the skeleton, the settings below): what the whole read read of the map -
  h3_cache_record_begin's notes and their sum - whether it failed, and its
  parts' materials, slots, choices and sizes;
- a piece's memo (its key: the read's, and everything the piece's making
  takes beside the model: its node map, which materials have a shader, the
  offset, the slot and choice): its parts' bytes as made - each part's
  vertices with their two nodes and weight (36 bytes each), then its strip -
  and what the model takes of them (each part's material, centroid and
  texture coordinates' largest; the piece's bounds and radius).

A make that finds a read's memo reads its notes again: the same bytes, the
read is the same, and the model is read without its meshes (its materials
and bitmaps made or taken as before); a piece whose key is found is its
parts with no vertices held, their bytes the pack's, read and finished as
the model's tags are written (model_unspill). A key not found, or a read
whose notes read other bytes, is made as before. The run that writes the
pack checks its notes as the model is finished and written (h2w_model_finish,
model_made_write): a part changed after it was noted takes its piece back.
H3W_PIECE_MEMO_VERSION: raised when a maker of the pieces changes what it
makes. HALO_H3_PIXEL_PACK_MODELS=0: every piece made. */
enum
{
	H3W_PIECE_MEMO_VERSION = 1,
	H3W_READ_MEMO_MAGIC = 0x64723368,      /* 'h3rd' */
	H3W_PIECE_MEMO_MAGIC = 0x63703368,     /* 'h3pc' */
	H3W_PIECE_HEADER_WORDS = 8,            /* parts, extent (6), radius */
	H3W_PIECE_PART_WORDS = 10,             /* material, vertices, triangles, strip bytes, centroid (3), largest, offset, 0 */
	H3W_READ_PART_WORDS = 5,               /* material, slot, choice, vertices, triangles */
	H3W_READS_KNOWN = 64,
};

boolean h3_hud1_enabled(void);

struct h3w_memo_hash
{
	unsigned long long a, b;
};

H2_ALIGN static void h3w_memo_bytes(struct h3w_memo_hash *h, void const *bytes, unsigned long size)
{
	unsigned char const *b = bytes;
	unsigned long i;

	for (i = 0; i < size; i++)
	{
		h->a = (h->a ^ b[i]) * 1099511628211ULL;
		h->b = (h->b ^ b[i]) * 1099511628211ULL + 0x9E3779B97F4A7C15ULL;
	}
}

H2_ALIGN static void h3w_memo_number(struct h3w_memo_hash *h, long long n)
{
	unsigned char b[8];
	int k;

	for (k = 0; k < 8; k++)
		b[k] = (unsigned char)(n >> (8 * k));
	h3w_memo_bytes(h, b, 8);
}

H2_ALIGN static void h3w_memo_string(struct h3w_memo_hash *h, char const *text)
{
	unsigned long length = text ? (unsigned long)strlen(text) : 0;

	h3w_memo_number(h, text ? (long long)length : -1);
	h3w_memo_bytes(h, text, length);
}

/* a name field of size bytes: its text alone (what lies past its end is not the name) */
H2_ALIGN static void h3w_memo_name(struct h3w_memo_hash *h, char const *name, unsigned long size)
{
	unsigned long length = 0;

	while (length < size && name[length])
		length++;
	h3w_memo_number(h, (long long)length);
	h3w_memo_bytes(h, name, length);
}

H2_ALIGN static void h3w_memo_key(struct h3w_memo_hash const *h, unsigned char *key)
{
	memcpy(key, &h->a, 8);
	memcpy(key + 8, &h->b, 8);
}

/* a read's key: its kind ("look": h3_model_read's; "player": h3_spartan_read_from's,
on skeleton), the model, the look, every setting its reader reads */
H2_ALIGN static void h3w_read_key(unsigned char *key, char const *kind, struct h3_cache *cache, long mode_tag, char const *look,
	struct h3_spartan_skeleton const *skeleton)
{
	static char const *const settings[] = { "HALO_H3_WEAPON_PLASMA", "HALO_H3_WEAPON_DISPLAYS", "HALO_H3X_TILED_SIZE",
		"HALO_H3X_INTERLEAVE", "HALO_H3_MAXIMUM_TEXTURE", "HALO_H3_SPARTAN_P8_BUMP", "HALO_H3_SPARTAN_DXT", "HALO_H3_SPARTAN_MP_DXT",
		"HALO_H3_SPARTAN_MASK_CURVE", "HALO_H3_PLAYER_ARMOURY", "HALO_H3_PLAYER_ELITE" };
	struct h3w_memo_hash h;
	long k;

	h.a = 14695981039346656037ULL;
	h.b = 0x84222325CBF29CE4ULL;
	h3w_memo_string(&h, "h3 model read");
	h3w_memo_number(&h, H3W_PIECE_MEMO_VERSION);
	h3w_memo_string(&h, kind);
	h3w_memo_string(&h, h3_cache_tag_name(cache, mode_tag));
	h3w_memo_number(&h, mode_tag);
	h3w_memo_number(&h, h3_cache_is_x360(cache));
	h3w_memo_string(&h, look);
	h3w_memo_number(&h, h3_hud1_enabled());
	for (k = 0; k < (long)(sizeof(settings) / sizeof(settings[0])); k++)
		h3w_memo_string(&h, getenv(settings[k]));
	h3w_memo_number(&h, skeleton != NULL);
	if (skeleton)
	{
		h3w_memo_number(&h, skeleton->node_count);
		for (k = 0; k < H3_SPARTAN_MAXIMUM_NODES; k++)
			h3w_memo_name(&h, skeleton->names[k], k < skeleton->node_count ? sizeof(skeleton->names[k]) : 0);
		h3w_memo_bytes(&h, skeleton->parents, sizeof(skeleton->parents));
		h3w_memo_bytes(&h, skeleton->inverse, sizeof(skeleton->inverse));
		h3w_memo_number(&h, (long long)skeleton->node_size);
		if (skeleton->nodes && skeleton->node_count > 0)
			h3w_memo_bytes(&h, skeleton->nodes, skeleton->node_size * (unsigned long)skeleton->node_count);
	}
	h3w_memo_key(&h, key);
	if (getenv("HALO_H3_MEMO_KEY_LOG") && atoi(getenv("HALO_H3_MEMO_KEY_LOG")))
		platform_log("h3 weapons: read key: %s %s tag %ld look %s skeleton %d hud1 %d: %02x%02x%02x%02x", kind, h3_cache_tag_name(cache, mode_tag),
			mode_tag, look ? look : "-", skeleton != NULL, (int)h3_hud1_enabled(), key[0], key[1], key[2], key[3]);
}

/* the reads proven this make (a read's memo's notes read again once) */
static struct
{
	long count;
	struct
	{
		unsigned char key[16];
		boolean good, failed;
		long part_count;
		long triangles, vertices;
		unsigned int *parts;            /* H3W_READ_PART_WORDS each */
	} reads[H3W_READS_KNOWN];
	long proven, refused, pieces_taken, pieces_made;
	unsigned long taken_bytes;
} h3w_memo;

H2_ALIGN static void h3w_memo_reset(void)
{
	long k;

	if (h3w_memo.proven || h3w_memo.pieces_taken || h3w_memo.pieces_made || h3w_memo.refused)
		platform_log("h3 weapons: the level's pixel pack: %ld model reads proven (%ld not), %ld pieces taken (%lu KB), %ld made here",
			h3w_memo.proven, h3w_memo.refused, h3w_memo.pieces_taken, h3w_memo.taken_bytes / 1024, h3w_memo.pieces_made);
	for (k = 0; k < h3w_memo.count; k++)
		free(h3w_memo.reads[k].parts);
	memset(&h3w_memo, 0, sizeof(h3w_memo));
}

H2_ALIGN static long h3w_read_find(unsigned char const *key)
{
	long k;

	for (k = 0; k < h3w_memo.count; k++)
	{
		if (!memcmp(h3w_memo.reads[k].key, key, 16))
			return k;
	}
	return NONE;
}

/* (a pack read) the read of key proven: its index among the known, NONE if
the pack does not have it or its notes read other bytes now */
H2_ALIGN static long h3w_read_prove(struct h3_cache *cache, unsigned char const *key)
{
	struct h3_pixel_memo memo;
	unsigned int words[8];
	long k = h3w_read_find(key), count, part_count;
	struct h3_cache_note *notes = NULL;
	unsigned int *parts = NULL;
	unsigned long long sum;
	boolean good;

	if (k != NONE)
		return h3w_memo.reads[k].good ? k : NONE;
	if (h3w_memo.count >= H3W_READS_KNOWN || !h3_level_piece_memo_take(key, &memo) || memo.aux_size < sizeof(words))
		return NONE;
	memcpy(words, memo.aux, sizeof(words));
	count = (long)words[1];
	part_count = (long)words[5];
	good = words[0] == H3W_READ_MEMO_MAGIC && count >= 0 && part_count >= 0 && part_count <= H3_SPARTAN_MAXIMUM_PARTS &&
		memo.size == (unsigned long)part_count * H3W_READ_PART_WORDS * 4 + (unsigned long)count * sizeof(struct h3_cache_note);
	if (good)
	{
		notes = malloc((size_t)count * sizeof(*notes) + 1);
		parts = malloc((size_t)part_count * H3W_READ_PART_WORDS * 4 + 4);
		good = notes && parts && h3_level_pixel_memo_read(memo.pack_offset, (unsigned long)part_count * H3W_READ_PART_WORDS * 4, parts) &&
			h3_level_pixel_memo_read(memo.pack_offset + (unsigned long)part_count * H3W_READ_PART_WORDS * 4,
				(unsigned long)count * sizeof(*notes), notes);
	}
	if (good)
	{
		sum = h3_cache_record_sum(cache, notes, count);
		good = (unsigned long)(sum & 0xFFFFFFFFUL) == words[2] && (unsigned long)(sum >> 32) == words[3];
	}
	free(notes);
	k = h3w_memo.count++;
	memset(&h3w_memo.reads[k], 0, sizeof(h3w_memo.reads[k]));
	memcpy(h3w_memo.reads[k].key, key, 16);
	h3w_memo.reads[k].good = good;
	h3w_memo.reads[k].failed = words[4] != 0;
	h3w_memo.reads[k].part_count = part_count;
	h3w_memo.reads[k].triangles = (long)words[6];
	h3w_memo.reads[k].vertices = (long)words[7];
	h3w_memo.reads[k].parts = good ? parts : NULL;
	if (!good)
	{
		free(parts);
		h3w_memo.refused++;
		platform_log("h3 weapons: %s: the level's pixel pack's read of it is not this map's: read whole", memo.name);
		return NONE;
	}
	h3w_memo.proven++;
	return k;
}

/* (a pack written) a whole read just done under the recording: noted */
H2_ALIGN static void h3w_read_note(struct h3_cache *cache, unsigned char const *key, char const *name, struct h3_spartan const *sp)
{
	struct h3_cache_note *notes = NULL;
	long count = 0, p, part_count = sp ? sp->part_count : 0;
	unsigned long long sum = 0;
	unsigned int words[8];
	unsigned long meta = (unsigned long)part_count * H3W_READ_PART_WORDS * 4;
	unsigned char *bytes;
	struct h3_pixel_memo memo;

	if (!h3_cache_record_end(cache, &notes, &count, &sum))
	{
		free(notes);
		return;
	}
	bytes = malloc(meta + (unsigned long)count * sizeof(*notes) + 4);
	if (!bytes)
	{
		free(notes);
		return;
	}
	for (p = 0; p < part_count; p++)
	{
		unsigned int w[H3W_READ_PART_WORDS];

		w[0] = (unsigned int)(unsigned short)sp->parts[p].material;
		w[1] = (unsigned int)(unsigned short)sp->parts[p].slot;
		w[2] = (unsigned int)(unsigned short)sp->parts[p].choice;
		w[3] = (unsigned int)sp->parts[p].vertex_count;
		w[4] = (unsigned int)sp->parts[p].triangle_count;
		memcpy(bytes + 4 * H3W_READ_PART_WORDS * (unsigned long)p, w, sizeof(w));
	}
	if (count)
		memcpy(bytes + meta, notes, (size_t)count * sizeof(*notes));
	memset(&memo, 0, sizeof(memo));
	snprintf(memo.name, sizeof(memo.name), "%s", name ? name : "");
	memo.size = meta + (unsigned long)count * sizeof(*notes);
	words[0] = H3W_READ_MEMO_MAGIC;
	words[1] = (unsigned int)count;
	words[2] = (unsigned int)(sum & 0xFFFFFFFFUL);
	words[3] = (unsigned int)(sum >> 32);
	words[4] = sp == NULL;
	words[5] = (unsigned int)part_count;
	words[6] = sp ? (unsigned int)sp->triangles : 0;
	words[7] = sp ? (unsigned int)sp->vertices : 0;
	memo.aux_size = sizeof(words);
	memcpy(memo.aux, words, sizeof(words));
	h3_level_piece_memo_note(key, &memo, bytes);
	free(bytes);
	free(notes);
}

/* (a pack read) a model read without its meshes given the parts the proven
read had (no vertices or triangles: their counts) */
H2_ALIGN static void h3w_read_parts(struct h3_spartan *sp, long known)
{
	long p, count = h3w_memo.reads[known].part_count;

	for (p = 0; p < count && p < H3_SPARTAN_MAXIMUM_PARTS; p++)
	{
		unsigned int const *w = h3w_memo.reads[known].parts + H3W_READ_PART_WORDS * p;

		memset(&sp->parts[p], 0, sizeof(sp->parts[p]));
		sp->parts[p].material = (short)w[0];
		sp->parts[p].slot = (short)w[1];
		sp->parts[p].choice = (short)w[2];
		sp->parts[p].vertex_count = (long)w[3];
		sp->parts[p].triangle_count = (long)w[4];
	}
	sp->part_count = (short)p;
	sp->triangles = h3w_memo.reads[known].triangles;
	sp->vertices = h3w_memo.reads[known].vertices;
}

/* a model read for the sandbox: from the pack, without its meshes, when the
pack proves the read (*known its index, else NONE); else whole - noted by
a run that writes the pack. NULL (and why) if it cannot be */
H2_ALIGN static struct h3_spartan *h3w_memo_model_read(struct h3_cache *cache, long mode_tag, char const *look,
	struct h3_spartan_skeleton const *skeleton, unsigned char const *key, long *known, char *why, long why_size)
{
	int mode = h3_level_piece_memo_mode();
	struct h3_spartan *sp = NULL;
	boolean recording;

	*known = NONE;
	if (mode == 1 && (*known = h3w_read_prove(cache, key)) != NONE)
	{
		if (h3w_memo.reads[*known].failed)
		{
			snprintf(why, (size_t)why_size, "as the level's pixel pack's whole read found");
			return NULL;
		}
		h3_spartan_geometry_deferred(TRUE);
		sp = skeleton ? h3_spartan_read_from(cache, skeleton, look, why, why_size) : h3_model_read(cache, mode_tag, look, NULL, why, why_size);
		h3_spartan_geometry_deferred(FALSE);
		if (sp && sp->geometry_deferred)
		{
			h3w_read_parts(sp, *known);
			return sp;
		}
		if (sp)
			h3_spartan_free(sp);
		*known = NONE;
		why[0] = 0;
	}
	recording = mode == 2 && h3_cache_record_begin(cache);
	sp = skeleton ? h3_spartan_read_from(cache, skeleton, look, why, why_size) : h3_model_read(cache, mode_tag, look, NULL, why, why_size);
	if (recording)
		h3w_read_note(cache, key, h3_cache_tag_name(cache, mode_tag), sp);
	return sp;
}

/* a piece's key: its read's, and what its making takes beside the model */
H2_ALIGN static void h3w_piece_key(unsigned char *key, unsigned char const *read_key, char const *kind, short const *node_map,
	long node_count, short const *shaders, long material_count, float const *offset, long slot, long choice)
{
	struct h3w_memo_hash h;
	long k;

	h.a = 14695981039346656037ULL;
	h.b = 0x84222325CBF29CE4ULL;
	h3w_memo_string(&h, "h3 model piece");
	h3w_memo_number(&h, H3W_PIECE_MEMO_VERSION);
	h3w_memo_bytes(&h, read_key, 16);
	h3w_memo_string(&h, kind);
	h3w_memo_number(&h, node_count);
	for (k = 0; k < node_count; k++)
		h3w_memo_number(&h, node_map[k]);
	h3w_memo_number(&h, material_count);
	for (k = 0; k < material_count; k++)
		h3w_memo_number(&h, shaders[k] == NONE);
	h3w_memo_number(&h, offset != NULL);
	if (offset)
		h3w_memo_bytes(&h, offset, 3 * sizeof(float));
	h3w_memo_number(&h, slot);
	h3w_memo_number(&h, choice);
	h3w_memo_key(&h, key);
	/* (debug: HALO_H3_MEMO_KEY_LOG=1, what a piece's key is made of - to find why two builds' keys differ) */
	if (getenv("HALO_H3_MEMO_KEY_LOG") && atoi(getenv("HALO_H3_MEMO_KEY_LOG")))
	{
		char line[1024];
		int used = snprintf(line, sizeof(line), "%s read %02x%02x%02x%02x key %02x%02x%02x%02x nodes %ld:", kind, read_key[0], read_key[1],
			read_key[2], read_key[3], key[0], key[1], key[2], key[3], node_count);

		for (k = 0; k < node_count && used < 700; k++)
			used += snprintf(line + used, sizeof(line) - (size_t)used, " %d", (int)node_map[k]);
		used += snprintf(line + used, sizeof(line) - (size_t)used, " | materials %ld:", material_count);
		for (k = 0; k < material_count && used < 900; k++)
			used += snprintf(line + used, sizeof(line) - (size_t)used, "%c", shaders[k] == NONE ? 'N' : 's');
		if (offset)
			snprintf(line + used, sizeof(line) - (size_t)used, " | offset %08x %08x %08x slot %ld choice %ld", *(unsigned int const *)&offset[0],
				*(unsigned int const *)&offset[1], *(unsigned int const *)&offset[2], slot, choice);
		else
			snprintf(line + used, sizeof(line) - (size_t)used, " | slot %ld choice %ld", slot, choice);
		platform_log("h3 weapons: piece key: %s", line);
	}
}

/* a section added to m (h2w_model_add_section) - and, for a pack being
written (key not NULL), its parts noted as a piece */
H2_ALIGN static void h3w_piece_add(struct h2w_model *m, struct h2w_section const *s, short const *shaders, long material_count,
	short const *node_map, long node_map_count, unsigned char const *key, char const *name)
{
	struct model_made *model = &m->made;
	long before = model->part_count, p, n, words, payload = 0, q = 0;
	float extent[6], radius = model->radius;
	unsigned int *header;
	unsigned char *bytes;
	struct h3_pixel_memo memo;
	int k;

	if (!key)
	{
		h2w_model_add_section(m, s, shaders, material_count, node_map, node_map_count);
		return;
	}
	/* (its own bounds and radius made from nothing: the model's are those
	and the piece's, as one add would leave them) */
	memcpy(extent, model->extent, sizeof(extent));
	model->extent[0] = model->extent[2] = model->extent[4] = 1e30f;
	model->extent[1] = model->extent[3] = model->extent[5] = -1e30f;
	model->radius = 0.0f;
	h2w_model_add_section(m, s, shaders, material_count, node_map, node_map_count);
	words = H3W_PIECE_HEADER_WORDS + H3W_PIECE_PART_WORDS * (model->part_count - before);
	for (p = before; p < model->part_count; p++)
		payload += (long)(36 * (unsigned long)model->parts[p].vertex_count + model->parts[p].strip_bytes);
	header = malloc((unsigned long)words * 4 + (unsigned long)payload + 4);
	if (header)
	{
		bytes = (unsigned char *)(header + words);
		header[0] = (unsigned int)(model->part_count - before);
		memcpy(&header[1], model->extent, sizeof(model->extent));
		memcpy(&header[7], &model->radius, sizeof(float));
		payload = 0;
		for (p = before; p < model->part_count; p++)
		{
			struct model_part_made *part = &model->parts[p];
			unsigned int *w = header + H3W_PIECE_HEADER_WORDS + H3W_PIECE_PART_WORDS * (p - before);
			unsigned long made = 36 * (unsigned long)part->vertex_count;
			float largest = 0.0f;

			for (n = 0; n < part->vertex_count; n++)
			{
				float u = fabsf(readf(part->vertices + 32 * n + 24)), v = fabsf(readf(part->vertices + 32 * n + 28));

				largest = u > largest ? u : largest;
				largest = v > largest ? v : largest;
			}
			/* (its material: the section's next part that h2w_model_add_section
			makes one of - one with a shader and a triangle -, in order) */
			for (; q < s->part_count; q++)
			{
				short material = s->parts[q].material;

				if (material >= 0 && material < material_count && shaders[material] != NONE && shaders[material] == part->shader &&
					s->parts[q].count - s->parts[q].count % 3 >= 3)
				{
					break;
				}
			}
			w[0] = q < s->part_count ? (unsigned int)(unsigned short)s->parts[q++].material : 0xFFFFUL;
			w[1] = (unsigned int)part->vertex_count;
			w[2] = (unsigned int)part->triangle_count;
			w[3] = (unsigned int)part->strip_bytes;
			memcpy(&w[4], part->centroid, sizeof(part->centroid));
			memcpy(&w[7], &largest, sizeof(float));
			w[8] = (unsigned int)payload;
			w[9] = 0;
			if (made)
				memcpy(bytes + payload, part->vertices, made);
			if (part->strip_bytes)
				memcpy(bytes + payload + made, part->strip, part->strip_bytes);
			payload += (long)(made + part->strip_bytes);
			part->memo = MODEL_PART_MEMO_NOTED;
			memcpy(part->memo_key, key, sizeof(part->memo_key));
			part->memo_sum = model_part_sum(part, made);
		}
		memset(&memo, 0, sizeof(memo));
		snprintf(memo.name, sizeof(memo.name), "%s", name ? name : "");
		memo.size = (unsigned long)words * 4 + (unsigned long)payload;
		memo.aux_size = 12;
		{
			unsigned int aux[3] = { H3W_PIECE_MEMO_MAGIC, (unsigned int)words * 4, header[0] };

			memcpy(memo.aux, aux, sizeof(aux));
		}
		h3_level_piece_memo_note(key, &memo, header);
		free(header);
	}
	/* (the model's: its own and the piece's) */
	for (k = 0; k < 3; k++)
	{
		model->extent[2 * k] = extent[2 * k] < model->extent[2 * k] ? extent[2 * k] : model->extent[2 * k];
		model->extent[2 * k + 1] = extent[2 * k + 1] > model->extent[2 * k + 1] ? extent[2 * k + 1] : model->extent[2 * k + 1];
	}
	model->radius = radius > model->radius ? radius : model->radius;
}

/* (a pack read) the piece of key added to m from the pack, its parts' bytes
left there: FALSE if the pack does not have it */
H2_ALIGN static boolean h3w_piece_take(struct h2w_model *m, unsigned char const *key, short const *shaders, long material_count)
{
	struct model_made *model = &m->made;
	struct h3_pixel_memo memo;
	unsigned int aux[3], *header;
	long count, p, words;
	struct model_part_made *grown;
	float extent[6], radius;
	int k;

	if (!h3_level_piece_memo_take(key, &memo) || memo.aux_size < sizeof(aux))
		return FALSE;
	memcpy(aux, memo.aux, sizeof(aux));
	count = (long)aux[2];
	words = H3W_PIECE_HEADER_WORDS + H3W_PIECE_PART_WORDS * count;
	if (aux[0] != H3W_PIECE_MEMO_MAGIC || count < 0 || aux[1] != (unsigned long)words * 4 || memo.size < aux[1])
		return FALSE;
	header = malloc(aux[1] + 4);
	grown = header ? realloc(model->parts, (size_t)(model->part_count + count + 1) * sizeof(*grown)) : NULL;
	if (!header || !grown || !h3_level_pixel_memo_read(memo.pack_offset, aux[1], header) || header[0] != (unsigned long)count)
	{
		if (grown)
			model->parts = grown;
		free(header);
		return FALSE;
	}
	model->parts = grown;
	for (p = 0; p < count; p++)
	{
		unsigned int const *w = header + H3W_PIECE_HEADER_WORDS + H3W_PIECE_PART_WORDS * p;
		long material = (long)(short)(unsigned short)w[0];

		if (material < 0 || material >= material_count || shaders[material] == NONE)
		{
			free(header);
			return FALSE;
		}
	}
	for (p = 0; p < count; p++)
	{
		unsigned int const *w = header + H3W_PIECE_HEADER_WORDS + H3W_PIECE_PART_WORDS * p;
		struct model_part_made *part = &model->parts[model->part_count + p];

		memset(part, 0, sizeof(*part));
		part->shader = shaders[(short)(unsigned short)w[0]];
		part->vertex_count = (long)w[1];
		part->triangle_count = (long)w[2];
		part->strip_bytes = w[3];
		part->vertex_bytes = 32 * w[1];
		memcpy(part->centroid, &w[4], sizeof(part->centroid));
		memcpy(&part->memo_largest, &w[7], sizeof(float));
		part->memo = MODEL_PART_MEMO_TAKEN;
		memcpy(part->memo_key, key, sizeof(part->memo_key));
		part->memo_offset = memo.pack_offset + aux[1] + w[8];
		h3w_memo.taken_bytes += 36 * w[1] + w[3];
	}
	memcpy(extent, &header[1], sizeof(extent));
	memcpy(&radius, &header[7], sizeof(float));
	for (k = 0; k < 3; k++)
	{
		model->extent[2 * k] = extent[2 * k] < model->extent[2 * k] ? extent[2 * k] : model->extent[2 * k];
		model->extent[2 * k + 1] = extent[2 * k + 1] > model->extent[2 * k + 1] ? extent[2 * k + 1] : model->extent[2 * k + 1];
	}
	model->radius = radius > model->radius ? radius : model->radius;
	model->part_count += count;
	free(header);
	h3w_memo.pieces_taken++;
	return TRUE;
}

/* (h3_characters.c) look: the permutations wanted of its regions
("region=permutation,...", h3_model_read's; NULL: each region's base);
node_limit: the most nodes m may hold after it (0: no limit) - a model of
more has its leaves let go, the fingers and toes first, their vertices
their nearest kept ancestor's */
H2_ALIGN static boolean h3w_model_add_look(struct build *build, struct h2w_model *m, struct h3_cache *cache, long mode_tag, char const *skip,
	float const *offset, char const *look, long node_limit);

H2_ALIGN static boolean h3w_model_add(struct build *build, struct h2w_model *m, struct h3_cache *cache, long mode_tag, char const *skip,
	float const *offset)
{
	return h3w_model_add_look(build, m, cache, mode_tag, skip, offset, NULL, 0);
}

H2_ALIGN static boolean h3w_model_add_look(struct build *build, struct h2w_model *m, struct h3_cache *cache, long mode_tag, char const *skip,
	float const *offset, char const *look, long node_limit)
{
	struct h3_cache_tag t;
	struct h3_spartan *sp, *whole = NULL, *meshes;
	char why[H3_SPARTAN_WHY_SIZE];
	long node_count = 0, i, p, vertices = 0, indices = 0, parts_before = m->made.part_count, known = NONE;
	unsigned long nodes = 0;
	short node_map[H3_SPARTAN_MAXIMUM_NODES];
	short *shaders;
	struct h2w_section s;
	unsigned char read_key[16], piece_key[16];
	int memo = h3_level_piece_memo_mode();

	(void)known;
	if (mode_tag == NONE || !h3_cache_tag_get(cache, mode_tag, &t) || t.group_tag != 'mode' ||
		!h3_cache_block(cache, t.address + H3W_MODE_NODES, H3W_MODE_NODE_SIZE, &node_count, &nodes) || node_count < 1 ||
		node_count > H3_SPARTAN_MAXIMUM_NODES)
	{
		return FALSE;
	}
	why[0] = 0;
	/* (its read from the level's pixel pack when the pack proves it: the
	meshes not read - its parts' bytes are the pack's pieces) */
	if (memo)
		h3w_read_key(read_key, "look", cache, mode_tag, look, NULL);
	sp = look ? NULL : h3w_model_kept_find(cache, mode_tag);
	if (!sp)
		sp = memo ? h3w_memo_model_read(cache, mode_tag, look, NULL, read_key, &known, why, sizeof(why)) :
			h3_model_read(cache, mode_tag, look, NULL, why, sizeof(why));
	if (!sp)
	{
		platform_log("h3 weapons: %s: not read: %s", h3_cache_tag_name(cache, mode_tag), why);
		return FALSE;
	}
	h3w_model_nodes_add(m, cache, mode_tag, t.address, nodes, node_count, offset, node_limit, node_map);
	/* its parts as one section: every part's vertices and triangles, a
	section part a model part, its material the build's shader */
	memset(&s, 0, sizeof(s));
	shaders = malloc(((unsigned long)sp->material_count + 1) * sizeof(short));
	for (p = 0; p < sp->part_count; p++)
	{
		vertices += sp->parts[p].vertex_count;
		indices += sp->parts[p].triangle_count * 3;
	}
	/* (a model read without its meshes: the section made only if the pack
	does not have its piece, below) */
	if (!sp->geometry_deferred)
		h3w_section_alloc(&s, vertices, indices, sp->part_count);
	if (!shaders || (!sp->geometry_deferred && !h3w_section_allocated(&s)) || vertices > 0xFFFF)
	{
		free(shaders);
		h2w_section_free(&s);
		h3w_model_done(cache, mode_tag, sp);
		return FALSE;
	}
	for (i = 0; i < sp->material_count; i++)
	{
		shaders[i] = skip && skip[0] && strstr(skip, sp->materials[i].name) ? NONE : h3w_shader(build, sp, (short)i);
		/* (a counter's digits: the weapon's rounds'; none made: not drawn - a
		still digit would lie) */
		if (sp->materials[i].digit)
			shaders[i] = h3w_digit_shader(build, sp, sp->materials[i].digit - 1);
		/* (the compass - its eight images' shaders, the facing's picked as it is drawn) */
		if (sp->materials[i].illum_only && !strcmp(sp->materials[i].name, "compass") && sp->compass_bitmaps[0] != NONE)
		{
			short first = h3w_compass_shader(build, sp);

			if (first != NONE)
				shaders[i] = first;
		}
	}
	if (memo)
		h3w_piece_key(piece_key, read_key, "look", node_map, node_count, shaders, sp->material_count, offset, 0, 0);
	/* (a model read without its meshes: its piece the pack's, else the
	model read whole for them) */
	meshes = sp;
	if (sp->geometry_deferred)
	{
		if (h3w_piece_take(m, piece_key, shaders, sp->material_count))
		{
			free(shaders);
			h2w_section_free(&s);
			h3w_model_done(cache, mode_tag, sp);
			return m->made.part_count > parts_before;
		}
		h3w_memo.pieces_made++;
		whole = h3_model_read(cache, mode_tag, look, NULL, why, sizeof(why));
		if (whole)
			h3w_section_alloc(&s, vertices, indices, sp->part_count);
		if (!whole || whole->part_count != sp->part_count || !h3w_section_allocated(&s))
		{
			platform_log("h3 weapons: %s: not read whole after the level's pixel pack: %s", h3_cache_tag_name(cache, mode_tag), why);
			if (whole)
				h3_spartan_free(whole);
			free(shaders);
			h2w_section_free(&s);
			h3w_model_done(cache, mode_tag, sp);
			return FALSE;
		}
		meshes = whole;
	}
	for (p = 0; p < meshes->part_count; p++)
	{
		struct h3_spartan_part const *part = &meshes->parts[p];
		long v, k;

		s.parts[s.part_count].material = part->material;
		s.parts[s.part_count].first = s.index_count;
		s.parts[s.part_count].count = part->triangle_count * 3;
		s.part_count++;
		for (v = 0; v < part->vertex_count; v++)
		{
			struct h3_spartan_vertex const *in = &part->vertices[v];
			long o = s.vertex_count + v;
			int w0 = (int)(in->weight * 255.0f + 0.5f);

			if (w0 < 0)
				w0 = 0;
			if (w0 > 255)
				w0 = 255;
			if (in->nodes[0] == in->nodes[1])
				w0 = 255;
			else if (w0 < 1)
				w0 = 1;
			memcpy(s.positions + 3 * o, in->position, sizeof(in->position));
			if (offset)
			{
				s.positions[3 * o] += offset[0];
				s.positions[3 * o + 1] += offset[1];
				s.positions[3 * o + 2] += offset[2];
			}
			memcpy(s.coordinates + 2 * o, in->uv, sizeof(in->uv));
			s.packed[3 * o] = pack_vector(in->normal);
			s.packed[3 * o + 1] = pack_vector(in->binormal);
			s.packed[3 * o + 2] = pack_vector(in->tangent);
			s.nodes[4 * o] = in->nodes[0];
			s.nodes[4 * o + 1] = in->nodes[1];
			s.nodes[4 * o + 2] = s.nodes[4 * o + 3] = 0;
			s.weights[4 * o] = (unsigned char)w0;
			s.weights[4 * o + 1] = (unsigned char)(255 - w0);
			s.weights[4 * o + 2] = s.weights[4 * o + 3] = 0;
		}
		for (k = 0; k < part->triangle_count * 3; k++)
			s.indices[s.index_count + k] = (unsigned short)(part->triangles[k] + s.vertex_count);
		s.index_count += part->triangle_count * 3;
		s.vertex_count += part->vertex_count;
	}
	if (whole)
		h3_spartan_free(whole);
	h3w_piece_add(m, &s, shaders, sp->material_count, node_map, node_count, memo == 2 ? piece_key : NULL, h3_cache_tag_name(cache, mode_tag));
	if (getenv("HALO_H2_DEBUG"))
		platform_log("h3 weapons: %s: %ld nodes, %ld markers, %ld parts, %ld triangles, %d materials, %d bitmaps -> %ld parts made",
			h3_cache_tag_name(cache, mode_tag), node_count, m->marker_count, (long)sp->part_count, sp->triangles, (int)sp->material_count,
			(int)sp->bitmap_count, m->made.part_count - parts_before);
	free(shaders);
	h2w_section_free(&s);
	h3w_model_done(cache, mode_tag, sp);
	return m->made.part_count > parts_before;
}

/* ---------- private code: the first-person graph */

/* an animation's data (the source's) decoded into samples (h2w_codec_read:
Halo 3's codec blocks are Halo 2's) */
H2_ALIGN static boolean h3w_animation_decode(struct h2_graph_source const *source, unsigned long entry, long node_count, short frames,
	struct h2w_samples *s)
{
	struct h2_animation_data d;
	unsigned long size;
	unsigned char const *flags;

	memset(s, 0, sizeof(*s));
	if (!source->animation_data(source->context, entry, &d) || !d.bytes)
		return FALSE;
	size = d.static_size + d.animated_size + d.static_flags + d.animated_flags + d.movement;
	s->frames = frames;
	if (frames < 1 || frames > 2048 || node_count > H2W_MAXIMUM_GRAPH_NODES || (d.static_flags % 3) || (d.animated_flags % 3) ||
		d.static_size > size || d.static_size + d.animated_size + d.static_flags + d.animated_flags > size)
	{
		return FALSE;
	}
	flags = d.bytes + d.static_size + d.animated_size;
	if (d.static_size && d.static_flags && !h2w_codec_read(d.bytes, size, 0, flags, (long)d.static_flags / 3, FALSE, s))
	{
		h2w_samples_free(s);
		return FALSE;
	}
	if (d.animated_flags && !h2w_codec_read(d.bytes, size, d.static_size, flags + d.static_flags, (long)d.animated_flags / 3, TRUE, s))
	{
		h2w_samples_free(s);
		return FALSE;
	}
	return TRUE;
}

/* the weapon's first-person graph (its jmad, through the source) made this
engine's, as h2w_graph_make makes a Halo 2 one: the graph's nodes those the
model has and their parents (the camera's control left out), each
"first_person:[dual:]<state>[:var<n>]" animation in its slot
(h2w_first_person_states), the variants chained, pitch_and_turn's blend
screen kept. No sounds yet (Halo 3's are not read yet) */
H2_ALIGN static struct h2w_graph *h3w_graph_make(struct h2_graph_source const *source, long jmad, struct h2w_model const *model)
{
	struct h2_graph_layout const *layout = source->layout;
	struct h2w_graph *graph;
	unsigned long group_tag, address, nodes, animations, screens = 0;
	long node_count, animation_count, screen_count = 0, i, k;
	/* (by node: 1 its rotation, 2 its translation, 4 its scale) */
	unsigned char ammunition_nodes[2][H2W_MAXIMUM_GRAPH_NODES];
	boolean ammunition_still = !getenv("HALO_H3_AMMUNITION_STILL") || atoi(getenv("HALO_H3_AMMUNITION_STILL"));
	boolean ammunition_on = !getenv("HALO_H3_AMMUNITION_ANIMATION") || atoi(getenv("HALO_H3_AMMUNITION_ANIMATION"));

	if (!(source->tag_get)(source->context, jmad, &group_tag, &address) || group_tag != 'jmad' ||
		!source->block(source->context, address + layout->nodes, layout->node_size, &node_count, &nodes) ||
		!source->block(source->context, address + layout->animations, layout->animation_size, &animation_count, &animations) ||
		node_count < 1 || node_count > H2W_MAXIMUM_GRAPH_NODES || !(graph = calloc(1, sizeof(*graph))))
	{
		return NULL;
	}
	source->block(source->context, address + layout->blend_screens, layout->blend_screen_size, &screen_count, &screens);
	/* the graph's nodes: the jmad's the model has, and their parents */
	{
		struct h2w_graph_node all[H2W_MAXIMUM_GRAPH_NODES];
		boolean keep[H2W_MAXIMUM_GRAPH_NODES];
		short map[H2W_MAXIMUM_GRAPH_NODES];

		for (i = 0; i < node_count; i++)
		{
			unsigned char const *c = source->at(source->context, nodes + layout->node_size * (unsigned long)i, layout->node_size);
			char text[64];

			memset(&all[i], 0, sizeof(all[i]));
			all[i].parent = NONE;
			keep[i] = FALSE;
			if (!c)
				continue;
			source->string(source->context, read32(c), text, sizeof(text));
			{
				char *p;

				for (p = text; *p; p++)
				{
					if (*p == '_')
						*p = ' ';
				}
			}
			snprintf(all[i].name, sizeof(all[i].name), "%s", text);
			all[i].parent = read16(c + 8);
			keep[i] = h2w_model_node(model, all[i].name) != NONE;
			/* (the first-person camera's node kept too - the view of the
			arms and weapon is from it, first_person_weapons.c's
			halo2_first_person_offset; it is no model node, so it lies past
			the model's. OFF by default: HALO_H3_FP_CAMERA_CONTROL=1 keeps it -
			in the idle pose it is the identity (Sandtrap), so it moves
			nothing there; untested in melee/reload) */
			if (!strcmp(all[i].name, "camera control") &&
				getenv("HALO_H3_FP_CAMERA_CONTROL") && atoi(getenv("HALO_H3_FP_CAMERA_CONTROL")))
				keep[i] = TRUE;
		}
		for (i = node_count - 1; i >= 0; i--)
		{
			if (keep[i] && all[i].parent >= 0 && all[i].parent < node_count)
				keep[all[i].parent] = TRUE;
		}
		/* (the camera's node only where it comes after every kept node: the
		model's nodes keep their indices) */
		for (i = 0; i < node_count; i++)
		{
			if (keep[i] && !strcmp(all[i].name, "camera control"))
			{
				for (k = i + 1; k < node_count; k++)
				{
					if (keep[k])
					{
						keep[i] = FALSE;
						break;
					}
				}
			}
		}
		for (i = 0; i < node_count; i++)
		{
			map[i] = NONE;
			if (!keep[i])
				continue;
			map[i] = (short)graph->node_count;
			graph->nodes[graph->node_count] = all[i];
			graph->nodes[graph->node_count].source = (short)i;
			graph->nodes[graph->node_count].parent = all[i].parent >= 0 && all[i].parent < node_count ? map[all[i].parent] : NONE;
			graph->node_count++;
		}
		for (i = 0; i < graph->node_count; i++)
		{
			graph->nodes[i].child = graph->nodes[i].sibling = NONE;
			for (k = 0; k < graph->node_count && graph->nodes[i].child == NONE; k++)
			{
				if (graph->nodes[k].parent == i)
					graph->nodes[i].child = (short)k;
			}
			for (k = i + 1; k < graph->node_count; k++)
			{
				if (graph->nodes[k].parent == graph->nodes[i].parent)
				{
					graph->nodes[i].sibling = (short)k;
					break;
				}
			}
			/* (the model's node of the same index must be this one: this
			engine's node matrices are one array for both) */
			if ((i >= model->node_count || strcmp(model->nodes[i].name, graph->nodes[i].name)) && strcmp(graph->nodes[i].name, "camera control"))
				platform_log("h3 weapons: graph node %ld %s is model node %s: the first-person model's order differs", i, graph->nodes[i].name,
					i < model->node_count ? model->nodes[i].name : "-");
		}
		graph->source_count = node_count;
	}
	for (k = 0; k < H2W_FIRST_PERSON_SLOTS; k++)
		graph->slots[0][k] = graph->slots[1][k] = NONE;
	/* the nodes each set's ammunition animation moves (the needler's needles): a replacement in Halo 3 as in Halo 2,
	made an overlay on the model's own pose of them, so the base animations leave them there (h2w_graph_make) - in what it
	holds alone: it moves and scales a needle, and the needle's turn stays the base animations'.
	HALO_H3_AMMUNITION_STILL=0: they leave the turn too, as before */
	memset(ammunition_nodes, 0, sizeof(ammunition_nodes));
	for (i = 0; i < animation_count && ammunition_on; i++)
	{
		unsigned long entry = animations + layout->animation_size * (unsigned long)i;
		unsigned char const *e = source->at(source->context, entry, layout->animation_size);
		char name[64];
		struct h2w_samples s;
		short frames;
		long n;
		int set;

		if (!e || e[layout->a_type] != 2)
			continue;
		frames = read16(e + layout->a_frames);
		source->string(source->context, read32(e), name, sizeof(name));
		if (!strcmp(name, "first_person:ammunition"))
			set = 0;
		else if (!strcmp(name, "first_person:dual:ammunition"))
			set = 1;
		else
			continue;
		if (!h3w_animation_decode(source, entry, node_count, frames, &s))
			continue;
		for (n = 0; n < graph->node_count; n++)
		{
			short from = graph->nodes[n].source;

			if (!(s.rotation[from] && s.rotation_animated[from]) && !(s.translation[from] && s.translation_animated[from]) &&
				!(s.scale[from] && s.scale_animated[from]))
				continue;
			ammunition_nodes[set][n] = !ammunition_still ? 7 : (unsigned char)((s.rotation[from] ? 1 : 0) | (s.translation[from] ? 2 : 0) |
				(s.scale[from] ? 4 : 0));
			if (getenv("HALO_H2_DEBUG") && n < graph->node_count)
				fprintf(stderr, "h3 weapons: ammunition: %s: rotation %s, translation %s, scale %s\n", graph->nodes[n].name,
					!s.rotation[from] ? "none" : s.rotation_animated[from] ? "moves" : "still",
					!s.translation[from] ? "none" : s.translation_animated[from] ? "moves" : "still",
					!s.scale[from] ? "none" : s.scale_animated[from] ? "moves" : "still");
		}
		h2w_samples_free(&s);
	}
	for (i = 0; i < animation_count && graph->animation_count < H2W_MAXIMUM_ANIMATIONS; i++)
	{
		unsigned long entry = animations + layout->animation_size * (unsigned long)i;
		unsigned char const *e = source->at(source->context, entry, layout->animation_size);
		char name[64], state[64];
		char const *colon;
		short slot = NONE, type, frames;
		struct h2w_samples s;
		struct h2w_animation *a;
		short set = 0;

		if (!e)
			continue;
		source->string(source->context, read32(e), name, sizeof(name));
		type = e[layout->a_type];
		frames = read16(e + layout->a_frames);
		if (getenv("HALO_H2_DEBUG") && atoi(getenv("HALO_H2_DEBUG")) >= 3)
			fprintf(stderr, "h3 weapons: all %s %ld '%s' type %d frames %d\n", source->tag_name(source->context, jmad), i, name, (int)type, (int)frames);
		if (strncmp(name, "first_person:", 13) || type < 0 || type > 2)
			continue;
		if (!strncmp(name + 13, "dual:", 5))
			set = 1;
		snprintf(state, sizeof(state), "%s", name + 13 + 5 * set);
		if ((colon = strchr(state, ':')) != NULL)
			state[colon - state] = 0;
		for (k = 0; k < (long)(sizeof(h2w_first_person_states) / sizeof(h2w_first_person_states[0])); k++)
		{
			if (!strcmp(state, h2w_first_person_states[k].state))
			{
				slot = h2w_first_person_states[k].slot;
				break;
			}
		}
		if (slot == NONE)
			continue;
		/* (this engine's kind: an overlay's slots are overlays; a replacement - the ammunition alone - made one, below) */
		if (type == 2 && (slot != 17 || !ammunition_on))
			continue;
		if (type != 2 && (slot == 3 || slot == 4 || slot == 15 || slot == 17 || slot == H2W_PITCH_AND_TURN_SLOT) != (type == 1))
			continue;
		if (slot == H2W_PITCH_AND_TURN_SLOT)
		{
			int screen = (signed char)e[layout->a_screen];
			unsigned char const *b;

			if (screen < 0 || screen >= screen_count ||
				!(b = source->at(source->context, screens + layout->blend_screen_size * (unsigned long)screen, layout->blend_screen_size)) ||
				read16(b + 12) != 1 || read16(b + 14) != 1 || read16(b + 24) != 1 || read16(b + 26) != 1 || frames != 9)
			{
				continue;
			}
			graph->pitch_and_turn_screen[set][0] = readf(b + 4);
			graph->pitch_and_turn_screen[set][1] = readf(b + 8);
			graph->pitch_and_turn_screen[set][2] = readf(b + 16);
			graph->pitch_and_turn_screen[set][3] = readf(b + 20);
			/* (b is good no longer after the next read) */
			e = source->at(source->context, entry, layout->animation_size);
			if (!e)
				continue;
		}
		if (!h3w_animation_decode(source, entry, node_count, frames, &s))
		{
			if (getenv("HALO_H2_DEBUG"))
				fprintf(stderr, "h3 weapons: animation %s not decoded\n", name);
			continue;
		}
		/* (the samples of the graph's nodes, in its order) */
		{
			struct h2w_samples kept;
			long n;

			memset(&kept, 0, sizeof(kept));
			kept.frames = s.frames;
			for (n = 0; n < graph->node_count; n++)
			{
				short from = graph->nodes[n].source;

				kept.rotation[n] = s.rotation[from], s.rotation[from] = NULL;
				kept.translation[n] = s.translation[from], s.translation[from] = NULL;
				kept.scale[n] = s.scale[from], s.scale[from] = NULL;
				kept.rotation_animated[n] = s.rotation_animated[from];
				kept.translation_animated[n] = s.translation_animated[from];
				kept.scale_animated[n] = s.scale_animated[from];
			}
			h2w_samples_free(&s);
			s = kept;
		}
		if (type == 2)
		{
			long n;

			for (n = 0; n < graph->node_count && ammunition_still; n++)
			{
				if (!ammunition_nodes[set][n])
					continue;
				s.rotation_animated[n] = s.rotation[n] != NULL;
				s.translation_animated[n] = s.translation[n] != NULL;
				s.scale_animated[n] = s.scale[n] != NULL;
			}
			/* (its own frames, one for each round loaded) */
			if (!h2w_replacement_to_overlay(&s, graph, model, (short)(frames > 256 ? 255 : frames - 1)))
			{
				h2w_samples_free(&s);
				continue;
			}
			platform_log("h3 weapons: %s: %s made, %d frames", source->tag_name(source->context, jmad), name, (int)frames);
			type = 1;
		}
		else if (type == 0)
		{
			long n;

			for (n = 0; n < graph->node_count; n++)
			{
				if (ammunition_nodes[set][n] & 1)
				{
					free(s.rotation[n]);
					s.rotation[n] = NULL;
					s.rotation_animated[n] = FALSE;
				}
				if (ammunition_nodes[set][n] & 2)
				{
					free(s.translation[n]);
					s.translation[n] = NULL;
					s.translation_animated[n] = FALSE;
				}
				if (ammunition_nodes[set][n] & 4)
				{
					free(s.scale[n]);
					s.scale[n] = NULL;
					s.scale_animated[n] = FALSE;
				}
			}
		}
		a = &graph->animations[graph->animation_count];
		if (!h2w_animation_make(graph, model, &s, type == 1 ? _animation_overlay : _animation_base, name, a))
		{
			h2w_samples_free(&s);
			continue;
		}
		h2w_samples_free(&s);
		a->slot = slot;
		a->set = set;
		a->sound = a->graph_sound = NONE;
		a->second_key_frame = NONE;
		/* its key frames (frame events: type 0 the primary, 1 the secondary -
		a melee's strike, a reload's magazine) */
		{
			long event_count = 0, ev;
			unsigned long events = 0;

			e = source->at(source->context, entry, layout->animation_size);
			if (e && source->block(source->context, entry + layout->a_events, 4, &event_count, &events))
			{
				for (ev = event_count - 1; ev >= 0; ev--)
				{
					unsigned char const *q = source->at(source->context, events + 4 * (unsigned long)ev, 4);

					if (!q)
						continue;
					if (getenv("HALO_H3_WEAPON_EVENTS"))
						platform_log("h3 weapon events: %s %s frames %d: event %ld type %d frame %d", source->tag_name(source->context, jmad),
							name, (int)frames, ev, (int)read16(q), (int)read16(q + 2));
					if (read16(q) == 0)
						a->key_frame = read16(q + 2);
					else if (read16(q) == 1)
						a->second_key_frame = read16(q + 2);
				}
				/* (a reload's: its type 4 event - the frame the retail game lets the
				weapon fire again, the reload's rest cut short: AR/BR 52 of
				58, magnum 47 of 50, carbine 63 of 69 in Xenia - held as its
				second key frame, which a reload has none of otherwise:
				h3_gameplay_reload_ticks) */
				if ((slot == 7 || slot == 8) && a->second_key_frame == NONE)
				{
					for (ev = 0; ev < event_count; ev++)
					{
						unsigned char const *q = source->at(source->context, events + 4 * (unsigned long)ev, 4);

						if (q && read16(q) == 4 && read16(q + 2) > 0 && read16(q + 2) < frames)
						{
							a->second_key_frame = read16(q + 2);
							break;
						}
					}
				}
			}
		}
		/* (a variant: the slot's list) */
		if (graph->slots[set][slot] == NONE)
			graph->slots[set][slot] = (short)graph->animation_count;
		else
		{
			short last = graph->slots[set][slot];

			while (graph->animations[last].next != NONE)
				last = graph->animations[last].next;
			graph->animations[last].next = (short)graph->animation_count;
		}
		graph->animation_count++;
	}
	/* the variants' normalized weights and parents, the slot aliases */
	for (i = 0; i < 2; i++)
	{
		for (k = 0; k < H2W_FIRST_PERSON_SLOTS; k++)
		{
			short a = graph->slots[i][k];
			long count = 0, done = 0;

			for (; a != NONE; a = graph->animations[a].next)
				count++;
			for (a = graph->slots[i][k]; a != NONE; a = graph->animations[a].next)
			{
				done++;
				graph->animations[a].normalized_weight = (float)done / (float)count;
				graph->animations[a].parent = graph->slots[i][k];
			}
		}
		for (k = 0; k < (long)(sizeof(h2w_slot_aliases) / sizeof(h2w_slot_aliases[0])); k++)
		{
			if (graph->slots[i][h2w_slot_aliases[k][0]] == NONE)
				graph->slots[i][h2w_slot_aliases[k][0]] = graph->slots[i][h2w_slot_aliases[k][1]];
		}
	}
	graph->dual = graph->slots[1][0] != NONE;
	if (graph->dual)
	{
		for (k = 0; k < H2W_FIRST_PERSON_SLOTS; k++)
		{
			if (graph->slots[1][k] == NONE)
			{
				graph->slots[1][k] = graph->slots[0][k];
				if (k == H2W_PITCH_AND_TURN_SLOT)
					memcpy(graph->pitch_and_turn_screen[1], graph->pitch_and_turn_screen[0], sizeof(graph->pitch_and_turn_screen[1]));
			}
		}
	}
	if (graph->slots[0][0] == NONE)
	{
		h2w_graph_free(graph);
		return NULL;
	}
	if (getenv("HALO_H2_DEBUG"))
	{
		fprintf(stderr, "h3 weapons: graph %s: %ld nodes, %ld animations:", source->tag_name(source->context, jmad), graph->node_count,
			graph->animation_count);
		for (i = 0; i < graph->animation_count; i++)
			fprintf(stderr, " %s(%d,%d frames)", graph->animations[i].name, graph->animations[i].slot, graph->animations[i].frame_count);
		fprintf(stderr, "\n");
	}
	return graph;
}

/* ---------- private code: the weapon */

/* the name of a Halo 3 global material's parent (the globals' materials, 0x170 each: name 0, the parent's name 4);
NULL: no such material, or no parent */
H2_ALIGN static char const *h3w_material_parent(struct h3_cache *cache, char const *material)
{
	long matg = h3_cache_find_tag(cache, 'matg', NULL), count, i;
	unsigned long elements;
	struct h3_cache_tag t;

	if (matg == NONE || !h3_cache_tag_get(cache, matg, &t) || !t.address || !h3_cache_block(cache, t.address + 0x464, 0x170, &count, &elements))
		return NULL;
	for (i = 0; i < count; i++)
	{
		unsigned long at = elements + 0x170 * (unsigned long)i;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, at));

		if (name && !strcmp(name, material))
			return h3_cache_string(cache, h3_cache_read32(cache, at + 4));
	}
	return NULL;
}

/* a Halo 3 projectile's (its proj at address) material responses - what it
does where it lands, by what it lands on - and the one each of this
engine's material types gets: the block at 0x270 (0x40 each: flags 0, the
response 2, the material's name 4, the potential response 0xC and its flags
0xE, its chance 0x10, between angles 0x14 and velocities 0x1C, what scales
its effects 0x24, angular noise 0x28, velocity noise 0x2C, initial friction
0x30, maximum distance 0x34, parallel and perpendicular friction 0x38 -
Halo 2's fields less its two effects). A type's response is the one named
for the material standing for it (h2_effects.c's first name), else for its
parent, and so on up, else the projectile's "default_material" one, else
none: an impact. Halo 3's parallel friction slows the motion along the
surface and its perpendicular friction the motion into it, the other way
round from this engine's two (which are named for the surface's normal).
HALO_H3_RESPONSES=0: none read (the stand-in's kept, as before).
HALO_H3_RESPONSES_LOG=1: each one logged */
H2_ALIGN static void h3w_responses_read(struct h3_cache *cache, unsigned long address, char const *name, struct h2w_responses *out)
{
	char names[H2W_MAXIMUM_RESPONSES][48];
	long count, i;
	unsigned long block;
	short type;
	signed char fallback = H2W_RESPONSE_NONE;
	boolean log = getenv("HALO_H3_RESPONSES_LOG") != NULL;

	memset(out, 0, sizeof(*out));
	for (type = 0; type < H2W_MATERIAL_TYPES; type++)
		out->of_type[type] = H2W_RESPONSE_STAND_IN;
	if ((getenv("HALO_H3_RESPONSES") && !atoi(getenv("HALO_H3_RESPONSES"))) ||
		!h3_cache_block(cache, address + 0x270 + h3w_object_shift(cache), 0x40, &count, &block) || count < 1)
	{
		return;
	}
	for (i = 0; i < count && i < H2W_MAXIMUM_RESPONSES; i++)
	{
		unsigned long at = block + 0x40 * (unsigned long)i;
		struct h2w_response *o = &out->responses[i];
		char const *material;

		o->flags = (unsigned short)h3_cache_read16(cache, at);
		o->response = h3_cache_read16(cache, at + 2);
		material = h3_cache_string(cache, h3_cache_read32(cache, at + 4));
		snprintf(names[i], sizeof(names[i]), "%s", material ? material : "");
		o->material = (short)i;
		o->potential = h3_cache_read16(cache, at + 0xC);
		o->potential_flags = (unsigned short)h3_cache_read16(cache, at + 0xE);
		o->chance = h3_cache_readf(cache, at + 0x10);
		o->angles[0] = h3_cache_readf(cache, at + 0x14);
		o->angles[1] = h3_cache_readf(cache, at + 0x18);
		o->velocities[0] = h3_cache_readf(cache, at + 0x1C);
		o->velocities[1] = h3_cache_readf(cache, at + 0x20);
		o->scale_by = h3_cache_read16(cache, at + 0x24);
		o->angular_noise = h3_cache_readf(cache, at + 0x28);
		o->velocity_noise = h3_cache_readf(cache, at + 0x2C);
		o->initial_friction = h3_cache_readf(cache, at + 0x30);
		o->maximum_distance = h3_cache_readf(cache, at + 0x34);
		o->frictions[0] = h3_cache_readf(cache, at + 0x3C);
		o->frictions[1] = h3_cache_readf(cache, at + 0x38);
		if (!strcmp(names[i], "default_material"))
			fallback = (signed char)i;
		if (log)
			platform_log("h3 weapons: %s: on %s: response %d (flags %x), potential %d (flags %x) chance %.2f between %.1f..%.1f deg and "
				"%.1f..%.1f wu/s, noise %.1f deg %.2f wu/s, friction %.2f / %.2f %.2f, distance %.2f", name, names[i], (int)o->response,
				(unsigned)o->flags, (int)o->potential, (unsigned)o->potential_flags, o->chance, o->angles[0] * 57.29578f, o->angles[1] * 57.29578f,
				o->velocities[0], o->velocities[1], o->angular_noise * 57.29578f, o->velocity_noise, o->initial_friction, o->frictions[1],
				o->frictions[0], o->maximum_distance);
	}
	out->count = (short)i;
	if (count > H2W_MAXIMUM_RESPONSES)
		platform_log("h3 weapons: %s: %ld material responses: the first %d kept", name, count, (int)H2W_MAXIMUM_RESPONSES);
	for (type = 0; type < H2W_MATERIAL_TYPES; type++)
	{
		char const *want = h2fx_material_stand_in(type, 0);
		long depth;

		/* (a type no material name stands for keeps the stand-in's) */
		if (!want)
			continue;
		out->of_type[type] = fallback;
		/* (the material's own, else its parent's, and so on up) */
		for (depth = 0; depth < 16 && want && want[0]; depth++)
		{
			for (i = 0; i < out->count && strcmp(names[i], want); i++)
				;
			if (i < out->count)
			{
				out->of_type[type] = (signed char)i;
				break;
			}
			want = h3w_material_parent(cache, want);
		}
		if (log)
			platform_log("h3 weapons: %s: material type %d (%s): %s", name, (int)type, h2fx_material_stand_in(type, 0),
				out->of_type[type] >= 0 ? names[(long)out->of_type[type]] : "none");
	}
}

/* a Halo 3 projectile's fields (its proj at tag) */
H2_ALIGN static void h3w_projectile_read(struct h3_cache *cache, long tag, struct h2w_projectile *p)
{
	struct h3_cache_tag t;
	unsigned long a;

	memset(p, 0, sizeof(*p));
	p->tag = NONE;
	p->detonation_damage = p->attached_detonation_damage = p->super_detonation_damage = p->attached_super_detonation_damage =
		p->impact_damage = NONE;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'proj')
		return;
	a = t.address;
	/* (its tag Halo 3's index: h2w_projectile_write writes a projectile with
	one - its speeds, ranges, flags - and reads no Halo 2 map by it; its
	damage tags stay NONE - h3_weapons_damage_write writes the impact's) */
	p->tag = tag;
	p->flags = h3_cache_read32(cache, a + H3W_PROJ_FLAGS);
	p->timer_starts = h3_cache_read16(cache, a + H3W_PROJ_TIMER_STARTS);
	p->collision_radius = h3_cache_readf(cache, a + H3W_PROJ_COLLISION_RADIUS);
	p->arming_time = h3_cache_readf(cache, a + H3W_PROJ_ARMING_TIME);
	p->danger_radius = h3_cache_readf(cache, a + H3W_PROJ_DANGER_RADIUS);
	p->timer[0] = h3_cache_readf(cache, a + H3W_PROJ_TIMER);
	p->timer[1] = h3_cache_readf(cache, a + H3W_PROJ_TIMER + 4);
	p->minimum_velocity = h3_cache_readf(cache, a + H3W_PROJ_MINIMUM_VELOCITY);
	p->maximum_range = h3_cache_readf(cache, a + H3W_PROJ_MAXIMUM_RANGE);
	p->air_gravity_scale = h3_cache_readf(cache, a + H3W_PROJ_AIR_GRAVITY);
	p->air_damage_range[0] = h3_cache_readf(cache, a + H3W_PROJ_AIR_DAMAGE_RANGE);
	p->air_damage_range[1] = h3_cache_readf(cache, a + H3W_PROJ_AIR_DAMAGE_RANGE + 4);
	p->water_gravity_scale = h3_cache_readf(cache, a + H3W_PROJ_WATER_GRAVITY);
	p->water_damage_range[0] = h3_cache_readf(cache, a + H3W_PROJ_WATER_DAMAGE_RANGE);
	p->water_damage_range[1] = h3_cache_readf(cache, a + H3W_PROJ_WATER_DAMAGE_RANGE + 4);
	p->velocity[0] = h3_cache_readf(cache, a + H3W_PROJ_VELOCITY);
	p->velocity[1] = h3_cache_readf(cache, a + H3W_PROJ_VELOCITY + 4);
	p->guided_angular_velocity[0] = h3_cache_readf(cache, a + H3W_PROJ_GUIDED);
	p->guided_angular_velocity[1] = h3_cache_readf(cache, a + H3W_PROJ_GUIDED + 4);
	/* (a third rate after the two, 50 degrees a second on the needler's and on the overcharged plasma pistol's bolt: that
	bolt's two are 2, and it turns up to 1.7 degrees a tick to its target in the game, as this rate has it) */
	p->guided_angular_velocity[0] = MAX(p->guided_angular_velocity[0], h3_cache_readf(cache, a + H3W_PROJ_GUIDED + 8));
	p->guided_angular_velocity[1] = MAX(p->guided_angular_velocity[1], p->guided_angular_velocity[0]);
	p->acceleration_range[0] = h3_cache_readf(cache, a + H3W_PROJ_ACCELERATION_RANGE);
	p->acceleration_range[1] = h3_cache_readf(cache, a + H3W_PROJ_ACCELERATION_RANGE + 4);
	platform_log("h3 weapons: %s: flags %lx, timer %d %.2f..%.2f, range %.0f, velocity %.1f..%.1f over %.2f..%.2f, damage range %.1f..%.1f, "
		"gravity %.2f, guided %.1f..%.1f deg/s, collision radius %.3f, minimum speed %.2f", tag_short_name(h3_cache_tag_name(cache, tag)),
		p->flags, (int)p->timer_starts, p->timer[0],
		p->timer[1], p->maximum_range, p->velocity[0], p->velocity[1], p->acceleration_range[0], p->acceleration_range[1],
		p->air_damage_range[0], p->air_damage_range[1], p->air_gravity_scale, p->guided_angular_velocity[0] * 57.29578f,
		p->guided_angular_velocity[1] * 57.29578f, p->collision_radius, p->minimum_velocity);
	h3w_responses_read(cache, a, tag_short_name(h3_cache_tag_name(cache, tag)), &p->responses);
}

/* a Halo 3 damage effect's bounds (minimum, lower, upper), acceleration and
flags; FALSE if there is none */
H2_ALIGN static boolean h3w_damage_read(struct h3_cache *cache, long tag, float *out, unsigned long *flags, char *category, long category_size)
{
	struct h3_cache_tag t;

	out[0] = out[1] = out[2] = out[3] = 0.0f;
	*flags = 0;
	if (category && category_size > 0)
		category[0] = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'jpt!')
		return FALSE;
	out[0] = h3_cache_readf(cache, t.address + H3W_JPT_DAMAGE);
	out[1] = h3_cache_readf(cache, t.address + H3W_JPT_DAMAGE + 4);
	out[2] = h3_cache_readf(cache, t.address + H3W_JPT_DAMAGE + 8);
	out[3] = h3_cache_readf(cache, t.address + H3W_JPT_ACCELERATION);
	*flags = h3_cache_read32(cache, t.address + H3W_JPT_FLAGS);
	if (category && category_size > 0)
		snprintf(category, (size_t)category_size, "%s", h3_cache_string(cache, h3_cache_read32(cache, t.address + H3W_JPT_CATEGORY)));
	return TRUE;
}

/* Halo 3's damage table on a Spartan: a damage
effect's multiplier on the player's shield [0] and body [1]. Halo 3 scales
each damage by its damage group's multiplier for the armor of the material
it lands on (the globals' damage table: groups by name, each an armor
modifier list; a global material names its general and specific armor);
this engine's damage effects have one modifier a material type, and the
player is the kit's cyborg (shield: its energy shield type, body: its
cyborg type), so a made damage effect carries the Spartan's two.
Read (MCC layouts, Assembly's Halo3MCC matg): matg 0x3EC the damage table
(0xC each: groups 0x10 each - name, armor modifiers 8 each: name,
multiplier), 0x464 the global materials (0x170 each: name, general armor
0xC, specific armor 0x10); the Spartan's materials the mp_masterchief
hlmt's on every map (energy_shield_thin_hum_masterchief for the shield,
hard_metal_thin_hum_masterchief for the body: armors energy_shield_thin /
hard_metal_thin, specific *_player). A damage effect's groups: its general
(jpt 0x50) and specific (0x54) damage. Rule (inferred - the table's
lookup is not documented): the specific group if the table lists the
armor under it, else the general group; the specific armor before the
general; 1 if none. Table 0 of the two the globals hold (table 1 gives a
bullet x4 on the "_player" shield armor, which no Xenia game shows).
Observed in Xenia (Guardian, a frag at the player's feet): 80 points of
the explosion's 160 - explosion_small's 0.5 on both. HALO_H3_DAMAGE_TABLE=0:
the stand-in's modifiers, as before. */
static struct
{
	/* the map whose table this is: its open cache and its name. The cache's address alone was taken for the map:
	a later level's cache opened where an earlier one had been freed was given the earlier map's table - Guardian
	made after the main menu got the main menu's multipliers (x1 on the Spartan where Guardian's are x0.5), in some
	processes and not others, as the allocator gave the address back or not */
	void const *cache;
	char map[64];
	boolean read;
	unsigned long table;        /* (table 0's groups block's element address, its count) */
	long group_count;
	char armor[2][2][48];       /* [shield, body][general, specific] */
	/* the class slots a made damage effect carries
	(H2_MAXIMUM_ARMOR_CLASSES): slot k < 15 is the armor h3w_armor_classes[k];
	where materials name one of those as their specific armor over another
	general armor (soft_organic_flesh_hunter over soft_organic), the slot
	falls back on that general armor in the groups that do not list the
	specific one - one general armor: the class's own slot does; several
	(sentinel over hard_metal_thin and hard_metal_thick): a slot from 15 for
	each pair. slot_class: the slot's armor (index of h3w_armor_classes;
	-1 the one slot of every armor the table lists nowhere - soft_inorganic,
	a Grunt's armour and backpack: x1 for every group, the table's "1 = not
	listed"), slot_general: its fallback ("" none); slot_unlisted: that
	slot, NONE none */
	long slot_class[24];        /* (-2: a named slot - slot_name - for a listed specific armor outside the 15) */
	char slot_general[24][48];
	char slot_name[24][48];
	long slot_count, slot_unlisted;
} h3w_dt;
/* (a dedicated server's kept level brings it back - its map's name with it, so that the next make of another map reads
its own table even where its cache is opened at the address of the last one's; not the cache it was read from:
h2_make_state.h) */
H2_MAKE_STATE_FIELDS(h3w_dt, map, slot_unlisted);
#define H3W_ARMOR_CLASS_COUNT 15
static char const *const h3w_armor_classes[H3W_ARMOR_CLASS_COUNT];

/* the class slot of armor class K over general armor
GENERAL (h3w_dt.slot_*): NONE none yet */
static long h3w_armor_slot(long k, char const *general)
{
	long slot;

	for (slot = 0; slot < h3w_dt.slot_count; slot++)
	{
		if (h3w_dt.slot_class[slot] == k && !strcmp(h3w_dt.slot_general[slot], general))
			return slot;
	}
	return NONE;
}

/* the named slot of specific armor NAME over GENERAL: NONE none */
static long h3w_named_slot(char const *name, char const *general)
{
	long slot;

	for (slot = 0; slot < h3w_dt.slot_count; slot++)
	{
		if (h3w_dt.slot_class[slot] == -2 && !strcmp(h3w_dt.slot_name[slot], name) && !strcmp(h3w_dt.slot_general[slot], general))
			return slot;
	}
	return NONE;
}

/* whether any group of the damage table lists ARMOR */
static boolean h3w_armor_listed(struct h3_cache *cache, char const *armor)
{
	long e, m;

	for (e = 0; e < h3w_dt.group_count; e++)
	{
		unsigned long modifiers;
		long modifier_count;

		if (!h3_cache_block(cache, h3w_dt.table + 0x10 * (unsigned long)e + 4, 8, &modifier_count, &modifiers))
			continue;
		for (m = 0; m < modifier_count; m++)
		{
			if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, modifiers + 8 * (unsigned long)m)), armor))
				return TRUE;
		}
	}
	return FALSE;
}

H2_ALIGN static void h3w_spartan_multipliers(struct h3_cache *cache, char const *general, char const *specific, float *out)
{
	static char const *const materials[2] = { "energy_shield_thin_hum_masterchief", "hard_metal_thin_hum_masterchief" };
	char const *map;
	long side;

	/* (-1: none - the stand-in's modifiers stay) */
	out[0] = out[1] = -1.0f;
	if (getenv("HALO_H3_DAMAGE_TABLE") && !atoi(getenv("HALO_H3_DAMAGE_TABLE")))
		return;
	map = h3_cache_name(cache) ? h3_cache_name(cache) : "";
	if (h3w_dt.cache != cache || strcmp(h3w_dt.map, map))
	{
		long matg = h3_cache_find_tag(cache, 'matg', NULL), count, i, k;
		unsigned long tables, elements;
		struct h3_cache_tag t;

		memset(&h3w_dt, 0, sizeof(h3w_dt));
		h3w_dt.cache = cache;
		snprintf(h3w_dt.map, sizeof(h3w_dt.map), "%s", map);
		if (matg != NONE && h3_cache_tag_get(cache, matg, &t) && t.address &&
			h3_cache_block(cache, t.address + 0x3EC, 0xC, &count, &tables) && count > 0 &&
			h3_cache_block(cache, tables, 0x10, &h3w_dt.group_count, &h3w_dt.table) &&
			h3_cache_block(cache, t.address + 0x464, 0x170, &count, &elements))
		{
			for (i = 0; i < count; i++)
			{
				char const *name = h3_cache_string(cache, h3_cache_read32(cache, elements + 0x170 * (unsigned long)i));

				for (k = 0; k < 2; k++)
				{
					if (!strcmp(name, materials[k]))
					{
						snprintf(h3w_dt.armor[k][0], sizeof(h3w_dt.armor[k][0]), "%s",
							h3_cache_string(cache, h3_cache_read32(cache, elements + 0x170 * (unsigned long)i + 0xC)));
						snprintf(h3w_dt.armor[k][1], sizeof(h3w_dt.armor[k][1]), "%s",
							h3_cache_string(cache, h3_cache_read32(cache, elements + 0x170 * (unsigned long)i + 0x10)));
					}
				}
			}
			h3w_dt.read = h3w_dt.armor[0][0][0] && h3w_dt.armor[1][0][0];
			/* (the class slots, h3w_dt.slot_*; materials in the
			globals' order) */
			for (k = 0; k < H3W_ARMOR_CLASS_COUNT; k++)
				h3w_dt.slot_class[k] = k;
			h3w_dt.slot_count = H3W_ARMOR_CLASS_COUNT;
			h3w_dt.slot_unlisted = h3w_dt.slot_count++;
			h3w_dt.slot_class[h3w_dt.slot_unlisted] = -1;
			for (i = 0; i < count; i++)
			{
				unsigned long e = elements + 0x170 * (unsigned long)i;
				char const *general = h3_cache_string(cache, h3_cache_read32(cache, e + 0xC));
				char const *specific = h3_cache_string(cache, h3_cache_read32(cache, e + 0x10));
				long slot;

				if (!general || !specific || !general[0] || !specific[0] || !strcmp(general, specific))
					continue;
				for (k = 0; k < H3W_ARMOR_CLASS_COUNT && strcmp(specific, h3w_armor_classes[k]); k++)
					;
				if (k == H3W_ARMOR_CLASS_COUNT)
				{
					/* (the specific armors the table lists outside its main
					columns - "infection" (explosion_carrier 0) - get a named slot over their general armor.
					energy_shield_invincible_monitor (Guilty Spark: 0 to everything but the laser) is left out: the
					campaign's boss fight counts the player's damage on him (a 500-a-phase stand-in), and
					with x0 the walker's rifles would stall it - not yet settled) */
					if (!strcmp(specific, "energy_shield_invincible_monitor") || !h3w_armor_listed(cache, specific) ||
						h3w_named_slot(specific, general) != NONE || h3w_dt.slot_count >= H2_MAXIMUM_ARMOR_CLASSES)
					{
						continue;
					}
					slot = h3w_dt.slot_count++;
					h3w_dt.slot_class[slot] = -2;
					snprintf(h3w_dt.slot_name[slot], sizeof(h3w_dt.slot_name[slot]), "%s", specific);
					snprintf(h3w_dt.slot_general[slot], sizeof(h3w_dt.slot_general[slot]), "%s", general);
					platform_log("h3 weapons: damage table: class slot %ld = %s (named), else %s (material %s)", slot, specific, general,
						h3_cache_string(cache, h3_cache_read32(cache, e)));
					continue;
				}
				slot = h3w_armor_slot(k, general);
				if (slot != NONE)
					continue;
				if (!h3w_dt.slot_general[k][0])
					slot = k;
				else if (h3w_dt.slot_count < H2_MAXIMUM_ARMOR_CLASSES)
					slot = h3w_dt.slot_count++;
				else
				{
					platform_log("h3 weapons: damage table: no class slot left for %s over %s (material %s): its general armor's class",
						specific, general, h3_cache_string(cache, h3_cache_read32(cache, e)));
					continue;
				}
				h3w_dt.slot_class[slot] = k;
				snprintf(h3w_dt.slot_general[slot], sizeof(h3w_dt.slot_general[slot]), "%s", general);
				platform_log("h3 weapons: damage table: class slot %ld = %s, else %s (material %s)", slot, specific, general,
					h3_cache_string(cache, h3_cache_read32(cache, e)));
			}
		}
		platform_log("h3 weapons: damage table: %s (%ld groups); the Spartan's shield %s/%s, body %s/%s",
			h3w_dt.read ? "read" : "NOT read (the stand-ins' modifiers stay)", h3w_dt.group_count,
			h3w_dt.armor[0][0], h3w_dt.armor[0][1], h3w_dt.armor[1][0], h3w_dt.armor[1][1]);
	}
	if (!h3w_dt.read)
		return;
	out[0] = out[1] = 1.0f;
	for (side = 0; side < 2; side++)
	{
		char const *groups[2] = { specific, general };
		long g, e, a, found = 0;

		for (g = 0; g < 2 && !found; g++)
		{
			if (!groups[g] || !groups[g][0])
				continue;
			for (e = 0; e < h3w_dt.group_count && !found; e++)
			{
				unsigned long group = h3w_dt.table + 0x10 * (unsigned long)e, modifiers;
				long modifier_count;

				if (strcmp(h3_cache_string(cache, h3_cache_read32(cache, group)), groups[g]) ||
					!h3_cache_block(cache, group + 4, 8, &modifier_count, &modifiers))
					continue;
				for (a = 1; a >= 0 && !found; a--)
				{
					long m;

					for (m = 0; m < modifier_count; m++)
					{
						if (h3w_dt.armor[side][a][0] &&
							!strcmp(h3_cache_string(cache, h3_cache_read32(cache, modifiers + 8 * (unsigned long)m)), h3w_dt.armor[side][a]))
						{
							out[side] = h3_cache_readf(cache, modifiers + 8 * (unsigned long)m + 4);
							found = 1;
							break;
						}
					}
				}
			}
		}
	}
}

/* Halo 3's damage model, as observed in the original game:
"points on a target = damage effect's upper bound x the damage-table
multiplier for the effect's damage group and the material hit" - one model
for every body: a Brute's body (tough_organic) x0.5 to bullets, a Hunter's
armour (hard_metal_solid) x0 and its back (soft_organic_flesh_hunter) x2,
Grunt and Jackal flesh x1. The Spartan's two stay h3w_spartan_multipliers'
(the engine's cyborg types); a Halo 3 character's body materials name their
armor class (h3_characters.c: the global material's general armor, one of
these), and each made damage effect carries the table's multiplier for every
class (struct h2_class_modifiers' layout, H3_CLASS_MODIFIERS_MAGIC: damage.c
takes it in place of the material type's, h3_spec_weapons.c). The classes:
the damage table's armors (its columns) */
static char const *const h3w_armor_classes[H3W_ARMOR_CLASS_COUNT] =
{
	"energy_shield_thin", "hard_metal_thin", "energy_shield_thick", "hard_metal_thick", "soft_organic", "tough",
	"tough_organic", "hard", "energy", "brittle", "soft_floodflesh", "tough_floodflesh", "hard_metal_solid",
	"soft_organic_flesh_hunter", "sentinel",
};

/* the armor class (index of h3w_armor_classes) of a Halo 3 global material
by its name: its specific armor's where that is one of them, else its
general armor's; NONE none or not one of them.
(A class check found that reading the general
armor only meant the Hunter's back - global material
soft_organic_flesh_hunter, general armor soft_organic - got class 4
(soft_organic, bullets x1) instead of 13 (soft_organic_flesh_hunter,
bullets x2: in the original game "its exposed back x2: 15 per
round"). The specific armor first is the order the damage table's lookup
already takes for the Spartan (h3w_spartan_multipliers); a class that is a
specific armor falls back on the material's general one in the groups that
do not list it (h3w_dt.slot_*, h3w_armor_multiplier). *GENERAL and
*SPECIFIC (may be NULL): the two armors' names, for the log */
H2_ALIGN static long h3w_material_armor_class_armors(struct h3_cache *cache, char const *material, char *general_out, char *specific_out, size_t size)
{
	long matg = material && material[0] ? h3_cache_find_tag(cache, 'matg', NULL) : NONE, count, i, k;
	unsigned long elements;
	struct h3_cache_tag t;

	boolean h3_spec_round9(void);

	/* (the damage table and its class slots read first, h3w_dt) */
	{
		float probe[2];

		h3w_spartan_multipliers(cache, NULL, NULL, probe);
	}
	if (matg == NONE || !h3_cache_tag_get(cache, matg, &t) || !t.address || !h3_cache_block(cache, t.address + 0x464, 0x170, &count, &elements))
		return NONE;
	for (i = 0; i < count; i++)
	{
		unsigned long e = elements + 0x170 * (unsigned long)i;
		char const *armor;

		if (strcmp(h3_cache_string(cache, h3_cache_read32(cache, e)), material))
			continue;
		{
			char const *armors[2];
			long a;

			armors[0] = h3_cache_string(cache, h3_cache_read32(cache, e + 0x10));   /* specific */
			armors[1] = h3_cache_string(cache, h3_cache_read32(cache, e + 0xC));    /* general */
			/* (HALO_H3_SPEC_ROUND9=0: the general armor only, as before) */
			if (!h3_spec_round9())
				armors[0] = NULL;
			if (general_out && size)
				snprintf(general_out, size, "%s", armors[1] ? armors[1] : "");
			if (specific_out && size)
				snprintf(specific_out, size, "%s", armors[0] ? armors[0] : "");
			/* (a named slot: a listed specific armor outside the 15) */
			if (armors[0] && armors[0][0] && armors[1])
			{
				long named = h3w_named_slot(armors[0], armors[1]);

				if (named != NONE)
					return named;
			}
			for (a = 0; a < 2; a++)
			{
				armor = armors[a];
				if (!armor)
					continue;
				for (k = 0; k < H3W_ARMOR_CLASS_COUNT; k++)
				{
					if (armor && armor[0] && !strcmp(armor, h3w_armor_classes[k]))
					{
						long slot = a == 0 && armors[1] && armors[1][0] && strcmp(armors[1], armor) ? h3w_armor_slot(k, armors[1]) : NONE;

						return slot != NONE ? slot : k;
					}
				}
			}
			/* (a global material of an armor the table lists nowhere: x1 for every group) */
			if (armors[0] && armors[1] && armors[1][0] && h3w_dt.read && h3w_dt.slot_count > H3W_ARMOR_CLASS_COUNT)
				return h3w_dt.slot_unlisted;
		}
		return NONE;
	}
	return NONE;
}


/* the damage table's multiplier of a damage effect's groups (specific
first, then general, as h3w_spartan_multipliers) on an armor; 1 none
listed, -1 the table not read */
boolean h3_spec_round9(void);

H2_ALIGN static float h3w_armor_multiplier(struct h3_cache *cache, char const *general, char const *specific, long armor_class)
{
	char const *groups[2] = { specific, general };
	char const *armors[2];
	long g, e, m, a;
	float probe[2];

	/* (reads the table for this cache once) */
	h3w_spartan_multipliers(cache, general, specific, probe);
	if (!h3w_dt.read)
		return -1.0f;
	/* (the class's own armor, then its fallback general armor
	- the lookup order of h3w_spartan_multipliers: each group, specific
	group first; in it the specific armor before the general) */
	if (armor_class < 0 || armor_class >= h3w_dt.slot_count || h3w_dt.slot_class[armor_class] == -1)
		return 1.0f;
	armors[0] = h3w_dt.slot_class[armor_class] == -2 ? h3w_dt.slot_name[armor_class] : h3w_armor_classes[h3w_dt.slot_class[armor_class]];
	armors[1] = h3w_dt.slot_general[armor_class][0] && h3_spec_round9() ? h3w_dt.slot_general[armor_class] : NULL;
	for (g = 0; g < 2; g++)
	{
		if (!groups[g] || !groups[g][0])
			continue;
		for (e = 0; e < h3w_dt.group_count; e++)
		{
			unsigned long group = h3w_dt.table + 0x10 * (unsigned long)e, modifiers;
			long modifier_count;

			if (strcmp(h3_cache_string(cache, h3_cache_read32(cache, group)), groups[g]) ||
				!h3_cache_block(cache, group + 4, 8, &modifier_count, &modifiers))
				continue;
			for (a = 0; a < 2; a++)
			{
				if (!armors[a])
					continue;
				for (m = 0; m < modifier_count; m++)
				{
					if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, modifiers + 8 * (unsigned long)m)), armors[a]))
						return h3_cache_readf(cache, modifiers + 8 * (unsigned long)m + 4);
				}
			}
		}
	}
	return 1.0f;
}

/* a Halo 3 damage effect read whole (h3w_jpt): FALSE (valid FALSE) if
there is none */
/* a melee or lunge damage effect's multipliers on the Spartan's shield and
body, from the damage table; -1 where it has none */
H2_ALIGN static void h3w_hit_spartan_read(struct h3_cache *cache, long tag, float *out)
{
	struct h3_cache_tag t;

	out[0] = out[1] = -1.0f;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'jpt!')
		return;
	h3w_spartan_multipliers(cache, h3_cache_string(cache, h3_cache_read32(cache, t.address + H3W_JPT_CATEGORY)),
		h3_cache_string(cache, h3_cache_read32(cache, t.address + H3W_JPT_CATEGORY + 4)), out);
}

/* (h2_weapons.c, h2w_melee_values_write) a Halo 3 weapon's melee (k 0) or
lunge (k 1) damage effect at damage_root: its multipliers on the Spartan, as
its projectiles' effects have them (h3w_jpt_write). Without them the effect
kept the stand-in's material response, which made every blow x1.4: a rocket
launcher's 80 took 112, and a brute shot's 90 killed a full Spartan at once */
/* the damage effect made at a weapon's slot (its tag's offset from the weapon's: h2w_slot_names) responds to a hit as the
Halo 3 one it was made from (h3_damage_response.c) */
H2_ALIGN static void h3w_response_note(struct h2w_weapon const *w, long slot, struct h3_damage_response const *response)
{
	char name[96];

	if (slot < 0 || slot >= H2W_TAGS_PER_WEAPON || !response->read)
		return;
	snprintf(name, sizeof(name), "h2\\weapons\\%s%s", w->name, h2w_slot_names[slot]);
	if (!h3_damage_response_add(name, response))
		platform_log("h3 weapons: %s: no room for its damage response: the stand-in's flash stays", name);
}

H2_ALIGN static void h3_weapons_melee_modifiers_write(struct region *r, unsigned long damage_root, struct h2w_weapon const *w, int k)
{
	float const *spartan;

	if (!w->h3)
		return;
	h3w_response_note(w, k ? H2W_TAG_LUNGE : H2W_TAG_MELEE, &w->h3->hit_response[k ? 1 : 0]);
	spartan = w->h3->hit_spartan[k ? 1 : 0];
	if (spartan[0] < 0.0f || spartan[1] < 0.0f)
		return;
	platform_log("h3 weapons: %s: its %s damage: the Spartan's shield x%.3g, body x%.3g", w->h3->h3_name, k ? "lunge" : "melee", spartan[0],
		spartan[1]);
	writef(region_at(r, damage_root + offsetof(struct damage_effect_definition, damage.material_modifiers) + 4 * _material_cyborg_energy_shield),
		spartan[0]);
	writef(region_at(r, damage_root + offsetof(struct damage_effect_definition, damage.material_modifiers) + 4 * _material_cyborg), spartan[1]);
}

H2_ALIGN static boolean h3w_jpt_read(struct h3_cache *cache, long tag, struct h3w_jpt *j)
{
	struct h3_cache_tag t;
	float d[4];

	memset(j, 0, sizeof(*j));
	j->tag = NONE;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'jpt!')
		return FALSE;
	j->tag = tag;
	j->radius[0] = h3_cache_readf(cache, t.address + H3W_JPT_RADIUS);
	j->radius[1] = h3_cache_readf(cache, t.address + H3W_JPT_RADIUS + 4);
	j->radius[2] = h3_cache_readf(cache, t.address + H3W_JPT_CORE_RADIUS);
	h3w_damage_read(cache, tag, d, &j->flags, j->category, sizeof(j->category));
	j->damage[0] = d[0];
	j->damage[1] = d[1];
	j->damage[2] = d[2];
	j->acceleration = d[3];
	j->side_effect = h3_cache_read16(cache, t.address + 0x10);
	snprintf(j->name, sizeof(j->name), "%s", tag_short_name(h3_cache_tag_name(cache, tag)));
	h3_damage_response_read(cache, tag, &j->response);
	h3w_spartan_multipliers(cache, j->category, h3_cache_string(cache, h3_cache_read32(cache, t.address + H3W_JPT_CATEGORY + 4)),
		j->spartan);
	{
		/* (every armor class's multiplier) */
		char specific[48];
		long k;

		snprintf(specific, sizeof(specific), "%s", h3_cache_string(cache, h3_cache_read32(cache, t.address + H3W_JPT_CATEGORY + 4)));
		j->classes_read = TRUE;
		for (k = 0; k < H2_MAXIMUM_ARMOR_CLASSES; k++)
		{
			j->classes[k] = h3w_armor_multiplier(cache, j->category, specific, k);
			if (j->classes[k] < 0.0f)
				j->classes_read = FALSE;
		}
	}
	j->valid = TRUE;
	return TRUE;
}

/* a barrel's projectile (at b, the barrel) and that projectile's damage
effects into p and the h3 weapon's [which] (the proj's 0x158 detonation,
0x168 attached detonation, 0x188 super detonation, 0x1AC attached super
detonation, 0x1F0 impact: Halo 2's five, 0x58 further); whether a barrel's
firing effects fire no shot */
H2_ALIGN static void h3w_barrel_projectile_read(struct h3_cache *cache, unsigned long b, struct h2w_weapon *w, int which)
{
	struct h3w_weapon *h3 = w->h3;
	struct h2w_projectile *p = &w->projectiles[which];
	long projectile = h3_cache_reference(cache, b + H3W_BARREL_PROJECTILE), count;
	unsigned long effects;
	struct h3_cache_tag pt;

	h3->shots[which] = h3_cache_read16(cache, b + H3W_BARREL_SHOTS);
	h3->heat[which] = h3_cache_readf(cache, b + H3W_BARREL_HEAT);
	h3->age[which] = h3_cache_readf(cache, b + H3W_BARREL_AGE);
	h3->fires_nothing[which] = h3_cache_block(cache, b + H3W_FIRING_EFFECTS, H3W_FIRING_EFFECT_SIZE, &count, &effects) && count > 0 &&
		h3_cache_read16(cache, effects + 2) == 0;
	h3w_projectile_read(cache, projectile, p);
	h3w_jpt_read(cache, NONE, &h3->impact[which]);
	h3w_jpt_read(cache, NONE, &h3->detonation[which]);
	h3w_jpt_read(cache, NONE, &h3->attached[which]);
	h3w_jpt_read(cache, NONE, &h3->super_[which]);
	h3w_jpt_read(cache, NONE, &h3->attached_super[which]);
	if (p->tag != NONE && h3_cache_tag_get(cache, projectile, &pt))
	{
		h3w_jpt_read(cache, h3_cache_reference(cache, pt.address + H3W_PROJ_IMPACT_DAMAGE), &h3->impact[which]);
		h3w_jpt_read(cache, h3_cache_reference(cache, pt.address + H3W_PROJ_DETONATION_DAMAGE), &h3->detonation[which]);
		h3w_jpt_read(cache, h3_cache_reference(cache, pt.address + H3W_PROJ_ATTACHED_DAMAGE), &h3->attached[which]);
		h3w_jpt_read(cache, h3_cache_reference(cache, pt.address + H3W_PROJ_SUPER_DAMAGE), &h3->super_[which]);
		h3w_jpt_read(cache, h3_cache_reference(cache, pt.address + H3W_PROJ_ATTACHED_SUPER_DAMAGE), &h3->attached_super[which]);
	}
}

/* a melee weapon's strike explosion: the damage effect with an area among
the weapon's own folder's (objects\weapons\melee\gravity_hammer\
damage_effects\gravity_hammer_explosion: the damage part of its impact
effect, fx\gravity_hammer_impact, which its strike's material effect
plays where it lands - the strongest where there are several); FALSE
none */
H2_ALIGN static boolean h3w_area_damage_find(struct h3_cache *cache, char const *weapon_name, struct h3w_weapon *h3)
{
	char folder[128];
	char const *slash = strrchr(weapon_name, '\\');
	long i, best = NONE;
	float best_damage = 0.0f;

	h3w_jpt_read(cache, NONE, &h3->area);
	if (!slash)
		return FALSE;
	snprintf(folder, sizeof(folder), "%.*s\\", (int)(slash - weapon_name), weapon_name);
	for (i = 0; i < h3_cache_tag_count(cache); i++)
	{
		struct h3_cache_tag t;
		char const *name;
		float radius, damage;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'jpt!' || !(name = h3_cache_tag_name(cache, i)) || strncmp(name, folder, strlen(folder)))
			continue;
		radius = h3_cache_readf(cache, t.address + H3W_JPT_RADIUS + 4);
		damage = h3_cache_readf(cache, t.address + H3W_JPT_DAMAGE + 8);
		if (radius > 0.0f && damage > best_damage)
		{
			best = i;
			best_damage = damage;
		}
	}
	return best != NONE && h3w_jpt_read(cache, best, &h3->area);
}

/* the weapon's values Halo 3's (the weap at address): flags, magazine,
trigger (its charge), barrels (the primary's rate, burst, error, recoil,
heat and age; the secondary's projectile), projectiles and damage, heat,
melee (a sword kind's lunge), zoom, aim assist */
H2_ALIGN static void h3w_weapon_values_read(struct h3_cache *cache, unsigned long address, struct h2w_weapon *w)
{
	struct h3w_weapon *h3 = w->h3;
	long count, i;
	unsigned long block;
	short primary = 0, secondary = NONE;

	h3->flags = h3_cache_read32(cache, address + H3W_WEAP_FLAGS);
	h3->camo_ding = h3_cache_readf(cache, address + H3W_WEAP_CAMO_DING);
	h3->camo_regrowth = h3_cache_readf(cache, address + H3W_WEAP_CAMO_DING + 4);
	/* (Halo 2's "can be dual wielded" is bit 22: h2_weapons_write reads it
	there, with the graph's dual set) */
	w->h2_flags = (h3->flags & (1UL << H3W_WEAP_DUAL_WIELD_BIT)) ? 1UL << 22 : 0;
	/* (a support weapon: this engine's "doesn't count toward maximum", bit 4 in Halo 2's flags and this engine's -
	h2_weapons_write sets it; HALO_H3_SUPPORT_WEAPONS=0: counted as any weapon, as before) */
	if ((h3->flags & H3W_WEAP_SUPPORT_FLAGS) == H3W_WEAP_SUPPORT_FLAGS &&
		!(getenv("HALO_H3_SUPPORT_WEAPONS") && !atoi(getenv("HALO_H3_SUPPORT_WEAPONS"))))
	{
		w->h2_flags |= 1UL << 4;
	}
	for (i = 0; i < 7; i++)
		w->heat[i] = h3_cache_readf(cache, address + H3W_WEAP_HEAT + 4 * (unsigned long)i);
	if (h3_cache_block(cache, address + H3W_WEAP_MAGAZINES, H3W_MAGAZINE_SIZE, &count, &block) && count > 0)
	{
		w->rounds_initial = h3_cache_read16(cache, block + 6);
		w->rounds_maximum = h3_cache_read16(cache, block + 8);
		w->rounds_loaded = h3_cache_read16(cache, block + 0xA);
		w->rounds_held = h3_cache_read16(cache, block + 0xC);
		w->reload_time = h3_cache_readf(cache, block + 0x10);
		w->rounds_reloaded = h3_cache_read16(cache, block + 0x14);
	}
	if (h3_cache_block(cache, address + H3W_WEAP_TRIGGERS, H3W_TRIGGER_SIZE, &count, &block) && count > 0)
	{
		w->trigger_behavior = h3_cache_read16(cache, block + 6);
		primary = h3_cache_read16(cache, block + 8);
		secondary = h3_cache_read16(cache, block + H3W_TRIGGER_SECONDARY_BARREL);
		h3->charging_time = h3_cache_readf(cache, block + H3W_TRIGGER_CHARGING_TIME);
		h3->charged_time = h3_cache_readf(cache, block + H3W_TRIGGER_CHARGED_TIME);
		h3->overcharged_action = h3_cache_read16(cache, block + H3W_TRIGGER_OVERCHARGED_ACTION);
		h3->charged_illumination = h3_cache_readf(cache, block + H3W_TRIGGER_CHARGED_ILLUMINATION);
		h3->spew_time = h3_cache_readf(cache, block + H3W_TRIGGER_SPEW_TIME);
		h3->charges = h3->charging_time > 0.0f;
	}
	w->barrel = 0;
	w->barrel_index = w->second_barrel_index = NONE;
	h3w_projectile_read(cache, NONE, &w->projectiles[0]);
	h3w_projectile_read(cache, NONE, &w->projectiles[1]);
	if (h3_cache_block(cache, address + H3W_WEAP_BARRELS, H3W_BARREL_SIZE, &count, &block) && count > 0)
	{
		unsigned long b;

		if (primary < 0 || primary >= count)
			primary = 0;
		w->barrel_index = primary;
		b = block + H3W_BARREL_SIZE * (unsigned long)primary;
		/* (its flags' bits are not Halo 2's, unread: none passed to the trigger) */
		w->barrel_flags = 0;
		w->rounds_per_second = h3_cache_readf(cache, b + 4);
		w->rounds_per_second_maximum = h3_cache_readf(cache, b + 8);
		w->rate_times[0] = h3_cache_readf(cache, b + 0xC);
		w->rate_times[1] = h3_cache_readf(cache, b + 0x10);
		w->burst_shots = h3_cache_read16(cache, b + H3W_BARREL_SHOTS);
		w->burst_recovery = h3_cache_readf(cache, b + 0x20);
		/* (a single shot's barrel paced by its fire recovery has no rate of
		its own: the files give it 30 rounds a second - MCC's; the 360's 0,
		which the 360 reader writes as MCC's -, a round a tick, which limits
		nothing. Read as no rate, so the recovery times its shots, as Halo
		2's single shots' does: taken as a rate, the magnum, the carbine and
		the sniper rifle fired again as fast as the trigger was pulled. A
		recovery shorter than a tick paces nothing, and such a barrel keeps
		its 30 a second: a vehicle's horn) */
		if (w->rounds_per_second == (float)TICKS_PER_SECOND && w->rounds_per_second_maximum == (float)TICKS_PER_SECOND &&
			w->burst_shots <= 1 && w->burst_recovery * (float)TICKS_PER_SECOND >= 1.0f)
		{
			w->rounds_per_second = w->rounds_per_second_maximum = 0.0f;
		}
		w->rounds_between_tracers = h3_cache_read16(cache, b + 0x2E);
		w->error_times[0] = h3_cache_readf(cache, b + 0x38);
		w->error_times[1] = h3_cache_readf(cache, b + 0x3C);
		w->dual_error_times[0] = h3_cache_readf(cache, b + 0x54);
		w->dual_error_times[1] = h3_cache_readf(cache, b + 0x58);
		w->dual_error_minimum = h3_cache_readf(cache, b + 0x64);
		w->dual_error_angle[0] = h3_cache_readf(cache, b + 0x68);
		w->dual_error_angle[1] = h3_cache_readf(cache, b + 0x6C);
		w->dual_damage_scale = h3_cache_readf(cache, b + 0x70);
		/* (1 on every weapon, the shotgun's and mauler's too: their pellets
		are not in this field - still open) */
		w->projectiles_per_shot = h3_cache_read16(cache, b + 0x76);
		w->distribution_angle = h3_cache_readf(cache, b + 0x78);
		w->error_minimum = h3_cache_readf(cache, b + 0x7C);
		w->error_angle[0] = h3_cache_readf(cache, b + 0x80);
		w->error_angle[1] = h3_cache_readf(cache, b + 0x84);
		w->heat_per_round = h3_cache_readf(cache, b + H3W_BARREL_HEAT);
		w->age_per_round = h3_cache_readf(cache, b + H3W_BARREL_AGE);
		w->recoil_angle[0] = h3_cache_readf(cache, b + 0xF4);
		w->recoil_angle[1] = h3_cache_readf(cache, b + 0xF8);
		w->recoil_times[0] = h3_cache_readf(cache, b + 0xFC);
		w->recoil_times[1] = h3_cache_readf(cache, b + 0x100);
		w->recoil_function = h3_cache_read16(cache, b + 0x104);
		h3w_barrel_projectile_read(cache, b, w, 0);
		if (w->projectiles[0].tag != NONE)
		{
			w->projectile_range = w->projectiles[0].maximum_range;
			w->projectile_gravity = w->projectiles[0].air_gravity_scale;
			w->projectile_velocity[0] = w->projectiles[0].velocity[0];
			w->projectile_velocity[1] = w->projectiles[0].velocity[1];
			h3->maximum_range = w->projectiles[0].maximum_range;
			w->damage[0] = h3->impact[0].damage[0];
			w->damage[1] = h3->impact[0].damage[1];
			w->damage[2] = h3->impact[0].damage[2];
			w->damage_acceleration = h3->impact[0].acceleration;
			w->damage_flags = h3->impact[0].flags;
		}
		/* its second barrel: the trigger's secondary where it is another
		(the plasma pistol's charged bolt, the laser's beam) */
		if (secondary >= 0 && secondary < count && secondary != primary)
		{
			w->second_barrel_index = secondary;
			h3w_barrel_projectile_read(cache, block + H3W_BARREL_SIZE * (unsigned long)secondary, w, 1);
		}
	}
	/* its melee: the pyramid and its strike's damage; a sword kind's lunge
	(Halo 2's rule, h2_weapons.c: at the aim assist's target within the
	autoaim angle and range) and the lunge's damage */
	for (i = 0; i < 3; i++)
		w->melee_pyramid[i] = h3_cache_readf(cache, address + H3W_WEAP_MELEE_PYRAMID + 4 * (unsigned long)i);
	{
		char category[32];

		w->hit_tags[0] = w->hit_tags[1] = NONE;
		w->response_tags[0] = w->response_tags[1] = NONE;
		w->lunge_hit[0] = w->lunge_hit[1] = w->lunge_hit[2] = w->lunge_hit[3] = 0.0f;
		h3w_damage_read(cache, h3_cache_reference(cache, address + H3W_WEAP_MELEE_DAMAGE), w->melee_hit, &w->hit_flags[0], category,
			sizeof(category));
		h3w_hit_spartan_read(cache, h3_cache_reference(cache, address + H3W_WEAP_MELEE_DAMAGE), w->h3->hit_spartan[0]);
		h3_damage_response_read(cache, h3_cache_reference(cache, address + H3W_WEAP_MELEE_DAMAGE), &w->h3->hit_response[0]);
		/* (h3pc7) an AI's only weapon of no melee of its own - the Hunter's
		cannon - strikes with its holder's: the biped's unit melee damage
		(bipd 0x1A8 in the MCC maps, the kit's 0x1D8: the Hunter's
		hunter_charge_first_melee), the biped the one of its character's
		folder (objects\characters\hunter\hunter) */
		if (h2w_kinds[w->kind].ai_only && h3_cache_reference(cache, address + H3W_WEAP_MELEE_DAMAGE) == NONE &&
			!(getenv("HALO_H3_HUNTER_CANNON") && !atoi(getenv("HALO_H3_HUNTER_CANNON"))))
		{
			char biped[160];
			char const *path = h3w_kinds[w->h3->h3_kind].h3, *folder = strstr(path, "\\characters\\");
			struct h3_cache_tag b, j;
			long biped_tag = NONE, jpt = NONE;

			if (folder)
			{
				char const *name = folder + strlen("\\characters\\"), *end = strchr(name, '\\');

				if (end)
				{
					snprintf(biped, sizeof(biped), "%.*s%.*s", (int)(end + 1 - path), path, (int)(end - name), name);
					biped_tag = h3_cache_find_tag(cache, 'bipd', biped);
				}
			}
			if (biped_tag != NONE && h3_cache_tag_get(cache, biped_tag, &b) && b.address)
				jpt = h3_cache_reference(cache, b.address + 0x1A8);
			if (jpt != NONE && h3_cache_tag_get(cache, jpt, &j) && j.group_tag == 'jpt!')
			{
				h3w_damage_read(cache, jpt, w->melee_hit, &w->hit_flags[0], category, sizeof(category));
				h3w_hit_spartan_read(cache, jpt, w->h3->hit_spartan[0]);
				h3_damage_response_read(cache, jpt, &w->h3->hit_response[0]);
				platform_log("h3 weapons: %s: its melee its holder's (%s): %s, %.0f..%.0f", w->h3->h3_name, biped,
					h3_cache_tag_name(cache, jpt), w->melee_hit[1], w->melee_hit[2]);
			}
		}
		if (h2w_kinds[w->kind].sword)
		{
			h3w_damage_read(cache, h3_cache_reference(cache, address + H3W_WEAP_LUNGE_DAMAGE), w->lunge_hit, &w->hit_flags[1], category,
				sizeof(category));
			h3w_hit_spartan_read(cache, h3_cache_reference(cache, address + H3W_WEAP_LUNGE_DAMAGE), w->h3->hit_spartan[1]);
			h3_damage_response_read(cache, h3_cache_reference(cache, address + H3W_WEAP_LUNGE_DAMAGE), &w->h3->hit_response[1]);
			w->lunge_angle = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM);
			w->lunge_range = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 4);
		}
	}
	w->zoom_levels = h3_cache_read16(cache, address + H3W_WEAP_ZOOM_LEVELS);
	w->zoom[0] = h3_cache_readf(cache, address + H3W_WEAP_ZOOM);
	w->zoom[1] = h3_cache_readf(cache, address + H3W_WEAP_ZOOM + 4);
	w->autoaim[0] = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM);
	w->autoaim[1] = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 4);
	w->magnetism[0] = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 0xC);
	w->magnetism[1] = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 0x10);
	/* (Halo 3's weapons have no deviation angle: a round turns toward the
	target by the autoaim's strength alone and never past the autoaim angle,
	which is what this engine takes for one written as 0 - not the stand-in's
	own. And the distances from which the autoaim and the magnetism fall off,
	Halo 3's own - this engine's are half their ranges, which is Halo 3's on
	most weapons but not the battle rifle's 10.5 of 17, the plasma pistol's 9
	of 13.5 or the needler's 12 of 14: h3_spec_weapons.c) */
	w->deviation = 0.0f;
	{
		void h3_spec_aim_falloff_note(char const *made_name, real autoaim_start, real magnetism_start, unsigned long secondary_flags);
		/* (and its secondary flags, the word after its flags: bit 0 its magnetism only zoomed - h3_spec_weapons.c) */
		unsigned long secondary = h3_cache_read32(cache, address + H3W_WEAP_FLAGS + 4);

		h3_spec_aim_falloff_note(w->name, h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 8),
			h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 0x14), secondary);
		if (secondary & 1)
			platform_log("h3 weapons: %s: its magnetism only zoomed (secondary flags %lx)", w->h3->h3_name, secondary);
	}
	/* its movement penalties: when they count (0 always, 1 zoomed, 2 zoomed or reloading) and the share of the forward
	and the sideways throttle they take - the carried turrets' and the missile pod's 0.4, none on the others. Values
	that are no share are left out */
	w->movement_penalized = h3_cache_read16(cache, address + H3W_WEAP_AUTOAIM + 0x30);
	w->movement_penalty[0] = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 0x34);
	w->movement_penalty[1] = h3_cache_readf(cache, address + H3W_WEAP_AUTOAIM + 0x38);
	if (w->movement_penalized < 0 || w->movement_penalized > 2 || !(w->movement_penalty[0] >= 0.0f && w->movement_penalty[0] <= 1.0f) ||
		!(w->movement_penalty[1] >= 0.0f && w->movement_penalty[1] <= 1.0f))
	{
		platform_log("h3 weapons: %s: movement penalty %d %g %g is no share of the throttle: none", w->name, (int)w->movement_penalized,
			w->movement_penalty[0], w->movement_penalty[1]);
		w->movement_penalized = 0;
		w->movement_penalty[0] = w->movement_penalty[1] = 0.0f;
	}
	else if (w->movement_penalty[0] > 0.0f || w->movement_penalty[1] > 0.0f)
		platform_log("h3 weapons: %s: movement penalty %.2f forward, %.2f sideways (mode %d)", w->name, w->movement_penalty[0],
			w->movement_penalty[1], (int)w->movement_penalized);
	w->ready_time = 0.0f;
	w->ground_scale = 0.0f;
	snprintf(h3->class_name, sizeof(h3->class_name), "%s", h3_cache_string(cache, h3_cache_read32(cache, address + H3W_WEAP_CLASS)));
	/* (a melee weapon's label its class's: the player graphs' sword and
	hammer classes have no weapon type of their own) */
	snprintf(h3->label, sizeof(h3->label), "%s",
		h2w_kinds[w->kind].sword ? h3->class_name : h3_cache_string(cache, h3_cache_read32(cache, address + H3W_WEAP_LABEL)));
}

/* the arms Halo 3 holds a player's first-person weapon in: the globals'
player representation's hands (2 a multiplayer Spartan, 3 an Elite:
h3_cache_player_hands). An Editing Kit map can name its own - Hugetowers'
Spartan's are mp_masterchief_lite's fp_lite, which no name below finds.
NONE: none there, or an ODST map (its globals are not read here) */
H2_ALIGN static long h3w_representation_hands(struct h3_cache *cache, long representation)
{
	if (h3w_object_shift(cache))
		return NONE;
	return h3_cache_player_hands(cache, representation);
}

/* a multiplayer map's Elite's first-person arms (its render model's tag: the
globals' Elite's, else the stock name), NONE: the map has none, or its
players' models are not made (h3_players.inc) */
H2_ALIGN static long h3w_elite_arms(struct h3_cache *cache)
{
#if !defined(HALO_GXM_NULL)
	char const *models = getenv("HALO_H3_PLAYER_MODELS"), *setting = getenv("HALO_H3_ELITE_FIRST_PERSON");

	if ((models && !atoi(models)) || (setting && !atoi(setting)))
		return NONE;
	{
		long arms = h3w_representation_hands(cache, 3);

		return arms != NONE ? arms : h3_cache_find_tag(cache, 'mode', "objects\\characters\\elite\\mp_elite\\fp\\fp");
	}
#else
	(void)cache;
	return NONE;
#endif
}

/* (the level's pixel pack) a first-person graph as made: the memo's key
the graph tag, the model's nodes it is made on and the settings its maker
reads; the memo holds what the graph's read and making read of the map
(h3_cache_record_begin's notes and their sum), whether it was made, the
graph as made and each animation's defaults and frames. A make that finds
the key and reads the same bytes at the notes opens no animation data: the
graph is the memo's, its animations' bytes left in the pack and read as it
is written (h2w_graph_write) */
enum { H3W_GRAPH_MEMO_MAGIC = 0x72673368 };    /* 'h3gr' */

/* a graph as the pack holds it: every field at a fixed width, little-endian,
no pointer (an animation's defaults and frames follow it) - the same bytes
on every build. A node (chars and shorts) lies alike on every build */
enum
{
	H3W_GRAPH_ANIMATION_BYTES = 32 + 4 * 2 + 6 * 4 + 4 + 4 + 2 + 4 + 4 + 9 * 2,
	H3W_GRAPH_BYTES = 4 + H2W_MAXIMUM_GRAPH_NODES * (32 + 4 * 2) + 4 + 4 + H2W_MAXIMUM_ANIMATIONS * H3W_GRAPH_ANIMATION_BYTES +
		2 * 2 * H2W_FIRST_PERSON_SLOTS + 2 * 4 * 4 + 1 + 4 + 2 * 32,
};

#include "pack_record.h"

#define H3W_GET16(p) ((short)(unsigned short)pack_get(p, 2))
#define H3W_GET32(p) ((long)(int)(unsigned int)pack_get(p, 4))

H2_ALIGN static void h3w_graph_put(struct h2w_graph const *g, unsigned char *out)
{
	unsigned char *p = out;
	long i, k;

	pack_put(&p, (unsigned long)g->node_count & 0xFFFFFFFFUL, 4);
	for (i = 0; i < H2W_MAXIMUM_GRAPH_NODES; i++)
	{
		pack_put_string(&p, g->nodes[i].name, 32);
		pack_put(&p, (unsigned short)g->nodes[i].parent, 2);
		pack_put(&p, (unsigned short)g->nodes[i].child, 2);
		pack_put(&p, (unsigned short)g->nodes[i].sibling, 2);
		pack_put(&p, (unsigned short)g->nodes[i].source, 2);
	}
	pack_put(&p, (unsigned long)g->source_count & 0xFFFFFFFFUL, 4);
	pack_put(&p, (unsigned long)g->animation_count & 0xFFFFFFFFUL, 4);
	for (i = 0; i < H2W_MAXIMUM_ANIMATIONS; i++)
	{
		struct h2w_animation const *a = &g->animations[i];

		pack_put_string(&p, a->name, 32);
		pack_put(&p, (unsigned short)a->type, 2);
		pack_put(&p, (unsigned short)a->frame_count, 2);
		pack_put(&p, (unsigned short)a->frame_size, 2);
		pack_put(&p, (unsigned short)a->node_count, 2);
		for (k = 0; k < 2; k++)
			pack_put(&p, a->translation_flags[k] & 0xFFFFFFFFUL, 4);
		for (k = 0; k < 2; k++)
			pack_put(&p, a->rotation_flags[k] & 0xFFFFFFFFUL, 4);
		for (k = 0; k < 2; k++)
			pack_put(&p, a->scale_flags[k] & 0xFFFFFFFFUL, 4);
		pack_put(&p, a->default_size & 0xFFFFFFFFUL, 4);
		pack_put(&p, a->frame_bytes & 0xFFFFFFFFUL, 4);
		pack_put(&p, (unsigned short)a->next, 2);
		pack_put_float(&p, a->weight);
		pack_put_float(&p, a->normalized_weight);
		pack_put(&p, (unsigned short)a->parent, 2);
		pack_put(&p, (unsigned short)a->key_frame, 2);
		pack_put(&p, (unsigned short)a->second_key_frame, 2);
		pack_put(&p, (unsigned short)a->interrupt_frame, 2);
		pack_put(&p, (unsigned short)a->slot, 2);
		pack_put(&p, (unsigned short)a->set, 2);
		pack_put(&p, (unsigned short)a->sound, 2);
		pack_put(&p, (unsigned short)a->sound_frame, 2);
		pack_put(&p, (unsigned short)a->graph_sound, 2);
	}
	for (i = 0; i < 2; i++)
	{
		for (k = 0; k < H2W_FIRST_PERSON_SLOTS; k++)
			pack_put(&p, (unsigned short)g->slots[i][k], 2);
	}
	for (i = 0; i < 2; i++)
	{
		for (k = 0; k < 4; k++)
			pack_put_float(&p, g->pitch_and_turn_screen[i][k]);
	}
	pack_put(&p, g->dual != 0, 1);
	pack_put(&p, (unsigned long)g->sound_count & 0xFFFFFFFFUL, 4);
	for (k = 0; k < 32; k++)
		pack_put(&p, (unsigned short)g->sounds[k], 2);
}

/* (its animations' defaults and frames NULL, their memos 0) */
H2_ALIGN static void h3w_graph_get(unsigned char const *in, struct h2w_graph *g)
{
	unsigned char const *p = in;
	long i, k;

	memset(g, 0, sizeof(*g));
	g->node_count = H3W_GET32(&p);
	for (i = 0; i < H2W_MAXIMUM_GRAPH_NODES; i++)
	{
		memcpy(g->nodes[i].name, p, 32), p += 32;
		g->nodes[i].name[31] = 0;
		g->nodes[i].parent = H3W_GET16(&p);
		g->nodes[i].child = H3W_GET16(&p);
		g->nodes[i].sibling = H3W_GET16(&p);
		g->nodes[i].source = H3W_GET16(&p);
	}
	g->source_count = H3W_GET32(&p);
	g->animation_count = H3W_GET32(&p);
	for (i = 0; i < H2W_MAXIMUM_ANIMATIONS; i++)
	{
		struct h2w_animation *a = &g->animations[i];

		memcpy(a->name, p, 32), p += 32;
		a->name[31] = 0;
		a->type = H3W_GET16(&p);
		a->frame_count = H3W_GET16(&p);
		a->frame_size = H3W_GET16(&p);
		a->node_count = H3W_GET16(&p);
		for (k = 0; k < 2; k++)
			a->translation_flags[k] = (unsigned long)pack_get(&p, 4);
		for (k = 0; k < 2; k++)
			a->rotation_flags[k] = (unsigned long)pack_get(&p, 4);
		for (k = 0; k < 2; k++)
			a->scale_flags[k] = (unsigned long)pack_get(&p, 4);
		a->default_size = (unsigned long)pack_get(&p, 4);
		a->frame_bytes = (unsigned long)pack_get(&p, 4);
		a->next = H3W_GET16(&p);
		a->weight = pack_get_float(&p);
		a->normalized_weight = pack_get_float(&p);
		a->parent = H3W_GET16(&p);
		a->key_frame = H3W_GET16(&p);
		a->second_key_frame = H3W_GET16(&p);
		a->interrupt_frame = H3W_GET16(&p);
		a->slot = H3W_GET16(&p);
		a->set = H3W_GET16(&p);
		a->sound = H3W_GET16(&p);
		a->sound_frame = H3W_GET16(&p);
		a->graph_sound = H3W_GET16(&p);
	}
	for (i = 0; i < 2; i++)
	{
		for (k = 0; k < H2W_FIRST_PERSON_SLOTS; k++)
			g->slots[i][k] = H3W_GET16(&p);
	}
	for (i = 0; i < 2; i++)
	{
		for (k = 0; k < 4; k++)
			g->pitch_and_turn_screen[i][k] = pack_get_float(&p);
	}
	g->dual = (boolean)pack_get(&p, 1);
	g->sound_count = H3W_GET32(&p);
	for (k = 0; k < 32; k++)
		g->sounds[k] = H3W_GET16(&p);
}

H2_ALIGN static void h3w_graph_key(unsigned char *key, struct h3_cache *cache, long jmad, struct h2w_model const *model)
{
	struct h3w_memo_hash h;
	long n;

	h.a = 14695981039346656037ULL;
	h.b = 0x84222325CBF29CE4ULL;
	h3w_memo_string(&h, "h3 first-person graph");
	h3w_memo_number(&h, H3W_PIECE_MEMO_VERSION);
	/* (the graph's bytes as the pack holds them: the same on every build) */
	h3w_memo_number(&h, H3W_GRAPH_BYTES);
	h3w_memo_string(&h, h3_cache_tag_name(cache, jmad));
	h3w_memo_number(&h, jmad);
	h3w_memo_number(&h, h3_cache_is_x360(cache));
	h3w_memo_string(&h, getenv("HALO_H3_AMMUNITION_STILL"));
	h3w_memo_string(&h, getenv("HALO_H3_AMMUNITION_ANIMATION"));
	h3w_memo_string(&h, getenv("HALO_H3_GRAPH_INHERIT"));
	h3w_memo_number(&h, model->node_count);
	for (n = 0; n < model->node_count; n++)
	{
		struct h2w_node const *o = &model->nodes[n];

		h3w_memo_name(&h, o->name, sizeof(o->name));
		h3w_memo_number(&h, o->parent);
		h3w_memo_bytes(&h, o->translation, sizeof(o->translation));
		h3w_memo_bytes(&h, o->rotation, sizeof(o->rotation));
		h3w_memo_bytes(&h, &o->scale, sizeof(o->scale));
		h3w_memo_bytes(&h, o->inverse, sizeof(o->inverse));
	}
	h3w_memo_key(&h, key);
}

/* (a pack read) the graph of key from the pack: TRUE if the pack has it and
its notes read the same bytes now - *graph the graph, or NULL if it was not
made */
/* (side, side_size: what the graph's maker set besides the graph - a
vehicle's, h3v_graph_memo -, read back from the memo; NULL and 0 none) */
H2_ALIGN static boolean h3w_graph_take_side(struct h3_cache *cache, unsigned char const *key, struct h2w_graph **graph, void *side,
	unsigned long side_size)
{
	struct h3_pixel_memo memo;
	unsigned int words[8];
	unsigned long notes_bytes, at;
	struct h3_cache_note *notes;
	unsigned long long sum;
	struct h2w_graph *g;
	long i, count;
	boolean good;

	*graph = NULL;
	if (!h3_level_piece_memo_take(key, &memo) || memo.aux_size < sizeof(words))
		return FALSE;
	memcpy(words, memo.aux, sizeof(words));
	count = (long)words[1];
	notes_bytes = (unsigned long)count * sizeof(*notes);
	if (words[0] != H3W_GRAPH_MEMO_MAGIC || count < 0 || words[5] != (words[4] ? 0 : (unsigned int)H3W_GRAPH_BYTES) ||
		words[7] != side_size || memo.size != notes_bytes + words[5] + words[6] + words[7])
	{
		return FALSE;
	}
	notes = malloc(notes_bytes + 1);
	good = notes && h3_level_pixel_memo_read(memo.pack_offset, notes_bytes, notes);
	if (good)
	{
		sum = h3_cache_record_sum(cache, notes, count);
		good = (unsigned long)(sum & 0xFFFFFFFFUL) == words[2] && (unsigned long)(sum >> 32) == words[3];
	}
	free(notes);
	if (!good)
	{
		h3w_memo.refused++;
		platform_log("h3 weapons: %s: the level's pixel pack's graph is not this map's: made", memo.name);
		return FALSE;
	}
	h3w_memo.proven++;
	if (side_size && !h3_level_pixel_memo_read(memo.pack_offset + memo.size - side_size, side_size, side))
		return FALSE;
	if (words[4])
		return TRUE;
	g = malloc(sizeof(*g));
	{
		unsigned char *held = g ? malloc(H3W_GRAPH_BYTES) : NULL;

		if (!held || !h3_level_pixel_memo_read(memo.pack_offset + notes_bytes, H3W_GRAPH_BYTES, held))
		{
			free(held);
			free(g);
			return FALSE;
		}
		h3w_graph_get(held, g);
		free(held);
	}
	at = memo.pack_offset + notes_bytes + H3W_GRAPH_BYTES;
	for (i = 0; i < g->animation_count && i < H2W_MAXIMUM_ANIMATIONS; i++)
	{
		struct h2w_animation *a = &g->animations[i];

		a->defaults = NULL;
		a->frames = NULL;
		a->memo = MODEL_PART_MEMO_TAKEN;
		a->memo_offset = at;
		at += a->default_size + a->frame_bytes;
	}
	if (at + side_size != memo.pack_offset + memo.size)
	{
		free(g);
		return FALSE;
	}
	memcpy(g->memo_key, key, sizeof(g->memo_key));
	h3w_memo.pieces_taken++;
	h3w_memo.taken_bytes += words[6];
	*graph = g;
	return TRUE;
}

H2_ALIGN static boolean h3w_graph_take(struct h3_cache *cache, unsigned char const *key, struct h2w_graph **graph)
{
	return h3w_graph_take_side(cache, key, graph, NULL, 0);
}

/* (a pack written) a graph just made (NULL: none) under the recording, noted;
side_size bytes at side after it (h3w_graph_take_side's) */
H2_ALIGN static void h3w_graph_note_side(struct h3_cache *cache, unsigned char const *key, char const *name, struct h2w_graph *graph,
	void const *side, unsigned long side_size)
{
	struct h3_cache_note *notes = NULL;
	long count = 0, i;
	unsigned long long sum = 0;
	unsigned int words[8];
	unsigned long data = 0, notes_bytes, at;
	unsigned char *bytes;
	struct h3_pixel_memo memo;

	if (!h3_cache_record_end(cache, &notes, &count, &sum))
	{
		free(notes);
		return;
	}
	for (i = 0; graph && i < graph->animation_count; i++)
		data += graph->animations[i].default_size + graph->animations[i].frame_bytes;
	notes_bytes = (unsigned long)count * sizeof(*notes);
	bytes = malloc(notes_bytes + (graph ? H3W_GRAPH_BYTES : 0) + data + side_size + 4);
	if (!bytes)
	{
		free(notes);
		return;
	}
	if (notes_bytes)
		memcpy(bytes, notes, notes_bytes);
	at = notes_bytes;
	if (graph)
	{
		h3w_graph_put(graph, bytes + at);
		at += H3W_GRAPH_BYTES;
		for (i = 0; i < graph->animation_count; i++)
		{
			struct h2w_animation *a = &graph->animations[i];

			if (a->default_size)
				memcpy(bytes + at, a->defaults, a->default_size);
			at += a->default_size;
			if (a->frame_bytes)
				memcpy(bytes + at, a->frames, a->frame_bytes);
			at += a->frame_bytes;
			a->memo = MODEL_PART_MEMO_NOTED;
			a->memo_sum = h2w_animation_sum(a);
		}
		memcpy(graph->memo_key, key, sizeof(graph->memo_key));
	}
	if (side_size)
		memcpy(bytes + at, side, side_size);
	at += side_size;
	memset(&memo, 0, sizeof(memo));
	snprintf(memo.name, sizeof(memo.name), "%s", name ? name : "");
	memo.size = at;
	words[0] = H3W_GRAPH_MEMO_MAGIC;
	words[1] = (unsigned int)count;
	words[2] = (unsigned int)(sum & 0xFFFFFFFFUL);
	words[3] = (unsigned int)(sum >> 32);
	words[4] = graph == NULL;
	words[5] = graph ? (unsigned int)H3W_GRAPH_BYTES : 0;
	words[6] = (unsigned int)data;
	words[7] = (unsigned int)side_size;
	memo.aux_size = sizeof(words);
	memcpy(memo.aux, words, sizeof(words));
	h3_level_piece_memo_note(key, &memo, bytes);
	free(bytes);
	free(notes);
}

H2_ALIGN static void h3w_graph_note(struct h3_cache *cache, unsigned char const *key, char const *name, struct h2w_graph *graph)
{
	h3w_graph_note_side(cache, key, name, graph, NULL, 0);
}

/* a first-person graph read and made on model (jmad: the graph with its
animations), or taken from the level's pack; NULL (and why) if it cannot be */
H2_ALIGN static struct h2w_graph *h3w_first_person_graph(struct h3_cache *cache, long jmad, struct h2w_model const *model, char *why,
	long why_size)
{
	struct h2_graph_source source;
	struct h3_animation_source *opened;
	struct h2w_graph *graph = NULL;
	unsigned char key[16];
	int memo = h3_level_piece_memo_mode();
	boolean recording;

	if (memo)
		h3w_graph_key(key, cache, jmad, model);
	if (memo == 1 && h3w_graph_take(cache, key, &graph))
	{
		if (!graph)
			snprintf(why, (size_t)why_size, "as the level's pixel pack's graph found");
		return graph;
	}
	recording = memo == 2 && h3_cache_record_begin(cache);
	opened = h3_animation_source_open(cache, jmad, &source, why, why_size);
	if (opened)
	{
		graph = h3w_graph_make(&source, jmad, model);
		h3_animation_source_close(opened);
	}
	if (recording)
		h3w_graph_note(cache, key, h3_cache_tag_name(cache, jmad), graph);
	return graph;
}

/* a first-person set: a pair of arms and the weapon's own first-person model as one model, and the graph played on it;
FALSE if the model could not be read */
H2_ALIGN static boolean h3w_first_person_make(struct build *build, struct h3_cache *cache, char const *name, long arms, long fp_model, long jmad,
	struct h2w_model *model, struct h2w_graph **graph)
{
	char why[160];

	if (arms == NONE || fp_model == NONE || jmad == NONE ||
		!h3w_model_add_look(build, model, cache, arms, NULL, NULL, NULL, h3w_arms_node_limit(cache, fp_model)) ||
		!h3w_model_add(build, model, cache, fp_model, NULL, NULL))
	{
		return FALSE;
	}
	why[0] = 0;
	jmad = h3_animation_graph_with_animations(cache, jmad);
	*graph = h3w_first_person_graph(cache, jmad, model, why, sizeof(why));
	if (!*graph && why[0])
		platform_log("h3 weapons: %s: its first-person graph not opened: %s", name, why);
	if (*graph)
		h2w_model_finish(build, model);
	return TRUE;
}

/* Halo 3's weapon of a kind made on the stand-in the Halo 2 weapon of its
collection is made on; NULL if it cannot be */
H2_ALIGN static struct h2w_weapon *h3w_weapon_make(struct build *build, struct h3_cache *cache, long h3_kind, long kind)
{
	static char const *const arms_names[] = H3W_ARMS_MODES;
	struct h3_cache_tag t, hlmt;
	struct h2w_weapon *w;
	long tag = h3_cache_find_tag(cache, 'weap', h3w_kinds[h3_kind].h3), count, i;
	unsigned long block;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !(w = calloc(1, sizeof(*w))))
		return NULL;
	w->h3 = calloc(1, sizeof(*w->h3));
	if (!w->h3)
	{
		free(w);
		return NULL;
	}
	w->kind = kind;
	w->h3->h3_kind = h3_kind;
	w->h3->hit_spartan[0][0] = w->h3->hit_spartan[0][1] = w->h3->hit_spartan[1][0] = w->h3->hit_spartan[1][1] = -1.0f;
	w->h2_tag = NONE;
	w->base_weapon = NONE;
	w->ammo_tag = w->ammo_slot = NONE;
	w->light_tag = w->light_slot = NONE;
	w->damage_tag = w->hit_tags[0] = w->hit_tags[1] = NONE;
	w->barrel_index = w->second_barrel_index = NONE;
	h2w_model_begin(&w->ammo_model);
	h3w_projectile_read(cache, NONE, &w->projectiles[0]);
	h3w_projectile_read(cache, NONE, &w->projectiles[1]);
	snprintf(w->h3->h3_name, sizeof(w->h3->h3_name), "%s", tag_short_name(h3w_kinds[h3_kind].h3));
	/* (its own name: the Halo 2 weapon of the collection is read again at
	load by its name - h2_weapon_fields_map_loaded - which must not find
	this one) */
	snprintf(w->name, sizeof(w->name), "h3_%s", w->h3->h3_name);
	h2w_model_begin(&w->world);
	h2w_model_begin(&w->first_person);
	h2w_model_begin(&w->first_person_elite);
	/* the world model: its hlmt's render model */
	if (h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + H3W_WEAP_MODEL), &hlmt) && hlmt.group_tag == 'hlmt')
	{
		if (h3w_model_add(build, &w->world, cache, h3_cache_reference(cache, hlmt.address), NULL, NULL))
			h2w_model_finish(build, &w->world);
	}
	/* the first-person model and graph: the Spartan's arms and the weapon's
	own first-person model as one, the Spartan's graph for it */
	if (h3_cache_block(cache, t.address + H3W_WEAP_FIRST_PERSON, H3W_FIRST_PERSON_SIZE, &count, &block) && count > 0)
	{
		long fp_model = h3_cache_reference(cache, block);
		long jmad = h3_cache_reference(cache, block + 0x10);
		long arms = h3w_representation_hands(cache, 2);

		for (i = 0; i < (long)(sizeof(arms_names) / sizeof(arms_names[0])) && arms == NONE; i++)
			arms = h3_cache_find_tag(cache, 'mode', arms_names[i]);
		if (!h3w_first_person_make(build, cache, w->name, arms, fp_model, jmad, &w->first_person, &w->graph))
			platform_log("h3 weapons: %s: no first-person arms, model or graph (%ld %ld %ld)", w->name, arms, fp_model, jmad);
		/* (the second of the block, the Elite's: his own arms and the graph made for them - on a map whose players may
		be Elites, h3_players.inc) */
		if (count > 1 && h3w_elite_arms(cache) != NONE)
		{
			fp_model = h3_cache_reference(cache, block + H3W_FIRST_PERSON_SIZE);
			jmad = h3_cache_reference(cache, block + H3W_FIRST_PERSON_SIZE + 0x10);
			if (h3w_first_person_make(build, cache, w->name, h3w_elite_arms(cache), fp_model, jmad, &w->first_person_elite, &w->graph_elite) &&
				w->graph_elite)
			{
				platform_log("h3 weapons: %s: the Elite's first person: %ld nodes, %ld animations", w->name,
					w->first_person_elite.node_count, w->graph_elite->animation_count);
			}
			else
			{
				platform_log("h3 weapons: %s: the Elite's first person not made: the Spartan's", w->name);
				w->first_person_elite.model = NONE;
			}
		}
	}
	h3w_weapon_values_read(cache, t.address, w);
	/* (a melee weapon's strike explosion: the gravity hammer's) */
	if (h2w_kinds[kind].sword)
		h3w_area_damage_find(cache, h3w_kinds[h3_kind].h3, w->h3);
	/* its firing effects: the stand-in's, its sound kept (Halo 3's sounds
	are not read yet) */
	w->firing_effect_count = 1;
	w->firing_sounds[0] = H2W_SOUND_KEEP;
	w->firing_sounds[1] = NONE;
	platform_log("h3 weapons: %s: world model %ld (%ld nodes, %ld markers), first person %ld (%ld nodes, %ld markers), graph %s; "
		"label %s (class %s), flags %lx%s; magazine %d/%d/%d (reserve %d, reloaded %d), %.1f rounds a second, shots a fire %d, recovery %.2f s, "
		"behavior %d, error %.3f..%.3f deg (minimum %.3f, rise %.2f fall %.2f), zoom %d x%.1f..%.1f, autoaim %.1f deg %.1f, "
		"magnetism %.1f deg %.1f, projectile %.0f..%.0f wu/s range %.0f, damage %.1f..%.1f (%s, flags %lx), heat %.2f a round "
		"(thresholds %.2f/%.2f, loss %.3f/s, overheated %.3f/s), age %.3f a round, melee %.0f (pyramid %.3f %.3f %.3f)",
		w->name, w->world.model, w->world.node_count, w->world.marker_count, w->first_person.model, w->first_person.node_count,
		w->first_person.marker_count, w->graph ? "made" : "none", w->h3->label, w->h3->class_name, w->h3->flags,
		(w->h2_flags & (1UL << 22)) ? " (dual wielded)" : "", w->rounds_loaded, w->rounds_initial, w->rounds_maximum,
		w->rounds_held, w->rounds_reloaded, w->rounds_per_second, (int)w->burst_shots, w->burst_recovery, (int)w->trigger_behavior,
		w->error_angle[0] * 57.29578f, w->error_angle[1] * 57.29578f, w->error_minimum * 57.29578f, w->error_times[0], w->error_times[1],
		(int)w->zoom_levels, w->zoom[0], w->zoom[1], w->autoaim[0] * 57.29578f, w->autoaim[1], w->magnetism[0] * 57.29578f, w->magnetism[1],
		w->projectile_velocity[0], w->projectile_velocity[1], w->projectile_range, w->damage[1], w->damage[2], w->h3->impact[0].category,
		w->damage_flags, w->heat_per_round, w->heat[0], w->heat[1], w->heat[4], w->heat[6], w->age_per_round, w->melee_hit[2],
		w->melee_pyramid[0], w->melee_pyramid[1], w->melee_pyramid[2]);
	/* (its first-person timings: each slot's first animation's frames and
	key frames - reload empty 7, full 8, ready 10, put away 11, melee 13 -,
	held alone and dual wielded) */
	if (w->graph)
	{
		static short const slots[] = { 7, 8, 10, 11, 13, 23, 24, 25 };
		char line[512];
		size_t at = 0;
		long s, set;

		for (set = 0; set < 2; set++)
		{
			for (s = 0; s < (long)(sizeof(slots) / sizeof(slots[0])); s++)
			{
				short a = w->graph->slots[set][slots[s]];

				if (a != NONE && at < sizeof(line) - 64)
					at += (size_t)snprintf(line + at, sizeof(line) - at, " %s%d:%s %d (key %d, %d)", set ? "dual " : "", (int)slots[s],
						w->graph->animations[a].name, (int)w->graph->animations[a].frame_count,
						(int)w->graph->animations[a].key_frame, (int)w->graph->animations[a].second_key_frame);
			}
		}
		line[at] = 0;
		platform_log("h3 weapon timings: %s: reload time %.2f s;%s", w->name, w->reload_time, line);
	}
	for (i = 0; i < 2; i++)
	{
		struct h3w_jpt const *js[4] = { &w->h3->detonation[i], &w->h3->attached[i], &w->h3->super_[i], &w->h3->attached_super[i] };
		static char const *const names[4] = { "detonation", "attached detonation", "super detonation", "attached super detonation" };
		long k;

		for (k = 0; k < 4; k++)
		{
			if (js[k]->valid)
			{
				platform_log("h3 weapons: %s: %s%s %s: radius %.2f..%.2f (core %.2f), damage %.0f / %.0f..%.0f, acceleration %.2f, flags %lx, "
					"side effect %d, %s", w->name, i ? "second barrel's " : "", names[k], js[k]->name, js[k]->radius[0], js[k]->radius[1],
					js[k]->radius[2], js[k]->damage[0], js[k]->damage[1], js[k]->damage[2], js[k]->acceleration, js[k]->flags,
					(int)js[k]->side_effect, js[k]->category);
			}
		}
	}
	if (w->second_barrel_index != NONE)
	{
		platform_log("h3 weapons: %s: second barrel %ld: %s%d shots a fire, heat %.2f age %.3f a round, projectile %.0f..%.0f wu/s range %.0f, "
			"impact damage %.1f..%.1f (%s, flags %lx, side effect %d); trigger %s: charging %.2f s, charged %.2f s, overcharged action %d, "
			"illumination %.2f, spew %.2f s%s", w->name, w->second_barrel_index, w->h3->fires_nothing[1] ? "fires no shot, " : "",
			(int)w->h3->shots[1], w->h3->heat[1], w->h3->age[1], w->projectiles[1].velocity[0], w->projectiles[1].velocity[1],
			w->projectiles[1].maximum_range, w->h3->impact[1].damage[1], w->h3->impact[1].damage[2], w->h3->impact[1].category,
			w->h3->impact[1].flags, (int)w->h3->impact[1].side_effect, w->h3->charges ? "charges" : "no charge", w->h3->charging_time,
			w->h3->charged_time, (int)w->h3->overcharged_action, w->h3->charged_illumination, w->h3->spew_time,
			w->h3->fires_nothing[0] ? "; the first barrel fires no shot" : "");
	}
	if (h2w_kinds[kind].sword)
	{
		platform_log("h3 weapons: %s: a melee weapon: lunge %.0f (flags %lx) within %.1f deg, %.1f units (its autoaim's, Halo 2's rule)%s",
			w->name, w->lunge_hit[2], w->hit_flags[1], w->lunge_angle * 57.29578f, w->lunge_range, w->h3->area.valid ? "" : "; no strike explosion");
		if (w->h3->area.valid)
		{
			platform_log("h3 weapons: %s: strike explosion %s: radius %.2f..%.2f (core %.2f), damage %.0f / %.0f..%.0f, acceleration %.2f, "
				"flags %lx, %s", w->name, w->h3->area.name, w->h3->area.radius[0], w->h3->area.radius[1], w->h3->area.radius[2],
				w->h3->area.damage[0], w->h3->area.damage[1], w->h3->area.damage[2], w->h3->area.acceleration, w->h3->area.flags,
				w->h3->area.category);
		}
	}
	return w;
}

/* ---------- private code: the grenades */

/* Halo 3's frag and plasma grenades on the kit's two (h2w_grenades' slots,
in their order: frag, plasma - Halo 2's made first, h2_weapons_gather,
replaced here): the thrown projectile's model (objects\weapons\grenade\
<name>\<name>: its hlmt's render model) in h2w.grenades[k], its values in
h2w.grenade_data[k] - the proj's flags, timer starts, arming, danger
radius, timer, air gravity, its detonation damage (radii, core, bounds,
acceleration) and its attached detonation's (the plasma grenade stuck) -
which h2w_grenades_write writes on the kit's grenade projectile; the Halo 2
tags NONE (the write's material modifiers, camera shake and flashes read
Halo 2's cache by tag: the kit's kept). On a Halo 3 multiplayer level its
spike (claymore_grenade) and firebomb grenades too, the third and fourth
types (h2w.grenades[2..3]: h3_weapons_extra_grenades below, h2_weapons.c's
h2w_extra_grenades_write) */
static boolean h3w_grenades_made;
H2_MAKE_STATE(h3w_grenades_made);
/* each made grenade's Halo 3 multipliers on the Spartan:
[grenade][explosion, stuck][shield, body], -1 none (h3w_spartan_multipliers) */
static float h3w_grenade_spartan[8][2][2];
/* (a kept level brings them back: h2_make_state.h) */
H2_MAKE_STATE(h3w_grenade_spartan);

/* Halo 3's globals' grenades block (MCC's matg layout, the 360's
translated: 0x41C, 0x34 each - maximum count 0, equipment 0x14, projectile
0x24): grenade type k's projectile path (NULL none) and maximum count */
H2_ALIGN static char const *h3w_globals_grenade(struct h3_cache *cache, long k, short *maximum)
{
	long globals = h3_cache_find_tag(cache, 'matg', NULL), count;
	unsigned long elements;
	struct h3_cache_tag t;

	*maximum = 0;
	if (globals == NONE || !h3_cache_tag_get(cache, globals, &t) || !t.address ||
		!h3_cache_block(cache, t.address + 0x41C, 0x34, &count, &elements) || k >= count)
	{
		return NULL;
	}
	*maximum = (short)h3_cache_read16(cache, elements + 0x34 * (unsigned long)k);
	return h3_cache_tag_name(cache, h3_cache_reference(cache, elements + 0x34 * (unsigned long)k + 0x24));
}

/* a grenade of no detonation damage of its own (Halo 3's firebomb: its
fire burns from the projectiles its detonation effect throws, which this
engine does not make): its explosion its equipment's detonation damage
(the globals' equipment of type k, eqip 0x124 in MCC's layout - Halo 3's
blast of a firebomb lying in the world), and its detonation's effect the
fire's - the first projectile its detonation effect throws (effe events
0x2C, 0x44 each, parts 0x20, 0x60 each, the part's tag 0x10), that
projectile's first attached effect (attachments 0xBC, 0x20 each) -,
h3_effects.inc's */
H2_ALIGN static void h3w_extra_grenade_fire(struct h3_cache *cache, unsigned long projectile, long k, struct h2w_extra_grenade *x,
	struct h3w_jpt *explosion)
{
	long globals = h3_cache_find_tag(cache, 'matg', NULL), count, effect, e;
	unsigned long elements, events;
	struct h3_cache_tag t;

	if (globals != NONE && h3_cache_tag_get(cache, globals, &t) && t.address &&
		h3_cache_block(cache, t.address + 0x41C, 0x34, &count, &elements) && k < count)
	{
		long equipment = h3_cache_reference(cache, elements + 0x34 * (unsigned long)k + 0x14);
		struct h3_cache_tag q;

		if (equipment != NONE && h3_cache_tag_get(cache, equipment, &q) && q.group_tag == 'eqip' && q.address)
			h3w_jpt_read(cache, h3_cache_reference(cache, q.address + 0x124), explosion);
	}
	effect = h3_cache_reference(cache, projectile + 0x148);
	if (effect == NONE)
		effect = h3_cache_reference(cache, projectile + 0x138);
	if (effect == NONE || !h3_cache_tag_get(cache, effect, &t) || !t.address ||
		!h3_cache_block(cache, t.address + 0x2C, 0x44, &count, &events))
	{
		return;
	}
	for (e = 0; e < count && !x->h3_detonation[0]; e++)
	{
		long part_count, p;
		unsigned long parts;

		if (!h3_cache_block(cache, events + 0x44 * (unsigned long)e + 0x20, 0x60, &part_count, &parts))
			continue;
		for (p = 0; p < part_count && !x->h3_detonation[0]; p++)
		{
			long thrown = h3_cache_reference(cache, parts + 0x60 * (unsigned long)p + 0x10), attachment_count, j;
			unsigned long attachments;
			struct h3_cache_tag u;

			if (thrown == NONE || !h3_cache_tag_get(cache, thrown, &u) || u.group_tag != 'proj' || !u.address ||
				!h3_cache_block(cache, u.address + 0xBC, 0x20, &attachment_count, &attachments))
			{
				continue;
			}
			for (j = 0; j < attachment_count; j++)
			{
				if (h3_cache_read32(cache, attachments + 0x20 * (unsigned long)j) == 'effe')
				{
					char const *n = h3_cache_tag_name(cache, h3_cache_reference(cache, attachments + 0x20 * (unsigned long)j));

					if (n && n[0])
					{
						snprintf(x->h3_detonation, sizeof(x->h3_detonation), "%s", n);
						break;
					}
				}
			}
		}
	}
	platform_log("h3 weapons: grenade %s: no detonation damage of its own: its equipment's (%s), its detonation the fire's effect (%s)",
		x->name, explosion->valid ? explosion->name : "none", x->h3_detonation[0] ? x->h3_detonation : "none");
}

H2_ALIGN static void h3_weapons_grenades_gather(struct build *build, struct h3_cache *cache)
{
	static char const *const names[H2W_GRENADE_MAXIMUM] =
	{
		"objects\\weapons\\grenade\\frag_grenade\\frag_grenade",
		"objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade",
		"objects\\weapons\\grenade\\claymore_grenade\\claymore_grenade",
		"objects\\weapons\\grenade\\firebomb_grenade\\projectiles\\firebomb_grenade",
	};
	long k, wanted = H2W_GRENADE_COUNT;

	h2w.extra_grenades = 0;
	/* (the spike and firebomb grenades: on a Halo 3 multiplayer level,
	where the globals list them. HALO_H3_EXTRA_GRENADES=0: none, as before) */
	/* (on a campaign level too - its globals list the same four,
	and Brutes throw spike grenades - unless
	HALO_H3_GREN1_CAMPAIGN=0) */
	if (h3w_level.on && (!h3_sandbox_mission_level || h3_gren1_on("CAMPAIGN")) &&
		!(getenv("HALO_H3_EXTRA_GRENADES") && !atoi(getenv("HALO_H3_EXTRA_GRENADES"))))
		wanted = H2W_GRENADE_MAXIMUM;
	for (k = 0; k < wanted; k++)
	{
		char const *name = names[k];
		long tag;
		short maximum = 0;

		/* (the frag's and plasma's maximum
		counts Halo 3's - its globals', 2 each -, written over the kit's.
		HALO_H3_GREN1_COUNTS=0: the kit's) */
		if (k < H2W_GRENADE_COUNT)
		{
			h2w.grenade_maximum[k] = 0;
			if (h3_gren1_on("COUNTS") && h3w_globals_grenade(cache, k, &maximum) && maximum > 0)
				h2w.grenade_maximum[k] = maximum;
		}
		if (k >= H2W_GRENADE_COUNT)
		{
			char const *listed = h3w_globals_grenade(cache, k, &maximum);

			if (!listed || !listed[0])
			{
				platform_log("h3 weapons: this map's globals list %ld grenade types: the spike and firebomb grenades are not in it, not made here", k);
				break;
			}
			name = listed;
			h2w_model_begin(&h2w.grenades[k]);
			memset(&h2w.grenade_data[k], 0, sizeof(h2w.grenade_data[k]));
			h2w.grenade_scale[k] = 0.0f;
		}
		tag = h3_cache_find_tag(cache, 'proj', name);
		struct h3_cache_tag t, hlmt;
		struct h2w_grenade_data *g = &h2w.grenade_data[k];
		struct h3w_jpt explosion, attached;
		unsigned long a;

		if (tag == NONE || !h3_cache_tag_get(cache, tag, &t))
		{
			platform_log("h3 weapons: grenade %s not found: %s", name, k < H2W_GRENADE_COUNT ? "Halo 2's stays" : "not made");
			if (k >= H2W_GRENADE_COUNT)
				break;
			continue;
		}
		a = t.address;
		/* its model */
		if (h3_cache_tag_get(cache, h3_cache_reference(cache, a + H3W_WEAP_MODEL), &hlmt) && hlmt.group_tag == 'hlmt')
		{
			struct h2w_model m;

			h2w_model_begin(&m);
			if (h3w_model_add(build, &m, cache, h3_cache_reference(cache, hlmt.address), NULL, NULL))
			{
				h2w_model_finish(build, &m);
				h2w.grenades[k] = m;
			}
		}
		/* its values */
		h3w_jpt_read(cache, h3_cache_reference(cache, a + H3W_PROJ_DETONATION_DAMAGE), &explosion);
		h3w_jpt_read(cache, h3_cache_reference(cache, a + H3W_PROJ_ATTACHED_DAMAGE), &attached);
		if (k >= H2W_GRENADE_COUNT)
		{
			struct h2w_extra_grenade *x = &h2w.extra_grenade[k - H2W_GRENADE_COUNT];

			if (h2w.grenades[k].model == NONE)
			{
				platform_log("h3 weapons: grenade %s: its model could not be made: not made", name);
				break;
			}
			memset(x, 0, sizeof(*x));
			snprintf(x->name, sizeof(x->name), "%s", tag_short_name(name));
			snprintf(x->h3_projectile, sizeof(x->h3_projectile), "%s", name);
			/* (its HUD pickup lines in Halo 3's words, h2_weapons.c) */
			h3_forge_ui_pickup_text(cache, x->name, x->pickup[0], (int)NUMBEROF(x->pickup[0]), x->pickup[1], (int)NUMBEROF(x->pickup[1]));
			x->maximum = maximum;
			/* (one that sticks - Halo 3's attached damage - a copy of the kit's
			plasma grenade, whose responses stick; else of the frag's) */
			x->base = attached.valid ? 1 : 0;
			/* (its material responses - proj 0x270, 0x40 each, the default
			response at 2 -: none a bounce (4, 5) or sticking (3) - the
			firebomb's -: it bursts where it lands) */
			{
				long response_count, e;
				unsigned long responses;

				x->detonates_on_impact = h3_cache_block(cache, a + 0x270 + h3w_object_shift(cache), 0x40, &response_count, &responses) &&
					response_count > 0;
				for (e = 0; x->detonates_on_impact && e < response_count; e++)
				{
					short response = (short)h3_cache_read16(cache, responses + 0x40 * (unsigned long)e + 2);

					if (response >= 3 && response <= 5)
						x->detonates_on_impact = FALSE;
				}
			}
			/* (no detonation damage of its own - the firebomb's: its fire burns
			from the projectiles its detonation throws, not made -: its item's
			detonation damage, eqip 0x124 (MCC's layout), Halo 3's blast of a
			firebomb lying in the world; and its detonation effect the fire's,
			its first thrown projectile's attachment (primary_loop)) */
			if (!explosion.valid)
			{
				h3w_extra_grenade_fire(cache, a, k, x, &explosion);
				/* (a thrown firebomb's own hit is its impact damage - 60 points on a
				Spartan's shield - and Halo 3 deals it only to what the grenade
				strikes: measured in the game, a firebomb that struck a Spartan took
				60 from him, and one that burst 0.11, 0.23 and 0.33 world units from
				a Spartan's body took nothing from him by it - the fire it throws
				does the rest. The equipment's blast, 37.5 out to 1.25, is a firebomb
				lying in the world set off, not one thrown. Its impact damage (proj
				0x1F0) has no radius on the disc; this engine's grenade deals its
				burst as an area, so the area is 0.05 about the point it struck: the
				body it touched and nothing beside it. HALO_H3_GREN1_FIREBOMB=0: the
				equipment's blast as before) */
				if (h3_gren1_on("FIREBOMB"))
				{
					struct h3w_jpt impact;

					if (h3w_jpt_read(cache, h3_cache_reference(cache, a + H3W_PROJ_IMPACT_DAMAGE), &impact))
					{
						impact.radius[0] = 0.04f;
						impact.radius[1] = 0.05f;
						impact.radius[2] = 0.04f;
						impact.damage[0] = impact.damage[1];
						explosion = impact;
						platform_log("h3 weapons: grenade %s: thrown, its impact damage %s (%.0f..%.0f, x%.2f/x%.2f on a Spartan) on what it strikes "
							"(within 0.05)", x->name, impact.name, impact.damage[0], impact.damage[1], impact.spartan[0], impact.spartan[1]);
					}
				}
			}
			h2w.extra_grenades = k - H2W_GRENADE_COUNT + 1;
			/* (what its detonation throws - the spike's shrapnel, the
			firebomb's fire - and the spike's sticking, h3_grenades.c) */
			h3_grenades_gather(cache, x->name, tag, h3w_object_shift(cache));
		}
		if (!explosion.valid)
		{
			platform_log("h3 weapons: grenade %s: no detonation damage: %s", tag_short_name(name), k < H2W_GRENADE_COUNT ?
				"Halo 2's values stay" : "the kit's values");
			continue;
		}
		memset(g, 0, sizeof(*g));
		g->valid = TRUE;
		g->flags = h3_cache_read32(cache, a + H3W_PROJ_FLAGS);
		g->timer_starts = h3_cache_read16(cache, a + H3W_PROJ_TIMER_STARTS);
		/* (Halo 3's "after first bounce off any surface", 3 - the firebomb's -:
		this engine has three, 3 none of them - the timer ran from the throw:
		its "after first bounce") */
		if (g->timer_starts == 3)
			g->timer_starts = 1;
		g->arming = h3_cache_readf(cache, a + H3W_PROJ_ARMING_TIME);
		g->danger_radius = h3_cache_readf(cache, a + H3W_PROJ_DANGER_RADIUS);
		g->timer[0] = h3_cache_readf(cache, a + H3W_PROJ_TIMER);
		g->timer[1] = h3_cache_readf(cache, a + H3W_PROJ_TIMER + 4);
		g->gravity_scale = h3_cache_readf(cache, a + H3W_PROJ_AIR_GRAVITY);
		/* (no material responses read: responses.count 0 keeps the stand-in's - 1.2.0's h2w_responses_write) */
		g->explosion.valid = TRUE;
		g->explosion.tag = NONE;
		g->explosion.radius[0] = explosion.radius[0];
		g->explosion.radius[1] = explosion.radius[1];
		g->explosion.core_radius = explosion.radius[2];
		g->explosion.damage_lower = explosion.damage[0];
		g->explosion.damage_upper[0] = explosion.damage[1];
		g->explosion.damage_upper[1] = explosion.damage[2];
		g->explosion.acceleration = explosion.acceleration;
		/* (its damage table multipliers on the Spartan, put
		into its loaded damage effects by h3_weapons_grenade_damage_apply) */
		if (k < (long)NUMBEROF(h3w_grenade_spartan))
		{
			h3w_grenade_spartan[k][0][0] = explosion.spartan[0];
			h3w_grenade_spartan[k][0][1] = explosion.spartan[1];
			h3w_grenade_spartan[k][1][0] = attached.valid ? attached.spartan[0] : -1.0f;
			h3w_grenade_spartan[k][1][1] = attached.valid ? attached.spartan[1] : -1.0f;
			platform_log("h3 weapons: grenade %ld %s: the Spartan's explosion x%.3g/x%.3g (shield/body), stuck x%.3g/x%.3g", k,
				tag_short_name(name), explosion.spartan[0], explosion.spartan[1], h3w_grenade_spartan[k][1][0], h3w_grenade_spartan[k][1][1]);
		}
		g->attached.valid = attached.valid;
		g->attached.tag = NONE;
		if (attached.valid)
		{
			g->attached.radius[0] = attached.radius[0];
			g->attached.radius[1] = attached.radius[1];
			g->attached.core_radius = attached.radius[2];
			g->attached.damage_lower = attached.damage[0];
			g->attached.damage_upper[0] = attached.damage[1];
			g->attached.damage_upper[1] = attached.damage[2];
			g->attached.acceleration = attached.acceleration;
		}
		h3w_grenades_made = TRUE;
		platform_log("h3 weapons: grenade %s: model %ld; flags %lx, timer starts %d, arming %.2f, danger radius %.2f, timer %.2f..%.2f, "
			"gravity %.2f; explosion %s radius %.2f..%.2f (core %.2f) damage %.0f / %.0f..%.0f acceleration %.2f%s%s", tag_short_name(name),
			h2w.grenades[k].model, g->flags, (int)g->timer_starts, g->arming, g->danger_radius, g->timer[0], g->timer[1], g->gravity_scale,
			explosion.name, explosion.radius[0], explosion.radius[1], explosion.radius[2], explosion.damage[0], explosion.damage[1],
			explosion.damage[2], explosion.acceleration, attached.valid ? "; attached " : "", attached.valid ? attached.name : "");
	}
}

/* Halo 3's powerups a multiplayer map places (its equipment palette): each
is this engine's powerup of the same effect - the blue one the active
camouflage, the red one the overshield - wearing Halo 3's model, as the frag
and plasma grenades wear theirs. The engine's powerup keeps its effect and
its time. HALO_H3_POWERUPS=0: this engine's own look, as before. Halo 3's
third powerup, the yellow one (a game type's custom traits: half again the
speed by default), is an equipment of its own, H3W_CUSTOM_POWERUP */
#define H3W_CUSTOM_POWERUP "objects\\multi\\powerups\\powerup_yellow\\powerup_yellow"

static struct
{
	char const *h3;            /* Halo 3's equipment */
	long kit;                  /* h2w_powerups' */
} const h3w_powerups[] =
{
	{ "objects\\multi\\powerups\\powerup_blue\\powerup_blue", 0 },
	{ "objects\\multi\\powerups\\powerup_red\\powerup_red", 1 },
};
#define H3W_POWERUP_COUNT ((long)(sizeof(h3w_powerups) / sizeof(h3w_powerups[0])))

H2_ALIGN static void h3_weapons_powerups_gather(struct build *build, struct h3_cache *cache)
{
	long k;

	if (!h3w_level.on || (getenv("HALO_H3_POWERUPS") && !atoi(getenv("HALO_H3_POWERUPS"))))
		return;
	/* the yellow one */
	{
		long tag = h3_cache_find_tag(cache, 'eqip', H3W_CUSTOM_POWERUP);
		struct h3_cache_tag t, hlmt;

		h2w_model_begin(&h2w.custom_powerup);
		if (tag != NONE && h3w_level_names(H3W_CUSTOM_POWERUP) && !(getenv("HALO_H3_POWERUP_CUSTOM") && !atoi(getenv("HALO_H3_POWERUP_CUSTOM"))) &&
			h3_cache_tag_get(cache, tag, &t) && t.address && h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + H3W_WEAP_MODEL), &hlmt) &&
			hlmt.group_tag == 'hlmt')
		{
			struct h2w_model m;

			h2w_model_begin(&m);
			if (h3w_model_add(build, &m, cache, h3_cache_reference(cache, hlmt.address), NULL, NULL) && h2w_model_finish(build, &m))
			{
				h2w.custom_powerup = m;
				platform_log("h3 weapons: powerup %s: made (model %ld)", H3W_CUSTOM_POWERUP, m.model);
			}
			else
				platform_log("h3 weapons: powerup %s: its model could not be made: left out", H3W_CUSTOM_POWERUP);
		}
	}
	for (k = 0; k < H3W_POWERUP_COUNT; k++)
	{
		long tag = h3_cache_find_tag(cache, 'eqip', h3w_powerups[k].h3);
		struct h3_cache_tag t, hlmt;
		struct h2w_model m;

		if (tag == NONE || !h3w_level_names(h3w_powerups[k].h3))
			continue;
		if (!h3_cache_tag_get(cache, tag, &t) || !t.address ||
			!h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + H3W_WEAP_MODEL), &hlmt) || hlmt.group_tag != 'hlmt')
		{
			platform_log("h3 weapons: powerup %s: no model: the engine's own look stays", h3w_powerups[k].h3);
			continue;
		}
		h2w_model_begin(&m);
		if (h3w_model_add(build, &m, cache, h3_cache_reference(cache, hlmt.address), NULL, NULL) && h2w_model_finish(build, &m))
		{
			h2w.powerups[h3w_powerups[k].kit] = m;
			h2w.powerup_scale[h3w_powerups[k].kit] = 0.0f;
			h2w.powerup_sound[h3w_powerups[k].kit] = NONE;
			h2w.powerup_keeps_reach[h3w_powerups[k].kit] = TRUE;
			platform_log("h3 weapons: powerup %s: Halo 3's model (%ld) on %s", h3w_powerups[k].h3, m.model, h2w_powerups[h3w_powerups[k].kit].ce);
		}
		else
			platform_log("h3 weapons: powerup %s: its model could not be made: the engine's own look stays", h3w_powerups[k].h3);
	}
}

/* (h3-gren1: h3_characters.c's AI grenade types) how many of Halo 3's
third and fourth grenade types (spike, firebomb) this level made: an AI's
type 2 + k is thrown as itself when k is under it */
long h3_weapons_extra_grenade_count(void)
{
	return h2w.extra_grenades;
}

/* whether the grenades are Halo 3's: h2_weapons_map_loaded then leaves
Halo 2's values unwritten over them */
H2_ALIGN static boolean h3_weapons_grenades_h3(void)
{
	return h3w_grenades_made || h3_weapons_on();
}

/* ---------- private code: h2_weapons.c's hooks */

/* whether a Halo 2 kind is not made because Halo 3's weapon takes its
collection (HALO_H3_WEAPONS) */
H2_ALIGN static boolean h3_weapons_replaces(long kind)
{
	long i;

	if (!h3_weapons_on())
		return FALSE;
	/* (an AI's only weapon - the Hunter's cannon - is Halo 3's on a Halo 3
	level alone: a Halo 2 level keeps its own) */
	if (h2w_kinds[kind].ai_only && !h3w_level.on)
		return FALSE;
	for (i = 0; i < H3W_KIND_COUNT; i++)
	{
		/* (a row of Halo 3's own, "h3_<collection>": it takes Halo 2's row of
		that collection's place too) */
		char const *own = !strncmp(h3w_kinds[i].collection, "h3_", 3) ? h3w_kinds[i].collection + 3 : h3w_kinds[i].collection;

		if (!strcmp(h3w_kinds[i].collection, h2w_kinds[kind].collection) || !strcmp(own, h2w_kinds[kind].collection))
			return TRUE;
	}
	return FALSE;
}

/* a weapon's animation label: Halo 3's weapon name where it is Halo 3's */
H2_ALIGN static char const *h3_weapons_label(struct h2w_weapon const *w)
{
	return w->h3 && w->h3->label[0] ? w->h3->label : h2w_kinds[w->kind].label;
}

/* the Halo 3 weapons gathered into h2w.weapons (after the Halo 2 kinds:
h2_weapons_gather) */
H2_ALIGN static void h3_weapons_gather(struct build *build)
{
	struct h3_cache *cache;
	char why[H3_CACHE_WHY_SIZE];
	long i;

	h3w_bitmaps.count = 0;
	h3w_grenades_made = FALSE;
	/* (the damage table read again for this level's map) */
	memset(&h3w_dt, 0, sizeof(h3w_dt));
	{
		long a, b, c;

		for (a = 0; a < 8; a++)
			for (b = 0; b < 2; b++)
				for (c = 0; c < 2; c++)
					h3w_grenade_spartan[a][b][c] = -1.0f;
	}
	h2w.extra_grenades = 0;
	/* (the damage responses read again for this level's map, none until it is open) */
	h3_damage_response_clear(NULL);
	if (!h3_weapons_on() || (!h3w_level.on && (!h2_cache_is_mcc(build->cache) || h2_level_is_main_menu(build->cache))))
		return;
	why[0] = 0;
	cache = h3w_cache_open(why, sizeof(why));
	if (!cache)
	{
		platform_log("h3 weapons: not made: %s", why);
		return;
	}
	h3_damage_response_clear(cache);
	for (i = 0; i < H3W_KIND_COUNT && h2w.count < H2W_MAXIMUM_WEAPONS; i++)
	{
		struct h2w_weapon *w;
		long kind;
		void h3_load_step_part(float done, float ms);

		/* (the loading screen's bar on by the kinds gone through: h3_level.c) */
		h3_load_step_part(0.7f * (float)i / (float)H3W_KIND_COUNT, 1500.0f + 4000.0f * (1.0f - (float)i / (float)H3W_KIND_COUNT));

		for (kind = 0; kind < (long)(sizeof(h2w_kinds) / sizeof(h2w_kinds[0])) && strcmp(h2w_kinds[kind].collection, h3w_kinds[i].collection); kind++)
			;
		if (kind >= (long)(sizeof(h2w_kinds) / sizeof(h2w_kinds[0])))
			continue;
		/* (an AI's only weapon on a Halo 3 level alone; HALO_H3_HUNTER_CANNON=0
		none, as before) */
		if (h2w_kinds[kind].ai_only && (!h3w_level.on ||
			(getenv("HALO_H3_HUNTER_CANNON") && !atoi(getenv("HALO_H3_HUNTER_CANNON")))))
			continue;
		/* (HALO_H3_SMG_SILENCED=0: the silenced SMG left out, as before) */
		if (!strcmp(h3w_kinds[i].collection, "smg_silenced") && getenv("HALO_H3_SMG_SILENCED") && !atoi(getenv("HALO_H3_SMG_SILENCED")))
			continue;
		/* (only the weapons the level can hand out, as h2_weapons_gather; a
		Halo 3 level's: its palettes' and the start's) */
		/* (an AI's only weapon: wanted where the level's own map holds it -
		its characters' weapon, which no palette names: the Hunters') */
		if (h3w_level.on ? !(h3w_level_wants(h3w_kinds[i].h3, h2w_kinds[kind].collection) ||
			(h2w_kinds[kind].ai_only && h3w_level.cache && h3_cache_find_tag(h3w_level.cache, 'weap', h3w_kinds[i].h3) != NONE)) :
			(!h2w_level_uses(build->cache, h2w_kinds[kind].h2) && strcmp(h2w_kinds[kind].collection, "battle_rifle") &&
			strcmp(h2w_kinds[kind].collection, "smg") && !getenv("HALO_H2_ALL_WEAPONS")))
		{
			platform_log("h3 weapons: %s: the level hands out no %s: not made", h3w_kinds[i].h3, h2w_kinds[kind].collection);
			continue;
		}
		if (build->cache && build->gather_trim_bytes)
			h2_cache_trim_past(build->cache, build->gather_trim_bytes);
		{
			char unit[96];

			snprintf(unit, sizeof(unit), "the Halo 3 weapon %s", tag_short_name(h3w_kinds[i].h3));
			h2_build_heap_unit(unit);
		}
		w = h3w_weapon_make(build, cache, i, kind);
		/* (a turret carried in third person - the missile pod, the
		flamethrower: no first-person set in the maps - made with its world
		model alone: no first-person model drawn, an empty graph.
		HALO_H3_TURRET_WEAPONS=0: not made, as before) */
		boolean carried_turret = w && w->world.model != NONE && w->first_person.model == NONE && w->h3 &&
			!strcmp(w->h3->class_name, "turret") && !(getenv("HALO_H3_TURRET_WEAPONS") && !atoi(getenv("HALO_H3_TURRET_WEAPONS")));

		if (w && ((w->world.model != NONE && w->first_person.model != NONE && w->graph) ||
			(h2w_kinds[kind].ai_only && w->world.model == NONE) || carried_turret))
		{
			if (carried_turret)
				platform_log("h3 weapons: %s made: a turret carried in third person (its world model alone, no first-person set)", h3w_kinds[i].h3);
			h2w.weapons[h2w.count++] = w;
			if (h2w_kinds[kind].ai_only)
				platform_log("h3 weapons: %s made: an AI's only (no model: fired from its holder's markers)", h3w_kinds[i].h3);
		}
		else if (w)
		{
			/* (a weapon with its world model alone is one of two things: a
			turret, which Halo 3 carries in third person and has no first-person
			set anywhere, or a first-person weapon in a map that holds only what
			its characters carry - the main menu's assault rifle and plasma
			rifle, shown in the lobby's hands and never fired there) */
			boolean world_only = w->first_person.model == NONE && w->world.model != NONE;
			boolean turret = world_only && w->h3 && !strcmp(w->h3->class_name, "turret");

			platform_log("h3 weapons: %s not made (%s)%s", h3w_kinds[i].h3,
				turret ? "a turret, carried in third person: turret weapons are switched off" :
				world_only ? "a first-person weapon whose first-person model and animations are not in this map: it holds its world model alone" :
				"its models or animations could not be read", turret || !world_only ? ": the stand-in stays" : "");
			h2w_graph_free(w->graph);
			free(w->h3);
			free(w);
		}
		else
			platform_log("h3 weapons: %s not found in %s", h3w_kinds[i].h3, h3_cache_name(cache));
	}
	h3_weapons_grenades_gather(build, cache);
	h3_weapons_powerups_gather(build, cache);
	h3w_model_kept_free();
	if (cache != h3w_level.cache)
		h3_cache_close(cache);
}

/* a Halo 3 damage effect's values on a damage effect of the build at root
(a copy of a stand-in's: its material response kept): its radii, bounds,
acceleration, side effect and flags (Halo 3's first ten Halo 2's and this
engine's, its headshots - bit 1 - the multiplayer ones too, as
h2w_melee_values_write) */
H2_ALIGN static void h3w_jpt_write(struct region *r, unsigned long root, struct h3w_jpt const *j)
{
	unsigned long flags = (j->flags & 0x3FF) | ((j->flags & 2) ? 1UL << 11 : 0);

	if (j->radius[1] > 0.0f)
	{
		writef(region_at(r, root + offsetof(struct damage_effect_definition, falloff_radius)), j->radius[0]);
		writef(region_at(r, root + offsetof(struct damage_effect_definition, cutoff_radius)), j->radius[1]);
		writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.area_of_effect_core_radius)), j->radius[2]);
	}
	writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.damage_minimum)), j->damage[0]);
	writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.damage_lower_bound)), j->damage[1]);
	writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.damage_upper_bound)), j->damage[2]);
	writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.instantaneous_acceleration)), j->acceleration);
	/* (Halo 3's side effect is this engine's enum: none, harmless, lethal
	to the unsuspecting, emp - the overcharge's 3) */
	if (j->side_effect >= 0 && j->side_effect <= 3)
		write16(region_at(r, root + offsetof(struct damage_effect_definition, damage.side_effect)), (unsigned short)j->side_effect);
	write32(region_at(r, root + offsetof(struct damage_effect_definition, damage.flags)), flags);
	/* (its Halo 3 multipliers on the Spartan: the player's energy shield and
	cyborg material types, h3w_spartan_multipliers; none read: the stand-in's) */
	if (j->spartan[0] < 0.0f)
		return;
	platform_log("h3 weapons: damage %s (%s): the Spartan's shield x%.3g, body x%.3g", j->name, j->category, j->spartan[0], j->spartan[1]);
	writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.material_modifiers) + 4 * _material_cyborg_energy_shield),
		j->spartan[0]);
	writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.material_modifiers) + 4 * _material_cyborg), j->spartan[1]);
	/* (the armor classes' multipliers, in 1/1024ths,
	h2_class_modifiers' layout under its own magic) */
	if (j->classes_read)
	{
		unsigned long at = root + H2_CLASS_MODIFIERS_OFFSET;
		long k;

		write32(region_at(r, at + offsetof(struct h2_class_modifiers, magic)), H3_CLASS_MODIFIERS_MAGIC);
		for (k = 0; k < H2_MAXIMUM_ARMOR_CLASSES; k++)
		{
			float m = j->classes[k];
			long fixed = (long)(m * 1024.0f + 0.5f);

			write16(region_at(r, at + offsetof(struct h2_class_modifiers, multiplier) + 2 * (unsigned long)k),
				(unsigned short)(fixed < 0 ? 0 : fixed > 65535 ? 65535 : fixed));
		}
		platform_log("h3 weapons: damage %s (%s): armor classes tough_organic x%.3g, hard_metal_solid x%.3g, soft_organic_flesh_hunter x%.3g, "
			"soft_organic x%.3g", j->name, j->category, j->classes[6], j->classes[12], j->classes[13], j->classes[4]);
	}
}

/* a Halo 3 damage effect made in a slot of the weapon's tags: the base
(a tag index of the build, NONE none) copied, else a bare effect, with
Halo 3's values; FALSE if the slot is taken or the region failed */
H2_ALIGN static boolean h3w_damage_slot_make(struct region *r, unsigned long instances, long slot, long base, struct h3w_jpt const *j)
{
	unsigned long from = base >= 0 ? h2w_root(r, instances, base) : 0, root;

	if (r->b.failed || read32(region_at(r, instances + XBOX_TAG_INSTANCE_SIZE * slot + 20)))
		return FALSE;
	root = from ? h2w_tag_copy(r, from, sizeof(struct damage_effect_definition), 'jpt!') : region_alloc(r, sizeof(struct damage_effect_definition));
	if (r->b.failed)
		return FALSE;
	write32(region_at(r, instances + XBOX_TAG_INSTANCE_SIZE * slot + 20), r->link + root);
	if (!from)
	{
		long m;

		for (m = 0; m < MAXIMUM_NUMBER_OF_MATERIAL_TYPES; m++)
			writef(region_at(r, root + offsetof(struct damage_effect_definition, damage.material_modifiers) + 4 * m), 1.0f);
	}
	h3w_jpt_write(r, root, j);
	return TRUE;
}

/* a Halo 3 weapon's projectile's damage effects (after h2w_projectile_write,
which wrote the projectile with no Halo 2 damage tags): its impact damage
on the stand-in's impact damage effect in the weapon's damage slot, and -
the weapon's detonation slots, one set a weapon: the first projectile's
where it has them, else the second's (the laser's beam: its first barrel
fires nothing) - its detonation damage on the stand-in's detonation
effect's damage part, that effect copied again naming it (h2w_effect_damage_copy);
its attached detonation damage; and with proj flag bit 3 its super
detonation (the needler's supercombine) and attached super detonation
damage, the last through the projectile's port data
(h2w_projectile_values_write). which: 0 the first barrel's projectile
(slot the weapon's damage slot, weapon_index + 3), 1 the second's (slot
H2W_SLOT_SECOND_DAMAGE) */
H2_ALIGN static void h3_weapons_damage_write(struct build *build, struct region *r, unsigned long instances, unsigned long projectile_root,
	unsigned long base_projectile_root, long slot, struct h2w_weapon const *w, int which)
{
	struct h3w_weapon const *h3 = w->h3;
	long stand_in = base_projectile_root ?
		(short)read16(region_at(r, base_projectile_root + offsetof(struct projectile_definition, projectile.impact_damage) + 12)) : NONE;
	long stand_in_effect = base_projectile_root ?
		(short)read16(region_at(r, base_projectile_root + offsetof(struct projectile_definition, projectile.effect) + 12)) : NONE;
	long stand_in_super = base_projectile_root ?
		(short)read16(region_at(r, base_projectile_root + offsetof(struct projectile_definition, projectile.super_detonation) + 12)) : NONE;
	long stand_in_attached = base_projectile_root ?
		(short)read16(region_at(r, base_projectile_root + offsetof(struct projectile_definition, projectile.attached_detonation_damage) + 12)) : NONE;
	long weapon_index = slot - (which ? H2W_SLOT_SECOND_DAMAGE : 3);
	long effect_damage = h2w_effect_damage_part(r, instances, stand_in_effect);
	long super_damage = h2w_effect_damage_part(r, instances, stand_in_super);
	long attached_super = NONE;
	struct h2w_projectile const *p = &w->projectiles[which];
	int other = which ? 0 : 1;

	(void)build;
	if (!h3 || r->b.failed || which < 0 || which > 1)
		return;
	/* the impact */
	if (h3->impact[which].valid)
	{
		if (h3w_damage_slot_make(r, instances, slot, stand_in >= 0 ? stand_in : effect_damage, &h3->impact[which]))
		{
			region_reference(r, projectile_root + offsetof(struct projectile_definition, projectile.impact_damage), 'jpt!', tag_id(slot));
			h3w_response_note(w, slot - weapon_index, &h3->impact[which].response);
		}
	}
	else
		region_reference(r, projectile_root + offsetof(struct projectile_definition, projectile.impact_damage), 0, 0xFFFFFFFFUL);
	/* the detonations: this projectile's where the other has none */
	if (h3->detonation[other].valid || h3->attached[other].valid || h3->super_[other].valid)
	{
		if (h3->detonation[which].valid || h3->attached[which].valid || h3->super_[which].valid)
			platform_log("h3 weapons: %s: both barrels' projectiles detonate: the %s barrel's detonation damage is not written (one set of slots)",
				w->name, which ? "second" : "first");
	}
	else
	{
		if (h3->detonation[which].valid && stand_in_effect >= 0 &&
			h3w_damage_slot_make(r, instances, weapon_index + H2W_SLOT_DETONATION_DAMAGE, effect_damage, &h3->detonation[which]))
		{
			h3w_response_note(w, H2W_SLOT_DETONATION_DAMAGE, &h3->detonation[which].response);
			if (!h2w_effect_damage_copy(r, instances, stand_in_effect, weapon_index + H2W_SLOT_DETONATION_EFFECT,
				tag_id(weapon_index + H2W_SLOT_DETONATION_DAMAGE)))
			{
				platform_log("h3 weapons: %s: its stand-in's detonation has no damage part: no detonation damage", w->name);
			}
			region_reference(r, projectile_root + offsetof(struct projectile_definition, projectile.effect), 'effe',
				tag_id(weapon_index + H2W_SLOT_DETONATION_EFFECT));
		}
		if (h3->attached[which].valid &&
			h3w_damage_slot_make(r, instances, weapon_index + H2W_SLOT_ATTACHED_DAMAGE, stand_in_attached >= 0 ? stand_in_attached : effect_damage,
				&h3->attached[which]))
		{
			h3w_response_note(w, H2W_SLOT_ATTACHED_DAMAGE, &h3->attached[which].response);
			region_reference(r, projectile_root + offsetof(struct projectile_definition, projectile.attached_detonation_damage), 'jpt!',
				tag_id(weapon_index + H2W_SLOT_ATTACHED_DAMAGE));
		}
		if ((p->flags & (1UL << 3)) && h3->super_[which].valid && stand_in_super >= 0 &&
			h3w_damage_slot_make(r, instances, weapon_index + H2W_SLOT_SUPER_DAMAGE, super_damage, &h3->super_[which]))
		{
			h3w_response_note(w, H2W_SLOT_SUPER_DAMAGE, &h3->super_[which].response);
			if (!h2w_effect_damage_copy(r, instances, stand_in_super, weapon_index + H2W_SLOT_SUPER_EFFECT, tag_id(weapon_index + H2W_SLOT_SUPER_DAMAGE)))
				platform_log("h3 weapons: %s: its stand-in's super detonation has no damage part: no super detonation area damage", w->name);
			region_reference(r, projectile_root + offsetof(struct projectile_definition, projectile.super_detonation), 'effe',
				tag_id(weapon_index + H2W_SLOT_SUPER_EFFECT));
		}
		if ((p->flags & (1UL << 3)) && h3->attached_super[which].valid &&
			h3w_damage_slot_make(r, instances, weapon_index + H2W_SLOT_ATTACHED_SUPER_DAMAGE,
				stand_in_attached >= 0 ? stand_in_attached : super_damage, &h3->attached_super[which]))
		{
			h3w_response_note(w, H2W_SLOT_ATTACHED_SUPER_DAMAGE, &h3->attached_super[which].response);
			attached_super = (long)tag_id(weapon_index + H2W_SLOT_ATTACHED_SUPER_DAMAGE);
			h2w_projectile_values_write(r, projectile_root, p, TRUE, attached_super);
		}
	}
	if (getenv("HALO_H2_WEAPON_LOG") || getenv("HALO_H2_DEBUG"))
		platform_log("h3 weapons: %s: %simpact damage %s%.1f / %.1f..%.1f, acceleration %.3f, flags %lx (%s) on the stand-in's damage effect; "
			"detonation %s, attached %s, super %s%s; the projectile written: velocity %.1f..%.1f wu/s, range %.1f, damage range %.1f..%.1f",
			w->name, which ? "second barrel's " : "", h3->impact[which].valid ? "" : "none: ", h3->impact[which].damage[0],
			h3->impact[which].damage[1], h3->impact[which].damage[2], h3->impact[which].acceleration, h3->impact[which].flags,
			h3->impact[which].category, h3->detonation[which].valid ? h3->detonation[which].name : "none",
			h3->attached[which].valid ? h3->attached[which].name : "none", h3->super_[which].valid ? h3->super_[which].name : "none",
			attached_super != NONE ? " (+ attached super)" : "",
			readf(region_at(r, projectile_root + offsetof(struct projectile_definition, projectile.initial_velocity))) * 30.0f,
			readf(region_at(r, projectile_root + offsetof(struct projectile_definition, projectile.final_velocity))) * 30.0f,
			readf(region_at(r, projectile_root + offsetof(struct projectile_definition, projectile.maximum_range))),
			readf(region_at(r, projectile_root + offsetof(struct projectile_definition, projectile.air_damage_range_lower_bound))),
			readf(region_at(r, projectile_root + offsetof(struct projectile_definition, projectile.air_damage_range_upper_bound))));
}

/* a Halo 3 weapon's triggers beyond h2w_trigger_values_write's (after it):
its second trigger's charge - the plasma pistol's and the laser's, on the
kit plasma pistol's second trigger: Halo 3's charging time (0.8 s, 2.5 s),
charged time, overcharged action (the laser's 2: it fires when charged),
illumination and spew time -, that trigger's heat and battery a round (the
charged bolt's 1 heat and 0.15 battery; the laser's beam five rounds of
0.04 battery a fire - one shot of this engine's: their sum), and a barrel
whose firing effects fire no shot fires no projectile (the laser's first
barrel: Halo 3's aiming tracer, a projectile of no model; this engine's
stand-in bolt would show) */
H2_ALIGN static void h3_weapons_triggers_write(struct region *r, unsigned long root, unsigned long triggers, struct h2w_weapon const *w)
{
	long trigger_count = (long)read32(region_at(r, root + offsetof(struct weapon_definition, weapon.triggers)));
	struct h3w_weapon const *h3 = w->h3;

	if (!h3 || !triggers || r->b.failed)
		return;
	/* (the stand-in's shell-by-shell type - the kit shotgun's - only where
	Halo 3's weapon reloads one round and its graph has the shotgun's reload
	enter animation: the mauler on the kit shotgun reloads a magazine, and
	items/weapons.c reads the enter animation of a shotgun type unguarded) */
	if (read16(region_at(r, root + offsetof(struct weapon_definition, weapon.weapon_type))) == 1 /* _weapon_type_shotgun, items/weapons.h */ &&
		(w->rounds_reloaded != 1 || !w->graph || w->graph->slots[0][23] == NONE))
	{
		write16(region_at(r, root + offsetof(struct weapon_definition, weapon.weapon_type)), 0 /* _weapon_type_undefined */);
		platform_log("h3 weapons: %s: not a shell-by-shell weapon: the stand-in's shotgun type cleared", w->name);
	}
	if (h3->fires_nothing[0])
		region_reference(r, triggers + offsetof(struct weapon_trigger_definition, projectile), 0, 0xFFFFFFFFUL);
	/* (h3pc7) an AI's only weapon on a stand-in whose first trigger charges
	(the Hunter's cannon on the kit plasma pistol, which overcharges while
	held): no charge there and no heat of the stand-in's - Halo 3's cannon
	has none; held, it streams at its own rate (30 a second, 30 a fire) */
	if (h2w_kinds[w->kind].ai_only)
	{
		writef(region_at(r, triggers + offsetof(struct weapon_trigger_definition, charging_time)), 0.0f);
		writef(region_at(r, triggers + offsetof(struct weapon_trigger_definition, charged_time)), 0.0f);
		write16(region_at(r, triggers + offsetof(struct weapon_trigger_definition, overcharged_action)), 0);
		if (w->heat_per_round <= 0.0f)
			writef(region_at(r, triggers + offsetof(struct weapon_trigger_definition, heat_generated_per_round)), 0.0f);
	}
	if (trigger_count > 1 && w->second_barrel_index != NONE)
	{
		unsigned long second = triggers + sizeof(struct weapon_trigger_definition);
		/* (a charged fire of several rounds - the laser's beam, five rounds of
		0.04 battery -: one round of this engine's, released when the charge
		is (h3_spec_weapons.c, which also deals the beam's five updates of
		damage); its battery the five rounds' sum, 0.2 a fire, five fires a
		battery as Halo 3's. Read as 0.04 a fire, the laser fired 25 times.
		HALO_H3_LASER_FIRE_AGE=0: a round's, with the burst, as before) */
		boolean one_fire = h3->charges && h3->shots[1] > 1 && w->rounds_loaded <= 0 &&
			!(getenv("HALO_H3_LASER_FIRE_AGE") && !atoi(getenv("HALO_H3_LASER_FIRE_AGE")));

		if (h3->charges)
		{
			writef(region_at(r, second + offsetof(struct weapon_trigger_definition, charging_time)), h3->charging_time);
			writef(region_at(r, second + offsetof(struct weapon_trigger_definition, charged_time)), h3->charged_time);
			write16(region_at(r, second + offsetof(struct weapon_trigger_definition, overcharged_action)),
				(unsigned short)(h3->overcharged_action >= 0 && h3->overcharged_action <= 2 ? h3->overcharged_action : 0));
			writef(region_at(r, second + offsetof(struct weapon_trigger_definition, charged_illumination)), h3->charged_illumination);
			writef(region_at(r, second + offsetof(struct weapon_trigger_definition, spew_time)), h3->spew_time);
		}
		if (w->heat[1] > 0.0f)
			writef(region_at(r, second + offsetof(struct weapon_trigger_definition, heat_generated_per_round)), h3->heat[1]);
		if (w->rounds_loaded <= 0 && h3->age[1] > 0.0f)
			writef(region_at(r, second + offsetof(struct weapon_trigger_definition, age_generated_per_round)),
				one_fire ? h3->age[1] * (float)h3->shots[1] : h3->age[1]);
		/* (its shots a fire a burst of this engine's, items/weapons.c, as the
		battle rifle's) */
		if (h3->shots[1] > 1 && !one_fire)
		{
			write32(region_at(r, second + offsetof(struct weapon_trigger_definition, port_burst_tag)), WEAPON_TRIGGER_BURST_TAG);
			write16(region_at(r, second + offsetof(struct weapon_trigger_definition, burst_shots)), (unsigned short)h3->shots[1]);
			writef(region_at(r, second + offsetof(struct weapon_trigger_definition, burst_recovery_time)), 0.0f);
		}
		if (h3->fires_nothing[1])
			region_reference(r, second + offsetof(struct weapon_trigger_definition, projectile), 0, 0xFFFFFFFFUL);
		if (getenv("HALO_H2_WEAPON_LOG") || getenv("HALO_H2_DEBUG"))
			platform_log("h3 weapons: %s: second trigger: %scharging %.2f s, charged %.2f s, action %d, heat %.2f, age %.3f a round, %d rounds a fire%s",
				w->name, h3->charges ? "" : "no charge; ", h3->charging_time, h3->charged_time, (int)h3->overcharged_action, h3->heat[1],
				h3->age[1], (int)(h3->shots[1] > 1 ? h3->shots[1] : 1), one_fire ? " (one round of their whole age)" : "");
	}
}

/* a Halo 3 melee weapon's strike explosion (the gravity hammer's): its
damage effect - the melee damage's copy with the explosion's radii, damage,
acceleration and flags - in the detonation damage slot (a melee weapon has
no projectile: h2w_slots_fill leaves a set slot), named by the weapon's
port_melee_area_damage; units/units.c does it from the strike's point.
Clean-room rule (no Halo 3 code read; from the tags): a hammer strike that
lands - on an object or the ground - plays its impact material effect,
whose damage part is gravity_hammer_explosion: 160 damage over 0.75..1.5
units with 3.5 acceleration, explosion_small; a strike that meets nothing
makes none */
H2_ALIGN static void h3_weapons_melee_area_write(struct region *r, unsigned long instances, unsigned long root, long weapon_index,
	struct h2w_weapon const *w)
{
	struct h3w_weapon const *h3 = w->h3;
	long slot = weapon_index + H2W_SLOT_DETONATION_DAMAGE;

	/* (every weapon: Halo 3's own camouflage ding - a round fired takes that much of its holder's active camouflage, an
	assault rifle's 0.2, a magnum's 0.4, a sniper rifle's all of it - in place of the stand-in's; the original's
	camouflaged player loses 0.2 a rifle round, never below 0.05, and has it back at a 120th an update.
	HALO_H3_CAMO_DING=0: the stand-in's) */
	if (h3 && !r->b.failed && h3->camo_ding >= 0.0f && h3->camo_ding <= 1.0f && h3->camo_regrowth >= 0.0f && h3->camo_regrowth <= 1.0f &&
		!(getenv("HALO_H3_CAMO_DING") && !atoi(getenv("HALO_H3_CAMO_DING"))))
	{
		writef(region_at(r, root + offsetof(struct weapon_definition, weapon.active_camo_ding)), h3->camo_ding);
		writef(region_at(r, root + offsetof(struct weapon_definition, weapon.active_camo_regrowth_rate)), h3->camo_regrowth);
		if (getenv("HALO_H3_SPEC_LOG"))
			platform_log("h3 weapons: %s: camouflage ding %.2f, regrowth %.4f", w->name, h3->camo_ding, h3->camo_regrowth);
	}
	if (!h3 || !h3->area.valid || r->b.failed || !h2w_kinds[w->kind].sword)
		return;
	if (!h3w_damage_slot_make(r, instances, slot, weapon_index + H2W_TAG_MELEE, &h3->area))
		return;
	/* (the copy is of the weapon's melee damage, which does not fall off with distance; the explosion does - the
	original's blast takes 80 at the swing, 44 at 1.9 units and 37 at 2 - so that switch is cleared on the copy) */
	{
		unsigned long made = h2w_root(r, instances, slot);

		if (made && !r->b.failed)
			write32(region_at(r, made + offsetof(struct damage_effect_definition, flags)),
				read32(region_at(r, made + offsetof(struct damage_effect_definition, flags))) & ~1UL); /* (damage.c's own bit 0: damage not scaled by distance) */
	}
	write32(region_at(r, root + offsetof(struct weapon_definition, weapon.port_melee_area_damage)), tag_id(slot));
	platform_log("h3 weapons: %s: strike explosion written (%s: %.2f..%.2f units, %.0f damage, %.2f acceleration)", w->name, h3->area.name,
		h3->area.radius[0], h3->area.radius[1], h3->area.damage[2], h3->area.acceleration);
}

/* ---------- public code: the direct level make's lookup */

/* the made Halo 3 weapon a weap tag name stands for - its full path
(objects\weapons\rifle\battle_rifle\battle_rifle) or its last part
(battle_rifle) -: its tag index from the weapons' first tag (h2_level.c's
h2w_first; h2_weapons_for's convention: i * H2W_TAGS_PER_WEAPON), NONE if
none is made. Only after the gather (h3_weapons_gather) of the level being
made */
long h3_weapons_for(char const *h3_name)
{
	long i;
	char const *slash;

	if (!h3_name || !h3_name[0])
		return NONE;
	slash = strrchr(h3_name, '\\');
	for (i = 0; i < h2w.count; i++)
	{
		struct h2w_weapon const *w = h2w.weapons[i];

		if (!w->h3)
			continue;
		if (!strcmp(h3_name, h3w_kinds[w->h3->h3_kind].h3) || !strcmp(slash ? slash + 1 : h3_name, w->h3->h3_name))
			return i * H2W_TAGS_PER_WEAPON;
	}
	return NONE;
}

/* (halo2_mode.c's Halo 3 level loaded, h3_gameplay_map_loaded)
each globals grenade's damage effects - its projectile's detonation effect's
damage parts and its stuck damage - given that grenade's Halo 3 multipliers
on the Spartan (the kit's grenade projectiles carry Halo 3's values,
h2_weapons.c writes them; their material modifiers were the kit's: a frag
at the feet took 160 of a Spartan's 115 in this engine, 80 in Xenia) */
void h3_weapons_grenade_damage_apply(void)
{
	/* (the globals as loaded, NULL before - halo2_mode.c calls this as the
	level's tags come in; scenario_get_game_globals asserts on none) */
	struct game_globals *globals = global_game_globals;
	long k;

	if (!globals)
		return;
	for (k = 0; k < globals->grenades.count && k < (long)NUMBEROF(h3w_grenade_spartan); k++)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade);
		struct projectile_definition *projectile;
		long side, e, p, written = 0;

		if (!grenade || grenade->projectile.index == NONE || h3w_grenade_spartan[k][0][0] < 0.0f)
			continue;
		projectile = (struct projectile_definition *)tag_get('proj', grenade->projectile.index);
		for (side = 0; side < 2; side++)
		{
			float const *m = h3w_grenade_spartan[k][side];

			if (m[0] < 0.0f)
				continue;
			if (side == 1)
			{
				if (projectile->projectile.attached_detonation_damage.index != NONE)
				{
					struct damage_effect_definition *d = damage_effect_definition_get(projectile->projectile.attached_detonation_damage.index);

					d->damage.material_modifiers[_material_cyborg_energy_shield] = m[0];
					d->damage.material_modifiers[_material_cyborg] = m[1];
					written++;
				}
				continue;
			}
			if (projectile->projectile.effect.index == NONE)
				continue;
			{
				struct effect_definition *effect = (struct effect_definition *)tag_get('effe', projectile->projectile.effect.index);

				for (e = 0; e < effect->events.count; e++)
				{
					struct effect_event_definition *event = TAG_BLOCK_GET_ELEMENT(&effect->events, e, struct effect_event_definition);

					for (p = 0; event && p < event->parts.count; p++)
					{
						struct effect_part_definition *part = TAG_BLOCK_GET_ELEMENT(&event->parts, p, struct effect_part_definition);

						if (part && part->reference.group_tag == 'jpt!' && part->reference.index != NONE)
						{
							struct damage_effect_definition *d = damage_effect_definition_get(part->reference.index);

							d->damage.material_modifiers[_material_cyborg_energy_shield] = m[0];
							d->damage.material_modifiers[_material_cyborg] = m[1];
							written++;
						}
					}
				}
			}
		}
		platform_log("h3 weapons: grenade %ld (%s): %ld damage effects given the Spartan's multipliers", k,
			tag_get_name(grenade->projectile.index), written);
	}
}

#else

/* (built alone: nothing - h2_level.c compiles it) */
typedef int h3_weapons_compiled_in_h2_level;


#endif
