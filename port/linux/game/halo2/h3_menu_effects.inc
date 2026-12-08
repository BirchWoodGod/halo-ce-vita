/*
H3_MENU_EFFECTS.INC

The main menu's two effects played from Halo 3's own tags: a part of h3_menu_scene.c (included
before h3_menu_scene_draw, after its screen-space helpers - sky_project, sky_hidden, sky_texture).
The campaign branch plays Halo 3's effects as this engine's own particles (h3_effects.inc, on
Halo 2's effects maker, in a made level's sandbox); the menu's level has no such sandbox, and its
two effects - a 325-unit bolt, a 300-unit beam between two markers - are not that maker's kind:
they are drawn here by themselves, from the same layouts.

- the storm's lightning: objects\skies\storm\fx\lightning_bolt_random_main_menu, the storm
  machine's attachment (objects\skies\storm\storm_main_menu). Its events run in parallel (the
  effect's flag 1): eight, one a location - the storm model's markers lightning00..07 -, each after
  its own delay (2..15, 3..20, 1..25 ... seconds) a thirtieth of a second long, each a sound
  (sound\levels\main_menu\lightning) and four particle systems of one particle each: the bolt
  (objects\skies\storm\fx\lightning: a vertical billboard 325 units tall, a random one of its
  bitmap's four sprites), two flat flashes (flash_soft_flat, 80 and 200..300 units, perpendicular to
  the marker's forward - down) and a glow (glow_soft).
- the cruisers' digging beam: objects\vehicles\cov_cruiser\fx\digging_beam\digging_beam, the
  cov_cruiser_digging scenery's attachment. Its events run one after another: a wait of 2..10
  seconds, the beam going out for half a second (the beam tag digging_beam_init: its length 0 to
  500 by its age), the dig for 2..5 seconds (digging_beam: 300 long, 10..20 thick, with the particle
  systems impact_fire and impact_spark at its target), and its end for 0.35 (digging_beam_end, from
  the target back). A beam runs from its part's location (the model's marker fx_digging_beam, on
  the root) towards its second location (fx_digging_beam_target, on the node digging_beam_target -
  that node's place is the cruiser's animation's, 030vb_excavation's, read here).

What is read (Assembly's Halo3 plugins as the reference for the layouts; the same offsets as the
campaign branch's h3_effects.inc reads, where the two overlap):
- effe: flags 0 (bit 1: events in parallel), locations 0x20 (0xC each: the marker's name), events
  0x2C (0x44 each: skip fraction 0xC, delay 0x10/0x14, duration 0x18/0x1C, parts 0x20 - 0x60 each:
  location 4, second location 6, group 0xC, tag 0x10 -, particle systems 0x38 - 0x5C each: the
  particle 4, location 0x14, coordinate system 0x18, emitters 0x4C, 0x2F0 each);
- an emitter: shape (byte 4), then its properties (0x20 each: input and range input bytes, the
  function's data at 4): translational offset 0x18 (between the points at 0x38 and 0x44), emission
  radius 0x88, angle 0xA8, starting count 0xE8, rate 0x128, lifespan 0x148, velocity 0x1C0, size
  0x220, scale 0x240, tint 0x260, alpha 0x280, alpha black point 0x2A0;
- prt3: appearance flags 0x10 (0 and 1 random mirrors, 2 random starting rotation, 6 intensity
  affects alpha), billboard style 0x14, first sequence 0x16, its render method at 0x3C, colour 0x9C,
  intensity 0xBC, alpha 0xDC, frame index 0x100, palette animation 0x140;
- beam: systems at 0 (0x208 each): the render method at 4, profile shape 0x46, uv tiling 0x48 (u
  tiles a world unit), uv scrolling 0x50 (tiles a second), length 0x68, offset 0x88, profile
  thickness 0x118, colour 0x138, alpha 0x158, intensity 0x1B8;
- a render method (definition 0, options 0x10, parameters 0x1C - 0x3C each: name, bitmap 8 -,
  postprocess 0x28 - its template's texture names at 0x6C and its textures 0x10, where a beam's base
  map is): the options albedo, blend_mode and black_point by their names in the definition (rmdf:
  categories 0x10, 0x18 each, their options at 4, 0x1C each), the maps base_map, palette, alpha_map;
- a bitmap's first sequence's sprites (bitm 0x54, 0x40 each; sprites 0x34, 0x20 each: left, right,
  top, bottom at 8);
- a function's bytes: type 0, flags 1 (bit 0 ranged), colour count 2, the minimum and maximum (4, 8)
  or the colours (4..0x13), its curves from 0x20. Type 1: its minimum, or (ranged) minimum to
  maximum by the range input. Type 8: per curve a segment count, then segments (a kind byte and an
  end x, then 4: a line's two coefficients, 7: a cubic's four, 10: a cubic's four of its own 0..1,
  its start and width and a word); ranged, two curves, between them by the range input. Type 3
  (periodic): a kind, frequency, phase, minimum and maximum - kind 8 (noise) is the bolt's alpha: a
  new random each thirtieth of a second (an inference: how often the game's noise changes is not in
  the tag), which makes it flicker between 0.4 and 1;
- the storm model's markers (mode: nodes 0x30, 0x60 each; marker groups 0x3C, 0x10 each, their
  markers at 4, 0x24 each: node 2, translation 4, rotation 0x10) and the cruiser's, through each
  object's model (obje 0x34 -> hlmt 0 -> mode); the attachment (obje 0xBC, 0x20 each) names the
  effect.

How they are drawn: as screen quads (sky_quad's kind, added) - world points projected by the
frame's camera, a particle a quad of its billboard style in the world (its centre offset moving
it: the bolt's 0.5 hangs it from its marker in the storm's cloud), a beam a ribbon of
quads facing the camera, each in its render method's look baked into textures (the palette looked
up, the alpha map's alpha, the black point cut - four levels of it -, times its alpha for
add_src_times_srcalpha, and smaller copies of each: these textures have no mipmaps of their own).
- Into the frame's light, before Halo 3's frame pass (h3_menu_scene_effects_draw, called by
  h3_frame.c where the lobbies' characters are drawn): this engine's frame holds the root of
  Halo 3's light, so a colour times the root of its intensity and alpha and of the exposure the
  sky was made at (fxm_light); the pass then exposes, blooms and tone-maps them with the scene - a
  beam's intensity of 10 is its bloom, not a number here. HALO_H3_MENU_FX_FRAME=0, or that call not
  made: over the finished frame instead (h3_menu_scene_draw, where the stand-ins are), the colour
  times its intensity as the screen's own.
- In the frame's depth when drawn into the frame (round 11): a screen quad has no depth of its own,
  so each is drawn at ONE depth - its particle's middle's, a beam piece's nearer end's (fxm_depth,
  by the frame's projection) - and tested against the scene's, not written: the renderer does that
  while halo_h3_screen_quad_depth is set (d3d8_gl.c, apply_raster_state; under 0, as everywhere
  else, nothing changes). The cliff, the wreck and the lobbies' characters hide them pixel by pixel;
  the sky's far objects (the storm, the plain, the cruisers) are drawn without depth, so what is
  past the far clip is drawn at 1, before them all - a bolt's foot behind the plain's far rim
  still shows, and a beam is cut at its target, where the tag's length would take it into the
  ground. HALO_H3_MENU_FX_DEPTH=0: no depth - only what is near (80 units of the level's
  collision: sky_hidden) hides them, whole.
- Before the plain's haze (round 11): the frame's pass draws the level's atmosphere over the sky's
  pixels under the horizon and takes nearly all the light there, the effects' too; what it took of
  theirs is drawn again over the finished frame (fxm_light, fxm.over_haze). HALO_H3_MENU_FX_HAZE=1:
  not, as round 10. Round 12: that second drawing was after the screen effect (cyan-white where the
  menu is blue) and had no bloom. The frame is kept before the effects are drawn instead
  (h3_frame_keep_before_effects) and the pass adds their light after its haze, before its exposure,
  bloom, tone curve and screen effect. HALO_H3_MENU_FX_HAZE=0: round 11's second drawing.

Inferences, stated: an attached effect starts again when its last event is over (the tags' loop
start is none for the beam); an event's emitters emit for its duration; a particle's size is
from its middle to its side (a bolt is then 650 units tall: HALO_H3_MENU_FX_SIZE), a sprite as wide as its sprite's shape;
"tube" emits from the radius' ring; the glow's offset (650 along its location's forward: down
from the cloud, towards the bolt's foot) is in its location's axes; lightning03 is not a marker of
the storm model - that event is not played; the particle physics (the sparks'
fx\physics_templates\_default: gravity, drag) and the systems' depth fade are not played; the
storm's place is h3_menu_scene.c's (the machine's placement, read on the owner's disc: no
rotation, scale 1) until the storm's object is found - then that object's place, so the bolts
follow where the level puts it. The cruisers' places are the movers' objects'; the beam's target
is its node's place in the cruiser's animation at the movers' frame (fxm_mover_frame, when
movers_update says it; else the frame whose root is nearest the object, which holds only while
the root's track is the world's). The target node is 208..255 units from the beam's marker, the
tag's length 300: HALO_H3_MENU_FX_BEAM_GROUND=z runs the beam on to that height.

HALO_H3_MENU_FX_TAGS=0: the stand-ins as before. HALO_H3_MENU_LIGHTNING=0, HALO_H3_MENU_BEAM=0:
none (as before). HALO_H3_MENU_LIGHTNING_HOLD=n (stills): the lightning's event n (1..8: its
marker's bolt) and each cruiser's dig held at HALO_H3_MENU_FX_HOLD_AGE (0.5) of their length - the
bolt's noise then at its most; the dig's particles go on. HALO_H3_MENU_FX_GAIN,
HALO_H3_MENU_FX_BEAM_GAIN, HALO_H3_MENU_FX_PARTICLE_GAIN: their light scaled (1).
HALO_H3_MENU_FX_CENTER (1; -1, 0): the centre offset's way. Round 11: HALO_H3_MENU_FX_DEPTH=0 (not in
the frame's depth), HALO_H3_MENU_FX_HAZE=1 (under the plain's haze), HALO_H3_MENU_FX_COLOR_LIGHT=0 (a
colour its light's root, round 10's), HALO_H3_MENU_FX_BEAM_SIZE (2: a beam's width in thicknesses). HALO_H3_MENU_FX_DUMP=folder: the sheets as made (.ppm). HALO_H3_MENU_SCENE_LOG=1: what is read,
each marker's place, each bolt and each dig as it starts.
*/

enum
{
	FXM_WORDS = 56,
	FXM_LOCATIONS = 8,
	FXM_EVENTS = 8,
	FXM_EVENT_SYSTEMS = 4,
	FXM_EVENT_BEAMS = 2,
	FXM_SHEETS = 12,
	FXM_LEVELS = 4,
	FXM_SPRITES = 8,
	FXM_PARTICLES = 384,
	FXM_INSTANCES = 3,
	FXM_INPUTS = 16,
	FXM_SHEET_SIDE = 256,
	FXM_MIPS = 6,
	FXM_BEAM_PIECES = 32,
	FXM_PASSES = 12,
	FXM_CRUISER_FRAMES = 256,
};

/* a property's function (the top of this file) */
struct fxm_function
{
	boolean present, ranged;
	unsigned char input, range, type, colors;
	float minimum, maximum;
	float color[4][3];
	float words[FXM_WORDS];
	long word_count;
};

struct fxm_system
{
	long prt3;
	short location, coordinate, billboard, sheet;
	unsigned long appearance;
	float center[2];
	struct fxm_function color, intensity, alpha, frame;
	unsigned char shape;
	boolean physics;
	struct fxm_function offset, radius, angle, start, rate, life, velocity, size, scale, tint, emitter_alpha, black;
	float offset_from[3], offset_to[3];
};

struct fxm_beam
{
	long tag;
	short location, second, sheet;
	unsigned char shape;
	float tiling[2], scrolling[2];
	struct fxm_function length, offset, thickness, color, alpha, intensity;
};

struct fxm_event
{
	float skip, delay[2], duration[2];
	short system_count, beam_count;
	boolean sound;
	struct fxm_system systems[FXM_EVENT_SYSTEMS];
	struct fxm_beam beams[FXM_EVENT_BEAMS];
};

struct fxm_effect
{
	boolean read, parallel;
	long tag;
	char name[48];
	short location_count, event_count;
	char locations[FXM_LOCATIONS][32];
	struct fxm_event events[FXM_EVENTS];
};

/* a render method's look baked: its texels (b g r a, not premultiplied) kept as read, then its
textures - one a black point's level */
struct fxm_sheet
{
	long base, palette, alpha;
	boolean palettized, alpha_mapped, black_point, added;
	float palette_v, black_most;
	unsigned char *pixels;
	unsigned long width, height;
	struct bitmap_data *maps[FXM_LEVELS][FXM_MIPS];
	short levels, mips, sprite_count;
	float sprites[FXM_SPRITES][4];      /* (left, right, top, bottom) */
};

/* an effect playing on an object */
struct fxm_instance
{
	struct fxm_effect const *effect;
	boolean started, located[FXM_LOCATIONS], fired[FXM_EVENTS];
	real_point3d at[FXM_LOCATIONS];
	real_vector3d forward[FXM_LOCATIONS], left[FXM_LOCATIONS], up[FXM_LOCATIONS];
	float begin[FXM_EVENTS], end[FXM_EVENTS], cycle_end;
	float owed[FXM_EVENTS][FXM_EVENT_SYSTEMS], randoms[FXM_EVENTS][FXM_EVENT_SYSTEMS][3], beam_randoms[FXM_EVENTS][3];
	short held;
};

struct fxm_particle
{
	boolean used, held, mirror_u, mirror_v;
	struct fxm_instance *instance;
	struct fxm_system const *system;
	real_point3d position;
	real_vector3d velocity, direction;
	float born, life, turn, in[FXM_INPUTS];
	unsigned long seed;
};

struct fxm_marker
{
	boolean found;
	short node;
	float translation[3], rotation[4];
};

static struct
{
	boolean read, made;
	unsigned long seed;
	struct fxm_effect lightning, digging;
	struct fxm_sheet sheets[FXM_SHEETS];
	short sheet_count;
	struct fxm_marker storm_markers[FXM_LOCATIONS], beam_markers[2];
	/* (the cruisers' animations' node digging_beam_target: its place and turn a frame, in the root's) */
	short target_node, target_frames[2];
	boolean target_moves[2];
	float target_rest[7];
	float (*targets[2])[7];
	struct fxm_instance instances[FXM_INSTANCES];
	struct fxm_particle particles[FXM_PARTICLES];
	unsigned long began_ms;
	/* (drawn into the frame's light, before Halo 3's frame pass - h3_menu_scene_effects_draw -, or
	over the finished frame; which of the two effects this frame's pass drew) */
	boolean hooked, in_frame, frame_drew, frame_lightning, frame_beam;
	float made_exposure;
	float before, gain, beam_gain, particle_gain, hold_age, beam_side;
	/* (drawn in the frame's depth: fxm_depth; what the pass's haze over the plain took of their light drawn again
	over the finished frame: fxm_light - on, that draw now, the frame's exposure, the frame draw's moment) */
	boolean depth, before_haze, over_haze, color_light;
	boolean kept; /* (round 12: the frame was kept before the effects; the pass keeps them out of the haze) */
	float shown_exposure;
	unsigned long frame_ms;
	short hold;
	long drawn_particles, drawn_beams;
} fxm;

