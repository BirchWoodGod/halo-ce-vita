/*
H2_JOLT_RAGDOLL.C

port: a dead Halo 2 character's rigid ragdoll, from its physics model in the
player's map. Nothing of Havok's is read or used: the rigid bodies, the solver
and the constraints are Jolt's (MIT), the data the tags', the fields' places
found from the MCC maps' bytes and named by the kit's field order, and what the
limits mean worked out from the data itself (below) and from watching bodies
fall in the tag build and MCC.

The physics model (phmo; a character's is at its biped's model 0x34, its hlmt's
0x20; the Spartan's and the Elite's in shared.map, 200 kg each):
- rigid bodies 0x38, 0xA0 each: node +0, region +2, permutation +4, flags +0x18,
  linear damping +0x24, angular damping +0x28, shape type +0x38 and index +0x3A,
  mass +0x40, centre of mass +0x50, inertia rows +0x60, +0x70, +0x80;
- pills 0x58, 0x60 each: friction +0xC, restitution +0x10, radius +0x38, bottom
  +0x40, top +0x50;
- boxes 0x60, 0xB0 each: friction +0xC, restitution +0x10, half extents +0x40, axes +0x70, +0x80, +0x90, translation +0xA0;
- nodes 0xC8, 0xC each: name +0, parent +6;
- node edges 0x30, 0x18 each (two shorts at +0 MCC fills - 63, 63 on the
  Elite -, then the kit's fields): node a +4, node b +6, constraints +8 (0xC
  each: type +0 - 1 limited hinge, 2 ragdoll -, index +2, friction +8), node a
  material +0x10, node b material +0x14 (the Elite's 9 edges end where its
  first constraint begins: 9 x 0x18);
- ragdoll constraints 0xB8, 0x94 each: node a +4 (the child), node b +6 (the
  parent), each a frame of forward, left, up, position at +0xC, +0x40; twist
  +0x78, cone +0x80, plane +0x88, minimum then maximum, degrees;
- limited hinges 0xE8, 0x84 each: node a +4 (the parent), node b +6 (the child),
  the same frames, limits +0x7C, +0x80, degrees.

Every body of the Spartan and the Elite has the flags "no collisions w/self" and
"only collide w/env", so no part meets another part or another body.

A joint's frame: forward is the bone's way toward the parent, up the axis the
plane limit turns about, left the third. What the data says:
- plane: a turn about up, positive taking forward toward left. The thighs' are
  mirrored (left -90..0, right 0..90: the leg goes out, never across), the head's
  -90..20 (up is the neck's side axis: the chin comes down, the head goes back 20
  degrees);
- cone: a turn about left between its minimum and maximum, the Elite's thighs
  -60..45 on both legs, so it is a range and not a half-angle;
- twist: about forward.
The plane limit held to the cone's largest (a body's limb does not swing further
than its cone either way). Hinge: positive from a's forward to b's about a's up.

Where a body's joint is: the child node's origin at the death, not the frame's
own position: the bones between (the Spartan's spine, spine1, neck and clavicles
have no body: they ride on the pelvis's) are bent by the dying pose, so the tag's
pivot on the parent lies off the child at the death by as much as they are bent.
*/

#include "cseries.h"
#include "real_math.h"
#include "tag_files/tag_groups.h"
#include "h2_cache.h"
#include "h2_biped.h"
#include "h2_jolt_ragdoll.h"
#ifdef HALO_LINUX
#include "h2_level_fast.h"
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h2_player_physics_level(void);

enum
{
	H2JR_MAXIMUM_RIGS = 32,
	H2JR_MAXIMUM_NODES = 128,

	H2JR_BIPED_MODEL = 0x34,
	H2JR_MODEL_PHYSICS = 0x20,
	H2JR_EDGES = 0x30,
	H2JR_EDGE_SIZE = 0x18,
	H2JR_EDGE_CONSTRAINT_SIZE = 0xC,
	H2JR_BODIES = 0x38,
	H2JR_BODY_SIZE = 0xA0,
	H2JR_PILLS = 0x58,
	H2JR_PILL_SIZE = 0x60,
	H2JR_BOXES = 0x60,
	H2JR_BOX_SIZE = 0xB0,
	H2JR_RAGDOLLS = 0xB8,
	H2JR_RAGDOLL_SIZE = 0x94,
	H2JR_NODES = 0xC8,
	H2JR_NODE_SIZE = 0xC,
	H2JR_HINGES = 0xE8,
	H2JR_HINGE_SIZE = 0x84,

