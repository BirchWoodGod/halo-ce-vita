/*
H3_LEVEL_NAV_MESH.INC

(h3_level_nav.inc) The gathered walkable faces made one mesh: overlaps cut,
corners joined, edges split and shared. No level or tag is read here.

navf_add takes the faces (corners counter-clockwise about their normal).
navf_finish then:

- cuts the overlaps (navf_cut): where two faces that face up lie over each
  other, the lower one within NAVF_UNDER of the upper loses the place (there
  is no room to stand on it), and where they are within NAVF_TIE of each
  other the later one does. What is left of a face is cut along the other's
  edges into convex parts.
- cuts the faces along the walls (navf_walls_cut): the gathered upright faces (navf_wall_add) that stand
  in a walker's way over a face - from under NAVF_WALL_LOW over it to past NAVF_WALL_HIGH - cut it along
  the line they stand on, between their ends, so the mesh has an edge under every wall.
- leaves out the faces with no room over them for a walker (navf_close).
- joins the corners (navf_weld): corners at one place across, within a step's
  height of each other (NAVF_STEP: the height of a step's riser that the
  level's own navigation walks up), are one vertex - a plate's corner over
  a floor's, a step's tread over the next. The engine's path code works
  across (x, y) alone, so the mesh has no upright faces: a riser is this
  join of the treads over and under it.
- splits the edges (navf_faces): a vertex that lies on a face's edge becomes
  a corner of that face, and a face of more corners than NAVF_CORNERS is cut
  along its diagonals.
- pairs the edges (navf_edges): an edge from a to b of one face and from b
  to a of another is one edge with a face on each side; any other has none
  on its right - and so has an edge a wall stands on (navf_blocked: a short line across the edge at a
  walker's waist meets a gathered wall): nothing walks across it. The parts too small to stand on are then
  left out.
*/

#define NAVF_CORNERS 8
#define NAVF_RING 64
/* the room the cuts' polygons take */
#define NAVF_CLIP 48
/* corners this near across are one, when no further apart in height than a step's riser */
#define NAVF_WELD 0.012f
#define NAVF_STEP 0.35f
/* a vertex this near an edge splits it */
#define NAVF_ON_EDGE 0.015f
/* a face this far under another, or less, has no room over it; faces this near in height are one floor */
#define NAVF_UNDER 0.5f
#define NAVF_TIE 0.03f
/* a face of less than this (twice its area), or thinner than this, is left out */
#define NAVF_AREA2 0.002f
#define NAVF_WIDTH 0.004f
/* a part of the mesh (faces joined across shared edges) of less than this across is left out */
#define NAVF_PART 1.0f
/* a wall stands in a walker's way over a face when it starts no higher than this over it and ends no lower
than that (over a step's riser, under a walker's head) */
#define NAVF_WALL_LOW 0.45f
#define NAVF_WALL_HIGH 0.55f
/* a wall this long across, or longer, cuts the faces under it; a face is cut where it reaches this far past
the wall's end */
#define NAVF_WALL_LENGTH 0.15f
#define NAVF_WALL_PAST 0.03f
/* an edge is tested this far to each side */
#define NAVF_WALL_REACH 0.15f
/* a walker's room over a place: from over a step's riser to his head */
#define NAVF_ROOM_LOW 0.12f
#define NAVF_ROOM_HIGH 0.65f
/* the faces a level's mesh may come to */
#define NAVF_MOST 300000

struct navf_poly
{
	int count;
	float p[NAVF_CORNERS][3];
	float n[3];
	float d;
	long object;    /* the instance it is of; NONE: the level's */
	long source;    /* the level's surface, or the piece's */
	long v[NAVF_CORNERS];
	float low[3], high[3];
	long stamp;
	boolean dead;
};

/* an upright (or any unwalkable) face in the way */
struct navf_wall
{
	int count;
	float p[NAVF_CORNERS][3];
	float n[3];
	float d;
	float low[3], high[3];
};

/* a face of the finished mesh: its vertices, the edge at each (from that vertex to the next) */
struct navf_face
{
	int count;
	long v[NAVF_CORNERS];
	long e[NAVF_CORNERS];
	long poly;
};

struct navf_edge
{
	long v[2];
	long face[2];      /* left, right (NONE) */
	int slot[2];       /* its place in each face's ring */
	long next;         /* the next edge of its bucket */
};

struct navf
{
	struct navf_poly *polys;
	long count, capacity;
	boolean failed;
	/* the faces by cell, across (x, y): a cell's first entry, the entries */
	long *cell_first;
	long *entry_poly;
	long *entry_next;
	long entry_count, entry_capacity;
	/* the walls, and those of a cell */
	struct navf_wall *walls;
	long wall_count, wall_capacity;
	long *wall_cell_first;
	long *wall_entry_wall;
	long *wall_entry_next;
	long wall_entry_count, wall_entry_capacity;
	/* the vertices, and those of a cell */
	float *vertices;
	long vertex_count, vertex_capacity;
	long *vertex_next;
	long *vertex_first;
	/* the finished faces and edges */
	struct navf_face *faces;
	long face_count, face_capacity;
	struct navf_edge *edges;
	long edge_count, edge_capacity;
	long *edge_first;
	/* (navf_compact) each finished face's plane - its poly's normal and distance - once the working sets
	are let go; NULL: read from the polys */
	float *face_planes;
	/* counts for the log */
	long object_faces, level_faces, closed_faces, cuts, cut_away, welded, split_edges, halved, shared_edges, open_edges;
	long parts, small_parts, small_faces, wall_cuts, blocked_edges, tips, damaged;
	/* (tests) the faces left out for no room over them, written here when set */
	FILE *closed_file;
};

#define NAVF_BUCKETS 65536
#define NAVF_FACE_CELL 2.0f
#define NAVF_VERTEX_CELL 0.5f
#define NAVF_WALL_CELL 1.0f

H3_ALIGN static void navf_free(struct navf *m)
{
	free(m->polys);
	free(m->cell_first);
	free(m->entry_poly);
	free(m->entry_next);
	free(m->walls);
	free(m->wall_cell_first);
	free(m->wall_entry_wall);
	free(m->wall_entry_next);
	free(m->vertices);
	free(m->vertex_next);
	free(m->vertex_first);
	free(m->faces);
	free(m->edges);
	free(m->edge_first);
	free(m->face_planes);
	memset(m, 0, sizeof(*m));
}

