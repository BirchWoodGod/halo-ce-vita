/*
H3_LOADING_UI.INC (h3_menu.c)

Halo 3's loading screen for a Halo 3 level (h3_level.h), in place of Halo CE's
while the level is made and loaded: black, the level's own picture
(maps\images\m_NAME.blf for a multiplayer map, c_NNN.blf for a mission), its
name and description from maps\info\NAME.mapinfo, and the load's progress as
the lobby writes it ("Loading... 40%"), in Halo 3's fonts. Everything drawn is
read from the player's own files when the load begins and let go when the
level is in; with none of it there the screen is black with the progress line.

Files without Halo 3's font package (MCC's ship only its icon fonts): the
words in the menus' face built into this engine (the overlay's: Cyborg
Interface Gothic, Noto Sans Bold for a character it lacks), rasterized at the
view's pixels into a texture of their own when the screen is first drawn. No
map's globals are there mid-load, so this engine's interface font cannot
stand in. A build without the built-in faces draws the words in that font
once the globals are there, else none.

On December 25 (the local date, HALO_DATE=MM-DD to try another), both
sticks clicked in during the load - or the keyboard's Crouch and Zoom held -
put up Halo 3's hidden birthday line, as the Xbox 360's loading screen does
on that day, for the rest of the load.

HALO_H3_LOADING=0: Halo CE's loading screen, as before.
*/

/* (h2_weapon_counter.c: the local date's month and day; xinput_sdl.c: both
stick clicks held now) */
void halo_local_date(int *month, int *day);
int halo_stick_clicks_held(void);

static wchar_t const h3lu_date_egg_line[] = L"Happy Birthday, Lauren!";

enum
{
	/* (the picture's width on the 1152 x 640 frame; its top, the words' left) */
	H3LU_PICTURE_WIDTH = 600,
	H3LU_PICTURE_TOP = 150,
	/* (the screen fades in over this, from the black the lobby left) */
	H3LU_FADE_MS = 400,
	/* (the built-in face's words: their heights on the frame - the title's,
	the description's and progress's -, the characters at most, the
	texture's width) */
	H3LU_TITLE_HEIGHT = 40,
	H3LU_BODY_HEIGHT = 21,
	H3LU_FACE_SIZES = 2,
	H3LU_FACE_GLYPHS = 256,
	H3LU_FACE_WIDTH = 1024,
};

#if defined(HALO_GAME_BROWSER)
#include "../../src/ui_font.h"
#define H3LU_FACE 1
#else
#define H3LU_FACE 0
#endif

/* a character of the built-in face at one of the sizes: its face, its box from the pen on the baseline, its place in the texture */
struct h3lu_glyph
{
	unsigned short character;
	unsigned char size;
	signed char face;
	short x, y, width, height, left, top;
};

static struct
{
	boolean active;
	char name[64];
	struct h3m_picture picture;
	struct bitmap_data *white;
	wchar_t title[48], description[128];
	unsigned long began;
	float progress;
	/* (December 25's load: the sticks' line asked for, and shown) */
	boolean date_egg_day, date_egg_shown;
	/* (the built-in face's words: tried at this scale, the texture, the characters in it) */
	float face_scale;
	boolean face_tried;
	struct bitmap_data *face_texture;
	long face_width, face_height, glyph_count;
	struct h3lu_glyph glyphs[H3LU_FACE_GLYPHS];
} h3lu;

static void h3lu_texture_free(struct bitmap_data **bitmap)
{
	if (*bitmap)
	{
		if ((*bitmap)->hardware_format)
			rasterizer_bitmap_delete(*bitmap);
		free(*bitmap);
		*bitmap = NULL;
	}
}

static void h3lu_let_go(void)
{
	h3lu_texture_free(&h3lu.picture.bitmap);
	h3lu_texture_free(&h3lu.white);
	h3lu_texture_free(&h3lu.face_texture);
	memset(&h3lu.picture, 0, sizeof(h3lu.picture));
	h3lu.face_tried = FALSE;
	h3lu.glyph_count = 0;
}

