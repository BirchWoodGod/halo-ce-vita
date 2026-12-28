/*
H3_REPORT_UI.INC (h3_forge_ui.c)

Halo 3's carnage report as its tag has it, for h3_report.c: the screen
ui\halox\carnage_report\carnage_report and its words from the player's
mainmenu.map, read by h3_forge_ui.c's reader into a set of its own as the
first game ends and kept for the next. Files with no mainmenu.map (MCC's)
have the same report built here: the same places, plain panels, this file's
words.

The medals are the level's own medal pictures (h3_medals.h), most earned
first, with their counts: the winner's under the first page's winner, as
Halo 3's TOP MEDALS, and every player's on the medal page. Not drawn: the players'
emblems. The pages of what is not counted - KILL BREAKDOWN, FIELD STATS - are
left out by h3_report.c.
*/

enum
{
	/* (the screen's corner: its bounds' from the frame's middle; its pages 39 up) */
	H3RU_TOP = H3FU_FRAME_HEIGHT / 2 - 260,
	H3RU_PAGE = H3RU_TOP - 39,
	H3RU_LIST_TOP = H3RU_TOP + 63,
	H3RU_LIST_LEFT = 213,
	H3RU_ROW_HEIGHT = 26,
	/* (the row plate's name part and one column, its image's pixels) */
	H3RU_PLATE_NAME = 208, H3RU_PLATE_COLUMN = 135,
	H3RU_SUMMARY_TOP = H3RU_TOP + 38,
	H3RU_SUMMARY_LEFT = 697,
	H3RU_WORDS = 80,
	/* (a medal's picture on the medal page: the row's height) */
	H3RU_MEDAL_SIZE = 24,
	/* (the TOP MEDALS list's place and lines, where the screen is not read: its tag's) */
	H3RU_TOP_MEDALS_TOP = 365,
	H3RU_TOP_MEDAL_LINE = 60,
};

/* the columns, left and right (the headings'; the rows' the same within a pixel) */
static short const h3ru_columns[H3_REPORT_COLUMNS][2] = { { 422, 555 }, { 558, 690 }, { 693, 826 }, { 828, 961 } };

static struct
{
	boolean tried;
	/* the made textures' level: a level's end drops them */
	unsigned long generation;
	struct { char id[48], words[64]; } words[H3RU_WORDS];
	long word_count;
	/* the level's medals' names, by the medal's place in its list ("" none read) */
	char medal_words[H3_MEDALS_MAXIMUM][48];
} h3ru;

/* the medals' pictures: each its sprite of the level's medal sheet (h3_medals.h), made when first
drawn, let go with the level */
static struct
{
	unsigned long generation;
	boolean tried[H3_MEDALS_MAXIMUM];
	struct bitmap_data *textures[H3_MEDALS_MAXIMUM];
} h3ru_medals;

static void h3ru_medals_discard(void)
{
	long k;

	for (k = 0; k < H3_MEDALS_MAXIMUM; k++)
		texture_delete(h3ru_medals.textures[k]);
	memset(&h3ru_medals, 0, sizeof(h3ru_medals));
}

static struct bitmap_data *h3ru_medal_texture(long medal)
{
	unsigned char const *rgba;
	unsigned char *bgra;
	long width, height, side = 16, x, y;

	if (h3ru_medals.generation != halo_map_generation)
	{
		h3ru_medals_discard();
		h3ru_medals.generation = halo_map_generation;
	}
	if (medal < 0 || medal >= H3_MEDALS_MAXIMUM)
		return NULL;
	if (h3ru_medals.tried[medal])
		return h3ru_medals.textures[medal];
	h3ru_medals.tried[medal] = TRUE;
	if (!h3_medals_sprite(medal, &rgba, &width, &height))
		return NULL;
	/* (a square power of two: the sprite in its middle) */
	while (side < width || side < height)
		side *= 2;
	if (side > 512 || !(bgra = calloc((size_t)side * (size_t)side, 4)))
		return NULL;
	for (y = 0; y < height; y++)
	{
		for (x = 0; x < width; x++)
		{
			unsigned char const *in = rgba + 4 * (y * width + x);
			unsigned char *out = bgra + 4 * ((y + (side - height) / 2) * side + x + (side - width) / 2);

			out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = in[3];
			if (ui_linear())
				ui_linear_texel(out);
		}
	}
	h3ru_medals.textures[medal] = texture_new(side, side, bgra);
	free(bgra);
	return h3ru_medals.textures[medal];
}