/* (h3vita) a finished mesh's working sets - the polys and walls it was cut
from and the cells and buckets that found them, 25 MB on Guardian - let go:
its writing (navf_write) wants only the vertices, the faces, the edges and
each face's plane, which is kept here. Nothing let go if there is no memory
for the planes. HALO_H3_NAV_COMPACT=0: all held to the BSP's writing */
H3_ALIGN static void navf_compact(struct navf *m)
{
	float *planes;
	long i;

	if (getenv("HALO_H3_NAV_COMPACT") && !atoi(getenv("HALO_H3_NAV_COMPACT")))
		return;
	if (m->face_planes || !m->polys || !(planes = malloc((size_t)(m->face_count + 1) * 4 * sizeof(float))))
		return;
	for (i = 0; i < m->face_count; i++)
	{
		struct navf_poly const *poly = &m->polys[m->faces[i].poly];

		memcpy(planes + 4 * i, poly->n, sizeof(poly->n));
		planes[4 * i + 3] = poly->d;
	}
	m->face_planes = planes;
	free(m->polys);
	free(m->cell_first);
	free(m->entry_poly);
	free(m->entry_next);
	free(m->walls);
	free(m->wall_cell_first);
	free(m->wall_entry_wall);
	free(m->wall_entry_next);
	free(m->vertex_next);
	free(m->vertex_first);
	free(m->edge_first);
	m->polys = NULL;
	m->count = m->capacity = 0;
	m->cell_first = m->entry_poly = m->entry_next = NULL;
	m->entry_count = m->entry_capacity = 0;
	m->walls = NULL;
	m->wall_count = m->wall_capacity = 0;
	m->wall_cell_first = m->wall_entry_wall = m->wall_entry_next = NULL;
	m->wall_entry_count = m->wall_entry_capacity = 0;
	m->vertex_next = m->vertex_first = NULL;
	m->edge_first = NULL;
}

H3_ALIGN static unsigned long navf_bucket(long ix, long iy)
{
	return ((unsigned long)ix * 73856093UL ^ (unsigned long)iy * 19349663UL) % NAVF_BUCKETS;
}

H3_ALIGN static void navf_bounds(struct navf_poly *poly)
{
	int k, c;

	for (c = 0; c < 3; c++)
		poly->low[c] = 1e30f, poly->high[c] = -1e30f;
	for (k = 0; k < poly->count; k++)
	{
		for (c = 0; c < 3; c++)
		{
			poly->low[c] = poly->p[k][c] < poly->low[c] ? poly->p[k][c] : poly->low[c];
			poly->high[c] = poly->p[k][c] > poly->high[c] ? poly->p[k][c] : poly->high[c];
		}
	}
}

/* twice a face's area about its normal (over 0: its corners go counter-clockwise seen from the normal's side) */
H3_ALIGN static float navf_area2(float const (*p)[3], int count, float const n[3])
{
	float sum[3] = { 0.0f, 0.0f, 0.0f };
	int k;

	for (k = 0; k < count; k++)
	{
		float const *a = p[k], *b = p[(k + 1) % count];

		sum[0] += (a[1] - p[0][1]) * (b[2] - p[0][2]) - (a[2] - p[0][2]) * (b[1] - p[0][1]);
		sum[1] += (a[2] - p[0][2]) * (b[0] - p[0][0]) - (a[0] - p[0][0]) * (b[2] - p[0][2]);
		sum[2] += (a[0] - p[0][0]) * (b[1] - p[0][1]) - (a[1] - p[0][1]) * (b[0] - p[0][0]);
	}
	return sum[0] * n[0] + sum[1] * n[1] + sum[2] * n[2];
}

/* whether a face is too small or too thin to keep */
H3_ALIGN static boolean navf_sliver(float const (*p)[3], int count, float const n[3])
{
	float area2 = navf_area2(p, count, n), around = 0.0f;
	int k;

	if (count < 3 || area2 < NAVF_AREA2)
		return TRUE;
	for (k = 0; k < count; k++)
	{
		float const *a = p[k], *b = p[(k + 1) % count];

		around += sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
	}
	return area2 < NAVF_WIDTH * around;
}

/* a face put in the cells its extent covers */
H3_ALIGN static void navf_cells_add(struct navf *m, long index)
{
	struct navf_poly const *poly = &m->polys[index];
	long x0 = (long)floorf(poly->low[0] / NAVF_FACE_CELL), x1 = (long)floorf(poly->high[0] / NAVF_FACE_CELL);
	long y0 = (long)floorf(poly->low[1] / NAVF_FACE_CELL), y1 = (long)floorf(poly->high[1] / NAVF_FACE_CELL);
	long x, y;

	if (!m->cell_first)
		return;
	for (x = x0; x <= x1; x++)
	{
		for (y = y0; y <= y1; y++)
		{
			unsigned long bucket = navf_bucket(x, y);

			if (m->entry_count >= m->entry_capacity)
			{
				long capacity = m->entry_capacity ? 2 * m->entry_capacity : 65536;
				long *polys = realloc(m->entry_poly, (size_t)capacity * sizeof(long));
				long *next = polys ? realloc(m->entry_next, (size_t)capacity * sizeof(long)) : NULL;

				if (polys)
					m->entry_poly = polys;
				if (next)
					m->entry_next = next;
				if (!polys || !next)
				{
					m->failed = TRUE;
					return;
				}
				m->entry_capacity = capacity;
			}
			m->entry_poly[m->entry_count] = index;
			m->entry_next[m->entry_count] = m->cell_first[bucket];
			m->cell_first[bucket] = m->entry_count++;
		}
	}
}

/* a face added (its corners counter-clockwise about n; one too small is left out); corners past
NAVF_CORNERS make more faces (a fan) */
H3_ALIGN static void navf_add(struct navf *m, float const (*p)[3], int count, float const n[3], float const *d, long object,
	long source)
{
	struct navf_poly *poly;
	int k;

	if (count > NAVF_CORNERS)
	{
		int start;

		for (start = 1; start < count - 1; start += NAVF_CORNERS - 2)
		{
			float fan[NAVF_CORNERS][3];
			int taken = count - start < NAVF_CORNERS - 1 ? count - start : NAVF_CORNERS - 1;

			memcpy(fan[0], p[0], sizeof(fan[0]));
			memcpy(fan[1], p[start], sizeof(fan[0]) * (size_t)taken);
			navf_add(m, (float const (*)[3])fan, taken + 1, n, d, object, source);
		}
		return;
	}
	/* (a face near upright has no place across: a riser, which the join of its treads stands for) */
	if (m->failed || n[2] <= 0.2f || navf_sliver(p, count, n))
		return;
	if (m->count >= m->capacity)
	{
		long capacity = m->capacity ? 2 * m->capacity : 4096;
		struct navf_poly *polys = realloc(m->polys, (size_t)capacity * sizeof(*polys));

		if (!polys)
		{
			m->failed = TRUE;
			return;
		}
		m->polys = polys;
		m->capacity = capacity;
	}
	poly = &m->polys[m->count];
	memset(poly, 0, sizeof(*poly));
	poly->count = count;
	memcpy(poly->p, p, sizeof(poly->p[0]) * (size_t)count);
	memcpy(poly->n, n, sizeof(poly->n));
	if (d)
		poly->d = *d;
	else
	{
		for (k = 0; k < count; k++)
			poly->d += (p[k][0] * n[0] + p[k][1] * n[1] + p[k][2] * n[2]) / (float)count;
	}
	poly->object = object;
	poly->source = source;
	poly->stamp = NONE;
	navf_bounds(poly);
	navf_cells_add(m, m->count++);
}

