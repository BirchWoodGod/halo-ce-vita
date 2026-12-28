/*
MENU_PICTURES.C

The pictures of the Chupathingy menus' screens drawn on the overlay
(menu_screens.c and the screens in its table): a bitmap of the game's by its
tag's name, ui.map's (the alert box, the list items, the Halo logo) or the
menus' own (menu_tags.c's, from port/assets/menus: the titles, the redraws),
drawn as the overlay's art (ui_overlay_art). The menus' own are drawn from
their PNGs, so they are as sharp as the window; ui.map's at their own size.

A picture is decoded the first time it is drawn and kept by the overlay
under a key of its own (its pixels too, when the atlas needs the room for
another screen's: ui_overlay_art_fresh_screen); a map loaded (other tags)
or the titles' font changed lets them all go. A row's picture of two (as it is and lit) has the
other decoded with it, so that moving to another row draws one already
there (#2811).
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "cache/texture_cache.h"
#include "tag_files/tag_groups.h"
#include "rasterizer/rasterizer_text.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_menu_screens.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

void platform_log(char const *format, ...);
int hud_hires_title_font_cyborg(void);
real_argb_color get_ui_argb_white(void);
boolean pc_menu_button_key_cap(long bitmap_tag_index, short x0, short y0, short x1, short y1, float alpha);
boolean pc_menu_frame_placement(struct bitmap_data const *bitmap, short *x, short *y, short *width, short *height,
	short *texel_y);

enum
{
	MAXIMUM_PICTURES = 192,
};

static struct
{
	short count;
	/* (the titles' font when they were decoded) */
	int cyborg;
	/* decoding a picture without drawing it, and whether one was decoded
	(bitmap_part) */
	boolean loading, decoded;
	struct
	{
		long tag;
		short index;
		/* (another map's bitmap at the same tag index: they all go) */
		void const *bitmap;
	} pictures[MAXIMUM_PICTURES];
} menu_pictures;

static struct bitmap_data *picture_bitmap(
	char const *name,
	short index)
{
	long tag = tag_loaded(BITMAP_GROUP_TAG, name);
	struct bitmap_group *group;

	if (tag == NONE || index < 0)
		return NULL;
	group = bitmap_group_get(tag);
	if (!group || index >= group->bitmaps.count)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&group->bitmaps, index, struct bitmap_data);
}

static void forget(
	void)
{
	menu_pictures.count = 0;
	ui_overlay_art_forget();
}

/* the overlay's key for the picture (0: none left) */
static int picture_key(
	long tag,
	short index,
	void const *bitmap)
{
	short picture;
	int cyborg = hud_hires_title_font_cyborg();

	if (cyborg != menu_pictures.cyborg)
	{
		menu_pictures.cyborg = cyborg;
		forget();
	}
	for (picture = 0; picture < menu_pictures.count; picture++)
	{
		if (menu_pictures.pictures[picture].tag == tag && menu_pictures.pictures[picture].index == index)
		{
			if (menu_pictures.pictures[picture].bitmap == bitmap)
				return picture + 1;
			forget();
			break;
		}
	}
	if (menu_pictures.count >= MAXIMUM_PICTURES)
		forget();
	picture = menu_pictures.count++;
	menu_pictures.pictures[picture].tag = tag;
	menu_pictures.pictures[picture].index = index;
	menu_pictures.pictures[picture].bitmap = bitmap;
	return picture + 1;
}

static boolean bitmap_part(
	struct bitmap_data *bitmap,
	long tag,
	short index,
	float u0,
	float v0,
	float u1,
	float v1,
	float x,
	float y,
	float width,
	float height,
	unsigned int color);

boolean menu_picture_part(
	char const *name,
	short index,
	float u0,
	float v0,
	float u1,
	float v1,
	float x,
	float y,
	float width,
	float height,
	unsigned int color)
{
	struct bitmap_data *bitmap = picture_bitmap(name, index);

	if (!bitmap)
	{
		static char missing[8][128];
		static short missing_count;
		short known;

		for (known = 0; known < missing_count && strcmp(missing[known], name); known++)
			;
		if (known == missing_count && missing_count < 8)
		{
			snprintf(missing[missing_count++], sizeof(missing[0]), "%s", name);
			platform_log("menus: no bitmap %s (picture %d) for the overlay", name, index);
		}
		return FALSE;
	}
	return bitmap_part(bitmap, tag_loaded(BITMAP_GROUP_TAG, name), index, u0, v0, u1, v1, x, y, width, height, color);
}

