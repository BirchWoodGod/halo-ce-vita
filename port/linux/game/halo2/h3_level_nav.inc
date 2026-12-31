/*
H3_LEVEL_NAV.INC

(h3_level.c) The floors of a Halo 3 level's instanced geometry, added to the
level's navigation.

A Halo 3 level's own collision BSP is often only its shell: Blackout's
floors, ramps and walkways are instanced geometry, which this engine places
as scenery and machines with their own collision. The engine's path searches
(source/ai/path.c) and the port's navigation (ai_nav.c, the bots) walk the
level's collision surfaces that its pathfinding flags call walkable, across
the edges they share: an object's top is none of them, so nothing walked
there.

Here, as the level is made, the walkable faces of the placed objects'
collision are gathered in the world, with the level's own walkable surfaces:

- A face is gathered when it faces up as a level's walkable surface does,
  or is a low step's sloped side. An invisible one counts: a level's floor
  is often an invisible collision face under its drawn detail.
- Faces that lie over each other (pieces pushed into each other, a walkway
  laid over a floor, a ramp rising out of one) are cut so that each place
  is one face's: the upper one's where the lower has no room over it.
- Faces are cut along the walls that stand on them, and a part with no
  room over it for a walker (a wall or a ceiling just above it) is left
  out.
- The corners are joined by where they are across, over a step's height: an
  edge that another face's corner lies on is split there, and a face of
  more corners than the engine's surfaces hold is cut in two. Faces that
  meet share an edge, whichever piece they came from, and a step up is the
  shared edge of its treads.

The result is appended to the level's collision surfaces, edges, vertices
and planes, past the level's own. No leaf of the BSP lists them, so no
collision test meets them: they are there for the searches alone. Their
pathfinding flags are walkable and "added" (H3_NAV_ADDED_BIT). The level's
own walkable surfaces keep their flags, for the engine's actors, which
stand on the level's surfaces and search across them as before; the port's
navigation (the bots) walks the added ones alone, the level's own taken by
their copies among them. ai_nav.c finds the added surface under a
point (ai_nav_added_surface), since a ray meets the object or the level's
surface instead.

HALO_H3_NAV_FLOORS=0: none added (as before). HALO_H3_NAV_FLOORS_DUMP=file:
the gathered faces written to it; HALO_H3_NAV_FLOORS_CLOSED_DUMP=file: the
faces left out for no room over them (tests).
*/

/* the pathfinding flags' bit of an added surface (ai_nav.c reads it) */
#define H3_NAV_ADDED_BIT 5

/* the most surfaces, edges and vertices the engine's collision BSP holds (collision_bsp_definitions.h) */
#define NAVF_ENGINE_SURFACES 131072
#define NAVF_ENGINE_EDGES 262144
#define NAVF_ENGINE_VERTICES 131072

#include "h3_level_nav_mesh.inc"