/* the medal's name's string id, by kind: the mainmenu's medal names (and their "..._description"
strings) are under the medal's own id without "medal_" ("medal_bash_kill": "bash_kill") or a
form of it - the multiple kills' word ("multikill_2": "multiple_kill_2"), a spree's count first
("kill_spree_10": "10_kills_in_a_row"), a weapon spree's "kill" ("sniper_5": "sniper_kill_5"),
no "_player" at its end ("deadplayer_kill_player": "deadplayer_kill"). "" none of that kind */
enum { H3RU_MEDAL_NAME_KINDS = 5 };

static void h3ru_medal_name_id(char const *medal_id, int kind, char *out, size_t size)
{
	char const *base = strncmp(medal_id, "medal_", 6) ? medal_id : medal_id + 6, *digits;
	size_t length = strlen(base);

	out[0] = 0;
	digits = strrchr(base, '_');
	switch (kind)
	{
	case 0:
		snprintf(out, size, "%s", base);
		break;
	case 1:
		if (!strncmp(base, "multikill_", 10))
			snprintf(out, size, "multiple_kill_%s", base + 10);
		break;
	case 2:
		if (!strncmp(base, "kill_spree_", 11))
			snprintf(out, size, "%s_kills_in_a_row", base + 11);
		break;
	case 3:
		if (digits && digits[1] >= '0' && digits[1] <= '9' && !strstr(base, "kill"))
			snprintf(out, size, "%.*s_kill%s", (int)(digits - base), base, digits);
		break;
	case 4:
		if (length > 7 && !strcmp(base + length - 7, "_player"))
			snprintf(out, size, "%.*s", (int)(length - 7), base);
		break;
	}
}

/* (h3ru_load) the level's medals' names from the mainmenu's strings */
static void h3ru_medal_words_read(struct h3_cache *cache)
{
	long count = MIN(h3_medals_count(), H3_MEDALS_MAXIMUM), i, m;
	int kind;

	for (i = 0; i < h3fs.string_count; i++)
	{
		char const *name = h3_cache_string(cache, h3fs.strings[i].id), *words = h3fs.string_data + h3fs.strings[i].offset;

		if (!name || !words[0] || string_has_token(words))
			continue;
		for (m = 0; m < count; m++)
		{
			for (kind = 0; kind < H3RU_MEDAL_NAME_KINDS && !h3ru.medal_words[m][0]; kind++)
			{
				char id[64];

				h3ru_medal_name_id(h3_medals_name(m), kind, id, sizeof(id));
				if (id[0] && !strcmp(id, name))
					snprintf(h3ru.medal_words[m], sizeof(h3ru.medal_words[m]), "%s", words);
			}
		}
	}
	for (i = m = 0; m < count; m++)
	{
		if (h3ru.medal_words[m][0])
			i++;
		else
			platform_log("h3 report: medal %s: no name in the mainmenu's strings (its id's words)", h3_medals_name(m));
	}
	platform_log("h3 report: %ld of %ld medals' names read", i, count);
}

/* a medal's name (UTF-8): the map's words for it, else its id's own words ("bash kill") */
static void h3ru_medal_words(long medal, char *out, size_t size)
{
	char const *id = h3_medals_name(medal);
	long k;

	if (medal >= 0 && medal < H3_MEDALS_MAXIMUM && h3ru.medal_words[medal][0])
	{
		snprintf(out, size, "%s", h3ru.medal_words[medal]);
		return;
	}
	snprintf(out, size, "%s", strncmp(id, "medal_", 6) ? id : id + 6);
	for (k = 0; out[k]; k++)
		if (out[k] == '_')
			out[k] = ' ';
}

