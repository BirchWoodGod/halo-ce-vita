/* forge_menu_halo3.inc: a part of forge_menu.c (included at its end).
Halo 3's own Forge screens (multiplayer round 13, halo2/h3_forge_ui.c): on a
Halo 3 multiplayer map the Forge menu's OBJECTS and PROPERTIES are drawn
with the map's sandbox screens (the object creation menu, the object
properties menu) - filled from the same state this menu keeps and driven by
the same input - in place of this menu's panel. LAYOUTS, SKY AND FOG and
OPTIONS have no Halo 3 screen and stay this menu's.

Nothing here runs outside Halo 3 mode (forge_menu_halo3_shown is FALSE),
and without HALO_HALO2 (a build with no Halo 2/3 mode) all of it is stubs. */

#ifdef HALO_HALO2
#include "halo2/h3_forge_ui.h"

boolean halo3_mode_active(void);

/* Halo 3's creation menu's categories (its datasource's, in its order) and
the port's Forge category each one is */
static struct
{
	char const *name;
	short category;
} const forge_menu_halo3_categories[] =
{
	{ "category_weapons", _forge_category_weapons },
	{ "category_vehicles", _forge_category_vehicles },
	{ "category_equipment", _forge_category_equipment },
	{ "category_scenery", _forge_category_scenery },
	{ "category_teleporters", _forge_category_teleporters },
	{ "category_spawners", _forge_category_spawning },
	{ "category_goals", _forge_category_objectives },
};

/* the creation menu's category (its index), and whether the budget
summary (X) is up, its row */
static struct
{
	short category;
	boolean summary;
	short summary_row;
} forge_menu_halo3;

/* whether this frame's Forge menu is Halo 3's screens */
static boolean forge_menu_halo3_shown(
	void)
{
	if (forge_menu.screen != _screen_game || !halo3_mode_active())
		return FALSE;
	if (forge_menu.tab != _game_tab_objects && forge_menu.tab != _game_tab_properties && forge_menu.tab != _game_tab_layouts)
		return FALSE;
	return h3_forge_ui_available();
}

static short forge_menu_halo3_category_count(
	void)
{
	short count = h3_forge_ui_category_count();

	return (short)MIN(count > 0 ? count : (short)NUMBEROF(forge_menu_halo3_categories), (short)NUMBEROF(forge_menu_halo3_categories));
}

/* the port's category of Halo 3's (index), its datasource name and header */
static short forge_menu_halo3_category_of(
	short index,
	char *name,
	int name_size,
	char *header,
	int header_size)
{
	short k;
	char own[48], words[96];

	index = (short)PIN(index, 0, NUMBEROF(forge_menu_halo3_categories) - 1);
	if (!h3_forge_ui_category(index, own, sizeof(own), words, sizeof(words)))
	{
		snprintf(own, sizeof(own), "%s", forge_menu_halo3_categories[index].name);
		snprintf(words, sizeof(words), "%s", forge_category_name(forge_menu_halo3_categories[index].category));
	}
	if (name)
		snprintf(name, (size_t)name_size, "%s", own);
	if (header)
		snprintf(header, (size_t)header_size, "%s", words);
	for (k = 0; k < (short)NUMBEROF(forge_menu_halo3_categories); k++)
	{
		if (!strcmp(own, forge_menu_halo3_categories[k].name))
			return forge_menu_halo3_categories[k].category;
	}
	return forge_menu_halo3_categories[index].category;
}

/* the creation menu's category taken: the port's OBJECTS on its objects */
static void forge_menu_halo3_category_go(
	short index)
{
	short count = forge_menu_halo3_category_count();

	forge_menu_halo3.category = (short)((index % count + count) % count);
	forge_menu.list_row[_game_tab_objects] = forge_menu_halo3_category_of(forge_menu_halo3.category, NULL, 0, NULL, 0);
	forge_menu.pane = TRUE;
	forge_menu.pane_row = 0;
	forge_menu.pane_first = 0;
}

