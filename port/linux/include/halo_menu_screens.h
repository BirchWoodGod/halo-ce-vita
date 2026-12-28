/*
HALO_MENU_SCREENS.H

The Chupathingy menus' screens drawn on the overlay, as the Delta Guide is
(port/common/ui/game/menu_screens.c): Video Setup, Audio Setup, Network Setup
and Delta Privacy, and the screens of the other files in its table, in
place of their widgets while display.menus_engine is "overlay". Only with HALO_GUIDE (not on the
consoles, which have the Xbox's menus).
*/

#ifndef HALO_MENU_SCREENS_H
#define HALO_MENU_SCREENS_H

struct halo_ui_pointer;

/* the page of widgets named (its tag's name, "pc\\chupathingy\\settings\\
video_settings_screen") opened on the overlay instead, when
display.menus_engine says so: TRUE if it was */
boolean menu_screens_open_in_place_of(char const *tag_name);
/* whether one is up, taking the input; each frame: update (debug.menu_open's
"settings/video" and so on, to look at one), process, the pointer, render */
boolean menu_screens_active(void);
/* the Chupathingy main menu itself is the screen up (not one opened from it) */
boolean menu_screens_main_menu_up(void);
void menu_screens_update(boolean menu_open);
void menu_screens_process(void);
void menu_screens_pointer(struct halo_ui_pointer const *pointer);
void menu_screens_render(void);
/* whether the menus under the screen up are drawn (a question's, over the
screen it was asked from), or not (a page's, which covers them) */
boolean menu_screens_over_menus(void);
/* whether the screen up draws what the screen of widgets under it shows
(GAME SETUP's): that screen's game data still runs each frame, undrawn */
boolean menu_screens_widgets_shown(void);

/* ---------- the screens of the other files

A screen of the Chupathingy menus drawn by code: the widget it stands in for
(its tag's name), debug.menu_open's name for it, whether the menus are drawn
under it, and what it does when it opens, when a button is pressed (the
d-pad's and the stick's repeated while held, the others once), at the
pointer, and each frame to draw it. menu_screens.c's table lists them; one
is up at a time, until it calls menu_screens_close. */
struct menu_screen_class
{
	char const *tag_name;
	char const *debug_name;
	boolean over_menus;
	void (*open)(void);
	void (*press)(short button);
	void (*pointer)(struct halo_ui_pointer const *pointer);
	void (*render)(void);
	/* back after a screen of widgets it opened closed, or one of the table
	(NULL: nothing to do) */
	void (*resume)(void);
	/* each frame before the input: TRUE when it took the input itself (a
	key or button asked for), and the screen gets none (NULL: never) */
	boolean (*process)(void);
};

/* SELECT MAP's set and Y=SEARCH drawn over the Xbox's menus' cards, and a
click on them (TRUE: taken), menu_map_select.c */
void menu_map_select_xbox_render(void);
boolean menu_map_select_xbox_pointer(struct halo_ui_pointer const *pointer);

void menu_screens_close(void);
/* a screen of the table, or one not standing in for a widget (FIND GAME's),
opened by code over the screen of widgets up, in either menu set; FALSE
without the overlay */
boolean menu_screens_open_class(struct menu_screen_class const *class);
/* whether that screen is the one up */
boolean menu_screens_class_up(struct menu_screen_class const *class);

/* ---------- CONTROLS SETUP (menu_controls.c) opened by code over another
game's own menus, Halo 2's and Halo 3's settings rows: on a game's controls
(0 Halo's, 2 Halo 2's, 3 Halo 3's) and a device (0 the keyboard and mouse, 1
the controller, -1 the one used last); the keyboard and mouse's on the
MOUSE settings when mouse_settings. FALSE without the overlay (the
consoles, which have no such page) */
boolean menu_controls_open(int game, int device, boolean mouse_settings);
/* whether CONTROLS SETUP is the screen up: the menu it was opened over
takes no presses then */
boolean menu_controls_up(void);

