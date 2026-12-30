/*
H3_MENU_THEATER.INC (included by h3_menu.c)

The Theater lobby's films, as Halo 3's:

- the lobby's FILM row opens SELECT FILM, the selection screen with the films' datasources: its categories in
  Halo 3's order where this engine has films of that kind - Recent Films (the newest 25 kept, h3_film.c), Film Clips,
  Multiplayer Films and Editor Films (the films saved: a clip, else by the game's engine, the sandbox's an editor
  film). Campaign Films and the file share are not listed: this engine records only multiplayer games and has no
  file share;
- A on a category, or right, moves into its films (newest first), each by its name; the focused film's description,
  map, game type, date and length under it. A on a film makes it the lobby's film; B or left back to the categories;
- X on a recent film not yet saved keeps it with the saved films (films/saved), the 360's "film can be saved" button
  key, then "film saved"; a saved film's key is its options (none offered here);
- the lobby: the film's name, its map's picture and game type's, its description, the 360's lobby status - no film
  chosen (theater_no_film), a film this build cannot play (theater_invalid_film: another build's, the Xbox 360's) -
  and START FILM, offered once a film that plays is chosen: h3_film_theater_play;
- a film left (h3_film_theater_returned): the front end opens on the Theater lobby again.
*/

#include "h3_film.h"
#include <time.h>

enum
{
	H3MF_FILMS = 64,
	/* (the categories: recent, clips, multiplayer, editor) */
	_h3mf_recent = 0,
	_h3mf_clips,
	_h3mf_multiplayer,
	_h3mf_editor,
	H3MF_CATEGORIES,
	/* (Halo 3's sandbox engine, the Forge's) */
	H3MF_ENGINE_SANDBOX = 5,
};

/* each category's strings (its datasource's title and description string ids) and its sprite of films_ui (Halo 3's
category image index: the recent films' 0, a saved category's its own - clip 2, multiplayer 4, editor 5) */
static struct { char const *name, *description, *fallback; short sprite; } const h3mf_categories[H3MF_CATEGORIES] =
{
	{ "recent_films", "recent_films_description", "Recent Films", 0 },
	{ "film_clip", "film_clip_description", "Film Clips", 2 },
	{ "multiplayer_film", "multiplayer_film_description", "Multiplayer Films", 4 },
	{ "editor_film", "editor_film_description", "Editor Films", 5 },
};

/* the map's strings the Theater shows (read with the screens), by name */
enum
{
	_h3mf_select_film,
	_h3mf_no_items,
	_h3mf_no_items_in_category,
	_h3mf_can_be_saved,
	_h3mf_saved,
	_h3mf_options,
	_h3mf_confirm_save,
	_h3mf_no_film,
	_h3mf_no_film_description,
	_h3mf_invalid_film,
	_h3mf_invalid_film_description,
	NUMBER_OF_H3MF_STRINGS
};
static char const *const h3mf_string_names[NUMBER_OF_H3MF_STRINGS][2] =
{
	{ "select_film", "SELECT FILM" }, { "recent_films_no_items", "There are no films." },
	{ "recent_films_no_items_in_category", "There are no films in this category." },
	{ "film_can_be_saved", "Save Film" }, { "film_saved", "Film Saved" }, { "film_options", "Film Options" },
	{ "confirm_film_save", "The film was saved." },
	{ "theater_no_film", "No film was selected. Select a film in the film list." }, { "theater_no_film_description", "" },
	{ "theater_invalid_film", "This film can't be played." }, { "theater_invalid_film_description", "" },
};

static struct
{
	struct h3_film_entry entries[H3MF_FILMS];
	long count;
	/* the lobby's film (its folder and file: found again in each new list), NONE none */
	short chosen;
	short chosen_folder;
	char chosen_file[256];
	/* SELECT FILM: the focused film of the category (an index of the category's films), NONE its categories focused */
	short sub;
	/* (the categories' and the strings' texts, the map's) */
	wchar_t category_names[H3MF_CATEGORIES][48];
	wchar_t category_descriptions[H3MF_CATEGORIES][H3M_TEXT];
	wchar_t strings[NUMBER_OF_H3MF_STRINGS][H3M_TEXT];
	/* (a recent film just kept: its file, for "film saved" on its row) */
	char saved_file[256];
	/* (a film left: the lobby opened again once the front end is up) */
	boolean back_next;
} h3mf = { { { 0 } }, 0, NONE, 0, { 0 }, NONE };