/* ---------- the built-in face's words */

#if H3LU_FACE

/* a size's height in the view's pixels */
static float h3lu_face_pixels(short size)
{
	return (size ? (float)H3LU_BODY_HEIGHT : (float)H3LU_TITLE_HEIGHT) * h3m_scale;
}

/* the face that draws a character: the menus' face, else Noto Sans Bold, else none (NONE) */
static short h3lu_face_of(wchar_t character)
{
	if (character <= ' ')
		return NONE;
	if (posix_ui_font_has(POSIX_UI_FONT_MENU, (unsigned int)character))
		return POSIX_UI_FONT_MENU;
	if (posix_ui_font_has(POSIX_UI_FONT_BOLD, (unsigned int)character))
		return POSIX_UI_FONT_BOLD;
	return NONE;
}

static struct h3lu_glyph const *h3lu_glyph_of(short size, wchar_t character)
{
	long k;

	for (k = 0; k < h3lu.glyph_count; k++)
	{
		if (h3lu.glyphs[k].size == size && h3lu.glyphs[k].character == (unsigned short)character)
			return &h3lu.glyphs[k];
	}
	return NULL;
}

/* a text's characters at a size, each once, in the list (the title as drawn: in capitals) */
static void h3lu_glyphs_add(short size, wchar_t const *text, boolean capitals)
{
	long k;

	for (k = 0; text[k] && h3lu.glyph_count < H3LU_FACE_GLYPHS; k++)
	{
		wchar_t c = capitals && text[k] >= 'a' && text[k] <= 'z' ? (wchar_t)(text[k] - 'a' + 'A') : text[k];
		struct h3lu_glyph *g;

		if (c <= ' ' || (unsigned long)c > 0xFFFF || h3lu_glyph_of(size, c))
			continue;
		g = &h3lu.glyphs[h3lu.glyph_count++];
		memset(g, 0, sizeof(*g));
		g->character = (unsigned short)c;
		g->size = (unsigned char)size;
		g->face = (signed char)h3lu_face_of(c);
	}
}