	H2JR_FRAME_A = 0x0C,
	H2JR_FRAME_B = 0x40,
	H2JR_FORWARD = 0,
	H2JR_LEFT = 0xC,
	H2JR_UP = 0x18,
};

#define H2JR_RADIANS 0.017453292f

static struct
{
	struct h2_jolt_ragdoll_rig rigs[H2JR_MAXIMUM_RIGS];
	short rig_count;
} h2jr;

static real h2jr_real(struct h2_cache const *cache, unsigned long address)
{
	unsigned long bits = h2_cache_read32(cache, address);
	real value;

	memcpy(&value, &bits, 4);
	return value == value ? value : 0.f;
}

static void h2jr_vector(struct h2_cache const *cache, unsigned long address, real *out)
{
	int c;

	for (c = 0; c < 3; c++)
		out[c] = h2jr_real(cache, address + 4 * (unsigned long)c);
}

static short h2jr_short(struct h2_cache const *cache, unsigned long address)
{
	/* (little end first: an even or odd half of a word) */
	unsigned long word = h2_cache_read32(cache, address & ~3UL);

	return (short)(address & 2 ? word >> 16 : word & 0xFFFF);
}

/* the rig's body on a phmo node, NONE none */
static short h2jr_body_of_node(short const *body_nodes, short count, short node)
{
	short b;

	for (b = 0; b < count; b++)
	{
		if (body_nodes[b] == node)
			return b;
	}
	return NONE;
}

struct h2jr_joint
{
	short child, parent;		/* phmo nodes */
	boolean hinge;
	real parent_axes[6], axes[6];
	real limits[6];
	real friction;
	boolean used;
};

static void h2jr_axes(struct h2_cache const *cache, unsigned long frame, unsigned long first, unsigned long second, real out[6])
{
	h2jr_vector(cache, frame + first, out);
	h2jr_vector(cache, frame + second, out + 3);
}

