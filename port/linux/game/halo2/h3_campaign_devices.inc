/* h3_campaign_devices.inc - a part of h3_campaign.c: Halo 3's machines
(doors, platforms) moved as their device positions say, and the named
objects the scripts destroy taken out of the level.

Before: device_set_position only kept the value the scripts
set; the level's machine objects - made by h3_level.c from the scenario's
Machines (0x138, 0x88 each) with their collision - stood as placed, so a
door the scripts open, or an automatic door, stayed shut in the player's
way, and object_destroy of a named object left it there.

Now (HALO_H3_DEVICES=0: as before):
- each machine placement the level places is read at the mission's start:
  its name (0x2), position (0x8), power/position groups (0x6C/0x6E), device
  flags (0x70: bit 0 initially open, bit 3 position reversed), machine flags
  (0x74: bit 0 does not operate automatically, 5 does not close
  automatically, 6 ignores the player, 7 ignores AI), and its mach tag's
  type (0x190: 0 door, 1 platform, 2 gear), automatic activation radius
  (0x18C), door open time (0x194) and position transition time (0x104)
  (Assembly's Halo3MCC mach and scnr plugins: the 360 tags are read through
  the translator in MCC's layout);
- its object in the level is found by its place (within 5 cm; a part's
  objects are found again as each part is put in);
- its position each tick: the scripts' (device_set_position, or its
  position group's device_group_set) when they set one, else, for an
  automatic door (radius > 0, operates automatically), 1 while a biped it
  does not ignore stands within the radius (closing again once none does,
  unless it does not close automatically); the position moves toward that
  at 1 / (the door's open time, else the transition time, else 1 s) a
  second; device_get_position answers the moved position;
- a door's object is moved up by its height x the position (STAND-IN for
  its open animation, which is not read: the door slides into its frame's
  top and its collision with it - the way is open at 1); a platform is not
  moved (its animation path is not read: logged once);
- object_destroy(_containing, _folder) of a named object with a placement:
  its object in the level deleted (object_create of one the level never
  placed: not made - logged).
"h3 devices: .." lines in the log; HALO_H3_DEVICE_LOG=1: each move. */

#include "game/player_control.h"

#define H3D_MAXIMUM_MACHINES 512

struct h3d_machine
{
	short name;             /* (its Object Names index, NONE) */
	short type;             /* (mach 0x190: 0 door, 1 platform, 2 gear) */
	short position_group;
	unsigned long device_flags, machine_flags;
	float place[3];
	float radius, open_time;
	float position, wanted;
	float power;            /* (device_set_power; 1 unless initially off) */
	long object;            /* (its object in the level made now, NONE) */
	float lift;             /* (its height: a door's travel up) */
	long bound_segment;
	boolean logged, moved_ever;
	float (*path)[3];       /* (a platform: its elevator node's place at each frame of its position animation, NULL none) */
	long path_frames;
	short elevator_node;
	boolean tour_open;      /* (HALO_H3_DEVICE_TOUR: held open) */
	short power_group;
	unsigned short tag_flags;   /* (mach 0x192: 0 pathfinding obstacle, 1 .. but not when open, 3 portal blocker) */
	boolean moves;              /* (a door lifted out of the way: a real door - see devices_gather) */
	boolean door_like;      /* (a platform whose node does not move - 030's vault doors: its other nodes turn -: moved as a door) */
	boolean switched;       /* (a level without scripts: a control of its position group opens it) */
	char tag[48];
	/* (its movement) */
	float travel;           /* (seconds from 0 to 1: the device's Position Transition Time 0x104; a platform without one: its position
	                           animation's frames at 30 a second; else 1 s, STAND-IN) */
	float depowered_travel; /* (Depowered Position Transition Time 0x10C; 0: an unpowered machine does not move) */
	float stay_open;        /* (Door Open Time 0x194: how long an automatic door stays open with no one near before it closes) */
	float raw_open_time, raw_transition;
	unsigned short seen_serial, seen_group_serial;
	long open_ticks;
	float move_time;        /* (this move's time: device_animate_position's, else 0 = travel) */
	boolean apply_once;     /* (after a revert or a rebind: its object set to its position once) */
	boolean held;           /* (a closing door held open: a unit under it) */
	real_vector3d center_offset;   /* (its bounding sphere's centre from its place, closed) */
	float bounding_radius;
	long held_count;
	long held_since;        /* (the clock the hold began) */
	boolean riding;         /* (the player on it this move) */
	long ride_log_at;       /* (half a second after it stops: where the player is) */
	long sticky[8];         /* (this move's riders and their height over the platform's place) */
	float sticky_dz[8];
	long sticky_count;
};

/* (Halo 3's controls - the switches and door panels the player presses -: the scenario's
Controls (0x168, 0x78 each; the device part as the machines': power group 0x6C, position group 0x6E, device flags 0x70).
As Halo's device_set_desired_position, a script's device_set_position of a control sets its position group (the door of
that group follows); as Halo's control_toggle on a touch, the player's action button within H3D_CONTROL_REACH of a powered
control toggles its group (type 0's rule: over a half -> 0, else 1; the control tag's type is not read, STAND-IN). 020's
command-centre door (cave_a_door_command) opens only by its panel 020_01_c1a: the walker stood at it 25 s and was assisted.
Each control's prompt is its tag's action string (h3_campaign_control_prompt). HALO_H3_CONTROLS=0: none, as before) */
#define H3D_MAXIMUM_CONTROLS 256
#define H3D_CONTROL_REACH 1.6f
#define H3D_CONTROL_FRONT 0.05f

static struct
{
	long count, uses, script_sets;
	struct { short name, power_group, position_group; unsigned long device_flags; float place[3]; float power; long last_use; float yaw;
		char words[96]; /* (its control tag's action string, the map's English: "Hold <action> to open the gate"; "" none) */ } c[H3D_MAXIMUM_CONTROLS];
	boolean action_was;
	long front_refused;
	/* (a level without scripts: each player's action button as last seen) */
	boolean alone_action_was[16];
} h3dk;

/* a door's opening: its position, or one less it when the placement's device flags say Position Reversed (bit 3 -
020's hangar_a_left/right_door: initially open, reversed: shut at 1) */
#define DEVICE_OPENING(m) (((m)->device_flags & 8) ? 1.0f - (m)->position : (m)->position)

static struct
{
	boolean on, log;
	long count;
	struct h3d_machine machines[H3D_MAXIMUM_MACHINES];
	long bind_clock;
	/* (play mode, HALO_H3_DEVICE_LOOK=1: a door opening near the player looked at for 4 s - for door screenshots) */
	real_point3d look_point;
	long look_until;
	boolean census_done;
	long opened, moves, destroyed, not_created, bound;
	unsigned char destroyed_done[H3S_MAXIMUM_DEVICES];
	/* (an object taken out: its kind and place, to make it again when the scripts create it anew - 020's evac elevator is
	destroyed at the start and created again for the end) */
	struct { long definition, segment; real_point3d position; real_vector3d forward, up; } taken[H3S_MAXIMUM_DEVICES];
	long remade;
	long destroyed_segment;
} h3d;

static void devices_tour(void);
static void devices_take(long name, long object_index);
static void devices_place(struct h3d_machine *m, float before);
static void devices_destroyed_update(long clock, long segment);
static void devices_remake(void);
static void devices_platform_place(struct h3d_machine const *m, float position, real_vector3d const *forward, real_vector3d const *up,
	real_point3d *at);


/* (a platform) its position animation's elevator node path: the mach's
model (0x34) -> hlmt animation (0x20) -> the jmad's animation whose name
holds "position" (0x50, 0x88 each: name, frame count 0x10), decoded with
Halo 2's codec blocks as the dropships' vignettes are; the node the mach's
Elevator Node (0x1A2) names, else the root. FALSE: none */
static boolean devices_platform_path(struct h3_cache *cache, struct h3d_machine *m, unsigned long machine)
{
	long model, graph, count = 0, node_count = 0, i, frames, f;
	unsigned long animations = 0, nodes = 0, entry;
	struct h3_cache_tag t, h, g;
	struct h2_graph_source source;
	struct h3_animation_source *opened;
	struct h2_animation_data data;
	struct h2_animation_pose *poses = NULL;
	unsigned char *sets = NULL;
	char why[128];
	short node;
	boolean ok = FALSE;

	model = h3_cache_reference(cache, machine + 0x34);
	if (model == NONE || !h3_cache_tag_get(cache, model, &h) || (graph = h3_cache_reference(cache, h.address + 0x20)) == NONE ||
		!h3_cache_tag_get(cache, graph, &g) || !g.address ||
		!h3_cache_block(cache, g.address + 0x14, 0x20, &node_count, &nodes) || node_count < 1 || node_count > H2_ANIMATION_MAXIMUM_NODES ||
		!h3_cache_block(cache, g.address + 0x50, 0x88, &count, &animations))
		return FALSE;
	(void)t;
	for (i = 0; i < count; i++)
	{
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, animations + 0x88 * (unsigned long)i));

		if (name && strstr(name, "position"))
			break;
	}
	if (i == count)
		return FALSE;
	entry = animations + 0x88 * (unsigned long)i;
	frames = (unsigned short)h3_cache_read16(cache, entry + 0x10);
	node = h3_cache_read16(cache, machine + 0x1A2);
	if (node < 0 || node >= node_count)
		node = 0;
	opened = h3_animation_source_open(cache, graph, &source, why, sizeof(why));
	if (!opened)
		return FALSE;
	if (frames < 2 || frames > 4000 || !source.animation_data(source.context, entry, &data))
		goto done;
	poses = malloc((size_t)frames * (size_t)node_count * sizeof(*poses));
	sets = calloc((size_t)node_count + 1, 1);
	m->path = malloc((size_t)frames * sizeof(*m->path));
	if (!poses || !sets || !m->path)
		goto done;
	for (i = 0; i < frames * node_count; i++)
	{
		memset(&poses[i], 0, sizeof(poses[i]));
		poses[i].rotation[3] = 1.0f;
		poses[i].scale = 1.0f;
	}
	if (!h2_animation_blocks_decode(poses, sets, (short)node_count, (short)frames, data.bytes, data.static_size, data.animated_size,
		data.static_flags, data.animated_flags))
		goto done;
	for (f = 0; f < frames; f++)
	{
		m->path[f][0] = poses[f * node_count + node].translation[0];
		m->path[f][1] = poses[f * node_count + node].translation[1];
		m->path[f][2] = poses[f * node_count + node].translation[2];
	}
	m->path_frames = frames;
	m->elevator_node = node;
	ok = TRUE;
	{
		float most = 0.0f;
		int k;

		for (f = 0; f < frames; f++)
			for (k = 0; k < 3; k++)
				most = fabsf(m->path[f][k] - m->path[0][k]) > most ? fabsf(m->path[f][k] - m->path[0][k]) : most;
		if (most < 0.01f)
		{
			m->door_like = TRUE;
			free(m->path);
			m->path = NULL;
			m->path_frames = 0;
			platform_log("h3 devices: platform %s (%s): its node does not move in its position animation: moved as a door",
				m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : "(no name)", m->tag);
			ok = FALSE;
			goto done;
		}
	}
	platform_log("h3 devices: platform %s (%s): its position animation %s, %ld frames, node %d: %.2f %.2f %.2f -> %.2f %.2f %.2f",
		m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : "(no name)", m->tag,
		h3_cache_string(cache, h3_cache_read32(cache, entry)), frames, (int)node, m->path[0][0], m->path[0][1], m->path[0][2],
		m->path[frames - 1][0], m->path[frames - 1][1], m->path[frames - 1][2]);
done:
	free(poses);
	free(sets);
	if (!ok)
	{
		free(m->path);
		m->path = NULL;
	}
	h3_animation_source_close(opened);
	return ok;
}

/* (ODST: its scenario's blocks lie higher - H3S_AT. Read there in Firefight alone, whose closets' doors must open for a
wave; ODST's campaign is left as it was) */
#define H3D_AT(h3) (h3s_odst_objects() ? H3S_AT(h3) : (unsigned long)(h3))

/* (ODST's mach tag: its device and machine fields 0x10 higher than Halo 3's - the transition time at 0x114, the automatic radius
0x19C, the type 0x1A0, the door open time 0x1A4: checked in sc120.map's glass_door_split_firefight, 1.5 wu, 3 s; read so in
Firefight alone, as H3D_AT) */
#define H3D_MACH(h3) ((unsigned long)(h3) + (h3s_odst_objects() ? 0x10UL : 0UL))

