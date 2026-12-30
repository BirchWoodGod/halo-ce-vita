/*
MADE_BIND.H - a made level's tables, kept as data and put back (the bind)

A level made ahead (on a PC, or on the Vita for itself) is loaded without its make: the tag image (h3_level.c's
<level>.h3level) gives the tags and the virtual file, and the bind (<level>.h3bind) gives the static tables - and the
memory they point to - that the make filled and the game reads after it. A unit that owns such a table says how it is
laid out (a made_bind_layout: its fields in order, each a kind below) and binds it in its own bind function, which runs
both ways: on the make's end (writing: the table's fields as data) and on a load with no make (reading: the table as
the make left it).

The data is the same on every build: a field is written by its kind, never as the build lays it out - a long as 4 bytes,
a wide character as 4, a pointer only as whether it is set (the unit binds what it points to itself, made_bind_heap) -
and a run of plain fields (chars, shorts, ints, floats, doubles, and structures of them: the same bytes on a 32-bit
ARM and a 64-bit PC) as its bytes. A layout check (made_bind_layout_check) refuses a layout whose fields leave a hole
in the structure, so a field added to a bound structure must be added to its layout.

Reading is all or none: each table is read into a copy of itself (its skipped fields the load's own), what it points to
into memory of its own; the copies are put in place only when every record was read (made_bind_commit). Not title-bound:
the container (records of a name, a layout signature, a count and data; pack_record.h's footer) is for any title's made
level - Halo 2's made level's tables would be bound the same way, with units of their own.
*/

#ifndef __MADE_BIND_H
#define __MADE_BIND_H

#include <stddef.h>

enum made_bind_kind
{
	MADE_BIND_BYTES,       /* plain data: its bytes as they are */
	MADE_BIND_LONG,        /* long(s), 4 bytes each, sign-extended back */
	MADE_BIND_ULONG,       /* unsigned long(s) */
	MADE_BIND_WCHAR,       /* wide character(s), 4 bytes each */
	MADE_BIND_POINTER,     /* pointer(s): whether set; read back NULL (the unit binds what it points to) */
	MADE_BIND_SKIP,        /* not kept: the load's own (a lock, a cache filled on first use) */
	MADE_BIND_NEST         /* structure(s) of another layout */
};

struct made_bind_layout;

struct made_bind_field
{
	char const *name;
	unsigned long at, size, align;
	int kind;
	struct made_bind_layout const *nest;
};

struct made_bind_layout
{
	char const *name;
	unsigned long size, align, field_count;
	struct made_bind_field const *fields;
};