/* (a bitmap of the menus' own picture lists, past ui.map's tags: a key of
its own, apart from every tag's) */
#define BITMAP_OF_ITS_OWN 0x7FFE0000L

boolean menu_picture_bitmap(
	struct bitmap_data *bitmap,
	short key,
	short art_width,
	short art_height,
	float x,
	float y,
	float width,
	float height,
	unsigned int color)
{
	if (!bitmap || bitmap->width <= 0 || bitmap->height <= 0)
		return FALSE;
	return bitmap_part(bitmap, BITMAP_OF_ITS_OWN, key, 0.0f, 0.0f, MIN(1.0f, (float)art_width / bitmap->width),
		MIN(1.0f, (float)art_height / bitmap->height), x, y, width, height, color);
}

static boolean bitmap_part(
	struct bitmap_data *bitmap,
	long tag,
	short index,
	float u0,
	float v0,
	float u1,
	float v1,
	float x,
	float y,
	float width,
	float height,
	unsigned int color)
{
	void const *texture;
	int key, kind, texture_width = 0, texture_height = 0;

	key = picture_key(tag, index, bitmap);
	if (width <= 0.0f)
		width = (float)bitmap->width * (u1 - u0);
	if (height <= 0.0f)
		height = (float)bitmap->height * (v1 - v0);
	kind = ui_overlay_art_known(key) ? ui_overlay_art_load(key, NULL, 0.0f, 0.0f) : 0;
	if (!kind)
	{
		/* (the menus' own art has its texture; ui.map's from the cache,
		waited for: a picture still loading was left out of the screen's
		first frames, #2931. Read once, then kept by the overlay) */
		texture = bitmap->hardware_format ? xbox_pointer(bitmap->hardware_format) :
			_texture_cache_bitmap_get_hardware_format(bitmap, TRUE, TRUE);
		kind = texture ? ui_overlay_art_load(key, texture, width / MAX(u1 - u0, 0.01f), height / MAX(v1 - v0, 0.01f)) : 0;
		if (!kind)
			return FALSE;
		menu_pictures.decoded = TRUE;
	}
	if (menu_pictures.loading)
		return TRUE;
	/* (a texture of ui.map's is a power of two, its picture the bitmap's
	size at its top left) */
	if (kind == 1 && ui_overlay_art_size(key, &texture_width, &texture_height) && texture_width > 0 &&
		texture_height > 0)
	{
		float across = MIN(1.0f, (float)bitmap->width / (float)texture_width);
		float down = MIN(1.0f, (float)bitmap->height / (float)texture_height);

		u0 *= across;
		u1 *= across;
		v0 *= down;
		v1 *= down;
	}
	return ui_overlay_art_part(key, NULL, 0, 0, u0, v0, u1, v1, x, y, width, height, color) != 0;
}

boolean menu_picture(
	char const *name,
	short index,
	float x,
	float y,
	float width,
	float height,
	unsigned int color)
{
	return menu_picture_part(name, index, 0.0f, 0.0f, 1.0f, 1.0f, x, y, width, height, color);
}

boolean menu_picture_size(
	char const *name,
	short index,
	short *width,
	short *height)
{
	struct bitmap_data *bitmap = picture_bitmap(name, index);

	if (!bitmap)
		return FALSE;
	*width = bitmap->width;
	*height = bitmap->height;
	return TRUE;
}

static boolean picture_in_widget(
	char const *name,
	short index,
	float x0,
	float y0,
	float x1,
	float y1,
	unsigned int color);