/* (SELECT FILM drawn: its films' column - the screen's subitem list - being drawn, the category whose films it lists) */
static boolean h3mf_column;
static short h3mf_column_category;

/* (UTF-16 film names to the front end's text) */
static void h3mf_wide(wchar_t *out, long size, wchar_t const *in, long most)
{
	long k;

	for (k = 0; k < size - 1 && k < most && in[k]; k++)
		out[k] = in[k];
	out[k] = 0;
}

/* a string of the map's by its string id's name: the screen's range first, else anywhere; the fallback where none */
static void h3mf_named(struct h3_cache *cache, struct h3m_screen const *screen, char const *name, char const *fallback,
	wchar_t *out, long size)
{
	char const *raw = screen ? named_string_raw(cache, screen, name) : NULL;
	long i;

	for (i = 0; !raw && h3m.strings && i < h3m.string_count; i++)
	{
		char const *id = h3_cache_string(cache, h3m.strings[i].id);

		if (id && !strcmp(id, name))
			raw = h3m.string_data + h3m.strings[i].offset;
	}
	if (raw)
		wide_from_utf8(out, size, raw);
	else
		wide_from_ascii(out, size, fallback);
	/* (the disc's line breaks: "|n", with "|r" before some) */
	{
		long a, b;

		for (a = b = 0; out[a]; a++)
		{
			if (out[a] == L'|' && (out[a + 1] == L'n' || out[a + 1] == L'r'))
			{
				if (out[a + 1] == L'n')
					out[b++] = L'\n';
				a++;
				continue;
			}
			out[b++] = out[a];
		}
		out[b] = 0;
	}
}

/* (h3m_load) the Theater's strings, the map's */
static void h3mf_strings_read(struct h3_cache *cache, struct h3m_screen const *selection, struct h3m_screen const *lobby)
{
	short k;

	for (k = 0; k < H3MF_CATEGORIES; k++)
	{
		h3mf_named(cache, selection, h3mf_categories[k].name, h3mf_categories[k].fallback, h3mf.category_names[k],
			NUMBEROF(h3mf.category_names[k]));
		h3mf_named(cache, selection, h3mf_categories[k].description, "", h3mf.category_descriptions[k], H3M_TEXT);
	}
	for (k = 0; k < NUMBER_OF_H3MF_STRINGS; k++)
		h3mf_named(cache, k >= _h3mf_no_film ? lobby : selection, h3mf_string_names[k][0], h3mf_string_names[k][1], h3mf.strings[k],
			H3M_TEXT);
	if (getenv("HALO_H3_MENU_LOG"))
	{
		for (k = 0; k < NUMBER_OF_H3MF_STRINGS + H3MF_CATEGORIES; k++)
		{
			wchar_t const *text = k < H3MF_CATEGORIES ? h3mf.category_names[k] : h3mf.strings[k - H3MF_CATEGORIES];
			char shown[H3M_TEXT];
			long c;

			for (c = 0; c < H3M_TEXT - 1 && text[c]; c++)
				shown[c] = text[c] >= 0x20 && text[c] < 0x7F ? (char)text[c] : '?';
			shown[c] = 0;
			platform_log("h3 menu: theater: string %s \"%s\"", k < H3MF_CATEGORIES ? h3mf_categories[k].name :
				h3mf_string_names[k - H3MF_CATEGORIES][0], shown);
		}
	}
}

static boolean h3mf_in_category(struct h3_film_entry const *entry, short category)
{
	switch (category)
	{
	case _h3mf_recent: return entry->folder == H3_FILM_RECENT;
	case _h3mf_clips: return entry->folder == H3_FILM_SAVED && entry->clip;
	case _h3mf_multiplayer: return entry->folder == H3_FILM_SAVED && !entry->clip && entry->engine != H3MF_ENGINE_SANDBOX;
	case _h3mf_editor: return entry->folder == H3_FILM_SAVED && !entry->clip && entry->engine == H3MF_ENGINE_SANDBOX;
	}
	return FALSE;
}

