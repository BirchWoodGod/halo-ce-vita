/*
HUD_BUTTONS.C

A game's prompts' buttons in HD (input.hud_buttons = "hd"; "classic", the
default, is retail's: the map's own pictures). The HUD's messages ("Hold X
to pick up the Shotgun") draw each button where the map's picture would
be, at its size, and the words around it keep their places: this draws
the button the prompts' style names (input.button_style: the controller
used last, or the Duke's, an Xbox pad's, a PlayStation's or a Switch's)
there instead, in DKrumpp's flat look (he drew the gems for menus), with
the overlay (ui_overlay_hud_button) on GL and bgfx alike. The overlay is
drawn over the menus, so a menu's dim over the view (the pause menu's)
darkens the buttons here by as much as it does the HUD (#4292).

Only the buttons that have one: A, B, X, Y, the black and white buttons
(RB and LB), the triggers, Start and Back. The d-pad and the sticks keep
the map's pictures. The builds without DKrumpp's art (HALO_HD_BUTTONS,
halo_console_features.h) keep them all.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"

#include "../../../linux/game/hud_buttons.h"

#include "networking/network_connection.h" /* MAXIMUM_NUMBER_OF_LOCAL_PLAYERS */
#include "rasterizer/rasterizer.h"
#include "render/render.h"

/* the overlay draws on the window's 480 lines, the menus in the view being
drawn: a split screen player's menu's prompts are moved by as much as the
view is from the window's corner, in the overlay's units */
void hud_buttons_view_origin(
	float *x,
	float *y)
{
	struct rasterizer_globals_reserved04 const *screen = &rasterizer_globals.reserved04;
	real screen_height = (real)(screen->screen_bounds.y1 - screen->screen_bounds.y0);
	real scale;

	if (screen_height <= 0.0f)
		return;
	scale = 480.0f / screen_height;
	*x += (float)(render.camera.viewport_bounds.x0 * scale);
	*y += (float)(render.camera.viewport_bounds.y0 * scale);
	/* (the overlay centers its 640 columns in the window; a quarter of three
	or four players' split screen has its menu centered in the quarter, by
	its own margin: render.c's halo_screen_ui_offset_view, #1419) */
	{
		long screen_width = halo_screen_width();
		long view_width = render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0;

		if (screen_width > 640 && view_width > 0 && view_width < screen_width)
			*x -= (float)((screen_width - 640) / 2 - (screen_width - 640) * view_width / screen_width / 2) * scale;
	}
}

/* how bright each local player's view's HUD is under the menus' dims: the
frame they were drawn, after the HUD (render.c), and the brightness they
leave, all of them together */
static long hud_buttons_dim_frame[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
static real hud_buttons_dim_brightness[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] = { 1.0f, 1.0f, 1.0f, 1.0f };

void hud_buttons_view_dimmed(
	short local_player_index,
	real brightness)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return;
	if (hud_buttons_dim_frame[local_player_index] != render.frame_index)
	{
		hud_buttons_dim_frame[local_player_index] = render.frame_index;
		hud_buttons_dim_brightness[local_player_index] = 1.0f;
	}
	hud_buttons_dim_brightness[local_player_index] *= PIN(brightness, 0.0f, 1.0f);
}

#if defined(HALO_HD_BUTTONS) || defined(HALO_HANDHELD_PROMPT_BUTTONS)

#include "../../../linux/src/ui_overlay.h"

#include <string.h>

char const *config_string(char const *name);
#ifdef HALO_HANDHELD_PROMPT_BUTTONS
int platform_gamepad_prompt_button(short gamepad_button);
/* (the port's) the word for a control the overlay has no picture of (a D-pad direction, a touch zone, a paired
controller's bumper), drawn on a key cap; NULL for none */
char const *platform_gamepad_prompt_label(short gamepad_button);
#endif

/* how much of the map's picture's box a button fills */
#define HUD_BUTTONS_FILL 0.86f