/* the machines read (objects_gather) */
static void devices_gather(struct h3_cache *cache, unsigned long scenario)
{
	long count, palette_count, i;
	unsigned long placements, palette;
	long doors = 0, platforms = 0, automatic = 0, named = 0;

	for (i = 0; i < h3d.count; i++)
		free(h3d.machines[i].path);
	memset(&h3d, 0, sizeof(h3d));
	h3d.on = !(getenv("HALO_H3_DEVICES") && !atoi(getenv("HALO_H3_DEVICES")));
	h3d.log = getenv("HALO_H3_DEVICE_LOG") && atoi(getenv("HALO_H3_DEVICE_LOG"));
	if (!h3d.on || !h3_cache_block(cache, scenario + H3D_AT(0x138), 0x88, &count, &placements) ||
		!h3_cache_block(cache, scenario + H3D_AT(0x144), 0x10, &palette_count, &palette))
		return;
	for (i = 0; i < count && h3d.count < H3D_MAXIMUM_MACHINES; i++)
	{
		unsigned char e[0x88];
		struct h3d_machine *m;
		struct h3_cache_tag t;
		short index;
		long tag;
		char const *path;

		if (!h3_cache_read(cache, placements + 0x88 * (unsigned long)i, 0x88, e))
			continue;
		index = (short)get16(e);
		if (index < 0 || index >= palette_count || (get32(e + 4) & 0x9))
			continue;
		tag = h3_cache_reference(cache, palette + 0x10 * (unsigned long)index);
		if (tag == NONE || !h3_cache_tag_get(cache, tag, &t))
			continue;
		m = &h3d.machines[h3d.count++];
		memset(m, 0, sizeof(*m));
		m->name = (short)get16(e + 2);
		m->place[0] = getf(e + 8), m->place[1] = getf(e + 12), m->place[2] = getf(e + 16);
		m->position_group = (short)get16(e + 0x6E);
		m->power_group = (short)get16(e + 0x6C);
		m->device_flags = get32(e + 0x70);
		m->machine_flags = get32(e + 0x74);
		m->type = h3_cache_read16(cache, t.address + H3D_MACH(0x190));
		m->tag_flags = (unsigned short)h3_cache_read16(cache, t.address + H3D_MACH(0x192));
		m->radius = h3_cache_readf(cache, t.address + H3D_MACH(0x18C));
		/* (Firefight: ODST's monster closet doors - h100_100_monster_closet_door, a wave's closet - have no automatic radius in
		their tag (0) yet operate automatically for AI alone (machine flags: ignores the player). How the original opens one
		for the wave inside is not read; a STAND-IN radius opens it while an AI stands within it. HALO_ODST_CLOSET_RADIUS=n
		another, 0 none) */
		if (h3s_odst_objects() && h3_survival_asked() && !(m->radius > 0.0f) && h3_cache_tag_name(cache, tag) &&
			strstr(h3_cache_tag_name(cache, tag), "monster_closet") && !(m->machine_flags & 1) && !(m->machine_flags & (1UL << 7)))
		{
			m->radius = getenv("HALO_ODST_CLOSET_RADIUS") ? (float)atof(getenv("HALO_ODST_CLOSET_RADIUS")) : 4.0f;
		}
		/* (an earlier rule took the Door Open Time - how long a door stays open, as Halo's
		machine_update closes it - for the travel, falling back on the transition time, then 1 s: 020's evac elevator got
		18 units in 0.1 s. Now the Position Transition Time is the travel; a platform without one takes its position
		animation's length) */
		m->raw_open_time = h3_cache_readf(cache, t.address + H3D_MACH(0x194));
		m->raw_transition = h3_cache_readf(cache, t.address + H3D_MACH(0x104));
		m->depowered_travel = h3_cache_readf(cache, t.address + H3D_MACH(0x10C));
		if (!(m->depowered_travel > 0.0f && m->depowered_travel < 600.0f))
			m->depowered_travel = 0.0f;
		m->stay_open = m->raw_open_time > 0.0f && m->raw_open_time < 600.0f ? m->raw_open_time : 0.0f;
		m->travel = m->raw_transition > 0.05f && m->raw_transition < 600.0f ? m->raw_transition : 0.0f;
		if (getenv("HALO_H3_DEVICE_TRAVEL") && !atoi(getenv("HALO_H3_DEVICE_TRAVEL")))
		{
			/* (the earlier rule) */
			m->travel = m->raw_open_time > 0.0f ? m->raw_open_time : m->raw_transition;
			if (!(m->travel > 0.05f) || m->travel > 30.0f)
				m->travel = 1.0f;
		}
		m->open_time = m->travel;
		m->position = m->wanted = (m->device_flags & 1) ? 1.0f : 0.0f;
		m->power = (m->device_flags & 2) ? 0.0f : 1.0f;
		m->object = NONE;
		m->bound_segment = -1;
		path = h3_cache_tag_name(cache, tag);
		snprintf(m->tag, sizeof(m->tag), "%s", path && strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path ? path : "");
		if (m->type == 1)
			devices_platform_path(cache, m, t.address);
		if (!(m->travel > 0.0f))
			m->travel = m->type == 1 && m->path && m->path_frames > 1 ? (float)m->path_frames / 30.0f : 1.0f;
		/* (a platform that would go faster than 3 world units a second - 020's evac lift: 18 units in 0.07 s by its
		transition time, its exit lift 64 units in its 20 frames' 0.67 s: neither is how Halo 3 rides them, and a rider
		set 18 units down in one tick was left in the air - takes its path's length at 3 units a second. STAND-IN: the
		real ride times are not read (not known which field holds them); HALO_H3_PLATFORM_SPEED=n another speed, 0 none) */
		if (m->type == 1 && m->path && m->path_frames > 1)
		{
			float length = 0.0f, speed = getenv("HALO_H3_PLATFORM_SPEED") ? (float)atof(getenv("HALO_H3_PLATFORM_SPEED")) : 3.0f;
			long f;

			for (f = 1; f < m->path_frames; f++)
			{
				float dx = m->path[f][0] - m->path[f - 1][0], dy = m->path[f][1] - m->path[f - 1][1], dz = m->path[f][2] - m->path[f - 1][2];

				length += sqrtf(dx * dx + dy * dy + dz * dz);
			}
			if (speed > 0.0f && length / m->travel > speed)
				m->travel = length / speed;
		}
		m->open_time = m->travel;
		if (h3d.log || m->type == 1)
			platform_log("h3 devices: %s (%s, type %d): travel %.2f s (transition time %.2f, door open time %.2f, depowered %.2f%s)",
				m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : "(no name)", m->tag, (int)m->type, m->travel,
				m->raw_transition, m->raw_open_time, m->depowered_travel, m->type == 1 && m->path && !(m->raw_transition > 0.05f) ?
				"; its animation's length" : "");
		if (h3d.log)
			platform_log("h3 devices: machine %ld %s at %.1f %.1f %.1f: device flags %lx, machine flags %lx, power group %d, position group %d, type %d, "
				"radius %.2f, tag flags %x", i, m->tag, m->place[0], m->place[1], m->place[2], m->device_flags, m->machine_flags, (int)m->power_group,
				(int)m->position_group, (int)m->type, m->radius, (unsigned)m->tag_flags);
		/* (moved out of the way: a "door" that is one - a pathfinding obstacle not when open, a portal blocker, or named a
		door/gate/shutter; Halo 3's type 0 holds lights and props that switch too (070's cov_portable_light): their
		position is kept, nothing moved) */
		m->moves = (m->type == 0 || m->door_like) && ((m->tag_flags & ((1 << 1) | (1 << 3))) || strstr(m->tag, "door") || strstr(m->tag, "gate") ||
			strstr(m->tag, "shutter") || strstr(m->tag, "blast") || m->door_like);
		doors += m->type == 0;
		platforms += m->type == 1;
		automatic += m->type == 0 && m->radius > 0.0f && !(m->machine_flags & 1);
		named += m->name >= 0;
	}
	platform_log("h3 devices: %ld machines the level places (%ld doors, %ld of them automatic; %ld platforms; %ld named)", h3d.count, doors,
		automatic, platforms, named);
	memset(&h3dk, 0, sizeof(h3dk));
	if (!(getenv("HALO_H3_CONTROLS") && !atoi(getenv("HALO_H3_CONTROLS"))) && h3_cache_block(cache, scenario + H3D_AT(0x168), 0x78, &count, &placements))
	{
		/* (the Controls palette after them, 0x10 a tag) */
		if (!h3_cache_block(cache, scenario + H3D_AT(0x174), 0x10, &palette_count, &palette))
			palette_count = 0;
		for (i = 0; i < count && h3dk.count < H3D_MAXIMUM_CONTROLS; i++)
		{
			unsigned char e[0x78];
			long k, doors_in_group = 0, tag;
			char first[64];
			struct h3_cache_tag t;

			if (!h3_cache_read(cache, placements + 0x78 * (unsigned long)i, 0x78, e) || (short)get16(e) < 0 || (get32(e + 4) & 0x9))
				continue;
			/* (its prompt: the control tag's action string - ctrl 0x198, after its type, its trigger and its call value -,
			as Halo 3's HUD shows it for the control the player may use) */
			h3dk.c[h3dk.count].words[0] = 0;
			if ((short)get16(e) < palette_count && (tag = h3_cache_reference(cache, palette + 0x10 * (unsigned long)get16(e))) != NONE &&
				h3_cache_tag_get(cache, tag, &t) && t.group_tag == 'ctrl')
			{
				unsigned long action = h3_cache_read32(cache, t.address + H3D_MACH(0x198));
				char const *text = action ? h3_cache_locale_text(cache, action, 0, 0) : NULL;

				if (text && strlen(text) < sizeof(h3dk.c[0].words))
					snprintf(h3dk.c[h3dk.count].words, sizeof(h3dk.c[0].words), "%s", text);
			}
			h3dk.c[h3dk.count].name = (short)get16(e + 2);
			h3dk.c[h3dk.count].place[0] = getf(e + 8), h3dk.c[h3dk.count].place[1] = getf(e + 12), h3dk.c[h3dk.count].place[2] = getf(e + 16);
			/* (its placement's yaw - the rotation after the position - for the front-side test) */
			h3dk.c[h3dk.count].yaw = getf(e + 0x14);
			h3dk.c[h3dk.count].power_group = (short)get16(e + 0x6C);
			h3dk.c[h3dk.count].position_group = (short)get16(e + 0x6E);
			h3dk.c[h3dk.count].device_flags = get32(e + 0x70);
			h3dk.c[h3dk.count].power = (h3dk.c[h3dk.count].device_flags & 2) ? 0.0f : 1.0f;
			h3dk.c[h3dk.count].last_use = -100000;
			first[0] = 0;
			for (k = 0; k < h3d.count; k++)
				if (h3dk.c[h3dk.count].position_group >= 0 && h3d.machines[k].position_group == h3dk.c[h3dk.count].position_group)
				{
					h3d.machines[k].switched = TRUE;
					if (!doors_in_group++)
						snprintf(first, sizeof(first), "%s", h3d.machines[k].name >= 0 && h3d.machines[k].name < h3s.object_count ?
							h3s.objects[h3d.machines[k].name].name : h3d.machines[k].tag);
				}
			if (h3d.log || doors_in_group)
				platform_log("h3 devices: control %s at %.1f %.1f %.1f yaw %.2f: power group %d, position group %d, flags %lx; machines of its group %ld (%s); prompt %s",
					h3dk.c[h3dk.count].name >= 0 && h3dk.c[h3dk.count].name < h3s.object_count ? h3s.objects[h3dk.c[h3dk.count].name].name : "(no name)",
					h3dk.c[h3dk.count].place[0], h3dk.c[h3dk.count].place[1], h3dk.c[h3dk.count].place[2], h3dk.c[h3dk.count].yaw, (int)h3dk.c[h3dk.count].power_group,
					(int)h3dk.c[h3dk.count].position_group, h3dk.c[h3dk.count].device_flags, doors_in_group, first,
					h3dk.c[h3dk.count].words[0] ? "its own" : "none");
			h3dk.count++;
		}
		platform_log("h3 devices: %ld controls the level places", h3dk.count);
	}
}

/* a control's power (its own, and its power group's when the scripts set one) */
static boolean devices_control_powered(long k)
{
	short g = h3dk.c[k].power_group;

	if (g >= 0 && g < H3S_MAXIMUM_DEVICE_GROUPS && h3s.group_known[g])
		return h3s.group_value[g] > 0.0f;
	return h3dk.c[k].power > 0.0f;
}

/* (h3_campaign.c's device step) a script's device_set_position of a named control: its position group set */
static void devices_control_set(long name, float value)
{
	long k;

	for (k = 0; k < h3dk.count; k++)
	{
		short g = h3dk.c[k].position_group;

		if (h3dk.c[k].name != name || g < 0 || g >= H3S_MAXIMUM_DEVICE_GROUPS)
			continue;
		h3s.group_value[g] = value;
		h3s.group_known[g] = TRUE;
		h3s.group_serial[g]++;
		h3s.group_immediate[g] = FALSE;
		h3dk.script_sets++;
	}
	/* (a named machine's too - in Halo a device's position is its position group's value. 010's dam: the scripts
	set dam_jail to 1 in the jail cinematic, which turns dg_cov_dam_generator on (initial 0); the player's press at
	dc_cov_dam_generator turns it off and vs_dam_jail_rescue goes on. HALO_H3_MACHINE_SETS_GROUP=0: controls only, as before) */
	if (!(HALO_ENV_TICK("HALO_H3_MACHINE_SETS_GROUP") && !atoi(HALO_ENV_TICK("HALO_H3_MACHINE_SETS_GROUP"))))
	{
		for (k = 0; k < h3d.count; k++)
		{
			short g = h3d.machines[k].position_group;

			if (h3d.machines[k].name != name || g < 0 || g >= H3S_MAXIMUM_DEVICE_GROUPS || (h3s.group_known[g] && h3s.group_value[g] == value))
				continue;
			h3s.group_value[g] = value;
			h3s.group_known[g] = TRUE;
			h3s.group_serial[g]++;
			h3s.group_immediate[g] = FALSE;
			h3dk.script_sets++;
		}
	}
}

/* the front-side test: 1 the placement's facing is the front, -1 the other way, 0 off (HALO_H3_CONTROLS_FRONT) */
static int controls_front(void)
{
	static int on = -2;

	if (on == -2)
		on = HALO_ENV_TICK("HALO_H3_CONTROLS_FRONT") ? atoi(HALO_ENV_TICK("HALO_H3_CONTROLS_FRONT")) : 1;
	return on;
}

/* which side of control k is its front: the side away from the wall it is mounted on. Rays of 0.6 units
from its place along its placement's facing and against it (any facing of the structure); the side whose ray meets the
structure first is the back. 1: the facing is the front, -1: the other way, 0: not told apart (no front test). The earlier fixed
"+facing" was wrong on 040's factory_a_middle switches (test runs on 040: the walker's front place was in the wall).
Cached per control while its BSP is in */
/* a control that rides a platform - a lift's switch on the lift (at its bottom or top): a machine that is a
platform, within 2.5 units across and 2 up or down (100's tower1_eleswitch_bottom, 0.5 from tower1_elevator) */
static boolean control_on_platform(long k)
{
	long m;

	for (m = 0; m < h3d.count; m++)
	{
		struct h3d_machine const *machine = &h3d.machines[m];
		float dx = machine->place[0] - h3dk.c[k].place[0], dy = machine->place[1] - h3dk.c[k].place[1];

		float top = machine->path && machine->path_frames > 1 ? machine->place[2] + machine->path[machine->path_frames - 1][2] - machine->path[0][2] :
			machine->place[2];

		/* (at its rest place or at its travel's end - tower1_eleswitch_top at 57.0, the lift's top) */
		if (machine->type == 1 && dx * dx + dy * dy < 2.5f * 2.5f &&
			(fabsf(machine->place[2] - h3dk.c[k].place[2]) < 2.0f || fabsf(top - h3dk.c[k].place[2]) < 2.0f))
			return TRUE;
	}
	return FALSE;
}

static int control_front_sign(long k)
{
	static signed char side[H3D_MAXIMUM_CONTROLS];
	static long side_bsp[H3D_MAXIMUM_CONTROLS];
	long bsp = h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp();
	int t;
	float hit_at[2];

	if (!controls_front() || k < 0 || k >= H3D_MAXIMUM_CONTROLS)
		return 0;
	if (side[k] != 0 && side_bsp[k] == bsp)
		return side[k] == 2 ? 0 : side[k];
	for (t = 0; t < 2; t++)
	{
		real_point3d from;
		real_vector3d ray;
		struct collision_result hit;
		float sign = t ? -1.0f : 1.0f;

		from.x = h3dk.c[k].place[0], from.y = h3dk.c[k].place[1], from.z = h3dk.c[k].place[2] + 0.05f;
		ray.i = 0.6f * sign * cosf(h3dk.c[k].yaw), ray.j = 0.6f * sign * sinf(h3dk.c[k].yaw), ray.k = 0.0f;
		/* (the structure and the level's instanced geometry - objects here -, not units) */
		hit_at[t] = collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_back_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
			FLAG(_collision_test_objects_machines_bit), &from, &ray, NONE, &hit) ? hit.t : 2.0f;
	}
	side_bsp[k] = bsp;
	side[k] = hit_at[1] + 0.15f < hit_at[0] ? 1 : hit_at[0] + 0.15f < hit_at[1] ? -1 : 2;
	run_event("device", "control %s: front side %s (a surface along its facing at %.2f, against it at %.2f; 1.20 none)", h3dk.c[k].name >= 0 &&
		h3dk.c[k].name < h3s.object_count ? h3s.objects[h3dk.c[k].name].name : "(no name)", side[k] == 1 ? "its facing" : side[k] == -1 ?
		"against its facing" : "not told apart", hit_at[0] * 0.6f, hit_at[1] * 0.6f);
	return side[k] == 2 ? 0 : side[k];
}

