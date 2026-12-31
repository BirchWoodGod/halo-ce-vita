/*
SETTINGS_ROWS.C

The settings rows shared by the setup screen's Settings and the Guide's
SETTINGS (settings_rows.h). Each row is a config.toml key: its values are
the ones port_config.c checks the file against (config_setting_word) or a
list of its own, and a change is written with config_write, a reset with
config_reset (the key follows the version's default again). The PRESET
row is display.preset: Xbox, Chupathingy or Performance sets the settings
it names, and it shows CUSTOM once one of them is the player's own
(port_config.c's config_preset_shown). The LIGHTING row is display.lighting,
a preset of its own the same way (config_lighting_shown).
*/

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "launcher.h"

#if defined(HALO_GUIDE) || defined(HALO_LAUNCHER)

#include "settings_rows.h"
#include "steam_client_bridge.h"
#ifdef HALO_HALO2
#include "halo2_files.h"
#include "../game/halo2/h2_stencil_shadows.h"
#endif
#include "workshop_decisions.h"
#include "port_config.h"
#ifdef HALO_PORT_MODERN_LIGHTING
#include "modern_lighting.h"
#endif
#ifdef HALO_CAPTURE
#include "capture.h"
#endif
#ifdef HALO_STEAM_DECK
#include "steam_deck_model.h"
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_ANDROID) && defined(HALO_64BIT)
/* (xinput_sdl.c's: a controller in use) */
int platform_gamepad_in_use(void);
#endif
#ifdef HALO_LAUNCHER
/* (sdl_platform.c's and dsound_sdl.c's: the desktop's) */
int platform_display_resolutions(long *widths, long *heights, int maximum);
int platform_display_native_size(long *width, long *height);
int platform_refresh_rates_settable(void);
int platform_window_sizes(long *widths, long *heights, int maximum);
int platform_audio_device_names(const char **names, int maximum);
int platform_audio_input_device_names(const char **names, int maximum);
void platform_display_apply(void);
#endif

enum
{
	/* on or off */
	_kind_toggle,
	/* the words config.toml takes (config_setting_word) */
	_kind_words,
	/* the row's own list */
	_kind_choices,
	/* "native", then the display's resolutions */
	_kind_resolutions,
	/* the window's sizes ("" is config_window_size's) */
	_kind_window_sizes,
	/* "default", then the system's outputs */
	_kind_audio_devices,
	/* "" (the system's), then the system's microphones */
	_kind_audio_inputs,
	/* display.preset (Xbox, Chupathingy, Performance) and display.lighting
	(Xbox, Enhanced, Max): CUSTOM shown once a setting it sets is the
	player's own */
	_kind_preset,
	/* Steam's link (steam_link_*): the Steam name, or NOT LINKED; a change
	opens the Guide's Workshop on its link row (LINK's QR, UNLINK) */
	_kind_steam_link,
	/* a folder: shown, changed in config.toml ("" the data folder's own) */
	_kind_folder,
	/* display.hdr and display.hdr_output as one row (Off, Tone mapped, HDR
	display): port_config.c's config_hdr_shown, read from the two */
	_kind_hdr,
	/* display.vsync and tuning.present_mode as one row (Off, On, Adaptive
	where the build has tuning.present_mode): config_vsync_shown */
	_kind_vsync,
};

enum
{
	/* (a row in more than one group) */
	_in_display = 1 << SETTINGS_GROUP_DISPLAY,
	_in_audio = 1 << SETTINGS_GROUP_AUDIO,
	_in_network = 1 << SETTINGS_GROUP_NETWORK,
	_in_updates = 1 << SETTINGS_GROUP_UPDATES,
	_in_guide = 1 << SETTINGS_GROUP_GUIDE,
	_in_lighting = 1 << SETTINGS_GROUP_LIGHTING,
};

enum
{
	/* (a row's restart: 1 everywhere, or this) */
	_restart_in_game = 2,
};

struct settings_row
{
	unsigned groups;
	const char *label;
	const char *key;
	int kind;
	/* _kind_choices': the values, NULL ended, and their names (NULL: the
	value in capitals) */
	const char *const *choices;
	const char *const *names;
	/* a change shows after a restart (_restart_in_game: only once the
	game is running, the Guide's; the setup screen comes before it) */
	int restart;
	/* a change shows at once on the window (platform_display_apply) */
	int window;
};

#ifdef HALO_BGFX
#ifdef HALO_BGFX_DEFAULT
/* (bgfx is the default, port_config.h's HALO_BGFX_DEFAULT: the 64-bit
builds since 0.9.3, and a bgfx tester build's. OpenGL is the last fallback
and named so; the others are still being tested, and their names say so) */
#ifdef HALO_ANDROID
/* (and the phone's own Vulkan renderer, display.renderer = "vulkan") */
static const char *const renderer_choices[] = { "gl", "bgfx", "vulkan", NULL };
static const char *const renderer_names[] = { "OPENGL ES (FALLBACK)", "VULKAN (DEFAULT)", "VULKAN (TESTING)", NULL };
#elif defined(__APPLE__)
static const char *const renderer_choices[] = { "gl", "bgfx", NULL };
static const char *const renderer_names[] = { "OPENGL (FALLBACK)", "METAL (DEFAULT)", NULL };
#elif defined(_WIN32)
/* (Direct3D 12 the default since 0.9.3, port_config.h's
HALO_BGFX_D3D12_DEFAULT; "bgfx" is Vulkan here. "bgfx-gl": bgfx's own
OpenGL, Windows and Linux only, d3d8_bgfx.inl's BG_HAS_GL. The one picked
falls back to the others in the order Direct3D 12, Vulkan, Direct3D 11:
bgfx_backend_order.h) */
static const char *const renderer_choices[] = { "gl", "d3d12", "bgfx", "d3d11", "bgfx-gl", NULL };
static const char *const renderer_names[] = { "OPENGL (FALLBACK)", "D3D12 (DEFAULT)", "VULKAN", "D3D11",
	"OPENGL (BGFX, TESTING)", NULL };
#elif defined(__FreeBSD__)
static const char *const renderer_choices[] = { "gl", "bgfx", NULL };
static const char *const renderer_names[] = { "OPENGL (FALLBACK)", "VULKAN (DEFAULT)", NULL };
#else
static const char *const renderer_choices[] = { "gl", "bgfx", "bgfx-gl", NULL };
static const char *const renderer_names[] = { "OPENGL (FALLBACK)", "VULKAN (DEFAULT)", "OPENGL (BGFX, TESTING)",
	NULL };
#endif
/* (OpenGL is the default; bgfx's are still being tested, and their names
say so, as config.toml's help does) */
#elif defined(HALO_ANDROID)
static const char *const renderer_choices[] = { "gl", "bgfx", "vulkan", NULL };
static const char *const renderer_names[] = { "OPENGL ES (DEFAULT)", "VULKAN (BGFX, TESTING)", "VULKAN (TESTING)", NULL };
#elif defined(__APPLE__)
static const char *const renderer_choices[] = { "gl", "bgfx", NULL };
static const char *const renderer_names[] = { "OPENGL (DEFAULT)", "METAL (BGFX, TESTING)", NULL };
#elif defined(_WIN32)
/* ("d3d11" and "d3d12": bgfx on Direct3D 11 or 12, for testing; each falls
back to the others, then OpenGL) */
static const char *const renderer_choices[] = { "gl", "bgfx", "d3d11", "d3d12", "bgfx-gl", NULL };
static const char *const renderer_names[] = { "OPENGL (DEFAULT)", "VULKAN (BGFX, TESTING)", "D3D11 (BGFX, TESTING)",
	"D3D12 (BGFX, TESTING)", "OPENGL (BGFX, TESTING)", NULL };
#elif defined(__FreeBSD__)
static const char *const renderer_choices[] = { "gl", "bgfx", NULL };
static const char *const renderer_names[] = { "OPENGL (DEFAULT)", "VULKAN (BGFX, TESTING)", NULL };
#else
/* ("bgfx-gl": bgfx's own OpenGL, as on Windows) */
static const char *const renderer_choices[] = { "gl", "bgfx", "bgfx-gl", NULL };
static const char *const renderer_names[] = { "OPENGL (DEFAULT)", "VULKAN (BGFX, TESTING)", "OPENGL (BGFX, TESTING)",
	NULL };
#endif
#endif
/* (Gearbox's menus, "gearbox" or the older "pc", are no longer one: such a
value is the Xbox's, menu_tags.c's menus_chosen) */
static const char *const menus_choices[] = { "chupathingy", "xbox", NULL };
#ifdef HALO_HALO2
/* (each game's one row on PLAY: the set of its files it plays, offered
only with both here, row_shown) */
static const char *const halo2_menus_choices[] = { "xbox", "mcc", NULL };
static const char *const halo2_menus_names[] = { "XBOX", "MCC", NULL };
static const char *const halo3_menus_choices[] = { "xbox360", "mcc", NULL };
static const char *const halo3_menus_names[] = { "XBOX 360", "MCC", NULL };
#endif
/* display.menus_engine's: the pages of widgets, or the overlay's (menu_screens.c) */
static const char *const menus_engine_choices[] = { "widgets", "overlay", NULL };
static const char *const menus_engine_names[] = { "CLASSIC", "NEW", NULL };
/* display.title_font's (hud_hires.c, menu_files.c, ui_overlay.c) */
static const char *const title_font_choices[] = { "classic", "cyborg", "halo", NULL };
static const char *const channels_choices[] = { "auto", "stereo", "5.1", "7.1", NULL };
/* audio.spatial's (port_config.c's config_audio_spatial_word): the reverb alone, the
Xbox's 3D sound (its HRTF) with it, or that on an output named headphones
only. "hrtf", the HRTF without the reverb, isn't one to pick: an older
file's, or a slow console's default, shows as HEADPHONES ONLY (and an older
file's AUTO without the reverb as CUSTOM) until one is picked */
static const char *const audio_spatial_choices[] = { "off", "reverb", "headphones", "auto", NULL };
static const char *const audio_spatial_names[] = { "OFF", "REVERB", "HEADPHONES", "AUTO", NULL };
static const char *const buffer_choices[] = { "256", "512", "1024", "2048", "4096", NULL };
/* controls.delta's: the F keys the game leaves free (F1 is Back, F2 Start,
F11 full screen, F12 the mouse) */
/* (F9 takes a screenshot and F10 a clip: capture.c) */
#ifdef __APPLE__
/* (a Mac's: F3 is Mission Control unless fn is held, so the backslash key
too, the default) */
static const char *const guide_key_choices[] = { "F3, Backslash", "Backslash", "F3", "F4", "F5", "F6", "F7", "F8", NULL };
#else
static const char *const guide_key_choices[] = { "F3", "F4", "F5", "F6", "F7", "F8", NULL };
#endif
#if HALO_MPBOTS
/* the multiplayer bots' (port/linux/game/mpbots.c): a split screen game's
count, and a hosted game's */
static const char *const mpbots_count_choices[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12",
	"13", "14", "15", NULL };
static const char *const mpbots_count_names[] = { "OFF", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12",
	"13", "14", "15", NULL };
#endif
/* display.theme's: the Guide's and the setup screen's colors (ui_style_theme) */
/* (in the order the row shows them; the words, not the order, are saved) */
static const char *const theme_choices[] = { "blue", "green", "orange", "live", "red", NULL };
/* delta.guide_background's: what the Guide draws behind its panel (auto:
the cellwall with Dashboard Green, the shade with the others) */
static const char *const background_choices[] = { "auto", "plain", "cellwall", NULL };
static const char *const background_names[] = { "AUTO", "PLAIN", "CELLWALL", NULL };
/* display.preset's (port_config.c's config_presets_apply), as the row steps
through them */
static const char *const preset_choices[] = { "xbox", "chupathingy", "performance", NULL };
/* display.lighting's (port_config.c's config_lighting_apply) */
static const char *const lighting_choices[] = { "xbox", "enhanced", "max", NULL };
/* display.hdr's (d3d8_gl.c, xgpu_tone_map.h): the paper white and the UI's
white in nits (0 the display's, or the paper white's), the peak in nits (0
the display's) */
static const char *const hdr_choices[] = { "off", "tone_mapped", "hdr_display", NULL };
static const char *const hdr_names[] = { "OFF", "TONE MAPPED", "HDR DISPLAY", NULL };
static const char *const hdr_white_choices[] = { "0", "80", "100", "120", "160", "200", "250", "300", "400", "500", NULL };
static const char *const hdr_white_names[] = { "AUTO", "80", "100", "120", "160", "200", "250", "300", "400", "500", NULL };
static const char *const hdr_ui_names[] = { "SAME", "80", "100", "120", "160", "200", "250", "300", "400", "500", NULL };
static const char *const hdr_peak_choices[] = { "0", "400", "600", "800", "1000", "1500", "2000", "4000", NULL };
static const char *const hdr_peak_names[] = { "AUTO", "400", "600", "800", "1000", "1500", "2000", "4000", NULL };
#ifdef HALO_HD_BUTTONS
/* the prompts' buttons (ui_overlay.c): input.button_style's, input.button_look's
and input.hud_buttons' */
static const char *const button_style_choices[] = { "auto", "duke", "xbox", "xbox_360", "xbox_slim", "playstation",
	"switch", NULL };
static const char *const button_look_choices[] = { "gem", "flat", "dark_gems", NULL };
static const char *const hud_buttons_choices[] = { "classic", "hd", NULL };
#endif
/* the reticle's size (display.reticle_scale), as Video Setup's View shows it */
/* (OpenSauce's motion blur's amount: its slider's 0 to 5) */
static const char *const opensauce_blur_choices[] = { "0.5", "1", "1.5", "2", "3", "4", "5", NULL };
/* (OpenSauce's weapon position: a hundredth of a world unit at a time) */
static const char *const opensauce_weapon_choices[] = { "-0.1", "-0.09", "-0.08", "-0.07", "-0.06", "-0.05",
	"-0.04", "-0.03", "-0.02", "-0.01", "0", "0.01", "0.02", "0.03", "0.04", "0.05", "0.06", "0.07", "0.08", "0.09",
	"0.1", NULL };
/* display.gamma, BRIGHTNESS: the picture raised to 1 / gamma on its way to
the window (d3d8_bgfx.inl's bg_blit, d3d8_gl.c's present); 1 is the Xbox's */
static const char *const brightness_choices[] = { "1", "1.1", "1.2", "1.3", "1.4", "1.5", "1.6", "1.8", "2", NULL };
static const char *const brightness_names[] = { "1.0 (XBOX)", "1.1", "1.2", "1.3", "1.4", "1.5", "1.6", "1.8", "2.0",
	NULL };
static const char *const reticle_size_choices[] = { "0.5", "0.75", "1", "1.25", "1.5", "2", NULL };
static const char *const reticle_size_names[] = { "50%", "75%", "100%", "125%", "150%", "200%", NULL };
/* the crosshair's place (display.crosshair_position) */
static const char *const crosshair_position_choices[] = { "retail", "lowered", NULL };
static const char *const crosshair_position_names[] = { "XBOX", "LOWERED", NULL };
/* clips.seconds' (capture_clips.c keeps 5 to 120) */
static const char *const clip_length_choices[] = { "10", "15", "30", "60", "90", "120", NULL };
static const char *const clip_length_names[] = { "10 SECONDS", "15 SECONDS", "30 SECONDS", "60 SECONDS", "90 SECONDS",
	"120 SECONDS", NULL };
#ifdef HALO_PORT_MODERN_LIGHTING
/* display.ray_tracing's ("gi" is "ao"'s: modern_lighting.c), as Video
Setup's MODERN LIGHTING shows them (tools/port_settings.py) */
static const char *const ray_tracing_choices[] = { "off", "shadows", "ao", NULL };
static const char *const ray_tracing_names[] = { "OFF", "SHADOWS", "SHADOWS + AO", NULL };
static const char *const rt_quality_choices[] = { "auto", "low", "medium", "high", NULL };
#endif
/* (input.paddle_*: a back paddle as one of the controller's buttons,
xinput_sdl.c's gamepad_paddles_merge) */
static const char *const paddle_choices[] = { "none", "a", "b", "x", "y", "black", "white", "lt", "rt", "ls", "rs",
	"back", "start", "up", "down", "left", "right", NULL };
static const char *const paddle_names[] = { "NONE", "A", "B", "X", "Y", "BLACK", "WHITE", "LEFT TRIGGER",
	"RIGHT TRIGGER", "LEFT STICK", "RIGHT STICK", "BACK", "START", "D-PAD UP", "D-PAD DOWN", "D-PAD LEFT",
	"D-PAD RIGHT", NULL };
#if defined(HALO_ANDROID)
/* (display.second_screen: second_screen.c, SecondScreen.java) */
static const char *const second_screen_choices[] = { "off", "tracker", "scoreboard", "map", "chat", NULL };
static const char *const second_screen_names[] = { "OFF", "MOTION TRACKER", "SCOREBOARD", "MAP", "CHAT", NULL };
#endif
static const char *const theme_names[] = { "HALO BLUE", "DASHBOARD GREEN", "VISOR ORANGE", "LIVE ORANGE", "CHUPATHINGY RED", NULL };
/* the Chupathingy menus' settings pages' own values (Video, Audio and
Network Setup, menu_screens.c), as tools/port_settings.py has them for the
pages' widgets */
static const char *const resolution_limit_choices[] = { "480", "720", "900", "1080", "native", NULL };
static const char *const resolution_limit_names[] = { "480 (XBOX)", "720", "900", "1080", "NATIVE", NULL };
/* (display.max_fps: 30 the Xbox's own frames, the others smooth, 0 the
display's refresh rate, -1 no limit: port_config.c's config_interpolation) */
#ifdef HALO_CONSOLE
/* (a console's: the Xbox's or the TV's, as its page of widgets has them) */
static const char *const max_fps_choices[] = { "30", "0", NULL };
static const char *const max_fps_names[] = { "30 (XBOX)", "DISPLAY", NULL };
#elif defined(HALO_STEAM_DECK)
/* (the Steam Deck build's: the rates of the Deck's refresh slider, 40 and 45
for the battery, and the OLED Deck's 90; DISPLAY follows the slider) */
static const char *const max_fps_choices[] = { "30", "40", "45", "60", "90", "0", NULL };
static const char *const max_fps_names[] = { "30 (XBOX)", "40", "45", "60", "90 (OLED)", "DISPLAY", NULL };
#elif defined(HALO_ANDROID)
/* (Android's: a handheld's 40 and 45 for the battery, as the Steam Deck's,
and the 90 and 120 Hz panels'; the display's refresh rate follows the one
chosen, android64_handheld.c) */
static const char *const max_fps_choices[] = { "30", "40", "45", "60", "90", "120", "144", "0", "-1", NULL };
static const char *const max_fps_names[] = { "30 (XBOX)", "40", "45", "60", "90", "120", "144", "DISPLAY", "UNLIMITED", NULL };
#else
static const char *const max_fps_choices[] = { "30", "60", "120", "144", "0", "-1", NULL };
static const char *const max_fps_names[] = { "30 (XBOX)", "60", "120", "144", "DISPLAY", "UNLIMITED", NULL };
#endif
#ifdef HALO_STEAM_DECK
/* (tuning.menu_fps: the menus' frame rate, 0 the game's own) */
static const char *const menu_fps_choices[] = { "0", "30", "40", "60", NULL };
static const char *const menu_fps_names[] = { "OFF", "30", "40", "60", NULL };
#endif
static const char *const field_of_view_choices[] = { "60", "65", "70", "75", "80", "85", "90", "95", "100", "105",
	"110", "120", NULL };