/* a wall added (any face nothing walks on: what stands in the way is found among these); corners past
NAVF_CORNERS make more (a fan) */
H3_ALIGN static void navf_wall_add(struct navf *m, float const (*p)[3], int count, float const n[3])
{
	struct navf_wall *wall;
	long x0, x1, y0, y1, x, y;
	int k, c;

	if (count > NAVF_CORNERS)
	{
		int start;

		for (start = 1; start < count - 1; start += NAVF_CORNERS - 2)
		{
			float fan[NAVF_CORNERS][3];
			int taken = count - start < NAVF_CORNERS - 1 ? count - start : NAVF_CORNERS - 1;

			memcpy(fan[0], p[0], sizeof(fan[0]));
			memcpy(fan[1], p[start], sizeof(fan[0]) * (size_t)taken);
			navf_wall_add(m, (float const (*)[3])fan, taken + 1, n);
		}
		return;
	}
	if (m->failed || count < 3 || fabsf(navf_area2(p, count, n)) < 0.0002f)
		return;
	if (m->wall_count >= m->wall_capacity)
	{
		long capacity = m->wall_capacity ? 2 * m->wall_capacity : 8192;
		struct navf_wall *walls = realloc(m->walls, (size_t)capacity * sizeof(*walls));

		if (!walls)
		{
			m->failed = TRUE;
			return;
		}
		m->walls = walls;
		m->wall_capacity = capacity;
	}
	if (!m->wall_cell_first)
	{
		m->wall_cell_first = malloc(NAVF_BUCKETS * sizeof(long));
		if (!m->wall_cell_first)
		{
			m->failed = TRUE;
			return;
		}
		for (x = 0; x < NAVF_BUCKETS; x++)
			m->wall_cell_first[x] = NONE;
	}
	wall = &m->walls[m->wall_count];
	wall->count = count;
	memcpy(wall->p, p, sizeof(wall->p[0]) * (size_t)count);
	memcpy(wall->n, n, sizeof(wall->n));
	wall->d = 0.0f;
	for (c = 0; c < 3; c++)
		wall->low[c] = 1e30f, wall->high[c] = -1e30f;
	for (k = 0; k < count; k++)
	{
		wall->d += (p[k][0] * n[0] + p[k][1] * n[1] + p[k][2] * n[2]) / (float)count;
		for (c = 0; c < 3; c++)
		{
			wall->low[c] = p[k][c] < wall->low[c] ? p[k][c] : wall->low[c];
			wall->high[c] = p[k][c] > wall->high[c] ? p[k][c] : wall->high[c];
		}
	}
	x0 = (long)floorf(wall->low[0] / NAVF_WALL_CELL), x1 = (long)floorf(wall->high[0] / NAVF_WALL_CELL);
	y0 = (long)floorf(wall->low[1] / NAVF_WALL_CELL), y1 = (long)floorf(wall->high[1] / NAVF_WALL_CELL);
	/* (one too far across to be a level's is left out) */
	if (x1 - x0 > 512 || y1 - y0 > 512)
		return;
	for (x = x0; x <= x1; x++)
	{
		for (y = y0; y <= y1; y++)
		{
			unsigned long bucket = navf_bucket(x, y);

			if (m->wall_entry_count >= m->wall_entry_capacity)
			{
				long capacity = m->wall_entry_capacity ? 2 * m->wall_entry_capacity : 65536;
				long *walls = realloc(m->wall_entry_wall, (size_t)capacity * sizeof(long));
				long *next = walls ? realloc(m->wall_entry_next, (size_t)capacity * sizeof(long)) : NULL;

				if (walls)
					m->wall_entry_wall = walls;
				if (next)
					m->wall_entry_next = next;
				if (!walls || !next)
				{
					m->failed = TRUE;
					return;
				}
				m->wall_entry_capacity = capacity;
			}
			m->wall_entry_wall[m->wall_entry_count] = m->wall_count;
			m->wall_entry_next[m->wall_entry_count] = m->wall_cell_first[bucket];
			m->wall_cell_first[bucket] = m->wall_entry_count++;
		}
	}
	m->wall_count++;
}

/* whether the line from a to b meets a wall */
H3_ALIGN static boolean navf_wall_hit(struct navf const *m, float const a[3], float const b[3])
{
	long x0, x1, y0, y1, x, y;
	float low[3], high[3];
	int c;

	if (!m->wall_cell_first)
		return FALSE;
	for (c = 0; c < 3; c++)
	{
		low[c] = a[c] < b[c] ? a[c] : b[c];
		high[c] = a[c] > b[c] ? a[c] : b[c];
	}
	x0 = (long)floorf(low[0] / NAVF_WALL_CELL), x1 = (long)floorf(high[0] / NAVF_WALL_CELL);
	y0 = (long)floorf(low[1] / NAVF_WALL_CELL), y1 = (long)floorf(high[1] / NAVF_WALL_CELL);
	for (x = x0; x <= x1; x++)
	{
		for (y = y0; y <= y1; y++)
		{
			long entry;

			for (entry = m->wall_cell_first[navf_bucket(x, y)]; entry != NONE; entry = m->wall_entry_next[entry])
			{
				struct navf_wall const *wall = &m->walls[m->wall_entry_wall[entry]];
				float da, db, t, at[3];
				int k, front = 0, back = 0;

				if (wall->low[0] > high[0] || wall->high[0] < low[0] || wall->low[1] > high[1] || wall->high[1] < low[1] ||
					wall->low[2] > high[2] || wall->high[2] < low[2])
				{
					continue;
				}
				da = wall->n[0] * a[0] + wall->n[1] * a[1] + wall->n[2] * a[2] - wall->d;
				db = wall->n[0] * b[0] + wall->n[1] * b[1] + wall->n[2] * b[2] - wall->d;
				if ((da > 0.0f) == (db > 0.0f) || da == db)
					continue;
				t = da / (da - db);
				for (c = 0; c < 3; c++)
					at[c] = a[c] + t * (b[c] - a[c]);
				/* (inside: on one side of every edge, whichever way round the wall's corners go) */
				for (k = 0; k < wall->count; k++)
				{
					float const *p = wall->p[k], *q = wall->p[(k + 1) % wall->count];
					float e[3], r[3], side;

					for (c = 0; c < 3; c++)
						e[c] = q[c] - p[c], r[c] = at[c] - p[c];
					side = (e[1] * r[2] - e[2] * r[1]) * wall->n[0] + (e[2] * r[0] - e[0] * r[2]) * wall->n[1] +
						(e[0] * r[1] - e[1] * r[0]) * wall->n[2];
					if (side > 1e-5f)
						front++;
					else if (side < -1e-5f)
						back++;
				}
				if (!front || !back)
					return TRUE;
			}
		}
	}
	return FALSE;
}

