/*
H3_GRENADES.C

port: Halo 3's spike and firebomb grenades' detonations on a Halo 3
multiplayer level (h3_grenades.h): what their detonation effects throw.

What is read of the player's map (MCC's layouts, Assembly's Halo3MCC
plugins as the reference; ODST's object part 0x10 longer, object_shift):
- the grenade's projectile ('proj'): its ground detonation effect 0x148
  (else its airborne one, 0x138);
- that effect ('effe'): its events 0x2C (0x44 each: delay 0x10, parts 0x20
  - 0x60 each: location 4, the tag 0x10, velocity bounds 0x20, cone 0x30);
  each part that is a projectile is a thing thrown: the spike's 20
  fragments (claymore_grenade_fragment, 4 events of 5), the firebomb's
  primary impact (1), secondary impacts (8) and the tertiary spawn (1);
- each thrown projectile: its timer 0x10C (the upper 0x110), maximum range
  0x118, detonation damage 0x158 (else its impact damage 0x1F0), air gravity
  0x224, initial velocity 0x23C, and its first attached effect (obje 0xBC,
  0x20 each): the fragment's light trail, the impacts' fire loop. A loop
  whose first event has a damage part ('jpt!': firebomb_grenade_burn) makes
  it a fire: where the thrown thing lands it burns for its timer, that
  damage every event duration;
- a damage effect ('jpt!'): radius 0 and 4, core radius 0x18, damage
  0x1C (lower), 0x20 (upper), instantaneous acceleration 0x40.

What happens (each tick, h3_grenades_update): the made spike and firebomb
projectiles (h3\\weapons\\<name>) are watched; one gone - detonated - throws
its effect's things from where it was: each with a speed in its part's
bounds, inside its part's cone about the spike's way back out of what it
stuck to (its forward reversed), or the surface's normal where it hit (the
firebomb; up where none). A fragment flies under its gravity to its range,
its trail effect played where it is each tick; what it meets it
damages (its detonation damage about the point it hits: a quarter world
unit at least) and it stops. A fire thing falls until it lands, then burns
there: its loop effect played again as it ends, its damage about it every
event duration, for its timer.

The spike also sticks to every surface, as Halo 3's does: its made
projectile (a copy of the kit's plasma grenade, which sticks only to units)
has every material response made "attach" as the level is played.

Every machine throws the same things (HALO_H3_GRENADE_NET=0: each its own,
as before). A detonation's draws - the ways, the speeds - come from a seed
of its own, taken from the game's random numbers where the game runs (a
host, a game of this machine alone, a film played back, which draws it
again). The detonation goes through h3_equipment.c's message as an entry
(kind 5): where it went off, the axis and the grenade's forward (16 bits
each part), the seed, the host's tick. The host throws its own from the
entry as it is read back, and each client from the entry it is told, late
by the time it took to come and flown on to where the host's are; a client
throws none for the grenades it sees itself go off. The host deals all the
damage they do, whoever threw the grenade (as h3_equipment.c's explosions);
a client deals none. As Halo 3's: its detonation effect's projectiles are
made only where the game decides (effect_generate_part's object part, on
the simulation's say), and their velocities drawn from the effect's own
seed (Aaron's halo-3-xbox-360 decomp, f0728e3, blamlibxbox/effects.cpp:
effect_generate_part, effect_random_translational_velocity, effect_start).

Not Halo 3's, stated: the things thrown are this file's points, not
projectiles (no projectile of their own is made): no object of theirs is
networked, they are not seen by AI, and their directions are drawn about
one axis (the parts' locations - the grenade's markers - not read). Their
damage borrows the level's frag grenade damage effect for its other fields
(its materials, screen shake), as h3_equipment.c's explosions do: the
widest one that deals damage and is not the one a stuck grenade deals its
carrier.
*/

#include "cseries.h"
#include "h3_grenades.h"
#include "made_bind.h"
#include "h3_gren1.h"
#include "h2_make_state.h"

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)

#include "h3_cache.h"
#include "game/game.h"
#include "effects/effects.h"
#include "items/projectiles.h"
#include "items/projectile_definitions.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "physics/physics.h"
#include "cache/cache_files.h"
#include "memory/data.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "effects/contrails.h"
#include "objects/object_definitions.h"
#include "network_distributed.h"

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
	H3G_MAXIMUM_TYPES = 2,
	H3G_MAXIMUM_KINDS = 4,           /* (kinds of thing thrown, a type) */
	H3G_MAXIMUM_WAVES = 4,           /* (the effect's events that throw one kind) */
	H3G_MAXIMUM_WATCHED = 48,
	H3G_MAXIMUM_THROWN = 96,
	H3G_MAXIMUM_EFFECTS = 12,
	H3G_TRAIL_EVERY = 1,             /* (ticks: a fragment's streak is drawn where it is each tick, as its attached effect is in Halo 3) */
	H3G_PROJECTILE_ATTACHED_BIT = 3, /* (projectiles.c's _projectile_attached_bit) */

	/* (the network: h3_equipment.c's message, its entries' size and this one's kind) */
	H3G_NET_ENTRY_SIZE = 44,
	H3G_NET_DETONATION = 5,
	H3G_NET_TOLD = 64,               /* (a client: the host's entries kept until its next tick) */
	H3G_NET_SENT = 24,               /* (the host: a message's entries, a datagram's worth) */
	H3G_NET_END = 1 << 1,            /* (an entry's flags: one of a detonation's things ended, ...) */
	H3G_NET_END_OBJECT = 1 << 2,     /* (... on an object) */
	H3G_NET_END_FIRE = 1 << 3,       /* (... a fire, burning there from then) */
	H3G_NET_CATCH_UP_TICKS = 30,     /* (a client: how late one may be flown on) */
	H3G_NET_HOLD_TICKS = 10          /* (a client: how long a fragment that struck something waits for the host's word) */
};

/* ---------- structures */

struct h3g_kind
{
	short count;
	/* (the events of the detonation effect that throw it, in order: how many each, and its delay in seconds) */
	short wave_count, wave_parts[H3G_MAXIMUM_WAVES];
	float wave_delay[H3G_MAXIMUM_WAVES];
	long last_event;                 /* (while gathering) */
	float velocity[2], cone, delay;
	float gravity, range, timer;
	long effect;                     /* (its attached effect, the cache's: made "h3\\<name>"; NONE) */
	char effect_name[160];
	long effect_tag;                 /* (as made; NONE) */
	boolean fire;
	float interval;                  /* (a fire's: its damage every so many seconds) */
	struct h3g_damage damage;
};

struct h3g_type
{
	char made[64];                   /* "h3\\weapons\\claymore_grenade" */
	long made_tag;                   /* (NONE: not made) */
	boolean sticks;
	char attach_effect[160];         /* (h3-gren1 audit M3: its material effects' stick effect, made "h3\\<name>"; "" none) */
	short kind_count;
	struct h3g_kind kinds[H3G_MAXIMUM_KINDS];
};

struct h3g_watched
{
	long object_index;               /* (NONE: free) */
	short type;
	long seen_tick;
	real_point3d position;
	real_vector3d velocity, forward;
	real_vector3d flight;            /* (its last way while it flew, world units a tick) */
	real_vector3d normal;            /* (where it stuck: the surface's; its way back otherwise) */
	boolean attached, normal_known;
	long owner_object_index, owner_player_index;
	short owner_team_index;
};

struct h3g_thrown
{
	short type, kind;                /* (type NONE: free) */
	real_point3d position;
	real_vector3d velocity;          /* (world units a tick) */
	float travelled;
	long born_tick, starts_tick;      /* (starts: its part's event delay) */
	boolean burning;
	long burn_until, next_damage, effect;
	real_vector3d normal;
	long owner_object_index, owner_player_index;
	short owner_team_index;
	/* (its detonation's number, and which of its things it is: the logs') */
	unsigned short detonation;
	short n;
	/* (a client: a fragment that struck the level or its scenery - what - held there unseen until this tick for the
	host's word: the host's may have struck one of the moving things this machine's passes, or another object first) */
	long held_until, held_object;
};

/* a detonation as every machine throws it: what the host's entry says */
struct h3g_detonation
{
	short type;
	boolean stuck;
	unsigned short number;
	unsigned long seed;
	long host_tick;
	real_point3d at;
	real_vector3d axis, forward;
	/* (the damage's owner: the host's; NONE on a client, which deals none) */
	long owner_object_index, owner_player_index;
	short owner_team_index;
};

static struct
{
	boolean resolved;
	short type_count;
	struct h3g_type types[H3G_MAXIMUM_TYPES];
	long effect_count;
	long effects[H3G_MAXIMUM_EFFECTS];       /* (the cache's: h3_effects.inc makes them) */
	long base_damage_tag;
	long serial;
} h3g;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3g);

/* (h3-gren1 audit M5) what is live in a game - the grenades watched, the
things their detonations threw and the fires burning - kept in the saved
game state: the CPU game state's unused tail (game_state_port_cpu_region,
below what MCC's checkpoint footer reserves: mcc_checkpoint_script_storage),
which every checkpoint and revert carries whole with the objects. Where the
tail has no room, this file's own copy, forgotten at every load (no
phantom fires either way). HALO_H3_GREN1_SAVED=0: the file's copy, as before */
struct h3g_live
{
	unsigned long magic;
	struct h3g_watched watched[H3G_MAXIMUM_WATCHED];
	struct h3g_thrown thrown[H3G_MAXIMUM_THROWN];
};

#define H3G_LIVE_MAGIC 0x6833676CUL      /* 'h3gl' */