static const char *const field_of_view_names[] = { "60", "65", "70 (XBOX)", "75", "80", "85", "90", "95", "100", "105",
	"110", "120", NULL };
/* (input.mouse_sensitivity: 0.1 to 4 in steps of 0.05, as the setup
screen's ALL steps it, settings_all) */
static const char *const mouse_sensitivity_choices[] =
{
	"0.1", "0.15", "0.2", "0.25", "0.3", "0.35", "0.4", "0.45", "0.5", "0.55", "0.6", "0.65", "0.7", "0.75", "0.8",
	"0.85", "0.9", "0.95", "1", "1.05", "1.1", "1.15", "1.2", "1.25", "1.3", "1.35", "1.4", "1.45", "1.5", "1.55",
	"1.6", "1.65", "1.7", "1.75", "1.8", "1.85", "1.9", "1.95", "2", "2.05", "2.1", "2.15", "2.2", "2.25", "2.3",
	"2.35", "2.4", "2.45", "2.5", "2.55", "2.6", "2.65", "2.7", "2.75", "2.8", "2.85", "2.9", "2.95", "3", "3.05",
	"3.1", "3.15", "3.2", "3.25", "3.3", "3.35", "3.4", "3.45", "3.5", "3.55", "3.6", "3.65", "3.7", "3.75", "3.8",
	"3.85", "3.9", "3.95", "4", NULL
};
static const char *const vehicle_fov_choices[] = { "0", "60", "65", "70", "75", "80", "85", "90", "95", "100", "105",
	"110", "120", NULL };
static const char *const vehicle_fov_names[] = { "SAME", "60", "65", "70", "75", "80", "85", "90", "95", "100", "105",
	"110", "120", NULL };
static const char *const viewmodel_fov_choices[] = { "0", "50", "55", "60", "65", "70", "75", "80", "85", "90", NULL };
static const char *const viewmodel_fov_names[] = { "SAME", "50", "55", "60", "65", "70", "75", "80", "85", "90", NULL };
static const char *const resolution_scaling_choices[] = { "native", "original", NULL };
static const char *const shadow_resolution_choices[] = { "128", "256", "512", "1024", NULL };
static const char *const anisotropic_choices[] = { "0", "2", "4", "8", "16", NULL };
static const char *const anisotropic_names[] = { "OFF", "2X", "4X", "8X", "16X", NULL };
static const char *const far_clip_choices[] = { "1024", "2048", "4096", "8192", "10000", NULL };
static const char *const far_clip_names[] = { "1024 (XBOX)", "2048", "4096", "8192", "10000", NULL };
static const char *const safe_zone_choices[] = { "xbox", "auto", "pc", NULL };
static const char *const safe_zone_names[] = { "ON", "SINGLE SCREEN", "OFF", NULL };
static const char *const console_style_choices[] = { "dropdown", "classic", NULL };
static const char *const shield_look_choices[] = { "classic", "enhanced", NULL };
static const char *const shield_look_names[] = { "CLASSIC", "ENHANCED", NULL };
static const char *const console_style_names[] = { "DROP-DOWN", "CLASSIC", NULL };
static const char *const player_names_choices[] = { "none", "all", "allies", "enemies", NULL };
static const char *const name_scale_choices[] = { "0.5", "0.75", "1", "1.25", "1.5", "2", NULL };
static const char *const name_scale_names[] = { "0.5x", "0.75x", "1x", "1.25x", "1.5x", "2x", NULL };
static const char *const scoreboard_layout_choices[] = { "teams", "score", NULL };
static const char *const scoreboard_layout_names[] = { "TEAMS", "BY SCORE", NULL };
static const char *const match_timer_choices[] = { "off", "remaining", "elapsed", NULL };
static const char *const follow_camera_choices[] = { "off", "long_waits", "always", NULL };
static const char *const death_camera_choices[] = { "xbox", "body", NULL };
static const char *const auto_scoreboard_choices[] = { "off", "dead", "always", NULL };
static const char *const auto_scoreboard_names[] = { "OFF", "WHILE DEAD", "ALWAYS", NULL };
/* (the Shadowrun prototype's mode: its two builds' looks) */
static const char *const shadowrun_build_choices[] = { "2004", "2005", NULL };
/* (which Shadowrun: the complete game, or one build as it shipped) */
static const char *const shadowrun_version_choices[] = { "complete", "2004", "2005", "r6", NULL };
static const char *const shadowrun_version_names[] = { "COMPLETE", "2004", "2005", "R6", NULL };
/* (its menus: the three builds' ui.map) */
static const char *const shadowrun_menus_choices[] = { "2004", "2005", "r6", NULL };
static const char *const shadowrun_menus_names[] = { "2004", "2005", "R6", NULL };
/* (the wheel: 2004's, and the 2005 build's seven assignment schemes, its
maps' own first) */
static const char *const shadowrun_wheel_choices[] = { "2004", "2005", "2005-0", "2005-1", "2005-2", "2005-3", "2005-4",
	"2005-5", NULL };
static const char *const shadowrun_wheel_names[] = { "2004", "2005", "2005 NONE", "2005 TABLE", "2005 COLUMNS",
	"2005 TOGGLE", "2005 RADIO", "2005 RELEASE", NULL };
/* (its 2005 globals' loadouts, by their names there) */
static const char *const shadowrun_loadout_choices[] = { "0", "1", "2", "3", "4", NULL };
static const char *const shadowrun_loadout_names[] = { "E3 DEMO", "GLIDER, VISION, HOLO, SMOKE",
	"GLIDER, VISION, TREE, TELEPORT", "GLIDER, VISION, SMOKE, ELEMENTAL", "EVERYTHING", NULL };
static const char *const shadowrun_summon_choices[] = { "0", "1", NULL };
static const char *const shadowrun_summon_names[] = { "ELEMENTAL", "SPIRIT BEAR", NULL };
static const char *const shadowrun_tree_names[] = { "THROWN", "PLANTED", NULL };
static const char *const shadowrun_weapon_slot_choices[] = { "1", "2", "3", "4", NULL };
/* (the campaign LOAD CAMPAIGN plays, and what enemies drop in it) */
static const char *const shadowrun_campaign_choices[] = { "artifact", "sp2", NULL };
static const char *const shadowrun_campaign_names[] = { "THE ARTIFACT", "2004 MISSION", NULL };
static const char *const shadowrun_drop_choices[] = { "0", "7", "5", NULL };
static const char *const shadowrun_drop_names[] = { "OFF", "TELEPORT", "HEALTH PACK", NULL };
static const char *const exposure_choices[] = { "0.5", "0.75", "1", "1.25", "1.5", "2", NULL };
static const char *const volume_choices[] = { "0", "0.1", "0.2", "0.3", "0.4", "0.5", "0.6", "0.7", "0.8", "0.9", "1",
	NULL };