/* whether a wall stands on the edge from a to b: at most of three places along it, a line across it at a
walker's waist meets one */
H3_ALIGN static boolean navf_blocked(struct navf const *m, float const a[3], float const b[3])
{
	static float const along[] = { 0.2f, 0.5f, 0.8f }, heights[] = { 0.45f, 0.55f, 0.65f };
	float dx = b[0] - a[0], dy = b[1] - a[1], length = sqrtf(dx * dx + dy * dy);
	int hits = 0;
	unsigned s, h;

	if (!m->wall_count || length < 1e-4f)
		return FALSE;
	for (s = 0; s < sizeof(along) / sizeof(along[0]); s++)
	{
		for (h = 0; h < sizeof(heights) / sizeof(heights[0]); h++)
		{
			float from[3], to[3];

			from[0] = a[0] + along[s] * dx + NAVF_WALL_REACH * dy / length;
			from[1] = a[1] + along[s] * dy - NAVF_WALL_REACH * dx / length;
			to[0] = a[0] + along[s] * dx - NAVF_WALL_REACH * dy / length;
			to[1] = a[1] + along[s] * dy + NAVF_WALL_REACH * dx / length;
			from[2] = to[2] = a[2] + along[s] * (b[2] - a[2]) + heights[h];
			if (navf_wall_hit(m, from, to))
			{
				hits++;
				break;
			}
		}
	}
	return hits >= 2;
}

/* whether a place on a face has something standing in it: no room over it for a walker - a wall met
between his shins and his head */
H3_ALIGN static boolean navf_place_filled(struct navf const *m, float const at[3])
{
	float from[3], to[3];

	from[0] = to[0] = at[0];
	from[1] = to[1] = at[1];
	from[2] = at[2] + NAVF_ROOM_LOW;
	to[2] = at[2] + NAVF_ROOM_HIGH;
	return navf_wall_hit(m, from, to);
}

/* whether a face has something standing in it: its middle, or most of the places between that and its
corners */
H3_ALIGN static boolean navf_filled(struct navf const *m, struct navf_poly const *poly)
{
	float middle[3] = { 0.0f, 0.0f, 0.0f };
	int filled = 0, s, c, k;

	for (k = 0; k < poly->count; k++)
		for (c = 0; c < 3; c++)
			middle[c] += poly->p[k][c] / (float)poly->count;
	for (s = -1; s < poly->count; s++)
	{
		float at[3];

		for (c = 0; c < 3; c++)
			at[c] = s < 0 ? middle[c] : 0.5f * (middle[c] + poly->p[s][c]);
		if (navf_place_filled(m, at))
		{
			if (s < 0)
				return TRUE;
			filled++;
		}
	}
	return 2 * filled > poly->count + 1;
}

/* the faces with no room over them left out (after the cuts: a face's parts each side of a wall
are looked at each for itself) */
H3_ALIGN static void navf_close(struct navf *m)
{
	long i;
	int k;

	for (i = 0; i < m->count; i++)
	{
		struct navf_poly *poly = &m->polys[i];

		if (poly->dead || !navf_filled(m, poly))
			continue;
		poly->dead = TRUE;
		m->closed_faces++;
		if (m->closed_file)
		{
			fprintf(m->closed_file, "%ld %ld %.4f %.4f %.4f %d", poly->object, poly->source, poly->n[0], poly->n[1], poly->n[2], poly->count);
			for (k = 0; k < poly->count; k++)
				fprintf(m->closed_file, " %.4f %.4f %.4f", poly->p[k][0], poly->p[k][1], poly->p[k][2]);
			fprintf(m->closed_file, "\n");
		}
	}
}

/* ---------- the overlaps cut */

/* a convex polygon's part on one side of a line across (a x + b y <= c kept); the corners' heights follow
their edges. Its corner count */
H3_ALIGN static int navf_clip(float const (*in)[3], int count, float a, float b, float c, float (*out)[3])
{
	int k, made = 0;

	for (k = 0; k < count && made < NAVF_CLIP - 1; k++)
	{
		float const *p = in[k], *q = in[(k + 1) % count];
		float fp = a * p[0] + b * p[1] - c, fq = a * q[0] + b * q[1] - c;

		if (fp <= 0.0f)
			memcpy(out[made++], p, sizeof(out[0]));
		if ((fp < 0.0f && fq > 0.0f) || (fp > 0.0f && fq < 0.0f))
		{
			float t = fp / (fp - fq);
			int i;

			for (i = 0; i < 3; i++)
				out[made][i] = p[i] + t * (q[i] - p[i]);
			made++;
		}
	}
	return made;
}

/* a face's height at a place across */
H3_ALIGN static float navf_height(struct navf_poly const *poly, float x, float y)
{
	return (poly->d - poly->n[0] * x - poly->n[1] * y) / poly->n[2];
}

/* whether a face can lose a place to one over it: one facing up */
H3_ALIGN static boolean navf_flat(struct navf_poly const *poly)
{
	return poly->n[2] > 0.7f;
}

/* whether a face takes part in the overlaps at all: a steep one (a bevel, a sloped riser) takes the place
under it from a floor and loses none; one near upright has no place across */
H3_ALIGN static boolean navf_covers(struct navf_poly const *poly)
{
	return poly->n[2] > 0.2f;
}

/* the place across where face b lies over face a (their overlap), b's height over a's from low to high:
the polygon (a's heights), 0 for none */
H3_ALIGN static int navf_overlap(struct navf_poly const *a, struct navf_poly const *b, float low, float high,
	float (*out)[3])
{
	float work[2][NAVF_CLIP][3];
	float hx, hy, h0;
	int count = b->count, k, from = 0;

	memcpy(work[0], b->p, sizeof(b->p[0]) * (size_t)count);
	for (k = 0; k < a->count && count >= 3; k++)
	{
		float const *p = a->p[k], *q = a->p[(k + 1) % a->count];
		float la = q[1] - p[1], lb = -(q[0] - p[0]);

		/* (inside: on the left of a's edge, its corners counter-clockwise) */
		count = navf_clip((float const (*)[3])work[from], count, la, lb, la * p[0] + lb * p[1], work[!from]);
		from = !from;
	}
	/* (b's height over a's: h = hx x + hy y + h0) */
	hx = -b->n[0] / b->n[2] + a->n[0] / a->n[2];
	hy = -b->n[1] / b->n[2] + a->n[1] / a->n[2];
	h0 = b->d / b->n[2] - a->d / a->n[2];
	if (count >= 3)
	{
		count = navf_clip((float const (*)[3])work[from], count, hx, hy, high - h0, work[!from]);
		from = !from;
	}
	if (count >= 3)
	{
		count = navf_clip((float const (*)[3])work[from], count, -hx, -hy, h0 - low, work[!from]);
		from = !from;
	}
	if (count < 3)
		return 0;
	for (k = 0; k < count; k++)
	{
		out[k][0] = work[from][k][0];
		out[k][1] = work[from][k][1];
		out[k][2] = 0.0f;
	}
	{
		static float const up[3] = { 0.0f, 0.0f, 1.0f };

		if (navf_sliver((float const (*)[3])out, count, up))
			return 0;
	}
	return count;
}