/* the player's action button pressed (not held) within reach of a powered control with a position group: as
Halo's control_toggle */
static void devices_controls_update(void)
{
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;
	boolean action;
	real_point3d here;
	long k, best = NONE;
	float best_d = H3D_CONTROL_REACH;

	/* (a revert sends the level's clock back; a use later than the
	clock is a use in the checkpoint's future - forgotten, or the panel stayed dead until the clock caught up) */
	for (k = 0; k < h3dk.count; k++)
	{
		if (h3dk.c[k].last_use > h3s.clock)
			h3dk.c[k].last_use = -100000;
	}
	if (!h3dk.count || !object || (object->object.type != _object_type_biped) || object->object.parent_object_index != NONE)
	{
		h3dk.action_was = FALSE;
		return;
	}
	action = (((struct unit_datum *)object)->unit.control_flags & FLAG(_unit_control_action_bit)) != 0;
	if (!action || h3dk.action_was)
	{
		h3dk.action_was = action;
		return;
	}
	h3dk.action_was = TRUE;
	object_get_origin(unit, &here);
	for (k = 0; k < h3dk.count; k++)
	{
		float dx = h3dk.c[k].place[0] - here.x, dy = h3dk.c[k].place[1] - here.y, dz = h3dk.c[k].place[2] - here.z, d = sqrtf(dx * dx + dy * dy);

		if (h3dk.c[k].position_group < 0 || h3dk.c[k].position_group >= H3S_MAXIMUM_DEVICE_GROUPS || fabsf(dz) > 2.0f || d >= best_d ||
			!devices_control_powered(k) || h3s.clock - h3dk.c[k].last_use < 30)
			continue;
		/* (the player faces the panel - within 60 degrees of his aim, flat - and sees
		it - no level geometry between his eyes and it -, so a press through a wall or behind his back does nothing.
		HALO_H3_CONTROLS_ANY_FACING=1: as before) */
		if (!(HALO_ENV_TICK("HALO_H3_CONTROLS_ANY_FACING") && atoi(HALO_ENV_TICK("HALO_H3_CONTROLS_ANY_FACING"))))
		{
			real_vector3d const *aim = &((struct unit_datum *)object)->unit.aiming_vector;
			float flat = sqrtf(aim->i * aim->i + aim->j * aim->j);
			real_point3d eye = here, panel;
			real_vector3d ray;
			struct collision_result hit;

			if (d > 0.05f && flat > 0.01f && (aim->i * dx + aim->j * dy) / (flat * d) < 0.5f)
				continue;
			/* (the player in front of the panel - on the side its placement faces, at least
			H3D_CONTROL_FRONT units out from its plane -, so a panel on the far face of a thin wall or frame is not pressed
			through it. HALO_H3_CONTROLS_FRONT=0: no such test, as before; -1: the other side counts as the front) */
			/* (not for a lift's switch on the lift - a person stands on the platform, at the switch's back or side, and
			presses it (on 100: put on tower1_elevator, every press of tower1_eleswitch_bottom refused "behind it", 0.55 out).
			HALO_H3_CONTROLS_PLATFORM_FRONT=1: the front test for those too, as before) */
			if (control_front_sign(k) && (-dx * cosf(h3dk.c[k].yaw) - dy * sinf(h3dk.c[k].yaw)) * (float)control_front_sign(k) < H3D_CONTROL_FRONT &&
				(!control_on_platform(k) || (HALO_ENV_TICK("HALO_H3_CONTROLS_PLATFORM_FRONT") && atoi(HALO_ENV_TICK("HALO_H3_CONTROLS_PLATFORM_FRONT")))))
			{
				if (h3dk.front_refused++ < 16)
					run_event("device", "a press of the control %s refused: the player at %.2f %.2f is behind it (%.2f units out along its facing)",
						h3dk.c[k].name >= 0 && h3dk.c[k].name < h3s.object_count ? h3s.objects[h3dk.c[k].name].name : "(no name)", here.x, here.y,
						-dx * cosf(h3dk.c[k].yaw) - dy * sinf(h3dk.c[k].yaw));
				continue;
			}
			eye.z += 0.6f;
			panel.x = h3dk.c[k].place[0];
			panel.y = h3dk.c[k].place[1];
			panel.z = h3dk.c[k].place[2];
			vector_from_points3d(&eye, &panel, &ray);
			/* (to just short of the panel: it sits in its wall. 0.35 units short, not 10% of the way - a test walker
			pressed 020's cave_a_door_command panel from 1.3 units for 280 s with nothing: the panel's place lies deeper in its
			wall than 0.13 units) */
			{
				float length = sqrtf(ray.i * ray.i + ray.j * ray.j + ray.k * ray.k);
				float keep = length > 0.4f ? (length - 0.35f) / length : 0.0f;

				if (HALO_ENV_TICK("HALO_H3_CONTROLS_LOS_90") && atoi(HALO_ENV_TICK("HALO_H3_CONTROLS_LOS_90")))
					keep = 0.9f;
				ray.i *= keep, ray.j *= keep, ray.k *= keep;
			}
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &eye, &ray,
				unit, &hit))
			{
				continue;
			}
		}
		best = k, best_d = d;
	}
	/* (a press that worked nothing within 2 units of controls: each one's failing test, once in 5 s - the play log) */
	if (best == NONE)
	{
		static long told = -1000;

		if (h3s.clock - told > 150 || h3s.clock < told)
		{
			real_vector3d const *aim = &((struct unit_datum *)object)->unit.aiming_vector;
			float flat = sqrtf(aim->i * aim->i + aim->j * aim->j);

			for (k = 0; k < h3dk.count; k++)
			{
				float dx = h3dk.c[k].place[0] - here.x, dy = h3dk.c[k].place[1] - here.y, dz = h3dk.c[k].place[2] - here.z;
				float d = sqrtf(dx * dx + dy * dy), facing, out;
				char const *why;
				real_point3d eye = here, panel;
				real_vector3d ray;
				struct collision_result hit;
				float length, keep;

				if (d > 2.0f || fabsf(dz) > 3.0f)
					continue;
				told = h3s.clock;
				facing = d > 0.05f && flat > 0.01f ? (aim->i * dx + aim->j * dy) / (flat * d) : 1.0f;
				out = -dx * cosf(h3dk.c[k].yaw) - dy * sinf(h3dk.c[k].yaw);
				eye.z += 0.6f;
				panel.x = h3dk.c[k].place[0], panel.y = h3dk.c[k].place[1], panel.z = h3dk.c[k].place[2];
				vector_from_points3d(&eye, &panel, &ray);
				length = sqrtf(ray.i * ray.i + ray.j * ray.j + ray.k * ray.k);
				keep = length > 0.4f ? (length - 0.35f) / length : 0.0f;
				ray.i *= keep, ray.j *= keep, ray.k *= keep;
				why = h3dk.c[k].position_group < 0 ? "no position group" : fabsf(dz) > 2.0f ? "too far up or down" : d >= H3D_CONTROL_REACH ? "out of reach" :
					!devices_control_powered(k) ? "not powered" : h3s.clock - h3dk.c[k].last_use < 30 ? "used under 1 s ago" : facing < 0.5f ? "not faced" :
					control_front_sign(k) && out * (float)control_front_sign(k) < H3D_CONTROL_FRONT ? "behind it" :
					collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &eye, &ray, unit, &hit) ?
					"the structure between" : "?";
				run_event("device", "a press near the control %s did nothing: %s (%.2f away, %.2f up, aim %.2f, %.2f out along its facing)",
					h3dk.c[k].name >= 0 && h3dk.c[k].name < h3s.object_count ? h3s.objects[h3dk.c[k].name].name : "(no name)", why, d, dz, facing, out);
			}
		}
		return;
	}
	{
		short g = h3dk.c[best].position_group, name = h3dk.c[best].name;
		/* (a group never set - its initial value, not 0: 010's generator control is on at the start, and the
		press turns it off) */
		float now = h3s.group_known[g] ? h3s.group_value[g] : group_initial_on() && h3s.group_initial_known[g] ? h3s.group_initial[g] :
			(name >= 0 && name < H3S_MAXIMUM_DEVICES && h3s.device_known[name] ? h3s.device_position[name] : 0.0f);
		float value = now > 0.5f ? 0.0f : 1.0f;

		h3s.group_value[g] = value;
		h3s.group_known[g] = TRUE;
		h3s.group_serial[g]++;
		h3s.group_immediate[g] = FALSE;
		if (name >= 0 && name < H3S_MAXIMUM_DEVICES)
		{
			h3s.device_position[name] = value;
			h3s.device_known[name] = TRUE;
			h3s.device_serial[name]++;
			h3s.device_immediate[name] = FALSE;
			h3s.device_time[name] = 0.0f;
		}
		h3dk.c[best].last_use = h3s.clock;
		h3dk.uses++;
		h3s.progress++;
		run_event("device", "the player at %.2f %.2f used the control %s (%.1f units away, %.2f out along its facing): its position group %d to %.0f",
			here.x, here.y, name >= 0 && name < h3s.object_count ? h3s.objects[name].name : "(no name)", best_d,
			(here.x - h3dk.c[best].place[0]) * cosf(h3dk.c[best].yaw) + (here.y - h3dk.c[best].place[1]) * sinf(h3dk.c[best].yaw), (int)g, value);
	}
}

/* each machine's object in the level made now: found by its place */
static void devices_bind(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long i, unbound = 0;

	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];

		if (m->object != NONE && (!object_try_and_get(m->object) || m->bound_segment != h3s.segments))
			m->object = NONE;
		unbound += m->object == NONE;
	}
	if (!unbound)
		return;
	/* (HALO_H3_DEVICE_LOG: once a minute, the nearest object to the first unbound machine - why one is not found) */
	if (h3d.log && (h3s.clock / 60) % 30 == 0)
	{
		for (i = 0; i < h3d.count && h3d.machines[i].object != NONE; i++)
			;
		if (i < h3d.count)
		{
			struct h3d_machine const *m = &h3d.machines[i];
			float best = 1.0e12f;
			long best_index = NONE;

			object_iterator_new(&iterator, _object_mask_all, 0);
			while ((object = object_iterator_next(&iterator)) != NULL)
			{
				float dx = object->object.position.x - m->place[0], dy = object->object.position.y - m->place[1], dz = object->object.position.z - m->place[2];

				if (dx * dx + dy * dy + dz * dz < best)
					best = dx * dx + dy * dy + dz * dz, best_index = iterator.index;
			}
			platform_log("h3 devices: %s (%s) at %.1f %.1f %.1f not found; the nearest object %s at %.2f units", m->name >= 0 && m->name < h3s.object_count ?
				h3s.objects[m->name].name : "(no name)", m->tag, m->place[0], m->place[1], m->place[2], best_index != NONE ?
				tag_get_name(object_get(best_index)->definition_index) : "none", sqrtf(best));
		}
	}
	object_iterator_new(&iterator, _object_mask_machine | _object_mask_scenery | _object_mask_light_fixture | _object_mask_control, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		for (i = 0; i < h3d.count; i++)
		{
			struct h3d_machine *m = &h3d.machines[i];
			float dx, dy, dz;

			if (m->object != NONE)
				continue;
			/* (found at its closed place - a part made again, or a revert's switch back, makes it there -, else,
			moved before, at its moved place less its lift) */
			dx = object->object.position.x - m->place[0];
			dy = object->object.position.y - m->place[1];
			dz = object->object.position.z - m->place[2];
			if (dx * dx + dy * dy + dz * dz > 0.05f * 0.05f && m->moves && m->moved_ever)
				dz -= m->lift * DEVICE_OPENING(m);
			if (dx * dx + dy * dy + dz * dz > 0.05f * 0.05f && m->type == 1 && m->path && m->moved_ever)
			{
				real_point3d moved;

				devices_platform_place(m, m->position, &object->object.forward, &object->object.up, &moved);
				dx = object->object.position.x - moved.x, dy = object->object.position.y - moved.y, dz = object->object.position.z - moved.z;
			}
			if (dx * dx + dy * dy + dz * dz > 0.05f * 0.05f)
				continue;
			/* (set to its position once: wherever it was found) */
			m->apply_once = TRUE;
			m->bounding_radius = object->object.bounding_sphere_radius;
			m->center_offset.i = object->object.bounding_sphere_center.x - object->object.position.x;
			m->center_offset.j = object->object.bounding_sphere_center.y - object->object.position.y;
			m->center_offset.k = object->object.bounding_sphere_center.z - object->object.position.z;
			m->object = iterator.index;
			m->bound_segment = h3s.segments;
			m->lift = 2.0f * object->object.bounding_sphere_radius;
			if (m->lift < 1.0f)
				m->lift = 1.0f;
			/* (a switch's lever - a small door-like platform -: not lifted) */
			if (m->door_like && object->object.bounding_sphere_radius < 1.0f)
				m->door_like = FALSE, m->moves = m->type == 0 && m->moves;
			if (m->lift > 12.0f)
				m->lift = 12.0f;
			h3d.bound++;
			if (h3d.log)
				platform_log("h3 devices: %s (%s, type %d) is object %lx at %.1f %.1f %.1f, lift %.1f", m->name >= 0 && m->name < h3s.object_count ?
					h3s.objects[m->name].name : "(no name)", m->tag, (int)m->type, (unsigned long)iterator.index, m->place[0], m->place[1], m->place[2],
					m->lift);
			break;
		}
	}
}

/* a biped the machine does not ignore within its radius */
static boolean devices_someone_near(struct h3d_machine const *m)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long player = local_player_get_player_index(0);
	long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
	float r2 = m->radius * m->radius, ai_r2 = r2;

	/* (Firefight: a wave's AI behind one of its doors - sc120's glass_door_split_firefight, 1.5 wu - stands farther from it
	than that, and this engine's searches will not lead it through the closed door: within H3D_ODST_AI_DOOR_REACH of it opens
	it for an AI. STAND-IN; HALO_ODST_AI_DOOR_REACH=n another, 0 the tag's) */
	if (h3s_odst_objects() && h3_survival_asked())
	{
		float reach = HALO_ENV_TICK("HALO_ODST_AI_DOOR_REACH") ? (float)atof(HALO_ENV_TICK("HALO_ODST_AI_DOOR_REACH")) : 4.0f;

		if (reach > m->radius)
			ai_r2 = reach * reach;
	}
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float dx, dy, dz;
		/* (any player's unit is a player's - a network game's other players and a dedicated server's, which has no
		local player, open a door as this machine's player does) */
		boolean is_player = iterator.index == player_unit ||
			(player_unit != NONE && object_try_and_get(player_unit) && object_get(player_unit)->object.parent_object_index == iterator.index) ||
			((struct unit_datum *)object)->unit.player_index != NONE;

		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		if (is_player ? (m->machine_flags & (1UL << 6)) != 0 : ((m->machine_flags & (1UL << 7)) != 0 || iterator.index == player_unit))
			continue;
		/* (an AI's: the player's own vehicle counted as him; to the door's centre closed) */
		dx = object->object.position.x - m->place[0] - m->center_offset.i;
		dy = object->object.position.y - m->place[1] - m->center_offset.j;
		dz = object->object.position.z - m->place[2] - m->center_offset.k;
		if (dx * dx + dy * dy + dz * dz < (is_player ? r2 : ai_r2))
			return TRUE;
	}
	return FALSE;
}


/* (a level without scripts) a machine as the level starts it: its position and power its groups' initial values, where
it has groups (the scripts never set them there); else its own flags' */
static void devices_alone_start(struct h3d_machine *m)
{
	m->position = m->wanted = (m->device_flags & 1) ? 1.0f : 0.0f;
	m->power = (m->device_flags & 2) ? 0.0f : 1.0f;
	if (m->position_group >= 0 && m->position_group < H3S_MAXIMUM_DEVICE_GROUPS && h3s.group_initial_known[m->position_group])
		m->position = m->wanted = h3s.group_initial[m->position_group];
	if (m->power_group >= 0 && m->power_group < H3S_MAXIMUM_DEVICE_GROUPS && h3s.group_initial_known[m->power_group])
		m->power = h3s.group_initial[m->power_group];
}

/* (a level without scripts, its game begun again: every machine as placed, its object found again) */
static void devices_alone_reset(void)
{
	long i;

	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];

		m->object = NONE;
		devices_alone_start(m);
		m->moved_ever = FALSE;
		m->open_ticks = 0;
		m->held = FALSE;
	}
	/* (and no switch pressed yet: every group as the level starts it) */
	memset(h3s.group_known, 0, sizeof(h3s.group_known));
	for (i = 0; i < h3dk.count; i++)
		h3dk.c[i].last_use = -100000;
	memset(h3dk.alone_action_was, 0, sizeof(h3dk.alone_action_was));
	h3d.bind_clock = h3s.clock - 60;
}

/* ---------- a level without scripts: its switches

A multiplayer level's switch is pressed by any player of the game: the action button, pressed (not held) within reach of
a powered control with a position group, under the mission's own tests (the panel faced, from its front, nothing of the
level between), toggles the group, and the machines of the group follow - Orbital's two base doors, each opened by the
switch inside its base. A control placed "can change only once" (its device flags' bit 2) is pressed once a game.

The host alone decides: it reads every player's action button as it runs that player's input, and its groups' values go
to the other machines (h3_campaign_net_group_entry: entries of the Halo 3 equipment's message, h3_equipment.c), which
set their own groups by them - so a door stands the same on every machine, and on one that joins later. A client
presses nothing by itself.

A computer player does not press buttons. STAND-IN, not from the files: one that stands within H3D_BOT_CONTROL_REACH of
such a control, on its front side with nothing between (the level, or a machine: not through the shut door), has
pressed it - the defenders who leave their base by the door open it on the way.
HALO_H3_SWITCHES=0: no switch of such a level works, as before. */