static boolean h2jr_rig_read(struct h2_cache const *cache, unsigned long phmo, char const *source, struct h2_jolt_ragdoll_rig *rig)
{
	long body_count = 0, pill_count = 0, box_count = 0, node_count = 0, hinge_count = 0, ragdoll_count = 0, edge_count = 0;
	unsigned long bodies, pills, boxes, nodes, hinges, ragdolls, edges;
	struct h2jr_joint joints[H2_JOLT_RAGDOLL_MAXIMUM_BODIES];
	short body_nodes[H2_JOLT_RAGDOLL_MAXIMUM_BODIES];
	struct h2_jolt_ragdoll_body read[H2_JOLT_RAGDOLL_MAXIMUM_BODIES];
	short joint_count = 0, order[H2_JOLT_RAGDOLL_MAXIMUM_BODIES], placed = 0;
	short new_index[H2_JOLT_RAGDOLL_MAXIMUM_BODIES];
	long b, k;

	if (!h2_cache_block(cache, phmo + H2JR_BODIES, H2JR_BODY_SIZE, &body_count, &bodies) || body_count < 2 ||
		body_count > H2_JOLT_RAGDOLL_MAXIMUM_BODIES ||
		!h2_cache_block(cache, phmo + H2JR_NODES, H2JR_NODE_SIZE, &node_count, &nodes) || node_count <= 0 || node_count > H2JR_MAXIMUM_NODES ||
		!h2_cache_block(cache, phmo + H2JR_PILLS, H2JR_PILL_SIZE, &pill_count, &pills) ||
		!h2_cache_block(cache, phmo + H2JR_BOXES, H2JR_BOX_SIZE, &box_count, &boxes) ||
		!h2_cache_block(cache, phmo + H2JR_RAGDOLLS, H2JR_RAGDOLL_SIZE, &ragdoll_count, &ragdolls) ||
		!h2_cache_block(cache, phmo + H2JR_HINGES, H2JR_HINGE_SIZE, &hinge_count, &hinges) ||
		!h2_cache_block(cache, phmo + H2JR_EDGES, H2JR_EDGE_SIZE, &edge_count, &edges))
	{
		return FALSE;
	}
	memset(read, 0, sizeof(read));
	for (b = 0; b < body_count; b++)
	{
		struct h2_jolt_ragdoll_body *out = &read[b];
		unsigned long at = bodies + H2JR_BODY_SIZE * (unsigned long)b, shape;
		short node = h2jr_short(cache, at), type = h2jr_short(cache, at + 0x38), index = h2jr_short(cache, at + 0x3A);
		int c, r;

		if (node < 0 || node >= node_count)
			return FALSE;
		body_nodes[b] = node;
		if (!h2_cache_string(cache, h2_cache_read32(cache, nodes + H2JR_NODE_SIZE * (unsigned long)node), out->node_name, sizeof(out->node_name)))
			return FALSE;
		out->mass = h2jr_real(cache, at + 0x40);
		if (!(out->mass > 0.f))
			return FALSE;
		out->linear_damping = h2jr_real(cache, at + 0x24);
		out->angular_damping = h2jr_real(cache, at + 0x28);
		h2jr_vector(cache, at + 0x50, out->centre);
		for (r = 0; r < 3; r++)
		{
			for (c = 0; c < 3; c++)
				out->inertia[3 * r + c] = h2jr_real(cache, at + 0x60 + 0x10 * (unsigned long)r + 4 * (unsigned long)c);
		}
		if (type == 1 && index >= 0 && index < pill_count)
		{
			shape = pills + H2JR_PILL_SIZE * (unsigned long)index;
			out->radius = h2jr_real(cache, shape + 0x38);
			h2jr_vector(cache, shape + 0x40, out->bottom);
			h2jr_vector(cache, shape + 0x50, out->top);
			if (!(out->radius > 0.001f))
				return FALSE;
		}
		else if (type == 2 && index >= 0 && index < box_count)
		{
			shape = boxes + H2JR_BOX_SIZE * (unsigned long)index;
			out->box = TRUE;
			h2jr_vector(cache, shape + 0x40, out->half);
			h2jr_vector(cache, shape + 0x70, &out->box_axes[0]);
			h2jr_vector(cache, shape + 0x80, &out->box_axes[3]);
			h2jr_vector(cache, shape + 0x90, &out->box_axes[6]);
			h2jr_vector(cache, shape + 0xA0, out->box_centre);
		}
		else
		{
			platform_log("h2 ragdolls: %s: a body of shape %d: no rig", source, (int)type);
			return FALSE;
		}
		out->friction = h2jr_real(cache, shape + 0xC);
		out->restitution = h2jr_real(cache, shape + 0x10);
	}
	memset(joints, 0, sizeof(joints));
	for (k = 0; k < ragdoll_count + hinge_count && joint_count < H2_JOLT_RAGDOLL_MAXIMUM_BODIES; k++)
	{
		boolean hinge = k >= ragdoll_count;
		unsigned long entry = hinge ? hinges + H2JR_HINGE_SIZE * (unsigned long)(k - ragdoll_count) : ragdolls + H2JR_RAGDOLL_SIZE * (unsigned long)k;
		short a = h2jr_short(cache, entry + 4), b_node = h2jr_short(cache, entry + 6);
		struct h2jr_joint *joint = &joints[joint_count];

		joint->hinge = hinge;
		if (hinge)
		{
			/* (a the parent: its up the axis, its forward the angle's zero) */
			joint->parent = a;
			joint->child = b_node;
			h2jr_axes(cache, entry + H2JR_FRAME_A, H2JR_UP, H2JR_FORWARD, joint->parent_axes);
			h2jr_axes(cache, entry + H2JR_FRAME_B, H2JR_UP, H2JR_FORWARD, joint->axes);
			joint->limits[0] = h2jr_real(cache, entry + 0x7C) * H2JR_RADIANS;
			joint->limits[1] = h2jr_real(cache, entry + 0x80) * H2JR_RADIANS;
		}
		else
		{
			real twist_low = h2jr_real(cache, entry + 0x78), twist_high = h2jr_real(cache, entry + 0x7C);
			real cone_low = h2jr_real(cache, entry + 0x80), cone_high = h2jr_real(cache, entry + 0x84);
			real plane_low = h2jr_real(cache, entry + 0x88), plane_high = h2jr_real(cache, entry + 0x8C);
			real reach = fabsf(cone_low) > fabsf(cone_high) ? fabsf(cone_low) : fabsf(cone_high);

			/* (b the parent) */
			joint->parent = b_node;
			joint->child = a;
			h2jr_axes(cache, entry + H2JR_FRAME_B, H2JR_FORWARD, H2JR_LEFT, joint->parent_axes);
			h2jr_axes(cache, entry + H2JR_FRAME_A, H2JR_FORWARD, H2JR_LEFT, joint->axes);
			joint->limits[0] = twist_low * H2JR_RADIANS;
			joint->limits[1] = twist_high * H2JR_RADIANS;
			joint->limits[2] = cone_low * H2JR_RADIANS;
			joint->limits[3] = cone_high * H2JR_RADIANS;
			joint->limits[4] = (plane_low < -reach ? -reach : plane_low) * H2JR_RADIANS;
			joint->limits[5] = (plane_high > reach ? reach : plane_high) * H2JR_RADIANS;
		}
		joint_count++;
	}
	/* (a joint's friction: its node edge's constraint) */
	for (k = 0; k < edge_count; k++)
	{
		unsigned long edge = edges + H2JR_EDGE_SIZE * (unsigned long)k, entries;
		long count = 0, c;

		if (!h2_cache_block(cache, edge + 8, H2JR_EDGE_CONSTRAINT_SIZE, &count, &entries))
			continue;
		for (c = 0; c < count; c++)
		{
			unsigned long entry = entries + H2JR_EDGE_CONSTRAINT_SIZE * (unsigned long)c;
			short type = h2jr_short(cache, entry), index = h2jr_short(cache, entry + 2);
			short j = type == 2 ? index : (type == 1 ? (short)(ragdoll_count + index) : NONE);

			if (j >= 0 && j < joint_count)
				joints[j].friction = h2jr_real(cache, entry + 8);
		}
	}
	/* (the bodies from the root out, by the joints: the root the one no joint
	has as a child) */
	for (b = 0; b < body_count; b++)
	{
		short j;

		for (j = 0; j < joint_count && joints[j].child != body_nodes[b]; j++)
			;
		if (j == joint_count)
		{
			if (placed)
			{
				platform_log("h2 ragdolls: %s: more than one root: no rig", source);
				return FALSE;
			}
			order[placed++] = (short)b;
			read[b].parent = NONE;
		}
	}
	if (!placed)
		return FALSE;
	{
		short at;

		for (at = 0; at < placed; at++)
		{
			short j;

			for (j = 0; j < joint_count; j++)
			{
				struct h2jr_joint *joint = &joints[j];
				short child;

				if (joint->used || joint->parent != body_nodes[order[at]])
					continue;
				child = h2jr_body_of_node(body_nodes, (short)body_count, joint->child);
				if (child == NONE || placed >= H2_JOLT_RAGDOLL_MAXIMUM_BODIES)
					continue;
				joint->used = TRUE;
				read[child].parent = order[at];
				read[child].joint = joint->hinge ? 1 : 2;
				memcpy(read[child].parent_axes, joint->parent_axes, sizeof(joint->parent_axes));
				memcpy(read[child].axes, joint->axes, sizeof(joint->axes));
				memcpy(read[child].limits, joint->limits, sizeof(joint->limits));
				read[child].joint_friction = joint->friction;
				order[placed++] = child;
			}
		}
	}
	if (placed != body_count)
	{
		platform_log("h2 ragdolls: %s: %d of %ld bodies joined: no rig", source, (int)placed, body_count);
		return FALSE;
	}
	for (b = 0; b < body_count; b++)
		new_index[order[b]] = (short)b;
	memset(rig, 0, sizeof(*rig));
	snprintf(rig->source, sizeof(rig->source), "%s", source);
	rig->body_count = (short)body_count;
	for (b = 0; b < body_count; b++)
	{
		rig->bodies[b] = read[order[b]];
		rig->bodies[b].parent = read[order[b]].parent == NONE ? NONE : new_index[read[order[b]].parent];
	}
	return TRUE;
}

