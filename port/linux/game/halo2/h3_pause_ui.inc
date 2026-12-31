/*
H3_PAUSE_UI.INC (h3_forge_ui.c)

Halo 3's pause menu as its tags have it, for h3_pause.c: the level's own
start menu frame (start_menu\start_menu), its GAME pane (game_multiplayer or
game_campaign), its SETTINGS pane and its question box (dialog\dialog), read
by h3_forge_ui.c's reader into a second set of screens. A map with no such
screens, or whose strings are not read (MCC's), has the same menu built here:
the same places, plain panels, the words below.
*/

#include "h3_emblem.h"

#ifdef HALO_GAME_BROWSER
unsigned char *posix_ui_image_decode(const unsigned char *data, int size, int *width, int *height);
void posix_ui_image_free(unsigned char *pixels);
#endif
extern void (*halo_screen_blur_pass)(float x0, float y0, float x1, float y1, int passes);

enum
{
	H3PU_FRAME,
	H3PU_GAME,
	H3PU_SETTINGS,
	H3PU_DIALOG,
	NUMBER_OF_H3PU_SCREENS,
	H3PU_BLUR_PASSES = 4,
	H3PU_BAR_PULSE_MS = 1000,
	H3PU_ROW_HEIGHT = 25,
	/* (the frame's and the panes' corners in the 1152 x 640 frame) */
	H3PU_FRAME_TOP = 58, H3PU_FRAME_LEFT = 177,
	H3PU_PANE_TOP = 99, H3PU_PANE_LEFT = 196,
};

typedef char h3pu_screens_fit[NUMBER_OF_H3PU_SCREENS <= H3FU_MAXIMUM_SCREENS ? 1 : -1];

/* the lists' rows: the pane's group each one shows, its line where the map has none */
static struct { short tab; char const *id, *group, *help; } const h3pu_rows[] =
{
	{ H3_PAUSE_TAB_GAME, "change_teams", "change_teams", "Select a new team to ally yourself with." },
	{ H3_PAUSE_TAB_GAME, "leave_game", "leave_game", "Leave this game." },
	{ H3_PAUSE_TAB_GAME, "end_game", "end_game", "End this game for everyone." },
	{ H3_PAUSE_TAB_GAME, "revert_to_last_save", "revert_to_last_save", "" },
	{ H3_PAUSE_TAB_GAME, "restart_level", "restart_level", "" },
	{ H3_PAUSE_TAB_GAME, "save_and_quit", "save_and_quit", "" },
	{ H3_PAUSE_TAB_SETTINGS, "controls_settings", "controls_settings", "Customize your controls to your personal playing style." },
	{ H3_PAUSE_TAB_SETTINGS, "voice_settings", "voice_settings", "Choose who you hear, and how." },
	{ H3_PAUSE_TAB_SETTINGS, "display_settings", "display_settings", "Customize how the game is shown." },
	/* (a Forge game's: CAMERA SETTINGS and its rows) */
	{ H3_PAUSE_TAB_SETTINGS, "camera_settings", "", "Customize how the camera moves in Forge." },
	{ H3_PAUSE_TAB_SETTINGS, "camera_panning", "", "Hold the right stick, or click it on and off, to keep the camera level." },
	{ H3_PAUSE_TAB_SETTINGS, "camera_speed", "", "How fast the camera flies." },
	{ H3_PAUSE_TAB_SETTINGS, "camera_thrust", "", "How much the left trigger speeds the camera up." },
};

/* the menu's words by their string ids' names: the map's own where it has them, else these */
static struct { char const *id, *words; } const h3pu_words[] =
{
	{ "game", "GAME" }, { "settings", "SETTINGS" },
	{ "change_teams", "CHANGE TEAMS" }, { "leave_game", "LEAVE GAME" }, { "end_game", "END GAME" },
	{ "revert_to_last_save", "REVERT TO LAST SAVE" }, { "restart_level", "RESTART MISSION" }, { "save_and_quit", "SAVE AND QUIT" },
	{ "controls_settings", "GAME CONTROLS" }, { "voice_settings", "VOICE COMMUNICATION" }, { "display_settings", "SCREEN SETTINGS" },
	{ "camera_settings", "CAMERA SETTINGS" }, { "camera_panning", "CAMERA PANNING" }, { "camera_speed", "CAMERA SPEED" },
	{ "camera_thrust", "CAMERA THRUST" }, { "camera_panning_hold", "HOLD" }, { "camera_panning_toggle", "TOGGLE" },
	{ "camera_speed_slow", "SLOW" }, { "camera_speed_normal", "NORMAL" }, { "camera_speed_fast", "FAST" },
	{ "camera_speed_very_fast", "VERY FAST" }, { "camera_thrust_slow", "SLOW" }, { "camera_thrust_normal", "NORMAL" },
	{ "camera_thrust_fast", "FAST" },
	{ "in_match_leave_game_one_profile_title", "ARE YOU SURE?" }, { "in_game_end_game_title", "END GAME?" },
	{ "in_campaign_revert_to_last_save_title", "ARE YOU SURE?" }, { "in_campaign_restart_level_title", "ARE YOU SURE?" },
	{ "in_campaign_save_and_quit_title", "SAVE AND QUIT?" }, { "global_yes", "Yes" }, { "global_no", "No" },
	{ "in_match_leave_game_one_profile", "Are you sure you want to leave the game?" },
	{ "in_game_end_game", "Are you sure you want to end this game?" },
	{ "in_campaign_revert_to_last_save", "Return to the last save?" },
	{ "in_campaign_restart_level", "Restart the mission?" },
	{ "in_campaign_save_and_quit", "Save and quit?" },
};