/* a builder BSP's surface: its ring of corners (the BSP's own space) and its plane's normal on its front;
0 for a damaged one */
H3_ALIGN static int navf_surface(struct collision_bsp const *b, long surface, float (*ring)[3], float normal[3],
	unsigned char *flags)
{
	unsigned char const *s = b->arrays[5] + COLLISION_SIZE(b, 5) * surface;
	unsigned long designator = b->large ? read32(s) : (unsigned short)read16(s);
	unsigned long flag = b->large ? 0x80000000UL : 0x8000UL;
	unsigned long none = b->large ? 0xFFFFFFFFUL : 0xFFFFUL;
	unsigned long first = b->large ? read32(s + 4) : (unsigned short)read16(s + 2), edge = first;
	unsigned long plane = designator & (flag - 1);
	unsigned char const *pl;
	int count = 0, c;

	*flags = s[b->large ? 14 : 10];
	if (plane >= (unsigned long)b->counts[1] || first == none)
		return 0;
	pl = b->arrays[1] + 16 * plane;
	for (c = 0; c < 3; c++)
		normal[c] = (designator & flag) ? -readf(pl + 4 * c) : readf(pl + 4 * c);
	do
	{
		unsigned char const *e;
		unsigned long vertex, left, right_surface;
		int right;

		if (edge >= (unsigned long)b->counts[6])
			return 0;
		e = b->arrays[6] + COLLISION_SIZE(b, 6) * edge;
		if (b->large)
		{
			left = read32(e + 16), right_surface = read32(e + 20);
			right = right_surface == (unsigned long)surface;
			vertex = read32(e + 4 * right);
			edge = read32(e + 8 + 4 * right);
		}
		else
		{
			left = (unsigned short)read16(e + 8), right_surface = (unsigned short)read16(e + 10);
			right = right_surface == (unsigned long)surface;
			vertex = (unsigned short)read16(e + 2 * right);
			edge = (unsigned short)read16(e + 4 + 2 * right);
		}
		if ((!right && left != (unsigned long)surface) || vertex >= (unsigned long)b->counts[7] || count >= NAVF_RING)
			return 0;
		for (c = 0; c < 3; c++)
			ring[count][c] = readf(b->arrays[7] + COLLISION_SIZE(b, 7) * vertex + 4 * c);
		count++;
	} while (edge != first);
	return count;
}

/* a surface's ring and normal where it is placed (matrix: an object's; NULL: the level's own); 0 for a
damaged one */
H3_ALIGN static int navf_surface_placed(struct collision_bsp const *b, long surface, float const *matrix,
	float (*ring)[3], float normal[3])
{
	float local[NAVF_RING][3], up[3], length;
	unsigned char flags;
	int count = navf_surface(b, surface, matrix ? local : ring, normal, &flags), k, c;

	if (count < 3 || !matrix)
		return count;
	for (c = 0; c < 3; c++)
		up[c] = normal[0] * matrix[c] + normal[1] * matrix[3 + c] + normal[2] * matrix[6 + c];
	length = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
	if (length < 1e-6f)
		return 0;
	for (c = 0; c < 3; c++)
		normal[c] = up[c] / length;
	for (k = 0; k < count; k++)
		merge_point(matrix, local[k], ring[k]);
	return count;
}

/* a ring's lowest and highest points */
H3_ALIGN static void navf_heights(float const (*ring)[3], int count, float *low, float *high)
{
	int k;

	*low = 1e30f, *high = -1e30f;
	for (k = 0; k < count; k++)
	{
		*low = ring[k][2] < *low ? ring[k][2] : *low;
		*high = ring[k][2] > *high ? ring[k][2] : *high;
	}
}