static boolean h2jr_read_character(struct h2_cache *cache, char const *path, char const *source)
{
	long tag = h2_cache_tag_find(cache, 'bipd', path);
	struct h2_cache_tag biped, model, physics;
	long model_index, physics_index;

	if (tag == NONE || !h2_cache_tag_get(cache, tag, &biped) || !biped.address || h2jr.rig_count >= H2JR_MAXIMUM_RIGS)
		return FALSE;
	model_index = h2_cache_reference(cache, biped.address + H2JR_BIPED_MODEL);
	if (model_index == NONE || !h2_cache_tag_get(cache, model_index, &model) || !model.address)
		return FALSE;
	physics_index = h2_cache_reference(cache, model.address + H2JR_MODEL_PHYSICS);
	if (physics_index == NONE || !h2_cache_tag_get(cache, physics_index, &physics) || !physics.address)
		return FALSE;
	if (!h2jr_rig_read(cache, physics.address, source, &h2jr.rigs[h2jr.rig_count]))
		return FALSE;
	{
		struct h2_jolt_ragdoll_rig const *rig = &h2jr.rigs[h2jr.rig_count];
		real mass = 0.f;
		short b;

		for (b = 0; b < rig->body_count; b++)
			mass += rig->bodies[b].mass;
		platform_log("h2 ragdolls: %s: %d bodies, %.1f kg (%s)", source, (int)rig->body_count, (double)mass, h2_cache_tag_name(cache, physics_index));
	}
	h2jr.rig_count++;
	return TRUE;
}