static const char *const volume_names[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", NULL };
/* (network.service: OGH.Live has no adapter yet, network_service.h) */
static const char *const service_choices[] = { "delta", "ogh_live", NULL };
static const char *const service_names[] = { "DELTA", "OGH.LIVE (NOT YET)", NULL };
static const char *const join_clipboard_choices[] = { "ask", "always", "never", NULL };
static const char *const chat_show_choices[] = { "all", "team", "off", NULL };
static const char *const chat_filter_choices[] = { "mask", "hide", "show", NULL };
#ifdef HALO_ANDROID
static const char *const touch_controls_choices[] = { "on", "off", "auto", NULL };
static const char *const touch_controls_names[] = { "ON", "OFF", "AUTO", NULL };
#endif
#ifdef HALO_HALO2
/* (halo2.shadows' stencil tier, a look to try: STENCIL SHADOWS. Off is the
setting's default, Halo 2's own shadows; its other tiers are config.toml's
alone, h2_shadows.h) */
static const char *const stencil_shadows_choices[] = { "", "stencil", NULL };
static const char *const stencil_shadows_names[] = { "OFF", "ON", NULL };
#endif
static const char *const show_hide_choices[] = { "true", "false", NULL };
static const char *const show_hide_names[] = { "SHOW", "HIDE", NULL };

/* (display.anti_aliasing's: the words config.toml takes, but on Android,
whose OpenGL ES draws SMAA as FXAA and supersampling as none, d3d8_gl.c's
anti_aliasing_values: the four it draws, as Video Setup's Android row has
them, tools/port_settings.py) */
#ifdef HALO_ANDROID
static const char *const anti_aliasing_choices[] = { "off", "fxaa", "msaa2x", "msaa4x", NULL };
static const char *const anti_aliasing_names[] = { "OFF", "FXAA", "MSAA 2X", "MSAA 4X", NULL };
#else
static const char *const anti_aliasing_choices[] = { "off", "fxaa", "smaa", "ssaa2x", "msaa2x", "msaa4x", "msaa8x",
	NULL };
static const char *const anti_aliasing_names[] = { "OFF", "FXAA", "SMAA", "SSAA 2X", "MSAA 2X", "MSAA 4X", "MSAA 8X",
	NULL };
#endif

#ifdef HALO_CONSOLE_HANDHELD_BUTTONS
#define SETTINGS_ROWS_HANDHELD_CHOICES 1
#include "settings_rows_handheld.inc"
#undef SETTINGS_ROWS_HANDHELD_CHOICES
#endif

static const struct settings_row settings_rows[] =
{
	{ _in_display, "DISPLAY MODE", "display.mode", _kind_words, NULL, NULL, 0, 1 },
#ifdef HALO_LAUNCHER
	{ _in_display, "RESOLUTION", "display.resolution", _kind_resolutions, NULL, NULL, 0, 1 },
	{ _in_display, "WINDOW SIZE", "display.window_size", _kind_window_sizes, NULL, NULL, 0, 1 },
#endif
	{ _in_display, "V-SYNC", "display.vsync", _kind_vsync, NULL, NULL, 0, 1 },
	{ _in_display, "VARIABLE REFRESH", "display.vrr", _kind_words, NULL, NULL, 0, 1 },
	{ _in_display, "ANTI-ALIASING", "display.anti_aliasing", _kind_choices, anti_aliasing_choices,
	  anti_aliasing_names, 0, 0 },
	/* (a restart only for HDR DISPLAY: settings_row_restart) */
	{ _in_display, "HDR", "display.hdr", _kind_hdr, hdr_choices, hdr_names, 0, 0 },
	{ _in_display, "TONE MAPPING", "display.hdr_tone_mapping", _kind_words, NULL, NULL, 0, 0 },
	{ _in_display, "HDR BRIGHTNESS", "display.hdr_paper_white", _kind_choices, hdr_white_choices, hdr_white_names, 0, 0 },
	{ _in_display, "HDR PEAK", "display.hdr_peak", _kind_choices, hdr_peak_choices, hdr_peak_names, 0, 0 },
	{ _in_display, "HUD BRIGHTNESS", "display.hdr_ui_nits", _kind_choices, hdr_white_choices, hdr_ui_names, 0, 0 },
	/* (below the common rows: OpenGL, the default, is the one most keep) */
#ifdef HALO_BGFX
	{ _in_display, "RENDERER", "display.renderer", _kind_choices, renderer_choices, renderer_names, 1, 0 },
#endif
#if defined(__APPLE__) && !defined(HALO_IOS)
	{ _in_display, "METAL HUD", "display.metal_hud", _kind_toggle, NULL, NULL, 1, 0 },
#endif
#ifdef HALO_LAUNCHER
	/* (the setup screen's own: how PLAY shows the ways to play, launcher.c) */
	{ _in_display, "GAME LIST", "launcher.game_list", _kind_words, NULL, NULL, 0, 0 },
#endif
	/* (the menus, text and buttons, as Video Setup's INTERFACE orders them;
	in the Guide too: the way back from the Xbox's menus, which have no
	screen of it, #1210) */
	{ _in_display | _in_guide, "MENU STYLE", "display.menus", _kind_choices, menus_choices, NULL, 0, 0 },
	/* (read when a settings page opens: the next one, no restart) */
	{ _in_display | _in_guide, "MENUS ENGINE", "display.menus_engine", _kind_choices, menus_engine_choices,
	  menus_engine_names, 0, 0 },
#ifdef HALO_HALO2
	{ _in_display | _in_guide, "HALO 2 MENUS", "halo2.menus", _kind_choices, halo2_menus_choices, halo2_menus_names,
	  _restart_in_game, 0 },
	{ _in_display | _in_guide, "HALO 3 MENUS", "halo3.menus", _kind_choices, halo3_menus_choices, halo3_menus_names,
	  _restart_in_game, 0 },
#endif
#ifdef HALO_TITLE_CHOICE
	{ _in_display, "TITLE FONT", "display.title_font", _kind_choices, title_font_choices, NULL, 0, 0 },
#endif
#ifdef HALO_HD_BUTTONS
	{ _in_display | _in_guide, "BUTTON STYLE", "input.button_style", _kind_choices, button_style_choices, NULL, 0, 0 },
	{ _in_display | _in_guide, "MENU BUTTONS", "input.button_look", _kind_choices, button_look_choices, NULL, 0, 0 },
	{ _in_display | _in_guide, "HUD BUTTONS", "input.hud_buttons", _kind_choices, hud_buttons_choices, NULL, 0, 0 },
#endif
#ifdef HALO_ANDROID
	/* (Auto hides them while a controller is used) */
	{ _in_display | _in_guide, "TOUCH CONTROLS", "input.touch_controls", _kind_choices, touch_controls_choices,
	  touch_controls_names, 0, 0 },
#endif
	{ _in_display | _in_guide, "SCOREBOARD ICONS", "display.scoreboard_icons", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "PING METER", "display.ping_meter", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "NET INFO", "display.net_info", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "KILL FEED", "display.kill_feed", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "PRESET", "display.preset", _kind_preset, preset_choices, NULL, 0, 0 },
	{ _in_display | _in_guide, "LIGHTING", "display.lighting", _kind_preset, lighting_choices, NULL, 0, 0 },
#ifdef HALO_HALO2
	/* (NOT SUPPORTED where it can't draw: settings_row_unavailable) */
	{ _in_display | _in_guide, "STENCIL SHADOWS", "halo2.shadows", _kind_choices, stencil_shadows_choices,
	  stencil_shadows_names, 0, 0 },
#endif
#if !defined(HALO_CONSOLE) && !defined(HALO_GL_ES)
	{ _in_display | _in_guide, "BRIGHTNESS", "display.gamma", _kind_choices, brightness_choices, brightness_names,
	  0, 0 },
#endif
	{ _in_display | _in_guide, "CAMO WEAPON FIX", "display.camo_weapon_fix", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "PLASMA SPARKS", "display.plasma_sparks", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "SHIELD LOOK", "display.shield_look", _kind_choices, shield_look_choices,
	  shield_look_names, 0, 0 },
	{ _in_display | _in_guide, "HELMET FLAMES", "display.developer_flames", _kind_toggle, NULL, NULL, 0, 0 },
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (in the Guide's SETTINGS, its DISPLAY page's LIGHTING block, under
	LIGHTING: ray tracing's rows, parked until bgfx draws it, row_shown.
	The glow's strength is in config.toml alone) */
	{ _in_lighting | _in_guide, "RAY TRACING", "display.ray_tracing", _kind_choices, ray_tracing_choices,
	  ray_tracing_names, 0, 0 },
	{ _in_lighting | _in_guide, "RT QUALITY", "display.ray_tracing_quality", _kind_choices, rt_quality_choices, NULL,
	  0, 0 },
#endif
#ifdef HALO_PORT_RAGDOLLS
	{ _in_display | _in_guide, "RAGDOLLS", "display.ragdolls", _kind_toggle, NULL, NULL, 0, 0 },
#endif
	{ _in_display | _in_guide, "RETICLE SIZE", "display.reticle_scale", _kind_choices, reticle_size_choices,
	  reticle_size_names, 0, 0 },
	{ _in_display | _in_guide, "CROSSHAIR", "display.crosshair_position", _kind_choices, crosshair_position_choices,
	  crosshair_position_names, 0, 0 },
	{ _in_display | _in_guide, "WEAPON MODEL", "display.first_person_weapon", _kind_toggle, NULL, NULL, 0, 0 },
#ifndef HALO_XBOX_CONSOLE
	{ _in_display | _in_guide, "FIRST-PERSON LEGS", "display.first_person_legs", _kind_toggle, NULL, NULL, 0, 0 },
#endif

#ifdef HALO_LAUNCHER
	{ _in_audio, "OUTPUT", "audio.device", _kind_audio_devices, NULL, NULL, 1, 0 },
	{ _in_audio, "MICROPHONE", "audio.voice_input_device", _kind_audio_inputs, NULL, NULL, 0, 0 },
#endif
	{ _in_audio, "SPEAKERS", "audio.channels", _kind_choices, channels_choices, NULL, 1, 0 },
	{ _in_audio | _in_guide, "LOUDNESS", "audio.loudness", _kind_words, NULL, NULL, 0, 0 },
	{ _in_audio, "3D AUDIO", "audio.spatial", _kind_choices, audio_spatial_choices, audio_spatial_names, 0, 0 },
	{ _in_audio, "DOPPLER", "audio.doppler", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_audio | _in_guide, "HIT SOUNDS", "audio.hit_sounds", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_audio | _in_guide, "MODS FOLDER", "game.mods", _kind_toggle, NULL, NULL, 0, 0 },
	/* (lua.scripts: the builds without Lua leave it out, as a key they
	have not) */
	{ _in_guide, "CHIMERA SCRIPTS", "lua.scripts", _kind_toggle, NULL, NULL, 0, 0 },
	/* (OpenSauce's looks, drawn only on maps that carry them; a build
	without the key leaves the row out) */
	{ _in_guide, "OPENSAUCE EFFECTS", "display.opensauce_effects", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "MOTION BLUR", "display.opensauce_motion_blur", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "BLUR AMOUNT", "display.opensauce_motion_blur_amount", _kind_choices, opensauce_blur_choices, NULL,
	  0, 0 },
	{ _in_guide, "WEAPON FORWARD", "display.opensauce_weapon_forward", _kind_choices, opensauce_weapon_choices,
	  NULL, 0, 0 },
	{ _in_guide, "WEAPON RIGHT", "display.opensauce_weapon_right", _kind_choices, opensauce_weapon_choices, NULL,
	  0, 0 },
	{ _in_guide, "WEAPON UP", "display.opensauce_weapon_up", _kind_choices, opensauce_weapon_choices, NULL, 0, 0 },
	{ _in_audio, "BUFFER SIZE", "audio.buffer_frames", _kind_choices, buffer_choices, NULL, 1, 0 },
	{ _in_audio, "RESAMPLING", "audio.resampling", _kind_words, NULL, NULL, 0, 0 },

	{ _in_network, "UPNP PORT FORWARDING", "network.allow_upnp", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network, "PROTOCOL", "network.protocol", _kind_words, NULL, NULL, 0, 0 },
	{ _in_network, "MAP DOWNLOADS", "network.map_downloads", _kind_words, NULL, NULL, 0, 0 },
	/* (the setup screen's help line for it is the disclaimer: launcher.c) */
	{ _in_network, "MAPS FROM HOSTS", "network.map_downloads_from_host", _kind_words, NULL, NULL, 0, 0 },
	{ _in_network, "LIST MY GAMES", "network.list_hosted_games", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network, "DIRECT IP HOST", "network.direct_ip_host", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network, "HOSTED GAME STATS", "network.report_hosted_games", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network, "JOINED GAME STATS", "network.report_joined_games", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network, "DELTA STATS", "network.report_events", _kind_toggle, NULL, NULL, 0, 0 },
#if HALO_MPBOTS
	/* (the multiplayer bots: mpbots.c, mpbots_lobby.c) */
	{ _in_network | _in_guide, "BOTS", "mpbots.count", _kind_choices, mpbots_count_choices, mpbots_count_names,
	  0, 0 },
	{ _in_network | _in_guide, "BOTS IN PUBLIC GAMES", "mpbots.public", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network | _in_guide, "BOT SKILL", "mpbots.skill", _kind_words, NULL, NULL, 0, 0 },
	{ _in_network | _in_guide, "BOT TEAMS", "mpbots.teams", _kind_words, NULL, NULL, 0, 0 },
	{ _in_network | _in_guide, "BOT VEHICLES", "mpbots.vehicles", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network | _in_guide, "BOT ROUTES", "mpbots.routes", _kind_words, NULL, NULL, 0, 0 },
#endif
	/* (the Guide's own, then the one it shares with Network) */
#ifndef HALO_CONSOLE_HANDHELD_BUTTONS
	{ _in_guide, "OPEN KEY", "controls.delta", _kind_choices, guide_key_choices, NULL, 0, 0 },
#endif
	/* (the Workshop's: Steam's link, where items go, a join's missing map) */
	{ _in_network | _in_guide, "STEAM ACCOUNT", "game.workshop_steam", _kind_steam_link, NULL, NULL, 0, 0 },
	{ _in_guide, "WORKSHOP FOLDER", "paths.steam_downloads", _kind_folder, NULL, NULL, 0, 0 },
	/* (the Workshop's maps in the map lists: with the Workshop's own items
	always listed (workshop_decisions.h), only the maps in Steam's own MCC
	folders, and named so: settings_row_label) */
	{ _in_guide, "WORKSHOP MAPS", "game.workshop_maps", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network | _in_guide, "MAPS WHEN JOINING", "network.workshop_downloads", _kind_words, NULL, NULL, 0, 0 },
	/* (clips start once, with the game: capture_clips.c) */
	{ _in_guide, "CLIPS", "clips.enabled", _kind_toggle, NULL, NULL, _restart_in_game, 0 },
	{ _in_guide, "CLIP LENGTH", "clips.seconds", _kind_choices, clip_length_choices, clip_length_names,
	  _restart_in_game, 0 },
	{ _in_guide, "MISSION ORDER", "game.mcc_campaigns", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "FORGE", "game.forge", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "VERSION", "shadowrun.version", _kind_choices, shadowrun_version_choices, shadowrun_version_names, 0,
		0 },
	{ _in_guide, "HUD", "shadowrun.hud", _kind_choices, shadowrun_build_choices, NULL, 0, 0 },
	{ _in_guide, "WHEEL", "shadowrun.wheel", _kind_choices, shadowrun_wheel_choices, shadowrun_wheel_names, 0, 0 },
	{ _in_guide, "BUY MENU", "shadowrun.buy_menu", _kind_choices, shadowrun_build_choices, NULL, 0, 0 },
	{ _in_guide, "MENUS", "shadowrun.menus", _kind_choices, shadowrun_menus_choices, shadowrun_menus_names, 1, 0 },
	{ _in_guide, "OBJECTIVE MARKER", "shadowrun.objective_marker", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "CAMPAIGN LOADOUT", "shadowrun.campaign_loadout", _kind_choices, shadowrun_loadout_choices,
		shadowrun_loadout_names, 0, 0 },
	{ _in_guide, "SUMMON", "shadowrun.summon_elemental", _kind_choices, shadowrun_summon_choices,
		shadowrun_summon_names, 0, 0 },
	{ _in_guide, "TREE OF LIFE", "shadowrun.tree_of_life", _kind_choices, shadowrun_summon_choices,
		shadowrun_tree_names, 0, 0 },
	{ _in_guide, "WEAPON SLOTS", "shadowrun.weapon_slots", _kind_choices, shadowrun_weapon_slot_choices, NULL, 0, 0 },
	{ _in_guide, "DYNAMIC DIFFICULTY", "shadowrun.dynamic_difficulty", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "UNUSED ENEMIES", "shadowrun.unused_enemies", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "GUN MELEE", "shadowrun.gun_melee", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "CAMPAIGN", "shadowrun.campaign", _kind_choices, shadowrun_campaign_choices,
		shadowrun_campaign_names, 0, 0 },
	{ _in_guide, "AI DROPS", "shadowrun.ai_drops", _kind_choices, shadowrun_drop_choices, shadowrun_drop_names, 0, 0 },
#ifndef HALO_CONSOLE_HANDHELD_BUTTONS
	{ _in_guide, "GUIDE BUTTON", "controls.delta_button", _kind_toggle, NULL, NULL, 0, 0 },
#endif
	{ _in_guide, "CONFIRM BUTTON", "delta.confirm_button", _kind_words, NULL, NULL, 0, 0 },
#ifdef HALO_CONSOLE_HANDHELD_BUTTONS
#define SETTINGS_ROWS_HANDHELD_ROWS 1
#include "settings_rows_handheld.inc"
#undef SETTINGS_ROWS_HANDHELD_ROWS
#endif
#ifndef HALO_CONSOLE_HANDHELD_BUTTONS
	{ _in_guide, "RUMBLE", "delta.rumble", _kind_toggle, NULL, NULL, 0, 0 },
#endif
	{ _in_guide, "SHOW IN MENUS", "delta.menu_item", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "NOTIFICATIONS IN GAME", "delta.notify_in_game", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "FRIEND ONLINE ALERTS", "delta.notify_online", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_network | _in_guide, "SHOW WHEN I'M PLAYING", "network.share_presence", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "THEME", "display.theme", _kind_choices, theme_choices, theme_names, 0, 0 },
	{ _in_network, "JOIN SCREEN", "display.join_screen", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "BACKGROUND", "delta.guide_background", _kind_choices, background_choices, background_names, 0, 0 },
	{ _in_network, "DISCORD", "discord.presence", _kind_words, NULL, NULL, 0, 0 },
	{ _in_network, "CRASH REPORTS", "crash_reports.upload", _kind_words, NULL, NULL, 0, 0 },

	{ _in_updates, "CHECK FOR UPDATES", "update.auto", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_updates, "CHANNEL", "update.channel", _kind_words, NULL, NULL, 0, 0 },

	/* (the Chupathingy menus' settings pages' rows that are in no group:
	menu_screens.c lists them by key, as the Guide's pages do theirs) */
	{ 0, "RESOLUTION", "display.resolution_limit", _kind_choices, resolution_limit_choices, resolution_limit_names, 0, 0 },
	{ _in_guide, "FRAME RATE", "display.max_fps", _kind_choices, max_fps_choices, max_fps_names, 0, 0 },
#if defined(HALO_ANDROID)
	/* (the app's own for phones and handhelds: its HANDHELD page) */
	{ _in_guide, "LOWER WHEN HOT", "tuning.heat_resolution", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "STEADY SPEED", "tuning.sustained_performance", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "SWAP A/B", "input.swap_ab", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "SECOND SCREEN", "display.second_screen", _kind_choices, second_screen_choices, second_screen_names, 0, 0 },
#endif
	{ _in_guide, "PADDLE P1", "input.paddle_1", _kind_choices, paddle_choices, paddle_names, 0, 0 },
	{ _in_guide, "PADDLE P2", "input.paddle_2", _kind_choices, paddle_choices, paddle_names, 0, 0 },
	{ _in_guide, "PADDLE P3", "input.paddle_3", _kind_choices, paddle_choices, paddle_names, 0, 0 },
	{ _in_guide, "PADDLE P4", "input.paddle_4", _kind_choices, paddle_choices, paddle_names, 0, 0 },
#ifdef HALO_STEAM_DECK
	/* (the Steam Deck build's own: its STEAM DECK page) */
	{ _in_guide, "MENU FRAME RATE", "tuning.menu_fps", _kind_choices, menu_fps_choices, menu_fps_names, 0, 0 },
	{ _in_guide, "FRAME WAIT", "tuning.frame_wait", _kind_words, NULL, NULL, 0, 0 },
#endif
	{ _in_guide, "FIELD OF VIEW", "display.field_of_view", _kind_choices, field_of_view_choices, field_of_view_names, 0, 0 },
	{ 0, "VEHICLE FOV", "display.vehicle_field_of_view", _kind_choices, vehicle_fov_choices, vehicle_fov_names, 0, 0 },
	{ 0, "VIEWMODEL FOV", "display.viewmodel_field_of_view", _kind_choices, viewmodel_fov_choices, viewmodel_fov_names,
	  0, 0 },
	{ 0, "RETICLE FOLLOWS FOV", "display.reticle_scales_with_fov", _kind_toggle, NULL, NULL, 0, 0 },
	/* (the Guide's GAME page's, for every menu set, as FRAME RATE and FIELD
	OF VIEW are its DISPLAY page's: the Chupathingy menus' Controls Setup
	has its own) */
	{ _in_guide, "MOUSE SENSITIVITY", "input.mouse_sensitivity", _kind_choices, mouse_sensitivity_choices, NULL, 0, 0 },
	{ 0, "RESOLUTION SCALING", "display.resolution_scaling", _kind_choices, resolution_scaling_choices, NULL, 0, 0 },
	{ 0, "SHADOW RESOLUTION", "display.shadow_resolution", _kind_choices, shadow_resolution_choices, NULL, 0, 0 },
	{ 0, "SOFT SHADOWS", "display.shadow_filtering", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "FULL MODEL DETAIL", "display.full_model_detail", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "ANISOTROPIC FILTERING", "display.anisotropic_filtering", _kind_choices, anisotropic_choices,
	  anisotropic_names, 0, 0 },
	{ 0, "FAR CLIP", "display.far_clip_distance", _kind_choices, far_clip_choices, far_clip_names, 0, 0 },
	{ 0, "HIGH-RES TEXT", "display.high_res_text", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "HIGH-RES HUD", "display.high_res_hud", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "SAFE ZONES", "display.hud_safe_zone", _kind_choices, safe_zone_choices, safe_zone_names, 0, 0 },
	{ 0, "MCC SAFE ZONES", "display.mcc_hud_safe_zone", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "CONSOLE", "display.console_style", _kind_choices, console_style_choices, console_style_names, 0, 0 },
	{ 0, "PLAYER NAMES", "display.player_names", _kind_choices, player_names_choices, NULL, 0, 0 },
	{ 0, "PLAYER NAME SIZE", "display.player_name_scale", _kind_choices, name_scale_choices, name_scale_names, 0, 0 },
	{ 0, "SCOREBOARD LAYOUT", "display.scoreboard_team_layout", _kind_choices, scoreboard_layout_choices,
	  scoreboard_layout_names, 0, 0 },
	{ 0, "SCOREBOARD PANEL", "display.scoreboard_background", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "CO-OP KILLS AND DEATHS", "display.coop_scoreboard_stats", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "POWERUP TIMERS", "display.powerup_timers", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "MATCH TIMER", "display.match_timer", _kind_choices, match_timer_choices, NULL, 0, 0 },
	{ 0, "FOLLOW CAMERA", "display.follow_camera", _kind_choices, follow_camera_choices, NULL, 0, 0 },
	{ 0, "DEATH CAMERA", "display.death_camera", _kind_choices, death_camera_choices, NULL, 0, 0 },
	{ 0, "AUTO SCOREBOARD", "display.auto_scoreboard", _kind_choices, auto_scoreboard_choices,
	  auto_scoreboard_names, 0, 0 },
	{ 0, "SIMPLE COLORS", "display.simple_colors", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "EXPOSURE", "display.hdr_exposure", _kind_choices, exposure_choices, NULL, 0, 0 },
	{ 0, "MASTER VOLUME", "audio.volume", _kind_choices, volume_choices, volume_names, 0, 0 },
	{ 0, "MUSIC VOLUME", "audio.music_volume", _kind_choices, volume_choices, volume_names, 0, 0 },
	{ 0, "EFFECTS VOLUME", "audio.effects_volume", _kind_choices, volume_choices, volume_names, 0, 0 },
	{ 0, "INTERNET PLAY", "network.online", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "ONLINE SERVICE", "network.service", _kind_choices, service_choices, service_names, 0, 0 },
	{ 0, "JOIN FROM CLIPBOARD", "network.join_from_clipboard", _kind_choices, join_clipboard_choices, NULL, 0, 0 },
	{ 0, "COPY INVITE LINK", "network.copy_to_clipboard", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "CHAT", "chat.enabled", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "SHOW CHAT", "chat.show", _kind_choices, chat_show_choices, NULL, 0, 0 },
	{ 0, "WORD FILTER", "chat.filter", _kind_choices, chat_filter_choices, NULL, 0, 0 },
	{ 0, "STREAMER MODE", "chat.streamer_mode", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "DISCORD SERVER NAME", "discord.show_server_name", _kind_choices, show_hide_choices, show_hide_names, 0, 0 },
	{ 0, "DISCORD INVITES", "discord.show_join", _kind_toggle, NULL, NULL, 0, 0 },

};

#define NUMBER_OF_SETTINGS_ROWS ((int)(sizeof(settings_rows) / sizeof(settings_rows[0])))

/* ---------- words */

/* a value as a row shows it: in capitals, "_" a space */
static void shown(const char *value, char *text, int size)
{
	int index;

	for (index = 0; value[index] && index + 1 < size; index++)
		text[index] = value[index] == '_' ? ' ' : (char)toupper((unsigned char)value[index]);
	if (size > 0)
		text[index < size ? index : size - 1] = '\0';
}

static int same(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
	{
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	}
	return *a == *b;
}

/* the same number written two ways ("2" and "2.00") */
static int same_number(const char *a, const char *b)
{
	char *a_end, *b_end;
	double x = strtod(a, &a_end), y = strtod(b, &b_end);

	return a_end != a && !*a_end && b_end != b && !*b_end && x - y < 0.0001 && y - x < 0.0001;
}

static void current(const char *key, char *text, int size)
{
	/* (OPENSAUCE EFFECTS: what is drawn, the older two's while it isn't set) */
	if (!strcmp(key, "display.opensauce_effects") && config_setting_kind(key) >= 0)
	{
		snprintf(text, (size_t)size, "%s", config_opensauce_effects() ? "true" : "false");
		return;
	}
	/* (3D AUDIO: what plays, the older two's while it isn't set) */
	if (!strcmp(key, "audio.spatial") && config_audio_spatial_word())
	{
		snprintf(text, (size_t)size, "%s", config_audio_spatial_word());
		return;
	}
	/* (RENDERER: what draws, Direct3D 11 on NVIDIA while it follows the
	default, config_renderer_shown) */
	if (!strcmp(key, "display.renderer") && config_setting_kind(key) >= 0)
	{
		snprintf(text, (size_t)size, "%s", config_renderer_shown());
		return;
	}
	if (!config_text(key, text, (size_t)size))
		text[0] = '\0';
	/* (FRAME RATE: 30, the Xbox's own frames, while an older file's
	display.interpolation is off and display.max_fps isn't set) */
	if (!strcmp(key, "display.max_fps") && text[0] && !config_interpolation())
		snprintf(text, (size_t)size, "30");
}

/* ---------- a row's values: the count, and the one at index (value and
name), from its kind */

enum
{
	/* (the mouse's sensitivities: 80) */
	MAXIMUM_VALUES = 96,
	VALUE_SIZE = 96,
};

struct values
{
	int count;
	char value[MAXIMUM_VALUES][VALUE_SIZE];
	char name[MAXIMUM_VALUES][VALUE_SIZE];
};

static void values_list(const struct settings_row *row, struct values *values);

static void values_add(struct values *values, const char *value, const char *name)
{
	if (values->count >= MAXIMUM_VALUES)
		return;
	snprintf(values->value[values->count], VALUE_SIZE, "%s", value);
	if (name)
		snprintf(values->name[values->count], VALUE_SIZE, "%s", name);
	else
		shown(value, values->name[values->count], VALUE_SIZE);
	values->count++;
}

/* the values that draw as the Xbox did, named with (XBOX) after them, as
FRAME RATE's 30 (XBOX) is, in place of a help line saying so */
static const struct
{
	const char *key;
	const char *value;
} xbox_values[] =
{
	{ "display.light_effects", "off" },
	{ "display.camo_weapon_fix", "false" },
	{ "display.plasma_sparks", "false" },
	{ "display.ragdolls", "false" },
	{ "display.glow", "off" },
	{ "display.ray_tracing", "off" },
};

static void values_mark_xbox(const struct settings_row *row, struct values *values)
{
	size_t entry;
	int index;

	for (entry = 0; entry < sizeof(xbox_values) / sizeof(xbox_values[0]); entry++)
	{
		if (strcmp(row->key, xbox_values[entry].key))
			continue;
		for (index = 0; index < values->count; index++)
		{
			size_t length = strlen(values->name[index]);

			if (same(values->value[index], xbox_values[entry].value) && length + 8 <= VALUE_SIZE)
				memcpy(values->name[index] + length, " (XBOX)", 8);
		}
	}
}

static void values_of(const struct settings_row *row, struct values *values)
{
	values_list(row, values);
	values_mark_xbox(row, values);
}

#ifdef HALO_STEAM_DECK
/* what the LCD Deck's 60 Hz SDR screen can't show: FRAME RATE's 90 and HDR's
HDR DISPLAY (steam_deck_model.h; a file's runs as 60 or TONE MAPPED there,
port_config.c). The OLED Deck has both */
static int lcd_deck_hides(const struct settings_row *row, const char *choice)
{
	if (steam_deck_model() != STEAM_DECK_LCD)
		return 0;
	return (!strcmp(row->key, "display.max_fps") && !strcmp(choice, "90")) ||
		(row->kind == _kind_hdr && !strcmp(choice, "hdr_display"));
}
#endif

static void values_list(const struct settings_row *row, struct values *values)
{
	int index;

	values->count = 0;
	switch (row->kind)
	{
	case _kind_toggle:
		values_add(values, "false", "OFF");
		values_add(values, "true", "ON");
		break;
	case _kind_words:
	{
		const char *word;

		for (index = 0; (word = config_setting_word(row->key, index)) != NULL; index++)
		{
			/* (display.mode's empty word, config_display_mode's: not one
			to pick) */
			/* (network.protocol's "opence" shows as LEGACY, the name the
			menus give that protocol; config.toml's word stays) */
			if (word[0])
				values_add(values, word,
					!strcmp(row->key, "network.protocol") && !strcmp(word, "opence") ? "LEGACY" : NULL);
		}
		break;
	}
	case _kind_choices:
	case _kind_hdr:
		for (index = 0; row->choices[index]; index++)
		{
#ifdef HALO_STEAM_DECK
			if (lcd_deck_hides(row, row->choices[index]))
				continue;
#endif
			values_add(values, row->choices[index], row->names ? row->names[index] : NULL);
		}
		break;
	case _kind_vsync:
		values_add(values, "off", "OFF");
		values_add(values, "on", "ON");
		if (config_setting_kind("tuning.present_mode") >= 0)
			values_add(values, "adaptive", "ADAPTIVE");
		break;
#ifdef HALO_LAUNCHER
	case _kind_resolutions:
	case _kind_window_sizes:
	{
		long widths[MAXIMUM_VALUES], heights[MAXIMUM_VALUES];
		int count = row->kind == _kind_resolutions ?
			platform_display_resolutions(widths, heights, MAXIMUM_VALUES - 1) :
			platform_window_sizes(widths, heights, MAXIMUM_VALUES - 1);
		char size[32];

		/* (Native with the display's own size, so a display larger than
		the sizes listed shows as larger) */
		if (row->kind == _kind_resolutions)
		{
			long native_width, native_height;

			if (platform_display_native_size(&native_width, &native_height))
				snprintf(size, sizeof(size), "NATIVE %ldx%ld", native_width, native_height);
			else
				snprintf(size, sizeof(size), "NATIVE");
			values_add(values, "native", size);
		}
		for (index = 0; index < count; index++)
		{
			snprintf(size, sizeof(size), "%ldx%ld", widths[index], heights[index]);
			values_add(values, size, size);
		}
		break;
	}
	case _kind_audio_devices:
	{
		const char *names[MAXIMUM_VALUES];
		int count = platform_audio_device_names(names, MAXIMUM_VALUES - 1);

		values_add(values, "default", "SYSTEM DEFAULT");
		for (index = 0; index < count; index++)
			values_add(values, names[index], names[index]);
		break;
	}
	case _kind_audio_inputs:
	{
		const char *names[MAXIMUM_VALUES];
		int count = platform_audio_input_device_names(names, MAXIMUM_VALUES - 1);

		values_add(values, "", "SYSTEM DEFAULT");
		for (index = 0; index < count; index++)
			values_add(values, names[index], names[index]);
		break;
	}
#endif
	default:
		break;
	}
}

/* ---------- the preset (display.preset: port_config.c) */

/* the preset shown (its word, or "custom"): display.preset's, or
display.lighting's */
static const char *preset_now(const char *key)
{
	const char *shown = strcmp(key, "display.lighting") ? config_preset_shown() : config_lighting_shown();

	return shown ? shown : "custom";
}

/* a preset chosen: its word written, and its settings back to following it */
static int preset_choose(const char *key, const char *word)
{
	return strcmp(key, "display.lighting") ? config_preset_choose(word) : config_lighting_choose(word);
}

/* whether PRESET or LIGHTING sets the setting (one that follows them takes
their value, not its default) */
static int preset_sets(const char *key)
{
	const char *name;
	int index;

	for (index = 0; index < MAXIMUM_VALUES && (name = config_preset_setting(index)) != NULL; index++)
	{
		if (!strcmp(name, key))
			return 1;
	}
	for (index = 0; index < MAXIMUM_VALUES && (name = config_lighting_knob(index)) != NULL; index++)
	{
		if (!strcmp(name, key))
			return 1;
	}
	return 0;
}

/* a step from the preset shown: from CUSTOM, the preset it was made from
again (its settings back to following it), else the next */
static void preset_step(const struct settings_row *row, int step)
{
	char stored[VALUE_SIZE];
	int index, count, found = 0;

	current(row->key, stored, sizeof(stored));
	for (count = 0; row->choices[count]; count++)
	{
		if (same(row->choices[count], stored))
			found = count;
	}
	if (same(preset_now(row->key), "custom"))
	{
		preset_choose(row->key, row->choices[found]);
		return;
	}
	index = ((found + step) % count + count) % count;
	preset_choose(row->key, row->choices[index]);
}

/* ---------- the HDR row (display.hdr and display.hdr_output: port_config.c) */

/* whether HDR DISPLAY is on (the window's HDR), and as it was when the game
started (-1 until a row first asks): a restart shows a change of it */
static int hdr_display_started = -1;

static int hdr_display_now(void)
{
	const char *shown = config_hdr_shown();

	return shown && !strcmp(shown, "hdr_display");
}

static void hdr_started(void)
{
	if (hdr_display_started < 0)
		hdr_display_started = hdr_display_now();
}

/* the row's value as config.toml has it: the HDR row's level, from its two
settings, or its key's */
static void row_current(const struct settings_row *row, char *text, int size)
{
	if (row->kind == _kind_hdr)
	{
		const char *shown = config_hdr_shown();

		hdr_started();
		snprintf(text, (size_t)size, "%s", shown ? shown : "");
		return;
	}
	if (row->kind == _kind_vsync)
	{
		const char *shown = config_vsync_shown();

		snprintf(text, (size_t)size, "%s", shown ? shown : "");
		return;
	}
	current(row->key, text, size);
}

static int row_write(const struct settings_row *row, const char *value)
{
	if (row->kind == _kind_hdr)
	{
		hdr_started();
		return config_hdr_choose(value);
	}
	if (row->kind == _kind_vsync)
		return config_vsync_choose(value);
	if (!strcmp(row->key, "display.max_fps"))
		return config_frame_rate_choose(value);
	if (!strcmp(row->key, "network.map_downloads"))
		return config_map_downloads_choose(value);
	if (!strcmp(row->key, "audio.spatial"))
		return config_audio_spatial_choose(value);
	return config_write(row->key, value);
}

/* ---------- public code */

static void (*steam_link_action)(void);
static int workshop_offered;

void settings_rows_set_steam_link_action(void (*action)(void))
{
	steam_link_action = action;
}

void settings_rows_set_workshop_offered(int offered)
{
	workshop_offered = offered;
}

/* whether the game shows in a window (port_config.c's config_display_mode) */
static int display_windowed(void)
{
	return !strcmp(config_display_mode(), "windowed");
}

int settings_key_hdr_level(const char *key)
{
	if (!strcmp(key, "display.hdr_tone_mapping") || !strcmp(key, "display.hdr_exposure"))
		return 1;
	if (!strcmp(key, "display.hdr_paper_white") || !strcmp(key, "display.hdr_peak") ||
		!strcmp(key, "display.hdr_ui_nits"))
	{
		return 2;
	}
	return 0;
}

/* whether a row shows in this build now: its key this build's, and the
rows that depend on something only where it is */
static int row_shown(int row)
{
	if (config_setting_kind(settings_rows[row].key) < 0)
		return 0;
#ifdef HALO_CONSOLE_HANDHELD_BUTTONS
	if (!handheld_row_shown(settings_rows[row].key))
		return 0;
#endif
	/* (Steam's link: where the built-in Steam download is, and something opens it) */
	if ((settings_rows[row].kind == _kind_steam_link || settings_rows[row].kind == _kind_folder) &&
		(!steam_link_available() || !steam_link_action))
	{
		return 0;
	}
#ifdef HALO_ANDROID
	/* (WORKSHOP FOLDER: the phone's picker gives no folder the game can write
	to, so the downloads stay in the app's own folder; WORKSHOP MAPS: the
	phone has no Steam folders of its own to list) */
	if (settings_rows[row].kind == _kind_folder || !strcmp(settings_rows[row].key, "game.workshop_maps"))
		return 0;
#endif
	/* (HDR's rows: with HDR on, and those of an HDR display's with HDR
	DISPLAY) */
	if (settings_key_hdr_level(settings_rows[row].key))
	{
		const char *shown = config_hdr_shown();
		int level = !shown || !strcmp(shown, "off") ? 0 : !strcmp(shown, "hdr_display") ? 2 : 1;

		if (level < settings_key_hdr_level(settings_rows[row].key))
			return 0;
	}
#ifdef HALO_HALO2
	/* (HALO 2 MENUS, HALO 3 MENUS: only with both of the game's sets of
	files here; with one, that one plays and there is nothing to pick) */
	if ((!strcmp(settings_rows[row].key, "halo2.menus") && halo2_files_row_choices(2) < 2) ||
		(!strcmp(settings_rows[row].key, "halo3.menus") && halo2_files_row_choices(3) < 2))
	{
		return 0;
	}
#endif
	/* (ONLINE SERVICE: only Delta serves anything yet, so with
	debug.service_choice, or once something else is picked) */
	if (!strcmp(settings_rows[row].key, "network.service") && !config_boolean("debug.service_choice") &&
		same(config_string("network.service"), "delta"))
	{
		return 0;
	}
	/* (Workshop maps: where the Guide has WORKSHOP, MCC on this computer) */
	if (!workshop_offered && !strcmp(settings_rows[row].key, "game.workshop_maps"))
		return 0;
	/* (Resolution and Window Size in one place, as Video Setup has them:
	Window Size in a window, where Resolution does nothing, and
	Resolution otherwise) */
	if ((settings_rows[row].kind == _kind_window_sizes && !display_windowed()) ||
		(settings_rows[row].kind == _kind_resolutions && display_windowed()))
	{
		return 0;
	}
#if defined(__APPLE__) && !defined(HALO_IOS)
	/* (Metal HUD: with the Metal renderer, the one Apple's HUD draws over;
	nothing shows over OpenGL) */
	if (!strcmp(settings_rows[row].key, "display.metal_hud"))
	{
		char renderer[VALUE_SIZE];

		current("display.renderer", renderer, sizeof(renderer));
		if (!same(renderer, "bgfx"))
			return 0;
	}
#endif
#if defined(HALO_ANDROID) && defined(HALO_64BIT)
	/* (Forge: with a controller, xinput_sdl.c; the touch controls have none
	of its buttons yet) */
	if (!strcmp(settings_rows[row].key, "game.forge") && !platform_gamepad_in_use())
		return 0;
#endif
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (ray tracing: parked until bgfx draws it, its settings in config.toml
	alone) */
	if (!strcmp(settings_rows[row].key, "display.ray_tracing") ||
		!strcmp(settings_rows[row].key, "display.ray_tracing_quality"))
	{
		return 0;
	}
#endif
	return 1;
}

/* the rows shown now, and each group's in order: worked out again when what
row_shown reads may have changed (a setting written, config.toml changed,
the Steam link's action or WORKSHOP offered). row_shown looks up settings,
and the Guide's SETTINGS asks for its rows by their place hundreds of times
a frame (#2749: a fifth of a second a frame) */
static struct
{
	int made;
	unsigned long changes;
	int workshop_offered, steam_link, gamepad;
	unsigned char shown[NUMBER_OF_SETTINGS_ROWS];
	short counts[NUMBER_OF_SETTINGS_GROUPS];
	short rows[NUMBER_OF_SETTINGS_GROUPS][NUMBER_OF_SETTINGS_ROWS];
} shown_rows;

static void shown_rows_check(void)
{
	unsigned long changes = config_changes();
	int steam_link = steam_link_action != NULL, row, group;
#if defined(HALO_ANDROID) && defined(HALO_64BIT)
	/* (FORGE's row: a controller in use) */
	int gamepad = platform_gamepad_in_use();
#else
	int gamepad = 0;
#endif

	if (shown_rows.made && shown_rows.changes == changes && shown_rows.workshop_offered == workshop_offered &&
		shown_rows.steam_link == steam_link && shown_rows.gamepad == gamepad)
	{
		return;
	}
	shown_rows.made = 1;
	shown_rows.changes = changes;
	shown_rows.workshop_offered = workshop_offered;
	shown_rows.steam_link = steam_link;
	shown_rows.gamepad = gamepad;
	for (group = 0; group < NUMBER_OF_SETTINGS_GROUPS; group++)
		shown_rows.counts[group] = 0;
	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		shown_rows.shown[row] = (unsigned char)row_shown(row);
		for (group = 0; shown_rows.shown[row] && group < NUMBER_OF_SETTINGS_GROUPS; group++)
		{
			if (settings_rows[row].groups & (1u << group))
				shown_rows.rows[group][shown_rows.counts[group]++] = (short)row;
		}
	}
}

const struct settings_row *settings_row_at(int group, int index)
{
	if (group < 0 || group >= NUMBER_OF_SETTINGS_GROUPS || index < 0)
		return NULL;
	shown_rows_check();
	return index < shown_rows.counts[group] ? &settings_rows[shown_rows.rows[group][index]] : NULL;
}

int settings_row_count(int group)
{
	if (group < 0 || group >= NUMBER_OF_SETTINGS_GROUPS)
		return 0;
	shown_rows_check();
	return shown_rows.counts[group];
}

const struct settings_row *settings_row_for_key(const char *key)
{
	int row;

	shown_rows_check();
	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if (shown_rows.shown[row] && !strcmp(settings_rows[row].key, key))
			return &settings_rows[row];
	}
	return NULL;
}

