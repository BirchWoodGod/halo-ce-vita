/*
SETTINGS_ROWS.C

The settings rows shared by the setup screen's Settings and the Guide's
SETTINGS (settings_rows.h). Each row is a config.toml key: its values are
the ones port_config.c checks the file against (config_setting_word) or a
list of its own, and a change is written with config_write, a reset with
config_reset (the key follows the version's default again). The PRESET
row is display.preset: Xbox, Chupathingy or Performance sets the settings
it names, and it shows CUSTOM once one of them is the player's own
(port_config.c's config_preset_shown).
*/

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "launcher.h"

#if defined(HALO_GUIDE) || defined(HALO_LAUNCHER)

#include "settings_rows.h"
#include "steam_client_bridge.h"
#include "workshop_decisions.h"
#include "port_config.h"
#ifdef HALO_PORT_MODERN_LIGHTING
#include "modern_lighting.h"
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_LAUNCHER
/* (sdl_platform.c's and dsound_sdl.c's: the desktop's) */
int platform_display_resolutions(long *widths, long *heights, int maximum);
int platform_display_native_size(long *width, long *height);
int platform_window_sizes(long *widths, long *heights, int maximum);
int platform_audio_device_names(const char **names, int maximum);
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
	/* the window's sizes ("" is display.window_scale's) */
	_kind_window_sizes,
	/* "default", then the system's outputs */
	_kind_audio_devices,
	/* display.preset: Xbox, Chupathingy, Performance, or CUSTOM shown */
	_kind_preset,
	/* Steam's link (steam_link_*): the Steam name, or NOT LINKED; a change
	opens the Guide's Workshop on its link row (LINK's QR, UNLINK) */
	_kind_steam_link,
	/* a folder: shown, changed in config.toml ("" the data folder's own) */
	_kind_folder,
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
/* ("bgfx-gl": bgfx's own OpenGL, Windows and Linux only, d3d8_bgfx.inl's
BG_HAS_GL; Direct3D 11 is the default's first fallback) */
static const char *const renderer_choices[] = { "gl", "bgfx", "d3d11", "d3d12", "bgfx-gl", NULL };
static const char *const renderer_names[] = { "OPENGL (FALLBACK)", "VULKAN (DEFAULT)", "D3D11", "D3D12 (TESTING)",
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
back to OpenGL) */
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
/* display.menus_engine's: the pages of widgets, or the overlay's (menu_screens.c) */
static const char *const menus_engine_choices[] = { "widgets", "overlay", NULL };
static const char *const menus_engine_names[] = { "CLASSIC", "NEW", NULL };
/* display.title_font's (hud_hires.c, menu_files.c, ui_overlay.c) */
static const char *const title_font_choices[] = { "classic", "cyborg", "halo", NULL };
static const char *const channels_choices[] = { "auto", "stereo", "5.1", "7.1", NULL };
static const char *const hrtf_choices[] = { "on", "off", "auto", NULL };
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
/* display.light_effects' (port/linux/game/lighting_config.c) */
static const char *const light_effects_choices[] = { "auto", "high", "low", "off", NULL };
/* display.hdr's (d3d8_gl.c, xgpu_tone_map.h): the paper white and the UI's
white in nits (0 the display's, or the paper white's), the peak in nits (0
the display's) */
static const char *const hdr_white_choices[] = { "0", "80", "100", "120", "160", "200", "250", "300", "400", "500", NULL };
static const char *const hdr_white_names[] = { "AUTO", "80", "100", "120", "160", "200", "250", "300", "400", "500", NULL };
static const char *const hdr_ui_names[] = { "SAME", "80", "100", "120", "160", "200", "250", "300", "400", "500", NULL };
static const char *const hdr_peak_choices[] = { "0", "400", "600", "800", "1000", "1500", "2000", "4000", NULL };
static const char *const hdr_peak_names[] = { "AUTO", "400", "600", "800", "1000", "1500", "2000", "4000", NULL };
#ifdef HALO_HD_BUTTONS
/* the prompts' buttons (ui_overlay.c): input.button_style's, input.button_look's
and input.hud_buttons' */
static const char *const button_style_choices[] = { "auto", "duke", "xbox", "playstation", "switch", NULL };
static const char *const button_look_choices[] = { "gem", "flat", NULL };
static const char *const hud_buttons_choices[] = { "classic", "hd", NULL };
#endif
/* the reticle's size (display.reticle_scale), as Video Setup's View shows it */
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
/* Display.ray_tracing's ("gi" is "ao"'s:
modern_lighting.c), display.glow's ("shafts" is on, with the sun's shafts:
config.toml alone) and display.glow_intensity's, as Video Setup's Advanced
shows them (tools/port_settings.py) */
static const char *const ray_tracing_choices[] = { "off", "shadows", "ao", NULL };
static const char *const ray_tracing_names[] = { "OFF", "SHADOWS", "SHADOWS + AO", NULL };
static const char *const rt_quality_choices[] = { "auto", "low", "medium", "high", NULL };
static const char *const glow_choices[] = { "off", "on", NULL };
static const char *const glow_strength_choices[] = { "0.225", "0.34", "0.45", "0.56", "0.68", "0.9", NULL };
static const char *const glow_strength_names[] = { "50%", "75%", "100%", "125%", "150%", "200%", NULL };
#endif
static const char *const theme_names[] = { "HALO BLUE", "DASHBOARD GREEN", "VISOR ORANGE", "LIVE ORANGE", "CHUPATHINGY RED", NULL };
/* the Chupathingy menus' settings pages' own values (Video, Audio and
Network Setup, menu_screens.c), as tools/port_settings.py has them for the
pages' widgets */
static const char *const resolution_limit_choices[] = { "480", "720", "900", "1080", "native", NULL };
static const char *const resolution_limit_names[] = { "480 (XBOX)", "720", "900", "1080", "NATIVE", NULL };
static const char *const max_fps_choices[] = { "30", "0", "60", "120", "144", "165", "240", "-1", NULL };
static const char *const max_fps_names[] = { "30 (XBOX)", "AUTO", "60", "120", "144", "165", "240", "NONE", NULL };
static const char *const field_of_view_choices[] = { "60", "65", "70", "75", "80", "85", "90", "95", "100", "105",
	"110", "120", NULL };