#define H3D_BOT_CONTROL_REACH 2.5f

int mpbots_player_is_bot(long player_index);
boolean network_game_distributed_client(void);

static boolean devices_alone_switches_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_SWITCHES") && !atoi(getenv("HALO_H3_SWITCHES")));
	return on != 0;
}

/* the control a player's unit would press now, NONE for none: within reach (a computer player's own reach), powered,
with a position group, not pressed in the last second (nor ever, one that changes only once), faced (a person's aim),
from its front, with nothing of the level between - the nearest such; *distance its distance */
static long devices_control_at(long unit_index, boolean bot, float *distance)
{
	struct unit_datum *unit = (struct unit_datum *)object_get(unit_index);
	long k, best = NONE;
	float best_d = bot ? H3D_BOT_CONTROL_REACH : H3D_CONTROL_REACH;
	real_point3d here;

	object_get_origin(unit_index, &here);
	for (k = 0; k < h3dk.count; k++)
	{
		float dx = h3dk.c[k].place[0] - here.x, dy = h3dk.c[k].place[1] - here.y, dz = h3dk.c[k].place[2] - here.z, d = sqrtf(dx * dx + dy * dy);
		real_vector3d const *aim = &unit->unit.aiming_vector;
		float flat = sqrtf(aim->i * aim->i + aim->j * aim->j), length, keep;
		real_point3d eye = here, panel;
		real_vector3d ray;
		struct collision_result hit;

		if (h3dk.c[k].position_group < 0 || h3dk.c[k].position_group >= H3S_MAXIMUM_DEVICE_GROUPS || fabsf(dz) > 2.0f || d >= best_d ||
			!devices_control_powered(k) || h3s.clock - h3dk.c[k].last_use < 30 ||
			((h3dk.c[k].device_flags & 4) && h3dk.c[k].last_use > -100000))
		{
			continue;
		}
		if (!bot && d > 0.05f && flat > 0.01f && (aim->i * dx + aim->j * dy) / (flat * d) < 0.5f)
			continue;
		if (control_front_sign(k) && (-dx * cosf(h3dk.c[k].yaw) - dy * sinf(h3dk.c[k].yaw)) * (float)control_front_sign(k) < H3D_CONTROL_FRONT)
			continue;
		eye.z += 0.6f;
		panel.x = h3dk.c[k].place[0], panel.y = h3dk.c[k].place[1], panel.z = h3dk.c[k].place[2];
		vector_from_points3d(&eye, &panel, &ray);
		length = sqrtf(ray.i * ray.i + ray.j * ray.j + ray.k * ray.k);
		keep = length > 0.4f ? (length - 0.35f) / length : 0.0f;
		ray.i *= keep, ray.j *= keep, ray.k *= keep;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) | (bot ?
			FLAG(_collision_test_back_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
			FLAG(_collision_test_objects_machines_bit) : 0), &eye, &ray, unit_index, &hit))
		{
			continue;
		}
		best = k, best_d = d;
	}
	*distance = best_d;
	return best;
}

static void devices_alone_controls_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	if (!h3dk.count || !devices_alone_switches_on() || network_game_distributed_client())
		return;
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)object;
		long player = unit->unit.player_index, slot, best = NONE;
		boolean bot, action, was;
		real_point3d here;
		float best_d;

		if (player == NONE || object->object.parent_object_index != NONE || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player) & (NUMBEROF(h3dk.alone_action_was) - 1);
		bot = mpbots_player_is_bot(player) != 0;
		action = (unit->unit.control_flags & FLAG(_unit_control_action_bit)) != 0;
		was = h3dk.alone_action_was[slot];
		h3dk.alone_action_was[slot] = action;
		/* (a computer player is looked at every third of a second) */
		if (bot ? (h3s.clock + slot) % 10 != 0 : (!action || was))
			continue;
		best = devices_control_at(iterator.index, bot, &best_d);
		object_get_origin(iterator.index, &here);
		if (best != NONE)
		{
			short g = h3dk.c[best].position_group;
			float now = h3s.group_known[g] ? h3s.group_value[g] : h3s.group_initial_known[g] ? h3s.group_initial[g] : 0.0f;
			float value = now > 0.5f ? 0.0f : 1.0f;

			h3s.group_value[g] = value;
			h3s.group_known[g] = TRUE;
			h3s.group_serial[g]++;
			h3s.group_immediate[g] = FALSE;
			h3dk.c[best].last_use = h3s.clock;
			h3dk.uses++;
			platform_log("h3 devices: tick %ld: %s %ld at %.2f %.2f %.2f pressed the switch at %.1f %.1f %.1f (%.1f units away): its position group %d to %.0f%s",
				(long)game_time_get(), bot ? "computer player" : "player", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player), here.x, here.y, here.z,
				h3dk.c[best].place[0], h3dk.c[best].place[1], h3dk.c[best].place[2], best_d, (int)g, value,
				(h3dk.c[best].device_flags & 4) ? " (it changes only once)" : "");
		}
	}
}

/* (mpbots.c, the host's computer players) the index'th control a computer player shut in by a door may go to and so
press: a powered control with a position group, placed "can change only once" and not pressed yet, its group shut
(under a half); FALSE past the last. The place on its front side where a player stands to press it, and the door its
group moves (the machine's index, NONE for none). */
boolean h3_campaign_bot_switch(long index, float *place, long *door)
{
	long k, i;

	if (!h3dk.count || !devices_alone_switches_on() || network_game_distributed_client())
		return FALSE;
	for (k = 0; k < h3dk.count; k++)
	{
		short g = h3dk.c[k].position_group;
		float now;

		if (g < 0 || g >= H3S_MAXIMUM_DEVICE_GROUPS || !(h3dk.c[k].device_flags & 4) || h3dk.c[k].last_use > -100000 ||
			!devices_control_powered(k))
		{
			continue;
		}
		now = h3s.group_known[g] ? h3s.group_value[g] : h3s.group_initial_known[g] ? h3s.group_initial[g] : 0.0f;
		if (now >= 0.5f || index-- > 0)
			continue;
		/* (the door its group moves: the machine the navigation knows it by) */
		*door = NONE;
		for (i = 0; i < h3d.count && *door == NONE; i++)
			if (h3d.machines[i].switched && h3d.machines[i].position_group == g)
				*door = i;
		place[0] = h3dk.c[k].place[0];
		place[1] = h3dk.c[k].place[1];
		place[2] = h3dk.c[k].place[2];
		/* (a step out on its front side, where it is pressed from) */
		if (control_front_sign(k))
		{
			place[0] += cosf(h3dk.c[k].yaw) * (float)control_front_sign(k) * 0.8f;
			place[1] += sinf(h3dk.c[k].yaw) * (float)control_front_sign(k) * 0.8f;
		}
		return TRUE;
	}
	return FALSE;
}

/* (h2_hud.c, a person's HUD) the prompt of the control a player's unit would press now - its control tag's own action
string, in the map's English, with Halo 3's button token in it ("Hold <action> to open the gate") -; FALSE: none in
reach, or the control has no words */
boolean h3_campaign_control_prompt(long unit_index, char *out, long size)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);
	float distance;
	long k;

	if (size > 0)
		out[0] = 0;
	if (!unit || !h3d.on || !h3dk.count || !h3_level_direct_loaded() || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		return FALSE;
	}
	k = devices_control_at(unit_index, FALSE, &distance);
	if (k == NONE || !h3dk.c[k].words[0])
		return FALSE;
	snprintf(out, (size_t)size, "%s", h3dk.c[k].words);
	return TRUE;
}

/* (the network, h3_equipment.c) the host's word on device group 'which' of a level without scripts, as an entry of the
equipment's message (44 bytes; kind 4: byte 1 the group, byte 2's bit 0 whether a switch has set it this game, its
value a little-endian float at 8); FALSE: the level has no such group to tell of */
boolean h3_campaign_net_group_entry(int which, unsigned char *entry)
{
	unsigned long bits;
	long k;

	if (!h3s.devices_alone || !devices_alone_switches_on() || which < 0 || which >= H3S_MAXIMUM_DEVICE_GROUPS || which > 255)
		return FALSE;
	for (k = 0; k < h3dk.count && h3dk.c[k].position_group != which; k++)
		;
	if (k == h3dk.count)
		return FALSE;
	memset(entry, 0, 44);
	entry[0] = 4;
	entry[1] = (unsigned char)which;
	entry[2] = h3s.group_known[which] ? 1 : 0;
	memcpy(&bits, &h3s.group_value[which], 4);
	entry[8] = (unsigned char)bits, entry[9] = (unsigned char)(bits >> 8), entry[10] = (unsigned char)(bits >> 16), entry[11] = (unsigned char)(bits >> 24);
	return TRUE;
}

/* (a client) the host's word on a device group: this machine's group set by it, and its machines follow */
void h3_campaign_net_group_told(unsigned char const *entry)
{
	unsigned long bits = (unsigned long)entry[8] | ((unsigned long)entry[9] << 8) | ((unsigned long)entry[10] << 16) | ((unsigned long)entry[11] << 24);
	long g = entry[1], i;
	float value;

	if (!h3s.devices_alone || !devices_alone_switches_on() || entry[0] != 4 || g >= H3S_MAXIMUM_DEVICE_GROUPS)
		return;
	memcpy(&value, &bits, 4);
	if (!(value >= 0.0f && value <= 1.0f))
		return;
	if (entry[2] & 1)
	{
		if (h3s.group_known[g] && h3s.group_value[g] == value)
			return;
		h3s.group_value[g] = value;
		h3s.group_known[g] = TRUE;
		h3s.group_serial[g]++;
		h3s.group_immediate[g] = FALSE;
		platform_log("h3 devices: tick %ld: the host's word: position group %ld is at %.0f", (long)game_time_get(), g, value);
	}
	else if (h3s.group_known[g])
	{
		/* (the host's game began again: the group, and its machines, as the level starts them) */
		h3s.group_known[g] = FALSE;
		for (i = 0; i < h3d.count; i++)
		{
			if (h3d.machines[i].position_group == g)
			{
				float at = h3d.machines[i].position;

				devices_alone_start(&h3d.machines[i]);
				h3d.machines[i].position = at;
			}
		}
		platform_log("h3 devices: tick %ld: the host's word: position group %ld is as the level starts it", (long)game_time_get(), g);
	}
}

/* a living unit (biped or vehicle) in a door's way: within its bounding sphere at its closed place */
static boolean devices_unit_under(struct h3d_machine const *m)
{
	struct object_iterator iterator;
	struct object_datum *object;
	real_point3d centre;

	if (HALO_ENV_TICK("HALO_H3_DEVICE_HOLD") && !atoi(HALO_ENV_TICK("HALO_H3_DEVICE_HOLD")))
		return FALSE;
	centre.x = m->place[0] + m->center_offset.i;
	centre.y = m->place[1] + m->center_offset.j;
	centre.z = m->place[2] + m->center_offset.k;
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float reach = m->bounding_radius + 0.5f * object->object.bounding_sphere_radius;

		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.parent_object_index != NONE)
			continue;
		if (distance_squared3d(&object->object.bounding_sphere_center, &centre) < reach * reach)
			return TRUE;
	}
	return FALSE;
}

/* (once a mission) every named object a script's device_* or object
create/destroy call names: the devices table ("h3 devices: uses")*/
static void devices_census(void)
{
	enum { MOST = 160 };
	struct use { short name; short count; char functions[120]; } *uses = calloc(MOST, sizeof(struct use));
	long count = 0, i, k;

	if (!uses)
		return;
	for (i = 0; i < h3s.expression_count; i++)
	{
		unsigned char const *e = h3s.expressions + H3S_EXPRESSION_SIZE * i;
		unsigned char const *head, *first;
		unsigned long argument;
		char const *text;
		long name;

		if (get16(e) == 0 || !expression_is_group(e) || !(head = expression_at(get32(e + 0x10))))
			continue;
		text = expression_text(head);
		if (strncmp(text, "device_", 7) && strncmp(text, "object_destroy", 14) && strncmp(text, "object_create", 13))
			continue;
		group_function(e, &argument);
		first = expression_at(argument);
		name = expression_index(first);
		if (name < 0 || name >= h3s.object_count || strstr(text, "group"))
			continue;
		for (k = 0; k < count && uses[k].name != name; k++)
			;
		if (k == count)
		{
			if (count >= MOST)
				continue;
			uses[k].name = (short)name;
			count++;
		}
		uses[k].count++;
		if (!strstr(uses[k].functions, text) && strlen(uses[k].functions) + strlen(text) + 2 < sizeof(uses[k].functions))
		{
			strcat(uses[k].functions, " ");
			strcat(uses[k].functions, text);
		}
	}
	for (k = 0; k < count; k++)
	{
		struct h3s_object const *o = &h3s.objects[uses[k].name];
		struct h3d_machine const *m = NULL;

		for (i = 0; i < h3d.count && !m; i++)
			if (h3d.machines[i].name == uses[k].name)
				m = &h3d.machines[i];
		platform_log("h3 devices: uses %s (object type %d%s%s, at %.1f %.1f %.1f; %s; machine %s type %d radius %.1f open %.1f s flags %lx/%lx): %d calls:%s",
			o->name, (int)o->type, o->placed ? ", placed by the level" : ", not placed", o->has_position ? "" : ", no placement", o->position[0],
			o->position[1], o->position[2], o->type == 7 ? "machine" : o->type == 8 ? "control" : o->type == 6 ? "scenery" : "other",
			m ? m->tag : "-", m ? (int)m->type : -1, m ? m->radius : 0.0f, m ? m->open_time : 0.0f, m ? m->device_flags : 0UL,
			m ? m->machine_flags : 0UL, (int)uses[k].count, uses[k].functions);
	}
	free(uses);
}


/* a platform's place at a position: its placement plus its elevator node's
way from the animation's first frame, turned by the object's own axes */
static void devices_platform_place(struct h3d_machine const *m, float position, real_vector3d const *forward, real_vector3d const *up,
	real_point3d *at)
{
	float frame = position * (float)(m->path_frames - 1), d[3];
	long f0 = (long)frame, f1 = f0 + 1 < m->path_frames ? f0 + 1 : f0;
	float u = frame - (float)f0;
	real_vector3d left;
	int k;

	for (k = 0; k < 3; k++)
		d[k] = m->path[f0][k] + u * (m->path[f1][k] - m->path[f0][k]) - m->path[0][k];
	cross_product3d(up, forward, &left);
	at->x = m->place[0] + d[0] * forward->i + d[1] * left.i + d[2] * up->i;
	at->y = m->place[1] + d[0] * forward->j + d[1] * left.j + d[2] * up->j;
	at->z = m->place[2] + d[0] * forward->k + d[1] * left.k + d[2] * up->k;
}

/* whether a machine of the level made now is bound to the object name */
static boolean devices_bound(long name)
{
	long i;

	for (i = 0; i < h3d.count; i++)
		if (h3d.machines[i].name == name && h3d.machines[i].object != NONE)
			return TRUE;
	return FALSE;
}

/* the platform the player rides now: one moving whose riders of this move hold him, or whose object is the
ground under his feet (a ray down 1.2 units); NULL none. The part switch waits while he rides one - 100's citadel lift
carried him 5 units, then the shaft took him into BSP 4's clusters, the switch let BSP 3's part (and its lift) go and he
stood on BSP 4's seam floor for the rest of a test run on 100) */
static struct h3d_machine const *devices_player_platform(void)
{
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct collision_result collision;
	real_point3d start;
	real_vector3d down = { 0.0f, 0.0f, -2.0f };
	long i, n, under = NONE;

