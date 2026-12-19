/*
H3_OBJPHYS_MAKE.INC (included by h3_level.c)

The object physics round's maker side (h3_objphys.h): a crate kind's physics
read from the map as the level is made - spec h3/physics-objects.md PO-2:
the object's acceleration scale and bounding sphere, its model's physics
model's rigid bodies (motion type, mass, centre of mass, inertia, damping)
and the body's shape (box, sphere, pill, polyhedron as its bounding box,
a list as its first child; friction, restitution).

Layouts (the H3EK's field names, offsets read off the owner's maps; the
vehicles' reader h3_vehicles.c names the same ones):
- obje: 4 bounding radius, 8 bounding offset, 0x14 acceleration scale, 0x34 model;
- hlmt: 0x30 physics model;
- phmo: 0x58 rigid bodies (0xC0: 0 node, 2 region, 4 permutation, 0x1A
  motion type (see OP_BODY_MOTION_TYPE), 0x24/0x28 linear and angular
  damping, 0x58 shape type, 0x5A shape index, 0x60 mass, 0x70 centre of
  mass, 0x80/0x90/0xA0 inertia rows), 0x70 spheres (0xA0: 0xC friction,
  0x10 restitution, 0x40 radius, 0x90 translation), 0x88 pills (0x70: 0x40
  radius, 0x50 bottom, 0x60 top), 0x94 boxes (0xE0: 0x40 radius, 0x50 half
  extents, 0xA0.. rotation rows, 0xD0 translation), 0xAC polyhedra (0xA0:
  0x40 radius, 0x78 four-vector rows, 0x80 vertex count), 0xB8 four
  vectors, 0xDC lists (0x60: 0x38 child count), 0xE8 list shapes (0x20).
*/

enum
{
	OP_OBJE_BOUNDING_RADIUS = 0x4,
	OP_OBJE_BOUNDING_OFFSET = 0x8,
	OP_OBJE_ACCELERATION_SCALE = 0x14,
	OP_OBJE_MODEL = 0x34,
	OP_HLMT_PHYSICS = 0x30,
	OP_PHMO_BODIES = 0x58,
	OP_BODY_SIZE = 0xC0,
	OP_BODY_DAMPING = 0x24,
	OP_BODY_SHAPE = 0x58,
	OP_BODY_MASS = 0x60,
	OP_BODY_CENTER = 0x70,
	OP_BODY_INERTIA = 0x80,
	OP_PHMO_SPHERES = 0x70,
	OP_SPHERE_SIZE = 0xA0,
	OP_SPHERE_TRANSLATION = 0x90,
	OP_PHMO_PILLS = 0x88,
	OP_PILL_SIZE = 0x70,
	OP_PILL_BOTTOM = 0x50,
	OP_PILL_TOP = 0x60,
	OP_PHMO_BOXES = 0x94,
	OP_BOX_SIZE = 0xE0,
	OP_BOX_HALF = 0x50,
	OP_BOX_ROTATION = 0xA0,
	OP_BOX_TRANSLATION = 0xD0,
	OP_PHMO_POLYHEDRA = 0xAC,
	OP_POLYHEDRON_SIZE = 0xA0,
	OP_POLYHEDRON_ROWS = 0x78,
	OP_POLYHEDRON_VERTICES = 0x80,
	OP_PHMO_FOUR_VECTORS = 0xB8,
	OP_FOUR_VECTOR_SIZE = 0x30,
	OP_PHMO_LISTS = 0xDC,
	OP_LIST_SIZE = 0x60,
	OP_LIST_COUNT = 0x38,
	OP_PHMO_LIST_SHAPES = 0xE8,
	OP_LIST_SHAPE_SIZE = 0x20,
	OP_SHAPE_FRICTION = 0xC,
	OP_SHAPE_RESTITUTION = 0x10,
	OP_SHAPE_RADIUS = 0x40,
	/* (the H3EK's shape types) */
	OP_SHAPE_SPHERE = 0,
	OP_SHAPE_PILL = 1,
	OP_SHAPE_BOX = 2,
	OP_SHAPE_POLYHEDRON = 4,
	OP_SHAPE_LIST = 14,
};