/* a field of structure type T (f its member: a name, or a path such as a.b), and a structure's layout */
#define MADE_BIND_FIELD(T, f, kind) \
	{ #f, (unsigned long)offsetof(T, f), (unsigned long)sizeof(((T *)0)->f), (unsigned long)__alignof__(((T *)0)->f), kind, NULL }
#define MADE_BIND_NESTED(T, f, layout) \
	{ #f, (unsigned long)offsetof(T, f), (unsigned long)sizeof(((T *)0)->f), (unsigned long)__alignof__(((T *)0)->f), MADE_BIND_NEST, \
		&(layout) }
/* the fields from first to last (both T's members, in that order) as their bytes: a run of plain fields (or a run not
kept, MADE_BIND_SKIPPED) */
#define MADE_BIND_RUN_AS(T, first, last, kind) \
	{ #first ".." #last, (unsigned long)offsetof(T, first), (unsigned long)(offsetof(T, last) + sizeof(((T *)0)->last) - offsetof(T, first)), \
		(unsigned long)__alignof__(((T *)0)->first), kind, NULL }
#define MADE_BIND_RUN(T, first, last) MADE_BIND_RUN_AS(T, first, last, MADE_BIND_BYTES)
#define MADE_BIND_SKIPPED(T, first, last) MADE_BIND_RUN_AS(T, first, last, MADE_BIND_SKIP)
#define MADE_BIND_LAYOUT(T, fields) \
	{ #T, (unsigned long)sizeof(T), (unsigned long)__alignof__(T), (unsigned long)(sizeof(fields) / sizeof((fields)[0])), fields }

struct made_bind;

/* whether the bind writes (the make's end) or reads (a load with no make) */
int made_bind_writing(struct made_bind const *bind);
/* a static table of count structures of layout: written, or read into its copy. What the unit reads of the table
after this (counts, to bind what it points to) it reads from the pointer returned - the table itself when writing, its
copy when reading -; NULL: the bind failed (nothing more is done; the load makes the level) */
void *made_bind_table(struct made_bind *bind, char const *name, void *table, struct made_bind_layout const *layout,
	unsigned long count);
/* a table or a variable of plain data (no pointers, wide characters or sizes that differ between builds; a long is 4
bytes on every build of these files, tools/lp64_rewrite.py): its size bytes as they are */
void *made_bind_plain(struct made_bind *bind, char const *name, void *table, unsigned long size);
#define MADE_BIND_PLAIN(bind, variable) made_bind_plain(bind, #variable, &(variable), (unsigned long)sizeof(variable))
/* what a table's (or another's) pointer field points to: count structures of layout (written when the pointer is
set; read into memory alloc gives, the pointer set to it). release gives such memory back if the bind fails. The new
memory, or the pointer's own when writing (NULL: none, or the bind failed - made_bind_failed says which) */
void *made_bind_heap(struct made_bind *bind, char const *name, void **pointer, struct made_bind_layout const *layout,
	unsigned long count, void *(*alloc)(size_t size), void (*release)(void *memory));
/* the same for plain bytes: size of them kept, room of them (at least size; the rest zeros) given when read */
void *made_bind_heap_bytes(struct made_bind *bind, char const *name, void **pointer, unsigned long size,
	unsigned long room, void *(*alloc)(size_t size), void (*release)(void *memory));
int made_bind_failed(struct made_bind const *bind);
/* (the unit) it cannot be bound: why (the bind fails) */
void made_bind_fail(struct made_bind *bind, char const *why);

/* (the owner: h3_level.c) a bind to write, or one to read from data (its records, as made_bind_data gave them);
NULL: out of memory */
struct made_bind *made_bind_begin_write(void);
struct made_bind *made_bind_begin_read(unsigned char const *data, unsigned long size);
/* the writer's records, size bytes (NULL: it failed) */
unsigned char const *made_bind_data(struct made_bind const *bind, unsigned long *size);
/* (reading) every record read and none left over: the copies put in place, TRUE; else nothing changed, FALSE */
int made_bind_commit(struct made_bind *bind);
/* the bind let go (reading, not committed: what it allocated given back) */
void made_bind_end(struct made_bind *bind);
/* why it failed ("" if not), how many tables and heap blocks, how many bytes */
char const *made_bind_why(struct made_bind const *bind);
void made_bind_figures(struct made_bind const *bind, unsigned long *tables, unsigned long *blocks, unsigned long *bytes);
/* whether layout's fields are its structure whole (each after the one before but for its alignment's padding, the end
after the last), its nested layouts too; logs the first that is not */
int made_bind_layout_check(struct made_bind_layout const *layout);
/* layout's signature: its fields' names, kinds and kept sizes (the same on every build), its nested layouts' */
unsigned long made_bind_layout_signature(struct made_bind_layout const *layout);

/* ---------- the units that bind a Halo 3 level's tables (h3_level.c's level_bind calls them, in its order) */
void h3_sandbox_bind(struct made_bind *bind);        /* h3_sandbox.c: the weapons', vehicles', characters', players', effects' */
void h3_frame_bind(struct made_bind *bind);          /* h3_frame.c: the screen effects, the frame pass's level values */
void h3_forge_bind(struct made_bind *bind);          /* h3_forge.c: the Forge palette */
void h3_equipment_bind(struct made_bind *bind);      /* h3_equipment.c: the equipment, the level's own effects */
void h3_grenades_bind(struct made_bind *bind);       /* h3_grenades.c: the spike's and firebomb's */
void h3_spec_weapons_bind(struct made_bind *bind);   /* h3_spec_weapons.c: the aim's falloff */
void h3_objphys_bind(struct made_bind *bind);        /* h3_objphys.c: the objects' physics kinds */
void h3_vehicle_stall_bind(struct made_bind *bind);  /* h3_vehicle_stall.c: the stalled vehicles' effects, then: */
void h3_kill_volumes_bind(struct made_bind *bind);   /* h3_campaign.c: the kill triggers, the recycling volume */
void h3_auto_turrets_bind(struct made_bind *bind);   /* h3_auto_turret.c: the automatic turrets, the mines */
void h3_particle_accelerations_bind(struct made_bind *bind); /* h2_particle_styles.c: Halo 3's self accelerations */
void h3_impact_effects_bind(struct made_bind *bind); /* ../halo3/h3_impact_effects.c: the impact effects by surface */

#endif