boolean menu_picture_in_widget(
	char const *name,
	short index,
	float x0,
	float y0,
	float x1,
	float y1,
	unsigned int color)
{
	boolean drawn;
	long tag;
	struct bitmap_group *group;

	menu_pictures.decoded = FALSE;
	drawn = picture_in_widget(name, index, x0, y0, x1, y1, color);
	/* (a picture of two, a row as it is and lit, decoded just now: the
	other one too, now, rather than on the frame the row is chosen or left.
	Decoding one, and the overlay's art sent to the graphics card again
	after it, took up to 8 ms of that frame, and a slower computer's frame
	ran late: the picture behind the menu jerked, #2811) */
	if (drawn && menu_pictures.decoded && (index == 0 || index == 1) &&
		(tag = tag_loaded(BITMAP_GROUP_TAG, name)) != NONE &&
		(group = bitmap_group_get(tag)) != NULL && group->bitmaps.count == 2)
	{
		menu_pictures.loading = TRUE;
		picture_in_widget(name, (short)(1 - index), x0, y0, x1, y1, color);
		menu_pictures.loading = FALSE;
	}
	return drawn;
}

static boolean picture_in_widget(
	char const *name,
	short index,
	float x0,
	float y0,
	float x1,
	float y1,
	unsigned int color)
{
	struct bitmap_data *bitmap = picture_bitmap(name, index);
	short frame_x, frame_y, frame_width, frame_height, texel_y;
	float across, down;

	if (!bitmap || bitmap->width <= 0 || bitmap->height <= 0)
		return FALSE;
	/* (a frame of ui.map's the menus scale: at their size, from where they
	place it, cut at the widget's bottom and right) */
	if (pc_menu_frame_placement(bitmap, &frame_x, &frame_y, &frame_width, &frame_height, &texel_y) &&
		frame_width > 0 && frame_height > 0)
	{
		x0 += frame_x;
		y0 += frame_y;
		if (x1 <= x0 || y1 <= y0)
			return FALSE;
		across = MIN(1.0f, (x1 - x0) / frame_width);
		down = MIN(1.0f, (y1 - y0) / frame_height);
		return menu_picture_part(name, index, 0.0f, 0.0f, across, down, x0, y0, x1 - x0, y1 - y0, color);
	}
	/* (any other: one to a texel, cut at the widget's bottom and right; a
	widget larger than its picture has it stretched to its bounds, as
	draw_bitmap_in_rect draws it: its texture's coordinates stop at its
	edge, its quad does not) */
	across = MIN(1.0f, (x1 - x0) / bitmap->width);
	down = MIN(1.0f, (y1 - y0) / bitmap->height);
	return menu_picture_part(name, index, 0.0f, 0.0f, across, down, x0, y0, x1 - x0, y1 - y0, color);
}

/* ---------- text, as the menus' text widgets draw theirs

ui_widget.c's text boxes are drawn by draw_unicode_string, each character in
its font tag's cell and the high-res text's glyph centred in it
(rasterizer_text.c): the same layout here, from rasterizer_text_lay_out, and
the same glyphs (ui_overlay_tag_glyph), each after its drop shadow, a unit
down and right, as the font tags' are. */

enum
{
	MENU_TEXT_LENGTH = 512,
};

static struct
{
	real scale, width;
	boolean large;
	boolean shadow;
	/* measuring only: the cells' left and right */
	boolean measuring;
	real left, right;
} menu_text_drawn;

/* (UTF-8 to the game's wide characters; a byte that starts none is taken as
Latin-1) */
static void menu_text_wide(
	char const *text,
	wchar_t *wide,
	long size)
{
	unsigned char const *cursor = (unsigned char const *)text;
	long length = 0;

	while (*cursor && length < size - 1)
	{
		unsigned long code = *cursor++;
		int more = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : code >= 0xC0 ? 1 : 0;

		if (more)
		{
			code &= 0x3F >> more;
			while (more-- && (*cursor & 0xC0) == 0x80)
				code = (code << 6) | (*cursor++ & 0x3F);
		}
		/* (the "\n" of a string as a line's end, "\r\n" to the font tags) */
		if (code == '\n' && length < size - 2 && (!length || wide[length - 1] != '\r'))
			wide[length++] = '\r';
		wide[length++] = (wchar_t)(code > 0xFFFF ? '?' : code);
	}
	wide[length] = 0;
}

