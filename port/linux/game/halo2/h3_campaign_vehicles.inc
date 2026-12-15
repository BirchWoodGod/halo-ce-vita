/*
H3_CAMPAIGN_VEHICLES.INC

(a part of h3_campaign.c) A Halo 3 mission's squads' vehicles and dropships,
as its scripts use them (round 3).

What is read (MCC's layout, Assembly's Halo3MCC scnr plugin names the
fields; offsets only):
- the vehicle palette (0xF0, 0x10 a reference);
- each squad's fire teams (0x30, 0x60 each: its vehicle 0x12, its placement
  script's name 0x18) and their starting locations (0x54, 0x88 each: name
  0x4, position 0x8, facing 0x18, its vehicle 0x30, its placement script's
  name 0x4C) - a starting location that rides a vehicle;
- the scripting data's point sets (0x41C: its first element, point sets 0,
  0x34 each - a name, points 0x20 of 0x3C each: a name, position 0x20).

What is done:
- a squad the scripts place that rides vehicles gets them: a vehicle this
  engine makes (h3_vehicles.c: the Warthog, Ghost, Wraith, Chopper, ...) is
  made where its starting location is, empty - the player can take it; a
  dropship (the Phantom, the Pelican: h3_level.c makes each a scenery kind
  of no placements, "h3\dropships\<palette index>") is made there and flown;
- the starting location's placement script (its command script) runs as a
  thread of the squad's vehicle: cs_fly_to / cs_fly_by / cs_go_to (a point
  of a point set) fly the dropship there at cs_vehicle_speed, the thread
  waiting until it is there; vehicle_load_magic and ai_vehicle_enter(_immediate)
  put a squad aboard (its actors taken out of the level), vehicle_unload sets
  them down on the ground under the dropship (the squad placed again there);
  ai_erase ai_current_squad takes the dropship away; cs_run_command_script
  runs a command script on a squad's vehicle;
- ai_vehicle_get_from_starting_location (sq/location) and ai_vehicle_get
  answer the squad's vehicle (a handle: H3SV_HANDLE + its index), which a
  global keeps (set v (ai_vehicle_get_from_starting_location ...));
- ai_living_count of a squad that is all vehicles: its vehicles made and
  there (not known, as before, when none could be made);
- object_create of a named vehicle (a Hornet, a Mongoose the scripts give)
  makes it where it is placed, object_destroy takes it away;
- the harness: a script waiting on the player in a vehicle puts him in the
  driver's seat of the nearest vehicle made here.

Not here: the crews (this engine's AI does not drive Halo 3's vehicles: a
Wraith or a Ghost is made empty), the dropships' guns, the Scarab (a giant,
gint), boarding. HALO_H3_SQUAD_VEHICLES=0: none of it (as before);
HALO_H3_DROPSHIPS=0 (h3_level.c): no dropship kinds made.
*/

#ifdef H3SV_PART_TYPES
void player_control_aim_test_command(char const *arguments);

enum
{
	H3SV_MAXIMUM_VEHICLES = 96,
	H3SV_MAXIMUM_LOCATIONS = 1024,
	H3SV_MAXIMUM_PALETTE = 64,
	H3SV_MAXIMUM_SETS = 1024,
	H3SV_MAXIMUM_POINTS = 8192,
	H3SV_HANDLE = 4096,
	H3SV_DROPSHIP_SPEED = 6,        /* world units a second at cs_vehicle_speed 1 */
	H3SV_GIANT_SPEED = 2,           /* (a giant's walk) */
	H3SV_GIANT_FIRST = 1000,        /* (a giant's "palette": its character palette index past this) */
	H3SV_MAXIMUM_GIANTS = 8,
	H3SV_GIANT_SECTIONS = 16,
	H3SV_GIANT_TARGETS = 48,
};

/* (h3-camp9, spec campaign-giants.md) a giant's state - its parts' damage, its buckle, its core's death -: kept with a
checkpoint and put back whole by a revert (GI-16) */
/* (h3-camp10, spec GI-20: the kneel lowers the hull 3.6 wu (5.57 -> 1.97 over the origin) - round 9's stand-in 6. The model is
one rigid piece here, so its legs go down with it (the nodes are not posed: a rendering/animation gap). HALO_H3_GIANT_KNEEL_DEPTH=n:
another depth, 6 as round 9) */
static float giant_kneel_depth(void)
{
	static float depth = -1.0f;

	if (depth < 0.0f)
		depth = getenv("HALO_H3_GIANT_KNEEL_DEPTH") ? (float)atof(getenv("HALO_H3_GIANT_KNEEL_DEPTH")) : 3.6f;
	return depth;
}

struct h3sv_giant_state
{
	boolean destroyed;              /* (its core destroyed: object_model_target_destroyed X indirect_engine, GI-9) */
	boolean exploded;               /* (15 s on: the death explosion - its crew dead, its squad counts 0) */
	long core_dead_at;
	float part_damage[H3SV_GIANT_SECTIONS];
	long part_broken_at[H3SV_GIANT_SECTIONS];
	boolean shield_broken;
	short buckle_phase;             /* (0 standing, 1 lowering, 2 down, 3 rising, 4 dying, 5 finishing its walk cycle before the kneel) */
	float walk_frame;               /* (h3-camp10, GI-19/20: the frame of its 60-frame walk cycle) */
	long buckle_since;
	float buckle;                   /* (0 standing .. 1 down) */
	float buckle_at_death;
	boolean leg_broken_ever;        /* (a leg has broken: the walker's deck assist after 15 s by it) */
	float damage_total;
};

/* a starting location that rides a vehicle */
struct h3sv_location
{
	short squad, location, palette;
	short script;                   /* its placement (command) script, NONE none */
	float position[3], facing;
	char name[32];
	boolean alone;                  /* (round 5: past its fire team's count - made when the scripts place it by name, not with its squad) */
	short body;                     /* (h3-camp9: a giant's location: its Giant Body Index (0x46) - its placement in the scenario's giants, NONE none) */
};

/* a vehicle made for a squad (or a named object) */
struct h3sv_vehicle
{
	boolean live;
	boolean dropship;
	long object;
	long definition;
	short squad, location, palette, named;
	float position[3], facing;
	boolean flying;
	float target[3];
	float speed;
	long fly_since;
	long leaving_since;             /* (a dropship taken away: it climbs away first, NONE not) */
	boolean flown;                  /* (a Banshee, a Hornet its command script flies: held and moved as a dropship, not let fall) */
	long gun_next;                  /* (round 4: a Phantom's chin gun - its next shot's tick, its burst's shots left) */
	boolean vignette;               /* (round 4: flown to a vignette's anchor - custom_animation_relative -, not by a command script's point) */
	long made_tick;                 /* (round 4: its crew - its squad's actors made with it - seated in its first few seconds) */
	boolean crewed;
	short gun_burst;
	/* (round 5: a vignette's own path - its animation's root node, relative
	to the anchor flag -: the path's index + 1, 0 none; its start tick, the
	anchor, whether it loops) */
	short path_plus;
	boolean path_loop;
	long path_since;
	float anchor[4];
	/* (round 5: a dropship's pilot - its squad's actor made at its starting
	location -: held in its driver's seat; 0 none) */
	boolean piloted;
	long pilot_actor, pilot_unit;
	/* (round 6: a giant's own walk - giant_walk: its next walk's tick, how many) */
	long walk_next;
	long walks;
	/* (h3-camp9, the camp8 audit F-3/F-4: a giant's own engine state - The Covenant has two Scarabs, each killed apart - and
	its body's Object Names index (its starting location's giant body: 040 scarab_giant, 100 cin_scarab_a / cin_scarab_b),
	NONE not known) */
	struct h3sv_giant_state gs;
	short body;
	/* (h3-camp9, F-2: a dropship's place last tick and the last tick it moved 0.1 unit (3 wu/s) or more: boarded only slower) */
	float rest_position[3];
	long rest_since;
};

/* (round 5) a vignette animation's root path - custom_animation_relative's
graph and animation: each frame the root node's place in the anchor's frame
(x y z, the quaternion x y z w) */
#include "h2_animation.h"
#include "h3_animation.h"

enum
{
	H3SV_MAXIMUM_PATHS = 48,
	H3SV_VIGNETTE_LOOP = 0x100000,  /* (a vignette step's flag: custom_animation_relative_loop) */
	H3SV_MAXIMUM_PATH_FRAMES = 6000,
};

struct h3sv_path
{
	char graph[160];
	char animation[64];
	char root[32];                  /* (the graph's root node's name: the model's node of that name is where the path's places are of) */
	long frames;
	float (*frame)[7];
};

static struct
{
	struct h3sv_path list[H3SV_MAXIMUM_PATHS];
	long count, read;
} h3sv_paths;

/* (round 5) a dropship kind's model, read from its vehicle tag: its render
model's nodes (name, default place, parent) and its driver's seat's marker
in the model's frame - where its pilot sits */
enum
{
	H3SV_MAXIMUM_MODELS = 8,
	H3SV_MAXIMUM_MODEL_NODES = 64,
};

struct h3sv_model
{
	short palette;
	long node_count;
	char names[H3SV_MAXIMUM_MODEL_NODES][32];
	float translation[H3SV_MAXIMUM_MODEL_NODES][3];
	float rotation[H3SV_MAXIMUM_MODEL_NODES][4];
	short parent[H3SV_MAXIMUM_MODEL_NODES];
	boolean pilot_known;
	float pilot[3];                 /* (the driver's seat marker, in the model's frame) */
	char pilot_seat[32], pilot_marker[32];
	/* (h3-camp9, F-2: its other seats' entry markers, in the model's frame, each with its seat's entry radius (0xBC) and label) */
	long entry_count;
	float entry[40][3];
	float entry_radius[40];
	char entry_label[40][32];
};

static struct
{
	struct h3sv_model list[H3SV_MAXIMUM_MODELS];
	long count;
} h3sv_models;

static long vehicle_vignette_time(long vehicle);
struct h3sv_vehicle;
static void dropship_pilot_release(struct h3sv_vehicle *v);

/* (round 5: the actors made braindead here - dropships' pilots and riders -, a level's) */
static struct
{
	long actors[128];
	long count;
} h3sv_braindead;

static struct
{
	boolean on;
	char palette[H3SV_MAXIMUM_PALETTE][128];
	long palette_count;
	struct h3sv_location *locations;
	long location_count;
	struct { char name[32]; long first, count; } *sets;
	long set_count;
	struct { char name[32]; float position[3]; } *points;
	long point_count;
	struct h3sv_vehicle vehicles[H3SV_MAXIMUM_VEHICLES];
	long vehicle_count;
	long made, flights, loads, unloads, dropped, entered, not_made;
	boolean names_logged;
	/* (the giants: their character palette indices and names) */
	/* (h3-camp9, F-1: each giant kind's core - its model's targets (hlmt 0x94) whose damage section is the engine's: the
	marker's node name, its place on the node, the target's size -, read once a level) */
	struct
	{
		short character;
		char name[32];
		/* (its parts - the model's damage sections: name, points of its 1000, kind - and its targets - each marker of a target:
		its section, its place in the model at rest, its sphere's size -; GI-4) */
		long section_count;
		char section_name[H3SV_GIANT_SECTIONS][32];
		float section_points[H3SV_GIANT_SECTIONS];
		short section_kind[H3SV_GIANT_SECTIONS];
		long target_count;
		short target_section[H3SV_GIANT_TARGETS];
		char target_marker[H3SV_GIANT_TARGETS][32];
		float target_model[H3SV_GIANT_TARGETS][3];
		float target_radius[H3SV_GIANT_TARGETS];
		/* (its render model's nodes in the model's frame at rest - the place and turn (x y z, i j k w) -, by name: the hull is
		turned 90 degrees about x there, which the stand-in object's node matrices do not carry) */
		long node_count;
		char node_names[32][32];
		float node_frame[32][7];
	} giants[H3SV_MAXIMUM_GIANTS];
	long giant_count;
	long boarded_since;             /* (the player near a giant's back since, NONE not) */
	/* (round 4: the player's projectiles seen last tick - each's datum and
	place and whether it is explosive -, the damage they did by a giant) */
	struct { long object; float position[3]; boolean explosive; long kind; float blast; } shots[64];
	long shot_count;
	/* (round 4: the Phantoms' guns' bolt - a projectile tag of the level's, NONE
	none - looked for once a level) */
	long crews_seated, vignettes;
	boolean bolt_looked;
	long bolt;
	long bolts_fired;
} h3sv;

#else


static void vehicles_clear(void)
{
	long i;

	for (i = 0; i < h3sv_paths.count; i++)
		free(h3sv_paths.list[i].frame);
	memset(&h3sv_paths, 0, sizeof(h3sv_paths));
	memset(&h3sv_braindead, 0, sizeof(h3sv_braindead));
	memset(&h3sv_models, 0, sizeof(h3sv_models));
	free(h3sv.locations);
	free(h3sv.sets);
	free(h3sv.points);
	memset(&h3sv, 0, sizeof(h3sv));
}

/* a vehicle palette entry's last part ("warthog") */
static char const *vehicle_short_name(short palette)
{
	char const *slash;
	long k;

	for (k = 0; palette >= H3SV_GIANT_FIRST && k < h3sv.giant_count; k++)
	{
		if (h3sv.giants[k].character == palette - H3SV_GIANT_FIRST)
			return h3sv.giants[k].name;
	}
	if (palette < 0 || palette >= h3sv.palette_count)
		return "";
	slash = strrchr(h3sv.palette[palette], '\\');
	return slash ? slash + 1 : h3sv.palette[palette];
}

static boolean vehicle_is_dropship(short palette)
{
	char const *name = vehicle_short_name(palette);

	/* (a giant: a scenery kind, moved as a dropship is) */
	if (palette >= H3SV_GIANT_FIRST)
		return TRUE;
	return !strcmp(name, "phantom") || !strcmp(name, "pelican");
}

static long script_named(char const *name)
{
	long i;

	if (!name || !name[0])
		return NONE;
	for (i = 0; i < h3s.script_count; i++)
	{
		if (!strcmp(h3s.scripts[i].name, name))
			return i;
	}
	return NONE;
}

/* (round 5) quaternions (x y z w): a x b (b first), and q v q^-1 */
static void h3sv_quaternion_multiply(float const *a, float const *b, float *out)
{
	float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];

	out[0] = x, out[1] = y, out[2] = z, out[3] = w;
}

static void h3sv_quaternion_rotate(float const *q, float const *v, float *out)
{
	float t[3], x, y, z;

	t[0] = 2.0f * (q[1] * v[2] - q[2] * v[1]);
	t[1] = 2.0f * (q[2] * v[0] - q[0] * v[2]);
	t[2] = 2.0f * (q[0] * v[1] - q[1] * v[0]);
	x = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1];
	y = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2];
	z = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0];
	out[0] = x, out[1] = y, out[2] = z;
}

enum { H3SV_PART_OTHER, H3SV_PART_LEG, H3SV_PART_SHIELD, H3SV_PART_ENGINE, H3SV_PART_MAIN };

/* (h3-camp9, spec campaign-giants.md GI-4) a giant kind's parts: its model (the gint's 0x34) - its damage info's sections
(0x88 [0] + 0x68, 0x2C each: the name 0, the vitality share 8) and its targets (0x94, 0x20 each: the marker's name 0, the
sphere's size 4, the section 0xC) - and its render model's markers of those names (0x3C: 0x10 each, the name, its markers 4 -
0x24 each, the node 2, the place 4) on their nodes (0x30, 0x60 each: the name, the parent 4, the place 0xC and turn 0x18 at
rest). Assembly's Halo3MCC plugins' offsets. A part's points are its share of the giant's 1000 (GI-4: legs 200, rear shield
200, engine 35, head 100, hatches 50; the main section absorbs, no effect). Kinds: a leg (its name has "leg", or its
targets' markers name a knee, shin, ankle or toe), the rear shield ("shield"), the engine, the main (hull) */
static void giant_core_read(struct h3_cache *cache, unsigned long unit_address, long g)
{
	long model = h3_cache_reference(cache, unit_address + 0x34), render, count = 0, sections = 0, i;
	unsigned long targets = 0, info = 0, section_list = 0, groups = 0, nodes = 0;
	long info_count = 0, group_count = 0, node_count = 0;
	struct h3_cache_tag h, r;
	char list[1024];

	memset(&r, 0, sizeof(r));       /* (the camp9 audit L-8: read below even when the render model's lookup failed) */
	size_t at = 0;

	list[0] = 0;
	h3sv.giants[g].target_count = h3sv.giants[g].section_count = 0;
	if (model == NONE || !h3_cache_tag_get(cache, model, &h) || !h.address || !h3_cache_block(cache, h.address + 0x94, 0x20, &count, &targets))
	{
		platform_log("h3 campaign: giants: %s: its model's targets cannot be read (no part can be hit)", h3sv.giants[g].name);
		return;
	}
	if (h3_cache_block(cache, h.address + 0x88, 0xA4, &info_count, &info) && info_count > 0)
		h3_cache_block(cache, info + 0x68, 0x2C, &sections, &section_list);
	h3sv.giants[g].section_count = sections < H3SV_GIANT_SECTIONS ? sections : H3SV_GIANT_SECTIONS;
	for (i = 0; i < h3sv.giants[g].section_count; i++)
	{
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, section_list + 0x2C * (unsigned long)i));
		float share = h3_cache_readf(cache, section_list + 0x2C * (unsigned long)i + 8);

		snprintf(h3sv.giants[g].section_name[i], sizeof(h3sv.giants[g].section_name[i]), "%s", name ? name : "");
		h3sv.giants[g].section_points[i] = 1000.0f * share;
		/* (h3-camp10, the camp9 audit L-4: a part's kind is told by its damage section's NAME - "leg", "shield", "engine",
		"main" - on the three discs' Scarab (one model). INFERRED, not a disc field: what a section does (buckles the giant,
		kills it) is its responses' data, which this port does not read; GI-4's table matches these names) */
		h3sv.giants[g].section_kind[i] = !name ? H3SV_PART_OTHER : strstr(name, "leg") ? H3SV_PART_LEG : strstr(name, "shield") ? H3SV_PART_SHIELD :
			strstr(name, "engine") ? H3SV_PART_ENGINE : (!strcmp(name, "main") || strstr(name, "hull") || strstr(name, "body")) ? H3SV_PART_MAIN :
			H3SV_PART_OTHER;
	}
	render = h3_cache_reference(cache, h.address);
	if (render == NONE || !h3_cache_tag_get(cache, render, &r) || !r.address || !h3_cache_block(cache, r.address + 0x3C, 0x10, &group_count, &groups))
		group_count = 0;
	if (render != NONE && r.address && !h3_cache_block(cache, r.address + 0x30, 0x60, &node_count, &nodes))
		node_count = 0;
	h3sv.giants[g].node_count = node_count < 32 ? node_count : 32;
	for (i = 0; i < h3sv.giants[g].node_count; i++)
	{
		unsigned long node = nodes + 0x60 * (unsigned long)i;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, node));
		short parent = (short)h3_cache_read16(cache, node + 4);
		float t[3], q[4], *w = h3sv.giants[g].node_frame[i];
		int c;

		snprintf(h3sv.giants[g].node_names[i], sizeof(h3sv.giants[g].node_names[i]), "%s", name ? name : "");
		for (c = 0; c < 3; c++)
			t[c] = h3_cache_readf(cache, node + 0xC + 4 * (unsigned long)c);
		for (c = 0; c < 4; c++)
			q[c] = h3_cache_readf(cache, node + 0x18 + 4 * (unsigned long)c);
		if (parent >= 0 && parent < i)
		{
			float const *p = h3sv.giants[g].node_frame[parent];
			float moved[3];

			h3sv_quaternion_rotate(p + 3, t, moved);
			w[0] = p[0] + moved[0], w[1] = p[1] + moved[1], w[2] = p[2] + moved[2];
			h3sv_quaternion_multiply(p + 3, q, w + 3);
		}
		else
		{
			memcpy(w, t, sizeof(t));
			memcpy(w + 3, q, sizeof(q));
		}
	}
	for (i = 0; i < count; i++)
	{
		unsigned long target = targets + 0x20 * (unsigned long)i;
		char const *marker = h3_cache_string(cache, h3_cache_read32(cache, target));
		float size = h3_cache_readf(cache, target + 4);
		short section = (short)h3_cache_read16(cache, target + 0xC);
		long k, placed = 0;

		if (!marker || section < 0 || section >= h3sv.giants[g].section_count)
			continue;
		if (strstr(marker, "knee") || strstr(marker, "shin") || strstr(marker, "ankle") || strstr(marker, "toe"))
			if (h3sv.giants[g].section_kind[section] == H3SV_PART_OTHER)
				h3sv.giants[g].section_kind[section] = H3SV_PART_LEG;
		for (k = 0; k < group_count; k++)
		{
			char const *name = h3_cache_string(cache, h3_cache_read32(cache, groups + 0x10 * (unsigned long)k));
			long marker_count = 0, n;
			unsigned long markers = 0;

			if (!name || strcmp(name, marker) || !h3_cache_block(cache, groups + 0x10 * (unsigned long)k + 4, 0x24, &marker_count, &markers))
				continue;
			for (n = 0; n < marker_count && h3sv.giants[g].target_count < H3SV_GIANT_TARGETS; n++)
			{
				unsigned char const *head = h3_cache_at(cache, markers + 0x24 * (unsigned long)n, 4);
				long node = head ? head[2] : 0, t = h3sv.giants[g].target_count++;
				float local[3];
				int d;

				for (d = 0; d < 3; d++)
					local[d] = h3_cache_readf(cache, markers + 0x24 * (unsigned long)n + 4 + 4 * (unsigned long)d);
				if (node < h3sv.giants[g].node_count)
				{
					float const *w = h3sv.giants[g].node_frame[node];
					float moved[3];

					h3sv_quaternion_rotate(w + 3, local, moved);
					for (d = 0; d < 3; d++)
						h3sv.giants[g].target_model[t][d] = w[d] + moved[d];
				}
				else
					memcpy(h3sv.giants[g].target_model[t], local, sizeof(local));
				h3sv.giants[g].target_section[t] = section;
				h3sv.giants[g].target_radius[t] = size > 0.1f ? size : 1.0f;
				snprintf(h3sv.giants[g].target_marker[t], sizeof(h3sv.giants[g].target_marker[t]), "%s", marker);
				placed++;
			}
		}
		if (at + 90 < sizeof(list))
			at += (size_t)snprintf(list + at, sizeof(list) - at, "%s%s(%s %.1f x%ld)", at ? ", " : "", marker, h3sv.giants[g].section_name[section],
				(double)size, placed);
	}
	{
		char parts[512];
		size_t pat = 0;
		static char const *const kinds[] = { "other", "leg", "shield", "engine", "main" };

		parts[0] = 0;
		for (i = 0; i < h3sv.giants[g].section_count && pat + 48 < sizeof(parts); i++)
			pat += (size_t)snprintf(parts + pat, sizeof(parts) - pat, "%s%s %.0f %s", i ? ", " : "", h3sv.giants[g].section_name[i],
				(double)h3sv.giants[g].section_points[i], kinds[h3sv.giants[g].section_kind[i]]);
		platform_log("h3 campaign: giants: %s: parts: %s", h3sv.giants[g].name, parts);
	}
	platform_log("h3 campaign: giants: %s: %ld targets, %ld marker places (marker(part size xplaces)): %s", h3sv.giants[g].name, count,
		h3sv.giants[g].target_count, list);
}