/* the words' characters rasterized into one texture at the view's scale: FALSE none */
static boolean h3lu_face_make(void)
{
	static wchar_t const progress[] = L"Loading... 0123456789%";
	long k, x = 1, y = 1, row = 0, height;
	unsigned char *bgra;

	if (h3lu.face_tried && h3lu.face_scale == h3m_scale)
		return h3lu.face_texture != NULL;
	h3lu_texture_free(&h3lu.face_texture);
	h3lu.face_tried = TRUE;
	h3lu.face_scale = h3m_scale;
	h3lu.glyph_count = 0;
	h3lu_glyphs_add(0, h3lu.title, TRUE);
	h3lu_glyphs_add(1, h3lu.description, FALSE);
	h3lu_glyphs_add(1, progress, FALSE);
	if (h3lu.date_egg_day)
		h3lu_glyphs_add(0, h3lu_date_egg_line, FALSE);
	/* (each character's box: measured, then placed in rows of the texture's width) */
	for (k = 0; k < h3lu.glyph_count; k++)
	{
		struct h3lu_glyph *g = &h3lu.glyphs[k];
		int width = 0, high = 0, left = 0, top = 0;
		unsigned char *coverage = g->face == NONE ? NULL :
			posix_ui_font_glyph(g->face, h3lu_face_pixels(g->size), g->character, &width, &high, &left, &top);

		if (coverage)
			posix_ui_font_free(coverage);
		if (!coverage || width <= 0 || high <= 0 || width > H3LU_FACE_WIDTH - 2)
			width = high = 0;
		if (x + width + 1 > H3LU_FACE_WIDTH)
		{
			x = 1;
			y += row + 1;
			row = 0;
		}
		g->x = (short)x, g->y = (short)y, g->width = (short)width, g->height = (short)high, g->left = (short)left, g->top = (short)top;
		x += width + 1;
		if (high > row)
			row = high;
	}
	for (height = 16; height < y + row + 1 && height < 4096; height <<= 1)
		;
	if (y + row + 1 > height || !(bgra = malloc((size_t)H3LU_FACE_WIDTH * (size_t)height * 4)))
		return FALSE;
	/* (white, the characters' coverage its alpha: an edge filtered with the clear texels round it keeps its colour) */
	for (k = 0; k < H3LU_FACE_WIDTH * height; k++)
		bgra[4 * k] = bgra[4 * k + 1] = bgra[4 * k + 2] = 255, bgra[4 * k + 3] = 0;
	for (k = 0; k < h3lu.glyph_count; k++)
	{
		struct h3lu_glyph const *g = &h3lu.glyphs[k];
		int width, high, left, top, row_index, column;
		unsigned char *coverage;

		if (!g->width)
			continue;
		coverage = posix_ui_font_glyph(g->face, h3lu_face_pixels(g->size), g->character, &width, &high, &left, &top);
		if (!coverage)
			continue;
		for (row_index = 0; row_index < high && row_index < g->height; row_index++)
		{
			for (column = 0; column < width && column < g->width; column++)
				bgra[4 * ((size_t)(g->y + row_index) * H3LU_FACE_WIDTH + (size_t)(g->x + column)) + 3] = coverage[row_index * width + column];
		}
		posix_ui_font_free(coverage);
	}
	h3lu.face_texture = texture_new(H3LU_FACE_WIDTH, height, bgra);
	h3lu.face_width = H3LU_FACE_WIDTH;
	h3lu.face_height = height;
	free(bgra);
	platform_log("h3 loading: %s: the words in the built-in face (%ld characters, %ld x %ld)%s", h3lu.name, h3lu.glyph_count,
		(long)H3LU_FACE_WIDTH, height, h3lu.face_texture ? "" : ": no texture");
	return h3lu.face_texture != NULL;
}

/* a run of a text's characters' width at a size, in the view's pixels */
static float h3lu_face_measure(short size, wchar_t const *text, long count)
{
	float width = 0.0f, pixels = h3lu_face_pixels(size);
	short previous_face = NONE;
	wchar_t previous = 0;
	long k;

	for (k = 0; k < count; k++)
	{
		short face = text[k] == ' ' ? (previous_face != NONE ? previous_face : POSIX_UI_FONT_MENU) : h3lu_face_of(text[k]);

		if (face == NONE)
			continue;
		width += posix_ui_font_advance(face, pixels, (unsigned int)text[k], face == previous_face ? (unsigned int)previous : 0);
		previous = text[k];
		previous_face = face;
	}
	return width;
}

/* a run of characters on a baseline from x, in the view's pixels */
static void h3lu_face_run(short size, wchar_t const *text, long count, float x, float baseline, pixel32 color)
{
	float pixels = h3lu_face_pixels(size);
	short previous_face = NONE;
	wchar_t previous = 0;
	long k;

	for (k = 0; k < count; k++)
	{
		short face = text[k] == ' ' ? (previous_face != NONE ? previous_face : POSIX_UI_FONT_MENU) : h3lu_face_of(text[k]);
		struct h3lu_glyph const *g = h3lu_glyph_of(size, text[k]);

		if (face == NONE)
			continue;
		if (face == previous_face && previous)
			x += posix_ui_font_advance(face, pixels, (unsigned int)text[k], (unsigned int)previous) -
				posix_ui_font_advance(face, pixels, (unsigned int)text[k], 0);
		if (g && g->width)
		{
			float x0 = floorf(x + 0.5f) + (float)g->left, y0 = floorf(baseline + 0.5f) + (float)g->top;

			quad_draw(h3lu.face_texture, x0, y0, x0 + (float)g->width, y0 + (float)g->height,
				(float)g->x / (float)h3lu.face_width, (float)g->y / (float)h3lu.face_height,
				(float)(g->x + g->width) / (float)h3lu.face_width, (float)(g->y + g->height) / (float)h3lu.face_height, color, 0);
		}
		x += posix_ui_font_advance(face, pixels, (unsigned int)text[k], 0);
		previous = text[k];
		previous_face = face;
	}
}