static void menu_text_glyph(
	void *context,
	unsigned long code,
	real left,
	real width,
	real baseline,
	unsigned long color)
{
	/* (the game's ARGB to the overlay's RGBA) */
	unsigned int rgba = (unsigned int)((color << 8) | (color >> 24));

	(void)context;
	if (menu_text_drawn.measuring)
	{
		menu_text_drawn.left = MIN(menu_text_drawn.left, left);
		menu_text_drawn.right = MAX(menu_text_drawn.right, left + width);
		return;
	}
	if (menu_text_drawn.shadow)
	{
		ui_overlay_tag_glyph(menu_text_drawn.large, (unsigned int)code, menu_text_drawn.scale, menu_text_drawn.width,
			left + 1.0f, width, baseline + 1.0f, rgba & 0x000000FF);
	}
	ui_overlay_tag_glyph(menu_text_drawn.large, (unsigned int)code, menu_text_drawn.scale, menu_text_drawn.width, left,
		width, baseline, rgba);
}

/* (without the high-res text, display.high_res_text off: the overlay's own
text, as tall as the font tag's lines, a line at a time) */
static void menu_text_fallback(
	struct font_header const *font,
	float x0,
	float y0,
	float x1,
	short justification,
	unsigned int color,
	char const *text)
{
	float line = (float)(font->ascending_height + font->descending_height + font->leading_height);
	float size = (float)(font->ascending_height + font->descending_height);
	int align = justification == 1 ? UI_ALIGN_RIGHT : justification == 2 ? UI_ALIGN_CENTER : UI_ALIGN_LEFT;
	float x = align == UI_ALIGN_RIGHT ? x1 : align == UI_ALIGN_CENTER ? (x0 + x1) * 0.5f : x0;

	while (*text)
	{
		char shown[256];
		size_t length = strcspn(text, "\r\n");

		snprintf(shown, sizeof(shown), "%.*s", (int)MIN(length, sizeof(shown) - 1), text);
		if (shown[0])
			ui_overlay_text(font->ascending_height > 12 ? UI_FONT_MENU : UI_FONT_MENU_SMALL, size, x, y0, align, color,
				shown);
		text += length;
		if (*text == '\r')
			text++;
		if (*text == '\n')
			text++;
		y0 += line;
	}
}

/* the text with a line break in place of each space a line runs out at, as
wide as width in the font (a word wider than a line stays whole, for the
game's wrap to cut); a buffer of its own, until the next call */
static char const *menu_text_wrapped(
	char const *font,
	float width,
	char const *text)
{
	static char wrapped[MENU_TEXT_LENGTH * 2];
	char line[MENU_TEXT_LENGTH * 2];
	size_t length = strlen(text), line_start = 0, index;
	long space = -1;

	if (length >= sizeof(wrapped) || width <= 0.0f)
		return text;
	memcpy(wrapped, text, length + 1);
	for (index = 0; index <= length; index++)
	{
		char character = wrapped[index];

		if (character == '\n' || character == '\r')
		{
			line_start = index + 1;
			space = -1;
			continue;
		}
		if (character != ' ' && character != 0)
			continue;
		/* (the line so far, to this word's end: past the width, it breaks at
		the space before the word) */
		memcpy(line, wrapped + line_start, index - line_start);
		line[index - line_start] = 0;
		if (space >= 0 && menu_text_width(font, line) > width)
		{
			wrapped[space] = '\n';
			line_start = (size_t)space + 1;
			space = -1;
			/* (the word again, from the new line's start) */
			index = line_start - 1;
			continue;
		}
		if (character == ' ')
			space = (long)index;
	}
	return wrapped;
}