/* ---------- private code: functions */

static float fxm_random(void)
{
	fxm.seed = fxm.seed * 1664525UL + 1013904223UL;
	return (float)((fxm.seed >> 8) & 0xFFFF) / 65535.0f;
}

static float fxm_clamp01(float v)
{
	return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static unsigned fxm_word(float const *s)
{
	unsigned u;

	memcpy(&u, s, 4);
	return u;
}

static void fxm_function_read(struct h3_cache *cache, unsigned long address, struct fxm_function *f)
{
	unsigned char head[4], bytes[0x100];
	unsigned long size = 0, at = 0, k;

	memset(f, 0, sizeof(*f));
	if (!h3_cache_read(cache, address, 4, head) || !h3_cache_data(cache, address + 4, &size, &at) || size < 0x20 || size > sizeof(bytes) ||
		!h3_cache_read(cache, at, size, bytes))
	{
		return;
	}
	/* (every word from 4 on a 32-bit value: a 360 map's are big-endian) */
	if (h3_cache_is_x360(cache))
	{
		for (k = 4; k + 4 <= size; k += 4)
		{
			unsigned char t = bytes[k];

			bytes[k] = bytes[k + 3], bytes[k + 3] = t;
			t = bytes[k + 1], bytes[k + 1] = bytes[k + 2], bytes[k + 2] = t;
		}
	}
	f->present = TRUE;
	f->input = head[0];
	f->range = head[1];
	f->type = bytes[0];
	f->ranged = (bytes[1] & 1) != 0;
	f->colors = bytes[2];
	memcpy(&f->minimum, bytes + 4, 4);
	memcpy(&f->maximum, bytes + 8, 4);
	for (k = 0; k < 4; k++)
	{
		unsigned v;

		memcpy(&v, bytes + 4 + 4 * k, 4);
		f->color[k][0] = (float)((v >> 16) & 0xFF) / 255.0f;
		f->color[k][1] = (float)((v >> 8) & 0xFF) / 255.0f;
		f->color[k][2] = (float)(v & 0xFF) / 255.0f;
	}
	f->word_count = (long)(size - 0x20) / 4;
	if (f->word_count > FXM_WORDS)
		f->word_count = FXM_WORDS;
	memcpy(f->words, bytes + 0x20, 4 * (size_t)f->word_count);
}

/* a type 8 curve's value at x, and the words it takes */
static float fxm_curve(float const *s, long words, float x, long *used)
{
	long count, k, at = 1;
	float value = 0.0f;
	boolean found = FALSE;

	*used = words;
	if (words < 1)
		return 0.0f;
	count = (long)fxm_word(s);
	if (count < 1 || count > 16)
		return 0.0f;
	for (k = 0; k < count; k++)
	{
		unsigned kind;
		float c[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, end, t = x;

		if (at + 2 > words)
			return value;
		kind = (fxm_word(s + at) >> 24) & 0xFF;
		end = s[at + 1];
		at += 2;
		if (kind == 4 && at + 2 <= words)
		{
			c[2] = s[at], c[3] = s[at + 1];
			at += 2;
		}
		else if (kind == 7 && at + 4 <= words)
		{
			c[0] = s[at], c[1] = s[at + 1], c[2] = s[at + 2], c[3] = s[at + 3];
			at += 4;
		}
		else if (kind == 10 && at + 7 <= words)
		{
			c[0] = s[at], c[1] = s[at + 1], c[2] = s[at + 2], c[3] = s[at + 3];
			t = s[at + 5] > 0.0f ? fxm_clamp01((x - s[at + 4]) / s[at + 5]) : 0.0f;
			at += 7;
		}
		else
			return value;
		if (!found && (x <= end || k == count - 1))
		{
			found = TRUE;
			value = ((c[0] * t + c[1]) * t + c[2]) * t + c[3];
		}
	}
	*used = at;
	return value;
}

/* a function's 0..1 at its inputs (in: FXM_INPUTS of its kind's - an emitter's and particle's, or a
beam's); tick: a periodic noise's moment */
static float fxm_fraction(struct fxm_function const *f, float const *in, unsigned long tick)
{
	float x = in[f->input & (FXM_INPUTS - 1)], r = in[f->range & (FXM_INPUTS - 1)], a, b;
	long used = 0, more = 0;

	switch (f->type)
	{
		case 1:
			return f->ranged ? r : 0.0f;
		case 8:
			a = fxm_curve(f->words, f->word_count, x, &used);
			if (f->ranged && used < f->word_count)
			{
				b = fxm_curve(f->words + used, f->word_count - used, x, &more);
				a += (b - a) * r;
			}
			return fxm_clamp01(a);
		case 3:
		{
			unsigned kind;
			float v;

			if (f->word_count < 5)
				return 0.0f;
			kind = (fxm_word(f->words) >> 24) & 0xFF;
			if (kind == 0)
				v = 1.0f;
			else if (kind == 1)
				v = 0.0f;
			else if (kind >= 8)
			{
				/* (noise, jitter, wander, spark: a random a tick) */
				unsigned long h = tick * 2654435761UL + 0x9E3779B9UL;

				h ^= h >> 15, h *= 2246822519UL, h ^= h >> 13;
				v = fxm.hold ? 1.0f : (float)(h & 0xFFFF) / 65535.0f;
			}
			else
				v = 0.5f - 0.5f * cosf(6.2831853f * (x * f->words[1] + f->words[2]));
			return fxm_clamp01(f->words[3] + (f->words[4] - f->words[3]) * v);
		}
		default:
			return 0.0f;
	}
}

static float fxm_value(struct fxm_function const *f, float const *in, unsigned long tick)
{
	if (!f->present)
		return 0.0f;
	return f->minimum + (f->maximum - f->minimum) * fxm_fraction(f, in, tick);
}

/* a colour function: one colour its first; two, three, four: from the first to the last (the
fourth slot) through the middle ones */
static void fxm_color(struct fxm_function const *f, float const *in, float *rgb)
{
	float v, const *a, *b;
	short k;

	if (!f->present || f->colors < 1 || f->colors > 4)
	{
		rgb[0] = rgb[1] = rgb[2] = 1.0f;
		return;
	}
	if (f->colors == 1)
	{
		memcpy(rgb, f->color[0], sizeof(f->color[0]));
		return;
	}
	v = fxm_fraction(f, in, 0);
	if (f->colors == 2)
		a = f->color[0], b = f->color[3];
	else if (f->colors == 3)
	{
		a = v < 0.5f ? f->color[0] : f->color[1], b = v < 0.5f ? f->color[1] : f->color[3];
		v = v < 0.5f ? v * 2.0f : v * 2.0f - 1.0f;
	}
	else
	{
		short piece = v < 1.0f / 3.0f ? 0 : v < 2.0f / 3.0f ? 1 : 2;

		a = f->color[piece], b = f->color[piece + 1];
		v = v * 3.0f - (float)piece;
	}
	for (k = 0; k < 3; k++)
		rgb[k] = a[k] + (b[k] - a[k]) * v;
}

static void fxm_function_log(char const *what, struct fxm_function const *f)
{
	char line[400];
	int at = 0;
	long k;

	if (!f->present)
	{
		platform_log("h3 menu effects:       %s: none", what);
		return;
	}
	for (k = 0; k < f->word_count && at < 340; k++)
	{
		unsigned u = fxm_word(f->words + k);

		at += (u >> 24) && !(u & 0xFFFFFF) ? snprintf(line + at, sizeof(line) - (size_t)at, " [%u]", u >> 24) :
			u < 64 ? snprintf(line + at, sizeof(line) - (size_t)at, " #%u", u) : snprintf(line + at, sizeof(line) - (size_t)at, " %.4g", f->words[k]);
	}
	line[at] = 0;
	if (f->colors)
		platform_log("h3 menu effects:       %s: type %d%s input %d range %d, %d colours %.2f %.2f %.2f .. %.2f %.2f %.2f;%s", what, (int)f->type,
			f->ranged ? " ranged" : "", (int)f->input, (int)f->range, (int)f->colors, f->color[0][0], f->color[0][1], f->color[0][2], f->color[3][0],
			f->color[3][1], f->color[3][2], line);
	else
		platform_log("h3 menu effects:       %s: type %d%s input %d range %d, %.4g .. %.4g;%s", what, (int)f->type, f->ranged ? " ranged" : "",
			(int)f->input, (int)f->range, f->minimum, f->maximum, line);
}

/* ---------- private code: render methods and their sheets */

/* a render method's (at rm) option by its category's name, -1; *name the option's name, "" */
static short fxm_rm_option(struct h3_cache *cache, unsigned long rm, char const *category, char const **name)
{
	struct h3_cache_tag d;
	long definition = h3_cache_reference(cache, rm), count, options, i;
	unsigned long categories, values;

	*name = "";
	if (definition == NONE || !h3_cache_tag_get(cache, definition, &d) || !h3_cache_block(cache, d.address + 0x10, 0x18, &count, &categories) ||
		!h3_cache_block(cache, rm + 0x10, 2, &options, &values))
	{
		return -1;
	}
	for (i = 0; i < count && i < options; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, categories + 0x18 * (unsigned long)i)), category))
		{
			short value = h3_cache_read16(cache, values + 2 * (unsigned long)i);
			long option_count;
			unsigned long option_names;

			if (value >= 0 && h3_cache_block(cache, categories + 0x18 * (unsigned long)i + 4, 0x1C, &option_count, &option_names) && value < option_count)
				*name = h3_cache_string(cache, h3_cache_read32(cache, option_names + 0x1C * (unsigned long)value));
			return value;
		}
	}
	return -1;
}

/* a render method's map by its parameter's name - its own, else its postprocess's texture of that
name (a beam's base map) -, NONE */
static long fxm_rm_bitmap(struct h3_cache *cache, unsigned long rm, char const *name)
{
	long count, i, post_count, name_count, texture_count;
	unsigned long parameters, post, names, textures;
	struct h3_cache_tag template_info;

	if (h3_cache_block(cache, rm + 0x1C, 0x3C, &count, &parameters))
	{
		for (i = 0; i < count; i++)
		{
			unsigned long p = parameters + 0x3C * (unsigned long)i;

			if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, p)), name) && h3_cache_reference(cache, p + 8) != NONE)
				return h3_cache_reference(cache, p + 8);
		}
	}
	if (h3_cache_block(cache, rm + 0x28, 0x8C, &post_count, &post) && post_count > 0 &&
		h3_cache_tag_get(cache, h3_cache_reference(cache, post), &template_info) &&
		h3_cache_block(cache, template_info.address + 0x6C, 4, &name_count, &names) && h3_cache_block(cache, post + 0x10, 0x1C, &texture_count, &textures))
	{
		for (i = 0; i < name_count && i < texture_count; i++)
		{
			if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * (unsigned long)i)), name))
				return h3_cache_reference(cache, textures + 0x1C * (unsigned long)i);
		}
	}
	return NONE;
}

static unsigned char const *fxm_texel(unsigned char const *rgba, unsigned long w, unsigned long h, float u, float v)
{
	unsigned long x = (unsigned long)(fxm_clamp01(u) * (float)(w - 1) + 0.5f), y = (unsigned long)(fxm_clamp01(v) * (float)(h - 1) + 0.5f);

	return rgba + 4 * (y * w + x);
}

