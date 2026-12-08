/* h3_campaign_devices.inc - a part of h3_campaign.c: Halo 3's machines
(doors, platforms) moved as their device positions say, and the named
objects the scripts destroy taken out of the level.

Before (round 2..6): device_set_position only kept the value the scripts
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
	char tag[48];
};

/* a door's opening: its position, or one less it when the placement's device flags say Position Reversed (bit 3 -
020's hangar_a_left/right_door: initially open, reversed: shut at 1) */
#define DEVICE_OPENING(m) (((m)->device_flags & 8) ? 1.0f - (m)->position : (m)->position)

static struct
{
	boolean on, log;
	long count;
	struct h3d_machine machines[H3D_MAXIMUM_MACHINES];
	long bind_clock;
	/* (play mode, HALO_H3_DEVICE_LOOK=1: a door opening near the player looked at for 4 s - the audit's door shots) */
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
	if (!h3d.on || !h3_cache_block(cache, scenario + 0x138, 0x88, &count, &placements) ||
		!h3_cache_block(cache, scenario + 0x144, 0x10, &palette_count, &palette))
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
		m->type = h3_cache_read16(cache, t.address + 0x190);
		m->tag_flags = (unsigned short)h3_cache_read16(cache, t.address + 0x192);
		m->radius = h3_cache_readf(cache, t.address + 0x18C);
		m->open_time = h3_cache_readf(cache, t.address + 0x194);
		if (!(m->open_time > 0.0f))
			m->open_time = h3_cache_readf(cache, t.address + 0x104);
		if (!(m->open_time > 0.05f) || m->open_time > 30.0f)
			m->open_time = 1.0f;
		m->position = m->wanted = (m->device_flags & 1) ? 1.0f : 0.0f;
		m->power = (m->device_flags & 2) ? 0.0f : 1.0f;
		m->object = NONE;
		m->bound_segment = -1;
		path = h3_cache_tag_name(cache, tag);
		snprintf(m->tag, sizeof(m->tag), "%s", path && strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path ? path : "");
		if (m->type == 1)
			devices_platform_path(cache, m, t.address);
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
			/* (a moved door is found by its place less its lift) */
			dx = object->object.position.x - m->place[0];
			dy = object->object.position.y - m->place[1];
			dz = object->object.position.z - m->place[2] - (m->moves && m->moved_ever ? m->lift * DEVICE_OPENING(m) : 0.0f);
			if (m->type == 1 && m->path && m->moved_ever)
			{
				real_point3d moved;

				devices_platform_place(m, m->position, &object->object.forward, &object->object.up, &moved);
				dx = object->object.position.x - moved.x, dy = object->object.position.y - moved.y, dz = object->object.position.z - moved.z;
			}
			if (dx * dx + dy * dy + dz * dz > 0.05f * 0.05f)
				continue;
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
	float r2 = m->radius * m->radius;

	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float dx, dy, dz;
		boolean is_player = iterator.index == player_unit ||
			(player_unit != NONE && object_try_and_get(player_unit) && object_get(player_unit)->object.parent_object_index == iterator.index);

		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		if (is_player ? (m->machine_flags & (1UL << 6)) != 0 : ((m->machine_flags & (1UL << 7)) != 0 || iterator.index == player_unit))
			continue;
		/* (an AI's: the player's own vehicle counted as him) */
		dx = object->object.position.x - m->place[0];
		dy = object->object.position.y - m->place[1];
		dz = object->object.position.z - m->place[2];
		if (dx * dx + dy * dy + dz * dz < r2)
			return TRUE;
	}
	return FALSE;
}