/* an object's price ($10) and how many more of it may be placed (Halo 3's #), from
forge_halo3.inc's words ("$10 each, 1 of 4 placed"); FALSE when none */
static boolean forge_menu_halo3_item_numbers(
	struct forge_item const *item,
	int *price,
	int *left)
{
	int placed = 0, most = 0;

	*price = 0;
	*left = -1;
	if (item->cost[0] && sscanf(item->cost, "$%d each, %d of %d", price, &placed, &most) == 3)
	{
		*left = MAX(most - placed, 0);
		return TRUE;
	}
	return item->cost[0] && sscanf(item->cost, "$%d each, %d", price, &placed) == 2;
}

/* what a category's objects cost (each one placed at its price) */
static int forge_menu_halo3_category_spent(
	short category)
{
	short items = forge_category_item_count(category), index;
	int spent = 0;

	for (index = 0; index < items; index++)
	{
		struct forge_item item;
		int price, left;

		if (forge_category_item(category, index, &item) && forge_menu_halo3_item_numbers(&item, &price, &left))
			spent += price * item.placed;
	}
	return spent;
}

/* (handle, the menu open on a Halo 3 map) Halo 3's controls on its screens:
the creation menu's bumpers its categories, X the budget summary, Y the
port's LAYOUTS (and its other tabs); TRUE when taken */
static boolean forge_menu_halo3_handle(
	unsigned int pressed)
{
	if (!forge_menu_halo3_shown())
	{
		forge_menu_halo3.summary = FALSE;
		return FALSE;
	}
	/* (LAYOUTS: Halo 3's FORGE pane, driven as this menu's LAYOUTS - A saves or loads, Y deletes) */
	if (forge_menu.tab == _game_tab_layouts)
	{
		forge_menu_halo3.summary = FALSE;
		return FALSE;
	}
	if (pressed & GUIDE_INPUT_Y)
	{
		forge_menu_halo3.summary = FALSE;
		game_tab_go(_game_tab_layouts);
		sound(SOUND_FORWARD);
		return TRUE;
	}
	if (forge_menu_halo3.summary)
	{
		if (pressed & (GUIDE_INPUT_B | GUIDE_INPUT_X))
		{
			forge_menu_halo3.summary = FALSE;
			sound(SOUND_BACK);
		}
		else if (pressed & (GUIDE_INPUT_UP | GUIDE_INPUT_DOWN))
		{
			if (step_row(&forge_menu_halo3.summary_row, forge_menu_halo3_category_count(), (short)((pressed & GUIDE_INPUT_UP) ? -1 : 1)))
				sound(SOUND_CURSOR);
		}
		return TRUE;
	}
	if (pressed & GUIDE_INPUT_X)
	{
		forge_menu_halo3.summary = TRUE;
		forge_menu_halo3.summary_row = 0;
		sound(SOUND_FORWARD);
		platform_log("forge: Halo 3's budget summary");
		return TRUE;
	}
	if (forge_menu.tab != _game_tab_objects)
	{
		/* (PROPERTIES: the bumpers do nothing on Halo 3's screen) */
		return (pressed & (GUIDE_INPUT_LEFT_BUMPER | GUIDE_INPUT_RIGHT_BUMPER)) != 0;
	}
	/* (the creation menu: always a category's objects) */
	if (!forge_menu.pane || forge_menu.list_row[_game_tab_objects] !=
		forge_menu_halo3_category_of(forge_menu_halo3.category, NULL, 0, NULL, 0))
	{
		forge_menu_halo3_category_go(forge_menu_halo3.category);
	}
	if (pressed & (GUIDE_INPUT_LEFT_BUMPER | GUIDE_INPUT_RIGHT_BUMPER | GUIDE_INPUT_LEFT | GUIDE_INPUT_RIGHT))
	{
		forge_menu_halo3_category_go((short)(forge_menu_halo3.category + ((pressed & (GUIDE_INPUT_LEFT_BUMPER | GUIDE_INPUT_LEFT)) ? -1 : 1)));
		sound(SOUND_CURSOR);
		platform_log("forge: Halo 3's creation menu: %s", forge_category_name(forge_menu.list_row[_game_tab_objects]));
		return TRUE;
	}
	if (pressed & GUIDE_INPUT_B)
	{
		sound(SOUND_BACK);
		close_screen();
		return TRUE;
	}
	if ((pressed & GUIDE_INPUT_A) && forge_menu.pane_row >= forge_category_item_count(forge_menu.list_row[_game_tab_objects]))
	{
		sound(SOUND_ERROR);
		return TRUE;
	}
	/* (up, down and A: OBJECTS' pane's, game_handle) */
	return FALSE;
}