void *game_state_port_cpu_region(unsigned long *used, unsigned long *capacity);
void *mcc_checkpoint_script_storage(void *image, unsigned long used, unsigned long capacity, unsigned long bytes);
unsigned long h3_spec_load_epoch(void);

static struct h3g_live h3g_own;

/* (the network) the host's detonations heard, yet to be thrown here; the detonations' count this level */
static struct
{
	unsigned char told[H3G_NET_TOLD][H3G_NET_ENTRY_SIZE];
	short told_count;
	unsigned short number;
	long heard, dropped;
	/* (the host) this tick's entries, sent as the tick's update ends */
	unsigned char sent[H3G_NET_SENT][H3G_NET_ENTRY_SIZE];
	short sent_count;
} h3g_net;

static struct h3g_live *h3g_live(void)
{
	static int saved = -1;
	static struct h3g_live *at;
	static unsigned long epoch;

	if (saved < 0)
	{
		unsigned long used = 0, capacity = 0;
		void *image = game_state_port_cpu_region(&used, &capacity);

		saved = h3_gren1_on("SAVED");
		at = saved && image ? (struct h3g_live *)mcc_checkpoint_script_storage(image, used, capacity, (unsigned long)sizeof(struct h3g_live)) : NULL;
		platform_log("h3 grenades: live grenades and fires (%lu bytes) %s", (unsigned long)sizeof(struct h3g_live),
			at ? "in the saved game state's tail" : "in this file's own copy, forgotten at each load");
		if (!at)
			saved = 0;
	}
	if (at)
		return at;
	if (epoch != h3_spec_load_epoch())
	{
		long i;

		epoch = h3_spec_load_epoch();
		for (i = 0; i < H3G_MAXIMUM_WATCHED; i++)
			h3g_own.watched[i].object_index = NONE;
		for (i = 0; i < H3G_MAXIMUM_THROWN; i++)
			h3g_own.thrown[i].type = NONE;
	}
	return &h3g_own;
}

/* ---------- private code */

/* a switch read once: 0 when it is set to 0, 1 otherwise */
static int h3g_switch(char const *name, int *read)
{
	if (*read < 0)
		*read = !(getenv(name) && !atoi(getenv(name)));
	return *read;
}

static boolean h3g_off(void)
{
	static int on = -1;

	return !h3g_switch("HALO_H3_GRENADE_FX", &on);
}

static boolean h3g_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_GRENADE_LOG") != NULL;
	return on != 0;
}

/* whether every machine throws the host's (HALO_H3_GRENADE_NET=0: each its own, as before) */
static boolean h3g_net_on(void)
{
	static int on = -1;

	return h3g_switch("HALO_H3_GRENADE_NET", &on);
}

/* whether this machine is a network client: it throws what the host tells it, and deals none of it */
static boolean h3g_follows(void)
{
	return h3g_net_on() && network_game_distributed_client();
}

/* a draw: from a detonation's own seed, or (seed NULL) the game's, as before */
static float h3g_random(unsigned long *seed)
{
	return seed ? real_seed_random(seed) : real_random();
}

static void h3g_damage_read(struct h3_cache *cache, long tag, struct h3g_damage *damage)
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
	damage->valid = damage->upper > 0.0f || damage->lower > 0.0f;
}

/* the spike grenade's fragments as Halo 3 throws them, measured in the game
(six grenades stuck to a floor, every fragment's first place and way): 20
in four waves of five on following ticks, the first four ticks after the
grenade is gone. A wave is one fragment from the grenade's place and four
around it on the surface, a quarter turn apart - 0.30 world units out in
the first three waves, each wave turned 30 degrees on from the last, 0.15
out in the fourth. They leave almost straight out of the surface, 20 to 25
world units a second: off its normal by 1 to 6.5 degrees in the first wave,
5 to 8.5 in the second, 7 to 10 in the third; in the fourth the middle one
by 9 to 10 and the four around it by 1 to 5. What a fragment then meets it
bounces off or strikes (its own flight, below).
HALO_H3_SPIKE_SPREAD=0: all at once from one point, within 45 degrees, as
before */
struct h3g_spike_wave
{
	float out, turn;                 /* (the four around: world units out, degrees turned) */
	float middle[2], around[2];      /* (degrees off the normal: the middle one's, the four's) */
};

static struct h3g_spike_wave const h3g_spike_waves[H3G_MAXIMUM_WAVES] =
{
	{ 0.30f, 0.0f, { 1.8f, 4.0f }, { 0.8f, 6.5f } },
	{ 0.30f, 30.0f, { 5.7f, 6.8f }, { 5.1f, 8.5f } },
	{ 0.30f, 60.0f, { 7.4f, 8.6f }, { 7.1f, 10.0f } },
	{ 0.15f, 0.0f, { 8.7f, 9.9f }, { 0.9f, 4.9f } },
};

static boolean h3g_spike_pattern(struct h3g_kind const *kind)
{
	static int spread = -1;
	short w;

	if (!h3g_switch("HALO_H3_SPIKE_SPREAD", &spread) || kind->fire || kind->wave_count != H3G_MAXIMUM_WAVES)
		return FALSE;
	for (w = 0; w < H3G_MAXIMUM_WAVES; w++)
	{
		if (kind->wave_parts[w] != 5)
			return FALSE;
	}
	return TRUE;
}

static void h3g_effect_add(long tag)
{
	long i;

	if (tag == NONE)
		return;
	for (i = 0; i < h3g.effect_count; i++)
	{
		if (h3g.effects[i] == tag)
			return;
	}
	if (h3g.effect_count < H3G_MAXIMUM_EFFECTS)
		h3g.effects[h3g.effect_count++] = tag;
}

/* ---------- public code: the level's make */

void h3_grenades_clear(void)
{
	long serial = h3g.serial + 1;

	memset(&h3g, 0, sizeof(h3g));
	h3g.serial = serial;
	h3g.base_damage_tag = NONE;
}