/* (h3fu_set and h3fs_set the report's) */
static void h3ru_load(void)
{
	struct h3_cache *cache;
	struct h3fu_raw raw;
	char why[H3_CACHE_WHY_SIZE];
	unsigned char *pixels;
	long tag, i;

	if (h3ru.tried && h3ru.generation == halo_map_generation)
		return;
	h3fu_discard();
	memset(&h3ru, 0, sizeof(h3ru));
	h3ru.tried = TRUE;
	h3ru.generation = halo_map_generation;
	why[0] = 0;
	cache = getenv("HALO_H3_REPORT_TAGS") && !atoi(getenv("HALO_H3_REPORT_TAGS")) ? NULL :
		h3_cache_open(h3_maps_directory_of("mainmenu"), "mainmenu", why, sizeof(why));
	if (cache)
	{
		memset(&raw, 0, sizeof(raw));
		if (h3_cache_is_x360(cache))
		{
			raw.cache = cache;
			if (!h3fs.strings)
				strings_read(&raw);
		}
		colors_read(cache);
		tag = h3_cache_find_tag(cache, 'scn3', "ui\\halox\\carnage_report\\carnage_report");
		if (tag != NONE)
			screen_read(cache, &raw, tag, &h3fu.screens[0], 0);
		for (i = h3fu.screens[0].string_first; i < h3fu.screens[0].string_first + h3fu.screens[0].string_count && i < h3fs.string_count &&
			h3ru.word_count < H3RU_WORDS; i++)
		{
			char const *name = h3_cache_string(cache, h3fs.strings[i].id), *words = h3fs.string_data + h3fs.strings[i].offset;

			if (!name || string_has_token(words) || (strncmp(name, "page_", 5) && strncmp(name, "header_", 7) && strcmp(name, "title") && strcmp(name, "summary_top_medals")))
				continue;
			snprintf(h3ru.words[h3ru.word_count].id, sizeof(h3ru.words[0].id), "%s", name);
			snprintf(h3ru.words[h3ru.word_count++].words, sizeof(h3ru.words[0].words), "%s", words);
		}
		h3ru_medal_words_read(cache);
		textures_read(cache);
		raw_close(&raw);
		h3_cache_close(cache);
	}
	if ((pixels = malloc(4 * 4 * 4)) != NULL)
	{
		memset(pixels, 255, 4 * 4 * 4);
		h3fu.white = texture_new(4, 4, pixels);
		free(pixels);
	}
	h3fu.loaded = h3fu.white != NULL;
	platform_log("h3 report: Halo 3's screen %s, %ld words, %ld textures%s%s", h3fu.screens[0].read ? "read" : "NOT read: built here",
		h3ru.word_count, h3fu.texture_count, why[0] ? ": " : "", why);
}

static void h3ru_words(char const *id, char const *other, wchar_t *out, long size)
{
	long k;

	for (k = 0; k < h3ru.word_count; k++)
	{
		if (!strcmp(h3ru.words[k].id, id))
		{
			wide_from_utf8(out, size, h3ru.words[k].words);
			return;
		}
	}
	wide_from_ascii(out, size, other);
}

static void h3ru_text(wchar_t const *text, long top, long left, long bottom, long right, float const *argb, unsigned long flags, short font)
{
	short bounds[4];

	bounds[0] = (short)top, bounds[1] = (short)left, bounds[2] = (short)bottom, bounds[3] = (short)right;
	text_draw(text, bounds, argb, flags, font);
}

static void h3ru_tint(unsigned long rgb, float alpha, float *argb)
{
	int c;

	argb[0] = alpha;
	for (c = 0; c < 3; c++)
	{
		float v = (float)((rgb >> (16 - 8 * c)) & 0xFF) / 255.0f;

		argb[1 + c] = ui_linear() ? v * v : v;
	}
}