/* ---------- FIND GAME (menu_find_game.c): the Multiplayer menu's row opens
its screen (FALSE: it can't search now, nor shows a search; the row's
description says why, menu_find_game_description) */
boolean menu_find_game_open(void);
wchar_t const *menu_find_game_description(void);
/* each frame (menu_screens_update): FIND GAME's link (halo://find/<playlist>)
taken once the menus are up and nothing of the overlay's but the main menu
is, and FIND GAME opened with that playlist chosen (a short line when it
isn't listed); the player's A searches, never the link */
void menu_find_game_link_update(boolean menu_open);
/* a screen of widgets (one not drawn on the overlay yet)
opened from the screen of the table up, over the menus under it; the screen
comes back when it closes. FALSE if it didn't open */
boolean menu_screens_open_widget(char const *name);
/* whether a screen waits so (the main menu, back under it, leaves the
profile being edited alone) */
boolean menu_screens_waiting(void);
/* milliseconds since the screen up opened (it takes no A at first: the A
that opened it) */
unsigned long menu_screens_open_time(void);
/* the controller of the button the screen up got last (0 before any) */
short menu_screens_controller(void);

/* the Xbox's question box over the shade, as QUIT's (menu_quit.c): its
header, its lines ("\n" between them), and its small B and A prompts
(their words, NULL none; their places given back, for the pointer), the box
width wide (0: its picture's own width), all at alpha */
void menu_screens_question(char const *header, char const *text, char const *cancel_word, char const *ok_word,
	float width, float cancel[4], float ok[4], unsigned int alpha);

/* ---------- Profiles' list (menu_functions.c's, as the widgets show it)
for its screen on the overlay (menu_profiles.c): read again on open, its
rows (the profiles, Create New Profile, DELTA where it shows), the row
chosen, a row's text, and the card of the row chosen; choosing one makes it
player 1's, deleting one asks first, DELTA opens Delta Profile */

enum
{
	_menu_profile_row_profile,
	_menu_profile_row_new,
	_menu_profile_row_delta,
};

#define MENU_PROFILE_DELTA_ROWS 5

struct menu_profile_card
{
	short kind;
	/* a profile's: its name (UTF-8), color, level, the difficulty it
	finished the campaign on (NONE: not yet), its look inverted, its
	button layout (controller_layout_preset_title's), and its "Delta:"
	line ("": none) */
	char name[48];
	short color;
	short level;
	short difficulty;
	boolean inverted;
	short button_preset;
	char delta_line[96];
	/* DELTA's: the title and its rows (label and value); color is player
	1's (NONE: none) */
	char delta_title[64];
	short delta_rows;
	char delta_label[MENU_PROFILE_DELTA_ROWS][96];
	char delta_value[MENU_PROFILE_DELTA_ROWS][48];
};

void pc_menu_profiles_open(void);
short pc_menu_profiles_items(void);
short pc_menu_profiles_chosen(void);
void pc_menu_profiles_choose(short item);
void pc_menu_profiles_row(short item, char *text, int size);
/* a row's kind (_menu_profile_row_*) and its Spartan: its profile's
color, NONE for the rows that aren't one */
short pc_menu_profiles_row_kind(short item);
short pc_menu_profiles_row_color(short item);
void pc_menu_profiles_card(struct menu_profile_card *card);
boolean pc_menu_profiles_select(short controller);
boolean pc_menu_profiles_delete_request(void);
boolean pc_menu_profiles_delete(void);
void pc_menu_profiles_delete_cancel(void);
boolean pc_menu_profiles_delta_open(void);

/* Create New Profile (ui_widget_event_handler_functions.c), as "new
campaign chosen" and "new campaign decision" make one for the widgets but
with no level named: the keyboard on a free name for controller's player;
then, once it closed, the profile made with the name typed and made player
1's (1), the keyboard cancelled (NONE), or not made (0) */
boolean ui_widget_port_new_profile_begin(short controller);
short ui_widget_port_new_profile_finish(void);

/* ---------- GAME SETUP and the game type editor (menu_functions.c's rows,
as the widgets show them) for their screens on the overlay
(menu_game_setup.c): the page shown (the editor's GENERAL to INDICATORS, or
GAME SETUP), each place's row (its label, its value, whether left and right
change it, a text field's text as typed), the place chosen, and the help
of the row chosen or the message in its place, as the screen of widgets'
rows were last filled; and a page of the editor opened in the one shown's
place, as its tab does */

enum
{
	_menu_host_page_general,
	_menu_host_page_players,
	_menu_host_page_weapons,
	_menu_host_page_vehicles,
	_menu_host_page_indicators,
	_menu_host_page_setup,
	NUMBER_OF_MENU_HOST_PAGES = _menu_host_page_setup
};