void h3_grenades_gather(
	struct h3_cache *cache,
	char const *name,
	long projectile,
	unsigned long object_shift)
{
	struct h3_cache_tag t, e;
	struct h3g_type *type;
	long effect, event_count, k;
	unsigned long events;

	if (h3g_off() || h3g.type_count >= H3G_MAXIMUM_TYPES || !name || !h3_cache_tag_get(cache, projectile, &t) || !t.address)
		return;
	effect = h3_cache_reference(cache, t.address + 0x148 + object_shift);
	if (effect == NONE)
		effect = h3_cache_reference(cache, t.address + 0x138 + object_shift);
	if (effect == NONE || !h3_cache_tag_get(cache, effect, &e) || !e.address || !h3_cache_block(cache, e.address + 0x2C, 0x44, &event_count, &events))
		return;
	type = &h3g.types[h3g.type_count];
	memset(type, 0, sizeof(*type));
	snprintf(type->made, sizeof(type->made), "h3\\weapons\\%s", name);
	type->made_tag = NONE;
	for (k = 0; k < event_count; k++)
	{
		unsigned long event = events + 0x44 * (unsigned long)k, parts;
		long part_count, p;

		if (!h3_cache_block(cache, event + 0x20, 0x60, &part_count, &parts))
			continue;
		for (p = 0; p < part_count; p++)
		{
			unsigned long part = parts + 0x60 * (unsigned long)p;
			long thrown = h3_cache_reference(cache, part + 0x10), j;
			struct h3_cache_tag u;
			struct h3g_kind *kind = NULL;

			if (thrown == NONE || !h3_cache_tag_get(cache, thrown, &u) || u.group_tag != 'proj' || !u.address)
				continue;
			/* (one kind a thrown projectile: its first part's velocity and cone) */
			for (j = 0; j < type->kind_count && !kind; j++)
			{
				if (type->kinds[j].effect == (long)thrown)
					kind = &type->kinds[j];
			}
			if (kind)
			{
				kind->count++;
				if (kind->last_event != k && kind->wave_count < H3G_MAXIMUM_WAVES)
				{
					kind->wave_delay[kind->wave_count] = h3_cache_readf(cache, event + 0x10);
					kind->wave_parts[kind->wave_count++] = 0;
					kind->last_event = k;
				}
				if (kind->last_event == k)
					kind->wave_parts[kind->wave_count - 1]++;
				continue;
			}
			if (type->kind_count >= H3G_MAXIMUM_KINDS)
				continue;
			kind = &type->kinds[type->kind_count++];
			memset(kind, 0, sizeof(*kind));
			kind->effect = thrown;            /* (the thrown projectile, while gathering) */
			kind->count = 1;
			kind->wave_count = 1;
			kind->wave_parts[0] = 1;
			kind->wave_delay[0] = h3_cache_readf(cache, event + 0x10);
			kind->last_event = k;
			kind->velocity[0] = h3_cache_readf(cache, part + 0x20);
			kind->velocity[1] = h3_cache_readf(cache, part + 0x24);
			kind->cone = h3_cache_readf(cache, part + 0x30);
			kind->delay = h3_cache_readf(cache, event + 0x10);
			kind->timer = h3_cache_readf(cache, u.address + 0x110 + object_shift);
			if (kind->timer < h3_cache_readf(cache, u.address + 0x10C + object_shift))
				kind->timer = h3_cache_readf(cache, u.address + 0x10C + object_shift);
			kind->range = h3_cache_readf(cache, u.address + 0x118 + object_shift);
			kind->gravity = h3_cache_readf(cache, u.address + 0x224 + object_shift);
			if (!(kind->velocity[1] > 0.0f))
				kind->velocity[0] = kind->velocity[1] = h3_cache_readf(cache, u.address + 0x23C + object_shift);
			h3g_damage_read(cache, h3_cache_reference(cache, u.address + 0x158 + object_shift), &kind->damage);
			if (!kind->damage.valid)
				h3g_damage_read(cache, h3_cache_reference(cache, u.address + 0x1F0 + object_shift), &kind->damage);
		}
	}
	/* each kind's attached effect, and whether it is a fire (its first event
	has a damage part: the damage its loop does) */
	for (k = 0; k < type->kind_count; k++)
	{
		struct h3g_kind *kind = &type->kinds[k];
		long thrown = kind->effect, attachment_count, j;
		boolean every_update = FALSE;
		unsigned long attachments;
		struct h3_cache_tag u;

		kind->effect = NONE;
		kind->effect_tag = NONE;
		if (!h3_cache_tag_get(cache, thrown, &u) || !h3_cache_block(cache, u.address + 0xBC, 0x20, &attachment_count, &attachments))
			continue;
		for (j = 0; j < attachment_count && kind->effect == NONE; j++)
		{
			if (h3_cache_read32(cache, attachments + 0x20 * (unsigned long)j) == 'effe')
				kind->effect = h3_cache_reference(cache, attachments + 0x20 * (unsigned long)j);
		}
		if (kind->effect != NONE && h3_cache_tag_get(cache, kind->effect, &e) && e.address &&
			h3_cache_block(cache, e.address + 0x2C, 0x44, &event_count, &events) && event_count > 0)
		{
			unsigned long parts;
			long part_count, p;

			kind->interval = h3_cache_readf(cache, events + 0x1C);
			if (h3_cache_block(cache, events + 0x20, 0x60, &part_count, &parts))
			{
				for (p = 0; p < part_count && !kind->fire; p++)
				{
					long jpt = h3_cache_reference(cache, parts + 0x60 * (unsigned long)p + 0x10);
					struct h3_cache_tag d;

					if (jpt != NONE && h3_cache_tag_get(cache, jpt, &d) && d.group_tag == 'jpt!')
					{
						h3g_damage_read(cache, jpt, &kind->damage);
						kind->fire = TRUE;
						/* (a damage part made every update - its flags' bit 5, Halo 3's effects make such a part
						each update of its event, not once at the event's start -: the fire's damage every update.
						The firebomb's burn has it: its 0.5..1.0 points came once in the loop's 4 s here, 15..30 a
						second in Halo 3. HALO_H3_FIRE_EVERY_UPDATE=0: once an event, as before) */
						if ((h3_cache_read16(cache, parts + 0x60 * (unsigned long)p + 8) & (1 << 5)) &&
							!(getenv("HALO_H3_FIRE_EVERY_UPDATE") && !atoi(getenv("HALO_H3_FIRE_EVERY_UPDATE"))))
						{
							every_update = TRUE;
						}
					}
				}
			}
		}
		if (kind->fire && !(kind->interval >= 0.1f))
			kind->interval = 0.5f;
		if (kind->fire && every_update)
			kind->interval = 1.0f / (float)TICKS_PER_SECOND;
		/* (the parts' cones are 0 - the way each goes is its location's, the
		grenade's markers, not read here -: a stand-in spread. A fragment
		within 45 degrees of the axis; a fire thing one of several fanned
		out evenly at 70 degrees from it, a lone one straight along it) */
		if (!(kind->cone > 0.0f))
			kind->cone = kind->fire ? (kind->count > 1 ? 1.22f : 0.0f) : 0.785f;
		if (kind->effect != NONE && h3_cache_tag_name(cache, kind->effect))
		{
			snprintf(kind->effect_name, sizeof(kind->effect_name), "h3\\%s", h3_cache_tag_name(cache, kind->effect));
			h3g_effect_add(kind->effect);
		}
		/* (one with nothing to show or do - the firebomb's tertiary spawn -: not thrown) */
		if (kind->effect == NONE && !kind->damage.valid)
			kind->count = 0;
		if (h3g_spike_pattern(kind))
			platform_log("h3 grenades: %s throws its %d %s in %d waves of %d (after %.3f, %.3f, %.3f, %.3f s): each wave one from the middle and "
				"four about it, within 10 deg of the surface's normal", name, (int)kind->count, h3_cache_tag_name(cache, thrown), (int)kind->wave_count,
				(int)kind->wave_parts[0], kind->wave_delay[0], kind->wave_delay[1], kind->wave_delay[2], kind->wave_delay[3]);
		platform_log("h3 grenades: %s throws %d %s: %.1f..%.1f wu/s in %.0f deg after %.2f s, gravity %.2f, range %.1f, timer %.1f s; %s %s, "
			"damage %.1f..%.1f in %.2f..%.2f%s every %.2f s", name, (int)kind->count, h3_cache_tag_name(cache, thrown), kind->velocity[0],
			kind->velocity[1], kind->cone * 57.29578f, kind->delay, kind->gravity, kind->range, kind->timer, kind->fire ? "a fire," : "its effect",
			kind->effect_name[0] ? kind->effect_name : "none", kind->damage.lower, kind->damage.upper, kind->damage.radius[0], kind->damage.radius[1],
			kind->fire ? "" : " where it hits", kind->interval);
	}
	/* (the one that sticks: Halo 3's material responses attach - response 3 - on the ground's) */
	{
		long response_count;
		unsigned long responses;

		if (h3_cache_block(cache, t.address + 0x270 + object_shift, 0x40, &response_count, &responses))
		{
			for (k = 0; k < response_count && !type->sticks; k++)
			{
				if (h3_cache_read16(cache, responses + 0x40 * (unsigned long)k + 2) == 3)
					type->sticks = TRUE;
			}
		}
	}
	/* (h3-gren1 audit M3: the one that sticks to everything plays its own stick
	effect there - its material effects (proj 0x80) event 18, the default
	material's: the spike's fx\\attach -, not the stand-in's bounce) */
	if (type->sticks)
	{
		long foot = h3_cache_reference(cache, t.address + 0x80 + object_shift), count, q;
		unsigned long fevents, effects;
		struct h3_cache_tag f;

		if (foot != NONE && h3_cache_tag_get(cache, foot, &f) && h3_cache_block(cache, f.address, 0x24, &count, &fevents) && count > 18 &&
			h3_cache_block(cache, fevents + 0x24 * 18 + 0x18, 0x28, &count, &effects))
		{
			for (q = 0; q < count && !type->attach_effect[0]; q++)
			{
				char const *n = h3_cache_tag_name(cache, h3_cache_reference(cache, effects + 0x28 * (unsigned long)q));

				if (n && n[0])
				{
					long tag = h3_cache_reference(cache, effects + 0x28 * (unsigned long)q), j;

					snprintf(type->attach_effect, sizeof(type->attach_effect), "h3\\%s", n);
					/* (made by name with the rest, h3_effects.inc) */
					for (j = 0; j < h3g.effect_count && h3g.effects[j] != tag; j++)
						;
					if (j == h3g.effect_count && h3g.effect_count < H3G_MAXIMUM_EFFECTS)
						h3g.effects[h3g.effect_count++] = tag;
				}
			}
		}
	}
	if (type->kind_count > 0 || type->sticks)
		h3g.type_count++;
}

long h3_grenades_effect(
	long k)
{
	return k >= 0 && k < h3g.effect_count ? h3g.effects[k] : NONE;
}

/* ---------- private code: the game */

/* the made tags found; the one that sticks made to stick to everything */
static void h3g_resolve(void)
{
	short i, k;

	h3g.resolved = TRUE;
	for (i = 0; i < h3g.type_count; i++)
	{
		struct h3g_type *type = &h3g.types[i];

		type->made_tag = tag_loaded('proj', type->made);
		for (k = 0; k < type->kind_count; k++)
			type->kinds[k].effect_tag = type->kinds[k].effect_name[0] ? tag_loaded('effe', type->kinds[k].effect_name) : NONE;
		if (type->made_tag != NONE && type->sticks)
		{
			struct projectile_definition *definition = (struct projectile_definition *)tag_get('proj', type->made_tag);
			long count = definition->projectile.material_responses.count, r;
			long attach = type->attach_effect[0] ? tag_loaded('effe', type->attach_effect) : NONE;

			for (r = 0; r < count; r++)
			{
				struct projectile_material_response_definition *response =
					TAG_BLOCK_GET_ELEMENT(&definition->projectile.material_responses, r, struct projectile_material_response_definition);

				response->default_response = _projectile_material_response_attach;
				response->potential_response = _projectile_material_response_attach;
				if (attach != NONE && h3_gren1_on("EFFECTS"))
				{
					response->default_effect.group_tag = 'effe';
					response->default_effect.index = attach;
				}
			}
			platform_log("h3 grenades: %s: its stick effect %s: %s", type->made, type->attach_effect[0] ? type->attach_effect : "none",
				attach != NONE ? (h3_gren1_on("EFFECTS") ? "on every surface" : "not used (HALO_H3_GREN1_EFFECTS=0)") : "not made: the stand-in's kept");
			platform_log("h3 grenades: %s sticks to every surface (%ld material responses made attach)", type->made, count);
		}
		platform_log("h3 grenades: %s %s", type->made, type->made_tag != NONE ? "watched" : "not made: nothing done");
	}
	/* (a loaded damage effect the damage borrows the rest of: the widest of the level's frag grenade's that deals
	damage. The widest of them all is the kit's frag "shock wave", which deals none: its material modifiers are 0, so
	a spike's fragments and a firebomb's fires hit and took nothing. Nor the one a grenade stuck to a unit deals that
	unit. HALO_H3_GRENADE_DAMAGING=0: the widest whatever it deals, as before) */
	{
		struct tag_iterator tags;
		long tag;
		float widest = 0.0f;
		char const *setting = getenv("HALO_H3_GRENADE_DAMAGING");
		boolean damaging = !(setting && !atoi(setting));

		tag_iterator_new(&tags, DAMAGE_EFFECT_DEFINITION_TAG);
		while ((tag = tag_iterator_next(&tags)) != NONE)
		{
			struct damage_effect_definition *definition = damage_effect_definition_get(tag);
			char const *name = tag_get_name(tag);

			if (damaging && (!(definition->damage.damage_upper_bound > 0.0f) || (name && strstr(name, "attached"))))
				continue;
			if (definition->cutoff_radius > widest && name && strstr(name, "frag"))
				widest = definition->cutoff_radius, h3g.base_damage_tag = tag;
		}
		if (h3g_log())
		{
			struct damage_effect_definition const *base =
				h3g.base_damage_tag != NONE ? damage_effect_definition_get(h3g.base_damage_tag) : NULL;

			platform_log("h3 grenades: damage through %s (damage %.1f, material modifiers %.2f %.2f %.2f %.2f)",
				base ? tag_get_name(h3g.base_damage_tag) : "nothing (no damage effect loaded)",
				base ? base->damage.damage_upper_bound : 0.0f,
				base ? base->damage.material_modifiers[0] : 0.0f, base ? base->damage.material_modifiers[1] : 0.0f,
				base ? base->damage.material_modifiers[2] : 0.0f, base ? base->damage.material_modifiers[3] : 0.0f);
		}
	}
}

