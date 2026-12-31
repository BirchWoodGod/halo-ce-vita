/*
UI_OVERLAY.H

The overlay (configure.py --game-browser, HALO_GAME_BROWSER): the screens
this port draws over the game's own (the game list's Online Games and its
Link Profile panel), at the window's resolution, after the game's
640x480 picture is scaled into it. A screen lays itself out in the menus'
640x480; the overlay maps that to the picture's place in the window, so
text and buttons are sharp at any size. ui_overlay.c.

Called from the game's thread while it draws a frame; drawn at that frame's
Present (d3d8_gl.c). Plain types only: the game's units (64-bit macOS
rewrites their long) and the platform's both call it.
*/

#ifndef __UI_OVERLAY_H
#define __UI_OVERLAY_H

enum
{
	UI_FONT_REGULAR,
	UI_FONT_BOLD,
	/* the menus' faces: their text's (the fonts of ui\large_ui and
	ui\small_ui, fonts.json: Cyborg Interface Gothic) and their titles'
	(as the menus' title pictures: Chupathingy Titles, or Cyborg Interface
	Gothic when display.title_font is "cyborg", drawn at the same capital
	height and baseline). A character they lack is drawn in Noto Sans Bold.
	UI_FONT_REGULAR and UI_FONT_BOLD are Noto Sans itself: no screen draws
	its text in them, which would show the player another face */
	UI_FONT_MENU,
	UI_FONT_MENU_SMALL,
	UI_FONT_TITLE,
	/* the Online menu style's (Saira Semi Condensed, port/assets/fonts):
	titles and rows; a character they lack is drawn in Noto Sans Bold */
	UI_FONT_ONLINE_TITLE,
	UI_FONT_ONLINE,
};

enum
{
	UI_ALIGN_LEFT,
	UI_ALIGN_CENTER,
	UI_ALIGN_RIGHT,
};

/* a controller's button, drawn as input.button_style names it: AUTO, as
the device the player last used names it, or one style for every pad
(DUKE, XBOX, PLAYSTATION, SWITCH; the keyboard keeps its key caps). The
Duke's, and a PlayStation pad's and a Switch pad's face buttons, by
DKrumpp's HD buttons (port/assets/buttons_hd, gem or flat:
input.button_look); else an Xbox-like pad's by snapchipper's icons (port/assets/prompts), a
Nintendo pad's as grey buttons with its own letters, a PlayStation pad's
face buttons by Kenney's Input Prompts, a Steam Deck's, a Steam
Controller's and a Wii U pad's every button by Kenney's, the others' as
dark pills, and the keyboard's as light key caps */
enum
{
	UI_BUTTON_A,
	UI_BUTTON_B,
	UI_BUTTON_X,
	UI_BUTTON_Y,
	UI_BUTTON_START,
	UI_BUTTON_LEFT_TRIGGER,
	UI_BUTTON_RIGHT_TRIGGER,
	UI_BUTTON_LEFT_SHOULDER,
	UI_BUTTON_RIGHT_SHOULDER,
	UI_BUTTON_DPAD_LEFT,
	UI_BUTTON_DPAD_RIGHT,
	UI_BUTTON_BACK,

	NUMBER_OF_UI_BUTTONS
};

/* colors are 0xRRGGBBAA */

/* a filled rectangle (radius: rounded corners); with two colors, from the
top's to the bottom's */
void ui_overlay_rect(float x, float y, float width, float height, float radius, unsigned int color);
/* what is gathered drawn into a framebuffer, the game's picture, in place of
the window */
void ui_overlay_present_to(unsigned int framebuffer, int width, int height);
int ui_overlay_pending(void);
void ui_overlay_gradient(float x, float y, float width, float height, float radius, unsigned int top,
	unsigned int bottom);
/* a rectangle's outline, thickness wide, inside it */
void ui_overlay_outline(float x, float y, float width, float height, float radius, float thickness,
	unsigned int color);