/* a face less a convex place across (lost, its corners counter-clockwise): the face dies, what lies
outside the place is added as new faces of its plane */
H3_ALIGN static void navf_subtract(struct navf *m, long index, float const (*lost)[3], int lost_count)
{
	float work[2][NAVF_CLIP][3], part[NAVF_CLIP][3];
	struct navf_poly poly = m->polys[index];
	int count = poly.count, k, i, from = 0;

	memcpy(work[0], poly.p, sizeof(poly.p[0]) * (size_t)count);
	m->polys[index].dead = TRUE;
	m->cuts++;
	for (k = 0; k < lost_count && count >= 3; k++)
	{
		float const *p = lost[k], *q = lost[(k + 1) % lost_count];
		float la = q[1] - p[1], lb = -(q[0] - p[0]), lc = la * p[0] + lb * p[1];
		int outside = navf_clip((float const (*)[3])work[from], count, -la, -lb, -lc, part);

		if (outside >= 3)
		{
			for (i = 0; i < outside; i++)
				part[i][2] = navf_height(&poly, part[i][0], part[i][1]);
			navf_add(m, (float const (*)[3])part, outside, poly.n, &poly.d, poly.object, poly.source);
		}
		count = navf_clip((float const (*)[3])work[from], count, la, lb, lc, work[!from]);
		from = !from;
	}
	m->cut_away++;
}

H3_ALIGN static void navf_cut(struct navf *m)
{
	long *candidates = NULL;
	long candidate_capacity = 0, i;

	m->cell_first = malloc(NAVF_BUCKETS * sizeof(long));
	if (!m->cell_first)
	{
		m->failed = TRUE;
		return;
	}
	for (i = 0; i < NAVF_BUCKETS; i++)
		m->cell_first[i] = NONE;
	for (i = 0; i < m->count; i++)
		navf_cells_add(m, i);
	for (i = 0; i < m->count && !m->failed && m->count < NAVF_MOST; i++)
	{
		long x0, x1, y0, y1, x, y, candidate_count = 0, c;

		if (m->polys[i].dead || !navf_covers(&m->polys[i]))
			continue;
		x0 = (long)floorf(m->polys[i].low[0] / NAVF_FACE_CELL), x1 = (long)floorf(m->polys[i].high[0] / NAVF_FACE_CELL);
		y0 = (long)floorf(m->polys[i].low[1] / NAVF_FACE_CELL), y1 = (long)floorf(m->polys[i].high[1] / NAVF_FACE_CELL);
		for (x = x0; x <= x1; x++)
		{
			for (y = y0; y <= y1; y++)
			{
				long entry;

				for (entry = m->cell_first[navf_bucket(x, y)]; entry != NONE; entry = m->entry_next[entry])
				{
					long j = m->entry_poly[entry];
					struct navf_poly *other = &m->polys[j];
					struct navf_poly const *poly = &m->polys[i];

					if (j <= i || other->dead || other->stamp == i || !navf_covers(other) || other->low[0] >= poly->high[0] ||
						other->high[0] <= poly->low[0] || other->low[1] >= poly->high[1] || other->high[1] <= poly->low[1] ||
						other->low[2] > poly->high[2] + NAVF_UNDER || other->high[2] < poly->low[2] - NAVF_UNDER)
					{
						continue;
					}
					other->stamp = i;
					if (candidate_count >= candidate_capacity)
					{
						long capacity = candidate_capacity ? 2 * candidate_capacity : 1024;
						long *grown = realloc(candidates, (size_t)capacity * sizeof(long));

						if (!grown)
						{
							m->failed = TRUE;
							break;
						}
						candidates = grown;
						candidate_capacity = capacity;
					}
					candidates[candidate_count++] = j;
				}
			}
		}
		for (c = 0; c < candidate_count && !m->failed && !m->polys[i].dead; c++)
		{
			long j = candidates[c];
			float lost[NAVF_CLIP][3];
			int lost_count;

			if (m->polys[j].dead)
				continue;
			/* (the later face under the earlier, or level with it: the later loses the place) */
			lost_count = navf_flat(&m->polys[j]) || navf_flat(&m->polys[i]) ? navf_overlap(&m->polys[i], &m->polys[j], -NAVF_UNDER, NAVF_TIE, lost) : 0;
			if (lost_count)
				navf_subtract(m, j, (float const (*)[3])lost, lost_count);
			/* (the later face over the earlier: the earlier loses it; its parts are looked at in their turn) */
			lost_count = m->polys[j].dead || (!navf_flat(&m->polys[i]) && !navf_flat(&m->polys[j])) ? 0 :
				navf_overlap(&m->polys[i], &m->polys[j], NAVF_TIE, NAVF_UNDER, lost);
			if (lost_count)
				navf_subtract(m, i, (float const (*)[3])lost, lost_count);
		}
	}
	free(candidates);
}

/* ---------- the faces cut along the walls */

/* a part of a face (its corners across) added as a new face of its plane */
H3_ALIGN static void navf_part_add(struct navf *m, struct navf_poly const *poly, float const (*p)[3], int count)
{
	float part[NAVF_CLIP][3];
	int k;

	if (count < 3)
		return;
	for (k = 0; k < count; k++)
	{
		part[k][0] = p[k][0];
		part[k][1] = p[k][1];
		part[k][2] = navf_height(poly, p[k][0], p[k][1]);
	}
	navf_add(m, (float const (*)[3])part, count, poly->n, &poly->d, poly->object, poly->source);
}

