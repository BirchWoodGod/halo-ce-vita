/*
H3_FX_TAGS.H

Halo 3's effects tags read once for every Halo 3 mode user (h3_fx_tags.c):
the campaign's effects (h3_effects.inc, made Halo 2 effect tags), the main
menu's two effects (h3_menu_effects.inc, its own screen-quad player) and the
water's splashes (h3_level.c's splash_read, played by h3_water.c).

The fingerprint (a test tool): HALO_H3_FX_FINGERPRINT=1 logs, for each user,
one hash of what it read - by meaning: the campaign's made Halo 2 effects,
emitters, parts, contrails, light volumes, lights and sheets; the menu's
and the water's functions evaluated on a grid of inputs (33 x 3) and their
other fields. HALO_H3_FX_FINGERPRINT=2: a hash for each piece too.
*/

#ifndef __H3_FX_TAGS_H
#define __H3_FX_TAGS_H

/* ---------- the fingerprint */

struct h3fxt_hash
{
	unsigned long long value;
	long count;
};

/* 0 off, 1 a line a user, 2 a line a piece too (HALO_H3_FX_FINGERPRINT) */
int h3fxt_fingerprint_level(void);

void h3fxt_hash_begin(struct h3fxt_hash *h);
void h3fxt_hash_bytes(struct h3fxt_hash *h, void const *bytes, unsigned long size);
void h3fxt_hash_float(struct h3fxt_hash *h, float value);
void h3fxt_hash_long(struct h3fxt_hash *h, long value);
void h3fxt_hash_string(struct h3fxt_hash *h, char const *text);
/* (another hash's value folded in) */
void h3fxt_hash_hash(struct h3fxt_hash *h, struct h3fxt_hash const *other);
/* "h3 fx fingerprint: <user> <what>: <hash> (<count> values)" */
void h3fxt_hash_log(char const *user, char const *what, struct h3fxt_hash const *h);

/* the grid a function is evaluated on: x (its input) index 0..32 of 33,
the range input index 0..2 of 3 */
enum
{
	H3FXT_GRID_X = 33,
	H3FXT_GRID_RANGE = 3
};

float h3fxt_grid_x(int index);
float h3fxt_grid_range(int index);

#endif