/* a row's plate: Halo 3's, as wide as the page's columns (its sheet's image for two, three or
four), in the row's colour, its bright lines above and below for a team's and this player's */
static void h3ru_plate_draw(struct h3_report_ui_row const *row, float top, short columns)
{
	static char const *const plates[3] = { "base_color_results_2", "base_color_3", "base_color_4" };
	static short const widths[3] = { 478, 613, 748 };
	struct h3fu_list const *list = h3pu_list(&h3fu.screens[0], "player_list");
	short which = (short)(columns < 3 ? 0 : columns == 3 ? 1 : 2), k;
	float argb[4];
	boolean drawn = FALSE;

	h3ru_tint(row->color, row->quit ? 0.4f : 1.0f, argb);
	for (k = 0; list && k < list->skin_bitmap_count; k++)
	{
		struct h3fu_bitmap const *b = &list->skin_bitmaps[k];

		if (!strcmp(b->name, plates[which]) && texture_of(b->tag))
		{
			struct h3fu_texture const *texture = texture_of(b->tag);
			float x = (float)(H3RU_LIST_LEFT + b->bounds[1]), y = top + (float)b->bounds[0], high = (float)texture->height;
			short piece, pieces = (short)((widths[which] - H3RU_PLATE_NAME) / H3RU_PLATE_COLUMN);

			/* (the sheet's first image is the plate of one column, the only one read; the others are it
			with more of its column: its name's part, then its column's for each) */
			for (piece = 0; piece <= pieces; piece++)
			{
				float from = piece ? (float)H3RU_PLATE_NAME : 0.0f, wide = (float)(piece ? H3RU_PLATE_COLUMN : H3RU_PLATE_NAME);

				quad_draw(texture->bitmap, h3fu_left + h3fu_scale * x, h3fu_top + h3fu_scale * y, h3fu_left + h3fu_scale * (x + wide),
					h3fu_top + h3fu_scale * (y + high), from / (float)texture->texture_width, 0.0f, (from + wide) / (float)texture->texture_width,
					high / (float)texture->texture_height, argb_of(argb), blend_function_of(b->blend));
				x += wide;
			}
			drawn = TRUE;
		}
	}
	if (!drawn)
		h3pu_plain((short)(top + 2.0f), H3RU_LIST_LEFT, (short)(top + H3RU_ROW_HEIGHT), (short)(H3RU_LIST_LEFT + widths[which]), argb[0] * 0.85f,
			argb[1], argb[2], argb[3]);
	if (row->team_row || row->local)
	{
		h3pu_plain((short)(top + 2.0f), H3RU_LIST_LEFT, (short)(top + 3.0f), (short)(H3RU_LIST_LEFT + widths[which]), 0.5f, 0.8f, 0.8f, 0.8f);
		h3pu_plain((short)(top + 25.0f), H3RU_LIST_LEFT, (short)(top + 26.0f), (short)(H3RU_LIST_LEFT + widths[which]), 0.5f, 0.8f, 0.8f, 0.8f);
	}
}

/* a row's medals across the columns: each the map's picture of it, its count beside it where
more than one */
static void h3ru_row_medals_draw(struct h3_report_ui_row const *row, float top)
{
	float x = (float)h3ru_columns[0][0] + 4.0f, right = (float)h3ru_columns[H3_REPORT_COLUMNS - 1][1];
	float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	short k;

	if (row->quit)
		white[0] = 0.5f;
	for (k = 0; k < row->medal_count && x + H3RU_MEDAL_SIZE <= right; k++)
	{
		struct bitmap_data *texture = h3ru_medal_texture(row->medals[k]);

		if (texture)
			quad_draw(texture, h3fu_left + h3fu_scale * x, h3fu_top + h3fu_scale * (top + 2.0f), h3fu_left + h3fu_scale * (x + H3RU_MEDAL_SIZE),
				h3fu_top + h3fu_scale * (top + 2.0f + H3RU_MEDAL_SIZE), 0.0f, 0.0f, 1.0f, 1.0f, argb_of(white), 0);
		x += H3RU_MEDAL_SIZE + 2.0f;
		if (row->medal_numbers[k] > 1)
		{
			wchar_t text[16];
			char ascii[16];

			snprintf(ascii, sizeof(ascii), "x%u", (unsigned)row->medal_numbers[k]);
			wide_from_ascii(text, (long)NUMBEROF(text), ascii);
			h3ru_text(text, (long)top + 3, (long)x, (long)top + 33, (long)x + 40, row->quit ? h3pu_ice : h3pu_lit, FLAG(3) | FLAG(18), 1);
			x += 32.0f;
		}
		x += 8.0f;
	}
}