/* text (UTF-8) on one line, size its height in the 640x480 layout, y its
top; its width */
float ui_overlay_text(int font, float size, float x, float y, int align, unsigned int color, const char *text);
/* a character as the high-res text draws a font tag's (text_hires.c), the
game's text laid out by rasterizer_text_lay_out: the menu face (large) or
the small one drawn unit_scale units a font unit, unit_width as wide,
centred in the font tag's cell from cell_left, cell_width wide, on the
baseline */
void ui_overlay_tag_glyph(int large, unsigned int codepoint, float unit_scale, float unit_width, float cell_left,
	float cell_width, float baseline, unsigned int color);
float ui_overlay_text_width(int font, float size, const char *text);
/* text as a font shows it: the characters neither it nor Noto Sans Bold
has (Chinese, Japanese and Korean, among others) left out, as they are
drawn (none, rather than empty boxes), and the spaces around them made
one, none at either end (text_shown.h). Its length; 0 when it shows
nothing, which ui_overlay_text draws as "?" */
int ui_overlay_text_shown(int font, const char *text, char *out, int size);
/* a player's name as a font shows it: as ui_overlay_text_shown, or its
ASCII letters, or "Player" when nothing of it would show */
void ui_overlay_name_shown(int font, const char *name, char *out, int size);
/* text as the Xbox menus draw it: a soft glow of glow's color around it and
a drop shadow under it */
float ui_overlay_text_glow(int font, float size, float x, float y, int align, unsigned int color,
	unsigned int glow, const char *text);

/* the Xbox menus' pieces, drawn by code: a panel (rounded, its edge, a faint
inner glow; lit: brighter, with an outer glow), the band under a screen's
title (a bright rule, then a translucent field down to bottom) and the
prompt bar (a rule, then a dark strip down to bottom), the last two from
left to right */
void ui_overlay_panel(float x, float y, float width, float height, int lit);
void ui_overlay_band(float left, float right, float top, float bottom);
void ui_overlay_prompt_bar(float left, float right, float top, float bottom);

/* the Xbox menus' animated plasma (ui_widget.c's draw_bitmap_in_rect: the
interface's plasma noise map, twice, scrolling at two scales) filling a
rounded rectangle, tinted by color, its alpha the surface's: the Guide's
panels and rows. Drawn from the player's ui.map's map when it was given
(ui_overlay_plasma_source), else from a noise of the overlay's own. time:
the milliseconds clock it scrolls by (system_milliseconds) */
void ui_overlay_plasma(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int time);
/* the same plasma as the Chupathingy menus' pages of widgets draw it on a
list's chosen row and its panel (draw_bitmap_in_rect's combiners): the two
maps' threads where they meet, color's alpha at most, added over what is
under it, nothing elsewhere */
void ui_overlay_menu_plasma(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int time);
/* the same, each corner its own radius: radii top left, top right, bottom
left, bottom right (0.5 or less: square), so that two can meet along a
side with no gap or overlap: a chosen row's and its panel's */
void ui_overlay_menu_plasma_corners(float x, float y, float width, float height, const float radii[4],
	unsigned int color, unsigned int time);
/* (its part of the overlay's shaders, after a0, a1 and d: a plasma quad whose
radius, edge.y, is negative. The two maps' samples, at nine tenths, are
compared: w = (1 - 2 |a - b|) squared, then half of w and half of
(2w - 1) squared where w is over half, as the Xbox's combiners make it) */
#define UI_OVERLAY_MENU_PLASMA_GLSL(edge, color) \
	"\t\tif (" edge ".y < 0.0)\n" \
	"\t\t{\n" \
	"\t\t\tfloat w = clamp(1.0 - 1.8 * abs(a0 - a1), 0.0, 1.0);\n" \
	"\t\t\tw *= w;\n" \
	"\t\t\tfloat p = 0.5 * w + (w > 0.5 ? 0.5 * (2.0 * w - 1.0) * (2.0 * w - 1.0) : 0.0);\n" \
	"\t\t\treturn vec4(" color ".rgb, " color ".a * p * clamp(0.5 - d, 0.0, 1.0));\n" \
	"\t\t}\n"