H3_ALIGN static void navf_walls_cut(struct navf *m)
{
	long *candidates = NULL;
	long candidate_capacity = 0, w;

	if (!m->cell_first)
		return;
	for (w = 0; w < m->wall_count && !m->failed && m->count < NAVF_MOST; w++)
	{
		struct navf_wall const *wall = &m->walls[w];
		float ax = wall->n[0], ay = wall->n[1], across = sqrtf(ax * ax + ay * ay), tx, ty, c = 0.0f, s0 = 1e30f, s1 = -1e30f;
		long x0, x1, y0, y1, x, y, candidate_count = 0, i;
		int k;

		/* (an upright one, long enough across) */
		if (fabsf(wall->n[2]) > 0.3f || across < 1e-4f)
			continue;
		ax /= across, ay /= across;
		tx = ay, ty = -ax;
		for (k = 0; k < wall->count; k++)
		{
			float s = tx * wall->p[k][0] + ty * wall->p[k][1];

			c += (ax * wall->p[k][0] + ay * wall->p[k][1]) / (float)wall->count;
			s0 = s < s0 ? s : s0;
			s1 = s > s1 ? s : s1;
		}
		if (s1 - s0 < NAVF_WALL_LENGTH)
			continue;
		x0 = (long)floorf((wall->low[0] - 0.02f) / NAVF_FACE_CELL), x1 = (long)floorf((wall->high[0] + 0.02f) / NAVF_FACE_CELL);
		y0 = (long)floorf((wall->low[1] - 0.02f) / NAVF_FACE_CELL), y1 = (long)floorf((wall->high[1] + 0.02f) / NAVF_FACE_CELL);
		for (x = x0; x <= x1; x++)
		{
			for (y = y0; y <= y1; y++)
			{
				long entry;

				for (entry = m->cell_first[navf_bucket(x, y)]; entry != NONE; entry = m->entry_next[entry])
				{
					long j = m->entry_poly[entry];
					struct navf_poly *poly = &m->polys[j];

					if (poly->dead || poly->stamp == -2 - w || poly->low[0] > wall->high[0] + 0.02f || poly->high[0] < wall->low[0] - 0.02f ||
						poly->low[1] > wall->high[1] + 0.02f || poly->high[1] < wall->low[1] - 0.02f ||
						poly->low[2] > wall->high[2] || poly->high[2] + NAVF_WALL_HIGH < wall->low[2] - NAVF_STEP)
					{
						continue;
					}
					poly->stamp = -2 - w;
					if (candidate_count >= candidate_capacity)
					{
						long capacity = candidate_capacity ? 2 * candidate_capacity : 1024;
						long *grown = realloc(candidates, (size_t)capacity * sizeof(long));

						if (!grown)
						{
							m->failed = TRUE;
							break;
						}
						candidates = grown;
						candidate_capacity = capacity;
					}
					candidates[candidate_count++] = j;
				}
			}
		}
		for (i = 0; i < candidate_count && !m->failed; i++)
		{
			struct navf_poly poly = m->polys[candidates[i]];
			float work[2][NAVF_CLIP][3], part[NAVF_CLIP][3];
			float low = 1e30f, high = -1e30f, from = 1e30f, to = -1e30f, chord0 = 1e30f, chord1 = -1e30f, o0, o1, height;
			boolean crosses, cut_from, cut_to;
			int count = poly.count, at = 0, made;

			for (k = 0; k < poly.count; k++)
			{
				float const *p = poly.p[k], *q = poly.p[(k + 1) % poly.count];
				float f = ax * p[0] + ay * p[1] - c, g = ax * q[0] + ay * q[1] - c, s = tx * p[0] + ty * p[1];

				low = f < low ? f : low;
				high = f > high ? f : high;
				from = s < from ? s : from;
				to = s > to ? s : to;
				/* (the line's way through the face: where its edges cross it, and its corners on it) */
				if (fabsf(f) <= 0.02f)
				{
					chord0 = s < chord0 ? s : chord0;
					chord1 = s > chord1 ? s : chord1;
				}
				if ((f < -0.02f && g > 0.02f) || (f > 0.02f && g < -0.02f))
				{
					float t = f / (f - g), cross = s + t * (tx * q[0] + ty * q[1] - s);

					chord0 = cross < chord0 ? cross : chord0;
					chord1 = cross > chord1 ? cross : chord1;
				}
			}
			if (low > 0.02f || high < -0.02f)
				continue;
			crosses = low < -0.02f && high > 0.02f;
			o0 = s0 > chord0 ? s0 : chord0;
			o1 = s1 < chord1 ? s1 : chord1;
			if (o1 - o0 < 0.05f)
				continue;
			/* (in a walker's way over the face there) */
			height = navf_height(&poly, ax * c + tx * 0.5f * (o0 + o1), ay * c + ty * 0.5f * (o0 + o1));
			if (wall->low[2] > height + NAVF_WALL_LOW || wall->high[2] < height + NAVF_WALL_HIGH)
				continue;
			cut_from = o0 > from + NAVF_WALL_PAST;
			cut_to = o1 < to - NAVF_WALL_PAST;
			if (!crosses && !cut_from && !cut_to)
				continue;
			m->polys[candidates[i]].dead = TRUE;
			m->wall_cuts++;
			memcpy(work[0], poly.p, sizeof(poly.p[0]) * (size_t)count);
			/* (what lies before the wall's start along it, and past its end, each a face; between them the face
			is cut along the wall's line when that passes through it) */
			if (cut_from)
			{
				made = navf_clip((float const (*)[3])work[at], count, tx, ty, o0, part);
				navf_part_add(m, &poly, (float const (*)[3])part, made);
				count = navf_clip((float const (*)[3])work[at], count, -tx, -ty, -o0, work[!at]);
				at = !at;
			}
			if (cut_to && count >= 3)
			{
				made = navf_clip((float const (*)[3])work[at], count, -tx, -ty, -o1, part);
				navf_part_add(m, &poly, (float const (*)[3])part, made);
				count = navf_clip((float const (*)[3])work[at], count, tx, ty, o1, work[!at]);
				at = !at;
			}
			if (count >= 3 && crosses)
			{
				made = navf_clip((float const (*)[3])work[at], count, ax, ay, c, part);
				navf_part_add(m, &poly, (float const (*)[3])part, made);
				made = navf_clip((float const (*)[3])work[at], count, -ax, -ay, -c, part);
				navf_part_add(m, &poly, (float const (*)[3])part, made);
			}
			else
				navf_part_add(m, &poly, (float const (*)[3])work[at], count);
		}
	}
	free(candidates);
}

/* ---------- the corners joined */

H3_ALIGN static long navf_vertex(struct navf *m, float const p[3])
{
	long cx = (long)floorf(p[0] / NAVF_VERTEX_CELL), cy = (long)floorf(p[1] / NAVF_VERTEX_CELL), x, y, best = NONE;
	float best_dz = NAVF_STEP;

	for (x = cx - 1; x <= cx + 1; x++)
	{
		for (y = cy - 1; y <= cy + 1; y++)
		{
			long v;

			/* (only the cells the weld's reach touches) */
			if (fabsf(((float)x + 0.5f) * NAVF_VERTEX_CELL - p[0]) > 0.5f * NAVF_VERTEX_CELL + NAVF_WELD ||
				fabsf(((float)y + 0.5f) * NAVF_VERTEX_CELL - p[1]) > 0.5f * NAVF_VERTEX_CELL + NAVF_WELD)
			{
				continue;
			}
			for (v = m->vertex_first[navf_bucket(x, y)]; v != NONE; v = m->vertex_next[v])
			{
				float const *q = m->vertices + 3 * v;
				float dx = q[0] - p[0], dy = q[1] - p[1], dz = fabsf(q[2] - p[2]);

				if (dx * dx + dy * dy <= NAVF_WELD * NAVF_WELD && dz < best_dz)
				{
					best = v;
					best_dz = dz;
				}
			}
		}
	}
	if (best != NONE)
	{
		if (best_dz > 0.0005f)
			m->welded++;
		return best;
	}
	if (m->vertex_count >= m->vertex_capacity)
	{
		long capacity = m->vertex_capacity ? 2 * m->vertex_capacity : 16384;
		float *vertices = realloc(m->vertices, (size_t)capacity * 3 * sizeof(float));
		long *next = vertices ? realloc(m->vertex_next, (size_t)capacity * sizeof(long)) : NULL;

		if (vertices)
			m->vertices = vertices;
		if (next)
			m->vertex_next = next;
		if (!vertices || !next)
		{
			m->failed = TRUE;
			return NONE;
		}
		m->vertex_capacity = capacity;
	}
	memcpy(m->vertices + 3 * m->vertex_count, p, 3 * sizeof(float));
	m->vertex_next[m->vertex_count] = m->vertex_first[navf_bucket(cx, cy)];
	m->vertex_first[navf_bucket(cx, cy)] = m->vertex_count;
	return m->vertex_count++;
}

H3_ALIGN static void navf_weld(struct navf *m)
{
	long i;
	int k;

	m->vertex_first = malloc(NAVF_BUCKETS * sizeof(long));
	if (!m->vertex_first)
	{
		m->failed = TRUE;
		return;
	}
	for (i = 0; i < NAVF_BUCKETS; i++)
		m->vertex_first[i] = NONE;
	for (i = 0; i < m->count && !m->failed; i++)
	{
		struct navf_poly *poly = &m->polys[i];
		int made = 0;

		if (poly->dead)
			continue;
		for (k = 0; k < poly->count && !m->failed; k++)
		{
			long v = navf_vertex(m, poly->p[k]);

			if (made && (v == poly->v[made - 1] || (k == poly->count - 1 && v == poly->v[0])))
				continue;
			poly->v[made++] = v;
		}
		poly->count = made;
		if (made < 3)
			poly->dead = TRUE;
	}
}