/* a render method's sheet (fxm.sheets' index), NONE: its albedo and alpha as its options say, at
most most a side (a particle's: drawn small; a beam's whole) */
static short fxm_sheet_for(struct h3_cache *cache, unsigned long rm, float palette_v, float black_most, unsigned long most)
{
	char const *albedo, *blend, *black;
	long base = fxm_rm_bitmap(cache, rm, "base_map"), palette = fxm_rm_bitmap(cache, rm, "palette"), alpha = fxm_rm_bitmap(cache, rm, "alpha_map");
	struct fxm_sheet *sheet;
	unsigned char *b = NULL, *p = NULL, *a = NULL;
	unsigned long bw = 0, bh = 0, pw = 0, ph = 0, aw = 0, ah = 0, step = 1, x, y;
	struct h3_cache_tag t;
	long sequence_count, sprite_count, i;
	unsigned long sequences, sprites;
	short k;
	boolean palettized, alpha_mapped, black_point;

	fxm_rm_option(cache, rm, "albedo", &albedo);
	fxm_rm_option(cache, rm, "blend_mode", &blend);
	fxm_rm_option(cache, rm, "black_point", &black);
	palettized = strstr(albedo, "palettized") != NULL && palette != NONE;
	alpha_mapped = strstr(albedo, "alpha") != NULL && alpha != NONE;
	black_point = !strcmp(black, "on") && black_most > 0.0f;
	if (base == NONE)
		return NONE;
	for (k = 0; k < fxm.sheet_count; k++)
	{
		sheet = &fxm.sheets[k];
		if (sheet->base == base && sheet->palettized == palettized && sheet->alpha_mapped == alpha_mapped && sheet->black_point == black_point &&
			(!palettized || (sheet->palette == palette && sheet->palette_v == palette_v)) && (!alpha_mapped || sheet->alpha == alpha) &&
			(!black_point || sheet->black_most == black_most))
		{
			return k;
		}
	}
	if (fxm.sheet_count >= FXM_SHEETS)
		return NONE;
	h3_bitmap_image_read_rgba(cache, base, 0, &b, &bw, &bh);
	if (palettized)
		h3_bitmap_image_read_rgba(cache, palette, 0, &p, &pw, &ph);
	if (alpha_mapped && alpha != base)
		h3_bitmap_image_read_rgba(cache, alpha, 0, &a, &aw, &ah);
	if (!b || bw < 1 || bh < 1 || bw > 2048 || bh > 2048 || (palettized && !p) || (alpha_mapped && alpha != base && !a))
	{
		platform_log("h3 menu effects: %s: its maps not read", h3_cache_tag_name(cache, base));
		h3_bitmap_free(b), h3_bitmap_free(p), h3_bitmap_free(a);
		return NONE;
	}
	while (bw / step > most || bh / step > most)
		step *= 2;
	sheet = &fxm.sheets[fxm.sheet_count];
	memset(sheet, 0, sizeof(*sheet));
	sheet->base = base, sheet->palette = palette, sheet->alpha = alpha;
	sheet->palettized = palettized, sheet->alpha_mapped = alpha_mapped, sheet->black_point = black_point;
	sheet->palette_v = palette_v, sheet->black_most = black_most;
	sheet->added = strcmp(blend, "add_src_times_srcalpha") != 0;     /* (plain additive: not times its alpha) */
	sheet->width = bw / step, sheet->height = bh / step;
	sheet->levels = black_point ? FXM_LEVELS : 1;
	if (sheet->width < 1 || sheet->height < 1 || !(sheet->pixels = malloc(4 * sheet->width * sheet->height)))
	{
		h3_bitmap_free(b), h3_bitmap_free(p), h3_bitmap_free(a);
		return NONE;
	}
	for (y = 0; y < sheet->height; y++)
	{
		for (x = 0; x < sheet->width; x++)
		{
			unsigned long sum[4] = { 0, 0, 0, 0 }, sx, sy;
			unsigned char *out = sheet->pixels + 4 * (y * sheet->width + x);

			for (sy = 0; sy < step; sy++)
			{
				for (sx = 0; sx < step; sx++)
				{
					unsigned char const *texel = b + 4 * ((y * step + sy) * bw + x * step + sx), *rgb = texel;
					unsigned alpha_value = texel[3];

					if (palettized)
						rgb = fxm_texel(p, pw, ph, (float)texel[0] / 255.0f, palette_v);
					if (alpha_mapped && a)
						alpha_value = fxm_texel(a, aw, ah, ((float)(x * step + sx) + 0.5f) / (float)bw, ((float)(y * step + sy) + 0.5f) / (float)bh)[3];
					sum[0] += rgb[2], sum[1] += rgb[1], sum[2] += rgb[0], sum[3] += alpha_value;
				}
			}
			for (k = 0; k < 4; k++)
				out[k] = (unsigned char)(sum[k] / (step * step));
		}
	}
	h3_bitmap_free(b), h3_bitmap_free(p), h3_bitmap_free(a);
	/* (its first sequence's sprites; none: the whole map) */
	if (h3_cache_tag_get(cache, base, &t) && h3_cache_block(cache, t.address + 0x54, 0x40, &sequence_count, &sequences) && sequence_count > 0 &&
		h3_cache_block(cache, sequences + 0x34, 0x20, &sprite_count, &sprites))
	{
		for (i = 0; i < sprite_count && i < FXM_SPRITES; i++)
		{
			for (k = 0; k < 4; k++)
				sheet->sprites[i][k] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)i + 8 + 4 * (unsigned long)k);
			sheet->sprite_count++;
		}
	}
	if (!sheet->sprite_count)
	{
		sheet->sprites[0][0] = 0.0f, sheet->sprites[0][1] = 1.0f, sheet->sprites[0][2] = 0.0f, sheet->sprites[0][3] = 1.0f;
		sheet->sprite_count = 1;
	}
	platform_log("h3 menu effects: sheet %d: %s %lux%lu (read %lux%lu), albedo %s%s%s, blend %s, black point %s (to %.2f: %d levels), %d sprites", (int)fxm.sheet_count,
		h3_cache_tag_name(cache, base), sheet->width, sheet->height, bw, bh, albedo, palettized ? " palette " : "",
		palettized ? h3_cache_tag_name(cache, palette) : "", blend, black, black_most, (int)sheet->levels, (int)sheet->sprite_count);
	return fxm.sheet_count++;
}

/* the sheets' textures made (at a draw: the renderer's own moment), their texels let go: each
black point's level, and of each its smaller copies (FXM_MIPS: each half the one before - these
textures have none of their own, and a beam a few pixels wide drawn from its whole map is dots).
What a texel adds is its colour times its alpha (add_src_times_srcalpha); into the frame's light
(fxm_light) the root of that light, the copies averaged as light */
static void fxm_textures_make(void)
{
	short k, level, mip, c;

	if (fxm.made)
		return;
	fxm.made = TRUE;
	for (k = 0; k < fxm.sheet_count; k++)
	{
		struct fxm_sheet *sheet = &fxm.sheets[k];
		unsigned long n = sheet->width * sheet->height, i;
		float *light = sheet->pixels ? malloc(3 * n * sizeof(float)) : NULL;
		unsigned char *out = light ? malloc(4 * n) : NULL;

		for (level = 0; out && level < sheet->levels; level++)
		{
			/* (the black point's cut: what is under it gone, the rest stretched - an inference of the option's name) */
			float cut = sheet->levels > 1 ? sheet->black_most * (float)level / (float)(sheet->levels - 1) : 0.0f;
			unsigned long w = sheet->width, h = sheet->height, x, y;

			for (i = 0; i < n; i++)
			{
				unsigned char const *t = sheet->pixels + 4 * i;
				float alpha = (float)t[3] / 255.0f;

				if (cut > 0.0f)
					alpha = cut >= 1.0f ? 0.0f : fxm_clamp01((alpha - cut) / (1.0f - cut));
				if (sheet->added)
					alpha = 1.0f;
				for (c = 0; c < 3; c++)
				{
					float v = (float)t[c] / 255.0f;

					light[3 * i + c] = (fxm.in_frame ? v * v : v) * alpha;
				}
			}
			for (mip = 0; mip < FXM_MIPS && w >= 1 && h >= 1; mip++)
			{
				for (i = 0; i < w * h; i++)
				{
					for (c = 0; c < 3; c++)
					{
						float v = light[3 * i + c];

						out[4 * i + c] = (unsigned char)(fxm_clamp01(fxm.in_frame ? sqrtf(v) : v) * 255.0f + 0.5f);
					}
					out[4 * i + 3] = 255;
				}
				sheet->maps[level][mip] = sky_texture((long)w, (long)h, out);
				sheet->mips = mip + 1 > sheet->mips ? mip + 1 : sheet->mips;
				/* (tests: HALO_H3_MENU_FX_DUMP=folder - each sheet's levels written there as it is drawn, a .ppm) */
				if (getenv("HALO_H3_MENU_FX_DUMP") && (mip == 0 || mip == 3))
				{
					char path[512];
					FILE *file;

					snprintf(path, sizeof(path), "%s/sheet%d-level%d-mip%d.ppm", getenv("HALO_H3_MENU_FX_DUMP"), (int)k, (int)level, (int)mip);
					if ((file = fopen(path, "wb")) != NULL)
					{
						fprintf(file, "P6\n%lu %lu\n255\n", w, h);
						for (i = 0; i < w * h; i++)
						{
							unsigned char rgb[3] = { out[4 * i + 2], out[4 * i + 1], out[4 * i] };

							fwrite(rgb, 1, 3, file);
						}
						fclose(file);
					}
				}
				if (w < 8 || h < 8)
					break;
				/* (the next: each texel four's mean) */
				for (y = 0; y < h / 2; y++)
					for (x = 0; x < w / 2; x++)
						for (c = 0; c < 3; c++)
							light[3 * (y * (w / 2) + x) + c] = 0.25f * (light[3 * (2 * y * w + 2 * x) + c] + light[3 * (2 * y * w + 2 * x + 1) + c] +
								light[3 * ((2 * y + 1) * w + 2 * x) + c] + light[3 * ((2 * y + 1) * w + 2 * x + 1) + c]);
				w /= 2, h /= 2;
			}
		}
		free(out);
		free(light);
		free(sheet->pixels);
		sheet->pixels = NULL;
	}
}

/* a sheet's texture for a black point's level, its texels texels_a_pixel to a pixel on the screen */
static struct bitmap_data *fxm_sheet_map(struct fxm_sheet const *sheet, short level, float texels_a_pixel)
{
	short mip = 0;

	while (mip + 1 < sheet->mips && texels_a_pixel >= 2.0f)
		mip++, texels_a_pixel *= 0.5f;
	level = level < 0 ? 0 : level >= sheet->levels ? sheet->levels - 1 : level;
	return sheet->maps[level][mip];
}

/* ---------- private code: the tags read */

static void fxm_system_read(struct h3_cache *cache, unsigned long s, struct fxm_system *system, char const *effect_name, long event, long index)
{
	struct h3_cache_tag t;
	long emitter_count = 0;
	unsigned long emitters = 0, e;
	float zero[FXM_INPUTS] = { 0.0f };
	struct fxm_function palette;

	memset(system, 0, sizeof(*system));
	system->prt3 = h3_cache_reference(cache, s + 4);
	system->location = (short)h3_cache_read32(cache, s + 0x14);
	system->coordinate = h3_cache_read16(cache, s + 0x18);
	system->sheet = NONE;
	if (system->prt3 == NONE || !h3_cache_tag_get(cache, system->prt3, &t) || t.group_tag != 'prt3' || !t.address ||
		!h3_cache_block(cache, s + 0x4C, 0x2F0, &emitter_count, &emitters) || emitter_count < 1)
	{
		platform_log("h3 menu effects: %s event %ld system %ld: not read", effect_name, event, index);
		system->prt3 = NONE;
		return;
	}
	e = emitters;
	system->appearance = h3_cache_read32(cache, t.address + 0x10);
	system->billboard = h3_cache_read16(cache, t.address + 0x14);
	system->center[0] = h3_cache_readf(cache, t.address + 0x1C), system->center[1] = h3_cache_readf(cache, t.address + 0x20);
	fxm_function_read(cache, t.address + 0x9C, &system->color);
	fxm_function_read(cache, t.address + 0xBC, &system->intensity);
	fxm_function_read(cache, t.address + 0xDC, &system->alpha);
	fxm_function_read(cache, t.address + 0x100, &system->frame);
	fxm_function_read(cache, t.address + 0x140, &palette);
	{
		unsigned char shape[1] = { 0 };

		h3_cache_read(cache, e + 4, 1, shape);
		system->shape = shape[0];
	}
	fxm_function_read(cache, e + 0x18, &system->offset);
	fxm_function_read(cache, e + 0x88, &system->radius);
	fxm_function_read(cache, e + 0xA8, &system->angle);
	fxm_function_read(cache, e + 0xE8, &system->start);
	fxm_function_read(cache, e + 0x128, &system->rate);
	fxm_function_read(cache, e + 0x148, &system->life);
	fxm_function_read(cache, e + 0x1C0, &system->velocity);
	fxm_function_read(cache, e + 0x220, &system->size);
	fxm_function_read(cache, e + 0x240, &system->scale);
	fxm_function_read(cache, e + 0x260, &system->tint);
	fxm_function_read(cache, e + 0x280, &system->emitter_alpha);
	fxm_function_read(cache, e + 0x2A0, &system->black);
	system->physics = h3_cache_reference(cache, e + 0x168) != NONE;
	{
		short k;

		for (k = 0; k < 3; k++)
		{
			system->offset_from[k] = h3_cache_readf(cache, e + 0x38 + 4 * (unsigned long)k);
			system->offset_to[k] = h3_cache_readf(cache, e + 0x44 + 4 * (unsigned long)k);
		}
	}
	system->sheet = fxm_sheet_for(cache, t.address + 0x3C, fxm_value(&palette, zero, 0),
		system->black.minimum > system->black.maximum ? system->black.minimum : system->black.maximum, FXM_SHEET_SIDE);
	if (scene_log())
	{
		platform_log("h3 menu effects:   %s event %ld system %ld: %s at location %d (%s), billboard %d, centre offset %.2f %.2f, appearance %lx, sheet %d, emitter shape %d%s%s, offset %.0f %.0f %.0f",
			effect_name, event, index, h3_cache_tag_name(cache, system->prt3), (int)system->location, system->coordinate ? "local" : "world",
			(int)system->billboard, system->center[0], system->center[1], system->appearance, (int)system->sheet, (int)system->shape, emitter_count > 1 ? " (its first emitter alone)" : "",
			system->physics ? ", particle physics (not played)" : "", system->offset_from[0], system->offset_from[1], system->offset_from[2]);
		/* (tests, HALO_H3_MENU_FX_RAW=1: the emitter's words as floats and as hex, 0x00..0x2F0) */
		if (getenv("HALO_H3_MENU_FX_RAW"))
		{
			unsigned long at;

			for (at = 0; at < 0x2F0; at += 0x10)
				platform_log("h3 menu effects:       raw %03lx: %08lx %08lx %08lx %08lx | %.4g %.4g %.4g %.4g", at, (unsigned long)h3_cache_read32(cache, e + at),
					(unsigned long)h3_cache_read32(cache, e + at + 4), (unsigned long)h3_cache_read32(cache, e + at + 8), (unsigned long)h3_cache_read32(cache, e + at + 12),
					h3_cache_readf(cache, e + at), h3_cache_readf(cache, e + at + 4), h3_cache_readf(cache, e + at + 8), h3_cache_readf(cache, e + at + 12));
			for (at = 0; at < 0x4C; at += 0x10)
				platform_log("h3 menu effects:       system raw %03lx: %08lx %08lx %08lx %08lx | %.4g %.4g %.4g %.4g", at, (unsigned long)h3_cache_read32(cache, s + at),
					(unsigned long)h3_cache_read32(cache, s + at + 4), (unsigned long)h3_cache_read32(cache, s + at + 8), (unsigned long)h3_cache_read32(cache, s + at + 12),
					h3_cache_readf(cache, s + at), h3_cache_readf(cache, s + at + 4), h3_cache_readf(cache, s + at + 8), h3_cache_readf(cache, s + at + 12));
			for (at = 0; at < 0x40; at += 0x10)
				platform_log("h3 menu effects:       particle raw %03lx: %08lx %08lx %08lx %08lx | %.4g %.4g %.4g %.4g", at, (unsigned long)h3_cache_read32(cache, t.address + at),
					(unsigned long)h3_cache_read32(cache, t.address + at + 4), (unsigned long)h3_cache_read32(cache, t.address + at + 8), (unsigned long)h3_cache_read32(cache, t.address + at + 12),
					h3_cache_readf(cache, t.address + at), h3_cache_readf(cache, t.address + at + 4), h3_cache_readf(cache, t.address + at + 8), h3_cache_readf(cache, t.address + at + 12));
		}
		fxm_function_log("starting count", &system->start);
		fxm_function_log("rate", &system->rate);
		fxm_function_log("lifespan", &system->life);
		fxm_function_log("velocity", &system->velocity);
		fxm_function_log("radius", &system->radius);
		fxm_function_log("angle", &system->angle);
		fxm_function_log("size", &system->size);
		fxm_function_log("scale", &system->scale);
		fxm_function_log("tint", &system->tint);
		fxm_function_log("alpha", &system->emitter_alpha);
		fxm_function_log("black point", &system->black);
		fxm_function_log("particle colour", &system->color);
		fxm_function_log("particle intensity", &system->intensity);
		fxm_function_log("particle alpha", &system->alpha);
		fxm_function_log("particle frame", &system->frame);
	}
}