/* damage about a point: the borrowed damage effect with these values for the call. A network game's host deals a
thing thrown's whoever threw it (thrown: a client's player's too, which its machine no longer reports) */
static void h3g_damage(struct h3g_damage const *damage, real_point3d const *at, struct h3g_thrown const *t, float least_radius, boolean thrown)
{
	struct damage_effect_definition *definition, saved;
	struct damage_data data;

	if (!damage->valid || h3g.base_damage_tag == NONE)
		return;
	definition = damage_effect_definition_get(h3g.base_damage_tag);
	saved = *definition;
	definition->falloff_radius = damage->radius[0];
	definition->cutoff_radius = damage->radius[1] > least_radius ? damage->radius[1] : least_radius;
	definition->damage.area_of_effect_core_radius = damage->core;
	definition->damage.damage_minimum = damage->lower;
	definition->damage.damage_lower_bound = damage->upper;
	definition->damage.damage_upper_bound = damage->upper;
	definition->damage.instantaneous_acceleration = damage->acceleration;
	damage_data_new(&data, h3g.base_damage_tag);
	data.origin = *at;
	data.epicenter = *at;
	data.owner_object_index = t->owner_object_index != NONE && object_try_and_get(t->owner_object_index) ? t->owner_object_index : NONE;
	data.owner_player_index = t->owner_player_index;
	data.owner_team_index = t->owner_team_index;
	data.scale = 1.0f;
	data.multiplier = 1.0f;
	{
		struct collision_result unused;
		real_vector3d down = { 0.0f, 0.0f, -0.01f };

		memset(&unused, 0, sizeof(unused));
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_try_to_keep_location_valid_bit), at, &down, NONE, &unused) || unused.start_location.cluster_index != NONE)
		{
			data.location = unused.start_location;
		}
	}
	if (thrown && h3g_net_on() && game_connection() == _game_connection_network_server)
		network_damage_host_area(&data, NONE);
	else
		area_of_effect_cause_damage(&data, NONE);
	*definition = saved;
}

static long h3g_effect_at(long tag, real_point3d const *at, real_vector3d const *forward)
{
	char const *markers[1] = { "" };

	if (tag == NONE)
		return NONE;
	return effect_new_unattached_from_markers(tag, NONE, NULL, 1, markers, at, forward, 1.0f, 1.0f, NULL, NULL, FALSE);
}

/* a random direction within cone (radians) about axis */
static void h3g_direction(real_vector3d const *axis, float cone, unsigned long *seed, real_vector3d *out)
{
	real_vector3d a = *axis, u, v;
	float length = sqrtf(a.i * a.i + a.j * a.j + a.k * a.k);
	float c, s, phi, cos_t, sin_t;

	if (length < 0.001f)
		a.i = 0.0f, a.j = 0.0f, a.k = 1.0f, length = 1.0f;
	a.i /= length, a.j /= length, a.k /= length;
	/* (a frame about it) */
	if (fabsf(a.k) < 0.9f)
		u.i = -a.j, u.j = a.i, u.k = 0.0f;
	else
		u.i = 0.0f, u.j = -a.k, u.k = a.j;
	length = sqrtf(u.i * u.i + u.j * u.j + u.k * u.k);
	u.i /= length, u.j /= length, u.k /= length;
	v.i = a.j * u.k - a.k * u.j;
	v.j = a.k * u.i - a.i * u.k;
	v.k = a.i * u.j - a.j * u.i;
	if (cone > 3.14159265f)
		cone = 3.14159265f;
	cos_t = 1.0f - (1.0f - cosf(cone)) * h3g_random(seed);
	sin_t = sqrtf(1.0f - cos_t * cos_t > 0.0f ? 1.0f - cos_t * cos_t : 0.0f);
	phi = 6.2831853f * h3g_random(seed);
	c = cosf(phi) * sin_t;
	s = sinf(phi) * sin_t;
	out->i = a.i * cos_t + u.i * c + v.i * s;
	out->j = a.j * cos_t + u.j * c + v.j * s;
	out->k = a.k * cos_t + u.k * c + v.k * s;
}

/* a direction at angle (radians) from axis, turned the fraction of a
whole turn about it */
static void h3g_fan(real_vector3d const *axis, float angle, float fraction, real_vector3d *out)
{
	real_vector3d a = *axis, u, v;
	float length = sqrtf(a.i * a.i + a.j * a.j + a.k * a.k), phi = 6.2831853f * fraction;

	if (length < 0.001f)
		a.i = 0.0f, a.j = 0.0f, a.k = 1.0f, length = 1.0f;
	a.i /= length, a.j /= length, a.k /= length;
	if (fabsf(a.k) < 0.9f)
		u.i = -a.j, u.j = a.i, u.k = 0.0f;
	else
		u.i = 0.0f, u.j = -a.k, u.k = a.j;
	length = sqrtf(u.i * u.i + u.j * u.j + u.k * u.k);
	u.i /= length, u.j /= length, u.k /= length;
	v.i = a.j * u.k - a.k * u.j;
	v.j = a.k * u.i - a.i * u.k;
	v.k = a.i * u.j - a.j * u.i;
	out->i = a.i * cosf(angle) + (u.i * cosf(phi) + v.i * sinf(phi)) * sinf(angle);
	out->j = a.j * cosf(angle) + (u.j * cosf(phi) + v.j * sinf(phi)) * sinf(angle);
	out->k = a.k * cosf(angle) + (u.k * cosf(phi) + v.k * sinf(phi)) * sinf(angle);
}

/* ---------- private code: the network (h3_equipment.c's message, entry kind 5)

A detonation, 44 bytes, little endian:
	0	5
	1	flags: bit 0 it was stuck to what it went off on
	2	its number, the host's count this level (16 bits)
	4	its seed (32 bits)
	8	where it went off (3 floats, world units)
	20	the host's tick then
	24	the grenade: its made projectile's name's hash (FNV-1a, 32 bits)
	28	the axis its things leave about (3 x 16 bits signed: 32767 is 1)
	34	the grenade's forward (the same)
	40	its thrower's player (its index among the game's players, 16 bits; 0xFFFF none), 42 its team (0xFF none)
The host sends it reliably to every client as the grenade goes off.

One of its things ended, as the host has it (flags bit 1), each as it ends: a fragment that struck something, a fire
that came down and burns:
	0	5
	1	flags: bit 1 (2) a thing's end; bit 2 (4) it struck an object; bit 3 (8) a fire, burning there from then
	2	the detonation's number (16 bits)
	4	the thing: its kind times 100 and its place among the kind's (16 bits)
	8	where it ended (3 floats)
	20	the host's tick then
	24	the grenade (the detonation's hash)
	28	the object it struck (its datum index, which every machine's copy shares; -1 none)
	32	a fire's surface normal (3 x 16 bits signed)
A client's things strike the level and its scenery as the host's do, but not the units, vehicles and the
rest that move, which no two machines have in quite the same place: what they strike, and where a fire comes
down on one, is the host's word. So what a client sees a fragment strike is what the host dealt the damage
to. */

static unsigned long h3g_hash(char const *name)
{
	unsigned long hash = 2166136261UL;

	for (; *name; name++)
		hash = ((hash ^ (unsigned char)*name) * 16777619UL) & 0xFFFFFFFFUL;
	return hash ? hash : 1;
}

static void h3g_put32(unsigned char *bytes, unsigned long value)
{
	bytes[0] = (unsigned char)value, bytes[1] = (unsigned char)(value >> 8), bytes[2] = (unsigned char)(value >> 16),
		bytes[3] = (unsigned char)(value >> 24);
}

static unsigned long h3g_get32(unsigned char const *bytes)
{
	return (unsigned long)bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 | (unsigned long)bytes[3] << 24;
}

static void h3g_put_real(unsigned char *bytes, float value)
{
	uint32_t bits;

	memcpy(&bits, &value, sizeof(bits));
	h3g_put32(bytes, bits);
}

