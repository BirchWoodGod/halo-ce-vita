/*
H3_FX_TAGS.H

Halo 3's effects tags read once for every Halo 3 mode user (h3_fx_tags.c):
the campaign's effects (h3_effects.inc: made Halo 2 effect tags), the main
menu's two effects (h3_menu_effects.inc: its own screen-quad player) and
the water's splashes (h3_level.c's splash_read, played by h3_water.c).
What is shared: the layouts' offsets (H3FXT_*), a property's function read
and evaluated, a type 8 curve walked, a render method's options and maps by
name, a bitmap's sequences' sprites, an emitter's and a particle's fields.
What is not: each user's sprite sheets (the campaign's DXT5 sheets in this
engine's bitmaps, the menu's screen textures, the water's made bitmaps)
and their simulation and drawing.

Rules (H3FXT_RULE_*): where one user's output differs from the shared
reading, its own rule, so its output stays what it was (each says whose).

The fingerprint (a test tool): HALO_H3_FX_FINGERPRINT=1 logs, for each user,
one hash of what it read - by meaning: the campaign's made Halo 2 effects,
emitters, parts, contrails, light volumes, lights and sheets; the menu's
and the water's functions evaluated on a grid of inputs (33 x 3) and their
other fields. HALO_H3_FX_FINGERPRINT=2: a hash for each piece too.
*/

#ifndef __H3_FX_TAGS_H
#define __H3_FX_TAGS_H

struct h3_cache;

/* ---------- the layouts (Assembly's Halo3/Halo3MCC plugins as the reference: the same in both) */