/* a rigid body's motion type (the H3EK's enum: sphere, stabilized sphere,
box, stabilized box, keyframed, fixed): its short at 0x1A - read off
Sandtrap's crates (HALO_H3_OBJPHYS_DUMP=1 logs every body's first words):
the CTF flag stand 5 (fixed), crate_packing, the barrels, the stool 2 (box).
Around it: 0x14 the body's bounding sphere radius (crate_packing 0.58),
0x20 the inertia tensor scale (1.0), 0x24 linear damping (0), 0x28 angular
damping (0.05; the small rusty barrel's 3.0, as PO-2 says) */
#define OP_BODY_MOTION_TYPE 0x1A
#define OP_MOTION_DYNAMIC_MOST 3

H3_ALIGN static void objphys_dump_body(struct h3_cache *cache, char const *name, long index, unsigned long at)
{
	char line[512];
	int k, used = 0;

	for (k = 0; k < 0x60 && used < (int)sizeof(line) - 8; k += 2)
		used += snprintf(line + used, sizeof(line) - (size_t)used, "%s%04x", k % 16 ? " " : " | ", (unsigned)h3_cache_read16(cache, at + (unsigned long)k));
	platform_log("h3 objphys: %s body %ld words%s", name, index, line);
}

/* a shape into the kind (object space); FALSE: not a shape read here */
H3_ALIGN static boolean objphys_shape_read(struct h3_cache *cache, unsigned long phmo, short type, short index,
	struct h3_objphys_kind_data *kind, int depth)
{
	long count = 0;
	unsigned long block = 0, at;
	int c;