static struct
{
	boolean campaign;
	/* the level's picture (maps\images\<map>.blf) */
	struct bitmap_data *picture;
	float picture_u, picture_v;
	char words[NUMBEROF(h3pu_words)][160];
	short words_from[NUMBEROF(h3pu_words)];
	/* the drawing's view, in pixels */
	float width, height;
	/* how far the pass's own space is right of the screen's left edge (the report's: h3_report_ui.inc) */
	float shift;
	/* the player's emblem (h3_emblem.h) as made for its six numbers: tried, and its texture (NULL: the files make none) */
	boolean emblem_tried;
	unsigned char emblem_numbers[6];
	struct bitmap_data *emblem;
} h3pu;

/* the level's English strings read through its cache, where the map's own reader takes none (MCC's maps): the
menu's words, help lines and button keys then come from the map as on the 360's files. Used in h3fs's place while the
menu is read and drawn; none read with HALO_H3_PAUSE_CACHE_STRINGS=0 */
static __typeof__(h3fs_sets[0]) h3pu_strings;
static boolean h3pu_strings_used;

static void h3pu_strings_read(struct h3_cache *cache)
{
	unsigned long id, size = 0, at = 0;
	char const *text, *setting = getenv("HALO_H3_PAUSE_CACHE_STRINGS");
	long count, i;

	free(h3pu_strings.strings);
	free(h3pu_strings.string_data);
	memset(&h3pu_strings, 0, sizeof(h3pu_strings));
	h3pu_strings_used = FALSE;
	if (!cache || (setting && !atoi(setting)))
		return;
	for (count = 0; count < 65536 && (text = h3_cache_locale_text_at(cache, count, NULL)) != NULL; count++)
		size += (unsigned long)strlen(text) + 1;
	if (count <= 0 || !(h3pu_strings.strings = calloc((size_t)count, sizeof(*h3pu_strings.strings))) ||
		!(h3pu_strings.string_data = malloc(size + 1)))
	{
		free(h3pu_strings.strings);
		h3pu_strings.strings = NULL;
		return;
	}
	for (i = 0; i < count && (text = h3_cache_locale_text_at(cache, i, &id)) != NULL; i++)
	{
		size_t length = strlen(text) + 1;

		memcpy(h3pu_strings.string_data + at, text, length);
		h3pu_strings.strings[i].id = id;
		h3pu_strings.strings[i].offset = at;
		at += (unsigned long)length;
	}
	h3pu_strings.string_data[at] = 0;
	h3pu_strings.string_data_size = at;
	h3pu_strings.string_count = i;
	/* (as h3fs_load would leave it for this level: not read again while in use) */
	h3pu_strings.tried = TRUE;
	h3pu_strings.scenario_index = global_scenario_index;
	h3pu_strings.generation = halo_map_generation;
	h3pu_strings_used = i > 0;
}

/* ---------- private code: the load */

static void h3pu_picture_read(char const *name)
{
#ifdef HALO_GAME_BROWSER
	char path[512];
	unsigned char header[0x44], *data = NULL, *rgba = NULL, *bgra;
	unsigned long size;
	FILE *file;
	int w = 0, h = 0;
	/* (a mission's picture by its number, c_010.blf; a multiplayer map's m_guardian.blf) */
	boolean mission = name[0] >= '0' && name[0] <= '9' && name[1] >= '0' && name[1] <= '9' && name[2] >= '0' && name[2] <= '9';

	snprintf(path, sizeof(path), "%simages\\%s%.*s.blf", h3_maps_directory_of(name), mission ? "c_" : "m_", mission ? 3 : 64, name);
	if (!(file = fopen(path, "rb")))
		return;
	/* (a JPEG in its "mapi" chunk: size at 0x40, data at 0x44) */
	if (fread(header, 1, sizeof(header), file) == sizeof(header) && !memcmp(header + 0x30, "mapi", 4) && (size = be32(header + 0x40)) > 0 &&
		size < (4UL << 20) && (data = malloc(size)) != NULL && fread(data, 1, size, file) == size)
	{
		rgba = posix_ui_image_decode(data, (int)size, &w, &h);
	}
	fclose(file);
	free(data);
	if (rgba && w > 0 && h > 0 && w <= 2048 && h <= 2048)
	{
		long tw = power_of_two(w), th = power_of_two(h), x, y;

		if ((bgra = calloc((size_t)(tw * th), 4)) != NULL)
		{
			for (y = 0; y < h; y++)
			{
				for (x = 0; x < w; x++)
				{
					unsigned char const *in = rgba + 4 * (y * w + x);
					unsigned char *out = bgra + 4 * (y * tw + x);

					out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = 255;
				}
			}
			h3pu.picture = texture_new(tw, th, bgra);
			h3pu.picture_u = (float)w / (float)tw;
			h3pu.picture_v = (float)h / (float)th;
			free(bgra);
		}
	}
	if (rgba)
		posix_ui_image_free(rgba);
#else
	(void)name;
#endif
}

/* the words' strings of the map: of the menu's own screens first (a name as plain as "game" is a string of others
too), else any */
static void h3pu_words_read(struct h3_cache *cache)
{
	long k, i;
	short s;

	for (i = 0; i < h3fs.string_count; i++)
	{
		char const *name = h3_cache_string(cache, h3fs.strings[i].id), *words = h3fs.string_data + h3fs.strings[i].offset;
		boolean own = FALSE;

		if (!name || !words[0] || string_has_token(words))
			continue;
		for (s = 0; s < NUMBER_OF_H3PU_SCREENS; s++)
			own = own || (i >= h3fu.screens[s].string_first && i < h3fu.screens[s].string_first + h3fu.screens[s].string_count);
		for (k = 0; k < (long)NUMBEROF(h3pu_words); k++)
		{
			if (strcmp(h3pu_words[k].id, name))
				continue;
			if (h3pu.words_from[k] < (own ? 2 : 1))
			{
				/* ("end_game" is the dialog's "Yes" too: the panes come first in the map's strings) */
				snprintf(h3pu.words[k], sizeof(h3pu.words[k]), "%s", words);
				h3pu.words_from[k] = (short)(own ? 2 : 1);
			}
		}
	}
}