/* a category's films (the list is newest first in each folder): how many, and the index of its nth (NONE past them) */
static short h3mf_category_count(short category)
{
	short count = 0;
	long k;

	for (k = 0; k < h3mf.count; k++)
		count += h3mf_in_category(&h3mf.entries[k], category);
	return count;
}

static short h3mf_category_film(short category, short nth)
{
	long k;

	for (k = 0; k < h3mf.count && nth >= 0; k++)
		if (h3mf_in_category(&h3mf.entries[k], category) && nth-- == 0)
			return (short)k;
	return NONE;
}

/* the films listed again (the lobby's film found in the new list) */
static void h3mf_list(void)
{
	long k;

	h3mf.count = h3_film_list(h3mf.entries, H3MF_FILMS);
	h3mf.chosen = NONE;
	for (k = 0; k < h3mf.count && h3mf.chosen_file[0]; k++)
		if (h3mf.entries[k].folder == h3mf.chosen_folder && !strcmp(h3mf.entries[k].file, h3mf.chosen_file))
			h3mf.chosen = (short)k;
	if (h3mf.chosen == NONE)
		h3mf.chosen_file[0] = 0;
	platform_log("h3 menu: theater: %ld films listed (%d recent, %d clips, %d multiplayer, %d editor)", h3mf.count,
		(int)h3mf_category_count(_h3mf_recent), (int)h3mf_category_count(_h3mf_clips), (int)h3mf_category_count(_h3mf_multiplayer),
		(int)h3mf_category_count(_h3mf_editor));
}

static struct h3_film_entry const *h3mf_chosen(void)
{
	return h3mf.chosen >= 0 && h3mf.chosen < h3mf.count ? &h3mf.entries[h3mf.chosen] : NULL;
}

/* whether a recent film is kept with the saved films too (a saved film of its file's name) */
static boolean h3mf_is_saved(struct h3_film_entry const *entry)
{
	long k;

	if (entry->folder != H3_FILM_RECENT)
		return TRUE;
	for (k = 0; k < h3mf.count; k++)
		if (h3mf.entries[k].folder == H3_FILM_SAVED && !strcmp(h3mf.entries[k].file, entry->file))
			return TRUE;
	return FALSE;
}

/* a film's map, as the disc names it; its game type (Halo 3's engine's name, the variant's own name beside it) */
static void h3mf_map_name(struct h3_film_entry const *entry, wchar_t *out, long size)
{
	h3o_map_name(entry->map, out, size);
}

static void h3mf_game_name(struct h3_film_entry const *entry, char *out, long size)
{
	char const *type = entry->engine == H3MF_ENGINE_SANDBOX ? "Forge" : NULL;
	char variant[64];
	long k;

	for (k = 0; !type && k < (long)NUMBEROF(h3m_types); k++)
		if (h3m_types[k].sprite == entry->engine)
			type = h3m_types[k].name;
	for (k = 0; k < (long)sizeof(variant) - 1 && k < (long)NUMBEROF(entry->variant) && entry->variant[k]; k++)
		variant[k] = entry->variant[k] < 0x80 ? (char)entry->variant[k] : '?';
	variant[k] = 0;
	if (type && variant[0] && _stricmp(type, variant))
		snprintf(out, (size_t)size, "%s (%s)", type, variant);
	else
		snprintf(out, (size_t)size, "%s", type ? type : variant[0] ? variant : "Unknown");
}

/* "12/27/2026 8:49 AM", "5:00" */
static void h3mf_date(struct h3_film_entry const *entry, char *out, long size)
{
	time_t when = (time_t)entry->date;
	struct tm *local = entry->date > 0 ? localtime(&when) : NULL;

	if (!local)
	{
		snprintf(out, (size_t)size, "-");
		return;
	}
	snprintf(out, (size_t)size, "%d/%d/%d %d:%02d %s", local->tm_mon + 1, local->tm_mday, local->tm_year + 1900,
		local->tm_hour % 12 ? local->tm_hour % 12 : 12, local->tm_min, local->tm_hour < 12 ? "AM" : "PM");
}