	if (HALO_ENV_TICK("HALO_H3_RIDE_LOG"))
		platform_log("h3 devices: ride check at clock %ld: %ld machines", h3s.clock, h3d.count);
	if (unit == NONE || !object_try_and_get(unit) || object_get(unit)->object.parent_object_index != NONE)
		return NULL;
	start = object_get(unit)->object.position;
	start.z += 0.8f;
	if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_front_facing_surfaces_bit), &start, &down, unit, &collision) && collision.type == _collision_result_object)
		under = collision.object_index;
	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine const *m = &h3d.machines[i];

		if (HALO_ENV_TICK("HALO_H3_RIDE_LOG") && m->type == 1)
			platform_log("h3 devices: ride check: under %08lx (%d), platform %s object %08lx position %.2f wanted %.2f riders %ld, the player %08lx at z %.2f",
				(unsigned long)under, (int)collision.type, m->tag, (unsigned long)m->object, m->position, m->wanted, (long)m->sticky_count,
				(unsigned long)unit, start.z - 0.3f);

		if (m->type != 1 || m->object == NONE)
			continue;
		if (m->object == under)
			return m;
		for (n = 0; n < m->sticky_count && m->position != m->wanted; n++)
			if (m->sticky[n] == unit)
				return m;
	}
	return NULL;
}

/* a platform moved, and the units standing on it carried with it (a unit
whose ground, a ray down 1 unit, is the platform) */
static void devices_platform_move(struct h3d_machine *m, float before)
{
	struct object_datum *object = object_get(m->object);
	real_vector3d forward = object->object.forward, up = object->object.up;
	real_point3d from, to;
	real_vector3d delta;
	struct object_iterator iterator;
	struct object_datum *other;
	long riders[16], rider_count = 0, k;
	float rider_dz[16];

	devices_platform_place(m, before, &forward, &up, &from);
	devices_platform_place(m, m->position, &forward, &up, &to);
	if (HALO_ENV_TICK("HALO_H3_RIDE_LOG"))
		platform_log("h3 devices: platform %s %08lx moves %.3f -> %.3f: z %.2f -> %.2f, its object at %.2f %.2f %.2f radius %.1f", m->tag,
			(unsigned long)m->object, before, m->position, from.z, to.z, object->object.position.x, object->object.position.y,
			object->object.position.z, object->object.bounding_sphere_radius);
	delta.i = to.x - from.x, delta.j = to.y - from.y, delta.k = to.z - from.z;
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((other = object_iterator_next(&iterator)) != NULL && rider_count < 16)
	{
		struct collision_result collision;
		real_point3d start = other->object.position;
		real_vector3d down = { 0.0f, 0.0f, -2.0f };
		float dx = other->object.position.x - object->object.position.x, dy = other->object.position.y - object->object.position.y;

		if (other->object.parent_object_index != NONE || dx * dx + dy * dy > (object->object.bounding_sphere_radius + 1.0f) *
			(object->object.bounding_sphere_radius + 1.0f))
			continue;
		/* (the level's machines are made as scenery objects here - the machines bit alone never met one, so no
		platform ever carried anyone by this test; 020's evac lift by its rider list) */
		/* (from 0.8 over his origin, 2 down - the citadel lift's floor rose into him faster than he stood on it: its
		top 0.4 over his origin, the ray from 0.3 missed it, he was never its rider and the switch let it go) */
		start.z += 0.8f;
		/* (a rider of this move stays one while it stays at its height over the platform - 020's evac lift
		lost the player half way down, its path's speed rising past the ray's reach; HALO_H3_PLATFORM_STICKY=0: not) */
		{
			long n;

			for (n = 0; n < m->sticky_count && m->sticky[n] != iterator.index; n++)
				;
			if (n < m->sticky_count && fabsf(other->object.position.z - (from.z + m->sticky_dz[n])) < 6.0f)
			{
				rider_dz[rider_count] = m->sticky_dz[n];
				riders[rider_count++] = iterator.index;
				continue;
			}
		}
		{
			boolean hit = collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_scenery_bit) |
				FLAG(_collision_test_front_facing_surfaces_bit), &start, &down, iterator.index, &collision);

			if (HALO_ENV_TICK("HALO_H3_RIDE_LOG"))
				platform_log("h3 devices: rider test: platform %s %08lx at z %.2f, unit %08lx at %.2f %.2f %.2f: %s %d %08lx at z %.2f", m->tag,
					(unsigned long)m->object, from.z, (unsigned long)iterator.index, other->object.position.x, other->object.position.y,
					other->object.position.z, hit ? "hit" : "no hit", (int)collision.type, (unsigned long)(hit ? collision.object_index : NONE),
					hit ? collision.point.z : 0.0f);
		}
		if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_scenery_bit) |
			FLAG(_collision_test_front_facing_surfaces_bit), &start, &down, iterator.index, &collision) &&
			collision.type == _collision_result_object && collision.object_index == m->object)
		{
			/* (on its floor, not sunk in it) */
			rider_dz[rider_count] = (other->object.position.z > collision.point.z + 0.02f ? other->object.position.z : collision.point.z + 0.02f) - from.z;
			if (m->sticky_count < (long)NUMBEROF(m->sticky) && !(HALO_ENV_TICK("HALO_H3_PLATFORM_STICKY") && !atoi(HALO_ENV_TICK("HALO_H3_PLATFORM_STICKY"))))
			{
				m->sticky_dz[m->sticky_count] = rider_dz[rider_count];
				m->sticky[m->sticky_count++] = iterator.index;
			}
			riders[rider_count++] = iterator.index;
		}
	}
	object_set_position(m->object, &to, &forward, &up);
	m->moved_ever = TRUE;
	for (k = 0; k < rider_count; k++)
	{
		struct object_datum *rider = object_get(riders[k]);
		real_point3d p = rider->object.position;

		p.x += delta.i, p.y += delta.j, p.z = to.z + rider_dz[k];
		object_set_position(riders[k], &p, NULL, NULL);
		rider->object.translational_velocity.k = 0.0f;
	}
	if (m->position == m->wanted)
		m->sticky_count = 0;
	if (h3d.log && rider_count)
		platform_log("h3 devices: platform %s at %.2f carries %ld units by %.2f %.2f %.2f (its place z %.2f, the first rider at z %.2f, set to %.2f)", m->tag,
			m->position, rider_count, delta.i, delta.j, delta.k, to.z, object_get(riders[0])->object.position.z, to.z + rider_dz[0]);
	else if (h3d.log && m->sticky_count)
		platform_log("h3 devices: platform %s at %.2f carries none; its rider of this move at z %.2f, wanted %.2f", m->tag, m->position,
			object_try_and_get(m->sticky[0]) ? object_get(m->sticky[0])->object.position.z : -999.0f, from.z + m->sticky_dz[0]);
	/* (the player's ride logged - its start, and where he is when the platform stops) */
	{
		long player = local_player_get_player_index(0);
		long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
		boolean player_on = FALSE;

		for (k = 0; k < rider_count; k++)
			player_on |= riders[k] == player_unit;
		if (player_on && !m->riding)
			run_event("device", "%s (%s, platform) carries %ld units with the player, from %.2f toward %.2f", m->name >= 0 && m->name < h3s.object_count ?
				h3s.objects[m->name].name : "a machine", m->tag, rider_count, before, m->wanted);
		m->riding |= player_on;
		if (m->riding && m->position == m->wanted && !m->ride_log_at)
			m->ride_log_at = h3s.clock + 15;

	}
}

/* (a test: HALO_H3_TEST_DEVICE="NAME SECONDS VALUE [create|immediate], ..") a named device's position set
by hand at that clock second as a script's device_set_position would (create: the object created first, as object_create_anew)
- an elevator ridden in a test */
static void devices_test_commands(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_TEST_DEVICE");
	char const *at = setting;

	if (!setting || h3s.clock % 30)
		return;
	while (at && *at)
	{
		char name[64], how[16];
		float seconds = 0.0f, value = 0.0f;
		int n;
		long i;

		how[0] = 0;
		n = sscanf(at, " %63s %f %f %15[a-z]", name, &seconds, &value, how);
		at = strchr(at, ',');
		if (at)
			at++;
		if (n < 3 || (long)(seconds * 30.0f + 0.5f) != h3s.clock)
			continue;
		for (i = 0; i < h3s.object_count && strcmp(h3s.objects[i].name, name); i++)
			;
		if (i == h3s.object_count || i >= H3S_MAXIMUM_DEVICES)
		{
			run_event("test", "device %s: no such named object", name);
			continue;
		}
		if (!strcmp(how, "create"))
			h3s.object_state[i] = H3S_OBJECT_CREATED;
		h3s.device_position[i] = value;
		h3s.device_known[i] = TRUE;
		h3s.device_serial[i]++;
		h3s.device_immediate[i] = !strcmp(how, "immediate");
		h3s.device_time[i] = 0.0f;
		run_event("test", "device %s set to %.2f%s", name, value, how[0] ? how : "");
	}
}

/* (each tick) the machines moved; the destroyed named objects taken out */
static void devices_update(void)
{
	long i;

	if (!h3d.census_done && h3s.started)
	{
		h3d.census_done = TRUE;
		devices_census();
	}
	if (!h3d.on || !h3d.count)
		return;
	/* (a level without scripts is a multiplayer level: any player's press counts, and the host's alone) */
	if (h3s.devices_alone)
	{
		devices_alone_controls_update();
#if HALO_AI_NAV
		/* (a door a switch opens: the path searches' way through it is closed while it is shut - once a second) */
		for (i = 0; i < h3d.count && h3s.clock % 30 == 0; i++)
		{
			void ai_nav_door_set(long door, long object_index, boolean shut);

			if (h3d.machines[i].switched && h3d.machines[i].object != NONE && devices_alone_switches_on())
				ai_nav_door_set(i, h3d.machines[i].object, h3d.machines[i].position < 0.5f);
		}
#endif
	}
	else
		devices_controls_update();
	devices_test_commands();
	if (h3s.clock - h3d.bind_clock >= 60 || h3s.clock < h3d.bind_clock)
	{
		h3d.bind_clock = h3s.clock;
		devices_bind();
	}
	devices_tour();
	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];
		float before = m->position, step;
		boolean scripted = FALSE, jump = FALSE, automatic;
		static int round1 = -1;

		/* (HALO_H3_DEVICE_EVENTS=0: the earlier rule - a position the scripts set held for good, automatic operation off) */
		if (round1 < 0)
			round1 = getenv("HALO_H3_DEVICE_EVENTS") && !atoi(getenv("HALO_H3_DEVICE_EVENTS"));
		/* (its power group's power, device_group_set on it: an unnamed door of Floodgate or The Storm is powered so) */
		if (m->power_group >= 0 && m->power_group < H3S_MAXIMUM_DEVICE_GROUPS && h3s.group_known[m->power_group])
			m->power = h3s.group_value[m->power_group];
		automatic = m->type == 0 && m->radius > 0.0f && !(m->machine_flags & 1) && m->power > 0.0f;
		/* (the scripts' device_set_position (or its position group's device_group_set) taken once,
		as Halo's device_set_desired_position: the door's automatic operation goes on after it - an automatic door the
		scripts opened closes again when no one is near for its open time, as machine_update does -, unless the scripts
		turn it off (device_operates_automatically_set). _immediate jumps there) */
		if (m->tour_open)
			m->wanted = 1.0f, scripted = TRUE;
		else if (round1 && m->name >= 0 && m->name < H3S_MAXIMUM_DEVICES && h3s.device_known[m->name])
			m->wanted = h3s.device_position[m->name], scripted = TRUE, automatic = FALSE;
		else if (round1 && m->position_group >= 0 && m->position_group < H3S_MAXIMUM_DEVICE_GROUPS && h3s.group_known[m->position_group])
			m->wanted = h3s.group_value[m->position_group], scripted = TRUE, automatic = FALSE;
		else if (!round1 && m->name >= 0 && m->name < H3S_MAXIMUM_DEVICES && h3s.device_serial[m->name] != m->seen_serial)
		{
			m->seen_serial = h3s.device_serial[m->name];
			m->wanted = h3s.device_position[m->name];
			m->move_time = h3s.device_time[m->name];
			jump = h3s.device_immediate[m->name];
			scripted = TRUE;
		}
		else if (!round1 && m->position_group >= 0 && m->position_group < H3S_MAXIMUM_DEVICE_GROUPS &&
			h3s.group_serial[m->position_group] != m->seen_group_serial)
		{
			m->seen_group_serial = h3s.group_serial[m->position_group];
			m->wanted = h3s.group_value[m->position_group];
			m->move_time = 0.0f;
			jump = h3s.group_immediate[m->position_group];
			scripted = TRUE;
		}
		/* (machine_update's: someone near opens it, every 10 ticks; open, with no one near for its open time, it closes
		unless it does not close automatically) */
		if (automatic && !m->tour_open && (h3s.clock % 10) == (i % 10) && devices_someone_near(m))
		{
			if (m->wanted < 1.0f)
				m->move_time = 0.0f;
			m->wanted = 1.0f;
			m->open_ticks = -3;
		}
		if (m->type == 0 && m->position >= 1.0f && !round1)
		{
			m->open_ticks++;
			if (automatic && !m->tour_open && m->open_ticks > (m->stay_open * 30.0f > 20.0f ? (long)(m->stay_open * 30.0f) : 20L) && !(m->machine_flags & (1UL << 5)) && m->wanted >= 1.0f)
			{
				m->wanted = 0.0f;
				m->move_time = 0.0f;
			}
		}
		else if (m->type == 0)
			m->open_ticks = 0;
		if (m->wanted < 0.0f)
			m->wanted = 0.0f;
		if (m->wanted > 1.0f)
			m->wanted = 1.0f;
		/* (a door closing onto a unit is held where it is - and an automatic one opened again -: Halo's doors do not shut on
		what stands in them; the earlier rule set the door down on it. HALO_H3_DEVICE_HOLD=0: not) */
		/* (a scripted door is held 10 s at most - a living unit anywhere in its bounding sphere held
		it for good, and a script waiting on its position hung. HALO_H3_DEVICE_HOLD_LIMIT=0: no limit) */
		if (m->moves && m->wanted < m->position && m->object != NONE && m->held && !automatic && h3s.clock - m->held_since > 300 &&
			!(HALO_ENV_TICK("HALO_H3_DEVICE_HOLD_LIMIT") && !atoi(HALO_ENV_TICK("HALO_H3_DEVICE_HOLD_LIMIT"))))
		{
			if (m->held != 2)
				run_event("device", "%s (%s) held 10 s by a unit under it: closes (time limit)", m->name >= 0 && m->name < h3s.object_count ?
					h3s.objects[m->name].name : "a machine", m->tag);
			m->held = 2;
		}
		else if (m->moves && m->wanted < m->position && m->object != NONE && devices_unit_under(m))
		{
			if (!m->held)
			{
				m->held = TRUE;
				m->held_since = h3s.clock;
				m->held_count++;
				run_event("device", "%s (%s) closing onto a unit: held at %.2f%s", m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name :
					"a machine", m->tag, m->position, automatic ? " (opened again)" : "");
			}
			if (automatic)
				m->wanted = 1.0f, m->open_ticks = -3;
			else
				continue;
		}
		else
			m->held = FALSE;
		/* (unpowered: it moves at its depowered transition time, none - it stays - when it has none; HALO_H3_DEVICE_POWER=0:
		power ignored, as before) */
		step = 1.0f / (30.0f * (m->move_time > 0.0f ? m->move_time : m->travel));
		if (m->power <= 0.0f && !(HALO_ENV_TICK("HALO_H3_DEVICE_POWER") && !atoi(HALO_ENV_TICK("HALO_H3_DEVICE_POWER"))) && !m->tour_open)
			step = m->depowered_travel > 0.0f ? 1.0f / (30.0f * m->depowered_travel) : 0.0f;
		if (jump)
			m->position = m->wanted;
		else if (m->position < m->wanted)
			m->position = m->position + step > m->wanted ? m->wanted : m->position + step;
		else if (m->position > m->wanted)
			m->position = m->position - step < m->wanted ? m->wanted : m->position - step;
		if (step == 0.0f && m->position != m->wanted && scripted)
			run_event("device", "%s (%s) asked to %.2f while unpowered: it stays at %.2f (no depowered transition time)", m->name >= 0 &&
				m->name < h3s.object_count ? h3s.objects[m->name].name : "a machine", m->tag, m->wanted, m->position);
		if (m->position != before)
		{
			h3d.moves++;
			if (before == 0.0f)
			{
				h3d.opened++;
				real_point3d here;
				float near = 1.0e9f;

				if (player_position(&here))
					near = sqrtf((here.x - m->place[0]) * (here.x - m->place[0]) + (here.y - m->place[1]) * (here.y - m->place[1]) +
						(here.z - m->place[2]) * (here.z - m->place[2]));
				if (near < 12.0f && m->object != NONE && object_try_and_get(m->object) && HALO_ENV_TICK("HALO_H3_DEVICE_LOOK") && atoi(HALO_ENV_TICK("HALO_H3_DEVICE_LOOK")))
				{
					h3d.look_point = object_get(m->object)->object.bounding_sphere_center;
					h3d.look_until = h3s.clock + 120;
				}
				run_event("device", "%s (%s, %s) opens toward %.2f (%s%s, %.1f s)%s%.1f%s", m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name :
					"a machine", m->tag, m->moves ? (m->type == 0 ? "door" : "door-like platform") : m->type == 0 ? "door type, not moved" :
					m->type == 1 ? "platform" : "gear", m->wanted,
					scripted ? "the scripts" : "someone near", jump ? ", at once" : "", jump ? 0.0f : m->move_time > 0.0f ? m->move_time : m->travel,
					near < 12.0f ? ", near the player (" : ", the player ", near < 1.0e8f ? near : -1.0f,
					near < 12.0f ? " units)" : " units away");
			}
		}
		if (m->ride_log_at && h3s.clock >= m->ride_log_at)
		{
			long player = local_player_get_player_index(0);
			long player_unit = player != NONE ? player_get(player)->unit_index : NONE;

			if (player_unit != NONE && object_try_and_get(player_unit))
			{
				struct object_datum *p = object_get(player_unit);
				struct collision_result hit;
				boolean ground = floor_probe(&p->object.position, 1.0f, TRUE, FALSE, &hit);

				run_event("device", "%s (%s, platform) stopped at %.2f half a second ago: the player at %.1f %.1f %.1f, %s", m->name >= 0 &&
					m->name < h3s.object_count ? h3s.objects[m->name].name : "a machine", m->tag, m->position, p->object.position.x,
					p->object.position.y, p->object.position.z, ground ? (hit.type == _collision_result_object && hit.object_index == m->object ?
					"standing on it" : "standing") : "nothing under him");
			}
			m->riding = FALSE;
			m->ride_log_at = 0;
		}
		devices_place(m, before);
	}
	devices_destroyed_update(h3s.clock, h3s.segments);
}