static void h3ru_report_draw(struct h3_report_ui_view const *view)
{
	struct h3fu_screen const *screen = &h3fu.screens[0];
	wchar_t text[H3FU_TEXT], words[64];
	short k, c, columns = 0;
	long n;

	for (c = 0; c < H3_REPORT_COLUMNS; c++)
		if (view->headings[c])
			columns = (short)(c + 1);
	/* (the medal page: its rows as wide as four columns) */
	if (view->medals)
		columns = H3_REPORT_COLUMNS;
	/* the ground: the game blurred and darkened under the channel, the page's columns */
	if (screen->read)
	{
		/* (Halo 3's is over the lobby's night; the engine draws nothing behind its report: a dark blue) */
		h3pu_plain(0, 0, H3FU_FRAME_HEIGHT, H3FU_FRAME_WIDTH, 1.0f, 0.03f, 0.055f, 0.13f);
		h3pu_bitmaps_draw(screen, "", 0, NULL);
		/* (the medal page: FIELD STATS' columns and buttons, whose last column is the medals') */
		if (!view->summary)
			h3pu_bitmaps_draw(screen, view->medals ? "page_fieldstats" : view->page, 0, NULL);
	}
	else
	{
		short whole[4] = { 0, 0, H3FU_FRAME_HEIGHT, H3FU_FRAME_WIDTH };

		h3pu_blur(whole);
		h3pu_plain(0, 0, H3FU_FRAME_HEIGHT, H3FU_FRAME_WIDTH, 0.6f, 0.0f, 0.0f, 0.0f);
		h3pu_plain(H3RU_TOP - 4, 0, H3RU_TOP + 526, H3FU_FRAME_WIDTH, 0.85f, 0.003f, 0.01f, 0.03f);
		h3pu_plain(H3RU_PAGE + 103, H3RU_LIST_LEFT, H3RU_PAGE + 562, 421, 0.5f, 0.002f, 0.009f, 0.04f);
		for (c = 1; c < columns; c += 2)
			h3pu_plain(H3RU_PAGE + 103, h3ru_columns[c][0], H3RU_PAGE + 562, h3ru_columns[c][1], 0.5f, 0.002f, 0.009f, 0.04f);
	}
	/* the title, the page's name between its two buttons, the headings */
	h3ru_words("title", "CARNAGE REPORT", text, H3FU_TEXT);
	h3ru_text(text, H3RU_TOP - 4, 187, H3RU_TOP + 40, 1080, h3pu_lit, FLAG(3) | FLAG(18), 2);
	h3ru_words(view->page, view->page_words, text, H3FU_TEXT);
	/* (the medal page: FIELD STATS' page name - its LB and RB glyphs about its words - with the
	medals' word in its words' place) */
	if (view->medals)
	{
		wchar_t page[H3FU_TEXT];
		long first = NONE, last = NONE, j, n2;

		h3ru_words("page_fieldstats", "", page, H3FU_TEXT);
		for (j = 0; page[j]; j++)
		{
			if (page[j] < 0xE000 && page[j] != ' ')
			{
				if (first == NONE)
					first = j;
				last = j;
			}
		}
		if (first != NONE)
		{
			wchar_t merged[H3FU_TEXT];

			for (n2 = 0, j = 0; j < first && n2 < H3FU_TEXT - 1; j++)
				merged[n2++] = page[j];
			for (j = 0; text[j] && n2 < H3FU_TEXT - 1; j++)
				merged[n2++] = text[j];
			for (j = last + 1; page[j] && n2 < H3FU_TEXT - 1; j++)
				merged[n2++] = page[j];
			merged[n2] = 0;
			memcpy(text, merged, sizeof(merged));
		}
	}
	h3ru_text(text, H3RU_TOP + 9, 162, H3RU_TOP + 39, 960, h3pu_lit, FLAG(4) | FLAG(18), 1);
	h3ru_words("header_players", "PLAYERS", text, H3FU_TEXT);
	h3ru_text(text, H3RU_TOP + 40, 217, H3RU_TOP + 70, 420, h3pu_lit, FLAG(3) | FLAG(18), 1);
	for (c = 0; c < columns; c++)
	{
		if (!view->headings[c])
			continue;
		h3ru_words(view->headings[c], view->heading_words[c], text, H3FU_TEXT);
		h3ru_text(text, H3RU_PAGE + 79, h3ru_columns[c][0], H3RU_PAGE + 109, h3ru_columns[c][1], h3pu_lit, FLAG(18), 1);
	}
	/* the rows */
	for (k = 0; k < view->row_count && k < H3_REPORT_ROWS; k++)
	{
		struct h3_report_ui_row const *row = &view->rows[k];
		float const *ink = row->quit ? h3pu_ice : h3pu_lit;
		long top = H3RU_LIST_TOP + H3RU_ROW_HEIGHT * k;

		h3ru_plate_draw(row, (float)top, columns);
		h3ru_text(row->name, top + 3, H3RU_LIST_LEFT + (row->team_row ? 8 : 29), top + 33, H3RU_LIST_LEFT + 207, ink, FLAG(3) | FLAG(18), 1);
		if (view->medals)
			h3ru_row_medals_draw(row, (float)top);
		for (c = 0; c < columns; c++)
		{
			if (!row->values[c][0])
				continue;
			wide_from_ascii(text, H3FU_TEXT, row->values[c]);
			h3ru_text(text, top + 3, h3ru_columns[c][0], top + 33, h3ru_columns[c][1], ink, FLAG(18), 1);
		}
	}
	/* (more rows than the list has: which way they are) */
	if (view->more_below)
		h3ru_text(L"...", H3RU_LIST_TOP + H3RU_ROW_HEIGHT * H3_REPORT_ROWS - 8, H3RU_LIST_LEFT, H3RU_LIST_TOP + H3RU_ROW_HEIGHT * H3_REPORT_ROWS + 20,
			H3RU_LIST_LEFT + 207, h3pu_ice, FLAG(3) | FLAG(18), 1);
	/* the winner: beside the first page's rows, Halo 3's "VICTOR: " of a team, "MVP: " of a player */
	if (view->summary && view->winner[0])
	{
		char line[96];

		snprintf(line, sizeof(line), "%s: %s", view->teams ? "VICTOR" : "MVP", view->winner);
		if (!screen->read)
			h3pu_plain(H3RU_SUMMARY_TOP + 210, H3RU_SUMMARY_LEFT, H3RU_SUMMARY_TOP + 238, H3RU_SUMMARY_LEFT + 265, 0.6f, 0.01f, 0.03f, 0.08f);
		wide_from_ascii(text, H3FU_TEXT, line);
		h3ru_text(text, H3RU_SUMMARY_TOP + 214, H3RU_SUMMARY_LEFT, H3RU_SUMMARY_TOP + 244, H3RU_SUMMARY_LEFT + 262, h3pu_lit, FLAG(18), 1);
	}
	/* under it Halo 3's TOP MEDALS (the screen's top_medals list: a line, the medal's picture, the
player's name and the medal's under it), where the level's medals are read */
	if (view->summary && h3_medals_count() > 0 && !(HALO_ENV_TICK("HALO_H3_REPORT_MEDALS") && !atoi(HALO_ENV_TICK("HALO_H3_REPORT_MEDALS"))))
	{
		static float const label[4] = { 1.0f, 0.55f, 0.68f, 0.86f };
		struct h3fu_list const *list = screen->read ? h3pu_list(screen, "top_medals") : NULL;
		short list_top = list ? list->point[0] : H3RU_TOP_MEDALS_TOP, list_left = list ? list->point[1] : H3RU_SUMMARY_LEFT;
		short k2;

		if (!screen->read)
			h3pu_plain(H3RU_SUMMARY_TOP + 244, H3RU_SUMMARY_LEFT, H3RU_TOP_MEDALS_TOP + 3 * H3RU_TOP_MEDAL_LINE, H3RU_SUMMARY_LEFT + 265, 0.5f,
				0.01f, 0.03f, 0.08f);
		h3ru_words("summary_top_medals", "Top Medals", text, H3FU_TEXT);
		h3ru_text(text, H3RU_SUMMARY_TOP + 242, H3RU_SUMMARY_LEFT + 8, H3RU_SUMMARY_TOP + 272, H3RU_SUMMARY_LEFT + 262, label, FLAG(3) | FLAG(6) |
			FLAG(16) | FLAG(18), 1);
		for (k2 = 0; k2 < view->top_medal_count && k2 < H3_REPORT_TOP_MEDALS; k2++)
		{
			struct bitmap_data *texture = h3ru_medal_texture(view->top_medals[k2].medal);
			float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, line[4] = { 0.5f, 0.8f, 0.8f, 0.8f };
			long top = list_top + (list && k2 < list->rows ? list->row_top[k2] : H3RU_TOP_MEDAL_LINE * k2);
			long left = list_left + (list && k2 < list->rows ? list->row_left[k2] : 0);
			char ascii[96];

			h3pu_plain((short)top, (short)left, (short)(top + 2), (short)(left + 265), line[0], line[1], line[2], line[3]);
			if (texture)
				quad_draw(texture, h3fu_left + h3fu_scale * (float)(left + 2), h3fu_top + h3fu_scale * (float)(top + 8),
					h3fu_left + h3fu_scale * (float)(left + 47), h3fu_top + h3fu_scale * (float)(top + 53), 0.0f, 0.0f, 1.0f, 1.0f, argb_of(white), 0);
			wide_from_utf8(text, H3FU_TEXT, view->top_medals[k2].player);
			h3ru_text(text, top + 7, left + 51, top + 37, left + 266, h3pu_lit, FLAG(3) | FLAG(16) | FLAG(18), 1);
			h3ru_medal_words(view->top_medals[k2].medal, ascii, sizeof(ascii));
			if (view->top_medals[k2].number > 1)
				snprintf(ascii + strlen(ascii), sizeof(ascii) - strlen(ascii), " x%u", (unsigned)view->top_medals[k2].number);
			wide_from_utf8(text, H3FU_TEXT, ascii);
			h3ru_text(text, top + 32, left + 51, top + 62, left + 270, h3pu_ice, FLAG(3) | FLAG(16) | FLAG(18), 1);
		}
	}
	/* the buttons (U+E100, U+E101: A and B in Halo 3's fonts) */
	n = 0;
	for (k = 0; k < 2; k++)
	{
		char const *does = k ? view->back : view->accept;
		boolean glyphs = h3_font_ready();
		long j;

		if (!does[0])
			continue;
		if (n)
			text[n++] = ' ', text[n++] = ' ', text[n++] = ' ';
		text[n++] = glyphs ? (wchar_t)(0xE100 + k) : (wchar_t)(k ? 'B' : 'A');
		text[n++] = ' ';
		wide_from_ascii(words, (long)NUMBEROF(words), does);
		for (j = 0; words[j] && n < H3FU_TEXT - 8; j++)
			text[n++] = words[j];
	}
	text[n] = 0;
	h3ru_text(text, H3RU_TOP + 492, 187, H3RU_TOP + 522, 900, h3pu_lit, FLAG(3) | FLAG(18), 1);
}