/* the plasma's noise map: RGBA (rows from the top), width by height,
copied; serial names it (the same serial is not copied again) */
void ui_overlay_plasma_source(int serial, const unsigned char *pixels, int width, int height);
/* the plasma's noise map read from the game's texture of it (a bitmap's
hardware format, the texture cache's: the interface's plasma map), once:
nonzero if it was read */
int ui_overlay_plasma_from_texture(const void *hardware_format);
/* the Xbox dashboard's cellwall (as the TeamUIX site draws it: a mesh
pattern inside a slowly turning sphere, fogged to black; ui_overlay_cellwall.h)
filling a rectangle of the layout, seen through the layout's middle: motion
the sphere's turn (radians), the eye's place (x, y, about 0.12 and 0) and
the lines' brightness; side and front the lines' tint edge on and face on,
fill the color between them and its alpha (0xRRGGBBAA). 0 when this
renderer cannot draw it (OpenGL ES 2): the caller draws its plain backdrop */
int ui_overlay_cellwall(float x, float y, float width, float height, const float motion[4], unsigned int side,
	unsigned int front, unsigned int fill);
/* the color of the plasma's bright threads (0xRRGGBBAA, its alpha unused):
the theme's (ui_style_theme) */
void ui_overlay_plasma_thread(unsigned int color);

/* what is drawn from here on goes over what was drawn before at a lower
layer (0 to 5; each frame starts at 0): text is drawn over the shapes of
its layer, and under those of the layers above, as a dialog over a list.
The Guide alone draws on 4, over every other screen's dialogs, and its own
windows (Steam's sign-in) on 5, over the Guide */
void ui_overlay_layer(int layer);

/* a button's glyph, size high, at x (its left), y (its top); its width.
color's alpha dims it (a prompt that does nothing now) */
float ui_overlay_button(int button, float size, float x, float y, unsigned int color);
float ui_overlay_button_width(int button, float size);
/* the size of a screen's prompts' buttons ("A =SELECT"), the same on every
full screen: Online Games', the lobby's and Profiles' bars, the Xbox's
menus' footers, the Chupathingy menus' and the virtual keyboard's
(menu_tags.c), which drew theirs at their pictures' heights, three sizes
smaller (#1872); and the smaller size of the pause menu's and the
questions' prompts (ui.map's "a_butn_sm" pictures: "B =CANCEL A =OK"). As
the Duke's buttons (input.button_style "duke"), the size of the Xbox's own
pictures, which they stand for (ui_overlay.c) */
float ui_overlay_prompt_button_size(int small);
#define UI_PROMPT_BUTTON_SIZE ui_overlay_prompt_button_size(0)
#define UI_PROMPT_BUTTON_SIZE_SMALL ui_overlay_prompt_button_size(1)
/* while set, ui_overlay_button draws A as the pad's right face button and
B as its bottom one (the Guide's CONFIRM BUTTON: RIGHT, delta.confirm_button,
while the Guide draws; the game's menus and HUD never) */
void ui_overlay_set_confirm_swap(int swap);
/* the same in a game's prompts (input.hud_buttons): DKrumpp's flat buttons,
whatever input.button_look gives the menus (he drew the gems for menus);
color's red, green and blue darken it too (a dim over the HUD) */
float ui_overlay_hud_button(int button, float size, float x, float y, unsigned int color);
float ui_overlay_hud_button_width(int button, float size);

/* whether the keyboard (or the mouse) was used last: a screen whose keys
are not the game's (the Guide's Q, E and M) draws its own key caps, as the
keyboard's buttons are drawn, with ui_overlay_key (its width) */
int ui_overlay_keyboard(void);
/* the device the prompts are drawn for now (halo_prompt_schemes.h's: 0
the keyboard, then the pads, input.button_style's choice over the one used
last), so that words name its buttons as its glyphs show them */
int ui_overlay_prompt_scheme(void);
float ui_overlay_key(const char *label, float size, float x, float y, unsigned int color);
float ui_overlay_key_width(const char *label, float size);