static float h3g_get_real(unsigned char const *bytes)
{
	uint32_t bits = (uint32_t)h3g_get32(bytes);
	float value;

	memcpy(&value, &bits, sizeof(value));
	/* (a number the game can take) */
	return value == value && value > -100000.0f && value < 100000.0f ? value : 0.0f;
}

static void h3g_put_unit(unsigned char *bytes, real_vector3d const *vector)
{
	float const parts[3] = { vector->i, vector->j, vector->k };
	int i;

	for (i = 0; i < 3; i++)
	{
		long q = lroundf(PIN(parts[i], -1.0f, 1.0f) * 32767.0f);

		bytes[2 * i] = (unsigned char)(q & 0xFF), bytes[2 * i + 1] = (unsigned char)((q >> 8) & 0xFF);
	}
}

static void h3g_get_unit(unsigned char const *bytes, real_vector3d *vector)
{
	float parts[3];
	int i;

	for (i = 0; i < 3; i++)
		parts[i] = (float)(short)(bytes[2 * i] | bytes[2 * i + 1] << 8) / 32767.0f;
	vector->i = parts[0], vector->j = parts[1], vector->k = parts[2];
}

static void h3g_detonation_put(struct h3g_detonation const *d, unsigned char *entry)
{
	long player = d->owner_player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(d->owner_player_index) : 0xFFFF;

	memset(entry, 0, H3G_NET_ENTRY_SIZE);
	entry[0] = H3G_NET_DETONATION;
	entry[1] = (unsigned char)(d->stuck ? 1 : 0);
	entry[2] = (unsigned char)d->number, entry[3] = (unsigned char)(d->number >> 8);
	h3g_put32(entry + 4, d->seed);
	h3g_put_real(entry + 8, d->at.x);
	h3g_put_real(entry + 12, d->at.y);
	h3g_put_real(entry + 16, d->at.z);
	h3g_put32(entry + 20, (unsigned long)d->host_tick);
	h3g_put32(entry + 24, h3g_hash(h3g.types[d->type].made));
	h3g_put_unit(entry + 28, &d->axis);
	h3g_put_unit(entry + 34, &d->forward);
	entry[40] = (unsigned char)player, entry[41] = (unsigned char)(player >> 8);
	entry[42] = (unsigned char)(d->owner_team_index != NONE ? d->owner_team_index : 0xFF);
}

/* an entry read: FALSE if it names no grenade type of this level's */
static boolean h3g_detonation_get(unsigned char const *entry, struct h3g_detonation *d)
{
	unsigned long hash = h3g_get32(entry + 24);
	short type;

	if (entry[0] != H3G_NET_DETONATION)
		return FALSE;
	for (type = 0; type < h3g.type_count && h3g_hash(h3g.types[type].made) != hash; type++)
		;
	if (type >= h3g.type_count || h3g.types[type].made_tag == NONE)
		return FALSE;
	memset(d, 0, sizeof(*d));
	d->type = type;
	d->stuck = (entry[1] & 1) != 0;
	d->number = (unsigned short)(entry[2] | entry[3] << 8);
	d->seed = h3g_get32(entry + 4);
	d->at.x = h3g_get_real(entry + 8);
	d->at.y = h3g_get_real(entry + 12);
	d->at.z = h3g_get_real(entry + 16);
	d->host_tick = (long)(int)h3g_get32(entry + 20);
	h3g_get_unit(entry + 28, &d->axis);
	h3g_get_unit(entry + 34, &d->forward);
	d->owner_object_index = NONE;
	d->owner_player_index = NONE;
	d->owner_team_index = entry[42] != 0xFF ? (short)entry[42] : NONE;
	return TRUE;
}

/* (the host) an entry for this tick's message to every client */
static void h3g_net_send(unsigned char const *entry)
{
	if (h3g_net.sent_count >= H3G_NET_SENT)
	{
		struct
		{
			struct distributed_message_header header;
			unsigned char entries[H3G_NET_SENT][H3G_NET_ENTRY_SIZE];
		} message;

		memcpy(message.entries, h3g_net.sent, sizeof(message.entries));
		distributed_send(&message, _distributed_message_h3_equipment, h3g_net.sent_count,
			(word)(sizeof(message.header) + (size_t)h3g_net.sent_count * H3G_NET_ENTRY_SIZE), _distributed_to_clients_reliably);
		h3g_net.sent_count = 0;
	}
	memcpy(h3g_net.sent[h3g_net.sent_count++], entry, H3G_NET_ENTRY_SIZE);
}

static void h3g_net_flush(void)
{
	struct
	{
		struct distributed_message_header header;
		unsigned char entries[H3G_NET_SENT][H3G_NET_ENTRY_SIZE];
	} message;

	if (!h3g_net.sent_count)
		return;
	if (game_connection() == _game_connection_network_server)
	{
		memcpy(message.entries, h3g_net.sent, (size_t)h3g_net.sent_count * H3G_NET_ENTRY_SIZE);
		distributed_send(&message, _distributed_message_h3_equipment, h3g_net.sent_count,
			(word)(sizeof(message.header) + (size_t)h3g_net.sent_count * H3G_NET_ENTRY_SIZE), _distributed_to_clients_reliably);
	}
	h3g_net.sent_count = 0;
}

/* whether this machine tells its clients its things' ends */
static boolean h3g_net_tells(void)
{
	return h3g_net_on() && game_connection() == _game_connection_network_server;
}

/* (the host) one of its things ended: where, on what (NONE the level), a fire burning there */
static void h3g_net_end(struct h3g_thrown const *t, long object_index, boolean fire, long now)
{
	unsigned char entry[H3G_NET_ENTRY_SIZE];

	memset(entry, 0, sizeof(entry));
	entry[0] = H3G_NET_DETONATION;
	entry[1] = (unsigned char)(H3G_NET_END | (object_index != NONE ? H3G_NET_END_OBJECT : 0) | (fire ? H3G_NET_END_FIRE : 0));
	entry[2] = (unsigned char)t->detonation, entry[3] = (unsigned char)(t->detonation >> 8);
	entry[4] = (unsigned char)t->n, entry[5] = (unsigned char)((unsigned short)t->n >> 8);
	h3g_put_real(entry + 8, t->position.x);
	h3g_put_real(entry + 12, t->position.y);
	h3g_put_real(entry + 16, t->position.z);
	h3g_put32(entry + 20, (unsigned long)now);
	h3g_put32(entry + 24, h3g_hash(h3g.types[t->type].made));
	h3g_put32(entry + 28, (unsigned long)object_index);
	h3g_put_unit(entry + 32, &t->normal);
	h3g_net_send(entry);
}

static void h3g_thrown_step(struct h3g_thrown *t, long now, boolean shown);