/* text in the frame's bounds (top, left, bottom, right), left-aligned, in the built-in face at a size: in capitals,
wrapped at words to the bounds' width (or on one line), its drop shadow one pixel down and right as text_draw's */
static void h3lu_face_draw(short size, wchar_t const *source, short const *bounds, float const *argb, boolean capitals, boolean wrapped)
{
	wchar_t text[160];
	float left = h3m_left + h3m_scale * (float)bounds[1], top = h3m_top + h3m_scale_y * (float)bounds[0];
	float width = h3m_scale * (float)(bounds[3] - bounds[1]), bottom = h3m_top + h3m_scale_y * (float)bounds[2];
	float ascent = 0.0f, descent = 0.0f, shadow[4];
	long n, start, line;

	if (argb[0] <= 0.0f || !source[0] || !posix_ui_font_metrics(POSIX_UI_FONT_MENU, h3lu_face_pixels(size), &ascent, &descent))
		return;
	for (n = 0; source[n] && n < (long)NUMBEROF(text) - 1; n++)
		text[n] = capitals && source[n] >= 'a' && source[n] <= 'z' ? (wchar_t)(source[n] - 'a' + 'A') : source[n];
	text[n] = 0;
	shadow[0] = argb[0] * 0.75f;
	shadow[1] = shadow[2] = shadow[3] = 0.0f;
	for (start = 0, line = 0; start < n; line++)
	{
		long end, k, last_space = NONE;
		float baseline = top + (float)line * (ascent + descent) + ascent;

		for (k = start; k < n && text[k] != '\n'; k++)
			;
		end = k;
		if (wrapped)
		{
			for (k = start; k < end; k++)
			{
				if (text[k] == ' ')
					last_space = k;
				if (k > start && h3lu_face_measure(size, text + start, k - start + 1) > width)
				{
					end = last_space != NONE && last_space > start ? last_space : k;
					break;
				}
			}
		}
		if (baseline - ascent > bottom + 2.0f && line > 0)
			break;
		h3lu_face_run(size, text + start, end - start, left + h3m_scale, baseline + h3m_scale, argb_of(shadow));
		h3lu_face_run(size, text + start, end - start, left, baseline, argb_of(argb));
		start = end;
		if (start < n && text[start] == '\n')
			start++;
		else
			while (start < n && text[start] == ' ')
				start++;
	}
}

#endif

/* the level's picture's name: m_NAME for a multiplayer map, c_NNN (its number) for a mission */
static void h3lu_picture_name(char const *level, char *out, size_t size)
{
	size_t k;

	/* (port: an MCC Workshop map's, <file>@<item id>: its item's own picture - picture_load's w_) */
	if (strchr(level, '@'))
	{
		snprintf(out, size, "w_%s", level);
		return;
	}
	for (k = 0; level[k] >= '0' && level[k] <= '9'; k++)
		;
	if (k > 0 && level[k] == '_')
		snprintf(out, size, "c_%.*s", (int)k, level);
	else
		snprintf(out, size, "m_%s", level);
}

#if H3LU_FACE
#define H3LU_FACE_DRAW h3lu_face_draw
#else
#define H3LU_FACE_DRAW(size, text, bounds, argb, capitals, wrapped) ((void)0)
#endif