/* a player's platform logo (delta.h's enum delta_platform), size high,
centered on x, y its top, with a drop shadow if shadow: nothing for an
unknown platform. Returns whether it drew one */
int ui_overlay_platform(int platform, float size, float x, float y, unsigned int color, int shadow);

/* a picture (RGBA, 4 bytes a pixel, rows from the top; width by height)
drawn in a rectangle, tinted by color (0xFFFFFFFF as it is). One picture a
frame: serial names it (a new serial's pixels are copied; the same
serial's are not read again), 0 none */
void ui_overlay_picture(int serial, const unsigned char *pixels, int width, int height, float x, float y,
	float draw_width, float draw_height, unsigned int color);

/* art: a picture kept by the overlay under its key (not 0), packed with
the others in one texture, so that a screen draws as many as it has in a
frame (ui_overlay_picture draws one). pixels (RGBA, as ui_overlay_picture's)
are read the first time the key is drawn, and may be NULL after that
(ui_overlay_art_known); 0 when it isn't drawn (a key not known, and no
pixels). _part draws the share of it from u0, v0 to u1, v1 (0 to 1).
ui_overlay_art_forget lets every piece go (their pictures changed) */
int ui_overlay_art(int key, const unsigned char *pixels, int width, int height, float x, float y,
	float draw_width, float draw_height, unsigned int color);
int ui_overlay_art_part(int key, const unsigned char *pixels, int width, int height, float u0, float v0, float u1,
	float v1, float x, float y, float draw_width, float draw_height, unsigned int color);
int ui_overlay_art_known(int key);
/* art from a texture of the game's (its D3D resource, as the texture cache
gives it), decoded and kept under key the first time (then texture may be
NULL), kept with no more pixels than the window shows of it drawn
draw_width by draw_height (the menus' 640 by 480; 0: all of them): 2 the menus' own art (its PNG, the whole picture), 1 a texture of the
game's (the whole texture: a picture may fill only its top left), 0 none.
Then drawn with ui_overlay_art_part(key, NULL, ...). And a key's size in
pixels */
int ui_overlay_art_load(int key, const void *texture, float draw_width, float draw_height);
int ui_overlay_art_size(int key, int *width, int *height);
void ui_overlay_art_forget(void);
/* a screen opened: the atlas emptied before its first art is drawn, so
that its pictures all fit at once (the pieces' pixels are kept, and put
back as they are drawn) */
void ui_overlay_art_fresh_screen(void);

/* a medal's icon (medal_icons.h's index: the site's medals, as
stats.chupathingy.org draws them), size square, x, y its top left, tinted by
color (its alpha fades it). Nothing in a build without them
(HALO_MEDAL_ICONS, halo_console_features.h); ui_overlay_medals_available
says whether they are drawn */
void ui_overlay_medal(int medal, float x, float y, float size, unsigned int color);
int ui_overlay_medals_available(void);

/* a place the overlay leaves for the game's own drawing (a map's picture),
for this frame (at most 4) */
void ui_overlay_cutout(float x, float y, float width, float height);

/* whether the overlay draws (no window: the dedicated server, a run with
the null renderer) */
int ui_overlay_available(void);

/* ---------- the Guide's look (ui_overlay_style.c), shared by the screens
drawn in it: the Guide (port/linux/game/guide.c) and the setup launcher
(launcher.c). The Chupathingy menus' blues over the Xbox menus' plasma:
translucent panels and rows, a glow on the selected row and the edges. In
the menus' 640x480, as everything here */