/* whether a steep surface whose top is at high has a floor at its top, across an edge that reaches it: a
step's riser has its tread there. A steep slope cut into short faces (Valhalla's turret rock, #4468) has
only more of the slope above each, so it is no step. depth: how many more short steep faces of the same
top it looks across (a riser cut in two) */
H3_ALIGN static boolean navf_tread_above(struct collision_bsp const *b, long surface, float const *matrix, float high,
	int depth)
{
	unsigned char const *s = b->arrays[5] + COLLISION_SIZE(b, 5) * surface;
	unsigned long first = b->large ? read32(s + 4) : (unsigned short)read16(s + 2), edge = first;
	int steps = 0;

	if (first >= (unsigned long)b->counts[6])
		return FALSE;
	do
	{
		unsigned char const *e = b->arrays[6] + COLLISION_SIZE(b, 6) * edge;
		unsigned long ends[2], left, right_surface, other;
		float top = -1e30f;
		int right, k;

		if (b->large)
		{
			ends[0] = read32(e), ends[1] = read32(e + 4);
			left = read32(e + 16), right_surface = read32(e + 20);
			right = right_surface == (unsigned long)surface;
			edge = read32(e + 8 + 4 * right);
		}
		else
		{
			ends[0] = (unsigned short)read16(e), ends[1] = (unsigned short)read16(e + 2);
			left = (unsigned short)read16(e + 8), right_surface = (unsigned short)read16(e + 10);
			right = right_surface == (unsigned long)surface;
			edge = (unsigned short)read16(e + 4 + 2 * right);
		}
		other = right ? left : right_surface;
		for (k = 0; k < 2; k++)
		{
			float p[3], w[3];
			int c;

			if (ends[k] >= (unsigned long)b->counts[7])
				return FALSE;
			for (c = 0; c < 3; c++)
				p[c] = readf(b->arrays[7] + COLLISION_SIZE(b, 7) * ends[k] + 4 * c);
			if (matrix)
				merge_point(matrix, p, w);
			else
				memcpy(w, p, sizeof(w));
			top = w[2] > top ? w[2] : top;
		}
		if (top >= high - 0.02f && other < (unsigned long)b->counts[5] && other != (unsigned long)surface)
		{
			float ring[NAVF_RING][3], normal[3], low2, high2;
			int count = navf_surface_placed(b, (long)other, matrix, ring, normal);

			if (count >= 3)
			{
				if (normal[2] > 0.7f)
					return TRUE;
				navf_heights((float const (*)[3])ring, count, &low2, &high2);
				if (depth > 0 && normal[2] > -0.2f && fabsf(high2 - high) <= 0.02f && high2 - low2 <= 0.35f &&
					navf_tread_above(b, (long)other, matrix, high, depth - 1))
				{
					return TRUE;
				}
			}
		}
	} while (edge != first && edge < (unsigned long)b->counts[6] && ++steps < NAVF_RING);
	return FALSE;
}

/* whether a surface of these corners (where it is placed) is walkable by the level's rule
(pathfinding_write): facing up, or a step's riser - steep, at most 0.35 from bottom to top, with a floor
at its top (navf_tread_above). HALO_H3_NAV_RISER_TREAD=0: any short steep face, as before */
H3_ALIGN static boolean navf_walkable(struct collision_bsp const *b, long surface, float const *matrix,
	float const (*ring)[3], int count, float const normal[3])
{
	float low, high;

	if (normal[2] > 0.7f)
		return TRUE;
	if (normal[2] <= -0.2f)
		return FALSE;
	navf_heights(ring, count, &low, &high);
	if (high - low > 0.35f)
		return FALSE;
	return env_float("HALO_H3_NAV_RISER_TREAD", 1.0f) == 0.0f || navf_tread_above(b, surface, matrix, high, 1);
}

struct navf_object
{
	struct collision_bsp const *bsp;
	float const *matrix;
	float low[3], high[3];
	long instance;
};

