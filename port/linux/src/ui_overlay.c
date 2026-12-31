/*
UI_OVERLAY.C

The overlay's drawing (ui_overlay.h): shapes and text gathered while the
game draws a frame, drawn at its Present at the window's resolution, over
the game's picture.

Each shape is a quad whose fragment shader works out a rounded rectangle's
edge (filled, or its outline) from the distance to it, so corners and lines
are smooth at any size; text is glyphs (posix_ui_font.c) packed into one
atlas texture as they are first drawn at a size, and drawn as quads too, as
are the controller's button icons (a texture array, a layer each).
*/

#ifdef HALO_GAME_BROWSER

#include "delta.h"
#include "platform.h"
#include "port_config.h"
#include "text_hires.h"
#include "gl.h"
#include "xgpu.h"
#include "ui_font.h"
#include "ui_overlay.h"
#include "ui_overlay_cellwall.h"
#include "menu_files.h"
#include "halo_prompt_schemes.h"
#include "text_shown.h"
#if defined(HALO_MEDAL_ICONS) && defined(HALO_MODS)
#include "medal_icons.h"
#include "port_assets.h"
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the button icons' texture: on ES 2, with no texture arrays, one 2D texture
with the icons one above the other (and no smaller levels: its size may not
be a power of two) */
#ifdef HALO_CONSOLE_GLES2
#define ICONS_TARGET GL_TEXTURE_2D
#define ICONS_BINDING GL_TEXTURE_BINDING_2D
#else
#define ICONS_TARGET GL_TEXTURE_2D_ARRAY
#define ICONS_BINDING GL_TEXTURE_BINDING_2D_ARRAY
#endif

/* (xinput_sdl.c: the device the player last used, halo_prompt_schemes.h's:
0 keyboard, 1 Xbox-like, 2 PlayStation, 3 Nintendo, 4 Steam Deck, 5 Wii U,
6 Steam Controller) */
int platform_prompt_scheme(void);
/* (interface/progress_bar.c: the loading screen is up) */
extern unsigned char progress_bar_is_active(void);

/* the controller's button icons (port/assets/prompts, generated with the
fonts by tools/embed_assets.py --fonts): A, B, X, Y, Start, LT, RT, LB, RB,
Back, each ui_prompt_icon_size square, RGBA; then, in the builds with them
(HALO_HD_BUTTONS), DKrumpp's (port/assets/buttons_hd): the Duke's ten in
his gem style (in the same order: LB the white button, RB the black), its
four face buttons flat, then the PlayStation's and the Switch's four face
buttons gem then flat, each in UI_BUTTON_A to Y's order (the Switch's by
position, as SDL gives them: its B, A, Y and X), then the Duke's four face
buttons as Dark Gems (port/assets/buttons_dark: the menus' button redraws
from OpenCE, CC0), then chester's Xbox 360 and Xbox Slim buttons
(port/assets/buttons_360): the 360's A, B, X, Y, Start and Back, and the
Slim's white and black buttons, Start and Back */
enum
{
	SNAPCHIPPER_ICONS = 10,
	HD_DUKE_GEM = SNAPCHIPPER_ICONS,
	HD_DUKE_FLAT = HD_DUKE_GEM + 10,
	HD_PLAYSTATION_GEM = HD_DUKE_FLAT + 4,
	HD_PLAYSTATION_FLAT = HD_PLAYSTATION_GEM + 4,
	HD_SWITCH_GEM = HD_PLAYSTATION_FLAT + 4,
	HD_SWITCH_FLAT = HD_SWITCH_GEM + 4,
	HD_DUKE_DARK = HD_SWITCH_FLAT + 4,
	HD_X360 = HD_DUKE_DARK + 4,
	HD_X360_START = HD_X360 + 4,
	HD_X360_BACK,
	HD_SLIM_WHITE,
	HD_SLIM_BLACK,
	HD_SLIM_START,
	HD_SLIM_BACK,
#ifdef HALO_HD_BUTTONS
	NUMBER_OF_ICONS = HD_SLIM_BACK + 1,
#else
	NUMBER_OF_ICONS = SNAPCHIPPER_ICONS,
#endif
	/* (a quad's radius that marks it as an icon's, or as the picture's) */
	ICON_MARK = -2,
	PICTURE_MARK = -3,
	/* (the plasma's: ui_overlay_plasma) */
	PLASMA_MARK = -4,
	/* (a medal's: ui_overlay_medal) */
	MEDAL_MARK = -5,
	/* (the cellwall's: ui_overlay_cellwall) */
	CELLWALL_MARK = -6,
	/* the overlay's own noise for the plasma, when the player's ui.map gave
	none: this many texels square, tiling */
	PLASMA_NOISE_SIZE = 128,
};
extern const int ui_prompt_icon_size;
extern const unsigned int *const ui_prompt_icons[NUMBER_OF_ICONS];
#ifdef HALO_MEDAL_ICONS
/* the medals' icons (port/assets/medals, generated with the fonts): one
atlas, RGBA, a cell of ui_medal_atlas_cell pixels each, MEDAL_ICON_COLUMNS
to a row, in medal_icons.h's order */
extern const int ui_medal_atlas_cell, ui_medal_atlas_width, ui_medal_atlas_height;
extern const unsigned int *const ui_medal_atlas;
#endif

/* the quads a frame holds and the glyphs' atlas's side: a console's build
may set smaller ones (HALO_CONSOLE_OVERLAY_DRAW: about 290 bytes a quad,
the atlas's side squared bytes, held for the whole run) */
#ifndef HALO_UI_OVERLAY_QUADS
#define HALO_UI_OVERLAY_QUADS 16384
#endif
#ifndef HALO_UI_OVERLAY_ATLAS_SIZE
#define HALO_UI_OVERLAY_ATLAS_SIZE 2048
#endif

/* the backends that draw the gathered vertices from the overlay's own
buffers (the atlas's texels here, the rows changed since it last had them,
the icons premultiplied): bgfx's (d3d8_bgfx.inl, while it is the renderer)
and a console's own renderer (HALO_CONSOLE_OVERLAY_DRAW, always) */
#if defined(HALO_CONSOLE_OVERLAY_DRAW)
#define OVERLAY_TEXELS 1
#define overlay_texels_backend() 1
#define overlay_texels_draw console_overlay_draw
#elif defined(HALO_BGFX)
#define OVERLAY_TEXELS 1
#define overlay_texels_backend() xgpu_bgfx
#define overlay_texels_draw xgpu_bgfx_overlay_draw
#endif

enum
{
	LAYOUT_WIDTH = 640,
	LAYOUT_HEIGHT = 480,
	MAXIMUM_QUADS = HALO_UI_OVERLAY_QUADS,
	ATLAS_SIZE = HALO_UI_OVERLAY_ATLAS_SIZE,
	MAXIMUM_GLYPHS = 4096,
	/* (the glyphs' index: a slot each, twice as many as glyphs) */
	GLYPH_SLOTS = 2 * MAXIMUM_GLYPHS,
	MAXIMUM_TEXT = 64 * 1024,
	MAXIMUM_TEXTS = 4096,
	MAXIMUM_LAYERS = 6,
	/* (ui_overlay_art's atlas: its size, the pieces it holds, the rows at
	its bottom kept for ui_overlay_picture's, and the texels between pieces) */
	ART_SIZE = 2048,
	MAXIMUM_ART = 256,
	ART_PICTURE_ROWS = 512,
	ART_GAP = 2,
	ART_COLUMN = 8,
	/* (the decoded pieces kept beside the atlas, at most this many bytes:
	ui_overlay_art_load) */
	MAXIMUM_KEPT_ART_BYTES = 32 * 1024 * 1024,
	/* (the atlas's serials, apart from the callers' picture serials) */
	ART_SERIAL_BASE = 0x40000000,
};

/* a quad as gathered (layout coordinates) */
struct quad
{
	float x, y, width, height;
	float radius, thickness;
	unsigned int top, bottom;
	/* a glyph's place in the atlas (u0 < 0: a shape) */
	float u0, v0, u1, v1;
	/* (ui_overlay_layer's) */
	int layer;
	/* the picture's (PICTURE_MARK): 1 ui_overlay_picture's, 2 a piece of
	art's (ui_overlay_art), its place in the art's atlas */
	int picture;
	/* the plasma's (PLASMA_MARK): the rounded rectangle its corners are
	measured from, where it is a part of a larger one (box_width 0: the quad
	itself) */
	float box_x, box_y, box_width, box_height;
};

struct vertex
{
	float x, y;
	float u, v;
	float local_x, local_y, half_width, half_height;
	float radius, thickness;
	unsigned char color[4];
};

struct glyph
{
	int font;
	int pixel_size;
	unsigned int codepoint;
	/* a tag glyph's (ui_overlay_tag_glyph): its pixels a font unit across and
	down, and its pen's shift in quarters of a pixel (across times 4, plus
	down); scale_y 0 for the others */
	float scale_x, scale_y;
	int shift;
	/* its place in the atlas, and from the pen on the baseline (pixels) */
	short atlas_x, atlas_y, width, height, x_offset, y_offset;
	float advance;
};

static struct
{
	int ready, failed;
	GLuint program, vertex_array, vertex_buffer, atlas, icons, picture;
#ifdef HALO_CONSOLE_GLES2
	GLint icon_count_location;
	GLint y_flip_location;
#endif
	GLint scale_location, atlas_location, icons_location, picture_location, cutouts_location, window_height_location, output_location;
	/* the picture (ui_overlay_picture): the serial and pixels last given,
	and the serial in the texture */
	int picture_serial, picture_width, picture_height, picture_uploaded;
	unsigned char *picture_pixels;
	/* the art (ui_overlay_art): its pieces packed in one atlas, ART_SIZE
	square (made when the first is drawn), which takes the picture's place
	in a frame that draws art: ui_overlay_picture's then goes in its last
	ART_PICTURE_ROWS rows. Each piece's key and place; the shelf being
	filled; the atlas's serial (changed with its texels), whether art is
	drawn this frame, and the picture's serial in the atlas */
	unsigned char *art_texels;
	struct
	{
		/* (x, y: the place in the atlas of the part kept, which is left,
		top and kept_width by kept_height of the picture's width by height:
		art_add) */
		int key, x, y, width, height;
		int left, top, kept_width, kept_height;
		/* (the menus' own art, from its PNG: ui_overlay_art_load) */
		int whole;
	} art[MAXIMUM_ART];
	int art_count;
	/* (the atlas's skyline: how far down each ART_COLUMN columns are filled) */
	unsigned short art_skyline[ART_SIZE / ART_COLUMN];
	int art_serial, art_drawn, art_picture_serial, art_picture_width, art_picture_height;
	/* (a piece that did not fit: the atlas made again at the next frame's
	start, art_place; and whether it was empty at this frame's start, or
	made again before any of it was drawn) */
	int art_forget_next, art_fresh;
	/* (each piece's pixels as decoded, kept when the atlas is made again,
	so that a piece let go for room is put back without being decoded
	again: a screen's pictures that never fit the atlas beside another
	screen's came back late, decoded again each time the screen opened,
	#2931. The least lately used go past MAXIMUM_KEPT_ART_BYTES) */
	struct
	{
		int key, width, height, whole;
		unsigned int used;
		unsigned char *pixels;
	} kept[MAXIMUM_ART];
	int kept_count;
	size_t kept_bytes;
	unsigned int kept_clock;
	/* the plasma's noise map (ui_overlay_plasma_source, else the overlay's
	own noise: serial -1), the serial in its texture, and the second map's
	place from the first's this frame (x, y, then its scale), and whether a
	plasma is drawn this frame */
	GLuint plasma;
	GLint plasma_location, plasma_shift_location, plasma_thread_location;
	int plasma_serial, plasma_width, plasma_height, plasma_uploaded;
	unsigned char *plasma_pixels;
	/* (the second map's place, then its threads' color: ui_overlay_plasma_thread) */
	float plasma_shift[8];
	int plasma_drawn;
	/* the cellwall's (ui_overlay_cellwall): its motion, then its side's and
	front's tints */
	float cellwall[12];
	GLint cellwall_location;
	/* the medals' atlas (ui_overlay_medal), premultiplied as the icons are,
	made when a medal is first drawn (the GL texture filled from it, then it
	is let go), and whether one is drawn this frame; made again, the mods'
	icons over it, when what the mods replace changes (port_assets.c: the
	generation it was made at, and bgfx's serial of it) */
	GLuint medals;
	GLint medals_location;
	unsigned char *medal_texels;
	int medals_uploaded, medals_drawn;
	unsigned long medals_generation;
	int medals_serial;
	/* each icon's drawn columns (from its left, of ui_prompt_icon_size) */
	int icon_left[NUMBER_OF_ICONS], icon_right[NUMBER_OF_ICONS];
	int icons_measured;

	/* the places the game draws its own pictures into (layout coordinates) */
	float cutouts[4][4];
	int cutout_count;

	struct quad quads[MAXIMUM_QUADS];
	int quad_count;
	/* (text is laid out at Present, when the window's scale is known) */
	struct
	{
		int font, align, layer;
		float size, x, y;
		/* its glyphs' tops leaning right by this much of their height (a
		button's italic letter) */
		float skew;
		unsigned int color;
		int offset;
		/* a tag glyph's (ui_overlay_tag_glyph; 0 for other text): its font's
		units a font unit, how wide, and its cell's width (x its left, y its
		baseline) */
		float unit_scale, unit_width, cell_width;
	} texts[MAXIMUM_TEXTS];
	int layer;
	int text_count;
	char text[MAXIMUM_TEXT];
	int text_used;

	struct glyph glyphs[MAXIMUM_GLYPHS];
	int glyph_count;
	/* the glyphs by font, size and codepoint: each slot a glyph's index + 1,
	0 empty (open addressing; emptied with the glyphs) */
	unsigned short glyph_slots[GLYPH_SLOTS];
	int shelf_x, shelf_y, shelf_height;
	float last_scale;

	struct vertex vertices[MAXIMUM_QUADS * 6];
#ifdef OVERLAY_TEXELS
	/* (the bgfx backend: the atlas's texels here, the rows changed since it
	last had them, and the icons premultiplied; d3d8_bgfx.inl draws) */
	unsigned char *atlas_texels, *icon_texels;
	int dirty_top, dirty_bottom;
#endif
} overlay;

/* ---------- the device's buttons */

static const unsigned int button_glyphs[NUMBER_OF_PROMPT_SCHEMES][NUMBER_OF_UI_BUTTONS] =
{
	/* keyboard: Enter, Backspace, E, Tab, F2, Q, X, Q, C (the game's keys
	for them, xinput_sdl.c; C is Online Games' Link Profile, F2 its My
	Profile: escape is B), Left, Right, F1 */
	{ 0xE05E, 0xE038, 0xE05A, 0xE0D1, 0xE06F, 0xE0B3, 0xE0E3, 0xE0B3, 0xE046, 0xE020, 0xE022, 0xE067 },
	/* Xbox: A, B, X, Y, menu, LT, RT, LB, RB, -, -, view */
	{ 0xE004, 0xE006, 0xE01E, 0xE020, 0xE014, 0xE047, 0xE04D, 0xE043, 0xE049, 0, 0, 0xE01C },
	/* PlayStation: cross, circle, square, triangle, options, L2, R2, L1, R1,
	-, -, share */
	{ 0xE04B, 0xE041, 0xE051, 0xE053, 0xE009, 0xE07D, 0xE085, 0xE078, 0xE080, 0, 0, 0xE00B },
	/* Switch (by position, as SDL gives its buttons: the south is its B,
	the east its A, the west its Y, the north its X): B, A, Y, X, plus, ZL,
	ZR, L, R, d-pad left and right, minus */
	{ 0xE006, 0xE004, 0xE01A, 0xE018, 0xE00E, 0xE01C, 0xE01E, 0xE00A, 0xE010, 0xE037, 0xE03A, 0xE00C },
	/* Steam Deck: A, B, X, Y, menu, L2, R2, L1, R1, d-pad left and right,
	view */
	{ 0xE001, 0xE003, 0xE01D, 0xE01F, 0xE00F, 0xE009, 0xE015, 0xE007, 0xE013, 0xE027, 0xE02A, 0xE01B },
	/* Wii U (by label, as the Wii U port presses them: A is A): A, B, X,
	Y, plus, ZL, ZR, L, R, d-pad left and right, minus */
	{ 0xE005, 0xE007, 0xE017, 0xE019, 0xE00F, 0xE01B, 0xE01D, 0xE00B, 0xE013, 0xE02B, 0xE02E, 0xE00D },
	/* Steam Controller: A, B, X, Y, start, LT, RT, LB, RB, d-pad left and
	right, back */
	{ 0xE022, 0xE024, 0xE036, 0xE038, 0xE034, 0xE04D, 0xE059, 0xE049, 0xE055, 0xE040, 0xE043, 0xE026 },
};

static const int button_fonts[NUMBER_OF_PROMPT_SCHEMES] =
{
	POSIX_UI_FONT_KEYBOARD, POSIX_UI_FONT_XBOX, POSIX_UI_FONT_PLAYSTATION, POSIX_UI_FONT_NINTENDO,
	POSIX_UI_FONT_STEAM_DECK, POSIX_UI_FONT_WIIU, POSIX_UI_FONT_STEAM_CONTROLLER,
};

static int scheme(void)
{
	int value = platform_prompt_scheme();

	return value >= 0 && value < NUMBER_OF_PROMPT_SCHEMES ? value : PROMPT_SCHEME_XBOX;
}

/* AUTO's buttons for an Xbox-like pad: 0 snapchipper's (as before the HD
buttons), 1 DKrumpp's Duke ones */
#define AUTO_XBOX_PAD_DUKE 0

/* input.button_style's choices: the controller used last, or one named */
enum
{
	BUTTON_STYLE_AUTO,
	BUTTON_STYLE_DUKE,
	BUTTON_STYLE_XBOX,
	BUTTON_STYLE_PLAYSTATION,
	BUTTON_STYLE_SWITCH,
	/* (chester's: the Xbox 360 controller's, and the Xbox Slim's, the
	original Xbox's Controller S, with the 360's face buttons) */
	BUTTON_STYLE_XBOX_360,
	BUTTON_STYLE_XBOX_SLIM,
};

/* input.button_look's choices: DKrumpp's gems, his flat buttons, or the
Duke's face buttons as Dark Gems (his gems for the rest) */
enum
{
	BUTTON_LOOK_GEM,
	BUTTON_LOOK_FLAT,
	BUTTON_LOOK_DARK_GEMS,
};