static void fxm_beam_read(struct h3_cache *cache, unsigned long part, struct fxm_beam *beam, char const *effect_name, long event)
{
	struct h3_cache_tag t;
	long count = 0;
	unsigned long b = 0;
	unsigned char shape[1] = { 0 };

	memset(beam, 0, sizeof(*beam));
	beam->tag = h3_cache_reference(cache, part + 0x10);
	beam->location = h3_cache_read16(cache, part + 4);
	beam->second = h3_cache_read16(cache, part + 6);
	beam->sheet = NONE;
	if (beam->tag == NONE || !h3_cache_tag_get(cache, beam->tag, &t) || t.group_tag != 'beam' || !t.address ||
		!h3_cache_block(cache, t.address, 0x208, &count, &b) || count < 1)
	{
		platform_log("h3 menu effects: %s event %ld: its beam not read", effect_name, event);
		beam->tag = NONE;
		return;
	}
	h3_cache_read(cache, b + 0x46, 1, shape);
	beam->shape = shape[0];
	beam->tiling[0] = h3_cache_readf(cache, b + 0x48), beam->tiling[1] = h3_cache_readf(cache, b + 0x4C);
	beam->scrolling[0] = h3_cache_readf(cache, b + 0x50), beam->scrolling[1] = h3_cache_readf(cache, b + 0x54);
	fxm_function_read(cache, b + 0x68, &beam->length);
	fxm_function_read(cache, b + 0x88, &beam->offset);
	fxm_function_read(cache, b + 0x118, &beam->thickness);
	fxm_function_read(cache, b + 0x138, &beam->color);
	fxm_function_read(cache, b + 0x158, &beam->alpha);
	fxm_function_read(cache, b + 0x1B8, &beam->intensity);
	beam->sheet = fxm_sheet_for(cache, b + 4, 0.0f, 0.0f, 1024);
	if (scene_log())
	{
		platform_log("h3 menu effects:   %s event %ld beam %s%s: from location %d towards %d, shape %d, uv tiling %.4g %.4g scrolling %.4g %.4g, sheet %d",
			effect_name, event, h3_cache_tag_name(cache, beam->tag), count > 1 ? " (its first system alone)" : "", (int)beam->location, (int)beam->second,
			(int)beam->shape, beam->tiling[0], beam->tiling[1], beam->scrolling[0], beam->scrolling[1], (int)beam->sheet);
		fxm_function_log("length", &beam->length);
		fxm_function_log("thickness", &beam->thickness);
		fxm_function_log("colour", &beam->color);
		fxm_function_log("alpha", &beam->alpha);
		fxm_function_log("intensity", &beam->intensity);
	}
}

static void fxm_effect_read(struct h3_cache *cache, long tag, struct fxm_effect *effect)
{
	struct h3_cache_tag t;
	long location_count = 0, event_count = 0, i, k;
	unsigned long locations = 0, events = 0;
	char const *name = tag != NONE ? h3_cache_tag_name(cache, tag) : "";

	name = strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
	memset(effect, 0, sizeof(*effect));
	effect->tag = tag;
	strncpy(effect->name, name, sizeof(effect->name) - 1);
	name = effect->name;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'effe' || !t.address ||
		!h3_cache_block(cache, t.address + 0x2C, 0x44, &event_count, &events) || event_count < 1)
	{
		return;
	}
	effect->parallel = (h3_cache_read32(cache, t.address) & 2) != 0;
	if (h3_cache_block(cache, t.address + 0x20, 0xC, &location_count, &locations))
	{
		for (i = 0; i < location_count && i < FXM_LOCATIONS; i++)
		{
			strncpy(effect->locations[i], h3_cache_string(cache, h3_cache_read32(cache, locations + 0xC * (unsigned long)i)), sizeof(effect->locations[i]) - 1);
			effect->location_count++;
		}
	}
	platform_log("h3 menu effects: %s: %ld events %s, %ld locations", h3_cache_tag_name(cache, tag), event_count,
		effect->parallel ? "in parallel" : "one after another", location_count);
	for (i = 0; i < event_count && i < FXM_EVENTS; i++)
	{
		unsigned long v = events + 0x44 * (unsigned long)i, parts = 0, systems = 0;
		long part_count = 0, system_count = 0;
		struct fxm_event *event = &effect->events[effect->event_count++];

		event->skip = h3_cache_readf(cache, v + 0xC);
		event->delay[0] = h3_cache_readf(cache, v + 0x10), event->delay[1] = h3_cache_readf(cache, v + 0x14);
		event->duration[0] = h3_cache_readf(cache, v + 0x18), event->duration[1] = h3_cache_readf(cache, v + 0x1C);
		if (scene_log())
			platform_log("h3 menu effects:  %s event %ld: delay %.3g..%.3g, duration %.3g..%.3g, skip %.2f", name, i, event->delay[0], event->delay[1],
				event->duration[0], event->duration[1], event->skip);
		if (h3_cache_block(cache, v + 0x20, 0x60, &part_count, &parts))
		{
			for (k = 0; k < part_count; k++)
			{
				unsigned long q = parts + 0x60 * (unsigned long)k, group = h3_cache_read32(cache, q + 0xC);

				if (group == 'beam' && event->beam_count < FXM_EVENT_BEAMS)
				{
					fxm_beam_read(cache, q, &event->beams[event->beam_count], name, i);
					if (event->beams[event->beam_count].tag != NONE)
						event->beam_count++;
				}
				else if (group == 'snd!')
				{
					event->sound = TRUE;
					if (scene_log())
						platform_log("h3 menu effects:   %s event %ld: sound %s", name, i, h3_cache_tag_name(cache, h3_cache_reference(cache, q + 0x10)));
				}
				else
					platform_log("h3 menu effects: %s event %ld part %ld: a %.4s (not played)", name, i, k, (char const *)h3_cache_at(cache, q + 0xC, 4));
			}
		}
		if (h3_cache_block(cache, v + 0x38, 0x5C, &system_count, &systems))
		{
			for (k = 0; k < system_count && event->system_count < FXM_EVENT_SYSTEMS; k++)
			{
				fxm_system_read(cache, systems + 0x5C * (unsigned long)k, &event->systems[event->system_count], name, i, k);
				if (event->systems[event->system_count].prt3 != NONE)
					event->system_count++;
			}
		}
	}
	effect->read = TRUE;
}

/* an object tag's attached effect whose name ends with wanted (NONE), and its model's markers by
their names (each the group's first) and the node named node_name (NONE) */
static long fxm_object_read(struct h3_cache *cache, unsigned long group, char const *object_name, char const *wanted, char const (*names)[32], short name_count,
	struct fxm_marker *markers, char const *node_name, short *node_index, float *node_rest)
{
	long tag = h3_cache_find_tag(cache, group, object_name), found = NONE, count, i, k, model, mode;
	struct h3_cache_tag t, m;
	unsigned long elements;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address)
		return NONE;
	if (h3_cache_block(cache, t.address + 0xBC, 0x20, &count, &elements))
	{
		for (i = 0; i < count && found == NONE; i++)
		{
			long attached = h3_cache_reference(cache, elements + 0x20 * (unsigned long)i);
			char const *name = attached != NONE ? h3_cache_tag_name(cache, attached) : "";

			if (strlen(name) >= strlen(wanted) && !strcmp(name + strlen(name) - strlen(wanted), wanted))
				found = attached;
		}
	}
	model = h3_cache_reference(cache, t.address + 0x34);
	if (found == NONE || model == NONE || !h3_cache_tag_get(cache, model, &m) || !m.address || (mode = h3_cache_reference(cache, m.address)) == NONE ||
		!h3_cache_tag_get(cache, mode, &m) || !m.address)
	{
		return found;
	}
	if (node_name && h3_cache_block(cache, m.address + 0x30, 0x60, &count, &elements))
	{
		for (i = 0; i < count; i++)
		{
			unsigned long n = elements + 0x60 * (unsigned long)i;

			if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, n)), node_name))
			{
				*node_index = (short)i;
				for (k = 0; k < 3; k++)
					node_rest[k] = h3_cache_readf(cache, n + 0xC + 4 * (unsigned long)k);
				for (k = 0; k < 4; k++)
					node_rest[3 + k] = h3_cache_readf(cache, n + 0x18 + 4 * (unsigned long)k);
			}
		}
	}
	if (h3_cache_block(cache, m.address + 0x3C, 0x10, &count, &elements))
	{
		for (i = 0; i < count; i++)
		{
			unsigned long g = elements + 0x10 * (unsigned long)i, marker;
			char const *name = h3_cache_string(cache, h3_cache_read32(cache, g));
			long marker_count;

			for (k = 0; k < name_count; k++)
			{
				unsigned char node[1] = { 0 };
				short c;

				if (strcmp(names[k], name) || markers[k].found || !h3_cache_block(cache, g + 4, 0x24, &marker_count, &marker) || marker_count < 1)
					continue;
				h3_cache_read(cache, marker + 2, 1, node);
				markers[k].found = TRUE;
				markers[k].node = (short)(signed char)node[0];
				for (c = 0; c < 3; c++)
					markers[k].translation[c] = h3_cache_readf(cache, marker + 4 + 4 * (unsigned long)c);
				for (c = 0; c < 4; c++)
					markers[k].rotation[c] = h3_cache_readf(cache, marker + 0x10 + 4 * (unsigned long)c);
				if (scene_log())
					platform_log("h3 menu effects: %s marker %s: node %d at %.1f %.1f %.1f, rotation %.3f %.3f %.3f %.3f", object_name, name, (int)markers[k].node,
						markers[k].translation[0], markers[k].translation[1], markers[k].translation[2], markers[k].rotation[0], markers[k].rotation[1],
						markers[k].rotation[2], markers[k].rotation[3]);
			}
		}
	}
	return found;
}

/* the cruisers' animations' target node: its place a frame in the root's (graph_read's decode) */
static void fxm_targets_read(struct h3_cache *cache)
{
	long jmad = h3_cache_find_tag(cache, 'jmad', h3s.movers[2].graph);
	struct h2_graph_source source;
	struct h3_animation_source *opened;
	char why[160];
	unsigned long group_tag, address, nodes = 0, animations = 0;
	long node_count = 0, animation_count = 0, i, f;
	short m;

	why[0] = 0;
	if (fxm.target_node < 0 || jmad == NONE || !(opened = h3_animation_source_open(cache, jmad, &source, why, sizeof(why))))
		return;
	if (source.tag_get(source.context, jmad, &group_tag, &address) &&
		source.block(source.context, address + source.layout->nodes, source.layout->node_size, &node_count, &nodes) &&
		source.block(source.context, address + source.layout->animations, source.layout->animation_size, &animation_count, &animations) &&
		node_count > fxm.target_node && node_count <= H3S_MAXIMUM_NODES)
	{
		for (i = 0; i < animation_count; i++)
		{
			unsigned char const *e = source.at(source.context, animations + source.layout->animation_size * (unsigned long)i, source.layout->animation_size);
			unsigned char entry[0x100], sets[H3S_MAXIMUM_NODES + 1];
			char text[64] = "";
			unsigned long id = 0;
			short frames = 0;
			struct h2_animation_data d;
			struct h2_animation_pose *poses;

			if (!e)
				continue;
			memcpy(entry, e, source.layout->animation_size < sizeof(entry) ? source.layout->animation_size : sizeof(entry));
			memcpy(&id, entry, 4);
			memcpy(&frames, entry + source.layout->a_frames, 2);
			source.string(source.context, id, text, sizeof(text));
			for (m = 0; m < 2; m++)
			{
				if (strcmp(h3s.movers[2 + m].animations[0], text) || fxm.targets[m] || frames < 1 || frames > FXM_CRUISER_FRAMES ||
					!source.animation_data(source.context, animations + source.layout->animation_size * (unsigned long)i, &d) || !d.bytes ||
					!(poses = calloc((size_t)frames * (size_t)node_count, sizeof(*poses))))
				{
					continue;
				}
				for (f = 0; f < (long)frames * node_count; f++)
					poses[f].rotation[3] = 1.0f, poses[f].scale = 1.0f;
				memset(sets, 0, sizeof(sets));
				if (h2_animation_blocks_decode(poses, sets, (short)node_count, frames, d.bytes, d.static_size, d.animated_size, d.static_flags, d.animated_flags) &&
					(fxm.targets[m] = calloc((size_t)frames, sizeof(*fxm.targets[m]))))
				{
					struct h2_animation_pose const *first = &poses[fxm.target_node], *middle = &poses[(frames / 2) * node_count + fxm.target_node];

					fxm.target_frames[m] = frames;
					fxm.target_moves[m] = sets[fxm.target_node] != 0;
					for (f = 0; f < frames; f++)
					{
						memcpy(fxm.targets[m][f], poses[f * node_count + fxm.target_node].translation, 12);
						memcpy(fxm.targets[m][f] + 3, poses[f * node_count + fxm.target_node].rotation, 16);
					}
					platform_log("h3 menu effects: %s: its node %d (the beam's target) %s: %.1f %.1f %.1f (turn %.2f %.2f %.2f %.2f) at its first frame, "
						"%.1f %.1f %.1f at its middle", text, (int)fxm.target_node, fxm.target_moves[m] ? "is moved by it" : "is not moved by it (the model's rest)",
						first->translation[0], first->translation[1], first->translation[2], first->rotation[0], first->rotation[1], first->rotation[2],
						first->rotation[3], middle->translation[0], middle->translation[1], middle->translation[2]);
				}
				free(poses);
			}
		}
	}
	h3_animation_source_close(opened);
}

/* ---------- private code: the fingerprint (HALO_H3_FX_FINGERPRINT, h3_fx_tags.h) */

/* a function evaluated on the grid: each input its x, its range input the
range's (when another input); its value, fraction and colour */
static void fxm_fingerprint_function(struct h3fxt_hash *h, struct fxm_function const *f)
{
	int xi, ri, k;

	h3fxt_hash_long(h, f->present);
	for (xi = 0; xi < H3FXT_GRID_X; xi++)
	{
		for (ri = 0; ri < H3FXT_GRID_RANGE; ri++)
		{
			float in[FXM_INPUTS], rgb[3];

			for (k = 0; k < FXM_INPUTS; k++)
				in[k] = h3fxt_grid_x(xi);
			if ((f->range & (FXM_INPUTS - 1)) != (f->input & (FXM_INPUTS - 1)))
				in[f->range & (FXM_INPUTS - 1)] = h3fxt_grid_range(ri);
			h3fxt_hash_float(h, fxm_value(f, in, (unsigned long)(xi * H3FXT_GRID_RANGE + ri)));
			h3fxt_hash_float(h, fxm_fraction(f, in, (unsigned long)(xi * H3FXT_GRID_RANGE + ri)));
			fxm_color(f, in, rgb);
			h3fxt_hash_bytes(h, rgb, sizeof(rgb));
		}
	}
}