boolean h3_loading_level_begin(char const *name)
{
	char picture[64];
	char const *setting = getenv("HALO_H3_LOADING");

	if (h3lu.active)
		return TRUE;
	if ((setting && !atoi(setting)) || !name || !name[0] || !strcasecmp(name, "mainmenu") || !strcasecmp(name, "shared") ||
		!strcasecmp(name, "campaign"))
	{
		return FALSE;
	}
	memset(&h3lu, 0, sizeof(h3lu));
	snprintf(h3lu.name, sizeof(h3lu.name), "%s", name);
	h3lu_picture_name(name, picture, sizeof(picture));
	picture_load(&h3lu.picture, picture);
	{
		unsigned char pixels[4 * 4 * 4];

		memset(pixels, 255, sizeof(pixels));
		h3lu.white = texture_new(4, 4, pixels);
	}
	mapinfo_read(name, h3lu.title, (long)NUMBEROF(h3lu.title), h3lu.description, (long)NUMBEROF(h3lu.description));
	/* (port: an MCC Workshop map's name and description, its item's) */
	if (strchr(name, '@'))
	{
		char title[128], description[400];

		if (halo2_mode_custom_map_text(name, title, (long)sizeof(title), description, (long)sizeof(description)) && title[0])
		{
			wide_from_utf8(h3lu.title, (long)NUMBEROF(h3lu.title), title);
			wide_from_utf8(h3lu.description, (long)NUMBEROF(h3lu.description), description);
		}
	}
	{
		int month, day;

		halo_local_date(&month, &day);
		h3lu.date_egg_day = month == 12 && day == 25;
	}
	h3lu.active = TRUE;
	h3lu.began = system_milliseconds();
	platform_log("h3 loading: %s: the screen up (picture %s%s)", name, picture, h3lu.picture.bitmap ? "" : ": not read");
	return TRUE;
}

boolean h3_loading_active(void)
{
	return h3lu.active;
}