/* input.button_style and input.button_look (BUTTON_LOOK_*), read again when
the settings change */
static void button_settings(int *style, int *flat)
{
	static unsigned long read_at = (unsigned long)-1;
	static int read_style, read_flat;

	if (read_at != config_changes())
	{
		static const char *const names[] = { "auto", "duke", "xbox", "playstation", "switch", "xbox_360",
			"xbox_slim" };
		const char *value = config_string("input.button_style");
		int index;

		read_at = config_changes();
		read_style = BUTTON_STYLE_AUTO;
		for (index = 0; value && index < (int)(sizeof(names) / sizeof(names[0])); index++)
		{
			if (!strcmp(value, names[index]))
				read_style = index;
		}
		value = config_string("input.button_look");
		read_flat = !value ? BUTTON_LOOK_GEM : !strcmp(value, "flat") ? BUTTON_LOOK_FLAT :
			!strcmp(value, "dark_gems") ? BUTTON_LOOK_DARK_GEMS : BUTTON_LOOK_GEM;
	}
	*style = read_style;
	*flat = read_flat;
}

/* the device a prompt is drawn as: the one used last, or input.button_style's
(the keyboard's key caps stay while it was used last) */
static int style_scheme(int style)
{
	int device = scheme();

	if (device == PROMPT_SCHEME_KEYBOARD)
		return device;
	switch (style)
	{
	case BUTTON_STYLE_DUKE:
	case BUTTON_STYLE_XBOX:
	case BUTTON_STYLE_XBOX_360:
	case BUTTON_STYLE_XBOX_SLIM: return PROMPT_SCHEME_XBOX;
	case BUTTON_STYLE_PLAYSTATION: return PROMPT_SCHEME_PLAYSTATION;
	case BUTTON_STYLE_SWITCH: return PROMPT_SCHEME_NINTENDO;
	default: return device;
	}
}

/* ---------- gathering */

void ui_overlay_cutout(float x, float y, float width, float height)
{
	if (overlay.cutout_count >= 4)
		return;
	overlay.cutouts[overlay.cutout_count][0] = x;
	overlay.cutouts[overlay.cutout_count][1] = y;
	overlay.cutouts[overlay.cutout_count][2] = x + width;
	overlay.cutouts[overlay.cutout_count][3] = y + height;
	overlay.cutout_count++;
}

int ui_overlay_available(void)
{
	return !overlay.failed;
}

static struct quad *new_quad(void)
{
	struct quad *quad;

	if (overlay.quad_count >= MAXIMUM_QUADS)
		return NULL;
	quad = &overlay.quads[overlay.quad_count++];
	memset(quad, 0, sizeof(*quad));
	quad->u0 = -1.0f;
	quad->layer = overlay.layer;
	return quad;
}

void ui_overlay_layer(int layer)
{
	overlay.layer = layer < 0 ? 0 : layer >= MAXIMUM_LAYERS ? MAXIMUM_LAYERS - 1 : layer;
}

void ui_overlay_gradient(float x, float y, float width, float height, float radius, unsigned int top,
	unsigned int bottom)
{
	struct quad *quad = new_quad();

	if (!quad)
		return;
	quad->x = x;
	quad->y = y;
	quad->width = width;
	quad->height = height;
	quad->radius = radius;
	quad->top = top;
	quad->bottom = bottom;
}

void ui_overlay_rect(float x, float y, float width, float height, float radius, unsigned int color)
{
	ui_overlay_gradient(x, y, width, height, radius, color, color);
}

void ui_overlay_outline(float x, float y, float width, float height, float radius, float thickness,
	unsigned int color)
{
	struct quad *quad = new_quad();

	if (!quad)
		return;
	quad->x = x;
	quad->y = y;
	quad->width = width;
	quad->height = height;
	quad->radius = radius;
	quad->thickness = thickness > 0.0f ? thickness : 1.0f;
	quad->top = quad->bottom = color;
}

static unsigned int next_codepoint(const char **cursor)
{
	const unsigned char *bytes = (const unsigned char *)*cursor;
	unsigned int codepoint;
	int extra;

	if (!*bytes)
		return 0;
	if (bytes[0] < 0x80) { codepoint = bytes[0]; extra = 0; }
	else if ((bytes[0] & 0xE0) == 0xC0) { codepoint = bytes[0] & 0x1F; extra = 1; }
	else if ((bytes[0] & 0xF0) == 0xE0) { codepoint = bytes[0] & 0x0F; extra = 2; }
	else { codepoint = bytes[0] & 0x07; extra = 3; }
	*cursor += 1;
	while (extra-- > 0 && (**cursor & 0xC0) == 0x80)
	{
		codepoint = (codepoint << 6) | (unsigned int)(**cursor & 0x3F);
		*cursor += 1;
	}
	return codepoint;
}

static int posix_font(int font)
{
	switch (font)
	{
	case UI_FONT_BOLD: return POSIX_UI_FONT_BOLD;
	case UI_FONT_MENU: return POSIX_UI_FONT_MENU;
	case UI_FONT_MENU_SMALL: return POSIX_UI_FONT_MENU_SMALL;
	case UI_FONT_TITLE: return POSIX_UI_FONT_TITLE;
	case UI_FONT_ONLINE_TITLE: return POSIX_UI_FONT_ONLINE_TITLE;
	case UI_FONT_ONLINE: return POSIX_UI_FONT_ONLINE;
	default: return POSIX_UI_FONT_REGULAR;
	}
}

/* hud_hires.c's: whether display.title_font is "cyborg" */
int hud_hires_title_font_cyborg(void);

/* a face's capitals' height, and its baseline below a line's top (as
lay_out_text places it), at a size of 1; 0 if it cannot be read */
static int face_lines(int face, float *capitals, float *baseline)
{
	static int read[POSIX_UI_FONT_COUNT];
	static float capitals_of[POSIX_UI_FONT_COUNT], baseline_of[POSIX_UI_FONT_COUNT];

	if (face < 0 || face >= POSIX_UI_FONT_COUNT)
		return 0;
	if (!read[face])
	{
		float ascent, descent;
		int width, height, x, y;
		unsigned char *bitmap = posix_ui_font_glyph(face, 100.0f, 'H', &width, &height, &x, &y);

		read[face] = -1;
		if (bitmap && height > 0 && posix_ui_font_metrics(face, 100.0f, &ascent, &descent))
		{
			capitals_of[face] = (float)height / 100.0f;
			baseline_of[face] = ((100.0f - (ascent + descent)) * 0.5f + ascent) / 100.0f;
			read[face] = 1;
		}
		posix_ui_font_free(bitmap);
	}
	*capitals = capitals_of[face];
	*baseline = baseline_of[face];
	return read[face] > 0;
}

/* the face a font draws with: for the titles, display.title_font's, the
cyborg one (Cyborg Interface Gothic) sized to the classic one's capitals
and set on its baseline, so a screen lays its title out once (size and y
changed to match; y may be NULL) */
static int font_face(int font, float *size, float *y)
{
	int face = posix_font(font);
	float classic_capitals, classic_baseline, capitals, baseline, cyborg_size;

	if (face != POSIX_UI_FONT_TITLE || !hud_hires_title_font_cyborg() ||
		!face_lines(POSIX_UI_FONT_TITLE, &classic_capitals, &classic_baseline) ||
		!face_lines(POSIX_UI_FONT_TITLE_CYBORG, &capitals, &baseline))
	{
		return face;
	}
	cyborg_size = *size * classic_capitals / capitals;
	if (y)
		*y += *size * classic_baseline - cyborg_size * baseline;
	*size = cyborg_size;
	return POSIX_UI_FONT_TITLE_CYBORG;
}

static void forget_glyphs(void);

/* the menus' faces from the player's font files (display.high_res_font,
display.high_res_font_large: text_hires.c), read again when the settings
change; the glyphs drawn before go */
static void player_fonts_check(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static char used[2][1024];
	char paths[2][1024];
	int role;

	if (read_at == config_changes())
		return;
	read_at = config_changes();
	for (role = 0; role < 2; role++)
	{
		int font = role ? POSIX_UI_FONT_MENU : POSIX_UI_FONT_MENU_SMALL;

		text_hires_font_file(role, paths[role], sizeof(paths[role]));
		if (!strcmp(paths[role], used[role]))
			continue;
		snprintf(used[role], sizeof(used[role]), "%s", paths[role]);
		/* (text_hires.c logs a file it cannot read) */
		if (posix_ui_font_use_file(font, paths[role]))
			platform_log("Online Games: %s menu text drawn with %s", role ? "large" : "small", paths[role]);
		forget_glyphs();
	}
}

/* the font that draws a character: the menus' faces lack most scripts
(players' names), which Noto Sans Bold draws */
static int glyph_font(int font, unsigned int codepoint)
{
	player_fonts_check();
	if ((font == POSIX_UI_FONT_MENU || font == POSIX_UI_FONT_MENU_SMALL || font == POSIX_UI_FONT_TITLE ||
		font == POSIX_UI_FONT_TITLE_CYBORG || font == POSIX_UI_FONT_ONLINE_TITLE || font == POSIX_UI_FONT_ONLINE) &&
		codepoint > ' ' && !posix_ui_font_has(font, codepoint))
	{
		return POSIX_UI_FONT_BOLD;
	}
	return font;
}

/* whether a character is left out: one neither the face nor Noto Sans
Bold has (Chinese, Japanese and Korean, among others) takes no room and
draws nothing, rather than the font's empty box */
static int glyph_missing(int face, unsigned int codepoint)
{
	return codepoint > ' ' && !posix_ui_font_has(face, codepoint);
}

/* a string's width in the layout at a size: measured at the layout's own
scale (Present lays it out again at the window's) */
static float measure(int font, float size, const char *text)
{
	const char *cursor = text;
	unsigned int codepoint, previous = 0;
	int previous_font = -1;
	float width = 0.0f;

	while ((codepoint = next_codepoint(&cursor)) != 0)
	{
		int face = glyph_font(font, codepoint);

		if (glyph_missing(face, codepoint))
			continue;
		width += posix_ui_font_advance(face, size, codepoint, face == previous_font ? previous : 0);
		previous = codepoint;
		previous_font = face;
	}
	return width;
}

/* (text_shown.h's question: whether a face, the context, draws a character) */
static int face_has(void *context, unsigned int codepoint)
{
	int face = (int)(intptr_t)context;

	return !glyph_missing(glyph_font(face, codepoint), codepoint);
}

static int shown_face(int font)
{
	float scale = 10.0f;

	return font_face(font, &scale, NULL);
}

int ui_overlay_text_shown(int font, const char *text, char *out, int size)
{
	return text_shown(text, face_has, (void *)(intptr_t)shown_face(font), out, size);
}

void ui_overlay_name_shown(int font, const char *name, char *out, int size)
{
	text_shown_name(name, face_has, (void *)(intptr_t)shown_face(font), out, size);
}

/* text to draw: as it is, or "?" when the face shows none of its characters
(a string of only letters it lacks, never drawn as nothing) */
static const char *marked(int face, const char *text)
{
	const char *cursor = text;
	unsigned int codepoint;
	int blank = 1;

	while ((codepoint = next_codepoint(&cursor)) != 0)
	{
		if (codepoint <= ' ')
			continue;
		if (!glyph_missing(glyph_font(face, codepoint), codepoint))
			return text;
		blank = 0;
	}
	return blank ? text : "?";
}

float ui_overlay_text_width(int font, float size, const char *text)
{
	int face;

	if (!text)
		return 0.0f;
	face = font_face(font, &size, NULL);
	return measure(face, size, marked(face, text));
}

static float add_skewed_text(int font, float size, float x, float y, int align, unsigned int color, float skew,
	const char *text)
{
	int length;
	float width;

	text = marked(font, text);
	length = (int)strlen(text);
	width = measure(font, size, text);

	if (overlay.text_count >= MAXIMUM_TEXTS ||
		overlay.text_used + length + 1 > MAXIMUM_TEXT)
	{
		return width;
	}
	overlay.texts[overlay.text_count].font = font;
	overlay.texts[overlay.text_count].align = align;
	overlay.texts[overlay.text_count].size = size;
	overlay.texts[overlay.text_count].x = x;
	overlay.texts[overlay.text_count].y = y;
	overlay.texts[overlay.text_count].color = color;
	overlay.texts[overlay.text_count].layer = overlay.layer;
	overlay.texts[overlay.text_count].skew = skew;
	overlay.texts[overlay.text_count].unit_scale = 0.0f;
	overlay.texts[overlay.text_count].offset = overlay.text_used;
	memcpy(overlay.text + overlay.text_used, text, (size_t)length + 1);
	overlay.text_used += length + 1;
	overlay.text_count++;
	return width;
}

static float add_text(int font, float size, float x, float y, int align, unsigned int color, const char *text)
{
	return add_skewed_text(font, size, x, y, align, color, 0.0f, text);
}

float ui_overlay_text(int font, float size, float x, float y, int align, unsigned int color, const char *text)
{
	int face;

	if (!text || !*text)
		return 0.0f;
	face = font_face(font, &size, &y);
	return add_text(face, size, x, y, align, color, text);
}

static int utf8(unsigned int codepoint, char *out);

void ui_overlay_tag_glyph(int large, unsigned int codepoint, float unit_scale, float unit_width, float cell_left,
	float cell_width, float baseline, unsigned int color)
{
	char text[8];
	int length;

	if (codepoint <= ' ' || unit_scale <= 0.0f || overlay.text_count >= MAXIMUM_TEXTS ||
		overlay.text_used + 8 > MAXIMUM_TEXT)
	{
		return;
	}
	player_fonts_check();
	length = utf8(codepoint, text);
	text[length] = 0;
	overlay.texts[overlay.text_count].font = large ? POSIX_UI_FONT_MENU : POSIX_UI_FONT_MENU_SMALL;
	overlay.texts[overlay.text_count].align = UI_ALIGN_LEFT;
	overlay.texts[overlay.text_count].size = 0.0f;
	overlay.texts[overlay.text_count].x = cell_left;
	overlay.texts[overlay.text_count].y = baseline;
	overlay.texts[overlay.text_count].color = color;
	overlay.texts[overlay.text_count].layer = overlay.layer;
	overlay.texts[overlay.text_count].skew = 0.0f;
	overlay.texts[overlay.text_count].offset = overlay.text_used;
	overlay.texts[overlay.text_count].unit_scale = unit_scale;
	overlay.texts[overlay.text_count].unit_width = unit_width;
	overlay.texts[overlay.text_count].cell_width = cell_width;
	memcpy(overlay.text + overlay.text_used, text, (size_t)length + 1);
	overlay.text_used += length + 1;
	overlay.text_count++;
}

/* (a color's alpha times a share of it) */
static unsigned int fade(unsigned int color, float share)
{
	float alpha = (float)(color & 0xFF) * share;

	return (color & 0xFFFFFF00) | (unsigned int)(alpha < 0.0f ? 0.0f : alpha > 255.0f ? 255.0f : alpha);
}

float ui_overlay_text_glow(int font, float size, float x, float y, int align, unsigned int color,
	unsigned int glow, const char *text)
{
	/* the glow: the text again, faint, in a ring of offsets around it at two
	distances (quads only, as the menus' glow is a blurred copy) */
	static const float ring[8][2] =
	{
		{ 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f },
		{ 0.7f, 0.7f }, { -0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, -0.7f },
	};
	/* (the glow's spread by the size asked for, whatever the face) */
	float spread = size * 0.06f > 0.6f ? size * 0.06f : 0.6f;
	int face = font_face(font, &size, &y);
	int index;

	if (!text || !*text)
		return 0.0f;
	/* (the drop shadow, a unit down and right) */
	add_text(face, size, x + 0.8f, y + 1.0f, align, fade(0x000000FF, (float)(color & 0xFF) / 255.0f * 0.7f), text);
	/* (no glow: the shadow alone) */
	for (index = 0; index < 8 && (glow & 0xFF); index++)
	{
		add_text(face, size, x + ring[index][0] * spread * 2.0f, y + ring[index][1] * spread * 2.0f, align,
			fade(glow, 0.10f), text);
		add_text(face, size, x + ring[index][0] * spread, y + ring[index][1] * spread, align, fade(glow, 0.16f), text);
	}
	return add_text(face, size, x, y, align, color, text);
}

/* ---------- the Xbox menus' pieces */

void ui_overlay_panel(float x, float y, float width, float height, int lit)
{
	float radius = 7.0f;
	int ring;

	/* (lit: an outer glow, fading out from the edge) */
	if (lit)
	{
		for (ring = 1; ring <= 4; ring++)
		{
			ui_overlay_outline(x - ring, y - ring, width + 2 * ring, height + 2 * ring, radius + ring, 1.0f,
				fade(0x3D8BFFFF, 0.28f / (float)ring));
		}
	}
	ui_overlay_gradient(x, y, width, height, radius, lit ? 0x0B2A5EF0 : 0x0A2350B8, lit ? 0x061740F4 : 0x04102AC8);
	/* the faint inner glow, along the inside of the edge */
	for (ring = 1; ring <= 3; ring++)
	{
		ui_overlay_outline(x + ring, y + ring, width - 2 * ring, height - 2 * ring, radius - ring, 1.0f,
			fade(0x3D8BFFFF, (lit ? 0.16f : 0.10f) / (float)ring));
	}
	ui_overlay_outline(x, y, width, height, radius, 1.0f, lit ? 0x4F9DFFFF : 0x2F6DD0D0);
}

void ui_overlay_band(float left, float right, float top, float bottom)
{
	ui_overlay_gradient(left, top, right - left, bottom - top, 0, 0x0A2A6A70, 0x04153A80);
	/* the rule: bright, with a faint glow above and below */
	ui_overlay_rect(left, top - 2.0f, right - left, 2.0f, 0, 0x3D8BFF30);
	ui_overlay_rect(left, top + 1.0f, right - left, 2.0f, 0, 0x3D8BFF30);
	ui_overlay_rect(left, top - 0.5f, right - left, 1.5f, 0, 0x4F9DFFFF);
}

void ui_overlay_prompt_bar(float left, float right, float top, float bottom)
{
	ui_overlay_gradient(left, top, right - left, bottom - top, 0, 0x000000D0, 0x000000B0);
	ui_overlay_rect(left, top - 2.0f, right - left, 2.0f, 0, 0x3D8BFF30);
	ui_overlay_rect(left, top - 0.5f, right - left, 1.5f, 0, 0x4F9DFFFF);
}

static int utf8(unsigned int codepoint, char *out)
{
	out[0] = (char)(0xE0 | (codepoint >> 12));
	out[1] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
	out[2] = (char)(0x80 | (codepoint & 0x3F));
	out[3] = 0;
	return 3;
}