/* the button (UI_BUTTON_*) of a HUD message's button icon (the HUD globals'
button icons: A, B, X, Y, black, white, LT, RT, the d-pad's four, Start,
Back, the sticks pressed, the sticks), or -1 for none */
static int hud_buttons_ui_button(
	short icon_index)
{
	static int const buttons[] =
	{
		UI_BUTTON_A, UI_BUTTON_B, UI_BUTTON_X, UI_BUTTON_Y, UI_BUTTON_RIGHT_SHOULDER, UI_BUTTON_LEFT_SHOULDER,
		UI_BUTTON_LEFT_TRIGGER, UI_BUTTON_RIGHT_TRIGGER, -1, -1, -1, -1, UI_BUTTON_START, UI_BUTTON_BACK,
	};

	return icon_index >= 0 && icon_index < (short)NUMBEROF(buttons) ? buttons[icon_index] : -1;
}

boolean hud_buttons_draw(
	short icon_index,
	real x,
	real top,
	real width,
	real height,
	real alpha)
{
	struct rasterizer_globals_reserved04 const *screen = &rasterizer_globals.reserved04;
	real screen_width = (real)(screen->screen_bounds.x1 - screen->screen_bounds.x0);
	real screen_height = (real)(screen->screen_bounds.y1 - screen->screen_bounds.y0);
	char const *setting = config_string("input.hud_buttons");
	int button = hud_buttons_ui_button(icon_index);
	char const *label = NULL;
	real scale, size, drawn, layout_x, layout_y;
	unsigned int shade, gray = 0xFF;

#ifdef HALO_HANDHELD_PROMPT_BUTTONS
	/* (a handheld's own buttons: always, whatever the setting - the one the player's layout puts the Xbox button on
	(the menus' fixed one while a menu has the pad), none where the overlay has no picture of it) */
	setting = "hd";
	button = platform_gamepad_prompt_button(icon_index);
	if (button < 0)
		label = platform_gamepad_prompt_label(icon_index);
#endif
	if ((button < 0 && !label) || !setting || strcmp(setting, "hd") || screen_width <= 0.0f || screen_height <= 0.0f ||
		height <= 0.0f)
	{
		return FALSE;
	}
	/* (the HUD's coordinates are its view's; the overlay's, the picture's
	480 lines, its middle the layout's: medal_hud.c's) */
	scale = 480.0f / screen_height;
	/* (a little inside the map's picture's box, as its button is drawn in
	it, so the words either side keep their gap) */
	size = height * scale * HUD_BUTTONS_FILL;
	drawn = label ? ui_overlay_key_width(label, size) : ui_overlay_hud_button_width(button, size);
	layout_x = 320.0f + ((real)render.camera.viewport_bounds.x0 + x - screen_width * 0.5f) * scale +
		(width * scale - drawn) * 0.5f;
	layout_y = ((real)render.camera.viewport_bounds.y0 + top) * scale + (height * scale - size) * 0.5f;
	shade = (unsigned int)(PIN(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
	/* (the overlay is drawn over the menus, so a dim over this view - the
	pause menu's, drawn after the HUD in the frame before - darkens the
	button here, as it does the HUD around it) */
	if (render.local_player_index >= 0 && render.local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
		render.frame_index - hud_buttons_dim_frame[render.local_player_index] <= 1)
	{
		gray = (unsigned int)(hud_buttons_dim_brightness[render.local_player_index] * 255.0f + 0.5f);
	}
	ui_overlay_layer(0);
	if (label)
		ui_overlay_key(label, size, layout_x, layout_y, (gray << 24) | (gray << 16) | (gray << 8) | shade);
	else
		ui_overlay_hud_button(button, size, layout_x, layout_y, (gray << 24) | (gray << 16) | (gray << 8) | shade);
	return TRUE;
}

#else

boolean hud_buttons_draw(
	short icon_index,
	real x,
	real top,
	real width,
	real height,
	real alpha)
{
	(void)icon_index;
	(void)x;
	(void)top;
	(void)width;
	(void)height;
	(void)alpha;
	return FALSE;
}

#endif