/* the placed objects with collision (pathfinding_close_objects' own: scenery and machines, not light
fixtures - merged into the level -, not equipment), and their walkable faces gathered.
A multiplayer level's machines stand as the level starts them (h3_campaign_devices.inc): one that starts open,
or an automatic door, is out of the way - not gathered: no wall across its way, and its top no floor -; one that
is shut is gathered whole - a door's panels are a collision BSP each, and with the first alone the others'
places stayed open to the searches, which sent the bots through the shut door */
H3_ALIGN static struct navf_object *navf_objects(struct build *build, long *object_count)
{
	enum { NAVF_MACHINES = 32, NAVF_MACHINE_PARTS = 8 };
	struct navf_object *objects = calloc((size_t)build->instance_count + 1 + NAVF_MACHINES * NAVF_MACHINE_PARTS, sizeof(*objects));
	float machines[NAVF_MACHINES][3];
	boolean machines_shut[NAVF_MACHINES];
	long machine_count, parts_left = NAVF_MACHINES * NAVF_MACHINE_PARTS, i;

	*object_count = 0;
	if (!objects)
		return NULL;
	machine_count = open_machine_places(build, machines, machines_shut, NAVF_MACHINES);
	for (i = 0; i < build->instance_count; i++)
	{
		struct instance const *instance = &build->instances[i];
		struct object_key const *key = instance->key != NONE ? &build->keys[instance->key] : NULL;
		struct collision_bsp const *first;
		long part, parts = 1, d;

		if (!key || !instance->placed || key->slot == NONE || key->outside || key->equipment ||
			slot_group(key->slot) == 'lifi' || !(first = key_collision(build, key)) || !first->counts[7])
		{
			continue;
		}
		for (d = 0; d < machine_count; d++)
		{
			if (fabsf(instance->matrix[9] - machines[d][0]) < 0.05f && fabsf(instance->matrix[10] - machines[d][1]) < 0.05f &&
				fabsf(instance->matrix[11] - machines[d][2]) < 0.05f)
			{
				break;
			}
		}
		if (d < machine_count && !machines_shut[d])
			continue;
		if (d < machine_count && key->prop != NONE)
			parts += MIN(build->props[key->prop].more_collision_count, MIN(parts_left, NAVF_MACHINE_PARTS - 1));
		parts_left -= parts - 1;
		for (part = 0; part < parts; part++)
		{
			struct navf_object *n = &objects[*object_count];
			float low[3] = { 1e30f, 1e30f, 1e30f }, high[3] = { -1e30f, -1e30f, -1e30f };
			unsigned long vertex_size;
			long v;
			int c;

			n->bsp = part ? &build->props[key->prop].more_collision[part - 1] : first;
			if (!n->bsp->counts[7] || !n->bsp->arrays[7] || !n->bsp->counts[5])
				continue;
			vertex_size = COLLISION_SIZE(n->bsp, 7);
			for (v = 0; v < n->bsp->counts[7]; v++)
			{
				for (c = 0; c < 3; c++)
				{
					float x = readf(n->bsp->arrays[7] + vertex_size * v + 4 * c);

					low[c] = x < low[c] ? x : low[c];
					high[c] = x > high[c] ? x : high[c];
				}
			}
			for (c = 0; c < 3; c++)
				n->low[c] = 1e30f, n->high[c] = -1e30f;
			for (v = 0; v < 8; v++)
			{
				float p[3] = { (v & 1) ? high[0] : low[0], (v & 2) ? high[1] : low[1], (v & 4) ? high[2] : low[2] }, w[3];

				merge_point(instance->matrix, p, w);
				for (c = 0; c < 3; c++)
				{
					n->low[c] = w[c] < n->low[c] ? w[c] : n->low[c];
					n->high[c] = w[c] > n->high[c] ? w[c] : n->high[c];
				}
			}
			n->matrix = instance->matrix;
			n->instance = i;
			(*object_count)++;
		}
	}
	return objects;
}

H3_ALIGN static void navf_gather_objects(struct navf *m, struct navf_object const *objects, long object_count)
{
	long o, s;

	for (o = 0; o < object_count && !m->failed; o++)
	{
		struct navf_object const *n = &objects[o];
		float const *x = n->matrix;

		for (s = 0; s < n->bsp->counts[5]; s++)
		{
			float ring[NAVF_RING][3], world[NAVF_RING][3], normal[3], up[3], length;
			unsigned char flags;
			int count = navf_surface(n->bsp, s, ring, normal, &flags), k, c;
			long before = m->count;

			if (count < 3)
			{
				m->damaged++;
				continue;
			}
			for (c = 0; c < 3; c++)
				up[c] = normal[0] * x[c] + normal[1] * x[3 + c] + normal[2] * x[6 + c];
			length = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
			if (length < 1e-6f)
				continue;
			for (c = 0; c < 3; c++)
				up[c] /= length;
			for (k = 0; k < count; k++)
				merge_point(x, ring[k], world[k]);
			/* (what nothing walks on is a wall: in the way of what walks beside it) */
			if (!navf_walkable(n->bsp, s, x, (float const (*)[3])world, count, up))
			{
				navf_wall_add(m, (float const (*)[3])world, count, up);
				continue;
			}
			/* (counter-clockwise about the normal, whichever way the piece's ring goes) */
			if (navf_area2((float const (*)[3])world, count, up) < 0.0f)
			{
				for (k = 0; k < count / 2; k++)
				{
					float t[3];

					memcpy(t, world[k], sizeof(t));
					memcpy(world[k], world[count - 1 - k], sizeof(t));
					memcpy(world[count - 1 - k], t, sizeof(t));
				}
			}
			navf_add(m, (float const (*)[3])world, count, up, NULL, n->instance, s);
			m->object_faces += m->count - before;
		}
	}
}