enum
{
	/* effe */
	H3FXT_EFFE_FLAGS = 0x0,                 /* (bit 1: events in parallel) */
	H3FXT_EFFE_LOOP_START = 0x18,
	H3FXT_EFFE_LOCATIONS = 0x20,            /* (0xC each: the marker's name sid at 0) */
	H3FXT_LOCATION_SIZE = 0xC,
	H3FXT_EFFE_EVENTS = 0x2C,
	H3FXT_EVENT_SIZE = 0x44,
	H3FXT_EFFE_ALWAYS = 0x4C,
	H3FXT_EFFE_NEVER = 0x50,
	H3FXT_EVENT_SKIP = 0xC,
	H3FXT_EVENT_DELAY = 0x10,               /* (two: least, most) */
	H3FXT_EVENT_DURATION = 0x18,            /* (two) */
	H3FXT_EVENT_PARTS = 0x20,
	H3FXT_PART_SIZE = 0x60,
	H3FXT_PART_LOCATION = 0x4,
	H3FXT_PART_SECOND_LOCATION = 0x6,
	H3FXT_PART_GROUP = 0xC,
	H3FXT_PART_TAG = 0x10,
	H3FXT_EVENT_SYSTEMS = 0x38,
	/* a particle system */
	H3FXT_SYSTEM_SIZE = 0x5C,
	H3FXT_SYSTEM_PRT3 = 0x4,
	H3FXT_SYSTEM_LOCATION = 0x14,           /* (32 bits) */
	H3FXT_SYSTEM_COORDINATE = 0x18,
	H3FXT_SYSTEM_ENVIRONMENT = 0x1A,
	H3FXT_SYSTEM_DISPOSITION = 0x1C,
	H3FXT_SYSTEM_CAMERA_MODE = 0x1E,
	H3FXT_SYSTEM_SORT_BIAS = 0x20,
	H3FXT_SYSTEM_FLAGS = 0x22,
	H3FXT_SYSTEM_EMITTERS = 0x4C,
	/* an emitter: its properties (H3FXT_PROPERTY_SIZE each) */
	H3FXT_EMITTER_SIZE = 0x2F0,
	H3FXT_PROPERTY_SIZE = 0x20,
	H3FXT_EMITTER_SHAPE = 0x4,              /* (a byte) */
	H3FXT_EMITTER_OFFSET = 0x18,
	H3FXT_EMITTER_OFFSET_FROM = 0x38,
	H3FXT_EMITTER_OFFSET_TO = 0x44,
	H3FXT_EMITTER_DIRECTION = 0x50,
	H3FXT_EMITTER_DIRECTION_ANGLES = 0x74,
	H3FXT_EMITTER_RADIUS = 0x88,
	H3FXT_EMITTER_ANGLE = 0xA8,
	H3FXT_EMITTER_START = 0xE8,
	H3FXT_EMITTER_MAXIMUM = 0x108,
	H3FXT_EMITTER_RATE = 0x128,
	H3FXT_EMITTER_LIFE = 0x148,
	H3FXT_EMITTER_PHYSICS = 0x168,          /* (its particle physics template: a reference) */
	H3FXT_EMITTER_MOVEMENTS = 0x17C,
	H3FXT_EMITTER_ACCELERATION = 0x188,
	H3FXT_EMITTER_VELOCITY = 0x1C0,
	H3FXT_EMITTER_ROTATION = 0x1E0,
	H3FXT_EMITTER_SPIN = 0x200,
	H3FXT_EMITTER_SIZE_PROPERTY = 0x220,
	H3FXT_EMITTER_SCALE = 0x240,
	H3FXT_EMITTER_TINT = 0x260,
	H3FXT_EMITTER_ALPHA = 0x280,
	H3FXT_EMITTER_BLACK_POINT = 0x2A0,
	/* (Halo 3: ODST's emitter - Assembly's ODSTMCC plugin, checked against the maps: a reference (its custom emitter
	points) after its first eight bytes, so every field past them lies 0x10 higher - h3fxt_emitter_at -, and its
	relative direction's two ends are vectors where Halo 3's are a radius and two angles each; each emitter 0x2EC bytes
	in an MCC map, 0x300 in a 360 one - h3fxt_emitter_size) */
	H3FXT_EMITTER_ODST_SHIFT = 0x10,
	H3FXT_EMITTER_SIZE_ODST = 0x2EC,
	H3FXT_EMITTER_SIZE_ODST_360 = 0x300,
	H3FXT_EMITTER_DIRECTION_ENDS = 0x70,    /* (0xC each: Halo 3's a radius and yaw, pitch; ODST's a vector) */
	H3FXT_EMITTER_MOVEMENT_FLAGS = 0x178,
	H3FXT_EMITTER_ACCELERATION_ENDS = 0x1A8, /* (two vectors, world units a second squared) */
	H3FXT_MOVEMENT_SIZE = 0x18,
	/* prt3 */
	H3FXT_PRT3_APPEARANCE = 0x10,
	H3FXT_PRT3_BILLBOARD = 0x14,
	H3FXT_PRT3_FIRST_SEQUENCE = 0x16,
	H3FXT_PRT3_SEQUENCE_COUNT = 0x18,
	H3FXT_PRT3_CENTER = 0x1C,               /* (two) */
	H3FXT_PRT3_DEFINITION = 0x3C,           /* (its render method) */
	H3FXT_PRT3_OPTIONS = 0x4C,
	H3FXT_PRT3_PARAMETERS = 0x58,
	H3FXT_PRT3_ASPECT = 0x7C,
	H3FXT_PRT3_COLOR = 0x9C,
	H3FXT_PRT3_INTENSITY = 0xBC,
	H3FXT_PRT3_ALPHA = 0xDC,
	H3FXT_PRT3_FRAME = 0x100,
	H3FXT_PRT3_PALETTE = 0x140,
	H3FXT_PRT3_MODEL = 0x160,
	/* a render method (from its definition reference) */
	H3FXT_RM_OPTIONS = 0x10,                /* (shorts in its definition's category order) */
	H3FXT_RM_PARAMETERS = 0x1C,
	H3FXT_PRT3_PARAMETER_SIZE = 0x3C,       /* (a parameter: name sid 0, bitmap 8) */
	H3FXT_RM_POSTPROCESS = 0x28,            /* (0x8C each: its template 0, textures 0x10 - 0x1C each) */
	/* beam: systems at 0 */
	H3FXT_BEAM_SYSTEM_SIZE = 0x208,
	H3FXT_BEAM_RENDER_METHOD = 0x4,
	H3FXT_BEAM_SHAPE = 0x46,
	H3FXT_BEAM_TILING = 0x48,
	H3FXT_BEAM_SCROLLING = 0x50,
	H3FXT_BEAM_LENGTH = 0x68,
	H3FXT_BEAM_OFFSET = 0x88,
	H3FXT_BEAM_THICKNESS = 0x118,
	H3FXT_BEAM_COLOR = 0x138,
	H3FXT_BEAM_ALPHA = 0x158,
	H3FXT_BEAM_INTENSITY = 0x1B8,
	/* bitm */
	H3FXT_BITM_SEQUENCES = 0x54,
	H3FXT_BITM_SEQUENCE_SIZE = 0x40,
	H3FXT_SEQUENCE_SPRITES = 0x34,
	H3FXT_BITM_SPRITE_SIZE = 0x20,          /* (image 0, left right top bottom 8, registration 0x18) */
	H3FXT_BITM_IMAGES = 0x60,
	H3FXT_BITM_IMAGE_SIZE = 0x30,