/* (forge.c's forge_draw, the menu open) Halo 3's screen drawn: TRUE when it was */
boolean forge_menu_halo3_draw(
	void)
{
	static struct h3_forge_ui_view view;
	short row;

	if (!forge_menu_halo3_shown())
		return FALSE;
	memset(&view, 0, sizeof(view));
	{
		float spent = 0.0f, budget = 0.0f;

		if (sscanf(forge_menu.view.money, "$%f / $%f", &spent, &budget) == 2)
			view.spent = spent, view.budget = budget;
	}
	if (forge_menu_halo3.summary)
	{
		/* (the budget summary: each category's money, the box the focused one's) */
		view.screen = H3_FORGE_UI_BUDGET;
		view.focus = forge_menu_halo3.summary_row;
		for (row = 0; row < forge_menu_halo3_category_count() && view.row_count < H3_FORGE_UI_ROWS; row++)
		{
			char header[96];
			short category = forge_menu_halo3_category_of(row, NULL, 0, header, sizeof(header));
			char *open = strchr(header, '<');

			if (open)
				*open = 0;
			snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s", header);
			snprintf(view.values[view.row_count], sizeof(view.values[0]), "$%d", forge_menu_halo3_category_spent(category));
			if (row == view.focus)
				snprintf(view.item, sizeof(view.item), "%s", header);
			view.row_count++;
		}
		if (view.budget > 0.0f)
			snprintf(view.description, sizeof(view.description), "$%.0f of the map's $%.0f spent, $%.0f left.", view.spent, view.budget,
				view.budget - view.spent);
		return h3_forge_ui_draw(&view);
	}
	if (forge_menu.tab == _game_tab_layouts)
	{
		/* (Halo 3's start menu FORGE pane: its own words for this menu's SAVE and SAVE AS NEW -
		"SAVE CHANGES", "SAVE AS NEW MAP..." -, then the map's layouts to load; its controls diagram) */
		short map_index = forge_menu.view.map_index;
		short count = map_index != NONE ? map_entry_count(map_index) : 0, k;
		char name[48], text[96];

		view.screen = H3_FORGE_UI_EDITOR;
		view.focus = forge_menu.list_row[_game_tab_layouts];
		snprintf(view.rows[0], sizeof(view.rows[0]), "SAVE CHANGES");
		snprintf(view.rows[1], sizeof(view.rows[1]), "SAVE AS NEW MAP...");
		for (k = 0; h3_forge_ui_editor_item(k, name, sizeof(name), text, sizeof(text)); k++)
		{
			if (!text[0])
				continue;
			if (!strcmp(name, "save_map"))
				snprintf(view.rows[0], sizeof(view.rows[0]), "%s", text);
			else if (!strcmp(name, "save_map_as"))
				snprintf(view.rows[1], sizeof(view.rows[1]), "%s", text);
		}
		view.row_count = NUMBER_OF_LAYOUTS_ACTIONS;
		for (k = 0; k < count && view.row_count < H3_FORGE_UI_ROWS; k++)
		{
			struct forge_store_entry const *entry = map_entry(map_index, k);
			short row = (short)(NUMBER_OF_LAYOUTS_ACTIONS + k);

			if (!entry)
				break;
			snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s%s", armed(row, GUIDE_INPUT_Y) ? "CONFIRM DELETE: " :
				armed(row, GUIDE_INPUT_A) ? "CONFIRM LOAD: " : forge_menu.view.file[0] && !strcmp(entry->file_name, forge_menu.view.file) ?
				"* " : "", entry->title);
			view.row_count++;
		}
		return h3_forge_ui_draw(&view);
	}
	if (forge_menu.tab == _game_tab_properties)
	{
		struct forge_properties properties;

		view.screen = H3_FORGE_UI_PROPERTIES;
		view.focus = forge_menu.list_row[_game_tab_properties];
		if (forge_properties_get(&properties))
		{
			snprintf(view.description, sizeof(view.description), "%s", properties.name);
			if (properties.has_position)
				snprintf(view.description, sizeof(view.description), "%s, at %.1f %.1f %.1f", properties.name, properties.position[0],
					properties.position[1], properties.position[2]);
		}
		for (row = 0; row < forge_property_count() && view.row_count < H3_FORGE_UI_ROWS; row++)
		{
			forge_property_text(row, view.rows[view.row_count], sizeof(view.rows[0]), view.values[view.row_count], sizeof(view.values[0]));
			view.row_count++;
		}
		if (!view.row_count)
			snprintf(view.description, sizeof(view.description), "Nothing held.");
		return h3_forge_ui_draw(&view);
	}
	view.screen = H3_FORGE_UI_CREATE;
	{
		short category = forge_menu_halo3_category_of(forge_menu_halo3.category, view.group, sizeof(view.group), view.title, sizeof(view.title));
		short items = forge_category_item_count(category);
		struct forge_item item;

		/* (the menu opened on another category - this menu's own -: Halo 3's of it) */
		if (forge_menu.list_row[_game_tab_objects] != category || !forge_menu.pane)
		{
			short k;

			for (k = 0; k < forge_menu_halo3_category_count(); k++)
				if (forge_menu_halo3_category_of(k, NULL, 0, NULL, 0) == forge_menu.list_row[_game_tab_objects])
					break;
			forge_menu_halo3_category_go(k < forge_menu_halo3_category_count() ? k : forge_menu_halo3.category);
			category = forge_menu_halo3_category_of(forge_menu_halo3.category, view.group, sizeof(view.group), view.title, sizeof(view.title));
			items = forge_category_item_count(category);
		}
		view.focus = forge_menu.pane_row;
		for (row = 0; row < items && view.row_count < H3_FORGE_UI_ROWS; row++)
		{
			int price, left;

			if (!forge_category_item(category, row, &item))
				break;
			snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s", item.name);
			if (forge_menu_halo3_item_numbers(&item, &price, &left))
			{
				snprintf(view.values[view.row_count], sizeof(view.values[0]), "$%d", price);
				if (left >= 0)
					snprintf(view.counts[view.row_count], sizeof(view.counts[0]), "%d", left);
			}
			else if (item.placed)
				snprintf(view.counts[view.row_count], sizeof(view.counts[0]), "%d", item.placed);
			view.row_count++;
		}
	}
	return h3_forge_ui_draw(&view);
}