/* a machine's object put where its position says: a door lifted by it, a platform along its path (before: its position
the last time) */
static void devices_place(struct h3d_machine *m, float before)
{
	if (m->object == NONE || !object_try_and_get(m->object))
		return;
	if (m->moves && (m->position != before || !m->moved_ever || m->apply_once) && (DEVICE_OPENING(m) > 0.0f || m->moved_ever || m->apply_once))
	{
		real_point3d at;
		real_vector3d forward, up;
		struct object_datum *object = object_get(m->object);

		at.x = m->place[0], at.y = m->place[1], at.z = m->place[2] + m->lift * DEVICE_OPENING(m);
		forward = object->object.forward;
		up = object->object.up;
		object_set_position(m->object, &at, &forward, &up);
		m->moved_ever = TRUE;
	}
	else if (m->type == 1 && m->path && (m->position != before || !m->moved_ever || m->apply_once) && (m->position > 0.0f || m->moved_ever || m->apply_once))
		devices_platform_move(m, m->apply_once ? m->position : before);
	else if (m->type == 1 && !m->path && m->position != before && !m->logged)
	{
		m->logged = TRUE;
		run_event("device", "%s (%s, platform) asked to move to %.2f: not moved here (its animation path is not read)",
			m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : "a machine", m->tag, m->wanted);
	}
	m->apply_once = FALSE;
}

/* (each tick: clock the mission's, or a co-op joiner's game time; segment the level's part or make, counted) named
objects the scripts destroyed: their objects in the level deleted */
static void devices_destroyed_update(long clock, long segment)
{
	long i;

	/* (named objects the scripts destroyed: their objects in the level deleted) */
	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];

		if (m->name >= 0 && m->name < h3s.object_count && h3s.object_state[m->name] == H3S_OBJECT_DESTROYED && m->object != NONE &&
			object_try_and_get(m->object))
		{
			run_event("device", "%s (%s) destroyed by the scripts: taken out of the level", h3s.objects[m->name].name, m->tag);
			devices_take(m->name, m->object);
			m->object = NONE;
			/* (made again in its closed place) */
			if (m->name < H3S_MAXIMUM_DEVICES)
				h3d.taken[m->name].position.x = m->place[0], h3d.taken[m->name].position.y = m->place[1], h3d.taken[m->name].position.z = m->place[2];
			m->position = m->wanted = (m->device_flags & 1) ? 1.0f : 0.0f;
			m->moved_ever = FALSE;
		}
	}
	/* (the other named objects the level places - scenery, crates, controls,
	light fixtures: a fence or shield the scripts destroy to open the way
	(Outskirts' exit fence01/02, crash_shield) -: found by their place, once
	a second, and deleted; again in each part the level makes) */
	if (clock % 30 == 15)
	{
		devices_remake();
		if (h3d.destroyed_segment != segment)
		{
			memset(h3d.destroyed_done, 0, sizeof(h3d.destroyed_done));
			h3d.destroyed_segment = segment;
		}
		for (i = 0; i < h3s.object_count && i < H3S_MAXIMUM_DEVICES; i++)
		{
			struct h3s_object const *o = &h3s.objects[i];
			struct object_iterator iterator;
			struct object_datum *object;

			if (h3d.destroyed_done[i] || h3s.object_state[i] != H3S_OBJECT_DESTROYED || !o->placed || !o->has_position ||
				(o->type != 6 && o->type != 8 && o->type != 9 && o->type != 10 && o->type != 13))
				continue;
			h3d.destroyed_done[i] = TRUE;
			object_iterator_new(&iterator, _object_mask_scenery | _object_mask_device | _object_mask_placeholder | _object_mask_sound_scenery, 0);
			while ((object = object_iterator_next(&iterator)) != NULL)
			{
				float dx = object->object.position.x - o->position[0], dy = object->object.position.y - o->position[1],
					dz = object->object.position.z - o->position[2];

				if (dx * dx + dy * dy + dz * dz > 0.05f * 0.05f)
					continue;
				run_event("device", "%s (%s) destroyed by the scripts: taken out of the level", o->name, tag_get_name(object->definition_index));
				devices_take(i, iterator.index);
				break;
			}
		}
	}
}


/* (a test: HALO_H3_DEVICE_TOUR=1 - the devices table) each machine
the level places, in turn: the player stood 3 units before it facing it
(teleported: a test, not play), "tour shot" logged (scripts/tour.sh takes the
screenshot), a ray through its middle at knee and chest height from his side
to the far side (what it meets: the machine, the structure, nothing), then it
is opened (position 1 as the scripts would set it), and once open the shot
and the rays again. "h3 devices: tour: .." lines; the mission's scripts go
on meanwhile (HALO_H3_SCRIPTS=0 to hold them) */
static struct
{
	int on;
	long machine, phase, phase_clock;
	char before[80];
	long passable_before, passable_after, blocked_after, not_made;
	real_vector3d axis;
	boolean axis_known;
	real_point3d centre;
	boolean in_bsp;
	/* (part by part - each structure BSP's part switched to and its machines toured with it in;
	a machine never found in any part is "not tested") */
	long bsp, bsp_since;
	unsigned char visited[H3D_MAXIMUM_MACHINES];
	long not_tested;
} h3dt;

static boolean h3dt_with_level;

static char const *devices_tour_ray(struct h3d_machine const *m, real_point3d const *from_side, real_vector3d const *across, float height,
	long ignore, char *out, size_t size)
{
	struct collision_result collision;
	real_point3d from = *from_side;
	real_vector3d to = *across;

	if (h3dt_with_level)
	{
		from.z += height;
		if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
			FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from, &to, ignore, &collision))
			snprintf(out, size, "clear");
		else if (collision.type == _collision_result_object)
			snprintf(out, size, "%s at %.1f", collision.object_index == m->object ? "the machine" : object_try_and_get(collision.object_index) ?
				tag_get_name(object_get(collision.object_index)->definition_index) : "an object", collision.t * 5.0f);
		else
			snprintf(out, size, "the structure at %.1f", collision.t * 5.0f);
		return out;
	}

	from.z += height;
	/* (objects alone - the machine, or another in the doorway: the structure about a door is its frame) */
	if (!collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_back_facing_surfaces_bit), &from, &to, ignore, &collision))
		snprintf(out, size, "clear");
	else if (collision.type == _collision_result_object)
		snprintf(out, size, "%s at %.1f", collision.object_index == m->object ? "the machine" : object_try_and_get(collision.object_index) ?
			tag_get_name(object_get(collision.object_index)->definition_index) : "an object", collision.t * 6.0f);
	else
		snprintf(out, size, "the structure at %.1f", collision.t * 6.0f);
	return out;
}

/* (the tour) the way through a door: of its forward and left axes, the one
along which a ray through its middle meets it (forward if neither) */
static void devices_tour_axis(struct h3d_machine const *m, real_vector3d *axis)
{
	struct object_datum *object = object_get(m->object);
	real_vector3d left, candidates[2];
	int k;

	cross_product3d(&object->object.up, &object->object.forward, &left);
	candidates[0] = object->object.forward;
	candidates[1] = left;
	*axis = candidates[0];
	for (k = 0; k < 2; k++)
	{
		struct collision_result collision;
		real_point3d from = object->object.bounding_sphere_center;
		real_vector3d to;

		from.x -= 4.0f * candidates[k].i, from.y -= 4.0f * candidates[k].j;
		to.i = 8.0f * candidates[k].i, to.j = 8.0f * candidates[k].j, to.k = 0.0f;
		if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_scenery_bit) |
			FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit), &from, &to, NONE, &collision) &&
			collision.type == _collision_result_object && collision.object_index == m->object)
		{
			*axis = candidates[k];
			return;
		}
	}
}

static void devices_tour(void)
{
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct h3d_machine *m;
	real_vector3d forward, across;
	real_point3d side;
	char knee[96], chest[96];

	if (!h3dt.on)
	{
		if (!HALO_ENV_TICK("HALO_H3_DEVICE_TOUR") || !atoi(HALO_ENV_TICK("HALO_H3_DEVICE_TOUR")))
			return;
		/* (once the level's machines are found: 10 s in) */
		if (h3s.clock < 300 || !h3d.bound)
			return;
		h3dt.on = 1;
		h3dt.machine = -1;
		h3dt.phase_clock = h3s.clock;
		h3dt.bsp = h3_level_parts_on() ? -1 : 0;
		platform_log("h3 devices: tour: %ld machines", h3d.count);
	}
	if (h3dt.on != 1 || unit == NONE || !object_try_and_get(unit) || h3s.clock - h3dt.phase_clock < 0)
		return;
	if (h3dt.machine >= 0 && h3dt.machine < h3d.count)
		m = &h3d.machines[h3dt.machine];
	else
		m = NULL;
	if (!m || h3dt.phase == 0)
	{
		/* the next machine (doors and platforms): stood before it */
		/* (doors and platforms; those that can move at all: named, in a position group, or automatic -
		an unnamed scripted door no script names stays shut in Halo 3 too) */
		do
			h3dt.machine++;
		while (h3dt.machine < h3d.count && (h3d.machines[h3dt.machine].type > 1 || h3dt.visited[h3dt.machine] ||
			(h3d.machines[h3dt.machine].name < 0 && h3d.machines[h3dt.machine].position_group < 0 &&
			!(h3d.machines[h3dt.machine].radius > 0.0f && !(h3d.machines[h3dt.machine].machine_flags & 1))) ||
			/* (in the structure BSP made now: one in a part not made stands in the void) */
			h3d.machines[h3dt.machine].object == NONE || !h3d.machines[h3dt.machine].moves && h3d.machines[h3dt.machine].type == 0));
		if (h3dt.machine >= h3d.count)
		{
			/* (the next part: switched to, its machines found - 3 s -, toured) */
			if (h3_level_parts_on() && h3_level_part_scenario_index(h3dt.bsp + 1) != NONE)
			{
				h3dt.bsp++;
				if (h3dt.bsp != h3_level_parts_installed() && !teleport_switch(h3dt.bsp))
					platform_log("h3 devices: tour: structure BSP %ld's part could not be made", h3dt.bsp);
				platform_log("h3 devices: tour: structure BSP %ld (in: %ld)", h3dt.bsp, h3_level_parts_installed());
				h3d.bind_clock = h3s.clock - 60;
				h3dt.machine = -1;
				h3dt.phase_clock = h3s.clock + 90;
				return;
			}
			{
				long k;

				for (k = 0; k < h3d.count; k++)
					if (!h3dt.visited[k] && h3d.machines[k].type <= 1 && (h3d.machines[k].moves || h3d.machines[k].type == 1) &&
						(h3d.machines[k].name >= 0 || h3d.machines[k].position_group >= 0 || (h3d.machines[k].radius > 0.0f && !(h3d.machines[k].machine_flags & 1))))
					{
						h3dt.not_tested++;
						platform_log("h3 devices: tour: %s (%s) at %.1f %.1f %.1f: not tested (no object of it found in any part)", h3d.machines[k].name >= 0 &&
							h3d.machines[k].name < h3s.object_count ? h3s.objects[h3d.machines[k].name].name : "(no name)", h3d.machines[k].tag,
							h3d.machines[k].place[0], h3d.machines[k].place[1], h3d.machines[k].place[2]);
					}
			}
			platform_log("h3 devices: tour: done - passable before %ld, after %ld, still blocked after %ld, not made here %ld, not tested %ld", h3dt.passable_before,
				h3dt.passable_after, h3dt.blocked_after, h3dt.not_made, h3dt.not_tested);
			h3dt.on = 2;
			return;
		}
		h3dt.visited[h3dt.machine] = TRUE;
		m = &h3d.machines[h3dt.machine];
		{
			float yaw = 0.0f;
			real_point3d at;

			h3dt.axis_known = m->object != NONE && object_try_and_get(m->object);
			if (h3dt.axis_known)
				devices_tour_axis(m, &forward);
			else
				forward.i = 1.0f, forward.j = 0.0f, forward.k = 0.0f;
			h3dt.axis = forward;
			/* (out of a vehicle first: a seated unit is not moved) */
			if (object_get(unit)->object.parent_object_index != NONE)
				unit_scripting_exit_vehicle(unit);
			{
				real_point3d centre;
				struct player_control *control = player_control_get(0);
				float dz;

				if (m->object != NONE && object_try_and_get(m->object))
					centre = object_get(m->object)->object.bounding_sphere_center;
				else
					centre.x = m->place[0], centre.y = m->place[1], centre.z = m->place[2] + 1.0f;
				/* (4 units before its centre, at its foot; the eye 0.6 over his feet looks at the centre) */
				at.x = centre.x - 4.0f * forward.i, at.y = centre.y - 4.0f * forward.j, at.z = m->place[2] + 0.3f;
				object_set_position(unit, &at, NULL, NULL);
				yaw = atan2f(forward.j, forward.i);
				dz = centre.z - (at.z + 0.6f);
				control->desired_angles.yaw = yaw < 0.0f ? yaw + 2.0f * _pi : yaw;
				control->desired_angles.pitch = atan2f(dz, 4.0f);
			}
		}
		h3dt.phase = 1;
		h3dt.phase_clock = h3s.clock + 100;
		return;
	}
	if (m->object == NONE || !object_try_and_get(m->object))
	{
		if (h3dt.phase < 4)
		{
			h3dt.phase++;
			h3dt.phase_clock = h3s.clock + 150;
			return;
		}
		platform_log("h3 devices: tour: %s (%s, %s) at %.1f %.1f %.1f: no object of it in the level made here", m->name >= 0 && m->name < h3s.object_count ?
			h3s.objects[m->name].name : "(no name)", m->tag, m->type ? "platform" : "door", m->place[0], m->place[1], m->place[2]);
		h3dt.not_made++;
		h3dt.phase = 0;
		return;
	}
	if (!h3dt.axis_known)
	{
		devices_tour_axis(m, &h3dt.axis);
		h3dt.axis_known = TRUE;
	}
	forward = h3dt.axis;
	/* (through its closed middle: a door's origin can be at its frame's foot or top) */
	if (h3dt.phase >= 1 && h3dt.phase <= 4)
	{
		h3dt.centre = object_get(m->object)->object.bounding_sphere_center;
		if (h3dt.centre.z - m->place[2] > 0.6f)
			h3dt.centre.z = m->place[2] + 0.6f;
		if (h3dt.centre.z < m->place[2] + 0.3f)
			h3dt.centre.z = m->place[2] + 0.3f;
	}
	side.x = h3dt.centre.x - 2.5f * forward.i, side.y = h3dt.centre.y - 2.5f * forward.j, side.z = h3dt.centre.z - 0.3f;
	across.i = 5.0f * forward.i, across.j = 5.0f * forward.j, across.k = 0.0f;
	if (h3dt.phase >= 1 && h3dt.phase <= 4)
	{
		devices_tour_ray(m, &side, &across, 0.3f, unit, knee, sizeof(knee));
		devices_tour_ray(m, &side, &across, 0.6f, unit, chest, sizeof(chest));
		snprintf(h3dt.before, sizeof(h3dt.before), "knee %s, chest %s", knee, chest);
		h3dt.passable_before += !strcmp(knee, "clear") && !strcmp(chest, "clear");
		/* (a screenshot only of one in the structure BSP made now: one in a part not in stands in the void) */
		{
			float p[3];

			p[0] = m->place[0], p[1] = m->place[1], p[2] = m->place[2] + 0.5f;
			h3dt.in_bsp = h3_level_point_bsp(p, 0xFFFFFFFFUL) == h3_level_made_bsp();
		}
		if (h3dt.in_bsp)
			platform_log("h3 devices: tour shot: %ld-%s-before", h3dt.machine, m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : m->tag);
		/* (opened as the scripts would) */
		if (m->name >= 0 && m->name < H3S_MAXIMUM_DEVICES)
			h3s.device_position[m->name] = 1.0f, h3s.device_known[m->name] = TRUE;
		m->tour_open = TRUE;
		m->power = 1.0f;
		h3dt.phase = 5;
		h3dt.phase_clock = h3s.clock + 30 + (long)(30.0f * (m->open_time < 4.0f ? m->open_time : 4.0f)) + 30;
		return;
	}
	if (h3dt.phase == 5)
	{
		devices_tour_ray(m, &side, &across, 0.3f, unit, knee, sizeof(knee));
		devices_tour_ray(m, &side, &across, 0.6f, unit, chest, sizeof(chest));
		if (h3dt.in_bsp)
			platform_log("h3 devices: tour shot: %ld-%s-after", h3dt.machine, m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : m->tag);
		{
			char level[96];

			h3dt_with_level = TRUE;
			devices_tour_ray(m, &side, &across, 0.45f, unit, level, sizeof(level));
			h3dt_with_level = FALSE;
			platform_log("h3 devices: tour: %s: through it after, the level as well: %s%s", m->name >= 0 && m->name < h3s.object_count ?
				h3s.objects[m->name].name : "(no name)", level, h3dt.in_bsp ? "" : " (its structure BSP not made now)");
		}
		platform_log("h3 devices: tour: %s (%s, %s, radius %.1f, flags %lx/%lx) at %.1f %.1f %.1f, lift %.1f: before (closed) %s; after (position %.2f) knee %s, chest %s",
			m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : "(no name)", m->tag, m->type ? "platform" : "door", m->radius,
			m->device_flags, m->machine_flags, m->place[0], m->place[1], m->place[2], m->lift, h3dt.before, m->position, knee, chest);
		if (!strcmp(knee, "clear") && !strcmp(chest, "clear"))
			h3dt.passable_after++;
		else if (strstr(knee, "the machine") || strstr(chest, "the machine"))
			h3dt.blocked_after++;
		h3dt.phase = 0;
		h3dt.phase_clock = h3s.clock + 30;
	}
}