boolean menu_text(
	char const *font,
	float x0,
	float y0,
	float x1,
	float y1,
	short justification,
	boolean wrap,
	unsigned int color,
	char const *text)
{
	long font_index = font ? tag_loaded(FONT_GROUP_TAG, font) : NONE;
	real_argb_color argb;
	rectangle2d bounds;
	wchar_t wide[MENU_TEXT_LENGTH];

	if (font_index == NONE || !text || !*text)
		return FALSE;
	/* (wrapped at the spaces: the game's own wrap of a wide string breaks
	where the line runs out, in the middle of a word) */
	if (wrap)
		text = menu_text_wrapped(font, x1 - x0 - 2.0f, text);
	/* (white is the menus' white, as ui_widget.c draws a text box's) */
	if ((color & 0xFFFFFF00) == 0xFFFFFF00)
	{
		real_argb_color white = get_ui_argb_white();

		color = ((unsigned int)(white.red * 255.0f + 0.5f) << 24) | ((unsigned int)(white.green * 255.0f + 0.5f) << 16) |
			((unsigned int)(white.blue * 255.0f + 0.5f) << 8) | (color & 0xFF);
	}
	argb.alpha = (real)(color & 0xFF) / 255.0f;
	argb.red = (real)((color >> 24) & 0xFF) / 255.0f;
	argb.green = (real)((color >> 16) & 0xFF) / 255.0f;
	argb.blue = (real)((color >> 8) & 0xFF) / 255.0f;
	/* (the widgets' bounds are whole units) */
	bounds.x0 = (short)floorf(x0 + 0.5f);
	bounds.y0 = (short)floorf(y0 + 0.5f);
	bounds.x1 = (short)floorf(x1 + 0.5f);
	bounds.y1 = (short)floorf(y1 + 0.5f);
	menu_text_wide(text, wide, MENU_TEXT_LENGTH);
	draw_string_set_draw_mode(font_index, NONE, justification, wrap ? FLAG(0) : 0, &argb);
	menu_text_drawn.shadow = TRUE;
	menu_text_drawn.measuring = FALSE;
	if (rasterizer_text_lay_out(&bounds, wide, menu_text_glyph, NULL, &menu_text_drawn.scale, &menu_text_drawn.width,
		&menu_text_drawn.large))
	{
		return TRUE;
	}
	menu_text_fallback(font_definition_get(font_index), x0, y0, x1, justification, color, text);
	return TRUE;
}

int menu_text_line_count(
	char const *font,
	float width,
	char const *text)
{
	char const *wrapped;
	int lines = 1;

	if (!text || !*text)
		return 0;
	wrapped = menu_text_wrapped(font, width - 2.0f, text);
	for (; *wrapped; wrapped++)
	{
		if (*wrapped == '\n' && wrapped[1])
			lines++;
	}
	return lines;
}

float menu_text_line_height(
	char const *font)
{
	long font_index = font ? tag_loaded(FONT_GROUP_TAG, font) : NONE;
	struct font_header const *header;

	if (font_index == NONE)
		return 0.0f;
	header = font_definition_get(font_index);
	return (float)(header->ascending_height + header->descending_height + header->leading_height);
}

boolean menu_text_at(
	boolean small,
	float x,
	float y,
	float width,
	int align,
	unsigned int color,
	char const *text)
{
	float x0 = align == UI_ALIGN_RIGHT ? x - width : align == UI_ALIGN_CENTER ? x - width * 0.5f : x;

	return menu_text(small ? "ui\\small_ui" : "ui\\large_ui", x0, y, x0 + width, y + 200.0f,
		(short)(align == UI_ALIGN_RIGHT ? 1 : align == UI_ALIGN_CENTER ? 2 : 0), FALSE, color, text);
}

/* where the text's characters start and end, from where it is drawn */
static boolean menu_text_extent(
	char const *font,
	char const *text,
	float *left,
	float *right)
{
	long font_index = font ? tag_loaded(FONT_GROUP_TAG, font) : NONE;
	real_argb_color white = { 1.0f, 1.0f, 1.0f, 1.0f };
	rectangle2d bounds = { 0, 0, 480, 8000 };
	wchar_t wide[MENU_TEXT_LENGTH];

	if (font_index == NONE || !text || !*text)
		return FALSE;
	menu_text_wide(text, wide, MENU_TEXT_LENGTH);
	draw_string_set_draw_mode(font_index, NONE, 0, 0, &white);
	menu_text_drawn.measuring = TRUE;
	menu_text_drawn.left = 32767.0f;
	menu_text_drawn.right = -32767.0f;
	if (!rasterizer_text_lay_out(&bounds, wide, menu_text_glyph, NULL, &menu_text_drawn.scale, &menu_text_drawn.width,
		&menu_text_drawn.large) || menu_text_drawn.right < menu_text_drawn.left)
	{
		menu_text_drawn.measuring = FALSE;
		return FALSE;
	}
	menu_text_drawn.measuring = FALSE;
	*left = menu_text_drawn.left;
	*right = menu_text_drawn.right;
	return TRUE;
}

