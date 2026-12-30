/*
H3_THEATER_UI.INC (h3_forge_ui.c)

The Theater's film bar and control pad (h3_theater.h) as the level's own
tags have them, read by h3_forge_ui.c's reader into a set of their own:
- the film bar: the map's saved film HUD, ui\chud\saved_film, drawn by
  h3_hud.c with the film's external inputs as Halo 3 fills them (its length
  and position in seconds, how far it has played, a clip's start);
- the control pad: ui\halox\director\saved_film_control_pad. Its
  button_list shows the saved_film_control_buttons datasource's elements
  that are not disabled, each at the next of the list's item places: of an
  item's bitmaps - the skin's, one for every element - only the one named
  as the element's "item" value shows, and the skin's highlight on the
  focused one. A bitmap's sprite is its animation collection's for the
  item's state: the focused state's sprite animation's frame, the unfocused
  state's, or as the widget stands for a disabled item. The status text is
  the focused element's "item" string, of the screen's own string list;
- the exit's question: the pause menu's dialog\dialog (h3_pause_ui.inc),
  its title, line and answers the strings of the interface globals' dialog
  in_game_exit_film_playback.
Every word is read by its string id with h3_cache.c's strings, so MCC's maps
and the Xbox 360's both have them.

Which elements are disabled is Halo 3's rule: play or pause by the speed,
restart in their place at the film's end; record a clip, or stop recording
while one is recorded (h3_theater.c's rows are these).

On unless HALO_H3_THEATER_MAP_UI=0, and FALSE for a map without the tags:
h3_theater.c draws its plain bar and pad.
*/

enum
{
	H3TU_PAD,
	/* (the question box at the pause menu's place: h3pu_question_draw draws it) */
	H3TU_DIALOG = H3PU_DIALOG,
	H3TU_WORDS = 128,
	/* a widget's states in its animation collection (wacd: a reference each, 0x10 apart) */
	H3TU_STATE_FOCUSED = 0,
	H3TU_STATE_UNFOCUSED,
	NUMBER_OF_H3TU_STATES,
};

/* the Theater's rows (h3_theater.h's names) and the datasource's elements they are, by their "item" values */
static struct { char const *row, *item; } const h3tu_rows[] =
{
	{ "take_screenshot", "take_screenshot" }, { "start_recording", "record_clip" }, { "set_end", "stop_recording" },
	{ "skip_back", "skip_back" }, { "play", "play_film" }, { "pause", "pause_film" }, { "replay", "replay_film" },
	{ "skip_forward", "skip_forward" }, { "exit", "eject" },
};

/* the question's words: its title, its line, its answers (the dialog's first and second items) */
enum { H3TU_TITLE, H3TU_MESSAGE, H3TU_YES, H3TU_NO, NUMBER_OF_H3TU_QUESTION_WORDS };