/* ---------- public code */

static void h3ru_sets(boolean on)
{
	h3fu_set = &h3fu_sets[on ? H3FU_SET_REPORT : H3FU_SET_FORGE];
	h3fs_set = &h3fs_sets[on ? 1 : 0];
}

boolean h3_report_ui_available(void)
{
	boolean available;

	h3ru_sets(TRUE);
	h3ru_load();
	available = h3fu.loaded;
	h3ru_sets(FALSE);
	return available;
}

boolean h3_report_ui_draw(struct h3_report_ui_view const *view)
{
	if (!view || !h3_report_ui_available())
		return FALSE;
	h3pu.width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	h3pu.height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (h3pu.width < 16.0f || h3pu.height < 16.0f)
		return FALSE;
	h3fu_scale = h3pu.width / (float)H3FU_FRAME_WIDTH < h3pu.height / (float)H3FU_FRAME_HEIGHT ? h3pu.width / (float)H3FU_FRAME_WIDTH :
		h3pu.height / (float)H3FU_FRAME_HEIGHT;
	h3fu_left = 0.5f * (h3pu.width - h3fu_scale * (float)H3FU_FRAME_WIDTH);
	/* (the report's pass has the interface's 4:3 space in the screen's middle, the camera's viewport
	as wide as the screen's shape: the frame's left edge is left of that space's) */
	h3pu.shift = h3pu.width > h3pu.height * 4.0f / 3.0f ? 0.5f * (h3pu.width - h3pu.height * 4.0f / 3.0f) : 0.0f;
	h3fu_left -= h3pu.shift;
	h3fu_top = 0.5f * (h3pu.height - h3fu_scale * (float)H3FU_FRAME_HEIGHT);
	h3ru_sets(TRUE);
	h3ru_report_draw(view);
	h3ru_sets(FALSE);
	return TRUE;
}