static void fxm_fingerprint_effect(struct h3fxt_hash *h, struct fxm_effect const *effect)
{
	short e, s, k;

	h3fxt_hash_long(h, effect->read);
	h3fxt_hash_long(h, effect->parallel);
	h3fxt_hash_long(h, effect->tag);
	h3fxt_hash_string(h, effect->name);
	h3fxt_hash_long(h, effect->location_count);
	h3fxt_hash_long(h, effect->event_count);
	for (k = 0; k < effect->location_count; k++)
		h3fxt_hash_string(h, effect->locations[k]);
	for (e = 0; e < effect->event_count; e++)
	{
		struct fxm_event const *event = &effect->events[e];

		h3fxt_hash_float(h, event->skip);
		h3fxt_hash_bytes(h, event->delay, sizeof(event->delay));
		h3fxt_hash_bytes(h, event->duration, sizeof(event->duration));
		h3fxt_hash_long(h, event->system_count);
		h3fxt_hash_long(h, event->beam_count);
		h3fxt_hash_long(h, event->sound);
		for (s = 0; s < event->system_count; s++)
		{
			struct fxm_system const *system = &event->systems[s];
			struct fxm_function const *functions[] = { &system->color, &system->intensity, &system->alpha, &system->frame, &system->offset, &system->radius,
				&system->angle, &system->start, &system->rate, &system->life, &system->velocity, &system->size, &system->scale, &system->tint,
				&system->emitter_alpha, &system->black };

			h3fxt_hash_long(h, system->prt3);
			h3fxt_hash_long(h, system->location);
			h3fxt_hash_long(h, system->coordinate);
			h3fxt_hash_long(h, system->billboard);
			h3fxt_hash_long(h, system->sheet);
			h3fxt_hash_long(h, (long)system->appearance);
			h3fxt_hash_bytes(h, system->center, sizeof(system->center));
			h3fxt_hash_long(h, system->shape);
			h3fxt_hash_long(h, system->physics);
			h3fxt_hash_bytes(h, system->offset_from, sizeof(system->offset_from));
			h3fxt_hash_bytes(h, system->offset_to, sizeof(system->offset_to));
			/* (read directly by the player: the black point's most) */
			h3fxt_hash_float(h, system->black.minimum > system->black.maximum ? system->black.minimum : system->black.maximum);
			for (k = 0; k < (short)NUMBEROF(functions); k++)
				fxm_fingerprint_function(h, functions[k]);
		}
		for (s = 0; s < event->beam_count; s++)
		{
			struct fxm_beam const *beam = &event->beams[s];
			struct fxm_function const *functions[] = { &beam->length, &beam->offset, &beam->thickness, &beam->color, &beam->alpha, &beam->intensity };

			h3fxt_hash_long(h, beam->tag);
			h3fxt_hash_long(h, beam->location);
			h3fxt_hash_long(h, beam->second);
			h3fxt_hash_long(h, beam->sheet);
			h3fxt_hash_long(h, beam->shape);
			h3fxt_hash_bytes(h, beam->tiling, sizeof(beam->tiling));
			h3fxt_hash_bytes(h, beam->scrolling, sizeof(beam->scrolling));
			for (k = 0; k < (short)NUMBEROF(functions); k++)
				fxm_fingerprint_function(h, functions[k]);
		}
	}
}

static void fxm_fingerprint(void)
{
	struct h3fxt_hash all, piece;
	short k;

	if (!h3fxt_fingerprint_level())
		return;
	h3fxt_hash_begin(&all);
	h3fxt_hash_begin(&piece);
	fxm_fingerprint_effect(&piece, &fxm.lightning);
	if (h3fxt_fingerprint_level() > 1)
		h3fxt_hash_log("menu", "lightning", &piece);
	h3fxt_hash_hash(&all, &piece);
	h3fxt_hash_begin(&piece);
	fxm_fingerprint_effect(&piece, &fxm.digging);
	if (h3fxt_fingerprint_level() > 1)
		h3fxt_hash_log("menu", "digging", &piece);
	h3fxt_hash_hash(&all, &piece);
	h3fxt_hash_begin(&piece);
	h3fxt_hash_long(&piece, fxm.sheet_count);
	for (k = 0; k < fxm.sheet_count; k++)
	{
		struct fxm_sheet const *sheet = &fxm.sheets[k];

		h3fxt_hash_long(&piece, sheet->base);
		h3fxt_hash_long(&piece, sheet->palette);
		h3fxt_hash_long(&piece, sheet->alpha);
		h3fxt_hash_long(&piece, sheet->palettized);
		h3fxt_hash_long(&piece, sheet->alpha_mapped);
		h3fxt_hash_long(&piece, sheet->black_point);
		h3fxt_hash_long(&piece, sheet->added);
		h3fxt_hash_float(&piece, sheet->palette_v);
		h3fxt_hash_float(&piece, sheet->black_most);
		h3fxt_hash_long(&piece, (long)sheet->width);
		h3fxt_hash_long(&piece, (long)sheet->height);
		h3fxt_hash_long(&piece, sheet->levels);
		h3fxt_hash_long(&piece, sheet->sprite_count);
		h3fxt_hash_bytes(&piece, sheet->sprites, sizeof(sheet->sprites[0]) * (unsigned long)sheet->sprite_count);
		if (sheet->pixels)
			h3fxt_hash_bytes(&piece, sheet->pixels, 4 * sheet->width * sheet->height);
	}
	if (h3fxt_fingerprint_level() > 1)
		h3fxt_hash_log("menu", "sheets", &piece);
	h3fxt_hash_hash(&all, &piece);
	h3fxt_hash_log("menu", "all", &all);
}

static void fxm_read(struct h3_cache *cache)
{
	static char const beam_names[2][32] = { "fx_digging_beam", "fx_digging_beam_target" };
	long lightning, digging;
	short k;

	if (fxm.read)
		return;
	fxm.read = TRUE;
	fxm.target_node = NONE;
	if (getenv("HALO_H3_MENU_FX_TAGS") && !atoi(getenv("HALO_H3_MENU_FX_TAGS")))
	{
		platform_log("h3 menu effects: HALO_H3_MENU_FX_TAGS=0: the stand-ins");
		return;
	}
	/* (the lightning's locations name its markers: the effect first) */
	lightning = fxm_object_read(cache, 'mach', "objects\\skies\\storm\\storm_main_menu", "lightning_bolt_random_main_menu", NULL, 0, NULL, NULL, NULL, NULL);
	fxm_effect_read(cache, lightning, &fxm.lightning);
	if (fxm.lightning.read)
	{
		fxm_object_read(cache, 'mach', "objects\\skies\\storm\\storm_main_menu", "lightning_bolt_random_main_menu", (char const (*)[32])fxm.lightning.locations,
			fxm.lightning.location_count, fxm.storm_markers, NULL, NULL, NULL);
		for (k = 0; k < fxm.lightning.location_count; k++)
		{
			if (!fxm.storm_markers[k].found)
				platform_log("h3 menu effects: the storm has no marker %s: its event is not played", fxm.lightning.locations[k]);
		}
	}
	else
		platform_log("h3 menu effects: the storm's lightning effect not read (the stand-in)");
	digging = fxm_object_read(cache, 'scen', "objects\\vehicles\\cov_cruiser\\cov_cruiser_digging", "digging_beam", beam_names, 2, fxm.beam_markers,
		"digging_beam_target", &fxm.target_node, fxm.target_rest);
	fxm_effect_read(cache, digging, &fxm.digging);
	if (fxm.digging.read && (!fxm.beam_markers[0].found || fxm.digging.location_count < 1 || strcmp(fxm.digging.locations[0], beam_names[0])))
		fxm.digging.read = FALSE;
	if (fxm.digging.read)
		fxm_targets_read(cache);
	else
		platform_log("h3 menu effects: the cruisers' digging beam effect not read (the stand-in)");
	fxm_fingerprint();
}

/* ---------- private code: the effects played */

static void fxm_turn(float const *q, float x, float y, float z, real_vector3d *out)
{
	float v[3] = { x, y, z }, turned[3];

	quaternion_turn(q, v, turned);
	out->i = turned[0], out->j = turned[1], out->k = turned[2];
}

/* a cycle's times: each event after its delay, for its duration - in parallel, or one after
another */
static void fxm_cycle(struct fxm_instance *instance, float now)
{
	struct fxm_effect const *effect = instance->effect;
	float t = now, last = now;
	short e, s, k;

	for (e = 0; e < effect->event_count; e++)
	{
		struct fxm_event const *event = &effect->events[e];
		float from = effect->parallel ? now : t;

		instance->begin[e] = from + event->delay[0] + (event->delay[1] - event->delay[0]) * fxm_random();
		instance->end[e] = instance->begin[e] + event->duration[0] + (event->duration[1] - event->duration[0]) * fxm_random();
		instance->fired[e] = event->skip > 0.0f && fxm_random() < event->skip;
		t = instance->end[e];
		if (t > last)
			last = t;
		for (s = 0; s < FXM_EVENT_SYSTEMS; s++)
		{
			instance->owed[e][s] = 0.0f;
			for (k = 0; k < 3; k++)
				instance->randoms[e][s][k] = fxm_random();
		}
		for (k = 0; k < 3; k++)
			instance->beam_randoms[e][k] = fxm_random();
	}
	instance->cycle_end = last;
	instance->started = TRUE;
}

static void fxm_emit(struct fxm_instance *instance, short e, short s, float now, float event_age)
{
	struct fxm_system const *system = &instance->effect->events[e].systems[s];
	short location = system->location >= 0 && system->location < FXM_LOCATIONS ? system->location : 0, k;
	struct fxm_particle *particle = NULL;
	real_vector3d const *forward = &instance->forward[location], *left = &instance->left[location], *up = &instance->up[location];
	float speed, angle, radius, around, spread, offset, o[3], c, sn;

	if (!instance->located[location])
		return;
	for (k = 0; k < FXM_PARTICLES && !particle; k++)
	{
		if (!fxm.particles[k].used)
			particle = &fxm.particles[k];
	}
	if (!particle)
		return;
	memset(particle, 0, sizeof(*particle));
	particle->used = TRUE;
	particle->held = instance->held == e && !instance->effect->events[e].beam_count;
	particle->instance = instance;
	particle->system = system;
	particle->born = now;
	particle->seed = (unsigned long)(fxm_random() * 65535.0f);
	/* (an emitter's and a particle's inputs: 0 the particle's age, 1 the system's, 2 and 3 a random
	of each, 4..7 the particle's correlations, 8 and 9 the system's, 10 its emission's time, 11 the
	level of detail, 12 the game's time, 13 and 14 the effect's scales) */
	particle->in[1] = event_age;
	particle->in[2] = fxm_random();
	particle->in[3] = instance->randoms[e][s][0];
	for (k = 4; k < 8; k++)
		particle->in[k] = fxm_random();
	particle->in[8] = instance->randoms[e][s][1], particle->in[9] = instance->randoms[e][s][2];
	particle->in[10] = event_age;
	particle->in[11] = particle->in[13] = particle->in[14] = 1.0f;
	particle->in[12] = now;
	particle->life = fxm_value(&system->life, particle->in, 0);
	if (particle->life < 0.01f)
		particle->life = 0.01f;
	speed = fxm_value(&system->velocity, particle->in, 0);
	angle = fxm_value(&system->angle, particle->in, 0) * 0.017453293f;
	radius = fxm_value(&system->radius, particle->in, 0);
	offset = fxm_fraction(&system->offset, particle->in, 0);
	for (k = 0; k < 3; k++)
		o[k] = system->offset_from[k] + (system->offset_to[k] - system->offset_from[k]) * (system->offset.present ? offset : 0.0f);
	around = 6.2831853f * fxm_random();
	spread = 6.2831853f * fxm_random();
	/* (shape 4, a tube: from its radius' ring; the others from within it) */
	if (system->shape != 4)
		radius *= sqrtf(fxm_random());
	c = cosf(around) * radius, sn = sinf(around) * radius;
	particle->position.x = o[0] * forward->i + (o[1] + c) * left->i + (o[2] + sn) * up->i;
	particle->position.y = o[0] * forward->j + (o[1] + c) * left->j + (o[2] + sn) * up->j;
	particle->position.z = o[0] * forward->k + (o[1] + c) * left->k + (o[2] + sn) * up->k;
	if (!system->coordinate)
	{
		particle->position.x += instance->at[location].x;
		particle->position.y += instance->at[location].y;
		particle->position.z += instance->at[location].z;
	}
	c = cosf(angle), sn = sinf(angle);
	particle->direction.i = c * forward->i + sn * (cosf(spread) * left->i + sinf(spread) * up->i);
	particle->direction.j = c * forward->j + sn * (cosf(spread) * left->j + sinf(spread) * up->j);
	particle->direction.k = c * forward->k + sn * (cosf(spread) * left->k + sinf(spread) * up->k);
	particle->velocity.i = particle->direction.i * speed;
	particle->velocity.j = particle->direction.j * speed;
	particle->velocity.k = particle->direction.k * speed;
	particle->mirror_u = (system->appearance & 1) && fxm_random() < 0.5f;
	particle->mirror_v = (system->appearance & 2) && fxm_random() < 0.5f;
	particle->turn = (system->appearance & 4) ? 6.2831853f * fxm_random() : 0.0f;
}

/* a colour's light of a strength as the frame takes it. Into the frame's light (before the pass):
this engine's frame holds the square root of Halo 3's light made at the level's exposure
(h3_frame.c) - so the root of the colour, of its strength and of that exposure; the pass squares
it, exposes it, blooms it and tone-maps it with the scene. Over the finished frame
(HALO_H3_MENU_FX_FRAME=0): the colour times its strength, the screen's own. at: where in the
world (the pass's haze over the plain: below) */
static void fxm_light(float const *color, float strength, real_point3d const *at, float *rgb)
{
	float scale = fxm.in_frame ? sqrtf((strength > 0.0f ? strength : 0.0f) * fxm.made_exposure) : strength, left[3] = { 1.0f, 1.0f, 1.0f };
	short k;

	/* (round 11: under the horizon the frame's pass draws the level's atmosphere over the sky's pixels as far as
	the plain - h3_frame.h's sky_ground - and takes that much of whatever light is there, this one's too: a beam
	950 units off was dimmed as the plain thousands of units behind it is, and gone in the band under the horizon
	(the haze leaves 0.01 to nothing of a sky pixel there). The effects stand BEFORE that haze, and their render
	methods' fog is off. What the pass takes of their light cannot be given beforehand (hundreds of times over),
	so it is drawn again over the finished frame (h3_menu_scene_draw: fxm.over_haze) - the part 1 less what the
	pass left, at the frame's exposure, its root as the screen's own; that part has no bloom.
	HALO_H3_MENU_FX_HAZE=1: under the haze, as round 10) */
	if (fxm.over_haze)
	{
		float eye[3], ray[3];

		eye[0] = render.camera.position.x, eye[1] = render.camera.position.y, eye[2] = render.camera.position.z;
		ray[0] = at->x - eye[0], ray[1] = at->y - eye[1], ray[2] = at->z - eye[2];
		h3_frame_sky_ground_extinction(eye, ray, left);
		scale = sqrtf((strength > 0.0f ? strength : 0.0f) * fxm.shown_exposure);
		for (k = 0; k < 3; k++)
			rgb[k] = (fxm.color_light ? sqrtf(color[k] > 0.0f ? color[k] : 0.0f) : color[k]) * scale * sqrtf(left[k] < 1.0f ? 1.0f - left[k] : 0.0f);
		return;
	}
	/* (round 11: a tag's colour is the light's own, so its root goes with the strength's - round 10 took the colour as
	the root itself, its light the colour's square: the dig's beam, 6 40 235 of 255 along its first half, was then a pure
	blue. An inference from the 360's capture: there the beam's first third adds red and green to the plain in nearly the
	measure the white bolt beside it does - red about half of blue's, which the colour as light gives at the menu's
	exposure (0.02 x 1.5 x 8 = 0.3 of the screen's most, blue and green past it) and its square cannot (0.006).
	HALO_H3_MENU_FX_COLOR_LIGHT=0: round 10's) */
	for (k = 0; k < 3; k++)
		rgb[k] = (fxm.in_frame && fxm.color_light ? sqrtf(color[k] > 0.0f ? color[k] : 0.0f) : color[k]) * scale;
}