static struct
{
	/* the datasource's elements in its order: each one's "item" value, its name and its words (the pad's strings) */
	struct { char item[32]; wchar_t words[H3TU_WORDS]; } elements[H3FU_MAXIMUM_ROWS];
	short element_count;
	/* the list's skin's bitmaps' sprites by state (the list's skin_bitmaps' order; NONE: as the widget stands) */
	short frames[16][NUMBER_OF_H3TU_STATES];
	/* the pad screen's texts' own words */
	wchar_t texts[H3FU_MAXIMUM_TEXTS][H3TU_WORDS];
	char question[NUMBER_OF_H3TU_QUESTION_WORDS][H3TU_WORDS];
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

/* a string id's words in a string list's range first (the screen's own), else in any of the map's: NULL none, or
words with a token the game fills */
static char const *h3tu_words(struct h3_cache *cache, unsigned long id, long first, long count)
{
	char const *text = NULL;

	if (!id || id == 0xFFFFFFFFUL)
		return NULL;
	if (count > 0)
		text = h3_cache_locale_text(cache, id, first, count);
	if (!text)
		text = h3_cache_locale_text(cache, id, 0, 0);
	return text && !string_has_token(text) ? text : NULL;
}

/* a screen's own string list's range (scn3: its string list 0x2C) */
static void h3tu_screen_strings(struct h3_cache *cache, long screen_tag, long *first, long *count)
{
	struct h3_cache_tag t;

	*first = *count = 0;
	if (screen_tag != NONE && h3_cache_tag_get(cache, screen_tag, &t))
		h3_cache_unic_range(cache, h3_cache_reference(cache, t.address + 0x2C), first, count);
}

/* the private-use letters a font does not have - the buttons' pictures of Halo 3's font package - left out of a line */
static void h3tu_wide_fit(wchar_t *text, short font)
{
	long in, out = 0;

	for (in = 0; text[in]; in++)
	{
		if (text[in] >= 0xE000 && text[in] <= 0xF8FF && !(h3_font_ready() && (h3_font_has(font, text[in]) || h3_font_has(1, text[in]))))
		{
			/* (and the space after it) */
			if (text[in + 1] == ' ')
				in++;
			continue;
		}
		text[out++] = text[in];
	}
	text[out] = 0;
}

/* the datasource's elements in its order (dsrc: elements 0x10 of 0x28, each one's string values 0x18 of 8 - a name,
its value: "item" the element's), their words the screen's strings of the values */
static void h3tu_elements_read(struct h3_cache *cache, long first, long string_count)
{
	long tag = h3_cache_find_tag(cache, 'dsrc', "ui\\halox\\director\\saved_film_control_buttons"), count, k;
	unsigned long elements;
	struct h3_cache_tag t;

	h3tu.element_count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x10, 0x28, &count, &elements))
		return;
	for (k = 0; k < count && h3tu.element_count < H3FU_MAXIMUM_ROWS; k++)
	{
		long values, j;
		unsigned long pairs;
		short e = h3tu.element_count++;

		h3tu.elements[e].item[0] = 0;
		h3tu.elements[e].words[0] = 0;
		if (!h3_cache_block(cache, elements + 0x28 * (unsigned long)k + 0x18, 8, &values, &pairs))
			continue;
		for (j = 0; j < values; j++)
		{
			char key[48];
			unsigned long value = h3_cache_read32(cache, pairs + 8 * (unsigned long)j + 4);
			char const *words;

			name_of(cache, h3_cache_read32(cache, pairs + 8 * (unsigned long)j), key, sizeof(key));
			if (strcmp(key, "item"))
				continue;
			name_of(cache, value, h3tu.elements[e].item, sizeof(h3tu.elements[e].item));
			if ((words = h3tu_words(cache, value, first, string_count)) != NULL)
				wide_from_utf8(h3tu.elements[e].words, H3TU_WORDS, words);
			if (h3fu_log())
				platform_log("h3 theater ui: datasource element %ld: %s%s", k, h3tu.elements[e].item, words ? "" : " (no words)");
			break;
		}
	}
}

/* a bitmap widget's sprite in a state: its animation collection's (wacd, the widget's 0x2C) animation of the state
(wgan), that one's sprite animation (wspr, 0x58), its first key's sprite (keys 0x4 of 0x14: a time, a 16-bit sprite). NONE:
no animation of that state - the widget as it stands */
static short h3tu_state_frame(struct h3_cache *cache, unsigned long widget, short state)
{
	long collection = h3_cache_reference(cache, widget + 0x2C), animation, sprites, count;
	unsigned long keys;
	struct h3_cache_tag t;

	if (collection == NONE || !h3_cache_tag_get(cache, collection, &t) || t.group_tag != 'wacd')
		return NONE;
	animation = h3_cache_reference(cache, t.address + 0x10 * (unsigned long)state);
	if (animation == NONE || !h3_cache_tag_get(cache, animation, &t) || t.group_tag != 'wgan')
		return NONE;
	sprites = h3_cache_reference(cache, t.address + 0x58);
	if (sprites == NONE || !h3_cache_tag_get(cache, sprites, &t) || t.group_tag != 'wspr' ||
		!h3_cache_block(cache, t.address + 0x4, 0x14, &count, &keys) || count < 1)
	{
		return NONE;
	}
	return h3_cache_read16(cache, keys + 4);
}