/* (forge_menu_draw_prompts, the monitor's hints on a Halo 3 map) one line in Halo 3's style - its
legends' font and colour, a controller's buttons as Halo 3's own glyphs (U+E100 A, E101 B, E102 X,
E103 Y, E104 LB, E105 RB, E106 LT, E107 RT, E10A/E10B the d-pad's left/right, E10C Start, E10D
Back, E10F the right stick's click, E111 the right stick: the order its strings show, " Place",
" Delete", " Item Menu", " Fly Up", "Look / Rotate Item ") or the keyboard's key in brackets,
the words Halo 3's where it has them ("Pick Up", "Drop", "Item Menu", player and edit mode) - in
place of the port's bar of button pills. TRUE when drawn. HALO_H3_FORGE_HINTS=0: the port's bar */
static boolean forge_menu_halo3_prompts_draw(
	struct forge_hud_prompt const *prompts,
	short count)
{
	static wchar_t const glyphs[NUMBER_OF_UI_BUTTONS] =
	{
		0xE100, 0xE101, 0xE102, 0xE103, 0xE10C, 0xE106, 0xE107, 0xE104, 0xE105, 0xE10A, 0xE10B, 0xE10D,
	};
	static struct { char const *port; char const *halo3; } const words[] =
	{
		{ "GRAB", "Pick Up" }, { "LET GO", "Drop" }, { "FORGE MENU", "Item Menu" }, { "+ RS: SPARTAN", "Player Mode" },
		{ "+ RS: MONITOR", "Edit Mode" }, { "RS: NUDGE", "Nudge" }, { "RS: ROTATE", "Rotate" },
	};
	char const *setting = getenv("HALO_H3_FORGE_HINTS");
	wchar_t line[192];
	long length = 0;
	boolean keyboard;
	short index;

	if (!halo3_mode_active() || (setting && !atoi(setting)) || !h3_forge_ui_available())
		return FALSE;
	keyboard = ui_overlay_keyboard() != 0;
	for (index = 0; index < count && length < (long)NUMBEROF(line) - 48; index++)
	{
		char const *word = prompts[index].word, *source;
		char shown[64];
		boolean upper = TRUE;
		short w;

		if (!word)
			continue;
		if (length)
		{
			line[length++] = ' ';
			line[length++] = ' ';
			line[length++] = ' ';
		}
		if (keyboard && prompts[index].key != NONE && halo_forge_key_shown(prompts[index].key, shown, sizeof(shown)))
		{
			char cap[24];
			char const *c;

			key_cap(shown, cap, sizeof(cap));
			line[length++] = '[';
			for (c = cap; *c && length < (long)NUMBEROF(line) - 40; c++)
				line[length++] = (wchar_t)(unsigned char)*c;
			line[length++] = ']';
		}
		else
		{
			if (prompts[index].button >= 0 && prompts[index].button < NUMBER_OF_UI_BUTTONS)
				line[length++] = glyphs[prompts[index].button];
			/* (the stick's: its click with Back, or the stick) */
			if (!strncmp(word, "+ RS: ", 6))
				line[length++] = 0xE10F;
			else if (!strncmp(word, "RS: ", 4))
				line[length++] = 0xE111;
		}
		line[length++] = ' ';
		source = word;
		for (w = 0; w < (short)NUMBEROF(words); w++)
			if (!strcmp(word, words[w].port))
				source = words[w].halo3;
		if (source == word)
		{
			if (!strncmp(source, "+ RS: ", 6))
				source += 6;
			else if (!strncmp(source, "RS: ", 4))
				source += 4;
		}
		/* (the port's capitals as Halo 3's words: "SPEED: SLOW" "Speed: Slow") */
		for (; *source && length < (long)NUMBEROF(line) - 8; source++)
		{
			unsigned char c = (unsigned char)*source;

			if (source == word || source[-1] == ' ' || source[-1] == '/' || source[-1] == '(')
				upper = TRUE;
			line[length++] = (wchar_t)(!upper && c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
			upper = FALSE;
		}
	}
	line[length] = 0;
	return h3_forge_ui_hints_draw(line);
}

#else

static boolean forge_menu_halo3_prompts_draw(struct forge_hud_prompt const *prompts, short count) { (void)prompts; (void)count; return FALSE; }
static boolean forge_menu_halo3_shown(void) { return FALSE; }
static boolean forge_menu_halo3_handle(unsigned int pressed) { (void)pressed; return FALSE; }
boolean forge_menu_halo3_draw(void) { return FALSE; }

#endif