/* how each device's buttons are drawn: an Xbox-like pad's by its icons
(draw_icon; the d-pad's as a pill), a Nintendo pad's face buttons as grey
balls with its own letters, a PlayStation pad's by Kenney's glyphs, the
other buttons as dark pills with a label, the keyboard's as light key caps;
the Steam Deck's, the Steam Controller's and the Wii U's all by Kenney's
glyphs (kenney_device), as pills and balls where a build has no font for
them */
static const char *const pill_labels[NUMBER_OF_PROMPT_SCHEMES][NUMBER_OF_UI_BUTTONS] =
{
	/* (the keyboard's keys for them: xinput_sdl.c; C is Online Games' Link
	Profile, F1 Back, F2 Start) */
	{ "ENTER", "BKSP", "E", "TAB", "F2", "Q", "X", "Q", "C", "\xE2\x86\x90", "\xE2\x86\x92", "F1" },
	{ "A", "B", "X", "Y", "START", "LT", "RT", "LB", "RB", "\xE2\x80\xB9", "\xE2\x80\xBA", "BACK" },
#ifdef HALO_CONSOLE_HANDHELD_BUTTONS
	/* (the PlayStation Vita's: it has no L2 or R2) */
	{ "", "", "", "", "START", "SELECT+L", "SELECT+R", "L", "R", "\xE2\x80\xB9", "\xE2\x80\xBA", "SELECT" },
#else
	{ "", "", "", "", "OPTIONS", "L2", "R2", "L1", "R1", "\xE2\x80\xB9", "\xE2\x80\xBA", "SHARE" },
#endif
	/* (Nintendo's south and east are B and A where the Xbox's are A and B,
	its west and north Y and X) */
	{ "B", "A", "Y", "X", "+", "ZL", "ZR", "L", "R", "\xE2\x80\xB9", "\xE2\x80\xBA", "\xE2\x88\x92" },
	{ "A", "B", "X", "Y", "MENU", "L2", "R2", "L1", "R1", "\xE2\x80\xB9", "\xE2\x80\xBA", "VIEW" },
	/* (the Wii U's by label: A is A) */
	{ "A", "B", "X", "Y", "+", "ZL", "ZR", "L", "R", "\xE2\x80\xB9", "\xE2\x80\xBA", "\xE2\x88\x92" },
	{ "A", "B", "X", "Y", "START", "LT", "RT", "LB", "RB", "\xE2\x80\xB9", "\xE2\x80\xBA", "BACK" },
};

/* a pill's or key cap's label: the d-pad's arrows only if a face draws them
(the menus' face, else Noto Sans Bold: glyph_font), else "\u2039" and
"\u203A", else "<" and ">", never a blank cap */
static const char *pill_label(int device, int button)
{
	static const unsigned int arrows[2][3] = { { 0x2190, 0x2039, '<' }, { 0x2192, 0x203A, '>' } };
	static const char *const texts[2][3] = { { "\xE2\x86\x90", "\xE2\x80\xB9", "<" },
		{ "\xE2\x86\x92", "\xE2\x80\xBA", ">" } };
	int side, choice;

	if (button != UI_BUTTON_DPAD_LEFT && button != UI_BUTTON_DPAD_RIGHT)
		return pill_labels[device][button];
	side = button == UI_BUTTON_DPAD_RIGHT;
	/* (the label's own first: the keyboard's arrow keys, the pads' chevrons) */
	choice = device == 0 ? 0 : 1;
	for (; choice < 2; choice++)
	{
		if (posix_ui_font_has(POSIX_UI_FONT_MENU, arrows[side][choice]) ||
			posix_ui_font_has(POSIX_UI_FONT_BOLD, arrows[side][choice]))
		{
			return texts[side][choice];
		}
	}
	return texts[side][2];
}

/* the Xbox's face buttons' colors, lit at the top and deep at the bottom */
static const unsigned int face_colors[4][2] =
{
	{ 0x9BE57AFF, 0x2C8A1CFF }, /* A green */
	{ 0xFF8A7AFF, 0xB0201CFF }, /* B red */
	{ 0x8FB4FFFF, 0x2448B8FF }, /* X blue */
	{ 0xFFE680FF, 0xC48A0CFF }, /* Y yellow */
};

/* (whether the device's Kenney font has the button) */
static int kenney_glyph(int device, int button)
{
	return button_glyphs[device][button] && posix_ui_font_has(button_fonts[device], button_glyphs[device][button]);
}

/* (a device whose every button is Kenney's glyph: the Steam Deck, the
Steam Controller and the Wii U) */
static int kenney_device(int device)
{
	return device == PROMPT_SCHEME_STEAM_DECK || device == PROMPT_SCHEME_STEAM_CONTROLLER ||
		device == PROMPT_SCHEME_WIIU;
}

/* Kenney's glyphs (a face button's, at a font size of 100: stb_truetype's,
by the font's ascent and descent) fill the line from 27 down to its
baseline at 99, and 74 across: drawn at the button's size they were 72
percent of it, from 27 down. Here a glyph fills four fifths of the
button, centered on it, as snapchipper's icons fill theirs (10 to 90):
its font at KENNEY_LINE times size, raised by KENNEY_RAISE times size */
#define KENNEY_LINE 1.12f
#define KENNEY_RAISE 0.21f

static float kenney_width(int device, int button, float size)
{
	char text[4];

	utf8(button_glyphs[device][button], text);
	return measure(button_fonts[device], size * KENNEY_LINE, text);
}

static float draw_kenney(int device, int button, float size, float x, float y, unsigned int color)
{
	char text[4];

	utf8(button_glyphs[device][button], text);
	return add_text(button_fonts[device], size * KENNEY_LINE, x, y - size * KENNEY_RAISE, UI_ALIGN_LEFT, color, text);
}

/* the icon of a button (an Xbox-like pad's), or -1: the d-pad has none */
static int button_icon(int button)
{
	return button >= UI_BUTTON_A && button <= UI_BUTTON_RIGHT_SHOULDER ? button :
		button == UI_BUTTON_BACK ? 9 : -1;
}

/* the columns an icon draws (its pixels' alpha), measured once */
static void measure_icons(void)
{
	int icon, size = ui_prompt_icon_size;

	if (overlay.icons_measured)
		return;
	for (icon = 0; icon < NUMBER_OF_ICONS; icon++)
	{
		const unsigned char *pixels = (const unsigned char *)ui_prompt_icons[icon];
		int x, y, left = size, right = 0;

		for (y = 0; y < size; y++)
		{
			for (x = 0; x < size; x++)
			{
				if (pixels[(y * size + x) * 4 + 3] > 8)
				{
					left = x < left ? x : left;
					right = x + 1 > right ? x + 1 : right;
				}
			}
		}
		overlay.icon_left[icon] = right > left ? left : 0;
		overlay.icon_right[icon] = right > left ? right : size;
	}
	overlay.icons_measured = 1;
}

/* an icon's width at a size (the square's height), its drawn columns */
static float icon_width(int icon, float size)
{
	measure_icons();
	return size * (float)(overlay.icon_right[icon] - overlay.icon_left[icon]) / (float)ui_prompt_icon_size;
}

static float draw_icon(int icon, float size, float x, float y, unsigned int color)
{
	struct quad *quad = new_quad();
	float width = icon_width(icon, size);

	if (!quad)
		return width;
	quad->x = x;
	quad->y = y;
	quad->width = width;
	quad->height = size;
	quad->radius = ICON_MARK;
	quad->thickness = (float)icon;
	quad->top = quad->bottom = color;
	quad->u0 = (float)overlay.icon_left[icon] / (float)ui_prompt_icon_size;
	quad->u1 = (float)overlay.icon_right[icon] / (float)ui_prompt_icon_size;
	quad->v0 = 0.0f;
	quad->v1 = 1.0f;
	return width;
}

void ui_overlay_picture(int serial, const unsigned char *pixels, int width, int height, float x, float y,
	float draw_width, float draw_height, unsigned int color)
{
	struct quad *quad;

	if (!serial || !pixels || width <= 0 || height <= 0)
		return;
	if (serial != overlay.picture_serial)
	{
		unsigned char *copy = malloc((size_t)width * (size_t)height * 4);

		if (!copy)
			return;
		memcpy(copy, pixels, (size_t)width * (size_t)height * 4);
		free(overlay.picture_pixels);
		overlay.picture_pixels = copy;
		overlay.picture_width = width;
		overlay.picture_height = height;
		overlay.picture_serial = serial;
	}
	quad = new_quad();
	if (!quad)
		return;
	quad->x = x;
	quad->y = y;
	quad->width = draw_width;
	quad->height = draw_height;
	quad->radius = PICTURE_MARK;
	quad->top = quad->bottom = color;
	quad->u0 = 0.0f;
	quad->v0 = 0.0f;
	quad->u1 = 1.0f;
	quad->v1 = 1.0f;
	quad->picture = 1;
}

#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

/* ---------- the art */

static int art_index(int key)
{
	int index;

	for (index = 0; index < overlay.art_count; index++)
	{
		if (overlay.art[index].key == key)
			return index;
	}
	return -1;
}

static int kept_index(int key)
{
	int index;

	for (index = 0; index < overlay.kept_count; index++)
	{
		if (overlay.kept[index].key == key)
			return index;
	}
	return -1;
}

static void kept_drop(int index)
{
	overlay.kept_bytes -= (size_t)overlay.kept[index].width * (size_t)overlay.kept[index].height * 4;
	free(overlay.kept[index].pixels);
	overlay.kept[index] = overlay.kept[--overlay.kept_count];
}

/* a piece's pixels kept (taken: freed by the overlay), as placed */
static void kept_add(int key, unsigned char *pixels, int width, int height, int whole)
{
	size_t bytes = (size_t)width * (size_t)height * 4;
	int index = kept_index(key);

	if (index >= 0)
		kept_drop(index);
	if (bytes > MAXIMUM_KEPT_ART_BYTES)
	{
		free(pixels);
		return;
	}
	while (overlay.kept_count && (overlay.kept_count >= MAXIMUM_ART ||
		overlay.kept_bytes + bytes > MAXIMUM_KEPT_ART_BYTES))
	{
		int oldest = 0;

		for (index = 1; index < overlay.kept_count; index++)
		{
			if (overlay.kept[index].used < overlay.kept[oldest].used)
				oldest = index;
		}
		kept_drop(oldest);
	}
	index = overlay.kept_count++;
	overlay.kept[index].key = key;
	overlay.kept[index].pixels = pixels;
	overlay.kept[index].width = width;
	overlay.kept[index].height = height;
	overlay.kept[index].whole = whole;
	overlay.kept[index].used = ++overlay.kept_clock;
	overlay.kept_bytes += bytes;
}

int ui_overlay_art_known(int key)
{
	return key && (art_index(key) >= 0 || kept_index(key) >= 0);
}

/* the atlas emptied (the pieces' pixels kept) */
static void art_clear(void)
{
	overlay.art_count = 0;
	memset(overlay.art_skyline, 0, sizeof(overlay.art_skyline));
	overlay.art_picture_serial = 0;
	overlay.art_serial++;
}

void ui_overlay_art_forget(void)
{
	art_clear();
	while (overlay.kept_count)
		kept_drop(overlay.kept_count - 1);
}

void ui_overlay_art_fresh_screen(void)
{
	/* (only before any of this frame's art is drawn: art_place) */
	if (!overlay.art_drawn && overlay.art_count)
	{
		art_clear();
		overlay.art_fresh = 1;
	}
}

/* the part of a picture to keep in the atlas: its texels that are not
wholly clear, and ART_GAP clear ones around them where the picture has
them, so that filtering at the part's edge reads what it read in the
whole picture. The menus' pictures have wide clear margins (a main menu
row's words fill about half of its 1024 by 256), and kept whole they
filled the atlas before a screen's last pictures were in it, which were
then halved to fit and drawn blurrier than the rest (#3136) */
static void art_kept_part(const unsigned char *pixels, int width, int height, int *left, int *top, int *right,
	int *bottom)
{
	int row, column;

	*left = width;
	*top = height;
	*right = *bottom = -1;
	for (row = 0; row < height; row++)
	{
		const unsigned char *line = pixels + (size_t)row * (size_t)width * 4;

		for (column = 0; column < width; column++)
		{
			if (line[column * 4 + 3])
			{
				*left = column < *left ? column : *left;
				*right = column > *right ? column : *right;
				*top = row < *top ? row : *top;
				*bottom = row;
			}
		}
	}
	/* (a picture wholly clear: one texel of it) */
	if (*right < 0)
	{
		*left = *top = *right = *bottom = 0;
		return;
	}
	*left = *left > ART_GAP ? *left - ART_GAP : 0;
	*top = *top > ART_GAP ? *top - ART_GAP : 0;
	*right = *right + ART_GAP < width - 1 ? *right + ART_GAP : width - 1;
	*bottom = *bottom + ART_GAP < height - 1 ? *bottom + ART_GAP : height - 1;
}

/* a piece put in the atlas, the part of it art_kept_part keeps (its edge
texels repeated into the gap around it, so that filtering at its edge reads
none of its neighbors'): its index, -1 when it doesn't fit */
static int art_add(int key, const unsigned char *pixels, int width, int height)
{
	int index, row, x, y, left, top, right, bottom, kept_width, kept_height;

	if (width <= 0 || height <= 0 || overlay.art_count >= MAXIMUM_ART)
		return -1;
	art_kept_part(pixels, width, height, &left, &top, &right, &bottom);
	kept_width = right - left + 1;
	kept_height = bottom - top + 1;
	if (kept_width + 2 * ART_GAP > ART_SIZE || kept_height + 2 * ART_GAP > ART_SIZE - ART_PICTURE_ROWS)
		return -1;
	if (!overlay.art_texels)
	{
		overlay.art_texels = calloc((size_t)ART_SIZE * ART_SIZE, 4);
		if (!overlay.art_texels)
			return -1;
	}
	/* (the lowest place along the skyline the piece and its gap fit) */
	{
		int columns = (kept_width + 2 * ART_GAP + ART_COLUMN - 1) / ART_COLUMN, column, best = -1, best_top = 0;

		for (column = 0; column + columns <= ART_SIZE / ART_COLUMN; column++)
		{
			int top = 0, at;

			for (at = column; at < column + columns; at++)
				top = overlay.art_skyline[at] > top ? overlay.art_skyline[at] : top;
			if (best < 0 || top < best_top)
			{
				best = column;
				best_top = top;
			}
		}
		if (best < 0 || best_top + kept_height + 2 * ART_GAP > ART_SIZE - ART_PICTURE_ROWS)
			return -1;
		for (column = best; column < best + columns; column++)
			overlay.art_skyline[column] = (unsigned short)(best_top + kept_height + 2 * ART_GAP);
		x = best * ART_COLUMN + ART_GAP;
		y = best_top + ART_GAP;
	}
	for (row = -ART_GAP; row < kept_height + ART_GAP; row++)
	{
		int from_row = top + (row < 0 ? 0 : row >= kept_height ? kept_height - 1 : row);
		unsigned char *to = overlay.art_texels + ((size_t)(y + row) * ART_SIZE + (size_t)x) * 4;
		const unsigned char *from = pixels + ((size_t)from_row * (size_t)width + (size_t)left) * 4;
		int column;

		memcpy(to, from, (size_t)kept_width * 4);
		for (column = 1; column <= ART_GAP; column++)
		{
			memcpy(to - column * 4, from, 4);
			memcpy(to + (size_t)(kept_width - 1 + column) * 4, from + (size_t)(kept_width - 1) * 4, 4);
		}
	}
	index = overlay.art_count++;
	overlay.art[index].key = key;
	overlay.art[index].x = x;
	overlay.art[index].y = y;
	overlay.art[index].width = width;
	overlay.art[index].height = height;
	overlay.art[index].left = left;
	overlay.art[index].top = top;
	overlay.art[index].kept_width = kept_width;
	overlay.art[index].kept_height = kept_height;
	overlay.art_serial++;
	return index;
}

/* a picture made half as wide and high, in place (each texel the average
of the four it takes the place of) */
static void art_halve(unsigned char *pixels, unsigned long *width, unsigned long *height)
{
	unsigned long half_width = (*width + 1) / 2, half_height = (*height + 1) / 2, row, column;

	for (row = 0; row < half_height; row++)
	for (column = 0; column < half_width; column++)
	{
		unsigned long sum[4] = { 0, 0, 0, 0 }, count = 0, dy, dx, channel;

		for (dy = 0; dy < 2; dy++)
		for (dx = 0; dx < 2; dx++)
		{
			unsigned long y = MIN(row * 2 + dy, *height - 1), x = MIN(column * 2 + dx, *width - 1);

			for (channel = 0; channel < 4; channel++)
				sum[channel] += pixels[(y * *width + x) * 4 + channel];
			count++;
		}
		for (channel = 0; channel < 4; channel++)
			pixels[(row * half_width + column) * 4 + channel] = (unsigned char)(sum[channel] / count);
	}
	*width = half_width;
	*height = half_height;
}

/* a picture too large for the atlas made the size the window draws it at
(draw_width by draw_height of the layout), where halving it would leave
fewer pixels than that: at most a quarter of the atlas's pixels, and never
smaller than its half. Nonzero when it was (*pixels a new block, the old
one freed); 0 when halving it is as good */
static int art_fit_to_window(unsigned char **pixels, unsigned long *width, unsigned long *height, float draw_width,
	float draw_height)
{
	double want_width, want_height, most = (double)(ART_SIZE / 2) * (double)(ART_SIZE / 2);
	unsigned long to_width, to_height, row, column;
	unsigned char *to;

	if (draw_width <= 0.0f || draw_height <= 0.0f || overlay.last_scale <= 0.0f || *width < 2 || *height < 2)
		return 0;
	want_width = (double)draw_width * overlay.last_scale;
	want_height = (double)draw_height * overlay.last_scale;
	if ((double)(*width / 2) >= want_width && (double)(*height / 2) >= want_height)
		return 0;
	/* (no larger than it is, nor than the atlas has room for) */
	if (want_width > (double)*width || want_height > (double)*height)
	{
		double shrink = MIN((double)*width / want_width, (double)*height / want_height);

		want_width *= shrink;
		want_height *= shrink;
	}
	if (want_width * want_height > most)
	{
		double shrink = sqrt(most / (want_width * want_height));

		want_width *= shrink;
		want_height *= shrink;
	}
	to_width = (unsigned long)want_width;
	to_height = (unsigned long)want_height;
	if (to_width > ART_SIZE - 2 * ART_GAP - ART_COLUMN)
		to_width = ART_SIZE - 2 * ART_GAP - ART_COLUMN;
	if (to_height > ART_SIZE - ART_PICTURE_ROWS - 2 * ART_GAP)
		to_height = ART_SIZE - ART_PICTURE_ROWS - 2 * ART_GAP;
	if (to_width <= (*width + 1) / 2 || to_height <= (*height + 1) / 2)
		return 0;
	to = malloc((size_t)to_width * (size_t)to_height * 4);
	if (!to)
		return 0;
	/* (each texel the four nearest its middle, weighed: it is made smaller by
	less than half) */
	for (row = 0; row < to_height; row++)
	{
		double y = ((double)row + 0.5) * (double)*height / (double)to_height - 0.5;
		unsigned long y0 = y > 0.0 ? (unsigned long)y : 0, y1 = MIN(y0 + 1, *height - 1);
		double fy = y > 0.0 ? y - (double)y0 : 0.0;

		for (column = 0; column < to_width; column++)
		{
			double x = ((double)column + 0.5) * (double)*width / (double)to_width - 0.5;
			unsigned long x0 = x > 0.0 ? (unsigned long)x : 0, x1 = MIN(x0 + 1, *width - 1), channel;
			double fx = x > 0.0 ? x - (double)x0 : 0.0;
			const unsigned char *a = *pixels + (y0 * *width + x0) * 4, *b = *pixels + (y0 * *width + x1) * 4;
			const unsigned char *c = *pixels + (y1 * *width + x0) * 4, *d = *pixels + (y1 * *width + x1) * 4;

			for (channel = 0; channel < 4; channel++)
			{
				double top = a[channel] + (b[channel] - a[channel]) * fx;
				double bottom = c[channel] + (d[channel] - c[channel]) * fx;

				to[(row * to_width + column) * 4 + channel] = (unsigned char)(top + (bottom - top) * fy + 0.5);
			}
		}
	}
	free(*pixels);
	*pixels = to;
	*width = to_width;
	*height = to_height;
	return 1;
}