/* (round 5) a dropship kind's model read (its vehicle tag: the model 0x34;
the model's render model 0; the render model's nodes 0x30 - 0x60 each: the
name, its parent 4, its default translation 0xC and rotation 0x18 - and
marker groups 0x3C - 0x10 each: the name, its markers 4, 0x24 each: the node
2, the translation 4 -; the unit's seats 0x258, 0xD4 each: its label 4, its
marker 8. Assembly's Halo3MCC plugins' offsets, as h3_vehicles.c reads them) */
static void dropship_model_read(struct h3_cache *cache, short palette)
{
	long vehicle = h3_cache_find_tag(cache, 'vehi', h3sv.palette[palette]), model, render, count = 0, i, seat_count = 0;
	unsigned long nodes = 0, groups = 0, seats = 0;
	struct h3_cache_tag t;
	struct h3sv_model *m;
	float world[H3SV_MAXIMUM_MODEL_NODES][7];

	if (h3sv_models.count >= H3SV_MAXIMUM_MODELS || vehicle == NONE || !h3_cache_tag_get(cache, vehicle, &t) || !t.address ||
		(model = h3_cache_reference(cache, t.address + 0x34)) == NONE || !h3_cache_tag_get(cache, model, &t) || !t.address ||
		(render = h3_cache_reference(cache, t.address)) == NONE || !h3_cache_tag_get(cache, render, &t) || !t.address ||
		!h3_cache_block(cache, t.address + 0x30, 0x60, &count, &nodes) || count < 1)
	{
		platform_log("h3 campaign: dropships: the %s's model cannot be read", vehicle_short_name(palette));
		return;
	}
	m = &h3sv_models.list[h3sv_models.count++];
	memset(m, 0, sizeof(*m));
	m->palette = palette;
	m->node_count = count < H3SV_MAXIMUM_MODEL_NODES ? count : H3SV_MAXIMUM_MODEL_NODES;
	for (i = 0; i < m->node_count; i++)
	{
		unsigned long node = nodes + 0x60 * (unsigned long)i;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, node));
		int c;

		snprintf(m->names[i], sizeof(m->names[i]), "%s", name ? name : "");
		m->parent[i] = h3_cache_read16(cache, node + 4);
		for (c = 0; c < 3; c++)
			m->translation[i][c] = h3_cache_readf(cache, node + 0xC + 4 * (unsigned long)c);
		for (c = 0; c < 4; c++)
			m->rotation[i][c] = h3_cache_readf(cache, node + 0x18 + 4 * (unsigned long)c);
		/* (each node in the model's frame: its parent's (earlier) and its own) */
		if (m->parent[i] >= 0 && m->parent[i] < i)
		{
			float const *p = world[m->parent[i]];
			float moved[3];

			h3sv_quaternion_rotate(p + 3, m->translation[i], moved);
			world[i][0] = p[0] + moved[0], world[i][1] = p[1] + moved[1], world[i][2] = p[2] + moved[2];
			h3sv_quaternion_multiply(p + 3, m->rotation[i], world[i] + 3);
		}
		else
		{
			memcpy(world[i], m->translation[i], 3 * sizeof(float));
			memcpy(world[i] + 3, m->rotation[i], 4 * sizeof(float));
		}
	}
	/* (its driver's seat: a label ending _d, else one with "driver"; its marker) */
	h3_cache_tag_get(cache, vehicle, &t);
	if (h3_cache_block(cache, t.address + 0x258, 0xD4, &seat_count, &seats))
	{
		for (i = 0; i < seat_count && !m->pilot_seat[0]; i++)
		{
			char const *label = h3_cache_string(cache, h3_cache_read32(cache, seats + 0xD4 * (unsigned long)i + 4));
			char const *marker = h3_cache_string(cache, h3_cache_read32(cache, seats + 0xD4 * (unsigned long)i + 8));
			size_t length = label ? strlen(label) : 0;

			if (length > 2 && (!strcmp(label + length - 2, "_d") || strstr(label, "driver")))
			{
				snprintf(m->pilot_seat, sizeof(m->pilot_seat), "%s", label);
				snprintf(m->pilot_marker, sizeof(m->pilot_marker), "%s", marker ? marker : "");
			}
		}
	}
	h3_cache_tag_get(cache, render, &t);
	if (m->pilot_marker[0] && h3_cache_block(cache, t.address + 0x3C, 0x10, &count, &groups))
	{
		for (i = 0; i < count && !m->pilot_known; i++)
		{
			char const *name = h3_cache_string(cache, h3_cache_read32(cache, groups + 0x10 * (unsigned long)i));
			long marker_count = 0;
			unsigned long markers = 0;

			if (!name || strcmp(name, m->pilot_marker) || !h3_cache_block(cache, groups + 0x10 * (unsigned long)i + 4, 0x24, &marker_count, &markers) ||
				marker_count < 1)
			{
				continue;
			}
			{
				unsigned char const *head = h3_cache_at(cache, markers, 4);
				long node = head ? head[2] : 0;
				float local[3], moved[3];
				int c;

				for (c = 0; c < 3; c++)
					local[c] = h3_cache_readf(cache, markers + 4 + 4 * (unsigned long)c);
				if (node < 0 || node >= m->node_count)
					node = 0;
				h3sv_quaternion_rotate(world[node] + 3, local, moved);
				for (c = 0; c < 3; c++)
					m->pilot[c] = world[node][c] + moved[c];
				m->pilot_known = TRUE;
				platform_log("h3 campaign: dropships: the %s's pilot: seat %s, marker %s on node %s (%.2f %.2f %.2f + %.2f %.2f %.2f) at %.2f %.2f %.2f",
					vehicle_short_name(palette), m->pilot_seat, m->pilot_marker, m->names[node], world[node][0], world[node][1], world[node][2],
					local[0], local[1], local[2], m->pilot[0], m->pilot[1], m->pilot[2]);
			}
		}
	}
	/* (h3-camp9, F-2: each other seat's entry markers (the seat's 0xC) and its entry radius (0xBC): where a player presses to
	board it, as Halo 3's seats are entered) */
	h3_cache_tag_get(cache, vehicle, &t);
	for (i = 0; i < seat_count && m->entry_count < 40; i++)
	{
		unsigned long seat = seats + 0xD4 * (unsigned long)i;
		char const *label = h3_cache_string(cache, h3_cache_read32(cache, seat + 4));
		char const *entry = h3_cache_string(cache, h3_cache_read32(cache, seat + 0xC));
		float radius = h3_cache_readf(cache, seat + 0xBC);
		struct h3_cache_tag rt;
		long k, group_count = 0;
		unsigned long group_list = 0;

		/* (spec devices.md DV-8: of the Pelican's 14 seats only the rear passenger seats pelican_p_l05 and pelican_p_r05 are
		open to a player - the others are "invalid for player") */
		/* (h3-camp10, the camp9 audit L-4: by the seat's own flag, not its label - the seat flags' bit 16, "invalid for player"
		(the word at the seat's 0; bit 15 "controls open and close", 23 "blocks headshots", 30 "prevents weapon stowing" read
		as data-vehicles.md lists them). HALO_H3_SEAT_BY_LABEL=1: the two labels, as round 9) */
		{
			unsigned long flags = h3_cache_read32(cache, seat);
			boolean by_label = getenv("HALO_H3_SEAT_BY_LABEL") && atoi(getenv("HALO_H3_SEAT_BY_LABEL"));

			if (by_label ? !strcmp(vehicle_short_name(palette), "pelican") && (!label || (strcmp(label, "pelican_p_l05") && strcmp(label, "pelican_p_r05"))) :
				(flags & (1UL << 16)) != 0)
				continue;
		}
		if (!entry || !entry[0] || (label && !strcmp(label, m->pilot_seat)) || !h3_cache_tag_get(cache, render, &rt) ||
			!h3_cache_block(cache, rt.address + 0x3C, 0x10, &group_count, &group_list))
			continue;
		for (k = 0; k < group_count && m->entry_count < 40; k++)
		{
			char const *name = h3_cache_string(cache, h3_cache_read32(cache, group_list + 0x10 * (unsigned long)k));
			long marker_count = 0, n;
			unsigned long markers = 0;

			if (!name || strcmp(name, entry) || !h3_cache_block(cache, group_list + 0x10 * (unsigned long)k + 4, 0x24, &marker_count, &markers))
				continue;
			/* (h3-camp10, L-4: a seat's entry marker is the first of the group its name gives - the Pelican's five
			passenger_enter markers (0.07 .. 2.78 ahead of its origin) were each given to both bay seats, so the reach ran 4 units
			up the bay. INFERRED (the engine's marker-by-name answers the group's first; DV-8's entry 0.6 behind the origin is
			within 1.25 of the first, 0.07 ahead, 0.55 up). HALO_H3_SEAT_ALL_MARKERS=1: all of them, as round 9) */
			if (marker_count > 1 && !(getenv("HALO_H3_SEAT_ALL_MARKERS") && atoi(getenv("HALO_H3_SEAT_ALL_MARKERS"))))
				marker_count = 1;
			for (n = 0; n < marker_count && m->entry_count < 40; n++)
			{
				unsigned char const *head = h3_cache_at(cache, markers + 0x24 * (unsigned long)n, 4);
				long node = head ? head[2] : 0, e = m->entry_count++;
				float local[3], moved[3];
				int c;

				for (c = 0; c < 3; c++)
					local[c] = h3_cache_readf(cache, markers + 0x24 * (unsigned long)n + 4 + 4 * (unsigned long)c);
				if (node < 0 || node >= m->node_count)
					node = 0;
				h3sv_quaternion_rotate(world[node] + 3, local, moved);
				for (c = 0; c < 3; c++)
					m->entry[e][c] = world[node][c] + moved[c];
				m->entry_radius[e] = radius > 0.05f && radius < 10.0f ? radius : 1.0f;
				snprintf(m->entry_label[e], sizeof(m->entry_label[e]), "%s", label ? label : "?");
				platform_log("h3 campaign: dropships: the %s's seat %s: entry marker %s at %.2f %.2f %.2f, entry radius %.2f", vehicle_short_name(palette),
					m->entry_label[e], entry, m->entry[e][0], m->entry[e][1], m->entry[e][2], (double)m->entry_radius[e]);
			}
		}
	}
	h3_cache_tag_get(cache, render, &t);
	if (!m->pilot_known && getenv("HALO_H3_SEAT_LOG") && h3_cache_block(cache, t.address + 0x3C, 0x10, &count, &groups))
	{
		char list[1024];
		size_t at = 0;

		list[0] = 0;
		for (i = 0; i < count && at + 40 < sizeof(list); i++)
		{
			char const *name = h3_cache_string(cache, h3_cache_read32(cache, groups + 0x10 * (unsigned long)i));

			at += (size_t)snprintf(list + at, sizeof(list) - at, "%s ", name ? name : "?");
		}
		platform_log("h3 campaign: dropships: the %s's markers: %s", vehicle_short_name(palette), list);
	}
	platform_log("h3 campaign: dropships: the %s's model: %ld nodes (root %s at %.2f %.2f %.2f), its driver's seat %s%s", vehicle_short_name(palette),
		m->node_count, m->names[0], m->translation[0][0], m->translation[0][1], m->translation[0][2], m->pilot_seat[0] ? m->pilot_seat : "none",
		m->pilot_known ? "" : " (no marker found)");
}

/* (round 5) a dropship kind's model read, NULL none */
static struct h3sv_model const *dropship_model(short palette)
{
	long i;

	for (i = 0; i < h3sv_models.count; i++)
	{
		if (h3sv_models.list[i].palette == palette)
			return &h3sv_models.list[i];
	}
	return NULL;
}

/* (round 5) an animation's name as the scripts give it: '-' for '_'
(070's "070vd_pelican_intro-co-op" is the graph's 070vd_pelican_intro_co_op) */
static boolean vignette_names_alike(char const *a, char const *b)
{
	for (; *a && *b; a++, b++)
	{
		if (*a != *b && !((*a == '-' || *a == '_') && (*b == '-' || *b == '_')))
			return FALSE;
	}
	return *a == *b;
}

/* (round 5) a vignette's root path read: the graph's animation of that
name decoded (Halo 2's codec blocks, h2_animation_blocks_decode), its root
node's place each frame. FALSE: not read */
static boolean vignette_path_read(struct h3_cache *cache, struct h3sv_path *path)
{
	long tag = h3_cache_find_tag(cache, 'jmad', path->graph), count = 0, node_count = 0, i;
	unsigned long animations = 0, nodes = 0;
	struct h3_cache_tag t;
	struct h2_graph_source source;
	struct h3_animation_source *opened;
	struct h2_animation_data data;
	struct h2_animation_pose *poses = NULL;
	unsigned char *sets = NULL;
	char why[128];
	boolean ok = FALSE;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address ||
		!h3_cache_block(cache, t.address + 0x14, 0x20, &node_count, &nodes) || node_count < 1 || node_count > H2_ANIMATION_MAXIMUM_NODES ||
		!h3_cache_block(cache, t.address + 0x50, 0x88, &count, &animations))
	{
		platform_log("h3 campaign: vignette %s: its graph %s cannot be read", path->animation, path->graph);
		return FALSE;
	}
	for (i = 0; i < count; i++)
	{
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, animations + 0x88 * (unsigned long)i));

		if (name && vignette_names_alike(name, path->animation))
			break;
	}
	if (i == count)
	{
		platform_log("h3 campaign: vignette %s: no such animation in %s (%ld)", path->animation, path->graph, count);
		return FALSE;
	}
	opened = h3_animation_source_open(cache, tag, &source, why, sizeof(why));
	if (!opened)
	{
		platform_log("h3 campaign: vignette %s: %s", path->animation, why);
		return FALSE;
	}
	{
		unsigned long entry = animations + 0x88 * (unsigned long)i;
		long frames = (unsigned short)h3_cache_read16(cache, entry + 0x10), f, n;
		unsigned char const *head = h3_cache_at(cache, entry + 0x10, 4);
		int frame_info = head ? head[3] : -1;

		if (frames < 1 || frames > H3SV_MAXIMUM_PATH_FRAMES || !source.animation_data(source.context, entry, &data))
		{
			platform_log("h3 campaign: vignette %s: its data cannot be read (%ld frames)", path->animation, frames);
			goto done;
		}
		poses = malloc((size_t)frames * (size_t)node_count * sizeof(*poses));
		sets = calloc((size_t)node_count + 1, 1);
		path->frame = malloc((size_t)frames * sizeof(*path->frame));
		if (!poses || !sets || !path->frame)
			goto done;
		for (n = 0; n < frames * node_count; n++)
		{
			memset(&poses[n], 0, sizeof(poses[n]));
			poses[n].rotation[3] = 1.0f;
			poses[n].scale = 1.0f;
		}
		if (!h2_animation_blocks_decode(poses, sets, (short)node_count, (short)frames, data.bytes, data.static_size, data.animated_size,
			data.static_flags, data.animated_flags))
		{
			platform_log("h3 campaign: vignette %s: its codec blocks cannot be decoded", path->animation);
			goto done;
		}
		for (f = 0; f < frames; f++)
		{
			struct h2_animation_pose const *p = &poses[f * node_count];

			path->frame[f][0] = p->translation[0], path->frame[f][1] = p->translation[1], path->frame[f][2] = p->translation[2];
			path->frame[f][3] = p->rotation[0], path->frame[f][4] = p->rotation[1], path->frame[f][5] = p->rotation[2];
			path->frame[f][6] = p->rotation[3];
		}
		path->frames = frames;
		snprintf(path->root, sizeof(path->root), "%s", h3_cache_string(cache, h3_cache_read32(cache, nodes)) ? h3_cache_string(cache, h3_cache_read32(cache, nodes)) : "");
		ok = TRUE;
		{
			float const *a = path->frame[0], *m = path->frame[frames / 2], *z = path->frame[frames - 1];

			platform_log("h3 campaign: vignette %s (%s): %ld frames, %ld nodes (root %s, set %d), frame info %d, movement %lu bytes; root "
				"%.2f %.2f %.2f q %.3f %.3f %.3f %.3f -> %.2f %.2f %.2f -> %.2f %.2f %.2f q %.3f %.3f %.3f %.3f", path->animation, path->graph,
				frames, node_count, h3_cache_string(cache, h3_cache_read32(cache, nodes)), (int)sets[0], frame_info, data.movement,
				a[0], a[1], a[2], a[3], a[4], a[5], a[6], m[0], m[1], m[2], z[0], z[1], z[2], z[3], z[4], z[5], z[6]);
		}
	}
done:
	free(poses);
	free(sets);
	if (!ok)
	{
		free(path->frame);
		path->frame = NULL;
	}
	h3_animation_source_close(opened);
	return ok;
}

/* (round 5) the vignettes the scripts play on objects -
custom_animation_relative(_loop): each graph and animation's root path read
(HALO_H3_VIGNETTE_PATHS=0: none, flown in a line to the anchor as before) */
static void vignettes_gather(struct h3_cache *cache)
{
	long i;

	if (getenv("HALO_H3_VIGNETTE_PATHS") && !atoi(getenv("HALO_H3_VIGNETTE_PATHS")))
		return;
	for (i = 0; i < h3s.expression_count && h3sv_paths.count < H3SV_MAXIMUM_PATHS; i++)
	{
		unsigned char const *e = h3s.expressions + H3S_EXPRESSION_SIZE * i;
		unsigned char const *name, *object, *graph, *animation;
		struct h3sv_path *path;
		long k;

		if (get16(e) == 0 || !expression_is_group(e) || !(name = expression_at(get32(e + 0x10))) ||
			(strcmp(expression_text(name), "custom_animation_relative") && strcmp(expression_text(name), "custom_animation_relative_loop")) ||
			!(object = expression_at(expression_next(name))) || !(graph = expression_at(expression_next(object))) ||
			!(animation = expression_at(expression_next(graph))))
		{
			continue;
		}
		for (k = 0; k < h3sv_paths.count; k++)
		{
			if (!strcmp(h3sv_paths.list[k].graph, expression_text(graph)) && !strcmp(h3sv_paths.list[k].animation, expression_text(animation)))
				break;
		}
		if (k < h3sv_paths.count)
			continue;
		path = &h3sv_paths.list[h3sv_paths.count++];
		memset(path, 0, sizeof(*path));
		snprintf(path->graph, sizeof(path->graph), "%s", expression_text(graph));
		snprintf(path->animation, sizeof(path->animation), "%s", expression_text(animation));
		h3sv_paths.read += vignette_path_read(cache, path);
	}
	if (h3sv_paths.count)
		platform_log("h3 campaign: vignettes: %ld paths of %ld read", h3sv_paths.read, h3sv_paths.count);
}

/* (round 5) a vignette's path by its graph and animation: its index, NONE */
static long vignette_path_find(char const *graph, char const *animation)
{
	long k;

	for (k = 0; k < h3sv_paths.count; k++)
	{
		if (h3sv_paths.list[k].frame && !strcmp(h3sv_paths.list[k].graph, graph) && !strcmp(h3sv_paths.list[k].animation, animation))
			return k;
	}
	return NONE;
}

/* (h3-play: ai_vehicle_reserve_seat's seats, vehicle_reserve_seat) */
#define H3SV_MAXIMUM_RESERVED 48
static struct { long object; char seat[32]; } h3sv_reserved[H3SV_MAXIMUM_RESERVED];
static long h3sv_reserved_count;