static void h3mf_length(struct h3_film_entry const *entry, char *out, long size)
{
	long seconds = entry->seconds > 0 ? entry->seconds : 0;

	if (seconds >= 3600)
		snprintf(out, (size_t)size, "%ld:%02ld:%02ld", seconds / 3600, (seconds / 60) % 60, seconds % 60);
	else
		snprintf(out, (size_t)size, "%ld:%02ld", seconds / 60, seconds % 60);
}

/* a film's name: its chdr's, else its file's */
static void h3mf_name(struct h3_film_entry const *entry, wchar_t *out, long size)
{
	char const *title = h3_level_display_name(entry->map);
	long k;

	h3mf_wide(out, size, entry->name, NUMBEROF(entry->name));
	/* (a film named by its level's file, as this build named them before, "070_waste": its level's own name) */
	for (k = 0; title && entry->map[k] && k < size - 1 && out[k] && (entry->map[k] | 0x20) == (out[k] | 0x20); k++)
		;
	if (title && k > 0 && !entry->map[k] && !out[k])
		wide_from_utf8(out, size, title);
	if (!out[0])
		wide_from_ascii(out, size, entry->file);
}

/* the film's lines: its description, then map, game type, date, length, players - and why it can't be played */
static void h3mf_details(struct h3_film_entry const *entry, wchar_t *out, long size)
{
	char game[96], date[48], length[24], line[512];
	wchar_t map[48];
	long n, k;

	h3mf_map_name(entry, map, NUMBEROF(map));
	h3mf_game_name(entry, game, sizeof(game));
	h3mf_date(entry, date, sizeof(date));
	h3mf_length(entry, length, sizeof(length));
	wide_from_ascii(out, size, entry->description);
	for (n = 0; out[n]; n++)
		;
	if (n && n < size - 1)
		out[n++] = L'\n';
	for (k = 0; map[k] && n < size - 1; k++)
		out[n++] = map[k];
	snprintf(line, sizeof(line), "\n%s\n%s\n%s, %d player%s%s%s%s", game, date, length, (int)entry->players, entry->players == 1 ? "" : "s",
		entry->clip ? "\nA film clip." : "", entry->playable ? "" : "\n", h3_film_unplayable_reason(entry));
	for (k = 0; line[k] && n < size - 1; k++)
		out[n++] = (wchar_t)(unsigned char)line[k];
	out[n] = 0;
}

/* SELECT FILM's rows: the categories */
static short h3mf_rows(void)
{
	return H3MF_CATEGORIES;
}

static void h3mf_choose(short index)
{
	struct h3_film_entry const *entry = index >= 0 && index < h3mf.count ? &h3mf.entries[index] : NULL;

	if (!entry)
		return;
	h3mf.chosen = index;
	h3mf.chosen_folder = entry->folder;
	snprintf(h3mf.chosen_file, sizeof(h3mf.chosen_file), "%s", entry->file);
	platform_log("h3 menu: theater: film %s/%s chosen (%s, %ld s%s%s)", entry->folder == H3_FILM_RECENT ? "recent" : "saved", entry->file,
		entry->map, entry->seconds, entry->clip ? ", a clip" : "", entry->playable ? "" : ", not playable here");
}

/* X on a recent film: kept with the saved films */
static boolean h3mf_save(short index)
{
	struct h3_film_entry entry;

	if (index < 0 || index >= h3mf.count || h3mf.entries[index].folder != H3_FILM_RECENT || h3mf_is_saved(&h3mf.entries[index]))
		return FALSE;
	entry = h3mf.entries[index];
	if (!h3_film_save(&entry))
		return FALSE;
	snprintf(h3mf.saved_file, sizeof(h3mf.saved_file), "%s", entry.file);
	platform_log("h3 menu: theater: film %s saved to the saved films", entry.file);
	h3mf_list();
	return TRUE;
}

/* START FILM: the lobby's film played */
static boolean h3mf_start(void)
{
	struct h3_film_entry const *entry = h3mf_chosen();

	if (!entry || !entry->playable)
	{
		platform_log("h3 menu: theater: %s", entry ? "the film can't be played here" : "no film chosen");
		return FALSE;
	}
	if (!h3_film_theater_play(entry))
	{
		platform_log("h3 menu: theater: %s did not start", entry->file);
		return FALSE;
	}
	platform_log("h3 menu: theater: START FILM: %s", entry->file);
	return TRUE;
}