/* a piece put in the atlas, room made for it when it is full: its index, -1
when it isn't drawn this frame. The atlas is made again at once only while
no piece of it is drawn this frame: the quads gathered before read their
texels from where they were put, which the pieces put after a remaking
would take (a large window's menus drew another picture's parts in place of
their title and rows, #2613). Otherwise the piece is left out of this frame
and the atlas made again at the next one's start (ui_overlay_present), as
the glyphs' atlas is. A piece that still doesn't fit an atlas made again for
the frame is too much for it beside the others: halved (pixels NULL: not
drawn) until it fits */
static int art_place(int key, unsigned char *pixels, const unsigned char *fixed, unsigned long *width,
	unsigned long *height)
{
	int index = art_add(key, pixels ? pixels : fixed, (int)*width, (int)*height);

	while (index < 0)
	{
		if (!overlay.art_drawn && overlay.art_count)
		{
			art_clear();
			overlay.art_fresh = 1;
		}
		else if (!overlay.art_fresh)
		{
			overlay.art_forget_next = 1;
			return -1;
		}
		else if (pixels && (*width > 1 || *height > 1))
			art_halve(pixels, width, height);
		else
			return -1;
		index = art_add(key, pixels ? pixels : fixed, (int)*width, (int)*height);
	}
	return index;
}

/* the frame's art drawn: the atlas made again for the next where a piece
didn't fit (art_place) */
static void art_frame_done(void)
{
	overlay.art_drawn = 0;
	if (overlay.art_forget_next)
	{
		overlay.art_forget_next = 0;
		art_clear();
	}
	/* (what doesn't fit an atlas the frame starts empty is too much for it) */
	overlay.art_fresh = !overlay.art_count;
}

int ui_overlay_art(int key, const unsigned char *pixels, int width, int height, float x, float y,
	float draw_width, float draw_height, unsigned int color)
{
	return ui_overlay_art_part(key, pixels, width, height, 0.0f, 0.0f, 1.0f, 1.0f, x, y, draw_width, draw_height,
		color);
}

/* along one side of a quad that draws a picture's texels from from to to
(either way round), the share of it, first to last (0 to 1), that draws the
part the atlas keeps (offset texels from the picture's edge, kept long), and
those texels from the part's own edge: FALSE when it draws none of it */
static int art_kept_span(float from, float to, int offset, int kept, float *first, float *last, float *first_texel,
	float *last_texel)
{
	float low = (float)offset, high = (float)(offset + kept);

	*first = 0.0f;
	*last = 1.0f;
	if (to != from)
	{
		float a = (low - from) / (to - from), b = (high - from) / (to - from);

		*first = a < b ? a : b;
		*last = a < b ? b : a;
		*first = *first > 0.0f ? *first : 0.0f;
		*last = *last < 1.0f ? *last : 1.0f;
		if (*last <= *first)
			return 0;
	}
	else if (from < low || from > high)
		return 0;
	*first_texel = from + *first * (to - from) - low;
	*last_texel = from + *last * (to - from) - low;
	return 1;
}

int ui_overlay_art_part(int key, const unsigned char *pixels, int width, int height, float u0, float v0, float u1,
	float v1, float x, float y, float draw_width, float draw_height, unsigned int color)
{
	struct quad *quad;
	int index;

	if (!key)
		return 0;
	index = art_index(key);
	if (index < 0)
	{
		unsigned long piece_width = width > 0 ? (unsigned long)width : 0, piece_height = height > 0 ? (unsigned long)height : 0;

		if (!pixels)
			return 0;
		index = art_place(key, NULL, pixels, &piece_width, &piece_height);
		if (index < 0)
			return 0;
	}
	overlay.art_drawn = 1;
	/* (only the part of the picture the atlas keeps: the rest is clear,
	art_add) */
	{
		float t0, t1, s0, s1;

		if (!art_kept_span(u0 * overlay.art[index].width, u1 * overlay.art[index].width, overlay.art[index].left,
			overlay.art[index].kept_width, &s0, &s1, &t0, &t1))
		{
			return 1;
		}
		x += s0 * draw_width;
		draw_width *= s1 - s0;
		u0 = (overlay.art[index].x + t0) / (float)ART_SIZE;
		u1 = (overlay.art[index].x + t1) / (float)ART_SIZE;
		if (!art_kept_span(v0 * overlay.art[index].height, v1 * overlay.art[index].height, overlay.art[index].top,
			overlay.art[index].kept_height, &s0, &s1, &t0, &t1))
		{
			return 1;
		}
		y += s0 * draw_height;
		draw_height *= s1 - s0;
		v0 = (overlay.art[index].y + t0) / (float)ART_SIZE;
		v1 = (overlay.art[index].y + t1) / (float)ART_SIZE;
	}
	quad = new_quad();
	if (!quad)
		return 0;
	quad->x = x;
	quad->y = y;
	quad->width = draw_width;
	quad->height = draw_height;
	quad->radius = PICTURE_MARK;
	quad->top = quad->bottom = color;
	quad->u0 = u0;
	quad->v0 = v0;
	quad->u1 = u1;
	quad->v1 = v1;
	quad->picture = 2;
	return 1;
}

int ui_overlay_art_size(int key, int *width, int *height)
{
	int index = key ? art_index(key) : -1;

	if (index < 0)
		return 0;
	*width = overlay.art[index].width;
	*height = overlay.art[index].height;
	return 1;
}

int ui_overlay_art_load(int key, const void *texture, float draw_width, float draw_height)
{
	unsigned char *pixels = NULL;
	unsigned long width = 0, height = 0;
	int index, whole = 0;

	if (!key)
		return 0;
	index = art_index(key);
	if (index >= 0)
		return overlay.art[index].whole ? 2 : 1;
	/* (a piece let go for room: put back as it was decoded) */
	index = kept_index(key);
	if (index >= 0)
	{
		int kept = index;

		width = (unsigned long)overlay.kept[kept].width;
		height = (unsigned long)overlay.kept[kept].height;
		overlay.kept[kept].used = ++overlay.kept_clock;
		index = art_place(key, NULL, overlay.kept[kept].pixels, &width, &height);
		if (index < 0)
			return 0;
		overlay.art[index].whole = overlay.kept[kept].whole;
		return overlay.kept[kept].whole ? 2 : 1;
	}
	if (!texture)
		return 0;
#ifndef HALO_CONSOLE_NO_GUIDE
	/* (the menus' own art: its PNG, the whole picture at its own size; else
	the game's texture, decoded) */
	{
		unsigned long data = ((const unsigned long *)texture)[1];

		whole = menu_art_registered(data);
		pixels = whole ? menu_art_pixels(data, &width, &height) : NULL;
		/* (a texture the texture cache draws a high-res one for, a menu's
		title: that one, the whole picture) */
		if (!whole && (pixels = xgpu_texture_override_rgba((const DWORD *)texture, &width, &height)) != NULL)
			whole = 1;
		if (!pixels)
			pixels = xgpu_texture_rgba((const DWORD *)texture, &width, &height);
	}
#endif
	if (!pixels)
		return 0;
	/* (a picture with more pixels than the window shows of it, the menus'
	larger redraws: halved while it keeps as many as the window has where it
	is drawn, and to a quarter of the atlas at most, so that a screen's
	pictures all fit; a window made larger draws them again,
	ui_overlay_present) */
	while (width > ART_SIZE / 2 || height > ART_SIZE / 2 ||
		(draw_width > 0.0f && draw_height > 0.0f && overlay.last_scale > 0.0f &&
			width / 2 >= (unsigned long)(draw_width * overlay.last_scale) &&
			height / 2 >= (unsigned long)(draw_height * overlay.last_scale)))
	{
		/* (one that halved would have fewer pixels than the window draws it
		with, the main menu's logo, 1440 wide at 1080 lines: made the
		window's size instead, as many pixels as a quarter of the atlas at
		most, and not stretched up from the half) */
		if (art_fit_to_window(&pixels, &width, &height, draw_width, draw_height))
			break;
		art_halve(pixels, &width, &height);
	}
	index = art_place(key, pixels, NULL, &width, &height);
	if (index < 0)
	{
		free(pixels);
		return 0;
	}
	overlay.art[index].whole = whole;
	kept_add(key, pixels, (int)width, (int)height, whole);
	return whole ? 2 : 1;
}

/* the picture the frame draws with: ui_overlay_picture's as it was given,
or, in a frame that draws art, the art's atlas with ui_overlay_picture's in
its last rows (made smaller to fit), its quads pointed there */
static void pictures_resolve(const unsigned char **pixels, int *width, int *height, int *serial)
{
	int index;

	*pixels = overlay.picture_pixels;
	*width = overlay.picture_width;
	*height = overlay.picture_height;
	*serial = overlay.picture_serial;
	if (!overlay.art_drawn || !overlay.art_texels)
		return;
	if (overlay.picture_pixels && overlay.picture_serial != overlay.art_picture_serial)
	{
		int top = ART_SIZE - ART_PICTURE_ROWS, row, column;
		float scale = 1.0f;

		if (overlay.picture_width > ART_SIZE)
			scale = (float)ART_SIZE / overlay.picture_width;
		if (overlay.picture_height * scale > ART_PICTURE_ROWS)
			scale = (float)ART_PICTURE_ROWS / overlay.picture_height;
		overlay.art_picture_width = (int)(overlay.picture_width * scale);
		overlay.art_picture_height = (int)(overlay.picture_height * scale);
		for (row = 0; row < overlay.art_picture_height; row++)
		for (column = 0; column < overlay.art_picture_width; column++)
		{
			int from_row = (int)(row / scale), from_column = (int)(column / scale);

			memcpy(overlay.art_texels + ((size_t)(top + row) * ART_SIZE + (size_t)column) * 4,
				overlay.picture_pixels + ((size_t)from_row * (size_t)overlay.picture_width + (size_t)from_column) * 4, 4);
		}
		overlay.art_picture_serial = overlay.picture_serial;
		overlay.art_serial++;
	}
	for (index = 0; index < overlay.quad_count; index++)
	{
		struct quad *quad = &overlay.quads[index];

		if (quad->picture != 1)
			continue;
		quad->u0 = 0.0f;
		quad->v0 = (float)(ART_SIZE - ART_PICTURE_ROWS) / ART_SIZE;
		quad->u1 = (float)overlay.art_picture_width / ART_SIZE;
		quad->v1 = (float)(ART_SIZE - ART_PICTURE_ROWS + overlay.art_picture_height) / ART_SIZE;
	}
	*pixels = overlay.art_texels;
	*width = ART_SIZE;
	*height = ART_SIZE;
	*serial = ART_SERIAL_BASE + (overlay.art_serial & 0x3FFFFFFF);
}

/* ---------- the medals */

#if defined(HALO_MEDAL_ICONS) && defined(HALO_MODS)
/* a medal's key by its place in the atlas (port_assets_atlas's names) */
static const char *medal_key(int index)
{
	return medal_icon(index)->key;
}
#endif

/* the atlas's texels, premultiplied (so that its smaller levels keep no
dark fringe), with the mods' icons over the game's (port_assets.c), made
once a generation of them; NULL without them */
static const unsigned char *medal_texels(void)
{
#ifdef HALO_MEDAL_ICONS
	if (!overlay.medal_texels && !overlay.medals_uploaded)
	{
		size_t texels = (size_t)ui_medal_atlas_width * (size_t)ui_medal_atlas_height, texel;
		const unsigned char *from = (const unsigned char *)ui_medal_atlas;
		unsigned char *to = malloc(texels * 4);

		if (!to)
			return NULL;
		for (texel = 0; texel < texels; texel++)
		{
			unsigned int alpha = from[texel * 4 + 3];

			to[texel * 4] = (unsigned char)(from[texel * 4] * alpha / 255);
			to[texel * 4 + 1] = (unsigned char)(from[texel * 4 + 1] * alpha / 255);
			to[texel * 4 + 2] = (unsigned char)(from[texel * 4 + 2] * alpha / 255);
			to[texel * 4 + 3] = (unsigned char)alpha;
		}
#ifdef HALO_MODS
		/* (the medals' margin, as tools/medal_assets.py draws them) */
		port_assets_atlas(to, ui_medal_atlas_width, ui_medal_atlas_height, ui_medal_atlas_cell,
			ui_medal_atlas_cell / 32 > 1 ? ui_medal_atlas_cell / 32 : 1, ui_medal_atlas_width / ui_medal_atlas_cell,
			MEDAL_ICON_COUNT, "medals", medal_key);
#endif
		overlay.medal_texels = to;
	}
#endif
	return overlay.medal_texels;
}

int ui_overlay_medals_available(void)
{
#ifdef HALO_MEDAL_ICONS
	return ui_overlay_available();
#else
	return 0;
#endif
}

void ui_overlay_medal(int medal, float x, float y, float size, unsigned int color)
{
#ifdef HALO_MEDAL_ICONS
	struct quad *quad;
	float cell_width = (float)ui_medal_atlas_cell / (float)ui_medal_atlas_width;
	float cell_height = (float)ui_medal_atlas_cell / (float)ui_medal_atlas_height;
	int columns = ui_medal_atlas_width / ui_medal_atlas_cell;
#ifdef HALO_MODS
	unsigned long generation = port_assets_generation();
#endif

	if (medal < 0 || medal >= columns * (ui_medal_atlas_height / ui_medal_atlas_cell) || !(color & 0xFF))
		return;
#ifdef HALO_MODS
	/* (the mods found again, or turned on or off: the atlas made again and
	sent again) */
	if (generation != overlay.medals_generation)
	{
		overlay.medals_generation = generation;
		free(overlay.medal_texels);
		overlay.medal_texels = NULL;
		overlay.medals_uploaded = 0;
		overlay.medals_serial++;
	}
#endif
	quad = new_quad();
	if (!quad)
		return;
	quad->x = x;
	quad->y = y;
	quad->width = quad->height = size;
	quad->radius = MEDAL_MARK;
	quad->thickness = 0.0f;
	quad->top = quad->bottom = color;
	quad->u0 = (float)(medal % columns) * cell_width;
	quad->v0 = (float)(medal / columns) * cell_height;
	quad->u1 = quad->u0 + cell_width;
	quad->v1 = quad->v0 + cell_height;
	overlay.medals_drawn = 1;
#else
	(void)medal;
	(void)x;
	(void)y;
	(void)size;
	(void)color;
#endif
}

/* ---------- the plasma */

/* the overlay's own noise: smooth value noise in octaves, tiling (from a
fixed seed: the same each run), white with the noise as its alpha */
static void plasma_noise(void)
{
	enum { CELLS = 4 };
	unsigned char *pixels;
	float lattice[3][32][32];
	unsigned int seed = 0x9E3779B9u;
	int octave, x, y;

	pixels = malloc(PLASMA_NOISE_SIZE * PLASMA_NOISE_SIZE * 4);
	if (!pixels)
		return;
	for (octave = 0; octave < 3; octave++)
	{
		for (y = 0; y < 32; y++)
		{
			for (x = 0; x < 32; x++)
			{
				seed = seed * 1664525u + 1013904223u;
				lattice[octave][y][x] = (float)(seed >> 8) / 16777216.0f;
			}
		}
	}
	for (y = 0; y < PLASMA_NOISE_SIZE; y++)
	{
		for (x = 0; x < PLASMA_NOISE_SIZE; x++)
		{
			float value = 0.0f, weight = 0.6f;

			for (octave = 0; octave < 3; octave++)
			{
				int cells = CELLS << octave;
				float fx = (float)x * cells / PLASMA_NOISE_SIZE, fy = (float)y * cells / PLASMA_NOISE_SIZE;
				int x0 = (int)fx, y0 = (int)fy, x1 = (x0 + 1) % cells, y1 = (y0 + 1) % cells;
				float tx = fx - x0, ty = fy - y0;
				float a, b;

				/* (smoothstep between the lattice's corners) */
				tx = tx * tx * (3.0f - 2.0f * tx);
				ty = ty * ty * (3.0f - 2.0f * ty);
				a = lattice[octave][y0][x0] + (lattice[octave][y0][x1] - lattice[octave][y0][x0]) * tx;
				b = lattice[octave][y1][x0] + (lattice[octave][y1][x1] - lattice[octave][y1][x0]) * tx;
				value += (a + (b - a) * ty) * weight;
				weight *= 0.5f;
			}
			value /= 1.05f;
			pixels[(y * PLASMA_NOISE_SIZE + x) * 4] = 255;
			pixels[(y * PLASMA_NOISE_SIZE + x) * 4 + 1] = 255;
			pixels[(y * PLASMA_NOISE_SIZE + x) * 4 + 2] = 255;
			pixels[(y * PLASMA_NOISE_SIZE + x) * 4 + 3] = (unsigned char)(value < 0.0f ? 0 : value > 1.0f ? 255 :
				value * 255.0f);
		}
	}
	free(overlay.plasma_pixels);
	overlay.plasma_pixels = pixels;
	overlay.plasma_width = overlay.plasma_height = PLASMA_NOISE_SIZE;
	overlay.plasma_serial = -1;
}

void ui_overlay_plasma_source(int serial, const unsigned char *pixels, int width, int height)
{
	unsigned char *copy;

	if (!serial || serial == overlay.plasma_serial || !pixels || width <= 0 || height <= 0)
		return;
	copy = malloc((size_t)width * (size_t)height * 4);
	if (!copy)
		return;
	memcpy(copy, pixels, (size_t)width * (size_t)height * 4);
	free(overlay.plasma_pixels);
	overlay.plasma_pixels = copy;
	overlay.plasma_width = width;
	overlay.plasma_height = height;
	overlay.plasma_serial = serial;
}

int ui_overlay_plasma_from_texture(const void *hardware_format)
{
#ifdef HALO_CONSOLE_NO_GUIDE
	(void)hardware_format;
	return 0;
#else
	unsigned long width = 0, height = 0;
	unsigned char *pixels;

	if (!hardware_format)
		return 0;
	if (overlay.plasma_serial > 0)
		return 1;
	pixels = xgpu_texture_rgba((const DWORD *)hardware_format, &width, &height);
	if (!pixels)
		return 0;
	/* (serial 1: the game's own, never read again) */
	ui_overlay_plasma_source(1, pixels, (int)width, (int)height);
	free(pixels);
	platform_log("DELTA: the plasma is drawn from ui.map's (%lux%lu)", width, height);
	return 1;
#endif
}