/* ---------- the Guide's SETTINGS pages (settings_rows.h) */

static const char *const page_names[NUMBER_OF_SETTINGS_PAGES] =
{
	"DISPLAY", "SOUND", "GAME", "MODS", "GUIDE",
#ifdef SETTINGS_ALL_IN_GUIDE
	"ALL",
#endif
#ifdef HALO_STEAM_DECK
	"STEAM DECK",
#endif
#if defined(HALO_ANDROID)
	"HANDHELD",
#endif
	"ABOUT", "SHADOWRUN",
};

static const char *const display_lines[] =
{
	"#MENUS", "display.menus", "display.menus_engine", "halo2.menus", "halo3.menus", "display.theme",
	"delta.guide_background",
	"#BUTTONS", "input.button_style", "input.button_look", "input.hud_buttons",
#ifdef HALO_STEAM_DECK
	/* (FRAME RATE on the STEAM DECK page) */
	"#VIEW", "display.field_of_view",
#else
	"#VIEW", "display.field_of_view", "display.max_fps",
#endif
	/* (Apple's Metal HUD, the frame rate's and frame time's: macOS with
	Metal only, row_shown; NEEDS A RESTART, as it is read at the start, #2746) */
	"display.metal_hud",
	"#HUD", "display.reticle_scale", "display.crosshair_position", "display.ping_meter", "display.net_info",
	"display.scoreboard_icons", "display.kill_feed",
	"#EFFECTS", "display.first_person_weapon", "display.first_person_legs", "display.camo_weapon_fix", "display.plasma_sparks",
	"display.shield_look", "display.ragdolls",
	"display.developer_flames",
	/* (LIGHTING; ray tracing's rows are parked, row_shown) */
	"#LIGHTING", "display.lighting", "halo2.shadows", "display.ray_tracing", "display.ray_tracing_quality",
	NULL
};
static const char *const sound_lines[] =
{
	"audio.loudness", "audio.hit_sounds",
	"#VOICE", "audio.voice_chat", "audio.voice_channel", "audio.voice_positional", "display.voice_speakers",
	"#VOLUME", "audio.voice_volume", "audio.voice_volume_party", "audio.voice_volume_team",
	"audio.voice_volume_proximity", "audio.voice_volume_everyone",
	NULL
};
static const char *const game_lines[] =
{
#ifdef HALO_CONSOLE_HANDHELD_BUTTONS
#define SETTINGS_ROWS_HANDHELD_LINES 1
#include "settings_rows_handheld.inc"
#undef SETTINGS_ROWS_HANDHELD_LINES
#endif
	"game.forge",
	"#MOUSE", "input.mouse_sensitivity",
#ifndef HALO_ANDROID
	/* (the back paddles: Android's are on its HANDHELD page) */
	"#PADDLES", "input.paddle_1", "input.paddle_2", "input.paddle_3", "input.paddle_4",
#endif
	"#CAPTURE", "clips.enabled", "clips.seconds",
	/* (IMPORT MAPS: Android's, the Guide's own row, guide.c) */
	"#MAPS", "@import_maps",
	"#WORKSHOP", "game.workshop_steam", "paths.steam_downloads", "game.workshop_maps", "network.workshop_downloads",
	"game.mcc_campaigns",
#if HALO_MPBOTS
	/* (the multiplayer bots: mpbots.c) */
	"#BOTS", "mpbots.count", "mpbots.public", "mpbots.skill", "mpbots.teams", "mpbots.vehicles", "mpbots.routes",
#endif
	NULL
};
/* (every switch for mods in one place: Chimera's scripts and the mods
folder, then OpenSauce's looks, which only its maps draw) */
static const char *const mods_lines[] =
{
	"lua.scripts", "game.mods",
	"#OPENSAUCE", "display.opensauce_effects", "display.opensauce_motion_blur", "display.opensauce_motion_blur_amount",
	"display.opensauce_weapon_forward", "display.opensauce_weapon_right",
	"display.opensauce_weapon_up",
	NULL
};
static const char *const guide_lines[] =
{
	"#OPENING", "controls.delta", "controls.delta_button", "delta.menu_item",
	"#CONTROLLER", "delta.confirm_button", "delta.rumble",
	"#NOTIFICATIONS", "delta.notify_in_game", "delta.notify_online",
	"#PRIVACY", "network.share_presence",
	"#DEVICES", "@devices", "@link",
	NULL
};
#ifdef HALO_STEAM_DECK
/* (the Steam Deck build's settings for the Deck in one place: the frame
rates of its refresh slider, the battery's, the OLED Deck's HDR. FRAME
RATE is here instead of DISPLAY's #VIEW: a setting has one home) */
static const char *const steam_deck_lines[] =
{
	"#FRAME RATE", "display.max_fps", "display.vsync", "tuning.menu_fps", "tuning.frame_wait",
	"#PICTURE", "display.preset", "display.hdr",
	NULL
};
#endif
#if defined(HALO_ANDROID)
/* (the app's settings for phones and handhelds in one place: the heat's
and the speed's, android64_handheld.c) */
static const char *const handheld_lines[] =
{
	"#SCREENS", "display.second_screen",
	"#HEAT", "tuning.heat_resolution", "tuning.sustained_performance",
	"#CONTROLLER", "input.swap_ab", "input.paddle_1", "input.paddle_2", "input.paddle_3", "input.paddle_4",
	NULL
};
#endif
static const char *const about_lines[] =
{
	"#CHUPATHINGY", "=version", "=platform", "@setup", "@about",
	"#LOGS", "@logs0", "@logs1",
	NULL
};
/* (the Shadowrun prototype's mode's, shown only with it loaded:
settings_page_count) */
static const char *const shadowrun_lines[] =
{
	"shadowrun.version", "shadowrun.hud", "shadowrun.wheel", "shadowrun.buy_menu", "shadowrun.menus",
	"shadowrun.objective_marker", "shadowrun.weapon_slots",
	"shadowrun.campaign_loadout", "shadowrun.summon_elemental",
	"shadowrun.tree_of_life", "shadowrun.dynamic_difficulty", "shadowrun.unused_enemies", "shadowrun.gun_melee",
	/* (the campaign's level and drops, then the unused content's EXTRAS:
	guide.c's own rows, shadowrun_abilities.c) */
	"#CAMPAIGN", "shadowrun.campaign", "shadowrun.ai_drops",
	"#EXTRAS", "@sr_loadout", "@sr_enemies", "@sr_recording", "@sr_item", "@sr_teleport", NULL
};
#ifdef SETTINGS_ALL_IN_GUIDE
/* (ALL's rows are the Guide's own: settings_all_*) */
static const char *const all_lines[] = { NULL };
#endif
static const char *const *const page_lines[NUMBER_OF_SETTINGS_PAGES] =
{
	display_lines, sound_lines, game_lines, mods_lines, guide_lines,
#ifdef SETTINGS_ALL_IN_GUIDE
	all_lines,
#endif
#ifdef HALO_STEAM_DECK
	steam_deck_lines,
#endif
#if defined(HALO_ANDROID)
	handheld_lines,
#endif
	about_lines, shadowrun_lines,
};