static void vehicles_gather(struct h3_cache *cache, unsigned long scenario)
{
	long count, i;
	unsigned long elements;

	h3sv_reserved_count = 0;

	vehicles_clear();
	h3sv.on = !h3s_odst && !(getenv("HALO_H3_SQUAD_VEHICLES") && !atoi(getenv("HALO_H3_SQUAD_VEHICLES")));
	if (!h3sv.on)
		return;
	/* the vehicle palette */
	if (h3_cache_block(cache, scenario + 0xF0, 0x10, &count, &elements))
	{
		for (i = 0; i < count && i < H3SV_MAXIMUM_PALETTE; i++)
		{
			long tag = h3_cache_reference(cache, elements + 0x10 * (unsigned long)i);
			char const *name = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;

			snprintf(h3sv.palette[i], sizeof(h3sv.palette[i]), "%s", name ? name : "");
		}
		h3sv.palette_count = i;
	}
	/* the giants: the character palette's characters whose unit is a gint */
	if (h3_cache_block(cache, scenario + 0x3A8, 0x10, &count, &elements))
	{
		for (i = 0; i < count && i < 256 && h3sv.giant_count < H3SV_MAXIMUM_GIANTS; i++)
		{
			long character = h3_cache_reference(cache, elements + 0x10 * (unsigned long)i), unit;
			struct h3_cache_tag c, t;
			char const *name, *slash;

			if (character == NONE || !h3_cache_tag_get(cache, character, &c) || (unit = h3_cache_reference(cache, c.address + 0x14)) == NONE ||
				!h3_cache_tag_get(cache, unit, &t) || t.group_tag != 'gint')
			{
				continue;
			}
			name = h3_cache_tag_name(cache, unit);
			slash = name ? strrchr(name, '\\') : NULL;
			h3sv.giants[h3sv.giant_count].character = (short)i;
			snprintf(h3sv.giants[h3sv.giant_count].name, sizeof(h3sv.giants[h3sv.giant_count].name), "%s", slash ? slash + 1 : name ? name : "giant");
			giant_core_read(cache, t.address, h3sv.giant_count);
			h3sv.giant_count++;
		}
	}
	h3sv.boarded_since = NONE;
	/* the squads' starting locations that ride vehicles: one vehicle a
	location that names its own, else one a fire team (at its first) */
	h3sv.locations = calloc(H3SV_MAXIMUM_LOCATIONS, sizeof(*h3sv.locations));
	if (h3sv.locations && h3_cache_block(cache, scenario + H3S_SCNR_SQUADS, H3S_SQUAD_SIZE, &count, &elements))
	{
		for (i = 0; i < count && i < h3s.squad_count; i++)
		{
			long cell_count, k, location_base = 0;
			unsigned long cells;

			if (!h3_cache_block(cache, elements + H3S_SQUAD_SIZE * (unsigned long)i + 0x30, 0x60, &cell_count, &cells))
				continue;
			for (k = 0; k < cell_count; k++)
			{
				unsigned long cell = cells + 0x60 * (unsigned long)k, locations;
				short cell_vehicle = h3_cache_read16(cache, cell + 0x12), cell_character = h3_cache_read16(cache, cell + 8);
				long g;
				long location_count, n;
				boolean own = FALSE;
				char cell_script[33];

				memset(cell_script, 0, sizeof(cell_script));
				h3_cache_read(cache, cell + 0x18, 32, cell_script);
				if (!h3_cache_block(cache, cell + 0x54, 0x88, &location_count, &locations))
					location_count = 0;
				for (n = 0; n < location_count; n++)
					own |= h3_cache_read16(cache, locations + 0x88 * (unsigned long)n + 0x30) != NONE;
				/* (a giant's fire team: the giant at its first location, its squad all vehicles') */
				for (g = 0; g < h3sv.giant_count && h3sv.giants[g].character != cell_character; g++)
					;
				if (g < h3sv.giant_count && location_count > 0 && h3sv.location_count < H3SV_MAXIMUM_LOCATIONS)
				{
					unsigned char const *l = h3_cache_at(cache, locations, 0x88);
					struct h3sv_location *o = &h3sv.locations[h3sv.location_count];

					if (l)
					{
						char script[33];

						memset(o, 0, sizeof(*o));
						o->squad = (short)i;
						o->location = (short)location_base;
						o->palette = (short)(H3SV_GIANT_FIRST + cell_character);
						o->position[0] = getf(l + 8), o->position[1] = getf(l + 12), o->position[2] = getf(l + 16);
						o->facing = getf(l + 0x18);
						o->body = (short)get16(l + 0x46);
						memset(script, 0, sizeof(script));
						memcpy(script, l + 0x4C, 32);
						o->script = script_named(script[0] ? script : cell_script);
						h3sv.location_count++;
						h3s.squads[i].vehicles = TRUE;
					}
					location_base += location_count;
					continue;
				}
				for (n = 0; n < location_count && h3sv.location_count < H3SV_MAXIMUM_LOCATIONS; n++)
				{
					unsigned char const *l = h3_cache_at(cache, locations + 0x88 * (unsigned long)n, 0x88);
					short palette;
					struct h3sv_location *o;
					char script[33];
					char const *name;

					if (!l)
						continue;
					palette = (short)get16(l + 0x30);
					/* (round 5: a dropship's fire team - 100's
					cell_c_elite_phantoms: driver01 and driver02, each its own
					Phantom, the scripts place one at a time -: each location
					its own dropship, but a passenger's, a gunner's, cargo's
					(seat type 1, 2, 4, 5). Placed as a squad, the fire team's
					count of them. HALO_H3_DROPSHIP_LOCATIONS=0: its first
					alone, as before) */
					if (palette == NONE && !own && n > 0 && cell_vehicle >= 0 && cell_vehicle < h3sv.palette_count &&
						vehicle_is_dropship(cell_vehicle) && cell_vehicle < H3SV_GIANT_FIRST &&
						!(getenv("HALO_H3_DROPSHIP_LOCATIONS") && !atoi(getenv("HALO_H3_DROPSHIP_LOCATIONS"))))
					{
						short seat_type = (short)get16(l + 0x32);
						short wanted = h3_cache_read16(cache, cell + 4);

						if (seat_type == 1 || seat_type == 2 || seat_type == 4 || seat_type == 5)
							continue;
						o = &h3sv.locations[h3sv.location_count];
						memset(o, 0, sizeof(*o));
						o->alone = wanted > 0 && n >= wanted;
						palette = cell_vehicle;
					}
					else if (palette == NONE && (own || n > 0))
						continue;
					if (palette == NONE)
						palette = cell_vehicle;
					if (palette < 0 || palette >= h3sv.palette_count)
						continue;
					o = &h3sv.locations[h3sv.location_count++];
					o->squad = (short)i;
					o->location = (short)(location_base + n);
					o->palette = palette;
					o->position[0] = getf(l + 8), o->position[1] = getf(l + 12), o->position[2] = getf(l + 16);
					o->facing = getf(l + 0x18);
					memset(script, 0, sizeof(script));
					memcpy(script, l + 0x4C, 32);
					o->script = script_named(script[0] ? script : cell_script);
					name = h3_cache_string(cache, get32(l + 4));
					snprintf(o->name, sizeof(o->name), "%s", name ? name : "");
				}
				location_base += location_count;
			}
		}
	}
	/* the point sets */
	{
		long data_count;
		unsigned long data;

		h3sv.sets = calloc(H3SV_MAXIMUM_SETS, sizeof(*h3sv.sets));
		h3sv.points = calloc(H3SV_MAXIMUM_POINTS, sizeof(*h3sv.points));
		if (h3sv.sets && h3sv.points && h3_cache_block(cache, scenario + 0x41C, 0x84, &data_count, &data) && data_count > 0 &&
			h3_cache_block(cache, data, 0x34, &count, &elements))
		{
			for (i = 0; i < count && h3sv.set_count < H3SV_MAXIMUM_SETS; i++)
			{
				unsigned long set = elements + 0x34 * (unsigned long)i, points;
				long point_count, n;

				h3_cache_read(cache, set, 31, h3sv.sets[h3sv.set_count].name);
				h3sv.sets[h3sv.set_count].first = h3sv.point_count;
				if (h3_cache_block(cache, set + 0x20, 0x3C, &point_count, &points))
				{
					for (n = 0; n < point_count && h3sv.point_count < H3SV_MAXIMUM_POINTS; n++)
					{
						unsigned char const *p = h3_cache_at(cache, points + 0x3C * (unsigned long)n, 0x3C);

						if (!p)
							continue;
						memcpy(h3sv.points[h3sv.point_count].name, p, 31);
						h3sv.points[h3sv.point_count].position[0] = getf(p + 0x20);
						h3sv.points[h3sv.point_count].position[1] = getf(p + 0x24);
						h3sv.points[h3sv.point_count].position[2] = getf(p + 0x28);
						h3sv.point_count++;
					}
				}
				h3sv.sets[h3sv.set_count].count = h3sv.point_count - h3sv.sets[h3sv.set_count].first;
				h3sv.set_count++;
			}
		}
	}
	{
		long dropships = 0, scripted = 0;

		for (i = 0; i < h3sv.location_count; i++)
		{
			dropships += vehicle_is_dropship(h3sv.locations[i].palette);
			scripted += h3sv.locations[i].script != NONE;
		}
		platform_log("h3 campaign: vehicles: %ld kinds in the palette, %ld squads' starting locations ride one (%ld dropships, %ld with a command script), "
			"%ld point sets (%ld points)", h3sv.palette_count, h3sv.location_count, dropships, scripted, h3sv.set_count, h3sv.point_count);
	}
	/* (h3-camp9, F-4: each giant location's body - its giant body index and the Object Names entry of that giant placement -,
	said at load: 100's crater_cov_scarab01 / 02 and cin_scarab_a / b) */
	for (i = 0; i < h3sv.location_count; i++)
	{
		struct h3sv_location const *l = &h3sv.locations[i];
		long n, body = NONE;

		if (l->palette < H3SV_GIANT_FIRST)
			continue;
		for (n = 0; l->body >= 0 && n < h3s.object_count; n++)
			if (h3s.objects[n].type == 12 && h3s.objects[n].placement == l->body)
				body = n;
		platform_log("h3 campaign: giants: %s's location: giant body %d = %s", l->squad >= 0 && l->squad < h3s.squad_count ? h3s.squads[l->squad].name : "?",
			(int)l->body, body != NONE ? h3s.objects[body].name : "(no object name)");
	}
	for (i = 0; i < h3sv.palette_count; i++)
	{
		if (vehicle_is_dropship((short)i))
			dropship_model_read(cache, (short)i);
	}
	vignettes_gather(cache);
}

/* a point of a point set by its text ("garage_ph1/p0"): its index, NONE */
static long point_named(char const *text)
{
	char set[48];
	char const *slash;
	long i, k;

	if (!text || !(slash = strchr(text, '/')) || slash - text >= (long)sizeof(set))
		return NONE;
	memcpy(set, text, (size_t)(slash - text));
	set[slash - text] = 0;
	for (i = 0; i < h3sv.set_count; i++)
	{
		if (strcmp(h3sv.sets[i].name, set))
			continue;
		for (k = 0; k < h3sv.sets[i].count; k++)
		{
			if (!strcmp(h3sv.points[h3sv.sets[i].first + k].name, slash + 1))
				return h3sv.sets[i].first + k;
		}
	}
	return NONE;
}

/* this engine's object definition for a palette entry: the dropship's
scenery kind, else the vehicle made of it (by its name's last part) */
static long vehicle_definition(short palette)
{
	char name[64];
	char const *want = vehicle_short_name(palette);
	struct tag_iterator iterator;
	long tag, found = NONE;

	if (!want[0])
		return NONE;
	if (vehicle_is_dropship(palette))
	{
		static unsigned long const groups[3] = { 'scen', 'mach', 'lifi' };
		int g;

		snprintf(name, sizeof(name), "h3\\dropships\\%d", (int)palette);
		for (g = 0; g < 3 && found == NONE; g++)
			found = tag_loaded((long)groups[g], name);
		return found;
	}
	/* (rfix6: Halo 3's own vehicle first - h3_vehicles.c makes it as "h2\\vehicles\\<name>" -, before the kit's Halo CE
	stand-in of the same last name: "vehicles\\warthog\\warthog" came first in the tags, and The Storm's squads rode
	Halo CE's Warthog. HALO_H3_SQUAD_VEHICLE_KIT=1: by tag order, as before) */
	if (!(getenv("HALO_H3_SQUAD_VEHICLE_KIT") && atoi(getenv("HALO_H3_SQUAD_VEHICLE_KIT"))))
	{
		tag_iterator_new(&iterator, 'vehi');
		while ((tag = tag_iterator_next(&iterator)) != NONE)
		{
			char const *tag_name = tag_get_name(tag);

			if (tag_name && !strncmp(tag_name, "h2\\vehicles\\", 12) && !strcmp(tag_name + 12, want))
				return tag;
		}
	}
	tag_iterator_new(&iterator, 'vehi');
	while ((tag = tag_iterator_next(&iterator)) != NONE)
	{
		char const *tag_name = tag_get_name(tag);
		char const *last = tag_name ? strrchr(tag_name, '\\') : NULL;

		last = last ? last + 1 : tag_name;
		if (!last)
			continue;
		if (!strcmp(last, want))
			return tag;
		if (found == NONE && strstr(tag_name, want))
			found = tag;
	}
	if (!h3sv.names_logged)
	{
		char list[512];
		size_t at = 0;

		h3sv.names_logged = TRUE;
		list[0] = 0;
		tag_iterator_new(&iterator, 'vehi');
		while ((tag = tag_iterator_next(&iterator)) != NONE && at + 2 < sizeof(list))
			at += (size_t)snprintf(list + at, sizeof(list) - at, "%s%s", at ? ", " : "", tag_get_name(tag));
		platform_log("h3 campaign: vehicles: the level's vehicle tags: %s", list[0] ? list : "none");
	}
	return found;
}

static long vehicle_object_make(struct h3sv_vehicle *v)
{
	struct object_placement_data placement;

	if (v->definition == NONE)
		return NONE;
	object_placement_data_new(&placement, v->definition, NONE);
	placement.position.x = v->position[0];
	placement.position.y = v->position[1];
	placement.position.z = v->position[2] + (v->dropship ? 0.0f : 0.25f);
	/* (the camp9 audit L-3: a kneeling or dead giant made again stays down) */
	if (v->palette >= H3SV_GIANT_FIRST)
		placement.position.z -= giant_kneel_depth() * v->gs.buckle;
	placement.forward.i = (float)cos(v->facing);
	placement.forward.j = (float)sin(v->facing);
	placement.forward.k = 0.0f;
	placement.up.i = 0.0f, placement.up.j = 0.0f, placement.up.k = 1.0f;
	return object_new(&placement);
}

static boolean vehicle_there(struct h3sv_vehicle const *v)
{
	struct object_datum *object;

	return v->live && v->object != NONE && (object = object_try_and_get(v->object)) != NULL && object->definition_index == v->definition;
}

/* a vehicle made: its index, NONE */
static long vehicle_make(short squad, short location, short palette, short named, float const *position, float facing, char const *who)
{
	struct h3sv_vehicle *v;
	long i, definition = vehicle_definition(palette);

	if (definition == NONE)
	{
		h3sv.not_made++;
		run_event("vehicle", "%s: no %s made in this level (%s): none", who, vehicle_short_name(palette), h3sv.palette[palette]);
		return NONE;
	}
	for (i = 0; i < h3sv.vehicle_count && h3sv.vehicles[i].live; i++)
		;
	if (i >= H3SV_MAXIMUM_VEHICLES)
		return NONE;
	if (i == h3sv.vehicle_count)
		h3sv.vehicle_count++;
	v = &h3sv.vehicles[i];
	memset(v, 0, sizeof(*v));
	v->live = TRUE;
	v->squad = squad;
	v->location = location;
	v->palette = palette;
	v->named = named;
	v->dropship = vehicle_is_dropship(palette);
	v->definition = definition;
	memcpy(v->position, position, sizeof(v->position));
	v->facing = facing;
	v->speed = 1.0f;
	v->leaving_since = NONE;
	v->made_tick = h3s.clock;
	v->body = NONE;
	v->rest_since = h3s.clock;
	memcpy(v->rest_position, position, sizeof(v->rest_position));
	v->object = vehicle_object_make(v);
	if (v->object == NONE)
	{
		v->live = FALSE;
		return NONE;
	}
	h3sv.made++;
	h3s.progress++;
	run_event("vehicle", "%s: a %s made at %.1f %.1f %.1f%s", who, vehicle_short_name(palette), position[0], position[1], position[2],
		v->dropship ? " (a dropship: flown by the scripts)" : " (empty: the player can take it)");
	return i;
}

static void vehicle_remove(long i, char const *who)
{
	struct h3sv_vehicle *v = &h3sv.vehicles[i];

	if (!v->live)
		return;
	/* (a dropship there: it climbs away over its nose for 8 s, then goes -
	vehicles_update) */
	if (v->dropship && v->leaving_since == NONE && vehicle_there(v) && !(getenv("HALO_H3_DROPSHIP_LEAVE") && !atoi(getenv("HALO_H3_DROPSHIP_LEAVE"))))
	{
		v->leaving_since = h3s.clock;
		v->path_plus = 0;
		v->target[0] = v->position[0] + 80.0f * (float)cos(v->facing);
		v->target[1] = v->position[1] + 80.0f * (float)sin(v->facing);
		v->target[2] = v->position[2] + 40.0f;
		v->flying = TRUE;
		v->speed = 2.0f;
		v->squad = NONE;
		run_event("vehicle", "%s: the %s leaves", who, vehicle_short_name(v->palette));
		return;
	}
	if (vehicle_there(v))
	{
		/* (the player in it: out first) */
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct object_datum *o = unit != NONE ? object_try_and_get(unit) : NULL;

		if (o && o->object.parent_object_index == v->object)
			unit_scripting_exit_vehicle(unit);
		/* (round 6: the player still in it - the exit is not at once -: it
		stays, his. Deleted with him in it, he died with it: 070's chained run
		lost the game when frigate_landing took away the Ghost the harness had
		put him in, and began the mission again) */
		if (o && o->object.parent_object_index == v->object &&
			!(getenv("HALO_H3_VEHICLE_KEEP_PLAYER") && !atoi(getenv("HALO_H3_VEHICLE_KEEP_PLAYER"))))
		{
			v->squad = NONE;
			run_event("vehicle", "%s: the %s kept: the player is in it", who, vehicle_short_name(v->palette));
			return;
		}
		/* (round 6: its riders - the AI's crew - taken away with it, first:
		deleted with it, each died in its seat and its exit tested a pill on
		the vehicle as it went, and 070 halted in collision_model_test_pill,
		"#0 is not a valid index" - its chopper and shade crews, when
		070_monitor_progression took them away. HALO_H3_VEHICLE_RIDERS_FIRST=0:
		as before) */
		if (!(getenv("HALO_H3_VEHICLE_RIDERS_FIRST") && !atoi(getenv("HALO_H3_VEHICLE_RIDERS_FIRST"))))
		{
			long riders[16], count = 0, child = object_get(v->object)->object.first_child_object_index, k;

			while (child != NONE && count < 16)
			{
				struct object_datum *c = object_try_and_get(child);

				if (!c)
					break;
				if (child != unit && unit_try_and_get(child))
					riders[count++] = child;
				child = c->object.next_object_index;
			}
			dropship_pilot_release(v);
			for (k = 0; k < count; k++)
			{
				struct unit_datum *r = unit_try_and_get(riders[k]);

				if (!r)
					continue;
				if (r->unit.actor_index != NONE && actor_try_and_get(r->unit.actor_index))
					actor_erase(r->unit.actor_index, TRUE);
				if (object_try_and_get(riders[k]))
					object_delete(riders[k]);
			}
		}
		object_delete(v->object);
	}
	dropship_pilot_release(v);
	v->live = FALSE;
	run_event("vehicle", "%s: the %s taken away", who, vehicle_short_name(v->palette));
}

/* (round 5: ai_place of one starting location - sq/driver02 -: that
location's vehicle alone, where it has one; NONE: the squad's) */
static long vehicles_place_only = NONE;

/* a squad placed: its vehicles made, their command scripts started */
static void vehicles_place(long squad, char const *who)
{
	long i, k;
	boolean only = FALSE;

	if (!h3sv.on)
		return;
	for (i = 0; i < h3sv.location_count && vehicles_place_only != NONE && !only; i++)
		only = h3sv.locations[i].squad == squad && h3sv.locations[i].location == vehicles_place_only;
	for (i = 0; i < h3sv.location_count; i++)
	{
		struct h3sv_location const *l = &h3sv.locations[i];
		long made;
		boolean have = FALSE;

		if (l->squad != squad || (only ? l->location != vehicles_place_only : l->alone))
			continue;
		for (k = 0; k < h3sv.vehicle_count && !have; k++)
			have = h3sv.vehicles[k].live && h3sv.vehicles[k].squad == squad && h3sv.vehicles[k].location == l->location;
		if (have)
			continue;
		made = vehicle_make((short)squad, l->location, l->palette, NONE, l->position, l->facing, who);
		/* (h3-camp9: a giant's body - its Object Names entry, by its location's giant body index: the scripts name it so) */
		if (made != NONE && l->palette >= H3SV_GIANT_FIRST)
		{
			long n;

			h3sv.vehicles[made].body = NONE;
			for (n = 0; l->body >= 0 && n < h3s.object_count; n++)
				if (h3s.objects[n].type == 12 && h3s.objects[n].placement == l->body)
					h3sv.vehicles[made].body = (short)n;
			run_event("giant", "%s: its body is %s (giant placement %d)", h3s.squads[squad].name,
				h3sv.vehicles[made].body != NONE ? h3s.objects[h3sv.vehicles[made].body].name : "not named", (int)l->body);
		}
		/* (an aircraft a command script flies - 070's Banshees over the bowls -:
		flown as a dropship, its crew not here to fly it) */
		if (made != NONE && l->script != NONE && (!strcmp(vehicle_short_name(l->palette), "banshee") ||
			!strcmp(vehicle_short_name(l->palette), "hornet")))
		{
			h3sv.vehicles[made].flown = TRUE;
		}
		if (made != NONE && l->script != NONE && l->script < h3s.script_count)
		{
			struct h3s_script *s = &h3s.scripts[l->script];

			s->cs_vehicle = made;
			s->cs_squad = (short)squad;
			s->running = FALSE;
			script_start(l->script);
			run_event("vehicle", "%s's command script %s runs", h3s.squads[squad].name, s->name);
		}
	}
}

/* (round 5) ai_place of an AI value: a starting location's (sq/driver02)
vehicle alone (HALO_H3_DROPSHIP_LOCATIONS=0: the squad's, as before) */
static void vehicles_place_ai(long squad, unsigned long ai, char const *who)
{
	vehicles_place_only = (ai >> 29) == 4 && !(getenv("HALO_H3_DROPSHIP_LOCATIONS") && !atoi(getenv("HALO_H3_DROPSHIP_LOCATIONS"))) ?
		(long)(ai & 0xFFFF) : NONE;
	vehicles_place(squad, who);
	vehicles_place_only = NONE;
}

static boolean vehicle_of_ai(unsigned long ai, float *value);

/* (round 5) cs_run_command_script's vehicle: a starting location's
(sq/driver02) where it has one made, else the squad's first; NONE */
static long vehicle_for_command(unsigned long ai, long squad)
{
	long i;
	float handle;

	if ((ai >> 29) == 4 && ((ai >> 16) & 0x1FFF) == (unsigned long)squad && vehicle_of_ai(ai, &handle) &&
		!(getenv("HALO_H3_DROPSHIP_LOCATIONS") && !atoi(getenv("HALO_H3_DROPSHIP_LOCATIONS"))))
		return (long)handle - H3SV_HANDLE;
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].squad == squad)
			return i;
	}
	return NONE;
}

static void vehicles_remove_squad(long squad, char const *who)
{
	long i;

	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].squad == squad)
			vehicle_remove(i, who);
	}
}

/* a squad's vehicles there now */
/* (h3-camp8) a giant whose engine is destroyed: dead to the AI counts - 040's scarab_start, scarab_present and scarab_saves
wait for (<= (ai_living_count scarab) 0), which the engine's destruction never made true (t7-040: forced after 120 s).
HALO_H3_GIANT_DEAD=0: counted, as round 7 */
static boolean giant_dead(struct h3sv_vehicle const *v)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_GIANT_DEAD") && !atoi(getenv("HALO_H3_GIANT_DEAD")));
	return on && v->gs.exploded && v->palette >= H3SV_GIANT_FIRST;
}

static long vehicles_living(long squad)
{
	long i, n = 0;

	for (i = 0; i < h3sv.vehicle_count; i++)
		n += h3sv.vehicles[i].live && h3sv.vehicles[i].squad == squad && vehicle_there(&h3sv.vehicles[i]) && !giant_dead(&h3sv.vehicles[i]);
	return n;
}

/* (h3-camp6, h3-camp7 rebuilt - the camp6 audit F-3) what Halo's AI counts of a vehicles' squad: its own living actors, seated
or not, not its vehicles. n-040's button_pusher01, (<= (ai_task_count factory_a_covenant_obj/factory_a_button_guard02) 0), was
held at 1 by tank_a_cov_ghosts' empty Ghost (forced at 454 s). Round 6 counted the vehicles with a living rider: a crew
standing beside a turret it could not take counted 0, the player in the squad's Ghost 1, a Wraith's driver and gunner 1,
and a vehicle in its first ticks (crew not seated yet) 0. Now: the squad's actors - its encounter's, which are its own (a
spare's lent encounter is the spare's; the player and other teams' riders are no actor of it) -, or the dropships and
flown vehicles of it there when more (a dropship's pilot may not be made) */
static long vehicles_crewed(long squad)
{
	struct h3s_squad const *s = &h3s.squads[squad];
	long i, n = s->placed && s->encounter != NONE && !s->retired ? squad_living(squad) : 0, flown = 0;

	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];

		flown += v->live && v->squad == squad && vehicle_there(v) && (v->dropship || v->flown) && !giant_dead(v);
	}
	return n > flown ? n : flown;
}

/* whether a squad that is all vehicles has had them made (its count is known) */
static boolean vehicles_squad_known(long squad)
{
	long i;

	if (!h3sv.on || !h3s.squads[squad].wanted)
		return FALSE;
	for (i = 0; i < h3sv.location_count; i++)
	{
		if (h3sv.locations[i].squad == squad)
			return vehicle_definition(h3sv.locations[i].palette) != NONE;
	}
	return FALSE;
}

/* ai_vehicle_get_from_starting_location / ai_vehicle_get of an AI value: the
handle of the vehicle of that starting location (else the squad's first) */
static boolean vehicle_of_ai(unsigned long ai, float *value)
{
	long i, squad_vehicle = NONE;
	long squad = NONE, location = NONE;

	switch (ai >> 29)
	{
	case 1: squad = (long)(ai & 0xFFFF); break;
	case 4: squad = (long)((ai >> 16) & 0x1FFF), location = (long)(ai & 0xFFFF); break;
	default: return FALSE;
	}
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];

		if (!v->live || v->squad != squad)
			continue;
		if (location == NONE || v->location == location)
		{
			*value = (float)(H3SV_HANDLE + i);
			return TRUE;
		}
		if (squad_vehicle == NONE)
			squad_vehicle = i;
	}
	if (squad_vehicle != NONE)
	{
		*value = (float)(H3SV_HANDLE + squad_vehicle);
		return TRUE;
	}
	return FALSE;
}