/* the faces written to a file (tests): a line each - the object (-1 the level's), the source surface, the
normal, the corners */
H3_ALIGN static void navf_dump(struct navf const *m, char const *path)
{
	FILE *file = fopen(path, "w");
	long i;
	int k;

	if (!file)
		return;
	for (i = 0; i < m->count; i++)
	{
		struct navf_poly const *poly = &m->polys[i];

		if (poly->dead)
			continue;
		fprintf(file, "%ld %ld %.4f %.4f %.4f %d", poly->object, poly->source, poly->n[0], poly->n[1], poly->n[2], poly->count);
		for (k = 0; k < poly->count; k++)
			fprintf(file, " %.4f %.4f %.4f", poly->p[k][0], poly->p[k][1], poly->p[k][2]);
		fprintf(file, "\n");
	}
	/* (the walls: object -2) */
	for (i = 0; i < m->wall_count; i++)
	{
		struct navf_wall const *wall = &m->walls[i];

		fprintf(file, "-2 0 %.4f %.4f %.4f %d", wall->n[0], wall->n[1], wall->n[2], wall->count);
		for (k = 0; k < wall->count; k++)
			fprintf(file, " %.4f %.4f %.4f", wall->p[k][0], wall->p[k][1], wall->p[k][2]);
		fprintf(file, "\n");
	}
	fclose(file);
}

/* the level's own walkable surfaces gathered (its BSP as Halo 3 has it; pathfinding_write's rule, and
pathfinding_close_objects': not those an object stands in); which way round a level's ring goes about its
front is counted into winding (over 0: counter-clockwise) */
H3_ALIGN static void navf_gather_level(struct navf *m, struct collision_bsp const *level, long *winding)
{
	long s;

	*winding = 0;
	for (s = 0; s < level->counts[5] && !m->failed; s++)
	{
		float ring[NAVF_RING][3], normal[3], area;
		unsigned char flags;
		int count = navf_surface(level, s, ring, normal, &flags), k;
		long before = m->count;

		if (count < 3)
		{
			m->damaged++;
			continue;
		}
		if (!navf_walkable(level, s, NULL, (float const (*)[3])ring, count, normal))
		{
			navf_wall_add(m, (float const (*)[3])ring, count, normal);
			continue;
		}
		area = navf_area2((float const (*)[3])ring, count, normal);
		*winding += area > 0.0f ? 1 : -1;
		if (area < 0.0f)
		{
			for (k = 0; k < count / 2; k++)
			{
				float t[3];

				memcpy(t, ring[k], sizeof(t));
				memcpy(ring[k], ring[count - 1 - k], sizeof(t));
				memcpy(ring[count - 1 - k], t, sizeof(t));
			}
		}
		navf_add(m, (float const (*)[3])ring, count, normal, NULL, NONE, s);
		m->level_faces += m->count - before;
	}
}

/* the mesh of the level being made, from navf_prepare (before the level's collision is laid out: its
counts are the room that asks for) to navf_write and navf_flags (after) */
static __thread struct navf navf_level;
static __thread boolean navf_level_made;
static __thread boolean navf_level_clockwise;

H3_ALIGN static void navf_forget(void)
{
	navf_free(&navf_level);
	navf_level_made = FALSE;
	memset(collision_nav_extra, 0, sizeof(collision_nav_extra));
}