/* whether START FILM is offered (a film chosen that plays here), and a row of SELECT FILM (a category with films; a film
that plays here) */
static boolean h3mf_start_offered(void)
{
	return h3mf_chosen() && h3mf_chosen()->playable;
}

static boolean h3mf_row_offered(short category, short row)
{
	short film;

	if (!h3mf_column)
		return row >= 0 && row < H3MF_CATEGORIES && h3mf_category_count(row) > 0;
	film = h3mf_category_film(category, row);
	return film != NONE && h3mf.entries[film].playable;
}

/* SELECT FILM's focused film: the films' column focused, the film there; else NONE */
static short h3mf_film_focused(short focus)
{
	return h3mf.sub != NONE ? h3mf_category_film(focus, h3mf.sub) : (short)NONE;
}

/* a text of SELECT FILM or of the Theater lobby, as Halo 3 fills it; FALSE: not one of the Theater's (drawn as before).
TRUE with no text: not shown */
static boolean h3mf_text(short which, short focus, struct h3m_text const *t, wchar_t *out, long size)
{
	struct h3_film_entry const *entry;
	short film;

	out[0] = 0;
	if (which == _h3m_screen_selection_film)
	{
		film = h3mf_film_focused(focus);
		entry = film != NONE ? &h3mf.entries[film] : NULL;
		if (!strcmp(t->name, "title"))
			memcpy(out, h3mf.strings[_h3mf_select_film], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
		else if (!strcmp(t->value_name, "description"))
		{
			if (entry)
				h3mf_details(entry, out, size);
			else if (focus >= 0 && focus < H3MF_CATEGORIES)
				memcpy(out, h3mf.category_descriptions[focus], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
		}
		/* (the films' column empty: the category's line, the recent films' own) */
		else if (!strcmp(t->name, "list_empty"))
		{
			if (focus >= 0 && focus < H3MF_CATEGORIES && !h3mf_category_count(focus))
				memcpy(out, h3mf.strings[focus == _h3mf_recent ? _h3mf_no_items : _h3mf_no_items_in_category], sizeof(wchar_t) *
					(size_t)MIN(size, H3M_TEXT));
		}
		/* (the button key under the films: a recent film's X keeps it - "film can be saved", "film saved" once it is -, a saved
		film's its options) */
		else if (!strcmp(t->name, "item_options"))
		{
			if (entry)
				memcpy(out, h3mf.strings[entry->folder == H3_FILM_SAVED ? _h3mf_options : h3mf_is_saved(entry) ? _h3mf_saved :
					_h3mf_can_be_saved], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
		}
		else
			return FALSE;
		out[size - 1] = 0;
		return TRUE;
	}
	entry = h3mf_chosen();
	if (!strcmp(t->name, "game_name"))
	{
		if (entry)
			h3mf_name(entry, out, size);
	}
	/* (the lobby's own lines: no film chosen; a film chosen that does not play here) */
	else if (!strcmp(t->name, "theater_no_film"))
	{
		if (!entry)
			memcpy(out, h3mf.strings[_h3mf_no_film_description], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
	}
	else if (!strcmp(t->name, "theater_invalid_film"))
	{
		if (entry && !entry->playable)
			memcpy(out, h3mf.strings[_h3mf_invalid_film_description], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
	}
	else if (!strcmp(t->value_name, "description"))
	{
		if (entry)
			h3mf_details(entry, out, size);
		else
			memcpy(out, h3mf.strings[_h3mf_no_film_description], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
	}
	else
		return FALSE;
	out[size - 1] = 0;
	return TRUE;
}

/* the Theater lobby's status: no film chosen, a film that can't be played, else ready (FALSE: dim) */
static boolean h3mf_status(wchar_t *out, long size)
{
	struct h3_film_entry const *entry = h3mf_chosen();

	if (!entry)
		memcpy(out, h3mf.strings[_h3mf_no_film], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
	else if (!entry->playable)
		memcpy(out, h3mf.strings[_h3mf_invalid_film], sizeof(wchar_t) * (size_t)MIN(size, H3M_TEXT));
	else if (!string_by_text("Ready", out, size))
		wide_from_ascii(out, size, "Ready");
	out[size - 1] = 0;
	return entry && entry->playable;
}

static void bitmap_draw(struct h3m_bitmap const *b, float top, float left, short sequence, short frame, float const *argb);
static struct h3m_picture const *picture_of(char const *name);
static void picture_draw(char const *name, struct h3m_bitmap const *b, float top, float left, float const *argb);

/* a film's map's picture (the disc's maps\images: m_<map>, the generic one where the map has none) */
static void h3mf_map_picture_draw(struct h3_film_entry const *entry, struct h3m_bitmap const *b, float const *color, float const *offset)
{
	char name[48];

	snprintf(name, sizeof(name), "m_%s", entry->map);
	if (!picture_of(name))
		snprintf(name, sizeof(name), "m");
	picture_draw(name, b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], color);
}

/* (the game type's sprite of gametypes_large_ui: Halo 3's engine index; NONE none) */
static short h3mf_engine_sprite(struct h3_film_entry const *entry)
{
	return entry->engine > 0 && entry->engine <= 10 ? (short)entry->engine : (short)NONE;
}

/* the Theater lobby's pictures with a film chosen: its map's in map_image's place, its game type's sprite, the unknown
film's picture left out. FALSE: drawn as before (no film chosen) */
static boolean h3mf_lobby_bitmap(struct h3m_bitmap const *b, float const *color, float const *offset)
{
	struct h3_film_entry const *entry = h3mf_chosen();

	if (!entry)
		return FALSE;
	if (!strcmp(b->name, "unknown_film_image") || !strcmp(b->name, "difficulty_image"))
		return TRUE;
	if (!strcmp(b->name, "map_image"))
	{
		h3mf_map_picture_draw(entry, b, color, offset);
		return TRUE;
	}
	if (!strcmp(b->name, "gametype_image"))
	{
		if (h3mf_engine_sprite(entry) != NONE)
			bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], -1, h3mf_engine_sprite(entry), color);
		return TRUE;
	}
	return FALSE;
}

/* SELECT FILM's pictures: the focused category's sprite of films_ui (Halo 3's category image index), a film's map in
map_image's place and its films_ui sprite (a film 0, a clip 1). FALSE: drawn as the screen's other bitmaps */
static boolean h3mf_selection_bitmap(struct h3m_bitmap const *b, short focus, float const *color, float const *offset)
{
	short film = h3mf_film_focused(focus);
	struct h3_film_entry const *entry = film != NONE ? &h3mf.entries[film] : NULL;

	if (!strcmp(b->name, "category_image"))
	{
		if (focus >= 0 && focus < H3MF_CATEGORIES)
			bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], -1, h3mf_categories[focus].sprite, color);
		return TRUE;
	}
	if (!strcmp(b->name, "map_image"))
	{
		if (entry)
			h3mf_map_picture_draw(entry, b, color, offset);
		return TRUE;
	}
	if (!strcmp(b->name, "film_image"))
	{
		if (entry)
			bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], -1, (short)(entry->clip ? 1 : 0), color);
		return TRUE;
	}
	return FALSE;
}

/* SELECT FILM opened on the lobby's film's category (none: the recent films), its films' column on the film */
static short h3mf_category_of_chosen(void)
{
	struct h3_film_entry const *entry = h3mf_chosen();
	short category;

	for (category = 0; entry && category < H3MF_CATEGORIES; category++)
		if (h3mf_in_category(entry, category))
			return category;
	return _h3mf_recent;
}

static short h3mf_sub_of_chosen(short category)
{
	short nth, count = h3mf_category_count(category);

	for (nth = 0; nth < count; nth++)
		if (h3mf_category_film(category, nth) == h3mf.chosen)
			return nth;
	return 0;
}

/* the Theater lobby's focus as it opens: START FILM with a film that plays, else FILM */
static short h3mf_lobby_focus(void)
{
	return h3mf_start_offered() ? _h3m_side_start : _h3m_side_choice;
}

/* (a film left, the front end up again: the Theater lobby over the main menu, its film still chosen) */
static void h3mf_back(void)
{
	h3mf.back_next = FALSE;
	h3m.depth = 1;
	h3mf_list();
	screen_open(_h3m_screen_lobby_theater, h3mf_lobby_focus());
	h3m.leaving = NONE;
	platform_log("h3 menu: back to the Theater lobby (the film was left)");
}