#ifdef SETTINGS_ROWS_TEST
static unsigned char shadowrun_mode_active(void) { return 0; }
#else
unsigned char shadowrun_mode_active(void);
#endif

int settings_page_count(void)
{
	/* (SHADOWRUN, the last, only in Shadowrun mode) */
	return shadowrun_mode_active() ? NUMBER_OF_SETTINGS_PAGES : NUMBER_OF_SETTINGS_PAGES - 1;
}

const char *const *settings_page_names(void)
{
	return page_names;
}

const char *const *settings_page_lines(int page)
{
	return page >= 0 && page < NUMBER_OF_SETTINGS_PAGES ? page_lines[page] : NULL;
}

int settings_key_page(const char *key)
{
	int page;
	const char *const *line;

	for (page = 0; page < NUMBER_OF_SETTINGS_PAGES; page++)
	{
		for (line = page_lines[page]; *line; line++)
		{
			if (!strcmp(*line, key))
				return page;
		}
	}
	return -1;
}

const char *settings_row_label(const struct settings_row *row)
{
	if (WORKSHOP_OWN_ITEMS_ALWAYS_LISTED && !strcmp(row->key, "game.workshop_maps"))
		return "STEAM'S MCC MAPS";
	return row->label;
}

/* the clips' rows where the system has no encoder for them (Linux without
a VAAPI H.264 encoder: capture_clips.c) */
static int clips_unavailable(const char *key)
{
#ifdef HALO_CAPTURE
	return (!strcmp(key, "clips.enabled") || !strcmp(key, "clips.seconds")) && capture_clips_unavailable();
#else
	(void)key;
	return 0;
#endif
}

/* a row whose setting a title holds for the session (title_overrides.c's
table, port_config.c's config_override): shown at the value in effect, not
changed meanwhile, settings_row_note saying why */
static int forced(const struct settings_row *row)
{
	return row->kind != _kind_preset && row->kind != _kind_steam_link && row->kind != _kind_folder &&
		config_override_note(row->key) != NULL;
}

/* (STENCIL SHADOWS where the stencil tier can't draw: on OpenGL, or on
Android, h2_stencil_shadows.h; NULL for any other row) */
static const char *stencil_unsupported(const char *key)
{
#ifdef HALO_HALO2
	return !strcmp(key, "halo2.shadows") ? h2_stencil_shadows_unsupported() : NULL;
#else
	(void)key;
	return NULL;
#endif
}

int settings_row_unavailable(const struct settings_row *row)
{
	if (clips_unavailable(row->key) || forced(row) || stencil_unsupported(row->key))
		return 1;
#ifdef HALO_PORT_MODERN_LIGHTING
	return halo_ml_setting_unavailable(row->key);
#else
	return 0;
#endif
}

int settings_row_preset(const struct settings_row *row)
{
	return row->kind == _kind_preset;
}

int settings_row_write_order(const struct settings_row *row)
{
	if (!strcmp(row->key, "display.preset"))
		return 0;
	return !strcmp(row->key, "display.lighting") ? 1 : 2;
}

int settings_row_accept(const struct settings_row *row, int index, int defaulted)
{
	if (forced(row))
		return 0;
	/* (the default: back to following it, the way config.toml has it with
	nothing chosen; a preset's level picked by hand is written, and HDR's
	OFF and V-SYNC's ON as the setup screen's step writes them, the other
	setting of the two kept. A setting PRESET or LIGHTING sets is written
	too: following it would follow the preset's value, not the default, and
	the next start had the preset's back) */
	if (index == settings_row_choice_default(row) && (defaulted ||
		(!settings_row_preset(row) && row->kind != _kind_hdr && row->kind != _kind_vsync &&
		!preset_sets(row->key))))
	{
		settings_row_reset(row);
		return 2;
	}
	return settings_row_choose(row, index) ? 1 : 0;
}

int settings_row_arrows(const struct settings_row *row)
{
	/* (STEAM ACCOUNT and WORKSHOP FOLDER open something: no values to step through) */
	return row->kind != _kind_steam_link && row->kind != _kind_folder;
}

static void (*folder_action)(void);

void settings_rows_set_folder_action(void (*action)(void))
{
	folder_action = action;
}

const char *settings_row_key(const struct settings_row *row)
{
	return row->key;
}

int settings_row_restart(const struct settings_row *row)
{
	if (row->kind == _kind_hdr)
	{
		hdr_started();
		return hdr_display_now() != hdr_display_started;
	}
	return row->restart == 1;
}

int settings_row_restart_in_game(const struct settings_row *row)
{
	if (row->kind == _kind_hdr)
		return settings_row_restart(row);
	return row->restart != 0;
}

void settings_row_value(const struct settings_row *row, char *text, int size)
{
	static struct values values;
	char value[VALUE_SIZE];
	int index;

	if (row->kind == _kind_preset)
	{
		shown(preset_now(row->key), text, size);
		return;
	}
	if (row->kind == _kind_steam_link)
	{
		char persona[64];

		char error[24];
		int link = steam_link_poll(NULL, 0, error, sizeof(error));

		/* (a word for where it stands, never an error's: the sign-in window
		says what went wrong) */
		if (link == STEAM_LINK_STARTING || link == STEAM_LINK_WAITING || link == STEAM_LINK_SCANNED)
			snprintf(text, (size_t)size, "LINKING");
		else if (!steam_link_linked(persona, sizeof(persona)))
			snprintf(text, (size_t)size, "NOT LINKED");
		else if (persona[0])
			snprintf(text, (size_t)size, "LINKED (%s)", persona);
		else
			snprintf(text, (size_t)size, "LINKED");
		return;
	}
	if (row->kind == _kind_folder)
	{
		const char *folder = config_string(row->key);

		snprintf(text, (size_t)size, "%s", folder && folder[0] ? folder : "DATA FOLDER");
		return;
	}
	/* (bgfx draws, a ray tracing row, or clips without an encoder:
	UNAVAILABLE, settings_row_note says why; the setting keeps its value.
	One a title holds shows the value it has: below) */
	if (settings_row_unavailable(row) && !forced(row))
	{
		snprintf(text, (size_t)size, "%s", stencil_unsupported(row->key) ? "NOT SUPPORTED" : "UNAVAILABLE");
		return;
	}
	row_current(row, value, sizeof(value));
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (the values config.toml alone has: shown as the row's own) */
	if (!strcmp(row->key, "display.ray_tracing") && same(value, "gi"))
		snprintf(value, sizeof(value), "ao");
#endif
	/* (empty: what the setting does without a value) */
	if (!value[0] && !strcmp(row->key, "display.mode"))
		snprintf(value, sizeof(value), "%s", config_display_mode());
	if (!value[0] && !strcmp(row->key, "display.window_size"))
		config_window_size(value, sizeof(value));
	values_of(row, &values);
	for (index = 0; index < values.count; index++)
	{
		if (same(values.value[index], value) || same_number(values.value[index], value))
		{
			snprintf(text, (size_t)size, "%s", values.name[index]);
			return;
		}
	}
	/* (display.menus' retired "gearbox" and "pc" are the Xbox's) */
	if (!strcmp(row->key, "display.menus") && (same(value, "gearbox") || same(value, "pc")))
	{
		snprintf(text, (size_t)size, "XBOX");
		return;
	}
	/* (3D AUDIO's HRTF without the reverb, not one of the row's) */
	if (!strcmp(row->key, "audio.spatial") && same(value, "hrtf"))
	{
		snprintf(text, (size_t)size, "HEADPHONES ONLY");
		return;
	}
	/* (an output or a microphone not plugged in now: the system's plays,
	as the old Audio Setup showed it; the name stays in config.toml for
	when it is back) */
	if ((row->kind == _kind_audio_devices || row->kind == _kind_audio_inputs) && values.count)
	{
		snprintf(text, (size_t)size, "%s", values.name[0]);
		return;
	}
	shown(value, text, size);
}

const char *settings_row_note(const struct settings_row *row)
{
	static char note[128];

	if (clips_unavailable(row->key))
		return "CLIPS: NOT AVAILABLE";
	if (stencil_unsupported(row->key))
	{
		snprintf(note, sizeof(note), "%s: %s", settings_row_label(row), stencil_unsupported(row->key));
		return note;
	}
	/* (a title holds it: ANTI-ALIASING: OFF IN SPV3 ON THIS RENDERER) */
	if (forced(row))
	{
		const char *why = config_override_note(row->key);

		if (why && why[0])
			snprintf(note, sizeof(note), "%s: %s", settings_row_label(row), why);
		else
			snprintf(note, sizeof(note), "%s: SET FOR THIS GAME", settings_row_label(row));
		return note;
	}
#ifdef HALO_PORT_MODERN_LIGHTING
	return halo_ml_setting_note(row->key);
#else
	return NULL;
#endif
}

void settings_row_change(const struct settings_row *row, int step)
{
	static struct values values;
	char value[VALUE_SIZE];
	int index, found = -1;

	if (row->kind == _kind_steam_link)
	{
		if (steam_link_action)
			steam_link_action();
		return;
	}
	if (row->kind == _kind_folder)
	{
		if (folder_action)
			folder_action();
		return;
	}
	if (row->kind == _kind_preset)
	{
		preset_step(row, step);
		return;
	}
	/* (UNAVAILABLE: nothing to change, settings_row_note says why) */
	if (settings_row_unavailable(row))
		return;
	values_of(row, &values);
	if (!values.count)
		return;
	row_current(row, value, sizeof(value));
	if (!strcmp(row->key, "display.menus") && (same(value, "gearbox") || same(value, "pc")))
		snprintf(value, sizeof(value), "xbox");
	/* (empty: a step from what the window takes, as the row shows it) */
	if (!value[0] && !strcmp(row->key, "display.mode"))
		snprintf(value, sizeof(value), "%s", config_display_mode());
	if (!value[0] && !strcmp(row->key, "display.window_size"))
		config_window_size(value, sizeof(value));
#ifdef HALO_PORT_MODERN_LIGHTING
	if (!strcmp(row->key, "display.ray_tracing") && same(value, "gi"))
		snprintf(value, sizeof(value), "ao");
#endif
	for (index = 0; index < values.count; index++)
	{
		if (same(values.value[index], value) || same_number(values.value[index], value))
			found = index;
	}
	if (found < 0)
		found = step > 0 ? -1 : 0;
	index = ((found + step) % values.count + values.count) % values.count;
	row_write(row, values.value[index]);
#ifdef HALO_LAUNCHER
	if (row->window)
		platform_display_apply();
#endif
}

void settings_row_reset(const struct settings_row *row)
{
	if (row->kind == _kind_steam_link || forced(row))
		return;
#ifdef HALO_CONSOLE_HANDHELD_BUTTONS
	handheld_row_reset(row->key);
#endif
	if (row->kind == _kind_preset)
	{
		/* (the preset back to its default, and each setting it sets back
		to following it) */
		const char *names[MAXIMUM_VALUES];
		int count = 0, index;

		if (strcmp(row->key, "display.lighting"))
		{
			while (count < MAXIMUM_VALUES && (names[count] = config_preset_setting(count)) != NULL)
				count++;
		}
		else
		{
			while (count < MAXIMUM_VALUES && (names[count] = config_lighting_knob(count)) != NULL)
				count++;
		}
		config_reset(row->key);
		for (index = 0; index < count; index++)
		{
			if (*names[index])
				config_reset(names[index]);
		}
	}
	else if (row->kind == _kind_hdr)
	{
		/* (HDR back to off: both settings back to following their defaults) */
		hdr_started();
		config_reset("display.hdr");
		config_reset("display.hdr_output");
	}
	else if (row->kind == _kind_vsync)
	{
		/* (V-Sync back to on: both settings back to following their defaults) */
		config_reset("display.vsync");
		if (config_setting_kind("tuning.present_mode") >= 0)
			config_reset("tuning.present_mode");
	}
	else if (!strcmp(row->key, "display.max_fps"))
		config_frame_rate_reset();
	else if (!strcmp(row->key, "network.map_downloads"))
		config_map_downloads_reset();
	else if (!strcmp(row->key, "audio.spatial"))
		config_audio_spatial_reset();
	else
		config_reset(row->key);
#ifdef HALO_LAUNCHER
	if (row->window)
		platform_display_apply();
#endif
}

/* ---------- the Chupathingy menus' settings pages (menu_screens.c): a
row's help line, and its values chosen one by one, written when the page
is accepted, as the pages of widgets had them (tools/port_settings.py) */

/* each row's help line, by its key (the pages' words) */
static const struct
{
	const char *key;
	const char *help;
} settings_helps[] =
{
	{ "display.mode",
	  "Fullscreen, borderless or a window. F11 switches." },
	{ "display.resolution",
	  "The resolution for fullscreen and borderless." },
	{ "display.window_size",
	  "The size of the window." },
	{ "display.resolution_limit",
	  "Higher is sharper, but uses more battery." },
	/* (ADAPTIVE where the build has tuning.present_mode: not the Mac's) */
#if defined(__APPLE__) && !defined(HALO_IOS)
	{ "display.vsync",
	  "Sync frames to the display." },
#else
	{ "display.vsync",
	  "Sync frames to the display. Adaptive shows a late frame at once." },
#endif
	{ "display.vrr",
	  "For G-SYNC or FreeSync displays. Auto follows the system." },
	{ "display.max_fps",
	  "30 is the Xbox's. The others are smoothed." },
	{ "display.anti_aliasing",
	  "Smooth jagged edges." },
	{ "display.preset",
	  "Xbox looks like the original game. Performance draws less for a higher frame rate." },
	{ "display.lighting",
	  "Xbox looks like the original." },
	{ "display.look",
	  "Xbox draws the game as the original did. A setting you changed keeps your value." },
	{ "display.field_of_view",
	  "Adjust the field of view." },
	{ "display.vehicle_field_of_view",
	  "The field of view in vehicles. Same keeps it as before." },
	{ "display.viewmodel_field_of_view",
	  "How wide your weapon is drawn. Same follows the view." },
	{ "display.reticle_scales_with_fov",
	  "Size the reticle to the field of view." },
	{ "display.reticle_scale",
	  "The reticle's size. 100% is the Xbox's." },
	{ "display.first_person_weapon",
	  "Draw your weapon and arms. Off hides them." },
	{ "display.first_person_legs",
	  "See your own legs when you look down. Maps with their own (SPV3) keep theirs." },
	{ "display.resolution_scaling",
	  "Native draws at full resolution. Original draws at 640x480 and scales it up." },
	{ "display.shadow_resolution",
	  "The detail of object shadows." },
	{ "display.shadow_filtering",
	  "Soften the edges of object shadows. Off draws them sharp." },
	{ "display.per_pixel_lighting",
	  "Light models per pixel instead of per vertex." },
	{ "display.light_effects",
	  "Light from shots and glowing things. Auto turns it off when slow." },
	{ "display.camo_weapon_fix",
	  "Walls never cut your camouflaged weapon." },
	{ "display.doors_block_light",
	  "A closed door stops light from the other side. Off lets it through, as on the Xbox." },
	{ "display.plasma_sparks",
	  "Sparks off a live plasma grenade." },
	{ "display.shield_look",
	  "Enhanced adds arcs to broken shields and a flare as they recharge. Classic looks like the Xbox." },
	{ "display.full_model_detail",
	  "Always draw models at their highest detail." },
	{ "display.anisotropic_filtering",
	  "Sharper textures seen at an angle." },
	{ "display.far_clip_distance",
	  "How far the world is drawn." },
	{ "display.ragdolls",
	  "Dead bodies fall limp and come to rest." },
	{ "display.menus",
	  "The menus' look. Takes effect on restart." },
	{ "display.title_font",
	  "Classic looks like Halo's titles. Cyborg matches the text. Halo uses your own Halo files." },
	{ "display.high_res_text",
	  "Draw text and titles in high resolution." },
	{ "display.high_res_hud",
	  "Draw the HUD in high resolution." },
	{ "display.hud_safe_zone",
	  "Keep the HUD in from the edges, as on the Xbox. Single Screen skips it in split screen." },
	{ "display.mcc_hud_safe_zone",
	  "Keep MCC maps' HUDs inside the safe zones too." },
	{ "display.console_style",
	  "Drop-down slides down from the top. Classic is the Xbox's." },
	{ "input.button_style",
	  "The buttons in prompts. Auto follows the controller you use." },
	{ "input.button_look",
	  "The buttons in menus and the Guide." },
	{ "input.hud_buttons",
	  "The buttons in a game's prompts. Classic is the map's own, HD the flat ones." },
	{ "display.player_names",
	  "Names above players, where the host allows them." },
	{ "display.player_name_scale",
	  "Adjust the size of player names." },
	{ "display.scoreboard_team_layout",
	  "Show team games by team, or all players by score." },
	{ "display.scoreboard_background",
	  "Draw a panel behind the scoreboard." },
	{ "display.coop_scoreboard_stats",
	  "Show kills and deaths on the co-op scoreboard." },
	{ "display.scoreboard_icons",
	  "Platform logos and the Delta mark beside names. Off shows just names and scores." },
	{ "display.powerup_timers",
	  "Show the time left on your powerups." },
	{ "display.match_timer",
	  "Show the time left, or the time played, in multiplayer." },
	{ "display.follow_camera",
	  "While dead, follow a player's view, if the host allows it." },
	{ "display.death_camera",
	  "Body keeps the death camera on your body." },
	{ "display.auto_scoreboard",
	  "Show the scoreboard without holding its button." },
	{ "display.kill_feed",
	  "Show who killed whom, as on Halo PC. Not on Xbox maps." },
	{ "display.simple_colors",
	  "Without teams, everyone else is red." },
	{ "display.hdr",
	  "For HDR screens. Takes effect on restart." },
	{ "display.hdr_tone_mapping",
	  "Neutral only rolls off the brightest parts. ACES is filmic, Reinhard softer." },
	{ "display.hdr_exposure",
	  "The view's brightness before tone mapping." },
	{ "display.hdr_paper_white",
	  "How bright white is on an HDR display, in nits. Auto is the display's own." },
	{ "display.hdr_peak",
	  "The brightest highlight on an HDR display, in nits. Auto asks the display." },
	{ "display.hdr_ui_nits",
	  "The HUD's and menus' white on an HDR display, in nits." },
	{ "display.glow",
	  "A soft glow around lights and bright things." },
	{ "display.glow_intensity",
	  "How strong the glow is." },
	{ "halo2.shadows",
	  "Halo 2: hard shadows cast from the models' own shapes." },
	{ "display.ray_tracing",
	  "Ray-traced sun shadows of characters and vehicles, and AO." },
	{ "display.ray_tracing_quality",
	  "Lower is faster and softer. Auto is Medium on laptops and handhelds, else High." },
	{ "audio.volume",
	  "Adjust the overall volume." },
	{ "audio.music_volume",
	  "Adjust the music volume." },
	{ "audio.effects_volume",
	  "Adjust the effects and speech volume." },
	{ "audio.device",
	  "Choose the audio output device." },
	{ "audio.voice_input_device",
	  "The microphone voice chat listens to." },
	{ "audio.channels",
	  "Stereo or surround. Takes effect on restart." },
	{ "audio.spatial",
	  "Headphones is the Xbox's 3D sound and echo. Reverb alone suits speakers." },
	{ "audio.doppler",
	  "Pitch shift of moving sounds, as on the Xbox." },
	{ "audio.hit_sounds",
	  "A tone when your shot hits another player." },
	{ "game.mods",
	  "Sound tags from the mods folder replace a map's. Local games only." },
	{ "network.online",
	  "Host and join games over the internet." },
	{ "network.allow_upnp",
	  "Ask the router to forward the game's port." },
	{ "network.service",
	  "Friends, the game list and matchmaking. Halo always uses Delta." },
	{ "network.map_downloads",
	  "Download missing maps, for games and playlists." },
	{ "network.map_downloads_from_host",
	  "Maps sent by the host. Not checked." },
	{ "network.join_from_clipboard",
	  "Join a game from an invite link on the clipboard." },
	{ "network.copy_to_clipboard",
	  "Copy your game's invite link when you host." },
	{ "display.join_screen",
	  "Show the loading screen while joining a game." },
	{ "update.auto",
	  "Check for a new version at startup." },
	{ "update.channel",
#ifdef HALO_CONSOLE_PORT_UPDATER
	  "Beta and Nightly get new versions first and may have bugs. Going back waits for the next newer version." },
#else
	  "Testing gets new features first and may have bugs. Going back waits for the next release." },
#endif
	{ "chat.enabled",
	  "Text chat with other players." },
	{ "chat.show",
	  "Choose whose chat lines show." },
	{ "chat.filter",
	  "Mask, hide or show blocked words." },
	{ "chat.streamer_mode",
	  "Show players in chat by team, not by name." },
	{ "network.report_hosted_games",
	  "Send stats of games you host to the game list." },
	{ "network.report_events",
	  "Record games you host for Delta match pages." },
	{ "network.report_joined_games",
	  "Add games you join to your game list profile." },
	{ "crash_reports.upload",
	  "Send crash reports to the developers." },
	{ "discord.presence",
	  "Choose what your Discord status shows." },
	{ "discord.show_server_name",
	  "Show the game's name on Discord." },
	{ "discord.show_join",
	  "Let Discord friends join your public game." },
	{ "mpbots.count",
	  "Computer players who join your split screen and system link games." },
	{ "mpbots.public",
	  "Bots in the public internet games you host too." },
	{ "mpbots.skill",
	  "How well the bots play, as the campaign's difficulty." },
	{ "mpbots.teams",
	  "Even spreads them, Against puts them all on the other team." },
	{ "mpbots.vehicles",
	  "Let the bots drive and ride vehicles and man turrets." },
	{ "mpbots.routes",
	  "Direct takes the shortest way. Lanes flanks down the sides." },
	/* (the setup screen's tabs' own, which the Guide's ALL shows too) */
	{ "audio.buffer_frames",
	  "Raise it if the sound cuts out. Lower it for less delay." },
	{ "audio.resampling",
	  "How sounds are brought to 48 kHz. Xbox is the Xbox's." },
	{ "network.protocol",
	  "Auto uses Delta where it can, and Legacy otherwise." },
	{ "network.list_hosted_games",
	  "List your public games without a password on the game list." },
	{ "network.direct_ip_host",
	  "Games you host answer searches from internet addresses." },
};