void h2_jolt_ragdoll_map_loaded(struct h2_cache *cache, struct h2_cache *shared)
{
	short s;

	h2jr.rig_count = 0;
	for (s = 0; h2_bipeds_source_name(s); s++)
	{
		char const *name = h2_bipeds_source_name(s), *path = h2_bipeds_source_path(s);

		if (!path)
			continue;
		if ((shared && h2jr_read_character(shared, path, name)) || (cache && h2jr_read_character(cache, path, name)))
			continue;
	}
}

boolean h2_jolt_ragdolls_enabled(void)
{
#ifdef HALO_JOLT
	static int on = -1;

	if (on < 0)
	{
		char const *own = getenv("HALO_H2_JOLT_RAGDOLLS");

		/* (on the PC; the Vita's cost is not measured: only by the variable) */
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
		on = own && atoi(own) != 0;
#else
		on = !(own && atoi(own) == 0);
#endif
		if (on)
			platform_log("h2 ragdolls: rigid ragdolls on Jolt");
	}
	return on > 0 && h2_player_physics_level_fast();
#else
	return FALSE;
#endif
}

struct h2_jolt_ragdoll_rig const *h2_jolt_ragdoll_rig_of(long definition_index)
{
	char const *name = tag_get_name(definition_index);
	char source[32];
	char const *at, *end;
	short r;
	size_t length;

	if (!name || strncmp(name, "h2\\characters\\", 14))
		return NULL;
	at = name + 14;
	end = strchr(at, '\\');
	if (!end)
		return NULL;
	length = (size_t)(end - at);
	if (length > 3 && !memcmp(end - 3, "_mp", 3))
		length -= 3;
	if (length >= sizeof(source))
		return NULL;
	memcpy(source, at, length);
	source[length] = 0;
	for (r = 0; r < h2jr.rig_count; r++)
	{
		if (!strcmp(h2jr.rigs[r].source, source))
			return &h2jr.rigs[r];
	}
	return NULL;
}