#define MENU_HOST_SLOTS 10

struct menu_host_view
{
	short page;
	short slot_count;
	short focused;
	/* co-op's GAME SETUP: no game type to edit (no Y) */
	boolean cooperative;
	/* GAME SETUP's HOST RULES open (its own title) */
	boolean rules;
	/* its BOTS open (its own title too) */
	boolean bots;
	boolean shown[MENU_HOST_SLOTS];
	boolean arrows[MENU_HOST_SLOTS];
	char label[MENU_HOST_SLOTS][64];
	char value[MENU_HOST_SLOTS][136];
	char help[400];
};

void pc_menu_host_view(struct menu_host_view *view);
boolean pc_menu_host_page_open(short page);

/* as a screen of widgets (its tag's name) draws them: its own picture and
its pictures alone (a title's), TRUE when it has a picture; and its
prompts, a word shown for each of words that names one of its prompt
widgets ("accept": chupathingy/prompts/accept), with its button, laid out as
the widgets lay them out (a wide key cap moves the pieces left of it), the
place of each word's button and word given back in places (when not NULL;
none: x0 above x1); FALSE when it has none */
boolean menu_screens_widget_frame(char const *tag_name);
boolean menu_screens_prompts(char const *tag_name, char const *const *words, short count, float places[][4]);
/* a settings row as row_widget (a row of tools/port_settings.py's: its
picture, its label and its spinner) draws it at x, y, the picture's lit
frame when lit: the label, and the value (NULL none) between the spinner's
arrows (arrows), each color 0 for the widget's own */
/* the plasma ui_widget.c adds to the picture of a list's item with the
focus, over its box */
void menu_screens_focus_plasma(float x0, float y0, float x1, float y1);
/* the same plasma over a list's panel (its description), as ui_widget.c
draws it there */
void menu_screens_panel_plasma(float x, float y, float width, float height);
/* the focus's plasma on a chosen row joined to a panel (its frame open on
the right, over the panel's edge): from the row's box at x0 to x1, where
the panel's plasma starts, square there so that the two are one */
void menu_screens_tab_plasma(float x0, float y0, float x1, float y1);
/* the panel's plasma with its left corners square where a chosen row joins
it there (top_left, bottom_left) */
void menu_screens_joined_panel_plasma(float x, float y, float width, float height, boolean top_left,
	boolean bottom_left);
void menu_screens_row(char const *row_widget, float x, float y, boolean lit, char const *label,
	unsigned int label_color, char const *value, unsigned int value_color, boolean arrows);
/* a page laid out as the settings pages (Video Setup's): the screen of
widgets' frame, menu_screens_widget_frame, of the screen up (else the title,
NULL none, the band and the prompts' bar drawn by code); and text's size
made smaller to fit width, never cut (the overlay's own text) */
void menu_screens_page_frame(char const *title);
/* the page's title alone, where menu_screens_page_frame draws it (a page
that draws the screens' gradient itself, with the band and bar in it) */
void menu_screens_page_title(char const *title);
float menu_screens_fitted_size(int font, float size, float width, char const *text);
/* the help in its widget (its box, font and color; color 0 its own) */
void menu_screens_help_widget(char const *widget, char const *help, unsigned int color);

/* ---------- a widget's look (menu_tags.c), to draw what it drew

A widget of the menus by its tag's name ("pc\\chupathingy\\prompts\\accept"):
its bounds (the menus' 640 by 480, before its parent's offset), its
picture's and its list arrows' bitmaps (their tags' names, NULL none) and
the arrows' bounds, its text's font (NULL none), color (RGBA, and with the
focus),
justification (0 left, 1 right, 2 centered) and offsets (x: its left only),
its own text (UTF-8, "" none) and its children's count; a child's widget
and its offset. FALSE when there is no such widget. */
struct menu_widget_look
{
	short x0, y0, x1, y1;
	char const *bitmap;
	char const *font;
	unsigned int text_color;
	/* (its text's while it has the focus: the menus' white) */
	unsigned int focus_color;
	short justification;
	short text_x, text_y;
	char const *header_bitmap;
	char const *footer_bitmap;
	short header[4], footer[4];
	short child_count;
	char text[192];
};