const char *settings_row_help(const struct settings_row *row)
{
	int index;

	for (index = 0; index < (int)(sizeof(settings_helps) / sizeof(settings_helps[0])); index++)
	{
		if (!strcmp(settings_helps[index].key, row->key))
			return settings_helps[index].help;
	}
	return NULL;
}

/* a preset's choices (PRESET's: Xbox, Chupathingy, Performance), then
CUSTOM, which keeps the settings as they are */
static int preset_choice_count(const struct settings_row *row)
{
	int count = 0;

	while (row->choices && row->choices[count])
		count++;
	return count;
}

int settings_row_choice_count(const struct settings_row *row)
{
	static struct values values;

	if (row->kind == _kind_preset)
		return row->choices ? preset_choice_count(row) + 1 : 0;
	/* (Steam's link and a folder open something: no list) */
	if (row->kind == _kind_steam_link || row->kind == _kind_folder)
		return 0;
	values_of(row, &values);
	return values.count;
}

void settings_row_choice(const struct settings_row *row, int index, char *value, int value_size, char *name,
	int name_size)
{
	static struct values values;

	if (row->kind == _kind_preset)
	{
		const char *word = index >= 0 && index < preset_choice_count(row) ? row->choices[index] :
			index == preset_choice_count(row) ? "custom" : "";

		if (value)
			snprintf(value, (size_t)value_size, "%s", word);
		if (name)
			shown(word, name, name_size);
		return;
	}
	values_of(row, &values);
	if (index < 0 || index >= values.count)
	{
		if (value_size > 0)
			value[0] = '\0';
		if (name_size > 0)
			name[0] = '\0';
		return;
	}
	if (value)
		snprintf(value, (size_t)value_size, "%s", values.value[index]);
	if (name)
		snprintf(name, (size_t)name_size, "%s", values.name[index]);
}

/* the index of text among the row's values (as settings_row_value finds
it), or -1 */
static int choice_of(const struct settings_row *row, const char *stored)
{
	static struct values values;
	char value[VALUE_SIZE];
	int index;

	snprintf(value, sizeof(value), "%s", stored);
	if (row->kind == _kind_preset)
	{
		for (index = 0; index < preset_choice_count(row); index++)
		{
			if (same(row->choices[index], value))
				return index;
		}
		return same(value, "custom") ? preset_choice_count(row) : -1;
	}
	if (!strcmp(row->key, "display.menus") && (same(value, "gearbox") || same(value, "pc")))
		snprintf(value, sizeof(value), "xbox");
#ifdef HALO_PORT_MODERN_LIGHTING
	if (!strcmp(row->key, "display.ray_tracing") && same(value, "gi"))
		snprintf(value, sizeof(value), "ao");
	if (!strcmp(row->key, "display.glow") && same(value, "shafts"))
		snprintf(value, sizeof(value), "on");
#endif
	if (!value[0] && !strcmp(row->key, "display.mode"))
		snprintf(value, sizeof(value), "%s", config_display_mode());
	if (!value[0] && !strcmp(row->key, "display.window_size"))
		config_window_size(value, sizeof(value));
	values_of(row, &values);
	for (index = 0; index < values.count; index++)
	{
		if (same(values.value[index], value) || same_number(values.value[index], value))
			return index;
	}
	/* (an output or a microphone not plugged in now: SYSTEM DEFAULT, what
	plays, chosen; left as it is, the name is kept) */
	if ((row->kind == _kind_audio_devices || row->kind == _kind_audio_inputs) && values.count)
		return 0;
	return -1;
}

int settings_row_choice_now(const struct settings_row *row)
{
	char value[VALUE_SIZE];

	/* (a preset: the one its row shows, CUSTOM once a setting it sets is
	the player's own) */
	if (row->kind == _kind_preset)
	{
		char name[VALUE_SIZE];
		int index;

		settings_row_value(row, value, sizeof(value));
		for (index = 0; index <= preset_choice_count(row); index++)
		{
			settings_row_choice(row, index, NULL, 0, name, sizeof(name));
			if (same(name, value))
				return index;
		}
		return -1;
	}
	row_current(row, value, sizeof(value));
	return choice_of(row, value);
}

int settings_row_choice_default(const struct settings_row *row)
{
	char value[VALUE_SIZE];

	/* (HDR's: its two settings' defaults, as config_hdr_shown reads them) */
	if (row->kind == _kind_hdr)
	{
		char output[VALUE_SIZE];

		if (!config_default("display.hdr", value, sizeof(value)) ||
			!config_default("display.hdr_output", output, sizeof(output)))
		{
			return -1;
		}
		return !same(value, "true") ? 0 : same(output, "true") ? 2 : 1;
	}
	/* (V-SYNC's: its two settings' defaults, as config_vsync_shown reads them) */
	if (row->kind == _kind_vsync)
	{
		char present[VALUE_SIZE];

		if (!config_default("display.vsync", value, sizeof(value)))
			return -1;
		if (!same(value, "true"))
			return 0;
		return config_setting_kind("tuning.present_mode") >= 0 &&
			config_default("tuning.present_mode", present, sizeof(present)) && same(present, "adaptive") ? 2 : 1;
	}
	if (!config_default(row->key, value, sizeof(value)))
		return -1;
	/* (DISPLAY MODE's and WINDOW SIZE's default, empty: what an older file's
	display.fullscreen or display.window_scale gives, never the setting's own
	value, as the setup screen's reset and the old pages have it) */
	if (!value[0] && !strcmp(row->key, "display.mode"))
		snprintf(value, sizeof(value), "%s", config_boolean("display.fullscreen") ? "borderless" : "windowed");
	if (!value[0] && !strcmp(row->key, "display.window_size"))
	{
		long scale = config_integer("display.window_scale");

		scale = scale < 1 ? 1 : scale;
		snprintf(value, sizeof(value), "%ldx%ld", 640 * scale, 480 * scale);
	}
	return choice_of(row, value);
}

int settings_row_choose(const struct settings_row *row, int index)
{
	char value[VALUE_SIZE];

	if (index < 0 || index >= settings_row_choice_count(row) || forced(row))
		return 0;
	/* (a preset picked is written and sets its settings again, even where
	the row shows it already: after PRESET, LIGHTING's level, which then
	comes before the preset's, as on the pages of widgets. CUSTOM keeps
	them) */
	if (row->kind == _kind_preset)
		return index < preset_choice_count(row) && preset_choose(row->key, row->choices[index]);
	if (index == settings_row_choice_now(row))
		return 0;
	settings_row_choice(row, index, value, sizeof(value), NULL, 0);
	return row_write(row, value);
}

const struct settings_row *settings_row_for_key_any_mode(const char *key)
{
	int row;

	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if (strcmp(settings_rows[row].key, key))
			continue;
		shown_rows_check();
		if (shown_rows.shown[row] || ((settings_rows[row].kind == _kind_window_sizes ||
			settings_rows[row].kind == _kind_resolutions || settings_key_hdr_level(key)) &&
			config_setting_kind(key) >= 0))
		{
			return &settings_rows[row];
		}
	}
	return NULL;
}

/* ---------- the setup screen's ALL (launcher.c): every setting of
port_config.c's table that no other place of the setup screen shows, in
the table's order, by section. A setting a page of the menus has a row of
(settings_rows[] with no group: FRAME RATE, FIELD OF VIEW, CHAT) shows as
that row, and changes as it does there; any other shows as the table has it
(a switch, the words config.toml takes, a number), with its label and help
and values from all_settings below. The settings left out are said here,
each with why (all_left_out, and all_reason's rules), so that a setting of
the table is in one place of the setup screen, or named as kept out:
tools/test_port_config.py's test_rows_all checks it, build by build */

#if defined(HALO_LAUNCHER) || defined(SETTINGS_ROWS_TEST) || defined(SETTINGS_ALL_IN_GUIDE)