	kind->shape_type = type;
	if (type == OP_SHAPE_BOX)
	{
		/* (the half extents as the tag gives them: crate_packing's 0.205 x 0.205 x 0.21, PO-2's 0.41 x 0.41 x 0.42; its
		convex radius, 0x40, not added) */
		if (!h3_cache_block(cache, phmo + OP_PHMO_BOXES, OP_BOX_SIZE, &count, &block) || index < 0 || index >= count)
			return FALSE;
		at = block + OP_BOX_SIZE * (unsigned long)index;
		for (c = 0; c < 3; c++)
		{
			kind->half[c] = h3_cache_readf(cache, at + OP_BOX_HALF + 4 * (unsigned long)c);
			kind->box_centre[c] = h3_cache_readf(cache, at + OP_BOX_TRANSLATION + 4 * (unsigned long)c);
			kind->box_axes[c] = h3_cache_readf(cache, at + OP_BOX_ROTATION + 4 * (unsigned long)c);
			kind->box_axes[3 + c] = h3_cache_readf(cache, at + OP_BOX_ROTATION + 0x10 + 4 * (unsigned long)c);
			kind->box_axes[6 + c] = h3_cache_readf(cache, at + OP_BOX_ROTATION + 0x20 + 4 * (unsigned long)c);
		}
		kind->shape = H3_OBJPHYS_SHAPE_BOX;
	}
	else if (type == OP_SHAPE_SPHERE)
	{
		if (!h3_cache_block(cache, phmo + OP_PHMO_SPHERES, OP_SPHERE_SIZE, &count, &block) || index < 0 || index >= count)
			return FALSE;
		at = block + OP_SPHERE_SIZE * (unsigned long)index;
		kind->radius = h3_cache_readf(cache, at + OP_SHAPE_RADIUS);
		for (c = 0; c < 3; c++)
			kind->a[c] = kind->b[c] = h3_cache_readf(cache, at + OP_SPHERE_TRANSLATION + 4 * (unsigned long)c);
		kind->shape = H3_OBJPHYS_SHAPE_SPHERE;
	}
	else if (type == OP_SHAPE_PILL)
	{
		if (!h3_cache_block(cache, phmo + OP_PHMO_PILLS, OP_PILL_SIZE, &count, &block) || index < 0 || index >= count)
			return FALSE;
		at = block + OP_PILL_SIZE * (unsigned long)index;
		kind->radius = h3_cache_readf(cache, at + OP_SHAPE_RADIUS);
		for (c = 0; c < 3; c++)
		{
			kind->a[c] = h3_cache_readf(cache, at + OP_PILL_BOTTOM + 4 * (unsigned long)c);
			kind->b[c] = h3_cache_readf(cache, at + OP_PILL_TOP + 4 * (unsigned long)c);
		}
		kind->shape = H3_OBJPHYS_SHAPE_CAPSULE;
	}
	else if (type == OP_SHAPE_POLYHEDRON)
	{
		/* (PO-16: a polyhedron as its bounding box) */
		unsigned long rows = 0;
		long row_count_all = 0, first_row = 0, q, row_count, vertices, k;
		float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, radius;

		if (!h3_cache_block(cache, phmo + OP_PHMO_POLYHEDRA, OP_POLYHEDRON_SIZE, &count, &block) || index < 0 || index >= count ||
			!h3_cache_block(cache, phmo + OP_PHMO_FOUR_VECTORS, OP_FOUR_VECTOR_SIZE, &row_count_all, &rows))
		{
			return FALSE;
		}
		for (q = 0; q < index; q++)
			first_row += h3_cache_read16(cache, block + OP_POLYHEDRON_SIZE * (unsigned long)q + OP_POLYHEDRON_ROWS);
		at = block + OP_POLYHEDRON_SIZE * (unsigned long)index;
		row_count = h3_cache_read16(cache, at + OP_POLYHEDRON_ROWS);
		vertices = (long)h3_cache_read32(cache, at + OP_POLYHEDRON_VERTICES);
		if (row_count <= 0 || vertices < 4 || vertices > row_count * 4 || first_row + row_count > row_count_all)
			return FALSE;
		radius = h3_cache_readf(cache, at + OP_SHAPE_RADIUS);
		if (!(radius >= 0.0f && radius < 1.0f))
			radius = 0.0f;
		for (k = 0; k < vertices; k++)
		{
			for (c = 0; c < 3; c++)
			{
				float v = h3_cache_readf(cache, rows + OP_FOUR_VECTOR_SIZE * (unsigned long)(first_row + k / 4) + 0x10 * (unsigned long)c +
					4 * (unsigned long)(k % 4));

				lo[c] = MIN(lo[c], v);
				hi[c] = MAX(hi[c], v);
			}
		}
		memset(kind->box_axes, 0, sizeof(kind->box_axes));
		for (c = 0; c < 3; c++)
		{
			kind->box_centre[c] = 0.5f * (lo[c] + hi[c]);
			kind->half[c] = 0.5f * (hi[c] - lo[c]) + radius;
			kind->box_axes[4 * c] = 1.0f;
		}
		kind->shape = H3_OBJPHYS_SHAPE_BOX;
	}
	else if (type == OP_SHAPE_LIST && depth < 2)
	{
		/* (a list: its first child read here - INFERRED stand-in for a multi-shape crate, PO-16's "simple hull") */
		long lists, list_shapes, q, first = 0, children;
		unsigned long lists_at, shapes_at;

		if (!h3_cache_block(cache, phmo + OP_PHMO_LISTS, OP_LIST_SIZE, &lists, &lists_at) || index < 0 || index >= lists ||
			!h3_cache_block(cache, phmo + OP_PHMO_LIST_SHAPES, OP_LIST_SHAPE_SIZE, &list_shapes, &shapes_at))
		{
			return FALSE;
		}
		for (q = 0; q < index; q++)
			first += h3_cache_read16(cache, lists_at + OP_LIST_SIZE * (unsigned long)q + OP_LIST_COUNT);
		children = h3_cache_read16(cache, lists_at + OP_LIST_SIZE * (unsigned long)index + OP_LIST_COUNT);
		for (q = 0; q < children && first + q < list_shapes; q++)
		{
			unsigned long s = shapes_at + OP_LIST_SHAPE_SIZE * (unsigned long)(first + q);

			if (objphys_shape_read(cache, phmo, (short)h3_cache_read16(cache, s), (short)h3_cache_read16(cache, s + 2), kind, depth + 1))
				return TRUE;
		}
		return FALSE;
	}
	else
		return FALSE;
	kind->friction = h3_cache_readf(cache, at + OP_SHAPE_FRICTION);
	kind->restitution = h3_cache_readf(cache, at + OP_SHAPE_RESTITUTION);
	return TRUE;
}