/* a named object taken out of the level, its kind and place kept */
static void devices_take(long name, long object_index)
{
	struct object_datum *object = object_get(object_index);

	if (name >= 0 && name < H3S_MAXIMUM_DEVICES)
	{
		h3d.taken[name].definition = object->definition_index;
		h3d.taken[name].segment = h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp();
		h3d.taken[name].position = object->object.position;
		h3d.taken[name].forward = object->object.forward;
		h3d.taken[name].up = object->object.up;
	}
	object_delete(object_index);
	h3d.destroyed++;
}

/* named objects taken out that the scripts created again: made again where they were (in the same part) */
static void devices_remake(void)
{
	long i;

	for (i = 0; i < h3s.object_count && i < H3S_MAXIMUM_DEVICES; i++)
	{
		struct object_placement_data placement;
		long object;

		if (h3d.taken[i].definition == 0 || h3d.taken[i].definition == NONE || h3s.object_state[i] != H3S_OBJECT_CREATED)
			continue;
		/* (kept across part switches - made when its part is in -, and not made twice: a part
		made again makes its placed objects itself) */
		if (h3d.taken[i].segment != (h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp()))
			continue;
		{
			struct object_iterator iterator;
			struct object_datum *other;
			boolean there = FALSE;

			object_iterator_new(&iterator, _object_mask_all, 0);
			while (!there && (other = object_iterator_next(&iterator)) != NULL)
				there = other->definition_index == h3d.taken[i].definition &&
					distance_squared3d(&other->object.position, &h3d.taken[i].position) < 0.05f * 0.05f;
			if (there)
			{
				run_event("device", "%s created again by the scripts: its part made it again", h3s.objects[i].name);
				h3d.taken[i].definition = NONE;
				h3d.destroyed_done[i] = FALSE;
				continue;
			}
		}
		object_placement_data_new(&placement, h3d.taken[i].definition, NONE);
		placement.position = h3d.taken[i].position;
		placement.forward = h3d.taken[i].forward;
		placement.up = h3d.taken[i].up;
		object = object_new(&placement);
		run_event("device", "%s created again by the scripts: made again (%s)", h3s.objects[i].name, object != NONE ? "made" : "refused");
		h3d.taken[i].definition = NONE;
		h3d.remade += object != NONE;
		h3d.destroyed_done[i] = FALSE;
	}
}

/* (device_get_position) a tracked machine's moved position (FALSE: none of it here) */
static boolean devices_position(long name, float *value)
{
	long i;

	if (!h3d.on)
		return FALSE;
	for (i = 0; i < h3d.count; i++)
	{
		if (h3d.machines[i].name == name)
		{
			*value = h3d.machines[i].position;
			return TRUE;
		}
	}
	return FALSE;
}

/* a platform (a lift) of the level tracked here: its simulated position (FALSE: not one) */
static boolean devices_platform_position(long name, float *value)
{
	long i;

	if (!h3d.on)
		return FALSE;
	for (i = 0; i < h3d.count; i++)
		if (h3d.machines[i].name == name && h3d.machines[i].type == 1)
		{
			*value = h3d.machines[i].position;
			return TRUE;
		}
	return FALSE;
}

/* (device_get_position of a device the scripts never set) an automatic door
tracked here: its moved position (FALSE: not one) */
static boolean devices_automatic_position(long name, float *value)
{
	long i;

	if (!h3d.on)
		return FALSE;
	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine const *m = &h3d.machines[i];

		if (m->name == name && m->type == 0 && m->radius > 0.0f && !(m->machine_flags & 1))
		{
			*value = m->position;
			return TRUE;
		}
	}
	return FALSE;
}

/* (device_set_power, device_operates_automatically_set,
device_closes_automatically_set) a named machine's state */
static void devices_flag(long name, long which, float value, char const *who)
{
	long i, changed = 0;

	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];

		if (m->name != name)
			continue;
		if (which == 1)
			m->power = value;
		else if (which == 2)
			m->machine_flags = value != 0.0f ? m->machine_flags & ~1UL : m->machine_flags | 1UL;
		else
			m->machine_flags = value != 0.0f ? m->machine_flags & ~(1UL << 5) : m->machine_flags | (1UL << 5);
		changed++;
	}
	if (which == 1)
	{
		long k;

		for (k = 0; k < h3dk.count; k++)
			if (h3dk.c[k].name == name)
				h3dk.c[k].power = value, changed++;
	}
	if (h3d.log && name >= 0 && name < h3s.object_count)
		platform_log("h3 devices: %s: %s %s %.0f (%ld machines)", who, h3s.objects[name].name, which == 1 ? "power" : which == 2 ?
			"operates automatically" : "closes automatically", value, changed);
}

static float devices_power(long name)
{
	long i;

	for (i = 0; i < h3d.count; i++)
		if (h3d.machines[i].name == name)
			return h3d.machines[i].power;
	return 1.0f;
}

/* the machines' state, the objects taken out and the seats reserved, kept with a
checkpoint (checkpoint_take) and put back with it (checkpoint_restore): before, a revert put the door objects back as saved
while the machines kept their later positions, power and flags. On a restore each machine is found again (its object may be
the saved game's or made again by the switch back) and set to its position once */
static struct
{
	boolean kept;
	struct { float position, wanted, power, move_time; unsigned long machine_flags; boolean moved_ever; long open_ticks; } machines[H3D_MAXIMUM_MACHINES];
	struct { long definition, segment; real_point3d position; real_vector3d forward, up; } taken[H3S_MAXIMUM_DEVICES];
	struct { long object; char seat[32]; } reserved[H3SV_MAXIMUM_RESERVED];
	long reserved_count;
} h3dc;

static void devices_checkpoint(boolean restore)
{
	long i;

	if (HALO_ENV_TICK("HALO_H3_CHECKPOINT_DEVICES") && !atoi(HALO_ENV_TICK("HALO_H3_CHECKPOINT_DEVICES")))
		return;
	if (!restore)
	{
		for (i = 0; i < h3d.count; i++)
		{
			struct h3d_machine const *m = &h3d.machines[i];

			h3dc.machines[i].position = m->position, h3dc.machines[i].wanted = m->wanted, h3dc.machines[i].power = m->power;
			h3dc.machines[i].move_time = m->move_time, h3dc.machines[i].machine_flags = m->machine_flags;
			h3dc.machines[i].moved_ever = m->moved_ever, h3dc.machines[i].open_ticks = m->open_ticks;
		}
		memcpy(h3dc.taken, h3d.taken, sizeof(h3dc.taken));
		memcpy(h3dc.reserved, h3sv_reserved, sizeof(h3dc.reserved));
		h3dc.reserved_count = h3sv_reserved_count;
		h3dc.kept = TRUE;
		return;
	}
	if (!h3dc.kept)
		return;
	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];

		m->position = h3dc.machines[i].position, m->wanted = h3dc.machines[i].wanted, m->power = h3dc.machines[i].power;
		m->move_time = h3dc.machines[i].move_time, m->machine_flags = h3dc.machines[i].machine_flags;
		m->moved_ever = h3dc.machines[i].moved_ever, m->open_ticks = h3dc.machines[i].open_ticks;
		m->held = FALSE;
		/* (the scripts' settings since are gone with them: none waiting to be taken) */
		if (m->name >= 0 && m->name < H3S_MAXIMUM_DEVICES)
			m->seen_serial = h3s.device_serial[m->name];
		if (m->position_group >= 0 && m->position_group < H3S_MAXIMUM_DEVICE_GROUPS)
			m->seen_group_serial = h3s.group_serial[m->position_group];
		m->object = NONE;
	}
	memcpy(h3d.taken, h3dc.taken, sizeof(h3d.taken));
	memcpy(h3sv_reserved, h3dc.reserved, sizeof(h3dc.reserved));
	h3sv_reserved_count = h3dc.reserved_count;
	memset(h3d.destroyed_done, 0, sizeof(h3d.destroyed_done));
	/* (found again at once) */
	h3d.bind_clock = h3s.clock - 60;
	run_event("revert", "the machines (%ld), the objects taken out and the %ld seats reserved as they were", h3d.count, h3sv_reserved_count);
}


/* ---------- a scripted machine's stand-in shield: 120's monitor_boss_device

The scripts make monitor_boss_device (no machine of the level is bound to it), attach it to 343 Guilty Spark, make Spark
unable to take damage, and wait three times for (< (object_get_shield monitor_boss_device) 0.2), setting it back to 1 with
object_set_shield between the phases. This engine does not make the machine, so its shield is a number kept here: 1 when the
scripts make it, what object_set_shield sets, lowered only by the damage the player deals the boss since then - the
boss's unit's attacker records (units.c's unit_record_damage, which runs whether or not the boss can take damage) - in
units of the boss's whole vitality (its body and shield points). The boss is the nearest living actor not on the player's
side within 25 units of the machine's place; it is made unable to take damage, as the scripts ask (object_cannot_take_damage
is not done here for named objects). STAND-IN: how much damage the real machine's shield takes is not measured (the
measurements have no number); one phase = a quarter of the boss's whole vitality from the player. HALO_H3_DEVICE_SHIELD_ACTOR=0: off
(the shield is not known; the scripts' waits never pass, a dead end) */
static boolean stand_in_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_DEVICE_SHIELD_ACTOR") && !atoi(getenv("HALO_H3_DEVICE_SHIELD_ACTOR")));
	return on != 0;
}

static float stand_in_dealt(long boss)
{
	struct object_datum *o = object_try_and_get(boss);
	float dealt = 0.0f;
	int k;

	if (!o || !TEST_FLAG(_object_mask_unit, o->object.type))
		return 0.0f;
	for (k = 0; k < MAXIMUM_ATTACKERS_PER_UNIT; k++)
	{
		struct unit_attacker const *attacker = &((struct unit_datum *)o)->unit.attackers[k];

		/* (an unused record is all NONE bytes: its damage is not a number) */
		if (attacker->game_time_stamp != (unsigned long)NONE && attacker->player_index != NONE && attacker->damage_inflicted > 0.0f)
			dealt += attacker->damage_inflicted;
	}
	return dealt;
}

static long stand_in_find(long name)
{
	long i;

	for (i = 0; i < h3s.stand_in_count; i++)
	{
		if (h3s.stand_in[i].name == name)
			return i;
	}
	return NONE;
}

static void stand_in_shield_set(long name, float value, char const *who)
{
	long i;

	if (!stand_in_on() || name < 0 || name >= h3s.object_count || h3s.objects[name].type != 7 || !h3s.objects[name].has_position ||
		h3s.objects[name].placed || devices_bound(name))
		return;
	if ((i = stand_in_find(name)) == NONE)
	{
		if (h3s.stand_in_count >= (long)NUMBEROF(h3s.stand_in))
			return;
		i = h3s.stand_in_count++;
		h3s.stand_in[i].name = name;
		h3s.stand_in[i].boss = NONE;
	}
	if (value < 0.0f)
		value = 0.0f;
	h3s.stand_in[i].shield = value;
	h3s.stand_in[i].logged = value;
	if (h3s.stand_in[i].boss != NONE)
		h3s.stand_in[i].base = stand_in_dealt(h3s.stand_in[i].boss);
	run_event("device", "%s: %s's stand-in shield %.2f (lowered only by the player's damage on the boss)", who, h3s.objects[name].name, value);
}