/* (h3_frame.c's, read by d3d8_gl.c: a screen quad drawn at that depth and tested against the target's - under 0: none) */
extern float halo_h3_screen_quad_depth;

/* a world point's depth in the frame, as the scene's own was drawn (the frame's projection: 0 at the
near clip, 1 at the far). Past the far clip 1: before the sky - the storm, the plain and the
cruisers are drawn as sky, which leaves the depth as it was cleared -, behind everything else.
Under 0: not tested (HALO_H3_MENU_FX_DEPTH=0) */
static float fxm_depth(real_point3d const *at)
{
	real_point3d view;
	float z, w;

	if (!fxm.depth)
		return -1.0f;
	matrix4x3_transform_point(&render.frustum.world_to_view, at, &view);
	z = render.frustum.projection_matrix[0][2] * view.x + render.frustum.projection_matrix[1][2] * view.y + render.frustum.projection_matrix[2][2] * view.z +
		render.frustum.projection_matrix[3][2];
	w = render.frustum.projection_matrix[0][3] * view.x + render.frustum.projection_matrix[1][3] * view.y + render.frustum.projection_matrix[2][3] * view.z +
		render.frustum.projection_matrix[3][3];
	if (w < 0.0001f)
		return 0.0f;
	z /= w;
	return z < 0.0f ? 0.0f : z > 1.0f ? 1.0f : z;
}

/* a quad of four screen points (left top, right top, right bottom, left bottom), a texture's part
on it, each corner its light - as many added passes as its light is over 1; at a depth of the
frame's (fxm_depth: what is nearer hides it, pixel by pixel), or under 0 over everything */
static void fxm_quad(struct bitmap_data *bitmap, float const *xs, float const *ys, float const *us, float const *vs, float (*rgb)[3], float depth)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	short k, c, pass;

	if (!bitmap)
		return;
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = 3; /* (added) */
	parameters.map[0] = bitmap;
	for (pass = 0; pass < FXM_PASSES; pass++)
	{
		boolean any = FALSE;

		for (k = 0; k < 4; k++)
		{
			pixel32 color = 0xFF;

			for (c = 0; c < 3; c++)
			{
				float v = rgb[k][c] - (float)pass;

				v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
				any |= v > 0.004f;
				color = (color << 8) | (pixel32)(v * 255.0f + 0.5f);
			}
			vertices[k].position.x = xs[k];
			vertices[k].position.y = ys[k];
			vertices[k].texture_coordinates.x = us[k];
			vertices[k].texture_coordinates.y = vs[k];
			vertices[k].color = color;
		}
		if (!any)
			break;
		halo_h3_screen_quad_depth = depth;
		rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
		halo_h3_screen_quad_depth = -1.0f;
	}
}

/* the camera's right, up and back in the world (the frame's world to view: its rows) */
static void fxm_camera_axes(real_vector3d *right, real_vector3d *up, real_vector3d *back)
{
	real_matrix4x3 const *m = &render.frustum.world_to_view;

	right->i = m->forward.i, right->j = m->left.i, right->k = m->up.i;
	up->i = m->forward.j, up->j = m->left.j, up->k = m->up.j;
	back->i = m->forward.k, back->j = m->left.k, back->k = m->up.k;
}

static void fxm_cross(real_vector3d const *a, real_vector3d const *b, real_vector3d *out)
{
	real_vector3d c;

	c.i = a->j * b->k - a->k * b->j;
	c.j = a->k * b->i - a->i * b->k;
	c.k = a->i * b->j - a->j * b->i;
	*out = c;
}

static boolean fxm_normalize(real_vector3d *v)
{
	float length = sqrtf(v->i * v->i + v->j * v->j + v->k * v->k);

	if (length < 0.0001f)
		return FALSE;
	v->i /= length, v->j /= length, v->k /= length;
	return TRUE;
}

static void fxm_particle_draw(struct fxm_particle *particle, float now, float step)
{
	struct fxm_system const *system = particle->system;
	struct fxm_instance const *instance = particle->instance;
	struct fxm_sheet const *sheet = system->sheet != NONE ? &fxm.sheets[system->sheet] : NULL;
	short location = system->location >= 0 && system->location < FXM_LOCATIONS ? system->location : 0, k, sprite, level = 0;
	float age = particle->held ? fxm.hold_age : (now - particle->born) / particle->life, size, alpha, intensity, tint[3], color[3], black, frame;
	float xs[4], ys[4], us[4], vs[4], rgb[4][3], half_x, half_y, const *part, l, r, t, b, x0 = -1.0f, x1 = 1.0f, y0 = 1.0f, y1 = -1.0f;
	real_point3d centre;
	real_vector3d right, up, back, axis_x, axis_y;
	unsigned long tick = particle->seed + (unsigned long)(now * 30.0f);

	if (age >= 1.0f || age < 0.0f)
	{
		particle->used = FALSE;
		return;
	}
	if (!particle->held)
	{
		particle->position.x += particle->velocity.i * step;
		particle->position.y += particle->velocity.j * step;
		particle->position.z += particle->velocity.k * step;
	}
	if (!sheet)
		return;
	particle->in[0] = age;
	particle->in[12] = now;
	size = fxm_value(&system->size, particle->in, tick) * (system->scale.present ? fxm_value(&system->scale, particle->in, tick) : 1.0f);
	alpha = (system->emitter_alpha.present ? fxm_value(&system->emitter_alpha, particle->in, tick) : 1.0f) *
		(system->alpha.present ? fxm_value(&system->alpha, particle->in, tick) : 1.0f);
	intensity = system->intensity.present ? fxm_value(&system->intensity, particle->in, tick) : 1.0f;
	fxm_color(&system->tint, particle->in, tint);
	fxm_color(&system->color, particle->in, color);
	black = fxm_value(&system->black, particle->in, tick);
	frame = fxm_value(&system->frame, particle->in, tick);
	if (system->appearance & 0x40)
		alpha *= fxm_clamp01(intensity);
	alpha = fxm_clamp01(alpha);
	if (size <= 0.0f || alpha * intensity <= 0.002f)
		return;
	centre = particle->position;
	if (system->coordinate)
		centre.x += instance->at[location].x, centre.y += instance->at[location].y, centre.z += instance->at[location].z;
	/* (without the frame's depth: hidden whole where the level's collision stands before its middle) */
	if (!fxm.depth && sky_hidden(&centre))
		return;
	sprite = (short)(frame * (float)sheet->sprite_count);
	sprite = sprite < 0 ? 0 : sprite >= sheet->sprite_count ? sheet->sprite_count - 1 : sprite;
	part = sheet->sprites[sprite];
	if (sheet->levels > 1 && sheet->black_most > 0.0f)
	{
		level = (short)(fxm_clamp01(black / sheet->black_most) * (float)(sheet->levels - 1) + 0.5f);
		level = level < 0 ? 0 : level >= sheet->levels ? sheet->levels - 1 : level;
	}
	/* (its quad's axes in the world, by its billboard style: 0 and 1 facing the screen, 2 along its
	direction, 3 across it, 4 upright, 5 flat) */
	fxm_camera_axes(&right, &up, &back);
	switch (system->billboard)
	{
		case 2:
			axis_y = particle->direction;
			fxm_cross(&back, &axis_y, &axis_x);
			if (!fxm_normalize(&axis_x))
				axis_x = right;
			break;
		case 3:
		case 5:
		{
			real_vector3d normal = particle->direction, world_x = { 1.0f, 0.0f, 0.0f }, world_y = { 0.0f, 1.0f, 0.0f };

			if (system->billboard == 5)
				normal.i = 0.0f, normal.j = 0.0f, normal.k = 1.0f;
			fxm_cross(&normal, fabsf(normal.i) < 0.9f ? &world_x : &world_y, &axis_y);
			if (!fxm_normalize(&axis_y))
				axis_y = up;
			fxm_cross(&axis_y, &normal, &axis_x);
			fxm_normalize(&axis_x);
			break;
		}
		case 4:
		case 6:
			axis_y.i = 0.0f, axis_y.j = 0.0f, axis_y.k = 1.0f;
			fxm_cross(&axis_y, &back, &axis_x);
			if (!fxm_normalize(&axis_x))
				axis_x = right;
			break;
		default:
			axis_x = right, axis_y = up;
			break;
	}
	if (particle->turn != 0.0f)
	{
		float c = cosf(particle->turn), sn = sinf(particle->turn);
		real_vector3d x = axis_x, y = axis_y;

		axis_x.i = c * x.i + sn * y.i, axis_x.j = c * x.j + sn * y.j, axis_x.k = c * x.k + sn * y.k;
		axis_y.i = c * y.i - sn * x.i, axis_y.j = c * y.j - sn * x.j, axis_y.k = c * y.k - sn * x.k;
	}
	/* (its sprite's shape: the size its longer side; what of the sprite lies off its map cut away) */
	l = part[0], r = part[1], t = part[2], b = part[3];
	{
		float w = fabsf(r - l) * (float)sheet->width, h = fabsf(b - t) * (float)sheet->height, most = w > h ? w : h;

		static float across = -1.0f;

		/* (its size is from its middle to its side: the bolt's 325 then 650 units from the cloud's
		markers at z 500 towards the plain, the ten degrees it stands on the 360's captures - an
		inference from them. HALO_H3_MENU_FX_SIZE: the quad's side in sizes, 2) */
		if (across < 0.0f)
			across = getenv("HALO_H3_MENU_FX_SIZE") ? (float)atof(getenv("HALO_H3_MENU_FX_SIZE")) : 2.0f;
		half_x = most > 0.0f ? 0.5f * across * size * w / most : 0.5f * across * size;
		half_y = most > 0.0f ? 0.5f * across * size * h / most : 0.5f * across * size;
	}
	/* (its centre offset: the quad moved that much of itself along its axes, down for its second -
	the bolt's 0.5 hangs it from its marker, which is in the storm's cloud and points down. The
	sign is an inference: HALO_H3_MENU_FX_CENTER=-1 the other way, 0 none) */
	{
		static float sign = 2.0f;

		if (sign > 1.5f)
			sign = getenv("HALO_H3_MENU_FX_CENTER") ? (float)atof(getenv("HALO_H3_MENU_FX_CENTER")) : 1.0f;
		centre.x += sign * (axis_x.i * system->center[0] * 2.0f * half_x - axis_y.i * system->center[1] * 2.0f * half_y);
		centre.y += sign * (axis_x.j * system->center[0] * 2.0f * half_x - axis_y.j * system->center[1] * 2.0f * half_y);
		centre.z += sign * (axis_x.k * system->center[0] * 2.0f * half_x - axis_y.k * system->center[1] * 2.0f * half_y);
	}
	if (r > l && b > t)
	{
		if (l < 0.0f)
			x0 += 2.0f * (0.0f - l) / (r - l), l = 0.0f;
		if (part[1] > 1.0f)
			x1 -= 2.0f * (part[1] - 1.0f) / (part[1] - part[0]), r = 1.0f;
		if (t < 0.0f)
			y0 -= 2.0f * (0.0f - t) / (b - t), t = 0.0f;
		if (part[3] > 1.0f)
			y1 += 2.0f * (part[3] - 1.0f) / (part[3] - part[2]), b = 1.0f;
	}
	if (particle->mirror_u)
	{
		float swap = l;

		l = r, r = swap;
	}
	if (particle->mirror_v)
	{
		float swap = t;

		t = b, b = swap;
	}
	{
		/* (round 12: its quad as a polygon in the world, so that it can be cut - see below) */
		real_point3d corners[6], cut_corners[6];
		float corner_u[6], corner_v[6], cut_u[6], cut_v[6], px[6], py[6], area = 0.0f;
		short count = 4, n;

		for (k = 0; k < 4; k++)
		{
			float cx = (k == 1 || k == 2 ? x1 : x0) * half_x, cy = (k >= 2 ? y1 : y0) * half_y;

			corners[k].x = centre.x + axis_x.i * cx + axis_y.i * cy;
			corners[k].y = centre.y + axis_x.j * cx + axis_y.j * cy;
			corners[k].z = centre.z + axis_x.k * cx + axis_y.k * cy;
			corner_u[k] = k == 1 || k == 2 ? r : l;
			corner_v[k] = k >= 2 ? b : t;
		}
		/* (round 12, the dig's splash. What the tags say of impact_fire is played as it was: a tube of radius 5 at the
		beam's target, a cone of 0..60 degrees about the target marker's forward - which is UP, the ground's normal -,
		20..30 units a second for 0.5..0.75 s, 10..20 in size growing 0.5 to 2 times; no particle physics, no
		acceleration, a relative direction of zero (all read). That is a ball round the target, and it was drawn whole:
		the plain under the beam is drawn as sky, without depth, so nothing hid the half of each sprite that is under
		the ground. On the 360 the ground the target lies on hides it, and what is left is the capture's shape - wide
		and flat at the ground, narrowing up into the beam. INFERRED: a particle of a system at a beam's far location
		is cut at the plane through that location across its forward. HALO_H3_MENU_FX_IMPACT_PLANE=0: whole, as before) */
		{
			static int plane = -1;
			boolean impact = FALSE;
			short e, m;

			if (plane < 0)
				plane = !(getenv("HALO_H3_MENU_FX_IMPACT_PLANE") && !atoi(getenv("HALO_H3_MENU_FX_IMPACT_PLANE")));
			for (e = 0; plane && e < instance->effect->event_count; e++)
				for (m = 0; m < instance->effect->events[e].beam_count; m++)
					impact |= instance->effect->events[e].beams[m].second == location && instance->effect->events[e].beams[m].location != location;
			if (impact && instance->located[location])
			{
				real_point3d const *at = &instance->at[location];
				real_vector3d const *normal = &instance->forward[location];
				float side[4];

				for (k = 0; k < 4; k++)
					side[k] = (corners[k].x - at->x) * normal->i + (corners[k].y - at->y) * normal->j + (corners[k].z - at->z) * normal->k;
				count = 0;
				for (k = 0; k < 4; k++)
				{
					short next = (short)((k + 1) & 3);

					if (side[k] >= 0.0f)
					{
						cut_corners[count] = corners[k], cut_u[count] = corner_u[k], cut_v[count] = corner_v[k];
						count++;
					}
					if ((side[k] >= 0.0f) != (side[next] >= 0.0f))
					{
						float f = side[k] / (side[k] - side[next]);

						cut_corners[count].x = corners[k].x + (corners[next].x - corners[k].x) * f;
						cut_corners[count].y = corners[k].y + (corners[next].y - corners[k].y) * f;
						cut_corners[count].z = corners[k].z + (corners[next].z - corners[k].z) * f;
						cut_u[count] = corner_u[k] + (corner_u[next] - corner_u[k]) * f;
						cut_v[count] = corner_v[k] + (corner_v[next] - corner_v[k]) * f;
						count++;
					}
				}
				if (count < 3)
					return;
				memcpy(corners, cut_corners, sizeof(corners));
				memcpy(corner_u, cut_u, sizeof(corner_u));
				memcpy(corner_v, cut_v, sizeof(corner_v));
			}
		}
		for (k = 0; k < count; k++)
			if (!sky_project(&corners[k], &px[k], &py[k]))
				return;
		for (k = 0; k < count; k++)
			area += px[k] * py[(k + 1) % count] - px[(k + 1) % count] * py[k];
		{
			/* (its sprite's texels down its side on the screen: by the whole quad's sides, cut or not) */
			real_point3d whole[3];
			float wx[3], wy[3], side_pixels, across_pixels, down = fabsf(b - t) * (float)sheet->height, wide = fabsf(r - l) * (float)sheet->width, most = 64.0f;
			struct bitmap_data *map;

			for (k = 0; k < 3; k++)
			{
				float cx = (k == 1 ? x1 : x0) * half_x, cy = (k == 2 ? y1 : y0) * half_y;

				whole[k].x = centre.x + axis_x.i * cx + axis_y.i * cy;
				whole[k].y = centre.y + axis_x.j * cx + axis_y.j * cy;
				whole[k].z = centre.z + axis_x.k * cx + axis_y.k * cy;
			}
			if (sky_project(&whole[0], &wx[0], &wy[0]) && sky_project(&whole[1], &wx[1], &wy[1]) && sky_project(&whole[2], &wx[2], &wy[2]))
			{
				across_pixels = sqrtf((wx[1] - wx[0]) * (wx[1] - wx[0]) + (wy[1] - wy[0]) * (wy[1] - wy[0]));
				side_pixels = sqrtf((wx[2] - wx[0]) * (wx[2] - wx[0]) + (wy[2] - wy[0]) * (wy[2] - wy[0]));
				if (side_pixels > 0.01f && across_pixels > 0.01f)
					most = down / side_pixels > wide / across_pixels ? down / side_pixels : wide / across_pixels;
			}
			map = fxm_sheet_map(sheet, level, most);
			/* (the polygon as a fan of quads - a triangle a quad with its last corner twice -, wound as the screen's quads
			are: one turned away is not culled but wound the other way round) */
			for (n = 1; n + 1 < count; n += 2)
			{
				short at[4], c;

				at[0] = 0, at[1] = n, at[2] = (short)(n + 1), at[3] = (short)(n + 2 < count ? n + 2 : n + 1);
				if (area < 0.0f)
				{
					short swap = at[1];

					at[1] = at[3], at[3] = swap;
					if (at[1] == at[2])
						at[2] = at[3];
				}
				for (k = 0; k < 4; k++)
				{
					xs[k] = px[at[k]], ys[k] = py[at[k]], us[k] = corner_u[at[k]], vs[k] = corner_v[at[k]];
					for (c = 0; c < 3; c++)
						rgb[k][c] = tint[c] * color[c];
					fxm_light(rgb[k], intensity * alpha * fxm.gain * fxm.particle_gain, &corners[at[k]], rgb[k]);
				}
				fxm_quad(map, xs, ys, us, vs, rgb, fxm_depth(&centre));
			}
		}
	}
	fxm.drawn_particles++;
}