/* (h3fu_set the pause menu's) */
static void h3pu_load(boolean campaign)
{
	static char const *const names[NUMBER_OF_H3PU_SCREENS] =
	{
		"ui\\halox\\start_menu\\start_menu",
		"ui\\halox\\start_menu\\panes\\game_multiplayer\\start_menu_game_multiplayer",
		"ui\\halox\\start_menu\\panes\\settings\\start_menu_settings",
		"ui\\halox\\dialog\\dialog",
	};
	struct h3_cache *cache;
	struct h3fu_raw raw;
	char why[H3_CACHE_WHY_SIZE], name[64];
	unsigned char *pixels;
	short s, read = 0;

	if (h3fu.tried && h3fu.scenario_index == global_scenario_index && h3fu.generation == halo_map_generation && h3pu.campaign == campaign)
		return;
	h3fu_discard();
	texture_delete(h3pu.picture);
	texture_delete(h3pu.emblem);
	memset(&h3pu, 0, sizeof(h3pu));
	h3pu.campaign = campaign;
	h3fu.tried = TRUE;
	h3fu.scenario_index = global_scenario_index;
	h3fu.generation = halo_map_generation;
	if (!level_map_name(name, sizeof(name)))
		return;
	h3fs_load();
	why[0] = 0;
	cache = getenv("HALO_H3_PAUSE_TAGS") && !atoi(getenv("HALO_H3_PAUSE_TAGS")) ? NULL :
		h3_cache_open(h3_maps_directory_of(name), name, why, sizeof(why));
	h3pu_strings_read(NULL);
	if (cache)
	{
		/* (the legends' string lists from the Xbox 360's map alone, as before: with MCC's the reader is left
		empty and finds nothing - the strings then read through the cache) */
		memset(&raw, 0, sizeof(raw));
		if (h3_cache_is_x360(cache))
			raw.cache = cache;
		if (!h3fs.string_count)
			h3pu_strings_read(cache);
		if (h3pu_strings_used)
		{
			h3fs_set = &h3pu_strings;
			unic_cache = cache;
		}
		colors_read(cache);
		for (s = 0; s < NUMBER_OF_H3PU_SCREENS; s++)
		{
			char const *screen = s == H3PU_GAME && campaign ?
				"ui\\halox\\start_menu\\panes\\game_campaign\\start_menu_game_campaign" : names[s];
			long tag = h3_cache_find_tag(cache, 'scn3', screen);

			if (tag != NONE)
				screen_read(cache, &raw, tag, &h3fu.screens[s], 0);
			read = (short)(read + (h3fu.screens[s].read ? 1 : 0));
		}
		h3pu_words_read(cache);
		textures_read(cache);
		h3fs_set = &h3fs_sets[0];
		unic_cache = NULL;
		raw_close(&raw);
		h3_cache_close(cache);
	}
	/* (its pixels in the heap: an address a texture's 32-bit field holds) */
	if ((pixels = malloc(4 * 4 * 4)) != NULL)
	{
		memset(pixels, 255, 4 * 4 * 4);
		h3fu.white = texture_new(4, 4, pixels);
		free(pixels);
	}
	h3pu_picture_read(name);
	h3fu.loaded = h3fu.white != NULL;
	platform_log("h3 pause: %s: %d of %d of Halo 3's screens read, %ld textures, %ld strings%s%s%s", name, (int)read, (int)NUMBER_OF_H3PU_SCREENS,
		h3fu.texture_count, h3pu_strings_used ? h3pu_strings.string_count : h3fs.string_count, h3pu_strings_used ? " (through its cache)" : "",
		why[0] ? ": " : "", why);
}

/* the player's emblem, made from the files' emblem sheets by h3_emblem.c (the front end's rule: the icon's three masks
in the emblem's colours over its field, cut to the background's shape): from the files' mainmenu.map where there is one
(a 360 level's sheet has no pixels of its own), else the level's map (MCC's files, which have no mainmenu.map). Made
once for each emblem, let go with the level */
static struct bitmap_data *h3pu_emblem(unsigned char const *numbers)
{
	struct h3_cache *cache;
	char name[64], why[H3_CACHE_WHY_SIZE];
	unsigned long palette[H3_EMBLEM_PALETTE], side = 0, n, i;
	long palette_count = 0;
	unsigned char *rgba = NULL, *bgra;