/* ---------- the edges split, the faces made */

static float const navf_up[3] = { 0.0f, 0.0f, 1.0f };

H3_ALIGN static float navf_ring_area2(struct navf const *m, long const *ring, int from, int to, int count, float const n[3])
{
	float sum[3] = { 0.0f, 0.0f, 0.0f };
	float const *o = m->vertices + 3 * ring[from];
	int k = from;

	/* (the ring's part from..to, closed by the diagonal back) */
	for (;;)
	{
		int next = k == to ? from : (k + 1) % count;
		float const *a = m->vertices + 3 * ring[k], *b = m->vertices + 3 * ring[next];

		sum[0] += (a[1] - o[1]) * (b[2] - o[2]) - (a[2] - o[2]) * (b[1] - o[1]);
		sum[1] += (a[2] - o[2]) * (b[0] - o[0]) - (a[0] - o[0]) * (b[2] - o[2]);
		sum[2] += (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
		if (k == to)
			break;
		k = next;
	}
	return sum[0] * n[0] + sum[1] * n[1] + sum[2] * n[2];
}

H3_ALIGN static void navf_face_add(struct navf *m, long const *ring, int count, long poly)
{
	struct navf_face *face;

	if (count > NAVF_CORNERS)
	{
		/* (cut along the diagonal that leaves the most on its lesser side, each side a face's corners or as near
		that as may be) */
		long part[NAVF_RING];
		float best = -1.0f;
		int best_from = 0, best_to = 2, from, to, k, n;

		for (from = 0; from < count; from++)
		{
			for (to = from + 2; to < count; to++)
			{
				int one = to - from + 1, other = count - one + 2;
				float a, b, least;

				if (other < 3)
					continue;
				a = navf_ring_area2(m, ring, from, to, count, navf_up);
				b = navf_ring_area2(m, ring, to, from, count, navf_up);
				least = a < b ? a : b;
				/* (a cut that leaves both sides within a face's corners is worth more than a larger lesser side) */
				if (one <= NAVF_CORNERS && other <= NAVF_CORNERS && least > 0.0f)
					least += 1e6f;
				if (least > best)
				{
					best = least;
					best_from = from;
					best_to = to;
				}
			}
		}
		m->halved++;
		for (n = 0, k = best_from; ; k = (k + 1) % count)
		{
			part[n++] = ring[k];
			if (k == best_to)
				break;
		}
		if (best > 0.0f)
			navf_face_add(m, part, n, poly);
		for (n = 0, k = best_to; ; k = (k + 1) % count)
		{
			part[n++] = ring[k];
			if (k == best_from)
				break;
		}
		if (best > 0.0f)
			navf_face_add(m, part, n, poly);
		return;
	}
	/* (a face the engine's path code can walk: counter-clockwise across, not a line) */
	{
		static float const up[3] = { 0.0f, 0.0f, 1.0f };

		if (count < 3 || m->failed || navf_ring_area2(m, ring, 0, count - 1, count, up) < 0.0005f)
			return;
	}
	if (m->face_count >= m->face_capacity)
	{
		long capacity = m->face_capacity ? 2 * m->face_capacity : 8192;
		struct navf_face *faces = realloc(m->faces, (size_t)capacity * sizeof(*faces));

		if (!faces)
		{
			m->failed = TRUE;
			return;
		}
		m->faces = faces;
		m->face_capacity = capacity;
	}
	face = &m->faces[m->face_count++];
	face->count = count;
	memcpy(face->v, ring, (size_t)count * sizeof(long));
	face->poly = poly;
}

H3_ALIGN static void navf_faces(struct navf *m)
{
	long i;

	for (i = 0; i < m->count && !m->failed; i++)
	{
		struct navf_poly const *poly = &m->polys[i];
		long ring[NAVF_RING];
		int count = 0, k;

		if (poly->dead)
			continue;
		for (k = 0; k < poly->count; k++)
		{
			long va = poly->v[k], vb = poly->v[(k + 1) % poly->count];
			float const *a = m->vertices + 3 * va, *b = m->vertices + 3 * vb;
			float dx = b[0] - a[0], dy = b[1] - a[1], length2 = dx * dx + dy * dy;
			long on[NAVF_RING];
			float at[NAVF_RING];
			int on_count = 0, o, s;

			if (count < NAVF_RING)
				ring[count++] = va;
			/* (a riser's upright edges, or an edge of no length across: nothing lies on them) */
			if (length2 > 4.0f * NAVF_WELD * NAVF_WELD)
			{
				long x0 = (long)floorf(((a[0] < b[0] ? a[0] : b[0]) - NAVF_ON_EDGE) / NAVF_VERTEX_CELL);
				long x1 = (long)floorf(((a[0] > b[0] ? a[0] : b[0]) + NAVF_ON_EDGE) / NAVF_VERTEX_CELL);
				long y0 = (long)floorf(((a[1] < b[1] ? a[1] : b[1]) - NAVF_ON_EDGE) / NAVF_VERTEX_CELL);
				long y1 = (long)floorf(((a[1] > b[1] ? a[1] : b[1]) + NAVF_ON_EDGE) / NAVF_VERTEX_CELL);
				float length = sqrtf(length2);
				long x, y;

				for (x = x0; x <= x1; x++)
				{
					for (y = y0; y <= y1; y++)
					{
						long v;

						/* (the cells the edge passes: a cell's middle no further from its line than the cell reaches) */
						{
							float mx = ((float)x + 0.5f) * NAVF_VERTEX_CELL - a[0], my = ((float)y + 0.5f) * NAVF_VERTEX_CELL - a[1];

							if (fabsf(mx * dy - my * dx) / length > 0.75f * NAVF_VERTEX_CELL + NAVF_ON_EDGE)
								continue;
						}
						for (v = m->vertex_first[navf_bucket(x, y)]; v != NONE; v = m->vertex_next[v])
						{
							float const *q = m->vertices + 3 * v;
							float t, off;

							if (v == va || v == vb)
								continue;
							/* (never a corner the face has already: a ring names a corner once) */
							for (o = 0; o < poly->count && poly->v[o] != v; o++)
								;
							if (o < poly->count)
								continue;
							for (o = 0; o < count && ring[o] != v; o++)
								;
							if (o < count)
								continue;
							t = ((q[0] - a[0]) * dx + (q[1] - a[1]) * dy) / length2;
							off = fabsf((q[0] - a[0]) * dy - (q[1] - a[1]) * dx) / length;
							if (off > NAVF_ON_EDGE || t * length < NAVF_WELD || (1.0f - t) * length < NAVF_WELD ||
								fabsf(q[2] - (a[2] + t * (b[2] - a[2]))) > NAVF_STEP)
							{
								continue;
							}
							for (o = 0; o < on_count && on[o] != v; o++)
								;
							if (o < on_count || on_count >= NAVF_RING)
								continue;
							/* (kept in the order they lie along the edge) */
							for (s = on_count; s > 0 && at[s - 1] > t; s--)
							{
								on[s] = on[s - 1];
								at[s] = at[s - 1];
							}
							on[s] = v;
							at[s] = t;
							on_count++;
						}
					}
				}
			}
			for (o = 0; o < on_count && count < NAVF_RING; o++)
			{
				ring[count++] = on[o];
				m->split_edges++;
			}
		}
		/* (a corner twice running: once) */
		{
			int made = 0;

			for (k = 0; k < count; k++)
			{
				if (made && (ring[k] == ring[made - 1] || (k == count - 1 && ring[k] == ring[0])))
					continue;
				ring[made++] = ring[k];
			}
			count = made;
		}
		/* (a corner whose two edges run along each other - the corner before it lies on the edge after it, or
		the one after on the edge before: a tip of no width, which keeps the face's long edge from being the
		edge of the face beside it: left out) */
		{
			boolean again = TRUE;

			while (again && count > 3)
			{
				again = FALSE;
				for (k = 0; k < count && !again; k++)
				{
					float const *before = m->vertices + 3 * ring[(k + count - 1) % count], *at = m->vertices + 3 * ring[k];
					float const *after = m->vertices + 3 * ring[(k + 1) % count];
					int side;

					for (side = 0; side < 2 && !again; side++)
					{
						/* (q on the edge from the corner to r) */
						float const *q = side ? after : before, *r = side ? before : after;
						float dx = r[0] - at[0], dy = r[1] - at[1], length2 = dx * dx + dy * dy, t, off;

						if (length2 < 4.0f * NAVF_WELD * NAVF_WELD)
							continue;
						t = ((q[0] - at[0]) * dx + (q[1] - at[1]) * dy) / length2;
						off = fabsf((q[0] - at[0]) * dy - (q[1] - at[1]) * dx) / sqrtf(length2);
						if (off <= NAVF_ON_EDGE && t > 0.0f && t < 1.0f)
						{
							int o;

							for (o = k; o < count - 1; o++)
								ring[o] = ring[o + 1];
							count--;
							m->tips++;
							again = TRUE;
						}
					}
				}
			}
		}
		navf_face_add(m, ring, count, i);
	}
}

/* ---------- the edges paired */

H3_ALIGN static void navf_edges_pair(struct navf *m)
{
	long f;
	int k;

	if (m->failed)
		return;
	if (!m->edge_first)
		m->edge_first = malloc(NAVF_BUCKETS * sizeof(long));
	if (!m->edge_first)
	{
		m->failed = TRUE;
		return;
	}
	m->edge_count = m->shared_edges = m->blocked_edges = 0;
	for (f = 0; f < NAVF_BUCKETS; f++)
		m->edge_first[f] = NONE;
	for (f = 0; f < m->face_count && !m->failed; f++)
	{
		struct navf_face *face = &m->faces[f];

		for (k = 0; k < face->count; k++)
		{
			long a = face->v[k], b = face->v[(k + 1) % face->count], e;
			unsigned long bucket = navf_bucket(a < b ? a : b, a < b ? b : a);

			/* (the other face's edge from b to a, with nothing on its right yet) */
			for (e = m->edge_first[bucket]; e != NONE; e = m->edges[e].next)
			{
				if (m->edges[e].v[0] == b && m->edges[e].v[1] == a && m->edges[e].face[1] == NONE && m->edges[e].face[0] != f)
					break;
			}
			/* (a wall on it: each face keeps its own edge, nothing on its right) */
			if (e != NONE && navf_blocked(m, m->vertices + 3 * a, m->vertices + 3 * b))
			{
				m->blocked_edges++;
				e = NONE;
			}
			if (e != NONE)
			{
				m->edges[e].face[1] = f;
				m->edges[e].slot[1] = k;
				face->e[k] = e;
				m->shared_edges++;
				continue;
			}
			if (m->edge_count >= m->edge_capacity)
			{
				long capacity = m->edge_capacity ? 2 * m->edge_capacity : 16384;
				struct navf_edge *edges = realloc(m->edges, (size_t)capacity * sizeof(*edges));

				if (!edges)
				{
					m->failed = TRUE;
					return;
				}
				m->edges = edges;
				m->edge_capacity = capacity;
			}
			e = m->edge_count++;
			m->edges[e].v[0] = a;
			m->edges[e].v[1] = b;
			m->edges[e].face[0] = f;
			m->edges[e].face[1] = NONE;
			m->edges[e].slot[0] = k;
			m->edges[e].slot[1] = 0;
			m->edges[e].next = m->edge_first[bucket];
			m->edge_first[bucket] = e;
			face->e[k] = e;
		}
	}
	m->open_edges = m->edge_count - m->shared_edges;
}

H3_ALIGN static long navf_part(long *parent, long face)
{
	while (parent[face] != face)
	{
		parent[face] = parent[parent[face]];
		face = parent[face];
	}
	return face;
}

/* the edges paired; then the faces joined across them into parts, and the parts too small to stand on
(NAVF_PART across: a railing's top, a pipe, a trim no floor joins) left out, and the edges paired again */
H3_ALIGN static void navf_edges(struct navf *m)
{
	long *parent;
	float *area;
	long i, kept = 0;

	navf_edges_pair(m);
	if (m->failed || !m->face_count)
		return;
	parent = malloc((size_t)m->face_count * sizeof(long));
	area = calloc((size_t)m->face_count, sizeof(float));
	if (!parent || !area)
	{
		free(parent);
		free(area);
		m->failed = TRUE;
		return;
	}
	for (i = 0; i < m->face_count; i++)
		parent[i] = i;
	for (i = 0; i < m->edge_count; i++)
	{
		if (m->edges[i].face[1] != NONE)
			parent[navf_part(parent, m->edges[i].face[0])] = navf_part(parent, m->edges[i].face[1]);
	}
	for (i = 0; i < m->face_count; i++)
		area[navf_part(parent, i)] += 0.5f * fabsf(navf_ring_area2(m, m->faces[i].v, 0, m->faces[i].count - 1, m->faces[i].count, navf_up));
	for (i = 0; i < m->face_count; i++)
	{
		long part = navf_part(parent, i);

		if (part == i)
			m->parts++;
		if (area[part] >= NAVF_PART)
			m->faces[kept++] = m->faces[i];
		else if (part == i)
			m->small_parts++;
	}
	free(parent);
	free(area);
	if (kept < m->face_count)
	{
		m->small_faces = m->face_count - kept;
		m->face_count = kept;
		navf_edges_pair(m);
	}
}

/* the gathered faces made the mesh's faces (FALSE: no memory); navf_edges pairs their edges after, once the
rings go the way round the level's do */
H3_ALIGN static boolean navf_finish(struct navf *m)
{
	navf_cut(m);
	if (!m->failed)
		navf_walls_cut(m);
	if (!m->failed)
		navf_close(m);
	if (!m->failed)
		navf_weld(m);
	if (!m->failed)
		navf_faces(m);
	return !m->failed;
}