/* what a detonation throws, where it went off: seed NULL draws from the game's (as before); elapsed, the ticks since
it went off (a client told late): those flown here and now, unseen */
static void h3g_throw(struct h3g_detonation const *d, unsigned long *seed, long elapsed)
{
	struct h3g_type const *type = &h3g.types[d->type];
	real_point3d at = d->at;
	real_vector3d axis = d->axis;
	long now = game_time_get(), born = now - elapsed, tick;
	struct h3g_thrown *made_things[H3G_MAXIMUM_THROWN];
	short k;
	int made = 0;

	for (k = 0; k < type->kind_count; k++)
	{
		struct h3g_kind const *kind = &type->kinds[k];
		short n;

		for (n = 0; n < kind->count; n++)
		{
			struct h3g_thrown *t = NULL;
			real_vector3d direction;
			float speed;
			int i;

			for (i = 0; i < H3G_MAXIMUM_THROWN && !t; i++)
			{
				if (h3g_live()->thrown[i].type == NONE)
					t = &h3g_live()->thrown[i];
			}
			if (!t)
				break;
			memset(t, 0, sizeof(*t));
			t->type = d->type;
			t->kind = k;
			t->position = at;
			if (h3g_spike_pattern(kind))
			{
				/* (the n-th of its wave: from the middle, or one of the four around it on the surface) */
				struct h3g_spike_wave const *wave = &h3g_spike_waves[n / 5];
				float const *off = n % 5 ? wave->around : wave->middle;
				float angle, fraction;

				if (n % 5)
				{
					real_vector3d u = d->forward, v;
					float along = u.i * axis.i + u.j * axis.j + u.k * axis.k, length;
					float turn = (wave->turn + 90.0f * (float)(n % 5 - 1)) * 0.0174532925f;

					/* (a frame on the surface: the grenade's own forward laid on it, where it has one) */
					u.i -= axis.i * along, u.j -= axis.j * along, u.k -= axis.k * along;
					length = sqrtf(u.i * u.i + u.j * u.j + u.k * u.k);
					if (length < 0.1f)
					{
						if (fabsf(axis.k) < 0.9f)
							u.i = -axis.j, u.j = axis.i, u.k = 0.0f;
						else
							u.i = 1.0f, u.j = 0.0f, u.k = 0.0f;
						along = u.i * axis.i + u.j * axis.j + u.k * axis.k;
						u.i -= axis.i * along, u.j -= axis.j * along, u.k -= axis.k * along;
						length = sqrtf(u.i * u.i + u.j * u.j + u.k * u.k);
					}
					u.i /= length, u.j /= length, u.k /= length;
					v.i = axis.j * u.k - axis.k * u.j;
					v.j = axis.k * u.i - axis.i * u.k;
					v.k = axis.i * u.j - axis.j * u.i;
					t->position.x += (u.i * cosf(turn) + v.i * sinf(turn)) * wave->out;
					t->position.y += (u.j * cosf(turn) + v.j * sinf(turn)) * wave->out;
					t->position.z += (u.k * cosf(turn) + v.k * sinf(turn)) * wave->out;
				}
				/* (in this order: the draws are the seed's, one after another) */
				angle = (off[0] + (off[1] - off[0]) * h3g_random(seed)) * 0.0174532925f;
				fraction = h3g_random(seed);
				h3g_fan(&axis, angle, fraction, &direction);
			}
			else if (kind->fire && kind->count > 1)
				h3g_fan(&axis, kind->cone, (float)n / (float)kind->count, &direction);
			else
				h3g_direction(&axis, kind->cone, seed, &direction);
			speed = kind->velocity[0] + (kind->velocity[1] - kind->velocity[0]) * h3g_random(seed);
			/* (a lone fire thing - the primary impact -: where the grenade burst) */
			if (kind->fire && kind->count == 1)
				speed = 0.0f;
			t->velocity.i = direction.i * speed / (float)TICKS_PER_SECOND;
			t->velocity.j = direction.j * speed / (float)TICKS_PER_SECOND;
			t->velocity.k = direction.k * speed / (float)TICKS_PER_SECOND;
			t->born_tick = born;
			t->starts_tick = t->born_tick + (long)(kind->delay * (float)TICKS_PER_SECOND);
			/* (a wave a tick, the first four ticks after the grenade is gone) */
			if (h3g_spike_pattern(kind))
				t->starts_tick = t->born_tick + 4 + n / 5;
			t->effect = NONE;
			t->normal = axis;
			t->owner_object_index = d->owner_object_index;
			t->owner_player_index = d->owner_player_index;
			t->owner_team_index = d->owner_team_index;
			t->detonation = d->number;
			t->n = (short)(k * 100 + n);
			made_things[made++] = t;
			if (h3g_log())
				platform_log("h3 grenades: detonation %u thing %d.%d: from %.9g %.9g %.9g way %.9g %.9g %.9g at %.9g wu/s, %ld ticks on", (unsigned)d->number,
					(int)k, (int)n, t->position.x, t->position.y, t->position.z, direction.i, direction.j, direction.k, speed,
					(long)(t->starts_tick - t->born_tick));
			if (h3g_log() && !kind->fire)
				platform_log("h3 grenades: thrown %d: from %+.3f %+.3f %+.3f of the grenade, %.2f wu/s, %.1f deg off its axis, %ld ticks on", (int)n,
					t->position.x - at.x, t->position.y - at.y, t->position.z - at.z, speed,
					acosf(PIN(direction.i * axis.i + direction.j * axis.j + direction.k * axis.k, -1.0f, 1.0f)) * 57.29578f,
					(long)(t->starts_tick - t->born_tick));
		}
	}
	/* (told late: flown on, unseen, to where the host's are now) */
	for (tick = born; tick < now; tick++)
	{
		int i;

		for (i = 0; i < made; i++)
		{
			if (made_things[i]->type != NONE && tick >= made_things[i]->starts_tick)
				h3g_thrown_step(made_things[i], tick, FALSE);
		}
	}
	if (h3g_log())
		platform_log("h3 grenades: %s detonated at %.2f %.2f %.2f (tick %ld, %s, axis %.2f %.2f %.2f): %d things thrown; detonation %u, seed %08lx, "
			"host tick %ld, %ld ticks late", type->made, at.x, at.y, at.z, (long)now, d->stuck ? "stuck" : "loose", axis.i, axis.j, axis.k, made,
			(unsigned)d->number, (unsigned long)d->seed, (long)d->host_tick, elapsed);
}

/* a watched grenade gone: what its detonation throws, from where it was */
static void h3g_detonated(struct h3g_watched const *w)
{
	struct h3g_detonation d;
	real_point3d at = w->position;
	real_vector3d axis = { 0.0f, 0.0f, 1.0f };
	struct collision_result hit;

	/* (where it hit, along its way: the surface's normal; one stuck: its way back out) */
	memset(&hit, 0, sizeof(hit));
	if (w->attached)
		axis = w->normal;
	else
	{
		real_vector3d step = w->velocity;

		step.i *= 2.0f, step.j *= 2.0f, step.k *= 2.0f;
		if (step.i * step.i + step.j * step.j + step.k * step.k < 0.0001f)
			step.i = 0.0f, step.j = 0.0f, step.k = -0.3f;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
			FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &at, &step, w->object_index, &hit))
		{
			at = hit.point;
			axis = hit.plane.n;
		}
	}
	at.x += axis.i * 0.05f, at.y += axis.j * 0.05f, at.z += axis.k * 0.05f;
	memset(&d, 0, sizeof(d));
	d.type = w->type;
	d.stuck = w->attached;
	d.host_tick = game_time_get();
	d.at = at;
	d.axis = axis;
	d.forward = w->forward;
	d.owner_object_index = w->owner_object_index;
	d.owner_player_index = w->owner_player_index;
	d.owner_team_index = w->owner_team_index;
	if (!h3g_net_on())
	{
		h3g_throw(&d, NULL, 0);
		return;
	}
	/* (its own seed, from the game's numbers; thrown as the entry reads back, as every client throws it) */
	{
		unsigned long *game_seed = get_global_random_seed_address();
		unsigned char entry[H3G_NET_ENTRY_SIZE];
		struct h3g_detonation back;
		unsigned long seed;

		d.seed = (unsigned long)seed_random(game_seed) << 16;
		d.seed |= seed_random(game_seed);
		d.number = ++h3g_net.number;
		h3g_detonation_put(&d, entry);
		if (!h3g_detonation_get(entry, &back))
			return;
		back.owner_object_index = d.owner_object_index;
		back.owner_player_index = d.owner_player_index;
		back.owner_team_index = d.owner_team_index;
		if (h3g_net_tells())
			h3g_net_send(entry);
		seed = back.seed;
		h3g_throw(&back, &seed, 0);
	}
}

/* the made grenades watched: one gone has detonated */
static void h3g_watch(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long now = game_time_get();
	int i;

	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct projectile_datum *projectile = (struct projectile_datum *)object;
		struct h3g_watched *w = NULL, *free_one = NULL;
		short type;

		for (type = 0; type < h3g.type_count && h3g.types[type].made_tag != object->definition_index; type++)
			;
		if (type >= h3g.type_count)
			continue;
		for (i = 0; i < H3G_MAXIMUM_WATCHED && !w; i++)
		{
			if (h3g_live()->watched[i].object_index == iterator.index)
				w = &h3g_live()->watched[i];
			else if (h3g_live()->watched[i].object_index == NONE && !free_one)
				free_one = &h3g_live()->watched[i];
		}
		if (!w)
		{
			if (!free_one)
				continue;
			w = free_one;
			memset(w, 0, sizeof(*w));
			w->object_index = iterator.index;
			w->type = type;
			if (h3g_log())
				platform_log("h3 grenades: %s %08lx in flight (tick %ld)", h3g.types[type].made, (unsigned long)iterator.index, (long)now);
		}
		w->seen_tick = now;
		object_get_origin(iterator.index, &w->position);
		w->velocity = object->object.translational_velocity;
		w->forward = object->object.forward;
		w->attached = TEST_FLAG(projectile->projectile.flags, H3G_PROJECTILE_ATTACHED_BIT) || object->object.parent_object_index != NONE;
		if (!w->attached)
		{
			if (w->velocity.i * w->velocity.i + w->velocity.j * w->velocity.j + w->velocity.k * w->velocity.k > 0.000001f)
				w->flight = w->velocity;
			w->normal_known = FALSE;
		}
		else if (!w->normal_known)
		{
			/* (stuck: the surface it stuck to, along its last way; on a unit, that way back) */
			struct collision_result hit;
			real_point3d from = w->position;
			real_vector3d way = w->flight;
			float length = sqrtf(way.i * way.i + way.j * way.j + way.k * way.k);

			w->normal_known = TRUE;
			if (length < 0.0001f)
				way.i = 0.0f, way.j = 0.0f, way.k = -1.0f, length = 1.0f;
			way.i /= length, way.j /= length, way.k /= length;
			w->normal.i = -way.i, w->normal.j = -way.j, w->normal.k = -way.k;
			from.x -= way.i * 0.3f, from.y -= way.j * 0.3f, from.z -= way.k * 0.3f;
			way.i *= 0.6f, way.j *= 0.6f, way.k *= 0.6f;
			memset(&hit, 0, sizeof(hit));
			if (object->object.parent_object_index == NONE &&
				collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
				FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
				&from, &way, iterator.index, &hit))
			{
				w->normal = hit.plane.n;
			}
		}
		w->owner_object_index = object->object.owner_object_index;
		w->owner_player_index = object->object.owner_player_index;
		w->owner_team_index = object->object.owner_team_index;
	}
	for (i = 0; i < H3G_MAXIMUM_WATCHED; i++)
	{
		struct h3g_watched *w = &h3g_live()->watched[i];

		if (w->object_index == NONE || w->seen_tick == now)
			continue;
		/* (a network client: what it throws is the host's word, h3g_net_told_throw) */
		if (h3g_follows())
		{
			if (h3g_log())
				platform_log("h3 grenades: %s %08lx gone at %.2f %.2f %.2f (tick %ld): its things the host's", h3g.types[w->type].made,
					(unsigned long)w->object_index, w->position.x, w->position.y, w->position.z, (long)now);
		}
		else
			h3g_detonated(w);
		w->object_index = NONE;
	}
}