	/* a function's data read (bytes; more: not read) and its words after 0x20 */
	H3FXT_FUNCTION_BYTES = 0x200,
	H3FXT_FUNCTION_WORDS = (H3FXT_FUNCTION_BYTES - 0x20) / 4
};

/* ---------- functions */

/* a property's function (H3FXT_PROPERTY_SIZE: its input, range input, output
modifier and its input bytes; its function's data at 4; a word at 0x18).
The data: type 0 (1 basic, 3 periodic, 8 curves), flags 1 (bit 0 ranged),
colour count 2, the least and most (4, 8) or the colours (4..0x13: A R G B
words), its curves from 0x20 - every word from 4 on a 32-bit value, a 360
map's big-endian (made the host's here) */
struct h3fxt_function
{
	boolean present;                        /* (its data read: 0x20..H3FXT_FUNCTION_BYTES bytes) */
	unsigned char input, range, modifier, modifier_input;
	unsigned char type, flags, colors;
	boolean ranged;
	float minimum, maximum;
	float color[4][3];                      /* (r g b, 0..1) */
	float constant;                         /* (the property's word at 0x18) */
	unsigned long size;                     /* (its data's bytes as stored) */
	boolean little;                         /* (MCC's map: its words little-endian as stored - h3fxt_curve's little) */
	long word_count;
	float words[H3FXT_FUNCTION_WORDS];      /* (from 0x20) */
};

/* the evaluation's rules: none is the menu's evaluator (types 1, 8, 3; the
fraction held to 0..1; a colour through its two, three or four) */
enum
{
	/* (the water's) the fraction not held to 0..1 */
	H3FXT_RULE_UNCLAMPED = 1 << 0,
	/* (the water's) the output modifier: 1 its input added, 2 times it */
	H3FXT_RULE_MODIFIER = 1 << 1,
	/* (the water's) a colour, whatever its count: from its first to its
	last (the fourth slot) by the fraction held to 0..1 */
	H3FXT_RULE_RAMP_TWO = 1 << 2,
	/* (1 << 3, 1 << 4: the water's basic other types and its curves of at
	most 4 segments read whole - not needed: its splashes' functions on
	Valhalla and Outskirts evaluate the same without them, so the menu's
	rules are its) */
	/* (the water's) no data: the property's constant (0x18); a least or
	most over 1e6 (or not a number): both 0 */
	H3FXT_RULE_CONSTANT = 1 << 5,
	/* (the water's) an input past the inputs given: x 0, the range 0.5 (else
	the menu's: its index masked by the count, a power of 2) */
	H3FXT_RULE_INPUT_BOUNDS = 1 << 6,
	/* (the menu's, its stills) a periodic noise at its most */
	H3FXT_RULE_NOISE_HELD = 1 << 7,

	/* (h3fxt_sprites) the sprites of the bitmap's other images kept (the menu's) */
	H3FXT_RULE_ALL_IMAGES = 1 << 8,

	H3FXT_RULES_WATER = H3FXT_RULE_UNCLAMPED | H3FXT_RULE_MODIFIER | H3FXT_RULE_RAMP_TWO | H3FXT_RULE_CONSTANT | H3FXT_RULE_INPUT_BOUNDS
};

/* a property at address read (f zeroed, then what is there) */
void h3fxt_function_read(struct h3_cache *cache, unsigned long address, struct h3fxt_function *f);
/* a function's data alone, a data reference at address (a tag's function with no property about it); f as it
stands, its data's fields filled when the data is there */
void h3fxt_function_data(struct h3_cache *cache, unsigned long address, struct h3fxt_function *f);