static const char *const field_of_view_names[] = { "60", "65", "70 (XBOX)", "75", "80", "85", "90", "95", "100", "105",
	"110", "120", NULL };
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
static const char *const console_style_names[] = { "DROP-DOWN", "CLASSIC", NULL };
static const char *const player_names_choices[] = { "none", "all", "allies", "enemies", NULL };
static const char *const name_scale_choices[] = { "0.5", "0.75", "1", "1.25", "1.5", "2", NULL };
static const char *const name_scale_names[] = { "0.5x", "0.75x", "1x", "1.25x", "1.5x", "2x", NULL };
static const char *const scoreboard_layout_choices[] = { "teams", "score", NULL };
static const char *const scoreboard_layout_names[] = { "TEAMS", "BY SCORE", NULL };
static const char *const match_timer_choices[] = { "off", "remaining", "elapsed", NULL };
static const char *const follow_camera_choices[] = { "off", "long_waits", "always", NULL };
static const char *const exposure_choices[] = { "0.5", "0.75", "1", "1.25", "1.5", "2", NULL };
static const char *const volume_choices[] = { "0", "0.1", "0.2", "0.3", "0.4", "0.5", "0.6", "0.7", "0.8", "0.9", "1",
	NULL };
static const char *const volume_names[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", NULL };
static const char *const join_clipboard_choices[] = { "ask", "always", "never", NULL };
static const char *const chat_show_choices[] = { "all", "team", "off", NULL };
static const char *const chat_filter_choices[] = { "mask", "hide", "show", NULL };
static const char *const show_hide_choices[] = { "true", "false", NULL };
static const char *const show_hide_names[] = { "SHOW", "HIDE", NULL };

static const struct settings_row settings_rows[] =
{
	{ _in_display, "DISPLAY MODE", "display.mode", _kind_words, NULL, NULL, 0, 1 },
#ifdef HALO_LAUNCHER
	{ _in_display, "RESOLUTION", "display.resolution", _kind_resolutions, NULL, NULL, 0, 1 },
	{ _in_display, "WINDOW SIZE", "display.window_size", _kind_window_sizes, NULL, NULL, 0, 1 },
#endif
	{ _in_display, "V-SYNC", "display.vsync", _kind_toggle, NULL, NULL, 0, 1 },
	{ _in_display, "VARIABLE REFRESH", "display.vrr", _kind_words, NULL, NULL, 0, 1 },
	{ _in_display, "ANTI-ALIASING", "display.anti_aliasing", _kind_words, NULL, NULL, 0, 0 },
	{ _in_display, "HDR", "display.hdr", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display, "HDR DISPLAY", "display.hdr_output", _kind_toggle, NULL, NULL, 1, 0 },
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
	/* (the menus, text and buttons, as Video Setup's INTERFACE orders them;
	in the Guide too: the way back from the Xbox's menus, which have no
	screen of it, #1210) */
	{ _in_display | _in_guide, "MENU STYLE", "display.menus", _kind_choices, menus_choices, NULL, 0, 0 },
	/* (read when a settings page opens: the next one, no restart) */
	{ _in_display | _in_guide, "MENUS ENGINE", "display.menus_engine", _kind_choices, menus_engine_choices,
	  menus_engine_names, 0, 0 },
#ifdef HALO_TITLE_CHOICE
	{ _in_display, "TITLE FONT", "display.title_font", _kind_choices, title_font_choices, NULL, 0, 0 },
#endif
#ifdef HALO_HD_BUTTONS
	{ _in_display | _in_guide, "BUTTON STYLE", "input.button_style", _kind_choices, button_style_choices, NULL, 0, 0 },
	{ _in_display | _in_guide, "MENU BUTTONS", "input.button_look", _kind_choices, button_look_choices, NULL, 0, 0 },
	{ _in_display | _in_guide, "HUD BUTTONS", "input.hud_buttons", _kind_choices, hud_buttons_choices, NULL, 0, 0 },
#endif
	{ _in_display | _in_guide, "SCOREBOARD ICONS", "display.scoreboard_icons", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "PING METER", "display.ping_meter", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "PRESET", "display.preset", _kind_preset, preset_choices, NULL, 0, 0 },
	{ _in_display, "LIGHT EFFECTS", "display.light_effects", _kind_choices, light_effects_choices, NULL, 0, 0 },
	{ _in_display | _in_guide, "CAMO WEAPON FIX", "display.camo_weapon_fix", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "PLASMA SPARKS", "display.plasma_sparks", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_display | _in_guide, "DEVELOPER FLAMES", "display.developer_flames", _kind_toggle, NULL, NULL, 0, 0 },
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (Video Setup's MODERN LIGHTING list; in the Guide's
	SETTINGS, its DISPLAY page's MODERN LIGHTING block: rows that change
	the settings live, as Video Setup's do. The Guide once had one row that
	was to open a page of its own, which nothing opened) */
	{ _in_lighting | _in_guide, "GLOW", "display.glow", _kind_choices, glow_choices, NULL, 0, 0 },
	{ _in_lighting | _in_guide, "GLOW STRENGTH", "display.glow_intensity", _kind_choices, glow_strength_choices,
	  glow_strength_names, 0, 0 },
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

#ifdef HALO_LAUNCHER
	{ _in_audio, "OUTPUT", "audio.device", _kind_audio_devices, NULL, NULL, 1, 0 },
#endif
	{ _in_audio, "SPEAKERS", "audio.channels", _kind_choices, channels_choices, NULL, 1, 0 },
	{ _in_audio | _in_guide, "LOUDNESS", "audio.loudness", _kind_words, NULL, NULL, 0, 0 },
	{ _in_audio, "HEADPHONE 3D", "audio.hrtf", _kind_choices, hrtf_choices, NULL, 0, 0 },
	{ _in_audio, "REVERB", "audio.reverb", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_audio, "DOPPLER", "audio.doppler", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_audio | _in_guide, "HIT SOUNDS", "audio.hit_sounds", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_audio | _in_guide, "MODS FOLDER", "game.mods", _kind_toggle, NULL, NULL, 0, 0 },
	/* (lua.scripts: the builds without Lua leave it out, as a key they
	have not) */
	{ _in_guide, "CHIMERA SCRIPTS", "lua.scripts", _kind_toggle, NULL, NULL, 0, 0 },
	/* (OpenSauce's looks, drawn only on maps that carry them; a build
	without the key leaves the row out) */
	{ _in_guide, "OPENSAUCE EFFECTS", "display.opensauce_post_processing", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "OPENSAUCE SHADERS", "display.opensauce_shaders", _kind_toggle, NULL, NULL, 0, 0 },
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
	/* (the Guide's own, then the one it shares with Network) */
	{ _in_guide, "OPEN KEY", "controls.delta", _kind_choices, guide_key_choices, NULL, 0, 0 },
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
	{ _in_guide, "GUIDE BUTTON", "controls.delta_button", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "CONFIRM BUTTON", "delta.confirm_button", _kind_words, NULL, NULL, 0, 0 },
	{ _in_guide, "RUMBLE", "delta.rumble", _kind_toggle, NULL, NULL, 0, 0 },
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
	{ 0, "FRAME RATE", "display.max_fps", _kind_choices, max_fps_choices, max_fps_names, 0, 0 },
	{ 0, "FIELD OF VIEW", "display.field_of_view", _kind_choices, field_of_view_choices, field_of_view_names, 0, 0 },
	{ 0, "VEHICLE FOV", "display.vehicle_field_of_view", _kind_choices, vehicle_fov_choices, vehicle_fov_names, 0, 0 },
	{ 0, "VIEWMODEL FOV", "display.viewmodel_field_of_view", _kind_choices, viewmodel_fov_choices, viewmodel_fov_names,
	  0, 0 },
	{ 0, "RETICLE FOLLOWS FOV", "display.reticle_scales_with_fov", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "RESOLUTION SCALING", "display.resolution_scaling", _kind_choices, resolution_scaling_choices, NULL, 0, 0 },
	{ 0, "SHADOW RESOLUTION", "display.shadow_resolution", _kind_choices, shadow_resolution_choices, NULL, 0, 0 },
	{ 0, "SOFT SHADOWS", "display.shadow_filtering", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "PER-PIXEL LIGHTING", "display.per_pixel_lighting", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "DOORS BLOCK LIGHT", "display.doors_block_light", _kind_toggle, NULL, NULL, 0, 0 },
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
	{ 0, "POWERUP TIMERS", "display.powerup_timers", _kind_toggle, NULL, NULL, 0, 0 },
	{ 0, "MATCH TIMER", "display.match_timer", _kind_choices, match_timer_choices, NULL, 0, 0 },
	{ 0, "FOLLOW CAMERA", "display.follow_camera", _kind_choices, follow_camera_choices, NULL, 0, 0 },
	{ 0, "EXPOSURE", "display.hdr_exposure", _kind_choices, exposure_choices, NULL, 0, 0 },
	{ 0, "MASTER VOLUME", "audio.volume", _kind_choices, volume_choices, volume_names, 0, 0 },
	{ 0, "MUSIC VOLUME", "audio.music_volume", _kind_choices, volume_choices, volume_names, 0, 0 },
	{ 0, "EFFECTS VOLUME", "audio.effects_volume", _kind_choices, volume_choices, volume_names, 0, 0 },
	{ 0, "INTERNET PLAY", "network.online", _kind_toggle, NULL, NULL, 0, 0 },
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
	if (!config_text(key, text, (size_t)size))
		text[0] = '\0';
}

/* ---------- a row's values: the count, and the one at index (value and
name), from its kind */

enum
{
	MAXIMUM_VALUES = 48,
	VALUE_SIZE = 96,
};

struct values
{
	int count;
	char value[MAXIMUM_VALUES][VALUE_SIZE];
	char name[MAXIMUM_VALUES][VALUE_SIZE];
};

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

static void values_of(const struct settings_row *row, struct values *values)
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
			/* (display.mode's empty word follows display.fullscreen: not
			one to pick) */
			if (word[0])
				values_add(values, word, NULL);
		}
		break;
	}
	case _kind_choices:
		for (index = 0; row->choices[index]; index++)
			values_add(values, row->choices[index], row->names ? row->names[index] : NULL);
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
#endif
	default:
		break;
	}
}