/* a vehicle expression's index (a handle the value holds), else the thread's own */
static long vehicle_of_expression(unsigned long datum, struct h3s_script const *thread)
{
	float value;
	long i;

	if (evaluate(datum, &value, 0) && value >= (float)H3SV_HANDLE && value < (float)(H3SV_HANDLE + H3SV_MAXIMUM_VEHICLES))
	{
		i = (long)value - H3SV_HANDLE;
		if (h3sv.vehicles[i].live)
			return i;
	}
	if (thread && thread->cs_vehicle != NONE && thread->cs_vehicle < h3sv.vehicle_count && h3sv.vehicles[thread->cs_vehicle].live)
		return thread->cs_vehicle;
	return NONE;
}

/* the squads an AI expression names - a value, (ai_actors ai), (ai_get_object ai) - each */
static unsigned long ai_value_of(unsigned char const *e)
{
	unsigned char const *name;

	if (!e)
		return 0;
	/* (h3-ai2: a command script's actor - h3_ai_round2.c's thread evaluating -: ai_current_actor, ai_current_squad and
	(ai_get_squad x) its squad's) */
	if (h3s_current_squad != NONE)
	{
		if ((get16(e + 6) & 0xFF) != H3S_EXPRESSION_GROUP && (!strcmp(expression_text(e), "ai_current_actor") ||
			!strcmp(expression_text(e), "ai_current_squad")))
		{
			return (1UL << 29) | (unsigned long)h3s_current_squad;
		}
		if (expression_is_group(e) && (name = expression_at(get32(e + 0x10))) != NULL && !strcmp(expression_text(name), "ai_get_squad"))
			return ai_value_of(expression_at(expression_next(name)));
	}
	if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
		return get16(e + 4) == H3S_TYPE_REAL || get16(e + 4) == H3S_TYPE_SHORT || get16(e + 4) == H3S_TYPE_LONG ||
			get16(e + 4) == H3S_TYPE_BOOLEAN ? 0 : get32(e + 0x10);
	if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_GLOBAL)
	{
		unsigned long index = get32(e + 0x10);

		return index < (unsigned long)h3s.global_count ? h3s.globals[index].ai_value : 0;
	}
	/* ((list_get (ai_actors x) n): x's - 100's beach marines into the Pelican) */
	if (expression_is_group(e) && (name = expression_at(get32(e + 0x10))) != NULL && !strcmp(expression_text(name), "list_get"))
		return ai_value_of(expression_at(expression_next(name)));
	/* ((object_get_ai x): x's - an AI's, or a vehicle made here's squad) */
	if (expression_is_group(e) && (name = expression_at(get32(e + 0x10))) != NULL && !strcmp(expression_text(name), "object_get_ai"))
	{
		unsigned long inner = expression_next(name), ai = ai_value_of(expression_at(inner));
		long vehicle;

		if (!ai && (vehicle = vehicle_of_expression(inner, NULL)) != NONE && h3sv.vehicles[vehicle].squad != NONE)
			ai = (1UL << 29) | (unsigned long)h3sv.vehicles[vehicle].squad;
		return ai;
	}
	if (expression_is_group(e) && (name = expression_at(get32(e + 0x10))) != NULL &&
		(!strcmp(expression_text(name), "ai_actors") || !strcmp(expression_text(name), "ai_get_object") || !strcmp(expression_text(name), "ai_get_unit")))
	{
		unsigned char const *ai = expression_at(expression_next(name));

		return ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE ? get32(ai + 0x10) : 0;
	}
	return 0;
}

/* (round 4: a crew's seating - its actors within this many units of the
vehicle alone, 0 any) */
static float vehicle_seat_within;

/* (a vehicle this engine makes) a squad's living actors seated in it: in
the seat named where it is free, else any free one; their count */
/* (round 6) whether a vehicle's object has a collision model:
a unit that dies in its seat leaves it through biped_fix_position, which
tests a pill on the vehicle's collision model instance whatever
collision_model_instance_new answered - none (a garbage instance: 020's
chained run segfaulted there) or one of no nodes (070: "#0 is not a valid
index", handled by taking riders out first) stops the game. A vehicle
with none is not given a crew (020: its machine gun turrets) */
static boolean vehicle_seatable(long object)
{
	struct object_datum *o = object_try_and_get(object);
	struct object_definition *d = o ? object_definition_get(o->definition_index) : NULL;

	/* (only none: a model's nodes are not read here - a Halo 2 kit
	vehicle's, the Ghost's, read as none and its crews and the harness's
	player were refused: 040's chained run looped putting the player in) */
	return d && d->object.collision_model.index != NONE;
}

/* (h3-play) ai_vehicle_reserve_seat: the seats the scripts keep from the
AI (Outskirts' elevator Warthog's driver's seat, kept for the player:
before, its crew took it and the player could not drive) */

/* whether a seat of this engine's vehicle is the Halo 3 seat a script names:
its label, or - a kit stand-in's (W-driver, W-gunner, W-passenger) - by kind:
Halo 3's _d the driver's seat (the driver flag), _g a gunner's, _p.. a passenger's */
static boolean vehicle_seat_is(struct unit_seat const *seat, char const *h3_label)
{
	size_t length = strlen(h3_label);
	char const *tail = length > 2 && h3_label[length - 2] == '_' ? h3_label + length - 1 : length > 3 && h3_label[length - 3] == '_' ?
		h3_label + length - 2 : "";

	if (!_stricmp(seat->label, h3_label))
		return TRUE;
	if (tail[0] == 'd')
		return TEST_FLAG(seat->flags, _unit_seat_driver_bit) || strstr(seat->label, "driver") != NULL;
	if (tail[0] == 'g')
		return strstr(seat->label, "gunner") != NULL || strstr(seat->label, "_g") != NULL;
	if (tail[0] == 'p')
		return strstr(seat->label, "passenger") != NULL || strstr(seat->label, "_p") != NULL;
	return FALSE;
}

static boolean vehicle_seat_reserved(long object, char const *label)
{
	long k;
	struct unit_definition *definition = unit_definition_get(object_get(object)->definition_index);
	short s;

	for (k = 0; k < h3sv_reserved_count; k++)
	{
		if (h3sv_reserved[k].object != object)
			continue;
		for (s = 0; s < definition->unit.seats.count; s++)
		{
			struct unit_seat const *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, s, struct unit_seat);

			if (!_stricmp(seat->label, label) && vehicle_seat_is(seat, h3sv_reserved[k].seat))
				return TRUE;
		}
	}
	return FALSE;
}

static void vehicle_reserve_seat(unsigned long vehicle_datum, unsigned long seat_datum, struct h3s_script const *thread)
{
	long vehicle = vehicle_of_expression(vehicle_datum, thread), k;
	unsigned char const *seat = expression_at(seat_datum);
	unsigned char const *flag = seat ? expression_at(expression_next(seat)) : NULL;
	char const *label = seat ? expression_text(seat) : "";
	float on = 1.0f;
	struct h3sv_vehicle const *v;

	/* (HALO_H3_RESERVE_SEATS=0: none kept, as before) */
	if (vehicle == NONE || !label[0] || (getenv("HALO_H3_RESERVE_SEATS") && !atoi(getenv("HALO_H3_RESERVE_SEATS"))))
		return;
	v = &h3sv.vehicles[vehicle];
	if (!vehicle_there(v))
		return;
	if (flag)
		evaluate(expression_next(seat), &on, 0);
	for (k = 0; k < h3sv_reserved_count && !(h3sv_reserved[k].object == v->object && !_stricmp(h3sv_reserved[k].seat, label)); k++)
		;
	if (on == 0.0f)
	{
		if (k < h3sv_reserved_count)
			h3sv_reserved[k] = h3sv_reserved[--h3sv_reserved_count];
		return;
	}
	if (k == h3sv_reserved_count && h3sv_reserved_count < H3SV_MAXIMUM_RESERVED)
	{
		h3sv_reserved[k].object = v->object;
		snprintf(h3sv_reserved[k].seat, sizeof(h3sv_reserved[k].seat), "%s", label);
		h3sv_reserved_count++;
	}
	/* (an AI already in it: out) */
	{
		struct object_iterator iterator;
		struct object_datum *object;
		long player = local_player_get_player_index(0);
		long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct unit_definition *definition = unit_definition_get(object_get(v->object)->definition_index);

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *unit = (struct unit_datum *)object;

			if (iterator.index == player_unit || object->object.parent_object_index != v->object || unit->unit.parent_seat_index < 0 ||
				unit->unit.parent_seat_index >= definition->unit.seats.count ||
				!vehicle_seat_is(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, unit->unit.parent_seat_index, struct unit_seat), label))
				continue;
			unit_scripting_exit_vehicle(iterator.index);
			run_event("vehicle", "%s keeps the %s's %s for the player: its AI got out", thread ? thread->name : "a script", vehicle_short_name(v->palette), label);
		}
	}
	run_event("vehicle", "%s reserves the %s's %s seat", thread ? thread->name : "a script", vehicle_short_name(v->palette), label);
}

static long vehicle_seat_squad(long vehicle, struct h3s_squad const *s, char const *seat)
{
	struct h3sv_vehicle const *v = &h3sv.vehicles[vehicle];
	struct data_iterator iterator;
	struct actor_datum *actor;
	struct unit_definition *definition;
	long seated = 0, members = 0;
	float nearest = 1e9f;

	if (!vehicle_there(v) || !s->placed || s->encounter == NONE)
		return 0;
	if (!vehicle_seatable(v->object) && !(getenv("HALO_H3_SEAT_ANY") && atoi(getenv("HALO_H3_SEAT_ANY"))))
	{
		static long told;

		if (told++ < 8)
			run_event("vehicle", "%s's crew not seated: its %s has no collision model", s->name, vehicle_short_name(v->palette));
		return 0;
	}
	definition = unit_definition_get(object_get(v->object)->definition_index);
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long unit = actor->meta.unit_index;
		short k, chosen = NONE;

		if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) == s->encounter && getenv("HALO_H3_SEAT_LOG") && (unit == NONE || !object_try_and_get(unit) ||
			object_get(unit)->object.parent_object_index != NONE))
			platform_log("h3 seats: %s: an actor of unit %lx %s", s->name, unit, unit == NONE || !object_try_and_get(unit) ? "(none)" :
				object_get(unit)->object.parent_object_index == v->object ? "in this vehicle" : "in another object");
		if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != s->encounter || unit == NONE || !object_try_and_get(unit) ||
			object_get(unit)->object.parent_object_index != NONE)
		{
			continue;
		}
		members++;
		if (vehicle_seat_within > 0.0f)
		{
			real_point3d p;
			float dx, dy, dz;

			object_get_origin(unit, &p);
			dx = p.x - v->position[0], dy = p.y - v->position[1], dz = p.z - v->position[2];
			if (dx * dx + dy * dy + dz * dz < nearest)
				nearest = dx * dx + dy * dy + dz * dz;
			if (dx * dx + dy * dy + dz * dz > vehicle_seat_within * vehicle_seat_within)
				continue;
		}
		for (k = 0; k < definition->unit.seats.count && chosen == NONE; k++)
		{
			/* (h3-play: by the seat's kind too - Halo 3's warthog_g is the kit Warthog's W-gunner) */
			if (seat && seat[0] && (!_stricmp(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat)->label, seat) ||
				(!(getenv("HALO_H3_SEAT_KINDS") && !atoi(getenv("HALO_H3_SEAT_KINDS"))) &&
				vehicle_seat_is(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat), seat))) &&
				!unit_seat_filled(v->object, k) && unit_seat_boarding_target(v->object, k) == NONE &&
				!vehicle_seat_reserved(v->object, TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat)->label))
				chosen = k;
		}
		for (k = 0; k < definition->unit.seats.count && chosen == NONE; k++)
		{
			/* (vehicles round 2, the review's F5: never a boarding seat - warthog_b_g
			matched "_g" - whose rider the boarding rules put out again) */
			if (!unit_seat_filled(v->object, k) && unit_seat_boarding_target(v->object, k) == NONE &&
				!vehicle_seat_reserved(v->object, TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat)->label))
				chosen = k;
		}
		if (chosen == NONE)
			break;
		unit_scripting_enter_vehicle(unit, v->object, TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, chosen, struct unit_seat)->label);
		seated += object_get(unit)->object.parent_object_index == v->object;
		if (getenv("HALO_H3_SEAT_LOG"))
			platform_log("h3 seats: %s actor unit %lx into seat %s of %s: %s", s->name, unit,
				TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, chosen, struct unit_seat)->label, vehicle_short_name(v->palette),
				object_get(unit)->object.parent_object_index == v->object ? "seated" : "refused");
	}
	if (getenv("HALO_H3_SEAT_LOG") && !seated)
		platform_log("h3 seats: %s into %s: none seated (squad placed %d encounter %d, %ld actors on foot, the nearest %.1f away)", s->name,
			vehicle_short_name(v->palette), (int)s->placed, (int)s->encounter, members, (double)sqrtf(nearest));
	return seated;
}

/* squads aboard a vehicle: their actors out of the level until unloaded */
static void vehicle_load(long vehicle, unsigned long ai, char const *seat, char const *who)
{
	long squad, n = 0;

	if (vehicle == NONE || !ai)
		return;
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad *s = &h3s.squads[squad];

		if (!ai_value_names(ai, squad) || s->vehicles)
			continue;
		/* (a vehicle this engine makes - a Ghost, a Warthog -: its actors
		seated in it as this engine seats a unit, each that can be; one that
		cannot stays on foot. Not hidden: no unload would bring them back) */
		if (!h3sv.vehicles[vehicle].dropship)
		{
			long seated = vehicle_seat_squad(vehicle, s, seat);

			run_event("vehicle", "%s: %s into the %s (%s): %ld seated", who, s->name, vehicle_short_name(h3sv.vehicles[vehicle].palette),
				seat ? seat : "", seated);
			continue;
		}
		/* (aboard already in another seat - 100's beach marines, one actor a
		seat -: any of the vehicle's unloads sets it down) */
		if (s->riding == vehicle + 1 && strcmp(s->riding_seat, seat ? seat : ""))
			s->riding_seat[0] = 0;
		else
			snprintf(s->riding_seat, sizeof(s->riding_seat), "%s", seat ? seat : "");
		s->riding = (short)(vehicle + 1);
		if (s->placed && s->encounter != NONE)
		{
			ai_scripting_erase((long)s->encounter);
			s->placed = FALSE;
		}
		/* (placed when unloaded) */
		s->wanted = TRUE;
		n++;
	}
	if (n)
	{
		h3sv.loads++;
		h3s.progress++;
		run_event("vehicle", "%s: %ld squads aboard the %s (%s)", who, n, vehicle_short_name(h3sv.vehicles[vehicle].palette), seat ? seat : "");
	}
}

/* the ground under a point (its height; FALSE none) */
static boolean ground_under(real_point3d const *point, real_point3d *ground)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -120.0f };

	start.z -= 0.5f;
	if (!collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &start, &down, NONE, &collision))
		return FALSE;
	*ground = collision.point;
	ground->z += 0.2f;
	return TRUE;
}

static void vehicle_unload(long vehicle, char const *seat, char const *who)
{
	struct h3sv_vehicle *v;
	real_point3d here, ground;
	long squad, n = 0;

	if (vehicle == NONE || !(v = &h3sv.vehicles[vehicle])->live)
	{
		if (getenv("HALO_H3_SEAT_LOG"))
			run_event("vehicle", "%s: an unload (%s) of no vehicle made here (%ld)", who, seat ? seat : "", vehicle);
		return;
	}
	if (vehicle_there(v))
		object_get_origin(v->object, &here);
	else
		here.x = v->position[0], here.y = v->position[1], here.z = v->position[2];
	if (!ground_under(&here, &ground))
	{
		ground = here;
		ground.z -= 2.0f;
	}
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad *s = &h3s.squads[squad];
		char const *rode = s->riding_seat;

		if (s->riding != vehicle + 1)
			continue;
		if (seat && seat[0] && rode[0] && !strstr(rode, seat) && !strstr(seat, rode))
			continue;
		s->riding = 0;
		s->riding_seat[0] = 0;
		if (s->encounter == NONE && s->spare)
			spare_encounter(squad, who);
		if (s->encounter == NONE)
			continue;
		encounter_prepare(s->encounter);
		if (!s->placed)
		{
			ai_scripting_place((long)s->encounter);
			s->placed = TRUE;
			s->created = TRUE;
			s->placed_clock = h3s.clock;
			s->spawned = ai_scripting_living_count((long)s->encounter);
		}
		/* (its actors on the ground under the dropship, in a ring) */
		{
			struct data_iterator iterator;
			struct actor_datum *actor;
			long k = 0;

			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
			{
				real_point3d at;
				float angle = 0.9f * (float)k + 0.6f * (float)n;

				if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != s->encounter || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index))
					continue;
				at.x = ground.x + (1.2f + 0.4f * (float)(k / 6)) * (float)cos(angle);
				at.y = ground.y + (1.2f + 0.4f * (float)(k / 6)) * (float)sin(angle);
				at.z = ground.z + 0.1f;
				object_set_position(actor->meta.unit_index, &at, NULL, NULL);
				k++;
				h3sv.dropped++;
			}
		}
		if (s->objective != s->first_objective)
			squad_migrate(squad, s->objective, "unloaded");
		n++;
	}
	if (n)
	{
		h3sv.unloads++;
		h3s.progress++;
		run_event("vehicle", "%s: the %s unloads %ld squads (%s) at %.1f %.1f %.1f", who, vehicle_short_name(v->palette), n, seat ? seat : "",
			ground.x, ground.y, ground.z);
	}
	else if (getenv("HALO_H3_SEAT_LOG"))
	{
		long riding = 0;

		for (squad = 0; squad < h3s.squad_count; squad++)
			riding += h3s.squads[squad].riding == vehicle + 1;
		run_event("vehicle", "%s: the %s unloads none (%s): %ld squads aboard", who, vehicle_short_name(v->palette), seat ? seat : "", riding);
	}
}

/* (h3-ai3, AL-14) one actor of a riding squad set down under its vehicle */
static void vehicle_exit_one(long vehicle, long squad, char const *who)
{
	struct h3s_squad *s = &h3s.squads[squad];
	struct h3sv_vehicle *v = &h3sv.vehicles[vehicle];
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *definition;
	long before[64], before_count = 0, places = 1, k;
	real_point3d here, ground;
	struct data_iterator iterator;
	struct actor_datum *actor;

	if (!scenario || s->encounter >= scenario->ai_encounters.count)
		return;
	definition = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, s->encounter, struct encounter_definition);
	if (definition->squads.count > 0)
		places = TAG_BLOCK_GET_ELEMENT(&definition->squads, 0, struct squad_definition)->starting_locations.count;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL && before_count < 64)
		if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) == s->encounter)
			before[before_count++] = iterator.datum_index;
	encounter_prepare(s->encounter);
	encounter_spawn_actor((long)s->encounter, 0);
	s->placed = TRUE;
	s->created = TRUE;
	s->wanted = TRUE;
	s->exited++;
	if (vehicle_there(v))
		object_get_origin(v->object, &here);
	else
		here.x = v->position[0], here.y = v->position[1], here.z = v->position[2];
	if (!ground_under(&here, &ground))
	{
		ground = here;
		ground.z -= 2.0f;
	}
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		real_point3d at;
		float angle = 1.1f * (float)s->exited;

		if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != s->encounter || actor->meta.unit_index == NONE ||
			!object_try_and_get(actor->meta.unit_index))
			continue;
		for (k = 0; k < before_count && before[k] != iterator.datum_index; k++)
			;
		if (k < before_count)
			continue;
		at.x = ground.x + 1.4f * (float)cos(angle);
		at.y = ground.y + 1.4f * (float)sin(angle);
		at.z = ground.z + 0.1f;
		object_set_position(actor->meta.unit_index, &at, NULL, NULL);
		h3sv.dropped++;
		{
			void h3_ai3_mark_unloaded(long actor_index);

			h3_ai3_mark_unloaded(iterator.datum_index);
		}
	}
	s->spawned = ai_scripting_living_count((long)s->encounter);
	if (s->exited >= places)
	{
		s->riding = 0;
		s->riding_seat[0] = 0;
	}
	if (s->objective != s->first_objective)
		squad_migrate(squad, s->objective, "unloaded");
	platform_log("h3 campaign: %s: one of %s out of the %s (%d of %ld) at tick %ld", who, s->name, vehicle_short_name(v->palette), (int)s->exited,
		places, (long)game_time_get());
}

/* (ai_vehicle_exit) the squads an AI value names that ride a vehicle: unloaded from it */
static void vehicles_exit(unsigned long ai, char const *who)
{
	long squad;

	if (getenv("HALO_H3_AI2_LOG"))
		platform_log("h3 campaign: %s: ai_vehicle_exit of ai value %08lx (kind %lu) at tick %ld", who, ai, ai >> 29, (long)game_time_get());
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad *s = &h3s.squads[squad];
		long vehicle = s->riding - 1;
		char seat[24];

		if (!s->riding || !ai_value_names(ai, squad) || vehicle < 0 || vehicle >= h3sv.vehicle_count)
			continue;
		/* (h3-ai3, spec h3/ai-allies.md AL-14: an actor's value - "squad/N", object_get_ai of ai_get_object - lets that one
		actor out: one of the squad made under the dropship, the rest aboard; the squad stays riding until all its places
		are out. HALO_H3_AI3_EXIT=0: the whole squad, as h3-ai2) */
		if ((ai >> 29) == 4 && s->encounter != NONE && __extension__ ({ boolean h3_ai2_switch(int step); h3_ai2_switch(12); }))
		{
			vehicle_exit_one(vehicle, squad, who);
			continue;
		}
		/* (that squad alone: its own seat) */
		snprintf(seat, sizeof(seat), "%s", s->riding_seat[0] ? s->riding_seat : "");
		{
			short others[H3S_MAXIMUM_SQUADS / 8];
			long k, n = 0;

			/* (the vehicle's other riders kept aboard: their riding put aside a moment) */
			for (k = 0; k < h3s.squad_count && n < (long)(sizeof(others) / sizeof(others[0])); k++)
			{
				if (k != squad && h3s.squads[k].riding == s->riding)
				{
					others[n++] = (short)k;
					h3s.squads[k].riding = -h3s.squads[k].riding;
				}
			}
			vehicle_unload(vehicle, "", who);
			for (k = 0; k < n; k++)
				h3s.squads[others[k]].riding = -h3s.squads[others[k]].riding;
		}
	}
}

/* a thread's fly step: its dropship toward the point; TRUE when there (or
when the thread has no dropship to fly: the step passes) */
static boolean vehicle_fly(struct h3s_script *thread, long point, float tolerance, long tick)
{
	struct h3sv_vehicle *v;
	float d[3], distance;

	if (thread->cs_vehicle == NONE || thread->cs_vehicle >= h3sv.vehicle_count || point < 0 || point >= h3sv.point_count)
		return TRUE;
	v = &h3sv.vehicles[thread->cs_vehicle];
	/* (one sent off - it climbs away - is not flown by its script again) */
	if (!v->live || (!v->dropship && !v->flown) || v->leaving_since != NONE)
		return TRUE;
	/* (round 5: a vignette's path playing - not a loop -: the script's flight waits for its end; a loop: ended by it) */
	if (v->path_plus && !v->path_loop)
		return FALSE;
	if (v->path_plus)
		v->path_plus = 0, v->flying = v->vignette = FALSE;
	if (!v->flying || memcmp(v->target, h3sv.points[point].position, sizeof(v->target)))
	{
		memcpy(v->target, h3sv.points[point].position, sizeof(v->target));
		v->flying = TRUE;
		v->fly_since = tick;
		h3sv.flights++;
		if (h3sv.flights <= 400)
			run_event("vehicle", "%s: the %s flies to %s (%.1f %.1f %.1f) from %.1f %.1f %.1f", thread->name, vehicle_short_name(v->palette),
				h3sv.points[point].name, v->target[0], v->target[1], v->target[2], v->position[0], v->position[1], v->position[2]);
	}
	d[0] = v->target[0] - v->position[0], d[1] = v->target[1] - v->position[1], d[2] = v->target[2] - v->position[2];
	distance = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	if (tolerance < 0.5f)
		tolerance = 0.5f;
	/* (stuck - 40 s on one leg -: there) */
	if (distance <= tolerance || tick - v->fly_since > 40 * 30)
	{
		if (distance > tolerance)
			memcpy(v->position, v->target, sizeof(v->position));
		v->flying = FALSE;
		return TRUE;
	}
	return FALSE;
}