/* a thing thrown, at tick now: a fragment flies and hits, a fire falls and burns. Not shown (flown on, told late):
no effect played, no damage dealt. A client deals none of it: the host does, whoever threw it */
static void h3g_thrown_step(struct h3g_thrown *t, long now, boolean shown)
{
	struct h3g_kind const *kind = &h3g.types[t->type].kinds[t->kind];
	struct collision_result hit;
	real_vector3d step;
	float length;
	boolean follows = h3g_follows(), deals = shown && !follows;
	/* (a client: the level and its scenery; what moves, the host's word) */
	unsigned long what = follows ? FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_front_facing_surfaces_bit) : FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) |
		FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_bipeds_bit) | FLAG(_collision_test_objects_vehicles_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_front_facing_surfaces_bit);

	/* (a client's fragment that struck something: the host's word did not come, so its own end stands) */
	if (t->held_until)
	{
		if (now >= t->held_until)
		{
			if (h3g_log())
				platform_log("h3 grenades: detonation %u thing %d.%d: a fragment hit %s %08lx (player -1) at %.9g %.9g %.9g after %.2f wu (tick %ld), "
					"its damage the host's", (unsigned)t->detonation, (int)(t->n / 100), (int)(t->n % 100), t->held_object != NONE ? "object" : "the level",
					(unsigned long)t->held_object, t->position.x, t->position.y, t->position.z, t->travelled, t->held_until - H3G_NET_HOLD_TICKS - t->born_tick);
			t->type = NONE;
		}
		return;
	}
	if (t->burning)
	{
		if (now >= t->burn_until)
		{
			if (t->effect != NONE && datum_try_and_get(effect_data, t->effect))
				effect_stop(t->effect, FALSE);
			t->type = NONE;
			return;
		}
		if (shown && (t->effect == NONE || !datum_try_and_get(effect_data, t->effect)))
			t->effect = h3g_effect_at(kind->effect_tag, &t->position, &t->normal);
		if (now >= t->next_damage)
		{
			if (deals)
				h3g_damage(&kind->damage, &t->position, t, 0.0f, TRUE);
			t->next_damage = now + (long)(kind->interval * (float)TICKS_PER_SECOND + 0.5f);
		}
		return;
	}
	/* (flying) */
	t->velocity.k -= global_gravity * (kind->gravity > 0.0f ? kind->gravity : 0.0f);
	step = t->velocity;
	memset(&hit, 0, sizeof(hit));
	if (collision_test_vector(what, &t->position, &step, NONE, &hit))
	{
		t->position = hit.point;
		t->position.x += hit.plane.n.i * 0.02f, t->position.y += hit.plane.n.j * 0.02f, t->position.z += hit.plane.n.k * 0.02f;
		if (kind->fire)
		{
			/* (landed: it burns; on a wall it slides down) */
			if (hit.plane.n.k > 0.4f || hit.type == _collision_result_object)
			{
				t->burning = TRUE;
				t->normal = hit.plane.n;
				t->burn_until = now + (long)((kind->timer > 0.5f ? kind->timer : 0.5f) * (float)TICKS_PER_SECOND);
				t->next_damage = now;
				t->effect = NONE;
				if (h3g_net_tells())
					h3g_net_end(t, hit.type == _collision_result_object ? hit.object_index : NONE, TRUE, now);
				if (h3g_log())
					platform_log("h3 grenades: detonation %u thing %d.%d: a fire burns at %.9g %.9g %.9g for %.1f s (tick %ld)", (unsigned)t->detonation,
						(int)(t->n / 100), (int)(t->n % 100), t->position.x, t->position.y, t->position.z, kind->timer, now - t->born_tick);
			}
			else
			{
				float into = t->velocity.i * hit.plane.n.i + t->velocity.j * hit.plane.n.j + t->velocity.k * hit.plane.n.k;

				t->velocity.i -= into * hit.plane.n.i, t->velocity.j -= into * hit.plane.n.j, t->velocity.k -= into * hit.plane.n.k;
			}
		}
		/* (a client's: held for the host's word) */
		else if (follows)
		{
			t->held_until = now + H3G_NET_HOLD_TICKS;
			t->held_object = hit.type == _collision_result_object ? hit.object_index : NONE;
		}
		else
		{
			if (h3g_log())
			{
				struct unit_datum *unit = hit.type == _collision_result_object ?
					(struct unit_datum *)object_try_and_get_and_verify_type(hit.object_index, _object_mask_unit) : NULL;
				long player = unit && unit->unit.player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) : NONE;

				platform_log("h3 grenades: detonation %u thing %d.%d: a fragment hit %s %08lx (player %ld) at %.9g %.9g %.9g after %.2f wu (tick %ld)%s",
					(unsigned)t->detonation, (int)(t->n / 100), (int)(t->n % 100), hit.type == _collision_result_object ? "object" : "the level",
					(unsigned long)(hit.type == _collision_result_object ? hit.object_index : NONE), player, t->position.x, t->position.y, t->position.z,
					t->travelled, now - t->born_tick, deals ? ", its damage dealt here" : shown ? ", its damage the host's" : ", flown on unseen");
			}
			if (deals)
				h3g_damage(&kind->damage, &t->position, t, 0.25f, TRUE);
			if (h3g_net_tells())
				h3g_net_end(t, hit.type == _collision_result_object ? hit.object_index : NONE, FALSE, now);
			t->type = NONE;
		}
		return;
	}
	t->position.x += step.i, t->position.y += step.j, t->position.z += step.k;
	length = sqrtf(step.i * step.i + step.j * step.j + step.k * step.k);
	t->travelled += length;
	if (shown && !kind->fire && (now - t->born_tick) % H3G_TRAIL_EVERY == 0 && length > 0.0001f)
	{
		real_vector3d forward = { step.i / length, step.j / length, step.k / length };

		h3g_effect_at(kind->effect_tag, &t->position, &forward);
	}
	/* (its range flown, out of the level, or a fire that never lands) */
	if (t->position.z < -5000.0f || now - t->born_tick > 10 * TICKS_PER_SECOND ||
		(!kind->fire && ((kind->range > 0.0f && t->travelled >= kind->range) ||
		(!(kind->range > 0.0f) && kind->timer > 0.0f && now - t->starts_tick >= (long)(kind->timer * (float)TICKS_PER_SECOND)))))
	{
		t->type = NONE;
	}
	/* (a fire thing past its range: down from there) */
	else if (kind->fire && kind->range > 0.0f && t->travelled >= kind->range && (t->velocity.i != 0.0f || t->velocity.j != 0.0f))
	{
		t->velocity.i = t->velocity.j = 0.0f;
		if (t->velocity.k > 0.0f)
			t->velocity.k = 0.0f;
	}
}

/* the things thrown, this tick */
static void h3g_thrown_update(void)
{
	long now = game_time_get();
	int i;

	for (i = 0; i < H3G_MAXIMUM_THROWN; i++)
	{
		struct h3g_thrown *t = &h3g_live()->thrown[i];

		if (t->type != NONE && now >= t->starts_tick)
			h3g_thrown_step(t, now, TRUE);
	}
}

/* (a client) the host's word that one of its things ended: this machine's copy ends there too - a fragment struck
what the host's did, a fire burns where the host's came down */
static void h3g_net_ended(unsigned char const *entry, long host_now)
{
	unsigned short number = (unsigned short)(entry[2] | entry[3] << 8);
	short n = (short)(unsigned short)(entry[4] | entry[5] << 8);
	unsigned long hash = h3g_get32(entry + 24);
	long object_index = (long)(int)h3g_get32(entry + 28), now = game_time_get(), host_tick = (long)(int)h3g_get32(entry + 20);
	struct h3g_thrown *t = NULL;
	int i;

	for (i = 0; i < H3G_MAXIMUM_THROWN && !t; i++)
	{
		struct h3g_thrown *c = &h3g_live()->thrown[i];

		if (c->type != NONE && c->detonation == number && c->n == n && h3g_hash(h3g.types[c->type].made) == hash)
			t = c;
	}
	/* (one that struck the level ends here as the host's did, on its own) */
	if (!t)
	{
		if (h3g_log() && (entry[1] & (H3G_NET_END_OBJECT | H3G_NET_END_FIRE)))
			platform_log("h3 grenades: detonation %u thing %d.%d: the host's end on %s, this machine's had ended", (unsigned)number, (int)(n / 100),
				(int)(n % 100), (entry[1] & H3G_NET_END_OBJECT) ? "an object" : "the level");
		return;
	}
	t->position.x = h3g_get_real(entry + 8);
	t->position.y = h3g_get_real(entry + 12);
	t->position.z = h3g_get_real(entry + 16);
	if (entry[1] & H3G_NET_END_FIRE)
	{
		struct h3g_kind const *kind = &h3g.types[t->type].kinds[t->kind];
		long late = host_now != NONE && host_now > host_tick ? host_now - host_tick : 0;

		if (t->effect != NONE && datum_try_and_get(effect_data, t->effect))
			effect_stop(t->effect, FALSE);
		t->effect = NONE;
		h3g_get_unit(entry + 32, &t->normal);
		t->burning = TRUE;
		t->velocity.i = t->velocity.j = t->velocity.k = 0.0f;
		t->burn_until = now - late + (long)((kind->timer > 0.5f ? kind->timer : 0.5f) * (float)TICKS_PER_SECOND);
		t->next_damage = now;
		if (h3g_log())
			platform_log("h3 grenades: detonation %u thing %d.%d: a fire burns at %.9g %.9g %.9g for %.1f s (tick %ld), the host's word", (unsigned)number,
				(int)(n / 100), (int)(n % 100), t->position.x, t->position.y, t->position.z, kind->timer, now - t->born_tick);
		return;
	}
	if (h3g_log())
	{
		struct unit_datum *unit = object_index != NONE ? (struct unit_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_unit) : NULL;
		long player = unit && unit->unit.player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) : NONE;

		platform_log("h3 grenades: detonation %u thing %d.%d: a fragment hit %s %08lx (player %ld) at %.9g %.9g %.9g after %.2f wu (tick %ld), the host's word",
			(unsigned)number, (int)(n / 100), (int)(n % 100), object_index != NONE ? "object" : "the level", (unsigned long)object_index, player,
			t->position.x, t->position.y, t->position.z, t->travelled, host_now != NONE ? host_tick - host_now + now - t->born_tick : now - t->born_tick);
	}
	t->type = NONE;
}