/* (the game's compute_offset_coordinate: how far a map has scrolled, a
share of its size) */
static float plasma_scroll(unsigned int time, float per_second)
{
	return (float)fmod((double)per_second * 0.001 * (double)time, 1.0);
}

static void plasma_quad(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int time, int menus);

void ui_overlay_plasma(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int time)
{
	plasma_quad(x, y, width, height, radius, color, time, 0);
}

void ui_overlay_menu_plasma(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int time)
{
	plasma_quad(x, y, width, height, radius, color, time, 1);
}

void ui_overlay_menu_plasma_corners(float x, float y, float width, float height, const float radii[4],
	unsigned int color, unsigned int time)
{
	int first = overlay.quad_count, corner;

	if (radii[0] == radii[1] && radii[0] == radii[2] && radii[0] == radii[3])
	{
		plasma_quad(x, y, width, height, radii[0], color, time, 1);
		return;
	}
	/* (a quarter of it to each corner, each measured from the whole
	rectangle: the shader rounds a quad's nearest corner only) */
	for (corner = 0; corner < 4; corner++)
	{
		float half_width = width * 0.5f, half_height = height * 0.5f;
		float left = x + (corner & 1 ? half_width : 0.0f), top = y + (corner & 2 ? half_height : 0.0f);
		struct quad *quad;

		plasma_quad(left, top, half_width, half_height, radii[corner], color, time, 1);
		if (overlay.quad_count != first + corner + 1)
			return;
		quad = &overlay.quads[overlay.quad_count - 1];
		quad->box_x = x;
		quad->box_y = y;
		quad->box_width = width;
		quad->box_height = height;
	}
}

/* a plasma quad's place in window pixels, and its corners' rectangle's
(the quad's own, or the larger one it is a part of): local_* where the
quad's edges are from that rectangle's middle */
static void plasma_place(const struct quad *quad, float scale, float origin_x, float origin_y, float *left,
	float *top, float *right, float *bottom, float local[4], float *half_width, float *half_height)
{
	float box_x = quad->box_width > 0.0f ? quad->box_x : quad->x;
	float box_y = quad->box_width > 0.0f ? quad->box_y : quad->y;
	float box_width = quad->box_width > 0.0f ? quad->box_width : quad->width;
	float box_height = quad->box_width > 0.0f ? quad->box_height : quad->height;
	float middle_x = origin_x + (box_x + box_width * 0.5f) * scale;
	float middle_y = origin_y + (box_y + box_height * 0.5f) * scale;

	*left = origin_x + quad->x * scale;
	*top = origin_y + quad->y * scale;
	*right = *left + quad->width * scale;
	*bottom = *top + quad->height * scale;
	*half_width = box_width * scale * 0.5f;
	*half_height = box_height * scale * 0.5f;
	local[0] = *left - middle_x;
	local[1] = *top - middle_y;
	local[2] = *right - middle_x;
	local[3] = *bottom - middle_y;
}

static void plasma_quad(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int time, int menus)
{
	/* the menus' two maps: one 311 pixels of the screen a repeat, the other
	201, each scrolled at its own pace (ui_widget.c) */
	const float first = 311.0f, second = 201.0f;
	float first_x = plasma_scroll(time, 0.03215434f), first_y = plasma_scroll(time, 0.026795285f);
	float second_x = -plasma_scroll(time, 0.035536603f), second_y = -plasma_scroll(time, 0.031094525f);
	struct quad *quad;

	if (!overlay.plasma_pixels)
		plasma_noise();
	quad = new_quad();
	if (!quad)
		return;
	quad->x = x;
	quad->y = y;
	quad->width = width;
	quad->height = height;
	quad->radius = PLASMA_MARK;
	/* (the menus' look: its radius negative, for the shader) */
	quad->thickness = menus ? -(radius > 0.5f ? radius : 0.5f) : radius;
	quad->top = quad->bottom = color;
	/* (the first map's place, anchored to the screen as the menus' is; the
	second's from it, by the shader) */
	quad->u0 = x / first + first_x;
	quad->v0 = y / first + first_y;
	quad->u1 = (x + width) / first + first_x;
	quad->v1 = (y + height) / first + first_y;
	overlay.plasma_shift[0] = second_x - first_x * first / second;
	overlay.plasma_shift[1] = second_y - first_y * first / second;
	overlay.plasma_shift[2] = first / second;
	overlay.plasma_shift[3] = 0.0f;
	/* (no theme set: Halo Blue's) */
	if (overlay.plasma_shift[7] == 0.0f)
		ui_overlay_plasma_thread(0x3373FFFF);
	overlay.plasma_drawn = 1;
}

int ui_overlay_cellwall(float x, float y, float width, float height, const float motion[4], unsigned int side,
	unsigned int front, unsigned int fill)
{
#if defined(HALO_CONSOLE_GLES2) || defined(HALO_CONSOLE_OVERLAY_DRAW)
	/* (ES 2 has no fwidth for its lines, nor a console's own renderer this
	shader: the caller's plain backdrop) */
	(void)x; (void)y; (void)width; (void)height; (void)motion; (void)side; (void)front; (void)fill;
	return 0;
#else
	/* the site's camera: 74.5 degrees from top to bottom of the picture
	(the layout's 480 lines), centered on it */
	const float half_view = 0.76178f;
	struct quad *quad;
	int index;

	if (overlay.failed || height <= 0.0f || width <= 0.0f)
		return 0;
	quad = new_quad();
	if (!quad)
		return 0;
	quad->x = x;
	quad->y = y;
	quad->width = width;
	quad->height = height;
	quad->radius = CELLWALL_MARK;
	quad->top = quad->bottom = fill;
	quad->u0 = (x - LAYOUT_WIDTH * 0.5f) / (LAYOUT_HEIGHT * 0.5f) * half_view;
	quad->u1 = (x + width - LAYOUT_WIDTH * 0.5f) / (LAYOUT_HEIGHT * 0.5f) * half_view;
	quad->v0 = (LAYOUT_HEIGHT * 0.5f - y) / (LAYOUT_HEIGHT * 0.5f) * half_view;
	quad->v1 = (LAYOUT_HEIGHT * 0.5f - (y + height)) / (LAYOUT_HEIGHT * 0.5f) * half_view;
	for (index = 0; index < 4; index++)
		overlay.cellwall[index] = motion[index];
	for (index = 0; index < 3; index++)
	{
		overlay.cellwall[4 + index] = (float)((side >> (24 - 8 * index)) & 0xFF) / 255.0f;
		overlay.cellwall[8 + index] = (float)((front >> (24 - 8 * index)) & 0xFF) / 255.0f;
	}
	overlay.cellwall[7] = overlay.cellwall[11] = 1.0f;
	return 1;
#endif
}

void ui_overlay_plasma_thread(unsigned int color)
{
	overlay.plasma_shift[4] = (float)((color >> 24) & 0xFF) / 255.0f;
	overlay.plasma_shift[5] = (float)((color >> 16) & 0xFF) / 255.0f;
	overlay.plasma_shift[6] = (float)((color >> 8) & 0xFF) / 255.0f;
	overlay.plasma_shift[7] = 1.0f;
}

static int face_button(int button)
{
	return button >= UI_BUTTON_A && button <= UI_BUTTON_Y;
}

/* (a pill's or a key cap's label size, and its room around the label) */
static float pill_text_size(float size)
{
	return size * 0.52f;
}

static float pill_width(const char *label, float size)
{
	float width = measure(POSIX_UI_FONT_MENU, pill_text_size(size), label) + size * 0.6f;

	return width > size * 1.3f ? width : size * 1.3f;
}

/* the icon a button is drawn with for a style (input.button_style) and
look (BUTTON_LOOK_*: DKrumpp's gems or flat buttons, or the Duke's face
buttons as Dark Gems), its device's (style_scheme)
the one used last, or -1 for the device's own drawing (Kenney's, a pill, a
key cap) */
static int prompt_icon(int button, int style, int flat, int device)
{
	if (device == PROMPT_SCHEME_KEYBOARD)
		return -1;
#ifdef HALO_HD_BUTTONS
	/* (AUTO with an Xbox-like pad: snapchipper's, unless AUTO_XBOX_PAD_DUKE) */
	if (style == BUTTON_STYLE_AUTO && device == PROMPT_SCHEME_XBOX && AUTO_XBOX_PAD_DUKE)
		style = BUTTON_STYLE_DUKE;
	/* (the Duke's: his gems, the face buttons flat or Dark Gems if asked; the
	d-pad has none) */
	if (style == BUTTON_STYLE_DUKE)
	{
		if (flat == BUTTON_LOOK_FLAT && face_button(button))
			return HD_DUKE_FLAT + button;
		if (flat == BUTTON_LOOK_DARK_GEMS && face_button(button))
			return HD_DUKE_DARK + button;
		return button_icon(button) >= 0 ? HD_DUKE_GEM + button_icon(button) : -1;
	}
	/* (chester's 360 and Slim buttons, in every look: he drew one. The
	360's bumpers and triggers are snapchipper's LB, RB, LT and RT; the
	Slim's white and black buttons are his, its triggers the Duke's) */
	if (style == BUTTON_STYLE_XBOX_360 || style == BUTTON_STYLE_XBOX_SLIM)
	{
		int slim = style == BUTTON_STYLE_XBOX_SLIM;

		if (face_button(button))
			return HD_X360 + button;
		if (button == UI_BUTTON_START)
			return slim ? HD_SLIM_START : HD_X360_START;
		if (button == UI_BUTTON_BACK)
			return slim ? HD_SLIM_BACK : HD_X360_BACK;
		if (slim && button == UI_BUTTON_LEFT_SHOULDER)
			return HD_SLIM_WHITE;
		if (slim && button == UI_BUTTON_RIGHT_SHOULDER)
			return HD_SLIM_BLACK;
		if (slim && (button == UI_BUTTON_LEFT_TRIGGER || button == UI_BUTTON_RIGHT_TRIGGER))
			return HD_DUKE_GEM + button_icon(button);
		return button_icon(button);
	}
	/* (a PlayStation pad's and a Switch pad's face buttons, his; their other
	buttons stay Kenney's and the pills: he drew none) */
	if (device == PROMPT_SCHEME_PLAYSTATION && face_button(button))
		return (flat == BUTTON_LOOK_FLAT ? HD_PLAYSTATION_FLAT : HD_PLAYSTATION_GEM) + button;
	if (device == PROMPT_SCHEME_NINTENDO && face_button(button))
		return (flat == BUTTON_LOOK_FLAT ? HD_SWITCH_FLAT : HD_SWITCH_GEM) + button;
#else
	(void)style;
	(void)flat;
#endif
	/* (an Xbox-like pad's: snapchipper's) */
	if (device == PROMPT_SCHEME_XBOX && button_icon(button) >= 0)
		return button_icon(button);
	return -1;
}

/* how far a menu prompt's words come after a button drawn as icon: the
width it is drawn at, less a little for the Duke's buttons, whose words sit
right after them as on the Xbox's own pictures ("B=CANCEL"); the HUD's
(flat_override, ui_overlay_hud_button) keep their width */
static float icon_advance(int icon, float size, int style, int flat_override)
{
	float width = icon_width(icon, size);

	if (style == BUTTON_STYLE_DUKE && flat_override < 0)
		width -= size * 0.11f;
	return width;
}

static float button_width_look(int button, float size, int flat_override)
{
	int style, flat, device, icon;

	if (button < 0 || button >= NUMBER_OF_UI_BUTTONS)
		return 0.0f;
	button_settings(&style, &flat);
	if (flat_override >= 0)
		flat = flat_override;
	device = style_scheme(style);
	icon = prompt_icon(button, style, flat, device);
	if (icon >= 0)
		return icon_advance(icon, size, style, flat_override);
	/* (Kenney's shape, as wide as it draws: a PlayStation pad's face
	buttons, every button of the Steam and Wii U pads) */
	if (((device == PROMPT_SCHEME_PLAYSTATION && face_button(button)) || kenney_device(device)) &&
		kenney_glyph(device, button))
	{
		return kenney_width(device, button, size);
	}
	if (device != PROMPT_SCHEME_KEYBOARD && face_button(button))
		return size;
	return pill_width(pill_label(device, button), size);
}

/* ui_overlay_set_confirm_swap's: the menus' A and B drawn swapped */
static int confirm_swap;

void ui_overlay_set_confirm_swap(int swap)
{
	confirm_swap = swap != 0;
}

/* the button a prompt's A or B is pressed with (the pad's keys stay) */
static int confirm_button(int button)
{
	if (!confirm_swap || scheme() == PROMPT_SCHEME_KEYBOARD)
		return button;
	return button == UI_BUTTON_A ? UI_BUTTON_B : button == UI_BUTTON_B ? UI_BUTTON_A : button;
}

float ui_overlay_button_width(int button, float size)
{
	return button_width_look(confirm_button(button), size, -1);
}

/* (fade's, its red, green and blue times a tint's: 0xRRGGBB, 0xFFFFFF for
none) */
static unsigned int fade_tinted(unsigned int color, float share, unsigned int tint)
{
	unsigned int red = ((color >> 24) & 0xFF) * ((tint >> 16) & 0xFF) / 255;
	unsigned int green = ((color >> 16) & 0xFF) * ((tint >> 8) & 0xFF) / 255;
	unsigned int blue = ((color >> 8) & 0xFF) * (tint & 0xFF) / 255;

	return fade((red << 24) | (green << 16) | (blue << 8) | (color & 0xFF), share);
}

static float button_look(int button, float size, float x, float y, unsigned int color, int flat_override,
	unsigned int tint)
{
	int style, flat, device, icon;
	float share = (float)(color & 0xFF) / 255.0f;
	const char *label;

	if (button < 0 || button >= NUMBER_OF_UI_BUTTONS)
		return 0.0f;
	button_settings(&style, &flat);
	if (flat_override >= 0)
		flat = flat_override;
	device = style_scheme(style);
	label = pill_label(device, button);
	/* the buttons with icons: snapchipper's (an Xbox-like pad's), DKrumpp's
	(the Duke's, a PlayStation pad's and a Switch pad's face buttons) */
	icon = prompt_icon(button, style, flat, device);
	if (icon >= 0)
	{
		draw_icon(icon, size, x, y, fade_tinted(0xFFFFFFFF, share, tint));
		return icon_advance(icon, size, style, flat_override);
	}
	/* Kenney's glyphs: a PlayStation pad's face buttons, and every button
	of the Steam and Wii U pads */
	if (((device == PROMPT_SCHEME_PLAYSTATION && face_button(button)) || kenney_device(device)) &&
		kenney_glyph(device, button))
	{
		return draw_kenney(device, button, size, x, y, fade_tinted(0xFFFFFFFF, share, tint));
	}
	if (device != PROMPT_SCHEME_KEYBOARD && face_button(button))
	{
		float diameter = size * 0.96f, inset = (size - diameter) * 0.5f;
		float letter = size * 0.66f;
		int grey = device == PROMPT_SCHEME_NINTENDO || device == PROMPT_SCHEME_WIIU;
		unsigned int top = grey ? 0xD4D8E0FF : face_colors[button][0];
		unsigned int bottom = grey ? 0x50565FFF : face_colors[button][1];

		/* a glossy ball: its color from lit to deep, a dark rim, a sheen on
		its upper half, and its letter in white, leaning as the Xbox's */
		ui_overlay_rect(x + inset, y + inset + size * 0.05f, diameter, diameter, diameter * 0.5f,
			fade_tinted(0x00000060, share, tint));
		ui_overlay_gradient(x + inset, y + inset, diameter, diameter, diameter * 0.5f, fade_tinted(top, share, tint),
			fade_tinted(bottom, share, tint));
		ui_overlay_gradient(x + inset + diameter * 0.16f, y + inset + diameter * 0.06f, diameter * 0.68f, diameter * 0.42f,
			diameter * 0.21f, fade_tinted(0xFFFFFF70, share, tint), fade_tinted(0xFFFFFF08, share, tint));
		ui_overlay_outline(x + inset, y + inset, diameter, diameter, diameter * 0.5f, 0.75f,
			fade_tinted(0x00000070, share, tint));
		add_skewed_text(POSIX_UI_FONT_MENU, letter, x + size * 0.5f + 0.4f, y + (size - letter) * 0.5f + 0.9f,
			UI_ALIGN_CENTER, fade_tinted(0x00000080, share, tint), device == 1 ? 0.2f : 0.0f, label);
		add_skewed_text(POSIX_UI_FONT_MENU, letter, x + size * 0.5f, y + (size - letter) * 0.5f + 0.3f, UI_ALIGN_CENTER,
			fade_tinted(0xFFFFFFFF, share, tint), device == 1 ? 0.2f : 0.0f, label);
		return size;
	}
	{
		/* a pill (a pad's other buttons) or a key cap (the keyboard's): its
		label in the menus' face */
		float width = pill_width(label, size);
		float height = size * 0.78f, top_y = y + (size - height) * 0.5f;
		float label_size = pill_text_size(size);
		int key = device == 0;

		ui_overlay_rect(x, top_y + size * 0.06f, width, height, height * (key ? 0.22f : 0.45f),
			fade_tinted(0x00000070, share, tint));
		ui_overlay_gradient(x, top_y, width, height, height * (key ? 0.22f : 0.45f),
			fade_tinted(key ? 0xF2F5FAFF : 0x5A606BFF, share, tint),
			fade_tinted(key ? 0xA9B3C2FF : 0x16191FFF, share, tint));
		ui_overlay_outline(x, top_y, width, height, height * (key ? 0.22f : 0.45f), 0.75f,
			fade_tinted(key ? 0x5F6B7DFF : 0x9AA3B0A0, share, tint));
		add_text(POSIX_UI_FONT_MENU, label_size, x + width * 0.5f, top_y + (height - label_size) * 0.5f + 0.2f,
			UI_ALIGN_CENTER, fade_tinted(key ? 0x1A2230FF : 0xFFFFFFFF, share, tint), label);
		return width;
	}
}

float ui_overlay_button(int button, float size, float x, float y, unsigned int color)
{
	return button_look(confirm_button(button), size, x, y, color, -1, 0xFFFFFF);
}

/* the prompts' button sizes (ui_overlay.h): the bars' 18 and the questions'
14, or while the prompts are the Duke's buttons, which stand for the Xbox's
own pictures, those pictures' sizes (on a 1080-line screen the Duke's art
then fills the 51 and 39 pixels the Xbox's buttons fill); the keyboard's
key caps keep the bars' sizes */
float ui_overlay_prompt_button_size(int small)
{
#ifdef HALO_HD_BUTTONS
	int style, flat;

	button_settings(&style, &flat);
	if (style == BUTTON_STYLE_DUKE && style_scheme(style) != PROMPT_SCHEME_KEYBOARD)
		return small ? 19.5f : 25.4f;
#endif
	return small ? 14.0f : 18.0f;
}