static const struct
{
	const char *key;
	const char *label;
	const char *help;
	/* the values a step goes through: "a|b|c", where a number's may be a
	range "first:last:step"; NULL for a switch, or for the words
	config.toml takes (config_setting_word) */
	const char *values;
	/* the names some values show as ("0=OFF|opence=LEGACY"); the others in
	capitals, a number with unit after it ("%": a fraction shown as a percent) */
	const char *names;
	const char *unit;
} all_settings[] =
{
	/* ---- display */
	{ "display.refresh_rate", "REFRESH RATE", "Fullscreen's refresh rate.",
	  "0|60|75|100|120|144|165|240", "0=DISPLAY'S", " HZ" },
	{ "display.stats_log", "FPS LOG", "A line a second in the log, for bug reports.", NULL, NULL, NULL },
	{ "display.high_res_text_fields", "SHARP LETTERS", "High-res text stays sharp at any size.", NULL, NULL, NULL },
	{ "display.console_height", "CONSOLE HEIGHT", "How much of the screen the drop-down console covers.",
	  "0.25|0.35|0.45|0.55|0.65|0.75|0.9", "0.25=25%|0.35=35%|0.45=45%|0.55=55%|0.65=65%|0.75=75%|0.9=90%", NULL },
	{ "display.skip_intro", "SKIP INTRO", "Go straight to the main menu.", NULL, NULL, NULL },
	{ "display.lod_by_distance", "DETAIL BY DISTANCE", "Detail stays put as you turn. Off: the Xbox's.", NULL, NULL,
	  NULL },
	{ "display.match_timer_position", "TIMER POSITION", "Where the match timer sits.", NULL,
	  "bottom_right=BOTTOM RIGHT", NULL },
	{ "display.medals", "MEDALS ON HUD", "Show medals on the HUD as you earn them.", NULL, NULL, NULL },
	{ "display.follow_camera_after", "FOLLOW AFTER", "With Long Waits: a wait longer than this follows.",
	  "1:15:1|20|30", NULL, " S" },
	{ "display.scoreboard_platforms", "PLATFORM LOGOS", "Auto shows them with the Chupathingy menus.", NULL, NULL,
	  NULL },
	{ "display.show_quit_players", "QUIT PLAYERS", "Keep players who quit on the scoreboard.", NULL, NULL, NULL },
	{ "display.loading_screen", "LOADING SCREEN", "Hold the loading screen up, as the Xbox's disc did.", NULL, NULL,
	  NULL },
	{ "display.loading_screen_campaign_seconds", "CAMPAIGN WAIT", "The shortest loading screen for a campaign level.",
	  "0:10:1|15|20|30", "0=NONE", " S" },
	{ "display.loading_screen_multiplayer_seconds", "MULTIPLAYER WAIT", "The shortest loading screen for other games.",
	  "0:5:0.5", "0=NONE", " S" },
	{ "display.prepare_shaders", "PREPARE SHADERS", "Make a map's shaders while it loads, not during play.", NULL,
	  NULL, NULL },
	{ "display.lobby", "GAME LOBBY", "The Chupathingy lobby. Off shows the Xbox's System Link screen.", NULL, NULL,
	  NULL },
	{ "display.xbox_loading_picture", "LOADING PICTURE", "Show the Xbox's own loading picture when you have it.", NULL,
	  NULL, NULL },
	{ "display.pause_change_teams", "PAUSE TEAMS", "CHANGE TEAMS in a team game's pause menu.", NULL, NULL, NULL },
	{ "display.pause_controls", "PAUSE CONTROLS", "CONTROLS in the pause menu.", NULL, NULL, NULL },
	{ "display.delta_profile", "DELTA PROFILE", "Delta Profile in the menus and Online Games.", NULL, NULL, NULL },
	{ "display.online_games_view", "GAMES LIST", "The list Online Games opens on.", NULL, "opence=LEGACY", NULL },
	{ "display.opence_empty_servers", "EMPTY SERVERS", "Empty Legacy servers in one row, or each listed.", NULL, NULL,
	  NULL },
	{ "display.profile_names", "SHOW PROFILE NAMES", "Show players by their Delta names.", NULL, NULL, NULL },
	{ "display.verified_mark", "DELTA MARK", "A Delta mark beside verified names on the scoreboard.", NULL, NULL,
	  NULL },
	{ "display.server_messages", "SERVER MESSAGES", "A Delta server's warnings and notices.", NULL, NULL, NULL },
	{ "display.version_watermark", "SHOW VERSION", "The version in the corner while you play.", NULL, NULL, NULL },
	{ "display.direct_camera", "INSTANT AIM", "The view turns in the same frame you move.", NULL, NULL, NULL },
	{ "display.custom_edition_far_clip", "CE FAR CLIP", "Draw Custom Edition maps to 2250, as Chimera does.", NULL,
	  NULL, NULL },
	/* (halo_port_capacity.h's HALO_PORT_MAXIMUM_PARTICLES: a build with
	the console's tables, configure.py --console-limits, or the original
	Xbox's, holds 1024 at most) */
#if defined(HALO_CONSOLE_LIMITS) || defined(HALO_XBOX_CONSOLE)
	{ "display.particle_limit", "PARTICLES", "The most particles at once. The Xbox's was 1024.", "512|1024",
	  NULL, NULL },
#else
	{ "display.particle_limit", "PARTICLES", "The most particles at once. The Xbox's was 1024.",
	  "512|1024|2048|4096", NULL, NULL },
#endif
	{ "display.particle_ticks", "30 HZ PARTICLES", "Move loose particles 30 times a second, as the Xbox did.", NULL,
	  NULL, NULL },
	{ "display.dynamic_light_limit", "DYNAMIC LIGHTS", "The most lights from shots and explosions at once.",
	  "0|2|4|8|16|32", "0=NO LIMIT", NULL },
	{ "display.specular_light_limit", "SHINE LIGHTS", "Of those, the most that shine on metal.", "0|1|2|4|8",
	  "0=NO LIMIT", NULL },
	{ "display.crt_filter", "CRT FILTER", "Scanlines and a curved screen.", NULL, NULL, NULL },
	{ "display.dithering", "DITHERING", "Hides the steps in skies, fog and glows in a fine grain.", NULL, NULL,
	  NULL },
	{ "display.vulkan_blocklist", "VULKAN BLOCKLIST", "Skip drivers known to be broken. Takes effect on restart.",
	  NULL, NULL, NULL },
	{ "display.gl_buffer_ring", "BUFFER RING", "Try it if the game stutters. Takes effect on restart.",
	  NULL, NULL, NULL },
	{ "display.mcc_texture_prepare_mb", "MCC PRELOAD", "Send an MCC map's big textures while it loads.",
	  "0|64|128|256|512", "0=OFF", " MB" },
	/* (Android's: the picture's width at 480 lines, d3d8_gl.c, and where
	OpenGL ES unpacks textures) */
	{ "display.screen_width", "ASPECT RATIO", "The picture's shape. Display fills the screen. Takes effect on restart.",
	  "0|640|720|854", "0=DISPLAY|640=4:3|720=3:2|854=16:9", NULL },
	{ "display.texture_decode", "TEXTURE DECODE", "CPU uses more memory. Auto picks for the GPU.", NULL, NULL,
	  NULL },
	{ "display.voice_speakers", "SHOW TALKERS", "Who is talking, at the top right.", NULL, NULL, NULL },

	/* ---- tuning */
	{ "tuning.particle_thinning", "PARTICLE THINNING", "Draw one in this many loose particles.", "1|2|3|4", "1=OFF",
	  NULL },
	{ "tuning.effects", "EFFECTS", "Reduced leaves out shine, mirrors and grass.", NULL, NULL, NULL },
	{ "tuning.shadow_pixels", "SHADOW CUTOFF", "Smaller objects cast no shadow. The Xbox's is 30.",
	  "30|60|90|120|200|400", NULL, " PX" },
	{ "tuning.object_cull_pixels", "OBJECT CUTOFF", "Leave out objects smaller than this.", "0|2|4|8|16", "0=OFF",
	  " PX" },

	/* ---- audio */
	{ "audio.enabled", "SOUND", "Play sound.", NULL, NULL, NULL },
	{ "audio.voice_chat", "VOICE CHAT", "Hold to talk, or always on.", "off|push_to_talk|open_mic", NULL,
	  NULL },
	{ "audio.voice_channel", "VOICE CHANNEL", "The channel you talk on.",
	  "party|team|proximity|everyone", "proximity=NEARBY", NULL },
	{ "audio.voice_volume", "VOICE VOLUME", "Other players' voices.", "0:2:0.1", "0=OFF", NULL },
	{ "audio.voice_volume_party", "PARTY VOLUME", "The party channel.", "0:2:0.1", "0=OFF", NULL },
	{ "audio.voice_volume_team", "TEAM VOLUME", "The team channel.", "0:2:0.1", "0=OFF", NULL },
	{ "audio.voice_volume_proximity", "NEARBY VOLUME", "Players near you.", "0:2:0.1", "0=OFF", NULL },
	{ "audio.voice_volume_everyone", "EVERYONE VOLUME", "Everyone in the game.", "0:2:0.1", "0=OFF", NULL },
	{ "audio.voice_open_mic_level", "MIC LEVEL", "How loud you must be for open mic to send.",
	  "0.002|0.005|0.01|0.02|0.05|0.1|0.2", NULL, NULL },
	{ "audio.voice_positional", "3D VOICES", "Hear nearby players from where they are.", NULL, NULL, NULL },

	/* ---- input */
	{ "input.mouse_sensitivity", "MOUSE SENSITIVITY", "How fast the view turns with the mouse.", "0.1:4:0.05", NULL,
	  NULL },
	{ "input.mouse_vertical_sensitivity", "VERTICAL SENSITIVITY", "Up and down with the mouse.", "0|0.1:4:0.05",
	  "0=SAME", NULL },
	{ "input.invert_mouse", "INVERT MOUSE", "Moving the mouse forward looks down.", NULL, NULL, NULL },
	{ "input.controller_vibration", "CONTROLLER VIBRATION", "Let the game shake the controller.", NULL, NULL, NULL },
	{ "input.mouse_aim_assist", "MOUSE AIM ASSIST", "Controller aim assist with the mouse.", NULL, NULL, NULL },
	{ "input.mouse_zoom_sensitivity", "MOUSE ZOOM SPEED", "How fast the mouse turns while zoomed in.", "0.25:2:0.05",
	  NULL, "%" },
	{ "input.stick_zoom_sensitivity", "STICK ZOOM SPEED", "How fast the stick turns while zoomed in.", "0.25:2:0.05",
	  NULL, "%" },
	{ "input.keyboard_prompts", "KEYBOARD PROMPTS", "Show keys in prompts while you use the keyboard.", NULL, NULL,
	  NULL },
	{ "input.touch_controls", "TOUCH CONTROLS", "On, off, or auto: hidden while a controller is used.",
	  "on|off|auto", NULL, NULL },
	{ "input.raw_hid", "DIRECT USB CONTROLLERS", "Read USB controllers directly.",
	  NULL, NULL, NULL },
	{ "input.gyro_aim", "GYRO AIM", "Turn the view with the gyroscope.", "false|true|zoom",
	  "false=OFF|true=ON|zoom=ONLY ON ZOOM", NULL },
	{ "input.gyro_sensitivity_horizontal", "GYRO HORIZONTAL", "How far the view turns left and right.",
	  "0.25|0.5|0.75|1|1.25|1.5|2|2.5|3|4|5|6|7|8|9|10", NULL, NULL },
	{ "input.gyro_sensitivity_vertical", "GYRO VERTICAL", "How far the view turns up and down.",
	  "0.25|0.5|0.75|1|1.25|1.5|2|2.5|3|4|5|6|7|8|9|10", NULL, NULL },
	{ "input.gyro_invert_horizontal", "GYRO INVERT HORIZONTAL", "Turning it right looks left.", NULL, NULL, NULL },
	{ "input.gyro_invert_vertical", "GYRO INVERT VERTICAL", "Tilting it up looks down.", NULL, NULL, NULL },
	{ "input.gyro_horizontal_axis", "GYRO AXIS", "Turn the controller, or tilt it like a wheel.", "yaw|roll", NULL,
	  NULL },
	{ "input.gyro_deadzone", "GYRO DEADZONE", "Ignore motion slower than this, in degrees a second.",
	  "0|0.25|0.5|0.75|1|1.5|2|3|5|10", "0=OFF", NULL },

	/* ---- controls */
	{ "controls.capture_buttons", "CAPTURE BUTTONS", "Screenshots and clips with a controller's Share.", NULL, NULL,
	  NULL },

	/* ---- delta */
	{ "delta.hold_back", "HOLD BACK", "Hold Back in the menus to open the Guide.", NULL, NULL, NULL },
	{ "delta.pause_menu", "PAUSE GUIDE", "The Guide in a network game's pause menu.", NULL, NULL, NULL },
	{ "delta.bring_party", "BRING PARTY", "Your party follows you into games.", NULL, NULL, NULL },
	{ "delta.follow_leader", "FOLLOW LEADER", "When your party's leader goes to a game.", "ask|always|never", NULL,
	  NULL },

	/* ---- game */
	{ "game.start_with_one_player", "START ALONE", "A game you host starts with only you.", NULL, NULL, NULL },
	{ "game.unlock_all_levels", "UNLOCK LEVELS", "New profiles start with every level.", NULL, NULL, NULL },
	{ "game.weapon_tracking_fix", "WEAPON TRACKING FIX", "A new weapon starts with nothing tracked.", NULL, NULL, NULL },
	{ "game.language", "LANGUAGE", "The game's language.", "|ja|de|fr|es|it",
	  "=ENGLISH|ja=JAPANESE|de=GERMAN|fr=FRENCH|es=SPANISH|it=ITALIAN", NULL },
	{ "game.console_log", "CONSOLE SHOWS", "What the console shows on screen.", NULL, NULL, NULL },
	{ "game.move_old_map_folders", "MOVE MAP FOLDERS", "Move maps from the old folders to the new ones.", NULL,
	  NULL, NULL },
	{ "game.bomb_arm_time", "BOMB ARM TIME", "Bomb games you host: seconds to arm.", "0:5:0.5|6|7|8|9|10", NULL,
	  " S" },
	{ "game.bomb_open_pitch_speed", "OPEN PITCH SPEED", "Grifball Open Pitch: everyone's speed.",
	  "0|50:200:10", "0=GAME TYPE'S", "%" },
	{ "game.bomb_open_pitch_carrier_health", "CARRIER HEALTH", "Grifball Open Pitch: the bomb carrier's health.",
	  "0|10|25|50|75|100|150|200|300|400", "0=GAME TYPE'S", "%" },
	{ "game.bomb_open_pitch_carrier_resistance", "CARRIER RESISTANCE",
	  "Grifball Open Pitch: the bomb carrier's resistance.", "0|25|50|75|100|150|200|300|400", "0=GAME TYPE'S",
	  "%" },
	{ "game.bomb_open_pitch_carrier_shields", "CARRIER SHIELDS", "Grifball Open Pitch: the bomb carrier's shields.",
	  "none|normal|overshield", NULL, NULL },
	{ "game.bomb_open_pitch_fumble", "FUMBLE", "Grifball Open Pitch: a melee knocks the bomb loose.", NULL, NULL,
	  NULL },
#ifdef HALO_HALO2
	{ "halo2.gameplay", "HALO 2 GAMEPLAY", "Multiplayer's numbers: the last Xbox update's, or the disc's.", NULL, NULL,
	  NULL },
#endif
	/* (forge.h's FORGE_BUILD_MAXIMUM_OBJECTS and _AI: a build with the
	console's tables, configure.py --console-limits, stops at the console's
	numbers, as port_config.c's help says) */
#ifdef HALO_CONSOLE_LIMITS
	{ "game.forge_objects", "FORGE OBJECTS", "The most objects a layout holds.", "64|128|256", NULL, NULL },
	{ "game.forge_ai", "FORGE AI", "The most AI alive at once.", "8|16|32", NULL, NULL },
#else
	{ "game.forge_objects", "FORGE OBJECTS", "The most objects a layout holds.", "64|128|256|512", NULL, NULL },
	{ "game.forge_ai", "FORGE AI", "The most AI alive at once.", "8|16|32|64|128", NULL, NULL },
#endif
	{ "game.forge_hold_to_delete", "HOLD TO DELETE", "Off deletes at a press.", "off|controller|all", NULL,
	  NULL },
	{ "game.forge_grab_range", "FORGE REACH", "How far Forge's crosshair grabs.", "near|medium|far", NULL, NULL },
	{ "game.forge_full_list", "FORGE FULL LIST", "Every object the map has, and other maps'.", NULL, NULL, NULL },
#ifdef HALO_HALO2
	{ "game.forge_hosted", "FORGE HOSTED GAMES", "Halo 3: a game hosted for others is Forge, edited together.", NULL,
	  NULL, NULL },
	{ "game.forge_halo3_menus", "FORGE HALO 3 MENUS", "Halo 3: Halo 3's own Forge screens and HUD, or this engine's.", NULL,
	  NULL, NULL },
	{ "game.forge_camera_panning", "FORGE CAMERA PANNING", "Halo 3: the right stick keeps the monitor level, held or toggled.",
	  "hold|toggle", NULL, NULL },
	{ "game.forge_camera_speed", "FORGE CAMERA SPEED", "Halo 3: how fast the monitor flies.",
	  "slow|normal|fast|very_fast", NULL, NULL },
	{ "game.forge_camera_thrust", "FORGE CAMERA THRUST", "Halo 3: how much the left trigger speeds the monitor.",
	  "slow|normal|fast", NULL, NULL },
#endif
	{ "game.forge_multi_select", "FORGE MULTI-SELECT", "Back with A, X, Y, RB, B or LB selects objects to move as one.", NULL,
	  NULL, NULL },
	{ "game.forge_magnets", "FORGE MAGNETS", "An object let go meets the nearest snap point of the object beside it.", NULL,
	  NULL, NULL },
	{ "game.forge_magnets_shown", "FORGE MAGNETS SHOWN", "Mark the points that will meet while an object is held.", NULL,
	  NULL, NULL },
	{ "game.forge_magnet_strength", "FORGE MAGNET STRENGTH", "How close two points must be to meet.",
	  "weak|medium|strong", NULL, NULL },
	{ "game.forge_held_facing", "FORGE FACING", "Keep a held object's facing, or turn it with the view.",
	  "keep|view", NULL, NULL },
	{ "game.workshop_item_limit_mb", "WORKSHOP ITEM LIMIT", "The largest Workshop item the game downloads.",
	  "1024|2048|4096|8192|16384|32768", NULL, " MB" },
	{ "game.workshop_file_limit_mb", "WORKSHOP FILE LIMIT", "The largest file in a Workshop item.",
	  "1024|2048|4096|8192|16384", NULL, " MB" },

	/* ---- mpbots */
	{ "mpbots.count", "BOTS", "Bots in split screen and system link games you host.", "0:15:1", "0=NONE", NULL },
	{ "mpbots.public", "BOTS IN PUBLIC GAMES", "Bots in the public internet games you host too.", NULL, NULL, NULL },
	{ "mpbots.teams", "BOT TEAMS", "Even spreads them, Against puts them on the other team.", NULL, NULL, NULL },
	{ "mpbots.skill", "BOT SKILL", "How well the bots play.", NULL, NULL, NULL },
	{ "mpbots.vehicles", "BOT VEHICLES", "Bots drive and ride vehicles and man turrets.", NULL, NULL, NULL },
	{ "mpbots.routes", "BOT ROUTES", "Direct, Lanes (flanking) or Mixed.", NULL, NULL, NULL },

	/* ---- lua */
	{ "lua.twiddlings", "SCRIPT MEMORY", "Let Chimera scripts read and change the game's memory.", NULL, NULL, NULL },

	/* ---- network */
	{ "network.lobby_start", "LOBBY START", "Button waits for START GAME. Auto counts down.", "button|auto", NULL,
	  NULL },
	{ "network.host_public", "PUBLIC GAMES", "Games you host start public.", NULL, NULL, NULL },
	{ "network.coop_public", "PUBLIC CO-OP", "Co-op games you host start public.", NULL, NULL, NULL },
	{ "network.host_cheats", "HOST CHEATS", "Cheats in a public game you host.", NULL, NULL, NULL },
	{ "network.host_console_objects", "CHEAT OBJECTS", "The most objects cheats make in a game you host.",
	  "0|8|16|32|64|128", "0=NO LIMIT", NULL },
	{ "network.map_downloads_from_host_limit", "HOST MAP LIMIT", "The largest map taken from a host.",
	  "16|64|128|256|512|768", NULL, " MB" },
	{ "network.public_lobby", "PUBLIC GAMES", "Public games in Online Games.", NULL, NULL, NULL },
	{ "network.doorbell", "DOORBELL", "Hear invites and friends at once.", NULL, NULL, NULL },
	{ "network.ping_games", "PING GAMES", "Ping the games in Online Games.", NULL, NULL, NULL },
	{ "network.chat", "CHAT IN MY GAMES", "Text chat in games you host.", "on|team|off", NULL, NULL },
	{ "network.chat_filter", "MY GAMES' FILTER", "Block lines with blocked words in games you host.", NULL, NULL,
	  NULL },
	{ "network.chat_legacy", "LEGACY CHAT", "Legacy players chat in games you host.", NULL, NULL, NULL },
	{ "network.chat_announcer", "ANNOUNCER CHAT", "Multi-kills and sprees in the chat of games you host.", NULL,
	  NULL, NULL },
	{ "network.opence_welcome", "LEGACY WELCOME", "Tell Legacy players once that this is Chupathingy.", NULL, NULL,
	  NULL },
	{ "network.keep_parties_together", "KEEP PARTIES", "A party on one team in games you host.", NULL, NULL,
	  NULL },
	{ "network.team_change", "TEAM SWITCHING", "Off keeps teams, as the Xbox did.", NULL, NULL, NULL },
	{ "network.team_change_margin", "TEAM SWITCH MARGIN", "With Balanced: how much bigger a team may be.", "0:16:1",
	  NULL, NULL },
	{ "network.allow_player_names", "ALLOW PLAYER NAMES", "Names above heads in games you host.", NULL, NULL, NULL },
	{ "network.kill_feed", "ALLOW KILL FEED", "Players may show everyone's kills in games you host.", NULL, NULL,
	  NULL },
	{ "network.allow_shield_look", "ALLOW SHIELD LOOK", "Players may pick Enhanced shields in games you host.", NULL,
	  NULL, NULL },
	{ "network.allow_follow_camera", "ALLOW FOLLOW CAMERA", "The follow camera in games you host.", NULL, NULL, NULL },
	{ "network.late_join_hold", "LATE JOINERS WAIT", "Players who join late watch until the next game.", NULL, NULL,
	  NULL },
#ifdef HALO_HALO2
	{ "network.host_migration", "HOST MIGRATION", "Halo 3 LAN games go on with a new host when the host leaves.", NULL,
	  NULL, NULL },
#endif
	{ "network.air_turn_aim", "MID-AIR AIM FIX", "A shot fired turned around in the air goes where you aim.", NULL,
	  NULL, NULL },
	{ "network.item_respawn", "ITEM RESPAWN", "Seconds between weapon and powerup respawns in games you host.",
	  "0|5|10|15|20|30|45|60|90|120|180", "0=MAP'S", " S" },
	{ "network.host_spectates", "HOST SPECTATES", "You watch and never spawn in network games you host.", NULL, NULL,
	  NULL },
	{ "network.voice", "VOICE IN MY GAMES", "Voice chat in games you host.", NULL, NULL, NULL },
	{ "network.voice_team", "TEAM VOICE", "Players may talk to their team.", NULL, NULL, NULL },
	{ "network.voice_proximity", "NEARBY VOICE", "Players may talk to those near them.", NULL, NULL, NULL },
	{ "network.voice_everyone", "EVERYONE VOICE", "Players may talk to everyone.", NULL, NULL, NULL },
	{ "network.voice_party", "PARTY VOICE", "Players may talk to their party.", NULL, NULL, NULL },
	{ "network.voice_lobby", "LOBBY VOICE", "Everyone hears everyone in the lobby.", NULL, NULL, NULL },
	{ "network.voice_range", "VOICE RANGE", "How near is near for nearby voice.", "5:100:5", NULL, NULL },
	{ "network.voice_kbps", "VOICE QUALITY", "Higher uses more upload.", "8|16|24|32|48|64", NULL, " KBPS" },
	{ "network.block_mouse_aim_assist", "BLOCK MOUSE AIM ASSIST", "No mouse aim assist in games you host.", NULL, NULL,
	  NULL },
	{ "network.hit_line_of_sight", "REFUSE WALL HITS", "Refuse hits through walls in games you host.", NULL, NULL,
	  NULL },
#ifdef HALO_HALO2
	{ "network.hit_line_of_sight_halo2", "REFUSE WALL HITS: HALO 2", "Refuse hits through walls in Halo 2 games you host.",
	  NULL, NULL, NULL },
#endif
	{ "network.max_machines_per_address", "MACHINES PER ADDRESS", "The most machines from one internet address.",
	  "0:16:1", "0=NO LIMIT", NULL },
	{ "network.late_join_wait", "LATE JOIN WAIT", "Seconds a late machine waits for its other players.", "0:30:1",
	  "0=NONE", " S" },
	{ "network.pregame_load_timeout", "LOAD TIMEOUT", "Seconds a machine may take to load before it's dropped.",
	  "0|30|60|90|120|180|300|600", "0=NONE", " S" },
	{ "network.lobby_timeout", "LOBBY TIMEOUT", "Seconds a silent machine in the lobby has before it's dropped.",
	  "0|15|30|60|120|300|600", "0=NONE", " S" },
	{ "network.coop_friendly_fire", "CO-OP FRIENDLY FIRE", "Friendly fire in online co-op.", NULL,
	  "shields_only=SHIELDS ONLY|explosives_only=EXPLOSIVES ONLY", NULL },
	{ "network.coop_ally_friendly_fire", "HIT ALLIES", "Players' hits hurt AI allies in co-op you host.", NULL, NULL,
	  NULL },
	{ "network.coop_player_collisions", "PLAYER COLLISIONS", "Players bump into each other in co-op.", NULL, NULL,
	  NULL },
	{ "network.coop_enemies_mode", "EXTRA ENEMIES", "More enemies for each co-op player.", NULL,
	  "per_player=PER PLAYER", NULL },
	{ "network.coop_enemies", "ENEMIES PER PLAYER", "With Per Player: extra enemies for each one.", "25:200:25", NULL,
	  "%" },
	{ "network.coop_enemies_multiplier", "ENEMY SQUADS", "With Multiplier: how much larger each squad is.",
	  "2|3|4|6|8|12|16|24|32", NULL, "X" },
	{ "network.workshop_downloads_limit_mb", "WORKSHOP LIMIT", "With Always: bigger items ask first.",
	  "256|512|1024|2048|4096|8192", NULL, " MB" },
	{ "network.map_share", "MAP SHARING", "Hand your game's CE map to players who need it.", NULL, NULL, NULL },
	{ "network.map_share_upload", "SHARING SPEED", "The most map sharing sends.", "256|512|1024|2048|4096|8192|20480",
	  NULL, " KB/S" },
	{ "network.platform_limits", "PLATFORM LIMITS", "Delta hosts keep to this platform's player limit.", NULL, NULL,
	  NULL },

	/* ---- launcher */
	{ "launcher.show_at_start", "SHOW AT START", "When this screen shows before the game.", NULL,
	  "when_needed=WHEN NEEDED", NULL },
	{ "launcher.hold_to_open", "HOLD TO OPEN", "Hold Shift or Back at start to open this screen.", NULL, NULL, NULL },
	{ "launcher.menu_entry", "SETUP IN MENUS", "SETUP in the menus' settings.", NULL, NULL, NULL },
	{ "launcher.game_list", "GAME LIST", "How PLAY shows the ways to play.", NULL, NULL, NULL },

	/* ---- chat */
	{ "chat.colors", "CHAT COLORS", "Show the color codes in names and chat lines.", NULL, NULL, NULL },

	/* ---- update */
	{ "update.offer_64bit", "64-BIT OFFER", "Offer the 64-bit build on 64-bit Windows.", NULL, NULL, NULL },

	/* ---- discord */
	{ "discord.accept_join_requests", "JOIN REQUESTS", "Accept every Ask to Join for your public game.", NULL,
	  NULL, NULL },
	{ "discord.register_launch", "DISCORD JOIN", "Tell Discord how to start Chupathingy.", NULL, NULL, NULL },
};