/* (a client) the host's detonations heard since the last tick, thrown: late by the ticks since they went off; the ends
of their things the host told */
static void h3g_net_told_throw(void)
{
	long host_now = distributed_latest_host_time();
	short i;

	for (i = 0; i < h3g_net.told_count; i++)
	{
		struct h3g_detonation d;
		long elapsed;

		if (h3g_net.told[i][1] & H3G_NET_END)
		{
			h3g_net_ended(h3g_net.told[i], host_now);
			continue;
		}
		if (!h3g_detonation_get(h3g_net.told[i], &d))
		{
			if (h3g_log())
				platform_log("h3 grenades: the host's detonation names no grenade of this level's: not thrown");
			continue;
		}
		elapsed = host_now != NONE ? host_now - d.host_tick : 0;
		elapsed = elapsed < 0 ? 0 : elapsed > H3G_NET_CATCH_UP_TICKS ? H3G_NET_CATCH_UP_TICKS : elapsed;
		{
			unsigned long seed = d.seed;

			h3g_throw(&d, &seed, elapsed);
		}
	}
	h3g_net.told_count = 0;
}

/* ---------- public code: the game */

void h3_grenades_damage_read(struct h3_cache *cache, long tag, struct h3g_damage *damage)
{
	h3g_damage_read(cache, tag, damage);
}

void h3_grenades_blast(struct h3g_damage const *damage, long base_damage_tag, real_point3d const *at)
{
	struct h3g_thrown nobody;
	long saved = h3g.base_damage_tag;

	memset(&nobody, 0, sizeof(nobody));
	nobody.owner_object_index = nobody.owner_player_index = NONE;
	nobody.owner_team_index = NONE;
	h3g.base_damage_tag = base_damage_tag;
	h3g_damage(damage, at, &nobody, 0.0f, FALSE);
	h3g.base_damage_tag = saved;
}

void h3_grenades_net_told(void const *entry)
{
	if (!h3g_follows() || !h3_level_direct_loaded())
		return;
	h3g_net.heard++;
	if (h3g_net.told_count >= H3G_NET_TOLD)
	{
		h3g_net.dropped++;
		platform_log("h3 grenades: network: more than %d of the host's entries in a tick: one passed over", (int)H3G_NET_TOLD);
		return;
	}
	memcpy(h3g_net.told[h3g_net.told_count++], entry, H3G_NET_ENTRY_SIZE);
}

/* (a test's "@equip throw <spike|firebomb> [speed]": the made grenade
thrown from the first local player's head along its aim) */
boolean h3_grenades_test_throw(
	long unit_index,
	char const *which,
	float speed)
{
	struct object_datum *unit = object_try_and_get(unit_index);
	struct object_placement_data placement;
	real_vector3d aim;
	short type;
	long made;

	for (type = 0; type < h3g.type_count; type++)
	{
		if (strstr(h3g.types[type].made, !strcmp(which, "spike") ? "claymore" : which))
			break;
	}
	if (!unit || type >= h3g.type_count || h3g.types[type].made_tag == NONE)
		return FALSE;
	if (!TEST_FLAG(_object_mask_unit, unit->object.type))
		return FALSE;
	aim = ((struct unit_datum *)unit)->unit.aiming_vector;
	object_placement_data_new(&placement, h3g.types[type].made_tag, unit_index);
	object_get_origin(unit_index, &placement.position);
	placement.position.z += 0.6f;
	/* (its forward level, so the up stays perpendicular: the placement check) */
	{
		float flat = sqrtf(aim.i * aim.i + aim.j * aim.j);

		placement.forward.i = flat > 0.001f ? aim.i / flat : 1.0f;
		placement.forward.j = flat > 0.001f ? aim.j / flat : 0.0f;
		placement.forward.k = 0.0f;
		placement.up.i = placement.up.j = 0.0f;
		placement.up.k = 1.0f;
	}
	placement.translational_velocity.i = aim.i * speed / (float)TICKS_PER_SECOND;
	placement.translational_velocity.j = aim.j * speed / (float)TICKS_PER_SECOND;
	placement.translational_velocity.k = (aim.k * speed + 2.0f) / (float)TICKS_PER_SECOND;
	placement.position.x += aim.i * 0.5f, placement.position.y += aim.j * 0.5f;
	made = object_new(&placement);
	platform_log("test command: equip throw: %s %s (%08lx)", h3g.types[type].made, made != NONE ? "thrown" : "not made", (unsigned long)made);
	return made != NONE;
}

/* (h3-gren1 audit, the violet plasma streak) a grenade's contrails start
when it leaves the hand: while it hangs from its thrower (in the hand, a
parent set) its contrail laid points in the parent's space beside the
camera, joined to its first point in the world - a streak across the view.
So a grenade with a parent has none (deleted), and gets them made as it
flies free. HALO_H3_GREN1_CONTRAIL=0: as before */
static void h3g_contrails_at_release(void)
{
	static int on = -1;
	struct game_globals *globals = scenario_get_game_globals();
	struct object_iterator iterator;
	struct object_datum *object;

	if (on < 0)
		on = h3_gren1_on("CONTRAIL");
	if (!on || !globals || globals->grenades.count <= 0)
		return;
	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		struct object_definition *definition;
		long g, k;
		boolean grenade = FALSE;

		for (g = 0; g < globals->grenades.count && !grenade; g++)
		{
			struct game_globals_grenade *e = TAG_BLOCK_GET_ELEMENT(&globals->grenades, g, struct game_globals_grenade);

			grenade = e && e->projectile.index == object->definition_index;
		}
		if (!grenade)
			continue;
		definition = (struct object_definition *)tag_get('obje', object->definition_index);
		for (k = 0; k < definition->object.attachments.count && k < MAXIMUM_NUMBER_OF_ATTACHMENTS_PER_OBJECT; k++)
		{
			struct object_attachment_definition *a = TAG_BLOCK_GET_ELEMENT(&definition->object.attachments, k, struct object_attachment_definition);

			if (a->type.group_tag != 'cont')
				continue;
			if (object->object.parent_object_index != NONE && object->object.attachment_indices[k] != NONE)
			{
				contrail_delete(object->object.attachment_indices[k]);
				object->object.attachment_indices[k] = NONE;
			}
			else if (object->object.parent_object_index == NONE && object->object.attachment_indices[k] == NONE && a->type.index != NONE)
			{
				object->object.attachment_indices[k] = contrail_new(a->type.index, iterator.index, (short)k);
				object->object.attachment_types[k] = _object_attachment_type_contrail;
			}
		}
	}
}

void h3_grenades_update(void)
{
	static long seen_serial = NONE;
	static long seen_scenario = NONE;
	int i;

	if (h3_level_direct_loaded())
		h3g_contrails_at_release();
	if (h3g.type_count == 0 || !h3_level_direct_loaded())
		return;
	if (seen_serial != h3g.serial || seen_scenario != global_scenario_index || game_time_get() < 2)
	{
		seen_serial = h3g.serial;
		seen_scenario = global_scenario_index;
		h3g.resolved = FALSE;
		for (i = 0; i < H3G_MAXIMUM_WATCHED; i++)
			h3g_live()->watched[i].object_index = NONE;
		for (i = 0; i < H3G_MAXIMUM_THROWN; i++)
			h3g_live()->thrown[i].type = NONE;
		memset(&h3g_net, 0, sizeof(h3g_net));
	}
	if (!h3g.resolved)
	{
		if (game_time_get() < 2)
			return;
		h3g_resolve();
	}
	h3g_watch();
	if (h3g_follows())
		h3g_net_told_throw();
	h3g_net.told_count = 0;
	h3g_thrown_update();
	h3g_net_flush();
}

/* (the bind, made_bind.h: a level loaded with no make) the grenades' types and kinds as the make gathered them; its
serial one on, as the make's clear leaves it, so the next update resolves them again */
void h3_grenades_bind(struct made_bind *bind)
{
	__typeof__(h3g) *copy = made_bind_plain(bind, "h3g", &h3g, (unsigned long)sizeof(h3g));

	if (copy && !made_bind_writing(bind))
		copy->serial = h3g.serial + 1;
}

#else

void h3_grenades_bind(struct made_bind *bind)
{
	(void)bind;
}

void h3_grenades_clear(void)
{
}

void h3_grenades_gather(
	struct h3_cache *cache,
	char const *name,
	long projectile,
	unsigned long object_shift)
{
	(void)cache;
	(void)name;
	(void)projectile;
	(void)object_shift;
}

long h3_grenades_effect(
	long k)
{
	(void)k;
	return NONE;
}

void h3_grenades_update(void)
{
}

void h3_grenades_net_told(void const *entry)
{
	(void)entry;
}

boolean h3_grenades_test_throw(
	long unit_index,
	char const *which,
	float speed)
{
	(void)unit_index;
	(void)which;
	(void)speed;
	return FALSE;
}

#endif