float ui_overlay_hud_button_width(int button, float size)
{
	return button_width_look(button, size, 1);
}

float ui_overlay_hud_button(int button, float size, float x, float y, unsigned int color)
{
	return button_look(button, size, x, y, color, 1, color >> 8);
}

int ui_overlay_keyboard(void)
{
	return scheme() == 0;
}

int ui_overlay_prompt_scheme(void)
{
	int style, flat;

	button_settings(&style, &flat);
	return style_scheme(style);
}

float ui_overlay_key_width(const char *label, float size)
{
	return pill_width(label ? label : "", size);
}

float ui_overlay_key(const char *label, float size, float x, float y, unsigned int color)
{
	float share = (float)(color & 0xFF) / 255.0f;
	float width = pill_width(label ? label : "", size);
	float height = size * 0.78f, top_y = y + (size - height) * 0.5f;
	float label_size = pill_text_size(size);

	ui_overlay_rect(x, top_y + size * 0.06f, width, height, height * 0.22f, fade(0x00000070, share));
	ui_overlay_gradient(x, top_y, width, height, height * 0.22f, fade(0xF2F5FAFF, share), fade(0xA9B3C2FF, share));
	ui_overlay_outline(x, top_y, width, height, height * 0.22f, 0.75f, fade(0x5F6B7DFF, share));
	add_text(POSIX_UI_FONT_MENU, label_size, x + width * 0.5f, top_y + (height - label_size) * 0.5f + 0.2f,
		UI_ALIGN_CENTER, fade(0x1A2230FF, share), label ? label : "");
	return width;
}

/* ---------- the platforms' logos */

/* (platform_icons.ttf: one logo per platform of delta.h's registry, at
U+E100 plus the platform's number; a platform without a logo in the font,
and unknown, draw nothing) */
#define PLATFORM_GLYPH_BASE 0xE100

int ui_overlay_platform(int platform, float size, float x, float y, unsigned int color, int shadow)
{
	char text[4];
	unsigned int glyph = PLATFORM_GLYPH_BASE + (unsigned int)platform;

	if (platform <= 0 || platform >= NUMBER_OF_DELTA_PLATFORMS || !posix_ui_font_has(POSIX_UI_FONT_PLATFORMS, glyph))
		return 0;
	utf8(glyph, text);
	if (shadow)
		add_text(POSIX_UI_FONT_PLATFORMS, size, x + 0.8f, y + 1.0f, UI_ALIGN_CENTER,
			fade(0x000000FF, (float)(color & 0xFF) / 255.0f * 0.7f), text);
	add_text(POSIX_UI_FONT_PLATFORMS, size, x, y, UI_ALIGN_CENTER, color, text);
	return 1;
}

/* ---------- GL */

static const char vertex_source[] =
	"in vec2 position;\n"
	"in vec2 texture_coordinate;\n"
	"in vec4 shape;\n"
	"in vec2 edge;\n"
	"in vec4 color;\n"
	"uniform vec2 scale;\n"
#ifdef HALO_CONSOLE_GLES2
	"uniform float y_flip;\n"
#endif
	"out vec2 v_texture_coordinate;\n"
	"out vec4 v_shape;\n"
	"out vec2 v_edge;\n"
	"out vec4 v_color;\n"
	"void main()\n"
	"{\n"
	"\tv_texture_coordinate = texture_coordinate;\n"
	"\tv_shape = shape;\n"
	"\tv_edge = edge;\n"
	"\tv_color = color;\n"
	"\tgl_Position = vec4(position * scale - vec2(1.0, -1.0), 0.0, 1.0);\n"
#ifdef HALO_CONSOLE_GLES2
	"\tgl_Position.y *= y_flip;\n"
#endif
	"}\n";

static const char fragment_source[] =
	"in vec2 v_texture_coordinate;\n"
	"in vec4 v_shape;\n"
	"in vec2 v_edge;\n"
	"in vec4 v_color;\n"
	"uniform sampler2D atlas;\n"
#ifdef HALO_CONSOLE_GLES2
	"uniform sampler2D icons;\n"
	"uniform float icon_count;\n"
#else
	"uniform sampler2DArray icons;\n"
#endif
	"uniform sampler2D picture;\n"
	"uniform sampler2D plasma;\n"
	"uniform sampler2D medals;\n"
	"uniform vec4 plasma_shift;\n"
	"uniform vec4 plasma_thread;\n"
	"uniform vec4 cutouts[4];\n"
	"uniform float window_height;\n"
#ifdef HALO_CONSOLE_GLES2
	"uniform float y_flip;\n"
#else
	"uniform vec4 cellwall_parameters[3];\n"
	UI_OVERLAY_CELLWALL_GLSL
#endif
	/* (display.hdr: the window's encoding, xgpu_tone_map.h: x 2 for a
	floating-point window's linear light, y its paper white in its units, z
	the UI's white over it, w the peak; else the color as it is) */
	"uniform vec4 output_encoding;\n"
	"out vec4 fragment;\n"
	"vec4 overlay_color()\n"
	"{\n"
	"\tfloat alpha;\n"
	/* (the game's own pictures show through: x0, y0, x1, y1 in window pixels
	from the top) */
#ifdef HALO_CONSOLE_GLES2
	"\tvec2 p = vec2(gl_FragCoord.x, y_flip < 0.0 ? gl_FragCoord.y : window_height - gl_FragCoord.y);\n"
#else
	"\tvec2 p = vec2(gl_FragCoord.x, window_height - gl_FragCoord.y);\n"
#endif
	"\tfor (int i = 0; i < 4; i++)\n"
	"\t\tif (p.x >= cutouts[i].x && p.y >= cutouts[i].y && p.x < cutouts[i].z && p.y < cutouts[i].w)\n"
	"\t\t\tdiscard;\n"
#ifndef HALO_CONSOLE_GLES2
	/* the cellwall (its ray in the texture coordinates) */
	"\tif (v_edge.x < -5.5)\n"
	"\t{\n"
	"\t\treturn cellwall(v_texture_coordinate, cellwall_parameters[0], cellwall_parameters[1],\n"
	"\t\t\tcellwall_parameters[2], v_color);\n"
	"\t}\n"
#endif
	/* a medal (premultiplied, as an icon) */
	"\tif (v_edge.x < -4.5)\n"
	"\t{\n"
	"\t\tvec4 texel = texture(medals, v_texture_coordinate);\n"
	"\t\treturn vec4(texel.rgb / max(texel.a, 0.001), texel.a) * v_color;\n"
	"\t}\n"
	/* the plasma: the noise map twice, at the menus' two scales, its bright
	threads where the two meet, in a rounded rectangle (edge.y its corners'
	radius) */
	"\tif (v_edge.x < -3.5)\n"
	"\t{\n"
	"\t\tfloat r = abs(v_edge.y);\n"
	"\t\tvec2 q = abs(v_shape.xy) - v_shape.zw + vec2(r);\n"
	"\t\tfloat d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;\n"
	"\t\tvec4 t0 = texture(plasma, v_texture_coordinate);\n"
	"\t\tvec4 t1 = texture(plasma, v_texture_coordinate * plasma_shift.z + plasma_shift.xy);\n"
	"\t\tfloat a0 = t0.a * dot(t0.rgb, vec3(0.3333));\n"
	"\t\tfloat a1 = t1.a * dot(t1.rgb, vec3(0.3333));\n"
	UI_OVERLAY_MENU_PLASMA_GLSL("v_edge", "v_color")
	"\t\tfloat thread = pow(clamp(1.0 - abs(a0 - a1) * 3.0, 0.0, 1.0), 8.0);\n"
	"\t\tvec3 color = v_color.rgb * (0.8 + 0.6 * a0 * a1) + plasma_thread.rgb * thread * 0.18;\n"
	"\t\treturn vec4(color, v_color.a * clamp(0.5 - d, 0.0, 1.0) * (0.92 + 0.08 * thread));\n"
	"\t}\n"
	/* the picture */
	"\tif (v_edge.x < -2.5)\n"
	"\t{\n"
	"\t\treturn texture(picture, v_texture_coordinate) * v_color;\n"
	"\t}\n"
	/* an icon (premultiplied: its color undone after filtering) */
	"\tif (v_edge.x < -1.5)\n"
	"\t{\n"
#ifdef HALO_CONSOLE_GLES2
	"\t\tvec4 texel = texture(icons, vec2(v_texture_coordinate.x, (v_texture_coordinate.y + v_shape.x) / icon_count));\n"
#else
	"\t\tvec4 texel = texture(icons, vec3(v_texture_coordinate, v_shape.x));\n"
#endif
	"\t\treturn vec4(texel.rgb / max(texel.a, 0.001), texel.a) * v_color;\n"
	"\t}\n"
	"\tif (v_texture_coordinate.x >= 0.0)\n"
	"\t\talpha = texture(atlas, v_texture_coordinate).r;\n"
	"\telse\n"
	"\t{\n"
	/* the rounded rectangle's distance: shape.xy the point from its middle,
	shape.zw its half size, edge.x the corners' radius, edge.y the outline's
	thickness (0: filled) */
	"\t\tvec2 q = abs(v_shape.xy) - v_shape.zw + vec2(v_edge.x);\n"
	"\t\tfloat d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - v_edge.x;\n"
	"\t\talpha = clamp(0.5 - d, 0.0, 1.0);\n"
	"\t\tif (v_edge.y > 0.0)\n"
	"\t\t\talpha *= clamp(d + v_edge.y + 0.5, 0.0, 1.0);\n"
	"\t}\n"
	"\treturn vec4(v_color.rgb, v_color.a * alpha);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"\tvec4 color = overlay_color();\n"
	"\tif (output_encoding.x > 1.5)\n"
	"\t\tcolor.rgb = min(pow(max(color.rgb, vec3(0.0)), vec3(2.2)) * output_encoding.z, vec3(output_encoding.w)) * output_encoding.y;\n"
	"\tfragment = color;\n"
	"}\n";

static GLuint compile(GLenum type, const char *body)
{
	char source[16384];
	GLuint shader = glCreateShader(type);
	const char *pointer = source;
	GLint status = 0;

#ifdef HALO_GL_ES
	snprintf(source, sizeof(source), "#version %s\nprecision highp float;\nprecision highp sampler2DArray;\n%s",
		xgpu_capabilities.shading_language, body);
#else
	snprintf(source, sizeof(source), "%s%s", XGPU_GL_VERSION_LINE, body);
#endif
	glShaderSource(shader, 1, &pointer, NULL);
	glCompileShader(shader);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
	if (!status)
	{
		char log[2048];

		glGetShaderInfoLog(shader, sizeof(log), NULL, log);
		platform_log("overlay: cannot compile a shader: %s", log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

static int set_up(void)
{
	GLuint vertex_shader, fragment_shader;
	GLint status = 0;
	static const unsigned char zero = 0;
	static const unsigned char zero_texel[4] = { 0, 0, 0, 0 };

	if (overlay.ready || overlay.failed)
		return overlay.ready;
#ifdef HALO_VULKAN
	if (xgpu_vulkan)
	{
		/* (not drawn under the Vulkan backend yet: d3d8_vk.inl) */
		static BOOL said;

		if (!said)
		{
			said = TRUE;
			platform_log("overlay: not drawn with the Vulkan renderer yet");
		}
		overlay.failed = TRUE;
		return FALSE;
	}
#endif
#ifdef OVERLAY_TEXELS
	if (overlay_texels_backend())
	{
		int size = ui_prompt_icon_size, icon, texel;

		(void)vertex_shader;
		(void)fragment_shader;
		(void)status;
		(void)zero;
		(void)zero_texel;
		overlay.atlas_texels = calloc(ATLAS_SIZE, ATLAS_SIZE);
		overlay.icon_texels = malloc((size_t)size * size * 4 * NUMBER_OF_ICONS);
		if (!overlay.atlas_texels || !overlay.icon_texels)
		{
			overlay.failed = 1;
			return 0;
		}
		for (icon = 0; icon < NUMBER_OF_ICONS; icon++)
		{
			const unsigned char *from = (const unsigned char *)ui_prompt_icons[icon];
			unsigned char *to = overlay.icon_texels + (size_t)icon * size * size * 4;

			for (texel = 0; texel < size * size; texel++)
			{
				unsigned int alpha = from[texel * 4 + 3];

				to[texel * 4] = (unsigned char)(from[texel * 4] * alpha / 255);
				to[texel * 4 + 1] = (unsigned char)(from[texel * 4 + 1] * alpha / 255);
				to[texel * 4 + 2] = (unsigned char)(from[texel * 4 + 2] * alpha / 255);
				to[texel * 4 + 3] = (unsigned char)alpha;
			}
		}
		overlay.dirty_top = 0;
		overlay.dirty_bottom = ATLAS_SIZE;
		overlay.shelf_x = overlay.shelf_y = 2;
		overlay.ready = 1;
		return 1;
	}
#endif
	vertex_shader = compile(GL_VERTEX_SHADER, vertex_source);
	fragment_shader = compile(GL_FRAGMENT_SHADER, fragment_source);
	if (!vertex_shader || !fragment_shader)
	{
		overlay.failed = 1;
		return 0;
	}
	overlay.program = glCreateProgram();
	glAttachShader(overlay.program, vertex_shader);
	glAttachShader(overlay.program, fragment_shader);
	glBindAttribLocation(overlay.program, 0, "position");
	glBindAttribLocation(overlay.program, 1, "texture_coordinate");
	glBindAttribLocation(overlay.program, 2, "shape");
	glBindAttribLocation(overlay.program, 3, "edge");
	glBindAttribLocation(overlay.program, 4, "color");
	glLinkProgram(overlay.program);
	glDeleteShader(vertex_shader);
	glDeleteShader(fragment_shader);
	glGetProgramiv(overlay.program, GL_LINK_STATUS, &status);
	if (!status)
	{
		platform_log("overlay: cannot link its program");
		overlay.failed = 1;
		return 0;
	}
	overlay.scale_location = glGetUniformLocation(overlay.program, "scale");
	overlay.atlas_location = glGetUniformLocation(overlay.program, "atlas");
	overlay.icons_location = glGetUniformLocation(overlay.program, "icons");
#ifdef HALO_CONSOLE_GLES2
	overlay.icon_count_location = glGetUniformLocation(overlay.program, "icon_count");
	overlay.y_flip_location = glGetUniformLocation(overlay.program, "y_flip");
#endif
	overlay.picture_location = glGetUniformLocation(overlay.program, "picture");
	overlay.plasma_location = glGetUniformLocation(overlay.program, "plasma");
	overlay.medals_location = glGetUniformLocation(overlay.program, "medals");
	overlay.plasma_shift_location = glGetUniformLocation(overlay.program, "plasma_shift");
	overlay.plasma_thread_location = glGetUniformLocation(overlay.program, "plasma_thread");
	overlay.cellwall_location = glGetUniformLocation(overlay.program, "cellwall_parameters");
	overlay.cutouts_location = glGetUniformLocation(overlay.program, "cutouts");
	overlay.output_location = glGetUniformLocation(overlay.program, "output_encoding");
	overlay.window_height_location = glGetUniformLocation(overlay.program, "window_height");

	{
	GLint saved_vertex_array = 0, saved_array_buffer = 0, saved_texture = 0;

	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &saved_vertex_array);
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &saved_array_buffer);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_texture);
	glGenVertexArrays(1, &overlay.vertex_array);
	glGenBuffers(1, &overlay.vertex_buffer);
	glBindVertexArray(overlay.vertex_array);
	glBindBuffer(GL_ARRAY_BUFFER, overlay.vertex_buffer);
	glBufferData(GL_ARRAY_BUFFER, sizeof(overlay.vertices), NULL, GL_STREAM_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(struct vertex), (const void *)offsetof(struct vertex, x));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(struct vertex), (const void *)offsetof(struct vertex, u));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(struct vertex), (const void *)offsetof(struct vertex, local_x));
	glEnableVertexAttribArray(3);
	glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(struct vertex), (const void *)offsetof(struct vertex, radius));
	glEnableVertexAttribArray(4);
	glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(struct vertex), (const void *)offsetof(struct vertex, color));
	glBindVertexArray(0);

	glGenTextures(1, &overlay.atlas);
	glBindTexture(GL_TEXTURE_2D, overlay.atlas);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_SIZE, ATLAS_SIZE, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	/* (an empty texel for space: glyphs keep away from 0, 0) */
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RED, GL_UNSIGNED_BYTE, &zero);
	/* the icons, a layer each, premultiplied (so that their smaller levels
	keep no dark fringe), with smaller levels for small prompts */
	{
		GLint saved_array = 0;
		int size = ui_prompt_icon_size, icon, texel;
		unsigned char *pixels = malloc((size_t)size * size * 4 * NUMBER_OF_ICONS);

		glGetIntegerv(ICONS_BINDING, &saved_array);
		glGenTextures(1, &overlay.icons);
		glBindTexture(ICONS_TARGET, overlay.icons);
		if (pixels)
		{
			for (icon = 0; icon < NUMBER_OF_ICONS; icon++)
			{
				const unsigned char *from = (const unsigned char *)ui_prompt_icons[icon];
				unsigned char *to = pixels + (size_t)icon * size * size * 4;

				for (texel = 0; texel < size * size; texel++)
				{
					unsigned int alpha = from[texel * 4 + 3];

					to[texel * 4] = (unsigned char)(from[texel * 4] * alpha / 255);
					to[texel * 4 + 1] = (unsigned char)(from[texel * 4 + 1] * alpha / 255);
					to[texel * 4 + 2] = (unsigned char)(from[texel * 4 + 2] * alpha / 255);
					to[texel * 4 + 3] = (unsigned char)alpha;
				}
			}
		}
#ifdef HALO_CONSOLE_GLES2
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size * NUMBER_OF_ICONS, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		free(pixels);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
#else
		glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, size, size, NUMBER_OF_ICONS, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		free(pixels);
		glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
		glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
#endif
		glTexParameteri(ICONS_TARGET, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(ICONS_TARGET, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(ICONS_TARGET, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(ICONS_TARGET, (GLuint)saved_array);
	}
	/* the picture's texture (filled when a picture is given) */
	glGenTextures(1, &overlay.picture);
	glBindTexture(GL_TEXTURE_2D, overlay.picture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &zero_texel);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	/* the plasma's (filled when a plasma is first drawn), tiling */
	glGenTextures(1, &overlay.plasma);
	glBindTexture(GL_TEXTURE_2D, overlay.plasma);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &zero_texel);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	overlay.plasma_uploaded = 0;
	/* the medals' (filled when a medal is first drawn) */
	glGenTextures(1, &overlay.medals);
	glBindTexture(GL_TEXTURE_2D, overlay.medals);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &zero_texel);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindVertexArray((GLuint)saved_vertex_array);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)saved_array_buffer);
	glBindTexture(GL_TEXTURE_2D, (GLuint)saved_texture);
	}
	overlay.shelf_x = overlay.shelf_y = 2;
	overlay.ready = 1;
	return 1;
}