#define NUMBER_OF_ALL_SETTINGS ((int)(sizeof(all_settings) / sizeof(all_settings[0])))

/* the settings ALL leaves out, and why (the test prints them) */
static const struct
{
	const char *key;
	const char *reason;
} all_left_out[] =
{
	/* (the setup screen's own rows that aren't settings rows, and the
	settings a row of two sets) */
	{ "launcher.mode", "home: PLAY's START WITH" },
	{ "paths.data", "home: PATHS' GAME DATA" },
	{ "tuning.present_mode", "home: V-SYNC's ADAPTIVE" },
	{ "display.hdr_output", "home: HDR's HDR DISPLAY" },
	/* (display.lighting's settings: no rows of their own) */
	{ "display.light_effects", "LIGHTING sets it" },
	{ "display.doors_block_light", "LIGHTING sets it" },
	{ "display.per_pixel_lighting", "LIGHTING sets it" },
	{ "display.glow", "LIGHTING sets it" },
	{ "display.glow_intensity", "LIGHTING sets it" },
	{ "display.glow_threshold", "LIGHTING sets it" },
	{ "display.lighting_unit_floor", "ray tracing's, parked" },
	{ "display.ray_tracing", "ray tracing's, parked" },
	{ "display.ray_tracing_quality", "ray tracing's, parked" },
	/* (written by the game itself) */
	{ "display.metal_asked", "the game's own record" },
	{ "network.map_share_asked", "the game's own record" },
	{ "game.defaults_answered", "the game's own record" },
	{ "delta.hint_shown", "the game's own record" },
	{ "display.duct_tape_logo", "a main menu secret" },
	/* (MCC maps' nav point trail: a map may turn it on itself) */
	{ "game.mcc_nav_points", "config.toml only" },
	/* (the Steam Link's performance mode: PRESET's) */
	{ "display.performance_mode", "PRESET sets it" },
	{ "display.performance_lines", "PRESET sets it" },
	{ "display.performance_view_distance", "PRESET sets it" },
	{ "display.performance_model_detail", "PRESET sets it" },
	{ "display.performance_object_transparents", "PRESET sets it" },
	{ "display.performance_sky", "PRESET sets it" },
	{ "display.performance_decoration_distance", "PRESET sets it" },
	{ "display.performance_hud_frames", "PRESET sets it" },
	{ "display.performance_online_cuts", "PRESET sets it" },
	/* (for testing, or not finished) */
	{ "network.host_platform_limits", "for testing" },
	{ "network.ce_servers", "not finished: the console's ce_connect" },
	{ "network.opensauce_coop", "not finished" },
	{ "network.game_files_test", "for testing" },
	{ "films.record", "not finished: films play back in a later step" },
	{ "films.keep", "not finished: films play back in a later step" },
	/* (a dedicated server's Delta Stats) */
	{ "network.events_positions", "a dedicated server's" },
	{ "network.events_limit", "a dedicated server's" },
	{ "network.events_tracks", "a dedicated server's" },
	{ "network.events_part_minutes", "a dedicated server's" },
	{ "mpbots.dedicated", "a dedicated server's" },
	/* (a number typed in: Server Setup's PORT has it in the menus) */
	{ "network.tunnel_port", "a port number" },
};

#define NUMBER_OF_ALL_LEFT_OUT ((int)(sizeof(all_left_out) / sizeof(all_left_out[0])))

static int all_index(const char *key)
{
	int index;

	for (index = 0; index < NUMBER_OF_ALL_SETTINGS; index++)
	{
		if (!strcmp(all_settings[index].key, key))
			return index;
	}
	return -1;
}

/* the row a page of the menus has for a key (settings_rows[] with no
group), in this build, whatever it shows now; -1 for none. In the Guide's
ALL, any row of the key: the setup screen's tabs' are there too */
static int all_page_row(const char *key)
{
	int row;

	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if (!strcmp(settings_rows[row].key, key) && config_setting_kind(key) >= 0)
		{
#ifdef SETTINGS_ALL_IN_GUIDE
			return row;
#else
			return settings_rows[row].groups ? -1 : row;
#endif
		}
	}
	return -1;
}

/* whether a tab of the setup screen's has a row of the key in this build
(shown now or not: Window Size's in a window, HDR's with HDR on). In the
Guide's ALL: whether another page of the Guide's SETTINGS has it (a page's
line, or a row of the Guide's that no page lists, which GAME ends with) */
static int all_tab_row(const char *key)
{
	int row;

#ifdef SETTINGS_ALL_IN_GUIDE
	if (settings_key_page(key) >= 0)
		return 1;
	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if ((settings_rows[row].groups & _in_guide) && !strcmp(settings_rows[row].key, key))
			return config_setting_kind(key) >= 0;
	}
#else
	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if (settings_rows[row].groups && !strcmp(settings_rows[row].key, key))
			return config_setting_kind(key) >= 0;
	}
#endif
	return 0;
}

/* why a setting does nothing on this computer, or NULL where it works
(ALL shows it only there): the CRT filter and dithering are bgfx's, MCC PRELOAD and
TEXTURE DECODE are OpenGL's, and the refresh rate is set on Windows and X11
only */
static const char *all_not_here(const char *key)
{
	char renderer[VALUE_SIZE];

#ifdef HALO_LAUNCHER
	if (!strcmp(key, "display.refresh_rate"))
		return platform_refresh_rates_settable() ? NULL : "not on this display";
#endif
	if (strcmp(key, "display.crt_filter") && strcmp(key, "display.mcc_texture_prepare_mb") &&
		strcmp(key, "display.texture_decode") && strcmp(key, "display.shield_look") &&
		strcmp(key, "display.dithering"))
	{
		return NULL;
	}
	current("display.renderer", renderer, sizeof(renderer));
	if (!strcmp(key, "display.dithering"))
		return same(renderer, "gl") || same(renderer, "vulkan") ? "bgfx only" : NULL;
	/* (nor Android's own Vulkan renderer, "vulkan": not bgfx's) */
	if (!strcmp(key, "display.crt_filter") || !strcmp(key, "display.shield_look"))
		return same(renderer, "gl") || same(renderer, "vulkan") ? "bgfx only" : NULL;
	return same(renderer, "gl") ? NULL : "OpenGL only";
}

const char *settings_all_reason(const char *key)
{
	int index;

	if (config_setting_kind(key) < 0)
		return "not this build's";
	if (!strncmp(key, "debug.", 6))
		return "debug: gated";
	if (!strncmp(key, "console.", 8))
		return "a console's";
	if (all_tab_row(key))
#ifdef SETTINGS_ALL_IN_GUIDE
		return "home: a page of the Guide's";
#else
		return "home: a tab's row";
#endif
	for (index = 0; index < NUMBER_OF_ALL_LEFT_OUT; index++)
	{
		if (!strcmp(all_left_out[index].key, key))
			return all_left_out[index].reason;
	}
	if (config_setting_retired(key))
		return "retired: a newer setting reads it";
	if (all_page_row(key) >= 0 || all_index(key) >= 0)
		return all_not_here(key);
	if (config_setting_kind(key) == CONFIG_KIND_STRING && !config_setting_word(key, 0))
		return !strncmp(key, "controls.", 9) ? "a key or button" : "text";
	return "no row yet";
}

int settings_all_listed(const char *key)
{
	int row;

	if (settings_all_reason(key))
		return 0;
	/* (a page's row hidden now: HDR's EXPOSURE with HDR off) */
	row = all_page_row(key);
	return row < 0 || row_shown(row);
}

const char *settings_all_label(const char *key)
{
	int row = all_page_row(key), index = all_index(key);

	return row >= 0 ? settings_row_label(&settings_rows[row]) : index >= 0 ? all_settings[index].label : key;
}

const char *settings_all_help(const char *key)
{
	int row = all_page_row(key), index = all_index(key);

	if (row >= 0)
		return settings_row_help(&settings_rows[row]);
	return index >= 0 ? all_settings[index].help : NULL;
}

/* the name a value shows as: all_settings' names, else a number with its
unit, or the word in capitals */
static void all_name(const char *key, const char *value, char *text, int size)
{
	int setting = all_index(key), kind = config_setting_kind(key);
	const char *names = setting >= 0 ? all_settings[setting].names : NULL;
	size_t length = strlen(value);

	while (names && *names)
	{
		const char *equals = strchr(names, '='), *end = strchr(names, '|');

		if (!end)
			end = names + strlen(names);
		if (equals && equals < end && (size_t)(equals - names) == length && !strncmp(names, value, length))
		{
			snprintf(text, (size_t)size, "%.*s", (int)(end - equals - 1), equals + 1);
			return;
		}
		names = *end ? end + 1 : end;
	}
	if (kind == CONFIG_KIND_INTEGER || kind == CONFIG_KIND_REAL)
	{
		char number[32];

		/* (as config.toml has it, without the zeros a real's has: 1.5, 2;
		a unit of "%" shows a fraction as a percent, as the Controls page's
		zoom speeds do: 0.25 is 25%) */
		if (setting >= 0 && all_settings[setting].unit && !strcmp(all_settings[setting].unit, "%"))
			snprintf(number, sizeof(number), "%.0f", strtod(value, NULL) * 100.0);
		else
			snprintf(number, sizeof(number), "%g", strtod(value, NULL));
		snprintf(text, (size_t)size, "%s%s", number, setting >= 0 && all_settings[setting].unit ?
			all_settings[setting].unit : "");
		return;
	}
	shown(value, text, size);
}

/* a key's values (ALL's, not a page's row): a switch's, the table's words,
or all_settings' */
static void all_values(const char *key, struct values *values)
{
	int setting = all_index(key), index;
	const char *list = setting >= 0 ? all_settings[setting].values : NULL;
	char name[VALUE_SIZE];

	values->count = 0;
	if (config_setting_kind(key) == CONFIG_KIND_BOOLEAN)
	{
		values_add(values, "false", "OFF");
		values_add(values, "true", "ON");
		return;
	}
	if (!list)
	{
		const char *word;

		for (index = 0; (word = config_setting_word(key, index)) != NULL; index++)
		{
			all_name(key, word, name, sizeof(name));
			values_add(values, word, name);
		}
		return;
	}
	while (1)
	{
		const char *end = strchr(list, '|');
		size_t length = end ? (size_t)(end - list) : strlen(list);
		char item[VALUE_SIZE];
		double first, last, step;

		snprintf(item, sizeof(item), "%.*s", (int)length, list);
		if (sscanf(item, "%lf:%lf:%lf", &first, &last, &step) == 3 && step > 0.0)
		{
			int count;

			for (count = 0; first + step * count <= last + step * 0.001 && values->count < MAXIMUM_VALUES; count++)
			{
				char number[32];

				snprintf(number, sizeof(number), "%g", first + step * count);
				all_name(key, number, name, sizeof(name));
				values_add(values, number, name);
			}
		}
		else
		{
			all_name(key, item, name, sizeof(name));
			values_add(values, item, name);
		}
		if (!end)
			break;
		list = end + 1;
	}
}

/* the value's index in values, -1 for none of them */
static int all_found(const struct values *values, const char *value)
{
	int index;

	for (index = 0; index < values->count; index++)
	{
		if (same(values->value[index], value) || same_number(values->value[index], value))
			return index;
	}
	return -1;
}

#ifdef SETTINGS_ROWS_TEST
/* (tools/tests/settings_rows_test.c's valuelists) ALL's own values of a
key, "a|b|c": none for a key ALL shows a page's row of, or has no row of */
void settings_all_value_list(const char *key, char *text, int size)
{
	struct values values;
	int index, length = 0;

	text[0] = '\0';
	if (all_page_row(key) >= 0 || all_index(key) < 0)
		return;
	all_values(key, &values);
	for (index = 0; index < values.count && length < size; index++)
		length += snprintf(text + length, (size_t)(size - length), "%s%s", index ? "|" : "", values.value[index]);
}
#endif

void settings_all_value(const char *key, char *text, int size)
{
	struct values values;
	char value[VALUE_SIZE];
	int row = all_page_row(key), found;

	if (row >= 0)
	{
		settings_row_value(&settings_rows[row], text, size);
		return;
	}
	current(key, value, sizeof(value));
	all_values(key, &values);
	found = all_found(&values, value);
	if (found >= 0)
		snprintf(text, (size_t)size, "%s", values.name[found]);
	else
		all_name(key, value, text, size);
}

int settings_all_change(const char *key, int step)
{
	struct values values;
	char value[VALUE_SIZE];
	int row = all_page_row(key), found, index;

	if (row >= 0)
	{
		settings_row_change(&settings_rows[row], step);
		return 1;
	}
	current(key, value, sizeof(value));
	all_values(key, &values);
	if (!values.count)
		return 0;
	found = all_found(&values, value);
	/* (a number set by hand between two: the next one up, or down) */
	if (found < 0 && (config_setting_kind(key) == CONFIG_KIND_INTEGER || config_setting_kind(key) == CONFIG_KIND_REAL))
	{
		double now = strtod(value, NULL);

		for (index = 0; index < values.count && strtod(values.value[index], NULL) < now; index++)
			;
		index = step > 0 ? index : index - 1;
		index = (index % values.count + values.count) % values.count;
	}
	else
		index = ((found + step) % values.count + values.count) % values.count;
	return config_write(key, values.value[index]);
}

void settings_all_reset(const char *key)
{
	int row = all_page_row(key);

	if (row >= 0)
		settings_row_reset(&settings_rows[row]);
	else
		config_reset(key);
}

void settings_all_section_name(const char *section, char *text, int size)
{
	shown(!strcmp(section, "mpbots") ? "bots" : section, text, size);
}

#endif

#endif
