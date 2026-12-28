/*
H3_THEATER_UI.INC (h3_forge_ui.c)

The Theater's film bar and control pad (h3_theater.h) as the level's own
tags have them, read by h3_forge_ui.c's reader into a set of their own:
- the film bar: the map's saved film HUD, ui\chud\saved_film, drawn by
  h3_hud.c with the film's external inputs (its length and position in
  seconds, how far it has played and how far it is ready, its speed), as
  Halo 3 fills them;
- the control pad: ui\halox\director\saved_film_control_pad, its
  button_list of the saved_film_control_buttons datasource - each row an
  item of the list's places, its picture the skin's bitmap of the row's
  name, the focused one with the skin's highlight - and its status text the
  focused row's words, the map's string of the row's name;
- the exit's question: the pause menu's dialog\dialog (h3_pause_ui.inc),
  its words the map's strings of the Theater's own question.
The words are read with h3_cache.c's strings, so MCC's maps have them too.
Off until HALO_H3_THEATER_MAP_UI=1 (h3tu_map_ui), and FALSE for a map
without the pad's screen: h3_theater.c draws its plain bar and pad.
*/

enum
{
	H3TU_PAD,
	/* (the question box at the pause menu's place: h3pu_question_draw draws it) */
	H3TU_DIALOG = H3PU_DIALOG,
	H3TU_WORDS = 128,
};

/* the Theater's rows by their names (the datasource's "item" values), as h3_theater.h names them */
static char const *const h3tu_row_names[H3_THEATER_ROWS] =
{
	"play", "pause", "reset_speed", "skip_back", "skip_forward", "start_recording", "set_start", "set_end", "take_screenshot", "exit",
};

/* the rows as the map's datasource, its skin's bitmaps and its strings name them (the control pad's string ids), in h3tu_row_names' order */
static char const *const h3tu_row_items[H3_THEATER_ROWS] =
{
	"play_film", "pause_film", "replay_film", "skip_back", "skip_forward", "record_clip", "stop_recording", "end_preview",
	"take_screenshot", "eject",
};

/* the question's words by their string ids' names: its title, its line, its answers */
enum { H3TU_TITLE, H3TU_MESSAGE, H3TU_YES, H3TU_NO, NUMBER_OF_H3TU_QUESTION_WORDS };

static char const *const h3tu_question_names[NUMBER_OF_H3TU_QUESTION_WORDS] =
{
	"in_theater_leave_title", "in_theater_leave", "global_yes", "global_no",
};

static struct
{
	/* each row's words (the director's strings), the question's (the dialog's, else any) */
	char rows[H3_THEATER_ROWS][H3TU_WORDS];
	char question[NUMBER_OF_H3TU_QUESTION_WORDS][H3TU_WORDS];
	/* the datasource's rows in its order (indices into h3tu_row_names; NONE a name not the Theater's) */
	short order[H3FU_MAXIMUM_ROWS], order_count;
	/* the pad screen's texts' words (its own strings, through the cache: MCC's maps too) */
	char texts[H3FU_MAXIMUM_TEXTS][H3TU_WORDS];
} h3tu;

/* ---------- private code: the load */

/* a string's words (UTF-8, its markup left out) as plain bytes: ASCII kept, the rest left out */
static void h3tu_words_copy(char *out, int size, char const *text)
{
	int n = 0;

	for (; text && *text && n < size - 1; text++)
	{
		if (*text == '<')
		{
			while (*text && *text != '>')
				text++;
			if (!*text)
				break;
			continue;
		}
		if ((unsigned char)*text >= 0x20 && (unsigned char)*text < 0x7F)
			out[n++] = *text;
	}
	out[n] = 0;
}

/* a string id's words in a string list's range first (the screen's own), else in any of the map's */
static boolean h3tu_words_read(struct h3_cache *cache, char const *name, long first, long count, char *out, int size)
{
	unsigned long id = h3_cache_string_id(cache, name);
	char const *text = NULL;

	out[0] = 0;
	if (!id)
		return FALSE;
	if (count > 0)
		text = h3_cache_locale_text(cache, id, first, count);
	if (!text)
		text = h3_cache_locale_text(cache, id, 0, 0);
	if (!text || string_has_token(text))
		return FALSE;
	h3tu_words_copy(out, size, text);
	return out[0] != 0;
}