/* whether the level being made is one whose navigation takes its objects' floors: a multiplayer level
(the campaign's and the menu's are left as they are) */
H3_ALIGN static boolean navf_wanted(struct build *build)
{
	/* (the scenario named by its tag's index: build->scenario is its data's address, which names no tag
	- every level, the campaign's included, took the floors, and a mission's part made on the worker
	took minutes) */
	long scenario = h3_cache_find_tag(build->cache, 'scnr', NULL);
	char const *name = scenario != NONE ? h3_cache_tag_name(build->cache, scenario) : NULL;

	if (env_float("HALO_H3_NAV_FLOORS", 1.0f) == 0.0f || build->menu_level || !name)
		return FALSE;
	return !strstr(name, "levels\\solo\\") && !strstr(name, "levels\\atlas\\") && !strstr(name, "levels\\ui\\");
}

/* (bsp_write, before the level's collision_convert) the mesh made, the room for it asked for */
H3_ALIGN static void navf_prepare(struct build *build, struct collision_bsp const *level)
{
	struct navf *m = &navf_level;
	struct navf_object *objects;
	long object_count, winding = 0, i;

	navf_forget();
	if (!navf_wanted(build) || !level->counts[5])
		return;
	objects = navf_objects(build, &object_count);
	if (!objects)
		return;
	navf_gather_objects(m, objects, object_count);
	if (m->object_faces && !m->failed)
		navf_gather_level(m, level, &winding);
	if (m->object_faces && !m->failed)
	{
		boolean finished;

		navf_level_clockwise = winding < 0;
		if (getenv("HALO_H3_NAV_FLOORS_DUMP"))
			navf_dump(m, getenv("HALO_H3_NAV_FLOORS_DUMP"));
		if (getenv("HALO_H3_NAV_FLOORS_CLOSED_DUMP"))
			m->closed_file = fopen(getenv("HALO_H3_NAV_FLOORS_CLOSED_DUMP"), "w");
		finished = navf_finish(m);
		if (m->closed_file)
		{
			fclose(m->closed_file);
			m->closed_file = NULL;
		}
		if (finished)
		{
			if (navf_level_clockwise)
			{
				for (i = 0; i < m->face_count; i++)
				{
					struct navf_face *face = &m->faces[i];
					int k;

					for (k = 0; k < face->count / 2; k++)
					{
						long v = face->v[k];

						face->v[k] = face->v[face->count - 1 - k];
						face->v[face->count - 1 - k] = v;
					}
				}
			}
			navf_edges(m);
		}
	}
	free(objects);
	/* (two surfaces, three edges and vertices and a plane more: the far side of the open edges) */
	if (!m->failed && m->face_count > 0 &&
		level->counts[5] + m->face_count + 2 <= NAVF_ENGINE_SURFACES &&
		level->counts[6] + m->edge_count + 3 <= NAVF_ENGINE_EDGES &&
		level->counts[7] + m->vertex_count + 3 <= NAVF_ENGINE_VERTICES)
	{
		collision_nav_extra[1] = m->face_count + 1;
		collision_nav_extra[5] = m->face_count + 2;
		collision_nav_extra[6] = m->edge_count + 3;
		collision_nav_extra[7] = m->vertex_count + 3;
		navf_level_made = TRUE;
	}
	platform_log("h3 level: navigation: the objects' floors: %ld faces of %ld objects (%ld more with no room over them) and %ld of the "
		"level's made %ld faces, %ld vertices, %ld edges (%ld shared); %ld cuts where they overlap, %ld corners joined across a step, "
		"%ld edges split, %ld faces halved; %ld walls, %ld cuts along them, %ld edges with one standing on them; %ld parts, %ld of them "
		"too small to stand on left out (%ld faces); %ld surfaces with a damaged ring%s", m->object_faces,
		object_count, m->closed_faces, m->level_faces, m->face_count, m->vertex_count, m->edge_count, m->shared_edges, m->cuts,
		m->welded, m->split_edges, m->halved, m->wall_count, m->wall_cuts, m->blocked_edges, m->parts, m->small_parts, m->small_faces, m->damaged,
		navf_level_made ? "" : m->object_faces ? ": NOT added (no room in the level's collision, or no memory)" : ": none to add");
	if (!navf_level_made)
		navf_forget();
	else
		navf_compact(m);
}