/* how many pixels a world unit is at a point (0: behind the camera) */
static float fxm_pixels(real_point3d const *at, float *x, float *y)
{
	real_vector3d right, up, back;
	real_point3d beside = *at;
	float bx, by;

	fxm_camera_axes(&right, &up, &back);
	beside.x += right.i, beside.y += right.j, beside.z += right.k;
	if (!sky_project(at, x, y) || !sky_project(&beside, &bx, &by))
		return 0.0f;
	return sqrtf((bx - *x) * (bx - *x) + (by - *y) * (by - *y));
}

/* a beam: a ribbon facing the camera from its location towards its second (else along its
location's forward), its length out, its profile's thickness, colour, alpha and intensity along
it; its base map along it by its tiling, sliding by its scrolling */
static void fxm_beam_draw(struct fxm_instance const *instance, short e, struct fxm_beam const *beam, float now, float age)
{
	struct fxm_sheet const *sheet = beam->sheet != NONE ? &fxm.sheets[beam->sheet] : NULL;
	real_vector3d along;
	real_point3d from;
	float in[FXM_INPUTS] = { 0.0f }, length, shown, u_at, before_x = 0.0f, before_y = 0.0f, before_half = 0.0f, before_rgb[3] = { 0.0f, 0.0f, 0.0f }, before_u = 0.0f, before_depth = -1.0f;
	boolean before = FALSE;
	short piece, k;

	if (!sheet || beam->location < 0 || beam->location >= FXM_LOCATIONS || !instance->located[beam->location])
		return;
	from = instance->at[beam->location];
	shown = 1.0e30f;
	if (beam->second >= 0 && beam->second < FXM_LOCATIONS && instance->located[beam->second])
	{
		along.i = instance->at[beam->second].x - from.x;
		along.j = instance->at[beam->second].y - from.y;
		along.k = instance->at[beam->second].z - from.z;
		/* (cut where it meets its second location - the ground at the dig's target, the ship at its
		end's: past them it is inside them, and the frame's depth is not here to hide it) */
		shown = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
		if (!fxm_normalize(&along))
			along = instance->forward[beam->location];
	}
	else
		along = instance->forward[beam->location];
	/* (a beam's inputs: 0 and 1 the place along its profile, 2 the game's time, 3 its age, 4..6
	randoms, 7 its length, 8 the level of detail, 9 and 10 the effect's scales) */
	in[2] = now, in[3] = age;
	for (k = 0; k < 3; k++)
		in[4 + k] = instance->beam_randoms[e][k];
	in[8] = in[9] = in[10] = 1.0f;
	length = fxm_value(&beam->length, in, 0);
	if (length <= 0.01f)
		return;
	in[7] = length;
	/* (HALO_H3_MENU_FX_BEAM_GROUND=z: not cut at its target but run on, its tag's length at most, down to that height - the plain's) */
	if (getenv("HALO_H3_MENU_FX_BEAM_GROUND") && along.k < -0.01f)
	{
		float ground = (float)atof(getenv("HALO_H3_MENU_FX_BEAM_GROUND"));

		shown = from.z > ground ? (from.z - ground) / -along.k : 0.0f;
	}
	if (shown > length)
		shown = length;
	u_at = now * beam->scrolling[0];
	u_at -= floorf(u_at);
	for (piece = 0; piece <= FXM_BEAM_PIECES; piece++)
	{
		float t = (float)piece / (float)FXM_BEAM_PIECES * shown / length, x, y, pixels, half, rgb[3], color[3], alpha, intensity, u, depth;
		real_point3d at;

		in[0] = in[1] = t;
		at.x = from.x + along.i * length * t, at.y = from.y + along.j * length * t, at.z = from.z + along.k * length * t;
		pixels = fxm_pixels(&at, &x, &y);
		if (pixels <= 0.0f || (!fxm.depth && sky_hidden(&at)))
		{
			before = FALSE;
			continue;
		}
		depth = fxm_depth(&at);
		/* (its profile's thickness from its middle to its side, as a particle's size is - HALO_H3_MENU_FX_SIZE -: the dig's 10..20
		units are then 20..40 across. An inference from the 360's capture, where the beam 950 units off is about 5 pixels wide at
		half its light - this build's, the thickness taken as its whole width, 2. HALO_H3_MENU_FX_BEAM_SIZE: its width in thicknesses, 2) */
		half = 0.5f * fxm.beam_side * fxm_value(&beam->thickness, in, 0) * pixels;
		fxm_color(&beam->color, in, color);
		alpha = beam->alpha.present ? fxm_clamp01(fxm_value(&beam->alpha, in, 0)) : 1.0f;
		intensity = beam->intensity.present ? fxm_value(&beam->intensity, in, 0) : 1.0f;
		fxm_light(color, alpha * intensity * fxm.gain * fxm.beam_gain, &at, rgb);
		u = length * t * beam->tiling[0] + u_at;
		if (before)
		{
			/* (cut where its map begins again: a quad's u within one tile) */
			float cuts[4], nx = -(y - before_y), ny = x - before_x, span = sqrtf(nx * nx + ny * ny);
			short cut_count = 0, c;

			cuts[cut_count++] = 0.0f;
			if (floorf(before_u) != floorf(u) && u > before_u)
			{
				float whole = floorf(before_u) + 1.0f;

				while (whole < u && cut_count < 3)
				{
					cuts[cut_count++] = (whole - before_u) / (u - before_u);
					whole += 1.0f;
				}
			}
			cuts[cut_count] = 1.0f;
			if (span > 0.01f && span < 4000.0f)
			{
				nx /= span, ny /= span;
				for (c = 0; c < cut_count; c++)
				{
					float a = cuts[c], b = cuts[c + 1], xs[4], ys[4], us[4], vs[4], corners[4][3];
					float ax = before_x + (x - before_x) * a, ay = before_y + (y - before_y) * a, bx = before_x + (x - before_x) * b,
						by = before_y + (y - before_y) * b, ha = before_half + (half - before_half) * a, hb = before_half + (half - before_half) * b;
					float ua = before_u + (u - before_u) * a, ub = before_u + (u - before_u) * b, base = floorf(ua + 0.0001f);

					xs[0] = ax + nx * ha, ys[0] = ay + ny * ha;
					xs[1] = ax - nx * ha, ys[1] = ay - ny * ha;
					xs[2] = bx - nx * hb, ys[2] = by - ny * hb;
					xs[3] = bx + nx * hb, ys[3] = by + ny * hb;
					us[0] = us[1] = ua - base, us[2] = us[3] = ub - base;
					vs[0] = vs[3] = 0.0f, vs[1] = vs[2] = beam->tiling[1] > 0.0f ? beam->tiling[1] : 1.0f;
					for (k = 0; k < 3; k++)
					{
						corners[0][k] = corners[1][k] = before_rgb[k] + (rgb[k] - before_rgb[k]) * a;
						corners[2][k] = corners[3][k] = before_rgb[k] + (rgb[k] - before_rgb[k]) * b;
					}
					{
						/* (its map's texels a pixel: across it, and along it) */
						float wide = ha + hb > 0.01f ? (float)sheet->height * (beam->tiling[1] > 0.0f ? beam->tiling[1] : 1.0f) / (ha + hb) : 64.0f;
						float lengthways = span * (b - a) > 0.01f ? (float)sheet->width * (ub - ua) / (span * (b - a)) : 64.0f;

						fxm_quad(fxm_sheet_map(sheet, 0, wide > lengthways ? wide : lengthways), xs, ys, us, vs, corners, depth < before_depth ? depth : before_depth);
					}
				}
			}
		}
		before = TRUE;
		before_x = x, before_y = y, before_half = half, before_u = u, before_depth = depth;
		memcpy(before_rgb, rgb, sizeof(rgb));
	}
	fxm.drawn_beams++;
}

/* an effect on its object a frame on: its events fired, their emitters' particles, its beams
drawn */
static void fxm_instance_update(struct fxm_instance *instance, float now, float step, boolean sound)
{
	struct fxm_effect const *effect = instance->effect;
	short e, s, k;

	if (!instance->started || (now >= instance->cycle_end && instance->held == NONE))
		fxm_cycle(instance, now);
	for (e = 0; e < effect->event_count; e++)
	{
		struct fxm_event const *event = &effect->events[e];
		boolean held = instance->held == e;
		float length = instance->end[e] - instance->begin[e], age;

		if (instance->held != NONE && !held)
			continue;
		if (held)
		{
			/* (a still's: this event always at the held part of its length) */
			instance->begin[e] = now - fxm.hold_age * length;
			instance->end[e] = instance->begin[e] + length;
		}
		if (now < instance->begin[e])
			continue;
		age = length > 0.0f ? (now - instance->begin[e]) / length : 1.0f;
		if (!instance->fired[e])
		{
			long tag;

			instance->fired[e] = TRUE;
			for (s = 0; s < event->system_count; s++)
			{
				float in[FXM_INPUTS] = { 0.0f };
				short count;

				in[3] = instance->randoms[e][s][0], in[8] = instance->randoms[e][s][1], in[9] = instance->randoms[e][s][2];
				in[11] = in[13] = in[14] = 1.0f;
				count = (short)(fxm_value(&event->systems[s].start, in, 0) + 0.5f);
				for (k = 0; k < count && k < 16; k++)
					fxm_emit(instance, e, s, now, 0.0f);
			}
			if (sound && event->sound && (tag = tag_loaded(SOUND_DEFINITION_TAG, H3_MENU_SOUND_LIGHTNING)) != NONE &&
				!(getenv("HALO_H3_MENU_LIGHTNING_SOUND") && !atoi(getenv("HALO_H3_MENU_LIGHTNING_SOUND"))))
			{
				scripted_sound_new(tag, NONE, getenv("HALO_H3_MENU_LIGHTNING_GAIN") ? (float)atof(getenv("HALO_H3_MENU_LIGHTNING_GAIN")) : 0.6f);
			}
			if (scene_log())
			{
				short location = event->system_count ? event->systems[0].location : event->beam_count ? event->beams[0].location : 0;

				location = location >= 0 && location < FXM_LOCATIONS ? location : 0;
				platform_log("h3 menu effects: %s event %d begins (%.2f s long) at %.0f %.0f %.0f%s", effect->name, (int)e, length,
					instance->at[location].x, instance->at[location].y, instance->at[location].z, instance->located[location] ? "" : " (no such marker: not played)");
			}
		}
		if (now >= instance->end[e])
			continue;
		for (s = 0; s < event->system_count; s++)
		{
			float in[FXM_INPUTS] = { 0.0f };

			in[1] = in[10] = age;
			in[11] = in[13] = in[14] = 1.0f;
			in[12] = now;
			instance->owed[e][s] += fxm_value(&event->systems[s].rate, in, 0) * step;
			for (k = 0; instance->owed[e][s] >= 1.0f && k < 32; k++)
			{
				instance->owed[e][s] -= 1.0f;
				fxm_emit(instance, e, s, now, age);
			}
		}
		for (k = 0; k < event->beam_count; k++)
			fxm_beam_draw(instance, e, &event->beams[k], now, fxm_clamp01(age));
	}
}