/* a list shape (index) of one to three boxes into the kind's boxes: TRUE made */
H3_ALIGN static boolean objphys_multibox_read(struct h3_cache *cache, unsigned long phmo, short index, struct h3_objphys_kind_data *kind)
{
	long lists, list_shapes, boxes, q, first = 0, children, b;
	unsigned long lists_at, shapes_at, boxes_at;
	float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
	int c, k;

	if (!h3_cache_block(cache, phmo + OP_PHMO_LISTS, OP_LIST_SIZE, &lists, &lists_at) || index < 0 || index >= lists ||
		!h3_cache_block(cache, phmo + OP_PHMO_LIST_SHAPES, OP_LIST_SHAPE_SIZE, &list_shapes, &shapes_at) ||
		!h3_cache_block(cache, phmo + OP_PHMO_BOXES, OP_BOX_SIZE, &boxes, &boxes_at))
	{
		return FALSE;
	}
	for (q = 0; q < index; q++)
		first += h3_cache_read16(cache, lists_at + OP_LIST_SIZE * (unsigned long)q + OP_LIST_COUNT);
	children = h3_cache_read16(cache, lists_at + OP_LIST_SIZE * (unsigned long)index + OP_LIST_COUNT);
	if (children < 1 || children > H3_OBJPHYS_BOXES_MOST || first + children > list_shapes)
		return FALSE;
	for (q = 0; q < children; q++)
	{
		unsigned long s = shapes_at + OP_LIST_SHAPE_SIZE * (unsigned long)(first + q);

		if ((short)h3_cache_read16(cache, s) != OP_SHAPE_BOX || (b = (short)h3_cache_read16(cache, s + 2)) < 0 || b >= boxes)
			return FALSE;
	}
	for (q = 0; q < children; q++)
	{
		unsigned long at = boxes_at + OP_BOX_SIZE * (unsigned long)(short)h3_cache_read16(cache, shapes_at + OP_LIST_SHAPE_SIZE *
			(unsigned long)(first + q) + 2);

		for (c = 0; c < 3; c++)
		{
			kind->boxes_half[q][c] = h3_cache_readf(cache, at + OP_BOX_HALF + 4 * (unsigned long)c);
			kind->boxes_centre[q][c] = h3_cache_readf(cache, at + OP_BOX_TRANSLATION + 4 * (unsigned long)c);
			kind->boxes_axes[q][c] = h3_cache_readf(cache, at + OP_BOX_ROTATION + 4 * (unsigned long)c);
			kind->boxes_axes[q][3 + c] = h3_cache_readf(cache, at + OP_BOX_ROTATION + 0x10 + 4 * (unsigned long)c);
			kind->boxes_axes[q][6 + c] = h3_cache_readf(cache, at + OP_BOX_ROTATION + 0x20 + 4 * (unsigned long)c);
		}
		for (k = 0; k < 8; k++)
		{
			float x = k & 1 ? kind->boxes_half[q][0] : -kind->boxes_half[q][0], y = k & 2 ? kind->boxes_half[q][1] : -kind->boxes_half[q][1];
			float z = k & 4 ? kind->boxes_half[q][2] : -kind->boxes_half[q][2];

			for (c = 0; c < 3; c++)
			{
				float v = kind->boxes_centre[q][c] + kind->boxes_axes[q][c] * x + kind->boxes_axes[q][3 + c] * y + kind->boxes_axes[q][6 + c] * z;

				lo[c] = MIN(lo[c], v);
				hi[c] = MAX(hi[c], v);
			}
		}
	}
	kind->box_count = (int)children;
	memset(kind->box_axes, 0, sizeof(kind->box_axes));
	for (c = 0; c < 3; c++)
	{
		kind->box_centre[c] = 0.5f * (lo[c] + hi[c]);
		kind->half[c] = 0.5f * (hi[c] - lo[c]);
		kind->box_axes[4 * c] = 1.0f;
	}
	kind->shape = H3_OBJPHYS_SHAPE_MULTIBOX;
	kind->shape_type = 214;
	return TRUE;
}

