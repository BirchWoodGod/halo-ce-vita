/*
H3_EFFECTS.INC

Halo 3's own effects (effe), particles (prt3) and their sprite sheets made
this engine's for a Halo 3 level's sandbox: a part of h3_sandbox.c (so of
h2_level.c), written on Halo 2's effects maker (h2_effects.c's h2fx: its
effects, emitters, sheets and targets, and its writers - h2_effects_write,
the particle styles of h2_particle_styles.h that the renderer reads). What
differs is the reading, here: Halo 3's layouts from its own map (h3_cache:
an MCC map, or a 360 map translated to MCC's layout - the function bytes
then still big-endian), and Halo 3's particle look (its render method's
options: albedo, blend mode) baked into the sprite sheet.

Where they go (h3fx_purposes): each made weapon's firing effects (its first
barrel's, two at most: the stand-in's " fire" and " fire 2" effects made
again with Halo 3's particles, the stand-in's sounds kept), its projectile's
detonation (ground, else airborne) and its impacts on each material (its
material effects' event 15: impact - Halo 3's foot tag, laid out as Halo
2's), the made vehicles' deaths (their hull's destruction effect, by
name), the grenades' (frag, plasma) detonations
and impacts, and the deployed equipment's own effects (h3fx_equipment_purposes:
tags of their own found by name, h3_equipment.c plays them).

The tags are read by the shared Halo 3 effects reader
(h3_fx_tags.c, with the menu's and the water's): its offsets (H3FXT_*), a
property's function (h3fxt_function_read, made Halo 2's here:
h3fx_function_made), a curve (h3fxt_curve: a bad one still 1 here), a
render method's options and maps by name, a bitmap's sprites, an emitter's
and a particle's fields. The sheets' baking stays here.

Halo 3's layouts read (Assembly's Halo3/Halo3MCC plugins, as a reference;
the offsets are the same in both, h3_x360_tags.inc):
- effe: flags 0, loop start event 0x18, locations 0x20 (0xC each: marker
  sid), events 0x2C (0x44 each: skip 0xC, delay 0x10/0x14, duration
  0x18/0x1C, parts 0x20 (0x60: location 4, group 0xC, tag 0x10), particle
  systems 0x38 (0x5C)), always/never play distance 0x4C/0x50;
- a particle system: its prt3 at 4, location 0x14 (32 bits), coordinate
  system 0x18, environment 0x1A, disposition 0x1C, camera mode 0x1E, sort
  bias 0x20, flags 0x22 (bit 5 disabled, 7 not drawn), emitters 0x4C (0x2F0
  each);
- an emitter: emission shape (byte 4), and its properties (0x20 each: input,
  range input, output modifier, its input; the function's data at 4):
  translational offset 0x18 (its start 0x38), relative direction 0x50 (its
  start's angles 0x74), emission radius 0x88, angle 0xA8, starting count
  0xE8, rate (a second) 0x128, lifespan 0x148, particle physics 0x168,
  self acceleration 0x188, initial velocity 0x1C0, rotation rate (turns a
  second) 0x200, size 0x220, scale 0x240, tint 0x260, alpha 0x280;
- a particle (prt3): appearance flags 0x10, billboard style 0x14, first
  sequence and count 0x16/0x18, its render method (definition 0x3C - the
  options' names its categories', options 0x4C: shorts in category order,
  parameters 0x58: 0x3C each, name sid 0, bitmap 8), then its properties:
  colour 0x9C, intensity 0xBC, alpha 0xDC, frame index 0x100, palette
  animation 0x140;
- a function's bytes: type 0, flags 1 (bit 0 ranged), colour count 2, then
  minimum and maximum (4, 8) or colours (4..0x13, Halo 2's slots), two
  words (0x14, 0x18: not read), the size of what follows (0x1C) and it
  (0x20). Type 1 (constant) is its minimum, or ranged its minimum to its
  maximum by the range input. Type 8 (the most used): per curve a segment
  count, then segments (h3fx_segments_value: lines and cubics). Others are
  read as Halo 2's.

The sprite sheet: the base map's first image (h3_bitmaps_read_rgba), in
Halo 3's look - palettized albedos looked up in their palette (the base
map's grey the u, the palette animation the v), the billboard or sprite
alpha map's alpha - premultiplied by its alpha for add_src_times_srcalpha
(this engine's additive particles' bitmap alpha masks them: shader flag
15), opaque for plain additive; at most HALO_H3_FX_SHEET (256) a side, DXT5.

The rest of an effect's kinds, as the nearest this engine's
effects make (h3fx_system_parts, h3fx_contrail_for):
- beams (beam): a chain of long thin sprites parallel to the location's
  forward, out to the beam's length (40 at most; not cut where it hits), in
  its base map laid along a strip of its sheet;
- light volumes (ltvl): additive glow sprites along the volume's length;
- contrails (cntl): a projectile's (its attachments' effects') this
  engine's contrails - ribbons - at its marker; an effect's elsewhere,
  sprites left behind over the event;
- the made projectiles' attachments (h3fx_projectile_attachments): Halo 3's
  attached effect (plasma bolts' light volumes, needles' glow) and its
  contrails (tracers, the brute shot's trail) instead of the stand-in's;
- distortion particles: this branch's renderer has no distortion pass, so
  a faint additive shimmer of its map's offsets (a ring's, made when the
  360's interleaved two-channel map cannot be read).
HALO_H3_FX_BEAMS=0, HALO_H3_FX_VOLUMES=0, HALO_H3_FX_CONTRAILS=0,
HALO_H3_FX_DISTORTION=0, HALO_H3_FX_PROJECTILE_ATTACHMENTS=0: each left out
(counted) as before. HALO_H3_FX_DISTORTION_GLOW (0.15), HALO_H3_FX_BEAM_LONGEST
(40). Tests: HALO_H3_FX_SURVEY=1 (every effect of the map with a beam,
contrail or light volume), HALO_H3_FX_TEST_FIRE=<effe>, HALO_H3_FX_TEST_IMPACT=<effe>,
HALO_H3_FX_TEST_PROJECTILE=<proj> (that effect fired, at the bullets'
impacts, or that projectile's attachments on every made weapon's bullet;
whole or short names).

Left out (counted): mesh particles drawn as silhouettes (a model
not read: left out), Halo 3's lights (the stand-in's kept where Halo 3's effect
has a light part, dropped where it has none: a muzzle flash's flare of the
kit's lit the whole view yellow), decals (the stand-in's kept), a beam's
second location (it goes out along its first's forward).
HALO_H3_EFFECTS=0: none of it (the kit's stand-ins as before).
HALO_H3_FX_DEBUG=1: each effect and emitter as made, and why one is not.

For other Halo 3 workstreams (water splashes, vehicles): h3fx_effect_for(
build, cache, tag) makes any Halo 3 effect tag; h3fx_target_add with a
target kind of h2_effects.c and a tag name of this level's puts it there
(an effe tag by name made again: _h2fx_target_effect).
*/

/* (the C library's float functions - a PC's and the Vita's - differ in their last bit, and what the effects' make
computes with them goes into the level's made bitmaps and tags: each is worked in doubles and rounded once here, as
h3_level.c's make does, so a level made on a PC has the Vita's bytes; undefined again at this file's end) */
#define sinf(x) ((float)sin((double)(x)))
#define cosf(x) ((float)cos((double)(x)))
#define asinf(x) ((float)asin((double)(x)))
#define atan2f(y, x) ((float)atan2((double)(y), (double)(x)))
#define expf(x) ((float)exp((double)(x)))
#define exp2f(x) ((float)exp2((double)(x)))
#define log2f(x) ((float)log2((double)(x)))
#define powf(x, y) ((float)pow((double)(x), (double)(y)))

/* ---------- constants */

/* (the layouts' offsets: h3_fx_tags.h's H3FXT_*, shared with the menu and the water) */
enum
{
	/* Halo 3's particle render method's options (shaders\particle.rmdf's
	categories, by name) */
	H3FX_ALBEDO_DIFFUSE = 0,
	H3FX_ALBEDO_DIFFUSE_BILLBOARD_ALPHA,
	H3FX_ALBEDO_PALETTIZED,
	H3FX_ALBEDO_PALETTIZED_BILLBOARD_ALPHA,
	H3FX_ALBEDO_DIFFUSE_SPRITE_ALPHA,
	H3FX_ALBEDO_PALETTIZED_SPRITE_ALPHA,

	H3FX_BLEND_OPAQUE = 0,
	H3FX_BLEND_ADDITIVE,
	H3FX_BLEND_MULTIPLY,
	H3FX_BLEND_ALPHA_BLEND,
	H3FX_BLEND_DOUBLE_MULTIPLY,
	H3FX_BLEND_MAXIMUM,
	H3FX_BLEND_MULTIPLY_ADD,
	H3FX_BLEND_ADD_SRC_TIMES_DSTALPHA,
	H3FX_BLEND_ADD_SRC_TIMES_SRCALPHA,
	H3FX_BLEND_INV_ALPHA_BLEND,
	H3FX_BLEND_PRE_MULTIPLIED_ALPHA,

	/* (h3fx_sheet_for's own albedo for a distortion particle's map: the
	offset's size a grey) */
	H3FX_ALBEDO_DISTORTION = -2,
};

/* ---------- globals */

static struct
{
	struct h3_cache *cache;
	boolean x360;
	boolean debug;
	long first_event;    /* (h3fx_effect_for: the events before it left out - an effect's loop alone, h3fx_equipment_purposes) */
	long sheet_side;
	/* each sheet's key (h2fx.sheets' index): its bitmaps and how it is baked */
	struct h3fx_sheet_key
	{
		long base, palette, alpha;
		short albedo, blend;
		float palette_v;
		float strip;            /* (a beam's: its thickness over its length - h3fx_sheet_for's strip, 0 none) */
		float gain[3];          /* (its light past white baked in: h3fx_sheet_gain) */
		boolean light;
		boolean placed, upright;    /* (h3fx_sheet_placing_set) */
		float center[2];
		float black;            /* (h3-gren1: its black point's cut, 0 none - h3fx_black_cut) */
		long image;             /* (the base map's image it is made of: h3fx_sheet_image, 0 its first) */
		boolean rows_known;
		float rows[16][3];      /* (a palettized one: its palette's rows' mean colours, v 0..1 in 16) */
	} keys[H2FX_MAXIMUM_SHEETS];
	long models_made;           /* particle models drawn as their silhouettes */
	long distortion_made, beams_made, contrails_made, volumes_made;     /* the other effect kinds made */
	long left_out_meshes, left_out_distortion, left_out_beams, left_out_contrails, left_out_volumes, left_out_lights;
	long left_out_sheets, function_types[16];
	long refused_sheets;        /* (sheets the table's maximum refused - logged each) */
	long lenses_made;           /* lens flares made this engine's */
	boolean level_materials_known;
	short level_materials[64];  /* (h3fx_level_material_of_type: by this engine's material type, the Halo 3 global material its level surfaces use most, NONE none) */
	struct build *build;        /* (the make's, while h3fx_purposes runs: h3fx_light_parts' lens flares' sheets) */
	/* (each emitter's look over its life as this engine's particle tag holds
	it: fade in and out, radius from and to - h3_effects_native_write) */
	struct h3fx_native { float fade_in, fade_out, radius[2]; } *native;
} h3fx;

/* (h3fx_projectile_attachments: set while a projectile's attached effect
is made - its contrails are the projectile's ribbons, not particles, and
its lights are not made: the stand-in's stay, and a looped light part made
a light each loop) */
static boolean h3fx_contrails_ribbons;
/* (while a projectile's attached effect is made whose attachment names its secondary scale - the flamethrower's stream,
by the range it has left: its effect's B scale runs from 1 to 0 over each round's flight, and its particles' rate, alpha
and tint are curves of it that are nothing at either end. Made at a scale of 1, as an effect's scale is where nothing
drives it, its fire had no particles and its cloud no alpha. Here a function of B is taken over the whole of B: a
particle's alpha and tint at a random place on its curve, the emitter's rate the curve's mean - the many rounds in the
air at once, each at its own point of its flight. HALO_H3_FX_SCALE_B_FLIGHT=0: at 1, as before) */
static boolean h3fx_scale_b_flies;

/* ---------- Halo 3's own lights, weapon attachments, laser beam and decals (HALO_H3_FX1) */

/* (h3_sandbox.c: the level's bake exposure - the light the frame is drawn at - set
before the sandbox is gathered; 0 not known: 1) */
float h3fx1_bake_exposure;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3fx1_bake_exposure);

/* the switches, each on unless set to 0 (HALO_H3_FX1=0: all off, the level as before them):
- HALO_H3_FX1_LIGHTS: a Halo 3 light (an effect's, a weapon's) at its tag's radius - its maximum distance,
  never widened by its intensity - and of its colour times its intensity's peak times the bake exposure,
  white at most (this engine's light colours are 0..1): as bright as Halo 3 makes it up to that;
- HALO_H3_FX1_WEAPONS: a Halo 3 weapon's own attachments (its charge's glow effect, light and lens flare, its
  firing light - on its charge and its illumination) in place of the stand-in's lights and effects, its
  triggers' charging effects none of the stand-in's (its sounds kept), its second barrel's firing effects and
  projectile (the charged bolt, the laser's beam) Halo 3's, the stand-in's lights on its projectiles dropped
  (Halo 3's own look in place of the stand-in's);
- HALO_H3_FX1_LASER: the Spartan laser's shot Halo 3's: its beam from the muzzle, red, cut where the
  shot hits;
- HALO_H3_FX1_DECALS: the decals of Halo 3's effects (a material effect's bullet hole, a grenade's scorch)
  made, at their tag's size and lifespan, and the stand-in's decals never kept beside them */
H2_ALIGN static boolean h3fx_knob_of(char const *v);

/* (a setting's text is read from the environment once, and again when the
settings change, by the line that asks: HALO_ENV_TICK. The name is a string
literal) */
#define h3fx_knob(name) h3fx_knob_of(HALO_ENV_TICK("" name))
#define h3fx1_on(name) (h3fx_knob("HALO_H3_FX1") && h3fx_knob(name))

/* ---------- private code: functions */

/* (the test knobs') a tag of group by its whole name or its short name, NONE */
H2_ALIGN static long h3fx_find_named(unsigned long group, char const *name)
{
	long count = h3_cache_tag_count(h3fx.cache), i, found = h3_cache_find_tag(h3fx.cache, group, name);
	struct h3_cache_tag t;

	for (i = 0; i < count && found == NONE; i++)
	{
		if (h3_cache_tag_get(h3fx.cache, i, &t) && t.group_tag == group && !strcmp(tag_short_name(h3_cache_tag_name(h3fx.cache, i)), name))
			found = i;
	}
	return found;
}

/* an on/off knob: on unless set to 0 */
H2_ALIGN static boolean h3fx_knob_of(char const *v)
{
	return !v || atoi(v) != 0;
}

/* the input variable of Halo 3's (effe/prt3's enum) as Halo 2's that
h2fx_fraction and h2fx_bounds know: 0 the particle's age, 4 the emitter's,
9 and 10 the effect's A and B scales, the rest a random */
H2_ALIGN static short h3fx_input(unsigned char input)
{
	switch (input)
	{
		case 0: return 0;      /* particle age */
		case 1: return 4;      /* system age */
		case 13: return 9;     /* effect A scale */
		case 14: return h3fx_scale_b_flies ? 2 : 10;   /* effect B scale (h3fx_scale_b_flies: spread over 0..1) */
		default: return 2;     /* randoms, correlations, emission time, LOD... */
	}
}

/* a type 8 curve's value at x (h3_fx_tags.c's h3fxt_curve: the first
segment's end in *split, 1 when one; the words it takes in *used and its
segment count): a bad one 1 (an unknown kind counted), its words all used */
H2_ALIGN static float h3fx_segments_value(float const *s, long words, boolean little, float x, long *used, float *split, long *segments)
{
	int status;
	float value = h3fxt_curve(s, words, little, x, used, split, segments, &status);

	if (status == H3FXT_CURVE_KIND)
		h3fx.function_types[15]++;
	return status == H3FXT_CURVE_OK ? value : 1.0f;
}

/* a Halo 3 function (h3_fx_tags.c's read: its words the host's) made a
Halo 2 function: a type 8 curve made Halo 2's spline (one cubic segment) or
four linear keys (more) */
H2_ALIGN static void h3fx_function_made(struct h3fxt_function const *g, struct h2fx_function *f)
{
	long curves, c, k;

	memset(f, 0, sizeof(*f));
	if (!g->present)
		return;
	f->present = TRUE;
	f->input = h3fx_input(g->input);
	f->range = h3fx_input(g->range);
	f->type = g->type;
	f->flags = (unsigned char)((g->flags & 1) | (g->colors >= 1 && g->colors <= 4 ? g->colors << 4 : 0));
	f->minimum = g->minimum;
	f->maximum = g->maximum;
	memcpy(f->colors, g->color, sizeof(f->colors));
	if (f->type < 16)
		h3fx.function_types[f->type]++;
	curves = (f->flags & 1) ? 2 : 1;
	switch (f->type)
	{
		case 0:
			break;
		case 1:
			/* (a constant: its minimum, or - ranged - its minimum to its
			maximum by the range input; the words at 0x14 and 0x18 are not
			its curves: a spark burst's 0..3 starting count has 0 and 0 there) */
			f->data[0] = 0.0f;
			f->data[1] = 1.0f;
			f->data_count = 2;
			/* (ranged by its particle's own age: from the one to the other over its life - a muzzle's smoke from half its
			size to one and a half -, no spread among them. HALO_H3_FX_RANGE_AGE=0: as before) */
			if ((f->flags & 1) && f->range == 0 && h3fx_knob("HALO_H3_FX_RANGE_AGE"))
			{
				f->type = 5;
				f->flags &= (unsigned char)~1;
				f->input = 0;
				for (k = 0; k < 4; k++)
					f->data[2 * k] = f->data[2 * k + 1] = (float)k / 3.0f;
				f->data_count = 20;
			}
			break;
		case 8:
		{
			/* (after the two words and the size: each curve's segments) -
			Halo 2's type 5, four keys a curve (x, y; 20 floats a curve): at 0
			and 1, the first segment's end and the middle of what is left (a
			flash's quick rise and long fall kept) */
			float const *t = g->words;
			long left = g->word_count, used, segments;
			float split;

			f->type = 5;
			for (c = 0; c < curves && left > 0; c++)
			{
				long q;
				float keys[4];

				h3fx_segments_value(t, left, g->little, 0.0f, &used, &split, &segments);
				if (split <= 0.02f || split >= 0.98f)
					split = 1.0f / 3.0f;
				keys[0] = 0.0f, keys[1] = split, keys[2] = split + 0.5f * (1.0f - split), keys[3] = 1.0f;
				for (q = 0; q < 4; q++)
				{
					f->data[20 * c + 2 * q] = keys[q];
					f->data[20 * c + 2 * q + 1] = h3fx_segments_value(t, left, g->little, keys[q], &used, &split, &segments);
				}
				t += used, left -= used;
			}
			f->data_count = 20 * curves;
			break;
		}
		case 3:
		{
			/* (periodic: each curve a kind word, then frequency, phase,
			minimum and maximum - Halo 2's four, a cosine) */
			for (c = 0; c < curves && 5 * c + 5 <= g->word_count; c++)
			{
				long q;

				for (q = 0; q < 4; q++)
					f->data[4 * c + q] = g->words[5 * c + 1 + q];
				f->shape[c] = 2;
			}
			f->data_count = 4 * curves;
			break;
		}
		default:
		{
			/* (Halo 2's layouts after the constants and size) */
			long n = g->word_count > H2FX_FUNCTION_FLOATS ? H2FX_FUNCTION_FLOATS : g->word_count;

			for (k = 0; (long)k < n; k++)
				f->data[k] = g->words[k];
			f->data_count = n > 0 ? n : 0;
			break;
		}
	}
}

/* a Halo 3 property at address read as a Halo 2 function */
H2_ALIGN static void h3fx_property_read(unsigned long address, struct h2fx_function *f)
{
	struct h3fxt_function g;

	h3fxt_function_read(h3fx.cache, address, &g);
	h3fx_function_made(&g, f);
}

/* ---------- private code: sprite sheets */

/* a render method's (its definition at rm, its options at rm + 0x10 and
parameters at rm + 0x1C: a prt3's at 0x3C, a beam's, contrail's or light
volume's system's own) option value by its category's name, -1 none;
*name (not NULL) the option's name, "" (h3_fx_tags.c) */
H2_ALIGN static short h3fx_rm_option(unsigned long rm, char const *category, char const **name)
{
	return h3fxt_rm_option(h3fx.cache, rm, category, name);
}

H2_ALIGN static short h3fx_option(unsigned long prt3, char const *category)
{
	return h3fxt_rm_option(h3fx.cache, prt3 + H3FXT_PRT3_DEFINITION, category, NULL);
}

/* a render method's bitmap parameter by name - its own, else its
postprocess's texture of that name (a beam's, contrail's or light volume's
base map in the 360 maps) -, NONE (h3_fx_tags.c) */
H2_ALIGN static long h3fx_rm_bitmap(unsigned long rm, char const *name)
{
	return h3fxt_rm_bitmap(h3fx.cache, rm, name);
}

H2_ALIGN static long h3fx_parameter_bitmap(unsigned long prt3, char const *name)
{
	return h3fxt_rm_bitmap(h3fx.cache, prt3 + H3FXT_PRT3_DEFINITION, name);
}

/* a render method's value by name (its postprocess's: the template's value names at 0x48, the values at 0x1C, four
numbers each - a colour's red, green, blue and alpha, a scalar's first): FALSE when it has none */
H2_ALIGN static boolean h3fx_rm_value(unsigned long rm, char const *name, float out[4])
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag template_info;
	long post_count, name_count, value_count, i;
	unsigned long post, names, values;
	int c;

	if (!h3_cache_block(cache, rm + H3FXT_RM_POSTPROCESS, 0x8C, &post_count, &post) || post_count < 1 ||
		!h3_cache_tag_get(cache, h3_cache_reference(cache, post), &template_info) || !template_info.address ||
		!h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) ||
		!h3_cache_block(cache, post + 0x1C, 0x10, &value_count, &values))
	{
		return FALSE;
	}
	for (i = 0; i < name_count && i < value_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * (unsigned long)i)), name))
		{
			for (c = 0; c < 4; c++)
				out[c] = h3_cache_readf(cache, values + 0x10 * (unsigned long)i + 4 * (unsigned long)c);
			return TRUE;
		}
	}
	return FALSE;
}

/* a sheet the table's maximum (H2FX_MAXIMUM_SHEETS, or the decals' share of it) refused:
counted and named in the log - before, nothing said so, and Snowbound's grenade scorches went unseen */
H2_ALIGN static void h3fx_sheet_refused(long tag)
{
	h3fx.refused_sheets++;
	platform_log("h3 effects: sheet %s refused: the sheet table is full (%ld of %d)", tag != NONE && h3fx.cache ?
		h3_cache_tag_name(h3fx.cache, tag) : "none", h2fx.sheet_count, (int)H2FX_MAXIMUM_SHEETS);
}

/* the black point cut the next sheet is baked with (h3fx_emitter_make sets it around its sheet; 0 none) */
static float h3fx_black_cut;

/* the next sheet's gain (red, green, blue: its texels times this, each held at white after it - a flash whose colour is
many times white is white in its middle and coloured at its edge) and whether it is made for the frame's square root of
light (h3fx_light_make's: an added one's texels to H3FX_ADDED_POWER, any other's as they are; h3fx_emitter_make and h3fx_system_parts set them around their sheets) */
static float h3fx_sheet_gain[3] = { 1.0f, 1.0f, 1.0f };
static boolean h3fx_sheet_light;
int h3_frame_enabled(void);
/* (h3_effects_gather: the level's frame is the float one, its light past white, and its pass shows the particles' light
at the frame's exposure - h3_frame.c, h3fx_added_power) */
static boolean h3fx_float_add;
static boolean h3fx_linear;                  /* (h3_frame_particles_linear: added ones draw their light itself) */
int h3_frame_particles_linear(void);
#include "../halo3/h3_impact_effects.h"

H2_ALIGN static void h3fx_sheet_gain_set(float const gain[3], boolean light)
{
	long i;

	for (i = 0; i < 3; i++)
		h3fx_sheet_gain[i] = gain ? gain[i] : 1.0f;
	h3fx_sheet_light = light;
}

/* how the next sheet's sprites lie on their particle (h3fx_emitter_make sets it around a sprite's sheet, not a model's):
placed - in their own shape, not drawn out to a square, about their centre offset (the particle's: how much of its own
width and height a sprite is moved, up and along: -0.5 stands it on its place, -1 the bubble shield's arcs half their
height above it); upright - authored standing (appearance bit 5) and drawn along its direction, which in this engine is a
sprite's u: turned a quarter */
static boolean h3fx_sheet_placed, h3fx_sheet_upright;
static float h3fx_sheet_center[2];

H2_ALIGN static void h3fx_sheet_placing_set(boolean placed, boolean upright, float const center[2])
{
	h3fx_sheet_placed = placed;
	h3fx_sheet_upright = placed && upright;
	h3fx_sheet_center[0] = placed && center[0] > -4.0f && center[0] < 4.0f ? center[0] : 0.0f;
	h3fx_sheet_center[1] = placed && center[1] > -4.0f && center[1] < 4.0f ? center[1] : 0.0f;
}

/* a sprite of an image w x h put as the sheet is (h3fx_sheet_placing_set) in its square page */
H2_ALIGN static void h3fx_sprite_place(struct h2fx_sprite *sp, unsigned long w, unsigned long h)
{
	float x = sp->bounds[1] - sp->bounds[0], y = sp->bounds[3] - sp->bounds[2], side = (float)(w > h ? w : h), old[4], pivot[2];

	pivot[0] = sp->registration[0] - h3fx_sheet_center[0] * x;
	pivot[1] = sp->registration[1] - h3fx_sheet_center[1] * y;
	memcpy(old, sp->bounds, sizeof(old));
	if (h3fx_sheet_upright)
	{
		unsigned long turned = w;

		sp->bounds[0] = 1.0f - old[3], sp->bounds[1] = 1.0f - old[2];
		sp->bounds[2] = old[0], sp->bounds[3] = old[1];
		sp->registration[0] = y - pivot[1];
		sp->registration[1] = pivot[0];
		w = h, h = turned;
	}
	else
		memcpy(sp->registration, pivot, sizeof(pivot));
	sp->bounds[0] *= (float)w / side, sp->bounds[1] *= (float)w / side;
	sp->bounds[2] *= (float)h / side, sp->bounds[3] *= (float)h / side;
	sp->registration[0] *= (float)w / side;
	sp->registration[1] *= (float)h / side;
}

/* (h3fx_sheet_for's strip, as made: its first row, rows, side) */
static unsigned long h3fx_strip_first, h3fx_strip_rows, h3fx_strip_side;

/* (the level's pixel pack) what h3fx_sheet_for's bake leaves beside the
sheet's bytes: a memo's aux */
/* (its words 32 bits on every build: the pack is the same file on a PC and the Vita) */
struct h3fx_sheet_memo
{
	unsigned int image_w, image_h;
	unsigned int strip_first, strip_rows, strip_side;
	unsigned int rows_known;
	float rows[16][3];
};

/* an RGBA image's texel at (u, v), 0..1 */
H2_ALIGN static unsigned char const *h3fx_texel(unsigned char const *rgba, unsigned long w, unsigned long h, float u, float v)
{
	unsigned long x = (unsigned long)(h2fx_clamp01(u) * (float)(w - 1) + 0.5f), y = (unsigned long)(h2fx_clamp01(v) * (float)(h - 1) + 0.5f);

	return rgba + 4 * (y * w + x);
}

/* whether a bitmap's first image holds light as it is (its curve byte: 1 the console's gamma, 2 a square, 5 sRGB; 3 and
0 are read as they are) */
H2_ALIGN static boolean h3fx_map_linear(struct h3_cache *cache, long bitmap)
{
	struct h3_cache_tag t;
	unsigned long images;
	long count;
	unsigned char curve = 0;

	if (!h3_cache_tag_get(cache, bitmap, &t) || !h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) || count <= 0 ||
		!h3_cache_read(cache, images + 0x15, 1, &curve))
	{
		return FALSE;
	}
	return curve == 0 || curve == 3;
}

/* the sheet of a base map, palette and alpha map baked in Halo 3's look
(h2fx.sheets' index), NONE. strip > 0 (a beam's thickness over its
length): the image laid along a strip that wide across a square sheet - its
u along the strip, its v across it -, the sheet's one sprite the strip (this
engine's sprite is its bounds times its bitmap's width: a long thin quad,
drawn parallel to its direction). albedo H3FX_ALBEDO_DISTORTION: a
distortion map's offsets' size, a grey (additive) */
/* (the next sheet's base map's image - a bitmap of several images, one shown at a time: a decal whose frame its
"holiday" input picks; 0 its first) */
static long h3fx_sheet_image;
void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width,
	unsigned long *height);

H2_ALIGN static short h3fx_sheet_for(struct build *build, long base, long palette, long alpha, short albedo, short blend, float palette_v,
	float strip)
{
	struct h3_cache *cache = h3fx.cache;
	struct h2fx_sheet *s;
	long tags[3], i;
	unsigned char *pixels[3];
	unsigned long widths[3], heights[3], w, h, side;
	unsigned char *out, *encoded = NULL;
	unsigned long encoded_size = 0;
	unsigned short format = 0, mipmaps = 0;
	boolean palettized = albedo == H3FX_ALBEDO_PALETTIZED || albedo == H3FX_ALBEDO_PALETTIZED_BILLBOARD_ALPHA ||
		albedo == H3FX_ALBEDO_PALETTIZED_SPRITE_ALPHA;
	boolean alpha_mapped = albedo == H3FX_ALBEDO_DIFFUSE_BILLBOARD_ALPHA || albedo == H3FX_ALBEDO_PALETTIZED_BILLBOARD_ALPHA ||
		albedo == H3FX_ALBEDO_DIFFUSE_SPRITE_ALPHA || albedo == H3FX_ALBEDO_PALETTIZED_SPRITE_ALPHA;
	char path[160];
	long made;
	long count;
	unsigned long sequences;
	struct h3_cache_tag t;
	float rects[64][4];
	long rect_count;
	unsigned long image_w, image_h;
	int memo_mode = 0;
	boolean memo_taken = FALSE;
	unsigned char memo_key[H3_PIXEL_MEMO_KEY_SIZE];
	unsigned long memo_offset = 0;

	if (base == NONE)
		return NONE;
	if (!palettized)
		palette = NONE;
	if (!alpha_mapped)
		alpha = NONE;
	for (i = 0; i < h2fx.sheet_count; i++)
	{
		struct h3fx_sheet_key const *k = &h3fx.keys[i];

		if (k->base == base && k->palette == palette && k->alpha == alpha && k->albedo == albedo && k->blend == blend &&
			fabsf(k->palette_v - palette_v) < 0.01f && fabsf(k->strip - strip) < 0.001f && fabsf(k->black - h3fx_black_cut) < 0.01f && k->light == h3fx_sheet_light &&
			fabsf(k->gain[0] - h3fx_sheet_gain[0]) < 0.01f && fabsf(k->gain[1] - h3fx_sheet_gain[1]) < 0.01f &&
			fabsf(k->gain[2] - h3fx_sheet_gain[2]) < 0.01f && k->placed == h3fx_sheet_placed && k->upright == h3fx_sheet_upright &&
			fabsf(k->center[0] - h3fx_sheet_center[0]) < 0.01f && fabsf(k->center[1] - h3fx_sheet_center[1]) < 0.01f &&
			k->image == h3fx_sheet_image)
			return (short)i;
	}
	/* (h3fx.keys holds H2FX_MAXIMUM_SHEETS - h2fx_room grows the sheets in steps of 8 past it, 224, and the
	221st sheet's key was written past the array, over the counters after it: Snowbound's crash once the decals'
	sheets came. Now h2fx_room no longer overshoots; a refused sheet counted and logged) */
	if (h2fx.sheet_count >= H2FX_MAXIMUM_SHEETS ||
		!h2fx_room((void **)&h2fx.sheets, &h2fx.sheet_capacity, h2fx.sheet_count, 8, H2FX_MAXIMUM_SHEETS, sizeof(*h2fx.sheets)))
	{
		h3fx_sheet_refused(base);
		return NONE;
	}
	/* (a billboard alpha map spans each sprite - the sprite's own 0..1 -,
	not the sheet: the base map's sprites' rectangles) */
	rect_count = 0;
	memset(rects, 0, sizeof(rects));
	if (albedo == H3FX_ALBEDO_DIFFUSE_BILLBOARD_ALPHA || albedo == H3FX_ALBEDO_PALETTIZED_BILLBOARD_ALPHA)
	{
		long sequence_count = h3fxt_sequence_count(cache, base);

		for (i = 0; i < sequence_count; i++)
		{
			struct h3fxt_sprite sprites[256];
			long sprite_count = h3fxt_sprites(cache, base, i, 0, sprites, (long)NUMBEROF(sprites)), k;

			for (k = 0; k < sprite_count && rect_count < (long)NUMBEROF(rects); k++)
			{
				memcpy(rects[rect_count], sprites[k].bounds, sizeof(rects[0]));
				if (rects[rect_count][1] > rects[rect_count][0] && rects[rect_count][3] > rects[rect_count][2])
					rect_count++;
			}
		}
	}
	tags[0] = base, tags[1] = palette, tags[2] = alpha;
	/* (the level's pixel pack, h3_level.h: the sheet as baked is a function
	of its maps' bytes and of what is hashed here - where a pack is read and
	has the key, the maps are not read and nothing is baked: the bitmap's
	bytes are the pack's, and what the bake found on the way - the sizes, the
	strip, the palette's rows - is the memo's) */
	memo_mode = h3_level_pixel_memo_mode();
	if (memo_mode)
	{
		struct h3fxt_hash hash[2];
		struct
		{
			unsigned char identity[3][H3_PIXEL_MEMO_KEY_SIZE];
			int knobs[16];          /* (int: the key the same on every build) */
			float values[8];
			float rects[64][4];
		} material;
		int half;

		memset(&material, 0, sizeof(material));
		for (i = 0; i < 3 && memo_mode; i++)
		{
			material.knobs[12 + i] = tags[i] != NONE;
			if (tags[i] != NONE && !h3_bitmap_identity(cache, tags[i], material.identity[i]))
				memo_mode = 0;
		}
		material.knobs[0] = albedo, material.knobs[1] = blend, material.knobs[2] = h3fx_sheet_light;
		material.knobs[3] = h3fx_sheet_placed, material.knobs[4] = h3fx_sheet_upright, material.knobs[5] = h3fx.sheet_side;
		material.knobs[6] = h3fx_float_add, material.knobs[7] = h3fx_linear, material.knobs[8] = h3fx_knob("HALO_H3_FX_MAP_CURVE");
		material.knobs[9] = rect_count, material.knobs[10] = palettized, material.knobs[11] = alpha_mapped;
		/* (the bitmaps' maker reads the sheet's images: its version, past the first, h3_level.h) */
		material.knobs[15] = H3_LEVEL_BITMAPS_VERSION != 1 ? H3_LEVEL_BITMAPS_VERSION : 0;
		material.values[0] = palette_v, material.values[1] = strip, material.values[2] = h3fx_black_cut;
		material.values[3] = h3fx_sheet_gain[0], material.values[4] = h3fx_sheet_gain[1], material.values[5] = h3fx_sheet_gain[2];
		memcpy(material.rects, rects, sizeof(rects));
		/* (the key: the same bytes hashed from two starts) */
		for (half = 0; half < 2; half++)
		{
			h3fxt_hash_begin(&hash[half]);
			h3fxt_hash_string(&hash[half], half ? "effect sheet 1, the second half" : "effect sheet 1");
			h3fxt_hash_bytes(&hash[half], &material, sizeof(material));
			memcpy(memo_key + 8 * half, &hash[half].value, 8);
		}
	}
	if (memo_mode == 1)
	{
		struct h3_pixel_memo memo;
		struct h3fx_sheet_memo aux;

		if (h3_level_pixel_memo_take(memo_key, &memo) && memo.aux_size == sizeof(aux))
		{
			memcpy(&aux, memo.aux, sizeof(aux));
			w = memo.width, h = memo.height;
			image_w = aux.image_w, image_h = aux.image_h;
			if (strip > 0.0f)
			{
				h3fx_strip_first = aux.strip_first;
				h3fx_strip_rows = aux.strip_rows;
				h3fx_strip_side = aux.strip_side;
			}
			h3fx.keys[h2fx.sheet_count].rows_known = aux.rows_known != 0;
			if (aux.rows_known)
				memcpy(h3fx.keys[h2fx.sheet_count].rows, aux.rows, sizeof(aux.rows));
			format = memo.format;
			mipmaps = memo.mipmaps;
			encoded = NULL;
			encoded_size = memo.size;
			memo_offset = memo.pack_offset;
			memo_taken = TRUE;
			goto sheet_bitmap;
		}
	}
	h3_bitmaps_two_channel = albedo == H3FX_ALBEDO_DISTORTION;
	h3_bitmaps_read_rgba(cache, tags, 3, pixels, widths, heights);
	h3_bitmaps_two_channel = FALSE;
	/* (another image of the base map than its first: read in the first's place; not read, the first stays) */
	if (h3fx_sheet_image > 0)
	{
		unsigned char *frame = NULL;
		unsigned long frame_w = 0, frame_h = 0;

		h3_bitmap_image_read_rgba(cache, base, h3fx_sheet_image, &frame, &frame_w, &frame_h);
		if (frame && frame_w > 0 && frame_h > 0)
		{
			h3_bitmap_free(pixels[0]);
			pixels[0] = frame;
			widths[0] = frame_w, heights[0] = frame_h;
		}
		else
			h3_bitmap_free(frame);
	}
	/* (a distortion ring's map not read - the 360's two-channel maps are
	interleaved textures, not read here -: a ring's offsets made, outward
	about three quarters out) */
	if (albedo == H3FX_ALBEDO_DISTORTION && !pixels[0] && strstr(h3_cache_tag_name(cache, base), "ring") &&
		(pixels[0] = malloc(64 * 64 * 4)) != NULL)
	{
		long x, y;

		widths[0] = heights[0] = 64;
		for (y = 0; y < 64; y++)
		{
			for (x = 0; x < 64; x++)
			{
				float dx = ((float)x + 0.5f) / 32.0f - 1.0f, dy = ((float)y + 0.5f) / 32.0f - 1.0f, d = sqrtf(dx * dx + dy * dy);
				float size = expf(-((d - 0.72f) / 0.14f) * ((d - 0.72f) / 0.14f)) * (d < 1.0f ? 1.0f : 0.0f);
				unsigned char *q = pixels[0] + 4 * (y * 64 + x);

				q[0] = (unsigned char)(127.5f + 127.0f * size * (d > 0.0f ? dx / d : 0.0f));
				q[1] = (unsigned char)(127.5f + 127.0f * size * (d > 0.0f ? dy / d : 0.0f));
				q[2] = q[3] = 255;
			}
		}
		if (h3fx.debug)
			platform_log("h3 effects: sheet %s: a distortion ring's map not read, a ring made", h3_cache_tag_name(cache, base));
	}
	if (!pixels[0] || (palette != NONE && !pixels[1]))
	{
		if (h3fx.debug)
		{
			long images_count;
			unsigned long images;

			platform_log("h3 effects: sheet %s (palette %s) could not be read (format %d)", h3_cache_tag_name(cache, base),
				palette != NONE ? h3_cache_tag_name(cache, palette) : "none",
				h3_cache_tag_get(cache, base, &t) && h3_cache_block(cache, t.address + 0x60, 0x30, &images_count, &images) && images_count > 0 ?
				(int)h3_cache_read16(cache, images + 0xC) : -1);
		}
		for (i = 0; i < 3; i++)
			h3_bitmap_free(pixels[i]);
		h3fx.left_out_sheets++;
		return NONE;
	}
	w = widths[0], h = heights[0];
	/* (an alpha map larger than its base map - a smoke's shape on a 4x4
	white: the sheet at the alpha map's size, the base map stretched over
	it; at the base map's the shape came out four texels, hard triangles) */
	if (alpha != NONE && pixels[2] && widths[2] * heights[2] > w * h && widths[2] <= 1024 && heights[2] <= 1024)
	{
		unsigned long x, y, nw = widths[2], nh = heights[2];
		unsigned char *grown = malloc(nw * nh * 4);

		if (grown)
		{
			for (y = 0; y < nh; y++)
				for (x = 0; x < nw; x++)
					memcpy(grown + 4 * (y * nw + x), pixels[0] + 4 * ((y * h / nh) * w + x * w / nw), 4);
			h3_bitmap_free(pixels[0]);
			pixels[0] = grown;
			w = nw, h = nh;
		}
	}
	/* (a map of light itself, not of its root: its colours made roots, as the rest of the sheet takes them) */
	if (h3fx_sheet_light && !palettized && albedo != H3FX_ALBEDO_DISTORTION && h3fx_knob("HALO_H3_FX_MAP_CURVE") && h3fx_map_linear(cache, base))
	{
		if (h3fx.debug)
			platform_log("h3 effects: sheet %s: a map of light", h3_cache_tag_name(cache, base));
		for (i = 0; i < (long)(4 * w * h); i++)
		{
			if ((i & 3) != 3)
				pixels[0][i] = (unsigned char)(sqrtf((float)pixels[0][i] / 255.0f) * 255.0f + 0.5f);
		}
	}
	/* the look, per texel */
	for (i = 0; i < (long)(w * h); i++)
	{
		unsigned char *p = pixels[0] + 4 * i;
		float a = (float)p[3] / 255.0f;
		float u = ((float)(i % w) + 0.5f) / (float)w, v = ((float)(i / w) + 0.5f) / (float)h;
		long r;

		for (r = 0; r < rect_count; r++)
		{
			if (u >= rects[r][0] && u <= rects[r][1] && v >= rects[r][2] && v <= rects[r][3])
			{
				u = (u - rects[r][0]) / (rects[r][1] - rects[r][0]);
				v = (v - rects[r][2]) / (rects[r][3] - rects[r][2]);
				break;
			}
		}

		if (albedo == H3FX_ALBEDO_DISTORTION)
		{
			/* (a distortion map: its red and green the screen's offset,
			signed about the middle - its size the grey, its alpha kept) */
			float dx = ((float)p[0] - 127.5f) / 127.5f, dy = ((float)p[1] - 127.5f) / 127.5f;
			unsigned char g = (unsigned char)(h2fx_clamp01(sqrtf(dx * dx + dy * dy) * a) * 255.0f + 0.5f);

			p[0] = p[1] = p[2] = g;
			a = 1.0f;
		}
		if (palettized)
		{
			/* (the base map's grey indexes the palette's row) */
			unsigned char grey = p[0] > p[1] ? (p[0] > p[2] ? p[0] : p[2]) : (p[1] > p[2] ? p[1] : p[2]);
			unsigned char const *q = h3fx_texel(pixels[1], widths[1], heights[1], (float)grey / 255.0f, palette_v);

			p[0] = q[0], p[1] = q[1], p[2] = q[2];
			a = (float)q[3] / 255.0f;
		}
		if (alpha != NONE && pixels[2])
		{
			unsigned char const *q = h3fx_texel(pixels[2], widths[2], heights[2], u, v);

			a *= (float)q[3] / 255.0f;
		}
		else if (alpha != NONE && alpha == base)
			a *= (float)p[3] / 255.0f;
		/* (a palettized additive one - a plasma's glow -: its palette's
		alpha its intensity, the colour times it: the palette's dark end can
		be a full colour of no alpha, and 100's drones' plasma drew as
		magenta squares) */
		/* (the frame holds the square root of its light, and what is added is the texel's light times its alpha: the
		square root of the alpha with the texel as stored) */
		float added = h3fx_sheet_light ? sqrtf(a) : a;

		if ((blend == H3FX_BLEND_ADDITIVE || blend == H3FX_BLEND_ADD_SRC_TIMES_DSTALPHA) && palettized)
		{
			float a = added;

			p[0] = (unsigned char)((float)p[0] * a + 0.5f);
			p[1] = (unsigned char)((float)p[1] * a + 0.5f);
			p[2] = (unsigned char)((float)p[2] * a + 0.5f);
		}
		if (blend == H3FX_BLEND_ADDITIVE || blend == H3FX_BLEND_ADD_SRC_TIMES_DSTALPHA)
			a = 1.0f;
		/* (add_src_times_srcalpha: its colour times its alpha here - this
		engine adds a particle's colour as it is: the fireballs drew as
		bright squares) */
		/* (and pre_multiplied_alpha's: this engine's alpha multiply add adds
		its colour as it is over the frame darkened by its alpha - the
		explosions' rolling smoke drew as squares) */
		/* (the black frag smoke: the particle's black point - its
		emitter's "alpha black point" (h3_fx_tags.c reads it; h3fx_black_cut) on a
		render method whose black_point option is on: what is under it gone, the
		rest stretched, as h3_menu_effects.inc's cut - INFERRED from the option's
		name, not yet confirmed against the original game) */
		if (h3fx_black_cut > 0.001f)
			a = h3fx_black_cut >= 0.999f ? 0.0f : h2fx_clamp01((a - h3fx_black_cut) / (1.0f - h3fx_black_cut));
		if (blend == H3FX_BLEND_ADD_SRC_TIMES_SRCALPHA || blend == H3FX_BLEND_PRE_MULTIPLIED_ALPHA)
		{
			float times = h3fx_sheet_light && blend == H3FX_BLEND_ADD_SRC_TIMES_SRCALPHA ? sqrtf(a) : a;

			p[0] = (unsigned char)((float)p[0] * times + 0.5f);
			p[1] = (unsigned char)((float)p[1] * times + 0.5f);
			p[2] = (unsigned char)((float)p[2] * times + 0.5f);
		}
		{
			int c;

			boolean added_light = h3fx_sheet_light && (blend == H3FX_BLEND_ADDITIVE || blend == H3FX_BLEND_ADD_SRC_TIMES_DSTALPHA ||
				blend == H3FX_BLEND_ADD_SRC_TIMES_SRCALPHA);

			for (c = 0; c < 3; c++)
			{
				if (h3fx_sheet_gain[c] != 1.0f || added_light)
				{
					/* (the texel is a root: its cube's root is H3FX_ADDED_POWER of its light; on the float frame, the
					root itself - h3fx_added_power) */
					float root = (float)p[c] / 255.0f, lit = 255.0f * (added_light && !h3fx_float_add ? root * sqrtf(root) : h3fx_linear ? root * root : root) *
						h3fx_sheet_gain[c] + 0.5f;

					p[c] = (unsigned char)(lit > 255.0f ? 255.0f : lit);
				}
			}
		}
		p[3] = (unsigned char)(a * 255.0f + 0.5f);
	}
	/* (its palette's rows' mean colours: an animated palette's - an
	explosion's white-hot to orange to dark - followed over a particle's
	life by its colour samples, h3fx_emitter_make) */
	h3fx.keys[h2fx.sheet_count].rows_known = FALSE;
	if (palettized && pixels[1])
	{
		long row, x;

		for (row = 0; row < 16; row++)
		{
			float sum[3] = { 0.0f, 0.0f, 0.0f };

			for (x = 0; x < 32; x++)
			{
				unsigned char const *q = h3fx_texel(pixels[1], widths[1], heights[1], (float)x / 31.0f, (float)row / 15.0f);
				int c;

				for (c = 0; c < 3; c++)
					sum[c] += (float)q[c] / 255.0f;
			}
			for (x = 0; x < 3; x++)
				h3fx.keys[h2fx.sheet_count].rows[row][x] = sum[x] / 32.0f;
		}
		h3fx.keys[h2fx.sheet_count].rows_known = TRUE;
	}
	h3_bitmap_free(pixels[1]);
	h3_bitmap_free(pixels[2]);
	/* (a strip: the image along rows strip_first.. of a square, the rest
	clear) */
	if (strip > 0.0f)
	{
		unsigned long side_s = 32, x, y, rows;
		unsigned char *square;

		/* (the sheet's side - its rows across the strip as few as two) */
		while (side_s < (unsigned long)h3fx.sheet_side)
			side_s *= 2;
		rows = (unsigned long)(strip * (float)side_s + 0.5f);
		if (rows < 2)
			rows = 2;
		if (rows > side_s)
			rows = side_s;
		square = calloc(side_s * side_s, 4);
		if (!square)
		{
			h3_bitmap_free(pixels[0]);
			return NONE;
		}
		h3fx_strip_first = ((side_s - rows) / 2) & ~3UL;
		h3fx_strip_rows = rows;
		h3fx_strip_side = side_s;
		for (y = 0; y < rows; y++)
			for (x = 0; x < side_s; x++)
				memcpy(square + 4 * ((h3fx_strip_first + y) * side_s + x), pixels[0] + 4 * (((y * h) / rows) * w + (x * w) / side_s), 4);
		h3_bitmap_free(pixels[0]);
		pixels[0] = square;
		w = h = side_s;
	}
	/* (sides powers of two, at most the sheet's side: halved, a nearest
	resample to a power of two first) */
	{
		unsigned long pw = 4, ph = 4;

		while (pw < w && pw < 4096)
			pw *= 2;
		while (ph < h && ph < 4096)
			ph *= 2;
		if (pw != w || ph != h)
		{
			unsigned char *resized = malloc(pw * ph * 4);
			unsigned long x, y;

			if (!resized)
			{
				h3_bitmap_free(pixels[0]);
				return NONE;
			}
			for (y = 0; y < ph; y++)
				for (x = 0; x < pw; x++)
					memcpy(resized + 4 * (y * pw + x), pixels[0] + 4 * ((y * h / ph) * w + x * w / pw), 4);
			h3_bitmap_free(pixels[0]);
			pixels[0] = resized;
			w = pw, h = ph;
		}
		side = h3fx.sheet_side;
		while ((w > side || h > side) && w > 4 && h > 4)
		{
			unsigned long x, y, c;

			for (y = 0; y < h / 2; y++)
				for (x = 0; x < w / 2; x++)
					for (c = 0; c < 4; c++)
						pixels[0][4 * (y * (w / 2) + x) + c] = (unsigned char)((pixels[0][4 * (2 * y * w + 2 * x) + c] +
							pixels[0][4 * (2 * y * w + 2 * x + 1) + c] + pixels[0][4 * ((2 * y + 1) * w + 2 * x) + c] +
							pixels[0][4 * ((2 * y + 1) * w + 2 * x + 1) + c] + 2) / 4);
			w /= 2, h /= 2;
		}
	}
	image_w = w, image_h = h;
	if (h3fx_sheet_placed && strip <= 0.0f && (h3fx_sheet_upright || w != h))
	{
		unsigned long page = w > h ? w : h, x, y;
		unsigned char *turned = calloc(page * page, 4);

		if (!turned)
		{
			h3_bitmap_free(pixels[0]);
			return NONE;
		}
		for (y = 0; y < h; y++)
			for (x = 0; x < w; x++)
				memcpy(turned + 4 * (h3fx_sheet_upright ? x * page + (h - 1 - y) : y * page + x), pixels[0] + 4 * (y * w + x), 4);
		h3_bitmap_free(pixels[0]);
		pixels[0] = turned;
		w = h = page;
	}
	out = pixels[0];
	/* (HALO_H3_FX_SHEET_DUMP=1: each sheet as baked, fx-sheet-N.pam in the
	working folder - tests) */
	if (getenv("HALO_H3_FX_SHEET_DUMP") && atoi(getenv("HALO_H3_FX_SHEET_DUMP")))
	{
		char dump[64];
		FILE *f;

		snprintf(dump, sizeof(dump), "fx-sheet-%ld.pam", h2fx.sheet_count);
		if ((f = fopen(dump, "wb")) != NULL)
		{
			fprintf(f, "P7\nWIDTH %lu\nHEIGHT %lu\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
			fwrite(out, 4, w * h, f);
			fclose(f);
		}
	}
	if (!h3_level_image_encode(out, w, h, &encoded, &encoded_size, &format, &mipmaps))
	{
		h3_bitmap_free(out);
		return NONE;
	}
	h3_bitmap_free(out);
sheet_bitmap:
	snprintf(path, sizeof(path), "h3\\fx\\%s %ld", tag_short_name(h3_cache_tag_name(cache, base)), h2fx.sheet_count);
	made = bitmap_made(build, path, (unsigned short)w, (unsigned short)h, format, mipmaps, 0, encoded, encoded_size);
	if (made == NONE)
		return NONE;
	if (memo_taken)
	{
		/* (no pixels: the pack's bytes - h3_sandbox_pixels_flush makes them its range of the level's file) */
		build->bitmaps[made].memo = BITMAP_MEMO_TAKEN;
		memcpy(build->bitmaps[made].memo_key, memo_key, sizeof(memo_key));
		build->bitmaps[made].memo_pack_offset = memo_offset;
	}
	else if (memo_mode == 2)
	{
		struct h3_pixel_memo memo;
		struct h3fx_sheet_memo aux;

		memset(&memo, 0, sizeof(memo));
		memset(&aux, 0, sizeof(aux));
		aux.image_w = image_w, aux.image_h = image_h;
		if (strip > 0.0f)
		{
			aux.strip_first = h3fx_strip_first;
			aux.strip_rows = h3fx_strip_rows;
			aux.strip_side = h3fx_strip_side;
		}
		aux.rows_known = h3fx.keys[h2fx.sheet_count].rows_known;
		if (aux.rows_known)
			memcpy(aux.rows, h3fx.keys[h2fx.sheet_count].rows, sizeof(aux.rows));
		memo.width = (unsigned short)w, memo.height = (unsigned short)h;
		memo.format = format, memo.mipmaps = mipmaps;
		memo.size = encoded_size;
		memo.aux_size = sizeof(aux);
		memcpy(memo.aux, &aux, sizeof(aux));
		h3_level_pixel_memo_note(memo_key, &memo, encoded);
		build->bitmaps[made].memo = BITMAP_MEMO_NOTED;
		memcpy(build->bitmaps[made].memo_key, memo_key, sizeof(memo_key));
	}
	s = &h2fx.sheets[h2fx.sheet_count];
	memset(s, 0, sizeof(*s));
	s->h2_tag = NONE;
	s->images[0] = made;
	s->image_count = 1;
	/* its sequences and sprites: the base map's (its first image's sprites
	alone), else the image whole (a strip's: the strip) */
	if (strip > 0.0f)
	{
		struct h2fx_sprite *sp = &s->sprites[0];
		float scale = (float)w / (float)h3fx_strip_side;

		sp->image = 0;
		sp->bounds[0] = 0.0f, sp->bounds[1] = 1.0f;
		sp->bounds[2] = (float)h3fx_strip_first * scale / (float)w;
		sp->bounds[3] = (float)(h3fx_strip_first + h3fx_strip_rows) * scale / (float)w;
		sp->registration[0] = 0.5f;
		sp->registration[1] = 0.5f * (sp->bounds[3] - sp->bounds[2]);
		s->sprite_count = 1;
		s->sequences[0].first = 0;
		s->sequences[0].count = 1;
		s->sequence_count = 1;
	}
	else
	{
		long sequence_count = h3fxt_sequence_count(cache, base);

		for (i = 0; i < sequence_count && s->sequence_count < H2FX_MAXIMUM_SHEET_SEQUENCES; i++)
		{
			struct h2fx_sequence *o = &s->sequences[s->sequence_count];
			struct h3fxt_sprite sprites[H2FX_MAXIMUM_SHEET_SPRITES];
			long sprite_count = h3fxt_sprites(cache, base, i, 0, sprites, H2FX_MAXIMUM_SHEET_SPRITES - s->sprite_count), k;

			o->first = (short)s->sprite_count;
			o->count = 0;
			for (k = 0; k < sprite_count; k++)
			{
				struct h2fx_sprite *sp = &s->sprites[s->sprite_count];

				sp->image = 0;
				memcpy(sp->bounds, sprites[k].bounds, sizeof(sp->bounds));
				memcpy(sp->registration, sprites[k].registration, sizeof(sp->registration));
				s->sprite_count++;
				o->count++;
			}
			if (o->count > 0)
				s->sequence_count++;
		}
	}
	if (s->sequence_count == 0)
	{
		struct h2fx_sprite *sp = &s->sprites[0];

		sp->image = 0;
		sp->bounds[0] = 0.0f, sp->bounds[1] = 1.0f, sp->bounds[2] = 0.0f, sp->bounds[3] = 1.0f;
		sp->registration[0] = sp->registration[1] = 0.5f;
		s->sprite_count = 1;
		s->sequences[0].first = 0;
		s->sequences[0].count = 1;
		s->sequence_count = 1;
	}
	s->real_sequence_count = s->sequence_count;
	h3fx.keys[h2fx.sheet_count].base = base;
	h3fx.keys[h2fx.sheet_count].image = h3fx_sheet_image;
	h3fx.keys[h2fx.sheet_count].palette = palette;
	h3fx.keys[h2fx.sheet_count].alpha = alpha;
	h3fx.keys[h2fx.sheet_count].albedo = albedo;
	h3fx.keys[h2fx.sheet_count].blend = blend;
	h3fx.keys[h2fx.sheet_count].palette_v = palette_v;
	h3fx.keys[h2fx.sheet_count].strip = strip;
	h3fx.keys[h2fx.sheet_count].black = h3fx_black_cut;
	for (i = 0; h3fx_sheet_placed && strip <= 0.0f && i < s->sprite_count; i++)
		h3fx_sprite_place(&s->sprites[i], image_w, image_h);
	h3fx.keys[h2fx.sheet_count].light = h3fx_sheet_light;
	h3fx.keys[h2fx.sheet_count].placed = h3fx_sheet_placed;
	h3fx.keys[h2fx.sheet_count].upright = h3fx_sheet_upright;
	memcpy(h3fx.keys[h2fx.sheet_count].center, h3fx_sheet_center, sizeof(h3fx_sheet_center));
	memcpy(h3fx.keys[h2fx.sheet_count].gain, h3fx_sheet_gain, sizeof(h3fx_sheet_gain));
	if (h3fx.debug)
		platform_log("h3 effects: sheet %ld: %s (albedo %d, blend %d, palette %s v %.2f, alpha %s, strip %.3f): %lux%lu, %ld sequences, %ld sprites",
			h2fx.sheet_count, h3_cache_tag_name(cache, base), (int)albedo, (int)blend, palette != NONE ? h3_cache_tag_name(cache, palette) : "none",
			palette_v, alpha != NONE ? h3_cache_tag_name(cache, alpha) : "none", strip, w, h, s->sequence_count, s->sprite_count);
	return (short)h2fx.sheet_count++;
}

/* a particle model's (pmdf) stand-in sheet: this engine draws a particle
as a sprite (the particle models' meshes - h2fx_mesh_write - are not read
by this branch's renderer), so the model is drawn as its silhouette - a
rounded bar of its two longest sides' proportion (a casing), or a lumpy
chunk when they are near equal (debris) - in its base map's mean colour,
lit from above (h2fx.sheets' index, NONE). Its model's size: the pmdf's
compression bounds (0x10: 0x2C each, x/y/z ranges at 4/0xC/0x14) - *length
its longest side, *aspect its longest over its second */
H2_ALIGN static short h3fx_model_sheet_for(struct build *build, long pmdf, long base_map, float *length, float *aspect)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	struct h2fx_sheet *s;
	long count, i, made;
	unsigned long info;
	float side[3], tmp, mean[3] = { 0.62f, 0.55f, 0.42f };
	enum { W = 32, H = 32 };
	unsigned char *rgba, *encoded = NULL;
	unsigned long encoded_size = 0;
	unsigned short format = 0, mipmaps = 0;
	char path[160];
	boolean chunk;

	*length = 0.0f, *aspect = 1.0f;
	if (pmdf == NONE || !h3_cache_tag_get(cache, pmdf, &t) || !h3_cache_block(cache, t.address + 0x10, 0x2C, &count, &info) || count < 1)
		return NONE;
	for (i = 0; i < 3; i++)
	{
		side[i] = h3_cache_readf(cache, info + 8 + 8 * (unsigned long)i) - h3_cache_readf(cache, info + 4 + 8 * (unsigned long)i);
		if (!(side[i] >= 0.0f) || side[i] > 10.0f)
			return NONE;
	}
	/* (longest first) */
	for (i = 0; i < 2; i++)
	{
		long j;

		for (j = 0; j < 2 - i; j++)
		{
			if (side[j] < side[j + 1])
				tmp = side[j], side[j] = side[j + 1], side[j + 1] = tmp;
		}
	}
	if (!(side[0] > 0.0f))
		return NONE;
	*length = side[0];
	*aspect = side[1] > 0.0f ? side[0] / side[1] : 4.0f;
	if (*aspect > 6.0f)
		*aspect = 6.0f;
	chunk = *aspect < 1.6f;
	for (i = 0; i < h2fx.sheet_count; i++)
	{
		if (h3fx.keys[i].albedo == -1 && h3fx.keys[i].base == pmdf)
			return (short)i;
	}
	/* (h3fx.keys holds H2FX_MAXIMUM_SHEETS; a refused one counted and logged) */
	if (h2fx.sheet_count >= H2FX_MAXIMUM_SHEETS ||
		!h2fx_room((void **)&h2fx.sheets, &h2fx.sheet_capacity, h2fx.sheet_count, 8, H2FX_MAXIMUM_SHEETS, sizeof(*h2fx.sheets)))
	{
		h3fx_sheet_refused(pmdf);
		return NONE;
	}
	/* (its colour: the base map's opaque texels' mean) */
	if (base_map != NONE)
	{
		long tags[1];
		unsigned char *pixels[1];
		unsigned long widths[1], heights[1];
		float sum[3] = { 0.0f, 0.0f, 0.0f }, n = 0.0f;

		tags[0] = base_map;
		h3_bitmaps_read_rgba(cache, tags, 1, pixels, widths, heights);
		if (pixels[0])
		{
			unsigned long k, texels = widths[0] * heights[0];

			for (k = 0; k < texels; k++)
			{
				unsigned char const *p = pixels[0] + 4 * k;

				if (p[3] < 128)
					continue;
				sum[0] += p[0], sum[1] += p[1], sum[2] += p[2];
				n += 1.0f;
			}
			if (n > 0.0f)
			{
				for (k = 0; k < 3; k++)
					mean[k] = sum[k] / n / 255.0f;
			}
			h3_bitmap_free(pixels[0]);
		}
	}
	rgba = calloc(W * H, 4);
	if (!rgba)
		return NONE;
	/* the silhouette: a bar (half width 1/aspect of its half length) with
	round ends, or a chunk (a disc of a radius wobbling by angle); shaded by
	the height across it (lit from above), an edge a little darker */
	{
		float half_l = 0.46f, half_w = chunk ? 0.46f : 0.46f / *aspect;
		long x, y;

		if (half_w < 0.07f)
			half_w = 0.07f;
		for (y = 0; y < H; y++)
		{
			for (x = 0; x < W; x++)
			{
				float u = ((float)x + 0.5f) / (float)W - 0.5f, v = ((float)y + 0.5f) / (float)H - 0.5f;
				float inside, across;
				unsigned char *p = rgba + 4 * (y * W + x);
				long c;

				if (chunk)
				{
					float a = atan2f(v, u), r = sqrtf(u * u + v * v);
					float edge = half_l * (0.78f + 0.12f * sinf(3.0f * a + 0.7f) + 0.1f * sinf(5.0f * a + 2.1f));

					inside = (edge - r) / 0.04f;
					across = v / half_l;
				}
				else
				{
					float du = fabsf(u) - (half_l - half_w), d;

					du = du > 0.0f ? du : 0.0f;
					d = sqrtf(du * du + v * v);
					inside = (half_w - d) / 0.03f;
					across = v / half_w;
				}
				if (inside <= 0.0f)
					continue;
				for (c = 0; c < 3; c++)
				{
					float shade = 1.15f - 0.55f * (across * 0.5f + 0.5f) - (inside < 1.0f ? 0.25f : 0.0f);

					p[c] = (unsigned char)(h2fx_clamp01(mean[c] * shade) * 255.0f + 0.5f);
				}
				p[3] = (unsigned char)(h2fx_clamp01(inside) * 255.0f + 0.5f);
			}
		}
	}
	if (!h3_level_image_encode(rgba, W, H, &encoded, &encoded_size, &format, &mipmaps))
	{
		free(rgba);
		return NONE;
	}
	free(rgba);
	snprintf(path, sizeof(path), "h3\\fx\\model %s %ld", tag_short_name(h3_cache_tag_name(cache, pmdf)), h2fx.sheet_count);
	made = bitmap_made(build, path, W, H, format, mipmaps, 0, encoded, encoded_size);
	if (made == NONE)
		return NONE;
	s = &h2fx.sheets[h2fx.sheet_count];
	memset(s, 0, sizeof(*s));
	s->h2_tag = NONE;
	s->images[0] = made;
	s->image_count = 1;
	s->sprites[0].image = 0;
	s->sprites[0].bounds[0] = 0.0f, s->sprites[0].bounds[1] = 1.0f, s->sprites[0].bounds[2] = 0.0f, s->sprites[0].bounds[3] = 1.0f;
	s->sprites[0].registration[0] = s->sprites[0].registration[1] = 0.5f;
	s->sprite_count = 1;
	s->sequences[0].first = 0;
	s->sequences[0].count = 1;
	s->sequence_count = s->real_sequence_count = 1;
	memset(&h3fx.keys[h2fx.sheet_count], 0, sizeof(h3fx.keys[h2fx.sheet_count]));
	h3fx.keys[h2fx.sheet_count].base = pmdf;
	h3fx.keys[h2fx.sheet_count].palette = h3fx.keys[h2fx.sheet_count].alpha = NONE;
	h3fx.keys[h2fx.sheet_count].albedo = -1;
	if (h3fx.debug)
		platform_log("h3 effects: sheet %ld: model %s's silhouette (%s, length %.3f, aspect %.2f, colour %.2f %.2f %.2f)", h2fx.sheet_count,
			h3_cache_tag_name(cache, pmdf), chunk ? "chunk" : "bar", *length, *aspect, mean[0], mean[1], mean[2]);
	return (short)h2fx.sheet_count++;
}

/* ---------- private code: emitters */

/* a particle model's mesh read for the particles that are drawn as it (h2fx.made_meshes' index plus one; 0 if it
cannot be read): an energy shell, a blast's ring. Its texture coordinates are its base map's own. Read once a model.
Its axes are its location's: at the "up" one (upright) its x is the world's up and its z the y across it - the bubble
shield's glow, a band round its middle, stands as a ring about its centre, not as a belt along the ground.
HALO_H3_FX_MODEL_UP=0: the world's axes, as before */
H2_ALIGN static short h3fx_made_mesh_for(long pmdf, boolean upright)
{
	struct h2fx_made_mesh *mesh;
	long i, key = upright ? ~pmdf : pmdf;

	for (i = 0; i < h2fx.made_mesh_count; i++)
	{
		if (h2fx.made_meshes[i].key == key)
			return h2fx.made_meshes[i].triangle_count > 0 ? (short)(i + 1) : 0;
	}
	if (h2fx.made_mesh_count >= (long)NUMBEROF(h2fx.made_meshes))
		return 0;
	mesh = &h2fx.made_meshes[h2fx.made_mesh_count++];
	memset(mesh, 0, sizeof(*mesh));
	mesh->key = key;
	/* (a mesh past what one draw's vertices hold - four a triangle - is not drawn as itself) */
	if (!h3_particle_model_read(h3fx.cache, pmdf, &mesh->vertices, &mesh->vertex_count, &mesh->triangles, &mesh->triangle_count) ||
		mesh->triangle_count > 2048)
	{
		free(mesh->vertices);
		free(mesh->triangles);
		mesh->vertices = NULL, mesh->triangles = NULL;
		mesh->vertex_count = mesh->triangle_count = 0;
		return 0;
	}
	for (i = 0; upright && i < mesh->vertex_count; i++)
	{
		float *v = &mesh->vertices[5 * i], x = v[0];

		v[0] = v[1], v[1] = v[2], v[2] = x;
	}
	if (h3fx.debug)
	{
		float low[5] = { 1e30f, 1e30f, 1e30f, 1e30f, 1e30f }, high[5] = { -1e30f, -1e30f, -1e30f, -1e30f, -1e30f };
		long k;

		for (i = 0; i < mesh->vertex_count; i++)
		{
			for (k = 0; k < 5; k++)
			{
				float v = mesh->vertices[5 * i + k];

				low[k] = v < low[k] ? v : low[k];
				high[k] = v > high[k] ? v : high[k];
			}
		}
		platform_log("h3 effects: model %s read: %ld vertices, %ld triangles, x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f, u %.3f..%.3f v %.3f..%.3f",
			h3_cache_tag_name(h3fx.cache, pmdf), mesh->vertex_count, mesh->triangle_count, low[0], high[0], low[1], high[1], low[2], high[2],
			low[3], high[3], low[4], high[4]);
	}
	return (short)h2fx.made_mesh_count;
}

/* this engine's framebuffer blend of Halo 3's blend mode (0 alpha blend, 1
multiply, 2 double multiply, 3 add, 6 component max, 7 alpha multiply add),
NONE: not drawn */
H2_ALIGN static short h3fx_blend(short mode)
{
	switch (mode)
	{
		case H3FX_BLEND_ADDITIVE:
		case H3FX_BLEND_ADD_SRC_TIMES_DSTALPHA:
		case H3FX_BLEND_ADD_SRC_TIMES_SRCALPHA:
			return 3;
		case H3FX_BLEND_MULTIPLY:
			return 1;
		case H3FX_BLEND_DOUBLE_MULTIPLY:
			return 2;
		case H3FX_BLEND_MAXIMUM:
			return 6;
		case H3FX_BLEND_MULTIPLY_ADD:
		case H3FX_BLEND_PRE_MULTIPLIED_ALPHA:
			return 7;
		case H3FX_BLEND_OPAQUE:
		case H3FX_BLEND_ALPHA_BLEND:
		case H3FX_BLEND_INV_ALPHA_BLEND:
		default:
			return 0;
	}
}

/* the particle physics' kind of a Halo 3 particle physics (pmov), by name
and by the emitter's acceleration */
H2_ALIGN static short h3fx_physics_kind(long pmov)
{
	char const *name = pmov != NONE ? tag_short_name(h3_cache_tag_name(h3fx.cache, pmov)) : "";

	if (strstr(name, "spark") || strstr(name, "ember"))
		return _h2fx_physics_light;
	if (strstr(name, "debris") || strstr(name, "chunk") || strstr(name, "collide") || strstr(name, "bounce") || strstr(name, "shell") ||
		strstr(name, "gravity") || strstr(name, "heavy"))
		return _h2fx_physics_debris;
	return _h2fx_physics_drift;
}

/* an emitter's own particle physics (its movements 0x17C, 0x18 each: a kind at 0, its parameters at 4 - 0x24 each, the
number at 0, a constant at 0x1C): the physics' (kind 0) gravity - of the world's: 1 falls, -0.2 rises - and air friction,
its velocity's loss a second; *collides whether it has the collider's (kind 1). An emitter with none moves straight on.
They are the emitter's own values, not its template's: a powerup's streaks are its default's with a friction of 5, and
stop 0.1 to 0.2 from its middle */
H2_ALIGN static void h3fx_movements(unsigned long emitter, float *gravity, float *drag, boolean *collides)
{
	struct h3_cache *cache = h3fx.cache;
	long count, k, parameter_count, q;
	unsigned long movements, parameters;

	*gravity = *drag = 0.0f;
	*collides = FALSE;
	if (!h3_cache_block(cache, emitter + h3fxt_emitter_at(H3FXT_EMITTER_MOVEMENTS), 0x18, &count, &movements))
		return;
	for (k = 0; k < count && k < 8; k++)
	{
		unsigned long movement = movements + 0x18 * (unsigned long)k;
		short kind = h3_cache_read16(cache, movement);

		if (kind == 1)
			*collides = TRUE;
		if (kind != 0 || !h3_cache_block(cache, movement + 4, 0x24, &parameter_count, &parameters))
			continue;
		for (q = 0; q < parameter_count && q < 8; q++)
		{
			unsigned long parameter = parameters + 0x24 * (unsigned long)q;
			unsigned long number = h3_cache_read32(cache, parameter);
			float value = h3_cache_readf(cache, parameter + 0x1C);

			if (!(fabsf(value) < 100.0f))
				continue;
			if (number == 0)
				*gravity = value;
			else if (number == 1)
				*drag = value < 0.0f ? 0.0f : value > 20.0f ? 20.0f : value;
		}
	}
}

/* what an emitter's function's input is as a particle of it flies (h2_particle_styles.h's H3_PARTICLE_INPUT_*, by
Assembly's names for the numbers): the particle's age; a random number - the particle's random and its correlations
(2, 4..7), and the system's and location's (3, 8, 9, 16) and the numbers past the named ones (21 on: seen as range
inputs alone), which are given the particle's own here, a stand-in: one a system in the original; the rest (the
system's age, the emission time, the level of detail, the effect's scales...) held at a half, a stand-in */
H2_ALIGN static unsigned char h3fx_input_kind(unsigned char input)
{
	if (input == 0)
		return H3_PARTICLE_INPUT_AGE;
	if ((input >= 2 && input <= 9) || input == 0x10 || input >= 0x15)
		return H3_PARTICLE_INPUT_RANDOM;
	return H3_PARTICLE_INPUT_HELD;
}

/* an emitter's particles' self acceleration (its property 0x188 and the two vectors after it, 0x1A8 and 0x1B4: world
units a second squared) added to the level's table: *number its number there, 0 when it has none; local: its system's
coordinates are its effect's own (the vector is in them: a grav lift's sparks sped along the lift). The property's
function says where between the two vectors a particle's acceleration is: 0 the first, 1 the second - an emitter
with one constant acceleration has it in the first, the function 0 (a smoke blown aside: 2 0 -0.2), or in the second,
the function 1. Read as a turn from the first's direction to the second's with the length going from the one's to
the other's (h3_particle_acceleration), a stand-in for what lies between and past the ends, by what the maps hold:
pairs of equal length a little off opposite (0.25 -0.25 0 and -0.246 0.25 0) or a quarter turn apart (0 1 0 and
1 0 0) under functions that range over -1..1 or 0..4, a particle's random number their range input - every level
direction as a turn, one side only as a straight line between. FALSE: the table is full */
H2_ALIGN static boolean h3fx_self_acceleration(struct h3fxt_emitter const *e, boolean local, unsigned char *number)
{
	struct h3fxt_function const *f = &e->acceleration;
	struct h3_particle_acceleration a;
	float inputs[32], most = 0.0f;
	int i, k;

	*number = 0;
	memset(&a, 0, sizeof(a));
	for (k = 0; k < 3; k++)
	{
		if (!(fabsf(e->acceleration_from[k]) < 1000.0f) || !(fabsf(e->acceleration_to[k]) < 1000.0f))
			return TRUE;
		a.from[k] = e->acceleration_from[k];
		a.to[k] = e->acceleration_to[k];
		most += fabsf(a.from[k]) + fabsf(a.to[k]);
	}
	if (!(most > 0.0f))
		return TRUE;
	a.input = h3fx_input_kind(f->input);
	a.input_number = f->input;
	a.range = f->range == f->input ? a.input : h3fx_input_kind(f->range);
	a.range_number = f->range;
	a.local = local != 0;
	for (k = 0; f->present && k < H3_PARTICLE_ACCELERATION_SAMPLES; k++)
	{
		float x = (float)k / (float)(H3_PARTICLE_ACCELERATION_SAMPLES - 1);

		for (i = 0; i < 32; i++)
			inputs[i] = 0.5f;
		inputs[f->input & 31] = x;
		if (f->range != f->input)
			inputs[f->range & 31] = 0.0f;
		a.low[k] = h3fxt_value(f, inputs, 32, 0, H3FXT_RULE_UNCLAMPED);
		if (f->range != f->input)
			inputs[f->range & 31] = 1.0f;
		a.high[k] = h3fxt_value(f, inputs, 32, 0, H3FXT_RULE_UNCLAMPED);
		if (!(fabsf(a.low[k]) < 64.0f))
			a.low[k] = 0.0f;
		if (!(fabsf(a.high[k]) < 64.0f))
			a.high[k] = 0.0f;
	}
	*number = h3_particle_acceleration_add(&a);
	return *number != 0;
}

static int h3fx_emitter_refused;

/* a particle's light. Halo 3 adds a particle's texel times its colour, its intensity (many times white for a flash) and
the exposure to a frame of light; this engine's frame on a Halo 3 level holds the square root of its light, white at most.
A blended one's is the product's square root. An added one's is not: over a frame that holds D already, light L makes it
sqrt(D^2 + L), and the part of what is left to white it takes is (sqrt(D^2 + L) - D) / (1 - D) - for the middling D of a
level (0.25) L to the 0.75 within a tenth. So an added particle is drawn with that power of its light, each draw taking
its part of what is left (soft_add), several draws for one past white and the rest of it baked in the sheet (each texel
held at white).
HALO_H3_FX_LIGHT=0: colours held at white, additive particles at their size and colour of birth, as before.
HALO_H3_FX_LIGHT_SCALE (1): the light times this (tests).
On the frame pass's float frame (h3fx_float_add) it is simpler. That frame holds light past white - a sun-lit
surface's root goes past 1 -, and "its part of what is left to white" took light away from every such pixel: the
assault rifle's flash over Valhalla's sunlit grass drew as a lilac blot, the grass's colour turned over, and a
flash could never be brighter than the bake's white. There an added particle is drawn with the square root of its
light, plainly added (its root over a black place, near it over a dark one; more draws for more light:
h3fx_most_layers), and at the frame's exposure, not the bake's: the pass adds what the effects drew as drawn, so
each frame an added particle's colour is times the root of the frame's exposure over the bake's
(h3_frame_particle_scale, h2_particle_styles.c). HALO_H3_FX_FLOAT_ADD=0: as on a frame without the pass.
Roots added over a lit surface still gave too much: sqrt(D^2 + L) is less than D + sqrt(L), so a flash's faint halo
reached white wherever its root passed what was left to white, and the whole sprite read white at its quad's size (the
assault rifle's flash in first person over Sandtrap's sand: white to 90-100 px, the original's light halves by 45-50;
a frag's flash a white wall). So (h3fx_linear, h3_frame_particles_linear) an added particle draws its light itself -
its texel's light (the root squared) times its light, at the frame's exposure -, and only additive particles mark the
frame's alpha: where they did, the pass adds what they drew to the level's light, sqrt(s^2 + L) (d3d8_gl.c,
h3_frame_bgfx.inl). Its falloff survives and the flash halves at 42-58 px. Steady streams' lights then add as in
Halo 3 (h3fx_crowd_share). HALO_H3_FX_LINEAR=0: roots, as before */
#define H3FX_ADDED_POWER 0.75f

/* the power of its light an added particle is drawn with */
H2_ALIGN static float h3fx_added_power(void)
{
	return h3fx_linear ? 1.0f : h3fx_float_add ? 0.5f : H3FX_ADDED_POWER;
}

/* a share of a particle's light as this frame takes it (blend: this engine's) */
H2_ALIGN static float h3fx_light_share(float light, short blend)
{
	return light > 0.0f ? powf(light, blend == 3 ? h3fx_added_power() : 0.5f) : 0.0f;
}

struct h3fx_light
{
	float gain[3];              /* the sheet's */
	float times[3];             /* the birth tint's, when the sheet has none */
	long layers;
};

H2_ALIGN static boolean h3fx_light_on(void)
{
	return h3fx_knob("HALO_H3_FX_LIGHT");
}

/* a function's bounds (h2fx_bounds), over its whole curve for one of the effect's B scale while that scale runs over a
round's flight (h3fx_scale_b_flies, made a random input there): its two ends, nothing on the flamethrower's curves, were
all h2fx_bounds looked at */
H2_ALIGN static void h3fx_bounds(struct h2fx_function const *f, float none, float bounds[2])
{
	int q;

	h2fx_bounds(f, none, bounds);
	if (!h3fx_scale_b_flies || !f->present || f->input != 2)
		return;
	for (q = 0; q <= 20; q++)
	{
		float v = h2fx_scalar(f, 0.05f * (float)q, 0.5f, none);

		if (v < bounds[0])
			bounds[0] = v;
		if (v > bounds[1])
			bounds[1] = v;
	}
}

enum { H3FX_MOST_LAYERS = 4 };

/* the most draws a particle's light is drawn in (each at most white): on the float frame, its light itself, more */
H2_ALIGN static long h3fx_most_layers(void)
{
	return h3fx_float_add ? 2 * H3FX_MOST_LAYERS : H3FX_MOST_LAYERS;
}

/* the most light (red, green, blue: linear, 1 white) a particle of this blend adds, unlit when it is not lit by the level */
H2_ALIGN static void h3fx_light_make(float const most[3], short blend, boolean unlit, struct h3fx_light *light)
{
	static float scale = -1.0f;
	float root[3], peak = 0.0f;
	long i;

	if (scale < 0.0f)
		scale = getenv("HALO_H3_FX_LIGHT_SCALE") ? (float)atof(getenv("HALO_H3_FX_LIGHT_SCALE")) : 1.0f;
	light->layers = 1;
	for (i = 0; i < 3; i++)
	{
		float value = most[i] > 0.0f ? most[i] : 0.0f;

		if (unlit && blend != 1 && blend != 2)
			value *= (h3fx1_bake_exposure > 0.0f ? h3fx1_bake_exposure : 1.0f) * scale;
		root[i] = h3fx_light_share(value < 4096.0f ? value : 4096.0f, blend);
		if (root[i] > peak)
			peak = root[i];
	}
	if (blend == 3 && peak > 1.0f)
		light->layers = peak >= (float)h3fx_most_layers() ? h3fx_most_layers() : (long)ceilf(peak);
	for (i = 0; i < 3; i++)
	{
		root[i] /= (float)light->layers;
		light->gain[i] = 1.0f;
		light->times[i] = root[i];
	}
	if (peak / (float)light->layers > 1.0f)
	{
		for (i = 0; i < 3; i++)
		{
			/* (in quarters of a doubling: few sheets) */
			light->gain[i] = root[i] > 0.01f ? exp2f(floorf(4.0f * log2f(root[i]) + 0.5f) / 4.0f) : 0.0f;
			light->times[i] = 1.0f;
		}
	}
}

/* an emitter's function's middle value, none when it has none */
H2_ALIGN static float h3fx_function_middle(struct h3fxt_function const *read, float none)
{
	struct h2fx_function made;
	float bounds[2];

	if (!read->present)
		return none;
	h3fx_function_made(read, &made);
	h2fx_bounds(&made, none, bounds);
	return 0.5f * (bounds[0] + bounds[1]);
}

/* the share of its light an additive sprite is drawn with, by how many of its emitter's lie over one another: those alive
at once, spread over where they are born and drift to. steady: a stream of them, a loop's or one longer than their lives -
the grav lift's flame, the regenerator's haze -, there to be looked at: as much light as they add to in Halo 3 (the root of
n lights, not n roots). A burst's keep more of theirs */
H2_ALIGN static float h3fx_crowd_share(struct h3fxt_emitter const *e, boolean steady, float thin)
{
	float life = h3fx_function_middle(&e->life, 1.0f), size = h3fx_function_middle(&e->size, 1.0f), over;
	float alive = h3fx_function_middle(&e->start, 0.0f) + h3fx_function_middle(&e->rate, 0.0f) * life;
	float spread = size + h3fx_function_middle(&e->radius, 0.0f) + 0.5f * life * fabsf(h3fx_function_middle(&e->velocity, 0.0f));

	if (!(size > 0.0f) || !(spread > 0.0f) || !(alive > 1.0f))
		return 1.0f;
	/* (thin, one drawn along its direction - a ray, a spark -: its width a share of its length. Rays fanned out from one
	place lie over one another only where they start: what they cover over one another is their width against the
	fan's spread at their middle, not their length. The spike grenade's 15 light spikes, 0.6 long and an eighth of that
	wide in a 15 degree cone, were dimmed to 0.41 as if they lay one on another; the original's rays are each bright.
	HALO_H3_FX_CROWD_THIN=0: by their length, as before) */
	if (thin > 0.0f && thin < 1.0f && h3fx_knob("HALO_H3_FX_CROWD_THIN"))
	{
		float cone = h3fx_function_middle(&e->angle, 0.0f) * 3.14159265f / 180.0f;
		float fan = size * sinf(cone < 3.14159265f ? cone : 3.14159265f) + h3fx_function_middle(&e->radius, 0.0f);

		spread = size * thin + (fan > spread - size ? fan : spread - size);
		size *= thin;
	}
	/* (a stream one way is a line of them, not a disc) */
	over = alive * (size / spread) * (steady && h3fx_function_middle(&e->angle, 0.0f) < 20.0f ? 1.0f : size / spread);
	if (h3fx_linear && steady)
		return 1.0f;
	return over > 1.0f ? powf(over < 1000.0f ? over : 1000.0f, steady ? -0.5f / h3fx_added_power() : -1.0f / 3.0f) : 1.0f;
}

/* whether a particle system's location (of its effect's) is the one named */
H2_ALIGN static boolean h3fx_location_is(unsigned long system, struct h2fx_effect const *e, char const *name)
{
	long location = (long)h3_cache_read32(h3fx.cache, system + 0x14);

	return !strcmp(e->locations[location >= 0 && location < e->location_count ? location : 0], name);
}

H2_ALIGN static boolean h3fx_emitter_make(struct build *build, struct h2fx_effect *e, short effect_index, short event_index, unsigned long system,
	unsigned long emitter, float event_duration)
{
	struct h3_cache *cache = h3fx.cache;
	struct h2fx_emitter *m;
	struct h3_cache_tag p;
	long prt3 = h3_cache_reference(cache, system + 4), i;
	struct h2fx_function start, rate, life, velocity, spin, size, scale, tint, alpha, radius, angle, accel;
	struct h2fx_function color, intensity, p_alpha, frame, palette_anim;
	short albedo, blend_mode, special, lighting;
	float bounds[2], start_bounds[2], palette_v = 0.0f, model_length = 0.0f, model_aspect = 1.0f, sprite_length = 1.0f;
	unsigned long appearance;
	long pmdf = NONE, distortion_map = NONE;
	struct h3fxt_emitter read_emitter;
	float moved_gravity = 0.0f, moved_drag = 0.0f;
	float gust[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, gust_peak = 0.0f;
	struct h3fxt_particle read_particle;
	struct h3fx_light light;
	float light_birth[2][3], light_birth_most[3], light_life[H2_PARTICLE_STYLE_SAMPLES][3], light_most[3] = { 0.0f, 0.0f, 0.0f };
	boolean lit_by_light = FALSE;

	if (prt3 == NONE || !h3_cache_tag_get(cache, prt3, &p) || p.group_tag != 'prt3' ||
		!h2fx_room((void **)&h2fx.emitters, &h2fx.emitter_capacity, h2fx.emitter_count, 64, H2FX_MAXIMUM_EMITTERS, sizeof(*h2fx.emitters)))
		return h3fx_emitter_refused = 1, FALSE;
	/* (test knob: HALO_H3_FX1_SKIP_PRT=<a prt3's short name> left out) */
	if (getenv("HALO_H3_FX1_SKIP_PRT") && !strcmp(tag_short_name(h3_cache_tag_name(cache, prt3)), getenv("HALO_H3_FX1_SKIP_PRT")))
		return h3fx_emitter_refused = 9, FALSE;
	/* (a mesh particle - its render method's definition another than
	particle's -: not drawn here) */
	{
		long definition = h3_cache_reference(cache, p.address + H3FXT_PRT3_DEFINITION);

		/* (and a particle model's - its model at 0x160: a casing, a chunk of
		debris; drawn as a sprite it was a white square a unit across. Now
		it is drawn as its model's silhouette - h3fx_model_sheet_for -, the
		sprite as long as the model. HALO_H3_FX_MODELS=0: left out) */
		pmdf = h3_cache_reference(cache, p.address + H3FXT_PRT3_MODEL);
		if (definition == NONE || !strstr(h3_cache_tag_name(cache, definition), "particle") ||
			(pmdf != NONE && getenv("HALO_H3_FX_MODELS") && !atoi(getenv("HALO_H3_FX_MODELS"))))
		{
			h3fx.left_out_meshes++;
			return h3fx_emitter_refused = 3, FALSE;
		}
	}
	albedo = h3fx_option(p.address, "albedo");
	blend_mode = h3fx_option(p.address, "blend_mode");
	special = h3fx_option(p.address, "specialized_rendering");
	/* (lit by the level - its lighting option per-pixel or per-vertex: a
	smoke's or a dust's puff, dark in a dark room; drawn self-illuminated
	they were white clouds in the dark) */
	lighting = h3fx_option(p.address, "lighting");
	/* (a distortion particle - the heat haze, an energy impact's ring: the
	screen behind it offset. This branch's renderer has no distortion pass
	(the desktop's shader flag 13 is not read here), so it is drawn as a
	faint additive shimmer of its map's offsets' size - a ring stays a
	ring, a haze's soft middle near nothing -, HALO_H3_FX_DISTORTION_GLOW
	(0.15) of white. HALO_H3_FX_DISTORTION=0: left out, as before) */
	if (special > 0)
	{
		long map = h3fx_parameter_bitmap(p.address, "distortion_map");

		if (h3fx.debug)
		{
			long count, k;
			unsigned long parameters;

			if (h3_cache_block(cache, p.address + H3FXT_PRT3_PARAMETERS, H3FXT_PRT3_PARAMETER_SIZE, &count, &parameters))
				for (k = 0; k < count; k++)
					platform_log("h3 effects: distortion %s (specialized %d): parameter %s %s", h3_cache_tag_name(cache, prt3), (int)special,
						h3_cache_string(cache, h3_cache_read32(cache, parameters + H3FXT_PRT3_PARAMETER_SIZE * (unsigned long)k)),
						h3_cache_reference(cache, parameters + H3FXT_PRT3_PARAMETER_SIZE * (unsigned long)k + 8) != NONE ?
						h3_cache_tag_name(cache, h3_cache_reference(cache, parameters + H3FXT_PRT3_PARAMETER_SIZE * (unsigned long)k + 8)) : "-");
		}
		if (map == NONE)
			map = h3fx_parameter_bitmap(p.address, "base_map");
		if (!h3fx_knob("HALO_H3_FX_DISTORTION") || map == NONE || pmdf != NONE)
		{
			h3fx.left_out_distortion++;
			return h3fx_emitter_refused = 4, FALSE;
		}
		distortion_map = map;
		albedo = H3FX_ALBEDO_DISTORTION;
		blend_mode = H3FX_BLEND_ADDITIVE;
		lighting = 0;
	}
	if (albedo < 0 && distortion_map == NONE)
		albedo = H3FX_ALBEDO_DIFFUSE;
	if (blend_mode < 0)
		blend_mode = H3FX_BLEND_ALPHA_BLEND;
	m = &h2fx.emitters[h2fx.emitter_count];
	memset(m, 0, sizeof(*m));
	m->effect = effect_index;
	m->event = event_index;
	m->prt3 = prt3;
	m->mesh = NONE;
	m->plasma_sheet = NONE;
	m->death_h2 = m->collision_h2 = m->death_target = m->collision_target = NONE;
	m->child = NONE;
	snprintf(m->name, sizeof(m->name), "%s", tag_short_name(h3_cache_tag_name(cache, prt3)));
	m->blend = h3fx_blend(blend_mode);

	/* (the emitter's and the particle's fields and properties: h3_fx_tags.c) */
	h3fxt_emitter_read(cache, emitter, &read_emitter);
	h3fxt_particle_read(cache, prt3, &read_particle);
	if (h3fx.debug && pmdf != NONE)
	{
		struct h3fxt_function const *f[6] = { &read_emitter.start, &read_emitter.maximum, &read_emitter.rate, &read_emitter.life,
			&read_emitter.alpha, &read_particle.alpha };
		static char const *const names[6] = { "start", "maximum", "rate", "life", "alpha", "particle alpha" };
		int k;

		for (k = 0; k < 6; k++)
			platform_log("h3 effects: model particle %s: %s: present %d input %d range %d modifier %d of %d, type %d flags %x, %.3f..%.3f, "
				"constant %.3f, %ld words", h3_cache_tag_name(cache, prt3), names[k], (int)f[k]->present, (int)f[k]->input, (int)f[k]->range,
				(int)f[k]->modifier, (int)f[k]->modifier_input, (int)f[k]->type, (unsigned)f[k]->flags, f[k]->minimum, f[k]->maximum,
				f[k]->constant, f[k]->word_count);
	}
	h3fx_function_made(&read_emitter.start, &start);
	h3fx_function_made(&read_emitter.rate, &rate);
	h3fx_function_made(&read_emitter.life, &life);
	h3fx_function_made(&read_emitter.velocity, &velocity);
	h3fx_function_made(&read_emitter.spin, &spin);
	h3fx_function_made(&read_emitter.size, &size);
	h3fx_function_made(&read_emitter.scale, &scale);
	h3fx_function_made(&read_emitter.tint, &tint);
	h3fx_function_made(&read_emitter.alpha, &alpha);
	h3fx_function_made(&read_emitter.radius, &radius);
	h3fx_function_made(&read_emitter.angle, &angle);
	h3fx_function_made(&read_emitter.acceleration, &accel);
	h3fx_function_made(&read_particle.color, &color);
	h3fx_function_made(&read_particle.intensity, &intensity);
	h3fx_function_made(&read_particle.alpha, &p_alpha);
	h3fx_function_made(&read_particle.frame, &frame);
	h3fx_function_made(&read_particle.palette, &palette_anim);
	/* (a periodic rate by the game's time - input 0xC: paper blown along a street in gusts, the hub's 0..12 a second
	times a wave from -2 to 1.2 every 20 seconds, none for most of each wave. An emitter's count here is one number
	for its event, read at inputs 0 and 1 - both in the wave's trough, so the emitter was left out whole. STAND-IN: its
	mean over one period, what is under nothing counted as nothing - as many pieces as the original over a period,
	steadily and not in gusts. Only where the two inputs read nothing: Halo 3 has 935 such rates - the energy sword's
	blade, a shield going down, sparks -, whose counts stay as they were. HALO_H3_FX_PERIODIC_RATE=0: as before) */
	if (rate.present && rate.type == 3 && read_emitter.rate.input == 0xC && !(rate.flags & 1) && rate.data_count >= 4 &&
		rate.data[0] > 0.0001f && h3fx_knob("HALO_H3_FX_PERIODIC_RATE"))
	{
		float sum = 0.0f, period = 1.0f / rate.data[0], read[2];
		int q;

		h2fx_bounds(&rate, 0.0f, read);
		for (q = 0; q < 64 && read[1] <= 0.0f; q++)
		{
			float at = h2fx_scalar(&rate, period * ((float)q + 0.5f) / 64.0f, 0.5f, 0.0f);

			sum += at > 0.0f ? at : 0.0f;
		}
		sum /= 64.0f;
		/* (the wave itself kept: the emitter's count is made its peak's, and each event's is counted from the wave
		at the game's time as the event starts - h3_effect_gust_count -, so the pieces come in gusts with the same
		number over a period. The wave's two ends are read where its cosine is at each; kept only where the made
		function is that cosine between them at every sample. HALO_H3_FX_GUSTS=0: the steady mean, as before) */
		if (sum > 0.0f && h3fx_knob("HALO_H3_FX_GUSTS"))
		{
			float low = h2fx_scalar(&rate, -rate.data[1] * period, 0.5f, 0.0f);
			float high = h2fx_scalar(&rate, (0.5f - rate.data[1]) * period, 0.5f, 0.0f);
			boolean cosine = high > 0.0f && high > low;

			for (q = 0; q < 64 && cosine; q++)
			{
				float x = period * ((float)q + 0.5f) / 64.0f;
				float wave = 0.5f - 0.5f * cosf(6.2831853f * (rate.data[0] * x + rate.data[1]));

				if (fabsf(h2fx_scalar(&rate, x, 0.5f, 0.0f) - (low + (high - low) * wave)) > 0.001f * high)
					cosine = FALSE;
			}
			if (cosine)
			{
				gust_peak = high;
				gust[0] = rate.data[0], gust[1] = rate.data[1], gust[2] = low / high, gust[3] = 1.0f;
				if (h3fx.debug)
					platform_log("h3 effects: %s: a rate in gusts by the game's time (every %.1f s): %.2f..%.2f a second, its mean %.2f",
						h3_cache_tag_name(cache, prt3), period, low, high, sum);
				sum = high;
			}
		}
		if (sum > 0.0f)
		{
			if (h3fx.debug && gust_peak <= 0.0f)
				platform_log("h3 effects: %s: a periodic rate by the game's time (every %.1f s): its mean %.2f a second",
					h3_cache_tag_name(cache, prt3), period, sum);
			memset(&rate, 0, sizeof(rate));
			rate.present = TRUE;
			rate.type = 1;
			rate.minimum = rate.maximum = sum;
			rate.data[0] = 0.0f, rate.data[1] = 1.0f;
			rate.data_count = 2;
		}
	}
	/* (a rate of the effect's B scale while that scale runs over a round's flight: its mean over the flight,
	h3fx_scale_b_flies) */
	if (h3fx_scale_b_flies && rate.present && read_emitter.rate.input == 14)
	{
		float sum = 0.0f;
		int q;

		for (q = 0; q <= 20; q++)
			sum += h2fx_scalar(&rate, 0.05f * (float)q, 0.5f, 0.0f);
		sum /= 21.0f;
		memset(&rate, 0, sizeof(rate));
		rate.present = TRUE;
		rate.type = 1;
		rate.minimum = rate.maximum = sum > 0.0f ? sum : 0.0f;
		rate.data[0] = 0.0f, rate.data[1] = 1.0f;
		rate.data_count = 2;
		if (h3fx.debug)
			platform_log("h3 effects: %s: rate of a round's flight, its mean %.2f", h3_cache_tag_name(cache, prt3), rate.minimum);
	}
	if (palette_anim.present && h2fx_over_life(&palette_anim))
		palette_v = h2fx_clamp01(h2fx_scalar(&palette_anim, 0.0f, 0.5f, 0.0f));
	else if (palette_anim.present)
	{
		h2fx_bounds(&palette_anim, 0.0f, bounds);
		palette_v = h2fx_clamp01(0.5f * (bounds[0] + bounds[1]));
	}
	/* its light: the most its colour, tint and intensity make over its life and at birth */
	if (h3fx_light_on() && distortion_map == NONE)
	{
		boolean additive = m->blend == 3;
		/* (a model's alpha by its system's age that lasts as long as it: over its life, as below) */
		boolean alpha_ages = pmdf != NONE && alpha.present && alpha.type != 1 && alpha.input == 4 && h3fx_knob("HALO_H3_FX_MODEL_AGE") &&
			life.present;
		float most[3] = { 0.0f, 0.0f, 0.0f }, crowd = 1.0f;
		int c, end;
		long s;

		if (alpha_ages)
		{
			h2fx_bounds(&life, 1.0f, bounds);
			alpha_ages = bounds[1] >= 0.9f * event_duration;
		}
		for (end = 0; end < 2; end++)
		{
			float x = (float)end, rgb[3] = { 1.0f, 1.0f, 1.0f }, other[3], range[2];

			if (tint.present && h2fx_function_is_color(&tint) && !h2fx_over_life(&tint))
				h2fx_rgb(&tint, x, x, rgb);
			if (color.present && h2fx_function_is_color(&color) && color.input != 0)
			{
				h2fx_rgb(&color, x, x, other);
				for (c = 0; c < 3; c++)
					rgb[c] *= other[c];
			}
			if (intensity.present && !h2fx_over_life(&intensity))
			{
				h3fx_bounds(&intensity, 1.0f, range);
				for (c = 0; c < 3; c++)
					rgb[c] *= range[end];
			}
			if (additive && !h2fx_over_life(&alpha) && !alpha_ages)
			{
				h3fx_bounds(&alpha, 1.0f, range);
				for (c = 0; c < 3; c++)
					rgb[c] *= h2fx_clamp01(range[end]);
			}
			if (additive && p_alpha.present && !h2fx_over_life(&p_alpha))
			{
				h3fx_bounds(&p_alpha, 1.0f, range);
				for (c = 0; c < 3; c++)
					rgb[c] *= h2fx_clamp01(range[end]);
			}
			for (c = 0; c < 3; c++)
				light_birth[end][c] = rgb[c] > 0.0f ? rgb[c] : 0.0f;
		}
		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
		{
			float t = (float)s / (float)(H2_PARTICLE_STYLE_SAMPLES - 1), rgb[3] = { 1.0f, 1.0f, 1.0f }, other[3];
			float in = h2fx_over_life(&intensity) ? h2fx_scalar(&intensity, t, 0.5f, 1.0f) : 1.0f;

			if (h2fx_over_life(&tint) && h2fx_function_is_color(&tint))
				h2fx_rgb(&tint, t, 0.5f, rgb);
			if (color.present && color.input == 0 && h2fx_function_is_color(&color))
			{
				h2fx_rgb(&color, t, 0.5f, other);
				for (c = 0; c < 3; c++)
					rgb[c] *= other[c];
			}
			for (c = 0; c < 3; c++)
			{
				light_life[s][c] = rgb[c] * in > 0.0f ? rgb[c] * in : 0.0f;
				if (light_life[s][c] > light_most[c])
					light_most[c] = light_life[s][c];
			}
		}
		for (c = 0; c < 3; c++)
		{
			light_birth_most[c] = light_birth[0][c] > light_birth[1][c] ? light_birth[0][c] : light_birth[1][c];
			most[c] = light_most[c] * light_birth_most[c];
		}
		/* (the bubble shield's two spheres: the hexagons drawn at an eighth of their light - Halo 3 dims both by their
		distance, not read here. HALO_H3_BUBBLE_GLOW, HALO_H3_BUBBLE_HEX: other shares.
		On the float frame (h3fx_float_add: roots added at the frame's exposure) 0.35 and 0.04: inside the dome over the
		dark ground the old blend's 2.7 and 0.12 - the fill at the original's strength - added 0.033 0.026 0.011 (linear);
		the float frame's 2.7 and 0.12 added 0.110 0.126 0.060, 1.0 0.062 0.058 0.029, 1.0 with the hexagons at 0.04
		0.054 0.051 0.025 (each about its share to the 0.58). With added particles drawn as their light (h3fx_linear) the
		fill 1.0: 0.35 added 0.014 0.011 0.004, 2.7 (hexagons 0.12) 0.084 0.089 0.036, 1.1 0.035 0.030 0.012.
		The fill at 2.7: at 1 the light it adds over a dark background, seen face on from outside, was 0.024 0.021 0.009
		where the original adds 0.055 0.044 0.019 at the same exposure, and the dome read green; at 2.5 it measured
		0.049 0.039 0.016) */
		if (pmdf != NONE && !strcmp(m->name, "shield_sphere_glow"))
			crowd = getenv("HALO_H3_BUBBLE_GLOW") ? (float)atof(getenv("HALO_H3_BUBBLE_GLOW")) : h3fx_linear ? 1.0f : h3fx_float_add ? 0.35f : 2.7f;
		else if (pmdf != NONE && !strcmp(m->name, "shield_sphere_hex_glow"))
			crowd = getenv("HALO_H3_BUBBLE_HEX") ? (float)atof(getenv("HALO_H3_BUBBLE_HEX")) : h3fx_float_add ? 0.04f : 0.12f;
		/* (many over one another: their lights add before the root is taken, and a power of each less than one counts them
		over. n of them over a place want each its light over the cube root of n. HALO_H3_FX_CROWD=0: as before) */
		else if (pmdf == NONE && m->blend == 3 && h3fx_knob("HALO_H3_FX_CROWD"))
		{
			boolean loops = e->loop_start != NONE && event_index >= e->loop_start;

			float thin = 0.0f;

			/* (one drawn along its direction: its base map's first image's width over its length - an upright one, authored
			standing, is as long as it is high) */
			if (read_particle.billboard == 2)
			{
				long bm = h3fx_parameter_bitmap(p.address, "base_map"), count = 0;
				unsigned long images = 0;
				struct h3_cache_tag bt;

				if (bm != NONE && h3_cache_tag_get(cache, bm, &bt) && bt.address &&
					h3_cache_block(cache, bt.address + H3FXT_BITM_IMAGES, H3FXT_BITM_IMAGE_SIZE, &count, &images) && count > 0)
				{
					float w = (float)h3_cache_read16(cache, images + 4), h = (float)h3_cache_read16(cache, images + 6);

					if (w > 0.0f && h > 0.0f)
						thin = (read_particle.appearance & (1UL << 5)) ? w / h : h / w;
				}
			}
			crowd = h3fx_crowd_share(&read_emitter, h3fx_knob("HALO_H3_FX_STEADY") && !h3fx_contrails_ribbons &&
				h3fx_function_middle(&read_emitter.start, 0.0f) < 1.0f && (loops || event_duration > 2.0f * h3fx_function_middle(&read_emitter.life, 1.0f)),
				thin);
			if (h3fx.debug && thin > 0.0f)
				platform_log("h3 effects: crowd share of %s: %.2f (thin %.3f)", m->name, crowd, thin);
		}
		for (c = 0; c < 3; c++)
			most[c] *= crowd;
		h3fx_light_make(most, m->blend, !((read_particle.appearance & (1UL << 3)) || lighting > 0), &light);
		h3fx_sheet_gain_set(light.gain, TRUE);
		lit_by_light = TRUE;
		if (h3fx.debug)
			platform_log("h3 effects: light of %s: %.2f %.2f %.2f, %ld layers, gain %.2f %.2f %.2f times %.2f %.2f %.2f", m->name, most[0], most[1],
				most[2], light.layers, light.gain[0], light.gain[1], light.gain[2], light.times[0], light.times[1], light.times[2]);
	}
	/* its sheet: its base map in Halo 3's look (a model's: its silhouette,
	alpha blended) */
	/* (a blended model - an energy shell, a ring - is drawn as its own mesh in its base map, as a sprite is in its
	sheet: its size then the model's scale. HALO_H3_FX_MESHES=0: its silhouette, as before) */
	if (pmdf != NONE && blend_mode != H3FX_BLEND_OPAQUE && h3fx_knob("HALO_H3_FX_MESHES") &&
		h3fx_parameter_bitmap(p.address, "base_map") != NONE && (m->made_mesh = h3fx_made_mesh_for(pmdf, h3fx_knob("HALO_H3_FX_MODEL_UP") && h3fx_location_is(system, e, "up"))) != 0)
	{
		m->sheet = h3fx_sheet_for(build, h3fx_parameter_bitmap(p.address, "base_map"), h3fx_parameter_bitmap(p.address, "palette"),
			h3fx_parameter_bitmap(p.address, "alpha_map"), albedo, blend_mode, palette_v, 0.0f);
		if (m->sheet == NONE)
			m->made_mesh = 0;
	}
	if (h3fx.debug && pmdf != NONE && !m->made_mesh)
		platform_log("h3 effects: model particle %s is not drawn as its mesh: blend %d, base map %s, palette %s, alpha map %s, albedo %d",
			h3_cache_tag_name(cache, prt3), (int)blend_mode,
			h3fx_parameter_bitmap(p.address, "base_map") != NONE ? h3_cache_tag_name(cache, h3fx_parameter_bitmap(p.address, "base_map")) : "-",
			h3fx_parameter_bitmap(p.address, "palette") != NONE ? h3_cache_tag_name(cache, h3fx_parameter_bitmap(p.address, "palette")) : "-",
			h3fx_parameter_bitmap(p.address, "alpha_map") != NONE ? h3_cache_tag_name(cache, h3fx_parameter_bitmap(p.address, "alpha_map")) : "-",
			(int)albedo);
	if (m->made_mesh)
		model_length = 1.0f;
	else if (pmdf != NONE)
	{
		m->sheet = h3fx_model_sheet_for(build, pmdf, h3fx_parameter_bitmap(p.address, "base_map"), &model_length, &model_aspect);
		if (m->sheet == NONE)
		{
			h3fx_sheet_gain_set(NULL, FALSE);
			h3fx.left_out_meshes++;
			return h3fx_emitter_refused = 3, FALSE;
		}
		m->blend = h3fx_blend(H3FX_BLEND_ALPHA_BLEND);
	}
	else if (distortion_map != NONE)
		m->sheet = h3fx_sheet_for(build, distortion_map, NONE, NONE, albedo, blend_mode, 0.0f, 0.0f);
	else
	{
		/* (the grenades' black point, the cut at the middle of its life when it
		follows its age - a smoke's rises as it thins -, its bounds' middle
		otherwise: one sheet a cut, not a cut a frame. OFF unless
		HALO_H3_GREN1_BLACKPOINT=1: the rule is not yet confirmed against the game, and
		on Sandtrap it took the frag's smoke and fire away whole, not only the
		black - off until the rule is confirmed) */
		h3fx_black_cut = 0.0f;
		if (h3fx_option(p.address, "black_point") > 0 && h3_gren1_on("BLACKPOINT") && getenv("HALO_H3_GREN1_BLACKPOINT"))
		{
			struct h2fx_function black;
			float bb[2];

			h3fx_function_made(&read_emitter.black_point, &black);
			if (black.present && h2fx_over_life(&black))
				h3fx_black_cut = h2fx_clamp01(h2fx_scalar(&black, 0.5f, 0.5f, 0.0f));
			else if (black.present)
			{
				h2fx_bounds(&black, 0.0f, bb);
				h3fx_black_cut = h2fx_clamp01(0.5f * (bb[0] + bb[1]));
			}
			h3fx_black_cut = (float)(long)(h3fx_black_cut * 20.0f + 0.5f) / 20.0f;   /* (in 20ths: few sheets) */
			if (h3fx.debug || getenv("HALO_H3_GREN1_LOG"))
				platform_log("h3 gren1: particle %s: black point cut %.2f", h3_cache_tag_name(cache, prt3), h3fx_black_cut);
		}
		h3fx_sheet_placing_set(h3fx_knob("HALO_H3_FX_UPRIGHT"), (read_particle.appearance & (1UL << 5)) != 0 && read_particle.billboard == 2, read_particle.center);
		m->sheet = h3fx_sheet_for(build, h3fx_parameter_bitmap(p.address, "base_map"), h3fx_parameter_bitmap(p.address, "palette"),
			h3fx_parameter_bitmap(p.address, "alpha_map"), albedo, blend_mode, palette_v, 0.0f);
		/* (its size is its image's height, its width that image's share of it: an arc twice as wide as high of size 0.55
		is that high. This engine's is its u's, an upright one's height. HALO_H3_FX_SIZE_HEIGHT=0: its longer side's) */
		if (h3fx_sheet_placed && m->sheet != NONE && h2fx.sheets[m->sheet].sprite_count > 0)
		{
			float const *b = h2fx.sheets[m->sheet].sprites[0].bounds;

			if (h3fx_knob("HALO_H3_FX_SIZE_HEIGHT") ? !h3fx_sheet_upright && b[3] > b[2] && b[1] > b[0] :
				b[3] - b[2] > b[1] - b[0] && b[1] > b[0])
				sprite_length = (b[1] - b[0]) / (b[3] - b[2]);
		}
		h3fx_sheet_placing_set(FALSE, FALSE, read_particle.center);
		h3fx_black_cut = 0.0f;
	}
	h3fx_sheet_gain_set(NULL, FALSE);
	if (m->sheet == NONE)
		return h3fx_emitter_refused = 5, FALSE;
	/* (a model that lasts its whole event - a shell held to one - whose alpha follows the system's age: the
	system's age is then the model's own, so the alpha is taken over the model's life; made with the alpha of
	its birth it stayed at the curve's first value, nothing. HALO_H3_FX_MODEL_AGE=0: as before) */
	if (m->made_mesh && alpha.present && alpha.type != 1 && alpha.input == 4 && h3fx_knob("HALO_H3_FX_MODEL_AGE"))
	{
		float lived[2];

		h2fx_bounds(&life, 1.0f, lived);
		if (lived[1] >= 0.9f * event_duration)
			alpha.input = 0;
	}
	m->shape = read_emitter.shape <= 10 ? read_emitter.shape : 0;
	/* its billboard: screen or camera facing 0, parallel to its direction 1,
	perpendicular 2 (the rest: screen facing) */
	m->orientation = read_particle.billboard == 2 ? 1 : read_particle.billboard == 3 ? 2 : 0;
	appearance = read_particle.appearance;

	/* its life */
	h2fx_bounds(&life, 1.0f, m->life);
	if (m->life[1] < 0.034f)
		m->life[0] = m->life[1] = 0.034f;
	if (m->life[0] < 0.034f)
		m->life[0] = 0.034f;
	/* (HALO_H3_FX_LIFE=n: every particle n times as long - a test's, to see a
	muzzle flash of three ticks on a machine drawing a frame a second) */
	if (getenv("HALO_H3_FX_LIFE") && atof(getenv("HALO_H3_FX_LIFE")) > 0.0)
	{
		m->life[0] *= (float)atof(getenv("HALO_H3_FX_LIFE"));
		m->life[1] *= (float)atof(getenv("HALO_H3_FX_LIFE"));
	}

	/* how many: its starting count, and its rate (a second) over the event */
	h2fx_bounds(&start, 0.0f, start_bounds);
	h2fx_bounds(&rate, 0.0f, bounds);
	{
		float seconds = event_duration > 1.0f / 30.0f ? event_duration : 1.0f / 30.0f, n[2];
		long most = H2FX_MAXIMUM_REPEATS;

		for (i = 0; i < 2; i++)
		{
			n[i] = start_bounds[i] + bounds[i] * seconds;
			if (n[i] < 0.0f)
				n[i] = 0.0f;
		}
		/* (the emitter's own most particles alive holds a model's count: a shell that lasts the event is one
		model, whatever its rate says over twenty seconds. HALO_H3_FX_MODEL_MOST=0: as before) */
		if (m->made_mesh && read_emitter.maximum.present && h3fx_knob("HALO_H3_FX_MODEL_MOST"))
		{
			struct h2fx_function held;
			float held_bounds[2];

			h3fx_function_made(&read_emitter.maximum, &held);
			h2fx_bounds(&held, 0.0f, held_bounds);
			for (i = 0; i < 2; i++)
			{
				if (held_bounds[1] >= 1.0f && n[i] > held_bounds[1])
					n[i] = held_bounds[1];
			}
		}
		m->repeat = (short)(n[1] > H2FX_ENTRY_COUNT ? (long)(n[1] / H2FX_ENTRY_COUNT) + 1 : 1);
		if (m->repeat > most)
			m->repeat = (short)most;
		for (i = 0; i < 2; i++)
		{
			float each = n[i] / (float)m->repeat;

			m->count[i] = (short)(each > H2FX_ENTRY_COUNT ? H2FX_ENTRY_COUNT : (long)(each + 0.5f));
		}
		if (m->count[1] == 0 && n[1] > 0.0f)
			m->count[1] = 1;
		m->chance = n[1] < 1.0f ? 0.5f * (n[0] + n[1]) : 0.0f;
		/* (a rate in gusts: its count is its peak's, the wave written beside it) */
		if (gust_peak > 0.0f)
			memcpy(m->gust, gust, sizeof(m->gust));
		/* (its starting count at once, a rate's over the event) */
		m->distribution = bounds[1] > 0.0f && seconds > 0.05f && start_bounds[1] < 0.5f ? 2 : 0;
	}
	if (m->count[1] == 0)
		return h3fx_emitter_refused = 6, FALSE;

	/* where and how fast */
	h2fx_bounds(&radius, 0.0f, m->emission_radius);
	h2fx_bounds(&velocity, 0.0f, m->velocity);
	if (m->orientation != 0 && m->velocity[1] < 0.001f)
		m->velocity[0] = m->velocity[1] = 0.001f;
	/* (turns a second: degrees, then radians) */
	h2fx_bounds(&spin, 0.0f, m->angular_velocity);
	m->angular_velocity[0] *= 2.0f * 3.14159265f;
	m->angular_velocity[1] *= 2.0f * 3.14159265f;
	/* (turned any way at birth - appearance bit 2, random starting rotation -
	or spinning: else upright) */
	m->spins = (appearance & (1UL << 2)) != 0 || m->angular_velocity[0] != 0.0f || m->angular_velocity[1] != 0.0f;
	if (appearance & (1UL << 5))
		m->style.flags |= m->orientation != 0 ? H2_PARTICLE_STYLE_VERTICAL : 0;
	h2fx_bounds(&angle, 0.0f, bounds);
	m->cone = bounds[1] * 3.14159265f / 180.0f;
	if ((m->shape == 2 || m->shape == 3 || m->shape == 5 || m->shape == 8) && m->cone <= 0.0f)
		m->cone = 3.14159265f;
	if (m->cone > 3.14159265f)
		m->cone = 3.14159265f;
	/* (its offset: between its two ends by its function's value - a powerup's core at the second, its middle, not the
	first, 0.15 aside. HALO_H3_FX_OFFSET_ENDS=0: the first, as before) */
	{
		float at = read_emitter.offset.present && h3fx_knob("HALO_H3_FX_OFFSET_ENDS") ? h2fx_clamp01(h3fx_function_middle(&read_emitter.offset, 0.0f)) : 0.0f;

		for (i = 0; i < 3; i++)
			m->offset[i] = read_emitter.offset_from[i] + (read_emitter.offset_to[i] - read_emitter.offset_from[i]) * at;
	}
	m->direction[0] = read_emitter.direction_angles[0];
	m->direction[1] = read_emitter.direction_angles[1];

	/* its size, alpha and colour over its life (the emitter's and the
	particle's functions of its age), the rest their bounds */
	{
		float peak = 0.0f, k;
		long s;
		boolean intensity_alpha = (appearance & (1UL << 6)) != 0;

		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
		{
			float t = (float)s / (float)(H2_PARTICLE_STYLE_SAMPLES - 1);
			float sz = (h2fx_over_life(&size) ? h2fx_scalar(&size, t, 0.5f, 1.0f) : 1.0f) *
				(h2fx_over_life(&scale) ? h2fx_scalar(&scale, t, 0.5f, 1.0f) : 1.0f);
			float al = (h2fx_over_life(&alpha) ? h2fx_scalar(&alpha, t, 0.5f, 1.0f) : 1.0f) *
				(h2fx_over_life(&p_alpha) ? h2fx_scalar(&p_alpha, t, 0.5f, 1.0f) : 1.0f);
			float in = h2fx_over_life(&intensity) ? h2fx_scalar(&intensity, t, 0.5f, 1.0f) : 1.0f;
			float rgb[3], prgb[3];

			if (h2fx_over_life(&tint) && h2fx_function_is_color(&tint))
				h2fx_rgb(&tint, t, 0.5f, rgb);
			else
				rgb[0] = rgb[1] = rgb[2] = 1.0f;
			if (color.present && color.input == 0 && h2fx_function_is_color(&color))
				h2fx_rgb(&color, t, 0.5f, prgb);
			else
				prgb[0] = prgb[1] = prgb[2] = 1.0f;
			if (!(sz >= 0.0f) || !(sz < 1e6f))
				sz = 0.0f;
			if (!(al >= 0.0f))
				al = 0.0f;
			if (intensity_alpha)
				al *= in;
			m->style.scale[s] = sz;
			m->style.alpha[s] = h2fx_clamp01(al);
			for (i = 0; i < 3; i++)
				m->style.color[s][i] = h2fx_clamp01(rgb[i] * prgb[i] * in);
			if (sz > peak)
				peak = sz;
		}
		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
			m->style.scale[s] = peak > 0.0f ? m->style.scale[s] / peak : 0.0f;
		/* (the white detonation flash: an additive particle adds
		its colour times its alpha (in Halo 3 additive means "additive x
		alpha", the frag's fire flash gone by +5); this engine's additive blend
		adds the colour alone, so the alpha over its life - the fade - was
		lost and the flash drew at its peak for its whole life: the alpha
		folded into the colour. HALO_H3_GREN1_FLASH=0: as before) */
		/* (not a model's: its alpha reaches the frame once, through its entry's tint and its fade - folded in
		here too, a shell of alpha 0.2 was drawn at 0.04) */
		if (h3fx_blend(blend_mode) == 3 && h3_gren1_on("FLASH") && !m->made_mesh && !h3fx_light_on())
		{
			for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
				for (i = 0; i < 3; i++)
					m->style.color[s][i] *= m->style.alpha[s];
		}
		/* (Halo 3's size: world units across - this engine's radius half
		of it, Halo 2's rule kept: h2_particle_style_size_scale) */
		if (h2fx_over_life(&size))
			bounds[0] = bounds[1] = 1.0f;
		else
			h2fx_bounds(&size, 1.0f, bounds);
		k = peak * h2_particle_style_size_scale();
		m->radius[0] = bounds[0] * k;
		m->radius[1] = bounds[1] * k;
		if (scale.present && !h2fx_over_life(&scale))
		{
			float ps[2];

			h2fx_bounds(&scale, 1.0f, ps);
			m->radius[0] *= ps[0];
			m->radius[1] *= ps[1];
		}
		/* (a model's: its size a scale of the model - the sprite its length) */
		m->radius[0] *= sprite_length;
		m->radius[1] *= sprite_length;
		if (pmdf != NONE && model_length > 0.0f)
		{
			m->radius[0] *= model_length;
			m->radius[1] *= model_length;
			h3fx.models_made++;
		}
		if (m->radius[1] <= 0.0f)
			return h3fx_emitter_refused = 7, FALSE;
		/* (a size this reading got wrong - not a number, or past any
		explosion's: refused, not drawn as a blob over the level) */
		if (!(m->radius[1] < 40.0f) || !(m->radius[0] >= 0.0f))
			return h3fx_emitter_refused = 8, FALSE;
	}
	/* (seen edge on it fades - appearance bit 12: nothing of it to its cutoff, whole its range past that: a shell's fill
	stands clear of its outline, an arc turned at the viewer is not drawn. HALO_H3_FX_EDGE_FADE=0: never) */
	if ((read_particle.appearance & (1UL << 12)) && h3fx_knob("HALO_H3_FX_EDGE_FADE"))
	{
		float range = read_particle.edge_fade[0], cutoff = read_particle.edge_fade[1];

		if (range > 0.0f && range <= 90.0f && cutoff >= 0.0f && cutoff < 90.0f)
			m->style.edge_fade[0] = range, m->style.edge_fade[1] = cutoff;
	}
	/* (its aspect ratio over its life: its sprite's own width against its height - a spark drawn out to ten times its width
	as it flies. An upright one's width is this sheet's v: h3fx_sheet_placing_set. HALO_H3_FX_ASPECT=0: as wide as high) */
	if (read_particle.aspect.present && pmdf == NONE && h3fx_knob("HALO_H3_FX_ASPECT"))
	{
		struct h2fx_function aspect;
		boolean stretched = FALSE;
		float range[2];
		long s;

		h3fx_function_made(&read_particle.aspect, &aspect);
		h2fx_bounds(&aspect, 1.0f, range);
		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
		{
			float at = h2fx_over_life(&aspect) ? h2fx_scalar(&aspect, (float)s / (float)(H2_PARTICLE_STYLE_SAMPLES - 1), 0.5f, 1.0f) :
				0.5f * (range[0] + range[1]);

			m->style.stretch[s] = at > 0.03f && at < 40.0f ? at : 1.0f;
			if (fabsf(m->style.stretch[s] - 1.0f) > 0.02f)
				stretched = TRUE;
		}
		if (stretched)
			m->style.stretch_side = h3fx_knob("HALO_H3_FX_UPRIGHT") && (read_particle.appearance & (1UL << 5)) != 0 && read_particle.billboard == 2 ? 2 : 1;
	}
	/* (a distortion's shimmer: faint) */
	if (distortion_map != NONE)
	{
		float glow = getenv("HALO_H3_FX_DISTORTION_GLOW") ? (float)atof(getenv("HALO_H3_FX_DISTORTION_GLOW")) : 0.15f;
		long s;

		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
			for (i = 0; i < 3; i++)
				m->style.color[s][i] = h2fx_clamp01(m->style.color[s][i] * glow);
		h3fx.distortion_made++;
	}
	/* its tint at birth: the emitter's tint and alpha, the particle's colour
	and intensity when they are not of its age */
	{
		float rgb0[3], rgb1[3], al[2], in[2];

		if (tint.present && h2fx_function_is_color(&tint) && !h2fx_over_life(&tint))
		{
			h2fx_rgb(&tint, 0.0f, 0.0f, rgb0);
			h2fx_rgb(&tint, 1.0f, 1.0f, rgb1);
		}
		else
			rgb0[0] = rgb0[1] = rgb0[2] = rgb1[0] = rgb1[1] = rgb1[2] = 1.0f;
		if (color.present && h2fx_function_is_color(&color) && color.input != 0)
		{
			float c0[3], c1[3];

			h2fx_rgb(&color, 0.0f, 0.0f, c0);
			h2fx_rgb(&color, 1.0f, 1.0f, c1);
			for (i = 0; i < 3; i++)
				rgb0[i] *= c0[i], rgb1[i] *= c1[i];
		}
		if (intensity.present && !h2fx_over_life(&intensity))
		{
			h3fx_bounds(&intensity, 1.0f, in);
			for (i = 0; i < 3; i++)
				rgb0[i] *= in[0], rgb1[i] *= in[1];
		}
		if (h2fx_over_life(&alpha))
			al[0] = al[1] = 1.0f;
		else
			h3fx_bounds(&alpha, 1.0f, al);
		if (p_alpha.present && !h2fx_over_life(&p_alpha))
		{
			float pa[2];

			h3fx_bounds(&p_alpha, 1.0f, pa);
			al[0] *= pa[0], al[1] *= pa[1];
		}
		m->tint[0][0] = h2fx_clamp01(al[0]);
		m->tint[1][0] = h2fx_clamp01(al[1]);
		for (i = 0; i < 3; i++)
		{
			m->tint[0][1 + i] = h2fx_clamp01(rgb0[i]);
			m->tint[1][1 + i] = h2fx_clamp01(rgb1[i]);
		}
	}
	/* (a depth faded one: h2_particle_style_nearer) */
	m->soft = h3fx_option(p.address, "depth_fade") > 0 && h3fx_knob("HALO_H3_FX_SOFT");
	/* (appearance bit 14: a mesh with no side left out) */
	m->both_sides = m->made_mesh && (read_particle.appearance & (1UL << 14)) != 0 && h3fx_knob("HALO_H3_FX_BOTH_SIDES");
	/* (its light's: the most of it the sheet's gain and the draws', what is less over its life the samples', at birth the
	tint's, each as the frame takes it; an additive one's alpha at birth is in its tint, over its life its samples') */
	if (lit_by_light)
	{
		long s;

		m->layers = light.layers;
		m->soft_add = m->blend == 3 && !h3fx_float_add;
		m->style.flags |= H2_PARTICLE_STYLE_GROWS;
		for (i = 0; i < 3; i++)
		{
			for (s = 0; s < 2; s++)
				m->tint[s][1 + i] = light_birth_most[i] > 0.0f ? h2fx_clamp01(h3fx_light_share(light_birth[s][i] / light_birth_most[i], m->blend) * light.times[i]) : 0.0f;
			for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
				m->style.color[s][i] = light_most[i] > 0.0f ? h2fx_clamp01(h3fx_light_share(light_life[s][i] / light_most[i], m->blend)) : 0.0f;
		}
		if (m->blend == 3)
		{
			for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
				m->style.alpha[s] = h3fx_light_share(m->style.alpha[s], 3);
			m->tint[0][0] = m->tint[1][0] = 1.0f;
			/* (its alpha over its life folded into its colour's: this engine's additive blend adds the colour alone,
			the alpha is lost - as h3_gren1's flash fold says for a particle not made by its light. A muzzle flash, whose
			alpha falls from 1 to 0 as it grows from half its size to all of it, stayed at its brightest all its life
			and died at its largest: the assault rifle's round flash a white disc. HALO_H3_FX_ADDED_FADE=0: as before) */
			if (h3fx_knob("HALO_H3_FX_ADDED_FADE") && !m->made_mesh)
			{
				for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
					for (i = 0; i < 3; i++)
						m->style.color[s][i] *= m->style.alpha[s];
			}
		}
	}

	/* (an animated palette: its colour over the particle's life the palette's
	rows' at the palette animation's v, against the row the sheet was baked
	at) */
	if (palette_anim.present && h2fx_over_life(&palette_anim) && h3fx.keys[m->sheet].rows_known && !getenv("HALO_H3_FX_PALETTE_STILL"))
	{
		struct h3fx_sheet_key const *key = &h3fx.keys[m->sheet];
		long s0 = (long)(key->palette_v * 15.0f + 0.5f), s;

		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
		{
			float t = (float)s / (float)(H2_PARTICLE_STYLE_SAMPLES - 1);
			long row = (long)(h2fx_clamp01(h2fx_scalar(&palette_anim, t, 0.5f, 0.0f)) * 15.0f + 0.5f);

			for (i = 0; i < 3; i++)
				m->style.color[s][i] = h2fx_clamp01(m->style.color[s][i] *
					(key->rows[s0][i] > 0.01f ? key->rows[row][i] / key->rows[s0][i] : 1.0f));
		}
	}
	/* its sprites: the sheet's sequences from the prt3's first, as many as
	its count (0: all); a frame index of its age plays the sequence over
	its life, else a random frame */
	{
		struct h2fx_sheet const *sh = &h2fx.sheets[m->sheet];
		short first = h3_cache_read16(cache, p.address + H3FXT_PRT3_FIRST_SEQUENCE), n = h3_cache_read16(cache, p.address + H3FXT_PRT3_SEQUENCE_COUNT);
		long frames;

		if (first < 0 || first >= sh->real_sequence_count)
			first = 0;
		if (n <= 0 || first + n > sh->real_sequence_count)
			n = (short)(sh->real_sequence_count - first);
		m->first_sequence = first;
		m->sequence_count = n;
		frames = sh->sequences[first].count;
		if (frames > 1 && frame.present && frame.type != 1 && frame.input == 0)
			m->frames_per_second = (float)frames / (0.5f * (m->life[0] + m->life[1]));
		else if (frames > 1)
		{
			short split = h2fx_sheet_split(&h2fx.sheets[m->sheet], first);

			if (split != NONE)
			{
				m->first_sequence = split;
				m->sequence_count = (short)frames;
			}
			else
				m->random_frame = TRUE;
		}
	}
	/* this engine's particle flags: self-illuminated unless lit (its
	lighting option, or tint from lightmap - appearance bit 3), the mirrors
	(0, 1) */
	m->flags = 1UL << 9;
	if ((appearance & (1UL << 3)) || (lighting > 0 && !getenv("HALO_H3_FX_UNLIT")))
		m->flags = 0;
	/* (its random mirrorings, u and v - appearance bits 0 and 1. One drawn along its direction is never mirrored along
	it: this engine mirrors a sprite's corners about its registration point, so a light spike - its bright end at its
	place, its length out along its direction - mirrored along its length pointed the other way, half the spike
	grenade's rays into the floor where the original's all rise. Its mirroring across its length is kept: an upright
	one's (authored standing, turned a quarter here) u across it is this engine's v. HALO_H3_FX_MIRROR_ALONG=1: mirrored
	along it too, as before) */
	if (m->orientation == 1 && !(getenv("HALO_H3_FX_MIRROR_ALONG") && atoi(getenv("HALO_H3_FX_MIRROR_ALONG"))))
	{
		boolean upright = h3fx_knob("HALO_H3_FX_UPRIGHT") && (appearance & (1UL << 5)) != 0;

		if (appearance & (1UL << (upright ? 0 : 1)))
			m->flags |= 1UL << 11;
	}
	else
	{
		if (appearance & (1UL << 0))
			m->flags |= 1UL << 10;
		if (appearance & (1UL << 1))
			m->flags |= 1UL << 11;
	}
	if (m->random_frame)
		m->flags |= 1UL << 2;
	/* its movement: debris falls and bounces (the kit's point physics),
	the rest drift by Halo 3's own acceleration (its self acceleration's
	up: a smoke's rise, gravity's world 3 wu/s2) */
	m->physics = h3fx_physics_kind(read_emitter.physics);
	/* (HALO_H3_FX_MOVEMENTS=0: the kind by its template's name, no friction, as before) */
	if (h3fx_knob("HALO_H3_FX_MOVEMENTS"))
	{
		boolean collides;

		h3fx_movements(emitter, &moved_gravity, &moved_drag, &collides);
		m->physics = m->mesh != NONE && m->physics == _h2fx_physics_debris ? m->physics :
			collides && moved_gravity >= 0.05f && moved_drag < 2.0f ? _h2fx_physics_debris : _h2fx_physics_drift;
	}
	if (m->physics != _h2fx_physics_debris && m->physics != _h2fx_physics_light)
	{
		float up = read_emitter.acceleration_from[2], a[2];
		/* (its self acceleration: the vector its emitter gives each particle, as it flies - a smoke's rise, a
		spark's drift aside, paper blown along a street. HALO_H3_FX_SELF_ACCELERATION=0: the first vector's up
		times its function's middle value alone, as before - nothing sideways, and none where the function's
		value is 0 at the first vector) */
		boolean own = h3fx_knob("HALO_H3_FX_SELF_ACCELERATION") && h3fx_self_acceleration(&read_emitter,
			h3_cache_read16(cache, system + H3FXT_SYSTEM_COORDINATE) == 1, &m->style.acceleration);

		h2fx_bounds(&accel, 0.0f, a);
		m->physics = _h2fx_physics_drift;
		m->style.flags |= H2_PARTICLE_STYLE_MOTION;
		m->style.gravity = !own && accel.present ? -0.5f * (a[0] + a[1]) * (up != 0.0f ? up : 0.0f) / 3.0f : 0.0f;
		if (h3fx.debug && own && m->style.acceleration)
			platform_log("h3 effects: %s: self acceleration %d: %.3f %.3f %.3f to %.3f %.3f %.3f, function type %d input %d range %d, "
				"%.3f..%.3f", h3_cache_tag_name(cache, prt3), (int)m->style.acceleration, read_emitter.acceleration_from[0],
				read_emitter.acceleration_from[1], read_emitter.acceleration_from[2], read_emitter.acceleration_to[0],
				read_emitter.acceleration_to[1], read_emitter.acceleration_to[2], (int)read_emitter.acceleration.type,
				(int)read_emitter.acceleration.input, (int)read_emitter.acceleration.range, read_emitter.acceleration.minimum,
				read_emitter.acceleration.maximum);
		m->style.gravity += moved_gravity;
		if (m->style.gravity < -2.0f)
			m->style.gravity = -2.0f;
		if (m->style.gravity > 2.0f)
			m->style.gravity = 2.0f;
		m->style.drag = moved_drag;
	}
	/* the entry: its location, camera mode, attached when local */
	{
		long location = (long)h3_cache_read32(cache, system + 0x14);
		short coordinates = h3_cache_read16(cache, system + 0x18);

		m->location = (short)(location >= 0 && location < e->location_count ? location : 0);
		m->environment = h3_cache_read16(cache, system + 0x1A);
		m->disposition = h3_cache_read16(cache, system + 0x1C);
		m->camera_mode = h3_cache_read16(cache, system + 0x1E);
		m->style.sort_bias = (float)h3_cache_read16(cache, system + 0x20);
		if (m->style.sort_bias < -100.0f || m->style.sort_bias > 100.0f)
			m->style.sort_bias = 0.0f;
		if (m->environment < 0 || m->environment > 3)
			m->environment = 0;
		if (m->disposition < 0 || m->disposition > 2)
			m->disposition = 0;
		if (m->camera_mode < 0 || m->camera_mode > 3)
			m->camera_mode = 0;
		m->attached = coordinates == 1;
	}
	/* (its motion blur: one drawn along its direction - billboard 2, a spark - is drawn out by its flight in a frame times
	its motion blur translation scale (prt3 0x30; 1 in every particle of the maps seen), as it is drawn
	(h3_particle_motion_set): Halo 3's sparks are streaks - the frag grenade's long sparks rays round its flash. Drawn at
	their size alone they were specks. HALO_H3_FX_MOTION_BLUR=0: not) */
	if (m->orientation == 1 && pmdf == NONE && !m->made_mesh && h3fx_knob("HALO_H3_FX_MOTION_BLUR"))
	{
		float translation = h3_cache_readf(cache, p.address + 0x30);

		m->style.motion_blur = translation > 0.0f && translation < 10.0f ? translation : 0.0f;
	}
	m->style.flags |= H2_PARTICLE_STYLE_SCALE | H2_PARTICLE_STYLE_ALPHA | H2_PARTICLE_STYLE_COLOR;
	if (h3fx_light_on())
		m->style.flags |= H2_PARTICLE_STYLE_GROWS;
	if (h3fx.debug)
	{
		platform_log("h3 effects: %s event %d: %s albedo %d blend %d->%d orient %d seq %d+%d fps %.1f%s life %.2f-%.2f count %d-%d x%d dist %d "
			"radius %.3f-%.3f velocity %.2f-%.2f cone %.2f emission %.2f-%.2f tint a%.2f/%.2f rgb %.2f %.2f %.2f attached %d camera %d physics %d "
			"gravity %.2f sort %.0f; size type %d in %d, alpha type %d, scale %.2f..%.2f alpha %.2f..%.2f",
			h3_cache_tag_name(cache, e->sources[0]), (int)event_index, m->name, (int)albedo, (int)blend_mode, (int)m->blend, (int)m->orientation,
			(int)m->first_sequence, (int)m->sequence_count, m->frames_per_second, m->random_frame ? " random" : "", m->life[0], m->life[1],
			(int)m->count[0], (int)m->count[1], (int)m->repeat, (int)m->distribution, m->radius[0], m->radius[1], m->velocity[0], m->velocity[1],
			m->cone, m->emission_radius[0], m->emission_radius[1], m->tint[0][0], m->tint[1][0], m->tint[0][1], m->tint[0][2], m->tint[0][3],
			(int)m->attached, (int)m->camera_mode, (int)m->physics, m->style.gravity, m->style.sort_bias, (int)size.type, (int)size.input,
			(int)alpha.type, m->style.scale[0], m->style.scale[H2_PARTICLE_STYLE_SAMPLES - 1], m->style.alpha[0],
			m->style.alpha[H2_PARTICLE_STYLE_SAMPLES - 1]);
	}
	h2fx.emitter_count++;
	return TRUE;
}

/* ---------- private code: lights */

/* set while h3fx1_held_light asks for a light: a weapon's or projectile's attachment */
static boolean h3fx1_light_held;

H2_ALIGN static int h3fx1_brightest_setting(void)
{
	static int setting = -1;

	if (setting < 0)
		setting = getenv("HALO_H3_FX1_LIGHT_BRIGHTEST") ? atoi(getenv("HALO_H3_FX1_LIGHT_BRIGHTEST")) : 1;
	return setting;
}

/* the longest event a light, a flare or a beam lasts as long as, seconds */
H2_ALIGN static float h3fx_longest_event(void)
{
	/* (the regenerator's event of fifteen seconds, the bubble shield's of twenty) */
	return h3fx_knob("HALO_H3_FX_EVENT_LIFE") ? 120.0f : 10.0f;
}

/* a Halo 3 light (ligh) made this engine's (h2fx.lights' index), NONE: its
layout (Assembly's Halo3 ligh.xml) - flags 0, type 4 (0 sphere, 1
frustum), maximum distance 8, colour (its input and range sids 0x18/0x1C,
its function's data 0x28), intensity (0x3C/0x40, data 0x4C), destroy after
0x7C (0 never: an effect's light then lives as its event - else a tenth of
a second, a muzzle flash's). Its colour the colour function's at its
input's start, times its intensity's peak (this engine's light: brighter
than white a wider one, at most twice - h2fx_light_write) */
H2_ALIGN static short h3fx_light_for(long tag, float event_duration)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	struct h2fx_light *o;
	struct h2fx_function color, intensity;
	float bounds[2], rgb[3], most, life;
	long i;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'ligh')
		return NONE;
	/* (one a tag, and a life where its event gives it that) */
	life = h3_cache_readf(cache, t.address + 0x7C);
	if (!(life > 0.0f) || life > 60.0f)
		life = event_duration > 0.0f && event_duration < h3fx_longest_event() ? event_duration : 0.1f;
	for (i = 0; i < h2fx.light_count; i++)
	{
		if (h2fx.lights[i].h2_tag == tag && (h2fx.lights[i].event_life == life || !h3fx_knob("HALO_H3_FX_EVENT_LIFE")))
			return (short)i;
	}
	if (!h2fx_room((void **)&h2fx.lights, &h2fx.light_capacity, h2fx.light_count, 16, 256, sizeof(*h2fx.lights)))
		return NONE;
	/* (the property reader's head is 4 bytes before its data: here the
	output modifier input's sid - its inputs set apart, below) */
	h3fx_property_read(t.address + 0x24, &color);
	h3fx_property_read(t.address + 0x48, &intensity);
	color.input = color.range = intensity.input = intensity.range = 0;
	if (color.present && h2fx_function_is_color(&color))
		h2fx_rgb(&color, 0.0f, 0.5f, rgb);
	else
		rgb[0] = rgb[1] = rgb[2] = 1.0f;
	/* (a colour black at its input's start - the SMG's firing light, black to yellow by its input - its
	brightest point over the input and range instead: before, it was refused as no light. INFERRED: which point the game
	lights it at is not measured; the start is kept wherever it has a colour) */
	/* (HALO_H3_FX1_LIGHT_BRIGHTEST 1 (default): a held weapon/projectile light only (the SMG's, scaled by
	the weapon's illumination); 2: every light (as first built - the wrecks' trans_hull_destroyed and the
	grav lift's lights, which fade in from black, then on at their brightest for their whole life); 0: none (as before) */
	if (color.present && h2fx_function_is_color(&color) && !(rgb[0] > 0.05f || rgb[1] > 0.05f || rgb[2] > 0.05f) &&
		(h3fx1_brightest_setting() >= 2 || (h3fx1_brightest_setting() == 1 && h3fx1_light_held)))
	{
		static float const at[3] = { 0.0f, 0.5f, 1.0f };
		int a, b, c;

		for (a = 0; a < 3; a++)
		{
			for (b = 0; b < 3; b++)
			{
				float x[3], peak, best;

				h2fx_rgb(&color, at[a], at[b], x);
				peak = x[0] > x[1] ? (x[0] > x[2] ? x[0] : x[2]) : (x[1] > x[2] ? x[1] : x[2]);
				best = rgb[0] > rgb[1] ? (rgb[0] > rgb[2] ? rgb[0] : rgb[2]) : (rgb[1] > rgb[2] ? rgb[1] : rgb[2]);
				if (peak > best)
					for (c = 0; c < 3; c++)
						rgb[c] = x[c];
			}
		}
	}
	h2fx_bounds(&intensity, 1.0f, bounds);
	if (!(bounds[1] > 0.0f))
		bounds[1] = intensity.present ? h2fx_scalar(&intensity, 0.0f, 1.0f, 1.0f) : 1.0f;
	o = &h2fx.lights[h2fx.light_count];
	memset(o, 0, sizeof(*o));
	o->h2_tag = tag;
	snprintf(o->name, sizeof(o->name), "%s", tag_short_name(h3_cache_tag_name(cache, tag)));
	o->lens = NONE;
	o->radius = h3_cache_readf(cache, t.address + 8);
	if (!(o->radius > 0.0f) || o->radius > 100.0f)
		return NONE;
	for (i = 0; i < 3; i++)
		o->color[i] = rgb[i] * (bounds[1] > 0.0f && bounds[1] < 1000.0f ? bounds[1] : 1.0f);
	o->brightness = 1.0f;
	o->event_life = life;
	/* (HALO_H3_FX_LIFE=n: as the particles, n times as long - tests) */
	if (getenv("HALO_H3_FX_LIFE") && atof(getenv("HALO_H3_FX_LIFE")) > 0.0)
		life *= (float)atof(getenv("HALO_H3_FX_LIFE"));
	o->duration = life;
	o->falloff = 0;
	most = o->color[0] > o->color[1] ? o->color[0] : o->color[1];
	most = most > o->color[2] ? most : o->color[2];
	if (!(most > 0.001f))
	{
		if (h3fx.debug || getenv("HALO_H3_FX1_LOG"))
			platform_log("h3 effects: light %s: no colour (black) - not made", h3_cache_tag_name(cache, tag));
		return NONE;
	}
	o->strength = most;
	for (i = 0; i < 3; i++)
		o->color[i] = most > 1.0f ? o->color[i] / most : o->color[i] < 0.0f ? 0.0f : o->color[i];
	/* (its intensity an HDR value under the frame's exposure, its radius the tag's) */
	if (h3fx1_on("HALO_H3_FX1_LIGHTS"))
	{
		/* (the hue normalised in every case - a light under intensity 1 kept colour x intensity and
		lost the exposure: the rifles' muzzle lights 1.41-2.35 x too dim) */
		if (most < 1.0f)
			for (i = 0; i < 3; i++)
				o->color[i] /= most;
		o->hdr = most * (h3fx1_bake_exposure > 0.0f ? h3fx1_bake_exposure : 1.0f);
		o->strength = 1.0f;
	}
	if (h3fx.debug)
		platform_log("h3 effects: light %s: type %d radius %.2f colour %.2f %.2f %.2f (colour type %d, intensity type %d %.2f..%.2f, inputs %s/%s) "
			"strength %.2f hdr %.2f life %.2f s flags %08lx", h3_cache_tag_name(cache, tag), (int)h3_cache_read16(cache, t.address + 4), o->radius,
			o->color[0], o->color[1], o->color[2], (int)color.type, (int)intensity.type, bounds[0], bounds[1],
			h3_cache_string(cache, h3_cache_read32(cache, t.address + 0x18)), h3_cache_string(cache, h3_cache_read32(cache, t.address + 0x3C)),
			o->strength, o->hdr, o->duration, (unsigned long)h3_cache_read32(cache, t.address));
	return (short)h2fx.light_count++;
}

/* a Halo 3 lens flare (lens) made this engine's (h2fx.lenses'), NONE.
Its layout (Assembly's Halo3MCC lens.xml, the root 0x9C): occlusion offset
distance 0xC, near fade 0x1C, far fade 0x20, bitmap 0x24, flags 0x34 (bit 3
only in third person), rotation function 0x38 and its scale 0x3C,
reflections 0x44 (0x9C each: flags 0 - bit 1 radius scaled by distance -,
bitmap index 4, rotation offset 0x18, axis offset 0x1C, radius bounds 0x28,
brightness bounds 0x30, colour 0x88). The sheet its bitmap, drawn additive
(Halo 3's flares add); its curves (radius, scale, brightness by an external
input) are not read: each reflection at its bounds' upper. */
H2_ALIGN static float h3fx_lens_function_upper(unsigned long property);

H2_ALIGN static short h3fx_lens_for(long tag)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	struct h2fx_lens *l;
	long count, i;
	unsigned long reflections;
	short sheet;

	for (i = 0; i < h2fx.lens_count; i++)
	{
		if (h2fx.lenses[i].h2_tag == tag)
			return (short)i;
	}
	if (tag == NONE || !h3fx.build || (getenv("HALO_H3_FX_LENS_FLARES") && !atoi(getenv("HALO_H3_FX_LENS_FLARES"))) ||
		!h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'lens' || !t.address ||
		!h3_cache_block(cache, t.address + 0x44, 0x9C, &count, &reflections) || count < 1 ||
		(sheet = h3fx_sheet_for(h3fx.build, h3_cache_reference(cache, t.address + 0x24), NONE, NONE, H3FX_ALBEDO_DIFFUSE, H3FX_BLEND_ADDITIVE,
			0.0f, 0.0f)) == NONE ||
		!h2fx_room((void **)&h2fx.lenses, &h2fx.lens_capacity, h2fx.lens_count, 8, 64, sizeof(*h2fx.lenses)))
	{
		return NONE;
	}
	l = &h2fx.lenses[h2fx.lens_count];
	memset(l, 0, sizeof(*l));
	l->h2_tag = tag;
	snprintf(l->name, sizeof(l->name), "%s", tag_short_name(h3_cache_tag_name(cache, tag)));
	l->sheet = sheet;
	l->occlusion_radius = h3_cache_readf(cache, t.address + 0xC);
	if (!(l->occlusion_radius > 0.01f) || l->occlusion_radius > 10.0f)
		l->occlusion_radius = 0.1f;
	l->near_fade = h3_cache_readf(cache, t.address + 0x1C);
	l->far_fade = h3_cache_readf(cache, t.address + 0x20);
	if (!(l->near_fade >= 0.0f) || l->near_fade > 1000.0f)
		l->near_fade = 0.0f;
	if (!(l->far_fade >= 0.0f) || l->far_fade > 10000.0f)
		l->far_fade = 0.0f;
	l->third_person_only = (h3_cache_read16(cache, t.address + 0x34) & 8) != 0;
	l->rotation_function = h3_cache_read16(cache, t.address + 0x38);
	if (l->rotation_function < 0 || l->rotation_function > 4)
		l->rotation_function = 0;
	l->rotation_scale = h3_cache_readf(cache, t.address + 0x3C);
	if (!(l->rotation_scale > -1000.0f && l->rotation_scale < 1000.0f))
		l->rotation_scale = 0.0f;
	l->corona_scale[0] = l->corona_scale[1] = 1.0f;
	for (i = 0; i < count && l->reflection_count < (long)(sizeof(l->reflections) / sizeof(l->reflections[0])); i++)
	{
		unsigned long q = reflections + 0x9C * (unsigned long)i;
		struct h2fx_reflection *o = &l->reflections[l->reflection_count];
		short image = h3_cache_read16(cache, q + 4);
		unsigned short flags = (unsigned short)h3_cache_read16(cache, q);
		int k;

		/* (disabled for debugging) */
		if (flags & (1U << 8))
			continue;
		/* (this engine's: rotate from the centre 1, radius times its distance 2. A radius is world units without it, in
		Halo 3 too: the bubble shield's of 0.125 stands 0.125 across its dome of 1.45. HALO_H3_FX_LENS_WORLD=0: as before) */
		o->flags = (unsigned short)((flags & 1) | (((flags & 2) != 0) == (h3fx_knob("HALO_H3_FX_LENS_WORLD") != 0) ? 2 : 0));
		o->sequence = image >= 0 && image < h2fx.sheets[sheet].real_sequence_count ? image : 0;
		o->position = h3_cache_readf(cache, q + 0x1C);
		o->rotation = h3_cache_readf(cache, q + 0x18);
		o->radius[0] = o->radius[1] = h3_cache_readf(cache, q + 0x2C);
		o->brightness[0] = o->brightness[1] = h2fx_clamp01(h3_cache_readf(cache, q + 0x34));
		/* (MCC's maps: the two as functions - h3fx_lens_function_upper. HALO_H3_FX_LENS_MCC=0: none kept there, as before) */
		if (!(o->radius[1] > 0.0f) && !(o->brightness[1] > 0.0f) && h3fx_knob("HALO_H3_FX_LENS_MCC"))
		{
			o->radius[0] = o->radius[1] = h3fx_lens_function_upper(q + 0x34);
			o->brightness[0] = o->brightness[1] = h2fx_clamp01(h3fx_lens_function_upper(q + 0x70));
		}
		for (k = 0; k < 3; k++)
			o->color[k] = h2fx_clamp01(h3_cache_readf(cache, q + 0x88 + 4 * (unsigned long)k));
		if (!(o->radius[1] > 0.0f) || o->radius[1] > 100.0f || !(o->brightness[1] > 0.0f))
			continue;
		if (o->color[0] + o->color[1] + o->color[2] <= 0.0f)
			o->color[0] = o->color[1] = o->color[2] = 1.0f;
		if (h3fx.debug)
			platform_log("h3 effects: lens flare %s reflection %ld: flags %x image %d position %.2f radius %.3f brightness %.2f colour %.2f %.2f %.2f",
				h3_cache_tag_name(cache, tag), i, (unsigned)flags, (int)image, o->position, o->radius[1], o->brightness[1], o->color[0], o->color[1],
				o->color[2]);
		l->reflection_count++;
	}
	if (l->reflection_count == 0)
		return NONE;
	h3fx.lenses_made++;
	return (short)h2fx.lens_count++;
}

/* a lens flare reflection's ranged value, in MCC's maps: there a reflection's radius and brightness are functions
(properties at 0x34 and 0x70: an input and range byte, then the function's data - its type and flags, its two ends as
floats at 4 and 8) where the 360's maps, as this cache translates them, hold the two ends themselves (0x28, 0x30).
Their data is longer than the effects' function reader takes (872 bytes), so only its ends are read: the upper, as the
360's is used. 0 when it has none */
H2_ALIGN static float h3fx_lens_function_upper(unsigned long property)
{
	unsigned long size = 0, at = 0;
	float ends[2];

	if (!h3_cache_data(h3fx.cache, property + 4, &size, &at) || size < 12 || !h3_cache_read(h3fx.cache, at + 4, 8, ends))
		return 0.0f;
	if (h3_cache_is_x360(h3fx.cache))
	{
		int k;

		for (k = 0; k < 2; k++)
		{
			unsigned char *b = (unsigned char *)&ends[k], t;

			t = b[0], b[0] = b[3], b[3] = t;
			t = b[1], b[1] = b[2], b[2] = t;
		}
	}
	ends[0] = ends[0] > ends[1] ? ends[0] : ends[1];
	return ends[0] > 0.0f && ends[0] < 1000.0f ? ends[0] : 0.0f;
}

/* a Halo 3 lens flare made a light of it alone (h2fx.lights', NONE): its
reflections' colour, lasting the event (a quarter second at least, ten at
most) */
H2_ALIGN static short h3fx_lens_light_for(long tag, float event_duration)
{
	struct h2fx_light *o;
	short lens;
	long i;
	/* (a quarter of a second at least, a flash's; but one a loop makes anew each tick - event_duration below 0, its
	length - no longer than that, or eight lie over one another. One a tag and a length: the regenerator's of its first
	tick is not its fifteen seconds'. HALO_H3_FX_EVENT_LIFE=0: as before) */
	float longest = h3fx_longest_event();
	float life = event_duration < 0.0f ? -event_duration : event_duration > 0.25f ? (event_duration < longest ? event_duration : longest) : 0.25f;

	for (i = 0; i < h2fx.light_count; i++)
	{
		if (h2fx.lights[i].h2_tag == tag && h2fx.lights[i].lens_only && (h2fx.lights[i].duration == life || !h3fx_knob("HALO_H3_FX_EVENT_LIFE")))
			return (short)i;
	}
	lens = h3fx_lens_for(tag);
	if (lens == NONE || !h2fx_room((void **)&h2fx.lights, &h2fx.light_capacity, h2fx.light_count, 16, 256, sizeof(*h2fx.lights)))
		return NONE;
	o = &h2fx.lights[h2fx.light_count];
	memset(o, 0, sizeof(*o));
	o->h2_tag = tag;
	snprintf(o->name, sizeof(o->name), "%s", tag_short_name(h3_cache_tag_name(h3fx.cache, tag)));
	o->lens = lens;
	o->lens_only = TRUE;
	memcpy(o->color, h2fx.lenses[lens].reflections[0].color, sizeof(o->color));
	o->strength = 1.0f;
	o->brightness = 1.0f;
	o->duration = life;
	o->radius = 0.0f;
	return (short)h2fx.light_count++;
}

/* an event's light parts (Halo 3's part block: 0x60 each - environment 0,
violence 2, location 4, flags 8, group 0xC, tag 0x10, velocity 0x20, cone
0x30, angular velocity 0x34, radius modifier 0x3C, A/B scales 0x58/0x5C)
made the effect's parts (h2fx.parts) of this engine's event; how many */
H2_ALIGN static long h3fx_light_parts(struct h2fx_effect *e, short event, unsigned long parts, long count, short const *location_map,
	long location_count, float event_duration)
{
	struct h3_cache *cache = h3fx.cache;
	long k, made = 0;
	boolean each_tick = e->loop_start != NONE && event >= e->loop_start && event_duration < 0.05f && h3fx_knob("HALO_H3_FX_EVENT_LIFE");

	if ((getenv("HALO_H3_FX_LIGHTS") && !atoi(getenv("HALO_H3_FX_LIGHTS"))) || h3fx_contrails_ribbons)
		return 0;
	for (k = 0; k < count; k++)
	{
		unsigned long q = parts + H3FXT_PART_SIZE * (unsigned long)k;
		struct h2fx_part *o;
		short index, location;

		if (h3_cache_read32(cache, q + 0xC) == 'lens')
			index = h3fx_lens_light_for(h3_cache_reference(cache, q + 0x10), each_tick ? -0.034f : event_duration);
		else if (h3_cache_read32(cache, q + 0xC) == 'ligh')
			index = h3fx_light_for(h3_cache_reference(cache, q + 0x10), event_duration);
		else
			continue;
		if (index == NONE || !h2fx_room((void **)&h2fx.parts, &h2fx.part_capacity, h2fx.part_count, 32, 2048, sizeof(*h2fx.parts)))
			continue;
		o = &h2fx.parts[h2fx.part_count++];
		memset(o, 0, sizeof(*o));
		o->event = event;
		location = h3_cache_read16(cache, q + 4);
		o->location = location >= 0 && location < location_count && location < H2FX_MAXIMUM_LOCATIONS ? location_map[location] : location_map[0];
		o->group = 'ligh';
		o->index = index;
		o->environment = h3_cache_read16(cache, q);
		o->disposition = h3_cache_read16(cache, q + 2);
		if (o->environment < 0 || o->environment > 3)
			o->environment = 0;
		if (o->disposition < 0 || o->disposition > 2)
			o->disposition = 0;
		o->flags = (unsigned short)(h3_cache_read16(cache, q + 8) & 7);
		o->velocity[0] = h3_cache_readf(cache, q + 0x20);
		o->velocity[1] = h3_cache_readf(cache, q + 0x24);
		o->cone = h3_cache_readf(cache, q + 0x30);
		o->angular_velocity[0] = h3_cache_readf(cache, q + 0x34);
		o->angular_velocity[1] = h3_cache_readf(cache, q + 0x38);
		o->radius_modifier[0] = h3_cache_readf(cache, q + 0x3C);
		o->radius_modifier[1] = h3_cache_readf(cache, q + 0x40);
		if (!(o->radius_modifier[0] > 0.0f) && !(o->radius_modifier[1] > 0.0f))
			o->radius_modifier[0] = o->radius_modifier[1] = 1.0f;
		o->scale_a = h3_cache_read32(cache, q + 0x58) & 0x3F;
		o->scale_b = h3_cache_read32(cache, q + 0x5C) & 0x3F;
		e->part_count++;
		made++;
	}
	return made;
}

/* ---------- private code: decals (Halo 3's) */

/* decal systems whose decal the sheet table refused (h3fx_sheet_refused): their effects keep has_decals off */
static long h3fx1_decals_refused;

void halo_local_date(int *month, int *day);

/* whether a render method's bitmap's frame is picked by the "holiday" input, and how many images its base map has -
Valhalla's wall messages, levels\\shared\\decals\\human\\military\\datedecal: ten images, the function's range 0..9.
The input is named in an animated parameter: the render method's own (its parameters at 0x1C, 0x3C each; a
parameter's animated parameters at 0x30) in an Xbox 360 map, and its postprocess's overlays (the postprocess at
0x28, its overlays at 0x5C) in both - an MCC map keeps no parameters. Either list's entry is 0x24: its kind at 0
- 7 the frame index -, the input's name at 4 */
H2_ALIGN static boolean h3fx1_holiday_listed(unsigned long block_field)
{
	struct h3_cache *cache = h3fx.cache;
	long count, k;
	unsigned long animated;

	if (!h3_cache_block(cache, block_field, 0x24, &count, &animated))
		return FALSE;
	for (k = 0; k < count && k < 16; k++)
	{
		unsigned long at = animated + 0x24 * (unsigned long)k;

		if (h3_cache_read32(cache, at) == 7 && !strcmp(h3_cache_string(cache, h3_cache_read32(cache, at + 4)), "holiday"))
			return TRUE;
	}
	return FALSE;
}

H2_ALIGN static boolean h3fx1_decal_holiday(unsigned long rm, long *frames)
{
	struct h3_cache *cache = h3fx.cache;
	long count, image_count, i, base;
	unsigned long parameters, post, images;
	struct h3_cache_tag t;
	boolean found = FALSE;

	*frames = 0;
	if (h3_cache_block(cache, rm + H3FXT_RM_POSTPROCESS, 0x8C, &count, &post) && count >= 1)
		found = h3fx1_holiday_listed(post + 0x5C);
	if (!found && h3_cache_block(cache, rm + 0x1C, 0x3C, &count, &parameters))
	{
		for (i = 0; i < count && i < 64 && !found; i++)
			found = h3fx1_holiday_listed(parameters + 0x3C * (unsigned long)i + 0x30);
	}
	if (!found)
		return FALSE;
	base = h3fx_rm_bitmap(rm, "base_map");
	if (base != NONE && h3_cache_tag_get(cache, base, &t) && h3_cache_block(cache, t.address + 0x60, 0x30, &image_count, &images))
		*frames = image_count;
	return TRUE;
}

/* The frame Halo 3's "holiday" input picks on a date. The map's data gives the input's name and the frames (ten on
Valhalla's wall message, its function's range 0..9) but not the days: those are the game's own, in no file read
here. The days below are MEASURED: the original run with its clock set to that day's noon, the wall looked at, and
its message matched to a frame of the map's bitmap. Frames 2, 3, 7 and 9 have not been seen on any day tried
(February 14, June 15, December 12, 24, 26 and 31 show the wall with no message): their days are still to
be found, and until then no day picks them. Any other day: frame 0, no message */
H2_ALIGN static long h3_holiday_of_date(int month, int day)
{
	static struct { int month, day; long frame; } const days[] =
	{
		{ 1, 1, 1 },
		{ 7, 4, 4 },
		{ 7, 7, 5 },
		{ 10, 31, 6 },
		{ 12, 25, 8 },
	};
	unsigned long i;

	for (i = 0; i < NUMBEROF(days); i++)
	{
		if (days[i].month == month && days[i].day == day)
			return days[i].frame;
	}
	return 0;
}

/* the frame the "holiday" input picks on the local date (halo_local_date: HALO_DATE=MM-DD another day's), of frames;
0 the everyday one. HALO_H3_HOLIDAY_FRAME=n: that frame whatever the day (to see each) */
H2_ALIGN static long h3fx1_holiday_frame(long frames)
{
	char const *forced = getenv("HALO_H3_HOLIDAY_FRAME");
	long frame;

	if (forced && *forced)
		frame = atol(forced);
	else
	{
		int month = 0, day = 0;

		halo_local_date(&month, &day);
		frame = h3_holiday_of_date(month, day);
	}
	return frame > 0 && frame < frames ? frame : 0;
}

/* one decal of a Halo 3 decal system (its entry at entry, 0x74 each - see h3fx1_decal_for) made this engine's decal
(build->decals', NONE); flags the system's (its offset 0) */
H2_ALIGN static short h3fx1_decal_one(struct build *build, long tag, struct h3_cache_tag const *t, unsigned long entry, long which, long count)
{
	struct h3_cache *cache = h3fx.cache;
	struct decal_made *d, *grown;
	struct h2fx_sheet *sh;
	unsigned long rm = entry + 8, flags;
	long base, alpha, palette, n;
	short sheet, albedo = H3FX_ALBEDO_DIFFUSE, layer = 1, bake = H3FX_BLEND_ALPHA_BLEND;
	char const *blend_name = "", *albedo_name = "";
	boolean palettized, alpha_mapped;
	float extent = 0.0f;
	int c;

	if (build->decal_count >= 1024)
		return NONE;
	base = h3fx_rm_bitmap(rm, "base_map");
	alpha = h3fx_rm_bitmap(rm, "alpha_map");
	palette = h3fx_rm_bitmap(rm, "palette");
	h3fx_rm_option(rm, "blend_mode", &blend_name);
	h3fx_rm_option(rm, "albedo", &albedo_name);
	/* (palettized / palettized_plus_alpha - the blood splats, some impacts - looked up in
	their palette, as a particle's: drawn from the index map alone they were grey. The palette's row: its middle (the
	decal's palette parameter's value not read - INFERRED)) */
	palettized = strstr(albedo_name, "palettized") != NULL && palette != NONE;
	alpha_mapped = alpha != NONE && strstr(albedo_name, "alpha") != NULL;
	albedo = palettized ? (alpha_mapped ? H3FX_ALBEDO_PALETTIZED_SPRITE_ALPHA : H3FX_ALBEDO_PALETTIZED) :
		alpha_mapped ? H3FX_ALBEDO_DIFFUSE_SPRITE_ALPHA : H3FX_ALBEDO_DIFFUSE;
	/* (add_src_times_srcalpha - the plasma grenade's glow - baked colour x alpha and added; pre_multiplied_alpha
	drawn as alpha blend of the straight colour, the same picture) */
	if (!strcmp(blend_name, "add_src_times_srcalpha"))
		bake = H3FX_BLEND_ADD_SRC_TIMES_SRCALPHA;
	/* (the last 20 sheets kept for particles: a level of many weapons - Snowbound - ran out of them) */
	if (base == NONE)
		sheet = NONE;
	else if (h2fx.sheet_count >= H2FX_MAXIMUM_SHEETS - 20)
	{
		h3fx_sheet_refused(base);
		sheet = NONE;
	}
	else
	{
		/* (its base map's image the "holiday" input picks today) */
		long frames = 0, frame = h3fx1_decal_holiday(rm, &frames) ? h3fx1_holiday_frame(frames) : 0;

		h3fx_sheet_image = frame;
		sheet = h3fx_sheet_for(build, base, palettized ? palette : NONE, alpha, albedo, bake, 0.5f, 0.0f);
		h3fx_sheet_image = 0;
		if (frames > 0)
			platform_log("h3 effects: decal %s: its base map's frame by the \"holiday\" input: %ld of %ld", h3_cache_tag_name(cache, tag),
				frame, frames);
	}
	if (h3fx.debug || getenv("HALO_H3_FX1_LOG"))
		platform_log("h3 fx1: decal system %s: decal %ld of %ld: albedo '%s' blend '%s', base %s palette %s alpha %s: sheet %d",
			h3_cache_tag_name(cache, tag), which, count, albedo_name, blend_name, base != NONE ? h3_cache_tag_name(cache, base) : "none",
			palettized ? h3_cache_tag_name(cache, palette) : "none", alpha != NONE ? h3_cache_tag_name(cache, alpha) : "none", (int)sheet);
	if (sheet == NONE)
	{
		if (base != NONE)
			h3fx1_decals_refused++;
		return NONE;
	}
	sh = &h2fx.sheets[sheet];
	if (sh->real_sequence_count == 1 && sh->sequences[0].count > 1)
		h2fx_sheet_split(sh, 0);
	for (n = 0; n < sh->sprite_count; n++)
	{
		struct h2fx_sprite const *sp = &sh->sprites[n];
		struct bitmap const *b = &build->bitmaps[sh->images[sp->image]];
		float w = (sp->bounds[1] - sp->bounds[0]) * (float)b->width, hh = (sp->bounds[3] - sp->bounds[2]) * (float)b->height;

		if (w > extent)
			extent = w;
		if (hh > extent)
			extent = hh;
	}
	grown = realloc(build->decals, (size_t)(build->decal_count + 1) * sizeof(*build->decals));
	if (!grown)
		return NONE;
	build->decals = grown;
	d = &build->decals[build->decal_count];
	memset(d, 0, sizeof(*d));
	d->h2_tag = which == 0 ? tag : NONE;
	d->bitmap = sh->images[0];
	d->effect = TRUE;
	d->extent = extent > 0.0f ? extent : (float)build->bitmaps[d->bitmap].width;
	d->chain = NONE;
	/* (the system's flags (offset 0), bit 0 random rotation - before, it read the decal's own flags at 4, which
	have no named bits. This engine's bit 3: no random rotation) */
	flags = h3_cache_read32(cache, t->address + 0);
	d->flags = (unsigned short)(flags & 1 ? 0 : 1U << 3);
	d->type = 3;
	if (!strcmp(blend_name, "double_multiply"))
		layer = 2;
	else if (!strcmp(blend_name, "multiply"))
		layer = 3;
	else if (!strcmp(blend_name, "maximum"))
		layer = 4;
	else if (!strcmp(blend_name, "additive") || !strcmp(blend_name, "add_src_times_srcalpha"))
		layer = 5;
	/* (alpha_blend, pre_multiplied_alpha and the rest: lit alpha blend, 1) */
	/* (HALO_H3_FX1_DECAL_LAYER=n: every one that layer - tests) */
	if (getenv("HALO_H3_FX1_DECAL_LAYER"))
		layer = (short)atoi(getenv("HALO_H3_FX1_DECAL_LAYER"));
	d->layer = layer;
	d->overlap_limit = (short)h3_cache_read32(cache, t->address + 4);
	d->overlap_scale = h3_cache_readf(cache, t->address + 8);
	d->radius[0] = h3_cache_readf(cache, entry + 0x48);
	d->radius[1] = h3_cache_readf(cache, entry + 0x4C);
	if (!(d->radius[0] > 0.0f) || d->radius[0] > 50.0f)
		d->radius[0] = d->radius[1] > 0.0f && d->radius[1] < 50.0f ? d->radius[1] : 0.05f;
	if (!(d->radius[1] >= d->radius[0]) || d->radius[1] > 50.0f)
		d->radius[1] = d->radius[0];
	for (c = 0; c < 3; c++)
		d->color[0][c] = d->color[1][c] = 1.0f;
	/* (its tinting - any but none -: its colour its tint colour times its intensity, a scorch's or a plasma ring's
	own hue - the plasma grenade's blue ring drew white. HALO_H3_FX_DECAL_TINT=0: white, as before) */
	{
		char const *tinting = "";
		float tint[4], intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		if (h3fx_rm_option(rm, "tinting", &tinting) > 0 && h3fx_knob("HALO_H3_FX_DECAL_TINT") && h3fx_rm_value(rm, "tint_color", tint))
		{
			h3fx_rm_value(rm, "intensity", intensity);
			for (c = 0; c < 3; c++)
				d->color[0][c] = d->color[1][c] = h2fx_clamp01(tint[c] * (intensity[0] > 0.0f ? intensity[0] : 1.0f));
		}
		if (h3fx.debug || getenv("HALO_H3_FX1_LOG"))
			platform_log("h3 fx1: decal %s [%ld]: tinting '%s', colour %.2f %.2f %.2f", h3_cache_tag_name(cache, tag), which, tinting,
				d->color[0][0], d->color[0][1], d->color[0][2]);
	}
	/* (HALO_H3_FX1_DECAL_SCALE=x: every one x as wide - tests) */
	if (getenv("HALO_H3_FX1_DECAL_SCALE") && atof(getenv("HALO_H3_FX1_DECAL_SCALE")) > 0.0)
	{
		d->radius[0] *= (float)atof(getenv("HALO_H3_FX1_DECAL_SCALE"));
		d->radius[1] *= (float)atof(getenv("HALO_H3_FX1_DECAL_SCALE"));
	}
	d->decay[0] = h3_cache_readf(cache, entry + 0x50);
	d->decay[1] = h3_cache_readf(cache, entry + 0x54);
	d->lifetime[0] = h3_cache_readf(cache, entry + 0x58);
	d->lifetime[1] = h3_cache_readf(cache, entry + 0x5C);
	if (!(d->lifetime[0] >= 0.0f) || d->lifetime[0] > 3600.0f)
		d->lifetime[0] = 0.0f;
	if (!(d->lifetime[1] >= d->lifetime[0]) || d->lifetime[1] > 3600.0f)
		d->lifetime[1] = d->lifetime[0];
	/* (its fade within its life: this engine's decay is the end of its lifetime) */
	for (c = 0; c < 2; c++)
	{
		if (!(d->decay[c] >= 0.0f) || d->decay[c] > d->lifetime[0])
			d->decay[c] = d->lifetime[0];
	}
	if (getenv("HALO_H3_FX1_LOG") || h3fx.debug)
		platform_log("h3 fx1: decal %ld %s [%ld]: layer %d radius %.3f..%.3f life %.1f..%.1f s decay %.1f..%.1f s overlap %d x %.2f extent %.0f "
			"(%ld sprites) random rotation %d", build->decal_count, h3_cache_tag_name(cache, tag), which, (int)d->layer, d->radius[0], d->radius[1],
			d->lifetime[0], d->lifetime[1], d->decay[0], d->decay[1], (int)d->overlap_limit, d->overlap_scale, d->extent, sh->sprite_count,
			(int)(flags & 1));
	h2fx.effect_decal_count++;
	return (short)build->decal_count++;
}

/* a Halo 3 decal system (decs, the Assembly Halo3MCC plugin's layout: flags 0 (bit 0 random rotation), maximum
overlapping 4, its threshold 8, its decals 0x14 - 0x74 each: name sid 0, a render method at 8 (definition, options
0x10, parameters 0x1C, postprocess 0x28), radius 0x48, decay time 0x50, lifespan 0x58 -, its largest radius 0x20)
made this engine's decals (build->decals', NONE): its first decal - a bullet hole, a scorch  - and
every other one chained after it (this engine's "next decal in chain": decals.c places the whole
chain, as the Halo 2 levels' chained decals) - a scorch and its ring. Each of its base map (looked up in its palette
when palettized), its blend mode's layer (alpha blend lit, double multiply, multiply, maximum, add), Halo 3's radius
(the base map's largest sprite across: radius either side), lifespan (removed then) and decay (its fade before
that), its overlap rule; random rotation as the system's flag says. HALO_H3_FX1_DECALS=0: none made */
H2_ALIGN static short h3fx1_decal_for(struct build *build, long tag)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	long count, n, k;
	unsigned long decals;
	short first, last, made;

	if (tag == NONE)
		return NONE;
	for (n = 0; n < build->decal_count; n++)
	{
		if (build->decals[n].h2_tag == tag && build->decals[n].effect)
			return (short)n;
	}
	if (build->decal_count >= 1024 || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'decs' || !t.address ||
		!h3_cache_block(cache, t.address + 0x14, 0x74, &count, &decals) || count < 1)
	{
		return NONE;
	}
	first = h3fx1_decal_one(build, tag, &t, decals, 0, count);
	if (first == NONE)
		return NONE;
	/* (HALO_H3_FX1_DECAL_CHAIN=0: the first alone, as before) */
	last = first;
	for (k = 1; k < count && k < 8 && h3fx1_on("HALO_H3_FX1_DECAL_CHAIN"); k++)
	{
		made = h3fx1_decal_one(build, tag, &t, decals + 0x74 * (unsigned long)k, k, count);
		if (made == NONE)
			continue;
		build->decals[last].chain = made;
		last = made;
	}
	return first;
}

/* an event's decal system parts made the effect's decal parts (as h3fx_light_parts' lights); how many */
H2_ALIGN static long h3fx1_decal_parts(struct build *build, struct h2fx_effect *e, short event, unsigned long parts, long count,
	short const *location_map, long location_count)
{
	struct h3_cache *cache = h3fx.cache;
	long k, made = 0;

	if (!h3fx1_on("HALO_H3_FX1_DECALS") || h3fx_contrails_ribbons)
		return 0;
	for (k = 0; k < count; k++)
	{
		unsigned long q = parts + H3FXT_PART_SIZE * (unsigned long)k;
		struct h2fx_part *o;
		short index, location;

		if (h3_cache_read32(cache, q + 0xC) != 'decs')
			continue;
		/* (one refused by the sheet table counted in h3fx1_decals_refused - its effect keeps the stand-in's decal) */
		index = h3fx1_decal_for(build, h3_cache_reference(cache, q + 0x10));
		if (index == NONE || !h2fx_room((void **)&h2fx.parts, &h2fx.part_capacity, h2fx.part_count, 32, 2048, sizeof(*h2fx.parts)))
			continue;
		o = &h2fx.parts[h2fx.part_count++];
		memset(o, 0, sizeof(*o));
		o->event = event;
		location = h3_cache_read16(cache, q + 4);
		o->location = location >= 0 && location < location_count && location < H2FX_MAXIMUM_LOCATIONS ? location_map[location] : location_map[0];
		o->group = 'deca';
		o->index = index;
		o->environment = h3_cache_read16(cache, q);
		o->disposition = h3_cache_read16(cache, q + 2);
		if (o->environment < 0 || o->environment > 3)
			o->environment = 0;
		if (o->disposition < 0 || o->disposition > 2)
			o->disposition = 0;
		o->flags = (unsigned short)(h3_cache_read16(cache, q + 8) & 7);
		o->radius_modifier[0] = h3_cache_readf(cache, q + 0x3C);
		o->radius_modifier[1] = h3_cache_readf(cache, q + 0x40);
		if (!(o->radius_modifier[0] > 0.0f) && !(o->radius_modifier[1] > 0.0f))
			o->radius_modifier[0] = o->radius_modifier[1] = 1.0f;
		/* (its velocity - this engine's decal is placed where that vector from its location meets a surface: with none
		no decal was made. Halo 3's part's bounds (0x20, 0x24: 0.5 on the bullet and explosion decals read) and cone
		(0x30); a part with none: a quarter of a unit - INFERRED, never seen on the impacts read) */
		o->velocity[0] = h3_cache_readf(cache, q + 0x20);
		o->velocity[1] = h3_cache_readf(cache, q + 0x24);
		o->cone = h3_cache_readf(cache, q + 0x30);
		if (!(o->velocity[1] > 0.0f) || o->velocity[1] > 100.0f)
			o->velocity[0] = o->velocity[1] = 0.25f;
		if (!(o->cone >= 0.0f) || o->cone > 3.2f)
			o->cone = 0.0f;
		if (getenv("HALO_H3_FX1_LOG"))
			platform_log("h3 fx1: %s event %d: decal %d at location %d '%s': create in %d/%d flags %x radius x%.2f..%.2f velocity %.3f..%.3f "
				"(H3 %.3f..%.3f) cone %.2f (part words %08lx %08lx %08lx)",
				e->name, (int)event, (int)index, (int)o->location, e->locations[o->location], (int)o->environment, (int)o->disposition,
				(unsigned)o->flags, o->radius_modifier[0], o->radius_modifier[1], o->velocity[0], o->velocity[1], h3_cache_readf(cache, q + 0x20),
				h3_cache_readf(cache, q + 0x24), o->cone, (unsigned long)h3_cache_read32(cache, q),
				(unsigned long)h3_cache_read32(cache, q + 4), (unsigned long)h3_cache_read32(cache, q + 8));
		e->part_count++;
		made++;
	}
	return made;
}

/* ---------- private code: beams, contrails, light volumes */

/* Halo 3's beam (beam), contrail (cntl) and light volume (ltvl) systems -
an effect event's parts - drawn as this engine's particles (it has no
beam, and its contrails and light volumes are an object's attachments,
not an effect's parts). Each tag a block of systems at 0 (Assembly's
Halo3/Halo3MCC beam.xml, cntl.xml, ltvl.xml; the same offsets in both),
each system its render method (definition, options 0x10, parameters 0x1C
after it - beam and light volume 4, contrail 0x130) and its properties
(0x20 each as an emitter's: input bytes, then the function's data):
- beam (0x208): length 0x68, profile thickness 0x118, colour 0x138,
  alpha 0x158, palette 0x198, intensity 0x1B8 - drawn as one long sprite
  (its base map along a strip of its sheet: h3fx_sheet_for's strip) parallel
  to its location's forward, from it out to its length (no collision: a
  beam is not cut where it hits; HALO_H3_FX_BEAM_LONGEST, 40, at most);
- contrail (0x26C): emission rate 0x24 (a second), profile lifespan 0x44,
  profile size 0x9C, colour 0x180, alpha 0x1A0, palette 0x200, intensity
  0x220 - its profiles as sprites left behind in the world over the event
  (a moving effect's a trail, a still one's a puff);
- light volume (0x17C): length 0x4C, profile thickness 0xCC, colour 0xEC,
  alpha 0x10C, intensity 0x12C - a few additive glow sprites along its
  length (a line emission), held on their location.
Its look: the render method's albedo (by its option's name: palettized,
an alpha map) and blend mode (by name, the particle's enum), its base map,
palette (at its palette property's middle) and alpha map, as a particle's.
HALO_H3_FX_BEAMS=0, HALO_H3_FX_CONTRAILS=0, HALO_H3_FX_VOLUMES=0: each
left out (counted) as before. */

enum
{
	H3FX_BEAM_SIZE = H3FXT_BEAM_SYSTEM_SIZE,
	H3FX_CONTRAIL_SIZE = 0x26C,
	H3FX_VOLUME_SIZE = 0x17C,
};

/* a system's blend mode (H3FX_BLEND_*) by its render method's option's name */
H2_ALIGN static short h3fx_system_blend(unsigned long rm)
{
	static char const *const blends[] = { "opaque", "additive", "multiply", "alpha_blend", "double_multiply", "maximum", "multiply_add",
		"add_src_times_dstalpha", "add_src_times_srcalpha", "inv_alpha_blend", "pre_multiplied_alpha" };
	char const *name;
	short value = h3fx_rm_option(rm, "blend_mode", &name), i;

	for (i = 0; i < (short)NUMBEROF(blends); i++)
	{
		if (!strcmp(name, blends[i]))
			return i;
	}
	return value >= 0 && value <= H3FX_BLEND_PRE_MULTIPLIED_ALPHA ? value : H3FX_BLEND_ADDITIVE;
}

/* a system's look: its sheet (h2fx.sheets'), NONE; its blend mode (the
particle's enum) in *blend */
H2_ALIGN static short h3fx_system_sheet(struct build *build, unsigned long rm, unsigned long palette_property, float strip, short *blend)
{
	char const *albedo_name, *blend_name;
	short albedo_value = h3fx_rm_option(rm, "albedo", &albedo_name), blend_value = h3fx_rm_option(rm, "blend_mode", &blend_name);
	long base = h3fx_rm_bitmap(rm, "base_map"), palette = h3fx_rm_bitmap(rm, "palette"), alpha = h3fx_rm_bitmap(rm, "alpha_map");
	boolean palettized = strstr(albedo_name, "palettized") != NULL && palette != NONE;
	boolean alpha_mapped = strstr(albedo_name, "alpha") != NULL && alpha != NONE;
	short albedo, mode;
	float palette_v = 0.5f, bounds[2];

	mode = h3fx_system_blend(rm);
	albedo = palettized ? (alpha_mapped ? H3FX_ALBEDO_PALETTIZED_SPRITE_ALPHA : H3FX_ALBEDO_PALETTIZED) :
		alpha_mapped ? H3FX_ALBEDO_DIFFUSE_SPRITE_ALPHA : H3FX_ALBEDO_DIFFUSE;
	if (palettized && palette_property)
	{
		struct h2fx_function f;

		h3fx_property_read(palette_property, &f);
		if (f.present && f.input == 0)
			palette_v = h2fx_clamp01(h2fx_scalar(&f, 0.5f, 0.5f, 0.5f));
		else if (f.present)
		{
			h2fx_bounds(&f, 0.5f, bounds);
			palette_v = h2fx_clamp01(0.5f * (bounds[0] + bounds[1]));
		}
	}
	*blend = mode;
	if (h3fx.debug)
		platform_log("h3 effects: system look: definition %s albedo %d '%s' blend %d '%s' base %s palette %s alpha %s strip %.3f",
			h3_cache_reference(h3fx.cache, rm) != NONE ? h3_cache_tag_name(h3fx.cache, h3_cache_reference(h3fx.cache, rm)) : "none",
			(int)albedo_value, albedo_name, (int)blend_value, blend_name, base != NONE ? h3_cache_tag_name(h3fx.cache, base) : "none",
			palette != NONE ? h3_cache_tag_name(h3fx.cache, palette) : "none", alpha != NONE ? h3_cache_tag_name(h3fx.cache, alpha) : "none", strip);
	if (base == NONE && h3fx.debug)
	{
		long count, k;
		unsigned long parameters;

		if (h3_cache_block(h3fx.cache, rm + 0x1C, H3FXT_PRT3_PARAMETER_SIZE, &count, &parameters))
			for (k = 0; k < count; k++)
				platform_log("h3 effects: system look: parameter %s type %d %s", h3_cache_string(h3fx.cache, h3_cache_read32(h3fx.cache,
					parameters + H3FXT_PRT3_PARAMETER_SIZE * (unsigned long)k)), (int)h3_cache_read32(h3fx.cache, parameters +
					H3FXT_PRT3_PARAMETER_SIZE * (unsigned long)k + 4), h3_cache_reference(h3fx.cache, parameters + H3FXT_PRT3_PARAMETER_SIZE *
					(unsigned long)k + 8) != NONE ? h3_cache_tag_name(h3fx.cache, h3_cache_reference(h3fx.cache, parameters +
					H3FXT_PRT3_PARAMETER_SIZE * (unsigned long)k + 8)) : "-");
		else
			platform_log("h3 effects: system look: no parameters block");
	}
	if (base == NONE)
		return NONE;
	return h3fx_sheet_for(build, base, palette, alpha, albedo, mode, palette_v, strip);
}

/* a property's largest value (none if it has no function) */
H2_ALIGN static float h3fx_property_most(unsigned long address, float none)
{
	struct h2fx_function f;
	float bounds[2];

	h3fx_property_read(address, &f);
	if (!f.present)
		return none;
	h2fx_bounds(&f, none, bounds);
	if (f.input == 0)
	{
		/* (of a profile's age: its peak over it) */
		long s;

		for (s = 0; s <= 8; s++)
		{
			float v = h2fx_scalar(&f, (float)s / 8.0f, 0.5f, none);

			if (v > bounds[1])
				bounds[1] = v;
		}
	}
	return bounds[1];
}

/* a system's colour (its colour property's middle times its intensity's
peak; white) and alpha (its alpha's peak, 1) */
/* (light: not NULL, the colour's light made as a particle's - the next sheet's gain set, its layers in it; blend the
system's framebuffer blend) */
H2_ALIGN static void h3fx_system_colour(unsigned long color, unsigned long intensity, unsigned long alpha, float rgb[3], float *a, short blend,
	struct h3fx_light *light)
{
	struct h2fx_function f;
	float in = intensity ? h3fx_property_most(intensity, 1.0f) : 1.0f;
	long i;

	h3fx_property_read(color, &f);
	if (f.present && h2fx_function_is_color(&f))
		h2fx_rgb(&f, 0.5f, 0.5f, rgb);
	else
		rgb[0] = rgb[1] = rgb[2] = 1.0f;
	if (!(in > 0.0f) || in > 100.0f)
		in = 1.0f;
	*a = alpha ? h2fx_clamp01(h3fx_property_most(alpha, 1.0f)) : 1.0f;
	if (!(*a > 0.0f))
		*a = 1.0f;
	if (light && h3fx_light_on())
	{
		float most[3];

		for (i = 0; i < 3; i++)
			most[i] = rgb[i] * in * (blend == 3 ? *a : 1.0f);
		if (blend == 3)
			*a = 1.0f;
		h3fx_light_make(most, blend, TRUE, light);
		h3fx_sheet_gain_set(light->gain, TRUE);
		for (i = 0; i < 3; i++)
			rgb[i] = h2fx_clamp01(light->times[i]);
		return;
	}
	if (light)
		light->layers = 1;
	for (i = 0; i < 3; i++)
		rgb[i] = h2fx_clamp01(rgb[i] * in);
}

/* a beam's light over its life: its colour, intensity and alpha at each of a style's samples, the most of it in *light (the
next sheet's gain set, as h3fx_system_colour), the samples each a share of that most */
H2_ALIGN static void h3fx_beam_light(unsigned long beam, struct h3fx_light *light, float shares[H2_PARTICLE_STYLE_SAMPLES][3])
{
	struct h2fx_function color, intensity, alpha;
	float most[3] = { 0.0f, 0.0f, 0.0f };
	long s, i;

	h3fx_property_read(beam + 0x138, &color);
	h3fx_property_read(beam + 0x1B8, &intensity);
	h3fx_property_read(beam + 0x158, &alpha);
	for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
	{
		float t = (float)s / (float)(H2_PARTICLE_STYLE_SAMPLES - 1);
		float in = h2fx_scalar(&intensity, t, 0.5f, 1.0f) * h2fx_clamp01(h2fx_scalar(&alpha, t, 0.5f, 1.0f));

		h2fx_rgb(&color, t, 0.5f, shares[s]);
		for (i = 0; i < 3; i++)
		{
			shares[s][i] = shares[s][i] * in > 0.0f ? shares[s][i] * in : 0.0f;
			if (shares[s][i] > most[i])
				most[i] = shares[s][i];
		}
	}
	h3fx_light_make(most, 3, TRUE, light);
	h3fx_sheet_gain_set(light->gain, TRUE);
	for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
		for (i = 0; i < 3; i++)
			shares[s][i] = most[i] > 0.0f ? h2fx_clamp01(h3fx_light_share(shares[s][i] / most[i], 3)) : 0.0f;
}

/* a light volume's profiles, count of them evenly along it: each one's thickness, and its light - its colour, intensity and
alpha there - as a share of the most of it, which goes in *light (the next sheet's gain set, as h3fx_system_colour) */
H2_ALIGN static void h3fx_volume_profiles(unsigned long volume, struct h3fx_light *light, long count, float thickness[], float shares[][3])
{
	struct h2fx_function thick, color, intensity, alpha;
	float most[3] = { 0.0f, 0.0f, 0.0f };
	long k, i;

	h3fx_property_read(volume + 0xCC, &thick);
	h3fx_property_read(volume + 0xEC, &color);
	h3fx_property_read(volume + 0x10C, &alpha);
	h3fx_property_read(volume + 0x12C, &intensity);
	for (k = 0; k < count; k++)
	{
		float t = ((float)k + 0.5f) / (float)count;
		float in = h2fx_scalar(&intensity, intensity.input == 0 ? t : 0.5f, 0.5f, 1.0f) *
			h2fx_clamp01(h2fx_scalar(&alpha, alpha.input == 0 ? t : 0.5f, 0.5f, 1.0f));

		thickness[k] = h2fx_scalar(&thick, thick.input == 0 ? t : 0.5f, 0.5f, 0.0f);
		if (color.present && h2fx_function_is_color(&color))
			h2fx_rgb(&color, color.input == 0 ? t : 0.5f, 0.5f, shares[k]);
		else
			shares[k][0] = shares[k][1] = shares[k][2] = 1.0f;
		for (i = 0; i < 3; i++)
		{
			shares[k][i] = shares[k][i] * in > 0.0f ? shares[k][i] * in : 0.0f;
			if (shares[k][i] > most[i])
				most[i] = shares[k][i];
		}
	}
	h3fx_light_make(most, 3, TRUE, light);
	h3fx_sheet_gain_set(light->gain, TRUE);
	for (k = 0; k < count; k++)
		for (i = 0; i < 3; i++)
			shares[k][i] = most[i] > 0.0f ? h2fx_clamp01(h3fx_light_share(shares[k][i] / most[i], 3)) : 0.0f;
}

/* a new emitter of a system part (h2fx.emitters', its fields as a still
self-illuminated sprite's of one count), NULL */
/* (h3fx_system_parts': the event's systems are a one-tick loop's, each tick's sprites replacing the last tick's) */
static boolean h3fx_system_one_generation;

H2_ALIGN static struct h2fx_emitter *h3fx_system_emitter(short event, long tag, short sheet, short blend, unsigned long part, short location,
	float life, float rgb[3], float alpha, float fade_end, struct h3fx_light const *light)
{
	struct h3_cache *cache = h3fx.cache;
	struct h2fx_emitter *m;
	long s, i;

	if (!h2fx_room((void **)&h2fx.emitters, &h2fx.emitter_capacity, h2fx.emitter_count, 64, H2FX_MAXIMUM_EMITTERS, sizeof(*h2fx.emitters)))
		return NULL;
	m = &h2fx.emitters[h2fx.emitter_count];
	memset(m, 0, sizeof(*m));
	m->effect = (short)h2fx.effect_count;
	m->event = event;
	m->prt3 = tag;
	m->mesh = NONE;
	m->plasma_sheet = NONE;
	m->death_h2 = m->collision_h2 = m->death_target = m->collision_target = NONE;
	m->child = NONE;
	snprintf(m->name, sizeof(m->name), "%s", tag_short_name(h3_cache_tag_name(cache, tag)));
	m->sheet = sheet;
	m->blend = h3fx_blend(blend);
	m->layers = h3fx_light_on() ? light->layers : 1;
	m->soft_add = h3fx_light_on() && m->blend == 3 && !h3fx_float_add;
	m->first_sequence = 0;
	m->sequence_count = 1;
	m->flags = 1UL << 9;
	if (getenv("HALO_H3_FX_LIFE") && atof(getenv("HALO_H3_FX_LIFE")) > 0.0)
		life *= (float)atof(getenv("HALO_H3_FX_LIFE"));
	m->life[0] = m->life[1] = life;
	m->one_generation = h3fx_system_one_generation;
	m->physics = _h2fx_physics_drift;
	m->count[0] = m->count[1] = 1;
	m->repeat = 1;
	m->location = location;
	m->environment = h3_cache_read16(cache, part);
	m->disposition = h3_cache_read16(cache, part + 2);
	/* (the part's camera mode, 0xB: only in first person 1, third 2 - a
	beam's 1p and 3p systems; this engine's entry's the same) */
	{
		unsigned char camera = 0;

		if (h3_cache_read(cache, part + 0xB, 1, &camera) && camera <= 3)
			m->camera_mode = camera;
	}
	if (m->environment < 0 || m->environment > 3)
		m->environment = 0;
	if (m->disposition < 0 || m->disposition > 2)
		m->disposition = 0;
	m->tint[0][0] = m->tint[1][0] = alpha;
	for (i = 0; i < 3; i++)
		m->tint[0][1 + i] = m->tint[1][1 + i] = 1.0f;
	m->style.flags = H2_PARTICLE_STYLE_SCALE | H2_PARTICLE_STYLE_ALPHA | H2_PARTICLE_STYLE_COLOR | H2_PARTICLE_STYLE_MOTION |
		(h3fx_light_on() ? H2_PARTICLE_STYLE_GROWS : 0);
	for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
	{
		float t = (float)s / (float)(H2_PARTICLE_STYLE_SAMPLES - 1);

		m->style.scale[s] = 1.0f;
		/* (full, then down to fade_end of it over its last part) */
		m->style.alpha[s] = t < 0.7f ? 1.0f : 1.0f - (1.0f - fade_end) * (t - 0.7f) / 0.3f;
		for (i = 0; i < 3; i++)
			m->style.color[s][i] = rgb[i];
	}
	return m;
}

/* a piece of a beam: marked, so that in first person too it is drawn in the
level's depth and ends at what it hits. HALO_H3_FX_BEAM_DEPTH=0: not, over
the level with the weapon in hand, as before */
H2_ALIGN static void h3fx_beam_piece(struct h2fx_emitter *m)
{
	if (h3fx_knob("HALO_H3_FX_BEAM_DEPTH"))
	{
		m->style.flags |= H2_PARTICLE_STYLE_BEAM;
		/* (how far along the beam its middle is, for h3_beam_first_person_aim) */
		m->style.drag = m->offset[0];
	}
}

/* an event's beam, contrail and light volume parts made emitters of the
effect being made (h2fx.effect_count's); those not made counted left out */
H2_ALIGN static void h3fx_system_parts(struct build *build, short event, unsigned long parts, long count, short const *location_map,
	long location_count, float event_duration)
{
	struct h3_cache *cache = h3fx.cache;
	float longest = getenv("HALO_H3_FX_BEAM_LONGEST") ? (float)atof(getenv("HALO_H3_FX_BEAM_LONGEST")) : 40.0f;
	/* (how long a beam's or light volume's sprites last: its event's
	duration; a moment - a tick and a half, an attached loop's every tick -
	when it has none) */
	struct h2fx_effect const *made_for = &h2fx.effects[h2fx.effect_count];
	/* (a loop of one tick makes them anew each: held longer, three lay over one another) */
	boolean each_tick = made_for->loop_start != NONE && event >= made_for->loop_start && h3fx_knob("HALO_H3_FX_STEADY");
	float held = event_duration > 0.034f && event_duration < h3fx_longest_event() ? event_duration : h3fx_contrails_ribbons ? 0.05f : each_tick ? 0.034f : 0.1f;
	/* (a one-tick loop's sprites are made by the game's ticks and aged by the frames drawn: at 0.034 s how many ticks'
	sprites lay over one another in a frame went with the frame rate - one at 30 and 60 frames a second, none or one at
	45, one or two at 20: a grav lift's shaft of light flickered, and two renderers at two frame rates drew it thin
	and wide. Now each tick's sprites replace the last tick's as they are made, and last long enough to be there in
	every frame until the next tick's are. HALO_H3_FX_ONE_GENERATION=0: as before) */
	boolean one_generation = each_tick && held == 0.034f && !h3fx_contrails_ribbons && h3fx_knob("HALO_H3_FX_ONE_GENERATION");
	long k;
	/* (an event with a first-person-only beam (its part's camera mode 1) and a
	third-person-only one - the laser's firing_1p, 0.2 wu thick, and firing_3p, 0.5 wu -: this engine has no "third
	person only" - its camera mode 2 places a part at the third-person model's markers in every view, so the first
	person view drew the 3p ribbon from beside the eye as well, the red quad over the right of the frame for the shot's
	0.45 s. The 3p beam left out and the 1p one made camera mode 3 (this engine's "both": the first-person weapon's
	markers for the one local player, the third-person model's for everyone else). HALO_H3_FX_BEAM_VIEW=0: both, as
	before) */
	boolean beam_view = FALSE;

	/* (off by default - this engine already hides a camera-mode-2 part in its owner's first-person view
	(dont_draw_first_person), and the A/B showed the 3p beam was not the overshoot; HALO_H3_FX_BEAM_VIEW=1: the 3p beam left out) */
	if (getenv("HALO_H3_FX_BEAM_VIEW") && atoi(getenv("HALO_H3_FX_BEAM_VIEW")))
	{
		for (k = 0; k < count; k++)
		{
			unsigned char camera = 0;
			unsigned long q = parts + H3FXT_PART_SIZE * (unsigned long)k;

			if (h3_cache_read32(cache, q + 0xC) == 'beam' && h3_cache_read(cache, q + 0xB, 1, &camera) && camera == 1)
				beam_view = TRUE;
		}
	}
	if (one_generation)
		held = 0.1f;
	h3fx_system_one_generation = one_generation;
	for (k = 0; k < count; k++)
	{
		unsigned long q = parts + H3FXT_PART_SIZE * (unsigned long)k, systems;
		unsigned long group = h3_cache_read32(cache, q + 0xC);
		long tag = h3_cache_reference(cache, q + 0x10), system_count, n, made = 0;
		short location = h3_cache_read16(cache, q + 4);
		struct h3_cache_tag t;
		long *left_out;

		unsigned char camera = 0;

		if (group == 'beam' && beam_view && h3_cache_read(cache, q + 0xB, 1, &camera) && camera == 2)
		{
			if (h3fx.debug)
				platform_log("h3 effects: beam %s: third person only beside a first-person one - left out (the 1p one drawn in both)",
					h3_cache_tag_name(cache, tag));
			continue;
		}
		if (group == 'beam')
			left_out = &h3fx.left_out_beams;
		else if (group == 'cntl' && h3fx_contrails_ribbons)
			continue;
		else if (group == 'cntl')
			left_out = &h3fx.left_out_contrails;
		else if (group == 'ltvl')
			left_out = &h3fx.left_out_volumes;
		else
			continue;
		location = location >= 0 && location < location_count && location < H2FX_MAXIMUM_LOCATIONS ? location_map[location] : location_map[0];
		if ((group == 'beam' && !h3fx_knob("HALO_H3_FX_BEAMS")) || (group == 'cntl' && !h3fx_knob("HALO_H3_FX_CONTRAILS")) ||
			(group == 'ltvl' && !h3fx_knob("HALO_H3_FX_VOLUMES")) || tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != group ||
			!h3_cache_block(cache, t.address, group == 'beam' ? H3FX_BEAM_SIZE : group == 'cntl' ? H3FX_CONTRAIL_SIZE : H3FX_VOLUME_SIZE,
			&system_count, &systems))
		{
			(*left_out)++;
			continue;
		}
		for (n = 0; n < system_count && n < 4; n++)
		{
			struct h2fx_emitter *m;
			struct h3fx_light light = { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }, 1 };
			float rgb[3], alpha;
			short sheet, blend;

			h3fx_sheet_gain_set(NULL, FALSE);

			if (group == 'beam')
			{
				unsigned long b = systems + H3FX_BEAM_SIZE * (unsigned long)n;
				float length = h3fx_property_most(b + 0x68, 0.0f), thickness = h3fx_property_most(b + 0x118, 0.0f), side;
				long pieces, piece;

				if (!(length > 0.01f))
					continue;
				if (length > longest)
					length = longest;
				if (!(thickness > 0.0f) || thickness > length)
					thickness = length * 0.02f;
				/* (over its life: as thick as its thickness then - the Spartan laser's from its thickest to a quarter of it -,
				drawn as three beams of its thicknesses at its start, its middle and its end, each fading into the next; its
				colour, intensity and alpha its samples'. Each one's strip twelve rows of the sheet, eight sprites at most: a
				few rows lost the red edge of the laser's white core. HALO_H3_FX_BEAM_LIFE=0: at its most throughout) */
				if (h3fx_light_on() && h3fx_blend(h3fx_system_blend(b + 4)) == 3 && h3fx_knob("HALO_H3_FX_BEAM_LIFE"))
				{
					static short const knots[3] = { 0, 3, H2_PARTICLE_STYLE_SAMPLES - 1 };
					struct h2fx_function thick;
					float shares[H2_PARTICLE_STYLE_SAMPLES][3], at[3], low, high;
					long slices, slice, drawn = 0;

					h3fx_property_read(b + 0x118, &thick);
					h3fx_beam_light(b, &light, shares);
					low = high = at[0] = h2fx_scalar(&thick, 0.0f, 0.5f, thickness);
					for (slice = 1; slice < 3; slice++)
					{
						at[slice] = h2fx_scalar(&thick, (float)knots[slice] / (float)(H2_PARTICLE_STYLE_SAMPLES - 1), 0.5f, thickness);
						low = at[slice] < low ? at[slice] : low;
						high = at[slice] > high ? at[slice] : high;
					}
					slices = high > 1.2f * low ? 3 : 1;
					if (slices == 1)
						at[0] = thickness;
					side = (float)(h3fx.sheet_side >= 32 ? h3fx.sheet_side : 32);
					for (slice = 0; slice < slices; slice++)
					{
						float wide = at[slice] > 0.02f * thickness ? at[slice] : 0.02f * thickness;

						pieces = (long)ceilf(12.0f / side * length / wide);
						pieces = pieces < 1 ? 1 : pieces > 8 ? 8 : pieces;
						h3fx_sheet_gain_set(light.gain, TRUE);
						sheet = h3fx_system_sheet(build, b + 4, b + 0x198, wide * (float)pieces / length > 1.0f ? 1.0f :
							wide * (float)pieces / length, &blend);
						if (sheet == NONE)
							continue;
						for (piece = 0; piece < pieces; piece++)
						{
							long s, i;

							m = h3fx_system_emitter(event, tag, sheet, blend, q, location, held, light.times, 1.0f, 1.0f, &light);
							if (!m)
								break;
							m->orientation = 1;
							m->offset[0] = ((float)piece + 0.5f) * length / (float)pieces;
							m->velocity[0] = m->velocity[1] = 0.001f;
							m->radius[0] = m->radius[1] = 0.5f * length / (float)pieces;
							m->attached = TRUE;
							h3fx_beam_piece(m);
							if (beam_view && m->camera_mode == 1)
								m->camera_mode = 3;
							for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
							{
								float weight = 1.0f;

								if (slices > 1)
								{
									if (s < knots[slice])
										weight = slice > 0 ? (float)(s - knots[slice - 1]) / (float)(knots[slice] - knots[slice - 1]) : 1.0f;
									else if (s > knots[slice])
										weight = slice < 2 ? (float)(knots[slice + 1] - s) / (float)(knots[slice + 1] - knots[slice]) : 1.0f;
									weight = h2fx_clamp01(weight);
								}
								for (i = 0; i < 3; i++)
									m->style.color[s][i] = h2fx_clamp01(light.times[i] * shares[s][i] * weight);
							}
							h2fx.emitter_count++;
							drawn++;
						}
						if (h3fx.debug)
							platform_log("h3 effects: beam %s system %ld: length %.2f thickness %.3f in %ld pieces, slice %ld of %ld, %ld layers, "
								"gain %.2f %.2f %.2f life %.2f sheet %d", h3_cache_tag_name(cache, tag), n, length, wide, pieces, slice, slices,
								light.layers, light.gain[0], light.gain[1], light.gain[2], held, (int)sheet);
					}
					h3fx_sheet_gain_set(NULL, FALSE);
					if (drawn > 0)
					{
						h3fx.beams_made++;
						made++;
					}
					continue;
				}
				/* (its sprites end to end: as many as keep each one's strip
				two rows of the sheet at least - a long thin beam's -, 8 at
				most) */
				side = (float)(h3fx.sheet_side >= 32 ? h3fx.sheet_side : 32);
				pieces = (long)ceilf(2.0f / side * length / thickness);
				pieces = pieces < 1 ? 1 : pieces > 8 ? 8 : pieces;
				/* (the first-person beam (camera mode 1 beside a 3p twin) starts at the
				first-person muzzle, a hand's breadth from the eye: at its tag's thickness its first metres filled the right of the
				frame with a red wedge. Its first near wu (HALO_H3_FX_BEAM_NEAR, 2) one piece at HALO_H3_FX_BEAM_NEAR_SCALE (0.15)
				of the thickness, the rest as tagged. INFERRED - retail's near-eye look of the 1p beam is not measured; in Halo 3 the
				shot frame warms by +7 red only) */
				unsigned char part_camera = 0;
				float near = getenv("HALO_H3_FX_BEAM_NEAR_THIN") && atoi(getenv("HALO_H3_FX_BEAM_NEAR_THIN")) && h3_cache_read(cache, q + 0xB, 1, &part_camera) && part_camera == 1 ?
					(getenv("HALO_H3_FX_BEAM_NEAR") ? (float)atof(getenv("HALO_H3_FX_BEAM_NEAR")) : 2.0f) : 0.0f;
				float near_scale = getenv("HALO_H3_FX_BEAM_NEAR_SCALE") ? (float)atof(getenv("HALO_H3_FX_BEAM_NEAR_SCALE")) : 0.15f;
				float rest;
				short near_sheet = NONE;

				if (!(near > 0.0f) || near > 0.5f * length)
					near = 0.0f;
				rest = length - near;
				h3fx_system_colour(b + 0x138, b + 0x1B8, b + 0x158, rgb, &alpha, h3fx_blend(h3fx_system_blend(b + 4)), &light);
				sheet = h3fx_system_sheet(build, b + 4, b + 0x198, thickness * (float)pieces / rest > 1.0f ? 1.0f :
					thickness * (float)pieces / rest, &blend);
				if (sheet == NONE)
					continue;
				if (near > 0.0f)
					near_sheet = h3fx_system_sheet(build, b + 4, b + 0x198, thickness * near_scale / near > 1.0f ? 1.0f :
						thickness * near_scale / near, &blend);
				h3fx_sheet_gain_set(NULL, FALSE);
				for (piece = near_sheet != NONE ? -1 : 0; piece < pieces; piece++)
				{
					m = h3fx_system_emitter(event, tag, piece < 0 ? near_sheet : sheet, blend, q, location, held, rgb, alpha, 0.3f, &light);
					if (!m)
						break;
					/* (each a sprite a piece of the beam long, its middle out
					along its location's forward, parallel to it) */
					m->orientation = 1;
					m->offset[0] = piece < 0 ? 0.5f * near : near + ((float)piece + 0.5f) * rest / (float)pieces;
					m->velocity[0] = m->velocity[1] = 0.001f;
					m->radius[0] = m->radius[1] = piece < 0 ? 0.5f * near : 0.5f * rest / (float)pieces;
					m->attached = TRUE;
					h3fx_beam_piece(m);
					if (beam_view && m->camera_mode == 1)
						m->camera_mode = 3;
					if (piece + 1 < pieces)
						h2fx.emitter_count++;
				}
				if (!m)
					continue;
				h3fx.beams_made++;
				if (h3fx.debug)
					platform_log("h3 effects: beam %s system %ld: length %.2f thickness %.3f in %ld pieces colour %.2f %.2f %.2f alpha %.2f life %.2f "
						"sheet %d camera %d", h3_cache_tag_name(cache, tag), n, length, thickness, pieces, rgb[0], rgb[1], rgb[2], alpha, m->life[0],
						(int)sheet, (int)m->camera_mode);
			}
			else if (group == 'cntl')
			{
				unsigned long c = systems + H3FX_CONTRAIL_SIZE * (unsigned long)n;
				float rate = h3fx_property_most(c + 0x24, 0.0f), life = h3fx_property_most(c + 0x44, 0.0f);
				float size = h3fx_property_most(c + 0x9C, 0.0f), seconds = event_duration > 1.0f / 30.0f ? event_duration : 1.0f / 30.0f;
				float number = rate * seconds;

				if (!(size > 0.0f) || size > 40.0f || !(life > 0.0f))
					continue;
				if (life > 10.0f)
					life = 10.0f;
				h3fx_system_colour(c + 0x180, c + 0x220, c + 0x1A0, rgb, &alpha, h3fx_blend(h3fx_system_blend(c + 0x130)), &light);
				sheet = h3fx_system_sheet(build, c + 0x130, c + 0x200, 0.0f, &blend);
				if (sheet == NONE)
					continue;
				h3fx_sheet_gain_set(NULL, FALSE);
				m = h3fx_system_emitter(event, tag, sheet, blend, q, location, life, rgb, alpha, 0.0f, &light);
				if (!m)
					continue;
				/* (a contrail's profiles stay behind for their own life) */
				m->one_generation = FALSE;
				/* (its profiles left behind over the event, in the world) */
				if (!(number >= 1.0f))
					number = 1.0f;
				if (number > H2FX_ENTRY_COUNT)
					number = H2FX_ENTRY_COUNT;
				m->count[0] = m->count[1] = (short)(number + 0.5f);
				m->distribution = seconds > 0.05f ? 2 : 0;
				m->radius[0] = m->radius[1] = size * h2_particle_style_size_scale();
				m->spins = TRUE;
				m->attached = FALSE;
				h3fx.contrails_made++;
				if (h3fx.debug)
					platform_log("h3 effects: contrail %s system %ld: rate %.1f life %.2f size %.3f count %d colour %.2f %.2f %.2f alpha %.2f sheet %d",
						h3_cache_tag_name(cache, tag), n, rate, life, size, (int)m->count[1], rgb[0], rgb[1], rgb[2], alpha, (int)sheet);
			}
			else
			{
				unsigned long v = systems + H3FX_VOLUME_SIZE * (unsigned long)n;
				float length = h3fx_property_most(v + 0x4C, 0.0f), thickness = h3fx_property_most(v + 0xCC, 0.0f);
				long glows;

				if (!(thickness > 0.0f))
					thickness = length > 0.0f ? 0.25f * length : 0.0f;
				if (!(thickness > 0.0f) || thickness > 40.0f || length > 100.0f)
					continue;
				if (!(length > 0.0f))
					length = 0.0f;
				/* (its profiles in their places: a glow each a stretch of it, as thick and as bright as the volume is there - a bolt's
				bright head and its thin tail. They were up to six at random along it, each at its thickest and brightest.
				HALO_H3_FX_VOLUME_PROFILES=0: as before) */
				if (length > 0.0f && h3fx_light_on() && h3fx_blend(h3fx_system_blend(v + 4)) == 3 && h3fx_knob("HALO_H3_FX_VOLUME_PROFILES"))
				{
					enum { PROFILES = 8 };
					float thick[PROFILES], shares[PROFILES][3], fill = length / thickness, offset, spacing, thickest = 0.0f;
					struct h2fx_function f;
					long profiles = (long)(2.0f * fill + 0.5f), p, s, i, drawn = 0;
					boolean strung;

					profiles = profiles < 3 ? 3 : profiles > PROFILES ? PROFILES : profiles;
					/* (closer than a thickness: the light of that many) */
					fill = fill < (float)profiles ? h3fx_light_share(fill / (float)profiles, 3) : 1.0f;
					h3fx_property_read(v + 0x6C, &f);
					offset = f.present ? h2fx_scalar(&f, 0.5f, 0.5f, 0.0f) : 0.0f;
					h3fx_volume_profiles(v, &light, profiles, thick, shares);
					for (p = 0; p < profiles; p++)
						thickest = thick[p] > thickest ? thick[p] : thickest;
					/* (a volume many times longer than it is thick - the spike grenade's fragments' streaks, 0.5 long and
					0.01 thick - has its profiles far further apart than their size: drawn as round glows they were a row of
					dots. Halo 3 draws a volume's profiles close enough to make one streak, so each stretch of it is drawn
					here as one strip along the volume, as a beam's piece is: as thick as its thickest profile and as bright
					as its brightest, its ends fading as the glow's do. HALO_H3_FX_VOLUME_STRIPS=0: round glows, as before) */
					spacing = length / (float)profiles;
					strung = thickest > 0.0f && spacing > 2.0f * thickest && h3fx_knob("HALO_H3_FX_VOLUME_STRIPS");
					sheet = h3fx_system_sheet(build, v + 4, 0, strung ? (thickest / length < 1.0f ? thickest / length : 1.0f) : 0.0f, &blend);
					h3fx_sheet_gain_set(NULL, FALSE);
					/* (strung: one strip the whole length, in its brightest profile's light) */
					if (strung)
					{
						for (p = 1; p < profiles; p++)
							for (i = 0; i < 3; i++)
								shares[0][i] = shares[p][i] > shares[0][i] ? shares[p][i] : shares[0][i];
						thick[0] = thickest;
					}
					for (p = 0; p < (strung ? 1 : profiles) && sheet != NONE; p++)
					{
						/* (a profile too dim to see is still made, drawn black - added, nothing: how bright it is follows the
						device's light (the frame pass, the bake exposure), and an emitter left out on one machine and not on
						another moved every tag after the sandbox's particles. HALO_H3_FX_SHEETS_SAME=0: left out, as before) */
						boolean dim = !(shares[p][0] + shares[p][1] + shares[p][2] > 0.03f);

						if (!(thick[p] > 0.0f) || (dim && !h3fx_knob("HALO_H3_FX_SHEETS_SAME")))
							continue;
						m = h3fx_system_emitter(event, tag, sheet, blend, q, location, held, light.times, 1.0f, 1.0f, &light);
						if (!m)
							break;
						m->radius[0] = m->radius[1] = thick[p];
						m->offset[0] = offset + ((float)p + 0.5f) * length / (float)profiles;
						m->spins = TRUE;
						m->attached = TRUE;
						if (strung)
						{
							/* (the whole of it, along its location's forward) */
							m->orientation = 1;
							m->velocity[0] = m->velocity[1] = 0.001f;
							m->radius[0] = m->radius[1] = 0.5f * length;
							m->offset[0] = offset + 0.5f * length;
							m->spins = FALSE;
						}
						for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
							for (i = 0; i < 3; i++)
								m->style.color[s][i] = dim ? 0.0f : h2fx_clamp01(light.times[i] * shares[p][i] * fill);
						h2fx.emitter_count++;
						drawn += !dim;
					}
					if (h3fx.debug)
						platform_log("h3 effects: light volume %s system %ld: length %.2f from %.2f thickness %.3f..%.3f, %ld of %ld profiles%s, %ld "
							"layers, fill %.2f, life %.2f", h3_cache_tag_name(cache, tag), n, length, offset, thick[0], thick[profiles - 1], drawn,
							profiles, strung ? " as strips" : "", light.layers, fill, held);
					if (drawn > 0)
					{
						h3fx.volumes_made++;
						made++;
					}
					continue;
				}
				h3fx_system_colour(v + 0xEC, v + 0x12C, v + 0x10C, rgb, &alpha, h3fx_blend(h3fx_system_blend(v + 4)), &light);
				sheet = h3fx_system_sheet(build, v + 4, 0, 0.0f, &blend);
				if (sheet == NONE)
					continue;
				h3fx_sheet_gain_set(NULL, FALSE);
				m = h3fx_system_emitter(event, tag, sheet, blend, q, location, held, rgb, alpha, 0.0f, &light);
				if (!m)
					continue;
				/* (glows a thickness apart along its length: a line
				emission about its middle) */
				glows = (long)(length / thickness + 0.5f);
				glows = glows < 1 ? 1 : glows > 6 ? 6 : glows;
				m->count[0] = m->count[1] = (short)glows;
				m->radius[0] = m->radius[1] = thickness;
				if (glows > 1)
				{
					m->shape = 9;
					m->emission_radius[0] = m->emission_radius[1] = 0.5f * length;
					m->offset[0] = 0.5f * length;
				}
				m->spins = TRUE;
				m->attached = TRUE;
				h3fx.volumes_made++;
				if (h3fx.debug)
					platform_log("h3 effects: light volume %s system %ld: length %.2f thickness %.3f glows %ld colour %.2f %.2f %.2f alpha %.2f sheet %d "
						"camera %d life %.2f location %d", h3_cache_tag_name(cache, tag), n, length, thickness, glows, rgb[0], rgb[1], rgb[2], alpha,
						(int)sheet, (int)m->camera_mode, m->life[0], (int)m->location);
			}
			h2fx.emitter_count++;
			made++;
		}
		if (!made)
			(*left_out)++;
	}
	h3fx_system_one_generation = FALSE;
}

H2_ALIGN static short h3fx_effect_for(struct build *build, long tag);

/* a contrail's profile over its life: its width and its colour (alpha, red, green, blue) at H3FX_PROFILE_SAMPLES ages, the
next sheet's gain set (as h3fx_system_colour) */
enum { H3FX_PROFILE_SAMPLES = 33 };

H2_ALIGN static float h3fx_profile_value(struct h2fx_function const *f, float t, float none)
{
	float v = h2fx_scalar(f, f->input == 0 ? t : 0.5f, 0.5f, none);

	return v > 0.0f ? v : 0.0f;
}

H2_ALIGN static void h3fx_contrail_profile(unsigned long system, float width[H3FX_PROFILE_SAMPLES], float color[H3FX_PROFILE_SAMPLES][4])
{
	struct h2fx_function size, alpha, tint, intensity;
	struct h3fx_light light;
	float rgb[3], a, most_alpha = 0.0f, most[3] = { 0.0f, 0.0f, 0.0f };
	short blend = h3fx_blend(h3fx_system_blend(system + 0x130));
	boolean added = blend == 3 && h3fx_light_on();
	long s, i;

	h3fx_property_read(system + 0x9C, &size);
	h3fx_property_read(system + 0x180, &tint);
	h3fx_property_read(system + 0x1A0, &alpha);
	h3fx_property_read(system + 0x220, &intensity);
	for (s = 0; s < H3FX_PROFILE_SAMPLES; s++)
	{
		float t = (float)s / (float)(H3FX_PROFILE_SAMPLES - 1);

		width[s] = h3fx_profile_value(&size, t, 0.0f);
		color[s][0] = h2fx_clamp01(h3fx_profile_value(&alpha, t, 1.0f));
		if (color[s][0] > most_alpha)
			most_alpha = color[s][0];
		if (added)
		{
			float in = h3fx_profile_value(&intensity, t, 1.0f) * color[s][0];

			h2fx_rgb(&tint, tint.input == 0 ? t : 0.5f, 0.5f, rgb);
			for (i = 0; i < 3; i++)
			{
				color[s][1 + i] = rgb[i] * in;
				if (color[s][1 + i] > most[i])
					most[i] = color[s][1 + i];
			}
		}
	}
	if (added)
	{
		h3fx_light_make(most, blend, TRUE, &light);
		h3fx_sheet_gain_set(light.gain, TRUE);
		for (s = 0; s < H3FX_PROFILE_SAMPLES; s++)
		{
			color[s][0] = 1.0f;
			for (i = 0; i < 3; i++)
				color[s][1 + i] = most[i] > 0.0f ? h2fx_clamp01(light.times[i] * h3fx_light_share(color[s][1 + i] / most[i], blend)) : 0.0f;
		}
		return;
	}
	h3fx_system_colour(system + 0x180, system + 0x220, system + 0x1A0, rgb, &a, blend, &light);
	for (s = 0; s < H3FX_PROFILE_SAMPLES; s++)
	{
		color[s][0] = most_alpha > 0.0f ? a * color[s][0] / most_alpha : 0.0f;
		for (i = 0; i < 3; i++)
			color[s][1 + i] = rgb[i];
	}
}

/* the ages (samples) a profile's point states stand at: its first, its last that shows, and those between a straight line
misses the most, none nearer another than apart samples; how many */
H2_ALIGN static long h3fx_profile_knots(float const width[H3FX_PROFILE_SAMPLES], float const color[H3FX_PROFILE_SAMPLES][4], long apart,
	long knots[], long most_knots)
{
	float value[H3FX_PROFILE_SAMPLES][2], most[2] = { 0.0f, 0.0f };
	long s, k, count = 2, end = 0;

	for (s = 0; s < H3FX_PROFILE_SAMPLES; s++)
	{
		float light = color[s][1] > color[s][2] ? color[s][1] : color[s][2];

		value[s][0] = width[s];
		value[s][1] = color[s][0] * (light > color[s][3] ? light : color[s][3]);
		for (k = 0; k < 2; k++)
			if (value[s][k] > most[k])
				most[k] = value[s][k];
	}
	for (s = 0; s < H3FX_PROFILE_SAMPLES; s++)
	{
		value[s][0] = most[0] > 0.0f ? value[s][0] / most[0] : 0.0f;
		value[s][1] = most[1] > 0.0f ? value[s][1] / most[1] : 0.0f;
		if (value[s][0] > 0.01f && value[s][1] > 0.01f)
			end = s;
	}
	end = end + 1 < H3FX_PROFILE_SAMPLES ? end + 1 : H3FX_PROFILE_SAMPLES - 1;
	knots[0] = 0, knots[1] = end;
	while (count < most_knots)
	{
		float worst = 0.04f;
		long at = NONE, after = 0;

		for (k = 0; k + 1 < count; k++)
		{
			long from = knots[k], to = knots[k + 1];

			for (s = from + apart; s <= to - apart; s++)
			{
				float x = (float)(s - from) / (float)(to - from);
				float w = fabsf(value[s][0] - (value[from][0] + (value[to][0] - value[from][0]) * x));
				float l = fabsf(value[s][1] - (value[from][1] + (value[to][1] - value[from][1]) * x));

				if (w > worst || l > worst)
					worst = w > l ? w : l, at = s, after = k + 1;
			}
		}
		if (at == NONE)
			break;
		for (k = count; k > after; k--)
			knots[k] = knots[k - 1];
		knots[after] = at;
		count++;
	}
	return count;
}

/* a Halo 3 contrail (cntl, its first system) made this engine's contrail
(h2fx.contrails', a ribbon a moving object leaves: a projectile's tracer),
NONE: its points made at its emission rate (at most 90 a second), viewer
facing (this engine's render type 4), its width, colour and alpha those of
its profile over its lifespan (h3fx_contrail_profile: up to eight point
states, a line between two); its look its render method's
(h3fx_system_sheet) */
H2_ALIGN static short h3fx_contrail_for(struct build *build, long tag)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	struct h2fx_contrail *c;
	long count, i;
	unsigned long systems;
	float rate, life, size, width[H3FX_PROFILE_SAMPLES], color[H3FX_PROFILE_SAMPLES][4];
	long knots[NUMBEROF(h2fx.contrails->states)], apart;
	short sheet, blend;

	for (i = 0; i < h2fx.contrail_count; i++)
	{
		if (h2fx.contrails[i].h2_tag == tag)
			return (short)i;
	}
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'cntl' ||
		!h3_cache_block(cache, t.address, H3FX_CONTRAIL_SIZE, &count, &systems) || count < 1)
		return NONE;
	rate = h3fx_property_most(systems + 0x24, 0.0f);
	life = h3fx_property_most(systems + 0x44, 0.0f);
	size = h3fx_property_most(systems + 0x9C, 0.0f);
	if (!(rate > 0.0f) || !(life > 0.0f) || !(size > 0.0f) || size > 20.0f)
		return NONE;
	h3fx_contrail_profile(systems, width, color);
	sheet = h3fx_system_sheet(build, systems + 0x130, systems + 0x200, 0.0f, &blend);
	h3fx_sheet_gain_set(NULL, FALSE);
	if (sheet == NONE ||
		!h2fx_room((void **)&h2fx.contrails, &h2fx.contrail_capacity, h2fx.contrail_count, 8, 32, sizeof(*h2fx.contrails)))
		return NONE;
	if (life > 10.0f)
		life = 10.0f;
	if (getenv("HALO_H3_FX_LIFE") && atof(getenv("HALO_H3_FX_LIFE")) > 0.0)
		life *= (float)atof(getenv("HALO_H3_FX_LIFE"));
	c = &h2fx.contrails[h2fx.contrail_count];
	memset(c, 0, sizeof(*c));
	c->h2_tag = tag;
	c->sheet = sheet;
	/* (this engine's contrail's first fields: flags 0, scale flags 2, point
	generation rate 4, point velocity 8, its cone 0x10, inherited velocity
	0x14, render type 0x18, texture repeats u/v 0x1C/0x20, animation
	0x24/0x28, animation rate 0x2C) */
	writef(c->fields + 4, rate > 90.0f ? 90.0f : rate);
	write16(c->fields + 0x18, 4);
	writef(c->fields + 0x1C, 1.0f);
	writef(c->fields + 0x20, 1.0f);
	c->first_sequence = 0;
	c->sequence_count = 1;
	c->blend = h3fx_blend(blend);
	c->fade = 0;
	/* (no state shorter than a tick: a point changes state at an update) */
	apart = (long)ceilf((float)(H3FX_PROFILE_SAMPLES - 1) * 0.034f / life);
	c->state_count = h3fx_profile_knots(width, color, apart < 1 ? 1 : apart, knots, NUMBEROF(knots));
	for (i = 0; i < c->state_count; i++)
	{
		struct h2fx_contrail_state *o = &c->states[i];
		long k, at = knots[i];

		o->duration[0] = o->duration[1] = 0.0f;
		o->transition[0] = o->transition[1] = i + 1 < c->state_count ?
			life * (float)(knots[i + 1] - at) / (float)(H3FX_PROFILE_SAMPLES - 1) : 0.0f;
		o->physics = _h2fx_physics_drift;
		o->width = width[at];
		for (k = 0; k < 2; k++)
			memcpy(o->color[k], color[at], sizeof(o->color[k]));
		if (h3fx.debug)
			platform_log("h3 effects: contrail %s state %ld: age %.3f of %.2f s width %.3f colour %.2f %.2f %.2f %.2f", h3_cache_tag_name(cache, tag),
				i, (float)at / (float)(H3FX_PROFILE_SAMPLES - 1), life, width[at], color[at][0], color[at][1], color[at][2], color[at][3]);
	}
	if (h3fx.debug)
		platform_log("h3 effects: contrail %s as a ribbon: rate %.1f life %.2f size %.3f states %ld blend %d sheet %d",
			h3_cache_tag_name(cache, tag), rate, life, size, c->state_count, (int)c->blend, (int)sheet);
	h3fx.contrails_made++;
	return (short)h2fx.contrail_count++;
}

/* a Halo 3 light made for an attachment: a copy of its own, on while attached (duration 0) - h2fx.lights',
NONE */
H2_ALIGN static short h3fx1_held_light(long tag)
{
	short light;

	h3fx1_light_held = TRUE;
	light = h3fx_light_for(tag, 0.0f);
	h3fx1_light_held = FALSE;
	if (light != NONE && h2fx_room((void **)&h2fx.lights, &h2fx.light_capacity, h2fx.light_count, 16, 256, sizeof(*h2fx.lights)))
	{
		struct h2fx_light copy = h2fx.lights[light];

		copy.h2_tag = -2 - h2fx.light_count;
		copy.duration = 0.0f;
		h2fx.lights[h2fx.light_count] = copy;
		light = (short)h2fx.light_count++;
	}
	return light;
}

/* set while a made Halo 3 weapon's projectile is made (h3fx_purposes,
h3fx1_weapon_purposes): its own lights and lens flares (ligh, lens attachments - the charged plasma bolt's 0.5 wu, the
rocket's, the flak bolt's) made; how many in h3fx1_projectile_lights_made */
static boolean h3fx1_projectile_lights_wanted;
static long h3fx1_projectile_lights_made;
static boolean h3fx1_projectile_glows;   /* (its attached effect has a light volume: a plasma bolt, a needle, a spike) */

/* whether a contrail runs now: one made with a window (h2fx_contrail_write) only between those seconds of its life. Asked as
it is made and at each update; the ticks they were made at are the program's own, so one from a loaded game starts anew */
boolean h3_contrail_on(long contrail_index, long const *window)
{
	extern long game_time_get(void);
	static struct { long contrail_index, born; } known[256];
	unsigned long at = (unsigned long)contrail_index & 0xFF;
	float from, to, age;
	long now;

	if (window[0] != H3_CONTRAIL_WINDOW_MARK)
		return TRUE;
	now = game_time_get();
	if (known[at].contrail_index != contrail_index || known[at].born > now)
		known[at].contrail_index = contrail_index, known[at].born = now;
	memcpy(&from, &window[1], 4);
	memcpy(&to, &window[2], 4);
	age = (float)(now - known[at].born) / (float)TICKS_PER_SECOND;
	return age >= from && (!(to > 0.0f) || age < to);
}

/* a Halo 3 projectile's attachments (obje's 0xBC: 0x20 each - type 0,
marker sid 0x10) on this engine's projectile named name: an attached
effect made (its particles, light volumes...) and its contrail parts this
engine's contrails at that marker; a contrail as it is. Its lights are
not: the stand-in's stay. The stand-in's own attached effects and contrails
are dropped where any is made (h2fx_attachments_write).
HALO_H3_FX_PROJECTILE_ATTACHMENTS=0: the stand-in's */
H2_ALIGN static void h3fx_projectile_attachments(struct build *build, unsigned long proj, char const *name)
{
	struct h3_cache *cache = h3fx.cache;
	long count, k;
	unsigned long attachments;

	if (!h3fx_knob("HALO_H3_FX_PROJECTILE_ATTACHMENTS") ||
		!h3_cache_block(cache, proj + 0xBC, 0x20, &count, &attachments))
		return;
	for (k = 0; k < count && k < 4; k++)
	{
		unsigned long a = attachments + 0x20 * (unsigned long)k;
		unsigned long group = h3_cache_read32(cache, a);
		long tag = h3_cache_reference(cache, a);
		char marker[32];

		snprintf(marker, sizeof(marker), "%s", h3_cache_string(cache, h3_cache_read32(cache, a + 0x10)));
		/* (its own lights and lens flares, on while it flies - HALO_H3_FX1_PROJECTILE_LIGHTS=0: none, as before) */
		if ((group == 'ligh' || group == 'lens') && h3fx1_projectile_lights_wanted && h3fx1_on("HALO_H3_FX1_PROJECTILE_LIGHTS"))
		{
			struct build *was = h3fx.build;
			short light;

			h3fx.build = build;
			light = group == 'ligh' ? h3fx1_held_light(tag) : h3fx_lens_light_for(tag, 0.0f);
			h3fx.build = was;
			platform_log("h3 fx1: %s: its own %s %s at '%s': %s", name, group == 'ligh' ? "light" : "lens flare", h3_cache_tag_name(cache, tag),
				marker, light != NONE ? "made" : "left out");
			if (light != NONE)
			{
				h2fx_attachment_add(build, NONE, name, 'proj', NONE, NONE, light, NONE, marker, "");
				h3fx1_projectile_lights_made++;
			}
		}
		else if (group == 'cntl')
		{
			short contrail = h3fx_contrail_for(build, tag);

			if (contrail != NONE)
				h2fx_attachment_add(build, NONE, name, 'proj', NONE, contrail, NONE, NONE, marker, "");
		}
		else if (group == 'effe')
		{
			struct h3_cache_tag t;
			long event_count, e, part_count, j;
			unsigned long events, parts;
			short effect;

			/* (whether it glows - a light volume part in its effect) */
			if (h3fx1_projectile_lights_wanted && h3_cache_tag_get(cache, tag, &t) &&
				h3_cache_block(cache, t.address + H3FXT_EFFE_EVENTS, H3FXT_EVENT_SIZE, &event_count, &events))
			{
				for (e = 0; e < event_count; e++)
				{
					if (!h3_cache_block(cache, events + H3FXT_EVENT_SIZE * (unsigned long)e + H3FXT_EVENT_PARTS, H3FXT_PART_SIZE, &part_count, &parts))
						continue;
					for (j = 0; j < part_count; j++)
						if (h3_cache_read32(cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0xC) == 'ltvl')
							h3fx1_projectile_glows = TRUE;
				}
			}
			/* (its contrails: ribbons at the attachment's marker) */
			if (h3_cache_tag_get(cache, tag, &t) && h3_cache_block(cache, t.address + H3FXT_EFFE_EVENTS, H3FXT_EVENT_SIZE, &event_count, &events) &&
				h3fx_knob("HALO_H3_FX_CONTRAILS"))
			{
				short loop = h3_cache_read16(cache, t.address + H3FXT_EFFE_LOOP_START);
				float at = 0.0f;

				for (e = 0; e < event_count; e++)
				{
					unsigned long event = events + H3FXT_EVENT_SIZE * (unsigned long)e;
					float from = at + h3_cache_readf(cache, event + H3FXT_EVENT_DELAY), to = from + h3_cache_readf(cache, event + H3FXT_EVENT_DELAY + 8);

					/* (the events one after another: the fuel rod's wide trail a third of a second out, its thin one until then;
					an effect's of flag bit 1 beside one another) */
					if (!(h3_cache_read32(cache, t.address + H3FXT_EFFE_FLAGS) & 2) || !h3fx_knob("HALO_H3_FX_BESIDE"))
						at = to;
					if (!h3_cache_block(cache, events + H3FXT_EVENT_SIZE * (unsigned long)e + H3FXT_EVENT_PARTS, H3FXT_PART_SIZE, &part_count, &parts))
						continue;
					for (j = 0; j < part_count; j++)
					{
						long known = h2fx.contrail_count;
						short contrail;

						if (h3_cache_read32(cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0xC) != 'cntl')
							continue;
						contrail = h3fx_contrail_for(build, h3_cache_reference(cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0x10));
						if (contrail != NONE && contrail >= known && h3fx_knob("HALO_H3_FX_CONTRAIL_WINDOWS"))
						{
							h2fx.contrails[contrail].window[0] = from;
							h2fx.contrails[contrail].window[1] = e + 1 < event_count && !(loop >= 0 && e >= loop) ? to : 0.0f;
							if (h3fx.debug)
								platform_log("h3 effects: %s: contrail of event %ld from %.2f to %.2f s", name, e, from, h2fx.contrails[contrail].window[1]);
						}
						if (contrail != NONE)
							h2fx_attachment_add(build, NONE, name, 'proj', NONE, contrail, NONE, NONE, marker, "");
						else
							h3fx.left_out_contrails++;
					}
				}
			}
			h3fx_contrails_ribbons = TRUE;
			h3fx_scale_b_flies = h3_cache_read32(cache, a + 0x1C) != 0 && h3fx_knob("HALO_H3_FX_SCALE_B_FLIGHT");
			effect = h3fx_effect_for(build, tag);
			h3fx_scale_b_flies = FALSE;
			h3fx_contrails_ribbons = FALSE;
			/* (held on the projectile while it flies: looped from its first
			event when Halo 3's has no loop of its own) */
			if (effect != NONE && h2fx.effects[effect].loop_start == NONE)
				h2fx.effects[effect].loop_start = 0;
			/* (and its looped events a tick long at least: a loop of no
			length) */
			if (effect != NONE)
			{
				struct h2fx_effect *made = &h2fx.effects[effect];
				long n;

				for (n = made->loop_start; n < made->event_count; n++)
				{
					if (made->events[n].duration[1] < 1.0f / 30.0f)
						made->events[n].duration[0] = made->events[n].duration[1] = 1.0f / 30.0f;
				}
			}
			if (effect != NONE)
				h2fx_attachment_add(build, NONE, name, 'proj', effect, NONE, NONE, NONE, marker, "");
			if (h3fx.debug)
				platform_log("h3 effects: %s: attached effect %s at '%s': %s", name, h3_cache_tag_name(cache, tag), marker,
					effect != NONE ? "made" : "none of it drawn");
		}
	}
}

/* ---------- private code: effects */

/* an event's screen effects (sefc: 0x84 a layer - its greatest distance 8, that's function 0xC, its lifetime 0x20, that's
function 0x24, the function of the angle from the way its place faces 0x38, exposure 0x4C (stops), desaturation 0x5C,
gamma enhance 0x64 and reduce 0x68, filter 0x6C, floor 0x78) in h3_frame.c's table. (Its contrast, 0x60, is not made) */
H2_ALIGN static void h3fx_screen_effect_parts(struct h2fx_event *o, unsigned long parts, long part_count, short const *location_map, long location_count)
{
	struct h3_cache *cache = h3fx.cache;
	long j, k, n, layers;

	for (j = 0; j < part_count; j++)
	{
		unsigned long part = parts + H3FXT_PART_SIZE * (unsigned long)j, layer;
		long tag, location = h3_cache_read16(cache, part + H3FXT_PART_LOCATION);
		struct h3_cache_tag t;

		if (h3_cache_read32(cache, part + 0xC) != 'sefc' || (tag = h3_cache_reference(cache, part + 0x10)) == NONE ||
			!h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'sefc' || !h3_cache_block(cache, t.address, 0x84, &layers, &layer))
			continue;
		for (k = 0; k < layers; k++, layer += 0x84)
		{
			struct h3_screen_effect e;
			struct h3fxt_function by_distance, by_age, by_angle;
			int index;

			memset(&e, 0, sizeof(e));
			e.tag = tag;
			e.layer = k;
			e.distance = h3_cache_readf(cache, layer + 8);
			e.lifetime = h3_cache_readf(cache, layer + 0x20);
			h3fxt_function_read(cache, layer + 0xC - 4, &by_distance);
			h3fxt_function_read(cache, layer + 0x24 - 4, &by_age);
			h3fxt_function_read(cache, layer + 0x38 - 4, &by_angle);
			by_distance.input = by_distance.range = by_age.input = by_age.range = by_angle.input = by_angle.range = 0;
			for (n = 0; n < H3_SCREEN_EFFECT_SAMPLES; n++)
			{
				float x = (float)n / (float)(H3_SCREEN_EFFECT_SAMPLES - 1);

				e.by_distance[n] = by_distance.present ? h3fxt_value(&by_distance, &x, 1, 0, 0) : 1.0f;
				e.by_age[n] = by_age.present ? h3fxt_value(&by_age, &x, 1, 0, 0) : 1.0f;
				e.by_angle[n] = by_angle.present ? h3fxt_value(&by_angle, &x, 1, 0, 0) : 1.0f;
			}
			e.exposure = h3_cache_readf(cache, layer + 0x4C);
			e.desaturation = h3_cache_readf(cache, layer + 0x5C);
			e.gamma_enhance = h3_cache_readf(cache, layer + 0x64);
			e.gamma_reduce = h3_cache_readf(cache, layer + 0x68);
			for (n = 0; n < 3; n++)
			{
				e.filter[n] = h3_cache_readf(cache, layer + 0x6C + 4 * (unsigned long)n);
				e.floor[n] = h3_cache_readf(cache, layer + 0x78 + 4 * (unsigned long)n);
			}
			index = h3_screen_effect_add(&e);
			if (index < 0)
				continue;
			/* (one run of the table an event: a second one of another place in it is left out) */
			if (o->screen_effect_count == 0)
			{
				o->screen_effect = (short)index;
				o->screen_effect_location = location >= 0 && location < location_count && location < H2FX_MAXIMUM_LOCATIONS ? location_map[location] : location_map[0];
			}
			if (index == o->screen_effect + o->screen_effect_count)
				o->screen_effect_count++;
			if (h3fx.debug)
				platform_log("h3 effects: screen effect %d: %s layer %ld: %.2f wu, %.2f s, %.2f stops, gamma +%.2f -%.2f, filter %.3f %.3f %.3f", index,
					h3_cache_tag_name(cache, tag), k, e.distance, e.lifetime, e.exposure, e.gamma_enhance, e.gamma_reduce, e.filter[0], e.filter[1], e.filter[2]);
			if (h3fx.debug)
			{
				char line[3][400];
				int w[3] = { 0, 0, 0 };

				for (n = 0; n < H3_SCREEN_EFFECT_SAMPLES; n += 2)
				{
					w[0] += snprintf(line[0] + w[0], sizeof(line[0]) - (size_t)w[0], " %.2f", e.by_age[n]);
					w[1] += snprintf(line[1] + w[1], sizeof(line[1]) - (size_t)w[1], " %.2f", e.by_distance[n]);
					w[2] += snprintf(line[2] + w[2], sizeof(line[2]) - (size_t)w[2], " %.2f", e.by_angle[n]);
				}
				platform_log("h3 effects: screen effect %d: by age:%s; by distance:%s; by angle:%s", index, line[0], line[1], line[2]);
			}
		}
	}
}

/* the entries an emitter writes in its event */
H2_ALIGN static long h3fx_emitter_entries(struct h2fx_emitter const *m)
{
	return m->repeat > 0 ? m->repeat : 1;
}

/* the events of an effect whose events run beside one another (its flag bit 1), each its own delay after the effect
starts, made this engine's, which run one after another: a new event at each time one starts, holding all that starts
then, and at each time a steady stream ends. A stream is cut at those times, its count shared by time to the particle.
More than an event holds goes into another of no length before it. FALSE: left as they are */
H2_ALIGN static boolean h3fx_events_beside(struct h2fx_effect *e)
{
	enum { SAME = 6 };   /* (thousandths of a second: times this near are one) */
	struct h2fx_event made[H2FX_MAXIMUM_EVENTS];
	float start[H2FX_MAXIMUM_EVENTS], lasts[H2FX_MAXIMUM_EVENTS], times[2 * H2FX_MAXIMUM_EVENTS], end = 0.0f;
	short place[H2FX_MAXIMUM_EVENTS], held[2 * H2FX_MAXIMUM_EVENTS];
	long entries[H2FX_MAXIMUM_EVENTS], streams[H2FX_MAXIMUM_EVENTS], parts[H2FX_MAXIMUM_EVENTS];
	long time_count = 0, made_count = 0, emitter_count = h2fx.emitter_count, extra = 0, k, n, i, j;
	boolean loops = e->loop_start != NONE;

	if (e->event_count < 2)
		return FALSE;
	for (k = 0; k < e->event_count; k++)
	{
		start[k] = 0.5f * (e->events[k].delay[0] + e->events[k].delay[1]);
		lasts[k] = 0.5f * (e->events[k].duration[0] + e->events[k].duration[1]);
		entries[k] = streams[k] = parts[k] = 0;
		/* (a loop: only one of all its events at once, each as long) */
		if (e->events[k].skip > 0.0f || !(start[k] >= 0.0f) || !(lasts[k] >= 0.0f) ||
			(loops && (e->loop_start != 0 || start[k] > 0.0f || fabsf(lasts[k] - lasts[0]) > 0.001f)))
		{
			return FALSE;
		}
		if (start[k] + lasts[k] > end)
			end = start[k] + lasts[k];
	}
	for (n = e->first_emitter; n < emitter_count; n++)
	{
		struct h2fx_emitter const *m = &h2fx.emitters[n];

		if (m->event < 0 || m->event >= e->event_count)
			return FALSE;
		if (m->distribution != 0 && !loops)
			streams[m->event] += h3fx_emitter_entries(m);
		else
			entries[m->event] += h3fx_emitter_entries(m);
	}
	for (n = e->first_part; n < h2fx.part_count; n++)
	{
		if (h2fx.parts[n].event < 0 || h2fx.parts[n].event >= e->event_count)
			return FALSE;
		parts[h2fx.parts[n].event]++;
	}
	/* the times, in order */
	for (k = 0; k < 2 * e->event_count; k++)
	{
		float at = k < e->event_count ? start[k] : start[k - e->event_count] + lasts[k - e->event_count];

		if (k >= e->event_count && streams[k - e->event_count] == 0)
			continue;
		for (i = 0; i < time_count && times[i] < at - 0.001f * SAME; i++)
			;
		if (i < time_count && times[i] <= at + 0.001f * SAME)
			continue;
		for (j = time_count++; j > i; j--)
			times[j] = times[j - 1];
		times[i] = at;
	}
	/* what starts at each */
	for (i = 0; i < time_count; i++)
	{
		long used = 0, used_parts = 0, across = 0;
		boolean open = FALSE;

		for (k = 0; k < e->event_count; k++)
		{
			if (streams[k] > 0 && start[k] <= times[i] + 0.001f * SAME && start[k] + lasts[k] > times[i] + 0.001f * SAME)
			{
				across += streams[k];
				extra += streams[k];
			}
		}
		if (across > MAXIMUM_EFFECT_PARTICLES_PER_EVENT)
			return FALSE;
		for (k = 0; k <= e->event_count; k++)
		{
			/* (last, the streams that run on from here: in the event that lasts) */
			long wants = k < e->event_count ? entries[k] : across, wants_parts = k < e->event_count ? parts[k] : 0;
			struct h2fx_event *o;

			if (k < e->event_count && fabsf(start[k] - times[i]) > 0.001f * SAME)
				continue;
			if (!open || used + wants > MAXIMUM_EFFECT_PARTICLES_PER_EVENT || used_parts + wants_parts > MAXIMUM_EFFECT_PARTS_PER_EVENT ||
				(k < e->event_count && e->events[k].screen_effect_count > 0 && made[made_count - 1].screen_effect_count > 0))
			{
				if (made_count >= H2FX_MAXIMUM_EVENTS)
					return FALSE;
				memset(&made[made_count], 0, sizeof(made[0]));
				made[made_count].acceleration_location[0] = made[made_count].acceleration_location[1] = NONE;
				made_count++;
				used = used_parts = 0;
				open = TRUE;
			}
			o = &made[made_count - 1];
			used += wants, used_parts += wants_parts;
			if (k < e->event_count)
			{
				place[k] = (short)(made_count - 1);
				if (e->events[k].screen_effect_count > 0)
				{
					o->screen_effect = e->events[k].screen_effect;
					o->screen_effect_count = e->events[k].screen_effect_count;
					o->screen_effect_location = e->events[k].screen_effect_location;
				}
			}
		}
		held[i] = (short)(made_count - 1);
		made[made_count - 1].duration[0] = made[made_count - 1].duration[1] =
			i + 1 < time_count ? times[i + 1] - times[i] : end > times[i] ? end - times[i] : 0.0f;
	}
	if (!h2fx_room((void **)&h2fx.emitters, &h2fx.emitter_capacity, h2fx.emitter_count + extra, 64 + extra, H2FX_MAXIMUM_EMITTERS,
		sizeof(*h2fx.emitters)))
	{
		return FALSE;
	}
	made[0].delay[0] = made[0].delay[1] = times[0];
	for (n = e->first_part; n < h2fx.part_count; n++)
		h2fx.parts[n].event = place[h2fx.parts[n].event];
	for (n = e->first_emitter; n < emitter_count; n++)
	{
		struct h2fx_emitter whole = h2fx.emitters[n];
		long most = h3fx_emitter_entries(&whole);
		boolean first = TRUE;

		k = whole.event;
		if (whole.distribution == 0 || loops || !(lasts[k] > 0.0f))
		{
			h2fx.emitters[n].event = place[k];
			continue;
		}
		for (i = 0; i < time_count; i++)
		{
			float from = (times[i] - start[k]) / lasts[k], to = ((i + 1 < time_count ? times[i + 1] : end) - start[k]) / lasts[k];
			struct h2fx_emitter *m;
			long count[2], c;

			if (from < -0.001f * SAME / lasts[k] || from > 1.0f - 0.001f * SAME / lasts[k])
				continue;
			from = from < 0.0f ? 0.0f : from;
			to = to > 1.0f - 0.001f * SAME / lasts[k] ? 1.0f : to;
			for (c = 0; c < 2; c++)
				count[c] = (long)((float)(whole.count[c] * most) * to + 0.5f) - (long)((float)(whole.count[c] * most) * from + 0.5f);
			if (count[1] < count[0])
				count[1] = count[0];
			if (count[1] <= 0 && !first)
				continue;
			m = first ? &h2fx.emitters[n] : &h2fx.emitters[h2fx.emitter_count++];
			*m = whole;
			m->event = held[i];
			m->repeat = (short)(count[1] > H2FX_ENTRY_COUNT ? (count[1] + H2FX_ENTRY_COUNT - 1) / H2FX_ENTRY_COUNT : 1);
			m->count[0] = (short)(count[0] / m->repeat);
			m->count[1] = (short)(count[1] / m->repeat);
			first = FALSE;
		}
	}
	if (h3fx.debug)
	{
		for (k = 0; k < e->event_count; k++)
			platform_log("h3 effects: %s event %ld: from %.3f for %.3f s%s, in event %d of %ld", e->name, k, start[k], lasts[k],
				streams[k] ? " (a stream)" : "", (int)place[k], made_count);
	}
	memcpy(e->events, made, made_count * sizeof(made[0]));
	e->event_count = made_count;
	return TRUE;
}

/* a Halo 3 effect made (h2fx.effects' index), NONE if none of it can be */
H2_ALIGN static short h3fx_effect_for(struct build *build, long tag)
{
	struct h3_cache *cache = h3fx.cache;
	struct h2fx_effect *e;
	struct h3_cache_tag t;
	long location_count, event_count, k, i, decals_made = 0, decals_refused = h3fx1_decals_refused;
	unsigned long locations, events;
	short location_map[H2FX_MAXIMUM_LOCATIONS];

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'effe')
		return NONE;
	for (i = 0; i < h2fx.effect_count && !h3fx.first_event; i++)
	{
		if (h2fx.effects[i].source_count == 1 && h2fx.effects[i].sources[0] == tag)
			return (short)i;
	}
	if (!h2fx_room((void **)&h2fx.effects, &h2fx.effect_capacity, h2fx.effect_count, 16, h2fx_maximum_effects(), sizeof(*h2fx.effects)))
		return NONE;
	e = &h2fx.effects[h2fx.effect_count];
	memset(e, 0, sizeof(*e));
	e->sources[0] = tag;
	e->source_count = 1;
	e->first_emitter = h2fx.emitter_count;
	e->first_part = h2fx.part_count;
	snprintf(e->name, sizeof(e->name), "h3\\%s%s", h3_cache_tag_name(cache, tag), h3fx.first_event ? " loop" : "");
	e->flags = 0;
	e->loop_start = h3_cache_read16(cache, t.address + H3FXT_EFFE_LOOP_START);
	/* (its loop alone: its events from the loop start, the loop from its first) */
	if (h3fx.first_event)
		e->loop_start = e->loop_start >= h3fx.first_event ? (short)(e->loop_start - h3fx.first_event) : NONE;
	{
		float always = h3_cache_readf(cache, t.address + H3FXT_EFFE_ALWAYS), never = h3_cache_readf(cache, t.address + H3FXT_EFFE_NEVER);

		e->play_always = always > 0.0f && never > 0.0f ? always : 0.0f;
		e->play_never = always > 0.0f && never > 0.0f ? never : 0.0f;
	}
	/* its locations (spaced, as this engine's markers are) */
	if (!h3_cache_block(cache, t.address + H3FXT_EFFE_LOCATIONS, H3FXT_LOCATION_SIZE, &location_count, &locations))
		location_count = 0;
	if (location_count > H2FX_MAXIMUM_LOCATIONS)
		location_count = H2FX_MAXIMUM_LOCATIONS;
	for (k = 0; k < location_count; k++)
	{
		char name[64], *c;

		snprintf(name, sizeof(name), "%s", h3_cache_string(cache, h3_cache_read32(cache, locations + H3FXT_LOCATION_SIZE * (unsigned long)k)));
		for (c = name; *c; c++)
		{
			if (*c == '_')
				*c = ' ';
		}
		/* (an impact's "forward": this engine's "negative incident", as Halo 2's) */
		if (!strcmp(name, "forward"))
			snprintf(name, sizeof(name), "negative incident");
		location_map[k] = h2fx_location(e, name);
		if (h3fx.debug)
			platform_log("h3 effects: %s location %ld: '%s'", e->name, k, name);
	}
	if (location_count == 0)
		location_map[0] = h2fx_location(e, "");
	/* its events */
	if (!h3_cache_block(cache, t.address + H3FXT_EFFE_EVENTS, H3FXT_EVENT_SIZE, &event_count, &events))
		event_count = 0;
	for (k = h3fx.first_event; k < event_count && k - h3fx.first_event < H2FX_MAXIMUM_EVENTS; k++)
	{
		unsigned long ev = events + H3FXT_EVENT_SIZE * (unsigned long)k, systems, parts;
		long system_count, part_count, n, j;
		struct h2fx_event *o = &e->events[e->event_count];
		short base = (short)e->event_count;

		o->skip = h3_cache_readf(cache, ev + H3FXT_EVENT_SKIP);
		o->delay[0] = h3_cache_readf(cache, ev + H3FXT_EVENT_DELAY);
		o->delay[1] = h3_cache_readf(cache, ev + H3FXT_EVENT_DELAY + 4);
		o->duration[0] = h3_cache_readf(cache, ev + H3FXT_EVENT_DURATION);
		o->duration[1] = h3_cache_readf(cache, ev + H3FXT_EVENT_DURATION + 4);
		if (o->duration[1] < o->duration[0])
		{
			float d = o->duration[0];

			o->duration[0] = o->duration[1], o->duration[1] = d;
		}
		o->acceleration_location[0] = o->acceleration_location[1] = NONE;
		e->event_count++;
		/* its parts: what this engine keeps of the stand-in's is by kind -
		a light of Halo 3's keeps the stand-in's light */
		if (h3_cache_block(cache, ev + H3FXT_EVENT_PARTS, H3FXT_PART_SIZE, &part_count, &parts))
		{
			if (h3fx_light_parts(e, base, parts, part_count, location_map, location_count > 0 ? location_count : 1, o->duration[1]) > 0)
				e->has_lights = TRUE;
			h3fx_screen_effect_parts(o, parts, part_count, location_map, location_count > 0 ? location_count : 1);
			/* (h3-fx1: its decals - a bullet hole, a scorch) */
			decals_made += h3fx1_decal_parts(build, e, base, parts, part_count, location_map, location_count > 0 ? location_count : 1);
			for (j = 0; j < part_count; j++)
			{
				unsigned long group = h3_cache_read32(cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0xC);

				if (h3fx.debug)
					platform_log("h3 effects: %s event %ld part %ld: %c%c%c%c %s", h3_cache_tag_name(cache, tag), k, j, (int)(group >> 24 & 255),
						(int)(group >> 16 & 255), (int)(group >> 8 & 255), (int)(group & 255),
						h3_cache_tag_name(cache, h3_cache_reference(cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0x10)));
				if (group == 'ligh' && !e->has_lights)
					h3fx.left_out_lights++;
			}
			/* (its beams, contrails and light volumes: as particles) */
			h3fx_system_parts(build, base, parts, part_count, location_map, location_count > 0 ? location_count : 1, o->duration[1]);
		}
		if (!h3_cache_block(cache, ev + H3FXT_EVENT_SYSTEMS, H3FXT_SYSTEM_SIZE, &system_count, &systems))
			system_count = 0;
		for (n = 0; n < system_count; n++)
		{
			unsigned long system = systems + H3FXT_SYSTEM_SIZE * (unsigned long)n, emitters;
			long emitter_count, location = (long)h3_cache_read32(cache, system + 0x14);
			unsigned short flags = (unsigned short)h3_cache_read16(cache, system + 0x22);

			if (flags & ((1U << 5) | (1U << 7)))
				continue;
			if (!h3_cache_block(cache, system + H3FXT_SYSTEM_EMITTERS, h3fxt_emitter_size(cache), &emitter_count, &emitters))
				continue;
			for (j = 0; j < emitter_count; j++)
			{
				long before = h2fx.emitter_count;

				if (!h3fx_emitter_make(build, e, (short)h2fx.effect_count, base, system, emitters + h3fxt_emitter_size(cache) * (unsigned long)j,
					o->duration[1]))
				{
					h2fx.left_out_emitters++;
					if (h3fx.debug)
						platform_log("h3 effects: left out an emitter (why %d) of %s event %ld: %s", h3fx_emitter_refused,
							h3_cache_tag_name(cache, tag), k, h3_cache_tag_name(cache, h3_cache_reference(cache, system + 4)));
					continue;
				}
				h2fx.emitters[before].location = location >= 0 && location < location_count && location < H2FX_MAXIMUM_LOCATIONS ?
					location_map[location] : location_map[0];
			}
		}
	}
	/* (Halo 3's decals or none - the stand-in's never beside them. But not where one
	of Halo 3's decals was refused by the sheet table - the stand-in's then stays, as before) */
	if (h3fx1_on("HALO_H3_FX1_DECALS") && !h3fx_contrails_ribbons && h3fx1_decals_refused == decals_refused)
		e->has_decals = TRUE;
	if (e->event_count == 0 || (h2fx.emitter_count == e->first_emitter && decals_made == 0))
	{
		/* (nothing of it drawn: the stand-in stays) */
		h2fx.emitter_count = e->first_emitter;
		h2fx.part_count = e->first_part;
		return NONE;
	}
	if (e->loop_start < 0 || e->loop_start >= e->event_count)
		e->loop_start = NONE;
	if (e->location_count == 0)
		h2fx_location(e, "");
	if ((h3_cache_read32(cache, t.address + H3FXT_EFFE_FLAGS) & 2) && !h3fx.first_event && h3fx_knob("HALO_H3_FX_BESIDE"))
	{
		boolean beside = h3fx_events_beside(e);

		if (h3fx.debug && !beside && e->event_count > 1)
			platform_log("h3 effects: %s: its events left one after another", e->name);
	}
	e->emitter_count = h2fx.emitter_count - e->first_emitter;
	if (h3fx.debug)
		platform_log("h3 effects: %s: %ld events, %ld emitters, %ld locations, loop start %d", e->name, e->event_count, e->emitter_count,
			e->location_count, (int)e->loop_start);
	return (short)h2fx.effect_count++;
}

/* (h3fx_effect_for's parts: a Halo 3 effect with no light or lens part of
its own drops the stand-in's light - has_lights - set after the effect is
made; one with a light keeps it) */
H2_ALIGN static short h3fx_effect_made(struct build *build, long tag)
{
	short made = h3fx_effect_for(build, tag);

	if (made != NONE)
	{
		struct h3_cache_tag t;
		long event_count, k, part_count, j;
		unsigned long events, parts;
		boolean lights = FALSE;

		if (h3_cache_tag_get(h3fx.cache, tag, &t) && h3_cache_block(h3fx.cache, t.address + H3FXT_EFFE_EVENTS, H3FXT_EVENT_SIZE, &event_count, &events))
		{
			for (k = 0; k < event_count; k++)
			{
				if (!h3_cache_block(h3fx.cache, events + H3FXT_EVENT_SIZE * (unsigned long)k + H3FXT_EVENT_PARTS, H3FXT_PART_SIZE, &part_count, &parts))
					continue;
				for (j = 0; j < part_count; j++)
				{
					unsigned long group = h3_cache_read32(h3fx.cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0xC);

					if (group == 'ligh' || group == 'lens')
						lights = TRUE;
				}
			}
		}
		/* (has_lights: Halo 3's own made - h3fx_light_parts - or none of
		Halo 3's: the stand-in's of the kind dropped; Halo 3's not made - a
		lens flare alone -: the stand-in's kept) */
		if (!h2fx.effects[made].has_lights)
			h2fx.effects[made].has_lights = !lights;
		if (getenv("HALO_H3_FX_KEEP_LIGHTS"))
			h2fx.effects[made].has_lights = FALSE;
	}
	return made;
}

/* Halo 3's own choice of a material effects (foot) tag's effect, as its game code makes it (material_effects.cpp's
material_effect_find_material and material_effect_resolve_effect_type; Aaron Summers' (summers-aaron) Halo 3 decomp,
commit f0728e3, read for the behaviour): the event, or where it has no effects its fallback's (fizzle and
overpenetrate an impact's, a bounce a fizzle's, a ricochet a bounce's); then the effects of that event (its block at
0x18) searched for the material by its index (0x24 of each), and for its parent (the global material's 0x8), and the
parent's parent, until one is found. Halo 3 finds a material's effect by that chain, not by name: Valhalla's
forerunner metal (hard_metal_solid_for) takes its parent's entry where the tag has none of its own, and a level
surface of a material the tag has no entry for its family's. The global materials: matg 0x464 (0x170 each: the name's sid at 0, the parent's index
at 8). NONE: none */
enum { H3FX_EVENT_IMPACT = 15, H3FX_EVENT_FIZZLE = 16, H3FX_EVENT_OVERPENETRATE = 17, H3FX_EVENT_BOUNCE = 19, H3FX_EVENT_RICOCHET = 20 };

H2_ALIGN static boolean h3fx_global_materials(unsigned long *materials, long *count)
{
	struct h3_cache *cache = h3fx.cache;
	long matg = h3_cache_find_tag(cache, 'matg', NULL);
	struct h3_cache_tag t;

	return matg != NONE && h3_cache_tag_get(cache, matg, &t) && t.address && h3_cache_block(cache, t.address + 0x464, 0x170, count, materials);
}

/* a global material's index by its name, NONE */
H2_ALIGN static long h3fx_global_material_named(char const *name)
{
	unsigned long materials;
	long count, i;

	if (!name || !h3fx_global_materials(&materials, &count))
		return NONE;
	for (i = 0; i < count; i++)
	{
		if (!strcmp(h3_cache_string(h3fx.cache, h3_cache_read32(h3fx.cache, materials + 0x170 * (unsigned long)i)), name))
			return i;
	}
	return NONE;
}

/* the globals' water material (matg 0x498, its name's sid at 0x494: Halo 3's projectile_create_water_effects plays a
round's effects there as it crosses a water surface), NONE */
H2_ALIGN static long h3fx_water_material(void)
{
	struct h3_cache *cache = h3fx.cache;
	long matg = h3_cache_find_tag(cache, 'matg', NULL), count;
	unsigned long materials;
	struct h3_cache_tag t;
	short index;

	if (matg == NONE || !h3_cache_tag_get(cache, matg, &t) || !t.address || !h3fx_global_materials(&materials, &count))
		return NONE;
	index = (short)h3_cache_read16(cache, t.address + 0x498);
	if (index >= 0 && index < count)
		return index;
	return h3fx_global_material_named(h3_cache_string(cache, h3_cache_read32(cache, t.address + 0x494)));
}

/* the event's effects block (its count and elements), FALSE none */
H2_ALIGN static boolean h3fx_foot_event(long foot, long event, long *count, unsigned long *effects)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	long event_count;
	unsigned long events;

	*count = 0;
	return foot != NONE && event >= 0 && h3_cache_tag_get(cache, foot, &t) && h3_cache_block(cache, t.address, 0x24, &event_count, &events) &&
		event < event_count && h3_cache_block(cache, events + 0x24 * (unsigned long)event + 0x18, 0x28, count, effects);
}

H2_ALIGN static long h3fx_event_fallback(long event)
{
	return event == H3FX_EVENT_FIZZLE || event == H3FX_EVENT_OVERPENETRATE ? H3FX_EVENT_IMPACT : event == H3FX_EVENT_BOUNCE ? H3FX_EVENT_FIZZLE :
		event == H3FX_EVENT_RICOCHET ? H3FX_EVENT_BOUNCE : NONE;
}

/* (*via: the material whose entry it is - the material or a parent -, NONE) */
H2_ALIGN static long h3fx_material_effect_of(long foot, long event, long material, long *via)
{
	struct h3_cache *cache = h3fx.cache;
	unsigned long materials, effects = 0;
	long material_count, count = 0, current, k, steps;

	if (via)
		*via = NONE;
	if (material == NONE || !h3fx_global_materials(&materials, &material_count))
		return NONE;
	for (; event != NONE; event = h3fx_event_fallback(event))
	{
		if (h3fx_foot_event(foot, event, &count, &effects) && count > 0)
			break;
	}
	if (event == NONE)
		return NONE;
	for (current = material, steps = 0; current >= 0 && current < material_count && steps < 32; steps++)
	{
		for (k = 0; k < count; k++)
		{
			if ((short)h3_cache_read16(cache, effects + 0x28 * (unsigned long)k + 0x24) == (short)current)
			{
				if (via)
					*via = current;
				return h3_cache_reference(cache, effects + 0x28 * (unsigned long)k);
			}
		}
		current = (short)h3_cache_read16(cache, materials + 0x170 * (unsigned long)current + 8);
	}
	return NONE;
}

/* a material effects tag's effect for an event and a material's name (the name's sid at 0x20 of each line), NONE: the
surfaces' own table goes by the collision material's name and its parents' (h3fx_surface_impacts) */
H2_ALIGN static long h3fx_material_effect(long foot, long event, char const *material)
{
	struct h3_cache *cache = h3fx.cache;
	unsigned long effects;
	long count, k;

	if (!material || !h3fx_foot_event(foot, event, &count, &effects))
		return NONE;
	for (k = 0; k < count; k++)
	{
		unsigned long at = effects + 0x28 * (unsigned long)k;

		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, at + 0x20)), material))
			return h3_cache_reference(cache, at);
	}
	return NONE;
}

/* the same line's second effect (0x10: the weapon's own impact, shown with the material's - Aaron Summers' Halo 3 decomp,
summers-aaron/halo-3, commit fd0106503afb: source/effects/material_effect_types.h second_effect), NONE */
H2_ALIGN static long h3fx_material_second_effect(long foot, long event, char const *material)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	long count, k;
	unsigned long events, effects;

	if (foot == NONE || !h3_cache_tag_get(cache, foot, &t) || !h3_cache_block(cache, t.address, 0x24, &count, &events) || event >= count ||
		!h3_cache_block(cache, events + 0x24 * (unsigned long)event + 0x18, 0x28, &count, &effects))
	{
		return NONE;
	}
	for (k = 0; k < count; k++)
	{
		unsigned long at = effects + 0x28 * (unsigned long)k;

		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, at + 0x20)), material))
			return h3_cache_reference(cache, at + 0x10);
	}
	return NONE;
}

/* the Halo 3 global material the level's own surfaces use most for this engine's material type: each structure BSP's
collision materials (sbsp 0x28, 0x18 each, the global material's index at 0x10) made this engine's types as the level
is (h2_effects_surface_material), counted; the lowest index of the most. Read from the map alone, the same on every
machine. NONE: no surface of that type */
short h2_effects_surface_material(char const *name);

H2_ALIGN static long h3fx_level_material_of_type(long type)
{
	struct h3_cache *cache = h3fx.cache;
	unsigned long materials;
	long material_count, t, i, k, *uses, best[64];

	if (!h3fx.level_materials_known)
	{
		h3fx.level_materials_known = TRUE;
		for (k = 0; k < 64; k++)
			h3fx.level_materials[k] = NONE, best[k] = 0;
		if (!h3fx_global_materials(&materials, &material_count) || material_count <= 0 || !(uses = calloc((size_t)material_count, sizeof(long))))
			return NONE;
		for (t = 0; t < h3_cache_tag_count(cache); t++)
		{
			struct h3_cache_tag tag;
			unsigned long elements;
			long count;
			short index;

			if (!h3_cache_tag_get(cache, t, &tag) || tag.group_tag != 'sbsp' || !tag.address ||
				!h3_cache_block(cache, tag.address + 0x28, 0x18, &count, &elements))
			{
				continue;
			}
			for (k = 0; k < count; k++)
				if ((index = (short)h3_cache_read16(cache, elements + 0x18 * (unsigned long)k + 0x10)) >= 0 && index < material_count)
					uses[index]++;
		}
		for (i = 0; i < material_count; i++)
		{
			short ce = uses[i] ? h2_effects_surface_material(h3_cache_string(cache, h3_cache_read32(cache, materials + 0x170 * (unsigned long)i))) : NONE;

			if (ce >= 0 && ce < 64 && uses[i] > best[ce])
				h3fx.level_materials[ce] = (short)i, best[ce] = uses[i];
		}
		free(uses);
	}
	return type >= 0 && type < 64 ? h3fx.level_materials[type] : NONE;
}

/* the Halo 3 global material that stands for this engine's material type on an impact: the globals' water material for
the water's types (18 and 28: a round crossing the surface); else the level's own of that type (h3fx_level_material_of_type:
Valhalla's forerunner metal, hard_metal_solid_for, for type 7); else the first of the type's Halo 2 names
(h2fx_materials') that Halo 3 has - its effect then found by Halo 3's chain above. NONE none of them */
H2_ALIGN static long h3fx_material_for_type(long m)
{
	long k, material;

	if (h2fx_materials[m].ce == 28 || h2fx_materials[m].ce == 18)
		return h3fx_water_material();
	material = h3fx_level_material_of_type(h2fx_materials[m].ce);
	for (k = 0; k < 3 && h2fx_materials[m].h2[k] && material == NONE; k++)
		material = h3fx_global_material_named(h2fx_materials[m].h2[k]);
	return material;
}

/* a projectile's effect on this engine's material type (its h2fx_materials row m) for an event, as Halo 3 picks it -
over the water, the event an overpenetration (Halo 3's crossing) -, else the default material's: NONE none */
H2_ALIGN static long h3fx_type_effect(long foot, long event, long m, long *via)
{
	long material = h3fx_material_for_type(m), effect;

	if (material != NONE && (h2fx_materials[m].ce == 28 || h2fx_materials[m].ce == 18) && event == H3FX_EVENT_IMPACT)
		event = H3FX_EVENT_OVERPENETRATE;
	effect = h3fx_material_effect_of(foot, event, material, via);
	if (effect == NONE && material == NONE)
		effect = h3fx_material_effect_of(foot, event, h3fx_global_material_named("default_material"), via);
	return effect;
}

/* set while a grenade's projectile is made: its bounces too */
static boolean h3fx_gren1_grenade;

/* an effect of nothing (h2fx.effects', made once), for a place where Halo 3 has none and the stand-in has one */
H2_ALIGN static short h3fx_effect_of_nothing(void)
{
	static char const name[] = "h3\\nothing";
	struct h2fx_effect *e;
	long i;

	for (i = 0; i < h2fx.effect_count; i++)
	{
		if (!strcmp(h2fx.effects[i].name, name))
			return (short)i;
	}
	if (!h2fx_room((void **)&h2fx.effects, &h2fx.effect_capacity, h2fx.effect_count, 16, h2fx_maximum_effects(), sizeof(*h2fx.effects)))
		return NONE;
	e = &h2fx.effects[h2fx.effect_count];
	memset(e, 0, sizeof(*e));
	snprintf(e->name, sizeof(e->name), "%s", name);
	e->first_emitter = h2fx.emitter_count;
	e->first_part = h2fx.part_count;
	e->loop_start = NONE;
	e->events[0].acceleration_location[0] = e->events[0].acceleration_location[1] = NONE;
	e->event_count = 1;
	h2fx_location(e, "");
	return (short)h2fx.effect_count++;
}

/* whether a made weapon's bullet shows nothing where it hits in Halo 3 - the Sentinel beam's: no detonation effect, and none
in its material effects' impacts */
H2_ALIGN static boolean h3fx_projectile_hits_bare(long detonation, long foot, char const *name)
{
	long m;

	if (detonation != NONE || foot == NONE || strncmp(name, "h2\\weapons\\", 11))
		return FALSE;
	for (m = 0; m < (long)NUMBEROF(h2fx_materials); m++)
	{
		if (h3fx_type_effect(foot, H3FX_EVENT_IMPACT, m, NULL) != NONE)
			return FALSE;
	}
	return h3fx_material_effect_of(foot, H3FX_EVENT_IMPACT, h3fx_global_material_named("default_material"), NULL) == NONE;
}

/* a global material's (its name) parent's name in the map's globals (matg materials 0x464, 0x170 each: its name at 0, its
parent's at 4), NULL */
H2_ALIGN static char const *h3fx_material_parent(char const *material)
{
	struct h3_cache *cache = h3fx.cache;
	long count, i;
	unsigned long elements;

	if (!h3fx_global_materials(&elements, &count))
		return NULL;
	for (i = 0; i < count; i++)
	{
		unsigned long at = elements + 0x170 * (unsigned long)i;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, at));

		if (name && !strcmp(name, material))
			return h3_cache_string(cache, h3_cache_read32(cache, at + 4));
	}
	return NULL;
}

/* whether there is room for one more effect made for the surfaces' own impacts: the places table's last 300 and the last
80 sprite sheets are kept for what is made after (a full table leaves a stand-in's effect in, or an effect's emitter out) */
H2_ALIGN static boolean h3fx_surface_room(void)
{
	return h2fx.target_count + 300 < h2fx_maximum_targets() && h2fx.sheet_count + 80 < H2FX_MAXIMUM_SHEETS;
}

/* a made projectile's impact on each collision material of the level's structure (sbsp 0x28, 0x18 each, its global
material's index at 0x10): Halo 3's own for that surface's material - its line in the projectile's material effects
(event 15), else its parent's, and so up, as Halo 3 looks it up (Aaron Summers' Halo 3 decomp, summers-aaron/halo-3,
commit fd0106503afb: source/effects/material_effects.cpp, source/items/projectiles.cpp) - left for the impact to ask for
(h3_impact_effects.h). This engine's 33 material types alone gave Valhalla's Forerunner metal the thick metal's effect
and its glass the stone's. A map of one structure only: a collision material's index is its structure's.
HALO_H3_FX_SURFACE_IMPACTS=0: by the type alone, as before */
H2_ALIGN static void h3fx_surface_impacts(struct build *build, long foot, char const *name)
{
	struct h3_cache *cache = h3fx.cache;
	long tags = h3_cache_tag_count(cache), sbsp = NONE, structures = 0, count, i, made_lines = 0;
	unsigned long elements;
	struct h3_cache_tag t;

	if (foot == NONE || !h3fx_knob("HALO_H3_FX_SURFACE_IMPACTS"))
		return;
	/* (the line's second effect - the weapon's own impact, a rifle round's small flash, on every material - shown with
	the material's: none was. The default material's for what is not a structure's surface) */
	{
		long second = h3fx_material_second_effect(foot, 15, "default_material");
		short made = second != NONE && h3fx_surface_room() ? h3fx_effect_made(build, second) : NONE;

		if (made != NONE)
		{
			h2fx_target_add(_h2fx_target_named, 0, "", 0, made);
			h3_impact_effects_add_second(name, NONE, h2fx.effects[made].name);
		}
	}
	for (i = 0; i < tags; i++)
	{
		if (h3_cache_tag_get(cache, i, &t) && t.group_tag == 'sbsp' && t.address)
		{
			sbsp = i;
			structures++;
		}
	}
	if (structures != 1 || !h3_cache_tag_get(cache, sbsp, &t) || !h3_cache_block(cache, t.address + 0x28, 0x18, &count, &elements))
		return;
	for (i = 0; i < count; i++)
	{
		short global = (short)h3_cache_read16(cache, elements + 0x18 * (unsigned long)i + 0x10);
		long materials_count = 0, effect = NONE, depth;
		unsigned long materials = 0;
		char const *material, *own;
		short made;

		if (global < 0 || !h3fx_global_materials(&materials, &materials_count) || global >= materials_count)
			continue;
		own = material = h3_cache_string(cache, h3_cache_read32(cache, materials + 0x170 * (unsigned long)global));
		for (depth = 0; material && material[0] && effect == NONE && depth < 8; depth++)
		{
			effect = h3fx_material_effect(foot, 15, material);
			if (effect == NONE)
				material = h3fx_material_parent(material);
		}
		if (effect == NONE)
			continue;
		if (!h3fx_surface_room())
			break;
		made = h3fx_effect_made(build, effect);
		if (made == NONE)
			continue;
		/* (found by its name when a round lands: a tag of the level's) */
		h2fx_target_add(_h2fx_target_named, 0, "", 0, made);
		if (h3_impact_effects_add(name, i, h2fx.effects[made].name))
			made_lines++;
		{
			long second = material ? h3fx_material_second_effect(foot, 15, material) : NONE;
			short second_made = second != NONE && h3fx_surface_room() ? h3fx_effect_made(build, second) : NONE;

			if (second_made != NONE)
			{
				h2fx_target_add(_h2fx_target_named, 0, "", 0, second_made);
				h3_impact_effects_add_second(name, i, h2fx.effects[second_made].name);
			}
		}
		if (h3fx.debug)
			platform_log("h3 effects: %s on collision material %ld (%s%s%s): %s", name, i, own ? own : "", material != own ? " by " : "",
				material != own && material ? material : "", h2fx.effects[made].name);
	}
	if (made_lines)
		platform_log("h3 effects: %s: its impact on %ld of the structure's %ld collision materials by the surface's own material", name, made_lines, count);
}

/* a Halo 3 projectile's effects in the places of this engine's projectile
named name: its detonation, and its impacts (material effects event 15) on
each material */
H2_ALIGN static void h3fx_projectile_purposes(struct build *build, long tag, char const *name)
{
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	long airborne, ground, foot, m;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'proj')
		return;
	airborne = h3_cache_reference(cache, t.address + 0x138);
	ground = h3_cache_reference(cache, t.address + 0x148);
	foot = h3_cache_reference(cache, t.address + 0x80);
	/* (HALO_H3_FX_TEST_PROJECTILE=<a proj's name>: that projectile's
	attachments on every made weapon's bullet - a test's, to see a plasma
	bolt or a tracer fired) */
	{
		long test = getenv("HALO_H3_FX_TEST_PROJECTILE") ? h3fx_find_named('proj', getenv("HALO_H3_FX_TEST_PROJECTILE")) : NONE;
		struct h3_cache_tag tt;

		h3fx_projectile_attachments(build, test != NONE && h3_cache_tag_get(cache, test, &tt) ? tt.address : t.address, name);
	}
	h2fx_target_add(_h2fx_target_projectile_effect, 0, name, 'proj', h3fx_effect_made(build, ground != NONE ? ground : airborne));
	/* (a test's: HALO_H3_GREN1_LOG=1 - the projectile's material
	effects' events, each one's words and its first effects by material) */
	if (getenv("HALO_H3_GREN1_LOG") && atoi(getenv("HALO_H3_GREN1_LOG")) && foot != NONE)
	{
		struct h3_cache_tag f;
		long event_count, e;
		unsigned long events;

		if (h3_cache_tag_get(cache, foot, &f) && h3_cache_block(cache, f.address, 0x24, &event_count, &events))
		{
			platform_log("h3 gren1: %s: material effects %s: %ld events", name, h3_cache_tag_name(cache, foot), event_count);
			for (e = 0; e < event_count; e++)
			{
				unsigned long at = events + 0x24 * (unsigned long)e, effects;
				long effect_count = 0, q;

				h3_cache_block(cache, at + 0x18, 0x28, &effect_count, &effects);
				platform_log("h3 gren1:   event %ld: words %08lx %08lx %08lx (%s), %ld effects", e, h3_cache_read32(cache, at),
					h3_cache_read32(cache, at + 0xC), h3_cache_read32(cache, at + 0x24 - 4), h3_cache_string(cache, h3_cache_read32(cache, at)),
					effect_count);
				for (q = 0; q < effect_count && q < 40; q++)
				{
					unsigned long x = effects + 0x28 * (unsigned long)q;

					platform_log("h3 gren1:     %s: %s; second %s; sweetener mode %d", h3_cache_string(cache, h3_cache_read32(cache, x + 0x20)),
						h3_cache_tag_name(cache, h3_cache_reference(cache, x)), h3_cache_tag_name(cache, h3_cache_reference(cache, x + 0x10)),
						(int)(h3_cache_read32(cache, x + 0x24) >> 16 & 0xFF));
				}
			}
		}
	}
	if (getenv("HALO_H3_FX_IMPACTS") && !atoi(getenv("HALO_H3_FX_IMPACTS")))
		return;
	/* (the stand-in's there - the kit plasma rifle's splash, a white and cyan ball thirty times a second - taken away.
	HALO_H3_FX_BARE_IMPACTS=0: kept) */
	if (h3fx_knob("HALO_H3_FX_BARE_IMPACTS") && h3fx_projectile_hits_bare(ground != NONE ? ground : airborne, foot, name))
	{
		short nothing = h3fx_effect_of_nothing();

		h2fx_target_add(_h2fx_target_projectile_effect, 0, name, 'proj', nothing);
		for (m = 0; m < (long)NUMBEROF(h2fx_materials); m++)
		{
			long k = h2fx.target_count;

			h2fx_target_add(_h2fx_target_projectile_material, h2fx_materials[m].ce, name, 'proj', nothing);
			if (h2fx.target_count > k)
				h2fx.targets[k].event = 15;
			h2fx_target_add(_h2fx_target_projectile_detonation, h2fx_materials[m].ce, name, 'proj', nothing);
		}
		platform_log("h3 effects: %s shows nothing where it hits, as Halo 3's: the stand-in's impacts taken away", name);
		return;
	}
	for (m = 0; m < (long)NUMBEROF(h2fx_materials); m++)
	{
		long effect, via = NONE, k;

		/* (Halo 3's choice: h3fx_type_effect. It was by name - the type's Halo 2 names, else default_material -: the
		water's types matched no name Halo 3 has, and every round that crossed the river or a pool played
		impact_bullet_medium\default there - a white burst and orange sparks -, not Halo 3's water) */
		effect = h3fx_type_effect(foot, H3FX_EVENT_IMPACT, m, &via);
		if (h3fx.debug && foot != NONE)
		{
			unsigned long materials;
			long material_count;

			platform_log("h3 effects: %s: material type %d: %s (by %s): %s", name, (int)h2fx_materials[m].ce,
				h3fx_material_for_type(m) != NONE && h3fx_global_materials(&materials, &material_count) ?
				h3_cache_string(cache, h3_cache_read32(cache, materials + 0x170 * (unsigned long)h3fx_material_for_type(m))) : "none",
				via != NONE && h3fx_global_materials(&materials, &material_count) ?
				h3_cache_string(cache, h3_cache_read32(cache, materials + 0x170 * (unsigned long)via)) : "none",
				effect != NONE ? h3_cache_tag_name(cache, effect) : "none");
		}
		/* (HALO_H3_FX_TEST_IMPACT=<an effe's name>: every impact that one -
		a test's, to see an effect where the bullets hit) */
		if (getenv("HALO_H3_FX_TEST_IMPACT") && h3fx_find_named('effe', getenv("HALO_H3_FX_TEST_IMPACT")) != NONE)
			effect = h3fx_find_named('effe', getenv("HALO_H3_FX_TEST_IMPACT"));
		if (effect == NONE)
		{
			/* (said, not silent - the stand-in's Custom Edition effect stays there) */
			if (h3fx_gren1_grenade)
				platform_log("h3 gren1: %s: no Halo 3 impact/detonation effect for material %d (%s): the stand-in's kept", name,
					(int)h2fx_materials[m].ce, h2fx_materials[m].h2[0]);
			continue;
		}
		k = h2fx.target_count;
		h2fx_target_add(_h2fx_target_projectile_material, h2fx_materials[m].ce, name, 'proj', h3fx_effect_made(build, effect));
		if (h2fx.target_count > k)
			h2fx.targets[k].event = 15;
		if (airborne != NONE || ground != NONE)
			h2fx_target_add(_h2fx_target_projectile_detonation, h2fx_materials[m].ce, name, 'proj', h3fx_effect_made(build, effect));
		/* (a round's ricochet - the stand-in's potential response a reflection, a bullet glancing off stone -
		Halo 3's ricochet effect type, or the bounce's, fizzle's or impact's its tag falls back on: projectiles.cpp's
		response 5 and 6 play _effect_type_ricochet. It played none) */
		if (!h3fx_gren1_grenade && (effect = h3fx_type_effect(foot, H3FX_EVENT_RICOCHET, m, NULL)) != NONE)
		{
			k = h2fx.target_count;
			h2fx_target_add(_h2fx_target_projectile_material, h2fx_materials[m].ce, name, 'proj', h3fx_effect_made(build, effect));
			if (h2fx.target_count > k)
				h2fx.targets[k].event = H3FX_EVENT_RICOCHET;
		}
	}
	h3fx_surface_impacts(build, foot, name);
	/* (a grenade's bounces and sticking - its material effects'
	events 19 and 18, as Halo 2's numbering - from Halo 3's, in place of the
	stand-in's Custom Edition reflections (the kit frag's "dirt reflection",
	"metal reflection" ...): a frag bouncing on sand puffs bounce_sand.
	HALO_H3_GREN1_EFFECTS=0: the stand-in's) */
	if (h3fx_gren1_grenade && h3_gren1_on("EFFECTS"))
	{
		static long const events[2] = { 19, 18 };
		long e;

		for (e = 0; e < 2; e++)
		{
			for (m = 0; m < (long)NUMBEROF(h2fx_materials); m++)
			{
				long effect = h3fx_type_effect(foot, events[e], m, NULL), k;

				if (effect == NONE)
				{
					platform_log("h3 gren1: %s: no Halo 3 %s effect for material %d (%s): the stand-in's kept", name,
						events[e] == 19 ? "bounce" : "stick", (int)h2fx_materials[m].ce, h2fx_materials[m].h2[0]);
					continue;
				}
				k = h2fx.target_count;
				h2fx_target_add(_h2fx_target_projectile_material, h2fx_materials[m].ce, name, 'proj', h3fx_effect_made(build, effect));
				if (h2fx.target_count > k)
					h2fx.targets[k].event = (short)events[e];
			}
		}
	}
}

/* the vehicles' guns: a made Halo 3 vehicle fires its stand-in's gun -
the kit's weapon tag, shared by every vehicle on that stand-in -, so its
Halo 3 gun's firing effect (its first barrel's first) and projectile's
effects go in the places of the kit gun's own (its firing effect by name,
its projectile's detonation and impacts), the first made vehicle of a
stand-in in each row's order (a Warthog's chaingun before a turret's; a
Ghost's plasma before a Banshee's). HALO_H3_FX_VEHICLE_GUNS=0: the kit's */
static struct h3fx_kit_gun
{
	char const *base;           /* the stand-in vehicle (h2v_kinds' base) */
	char const *fire;           /* its gun's firing effect */
	char const *projectile;     /* its gun's projectile */
	char const *order;          /* the Halo 3 vehicles (h2v_kinds' collection) whose gun goes in, first made first */
} const h3fx_kit_guns[] =
{
	{ "vehicles\\warthog\\warthog", "vehicles\\warthog\\effects\\warthog gun fire", "vehicles\\warthog\\bullet",
		",warthog,warthog_troop,machinegun_turret,mauler,shade,plasma_cannon,warthog_gauss," },
	{ "vehicles\\ghost\\ghost_mp", "vehicles\\ghost\\ghost gun fire beam", "vehicles\\ghost\\ghost bolt",
		",ghost,banshee,brute_chopper,wraith,hornet," },
	{ "vehicles\\scorpion\\scorpion_mp", "vehicles\\scorpion\\scorpion cannon fire", "vehicles\\scorpion\\tank shell", ",scorpion,behemoth," },
};

/* the input a Halo 3 vehicle's attachment is scaled by, followed through the vehicle's functions (obje 0xAC, 0x2C each:
import 4, export 8, scaled by 0x28): this engine's object function that has it - the stand-ins' first the driver's seat's
power (the Scorpion's third), their third the boost -, 0 always on, NONE one this engine has not. *off set where
flashlights_allowed scales it: no multiplayer game turns those on */
H2_ALIGN static short h3fx_vehicle_scale(struct build *build, unsigned long vehicle, unsigned long sid, boolean scorpion, boolean *off)
{
	struct h3_cache *cache = h3fx.cache;
	char name[64];
	long count, hop, k;
	unsigned long functions;

	*off = FALSE;
	snprintf(name, sizeof(name), "%s", sid ? h3_cache_string(cache, sid) : "");
	if (!name[0])
		return 0;
	for (hop = 0; hop < 4; hop++)
	{
		if (!strcmp(name, "driver_seat_power") || !strcmp(name, "driver_seat_occupied"))
			return scorpion ? 3 : 1;
		if (!strcmp(name, "boost"))
			return scorpion ? NONE : 3;
		if (!h3_cache_block(cache, vehicle + 0xAC, 0x2C, &count, &functions))
			return NONE;
		for (k = 0; k < count; k++)
		{
			unsigned long f = functions + 0x2C * (unsigned long)k;

			if (strcmp(h3_cache_string(cache, h3_cache_read32(cache, f + 8)), name))
				continue;
			if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, f + 0x28)), "flashlights_allowed") && build->multiplayer)
				*off = TRUE;
			snprintf(name, sizeof(name), "%s", h3_cache_string(cache, h3_cache_read32(cache, f + 4)));
			break;
		}
		if (k == count)
			return NONE;
	}
	return NONE;
}

/* the made vehicles' own attachments (obje 0xBC, 0x20 each: type 0, marker 0x10, scale 0x18): their running effects and
lights - the anti-gravity glow under a driven Ghost - in place of the stand-in's; a light no multiplayer game turns on
(the Warthog's headlights) not made, and the stand-in's dropped. HALO_H3_FX_VEHICLE_ATTACHMENTS=0: the stand-in's */
H2_ALIGN static void h3fx_vehicle_attachments(struct build *build)
{
	struct h3_cache *cache = h3fx.cache;
	struct build *was = h3fx.build;
	long i;

	if (!h3fx_knob("HALO_H3_FX_VEHICLE_ATTACHMENTS"))
		return;
	h3fx.build = build;
	for (i = 0; i < h3v_made_count && i < h2v.count; i++)
	{
		struct h3_cache_tag t;
		boolean scorpion = strstr(h2v_kinds[h3v_made_kind[i]].base, "scorpion") != NULL;
		char name[96];
		long count, k;
		unsigned long attachments;

		if (!h3_cache_tag_get(cache, h3v_made[i].vehi, &t) || !h3_cache_block(cache, t.address + 0xBC, 0x20, &count, &attachments))
			continue;
		snprintf(name, sizeof(name), "h2\\vehicles\\%s", h2v.vehicles[i]->name);
		for (k = 0; k < count; k++)
		{
			unsigned long a = attachments + 0x20 * (unsigned long)k, group = h3_cache_read32(cache, a);
			long tag = h3_cache_reference(cache, a);
			short effect = NONE, light = NONE, function;
			boolean off, beam;
			struct h3_cache_tag lit;
			char marker[32], scale[16], *c;

			if (tag == NONE || (group != 'effe' && group != 'ligh' && group != 'lens'))
				continue;
			function = h3fx_vehicle_scale(build, t.address, h3_cache_read32(cache, a + 0x18), scorpion, &off);
			/* (a light with a beam - the Mongoose's headlight, 10 over 10 units - lights the ground all round it here, this
			engine's lights having none: daylit sand gone white, where Halo 3's shows nothing of it. Not lit) */
			beam = group == 'ligh' && h3_cache_tag_get(cache, tag, &lit) && h3_cache_read16(cache, lit.address + 4) == 1;
			off = off || beam;
			if (!off && function == NONE)
				continue;
			if (!off && group == 'effe')
				effect = h3fx_effect_for(build, tag);
			else if (!off)
				light = group == 'ligh' ? h3fx1_held_light(tag) : h3fx_lens_light_for(tag, 0.0f);
			if (!off && effect == NONE && light == NONE)
				continue;
			snprintf(marker, sizeof(marker), "%s", h3_cache_string(cache, h3_cache_read32(cache, a + 0x10)));
			for (c = marker; *c; c++)
			{
				if (*c == '_')
					*c = ' ';
			}
			snprintf(scale, sizeof(scale), "h3v:%d", (int)function);
			{
				long before = h2fx.target_count;

				h2fx_attachment_add(build, NONE, name, 'vehi', effect, NONE, light, NONE, marker, scale);
				if (h2fx.target_count > before)
					h2fx.targets[before].off = off;
			}
			platform_log("h3 effects: %s: its %s at '%s': %s", h2v.vehicles[i]->name, h3_cache_tag_name(cache, tag), marker,
				beam ? "a beam, left out" : off ? "off in multiplayer" : function == 3 && !scorpion ? "by its boost" : function ? "by its driver's power" : "always");
		}
	}
	h3fx.build = was;
}

H2_ALIGN static void h3fx_vehicle_guns(struct build *build)
{
	struct h3_cache *cache = h3fx.cache;
	long g;

	if (getenv("HALO_H3_FX_VEHICLE_GUNS") && !atoi(getenv("HALO_H3_FX_VEHICLE_GUNS")))
		return;
	for (g = 0; g < (long)NUMBEROF(h3fx_kit_guns); g++)
	{
		struct h3fx_kit_gun const *kit = &h3fx_kit_guns[g];
		long best = NONE, best_rank = 0x7FFFFFFF, i;

		for (i = 0; i < h3v_made_count; i++)
		{
			struct h2v_kind const *k = &h2v_kinds[h3v_made_kind[i]];
			char key[64];
			char const *at;

			snprintf(key, sizeof(key), ",%s,", k->collection);
			if (h3v_made[i].weapon == NONE || strcmp(k->base, kit->base) || (at = strstr(kit->order, key)) == NULL)
				continue;
			if (at - kit->order < best_rank)
				best_rank = (long)(at - kit->order), best = i;
		}
		if (best != NONE)
		{
			struct h3_cache_tag t;
			long barrel_count, effect_count;
			unsigned long barrels, effects;

			if (!h3_cache_tag_get(cache, h3v_made[best].weapon, &t) ||
				!h3_cache_block(cache, t.address + H3W_WEAP_BARRELS_H3, H3W_BARREL_SIZE, &barrel_count, &barrels) || barrel_count < 1)
				continue;
			if (h3_cache_block(cache, barrels + H3W_FIRING_EFFECTS, H3W_FIRING_EFFECT_SIZE, &effect_count, &effects) && effect_count > 0)
				h2fx_target_add(_h2fx_target_effect, 0, kit->fire, 'effe', h3fx_effect_made(build, h3_cache_reference(cache, effects + 4)));
			h3fx_projectile_purposes(build, h3_cache_reference(cache, barrels + H3W_BARREL_PROJECTILE), kit->projectile);
			platform_log("h3 effects: the kit's %s: the %s's gun (%s)", kit->projectile, h2v_kinds[h3v_made_kind[best]].collection,
				h3_cache_tag_name(cache, h3v_made[best].weapon));
		}
	}
	/* (a vehicle whose gun is its own - Snowbound's defender -: its effects
	in its own gun's places) */
	for (g = 0; g < h3v_made_count; g++)
	{
		struct h2v_kind const *k = &h2v_kinds[h3v_made_kind[g]];
		struct h3_cache_tag t;
		long barrel_count, effect_count;
		unsigned long barrels, effects;
		char name[128];

		if ((!k->gun && !h3v_made[g].own_gun) || h3v_made[g].weapon == NONE || !h3_cache_tag_get(cache, h3v_made[g].weapon, &t) ||
			!h3_cache_block(cache, t.address + H3W_WEAP_BARRELS_H3, H3W_BARREL_SIZE, &barrel_count, &barrels) || barrel_count < 1)
			continue;
		if (h3_cache_block(cache, barrels + H3W_FIRING_EFFECTS, H3W_FIRING_EFFECT_SIZE, &effect_count, &effects) && effect_count > 0)
		{
			snprintf(name, sizeof(name), "h2\\vehicles\\%s gun fire", k->collection);
			h2fx_target_add(_h2fx_target_effect, 0, name, 'effe', h3fx_effect_made(build, h3_cache_reference(cache, effects + 4)));
		}
		snprintf(name, sizeof(name), "h2\\vehicles\\%s gun bolt", k->collection);
		h3fx_projectile_purposes(build, h3_cache_reference(cache, barrels + H3W_BARREL_PROJECTILE), name);
		platform_log("h3 effects: the %s's own gun (%s)", k->collection, h3_cache_tag_name(cache, h3v_made[g].weapon));
	}
}

/* the effects of the sandbox's weapons and grenades (h2w's, made by
h3_weapons.c) of Halo 3's */
/* Halo 3's equipment's own effects (the deployed objects' - objects\
equipment\ - attachments' effects, obje 0xBC, 0x20 each: the bubble
shield's dome, the grav lift's beam, the regenerator's pulse, the flare's
and power drainer's -, their creation effects, obje 0x70, and their
proximity mine block's explosion effect, MCC eqip 0x1C8): each made a tag
of its own, "h3\<its name>", found by name at run time (_h2fx_target_named:
h3_equipment.c plays them on the deployed object).
HALO_H3_EQUIPMENT_FX=0: none made */
/* (HALO_H3_TAG_DUMP=<group>:<name>[@<offset>:<element size>],... - a test
knob: a tag's first 0x140 bytes, or a block's first 6 elements, as words
and floats, to read a layout off) */
H2_ALIGN static void h3fx_tag_dump(void)
{
	struct h3_cache *cache = h3fx.cache;
	char const *setting = getenv("HALO_H3_TAG_DUMP");
	char list[1024], *item, *save = NULL;

	/* (HALO_H3_TAG_LIST=<words>: every tag whose name has one of them) */
	if (getenv("HALO_H3_TAG_LIST"))
	{
		long count = h3_cache_tag_count(cache), i;

		snprintf(list, sizeof(list), "%s", getenv("HALO_H3_TAG_LIST"));
		for (item = strtok_r(list, ",", &save); item; item = strtok_r(NULL, ",", &save))
		{
			for (i = 0; i < count; i++)
			{
				struct h3_cache_tag t;
				char const *name = h3_cache_tag_name(cache, i);

				if (name && strstr(name, item) && h3_cache_tag_get(cache, i, &t))
					platform_log("h3 tag list: %c%c%c%c %s", (int)(t.group_tag >> 24 & 255), (int)(t.group_tag >> 16 & 255),
						(int)(t.group_tag >> 8 & 255), (int)(t.group_tag & 255), name);
			}
		}
		save = NULL;
	}
	if (!setting)
		return;
	snprintf(list, sizeof(list), "%s", setting);
	for (item = strtok_r(list, ",", &save); item; item = strtok_r(NULL, ",", &save))
	{
		char *colon = strchr(item, ':'), *at, *inner = strchr(item, '/');
		unsigned long group, offset = 0, size = 0, base, length = 0x140, inner_offset = 0, inner_size = 0;
		long tag, count = 1, e;
		struct h3_cache_tag t;

		if (!colon || colon - item != 4)
			continue;
		group = ((unsigned long)(unsigned char)item[0] << 24) | ((unsigned long)(unsigned char)item[1] << 16) |
			((unsigned long)(unsigned char)item[2] << 8) | (unsigned long)(unsigned char)item[3];
		/* (".../<offset>:<size>": each element's block there instead) */
		if (inner)
		{
			*inner = 0;
			inner_offset = strtoul(inner + 1, &inner, 0);
			if (*inner == ':')
				inner_size = strtoul(inner + 1, NULL, 0);
		}
		at = strchr(colon + 1, '@');
		if (at)
		{
			*at = 0;
			offset = strtoul(at + 1, &at, 0);
			if (*at == ':')
				size = strtoul(at + 1, NULL, 0);
		}
		tag = h3fx_find_named(group, colon + 1);
		if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address)
		{
			platform_log("h3 tag dump: %s not found", colon + 1);
			continue;
		}
		base = t.address;
		if (size)
		{
			if (!h3_cache_block(cache, t.address + offset, size, &count, &base))
			{
				platform_log("h3 tag dump: %s @%lx: no block", colon + 1, offset);
				continue;
			}
			length = size;
		}
		platform_log("h3 tag dump: %s @%lx: %ld elements", colon + 1, offset, count);
		for (e = 0; e < count && e < 6; e++)
		{
			unsigned long w;

			if (inner_size)
			{
				long inner_count, n;
				unsigned long elements;

				if (!h3_cache_block(cache, base + length * (unsigned long)e + inner_offset, inner_size, &inner_count, &elements))
					continue;
				for (n = 0; n < inner_count && n < 8; n++)
				{
					for (w = 0; w < inner_size; w += 4)
					{
						unsigned long a = elements + inner_size * (unsigned long)n + w, v = h3_cache_read32(cache, a);

						platform_log("h3 tag dump:  [%ld/%ld] +%03lx %08lx %g", e, n, w, v, (double)h3_cache_readf(cache, a));
					}
				}
				continue;
			}

			for (w = 0; w < length; w += 4)
			{
				unsigned long a = base + length * (unsigned long)e + w, v = h3_cache_read32(cache, a);
				float f = h3_cache_readf(cache, a);
				char const *s = h3_cache_string(cache, v);

				platform_log("h3 tag dump:  [%ld] +%03lx %08lx %g%s%s%s", e, w, v, (double)f, s && s[0] ? " '" : "", s && s[0] ? s : "",
					s && s[0] ? "'" : "");
			}
		}
	}
}

/* a deployed equipment's attached light or lens flare (its object
attachments of ligh or lens: the trip mine's warning light and lens, the
flare's bomb light) made an effect of its own, "h3\\<the equipment's
name> attachment <k>" (k its index in the block): one event as long as the
equipment works (its self destruct time, else its duration; 120 s at most),
the light (h3fx_light_for: its radius and colour) or the lens flare alone,
at the attachment's marker, lasting that long and falling off very late (so
steady until it shuts down). h3_equipment.c plays it with the rest. Its
functions (the trip mine's 'random_glow', the lens's 'death') are not read.
*/
H2_ALIGN static short h3fx_attachment_effect(struct build *build, char const *equipment, long k, unsigned long group, long tag,
	unsigned long marker_sid, float lasts)
{
	struct h3_cache *cache = h3fx.cache;
	struct h2fx_effect *e;
	struct h2fx_part *o;
	struct h2fx_light copy;
	short light;
	char marker[64], *c;

	(void)build;
	if (!(lasts > 0.0f))
		return NONE;
	if (lasts > 120.0f)
		lasts = 120.0f;
	light = group == 'lens' ? h3fx_lens_light_for(tag, lasts) : h3fx_light_for(tag, lasts);
	if (light == NONE || !h2fx_room((void **)&h2fx.lights, &h2fx.light_capacity, h2fx.light_count, 16, 256, sizeof(*h2fx.lights)) ||
		!h2fx_room((void **)&h2fx.effects, &h2fx.effect_capacity, h2fx.effect_count, 16, h2fx_maximum_effects(), sizeof(*h2fx.effects)) ||
		!h2fx_room((void **)&h2fx.parts, &h2fx.part_capacity, h2fx.part_count, 32, 2048, sizeof(*h2fx.parts)))
	{
		return NONE;
	}
	/* (a copy of its own: lasting the equipment's time, a late falloff) */
	copy = h2fx.lights[light];
	copy.h2_tag = -2 - h2fx.light_count;
	copy.duration = lasts;
	copy.falloff = 4;     /* (very late) */
	h2fx.lights[h2fx.light_count] = copy;
	light = (short)h2fx.light_count++;
	e = &h2fx.effects[h2fx.effect_count];
	memset(e, 0, sizeof(*e));
	e->source_count = 0;
	e->first_emitter = h2fx.emitter_count;
	e->first_part = h2fx.part_count;
	snprintf(e->name, sizeof(e->name), "h3\\%s attachment %ld", equipment, k);
	e->loop_start = NONE;
	snprintf(marker, sizeof(marker), "%s", h3_cache_string(cache, marker_sid));
	for (c = marker; *c; c++)
	{
		if (*c == '_')
			*c = ' ';
	}
	h2fx_location(e, marker);
	e->events[0].duration[0] = e->events[0].duration[1] = lasts;
	e->events[0].acceleration_location[0] = e->events[0].acceleration_location[1] = NONE;
	e->event_count = 1;
	o = &h2fx.parts[h2fx.part_count++];
	memset(o, 0, sizeof(*o));
	o->event = 0;
	o->location = 0;
	o->group = 'ligh';
	o->index = light;
	o->radius_modifier[0] = o->radius_modifier[1] = 1.0f;
	e->part_count = 1;
	e->has_lights = TRUE;
	e->emitter_count = 0;
	if (h3fx.debug)
		platform_log("h3 effects: %s: %s %s at '%s', %.1f s", e->name, group == 'lens' ? "lens flare" : "light", h3_cache_tag_name(cache, tag),
			marker, lasts);
	return (short)h2fx.effect_count++;
}

H2_ALIGN static void h3fx_equipment_purposes(struct build *build)
{
	struct h3_cache *cache = h3fx.cache;
	long count = h3_cache_tag_count(cache), i, made = 0;
	char const *setting = getenv("HALO_H3_EQUIPMENT_FX");

	h3fx_tag_dump();
	if (setting && !atoi(setting))
		return;
	/* (their lens flares made - h3fx_lens_for: only while build is set) */
	h3fx.build = build;
	for (i = 0; i < count; i++)
	{
		struct h3_cache_tag t;
		char const *name;
		long attachment_count, mine_count, k;
		unsigned long attachments, mine;
		long effects[9], blast;
		int effect_count = 0, attachment_effects;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'eqip' || !t.address || !(name = h3_cache_tag_name(cache, i)) ||
			strncmp(name, "objects\\equipment\\", 18))
		{
			continue;
		}
		if (h3_cache_block(cache, t.address + 0xBC, 0x20, &attachment_count, &attachments))
		{
			for (k = 0; k < attachment_count && effect_count < 6; k++)
			{
				if (h3_cache_read32(cache, attachments + 0x20 * (unsigned long)k) == 'effe')
					effects[effect_count++] = h3_cache_reference(cache, attachments + 0x20 * (unsigned long)k);
			}
		}
		attachment_effects = effect_count;
		/* (its attached lights and lens flares: effects of their own) */
		if (h3_cache_block(cache, t.address + 0xBC, 0x20, &attachment_count, &attachments))
		{
			float lasts = h3_cache_readf(cache, t.address + 0x18C);

			if (h3_cache_block(cache, t.address + 0x1C8, 0x30, &mine_count, &mine) && mine_count > 0 && h3_cache_readf(cache, mine + 0x24) > 0.0f)
				lasts = h3_cache_readf(cache, mine + 0x24);
			for (k = 0; k < attachment_count; k++)
			{
				unsigned long a = attachments + 0x20 * (unsigned long)k, group = h3_cache_read32(cache, a);
				short effect;

				if (group != 'ligh' && group != 'lens')
					continue;
				effect = h3fx_attachment_effect(build, name, k, group, h3_cache_reference(cache, a), h3_cache_read32(cache, a + 0x10), lasts);
				if (effect != NONE)
				{
					h2fx_target_add(_h2fx_target_named, 0, "", 0, effect);
					made++;
				}
			}
		}
		if (h3_cache_read32(cache, t.address + 0x70) == 'effe')
			effects[effect_count++] = h3_cache_reference(cache, t.address + 0x70);
		/* (its model's shield depleted and recharging effects - hlmt 0x88 new damage info, 0xA4 each:
		0x48, 0x58 -, the deployable cover's fx\shield_collapse and fx\shield_recharge; h3_equipment.c plays
		them as its shield goes down and comes back) */
		{
			struct h3_cache_tag model;
			long info_count;
			unsigned long info;
			int r;

			if (h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &model) && model.address &&
				h3_cache_block(cache, model.address + 0x88, 0xA4, &info_count, &info) && info_count > 0)
			{
				for (r = 0; r < 2 && effect_count < 7; r++)
				{
					if (h3_cache_read32(cache, info + (r ? 0x58 : 0x48)) == 'effe')
						effects[effect_count++] = h3_cache_reference(cache, info + (r ? 0x58 : 0x48));
				}
			}
		}
		if (h3_cache_block(cache, t.address + 0x1C8, 0x30, &mine_count, &mine) && mine_count > 0 && h3_cache_read32(cache, mine) == 'effe')
			effects[effect_count++] = h3_cache_reference(cache, mine);
		/* (its end - the trip mine's and power drainer's explosions, the
		bubble's collapse: their mine block names no effect - by name beside
		it: <its folder>\fx\detonation, else \fx\transition; h3_equipment.c's
		h3e_end_effect_name) */
		{
			char path[192], *slash;
			long end;

			snprintf(path, sizeof(path), "%s", name);
			slash = strrchr(path, '\\');
			if (slash && (size_t)(slash - path) + 20 < sizeof(path))
			{
				snprintf(slash, sizeof(path) - (size_t)(slash - path), "\\fx\\detonation");
				end = h3_cache_find_tag(cache, 'effe', path);
				if (end == NONE)
				{
					snprintf(slash, sizeof(path) - (size_t)(slash - path), "\\fx\\transition");
					end = h3_cache_find_tag(cache, 'effe', path);
				}
				if (end != NONE && effect_count < 8)
					effects[effect_count++] = end;
			}
		}
		/* (the blast its device ends in: h3_equipment.c plays it) */
		blast = h3_equipment_blast(cache, h3_cache_reference(cache, t.address + 0x34));
		if (blast != NONE)
			effects[effect_count++] = blast;
		for (k = 0; k < effect_count; k++)
		{
			short effect = h3fx_effect_made(build, effects[k]);

			if (effect != NONE)
			{
				h2fx_target_add(_h2fx_target_named, 0, "", 0, effect);
				made++;
			}
			if (h3fx.debug)
				platform_log("h3 effects: equipment %s: effect %s: %s", name, h3_cache_tag_name(cache, effects[k]),
					effect != NONE ? h2fx.effects[effect].name : "none of it drawn");
			/* (one that loops - its loop start past its first event: the grav
			lift's beam -: its loop alone too, "h3\\<name> loop", which
			h3_equipment.c plays again as it ends: an effect played at an
			object's markers plays once) */
			if (effect != NONE && k < attachment_effects)
			{
				struct h3_cache_tag e;
				short loop = NONE, again;

				if (h3_cache_tag_get(cache, effects[k], &e) && e.address)
					loop = h3_cache_read16(cache, e.address + H3FXT_EFFE_LOOP_START);
				if (loop > 0)
				{
					h3fx.first_event = loop;
					again = h3fx_effect_made(build, effects[k]);
					h3fx.first_event = 0;
					if (again != NONE)
					{
						h2fx_target_add(_h2fx_target_named, 0, "", 0, again);
						made++;
					}
					if (h3fx.debug)
						platform_log("h3 effects: equipment %s: effect %s's loop (from event %d): %s", name, h3_cache_tag_name(cache, effects[k]),
							(int)loop, again != NONE ? h2fx.effects[again].name : "none of it drawn");
				}
			}
		}
	}
	if (made)
		platform_log("h3 effects: %ld of the equipment's effects made", made);
}

/* the scenario's effect scenery (its placements 0x1B0, 0x54 each: its palette's index 0, its name's index 2, flags 4 -
1 not placed by itself: a script makes it; 8 never placed -, position 8, yaw, pitch and roll 0x14, its editor folder
0x42; its palette 0x1BC, 0x10 each): an object with no model, whose attached effects (the tag's attachments 0xBC, 0x20
each: the reference first) run where it stands, along its up. The effect's loop alone, played again as it ends
(h3_equipment.c). One a script makes waits for the script's object_create of its name or its folder
(h3_level_effects_scripted). HALO_H3_FX_SCRIPTED_SCENERY=0: those left out, as before.
Then the scenario's scenery (placements 0xB4, 0xB4 each, the same first words; palette 0xC0, 0x10 each - this
engine's layout: a 360 file stores both blocks 8 later and its palette 0x30 each, which read here gave every
scenery another's tag) whose tag attaches an effect at no marker - its origin: Valhalla's waterfall's foot, middle
and top (their spray and mist, line emitters 0.75..2 wu), its man cannons' and tower's pulses - the same way; this
engine made only effect scenery's, so those never played. HALO_H3_FX_SCENERY_EFFECTS=0: left out, as before. (Not on ODST's files.)
Halo 3: ODST's scenario has both blocks 0x34 later, and its attachments are 0x24 each, a flags word before the
reference (Assembly's ODSTMCC plugins, checked against the maps: the hub's 161 placements, all made by scripts,
folder by folder) */
H2_ALIGN static void h3fx_scenery_purposes(struct build *build)
{
	struct h3_cache *cache = h3fx.cache;
	long placement_count, palette_count, attachment_count, i, k, placed = 0, waiting = 0, pass;
	unsigned long placements, palette, attachments;
	unsigned long later = h3fxt_odst() ? 0x34 : 0, attachment_size = h3fxt_odst() ? 0x24 : 0x20;
	unsigned long attachment_reference = h3fxt_odst() ? 4 : 0;
	boolean scripted_wanted = h3fx_knob("HALO_H3_FX_SCRIPTED_SCENERY");
	/* (a test's, HALO_H3_FX_SCRIPTED_SCENERY=2: those played from the level's start, whatever the scripts do) */
	boolean scripted_at_once = getenv("HALO_H3_FX_SCRIPTED_SCENERY") && atoi(getenv("HALO_H3_FX_SCRIPTED_SCENERY")) == 2;
	struct h3_cache_tag scenario;
	/* (effect scenery, then scenery: their placements' block, its entry's size, the palette's block and entry, the group) */
	static const struct { unsigned long placements, size, palette, entry, group; } kinds[2] =
	{
		{ 0x1B0, 0x54, 0x1BC, 0x10, 'efsc' },
		{ 0xB4, 0xB4, 0xC0, 0x10, 'scen' },
	};

	h3_level_effects_clear();
	if (!h3fx_knob("HALO_H3_LEVEL_FX") || !h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'scnr', NULL), &scenario))
		return;
	for (pass = 0; pass < 2; pass++)
	{
		if (pass == 1 && (h3fxt_odst() || !h3fx_knob("HALO_H3_FX_SCENERY_EFFECTS")))
			break;
		if (!h3_cache_block(cache, scenario.address + kinds[pass].placements + (pass == 0 ? later : 0), kinds[pass].size, &placement_count, &placements) ||
			!h3_cache_block(cache, scenario.address + kinds[pass].palette + (pass == 0 ? later : 0), kinds[pass].entry, &palette_count, &palette))
		{
			continue;
		}
		for (i = 0; i < placement_count; i++)
		{
			unsigned long at = placements + kinds[pass].size * (unsigned long)i;
			long kind = h3_cache_read16(cache, at), object;
			unsigned long placement_flags = h3_cache_read32(cache, at + 4);
			boolean scripted = (placement_flags & 9) == 1;
			float point[3], angles[3], up[3];
			struct h3_cache_tag t;

			if (h3fx.debug && pass == 0)
				platform_log("h3 effects: effect scenery %ld of %ld: kind %ld of %ld, flags %08lx", i, placement_count, kind, palette_count,
					(unsigned long)h3_cache_read32(cache, at + 4));
			/* (a scenery a script makes is left out: its folder's place in the larger entry is not known) */
			if (kind < 0 || kind >= palette_count || ((placement_flags & 9) && !(scripted && scripted_wanted && pass == 0)))
				continue;
			object = h3_cache_reference(cache, palette + kinds[pass].entry * (unsigned long)kind);
			if (object == NONE || !h3_cache_tag_get(cache, object, &t) || t.group_tag != kinds[pass].group ||
				!h3_cache_block(cache, t.address + 0xBC, attachment_size, &attachment_count, &attachments))
			{
				continue;
			}
			for (k = 0; k < 3; k++)
			{
				point[k] = h3_cache_readf(cache, at + 8 + 4 * (unsigned long)k);
				angles[k] = h3_cache_readf(cache, at + 0x14 + 4 * (unsigned long)k);
			}
			up[0] = -cosf(angles[0]) * sinf(angles[1]) * cosf(angles[2]) + sinf(angles[0]) * sinf(angles[2]);
			up[1] = -sinf(angles[0]) * sinf(angles[1]) * cosf(angles[2]) - cosf(angles[0]) * sinf(angles[2]);
			up[2] = cosf(angles[1]) * cosf(angles[2]);
			for (k = 0; k < attachment_count; k++)
			{
				unsigned long a = attachments + attachment_size * (unsigned long)k + attachment_reference;
				long tag = h3_cache_reference(cache, a);
				struct h3_cache_tag e;
				short effect, loop;

				if (h3_cache_read32(cache, a) != 'effe' || tag == NONE || !h3_cache_tag_get(cache, tag, &e) || !e.address)
					continue;
				/* (a scenery's: only one at its origin - no marker named) */
				if (pass == 1 && h3_cache_read32(cache, a + 0x10) != 0)
					continue;
				loop = h3_cache_read16(cache, e.address + H3FXT_EFFE_LOOP_START);
				h3fx.first_event = loop > 0 ? loop : 0;
				effect = h3fx_effect_made(build, tag);
				h3fx.first_event = 0;
				if (h3fx.debug)
					platform_log("h3 effects: %s %ld at %.2f %.2f %.2f up %.2f %.2f %.2f: %s: %s", pass == 0 ? "effect scenery" : "scenery", i,
						point[0], point[1], point[2], up[0], up[1], up[2], h3_cache_tag_name(cache, tag), effect != NONE ? h2fx.effects[effect].name : "none of it drawn");
				if (effect == NONE)
					continue;
				h2fx_target_add(_h2fx_target_named, 0, "", 0, effect);
				if (scripted && !scripted_at_once)
				{
					h3_level_effect_add_scripted(h2fx.effects[effect].name, point, up, h3_cache_read16(cache, at + 2), h3_cache_read16(cache, at + 0x42));
					waiting++;
				}
				else
					h3_level_effect_add(h2fx.effects[effect].name, point, up);
				placed++;
			}
		}
	}
	if (placed)
		platform_log("h3 effects: %ld of the level's effect scenery made (%ld of them for the scripts to make)", placed, waiting);
}

/* a dated decal as an effect that loops: its base map's frame of the day a sprite lying across the effect's
forward, the decal's radius either way, alpha blended, made again each tick the loop runs and one tick's alone alive
(h3fx_system_emitter's one generation). Halo 3 projects a decal onto whatever is under it; this engine's decals lie
on the level's own surfaces only, and both of Valhalla's dated ones are on instances it draws as objects - so a
flat sprite stands in, right on a flat wall and a flat patch on a curved rock. STAND-IN: not lit by the level's
light as Halo 3's decal is (drawn before its lighting) */
H2_ALIGN static short h3fx_dated_decal_effect(struct build *build, long tag, unsigned long entry)
{
	struct h3_cache *cache = h3fx.cache;
	struct h2fx_effect *e;
	struct h2fx_emitter *m;
	struct h3fx_light light;
	float white[3] = { 1.0f, 1.0f, 1.0f }, radius = h3_cache_readf(cache, entry + 0x48), gain;
	long frames = 0, frame, base = h3fx_rm_bitmap(entry + 8, "base_map"), i;
	char name[sizeof(e->name)];
	char const *blend_name = "";
	short sheet, blend = H3FX_BLEND_ALPHA_BLEND;

	snprintf(name, sizeof(name), "h3\\%s dated", tag_short_name(h3_cache_tag_name(cache, tag)));
	for (i = 0; i < h2fx.effect_count; i++)
	{
		if (!strcmp(h2fx.effects[i].name, name))
			return (short)i;
	}
	if (base == NONE || !h3fx1_decal_holiday(entry + 8, &frames) ||
		!h2fx_room((void **)&h2fx.effects, &h2fx.effect_capacity, h2fx.effect_count, 16, h2fx_maximum_effects(), sizeof(*h2fx.effects)))
	{
		return NONE;
	}
	frame = h3fx1_holiday_frame(frames);
	/* (its blend mode's: additive on Valhalla's - the message's light added over the wall -, else alpha blended) */
	h3fx_rm_option(entry + 8, "blend_mode", &blend_name);
	if (!strcmp(blend_name, "additive"))
		blend = H3FX_BLEND_ADDITIVE;
	h3fx_sheet_image = frame;
	sheet = h3fx_sheet_for(build, base, NONE, NONE, H3FX_ALBEDO_DIFFUSE, blend, 0.5f, 0.0f);
	h3fx_sheet_image = 0;
	platform_log("h3 effects: dated decal %s: its base map %s's frame by the \"holiday\" input: %ld of %ld (sheet %d, blend '%s')",
		h3_cache_tag_name(cache, tag), h3_cache_tag_name(cache, base), frame, frames, (int)sheet, blend_name);
	if (sheet == NONE)
		return NONE;
	if (!(radius > 0.0f) || radius > 50.0f)
		radius = 0.3f;
	e = &h2fx.effects[h2fx.effect_count];
	memset(e, 0, sizeof(*e));
	snprintf(e->name, sizeof(e->name), "%s", name);
	e->first_emitter = h2fx.emitter_count;
	e->first_part = h2fx.part_count;
	e->loop_start = 0;
	e->events[0].duration[0] = e->events[0].duration[1] = 1.0f / 30.0f;
	e->events[0].acceleration_location[0] = e->events[0].acceleration_location[1] = NONE;
	e->event_count = 1;
	h2fx_location(e, "");
	e->has_lights = e->has_decals = TRUE;
	memset(&light, 0, sizeof(light));
	light.layers = 1;
	m = h3fx_system_emitter(0, tag, sheet, blend, 0, 0, 0.1f, white, 1.0f, 1.0f, &light);
	if (!m)
		return NONE;
	m->one_generation = TRUE;
	m->environment = m->disposition = m->camera_mode = 0;
	m->layers = 1;
	m->soft_add = FALSE;
	/* (across its direction, the effect's forward; no turn of its own) */
	m->orientation = 2;
	m->spins = FALSE;
	m->velocity[0] = m->velocity[1] = 0.001f;
	m->radius[0] = m->radius[1] = radius;
	/* (HALO_H3_DATE_DECAL_LIGHT=n: its colours times n - a test) */
	gain = getenv("HALO_H3_DATE_DECAL_LIGHT") ? (float)atof(getenv("HALO_H3_DATE_DECAL_LIGHT")) : 1.0f;
	for (i = 0; i < H2_PARTICLE_STYLE_SAMPLES; i++)
	{
		int c;

		m->style.alpha[i] = 1.0f;
		for (c = 0; c < 3; c++)
			m->style.color[i][c] = h2fx_clamp01(gain);
	}
	h2fx.emitter_count++;
	e = &h2fx.effects[h2fx.effect_count];
	e->emitter_count = 1;
	return (short)h2fx.effect_count++;
}

/* the scenario's placed decals (0x348, 0x24 each: its palette's index 0, a rotation 4 - i j k w -, its place 0x14,
a scale 0x20; the palette 0x354, a decal system each) whose frame the "holiday" input picks: each an effect of
the level's own (h3_level_effect_add: played where it is, for as long as the level is) at its place, a little off
the surface, along the rotation's third axis - the way the surface faces at both of Valhalla's. The other placed
decals are not drawn yet: these alone. HALO_H3_DATE_DECALS=0: none */
H2_ALIGN static void h3fx_level_decals(struct build *build)
{
	struct h3_cache *cache = h3fx.cache;
	long placement_count, palette_count, i, placed = 0;
	unsigned long placements, palette;
	struct h3_cache_tag scenario;

	if (!h3fx_knob("HALO_H3_DATE_DECALS") || !h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'scnr', NULL), &scenario) ||
		!h3_cache_block(cache, scenario.address + 0x348, 0x24, &placement_count, &placements) ||
		!h3_cache_block(cache, scenario.address + 0x354, 0x10, &palette_count, &palette))
	{
		return;
	}
	for (i = 0; i < placement_count; i++)
	{
		unsigned long at = placements + 0x24 * (unsigned long)i, entries;
		long kind = h3_cache_read16(cache, at), tag, entry_count, frames = 0;
		struct h3_cache_tag t;
		float point[3], q[4], axis[3], into[3], off = getenv("HALO_H3_DATE_DECAL_OFF") ? (float)atof(getenv("HALO_H3_DATE_DECAL_OFF")) : 0.02f;
		short effect;
		int k;

		if (kind < 0 || kind >= palette_count)
			continue;
		tag = h3_cache_reference(cache, palette + 0x10 * (unsigned long)kind);
		if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'decs' || !t.address ||
			!h3_cache_block(cache, t.address + 0x14, 0x74, &entry_count, &entries) || entry_count < 1 ||
			!h3fx1_decal_holiday(entries + 8, &frames))
		{
			continue;
		}
		effect = h3fx_dated_decal_effect(build, tag, entries);
		if (effect == NONE)
			continue;
		for (k = 0; k < 4; k++)
			q[k] = h3_cache_readf(cache, at + 4 + 4 * (unsigned long)k);
		for (k = 0; k < 3; k++)
			point[k] = h3_cache_readf(cache, at + 0x14 + 4 * (unsigned long)k);
		/* (the rotation's third axis: the quaternion turning 0 0 1) */
		axis[0] = 2.0f * (q[0] * q[2] + q[3] * q[1]);
		axis[1] = 2.0f * (q[1] * q[2] - q[3] * q[0]);
		axis[2] = 1.0f - 2.0f * (q[0] * q[0] + q[1] * q[1]);
		for (k = 0; k < 3; k++)
			point[k] += off * axis[k];
		/* (the effect's forward into the surface: this engine's sprite across a direction reads the right way round
		from behind that direction - facing out, the message was mirrored) */
		for (k = 0; k < 3; k++)
			into[k] = -axis[k];
		h2fx_target_add(_h2fx_target_named, 0, "", 0, effect);
		h3_level_effect_add(h2fx.effects[effect].name, point, into);
		platform_log("h3 effects: placed decal %ld: %s at %.2f %.2f %.2f, rotation %.3f %.3f %.3f %.3f, facing %.2f %.2f %.2f: %s",
			i, h3_cache_tag_name(cache, tag), point[0], point[1], point[2], q[0], q[1], q[2], q[3], axis[0], axis[1], axis[2],
			h2fx.effects[effect].name);
		placed++;
	}
	if (placed)
		platform_log("h3 effects: %ld of the level's %ld placed decals drawn (those of a date)", placed, placement_count);
}

/* (h3-fx1) an effect of nothing (one event, no particles, no lights or decals of its own) made in a place
whose stand-in's particles, lights and decals go and its sounds stay: a Halo 3 weapon's charging effect */
H2_ALIGN static short h3fx1_empty_effect(char const *name)
{
	struct h2fx_effect *e;
	long i;

	for (i = 0; i < h2fx.effect_count; i++)
	{
		if (!strcmp(h2fx.effects[i].name, name))
			return (short)i;
	}
	if (!h2fx_room((void **)&h2fx.effects, &h2fx.effect_capacity, h2fx.effect_count, 16, h2fx_maximum_effects(), sizeof(*h2fx.effects)))
		return NONE;
	e = &h2fx.effects[h2fx.effect_count];
	memset(e, 0, sizeof(*e));
	snprintf(e->name, sizeof(e->name), "%s", name);
	e->first_emitter = h2fx.emitter_count;
	e->first_part = h2fx.part_count;
	e->loop_start = NONE;
	e->events[0].duration[0] = e->events[0].duration[1] = 0.0f;
	e->events[0].acceleration_location[0] = e->events[0].acceleration_location[1] = NONE;
	e->event_count = 1;
	h2fx_location(e, "");
	e->has_lights = e->has_decals = TRUE;
	return (short)h2fx.effect_count++;
}

/* (HALO_H3_FX1_LASER) two made effects as one, played together: a's events, and b's systems and parts in
a's events of the same index (the last past them), b's locations by name - the Spartan laser's discharge: its
shot's flash, lights and glow (fx\firing) and its primary barrel's red beam (fx\firing_tracer), which Halo 3
fires with it (its beam and tracer systems) */
H2_ALIGN static short h3fx1_effects_merged(short a, short b, char const *name)
{
	struct h2fx_effect *c, *ea, *eb;
	long k;

	if (a == NONE || b == NONE ||
		!h2fx_room((void **)&h2fx.effects, &h2fx.effect_capacity, h2fx.effect_count, 16, h2fx_maximum_effects(), sizeof(*h2fx.effects)))
		return a != NONE ? a : b;
	c = &h2fx.effects[h2fx.effect_count];
	*c = h2fx.effects[a];
	ea = &h2fx.effects[a];
	eb = &h2fx.effects[b];
	snprintf(c->name, sizeof(c->name), "%s", name);
	c->source_count = 0;
	c->first_emitter = h2fx.emitter_count;
	c->first_part = h2fx.part_count;
	c->emitter_count = c->part_count = 0;
	for (k = 0; k < ea->emitter_count + eb->emitter_count; k++)
	{
		struct h2fx_emitter *m;
		boolean from_b = k >= ea->emitter_count;
		long source = from_b ? eb->first_emitter + k - ea->emitter_count : ea->first_emitter + k;

		if (!h2fx_room((void **)&h2fx.emitters, &h2fx.emitter_capacity, h2fx.emitter_count, 64, H2FX_MAXIMUM_EMITTERS, sizeof(*h2fx.emitters)))
			break;
		/* (h2fx_room may move the effects) */
		c = &h2fx.effects[h2fx.effect_count];
		ea = &h2fx.effects[a];
		eb = &h2fx.effects[b];
		m = &h2fx.emitters[h2fx.emitter_count];
		*m = h2fx.emitters[source];
		m->effect = (short)h2fx.effect_count;
		if (from_b)
		{
			if (m->event >= c->event_count)
				m->event = (short)(c->event_count - 1);
			m->location = h2fx_location(c, m->location >= 0 && m->location < eb->location_count ? eb->locations[m->location] : "");
		}
		h2fx.emitter_count++;
		c->emitter_count++;
	}
	for (k = 0; k < ea->part_count + eb->part_count; k++)
	{
		struct h2fx_part *o;
		boolean from_b = k >= ea->part_count;
		long source = from_b ? eb->first_part + k - ea->part_count : ea->first_part + k;

		if (!h2fx_room((void **)&h2fx.parts, &h2fx.part_capacity, h2fx.part_count, 32, 2048, sizeof(*h2fx.parts)))
			break;
		c = &h2fx.effects[h2fx.effect_count];
		ea = &h2fx.effects[a];
		eb = &h2fx.effects[b];
		o = &h2fx.parts[h2fx.part_count];
		*o = h2fx.parts[source];
		if (from_b)
		{
			if (o->event >= c->event_count)
				o->event = (short)(c->event_count - 1);
			o->location = h2fx_location(c, o->location >= 0 && o->location < eb->location_count ? eb->locations[o->location] : "");
		}
		h2fx.part_count++;
		c->part_count++;
	}
	c->has_lights = ea->has_lights || eb->has_lights;
	c->has_decals = ea->has_decals || eb->has_decals;
	platform_log("h3 fx1: %s: %s with %s (%ld emitters, %ld parts)", name, ea->name, eb->name, c->emitter_count, c->part_count);
	return (short)h2fx.effect_count++;
}

/* "the stand-in's lights, lens flares and light volumes dropped" on this engine's object named name;
kind 2: its lens flares and light volumes alone, its lights kept */
H2_ALIGN static void h3fx1_strip(struct build *build, char const *name, unsigned long group, int kind)
{
	long before = h2fx.target_count;

	h2fx_attachment_add(build, NONE, name, group, NONE, NONE, NONE, NONE, "", "");
	if (h2fx.target_count > before)
		h2fx.targets[before].strip = (boolean)kind;
}

/* a made Halo 3 weapon's projectile (h3fx_projectile_purposes) with its own lights:
the stand-in's lights dropped only where Halo 3's were made - a plasma rifle's or plasma pistol's bolt, which has none
of its own (a light volume only: it glows), keeps the stand-in's light and still lights the walls it passes; its lens flares
and light volumes dropped as before */
H2_ALIGN static void h3fx1_weapon_projectile(struct build *build, long tag, char const *name)
{
	h3fx1_projectile_lights_wanted = TRUE;
	h3fx1_projectile_lights_made = 0;
	h3fx1_projectile_glows = FALSE;
	h3fx_projectile_purposes(build, tag, name);
	h3fx1_projectile_lights_wanted = FALSE;
	/* (the stand-in's light kept only for a glowing bolt with no light of its own - not for the laser's beams, whose
	stand-in's light is the kit plasma pistol's green) */
	if (h3fx1_projectile_lights_made > 0 || !h3fx1_projectile_glows || !(getenv("HALO_H3_FX1_GLOW_STANDIN_LIGHT") &&
		atoi(getenv("HALO_H3_FX1_GLOW_STANDIN_LIGHT"))) || !h3fx1_on("HALO_H3_FX1_PROJECTILE_LIGHTS") ||
		(getenv("HALO_H3_FX1_STRIP_ALWAYS") && atoi(getenv("HALO_H3_FX1_STRIP_ALWAYS"))))
		h3fx1_strip(build, name, 'proj', 1);
	else
	{
		h3fx1_strip(build, name, 'proj', 2);
		platform_log("h3 fx1: %s: no light of Halo 3's own: the stand-in's lights kept", name);
	}
}

/* (HALO_H3_FX1_WEAPONS) a made Halo 3 weapon's own look in place of its stand-in's,
its weap at address (Halo 3's, the MCC layout): its object attachments (obje 0xBC, 0x20 each: the type at
0, its marker's sid 0x10, its primary scale's 0x18) - the charge's glow effect, light and lens flare by the weapon's
charge, its firing light by its illumination; a flashlight's not (this engine's weapons have none), a looping
sound's not (the stand-in's kept) -, its triggers' charging effects nothing of the stand-in's (its sound kept), its
second barrel's firing effect on the second trigger and its projectile's attachments, detonation and impacts on
the second projectile, and the stand-in's lights dropped from the weapon and its projectiles */
H2_ALIGN static void h3fx1_weapon_purposes(struct build *build, struct h2w_weapon const *w, unsigned long address)
{
	struct h3_cache *cache = h3fx.cache;
	char name[160], other[176];
	long count, k, barrel_count;
	unsigned long attachments, barrels, triggers;
	short secondary = NONE;
	long own_made = 0;

	if (!h3fx1_on("HALO_H3_FX1_WEAPONS"))
		return;
	snprintf(name, sizeof(name), "h2\\weapons\\%s", w->name);
	/* (the projectile's strip: h3fx_purposes, with its own lights) */
	h3fx.build = build;
	if (h3_cache_block(cache, address + 0xBC, 0x20, &count, &attachments))
	{
		for (k = 0; k < count; k++)
		{
			unsigned long a = attachments + 0x20 * (unsigned long)k, group = h3_cache_read32(cache, a);
			long tag = h3_cache_reference(cache, a);
			char marker[64], scale_name[64], *c;
			char const *scale;
			short effect = NONE, light = NONE;

			snprintf(marker, sizeof(marker), "%s", h3_cache_string(cache, h3_cache_read32(cache, a + 0x10)));
			for (c = marker; *c; c++)
			{
				if (*c == '_')
					*c = ' ';
			}
			snprintf(scale_name, sizeof(scale_name), "%s", h3_cache_string(cache, h3_cache_read32(cache, a + 0x18)));
			if (strstr(scale_name, "flashlight"))
				scale = NULL;
			else if (!strcmp(scale_name, "illumination"))
				scale = "h3w:illumination";
			else if (strstr(scale_name, "charged"))
				scale = "h3w:charged";
			else if (!scale_name[0])
				scale = "h3w:on";
			else
				scale = w->h3 && w->h3->charges ? "h3w:charged" : NULL;
			/* (HALO_H3_FX1_ALWAYS_ON=1: every one on while the weapon exists - tests) */
			if (scale && getenv("HALO_H3_FX1_ALWAYS_ON"))
				scale = "h3w:on";
			/* (HALO_H3_FX1_ATTACH_SKIP=ligh,effe,lens: those kinds left out - tests) */
			if (getenv("HALO_H3_FX1_ATTACH_SKIP"))
			{
				char kind[5];

				snprintf(kind, sizeof(kind), "%c%c%c%c", (int)(group >> 24 & 255), (int)(group >> 16 & 255), (int)(group >> 8 & 255),
					(int)(group & 255));
				if (strstr(getenv("HALO_H3_FX1_ATTACH_SKIP"), kind))
					scale = NULL;
			}
			if (scale && group == 'ligh')
				light = h3fx1_held_light(tag);   /* (a copy of its own: on while attached) */
			else if (scale && group == 'lens')
				light = h3fx_lens_light_for(tag, 0.0f);
			else if (scale && group == 'effe')
				effect = h3fx_effect_made(build, tag);
			platform_log("h3 fx1: %s: attachment %ld %c%c%c%c %s at '%s' by '%s': %s", name, k, (int)(group >> 24 & 255), (int)(group >> 16 & 255),
				(int)(group >> 8 & 255), (int)(group & 255), h3_cache_tag_name(cache, tag), marker, scale_name,
				light != NONE || effect != NONE ? scale : "left out");
			if (light != NONE || effect != NONE)
			{
				h2fx_attachment_add(build, NONE, name, 'weap', effect, NONE, light, NONE, marker, scale);
				own_made++;
			}
		}
	}
	/* (the stand-in's lights, lens flares and light volumes dropped only where Halo 3's
	own were put on - the Sentinel beam, with none, keeps the stand-in's. HALO_H3_FX1_STRIP_ALWAYS=1: always dropped, as before) */
	if (own_made > 0 || (getenv("HALO_H3_FX1_STRIP_ALWAYS") && atoi(getenv("HALO_H3_FX1_STRIP_ALWAYS"))))
		h3fx1_strip(build, name, 'weap', 1);
	else
		platform_log("h3 fx1: %s: none of Halo 3's own attachments made: the stand-in's lights kept", name);
	/* its triggers' charging effects: none of the stand-in's (Halo 3's charge is its attachments) */
	if (w->h3 && w->h3->charges)
	{
		short empty = h3fx1_empty_effect("h3\\fx1 nothing");

		for (k = 0; k < 2; k++)
			h2fx_target_add(_h2fx_target_weapon_charging, (short)k, name, 'weap', empty);
	}
	/* its second barrel (the trigger's secondary: the charged bolt, the laser's beam) on the second trigger */
	if (h3_cache_block(cache, address + H3W_WEAP_TRIGGERS_H3, H3W_TRIGGER_SIZE, &count, &triggers) && count > 0)
		secondary = h3_cache_read16(cache, triggers + H3W_TRIGGER_SECONDARY_BARREL);
	if (w->second_barrel_index != NONE && secondary >= 0 &&
		h3_cache_block(cache, address + H3W_WEAP_BARRELS_H3, H3W_BARREL_SIZE, &barrel_count, &barrels) && secondary < barrel_count)
	{
		unsigned long b = barrels + H3W_BARREL_SIZE * (unsigned long)secondary, effects;
		long effect_count;
		short firing = NONE;

		if (h3_cache_block(cache, b + H3W_FIRING_EFFECTS, H3W_FIRING_EFFECT_SIZE, &effect_count, &effects) && effect_count > 0)
			firing = h3fx_effect_made(build, h3_cache_reference(cache, effects + 4));
		/* (HALO_H3_FX1_LASER: a charge weapon whose primary barrel fires no shot - the laser's aiming tracer
		- fires that barrel's effect, its red beam, with the discharge: both on the second trigger, as one) */
		if (h3fx1_on("HALO_H3_FX1_LASER") && w->h3 && w->h3->charges && w->h3->fires_nothing[0] && firing != NONE)
		{
			unsigned long first_barrel = barrels + H3W_BARREL_SIZE * (unsigned long)(w->barrel_index >= 0 && w->barrel_index < barrel_count ?
				w->barrel_index : 0), first_effects;
			long first_count;

			if (h3_cache_block(cache, first_barrel + H3W_FIRING_EFFECTS, H3W_FIRING_EFFECT_SIZE, &first_count, &first_effects) &&
				first_count > 0)
			{
				char merged[160];

				snprintf(merged, sizeof(merged), "h3\\%s discharge", w->name);
				firing = h3fx1_effects_merged(firing, h3fx_effect_made(build, h3_cache_reference(cache, first_effects + 4)), merged);
			}
		}
		platform_log("h3 fx1: %s: second barrel %d: firing effect %s: %s; projectile %s", name, (int)secondary,
			effect_count > 0 ? h3_cache_tag_name(cache, h3_cache_reference(cache, effects + 4)) : "none",
			firing != NONE ? "made" : "nothing of it drawn (the stand-in's particles and lights dropped)",
			h3_cache_tag_name(cache, h3_cache_reference(cache, b + H3W_BARREL_PROJECTILE)));
		h2fx_target_add(_h2fx_target_weapon_firing, 1, name, 'weap', firing != NONE ? firing : h3fx1_empty_effect("h3\\fx1 nothing"));
		snprintf(other, sizeof(other), "%s bullet 2", name);
		h3fx1_weapon_projectile(build, h3_cache_reference(cache, b + H3W_BARREL_PROJECTILE), other);
	}
	h3fx.build = NULL;
}

/* ---------- private code: the powerups' ball */

/* A Halo 3 powerup is a ball of plasma (a halogram: two noise maps sliding over each other, bright where they meet, in
three colours of three thinnesses, its rim and its middle tinted apart) round its core's effect, over its model's fins.
This engine's models have no such material: the ball is drawn as a sprite facing the viewer, a sheet of its looks at
H3FX_BALL_FRAMES moments baked from the material's own maps and values, one fading into the next. */
enum { H3FX_BALL_FRAMES = 16, H3FX_BALL_SIDE = 128 };   /* (4 x 4, a square sheet: a sprite's shape is its share of the sheet's) */

/* a map's channel that varies: its alpha, or its red where its alpha is one value */
H2_ALIGN static int h3fx_ball_channel(unsigned char const *pixels, unsigned long count)
{
	unsigned char low = 255, high = 0;
	unsigned long i;

	for (i = 0; i < count; i++)
	{
		if (pixels[4 * i + 3] < low)
			low = pixels[4 * i + 3];
		if (pixels[4 * i + 3] > high)
			high = pixels[4 * i + 3];
	}
	return high > low + 8 ? 3 : 0;
}

/* a map's value at a place, repeated past its edges, between its four nearest texels */
H2_ALIGN static float h3fx_ball_sample(unsigned char const *pixels, unsigned long w, unsigned long h, int channel, float u, float v)
{
	float x = (u - floorf(u)) * (float)w - 0.5f, y = (v - floorf(v)) * (float)h - 0.5f;
	long x0 = (long)floorf(x), y0 = (long)floorf(y);
	float fx = x - (float)x0, fy = y - (float)y0;
	unsigned long xa = (unsigned long)(x0 + (long)w) % w, xb = (xa + 1) % w, ya = (unsigned long)(y0 + (long)h) % h, yb = (ya + 1) % h;
	float a = (float)pixels[4 * (ya * w + xa) + channel], b = (float)pixels[4 * (ya * w + xb) + channel];
	float c = (float)pixels[4 * (yb * w + xa) + channel], d = (float)pixels[4 * (yb * w + xb) + channel];

	return ((a + (b - a) * fx) * (1.0f - fy) + (c + (d - c) * fx) * fy) / 255.0f;
}

/* the ball's sheet (h2fx.sheets' index, NONE) for a plasma halogram; layers: how often it is drawn over itself */
H2_ALIGN static short h3fx_ball_sheet(struct build *build, long method, long *layers)
{
	static char const *const colour_names[3] = { "color_medium", "color_sharp", "color_wide" };
	static char const *const thinness_names[3] = { "thinness_medium", "thinness_sharp", "thinness_wide" };
	struct h3_cache *cache = h3fx.cache;
	struct h3_cache_tag t;
	long tags[3], made, i, j, k, x, y;
	unsigned char *pixels[3] = { NULL, NULL, NULL }, *rgba = NULL, *encoded = NULL;
	unsigned long widths[3], heights[3], w = 4 * H3FX_BALL_SIDE, h = 4 * H3FX_BALL_SIDE, encoded_size = 0;
	unsigned short format = 0, mipmaps = 0;
	float *light = NULL, colours[3][4], thin[3][4], intensity[4] = { 1, 1, 1, 1 }, scale_a[4] = { 1, 1, 0, 0 }, scale_b[4] = { 1, 1, 0, 0 };
	float edge[4] = { 1, 1, 1, 1 }, centre[4] = { 1, 1, 1, 1 }, power[4] = { 1, 1, 1, 1 }, most = 0.0f, fold, exposure, share;
	int channels[3];
	struct h2fx_sheet *s;
	short result = NONE;
	char path[160];

	if (method == NONE || !h3_cache_tag_get(cache, method, &t) || h2fx.sheet_count >= H2FX_MAXIMUM_SHEETS ||
		!h2fx_room((void **)&h2fx.sheets, &h2fx.sheet_capacity, h2fx.sheet_count, 8, H2FX_MAXIMUM_SHEETS, sizeof(*h2fx.sheets)))
		return NONE;
	tags[0] = h3fx_rm_bitmap(t.address, "noise_map_a");
	tags[1] = h3fx_rm_bitmap(t.address, "noise_map_b");
	tags[2] = h3fx_rm_bitmap(t.address, "alpha_mask_map");
	if (tags[0] == NONE || tags[1] == NONE)
		return NONE;
	h3_bitmaps_read_rgba(cache, tags, 3, pixels, widths, heights);
	light = malloc(3 * w * h * sizeof(*light));
	rgba = malloc(4 * w * h);
	if (!pixels[0] || !pixels[1] || !light || !rgba)
		goto done;
	for (i = 0; i < 3; i++)
	{
		channels[i] = pixels[i] ? h3fx_ball_channel(pixels[i], widths[i] * heights[i]) : 3;
		for (k = 0; k < 4; k++)
			colours[i][k] = 0.0f, thin[i][k] = 1.0f;
		h3_material_argument(cache, method, colour_names[i], colours[i]);
		h3_material_argument(cache, method, thinness_names[i], thin[i]);
	}
	h3_material_argument(cache, method, "self_illum_intensity", intensity);
	h3_material_argument(cache, method, "noise_map_a", scale_a);
	h3_material_argument(cache, method, "noise_map_b", scale_b);
	h3_material_argument(cache, method, "edge_fade_edge_tint", edge);
	h3_material_argument(cache, method, "edge_fade_center_tint", centre);
	h3_material_argument(cache, method, "edge_fade_power", power);
	exposure = h3fx1_bake_exposure > 0.0f ? h3fx1_bake_exposure : 1.0f;
	share = getenv("HALO_H3_FX_BALL_LIGHT") ? (float)atof(getenv("HALO_H3_FX_BALL_LIGHT")) : 1.0f;
	fold = getenv("HALO_H3_FX_BALL_THIN") ? (float)atof(getenv("HALO_H3_FX_BALL_THIN")) : 1.0f;
	memset(light, 0, 3 * w * h * sizeof(*light));
	for (k = 0; k < H3FX_BALL_FRAMES; k++)
	{
		float slide = ((float)k + 0.37f) / (float)H3FX_BALL_FRAMES;

		for (y = 0; y < H3FX_BALL_SIDE; y++)
		{
			for (x = 0; x < H3FX_BALL_SIDE; x++)
			{
				/* (the ball fills all but a texel or two of its frame) */
				float px = (((float)x + 0.5f) / (0.5f * H3FX_BALL_SIDE) - 1.0f) * 1.03f, py = (1.0f - ((float)y + 0.5f) / (0.5f * H3FX_BALL_SIDE)) * 1.03f;
				float out = px * px + py * py, facing, u, v, meet, tint, mask, *o;

				if (out >= 1.0f)
					continue;
				facing = sqrtf(1.0f - out);
				u = atan2f(px, facing) / 6.2831853f;
				v = 0.5f - asinf(py) / 3.1415927f;
				/* (bright where the two maps meet, the narrower the thinner: the engine's measured plasma shape, a band
				round the maps' meeting) */
				meet = 1.0f - fabsf(h3fx_ball_sample(pixels[0], widths[0], heights[0], channels[0], u * scale_a[0] + slide, v * scale_a[1]) -
					h3fx_ball_sample(pixels[1], widths[1], heights[1], channels[1], u * scale_b[0], v * scale_b[1] + slide));
				mask = pixels[2] ? h3fx_ball_sample(pixels[2], widths[2], heights[2], channels[2], u, v) : 1.0f;
				tint = powf(facing, power[0] > 0.0f ? power[0] : 1.0f);
				o = light + 3 * ((k / 4 * H3FX_BALL_SIDE + y) * (long)w + k % 4 * H3FX_BALL_SIDE + x);
				for (i = 0; i < 3; i++)
				{
					float sum = 0.0f;

					for (j = 0; j < 3; j++)
						sum += colours[j][i] * powf(meet, thin[j][0] * fold);
					/* (its last tenth softened: the ball's outline is not a cut edge) */
					o[i] = sum * mask * intensity[0] * exposure * share * (edge[i] + (centre[i] - edge[i]) * tint) * (facing < 0.3f ? facing / 0.3f : 1.0f);
					if (o[i] < 0.0f)
						o[i] = 0.0f;
					if (o[i] > most)
						most = o[i];
				}
			}
		}
	}
	*layers = (long)ceilf(h3fx_light_share(most, 3));
	if (*layers < 1)
		*layers = 1;
	if (*layers > h3fx_most_layers())
		*layers = h3fx_most_layers();
	for (i = 0; i < (long)(w * h); i++)
	{
		for (j = 0; j < 3; j++)
		{
			float value = 255.0f * h3fx_light_share(light[3 * i + j], 3) / (float)*layers + 0.5f;

			rgba[4 * i + j] = (unsigned char)(value > 255.0f ? 255.0f : value);
		}
		rgba[4 * i + 3] = 255;
	}
	platform_log("h3 effects: ball %s: maps %s %s %s (channels %d %d %d), scales %.2f %.2f, %.2f %.2f, thinness %.0f %.0f %.0f, intensity %.2f, rim "
		"%.2f %.2f %.2f, middle %.2f %.2f %.2f, power %.2f, light %.2f, %ld times", h3_cache_tag_name(cache, method), h3_cache_tag_name(cache, tags[0]),
		h3_cache_tag_name(cache, tags[1]), tags[2] != NONE ? h3_cache_tag_name(cache, tags[2]) : "none", channels[0], channels[1], channels[2],
		scale_a[0], scale_a[1], scale_b[0], scale_b[1], thin[0][0], thin[1][0], thin[2][0], intensity[0], edge[0], edge[1], edge[2], centre[0], centre[1],
		centre[2], power[0], most, *layers);
	if (getenv("HALO_H3_FX_SHEET_DUMP") && atoi(getenv("HALO_H3_FX_SHEET_DUMP")))
	{
		for (i = 0; i < 4; i++)
		{
			unsigned char const *dumped = i < 3 ? pixels[i] : rgba;
			char name[64];
			FILE *f;

			snprintf(name, sizeof(name), "fx-ball-%ld-%ld.pam", h2fx.sheet_count, i);
			if (dumped && (f = fopen(name, "wb")) != NULL)
			{
				fprintf(f, "P7\nWIDTH %lu\nHEIGHT %lu\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", i < 3 ? widths[i] : w, i < 3 ? heights[i] : h);
				fwrite(dumped, 4, i < 3 ? widths[i] * heights[i] : w * h, f);
				fclose(f);
			}
		}
	}
	if (!h3_level_image_encode(rgba, w, h, &encoded, &encoded_size, &format, &mipmaps))
		goto done;
	snprintf(path, sizeof(path), "h3\\fx\\%s ball %ld", tag_short_name(h3_cache_tag_name(cache, method)), h2fx.sheet_count);
	made = bitmap_made(build, path, (unsigned short)w, (unsigned short)h, format, mipmaps, 0, encoded, encoded_size);
	if (made == NONE)
		goto done;
	s = &h2fx.sheets[h2fx.sheet_count];
	memset(s, 0, sizeof(*s));
	s->h2_tag = NONE;
	s->images[0] = made;
	s->image_count = 1;
	/* (a sequence a moment: each particle takes one by chance) */
	for (k = 0; k < H3FX_BALL_FRAMES; k++)
	{
		struct h2fx_sprite *sp = &s->sprites[k];

		sp->bounds[0] = (float)(k % 4) / 4.0f;
		sp->bounds[1] = (float)(k % 4 + 1) / 4.0f;
		sp->bounds[2] = (float)(k / 4) / 4.0f;
		sp->bounds[3] = (float)(k / 4 + 1) / 4.0f;
		sp->registration[0] = 0.5f * (sp->bounds[1] - sp->bounds[0]);
		sp->registration[1] = 0.5f * (sp->bounds[3] - sp->bounds[2]);
		s->sequences[k].first = (short)k;
		s->sequences[k].count = 1;
	}
	s->sprite_count = s->sequence_count = s->real_sequence_count = H3FX_BALL_FRAMES;
	/* (no other effect's sheet: its key matches none) */
	memset(&h3fx.keys[h2fx.sheet_count], 0, sizeof(h3fx.keys[0]));
	h3fx.keys[h2fx.sheet_count].base = NONE;
	result = (short)h2fx.sheet_count++;
done:
	for (i = 0; i < 3; i++)
		h3_bitmap_free(pixels[i]);
	free(light);
	free(rgba);
	return result;
}

/* the ball as an effect that loops: a moment's look every H3FX_BALL_STEP seconds, each living two, up and down again */
H2_ALIGN static short h3fx_ball_effect(struct build *build, long method)
{
	struct h2fx_effect *e;
	struct h2fx_emitter *m;
	struct h3fx_light light;
	float white[3] = { 1.0f, 1.0f, 1.0f }, step = 0.4f, radius = 0.28f;
	long layers = 1, i;
	short sheet = h3fx_ball_sheet(build, method, &layers);

	if (sheet == NONE || !h2fx_room((void **)&h2fx.effects, &h2fx.effect_capacity, h2fx.effect_count, 16, h2fx_maximum_effects(), sizeof(*h2fx.effects)))
		return NONE;
	if (getenv("HALO_H3_FX_BALL_RADIUS") && atof(getenv("HALO_H3_FX_BALL_RADIUS")) > 0.0)
		radius = (float)atof(getenv("HALO_H3_FX_BALL_RADIUS"));
	e = &h2fx.effects[h2fx.effect_count];
	memset(e, 0, sizeof(*e));
	snprintf(e->name, sizeof(e->name), "h3\\%s ball", h3_cache_tag_name(h3fx.cache, method));
	e->first_emitter = h2fx.emitter_count;
	e->first_part = h2fx.part_count;
	e->loop_start = 0;
	e->events[0].duration[0] = e->events[0].duration[1] = step;
	e->events[0].acceleration_location[0] = e->events[0].acceleration_location[1] = NONE;
	e->event_count = 1;
	h2fx_location(e, "");
	e->has_lights = e->has_decals = TRUE;
	memset(&light, 0, sizeof(light));
	light.layers = layers;
	m = h3fx_system_emitter(0, method, sheet, H3FX_BLEND_ADDITIVE, 0, 0, 2.0f * step, white, 1.0f, 0.0f, &light);
	if (!m)
		return NONE;
	m->environment = m->disposition = m->camera_mode = 0;
	m->sequence_count = H3FX_BALL_FRAMES;
	m->layers = layers;
	m->soft_add = !h3fx_float_add;
	m->radius[0] = m->radius[1] = radius * 1.03f;
	/* (two at a time, the one's rise the other's fall: their light steady) */
	for (i = 0; i < H2_PARTICLE_STYLE_SAMPLES; i++)
	{
		float t = (float)i / (float)(H2_PARTICLE_STYLE_SAMPLES - 1);

		m->style.alpha[i] = t < 0.5f ? 2.0f * t : 2.0f - 2.0f * t;
	}
	h2fx.emitter_count++;
	e = &h2fx.effects[h2fx.effect_count];
	e->emitter_count = 1;
	return (short)h2fx.effect_count++;
}

/* the powerups the map places: on this engine's equipment that stands for each, Halo 3's own attached effects, lights and
lens flares (its core's streaks) and its ball. HALO_H3_FX_POWERUPS=0: neither */
H2_ALIGN static void h3fx_powerup_purposes(struct build *build)
{
	struct h3_cache *cache = h3fx.cache;
	long k;

	if (!h3fx_knob("HALO_H3_FX_POWERUPS"))
		return;
	h3fx.build = build;
	for (k = 0; k <= H3W_POWERUP_COUNT; k++)
	{
		/* (past the kit's two: the yellow one, its own equipment) */
		boolean custom = k == H3W_POWERUP_COUNT;
		char const *source = custom ? H3W_CUSTOM_POWERUP : h3w_powerups[k].h3;
		long tag = h3_cache_find_tag(cache, 'eqip', source), count, i;
		char const *name = custom ? H3_CUSTOM_POWERUP_NAME : h2w_powerups[h3w_powerups[k].kit].ce, *colour = strrchr(source, '_');
		char path[96];
		unsigned long attachments;
		struct h3_cache_tag t;
		short effect;

		if (tag == NONE || (custom ? h2w.custom_powerup.model : h2w.powerups[h3w_powerups[k].kit].model) == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address)
			continue;
		if (h3_cache_block(cache, t.address + 0xBC, 0x20, &count, &attachments))
		{
			for (i = 0; i < count && i < 5; i++)
			{
				unsigned long a = attachments + 0x20 * (unsigned long)i, group = h3_cache_read32(cache, a);
				long attached = h3_cache_reference(cache, a);
				short light = NONE;
				char marker[32];

				effect = NONE;
				snprintf(marker, sizeof(marker), "%s", h3_cache_string(cache, h3_cache_read32(cache, a + 0x10)));
				if (group == 'effe')
					effect = h3fx_effect_made(build, attached);
				else if (group == 'ligh')
					light = h3fx1_held_light(attached);
				else if (group == 'lens')
					light = h3fx_lens_light_for(attached, 0.0f);
				if (effect != NONE || light != NONE)
					h2fx_attachment_add(build, NONE, name, 'eqip', effect, NONE, light, NONE, H3_POWERUP_CENTRE_MARKER, "");
				platform_log("h3 effects: powerup %s: %c%c%c%c %s at '%s': %s", source, (int)(group >> 24 & 255), (int)(group >> 16 & 255),
					(int)(group >> 8 & 255), (int)(group & 255), attached != NONE ? h3_cache_tag_name(cache, attached) : "-", marker,
					effect != NONE || light != NONE ? "made" : "left out");
			}
		}
		/* (its ball's material: the blue one's has no colour in its name) */
		snprintf(path, sizeof(path), "objects\\multi\\powerups\\shaders\\powerup_plasma%s", colour && strcmp(colour, "_blue") ? colour : "");
		effect = h3fx_ball_effect(build, h3_cache_find_tag(cache, 'rmhg', path));
		if (effect != NONE)
			h2fx_attachment_add(build, NONE, name, 'eqip', effect, NONE, NONE, NONE, H3_POWERUP_CENTRE_MARKER, "");
		platform_log("h3 effects: powerup %s: its ball %s: %s", source, path, effect != NONE ? "made" : "left out");
	}
	h3fx.build = NULL;
}

H2_ALIGN static void h3fx_purposes(struct build *build)
{
	struct h3_cache *cache = h3fx.cache;
	long i;
	char name[160];

	for (i = 0; i < h2w.count; i++)
	{
		struct h2w_weapon const *w = h2w.weapons[i];
		long weapon, barrel_count, effect_count, k;
		unsigned long barrels, effects;
		struct h3_cache_tag t;

		if (!w->h3)
			continue;
		weapon = h3_cache_find_tag(cache, 'weap', h3w_kinds[w->h3->h3_kind].h3);
		if (weapon == NONE || !h3_cache_tag_get(cache, weapon, &t) ||
			!h3_cache_block(cache, t.address + H3W_WEAP_BARRELS_H3, H3W_BARREL_SIZE, &barrel_count, &barrels) || barrel_count < 1)
			continue;
		/* its first barrel's firing effects (two at most: " fire", " fire 2") */
		if (h3_cache_block(cache, barrels + H3W_FIRING_EFFECTS, H3W_FIRING_EFFECT_SIZE, &effect_count, &effects))
		{
			for (k = 0; k < effect_count && k < H2W_FIRING_EFFECTS; k++)
			{
				long firing = h3_cache_reference(cache, effects + H3W_FIRING_EFFECT_SIZE * (unsigned long)k + 4);

				/* (HALO_H3_FX_TEST_FIRE=<an effe's name>: every made weapon's
				first firing effect that one - a test's, to see a beam fired) */
				if (k == 0 && getenv("HALO_H3_FX_TEST_FIRE") && h3fx_find_named('effe', getenv("HALO_H3_FX_TEST_FIRE")) != NONE)
					firing = h3fx_find_named('effe', getenv("HALO_H3_FX_TEST_FIRE"));
				snprintf(name, sizeof(name), "h2\\weapons\\%s%s", w->name, k ? " fire 2" : " fire");
				h2fx_target_add(_h2fx_target_effect, 0, name, 'effe', h3fx_effect_made(build, firing));
			}
			if (effect_count == 1 && w->firing_effect_count > 1)
			{
				snprintf(name, sizeof(name), "h2\\weapons\\%s fire 2", w->name);
				h2fx_target_add(_h2fx_target_effect, 0, name, 'effe', h3fx_effect_made(build, h3_cache_reference(cache, effects + 4)));
			}
		}
		snprintf(name, sizeof(name), "h2\\weapons\\%s bullet", w->name);
		if (h3fx1_on("HALO_H3_FX1_WEAPONS"))
			h3fx1_weapon_projectile(build, h3_cache_reference(cache, barrels + H3W_BARREL_PROJECTILE), name);
		else
			h3fx_projectile_purposes(build, h3_cache_reference(cache, barrels + H3W_BARREL_PROJECTILE), name);
		/* (its own attachments, charge and second barrel) */
		h3fx1_weapon_purposes(build, w, t.address);
	}
	/* the vehicles' guns (the kit's stand-in guns: Halo 3's effects in the
	kit gun's places) */
	h3fx_vehicle_guns(build);
	h3fx_vehicle_attachments(build);
	/* the vehicles' deaths: their hull's destruction effect, by its name
	(objects\vehicles\<vehicle>\fx\destruction\trans_hull_destroyed - the
	hlmt's damage sections are not read here), on the stand-in's collision
	model's body depleted effect (its damage part kept) */
	for (i = 0; i < h3v_made_count && i < h2v.count; i++)
	{
		char path[160];
		long tag;

		snprintf(path, sizeof(path), "objects\\vehicles\\%s\\fx\\destruction\\trans_hull_destroyed", h3v_made[i].h3_name);
		tag = h3_cache_find_tag(cache, 'effe', path);
		if (tag == NONE)
		{
			snprintf(path, sizeof(path), "objects\\vehicles\\%s\\fx\\destruction\\trans_destroyed", h3v_made[i].h3_name);
			tag = h3_cache_find_tag(cache, 'effe', path);
		}
		if (tag == NONE)
			continue;
		snprintf(name, sizeof(name), "h2\\vehicles\\%s", h2v.vehicles[i]->name);
		h2fx_target_add(_h2fx_target_vehicle_destroyed, 0, name, 'vehi', h3fx_effect_made(build, tag));
	}
	/* the grenades (the kit's projectiles: Halo 3's in their place). (Handled
	as a made weapon's projectile - its own Halo 3 lights and lens flares made
	on it while it flies, the stand-in's dropped: the kit plasma grenade's
	glow light is Custom Edition's. HALO_H3_GREN1_LIGHTS=0: the stand-in's
	kept as before) */
	h3fx_gren1_grenade = TRUE;
	if (h3_gren1_on("LIGHTS"))
	{
		h3fx1_weapon_projectile(build, h3_cache_find_tag(cache, 'proj', "objects\\weapons\\grenade\\frag_grenade\\frag_grenade"),
			"weapons\\frag grenade\\frag grenade");
		h3fx1_weapon_projectile(build, h3_cache_find_tag(cache, 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade"),
			"weapons\\plasma grenade\\plasma grenade");
	}
	else
	{
		h3fx_projectile_purposes(build, h3_cache_find_tag(cache, 'proj', "objects\\weapons\\grenade\\frag_grenade\\frag_grenade"),
			"weapons\\frag grenade\\frag grenade");
		h3fx_projectile_purposes(build, h3_cache_find_tag(cache, 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade"),
			"weapons\\plasma grenade\\plasma grenade");
	}
	/* (a Halo 3 multiplayer level's spike and firebomb grenades: their own
	projectiles, h3\\weapons\\<name> - h2_weapons.c's extra grenades; the
	firebomb's detonation its fire's effect, h3_weapons.c's) */
	h3fx.build = build;
	for (i = 0; i < h2w.extra_grenades; i++)
	{
		struct h2w_extra_grenade const *x = &h2w.extra_grenade[i];

		snprintf(name, sizeof(name), "h3\\weapons\\%s", x->name);
		if (h3_gren1_on("LIGHTS"))
			h3fx1_weapon_projectile(build, h3_cache_find_tag(cache, 'proj', x->h3_projectile), name);
		else
			h3fx_projectile_purposes(build, h3_cache_find_tag(cache, 'proj', x->h3_projectile), name);
		if (x->h3_detonation[0])
			h2fx_target_add(_h2fx_target_projectile_effect, 0, name, 'proj', h3fx_effect_made(build, h3_cache_find_tag(cache, 'effe',
				x->h3_detonation)));
	}
	h3fx_gren1_grenade = FALSE;
	/* (the throw's own effect Halo 3's - its globals' frag grenade's
	throwing effect (matg 0x41C, 0x34 each, the effect's reference at 4: the
	MCC layout) - in place of the kit's Custom Edition "throw" effect, which
	every grenade kind's globals entry names. HALO_H3_GREN1_EFFECTS=0: the
	kit's) */
	if (h3_gren1_on("EFFECTS"))
	{
		long globals = h3_cache_find_tag(cache, 'matg', NULL), count, throwing = NONE;
		unsigned long elements;
		struct h3_cache_tag t, e;

		if (globals != NONE && h3_cache_tag_get(cache, globals, &t) && t.address && h3_cache_block(cache, t.address + 0x41C, 0x34, &count, &elements) &&
			count > 0)
		{
			throwing = h3_cache_reference(cache, elements + 4);
		}
		if (throwing != NONE && h3_cache_tag_get(cache, throwing, &e) && e.group_tag == 'effe')
		{
			short made = h3fx_effect_made(build, throwing);

			/* (one with nothing drawn - the disc's is sound\weapons\frag_grenade\frag_throw, a sound alone - leaves
			the kit's, whose throw sound h3_sound.c already plays as Halo 3's frag_throw) */
			if (made != NONE)
				h2fx_target_add(_h2fx_target_effect, 0, "weapons\\frag grenade\\effects\\throw", 'effe', made);
			platform_log("h3 gren1: the throw's effect %s (%s)", h3_cache_tag_name(cache, throwing), made != NONE ? "made, in place of the kit's" :
				"nothing drawn: the kit's kept, its sound Halo 3's");
		}
		else
			platform_log("h3 gren1: no throwing effect in Halo 3's globals (%lx): the kit's kept", (unsigned long)throwing);
	}
	/* (what the spike's and firebomb's detonations throw -
	h3_grenades.c plays them by name: the fragments' trail, the fires'
	loops) */
	for (i = 0; h3_grenades_effect(i) != NONE; i++)
	{
		short effect = h3fx_effect_made(build, h3_grenades_effect(i));

		if (effect != NONE)
			h2fx_target_add(_h2fx_target_named, 0, "", 0, effect);
		platform_log("h3 effects: grenade effect %s: %s", h3_cache_tag_name(cache, h3_grenades_effect(i)),
			effect != NONE ? h2fx.effects[effect].name : "none of it drawn");
	}
	/* (what a level's automatic turrets do, h3_auto_turret.c, played by name:
	Sandtrap's mines) */
	for (i = 0; h3_auto_turrets_effect(i) != NONE; i++)
	{
		short effect = h3fx_effect_made(build, h3_auto_turrets_effect(i));

		if (effect != NONE)
			h2fx_target_add(_h2fx_target_named, 0, "", 0, effect);
		platform_log("h3 effects: auto turret effect %s: %s", h3_cache_tag_name(cache, h3_auto_turrets_effect(i)),
			effect != NONE ? h2fx.effects[effect].name : "none of it drawn");
	}
	/* (what shows a stalled vehicle, h3_vehicle_stall.c, played by name; made in a level made for the Vita too, whose
	game does not stall vehicles - h3_campaign.c's rules are the desktop's -, for a network game's same tags) */
	for (i = 0; h3_vehicle_stall_effect(i) != NONE; i++)
	{
		short effect = h3fx_effect_made(build, h3_vehicle_stall_effect(i));

		if (effect != NONE)
			h2fx_target_add(_h2fx_target_named, 0, "", 0, effect);
		platform_log("h3 effects: stalled vehicle effect %s: %s", h3_cache_tag_name(cache, h3_vehicle_stall_effect(i)),
			effect != NONE ? h2fx.effects[effect].name : "none of it drawn");
	}
	h3fx.build = NULL;
	h3fx_equipment_purposes(build);
	h3fx_scenery_purposes(build);
	h3fx_level_decals(build);
	h3fx_powerup_purposes(build);
	h3fx.build = NULL;
}

/* (this engine's renderer here draws a particle by its tag's own fields -
the particle styles of h2_particle_styles.h are not read on this branch):
each emitter's look over its life made those fields - its alpha's peak and
its colour (weighted by its alpha) into its entry's tint, its fade in and
out the time its alpha takes to rise to and fall from near its peak, its
radius from its start to its end (h3_effects_native_write) */
H2_ALIGN static void h3fx_native_make(void)
{
	long i, s;

	free(h3fx.native);
	h3fx.native = NULL;
	/* (each particle drawn by its style's samples instead: twice faded with both) */
	if (h3fx_light_on())
		return;
	h3fx.native = calloc((size_t)h2fx.emitter_count + 1, sizeof(*h3fx.native));
	if (!h3fx.native)
		return;
	for (i = 0; i < h2fx.emitter_count; i++)
	{
		struct h2fx_emitter *m = &h2fx.emitters[i];
		struct h3fx_native *n = &h3fx.native[i];
		float peak = 0.0f, weight = 0.0f, rgb[3] = { 0.0f, 0.0f, 0.0f }, life = 0.5f * (m->life[0] + m->life[1]);
		long first = NONE, last = NONE, k;

		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
			peak = m->style.alpha[s] > peak ? m->style.alpha[s] : peak;
		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
		{
			float a = m->style.alpha[s];

			if (a >= 0.8f * peak && first == NONE)
				first = s;
			if (a >= 0.8f * peak)
				last = s;
			for (k = 0; k < 3; k++)
				rgb[k] += m->style.color[s][k] * (a + 0.05f);
			weight += a + 0.05f;
		}
		if (first == NONE)
			first = 0, last = H2_PARTICLE_STYLE_SAMPLES - 1;
		n->fade_in = first > 0 ? life * (float)first / (float)(H2_PARTICLE_STYLE_SAMPLES - 1) : 0.0f;
		n->fade_out = last < H2_PARTICLE_STYLE_SAMPLES - 1 ? life * (float)(H2_PARTICLE_STYLE_SAMPLES - 1 - last) /
			(float)(H2_PARTICLE_STYLE_SAMPLES - 1) : 0.0f;
		/* (one that fades from its birth to its death - a flash -: out over it all) */
		if (n->fade_out <= 0.0f && m->style.alpha[H2_PARTICLE_STYLE_SAMPLES - 1] < 0.2f * peak)
			n->fade_out = life / (float)(H2_PARTICLE_STYLE_SAMPLES - 1);
		n->radius[0] = m->style.scale[0];
		n->radius[1] = m->style.scale[H2_PARTICLE_STYLE_SAMPLES - 1];
		if (n->radius[0] < 0.05f && n->radius[1] < 0.05f)
			n->radius[0] = n->radius[1] = 1.0f;
		for (k = 0; k < 2; k++)
		{
			long c;

			m->tint[k][0] = h2fx_clamp01(m->tint[k][0] * (peak > 0.0f ? peak : 1.0f));
			for (c = 0; c < 3; c++)
				m->tint[k][1 + c] = h2fx_clamp01(m->tint[k][1 + c] * (weight > 0.0f ? rgb[c] / weight : 1.0f));
		}
	}
}

/* (after h2_effects_write) the particles' tags' fade and radius animation:
h3fx_native_make's */
H2_ALIGN static void h3_effects_native_write(struct region *r, unsigned long instances, long fx_first)
{
	long i, particle_first = fx_first + h2fx.target_count;

	if (!h3fx.native || getenv("HALO_H3_FX_NATIVE_OLD"))
		return;
	for (i = 0; i < h2fx.emitter_count && !r->b.failed; i++)
	{
		unsigned long root = h2w_root(r, instances, particle_first + i);
		unsigned char *p;

		if (!root)
			continue;
		p = region_at(r, root);
		writef(p + PART_FADE_IN, h3fx.native[i].fade_in);
		writef(p + PART_FADE_OUT, h3fx.native[i].fade_out);
		writef(p + PART_RADIUS, h3fx.native[i].radius[0]);
		writef(p + PART_RADIUS + 4, h3fx.native[i].radius[1]);
	}
}

/* (HALO_H3_FX_DEBUG=1, after h2_effects_write) each place's tag found by
name or not: the kit's names this file guesses (the vehicles' guns') */
H2_ALIGN static void h3_effects_targets_check(struct region *r, unsigned long instances, long tag_count)
{
	long i;

	if (!h3fx.debug)
		return;
	for (i = 0; i < h2fx.target_count; i++)
	{
		struct h2fx_target const *t = &h2fx.targets[i];

		if (t->kind == _h2fx_target_effect || t->kind == _h2fx_target_projectile_effect)
			platform_log("h3 effects: place %ld (kind %d) %s: %s", i, (int)t->kind, t->name,
				h2fx_tag_named(r, instances, tag_count, t->group, t->name) != NONE ? "found" : "NOT FOUND");
	}
}

/* ---------- public code (h3_sandbox.c) */

/* (h3_water.c reads it: TRUE when the level's projectiles' water impacts are
Halo 3's own effects, made here) */
boolean h3_effects_water_impacts = FALSE;
/* (a kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3_effects_water_impacts);

/* (HALO_H3_FX_FINGERPRINT, h3_fx_tags.h) what was made, hashed: the Halo 2
effects, emitters, sheets (their baked bitmaps' bytes too), targets,
contrails, lights, lens flares, light volumes and parts, each sheet's key,
each emitter's native look and the counts. The arrays are zeroed as they
grow (h2fx_room) and each entry is set field by field, so their bytes are
their meaning (two runs of one binary give one hash) */
H2_ALIGN static void h3fx_fingerprint(struct build *build, long first_bitmap)
{
	struct h3fxt_hash all, piece;
	long i;

	if (!h3fxt_fingerprint_level())
		return;
	h3fxt_hash_begin(&all);
#define H3FX_PIECE(name, pointer, count) \
	h3fxt_hash_begin(&piece); \
	h3fxt_hash_long(&piece, (long)(count)); \
	for (i = 0; i < (long)(count); i++) \
		h3fxt_hash_bytes(&piece, &(pointer)[i], sizeof((pointer)[0])); \
	if (h3fxt_fingerprint_level() > 1) \
		h3fxt_hash_log("campaign", name, &piece); \
	h3fxt_hash_hash(&all, &piece);
	H3FX_PIECE("effects", h2fx.effects, h2fx.effect_count)
	H3FX_PIECE("emitters", h2fx.emitters, h2fx.emitter_count)
	H3FX_PIECE("sheets", h2fx.sheets, h2fx.sheet_count)
	H3FX_PIECE("sheet keys", h3fx.keys, h2fx.sheet_count)
	H3FX_PIECE("targets", h2fx.targets, h2fx.target_count)
	H3FX_PIECE("contrails", h2fx.contrails, h2fx.contrail_count)
	H3FX_PIECE("lights", h2fx.lights, h2fx.light_count)
	H3FX_PIECE("lenses", h2fx.lenses, h2fx.lens_count)
	H3FX_PIECE("volumes", h2fx.volumes, h2fx.volume_count)
	H3FX_PIECE("parts", h2fx.parts, h2fx.part_count)
	H3FX_PIECE("native", h3fx.native, h3fx.native ? h2fx.emitter_count : 0)
#undef H3FX_PIECE
	h3fxt_hash_begin(&piece);
	for (i = first_bitmap; i < build->bitmap_count; i++)
	{
		h3fxt_hash_string(&piece, build->bitmaps[i].path);
		h3fxt_hash_long(&piece, (long)build->bitmaps[i].pixels_size);
		if (build->bitmaps[i].pixels)
			h3fxt_hash_bytes(&piece, build->bitmaps[i].pixels, build->bitmaps[i].pixels_size);
		else if (build->bitmaps[i].memo == BITMAP_MEMO_TAKEN && build->bitmaps[i].pixels_size)
		{
			/* (a sheet the level's pixel pack gave: its bytes read from there for the sum, a piece at a time - nothing kept) */
			static unsigned char piece_bytes[4096];
			unsigned long at, size = build->bitmaps[i].pixels_size;

			for (at = 0; at < size; at += sizeof(piece_bytes))
			{
				unsigned long n = size - at < sizeof(piece_bytes) ? size - at : sizeof(piece_bytes);

				if (!h3_level_pixel_memo_read(build->bitmaps[i].memo_pack_offset + at, n, piece_bytes))
					break;
				h3fxt_hash_bytes(&piece, piece_bytes, n);
			}
		}
	}
	if (h3fxt_fingerprint_level() > 1)
		h3fxt_hash_log("campaign", "sheet bitmaps", &piece);
	h3fxt_hash_hash(&all, &piece);
	h3fxt_hash_begin(&piece);
	{
		long counts[] = { h3fx.models_made, h3fx.distortion_made, h3fx.beams_made, h3fx.contrails_made, h3fx.volumes_made, h3fx.left_out_meshes,
			h3fx.left_out_distortion, h3fx.left_out_beams, h3fx.left_out_contrails, h3fx.left_out_volumes, h3fx.left_out_lights, h3fx.left_out_sheets,
			h3fx.lenses_made, h2fx.left_out_emitters, h2fx.left_out_systems, h2fx.left_out_parts };

		h3fxt_hash_bytes(&piece, counts, sizeof(counts));
		h3fxt_hash_bytes(&piece, h3fx.function_types, sizeof(h3fx.function_types));
	}
	if (h3fxt_fingerprint_level() > 1)
		h3fxt_hash_log("campaign", "counts", &piece);
	h3fxt_hash_hash(&all, &piece);
	h3fxt_hash_log("campaign", "all", &all);
}

/* the sheets' bitmaps made up to H2FX_MAXIMUM_SHEETS with small unused ones, so every machine has as many. How many
sheets the effects take depends on the device: a sheet's light gain is part of its key, and it follows the frame pass
(h3fx_float_add, h3fx_linear) and the level's bake exposure. A dedicated server or a null-renderer host made another
number of them than a drawing client (Guardian 368 against 300, Sierra 117 347 against 287, Valhalla 324 against 388).
The sandbox numbers its models, characters, effects and decals after its bitmaps, so all of those had other tag
numbers there, and a co-op host's AI was not the joiner's. Padded, the tag numbers are the same on every machine and
each sheet still looks as its device bakes it. The unused bitmaps are 4 x 4 and nothing refers to them.
HALO_H3_FX_SHEETS_SAME=0: not padded, as before */
H2_ALIGN static void h3fx_sheets_pad(struct build *build)
{
	long i, made = 0;

	if (!h3fx_knob("HALO_H3_FX_SHEETS_SAME"))
		return;
	for (i = h2fx.sheet_count; i < H2FX_MAXIMUM_SHEETS; i++)
	{
		unsigned char rgba[4 * 4 * 4], *encoded = NULL;
		unsigned long encoded_size = 0;
		unsigned short format = 0, mipmaps = 0;
		char path[64];

		memset(rgba, 0, sizeof(rgba));
		if (!h3_level_image_encode(rgba, 4, 4, &encoded, &encoded_size, &format, &mipmaps))
			break;
		snprintf(path, sizeof(path), "h3\\fx\\unused %ld", i);
		if (bitmap_made(build, path, 4, 4, format, mipmaps, 0, encoded, encoded_size) == NONE)
			break;
		made++;
	}
	platform_log("h3 effects: %ld sprite sheets and %ld unused bitmaps: %d on every machine", h2fx.sheet_count, made,
		(int)H2FX_MAXIMUM_SHEETS);
}

/* the effects gathered (after the weapons: into the sandbox's build - its
sheets' bitmaps among its bitmaps); FALSE: none made (the stand-ins stay) */
H2_ALIGN static boolean h3_effects_gather(struct build *build, struct h3_cache *cache)
{
	long before = build->bitmap_count, bytes = 0, i;
	char const *setting = getenv("HALO_H3_EFFECTS");

	h2_effects_dispose();
	free(h3fx.native);
	memset(&h3fx, 0, sizeof(h3fx));
	h3_particle_accelerations_clear();
	h3_screen_effects_clear();
	h3_impact_effects_clear();
	h3_effects_water_impacts = FALSE;
	if ((setting && !atoi(setting)) || !cache)
		return FALSE;
	h3fx.cache = cache;
	h2fx_halo3 = TRUE;
	/* (the sheets, particles and effects made for the frame pass on every
	machine, whether this one draws it or not. They are tags of the level: a
	joiner makes the level's objects at the host's tag indices (h2_net_stamp.c),
	so every machine must make the same tags from the same map, as Halo 3 reads
	the one tag table of the map's file on each - scenario_tags_load, Aaron
	Summers' Halo 3 decomp, commit f0728e3, blamlibxbox/cache_files.cpp; its
	joiner with another map digest is let go, simulation_view.cpp. Made by
	h3_frame_enabled - false on a dedicated server, which has no device, and
	on a renderer that cannot run the pass - the added particles' lights came
	to other sheets: Guardian's server made 645 bitmaps, its joiner 573, and
	every tag after them, the players' bipeds among them, sat 72 places on.
	A machine without the pass draws these sheets as they are.
	HALO_H3_FX_FLOAT_ADD=0, HALO_H3_FX_LINEAR=0: tests, another tag set) */
	h3fx_float_add = h3fx_knob("HALO_H3_FX_FLOAT_ADD");
	h3fx_linear = h3fx_float_add && h3fx_knob("HALO_H3_FX_LINEAR");
	h2fx_range_ends = h3fx_knob("HALO_H3_FX_RANGE_ENDS");
	h3fx.x360 = h3_cache_is_x360(cache);
	h3fx.debug = getenv("HALO_H3_FX_DEBUG") && atoi(getenv("HALO_H3_FX_DEBUG"));
	h3fx.sheet_side = getenv("HALO_H3_FX_SHEET") ? atol(getenv("HALO_H3_FX_SHEET")) : 256;
	if (h3fx.sheet_side < 16)
		h3fx.sheet_side = 16;
	h2fx.tier = h2_particle_style_tier();
	h2fx.enabled = TRUE;
	h3fx.lenses_made = 0;
	h3fx_purposes(build);
	h3fx.build = NULL;
	if (h3fx.lenses_made)
		platform_log("h3 effects: %ld lens flares made (the equipment's and the extra grenades')", h3fx.lenses_made);
	/* (HALO_H3_FX_SURVEY=1: every effect of the map with a beam, contrail or
	light volume part, logged - which effects a test can look for) */
	if (getenv("HALO_H3_FX_SURVEY") && atoi(getenv("HALO_H3_FX_SURVEY")))
	{
		long count = h3_cache_tag_count(cache), found[3] = { 0, 0, 0 };

		for (i = 0; i < count; i++)
		{
			struct h3_cache_tag t;
			long event_count, k, part_count, j;
			unsigned long events, parts;

			if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'effe' ||
				!h3_cache_block(cache, t.address + H3FXT_EFFE_EVENTS, H3FXT_EVENT_SIZE, &event_count, &events))
				continue;
			for (k = 0; k < event_count; k++)
			{
				if (!h3_cache_block(cache, events + H3FXT_EVENT_SIZE * (unsigned long)k + H3FXT_EVENT_PARTS, H3FXT_PART_SIZE, &part_count, &parts))
					continue;
				for (j = 0; j < part_count; j++)
				{
					unsigned long group = h3_cache_read32(cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0xC);
					int kind = group == 'beam' ? 0 : group == 'cntl' ? 1 : group == 'ltvl' ? 2 : -1;

					if (kind < 0)
						continue;
					found[kind]++;
					platform_log("h3 effects: survey: %s event %ld: %s %s", h3_cache_tag_name(cache, i), k, kind == 0 ? "beam" : kind == 1 ?
						"contrail" : "light volume", h3_cache_tag_name(cache, h3_cache_reference(cache, parts + H3FXT_PART_SIZE * (unsigned long)j + 0x10)));
				}
			}
		}
		platform_log("h3 effects: survey: %ld beam, %ld contrail, %ld light volume parts in the map's effects", found[0], found[1], found[2]);
		/* (HALO_H3_FX_SURVEY=2, tests: every particle emitter shaped as a tube or a line, its radius and angle) */
		for (i = 0; i < count && atoi(getenv("HALO_H3_FX_SURVEY")) >= 2; i++)
		{
			struct h3_cache_tag t;
			long event_count, k, system_count, j, emitter_count, e;
			unsigned long events, systems, emitters;

			if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'effe' ||
				!h3_cache_block(cache, t.address + H3FXT_EFFE_EVENTS, H3FXT_EVENT_SIZE, &event_count, &events))
				continue;
			for (k = 0; k < event_count; k++)
			{
				if (!h3_cache_block(cache, events + H3FXT_EVENT_SIZE * (unsigned long)k + H3FXT_EVENT_SYSTEMS, H3FXT_SYSTEM_SIZE, &system_count, &systems))
					continue;
				for (j = 0; j < system_count; j++)
				{
					unsigned long system = systems + H3FXT_SYSTEM_SIZE * (unsigned long)j;

					if (!h3_cache_block(cache, system + H3FXT_SYSTEM_EMITTERS, h3fxt_emitter_size(cache), &emitter_count, &emitters))
						continue;
					for (e = 0; e < emitter_count; e++)
					{
						struct h3fxt_emitter m;
						struct h2fx_function f;
						float r[2], a[2], v[2];

						h3fxt_emitter_read(cache, emitters + h3fxt_emitter_size(cache) * (unsigned long)e, &m);
						if (m.shape != 4 && m.shape != 9 && m.shape != 1)
							continue;
						h3fx_function_made(&m.radius, &f), h2fx_bounds(&f, 0.0f, r);
						h3fx_function_made(&m.angle, &f), h2fx_bounds(&f, 0.0f, a);
						h3fx_function_made(&m.velocity, &f), h2fx_bounds(&f, 0.0f, v);
						platform_log("h3 effects: survey shape %d: %s event %ld system %ld (%s) emitter %ld: radius %.2f..%.2f angle %.1f..%.1f "
							"speed %.2f..%.2f direction %.1f %.1f", (int)m.shape, h3_cache_tag_name(cache, i), k, j,
							h3_cache_tag_name(cache, h3_cache_reference(cache, system + H3FXT_SYSTEM_PRT3)), e, r[0], r[1], a[0], a[1], v[0], v[1],
							m.direction_angles[0], m.direction_angles[1]);
					}
				}
			}
		}
	}
	if (!getenv("HALO_H3_FX_NATIVE_OLD"))
		h3fx_native_make();
	/* (whether a projectile's impact on water - this engine's materials 28
	and 18 - is Halo 3's own splash now: the water's simulation, h3_water.c,
	then adds only its ripple where a projectile goes in, not a second spray) */
	h3_effects_water_impacts = FALSE;
	for (i = 0; i < h2fx.target_count; i++)
	{
		if (h2fx.targets[i].kind == _h2fx_target_projectile_material && h2fx.targets[i].effect != NONE &&
			(h2fx.targets[i].material == 28 || h2fx.targets[i].material == 18))
		{
			h3_effects_water_impacts = TRUE;
		}
	}
	for (i = before; i < build->bitmap_count; i++)
		bytes += (long)build->bitmaps[i].pixels_size;
	if (h3fx.models_made)
		platform_log("h3 effects: %ld particle models drawn as their silhouettes", h3fx.models_made);
	platform_log("h3 effects: drawn as particles: %ld distortion emitters (faint additive), %ld beam systems, %ld contrail systems, %ld light volume "
		"systems", h3fx.distortion_made, h3fx.beams_made, h3fx.contrails_made, h3fx.volumes_made);
	platform_log("h3 effects: %ld effects, %ld particles, %ld sprite sheets (%ld KB) for %ld places; left out: %ld emitters (%ld mesh, %ld "
		"distortion), %ld sheets, %ld beams, %ld contrails, %ld light volumes, %ld lights; function types 1:%ld 8:%ld other:%ld",
		h2fx.effect_count, h2fx.emitter_count, h2fx.sheet_count, bytes / 1024, h2fx.target_count, h2fx.left_out_emitters, h3fx.left_out_meshes,
		h3fx.left_out_distortion, h3fx.left_out_sheets, h3fx.left_out_beams, h3fx.left_out_contrails, h3fx.left_out_volumes, h3fx.left_out_lights,
		h3fx.function_types[1], h3fx.function_types[8], h3fx.function_types[0] + h3fx.function_types[2] + h3fx.function_types[3] +
		h3fx.function_types[4] + h3fx.function_types[5] + h3fx.function_types[6] + h3fx.function_types[7] + h3fx.function_types[9] +
		h3fx.function_types[10]);
	/* (every fixed table's use, so that a change that adds to one sees how full it is) */
	platform_log("h3 effects: tables: sheets %ld of %d (%ld refused), effects %ld of %d, particles %ld of %d, places %ld of %d, lights %ld of 256, "
		"lens flares %ld of 64, light volumes %ld of 64, contrails %ld of 32, parts %ld of 2048, decals %ld (effects' %ld) of 1024",
		h2fx.sheet_count, (int)H2FX_MAXIMUM_SHEETS, h3fx.refused_sheets, h2fx.effect_count, (int)h2fx_maximum_effects(), h2fx.emitter_count,
		(int)H2FX_MAXIMUM_EMITTERS, h2fx.target_count, (int)h2fx_maximum_targets(), h2fx.light_count, h2fx.lens_count, h2fx.volume_count,
		h2fx.contrail_count, h2fx.part_count, build->decal_count, h2fx.effect_decal_count);
	h3fx_fingerprint(build, before);
	h3fx_sheets_pad(build);
	if (!h2fx.target_count)
	{
		h2_effects_dispose();
		h2fx_range_ends = FALSE;
		h3_effects_water_impacts = FALSE;
		return FALSE;
	}
	h3fx.cache = NULL;
	h2fx_range_ends = FALSE;
	return TRUE;
}

/* (after the bitmaps are written) the sheets' sequences and sprites into
their bitmap tags */
H2_ALIGN static void h3_effects_bitmaps_write(struct region *r, unsigned long instances, long bitmap_first)
{
	long i, k, q;

	for (i = 0; i < h2fx.sheet_count && !r->b.failed; i++)
	{
		struct h2fx_sheet const *s = &h2fx.sheets[i];
		unsigned long root = h2w_root(r, instances, bitmap_first + s->images[0]), sequences;

		if (!root)
			continue;
		sequences = region_block(r, root + 0x54, s->sequence_count, 64);
		for (q = 0; q < s->sequence_count && !r->b.failed; q++)
		{
			struct h2fx_sequence const *sq = &s->sequences[q];
			unsigned long sequence = sequences + 64 * (unsigned long)q, sprites;

			write16(region_at(r, sequence + 0x20), s->sprites[sq->first].image);
			write16(region_at(r, sequence + 0x22), 1);
			sprites = region_block(r, sequence + 0x34, sq->count, 32);
			for (k = 0; k < sq->count && !r->b.failed; k++)
			{
				struct h2fx_sprite const *sp = &s->sprites[sq->first + k];
				unsigned char *o = region_at(r, sprites + 32 * (unsigned long)k);

				write16(o, sp->image);
				writef(o + 8, sp->bounds[0]);
				writef(o + 0xC, sp->bounds[1]);
				writef(o + 0x10, sp->bounds[2]);
				writef(o + 0x14, sp->bounds[3]);
				writef(o + 0x18, sp->registration[0]);
				writef(o + 0x1C, sp->registration[1]);
			}
		}
	}
}

/* the effects' decals' tags (build->decals', h3fx1_decal_for's - Halo 3's decal systems), from
decal_first: written as h2_level.c writes a Halo 2 level's - this engine's decal (0x10C) of its sheet's bitmap,
its layer and blend, radius, overlap rule, lifetime and decay, a painted sign (projected, not wrapped), its
sprite extent */
H2_ALIGN static void h3fx1_decals_write(struct build *build, struct region *r, unsigned long instances, long decal_first, long bitmap_first)
{
	static short const ce_layers[6] = { 0, 0, 1, 1, 2, 2 };
	static short const ce_blends[6] = { 0, 0, 2, 1, 6, 3 };
	long i;

	for (i = 0; i < build->decal_count && !r->b.failed; i++)
	{
		struct decal_made const *d = &build->decals[i];
		struct bitmap const *b = &build->bitmaps[d->bitmap];
		unsigned long root = region_alloc(r, 0x10C);
		short layer = d->layer >= 0 && d->layer < 6 ? d->layer : 1;
		unsigned char *o;
		int c;

		if (r->b.failed)
			break;
		write32(region_at(r, instances + XBOX_TAG_INSTANCE_SIZE * (unsigned long)(decal_first + i) + 20), r->link + root);
		/* (a system's later decals chained after its first - decals.c places the chain) */
		region_reference(r, root + 0x08, 'deca', d->chain != NONE && d->chain >= 0 && d->chain < build->decal_count ?
			tag_id(decal_first + d->chain) : 0xFFFFFFFFUL);
		region_reference(r, root + 0xD8, 'bitm', tag_id(bitmap_first + d->bitmap));
		if (r->b.failed)
			break;
		o = region_at(r, root);
		write16(o + 0x00, d->flags & 0x1FF);
		write16(o + 0x02, d->type >= 0 && d->type < 4 ? d->type : 3);
		write16(o + 0x04, ce_layers[layer]);
		writef(o + 0x18, d->radius[0]);
		writef(o + 0x1C, d->radius[1] > d->radius[0] ? d->radius[1] : d->radius[0]);
		write16(o + 0x20, d->overlap_limit);
		writef(o + 0x24, d->overlap_scale);
		writef(o + 0x2C, 1.0f);
		writef(o + 0x30, 1.0f);
		for (c = 0; c < 3; c++)
		{
			writef(o + 0x34 + 4 * c, d->color[0][c]);
			writef(o + 0x40 + 4 * c, d->color[1][c]);
		}
		writef(o + 0x78, d->lifetime[0]);
		writef(o + 0x7C, d->lifetime[1]);
		writef(o + 0x80, d->decay[0]);
		writef(o + 0x84, d->decay[1]);
		write16(o + 0xC0, ce_blends[layer]);
		if (layer <= 1)
			write16(o + 0xBC, 0x8000);
		writef(o + 0xFC, d->extent > 0.0f ? d->extent : (float)b->width);
	}
}


#undef sinf
#undef cosf
#undef asinf
#undef atan2f
#undef expf
#undef exp2f
#undef log2f
#undef powf