float menu_text_width(
	char const *font,
	char const *text)
{
	float left, right;

	return menu_text_extent(font, text, &left, &right) ? right - left : 0.0f;
}

float menu_text_end(
	char const *font,
	char const *text)
{
	float left, right;

	return menu_text_extent(font, text, &left, &right) ? right : 0.0f;
}

/* ---------- a widget's pictures and text, as ui_widget.c draws them */

boolean menu_widget_picture(
	struct menu_widget_look const *look,
	short frame,
	float x,
	float y,
	unsigned int color)
{
	short width, height;
	float x0 = look->x0 + x, y0 = look->y0 + y, x1 = look->x1 + x, y1 = look->y1 + y;

	if (!look->bitmap)
		return FALSE;
	/* (a prompt's button: its key cap or the device's button, as menu_tags.c
	draws it in the widget's place) */
	if (pc_menu_button_key_cap(tag_loaded(BITMAP_GROUP_TAG, look->bitmap), (short)x0, (short)y0, (short)x1, (short)y1,
		(float)(color & 0xFF) / 255.0f))
	{
		return TRUE;
	}
	if (!menu_picture_size(look->bitmap, frame, &width, &height) || width <= 0 || height <= 0)
		return FALSE;
	/* (a flat fill over the whole screen, the menus' gradient, at most 16
	texels wide: to the window's sides, stretched, as ui_widget.c widens it) */
	if (look->x0 <= 0 && look->y0 <= 0 && look->x1 >= 640 && look->y1 >= 480 && width <= 16)
	{
		return menu_picture_part(look->bitmap, frame, 0.0f, 0.0f, 1.0f, MIN(1.0f, (y1 - y0) / height), -640.0f, y0,
			1920.0f, MIN(y1 - y0, (float)height), color);
	}
	return menu_picture_in_widget(look->bitmap, frame, x0, y0, x1, y1, color);
}

boolean menu_widget_text(
	struct menu_widget_look const *look,
	float x,
	float y,
	unsigned int color,
	char const *text)
{
	if (!look->font)
		return FALSE;
	return menu_text(look->font, look->x0 + x + look->text_x, look->y0 + y + look->text_y, look->x1 + x, look->y1 + y,
		look->justification, FALSE, color ? color : look->text_color, text ? text : look->text);
}

void menu_widget_arrows(
	struct menu_widget_look const *look,
	float x,
	float y,
	short left_frame,
	short right_frame,
	unsigned int color)
{
	char const *bitmaps[2] = { look->header_bitmap, look->footer_bitmap };
	short const *bounds[2] = { look->header, look->footer };
	short const frames[2] = { left_frame, right_frame };
	short side;

	for (side = 0; side < 2; side++)
	{
		short width, height;
		float across, down;

		if (!bitmaps[side] || frames[side] < 0 || !menu_picture_size(bitmaps[side], frames[side], &width, &height) ||
			width <= 0 || height <= 0)
		{
			continue;
		}
		/* (draw_bitmap_in_rect: the picture from its top left, a texel to a
		unit, cut at the arrow's bounds) */
		across = MIN(1.0f, (float)(bounds[side][2] - bounds[side][0]) / width);
		down = MIN(1.0f, (float)(bounds[side][3] - bounds[side][1]) / height);
		menu_picture_part(bitmaps[side], frames[side], 0.0f, 0.0f, across, down, bounds[side][0] + x,
			bounds[side][1] + y, (float)(bounds[side][2] - bounds[side][0]), (float)(bounds[side][3] - bounds[side][1]),
			color);
	}
}

void menu_widget_draw(
	char const *name,
	float x,
	float y,
	short frame)
{
	struct menu_widget_look look;
	short child;

	if (!pc_menu_widget_look(name, &look))
		return;
	menu_widget_picture(&look, frame, x, y, 0xFFFFFFFF);
	if (look.text[0])
		menu_widget_text(&look, x, y, 0, NULL);
	for (child = 0; child < look.child_count; child++)
	{
		char const *child_name;
		short child_x, child_y;

		if (pc_menu_widget_child(name, child, &child_name, &child_x, &child_y))
			menu_widget_draw(child_name, x + child_x, y + child_y, 0);
	}
}

#endif