/* the datasource's rows in its order (dsrc: elements 0x10 of 0x28, each one's values 0x18 of 8 - a name, its value) */
static void h3tu_order_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'dsrc', "ui\\halox\\director\\saved_film_control_buttons"), count, k;
	unsigned long elements;
	struct h3_cache_tag t;

	h3tu.order_count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x10, 0x28, &count, &elements))
		return;
	for (k = 0; k < count && h3tu.order_count < H3FU_MAXIMUM_ROWS; k++)
	{
		long values, j;
		unsigned long pairs;
		short row = NONE, r;

		if (!h3_cache_block(cache, elements + 0x28 * (unsigned long)k + 0x18, 8, &values, &pairs))
			continue;
		for (j = 0; j < values && row == NONE; j++)
		{
			char key[48], value[48];

			name_of(cache, h3_cache_read32(cache, pairs + 8 * (unsigned long)j), key, sizeof(key));
			name_of(cache, h3_cache_read32(cache, pairs + 8 * (unsigned long)j + 4), value, sizeof(value));
			if (strcmp(key, "item"))
				continue;
			for (r = 0; r < H3_THEATER_ROWS; r++)
				if (!strcmp(value, h3tu_row_items[r]))
					row = r;
			if (h3fu_log())
				platform_log("h3 theater ui: datasource row %ld: %s%s", k, value, row == NONE ? " (not one of the Theater's)" : "");
		}
		h3tu.order[h3tu.order_count++] = row;
	}
}

/* (h3fu_set the Theater's) */
static void h3tu_load(void)
{
	static char const *const names[NUMBER_OF_H3PU_SCREENS] =
	{
		"ui\\halox\\director\\saved_film_control_pad", NULL, NULL, "ui\\halox\\dialog\\dialog",
	};
	struct h3_cache *cache;
	struct h3fu_raw raw;
	char why[H3_CACHE_WHY_SIZE], name[64];
	unsigned char *pixels;
	long first = 0, count = 0;
	short s, r;

	if (h3fu.tried && h3fu.scenario_index == global_scenario_index && h3fu.generation == halo_map_generation)
		return;
	h3fu_discard();
	memset(&h3tu, 0, sizeof(h3tu));
	h3fu.tried = TRUE;
	h3fu.scenario_index = global_scenario_index;
	h3fu.generation = halo_map_generation;
	if (!level_map_name(name, sizeof(name)))
		return;
	why[0] = 0;
	if (!(cache = h3_cache_open(h3_maps_directory_of(name), name, why, sizeof(why))))
	{
		platform_log("h3 theater ui: %s: %s: the Theater's plain film bar and pad", name, why);
		return;
	}
	/* (the 360's maps: their strings for the screens' own texts; MCC's: none, the words below are the cache's) */
	h3fs_load();
	if (!raw_open(&raw, name))
		memset(&raw, 0, sizeof(raw));
	colors_read(cache);
	for (s = 0; s < NUMBER_OF_H3PU_SCREENS; s++)
	{
		long tag = names[s] ? h3_cache_find_tag(cache, 'scn3', names[s]) : NONE;

		if (tag != NONE)
			screen_read(cache, &raw, tag, &h3fu.screens[s], 0);
	}
	h3tu_order_read(cache);
	/* the pad's texts' words: its own strings (the director's) */
	h3_cache_unic_range(cache, h3_cache_find_tag(cache, 'unic', "ui\\halox\\director\\strings"), &first, &count);
	for (r = 0; r < h3fu.screens[H3TU_PAD].text_count; r++)
	{
		struct h3fu_text const *t = &h3fu.screens[H3TU_PAD].texts[r];

		if (t->value_name[0])
			h3tu_words_read(cache, t->value_name, first, count, h3tu.texts[r], H3TU_WORDS);
	}
	/* the rows' words: the director's strings */
	for (r = 0; r < H3_THEATER_ROWS; r++)
	{
		h3tu_words_read(cache, h3tu_row_items[r], first, count, h3tu.rows[r], H3TU_WORDS);
		if (h3fu_log())
			platform_log("h3 theater ui: row %s: \"%s\"", h3tu_row_names[r], h3tu.rows[r]);
	}
	/* the question's: the dialog's strings first */
	first = count = 0;
	h3_cache_unic_range(cache, h3_cache_find_tag(cache, 'unic', "ui\\halox\\dialog\\strings"), &first, &count);
	for (r = 0; r < NUMBER_OF_H3TU_QUESTION_WORDS; r++)
	{
		h3tu_words_read(cache, h3tu_question_names[r], first, count, h3tu.question[r], H3TU_WORDS);
		if (h3fu_log())
			platform_log("h3 theater ui: question %s: \"%s\"", h3tu_question_names[r], h3tu.question[r]);
	}
	textures_read(cache);
	raw_close(&raw);
	h3_cache_close(cache);
	/* (its pixels in the heap: an address a texture's 32-bit field holds) */
	if ((pixels = malloc(4 * 4 * 4)) != NULL)
	{
		memset(pixels, 255, 4 * 4 * 4);
		h3fu.white = texture_new(4, 4, pixels);
		free(pixels);
	}
	h3fu.loaded = h3fu.white != NULL && h3fu.screens[H3TU_PAD].read;
	platform_log("h3 theater ui: %s: control pad %s, dialog %s, %d rows in the datasource, %ld textures%s", name,
		h3fu.screens[H3TU_PAD].read ? "read" : "not read", h3fu.screens[H3TU_DIALOG].read ? "read" : "not read", (int)h3tu.order_count,
		h3fu.texture_count, h3fu.loaded ? "" : ": the Theater's plain pad");
}