/* a glyph at a pixel size, packed into the atlas the first time (NULL: the
atlas is full; it starts over at the next frame) */
static struct glyph *glyph_pack(int font, int pixel_size, unsigned int codepoint, float scale_x, float scale_y,
	int shift, int *atlas_full);

static struct glyph *glyph(int font, int pixel_size, unsigned int codepoint, int *atlas_full)
{
	return glyph_pack(font, pixel_size, codepoint, 0.0f, 0.0f, 0, atlas_full);
}

/* a glyph at a pixel size, or (scale_y not 0) at scale_x and scale_y pixels a
font unit with its pen shifted (shift: quarters of a pixel, across times 4
plus down), packed into the atlas the first time */
static struct glyph *glyph_pack(int font, int pixel_size, unsigned int codepoint, float scale_x, float scale_y,
	int shift, int *atlas_full)
{
	struct glyph *entry;
	unsigned char *bitmap;
	int index, width, height, x_offset, y_offset;

	unsigned int slot = (codepoint * 2654435761u ^ (unsigned int)pixel_size * 40503u ^ (unsigned int)font * 9973u) &
		(GLYPH_SLOTS - 1);

	/* (each string's glyphs looked up every frame: by the index, not a walk
	of every glyph packed) */
	while ((index = overlay.glyph_slots[slot]) != 0)
	{
		entry = &overlay.glyphs[index - 1];
		if (entry->codepoint == codepoint && entry->pixel_size == pixel_size && entry->font == font &&
			entry->scale_y == scale_y && entry->scale_x == scale_x && entry->shift == shift)
		{
			return entry;
		}
		slot = (slot + 1) & (GLYPH_SLOTS - 1);
	}
	if (overlay.glyph_count >= MAXIMUM_GLYPHS)
	{
		*atlas_full = 1;
		return NULL;
	}
	if (scale_y > 0.0f)
		bitmap = posix_ui_font_glyph_scaled(font, scale_x, scale_y, (float)(shift / 4) * 0.25f,
			(float)(shift % 4) * 0.25f, codepoint, &width, &height, &x_offset, &y_offset);
	else
		bitmap = posix_ui_font_glyph(font, (float)pixel_size, codepoint, &width, &height, &x_offset, &y_offset);
	if (width > 0 && height > 0)
	{
		if (overlay.shelf_x + width + 2 > ATLAS_SIZE)
		{
			overlay.shelf_x = 2;
			overlay.shelf_y += overlay.shelf_height + 2;
			overlay.shelf_height = 0;
		}
		if (overlay.shelf_y + height + 2 > ATLAS_SIZE)
		{
			posix_ui_font_free(bitmap);
			*atlas_full = 1;
			return NULL;
		}
	}
	entry = &overlay.glyphs[overlay.glyph_count++];
	overlay.glyph_slots[slot] = (unsigned short)overlay.glyph_count;
	entry->font = font;
	entry->pixel_size = pixel_size;
	entry->codepoint = codepoint;
	entry->scale_x = scale_x;
	entry->scale_y = scale_y;
	entry->shift = shift;
	entry->width = (short)width;
	entry->height = (short)height;
	entry->x_offset = (short)x_offset;
	entry->y_offset = (short)y_offset;
	entry->advance = scale_y > 0.0f ? posix_ui_font_advance_units(font, codepoint) * scale_x :
		posix_ui_font_advance(font, (float)pixel_size, codepoint, 0);
	entry->atlas_x = (short)overlay.shelf_x;
	entry->atlas_y = (short)overlay.shelf_y;
	if (bitmap && width > 0 && height > 0)
	{
		/* the glyph with a clear texel all around: a quad at a fraction of a
		pixel filters in the texels beside its glyph, which hold whatever was
		there before (a glyph from before the atlas started over, or a new
		texture's undefined texels), drawn as lines at the glyph's sides */
		int bordered_width = width + 2, bordered_height = height + 2, row;
		unsigned char *bordered = calloc((size_t)bordered_width * (size_t)bordered_height, 1);

		if (bordered)
		{
			for (row = 0; row < height; row++)
				memcpy(bordered + (row + 1) * bordered_width + 1, bitmap + row * width, (size_t)width);
#ifdef OVERLAY_TEXELS
			if (overlay_texels_backend())
			{
				for (row = 0; row < bordered_height; row++)
					memcpy(overlay.atlas_texels + (overlay.shelf_y - 1 + row) * ATLAS_SIZE + overlay.shelf_x - 1,
						bordered + row * bordered_width, (size_t)bordered_width);
				if (overlay.shelf_y - 1 < overlay.dirty_top)
					overlay.dirty_top = overlay.shelf_y - 1;
				if (overlay.shelf_y + height + 1 > overlay.dirty_bottom)
					overlay.dirty_bottom = overlay.shelf_y + height + 1;
			}
			else
#endif
			{
				glBindTexture(GL_TEXTURE_2D, overlay.atlas);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
				glTexSubImage2D(GL_TEXTURE_2D, 0, overlay.shelf_x - 1, overlay.shelf_y - 1, bordered_width,
					bordered_height, GL_RED, GL_UNSIGNED_BYTE, bordered);
			}
			free(bordered);
		}
		overlay.shelf_x += width + 2;
		if (height > overlay.shelf_height)
			overlay.shelf_height = height;
	}
	if (bitmap)
		posix_ui_font_free(bitmap);
	return entry;
}

static void forget_glyphs(void)
{
	overlay.glyph_count = 0;
	memset(overlay.glyph_slots, 0, sizeof(overlay.glyph_slots));
	overlay.shelf_x = overlay.shelf_y = 2;
	overlay.shelf_height = 0;
}

/* a text's glyphs as quads, in window pixels (scale: window pixels a layout
pixel) */
/* a tag glyph's quad (ui_overlay_tag_glyph), as text_hires.c places the
high-res text's: the font's glyph centred in the font tag's cell, on its
baseline, at its sub-pixel place */
static void lay_out_tag_glyph(int index, float scale, float origin_x, float origin_y, int *atlas_full)
{
	const char *cursor = overlay.text + overlay.texts[index].offset;
	unsigned int codepoint = next_codepoint(&cursor);
	int font = overlay.texts[index].font;
	float scale_y = overlay.texts[index].unit_scale * scale;
	float scale_x = scale_y * overlay.texts[index].unit_width;
	float advance = posix_ui_font_advance_units(font, codepoint) * scale_x;
	float left = origin_x + (overlay.texts[index].x + overlay.texts[index].cell_width * 0.5f) * scale - advance * 0.5f;
	float baseline = origin_y + overlay.texts[index].y * scale;
	float pixel_x = floorf(left), pixel_y = floorf(baseline);
	/* (to a quarter of a pixel across and a half down: at most eight of a
	glyph for each size) */
	int quarter_x = (int)floorf((left - pixel_x) * 4.0f + 0.5f);
	int quarter_y = 2 * (int)floorf((baseline - pixel_y) * 2.0f + 0.5f);
	struct glyph *entry;
	struct quad *quad;

	if (!codepoint || scale_y <= 0.0f)
		return;
	if (quarter_x > 3)
		pixel_x += 1.0f, quarter_x = 0;
	if (quarter_y > 3)
		pixel_y += 1.0f, quarter_y = 0;
	entry = glyph_pack(font, 0, codepoint, scale_x, scale_y, quarter_x * 4 + quarter_y, atlas_full);
	if (!entry || entry->width <= 0 || (quad = new_quad()) == NULL)
		return;
	quad->x = pixel_x + entry->x_offset;
	quad->y = pixel_y + entry->y_offset;
	quad->width = entry->width;
	quad->height = entry->height;
	quad->top = quad->bottom = overlay.texts[index].color;
	quad->u0 = (float)entry->atlas_x / ATLAS_SIZE;
	quad->v0 = (float)entry->atlas_y / ATLAS_SIZE;
	quad->u1 = (float)(entry->atlas_x + entry->width) / ATLAS_SIZE;
	quad->v1 = (float)(entry->atlas_y + entry->height) / ATLAS_SIZE;
	quad->radius = -1.0f; /* (in window pixels) */
	quad->thickness = 0.0f;
	quad->layer = overlay.texts[index].layer;
}

static void lay_out_plain_text(int index, float scale, float origin_x, float origin_y, int *atlas_full)
{
	const char *text = overlay.text + overlay.texts[index].offset;
	const char *cursor = text;
	int font = overlay.texts[index].font;
	int pixel_size = (int)floorf(overlay.texts[index].size * scale + 0.5f);
	float ascent, descent, pen_x, pen_y, width;
	unsigned int codepoint, previous = 0;

	if (pixel_size < 4 || !posix_ui_font_metrics(font, (float)pixel_size, &ascent, &descent))
		return;
	int previous_font = -1;

	width = measure(font, (float)pixel_size, text);
	pen_x = origin_x + overlay.texts[index].x * scale;
	if (overlay.texts[index].align == UI_ALIGN_CENTER)
		pen_x -= width * 0.5f;
	else if (overlay.texts[index].align == UI_ALIGN_RIGHT)
		pen_x -= width;
	/* (y the line's top: the baseline an ascent below, centred in the size) */
	pen_y = origin_y + overlay.texts[index].y * scale + ((float)pixel_size - (ascent + descent)) * 0.5f + ascent;
	pen_x = floorf(pen_x + 0.5f);
	pen_y = floorf(pen_y + 0.5f);
	while ((codepoint = next_codepoint(&cursor)) != 0)
	{
		struct glyph *entry;
		struct quad *quad;
		int face = glyph_font(font, codepoint);

		if (glyph_missing(face, codepoint))
			continue;
		if (previous && face == previous_font)
			pen_x += posix_ui_font_advance(face, (float)pixel_size, codepoint, previous) -
				posix_ui_font_advance(face, (float)pixel_size, codepoint, 0);
		entry = glyph(face, pixel_size, codepoint, atlas_full);
		if (!entry)
			return;
		if (entry->width > 0 && (quad = new_quad()) != NULL)
		{
			/* (in window pixels: the caller knows) */
			quad->x = pen_x + entry->x_offset;
			quad->y = pen_y + entry->y_offset;
			quad->width = entry->width;
			quad->height = entry->height;
			quad->top = quad->bottom = overlay.texts[index].color;
			quad->u0 = (float)entry->atlas_x / ATLAS_SIZE;
			quad->v0 = (float)entry->atlas_y / ATLAS_SIZE;
			quad->u1 = (float)(entry->atlas_x + entry->width) / ATLAS_SIZE;
			quad->v1 = (float)(entry->atlas_y + entry->height) / ATLAS_SIZE;
			quad->radius = -1.0f; /* (marks it as in window pixels) */
			quad->thickness = overlay.texts[index].skew;
			quad->layer = overlay.texts[index].layer;
		}
		pen_x += entry->advance;
		previous = codepoint;
		previous_font = face;
	}
}

static void lay_out_text(int index, float scale, float origin_x, float origin_y, int *atlas_full)
{
	if (overlay.texts[index].unit_scale > 0.0f)
		lay_out_tag_glyph(index, scale, origin_x, origin_y, atlas_full);
	else
		lay_out_plain_text(index, scale, origin_x, origin_y, atlas_full);
}

static void put_vertex(struct vertex *vertex, float x, float y, float u, float v, float local_x, float local_y,
	float half_width, float half_height, float radius, float thickness, unsigned int color)
{
	vertex->x = x;
	vertex->y = y;
	vertex->u = u;
	vertex->v = v;
	vertex->local_x = local_x;
	vertex->local_y = local_y;
	vertex->half_width = half_width;
	vertex->half_height = half_height;
	vertex->radius = radius;
	vertex->thickness = thickness;
	vertex->color[0] = (unsigned char)(color >> 24);
	vertex->color[1] = (unsigned char)(color >> 16);
	vertex->color[2] = (unsigned char)(color >> 8);
	vertex->color[3] = (unsigned char)color;
}

#ifdef OVERLAY_TEXELS
/* the quads as triangles in window pixels, each layer's shapes, then its
text, then the next layer's (shape_count of them shapes, the rest glyphs);
how many vertices */
static int build_vertices(int shape_count, float scale, float origin_x, float origin_y)
{
	int index, count = 0, layer, pass;

	for (layer = 0; layer < MAXIMUM_LAYERS; layer++)
	for (pass = 0; pass < 2; pass++)
	for (index = pass ? shape_count : 0; index < (pass ? overlay.quad_count : shape_count) &&
		count + 6 <= MAXIMUM_QUADS * 6; index++)
	{
		const struct quad *quad = &overlay.quads[index];
		struct vertex *v = &overlay.vertices[count];
		float left, top, right, bottom, half_width, half_height, radius, thickness, grow;
		unsigned int top_color = quad->top, bottom_color = quad->bottom;

		if (quad->layer != layer)
			continue;
		if (index < shape_count && (quad->radius == ICON_MARK || quad->radius == PICTURE_MARK ||
			quad->radius == MEDAL_MARK))
		{
			/* an icon: layout to window pixels, its layer in shape.x (the
			picture: the same, marked as the picture's) */
			float layer_index = quad->thickness;
			float mark = quad->radius;

			left = origin_x + quad->x * scale;
			top = origin_y + quad->y * scale;
			right = left + quad->width * scale;
			bottom = top + quad->height * scale;
			put_vertex(&v[0], left, top, quad->u0, quad->v0, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[1], right, top, quad->u1, quad->v0, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[3], right, top, quad->u1, quad->v0, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, layer_index, 0, 0, 0, mark, 0, top_color);
		}
		else if (index < shape_count && quad->radius == CELLWALL_MARK)
		{
			/* the cellwall: its corners' rays (u0 to u1, v0 to v1) */
			left = origin_x + quad->x * scale;
			top = origin_y + quad->y * scale;
			right = left + quad->width * scale;
			bottom = top + quad->height * scale;
			put_vertex(&v[0], left, top, quad->u0, quad->v0, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[1], right, top, quad->u1, quad->v0, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[3], right, top, quad->u1, quad->v0, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
		}
		else if (index < shape_count && quad->radius == PLASMA_MARK)
		{
			/* the plasma: a shape (its corners' radius in edge.y), with the
			first map's place as its texture coordinates */
			float local[4];

			plasma_place(quad, scale, origin_x, origin_y, &left, &top, &right, &bottom, local, &half_width,
				&half_height);
			radius = quad->thickness * scale;
			put_vertex(&v[0], left, top, quad->u0, quad->v0, local[0], local[1], half_width, half_height, PLASMA_MARK, radius, top_color);
			put_vertex(&v[1], right, top, quad->u1, quad->v0, local[2], local[1], half_width, half_height, PLASMA_MARK, radius, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, local[0], local[3], half_width, half_height, PLASMA_MARK, radius, bottom_color);
			put_vertex(&v[3], right, top, quad->u1, quad->v0, local[2], local[1], half_width, half_height, PLASMA_MARK, radius, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, local[2], local[3], half_width, half_height, PLASMA_MARK, radius, bottom_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, local[0], local[3], half_width, half_height, PLASMA_MARK, radius, bottom_color);
		}
		else if (index < shape_count)
		{
			/* a shape: layout to window pixels, a pixel larger all round for
			the smooth edge */
			left = origin_x + quad->x * scale;
			top = origin_y + quad->y * scale;
			right = left + quad->width * scale;
			bottom = top + quad->height * scale;
			half_width = (right - left) * 0.5f;
			half_height = (bottom - top) * 0.5f;
			radius = quad->radius * scale;
			thickness = quad->thickness > 0.0f ? fmaxf(1.0f, quad->thickness * scale) : 0.0f;
			grow = 1.0f;
			put_vertex(&v[0], left - grow, top - grow, -1.0f, 0.0f, -half_width - grow, -half_height - grow, half_width, half_height, radius, thickness, top_color);
			put_vertex(&v[1], right + grow, top - grow, -1.0f, 0.0f, half_width + grow, -half_height - grow, half_width, half_height, radius, thickness, top_color);
			put_vertex(&v[2], left - grow, bottom + grow, -1.0f, 0.0f, -half_width - grow, half_height + grow, half_width, half_height, radius, thickness, bottom_color);
			put_vertex(&v[3], right + grow, top - grow, -1.0f, 0.0f, half_width + grow, -half_height - grow, half_width, half_height, radius, thickness, top_color);
			put_vertex(&v[4], right + grow, bottom + grow, -1.0f, 0.0f, half_width + grow, half_height + grow, half_width, half_height, radius, thickness, bottom_color);
			put_vertex(&v[5], left - grow, bottom + grow, -1.0f, 0.0f, -half_width - grow, half_height + grow, half_width, half_height, radius, thickness, bottom_color);
		}
		else
		{
			/* a glyph, already in window pixels (its top leaning right by
			its skew) */
			float lean = quad->thickness * quad->height;

			left = quad->x;
			top = quad->y;
			right = left + quad->width;
			bottom = top + quad->height;
			put_vertex(&v[0], left + lean, top, quad->u0, quad->v0, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[1], right + lean, top, quad->u1, quad->v0, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[3], right + lean, top, quad->u1, quad->v0, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, 0, 0, top_color);
		}
		count += 6;
	}
	return count;
}
#endif
#if defined(HALO_CONSOLE_GLES2) || defined(HALO_CONSOLE_OVERLAY_DRAW)
/* whether anything is gathered to draw */
int ui_overlay_pending(void)
{
	return overlay.quad_count || overlay.text_count;
}
#endif

#ifdef HALO_CONSOLE_GLES2
/* where the overlay draws: the window, or the game's picture, to be scaled up
with it, on an ES 2 console whose picture is drawn small (d3d8_gl.c) */
static GLuint overlay_target_framebuffer;

void ui_overlay_present_to(unsigned int framebuffer, int width, int height)
{
	overlay_target_framebuffer = framebuffer;
	ui_overlay_present(0, 0, width, height, width, height);
	overlay_target_framebuffer = 0;
}
#else
/* (the window's: iOS's is SDL's view's own, 0 elsewhere) */
#define overlay_target_framebuffer platform_window_framebuffer()
#endif

/* the window's encoding (d3d8_gl.c's hdr_window_encoding): the color as it
is until it is set */
static float overlay_output[4];

void ui_overlay_set_output(const float encoding[4])
{
	memcpy(overlay_output, encoding, sizeof(overlay_output));
}

void ui_overlay_present(int x, int y, int width, int height, int window_width, int window_height)
{
	float scale, origin_x, origin_y;
	int shape_count, index, count = 0, atlas_full = 0;
	const unsigned char *picture_pixels;
	int picture_width, picture_height, picture_serial;

	/* (a frame's cutouts go with it, drawn or not: a minimized window's
	would fill the four and leave old ones cut out once it is shown) */
	overlay.layer = 0;
	if (!overlay.quad_count && !overlay.text_count)
	{
		overlay.cutout_count = 0;
		art_frame_done();
		return;
	}
	/* (the loading screen is drawn over the menus under it, as the game's
	picture: the screens and button prompts those menus gathered here, Online
	Games' and the Chupathingy menus', are not drawn over it) */
	if (progress_bar_is_active() || !set_up() || width <= 0 || height <= 0)
	{
		overlay.quad_count = overlay.text_count = overlay.text_used = 0;
		art_frame_done();
		overlay.cutout_count = 0;
		return;
	}
	/* (the layout's 480 lines fill the picture's height; a wider picture
	has margins either side of its 640 columns, which a screen may reach
	with x below 0 or past 640) */
	scale = (float)height / LAYOUT_HEIGHT;
	if (scale != overlay.last_scale)
	{
		/* (other sizes: the glyphs packed again, and the art made again at
		the window's size) */
		forget_glyphs();
		if (scale > overlay.last_scale && overlay.art_count)
			ui_overlay_art_forget();
		overlay.last_scale = scale;
	}
	pictures_resolve(&picture_pixels, &picture_width, &picture_height, &picture_serial);
	/* the picture's top left, in window pixels from the window's top */
	origin_x = (float)x + ((float)width - LAYOUT_WIDTH * scale) * 0.5f;
	origin_y = (float)(window_height - (y + height));
#ifdef OVERLAY_TEXELS
	if (overlay_texels_backend())
	{
		/* (the bgfx backend draws: d3d8_bgfx.inl; or the console's renderer,
		console_overlay_draw) */
		float cutouts[4][4];
		int cutout;

		shape_count = overlay.quad_count;
		for (index = 0; index < overlay.text_count; index++)
			lay_out_text(index, scale, origin_x, origin_y, &atlas_full);
		count = build_vertices(shape_count, scale, origin_x, origin_y);
		memset(cutouts, 0, sizeof(cutouts));
		for (cutout = 0; cutout < overlay.cutout_count; cutout++)
		{
			cutouts[cutout][0] = origin_x + overlay.cutouts[cutout][0] * scale;
			cutouts[cutout][1] = origin_y + overlay.cutouts[cutout][1] * scale;
			cutouts[cutout][2] = origin_x + overlay.cutouts[cutout][2] * scale;
			cutouts[cutout][3] = origin_y + overlay.cutouts[cutout][3] * scale;
		}
		/* (the medals' atlas let go once bgfx has it) */
		if (overlay_texels_draw(overlay.vertices, count, (int)sizeof(struct vertex), overlay.atlas_texels, ATLAS_SIZE,
			overlay.dirty_top, overlay.dirty_bottom, overlay.icon_texels, ui_prompt_icon_size, NUMBER_OF_ICONS,
			picture_pixels, picture_width, picture_height, picture_serial,
			overlay.plasma_drawn ? overlay.plasma_pixels : NULL, overlay.plasma_width, overlay.plasma_height,
			overlay.plasma_serial, overlay.plasma_shift, overlay.cellwall,
#ifdef HALO_MEDAL_ICONS
			overlay.medals_drawn ? medal_texels() : NULL, ui_medal_atlas_width, ui_medal_atlas_height,
			overlay.medals_serial,
#else
			NULL, 0, 0, 0,
#endif
			(const float (*)[4])cutouts, window_width, window_height) && overlay.medal_texels)
		{
			free(overlay.medal_texels);
			overlay.medal_texels = NULL;
			overlay.medals_uploaded = 1;
		}
		overlay.dirty_top = ATLAS_SIZE;
		overlay.dirty_bottom = 0;
		overlay.quad_count = overlay.text_count = overlay.text_used = 0;
		art_frame_done();
		overlay.cutout_count = 0;
		overlay.layer = 0;
		overlay.plasma_drawn = 0;
		overlay.medals_drawn = 0;
		if (atlas_full)
			forget_glyphs();
		return;
	}
#endif

	/* (the game's renderer keeps its bindings across frames: they are put
	back after) */
	GLint saved_vertex_array = 0, saved_array_buffer = 0, saved_program = 0, saved_texture = 0, saved_active = 0;
	/* (the game's renderer binds a sampler to each unit, which would filter
	the atlas as it filters its textures) */
	GLint saved_sampler = 0, saved_icons = 0, saved_icons_sampler = 0, saved_picture = 0, saved_picture_sampler = 0;
	GLint saved_plasma = 0, saved_plasma_sampler = 0, saved_medals = 0, saved_medals_sampler = 0;
	GLint saved_viewport[4] = { 0, 0, 0, 0 };
	GLboolean saved_blend = glIsEnabled(GL_BLEND), saved_depth = glIsEnabled(GL_DEPTH_TEST),
		saved_stencil = glIsEnabled(GL_STENCIL_TEST), saved_cull = glIsEnabled(GL_CULL_FACE),
		saved_scissor = glIsEnabled(GL_SCISSOR_TEST);
	GLint saved_blend_rgb_source = 0, saved_blend_rgb_destination = 0, saved_blend_alpha_source = 0,
		saved_blend_alpha_destination = 0, saved_blend_equation = 0;

	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &saved_vertex_array);
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &saved_array_buffer);
	glGetIntegerv(GL_CURRENT_PROGRAM, &saved_program);
	glGetIntegerv(GL_ACTIVE_TEXTURE, &saved_active);
	glActiveTexture(GL_TEXTURE0);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_texture);
	glGetIntegerv(GL_SAMPLER_BINDING, &saved_sampler);
	glBindSampler(0, 0);
	glGetIntegerv(GL_VIEWPORT, saved_viewport);
	glGetIntegerv(GL_BLEND_SRC_RGB, &saved_blend_rgb_source);
	glGetIntegerv(GL_BLEND_DST_RGB, &saved_blend_rgb_destination);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &saved_blend_alpha_source);
	glGetIntegerv(GL_BLEND_DST_ALPHA, &saved_blend_alpha_destination);
	glGetIntegerv(GL_BLEND_EQUATION_RGB, &saved_blend_equation);