/* (round 5) a vehicle's place on its vignette's path at a frame: the
path's root node in the anchor's frame, the object's origin under it by the
model's root node's default place (the dropship's "hull" 1.4 up) */
static void vehicle_path_place(struct h3sv_vehicle const *v, long frame, float *position, float *forward, float *up)
{
	struct h3sv_path const *path = &h3sv_paths.list[v->path_plus - 1];
	struct h3sv_model const *model = dropship_model(v->palette);
	float const *f = path->frame[frame < 0 ? 0 : frame >= path->frames ? path->frames - 1 : frame];
	float anchor[4] = { 0.0f, 0.0f, (float)sin(v->anchor[3] * 0.5f), (float)cos(v->anchor[3] * 0.5f) };
	float root[4], moved[3], rest_t[3] = { 0.0f, 0.0f, 0.0f }, rest_q[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, object[4], back[3];
	static float const x[3] = { 1.0f, 0.0f, 0.0f }, z[3] = { 0.0f, 0.0f, 1.0f };
	long n;

	for (n = 0; model && n < model->node_count; n++)
	{
		if (!strcmp(model->names[n], path->root))
		{
			memcpy(rest_t, model->translation[n], sizeof(rest_t));
			/* (its rest turned the other way: the object's turn is the root's less its own) */
			rest_q[0] = -model->rotation[n][0], rest_q[1] = -model->rotation[n][1], rest_q[2] = -model->rotation[n][2];
			rest_q[3] = model->rotation[n][3];
			break;
		}
	}
	/* (the root in the world: the anchor's turn and place; the object's turn
	the root's less its rest, its origin back from the root by the rest) */
	h3sv_quaternion_rotate(anchor, f, moved);
	h3sv_quaternion_multiply(anchor, f + 3, root);
	h3sv_quaternion_multiply(root, rest_q, object);
	h3sv_quaternion_rotate(object, rest_t, back);
	for (n = 0; n < 3; n++)
		position[n] = v->anchor[n] + moved[n] - back[n];
	h3sv_quaternion_rotate(object, x, forward);
	h3sv_quaternion_rotate(object, z, up);
}

/* (round 5) a vehicle's vignette's ticks left (unit_get_custom_animation_time): 0 none or a loop */
static long vehicle_vignette_time(long vehicle)
{
	struct h3sv_vehicle const *v;
	long left;

	if (vehicle == NONE || vehicle < 0 || vehicle >= h3sv.vehicle_count)
		return 0;
	v = &h3sv.vehicles[vehicle];
	if (!v->live || !v->path_plus || v->path_loop)
		return 0;
	left = h3sv_paths.list[v->path_plus - 1].frames - (h3s.clock - v->path_since);
	return left > 0 ? left : 0;
}

/* (round 4) a vignette a vehicle plays - custom_animation_relative: 070's
landing Pelicans, their landing animation's root moving them from where
they are to the anchor (a cutscene flag) -: a dropship or a flown aircraft
flown there in a line at its speed, the scripts'
unit_is_playing_custom_animation true on its way.
(round 5) Where the animation's own root path was read (vignettes_gather):
the vehicle follows it, frame by frame, relative to the anchor - its turns,
its banking, its landing -, unit_is_playing_custom_animation true until its
last frame; custom_animation_relative_loop (flag | H3SV_VIGNETTE_LOOP) plays
its loop over and over (the Pelican's idle at the LZ) until another order
moves it. HALO_H3_VIGNETTES=0: none (they stay where they are, as before);
HALO_H3_VIGNETTE_PATHS=0: the line, as round 4 */
static void vehicle_vignette(unsigned long datum, long flag, struct h3s_script const *thread)
{
	long vehicle = vehicle_of_expression(datum, thread), path = NONE;
	boolean loop = (flag & H3SV_VIGNETTE_LOOP) != 0;
	struct h3sv_vehicle *v;
	char const *name = "";

	flag &= ~(long)H3SV_VIGNETTE_LOOP;
	if (vehicle == NONE || flag < 0 || flag >= h3s.flag_count)
		return;
	v = &h3sv.vehicles[vehicle];
	if (!v->live || (!v->dropship && !v->flown) || v->leaving_since != NONE)
		return;
	{
		unsigned char const *object = expression_at(datum);
		unsigned char const *graph = object ? expression_at(expression_next(object)) : NULL;
		unsigned char const *animation = graph ? expression_at(expression_next(graph)) : NULL;

		name = animation ? expression_text(animation) : "";
		if (graph && animation)
			path = vignette_path_find(expression_text(graph), name);
	}
	if (path != NONE)
	{
		float position[3], forward[3], up[3];

		v->path_plus = (short)(path + 1);
		v->path_loop = loop;
		v->path_since = h3s.clock;
		v->anchor[0] = h3s.flags[flag][0], v->anchor[1] = h3s.flags[flag][1], v->anchor[2] = h3s.flags[flag][2];
		v->anchor[3] = h3s.flags[flag][3];
		v->flying = TRUE;
		v->vignette = TRUE;
		v->fly_since = h3s.clock;
		h3sv.vignettes++;
		vehicle_path_place(v, 0, position, forward, up);
		run_event("vehicle", "%s: the %s plays its vignette %s%s: its own path, %ld frames, from %.1f %.1f %.1f (anchor flag %ld at %.1f %.1f %.1f; it was at "
			"%.1f %.1f %.1f)", thread->name, vehicle_short_name(v->palette), name, loop ? " (a loop)" : "", h3sv_paths.list[path].frames, position[0],
			position[1], position[2], flag, v->anchor[0], v->anchor[1], v->anchor[2], v->position[0], v->position[1], v->position[2]);
		return;
	}
	/* (a loop of no path read: it holds where it is, as before) */
	if (loop)
		return;
	v->path_plus = 0;
	v->target[0] = h3s.flags[flag][0], v->target[1] = h3s.flags[flag][1], v->target[2] = h3s.flags[flag][2];
	/* (an exit, a take-off - 070's cs_lz_pelican_0_exits plays
	070vd_pelican_exit on the same anchor -: away from the anchor, up and
	ahead along its facing, not back to it) */
	if (strstr(name, "exit") || strstr(name, "leave") || strstr(name, "takeoff") || strstr(name, "depart") || strstr(name, "_out"))
	{
		v->target[0] = v->position[0] + 150.0f * (float)cos(v->facing);
		v->target[1] = v->position[1] + 150.0f * (float)sin(v->facing);
		v->target[2] = v->position[2] + 40.0f;
	}
	/* (its speed: there in about 15 s - 070's landing waits 19 s at most for
	it -, at least its own) */
	{
		float dx = v->target[0] - v->position[0], dy = v->target[1] - v->position[1], dz = v->target[2] - v->position[2];
		float wanted = sqrtf(dx * dx + dy * dy + dz * dz) / (15.0f * (float)H3SV_DROPSHIP_SPEED);

		v->speed = wanted > 1.0f ? wanted : 1.0f;
	}
	v->flying = TRUE;
	v->vignette = TRUE;
	v->fly_since = h3s.clock;
	h3sv.vignettes++;
	run_event("vehicle", "%s: the %s plays its vignette: flown to flag %ld (%.1f %.1f %.1f) from %.1f %.1f %.1f", thread->name,
		vehicle_short_name(v->palette), flag, v->target[0], v->target[1], v->target[2], v->position[0], v->position[1],
		v->position[2]);
}

/* (round 5) a vehicle on its vignette's path: placed at this tick's frame;
at its last, it stays there (a loop starts over) */
static void vehicle_path_step(struct h3sv_vehicle *v)
{
	struct h3sv_path const *path = &h3sv_paths.list[v->path_plus - 1];
	long frame = h3s.clock - v->path_since;
	float position[3], forward[3], up[3];
	real_point3d p;
	real_vector3d f, u;

	if (frame < 0)
		frame = 0;
	if (v->path_loop)
		frame %= path->frames;
	vehicle_path_place(v, frame, position, forward, up);
	memcpy(v->position, position, sizeof(v->position));
	v->facing = atan2f(forward[1], forward[0]);
	p.x = position[0], p.y = position[1], p.z = position[2];
	f.i = forward[0], f.j = forward[1], f.k = forward[2];
	u.i = up[0], u.j = up[1], u.k = up[2];
	object_set_position(v->object, &p, &f, &u);
	if (getenv("HALO_H3_VIGNETTE_LOG") && frame % 30 == 0)
		platform_log("h3 campaign: vignette %s frame %ld: %.2f %.2f %.2f facing %.1f up %.2f %.2f %.2f", path->animation, frame, position[0],
			position[1], position[2], (double)(v->facing * 57.29578f), up[0], up[1], up[2]);
	if (!v->path_loop && frame >= path->frames - 1)
	{
		v->path_plus = 0;
		v->flying = v->vignette = FALSE;
	}
}

/* each tick: the dropships flown, a vehicle the level lost made again */
/* (round 4) a Phantom's chin gun: at the player when he is within 60 units
of it, in its sight (no structure between) - bursts of three plasma bolts,
a second between bursts, a little error - the level's plasma bolt (the
sandbox's plasma cannon's or plasma rifle's, else the kit's), fired by the
Covenant's team. Halo 3's Phantom turret (a vehicle of its own, crewed) is
not made here: its fire is. HALO_H3_DROPSHIP_GUNS=0: they hold fire */
static void dropship_gun(struct h3sv_vehicle *v)
{
	static char const *const bolts[] =
	{
		"h2\\weapons\\plasma_cannon bullet", "h2\\weapons\\plasma_rifle bullet", "h2\\weapons\\plasma_pistol bullet",
		"weapons\\plasma rifle\\bolt", "vehicles\\banshee\\banshee bolt", "vehicles\\ghost\\ghost bolt", NULL
	};
	long player = local_player_get_player_index(0), unit, k;
	struct object_datum *target;
	real_point3d here, at, gun;
	real_vector3d to;
	float distance, facing_x, facing_y;
	struct collision_result collision;
	struct object_placement_data data;

	if (h3s.clock < v->gun_next || (getenv("HALO_H3_DROPSHIP_GUNS") && !atoi(getenv("HALO_H3_DROPSHIP_GUNS"))))
		return;
	if (!h3sv.bolt_looked)
	{
		h3sv.bolt_looked = TRUE;
		h3sv.bolt = NONE;
		for (k = 0; bolts[k] && h3sv.bolt == NONE; k++)
			h3sv.bolt = tag_loaded('proj', bolts[k]);
		platform_log("h3 campaign: the Phantoms' guns fire %s", h3sv.bolt != NONE ? tag_get_name(h3sv.bolt) : "nothing (no bolt in the level)");
	}
	if (h3sv.bolt == NONE || player == NONE || (unit = player_get(player)->unit_index) == NONE || !(target = object_try_and_get(unit)) ||
		TEST_FLAG(target->object.damage_flags, _object_dead_bit))
		return;
	object_get_origin(v->object, &here);
	object_get_origin(unit, &at);
	at.z += 0.5f;
	/* (the chin: ahead of its middle and under it) */
	facing_x = (float)cos(v->facing), facing_y = (float)sin(v->facing);
	gun.x = here.x + facing_x * 4.0f, gun.y = here.y + facing_y * 4.0f, gun.z = here.z - 1.5f;
	to.i = at.x - gun.x, to.j = at.y - gun.y, to.k = at.z - gun.z;
	distance = (float)sqrt(to.i * to.i + to.j * to.j + to.k * to.k);
	if (distance > 60.0f || distance < 3.0f)
	{
		v->gun_next = h3s.clock + 15;
		return;
	}
	if (collision_test_line(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &gun, &at, v->object,
		&collision))
	{
		v->gun_next = h3s.clock + 15;
		return;
	}
	to.i /= distance, to.j /= distance, to.k /= distance;
	/* (its error: up to two degrees) */
	to.i += ((float)(rand() % 1000) / 1000.0f - 0.5f) * 0.07f;
	to.j += ((float)(rand() % 1000) / 1000.0f - 0.5f) * 0.07f;
	to.k += ((float)(rand() % 1000) / 1000.0f - 0.5f) * 0.07f;
	distance = (float)sqrt(to.i * to.i + to.j * to.j + to.k * to.k);
	to.i /= distance, to.j /= distance, to.k /= distance;
	object_placement_data_new(&data, h3sv.bolt, NONE);
	data.owner_team_index = 3;      /* (this engine's Covenant) */
	data.position = gun;
	data.forward = to;
	/* (its up square to its forward: objects.c asserts the two are axes) */
	{
		float lift = to.k, length;

		data.up.i = -to.i * lift, data.up.j = -to.j * lift, data.up.k = 1.0f - to.k * lift;
		length = (float)sqrt(data.up.i * data.up.i + data.up.j * data.up.j + data.up.k * data.up.k);
		if (length < 0.05f)
		{
			data.up.i = 1.0f - to.i * to.i, data.up.j = -to.j * to.i, data.up.k = -to.k * to.i;
			length = (float)sqrt(data.up.i * data.up.i + data.up.j * data.up.j + data.up.k * data.up.k);
		}
		data.up.i /= length, data.up.j /= length, data.up.k /= length;
	}
	{
		struct projectile_definition const *definition = (struct projectile_definition const *)tag_get('proj', h3sv.bolt);
		float speed = definition->projectile.initial_velocity > 0.0f ? definition->projectile.initial_velocity : 1.0f;

		data.translational_velocity.i = to.i * speed;
		data.translational_velocity.j = to.j * speed;
		data.translational_velocity.k = to.k * speed;
	}
	if (object_new(&data) != NONE)
		h3sv.bolts_fired++;
	if (v->gun_burst <= 1)
	{
		v->gun_burst = 3;
		v->gun_next = h3s.clock + 30;
	}
	else
	{
		v->gun_burst--;
		v->gun_next = h3s.clock + 4;
	}
}

/* (round 5) an actor made braindead once (dropship_pilots_update) */
static void dropship_actor_braindead(long actor)
{
	long k;

	for (k = 0; k < h3sv_braindead.count; k++)
	{
		if (h3sv_braindead.actors[k] == actor)
			return;
	}
	if (h3sv_braindead.count < (long)(sizeof(h3sv_braindead.actors) / sizeof(h3sv_braindead.actors[0])))
		h3sv_braindead.actors[h3sv_braindead.count++] = actor;
	actor_braindead(actor, TRUE);
}

/* (round 5) a dropship's pilot let go (the dropship gone): its actor erased */
static void dropship_pilot_release(struct h3sv_vehicle *v)
{
	if (v->piloted && actor_try_and_get(v->pilot_actor))
		actor_erase(v->pilot_actor, TRUE);
	v->piloted = FALSE;
}

/* (round 5) a place in a dropship's model's frame put in the world (its
object's place and turn) */
static void dropship_point(struct h3sv_vehicle const *v, float const *local, real_point3d *out)
{
	struct object_datum *o = object_get(v->object);
	real_vector3d const *f = &o->object.forward, *u = &o->object.up;
	real_vector3d left;
	real_point3d origin;

	object_get_origin(v->object, &origin);
	left.i = u->j * f->k - u->k * f->j;
	left.j = u->k * f->i - u->i * f->k;
	left.k = u->i * f->j - u->j * f->i;
	out->x = origin.x + f->i * local[0] + left.i * local[1] + u->i * local[2];
	out->y = origin.y + f->j * local[0] + left.j * local[1] + u->j * local[2];
	out->z = origin.z + f->k * local[0] + left.k * local[1] + u->k * local[2];
}

/* (round 5) the dropships' pilots. A dropship's squad's characters (its
fire team's, made by h3_characters.c: a Phantom's Elite, a Pelican's marine)
are placed with it at its starting location; here each dropship takes the
nearest of them as its pilot: braindead (this engine's AI does not fly it),
held in its driver's seat - the seat marker of Halo 3's vehicle (the
dropship here is a scenery kind: no seat to enter) - every tick, facing as
it does. The squad's others (a pilot whose dropship is not made yet - 100's
driver02 before the scripts place it -) are held in its first dropship the
same way. A dropship gone erases its pilot. HALO_H3_DROPSHIP_PILOTS=0: none
(h3_characters.c makes no dropship's characters either) */
static void dropship_pilots_update(void)
{
	long i, squad;

	if (getenv("HALO_H3_DROPSHIP_PILOTS") && !atoi(getenv("HALO_H3_DROPSHIP_PILOTS")))
		return;
	/* (each dropship without a pilot: the nearest of its squad's actors to its starting location) */
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle *v = &h3sv.vehicles[i];
		struct h3s_squad const *s;
		struct data_iterator iterator;
		struct actor_datum *actor;
		float best = 1e9f, start[3];
		long chosen = NONE, k;

		if (v->piloted && (!actor_try_and_get(v->pilot_actor) || !object_try_and_get(v->pilot_unit) ||
			TEST_FLAG(object_get(v->pilot_unit)->object.damage_flags, _object_dead_bit)))
		{
			/* (its pilot killed or erased) */
			v->piloted = FALSE;
			v->pilot_actor = NONE;
			v->crewed = TRUE;
		}
		if (!v->live || !v->dropship || v->piloted || v->crewed || v->palette >= H3SV_GIANT_FIRST || v->squad == NONE ||
			v->squad >= h3s.squad_count || !vehicle_there(v))
		{
			continue;
		}
		s = &h3s.squads[v->squad];
		if (!s->placed || s->encounter == NONE)
			continue;
		memcpy(start, v->position, sizeof(start));
		for (k = 0; k < h3sv.location_count; k++)
		{
			if (h3sv.locations[k].squad == v->squad && h3sv.locations[k].location == v->location)
				memcpy(start, h3sv.locations[k].position, sizeof(start));
		}
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			real_point3d p;
			float dx, dy, dz;
			long n;
			boolean taken = FALSE;

			if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != s->encounter || actor->meta.unit_index == NONE ||
				!object_try_and_get(actor->meta.unit_index) || TEST_FLAG(object_get(actor->meta.unit_index)->object.damage_flags, _object_dead_bit))
			{
				continue;
			}
			for (n = 0; n < h3sv.vehicle_count && !taken; n++)
				taken = h3sv.vehicles[n].live && h3sv.vehicles[n].piloted && h3sv.vehicles[n].pilot_actor == iterator.datum_index;
			if (taken)
				continue;
			object_get_origin(actor->meta.unit_index, &p);
			dx = p.x - start[0], dy = p.y - start[1], dz = p.z - start[2];
			if (dx * dx + dy * dy + dz * dz < best)
				best = dx * dx + dy * dy + dz * dz, chosen = iterator.datum_index;
		}
		if (chosen == NONE)
		{
			/* (none: a squad of no characters made - it stays unpiloted) */
			if (h3s.clock - v->made_tick > 5 * 30)
				v->crewed = TRUE;
			continue;
		}
		v->piloted = TRUE;
		v->crewed = TRUE;
		v->pilot_actor = chosen;
		v->pilot_unit = actor_get(chosen)->meta.unit_index;
		dropship_actor_braindead(chosen);
		h3sv.crews_seated++;
		{
			struct h3sv_model const *m = dropship_model(v->palette);

			run_event("vehicle", "%s's pilot (%s) in its %s's %s seat", s->name, tag_get_name(object_get(v->pilot_unit)->definition_index),
				vehicle_short_name(v->palette), m && m->pilot_known ? m->pilot_seat : "stand-in");
		}
	}
	/* (each pilot held in its seat; the squads' other actors in their first dropship) */
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad const *s = &h3s.squads[squad];
		struct data_iterator iterator;
		struct actor_datum *actor;
		long first = NONE;

		if (!s->vehicles || !s->placed || s->encounter == NONE)
			continue;
		for (i = 0; i < h3sv.vehicle_count && first == NONE; i++)
		{
			if (h3sv.vehicles[i].live && h3sv.vehicles[i].dropship && h3sv.vehicles[i].squad == squad && h3sv.vehicles[i].palette < H3SV_GIANT_FIRST &&
				vehicle_there(&h3sv.vehicles[i]))
				first = i;
		}
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct h3sv_vehicle const *in = NULL;
			struct h3sv_model const *m;
			struct object_datum *unit;
			real_point3d at;
			float seat[3] = { 3.0f, 0.0f, 1.0f };
			long n;

			if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != s->encounter || actor->meta.unit_index == NONE ||
				!(unit = object_try_and_get(actor->meta.unit_index)) || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
				unit->object.parent_object_index != NONE)
			{
				continue;
			}
			for (n = 0; n < h3sv.vehicle_count && !in; n++)
			{
				if (h3sv.vehicles[n].live && h3sv.vehicles[n].piloted && h3sv.vehicles[n].pilot_actor == iterator.datum_index && vehicle_there(&h3sv.vehicles[n]))
					in = &h3sv.vehicles[n];
			}
			if (!in && first != NONE)
			{
				in = &h3sv.vehicles[first];
				dropship_actor_braindead(iterator.datum_index);
			}
			if (!in)
				continue;
			m = dropship_model(in->palette);
			if (m && m->pilot_known)
				memcpy(seat, m->pilot, sizeof(seat));
			dropship_point(in, seat, &at);
			object_set_position(actor->meta.unit_index, &at, &object_get(in->object)->object.forward, &object_get(in->object)->object.up);
			unit->object.translational_velocity.i = unit->object.translational_velocity.j = unit->object.translational_velocity.k = 0.0f;
		}
	}
}