/* the palette's named colors, for what a screen draws itself (the theme
swaps this one palette): ui_style_color's names (the setup screen's
names where they share one) */
enum
{
	UI_COLOR_NAME,
	UI_COLOR_STATUS,
	UI_COLOR_LABEL,
	UI_COLOR_HEAD,
	UI_COLOR_HEAD_GLOW,
	UI_COLOR_TEXT,
	UI_COLOR_WARNING,
	/* the shade over the screen under the Guide */
	UI_COLOR_SHADE,
	/* glass: a panel's, from its top to its bottom, and a pane's (a detail
	box, a toast) */
	UI_COLOR_GLASS_TOP,
	UI_COLOR_GLASS_BOTTOM,
	UI_COLOR_PANE,
	/* a friend's emblem on a toast, and its letter */
	UI_COLOR_EMBLEM_FRIEND,
	UI_COLOR_EMBLEM_LETTER,
	/* the setup screen's (launcher.c): its title, its sections (lit: their
	glow), a row's label not ready, a lit label's glow, a lit section's glow,
	quieter and fainter text, its states (good, bad), a row's tag, the
	prompts, the full-screen rule and its glow, a separator, a field (a path,
	a progress bar's track) and its edge, a progress bar's fill from its top
	to its bottom, the backdrop's space from its top to its middle and
	bottom, its stars (their alpha their own), and what is cleared behind */
	UI_COLOR_TITLE,
	UI_COLOR_TITLE_GLOW,
	UI_COLOR_NAV,
	UI_COLOR_NAV_GLOW,
	UI_COLOR_LABEL_DIM,
	UI_COLOR_LABEL_GLOW,
	UI_COLOR_SELECTED_GLOW,
	UI_COLOR_TEXT_DIM,
	UI_COLOR_FAINT,
	UI_COLOR_GOOD,
	UI_COLOR_BAD,
	UI_COLOR_TAG,
	UI_COLOR_PROMPT,
	UI_COLOR_PROMPT_GLOW,
	UI_COLOR_LINE,
	UI_COLOR_LINE_GLOW,
	UI_COLOR_SEPARATOR,
	UI_COLOR_FIELD,
	UI_COLOR_FIELD_EDGE,
	UI_COLOR_PROGRESS_TOP,
	UI_COLOR_PROGRESS_BOTTOM,
	UI_COLOR_BACKDROP_TOP,
	UI_COLOR_BACKDROP_MIDDLE,
	UI_COLOR_BACKDROP_BOTTOM,
	UI_COLOR_STAR,
	UI_COLOR_CLEAR,
	/* the look's own pieces (ui_overlay_style.c): a panel's edge and the
	glow around what is lit, the card's rule, a tab, the lit tab, the
	selection's edge, a row's glass, its edge and the lit row's plasma, and
	the plasma's bright threads */
	UI_COLOR_PANEL_EDGE,
	UI_COLOR_GLOW,
	UI_COLOR_RULE,
	UI_COLOR_TAB,
	UI_COLOR_TAB_ON,
	UI_COLOR_SELECTED_EDGE,
	UI_COLOR_ROW,
	UI_COLOR_ROW_EDGE,
	UI_COLOR_ROW_ON,
	UI_COLOR_PLASMA_THREAD,
	/* the Guide's (guide.c): a quieter label, a setting's name, and the
	dots of a friend in a game and offline */
	UI_COLOR_LABEL_SOFT,
	UI_COLOR_DOT_GAME,
	UI_COLOR_DOT_OFFLINE,
	/* the Guide's panes' text (guide_record.c, guide_workshop.c): a softer
	line (a medal's count), a pale one (a description), a value that can't
	be used now, and the player's square before their profile's color */
	UI_COLOR_TEXT_SOFT,
	UI_COLOR_TEXT_PALE,
	UI_COLOR_TEXT_OFF,
	UI_COLOR_PLAYER,
	/* a setting's name in a pane (the Service Record's MEDALS ON HUD), and
	a window's solid ground under its glass (the Steam sign-in's) */
	UI_COLOR_SETTING_NAME,
	UI_COLOR_WINDOW,
	NUMBER_OF_UI_COLORS
};
unsigned int ui_style_color(int name);