/* ---------- the preset (display.preset: port_config.c) */

/* the preset shown (its word, or "custom") */
static const char *preset_now(void)
{
	const char *shown = config_preset_shown();

	return shown ? shown : "custom";
}

/* a step from the preset shown: from CUSTOM, the preset it was made from
again (its settings back to following it), else the next */
static void preset_step(int step)
{
	char stored[VALUE_SIZE];
	int index, count, found = 0;

	current("display.preset", stored, sizeof(stored));
	for (count = 0; preset_choices[count]; count++)
	{
		if (same(preset_choices[count], stored))
			found = count;
	}
	if (same(preset_now(), "custom"))
	{
		config_preset_choose(preset_choices[found]);
		return;
	}
	index = ((found + step) % count + count) % count;
	config_preset_choose(preset_choices[index]);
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

/* whether the game shows in a window (display.mode, else display.fullscreen) */
static int display_windowed(void)
{
	char mode[VALUE_SIZE];

	current("display.mode", mode, sizeof(mode));
	if (!mode[0])
		return !config_boolean("display.fullscreen");
	return same(mode, "windowed");
}

/* whether a row shows in this build now: its key this build's, and the
rows that depend on something only where it is */
static int row_shown(int row)
{
	if (config_setting_kind(settings_rows[row].key) < 0)
		return 0;
	/* (Steam's link: where the built-in Steam download is, and something opens it) */
	if ((settings_rows[row].kind == _kind_steam_link || settings_rows[row].kind == _kind_folder) &&
		(!steam_link_available() || !steam_link_action))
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
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (ray tracing where it can't run at all: no rows. While bgfx draws
	they show, UNAVAILABLE) */
	if ((!strcmp(settings_rows[row].key, "display.ray_tracing") ||
		!strcmp(settings_rows[row].key, "display.ray_tracing_quality")) && !halo_ml_ray_tracing_shown())
	{
		return 0;
	}
#endif
	return 1;
}

const struct settings_row *settings_row_at(int group, int index)
{
	int row;

	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if (!(settings_rows[row].groups & (1u << group)) || !row_shown(row))
			continue;
		if (!index--)
			return &settings_rows[row];
	}
	return NULL;
}