static boolean stand_in_shield_get(long name, float *value)
{
	long i = stand_in_on() ? stand_in_find(name) : NONE;
	struct object_datum *boss;
	float now;

	if (i == NONE || !object_there(name))
		return FALSE;
	boss = h3s.stand_in[i].boss != NONE ? object_try_and_get(h3s.stand_in[i].boss) : NULL;
	if (h3s.stand_in[i].boss != NONE && (!boss || boss->object.type != _object_type_biped))
	{
		/* (the boss gone: what was dealt stays dealt) */
		h3s.stand_in[i].shield = h3s.stand_in[i].logged;
		h3s.stand_in[i].boss = NONE, boss = NULL;
	}
	if (!boss)
	{
		struct object_iterator iterator;
		struct object_datum *other;
		real_point3d at;
		float best = 25.0f * 25.0f;

		at.x = h3s.objects[name].position[0], at.y = h3s.objects[name].position[1], at.z = h3s.objects[name].position[2];
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((other = object_iterator_next(&iterator)) != NULL)
		{
			float d = distance_squared3d(&other->object.position, &at);

			if (d >= best || TEST_FLAG(other->object.damage_flags, _object_dead_bit) || other->object.owner_team_index == CE_TEAM_PLAYER ||
				other->object.owner_team_index == CE_TEAM_HUMAN || ((struct unit_datum *)other)->unit.actor_index == NONE)
				continue;
			best = d, boss = other;
			h3s.stand_in[i].boss = iterator.index;
		}
		if (boss)
		{
			long b = h3s.stand_in[i].boss;

			h3s.stand_in[i].base = stand_in_dealt(b);
			/* (a quarter of the boss's whole vitality a phase: 343 Guilty Spark's is 2000 points here (on 120) - a
			whole one would be some 300 rifle rounds a phase. STAND-IN) */
			h3s.stand_in[i].scale = 0.25f * (object_get_maximum_body_vitality(b, TRUE) + object_get_maximum_shield_vitality(b, TRUE));
			if (h3s.stand_in[i].scale < 1.0f)
				h3s.stand_in[i].scale = 1.0f;
			SET_FLAG(boss->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
			run_event("device", "%s's stand-in shield stands for %s %lx (%.0f points a phase), made unable to take damage", h3s.objects[name].name,
				tag_get_name(boss->definition_index), (unsigned long)b, h3s.stand_in[i].scale);
		}
	}
	now = h3s.stand_in[i].shield;
	if (boss)
		now -= (stand_in_dealt(h3s.stand_in[i].boss) - h3s.stand_in[i].base) / h3s.stand_in[i].scale;
	if (now < 0.0f)
		now = 0.0f;
	/* (logged at each quarter it loses) */
	if (now <= h3s.stand_in[i].logged - 0.25f || (now < 0.2f && h3s.stand_in[i].logged >= 0.2f))
	{
		h3s.stand_in[i].logged = now;
		run_event("device", "%s's stand-in shield %.2f (the player's damage on the boss)", h3s.objects[name].name, now);
	}
	*value = now;
	return TRUE;
}

/* ---------- the scenario's device groups' initial values */
static boolean group_initial_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_GROUP_INITIAL") && !atoi(getenv("HALO_H3_GROUP_INITIAL")));
	return on != 0;
}

static void groups_gather(struct h3_cache *cache, unsigned long scenario)
{
	long count, i, on = 0;
	unsigned long elements;

	memset(h3s.group_initial_known, 0, sizeof(h3s.group_initial_known));
	h3s.group_initial_count = 0;
	if (!h3_cache_block(cache, scenario + H3D_AT(0x12C), 0x28, &count, &elements))
		return;
	for (i = 0; i < count && i < H3S_MAXIMUM_DEVICE_GROUPS; i++)
	{
		char name[33];

		if (!h3_cache_read(cache, elements + 0x28 * (unsigned long)i, 32, name))
			break;
		name[32] = 0;
		h3s.group_initial[i] = h3_cache_readf(cache, elements + 0x28 * (unsigned long)i + 0x20);
		if (!(h3s.group_initial[i] >= 0.0f && h3s.group_initial[i] <= 1.0f))
			h3s.group_initial[i] = 0.0f;
		h3s.group_initial_known[i] = TRUE;
		h3s.group_initial_count++;
		on += h3s.group_initial[i] > 0.5f;
		if (h3d.log || i < 4)
			platform_log("h3 devices: device group %ld %s: initial value %.2f", i, name, h3s.group_initial[i]);
	}
	platform_log("h3 devices: %ld device groups (%ld of them start on)", h3s.group_initial_count, on);
}

/* ---------- unit_add_equipment of the player: the scenario's starting profile given (players.c's
player_add_equipment - its weapons, rounds and grenades; reset: what he had taken first) */
static void equipment_give(short profile, boolean reset, char const *who)
{
	struct scenario *scenario = global_scenario_get();
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct scenario_starting_profile const *p;

	if (!scenario || profile < 0 || profile >= scenario->starting_profiles.count)
	{
		run_event("equipment", "%s: starting profile %d not in this level (%ld): nothing given", who, (int)profile,
			scenario ? (long)scenario->starting_profiles.count : 0L);
		h3s.equipment_pending = 0;
		return;
	}
	if (unit == NONE || !object_try_and_get(unit) || TEST_FLAG(object_get(unit)->object.damage_flags, _object_dead_bit))
	{
		h3s.equipment_pending = (short)(profile + 1);
		h3s.equipment_pending_reset = reset;
		return;
	}
	h3s.equipment_pending = 0;
	p = TAG_BLOCK_GET_ELEMENT(&scenario->starting_profiles, profile, struct scenario_starting_profile);
	/* (the level's first profile in its first 5 s: the spawn gave it already - 010's mission_jungle gives chief_initial at
	tick 0; given again, the reset left one more object in the world (seen in a replay)) */
	if (profile == 0 && h3s.clock < 150)
	{
		run_event("equipment", "%s gives the player starting profile 0 '%.31s': he spawned with it", who, p->name);
		return;
	}
	player_add_equipment(unit, profile, reset);
	/* (players.c's reset empties his vitality and the profile adds its modifiers back: never left at none) */
	if (object_get(unit)->object.body_vitality <= 0.0f)
		object_get(unit)->object.body_vitality = 1.0f;
	h3s.equipment_given++;
	run_event("equipment", "%s gives the player starting profile %d '%.31s'%s: %s, %s", who, (int)profile, p->name, reset ? " (reset)" : "",
		p->primary_weapon.weapon.index != NONE ? tag_get_name(p->primary_weapon.weapon.index) : "no first weapon",
		p->secondary_weapon.weapon.index != NONE ? tag_get_name(p->secondary_weapon.weapon.index) : "no second weapon");
}

/* (unit_add_equipment's step) the profile given to the player the step names:
the first player (equipment_give); in co-op (h3_coop.c) player1..3 that one,
(players) every player. A co-op player not alive now has nothing given: the
level's respawn gives a profile of its own */
static void equipment_step(long packed, boolean reset, char const *who)
{
	struct scenario *scenario = global_scenario_get();
	short profile = (short)(packed & 0xFFFF), which = (short)(packed >> 16), slot;

	if (which == 0 || which == 4)
		equipment_give(profile, reset, who);
	for (slot = 1; slot < H3_COOP_MAXIMUM_PLAYERS && which != 0; slot++)
	{
		long unit = which == 4 || which == slot ? player_slot_unit(slot) : NONE;
		struct scenario_starting_profile const *p;

		if (unit == NONE || !scenario || profile < 0 || profile >= scenario->starting_profiles.count)
			continue;
		p = TAG_BLOCK_GET_ELEMENT(&scenario->starting_profiles, profile, struct scenario_starting_profile);
		player_add_equipment(unit, profile, reset);
		if (object_get(unit)->object.body_vitality <= 0.0f)
			object_get(unit)->object.body_vitality = 1.0f;
		run_event("equipment", "%s gives co-op player %d starting profile %d '%.31s'%s", who, (int)slot, (int)profile, p->name,
			reset ? " (reset)" : "");
	}
}

/* the level's first starting profile has no weapon - 020's 'player starting profile_0':
Crow's Nest began unarmed; its scripts give the player no profile (the barracks Marines' only) - while a profile of the
Master Chief's (a name beginning "chief") has one: that profile given at the start. STAND-IN for how Halo 3 picks a
campaign player's starting profile (not measured). The profiles are logged. HALO_H3_SPAWN_PROFILE=0: as before */
static void equipment_spawn_check(void)
{
	struct scenario *scenario = global_scenario_get();
	long k, chosen = NONE;
	char names[400];
	size_t at = 0;

	static char done_for[64];

	if (!scenario || scenario->starting_profiles.count < 1 || (HALO_ENV_TICK("HALO_H3_SPAWN_PROFILE") && !atoi(HALO_ENV_TICK("HALO_H3_SPAWN_PROFILE"))))
		return;
	/* (once a mission: its clock starts again with a level made again, and a revert) */
	if (!strcmp(done_for, h3s.map))
		return;
	snprintf(done_for, sizeof(done_for), "%s", h3s.map);
	names[0] = 0;
	for (k = 0; k < scenario->starting_profiles.count; k++)
	{
		struct scenario_starting_profile const *p = TAG_BLOCK_GET_ELEMENT(&scenario->starting_profiles, k, struct scenario_starting_profile);

		if (at < sizeof(names) - 40)
			at += (size_t)snprintf(names + at, sizeof(names) - at, " %ld:%.31s%s", k, p->name, p->primary_weapon.weapon.index != NONE ? "(armed)" : "");
		if (chosen == NONE && k > 0 && !strncmp(p->name, "chief", 5) && p->primary_weapon.weapon.index != NONE)
			chosen = k;
	}
	run_event("equipment", "starting profiles:%s", names);
	if (TAG_BLOCK_GET_ELEMENT(&scenario->starting_profiles, 0, struct scenario_starting_profile)->primary_weapon.weapon.index == NONE &&
		chosen != NONE)
	{
		/* (co-op: every player, h3_coop.c) */
		if (h3_coop_active())
			equipment_step(chosen | (4L << 16), TRUE, "the start (its first profile has no weapon)");
		else
			equipment_give((short)chosen, TRUE, "the start (its first profile has no weapon)");
	}
}

/* ---------- the network: a co-op joiner's machines and named objects as the host's

Only the host runs the scripts and the machines (devices_update), so a joiner's doors stood as the level placed them
- an initially open door or one the scripts or a player opened was shut in the joiner's way - and the named objects
the scripts destroy stayed there. The host tells its joiners both as entries of the Halo 3 equipment's message
(h3_equipment.c), 44 bytes each:
- kind 9, which 0 to 15: the positions of machines 32 x which to 32 x which + 31, a byte each from 4 (0 shut, 255
  open), in the order the level places them (the same on every machine);
- kind 10, which 0 to 15: the scripts' states of named objects 128 x which to 128 x which + 127, two bits each from 4
  (0 as placed, 1 created, 2 destroyed).
Reliably when one changes, all of them once a second, and to a machine that has loaded. A joiner puts each machine's
object where the host's position says (devices_place) and takes out (or makes again) the named objects as the host
did (devices_destroyed_update). HALO_H3_DEVICES_NET=0: nothing told or followed. */

enum
{
	H3D_NET_MACHINES = 9,
	H3D_NET_STATES = 10,
	H3D_NET_BLOCKS = 16,
	H3D_NET_MACHINES_PER = 32,
	H3D_NET_STATES_PER = 128
};

static struct
{
	boolean heard;
	unsigned char position[H3D_MAXIMUM_MACHINES];
	boolean known[H3D_MAXIMUM_MACHINES];
	long bind_time, installed, segment;
	void const *scenario;
} h3d_net;

static boolean devices_net_on(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_DEVICES_NET") && !atoi(getenv("HALO_H3_DEVICES_NET")) ? 0 : 1;
	return wanted > 0;
}

static void devices_net_level(void)
{
	if (h3d_net.scenario != global_scenario_get())
	{
		memset(&h3d_net, 0, sizeof(h3d_net));
		h3d_net.scenario = global_scenario_get();
		h3d_net.installed = NONE;
	}
}

/* (the network, h3_equipment.c) the host's entry 'which' (0 to 15 machines' positions, 16 to 31 named objects'
states) of a campaign level, as 44 bytes (FALSE: none) */
boolean h3_campaign_net_devices_entry(int which, unsigned char *entry)
{
	long first, i;

	if (!devices_net_on() || !h3s.gathered || h3s.devices_alone || !h3d.on || which < 0 || which >= 2 * H3D_NET_BLOCKS)
		return FALSE;
	memset(entry, 0, 44);
	if (which < H3D_NET_BLOCKS)
	{
		first = (long)which * H3D_NET_MACHINES_PER;
		if (first >= h3d.count)
			return FALSE;
		entry[0] = H3D_NET_MACHINES;
		entry[1] = (unsigned char)which;
		for (i = 0; i < H3D_NET_MACHINES_PER && first + i < h3d.count; i++)
		{
			float position = h3d.machines[first + i].position;

			entry[4 + i] = (unsigned char)(position <= 0.0f ? 0 : position >= 1.0f ? 255 : (int)(position * 255.0f + 0.5f));
		}
		return TRUE;
	}
	first = (long)(which - H3D_NET_BLOCKS) * H3D_NET_STATES_PER;
	if (first >= h3s.object_count || first >= H3S_MAXIMUM_DEVICES || !h3d.count)
		return FALSE;
	entry[0] = H3D_NET_STATES;
	entry[1] = (unsigned char)(which - H3D_NET_BLOCKS);
	for (i = 0; i < H3D_NET_STATES_PER && first + i < h3s.object_count && first + i < H3S_MAXIMUM_DEVICES; i++)
		entry[4 + i / 4] |= (unsigned char)((h3s.object_state[first + i] & 3) << (2 * (i % 4)));
	return TRUE;
}

/* (a co-op joiner) the host's word on its machines or named objects: kept, and followed each tick */
void h3_campaign_net_devices_told(unsigned char const *entry)
{
	long first, i;

	if (!devices_net_on() || !h3s.gathered || h3s.devices_alone || !h3d.on || entry[1] >= H3D_NET_BLOCKS ||
		game_connection() != _game_connection_network_client)
	{
		return;
	}
	devices_net_level();
	if (!h3d_net.heard)
		platform_log("h3 devices: the host's machines and named objects heard: this machine follows them");
	h3d_net.heard = TRUE;
	if (entry[0] == H3D_NET_MACHINES)
	{
		first = (long)entry[1] * H3D_NET_MACHINES_PER;
		for (i = 0; i < H3D_NET_MACHINES_PER && first + i < h3d.count; i++)
		{
			h3d_net.position[first + i] = entry[4 + i];
			h3d_net.known[first + i] = TRUE;
		}
	}
	else if (entry[0] == H3D_NET_STATES)
	{
		first = (long)entry[1] * H3D_NET_STATES_PER;
		for (i = 0; i < H3D_NET_STATES_PER && first + i < h3s.object_count && first + i < H3S_MAXIMUM_DEVICES; i++)
		{
			unsigned char state = (unsigned char)((entry[4 + i / 4] >> (2 * (i % 4))) & 3);

			if (state <= H3S_OBJECT_DESTROYED && state != h3s.object_state[first + i])
			{
				if (h3d.log || state == H3S_OBJECT_DESTROYED)
					platform_log("h3 devices: the host's word: %s %s", h3s.objects[first + i].name,
						state == H3S_OBJECT_DESTROYED ? "destroyed" : state == H3S_OBJECT_CREATED ? "created" : "as placed");
				h3s.object_state[first + i] = state;
			}
		}
	}
}

/* (each tick of a co-op joiner, h3_coop.c) its machines put where the host has them, and the named objects the
host's scripts destroyed taken out */
void h3_campaign_coop_client_devices(void)
{
	long now = game_time_get(), i;

	if (!devices_net_on() || !h3s.gathered || h3s.devices_alone || !h3d.on || !h3d.count ||
		game_connection() != _game_connection_network_client)
	{
		return;
	}
	devices_net_level();
	if (!h3d_net.heard)
		return;
	/* (a part put in: its objects found again, and the destroyed ones taken out of it again) */
	if (h3_level_parts_installed() != h3d_net.installed)
	{
		h3d_net.installed = h3_level_parts_installed();
		h3d_net.segment++;
		h3d_net.bind_time = now - 60;
	}
	if (now - h3d_net.bind_time >= 60 || now < h3d_net.bind_time)
	{
		h3d_net.bind_time = now;
		devices_bind();
	}
	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];
		float before = m->position;

		if (!h3d_net.known[i])
			continue;
		m->position = m->wanted = (float)h3d_net.position[i] / 255.0f;
		devices_place(m, before);
	}
	devices_destroyed_update(now, h3d_net.segment);
}