static void vehicles_update(void)
{
	long i;

	if (!h3sv.on)
		return;
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle *v = &h3sv.vehicles[i];

		if (!v->live)
			continue;
		if (!vehicle_there(v) && v->leaving_since != NONE)
		{
			dropship_pilot_release(v);
			v->live = FALSE;
			continue;
		}
		if (!vehicle_there(v))
		{
			/* (a structure BSP's level made again: the kind is this level's tag) */
			v->definition = vehicle_definition(v->palette);
			v->object = vehicle_object_make(v);
			if (v->object == NONE)
				continue;
		}
		if (v->leaving_since != NONE && h3s.clock - v->leaving_since > 8 * 30)
		{
			dropship_pilot_release(v);
			object_delete(v->object);
			v->live = FALSE;
			continue;
		}
		/* (round 4: its crew - the squad's actors h3_characters.c made at
		its starting location - seated: the driver's seat first (a label
		ending _d), the rest as they come. HALO_H3_CREWS=0: none) */
		if (!v->dropship && !v->flown && !v->crewed && v->squad != NONE && v->squad < h3s.squad_count && h3s.squads[v->squad].placed &&
			h3s.clock - v->made_tick < 120 * 30 && h3s.clock - v->made_tick >= 2 && (h3s.clock - v->made_tick) % 15 == 2 &&
			!(getenv("HALO_H3_CREWS") && !atoi(getenv("HALO_H3_CREWS"))))
		{
			struct unit_definition *definition = unit_definition_get(object_get(v->object)->definition_index);
			char const *driver = NULL;
			short k;

			for (k = 0; k < definition->unit.seats.count && !driver; k++)
			{
				char const *label = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat)->label;
				size_t length = strlen(label);

				if (length > 2 && !_stricmp(label + length - 2, "_d"))
					driver = label;
			}
			long seated;

			vehicle_seat_within = 5.0f;
			seated = vehicle_seat_squad(i, &h3s.squads[v->squad], driver);
			vehicle_seat_within = 0.0f;
			if (seated > 0)
			{
				v->crewed = TRUE;
				h3sv.crews_seated++;
				run_event("vehicle", "%s's crew in its %s", h3s.squads[v->squad].name, vehicle_short_name(v->palette));
			}
		}
		if (!v->dropship && !v->flown)
		{
			real_point3d p;

			object_get_origin(v->object, &p);
			v->position[0] = p.x, v->position[1] = p.y, v->position[2] = p.z;
			continue;
		}
		if (v->path_plus)
			vehicle_path_step(v);
		else if (v->flying)
		{
			float d[3], distance, step = (float)(v->palette >= H3SV_GIANT_FIRST ? H3SV_GIANT_SPEED : H3SV_DROPSHIP_SPEED) *
				(v->speed > 0.05f ? v->speed : 0.05f) / 30.0f;
			real_point3d p;
			real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };
			int k;

			d[0] = v->target[0] - v->position[0], d[1] = v->target[1] - v->position[1], d[2] = v->target[2] - v->position[2];
			distance = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (distance > 0.001f)
			{
				float wanted = atan2f(d[1], d[0]), turn;

				if (step > distance)
					step = distance;
				for (k = 0; k < 3; k++)
					v->position[k] += d[k] / distance * step;
				/* (it turns toward where it flies, 60 degrees a second at most, when it moves across) */
				if (d[0] * d[0] + d[1] * d[1] > 0.25f)
				{
					turn = wanted - v->facing;
					while (turn > 3.14159265f)
						turn -= 6.2831853f;
					while (turn < -3.14159265f)
						turn += 6.2831853f;
					if (turn > 0.035f)
						turn = 0.035f;
					if (turn < -0.035f)
						turn = -0.035f;
					v->facing += turn;
				}
			}
			p.x = v->position[0], p.y = v->position[1], p.z = v->position[2];
			forward.i = (float)cos(v->facing), forward.j = (float)sin(v->facing), forward.k = 0.0f;
			object_set_position(v->object, &p, &forward, &up);
			/* (a vignette's flight ends there - no thread waits on it -, or
			after 40 s) */
			if (v->vignette && (distance <= 0.5f || h3s.clock - v->fly_since > 40 * 30))
				v->flying = v->vignette = FALSE;
		}
		/* (a Phantom's gun, while it is not sent off) */
		if (v->dropship && v->leaving_since == NONE && strstr(vehicle_short_name(v->palette), "phantom"))
			dropship_gun(v);
		/* (an aircraft held where it is between its legs, not let fall) */
		if (v->flown && TEST_FLAG(object_get(v->object)->object.damage_flags, _object_dead_bit))
			v->flown = v->flying = FALSE;
		if (v->flown)
		{
			struct object_datum *o = object_get(v->object);

			if (!v->flying)
			{
				real_point3d p;
				real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

				p.x = v->position[0], p.y = v->position[1], p.z = v->position[2];
				forward.i = (float)cos(v->facing), forward.j = (float)sin(v->facing), forward.k = 0.0f;
				object_set_position(v->object, &p, &forward, &up);
			}
			o->object.translational_velocity.i = o->object.translational_velocity.j = o->object.translational_velocity.k = 0.0f;
		}
	}
	dropship_pilots_update();
	dropship_board_update();
}

/* (h3-camp8) the Pelican boarded: a dropship here is a scenery stand-in with no seats (h3_level.c), so 010's end -
010_jungle_mission_won waits for (vehicle_test_seat dam_pelican ? (unit (player0))) - could not be met but by any other
vehicle (round 7: forced).
(h3-camp9, the camp8 audit F-2; spec devices.md DV-4/DV-7..DV-9) Boarded as Halo 3's Pelican is: the action button held
12 updates within a player seat's entry radius (the seat's 0xBC: 1.25) of its entry marker - only pelican_p_l05 / p_r05 are
open to a player (dropship_model_read) -, measured from his middle (0.6 over his feet), while the Pelican moves under 3 wu/s
(the seats' maximum relative speed: hovering, not flying) and is not leaving. Nothing else is asked: no script opens it, no
landing. vehicle_test_seat answers yes for that Pelican only, unit_in_vehicle yes while he is aboard; he is aboard while he
stays within the entry radius + 1.5 of that marker and the Pelican stays that slow, and no longer after a revert. He is not
carried (a stand-in: no seat animation). HALO_H3_PELICAN_BOARD=0: not; HALO_H3_PELICAN_BOARD_ANY=1: round 8's
reach (7 across, 2 over to 8 under, in flight too) */
static long dropship_aboard = NONE;
static void const *dropship_aboard_scenario;
static float dropship_aboard_at[3], dropship_aboard_reach;

static boolean dropship_aboard_is(long vehicle)
{
	return dropship_aboard != NONE && dropship_aboard_scenario == global_scenario_get() && (vehicle == NONE || vehicle == dropship_aboard);
}

static void dropship_aboard_end(char const *why)
{
	if (dropship_aboard == NONE)
		return;
	run_event("vehicle", "the player is no longer aboard the %s (%s)", vehicle_short_name(h3sv.vehicles[dropship_aboard].palette), why);
	dropship_aboard = NONE;
}

/* (h3-camp9, spec DV-9: a seat is entered only under its maximum relative speed, 3 wu/s - the Pelican hovering, not flying)
a dropship slow enough to board: moved under 0.1 unit (3 wu/s) in the last tick, not leaving */
static boolean dropship_at_rest(struct h3sv_vehicle const *v)
{
	return vehicle_there(v) && v->leaving_since == NONE && h3s.clock - v->rest_since >= 1;
}

/* (h3-camp9) a dropship's seat entry nearest a point: its place in the world, its reach, its label (FALSE: none read) */
static boolean dropship_entry_nearest(struct h3sv_vehicle const *v, real_point3d const *here, real_point3d *at, float *reach, char const **label)
{
	struct h3sv_model const *m = dropship_model(v->palette);
	long e;
	float best = -1.0f;

	if (!m || !vehicle_there(v))
		return FALSE;
	for (e = 0; e < m->entry_count; e++)
	{
		real_point3d p;
		float d;

		dropship_point(v, m->entry[e], &p);
		d = distance_squared3d(here, &p);
		if (best < 0.0f || d < best)
		{
			best = d;
			*at = p;
			*reach = m->entry_radius[e];
			if (label)
				*label = m->entry_label[e];
		}
	}
	return best >= 0.0f;
}

/* (h3-camp9) a point (the player's feet) within a seat entry's reach: within its radius + 0.5 of the marker, measured from his
middle (0.6 over his feet), as the engine measures a seat's entrance; or under the bay's marker - within the radius + 0.5
across and the marker up to 3 units over his middle -, standing in for the Pelican's ramp, which this stand-in does not
lower (no seat animation here) */
static boolean dropship_entry_reached(real_point3d const *feet, real_point3d const *entry, float reach)
{
	static int ramp = -1;
	float dx = entry->x - feet->x, dy = entry->y - feet->y, up = entry->z - (feet->z + 0.6f);
	float across = sqrtf(dx * dx + dy * dy);

	/* (spec DV-8: within the seat's entry radius (1.25) of its entry marker, standing on the bay floor. STAND-IN, on by
	default (the camp9 audit H-1): the Pelican here is a scenery stand-in whose bay floor cannot be stood on - p-010 put on
	the entry fell through it into the dam's kill volume -, so the dam's edge beside the hovering bay counts: within the
	entry radius + 1.5 across and the marker up to 3 over his middle (the ramp a person walks up). HALO_H3_PELICAN_RAMP=0:
	the spec's reach only) */
	if (ramp < 0)
		ramp = !(getenv("HALO_H3_PELICAN_RAMP") && !atoi(getenv("HALO_H3_PELICAN_RAMP")));
	return sqrtf(dx * dx + dy * dy + up * up) <= reach || (ramp && across <= reach + 1.5f && up >= -1.5f && up <= 3.0f);
}

static void dropship_board_update(void)
{
	static long held, held_since = NONE, last_action;
	static int on = -1, any = -1;
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;
	boolean action;
	real_point3d here;
	long i;

	if (on < 0)
	{
		on = !(getenv("HALO_H3_PELICAN_BOARD") && !atoi(getenv("HALO_H3_PELICAN_BOARD")));
		any = getenv("HALO_H3_PELICAN_BOARD_ANY") && atoi(getenv("HALO_H3_PELICAN_BOARD_ANY"));
	}
	if (dropship_aboard_scenario != global_scenario_get())
		dropship_aboard = NONE;
	/* (each dropship's rest: where it stood still since) */
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle *v = &h3sv.vehicles[i];
		float dx = v->position[0] - v->rest_position[0], dy = v->position[1] - v->rest_position[1], dz = v->position[2] - v->rest_position[2];

		if (v->live && v->dropship && dx * dx + dy * dy + dz * dz > 0.1f * 0.1f)
			v->rest_since = h3s.clock;
		if (v->live && v->dropship)
			memcpy(v->rest_position, v->position, sizeof(v->rest_position));
	}
	if (!on || !object || TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.parent_object_index != NONE)
	{
		held = 0, held_since = NONE;
		return;
	}
	object_get_origin(unit, &here);
	if (dropship_aboard != NONE)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[dropship_aboard];
		float dx = here.x - dropship_aboard_at[0], dy = here.y - dropship_aboard_at[1], dz = here.z - dropship_aboard_at[2];

		if (!vehicle_there(v))
			dropship_aboard_end("it is gone");
		else if (!any && !dropship_at_rest(v))
			dropship_aboard_end("it moved off");
		else if (dx * dx + dy * dy + dz * dz > dropship_aboard_reach * dropship_aboard_reach)
			dropship_aboard_end("he left its seat");
	}
	/* (spec DV-4/DV-8: the action button (RB) held - the seat is entered 12-13 updates after it went down) */
	/* (the unit's action bit is set on the update the button goes down, not while it is held (t18-010: in reach of the bay,
	the Pelican at rest, the button held 1.5 s every 4 s, no board): a hold is the button gone down and seen again within 45
	updates; the seat is taken 12 updates into it. The camp9 audit L-1: every update from then on) */
	action = (((struct unit_datum *)object)->unit.control_flags & FLAG(_unit_control_action_bit)) != 0;
	if (action)
	{
		if (held_since == NONE)
			held_since = h3s.clock;
		last_action = h3s.clock;
	}
	else if (held_since != NONE && h3s.clock - last_action > 45)
		held_since = NONE;
	held = held_since == NONE ? 0 : h3s.clock - held_since + 1;
	if (!held || held < (any ? 1 : 12) || (any && held > 1))
		return;
	for (i = 0; i < h3sv.vehicle_count && dropship_aboard == NONE; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];
		real_point3d entry;
		float reach = 0.0f, d;
		char const *label = "?";

		if (!v->live || !v->dropship || !vehicle_there(v) || strcmp(vehicle_short_name(v->palette), "pelican"))
			continue;
		if (any)
		{
			float dx = here.x - v->position[0], dy = here.y - v->position[1], under = v->position[2] - here.z;

			if (dx * dx + dy * dy > 7.0f * 7.0f || under < -2.0f || under > 8.0f)
				continue;
			entry = here, reach = 12.0f;
		}
		else
		{
			if (!dropship_entry_nearest(v, &here, &entry, &reach, &label))
				continue;
			d = sqrtf(distance_squared3d(&here, &entry));
			if (d < 6.0f && (held - 12) % 60 == 0)
				run_event("vehicle", "the action button held %.1f from the %s's seat %s entry (reach %.2f): %s", d, vehicle_short_name(v->palette), label,
					reach, dropship_at_rest(v) ? "slow enough" : "moving too fast");
			if (!dropship_entry_reached(&here, &entry, reach) || !dropship_at_rest(v))
				continue;
			/* (aboard while within 1.5 more than he was when he boarded - the ramp reach boards from 2.7 away: fin-010 left and
			boarded again every update) */
			reach = (d > reach ? d : reach) + 1.5f;
		}
		dropship_aboard = i;
		dropship_aboard_scenario = global_scenario_get();
		dropship_aboard_at[0] = entry.x, dropship_aboard_at[1] = entry.y, dropship_aboard_at[2] = entry.z;
		dropship_aboard_reach = reach;
		h3s.progress++;
		run_event("vehicle", "the player boards the pelican at %.1f %.1f %.1f: seat %s, %.1f from its entry (a stand-in: no seat animation, not carried)",
			v->position[0], v->position[1], v->position[2], label, sqrtf(distance_squared3d(&here, &entry)));
	}
}

/* (h3-camp8) a giant's engine destroyed: its squad's actors (its pilot, character 15 on 040) killed - the giant dies, as
Halo 3's Scarab does when its core goes; the giant itself stays where it stands (giant_dead: no longer counted) */
static long giant_kind(struct h3sv_vehicle const *v);

/* (h3-camp9, a test's: HALO_H3_GIANT_SHOTS=1 - a screenshot (main.c's) at a giant's kneel and at its death explosion) */
static void giant_test_shot(char const *what)
{
	extern char halo_screenshot_name[64];

	if (getenv("HALO_H3_GIANT_SHOTS") && atoi(getenv("HALO_H3_GIANT_SHOTS")) && !halo_screenshot_name[0])
		snprintf(halo_screenshot_name, sizeof(halo_screenshot_name), "giant-%s-%ld", what, h3s.clock);
}

/* (h3-camp10, a test's: HALO_H3_GIANT_CAM="DIST:HEIGHT:ANGLE" - the camera (the scripted one: no HUD, no first-person
weapon) held DIST across and HEIGHT over the first live giant's feet, ANGLE degrees round from its facing, looking at its
middle 5 up; the walker plays on. Screenshots (HALO_H3_GIANT_SHOTS=1 names them): "walk" 20 s and 60 s after the camera
first sees it standing, "kneel" when down (giant_test_shot), "rear" from behind 3 s into the kneel, "core" 3 s after the core
dies, "explosion". The rear shot and the 4 s before it are taken from behind, 30 across) */
static void giant_camera_update(void)
{
	static long first = -1, rear_at = -1, core_at = -1, walk_shots = 0;
	char const *setting = getenv("HALO_H3_GIANT_CAM");
	float dist = 45.0f, height = 12.0f, angle = 60.0f, a, d, h, yaw, pitch;
	struct h3sv_vehicle const *v = NULL;
	long i;
	real_point3d at;
	real_vector3d forward, up;
	void director_script_camera(boolean scripted);
	void scripted_camera_set_camera_point_absolute(real_point3d const *position, real_vector3d const *forward,
		real_vector3d const *up, real field_of_view, word transition_time);

	if (!setting)
		return;
	sscanf(setting, "%f:%f:%f", &dist, &height, &angle);
	for (i = 0; i < h3sv.vehicle_count && !v; i++)
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST && vehicle_there(&h3sv.vehicles[i]))
			v = &h3sv.vehicles[i];
	if (!v)
		return;
	if (first < 0 || first > h3s.clock)
		first = h3s.clock, walk_shots = 0;
	if (walk_shots < 6 && h3s.clock - first == 300 + 450 * walk_shots && v->gs.buckle_phase == 0)
		giant_test_shot("walk"), walk_shots++;
	if (v->gs.buckle_phase == 2 && rear_at < 0)
		rear_at = h3s.clock + 240;
	if (rear_at >= 0 && h3s.clock == rear_at - 180)
		giant_test_shot("kneel2");
	if (rear_at >= 0 && h3s.clock == rear_at)
		giant_test_shot("rear");
	if (v->gs.destroyed && core_at < 0)
		core_at = h3s.clock + 90;
	if (core_at >= 0 && h3s.clock == core_at)
		giant_test_shot("core");
	d = dist, h = height, a = angle;
	if (rear_at >= 0 && h3s.clock >= rear_at - 120 && h3s.clock <= rear_at + 5)
		d = 26.0f, h = 12.0f, a = 180.0f;
	/* (a clear view: of a few angles round it, the first whose line to its middle meets no structure or other object -
	chosen again every 3 s) */
	{
		static long chosen_at = -1000;
		static float chosen = 0.0f;
		static float const offsets[] = { 0.0f, 45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f };
		long o;

		static float chosen_for = -1000.0f;

		if (h3s.clock - chosen_at >= 90 || h3s.clock < chosen_at || chosen_for != a)
		{
			chosen_at = h3s.clock;
			chosen_for = a;
			chosen = 0.0f;
			for (o = 0; o < (long)(sizeof(offsets) / sizeof(offsets[0])); o++)
			{
				float b = (float)v->facing + (a + offsets[o]) * 0.01745329f;
				real_point3d from, mid;
				real_vector3d line;
				struct collision_result hit;

				from.x = v->position[0] + d * cosf(b), from.y = v->position[1] + d * sinf(b), from.z = v->position[2] - giant_kneel_depth() * v->gs.buckle + h;
				mid.x = v->position[0], mid.y = v->position[1], mid.z = v->position[2] - giant_kneel_depth() * v->gs.buckle + 5.0f;
				line.i = (mid.x - from.x) * 0.85f, line.j = (mid.y - from.y) * 0.85f, line.k = (mid.z - from.z) * 0.85f;
				real_vector3d back;
				struct location where;

				back.i = -line.i, back.j = -line.j, back.k = -line.k;
				scenario_location_from_point(&where, &from);
				/* (both ways - a camera inside a wall meets nothing looking out of it -, and in a cluster of the level) */
				boolean clear = where.cluster_index != NONE &&
					!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_back_facing_surfaces_bit) |
					FLAG(_collision_test_front_facing_surfaces_bit), &mid, &back, v->object, &hit);
				int level;

				/* (its feet, middle and top all in view: 1, 5 and 10 over its feet) */
				for (level = 0; level < 3 && clear; level++)
				{
					real_point3d to = mid;

					to.z += level == 0 ? -4.0f : level == 1 ? 0.0f : 5.0f;
					line.i = (to.x - from.x) * 0.9f, line.j = (to.y - from.y) * 0.9f, line.k = (to.z - from.z) * 0.9f;
					clear = !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
						FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit), &from, &line, v->object, &hit);
				}
				if (clear)
				{
					chosen = offsets[o];
					break;
				}
			}
		}
		a += chosen;
	}
	a = (float)v->facing + a * 0.01745329f;
	at.x = v->position[0] + d * cosf(a), at.y = v->position[1] + d * sinf(a);
	at.z = v->position[2] - giant_kneel_depth() * v->gs.buckle + h;
	{
		float tx = v->position[0] - at.x, ty = v->position[1] - at.y, tz = v->position[2] - giant_kneel_depth() * v->gs.buckle + 5.0f - at.z;

		yaw = atan2f(ty, tx), pitch = atan2f(tz, sqrtf(tx * tx + ty * ty));
	}
	forward.i = cosf(yaw) * cosf(pitch), forward.j = sinf(yaw) * cosf(pitch), forward.k = sinf(pitch);
	up.i = -cosf(yaw) * sinf(pitch), up.j = -sinf(yaw) * sinf(pitch), up.k = cosf(pitch);
	director_script_camera(TRUE);
	scripted_camera_set_camera_point_absolute(&at, &forward, &up, 70.0f * 0.01745329f, 0);
}

static void giant_crew_killed(struct h3sv_vehicle const *v)
{
	struct h3s_squad const *q;

	if (getenv("HALO_H3_GIANT_DEAD") && !atoi(getenv("HALO_H3_GIANT_DEAD")))
		return;
	if (!v->live || v->palette < H3SV_GIANT_FIRST || v->squad == NONE || v->squad >= h3s.squad_count)
		return;
	q = &h3s.squads[v->squad];
	if (q->placed && q->encounter != NONE)
	{
		ai_scripting_kill((long)q->encounter);
		run_event("vehicle", "the giant's squad %s killed with its engine", q->name);
	}
}

/* (h3-camp9, spec GI-9) a giant's core destroyed: object_model_target_destroyed of it is true at once; it sinks for good
(buckle_phase 4); 15 s on, its death explosion and its crew's death (giants_update). That giant only (GI-2, GI-10) */
static void giant_destroy(struct h3sv_vehicle *v, char const *how)
{
	v->gs.destroyed = TRUE;
	v->gs.core_dead_at = h3s.clock;
	v->gs.buckle_at_death = v->gs.buckle;
	v->gs.buckle_phase = 4;
	v->gs.buckle_since = h3s.clock;
	v->flying = FALSE;
	h3s.progress++;
	run_event("vehicle", "the giant %s's core destroyed (%s; %.0f of the player's damage on its parts): it sinks; its death explosion in 15 s",
		v->squad != NONE && v->squad < h3s.squad_count ? h3s.squads[v->squad].name : "?", how, (double)v->gs.damage_total);
	/* (h3-camp10, the camp9 audit L-5, spec GI-9: "the other crew member died when the core was destroyed (count 2 -> 1 at
	+1)": of its squad's living actors all but one are killed now, the last with the explosion. Which one stays is not
	measured: the first found (INFERRED). HALO_H3_GIANT_CREW_AT_CORE=0: all at the explosion, as round 9) */
	if (!(getenv("HALO_H3_GIANT_CREW_AT_CORE") && !atoi(getenv("HALO_H3_GIANT_CREW_AT_CORE"))) && v->squad != NONE && v->squad < h3s.squad_count &&
		h3s.squads[v->squad].placed && h3s.squads[v->squad].encounter != NONE && !(getenv("HALO_H3_GIANT_DEAD") && !atoi(getenv("HALO_H3_GIANT_DEAD"))))
	{
		struct data_iterator iterator;
		struct actor_datum *actor;
		long kept = 0, killed = 0;

		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long unit = actor->meta.unit_index;

			if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != h3s.squads[v->squad].encounter || unit == NONE ||
				!object_try_and_get(unit) || TEST_FLAG(object_get(unit)->object.damage_flags, _object_dead_bit))
				continue;
			if (!kept++)
				continue;
			unit_kill(unit);
			killed++;
			/* (the camp10 audit L8: one, all GI-9 measured (2 -> 1)) */
			break;
		}
		if (killed)
			run_event("vehicle", "the giant %s's core destroyed: %ld of its crew killed with it, %ld left for the explosion",
				h3s.squads[v->squad].name, killed, kept - killed);
	}
}

/* (h3-camp9) a live giant whose engine is not destroyed: any */
static boolean giants_standing(void)
{
	long i;

	for (i = 0; i < h3sv.vehicle_count; i++)
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST && !h3sv.vehicles[i].gs.destroyed)
			return TRUE;
	return FALSE;
}

/* (h3-camp9, F-4) the giant an Object Names index is: the giant made for that body (its squad location's giant body index);
else, when the level has one giant location only, a name with "scarab" or "giant" in it is that giant (040: scarab_giant).
-1 - NONE - none: not known */
static long giant_of_name(long name)
{
	long i, locations = 0, only = NONE;

	if (name < 0 || name >= h3s.object_count)
		return NONE;
	for (i = 0; i < h3sv.vehicle_count; i++)
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST && h3sv.vehicles[i].body == name)
			return i;
	/* (h3-camp10, the camp9 audit L-4: the name fallback is off by default - every giant on the three discs is tied to its
	body by its squad location's Giant Body Index (gb-040/070/100: scarab_giant, bb_scarab, cin_scarab_a/b). A name not tied
	is "not destroyed". HALO_H3_GIANT_NAME_FALLBACK=1: a one-giant level's name with "scarab"/"giant" in it, as round 9) */
	if (!(getenv("HALO_H3_GIANT_NAME_FALLBACK") && atoi(getenv("HALO_H3_GIANT_NAME_FALLBACK"))))
		return NONE;
	for (i = 0; i < h3sv.location_count; i++)
		locations += h3sv.locations[i].palette >= H3SV_GIANT_FIRST;
	if (locations != 1 || (!strstr(h3s.objects[name].name, "scarab") && !strstr(h3s.objects[name].name, "giant")))
		return NONE;
	for (i = 0; i < h3sv.vehicle_count; i++)
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST)
			only = i;
	return only;
}

