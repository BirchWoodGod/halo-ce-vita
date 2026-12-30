/*
H3_FORGE_UI.H

Halo 3's own Forge interface: on a Halo 3 multiplayer
map, the map's sandbox screens (ui\halox\sandbox_ui\: the object creation
menu, the object properties menu, the budget screen, their lists, skins,
button keys and strings) drawn in place of the port's Forge panel
(forge_menu.c), and the map's Forge HUD. What they show is the port's Forge
(forge.c): forge_menu.c fills a view and h3_forge_ui_draw draws it in Halo
3's widgets. Desktop only (the Vita and the null build: stubs, FALSE).
*/

#ifndef H3_FORGE_UI_H
#define H3_FORGE_UI_H

enum
{
	H3_FORGE_UI_CREATE,          /* sandbox_object_creation_menu: categories, then a category's objects */
	H3_FORGE_UI_PROPERTIES,      /* sandbox_object_properties_menu: the object held's options */
	H3_FORGE_UI_BUDGET,          /* sandbox_budget_screen: what each category spent */
	H3_FORGE_UI_EDITOR,          /* start_menu_game_editor: the start menu's FORGE pane (save, save as new, new round...) */
	NUMBER_OF_H3_FORGE_UI_SCREENS
};

#define H3_FORGE_UI_ROWS 40
#define H3_FORGE_UI_NAME 64

struct h3_forge_ui_view
{
	short screen;
	/* the header (the creation menu's: the category, "WEAPONS (1 of 7)"; "" the screen's own) */
	char title[H3_FORGE_UI_NAME];
	/* the screen's hidden group shown (the creation menu's category list: "category_weapons"), "" none */
	char group[48];
	short row_count, focus;
	/* each row's name and its value (a price and a count, a property's value) */
	char rows[H3_FORGE_UI_ROWS][H3_FORGE_UI_NAME];
	char values[H3_FORGE_UI_ROWS][32];
	char counts[H3_FORGE_UI_ROWS][8];   /* (the creation menu's "#": how many more may be placed) */
	/* a row's value being changed: its arrows */
	boolean editing;
	/* the money: spent, the map's budget (0: none) */
	float spent, budget;
	/* the focused row's name and line (the budget screen's box, the properties' help) */
	char item[H3_FORGE_UI_NAME];
	char description[128];
};

/* whether Halo 3's Forge screens are there on this level (read as first
asked: a Halo 3 multiplayer map's own), FALSE elsewhere */
boolean h3_forge_ui_available(void);
/* the view drawn (the Forge menu's frame, over the game); FALSE when not drawn */
boolean h3_forge_ui_draw(
	struct h3_forge_ui_view const *view);
/* the creation menu's categories (its datasource's: category_weapons,
category_vehicles, ... category_goals), each one's datasource name and
Halo 3's header ("WEAPONS (1 of 7)"); FALSE past the last */
short h3_forge_ui_category_count(void);
boolean h3_forge_ui_category(
	short index,
	char *name,
	int name_size,
	char *header,
	int header_size);
/* a string id's words in the level's map's English locale (matg's: a
palette entry's display name, "Bubble Shield"), FALSE when it has none */
boolean h3_forge_ui_string(
	unsigned long id,
	char *out,
	int size);
/* a Halo 3 item's pickup lines, as the HUD's item messages take them (one;
a count of them, "%d"): Halo 3's words from the map's English locale
("Picked up a Spike Grenade") for the item whose string id is named name
("claymore_grenade"), else made in their pattern; FALSE when the map has no
words for name */
/* a Halo 3 weapon's picture in its prompts (a character of the HUD's font, from the map's own pick up prompt); 0 none */
unsigned short h3_forge_ui_weapon_picture(char const *weapon);
struct h3_cache;
boolean h3_forge_ui_pickup_text(
	struct h3_cache *cache,
	char const *name,
	wchar_t *one,
	int one_size,
	wchar_t *many,
	int many_size);
/* the HUD's line for a weapon picked up (its tag's last part, "sentinel_gun":
"Picked up a Sentinel Beam"), or for count rounds of it ("Picked up 8 shells
for Shotgun"), the level's map's own; FALSE when the map has none */
boolean h3_forge_ui_weapon_line(
	char const *weapon,
	long count,
	boolean ammunition,
	wchar_t *out,
	int size);
/* the map's English words for text, as stored (case aside; text ending in "...": the first
string starting with it); FALSE when the map has none */
boolean h3_forge_ui_words(
	char const *text,
	char *out,
	int size);
/* Halo 3's save-as name screen: title ("MAP VARIANT NAME"), its line, the name typed (a caret
after it); FALSE when not drawn */
boolean h3_forge_ui_name_draw(
	char const *title,
	char const *description,
	char const *name,
	boolean caret);
/* the name screen with an on-screen keyboard under the name, for a controller: rows of
keys (each key's label; "" no key), the focused key's row and column, and the legend's line (its
words after each button glyph: A, X, Y, B, Start - "" leaves one out); FALSE when not drawn */
enum { H3_FORGE_UI_KEY_ROWS = 6, H3_FORGE_UI_KEY_COLUMNS = 10 };
struct h3_forge_ui_keyboard
{
	short row_count, focus_row, focus_column;
	char keys[H3_FORGE_UI_KEY_ROWS][H3_FORGE_UI_KEY_COLUMNS][12];
	/* (a key's width in columns: the space bar's and the others' on the last row) */
	unsigned char span[H3_FORGE_UI_KEY_ROWS][H3_FORGE_UI_KEY_COLUMNS];
	char legend[5][16];
};
boolean h3_forge_ui_keyboard_draw(
	char const *title,
	char const *description,
	char const *name,
	boolean caret,
	struct h3_forge_ui_keyboard const *keyboard);
/* the start menu's FORGE pane's sidebar items (game_editor\sidebar_items):
the index-th one's name ("save_changes") and Halo 3's words for it ("SAVE
CHANGES"); FALSE past the last */
boolean h3_forge_ui_editor_item(
	short index,
	char *name,
	int name_size,
	char *text,
	int text_size);
/* the object properties screen's rows, Halo 3's order (its datasource's): the index-th one's name
("respawn_rate"), its words ("Respawn Rate") and its help line ("" none); FALSE past the last */
boolean h3_forge_ui_property(
	short index,
	char *name,
	int name_size,
	char *text,
	int text_size,
	char *help,
	int help_size);
/* the words the multiplayer globals give property name's value ("respawn_rate" 30: "30 Sec"); FALSE
when they give none */
boolean h3_forge_ui_property_value(
	char const *name,
	long value,
	char *out,
	int size);
/* a property's next value from value, step one way or the other round the multiplayer globals' list (a value not
in it: the nearest of the list first); FALSE when the map has no such list (none, or a real range) */
boolean h3_forge_ui_property_step(
	char const *name,
	long value,
	short step,
	long *next);
/* a property whose values are a real range (the shapes' sizes): its least and most, stepped by a half as Halo 3's
menu does; FALSE when it is not one */
boolean h3_forge_ui_property_range(
	char const *name,
	float *minimum,
	float *maximum);
/* the monitor's button hints as one line of Halo 3's (its legends' font,
colour and button glyphs: U+E100 A ...), centred along the bottom of the
view, in place of the port's bar; FALSE when not drawn */
boolean h3_forge_ui_hints_draw(
	wchar_t const *line);

#endif