/* the button list's skin's bitmaps' sprites by state (scn3: groups 0x5C of 0x6C, a group's lists 0x3C of 0x80; a
list's name 0x14 and skin 0x40; skn3: bitmaps 0x10 of 0x6C) */
static void h3tu_frames_read(struct h3_cache *cache, long screen_tag)
{
	struct h3_cache_tag t;
	long group_count, list_count, bitmap_count, g, l, k;
	unsigned long groups, lists, bitmaps;
	short s;

	for (k = 0; k < (long)NUMBEROF(h3tu.frames); k++)
		for (s = 0; s < NUMBER_OF_H3TU_STATES; s++)
			h3tu.frames[k][s] = NONE;
	if (screen_tag == NONE || !h3_cache_tag_get(cache, screen_tag, &t) || !h3_cache_block(cache, t.address + 0x5C, 0x6C, &group_count, &groups))
		return;
	for (g = 0; g < group_count; g++)
	{
		if (!h3_cache_block(cache, groups + 0x6C * (unsigned long)g + 0x3C, 0x80, &list_count, &lists))
			continue;
		for (l = 0; l < list_count; l++)
		{
			char name[48];
			long skin = h3_cache_reference(cache, lists + 0x80 * (unsigned long)l + 0x40);

			name_of(cache, h3_cache_read32(cache, lists + 0x80 * (unsigned long)l + 0x14), name, sizeof(name));
			if (strcmp(name, "button_list") || skin == NONE || !h3_cache_tag_get(cache, skin, &t) || t.group_tag != 'skn3' ||
				!h3_cache_block(cache, t.address + 0x10, 0x6C, &bitmap_count, &bitmaps))
			{
				continue;
			}
			for (k = 0; k < bitmap_count && k < (long)NUMBEROF(h3tu.frames); k++)
			{
				for (s = 0; s < NUMBER_OF_H3TU_STATES; s++)
					h3tu.frames[k][s] = h3tu_state_frame(cache, bitmaps + 0x6C * (unsigned long)k, s);
				if (h3fu_log())
					platform_log("h3 theater ui: skin bitmap %ld: sprite %d focused, %d unfocused", k, (int)h3tu.frames[k][H3TU_STATE_FOCUSED],
						(int)h3tu.frames[k][H3TU_STATE_UNFOCUSED]);
			}
			return;
		}
	}
}