/* (h3-camp9, F-1) the player on a giant: standing on it (a ray 3 units down from him meets the giant), or in a trigger volume
attached to it (040's vol_scarab moves with the hull) */
static boolean giant_player_on(struct h3sv_vehicle const *v, real_point3d const *here)
{
	struct collision_result hit;
	real_point3d from = *here;
	real_vector3d down = { 0.0f, 0.0f, -3.0f };
	long k;

	if (!vehicle_there(v))
		return FALSE;
	from.z += 0.3f;
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_objects_machines_bit), &from, &down, NONE, &hit) &&
		hit.type == _collision_result_object && hit.object_index == v->object)
	{
		return TRUE;
	}
	for (k = 0; k < h3s.volume_count; k++)
		if (h3s.volumes[k].object >= 0 && volume_attached_object(h3s.volumes[k].object) == v->object && volume_holds(k, here))
			return TRUE;
	/* (or over its deck: within 14 units across of its middle and 4 or more over it - its deck is 8.1 over it, round 5's
	s040i -, when the ray meets the giant's collision as the structure's) */
	{
		float dx = here->x - v->position[0], dy = here->y - v->position[1];

		float deck = v->position[2] + 8.1f - giant_kneel_depth() * v->gs.buckle;

		/* (within 1.5 under its deck's height or over it: kneeling, the ground beside it is not its deck - q-040) */
		if (dx * dx + dy * dy < 14.0f * 14.0f && here->z > deck - 1.5f && here->z < deck + 6.0f)
			return TRUE;
	}
	if (getenv("HALO_H3_GIANT_ON_LOG") && h3s.clock % 30 == 0)
		run_event("giant", "not on it: the ray down from %.1f %.1f %.1f meets %s", here->x, here->y, here->z, hit.type == _collision_result_object ?
			"an object (not the giant)" : hit.type == _collision_result_structure ? "the structure" : "nothing");
	return FALSE;
}

/* (h3-camp9) a giant's target place t in the world now (FALSE: none) */
static boolean giant_target_point(struct h3sv_vehicle const *v, long g, long t, real_point3d *point)
{
	if (!vehicle_there(v) || g == NONE || t < 0 || t >= h3sv.giants[g].target_count)
		return FALSE;
	/* (the object's own place: lowered already while it buckles) */
	dropship_point(v, h3sv.giants[g].target_model[t], point);
	return TRUE;
}

static long giant_target_of(struct h3sv_vehicle const *v, short kind, short only, real_point3d const *from, real_point3d *point);

/* (h3-camp9) the nearest target of a part kind of a giant to a point - its place now -, NONE none (a broken leg's skipped) */
static long giant_target_of_kind(struct h3sv_vehicle const *v, short kind, real_point3d const *from, real_point3d *point)
{
	return giant_target_of(v, kind, NONE, from, point);
}

/* (h3-camp9) the same, of one section only when section is not NONE */
static long giant_target_of(struct h3sv_vehicle const *v, short kind, short only, real_point3d const *from, real_point3d *point)
{
	long g = giant_kind(v), t, best = NONE;
	float best_d = 1.0e9f;

	for (t = 0; g != NONE && t < h3sv.giants[g].target_count; t++)
	{
		real_point3d p;
		short section = h3sv.giants[g].target_section[t];
		float d;

		if (h3sv.giants[g].section_kind[section] != kind || (only != NONE && section != only) || v->gs.part_broken_at[section] ||
			!giant_target_point(v, g, t, &p))
			continue;
		d = distance_squared3d(from, &p);
		if (d < best_d)
			best = t, best_d = d, *point = p;
	}
	return best;
}

/* (h3-camp9) a giant's node's frame in the world now: the object's place and turn times the node's frame at rest in the
model (FALSE: no such node). Attached volumes on a giant use it: the stand-in's own node matrices lack the hull's turn, and
040's vol_scarab_top came out under the ground (t3-040: z -11.7, the Scarab's middle at -9.5, its deck 8 over it) */
static boolean giant_node_frame(long object, char const *node, real_matrix4x3 *frame)
{
	long i, g, n;
	struct h3sv_vehicle const *v = NULL;
	struct object_datum *o;
	real_vector3d left, const *f, *u;
	float axis[3], turned[3];
	float const *w;
	int k;

	for (i = 0; i < h3sv.vehicle_count && !v; i++)
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST && h3sv.vehicles[i].object == object)
			v = &h3sv.vehicles[i];
	if (!v || !vehicle_there(v) || (g = giant_kind(v)) == NONE)
		return FALSE;
	for (n = 0; n < h3sv.giants[g].node_count && _stricmp(h3sv.giants[g].node_names[n], node); n++)
		;
	if (n >= h3sv.giants[g].node_count)
		n = 0;
	if (!h3sv.giants[g].node_count)
		return FALSE;
	w = h3sv.giants[g].node_frame[n];
	o = object_get(v->object);
	f = &o->object.forward, u = &o->object.up;
	left.i = u->j * f->k - u->k * f->j;
	left.j = u->k * f->i - u->i * f->k;
	left.k = u->i * f->j - u->j * f->i;
	memset(frame, 0, sizeof(*frame));
	frame->scale = 1.0f;
	{
		real_point3d p;

		dropship_point(v, w, &p);
		frame->position = p;
	}
	for (k = 0; k < 3; k++)
	{
		real_vector3d *out = k == 0 ? &frame->forward : k == 1 ? &frame->left : &frame->up;

		axis[0] = k == 0, axis[1] = k == 1, axis[2] = k == 2;
		h3sv_quaternion_rotate(w + 3, axis, turned);
		out->i = f->i * turned[0] + left.i * turned[1] + u->i * turned[2];
		out->j = f->j * turned[0] + left.j * turned[1] + u->j * turned[2];
		out->k = f->k * turned[0] + left.k * turned[1] + u->k * turned[2];
	}
	return TRUE;
}

/* (h3-camp9) a giant kind's entry in h3sv.giants, NONE */
static long giant_kind(struct h3sv_vehicle const *v)
{
	long g;

	for (g = 0; g < h3sv.giant_count; g++)
		if (h3sv.giants[g].character == v->palette - H3SV_GIANT_FIRST)
			return g;
	return NONE;
}

/* (h3-camp9, spec GI-4..GI-8) a shot of the player's that ended at a point: the giant's target it hit - the nearest target
whose sphere (+1.5 - the stand-in's collision is the hull's only, not the parts' own surfaces, so a round stops on
the armour up to 1.5 from the marker -; an explosive's + its danger radius, 1..3) holds the point -, NONE none. Its part takes the shot's damage:
a leg, the rear shield, the head, a hatch; the engine only once the rear shield is destroyed (GI-8); the hull's main section
absorbs (GI-6). Only the player's shots are seen here (GI-5: allies' fire does nothing). HALO_H3_GIANT_PARTS=0: round 8's
box (12 across, 8 up or down of its middle raised 4, 1 a round, 8 an explosive, the engine at 40) */
/* (h3-camp9, the camp9 audit M-2) a blast's reach: full damage within the target's sphere + 1.5 (the round's reach), then
falling off linearly to nothing over the blast term (the danger radius, 1 .. 1.5) - INFERRED: the spec measured that blasts
4 up / 4 across under the thighs did nothing (GI gap: no falloff measured). *scale: the share of the damage, 1 a round */
static long giant_shot_target(struct h3sv_vehicle const *v, float const *end, float blast, float *scale)
{
	long g = giant_kind(v), t, best = NONE;
	float best_d = 1.0e9f;

	if (blast > 1.5f)
		blast = 1.5f;
	*scale = 1.0f;

	for (t = 0; g != NONE && t < h3sv.giants[g].target_count; t++)
	{
		real_point3d p;
		float dx, dy, dz, r = h3sv.giants[g].target_radius[t] + 1.5f + blast, d;

		if (h3sv.giants[g].section_kind[h3sv.giants[g].target_section[t]] == H3SV_PART_MAIN || !giant_target_point(v, g, t, &p))
			continue;
		/* (the core behind a whole rear shield: not a target - the shield takes the hit - GI-8) */
		if (h3sv.giants[g].section_kind[h3sv.giants[g].target_section[t]] == H3SV_PART_ENGINE && !v->gs.shield_broken)
			continue;
		/* (the core sits 1.6-2.5 under the deck this stand-in's collision has - the hull's biggest BSP only, not the opened rear
		Halo 3's player climbs into -: 1.5 more reach for it, a STAND-IN) */
		if (h3sv.giants[g].section_kind[h3sv.giants[g].target_section[t]] == H3SV_PART_ENGINE)
			r += 1.5f;
		dx = end[0] - p.x, dy = end[1] - p.y, dz = end[2] - p.z;
		d = dx * dx + dy * dy + dz * dz;
		if (d < r * r && d < best_d)
		{
			float full = r - blast, at = sqrtf(d);

			best = t, best_d = d;
			*scale = at <= full || blast <= 0.0f ? 1.0f : 1.0f - (at - full) / blast;
		}
	}
	return best;
}

/* (h3-camp10, item 5: the parts' own collision) a round along a line - from `from`, `along` a unit vector, the made hull
met `hull` units on (300 none) -: the giant's target whose sphere (the disc's target size about its marker) the line enters
first, NONE none. A part's own surface in front of the hull is met before the hull: what the player aims at (a weak spot
seen past the deck's edge) is hit, not the armour behind it. The hull made here (the model's collision BSPs at their
nodes' rest places) may stand up to 1.5 in front of a part's surface - the reach the end-point rule above already allows
(STAND-IN). Once the rear shield is destroyed its armour is open (GI-8: the core behind it is then hit): a line that meets
the hull within the shield's sphere + 1.5 goes on through the opening, the core (engine) counted where the line passes its
sphere within 6 more units (STAND-IN depth: the opened rear's collision is not made here, its BSP stays shut). The engine
is not a target while the shield is whole. *scale 1. HALO_H3_GIANT_RAY=0: the end-point rule only, as round 9 */
static long giant_ray_target(struct h3sv_vehicle const *v, real_point3d const *from, real_vector3d const *along, float hull)
{
	long g = giant_kind(v), t, best = NONE, shield = NONE;
	float best_at = 1.0e9f, opened = -1.0f;
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_GIANT_RAY") && !atoi(getenv("HALO_H3_GIANT_RAY"));
	if (off || g == NONE)
		return NONE;
	/* (the opened rear: where the line meets the hull, inside the destroyed shield's reach) */
	if (v->gs.shield_broken && hull < 300.0f)
	{
		real_point3d end, p;

		end.x = from->x + along->i * hull, end.y = from->y + along->j * hull, end.z = from->z + along->k * hull;
		for (t = 0; t < h3sv.giants[g].target_count && shield == NONE; t++)
		{
			if (h3sv.giants[g].section_kind[h3sv.giants[g].target_section[t]] == H3SV_PART_SHIELD && giant_target_point(v, g, t, &p) &&
				distance3d(&end, &p) < h3sv.giants[g].target_radius[t] + 1.5f)
			{
				shield = t;
				opened = hull + 6.0f;
			}
		}
	}
	for (t = 0; t < h3sv.giants[g].target_count; t++)
	{
		real_point3d p;
		real_vector3d oc;
		float r = h3sv.giants[g].target_radius[t], tca, d2, thc, enter, limit = hull + 1.5f;
		short kind = h3sv.giants[g].section_kind[h3sv.giants[g].target_section[t]];

		if (kind == H3SV_PART_MAIN || !giant_target_point(v, g, t, &p))
			continue;
		if (kind == H3SV_PART_ENGINE)
		{
			if (!v->gs.shield_broken)
				continue;
			if (opened > limit)
				limit = opened;
		}
		oc.i = p.x - from->x, oc.j = p.y - from->y, oc.k = p.z - from->z;
		tca = oc.i * along->i + oc.j * along->j + oc.k * along->k;
		d2 = oc.i * oc.i + oc.j * oc.j + oc.k * oc.k - tca * tca;
		/* (the camp10 audit L1: a sphere behind or beside the shooter - fired from inside it - is not met) */
		if (d2 > r * r || tca <= 0.0f)
			continue;
		/* (L2: a line that meets nothing within 300 units meets a part only through its middle part - 0.8 of its size) */
		if (hull >= 300.0f && d2 > 0.64f * r * r)
			continue;
		thc = sqrtf(r * r - d2);
		enter = tca - thc > 0.0f ? tca - thc : 0.0f;
		if (enter > limit || enter >= best_at)
			continue;
		best = t, best_at = enter;
	}
	return best;
}

/* (h3-camp9) a projectile kind's damage on a giant's part: its impact damage effect's upper bound, or its detonation's for an
explosive (Halo's damage effect 'jpt!'), else 7.5 a round / 25 an explosive (a STAND-IN: the spec measured blasts, not points
per blast; GI gap) */
static float giant_shot_damage(long definition_index, boolean explosive)
{
	struct projectile_definition const *definition = (struct projectile_definition const *)tag_get('proj', definition_index);
	float damage = 0.0f;
	long effect = explosive ? definition->projectile.attached_detonation_damage.index : definition->projectile.impact_damage.index;

	if (effect == NONE && explosive)
		effect = definition->projectile.impact_damage.index;
	if (effect != NONE)
		damage = ((struct damage_effect_definition const *)tag_get('jpt!', effect))->damage.damage_upper_bound;
	if (damage <= 0.0f)
		damage = explosive ? 25.0f : 7.5f;
	return damage;
}

/* (h3-camp9, spec GI-4..GI-8) a shot's damage on a giant's target t: its part takes it; a leg at its points buckles the giant,
the rear shield opens the core, the engine kills it; the others look only */
static void giant_hit(struct h3sv_vehicle *v, long g, long t, float damage, boolean explosive)
{
	long section;

	section = h3sv.giants[g].target_section[t];
	if (v->gs.part_broken_at[section] || (h3sv.giants[g].section_kind[section] != H3SV_PART_LEG && v->gs.part_damage[section] >=
		h3sv.giants[g].section_points[section]))
		return;
	v->gs.part_damage[section] += damage;
	v->gs.damage_total += damage;
	if (explosive || (long)(v->gs.part_damage[section] / 50.0f) != (long)((v->gs.part_damage[section] - damage) / 50.0f))
		run_event("giant", "%s's %s hit (%s): %.0f of %.0f", h3s.squads[v->squad].name, h3sv.giants[g].section_name[section],
			h3sv.giants[g].target_marker[t], (double)v->gs.part_damage[section], (double)h3sv.giants[g].section_points[section]);
	if (v->gs.part_damage[section] < h3sv.giants[g].section_points[section])
		return;
	switch (h3sv.giants[g].section_kind[section])
	{
	case H3SV_PART_LEG:
		v->gs.part_broken_at[section] = h3s.clock ? h3s.clock : 1;
		v->gs.leg_broken_ever = TRUE;
		/* (h3-camp10, spec GI-20: walking, the current walk cycle plays to its end first (60 frames, a frame an update here), then
		the kneel. HALO_H3_GIANT_FINISH_CYCLE=0: at once, as round 9) */
		if (v->gs.buckle_phase == 0 && v->flying && !(getenv("HALO_H3_GIANT_FINISH_CYCLE") && !atoi(getenv("HALO_H3_GIANT_FINISH_CYCLE"))))
			v->gs.buckle_phase = 5, v->gs.buckle_since = h3s.clock + (long)(60.0f - v->gs.walk_frame);
		else
			v->flying = FALSE;
		if (v->gs.buckle_phase == 0)
			v->gs.buckle_phase = 1, v->gs.buckle_since = h3s.clock;
		else if (v->gs.buckle_phase == 3)
		{
			/* (rising: lowered again from the amount it has - the lowering curve's u for it) */
			float u = 1.0f - sqrtf(1.0f - (v->gs.buckle < 1.0f ? v->gs.buckle : 1.0f));

			v->gs.buckle_phase = 1, v->gs.buckle_since = h3s.clock - (long)(u * 227.0f);
		}
		else if (v->gs.buckle_phase == 2)
			v->gs.buckle_since = h3s.clock;
		run_event("giant", "%s's %s broken: it buckles (its walk cycle finished first, then down in 7.6 s)", h3s.squads[v->squad].name, h3sv.giants[g].section_name[section]);
		return;
	case H3SV_PART_SHIELD:
		v->gs.shield_broken = TRUE;
		run_event("giant", "%s's rear shield destroyed: its core open", h3s.squads[v->squad].name);
		return;
	case H3SV_PART_ENGINE:
		giant_destroy(v, "its core shot");
		return;
	default:
		run_event("giant", "%s's %s destroyed (looks only)", h3s.squads[v->squad].name, h3sv.giants[g].section_name[section]);
		return;
	}
}

/* (h3-camp9, F-3, spec GI-16) the giants' state kept with a checkpoint and put back whole on a revert; the Pelican seat left */
static struct
{
	struct h3sv_giant_state state[H3SV_MAXIMUM_VEHICLES];
	/* (h3-camp10, the camp9 audit L-7: whose state each is - its squad and kind -, so a revert gives it back to that giant,
	not to whatever giant now holds the slot) */
	long squad[H3SV_MAXIMUM_VEHICLES];
	short palette[H3SV_MAXIMUM_VEHICLES];
	boolean used[H3SV_MAXIMUM_VEHICLES];   /* (handed out in this revert: the camp10 audit L7) */
	boolean kept;
} h3sv_giants_saved;

/* (h3-camp10, L-7) the saved state of the giant in slot i: the slot's own if it was saved for the same squad and kind, else
the saved one of that squad and kind in another slot; NULL none (a giant made after the save: whole) */
static struct h3sv_giant_state const *giants_saved_for(long i)
{
	struct h3sv_vehicle const *v = &h3sv.vehicles[i];
	long k;

	if (getenv("HALO_H3_GIANT_SAVED_BY_SLOT") && atoi(getenv("HALO_H3_GIANT_SAVED_BY_SLOT")))
		return &h3sv_giants_saved.state[i];
	if (h3sv_giants_saved.squad[i] == v->squad && h3sv_giants_saved.palette[i] == v->palette && !h3sv_giants_saved.used[i])
		return h3sv_giants_saved.used[i] = TRUE, &h3sv_giants_saved.state[i];
	/* (the camp10 audit L7: an entry handed to another slot once only) */
	for (k = 0; k < H3SV_MAXIMUM_VEHICLES; k++)
		if (h3sv_giants_saved.palette[k] == v->palette && h3sv_giants_saved.squad[k] == v->squad && v->palette >= H3SV_GIANT_FIRST &&
			!h3sv_giants_saved.used[k])
			return h3sv_giants_saved.used[k] = TRUE, &h3sv_giants_saved.state[k];
	return NULL;
}

static void dropship_aboard_end(char const *why);

static void giants_checkpoint(boolean restore)
{
	long i;

	if (getenv("HALO_H3_GIANT_CHECKPOINT") && !atoi(getenv("HALO_H3_GIANT_CHECKPOINT")))
		return;
	if (!restore)
	{
		for (i = 0; i < H3SV_MAXIMUM_VEHICLES; i++)
		{
			boolean giant = i < h3sv.vehicle_count && h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST;

			if (giant)
			{
				h3sv_giants_saved.state[i] = h3sv.vehicles[i].gs;
				h3sv_giants_saved.squad[i] = h3sv.vehicles[i].squad;
				h3sv_giants_saved.palette[i] = h3sv.vehicles[i].palette;
			}
			else
			{
				memset(&h3sv_giants_saved.state[i], 0, sizeof(h3sv_giants_saved.state[i]));
				h3sv_giants_saved.squad[i] = NONE;
				h3sv_giants_saved.palette[i] = NONE;
			}
		}
		h3sv_giants_saved.kept = TRUE;
		return;
	}
	dropship_aboard_end("a revert");
	memset(h3sv_giants_saved.used, 0, sizeof(h3sv_giants_saved.used));
	/* (the camp9 audit M-5: the clock went back; the dropships' rest from now, or "moving" until the clock caught up) */
	for (i = 0; i < h3sv.vehicle_count; i++)
		h3sv.vehicles[i].rest_since = h3s.clock - 30;
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle *v = &h3sv.vehicles[i];

		if (!v->live || v->palette < H3SV_GIANT_FIRST)
			continue;
		{
			struct h3sv_giant_state const *saved = h3sv_giants_saved.kept ? giants_saved_for(i) : NULL;

			if (v->gs.destroyed || v->gs.damage_total > 0.0f || v->gs.buckle_phase)
				run_event("giant", "revert: %s as saved: core %s, %.0f damage (was %s, %.0f)", v->squad != NONE ? h3s.squads[v->squad].name : "?",
					saved && saved->destroyed ? "destroyed" : "whole", (double)(saved ? saved->damage_total : 0.0f),
					v->gs.destroyed ? "destroyed" : "whole", (double)v->gs.damage_total);
			if (saved)
				v->gs = *saved;
			else
				memset(&v->gs, 0, sizeof(v->gs));
		}
		/* (its place: standing, or as low as it was) */
		if (vehicle_there(v))
		{
			real_point3d p;
			real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

			p.x = v->position[0], p.y = v->position[1], p.z = v->position[2] - v->gs.buckle * giant_kneel_depth();
			forward.i = (float)cos(v->facing), forward.j = (float)sin(v->facing), forward.k = 0.0f;
			object_set_position(v->object, &p, &forward, &up);
		}
	}
}