/* ---------- private code: the drawing */

static struct h3fu_list const *h3tu_list(struct h3fu_screen const *screen)
{
	struct h3fu_list const *list = h3pu_list(screen, "button_list");
	short k;

	for (k = 0; !list && k < screen->list_count; k++)
		if (!strcmp(screen->lists[k].datasource, "saved_film_control_buttons"))
			list = &screen->lists[k];
	return list;
}

static int h3tu_depth_compare(void const *a, void const *b)
{
	struct h3fu_bitmap const *da = *(struct h3fu_bitmap const *const *)a, *db = *(struct h3fu_bitmap const *const *)b;

	if (!da || !db)
		return da ? 1 : db ? -1 : 0;
	return (int)da->depth - (int)db->depth;
}

/* a skin's bitmap by its name, NULL */
static struct h3fu_bitmap const *h3tu_skin_bitmap(struct h3fu_list const *list, char const *name)
{
	short k;

	for (k = 0; k < list->skin_bitmap_count; k++)
		if (!strcmp(list->skin_bitmaps[k].name, name))
			return &list->skin_bitmaps[k];
	return NULL;
}

/* a row of the pad at its item's place: its picture the skin's bitmap of the row's name, under it the skin's
highlight where it is the focused one (the screen hides the other rows' pictures: only the one named shows) */
static void h3tu_row_draw(struct h3fu_list const *list, short place, char const *row, boolean focused)
{
	static float const lit[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float top = (float)(list->point[0] + list->row_top[place]), left = (float)(list->point[1] + list->row_left[place]);
	struct h3fu_bitmap const *picture = h3tu_skin_bitmap(list, row), *hilite = h3tu_skin_bitmap(list, "hilite");
	struct h3fu_bitmap const *order[2] = { hilite, picture };
	short k;

	if (!focused)
		order[0] = NULL;
	qsort((void *)order, 2, sizeof(order[0]), h3tu_depth_compare);
	for (k = 0; k < 2; k++)
		if (order[k])
			bitmap_draw(order[k], top + (float)order[k]->bounds[0], left + (float)order[k]->bounds[1], lit, 0.0f);
}

/* the pad's texts: the status line the focused row's words, the rest their own */
static void h3tu_texts_draw(struct h3fu_screen const *screen, char const *status)
{
	short k;

	for (k = 0; k < screen->text_count; k++)
	{
		struct h3fu_text const *t = &screen->texts[k];
		char const *words = !strcmp(t->name, "status") ? status : h3tu.texts[k];
		float argb[4];

		if (t->group[0] == '~' || !words || !words[0] || t->bounds[2] <= t->bounds[0])
			continue;
		text_color(t, 1.0f, argb);
		text_draw_ascii(words, t->bounds, argb, t->flags, t->font == 0 ? 1 : t->font);
	}
}

static void h3tu_pad_draw(struct h3_theater_view const *view)
{
	struct h3fu_screen const *screen = &h3fu.screens[H3TU_PAD];
	struct h3fu_list const *list = h3tu_list(screen);
	char const *status = "";
	short k, r;

	h3pu_bitmaps_draw(screen, "", 0);
	for (k = 0; list && k < view->row_count && k < list->rows; k++)
	{
		for (r = 0; r < H3_THEATER_ROWS && strcmp(h3tu_row_names[r], view->rows[k]); r++)
			;
		if (r == H3_THEATER_ROWS)
			continue;
		h3tu_row_draw(list, k, h3tu_row_items[r], k == view->focus);
		if (k == view->focus)
			status = h3tu.rows[r];
	}
	h3tu_texts_draw(screen, status);
}

/* the exit's question in the pause menu's question box (the answers 0 yes, 1 no) */
static void h3tu_question_draw(struct h3_theater_view const *view)
{
	struct h3_pause_ui_view question;

	memset(&question, 0, sizeof(question));
	snprintf(question.title, sizeof(question.title), "%s", h3tu.question[H3TU_TITLE]);
	snprintf(question.message, sizeof(question.message), "%s", h3tu.question[H3TU_MESSAGE]);
	snprintf(question.answers[0], sizeof(question.answers[0]), "%s", h3tu.question[H3TU_YES]);
	snprintf(question.answers[1], sizeof(question.answers[1]), "%s", h3tu.question[H3TU_NO]);
	question.answer = view->answer;
	h3pu_question_draw(&question);
}

/* ---------- public code */

/* HALO_H3_THEATER_MAP_UI=1: the film bar and the control pad drawn from the map's own tags. Off by default: the bar's
meter and its anchor's place, and the pad's rows' words, are not drawn right yet - h3_theater.c draws its plain ones */
static boolean h3tu_map_ui(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		char const *setting = getenv("HALO_H3_THEATER_MAP_UI");

		wanted = setting && atoi(setting) ? 1 : 0;
	}
	return wanted == 1;
}