const struct settings_row *settings_row_for_key(const char *key)
{
	int row;

	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if (!strcmp(settings_rows[row].key, key) && row_shown(row))
			return &settings_rows[row];
	}
	return NULL;
}

/* ---------- the Guide's SETTINGS pages (settings_rows.h) */

static const char *const page_names[NUMBER_OF_SETTINGS_PAGES] =
{
	"DISPLAY", "SOUND", "GAME", "MODS", "GUIDE", "ABOUT",
};

static const char *const display_lines[] =
{
	"#MENUS", "display.menus", "display.menus_engine", "display.theme", "delta.guide_background",
	"#BUTTONS", "input.button_style", "input.button_look", "input.hud_buttons",
	"#HUD", "display.reticle_scale", "display.crosshair_position", "display.ping_meter", "display.scoreboard_icons",
	"#EFFECTS", "display.first_person_weapon", "display.camo_weapon_fix", "display.plasma_sparks", "display.ragdolls",
	"display.developer_flames",
	/* (Video Setup's MODERN LIGHTING list;
	a build without has no such rows, and no caption) */
	"#MODERN LIGHTING", "display.glow", "display.glow_intensity", "display.ray_tracing", "display.ray_tracing_quality",
	NULL
};
static const char *const sound_lines[] =
{
	"audio.hit_sounds",
	"#VOICE", "audio.voice_chat", "audio.voice_channel", "audio.voice_positional", "display.voice_speakers",
	"#VOLUME", "audio.voice_volume", "audio.voice_volume_party", "audio.voice_volume_team",
	"audio.voice_volume_proximity", "audio.voice_volume_everyone",
	NULL
};
static const char *const game_lines[] =
{
	"game.forge",
	"#CAPTURE", "clips.enabled", "clips.seconds",
	"#WORKSHOP", "game.workshop_steam", "paths.steam_downloads", "game.workshop_maps", "network.workshop_downloads",
	"game.mcc_campaigns",
	NULL
};
/* (every switch for mods in one place: Chimera's scripts and the mods
folder, then OpenSauce's looks, which only its maps draw) */
static const char *const mods_lines[] =
{
	"lua.scripts", "game.mods",
	"#OPENSAUCE", "display.opensauce_post_processing", "display.opensauce_shaders",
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
static const char *const about_lines[] =
{
	"#CHUPATHINGY", "=version", "=platform", "@setup", "@about",
	"#LOGS", "@logs0", "@logs1",
	NULL
};
static const char *const *const page_lines[NUMBER_OF_SETTINGS_PAGES] =
{
	display_lines, sound_lines, game_lines, mods_lines, guide_lines, about_lines,
};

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

int settings_row_unavailable(const struct settings_row *row)
{
#ifdef HALO_PORT_MODERN_LIGHTING
	return halo_ml_setting_unavailable(row->key);
#else
	(void)row;
	return 0;
#endif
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
	return row->restart == 1;
}

int settings_row_restart_in_game(const struct settings_row *row)
{
	return row->restart != 0;
}

void settings_row_value(const struct settings_row *row, char *text, int size)
{
	static struct values values;
	char value[VALUE_SIZE];
	int index;

	if (row->kind == _kind_preset)
	{
		shown(preset_now(), text, size);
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
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (bgfx draws, a ray tracing row: UNAVAILABLE, settings_row_note says
	why; the setting keeps its value for OpenGL) */
	if (halo_ml_setting_unavailable(row->key))
	{
		snprintf(text, (size_t)size, "UNAVAILABLE");
		return;
	}
#endif
	current(row->key, value, sizeof(value));
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (the values config.toml alone has: shown as the row's own) */
	if (!strcmp(row->key, "display.ray_tracing") && same(value, "gi"))
		snprintf(value, sizeof(value), "ao");
	if (!strcmp(row->key, "display.glow") && same(value, "shafts"))
		snprintf(value, sizeof(value), "on");
#endif
	/* (empty: what the setting does without a value) */
	if (!value[0] && !strcmp(row->key, "display.mode"))
		snprintf(value, sizeof(value), "%s", config_boolean("display.fullscreen") ? "borderless" : "windowed");
	if (!value[0] && !strcmp(row->key, "display.window_size"))
	{
		long scale = config_integer("display.window_scale");

		scale = scale < 1 ? 1 : scale;
		snprintf(value, sizeof(value), "%ldx%ld", 640 * scale, 480 * scale);
	}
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
	shown(value, text, size);
}

const char *settings_row_note(const struct settings_row *row)
{
#ifdef HALO_PORT_MODERN_LIGHTING
	return halo_ml_setting_note(row->key);
#else
	(void)row;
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
		preset_step(step);
		return;
	}
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (UNAVAILABLE: nothing to change, settings_row_note says why) */
	if (halo_ml_setting_unavailable(row->key))
		return;
#endif
	values_of(row, &values);
	if (!values.count)
		return;
	current(row->key, value, sizeof(value));
	if (!strcmp(row->key, "display.menus") && (same(value, "gearbox") || same(value, "pc")))
		snprintf(value, sizeof(value), "xbox");
#ifdef HALO_PORT_MODERN_LIGHTING
	if (!strcmp(row->key, "display.ray_tracing") && same(value, "gi"))
		snprintf(value, sizeof(value), "ao");
	if (!strcmp(row->key, "display.glow") && same(value, "shafts"))
		snprintf(value, sizeof(value), "on");
#endif
	for (index = 0; index < values.count; index++)
	{
		if (same(values.value[index], value) || same_number(values.value[index], value))
			found = index;
	}
	if (found < 0)
		found = step > 0 ? -1 : 0;
	index = ((found + step) % values.count + values.count) % values.count;
	config_write(row->key, values.value[index]);
#ifdef HALO_LAUNCHER
	if (row->window)
		platform_display_apply();
#endif
}

void settings_row_reset(const struct settings_row *row)
{
	if (row->kind == _kind_steam_link)
		return;
	if (row->kind == _kind_preset)
	{
		/* (the preset back to its default, and each setting it sets back
		to following it) */
		const char *names[MAXIMUM_VALUES];
		int count = 0, index;

		while (count < MAXIMUM_VALUES && (names[count] = config_preset_setting(count)) != NULL)
			count++;
		config_reset(row->key);
		for (index = 0; index < count; index++)
			config_reset(names[index]);
	}
	else
		config_reset(row->key);
#ifdef HALO_LAUNCHER
	if (row->window)
		platform_display_apply();
#endif
}

void settings_key_value(const char *key, char *text, int size)
{
	char value[VALUE_SIZE];

	current(key, value, sizeof(value));
	if (config_setting_kind(key) == CONFIG_KIND_BOOLEAN)
		snprintf(text, (size_t)size, "%s", config_boolean(key) ? "ON" : "OFF");
	else if (config_setting_kind(key) == CONFIG_KIND_STRING && !config_setting_word(key, 0))
		snprintf(text, (size_t)size, "%s", value);
	else
		shown(value, text, size);
}

int settings_key_change(const char *key, int step)
{
	char value[VALUE_SIZE];
	const char *word;
	int index, count, found = -1;

	switch (config_setting_kind(key))
	{
	case CONFIG_KIND_BOOLEAN:
		return config_write_boolean(key, !config_boolean(key));
	case CONFIG_KIND_INTEGER:
		snprintf(value, sizeof(value), "%ld", config_integer(key) + step);
		return config_write(key, value);
	case CONFIG_KIND_REAL:
	{
		char fallback[VALUE_SIZE];
		double base = config_default(key, fallback, sizeof(fallback)) ? strtod(fallback, NULL) : 0.0;
		double amount = base >= -2.0 && base <= 2.0 ? 0.05 : 1.0;
		double next = config_real(key) + amount * step;

		/* (no -0.00 from the steps adding up) */
		if (next > -amount * 0.5 && next < amount * 0.5)
			next = 0.0;
		snprintf(value, sizeof(value), "%.2f", next);
		return config_write(key, value);
	}
	case CONFIG_KIND_STRING:
		current(key, value, sizeof(value));
		/* (display.preset: its settings follow it, as the PRESET row has it) */
		if (!strcmp(key, "display.preset"))
		{
			for (count = 0; (word = config_setting_word(key, count)) != NULL; count++)
			{
				if (same(word, value))
					found = count;
			}
			index = ((found + step) % count + count) % count;
			return config_preset_choose(config_setting_word(key, index));
		}
		for (count = 0; (word = config_setting_word(key, count)) != NULL; count++)
		{
			if (same(word, value))
				found = count;
		}
		if (!count)
			return 0;
		index = ((found + step) % count + count) % count;
		return config_write(key, config_setting_word(key, index));
	default:
		return 0;
	}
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
	{ "display.vsync",
	  "Sync frames to the display." },
	{ "display.vrr",
	  "For G-SYNC or FreeSync displays. Auto follows the system." },
	{ "display.max_fps",
	  "The frame rate limit. 30 is the Xbox's. Auto is twice the display's refresh rate." },
	{ "display.interpolation",
	  "Draw a frame for every display refresh." },
	{ "display.anti_aliasing",
	  "Smooth jagged edges." },
	{ "display.preset",
	  "Xbox looks like the original game. Performance draws less for a higher frame rate." },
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
	{ "display.resolution_scaling",
	  "Native draws at full resolution. Original draws at 640x480 and scales it up." },
	{ "display.shadow_resolution",
	  "The detail of object shadows." },
	{ "display.shadow_filtering",
	  "Soften the edges of object shadows. Off draws them sharp." },
	{ "display.per_pixel_lighting",
	  "Light models per pixel instead of per vertex." },
	{ "display.light_effects",
	  "Light from shots, muzzle flashes and glowing things. Off looks like the Xbox. Auto turns it off when slow." },
	{ "display.camo_weapon_fix",
	  "Walls never cut your camouflaged weapon. Off looks like the Xbox." },
	{ "display.doors_block_light",
	  "A closed door stops light from the other side. Off lets it through, as on the Xbox." },
	{ "display.plasma_sparks",
	  "Sparks off a live plasma grenade. Off looks like the Xbox." },
	{ "display.full_model_detail",
	  "Always draw models at their highest detail." },
	{ "display.anisotropic_filtering",
	  "Sharper textures seen at an angle." },
	{ "display.far_clip_distance",
	  "How far the world is drawn." },
	{ "display.ragdolls",
	  "Dead bodies fall limp and come to rest. Off looks like the Xbox." },
	{ "display.menus",
	  "The menus' look. Takes effect on restart." },
	{ "display.title_font",
	  "Classic looks like Halo's titles. Cyborg matches the text. Halo makes them from your own Halo files." },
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
	{ "display.scoreboard_icons",
	  "Platform logos and the Delta mark beside names. Off shows just names and scores." },
	{ "display.powerup_timers",
	  "Show the time left on your powerups." },
	{ "display.match_timer",
	  "Show the time left, or the time played, in multiplayer." },
	{ "display.follow_camera",
	  "While dead, follow a player's view, if the host allows it." },
	{ "display.hdr",
	  "Keep the light of explosions, plasma and glows past white, and roll it off instead of clipping." },
	{ "display.hdr_output",
	  "With HDR, on an HDR display, show that light brighter than white. From the next start." },
	{ "display.hdr_tone_mapping",
	  "Neutral keeps the picture and rolls off only the brightest parts. ACES is filmic, Reinhard softer." },
	{ "display.hdr_exposure",
	  "The view's brightness before tone mapping." },
	{ "display.hdr_paper_white",
	  "How bright white is on an HDR display, in nits. Auto is the display's own." },
	{ "display.hdr_peak",
	  "The brightest highlight on an HDR display, in nits. Auto asks the display." },
	{ "display.hdr_ui_nits",
	  "The HUD's and menus' white on an HDR display, in nits." },
	{ "display.glow",
	  "A soft glow around lights and bright things. Off looks like the Xbox." },
	{ "display.glow_intensity",
	  "How strong the glow is." },
	{ "display.ray_tracing",
	  "Ray-traced sun shadows of characters and vehicles, and AO. Off looks like the Xbox." },
	{ "display.ray_tracing_quality",
	  "How much ray tracing costs. Lower is faster and softer. Auto is Medium on laptops and handhelds, High elsewhere." },
	{ "audio.volume",
	  "Adjust the overall volume." },
	{ "audio.music_volume",
	  "Adjust the music volume." },
	{ "audio.effects_volume",
	  "Adjust the effects and speech volume." },
	{ "audio.device",
	  "Choose the audio output device." },
	{ "audio.channels",
	  "Stereo or surround. Takes effect on restart." },
	{ "audio.hrtf",
	  "3D sound as on the Xbox. Turn off for speakers." },
	{ "audio.reverb",
	  "Echo that matches the place you are in." },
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
	{ "network.map_downloads",
	  "Download missing Custom Edition maps." },
	{ "network.map_downloads_from_host",
	  "From the host, not us, and we haven't checked them." },
	{ "network.join_from_clipboard",
	  "Join a game from an invite link on the clipboard." },
	{ "network.copy_to_clipboard",
	  "Copy your game's invite link when you host." },
	{ "display.join_screen",
	  "Show the loading screen while joining a game." },
	{ "update.auto",
	  "Check for a new version at startup." },
	{ "update.channel",
	  "Testing gets new features first and may have bugs. Going back waits for the next release." },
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
		snprintf(value, sizeof(value), "%s", config_boolean("display.fullscreen") ? "borderless" : "windowed");
	if (!value[0] && !strcmp(row->key, "display.window_size"))
	{
		long scale = config_integer("display.window_scale");

		scale = scale < 1 ? 1 : scale;
		snprintf(value, sizeof(value), "%ldx%ld", 640 * scale, 480 * scale);
	}
	values_of(row, &values);
	for (index = 0; index < values.count; index++)
	{
		if (same(values.value[index], value) || same_number(values.value[index], value))
			return index;
	}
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
	current(row->key, value, sizeof(value));
	return choice_of(row, value);
}

int settings_row_choice_default(const struct settings_row *row)
{
	char value[VALUE_SIZE];

	if (!config_default(row->key, value, sizeof(value)))
		return -1;
	return choice_of(row, value);
}

int settings_row_choose(const struct settings_row *row, int index)
{
	char value[VALUE_SIZE];

	if (index < 0 || index >= settings_row_choice_count(row) || index == settings_row_choice_now(row))
		return 0;
	/* (a preset chosen as its row steps to it, which sets its settings
	again; CUSTOM keeps them) */
	if (row->kind == _kind_preset)
	{
		int steps;

		if (index == preset_choice_count(row))
			return 0;
		for (steps = 0; steps <= preset_choice_count(row) && settings_row_choice_now(row) != index; steps++)
			settings_row_change(row, 1);
		return settings_row_choice_now(row) == index;
	}
	settings_row_choice(row, index, value, sizeof(value), NULL, 0);
	return config_write(row->key, value);
}

const struct settings_row *settings_row_for_key_any_mode(const char *key)
{
	int row;

	for (row = 0; row < NUMBER_OF_SETTINGS_ROWS; row++)
	{
		if (strcmp(settings_rows[row].key, key))
			continue;
		if (row_shown(row) || ((settings_rows[row].kind == _kind_window_sizes ||
			settings_rows[row].kind == _kind_resolutions) && config_setting_kind(key) >= 0))
		{
			return &settings_rows[row];
		}
	}
	return NULL;
}

#endif