/* (object_model_target_destroyed of a giant: the player on its back - within
12 units of it across - 5 s: its engine destroyed, as the player does it
from inside; the giant stays) */
/* (round 6) a giant's own walk. Halo 3's Scarab, once its intro is played
(ai_force_active), walks its objective's areas by itself; here it walks
from place to place of its squad's objective's task areas
(h3s.objective_places - their firing positions on the loaded BSP's ground,
as a migration's), each 25..140 units from where it stands, at the giants'
walk (H3SV_GIANT_SPEED), turning as it goes, then stands 6..12 s. It
stands still while it plays a vignette or a command script moves it, while
the player is on its back (this engine does not carry him with it), and
once its engine is destroyed. HALO_H3_GIANT_WALK=0: it stands where it
is placed, as before */
static void giant_walk(struct h3sv_vehicle *v, real_point3d const *here)
{
	struct h3s_squad const *q;
	long first, count, i, best = NONE, live = 0;
	float best_score = -1.0f;

	if (v->flying || v->path_plus || v->gs.destroyed || v->gs.buckle_phase || v->squad == NONE || v->squad >= h3s.squad_count ||
		(getenv("HALO_H3_GIANT_WALK") && !atoi(getenv("HALO_H3_GIANT_WALK"))))
	{
		return;
	}
	if (!v->walk_next)
		v->walk_next = h3s.clock + 20 * 30;       /* (its intro first) */
	if (h3s.clock < v->walk_next)
		return;
	{
		float dx = here->x - v->position[0], dy = here->y - v->position[1];

		if (dx * dx + dy * dy < 14.0f * 14.0f && here->z > v->position[2] + 2.0f)
		{
			v->walk_next = h3s.clock + 2 * 30;
			return;
		}
	}
	q = &h3s.squads[v->squad];
	if (!h3s.places || q->objective < 0 || q->objective >= H3S_MAXIMUM_OBJECTIVES)
	{
		v->walk_next = h3s.clock + 10 * 30;
		return;
	}
	first = h3s.objective_places[q->objective].first;
	count = h3s.objective_places[q->objective].count;
	for (i = 0; i < count; i++)
	{
		float const *p = h3s.places[first + i];
		float dx = p[0] - v->position[0], dy = p[1] - v->position[1], d = sqrtf(dx * dx + dy * dy), score;
		struct location where;
		real_point3d point;
		unsigned long hash = (unsigned long)(i * 2654435761UL) ^ (unsigned long)(v->walks * 40503UL);

		if (d < 25.0f || d > 140.0f)
			continue;
		point.x = p[0], point.y = p[1], point.z = p[2] + 0.3f;
		scenario_location_from_point(&where, &point);
		if (where.cluster_index == NONE)
			continue;
		live++;
		score = (float)((hash >> 8) & 0xFFFF);
		if (score > best_score)
			best = first + i, best_score = score;
	}
	v->walk_next = h3s.clock + (6 + (v->walks % 7)) * 30;
	if (best == NONE)
		return;
	v->target[0] = h3s.places[best][0];
	v->target[1] = h3s.places[best][1];
	v->target[2] = h3s.places[best][2];
	v->speed = 1.0f;
	v->flying = TRUE;
	v->vignette = TRUE;             /* (the flight ends there) */
	v->fly_since = h3s.clock;
	v->walks++;
	run_event("giant", "%s walks to %.1f %.1f %.1f (%ld places of its objective %s here)", q->name, v->target[0], v->target[1], v->target[2],
		live, h3s.objective_names[q->objective]);
}

static void giants_update(void)
{
	real_point3d here;
	long i, k, player = local_player_get_player_index(0);
	boolean near = FALSE;
	float wanted = getenv("HALO_H3_GIANT_ENGINE") ? (float)atof(getenv("HALO_H3_GIANT_ENGINE")) : 40.0f;

	if (!h3sv.giant_count || !player_position(&here))
		return;
	giant_camera_update();
	/* (round 5, HALO_H3_GIANT_DROP's test: the player's height over the giant's middle, a second apart) */
	if (getenv("HALO_H3_GIANT_DROP") && h3s.clock % 30 == 0)
	{
		for (i = 0; i < h3sv.vehicle_count; i++)
		{
			struct h3sv_vehicle const *v = &h3sv.vehicles[i];

			if (v->live && v->palette >= H3SV_GIANT_FIRST)
				run_event("giant", "the player at %.1f %.1f %.1f: %.1f over the giant's middle (%.1f %.1f %.1f), %.1f across",
					here.x, here.y, here.z, here.z - v->position[2], v->position[0], v->position[1], v->position[2],
					sqrtf((here.x - v->position[0]) * (here.x - v->position[0]) + (here.y - v->position[1]) * (here.y - v->position[1])));
		}
	}
	extern void main_revert_map(void);

	/* (h3-camp9, a test of F-3: HALO_H3_TEST_GIANT_REVERT=1 - 20 s after a giant's death explosion (the mission seen going on),
	the game reverted once to its last checkpoint (main_revert_map, as a death does), so the log shows the giant's saved
	state put back) */
	{
		static long exploded_at = NONE;
		static boolean done;

		if (getenv("HALO_H3_TEST_GIANT_REVERT") && atoi(getenv("HALO_H3_TEST_GIANT_REVERT")) && !done)
		{
			boolean any = FALSE;

			for (i = 0; i < h3sv.vehicle_count; i++)
				any |= h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST && h3sv.vehicles[i].gs.exploded;
			if (any && exploded_at == NONE)
				exploded_at = h3s.clock;
			if (exploded_at != NONE && h3s.clock - exploded_at >= 600)
			{
				done = TRUE;
				run_event("giant", "test: the game reverted to its last checkpoint 20 s after the giant's death explosion (HALO_H3_TEST_GIANT_REVERT)");
				main_revert_map();
			}
		}
	}
	/* (h3-camp9, spec GI-7/GI-9: each giant's buckle and death, a tick at a time) */
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle *v = &h3sv.vehicles[i];
		long g = giant_kind(v), age = h3s.clock - v->gs.buckle_since, n;
		float was = v->gs.buckle;
		static long const pause[4] = { 90 * 30, 60 * 30, 30 * 30, 15 * 30 };
		long difficulty = game_difficulty_level_get();

		if (!v->live || v->palette < H3SV_GIANT_FIRST || g == NONE)
			continue;
		if (difficulty < 0 || difficulty > 3)
			difficulty = 1;
		/* (a broken leg: stunned 10 s, whole again in 5 more - "restored on resurrection") */
		for (n = 0; n < h3sv.giants[g].section_count && !v->gs.destroyed; n++)
			if (h3sv.giants[g].section_kind[n] == H3SV_PART_LEG && v->gs.part_broken_at[n] && h3s.clock - v->gs.part_broken_at[n] >= 15 * 30)
				v->gs.part_damage[n] = 0.0f, v->gs.part_broken_at[n] = 0;
		/* (h3-camp10: its walk cycle's frame, a frame an update while it walks) */
		if (v->flying && (v->gs.buckle_phase == 0 || v->gs.buckle_phase == 5))
			v->gs.walk_frame = fmodf(v->gs.walk_frame + 1.0f, 60.0f);
		switch (v->gs.buckle_phase)
		{
		case 5: /* (h3-camp10, GI-20: the walk cycle under way played to its end) */
			if (h3s.clock >= v->gs.buckle_since)
			{
				v->flying = FALSE;
				v->gs.buckle_phase = 1, v->gs.buckle_since = h3s.clock;
				run_event("giant", "%s's walk cycle ended: it kneels", h3s.squads[v->squad].name);
			}
			break;
		case 1: /* (lowering: h3-camp10, spec GI-20 - 227 updates on 1 - (1 - u)^2; round 9: 225 linear) */
		{
			float u = age >= 227 ? 1.0f : (float)age / 227.0f;

			v->gs.buckle = 1.0f - (1.0f - u) * (1.0f - u);
			if (age >= 227)
			{
				v->gs.buckle_phase = 2, v->gs.buckle_since = h3s.clock;
				run_event("giant", "%s is down (buckled; %ld s at this difficulty)", h3s.squads[v->squad].name, pause[difficulty] / 30);
				giant_test_shot("kneel");
			}
			break;
		}
		case 2: /* (down: the difficulty's pause, from the last leg broken) */
			if (age >= pause[difficulty])
			{
				v->gs.buckle_phase = 3, v->gs.buckle_since = h3s.clock;
				run_event("giant", "%s rises", h3s.squads[v->squad].name);
			}
			break;
		case 3: /* (rising: h3-camp10, spec GI-20 - 173 updates on a cubic ease in-out; round 9: 168 linear) */
		{
			float u = age >= 173 ? 1.0f : (float)age / 173.0f, e = u < 0.5f ? 4.0f * u * u * u : 1.0f - 4.0f * (1.0f - u) * (1.0f - u) * (1.0f - u);

			v->gs.buckle = 1.0f - e;
			if (age >= 173)
				v->gs.buckle_phase = 0, v->gs.buckle = 0.0f;
			break;
		}
		case 4: /* (dying: it sinks for good from +87 to +297; +448 the death explosion, its crew dead) */
			/* (the camp9 audit L-2: from the depth it had when the core died, not compounded tick by tick) */
			v->gs.buckle = age < 87 ? v->gs.buckle_at_death : age >= 297 ? 1.0f :
				v->gs.buckle_at_death + (1.0f - v->gs.buckle_at_death) * (float)(age - 87) / 210.0f;
			if (!v->gs.exploded && h3s.clock - v->gs.core_dead_at >= 448)
			{
				v->gs.exploded = TRUE;
				h3s.progress++;
				run_event("vehicle", "the giant %s's death explosion (15 s after its core): its crew dead, its squad counts 0 (no area damage here: a gap)",
					v->squad != NONE ? h3s.squads[v->squad].name : "?");
				giant_crew_killed(v);
				giant_test_shot("explosion");
			}
			break;
		}
		if (v->gs.buckle != was && vehicle_there(v))
		{
			real_point3d p;
			real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

			p.x = v->position[0], p.y = v->position[1], p.z = v->position[2] - v->gs.buckle * giant_kneel_depth();
			forward.i = (float)cos(v->facing), forward.j = (float)sin(v->facing), forward.k = 0.0f;
			object_set_position(v->object, &p, &forward, &up);
		}
	}
	if (!giants_standing())
		return;
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST)
			giant_walk(&h3sv.vehicles[i], &here);
	}
	/* (h3-camp9, spec GI-4..GI-8: the player's shots that ended this tick, each at a giant's part - giant_shot_target -: the
	part takes the shot's damage; a leg at its points buckles the giant, the rear shield at its points opens the core, the
	engine at its 35 kills it. HALO_H3_GIANT_PARTS=0: round 8's box, wherever the shot ends, the engine at
	HALO_H3_GIANT_ENGINE (40)) */
	{
		struct object_iterator iterator;
		struct object_datum *object;
		long count = 0;
		long seen[64], kinds[64];
		float positions[64][3];
		boolean explosive[64];
		float blasts[64];
		static int parts = -1;

		if (parts < 0)
			parts = !(getenv("HALO_H3_GIANT_PARTS") && !atoi(getenv("HALO_H3_GIANT_PARTS")));
		object_iterator_new(&iterator, _object_mask_projectile, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && count < 64)
		{
			/* (h3-camp10, the camp9 audit L-6: any player's - a co-op player's shots count as player 0's (GI-5: "the player's
			damage" is any player's). HALO_H3_GIANT_PLAYER0=1: player 0's only, as round 9) */
			if (object->object.owner_player_index == NONE ||
				(getenv("HALO_H3_GIANT_PLAYER0") && atoi(getenv("HALO_H3_GIANT_PLAYER0")) && object->object.owner_player_index != player))
				continue;
			seen[count] = iterator.index;
			kinds[count] = object->definition_index;
			positions[count][0] = object->object.position.x;
			positions[count][1] = object->object.position.y;
			positions[count][2] = object->object.position.z;
			{
				struct projectile_definition const *definition = (struct projectile_definition const *)tag_get('proj', object->definition_index);

				explosive[count] = definition->projectile.danger_radius > 0.5f;
				blasts[count] = explosive[count] ? (definition->projectile.danger_radius > 3.0f ? 3.0f : definition->projectile.danger_radius < 1.0f ? 1.0f :
					definition->projectile.danger_radius) : 0.0f;
			}
			count++;
		}
		/* (those of last tick gone now: where they ended) */
		for (k = 0; k < h3sv.shot_count; k++)
		{
			long n;
			boolean alive = FALSE;

			for (n = 0; n < count && !alive; n++)
				alive = seen[n] == h3sv.shots[k].object;
			if (alive)
				continue;
			for (i = 0; i < h3sv.vehicle_count; i++)
			{
				struct h3sv_vehicle *v = &h3sv.vehicles[i];
				long g = giant_kind(v), t;
				float scale;

				if (!v->live || v->palette < H3SV_GIANT_FIRST || v->gs.destroyed || g == NONE)
					continue;
				if (!parts)
				{
					float dx = h3sv.shots[k].position[0] - v->position[0], dy = h3sv.shots[k].position[1] - v->position[1],
						dz = h3sv.shots[k].position[2] - (v->position[2] + 4.0f);

					if (dx * dx + dy * dy < 12.0f * 12.0f && dz * dz < 8.0f * 8.0f)
					{
						v->gs.damage_total += h3sv.shots[k].explosive ? 8.0f : 1.0f;
						if (v->gs.damage_total >= wanted)
							giant_destroy(v, "round 8's box rule");
						break;
					}
					continue;
				}
				t = giant_shot_target(v, h3sv.shots[k].position, h3sv.shots[k].blast, &scale);
				if (t == NONE)
					continue;
				giant_hit(v, g, t, scale * giant_shot_damage(h3sv.shots[k].kind, h3sv.shots[k].explosive), h3sv.shots[k].explosive);
				break;
			}
		}
		h3sv.shot_count = count;
		for (k = 0; k < count; k++)
		{
			h3sv.shots[k].object = seen[k];
			h3sv.shots[k].kind = kinds[k];
			h3sv.shots[k].blast = blasts[k];
			memcpy(h3sv.shots[k].position, positions[k], sizeof(positions[k]));
			h3sv.shots[k].explosive = explosive[k];
		}
	}
	/* (h3-camp9: the rounds of a weapon whose projectile is not seen in flight - a rifle's: made and gone within the update,
	so the projectile list above never holds them (t10/t11-040: 6 minutes of battle rifle fire on the rear shield, no hit
	counted) -: each round the player's weapon spent this update is traced along his aim from his camera, 300 units, and
	where it meets something is its end) */
	/* (h3-camp10, L-6: each player's - his own last weapon and rounds, by his absolute index) */
	{
	struct data_iterator player_iterator;
	struct player_datum *shooter;
	static long last_weapons[16] = { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE };
	static short last_rounds_of[16] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };

	/* (the camp10 audit L6: the history begins again on a new map or a revert - a revert to a fuller magazine counted the
	difference as rounds fired) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long seen_generation = ~0UL, seen_reverts = ~0UL;
		unsigned long reverts = (unsigned long)game_state_port_revert_count();
		int z;

		if (seen_generation != halo_map_generation || seen_reverts != reverts)
		{
			seen_generation = halo_map_generation, seen_reverts = reverts;
			for (z = 0; z < 16; z++)
				last_weapons[z] = NONE, last_rounds_of[z] = -1;
		}
	}
	data_iterator_new(&player_iterator, player_data);
	while ((shooter = (struct player_datum *)data_iterator_next(&player_iterator)) != NULL)
	{
		long slot_of = player_iterator.absolute_index;
		long last_weapon, unit;
		short last_rounds;

		if (slot_of < 0 || slot_of >= 16 || (getenv("HALO_H3_GIANT_PLAYER0") && atoi(getenv("HALO_H3_GIANT_PLAYER0")) && player_iterator.datum_index != player))
			continue;
		last_weapon = last_weapons[slot_of], last_rounds = last_rounds_of[slot_of];
		unit = shooter->unit_index;
		{
		struct unit_datum *u = unit != NONE ? (struct unit_datum *)object_try_and_get(unit) : NULL;
		short slot = u ? u->unit.current_weapon_index : NONE;
		long weapon = u && slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT ? u->unit.weapon_object_indices[slot] : NONE;
		struct weapon_datum *w = weapon != NONE ? weapon_try_and_get(weapon) : NULL;
		short rounds = w ? w->weapon.magazines[0].rounds_loaded : -1;

		if (w && weapon == last_weapon && rounds < last_rounds && h3sv.giant_count)
		{
			struct weapon_definition const *definition = weapon_definition_get(object_get(weapon)->definition_index);
			struct weapon_trigger_definition const *trigger = definition->weapon.triggers.count > 0 ?
				TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition) : NULL;
			long projectile = trigger ? trigger->projectile.index : NONE;
			struct projectile_definition const *pd = projectile != NONE ? (struct projectile_definition const *)tag_get('proj', projectile) : NULL;

			/* (the camp9 audit M-1: not when a projectile of that kind of his is in flight this update - a needler's, a spiker's
			rounds are seen in the list above and counted where they end) */
			long seen_kind;
			boolean in_flight = FALSE;

			for (seen_kind = 0; seen_kind < h3sv.shot_count && !in_flight; seen_kind++)
				in_flight = h3sv.shots[seen_kind].kind == projectile;
			if (pd && pd->projectile.danger_radius <= 0.5f && !in_flight)
			{
				real_point3d eye;
				real_vector3d along;
				struct collision_result hit;
				long n = (long)(last_rounds - rounds) * (trigger->projectiles_per_shot > 1 ? trigger->projectiles_per_shot : 1);

				boolean met;
				real_vector3d unit_along = u->unit.aiming_vector;

				unit_get_camera_position(unit, &eye);
				along.i = u->unit.aiming_vector.i * 300.0f, along.j = u->unit.aiming_vector.j * 300.0f, along.k = u->unit.aiming_vector.k * 300.0f;
				met = collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_vehicles_bit) |
					FLAG(_collision_test_objects_bipeds_bit) | FLAG(_collision_test_objects_machines_bit), &eye, &along, unit, &hit);
				/* (h3-camp10: the line's parts first - giant_ray_target -, then where it ended, as round 9) */
				if (normalize3d(&unit_along) > 0.0f)
				{
					float hull = met ? distance3d(&eye, &hit.point) : 300.0f;

					for (i = 0; i < h3sv.vehicle_count; i++)
					{
						struct h3sv_vehicle *v = &h3sv.vehicles[i];
						long g = giant_kind(v), t;

						if (!v->live || v->palette < H3SV_GIANT_FIRST || v->gs.destroyed || g == NONE ||
							(getenv("HALO_H3_GIANT_PARTS") && !atoi(getenv("HALO_H3_GIANT_PARTS"))) ||
							(t = giant_ray_target(v, &eye, &unit_along, hull)) == NONE)
							continue;
						if (getenv("HALO_H3_GIANT_TRACE_LOG"))
							run_event("giant", "a traced round's line meets target %ld before or at the hull (%.1f on)", t, hull);
						giant_hit(v, g, t, (float)n * giant_shot_damage(projectile, FALSE), FALSE);
						met = FALSE;
						break;
					}
				}
				if (met)
				{
					float end[3];

					end[0] = hit.point.x, end[1] = hit.point.y, end[2] = hit.point.z;
					for (i = 0; i < h3sv.vehicle_count; i++)
					{
						struct h3sv_vehicle *v = &h3sv.vehicles[i];
						long g = giant_kind(v), t;

						if (!v->live || v->palette < H3SV_GIANT_FIRST || v->gs.destroyed || g == NONE ||
							(getenv("HALO_H3_GIANT_PARTS") && !atoi(getenv("HALO_H3_GIANT_PARTS"))))
							continue;
						float scale;

						if ((t = giant_shot_target(v, end, 0.0f, &scale)) == NONE)
						{
							if (getenv("HALO_H3_GIANT_TRACE_LOG") && h3s.clock % 15 == 0)
								run_event("giant", "a traced round ends at %.1f %.1f %.1f: no part (%.1f from its middle)", end[0], end[1], end[2],
									sqrtf((end[0] - v->position[0]) * (end[0] - v->position[0]) + (end[1] - v->position[1]) * (end[1] - v->position[1])));
							continue;
						}
						giant_hit(v, g, t, (float)n * giant_shot_damage(projectile, FALSE), FALSE);
						break;
					}
				}
			}
		}
		last_weapons[slot_of] = weapon, last_rounds_of[slot_of] = rounds;
		}
	}
	}
	/* (the fast harness (HALO_H3_RUN mode 1), which does not shoot: the player on a giant's back 20 s does it - an assist) */
	for (i = 0; i < h3sv.vehicle_count && !near; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];
		float dx = here.x - v->position[0], dy = here.y - v->position[1];

		near = v->live && v->palette >= H3SV_GIANT_FIRST && !v->gs.destroyed && dx * dx + dy * dy < 12.0f * 12.0f;
		if (near && h3r.mode == 1 && h3sv.boarded_since != NONE && h3s.clock - h3sv.boarded_since >= 600)
		{
			giant_destroy(&h3sv.vehicles[i], "by the fast harness: the player on its back 20 s");
			h3sv.boarded_since = NONE;
			return;
		}
	}
	if (!near || h3r.mode != 1)
		h3sv.boarded_since = NONE;
	else if (h3sv.boarded_since == NONE)
		h3sv.boarded_since = h3s.clock;
}

/* (tests: HALO_H3_TEST_DROPSHIP_LOOK=1 - every 2 s the player turned to
face the nearest dropship made, within 400 units: the shots see it fly) */
static void vehicles_look_test(void)
{
	static int on = -1;
	long i, best = NONE;
	float best_distance = 400.0f * 400.0f;
	real_point3d here;
	char command[96];

	if (on < 0)
		on = getenv("HALO_H3_TEST_DROPSHIP_LOOK") && atoi(getenv("HALO_H3_TEST_DROPSHIP_LOOK"));
	if (!on || (h3s.clock % 60) != 30 || !player_position(&here))
		return;
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];
		float d[3], distance;

		if (!v->live || !v->dropship)
			continue;
		d[0] = v->position[0] - here.x, d[1] = v->position[1] - here.y, d[2] = v->position[2] - here.z;
		distance = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
		if (distance < best_distance)
			best_distance = distance, best = i;
	}
	if (best == NONE)
		return;
	snprintf(command, sizeof(command), "point %.2f %.2f %.2f", h3sv.vehicles[best].position[0], h3sv.vehicles[best].position[1],
		h3sv.vehicles[best].position[2]);
	player_control_aim_test_command(command);
	if ((h3s.clock % 300) == 30)
		run_event("vehicle", "test: the player faces the %s at %.1f %.1f %.1f (%.0f units)%s", vehicle_short_name(h3sv.vehicles[best].palette),
			h3sv.vehicles[best].position[0], h3sv.vehicles[best].position[1], h3sv.vehicles[best].position[2], sqrtf(best_distance),
			h3sv.vehicles[best].flying ? ", flying" : "");
}

/* (object_create / object_destroy of a named object that is a vehicle) */
static void vehicle_named(long name, boolean create, char const *who)
{
	struct h3s_object const *o;
	long i;

	if (!h3sv.on || name < 0 || name >= h3s.object_count || (o = &h3s.objects[name])->type != 1 || !o->has_position ||
		o->palette < 0 || o->palette >= h3sv.palette_count)
	{
		return;
	}
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].named == name)
		{
			if (!create)
				vehicle_remove(i, who);
			return;
		}
	}
	if (create)
		vehicle_make(NONE, NONE, o->palette, (short)name, o->position, o->facing, who);
}

/* (the harness) the nearest vehicle made here the player can drive: its object, NONE */
static long vehicle_nearest_drivable(real_point3d const *here, float within)
{
	long i, best = NONE;
	float best_distance = within * within;

	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];
		real_point3d p;
		float d;

		if (!v->live || v->dropship || !vehicle_there(v) || TEST_FLAG(object_get(v->object)->object.damage_flags, _object_dead_bit))
			continue;
		object_get_origin(v->object, &p);
		d = distance_squared3d(&p, here);
		if (d < best_distance)
			best_distance = d, best = v->object;
	}
	return best;
}

/* (the harness) the player into a vehicle's driver's seat (else its first) */
static boolean player_enter_vehicle(long unit, long vehicle)
{
	struct unit_datum *u = unit_get(vehicle);
	struct unit_definition *definition = unit_definition_get(u->definition_index);
	short seat, chosen = NONE;

	for (seat = 0; seat < definition->unit.seats.count && chosen == NONE; seat++)
	{
		if (unit_seat_is_driver(vehicle, seat) && !unit_seat_filled(vehicle, seat))
			chosen = seat;
	}
	for (seat = 0; seat < definition->unit.seats.count && chosen == NONE; seat++)
	{
		if (!unit_seat_filled(vehicle, seat))
			chosen = seat;
	}
	if (chosen == NONE)
		return FALSE;
	unit_scripting_enter_vehicle(unit, vehicle, TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, chosen, struct unit_seat)->label);
	return object_get(unit)->object.parent_object_index == vehicle;
}

#endif