boolean h3_theater_ui_bar_draw(struct h3_theater_view const *view)
{
	float tick = 1.0f / 30.0f, length;

	if (!view || !h3tu_map_ui())
		return FALSE;
	length = (float)MAX(view->length, 1);
	/* (Halo 3's: the played share; a clip's start - the earliest of the film's marks - the progress) */
	return h3_hud_saved_film_draw(0, tick * length, tick * (float)view->tick,
		(float)(view->clip_state == 2 ? view->clip_start : view->tick) / length, (float)view->tick / length, view->speed);
}

boolean h3_theater_ui_pad_draw(struct h3_theater_view const *view)
{
	boolean loaded;

	if (!view || !view->pad_open || !h3tu_map_ui())
		return FALSE;
	h3fu_set = &h3fu_sets[H3FU_SET_THEATER];
	h3tu_load();
	loaded = h3fu.loaded && (!view->asking_exit || (h3tu.question[H3TU_MESSAGE][0] && h3tu.question[H3TU_YES][0] && h3tu.question[H3TU_NO][0]));
	h3fu_set = &h3fu_sets[H3FU_SET_FORGE];
	if (!loaded)
		return FALSE;
	h3pu.shift = 0.0f;
	h3pu.width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	h3pu.height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (h3pu.width < 16.0f || h3pu.height < 16.0f)
		return FALSE;
	h3fu_scale = MIN(h3pu.width / (float)H3FU_FRAME_WIDTH, h3pu.height / (float)H3FU_FRAME_HEIGHT);
	h3fu_left = 0.5f * (h3pu.width - h3fu_scale * (float)H3FU_FRAME_WIDTH);
	h3fu_top = 0.5f * (h3pu.height - h3fu_scale * (float)H3FU_FRAME_HEIGHT);
	h3fu_set = &h3fu_sets[H3FU_SET_THEATER];
	h3tu_pad_draw(view);
	if (view->asking_exit)
		h3tu_question_draw(view);
	h3fu_set = &h3fu_sets[H3FU_SET_FORGE];
	return TRUE;
}