	if (h3pu.emblem_tried && !memcmp(h3pu.emblem_numbers, numbers, sizeof(h3pu.emblem_numbers)))
		return h3pu.emblem;
	texture_delete(h3pu.emblem);
	h3pu.emblem = NULL;
	h3pu.emblem_tried = TRUE;
	memcpy(h3pu.emblem_numbers, numbers, sizeof(h3pu.emblem_numbers));
	for (i = 0; i < 2 && !rgba; i++)
	{
		if (i == 0)
			snprintf(name, sizeof(name), "mainmenu");
		else if (!level_map_name(name, sizeof(name)))
			break;
		if (!(cache = h3_cache_open(h3_maps_directory_of(name), name, why, sizeof(why))))
			continue;
		if (palette_count <= 0)
			palette_count = h3_emblem_palette(cache, palette, H3_EMBLEM_PALETTE);
		rgba = h3_emblem_rgba(cache, numbers, palette, palette_count, &side);
		h3_cache_close(cache);
	}
	if (!rgba)
		return NULL;
	n = side * side;
	if ((bgra = malloc(4 * (size_t)n)) != NULL)
	{
		for (i = 0; i < n; i++)
		{
			unsigned char const *in = rgba + 4 * i;
			unsigned char *out = bgra + 4 * i;

			out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = in[3];
			if (ui_linear())
				ui_linear_texel(out);
		}
		h3pu.emblem = texture_new((long)side, (long)side, bgra);
		free(bgra);
	}
	h3_emblem_free(rgba);
	return h3pu.emblem;
}

/* ---------- private code: the drawing */

/* a widget's rectangle on the view: one that reaches the frame's edges reaches the view's, a
wider or taller one than Halo 3's 16:9 */
static void h3pu_rectangle(short const *bounds, float *x0, float *y0, float *x1, float *y1)
{
	*x0 = bounds[1] <= 0 ? -h3pu.shift : h3fu_left + h3fu_scale * (float)bounds[1];
	*x1 = bounds[3] >= H3FU_FRAME_WIDTH - 1 ? h3pu.width - h3pu.shift : h3fu_left + h3fu_scale * (float)bounds[3];
	*y0 = bounds[0] <= 0 ? 0.0f : h3fu_top + h3fu_scale * (float)bounds[0];
	*y1 = bounds[2] >= H3FU_FRAME_HEIGHT - 1 ? h3pu.height : h3fu_top + h3fu_scale * (float)bounds[2];
}

/* the mouse's targets (h3_menu_pointer.h): the tabs, the rows, the question's answers, in the view's units; h3_pause.c
reads them (h3_pause_ui_pointer) */
static struct h3_pointer h3pu_pointer;

static void h3pu_target(short kind, long value, float top, float left, float bottom, float right)
{
	h3_pointer_add(&h3pu_pointer, kind, value, h3fu_left + h3fu_scale * left, h3fu_top + h3fu_scale * top, h3fu_left + h3fu_scale * right,
		h3fu_top + h3fu_scale * bottom);
}

static void h3pu_blur(short const *bounds)
{
	float x0, y0, x1, y1;

	if (!halo_screen_blur_pass)
		return;
	h3pu_rectangle(bounds, &x0, &y0, &x1, &y1);
	/* (the pass takes the rows bottom up) */
	halo_screen_blur_pass((x0 + h3pu.shift) / h3pu.width, 1.0f - y1 / h3pu.height, (x1 + h3pu.shift) / h3pu.width, 1.0f - y0 / h3pu.height, H3PU_BLUR_PASSES);
}

static void h3pu_plain(short top, short left, short bottom, short right, float alpha, float red, float green, float blue)
{
	float argb[4] = { alpha, red, green, blue }, x0, y0, x1, y1;
	short bounds[4] = { top, left, bottom, right };

	h3pu_rectangle(bounds, &x0, &y0, &x1, &y1);
	quad_draw(h3fu.white, x0, y0, x1, y1, 0.0f, 0.0f, 1.0f, 1.0f, argb_of(argb), 0);
}

/* the group a pane shows for the row in focus: its own ("leave_game") */
static char const *h3pu_group(struct h3_pause_ui_view const *view)
{
	long k;

	if (view->focus >= 0 && view->focus < view->row_count)
		for (k = 0; k < (long)NUMBEROF(h3pu_rows); k++)
			if (h3pu_rows[k].tab == view->tab && !strcmp(h3pu_rows[k].id, view->ids[view->focus]))
				return h3pu_rows[k].group;
	return "";
}