/* the exit's question: the interface globals' dialog of that name (wigl: dialogs 0xA8 of 0x28 - name 0, title 8,
line 0xC, its items 0x10 on), its words the dialog screen's strings */
static void h3tu_question_read(struct h3_cache *cache, long first, long string_count)
{
	long tag = h3_cache_find_tag(cache, 'wigl', NULL), count, k;
	unsigned long dialogs;
	struct h3_cache_tag t;
	short w;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0xA8, 0x28, &count, &dialogs))
		return;
	for (k = 0; k < count; k++)
	{
		unsigned long at = dialogs + 0x28 * (unsigned long)k;
		char name[48];

		name_of(cache, h3_cache_read32(cache, at), name, sizeof(name));
		if (strcmp(name, "in_game_exit_film_playback"))
			continue;
		for (w = 0; w < NUMBER_OF_H3TU_QUESTION_WORDS; w++)
		{
			h3tu_words_copy(h3tu.question[w], H3TU_WORDS, h3tu_words(cache, h3_cache_read32(cache, at + 8 + 4 * (unsigned long)w), first, string_count));
			if (h3fu_log())
				platform_log("h3 theater ui: question %d: \"%s\"", (int)w, h3tu.question[w]);
		}
		return;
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
	long tags[NUMBER_OF_H3PU_SCREENS], first = 0, count = 0;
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
	/* (the 360's maps: their strings for the dialog's legend; MCC's: none) */
	h3fs_load();
	if (!raw_open(&raw, name))
		memset(&raw, 0, sizeof(raw));
	colors_read(cache);
	for (s = 0; s < NUMBER_OF_H3PU_SCREENS; s++)
	{
		tags[s] = names[s] ? h3_cache_find_tag(cache, 'scn3', names[s]) : NONE;
		if (tags[s] != NONE)
			screen_read(cache, &raw, tags[s], &h3fu.screens[s], 0);
	}
	h3tu_screen_strings(cache, tags[H3TU_PAD], &first, &count);
	h3tu_elements_read(cache, first, count);
	h3tu_frames_read(cache, tags[H3TU_PAD]);
	for (r = 0; r < h3fu.screens[H3TU_PAD].text_count; r++)
	{
		struct h3fu_text const *t = &h3fu.screens[H3TU_PAD].texts[r];
		char const *words = h3tu_words(cache, t->value, first, count);

		if (words)
		{
			wide_from_utf8(h3tu.texts[r], H3TU_WORDS, words);
			h3tu_wide_fit(h3tu.texts[r], t->font);
		}
	}
	h3tu_screen_strings(cache, tags[H3TU_DIALOG], &first, &count);
	h3tu_question_read(cache, first, count);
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
	h3fu.loaded = h3fu.white != NULL && h3fu.screens[H3TU_PAD].read && h3tu.element_count > 0;
	platform_log("h3 theater ui: %s: control pad %s, dialog %s, %d elements in the datasource, %ld textures%s", name,
		h3fu.screens[H3TU_PAD].read ? "read" : "not read", h3fu.screens[H3TU_DIALOG].read ? "read" : "not read", (int)h3tu.element_count,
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

/* a skin's bitmap by its name: its index, NONE */
static short h3tu_skin_bitmap(struct h3fu_list const *list, char const *name)
{
	short k;

	for (k = 0; k < list->skin_bitmap_count; k++)
		if (!strcmp(list->skin_bitmaps[k].name, name))
			return k;
	return NONE;
}

/* an item of the pad at its place: the skin's bitmap of the element's name in the item's state's sprite, and the
skin's highlight where it is the focused one, the deeper first */
static void h3tu_item_draw(struct h3fu_list const *list, short place, char const *item, boolean focused, boolean enabled)
{
	static float const lit[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float top = (float)(list->point[0] + list->row_top[place]), left = (float)(list->point[1] + list->row_left[place]);
	short which[2], k;

	which[0] = h3tu_skin_bitmap(list, item);
	which[1] = focused ? h3tu_skin_bitmap(list, "hilite") : NONE;
	if (which[0] != NONE && which[1] != NONE && list->skin_bitmaps[which[1]].depth < list->skin_bitmaps[which[0]].depth)
	{
		short swap = which[0];

		which[0] = which[1];
		which[1] = swap;
	}
	for (k = 0; k < 2; k++)
	{
		struct h3fu_bitmap bitmap;
		short frame;

		if (which[k] == NONE)
			continue;
		bitmap = list->skin_bitmaps[which[k]];
		frame = which[k] < (short)NUMBEROF(h3tu.frames) && enabled ? h3tu.frames[which[k]][focused ? H3TU_STATE_FOCUSED : H3TU_STATE_UNFOCUSED] : NONE;
		if (frame != NONE)
			bitmap.sequence = frame;
		bitmap_draw(&bitmap, top + (float)bitmap.bounds[0], left + (float)bitmap.bounds[1], lit, 0.0f);
	}
}

/* the pad's texts: the status line (its first text of that name) the focused element's words, the rest their own */
static void h3tu_texts_draw(struct h3fu_screen const *screen, wchar_t const *status)
{
	boolean status_drawn = FALSE;
	short k;

	for (k = 0; k < screen->text_count; k++)
	{
		struct h3fu_text const *t = &screen->texts[k];
		wchar_t const *words = h3tu.texts[k];
		float argb[4];

		if (!words[0] && !status_drawn && !strcmp(t->name, "status"))
		{
			words = status;
			status_drawn = TRUE;
		}
		if (t->group[0] == '~' || !words || !words[0] || t->bounds[2] <= t->bounds[0])
			continue;
		text_color(t, 1.0f, argb);
		text_draw(words, t->bounds, argb, t->flags, t->font == 0 ? 1 : t->font);
	}
}

/* whether a row can be used where the film is (Halo 3's disabled items: no skip back at the film's start, none
forward at its end) */
static boolean h3tu_row_enabled(struct h3_theater_view const *view, char const *row)
{
	if (!strcmp(row, "skip_back"))
		return view->tick > view->first_tick;
	if (!strcmp(row, "skip_forward"))
		return !view->at_end && view->tick < view->length;
	return TRUE;
}

static void h3tu_pad_draw(struct h3_theater_view const *view)
{
	struct h3fu_screen const *screen = &h3fu.screens[H3TU_PAD];
	struct h3fu_list const *list = h3tu_list(screen);
	wchar_t const *status = L"";
	short e, place = 0;

	h3pu_bitmaps_draw(screen, "", 0, NULL);
	/* (the datasource's elements in its order, each one the Theater shows at the list's next place) */
	for (e = 0; list && e < h3tu.element_count && place < list->rows; e++)
	{
		short r, k;

		for (r = 0; r < (short)NUMBEROF(h3tu_rows) && strcmp(h3tu_rows[r].item, h3tu.elements[e].item); r++)
			;
		if (r == (short)NUMBEROF(h3tu_rows))
			continue;
		for (k = 0; k < view->row_count && strcmp(view->rows[k], h3tu_rows[r].row); k++)
			;
		if (k == view->row_count)
			continue;
		h3tu_item_draw(list, place++, h3tu.elements[e].item, k == view->focus, h3tu_row_enabled(view, view->rows[k]));
		if (k == view->focus)
			status = h3tu.elements[e].words;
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

/* whether every row the Theater shows is an element of the map's pad (else the plain pad: nothing is left out) */
static boolean h3tu_rows_known(struct h3_theater_view const *view)
{
	short k, r, e;

	for (k = 0; k < view->row_count; k++)
	{
		for (r = 0; r < (short)NUMBEROF(h3tu_rows) && strcmp(h3tu_rows[r].row, view->rows[k]); r++)
			;
		if (r == (short)NUMBEROF(h3tu_rows))
			return FALSE;
		for (e = 0; e < h3tu.element_count && strcmp(h3tu.elements[e].item, h3tu_rows[r].item); e++)
			;
		if (e == h3tu.element_count)
			return FALSE;
	}
	return TRUE;
}

/* ---------- public code */

/* the film bar and the control pad drawn from the map's own tags; HALO_H3_THEATER_MAP_UI=0: h3_theater.c's plain ones */
static boolean h3tu_map_ui(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		char const *setting = getenv("HALO_H3_THEATER_MAP_UI");

		wanted = setting && setting[0] && !atoi(setting) ? 0 : 1;
	}
	return wanted == 1;
}

boolean h3_theater_ui_bar_draw(struct h3_theater_view const *view)
{
	float tick = 1.0f / 30.0f, length, played;

	if (!view || !h3tu_map_ui())
		return FALSE;
	length = (float)MAX(view->length, 1);
	played = (float)view->tick / length;
	/* (Halo 3's: its progress the share played while it keeps no earlier state of the game to go back to - none is
	kept here -, and a clip's start while one is recorded) */
	return h3_hud_saved_film_draw(0, tick * length, tick * (float)view->tick, played, played,
		view->clip_state == 2 ? (float)view->clip_start / length : 0.0f);
}

boolean h3_theater_ui_pad_draw(struct h3_theater_view const *view)
{
	boolean loaded;

	if (!view || !view->pad_open || !h3tu_map_ui())
		return FALSE;
	h3fu_set = &h3fu_sets[H3FU_SET_THEATER];
	h3tu_load();
	loaded = h3fu.loaded && h3tu_list(&h3fu.screens[H3TU_PAD]) && h3tu_rows_known(view) &&
		(!view->asking_exit || (h3tu.question[H3TU_MESSAGE][0] && h3tu.question[H3TU_YES][0] && h3tu.question[H3TU_NO][0]));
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