/* a type 8 curve's (its words at s: a segment count, then each segment a
kind - a byte, its word's first: the word's top on a 360 map (its words made
the host's), its bottom on MCC's (little: its words as stored), whose other
three bytes are padding, 0xCD in MCC's files -,
its end x, then by kind: 4 a line's two coefficients, 7 a cubic's four of
x (x^3 first), 10 a cubic's four of the segment's own 0..1, its start x, its
width and a word not read) value at x: the first segment whose end is past
x (or the last). *used the words it takes, *split the first segment's end
(1 when one), *segments its count; *status H3FXT_CURVE_OK, else what was
wrong - then *used all the words, *segments 0 and the value found so far
(0 when none) */
enum
{
	H3FXT_CURVE_OK = 0,
	H3FXT_CURVE_COUNT,          /* (its count not 1..16) */
	H3FXT_CURVE_SHORT,          /* (its words end inside it) */
	H3FXT_CURVE_KIND            /* (a kind not 4, 7, 10) */
};
float h3fxt_curve(float const *s, long words, boolean little, float x, long *used, float *split, long *segments, int *status);

/* a function's 0..1 (its fraction from its least to its most), its value
and its colour (r g b), at its inputs (input_count of them, the user's
kind's); tick: a periodic noise's moment */
float h3fxt_fraction(struct h3fxt_function const *f, float const *inputs, long input_count, unsigned long tick, unsigned long rules);
float h3fxt_value(struct h3fxt_function const *f, float const *inputs, long input_count, unsigned long tick, unsigned long rules);
void h3fxt_color(struct h3fxt_function const *f, float const *inputs, long input_count, unsigned long tick, unsigned long rules, float rgb[3]);

/* ---------- render methods, bitmaps */

/* a render method's (rm: its definition reference's address - a prt3's at
0x3C, a beam's system's at 4) option by its category's name (the
definition's categories at 0x10, 0x18 each: name sid, options 4 - 0x1C
each, name sid first), -1 none; *name (not NULL) the option's name, "" */
short h3fxt_rm_option(struct h3_cache *cache, unsigned long rm, char const *category, char const **name);

/* a render method's bitmap by its parameter's name - its own, else its
postprocess's texture of that name (rm + 0x28, its template's (rmt2)
texture names at 0x6C: a beam's, contrail's or light volume's base map on
the 360) -, NONE */
long h3fxt_rm_bitmap(struct h3_cache *cache, unsigned long rm, char const *name);

/* a bitmap's sequence count */
long h3fxt_sequence_count(struct h3_cache *cache, long bitm);

/* a bitmap's sequence's sprites (of its first image, unless
H3FXT_RULE_ALL_IMAGES), at most most; how many */
struct h3fxt_sprite
{
	short image;
	float bounds[4];            /* (left, right, top, bottom) */
	float registration[2];
};
long h3fxt_sprites(struct h3_cache *cache, long bitm, long sequence, unsigned long rules, struct h3fxt_sprite *out, long most);

/* ---------- emitters, particles */

/* whether the effects tags of the map being read are Halo 3: ODST's (h3_level_odst; HALO_H3_FX_ODST=0: read as Halo
3's, as before - its emitters' fields then read 0x10 early and its effect scenery not found) */
boolean h3fxt_odst(void);

/* an emitter's layout in the map being read (the level being made, or made last): the bytes of one, and where a
field of Halo 3's emitter (H3FXT_EMITTER_*) lies in it - Halo 3's own, or Halo 3: ODST's */
unsigned long h3fxt_emitter_size(struct h3_cache *cache);
unsigned long h3fxt_emitter_at(unsigned long field);

/* an emitter (its address in its system's emitters): every property and field the users read */
struct h3fxt_emitter
{
	unsigned char shape;
	float offset_from[3], offset_to[3];
	float direction_angles[2];
	float acceleration_from[3], acceleration_to[3];   /* (its particles' self acceleration's two ends) */
	long physics;               /* (its particle physics template, NONE) */
	struct h3fxt_function offset, radius, angle, start, maximum, rate, life, acceleration, velocity, rotation, spin, size, scale, tint, alpha,
		black_point;
};
void h3fxt_emitter_read(struct h3_cache *cache, unsigned long address, struct h3fxt_emitter *e);

/* a particle (prt3): its fields and its properties; FALSE not a prt3 */
struct h3fxt_particle
{
	unsigned long address;
	unsigned long appearance;
	short billboard, first_sequence, sequence_count;
	float edge_fade[2];   /* (appearance bit 12) its angle fade: range, cutoff, degrees */
	float center[2];
	long model;                 /* (its particle model, NONE) */
	struct h3fxt_function color, intensity, alpha, frame, palette, aspect;
};
boolean h3fxt_particle_read(struct h3_cache *cache, long prt3, struct h3fxt_particle *p);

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