/* a screen's bitmaps, by their depths; shown the hidden group drawn too; the player's emblem (NULL none) in its place */
static void h3pu_bitmaps_draw(struct h3fu_screen const *screen, char const *shown, unsigned long player_color, struct bitmap_data *emblem)
{
	struct h3fu_bitmap const *order[H3FU_MAXIMUM_BITMAPS];
	short count = 0, k;

	for (k = 0; k < screen->bitmap_count; k++)
	{
		struct h3fu_bitmap const *b = &screen->bitmaps[k];

		if (b->group[0] != '~' || (shown[0] && !strcmp(b->group + 1, shown)))
			order[count++] = b;
	}
	qsort((void *)order, (size_t)count, sizeof(order[0]), depth_compare);
	for (k = 0; k < count; k++)
	{
		struct h3fu_bitmap b = *order[k];
		float argb[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		if (!strcmp(b.name, "map_image"))
		{
			if (h3pu.picture && b.bounds[3] > b.bounds[1])
			{
				quad_draw(h3pu.picture, h3fu_left + h3fu_scale * (float)b.bounds[1], h3fu_top + h3fu_scale * (float)b.bounds[0],
					h3fu_left + h3fu_scale * (float)b.bounds[3], h3fu_top + h3fu_scale * (float)b.bounds[2],
					0.0f, 0.0f, h3pu.picture_u, h3pu.picture_v, 0xFFFFFFFF, 0);
			}
			continue;
		}
		/* (the player's emblem: the widget's bitmap is a sheet of masks the game colours, so the emblem made from the
		emblem sheets is drawn in its place instead) */
		if (!strcmp(b.name, "emblem"))
		{
			if (emblem && b.bounds[3] > b.bounds[1] && b.bounds[2] > b.bounds[0])
			{
				quad_draw(emblem, h3fu_left + h3fu_scale * (float)b.bounds[1], h3fu_top + h3fu_scale * (float)b.bounds[0],
					h3fu_left + h3fu_scale * (float)b.bounds[3], h3fu_top + h3fu_scale * (float)b.bounds[2], 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFF, 0);
			}
			continue;
		}
		if (!strcmp(b.name, "base_color"))
		{
			int c;

			for (c = 0; c < 3; c++)
			{
				float v = (float)((player_color >> (16 - 8 * c)) & 0xFF) / 255.0f;

				argb[c + 1] = ui_linear() ? v * v : v;
			}
		}
		if (b.flags & FLAG(4))
		{
			h3pu_blur(b.bounds);
			argb[0] = 0.5f;
		}
		/* (a hidden group's picture without a place: the pane's column) */
		if (b.group[0] == '~' && b.bounds[2] == b.bounds[0] && b.bounds[3] == b.bounds[1])
		{
			bitmap_draw(&b, (float)b.bounds[0] + 70.0f, (float)b.bounds[1] + 323.0f, argb, 0.0f);
			continue;
		}
		if (b.bounds[3] >= H3FU_FRAME_WIDTH - 1 && !b.shader)
		{
			struct h3fu_texture const *texture = texture_of(b.tag);
			float x0, y0, x1, y1, rect[4] = { 0.0f, 1.0f, 0.0f, 1.0f };

			if (!texture)
				continue;
			if (b.sequence >= 0 && b.sequence < texture->sequence_count)
				memcpy(rect, texture->sequences[b.sequence], sizeof(rect));
			h3pu_rectangle(b.bounds, &x0, &y0, &x1, &y1);
			quad_draw(texture->bitmap, x0, y0, x1, y1, rect[0] * (float)texture->width / (float)texture->texture_width,
				rect[2] * (float)texture->height / (float)texture->texture_height, rect[1] * (float)texture->width / (float)texture->texture_width,
				rect[3] * (float)texture->height / (float)texture->texture_height, argb_of(argb), blend_function_of(b.blend));
			continue;
		}
		bitmap_draw(&b, (float)b.bounds[0], (float)b.bounds[1], argb, 0.0f);
	}
}

static boolean h3pu_group_text(struct h3fu_text const *t, char const *shown)
{
	return t->group[0] != '~' || (shown[0] && !strcmp(t->group + 1, shown));
}

/* a pane's texts but its tabs' names, and the focused row's line */
static boolean h3pu_texts_draw(struct h3fu_screen const *screen, char const *shown)
{
	boolean helped = FALSE;
	short k;

	for (k = 0; k < screen->text_count; k++)
	{
		struct h3fu_text const *t = &screen->texts[k];
		char const *raw = string_raw(screen, t->value);
		wchar_t text[H3FU_TEXT];
		short bounds[4];
		float argb[4];

		if (!h3pu_group_text(t, shown) || !strncmp(t->group, "top_menu", 8) || !raw || string_has_token(raw))
			continue;
		/* (the campaign's objectives are not known here: nor their heading) */
		if (!strcmp(t->name, "mission_objectives"))
			continue;
		memcpy(bounds, t->bounds, sizeof(bounds));
		if (bounds[2] <= bounds[0] || bounds[3] <= bounds[1])
		{
			/* (a settings row's line, placed by its template: under the picture) */
			if (t->group[0] != '~')
				continue;
			bounds[0] = (short)(screen->origin[0] + 256), bounds[1] = (short)(screen->origin[1] + 331);
			bounds[2] = (short)(screen->origin[0] + 470), bounds[3] = (short)(screen->origin[1] + 789);
		}
		text_color(t, 1.0f, argb);
		wide_from_utf8(text, H3FU_TEXT, raw);
		text_draw(text, bounds, argb, t->group[0] == '~' ? (t->flags & ~(FLAG(4) | FLAG(18))) | FLAG(3) : t->flags, t->font == 0 ? 1 : t->font);
		helped = helped || t->group[0] == '~';
	}
	return helped;
}

static float const h3pu_lit[4] = { 1.0f, 0.83f, 0.83f, 0.83f };
static float const h3pu_ice[4] = { 1.0f, 0.33f, 0.47f, 0.68f };
static float const h3pu_dim[4] = { 1.0f, 0.15f, 0.17f, 0.24f };

/* a row's bar: the skin's, or Halo 3's orange run out to the right */
static void h3pu_bar_draw(struct h3fu_list const *list, float top, float left, float width)
{
	/* (the bar brightens and dims, Halo 3's focus animation) */
	float orange[4] = { 0.62f + 0.16f * sinf((float)(system_milliseconds() % H3PU_BAR_PULSE_MS) * (6.2831853f / (float)H3PU_BAR_PULSE_MS)), 1.0f, 1.0f, 1.0f };
	short k, drawn = 0;

	for (k = 0; list && k < list->skin_bitmap_count; k++)
	{
		struct h3fu_bitmap const *b = &list->skin_bitmaps[k];

		if (!texture_of(b->tag))
			continue;
		bitmap_draw(b, top + (float)b->bounds[0], left + (float)b->bounds[1], orange, 0.0f);
		drawn++;
	}
	if (!drawn)
		h3pu_plain((short)top, (short)(left - 20.0f), (short)(top + H3PU_ROW_HEIGHT), (short)(left - 20.0f + width), 0.8f, 0.20f, 0.08f, 0.03f);
}

static struct h3fu_list const *h3pu_list(struct h3fu_screen const *screen, char const *name)
{
	short k;

	for (k = 0; screen->read && k < screen->list_count; k++)
		if (!strcmp(screen->lists[k].name, name))
			return &screen->lists[k];
	return NULL;
}

static void h3pu_row_draw(struct h3fu_list const *list, float top, float left, float width, char const *words, char const *value,
	boolean focused)
{
	struct h3fu_text const *t = list && list->skin_text_count > 0 ? &list->skin_texts[0] : NULL;
	short bounds[4];

	if (focused)
		h3pu_bar_draw(list, top, left, width);
	bounds[0] = (short)(top + (t ? t->bounds[0] : 2)), bounds[1] = (short)(left + (t ? t->bounds[1] : 0));
	bounds[2] = (short)(top + (t ? t->bounds[2] : 35)), bounds[3] = (short)(left + (t ? t->bounds[3] : 391));
	/* (within the bar: this engine's font, MCC's, ran past it into the pane's picture) */
	{
		short right = list ? list_bar_right(list) : 0;

		right = right > 0 ? (short)(left + right - 4) : (short)(left - 20.0f + width - 4.0f);
		if (bounds[3] > right && right > bounds[1] + 8)
			bounds[3] = right;
	}
	/* (the row's bar - the skin's, else this menu's -, for words drawn in this engine's font: engine_text_draw) */
	{
		struct h3fu_bitmap const *bar = list && list->skin_bitmap_count > 0 ? &list->skin_bitmaps[0] : NULL;
		float bar_top = top + (bar && bar->bounds[2] > bar->bounds[0] ? (float)bar->bounds[0] : 0.0f);
		float bar_high = bar && bar->bounds[2] > bar->bounds[0] ? (float)(bar->bounds[2] - bar->bounds[0]) : (float)H3PU_ROW_HEIGHT;

		engine_row_bar[0] = h3fu_top + h3fu_scale * bar_top;
		engine_row_bar[1] = h3fu_scale * bar_high;
	}
	text_draw_ascii(words, bounds, focused ? h3pu_lit : h3pu_ice, (t ? t->flags : FLAG(3)) | FLAG(18), t ? t->font : 1);
	/* (a setting's value: at the row's right, inside its bar) */
	if (value && value[0])
	{
		bounds[1] = (short)(left + width * 0.5f), bounds[3] = (short)(left + width - 8.0f);
		text_draw_ascii(value, bounds, focused ? h3pu_lit : h3pu_ice, FLAG(4) | FLAG(18), t ? t->font : 1);
	}
	engine_row_bar[1] = 0.0f;
}

/* a legend as the device in use shows it, as the front end's (h3_menu.c legend_keys): the controller's button pictures
as they are; while the prompts show the keyboard's keys, each picture the key that presses it in the menus -
"[Enter] Select   [Esc] Back" -, the HUD's own answer for a button's key (input_abstraction_port_icon_key). The keys
in square brackets where the font has them, else bare. The text itself with nothing to change, else out */
static wchar_t const *h3pu_legend_keys(wchar_t const *text, wchar_t *out, long size, short font)
{
	boolean input_abstraction_port_icon_key(short local_player_index, short icon_type, boolean menus, wchar_t *text, long count);
	int halo_keyboard_prompts(void);
	boolean brackets = !h3_font_ready() || (h3_font_has(font, L'[') && h3_font_has(font, L']'));
	long n = 0, k;

	if (!halo_keyboard_prompts())
		return text;
	for (; *text && n < size - 3; text++)
	{
		wchar_t key[40];

		key[0] = 0;
		if (*text >= 0xE100 && *text <= 0xE103)
			input_abstraction_port_icon_key(0, (short)(*text - 0xE100), TRUE, key, NUMBEROF(key));
		if (!key[0])
		{
			out[n++] = *text;
			continue;
		}
		/* (the key's name between its brackets) */
		if (brackets)
			out[n++] = L'[';
		for (k = 1; key[k] && key[k + 1] && n < size - 2; k++)
			out[n++] = key[k];
		if (brackets)
			out[n++] = L']';
	}
	out[n] = 0;
	return out;
}

static void h3pu_legend_draw(struct h3fu_screen const *screen)
{
	/* (U+E100, U+E101: the A and B buttons in Halo 3's fonts) */
	static wchar_t const words[] = { 0xE100, ' ', 'S', 'e', 'l', 'e', 'c', 't', ' ', ' ', 0xE101, ' ', 'B', 'a', 'c', 'k', 0 };
	short bounds[4] = { 578, 232, 610, 800 };
	int halo_keyboard_prompts(void);
	wchar_t keyed[H3FU_TEXT];

	if (screen->legend_present)
	{
		float argb[4];
		wchar_t text[H3FU_TEXT];
		long n;

		/* (without Halo 3's fonts - MCC's files have no font package - the buttons' pictures, U+E100 to U+E103, come
		from MCC's icon package with our own font's words; their letters, as this menu's own legend has them, where
		that is not there either) */
		for (n = 0; screen->legend_text[n] && n < H3FU_TEXT - 1; n++)
		{
			wchar_t c = screen->legend_text[n];

			text[n] = !h3_font_ready() && c >= 0xE100 && c <= 0xE103 && !h3_font_has(H3_FONT_OURS, c) ? (wchar_t)"ABXY"[c - 0xE100] : c;
		}
		text[n] = 0;
		text_color(&screen->legend, 1.0f, argb);
		/* (the keys' names are longer than the pictures: the line runs on to the frame's right) */
		if (h3pu_legend_keys(screen->legend_text, keyed, NUMBEROF(keyed), screen->legend.font) != screen->legend_text)
		{
			short wide[4];

			memcpy(wide, screen->legend.bounds, sizeof(wide));
			wide[3] = H3FU_FRAME_WIDTH - 1;
			text_draw(keyed, wide, argb, screen->legend.flags | FLAG(3) | FLAG(18), screen->legend.font);
		}
		else
			text_draw(text, screen->legend.bounds, argb, screen->legend.flags | FLAG(3) | FLAG(18), screen->legend.font);
	}
	else if (h3_font_ready() || halo_keyboard_prompts())
		text_draw(h3pu_legend_keys(words, keyed, NUMBEROF(keyed), 1), bounds, h3pu_lit, FLAG(3) | FLAG(18), 1);
	else
		text_draw_ascii("A Select   B Back", bounds, h3pu_lit, FLAG(3) | FLAG(18), 1);
}

static void h3pu_menu_draw(struct h3_pause_ui_view const *view)
{
	struct h3fu_screen const *frame = &h3fu.screens[H3PU_FRAME];
	struct h3fu_screen const *pane = &h3fu.screens[view->tab == H3_PAUSE_TAB_SETTINGS ? H3PU_SETTINGS : H3PU_GAME];
	struct h3fu_list const *list = h3pu_list(pane, "sidebar");
	char const *shown = h3pu_group(view);
	boolean built = !frame->read || !pane->read, helped = FALSE;
	short top = pane->read ? pane->origin[0] : H3PU_PANE_TOP, left = pane->read ? pane->origin[1] : H3PU_PANE_LEFT, k;
	short bounds[4];

	if (!built)
	{
		h3pu_bitmaps_draw(frame, "", view->player_color, view->has_emblem ? h3pu_emblem(view->emblem) : NULL);
		h3pu_bitmaps_draw(pane, shown, view->player_color, NULL);
	}
	else
	{
		short whole[4] = { 0, 0, H3FU_FRAME_HEIGHT, H3FU_FRAME_WIDTH };

		h3pu_blur(whole);
		h3pu_plain(0, 0, H3FU_FRAME_HEIGHT, H3FU_FRAME_WIDTH, 0.6f, 0.0f, 0.0f, 0.0f);
		h3pu_plain(H3PU_FRAME_TOP, H3PU_FRAME_LEFT, 610, H3FU_FRAME_WIDTH, 0.9f, 0.003f, 0.01f, 0.03f);
		h3pu_plain(H3PU_FRAME_TOP, H3PU_FRAME_LEFT, 100, H3FU_FRAME_WIDTH, 0.8f, 0.001f, 0.001f, 0.003f);
		h3pu_plain(572, H3PU_FRAME_LEFT, 610, H3FU_FRAME_WIDTH, 0.8f, 0.001f, 0.001f, 0.003f);
		h3pu_plain((short)(top + 70), (short)(left + 323), (short)(top + 470), (short)(left + 799), 0.5f, 0.002f, 0.009f, 0.04f);
	}
	/* (built: the player's emblem where the start menu's strip has it, 4 60 36 92 from the frame's corner) */
	if (built && view->has_emblem)
	{
		struct bitmap_data *emblem = h3pu_emblem(view->emblem);

		if (emblem)
			quad_draw(emblem, h3fu_left + h3fu_scale * (float)(H3PU_FRAME_LEFT + 60), h3fu_top + h3fu_scale * (float)(H3PU_FRAME_TOP + 4),
				h3fu_left + h3fu_scale * (float)(H3PU_FRAME_LEFT + 92), h3fu_top + h3fu_scale * (float)(H3PU_FRAME_TOP + 36), 0.0f, 0.0f, 1.0f, 1.0f,
				0xFFFFFFFF, 0);
	}
	/* the player's name on the strip */
	bounds[0] = H3PU_FRAME_TOP + 8, bounds[1] = H3PU_FRAME_LEFT + 100, bounds[2] = H3PU_FRAME_TOP + 40, bounds[3] = H3PU_FRAME_LEFT + 774;
	text_draw(view->player_name, bounds, h3pu_lit, FLAG(3) | FLAG(18), 1);
	/* the tabs' names: the start menu's list across its top, its items' middles 152 and 516 across the pane, the title font */
	for (k = 0; k < NUMBER_OF_H3_PAUSE_TABS; k++)
	{
		char words[H3_PAUSE_NAME];

		h3_pause_ui_words(k == H3_PAUSE_TAB_GAME ? "game" : "settings", words, sizeof(words));
		bounds[0] = (short)(top + 2), bounds[2] = (short)(top + 46);
		bounds[1] = (short)(left + (k == H3_PAUSE_TAB_GAME ? 2 : 366)), bounds[3] = (short)(bounds[1] + 300);
		text_draw_ascii(words, bounds, k == view->tab ? h3pu_lit : h3pu_dim, FLAG(6) | FLAG(16) | FLAG(18), 2);
		h3pu_target(H3_PAUSE_TARGET_TAB, k, (float)bounds[0], (float)bounds[1], (float)bounds[2], (float)bounds[3]);
	}
	if (!built)
		helped = h3pu_texts_draw(pane, shown);
	if (!helped)
	{
		for (k = 0; k < (short)NUMBEROF(h3pu_rows); k++)
		{
			if (view->focus < view->row_count && h3pu_rows[k].tab == view->tab && !strcmp(h3pu_rows[k].id, view->ids[view->focus]))
			{
				bounds[0] = (short)(top + 256), bounds[1] = (short)(left + 331), bounds[2] = (short)(top + 470), bounds[3] = (short)(left + 789);
				text_draw_ascii(h3pu_rows[k].help, bounds, h3pu_ice, FLAG(3), 1);
			}
		}
	}
	/* (a setting's value whole under its line: its row's room is short in this engine's wider font) */
	if (view->focus < view->row_count && view->values[view->focus][0])
	{
		bounds[0] = (short)(top + 336), bounds[1] = (short)(left + 331), bounds[2] = (short)(top + 372), bounds[3] = (short)(left + 789);
		text_draw_ascii(view->values[view->focus], bounds, h3pu_lit, FLAG(3) | FLAG(18), 1);
	}
	for (k = 0; k < view->row_count && k < H3_PAUSE_ROWS; k++)
	{
		float row_top = (float)(top + 70 + H3PU_ROW_HEIGHT * k);

		h3pu_row_draw(list, row_top, (float)(left + 45), 285.0f, view->rows[k], view->values[k], k == view->focus);
		h3pu_target(H3_PAUSE_TARGET_ROW, k, row_top, (float)(left + 25), row_top + (float)H3PU_ROW_HEIGHT, (float)(left + 25 + 285));
	}
	h3pu_legend_draw(pane);
}

/* the question over the menu: its title, its line, its two answers */
static void h3pu_question_draw(struct h3_pause_ui_view const *view)
{
	struct h3fu_screen const *screen = &h3fu.screens[H3PU_DIALOG];
	struct h3fu_list const *list = h3pu_list(screen, "dialog_items");
	short title[4] = { 178, 390, 228, 776 }, message[4] = { 226, 390, 350, 768 }, k;
	float top = 346.0f, left = 390.0f;

	if (screen->read)
	{
		h3pu_bitmaps_draw(screen, "", 0, NULL);
		for (k = 0; k < screen->text_count; k++)
		{
			if (!strcmp(screen->texts[k].name, "title"))
				memcpy(title, screen->texts[k].bounds, sizeof(title));
			else if (!strcmp(screen->texts[k].name, "message"))
				memcpy(message, screen->texts[k].bounds, sizeof(message));
		}
		if (list)
		{
			/* (the last answer at the list's place, the ones before it above) */
			top = (float)list->point[0] - (float)(list->rows > 1 ? list->row_top[1] - list->row_top[0] : 26), left = (float)list->point[1];
		}
	}
	else
	{
		short whole[4] = { 0, 0, H3FU_FRAME_HEIGHT, H3FU_FRAME_WIDTH };

		h3pu_blur(whole);
		h3pu_plain(0, 0, H3FU_FRAME_HEIGHT, H3FU_FRAME_WIDTH, 0.6f, 0.0f, 0.0f, 0.0f);
		h3pu_plain(177, 0, 462, H3FU_FRAME_WIDTH, 0.9f, 0.003f, 0.01f, 0.03f);
	}
	text_draw_ascii(view->title, title, h3pu_lit, FLAG(3) | FLAG(6) | FLAG(18), 2);
	text_draw_ascii(view->message, message, h3pu_ice, FLAG(3), 1);
	/* (over the menu: the answers' targets alone) */
	h3pu_pointer.count = 0;
	for (k = 0; k < 2; k++)
	{
		float row_top = top + (list && list->rows > k ? (float)list->row_top[k] : 26.0f * (float)k);

		h3pu_row_draw(list, row_top, left, 392.0f, view->answers[k], NULL, k == view->answer);
		h3pu_target(H3_PAUSE_TARGET_ANSWER, k, row_top, left - 20.0f, row_top + (float)H3PU_ROW_HEIGHT, left - 20.0f + 392.0f);
	}
	if (screen->legend_present)
		h3pu_legend_draw(screen);
}

/* ---------- public code */

boolean h3_pause_ui_available(boolean campaign)
{
	boolean available;

	h3fu_set = &h3fu_sets[H3FU_SET_PAUSE];
	h3pu_load(campaign);
	available = h3fu.loaded;
	h3fu_set = &h3fu_sets[H3FU_SET_FORGE];
	return available;
}

boolean h3_pause_ui_words(char const *id, char *out, int size)
{
	long k;

	out[0] = 0;
	for (k = 0; k < (long)NUMBEROF(h3pu_words); k++)
	{
		if (!strcmp(h3pu_words[k].id, id))
		{
			snprintf(out, (size_t)size, "%s", h3pu.words[k][0] ? h3pu.words[k] : h3pu_words[k].words);
			return TRUE;
		}
	}
	return FALSE;
}

boolean h3_pause_ui_draw(struct h3_pause_ui_view const *view)
{
	if (!view || !h3_pause_ui_available(view->campaign))
		return FALSE;
	h3pu.shift = 0.0f;
	h3pu.width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	h3pu.height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (h3pu.width < 16.0f || h3pu.height < 16.0f)
		return FALSE;
	h3fu_scale = h3pu.width / (float)H3FU_FRAME_WIDTH < h3pu.height / (float)H3FU_FRAME_HEIGHT ? h3pu.width / (float)H3FU_FRAME_WIDTH :
		h3pu.height / (float)H3FU_FRAME_HEIGHT;
	h3fu_left = 0.5f * (h3pu.width - h3fu_scale * (float)H3FU_FRAME_WIDTH);
	h3fu_top = 0.5f * (h3pu.height - h3fu_scale * (float)H3FU_FRAME_HEIGHT);
	h3fu_set = &h3fu_sets[H3FU_SET_PAUSE];
	if (h3pu_strings_used)
		h3fs_set = &h3pu_strings;
	h3_pointer_begin(&h3pu_pointer, h3pu.width, h3pu.height);
	h3pu_menu_draw(view);
	if (view->message[0])
		h3pu_question_draw(view);
	h3fs_set = &h3fs_sets[0];
	h3fu_set = &h3fu_sets[H3FU_SET_FORGE];
	return TRUE;
}

struct h3_pointer *h3_pause_ui_pointer(void)
{
	return &h3pu_pointer;
}
