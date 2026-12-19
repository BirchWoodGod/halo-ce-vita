/*
H3_OBJPHYS.H

port: Halo 3's loose objects as rigid bodies (h3_objphys.c), from the
written Halo 3 behaviour spec work/spec/h3/physics-objects.md (PO-1..PO-16,
the "first builder round"): the level's crates (Halo 3's 'bloc' objects with
a dynamic physics model body: crates, barrels, cones, pallets, stools ...)
fall, slide, tumble and come to rest; damage pushes them by the damage
effect's instantaneous acceleration x the crate's acceleration scale (PO-3);
walkers and vehicles shove them (PO-6); corpses take the full push (PO-10);
weapons on the ground land dead (PO-11).

On a Halo 3 level only. HALO_H3_OBJPHYS=0: none of it (Milestone B.2's
fixed crates, half-pushed corpses, bouncing weapons).

The level's maker (h3_level.c, h3_objphys_make.inc) reads each crate kind's
physics from the map and hands it here as plain numbers (ints and floats
only: the maker's units and the game's are built alike, but nothing here is
a double or a long long).
*/

#ifndef __H3_OBJPHYS_H
#define __H3_OBJPHYS_H

enum
{
	H3_OBJPHYS_SHAPE_BOX = 0,
	H3_OBJPHYS_SHAPE_SPHERE,
	H3_OBJPHYS_SHAPE_CAPSULE,
	/* (a round prop - a barrel, a drum, a cone, a tyre: its box kept for the queries, its contact points two rings about
	box axis cylinder_axis, radius r0 at its - end and r1 at its + end, so it can roll) */
	H3_OBJPHYS_SHAPE_CYLINDER,
	/* (a list of up to three rotated boxes - a barrel, a drum: PO answers Q-OP-7 -: its contact points every box's
	corners, its box (the queries) the bounding box of them all) */
	H3_OBJPHYS_SHAPE_MULTIBOX,
};
enum { H3_OBJPHYS_BOXES_MOST = 3 };

/* one crate kind as the maker read it (object space: the made scenery's
origin and axes, world units, the tag's mass units) */
struct h3_objphys_kind_data
{
	char made_name[64];			/* the made scenery's tag name ("h3\\instances\\object N"; logs) */
	int object_tag;				/* the Halo 3 object's tag index in its map */
	char source[64];			/* the Halo 3 object's short name (logs) */
	int motion_type;			/* the body's motion type (the tag's) */
	int shape;					/* H3_OBJPHYS_SHAPE_... */
	int shape_type;				/* the tag's shape type (logs) */
	float acceleration_scale;	/* obje 0x14 */
	float bounding_radius, bounding_offset[3];
	float mass;
	float centre[3];			/* centre of mass */
	float inertia[3];			/* principal moments about the centre of mass (the tag's diagonal) */
	float friction, restitution, linear_damping, angular_damping;
	/* a box: its centre, axes (rows: its x, y, z in object space) and half extents (convex radius included) */
	float box_centre[3], box_axes[9], half[3];
	/* a sphere (a = b) or capsule: its two end centres and radius */
	float a[3], b[3], radius;
	int box_count;
	float boxes_centre[H3_OBJPHYS_BOXES_MOST][3], boxes_axes[H3_OBJPHYS_BOXES_MOST][9], boxes_half[H3_OBJPHYS_BOXES_MOST][3];
	int cylinder_axis;			/* (H3_OBJPHYS_SHAPE_CYLINDER: the box axis it is round about, 0..2) */
	float r0, r1;
	int pathfinding_free;		/* (logs) */
};

/* the mark on a crate kind's made scenery tag: its object definition's
first unused words (struct _object_definition's unused1, at 0xB0) hold this
and then the kind's number */
#define H3_OBJPHYS_TAG_MAGIC 0x68336F70UL /* 'h3op' */
/* (a crate-block object that does not move - a Forge block, a marker -: blasts pass it, PO-4b) */
#define H3_OBJPHYS_TAG_FIXED_MAGIC 0x68336678UL /* 'h3fx' */
#define H3_OBJPHYS_TAG_MARK_OFFSET 0xB0

/* (h3_level.c's props_find) a level (its map's name) being made: the kinds
of another level forgotten (a level made in parts keeps its kinds) */
void h3_objphys_kinds_clear(char const *level);
/* (h3_level.c's objects_write) a crate kind made as a scenery tag: its
number (the same for the same Halo 3 object again), -1 none */
int h3_objphys_kind_add(struct h3_objphys_kind_data const *kind);
/* (h3_level.c) a global material's friction by its name (PO-8a; an unlisted one 0.85, INFERRED) */
float h3_objphys_material_friction(char const *material);
/* (h3_level.c) whether the maker reads the crates' physics (the switch) */
int h3_objphys_wanted(void);

#endif