/* a marker's place in the world on an object at position, its axes forward, left and up - through
a node's place and turn in the object's (NULL: the root) */
static void fxm_locate(struct fxm_instance *instance, short location, struct fxm_marker const *marker, real_point3d const *position, real_vector3d const *forward,
	real_vector3d const *left, real_vector3d const *up, float const *node)
{
	static float const none[7] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
	float const *n = node ? node : none;
	real_vector3d local[3], offset;
	short k;

	if (!marker->found)
	{
		instance->located[location] = FALSE;
		return;
	}
	/* (the marker's axes in its node's, then the node's in the object's) */
	for (k = 0; k < 3; k++)
	{
		real_vector3d in_node;

		fxm_turn(marker->rotation, k == 0 ? 1.0f : 0.0f, k == 1 ? 1.0f : 0.0f, k == 2 ? 1.0f : 0.0f, &in_node);
		fxm_turn(n + 3, in_node.i, in_node.j, in_node.k, &local[k]);
	}
	fxm_turn(n + 3, marker->translation[0], marker->translation[1], marker->translation[2], &offset);
	offset.i += n[0], offset.j += n[1], offset.k += n[2];
	instance->at[location].x = position->x + offset.i * forward->i + offset.j * left->i + offset.k * up->i;
	instance->at[location].y = position->y + offset.i * forward->j + offset.j * left->j + offset.k * up->j;
	instance->at[location].z = position->z + offset.i * forward->k + offset.j * left->k + offset.k * up->k;
	for (k = 0; k < 3; k++)
	{
		real_vector3d *out = k == 0 ? &instance->forward[location] : k == 1 ? &instance->left[location] : &instance->up[location];

		out->i = local[k].i * forward->i + local[k].j * left->i + local[k].k * up->i;
		out->j = local[k].i * forward->j + local[k].j * left->j + local[k].k * up->j;
		out->k = local[k].i * forward->k + local[k].j * left->k + local[k].k * up->k;
	}
	instance->located[location] = TRUE;
}

/* a cruiser's target node now: the frame of its animation its root is at (the mover's root track:
the nearest frame to where its object is, and how far to the next), the node's place there */
static boolean fxm_cruiser_target(short cruiser, real_point3d const *position, float *node)
{
	struct h3s_mover const *mover = &h3s.movers[2 + cruiser];
	short frames = mover->frames[0] < fxm.target_frames[cruiser] ? mover->frames[0] : fxm.target_frames[cruiser], f, best = 0, next;
	float least = 1.0e30f, blend = 0.0f, const *a, *b;
	real_point3d p = *position;

	if (!fxm.targets[cruiser] || !mover->places[0] || frames < 1)
		return FALSE;
	/* (the movers' own frame, when movers_update says it: fxm_mover_frame - whatever space it places the root in) */
	if (fxm_mover_frame[2 + cruiser] >= 0.0f)
	{
		float real = fxm_mover_frame[2 + cruiser];

		best = (short)real;
		best = best < 0 ? 0 : best > frames - 1 ? frames - 1 : best;
		next = best + 1 < frames ? best + 1 : best;
		blend = fxm_clamp01(real - (float)best);
		a = fxm.targets[cruiser][best], b = fxm.targets[cruiser][next];
		for (f = 0; f < 7; f++)
			node[f] = a[f] + (b[f] - a[f]) * blend;
		return TRUE;
	}
	if (getenv("HALO_H3_MENU_MOVERS_RELATIVE") && atoi(getenv("HALO_H3_MENU_MOVERS_RELATIVE")))
		p.x -= mover->place.x, p.y -= mover->place.y, p.z -= mover->place.z;
	for (f = 0; f < frames; f++)
	{
		float const *at = mover->places[0][f];
		float d = (at[0] - p.x) * (at[0] - p.x) + (at[1] - p.y) * (at[1] - p.y) + (at[2] - p.z) * (at[2] - p.z);

		if (d < least)
			least = d, best = f;
	}
	/* (between its nearest frame and the neighbour it lies towards) */
	for (next = best - 1; next <= best + 1; next += 2)
	{
		float const *at = mover->places[0][best], *to;
		float span, along;

		if (next < 0 || next >= frames)
			continue;
		to = mover->places[0][next];
		span = (to[0] - at[0]) * (to[0] - at[0]) + (to[1] - at[1]) * (to[1] - at[1]) + (to[2] - at[2]) * (to[2] - at[2]);
		along = span > 0.0f ? ((p.x - at[0]) * (to[0] - at[0]) + (p.y - at[1]) * (to[1] - at[1]) + (p.z - at[2]) * (to[2] - at[2])) / span : 0.0f;
		if (along > 0.0f && along <= 1.0f)
		{
			blend = along;
			break;
		}
	}
	if (blend <= 0.0f || next < 0 || next >= frames)
		next = best;
	a = fxm.targets[cruiser][best], b = fxm.targets[cruiser][next];
	for (f = 0; f < 7; f++)
		node[f] = a[f] + (b[f] - a[f]) * blend;
	return TRUE;
}

/* the two effects a frame on, drawn: which of them were (the others: the stand-ins) */
static void fxm_draw(unsigned long now_ms, boolean lightning, boolean beam, boolean *lightning_drawn, boolean *beam_drawn)
{
	static real_vector3d const x_axis = { 1.0f, 0.0f, 0.0f }, y_axis = { 0.0f, 1.0f, 0.0f }, z_axis = { 0.0f, 0.0f, 1.0f };
	static unsigned long logged;
	float now, step;
	short k, m;
	boolean log_now = FALSE;

	*lightning_drawn = *beam_drawn = FALSE;
	if (!fxm.lightning.read && !fxm.digging.read)
		return;
	if (!fxm.began_ms)
	{
		fxm.began_ms = now_ms;
		fxm.seed = now_ms | 1;
		fxm.gain = getenv("HALO_H3_MENU_FX_GAIN") ? (float)atof(getenv("HALO_H3_MENU_FX_GAIN")) : 1.0f;
		fxm.beam_gain = getenv("HALO_H3_MENU_FX_BEAM_GAIN") ? (float)atof(getenv("HALO_H3_MENU_FX_BEAM_GAIN")) : 1.0f;
		fxm.particle_gain = getenv("HALO_H3_MENU_FX_PARTICLE_GAIN") ? (float)atof(getenv("HALO_H3_MENU_FX_PARTICLE_GAIN")) : 1.0f;
		fxm.hold_age = getenv("HALO_H3_MENU_FX_HOLD_AGE") ? (float)atof(getenv("HALO_H3_MENU_FX_HOLD_AGE")) : 0.5f;
		fxm.hold = (short)(getenv("HALO_H3_MENU_LIGHTNING_HOLD") ? atoi(getenv("HALO_H3_MENU_LIGHTNING_HOLD")) : 0);
		fxm.beam_side = getenv("HALO_H3_MENU_FX_BEAM_SIZE") ? (float)atof(getenv("HALO_H3_MENU_FX_BEAM_SIZE")) : 2.0f;
		/* (in the frame's depth: the scene's depth is the target's before the frame's pass and after it) */
		fxm.depth = !(getenv("HALO_H3_MENU_FX_DEPTH") && !atoi(getenv("HALO_H3_MENU_FX_DEPTH")));
		/* (0: round 11's second drawing over the finished frame; 1: under the haze; 2 or unset: h3_menu_scene.c's kept
		frame, and the second drawing only where the frame could not be kept) */
		fxm.before_haze = !(getenv("HALO_H3_MENU_FX_HAZE") && atoi(getenv("HALO_H3_MENU_FX_HAZE")) == 1);
		fxm.color_light = !(getenv("HALO_H3_MENU_FX_COLOR_LIGHT") && !atoi(getenv("HALO_H3_MENU_FX_COLOR_LIGHT")));
		for (k = 0; k < FXM_INSTANCES; k++)
			fxm.instances[k].held = NONE;
		if (fxm.in_frame)
		{
			struct h3_frame_level const *level = h3_frame_level();

			/* (the sky's: the bolts and the beams stand before it - the pass moves a sky pixel's light from the
			exposure the sky was made at, a surface's from the level's; over the plain they are that much off) */
			fxm.made_exposure = level && level->valid && level->sky_bake_exposure > 0.0f ? level->sky_bake_exposure :
				level && level->valid && level->bake_exposure > 0.0f ? level->bake_exposure : 1.0f;
		}
		platform_log("h3 menu effects: drawn %s", fxm.in_frame ? "into the frame's light, before its pass (exposed, bloomed and tone-mapped with the scene)" :
			"over the finished frame");
		if (fxm.in_frame && scene_log())
			platform_log("h3 menu effects: their light made at the sky's exposure %.2f (the level's %.2f)", fxm.made_exposure,
				h3_frame_level() ? h3_frame_level()->bake_exposure : 0.0f);
	}
	fxm_textures_make();
	now = (float)(now_ms - fxm.began_ms) * 0.001f;
	step = now - fxm.before;
	step = step < 0.0f ? 0.0f : step > 0.1f ? 0.1f : step;
	fxm.before = now;
	fxm.drawn_particles = fxm.drawn_beams = 0;
	if (scene_log() && now_ms - logged >= 2000)
	{
		logged = now_ms;
		log_now = TRUE;
	}
	if (lightning && fxm.lightning.read)
	{
		struct fxm_instance *instance = &fxm.instances[0];
		real_point3d storm_place;

		instance->effect = &fxm.lightning;
		if (fxm.hold > 0)
			instance->held = fxm.hold <= fxm.lightning.event_count ? fxm.hold - 1 : 0;
		/* (the storm's object where it stands now - storm_update finds it; its turning is its rings', and
		the markers are its root's: its place, the world's axes -, else the machine's placement) */
		{
			struct object_datum *storm = h3s_storm.object_index != NONE ? object_try_and_get(h3s_storm.object_index) : NULL;

			/* (round 11: until its object is found, where the level holds it - the sky's marker, h3_menu_scene_held -, not
			the machine's own placement: a bolt begun in the level's first frames stood there, 500 units from the camera
			and 600 lower - a still's held bolt for good: its particle is the world's) */
			storm_place.x = h3s_storm_place[0], storm_place.y = h3s_storm_place[1], storm_place.z = h3s_storm_place[2];
			if (storm)
				storm_place = storm->object.position;
			/* (tests: HALO_H3_MENU_FX_STORM="x y z" - the storm taken to stand there) */
			if (getenv("HALO_H3_MENU_FX_STORM"))
				sscanf(getenv("HALO_H3_MENU_FX_STORM"), "%f %f %f", &storm_place.x, &storm_place.y, &storm_place.z);
		}
		for (k = 0; k < fxm.lightning.location_count; k++)
		{
			fxm_locate(instance, k, &fxm.storm_markers[k], &storm_place, &x_axis, &y_axis, &z_axis, NULL);
			if (log_now && instance->located[k])
			{
				float x = 0.0f, y = 0.0f;
				boolean seen = sky_project(&instance->at[k], &x, &y);

				platform_log("h3 menu effects: %s at %.0f %.0f %.0f, forward %.2f %.2f %.2f: %s %.0f %.0f", fxm.lightning.locations[k], instance->at[k].x,
					instance->at[k].y, instance->at[k].z, instance->forward[k].i, instance->forward[k].j, instance->forward[k].k,
					seen ? "on the screen at" : "behind the camera", x, y);
			}
		}
		fxm_instance_update(instance, now, step, TRUE);
		*lightning_drawn = TRUE;
	}
	if (beam && fxm.digging.read)
	{
		for (m = 0; m < 2; m++)
		{
			struct h3s_mover const *mover = &h3s.movers[2 + m];
			struct fxm_instance *instance = &fxm.instances[1 + m];
			struct object_datum *object;
			real_vector3d left;
			float node[7];
			boolean moved;

			instance->effect = &fxm.digging;
			if (mover->with_camera || mover->object_index == NONE || !(object = object_try_and_get(mover->object_index)))
				continue;
			if (fxm.hold > 0)
			{
				/* (a still's: the dig - its first event with particle systems) */
				for (k = 0; k < fxm.digging.event_count && !fxm.digging.events[k].system_count; k++)
					;
				instance->held = k < fxm.digging.event_count ? k : NONE;
			}
			fxm_cross(&object->object.up, &object->object.forward, &left);
			fxm_locate(instance, 0, &fxm.beam_markers[0], &object->object.position, &object->object.forward, &left, &object->object.up, NULL);
			moved = fxm_cruiser_target(m, &object->object.position, node);
			if (!moved || !fxm.target_moves[m])
				memcpy(node, fxm.target_rest, sizeof(node));
			if (fxm.digging.location_count > 1)
				fxm_locate(instance, 1, &fxm.beam_markers[1], &object->object.position, &object->object.forward, &left, &object->object.up,
					fxm.beam_markers[1].node == fxm.target_node ? node : NULL);
			if (log_now)
			{
				float dx = instance->at[1].x - instance->at[0].x, dy = instance->at[1].y - instance->at[0].y, dz = instance->at[1].z - instance->at[0].z, x = 0.0f,
					y = 0.0f;

				sky_project(&instance->at[0], &x, &y);
				platform_log("h3 menu effects: cruiser %d: the beam's marker at %.0f %.0f %.0f (forward %.2f %.2f %.2f; on the screen %.0f %.0f), its target at "
					"%.0f %.0f %.0f (forward %.2f %.2f %.2f; %s): %.0f apart", (int)m, instance->at[0].x, instance->at[0].y, instance->at[0].z, instance->forward[0].i,
					instance->forward[0].j, instance->forward[0].k, x, y, instance->at[1].x, instance->at[1].y, instance->at[1].z, instance->forward[1].i,
					instance->forward[1].j, instance->forward[1].k, moved && fxm.target_moves[m] ? "its animation's" : "the model's rest",
					sqrtf(dx * dx + dy * dy + dz * dz));
			}
			fxm_instance_update(instance, now, step, FALSE);
		}
		*beam_drawn = TRUE;
	}
	for (k = 0; k < FXM_PARTICLES; k++)
	{
		if (fxm.particles[k].used)
			fxm_particle_draw(&fxm.particles[k], now, step);
	}
	if (log_now)
		platform_log("h3 menu effects: %ld particles and %ld beams drawn", fxm.drawn_particles, fxm.drawn_beams);
}