/* the themes the palette comes in: Halo Blue (the default), Chupathingy
Red, Dashboard Green, Visor Orange and Live Orange (display.theme); a new one goes last,
so a saved choice keeps its meaning */
enum
{
	UI_THEME_BLUE,
	UI_THEME_RED,
	UI_THEME_GREEN,
	UI_THEME_ORANGE,
	UI_THEME_LIVE,
	NUMBER_OF_UI_THEMES
};
/* the palette from here on (live: the next frame draws in it) */
void ui_style_theme(int theme);
int ui_style_theme_current(void);
/* display.theme's value ("blue", "red", "green", "orange", "live") as a theme: blue for anything else */
int ui_style_theme_named(const char *name);
/* the dashboard's cellwall behind a screen, in the theme's colors (the
Xbox dashboard's per skin, from Theseus), turning slowly and now and then
swelling brighter, as the TeamUIX site's (calmer), by ui_style_clock's clock; over
the layout's rectangle. 0 when it cannot be drawn (draw the plain shade) */
int ui_style_cellwall(float x, float y, float width, float height);

/* the look's text, each kind in the menus' fonts (ui_style_text): a list's
headings ("ONLINE (2 OF 3)"), a row's name and its status line, a pane's
name, its lines, a quieter line, and a warning */
enum
{
	UI_TEXT_HEADING,
	UI_TEXT_NAME,
	UI_TEXT_STATUS,
	UI_TEXT_TITLE,
	UI_TEXT_LINE,
	UI_TEXT_LABEL,
	UI_TEXT_WARNING,
};
/* text of a kind (UTF-8), y its top; its width. Its height:
ui_style_text_size */
float ui_style_text(int kind, float x, float y, int align, const char *text);
/* the same faded by share (0 to 1: a toast coming and going) */
float ui_style_text_faded(int kind, float share, float x, float y, int align, const char *text);
float ui_style_text_size(int kind);
/* its font (UI_FONT_*), for measuring it with ui_overlay_text_width */
int ui_style_text_font(int kind);
/* the same at scale times its size (a larger screen's rows: the setup
screen's) */
float ui_style_text_scaled(int kind, float scale, float x, float y, int align, const char *text);

/* the clock the plasma scrolls by, in milliseconds: set once a frame
before drawing (the game's system_milliseconds, the launcher's ticks) */
void ui_style_clock(unsigned int milliseconds);
/* a plasma surface of a color, its edge (alpha 0: none) and, lit, a glow
around it */
void ui_style_surface(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int edge, int lit);
/* the large glass panel a screen sits on (no plasma: the selection has it),
faded by share (0 to 1) */
void ui_style_panel(float x, float y, float width, float height, float share);
/* calm glass (a pane: a detail box, a toast), its edge (alpha 0: none) */
void ui_style_glass(float x, float y, float width, float height, float radius, unsigned int color,
	unsigned int edge);
/* a row's capsule: glass, the selected one lit with the plasma */
void ui_style_row(float x, float y, float width, float height, int selected);
/* while set, a selected row (ui_style_row, ui_style_setting) is drawn as
ui_style_row_chosen: the focus is elsewhere (the Guide's sections down the
left have the d-pad) */
void ui_style_selection_rest(int rest);
/* a row's capsule for the one chosen while the focus is elsewhere (the
item whose page is open beside the list): glass, with the selection's edge */
void ui_style_row_chosen(float x, float y, float width, float height);
/* a setting's row (settings_rows.h's, the Guide's and the setup screen's):
its capsule (ui_style_row), its label in ui_style_text's UI_TEXT_NAME at
scale times its size, a tag after it (badge, as "NEEDS A RESTART"; NULL:
none), and its value at the right between the arrows that change it (NULL:
an action row, its label alone) */
/* the next ui_style_setting's value shown alone, without the arrows (a
row that opens something rather than steps through values) */
void ui_style_setting_plain(void);
/* the next ui_style_setting opens something (a list, a screen): a chevron
at the arrow's place, its value (if any) alone before it */
void ui_style_setting_opens(void);
void ui_style_setting(float x, float y, float width, float height, float scale, const char *label, const char *badge,
	const char *value, int selected);