#ifndef HALO_GL_NO_CLIP_CONTROL
	/* (the renderer's clip space is D3D's, y down (d3d8_gl.c's
	glClipControl); the overlay's is GL's, as on macOS and Android, which have
	no glClipControl) */
	if (glClipControl)
		glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
#endif

	/* the text's glyphs (packing new ones binds the atlas) */
	shape_count = overlay.quad_count;
	for (index = 0; index < overlay.text_count; index++)
		lay_out_text(index, scale, origin_x, origin_y, &atlas_full);

	/* each layer's shapes, then its text, then the next layer's */
	{
	int layer, pass;

	for (layer = 0; layer < MAXIMUM_LAYERS; layer++)
	for (pass = 0; pass < 2; pass++)
	for (index = pass ? shape_count : 0; index < (pass ? overlay.quad_count : shape_count) &&
		count + 6 <= MAXIMUM_QUADS * 6; index++)
	{
		const struct quad *quad = &overlay.quads[index];
		struct vertex *v = &overlay.vertices[count];
		float left, top, right, bottom, half_width, half_height, radius, thickness, grow;
		unsigned int top_color = quad->top, bottom_color = quad->bottom;

		if (quad->layer != layer)
			continue;
		if (index < shape_count && (quad->radius == ICON_MARK || quad->radius == PICTURE_MARK ||
			quad->radius == MEDAL_MARK))
		{
			/* an icon: layout to window pixels, its layer in shape.x (the
			picture: the same, marked as the picture's) */
			float layer_index = quad->thickness;
			float mark = quad->radius;

			left = origin_x + quad->x * scale;
			top = origin_y + quad->y * scale;
			right = left + quad->width * scale;
			bottom = top + quad->height * scale;
			put_vertex(&v[0], left, top, quad->u0, quad->v0, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[1], right, top, quad->u1, quad->v0, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[3], right, top, quad->u1, quad->v0, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, layer_index, 0, 0, 0, mark, 0, top_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, layer_index, 0, 0, 0, mark, 0, top_color);
		}
		else if (index < shape_count && quad->radius == CELLWALL_MARK)
		{
			/* the cellwall: its corners' rays (u0 to u1, v0 to v1) */
			left = origin_x + quad->x * scale;
			top = origin_y + quad->y * scale;
			right = left + quad->width * scale;
			bottom = top + quad->height * scale;
			put_vertex(&v[0], left, top, quad->u0, quad->v0, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[1], right, top, quad->u1, quad->v0, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[3], right, top, quad->u1, quad->v0, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, CELLWALL_MARK, 0, top_color);
		}
		else if (index < shape_count && quad->radius == PLASMA_MARK)
		{
			/* the plasma: a shape (its corners' radius in edge.y), with the
			first map's place as its texture coordinates */
			float local[4];

			plasma_place(quad, scale, origin_x, origin_y, &left, &top, &right, &bottom, local, &half_width,
				&half_height);
			radius = quad->thickness * scale;
			put_vertex(&v[0], left, top, quad->u0, quad->v0, local[0], local[1], half_width, half_height, PLASMA_MARK, radius, top_color);
			put_vertex(&v[1], right, top, quad->u1, quad->v0, local[2], local[1], half_width, half_height, PLASMA_MARK, radius, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, local[0], local[3], half_width, half_height, PLASMA_MARK, radius, bottom_color);
			put_vertex(&v[3], right, top, quad->u1, quad->v0, local[2], local[1], half_width, half_height, PLASMA_MARK, radius, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, local[2], local[3], half_width, half_height, PLASMA_MARK, radius, bottom_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, local[0], local[3], half_width, half_height, PLASMA_MARK, radius, bottom_color);
		}
		else if (index < shape_count)
		{
			/* a shape: layout to window pixels, a pixel larger all round for
			the smooth edge */
			left = origin_x + quad->x * scale;
			top = origin_y + quad->y * scale;
			right = left + quad->width * scale;
			bottom = top + quad->height * scale;
			half_width = (right - left) * 0.5f;
			half_height = (bottom - top) * 0.5f;
			radius = quad->radius * scale;
			thickness = quad->thickness > 0.0f ? fmaxf(1.0f, quad->thickness * scale) : 0.0f;
			grow = 1.0f;
			put_vertex(&v[0], left - grow, top - grow, -1.0f, 0.0f, -half_width - grow, -half_height - grow, half_width, half_height, radius, thickness, top_color);
			put_vertex(&v[1], right + grow, top - grow, -1.0f, 0.0f, half_width + grow, -half_height - grow, half_width, half_height, radius, thickness, top_color);
			put_vertex(&v[2], left - grow, bottom + grow, -1.0f, 0.0f, -half_width - grow, half_height + grow, half_width, half_height, radius, thickness, bottom_color);
			put_vertex(&v[3], right + grow, top - grow, -1.0f, 0.0f, half_width + grow, -half_height - grow, half_width, half_height, radius, thickness, top_color);
			put_vertex(&v[4], right + grow, bottom + grow, -1.0f, 0.0f, half_width + grow, half_height + grow, half_width, half_height, radius, thickness, bottom_color);
			put_vertex(&v[5], left - grow, bottom + grow, -1.0f, 0.0f, -half_width - grow, half_height + grow, half_width, half_height, radius, thickness, bottom_color);
		}
		else
		{
			/* a glyph, already in window pixels (its top leaning right by
			its skew) */
			float lean = quad->thickness * quad->height;

			left = quad->x;
			top = quad->y;
			right = left + quad->width;
			bottom = top + quad->height;
			put_vertex(&v[0], left + lean, top, quad->u0, quad->v0, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[1], right + lean, top, quad->u1, quad->v0, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[2], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[3], right + lean, top, quad->u1, quad->v0, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[4], right, bottom, quad->u1, quad->v1, 0, 0, 0, 0, 0, 0, top_color);
			put_vertex(&v[5], left, bottom, quad->u0, quad->v1, 0, 0, 0, 0, 0, 0, top_color);
		}
		count += 6;
	}
	}

	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, overlay_target_framebuffer);
	glViewport(0, 0, window_width, window_height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(overlay.program);
	glUniform2f(overlay.scale_location, 2.0f / (float)window_width, -2.0f / (float)window_height);
#ifdef HALO_CONSOLE_GLES2
	/* (a render target's row 0 is the top of the picture; the window's, its
	bottom) */
	glUniform1f(overlay.y_flip_location, overlay_target_framebuffer ? -1.0f : 1.0f);
#endif
	glActiveTexture(GL_TEXTURE1);
	glGetIntegerv(ICONS_BINDING, &saved_icons);
	glGetIntegerv(GL_SAMPLER_BINDING, &saved_icons_sampler);
	glBindSampler(1, 0);
	glBindTexture(ICONS_TARGET, overlay.icons);
	glUniform1i(overlay.icons_location, 1);
#ifdef HALO_CONSOLE_GLES2
	glUniform1f(overlay.icon_count_location, (float)NUMBER_OF_ICONS);
#endif
	glActiveTexture(GL_TEXTURE2);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_picture);
	glGetIntegerv(GL_SAMPLER_BINDING, &saved_picture_sampler);
	glBindSampler(2, 0);
	glBindTexture(GL_TEXTURE_2D, overlay.picture);
	if (picture_serial != overlay.picture_uploaded && picture_pixels)
	{
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, picture_width, picture_height, 0, GL_RGBA,
			GL_UNSIGNED_BYTE, picture_pixels);
		overlay.picture_uploaded = picture_serial;
	}
	glUniform1i(overlay.picture_location, 2);
	/* the plasma's noise map, on the fourth unit (only while a plasma is
	drawn: the Guide's, nothing when it is closed) */
	glActiveTexture(GL_TEXTURE3);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_plasma);
	glGetIntegerv(GL_SAMPLER_BINDING, &saved_plasma_sampler);
	glBindSampler(3, 0);
	glBindTexture(GL_TEXTURE_2D, overlay.plasma);
	if (overlay.plasma_drawn && overlay.plasma_pixels && overlay.plasma_serial != overlay.plasma_uploaded)
	{
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, overlay.plasma_width, overlay.plasma_height, 0, GL_RGBA,
			GL_UNSIGNED_BYTE, overlay.plasma_pixels);
		overlay.plasma_uploaded = overlay.plasma_serial;
	}
	glUniform1i(overlay.plasma_location, 3);
	/* the medals' atlas, on the fifth (filled when a medal is first drawn,
	with smaller levels but for ES 2's, which may not be a power of two) */
	glActiveTexture(GL_TEXTURE4);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_medals);
	glGetIntegerv(GL_SAMPLER_BINDING, &saved_medals_sampler);
	glBindSampler(4, 0);
	glBindTexture(GL_TEXTURE_2D, overlay.medals);
#ifdef HALO_MEDAL_ICONS
	if (overlay.medals_drawn && !overlay.medals_uploaded && medal_texels())
	{
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ui_medal_atlas_width, ui_medal_atlas_height, 0, GL_RGBA,
			GL_UNSIGNED_BYTE, overlay.medal_texels);
#ifndef HALO_CONSOLE_GLES2
		/* (a few levels: the cells' margins keep them apart that far) */
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 2);
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
#endif
		free(overlay.medal_texels);
		overlay.medal_texels = NULL;
		overlay.medals_uploaded = 1;
	}
#endif
	glUniform1i(overlay.medals_location, 4);
	glUniform4fv(overlay.plasma_shift_location, 1, overlay.plasma_shift);
	glUniform4fv(overlay.plasma_thread_location, 1, overlay.plasma_shift + 4);
	if (overlay.cellwall_location >= 0)
		glUniform4fv(overlay.cellwall_location, 3, overlay.cellwall);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, overlay.atlas);
	glUniform1i(overlay.atlas_location, 0);
	{
		float cutouts[4][4];
		int cutout;

		memset(cutouts, 0, sizeof(cutouts));
		for (cutout = 0; cutout < overlay.cutout_count; cutout++)
		{
			cutouts[cutout][0] = origin_x + overlay.cutouts[cutout][0] * scale;
			cutouts[cutout][1] = origin_y + overlay.cutouts[cutout][1] * scale;
			cutouts[cutout][2] = origin_x + overlay.cutouts[cutout][2] * scale;
			cutouts[cutout][3] = origin_y + overlay.cutouts[cutout][3] * scale;
		}
		glUniform4fv(overlay.cutouts_location, 4, &cutouts[0][0]);
		glUniform4fv(overlay.output_location, 1, overlay_output);
		glUniform1f(overlay.window_height_location, (float)window_height);
	}
	glBindVertexArray(overlay.vertex_array);
	glBindBuffer(GL_ARRAY_BUFFER, overlay.vertex_buffer);
	glBufferData(GL_ARRAY_BUFFER, sizeof(overlay.vertices), NULL, GL_STREAM_DRAW);
	glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)count * (GLsizeiptr)sizeof(struct vertex), overlay.vertices);
	glDrawArrays(GL_TRIANGLES, 0, count);

	glBindVertexArray((GLuint)saved_vertex_array);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)saved_array_buffer);
	glUseProgram((GLuint)saved_program);
	glActiveTexture(GL_TEXTURE4);
	glBindTexture(GL_TEXTURE_2D, (GLuint)saved_medals);
	glBindSampler(4, (GLuint)saved_medals_sampler);
	glActiveTexture(GL_TEXTURE3);
	glBindTexture(GL_TEXTURE_2D, (GLuint)saved_plasma);
	glBindSampler(3, (GLuint)saved_plasma_sampler);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, (GLuint)saved_picture);
	glBindSampler(2, (GLuint)saved_picture_sampler);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(ICONS_TARGET, (GLuint)saved_icons);
	glBindSampler(1, (GLuint)saved_icons_sampler);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, (GLuint)saved_texture);
	glBindSampler(0, (GLuint)saved_sampler);
	glActiveTexture((GLenum)saved_active);
	glViewport(saved_viewport[0], saved_viewport[1], saved_viewport[2], saved_viewport[3]);
#ifndef HALO_GL_NO_CLIP_CONTROL
	if (glClipControl)
		glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
#endif
	glBlendFuncSeparate((GLenum)saved_blend_rgb_source, (GLenum)saved_blend_rgb_destination,
		(GLenum)saved_blend_alpha_source, (GLenum)saved_blend_alpha_destination);
	glBlendEquation((GLenum)saved_blend_equation);
	(saved_blend ? glEnable : glDisable)(GL_BLEND);
	(saved_depth ? glEnable : glDisable)(GL_DEPTH_TEST);
	(saved_stencil ? glEnable : glDisable)(GL_STENCIL_TEST);
	(saved_cull ? glEnable : glDisable)(GL_CULL_FACE);
	(saved_scissor ? glEnable : glDisable)(GL_SCISSOR_TEST);

	overlay.quad_count = overlay.text_count = overlay.text_used = 0;
	art_frame_done();
	overlay.cutout_count = 0;
	overlay.layer = 0;
	overlay.plasma_drawn = 0;
	overlay.medals_drawn = 0;
	if (atlas_full)
		forget_glyphs();
}

#endif