void h3_loading_draw(float progress)
{
	float width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	float height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	float fade, white[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, black[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
	float ink[4] = { 1.0f, 0.80f, 0.86f, 0.94f }, dim[4] = { 0.85f, 0.62f, 0.70f, 0.80f };
	float const nowhere[2] = { 0.0f, 0.0f };
	unsigned long since;
	short bounds[4];
	wchar_t line[64];
	char ascii[32];
	float picture_bottom = (float)H3LU_PICTURE_TOP;
	/* (no Halo 3 fonts in the files: the built-in face's words) */
	boolean face = FALSE;

	if (!h3lu.active || width < 16.0f || height < 16.0f)
		return;
	if (progress > h3lu.progress)
		h3lu.progress = progress > 1.0f ? 1.0f : progress;
	since = system_milliseconds() - h3lu.began;
	fade = since >= H3LU_FADE_MS ? 1.0f : (float)since / (float)H3LU_FADE_MS;
	/* (the frame on the view, as the menus place it) */
	h3m_scale = width / (float)H3M_FRAME_WIDTH < height / (float)H3M_FRAME_HEIGHT ? width / (float)H3M_FRAME_WIDTH : height / (float)H3M_FRAME_HEIGHT;
	h3m_scale_y = h3m_scale;
	h3m_left = 0.5f * (width - h3m_scale * (float)H3M_FRAME_WIDTH);
	h3m_top = 0.5f * (height - h3m_scale * (float)H3M_FRAME_HEIGHT);
	h3m_view_width = width;
	h3m_view_height = height;
	extra_reset();
	/* the ground: black over the whole view */
	if (h3lu.white)
		quad_draw(h3lu.white, 0.0f, 0.0f, width, height, 0.0f, 0.0f, 1.0f, 1.0f, argb_of(black), 0);
	white[0] = ink[0] = dim[0] = fade;
#if H3LU_FACE
	face = !h3_font_ready() && h3lu_face_make();
#endif
	/* the level's name over its picture */
	if (h3lu.title[0])
	{
		bounds[0] = (short)(H3LU_PICTURE_TOP - 52), bounds[1] = (short)((H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2);
		bounds[2] = (short)(H3LU_PICTURE_TOP - 6), bounds[3] = (short)((H3M_FRAME_WIDTH + H3LU_PICTURE_WIDTH) / 2);
		if (face)
			H3LU_FACE_DRAW(0, h3lu.title, bounds, white, TRUE, FALSE);
		else
			text_draw(h3lu.title, bounds, nowhere, white, FLAG(3) | FLAG(6) | FLAG(18), 2);
	}
	/* the picture, as wide as the column, its own shape */
	if (h3lu.picture.bitmap && h3lu.picture.width > 0)
	{
		float x0 = (float)(H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2.0f, high = (float)H3LU_PICTURE_WIDTH * (float)h3lu.picture.height /
			(float)h3lu.picture.width;

		quad_draw(h3lu.picture.bitmap, h3m_left + h3m_scale * x0, h3m_top + h3m_scale_y * (float)H3LU_PICTURE_TOP,
			h3m_left + h3m_scale * (x0 + (float)H3LU_PICTURE_WIDTH), h3m_top + h3m_scale_y * ((float)H3LU_PICTURE_TOP + high), 0.0f, 0.0f,
			(float)h3lu.picture.width / (float)h3lu.picture.texture_width, (float)h3lu.picture.height / (float)h3lu.picture.texture_height,
			argb_of(white), 0);
		picture_bottom += high;
	}
	/* its description under it */
	if (h3lu.description[0])
	{
		bounds[0] = (short)(picture_bottom + 10.0f), bounds[1] = (short)((H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2);
		bounds[2] = (short)(picture_bottom + 100.0f), bounds[3] = (short)((H3M_FRAME_WIDTH + H3LU_PICTURE_WIDTH) / 2);
		if (face)
			H3LU_FACE_DRAW(1, h3lu.description, bounds, ink, FALSE, TRUE);
		else
			text_draw(h3lu.description, bounds, nowhere, ink, FLAG(3), 1);
	}
	/* (December 25: both sticks clicked in, the birthday line over the level's name) */
	if (h3lu.date_egg_day && !h3lu.date_egg_shown && halo_stick_clicks_held())
	{
		h3lu.date_egg_shown = TRUE;
		platform_log("h3 loading: %s: both sticks on December 25", h3lu.name);
	}
	if (h3lu.date_egg_shown)
	{
		long k;

		for (k = 0; k < (long)NUMBEROF(line) - 1 && h3lu_date_egg_line[k]; k++)
			line[k] = h3lu_date_egg_line[k];
		line[k] = 0;
		bounds[0] = (short)(H3LU_PICTURE_TOP - 110), bounds[1] = (short)((H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2);
		bounds[2] = (short)(H3LU_PICTURE_TOP - 64), bounds[3] = (short)((H3M_FRAME_WIDTH + H3LU_PICTURE_WIDTH) / 2);
		if (face)
			H3LU_FACE_DRAW(0, line, bounds, white, FALSE, FALSE);
		else
			text_draw(line, bounds, nowhere, white, FLAG(3) | FLAG(18), 2);
	}
	/* the progress, as the lobby's status line has it */
	snprintf(ascii, sizeof(ascii), "Loading... %d%%", (int)(h3lu.progress * 100.0f + 0.5f) > 100 ? 100 : (int)(h3lu.progress * 100.0f));
	wide_from_ascii(line, (long)NUMBEROF(line), ascii);
	bounds[0] = (short)(H3M_FRAME_HEIGHT - 90), bounds[1] = (short)((H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2);
	bounds[2] = (short)(H3M_FRAME_HEIGHT - 60), bounds[3] = (short)((H3M_FRAME_WIDTH + H3LU_PICTURE_WIDTH) / 2);
	if (face)
		H3LU_FACE_DRAW(1, line, bounds, dim, FALSE, FALSE);
	else
		text_draw(line, bounds, nowhere, dim, FLAG(3) | FLAG(18), 1);
	extra_reset();
}

void h3_loading_end(void)
{
	if (!h3lu.active)
		return;
	h3lu.active = FALSE;
	h3lu_let_go();
	platform_log("h3 loading: %s: up %lu ms, let go", h3lu.name, system_milliseconds() - h3lu.began);
}

void h3_loading_level_gone(char const *name)
{
	if (h3lu.active && name && !strcasecmp(name, h3lu.name))
		h3_loading_end();
}