/* where the last ui_style_setting's arrows are: where a click on them
starts (a little left of the left arrow) and the middle between the two;
both 0 when it drew none */
void ui_style_setting_arrows(float *left, float *middle);
/* a click at x on a row whose arrows are those: -1 from the left arrow to
the middle, 1 past it, 0 left of the arrows (left 0: no arrows, always 0) */
int ui_style_setting_arrow_step(float left, float middle, float x);
/* a line of information, read and not pressed (no capsule): its label at
the left in the labels' color and its value at the right, made smaller to
fit and then cut; a faint rule under it when rule is set (another line of
its block follows) */
void ui_style_info(float x, float y, float width, float height, const char *label, const char *value, int rule);
/* a chevron at the right end of a row from x, width wide, height tall,
its text size high: a row that opens something (a list, a screen); the
room it takes from the row's right edge */
float ui_style_row_chevron(float x, float y, float width, float height, float size);
/* section tabs between left and right, height tall: the bumpers' glyphs at
the ends (the keyboard's: left_key and right_key, as "Q" and "E", or the
device's LB and RB when NULL), the names centered, the selected one lit.
Each tab's left and right in starts and ends (NULL: not wanted), for the
pointer */
void ui_style_tabs(float left, float right, float y, float height, const char *const *names, int count,
	int selected, const char *left_key, const char *right_key, float *starts, float *ends);
/* the next ui_style_tabs' end glyphs: these buttons (UI_BUTTON_*), not the
bumpers (a page's tabs inside a section, as LT and RT) */
void ui_style_tabs_buttons(int left_button, int right_button);
/* the prompt bar's prompts, right-aligned at right: each a button's glyph
(the keyboard's: key, as "ESC", or the game's own key when NULL), then its
word; their places in starts and ends (NULL: not wanted) */
struct ui_style_prompt
{
	int button;
	const char *key;
	const char *word;
};
void ui_style_prompts(float right, float y, float size, const struct ui_style_prompt *prompts, int count,
	float *starts, float *ends);
/* the player's card across the top: their emblem (color, their name's
first letter), name and status line, the screen's title on the right
(NULL: none), and the rule under it all, 42 below y. With no name, the
title and the rule alone */
void ui_style_card(float left, float right, float y, const char *name, const char *status, unsigned int color,
	const char *title);

/* (d3d8_gl.c, at Present: the frame's drawing, in the picture's place in
the window, x and y its lower left corner in GL's window coordinates) */
/* the window's encoding for the overlay's shader (xgpu_tone_map.h, from
d3d8_gl.c): x 2 for a floating-point window's linear light */
void ui_overlay_set_output(const float encoding[4]);
void ui_overlay_present(int x, int y, int width, int height, int window_width, int window_height);

#ifdef HALO_CONSOLE_OVERLAY_DRAW
/* a console's own renderer draws the overlay (halo_console_features.h): at
ui_overlay_present, the frame's triangles (count vertices of vertex_bytes
each, in window pixels from the top left: x, y, u, v, the shape's local x,
y, half width and height, its radius and thickness, then RGBA bytes), the
glyphs' atlas (one byte a texel, atlas_size square; the rows from
dirty_top up to dirty_bottom changed since the last call), the button
icons (icon_count of them, icon_size square each, one above the other,
RGBA premultiplied), the picture and the plasma's noise (RGBA, each new
when its serial changes; plasma NULL when none is drawn), the plasma's
shift (the second map's place and scale, then its threads' color), the
medals' atlas (NULL in a build without them) and the cutouts (x0, y0, x1,
y1 in window pixels from the top: the game's own pictures show through).
ui_overlay.c's fragment shader says what each vertex's edge.x picks.
Nonzero when the medals' atlas was taken (it is then let go) */
int console_overlay_draw(const void *vertices, int count, int vertex_bytes, const unsigned char *atlas, int atlas_size,
	int dirty_top, int dirty_bottom, const unsigned char *icons, int icon_size, int icon_count,
	const unsigned char *picture, int picture_width, int picture_height, int picture_serial,
	const unsigned char *plasma, int plasma_width, int plasma_height, int plasma_serial, const float plasma_shift[8],
	const float cellwall[12], const unsigned char *medals, int medals_width, int medals_height, int medals_serial,
	const float cutouts[4][4], int window_width, int window_height);
#endif

#endif