/* (bsp_write, after the level's collision_convert) the mesh written into the room left: the planes, the
vertices, the edges (a face on each side, or the far side's surface), the surfaces */
H3_ALIGN static void navf_write(struct region *r, unsigned long field)
{
	struct navf *m = &navf_level;
	unsigned long planes, surfaces, edges, vertices;
	long plane0 = collision_nav_base[1], surface0 = collision_nav_base[5], edge0 = collision_nav_base[6], vertex0 = collision_nav_base[7];
	long far_plane = plane0 + m->face_count, far_edge = edge0 + m->edge_count, far_vertex = vertex0 + m->vertex_count;
	long i;
	int k;

	if (!navf_level_made || r->b.failed)
		return;
	planes = read32(region_at(r, field + 12 * 1 + 4)) - r->link;
	surfaces = read32(region_at(r, field + 12 * 5 + 4)) - r->link;
	edges = read32(region_at(r, field + 12 * 6 + 4)) - r->link;
	vertices = read32(region_at(r, field + 12 * 7 + 4)) - r->link;
	if ((long)read32(region_at(r, field + 12 * 1)) != plane0 + m->face_count + 1 || (long)read32(region_at(r, field + 12 * 5)) != surface0 + m->face_count + 2 ||
		(long)read32(region_at(r, field + 12 * 6)) != edge0 + m->edge_count + 3 || (long)read32(region_at(r, field + 12 * 7)) != vertex0 + m->vertex_count + 3)
	{
		platform_log("h3 level: navigation: the room left for the objects' floors is not what was asked for: none added");
		navf_forget();
		return;
	}
	for (i = 0; i < m->vertex_count; i++)
	{
		unsigned char *o = region_at(r, vertices + 16 * (unsigned long)(vertex0 + i));

		writef(o, m->vertices[3 * i]);
		writef(o + 4, m->vertices[3 * i + 1]);
		writef(o + 8, m->vertices[3 * i + 2]);
		write32(o + 12, 0xFFFFFFFFUL);
	}
	for (i = 0; i < m->edge_count; i++)
	{
		struct navf_edge const *edge = &m->edges[i];
		struct navf_face const *left = &m->faces[edge->face[0]];
		unsigned char *o = region_at(r, edges + 24 * (unsigned long)(edge0 + i));

		write32(o, (unsigned long)(vertex0 + edge->v[0]));
		write32(o + 4, (unsigned long)(vertex0 + edge->v[1]));
		write32(o + 8, (unsigned long)(edge0 + left->e[(edge->slot[0] + 1) % left->count]));
		write32(o + 16, (unsigned long)(surface0 + 2 + edge->face[0]));
		if (edge->face[1] != NONE)
		{
			struct navf_face const *right = &m->faces[edge->face[1]];

			write32(o + 12, (unsigned long)(edge0 + right->e[(edge->slot[1] + 1) % right->count]));
			write32(o + 20, (unsigned long)(surface0 + 2 + edge->face[1]));
		}
		else
		{
			/* (nothing beyond it: the far side's surface, which no search walks) */
			write32(o + 12, (unsigned long)(edge0 + i));
			write32(o + 20, (unsigned long)surface0);
		}
		for (k = 0; k < 2; k++)
		{
			unsigned char *v = region_at(r, vertices + 16 * (unsigned long)(vertex0 + edge->v[k]));

			if (read32(v + 12) == 0xFFFFFFFFUL)
				write32(v + 12, (unsigned long)(edge0 + i));
		}
	}
	for (i = 0; i < m->face_count; i++)
	{
		struct navf_face const *face = &m->faces[i];
		float const *n = m->face_planes ? m->face_planes + 4 * i : m->polys[face->poly].n;
		float d = m->face_planes ? m->face_planes[4 * i + 3] : m->polys[face->poly].d;
		unsigned char *o = region_at(r, planes + 16 * (unsigned long)(plane0 + i));

		writef(o, n[0]);
		writef(o + 4, n[1]);
		writef(o + 8, n[2]);
		writef(o + 12, d);
		o = region_at(r, surfaces + 12 * (unsigned long)(surface0 + 2 + i));
		write32(o, (unsigned long)(plane0 + i));
		write32(o + 4, (unsigned long)(edge0 + face->e[0]));
		o[8] = 0;
		o[9] = 0xFF;
		write16(o + 10, 0);
	}
	/* the far side: a triangle of its own (the first face's first corners), a surface on its front and one
	on its back, so every edge has a surface on each side as a level's has */
	{
		struct navf_face const *face = &m->faces[0];
		float const *n = m->face_planes ? m->face_planes : m->polys[face->poly].n;
		float d = m->face_planes ? m->face_planes[3] : m->polys[face->poly].d;
		unsigned char *o = region_at(r, planes + 16 * (unsigned long)far_plane);

		writef(o, n[0]);
		writef(o + 4, n[1]);
		writef(o + 8, n[2]);
		writef(o + 12, d);
		for (k = 0; k < 3; k++)
		{
			o = region_at(r, vertices + 16 * (unsigned long)(far_vertex + k));
			writef(o, m->vertices[3 * face->v[k]]);
			writef(o + 4, m->vertices[3 * face->v[k] + 1]);
			writef(o + 8, m->vertices[3 * face->v[k] + 2]);
			write32(o + 12, (unsigned long)(far_edge + k));
			o = region_at(r, edges + 24 * (unsigned long)(far_edge + k));
			write32(o, (unsigned long)(far_vertex + k));
			write32(o + 4, (unsigned long)(far_vertex + (k + 1) % 3));
			write32(o + 8, (unsigned long)(far_edge + (k + 1) % 3));
			write32(o + 12, (unsigned long)(far_edge + (k + 2) % 3));
			write32(o + 16, (unsigned long)surface0);
			write32(o + 20, (unsigned long)(surface0 + 1));
		}
		for (k = 0; k < 2; k++)
		{
			o = region_at(r, surfaces + 12 * (unsigned long)(surface0 + k));
			write32(o, (unsigned long)far_plane | (k ? 0x80000000UL : 0));
			write32(o + 4, (unsigned long)far_edge);
			o[8] = 0;
			o[9] = 0xFF;
			write16(o + 10, 0);
		}
	}
}

/* (bsp_write, after the pathfinding flags are made) the added surfaces walkable and marked added. The
level's own keep their flags: the engine's actors stand on them (a biped's support surface is the level's)
and search across them as before, while the port's navigation walks the added ones alone (ai_nav.c) */
H3_ALIGN static void navf_flags(struct region *r, unsigned long root)
{
	struct navf *m = &navf_level;
	long surface0 = collision_nav_base[5], i;
	unsigned long flags;

	if (!navf_level_made || r->b.failed)
		return;
	if ((long)read32(region_at(r, root + 0x1E4)) == surface0 + m->face_count + 2)
	{
		flags = read32(region_at(r, root + 0x1E4 + 4)) - r->link;
		for (i = 0; i < surface0 + 2; i++)
			region_at(r, flags)[i] &= (unsigned char)~(1 << H3_NAV_ADDED_BIT);
		for (i = 0; i < m->face_count; i++)
			region_at(r, flags)[surface0 + 2 + i] = (1 << 6) | (1 << H3_NAV_ADDED_BIT);
		platform_log("h3 level: navigation: %ld surfaces added to the level's %ld for the navigation's searches (the level's own "
			"walkable ones kept for the engine's actors)", m->face_count, surface0);
	}
	navf_forget();
}