/* a crate kind's physics read (object_tag: the 'bloc' object) and handed to
h3_objphys.c: its kind's number, -1 none (a crate with no dynamic body; a
plant - PO-14: several bodies on more than one node, a later round's) */
H3_ALIGN static int objphys_kind_make(struct build *build, long object_tag, char const *made_name, struct collision_bsp const *collision)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t, h, p;
	struct h3_objphys_kind_data kind;
	long bodies = 0, b;
	unsigned long body = 0;
	boolean dump = getenv("HALO_H3_OBJPHYS_DUMP") && atoi(getenv("HALO_H3_OBJPHYS_DUMP"));
	int c;

	if (!h3_objphys_wanted() || !h3_cache_tag_get(cache, object_tag, &t) || t.group_tag != 'bloc')
		return -1;
	memset(&kind, 0, sizeof(kind));
	snprintf(kind.made_name, sizeof(kind.made_name), "%s", made_name);
	kind.object_tag = (int)object_tag;
	snprintf(kind.source, sizeof(kind.source), "%s", tag_short_name(h3_cache_tag_name(cache, object_tag)));
	kind.acceleration_scale = h3_cache_readf(cache, t.address + OP_OBJE_ACCELERATION_SCALE);
	kind.bounding_radius = h3_cache_readf(cache, t.address + OP_OBJE_BOUNDING_RADIUS);
	for (c = 0; c < 3; c++)
		kind.bounding_offset[c] = h3_cache_readf(cache, t.address + OP_OBJE_BOUNDING_OFFSET + 4 * (unsigned long)c);
	if (!h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + OP_OBJE_MODEL), &h) ||
		!h3_cache_tag_get(cache, h3_cache_reference(cache, h.address + OP_HLMT_PHYSICS), &p) || p.group_tag != 'phmo' ||
		!h3_cache_block(cache, p.address + OP_PHMO_BODIES, OP_BODY_SIZE, &bodies, &body))
	{
		if (dump)
			platform_log("h3 objphys: %s (%s): no physics model", kind.source, made_name);
		return -1;
	}
	/* (PO-14: a plant - bodies on more than one node of its first permutation, joined - is not a loose crate this round) */
	{
		short first_node = -2;
		boolean jointed = FALSE;

		for (b = 0; b < bodies; b++)
		{
			unsigned long at = body + OP_BODY_SIZE * (unsigned long)b;
			short node = (short)h3_cache_read16(cache, at);

			if ((short)h3_cache_read16(cache, at + 4) > 0)
				continue;
			if (first_node == -2)
				first_node = node;
			else if (node != first_node)
				jointed = TRUE;
		}
		if (jointed || !strncmp(kind.source, "plant_", 6))
		{
			if (dump)
				platform_log("h3 objphys: %s (%s): a plant / jointed bodies: left fixed (PO-14)", kind.source, made_name);
			return -1;
		}
	}
	for (b = 0; b < bodies; b++)
	{
		unsigned long at = body + OP_BODY_SIZE * (unsigned long)b;
		short permutation = (short)h3_cache_read16(cache, at + 4);
		short motion = (short)h3_cache_read16(cache, at + OP_BODY_MOTION_TYPE);
		float mass = h3_cache_readf(cache, at + OP_BODY_MASS);

		if (dump)
			objphys_dump_body(cache, kind.source, b, at);
		/* (the first dynamic body of the first permutation: PO-2's crate_packing carries one per permutation, one used) */
		if (kind.mass > 0.0f || permutation > 0 || motion < 0 || motion > OP_MOTION_DYNAMIC_MOST || !(mass > 0.0f && mass < 1.0e6f))
			continue;
		{
			short type = (short)h3_cache_read16(cache, at + OP_BODY_SHAPE), index = (short)h3_cache_read16(cache, at + OP_BODY_SHAPE + 2);

			/* (boxes, spheres and pills as they are; anything else - a polyhedron, a list, a MOPP tree (15) - as the bounding box
			of the object's collision geometry (PO-16's "polyhedra as their bounding box"; INFERRED for lists and MOPPs), else of
			its bounding sphere) */
			if ((type != OP_SHAPE_BOX && type != OP_SHAPE_SPHERE && type != OP_SHAPE_PILL) || !objphys_shape_read(cache, p.address, type, index, &kind, 0))
			{
				float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
				unsigned long vs = collision && collision->large ? 20 : 16;
				long v;

				/* (friction and restitution of the shape all the same, where it reads) */
				objphys_shape_read(cache, p.address, type, index, &kind, 0);
				for (v = 0; collision && collision->arrays[7] && v < collision->counts[7]; v++)
				{
					for (c = 0; c < 3; c++)
					{
						float x = readf(collision->arrays[7] + vs * (unsigned long)v + 4 * (unsigned long)c);

						lo[c] = MIN(lo[c], x);
						hi[c] = MAX(hi[c], x);
					}
				}
				memset(kind.box_axes, 0, sizeof(kind.box_axes));
				for (c = 0; c < 3; c++)
				{
					if (lo[c] > hi[c])
						lo[c] = kind.bounding_offset[c] - 0.58f * kind.bounding_radius, hi[c] = kind.bounding_offset[c] + 0.58f * kind.bounding_radius;
					kind.box_centre[c] = 0.5f * (lo[c] + hi[c]);
					kind.half[c] = MAX(0.02f, 0.5f * (hi[c] - lo[c]));
					kind.box_axes[4 * c] = 1.0f;
				}
				kind.shape = H3_OBJPHYS_SHAPE_BOX;
				kind.shape_type = 100 + type;
				/* (a list of one to three boxes - h_barrel_rusty's three thin boxes turned 0/60/120 deg, drum_55gal's three -:
				each box as the tag places it, so they roll (Q-OP-7's answer); more, or other shapes: the bounding box) */
				if (type == OP_SHAPE_LIST)
					objphys_multibox_read(cache, p.address, index, &kind);
			}
		}
		kind.motion_type = motion;
		kind.mass = mass;
		kind.linear_damping = h3_cache_readf(cache, at + OP_BODY_DAMPING);
		kind.angular_damping = h3_cache_readf(cache, at + OP_BODY_DAMPING + 4);
		for (c = 0; c < 3; c++)
		{
			kind.centre[c] = h3_cache_readf(cache, at + OP_BODY_CENTER + 4 * (unsigned long)c);
			kind.inertia[c] = h3_cache_readf(cache, at + OP_BODY_INERTIA + 0x10 * (unsigned long)c + 4 * (unsigned long)c);
		}
	}
	if (dump)
		platform_log("h3 objphys: %s (%s): scale %.2f bound %.3f (%.3f %.3f %.3f) mass %.1f motion %d shape %d/%d box %.3f %.3f %.3f at %.3f %.3f %.3f"
			" r %.3f a %.3f %.3f %.3f b %.3f %.3f %.3f com %.3f %.3f %.3f I %.3f %.3f %.3f fr %.2f rest %.2f damp %.2f %.2f",
			kind.source, made_name, kind.acceleration_scale, kind.bounding_radius, kind.bounding_offset[0], kind.bounding_offset[1],
			kind.bounding_offset[2], kind.mass, kind.motion_type, kind.shape, kind.shape_type, kind.half[0], kind.half[1], kind.half[2],
			kind.box_centre[0], kind.box_centre[1], kind.box_centre[2], kind.radius, kind.a[0], kind.a[1], kind.a[2], kind.b[0], kind.b[1],
			kind.b[2], kind.centre[0], kind.centre[1], kind.centre[2], kind.inertia[0], kind.inertia[1], kind.inertia[2], kind.friction,
			kind.restitution, kind.linear_damping, kind.angular_damping);
	/* (round props - barrels, drums, cones, tyres, cans, tanks - as a cylinder about the box axis whose other two extents
	agree best, so they roll (audit, distances: as boxes nothing rolled); a cone's top a third as wide. INFERRED by name,
	questions.md Q-OP-7) */
	if (kind.mass > 0.0f && kind.shape == H3_OBJPHYS_SHAPE_BOX && fabsf(kind.box_axes[0]) > 0.99f && fabsf(kind.box_axes[4]) > 0.99f &&
		fabsf(kind.box_axes[8]) > 0.99f)
	{
		static char const *const round[] = { "barrel", "drum", "cone", "tire", "tyre", "propane", "canister", "blitzcan", "keg", "spool", "can_" };
		unsigned r;

		for (r = 0; r < sizeof(round) / sizeof(round[0]); r++)
		{
			if (strstr(kind.source, round[r]))
				break;
		}
		if (r < sizeof(round) / sizeof(round[0]))
		{
			int best = 2, k;
			float best_gap = 1e9f;

			for (k = 0; k < 3; k++)
			{
				float gap = fabsf(kind.half[(k + 1) % 3] - kind.half[(k + 2) % 3]);

				if (gap < best_gap - 1e-4f)
					best_gap = gap, best = k;
			}
			kind.cylinder_axis = best;
			kind.r0 = 0.5f * (kind.half[(best + 1) % 3] + kind.half[(best + 2) % 3]);
			kind.r1 = strstr(kind.source, "cone") ? kind.r0 / 3.0f : kind.r0;
			kind.shape = H3_OBJPHYS_SHAPE_CYLINDER;
		}
	}
	return kind.mass > 0.0f ? h3_objphys_kind_add(&kind) : -1;
}