/* (once a mission) every named object a script's device_* or object
create/destroy call names: the audit's devices table ("h3 devices: uses")*/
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

	devices_platform_place(m, before, &forward, &up, &from);
	devices_platform_place(m, m->position, &forward, &up, &to);
	delta.i = to.x - from.x, delta.j = to.y - from.y, delta.k = to.z - from.z;
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((other = object_iterator_next(&iterator)) != NULL && rider_count < 16)
	{
		struct collision_result collision;
		real_point3d start = other->object.position;
		real_vector3d down = { 0.0f, 0.0f, -1.2f };
		float dx = other->object.position.x - object->object.position.x, dy = other->object.position.y - object->object.position.y;

		if (other->object.parent_object_index != NONE || dx * dx + dy * dy > (object->object.bounding_sphere_radius + 1.0f) *
			(object->object.bounding_sphere_radius + 1.0f))
			continue;
		start.z += 0.3f;
		if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) |
			FLAG(_collision_test_front_facing_surfaces_bit), &start, &down, iterator.index, &collision) &&
			collision.type == _collision_result_object && collision.object_index == m->object)
		{
			riders[rider_count++] = iterator.index;
		}
	}
	object_set_position(m->object, &to, &forward, &up);
	m->moved_ever = TRUE;
	for (k = 0; k < rider_count; k++)
	{
		struct object_datum *rider = object_get(riders[k]);
		real_point3d p = rider->object.position;

		p.x += delta.i, p.y += delta.j, p.z += delta.k;
		object_set_position(riders[k], &p, NULL, NULL);
	}
	if (h3d.log && rider_count)
		platform_log("h3 devices: platform %s at %.2f carries %ld units by %.2f %.2f %.2f", m->tag, m->position, rider_count, delta.i, delta.j, delta.k);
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
	if (h3s.clock - h3d.bind_clock >= 60 || h3s.clock < h3d.bind_clock)
	{
		h3d.bind_clock = h3s.clock;
		devices_bind();
	}
	devices_tour();
	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine *m = &h3d.machines[i];
		float step = 1.0f / (30.0f * m->open_time), before = m->position;
		boolean scripted = FALSE;

		/* (its power group's power, device_group_set on it: an unnamed door of Floodgate or The Storm is powered so) */
		if (m->power_group >= 0 && m->power_group < H3S_MAXIMUM_DEVICE_GROUPS && h3s.group_known[m->power_group])
			m->power = h3s.group_value[m->power_group];
		/* (the scripts': its name's position, else its position group's) */
		if (m->tour_open)
			m->wanted = 1.0f, scripted = TRUE;
		else if (m->name >= 0 && m->name < H3S_MAXIMUM_DEVICES && h3s.device_known[m->name])
			m->wanted = h3s.device_position[m->name], scripted = TRUE;
		else if (m->position_group >= 0 && m->position_group < H3S_MAXIMUM_DEVICE_GROUPS && h3s.group_known[m->position_group])
			m->wanted = h3s.group_value[m->position_group], scripted = TRUE;
		else if (m->type == 0 && m->radius > 0.0f && !(m->machine_flags & 1) && m->power > 0.0f && (h3s.clock % 10) == (i % 10))
		{
			boolean near = devices_someone_near(m);

			if (near)
				m->wanted = 1.0f;
			else if (!(m->machine_flags & (1UL << 5)))
				m->wanted = 0.0f;
		}
		if (m->wanted < 0.0f)
			m->wanted = 0.0f;
		if (m->wanted > 1.0f)
			m->wanted = 1.0f;
		if (m->position < m->wanted)
			m->position = m->position + step > m->wanted ? m->wanted : m->position + step;
		else if (m->position > m->wanted)
			m->position = m->position - step < m->wanted ? m->wanted : m->position - step;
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
				if (near < 12.0f && m->object != NONE && object_try_and_get(m->object) && getenv("HALO_H3_DEVICE_LOOK") && atoi(getenv("HALO_H3_DEVICE_LOOK")))
				{
					h3d.look_point = object_get(m->object)->object.bounding_sphere_center;
					h3d.look_until = h3s.clock + 120;
				}
				run_event("device", "%s (%s, %s) opens toward %.2f (%s)%s%.1f%s", m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name :
					"a machine", m->tag, m->moves ? (m->type == 0 ? "door" : "door-like platform") : m->type == 0 ? "door type, not moved" :
					m->type == 1 ? "platform" : "gear", m->wanted,
					scripted ? "the scripts" : "someone near", near < 12.0f ? ", near the player (" : ", the player ", near < 1.0e8f ? near : -1.0f,
					near < 12.0f ? " units)" : " units away");
			}
		}
		if (m->object == NONE || !object_try_and_get(m->object))
			continue;
		if (m->moves && (m->position != before || !m->moved_ever) && (DEVICE_OPENING(m) > 0.0f || m->moved_ever))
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
		else if (m->type == 1 && m->path && (m->position != before || !m->moved_ever) && (m->position > 0.0f || m->moved_ever))
			devices_platform_move(m, before);
		else if (m->type == 1 && !m->path && m->position != before && !m->logged)
		{
			m->logged = TRUE;
			run_event("device", "%s (%s, platform) asked to move to %.2f: not moved here (its animation path is not read)",
				m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : "a machine", m->tag, m->wanted);
		}
	}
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
	if (h3s.clock % 30 == 15)
	{
		devices_remake();
		if (h3d.destroyed_segment != h3s.segments)
		{
			memset(h3d.destroyed_done, 0, sizeof(h3d.destroyed_done));
			h3d.destroyed_segment = h3s.segments;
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


/* (a test: HALO_H3_DEVICE_TOUR=1 - the audit's devices table) each machine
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
		if (!getenv("HALO_H3_DEVICE_TOUR") || !atoi(getenv("HALO_H3_DEVICE_TOUR")))
			return;
		/* (once the level's machines are found: 10 s in) */
		if (h3s.clock < 300 || !h3d.bound)
			return;
		h3dt.on = 1;
		h3dt.machine = -1;
		h3dt.phase_clock = h3s.clock;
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
		while (h3dt.machine < h3d.count && (h3d.machines[h3dt.machine].type > 1 ||
			(h3d.machines[h3dt.machine].name < 0 && h3d.machines[h3dt.machine].position_group < 0 &&
			!(h3d.machines[h3dt.machine].radius > 0.0f && !(h3d.machines[h3dt.machine].machine_flags & 1))) ||
			/* (in the structure BSP made now: one in a part not made stands in the void) */
			h3d.machines[h3dt.machine].object == NONE || !h3d.machines[h3dt.machine].moves && h3d.machines[h3dt.machine].type == 0));
		if (h3dt.machine >= h3d.count)
		{
			platform_log("h3 devices: tour: done - passable before %ld, after %ld, still blocked after %ld, not made here %ld", h3dt.passable_before,
				h3dt.passable_after, h3dt.blocked_after, h3dt.not_made);
			h3dt.on = 2;
			return;
		}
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
			at.x = m->place[0] - 4.0f * forward.i, at.y = m->place[1] - 4.0f * forward.j, at.z = m->place[2] + 0.3f;
			object_set_position(unit, &at, NULL, NULL);
			yaw = atan2f(forward.j, forward.i);
			{
				struct player_control *control = player_control_get(0);

				control->desired_angles.yaw = yaw < 0.0f ? yaw + 2.0f * _pi : yaw;
				control->desired_angles.pitch = 0.05f;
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
		h3d.taken[name].segment = h3s.segments;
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
		if (h3d.taken[i].segment != h3s.segments)
		{
			h3d.taken[i].definition = NONE;
			continue;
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