boolean pc_menu_widget_look(char const *name, struct menu_widget_look *look);
boolean pc_menu_widget_child(char const *name, short index, char const **child, short *x, short *y);
/* the index-th string of the widget's string list (UTF-8), "" and FALSE when
it has none */
boolean pc_menu_widget_string(char const *name, short index, char *text, int size);

/* text as the menus' text widgets draw it (ui_widget.c: draw_unicode_string
and the high-res text's glyphs), in font (a font tag's name, "ui\\large_ui"),
laid out in the box x0, y0 to x1, y1 by justification (as a look's), wrapped
at its right when wrap, color RGBA (white the menus' white, as a text
box's), each character after its drop shadow;
"\n" ends a line. Without the high-res text (display.high_res_text off) the
overlay's own text, as tall as the font's lines. FALSE (nothing drawn) when
there is no such font. _width: the width of its characters' cells (0
without the high-res text) */
boolean menu_text(char const *font, float x0, float y0, float x1, float y1, short justification, boolean wrap,
	unsigned int color, char const *text);
float menu_text_width(char const *font, char const *text);
/* where the text's last character ends, from where menu_text starts it (its
first character's own space before it counted, as menu_text_width doesn't) */
float menu_text_end(char const *font, char const *text);
/* the lines menu_text draws the text in, wrapped in a box width wide ("\n"
breaks counted; 0 for no text) */
int menu_text_line_count(char const *font, float width, char const *text);
/* the height of a line of the font's text (its lines' spacing) */
float menu_text_line_height(char const *font);
/* text in the menus' large font (ui\\large_ui) or small one, as a text widget
from x, y (its top) width wide draws it, aligned (UI_ALIGN_LEFT...) to x,
its right or its middle; never made smaller (a widget cuts it at its box) */
boolean menu_text_at(boolean small, float x, float y, float width, int align, unsigned int color, char const *text);

/* a widget's look drawn as ui_widget.c draws it, at x, y (its parent's
offset): its picture (frame: the bitmap's), its text (color 0: its own;
text NULL: its own), its list's arrows (a frame each, NONE: not drawn), or
the widget by its name with its own text and its children's, every one of
them as it is */
boolean menu_widget_picture(struct menu_widget_look const *look, short frame, float x, float y, unsigned int color);
boolean menu_widget_text(struct menu_widget_look const *look, float x, float y, unsigned int color, char const *text);
void menu_widget_arrows(struct menu_widget_look const *look, float x, float y, short left_frame, short right_frame,
	unsigned int color);
void menu_widget_draw(char const *name, float x, float y, short frame);

/* ---------- pictures (menu_pictures.c)

A bitmap of the game's, by its tag's name (ui.map's "ui\\shell\\bitmaps\\
alert_bkd", or the menus' own "pc\\..."), its index-th picture: drawn at x, y
(the menus' 640 by 480), width by height (0: the bitmap's own size), tinted
by color (0xFFFFFFFF as it is); FALSE when there is none. The menus' own art
is drawn from its PNG, at the window's resolution. _part draws the share
from u0, v0 to u1, v1 (0 to 1); _size gives a picture's size in the menus'
pixels. */
boolean menu_picture(char const *name, short index, float x, float y, float width, float height, unsigned int color);
boolean menu_picture_part(char const *name, short index, float u0, float v0, float u1, float v1, float x, float y,
	float width, float height, unsigned int color);
boolean menu_picture_size(char const *name, short index, short *width, short *height);
/* a bitmap the menus have past ui.map's tags (a map list's picture:
ui_map_list_picture), under a key of its own (its frame): its picture, the
art_width by art_height at its top left (the rest is its margin), drawn as
menu_picture_part draws one */
struct bitmap_data;
boolean menu_picture_bitmap(struct bitmap_data *bitmap, short key, short art_width, short art_height, float x,
	float y, float width, float height, unsigned int color);
/* as a widget from x0, y0 to x1, y1 draws its bitmap: one to a texel from
its top left, cut at the widget's edges, or stretched to them where the
widget is the larger (draw_bitmap_in_rect) (a frame of ui.map's the menus scale:
at its size and place, menu_tags.c) */
boolean menu_picture_in_widget(char const *name, short index, float x0, float y0, float x1, float y1,
	unsigned int color);

#endif
