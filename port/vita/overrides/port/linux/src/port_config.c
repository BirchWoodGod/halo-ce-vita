/*
PORT_CONFIG.C

The native ports' settings (port_config.h), parsed with tomlc17
(port/third_party/tomlc17). Every setting is in the table below with its
type, default, the HALO_* environment variable that overrides it and the
comment written into a new file. The file is read once, on the first
question; unknown keys and values of the wrong type are reported in the log
and the defaults used instead. A new file has every setting commented out at
its default, so that a later version's default reaches it; a setting is
written as a value only when the player chooses one (config_write). Once
the file exists only those lines, the settings a newer version adds and an
older file's layout (config_version) are changed in it, so that the player's
edits and comments stay.

The original Xbox builds this file too (warthog-xbox's port/xbox/build.py, HALO_XBOX_CONSOLE):
its D:\config.toml beside default.xbe has the settings marked for it, read
and written with the C runtime's files in place of SDL's; it has no
environment, and a setting not marked for it reads as empty, 0 or false, as
it did before the console had the file.
*/

#include "platform.h"
#include "port_config.h"
#include "halo_port_limits.h"
#include "halo_console_features.h" /* HALO_DELTA_PEER_IDENTITY */
#include "halo_port_features.h" /* HALO_PORT_MODERN_LIGHTING */
#include "launcher.h" /* HALO_LAUNCHER */
#include "posix.h"
#if !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
#include "packaged_install.h"
#include "config_template_repair.h"
#endif

#include <time.h>
#include "tomlc17.h"

#ifndef HALO_XBOX_CONSOLE
#include <SDL3/SDL.h>
#endif
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>

#ifdef HALO_SWITCH_CONSOLE
/* the guest's write is not on the card until the host commits it
(port/switch/host/host_main.c) */
void host_storage_commit(void);
#endif
#endif

#ifdef HALO_XBOX_CONSOLE
/* (the console's C runtime's) */
#define SDL_strncasecmp _strnicmp
#endif

/* ---------- the settings */

enum config_type
{
	_config_boolean,
	_config_integer,
	_config_real,
	_config_string,
};

/* how the setting's environment variable sets it */
enum config_environment
{
	/* the variable's text is the value ("0", "false", "no" and "off" are
	false for a boolean) */
	_environment_value,
	/* the variable being set makes it true */
	_environment_set_is_true,
	/* the variable being set makes it false */
	_environment_set_is_false,
};

/* the longest value config_write takes (a longer one is refused, said in
the log, and the file left as it is) */
#define CONFIG_WRITE_MAXIMUM_VALUE 256

/* the builds a setting means something in, and is written for */
enum
{
	_platform_desktop = 1,
	_platform_android = 2,
	_platform_all = _platform_desktop | _platform_android,
	/* (of the desktop builds, only Windows) */
	_platform_windows = 4,
	/* the original Xbox (port/xbox): not in _platform_all, each of its
	settings marked for it */
	_platform_xbox = 8,
	/* the consoles on the shared GL layer (HALO_CONSOLE_GL_LAYER: the Xbox
	360, the Wii U), as well as their desktop or Windows settings: the
	console settings they share with the original Xbox */
	_platform_console_gl = 16,
	/* the dedicated server (HALO_SERVER), a desktop build: of the desktop
	settings, the ones it writes in a new file, those it reads (the network,
	the game list, the bomb games, its folders and logs). The others, the
	display, the sound, the controls and the like, are left out of its file;
	an older file's lines and the environment still set them, as before */
	_platform_server = 32,
	/* (of the GL-layer consoles, only the Xbox 360: of theirs, its present
	blit is the one that applies display.gamma for now) */
	_platform_xbox360 = 64,
	/* a setting a newer one took the place of, read for older files: left
	out of a new file and never added to an older one, while an older file's
	line and the environment variable still set it, as the server's are */
	_platform_old = 128,
	/* a game mode's own (Shadowrun mode's): left out of a new file and never
	added to an older one, but written as any other once it is changed (its
	settings page), so a player who never plays the mode has none of it */
	_platform_when_used = 256,
	/* read and written (config_write adds its line, and its section), but
	never listed in a new file nor added to an older one: Halo 2 and Halo 3
	modes' own controls, which a Halo player's file need not show, and test
	switches set through their environment variable */
	_platform_unlisted = 512,
};

/* where display.glow "shafts" draws the sun's light shafts: where
modern_lighting.c has its real code, which the desktop OpenGL renderer
calls on every word size (not OpenGL ES, halo_linux_prefix.h's
HALO_GL_ES: Android, the Steam Link; not the Mac; not the consoles on the
port's own OpenGL layer; not the server, which draws nothing) */
#if !defined(HALO_GL_ES) && !defined(HALO_ANDROID) && !defined(HALO_CONSOLE_GLES2) && !defined(HALO_STEAMLINK) && \
	!defined(__APPLE__) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_SERVER)
#define CONFIG_GLOW_SHAFTS_DRAWN 1
#endif

/* game.pack_menus: the game's own where the setup screen picks the mode
(launcher.h) */
#ifdef HALO_LAUNCHER
#define CONFIG_PACK_MENUS_OLD _platform_old
#else
#define CONFIG_PACK_MENUS_OLD 0
#endif

struct config_setting
{
	const char *name;
	enum config_type type;
	/* as it is written in the file */
	const char *default_value;
	/* NULL for a setting only the console has */
	const char *environment;
	enum config_environment environment_style;
	unsigned platforms;
	const char *comment;
};

/* the Steam Deck build (configure.py --steam-deck) draws the Deck's own
1280x800, docked too: gamescope scales it to the TV */
#ifdef HALO_STEAM_DECK
#define DEFAULT_RESOLUTION "\"1280x800\""
#else
#define DEFAULT_RESOLUTION "\"native\""
#endif

/* macOS starts in a window, as its games do */
#ifdef __APPLE__
#define DEFAULT_FULLSCREEN "false"
#define DEFAULT_DISPLAY_MODE_TEXT "a window"
#else
#define DEFAULT_FULLSCREEN "true"
#define DEFAULT_DISPLAY_MODE_TEXT "borderless"
#endif

/* tuning.present_mode's builds: not the Mac's, where neither OpenGL nor
Metal shows a late frame at once (sdl_platform.c's platform_present_mode),
so that its file has no line that does nothing */
#if defined(__APPLE__) && !defined(HALO_IOS)
#define PRESENT_MODE_BUILDS _platform_android
#else
#define PRESENT_MODE_BUILDS _platform_all
#endif

/* display.hud_safe_zone's default: "auto" (the Xbox's margins in a game
alone, Halo PC's in split screen) on the desktop and Android; the Xbox's own
("xbox") on the consoles, which play on televisions that overscan, where
tighter margins can push the HUD off the picture */
#if defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)
#define DEFAULT_HUD_SAFE_ZONE "\"xbox\""
#else
#define DEFAULT_HUD_SAFE_ZONE "\"auto\""
#endif

/* macOS's audio cuts out with SDL's 512-frame buffer when the mixer is late
(a 10.6 ms budget at 48 kHz); 2048 frames (43 ms) rides that out. Android's
mixer runs on a phone's cores, often a slower one, so it has 1024 (21 ms).
Elsewhere 512 keeps the latency low. */
#ifdef __APPLE__
#define DEFAULT_AUDIO_BUFFER_FRAMES "2048"
#elif defined(HALO_ANDROID)
#define DEFAULT_AUDIO_BUFFER_FRAMES "1024"
#else
#define DEFAULT_AUDIO_BUFFER_FRAMES "512"
#endif

/* The level's surfaces culled before they are drawn
(port/linux/game/structure_culling.c), but on a console whose processor is
what holds its frame rate (HALO_CONSOLE_NO_STRUCTURE_CULLING) */
#ifdef HALO_CONSOLE_NO_STRUCTURE_CULLING
#define DEFAULT_STRUCTURE_CULLING "false"
#else
#define DEFAULT_STRUCTURE_CULLING "true"
#endif

/* Headphone 3D (the Xbox's HRTF, dsound_sdl.c), on as the original Xbox
had it: its DirectSound filtered every 3D voice through its HRTFs, on TV
stereo too (DirectSoundUseFullHRTF). Surround output ignores it. A
console's build keeps it off: the original Xbox has its own hardware path,
and the others have not been tried with it. */
#ifdef HALO_CONSOLE
#define DEFAULT_AUDIO_HRTF "\"off\""
#else
#define DEFAULT_AUDIO_HRTF "\"on\""
#endif

/* 3D AUDIO (audio.spatial): the Headphone 3D and the reverb above as one
setting, its default what the two's defaults were on each build: both on
the desktop's, the reverb alone on a console's, and on a console with one
slow core (HALO_CONSOLE_LIGHT_AUDIO) neither, or Headphone 3D alone where
it isn't a console (config_audio_spatial_word) */
#if defined(HALO_CONSOLE) && defined(HALO_CONSOLE_LIGHT_AUDIO)
#define DEFAULT_AUDIO_SPATIAL_WORD "off"
#elif defined(HALO_CONSOLE)
#define DEFAULT_AUDIO_SPATIAL_WORD "reverb"
#elif defined(HALO_CONSOLE_LIGHT_AUDIO)
#define DEFAULT_AUDIO_SPATIAL_WORD "hrtf"
#else
#define DEFAULT_AUDIO_SPATIAL_WORD "headphones"
#endif
#define DEFAULT_AUDIO_SPATIAL "\"" DEFAULT_AUDIO_SPATIAL_WORD "\""

/* The 3D view's anti-aliasing and the objects' shadow maps: the sharpest
picture the builds' computers draw comfortably, with the look kept
(multisampling smooths only the edges of what is drawn; a larger shadow map
only the steps along a shadow's edge, its blur widened to keep it as soft).
The 64-bit desktop builds take 2 samples a pixel (on an M4 at 1920x1080,
0.4 ms a frame more; 4 samples cost three times that, which a large display
multiplies) and 256 (about nothing); the 32-bit builds, for older
computers, and Android, whose picture is 480 lines, 256 and no
anti-aliasing. The server draws nothing: the Xbox's. */
#if defined(HALO_SERVER)
#define DEFAULT_ANTI_ALIASING "\"off\""
#define DEFAULT_SHADOW_RESOLUTION "128"
#elif defined(HALO_64BIT) && !defined(HALO_ANDROID)
#define DEFAULT_ANTI_ALIASING "\"msaa2x\""
#define DEFAULT_SHADOW_RESOLUTION "256"
#else
#define DEFAULT_ANTI_ALIASING "\"off\""
#define DEFAULT_SHADOW_RESOLUTION "256"
#endif

/* display.preset's default (config_presets_apply): Chupathingy, the
settings' own defaults, on the computers, Android and the Switch; Xbox, the
original game's look, on the original Xbox, the Xbox 360 and the Wii U;
Performance on a console too slow for the full picture (the Steam Link,
HALO_CONSOLE_PERFORMANCE_MODE: from v0.9.3, asked about once,
config_old_defaults). DEFAULT_LOOK is the build's own look, which
Performance keeps (its cuts on top of it), and OLD_DEFAULT_LOOK
display.look's default until v0.9.3 (config_renamed) */
#if defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE) || defined(HALO_WIIU_CONSOLE)
#define DEFAULT_PRESET "\"xbox\""
#define DEFAULT_PRESET_INDEX _preset_xbox
#define DEFAULT_LOOK _look_xbox
#define OLD_DEFAULT_LOOK "\"xbox\""
#elif defined(HALO_CONSOLE_PERFORMANCE_MODE)
#define DEFAULT_PRESET "\"performance\""
#define DEFAULT_PRESET_INDEX _preset_performance
#define DEFAULT_LOOK _look_chupathingy
#define OLD_DEFAULT_LOOK "\"chupathingy\""
#else
#define DEFAULT_PRESET "\"chupathingy\""
#define DEFAULT_PRESET_INDEX _preset_chupathingy
#define DEFAULT_LOOK _look_chupathingy
#define OLD_DEFAULT_LOOK "\"chupathingy\""
#endif

/* Internet play's port when hosting (p2p_host_port.h): Halo's own, 2302,
on the desktop and Android, so that a player can forward it on their router;
a joiner keeps a random one. The consoles and the dedicated server keep a
random port (0), as before. */
#if defined(HALO_SERVER) || defined(HALO_XBOX_CONSOLE) || defined(HALO_CONSOLE_GL_LAYER) || \
	defined(HALO_SWITCH_CONSOLE)
#define DEFAULT_TUNNEL_PORT "0"
#else
#define DEFAULT_TUNNEL_PORT "2302"
#endif

/* update.channel's default is the build's own channel: a release's
"release", a test build's "testing", a nightly's "nightly" (tools/version.py
gives HALO_UPDATE_CHANNEL only to those two), so a test build keeps getting
test builds until its player picks Release. A new setting: nobody has
chosen it, so nothing is asked (config_new_defaults_pending). */
#ifdef HALO_UPDATE_CHANNEL
#define UPDATE_CHANNEL_DEFAULT "\"" HALO_UPDATE_CHANNEL "\""
#else
#define UPDATE_CHANNEL_DEFAULT "\"release\""
#endif

/* the Vita's own updater's default channel: the build's (build.py
--vita-update-channel: VITA_UPDATE_CHANNEL 0 stable, 1 beta, 2 nightly) */
#if defined(VITA_UPDATE_CHANNEL) && VITA_UPDATE_CHANNEL == 2
#define VITA_UPDATE_CHANNEL_DEFAULT "\"nightly\""
#elif defined(VITA_UPDATE_CHANNEL) && VITA_UPDATE_CHANNEL == 1
#define VITA_UPDATE_CHANNEL_DEFAULT "\"beta\""
#else
#define VITA_UPDATE_CHANNEL_DEFAULT "\"stable\""
#endif

/* the bots a game starts with when nobody has set mpbots.count: the
build's (build.py --vita-h3-bots for the Halo 3 program), else none */
#ifndef VITA_MPBOTS_COUNT_DEFAULT
#define VITA_MPBOTS_COUNT_DEFAULT "0"
#endif

/* A game you host starts with only you by default (the older
debug.solo_game, from Mootjuh, was the same setting: config_renamed). The
dedicated server keeps waiting for a second player: it never needs this. */
#ifdef HALO_SERVER
#define DEFAULT_START_ALONE "false"
#else
#define DEFAULT_START_ALONE "true"
#endif

/* the console builds (the original Xbox, the Xbox 360, the Wii U, the
Switch, the other ports of console_build.py) and the Steam Link, whose
defaults below stay as they were */
#if defined(HALO_CONSOLE) || defined(HALO_CONSOLE_GL_LAYER) || defined(HALO_SWITCH_CONSOLE) || \
	defined(HALO_WIIU_CONSOLE) || defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE) || \
	defined(HALO_STEAMLINK)
#define CONSOLE_DEFAULTS 1
#endif

/* Forge (game.forge) on by default on the computers since v0.9.3: FORGE in
the Multiplayer menu. The consoles and the server keep it off */
#if defined(CONSOLE_DEFAULTS) || defined(HALO_SERVER)
#define DEFAULT_FORGE "false"
#else
#define DEFAULT_FORGE "true"
#endif

/* voice chat (audio.voice_chat): push to talk by default since v0.9.3, so
that other players are heard and nothing is sent until the player holds the
talk key. "off" also hears nobody. The consoles and the server keep it off */
#if defined(CONSOLE_DEFAULTS) || defined(HALO_SERVER)
#define DEFAULT_VOICE_CHAT "\"off\""
#else
#define DEFAULT_VOICE_CHAT "\"push_to_talk\""
#endif

/* the 64-bit computers' sharper textures since v0.9.3: anisotropic
filtering at 16X and every model at full detail at any distance, which the
Xbox had neither of. On an M-series Mac at 1920x1080 neither cost anything
the frame times could show, on bgfx (Metal) or OpenGL, at b30's start or
a10's first fight. The 32-bit builds, for older computers, Android, the
consoles and the server keep the Xbox's (the Xbox preset sets them back,
Performance as well) */
#if defined(HALO_64BIT) && !defined(HALO_ANDROID) && !defined(HALO_SERVER) && !defined(CONSOLE_DEFAULTS)
#define DEFAULT_ANISOTROPIC_FILTERING "16"
#define DEFAULT_FULL_MODEL_DETAIL "true"
#else
#define DEFAULT_ANISOTROPIC_FILTERING "0"
#define DEFAULT_FULL_MODEL_DETAIL "false"
#endif

/* What draws the Chupathingy menus' Video, Audio and Network Setup and
Delta Privacy: the overlay where the build has it (the Guide's builds,
menu_screens.c), the pages of widgets elsewhere (the consoles, which show
the Xbox menus, and the dedicated server). The Vita keeps the pages of
widgets too: the overlay's main menu and pages draw pictures, whose atlas
(ui_overlay.c's ART_SIZE, 2048 x 2048 RGBA) is 16 MB of the 34 MB C heap and
16 MB more of user RAM as a texture; with it the C heap is full at the main
menu and nothing of the overlay's menus is drawn. "overlay" can still be
named in config.toml */
#if defined(HALO_GUIDE) && !defined(VITA_MENUS_WIDGETS_DEFAULT)
#define VITA_MENUS_WIDGETS_DEFAULT 1
#endif
#if defined(HALO_GUIDE) && !VITA_MENUS_WIDGETS_DEFAULT
#define DEFAULT_MENUS_ENGINE "\"overlay\""
#else
#define DEFAULT_MENUS_ENGINE "\"widgets\""
#endif

/* The particles, and the dynamic lights that light the level: the consoles
keep fewer (the Switch's particles, HALO_CONSOLE_PARTICLE_TICKS and
HALO_CONSOLE_LIGHT_LIMITS); the desktop has the Xbox's look, unlimited */
#if defined(HALO_CONSOLE_PARTICLE_LIMIT)
#define DEFAULT_PARTICLE_LIMIT HALO_CONSOLE_PARTICLE_LIMIT
#elif defined(HALO_XBOX_CONSOLE)
/* (the original Xbox's own pool, which holds no more: particles.c) */
#define DEFAULT_PARTICLE_LIMIT "1024"
#elif defined(HALO_SWITCH_CONSOLE)
#define DEFAULT_PARTICLE_LIMIT "2048"
#else
#define DEFAULT_PARTICLE_LIMIT "4096"
#endif
#ifdef HALO_CONSOLE_PARTICLE_TICKS
#define DEFAULT_PARTICLE_TICKS "true"
#else
#define DEFAULT_PARTICLE_TICKS "false"
#endif
/* objects too small to see left out (tuning.object_cull_pixels): the
Vita's port keeps Halo CE Vita's 8 pixels across; every other build draws
every one */
#ifdef HALO_VITA_CONSOLE
#define DEFAULT_OBJECT_CULL_PIXELS "8"
#else
#define DEFAULT_OBJECT_CULL_PIXELS "0"
#endif
#if defined(HALO_CONSOLE_LIGHT_LIMITS) && defined(HALO_VITA_CONSOLE)
/* the Vita's: Halo CE Vita 1.1.3's 4 lights (its Balanced) */
#define DEFAULT_DYNAMIC_LIGHT_LIMIT "4"
#define DEFAULT_SPECULAR_LIGHT_LIMIT "2"
#elif defined(HALO_CONSOLE_LIGHT_LIMITS)
#define DEFAULT_DYNAMIC_LIGHT_LIMIT "8"
#define DEFAULT_SPECULAR_LIGHT_LIMIT "2"
#else
#define DEFAULT_DYNAMIC_LIGHT_LIMIT "0"
#define DEFAULT_SPECULAR_LIGHT_LIMIT "0"
#endif

/* the lines Android and the Switch draw (port/linux/src/d3d8_gl.c; the
Switch's deko3d renderer, port/switch/guest/d3d8_dk.c): the game's own 480 on
a phone, a handheld console's own 720 on the Switch, which has no "native" */
#ifdef HALO_SWITCH_CONSOLE
#define DEFAULT_RESOLUTION_LIMIT "\"720\""
#define RESOLUTION_LIMIT_HELP \
	"How many lines the game draws. The picture is scaled up to the screen.\n" \
	"\"480\" is the game's own. \"720\", \"900\", \"1080\" or any number between\n" \
	"also work. It never goes past what the console shows: 1280x720 in\n" \
	"handheld, 1920x1080 docked. Changes at once."
#else
#define DEFAULT_RESOLUTION_LIMIT "\"480\""
#define RESOLUTION_LIMIT_HELP \
	"How many lines the game draws. The picture is scaled up to the display.\n" \
	"\"480\" is the game's own. \"720\", \"900\", \"1080\" or any number between\n" \
	"also work. \"native\" uses the display's own. It never goes past what the\n" \
	"display has. More is sharper and uses more battery. Changes at once."
#endif

/* The help of a few settings the dedicated server writes, where the game's
speaks to a player: the server's own words for them */
#ifdef HALO_SERVER
#define ONLINE_HELP \
	"Host games over the internet with invite links. false keeps the\n" \
	"server to the local network."
#define HOST_CHEATS_HELP \
	"Lets the debug telnet console (debug.telnet_console) change a PUBLIC\n" \
	"internet game while players are in it. Off by default. The sv_\n" \
	"commands are not affected."
#define HOST_CONSOLE_OBJECTS_HELP \
	"How many objects the debug telnet console may make in each game\n" \
	"(cheat_all_vehicles, object_create, ...); past it they are refused.\n" \
	"0: no limit."
#define PUBLIC_LOBBY_HELP \
	"List the server's public games in the in-game Server Browser.\n" \
	"HALO_DEDICATED_PUBLIC decides whether a game is public. false keeps\n" \
	"even public games out of the browser."
#define DATA_ROOT_HELP \
	"The data folder, which holds maps/ and playlists/. Leave it empty for\n" \
	"the working folder. Use single quotes for Windows paths, like\n" \
	"'C:\\Servers\\Halo'."
#else
#define ONLINE_HELP \
	"Host and join games over the internet with invite links. false keeps\n" \
	"you to the local network."
#define HOST_CHEATS_HELP \
	"Lets your console and cheats change a PUBLIC internet game you host\n" \
	"while others are in it. Off by default; when on, Online Games shows\n" \
	"\"Host cheats on\" for your game. LAN games, private games and games\n" \
	"with a password always allow them."
#define HOST_CONSOLE_OBJECTS_HELP \
	"How many objects your console and cheats may make in each network game\n" \
	"you host (cheat_all_vehicles, object_create, ...); past it they are\n" \
	"refused. 8 while an original Xbox plays. 0: no limit."
#define PUBLIC_LOBBY_HELP \
	"List public games in Online Games, and show others' games there."
#define DATA_ROOT_HELP \
	"The folder that holds the maps folder. Leave it empty for the working\n" \
	"folder and its assets folder. Use single quotes for Windows paths, like\n" \
	"'C:\\Games\\Halo'."
#endif

/* The settings, by section in the order the file has them (config_sections),
each section's everyday ones first. A setting's comment is its help text in
the file, and on the setup screen: short plain sentences, what it does and
what its values mean. */
static const struct config_setting config_settings[] =
{
	/* ---- display */
	{ "display.mode", _config_string, "\"\"", "HALO_DISPLAY_MODE", _environment_value, _platform_desktop,
		"How Chupathingy shows: \"fullscreen\", \"borderless\" or \"windowed\".\n"
		"Empty is " DEFAULT_DISPLAY_MODE_TEXT ".\n"
		"F11 switches between a window and the full screen." },
	/* (display.mode's, until v0.9.3: read while display.mode is empty,
	config_display_mode) */
	{ "display.fullscreen", _config_boolean, DEFAULT_FULLSCREEN, "HALO_FULLSCREEN", _environment_value,
		_platform_desktop | _platform_old,
		"Used when display.mode is empty. true starts borderless.\n"
		"false starts in a window. F11 switches." },
	{ "display.resolution", _config_string, DEFAULT_RESOLUTION, "HALO_RESOLUTION", _environment_value, _platform_desktop,
		"The resolution in fullscreen and borderless. \"native\" uses the\n"
		"display's own. Or give a size, like \"1920x1080\". The smallest is 640x480."
#ifdef HALO_STEAM_DECK
		"\nThe Steam Deck build draws 1280x800, the Deck's screen, on a TV too."
#endif
		},
	{ "display.refresh_rate", _config_real, "0.0", "HALO_REFRESH_RATE", _environment_value, _platform_desktop,
		"Fullscreen's refresh rate in Hz (the nearest the display has at the\n"
		"resolution). 0 keeps the display's own. Windows and X11 only: Wayland,\n"
		"XWayland, gamescope and the Mac keep their own." },
	{ "display.window_size", _config_string, "\"\"", "HALO_WINDOW_SIZE", _environment_value, _platform_desktop,
		"The window's size, like \"1920x1080\". The smallest is 640x480.\n"
		"Empty is 1280x960." },
	/* (display.window_size's, until v0.9.3: read while display.window_size
	is empty, config_window_size) */
	{ "display.window_scale", _config_integer, "2", "HALO_WINDOW_SCALE", _environment_value,
		_platform_desktop | _platform_old,
		"Used when display.window_size is empty. The window's size as a\n"
		"multiple of 640x480. 2 is 1280x960." },
	{ "display.resolution_scaling", _config_string, "\"native\"", "HALO_RESOLUTION_SCALING", _environment_value,
		_platform_desktop,
		"\"native\" draws at the window's resolution. \"original\" draws at\n"
		"640x480 and scales it up." },
#if defined(HALO_ANDROID) || defined(HALO_SWITCH_CONSOLE)
	{ "display.resolution_limit", _config_string, DEFAULT_RESOLUTION_LIMIT, "HALO_RESOLUTION_LIMIT", _environment_value,
		_platform_android, RESOLUTION_LIMIT_HELP },
#endif
	{ "display.screen_width", _config_integer, "0", "HALO_SCREEN_WIDTH", _environment_value, _platform_android,
		"The picture's width in columns. 0 matches the display. 640 is 4:3." },
	{ "display.vsync", _config_boolean, "true", "HALO_NO_VSYNC", _environment_set_is_false, _platform_all,
		"Wait for the display between frames (V-Sync)." },
	{ "display.max_fps", _config_integer, "0", "HALO_MAX_FPS", _environment_value, _platform_all,
		"The frame rate. 30 is the Xbox's: the game's own 30 frames a second.\n"
		"Any other draws the frames between its 30 ticks a second, blended\n"
		"(smooth motion), up to that many. 0 is the display's refresh rate with\n"
		"V-Sync, twice it without. -1 is no limit. No limit can hang some Intel\n"
		"graphics, and it heats up a phone.\n"
		"With V-Sync on, a limit under the refresh rate holds too (60 at\n"
		"120 Hz), and one at or over it is the display's rate. Under gamescope\n"
		"(the Steam Deck's Game Mode), the display's refresh rate or a whole\n"
		"fraction of it (60 at 60 Hz, or 30) keeps the frames in step with the\n"
		"display, as V-Sync does." },
	{ "display.vrr", _config_string, "\"off\"", "HALO_VRR", _environment_value, _platform_desktop,
		"For a variable refresh display (G-SYNC, FreeSync). \"on\" shows the\n"
		"frames with V-Sync and holds them 3 a second under the refresh rate\n"
		"(117 at 120 Hz; display.max_fps where it is lower), so each frame is\n"
		"shown as soon as it is ready, without tearing or V-Sync's lag. \"auto\"\n"
		"turns it on only where the system says VRR is active (gamescope, or a\n"
		"Linux desktop that has it on). \"off\" leaves the frames as they were." },
	/* (display.max_fps's since v0.9.3: read while it isn't set, and
	HALO_INTERPOLATION over both, config_interpolation) */
	{ "display.interpolation", _config_boolean, "true", "HALO_INTERPOLATION", _environment_value,
		_platform_all | _platform_old,
		"false keeps the game's own 30 frames a second. In the game, read only\n"
		"while display.max_fps isn't set: FRAME RATE 30 does the same. The\n"
		"dedicated server always reads it." },
	{ "display.lod_by_distance", _config_boolean, "true", "HALO_LOD_BY_DISTANCE", _environment_value,
		_platform_all | _platform_xbox,
		"true picks a model's detail by how far it is, so it doesn't change as\n"
		"you turn. false picks it as the Xbox does, by its depth on screen.\n"
		"Halo CE+ Xbox and Stubbs always draw as the Xbox. Changes at once." },
	{ "display.stats_log", _config_boolean, "false", "HALO_STATS_LOG", _environment_value, _platform_all,
		"A line a second in the log with the frame rate, the mode, the map, the\n"
		"renderer and the size of the 3D view, for a bug report or to compare two\n"
		"builds. Nothing is drawn and nothing is sent; off by default." },
	{ "display.anti_aliasing", _config_string, DEFAULT_ANTI_ALIASING, "HALO_ANTI_ALIASING", _environment_value,
		_platform_all,
		"Smooth jagged edges: \"off\", \"fxaa\", \"smaa\", \"ssaa2x\", \"msaa2x\",\n"
		"\"msaa4x\" or \"msaa8x\". Android has \"off\", \"fxaa\", \"msaa2x\" and\n"
		"\"msaa4x\". The default is \"msaa2x\" on 64-bit computers. It is \"off\"\n"
		"on 32-bit computers and Android." },
	{ "display.hdr", _config_boolean, "false", "HALO_HDR", _environment_value, _platform_desktop,
		"Draw the 3D view into a floating-point back buffer, which keeps what\n"
		"the game's additive effects (explosions, plasma, lights, the sun's\n"
		"glare) add past white, and tone map it before the HUD is drawn:\n"
		"display.hdr_tone_mapping brings it back to the display's range\n"
		"instead of clipping it. The glows the game draws (teleporters, light\n"
		"fixtures, energy shields, plasma bolts, the weapon's displays) go\n"
		"past white. false draws into 8 bits a channel, as the Xbox does." },
	{ "display.ray_tracing", _config_string, "\"off\"", "HALO_RAY_TRACING", _environment_value,
		_platform_desktop,
		"Ray-traced lighting (the OpenGL renderer, 64-bit Linux, a GPU with\n"
		"VK_KHR_ray_query: Vulkan beside OpenGL), traced against the level's\n"
		"and the objects' render geometry. \"off\" (the default) draws as the\n"
		"Xbox does. \"shadows\": the sun's shadows of characters, vehicles and\n"
		"props, in place of their projected ones. \"ao\": and ambient occlusion\n"
		"and reflections. Set here only until bgfx draws it (the menus have no\n"
		"row for it). Live, drawing only." },
	{ "display.ray_tracing_quality", _config_string, "\"auto\"", "HALO_RAY_TRACING_QUALITY", _environment_value,
		_platform_desktop,
		"What display.ray_tracing costs. \"high\": every pixel traced, four\n"
		"rays toward the sun and four of occlusion. \"medium\": one pixel of\n"
		"each 2x2 block a frame at 1280x800 (a different one each frame,\n"
		"brought up to full size by depth), two and two; the blocks wider in a\n"
		"larger view (3x3 at 1920x1080), so that the cost does not grow with\n"
		"the pixels. \"low\": one of each 3x3 block (4x4 at 1920x1080), one\n"
		"and one. \"auto\" (the default): medium on an integrated GPU (an\n"
		"APU), high on others. Live, drawing only." },
	{ "display.glow", _config_string, "\"off\"", "HALO_GLOW", _environment_value, _platform_all,
		"A bloom (OpenGL and bgfx). \"off\" (the default) draws as the Xbox\n"
		"does. \"on\": the lights, the self-lit surfaces, plasma and muzzle\n"
		"flashes glow, seven levels wide (past white with display.hdr, from\n"
		"display.glow_threshold without it). Live, drawing only. \"shafts\",\n"
		"retired in v0.9.3, added the sky's light streaked toward the sun\n"
		"(OpenGL): a file that has it is asked once about \"on\" where it\n"
		"drew them." },
	{ "display.glow_intensity", _config_real, "0.45", "HALO_GLOW_INTENSITY", _environment_value, _platform_all,
		"display.glow's strength, 0 to 4 (0.45, the default: subtle). Set here\n"
		"only; display.lighting's \"max\" turns the glow on." },
	{ "display.glow_threshold", _config_real, "0.6", "HALO_GLOW_THRESHOLD", _environment_value, _platform_all,
		"The brightness (linear, 1 is white) display.glow starts from." },
	{ "display.lighting_unit_floor", _config_real, "0.8", "HALO_LIGHTING_UNIT_FLOOR", _environment_value,
		_platform_desktop,
		"In a network game, the darkest display.ray_tracing may make a player,\n"
		"a vehicle or a projectile (0.5 to 1.0): the online brightness floor,\n"
		"so that nobody hides in a shadow only some machines draw." },
	{ "display.opensauce_effects", _config_boolean, "true", "HALO_OPENSAUCE_EFFECTS", _environment_value,
		_platform_all,
		"Draw the look an OpenSauce map carries (SPV3's): its post-processing\n"
		"(bloom, tone mapping, depth of field, ambient occlusion, visor and the\n"
		"rest), and its model shaders' normal and specular maps and its BSPs'\n"
		"directional lightmaps (the bgfx renderer). Only maps that have them\n"
		"change; false draws them without, for performance." },
	{ "display.opensauce_weapon_forward", _config_real, "0.0", "HALO_OPENSAUCE_WEAPON_FORWARD", _environment_value,
		_platform_all,
		"On an OpenSauce map, move your weapon and arms forward (or back, below\n"
		"0) by this many world units, -1 to 1, as OpenSauce's weapon position\n"
		"did. Only how it looks changes. 0 leaves it where the map has it." },
	{ "display.opensauce_weapon_right", _config_real, "0.0", "HALO_OPENSAUCE_WEAPON_RIGHT", _environment_value,
		_platform_all,
		"On an OpenSauce map, move your weapon and arms right (or left, below 0)\n"
		"by this many world units, -1 to 1. Only how it looks changes." },
	{ "display.opensauce_weapon_up", _config_real, "0.0", "HALO_OPENSAUCE_WEAPON_UP", _environment_value,
		_platform_all,
		"On an OpenSauce map, move your weapon and arms up (or down, below 0)\n"
		"by this many world units, -1 to 1. Only how it looks changes." },
	{ "display.opensauce_motion_blur", _config_boolean, "false", "HALO_OPENSAUCE_MOTION_BLUR", _environment_value,
		_platform_all,
		"On an OpenSauce map, blur the view as the camera moves, as OpenSauce's\n"
		"motion blur did (the OpenGL and bgfx renderers). Off at first." },
	{ "display.opensauce_motion_blur_amount", _config_real, "1.0", "HALO_OPENSAUCE_MOTION_BLUR_AMOUNT",
		_environment_value, _platform_all,
		"How strong display.opensauce_motion_blur is, 0 to 5. 1 is OpenSauce's\n"
		"own." },
	/* (the two display.opensauce_effects took the place of, until v0.9.3:
	read while it isn't set, config_opensauce_effects) */
	{ "display.opensauce_post_processing", _config_boolean, "true", "HALO_OPENSAUCE_POST_PROCESSING",
		_environment_value, _platform_desktop | _platform_old,
		"Draw the post-processing an OpenSauce map carries (SPV3's look: its\n"
		"bloom, tone mapping, depth of field, ambient occlusion, visor and the\n"
		"rest of its effects), with the OpenGL renderer. Only maps that have it\n"
		"change; false draws them without it, for performance." },
	{ "display.opensauce_shaders", _config_boolean, "true", "HALO_OPENSAUCE_SHADERS", _environment_value,
		_platform_desktop | _platform_old,
		"Draw the shader extensions an OpenSauce map's model shaders carry\n"
		"(SPV3's look: their normal maps, detail normal maps, specular maps\n"
		"and specular lighting), lit for each pixel, and their BSPs'\n"
		"directional lightmaps, with the bgfx renderer.\n"
		"Only maps that have them change; false draws them without, as the\n"
		"OpenGL renderer does. Read as a map loads." },
	{ "display.hdr_output", _config_boolean, "false", "HALO_HDR_OUTPUT", _environment_value, _platform_desktop,
		"With display.hdr, send HDR to a display that has it (the operating\n"
		"system's HDR must be on): the bgfx renderer's HDR10 swap chain, or\n"
		"on OpenGL a floating-point window (scRGB), taken up when the game\n"
		"starts. What is past white is then shown brighter than white rather\n"
		"than tone mapped down to it." },
	{ "display.hdr_tone_mapping", _config_string, "\"neutral\"", "HALO_HDR_TONE_MAPPING", _environment_value,
		_platform_desktop,
		"With display.hdr, the curve that brings what is past white into the\n"
		"display's range: \"neutral\" (the picture as drawn, with only its\n"
		"brightest parts rolled off), \"aces\" (filmic, more contrast) or\n"
		"\"reinhard\" (softer, and darker throughout)." },
	{ "display.hdr_exposure", _config_real, "1.0", "HALO_HDR_EXPOSURE", _environment_value, _platform_desktop,
		"With display.hdr, the 3D view's brightness in linear light before it\n"
		"is tone mapped, 0.25 to 4.0." },
	{ "display.hdr_paper_white", _config_integer, "0", "HALO_HDR_PAPER_WHITE", _environment_value,
		_platform_desktop,
		"With display.hdr_output: how bright the game's white (surfaces, the\n"
		"HUD, the menus) is, in nits, 80 to 500. 0 is the display's own SDR\n"
		"white (Windows' SDR brightness)." },
	{ "display.hdr_peak", _config_integer, "0", "HALO_HDR_PEAK", _environment_value, _platform_desktop,
		"With display.hdr_output: the brightest highlight, in nits, 400 to\n"
		"10000. 0 asks the display." },
	{ "display.hdr_ui_nits", _config_integer, "0", "HALO_HDR_UI_NITS", _environment_value, _platform_desktop,
		"With display.hdr_output: the HUD's and the menus' white, in nits, 80\n"
		"to 500, no brighter than the peak. 0 is the paper white's." },
	/* (config_presets_apply: the preset fills in the settings it names that
	the player has not set; display.look and tuning.preset, until v0.9.3,
	are read into it: config_retire_tuning_preset, config_renamed) */
	{ "display.preset", _config_string, DEFAULT_PRESET, "HALO_PRESET", _environment_value,
		_platform_all | _platform_xbox,
		"How the game looks and what it costs to draw. \"xbox\" is the original\n"
		"game's look. \"chupathingy\" is the best this port draws.\n"
		"\"performance\" turns the heaviest drawing down. A setting you set\n"
		"yourself keeps your value, and the menus show CUSTOM. Drawing only,\n"
		"never how the game plays (docs/settings.md lists what each sets). The\n"
		"original Xbox, the Xbox 360 and the Wii U start at \"xbox\", the Steam\n"
		"Link at \"performance\", the others at \"chupathingy\". Changes at once." },
	/* (config_lighting_apply: the level fills in the settings it names that
	the player has not set; display.preset gives it: Xbox's is "xbox") */
	{ "display.lighting", _config_string, "\"enhanced\"", "HALO_LIGHTING", _environment_value, _platform_all,
		"How the game is lit. \"xbox\" is the original game's lighting.\n"
		"\"enhanced\" adds light from shots and glowing things, and closed doors\n"
		"stop light. \"max\" adds per-pixel lighting and the glow (and on Halo 2\n"
		"levels the sun's shadows, and with bgfx the bump maps lit for each\n"
		"pixel, a larger bloom and shaded corners). The settings\n"
		"it sets stay in this file: one you set yourself keeps your value, and\n"
		"the menus show CUSTOM. The Xbox preset sets \"xbox\". Changes at once." },
	{ "display.shadow_resolution", _config_integer, DEFAULT_SHADOW_RESOLUTION, "HALO_SHADOW_RESOLUTION",
		_environment_value, _platform_all,
		"Shadow size in pixels: 128, 256, 512 or 1024. The Xbox used 128." },
	{ "display.shadow_filtering", _config_boolean, "true", "HALO_SHADOW_FILTERING", _environment_value, _platform_all,
		"Soften the edges of object shadows, as the Xbox did. false draws\n"
		"them sharp (best with a higher display.shadow_resolution). The\n"
		"rasterizer_shadows_convolution console global sets it until this\n"
		"changes." },
	{ "display.anisotropic_filtering", _config_integer, DEFAULT_ANISOTROPIC_FILTERING, "HALO_ANISOTROPIC_FILTERING",
		_environment_value, _platform_all,
		"Sharper textures seen at an angle: 0, 2, 4, 8 or 16.\n"
		"0 is off, as on the Xbox. 16 by default on the 64-bit computers." },
	{ "display.field_of_view", _config_real, "70.0", "HALO_FIELD_OF_VIEW", _environment_value, _platform_all | _platform_xbox,
		"The first-person field of view in degrees, from 50 to 120.\n"
		"The Xbox used 70." },
	{ "display.viewmodel_field_of_view", _config_real, "0.0", "HALO_VIEWMODEL_FIELD_OF_VIEW", _environment_value,
		_platform_all | _platform_xbox,
		"The weapon's field of view, from 50 to 120.\n"
		"0 uses display.field_of_view." },
	{ "display.vehicle_field_of_view", _config_real, "0.0", "HALO_VEHICLE_FIELD_OF_VIEW", _environment_value,
		_platform_all | _platform_xbox,
		"The field of view in a vehicle's seat, from 50 to 120. 0 keeps it\n"
		"as before: display.field_of_view in first person, the game's own in\n"
		"third person." },
	{ "display.reticle_scales_with_fov", _config_boolean, "true", "HALO_RETICLE_SCALES_WITH_FOV", _environment_value,
		_platform_all | _platform_xbox,
		"Size the reticle to the field of view, so it matches the weapon's\n"
		"spread on screen. It makes no difference at 70." },
	{ "display.reticle_scale", _config_real, "1.0", "HALO_RETICLE_SCALE", _environment_value, _platform_all,
		"The reticle's size, 0.5 to 2. 1 is the Xbox's." },
#if defined(HALO_HALO2)
	/* (Halo 2 mode's HUD SIZE: h2_hud.c's h2_hud_user_scale, h2_menu.c's
	Video Setup) */
	{ "display.hud_scale", _config_real, "1.0", "HALO_HUD_SCALE", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: the HUD's size, 0.5 to 2. 1 is Halo 2's own. The\n"
		"HUD size choice in Halo 2's video settings sets 1.2 (large), 1\n"
		"(medium) or 0.8 (small). Changes at once." },
	/* (Halo 2 mode's Brightness: h2_menu.c's Video Setup; no renderer reads
	it yet, so the picture is drawn as before) */
	{ "display.brightness", _config_integer, "5", "HALO_BRIGHTNESS", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: the Brightness choice in Halo 2's video settings,\n"
		"1 to 10. 5, the default, is the picture as drawn. Only kept and shown\n"
		"for now: it doesn't change the picture yet." },
#endif
	{ "display.crosshair_position", _config_string, "\"retail\"", "HALO_CROSSHAIR_POSITION", _environment_value,
		_platform_all,
		"Where the crosshair and your aim sit: \"retail\" (the middle of the\n"
		"title-safe frame, as on the Xbox) or \"lowered\" (a tenth of the\n"
		"view's height below the middle). The view moves with it, so shots\n"
		"still go where the crosshair is. Zoomed, it's in the middle." },
	{ "display.hud_safe_zone", _config_string, DEFAULT_HUD_SAFE_ZONE, "HALO_HUD_SAFE_ZONE", _environment_value,
		_platform_all | _platform_xbox,
		"How far the HUD sits from the screen's edges: \"xbox\" (48 and 36\n"
		"in, as on the Xbox), \"pc\" (8 in, as Halo PC), \"auto\" (the Xbox's\n"
		"alone, Halo PC's in split screen) or two numbers, \"24 18\" (8 to\n"
		"48 across, 8 to 36 down). As Chimera's chimera_safe_zones. Other\n"
		"than \"xbox\", each split screen view's crosshair and aim are in\n"
		"its middle." },
	{ "display.mcc_hud_safe_zone", _config_boolean, "false", "HALO_MCC_HUD_SAFE_ZONE", _environment_value,
		_platform_all,
		"Keep an MCC map's HUD in display.hud_safe_zone's frame, as a stock\n"
		"map's. false keeps MCC's own frame, nearer the edges." },
	{ "display.first_person_weapon", _config_boolean, "true", "HALO_FIRST_PERSON_WEAPON", _environment_value,
		_platform_all,
		"Draw your weapon and arms. false hides them." },
#ifndef HALO_XBOX_CONSOLE
	/* (not the original Xbox's: its build has no first_person_body.c and
	keeps the retail drawing, first_person_body.h) */
	{ "display.first_person_legs", _config_boolean, "false", "HALO_FIRST_PERSON_LEGS", _environment_value,
		_platform_all,
		"In first person, draw your own legs and lower body below the view.\n"
		"Off on maps that draw their own (SPV3)." },
#endif
	{ "display.widescreen", _config_string, "\"off\"", NULL, _environment_value, _platform_xbox,
		"Widescreen on a 16:9 TV. \"off\" keeps the 4:3 picture, as the\n"
		"original game did: the sharpest, with every pixel of the HUD and\n"
		"menus its own. \"dashboard\" follows the Xbox dashboard: with\n"
		"Widescreen set there, the game shows more to the sides and the HUD\n"
		"and menus are stretched to fit, a little softer. Read when\n"
		"Chupathingy starts." },
	{ "display.frame_rate", _config_integer, "30", NULL, _environment_value, _platform_xbox,
		"Frames a second: 30, as the original game drew, or 60. The game\n"
		"still runs 30 ticks a second. At 60 the view turns every frame and\n"
		"everything else moves as at 30. A busy scene drops to a steady 30\n"
		"until it can hold 60 again. Read when Chupathingy starts." },
	{ "display.flicker_filter", _config_integer, "5", NULL, _environment_value, _platform_xbox,
		"How much the picture is softened against flicker on an interlaced\n"
		"TV (480i), from 0 to 5. The original game used 5. Lower is sharper\n"
		"and flickers more. The H1 Performance Build uses 1. It does nothing\n"
		"at 480p. Read when Chupathingy starts." },
#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	{ "display.performance_mode", _config_boolean, "true", "HALO_PERFORMANCE_MODE", _environment_value, _platform_all,
		"Start in performance mode: the level drawn without its decals, dynamic lights, reflections and specular\n"
		"highlights, and no lens flares, for the frame rate. Hold Back and press down on the d-pad (or F9) to switch\n"
		"it in the game." },
	{ "display.performance_lines", _config_integer, "240", "HALO_PERFORMANCE_LINES", _environment_value,
		_platform_all,
		"The lines the picture is drawn with in performance mode, scaled up to the screen: 480 is the game's own,\n"
		"240 a quarter of the pixels." },
	{ "display.performance_view_distance", _config_real, "60.0", "HALO_PERFORMANCE_VIEW_DISTANCE",
		_environment_value, _platform_all,
		"How far performance mode sees, in the game's units (about 3 m): fog thickens to the distance and nothing\n"
		"is drawn beyond it, as the game does with its own thick fog, outside cutscenes. 0 sees as far as the level\n"
		"does." },
	{ "display.performance_model_detail", _config_real, "0.5", "HALO_PERFORMANCE_MODEL_DETAIL", _environment_value,
		_platform_all,
		"What performance mode multiplies a model's size on the screen by when it chooses its detail: smaller goes\n"
		"to coarser geometry sooner and leaves the smallest models out. 1 is the game's own." },
	{ "display.performance_object_transparents", _config_boolean, "false", "HALO_PERFORMANCE_OBJECT_TRANSPARENTS",
		_environment_value, _platform_all,
		"Whether performance mode draws the transparent parts of the level's objects, as glass and glows." },
	{ "display.performance_sky", _config_boolean, "false", "HALO_PERFORMANCE_SKY", _environment_value, _platform_all,
		"Whether performance mode draws the sky, outside cutscenes: without it the fog's color fills in." },
	{ "display.performance_decoration_distance", _config_real, "1.0", "HALO_PERFORMANCE_DECORATION_DISTANCE",
		_environment_value, _platform_all,
		"How far performance mode draws scenery nothing can touch, as plants, in the game's units, outside cutscenes. "
		"0 draws it as far as everything else." },
	{ "display.performance_hud_frames", _config_boolean, "false", "HALO_PERFORMANCE_HUD_FRAMES", _environment_value,
		_platform_all,
		"Whether performance mode draws the HUD's frames and backgrounds, its static pictures." },
	{ "display.performance_online_cuts", _config_boolean, "false", "HALO_PERFORMANCE_ONLINE_CUTS", _environment_value,
		_platform_all,
		"Whether performance mode also leaves out the objects' transparent parts and the plants in network games.\n"
		"Off, they are drawn in network games, so you see the same cover as everyone else." },
#endif
	{ "display.menus", _config_string, "\"chupathingy\"", "HALO_MENUS", _environment_value, _platform_all,
		"Which menus to use: \"chupathingy\" or \"xbox\".\n"
		"Put your own menus in a menus folder next to config.toml.\n"
		"Restart Chupathingy after a change." },
	{ "display.menus_engine", _config_string, DEFAULT_MENUS_ENGINE, "HALO_MENUS_ENGINE", _environment_value, _platform_all,
		"What draws the Chupathingy menus' Video, Audio and Network Setup and\n"
		"Delta Privacy: \"overlay\" (the Delta Guide's, drawn at the window's\n"
		"resolution) or \"widgets\" (Halo's menu engine, the older pages). A\n"
		"change shows the next time one of them opens." },
	{ "display.duct_tape_logo", _config_boolean, "false", "HALO_DUCT_TAPE_LOGO", _environment_value, _platform_all,
		"Tape over the main menu's logo, in the Chupathingy menus. A certain\n"
		"code on the main menu changes it." },
	{ "display.theme", _config_string, "\"blue\"", "HALO_THEME", _environment_value, _platform_all,
		"The colors of the Delta Guide and the setup screen: \"blue\" (Halo\n"
		"Blue), \"green\" (Dashboard Green), \"orange\" (Visor Orange),\n"
		"\"live\" (Live Orange) or \"red\" (Chupathingy Red). A change\n"
		"shows at once." },
	{ "display.high_res_text", _config_boolean, "true", "HALO_HIGH_RES_TEXT", _environment_value, _platform_all,
		"Draw the text and titles of the menus and the HUD with sharp,\n"
		"high-res fonts." },
#ifndef HALO_CONSOLE_NO_TEXT_FIELDS
	{ "display.high_res_text_fields", _config_boolean, "true", "HALO_HIGH_RES_TEXT_FIELDS", _environment_value,
		_platform_all,
		"With display.high_res_text: draw each letter from a distance field,\n"
		"sharp at any size and any resolution. false draws the letters as\n"
		"pictures made for the window's size, as before." },
#endif
	{ "display.console_style", _config_string, "\"dropdown\"", "HALO_CONSOLE_STYLE", _environment_value, _platform_all,
		"How the console (the ~ key) looks: \"dropdown\", a panel that slides\n"
		"down from the top with its scrollback (PgUp, PgDn, the wheel), or\n"
		"\"classic\", the Xbox's lines at the bottom of the screen." },
	{ "display.console_height", _config_real, "0.45", "HALO_CONSOLE_HEIGHT", _environment_value, _platform_all,
		"How much of the screen the drop-down console covers, 0.2 to 0.9." },
	{ "display.title_font", _config_string, "\"classic\"", "HALO_TITLE_FONT", _environment_value, _platform_all,
		"The font of the menus' titles. \"classic\" looks like Halo's own titles.\n"
		"\"cyborg\" uses the same font as the menu text. \"halo\" draws the\n"
		"titles of Halo's own screens in Halo's own lettering, made from your\n"
		"own ui.map (nothing is saved or shared); our screens, such as\n"
		"SETTINGS and DELTA PROFILE, keep the classic titles. A change shows\n"
		"at once.\n"
		"The consoles have \"classic\" only." },
	{ "display.high_res_hud", _config_boolean, "true", "HALO_HIGH_RES_HUD", _environment_value, _platform_all,
		"Draw the HUD from the high-res assets." },
	{ "display.high_res_font", _config_string, "\"\"", "HALO_HIGH_RES_FONT", _environment_value, _platform_all,
		"A font file (.ttf or .otf) for the high-res text and Online Games.\n"
		"A name alone means a file in data/fonts next to the maps folder.\n"
		"Leave it empty for the built-in fonts." },
	{ "display.high_res_font_large", _config_string, "\"\"", "HALO_HIGH_RES_FONT_LARGE", _environment_value,
		_platform_all,
		"A font file for the large text only. It works like\n"
		"display.high_res_font. Leave it empty to use that one." },
	{ "display.skip_intro", _config_boolean, "false", "HALO_SKIP_INTRO", _environment_set_is_true, _platform_all,
		"Skip the intro movie and go straight to the main menu." },
	{ "display.player_names", _config_string, "\"none\"", "HALO_PLAYER_NAMES", _environment_value, _platform_all,
		"In multiplayer, whose names show above their heads: \"all\",\n"
		"\"allies\", \"enemies\" or \"none\". Only where the host allows it\n"
		"(network.allow_player_names); elsewhere a name shows only on the player\n"
		"you aim at, as on the Xbox." },
	{ "display.player_name_scale", _config_real, "1.0", "HALO_PLAYER_NAME_SCALE", _environment_value, _platform_all,
		"The size of player names, from 0.25 to 4." },
	{ "display.match_timer", _config_string, "\"off\"", "HALO_MATCH_TIMER", _environment_value, _platform_all | _platform_xbox,
		"A multiplayer game's clock on screen: \"off\", \"remaining\" (the time\n"
		"left, or the time played in a game with no time limit) or \"elapsed\"\n"
		"(the time played). An older true is \"remaining\", false is \"off\"." },
	{ "display.match_timer_position", _config_string, "\"top\"", "HALO_MATCH_TIMER_POSITION", _environment_value,
		_platform_all | _platform_xbox,
		"Where display.match_timer draws the clock: \"top\" (centered at the top\n"
		"of the view) or \"bottom_right\" (the view's bottom right corner)." },
	{ "display.powerup_timers", _config_boolean, "false", "HALO_POWERUP_TIMERS", _environment_value, _platform_all | _platform_xbox,
		"Show the seconds left on your active camouflage, overshield and\n"
		"full spectrum vision." },
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_GAME_REPORTS)
	{ "display.medals", _config_boolean, "false", "HALO_MEDALS", _environment_value, _platform_all | _platform_xbox,
		"Show your medals on the HUD as you earn them in multiplayer (Double\n"
		"Kill, Killing Spree): their icons in a row on the left, or their\n"
		"names on a build without the icons. Off by default, as Halo shows\n"
		"none. Your medals are counted in your service record either way." },
#endif
	{ "display.follow_camera", _config_string, "\"off\"", "HALO_FOLLOW_CAMERA", _environment_value,
		_platform_all | _platform_xbox,
		"After you die, watch a living player's view, where the host allows it\n"
		"(network.allow_follow_camera). \"long_waits\" does it only during a\n"
		"long respawn wait, \"always\" every time, and \"off\" never, as on the\n"
		"Xbox. LB and RB, or Q and E, switch players." },
	{ "display.follow_camera_after", _config_real, "5.0", "HALO_FOLLOW_CAMERA_AFTER", _environment_value,
		_platform_all | _platform_xbox,
		"For \"long_waits\": a respawn wait longer than this many seconds is a\n"
		"long one. It counts from when the death camera is done." },
	{ "display.death_camera", _config_string, "\"xbox\"", "HALO_DEATH_CAMERA", _environment_value, _platform_all,
		"After you die in multiplayer: \"xbox\" (the default) moves the camera\n"
		"on to other players after a while, as on the Xbox. \"body\" keeps it\n"
		"on your body until you respawn." },
	{ "display.auto_scoreboard", _config_string, "\"off\"", "HALO_AUTO_SCOREBOARD", _environment_value, _platform_all,
		"Show the multiplayer scoreboard without holding its button: \"dead\"\n"
		"while you wait to respawn, \"always\" all game long. \"off\" (the\n"
		"default) shows it only while the button is held, as on the Xbox." },
	{ "display.simple_colors", _config_boolean, "false", "HALO_SIMPLE_COLORS", _environment_value, _platform_all,
		"In multiplayer games without teams, draw every other player red, so\n"
		"you can tell them apart at a glance. Your own color and team games\n"
		"stay as they are. Off by default." },
	{ "display.scoreboard_team_layout", _config_string, "\"teams\"", "HALO_SCOREBOARD_TEAM_LAYOUT", _environment_value,
		_platform_all | _platform_xbox,
		"A team game's scoreboard. \"teams\" gives each team a column.\n"
		"\"score\" lists everyone in order of score." },
	{ "display.scoreboard_background", _config_boolean, "true", "HALO_SCOREBOARD_BACKGROUND", _environment_value,
		_platform_all | _platform_xbox,
		"Draw a panel behind the multiplayer scoreboard." },
	{ "display.scoreboard_background_color", _config_string, "\"16, 16, 16, 150\"", "HALO_SCOREBOARD_BACKGROUND_COLOR",
		_environment_value, _platform_all | _platform_xbox,
		"The scoreboard panel's color, as \"red, green, blue, alpha\".\n"
		"Each is 0 to 255." },
	{ "display.scoreboard_icons", _config_boolean, "true", "HALO_SCOREBOARD_ICONS", _environment_value,
		_platform_all | _platform_xbox,
		"Show the scoreboard's icons: platform logos and the Delta mark of\n"
		"verified players. false shows just names and scores." },
	{ "display.scoreboard_platforms", _config_string, "\"auto\"", "HALO_SCOREBOARD_PLATFORMS", _environment_value,
		_platform_all,
		"Show each Chupathingy player's platform logo on the scoreboard,\n"
		"and \"Legacy\" by players without Delta (with the Chupathingy menus).\n"
		"\"auto\" shows them only with the Chupathingy menus. \"on\" always\n"
		"shows them, and \"off\" never does. With scoreboard_icons = false\n"
		"there are no logos, whatever this says." },
	{ "display.ping_meter", _config_boolean, "false", "HALO_PING_METER", _environment_value,
		_platform_all | _platform_console_gl,
		"Show your ping at the top right in a network game, with \"Connection\n"
		"problem\" when the host goes quiet. The host sees its slowest player's." },
	{ "display.net_info", _config_boolean, "false", "HALO_NET_INFO", _environment_value,
		_platform_all | _platform_console_gl,
		"Show network info under the ping in a network game: the host's\n"
		"updates lost, your game traffic up and down, and your NAT type." },
	{ "display.show_quit_players", _config_boolean, "true", "HALO_SHOW_QUIT_PLAYERS", _environment_value,
		_platform_all | _platform_xbox,
		"Keep players who quit on the multiplayer scoreboard." },
	{ "display.loading_screen", _config_boolean, "true", "HALO_LOADING_SCREEN", _environment_value,
		_platform_all,
		"Hold the loading screen up for a while when a level loads, the way\n"
		"the Xbox's disc did. The next two settings say how long. false loads\n"
		"every level as fast as it can." },
	{ "display.loading_screen_campaign_seconds", _config_real, "0.0", "HALO_LOADING_SCREEN_CAMPAIGN_SECONDS",
		_environment_value, _platform_all,
		"The shortest time the loading screen stays up for a campaign level\n"
		"on this machine, in seconds, up to 30. Split screen co-op counts.\n"
		"0 means no wait. A longer load shows for as long as it takes." },
	{ "display.loading_screen_multiplayer_seconds", _config_real, "4.0", "HALO_LOADING_SCREEN_MULTIPLAYER_SECONDS",
		_environment_value, _platform_all,
		"The same for every other game, up to 5: split screen multiplayer,\n"
		"system link, online and network co-op. The network waits while the\n"
		"loading screen is up." },
#ifdef HALO_SHADER_PREP
	{ "display.prepare_shaders", _config_boolean, "true", "HALO_PREPARE_SHADERS", _environment_value, _platform_all,
		"Make a map's shaders while its loading screen is up, so that the game\n"
		"does not stop to make one in the middle of play. The loading screen\n"
		"waits up to 5 seconds for them; the rest are made as you play. The\n"
		"stock maps' list comes with the game, and any other map's is kept\n"
		"from its first time. false makes each one when it is first drawn;\n"
		"the map's list is still kept, ready for when this is on." },
#endif
	{ "display.lobby", _config_boolean, "true", "HALO_LOBBY", _environment_value, _platform_all,
		"The game lobby of the Chupathingy menus: the players with their\n"
		"teams and READY, the map and the host's menu, for a game you host\n"
		"or joined, for dedicated servers and for split screen. false: the\n"
		"Xbox's System Link and split screen screens, as the Xbox menus have\n"
		"them." },
	{ "network.lobby_start", _config_string, "\"button\"", "HALO_NET_LOBBY_START", _environment_value, _platform_all,
		"In the game lobby of a game you host: \"button\" (the default) holds\n"
		"the countdown until you choose START GAME; \"auto\" lets it run by\n"
		"itself once enough players are in, as the Xbox's lobby does." },
/* (the join screen is the game list's: browser_screen.c) */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_LOADING_PICTURE)
	{ "display.join_screen", _config_boolean, "true", "HALO_JOIN_SCREEN", _environment_value, _platform_all,
		"Show the loading screen while a game is joined or its map downloads,\n"
		"with what is going on and B to cancel. false: a small panel over the\n"
		"game list." },
#endif
#ifndef HALO_CONSOLE_NO_LOADING_PICTURE
	{ "display.xbox_loading_picture", _config_boolean, "true", "HALO_XBOX_LOADING_PICTURE", _environment_value,
		_platform_all,
		"true: the loading screen shows the Xbox's own picture, xbox_loading.tga\n"
		"in your maps folder (a PAL disc's loading.tga works too), and Chupathingy's\n"
		"when there is none (a manual install without the disc's file). false:\n"
		"always Chupathingy's." },
#endif
	{ "display.pause_change_teams", _config_boolean, "true", "HALO_PAUSE_CHANGE_TEAMS", _environment_value,
		_platform_all,
		"Show CHANGE TEAMS in the pause menu of a team game." },
#ifndef HALO_CONSOLE_NO_CONTROLS
	{ "display.pause_controls", _config_boolean, "true", "HALO_PAUSE_CONTROLS", _environment_value, _platform_all,
		"Show CONTROLS in the pause menu." },
#endif
	{ "display.delta_profile", _config_boolean, "true", "HALO_DELTA_PROFILE", _environment_value, _platform_all,
		"Show Delta Profile in the menus and Online Games." },
#ifdef HALO_GAME_BROWSER
	{ "display.online_games_view", _config_string, "\"public\"", "HALO_ONLINE_GAMES_VIEW", _environment_value,
		_platform_all,
		"The list Online Games opens on (LB and RB switch): \"all\",\n"
		"\"public\" (Chupathingy and players' public games, no OpenCE\n"
		"dedicated servers), \"chupathingy\" or \"opence\" (OpenCE's\n"
		"dedicated servers)." },
	{ "display.opence_empty_servers", _config_string, "\"folded\"", "HALO_OPENCE_EMPTY_SERVERS", _environment_value,
		_platform_all,
		"Empty OpenCE dedicated servers in Online Games' ALL and LEGACY lists:\n"
		"\"folded\" puts them in one row at the end (A opens it), \"shown\"\n"
		"lists each one." },
#endif
	{ "display.profile_names", _config_boolean, "true", "HALO_PROFILE_NAMES", _environment_value, _platform_all,
		"In Delta games, show players by their shared Delta profile name." },
	{ "display.verified_mark", _config_boolean, "true", "HALO_VERIFIED_MARK", _environment_value, _platform_all,
		"In Delta games, show a small Delta mark on the scoreboard, beside the\n"
		"names of players whose Delta profile is proven. Other players' names\n"
		"never start with @ or a Delta then." },
	{ "display.developer_flames", _config_boolean, "true", "HALO_DEVELOPER_FLAMES", _environment_value, _platform_all,
		"In Delta games, a flame on the helmets of verified Chupathingy testers\n"
		"(blue), developers (red) and the project lead (white). Looks only." },
	{ "display.server_messages", _config_boolean, "true", "HALO_SERVER_MESSAGES", _environment_value, _platform_all | _platform_xbox,
		"Show the banner for a Delta server's warnings and notices." },
	{ "display.server_message_text_color", _config_string, "\"\"", "HALO_SERVER_MESSAGE_TEXT_COLOR",
		_environment_value, _platform_all,
		"The banner's text color, as \"#RRGGBB\" or \"#RRGGBBAA\".\n"
		"Leave it empty for the default." },
	{ "display.server_message_border_color", _config_string, "\"\"", "HALO_SERVER_MESSAGE_BORDER_COLOR",
		_environment_value, _platform_all,
		"The banner's outline color, as \"#RRGGBB\" or \"#RRGGBBAA\".\n"
		"Leave it empty for the default." },
	{ "display.server_message_background_color", _config_string, "\"\"", "HALO_SERVER_MESSAGE_BACKGROUND_COLOR",
		_environment_value, _platform_all,
		"The banner's background color, as \"#RRGGBB\" or \"#RRGGBBAA\".\n"
		"Leave it empty for the default." },
	{ "display.version_watermark", _config_boolean, "false", "HALO_VERSION_WATERMARK", _environment_value,
		_platform_all | _platform_xbox,
		"Show the build's version in the bottom right corner while playing." },
	{ "display.direct_camera", _config_boolean, "true", "HALO_DIRECT_CAMERA", _environment_value, _platform_all | _platform_xbox,
		"In first person, turn the view in the same frame that the mouse,\n"
		"a stick or touch moves it." },
	{ "display.far_clip_distance", _config_real, "1024.0", "HALO_FAR_CLIP_DISTANCE", _environment_value, _platform_all,
		"How far the world is drawn, up to 10000. The Xbox used 1024." },
	{ "display.custom_edition_far_clip", _config_boolean, "true", "HALO_CUSTOM_EDITION_FAR_CLIP", _environment_value,
		_platform_all,
		"Draw Custom Edition and HaloMD maps to 2250, as Chimera does.\n"
		"Off keeps 1024, as Halo PC did. The Xbox's maps keep theirs." },
	{ "display.full_model_detail", _config_boolean, DEFAULT_FULL_MODEL_DETAIL, "HALO_FULL_MODEL_DETAIL",
		_environment_value, _platform_all,
		"Draw every model at full detail at any distance. On by default on the\n"
		"64-bit computers; the Xbox lowered the detail with distance." },
#ifdef HALO_CONSOLE_HANDHELD_DETAIL
	/* (halo_console_features.h; the Vita's defaults are Halo CE Vita 1.1.3's
	Balanced: Medium models, no object shadows) */
#ifdef HALO_VITA_CONSOLE
#define HANDHELD_MODEL_DETAIL_DEFAULT "0.75"
#define HANDHELD_OBJECT_SHADOWS_DEFAULT "false"
#else
#define HANDHELD_MODEL_DETAIL_DEFAULT "1.0"
#define HANDHELD_OBJECT_SHADOWS_DEFAULT "true"
#endif
	{ "display.model_detail", _config_real, HANDHELD_MODEL_DETAIL_DEFAULT, "HALO_MODEL_DETAIL", _environment_value,
		_platform_all,
		"How detailed characters and vehicles are drawn: what a model's size on\n"
		"the screen counts as when its level of detail is chosen. 1 is the\n"
		"game's own (High), 0.75 Medium, 0.5 Low. Models are never left out\n"
		"for it. Changes at once." },
	{ "display.object_shadows", _config_boolean, HANDHELD_OBJECT_SHADOWS_DEFAULT, "HALO_OBJECT_SHADOWS",
		_environment_value, _platform_all,
		"Draw the shadows characters, vehicles and objects cast on the level.\n"
		"Changes at once." },
#endif
	{ "display.per_pixel_lighting", _config_boolean, "false", "HALO_PER_PIXEL_LIGHTING", _environment_value,
		_platform_all,
		"Light models for each pixel instead of each vertex." },
	{ "display.light_effects", _config_string, "\"auto\"", "HALO_LIGHT_EFFECTS", _environment_value,
		_platform_all,
		"Light from projectiles, muzzle flashes, glowing emitters and held\n"
		"weapons, with soft falloff, and blocked by walls. \"high\" is all of\n"
		"it, \"low\" only the shots and muzzle flashes, \"off\" the game's own\n"
		"lighting, as on the Xbox. \"auto\" is \"high\", or \"off\" on a software\n"
		"renderer. It changes only what is drawn. Players are lit by a shot's\n"
		"own light as on the Xbox, and by the added glows at a third of\n"
		"their strength. Based on chester's dynamic lighting in GulchCE." },
	{ "display.camo_weapon_fix", _config_boolean, "false", "HALO_CAMO_WEAPON_FIX", _environment_value,
		_platform_all,
		"true: your camouflaged first-person weapon is drawn in front of walls.\n"
		"false (the default): walls close by cut it away, as on the Xbox.\n"
		"Drawing only. Based on work by goatbutt and the OpenH1 team." },
	{ "display.shield_look", _config_string, "\"classic\"", "HALO_SHIELD_LOOK", _environment_value, _platform_all,
		"How players' stock energy shields are drawn: \"classic\" (the default)\n"
		"as on the Xbox, or \"enhanced\", with arcs while a shield is down and\n"
		"a flare as it recharges. A map's own custom shields are kept. In a\n"
		"network game only if the host allows it (network.allow_shield_look).\n"
		"Drawing only. Based on work by chester (OpenCE)." },
	{ "display.doors_block_light", _config_boolean, "true", "HALO_DOORS_BLOCK_LIGHT", _environment_value,
		_platform_all,
		"A closed door stops a light behind it from lighting your side, such as\n"
		"a plasma bolt in the next room. false lets the light through, as on\n"
		"the Xbox." },
	{ "display.plasma_sparks", _config_boolean, "false", "HALO_PLASMA_SPARKS", _environment_value,
		_platform_all,
		"The blue sparks off a live plasma grenade, which the Xbox never drew\n"
		"(at 30 frames a second they end before they are drawn). false: as on\n"
		"the Xbox, at any frame rate. Thanks to ugoboom for the idea." },
#ifdef HALO_PORT_RAGDOLLS
	/* (port/linux/game/ragdolls.c; Video Setup's RAGDOLLS. Live) */
	{ "display.ragdolls", _config_boolean, "false", "HALO_RAGDOLLS", _environment_value, _platform_desktop,
		"true: a character killed plays its death animation and falls limp\n"
		"partway through it, as in Halo 2 and 3 (one thrown into the air by an\n"
		"explosion, a melee blow or a vehicle's hit flies in its airborne\n"
		"death animation and goes limp where it lands), and comes to rest\n"
		"where it lands (Jolt Physics). false (the\n"
		"default): its death animation, as on the Xbox. Drawing only: the\n"
		"body, hit boxes, saved games and the network are as before. The idea\n"
		"is from jojoxdk's Halo 1 MCC Box3D Physics Mod." },
#endif
	{ "display.particle_limit", _config_integer, DEFAULT_PARTICLE_LIMIT, "HALO_PARTICLE_LIMIT", _environment_value,
		_platform_all | _platform_xbox,
		"The most particles alive at once: sparks, smoke, casings and debris.\n"
		"When it is full, the oldest goes to make room for a new one. The Xbox's\n"
		"limit was 1024. 0 uses the port's own 8192, which a 64-player firefight\n"
		"fills. Every particle costs CPU and GPU time. The default is 2048 on the\n"
		"Switch, 1024 (its most) on the original Xbox and 4096 elsewhere. A\n"
		"network game never goes under 1024. Changes at once." },
	{ "display.particle_ticks", _config_boolean, DEFAULT_PARTICLE_TICKS, "HALO_PARTICLE_TICKS", _environment_value,
		_platform_all,
		"Move the particles that are not attached to an object once a 30 Hz\n"
		"tick, as on the Xbox, and draw them smoothly between ticks. That saves\n"
		"two in three of their collision tests at 60 frames a second, and more\n"
		"at 120. false moves them every frame, which is smoother at high\n"
		"refresh rates. The default is false on the desktop and true on the\n"
		"consoles. Takes effect at the next map." },
	{ "display.dynamic_light_limit", _config_integer, DEFAULT_DYNAMIC_LIGHT_LIMIT, "HALO_DYNAMIC_LIGHT_LIMIT",
		_environment_value, _platform_all | _platform_xbox,
		"The most dynamic lights that light the level at once, like muzzle\n"
		"flashes, plasma and explosions. The biggest on screen light the walls\n"
		"and floor. The rest light only the objects near them. 0 means no limit,\n"
		"as on the Xbox. Each light redraws the level it reaches twice, and in a\n"
		"big firefight that is most of the GPU's time. The default is 0 on the\n"
		"desktop, 8 on the consoles and 4 on the Vita. A network game never goes under 8.\n"
		"Changes at once." },
	{ "display.specular_light_limit", _config_integer, DEFAULT_SPECULAR_LIGHT_LIMIT, "HALO_SPECULAR_LIGHT_LIMIT",
		_environment_value, _platform_all | _platform_xbox,
		"Of those lights, the most that also add their shine to metal and wet\n"
		"floors. The first-person weapon's go first, then the biggest on screen.\n"
		"The others still light the level, without the shine. 0 means no limit,\n"
		"as on the Xbox. Near lights' shine is the costliest pass in a firefight.\n"
		"The default is 0 on the desktop, and 2 on the consoles. A network game\n"
		"never goes under 2. Changes at once." },
	{ "display.texture_decode", _config_string, "\"auto\"", "HALO_TEXTURE_DECODE", _environment_value,
		_platform_android,
		"Where compressed textures are unpacked: \"gpu\" or \"cpu\". \"cpu\"\n"
		"uses more memory. \"auto\" picks \"cpu\" on Adreno graphics and \"gpu\"\n"
		"on others." },
#ifdef HALO_SWITCH_CONSOLE
	/* the Switch's (port/switch): read by the deko3d renderer in the guest
	(port/switch/guest/d3d8_dk.c) and by the host from config.toml itself */
	{ "display.big_sprite_limit", _config_integer, "8", "HALO_BIG_SPRITE_LIMIT", _environment_value, _platform_android,
		"The most big sprites drawn in a frame. A big sprite covers more than\n"
		"half the view, so each is a layer over most of the screen. The Xbox's\n"
		"limit is 11. The Halo level's falls have 11 sheets of mist.\n"
		"Changes at once." },
	{ "display.dynamic_resolution", _config_boolean, "false", "HALO_DYNAMIC_RESOLUTION", _environment_value,
		_platform_android,
		"Draw one step lower when the GPU would keep the game under 55 frames a\n"
		"second for half a second: 1080 to 900, 900 to 720, 720 to 480, and\n"
		"never lower. Go back up once a frame fits in 90% of a 60 Hz frame for\n"
		"a second. Changes at once." },
#endif
#ifdef HALO_VITA_CONSOLE
	/* the Vita's (warthog-vita): read by its renderer and its input
	(port/vita in its port), which show them on its own rows. The defaults
	are Halo CE Vita's, the console's own port before this one */
	{ "display.resolution_limit", _config_string, "\"480\"", "HALO_RESOLUTION_LIMIT", _environment_value,
		_platform_desktop,
		"How many lines the game draws: \"480\", the Xbox's, or \"544\", the\n"
		"Vita's screen. Either fills the screen. Changes at once." },
	{ "display.dynamic_resolution", _config_boolean, "true", "HALO_DYNAMIC_RESOLUTION", _environment_value,
		_platform_desktop,
		"Draw fewer pixels while the graphics chip can't finish a frame in time\n"
		"for 30 a second, down to 62.5% of the lines and columns, and more again\n"
		"once it can. The menus and the HUD stay sharp. Changes at once." },
	{ "input.touch_controls", _config_string, "\"on\"", "HALO_TOUCH_CONTROLS", _environment_value, _platform_desktop,
		"The touch screen's and the rear touch pad's buttons: \"on\" or \"off\"." },
	{ "input.rear_touch_guard", _config_string, "\"normal\"", "HALO_TOUCH_REAR_GUARD", _environment_value,
		_platform_desktop,
		"How much of the rear touch pad's edges a press must stay off to count,\n"
		"so that the hands holding the Vita don't press its buttons: \"off\",\n"
		"\"light\", \"normal\" or \"strong\"." },
	{ "input.touch_top_left", _config_string, "\"off\"", "HALO_TOUCH_TOP_LEFT", _environment_value, _platform_desktop,
		"What touching the screen's top left corner presses in a game, an Xbox\n"
		"controller's button: \"a\", \"b\", \"x\", \"y\", \"black\", \"white\", \"lt\",\n"
		"\"rt\", \"ls\" or \"rs\" (the sticks' clicks), \"back\" or \"off\"." },
	{ "input.touch_top_right", _config_string, "\"off\"", "HALO_TOUCH_TOP_RIGHT", _environment_value,
		_platform_desktop, "The same for its top right corner." },
	{ "input.touch_left_edge", _config_string, "\"off\"", "HALO_TOUCH_LEFT_EDGE", _environment_value,
		_platform_desktop, "The same for its left edge." },
	{ "input.touch_right_edge", _config_string, "\"off\"", "HALO_TOUCH_RIGHT_EDGE", _environment_value,
		_platform_desktop, "The same for its right edge." },
	{ "input.touch_rear_left", _config_string, "\"off\"", "HALO_TOUCH_REAR_LEFT", _environment_value,
		_platform_desktop, "The same for the rear touch pad's left half." },
	{ "input.touch_rear_right", _config_string, "\"off\"", "HALO_TOUCH_REAR_RIGHT", _environment_value,
		_platform_desktop, "The same for the rear touch pad's right half." },
	{ "input.paired_controllers", _config_string, "\"first\"", "HALO_PAIRED_CONTROLLERS", _environment_value,
		_platform_desktop,
		"Who plays with a controller paired with the Vita: \"first\", the first\n"
		"player, with the Vita's own buttons, or \"own\", a player of its own for\n"
		"split screen and co-op: the first one Player 2's, the next Player 3's (on\n"
		"a PS TV the first is Player 1's)." },
	{ "input.gyro_aim", _config_string, "\"false\"", "HALO_GYRO_AIM", _environment_value, _platform_desktop,
		"Aim by turning the Vita: \"true\" always, \"zoom\" only while zoomed in\n"
		"with a scope, \"hold\" only while input.gyro_button is held (which\n"
		"then does nothing else in play), \"false\" never. Changes at once." },
	{ "input.gyro_button", _config_string, "\"l\"", "HALO_GYRO_BUTTON", _environment_value, _platform_desktop,
		"The button input.gyro_aim \"hold\" aims with while it is held: \"cross\",\n"
		"\"circle\", \"square\", \"triangle\", \"l\", \"r\", \"up\", \"down\",\n"
		"\"left\", \"right\" (the D-pad) or \"select\"." },
	{ "input.gyro_horizontal_axis", _config_string, "\"yaw\"", "HALO_GYRO_TURN", _environment_value,
		_platform_desktop,
		"What turns the view left and right: \"yaw\", turning the Vita, or\n"
		"\"roll\", tilting it like a steering wheel." },
	{ "input.gyro_aim_assist", _config_boolean, "true", "HALO_GYRO_ASSIST", _environment_value, _platform_desktop,
		"The stick's aim assist while the gyroscope aims. With false, no aim\n"
		"assist at all while input.gyro_aim is on." },
	{ "input.gyro_sensitivity_horizontal", _config_real, "1.0", "HALO_GYRO_SENSITIVITY_HORIZONTAL",
		_environment_value, _platform_desktop,
		"How far the view turns with the Vita, when input.gyro_aim is on. 1\n"
		"turns the view as far as the Vita turns. From 0.25 to 10." },
	{ "input.gyro_invert_vertical", _config_boolean, "false", "HALO_GYRO_INVERT_VERTICAL",
		_environment_value, _platform_desktop,
		"Invert the gyroscope's up and down. With true, tilting the Vita up\n"
		"looks down. The stick's invert is separate." },
	{ "input.stick_centre", _config_string, "\"halo2_3\"", "HALO_STICK_CENTRE", _environment_value, _platform_desktop,
		"Where a stick rests: \"auto\" learns it while the stick lies still and\n"
		"measures from there (a worn stick rests off its middle, and would walk\n"
		"or turn by itself); \"off\" takes the middle; \"halo2_3\" learns it in\n"
		"Halo 2 and Halo 3 and takes the middle in Halo. Changes at once." },
	{ "input.stick_dead_zone", _config_string, "\"xbox\"", "XV_DEADZONE", _environment_value, _platform_desktop,
		"How far a stick is pushed before the game moves: \"xbox\" is the game's\n"
		"own (27% of the way), \"small\" 12% and \"medium\" 20%; \"5\", \"10\" or\n"
		"\"15\" add that much to the Xbox's, for a stick that drifts." },
	{ "input.look_sensitivity", _config_integer, "100", "XV_LOOK_SENS", _environment_value, _platform_desktop,
		"How far the look stick counts as pushed, in percent: 50 to 200. The\n"
		"game's own LOOK SENSITIVITY sets its top speed." },
	{ "input.invert_look", _config_boolean, "false", "XV_INVERT_Y", _environment_value, _platform_desktop,
		"Reverse the look stick's up and down, on top of the game's own setting." },
	{ "input.crouch_toggle", _config_boolean, "true", "HALO_CROUCH_TOGGLE", _environment_value, _platform_desktop,
		"Crouch: true, a press crouches and the next one stands; false, crouch\n"
		"while the button is held." },
	{ "input.paired_layout", _config_string, "\"original\"", "HALO_PAIRED_LAYOUT", _environment_value,
		_platform_desktop,
		"A paired controller in Halo 2 and Halo 3: \"original\", the Xbox\n"
		"controller button for button (L1 and R1 the bumpers, L2 and R2 the\n"
		"triggers, L3 and R3 crouch and zoom), or \"vita\", as the Vita's own\n"
		"buttons. Halo plays it as the Vita's buttons either way." },
	{ "vita_buttons_halo2.preset", _config_string, "\"vita\"", "HALO_VITA_BUTTONS_HALO2", _environment_value,
		_platform_desktop,
		"Halo 2's buttons on the Vita: \"vita\" (Halo's places: Square reloads,\n"
		"the D-pad zooms, crouches, switches grenades and lights the flashlight),\n"
		"\"rear_touch\" (the same, and the rear touch pad crouches and zooms) or\n"
		"\"jumper\" (L jumps, Cross throws the grenade)." },
	{ "vita_buttons_halo2.jump", _config_string, "\"default\"", "HALO_VITA_HALO2_A", _environment_value, _platform_desktop,
		"The Vita button of each action in Halo 2, in play: \"cross\", \"circle\",\n"
		"\"square\", \"triangle\", \"l\", \"r\", \"up\", \"down\", \"left\", \"right\" (the\n"
		"D-pad), \"select\" or \"none\"; \"default\" is the preset's. Jump." },
	{ "vita_buttons_halo2.melee", _config_string, "\"default\"", "HALO_VITA_HALO2_B", _environment_value, _platform_desktop,
		"Melee." },
	{ "vita_buttons_halo2.action", _config_string, "\"default\"", "HALO_VITA_HALO2_X", _environment_value, _platform_desktop,
		"Action and reload." },
	{ "vita_buttons_halo2.switch_weapon", _config_string, "\"default\"", "HALO_VITA_HALO2_Y", _environment_value, _platform_desktop,
		"Switch weapon." },
	{ "vita_buttons_halo2.switch_grenade", _config_string, "\"default\"", "HALO_VITA_HALO2_BLACK", _environment_value, _platform_desktop,
		"Switch grenade type." },
	{ "vita_buttons_halo2.flashlight", _config_string, "\"default\"", "HALO_VITA_HALO2_WHITE", _environment_value, _platform_desktop,
		"The flashlight." },
	{ "vita_buttons_halo2.grenade", _config_string, "\"default\"", "HALO_VITA_HALO2_LEFT_TRIGGER", _environment_value, _platform_desktop,
		"Throw a grenade." },
	{ "vita_buttons_halo2.fire", _config_string, "\"default\"", "HALO_VITA_HALO2_RIGHT_TRIGGER", _environment_value, _platform_desktop,
		"Fire." },
	{ "vita_buttons_halo2.crouch", _config_string, "\"default\"", "HALO_VITA_HALO2_LEFT_STICK", _environment_value, _platform_desktop,
		"Crouch." },
	{ "vita_buttons_halo2.zoom", _config_string, "\"default\"", "HALO_VITA_HALO2_RIGHT_STICK", _environment_value, _platform_desktop,
		"Zoom." },
	{ "vita_buttons_halo2.scoreboard", _config_string, "\"default\"", "HALO_VITA_HALO2_BACK", _environment_value, _platform_desktop,
		"The scoreboard." },
	{ "vita_buttons_halo3.preset", _config_string, "\"vita\"", "HALO_VITA_BUTTONS_HALO3", _environment_value,
		_platform_desktop,
		"Halo 3's buttons on the Vita: \"vita\", \"rear_touch\" or \"jumper\", as\n"
		"Halo 2's. Square is action and reload, D-pad right uses equipment." },
	{ "vita_buttons_halo3.jump", _config_string, "\"default\"", "HALO_VITA_HALO3_A", _environment_value, _platform_desktop,
		"The Vita button of each action in Halo 3, in play: \"cross\", \"circle\",\n"
		"\"square\", \"triangle\", \"l\", \"r\", \"up\", \"down\", \"left\", \"right\" (the\n"
		"D-pad), \"select\" or \"none\"; \"default\" is the preset's. Jump." },
	{ "vita_buttons_halo3.melee", _config_string, "\"default\"", "HALO_VITA_HALO3_B", _environment_value, _platform_desktop,
		"Melee." },
	{ "vita_buttons_halo3.action", _config_string, "\"default\"", "HALO_VITA_HALO3_X", _environment_value, _platform_desktop,
		"Action and reload." },
	{ "vita_buttons_halo3.switch_weapon", _config_string, "\"default\"", "HALO_VITA_HALO3_Y", _environment_value, _platform_desktop,
		"Switch weapon." },
	{ "vita_buttons_halo3.switch_grenade", _config_string, "\"default\"", "HALO_VITA_HALO3_BLACK", _environment_value, _platform_desktop,
		"Switch grenade type." },
	{ "vita_buttons_halo3.equipment", _config_string, "\"default\"", "HALO_VITA_HALO3_WHITE", _environment_value, _platform_desktop,
		"Use equipment." },
	{ "vita_buttons_halo3.grenade", _config_string, "\"default\"", "HALO_VITA_HALO3_LEFT_TRIGGER", _environment_value, _platform_desktop,
		"Throw a grenade." },
	{ "vita_buttons_halo3.fire", _config_string, "\"default\"", "HALO_VITA_HALO3_RIGHT_TRIGGER", _environment_value, _platform_desktop,
		"Fire." },
	{ "vita_buttons_halo3.crouch", _config_string, "\"default\"", "HALO_VITA_HALO3_LEFT_STICK", _environment_value, _platform_desktop,
		"Crouch." },
	{ "vita_buttons_halo3.zoom", _config_string, "\"default\"", "HALO_VITA_HALO3_RIGHT_STICK", _environment_value, _platform_desktop,
		"Zoom." },
	{ "vita_buttons_halo3.scoreboard", _config_string, "\"default\"", "HALO_VITA_HALO3_BACK", _environment_value, _platform_desktop,
		"The scoreboard." },
	{ "vita_buttons_halo.jump", _config_string, "\"default\"", "HALO_XBOX_A", _environment_value, _platform_desktop,
		"The Vita button of each action in Halo, in play: \"cross\", \"circle\",\n"
		"\"square\", \"triangle\", \"l\", \"r\", \"up\", \"down\", \"left\", \"right\" (the\n"
		"D-pad), \"select\" or \"none\"; \"default\" is as shipped. Jump." },
	{ "vita_buttons_halo.melee", _config_string, "\"default\"", "HALO_XBOX_B", _environment_value, _platform_desktop,
		"Melee." },
	{ "vita_buttons_halo.action", _config_string, "\"default\"", "HALO_XBOX_X", _environment_value, _platform_desktop,
		"Action and reload." },
	{ "vita_buttons_halo.switch_weapon", _config_string, "\"default\"", "HALO_XBOX_Y", _environment_value, _platform_desktop,
		"Switch weapon." },
	{ "vita_buttons_halo.switch_grenade", _config_string, "\"default\"", "HALO_XBOX_BLACK", _environment_value, _platform_desktop,
		"Switch grenade type." },
	{ "vita_buttons_halo.flashlight", _config_string, "\"default\"", "HALO_XBOX_WHITE", _environment_value, _platform_desktop,
		"The flashlight." },
	{ "vita_buttons_halo.grenade", _config_string, "\"default\"", "HALO_XBOX_LEFT_TRIGGER", _environment_value, _platform_desktop,
		"Throw a grenade." },
	{ "vita_buttons_halo.fire", _config_string, "\"default\"", "HALO_XBOX_RIGHT_TRIGGER", _environment_value, _platform_desktop,
		"Fire." },
	{ "vita_buttons_halo.crouch", _config_string, "\"default\"", "HALO_XBOX_LEFT_STICK", _environment_value, _platform_desktop,
		"Crouch." },
	{ "vita_buttons_halo.zoom", _config_string, "\"default\"", "HALO_XBOX_RIGHT_STICK", _environment_value, _platform_desktop,
		"Zoom." },
	{ "vita_buttons_halo.scoreboard", _config_string, "\"default\"", "HALO_XBOX_BACK", _environment_value, _platform_desktop,
		"The scoreboard." },
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
#ifdef HALO_CONSOLE_NATIVE_RENDERER_FIRST
#define HALO_CONSOLE_NATIVE_RENDERER_DEFAULT "\"native\""
#else
#define HALO_CONSOLE_NATIVE_RENDERER_DEFAULT "\"gl\""
#endif
	{ "display.renderer", _config_string, HALO_CONSOLE_NATIVE_RENDERER_DEFAULT, "HALO_RENDERER", _environment_value,
		_platform_console_gl,
		"What draws the game. \"native\" is the console's own renderer, which we\n"
		"are testing. \"gl\" is the renderer over the OpenGL layer, as before.\n"
		"If the native one can't start, the game draws with \"gl\".\n"
		"Read when Chupathingy starts." },
#endif
#ifdef HALO_VULKAN
#ifdef HALO_BGFX_DEFAULT
	/* (bgfx, the 64-bit app's default since 0.9.3 and a bgfx tester build's,
	tools/version.py; OpenGL ES if it cannot start, and one choice away) */
	{ "display.renderer", _config_string, "\"bgfx\"", "HALO_RENDERER", _environment_value, _platform_android,
		"How the game draws. \"bgfx\", the default, is Vulkan through bgfx, the\n"
		"desktop's renderer (over display.vk_driver; OpenGL ES if it cannot start).\n"
		"\"gl\" is OpenGL ES over the phone's driver, the default before 0.9.3, and\n"
		"\"vulkan\" the older Vulkan renderer, to test. Takes effect the next time\n"
		"the game starts. See the Android README, \"Graphics: OpenGL ES and\n"
		"Vulkan\"." },
#else
	{ "display.renderer", _config_string, "\"gl\"", "HALO_RENDERER", _environment_value, _platform_android,
		"How the game draws: \"gl\" (OpenGL ES over the phone's driver) or \"vulkan\"\n"
		"(over display.vk_driver; OpenGL ES if Vulkan cannot start). Takes effect the\n"
		"next time the game starts. See the Android README, \"Graphics: OpenGL ES and\n"
		"Vulkan\"."
#ifdef HALO_BGFX
		" \"bgfx\" draws with Vulkan through bgfx, the desktop's renderer, to\n"
		"test (over display.vk_driver too; OpenGL ES if it cannot start)."
#endif
		},
#endif
	{ "display.vk_driver", _config_string, "\"\"", "HALO_VK_DRIVER", _environment_value, _platform_android,
		"The Vulkan driver the Vulkan renderer runs on: empty for the phone's own;\n"
		"\"auto\" for Turnip, the open-source driver, on an Adreno GPU (the app\n"
		"downloads the build for its series; the phone's own on any other GPU); or the\n"
		"name of a driver archive (an adrenotools zip) left in the game's folder. One\n"
		"that does not load is logged and the phone's own is used." },
#endif
#ifdef HALO_BGFX
/* (the phone's display.renderer is its own, above: one entry a build) */
#ifndef HALO_VULKAN
#if defined(HALO_BGFX_D3D12_DEFAULT)
	/* (Windows: bgfx on Direct3D 12, its default since 0.9.3, port_config.h) */
	{ "display.renderer", _config_string, "\"d3d12\"", "HALO_RENDERER", _environment_value, _platform_desktop,
		"What draws the game. \"d3d12\", the default, is Direct3D 12. \"bgfx\" is\n"
		"Vulkan and \"d3d11\" is Direct3D 11. \"gl\" is OpenGL, the default\n"
		"before 0.9.3.\n"
#elif defined(HALO_BGFX_DEFAULT)
	/* (bgfx, the 64-bit desktops' default since 0.9.3 and a bgfx tester
	build's, tools/version.py; OpenGL one choice away on the RENDERER row) */
	{ "display.renderer", _config_string, "\"bgfx\"", "HALO_RENDERER", _environment_value, _platform_desktop,
		"What draws the game. \"bgfx\", the default, is Metal on macOS and\n"
		"Vulkan on Linux and FreeBSD. \"gl\" is OpenGL, the default before\n"
		"0.9.3.\n"
#else
	{ "display.renderer", _config_string, "\"gl\"", "HALO_RENDERER", _environment_value, _platform_desktop,
		"What draws the game. \"gl\" is OpenGL, the default. \"bgfx\" is a new\n"
		"renderer we are testing: Metal on macOS, Vulkan on Windows and Linux\n"
		"(the menu's VULKAN (BGFX, TESTING) or METAL (BGFX, TESTING)).\n"
#endif
#if defined(_WIN32) && !defined(HALO_BGFX_D3D12_DEFAULT)
		"On Windows, \"d3d11\" draws with Direct3D 11 instead, for testing on\n"
		"computers whose Vulkan is missing or bad, and \"d3d12\" with Direct3D 12.\n"
#endif
#ifndef __APPLE__
		"\"bgfx-gl\" draws with bgfx's own OpenGL renderer, for testing.\n"
#endif
#if defined(HALO_BGFX_D3D12_DEFAULT)
		"If the one chosen can't start, the game tries the others in the order\n"
		"Direct3D 12, Vulkan, Direct3D 11, then bgfx's OpenGL, then draws with\n"
		"OpenGL. Set \"gl\" to choose OpenGL.\n"
#elif defined(HALO_BGFX_DEFAULT) && !defined(__APPLE__)
		"If Vulkan can't start, the game tries bgfx's OpenGL, then draws with\n"
		"OpenGL. Set \"gl\" to choose OpenGL.\n"
#elif defined(HALO_BGFX_DEFAULT)
		"If Metal can't start, the game draws with OpenGL. Set \"gl\" to choose\n"
		"OpenGL.\n"
#else
		"If it can't start, the game draws with OpenGL. Set \"gl\" to go back.\n"
#endif
		"Read when Chupathingy starts." },
#endif
#ifdef HALO_METAL_ASK
	{ "display.metal_asked", _config_boolean, "false", "HALO_METAL_ASKED", _environment_value, _platform_desktop,
		"Chupathingy sets this after it asks once whether to go from Metal\n"
		"back to OpenGL. Don't edit it." },
#endif
#if defined(__APPLE__) && !defined(HALO_IOS)
	{ "display.metal_hud", _config_boolean, "false", "HALO_METAL_HUD", _environment_set_is_true, _platform_desktop,
		"With the Metal renderer, show Apple's Metal Performance HUD over the\n"
		"game: frame rate, frame time and GPU time, drawn by macOS. OpenGL\n"
		"shows none. Read when Chupathingy starts." },
#endif
	/* (on in a bgfx tester build, tools/version.py) */
#ifdef HALO_BGFX_TESTER
#define BGFX_TELEMETRY_DEFAULT "true"
#else
#define BGFX_TELEMETRY_DEFAULT "false"
#endif
	{ "debug.bgfx_telemetry", _config_boolean, BGFX_TELEMETRY_DEFAULT, "HALO_BGFX_TELEMETRY", _environment_value,
		_platform_desktop,
		"With the bgfx renderer, log its numbers to debug.txt for a bug report:\n"
		"the renderer and GPU at the start, then each minute how many textures,\n"
		"buffers, programs and uniforms are in use against bgfx's limits, the\n"
		"frame times, and the shaders and pipelines made while playing; and one\n"
		"loud line the first time bgfx cannot make one of them. On in the bgfx\n"
		"tester builds. Read when Chupathingy starts." },
	{ "display.crt_filter", _config_boolean, "false", "HALO_CRT_FILTER", _environment_set_is_true, _platform_all,
		"Put a CRT look over the picture: scanlines, curvature and a phosphor\n"
		"mask. Only the bgfx renderer has it for now." },
#ifndef __APPLE__
	{ "display.vulkan_blocklist", _config_boolean, "true", "HALO_VULKAN_BLOCKLIST", _environment_value,
		_platform_desktop,
		"With the bgfx renderer, skip Vulkan drivers known to be broken or slow\n"
		"on older computers and draw with OpenGL instead, and on Windows start\n"
		"NVIDIA cards on Direct3D 11 unless renderer names \"d3d12\". Set false\n"
		"to try them anyway. Read when Chupathingy starts." },
#endif
#endif
#if !defined(HALO_GL_ES) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_SERVER)
	{ "display.gl_buffer_ring", _config_boolean, "false", "HALO_GL_BUFFER_RING", _environment_value, _platform_desktop,
		"OpenGL: stream the frame's vertices and indices through a ring of three\n"
		"buffers, each reused once the GPU is done with it, instead of asking\n"
		"the driver for a new 32 MB buffer every frame. Try it if OpenGL crashes\n"
		"or stutters on Linux with Mesa. Off by default while it is tested.\n"
		"Read when Chupathingy starts." },
#endif

	/* ---- tuning: performance knobs that change only what is drawn
	(config_tuning_apply). display.preset's Performance fills in the
	[display] limits it names, and the knobs below, that the player has not
	set: those keys stay the one place each value lives */
	{ "tuning.present_mode", _config_string, "\"vblank\"", "HALO_PRESENT_MODE", _environment_value,
		PRESENT_MODE_BUILDS | _platform_xbox,
		"With V-Sync on: \"vblank\" waits for the display before every frame.\n"
		"\"adaptive\" shows a frame that missed the display at once, with a tear,\n"
		"instead of waiting for the next. OpenGL and Vulkan on Windows, Linux\n"
		"and Android, and the original Xbox. Direct3D 11 waits, as the log\n"
		"says. Takes effect at the next start." },
#ifdef HALO_STEAM_DECK
	/* (the Steam Deck build's: its battery, sdl_platform.c's frame_wait and
	menus_frame_interval_ns) */
	{ "tuning.menu_fps", _config_integer, "30", "HALO_MENU_FPS", _environment_value, _platform_desktop,
		"The most frames a second in the menus, the pause menu and the\n"
		"loading screens, to save the battery. 0 draws them at the game's\n"
		"frame rate. Changes at once." },
	{ "tuning.frame_wait", _config_string, "\"sleep\"", "HALO_FRAME_WAIT", _environment_value, _platform_desktop,
		"How the game waits for its next frame under a frame rate limit.\n"
		"\"sleep\" sleeps the whole wait, which saves the battery. \"precise\"\n"
		"sleeps a millisecond at a time and spins the end, as other builds do.\n"
		"Changes at once." },
#endif
	/* (the drawing's knobs: render.c's render_tuning, which holds them in
	network games) */
	{ "tuning.particle_thinning", _config_integer, "1", "HALO_PARTICLE_THINNING", _environment_value,
		_platform_all | _platform_xbox,
		"Draw one in this many of the loose particles in the world: sparks,\n"
		"debris, dust and the puffs of explosions, from 1 to 4. 1 draws every\n"
		"one, as the Xbox. Particles on a weapon, player or vehicle are always\n"
		"drawn. In a network game you never see fewer than the Xbox would.\n"
		"Changes at once." },
	{ "tuning.effects", _config_string, "\"full\"", "HALO_TUNING_EFFECTS", _environment_value,
		_platform_all | _platform_xbox,
		"\"full\" draws every pass, as the Xbox. \"reduced\" leaves out the\n"
		"shine of lights, metal and water, mirrors and the grass on the ground.\n"
		"\"minimal\" also leaves out decals, rain and snow. Lens flares and\n"
		"contrails are always drawn, and in a network game the grass, rain and\n"
		"snow too. Changes at once." },
	{ "tuning.shadow_pixels", _config_integer, "30", "HALO_SHADOW_PIXELS", _environment_value,
		_platform_all | _platform_xbox,
		"How big an object must look, in pixels across, to cast a shadow, from\n"
		"30 to 400. 30 is the Xbox's. Higher keeps the shadows of near objects\n"
		"only. Changes at once." },
	{ "tuning.object_cull_pixels", _config_integer, DEFAULT_OBJECT_CULL_PIXELS, "HALO_OBJECT_CULL_PIXELS", _environment_value,
		_platform_all | _platform_xbox,
		"Leave out objects that look smaller than this, in pixels across,\n"
		"before they are lit, from 0 to 16. 0 draws every one, as the Xbox.\n"
		"Players, AI, vehicles, shots and grenades are always drawn. In a\n"
		"network game only debris is left out: never weapons, power-ups or\n"
		"cover. Changes at once." },
	{ "tuning.texture_cache", _config_string, "\"auto\"", NULL, _environment_value, _platform_xbox,
		"The texture cache's size in MB, like \"20\", or \"auto\" for the\n"
		"console's own. It is held between 19 MB and what the console's memory\n"
		"has room for. Takes effect at the next start." },

	/* ---- audio */
	{ "audio.volume", _config_real, "1.0", "HALO_VOLUME", _environment_value, _platform_all,
		"The volume of everything, from 0.0 to 1.0." },
	{ "audio.music_volume", _config_real, "1.0", "HALO_MUSIC_VOLUME", _environment_value, _platform_all | _platform_xbox,
		"The music's volume, from 0.0 to 1.0." },
	{ "audio.effects_volume", _config_real, "1.0", "HALO_EFFECTS_VOLUME", _environment_value, _platform_all | _platform_xbox,
		"The volume of effects and speech, from 0.0 to 1.0." },
	/* (the original Xbox plays its own DirectSound: dsound_sdl.c's) */
	{ "audio.loudness", _config_string, "\"xbox\"", "HALO_AUDIO_LOUDNESS", _environment_value, _platform_all,
		"\"xbox\" plays sound at the original Xbox's level. \"louder\" plays it\n"
		"6 dB louder, as Chupathingy did before 0.9.2." },
	{ "audio.enabled", _config_boolean, "true", "HALO_NO_AUDIO", _environment_set_is_false, _platform_all,
		"Play sound." },
	/* (audio.voice_device is kept for a voice output of its own, later:
	dsound_sdl.c's audio_device_named opens either) */
	{ "audio.device", _config_string, "\"default\"", "HALO_AUDIO_DEVICE", _environment_value, _platform_desktop,
		"The sound output, by its system name. Audio Setup lists them.\n"
		"\"default\" follows the system's output." },
	{ "audio.channels", _config_string, "\"auto\"", "HALO_AUDIO_CHANNELS", _environment_value, _platform_desktop,
		"\"stereo\", \"5.1\" or \"7.1\". Surround works like the Xbox's Dolby\n"
		"Digital. \"auto\" picks 5.1 or 7.1 when the sound device has 6 or 8\n"
		"channels, and stereo otherwise. Read when Chupathingy starts." },
	{ "audio.spatial", _config_string, DEFAULT_AUDIO_SPATIAL, "HALO_AUDIO_SPATIAL", _environment_value, _platform_all,
		"3D sound. \"headphones\": the Xbox's own, its 3D sound (its HRTF) and\n"
		"its reverb, on headphones or TV stereo. \"reverb\": the reverb, with\n"
		"3D sounds panned left and right, for speakers. \"auto\": headphones\n"
		"when the output's name says it is headphones, else reverb. \"off\":\n"
		"neither. \"hrtf\": the 3D sound without the reverb. Surround output\n"
		"has the reverb alone." },
	/* (audio.spatial's two, until v0.9.3: read while it isn't set,
	config_audio_spatial_word) */
	{ "audio.hrtf", _config_string, DEFAULT_AUDIO_HRTF, "HALO_AUDIO_HRTF", _environment_value,
		_platform_all | _platform_old,
		"Used when audio.spatial isn't set: Headphone 3D, \"on\", \"off\" or\n"
		"\"auto\"." },
	{ "audio.hit_sounds", _config_boolean, "false", "HALO_HIT_SOUNDS", _environment_value, _platform_all,
		"A short tone when your shot hits another player in multiplayer, as\n"
		"Halo PC had. false is the Xbox's: none. The tone is the map's own\n"
		"\"ting\"; on maps without one (the Xbox's), the ting from your own\n"
		"Custom Edition sounds.map in assets_halo/ce, else audio.hit_sound_file,\n"
		"else none." },
	{ "audio.hit_sound_file", _config_string, "\"\"", "HALO_HIT_SOUND_FILE", _environment_value, _platform_all,
		"A sound file (WAV 16-bit PCM, or Ogg Vorbis; its first 2 seconds\n"
		"play) for hit sounds on maps without a ting, when Custom Edition's\n"
		"sounds.map is not in assets_halo/ce. A name alone means a file in\n"
		"data/sounds next to the maps folder. Leave it empty for none." },
	{ "audio.doppler", _config_boolean, "true", "HALO_AUDIO_DOPPLER", _environment_value, _platform_all,
		"Shift the pitch of moving sounds, like a Warthog or a projectile going\n"
		"past, as the Xbox did. false keeps every sound at its own pitch." },
#ifdef HALO_CONSOLE_LIGHT_AUDIO
	/* (a console with one slow core: the sinc resampler and the reverb were
	two fifths of the Steam Link's processor) */
	{ "audio.reverb", _config_boolean, "false", "HALO_REVERB", _environment_value, _platform_all | _platform_old,
#else
	{ "audio.reverb", _config_boolean, "true", "HALO_REVERB", _environment_value, _platform_all | _platform_old,
#endif
		"Used when audio.spatial isn't set: echo sounds to match the place you are\n"
		"in." },
	{ "audio.buffer_frames", _config_integer, DEFAULT_AUDIO_BUFFER_FRAMES, "HALO_AUDIO_BUFFER_FRAMES", _environment_value,
		_platform_all,
		"The audio buffer in sample frames, from 64 to 8192. Raise it if the\n"
		"sound cuts out. Lower it for less delay." },
#ifdef HALO_CONSOLE_LIGHT_AUDIO
	{ "audio.resampling", _config_string, "\"linear\"", "HALO_AUDIO_RESAMPLING", _environment_value, _platform_all,
#else
	{ "audio.resampling", _config_string, "\"xbox\"", "HALO_AUDIO_RESAMPLING", _environment_value, _platform_all,
#endif
		"How sounds are converted to 48 kHz: \"xbox\" as the Xbox did, through\n"
		"its short low pass; \"sinc\" with a longer one, which keeps out the\n"
		"little above a sound's own rate the Xbox let through; \"linear\"\n"
		"between neighboring samples, the brightest and harshest." },
#ifdef HALO_PORT_VOICE_AUDIO
	/* ---- voice chat (port/linux/src/voice.c, port/linux/game/voice_game.c) */
	{ "audio.voice_chat", _config_string, DEFAULT_VOICE_CHAT, "HALO_VOICE_CHAT", _environment_value, _platform_all,
		"Voice chat: \"push_to_talk\" (the default: hold V, or the D-pad\n"
		"right), \"open_mic\" (talks while you speak) or \"off\" (you neither\n"
		"talk nor hear anyone). The microphone opens only when you first talk.\n"
		"Voice goes through the game's host and is never recorded." },
	{ "audio.voice_channel", _config_string, "\"team\"", "HALO_VOICE_CHANNEL", _environment_value, _platform_all,
		"The channel you talk on: \"party\", \"team\", \"proximity\" (players\n"
		"near you, heard from where you are) or \"everyone\" (if the host\n"
		"allows it). B, or the D-pad left, switches it." },
	{ "audio.voice_volume", _config_real, "1.0", "HALO_VOICE_VOLUME", _environment_value, _platform_all,
		"The volume of other players' voices, from 0.0 to 2.0." },
	{ "audio.voice_volume_party", _config_real, "1.0", "HALO_VOICE_VOLUME_PARTY", _environment_value, _platform_all,
		"The party channel's volume, from 0.0 to 2.0. 0 turns it off." },
	{ "audio.voice_volume_team", _config_real, "1.0", "HALO_VOICE_VOLUME_TEAM", _environment_value, _platform_all,
		"The team channel's volume, from 0.0 to 2.0. 0 turns it off." },
	{ "audio.voice_volume_proximity", _config_real, "1.0", "HALO_VOICE_VOLUME_PROXIMITY", _environment_value,
		_platform_all,
		"The proximity channel's volume, from 0.0 to 2.0. 0 turns it off." },
	{ "audio.voice_volume_everyone", _config_real, "1.0", "HALO_VOICE_VOLUME_EVERYONE", _environment_value,
		_platform_all,
		"The everyone channel's volume, from 0.0 to 2.0. 0 turns it off." },
	{ "audio.voice_input_device", _config_string, "\"\"", "HALO_VOICE_INPUT_DEVICE", _environment_value,
		_platform_all,
		"The microphone, by its system name. Empty for the system's." },
	{ "audio.voice_open_mic_level", _config_real, "0.01", "HALO_VOICE_OPEN_MIC_LEVEL", _environment_value,
		_platform_all,
		"How loud you must be for open mic to send (0.001 to 1.0)." },
	{ "display.voice_speakers", _config_boolean, "true", "HALO_VOICE_SPEAKERS", _environment_value, _platform_all,
		"Show who is talking in voice chat, small, at the top right." },
	{ "audio.voice_positional", _config_boolean, "true", "HALO_VOICE_POSITIONAL", _environment_value, _platform_all,
		"Hear proximity voices from where the players are, with the game's 3D\n"
		"sound (and Headphone 3D). false pans and fades them only." },
#endif

	/* ---- input */
	{ "input.mouse_sensitivity", _config_real, "1.0", "HALO_MOUSE_SENSITIVITY", _environment_value, _platform_all,
		"How fast the view turns with the mouse." },
	{ "input.mouse_vertical_sensitivity", _config_real, "0.0", "HALO_MOUSE_VERTICAL_SENSITIVITY", _environment_value,
		_platform_all,
		"How fast the view turns up and down with the mouse.\n"
		"0 uses input.mouse_sensitivity." },
	{ "input.controller_vibration", _config_boolean, "true", "HALO_CONTROLLER_VIBRATION", _environment_value,
		_platform_all,
		"Let the game shake the controller (and the phone, with the touch controls):\n"
		"the weapons, explosions, hits, vehicles and the Delta Guide's buzz. With\n"
		"false no rumble reaches the hardware. On by default." },
	{ "input.invert_mouse", _config_boolean, "false", "HALO_MOUSE_INVERT", _environment_set_is_true, _platform_all,
		"Moving the mouse forward looks down." },
	{ "input.mouse_aim_assist", _config_boolean, "false", "HALO_MOUSE_AIM_ASSIST", _environment_value, _platform_all,
		"Give the mouse aim assist, as a controller has." },
	{ "input.mouse_zoom_sensitivity", _config_real, "1.0", "HALO_MOUSE_ZOOM_SENSITIVITY", _environment_value,
		_platform_all,
		"How fast the mouse turns while zoomed in, times the zoom's own\n"
		"slowing: 1 (100%) as before, 0.5 half as fast." },
	{ "input.stick_zoom_sensitivity", _config_real, "1.0", "HALO_STICK_ZOOM_SENSITIVITY", _environment_value,
		_platform_all,
		"How fast the right stick turns while zoomed in, times the zoom's own\n"
		"slowing: 1 (100%) as before, 0.5 half as fast." },
	{ "input.keyboard_prompts", _config_boolean, "true", "HALO_KEYBOARD_PROMPTS", _environment_value, _platform_desktop,
		"Show keys in button prompts while you use the keyboard and mouse." },
	{ "input.button_style", _config_string, "\"auto\"", "HALO_BUTTON_STYLE", _environment_value, _platform_all,
		"The controller buttons the prompts show: \"auto\" (the controller you\n"
		"use), or one style for every controller: \"duke\" (the original Xbox's),\n"
		"\"xbox\", \"playstation\" or \"switch\". The keyboard shows its keys.\n"
		"The Xbox menus show their own." },
	{ "input.button_look", _config_string, "\"gem\"", "HALO_BUTTON_LOOK", _environment_value, _platform_all,
		"The look of the menus' and the Guide's buttons: \"gem\", \"flat\" or\n"
		"\"dark_gems\" (the Duke's face buttons as the menus' own)." },
	{ "input.hud_buttons", _config_string, "\"classic\"", "HALO_HUD_BUTTONS", _environment_value, _platform_all,
		"The buttons in a game's prompts (\"Hold X to pick up\"): \"classic\", the\n"
		"map's own, or \"hd\", input.button_style's flat buttons." },
	/* ("auto" for a new file; a file an older version wrote keeps "on":
	config_keep_touch_controls) */
	{ "input.touch_controls", _config_string, "\"auto\"", "HALO_TOUCH_CONTROLS", _environment_value, _platform_android,
		"On-screen touch controls: \"on\", \"off\", or \"auto\", which shows them\n"
		"only when no controller is connected." },
	/* USB controllers through SDL's HIDAPI drivers (sdl_platform.c); the
	desktop's SDL reads them so already. Off by default, as SDL has it on
	Android: Android asks each time a controller is plugged in, and the
	game then holds it, away from other apps */
	{ "input.raw_hid", _config_boolean, "false", "HALO_RAW_HID", _environment_set_is_true, _platform_android,
		"USB controllers read by the game itself instead of through Android,\n"
		"at the controller's own rate. Android asks each time a controller is\n"
		"plugged in, and the game holds it while it runs. Read at start." },
#ifdef HALO_PORT_GYRO_AIM
	/* gyro aiming (port/common/input/host/gyro_aim.c, xinput_sdl.c): the
	controller's gyroscope, each local player from their own. Off by
	default; the Switch's defaults as they were */
	{ "input.gyro_aim", _config_string, "\"false\"", "HALO_GYRO_AIM", _environment_value, _platform_all,
		"Aim with the controller's gyroscope (a DualSense, DualShock 4, Switch\n"
		"Pro Controller or Joy-Con, the Steam Deck; on the Switch, the console\n"
		"held in your hands too). Each local player uses their own. \"true\"\n"
		"always aims with it, \"zoom\" only while zoomed in with a scope, and\n"
		"\"false\" never. Changes at once." },
	{ "input.gyro_sensitivity_horizontal", _config_real, "1.0", "HALO_GYRO_SENSITIVITY_HORIZONTAL",
		_environment_value, _platform_all,
		"How far the view turns left and right with the gyroscope, when\n"
		"input.gyro_aim is on. 1 turns the view as far as the controller\n"
		"turns (on the Switch, 1.5 times as far). From 0.25 to 10." },
	{ "input.gyro_sensitivity_vertical", _config_real, "1.0", "HALO_GYRO_SENSITIVITY_VERTICAL",
		_environment_value, _platform_all,
		"How far the view turns up and down with the gyroscope, when\n"
		"input.gyro_aim is on. 1 turns the view as far as the controller\n"
		"turns (on the Switch, 1.5 times as far). From 0.25 to 10." },
	{ "input.gyro_invert_horizontal", _config_boolean, "false", "HALO_GYRO_INVERT_HORIZONTAL",
		_environment_value, _platform_all,
		"Invert the gyroscope's left and right. With true, turning the\n"
		"controller right looks left. The stick's invert is separate." },
	{ "input.gyro_invert_vertical", _config_boolean, "false", "HALO_GYRO_INVERT_VERTICAL",
		_environment_value, _platform_all,
		"Invert the gyroscope's up and down. With true, tilting the controller\n"
		"up looks down. The stick's invert is separate." },
#ifdef HALO_PORT_GYRO_SDL
	{ "input.gyro_horizontal_axis", _config_string, "\"yaw\"", "HALO_GYRO_HORIZONTAL_AXIS", _environment_value,
		_platform_all,
		"What turns the view left and right: \"yaw\", turning the controller,\n"
		"or \"roll\", tilting it like a steering wheel." },
	{ "input.gyro_deadzone", _config_real, "0.75", "HALO_GYRO_DEADZONE", _environment_value, _platform_all,
		"Gyroscope motion slower than this many degrees a second does not\n"
		"turn the view. From 0 to 10." },
#endif
#endif

	/* ---- controls: the keyboard and mouse's own (port/common/input/host/xinput_sdl.c) */
	{ "controls.move_forward", _config_string, "\"W\"", "HALO_KEY_MOVE_FORWARD", _environment_value, _platform_all,
		"Move forward." },
	{ "controls.move_backward", _config_string, "\"S\"", "HALO_KEY_MOVE_BACKWARD", _environment_value, _platform_all,
		"Move backward." },
	{ "controls.strafe_left", _config_string, "\"A\"", "HALO_KEY_STRAFE_LEFT", _environment_value, _platform_all,
		"Move left." },
	{ "controls.strafe_right", _config_string, "\"D\"", "HALO_KEY_STRAFE_RIGHT", _environment_value, _platform_all,
		"Move right." },
	{ "controls.jump", _config_string, "\"Space\"", "HALO_KEY_JUMP", _environment_value, _platform_all,
		"Jump. It also skips cutscenes." },
	{ "controls.crouch", _config_string, "\"Left Ctrl, C\"", "HALO_KEY_CROUCH", _environment_value, _platform_all,
		"Crouch." },
	{ "controls.fire", _config_string, "\"Mouse Left\"", "HALO_KEY_FIRE", _environment_value, _platform_all,
		"Fire." },
	{ "controls.throw_grenade", _config_string, "\"Mouse Right, G\"", "HALO_KEY_THROW_GRENADE", _environment_value,
		_platform_all,
		"Throw a grenade." },
	{ "controls.melee", _config_string, "\"F, Mouse 4\"", "HALO_KEY_MELEE", _environment_value, _platform_all,
		"Melee attack." },
	{ "controls.reload", _config_string, "\"R\"", "HALO_KEY_RELOAD", _environment_value, _platform_all,
		"Reload." },
	{ "controls.zoom", _config_string, "\"Z, Mouse Middle\"", "HALO_KEY_ZOOM", _environment_value, _platform_all,
		"Zoom." },
	{ "controls.switch_weapon", _config_string, "\"Wheel, 1\"", "HALO_KEY_SWITCH_WEAPON", _environment_value,
		_platform_all,
		"Switch weapons." },
	{ "controls.switch_grenade", _config_string, "\"X\"", "HALO_KEY_SWITCH_GRENADE", _environment_value, _platform_all,
		"Switch grenades." },
	{ "controls.action", _config_string, "\"E\"", "HALO_KEY_ACTION", _environment_value, _platform_all,
		"Action: pick up and swap weapons, get in and out of vehicles, and\n"
		"press switches." },
	{ "controls.flashlight", _config_string, "\"Q\"", "HALO_KEY_FLASHLIGHT", _environment_value, _platform_all,
		"Flashlight." },
	{ "controls.scoreboard", _config_string, "\"Tab\"", "HALO_KEY_SCOREBOARD", _environment_value, _platform_all,
		"Show the scores." },
	{ "controls.pause", _config_string, "\"Escape\"", "HALO_KEY_PAUSE", _environment_value, _platform_all,
		"Open the pause menu." },
	{ "controls.chat_all", _config_string, "\"T\"", "HALO_KEY_CHAT_ALL", _environment_value, _platform_all,
		"Chat to everyone." },
	{ "controls.chat_team", _config_string, "\"Y\"", "HALO_KEY_CHAT_TEAM", _environment_value, _platform_all,
		"Chat to your team." },
	{ "controls.chat_log", _config_string, "\"H\"", "HALO_KEY_CHAT_LOG", _environment_value, _platform_all,
		"Chat history and the player list. M mutes a player there." },
	{ "controls.push_to_talk", _config_string, "\"V\"", "HALO_KEY_PUSH_TO_TALK", _environment_value, _platform_all,
		"Hold to talk in voice chat (with audio.voice_chat = \"push_to_talk\").\n"
		"On a controller, hold the D-pad right." },
	{ "controls.voice_channel", _config_string, "\"B\"", "HALO_KEY_VOICE_CHANNEL", _environment_value, _platform_all,
		"Switch the voice channel you talk on: party, team, proximity.\n"
		"On a controller, press the D-pad left." },
	{ "controls.vehicle_secondary_fire", _config_string, "\"\"", "HALO_KEY_VEHICLE_SECONDARY_FIRE", _environment_value,
		_platform_all,
		"A vehicle's secondary fire. Empty uses the grenade key, as before." },
	{ "controls.walk", _config_string, "\"\"", "HALO_KEY_WALK", _environment_value, _platform_all,
		"Walk while held: half speed, as a stick pushed halfway. Empty is\n"
		"none, as before." },
#ifndef HALO_CONSOLE_NO_CONTROLS
	{ "controls.controller_layout", _config_string, "\"\"", "HALO_CONTROLLER_LAYOUT", _environment_value,
		_platform_all,
		"The Custom controller layout from the Controls screen. It is a list of\n"
		"action and button pairs separated by commas, like \"jump=B,melee=RB\".\n"
		"Leave it empty for the default." },
#endif

#if defined(HALO_HALO2) && !defined(HALO_CONSOLE_NO_CONTROLS)
	/* ---- Halo 2 mode's own button layout (port/common/input/host/controller_layout.c, as
	Halo: The Master Chief Collection keeps each game's; Halo 3 mode keeps its
	own in its profile) */
	{ "controls_halo2.button_layout", _config_string, "\"\"", "HALO_H2_BUTTON_LAYOUT", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Halo 2's button layout, by its name (\"Boxer\"), from Halo 2's BUTTONS\n"
		"screen. Empty: Default. Halo's own is its profile's, apart from this." },
	/* ---- Halo 2 and Halo 3 modes' own keyboard and mouse actions
	(halo_keyboard.h; port/common/input/host/xinput_sdl.c reads them as [controls]'
	keys, halo2_mode.c gives them to the game's controls) */
	{ "controls_halo2.dual_wield", _config_string, "\"Left Shift\"", "HALO_H2_KEY_DUAL_WIELD", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Halo 2's left hand: hold it over a weapon to pick it up as a second\n"
		"weapon, press it to drop the second weapon." },
	{ "controls_halo2.fire_left", _config_string, "\"\"", "HALO_H2_KEY_FIRE_LEFT", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Halo 2's second weapon's fire. Empty uses the grenade key." },
	{ "controls_halo2.reload_left", _config_string, "\"\"", "HALO_H2_KEY_RELOAD_LEFT", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Reload Halo 2's second weapon alone. With a key here, the reload key\n"
		"reloads the right weapon alone. Empty: the reload key reloads both." },
	{ "controls_halo3.dual_wield", _config_string, "\"Left Shift\"", "HALO_H3_KEY_DUAL_WIELD", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Halo 3's left hand: hold it over a weapon to pick it up as a second\n"
		"weapon, press it to drop the second weapon." },
	{ "controls_halo3.fire_left", _config_string, "\"\"", "HALO_H3_KEY_FIRE_LEFT", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Halo 3's second weapon's fire. Empty uses the grenade key." },
	{ "controls_halo3.reload_left", _config_string, "\"\"", "HALO_H3_KEY_RELOAD_LEFT", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Reload Halo 3's second weapon alone. With a key here, the reload key\n"
		"reloads the right weapon alone. Empty: the reload key reloads both." },
	{ "controls_halo3.equipment", _config_string, "\"\"", "HALO_H3_KEY_EQUIPMENT", _environment_value,
		_platform_desktop | _platform_unlisted,
		"Use Halo 3's equipment. The flashlight key uses it too." },
	/* ---- each game's own keys for [controls]' actions: empty (the default)
	follows [controls], "None" is no key in that game (config_game_binding) */
#define CONTROLS_GAME_KEY(name, variable) \
	{ "controls_halo2." name, _config_string, "\"\"", "HALO_H2_KEY_" variable, _environment_value, \
		_platform_desktop | _platform_unlisted, \
		"Halo 2's own keys for this control. Empty uses [controls]'. \"None\" is no key." }, \
	{ "controls_halo3." name, _config_string, "\"\"", "HALO_H3_KEY_" variable, _environment_value, \
		_platform_desktop | _platform_unlisted, \
		"Halo 3's own keys for this control. Empty uses [controls]'. \"None\" is no key." },
	CONTROLS_GAME_KEY("move_forward", "MOVE_FORWARD")
	CONTROLS_GAME_KEY("move_backward", "MOVE_BACKWARD")
	CONTROLS_GAME_KEY("strafe_left", "STRAFE_LEFT")
	CONTROLS_GAME_KEY("strafe_right", "STRAFE_RIGHT")
	CONTROLS_GAME_KEY("jump", "JUMP")
	CONTROLS_GAME_KEY("crouch", "CROUCH")
	CONTROLS_GAME_KEY("fire", "FIRE")
	CONTROLS_GAME_KEY("throw_grenade", "THROW_GRENADE")
	CONTROLS_GAME_KEY("melee", "MELEE")
	CONTROLS_GAME_KEY("reload", "RELOAD")
	CONTROLS_GAME_KEY("zoom", "ZOOM")
	CONTROLS_GAME_KEY("switch_weapon", "SWITCH_WEAPON")
	CONTROLS_GAME_KEY("switch_grenade", "SWITCH_GRENADE")
	CONTROLS_GAME_KEY("action", "ACTION")
	CONTROLS_GAME_KEY("flashlight", "FLASHLIGHT")
	CONTROLS_GAME_KEY("scoreboard", "SCOREBOARD")
	CONTROLS_GAME_KEY("pause", "PAUSE")
	CONTROLS_GAME_KEY("chat_all", "CHAT_ALL")
	CONTROLS_GAME_KEY("chat_team", "CHAT_TEAM")
	CONTROLS_GAME_KEY("chat_log", "CHAT_LOG")
	CONTROLS_GAME_KEY("push_to_talk", "PUSH_TO_TALK")
	CONTROLS_GAME_KEY("voice_channel", "VOICE_CHANNEL")
	CONTROLS_GAME_KEY("vehicle_secondary_fire", "VEHICLE_SECONDARY_FIRE")
	CONTROLS_GAME_KEY("walk", "WALK")
#undef CONTROLS_GAME_KEY
#endif

#ifndef HALO_CONSOLE_NO_FORGE
	/* ---- Forge's monitor's keys (port/linux/game/forge.c, halo_keyboard.h's
	halo_forge_key): only Forge reads them, and only while its player is the
	monitor, so they may share the actions' keys */
	{ "controls.forge_up", _config_string, "\"Space\"", "HALO_KEY_FORGE_UP", _environment_value, _platform_desktop,
		"Forge's monitor: fly up." },
	{ "controls.forge_down", _config_string, "\"Left Ctrl, C\"", "HALO_KEY_FORGE_DOWN", _environment_value, _platform_desktop,
		"Forge's monitor: fly down." },
	{ "controls.forge_fast", _config_string, "\"Left Shift\"", "HALO_KEY_FORGE_FAST", _environment_value, _platform_desktop,
		"Forge's monitor: fly four times as fast while held." },
	{ "controls.forge_grab", _config_string, "\"Mouse Left\"", "HALO_KEY_FORGE_GRAB", _environment_value, _platform_desktop,
		"Forge's monitor: grab what the crosshair is on, and let go of what is\nheld." },
	{ "controls.forge_rotate", _config_string, "\"Mouse Right\"", "HALO_KEY_FORGE_ROTATE", _environment_value, _platform_desktop,
		"Forge's monitor: while held with something held, the mouse turns it\n(rotate mode)." },
	{ "controls.forge_nearer", _config_string, "\"Wheel Down\"", "HALO_KEY_FORGE_NEARER", _environment_value, _platform_desktop,
		"Forge's monitor: what is held comes nearer." },
	{ "controls.forge_farther", _config_string, "\"Wheel Up\"", "HALO_KEY_FORGE_FARTHER", _environment_value, _platform_desktop,
		"Forge's monitor: what is held goes farther away." },
	{ "controls.forge_copy", _config_string, "\"F\"", "HALO_KEY_FORGE_COPY", _environment_value, _platform_desktop,
		"Forge's monitor: a copy of what is held or aimed at, held." },
	{ "controls.forge_delete", _config_string, "\"Delete, X\"", "HALO_KEY_FORGE_DELETE", _environment_value, _platform_desktop,
		"Forge's monitor: delete what is held or aimed at." },
	{ "controls.forge_upright", _config_string, "\"U\"", "HALO_KEY_FORGE_UPRIGHT", _environment_value, _platform_desktop,
		"Forge's monitor: set what is held or aimed at upright." },
	{ "controls.forge_speed", _config_string, "\"Q\"", "HALO_KEY_FORGE_SPEED", _environment_value, _platform_desktop,
		"Forge's monitor: the next flying speed; in rotate mode, the next\nrotation snap." },
	{ "controls.forge_nudge", _config_string, "\"N\"", "HALO_KEY_FORGE_NUDGE", _environment_value, _platform_desktop,
		"Forge's monitor: in rotate mode, nudge mode on or off." },
	{ "controls.forge_menu", _config_string, "\"E\"", "HALO_KEY_FORGE_MENU", _environment_value, _platform_desktop,
		"Forge's monitor: the Forge menu (objects, properties, layouts, options)." },
	{ "controls.forge_monitor", _config_string, "\"M\"", "HALO_KEY_FORGE_MONITOR", _environment_value, _platform_desktop,
		"Forge: switch between the monitor and playing." },
#endif

#ifdef HALO_GUIDE
	/* ---- DELTA (port/linux/game/guide.c); an older version's guide.* and
	controls.guide names go on under these (config_renamed) */
#ifdef __APPLE__
	/* (a Mac keeps F3 for Mission Control and the F keys for itself unless
	fn is held: the backslash key too, which nothing else takes) */
	{ "controls.delta", _config_string, "\"F3, Backslash\"", "HALO_KEY_DELTA", _environment_value, _platform_all,
		"The keys that open and close the Delta Guide, separated by commas: F3\n"
		"to F8, or another key the game doesn't use. A Mac takes F3 for Mission\n"
		"Control unless fn is held, so the backslash key (Backslash) opens it\n"
		"too." },
#else
	{ "controls.delta", _config_string, "\"F3\"", "HALO_KEY_DELTA", _environment_value, _platform_all,
		"The keys that open and close the Delta Guide, separated by commas: F3\n"
		"to F8, or another key the game doesn't use." },
#endif
	{ "controls.delta_button", _config_boolean, "true", "HALO_DELTA_BUTTON", _environment_value, _platform_all,
		"Open the Delta Guide with the controller's Guide button, where\n"
		"Chupathingy can read it (Steam and the Xbox Game Bar may keep it for\n"
		"themselves)." },
	{ "delta.confirm_button", _config_string, "\"bottom\"", "HALO_DELTA_CONFIRM_BUTTON", _environment_value,
		_platform_all,
		"The button that picks in the Delta Guide: \"bottom\", the Xbox's A,\n"
		"or \"right\", as Nintendo's pads have it (the bottom one goes back).\n"
		"The game's own menus keep the Xbox's." },
	{ "delta.rumble", _config_boolean, "false", "HALO_DELTA_RUMBLE", _environment_value, _platform_all,
		"A short buzz on the controller when a press in the Delta Guide can do\n"
		"nothing there. Off by default, as the game's own menus have none." },
	{ "delta.hold_back", _config_boolean, "false", "HALO_DELTA_HOLD_BACK", _environment_value, _platform_all,
		"Open the Delta Guide by holding Back for about half a second in the\n"
		"menus. While on, the menus get a Back tap once it is let go, never a\n"
		"hold. Off by default: the Xbox's Back acts on press." },
	{ "delta.pause_menu", _config_boolean, "true", "HALO_DELTA_PAUSE_MENU", _environment_value, _platform_all,
		"Put the Delta Guide in the pause menu of a multiplayer game or a\n"
		"network co-op game, in every menu set. A campaign played on one\n"
		"machine has none." },
#if defined(HALO_ANDROID) || defined(HALO_VITA_CONSOLE)
	/* (a touch screen has no Guide button, and its controls hide in the
	menus: the rows are the way in there. The Vita: no Guide button either;
	SELECT with D-pad down opens it too, vita_xinput.c) */
	{ "delta.menu_item", _config_boolean, "true", "HALO_DELTA_MENU_ITEM", _environment_value, _platform_all,
		"Put the Delta Guide on the main menu and the Multiplayer menu, in\n"
		"every menu set. On by default on Android, where a touch screen has no\n"
		"Guide button. Takes effect the next time the menus load." },
#else
	{ "delta.menu_item", _config_boolean, "false", "HALO_DELTA_MENU_ITEM", _environment_value, _platform_all,
		"Put the Delta Guide on the main menu and the Multiplayer menu, in\n"
		"every menu set. Off by default: a note on the main menu says how to\n"
		"open it. Takes effect the next time the menus load." },
#endif
	{ "delta.hint_shown", _config_integer, "0", "HALO_DELTA_HINT_SHOWN", _environment_value, _platform_all,
		"How many times the main menu has said how to open the Delta Guide\n"
		"(it says so once each time Chupathingy starts, while delta.menu_item\n"
		"is off)." },
	{ "delta.guide_background", _config_string, "\"auto\"", "HALO_DELTA_GUIDE_BACKGROUND", _environment_value,
		_platform_all,
		"What the Delta Guide draws behind its panel: \"plain\" (a dark\n"
		"shade over the game), \"cellwall\" (the Xbox dashboard's cell wall,\n"
		"in the theme's colors) or \"auto\" (the cell wall with Dashboard\n"
		"Green, the shade with the others). A change shows at once." },
	{ "delta.notify_in_game", _config_boolean, "false", "HALO_DELTA_NOTIFY_IN_GAME", _environment_value,
		_platform_all,
		"Show the Delta Guide's notifications during a game. They always show\n"
		"in the menus." },
	{ "delta.notify_online", _config_boolean, "false", "HALO_DELTA_NOTIFY_ONLINE", _environment_value,
		_platform_all,
		"Show a notification in the menus when a friend comes online." },
	{ "delta.bring_party", _config_boolean, "true", "HALO_DELTA_BRING_PARTY", _environment_value,
		_platform_all,
		"When you lead a party, it follows you into the games you join or\n"
		"host." },
	{ "delta.follow_leader", _config_string, "\"ask\"", "HALO_DELTA_FOLLOW_LEADER", _environment_value,
		_platform_all,
		"When you're in a party and its leader goes to a game: \"ask\" (a few\n"
		"seconds to stay, then you follow; in a game you stay unless you press\n"
		"join), \"always\" (you follow when the seconds run out, in a game\n"
		"too) or \"never\"." },
#endif
#ifdef HALO_CAPTURE
	/* ---- screenshots (capture.c) */
	{ "controls.screenshot", _config_string, "\"F9\"", "HALO_KEY_SCREENSHOT", _environment_value, _platform_desktop,
		"The key that saves a screenshot to the screenshots folder, beside\n"
		"maps. Print Screen always does too." },
	{ "controls.capture_buttons", _config_boolean, "false", "HALO_CAPTURE_BUTTONS", _environment_value,
		_platform_desktop,
		"Take a screenshot with a controller too: its Share button, or Back\n"
		"and the right stick pressed together. Back and the left stick save a\n"
		"clip." },
	{ "controls.clip", _config_string, "\"F10\"", "HALO_KEY_CLIP", _environment_value, _platform_desktop,
		"The key that saves the last clips.seconds of the game to the clips\n"
		"folder, beside maps, when clips.enabled is on." },
	{ "clips.enabled", _config_boolean, "false", "HALO_CLIPS", _environment_value, _platform_desktop,
		"Keep the last clips.seconds of the game in memory, so that\n"
		"controls.clip can save them as a video. Read when Chupathingy starts." },
	{ "clips.seconds", _config_integer, "30", "HALO_CLIPS_SECONDS", _environment_value, _platform_desktop,
		"How many seconds a clip keeps, from 5 to 120. Read when Chupathingy\n"
		"starts." },
#endif
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
	/* ---- films */
	{ "films.record", _config_boolean, "true", "HALO_FILMS_RECORD", _environment_value, _platform_all,
		"Record films of your last games in the films folder, beside your\n"
		"saves: split screen and games with bots for now. false records\n"
		"nothing. Read when Chupathingy starts." },
	{ "films.keep", _config_integer, "25", "HALO_FILMS_KEEP", _environment_value, _platform_all,
		"How many recorded films are kept. The oldest go first." },
#endif

	/* ---- chat */
	{ "chat.enabled", _config_boolean, "true", "HALO_CHAT", _environment_value, _platform_all | _platform_xbox,
		"Text chat with Chupathingy players. T talks to everyone, and Y to your\n"
		"team." },
	{ "chat.show", _config_string, "\"all\"", "HALO_CHAT_SHOW", _environment_value, _platform_all | _platform_xbox,
		"Whose chat lines you see: \"all\", \"team\" or \"off\"." },
	{ "chat.filter", _config_string, "\"mask\"", "HALO_CHAT_FILTER", _environment_value, _platform_all | _platform_xbox,
		"What happens to blocked words in chat. \"mask\" stars them out. \"hide\"\n"
		"hides the line. \"show\" shows it." },
	{ "chat.filter_file", _config_string, "\"chat_filter.txt\"", "HALO_CHAT_FILTER_FILE", _environment_value,
		_platform_all,
		"A file of your own blocked words in the save folder, one per line.\n"
		"Write \"whole <word>\" to block only the whole word. Lines that start\n"
		"with # are comments." },
	{ "chat.colors", _config_boolean, "true", "HALO_CHAT_COLORS", _environment_value, _platform_all | _platform_xbox,
		"Show the color codes in names and chat lines (\"^1\" red, \"^2\" green and\n"
		"so on, as Chimera players write them). Off shows them in the usual\n"
		"colors. The codes are hidden either way." },
	{ "chat.streamer_mode", _config_boolean, "false", "HALO_CHAT_STREAMER_MODE", _environment_value, _platform_all | _platform_xbox,
		"Show other players in chat by their team's name. Blocked words are\n"
		"always starred out." },
	{ "chat.quick_messages", _config_string,
		"\"Nice shot|Need backup|On my way|Thanks|Good game|Sorry\"", "HALO_CHAT_QUICK_MESSAGES",
		_environment_value, _platform_all | _platform_xbox,
		"Quick messages for the controller, separated by |. D-pad up picks one,\n"
		"and D-pad down sends it. Leave it empty for none." },
	{ "chat.quick_all_button", _config_string, "\"off\"", "HALO_CHAT_QUICK_ALL_BUTTON", _environment_value,
		_platform_all | _platform_xbox,
		"Hold this button while D-pad down sends a quick message, and it goes\n"
		"to everyone instead of your team: \"back\", \"white\", \"black\" or\n"
		"\"off\"." },

	/* ---- game */
	{ "game.start_with_one_player", _config_boolean, DEFAULT_START_ALONE, "HALO_START_WITH_ONE_PLAYER", _environment_value,
		_platform_all | _platform_xbox,
		"Let a game you host start with only you. Others can join while it\n"
		"is on. With two players or more, a team game still waits for a\n"
		"player on each team. false waits for a second player, as on the Xbox." },
	{ "game.unlock_all_levels", _config_boolean, "false", "HALO_UNLOCK_ALL_LEVELS", _environment_value, _platform_all | _platform_xbox,
		"New profiles start with every campaign level unlocked." },
	{ "game.weapon_tracking_fix", _config_boolean, "false", "HALO_WEAPON_TRACKING_FIX", _environment_value,
		_platform_all | _platform_xbox,
		"true: a new weapon starts with no tracked object. false (the default):\n"
		"it starts tied to whatever object is in the first slot until a tracking\n"
		"trigger finishes, as on the Xbox. No stock weapon has a tracking trigger." },
	{ "game.language", _config_string, "\"\"", "HALO_LANGUAGE", _environment_value, _platform_all,
		"The game's language: \"ja\", \"de\", \"fr\", \"es\" or \"it\". Leave it\n"
		"empty for English." },
	{ "game.console_log", _config_string, "\"important\"", "HALO_CONSOLE_LOG", _environment_value, _platform_all | _platform_xbox,
		"What the console shows on screen: \"important\", \"all\" or \"none\".\n"
		"debug.txt always has every line." },
	/* (the setup screen's builds pick a pack's menus with launcher.mode, and
	set this one for the run, launcher.c: there it is the game's own, left
	out of a new file and never added to an older one, while an older
	file's line and HALO_PACK_MENUS still set it) */
	{ "game.pack_menus", _config_string, "\"\"", "HALO_PACK_MENUS", _environment_value,
		_platform_all | _platform_xbox | CONFIG_PACK_MENUS_OLD,
		"Play with a map pack's own menus, named by the pack's folder. \"cex\"\n"
		"uses assets_halo/cex/ui.map, the menus of Halo CE+ Xbox. Leave it empty\n"
		"for the game's own menus. Restart Chupathingy after a change." },
	{ "game.downloaded_maps", _config_string, "\"\"", "HALO_DOWNLOADED_MAPS", _environment_value,
		_platform_all | _platform_server,
		"Maps treated as downloaded, separated by commas, like\n"
		"bloodgulch,hugeass@ce. \"*\" means all of them. Their scripts can't\n"
		"change your settings or other players' games." },
	{ "game.move_old_map_folders", _config_string, "\"ask\"", "HALO_MOVE_OLD_MAP_FOLDERS", _environment_value,
		_platform_all,
		"Move maps from the old maps/ce and md_maps folders to assets_halo/ce\n"
		"and assets_halo/md: \"ask\", \"yes\" or \"no\"." },
	{ "game.bomb_spawns", _config_string, "\"\"", "HALO_BOMB_SPAWNS", _environment_value, _platform_all | _platform_server,
		"Where the bomb goes in a Bomb or Grifball game you host. Use it on\n"
		"maps where the spot halfway between the goals plays badly. Each entry\n"
		"is \"<map> <x> <y> [<z>]\", and commas separate entries. Name the map\n"
		"as a playlist does, like bloodgulch or timberland@ce. The bomb rests\n"
		"on the first ground under the point. With a z, that search starts a\n"
		"little above it. A map not listed uses the game's own spot. On Blood\n"
		"Gulch that is halfway between its teleporters' exits. On other maps\n"
		"it is halfway between the goals." },
	{ "game.bomb_arm_time", _config_real, "1.0", "HALO_BOMB_ARM_TIME", _environment_value, _platform_all | _platform_server,
		"In a Bomb or Grifball game you host, the seconds the bomb takes to arm\n"
		"once it is planted in the enemy goal, up to 10. A defender who reaches\n"
		"it in time saves it, and it resets with no score. Otherwise it goes\n"
		"off and scores. 0 scores the moment it is planted." },
	{ "game.bomb_open_pitch_speed", _config_integer, "0", "HALO_BOMB_OPEN_PITCH_SPEED", _environment_value,
		_platform_all | _platform_server,
		"Everyone's speed in a Grifball: Open Pitch game you host, in percent,\n"
		"from 50 to 200. The carrier's extra 115% stops at 200. 0 uses the\n"
		"game type's own, 175." },
	{ "game.bomb_open_pitch_carrier_health", _config_integer, "0", "HALO_BOMB_OPEN_PITCH_CARRIER_HEALTH",
		_environment_value, _platform_all | _platform_server,
		"The bomb carrier's health in a Grifball: Open Pitch game you host, in\n"
		"percent of everyone's, from 10 to 400. 0 uses the game type's own,\n"
		"400. With 400 resistance too, the carrier lives through one melee\n"
		"hit, not two." },
	{ "game.bomb_open_pitch_carrier_resistance", _config_integer, "0",
		"HALO_BOMB_OPEN_PITCH_CARRIER_RESISTANCE", _environment_value, _platform_all | _platform_server,
		"The bomb carrier's damage resistance in a Grifball: Open Pitch game\n"
		"you host, in percent, from 25 to 400. At 150 they take two thirds of\n"
		"the damage. 0 uses the game type's own, 400." },
	{ "game.bomb_open_pitch_carrier_shields", _config_string, "\"none\"", "HALO_BOMB_OPEN_PITCH_CARRIER_SHIELDS",
		_environment_value, _platform_all | _platform_server,
		"The bomb carrier's shields in a Grifball: Open Pitch game you host:\n"
		"\"none\", \"normal\" or \"overshield\". Everyone else has none." },
	{ "game.bomb_open_pitch_fumble", _config_boolean, "true", "HALO_BOMB_OPEN_PITCH_FUMBLE", _environment_value,
		_platform_all | _platform_server,
		"In a Grifball: Open Pitch game you host, a melee hit that doesn't kill\n"
		"the bomb carrier knocks the bomb out of their hands." },
#if defined(HALO_HALO2)
	/* (Halo 2 mode's Subtitles: h2_menu.c's screen writes it, h2_script_text.c
	shows a cutscene's lines only when it is "on") */
	{ "game.h2_subtitles", _config_string, "\"auto\"", "HALO_H2_SUBTITLES", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: the Subtitles choice in Halo 2's settings, \"auto\"\n"
		"(the default, Automatic), \"on\" or \"off\". Cutscene lines show only\n"
		"when it is \"on\"." },
	/* (Halo 2 mode's chosen skulls: h2_skulls.c's chosen_mask reads it once,
	h2_skull_choose writes it as the Campaign screen's EXTRAS change) */
	{ "game.h2_skulls", _config_integer, "0", "HALO_H2_SKULLS", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: the skulls chosen in the Campaign screen's EXTRAS, a\n"
		"mask: 1 Envy, 2 Grunt Birthday Party, 4 Assassins, 8 Thunderstorm, 16\n"
		"Famine, 32 IWHBYD, 64 Blind, 128 Ghost, 256 Black Eye, 512 Catch, 1024\n"
		"Sputnik, 2048 Iron, 4096 Mythic, 8192 Anger, 16384 Whuppopotamus. 0,\n"
		"the default, is none. Campaign levels only." },
	/* (h2_level.c's h2_level_blue_windshield) */
	{ "game.h2_blue_windshield", _config_boolean, "false", "HALO_H2_BLUE_WINDSHIELD", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: true draws a vehicle's glass as earlier versions did,\n"
		"a blue sheet with the reflection added, in place of Halo 2's tinted\n"
		"glass. From the next level." },
#endif
	{ "game.defaults_answered", _config_integer, "0", "HALO_DEFAULTS_ANSWERED", _environment_value, _platform_all,
		"Chupathingy sets this after it asks about changed defaults.\n"
		"Don't edit it." },

#ifdef HALO_LUA
	/* ---- lua: mods' scripts for Chimera's Lua API (port/linux/game/lua_scripting.c):
	the desktop builds' and the native 64-bit Android build's (HALO_LUA) */
	{ "lua.scripts", _config_boolean, "true", "HALO_LUA_SCRIPTS", _environment_value, _platform_all,
		"Run Lua scripts made for Chimera: yours, from chimera/lua (laid out\n"
		"as Chimera's) or lua beside maps/, and a map's own (Bigass has one).\n"
		"They run sandboxed. A map pack's own are in lua/<pack>, like\n"
		"lua/spv3; a pack mode's own run in that mode even with this off." },
	{ "lua.twiddlings", _config_boolean, "true", "HALO_LUA_TWIDDLINGS", _environment_value, _platform_all,
		"Let those scripts read and change the game's memory, translated\n"
		"from Halo PC's. false makes every read 0 and refuses every write." },
#endif

	/* ---- network */
	{ "network.online", _config_boolean, "true", "HALO_NET_ONLINE", _environment_value,
		_platform_all | _platform_xbox | _platform_server, ONLINE_HELP },
	{ "network.host_public", _config_boolean, "true", "HALO_NET_HOST_PUBLIC", _environment_value, _platform_all,
		"New internet games you host start as PUBLIC. false starts them as\n"
		"PRIVATE." },
	{ "network.direct_ip_host", _config_boolean, "false", "HALO_NET_DIRECT_IP_HOST", _environment_value,
		_platform_all | _platform_server,
		"Games you host answer game searches from internet addresses (no\n"
		"more than four answers a second). Off, only your local network's and\n"
		"internet play's searches are answered." },
	{ "network.coop_public", _config_boolean, "false", "HALO_NET_COOP_PUBLIC", _environment_value, _platform_all,
		"New online co-op games start as PUBLIC. false starts them as PRIVATE.\n"
		"PUBLIC in a co-op game's GAME SETUP writes its choice here." },
	{ "network.host_cheats", _config_boolean, "false", "HALO_NET_HOST_CHEATS", _environment_value,
		_platform_all | _platform_server, HOST_CHEATS_HELP },
	{ "network.host_console_objects", _config_integer, "32", "HALO_NET_HOST_CONSOLE_OBJECTS", _environment_value,
		_platform_all | _platform_server, HOST_CONSOLE_OBJECTS_HELP },
	{ "network.tunnel_port", _config_integer, DEFAULT_TUNNEL_PORT, "HALO_NET_TUNNEL_PORT", _environment_value,
		_platform_all | _platform_xbox | _platform_server,
		"The UDP port for internet play. Forward it on your router if players\n"
		"can't join your games. 0 picks a new port each run." },
	{ "network.allow_upnp", _config_boolean, "true", "HALO_NET_ALLOW_UPNP", _environment_value,
		_platform_all | _platform_server,
		"Ask your router to forward the internet play port (UPnP)." },
	{ "network.map_downloads", _config_string, "\"ask\"", "HALO_NET_MAP_DOWNLOADS", _environment_value,
		_platform_all,
		"Download a missing Custom Edition map from the community repositories,\n"
		"and a playlist's missing maps from its verified map set: \"ask\",\n"
		"\"always\" or \"never\". \"never\" downloads no maps, but the\n"
		"blacklist of maps that crash games is still fetched and checked (see\n"
		"network.maps_url)." },
#ifdef HALO_HOST_MAP_DOWNLOADS
	{ "network.map_downloads_from_host", _config_string, "\"ask\"", "HALO_NET_MAP_DOWNLOADS_FROM_HOST",
		_environment_value, _platform_all,
		"When neither the community repositories nor Chupathingy maps have a\n"
		"missing Custom Edition map, get it from the game's host: \"off\",\n"
		"\"ask\" or \"always\". Left at the default, the game asks the first\n"
		"time (Allow or Don't allow) and writes your answer here; set to\n"
		"\"ask\", it asks each time. Maps from hosts come straight from them,\n"
		"not from us, and we haven't checked them. Blocked maps stay blocked,\n"
		"and no map comes from a host until the blacklist is loaded." },
	{ "network.map_downloads_from_host_limit", _config_integer, "512", "HALO_NET_MAP_DOWNLOADS_FROM_HOST_LIMIT",
		_environment_value, _platform_all,
		"The largest map taken from a game's host, in MB: 16 to 768." },
#endif
	{ "network.maps_url", _config_string, "\"https://maps.chupathingy.org\"", "HALO_NET_MAPS_URL", _environment_value,
		_platform_all,
		"Chupathingy maps, where a missing map is looked for when the community\n"
		"repositories don't have it, and where the blacklist of maps that crash\n"
		"games comes from. Its index is signed, so a copy of it elsewhere works\n"
		"too. Leave it empty to turn it off: nothing is fetched from it and no\n"
		"map is blocked." },
	{ "network.spv3_news_url", _config_string, "\"https://raw.githubusercontent.com/Masterz1337/SPV3.4/main/news.json\"",
		"HALO_NET_SPV3_NEWS_URL", _environment_value, _platform_all,
		"SPV3's news and file list, as SPV3.4's own launcher reads them. The\n"
		"setup screen shows the news and how many of your SPV3 files have\n"
		"updates, and opens SPV3's page to get them. Leave it empty to turn it\n"
		"off: nothing is fetched from it." },
	/* (network.map_downloads's since v0.9.3: read while it isn't set, and
	HALO_NET_PLAYLIST_DOWNLOADS over both, config_playlist_downloads) */
	{ "network.playlist_downloads", _config_string, "\"ask\"", "HALO_NET_PLAYLIST_DOWNLOADS", _environment_value,
		_platform_all | _platform_old,
		"Used when network.map_downloads isn't set. When you join a playlist's\n"
		"game, offer its missing maps from the playlist's verified map set:\n"
		"\"ask\", \"always\" or \"never\"." },
	{ "network.join_from_clipboard", _config_string, "\"never\"", "HALO_NET_JOIN_FROM_CLIPBOARD", _environment_value,
		_platform_all,
		"What to do with an invite link on the clipboard when Chupathingy\n"
		"comes to the front: \"ask\", \"always\" to join it, or \"never\"." },
	{ "network.copy_to_clipboard", _config_boolean, "false", "HALO_NET_COPY_TO_CLIPBOARD", _environment_value,
		_platform_all,
		"Put a game's invite link on the clipboard when you start hosting it.\n"
		"With false, the log has the link." },
	{ "network.public_lobby", _config_boolean, "true", "HALO_NET_PUBLIC_LOBBY", _environment_value,
		_platform_all | _platform_server, PUBLIC_LOBBY_HELP },
	{ "network.doorbell", _config_boolean, "true", "HALO_NET_DOORBELL", _environment_value, _platform_all,
		"With your copy linked to Delta, hear invites, friend requests and\n"
		"friends coming online right away instead of on the next check. The\n"
		"site rings a doorbell only this copy knows; nothing personal goes\n"
		"through it. false checks on the usual schedule only." },
	{ "network.ping_games", _config_boolean, "true", "HALO_NET_PING_GAMES", _environment_value, _platform_all,
		"Ping the hosts listed in Online Games. false shows estimated pings\n"
		"only." },
	{ "network.chat", _config_string, "\"on\"", "HALO_NET_CHAT", _environment_value, _platform_all,
		"Text chat in games you host: \"on\", \"team\" or \"off\"." },
	{ "network.chat_filter", _config_boolean, "true", "HALO_NET_CHAT_FILTER", _environment_value, _platform_all,
		"In games you host, block chat lines that have blocked words." },
	{ "network.chat_legacy", _config_boolean, "true", "HALO_NET_CHAT_LEGACY", _environment_value, _platform_all,
		"In games you host, let OpenCE players chat too while network.chat is\n"
		"on. Their own text chat is bridged in." },
	{ "network.chat_announcer", _config_boolean, "false", "HALO_NET_CHAT_ANNOUNCER", _environment_value,
		_platform_all,
		"In games you host, the chat repeats the announcer's multi-kills and\n"
		"sprees: \"Player1 got a Double Kill!\". Off, as retail had none." },
	{ "network.opence_welcome", _config_boolean, "false", "HALO_NET_OPENCE_WELCOME", _environment_value,
		_platform_all,
		"In games you host, tell each OpenCE player once, in their chat, that\n"
		"this is a Chupathingy game. Chupathingy players never see it." },
	{ "network.opensauce_coop", _config_boolean, "false", "HALO_NET_OPENSAUCE_COOP", _environment_value,
		_platform_desktop,
		"Let OpenSauce campaign maps (SPV3's missions) be hosted for co-op.\n"
		"Not everything they need is kept in step between the players yet." },
	{ "network.keep_parties_together", _config_boolean, "true", "HALO_NET_KEEP_PARTIES_TOGETHER", _environment_value,
		_platform_all,
		"In team games you host, put a party's players on one team when the\n"
		"teams stay even." },
	{ "network.team_change", _config_string, "\"off\"", "HALO_NET_TEAM_CHANGE", _environment_value,
		_platform_all,
		"Team changes in team games you host: \"off\" (players keep their team,\n"
		"as on the Xbox), \"balanced\" or \"allow\"." },
	{ "network.team_change_margin", _config_integer, "1", "HALO_NET_TEAM_CHANGE_MARGIN", _environment_value,
		_platform_all,
		"For \"balanced\": how many more players one team may have, from 0 to\n"
		"16." },
	{ "network.allow_player_names", _config_boolean, "false", "HALO_NET_ALLOW_PLAYER_NAMES", _environment_value, _platform_all,
		"In games you host, let players show names above heads\n"
		"(display.player_names). Off plays as the Xbox did: a name shows only\n"
		"on the player aimed at." },
	{ "network.allow_shield_look", _config_boolean, "false", "HALO_NET_ALLOW_SHIELD_LOOK", _environment_value,
		_platform_all,
		"In games you host, let players draw the Enhanced shield look\n"
		"(display.shield_look). Off keeps the Classic look for everyone, as\n"
		"the Xbox did. Online co-op always lets players choose." },
	{ "network.allow_follow_camera", _config_boolean, "false", "HALO_NET_ALLOW_FOLLOW_CAMERA", _environment_value,
		_platform_all,
		"In games you host, let players watch a living player's view while\n"
		"they wait to respawn (display.follow_camera). Off plays as the Xbox\n"
		"did: the death camera alone." },
#ifdef HALO_HALO2
	/* (Halo 3 mode only: port/linux/game/halo2/h3_host_migration.c) */
	{ "network.host_migration", _config_boolean, "true", "HALO_NET_HOST_MIGRATION", _environment_value,
		_platform_all,
		"Halo 3 games a player hosts: when the host leaves or is lost, another\n"
		"player's machine takes the game over and it goes on. A host with it\n"
		"on tells its players each other's addresses; a player with it on can\n"
		"become the host. The host's bots, the lobby and the scores move too.\n"
		"LAN games only for now. On by default; off ends the game when the\n"
		"host leaves." },
#endif
	{ "network.late_join_hold", _config_boolean, "false", "HALO_NET_LATE_JOIN_HOLD", _environment_value,
		_platform_all,
		"In games you host, players who join a game in progress watch until\n"
		"the next game starts. Off spawns them at once, as Halo does." },
	{ "network.item_respawn", _config_integer, "0", "HALO_NET_ITEM_RESPAWN", _environment_value, _platform_all,
		"In games you host (and games you play alone), the seconds between\n"
		"weapon and powerup respawns, from 1 to 600. 0 (the default) keeps\n"
		"each map's own times, as on the Xbox." },
	{ "network.host_spectates", _config_boolean, "false", "HALO_NET_HOST_SPECTATES", _environment_value, _platform_all,
		"In network games you host, your players watch and never spawn: a\n"
		"neutral host without a dedicated server. Off by default." },
	{ "network.air_turn_aim", _config_boolean, "false", "HALO_NET_AIR_TURN_AIM", _environment_value,
		_platform_all,
		"In games you host (and games you play alone), a shot fired while\n"
		"turned around in mid-air goes where you aim (the \"180 glitch\" fixed).\n"
		"Off plays as the Xbox did: the shot leaves at an angle." },
#if HALO_MPBOTS
	/* ---- the multiplayer bots (port/linux/game/mpbots.c, mpbots_lobby.c) */
	{ "mpbots.count", _config_integer, VITA_MPBOTS_COUNT_DEFAULT, "HALO_MPBOTS_COUNT", _environment_value, _platform_all,
		"Computer players (bots) in a split screen multiplayer game, or in a\n"
		"system link game you host: 0 (the default) to 15 join its lobby with\n"
		"the players, as far as the game has room. In a game you host, the\n"
		"bots fill the slots left, so 15 fills a 16 player game. On the\n"
		"original Xbox, a build with the bots in it (Warthog's --xbox-bots)\n"
		"takes their memory only while it hosts a game with them." },
	{ "mpbots.public", _config_boolean, "false", "HALO_MPBOTS_PUBLIC", _environment_value,
		_platform_all | _platform_xbox,
		"Bots in the public internet games you host too (the ones anyone may\n"
		"join from the game list). false (the default) keeps them to split\n"
		"screen and system link games, and private ones." },
	{ "mpbots.dedicated", _config_boolean, "false", "HALO_MPBOTS_DEDICATED", _environment_value, _platform_desktop,
		"Bots on a dedicated server too: mpbots.count of them wait in its\n"
		"lobby and play its games, a slot kept free for the next person, one\n"
		"leaving as each person joins. The game list counts people alone, and\n"
		"a server with only bots waits as an empty one does. false (the\n"
		"default): none, as before. Never on a matchmaking server." },
	{ "mpbots.teams", _config_string, "\"even\"", "HALO_MPBOTS_TEAMS", _environment_value,
		_platform_all | _platform_xbox,
		"In a split screen team game: \"even\" puts the bots on both teams,\n"
		"evening them with the players; \"against\" puts them all on the team\n"
		"the players are not on." },
	{ "mpbots.skill", _config_string, "\"normal\"", "HALO_MPBOTS_SKILL", _environment_value,
		_platform_all | _platform_xbox,
		"How well the bots play: \"easy\", \"normal\", \"heroic\" or \"legendary\",\n"
		"scaled as Halo CE's difficulty scales its AI: how soon they react, how\n"
		"well they aim and fire, their grenades and blows, their damage to\n"
		"players and how much players' damage hurts them." },
	{ "mpbots.vehicles", _config_boolean, "true", "HALO_MPBOTS_VEHICLES", _environment_value,
		_platform_all | _platform_xbox,
		"The bots drive and ride the map's vehicles (Warthogs, Ghosts and\n"
		"Scorpions) to goals a long way off; false keeps them on foot." },
	{ "mpbots.routes", _config_string, "\"direct\"", "HALO_MPBOTS_ROUTES", _environment_value,
		_platform_all | _platform_xbox,
		"The ways the bots go to their goals: \"direct\" (the shortest way),\n"
		"\"lanes\" (the attackers spread over the map's side lanes, flanking) or\n"
		"\"mixed\" (most direct, a few on the side lanes)." },
#endif
#ifdef HALO_PORT_VOICE
	/* ---- voice chat in games you host (port/linux/game/voice_game.c) */
	{ "network.voice", _config_boolean, "true", "HALO_NET_VOICE", _environment_value, _platform_all,
		"Relay voice chat in games you host. Only players who turned voice on\n"
		"talk or hear it." },
	{ "network.voice_team", _config_boolean, "true", "HALO_NET_VOICE_TEAM", _environment_value, _platform_all,
		"In games you host, players may talk to their team." },
	{ "network.voice_proximity", _config_boolean, "true", "HALO_NET_VOICE_PROXIMITY", _environment_value,
		_platform_all,
		"In games you host, players may talk to anyone near them." },
	{ "network.voice_everyone", _config_boolean, "false", "HALO_NET_VOICE_EVERYONE", _environment_value,
		_platform_all,
		"In games you host, players may talk to everyone in the game." },
	{ "network.voice_party", _config_boolean, "true", "HALO_NET_VOICE_PARTY", _environment_value, _platform_all,
		"In games you host, players may talk to their party." },
	{ "network.voice_lobby", _config_boolean, "true", "HALO_NET_VOICE_LOBBY", _environment_value, _platform_all,
		"In games you host, everyone hears everyone in the lobby and after a\n"
		"game." },
	{ "network.voice_range", _config_integer, "15", "HALO_NET_VOICE_RANGE", _environment_value, _platform_all,
		"How near is near for proximity voice, in world units (5 to 100)." },
	{ "network.voice_kbps", _config_integer, "24", "HALO_NET_VOICE_KBPS", _environment_value, _platform_all,
		"Voice quality in games you host, in kbps (8 to 64). Higher costs you\n"
		"more upload: about 10 KB/s for each talker and each listener at 24." },
#endif
	{ "network.block_mouse_aim_assist", _config_boolean, "false", "HALO_NET_BLOCK_MOUSE_AIM_ASSIST", _environment_value,
		_platform_all | _platform_server,
		"Turn off mouse aim assist for everyone in games you host." },
	{ "network.hit_line_of_sight", _config_boolean, "false", "HALO_NET_HIT_LINE_OF_SIGHT", _environment_value,
		_platform_all | _platform_server,
		"In games you host, hits through walls are checked and logged; on,\n"
		"they are also refused: the shot (or the explosion) needs a clear\n"
		"line to its target. Off (the default) while the check is reworked." },
#ifdef HALO_HALO2
	/* (Halo 2 mode, network_damage.c, #4042) */
	{ "network.hit_line_of_sight_halo2", _config_boolean, "true", "HALO_NET_HIT_LINE_OF_SIGHT_HALO2",
		_environment_value, _platform_all | _platform_server,
		"In Halo 2 games you host, refuse hits through walls, as\n"
		"network.hit_line_of_sight does, whatever it says (on by default).\n"
		"Off: Halo 2 games follow network.hit_line_of_sight. Halo 1 and\n"
		"Halo 3 games follow network.hit_line_of_sight alone." },
#endif
	{ "network.max_machines_per_address", _config_integer, "0", "HALO_NET_MAX_MACHINES_PER_ADDRESS",
		_environment_value, _platform_all,
		"In games you host, the most machines that may join from one internet\n"
		"address, from 1 to 16. 0 means no limit. Players on your local\n"
		"network are never limited." },
	{ "network.late_join_wait", _config_integer, "5", "HALO_NET_LATE_JOIN_WAIT", _environment_value,
		_platform_all | _platform_server | _platform_xbox | _platform_console_gl,
		"In games you host, how many seconds a machine that joins a game in\n"
		"progress waits after its first player is in, so the players on its\n"
		"other controllers can join too (split screen), from 0 to 30. It starts\n"
		"sooner when it has four players, or as many as it says it has. 0\n"
		"starts it at once." },
	{ "network.pregame_load_timeout", _config_integer, "90", "HALO_NET_PREGAME_LOAD_TIMEOUT", _environment_value,
		_platform_all | _platform_server | _platform_xbox | _platform_console_gl,
		"In games you host, how many seconds past the lobby's countdown a\n"
		"machine may take to load the map before it is dropped and the game\n"
		"starts without it, from 0 to 3600. 0 waits for ever." },
	{ "network.lobby_timeout", _config_integer, "30", "HALO_NET_LOBBY_TIMEOUT", _environment_value,
		_platform_all | _platform_server | _platform_xbox | _platform_console_gl,
		"In games you host, how many seconds a machine in the lobby that has\n"
		"the map may be silent before it is dropped (frozen, or its network\n"
		"gone), from 0 to 3600. 0 never drops it." },
	{ "network.coop_friendly_fire", _config_string, "\"on\"", "HALO_NET_COOP_FRIENDLY_FIRE", _environment_value,
		_platform_all,
		"Friendly fire in online co-op: \"off\", \"on\", \"shields_only\" or\n"
		"\"explosives_only\"." },
	{ "network.coop_ally_friendly_fire", _config_boolean, "true", "HALO_NET_COOP_ALLY_FRIENDLY_FIRE",
		_environment_value, _platform_all,
		"In online co-op you host, players' hits hurt their AI allies, like\n"
		"Marines." },
	{ "network.coop_player_collisions", _config_boolean, "true", "HALO_NET_COOP_PLAYER_COLLISIONS", _environment_value,
		_platform_all,
		"Players bump into each other in online co-op." },
	{ "network.coop_enemies_mode", _config_string, "\"none\"", "HALO_NET_COOP_ENEMIES_MODE", _environment_value,
		_platform_all,
		"Extra enemies in online co-op: \"none\" (the Xbox's: as many as alone),\n"
		"\"per_player\" or \"multiplier\".\n"
		"\"per_player\" uses network.coop_enemies. \"multiplier\" uses\n"
		"network.coop_enemies_multiplier." },
	{ "network.coop_enemies", _config_integer, "50", "HALO_NET_COOP_ENEMIES", _environment_value, _platform_all,
		"Extra enemies for each co-op player after the first, in percent, from\n"
		"25 to 200." },
	{ "network.coop_enemies_multiplier", _config_integer, "2", "HALO_NET_COOP_ENEMIES_MULTIPLIER", _environment_value,
		_platform_all,
		"How many times larger each co-op enemy squad is, from 2 to 32." },
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_GUIDE)
	{ "network.share_presence", _config_boolean, "true", "HALO_NET_SHARE_PRESENCE", _environment_value,
		_platform_all,
		"Let your Delta profile show which game you're playing. While you play\n"
		"a Delta game, Chupathingy tells the site which game, about once a\n"
		"minute. The site shows the game only to people you allow, and lets\n"
		"only those allowed to join see its invite. Nothing about other\n"
		"players is sent. \"Show when I'm playing\" on the site hides it too." },
#endif
#ifdef HALO_GAME_BROWSER
	{ "network.browser_url", _config_string, "\"https://stats.chupathingy.org\"", "HALO_NET_BROWSER", _environment_value,
		_platform_all | _platform_server,
		"The game list server. Leave it empty for none." },
#if HALO_MCC
	{ "network.workshop_downloads", _config_string, "\"ask\"", "HALO_NET_WORKSHOP_DOWNLOADS", _environment_value,
		_platform_desktop,
		"Get a game's missing MCC Workshop map through your Steam when you join:\n"
		"\"ask\", \"always\" or \"never\"." },
	{ "network.workshop_downloads_limit_mb", _config_integer, "1024", "HALO_NET_WORKSHOP_DOWNLOADS_LIMIT_MB",
		_environment_value, _platform_desktop,
		"With network.workshop_downloads \"always\": the largest Workshop item, in MB,\n"
		"got without asking. A bigger one asks first." },
	{ "network.workshop_url", _config_string, "\"\"", "HALO_WORKSHOP_URL", _environment_value, _platform_desktop,
		"The list of MCC Workshop items the Delta Guide's Workshop shows (with\n"
		"MCC on this computer). Empty shows only the items Steam has installed." },
#endif
#endif
	/* (the original Xbox's too, which has no game browser: the games it
	hosts for the internet, warthog-xbox's game/xbox_host_status.c) */
#if defined(HALO_GAME_BROWSER) || defined(HALO_XBOX_CONSOLE)
	{ "network.list_hosted_games", _config_boolean, "true", "HALO_NET_LIST_GAMES", _environment_value,
		_platform_all | _platform_server | _platform_xbox,
		"List the public games you host without a password on the game list,\n"
		"and send their carnage reports. On the original Xbox: the games it\n"
		"hosts with internet play on (8 players at most; off, its games are\n"
		"for System Link alone)." },
#endif
#ifdef HALO_GAME_BROWSER
	{ "network.report_hosted_games", _config_boolean, "true", "HALO_NET_REPORT_HOSTED", _environment_value,
		_platform_all | _platform_server,
		"Send the stats of games you host to the game list." },
	{ "network.ce_servers", _config_boolean, "false", "HALO_NET_CE_SERVERS", _environment_value,
		_platform_desktop,
		"Experimental: let the console's ce_connect <address> join a Halo\n"
		"Custom Edition 1.0.10 server (a server you run yourself, for now).\n"
		"Not finished: no menu, and only part of the game works yet." },
	{ "network.map_share", _config_boolean, "true", "HALO_NET_MAP_SHARE", _environment_value,
		_platform_all | _platform_server,
		"Hand the Custom Edition map your game is on to players who join\n"
		"without it and ask (map sharing, over TCP port 5153): a dedicated\n"
		"server's game or one you host from the menus. Only the map file the\n"
		"game is on now, only to machines in the game. On by default; a game\n"
		"you host from the menus asks once before it first shares." },
	{ "network.map_share_asked", _config_boolean, "false", "HALO_NET_MAP_SHARE_ASKED", _environment_value,
		_platform_all,
		"Chupathingy sets this after it asks once, before a game you host\n"
		"first shares a map, whether to share maps. Don't edit it." },
	{ "network.map_share_upload", _config_integer, "1024", "HALO_NET_MAP_SHARE_UPLOAD", _environment_value,
		_platform_all | _platform_server,
		"The most map sharing sends, in KB a second, for everyone downloading\n"
		"together: 16 to 20480. A game you host from the menus sends 256 unless\n"
		"you set it." },
#endif
	/* (a console's reports of the games it joins too: port/console/reports) */
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_GAME_REPORTS)
	{ "network.report_joined_games", _config_boolean, "true", "HALO_NET_REPORT_GAMES", _environment_value,
		_platform_all | _platform_xbox,
		"Send the scores of internet games you join to the game list." },
#endif
#ifdef HALO_GAME_BROWSER
	{ "network.report_events", _config_boolean, "true", "HALO_NET_REPORT_EVENTS", _environment_value,
		_platform_all | _platform_server,
		"Delta Stats: record the games you host for the site's match pages." },
	{ "network.game_files_test", _config_boolean, "false", "HALO_GAME_FILES_TEST", _environment_value,
		_platform_all | _platform_server,
		"Delta: testers get the network's test game files first (needs the\n"
		"testers' grant on your profile)." },
	{ "network.events_token", _config_string, "\"\"", "HALO_EVENTS_TOKEN", _environment_value,
		_platform_all | _platform_server,
		"A dedicated server's Delta Stats token, from the game list's operator." },
	{ "network.events_positions", _config_integer, "2", "HALO_EVENTS_POSITIONS", _environment_value,
		_platform_all | _platform_server,
		"Delta Stats: seconds between position samples, from 1 to 60. 0 for\n"
		"none." },
	{ "network.events_limit", _config_integer, "40000", "HALO_EVENTS_LIMIT", _environment_value,
		_platform_all | _platform_server,
		"Delta Stats: the most events kept for a game, from 64 to 200000." },
	{ "network.events_tracks", _config_integer, "0", "HALO_EVENTS_TRACKS", _environment_value,
		_platform_all | _platform_server,
		"Delta Stats: milliseconds between each player's tracks for the site's\n"
		"game viewer, from 100 to 10000. 0 for none." },
	{ "network.events_part_minutes", _config_integer, "30", "HALO_EVENTS_PART_MINUTES", _environment_value,
		_platform_all | _platform_server,
		"Delta Stats: send a long game in parts, one every this many minutes.\n"
		"0 sends it only at the end." },
	{ "network.events_folder", _config_string, "\"\"", "HALO_EVENTS_FOLDER", _environment_value,
		_platform_all | _platform_server,
		"Delta Stats: a folder to keep a copy of each batch sent. Leave it\n"
		"empty for none." },
#endif
	{ "network.protocol", _config_string, "\"auto\"", "HALO_NET_PROTOCOL", _environment_value,
		_platform_all | _platform_server,
		"How to talk to other Chupathingy machines. \"auto\" uses Delta where it\n"
		"can and OpenCE otherwise. \"opence\" uses OpenCE only. \"delta\" is the\n"
		"same as \"auto\" for now." },
	{ "network.service", _config_string, "\"delta\"", "HALO_NET_SERVICE", _environment_value, _platform_all,
		"Where the online services come from: sign-in, friends, the game list,\n"
		"matchmaking, stats and game files. \"delta\" is ours. \"ogh_live\" is\n"
		"OGH.Live, for the games it covers (Halo 2 and later); it isn't\n"
		"available yet. Halo always uses Delta." },
	{ "network.platform_limits", _config_string, "\"on\"", "HALO_NET_PLATFORM_LIMITS", _environment_value,
		_platform_all,
		"Delta hosts keep games to this platform's player limit: \"on\" or\n"
		"\"off\"." },
	{ "network.host_platform_limits", _config_boolean, "true", "HALO_NET_HOST_PLATFORM_LIMITS", _environment_value,
		_platform_all | _platform_server,
		"Games you host keep to their Delta players' platform limits. false is\n"
		"for testing." },
	{ "network.address", _config_string, "\"\"", "HALO_NET_ADDRESS", _environment_value, _platform_all | _platform_server,
		"This machine's IPv4 address for system link. Leave it empty to pick\n"
		"one." },
	{ "network.broadcast", _config_string, "\"\"", "HALO_NET_BROADCAST", _environment_value,
		_platform_all | _platform_server,
		"IPv4 addresses for system link announcements, separated by commas.\n"
		"Use it for a VPN. Leave it empty for the local network." },
	{ "network.brokers_file", _config_string, "\"brokers.txt\"",
		"HALO_NET_BROKERS_FILE", _environment_value, _platform_all | _platform_xbox | _platform_server,
		"The file of MQTT brokers that connect invites, one host:port per line,\n"
		"up to 4. Updates replace brokers.txt, so keep your own list under\n"
		"another name." },
	{ "network.stun_servers", _config_string, "\"stun.l.google.com:19302,stun.cloudflare.com:3478\"",
		"HALO_NET_STUN", _environment_value, _platform_all | _platform_xbox | _platform_server,
		"STUN servers that find this machine's internet address, as host:port,\n"
		"separated by commas." },
	{ "network.public_address", _config_string, "\"\"", "HALO_NET_PUBLIC_ADDRESS", _environment_value,
		_platform_all | _platform_server,
		"For hosts: the address players reach your games at, as host or\n"
		"host:port, when they come in through a relay or tunnel (a VPS\n"
		"forwarding UDP). Games you host advertise it in place of the address\n"
		"STUN finds, and the port defaults to network.tunnel_port. Joining\n"
		"other games is unchanged. Leave it empty to use STUN." },
	{ "network.announce", _config_string, "\"latest\"", "HALO_NET_ANNOUNCE", _environment_value,
		_platform_all | _platform_server,
		"The OpenCE network version the games you host announce. \"latest\"\n"
		"follows the newest the signed legacy table proves, so OpenCE's newest\n"
		"players see your games. A number pins it, like 32 for a server meant\n"
		"for console players on older builds. A number the table does not allow\n"
		"for hosting is ignored, and \"latest\" is used." },
#ifdef HALO_DELTA_PEER_IDENTITY
	{ "network.networks_trust", _config_string, "\"\"", "HALO_NET_NETWORKS_TRUST", _environment_value,
		_platform_all | _platform_server,
		"Other networks whose players' names are checked, beside the signed\n"
		"list of networks: each a domain and 1 to 4 root keys (64 hex digits),\n"
		"separated by spaces, and the networks separated by commas, like\n"
		"\"example.org <key> <key>\". At most 16. Empty for none." },
	{ "network.networks_block", _config_string, "\"\"", "HALO_NET_NETWORKS_BLOCK", _environment_value,
		_platform_all | _platform_server,
		"Networks whose players' names are not checked even when the signed\n"
		"list has them: domains separated by commas. Your own network can't be\n"
		"removed. Empty for none." },
#endif
	{ "network.legacy_table", _config_string, "\"\"", "HALO_LEGACY_TABLE", _environment_value,
		_platform_all | _platform_server,
		"For testing only: an unsigned legacy table file that sets the OpenCE\n"
		"network versions (docs/delta/versioning.md, The signed table). Leave it empty for none." },

	/* ---- launcher: the setup screen (launcher.c) */
	{ "launcher.show_at_start", _config_string, "\"when_needed\"", "HALO_LAUNCHER_SHOW", _environment_value,
		_platform_desktop,
		"When to show the setup screen before the game: \"when_needed\" or\n"
		"\"always\". \"when_needed\" shows it on the first start, when maps are\n"
		"missing, with --setup, or when you hold Shift or a controller's Back\n"
		"as Chupathingy starts." },
	{ "launcher.hold_to_open", _config_boolean, "true", "HALO_LAUNCHER_HOLD", _environment_value, _platform_desktop,
		"Holding Shift or a controller's Back (View) button while Chupathingy\n"
		"starts opens the setup screen." },
	{ "launcher.menu_entry", _config_boolean, "true", "HALO_LAUNCHER_MENU_ENTRY", _environment_value, _platform_desktop,
		"SETUP in the menus' settings, which starts Chupathingy again on the\n"
		"setup screen. false leaves it out." },
	{ "launcher.mode", _config_string, "\"ask\"", "HALO_LAUNCHER_MODE", _environment_value, _platform_desktop,
		"How Chupathingy starts when there is more than one way to play, like a\n"
		"map pack with its own menus. \"ask\" lets you pick on the setup screen\n"
		"each time. Or the way to start in: \"vanilla\", or a pack's id like\n"
		"\"cex\" for Halo CE+ Xbox. The --play and --mode <id> options skip the\n"
		"question." },
	{ "launcher.game_list", _config_string, "\"list\"", "HALO_LAUNCHER_GAME_LIST", _environment_value,
		_platform_desktop,
		"How the setup screen's PLAY shows the ways to play: \"list\" (rows) or\n"
		"\"shelf\" (a banner for the one picked, and a row of banners for the\n"
		"rest). A picture of your own for a banner: banners/<id>.png (or\n"
		".jpg, and <id>_hero for the wide one) in the game data folder." },
	/* (launcher.mode's two, until v0.9.3: read while it isn't set,
	config_launcher_mode_asks) */
	{ "launcher.mode_choice", _config_string, "\"ask\"", "HALO_LAUNCHER_MODE_CHOICE", _environment_value,
		_platform_desktop | _platform_old,
		"Used when launcher.mode isn't set. \"ask\" lets you pick on the setup\n"
		"screen each time. \"default\" starts in launcher.default_mode." },
	{ "launcher.default_mode", _config_string, "\"vanilla\"", "HALO_LAUNCHER_DEFAULT_MODE", _environment_value,
		_platform_desktop | _platform_old,
		"Used when launcher.mode isn't set: the way to play when\n"
		"launcher.mode_choice is \"default\", \"vanilla\" or a pack's id." },

#ifndef HALO_CONSOLE_NO_UPDATER
	/* ---- update */
	{ "update.auto", _config_boolean, "true", "HALO_UPDATE_AUTO", _environment_value, _platform_all,
		"Check for a new version when Chupathingy starts." },
	{ "update.channel", _config_string, UPDATE_CHANNEL_DEFAULT, "HALO_UPDATE_CHANNEL", _environment_value,
		_platform_desktop | _platform_android,
		"Which builds to update to: \"release\", \"testing\" or \"nightly\".\n"
		"Testing gets new features first, and may have bugs. Nightly is built\n"
		"every night and gets them earlier still. Each also gets the more\n"
		"stable builds. Going back to \"release\" waits for the next release\n"
		"newer than the build you have." },
#if defined(_WIN32) && !defined(HALO_64BIT)
	{ "update.offer_64bit", _config_boolean, "true", "HALO_UPDATE_OFFER_64BIT", _environment_value, _platform_windows,
		"On 64-bit Windows, offer to switch this 32-bit build to the 64-bit\n"
		"one. Set to false when you say Keep 32-bit." },
#endif
#endif
#ifdef HALO_CONSOLE_PORT_UPDATER
	/* ---- update: a console port's own updater (the Vita's:
	port/vita/host/vita_update.c in its port) */
	{ "update.auto", _config_boolean, "true", "HALO_UPDATE_AUTO", _environment_value, _platform_all,
		"Look for a new version when Warthog starts: one small request, and\n"
		"nothing is downloaded until you say so." },
	{ "update.channel", _config_string, VITA_UPDATE_CHANNEL_DEFAULT, "HALO_UPDATE_CHANNEL", _environment_value, _platform_all,
		"Which versions to update to: \"stable\", \"beta\" (new versions first,\n"
		"tested on a Vita; may have bugs) or \"nightly\" (every build that passes\n"
		"the automatic checks). Beta also takes stable versions, nightly takes\n"
		"any. Going back waits for the next version newer than the one you have." },
	{ "update.repository", _config_string, "\"ChupathingyCE/warthog-vita\"", "HALO_UPDATE_REPOSITORY",
		_environment_value, _platform_all,
		"The GitHub repository whose releases are the updates, as owner/name." },
	{ "update.api", _config_string, "\"https://api.github.com\"", "HALO_UPDATE_API", _environment_value,
		_platform_all,
		"Where the list of releases is asked for (GitHub's API)." },
	{ "update.downloads", _config_string, "\"\"", "HALO_UPDATE_DOWNLOADS", _environment_value, _platform_all,
		"Where a release's files are downloaded from. Leave it empty for the\n"
		"repository's own releases on GitHub." },
#endif

#ifndef HALO_CONSOLE_NO_DISCORD
	/* ---- discord (the project's Discord application, "Chupathingy") */
	{ "discord.presence", _config_string, "\"full\"", "HALO_DISCORD_PRESENCE", _environment_value,
		_platform_desktop,
		"What Discord shows: \"full\", \"minimal\" or \"off\"." },
	{ "discord.show_server_name", _config_boolean, "true", "HALO_DISCORD_SHOW_SERVER_NAME", _environment_value,
		_platform_desktop,
		"Show the network game's name on Discord." },
	{ "discord.show_join", _config_boolean, "true", "HALO_DISCORD_SHOW_JOIN", _environment_value,
		_platform_desktop,
		"Let Discord friends join the public game you host (Join and Ask to Join)." },
	{ "discord.accept_join_requests", _config_boolean, "false", "HALO_DISCORD_ACCEPT_JOIN_REQUESTS",
		_environment_value, _platform_desktop,
		"Accept every Ask to Join on Discord for the public game you host." },
	{ "discord.register_launch", _config_boolean, "true", "HALO_DISCORD_REGISTER_LAUNCH", _environment_value,
		_platform_desktop,
		"Tell Discord how to start Chupathingy, so friends can Join you from it." },
	{ "discord.application_id", _config_string, "\"1560397272166957136\"", "HALO_DISCORD_APPLICATION",
		_environment_value, _platform_desktop,
		"The Discord application Chupathingy shows as. Leave it empty for none." },
#endif

	/* ---- crash_reports */
	{ "crash_reports.upload", _config_string, "\"ask\"", "HALO_CRASH_REPORTS", _environment_value, _platform_all,
		"Send crash reports to the developers: \"ask\", \"yes\" or \"no\"." },

	/* ---- paths */
	{ "paths.data", _config_string, "\"\"", "HALO_DATA_ROOT", _environment_value, _platform_desktop | _platform_server,
		DATA_ROOT_HELP },
	{ "paths.saves", _config_string, "\"\"", "HALO_SAVE_ROOT", _environment_value, _platform_desktop | _platform_server,
		"Where saved games and profiles go. Leave it empty for the usual place." },
	{ "paths.logs", _config_string, "\"\"", "HALO_LOG_ROOT", _environment_value, _platform_desktop | _platform_server,
		"Where logs and crash reports go. Leave it empty for logs/ next to\n"
		"maps (or in paths.saves, when that is set)." },
	{ "paths.cache", _config_string, "\"\"", "HALO_CACHE_ROOT", _environment_value, _platform_desktop | _platform_server,
		"Where Chupathingy keeps its cache. Leave it empty for cache/ in the\n"
		"save folder." },
#if HALO_MCC
	{ "paths.steam", _config_string, "\"\"", "HALO_STEAM_ROOT", _environment_value, _platform_desktop,
		"A Steam folder (or Steam library) to check first for subscribed Halo CE\n"
		"Workshop items. Empty uses automatic discovery: Windows registry, Linux\n"
		"Steam/XDG hints, macOS's Steam folder, usual folders and their libraries. Windows paths use single\n"
		"quotes: 'D:\\Steam'." },
	{ "game.mods", _config_boolean, "true", "HALO_MODS", _environment_value, _platform_all,
		"Play the mods in the mods folder beside maps: Halo Editing Kit tag files\n"
		"(sounds for now) over a map's own, as a resource pack. Nothing happens\n"
		"while the folder is empty. Local games only: a network game plays the\n"
		"map's own tags. See docs/mods.md." },
#ifndef HALO_CONSOLE_NO_FORGE
	/* (the Shadowrun prototype's mode, port/linux/game/shadowrun_mode.c:
	where its two builds differ, which one's look is used) */
	{ "shadowrun.hud", _config_string, "\"2005\"", "HALO_SHADOWRUN_STYLE_HUD", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: the HUD, \"2004\" or \"2005\" (the 2005 build's\n"
		"slots and columns)." },
	{ "shadowrun.wheel", _config_string, "\"2004\"", "HALO_SHADOWRUN_STYLE_WHEEL", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: the item wheel, \"2004\" (names) or \"2005\" (the\n"
		"pentagon of icons). With the 2005 HUD, the 2005 build's assignment\n"
		"schemes: \"2005\" its maps' own (6: held, the slot buttons assign),\n"
		"\"2005-0\" none, \"2005-1\" the periodic table, \"2005-2\" twin columns,\n"
		"\"2005-3\" a radial opened and shut with a press, \"2005-4\" a radio\n"
		"radial (a slot held opens it for that slot), \"2005-5\" held, its item\n"
		"used as it is let go." },
	{ "shadowrun.buy_menu", _config_string, "\"2005\"", "HALO_SHADOWRUN_STYLE_BUY_MENU", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: the buy menu, \"2004\" or \"2005\" (with its race\n"
		"page)." },
	{ "shadowrun.version", _config_string, "\"complete\"", "HALO_SHADOWRUN_VERSION", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: which Shadowrun is played. \"complete\" (the\n"
		"default): the three builds' content in one game, each clash played\n"
		"as its most finished build has it. \"2004\", \"2005\" or \"r6\": that\n"
		"build as it shipped (2004: the arenas' own tags; 2005 and r6: that\n"
		"build's version of every tag). From the next map. A network game\n"
		"plays the host's." },
	{ "shadowrun.menus", _config_string, "\"r6\"", "HALO_SHADOWRUN_MENUS", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: whose menus (ui.map) are played, \"2004\", \"2005\"\n"
		"or \"r6\" (RNA Yard R6's, the newest: the default). Where that build's\n"
		"folder has no ui.map, the first that has one. Takes effect at the next\n"
		"start." },
	{ "shadowrun.campaign_loadout", _config_integer, "0", "HALO_SHADOWRUN_CAMPAIGN_LOADOUT", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: the loadout the 2005 campaign starts with, one of\n"
		"its globals' five: 0 \"E3 demo\" (Enhanced Vision and Hologram, as its\n"
		"own build), 1 \"Glider,Vision,Holo,Smoke\", 2 \"Glider,Vision,Tree,Teleport\",\n"
		"3 \"Glider,Vision,Smoke,Elemental\", 4 \"Everything (testing only!)\"." },
	{ "shadowrun.summon_elemental", _config_integer, "0", "HALO_SHADOWRUN_SUMMON_ELEMENTAL", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: what Summon Elemental brings on the 2005 maps: 0 the\n"
		"elemental its build has and never summons (the default), 1 the spirit\n"
		"bear the maps place." },
	{ "shadowrun.tree_of_life", _config_integer, "0", "HALO_SHADOWRUN_TREE_OF_LIFE", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: how Tree of Life is cast: 0 thrown, as the 2005\n"
		"build's grenade, where the map's globals have it (the default), 1 planted\n"
		"where the aim meets the ground (the 2004 build's)." },
	{ "shadowrun.weapon_slots", _config_integer, "2", "HALO_SHADOWRUN_WEAPON_SLOTS", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: how many weapons a player carries in a game, 1 to\n"
		"4 (2, Halo's, by default). A network game plays the host's." },
	{ "shadowrun.dynamic_difficulty", _config_boolean, "true", "HALO_SHADOWRUN_DYNAMIC_DIFFICULTY", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: the 2005 campaign's dynamic difficulty, on as FASA\n"
		"shipped it: enemies hit harder as encounters fall without a death, softer\n"
		"after deaths." },
	{ "shadowrun.objective_marker", _config_boolean, "true", "HALO_SHADOWRUN_OBJECTIVE_MARKER", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: a marker with its distance over the artifact's\n"
		"carrier, the artifact where it lies, and the delivery point while you\n"
		"carry it." },
	{ "shadowrun.unused_enemies", _config_boolean, "false", "HALO_SHADOWRUN_UNUSED_ENEMIES", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: the enemies its maps have but never place: two\n"
		"Ninjas in The Artifact, two teleporting marines in sp2's office." },
	{ "shadowrun.gun_melee", _config_boolean, "true", "HALO_SHADOWRUN_GUN_MELEE", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: melee with any weapon, on by default (a tap of\n"
		"melee swings; held, it opens the item wheel). Off plays as FASA's builds\n"
		"did: B never swings a gun, only the katana's and razorclaws' fire.\n"
		"In a network game the host's is played." },
	{ "shadowrun.campaign", _config_string, "\"artifact\"", "HALO_SHADOWRUN_CAMPAIGN", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: the level LOAD CAMPAIGN plays: \"artifact\" The\n"
		"Artifact (the 2005 build's), \"sp2\" the 2004 build's mission on\n"
		"Longest. Without that build's maps, the other." },
	{ "shadowrun.ai_drops", _config_integer, "0", "HALO_SHADOWRUN_AI_DROPS", _environment_value,
		_platform_desktop | _platform_when_used,
		"Shadowrun mode only: in a campaign, what every enemy drops when it\n"
		"dies, as the 2005 build's ai_drop_equipment_when_dead does for one\n"
		"encounter: 0 nothing, 7 a Teleport spell, 5 a health pack." },
#ifdef HALO_HALO2
	/* (Halo 2 mode's multiplayer numbers: port/linux/game/halo2/h2_xbox_tags.c) */
	{ "halo2.gameplay", _config_string, "\"xbox\"", "HALO_H2_GAMEPLAY", _environment_value,
		_platform_desktop | _platform_server | _platform_when_used,
		"Halo 2 mode only: the multiplayer numbers (weapon spread, grenades,\n"
		"melee and bullet damage, Beaver Creek's teleporter exits). \"xbox\" (the\n"
		"default): the Xbox's last title update's, on Xbox and MCC maps alike;\n"
		"MCC's maps have them already. \"disc\": the Xbox disc's, before any\n"
		"update. From the next map. Set it as the host has it." },
	/* (the one Play row of each game: which set of its files it plays,
	halo2_files.c's halo2_files_row_set; h3_menu_basic.c reads Halo 3's) */
	{ "halo2.menus", _config_string, "\"xbox\"", "HALO_H2_MENUS", _environment_value,
		_platform_desktop | _platform_when_used,
		"Halo 2's files and menus, where both sets are here: \"xbox\" (the\n"
		"default) plays your Xbox files, \"mcc\" plays MCC's. With one set here,\n"
		"that one plays. HALO 2 MENUS in Settings. At the next start." },
	{ "halo3.menus", _config_string, "\"xbox360\"", "HALO_H3_MENUS", _environment_value,
		_platform_desktop | _platform_when_used,
		"Halo 3's files and menus, where both sets are here: \"xbox360\" (the\n"
		"default) plays your Xbox 360 files, \"mcc\" plays MCC's. With one set\n"
		"here, that one plays. HALO 3 MENUS in Settings. At the next start." },
	/* (halo3/h3_front_screens.inc and h3_front_scene.inc) */
	{ "halo3.front_end", _config_string, "\"auto\"", "HALO_H3_FRONT_END", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 3's menus: \"auto\" (the default) Halo 3's own where your files\n"
		"have mainmenu.map (the Xbox 360's), else Chupathingy's own; \"chupathingy\"\n"
		"Chupathingy's own with any files; \"basic\" the earlier plain menus.\n"
		"MENU STYLE in Halo 3's Settings. At the next start." },
	{ "halo3.menu_background", _config_string, "\"level\"", "HALO_H3_MENU_BACKGROUND", _environment_value,
		_platform_all | _platform_when_used,
		"Behind Chupathingy's own Halo 3 menus: \"level\" (the default) a live\n"
		"multiplayer level of your files, the camera turning slowly over it,\n"
		"and its views after a game, so the menus are back at once; \"live\" the\n"
		"level every time (made again at each return); \"still\" the level held\n"
		"still; \"plain\" none. At the next return to the menus." },
	{ "halo3.menu_background_map", _config_string, "\"\"", "HALO_H3_MENU_BACKGROUND_MAP", _environment_value,
		_platform_all | _platform_when_used,
		"The multiplayer level behind Chupathingy's own Halo 3 menus, by its map's\n"
		"file name (\"riverworld\", \"guardian\"...). Empty (the default): the\n"
		"open-air level last played, else the first of them in your files." },
#endif
#if defined(HALO_HALO2)
	/* (h2_materials_render.c's h2_materials_tier, read again as the settings
	change) */
	{ "halo2.materials", _config_string, "\"full\"", "HALO_H2_MATERIALS", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: how a Halo 2 level's materials are drawn: \"full\" (the\n"
		"default, as Halo 2 draws them) or \"cheap\". Changes at once." },
	/* (h2_shadows.c's h2_shadows_tier; empty is each build's own) */
	{ "halo2.shadows", _config_string, "\"\"", "HALO_H2_SHADOWS", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: objects' shadows on a Halo 2 level: \"full\" (as Halo 2\n"
		"draws them: four a view, fading with distance; display.lighting \"max\"\n"
		"casts them from the level's sun), \"cheap\" (every one, as the Xbox\n"
		"draws Halo's), \"stencil\" (full's, drawn as hard stencil shadow\n"
		"volumes: STENCIL SHADOWS in Settings; computers, not on the OpenGL\n"
		"renderer) or \"off\". Empty, the default, is \"full\" on computers\n"
		"and \"off\" on Android and the Vita. Changes at once." },
	/* (ragdolls_props.c's props_tier) */
	{ "halo2.physics", _config_string, "\"\"", "HALO_H2_PHYSICS", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: whether a Halo 2 level's crates and other loose\n"
		"objects move: \"full\", \"reduced\" (fewer at once) or \"off\" (each stays\n"
		"where the level puts it). Empty, the default, is \"full\" (\"reduced\"\n"
		"on the Vita). Changes at once." },
	/* (h2_jolt_hull.c's h2_jolt_hull_setting, read as each map starts) */
	{ "halo2.physics_engine", _config_string, "\"classic\"", "HALO_H2_PHYSICS_ENGINE", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only, a test: \"rukus\" puts the Warthogs' and the\n"
		"Scorpion's hulls on Rukus, our physics module, under Halo 2's own\n"
		"handling. \"classic\", the default, plays them as before. In a game\n"
		"you join, the host's choice is used. From the next map." },
	/* (player_models.c's player_models_enabled, read once) */
	{ "halo2.player_models", _config_boolean, "false", "HALO_PLAYER_MODELS", _environment_value,
		_platform_all | _platform_when_used,
		"Halo 2 mode only: true turns on the player models from the maps folder.\n"
		"false, the default, plays every player as the Spartan. At the next\n"
		"start." },
#endif
	{ "game.forge", _config_boolean, DEFAULT_FORGE, "HALO_FORGE", _environment_value, _platform_all,
		"Forge, the layout editor of the multiplayer maps and the campaign\n"
		"missions (their AI characters): FORGE in the Multiplayer menu, and the\n"
		"console's forge commands. Local games only. On by default on the\n"
		"computers. FORGE in the Delta Guide's SETTINGS. See docs/forge.md." },
#ifdef HALO_HALO2
	{ "game.forge_halo2", _config_boolean, "false", "HALO_FORGE_HALO2", _environment_value, _platform_all,
		"Halo 2 mode only: Forge on Halo 2's multiplayer maps, the console's\n"
		"forge commands for now. Halo 2 had no Forge. Off by default. See\n"
		"docs/forge.md." },
#endif
	/* (forge.h FORGE_BUILD_MAXIMUM_OBJECTS and _AI: a build with the console's
	tables keeps the console's numbers) */
#ifdef HALO_CONSOLE_LIMITS
	{ "game.forge_objects", _config_integer, "256", "HALO_FORGE_OBJECTS", _environment_value, _platform_all,
		"Forge: the most objects and markers a layout holds (64 to 256 on this\n"
		"build). A layout of more places what fits. See docs/forge.md." },
	{ "game.forge_ai", _config_integer, "32", "HALO_FORGE_AI", _environment_value, _platform_all,
		"Forge: the most AI characters alive at once (8 to 32 on this build).\n"
		"Past it, the rest wait for room. See docs/forge.md." },
#else
	{ "game.forge_objects", _config_integer, "512", "HALO_FORGE_OBJECTS", _environment_value, _platform_all,
		"Forge: the most objects and markers a layout holds (64 to 512). A\n"
		"layout of more places what fits. See docs/forge.md." },
	{ "game.forge_ai", _config_integer, "128", "HALO_FORGE_AI", _environment_value, _platform_all,
		"Forge: the most AI characters alive at once (8 to 128). Past it, the\n"
		"rest wait for room. See docs/forge.md." },
#endif
	{ "game.forge_hold_to_delete", _config_string, "\"off\"", "HALO_FORGE_HOLD_TO_DELETE", _environment_value,
		_platform_all,
		"How Forge's monitor deletes: \"off\" at a press of Y or the delete key,\n"
		"\"controller\" when the controller's Y is held half a second (the key\n"
		"still at a press), \"all\" when either is held. DELETE in the Forge\n"
		"menu's OPTIONS. See docs/forge.md." },
	{ "game.forge_grab_range", _config_string, "\"far\"", "HALO_FORGE_GRAB_RANGE", _environment_value,
		_platform_all,
		"How far Forge's crosshair reaches to grab, copy or delete: \"near\"\n"
		"(20 world units, about 60 m), \"medium\" (35 world units, about 105 m)\n"
		"or \"far\" (60 world units, about 180 m: the default). GRAB RANGE in the\n"
		"Forge menu's OPTIONS. See docs/forge.md." },
#ifdef HALO_HALO2
	{ "game.forge_hosted", _config_boolean, "false", "HALO_FORGE_HOSTED", _environment_value, _platform_all,
		"Halo 3 mode: a multiplayer game this machine hosts for others (a\n"
		"player hosting, or a dedicated server) is a Forge game of the map,\n"
		"and every machine that joins edits it with the host: what anyone\n"
		"places, moves or deletes is the host's, and everyone's. Off: hosted\n"
		"games play as ever. See docs/forge.md." },
	{ "game.forge_hosted_layout", _config_string, "\"\"", "HALO_FORGE_HOSTED_LAYOUT", _environment_value, _platform_all,
		"Halo 3 mode, with game.forge_hosted: the saved Forge layout (its file's\n"
		"name in the map's Forge folder) a hosted Forge game starts from, on a\n"
		"map it was saved on; every machine that joins gets it. Empty: the\n"
		"map (and its map variant) as it is. See docs/forge.md." },
	{ "game.forge_game_layout", _config_string, "\"\"", "HALO_FORGE_GAME_LAYOUT", _environment_value, _platform_all,
		"Halo 3 mode, with game.forge_hosted off: the saved Forge layout (its\n"
		"file's name in the map's Forge folder) a custom game you start or host\n"
		"for others is played on, on a map it was saved on. The host places it\n"
		"and every machine that joins gets it; nobody edits it. Empty, or a map\n"
		"with no such layout: the map as it is. See docs/forge.md." },
	{ "game.forge_halo3_menus", _config_boolean, "true", "HALO_FORGE_HALO3_MENUS", _environment_value, _platform_all,
		"Halo 3 mode: Forge on a Halo 3 map uses Halo 3's own Forge screens and\n"
		"HUD, read from the map (the object menu, the item properties, the\n"
		"budget, the FORGE pane, the monitor's hints with button pictures).\n"
		"Off: this engine's Forge panel, prompt bar and lines, as on other\n"
		"maps. See docs/forge.md." },
	{ "game.forge_camera_panning", _config_string, "\"hold\"", "HALO_FORGE_CAMERA_PANNING", _environment_value,
		_platform_all,
		"Halo 3 mode: Forge's monitor on a Halo 3 map flies level while the\n"
		"right stick is clicked: \"hold\" while it is held (Halo 3's default),\n"
		"\"toggle\" on and off at each click. CAMERA SETTINGS in the pause\n"
		"menu's SETTINGS in a Forge game. See docs/forge.md." },
	{ "game.forge_camera_speed", _config_string, "\"normal\"", "HALO_FORGE_CAMERA_SPEED", _environment_value,
		_platform_all,
		"Halo 3 mode: how fast Forge's monitor flies on a Halo 3 map, Halo 3's\n"
		"camera speeds: \"slow\", \"normal\", \"fast\" or \"very_fast\". CAMERA\n"
		"SETTINGS in the pause menu's SETTINGS in a Forge game." },
	{ "game.forge_camera_thrust", _config_string, "\"normal\"", "HALO_FORGE_CAMERA_THRUST", _environment_value,
		_platform_all,
		"Halo 3 mode: how much the left trigger speeds Forge's monitor on a\n"
		"Halo 3 map, Halo 3's camera thrusts: \"slow\", \"normal\" or \"fast\".\n"
		"CAMERA SETTINGS in the pause menu's SETTINGS in a Forge game." },
#endif
	{ "game.forge_multi_select", _config_boolean, "false", "HALO_FORGE_MULTI_SELECT", _environment_value, _platform_all,
		"Forge's multi-select (not in Halo 3: off keeps Forge as Halo 3's, one\n"
		"object at a time). On, the monitor holds Back with A (the object under\n"
		"the crosshair), X (its kind), Y (not its kind), RB (everything near\n"
		"it), B (the others instead) or LB (none) to select objects; taking,\n"
		"turning, copying or deleting one of them does all of them, one step\n"
		"for undo. See docs/forge.md." },
	{ "game.forge_magnets", _config_boolean, "false", "HALO_FORGE_MAGNETS", _environment_value, _platform_all,
		"Forge's magnets (not in Halo 3: off keeps Forge as Halo 3's). On, an\n"
		"object let go near another moves so that their closest snap points\n"
		"(the corners, edges' and faces' middles of each one's own collision\n"
		"box) meet, blocks edge to edge. See docs/forge.md." },
	{ "game.forge_magnets_shown", _config_boolean, "true", "HALO_FORGE_MAGNETS_SHOWN", _environment_value, _platform_all,
		"With game.forge_magnets on: the pair of points that would meet is\n"
		"marked while an object is held." },
	{ "game.forge_magnet_strength", _config_string, "\"medium\"", "HALO_FORGE_MAGNET_STRENGTH", _environment_value,
		_platform_all,
		"With game.forge_magnets on: how close two points must be to meet:\n"
		"\"weak\" (0.2 world units), \"medium\" (0.4) or \"strong\" (0.8)." },
	{ "game.forge_full_list", _config_boolean, "false", "HALO_FORGE_FULL_LIST", _environment_value, _platform_all,
		"Forge's full object list: the Forge menu lists every object the map's\n"
		"tags have (DEVICES and BIPEDS too), and OTHER MAPS brings objects in\n"
		"from the other maps in your maps folder (a Banshee on Blood Gulch).\n"
		"FULL OBJECT LIST in the Forge menu's OPTIONS. See docs/forge.md." },
	{ "game.forge_held_facing", _config_string, "\"keep\"", "HALO_FORGE_HELD_FACING", _environment_value,
		_platform_all,
		"What Forge's monitor holds: \"keep\" keeps the facing it was grabbed\n"
		"with (the default); \"view\" turns it with the camera until you turn it\n"
		"by hand. HELD FACING in the Forge menu's OPTIONS. See docs/forge.md." },
#endif
	{ "game.mcc_campaigns", _config_boolean, "false", "HALO_MCC_CAMPAIGNS", _environment_value, _platform_all,
		"Use explicit MCC campaign manifests for mission ordering and progression.\n"
		"Workshop campaign maps are listed either way. Reopen the map list after\n"
		"changing this." },
	{ "game.workshop_maps", _config_boolean, "false", "HALO_WORKSHOP_MAPS", _environment_value, _platform_desktop,
		"Also list the Halo CE Workshop maps Steam itself installed (STEAM'S MCC\n"
		"MAPS). The ones the game's Workshop got, and packages in assets_halo/mcc,\n"
		"are always read." },
	{ "game.mcc_skulls", _config_string, "\"\"", "HALO_MCC_SKULLS", _environment_value, _platform_all,
		"The MCC skulls on when an MCC map starts, as MCC's skull menu would turn\n"
		"them on: their names separated by commas (fog, black_eye, mythic, iron,\n"
		"famine, catch, anger, thunderstorm, thats_just_wrong, assassins, bandanna,\n"
		"boom, eye_patch, recession, blind, ghost, sputnik). A map's own scripts\n"
		"may turn skulls on and off after that. Xbox and Custom Edition maps are\n"
		"never affected." },
	{ "game.mcc_nav_points", _config_boolean, "false", "HALO_MCC_NAV_POINTS", _environment_value, _platform_all,
		"MCC's improved nav points on MCC maps that have them: the trail of markers\n"
		"to each objective. Off, as MCC ships them; a map may still turn them on.\n"
		"Xbox and Custom Edition maps are never affected." },
	{ "game.workshop_steam", _config_boolean, "false", "HALO_WORKSHOP_STEAM", _environment_value, _platform_desktop,
		"Let the Delta Guide's Workshop get MCC Workshop items itself: through the Steam\n"
		"client where it downloads them (Windows), else with the game's own Steam\n"
		"download, signed in once by scanning a QR code with the Steam app. Only while\n"
		"the Workshop tab is open. Off opens each item's page in Steam." },
	{ "game.steamcmd_account", _config_string, "\"\"", "HALO_STEAMCMD_ACCOUNT", _environment_value, _platform_desktop,
		"The Steam account steamcmd signs in with for the Workshop. Empty uses the one\n"
		"steamcmd saved. Never a password: steamcmd keeps its own sign-in." },
	{ "paths.steamcmd", _config_string, "\"\"", "HALO_STEAMCMD", _environment_value, _platform_desktop,
		"steamcmd, for the Workshop on macOS and Linux. Empty looks in the PATH and the\n"
		"usual places." },
	{ "game.workshop_item_limit_mb", _config_integer, "8192", "HALO_WORKSHOP_ITEM_LIMIT_MB", _environment_value,
		_platform_desktop,
		"The largest Workshop item, in MB, the game's own Steam download takes." },
	{ "game.workshop_file_limit_mb", _config_integer, "4096", "HALO_WORKSHOP_FILE_LIMIT_MB", _environment_value,
		_platform_desktop,
		"The largest single file, in MB, the game's own Steam download takes." },
	{ "paths.steam_downloads", _config_string, "\"\"", "HALO_STEAM_DOWNLOADS", _environment_value, _platform_desktop,
		"Where the game puts the Workshop items it downloads, and MCC's Halo CE files.\n"
		"Empty is steam/ in the data folder. Use a big drive for MCC's files." },
	{ "paths.steam_api", _config_string, "\"\"", "HALO_STEAM_API", _environment_value, _platform_desktop,
		"A steam_api library for the Workshop to use. Empty uses MCC's own on Windows." },
	{ "display.mcc_texture_prepare_mb", _config_integer, "0", "HALO_MCC_TEXTURE_PREPARE_MB", _environment_value,
		_platform_desktop,
		"OpenGL only: MB of an MCC map's largest textures to send to the GPU while\n"
		"it loads (at most 512), instead of the first time each is drawn. 0 sends\n"
		"each when it is first drawn. Read when a map loads." },
#endif

#ifdef HALO_SWITCH_CONSOLE
	/* ---- performance (the Switch host's: port/switch/host/host_main.c) */
	{ "performance.cpu_clock", _config_string, "\"1785\"", "HALO_CPU_CLOCK", _environment_value, _platform_android,
		"The CPU's clock. \"1785\" is 1.7 GHz, the most Nintendo's own games\n"
		"use. \"1020\" is 1 GHz, the console's handheld rate: it runs cooler and\n"
		"the battery lasts longer. \"stock\" leaves it as the console has it.\n"
		"Changes at once." },
#endif

	/* ---- debug: the Advanced part of the file, for testing and support */
	{ "debug.log_addresses", _config_boolean, "false", "HALO_LOG_ADDRESSES", _environment_set_is_true,
		_platform_all | _platform_server,
		"Write full internet addresses in debug.txt and the console. Don't\n"
		"post a debug.txt written with this on." },
	{ "debug.log_full_paths", _config_boolean, "false", "HALO_LOG_FULL_PATHS", _environment_set_is_true,
		_platform_all | _platform_server,
		"Write folder paths whole in debug.txt and the console, with this\n"
		"computer's account name. Off, your home folder is written as ~\n"
		"(%USERPROFILE% on Windows). Don't post a debug.txt written with this\n"
		"on. Takes effect at the next start." },
#ifdef HALO_LUA
	{ "debug.lua_sandbox_all", _config_boolean, "false", "HALO_LUA_SANDBOX_ALL", _environment_set_is_true,
		_platform_all,
		"Run every Chimera script in a map's own scripts' sandbox, for\n"
		"testing what those scripts may do (tools/test_lua_sandbox.py)." },
#endif
	{ "debug.presence_detail", _config_boolean, "false", "HALO_PRESENCE_DETAIL", _environment_set_is_true,
		_platform_all,
		"Tell your Delta friends a little more of what you're doing in Halo 2,\n"
		"for testing: the campaign's difficulty, or a playlist's lobby or game." },
	{ "debug.show_all_games", _config_boolean, "false", "HALO_SHOW_ALL_GAMES", _environment_set_is_true,
		_platform_all,
		"Online Games and the Server Browser list every game, those this build\n"
		"can't join too (marked by version), for tests. Off, they list only\n"
		"games you can join." },
	{ "debug.telnet_console", _config_boolean, "false", "HALO_TELNET_CONSOLE", _environment_set_is_true,
		_platform_all | _platform_server,
		"Open a console on 127.0.0.1, at debug.telnet_console_port. It has no\n"
		"password." },
	{ "debug.telnet_console_port", _config_integer, "2323", "HALO_TELNET_CONSOLE_PORT", _environment_value,
		_platform_all | _platform_server,
		"The telnet console's port." },
	{ "debug.network_test", _config_string, "\"\"", "HALO_NETWORK_TEST", _environment_value, _platform_all,
		"Automated system link tests: \"host:<map>\" or \"join\"; a split screen\n"
		"game, \"local:<map>\"; or the server monitor, \"monitor:<listed name>\".\n"
		"Leave it empty for none." },
	{ "debug.map_repositories", _config_string, "\"\"", "HALO_MAP_REPOSITORIES", _environment_value, _platform_all,
		"Tests: the community map repositories asked for a missing map, their\n"
		"addresses split by spaces. Leave it empty for HaloNet's." },
	{ "debug.shadowrun_console_host", _config_boolean, "false", "HALO_SHADOWRUN_CONSOLE_HOST", _environment_value,
		_platform_desktop,
		"A test: a host in Shadowrun mode plays as the Xbox Shadowrun build does, the\n"
		"game type over the console link (port 5161) and not Delta Peer. Use it\n"
		"with network.protocol \"opence\", so the game says nothing of Delta." },
	{ "debug.network_test_start", _config_real, "15.0", "HALO_NETWORK_TEST_START", _environment_value, _platform_all,
		"Seconds after hosting before an automated test game starts." },
	{ "debug.network_test_kill", _config_real, "0.0", "HALO_NETWORK_TEST_KILL", _environment_value,
		_platform_all,
		"An automated test host kills its last player every this many seconds.\n"
		"0 never does." },
	{ "debug.network_test_leave", _config_real, "0.0", "HALO_NETWORK_TEST_LEAVE", _environment_value,
		_platform_all | _platform_unlisted,
		"An automated test client leaves its game this many seconds in, as\n"
		"LEAVE GAME does. 0 never does." },
	{ "debug.network_test_host_leave", _config_real, "0.0", "HALO_NETWORK_TEST_HOST_LEAVE", _environment_value,
		_platform_all | _platform_unlisted,
		"An automated test host leaves its game (its lobby, the game or the\n"
		"scores) this many seconds after the test began, as leaving it from\n"
		"the menus does. 0 never does." },
	{ "debug.network_test_team_change", _config_real, "0.0", "HALO_NETWORK_TEST_TEAM_CHANGE", _environment_value,
		_platform_all,
		"A test player changes teams every this many seconds. 0 never does." },
	{ "debug.network_test_pause", _config_real, "0.0", "HALO_NETWORK_TEST_PAUSE", _environment_value, _platform_all,
		"Seconds into a test game to open the pause menu. 0 never does." },
	{ "debug.network_test_moderate", _config_string, "\"\"", "HALO_NETWORK_TEST_MODERATE", _environment_value,
		_platform_all,
		"A test host's Moderation action on its first other player, like\n"
		"\"Kick\" or \"Ban forever\". Leave it empty for none." },
	{ "debug.network_test_moderate_time", _config_real, "20.0", "HALO_NETWORK_TEST_MODERATE_TIME", _environment_value,
		_platform_all,
		"Seconds into a test game before the host takes its Moderation action." },
	{ "debug.medal_test", _config_string, "\"\"", "HALO_MEDAL_TEST", _environment_value, _platform_all,
		"Tests: medals shown on the first player's HUD every 4 seconds, by\n"
		"their keys split by spaces (\"double_kill killing_spree\"), with\n"
		"display.medals on. Leave it empty for none." },
	{ "debug.network_test_local_players", _config_integer, "1", "HALO_NETWORK_TEST_LOCAL_PLAYERS", _environment_value,
		_platform_all,
		"A test machine's players, from 1 to 4." },
	{ "debug.network_test_split_leave", _config_string, "\"\"", "HALO_NETWORK_TEST_SPLIT_LEAVE", _environment_value,
		_platform_all,
		"A test host's split screen players (network_test_local_players) leave\n"
		"one by one, the last first, every this many seconds, as Quit on their\n"
		"pause menu does; \":rejoin\" after it (\"60:rejoin\") joins each again half\n"
		"that later. Empty none." },
	{ "debug.network_test_lobby_map", _config_string, "\"\"", "HALO_NETWORK_TEST_LOBBY_MAP", _environment_value, _platform_all,
		"A test host changes its lobby to this map once another machine has joined." },
	{ "debug.network_test_score", _config_integer, "0", "HALO_NETWORK_TEST_SCORE", _environment_value, _platform_all,
		"The score a test game plays to. 0 uses the game type's own." },
	{ "debug.network_test_shoot", _config_real, "0.0", "HALO_NETWORK_TEST_SHOOT", _environment_value, _platform_all,
		"Each test player hits the next one every this many seconds. 0 never\n"
		"does." },
	{ "debug.network_test_shoot_walls", _config_boolean, "false", "HALO_NETWORK_TEST_SHOOT_WALLS", _environment_value,
		_platform_all,
		"The test players' hits also go through walls (the host refuses them)." },
	{ "debug.network_test_shoot_flight", _config_boolean, "false", "HALO_NETWORK_TEST_SHOOT_FLIGHT", _environment_value,
		_platform_all,
		"The test players' hits land as long after they shoot as the projectile\n"
		"takes to fly there." },
	{ "debug.network_test_shoot_weapon", _config_string, "\"\"", "HALO_NETWORK_TEST_SHOOT_WEAPON", _environment_value,
		_platform_all,
		"The test players shoot with the weapon they carry whose tag's name has\n"
		"this in it (\"plasma pistol\"), else the one in their hands. A test host\n"
		"gives the last player one lying about while they carry none." },
	{ "debug.network_test_preview", _config_real, "0.0", "HALO_NETWORK_TEST_PREVIEW", _environment_value, _platform_all,
		"With debug.network_test's join: seconds to look at a game under way\n"
		"before joining it, its players as its host's roster preview says them\n"
		"(an OpenCE host's, or ours: opence_wire.h), written to the log. 0\n"
		"joins at once." },
	{ "debug.network_test_vehicle", _config_real, "0.0", "HALO_NETWORK_TEST_VEHICLE", _environment_value, _platform_all,
		"Seconds into a test game to seat the last player in a vehicle. 0 never\n"
		"does." },
	{ "debug.network_test_enemy_entry", _config_real, "0.0", "HALO_NETWORK_TEST_ENEMY_ENTRY", _environment_value,
		_platform_all,
		"Seconds into a test game for the host to seat the first player as a\n"
		"vehicle's driver and stand the last at another of its seats, where a\n"
		"joining machine's player holds the action button (OpenCE's enemy vehicle\n"
		"entry, in a team game). 0 never does." },
	{ "debug.network_test_enemy_entry_rule", _config_boolean, "false", "HALO_NETWORK_TEST_ENEMY_ENTRY_RULE",
		_environment_value, _platform_all,
		"A test host hosts OpenCE's enemy vehicle entry, on for every round, as a\n"
		"dedicated server's override does (tests only)." },
	{ "debug.network_test_pickup", _config_real, "0.0", "HALO_NETWORK_TEST_PICKUP", _environment_value, _platform_all,
		"Seconds into a test game to stand the last player on a weapon. 0 never\n"
		"does." },
	{ "debug.network_test_pickup_weapon", _config_string, "\"\"", "HALO_NETWORK_TEST_PICKUP_WEAPON", _environment_value,
		_platform_all,
		"The weapon for debug.network_test_pickup, by part of its tag name.\n"
		"Leave it empty for any." },
	{ "debug.network_test_pickup_every", _config_real, "0.0", "HALO_NETWORK_TEST_PICKUP_EVERY", _environment_value,
		_platform_all,
		"Repeats debug.network_test_pickup this many seconds after each one (for\n"
		"the map's items to be taken and come back). 0 picks up once." },
	{ "debug.network_test_items", _config_real, "0.0", "HALO_NETWORK_TEST_ITEMS", _environment_value, _platform_all,
		"Every this many seconds of a test game, each machine logs every weapon,\n"
		"equipment and vehicle it has, where it is and who holds it (the host\n"
		"also the map's item spawns, once a game), for the machines' items to be\n"
		"compared (tools/item_sync_check.py). 0 never does." },
	{ "debug.network_test_bomb", _config_real, "0.0", "HALO_NETWORK_TEST_BOMB", _environment_value, _platform_all,
		"For an automated test Bomb game (host:<map>:grifball). After this many\n"
		"seconds, and again each time that long after, the last player is stood\n"
		"on the bomb. Three seconds later they are put in the goal their team\n"
		"attacks. 0 never does." },
	{ "debug.network_test_bomb_in_goal", _config_boolean, "false", "HALO_NETWORK_TEST_BOMB_IN_GOAL",
		_environment_value, _platform_all,
		"With debug.network_test_bomb: the host first lays the bomb in the goal\n"
		"the last player's team attacks, then stands the player on it. That is\n"
		"like a bomb thrown down in the goal and picked up again." },
	{ "debug.network_test_bomb_throw", _config_boolean, "false", "HALO_NETWORK_TEST_BOMB_THROW",
		_environment_value, _platform_all,
		"With debug.network_test_bomb: the joining machine's player holds the\n"
		"trigger for the first four seconds of each try. They pick the bomb up\n"
		"with it held, throw it down and pick it up again." },
#if HALO_MCC
	{ "debug.network_test_mcc_request", _config_boolean, "false", "HALO_NETWORK_TEST_MCC_REQUEST",
		_environment_value, _platform_all,
		"With debug.network_test \"join\": once joined, the machine asks the host\n"
		"for its MCC map package as OpenCE's client does (message 103), to see\n"
		"the host decline it. A test's probe." },
#endif
	{ "debug.network_test_bomb_keep", _config_boolean, "false", "HALO_NETWORK_TEST_BOMB_KEEP", _environment_value,
		_platform_all,
		"With debug.network_test_bomb: the carrier is not moved into the goal\n"
		"and keeps the bomb. debug.network_test_melee's hits then strike a\n"
		"carrier." },
	{ "debug.network_test_bomb_save", _config_boolean, "false", "HALO_NETWORK_TEST_BOMB_SAVE", _environment_value,
		_platform_all,
		"With debug.network_test_bomb: as the planted bomb arms, the host stands\n"
		"a player of the goal's team on it, which saves it. See\n"
		"game.bomb_arm_time." },
	{ "debug.network_test_fall", _config_real, "0.0", "HALO_NETWORK_TEST_FALL", _environment_value, _platform_all,
		"In an automated test game, the last player is lifted 10 world units\n"
		"every this many seconds, for a fall that kills. 0 never does." },
	{ "debug.network_test_place", _config_string, "\"\"", "HALO_NETWORK_TEST_PLACE", _environment_value,
		_platform_all,
		"In an automated test game, \"<x> <y> <z> <yaw> <pitch>[@<seconds>]\" puts\n"
		"the first local player there, facing that way (degrees), that many\n"
		"seconds in (1 if not given), once. More places after it, split by\n"
		"\";\", put the next local players there. Empty never does. For automated\n"
		"tests only: it moves a player in the game itself, so never leave it\n"
		"set on a host." },
	{ "debug.network_test_camouflage", _config_real, "0.0", "HALO_NETWORK_TEST_CAMOUFLAGE", _environment_value,
		_platform_all,
		"In an automated test game, every player gets active camouflage this\n"
		"many seconds in, for 20 seconds. 0 never does. For automated tests\n"
		"only: it changes the game itself, so never leave it set on a host." },
	{ "debug.network_test_flip", _config_real, "0.0", "HALO_NETWORK_TEST_FLIP", _environment_value, _platform_all,
		"Seconds into a test game for the host to turn the vehicle under its\n"
		"last player over (the one they sit in, else the nearest) and stand\n"
		"them beside it, where the flip prompt shows. 0 never does. For\n"
		"automated tests only: it changes the game itself, so never leave it\n"
		"set on a host." },
	{ "debug.network_test_elevator", _config_string, "\"\"", "HALO_NETWORK_TEST_ELEVATOR", _environment_value,
		_platform_all,
		"In an automated co-op test game, \"<seconds>[:<elevator>[:<rise>[:<bsp>]]]\":\n"
		"the level's opening cutscene skipped, the host switches to that\n"
		"structure BSP (-1: the one with the elevator) and erases the AI, each\n"
		"machine puts its own players that high over the elevator (the first,\n"
		"0, if not given), the host sends it to its other end every this many\n"
		"seconds, and every machine logs its riders each tick while it moves.\n"
		"Empty never does. For automated tests only: it changes the game\n"
		"itself, so never leave it set on a host." },
	{ "debug.network_test_melee", _config_real, "0.0", "HALO_NETWORK_TEST_MELEE", _environment_value, _platform_all,
		"Every this many seconds, an automated test host brings its last player\n"
		"in front of its first, and one strikes the other with melee. The host's\n"
		"player and the joining machine's take turns. 0 never does." },
	{ "debug.network_test_password", _config_string, "\"\"", "HALO_NETWORK_TEST_PASSWORD", _environment_value,
		_platform_all,
		"With debug.network_test: the host's game password, like Server Setup's\n"
		"PASSWORD. A joining machine types it when its invite asks for one.\n"
		"Leave it empty for none." },
	{ "debug.network_test_invite_file", _config_string, "\"\"", "HALO_NETWORK_TEST_INVITE_FILE", _environment_value,
		_platform_all,
		"With debug.network_test's host: a file the host writes its invite link\n"
		"to once it has one, for a joining machine's command line. Leave it\n"
		"empty for none." },
	{ "debug.network_test_name", _config_string, "\"\"", "HALO_NETWORK_TEST_NAME", _environment_value,
		_platform_all,
		"With debug.network_test: the name this machine's player joins under\n"
		"(UTF-8), over the profile's, for a test of what a host does with a\n"
		"name. Empty keeps the profile's." },
	{ "debug.monitor_name", _config_string, "\"Chupa\"", "HALO_MONITOR_NAME", _environment_value, _platform_all,
		"With debug.network_test's monitor: the name its player joins under." },
	{ "debug.monitor_output", _config_string, "\"\"", "HALO_MONITOR_OUTPUT", _environment_value, _platform_all,
		"With debug.network_test's monitor: the file its lines of JSON go to.\n"
		"Leave it empty for monitor.jsonl in the working folder." },
	{ "debug.monitor_minutes", _config_real, "10.0", "HALO_MONITOR_MINUTES", _environment_value, _platform_all,
		"With debug.network_test's monitor: how long it stays, in minutes. It\n"
		"leaves once the game under way ends, or 20 minutes later at most. 0\n"
		"for none, with debug.monitor_games set (it won't run with neither)." },
	{ "debug.monitor_games", _config_integer, "0", "HALO_MONITOR_GAMES", _environment_value, _platform_all,
		"With debug.network_test's monitor: it leaves after this many games\n"
		"end. 0 for no limit." },
	{ "debug.monitor_free_slots", _config_integer, "2", "HALO_MONITOR_FREE_SLOTS", _environment_value,
		_platform_all,
		"With debug.network_test's monitor: the slots it leaves free for\n"
		"players (1 at least). It joins only with this many free after its own\n"
		"player, and leaves when fewer are." },
	{ "debug.monitor_keep_text", _config_boolean, "false", "HALO_MONITOR_KEEP_TEXT", _environment_value,
		_platform_all,
		"With debug.network_test's monitor: the server's lines' text kept in a\n"
		"local file beside its output (<output>.text). Its report never has\n"
		"it: a line may name players." },
	{ "debug.map_fetch_folder", _config_string, "\"\"", "HALO_MAP_FETCH_FOLDER", _environment_value,
		_platform_all,
		"With debug.network_test's fetch: the folder the host's map is written\n"
		"to (<name>.map.part, then <name>.map)." },
	{ "debug.map_fetch_result", _config_string, "\"\"", "HALO_MAP_FETCH_RESULT", _environment_value,
		_platform_all,
		"With debug.network_test's fetch: the file its result is written to (a\n"
		"JSON object). Leave it empty for result.json in the fetch's folder." },
	{ "debug.map_fetch_name", _config_string, "\"\"", "HALO_MAP_FETCH_NAME", _environment_value,
		_platform_all,
		"With debug.network_test's fetch: the map it came for (its file's name\n"
		"without .map). On another map the fetch leaves without asking. Leave\n"
		"it empty for any." },
	{ "debug.map_fetch_held", _config_string, "\"\"", "HALO_MAP_FETCH_HELD", _environment_value,
		_platform_all,
		"With debug.network_test's fetch: the map versions already held (8 hex\n"
		"digits each, separated by commas). On one of them the fetch leaves\n"
		"without asking." },
	{ "debug.map_fetch_maximum", _config_integer, "512", "HALO_MAP_FETCH_MAXIMUM", _environment_value,
		_platform_all,
		"With debug.network_test's fetch: the largest map it takes, in MB (up\n"
		"to 768)." },
	{ "debug.network_latency", _config_real, "0.0", "HALO_NETWORK_LATENCY", _environment_value,
		_platform_all | _platform_server,
		"Milliseconds to delay everything received. 0 for none." },
	{ "debug.network_loss", _config_real, "0.0", "HALO_NETWORK_LOSS", _environment_value, _platform_all | _platform_server,
		"Percent of received datagrams to drop. 0 for none." },
	{ "debug.network_corrupt", _config_real, "0.0", "HALO_NETWORK_CORRUPT", _environment_value,
		_platform_all | _platform_server,
		"Percent of received datagrams to damage. 0 for none." },
	{ "debug.network_corrupt_stream", _config_real, "0.0", "HALO_NETWORK_CORRUPT_STREAM", _environment_value,
		_platform_all | _platform_server,
		"Percent of stream reads to damage. 0 for none." },
	{ "debug.network_corrupt_after", _config_real, "0.0", "HALO_NETWORK_CORRUPT_AFTER", _environment_value,
		_platform_all | _platform_server,
		"Seconds after the start before anything is damaged." },
	{ "debug.structure_culling", _config_boolean, DEFAULT_STRUCTURE_CULLING, "HALO_STRUCTURE_CULLING", _environment_value, _platform_all,
		"Skip the level's surfaces that are off screen or face away. Turn it off\n"
		"to draw them as the original game does, to check a missing wall." },
	{ "debug.touch_targets", _config_boolean, "false", "HALO_TOUCH_TARGETS", _environment_set_is_true, _platform_all,
		"Outline the menus' tap targets and log each tap." },
	{ "debug.launcher_test", _config_string, "\"\"", "HALO_LAUNCHER_TEST", _environment_value, _platform_desktop,
		"Scripted input for the setup screen, for tests: steps like\n"
		"\"down,a,shot:maps,quit\" (launcher.c). Leave it empty for none." },
	{ "debug.dump_url", _config_string, "\"\"", "HALO_DUMP_URL", _environment_value, _platform_desktop,
		"Where Send my logs sends them, for tests. Leave it empty for the log\n"
		"dump site." },
	{ "debug.test_input", _config_string, "\"\"", "HALO_TEST_INPUT", _environment_value, _platform_all,
		"Scripted input on controller 1: \"bot:<seed>\" or \"look:<seed>\". Leave\n"
		"it empty for none." },
#ifdef HALO_PORT_RAGDOLLS
	{ "debug.ragdolls", _config_integer, "0", "HALO_RAGDOLLS_DEBUG", _environment_value, _platform_desktop,
		"1: a line in debug.txt each time a ragdoll starts, sleeps, wakes or is\n"
		"let go, and their cost every ten seconds; 2: each one's rig too. Also\n"
		"lets the console's ragdolls tests run in a local game\n"
		"(port/linux/game/ragdolls.c). 0 for none." },
#endif
	{ "debug.determinism", _config_string, "\"\"", "HALO_DETERMINISM", _environment_value, _platform_all,
		"The input replay check (tools/test_determinism.py). \"record:<file>\"\n"
		"writes each tick's player actions to the file. \"replay:<file>\" plays\n"
		"them back in place of the controllers. Leave it empty for none." },
	{ "debug.determinism_hashes", _config_string, "\"\"", "HALO_DETERMINISM_HASHES", _environment_value,
		_platform_all,
		"With debug.determinism: a file that gets a line of hashes of the game's\n"
		"state after each tick. Leave it empty for none." },
	{ "debug.determinism_positions", _config_string, "\"\"", "HALO_DETERMINISM_POSITIONS", _environment_value,
		_platform_all,
		"With debug.determinism: a file that gets each player's unit position,\n"
		"velocity and vitality after each tick. Leave it\n"
		"empty for none." },
	{ "debug.determinism_ticks", _config_integer, "0", "HALO_DETERMINISM_TICKS", _environment_value, _platform_all,
		"With debug.determinism: quit after this many game ticks. 0 never does." },
	{ "debug.determinism_seed", _config_integer, "1", "HALO_DETERMINISM_SEED", _environment_value, _platform_all,
		"With debug.determinism: the game's random seed. A replay uses its\n"
		"recording's." },
	{ "debug.ce_replay_check", _config_boolean, "false", "HALO_CE_REPLAY_CHECK", _environment_value,
		_platform_desktop,
		"The Custom Edition correction check (tools/test_ce_replay.py): every\n"
		"half second the first player's biped is run again from a snapshot and\n"
		"the log says how far that is from the game's own run. It changes the\n"
		"game it checks: only in a solo game, never with other players or on a\n"
		"Custom Edition server." },
	{ "debug.test_gamepads", _config_integer, "0", "HALO_TEST_GAMEPADS", _environment_value, _platform_desktop,
		"Virtual gamepads for split screen tests, up to 4. 0 for none.\n"
		"debug.test_input's \"menu:\" script presses their buttons and sticks as\n"
		"pad<n>:<button>. pad<n>:unplug and pad<n>:plug take one out and put\n"
		"it back." },
	{ "debug.prompt_device", _config_string, "\"\"", "HALO_PROMPT_DEVICE", _environment_value, _platform_all,
		"Draw the button prompts for one device, whatever is used, for\n"
		"screenshots and tests: \"keyboard\", \"xbox\", \"playstation\",\n"
		"\"nintendo\", \"steam_deck\", \"wiiu\" or \"steam_controller\". Leave it\n"
		"empty for the device used last." },
#ifndef HALO_CONSOLE_NO_UPDATER
	{ "debug.update_answer", _config_string, "\"\"", "HALO_UPDATE_ANSWER", _environment_value, _platform_desktop,
		"The answer to the update question, for tests: \"yes\", \"no\" or\n"
		"\"never\". Leave it empty to ask." },
#endif
#ifdef HALO_GUIDE
	{ "debug.delta_open", _config_boolean, "false", "HALO_DELTA_OPEN", _environment_set_is_true, _platform_all,
		"Open the Delta Guide once the menus or a map are up, for tests." },
	{ "debug.delta_toast", _config_string, "\"\"", "HALO_DELTA_TOAST", _environment_value, _platform_all,
		"Show a test notification with this text once. Leave it empty for none." },
	{ "debug.delta_section", _config_string, "\"\"", "HALO_DELTA_SECTION", _environment_value, _platform_all,
		"With debug.delta_open, the section it opens on (\"party\", \"friends\"),\n"
		"for tests. Leave it empty for the first." },
	{ "debug.delta_row", _config_integer, "-1", "HALO_DELTA_ROW", _environment_value, _platform_all,
		"With debug.delta_open, the row chosen once that section has it, for\n"
		"tests. -1 for none." },
	{ "debug.party_test", _config_string, "\"\"", "HALO_PARTY_TEST", _environment_value, _platform_all,
		"Party steps once the menus are up, one after another, separated by\n"
		"commas, for tests: \"create\", \"join:<code>\", \"invite:<handle>\"\n"
		"(FRIENDS' INVITE TO PARTY), or another action. Leave it empty for none." },
	{ "debug.delta_test", _config_string, "\"\"", "HALO_DELTA_TEST", _environment_value, _platform_all,
		"Buttons pressed in the Delta Guide once debug.delta_open opened it, one\n"
		"at a time, separated by ; (up, down, left, right, a, b, x, y, lb, rb,\n"
		"start, back, lt, rt), for tests.\n"
		"Debug builds only: a release build ignores it." },
	{ "debug.battery", _config_string, "\"\"", "HALO_BATTERY", _environment_value, _platform_all,
		"A battery for the Delta Guide's card to show, for screenshots: its\n"
		"percent, with c after it while charging (\"40\", \"40c\"). Leave it\n"
		"empty for the real one." },
	{ "debug.delta_sample", _config_boolean, "false", "HALO_DELTA_SAMPLE", _environment_set_is_true, _platform_all,
		"The Delta Guide signed in with made-up friends and a party, nothing\n"
		"asked of the site, for screenshots. Debug builds only: a release build\n"
		"ignores it." },
#endif
#ifdef HALO_CAPTURE
	{ "debug.clips_software", _config_boolean, "false", "HALO_CLIPS_SOFTWARE", _environment_set_is_true,
		_platform_desktop,
		"Encode clips in software even where there is a hardware encoder, for\n"
		"tests." },
#endif
	{ "debug.chat_test", _config_string, "\"\"", "HALO_CHAT_TEST", _environment_value, _platform_all,
		"Scripted chat for tests, as steps separated by ;. Each step is\n"
		"\"<seconds>:<all|team|server|mute|unmute|localmute|log|close|type>[:<text>]\".\n"
		"Leave it empty for none." },
#ifdef HALO_PORT_VOICE_AUDIO
	{ "debug.voice_test", _config_string, "\"\"", "HALO_VOICE_TEST", _environment_value, _platform_all,
		"Voice chat tests: \"tone\" (a 440 Hz tone) or a WAV file (16-bit, 48 kHz)\n"
		"said in place of the microphone, all the time, or \"listen\" (nothing\n"
		"said), and each voice heard logged once a second. Leave it empty for\n"
		"none. Release builds ignore it." },
#endif
#ifndef HALO_CONSOLE_NO_AUDIO_PROBE
	{ "debug.audio_probe", _config_string, "\"\"", "HALO_AUDIO_PROBE", _environment_value, _platform_all | _platform_xbox,
		"A probe file to run (port/linux/game/audio_probe.c), named the way\n"
		"Halo names its files. d:\\ is the game's folder, which on the desktop\n"
		"is the data folder. Chupathingy loads the probe's map, plays its sounds\n"
		"at its spots, records what it plays next to the file, and quits. Compare\n"
		"the recordings with tools/audio_probe_compare.py. Leave it empty for\n"
		"none." },
	{ "debug.audio_capture_seconds", _config_real, "0.0", "HALO_AUDIO_CAPTURE_SECONDS", _environment_value,
		_platform_all | _platform_xbox,
		"Record this many seconds of the sound of each game played: solo,\n"
		"system link or online. A log of the player's position and every sound\n"
		"started goes with it, to d:\\audio_probe\\capture-<map>-<n>-*. That\n"
		"folder must exist (port/linux/game/audio_probe.c). 0 for none." },
#endif
	{ "debug.exit_after", _config_real, "0.0", "HALO_EXIT_AFTER", _environment_value, _platform_all,
		"Quit this many seconds after the window opens. 0 never does." },
	{ "debug.hidden_window", _config_boolean, "false", "HALO_HIDDEN_WINDOW", _environment_set_is_true, _platform_desktop,
		"Keep the window hidden, and never fullscreen." },
#ifdef HALO_VULKAN
	{ "debug.vk_present_marker", _config_boolean, "false", "HALO_VK_PRESENT_MARKER", _environment_set_is_true, _platform_android,
		"Under the Vulkan renderer, draw a red square at the top left and a green one\n"
		"at the top right of the picture, so that a screenshot shows which way up it is." },
	{ "debug.vk_self_test", _config_boolean, "false", "HALO_VK_SELF_TEST", _environment_set_is_true, _platform_android,
		"Under the Vulkan renderer, try the renderer's clears and the copying of a\n"
		"draw's data on small targets of its own at start-up; the log says ok or FAILED." },
	{ "debug.vk_validation", _config_boolean, "false", "HALO_VK_VALIDATION", _environment_set_is_true, _platform_android,
		"Turn on Vulkan's validation layer in the Vulkan renderer, when the app\n"
		"carries it (configure.py --android-vulkan-validation)." },
#endif
	{ "debug.null_renderer", _config_boolean, "false", "HALO_NULL_RENDERER", _environment_set_is_true, _platform_all,
		"Run without a window, and draw nothing." },
	{ "debug.gl_debug", _config_boolean, "false", "HALO_GL_DEBUG", _environment_set_is_true, _platform_all,
		"Report OpenGL errors in the log." },
#if HALO_MCC
	{ "debug.workshop_offer", _config_string, "\"\"", "HALO_WORKSHOP_OFFER", _environment_value, _platform_desktop,
		"A join's missing Workshop map offered over the main menu once, as\n"
		"\"<item id>:<title>\", for tests. Leave it empty for none." },
	{ "debug.join_screen", _config_string, "\"\"", "HALO_JOIN_SCREEN_PREVIEW", _environment_value, _platform_desktop,
		"The join screen (display.join_screen) over the main menu once, with\n"
		"nothing joined, for tests and screenshots: \"connecting\",\n"
		"\"downloading\" or \"password\" (a locked game's password box), then\n"
		"\":<game name>\" if you like. Leave it empty for none." },
	{ "debug.lobby_preview", _config_string, "\"\"", "HALO_LOBBY_PREVIEW", _environment_value, _platform_desktop,
		"The game lobby over the main menu once, with sample players, for\n"
		"tests and screenshots: \"hosted\", \"joined\", \"server\",\n"
		"\"preview\" or \"local\" (split screen), then \":<players>\" (8), and\n"
		"\"long\" for long names,\n"
		"\"ffa\" for no teams, \"countdown\" for the countdown. Leave it\n"
		"empty for none." },
	{ "debug.workshop_search", _config_string, "\"\"", "HALO_WORKSHOP_SEARCH", _environment_value, _platform_desktop,
		"The Delta Guide Workshop's search box shown with these words, then\n"
		"searched, for screenshots. Leave it empty for none." },
	{ "debug.workshop_setup", _config_string, "\"\"", "HALO_WORKSHOP_SETUP", _environment_value, _platform_desktop,
		"The Delta Guide Workshop's setup rows shown as given, for screenshots:\n"
		"\"steam=1,signin=0\" (0 Ready, 1 To do, 2 Working, 3 Not available);\n"
		"\"client\" shows the Steam client's rows." },
	{ "debug.workshop_play", _config_string, "\"\"", "HALO_WORKSHOP_PLAY", _environment_value, _platform_desktop,
		"The Delta Guide Workshop's PLAY pressed once on this installed item,\n"
		"\"<item id>\" or \"<item id>:<seconds>\" after the main menu or a game\n"
		"is up (4 by default); \":lobby\" after it: in a lobby this machine\n"
		"hosts, \":game\": in a game. For tests. Debug builds only. Leave it empty for none." },
	{ "debug.workshop_steamcmd", _config_boolean, "false", "HALO_WORKSHOP_STEAMCMD", _environment_set_is_true,
		_platform_desktop,
		"Workshop downloads with steamcmd (paths.steamcmd) instead of the game's own\n"
		"Steam download, as before it had one. A fallback for tests." },
	{ "debug.steam_link_file", _config_boolean, "false", "HALO_STEAM_LINK_FILE", _environment_set_is_true,
		_platform_desktop,
		"Keep the Steam link's token in its file in the data folder, never the\n"
		"system's secret store (the Keychain), for tests." },
	{ "debug.steam_link_fake", _config_string, "\"\"", "HALO_STEAM_LINK_FAKE", _environment_value, _platform_desktop,
		"Steam's link and the Workshop's downloads played out without Steam, for\n"
		"screenshots: \"linked\", \"link=offline\", \"link=expire\", \"get=ok\",\n"
		"\"get=offline\", \"get=notowned\", \"get=diskfull\", \"get=busy\", \"get=retry\",\n"
		"joined by commas.\n"
		"Leave it empty for none." },
	{ "debug.workshop_no_steam", _config_boolean, "false", "HALO_WORKSHOP_NO_STEAM", _environment_set_is_true,
		_platform_desktop,
		"The Delta Guide's Workshop marks an item subscribed without opening\n"
		"Steam, for tests." },
#endif
	{ "debug.service_choice", _config_boolean, "false", "HALO_SERVICE_CHOICE", _environment_set_is_true, _platform_all,
		"Show ONLINE SERVICE in Network Settings (network.service) while only\n"
		"Delta is available." },
	{ "debug.menu_open", _config_string, "\"\"", "HALO_MENU_OPEN", _environment_value, _platform_all,
		"Start on this menu screen instead of the main menu. Leave it empty for\n"
		"the main menu." },
	{ "debug.gpu_flush_draws", _config_integer, "-1", "HALO_GPU_FLUSH_DRAWS", _environment_value, _platform_desktop,
		"Flush the GPU every this many draws. -1 means every 3 on Intel with\n"
		"Mesa. 0 never does." },
	{ "debug.gpu_visibility_readback", _config_string, "\"auto\"", "HALO_GPU_VISIBILITY_READBACK", _environment_value, _platform_desktop,
		"How lens flare and light glow tests get their results. auto reads\n"
		"them on the CPU except on NVIDIA. cpu or buffer forces one." },
	{ "debug.door_portals_log", _config_boolean, "false", "HALO_DOOR_PORTALS_LOG", _environment_set_is_true, _platform_all,
		"Log which level portals each door covers, as it is paired with them." },
	{ "debug.time_code", _config_boolean, "false", "HALO_TIME_CODE", _environment_set_is_true, _platform_all,
		"Draw the cutscene scripts' time code (time_code_show): the ticks since\n"
		"it started, in the top-left corner, as Bungie's tools showed it." },
#ifdef HALO_SHADER_PREP
	{ "debug.draw_every_shader", _config_boolean, "false", "HALO_DRAW_EVERY_SHADER", _environment_set_is_true,
		_platform_all,
		"Draw a map's first frame first, unseen, through every shader its tags\n"
		"hold, so that its shader key list has them all: how the stock maps' list\n"
		"is made (tools/shader_keys.py)." },
	{ "debug.frame_hitches", _config_integer, "0", "HALO_FRAME_HITCHES", _environment_value, _platform_all,
		"Log every frame in a map's first minute that comes more than this many\n"
		"milliseconds after the one before it, and how many there were. 33 is\n"
		"two frames at 60 Hz. 0 for none." },
	{ "debug.frame_log", _config_string, "\"\"", "HALO_FRAME_LOG", _environment_value, _platform_all,
		"A file to write a line to for each frame drawn once a determinism\n"
		"replay's game has started (the benchmark, tools/bench.py): the game's\n"
		"tick, the frame's microseconds since the one before, and the game\n"
		"thread's CPU microseconds in it (-1 where not known). Leave it empty\n"
		"for none." },
	{ "debug.frame_times", _config_string, "\"\"", "HALO_FRAME_TIMES", _environment_value, _platform_all,
		"A file to write every frame's time to: the wall clock, the milliseconds\n"
		"since the frame before, the map; and a line when a map has loaded. For\n"
		"the renderer measurements: with it, bgfx does not pace a covered window\n"
		"to the display either. It stops after 250000 lines (about 10 MB).\n"
		"Leave it empty for none." },
#endif
	{ "debug.gpu_stats", _config_boolean, "false", "HALO_GPU_STATS", _environment_set_is_true, _platform_all,
		"Log the renderer's draw counts once a second." },
	{ "debug.gpu_trace_frame", _config_integer, "-1", "HALO_GPU_TRACE", _environment_value, _platform_all,
		"Log every draw of this frame (OpenGL), and write its draw list\n"
		"(OpenGL and bgfx, as debug.gpu_draw_list's). -1 for none." },
	{ "debug.gpu_trace_constants", _config_boolean, "false", "HALO_GPU_TRACE_CONSTANTS", _environment_set_is_true, _platform_all,
		"With debug.gpu_trace_frame, also log the vertex shader constants." },
	{ "debug.gpu_draw_list", _config_boolean, "false", "HALO_GPU_DRAW_LIST", _environment_set_is_true, _platform_all,
		"The console's draw_list command: the next frame's draws, one line each\n"
		"with its shaders, textures, states, primitives and whether it was\n"
		"drawn, to logs/draw-list-<name>.txt. OpenGL and bgfx write the same\n"
		"form: tools/draw_hash.py lists compares two." },
	{ "debug.gpu_capture", _config_boolean, "false", "HALO_GPU_CAPTURE", _environment_set_is_true, _platform_all,
		"With bgfx on Metal, a draw list's frame is also captured for Xcode\n"
		"(a .gputrace beside it). Start the game with MTL_CAPTURE_ENABLED=1." },
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	{ "debug.draw_hash", _config_boolean, "false", "HALO_DRAW_HASH", _environment_value, _platform_all,
		"Log a hash of everything the renderer is given each frame (the draws in\n"
		"order, the draws in any order, and the picture), to show that a change\n"
		"to the renderer draws the same frames: tools/draw_hash.py." },
	{ "debug.fixed_step", _config_boolean, "false", "HALO_FIXED_STEP", _environment_value, _platform_all,
		"A repeatable run for debug.draw_hash: every frame is a thirtieth of a\n"
		"second of game time, one tick, however long it took to draw; the\n"
		"map's reads and the high-res text's glyphs are done before the game\n"
		"goes on. With smooth motion on (display.max_fps other than 30)." },
	{ "debug.draw_hash_trace", _config_integer, "-1", "HALO_DRAW_HASH_TRACE", _environment_value, _platform_all,
		"With debug.draw_hash, log every draw of the first frame drawn at this\n"
		"tick of a map, with its parts' hashes. -1 for none." },
#endif
	{ "debug.gpu_skip_vertex_shaders", _config_string, "\"\"", "HALO_GPU_SKIP_VS", _environment_value, _platform_all,
		"Ids of vertex shaders not to draw with, separated by commas (OpenGL\n"
		"and bgfx)." },
	{ "debug.gpu_dump_shaders", _config_string, "\"\"", "HALO_GPU_DUMP_SHADERS", _environment_value, _platform_all,
		"A folder to write the generated GLSL to (bgfx: also as rewritten for\n"
		"its compiler, and Metal's source). Leave it empty for none." },
	{ "debug.gpu_debug_expression", _config_string, "\"\"", "HALO_GPU_DEBUG_EXPR", _environment_value, _platform_all,
		"A GLSL expression every pixel shader shows instead of its result." },
	{ "debug.gpu_debug_texture0", _config_boolean, "false", "HALO_GPU_DEBUG_T0", _environment_set_is_true, _platform_all,
		"Pixel shaders show their first texture." },
	{ "debug.gpu_debug_flat", _config_boolean, "false", "HALO_GPU_DEBUG_FLAT", _environment_set_is_true, _platform_all,
		"Pixel shaders show their vertex color." },
	{ "debug.freeze_at_tick", _config_integer, "0", "HALO_FREEZE_AT_TICK", _environment_value, _platform_all,
		"Stop the game at this tick of a map, as game_speed 0 does, and keep\n"
		"drawing it: every run then shows the same moment, for comparing\n"
		"pictures (tools/renderer_gate.py). 0 for never." },
	{ "debug.screenshot_directory", _config_string, "\"\"", "HALO_SCREENSHOT_DIR", _environment_value, _platform_all,
		"A folder to save frames to, with debug.screenshot_every. Leave it empty\n"
		"for none." },
	{ "debug.screenshot_every", _config_integer, "0", "HALO_SCREENSHOT_EVERY", _environment_value, _platform_all,
		"Save every this many frames to debug.screenshot_directory. 0 for none." },
	{ "debug.screenshot_window", _config_boolean, "false", "HALO_SCREENSHOT_WINDOW", _environment_set_is_true,
		_platform_all,
		"With debug.screenshot_every, save the window as shown instead of the\n"
		"game's frame." },
	{ "debug.texture_dump_directory", _config_string, "\"\"", "HALO_TEXTURE_DUMP", _environment_value, _platform_all,
		"A folder to write every texture to as it is uploaded. Leave it empty\n"
		"for none." },
#ifndef HALO_CONSOLE_NO_DISCORD
	{ "debug.discord_log", _config_boolean, "false", "HALO_DISCORD_LOG", _environment_set_is_true,
		_platform_desktop,
		"Log each activity sent to Discord." },
#endif
	{ "debug.texture_log", _config_boolean, "false", "HALO_TEXTURE_LOG", _environment_set_is_true, _platform_all,
		"Log texture uploads." },
	{ "debug.texture_no_cache", _config_boolean, "false", "HALO_TEXTURE_NO_CACHE", _environment_set_is_true, _platform_all,
		"Upload textures again every time they are used." },
#ifdef HALO_SWITCH_CONSOLE
	/* the Switch's: read by the deko3d renderer in the guest
	(port/switch/guest/d3d8_dk.c, nv2a_psh_dk.c) and by the host from
	config.toml itself (port/switch/host/host_main.c, host_dk.c) */
	/* (the Switch host's sampler, host_debug.c, which logs that it is not
	built there; the Android one went with the old guest build) */
	{ "debug.sample_seconds", _config_real, "0.0", "HALO_SAMPLE", _environment_value, _platform_android,
		"Log where every game thread is this often, in seconds. 0 never does." },
	{ "debug.log_files", _config_boolean, "true", "HALO_LOG_FILES", _environment_value, _platform_android,
		"Write the logs to files: debug.txt next to the data, and halo.log.\n"
		"false writes neither, which saves the card a write for each line. Then\n"
		"nothing is kept to say what went wrong. halo.log follows the change at\n"
		"the next start." },
	{ "debug.resolution_uncapped", _config_boolean, "false", "HALO_RESOLUTION_UNCAPPED", _environment_value,
		_platform_android,
		"Draw at display.resolution_limit's lines even past what the console\n"
		"shows, scaled down to fit. A Switch Lite (720p) can draw 1080p this way,\n"
		"to test a docked console's GPU load. Changes at once." },
	{ "debug.mic_probe", _config_boolean, "false", "HALO_MIC_PROBE", _environment_set_is_true, _platform_android,
		"For two minutes from the start, log what the console's microphone\n"
		"hears: its inputs, the format it gives and the sound's level each\n"
		"second (port/switch/host/host_mic_probe.c). Takes effect at the next\n"
		"start." },
	{ "debug.gpu_trace", _config_boolean, "false", "HALO_GPU_TRACE_FAULTS", _environment_set_is_true, _platform_android,
		"Keep a record of the GPU's last commands. After a GPU fault, write it\n"
		"and the console's account of the fault to halo.log\n"
		"(port/switch/host/host_dk.c). It costs the GPU some time. Takes effect\n"
		"at the next start." },
	{ "debug.gpu_fault_test", _config_boolean, "false", "HALO_GPU_FAULT_TEST", _environment_set_is_true,
		_platform_android,
		"Make the GPU fault on purpose at the 1200th frame, to see\n"
		"debug.gpu_trace's record. Takes effect at the next start." },
	{ "debug.gpu_profile", _config_boolean, "false", "HALO_GPU_PROFILE", _environment_set_is_true, _platform_android,
		"Every 300 frames, log the GPU's time for each part of the frame, like\n"
		"the sky, the objects and the fog, and what a frame asks of it. Takes\n"
		"effect at the next start." },
	{ "debug.gpu_capture", _config_boolean, "false", "HALO_GPU_CAPTURE", _environment_set_is_true, _platform_android,
		"With debug.gpu_profile: time one frame in every 300, draw by draw, and\n"
		"log the GPU's time by shader, target and kind of command. Takes effect\n"
		"at the next start." },
	{ "debug.gpu_experiment", _config_string, "\"\"", "HALO_GPU_EXPERIMENT", _environment_value, _platform_android,
		"Measure what a change could save, as a list separated by commas.\n"
		"\"no_compression\" draws render targets without hardware compression.\n"
		"\"no_target_barriers\" skips the wait before a render target change,\n"
		"and may draw wrong. \"lod_bias\" samples textures three levels smaller,\n"
		"so they blur. Leave it empty for none. Takes effect at the next start." },
	{ "debug.gpu_shader_ranges", _config_boolean, "true", "HALO_GPU_SHADER_RANGES", _environment_value,
		_platform_android,
		"Leave out the pixel shader clamps their values can't need\n"
		"(port/switch/guest/nv2a_psh_dk.c). false writes them all, as before,\n"
		"to compare. Takes effect at the next start." },
	{ "debug.gpu_texture_clip", _config_string, "\"on\"", "HALO_GPU_TEXTURE_CLIP", _environment_value,
		_platform_android,
		"Draw shadows cast on the level only over their map: \"on\" or \"off\".\n"
		"\"wide\" clips them at limits nothing reaches, to measure the clip's\n"
		"own effect. Takes effect at the next start." },
	{ "debug.original_zoom", _config_boolean, "false", "HALO_ORIGINAL_ZOOM", _environment_value, _platform_android,
		"Draw the zoom's blur the way the game does, in passes over the whole\n"
		"screen. false draws it on a small copy and blends that over once, which\n"
		"takes about 3.7 ms less of the GPU's frame at 720p. Takes effect at\n"
		"the next start." },
	{ "debug.gpu_blend_discard", _config_boolean, "true", "HALO_GPU_BLEND_DISCARD", _environment_value,
		_platform_android,
		"Skip a blended draw's pixels that would leave the screen as it was,\n"
		"like the empty parts of particles and glows. false blends them all,\n"
		"as before, to compare. Takes effect at the next start." },
	{ "debug.render_thread", _config_boolean, "true", "HALO_RENDER_THREAD", _environment_value, _platform_android,
		"Turn the game's drawing commands into the GPU's on a thread of their\n"
		"own, on another core, while the game goes on with its next frame.\n"
		"false runs them on the game's thread, as before. Takes effect at the\n"
		"next start." },
	{ "debug.gpu_draw_scissor", _config_boolean, "true", "HALO_GPU_DRAW_SCISSOR", _environment_value,
		_platform_android,
		"Draw an object's shadow and a dynamic light's pass only inside the\n"
		"part of the screen they can change. false draws their whole\n"
		"triangles, as before, to compare. Takes effect at the next start." },
	{ "debug.original_blur", _config_boolean, "false", "HALO_ORIGINAL_BLUR", _environment_value, _platform_android,
		"Draw a blur screen effect, as in cutscenes, the way the game does: in\n"
		"passes over the whole screen. false draws its passes on a small copy.\n"
		"Takes effect at the next start." },
	{ "debug.gpu_glsl_folder", _config_string, "\"\"", "HALO_GPU_GLSL_FOLDER", _environment_value, _platform_android,
		"A folder to write each shader the game draws with to, as GLSL named by\n"
		"its hash. Those are the names debug.gpu_capture logs. The folder must\n"
		"exist. Leave it empty for none." },
	{ "debug.profiler", _config_boolean, "false", "HALO_PROFILER", _environment_set_is_true, _platform_android,
		"Profile Chupathingy. It samples where its threads are debug.profile_hz\n"
		"times a second, and writes the counts to the profile folder every 20\n"
		"seconds, for tools/switch_profile.py. Takes effect at the next start." },
	{ "debug.profile_hz", _config_integer, "500", "HALO_PROFILE_HZ", _environment_value, _platform_android,
		"The profiler's samples a second, when debug.profiler is on." },
	{ "debug.texture_verify_compressed", _config_boolean, "false", "HALO_TEXTURE_VERIFY_COMPRESSED",
		_environment_set_is_true, _platform_android,
		"Read each DXT-compressed texture back after it is written, and log\n"
		"where it differs from the game's bytes (port/switch/host/host_dk.c).\n"
		"It is slow: it waits for the GPU each time. Takes effect at the next\n"
		"start." },
#endif

	/* ---- console: the original Xbox's own (port/xbox/src/xbox_config.c),
	once empty files beside default.xbe (D:\memory_64.txt and the rest), and
	the consoles' on the shared GL layer */
	/* (true by default since 0.9.3a: the build runs on modded consoles only,
	where the open mode costs nothing. A file that names false keeps it; one
	that left it commented out follows. No config_old_defaults row, so a
	"bypass_security = false" is never taken out as an old default) */
	{ "console.bypass_security", _config_boolean, "true", NULL, _environment_value, _platform_xbox,
		"Start the network in its open mode, XNet without its security.\n"
		"Internet play, the game list and play with the PC builds need it.\n"
		"On by default: the game runs on modded consoles only. false keeps\n"
		"System Link's security, with Xboxes only, and turns internet play\n"
		"off. Read when Chupathingy starts." },
	{ "console.xnet_pages", _config_integer, "40", NULL, _environment_value, _platform_xbox,
		"The network's own memory with console.bypass_security on, in 4 KB\n"
		"pages, 24 to 128. 40 is the default. The retail game's System Link\n"
		"used 24 and a dashboard uses 64. More can help a busy internet game\n"
		"and costs a 64 MB console the memory. Read when the network starts." },
	{ "console.memory_class", _config_string, "\"auto\"", NULL, _environment_value, _platform_xbox,
		"The console's memory class. \"auto\" uses the console's own. A console\n"
		"with 128 MB or more, like the common upgrade or a devkit, gets extras:\n"
		"larger texture and sound caches, render buffers and network queues.\n"
		"\"64\" uses a stock Xbox's sizes on any console, to test the 64 MB\n"
		"baseline or when an extra misbehaves. The game itself stays the same." },
	{ "console.delta", _config_string, "\"auto\"", NULL, _environment_value, _platform_xbox,
		"Delta Peer. When you join a game whose host offers it, tell the host\n"
		"this is an Xbox: its platform and memory, nothing else. The stats site,\n"
		"the scoreboard and the server then show Xbox. \"auto\" is on. \"off\"\n"
		"uses the legacy protocol alone. The game plays the same either way." },
	{ "console.game_list_server", _config_string, "\"\"", NULL, _environment_value, _platform_xbox,
		"Where to get the game list when warthog.milenko.org does not resolve:\n"
		"\"host\" or \"a.b.c.d\", with \":port\" if needed. Leave it empty for\n"
		"none." },
	{ "console.join", _config_string, "\"\"", NULL, _environment_value, _platform_xbox,
		"For testing joins without the game list. System Link joins a host's\n"
		"LAN address, like \"192.168.1.20\", directly. Y in ONLINE GAMES joins\n"
		"an invite, like \"halo://join/...\". Leave it empty for none." },
	{ "console.trace", _config_boolean, "false", NULL, _environment_value, _platform_xbox,
		"Detailed traces in debug.txt, for reporting a join that fails: the\n"
		"main loop each second, every hop of an internet join and the games\n"
		"advertised. Other hosts show only as tags, never by their addresses." },
	{ "console.log_flush", _config_string, "\"buffered\"", NULL, _environment_value, _platform_xbox,
		"When debug.txt is written. \"buffered\" keeps lines in memory and\n"
		"writes them together: once a second, when 8 KB are waiting, and at\n"
		"once for an assert, an exit or a crash. \"every_line\" writes each line\n"
		"as it comes. That is slow, with a file opened for each, but it keeps\n"
		"even the last line before the console stops, for a crash hunt." },
	{ "console.perf_log", _config_boolean, "false", NULL, _environment_value, _platform_xbox | _platform_console_gl,
		"For finding what makes a scene slow. Once a second, write a line to\n"
		"debug.txt with the frame time, average and worst, and the time each\n"
		"part of the frame took: game ticks, the render's parts, sound, network,\n"
		"present and the wait for the screen. The line also has the draw calls\n"
		"and objects drawn. Zooming in or out adds a line. Read when\n"
		"Chupathingy starts." },
	{ "console.perf_gpu_sync", _config_boolean, "false", NULL, _environment_value, _platform_xbox,
		"With console.perf_log: wait for the graphics chip to finish at each\n"
		"timed part of the render. Each part's time is then what the chip spent\n"
		"drawing it, not only the processor's share. It slows the game down.\n"
		"Read when Chupathingy starts." },
	{ "console.frame_overlap", _config_boolean, "false", NULL, _environment_value, _platform_console_gl,
		"A test for the frame rate: start the next frame while the graphics\n"
		"chip still draws this one and the screen waits to show it, as most\n"
		"Wii U games do. A scene whose processor and chip work, one after the\n"
		"other, take more than a sixtieth of a second can then still hold 60\n"
		"frames a second, with the picture shown one frame later. false, the\n"
		"default, waits for each frame to be on the screen before the next\n"
		"starts. Read when it changes." },
	{ "console.visibility_test_runs", _config_boolean, "true", NULL, _environment_value, _platform_console_gl,
		"Draw the lens flares' visibility tests as one run. After the first,\n"
		"each test keeps the first one's state and is only a query and a draw\n"
		"call. The picture is the same. false draws each test in full, to\n"
		"compare. Read when Chupathingy starts." },
	{ "console.native_tiled_textures", _config_boolean, "false", NULL, _environment_value, _platform_console_gl,
		"With display.renderer = \"native\": textures in the GPU's tiled layout,\n"
		"which it samples faster. A test: false keeps them linear, as the\n"
		"other renderer makes them. Read when Chupathingy starts." },
	{ "console.native_in_place", _config_boolean, "true", NULL, _environment_value, _platform_console_gl,
		"With display.renderer = \"native\": the graphics chip reads the map's\n"
		"vertices where they are in memory. false copies every vertex for each\n"
		"frame instead, as the other renderer does: slower, for comparing when\n"
		"models look broken. Read when Chupathingy starts." },
	/* (the Vita: vita_glue.c halo_brightness_curve, applied in vita_gxm.c's
	blit of the 3D picture to the display. Missing from this build's list
	until 2026-12-08, so it read 0: the picture was lifted by k = 1.4, much
	brighter than the game draws it) */
	{ "display.brightness", _config_integer, "5", "HALO_BRIGHTNESS", _environment_value, _platform_all,
		"Brightness of the 3D picture, 0 to 10: 5 is the picture as the game\n"
		"draws it, higher lifts the darks and the midtones, lower deepens\n"
		"them (the interface is not changed). Costs no frame time." },
	{ "console.map_swap_cache", _config_boolean, "false", NULL, _environment_value, _platform_xbox360,
		"Load maps faster after the first time. The first time a map loads,\n"
		"keep a copy of its tags in the console's byte order in cache\\maps on\n"
		"the drive (about 8 MB for Blood Gulch, 20 to 30 MB for a campaign map),\n"
		"and read that copy on later loads instead of converting the map again.\n"
		"Your maps are never changed. A copy that no longer matches its map\n"
		"or this build is not used. The cache folder is safe to delete. Read\n"
		"as each map loads." },
	{ "display.gamma", _config_real, "1.0", "HALO_GAMMA", _environment_value, _platform_desktop | _platform_xbox360,
		"BRIGHTNESS: the picture on its way to the screen. 1.0 (the default)\n"
		"shows it as drawn, as on the Xbox; higher values lift the dark areas\n"
		"(the picture is raised to 1/gamma), up to 2.0, and lower ones deepen\n"
		"them, down to 0.5. The HUD changes with it. On a computer, the bgfx and\n"
		"OpenGL renderers; on the Xbox 360, for matching the original Xbox on\n"
		"the same TV. Changes at once." },
	{ "console.picture_frame", _config_integer, "0", NULL, _environment_value, _platform_console_gl,
		"For comparing the renderers: the picture of this frame, and of the\n"
		"frame three times as late, written beside the game as pictureN.raw\n"
		"(the console's own pixels, untiled). 0, the default, writes none." },
	{ "console.widget_pool_log", _config_boolean, "false", NULL, _environment_value,
		_platform_xbox | _platform_console_gl,
		"For sizing the menus' memory: write a line to debug.txt each time the\n"
		"menus reach a new high in widget memory, by 1 KB or more, with the\n"
		"pool's size. Read once the menus start." },
	{ "console.ce_reduce_bitmaps", _config_boolean, "true", NULL, _environment_value, _platform_xbox,
		"On a 64 MB console, a Custom Edition map's large textures load at half\n"
		"size (a 2048x2048 lightmap at a quarter), so a Halo 2 map's frame fits\n"
		"the console's texture memory, as the Xbox's own maps were made to. The\n"
		"HUD and the menus keep theirs. false loads every texture whole, which\n"
		"can halt a large map. A console with 128 MB or more never does this.\n"
		"Read as each map loads." },
	{ "console.debug_geometry", _config_boolean, "false", NULL, _environment_value, _platform_xbox,
		"For development: the debug build's debug geometry, the lines and\n"
		"triangles that debug commands draw. Its buffers take 1440 KB. It is\n"
		"off because the retail game had none, and a stock 64 MB console may\n"
		"not have the room." },
};

#define NUMBER_OF_CONFIG_SETTINGS (sizeof(config_settings) / sizeof(config_settings[0]))

/* The first line of the block before the Advanced part of a new file
(config_default_text). A setting added to the section before it goes above
it (config_add_missing). */
#define CONFIG_ADVANCED_MARK "# ---- Advanced"

/* The file's sections, in the order a new file has them, with the short
note written under each one's [header]. The advanced ones come last, after
the Advanced block. A section not listed here goes before them. */
static const struct
{
	const char *name;
	int advanced;
	const char *intro;
} config_sections[] =
{
	{ "display", 0,
		"The picture and what shows on screen. Video Setup in the menus\n"
		"changes many of these. The first few are the ones most people change." },
	{ "tuning", 0,
		"Performance knobs (display.preset's Performance sets some). Each\n"
		"changes only what is drawn, never how the game plays. The log lists\n"
		"what differs from the defaults." },
	{ "audio", 0,
		"Volumes, the sound output, surround and Headphone 3D. Audio Setup in\n"
		"the menus changes most of these." },
	{ "input", 0,
		"Mouse, touch and gyro aiming. The keys are in [controls]." },
	{ "controls", 0,
		"Keyboard and mouse controls. Settings > Controls Setup changes them.\n"
		"Each control takes up to two inputs, separated by a comma, like\n"
		"\"F, Mouse 4\". Keys use their US keyboard names, like \"W\", \"Space\",\n"
		"\"Left Ctrl\" or \"F1\". The mouse has \"Mouse Left\", \"Mouse Right\",\n"
		"\"Mouse Middle\", \"Mouse 4\", \"Mouse 5\", \"Wheel\", \"Wheel Up\" and\n"
		"\"Wheel Down\". Leave a control empty for none." },
#ifdef HALO_CAPTURE
	{ "clips", 0,
		"Video clips of the last moments of a game (F10)." },
#endif
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
	{ "films", 0,
		"Films of your last games, beside your saves." },
#endif
	{ "chat", 0,
		"The text chat you see and send. The chat rules for games you host are\n"
		"in [network]." },
#ifdef HALO_GUIDE
	{ "delta", 0,
		"The Delta Guide, which opens over the menus or a game (F3), and its\n"
		"party." },
#endif
	{ "game", 0,
		"How games play. The bomb settings are for Bomb and Grifball games you\n"
		"host." },
#if HALO_MPBOTS
	{ "mpbots", 0,
		"Computer players (bots) in split screen games and the system link\n"
		"games you host. Off by default." },
#endif
	{ "shadowrun", 0,
		"The Shadowrun prototype's mode: which build's look, where they differ." },
#if defined(HALO_HALO2)
	{ "halo2", 0,
		"Halo 2 mode's own." },
	{ "halo3", 0,
		"Halo 3 mode's own." },
#endif
#ifdef HALO_LUA
	{ "lua", 0,
		"Mods' Lua scripts made for Chimera." },
#endif
	{ "network", 0,
#ifdef HALO_SERVER
		"Internet play, the Server Browser, the game list and Delta Stats. Most\n"
		"servers never need the ones near the end." },
#else
		"Online play, hosting, co-op and the game list. Network Setup and\n"
		"Server Setup in the menus change many of these. Most people never\n"
		"need the ones near the end." },
#endif
	{ "launcher", 0,
		"The setup screen that can open before the game." },
	{ "update", 0,
		"Checking for new versions." },
	{ "discord", 0,
		"What Discord shows while you play." },
	{ "crash_reports", 0,
		"Crash reports." },
	{ "paths", 0,
		"Where Chupathingy finds and keeps its files. Leave these empty unless\n"
		"you moved something." },
	{ "performance", 0,
		"The console's processor speed." },
	{ "debug", 1,
		"Logs, test scripts and renderer checks." },
	{ "console", 1,
		"The consoles' own settings: the network's security, memory, logs and\n"
		"tests." },
};

#define NUMBER_OF_CONFIG_SECTIONS (sizeof(config_sections) / sizeof(config_sections[0]))

#ifdef HALO_ANDROID
#define CONFIG_PLATFORM _platform_android
#elif defined(HALO_ANDROID32)
/* (the 32-bit Android build: the desktop's settings and the touch controls') */
#define CONFIG_PLATFORM (_platform_desktop | _platform_android)
#elif defined(HALO_XBOX_CONSOLE)
#define CONFIG_PLATFORM _platform_xbox
#elif defined(HALO_XBOX360_CONSOLE)
#define CONFIG_PLATFORM (_platform_desktop | _platform_windows | _platform_console_gl | _platform_xbox360)
#elif defined(HALO_CONSOLE_GL_LAYER) && defined(_WIN32)
#define CONFIG_PLATFORM (_platform_desktop | _platform_windows | _platform_console_gl)
#elif defined(HALO_CONSOLE_GL_LAYER)
#define CONFIG_PLATFORM (_platform_desktop | _platform_console_gl)
#elif defined(_WIN32)
#define CONFIG_PLATFORM (_platform_desktop | _platform_windows)
#else
#define CONFIG_PLATFORM _platform_desktop
#endif

/* whether the setting is written in the file: a new file has it, and an
older one gets it when it is missing (config_add_missing). Every one of the
build's is, but on the dedicated server only those it reads
(_platform_server) */
static int config_setting_written(const struct config_setting *setting)
{
	if (setting->platforms & (_platform_old | _platform_when_used))
		return 0;
#ifdef HALO_SERVER
	if (!(setting->platforms & _platform_server))
		return 0;
#endif
	if (setting->platforms & _platform_unlisted)
		return 0;
	return (setting->platforms & CONFIG_PLATFORM) != 0;
}

struct config_value
{
	int boolean;
	long integer;
	double real;
	char *string;
};

static struct config_value config_values[NUMBER_OF_CONFIG_SETTINGS];
/* whether the file or the environment gives the setting a value */
static int config_given[NUMBER_OF_CONFIG_SETTINGS];
/* a title's value for this session (config_override, title_overrides.c),
read in place of config_values' while it stands; and the Settings row's note
for it. The player's value and config.toml are left as they are */
static int config_overridden[NUMBER_OF_CONFIG_SETTINGS];
static struct config_value config_override_values[NUMBER_OF_CONFIG_SETTINGS];
static const char *config_override_notes[NUMBER_OF_CONFIG_SETTINGS];
/* the settings an existing file would see change with this version's
defaults, until the player is asked (config_find_new_defaults): 1 for one
that follows the default (commented out, or not there), 2 for one that an
older version wrote as a value beside the commented one; and the old
default each had, as written */
static int config_pending[NUMBER_OF_CONFIG_SETTINGS];
static const char *config_pending_old[NUMBER_OF_CONFIG_SETTINGS];
/* an older file with display.max_fps other than 30 and display.interpolation
false, which drew the game's own 30 frames a second: since v0.9.3 FRAME RATE
alone decides, and that rate would be drawn smooth. Asked about once with
the new defaults (generation 13); until then it draws as it did
(config_interpolation), and Keep mine writes display.max_fps = 30 */
static int config_frame_rate_pending;
/* an older file's display.glow "shafts", retired in v0.9.3: the sun's
light shafts, which the desktop OpenGL renderer draws where
modern_lighting.c has its real code (CONFIG_GLOW_SHAFTS_DRAWN: Windows,
Linux and FreeBSD, 32-bit and 64-bit). Asked about once with the new
defaults (generation 16), where they are drawn; until then they are, and
the new settings write "on" (config_retire_old_values does it unasked
where "shafts" draws as "on") */
static int config_glow_shafts_pending;
static int config_loaded = 0;
/* config_read_only's: this run writes no settings */
static int config_no_writes = 0;
#ifndef HALO_CONSOLE_NO_UPDATER
/* update.auto as the file or the environment gave it, in a packaged
install, where update.auto itself is off (config_load) */
static int packaged_update_check = 1;
#endif
static pthread_mutex_t config_lock = PTHREAD_MUTEX_INITIALIZER;
/* the preset's log lines (config_presets_apply), held while config_lock is
and written once it is let go (config_unlock_and_say), so that a slow log
file never holds up the settings' other readers and writers: game issue
#2421 */
static char config_said[8192];
static size_t config_said_length;

/* a line for the log, with config_lock held: kept, in order, until
config_unlock_and_say (one with no room left is written at once) */
static void config_say(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void config_say(const char *format, ...)
{
	size_t room = sizeof(config_said) - config_said_length;
	va_list arguments;
	int length;

	va_start(arguments, format);
	length = vsnprintf(config_said + config_said_length, room, format, arguments);
	va_end(arguments);
	if (length >= 0 && (size_t)length < room)
	{
		config_said_length += (size_t)length + 1;
		return;
	}
	va_start(arguments, format);
	{
		char line[1024];

		vsnprintf(line, sizeof(line), format, arguments);
		platform_log("%s", line);
	}
	va_end(arguments);
}

/* config_lock let go, then the lines config_say kept written, in order */
static void config_unlock_and_say(void)
{
	size_t length = config_said_length;
	char *lines = length ? malloc(length) : NULL;
	size_t at;

	if (lines)
		memcpy(lines, config_said, length);
	config_said_length = 0;
	pthread_mutex_unlock(&config_lock);
	for (at = 0; lines && at < length; at += strlen(lines + at) + 1)
		platform_log("%s", lines + at);
	free(lines);
}

/* ---------- the file */

int platform_packaged(void)
{
#if defined(HALO_ANDROID) || defined(HALO_XBOX_CONSOLE)
	return 0;
#else
	static int packaged = -1;

	if (packaged < 0)
	{
		char path[1100];
		SDL_PathInfo information;

		packaged = packaged_install_marked(getenv("HALO_PACKAGED"),
			packaged_install_file_path(path, sizeof(path), SDL_GetBasePath()) &&
			SDL_GetPathInfo(path, &information) && information.type == SDL_PATHTYPE_FILE);
	}
	return packaged;
#endif
}

#if defined(__linux__) && !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
/* whether the game runs from an AppImage's files unpacked, as RecompLauncher
plays one (and --appimage-extract leaves one): APPDIR names the folder, as
the AppImage's runtime does, but APPIMAGE is not set, and the game is its
usr/bin (base, the executable's folder), which the next version's files
replace. What the game writes then goes where a mounted AppImage's does */
static int linux_in_unpacked_appimage(const char *base)
{
	const char *appdir = getenv("APPDIR");
	char folder[PATH_MAX];
	size_t length;

	if (!appdir || !*appdir || !base || !*base || !realpath(appdir, folder))
		return 0;
	length = strlen(folder);
	while (length > 1 && folder[length - 1] == '/')
		folder[--length] = '\0';
	return !strncmp(base, folder, length) && base[length] == '/';
}

/* An AppImage (which sets APPIMAGE) runs from its own file, mounted
read-only, and a packaged install (packaged_install.h) from a folder its
player cannot write: their data and settings go in the save root's usual
place (save_folder.c), or a test's HALO_SAVE_ROOT. So do those of a game in
any folder it cannot write, but what that folder has of its own is kept
where it is: setup is the entry, in any case, that keeps one kind of file
there ("maps" for the data and the logs, "config.toml" for the settings).
A read-only copy with maps/ and no config.toml (an administrator's
/opt folder) keeps its maps and its settings now go home, where they can be
saved; one with config.toml and no maps/ keeps its settings and copies the
maps home. One with both, or a folder the game can write, is as before. */
static int linux_home_folder(char *path, unsigned long size, const char *setup)
{
	const char *appimage = getenv("APPIMAGE");
	const char *save_root = getenv("HALO_SAVE_ROOT");
	const char *data_home = getenv("XDG_DATA_HOME");
	const char *home = getenv("HOME");
	const char *base = SDL_GetBasePath();
	int writable = !base || !*base || access(base, W_OK) == 0;
	char found[256];

	if (!packaged_install_files_in_home((appimage && *appimage) || linux_in_unpacked_appimage(base),
			platform_packaged(), writable,
			writable || posix_find_entry_case_insensitive(base, setup, found, sizeof(found))))
	{
		return 0;
	}
	if (save_root && *save_root)
		snprintf(path, (size_t)size, "%s", save_root);
	else if (data_home && *data_home)
		snprintf(path, (size_t)size, "%s/chupathingyce", data_home);
	else if (home && *home)
		snprintf(path, (size_t)size, "%s/.local/share/chupathingyce", home);
	else
		return 0;
	SDL_CreateDirectory(path);
	return 1;
}
#endif

int platform_app_folder(char *path, unsigned long size)
{
#if defined(__APPLE__) && !defined(HALO_XBOX_CONSOLE)
	const char *base = SDL_GetBasePath();
	const char *home = getenv("HOME");

	if (!base || !strstr(base, ".app/Contents/") || !home || !*home)
		return 0;
	snprintf(path, (size_t)size, "%s/Library/Application Support/ChupathingyCE", home);
	SDL_CreateDirectory(path);
	return 1;
#elif defined(__linux__) && !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
	/* (the data and the logs: a read-only folder's own maps/ kept where it
	is; config_path asks for config.toml the same way) */
	return linux_home_folder(path, size, "maps");
#else
	(void)path;
	(void)size;
	return 0;
#endif
}

static void config_path(char *path, size_t size)
{
#if !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
	char folder[1024];
#endif
#if !defined(HALO_RELEASE) && !defined(HALO_XBOX_CONSOLE)
	/* (tests: HALO_CONFIG_PATH, a test copy's own config.toml, wherever
	the rest would look; on Linux the settings are beside the executable
	when that folder can be written, so test copies of one build would
	share them otherwise) */
	const char *test_path = getenv("HALO_CONFIG_PATH");

	if (test_path && *test_path)
	{
		snprintf(path, size, "%s", test_path);
		return;
	}
#endif
#if defined(__APPLE__) && !defined(HALO_XBOX_CONSOLE)
	const char *save_root = getenv("HALO_SAVE_ROOT");

	/* (a copy given a save root of its own, a test's, keeps its settings
	there too, not in the player's; a new one is made, so its settings can
	be written) */
	if (save_root && *save_root)
	{
		SDL_CreateDirectory(save_root);
		snprintf(path, size, "%s/config.toml", save_root);
		return;
	}
#endif
#if !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
	/* (the application's folder: not the application, which is signed, or
	the AppImage, which cannot be written) */
#if defined(__linux__)
	/* (on Linux by config.toml, not maps/: a read-only folder's own
	config.toml is read where it is, and without one the settings go where
	they can be saved: linux_home_folder) */
	if (linux_home_folder(folder, sizeof(folder), "config.toml"))
#else
	if (platform_app_folder(folder, sizeof(folder)))
#endif
	{
		snprintf(path, size, "%s/config.toml", folder);
		return;
	}
#endif
#if defined(HALO_XBOX_CONSOLE)
	/* beside default.xbe */
	snprintf(path, size, "d:\\config.toml");
#elif defined(HALO_ANDROID) || defined(HALO_CONSOLE_CONFIG_IN_DATA_ROOT)
	/* the data folder, which the app names (port/android/host/host_main.c),
	or a console's launch script (the Steam Link's, on its USB stick: the box
	puts the app back as it was each time it boots with the package on the
	stick, and anything beside the executable with it) */
	const char *root = getenv("HALO_DATA_ROOT");

	snprintf(path, size, "%s/config.toml", root && *root ? root : ".");
#else
	/* the executable's folder, with its separator */
	const char *base = SDL_GetBasePath();

	snprintf(path, size, "%sconfig.toml", base ? base : "");
#endif
}

/* the consoles that write config.toml through the C runtime's files and
put it in place with config_console_replace: the original Xbox and the
Switch (HALO_XBOX_CONSOLE), and the 360, whose platform layer's fopen,
rename and remove take its own paths (warthog-360's
halo_xbox360_file_names.h) and whose rename won't replace a file */
#if defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)
#define CONFIG_CONSOLE_FILES
#endif

#ifdef CONFIG_CONSOLE_FILES
/* a finished config.toml.new put in place on a console, whose rename may
not replace a file: the old file is moved aside to config.toml.old first,
the new one renamed in, and only then the old one removed. 1 when it is in
place; 0 when the old file could not be moved aside (it is still there,
and the new one can go); -1 when the new one could not be renamed in after
it (the old file is put back, and the new one is kept). config.toml.old
beside config.toml.new is what shows the new one was finished:
config_console_recover */
static int config_console_replace(const char *path, const char *temporary)
{
	char old[1100];

	if (rename(temporary, path) == 0)
		return 1;
	snprintf(old, sizeof(old), "%s.old", path);
	remove(old);
	if (rename(path, old) != 0)
		return 0;
	if (rename(temporary, path) != 0)
	{
		rename(old, path);
		return -1;
	}
	remove(old);
	return 1;
}

/* config.toml missing: a write that stopped in config_console_replace.
With config.toml.old there, config.toml.new was finished before the old
file was moved aside, so it takes the old one's place; without a .new the
old one goes back. A config.toml.new alone (the first write, cut short)
may be part of a file and is left alone */
static void config_console_recover(const char *path)
{
	char temporary[1100];
	char old[1100];
	FILE *file;

	snprintf(old, sizeof(old), "%s.old", path);
	file = fopen(old, "rb");
	if (!file)
		return;
	fclose(file);
	snprintf(temporary, sizeof(temporary), "%s.new", path);
	if (rename(temporary, path) == 0)
		remove(old);
	else
		rename(old, path);
}
#endif

/* the whole file, NUL terminated, or NULL; free() it */
static char *config_read_file(const char *path, size_t *size)
{
#if defined(HALO_ANDROID) || defined(CONFIG_CONSOLE_FILES)
	FILE *file = fopen(path, "rb");
	char *text = NULL;
	long length;

#ifdef CONFIG_CONSOLE_FILES
	/* (a write that stopped part way through putting the new file in place) */
	if (!file)
	{
		config_console_recover(path);
		file = fopen(path, "rb");
	}
#endif
	if (!file)
		return NULL;
	if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) >= 0 && fseek(file, 0, SEEK_SET) == 0)
	{
		text = malloc((size_t)length + 1);
		if (text && fread(text, 1, (size_t)length, file) == (size_t)length)
		{
			text[length] = 0;
			*size = (size_t)length;
		}
		else
		{
			free(text);
			text = NULL;
		}
	}
	fclose(file);
	return text;
#else
	/* SDL's, for UTF-8 paths on Windows */
	void *data = SDL_LoadFile(path, size);
	char *text;

	if (!data)
		return NULL;
	text = malloc(*size + 1);
	if (text)
	{
		memcpy(text, data, *size);
		text[*size] = 0;
	}
	SDL_free(data);
	return text;
#endif
}

/* config.toml written whole or not at all: the text goes to config.toml.new
beside it, is flushed to the disk, and is then renamed over the old file in
one step (rename; MoveFileExW with MOVEFILE_REPLACE_EXISTING on Windows,
SDL_RenamePath), so a crash or power loss mid-write leaves the old settings
and not a cut-off file. One small file and one flush a write: cheap enough
for a setting changed in a menu or a counter kept in the file */
static int config_write_file(const char *path, const char *text)
{
	char temporary[1100];
	size_t length = strlen(text);
	int written;

	if (config_no_writes)
		return 0;
	if ((size_t)snprintf(temporary, sizeof(temporary), "%s.new", path) >= sizeof(temporary))
		return 0;
#if defined(HALO_ANDROID) || defined(CONFIG_CONSOLE_FILES)
	{
		FILE *file = fopen(temporary, "wb");

		if (!file)
			return 0;
		written = fwrite(text, 1, length, file) == length && fflush(file) == 0;
#if defined(HALO_ANDROID) || defined(HALO_SWITCH_CONSOLE)
		/* (on the Switch, leaving the game is _exit, which does not flush the
		card; without a commit here a setting is kept for this run and gone
		on the next. A file system that cannot sync still gets the rename) */
		if (written)
			fsync(fileno(file));
#endif
		written = fclose(file) == 0 && written;
	}
#ifdef CONFIG_CONSOLE_FILES
	if (written)
	{
		int placed = config_console_replace(path, temporary);

		/* (a finished new file that could not be put in place is kept:
		config_console_recover) */
		if (placed < 0)
			return 0;
		written = placed > 0;
	}
#else
	written = written && rename(temporary, path) == 0;
#endif
	if (!written)
		remove(temporary);
#ifdef HALO_SWITCH_CONSOLE
	if (written)
		host_storage_commit();
#endif
	return written;
#elif defined(HALO_CONSOLE)
	/* (the Wii U, on the shared GL layer: warthog-wiiu's SDL stand-in,
	wiiu_sdl.c, has SDL_SaveFile alone. Written in place there until it has
	SDL_IOFromFile, SDL_FlushIO and SDL_RenamePath too) */
	(void)temporary;
	(void)written;
	return SDL_SaveFile(path, text, length);
#else
	{
		/* (SDL's files, for UTF-8 paths on Windows; SDL_FlushIO is fdatasync,
		or FlushFileBuffers on Windows) */
		SDL_IOStream *stream = SDL_IOFromFile(temporary, "wb");

		if (!stream)
			return 0;
		written = SDL_WriteIO(stream, text, length) == length;
		if (written)
			SDL_FlushIO(stream);
		written = SDL_CloseIO(stream) && written;
	}
	written = written && SDL_RenamePath(temporary, path);
	if (!written)
		SDL_RemovePath(temporary);
	return written;
#endif
}

/* the file's layout: 2 writes a setting at its default commented out (1,
before config_version, wrote every value, which kept a default a later
version changed) */
#define CONFIG_VERSION 2
/* the defaults the game has asked about (game.defaults_answered): 1, the
ones of v0.8.0; 2, network.tunnel_port's 2302 (v0.8.1b); 3, a game you host
starting alone (game.start_with_one_player); 4, Headphone 3D on; 5, the
Xbox's multiplayer by default (v0.9.0: no names above heads, no follow
camera, no team changes in games you host); 6, the Xbox's own resampler
(v0.9.1a); 7, the original Xbox's 4:3 picture (v0.9.2); 8, the Xbox's sound
level (audio.loudness, v0.9.2); 9 was kept for the bgfx renderer's default
(#2204) and never used; 10, Chimera's Lua scripts on (lua.scripts, v0.9.3);
11, bgfx on the 64-bit builds (display.renderer, v0.9.3), after 10 so that
it is asked; 12, the Performance preset on the Steam Link (display.preset,
v0.9.3); 13, smooth motion at a frame rate an older file has beside
display.interpolation false (config_frame_rate_pending, v0.9.3); 14 was
kept for display.glow's retired values and never used; 15, the Chupathingy
menus' settings pages on the overlay (display.menus_engine, v0.9.3), asked
of the files with the Chupathingy menus only (config_find_new_defaults);
16, the glow without the sun's light shafts, display.glow "shafts" retired
(config_glow_shafts_pending, v0.9.3); 17, Forge, push to talk, anisotropic
filtering and full model detail on the computers (v0.9.3). A file answered
for an earlier generation is asked about the later ones only */
#define CONFIG_DEFAULTS_GENERATION 17
/* (generation 13's question: config_frame_rate_pending) */
#define CONFIG_FRAME_RATE_GENERATION 13
/* (generation 16's: config_glow_shafts_pending) */
#define CONFIG_GLOW_SHAFTS_GENERATION 16
#define CONFIG_VERSION_LINE "config_version = 2\n"
#define CONFIG_VERSION_LINES "# Chupathingy uses this line to update the file. Leave it as it is.\n" CONFIG_VERSION_LINE
#define CONFIG_VERSION_TEXT "\n" CONFIG_VERSION_LINES

struct config_text
{
	char *buffer;
	size_t length, capacity;
};

static void config_append(struct config_text *text, const char *string)
{
	size_t length = strlen(string);

	if (text->length + length + 1 > text->capacity)
	{
		size_t capacity = (text->capacity ? text->capacity : 4096) * 2 + length;
		char *buffer = realloc(text->buffer, capacity);

		if (!buffer)
			return;
		text->buffer = buffer;
		text->capacity = capacity;
	}
	memcpy(text->buffer + text->length, string, length + 1);
	text->length += length;
}

/* the first length characters of text, as a string of their own */
static char *config_copy(const char *text, size_t length)
{
	char *copy = malloc(length + 1);

	if (copy)
	{
		memcpy(copy, text, length);
		copy[length] = 0;
	}
	return copy;
}

/* the line's key, if it is "key = ..." (after spaces), in key */
static int config_line_key(const char *line, const char *end, const char *key)
{
	size_t length = strlen(key);

	while (line < end && (*line == ' ' || *line == '\t'))
		line++;
	if ((size_t)(end - line) <= length || strncmp(line, key, length) != 0)
		return 0;
	line += length;
	while (line < end && (*line == ' ' || *line == '\t'))
		line++;
	return line < end && *line == '=';
}

/* the section the line opens, if it is "[section]" (after spaces) */
static int config_line_section(const char *line, const char *end, char *section, size_t size)
{
	const char *close;

	while (line < end && (*line == ' ' || *line == '\t'))
		line++;
	if (line >= end || *line != '[')
		return 0;
	close = memchr(line, ']', (size_t)(end - line));
	if (!close || (size_t)(close - line - 1) >= size)
		return 0;
	memcpy(section, line + 1, (size_t)(close - line - 1));
	section[close - line - 1] = 0;
	return 1;
}

/* the line's key, if it is a setting written at its default, "# key = ..."
(config_append_setting) */
static int config_line_commented_key(const char *line, const char *end, const char *key)
{
	while (line < end && (*line == ' ' || *line == '\t'))
		line++;
	return line < end && *line == '#' && config_line_key(line + 1, end, key);
}

/* one setting as the file holds it: its comment, and its key at the
default, commented out, so that it follows the default of whichever version
reads the file until the player chooses a value (config_write) */
static void config_append_setting(struct config_text *text, const struct config_setting *setting)
{
	const char *dot = strchr(setting->name, '.');
	const char *line;
	char buffer[256];

	config_append(text, "\n");
	for (line = setting->comment; *line;)
	{
		size_t length = strcspn(line, "\n");

		snprintf(buffer, sizeof(buffer), "# %.*s\n", (int)length, line);
		config_append(text, buffer);
		line += length;
		if (*line)
			line++;
	}
#if !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_WIIU_CONSOLE) && \
	!defined(HALO_XBOX360_CONSOLE)
	/* (Android apps and the consoles have no environment to set, and a
	setting without a variable has no line) */
	if (setting->environment)
	{
		switch (setting->environment_style)
		{
		case _environment_value:
			snprintf(buffer, sizeof(buffer), "# (one run: %s=<value>)\n", setting->environment);
			break;
		case _environment_set_is_true:
			snprintf(buffer, sizeof(buffer), "# (one run: %s=1 turns it on)\n", setting->environment);
			break;
		case _environment_set_is_false:
			snprintf(buffer, sizeof(buffer), "# (one run: %s=1 turns it off)\n", setting->environment);
			break;
		}
		config_append(text, buffer);
	}
#endif
	snprintf(buffer, sizeof(buffer), "# %s = %s\n", dot + 1, setting->default_value);
	config_append(text, buffer);
}

/* the top of a new file: what it is, how to change a setting by hand and
how to go back to the defaults */
#if defined(HALO_XBOX_CONSOLE)
#define CONFIG_FILE_HEADER \
	"# Chupathingy settings\n" \
	"#\n" \
	"# This file holds Chupathingy's settings. It sits next to default.xbe.\n" \
	"# The menus change many of them, so you rarely need to edit it.\n" \
	"#\n" \
	"# Each setting has a short note above it. A line that starts with # does\n" \
	"# nothing. A setting you haven't changed is shown commented out at its\n" \
	"# default, and it follows the default of each new version.\n" \
	"#\n" \
	"# To change a setting by hand:\n" \
	"#   1. Remove the \"# \" at the start of its line.\n" \
	"#   2. Change the value. Text goes in quotes. true, false and numbers don't.\n" \
	"#   3. Save the file and restart Chupathingy.\n" \
	"#\n" \
	"# To undo a change, put the \"# \" back. To go back to all the defaults,\n" \
	"# delete this file. Chupathingy writes a new one the next time it starts.\n" \
	"#\n" \
	"# The sections after the Advanced note at the end are for testing and\n" \
	"# support.\n"
#elif defined(HALO_SERVER)
#define CONFIG_FILE_HEADER \
	"# Chupathingy server settings\n" \
	"#\n" \
	"# This file holds the dedicated server's settings: internet play, the\n" \
	"# game list, Delta Stats, the Bomb and Grifball games, its folders and\n" \
	"# its logs. The server's own settings, like its name, players, chat and\n" \
	"# team changes, are in admin/settings.toml in the data folder. sv_set and\n" \
	"# the control panel change those.\n" \
	"#\n" \
	"# The game's settings a server has no use for, like the display, sound\n" \
	"# and controls, are not in this file. An older file that has them still\n" \
	"# works as before.\n" \
	"#\n" \
	"# Each setting has a short note above it. A line that starts with # does\n" \
	"# nothing. A setting you haven't changed is shown commented out at its\n" \
	"# default, and it follows the default of each new version.\n" \
	"#\n" \
	"# To change a setting by hand:\n" \
	"#   1. Remove the \"# \" at the start of its line.\n" \
	"#   2. Change the value. Text goes in quotes. true, false and numbers don't.\n" \
	"#   3. Save the file and restart the server.\n" \
	"#\n" \
	"# To undo a change, put the \"# \" back. To go back to all the defaults,\n" \
	"# delete this file. The server writes a new one the next time it starts.\n" \
	"#\n" \
	"# Each setting's note also names an environment variable. Set it to\n" \
	"# change the setting for one run. It wins over this file.\n" \
	"#\n" \
	"# The sections after the Advanced note at the end are for testing and\n" \
	"# support.\n"
#elif defined(HALO_ANDROID)
#define CONFIG_FILE_HEADER \
	"# Chupathingy settings\n" \
	"#\n" \
	"# This file holds Chupathingy's settings. The menus change many of them,\n" \
	"# so you rarely need to edit it.\n" \
	"#\n" \
	"# Each setting has a short note above it. A line that starts with # does\n" \
	"# nothing. A setting you haven't changed is shown commented out at its\n" \
	"# default, and it follows the default of each new version.\n" \
	"#\n" \
	"# To change a setting by hand:\n" \
	"#   1. Remove the \"# \" at the start of its line.\n" \
	"#   2. Change the value. Text goes in quotes. true, false and numbers don't.\n" \
	"#   3. Save the file and restart Chupathingy.\n" \
	"#\n" \
	"# To undo a change, put the \"# \" back. To go back to all the defaults,\n" \
	"# delete this file. Chupathingy writes a new one the next time it starts.\n" \
	"#\n" \
	"# The sections after the Advanced note at the end are for testing and\n" \
	"# support.\n"
#else
#define CONFIG_FILE_HEADER \
	"# Chupathingy settings\n" \
	"#\n" \
	"# This file holds Chupathingy's settings. The setup screen and the menus\n" \
	"# change most of them, so you rarely need to edit it.\n" \
	"#\n" \
	"# Each setting has a short note above it. A line that starts with # does\n" \
	"# nothing. A setting you haven't changed is shown commented out at its\n" \
	"# default, and it follows the default of each new version.\n" \
	"#\n" \
	"# To change a setting by hand:\n" \
	"#   1. Remove the \"# \" at the start of its line.\n" \
	"#   2. Change the value. Text goes in quotes. true, false and numbers don't.\n" \
	"#   3. Save the file and restart Chupathingy.\n" \
	"#\n" \
	"# To undo a change, put the \"# \" back. To go back to all the defaults,\n" \
	"# delete this file. Chupathingy writes a new one the next time it starts.\n" \
	"#\n" \
	"# Each setting's note also names an environment variable. Set it to\n" \
	"# change the setting for one run. It wins over this file.\n" \
	"#\n" \
	"# The sections after the Advanced note at the end are for testing and\n" \
	"# support.\n"
#endif

/* the block before the Advanced part (CONFIG_ADVANCED_MARK first) */
#define CONFIG_ADVANCED_TEXT \
	"\n" \
	CONFIG_ADVANCED_MARK " ----\n" \
	"#\n" \
	"# Everything below is for testing and support. You don't need it to\n" \
	"# play. Change these only when a developer or a bug report asks you to.\n"

/* whether the section is one of this build's: it has a setting for it */
static int config_section_used(const char *section)
{
	size_t index, length = strlen(section);

	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		if (config_setting_written(&config_settings[index]) &&
			!strncmp(config_settings[index].name, section, length) && config_settings[index].name[length] == '.')
		{
			return 1;
		}
	}
	return 0;
}

/* a section of a new file: its header, its note, and its settings in the
table's order */
static void config_append_section(struct config_text *text, const char *section, const char *intro)
{
	size_t index, length = strlen(section);
	char buffer[256];
	const char *line;

	snprintf(buffer, sizeof(buffer), "\n[%s]\n", section);
	config_append(text, buffer);
	for (line = intro ? intro : ""; *line;)
	{
		size_t line_length = strcspn(line, "\n");

		snprintf(buffer, sizeof(buffer), "# %.*s\n", (int)line_length, line);
		config_append(text, buffer);
		line += line_length;
		if (*line)
			line++;
	}
	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		const struct config_setting *setting = &config_settings[index];

		if (config_setting_written(setting) && !strncmp(setting->name, section, length) &&
			setting->name[length] == '.')
		{
			config_append_setting(text, setting);
		}
	}
}

/* whether the section is in config_sections */
static int config_section_listed(const char *section, size_t length)
{
	size_t index;

	for (index = 0; index < NUMBER_OF_CONFIG_SECTIONS; index++)
	{
		if (strlen(config_sections[index].name) == length && !strncmp(config_sections[index].name, section, length))
			return 1;
	}
	return 0;
}

/* the file with every setting of this build at its default: the sections in
config_sections' order, the advanced ones last after their block, so that
each section is written once */
static char *config_default_text(void)
{
	struct config_text text = { NULL, 0, 0 };
	size_t index;
	int advanced;

	config_append(&text, CONFIG_FILE_HEADER CONFIG_VERSION_TEXT);
	for (advanced = 0; advanced <= 1; advanced++)
	{
		int block_written = 0;

		/* (a section not listed: before the advanced ones) */
		if (advanced)
		{
			char section[64] = "";

			for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
			{
				const struct config_setting *setting = &config_settings[index];
				const char *dot = strchr(setting->name, '.');
				size_t length = dot ? (size_t)(dot - setting->name) : 0;

				if (!dot || !config_setting_written(setting) || length >= sizeof(section) ||
					config_section_listed(setting->name, length))
				{
					continue;
				}
				/* (each such section once: written at its first setting) */
				{
					size_t earlier;
					int seen = 0;

					for (earlier = 0; earlier < index && !seen; earlier++)
					{
						seen = config_setting_written(&config_settings[earlier]) &&
							!strncmp(config_settings[earlier].name, setting->name, length + 1);
					}
					if (seen)
						continue;
				}
				snprintf(section, sizeof(section), "%.*s", (int)length, setting->name);
				config_append_section(&text, section, NULL);
			}
		}
		for (index = 0; index < NUMBER_OF_CONFIG_SECTIONS; index++)
		{
			if (config_sections[index].advanced != advanced || !config_section_used(config_sections[index].name))
				continue;
			if (advanced && !block_written)
			{
				config_append(&text, CONFIG_ADVANCED_TEXT);
				block_written = 1;
			}
			config_append_section(&text, config_sections[index].name, config_sections[index].intro);
		}
	}
	return text.buffer;
}

/* whether text has the setting's line in its section: as a value, or (with
commented) also commented out at its default */
static int config_text_has_key(const char *text, const char *name, int commented)
{
	const char *dot = strchr(name, '.');
	char section[64], current[64] = "";
	const char *line;

	snprintf(section, sizeof(section), "%.*s", (int)(dot - name), name);
	for (line = text; *line;)
	{
		const char *end = line + strcspn(line, "\n");

		if (!config_line_section(line, end, current, sizeof(current)) && !strcmp(current, section) &&
			(config_line_key(line, end, dot + 1) || (commented && config_line_commented_key(line, end, dot + 1))))
		{
			return 1;
		}
		line = *end ? end + 1 : end;
	}
	return 0;
}

/* the settings of this build that text (the file, parsed as table) lacks,
neither a value nor commented out at a default, added to it in their
sections (commented out), keeping the rest as it is: a newer version's
settings appear in an older file. Returns the new text, or NULL if nothing
was missing */
/* (below) */
static long config_setting_index(const char *name);

static char *config_add_missing(const char *text, toml_datum_t table)
{
	char *result = NULL;
	size_t index;

	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		const struct config_setting *setting = &config_settings[index];
		const char *dot = strchr(setting->name, '.');
		const char *current = result ? result : text;
		struct config_text block = { NULL, 0, 0 };
		struct config_text updated = { NULL, 0, 0 };
		char header[40];
		const char *line;
		const char *insert = NULL;

		if (!config_setting_written(setting) || !dot || toml_seek(table, setting->name).type != TOML_UNKNOWN ||
			config_pending[index] || config_text_has_key(current, setting->name, 1))
			continue;
		/* (audio.spatial not while Headphone 3D is asked about: its line marks a
		file written since, config_find_new_defaults) */
		if (!strcmp(setting->name, "audio.spatial") && config_setting_index("audio.hrtf") >= 0 &&
			config_pending[config_setting_index("audio.hrtf")])
			continue;
		snprintf(header, sizeof(header), "[%.*s]", (int)(dot - setting->name), setting->name);
		/* the end of the section's last line that is not blank */
		for (line = current; *line; )
		{
			const char *start = line;
			size_t length = strcspn(line, "\n");

			while (*start == ' ' || *start == '\t')
				start++;
			/* (the Advanced block before the next section is not this one's) */
			if (insert && (*start == '[' || !strncmp(start, CONFIG_ADVANCED_MARK, strlen(CONFIG_ADVANCED_MARK))))
				break;
			if (!insert && !strncmp(start, header, strlen(header)))
				insert = line + length;
			else if (insert && start < line + length && *start != '\r')
				insert = line + length;
			line += length;
			if (*line)
				line++;
		}
		if (insert)
		{
			if (*insert)
				insert++;
			config_append_setting(&block, setting);
		}
		else
		{
			/* no such section: a new one at the end */
			insert = current + strlen(current);
			config_append(&block, current[0] && insert[-1] != '\n' ? "\n\n" : "\n");
			config_append(&block, header);
			config_append(&block, "\n");
			config_append_setting(&block, setting);
		}
		if (!block.buffer)
			continue;
		{
			char *before = config_copy(current, (size_t)(insert - current));

			if (before)
				config_append(&updated, before);
			free(before);
		}
		if (insert > current && insert[-1] != '\n')
			config_append(&updated, "\n");
		config_append(&updated, block.buffer);
		config_append(&updated, insert);
		free(block.buffer);
		if (updated.buffer)
		{
			free(result);
			result = updated.buffer;
			platform_log("settings: added %s (new in this version) at its default", setting->name);
		}
	}
	return result;
}

/* ---------- values */

static int config_text_is_false(const char *text)
{
	char lower[8];
	size_t index;

	for (index = 0; index + 1 < sizeof(lower) && text[index]; index++)
		lower[index] = (char)tolower((unsigned char)text[index]);
	lower[index] = 0;
	return !strcmp(lower, "0") || !strcmp(lower, "false") || !strcmp(lower, "no") || !strcmp(lower, "off");
}

#ifndef HALO_XBOX_CONSOLE
/* whether an environment variable that only has to be set (a
_environment_set_is_*) is: one empty or false is not */
static int config_environment_set(const char *text)
{
	return text[0] && !config_text_is_false(text);
}
#endif

static void config_set_from_text(struct config_value *value, enum config_type type, const char *text)
{
	switch (type)
	{
	case _config_boolean:
		value->boolean = !config_text_is_false(text);
		break;
	case _config_integer:
		value->integer = strtol(text, NULL, 10);
		break;
	case _config_real:
		value->real = strtod(text, NULL);
		break;
	case _config_string:
		/* (the old string is kept, not freed: config_string's callers hold
		its pointer, and Settings writes few, seldom) */
		value->string = strdup(text);
		break;
	}
}

static int config_was_boolean(const char *name);

/* the value in the file, if it is there and of the setting's type */
static void config_set_from_file(struct config_value *value, const struct config_setting *setting,
	toml_datum_t table)
{
	toml_datum_t datum = toml_seek(table, setting->name);
	int wrong_type = 0;

	if (datum.type == TOML_UNKNOWN)
		return;
	switch (setting->type)
	{
	case _config_boolean:
		if (datum.type == TOML_BOOLEAN)
			value->boolean = datum.u.boolean;
		else
			wrong_type = 1;
		break;
	case _config_integer:
		if (datum.type == TOML_INT64)
			value->integer = (long)datum.u.int64;
		else
			wrong_type = 1;
		break;
	case _config_real:
		if (datum.type == TOML_FP64)
			value->real = datum.u.fp64;
		else if (datum.type == TOML_INT64)
			value->real = (double)datum.u.int64;
		else
			wrong_type = 1;
		break;
	case _config_string:
		if (datum.type == TOML_STRING)
		{
			free(value->string);
			value->string = strdup(datum.u.s);
		}
		/* (true or false, as an older version had it: config_old_words) */
		else if (datum.type == TOML_BOOLEAN && config_was_boolean(setting->name))
		{
			free(value->string);
			value->string = strdup(datum.u.boolean ? "true" : "false");
		}
		else
		{
			wrong_type = 1;
		}
		break;
	}
	if (wrong_type)
	{
		static const char *const expected[] = { "true or false", "a whole number", "a number", "a quoted string" };

		platform_log("config.toml line %d: %s should be %s; using %s", datum.lineno, setting->name,
			expected[setting->type], setting->default_value);
	}
}

/* how many times a setting has been written (config_write): readers that
keep a setting watch this, to read it again */
static volatile unsigned long config_change_count;

/* the settings the game asked for last, by their names' hash: a search of
the table compares the name with hundreds of others first, and the Guide's
SETTINGS and the menus' settings screens ask for a few hundred names each
frame (#2749: 64 slots by where the name was kept, a search for most of
them). A slot is only a guess, taken when the name at the index it gives is
the one asked for, so two threads that fill a slot at once, or two names
that share a slot, only cost a search. */
enum
{
	CONFIG_INDEX_GUESSES_LOG2 = 11,
	CONFIG_INDEX_GUESSES = 1 << CONFIG_INDEX_GUESSES_LOG2
};
static unsigned short config_index_guesses[CONFIG_INDEX_GUESSES];

#ifdef HALO_PORT_CONFIG_TEST
/* (tools/test_port_config.py's build only) whether a setting or an
environment variable is declared twice (a second entry is never read:
config_setting_index finds the first), into name: 1, else 0. The test
checks every kind of build has none */
int config_duplicate_setting(char *name, size_t size)
{
	size_t index, other;

	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		for (other = index + 1; other < NUMBER_OF_CONFIG_SETTINGS; other++)
		{
			const char *variable = config_settings[index].environment;

			if (strcmp(config_settings[index].name, config_settings[other].name) &&
				(!variable || !config_settings[other].environment ||
				strcmp(variable, config_settings[other].environment)))
			{
				continue;
			}
			snprintf(name, size, "%s", config_settings[other].name);
			return 1;
		}
	}
	return 0;
}
#endif

static long config_setting_index(const char *name)
{
	size_t index;
	/* (the address's bits mixed, so that names next to each other, or a
	table's size apart, do not take a slot from each other each frame) */
	unsigned short *guess =
		&config_index_guesses[((unsigned int)(size_t)name * 2654435761u) >> (32 - CONFIG_INDEX_GUESSES_LOG2)];
	long guessed = *guess;

	/* (the slot holds the index plus one: 0 is no guess) */
	if (guessed > 0 && guessed <= (long)NUMBER_OF_CONFIG_SETTINGS && !strcmp(config_settings[guessed - 1].name, name))
		return guessed - 1;
	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		if (!strcmp(config_settings[index].name, name))
		{
			*guess = (unsigned short)(index + 1);
			return (long)index;
		}
	}
	return -1;
}

/* a key in the file that is no setting, likely misspelt or in the wrong
section: said in the log, with the section of a setting of that name */
static void config_report_unknown_key(int line, const char *name)
{
	const char *key = strrchr(name, '.');
	const char *found = NULL;
	size_t index, count = 0;

	key = key ? key + 1 : name;
	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		const char *dot = strchr(config_settings[index].name, '.');

		if (dot && !strcmp(dot + 1, key))
		{
			found = config_settings[index].name;
			count++;
		}
	}
	/* (only a name one setting has: the section is then sure) */
	if (count == 1)
	{
		platform_log("config.toml line %d: unknown setting %s, ignored (%s goes under [%.*s])", line, name, key,
			(int)(strchr(found, '.') - found), found);
	}
	else
	{
		platform_log("config.toml line %d: unknown setting %s, ignored", line, name);
	}
}

/* keys in the file that are no setting, likely misspelt */
static void config_report_unknown_keys(toml_datum_t table)
{
	int section_index;

	for (section_index = 0; section_index < table.u.tab.size; section_index++)
	{
		toml_datum_t section = table.u.tab.value[section_index];
		int key_index;

		if (!strcmp(table.u.tab.key[section_index], "config_version"))
			continue;
		if (section.type != TOML_TABLE)
		{
			config_report_unknown_key(section.lineno, table.u.tab.key[section_index]);
			continue;
		}
		for (key_index = 0; key_index < section.u.tab.size; key_index++)
		{
			char name[128];

			snprintf(name, sizeof(name), "%s.%s", table.u.tab.key[section_index], section.u.tab.key[key_index]);
			if (config_setting_index(name) < 0)
				config_report_unknown_key(section.u.tab.value[key_index].lineno, name);
		}
	}
}

/* ---------- older files */

/* the settings whose default an earlier version had otherwise, with that
default as it was written */
static const struct
{
	const char *name;
	const char *default_value;
	/* whether a file of the current layout holding it is moved to the
	current default too (the value was never a choice a player made) */
	int follow;
	/* for an existing file that has the setting at the old default (or not
	set): the change in words, to ask about it (config_find_new_defaults) */
	const char *change;
	/* the generation of defaults it was asked about in (CONFIG_DEFAULTS_GENERATION;
	0 for 1) */
	int generation;
} config_old_defaults[] =
{
	/* upstream's, which ChupathingyCE kept until v0.5.2b */
	{ "display.menus", "\"pc\"", 0, NULL, 0 },
	/* the Xbox's menus, the default until v0.8.0 (a file that names them
	keeps them) */
	{ "display.menus", "\"xbox\"", 0,
		"The Chupathingy menus", 0 },
	/* the Xbox's, until the per-platform defaults of v0.8.0 (a file that
	names them keeps them) */
	{ "display.anti_aliasing", "\"off\"", 0, "Smoother edges with MSAA 2X", 0 },
	{ "display.shadow_resolution", "128", 0, "Sharper shadows at 256", 0 },
	/* asking to join a copied invite, the default until v0.8.0c: a file
	that names "ask" keeps it, one that left it commented out follows
	"never" without a question */
	{ "network.join_from_clipboard", "\"ask\"", 0, NULL, 0 },
#ifdef HALO_HOST_MAP_DOWNLOADS
	/* maps from hosts off, the default until 0.9.3 asked the first time one
	would come (browser_screen.c): a file that names "off" keeps it, one that
	left it commented out follows without a question here, the map's own
	question being the one */
	{ "network.map_downloads_from_host", "\"off\"", 0, NULL, 0 },
#endif
	/* the community site's first address, the default until stats.chupathingy.org
	(the same server, so a file that holds it follows without a question) */
	{ "network.browser_url", "\"https://halo.milenko.org\"", 1, NULL, 0 },
#ifdef HALO_ANDROID
	{ "audio.buffer_frames", "512", 0, "A larger audio buffer of 1024", 0 },
#endif
#ifndef HALO_CONSOLE_NO_DISCORD
	/* OpenCE's Discord application, which ChupathingyCE kept until v0.7.5c
	(Discord showed "OpenCE" as being played) */
	{ "discord.application_id", "\"1553978809840050229\"", 1, NULL, 0 },
#endif
	/* a random port each run, until v0.8.1b gave hosting Halo's 2302 (a file
	that names 0 keeps it; the consoles and the server keep 0) */
	{ "network.tunnel_port", "0", 0, "A fixed port for hosting: UDP 2302", 2 },
	/* a game you host waited for a second player, until it started alone by
	default (a file that names false keeps waiting) */
	{ "game.start_with_one_player", "false", 0, "Start a game you host alone, without waiting for a second player", 3 },
#ifndef HALO_CONSOLE
	/* the stereo pan, the default until Headphone 3D matched the Xbox (a
	file that names "off" keeps it) */
	{ "audio.hrtf", "\"off\"", 0, "Headphone 3D on, as the original Xbox did", 4 },
#endif
#ifndef HALO_CONSOLE
	/* names above every player's head, the default until v0.9.0 played
	multiplayer as the Xbox did (a file that names "all" keeps it, where
	hosts allow it; a console draws none) */
	{ "display.player_names", "\"all\"", 0, "No names above heads, as on the Xbox", 5 },
#endif
	/* the follow camera during a long respawn wait, the default until
	v0.9.0 (a file that names "long_waits" keeps it, where hosts allow it) */
	{ "display.follow_camera", "\"long_waits\"", 0, "No follow camera while you wait to respawn, as on the Xbox", 5 },
	/* team changes while the teams stay balanced, the default of the games
	a player hosted until v0.9.0 (a file that names a rule keeps it) */
	{ "network.team_change", "\"balanced\"", 0, "No team changes in games you host, as on the Xbox", 5 },
#ifndef HALO_CONSOLE_LIGHT_AUDIO
	/* the long windowed sinc, the default until the Xbox's own resampler
	(a file that names "sinc" keeps it) */
	{ "audio.resampling", "\"sinc\"", 0, "Sounds resampled as the Xbox did", 6 },
#endif
	/* the original Xbox following the dashboard's widescreen, the default
	until v0.9.2 made it 4:3 as the retail game was (warthog-xbox #114). A
	file that names "dashboard" keeps it; one that left it commented out
	follows "off" (config_find_new_defaults: the Xbox asks nothing) */
	{ "display.widescreen", "\"dashboard\"", 0, "The 4:3 picture, as the original game had", 7 },
	/* the whole sum, 6 dB over the Xbox's level, the only one until 0.9.2
	(a file from before the setting is asked; "louder" keeps it) */
	{ "audio.loudness", "\"louder\"", 0, "Sound at the original Xbox's level", 8 },
	/* hits with no line of sight refused, the default until 0.9.3 made the
	check log only while it is reworked (#2022): a file that names true
	keeps refusing them; one that left it commented out follows */
	{ "network.hit_line_of_sight", "true", 0, NULL, 0 },
#ifdef HALO_HALO2
	/* Halo 2's hits with no line of sight only logged, the default until
	0.9.3a refused them in Halo 2 games (#4042): a file that names false
	keeps taking them; one that left it commented out follows */
	{ "network.hit_line_of_sight_halo2", "false", 0, NULL, 0 },
#endif
	/* Chimera's Lua scripts off, the default until 0.9.3 ran them, global
	and a map's own, as Chimera does (a file that names false keeps them
	off) */
	{ "lua.scripts", "false", 0, "Chimera Lua scripts on", 10 },
#ifdef HALO_BGFX_DEFAULT
	/* OpenGL (OpenGL ES on the phone), the default until 0.9.3 made it bgfx
	(a file that names "gl", or any other renderer, keeps it) */
#if defined(HALO_VULKAN)
	{ "display.renderer", "\"gl\"", 0, "Vulkan renderer", 11 },
#elif defined(HALO_BGFX_D3D12_DEFAULT)
	{ "display.renderer", "\"gl\"", 0, "Direct3D 12 renderer", 11 },
#elif defined(__APPLE__)
	{ "display.renderer", "\"gl\"", 0, "Metal renderer", 11 },
#else
	{ "display.renderer", "\"gl\"", 0, "Vulkan renderer", 11 },
#endif
#endif
#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	/* the Chupathingy look, the Steam Link's until 0.9.3 started it at the
	Performance preset (a file that names a preset, or had display.look
	"xbox" or tuning.preset "potato", keeps it) */
	{ "display.preset", "\"chupathingy\"", 0, "The Performance preset", 12 },
#endif
#if defined(HALO_GUIDE) && !VITA_MENUS_WIDGETS_DEFAULT
	/* the pages of widgets, the default until 0.9.3 drew Video, Audio and
	Network Setup and Delta Privacy on the overlay (a file that names
	"widgets" keeps them; not asked on the Vita, whose default they still
	are) */
	{ "display.menus_engine", "\"widgets\"", 0, "The new Video, Audio and Network pages", 15 },
#endif
#if !defined(CONSOLE_DEFAULTS) && !defined(HALO_SERVER) && !defined(HALO_CONSOLE_NO_FORGE)
	/* Forge off, the default until 0.9.3 put FORGE in the computers'
	Multiplayer menu (a file that names false keeps it off) */
	{ "game.forge", "false", 0, "Forge in the Multiplayer menu", 17 },
#endif
#if !defined(CONSOLE_DEFAULTS) && !defined(HALO_SERVER) && defined(HALO_PORT_VOICE_AUDIO)
	/* voice chat off, hearing nobody, the default until 0.9.3 made it push
	to talk (a file that names "off" keeps it) */
	{ "audio.voice_chat", "\"off\"", 0, "Voice chat: hear others, hold V or the D-pad right to talk", 17 },
#endif
#if defined(HALO_64BIT) && !defined(HALO_ANDROID) && !defined(HALO_SERVER) && !defined(CONSOLE_DEFAULTS)
	/* the Xbox's texture sampling and model detail, the defaults until
	0.9.3 (a file that names 0 or false keeps them) */
	{ "display.anisotropic_filtering", "0", 0, "Sharper textures at an angle (16X anisotropic filtering)", 17 },
	{ "display.full_model_detail", "false", 0, "Full model detail at any distance", 17 },
#endif
};

#define NUMBER_OF_CONFIG_OLD_DEFAULTS (sizeof(config_old_defaults) / sizeof(config_old_defaults[0]))

/* the settings an earlier version had under another name, whose value the
player chose goes on under the new one (config_forward_renamed), and the
retired settings a newer one does the job of: an older file that has one
still loads, and the old name's lines are taken out of it (a retired
setting with no successor, name NULL: its lines are only taken out) */
static const struct
{
	const char *old_name;
	const char *name;
	/* the old setting's default, as written: a value at it was no choice and
	is only taken out (NULL: every value goes on) */
	const char *old_default;
	/* whether the old value goes on even over a value under the new name:
	the old setting turned the new one on too, as debug.solo_game did */
	int combine;
} config_renamed[] =
{
	/* the loading screen's one least time, until v0.8.0b: a campaign
	level's now (a multiplayer game's starts at its own default) */
	{ "display.loading_screen_min_seconds", "display.loading_screen_campaign_seconds", NULL, 0 },
	/* Mootjuh's first name for starting a hosted game alone, retired:
	either one being true started it alone (its environment variable,
	HALO_SOLO_GAME, still does: config_environment_aliases) */
	{ "debug.solo_game", "game.start_with_one_player", "false", 1 },
	/* the Guide's names, until v0.9.1, when it was named DELTA (its
	environment variables still work: config_environment_renamed) */
	{ "controls.guide", "controls.delta", NULL, 0 },
	{ "controls.guide_button", "controls.delta_button", NULL, 0 },
	{ "guide.hold_back", "delta.hold_back", NULL, 0 },
	{ "guide.pause_menu", "delta.pause_menu", NULL, 0 },
	{ "guide.notify_in_game", "delta.notify_in_game", NULL, 0 },
	{ "debug.guide_open", "debug.delta_open", NULL, 0 },
	{ "debug.guide_toast", "debug.delta_toast", NULL, 0 },
	{ "debug.guide_section", "debug.delta_section", NULL, 0 },
	{ "debug.guide_row", "debug.delta_row", NULL, 0 },
	{ "debug.guide_test", "debug.delta_test", NULL, 0 },
	/* the original Xbox's, retired: a devkit gets 64 MB from the XBE's own
	flag (tools/xbox_package.py --devkit-64mb), and a console with 128 MB
	or more the larger caches on its own (console.memory_class) */
	{ "console.simulate_64mb", NULL, NULL, 0 },
	{ "console.large_caches", NULL, NULL, 0 },
	/* the look and the [tuning] preset, until v0.9.3: one preset now. The
	look's word is the preset's ("xbox", "chupathingy"); tuning.preset's
	"potato" is read first, as "performance" (config_retire_tuning_preset),
	and its other words ("retail", "lan-party") leave the look's */
	{ "display.look", "display.preset", OLD_DEFAULT_LOOK, 0 },
	{ "tuning.preset", NULL, NULL, 0 },
	/* the retired map lists' SHOW and SORT, and the Workshop's MCC
	collections, which nothing reads since v0.9.3: an older file's lines are
	taken out */
	{ "display.map_show_new_game", NULL, NULL, 0 },
	{ "display.map_sort_new_game", NULL, NULL, 0 },
	{ "display.map_show_create_game", NULL, NULL, 0 },
	{ "display.map_sort_create_game", NULL, NULL, 0 },
	{ "game.mcc_collections", NULL, NULL, 0 },
	/* SHARE MY PROFILE's, until v0.9.3b: a signed-in player always shows
	who they are in a game now, and SHARE MY PROFILE is the site's (the
	profile page public: Delta Profile > Privacy), not config.toml's */
	{ "network.share_profile", NULL, NULL, 0 },
};

#define NUMBER_OF_CONFIG_RENAMED (sizeof(config_renamed) / sizeof(config_renamed[0]))

#ifndef HALO_XBOX_CONSOLE
/* the environment variables of retired settings (config_renamed) that still
work: one set (not empty, "0", "false", "no" or "off") turns the boolean
setting that took its place on, over the file and its own variable, as the
two settings together did */
static const struct
{
	const char *environment;
	const char *name;
} config_environment_aliases[] =
{
	{ "HALO_SOLO_GAME", "game.start_with_one_player" },
};

#define NUMBER_OF_CONFIG_ENVIRONMENT_ALIASES (sizeof(config_environment_aliases) / sizeof(config_environment_aliases[0]))

/* the environment variables a renamed setting had (config_renamed): read the
same way as its own, when its own is not set */
static const struct
{
	const char *old_environment;
	const char *environment;
} config_environment_renamed[] =
{
	{ "HALO_KEY_GUIDE", "HALO_KEY_DELTA" },
	{ "HALO_GUIDE_BUTTON", "HALO_DELTA_BUTTON" },
	{ "HALO_GUIDE_HOLD_BACK", "HALO_DELTA_HOLD_BACK" },
	{ "HALO_GUIDE_PAUSE_MENU", "HALO_DELTA_PAUSE_MENU" },
	{ "HALO_GUIDE_NOTIFY_IN_GAME", "HALO_DELTA_NOTIFY_IN_GAME" },
	{ "HALO_GUIDE_OPEN", "HALO_DELTA_OPEN" },
	{ "HALO_GUIDE_TOAST", "HALO_DELTA_TOAST" },
	{ "HALO_GUIDE_SECTION", "HALO_DELTA_SECTION" },
	{ "HALO_GUIDE_ROW", "HALO_DELTA_ROW" },
	{ "HALO_GUIDE_TEST", "HALO_DELTA_TEST" },
	/* (HALO_LOOK and HALO_TUNING_PRESET, display.look's and tuning.preset's
	until v0.9.3, are read as display.preset by config_old_preset_environment) */
};

#define NUMBER_OF_CONFIG_ENVIRONMENT_RENAMED (sizeof(config_environment_renamed) / sizeof(config_environment_renamed[0]))

/* a setting's environment variable, or the one it had before it was renamed */
static const char *config_getenv(const char *environment)
{
	const char *value;
	size_t index;

	if (!environment)
		return NULL;
	value = getenv(environment);
	for (index = 0; !value && index < NUMBER_OF_CONFIG_ENVIRONMENT_RENAMED; index++)
	{
		if (!strcmp(config_environment_renamed[index].environment, environment))
			value = getenv(config_environment_renamed[index].old_environment);
	}
	return value;
}
#endif

/* whether the file's value is the default written as text */
static int config_datum_is(toml_datum_t datum, enum config_type type, const char *text)
{
	struct config_value value = { 0, 0, 0.0, NULL };
	size_t length = strlen(text);

	switch (type)
	{
	case _config_boolean:
		config_set_from_text(&value, type, text);
		return datum.type == TOML_BOOLEAN && !datum.u.boolean == !value.boolean;
	case _config_integer:
		config_set_from_text(&value, type, text);
		return datum.type == TOML_INT64 && datum.u.int64 == value.integer;
	case _config_real:
		config_set_from_text(&value, type, text);
		return (datum.type == TOML_FP64 && datum.u.fp64 == value.real) ||
			(datum.type == TOML_INT64 && (double)datum.u.int64 == value.real);
	case _config_string:
		/* (a TOML basic string without escapes) */
		return datum.type == TOML_STRING && length >= 2 && strlen(datum.u.s) == length - 2 &&
			!strncmp(datum.u.s, text + 1, length - 2);
	}
	return 0;
}

/* a setting's line the player changed but left commented out, "# key =
value" with a value other than the default written there: it does nothing,
which the log says (the file as the game writes it, every line at its
default, says nothing). A setting given a value elsewhere in the file is
left alone */
static void config_report_commented(const char *text, toml_datum_t table)
{
	char section[64] = "";
	const char *line;
	int line_number = 1;

	for (line = text; *line; line_number++)
	{
		const char *end = line + strcspn(line, "\n");
		const char *next = *end ? end + 1 : end;
		size_t index;

		for (index = 0; !config_line_section(line, end, section, sizeof(section)) &&
			index < NUMBER_OF_CONFIG_SETTINGS; index++)
		{
			const struct config_setting *setting = &config_settings[index];
			const char *dot = strchr(setting->name, '.');
			const char *value;
			char *probe;
			size_t probe_size;
			toml_result_t parsed;
			int same;

			if (!(setting->platforms & CONFIG_PLATFORM) || !dot ||
				strncmp(section, setting->name, (size_t)(dot - setting->name)) ||
				section[dot - setting->name] != 0 || !config_line_commented_key(line, end, dot + 1))
			{
				continue;
			}
			if (toml_seek(table, setting->name).type != TOML_UNKNOWN || config_pending[index])
				break;
			/* (the value read as TOML: 1.0 is 1.00) */
			value = (const char *)memchr(line, '=', (size_t)(end - line)) + 1;
			probe_size = (size_t)(end - value) + 8;
			probe = malloc(probe_size);
			if (!probe)
				break;
			snprintf(probe, probe_size, "v = %.*s\n", (int)(end - value), value);
			parsed = toml_parse(probe, (int)strlen(probe));
			same = parsed.ok && config_datum_is(toml_seek(parsed.toptab, "v"), setting->type, setting->default_value);
			toml_free(parsed);
			free(probe);
			if (!same)
			{
				platform_log("config.toml line %d: %s is commented out, so it does nothing; remove the '# ' to use it",
					line_number, setting->name);
			}
			break;
		}
		line = next;
	}
}

/* a file from before config_version (text, parsed as table) wrote every
setting at the default of the version that wrote it, so that a default
changed since never reached it: its lines holding this version's default
are commented out at it, as a new file has them, and config_version
written. Any other value stays, being the player's, even an older
version's default (the player may have chosen it: display.menus = "xbox"),
which the log says. Returns the new text, or NULL if the file has its
version */
static char *config_update_layout(const char *text, toml_datum_t table)
{
	toml_datum_t version = toml_seek(table, "config_version");
	int lines[NUMBER_OF_CONFIG_SETTINGS];
	struct config_text out = { NULL, 0, 0 };
	int line_number = 1, defaults = 0, version_written;
	const char *line;
	size_t index;

	if (version.type == TOML_INT64 && version.u.int64 >= CONFIG_VERSION)
		return NULL;
	/* (an older version's line is changed where it is) */
	version_written = version.type != TOML_UNKNOWN;
	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		const struct config_setting *setting = &config_settings[index];
		toml_datum_t datum = toml_seek(table, setting->name);
		size_t old;

		lines[index] = 0;
		if (datum.type == TOML_UNKNOWN)
			continue;
		if (config_datum_is(datum, setting->type, setting->default_value))
		{
			lines[index] = datum.lineno;
			continue;
		}
		for (old = 0; old < NUMBER_OF_CONFIG_OLD_DEFAULTS; old++)
		{
			if (!strcmp(config_old_defaults[old].name, setting->name) &&
				config_datum_is(datum, setting->type, config_old_defaults[old].default_value))
			{
				platform_log("settings: %s = %s is kept (an older version's default; this version's is %s, which "
					"commenting the line out follows)", setting->name,
					config_old_defaults[old].default_value, setting->default_value);
			}
		}
	}
	for (line = text; *line; line_number++)
	{
		const char *end = line + strcspn(line, "\n");
		const char *next = *end ? end + 1 : end;
		char section[64];
		long setting_index = -1;

		for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
		{
			/* (only the line "key = value" in the section: not a dotted key
			or an inline table, which hold more) */
			if (lines[index] == line_number &&
				config_line_key(line, end, strchr(config_settings[index].name, '.') + 1))
			{
				setting_index = (long)index;
			}
		}
		if (version.type != TOML_UNKNOWN && version.lineno == line_number &&
			config_line_key(line, end, "config_version"))
		{
			config_append(&out, CONFIG_VERSION_LINE);
		}
		else if (setting_index >= 0)
		{
			const struct config_setting *setting = &config_settings[setting_index];
			char buffer[256];

			snprintf(buffer, sizeof(buffer), "# %s = %s\n", strchr(setting->name, '.') + 1, setting->default_value);
			config_append(&out, buffer);
			defaults++;
		}
		else
		{
			char *copy;

			/* (the version goes before the first section, as TOML has it,
			after the blank line that is there) */
			if (!version_written && config_line_section(line, end, section, sizeof(section)))
			{
				config_append(&out, CONFIG_VERSION_LINES "\n");
				version_written = 1;
			}
			copy = config_copy(line, (size_t)(next - line));
			if (copy)
				config_append(&out, copy);
			free(copy);
		}
		line = next;
	}
	if (!version_written)
	{
		if (out.length && out.buffer[out.length - 1] != '\n')
			config_append(&out, "\n");
		config_append(&out, CONFIG_VERSION_TEXT);
	}
	platform_log("settings: config.toml updated (config_version %d): %d lines at this version's default commented "
		"out, to follow it; every other value is kept", CONFIG_VERSION, defaults);
	return out.buffer;
}

/* whether the value is the setting's default, or one an earlier version had */
static int config_datum_is_a_default(toml_datum_t datum, const struct config_setting *setting)
{
	size_t old;

	if (config_datum_is(datum, setting->type, setting->default_value))
		return 1;
	for (old = 0; old < NUMBER_OF_CONFIG_OLD_DEFAULTS; old++)
	{
		if (!strcmp(config_old_defaults[old].name, setting->name) &&
			config_datum_is(datum, setting->type, config_old_defaults[old].default_value))
		{
			return 1;
		}
	}
	return 0;
}

/* whether text has the setting commented out at a default in its section,
"# key = ..." */
static int config_text_has_commented_key(const char *text, const char *name)
{
	const char *dot = strchr(name, '.');
	char section[64], current[64] = "";
	const char *line;

	snprintf(section, sizeof(section), "%.*s", (int)(dot - name), name);
	for (line = text; *line;)
	{
		const char *end = line + strcspn(line, "\n");

		if (!config_line_section(line, end, current, sizeof(current)) && !strcmp(current, section) &&
			config_line_commented_key(line, end, dot + 1))
		{
			return 1;
		}
		line = *end ? end + 1 : end;
	}
	return 0;
}

/* whether the line (from its '#') is a setting commented out, "# key = ..." */
static int config_line_is_commented_setting(const char *line)
{
	const char *start;

	line++;
	while (*line == ' ' || *line == '\t')
		line++;
	start = line;
	while ((*line >= 'a' && *line <= 'z') || (*line >= '0' && *line <= '9') || *line == '_')
		line++;
	if (line == start)
		return 0;
	while (*line == ' ' || *line == '\t')
		line++;
	return *line == '=';
}

/* a version from before config_version, run on a file of this layout, sees
the settings commented out at their default as missing, and adds each as a
value at its own default (with its comment, after a blank line) at the end
of its section: the file then holds the setting twice, "# key = default"
from this layout and "key = value" from the older version, and the value
pins the older version's default. Such a value that is a default, this
version's or an older one, is taken out with its comment, so that the
setting follows this version's default again; a value that is no default
stays, being the player's. With asked, only the settings asked about (and
values at this version's default): one at an older default that the player
kept in an earlier question stays. Returns the new text, or NULL if there
was none */
static char *config_drop_added_defaults(const char *text, toml_datum_t table, const int *asked)
{
	toml_datum_t version = toml_seek(table, "config_version");
	int lines[NUMBER_OF_CONFIG_SETTINGS];
	struct config_text out = { NULL, 0, 0 };
	int line_number = 1, dropped = 0, any = 0;
	const char *line;
	size_t index;

	if (version.type != TOML_INT64 || version.u.int64 < 2)
		return NULL;
	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		const struct config_setting *setting = &config_settings[index];
		toml_datum_t datum = toml_seek(table, setting->name);

		lines[index] = 0;
		if (datum.type != TOML_UNKNOWN && config_datum_is_a_default(datum, setting) &&
			(!asked || asked[index] || config_datum_is(datum, setting->type, setting->default_value)) &&
			config_text_has_commented_key(text, setting->name))
		{
			lines[index] = datum.lineno;
			any = 1;
		}
	}
	if (!any)
		return NULL;
	for (line = text; *line; line_number++)
	{
		const char *end = line + strcspn(line, "\n");
		const char *next = *end ? end + 1 : end;
		int drop = 0;

		for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS && !drop; index++)
		{
			drop = lines[index] == line_number &&
				config_line_key(line, end, strchr(config_settings[index].name, '.') + 1);
		}
		if (drop)
		{
			/* (its comment above it, and the blank line before that) */
			while (out.length)
			{
				size_t start = out.length - 1;
				const char *first;

				while (start > 0 && out.buffer[start - 1] != '\n')
					start--;
				for (first = out.buffer + start; *first == ' ' || *first == '\t'; first++)
				{
				}
				/* (not another setting's line, "# key = value") */
				if (*first != '#' || config_line_is_commented_setting(first))
					break;
				out.length = start;
				out.buffer[start] = 0;
			}
			if (out.length >= 2 && out.buffer[out.length - 1] == '\n' && out.buffer[out.length - 2] == '\n')
				out.buffer[--out.length] = 0;
			dropped++;
		}
		else
		{
			char *copy = config_copy(line, (size_t)(next - line));

			if (copy)
				config_append(&out, copy);
			free(copy);
		}
		line = next;
	}
	platform_log("settings: config.toml held %d settings twice, commented out and as a default an older version "
		"added; those values are taken out, to follow this version's defaults", dropped);
	return out.buffer;
}

/* a default's text without its quotes, as config_write takes it */
static void config_unquote(const char *text, char *out, size_t size)
{
	size_t length = strlen(text);

	if (length >= 2 && text[0] == '"')
	{
		text++;
		length -= 2;
	}
	if (length >= size)
		length = size - 1;
	memcpy(out, text, length);
	out[length] = 0;
}

#ifndef HALO_SERVER
/* whether the setting is commented out in text ("# key = ...") at the value
(a default as written): 1 if so, 0 if at another, -1 if it is not there */
static int config_commented_value_is(const char *text, const struct config_setting *setting, const char *value_text)
{
	const char *dot = strchr(setting->name, '.');
	char section[64], current[64] = "";
	const char *line;

	snprintf(section, sizeof(section), "%.*s", (int)(dot - setting->name), setting->name);
	for (line = text; *line;)
	{
		const char *end = line + strcspn(line, "\n");

		if (!config_line_section(line, end, current, sizeof(current)) && !strcmp(current, section) &&
			config_line_commented_key(line, end, dot + 1))
		{
			const char *value = (const char *)memchr(line, '=', (size_t)(end - line)) + 1;
			size_t probe_size = (size_t)(end - value) + 8;
			char *probe = malloc(probe_size);
			toml_result_t parsed;
			int same;

			if (!probe)
				return 0;
			snprintf(probe, probe_size, "v = %.*s\n", (int)(end - value), value);
			parsed = toml_parse(probe, (int)strlen(probe));
			same = parsed.ok && config_datum_is(toml_seek(parsed.toptab, "v"), setting->type, value_text);
			toml_free(parsed);
			free(probe);
			return same;
		}
		line = *end ? end + 1 : end;
	}
	return -1;
}

#endif

/* An existing file (text, parsed as table) whose settings this version's
defaults would change: those at an older default that follow the default (at
the old one, commented out, or not there at all, the file being from before
the setting), and those an older version wrote as a value beside the
commented one (config_drop_added_defaults). They are listed in
config_pending, to be asked about once (config_new_defaults_pending); the
file is left as it is, and the settings keep their old values, until the
player answers. A file that was answered (game.defaults_answered) has none.
The dedicated server keeps its own defaults and is never asked. */
static void config_find_new_defaults(const char *text, toml_datum_t table)
{
#ifndef HALO_SERVER
	toml_datum_t version = toml_seek(table, "config_version");
	toml_datum_t answered = toml_seek(table, "game.defaults_answered");
	size_t old;

	long answered_generation = answered.type == TOML_INT64 ? (long)answered.u.int64 : 0;

	if (answered_generation >= CONFIG_DEFAULTS_GENERATION)
		return;
	/* (a file with no config_version that holds none of the game's settings,
	named or commented out, is no older version's: every version wrote all
	of its settings, as values before config_version and commented out
	since. It is a file made by hand - a test's one line, a note - and like
	a new file it takes this version's defaults and is not asked. Read as an
	old file, it kept every changed default at its old value, a hosted game
	waiting for a second player among them, with no one to answer) */
	if (version.type == TOML_UNKNOWN)
	{
		size_t index;
		int held = 0;

		for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS && !held; index++)
		{
			held = toml_seek(table, config_settings[index].name).type != TOML_UNKNOWN ||
				config_text_has_commented_key(text, config_settings[index].name);
		}
		if (!held)
		{
			platform_log("settings: config.toml holds none of the game's settings: it takes this version's defaults, as a new file does");
			return;
		}
	}
	for (old = 0; old < NUMBER_OF_CONFIG_OLD_DEFAULTS; old++)
	{
		long index = config_old_defaults[old].change ? config_setting_index(config_old_defaults[old].name) : -1;
		int generation = config_old_defaults[old].generation ? config_old_defaults[old].generation : 1;
		const struct config_setting *setting;
		toml_datum_t datum;

		/* (asked about already, in an earlier generation's question) */
		if (index < 0 || generation <= answered_generation)
			continue;
		setting = &config_settings[index];
		if (!(setting->platforms & CONFIG_PLATFORM) || !strcmp(config_old_defaults[old].default_value, setting->default_value))
			continue;
		datum = toml_seek(table, setting->name);
		if (datum.type != TOML_UNKNOWN)
		{
			if (version.type == TOML_INT64 && version.u.int64 >= 2 &&
				config_datum_is(datum, setting->type, config_old_defaults[old].default_value) &&
				config_text_has_commented_key(text, setting->name))
			{
				config_pending[index] = 2;
			}
		}
		/* (audio.hrtf, which audio.spatial reads from an older file alone: a file
		with audio.spatial's line and not its own is a new one, written since,
		never at the old default. One from before either is asked, as
		before) */
		else if ((setting->platforms & _platform_old) && !strcmp(setting->name, "audio.hrtf") &&
			config_commented_value_is(text, setting, config_old_defaults[old].default_value) < 0 &&
			(toml_seek(table, "audio.spatial").type != TOML_UNKNOWN || config_text_has_commented_key(text, "audio.spatial")))
		{
			continue;
		}
		else if (config_commented_value_is(text, setting, config_old_defaults[old].default_value) != 0)
		{
#ifdef HALO_XBOX_CONSOLE
			/* port: the original Xbox has no screen to ask on, so its
			question never came and a file it wrote before a default changed
			kept the old one for good (an Xbox that ran an earlier build kept
			waiting for a second player: warthog-xbox#106). A setting left
			commented out there was never a choice, so it follows the new
			default; one the file names keeps its value */
			continue;
#else
			config_pending[index] = 1;
#endif
		}
		if (config_pending[index])
			config_pending_old[index] = config_old_defaults[old].default_value;
	}
#ifdef HALO_GUIDE
	/* (the pages display.menus_engine draws are the Chupathingy menus' only:
	a file that names the Xbox menus never sees them, so it isn't asked; one
	at the Xbox's old default, asked to move to the Chupathingy menus, is) */
	{
		long engine = config_setting_index("display.menus_engine");
		long menus = config_setting_index("display.menus");
		toml_datum_t named = toml_seek(table, "display.menus");

		if (engine >= 0 && config_pending[engine] && menus >= 0 && !config_pending[menus] &&
			named.type == TOML_STRING && strcmp(named.u.s, "chupathingy"))
		{
			config_pending[engine] = 0;
			config_pending_old[engine] = NULL;
		}
	}
#endif
	/* (smooth motion: a frame rate beside display.interpolation false, both
	in the file, config_frame_rate_pending) */
	if (answered_generation < CONFIG_FRAME_RATE_GENERATION && config_setting_kind("display.max_fps") >= 0)
	{
		toml_datum_t max_fps = toml_seek(table, "display.max_fps");
		toml_datum_t interpolation = toml_seek(table, "display.interpolation");

		config_frame_rate_pending = max_fps.type == TOML_INT64 && max_fps.u.int64 != 30 &&
			interpolation.type == TOML_BOOLEAN && !interpolation.u.boolean;
	}
#ifdef CONFIG_GLOW_SHAFTS_DRAWN
	/* (the sun's light shafts, display.glow "shafts", config_glow_shafts_pending) */
	if (answered_generation < CONFIG_GLOW_SHAFTS_GENERATION && config_setting_kind("display.glow") >= 0)
	{
		toml_datum_t glow = toml_seek(table, "display.glow");

		config_glow_shafts_pending = glow.type == TOML_STRING && !SDL_strncasecmp(glow.u.s, "shafts", 7);
	}
#endif
#else
	(void)text;
	(void)table;
#endif
}

/* whether the line is blank */
static int config_line_blank(const char *line, const char *end)
{
	while (line < end && (*line == ' ' || *line == '\t' || *line == '\r'))
		line++;
	return line == end;
}

/* whether the line is a comment */
static int config_line_comment(const char *line, const char *end)
{
	while (line < end && (*line == ' ' || *line == '\t'))
		line++;
	return line < end && *line == '#';
}

/* a file that holds, for a setting whose old default is followed, that
default as a value: the setting's lines are taken out of it (the value, and
a copy commented out at that default with its help text of that day, each
with the comment above it and one blank line), and config_add_missing then
writes it again as this version has it, commented out at the current
default, so that it follows. Returns the new text, or NULL if there was
nothing to change */
static char *config_follow_old_defaults(const char *text, toml_datum_t table)
{
	char *result = NULL;
	size_t old;

	for (old = 0; old < NUMBER_OF_CONFIG_OLD_DEFAULTS; old++)
	{
		const char *source = result ? result : text;
		const struct config_setting *setting;
		struct config_text out = { NULL, 0, 0 };
		toml_datum_t datum;
		const char *dot, *line;
		const char **starts;
		size_t count = 0, capacity = 0, line_index, found = 0;
		unsigned char *drop;
		char section[64], current[64] = "";
		long index = config_old_defaults[old].follow ? config_setting_index(config_old_defaults[old].name) : -1;

		if (index < 0)
			continue;
		setting = &config_settings[index];
		datum = toml_seek(table, setting->name);
		if (!config_datum_is(datum, setting->type, config_old_defaults[old].default_value) ||
			config_datum_is(datum, setting->type, setting->default_value))
			continue;
		dot = strchr(setting->name, '.');
		snprintf(section, sizeof(section), "%.*s", (int)(dot - setting->name), setting->name);
		for (line = source; *line; line += strcspn(line, "\n") + (line[strcspn(line, "\n")] ? 1 : 0))
			capacity++;
		starts = malloc((capacity + 1) * sizeof(*starts));
		drop = calloc(capacity + 1, 1);
		if (!starts || !drop)
		{
			free(starts);
			free(drop);
			continue;
		}
		for (line = source; *line; line += strcspn(line, "\n") + (line[strcspn(line, "\n")] ? 1 : 0))
			starts[count++] = line;
		starts[count] = line;
		for (line_index = 0; line_index < count; line_index++)
		{
			const char *start = starts[line_index];
			const char *end = start + strcspn(start, "\n");

			if (config_line_section(start, end, current, sizeof(current)))
				continue;
			if (!strcmp(current, section) &&
				(config_line_key(start, end, dot + 1) || config_line_commented_key(start, end, dot + 1)))
			{
				size_t back = line_index;

				drop[line_index] = 1;
				found++;
				while (back > 0 && config_line_comment(starts[back - 1], starts[back - 1] + strcspn(starts[back - 1], "\n")))
					drop[--back] = 1;
				if (back > 0 && config_line_blank(starts[back - 1], starts[back - 1] + strcspn(starts[back - 1], "\n")))
					drop[back - 1] = 1;
			}
		}
		if (found)
		{
			for (line_index = 0; line_index < count; line_index++)
			{
				if (!drop[line_index])
				{
					char *copy = config_copy(starts[line_index], (size_t)(starts[line_index + 1] - starts[line_index]));

					if (copy)
						config_append(&out, copy);
					free(copy);
				}
			}
			if (out.buffer)
			{
				free(result);
				result = out.buffer;
				platform_log("settings: %s = %s was an older version's default; it follows this version's (%s) now",
					setting->name, config_old_defaults[old].default_value, setting->default_value);
			}
		}
		free(starts);
		free(drop);
	}
	return result;
}

/* text with the setting's line (line_text, "key = value\n") in its section:
in place of its value, or of its line commented out at the default when it
has no value (the help text above it kept), or else at the end of its
section, or in a new section at the end. Returns the new text, or NULL */
static char *config_text_with_line(const char *text, const char *name, const char *line_text)
{
	const char *dot = strchr(name, '.');
	char wanted[80], key[64], current[64] = "";
	struct config_text out = { 0 };
	const char *line;
	int written = 0, in_section = 0, has_value;

	if (!dot)
		return NULL;
	snprintf(wanted, sizeof(wanted), "%.*s", (int)(dot - name), name);
	snprintf(key, sizeof(key), "%s", dot + 1);
	/* (the commented-out line is the one replaced only when there is no
	value) */
	has_value = config_text_has_key(text, name, 0);
	for (line = text; *line;)
	{
		const char *end = line + strcspn(line, "\n");
		const char *next = *end ? end + 1 : end;

		if (config_line_section(line, end, current, sizeof(current)))
		{
			/* (leaving the section without the key: it goes at its end) */
			if (in_section && !written)
			{
				config_append(&out, line_text);
				written = 1;
			}
			in_section = !strcmp(current, wanted);
		}
		else if (in_section && !written &&
			(has_value ? config_line_key(line, end, key) : config_line_commented_key(line, end, key)))
		{
			config_append(&out, line_text);
			written = 1;
			line = next;
			continue;
		}
		{
			char *copy = config_copy(line, (size_t)(next - line));

			if (copy)
			{
				config_append(&out, copy);
				free(copy);
			}
		}
		line = next;
	}
	if (!written)
	{
		if (out.length && out.buffer[out.length - 1] != '\n')
			config_append(&out, "\n");
		if (!in_section)
		{
			/* (appended in pieces: a section name of any length fits) */
			config_append(&out, "\n[");
			config_append(&out, wanted);
			config_append(&out, "]\n");
		}
		config_append(&out, line_text);
	}
	return out.buffer;
}

/* text with a renamed setting's value (as written) in its section, as
config_add_missing adds a setting: after the section's last line that is
not blank, with its help text, the value in place of its commented-out
default. Returns the new text, or NULL when the file has no such section */
static char *config_text_with_setting(const char *text, const struct config_setting *setting, const char *value)
{
	const char *dot = strchr(setting->name, '.');
	const char *line, *insert = NULL;
	char header[72], buffer[320];
	struct config_text block = { NULL, 0, 0 };
	struct config_text updated = { NULL, 0, 0 };
	size_t last;

	snprintf(header, sizeof(header), "[%.*s]", (int)(dot - setting->name), setting->name);
	for (line = text; *line;)
	{
		const char *start = line;
		size_t length = strcspn(line, "\n");

		while (*start == ' ' || *start == '\t')
			start++;
		if (insert && (*start == '[' || !strncmp(start, CONFIG_ADVANCED_MARK, strlen(CONFIG_ADVANCED_MARK))))
			break;
		if (!insert && !strncmp(start, header, strlen(header)))
			insert = line + length;
		else if (insert && start < line + length && *start != '\r')
			insert = line + length;
		line += length;
		if (*line)
			line++;
	}
	if (!insert)
		return NULL;
	if (*insert)
		insert++;
	config_append_setting(&block, setting);
	if (!block.buffer)
		return NULL;
	/* (the commented-out default, its last line, becomes the value) */
	for (last = block.length - 1; last > 0 && block.buffer[last - 1] != '\n'; last--)
		;
	block.buffer[last] = 0;
	block.length = last;
	snprintf(buffer, sizeof(buffer), "%s = %s\n", dot + 1, value);
	config_append(&block, buffer);
	{
		char *before = config_copy(text, (size_t)(insert - text));

		if (before)
			config_append(&updated, before);
		free(before);
	}
	if (insert > text && insert[-1] != '\n')
		config_append(&updated, "\n");
	config_append(&updated, block.buffer);
	config_append(&updated, insert);
	free(block.buffer);
	return updated.buffer;
}

/* the sections an older version wrote whose settings all moved to another
(config_renamed): the Guide's [guide], until v0.9.1, now [delta] */
static const char *const config_retired_sections[] = { "guide" };

/* a file with a retired section left empty (comments and blank lines only,
once config_forward_renamed took its settings out): its header and note
are taken out, with the blank line before them. A section with a line of
any other kind stays. Returns the new text, or NULL if there was nothing to
change */
static char *config_drop_retired_sections(const char *text)
{
	char *result = NULL;
	size_t retired;

	for (retired = 0; retired < sizeof(config_retired_sections) / sizeof(config_retired_sections[0]); retired++)
	{
		const char *source = result ? result : text;
		const char *line, *header = NULL, *after = NULL, *start;
		char current[64];
		int in_section = 0, empty = 1;
		struct config_text out = { NULL, 0, 0 };

		for (line = source; *line && !after;)
		{
			const char *end = line + strcspn(line, "\n");
			const char *next = *end ? end + 1 : end;

			if (config_line_section(line, end, current, sizeof(current)))
			{
				if (in_section)
					after = line;
				else if (!strcmp(current, config_retired_sections[retired]))
				{
					header = line;
					in_section = 1;
				}
			}
			else if (in_section && !config_line_blank(line, end) && !config_line_comment(line, end))
				empty = 0;
			line = next;
		}
		if (!header || !empty)
			continue;
		if (!after)
			after = source + strlen(source);
		/* (the blank line before the header stays, before the next one) */
		start = header;
		{
			char *before = config_copy(source, (size_t)(start - source));

			if (before)
				config_append(&out, before);
			free(before);
		}
		config_append(&out, after);
		if (!out.buffer)
			continue;
		free(result);
		result = out.buffer;
		platform_log("settings: [%s] (an older version's) taken out of config.toml", config_retired_sections[retired]);
	}
	return result;
}

#ifndef HALO_SERVER
/* network.coop_enemies_mode was "per_player" until the Xbox's own count
("none") became the default for new files. A file that an older version
wrote has it commented out at "per_player" (following the default of the
day), or not at all; it is written as a value, "per_player", so that the player's co-op
goes on as it was, without a question. A file from this version has it
commented out at "none" and follows; a file that names a value is left as
it is. A file that has no such line (it is from before the setting, and
hosted co-op at "per_player") gets the value too. Said in the log.
Returns the new text, or NULL if there was nothing to change */
static char *config_keep_coop_enemies(const char *text, toml_datum_t table)
{
	long index = config_setting_index("network.coop_enemies_mode");
	char *result;

	if (index < 0 || toml_seek(table, "network.coop_enemies_mode").type != TOML_UNKNOWN ||
		config_commented_value_is(text, &config_settings[index], "\"per_player\"") == 0)
	{
		return NULL;
	}
	result = config_text_with_line(text, "network.coop_enemies_mode", "coop_enemies_mode = \"per_player\"\n");
	if (result)
	{
		platform_log("settings: network.coop_enemies_mode was an older version's default (\"per_player\"); "
			"it is written as a value so that your co-op keeps its extra enemies (this version's is \"none\")");
	}
	return result;
}

/* input.touch_controls was "on" until v0.9.3 made "auto" (hidden while a
controller is used) the default for new files. A file that an older version
wrote has it commented out at "on" (following the default of the day), or
not at all; it is written as a value, "on", so that the player's controls
stay as they were, without a question. A file from this version has it
commented out at "auto" and follows; a file that names a value is left as it
is. Android only. Said in the log. Returns the new text, or NULL if there
was nothing to change */
static char *config_keep_touch_controls(const char *text, toml_datum_t table)
{
	long index = config_setting_index("input.touch_controls");
	char *result;

	if (index < 0 || !(config_settings[index].platforms & CONFIG_PLATFORM) ||
		toml_seek(table, "input.touch_controls").type != TOML_UNKNOWN ||
		config_commented_value_is(text, &config_settings[index], "\"on\"") == 0)
	{
		return NULL;
	}
	result = config_text_with_line(text, "input.touch_controls", "touch_controls = \"on\"\n");
	if (result)
	{
		platform_log("settings: input.touch_controls was an older version's default (\"on\"); "
			"it is written as a value so that your touch controls stay as they were (this version's is \"auto\")");
	}
	return result;
}
#endif

/* display.crosshair_position "centered" (before) put a split screen
view's crosshair and aim in the view's middle; display.hud_safe_zone does
that now ("pc", and "auto" in split screen: compute_window_bounds). A file
with "centered" gets "retail" in its place, and a display.hud_safe_zone
of "xbox" (written, or the consoles' default) "auto", so that the player's
split screen stays as it was and a game alone as the Xbox's. Said in the
log. Returns the new text, or NULL if there was nothing to change */
static char *config_retire_centered_crosshair(const char *text, toml_datum_t table)
{
	toml_datum_t position = toml_seek(table, "display.crosshair_position");
	toml_datum_t safe_zone = toml_seek(table, "display.hud_safe_zone");
	int xbox_safe_zone;
	char *result;

	if (position.type != TOML_STRING || strcmp(position.u.s, "centered"))
		return NULL;
	xbox_safe_zone = safe_zone.type == TOML_STRING ? !strcmp(safe_zone.u.s, "xbox") :
		!strcmp(DEFAULT_HUD_SAFE_ZONE, "\"xbox\"");
	result = config_text_with_line(text, "display.crosshair_position", "crosshair_position = \"retail\"\n");
	if (result && xbox_safe_zone)
	{
		char *both = config_text_with_line(result, "display.hud_safe_zone", "hud_safe_zone = \"auto\"\n");

		free(result);
		result = both;
	}
	if (result)
	{
		platform_log("settings: display.crosshair_position = \"centered\" is retired; it is \"retail\" now%s "
			"(display.hud_safe_zone puts each split screen view's crosshair in its middle)",
			xbox_safe_zone ? ", and display.hud_safe_zone = \"auto\"" : "");
	}
	return result;
}

/* the retired values (v0.9.3), each written once as the value it was read
as, and said in the log: display.ray_tracing "gi" as "ao" (no bounce was
traced: modern_lighting.c); display.glow "shafts" as "on" where the sun's
light shafts are not drawn (where they are, the player is asked first:
config_glow_shafts_pending); display.menus "gearbox" or "pc" as "xbox" on a
build without the Guide (the Guide's tells the player first:
config_menus_retired_seen). They are still read, as before, from the
environment and from a file edited later. Returns the new text, or NULL if
there was nothing to change */
static char *config_retire_old_values(const char *text, toml_datum_t table)
{
	static const struct
	{
		const char *name;
		const char *old_value;
		const char *value;
		const char *because;
	} retired[] =
	{
		{ "display.ray_tracing", "gi", "ao", "it drew as \"ao\"" },
#ifndef CONFIG_GLOW_SHAFTS_DRAWN
		{ "display.glow", "shafts", "on", "it drew as \"on\" here" },
#endif
#ifndef HALO_GUIDE
		{ "display.menus", "gearbox", "xbox", "the Gearbox menus were retired; the Xbox's were shown" },
		{ "display.menus", "pc", "xbox", "the Gearbox menus were retired; the Xbox's were shown" },
#endif
	};
	char *result = NULL;
	size_t index;

	for (index = 0; index < sizeof(retired) / sizeof(retired[0]); index++)
	{
		toml_datum_t datum = toml_seek(table, retired[index].name);
		char line[96];
		char *changed;

		/* (in any case, as config_check_words reads them) */
		if (config_setting_kind(retired[index].name) < 0 || datum.type != TOML_STRING ||
			SDL_strncasecmp(datum.u.s, retired[index].old_value, strlen(retired[index].old_value) + 1))
		{
			continue;
		}
		snprintf(line, sizeof(line), "%s = \"%s\"\n", strchr(retired[index].name, '.') + 1, retired[index].value);
		changed = config_text_with_line(result ? result : text, retired[index].name, line);
		if (!changed)
			continue;
		free(result);
		result = changed;
		platform_log("settings: %s = \"%s\" is retired; it is \"%s\" now (%s)", retired[index].name, datum.u.s,
			retired[index].value, retired[index].because);
	}
	return result;
}

static int config_old_look(const char *word);
static char *config_old_look_by_hand(char *text, toml_datum_t table, int old_look, int potato);
#ifndef HALO_XBOX_CONSOLE
static void config_old_preset_environment(void);
#endif

/* display.look and tuning.preset (until v0.9.3) are display.preset now.
tuning.preset "potato" is "performance": a file with it and no
display.preset gets that, with its help text, before display.look is
forwarded (config_forward_renamed, which then only takes the look's lines
out: Performance keeps the build's own look). Its other words, "retail" and
"lan-party", leave the look's preset ("lan-party" only capped the lights
and particles and showed a late frame at once). Where the preset's look now
gives a setting another value than the old look and preset gave it (the
Xbox look with "potato" on a computer, the Chupathingy look with "potato"
on the original Xbox, the Xbox 360 and the Wii U, the Steam Link's
Performance mode under the Xbox look), the old value is written as the
player's own (config_old_look_by_hand), so that every setting stays what
it was, and the PRESET row shows CUSTOM. Said in the log. Returns the new
text, or NULL if there was nothing to change */
static char *config_retire_tuning_preset(const char *text, toml_datum_t table)
{
	toml_datum_t preset = toml_seek(table, "tuning.preset");
	toml_datum_t look = toml_seek(table, "display.look");
	long index = config_setting_index("display.preset");
	int potato;
	char *result = NULL, *by_hand;

	if (index < 0 || toml_seek(table, "display.preset").type != TOML_UNKNOWN)
		return NULL;
	potato = preset.type == TOML_STRING && !SDL_strncasecmp(preset.u.s, "potato", 7);
	if (preset.type == TOML_STRING && !SDL_strncasecmp(preset.u.s, "lan-party", 10))
		platform_log("settings: tuning.preset = \"lan-party\" is retired; display.preset follows display.look");
	if (!potato && look.type != TOML_STRING)
		return NULL;
	if (potato)
	{
		result = config_text_with_setting(text, &config_settings[index], "\"performance\"");
		if (!result)
			result = config_text_with_line(text, "display.preset", "preset = \"performance\"\n");
		if (result)
			platform_log("settings: tuning.preset = \"potato\" is retired; it is display.preset = \"performance\" now");
	}
	by_hand = config_old_look_by_hand(result ? result : strdup(text), table,
		config_old_look(look.type == TOML_STRING ? look.u.s : NULL), potato);
	if (!result && by_hand && !strcmp(by_hand, text))
	{
		free(by_hand);
		return NULL;
	}
	return by_hand;
}

/* a file that holds a setting under its older name (config_renamed): that
name's lines are taken out of it (its value, and its line commented out at
the default with its help text of that day, each with the comment above it
and one blank line), and a value the player chose there goes in under the
new name where the old one was, with the new setting's help text, as
config_write writes a choice; a value already given under the new name is
the one kept (unless the old one combines with it). A new name in another
section, or one that has a value, takes the value on its own line, as
config_write has it. A value at the old setting's default, and a setting
not chosen (only commented out), are only taken out: config_add_missing
writes the new one at its default. Returns the new text, or NULL if there
was nothing to change */
static char *config_forward_renamed(const char *text, toml_datum_t table)
{
	char *result = NULL;
	size_t renamed;

	for (renamed = 0; renamed < NUMBER_OF_CONFIG_RENAMED; renamed++)
	{
		const char *source = result ? result : text;
		const char *old_name = config_renamed[renamed].old_name;
		const char *old_dot = strchr(old_name, '.');
		long index = config_renamed[renamed].name ? config_setting_index(config_renamed[renamed].name) : -1;
		const struct config_setting *setting = NULL;
		struct config_text out = { NULL, 0, 0 };
		struct config_text block = { NULL, 0, 0 };
		const char *line;
		const char **starts;
		unsigned char *drop;
		size_t count = 0, capacity = 0, line_index, value_line = (size_t)-1, found = 0;
		char section[64], current[64] = "", value[256] = "";
		int forward, given, in_place;
		toml_datum_t old_datum = toml_seek(table, old_name);

		if ((config_renamed[renamed].name && index < 0) || !old_dot)
			continue;
		given = forward = in_place = 0;
		if (index >= 0)
		{
			setting = &config_settings[index];
			given = toml_seek(table, setting->name).type != TOML_UNKNOWN;
			forward = old_datum.type != TOML_UNKNOWN && (!given || config_renamed[renamed].combine) &&
				(!config_renamed[renamed].old_default ||
				!config_datum_is(old_datum, setting->type, config_renamed[renamed].old_default));
			/* (the new name's lines where the old one's were: only in the same
			section, and with no value of its own there) */
			in_place = !given && !strncmp(setting->name, old_name, (size_t)(old_dot - old_name) + 1);
		}
		snprintf(section, sizeof(section), "%.*s", (int)(old_dot - old_name), old_name);
		for (line = source; *line; line += strcspn(line, "\n") + (line[strcspn(line, "\n")] ? 1 : 0))
			capacity++;
		starts = malloc((capacity + 1) * sizeof(*starts));
		drop = calloc(capacity + 1, 1);
		if (!starts || !drop)
		{
			free(starts);
			free(drop);
			continue;
		}
		for (line = source; *line; line += strcspn(line, "\n") + (line[strcspn(line, "\n")] ? 1 : 0))
			starts[count++] = line;
		starts[count] = line;
		for (line_index = 0; line_index < count; line_index++)
		{
			const char *start = starts[line_index];
			const char *end = start + strcspn(start, "\n");
			int is_value;

			if (config_line_section(start, end, current, sizeof(current)))
				continue;
			is_value = config_line_key(start, end, old_dot + 1);
			if (strcmp(current, section) || (!is_value && !config_line_commented_key(start, end, old_dot + 1)))
				continue;
			{
				size_t back = line_index;

				drop[line_index] = 1;
				found++;
				while (back > 0 && config_line_comment(starts[back - 1], starts[back - 1] + strcspn(starts[back - 1], "\n")))
					drop[--back] = 1;
				if (back > 0 && config_line_blank(starts[back - 1], starts[back - 1] + strcspn(starts[back - 1], "\n")))
					drop[back - 1] = 1;
			}
			/* (the value as the player wrote it) */
			if (is_value && value_line == (size_t)-1)
			{
				const char *text_start = (const char *)memchr(start, '=', (size_t)(end - start)) + 1;
				const char *text_end = end;

				while (text_start < text_end && (*text_start == ' ' || *text_start == '\t'))
					text_start++;
				while (text_end > text_start && (text_end[-1] == ' ' || text_end[-1] == '\t' || text_end[-1] == '\r'))
					text_end--;
				if ((size_t)(text_end - text_start) < sizeof(value))
				{
					memcpy(value, text_start, (size_t)(text_end - text_start));
					value[text_end - text_start] = 0;
					value_line = line_index;
				}
			}
		}
		if (forward && value_line != (size_t)-1 && in_place)
		{
			char buffer[320];
			size_t last;

			/* the new setting's lines, its key taken out of its comment */
			config_append_setting(&block, setting);
			if (block.buffer)
			{
				for (last = block.length - 1; last > 0 && block.buffer[last - 1] != '\n'; last--)
					;
				block.buffer[last] = 0;
				block.length = last;
				snprintf(buffer, sizeof(buffer), "%s = %s\n", strchr(setting->name, '.') + 1, value);
				config_append(&block, buffer);
			}
		}
		if (found)
		{
			for (line_index = 0; line_index < count; line_index++)
			{
				if (line_index == value_line && block.buffer)
					config_append(&out, block.buffer);
				if (!drop[line_index])
				{
					char *copy = config_copy(starts[line_index], (size_t)(starts[line_index + 1] - starts[line_index]));

					if (copy)
						config_append(&out, copy);
					free(copy);
				}
			}
			if (out.buffer && forward && value_line != (size_t)-1 && !in_place)
			{
				char line_text[320];
				char *moved;

				snprintf(line_text, sizeof(line_text), "%s = %s\n", strchr(setting->name, '.') + 1, value);
				/* (a section without the setting's line: its whole block) */
				moved = config_text_has_key(out.buffer, setting->name, 1) ? NULL :
					config_text_with_setting(out.buffer, setting, value);
				if (!moved)
					moved = config_text_with_line(out.buffer, setting->name, line_text);
				if (moved)
				{
					free(out.buffer);
					out.buffer = moved;
				}
			}
			if (out.buffer)
			{
				free(result);
				result = out.buffer;
				if (forward && value_line != (size_t)-1)
					platform_log("settings: %s = %s goes on as %s", old_name, value, setting->name);
				else
					platform_log("settings: %s (an older version's) taken out of config.toml", old_name);
			}
		}
		free(block.buffer);
		free(starts);
		free(drop);
	}
	{
		char *dropped = config_drop_retired_sections(result ? result : text);

		if (dropped)
		{
			free(result);
			result = dropped;
		}
	}
	return result;
}

/* ---------- words */

/* the settings that take one of a few words: one in any case is taken (as
written here), and another is said once in the log */
static const struct
{
	const char *name;
	/* NULL ended; "" where empty is one */
	const char *words[12];
	/* what the game does with another, for the log (NULL: what reads the
	setting says it) */
	const char *otherwise;
} config_words[] =
{
	{ "display.theme", { "blue", "red", "green", "orange", "live", NULL }, "\"blue\"" },
	{ "delta.guide_background", { "auto", "plain", "cellwall", NULL }, "\"auto\"" },
	{ "display.mode", { "", "fullscreen", "borderless", "windowed", NULL }, "display.fullscreen's" },
	{ "delta.confirm_button", { "bottom", "right", NULL }, "\"bottom\"" },
	{ "display.resolution_scaling", { "native", "original", NULL }, "\"native\"" },
	{ "display.vrr", { "off", "on", "auto", NULL }, "\"off\"" },
	{ "display.anti_aliasing", { "off", "fxaa", "smaa", "ssaa2x", "msaa2x", "msaa4x", "msaa8x", NULL }, NULL },
	{ "display.hdr_tone_mapping", { "neutral", "aces", "reinhard", NULL }, "\"neutral\"" },
	{ "display.ray_tracing", { "off", "shadows", "ao", "gi", NULL }, "\"off\"" },
	{ "display.ray_tracing_quality", { "auto", "low", "medium", "high", NULL }, "\"auto\"" },
	{ "display.glow", { "off", "on", "shafts", NULL }, "\"off\"" },
	/* ("gearbox" and the older "pc", Gearbox's retired menus, are read as
	"xbox", and the player told once: config_menus_retired_pending) */
	{ "display.menus", { "xbox", "gearbox", "pc", "chupathingy", NULL }, NULL },
	{ "display.menus_engine", { "widgets", "overlay", NULL }, DEFAULT_MENUS_ENGINE },
	{ "display.title_font", { "classic", "cyborg", "halo", NULL }, "\"classic\"" },
	{ "display.console_style", { "dropdown", "classic", NULL }, "\"dropdown\"" },
	{ "input.button_style", { "auto", "duke", "xbox", "playstation", "switch", NULL }, "\"auto\"" },
	{ "input.button_look", { "gem", "flat", "dark_gems", NULL }, "\"gem\"" },
#ifdef HALO_ANDROID
	{ "display.second_screen", { "off", "tracker", "scoreboard", "map", "chat", NULL }, "\"off\"" },
#endif
	{ "input.hud_buttons", { "classic", "hd", NULL }, "\"classic\"" },
	{ "display.player_names", { "all", "allies", "allys", "enemies", "none", NULL }, "\"none\"" },
	{ "display.scoreboard_team_layout", { "teams", "score", NULL }, "\"teams\"" },
	{ "display.scoreboard_platforms", { "auto", "on", "off", NULL }, "\"auto\"" },
	{ "display.follow_camera", { "long_waits", "always", "off", NULL }, "\"off\"" },
	{ "display.death_camera", { "xbox", "body", NULL }, "\"xbox\"" },
	{ "display.auto_scoreboard", { "off", "dead", "always", NULL }, "\"off\"" },
	{ "shadowrun.hud", { "2004", "2005", "map", "best", NULL }, "\"2005\"" },
	{ "shadowrun.wheel", { "2004", "2005", "2005-0", "2005-1", "2005-2", "2005-3", "2005-4", "2005-5", "map", "best",
		NULL }, "\"2004\"" },
	{ "shadowrun.buy_menu", { "2004", "2005", "map", "best", NULL }, "\"2005\"" },
	{ "shadowrun.version", { "complete", "2004", "2005", "r6", NULL }, "\"complete\"" },
#ifdef HALO_HALO2
	{ "halo2.gameplay", { "xbox", "disc", NULL }, "\"xbox\"" },
	{ "halo2.menus", { "xbox", "mcc", NULL }, "\"xbox\"" },
	{ "halo3.menus", { "xbox360", "mcc", NULL }, "\"xbox360\"" },
	{ "halo3.front_end", { "auto", "chupathingy", "basic", NULL }, "\"auto\"" },
	{ "halo3.menu_background", { "level", "live", "still", "plain", NULL }, "\"level\"" },
#endif
#if defined(HALO_HALO2)
	{ "halo2.materials", { "full", "cheap", NULL }, "\"full\"" },
	{ "halo2.shadows", { "", "full", "cheap", "stencil", "off", "auto", NULL }, "each build's own" },
	{ "halo2.physics", { "", "full", "reduced", "off", NULL }, "\"full\"" },
	{ "halo2.physics_engine", { "classic", "rukus", NULL }, "\"classic\"" },
#endif
	{ "shadowrun.menus", { "2004", "2005", "r6", NULL }, "\"r6\"" },
	{ "shadowrun.campaign", { "artifact", "sp2", NULL }, "\"artifact\"" },
	{ "display.match_timer", { "off", "remaining", "elapsed", NULL }, "\"off\"" },
	{ "display.match_timer_position", { "top", "bottom_right", NULL }, "\"top\"" },
	{ "display.online_games_view", { "all", "public", "chupathingy", "opence", NULL }, "\"public\"" },
	{ "display.opence_empty_servers", { "folded", "shown", NULL }, "\"folded\"" },
	{ "display.texture_decode", { "auto", "gpu", "cpu", NULL }, "\"auto\"" },
	/* ("centered" is retired: config_retire_centered_crosshair) */
	{ "display.crosshair_position", { "retail", "lowered", NULL }, "\"retail\"" },
	/* (two numbers, "24 18", are taken too: the log line for anything else
	is hud_draw.c's hud_safe_zone_margins) */
	{ "display.hud_safe_zone", { "xbox", "pc", "auto", NULL }, NULL },
	/* (the log line for another word is config_preset_read's, which uses the default) */
	{ "display.preset", { "xbox", "chupathingy", "performance", NULL }, NULL },
	/* (the log line for another word is config_lighting_apply's, which uses "enhanced") */
	{ "display.lighting", { "xbox", "enhanced", "max", NULL }, NULL },
#if HALO_MPBOTS
	{ "mpbots.skill", { "easy", "normal", "heroic", "legendary", NULL }, "\"normal\"" },
	{ "mpbots.teams", { "even", "against", NULL }, "\"even\"" },
	{ "mpbots.routes", { "direct", "lanes", "mixed", NULL }, "\"direct\"" },
#endif
	{ "tuning.present_mode", { "vblank", "adaptive", NULL }, NULL },
#ifdef HALO_STEAM_DECK
	{ "tuning.frame_wait", { "sleep", "precise", NULL }, "\"sleep\"" },
#endif
	{ "tuning.effects", { "full", "reduced", "minimal", NULL }, NULL },
	{ "audio.spatial", { "headphones", "reverb", "auto", "off", "hrtf", NULL }, DEFAULT_AUDIO_SPATIAL },
	{ "audio.resampling", { "xbox", "sinc", "linear", NULL }, "\"xbox\"" },
	{ "audio.loudness", { "xbox", "louder", NULL }, "\"xbox\"" },
	{ "input.touch_controls", { "on", "auto", "off", NULL }, "\"auto\"" },
#ifdef HALO_VITA_CONSOLE
	{ "input.rear_touch_guard", { "off", "light", "normal", "strong", NULL }, "\"normal\"" },
	{ "input.paired_controllers", { "first", "own", NULL }, "\"first\"" },
	{ "input.gyro_aim", { "true", "zoom", "hold", "false", NULL }, "\"false\"" },
	{ "input.gyro_button", { "cross", "circle", "square", "triangle", "l", "r", "up", "down", "left", "right", "select",
		NULL }, "\"l\"" },
	{ "input.gyro_horizontal_axis", { "yaw", "roll", NULL }, "\"yaw\"" },
	{ "input.stick_centre", { "halo2_3", "auto", "off", NULL }, "\"halo2_3\"" },
	{ "input.paired_layout", { "original", "vita", NULL }, "\"original\"" },
	{ "vita_buttons_halo2.preset", { "vita", "rear_touch", "jumper", NULL }, "\"vita\"" },
	{ "vita_buttons_halo3.preset", { "vita", "rear_touch", "jumper", NULL }, "\"vita\"" },
#endif
	{ "game.console_log", { "important", "all", "none", NULL }, "\"important\"" },
	{ "game.move_old_map_folders", { "ask", "yes", "no", NULL }, "\"ask\"" },
	{ "network.protocol", { "auto", "opence", "delta", NULL }, NULL },
	{ "network.service", { "delta", "ogh_live", NULL }, "\"delta\"" },
	{ "network.map_downloads", { "ask", "always", "never", NULL }, "\"ask\"" },
	{ "network.workshop_downloads", { "ask", "always", "never", NULL }, "\"ask\"" },
#ifdef HALO_HOST_MAP_DOWNLOADS
	{ "network.map_downloads_from_host", { "off", "ask", "always", NULL }, "\"ask\"" },
#endif
	{ "network.playlist_downloads", { "ask", "always", "never", NULL }, "\"ask\"" },
	{ "network.join_from_clipboard", { "ask", "always", "never", NULL }, "\"never\"" },
	{ "network.team_change", { "off", "balanced", "allow", NULL }, "\"off\"" },
#ifndef HALO_CONSOLE_NO_DISCORD
	{ "discord.presence", { "full", "minimal", "off", NULL }, "\"full\"" },
#endif
	{ "network.platform_limits", { "on", "off", NULL }, "\"on\"" },
	{ "console.delta", { "auto", "on", "off", NULL }, "\"auto\"" },
	{ "network.coop_friendly_fire", { "off", "on", "shields_only", "explosives_only", NULL }, NULL },
	{ "network.coop_enemies_mode", { "none", "per_player", "multiplier", NULL }, "\"none\"" },
	{ "crash_reports.upload", { "ask", "yes", "no", NULL }, "\"ask\"" },
	{ "launcher.show_at_start", { "when_needed", "always", NULL }, "\"when_needed\"" },
	{ "launcher.mode_choice", { "ask", "default", NULL }, "\"ask\"" },
	{ "launcher.game_list", { "list", "shelf", NULL }, "\"list\"" },
#ifndef HALO_CONSOLE_NO_UPDATER
	{ "update.channel", { "release", "testing", "nightly", NULL }, "\"release\"" },
#endif
#ifdef HALO_CONSOLE_PORT_UPDATER
	{ "update.channel", { "stable", "beta", "nightly", NULL }, VITA_UPDATE_CHANNEL_DEFAULT },
#endif
};

#define NUMBER_OF_CONFIG_WORDS (sizeof(config_words) / sizeof(config_words[0]))

/* an older version's value of a word setting, read as the word that took
its place (a setting that was true or false: the file's true and false are
taken as these words' "true" and "false": config_set_from_file) */
static const struct
{
	const char *name;
	const char *old_word;
	const char *word;
} config_old_words[] =
{
	{ "network.join_from_clipboard", "true", "always" },
	{ "network.join_from_clipboard", "false", "never" },
	/* (on or off until v0.9.1; on was the time left) */
	{ "display.match_timer", "true", "remaining" },
	{ "display.match_timer", "false", "off" },
	{ "display.match_timer", "1", "remaining" },
	{ "display.match_timer", "0", "off" },
};

#define NUMBER_OF_CONFIG_OLD_WORDS (sizeof(config_old_words) / sizeof(config_old_words[0]))

/* whether the setting once was true or false, which the file may still say */
static int config_was_boolean(const char *name)
{
	size_t index;

	for (index = 0; index < NUMBER_OF_CONFIG_OLD_WORDS; index++)
	{
		if (!strcmp(config_old_words[index].name, name))
			return 1;
	}
	return 0;
}

/* the word settings' values as their readers compare them (lowercase:
"Borderless" is "borderless"), and the log told of one that is none of
its words */
static void config_check_words(void)
{
	size_t word_index;

	for (word_index = 0; word_index < NUMBER_OF_CONFIG_WORDS; word_index++)
	{
		long index = config_setting_index(config_words[word_index].name);
		const char *const *words = config_words[word_index].words;
		struct config_value *value;
		char list[160] = "";
		size_t word;

		if (index < 0 || !(config_settings[index].platforms & CONFIG_PLATFORM))
			continue;
		value = &config_values[index];
		for (word = 0; word < NUMBER_OF_CONFIG_OLD_WORDS; word++)
		{
			if (!strcmp(config_old_words[word].name, config_words[word_index].name) &&
				!SDL_strncasecmp(value->string, config_old_words[word].old_word, strlen(config_old_words[word].old_word) + 1))
			{
				free(value->string);
				value->string = strdup(config_old_words[word].word);
				break;
			}
		}
		for (word = 0; words[word] && SDL_strncasecmp(value->string, words[word], strlen(words[word]) + 1); word++)
		{
		}
		if (words[word])
		{
			if (strcmp(value->string, words[word]))
			{
				free(value->string);
				value->string = strdup(words[word]);
			}
			continue;
		}
		if (!config_words[word_index].otherwise)
			continue;
		/* ("a", "b" or "c", and "or empty" for "") */
		for (word = 0; words[word]; word++)
		{
			size_t length = strlen(list);

			if (!words[word][0])
				continue;
			snprintf(list + length, sizeof(list) - length, "%s\"%s\"",
				!length ? "" : !words[word + 1] && words[0][0] ? " or " : ", ", words[word]);
		}
		if (!words[0][0])
			snprintf(list + strlen(list), sizeof(list) - strlen(list), " or empty");
		platform_log("settings: %s = \"%s\" is not %s; using %s", config_words[word_index].name, value->string, list,
			config_words[word_index].otherwise);
	}
}

/* ---------- display.preset and [tuning]

display.preset is one preset for how the game looks and what it costs to
draw: "xbox", the original game's look (config_look_knobs' Xbox column);
"chupathingy", the best this port draws (every setting at its own
default); "performance", the heaviest drawing turned down (the knobs' own
column below, on top of the build's own look, DEFAULT_LOOK). Until v0.9.3
these were two settings, display.look and tuning.preset ("retail",
"lan-party", "potato"): config_retire_tuning_preset and config_renamed read
an older file's into this one.

The preset fills in, for each knob below that config.toml and the
environment leave unset, the preset's value; a knob the player set keeps
theirs (the menus then show CUSTOM: config_preset_shown). The knobs are the settings themselves: display.particle_limit and
the others stay where they were, the one place each value lives, and a
preset only changes what "unset" means. Every knob changes only what is
drawn, never the simulation, so a game plays the same whatever they say
(display.particle_limit is held at the Xbox's 1024 or more in a network
game: particles.c; the light limits at the consoles' 8 and 2:
object_lights.c; and the drawing's knobs never hide players, vehicles,
projectiles, pickups or cover there: render.c's render_tuning). A value out of a
knob's range is held in it, and a word that is none of a knob's is its
default, each said in the log.

The log has every knob's value and where it came from at the start
("tuning: at=boot", with a line of those that differ from the defaults),
at each map's start ("tuning: at=map", config_tuning_log) and at each change
("tuning: change"); the crash reports and Send my logs carry the same line
(crash_report.c, log_send.c).

Not knobs yet, needing engine work sized by testers' console.perf_log lines
first: the explosions' particles, the decals' draw distance and the tire
tracks. */

enum
{
	_preset_xbox,
	_preset_chupathingy,
	_preset_performance,
	NUMBER_OF_PRESETS
};

static const char *const config_presets[NUMBER_OF_PRESETS] = { "xbox", "chupathingy", "performance" };

/* the looks (config_look_knobs' columns) */
enum
{
	_look_chupathingy,
	_look_xbox,
	NUMBER_OF_LOOKS
};

static const char *const config_looks[NUMBER_OF_LOOKS] = { "chupathingy", "xbox" };

/* the preset now (config_preset_read), -1 before the file is read and on
a build without display.preset */
static int config_preset_now = -1;

/* the build's default preset (DEFAULT_PRESET) */
static int config_preset_default(void)
{
	return DEFAULT_PRESET_INDEX;
}

/* a preset's look: Performance keeps the build's own */
static int config_preset_look(int preset)
{
	return preset == _preset_xbox ? _look_xbox : preset == _preset_chupathingy ? _look_chupathingy : DEFAULT_LOOK;
}

/* where a knob's value came from, as the summary writes it after the value */
enum
{
	_tuning_default,
	_tuning_preset,
	/* the look's value (the preset's look, config_look_apply), which is
	the knob's default under that look */
	_tuning_look,
	_tuning_hand,
	_tuning_clamped,
	_tuning_invalid,
};

static const char *const config_tuning_sources[] = { "", "(preset)", "(look)", "(hand)", "(clamped)", "(invalid)" };

enum
{
	/* a limit where 0 is none: a preset never raises the build's own
	default (the Xbox 360's 1024 particles stay 1024 in "performance") */
	_tuning_limit = 1,
	/* "auto", or a whole number of megabytes */
	_tuning_megabytes = 2,
	/* one of the words in config_words */
	_tuning_words = 4,
};

#ifdef HALO_PORT_MAXIMUM_RENDERED_LIGHTS
#define TUNING_MAXIMUM_LIGHTS HALO_PORT_MAXIMUM_RENDERED_LIGHTS
#else
#define TUNING_MAXIMUM_LIGHTS 128
#endif
#ifdef HALO_PORT_MAXIMUM_PARTICLES
#define TUNING_MAXIMUM_PARTICLES HALO_PORT_MAXIMUM_PARTICLES
#else
#define TUNING_MAXIMUM_PARTICLES 1024
#endif

/* The knobs, in the summary's order, with Performance's value for each. A
knob that is not this build's setting is left out of everything. */
static const struct
{
	const char *name;
	/* the summary's name for it */
	const char *short_name;
	unsigned flags;
	/* a whole number's range */
	long minimum, maximum;
	/* the value Performance gives it: NULL leaves the default (the Xbox
	and Chupathingy presets set none) */
	const char *performance;
	/* the original Xbox's, whose own limits are already where the PC's
	Performance would put them: there it goes below the Xbox's own drawing
	(fewer particles, every other loose one drawn, the decals and, outside
	network games, the grass and weather left out). A network game holds
	the knobs that could hide a player or show one (particles.c,
	object_lights.c, render.c's render_tuning). It leaves the present mode
	at the Xbox's own vblank: with "adaptive" the Xbox held a frame in
	Present for seconds in online games (warthog-xbox #187) */
	const char *xbox_performance;
} config_tuning_knobs[] =
{
	{ "display.dynamic_light_limit", "lights", _tuning_limit, 0, TUNING_MAXIMUM_LIGHTS, "8", "2" },
	{ "display.specular_light_limit", "specular", _tuning_limit, 0, TUNING_MAXIMUM_LIGHTS, "2", "1" },
	{ "display.particle_limit", "particles", _tuning_limit, 0, TUNING_MAXIMUM_PARTICLES, "1024", "512" },
	{ "display.particle_ticks", "particle_ticks", 0, 0, 0, "true", NULL },
	{ "display.shadow_resolution", "shadows", 0, 0, 0, "128", NULL },
	{ "display.anisotropic_filtering", "aniso", 0, 0, 0, "0", NULL },
	{ "display.full_model_detail", "model_detail", 0, 0, 0, "false", NULL },
	{ "display.anti_aliasing", "aa", 0, 0, 0, "off", NULL },
	{ "display.per_pixel_lighting", "per_pixel", 0, 0, 0, "false", NULL },
	{ "display.light_effects", "light_effects", 0, 0, 0, "off", NULL },
	{ "display.resolution_scaling", "scaling", 0, 0, 0, "original", NULL },
	{ "tuning.present_mode", "present", _tuning_words, 0, 0, NULL, NULL },
	{ "tuning.particle_thinning", "thinning", 0, 1, 4, NULL, "2" },
	{ "tuning.effects", "effects", _tuning_words, 0, 0, NULL, "minimal" },
	{ "tuning.shadow_pixels", "shadow_pixels", 0, 30, 400, NULL, "120" },
	{ "tuning.object_cull_pixels", "cull_pixels", 0, 0, 16, NULL, "8" },
	{ "tuning.texture_cache", "texture_cache", _tuning_megabytes, 19, 512, NULL, NULL },
};

#define NUMBER_OF_TUNING_KNOBS (sizeof(config_tuning_knobs) / sizeof(config_tuning_knobs[0]))

/* (the size of a knob's value as text, and of the summary) */
#define TUNING_VALUE_SIZE 24
#define TUNING_SUMMARY_SIZE 512

static unsigned char config_tuning_source[NUMBER_OF_TUNING_KNOBS];
/* the values the log last said, for its change lines */
static char config_tuning_said[NUMBER_OF_TUNING_KNOBS][TUNING_VALUE_SIZE];
static int config_tuning_said_preset = -1;
/* config_write (1) and config_reset (-1) of a setting this run: what the
player chose since the file was read (config_given stays the file's and
the environment's, which config_chosen answers) */
static signed char config_touched[NUMBER_OF_CONFIG_SETTINGS];

/* the value a preset gives a knob on this build (NULL: its default) */
static const char *config_tuning_knob_preset(size_t knob, int preset)
{
	if (preset != _preset_performance)
		return NULL;
#ifdef HALO_XBOX_CONSOLE
	return config_tuning_knobs[knob].xbox_performance;
#else
	return config_tuning_knobs[knob].performance;
#endif
}

/* a knob's setting, or -1 for one that is not this build's */
static long config_tuning_setting(size_t knob)
{
	long index = config_setting_index(config_tuning_knobs[knob].name);

	return index >= 0 && (config_settings[index].platforms & CONFIG_PLATFORM) ? index : -1;
}

/* a setting's value as text, as config_text has it (with config_lock held) */
static void config_value_as_text(long index, char *text, size_t size)
{
	const struct config_value *value = &config_values[index];

	switch (config_settings[index].type)
	{
	case _config_boolean:
		snprintf(text, size, "%s", value->boolean ? "true" : "false");
		break;
	case _config_integer:
		snprintf(text, size, "%ld", value->integer);
		break;
	case _config_real:
		snprintf(text, size, "%.15g", value->real);
		break;
	case _config_string:
		snprintf(text, size, "%s", value->string ? value->string : "");
		break;
	}
}

/* a setting's default as text, a string's without its quotes */
static void config_default_as_text(long index, char *text, size_t size)
{
	const char *value = config_settings[index].default_value;
	size_t length = strlen(value);

	if (config_settings[index].type == _config_string && length >= 2 && value[0] == '"')
		snprintf(text, size, "%.*s", (int)(length - 2), value + 1);
	else
		snprintf(text, size, "%s", value);
}

/* a setting set from text, a string only when it differs (the old one is
kept, not freed: config_set_from_text) */
static void config_value_set_text(long index, const char *text)
{
	char now[TUNING_VALUE_SIZE * 2];

	config_value_as_text(index, now, sizeof(now));
	if (!strcmp(now, text))
		return;
	config_set_from_text(&config_values[index], config_settings[index].type, text);
}

/* whether a word is one of a word setting's (any case) */
static int config_tuning_word(const char *name, const char *value)
{
	size_t word_index;
	int word;

	for (word_index = 0; word_index < NUMBER_OF_CONFIG_WORDS; word_index++)
	{
		if (strcmp(config_words[word_index].name, name))
			continue;
		for (word = 0; config_words[word_index].words[word]; word++)
		{
			if (!SDL_strncasecmp(value, config_words[word_index].words[word], strlen(config_words[word_index].words[word]) + 1))
				return 1;
		}
		return 0;
	}
	return 1;
}

/* the summary: "preset=NAME" and each knob's "short=value", the value
followed by where it came from when that is not the default; only those
that differ from the defaults with changed (and no preset then unless it
is not the build's default one); its length */
static size_t config_tuning_text(char *text, size_t size, int changed)
{
	size_t length = 0, knob;

	if (!size)
		return 0;
	text[0] = 0;
	if (config_preset_now >= 0 && (!changed || config_preset_now != config_preset_default()))
		length += (size_t)snprintf(text, size, "preset=%s", config_presets[config_preset_now]);
	for (knob = 0; knob < NUMBER_OF_TUNING_KNOBS && length < size; knob++)
	{
		long index = config_tuning_setting(knob);
		char value[TUNING_VALUE_SIZE];

		if (index < 0 || (changed && config_tuning_source[knob] == _tuning_default))
			continue;
		config_value_as_text(index, value, sizeof(value));
		if (changed)
		{
			char fallback[TUNING_VALUE_SIZE];

			/* (one set by hand to its default differs from nothing) */
			config_default_as_text(index, fallback, sizeof(fallback));
			if (!strcmp(value, fallback))
				continue;
		}
		length += (size_t)snprintf(text + length, size - length, "%s%s=%s%s", length ? " " : "",
			config_tuning_knobs[knob].short_name, value[0] ? value : "\"\"",
			config_tuning_sources[config_tuning_source[knob]]);
	}
	if (length >= size)
		length = size - 1;
	if (changed && !length)
		length = (size_t)snprintf(text, size, "none");
	return length;
}

/* ---------- the looks

A preset's look: "chupathingy", the best this port draws (the settings'
own defaults), and "xbox", the original game's look; Performance keeps the
build's own (DEFAULT_LOOK). The look gives each setting below that
config.toml, the environment and the menus leave unset its value; one the
player set keeps theirs. Where Performance and the look both name a
setting (display.shadow_resolution, display.light_effects), Performance's
value comes first and the look's is the setting's default under it
(config_tuning_apply). Every setting here changes only what is drawn for
this player; none hides or shows anything about play that the other look
doesn't (the scoreboard's panel is only its background).

The log says the look and its settings at the start ("look: at=boot"), at
each map's start ("look: at=map", config_look_log) and at each change
("look: change"). */

/* The settings a look sets, in the log's order: each look's value, NULL
for the setting's own default (the Chupathingy look's, for now, are all
the defaults). A setting that is not this build's is left out, and so is
one that draws nothing on a build that has it: the Light effects on the
consoles (HALO_CONSOLE_NO_LIGHT_EFFECTS), the high-res text and HUD where
the maps' own are drawn (HALO_CONSOLE_NO_HIRES), and the high-res HUD on
the Xbox 360, whose build has only the fonts (warthog-360's
embed_assets --no-hud). Performance mode, on a console that has one
(HALO_CONSOLE_PERFORMANCE_MODE: the Steam Link), is off in the Xbox look,
which draws everything, and keeps the build's own default otherwise. */
static const struct
{
	const char *name;
	/* the log's name for it */
	const char *short_name;
	const char *look[NUMBER_OF_LOOKS];
} config_look_knobs[] =
{
	{ "display.shadow_resolution", "shadows", { NULL, "128" } },
	{ "display.anisotropic_filtering", "aniso", { NULL, "0" } },
	{ "display.full_model_detail", "model_detail", { NULL, "false" } },
	/* (the light effects, the doors and the rest: the lighting's level,
	config_lighting_knobs) */
	{ "display.lighting", "lighting", { NULL, "xbox" } },
	{ "display.scoreboard_background", "scoreboard_panel", { NULL, "false" } },
#if !defined(HALO_CONSOLE_NO_HIRES) && !defined(HALO_XBOX360_CONSOLE)
	{ "display.high_res_hud", "high_res_hud", { NULL, "false" } },
#endif
	{ "display.shield_look", "shield_look", { NULL, "classic" } },
#ifndef HALO_CONSOLE_NO_HIRES
	{ "display.high_res_text", "high_res_text", { NULL, "false" } },
#endif
	{ "display.hud_safe_zone", "safe_zone", { NULL, "xbox" } },
#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	{ "display.performance_mode", "performance_mode", { NULL, "false" } },
#endif
};

#define NUMBER_OF_LOOK_KNOBS (sizeof(config_look_knobs) / sizeof(config_look_knobs[0]))
#define LOOK_SUMMARY_SIZE 384

/* ---------- display.lighting

The lighting's levels: "xbox", the original game's; "enhanced", this
port's default (light from shots and glowing things, and closed doors that
stop light); "max", that with per-pixel lighting and the glow. Like the
look, a level gives each setting below that config.toml, the environment
and the menus leave unset its value (NULL: the setting's default); one the
player set keeps theirs, and the LIGHTING row then shows CUSTOM
(config_lighting_shown). display.preset gives the level (the Xbox look's
is "xbox", config_look_knobs); Performance's own values for the light
effects and per-pixel lighting come first, unless the player chose the
level (config_tuning_apply). A setting a build has not, or that draws
nothing there, is left out: the Light effects on the consoles, and the glow
where neither modern lighting (halo_port_features.h) nor Android's bgfx
draws it. The log says the
level and its settings at the start and at each map ("lighting: at=boot")
and each change ("lighting: change"). */

enum
{
	_lighting_xbox,
	_lighting_enhanced,
	_lighting_max,
	NUMBER_OF_LIGHTING_LEVELS
};

static const char *const config_lighting_levels[NUMBER_OF_LIGHTING_LEVELS] = { "xbox", "enhanced", "max" };

static const struct
{
	const char *name;
	/* the log's name for it */
	const char *short_name;
	const char *level[NUMBER_OF_LIGHTING_LEVELS];
} config_lighting_knobs[] =
{
#ifndef HALO_CONSOLE_NO_LIGHT_EFFECTS
	{ "display.light_effects", "light_effects", { "off", NULL, NULL } },
#endif
	{ "display.doors_block_light", "doors_block_light", { "false", NULL, NULL } },
	{ "display.per_pixel_lighting", "per_pixel", { NULL, NULL, "true" } },
#if defined(HALO_PORT_MODERN_LIGHTING) || defined(HALO_ANDROID) || (defined(__APPLE__) && defined(HALO_BGFX))
	{ "display.glow", "glow", { NULL, NULL, "on" } },
#endif
};

#define NUMBER_OF_LIGHTING_KNOBS (sizeof(config_lighting_knobs) / sizeof(config_lighting_knobs[0]))

/* the level now (config_lighting_apply), -1 on a build without
display.lighting; and whether the player chose it */
static int config_lighting_now = -1;
static int config_lighting_chosen;
static int config_lighting_said_level = -1;
static unsigned char config_lighting_hand[NUMBER_OF_LIGHTING_KNOBS];
static char config_lighting_said[NUMBER_OF_LIGHTING_KNOBS][TUNING_VALUE_SIZE];

/* a lighting knob's setting, or -1 for one that is not this build's */
static long config_lighting_setting(size_t knob)
{
	long index = config_setting_index(config_lighting_knobs[knob].name);

	return index >= 0 && (config_settings[index].platforms & CONFIG_PLATFORM) ? index : -1;
}

/* the lighting knob of a setting (its index), or -1 */
static long config_lighting_knob_of(long index)
{
	size_t knob;

	for (knob = 0; index >= 0 && knob < NUMBER_OF_LIGHTING_KNOBS; knob++)
	{
		if (config_lighting_setting(knob) == index)
			return (long)knob;
	}
	return -1;
}

static int config_look_now = -1;
static int config_look_said_look = -1;
/* whether the player set it (1), else 0 */
static unsigned char config_look_hand[NUMBER_OF_LOOK_KNOBS];
static char config_look_said[NUMBER_OF_LOOK_KNOBS][TUNING_VALUE_SIZE];

/* a look knob's setting, or -1 for one that is not this build's */
static long config_look_setting(size_t knob)
{
	long index = config_setting_index(config_look_knobs[knob].name);

	return index >= 0 && (config_settings[index].platforms & CONFIG_PLATFORM) ? index : -1;
}

/* the look's value for a setting (its index), NULL where the look leaves
its default (or it is no look knob) */
static const char *config_look_knob_value(long index)
{
	size_t knob;

	long lighting;

	if (config_look_now < 0)
		return NULL;
	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
	{
		if (config_look_setting(knob) == index)
			return config_look_knobs[knob].look[config_look_now];
	}
	/* (the lighting's level is the look's for its settings) */
	lighting = config_lighting_knob_of(index);
	if (lighting >= 0 && config_lighting_now >= 0)
		return config_lighting_knobs[lighting].level[config_lighting_now];
	return NULL;
}

static void config_shadowrun_apply(void);

/* display.preset read, with config_lock held: another word than a
preset's is the build's default, said once (the file keeps it). Returns
the preset, -1 on a build without display.preset */
static int config_preset_read(void)
{
	long preset_setting = config_setting_index("display.preset");
	int preset;

	if (preset_setting < 0 || !(config_settings[preset_setting].platforms & CONFIG_PLATFORM))
		return -1;
	for (preset = 0; preset < NUMBER_OF_PRESETS; preset++)
	{
		if (!SDL_strncasecmp(config_values[preset_setting].string, config_presets[preset],
			strlen(config_presets[preset]) + 1))
		{
			break;
		}
	}
	if (preset == NUMBER_OF_PRESETS)
	{
		preset = config_preset_default();
		config_say("preset: display.preset = \"%s\" is not \"xbox\", \"chupathingy\" or \"performance\"; "
			"using \"%s\"", config_values[preset_setting].string, config_presets[preset]);
	}
	config_value_set_text(preset_setting, config_presets[preset]);
	return preset;
}

/* The preset's look and its settings worked out again, with config_lock
held, before config_tuning_apply: at the start (changed -1) and after a
setting changed (its index). A setting the player did not set takes the
look's value, else its default. */
static void config_look_apply(long changed)
{
	int look;
	size_t knob;

	(void)changed;
#ifdef HALO_SERVER
	/* (the dedicated server draws nothing) */
	return;
#endif
	config_preset_now = config_preset_read();
	if (config_preset_now < 0)
		return;
	look = config_preset_look(config_preset_now);
	config_look_now = look;
	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
	{
		long index = config_look_setting(knob);
		int given;

		if (index < 0)
			continue;
		given = config_touched[index] > 0 || (!config_touched[index] && config_given[index]);
		config_look_hand[knob] = (unsigned char)(given != 0);
		/* (until the player answers about the new defaults, an older
		default stays: config_find_new_defaults) */
		if (given || config_pending[index])
			continue;
		{
			const char *value = config_look_knobs[knob].look[look];
			char fallback[TUNING_VALUE_SIZE * 2];

			config_default_as_text(index, fallback, sizeof(fallback));
			config_value_set_text(index, value ? value : fallback);
		}
	}
	config_shadowrun_apply();
}

/* Shadowrun mode (game.pack_menus = "s", port/linux/game/shadowrun_mode.c)
plays the prototype as its Xbox executable draws it: its own menus, fonts
and HUD, none of this port's presentation. For the session only (nothing
is written to config.toml), whatever the player set: the Xbox look, and
off every layer that restyles or adds to what it draws. */
static const struct
{
	const char *name;
	const char *value;
} config_shadowrun_settings[] =
{
	{ "display.shadow_resolution", "128" },
	{ "display.light_effects", "off" },
	{ "display.doors_block_light", "false" },
	{ "display.scoreboard_background", "false" },
	{ "display.high_res_hud", "false" },
	{ "display.shield_look", "classic" },
	{ "display.high_res_text", "false" },
	{ "display.high_res_text_fields", "false" },
	{ "display.hud_safe_zone", "xbox" },
	{ "display.menus", "xbox" },
	{ "display.menus_engine", "widgets" },
	{ "display.title_font", "classic" },
	{ "display.developer_flames", "false" },
	{ "display.version_watermark", "false" },
	{ "display.duct_tape_logo", "false" },
	{ "display.glow", "off" },
	{ "display.per_pixel_lighting", "false" },
	{ "display.medals", "false" },
	{ "display.match_timer", "off" },
	{ "display.lobby", "false" },
	{ "display.join_screen", "false" },
	{ "display.pause_controls", "false" },
	{ "display.pause_change_teams", "false" },
	{ "display.scoreboard_icons", "false" },
	{ "display.verified_mark", "false" },
	{ "display.server_messages", "false" },
	{ "display.reticle_scales_with_fov", "false" },
};

static int config_shadowrun_mode(void)
{
	long pack = config_setting_index("game.pack_menus");

	return pack >= 0 && config_values[pack].string && !SDL_strncasecmp(config_values[pack].string, "s", 2);
}

static void config_shadowrun_apply(void)
{
	static int said;
	size_t setting;

	if (!config_shadowrun_mode())
		return;
	config_look_now = _look_xbox;
	for (setting = 0; setting < sizeof(config_shadowrun_settings) / sizeof(config_shadowrun_settings[0]); setting++)
	{
		long index = config_setting_index(config_shadowrun_settings[setting].name);

		if (index >= 0 && (config_settings[index].platforms & CONFIG_PLATFORM))
			config_value_set_text(index, config_shadowrun_settings[setting].value);
	}
	if (!said)
	{
		said = 1;
		platform_log("look: shadowrun mode: the Xbox look and none of this port's presentation, this session only");
	}
}

/* display.lighting's level and its settings worked out again, with
config_lock held, after config_look_apply (which gave the level, unless
the player chose one) and before config_tuning_apply. A setting the player
did not set takes the level's value, else its default; another word than a
level's is "enhanced", said once. */
static void config_lighting_apply(void)
{
	long setting = config_setting_index("display.lighting");
	int level;
	size_t knob;

	config_lighting_now = -1;
#ifdef HALO_SERVER
	return;
#endif
	if (setting < 0 || !(config_settings[setting].platforms & CONFIG_PLATFORM) || config_preset_now < 0)
		return;
	for (level = 0; level < NUMBER_OF_LIGHTING_LEVELS; level++)
	{
		if (!SDL_strncasecmp(config_values[setting].string, config_lighting_levels[level],
			strlen(config_lighting_levels[level]) + 1))
		{
			break;
		}
	}
	if (level == NUMBER_OF_LIGHTING_LEVELS)
	{
		level = _lighting_enhanced;
		config_say("lighting: display.lighting = \"%s\" is not \"xbox\", \"enhanced\" or \"max\"; using \"%s\"",
			config_values[setting].string, config_lighting_levels[level]);
		config_value_set_text(setting, config_lighting_levels[level]);
	}
	config_lighting_now = level;
	config_lighting_chosen = config_touched[setting] > 0 || (!config_touched[setting] && config_given[setting]);
	for (knob = 0; knob < NUMBER_OF_LIGHTING_KNOBS; knob++)
	{
		long index = config_lighting_setting(knob);
		int given;

		if (index < 0)
			continue;
		given = config_touched[index] > 0 || (!config_touched[index] && config_given[index]);
		config_lighting_hand[knob] = (unsigned char)(given != 0);
		if (given || config_pending[index])
			continue;
		{
			const char *value = config_lighting_knobs[knob].level[level];
			char fallback[TUNING_VALUE_SIZE * 2];

			config_default_as_text(index, fallback, sizeof(fallback));
			config_value_set_text(index, value ? value : fallback);
		}
	}
}

/* the lighting's line: "level=NAME" and each knob's "short=value", the
value followed by (hand), (lighting) for the level's own, or (tuning) for
Performance's; its length */
static size_t config_lighting_text(char *text, size_t size)
{
	size_t length, knob;

	if (!size)
		return 0;
	text[0] = 0;
	if (config_lighting_now < 0)
		return 0;
	length = (size_t)snprintf(text, size, "level=%s%s", config_lighting_levels[config_lighting_now],
		config_lighting_chosen ? "(hand)" : "");
	for (knob = 0; knob < NUMBER_OF_LIGHTING_KNOBS && length < size; knob++)
	{
		long index = config_lighting_setting(knob);
		const char *level_value, *source = "";
		char value[TUNING_VALUE_SIZE], fallback[TUNING_VALUE_SIZE];

		if (index < 0)
			continue;
		config_value_as_text(index, value, sizeof(value));
		config_default_as_text(index, fallback, sizeof(fallback));
		level_value = config_lighting_knobs[knob].level[config_lighting_now];
		if (config_lighting_hand[knob])
			source = "(hand)";
		else if (level_value && !strcmp(value, level_value) && strcmp(value, fallback))
			source = "(lighting)";
		else if (strcmp(value, level_value ? level_value : fallback))
			source = "(tuning)";
		length += (size_t)snprintf(text + length, size - length, " %s=%s%s", config_lighting_knobs[knob].short_name,
			value[0] ? value : "\"\"", source);
	}
	if (length >= size)
		length = size - 1;
	return length;
}

/* after config_tuning_apply: the log's lines, at the start every knob, then
what changed */
static void config_lighting_say(long changed)
{
	size_t knob;

	if (config_lighting_now < 0)
		return;
	if (changed < 0)
	{
		char summary[LOOK_SUMMARY_SIZE];

		config_lighting_text(summary, sizeof(summary));
		config_say("lighting: at=boot %s", summary);
	}
	else if (config_lighting_said_level != config_lighting_now)
	{
		config_say("lighting: change level=%s->%s", config_lighting_levels[config_lighting_said_level < 0 ?
			_lighting_enhanced : config_lighting_said_level], config_lighting_levels[config_lighting_now]);
	}
	for (knob = 0; knob < NUMBER_OF_LIGHTING_KNOBS; knob++)
	{
		long index = config_lighting_setting(knob);
		char value[TUNING_VALUE_SIZE];

		if (index < 0)
			continue;
		config_value_as_text(index, value, sizeof(value));
		if (changed >= 0 && strcmp(value, config_lighting_said[knob]))
		{
			config_say("lighting: change %s=%s->%s%s", config_lighting_knobs[knob].short_name, config_lighting_said[knob],
				value, config_lighting_hand[knob] ? "(hand)" : "");
		}
		snprintf(config_lighting_said[knob], sizeof(config_lighting_said[knob]), "%s", value);
	}
	config_lighting_said_level = config_lighting_now;
}

/* the look's line: "look=NAME" and each knob's "short=value", the value
followed by where it came from when that is not the default: (look),
(hand), or (tuning) for a [tuning] preset's; its length */
static size_t config_look_text(char *text, size_t size)
{
	size_t length, knob;

	if (!size)
		return 0;
	text[0] = 0;
	if (config_look_now < 0)
		return 0;
	length = (size_t)snprintf(text, size, "look=%s", config_looks[config_look_now]);
	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS && length < size; knob++)
	{
		long index = config_look_setting(knob);
		const char *look_value, *source = "";
		char value[TUNING_VALUE_SIZE], fallback[TUNING_VALUE_SIZE];

		if (index < 0)
			continue;
		config_value_as_text(index, value, sizeof(value));
		config_default_as_text(index, fallback, sizeof(fallback));
		look_value = config_look_knobs[knob].look[config_look_now];
		if (config_look_hand[knob])
			source = "(hand)";
		else if (look_value && !strcmp(value, look_value) && strcmp(value, fallback))
			source = "(look)";
		else if (strcmp(value, fallback))
			source = "(tuning)";
		length += (size_t)snprintf(text + length, size - length, " %s=%s%s", config_look_knobs[knob].short_name,
			value[0] ? value : "\"\"", source);
	}
	if (length >= size)
		length = size - 1;
	return length;
}

/* after config_tuning_apply: the log's lines, at the start every knob, then
what changed */
static void config_look_say(long changed)
{
	size_t knob;

	if (config_look_now < 0)
		return;
	if (changed < 0)
	{
		char summary[LOOK_SUMMARY_SIZE];

		config_look_text(summary, sizeof(summary));
		config_say("look: at=boot %s", summary);
	}
	else if (config_look_said_look != config_look_now)
	{
		config_say("look: change look=%s->%s", config_looks[config_look_said_look < 0 ? DEFAULT_LOOK :
			config_look_said_look], config_looks[config_look_now]);
	}
	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
	{
		long index = config_look_setting(knob);
		char value[TUNING_VALUE_SIZE];

		if (index < 0)
			continue;
		config_value_as_text(index, value, sizeof(value));
		if (changed >= 0 && strcmp(value, config_look_said[knob]))
		{
			const char *look_value = config_look_knobs[knob].look[config_look_now];

			config_say("look: change %s=%s->%s%s", config_look_knobs[knob].short_name, config_look_said[knob], value,
				config_look_hand[knob] ? "(hand)" : look_value && !strcmp(value, look_value) ? "(look)" : "");
		}
		snprintf(config_look_said[knob], sizeof(config_look_said[knob]), "%s", value);
	}
	config_look_said_look = config_look_now;
}

/* The preset's knobs worked out again, with config_lock held, after
config_look_apply (which read the preset): at the start (changed -1), and
after a setting changed (its index). A knob the player did not set takes
the preset's value, else its default; a value out of range or not one of
its words is put right and said once. Then the log says what changed, or
at the start every knob. */
static void config_tuning_apply(long changed)
{
	int preset = config_preset_now, start = changed < 0;
	size_t knob;

#ifdef HALO_SERVER
	/* (the dedicated server draws nothing: it has no knobs to say) */
	return;
#endif
	if (preset < 0)
		return;
	for (knob = 0; knob < NUMBER_OF_TUNING_KNOBS; knob++)
	{
		long index = config_tuning_setting(knob);
		unsigned flags = config_tuning_knobs[knob].flags;
		int given, source = _tuning_hand;
		const char *look_value;
		char value[TUNING_VALUE_SIZE * 2], fallback[TUNING_VALUE_SIZE * 2];

		if (index < 0)
			continue;
		config_default_as_text(index, fallback, sizeof(fallback));
		/* (under a look, its value is the knob's default: config_look_apply) */
		look_value = config_look_knob_value(index);
		if (look_value)
			snprintf(fallback, sizeof(fallback), "%s", look_value);
		given = config_touched[index] > 0 || (!config_touched[index] && config_given[index]);
		if (config_pending[index])
		{
			/* (until the player answers about the new defaults, an older
			default stays: config_find_new_defaults) */
			source = given ? _tuning_hand : _tuning_default;
		}
		else if (!given)
		{
			const char *preset_value = config_tuning_knob_preset(knob, preset);

			if (preset_value && (flags & _tuning_limit))
			{
				long build_default = strtol(fallback, NULL, 10);

				if (build_default > 0 && build_default <= strtol(preset_value, NULL, 10))
					preset_value = NULL;
			}
			if (preset_value && !strcmp(preset_value, fallback))
				preset_value = NULL;
			/* (a lighting level the player chose comes before
			Performance's light: config_lighting_apply) */
			if (preset_value && config_lighting_chosen && config_lighting_knob_of(index) >= 0)
				preset_value = NULL;
			config_value_set_text(index, preset_value ? preset_value : fallback);
			source = preset_value ? _tuning_preset : look_value ? _tuning_look : _tuning_default;
		}
		else if (!start && index != changed && config_tuning_source[knob] >= _tuning_hand)
		{
			/* (a knob the change did not touch keeps what it was) */
			source = config_tuning_source[knob];
		}
		config_value_as_text(index, value, sizeof(value));
		if (config_settings[index].type == _config_integer && config_tuning_knobs[knob].maximum > 0)
		{
			long number = config_values[index].integer;
			long held = number < config_tuning_knobs[knob].minimum ? config_tuning_knobs[knob].minimum :
				number > config_tuning_knobs[knob].maximum ? config_tuning_knobs[knob].maximum : number;

			if (held != number)
			{
				config_say("tuning: %s = %ld is out of %ld to %ld; using %ld", config_tuning_knobs[knob].name, number,
					config_tuning_knobs[knob].minimum, config_tuning_knobs[knob].maximum, held);
				config_values[index].integer = held;
				source = _tuning_clamped;
			}
		}
		else if ((flags & _tuning_words) && !config_tuning_word(config_tuning_knobs[knob].name, value))
		{
			config_say("tuning: %s = \"%s\" is not one of its words; using \"%s\"", config_tuning_knobs[knob].name, value,
				fallback);
			config_value_set_text(index, fallback);
			source = _tuning_invalid;
		}
		else if (flags & _tuning_megabytes)
		{
			char *end;
			long megabytes = strtol(value, &end, 10);

			if (SDL_strncasecmp(value, "auto", 5) && (end == value || *end || megabytes <= 0))
			{
				config_say("tuning: %s = \"%s\" is not \"auto\" or a number of MB; using \"%s\"",
					config_tuning_knobs[knob].name, value, fallback);
				config_value_set_text(index, fallback);
				source = _tuning_invalid;
			}
			else if (!SDL_strncasecmp(value, "auto", 5))
			{
				config_value_set_text(index, "auto");
			}
			else if (megabytes < config_tuning_knobs[knob].minimum || megabytes > config_tuning_knobs[knob].maximum)
			{
				char held[TUNING_VALUE_SIZE];

				snprintf(held, sizeof(held), "%ld", megabytes < config_tuning_knobs[knob].minimum ?
					config_tuning_knobs[knob].minimum : config_tuning_knobs[knob].maximum);
				config_say("tuning: %s = \"%s\" is out of %ld to %ld MB; using \"%s\"", config_tuning_knobs[knob].name,
					value, config_tuning_knobs[knob].minimum, config_tuning_knobs[knob].maximum, held);
				config_value_set_text(index, held);
				source = _tuning_clamped;
			}
		}
		config_tuning_source[knob] = (unsigned char)source;
	}
	{
		char summary[TUNING_SUMMARY_SIZE];

		if (start)
		{
			config_tuning_text(summary, sizeof(summary), 0);
			config_say("tuning: at=boot %s", summary);
			config_tuning_text(summary, sizeof(summary), 1);
			config_say("tuning: differs from the defaults: %s", summary);
		}
		else if (config_tuning_said_preset != preset)
		{
			config_say("tuning: change preset=%s->%s", config_presets[config_tuning_said_preset < 0 ?
				config_preset_default() : config_tuning_said_preset], config_presets[preset]);
		}
		/* Performance setting nothing on this build (every knob it names
		set by hand, or its limits this build's own) says so, rather than
		look like it did something */
		if (preset == _preset_performance && (start || config_tuning_said_preset != preset))
		{
			int preset_set = 0;

			for (knob = 0; knob < NUMBER_OF_TUNING_KNOBS; knob++)
				preset_set |= config_tuning_setting(knob) >= 0 && config_tuning_source[knob] == _tuning_preset;
			if (!preset_set)
			{
				config_say("tuning: preset=%s changes nothing on this %s: its values are this build's own, "
					"set by hand or not its settings (docs/settings.md)", config_presets[preset],
#if defined(HALO_XBOX_CONSOLE) || defined(HALO_CONSOLE_GL_LAYER) || defined(HALO_SWITCH_CONSOLE)
					"console"
#else
					"machine"
#endif
					);
			}
		}
	}
	config_tuning_said_preset = preset;
	for (knob = 0; knob < NUMBER_OF_TUNING_KNOBS; knob++)
	{
		long index = config_tuning_setting(knob);
		char value[TUNING_VALUE_SIZE];

		if (index < 0)
			continue;
		config_value_as_text(index, value, sizeof(value));
		if (!start && strcmp(value, config_tuning_said[knob]))
		{
			config_say("tuning: change %s=%s->%s%s", config_tuning_knobs[knob].short_name, config_tuning_said[knob], value,
				config_tuning_sources[config_tuning_source[knob]]);
		}
		snprintf(config_tuning_said[knob], sizeof(config_tuning_said[knob]), "%s", value);
	}
}

/* display.preset's look, then its [tuning] knobs, worked out again, with
config_lock held (at the start, changed -1; after a change, its setting's
index) */
static void config_presets_apply(long changed)
{
	config_look_apply(changed);
	config_lighting_apply();
	config_tuning_apply(changed);
	config_look_say(changed);
	config_lighting_say(changed);
}

/* the most lines of a file that cannot be read that are skipped to read
the rest */
#define CONFIG_MAXIMUM_SKIPPED_LINES 16

/* the line a parse error is on ("(line 12) ..."), or 0 */
static int config_error_line(const char *message)
{
	const char *at = strstr(message, "(line ");
	int line = 0;

	if (!at || sscanf(at, "(line %d)", &line) != 1)
		return 0;
	return line;
}

/* the line of text that cannot be read, said in the log with what likely
makes it so, and emptied (its number kept for the lines after it): returns
whether it was there */
static int config_skip_line(char *text, int line_number, const char *message)
{
	char *line = text, *end, *value, *value_end;
	const char *reason = strchr(message, ')');
	char key[64] = "";
	char hint[160] = "";
	int number;

	for (number = 1; number < line_number && *line; number++)
		line += strcspn(line, "\n") + (line[strcspn(line, "\n")] ? 1 : 0);
	if (number != line_number || !*line)
		return 0;
	end = line + strcspn(line, "\n");
	reason = reason ? reason + 1 : message;
	while (*reason == ' ')
		reason++;
	/* "key = value": the value as written, to the end of the line or a
	comment */
	value = memchr(line, '=', (size_t)(end - line));
	if (value)
	{
		char *key_start = line, *key_end = value;

		while (key_start < key_end && (*key_start == ' ' || *key_start == '\t'))
			key_start++;
		while (key_end > key_start && (key_end[-1] == ' ' || key_end[-1] == '\t'))
			key_end--;
		snprintf(key, sizeof(key), "%.*s", (int)(key_end - key_start), key_start);
		value++;
		while (value < end && (*value == ' ' || *value == '\t'))
			value++;
		value_end = value + strcspn(value, "#\n");
		if (value_end > end)
			value_end = end;
		while (value_end > value && (value_end[-1] == ' ' || value_end[-1] == '\t' || value_end[-1] == '\r'))
			value_end--;
		if ((value_end - value == 4 && !SDL_strncasecmp(value, "true", 4)) ||
			(value_end - value == 5 && !SDL_strncasecmp(value, "false", 5)))
		{
			snprintf(hint, sizeof(hint), ": true and false are lowercase, %s = %.*s", key, (int)(value_end - value),
				value_end - value == 4 ? "true" : "false");
		}
		else if (value < value_end && isalpha((unsigned char)*value))
		{
			snprintf(hint, sizeof(hint), ": text needs quotes, %s = \"%.*s\"", key, (int)(value_end - value), value);
		}
	}
	platform_log("config.toml line %d cannot be read (%s), so it is skipped%s", line_number, reason, hint);
	memset(line, ' ', (size_t)(end - line));
	return 1;
}

#if !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
/* a config.toml the game never reads, likely edited in its place: said in
the log, with the one it reads (path) */
static void config_report_unread(const char *path)
{
	char other[1100];
#ifdef __APPLE__
	/* beside the application, or in it (the game's is in Application
	Support) */
	const char *base = SDL_GetBasePath();
	const char *bundle = base ? strstr(base, ".app/Contents/") : NULL;

	if (bundle)
	{
		const char *folder_end = bundle;

		while (folder_end > base && folder_end[-1] != '/')
			folder_end--;
		snprintf(other, sizeof(other), "%sconfig.toml", base);
		if (SDL_GetPathInfo(other, NULL))
			platform_log("settings: %s is not read; the game's settings are %s", other, path);
		snprintf(other, sizeof(other), "%.*sconfig.toml", (int)(folder_end - base), base);
		if (SDL_GetPathInfo(other, NULL))
			platform_log("settings: %s is not read; the game's settings are %s", other, path);
	}
#elif !defined(_WIN32)
	/* in the folder the game was started from, when that is not the
	executable's (the game's is beside the executable) */
	char folder[1024];

	if (getcwd(folder, sizeof(folder)))
	{
		snprintf(other, sizeof(other), "%s/config.toml", folder);
		if (strcmp(other, path) && SDL_GetPathInfo(other, NULL))
		{
			SDL_PathInfo mine, theirs;

			/* (the same file by another name is the one read) */
			if (!SDL_GetPathInfo(path, &mine) || !SDL_GetPathInfo(other, &theirs) ||
				mine.size != theirs.size || mine.modify_time != theirs.modify_time)
			{
				platform_log("settings: %s is not read; the game's settings are %s", other, path);
			}
		}
	}
#endif
	/* the file saved with .txt after it, by an editor that adds it (and
	Windows Explorer hides it) */
	snprintf(other, sizeof(other), "%s.txt", path);
	if (SDL_GetPathInfo(other, NULL))
	{
#ifdef _WIN32
		platform_log("settings: %s is not read: Windows saved it as config.toml.txt; rename it to config.toml", other);
#else
		platform_log("settings: %s is not read; rename it to config.toml", other);
#endif
	}
}
#endif

/* the desktops whose config.toml an update may have replaced with the
template v0.9.2a's 64-bit zips held (config_template_repair.h, #2029) */
#if !defined(HALO_ANDROID) && !defined(HALO_SERVER) && !defined(HALO_CONSOLE) && !defined(CONFIG_CONSOLE_FILES) && \
	!defined(HALO_CONSOLE_CONFIG_IN_DATA_ROOT) && (defined(_WIN32) || defined(__linux__) || defined(__APPLE__))
#define CONFIG_TEMPLATE_REPAIR 1
#endif

#ifdef CONFIG_TEMPLATE_REPAIR
/* the player's config.toml back from config.toml.old, once, when the
template is in its place (config_template_should_repair); the template kept
as config.toml.template-0.9.2a. Nothing is touched otherwise, nor when that
name is taken already */
static void config_repair_template(const char *path)
{
	char old[1100], kept[1100];
	size_t size = 0, old_size = 0;
	char *current, *previous;
	int repair;

	if ((size_t)snprintf(old, sizeof(old), "%s.old", path) >= sizeof(old) ||
		(size_t)snprintf(kept, sizeof(kept), "%s" CONFIG_TEMPLATE_REPAIR_SUFFIX, path) >= sizeof(kept) ||
		!SDL_GetPathInfo(old, NULL))
	{
		return;
	}
	/* (a repair cut short between its two renames: the template kept, no
	config.toml, the player's file still config.toml.old) */
	if (SDL_GetPathInfo(kept, NULL))
	{
		if (!SDL_GetPathInfo(path, NULL) && SDL_RenamePath(old, path))
			platform_log("settings: finished putting config.toml back from config.toml.old");
		return;
	}
	current = config_read_file(path, &size);
	previous = current ? config_read_file(old, &old_size) : NULL;
	repair = current && previous && strlen(current) == size && strlen(previous) == old_size &&
		config_template_should_repair(current, previous);
	free(current);
	free(previous);
	if (!repair)
		return;
	if (!SDL_RenamePath(path, kept))
		return;
	if (!SDL_RenamePath(old, path))
	{
		/* (as it was) */
		SDL_RenamePath(kept, path);
		return;
	}
	platform_log("settings: config.toml was the template an update put in its place; "
		"config.toml.old is config.toml again (the template is config.toml" CONFIG_TEMPLATE_REPAIR_SUFFIX ")");
}
#endif

static void config_load(void)
{
	char path[1024];
	size_t size = 0;
	char *text;
	size_t index;

	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		const char *default_value = config_settings[index].default_value;

		if (config_settings[index].type == _config_string)
		{
			/* written as a TOML basic string without escapes */
			size_t length = strlen(default_value);

			config_values[index].string = length >= 2 ? config_copy(default_value + 1, length - 2) : strdup("");
		}
		else
		{
			config_set_from_text(&config_values[index], config_settings[index].type, default_value);
		}
	}

	config_path(path, sizeof(path));
#ifdef CONFIG_TEMPLATE_REPAIR
	config_repair_template(path);
#endif
#if !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
	config_report_unread(path);
#endif
	text = config_read_file(path, &size);
	if (text)
	{
		toml_result_t result = toml_parse(text, (int)size);
		int skipped = 0;

		/* (a line that cannot be read is skipped, in memory, so that the
		rest is) */
		while (!result.ok && skipped < CONFIG_MAXIMUM_SKIPPED_LINES &&
			config_skip_line(text, config_error_line(result.errmsg), result.errmsg))
		{
			toml_free(result);
			result = toml_parse(text, (int)strlen(text));
			skipped++;
		}
		if (result.ok)
		{
			char *updated = config_update_layout(text, result.toptab);
			char *completed;

			if (updated)
			{
				/* (read as it is now, the defaults it gave up taking effect) */
				toml_result_t updated_result = toml_parse(updated, (int)strlen(updated));

				if (updated_result.ok)
				{
					toml_free(result);
					free(text);
					result = updated_result;
					text = updated;
				}
				else
				{
					toml_free(updated_result);
					free(updated);
					updated = NULL;
				}
			}
			{
				/* (a value that was an older version's default, followed) */
				char *followed = config_follow_old_defaults(text, result.toptab);
				toml_result_t followed_result;

				if (followed)
				{
					followed_result = toml_parse(followed, (int)strlen(followed));
					if (followed_result.ok)
					{
						toml_free(result);
						free(text);
						result = followed_result;
						text = followed;
						updated = text;
					}
					else
					{
						toml_free(followed_result);
						free(followed);
					}
				}
			}
			{
				/* (tuning.preset's "potato", the Performance preset now:
				before display.look is forwarded) */
				char *retired = config_retire_tuning_preset(text, result.toptab);
				toml_result_t retired_result;

				if (retired)
				{
					retired_result = toml_parse(retired, (int)strlen(retired));
					if (retired_result.ok)
					{
						toml_free(result);
						free(text);
						result = retired_result;
						text = retired;
						updated = text;
					}
					else
					{
						toml_free(retired_result);
						free(retired);
					}
				}
			}
			{
				/* (a value under a setting's older name, forwarded) */
				char *forwarded = config_forward_renamed(text, result.toptab);
				toml_result_t forwarded_result;

				if (forwarded)
				{
					forwarded_result = toml_parse(forwarded, (int)strlen(forwarded));
					if (forwarded_result.ok)
					{
						toml_free(result);
						free(text);
						result = forwarded_result;
						text = forwarded;
						updated = text;
					}
					else
					{
						toml_free(forwarded_result);
						free(forwarded);
					}
				}
			}
			{
				/* (display.crosshair_position "centered", retired) */
				char *retired = config_retire_centered_crosshair(text, result.toptab);
				toml_result_t retired_result;

				if (retired)
				{
					retired_result = toml_parse(retired, (int)strlen(retired));
					if (retired_result.ok)
					{
						toml_free(result);
						free(text);
						result = retired_result;
						text = retired;
						updated = text;
					}
					else
					{
						toml_free(retired_result);
						free(retired);
					}
				}
			}
			{
				/* (the other retired values: ray tracing's "gi", the glow's
				"shafts", Gearbox's menus. Not in a file with lines skipped,
				which is not written: each is read as it was, and the log
				would say it again at every start) */
				char *retired = skipped ? NULL : config_retire_old_values(text, result.toptab);
				toml_result_t retired_result;

				if (retired)
				{
					retired_result = toml_parse(retired, (int)strlen(retired));
					if (retired_result.ok)
					{
						toml_free(result);
						free(text);
						result = retired_result;
						text = retired;
						updated = text;
					}
					else
					{
						toml_free(retired_result);
						free(retired);
					}
				}
			}
#ifndef HALO_SERVER
			{
				/* (network.coop_enemies_mode's older default, kept as a value) */
				char *kept = config_keep_coop_enemies(text, result.toptab);
				toml_result_t kept_result;

				if (kept)
				{
					kept_result = toml_parse(kept, (int)strlen(kept));
					if (kept_result.ok)
					{
						toml_free(result);
						free(text);
						result = kept_result;
						text = kept;
						updated = text;
					}
					else
					{
						toml_free(kept_result);
						free(kept);
					}
				}
			}
			{
				/* (input.touch_controls' older default, kept as a value) */
				char *kept = config_keep_touch_controls(text, result.toptab);
				toml_result_t kept_result;

				if (kept)
				{
					kept_result = toml_parse(kept, (int)strlen(kept));
					if (kept_result.ok)
					{
						toml_free(result);
						free(text);
						result = kept_result;
						text = kept;
						updated = text;
					}
					else
					{
						toml_free(kept_result);
						free(kept);
					}
				}
			}
#endif
			config_find_new_defaults(text, result.toptab);
			for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
			{
				config_set_from_file(&config_values[index], &config_settings[index], result.toptab);
				config_given[index] = toml_seek(result.toptab, config_settings[index].name).type != TOML_UNKNOWN;
			}
			/* (until the player is asked, the values stay what they were: the
			new defaults take effect only when they say so) */
			for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
			{
				if (config_pending[index])
				{
					char old[64];

					config_unquote(config_pending_old[index], old, sizeof(old));
					/* (the string read a moment ago: no caller holds it yet) */
					if (config_settings[index].type == _config_string)
						free(config_values[index].string);
					config_set_from_text(&config_values[index], config_settings[index].type, old);
				}
			}
			config_report_unknown_keys(result.toptab);
			platform_log("settings: %s", path);
			completed = skipped ? NULL : config_add_missing(text, result.toptab);
			config_report_commented(completed ? completed : text, result.toptab);
			/* (a file with lines skipped is left as the player wrote it, to
			be fixed) */
			if (skipped)
			{
				platform_log("settings: %d line%s of config.toml skipped; every other setting in it is used", skipped,
					skipped == 1 ? "" : "s");
			}
			else if (!config_no_writes && (completed || updated) && !config_write_file(path, completed ? completed : text))
			{
				platform_log("settings: cannot write %s", path);
			}
			free(completed);
		}
		else
		{
			platform_log("config.toml cannot be read (%s): every setting is at its default until that is fixed",
				result.errmsg);
		}
		toml_free(result);
		free(text);
	}
	/* (config_read_only: none written, the defaults used) */
	else if (!config_no_writes)
	{
		char *defaults = config_default_text();

		if (defaults && config_write_file(path, defaults))
			platform_log("settings: wrote the defaults to %s", path);
		else
			platform_log("settings: cannot write %s; using the defaults", path);
		free(defaults);
	}

	/* (the console has no environment) */
#ifndef HALO_XBOX_CONSOLE
	for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
	{
		const struct config_setting *setting = &config_settings[index];
		const char *environment = config_getenv(setting->environment);

		/* (one set to "", "0", "false", "no" or "off" is as if it were not:
		HALO_LOG_ADDRESSES=0 never turns a setting on) */
		if (!environment || (setting->environment_style != _environment_value && !config_environment_set(environment)))
			continue;
		config_given[index] = 1;
		switch (setting->environment_style)
		{
		case _environment_value:
			config_set_from_text(&config_values[index], setting->type, environment);
			break;
		case _environment_set_is_true:
			config_values[index].boolean = 1;
			break;
		case _environment_set_is_false:
			config_values[index].boolean = 0;
			break;
		}
	}
	for (index = 0; index < NUMBER_OF_CONFIG_ENVIRONMENT_ALIASES; index++)
	{
		const char *environment = getenv(config_environment_aliases[index].environment);
		long setting = config_setting_index(config_environment_aliases[index].name);

		if (!environment || !config_environment_set(environment) || setting < 0 ||
			config_settings[setting].type != _config_boolean)
		{
			continue;
		}
		config_values[setting].boolean = 1;
		config_given[setting] = 1;
	}
#endif
#ifndef HALO_CONSOLE_NO_UPDATER
	/* (a packaged install's package manager updates it: update.auto is off
	and stays off, packaged_install.h; whether the game still looks for a
	new version to say so is the file's or the environment's choice) */
	if (platform_packaged())
	{
		long update = config_setting_index("update.auto");

		if (update >= 0)
		{
			packaged_update_check = config_values[update].boolean;
			config_values[update].boolean = 0;
			config_given[update] = 1;
			platform_log("settings: a packaged install: update.auto is off (the package manager updates the game)");
		}
	}
#endif
#ifndef HALO_XBOX_CONSOLE
	config_old_preset_environment();
#endif
	config_check_words();
	/* (the look and the [tuning] preset filled in, and every knob said once) */
	config_presets_apply(-1);
#if !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)
	{
		long mode = config_setting_index("display.mode");
		long fullscreen = config_setting_index("display.fullscreen");

		/* (said once: which of the two the window follows) */
		const char *value = config_values[mode].string;

		if ((!strcmp(value, "fullscreen") || !strcmp(value, "borderless") || !strcmp(value, "windowed")) &&
			config_given[fullscreen])
		{
			platform_log("settings: display.mode = \"%s\" is used; display.fullscreen is ignored",
				config_values[mode].string);
		}
	}
#endif
}

static const struct config_value *config_value(const char *name, enum config_type type)
{
	static const struct config_value none = { 0, 0, 0.0, "" };
	long index;

	pthread_mutex_lock(&config_lock);
	if (!config_loaded)
	{
		config_load();
		config_loaded = 1;
	}
	config_unlock_and_say();
#if defined(__APPLE__) && !defined(HALO_IOS)
	{
		/* (display.metal_hud: macOS reads MTL_HUD_ENABLED as Metal starts,
		so it is set at the first setting asked for, before any window or
		GPU; an MTL_HUD_ENABLED already set is left alone) */
		static int metal_hud_read;

		if (!metal_hud_read)
		{
			metal_hud_read = 1;
			if (config_boolean("display.metal_hud"))
			{
				setenv("MTL_HUD_ENABLED", "1", 0);
				platform_log("display: Metal HUD on (display.metal_hud)");
			}
		}
	}
#endif
	index = config_setting_index(name);
	if (index < 0 || config_settings[index].type != type)
	{
		/* (said once a name: code asking every frame for a setting this build
		doesn't have once filled the log, and the disk, with the line) */
		static char said[32][64];
		static long said_count;
		long i;
		int known = 0;

		pthread_mutex_lock(&config_lock);
		for (i = 0; i < said_count && !known; i++)
			known = strncmp(said[i], name, sizeof(said[i]) - 1) == 0;
		if (!known && said_count < (long)(sizeof(said) / sizeof(said[0])))
		{
			strncpy(said[said_count], name, sizeof(said[said_count]) - 1);
			said_count++;
		}
		/* (past the first 32 names, none: a flood of different names is no
		better than one name's) */
		else if (!known)
		{
			known = 1;
		}
		pthread_mutex_unlock(&config_lock);
		if (!known)
			platform_log("settings: no %s setting %s", type == _config_string ? "string" : "such", name);
		return &none;
	}
#ifdef HALO_XBOX_CONSOLE
	/* (the shared code's settings the console has none of: empty, 0 or
	false, as before it had config.toml; the first few said in the log) */
	if (!(config_settings[index].platforms & CONFIG_PLATFORM))
	{
		/* (each setting said once, not at each read: the scoreboard asks
		every frame) */
		static unsigned char reported[1024];

		if (index < (long)sizeof(reported) && !reported[index])
		{
			reported[index] = 1;
			platform_log("settings: %s is not one of the console's; read as empty", name);
		}
		return &none;
	}
#endif
	/* (a title's value for this session: config_override) */
	if (config_overridden[index])
		return &config_override_values[index];
	return &config_values[index];
}

/* sets a setting for this run only, from its value as text, as its
environment variable does: config.toml is not changed (the console's old
switch files, port/xbox/src/xbox_config.c) */
int config_set(const char *name, const char *value)
{
	long index = config_setting_index(name);

	if (index < 0)
		return 0;
	/* (the file read first, so that it does not overwrite this) */
	config_value(name, config_settings[index].type);
	pthread_mutex_lock(&config_lock);
	config_set_from_text(&config_values[index], config_settings[index].type, value);
	config_given[index] = 1;
	config_touched[index] = 1;
	config_presets_apply(index);
	config_change_count++;
	config_unlock_and_say();
	return 1;
}

int config_override(const char *name, const char *value, const char *note)
{
	long index = config_setting_index(name);

	if (index < 0)
		return 0;
	/* (the file read first, as config_set does) */
	config_value(name, config_settings[index].type);
	pthread_mutex_lock(&config_lock);
	config_override_values[index] = config_values[index];
	config_set_from_text(&config_override_values[index], config_settings[index].type, value);
	config_override_notes[index] = note;
	config_overridden[index] = 1;
	config_change_count++;
	pthread_mutex_unlock(&config_lock);
	return 1;
}

void config_override_clear(const char *name)
{
	long index = config_setting_index(name);

	if (index < 0)
		return;
	pthread_mutex_lock(&config_lock);
	if (config_overridden[index])
	{
		config_overridden[index] = 0;
		config_override_notes[index] = NULL;
		config_change_count++;
	}
	pthread_mutex_unlock(&config_lock);
}

const char *config_override_note(const char *name)
{
	long index = config_setting_index(name);
	const char *note;

	if (index < 0)
		return NULL;
	pthread_mutex_lock(&config_lock);
	note = config_overridden[index] ? (config_override_notes[index] ? config_override_notes[index] : "") : NULL;
	pthread_mutex_unlock(&config_lock);
	return note;
}

/* ---------- writing a setting */

/* sets a setting, for now and in config.toml, from its value as text
("true", "60", "1.5", "all"): its line there is changed (or added, or the
line at its default taken out of its comment, now that the player chose
it), the rest of the file kept as it is */
void (*config_renderer_written)(void);
int (*config_renderer_nvidia)(void);

const char *config_renderer_shown(void)
{
	const char *renderer = config_string("display.renderer");

#ifdef HALO_BGFX_D3D12_DEFAULT
	if (!strcmp(renderer, "d3d12") && config_renderer_nvidia && !config_chosen("display.renderer") &&
		config_boolean("display.vulkan_blocklist") && config_renderer_nvidia())
		return "d3d11";
#endif
	return renderer;
}

int config_write(const char *name, const char *value)
{
	const char *dot = strchr(name, '.');
	long index = config_setting_index(name);
	char section[64], key[64], number_line[128], path[1024];
	/* (a string's line is as long as its value, its quotes and backslashes
	escaped: made to fit it, never a fixed buffer) */
	char *line_text = number_line, *string_line = NULL;
	size_t size = 0;
	char *text, *changed;
	int succeeded;

	if (index < 0 || !dot || (size_t)(dot - name) >= sizeof(section))
		return 0;
	if (strlen(value) > CONFIG_WRITE_MAXIMUM_VALUE)
	{
		platform_log("settings: %s not written: its value is %lu characters, more than %d",
			name, (unsigned long)strlen(value), CONFIG_WRITE_MAXIMUM_VALUE);
		return 0;
	}
	/* (the file read first, as the other settings are) */
	config_value(name, config_settings[index].type);
#ifndef HALO_CONSOLE_NO_UPDATER
	if (platform_packaged() && !strcmp(name, "update.auto"))
	{
		platform_log("settings: update.auto stays off in a packaged install");
		return 0;
	}
#endif
	pthread_mutex_lock(&config_lock);
	config_set_from_text(&config_values[index], config_settings[index].type, value);
	snprintf(section, sizeof(section), "%.*s", (int)(dot - name), name);
	snprintf(key, sizeof(key), "%s", dot + 1);
	switch (config_settings[index].type)
	{
	case _config_boolean:
		snprintf(number_line, sizeof(number_line), "%s = %s\n", key, config_values[index].boolean ? "true" : "false");
		break;
	case _config_integer:
		snprintf(number_line, sizeof(number_line), "%s = %ld\n", key, config_values[index].integer);
		break;
	case _config_real:
		/* (with its point: TOML reads 1 as an integer) */
		snprintf(number_line, sizeof(number_line) - 3, "%s = %.15g", key, config_values[index].real);
		if (!strpbrk(number_line + strlen(key) + 3, ".en"))
			strcat(number_line, ".0");
		strcat(number_line, "\n");
		break;
	case _config_string:
	{
		const char *string = config_values[index].string ? config_values[index].string : "";
		const char *character;
		/* (the key, ' = "', each character twice at most, '"\n' and the end) */
		size_t room = strlen(key) + 4 + 2 * strlen(string) + 3;
		char *end;

		string_line = malloc(room);
		if (!string_line)
			break;
		end = string_line + snprintf(string_line, room, "%s = \"", key);
		for (character = string; *character; character++)
		{
			if (*character == '"' || *character == '\\')
				*end++ = '\\';
			*end++ = *character;
		}
		memcpy(end, "\"\n", 3);
		line_text = string_line;
		break;
	}
	}
	config_path(path, sizeof(path));
	text = config_read_file(path, &size);
	changed = config_settings[index].type == _config_string && !string_line ? NULL :
		config_text_with_line(text ? text : "", name, line_text);
	succeeded = changed && config_write_file(path, changed);
	config_touched[index] = 1;
	config_presets_apply(index);
	config_change_count++;
	config_unlock_and_say();
	free(changed);
	free(text);
	free(string_line);
	/* (any pick on the RENDERER row, OpenGL's included, gives every bgfx
	backend another try: game issue #2206) */
	if (succeeded && config_renderer_written && !strcmp(name, "display.renderer"))
		config_renderer_written();
	return succeeded;
}

/* the file's lines "# key = <an older default>" for a setting, at the
current default again, so that the file reads as this version writes it
(NULL if there is none) */
static char *config_refresh_commented(const char *text, const struct config_setting *setting)
{
	const char *dot = strchr(setting->name, '.');
	struct config_text out = { NULL, 0, 0 };
	char section[64], current[64] = "", buffer[256];
	const char *line;
	int changed = 0;

	snprintf(section, sizeof(section), "%.*s", (int)(dot - setting->name), setting->name);
	for (line = text; *line;)
	{
		const char *end = line + strcspn(line, "\n");
		const char *next = *end ? end + 1 : end;

		config_line_section(line, end, current, sizeof(current));
		if (!strcmp(current, section) && config_line_commented_key(line, end, dot + 1))
		{
			snprintf(buffer, sizeof(buffer), "# %s = %s\n", dot + 1, setting->default_value);
			config_append(&out, buffer);
			changed = 1;
		}
		else
		{
			char *copy = config_copy(line, (size_t)(next - line));

			if (copy)
				config_append(&out, copy);
			free(copy);
		}
		line = next;
	}
	if (!changed)
	{
		free(out.buffer);
		return NULL;
	}
	return out.buffer;
}

#ifdef HALO_METAL_ASK
/* ---------- the Mac's question about Metal (port_config.h) */

int config_metal_ask_pending(void)
{
	return !config_boolean("display.metal_asked") && !strcmp(config_string("display.renderer"), "bgfx");
}

void config_metal_ask_answer(int use_opengl)
{
	if (use_opengl && !config_write("display.renderer", "gl"))
		platform_log("settings: cannot write display.renderer = \"gl\"");
	if (!config_write_boolean("display.metal_asked", 1))
		platform_log("settings: cannot write display.metal_asked");
}

#endif
/* ---------- retired menus

Gearbox's menus (display.menus "gearbox", or the older "pc") are no longer a
menu set: menu_tags.c shows the Xbox's for them. The player is told once
(the main menu's note, guide.c), and then display.menus is written as "xbox", the menus
they have, so that it is never said again. */

int config_menus_retired_pending(void)
{
	const char *value = config_string("display.menus");

	return value && (!SDL_strncasecmp(value, "gearbox", 8) || !SDL_strncasecmp(value, "pc", 3));
}

void config_menus_retired_seen(void)
{
	if (!config_menus_retired_pending())
		return;
	if (config_write("display.menus", "xbox"))
		platform_log("settings: display.menus = \"xbox\" now (the Gearbox menus were retired)");
	else
		platform_log("settings: cannot write display.menus = \"xbox\"; the Xbox menus are used anyway");
}

int config_new_defaults_pending(char *text, size_t size)
{
	size_t old;
	int count = 0;

	if (size)
		text[0] = 0;
	/* (the file read first) */
	config_value("game.defaults_answered", _config_integer);
	pthread_mutex_lock(&config_lock);
	for (old = 0; old < NUMBER_OF_CONFIG_OLD_DEFAULTS; old++)
	{
		long index = config_old_defaults[old].change ? config_setting_index(config_old_defaults[old].name) : -1;
		size_t used = strlen(text);

		if (index >= 0 && config_pending[index] && config_pending_old[index] == config_old_defaults[old].default_value)
		{
			snprintf(text + used, size - used, "%s%s", count ? "\n" : "", config_old_defaults[old].change);
			count++;
		}
	}
	if (config_frame_rate_pending)
	{
		size_t used = strlen(text);

		snprintf(text + used, size - used, "%sSmooth motion at your frame rate, not the Xbox's 30", count ? "\n" : "");
		count++;
	}
	if (config_glow_shafts_pending)
	{
		size_t used = strlen(text);

		snprintf(text + used, size - used, "%sThe glow without the sun's light shafts", count ? "\n" : "");
		count++;
	}
	pthread_mutex_unlock(&config_lock);
	return count;
}

void config_new_defaults_answer(int use_new)
{
	int pending[NUMBER_OF_CONFIG_SETTINGS];
	const char *old_value[NUMBER_OF_CONFIG_SETTINGS];
	size_t index;
	char path[1024];
	int frame_rate, glow_shafts;

	config_value("game.defaults_answered", _config_integer);
	pthread_mutex_lock(&config_lock);
	memcpy(pending, config_pending, sizeof(pending));
	memcpy(old_value, config_pending_old, sizeof(old_value));
	memset(config_pending, 0, sizeof(config_pending));
	frame_rate = config_frame_rate_pending;
	config_frame_rate_pending = 0;
	glow_shafts = config_glow_shafts_pending;
	config_glow_shafts_pending = 0;
	pthread_mutex_unlock(&config_lock);
	/* (smooth motion: Keep mine keeps the game's own 30 frames, written as
	FRAME RATE has it; the new settings write nothing) */
	if (frame_rate && !use_new && config_write("display.max_fps", "30"))
		platform_log("settings: display.max_fps = 30 is kept (the game's own frames, as display.interpolation false drew)");
	if (use_new)
	{
		size_t size = 0;
		char *text;

		config_path(path, sizeof(path));
		text = config_read_file(path, &size);
		if (text)
		{
			toml_result_t result = toml_parse(text, (int)size);
			char *changed = NULL;

			/* (the values an older version added beside the commented ones,
			which pinned the old defaults, taken out; the commented lines
			at the old defaults written at the new ones) */
			if (result.ok)
				changed = config_drop_added_defaults(text, result.toptab, pending);
			toml_free(result);
			for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
			{
				if (pending[index])
				{
					char *refreshed = config_refresh_commented(changed ? changed : text, &config_settings[index]);

					if (refreshed)
					{
						free(changed);
						changed = refreshed;
					}
				}
			}
			if (changed && !config_write_file(path, changed))
				platform_log("settings: cannot write %s", path);
			free(changed);
			free(text);
		}
		pthread_mutex_lock(&config_lock);
		for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
		{
			if (pending[index])
			{
				char value[64];

				config_unquote(config_settings[index].default_value, value, sizeof(value));
				config_set_from_text(&config_values[index], config_settings[index].type, value);
				platform_log("settings: %s follows this version's default (%s) now", config_settings[index].name,
					config_settings[index].default_value);
			}
		}
		config_change_count++;
		pthread_mutex_unlock(&config_lock);
	}
	else
	{
		for (index = 0; index < NUMBER_OF_CONFIG_SETTINGS; index++)
		{
			if (pending[index])
			{
				char value[64];

				config_unquote(old_value[index], value, sizeof(value));
				/* (a value an older version wrote is there already) */
				if (pending[index] == 1)
					config_write(config_settings[index].name, value);
				platform_log("settings: %s = %s is kept", config_settings[index].name, old_value[index]);
			}
		}
	}
	/* (the sun's light shafts: the new settings write the glow they are
	drawn as elsewhere, "on"; Keep mine writes nothing) */
	if (glow_shafts && use_new && config_write("display.glow", "on"))
		platform_log("settings: display.glow = \"on\" now (\"shafts\" was retired; the glow without the sun's light shafts)");
	else if (glow_shafts && !use_new)
		platform_log("settings: display.glow = \"shafts\" is kept");
	{
		char generation[16];

		snprintf(generation, sizeof(generation), "%d", CONFIG_DEFAULTS_GENERATION);
		config_write("game.defaults_answered", generation);
	}
}

int config_new_default_follow(const char *name)
{
	long index;
	size_t size = 0;
	char path[1024], value[64];
	char *text, *refreshed;

	/* (the file read first) */
	config_value("game.defaults_answered", _config_integer);
	index = config_setting_index(name);
	pthread_mutex_lock(&config_lock);
	if (index < 0 || config_pending[index] != 1)
	{
		pthread_mutex_unlock(&config_lock);
		return 0;
	}
	config_pending[index] = 0;
	pthread_mutex_unlock(&config_lock);
	/* (its line commented out at the new default, so that the next start
	finds nothing to ask about either) */
	config_path(path, sizeof(path));
	text = config_read_file(path, &size);
	if (text)
	{
		refreshed = config_refresh_commented(text, &config_settings[index]);
		if (refreshed && !config_write_file(path, refreshed))
			platform_log("settings: cannot write %s", path);
		free(refreshed);
		free(text);
	}
	pthread_mutex_lock(&config_lock);
	config_unquote(config_settings[index].default_value, value, sizeof(value));
	config_set_from_text(&config_values[index], config_settings[index].type, value);
	config_change_count++;
	pthread_mutex_unlock(&config_lock);
	platform_log("settings: %s follows this version's default (%s) without asking", name,
		config_settings[index].default_value);
	return 1;
}

int config_write_boolean(const char *name, int value)
{
	long index = config_setting_index(name);

	return index >= 0 && config_settings[index].type == _config_boolean && config_write(name, value ? "true" : "false");
}

/* a setting's value as text ("true", "60", "1.5", "all"): 0 if there is no
such setting */
int config_text(const char *name, char *text, size_t size)
{
	long index = config_setting_index(name);
	const struct config_value *value;

	if (index < 0)
		return 0;
	value = config_value(name, config_settings[index].type);
	switch (config_settings[index].type)
	{
	case _config_boolean:
		snprintf(text, size, "%s", value->boolean ? "true" : "false");
		break;
	case _config_integer:
		snprintf(text, size, "%ld", value->integer);
		break;
	case _config_real:
		snprintf(text, size, "%.15g", value->real);
		break;
	case _config_string:
		snprintf(text, size, "%s", value->string ? value->string : "");
		break;
	}
	return 1;
}

void config_folder(char *path, size_t size)
{
	char file[1024];
	char *separator;

	config_path(file, sizeof(file));
	separator = strrchr(file, '/');
#ifndef HALO_ANDROID
	if (!separator || (strrchr(file, '\\') && strrchr(file, '\\') > separator))
		separator = strrchr(file, '\\');
#endif
	if (separator)
		separator[1] = 0;
	else
		file[0] = 0;
	snprintf(path, size, "%s", file);
}

/* ---------- public code */

char *config_file_read(const char *path, size_t *size)
{
	return config_read_file(path, size);
}

#ifndef HALO_PORT_CONSOLE_LIMITS
/* the settings config.toml changes while the game runs, edited by hand
(Settings writes them through config_write): the volumes, which their
readers read again when config_changes moves (dsound_sdl.c,
sound_manager.c). The rest still take effect from the next start */
static const char *const config_live_settings[] =
{
	"audio.volume",
	"audio.music_volume",
	"audio.effects_volume",
};

enum
{
	/* config.toml's time looked at no more often than this (seconds; the
	C library's clock, which the dedicated server, without SDL, has too) */
	CONFIG_FOLLOW_INTERVAL_SECONDS = 1,
	/* the clock read once in this many calls to config_changes */
	CONFIG_FOLLOW_CLOCK_CALLS = 16
};

/* the clock the follow check reads: seconds, from the cheapest clock the
system has (the draw code asks config_changes for every glyph) */
static time_t config_follow_clock(void)
{
#if defined(CLOCK_MONOTONIC_RAW_APPROX)
	struct timespec now;

	if (clock_gettime(CLOCK_MONOTONIC_RAW_APPROX, &now) == 0)
		return now.tv_sec;
#elif defined(CLOCK_MONOTONIC_COARSE)
	struct timespec now;

	if (clock_gettime(CLOCK_MONOTONIC_COARSE, &now) == 0)
		return now.tv_sec;
#endif
	return time(NULL);
}

/* config.toml changed on disk since it was last looked at: its live
settings read again from it (one given by the environment kept), and
config_changes moved if any is different */
static void config_follow_file(void)
{
	static time_t looked_at;
	static posix_ulong modified, modified_nanoseconds, modified_size;
	static int looked;
	static unsigned calls_since_clock;
	static char path[1024];
	time_t now;
	struct posix_file_information info;
	size_t size = 0;
	char *text;
	toml_result_t result;
	size_t live;
	int changed = 0;

	if (!config_loaded)
		return;
	/* (config_changes is called for every glyph drawn: the clock is read
	only every few calls, and a second's wait still ends within about a
	second, the draw code calling it many times each frame) */
	if (looked && ++calls_since_clock < CONFIG_FOLLOW_CLOCK_CALLS)
		return;
	calls_since_clock = 0;
	now = config_follow_clock();
	if (looked && now - looked_at < CONFIG_FOLLOW_INTERVAL_SECONDS)
		return;
	looked_at = now;
	if (!path[0])
		config_path(path, sizeof(path));
	if (posix_stat(path, &info) != 0)
		return;
	/* (the first look keeps the file as it was read; the size too, for a
	file system whose times are whole seconds) */
	if (!looked || (info.modification_seconds == modified &&
		info.modification_nanoseconds == modified_nanoseconds && info.size_low == modified_size))
	{
		looked = 1;
		modified = info.modification_seconds;
		modified_nanoseconds = info.modification_nanoseconds;
		modified_size = info.size_low;
		return;
	}
	modified = info.modification_seconds;
	modified_nanoseconds = info.modification_nanoseconds;
	modified_size = info.size_low;
	text = config_read_file(path, &size);
	if (!text)
		return;
	result = toml_parse(text, (int)size);
	if (result.ok)
	{
		pthread_mutex_lock(&config_lock);
		for (live = 0; live < sizeof(config_live_settings) / sizeof(config_live_settings[0]); live++)
		{
			long index = config_setting_index(config_live_settings[live]);
			const struct config_setting *setting;
			struct config_value value;

			if (index < 0)
				continue;
			setting = &config_settings[index];
			if (getenv(setting->environment))
				continue;
			memset(&value, 0, sizeof(value));
			config_set_from_text(&value, setting->type, setting->default_value);
			config_set_from_file(&value, setting, result.toptab);
			if (value.real != config_values[index].real)
			{
				config_values[index].real = value.real;
				platform_log("settings: config.toml changed: %s = %g", setting->name, value.real);
				changed = 1;
			}
		}
		if (changed)
			config_change_count++;
		pthread_mutex_unlock(&config_lock);
	}
	toml_free(result);
	free(text);
}
#else
/* (not on a console: its config.toml is edited off the console, and a look
at the disk every second is a hitch the console can do without) */
static void config_follow_file(void)
{
}
#endif

unsigned long config_changes(void)
{
	config_follow_file();
	return config_change_count;
}

int config_chosen(const char *name)
{
	long index = config_setting_index(name);
	int chosen;

	if (index < 0)
		return 0;
	/* (the file read first) */
	config_value(name, config_settings[index].type);
	pthread_mutex_lock(&config_lock);
	/* (written this run, or given by the file or the environment) */
	chosen = (config_touched[index] > 0 || (!config_touched[index] && config_given[index])) && !config_pending[index];
	pthread_mutex_unlock(&config_lock);
	return chosen;
}

int config_default(const char *name, char *text, size_t size)
{
	long index = config_setting_index(name);
	const char *value;
	size_t length;

	if (index < 0)
		return 0;
	value = config_settings[index].default_value;
#ifndef HALO_CONSOLE_NO_UPDATER
	/* (Defaults on the settings screen: a packaged install's is off) */
	if (platform_packaged() && !strcmp(name, "update.auto"))
		value = "false";
#endif
	length = strlen(value);
	/* (a string's without its quotes: the defaults have no escapes) */
	if (config_settings[index].type == _config_string && length >= 2 && value[0] == '"')
	{
		value++;
		length -= 2;
	}
	snprintf(text, size, "%.*s", (int)length, value);
	return 1;
}

#ifndef HALO_CONSOLE_NO_UPDATER
int config_packaged_update_check(void)
{
	config_value("update.auto", _config_boolean);
	return packaged_update_check;
}
#endif

int config_loaded_yet(void)
{
	return config_loaded;
}

/* internet play's switch for the requests to other computers (network_gate.h) */
int network_online_allowed(void)
{
	return config_boolean("network.online");
}

void config_read_only(void)
{
	pthread_mutex_lock(&config_lock);
	config_no_writes = 1;
	pthread_mutex_unlock(&config_lock);
}

int config_boolean(const char *name)
{
	return config_value(name, _config_boolean)->boolean;
}

long config_integer(const char *name)
{
	return config_value(name, _config_integer)->integer;
}

double config_real(const char *name)
{
	return config_value(name, _config_real)->real;
}

const char *config_string(const char *name)
{
	const char *string = config_value(name, _config_string)->string;

	return string ? string : "";
}

#if defined(HALO_HALO2) && !defined(HALO_CONSOLE_NO_CONTROLS)
/* the setting whose keys are in force for one of [controls]' actions in a
game (0 Halo, 2 Halo 2, 3 Halo 3): the game's own table's,
"controls_halo2.jump" for "controls.jump", when it names any; else
[controls]' own, as in Halo. A setting that is not [controls]' is itself. */
const char *config_game_binding(int game, const char *setting)
{
	char name[64];
	long index;

	if ((game != 2 && game != 3) || strncmp(setting, "controls.", 9))
		return setting;
	snprintf(name, sizeof(name), "controls_halo%d.%s", game, setting + 9);
	index = config_setting_index(name);
	if (index < 0 || !config_string(name)[0])
		return setting;
	return config_settings[index].name;
}
#endif

/* ---------- the setup screen's Settings (launcher.c, settings_rows.c) */

const char *config_setting_name(int index)
{
	if (index < 0 || (size_t)index >= NUMBER_OF_CONFIG_SETTINGS)
		return NULL;
	/* (an unlisted one: not a row of the setup screen's either) */
	return config_settings[index].platforms & CONFIG_PLATFORM && !(config_settings[index].platforms & _platform_unlisted) ?
		config_settings[index].name : "";
}

const char *config_section_name(int index)
{
	return index >= 0 && (size_t)index < NUMBER_OF_CONFIG_SECTIONS ? config_sections[index].name : NULL;
}

int config_setting_retired(const char *name)
{
	long index = config_setting_index(name);

	return index >= 0 && (config_settings[index].platforms & CONFIG_PLATFORM) &&
		(config_settings[index].platforms & _platform_old) != 0;
}

int config_setting_kind(const char *name)
{
	long index = config_setting_index(name);

	if (index < 0 || !(config_settings[index].platforms & CONFIG_PLATFORM) ||
		(config_settings[index].platforms & _platform_unlisted))
		return -1;
	switch (config_settings[index].type)
	{
	case _config_boolean:
		return CONFIG_KIND_BOOLEAN;
	case _config_integer:
		return CONFIG_KIND_INTEGER;
	case _config_real:
		return CONFIG_KIND_REAL;
	default:
		return CONFIG_KIND_STRING;
	}
}

const char *config_setting_word(const char *name, int index)
{
	size_t word_index;
	int word;

	for (word_index = 0; word_index < NUMBER_OF_CONFIG_WORDS; word_index++)
	{
		if (strcmp(config_words[word_index].name, name))
			continue;
		for (word = 0; config_words[word_index].words[word]; word++)
		{
			if (word == index)
				return config_words[word_index].words[word];
		}
		return NULL;
	}
	return NULL;
}

int config_reset(const char *name)
{
	const char *dot = strchr(name, '.');
	long index = config_setting_index(name);
	char value[300], line_text[400], path[1024];
	size_t size = 0;
	char *text, *changed = NULL;
	int succeeded = 1;

	if (index < 0 || !dot || !config_default(name, value, sizeof(value)))
		return 0;
	/* (the file read first, as the other settings are) */
	config_value(name, config_settings[index].type);
	pthread_mutex_lock(&config_lock);
	config_set_from_text(&config_values[index], config_settings[index].type, value);
	/* (its value's line commented out at the default: it follows the
	version's default again) */
	snprintf(line_text, sizeof(line_text), "# %s = %s\n", dot + 1, config_settings[index].default_value);
	config_path(path, sizeof(path));
	text = config_read_file(path, &size);
	if (text && config_text_has_key(text, name, 0))
	{
		changed = config_text_with_line(text, name, line_text);
		succeeded = changed && config_write_file(path, changed);
	}
	/* (a [tuning] or look knob follows its preset again) */
	config_touched[index] = -1;
	config_presets_apply(index);
	config_change_count++;
	config_unlock_and_say();
	free(changed);
	free(text);
	/* (the RENDERER row reset to its default: config_write's) */
	if (config_renderer_written && !strcmp(name, "display.renderer"))
		config_renderer_written();
	return succeeded;
}

/* ---------- the look (config_look_apply) */

int config_look_summary(char *text, size_t size)
{
	size_t length;

	/* (the file read first) */
	config_value("display.preset", _config_string);
	pthread_mutex_lock(&config_lock);
	length = config_look_text(text, size);
	pthread_mutex_unlock(&config_lock);
	return (int)length;
}

void config_look_log(const char *where)
{
#ifndef HALO_SERVER
	char summary[LOOK_SUMMARY_SIZE];

	if (config_look_summary(summary, sizeof(summary)))
		platform_log("look: at=%s %s", where, summary);
	pthread_mutex_lock(&config_lock);
	if (config_lighting_text(summary, sizeof(summary)))
		platform_log("lighting: at=%s %s", where, summary);
	pthread_mutex_unlock(&config_lock);
#else
	(void)where;
#endif
}

const char *config_look_value(const char *name)
{
	long index = config_setting_index(name);
	const char *value;

	if (index < 0)
		return NULL;
	config_value("display.preset", _config_string);
	pthread_mutex_lock(&config_lock);
	value = config_look_knob_value(index);
	pthread_mutex_unlock(&config_lock);
	return value;
}

/* ---------- [tuning] (config_tuning_apply) */

int config_tuning_summary(char *text, size_t size)
{
	size_t length;

	/* (the file read first) */
	config_value("display.preset", _config_string);
	pthread_mutex_lock(&config_lock);
	length = config_tuning_text(text, size, 0);
	pthread_mutex_unlock(&config_lock);
	return (int)length;
}

void config_tuning_log(const char *where)
{
#ifndef HALO_SERVER
	char summary[TUNING_SUMMARY_SIZE];

	config_tuning_summary(summary, sizeof(summary));
	platform_log("tuning: at=%s %s", where, summary);
#else
	(void)where;
#endif
}

const char *config_tuning_knob(int index)
{
	long setting;

	if (index < 0 || (size_t)index >= NUMBER_OF_TUNING_KNOBS)
		return NULL;
	setting = config_tuning_setting((size_t)index);
	return setting < 0 ? "" : config_tuning_knobs[index].name;
}

const char *config_tuning_preset_value(const char *preset, const char *name)
{
	size_t knob;
	int index;

	for (index = 0; index < NUMBER_OF_PRESETS && strcmp(config_presets[index], preset); index++)
	{
	}
	if (index == NUMBER_OF_PRESETS)
		return NULL;
	for (knob = 0; knob < NUMBER_OF_TUNING_KNOBS; knob++)
	{
		if (!strcmp(config_tuning_knobs[knob].name, name))
			return config_tuning_knob_preset(knob, index);
	}
	return NULL;
}

/* ---------- display.preset (config_presets_apply) */

/* display.look's word (until v0.9.3) as a look: another word, or none,
was the build's own look */
static int config_old_look(const char *word)
{
	int look;

	for (look = 0; word && look < NUMBER_OF_LOOKS; look++)
	{
		if (!SDL_strncasecmp(word, config_looks[look], strlen(config_looks[look]) + 1))
			return look;
	}
	return DEFAULT_LOOK;
}

/* the lighting level a look gives (its display.lighting) */
static int config_look_lighting(int look)
{
	size_t knob;
	int level;

	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
	{
		const char *value = config_look_knobs[knob].look[look];

		if (strcmp(config_look_knobs[knob].name, "display.lighting") || !value)
			continue;
		for (level = 0; level < NUMBER_OF_LIGHTING_LEVELS; level++)
		{
			if (!strcmp(value, config_lighting_levels[level]))
				return level;
		}
	}
	return _lighting_enhanced;
}

/* the lighting level a preset gives (its look's display.lighting) */
static int config_preset_lighting(int preset)
{
	return config_look_lighting(config_preset_look(preset));
}

/* the settings a look gave a value before v0.9.3 (with -1 for one that is
not this build's): the look's own, with the lighting's settings in place of
display.lighting (the looks gave them one by one then, as the level of
their lighting does now: the Xbox look's were the "xbox" level's); how many */
#define MAXIMUM_OLD_LOOK_SETTINGS (NUMBER_OF_LOOK_KNOBS + NUMBER_OF_LIGHTING_KNOBS)
static size_t config_old_look_settings(long *settings)
{
	size_t count = 0, knob;

	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
	{
		if (strcmp(config_look_knobs[knob].name, "display.lighting"))
			settings[count++] = config_look_setting(knob);
	}
	for (knob = 0; knob < NUMBER_OF_LIGHTING_KNOBS; knob++)
		settings[count++] = config_lighting_setting(knob);
	return count;
}

/* the value a look setting (its index, from config_old_look_settings) had
before v0.9.3, under old_look with tuning.preset "potato" or not, into
value as text, when the preset that the two are read as now
(config_retire_tuning_preset) gives it another; whether it does.
Performance's own value, where it set one, came first then as now;
Performance mode on the Steam Link was no look's until v0.9.3, and kept the
build's own */
static int config_old_look_value(long index, int old_look, int potato, char *value, size_t size)
{
	int preset = potato ? _preset_performance : old_look == _look_xbox ? _preset_xbox : _preset_chupathingy;
	const char *old_value = NULL, *new_value = NULL;
	long lighting = config_lighting_knob_of(index);
	size_t knob, other;

	if (index < 0)
		return 0;
	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
	{
		if (config_look_setting(knob) != index)
			continue;
		if (strcmp(config_look_knobs[knob].name, "display.performance_mode"))
			old_value = config_look_knobs[knob].look[old_look];
		new_value = config_look_knobs[knob].look[config_preset_look(preset)];
	}
	if (lighting >= 0)
	{
		old_value = config_lighting_knobs[lighting].level[config_look_lighting(old_look)];
		new_value = config_lighting_knobs[lighting].level[config_preset_lighting(preset)];
	}
	for (other = 0; potato && other < NUMBER_OF_TUNING_KNOBS; other++)
	{
		if (config_tuning_setting(other) == index && config_tuning_knob_preset(other, _preset_performance))
			return 0;
	}
	if (old_value == new_value || (old_value && new_value && !strcmp(old_value, new_value)))
		return 0;
	if (old_value)
		snprintf(value, size, "%s", old_value);
	else
		config_default_as_text(index, value, size);
	return 1;
}

/* An older file's display.look and tuning.preset (config_retire_tuning_preset):
each look setting the file leaves unset whose value the preset now changes
(config_old_look_value) is written into text as the player's, so that it
stays what it was. Takes text, returns the text to use */
static char *config_old_look_by_hand(char *text, toml_datum_t table, int old_look, int potato)
{
	long settings[MAXIMUM_OLD_LOOK_SETTINGS];
	size_t count = config_old_look_settings(settings), setting;

	for (setting = 0; text && setting < count; setting++)
	{
		long index = settings[setting];
		const char *name;
		char line[128], value[TUNING_VALUE_SIZE * 2];
		char *next;

		if (index < 0)
			continue;
		name = config_settings[index].name;
		if (toml_seek(table, name).type != TOML_UNKNOWN ||
			!config_old_look_value(index, old_look, potato, value, sizeof(value)))
		{
			continue;
		}
		snprintf(line, sizeof(line), config_settings[index].type == _config_string ? "%s = \"%s\"\n" : "%s = %s\n",
			strchr(name, '.') + 1, value);
		next = config_text_with_line(text, name, line);
		if (!next)
			continue;
		free(text);
		text = next;
		platform_log("settings: display.look = \"%s\"%s (until v0.9.3): %s = %s kept", config_looks[old_look],
			potato ? " with tuning.preset = \"potato\"" : "", name, value);
	}
	return text;
}

#ifndef HALO_XBOX_CONSOLE
/* HALO_LOOK and HALO_TUNING_PRESET, display.look's and tuning.preset's
variables until v0.9.3, read as display.preset when HALO_PRESET is not set,
the way an older file's two are (config_retire_tuning_preset): HALO_LOOK
the look (else the file's preset's), HALO_TUNING_PRESET "potato" (or the
file's Performance) Performance; its other words change nothing, as
"retail" did. The look settings whose value would differ from what the two
gave are set as the player's for this run (config_old_look_value) */
static void config_old_preset_environment(void)
{
	long index = config_setting_index("display.preset");
	const char *look = getenv("HALO_LOOK"), *tuning = getenv("HALO_TUNING_PRESET");
	int potato = tuning && !SDL_strncasecmp(tuning, "potato", 7);
	int file_preset, old_look, preset;
	long settings[MAXIMUM_OLD_LOOK_SETTINGS];
	size_t knob, count;

	if (index < 0 || !(config_settings[index].platforms & CONFIG_PLATFORM) || getenv("HALO_PRESET") ||
		(!look && !potato))
	{
		return;
	}
	for (file_preset = 0; file_preset < NUMBER_OF_PRESETS && SDL_strncasecmp(config_values[index].string,
		config_presets[file_preset], strlen(config_presets[file_preset]) + 1); file_preset++)
	{
	}
	if (file_preset == NUMBER_OF_PRESETS)
		file_preset = config_preset_default();
	old_look = look ? config_old_look(look) : config_preset_look(file_preset);
	potato = potato || (config_given[index] && file_preset == _preset_performance);
	preset = potato ? _preset_performance : old_look == _look_xbox ? _preset_xbox : _preset_chupathingy;
	platform_log("settings: %s%s%s are retired; display.preset = \"%s\" for this run", look ? "HALO_LOOK" : "",
		look && tuning ? " and " : "", tuning ? "HALO_TUNING_PRESET" : "", config_presets[preset]);
	config_value_set_text(index, config_presets[preset]);
	config_given[index] = 1;
	count = config_old_look_settings(settings);
	for (knob = 0; knob < count; knob++)
	{
		long setting = settings[knob];
		char value[TUNING_VALUE_SIZE * 2];

		if (setting < 0 || config_given[setting] ||
			!config_old_look_value(setting, old_look, potato, value, sizeof(value)))
		{
			continue;
		}
		config_value_set_text(setting, value);
		config_given[setting] = 1;
		platform_log("settings: display.look = \"%s\"%s (until v0.9.3): %s = %s kept", config_looks[old_look],
			potato ? " with tuning.preset = \"potato\"" : "", config_settings[setting].name, value);
	}
}
#endif

/* the most settings a preset sets: the look's, the lighting's and the
knobs' */
#define MAXIMUM_PRESET_SETTINGS (NUMBER_OF_LOOK_KNOBS + NUMBER_OF_LIGHTING_KNOBS + NUMBER_OF_TUNING_KNOBS)

/* the value a preset gives a setting (its index) the player has not set,
as config_look_apply and config_tuning_apply work it out, into text (with
config_lock held) */
static void config_preset_expected(int preset, long index, char *text, size_t size)
{
	const char *value = NULL;
	size_t knob;

	long lighting = config_lighting_knob_of(index);

	config_default_as_text(index, text, size);
	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
	{
		if (config_look_setting(knob) == index && config_look_knobs[knob].look[config_preset_look(preset)])
			snprintf(text, size, "%s", config_look_knobs[knob].look[config_preset_look(preset)]);
	}
	/* (the lighting's settings: the level the preset gives) */
	if (lighting >= 0 && config_lighting_knobs[lighting].level[config_preset_lighting(preset)])
		snprintf(text, size, "%s", config_lighting_knobs[lighting].level[config_preset_lighting(preset)]);
	for (knob = 0; knob < NUMBER_OF_TUNING_KNOBS; knob++)
	{
		if (config_tuning_setting(knob) != index)
			continue;
		value = config_tuning_knob_preset(knob, preset);
		if (value && (config_tuning_knobs[knob].flags & _tuning_limit))
		{
			long build_default = strtol(text, NULL, 10);

			if (build_default > 0 && build_default <= strtol(value, NULL, 10))
				value = NULL;
		}
	}
	if (value)
		snprintf(text, size, "%s", value);
}

/* the settings a preset sets on this build: those that some preset gives
a value other than their default (with config_lock held); how many */
static size_t config_preset_settings(long *settings)
{
	size_t count = 0, knob, other;
	long candidates[MAXIMUM_PRESET_SETTINGS];
	size_t candidate_count = 0;

	for (knob = 0; knob < NUMBER_OF_LOOK_KNOBS; knob++)
		candidates[candidate_count++] = config_look_setting(knob);
	for (knob = 0; knob < NUMBER_OF_LIGHTING_KNOBS; knob++)
		candidates[candidate_count++] = config_lighting_setting(knob);
	for (knob = 0; knob < NUMBER_OF_TUNING_KNOBS; knob++)
		candidates[candidate_count++] = config_tuning_setting(knob);
	for (knob = 0; knob < candidate_count; knob++)
	{
		long index = candidates[knob];
		char fallback[TUNING_VALUE_SIZE * 2], value[TUNING_VALUE_SIZE * 2];
		int preset, sets = 0;

		if (index < 0)
			continue;
		for (other = 0; other < count && settings[other] != index; other++)
		{
		}
		if (other < count)
			continue;
		config_default_as_text(index, fallback, sizeof(fallback));
		for (preset = 0; preset < NUMBER_OF_PRESETS && !sets; preset++)
		{
			config_preset_expected(preset, index, value, sizeof(value));
			sets = SDL_strncasecmp(value, fallback, sizeof(value)) != 0;
		}
		if (sets)
			settings[count++] = index;
	}
	return count;
}

const char *config_preset_shown(void)
{
	long settings[MAXIMUM_PRESET_SETTINGS];
	size_t count, setting;
	const char *shown;

	/* (the file read first) */
	config_value("display.preset", _config_string);
	pthread_mutex_lock(&config_lock);
	if (config_preset_now < 0)
	{
		pthread_mutex_unlock(&config_lock);
		return NULL;
	}
	shown = config_presets[config_preset_now];
	count = config_preset_settings(settings);
	for (setting = 0; setting < count; setting++)
	{
		char wanted[TUNING_VALUE_SIZE * 2], value[TUNING_VALUE_SIZE * 2];

		config_preset_expected(config_preset_now, settings[setting], wanted, sizeof(wanted));
		config_value_as_text(settings[setting], value, sizeof(value));
		if (SDL_strncasecmp(value, wanted, sizeof(value)))
		{
			shown = "custom";
			break;
		}
	}
	pthread_mutex_unlock(&config_lock);
	return shown;
}

const char *config_preset_setting(int index)
{
	long settings[MAXIMUM_PRESET_SETTINGS];
	size_t count;
	const char *name = NULL;

	config_value("display.preset", _config_string);
	pthread_mutex_lock(&config_lock);
	count = config_preset_now < 0 ? 0 : config_preset_settings(settings);
	if (index >= 0 && (size_t)index < count)
		name = config_settings[settings[index]].name;
	pthread_mutex_unlock(&config_lock);
	return name;
}

int config_preset_choose(const char *preset)
{
	const char *names[MAXIMUM_PRESET_SETTINGS];
	int index, count = 0, written;

	for (index = 0; index < NUMBER_OF_PRESETS && SDL_strncasecmp(config_presets[index], preset,
		strlen(config_presets[index]) + 1); index++)
	{
	}
	if (index == NUMBER_OF_PRESETS)
		return 0;
	/* (the settings it sets, each back to following it: config_reset) */
	while (count < (int)MAXIMUM_PRESET_SETTINGS && (names[count] = config_preset_setting(count)) != NULL)
		count++;
	written = config_write("display.preset", config_presets[index]);
	for (index = 0; index < count; index++)
		config_reset(names[index]);
	return written;
}

/* ---------- display.lighting (config_lighting_apply) */

/* whether every lighting setting has a level's value (with config_lock held) */
static int config_lighting_matches(int level)
{
	size_t knob;

	for (knob = 0; knob < NUMBER_OF_LIGHTING_KNOBS; knob++)
	{
		long index = config_lighting_setting(knob);
		const char *level_value = config_lighting_knobs[knob].level[level];
		char wanted[TUNING_VALUE_SIZE * 2], value[TUNING_VALUE_SIZE * 2];

		if (index < 0)
			continue;
		if (level_value)
			snprintf(wanted, sizeof(wanted), "%s", level_value);
		else
			config_default_as_text(index, wanted, sizeof(wanted));
		config_value_as_text(index, value, sizeof(value));
		if (SDL_strncasecmp(value, wanted, sizeof(value)))
			return 0;
	}
	return 1;
}

/* The LIGHTING row's word: the level, or "custom" once a setting differs
from it. A level the player did not choose (only the preset gave it) is
the one the settings have, so a file from before display.lighting with
per-pixel lighting set by hand shows MAX; the settings stay what they are,
and nothing is written. */
const char *config_lighting_shown(void)
{
	const char *shown = "custom";
	int level;

	/* (the file read first) */
	config_value("display.lighting", _config_string);
	pthread_mutex_lock(&config_lock);
	if (config_lighting_now < 0)
	{
		pthread_mutex_unlock(&config_lock);
		return NULL;
	}
	if (config_lighting_matches(config_lighting_now))
		shown = config_lighting_levels[config_lighting_now];
	for (level = 0; !config_lighting_chosen && !strcmp(shown, "custom") && level < NUMBER_OF_LIGHTING_LEVELS; level++)
	{
		if (config_lighting_matches(level))
			shown = config_lighting_levels[level];
	}
	pthread_mutex_unlock(&config_lock);
	return shown;
}

const char *config_lighting_knob(int index)
{
	long setting;

	if (index < 0 || (size_t)index >= NUMBER_OF_LIGHTING_KNOBS)
		return NULL;
	setting = config_lighting_setting((size_t)index);
	return setting < 0 ? "" : config_settings[setting].name;
}

int config_lighting_choose(const char *level)
{
	int index, written;

	for (index = 0; index < NUMBER_OF_LIGHTING_LEVELS && SDL_strncasecmp(config_lighting_levels[index], level,
		strlen(config_lighting_levels[index]) + 1); index++)
	{
	}
	if (index == NUMBER_OF_LIGHTING_LEVELS)
		return 0;
	written = config_write("display.lighting", config_lighting_levels[index]);
	/* (the settings it sets, each back to following it: config_reset) */
	for (index = 0; index < (int)NUMBER_OF_LIGHTING_KNOBS; index++)
	{
		const char *name = config_lighting_knob(index);

		if (name && *name)
			config_reset(name);
	}
	return written;
}

/* ---------- display.mode and display.window_size, read from the two they
took the place of while they are empty (nothing written for them) */

const char *config_display_mode(void)
{
	const char *mode = config_string("display.mode");

	if (!SDL_strncasecmp(mode, "fullscreen", 11))
		return "fullscreen";
	if (!SDL_strncasecmp(mode, "borderless", 11))
		return "borderless";
	if (!SDL_strncasecmp(mode, "windowed", 9))
		return "windowed";
	return config_boolean("display.fullscreen") ? "borderless" : "windowed";
}

void config_window_size(char *text, size_t size)
{
	const char *window_size = config_string("display.window_size");
	long width = 0, height = 0, scale;
	char *end;

	width = strtol(window_size, &end, 10);
	if (*end == 'x' || *end == 'X')
		height = strtol(end + 1, &end, 10);
	if (!*end && width >= 640 && height >= 480)
	{
		snprintf(text, size, "%ldx%ld", width, height);
		return;
	}
	scale = config_integer("display.window_scale");
	scale = scale < 1 ? 1 : scale;
	snprintf(text, size, "%ldx%ld", 640 * scale, 480 * scale);
}

/* ---------- display.opensauce_effects, read from the two it took the
place of while it isn't set: an older file with either of them false
draws without the effects (nothing written for it) */

int config_opensauce_effects(void)
{
	long index = config_setting_index("display.opensauce_effects");
	int effects = config_boolean("display.opensauce_effects"), chosen = 0;

	/* (set: in the file or the environment, or written this run, as its
	row does, and not reset since) */
	if (index >= 0)
	{
		pthread_mutex_lock(&config_lock);
		chosen = config_touched[index] > 0 || (!config_touched[index] && config_given[index]);
		pthread_mutex_unlock(&config_lock);
	}
	if (chosen)
		return effects;
	return effects && config_boolean("display.opensauce_post_processing") && config_boolean("display.opensauce_shaders");
}

/* ---------- the HDR row: display.hdr and display.hdr_output as one
setting, read from the two (nothing written for it) */

static const char *const config_hdr_levels[] = { "off", "tone_mapped", "hdr_display" };

const char *config_hdr_shown(void)
{
	if (config_setting_kind("display.hdr") < 0 || config_setting_kind("display.hdr_output") < 0)
		return NULL;
	/* (display.hdr_output does nothing without display.hdr) */
	if (!config_boolean("display.hdr"))
		return config_hdr_levels[0];
	return config_hdr_levels[config_boolean("display.hdr_output") ? 2 : 1];
}

/* ---------- MAP DOWNLOADS: a playlist's missing maps follow
network.map_downloads once it is set; an older file's
network.playlist_downloads (nothing written for it) while it isn't */

const char *config_playlist_downloads(void)
{
	long index = config_setting_index("network.map_downloads"), older = config_setting_index("network.playlist_downloads");
	int chosen = 0, given = 0;

#ifndef HALO_XBOX_CONSOLE
	/* (HALO_NET_PLAYLIST_DOWNLOADS over both, as before) */
	if (config_getenv("HALO_NET_PLAYLIST_DOWNLOADS"))
		return config_string("network.playlist_downloads");
#endif
	/* (set: in the file or the environment, or written this run, and not
	reset since) */
	if (index >= 0 && older >= 0 && config_setting_kind("network.map_downloads") >= 0)
	{
		config_value("network.map_downloads", _config_string);
		pthread_mutex_lock(&config_lock);
		chosen = config_touched[index] > 0 || (!config_touched[index] && config_given[index]);
		given = config_touched[older] > 0 || (!config_touched[older] && config_given[older]);
		pthread_mutex_unlock(&config_lock);
	}
	if (!given)
		return config_string("network.map_downloads");
	if (!chosen)
		return config_string("network.playlist_downloads");
	/* (both set: the stricter, never over ask over always, until MAP
	DOWNLOADS is chosen again, config_map_downloads_choose) */
	{
		static const char *const order[] = { "never", "ask", "always" };
		const char *map = config_string("network.map_downloads"), *playlist = config_string("network.playlist_downloads");
		int map_rank = 1, playlist_rank = 1, rank;

		for (rank = 0; rank < 3; rank++)
		{
			if (!SDL_strncasecmp(map, order[rank], strlen(order[rank]) + 1))
				map_rank = rank;
			if (!SDL_strncasecmp(playlist, order[rank], strlen(order[rank]) + 1))
				playlist_rank = rank;
		}
		return order[map_rank < playlist_rank ? map_rank : playlist_rank];
	}
}

int config_map_downloads_choose(const char *word)
{
	if (!config_write("network.map_downloads", word))
		return 0;
	/* (an older file's playlist setting commented out where it is, nothing
	added: the choice made now decides for playlists too) */
	config_reset("network.playlist_downloads");
	return 1;
}

void config_map_downloads_reset(void)
{
	config_reset("network.map_downloads");
	config_reset("network.playlist_downloads");
}

/* ---------- how the game starts: launcher.mode once it is set; an older
file's launcher.mode_choice and launcher.default_mode (nothing written for
them) while it isn't */

/* whether a setting is set: in the file or the environment, or written
this run, and not reset since */
static int config_setting_set(const char *name)
{
	long index = config_setting_index(name);
	int set;

	if (index < 0 || config_setting_kind(name) < 0)
		return 0;
	config_value(name, config_settings[index].type);
	pthread_mutex_lock(&config_lock);
	set = config_touched[index] > 0 || (!config_touched[index] && config_given[index]);
	pthread_mutex_unlock(&config_lock);
	return set;
}

/* whether launcher.mode is set (and not empty) */
static int config_launcher_mode_set(void)
{
	return config_setting_set("launcher.mode") && config_string("launcher.mode")[0];
}

/* whether launcher.mode asks (its word, "ask", in any case) */
static int config_launcher_mode_word_asks(void)
{
	return !SDL_strncasecmp(config_string("launcher.mode"), "ask", 4);
}

/* (the older two's environment variables, the tools' runs, each decide its
own part over the file's launcher.mode while HALO_LAUNCHER_MODE isn't set:
HALO_LAUNCHER_MODE_CHOICE whether it asks, HALO_LAUNCHER_DEFAULT_MODE the
mode it names) */
static int config_launcher_older_environment(const char *environment)
{
#ifndef HALO_XBOX_CONSOLE
	return !config_getenv("HALO_LAUNCHER_MODE") && config_getenv(environment);
#else
	(void)environment;
	return 0;
#endif
}

int config_launcher_mode_asks(void)
{
	if (!config_launcher_older_environment("HALO_LAUNCHER_MODE_CHOICE") && config_launcher_mode_set())
		return config_launcher_mode_word_asks();
	/* (an older file's, or its variable's: anything but "default" asks, as
	before) */
	return strcmp(config_string("launcher.mode_choice"), "default") != 0;
}

const char *config_launcher_mode_named(void)
{
	if (config_launcher_older_environment("HALO_LAUNCHER_DEFAULT_MODE"))
		return config_string("launcher.default_mode");
	if (config_launcher_mode_set() && !config_launcher_mode_word_asks())
		return config_string("launcher.mode");
	/* (while it asks, or before launcher.mode: an older file's
	launcher.default_mode, as it was read) */
	if (config_setting_set("launcher.default_mode"))
		return config_string("launcher.default_mode");
	return "";
}

int config_launcher_mode_asks_chosen(void)
{
	return !config_launcher_older_environment("HALO_LAUNCHER_MODE_CHOICE") && config_launcher_mode_set() &&
		config_launcher_mode_word_asks();
}

int config_launcher_mode_answered(void)
{
	return config_launcher_mode_set() || config_chosen("launcher.mode_choice");
}

int config_launcher_mode_choose(const char *mode)
{
	int ask = !SDL_strncasecmp(mode, "ask", 4);

	if (!*mode || !config_write("launcher.mode", ask ? "ask" : mode))
		return 0;
	/* (the older lines commented out where they are, nothing added: the
	choice decides from now on. While it asks, an older file's
	launcher.default_mode stays the one Play shows first) */
	config_reset("launcher.mode_choice");
	if (!ask)
		config_reset("launcher.default_mode");
	return 1;
}

/* ---------- 3D AUDIO: audio.spatial once it is set; an older file's audio.hrtf
and audio.reverb (nothing written for them) while it isn't */

/* audio.spatial's words and what each turns on: the HRTF ("on", "off" or
"auto") and the reverb */
static const struct
{
	const char *word;
	const char *hrtf;
	int reverb;
} config_audio_spatial_levels[] =
{
	{ "off", "off", 0 },
	{ "reverb", "off", 1 },
	{ "headphones", "on", 1 },
	{ "auto", "auto", 1 },
	{ "hrtf", "on", 0 },
};

#define NUMBER_OF_AUDIO_SPATIAL_LEVELS ((int)(sizeof(config_audio_spatial_levels) / sizeof(config_audio_spatial_levels[0])))

/* the level of a word of audio.spatial's, in any case; -1 for none */
static int config_audio_spatial_level(const char *word)
{
	int index;

	for (index = 0; index < NUMBER_OF_AUDIO_SPATIAL_LEVELS; index++)
	{
		if (!SDL_strncasecmp(word, config_audio_spatial_levels[index].word, strlen(config_audio_spatial_levels[index].word) + 1))
			return index;
	}
	return -1;
}

/* audio.spatial's level when it decides: set, and the older two's environment
variables (the tools' runs) not set without its own; a word it hasn't is
its default's (config_check_words says so). -1 while it doesn't decide */
static int config_audio_spatial_set(void)
{
	int level;

#ifndef HALO_XBOX_CONSOLE
	if (!config_getenv("HALO_AUDIO_SPATIAL") && (config_getenv("HALO_AUDIO_HRTF") || config_getenv("HALO_REVERB")))
		return -1;
#endif
	if (!config_setting_set("audio.spatial"))
		return -1;
	level = config_audio_spatial_level(config_string("audio.spatial"));
	return level >= 0 ? level : config_audio_spatial_level(DEFAULT_AUDIO_SPATIAL_WORD);
}

/* an older file's two as they were read: the HRTF's word as the mixer took
it (anything but "on" and "auto" was off) */
static const char *config_audio_hrtf_older(void)
{
	const char *hrtf = config_setting_kind("audio.hrtf") >= 0 ? config_string("audio.hrtf") : "off";

	return !strcmp(hrtf, "on") ? "on" : !strcmp(hrtf, "auto") ? "auto" : "off";
}

static int config_audio_reverb_older(void)
{
	return config_setting_kind("audio.reverb") >= 0 && config_boolean("audio.reverb");
}

const char *config_audio_hrtf(void)
{
	int level = config_audio_spatial_set();

	return level >= 0 ? config_audio_spatial_levels[level].hrtf : config_audio_hrtf_older();
}

int config_audio_reverb(void)
{
	int level = config_audio_spatial_set();

	return level >= 0 ? config_audio_spatial_levels[level].reverb : config_audio_reverb_older();
}

const char *config_audio_spatial_word(void)
{
	const char *hrtf = config_audio_hrtf();
	int reverb = config_audio_reverb(), index;

	if (config_setting_kind("audio.spatial") < 0)
		return NULL;
	for (index = 0; index < NUMBER_OF_AUDIO_SPATIAL_LEVELS; index++)
	{
		if (!strcmp(hrtf, config_audio_spatial_levels[index].hrtf) && reverb == config_audio_spatial_levels[index].reverb)
			return config_audio_spatial_levels[index].word;
	}
	/* (an older file's "auto" without the reverb: no word of its own, kept
	as it is until 3D AUDIO is picked) */
	return "custom";
}

int config_audio_spatial_choose(const char *word)
{
	int level = config_audio_spatial_level(word);

	if (level < 0 || config_setting_kind("audio.spatial") < 0 || !config_write("audio.spatial", config_audio_spatial_levels[level].word))
		return 0;
	/* (the older lines commented out where they are, nothing added: the
	choice decides from now on) */
	config_reset("audio.hrtf");
	config_reset("audio.reverb");
	return 1;
}

void config_audio_spatial_reset(void)
{
	config_reset("audio.spatial");
	config_reset("audio.hrtf");
	config_reset("audio.reverb");
}

/* ---------- FRAME RATE: smooth motion follows display.max_fps once it is
set; an older file's display.interpolation (nothing written for it) while
it isn't */

int config_interpolation(void)
{
	long index = config_setting_index("display.max_fps");
	int chosen = 0;

#ifndef HALO_XBOX_CONSOLE
	/* (HALO_INTERPOLATION over both, as before: the tools' runs) */
	if (config_getenv("HALO_INTERPOLATION"))
		return config_boolean("display.interpolation");
#endif
	/* (set: in the file or the environment, or written this run, as its
	row does, and not reset since. An older file's rate beside
	display.interpolation false draws as it did until the player answers
	the new defaults' question about it, config_frame_rate_pending) */
	if (index >= 0 && config_setting_kind("display.max_fps") >= 0)
	{
		config_value("display.max_fps", _config_integer);
		pthread_mutex_lock(&config_lock);
		chosen = config_touched[index] > 0 || (!config_touched[index] && config_given[index]);
		if (config_frame_rate_pending && !config_touched[index])
			chosen = 0;
		pthread_mutex_unlock(&config_lock);
#ifndef HALO_XBOX_CONSOLE
		/* (HALO_MAX_FPS: its rate, as before) */
		if (config_getenv("HALO_MAX_FPS"))
			chosen = 1;
#endif
	}
	if (chosen)
		return config_integer("display.max_fps") != 30;
	return config_boolean("display.interpolation");
}

/* an older file's display.interpolation false, which would still count
once display.max_fps is reset: its line commented out where it is, so that
the player's FRAME RATE (or its default) decides from now on */
static void config_interpolation_retire(void)
{
	if (config_setting_kind("display.interpolation") >= 0 && !config_boolean("display.interpolation"))
		config_reset("display.interpolation");
}

int config_frame_rate_choose(const char *value)
{
	if (!config_write("display.max_fps", value))
		return 0;
	config_interpolation_retire();
	return 1;
}

void config_frame_rate_reset(void)
{
	config_reset("display.max_fps");
	config_interpolation_retire();
}

/* ---------- the V-SYNC row: display.vsync and tuning.present_mode as one
setting, read from the two (nothing written for it) */

const char *config_vsync_shown(void)
{
	if (config_setting_kind("display.vsync") < 0)
		return NULL;
	if (!config_boolean("display.vsync"))
		return "off";
	/* (adaptive does nothing without V-Sync, and only where the build has it) */
	if (config_setting_kind("tuning.present_mode") >= 0 && !strcmp(config_string("tuning.present_mode"), "adaptive"))
		return "adaptive";
	return "on";
}

int config_vsync_choose(const char *level)
{
	int adaptive = !SDL_strncasecmp(level, "adaptive", 9), off = !SDL_strncasecmp(level, "off", 4);
	int present = config_setting_kind("tuning.present_mode") >= 0;

	if (!config_vsync_shown() || (adaptive && !present) || (!adaptive && !off && SDL_strncasecmp(level, "on", 3)))
		return 0;
	/* (Off leaves tuning.present_mode as it is: it does nothing then) */
	if (!config_write("display.vsync", off ? "false" : "true"))
		return 0;
	if (!off && present && (strcmp(config_string("tuning.present_mode"), "adaptive") == 0) != adaptive)
		return config_write("tuning.present_mode", adaptive ? "adaptive" : "vblank");
	return 1;
}

int config_hdr_choose(const char *level)
{
	int index;

	if (!config_hdr_shown())
		return 0;
	for (index = 0; index < 3 && SDL_strncasecmp(config_hdr_levels[index], level,
		strlen(config_hdr_levels[index]) + 1); index++)
	{
	}
	if (index == 3)
		return 0;
	/* (Off leaves display.hdr_output as it is: it does nothing then) */
	if (!config_write("display.hdr", index ? "true" : "false"))
		return 0;
	if (index == 2 || (index == 1 && config_boolean("display.hdr_output")))
		return config_write("display.hdr_output", index == 2 ? "true" : "false");
	return 1;
}

#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_XBOX360_CONSOLE)
/* ---------- the console's setting command (source/main/console.c's
CONSOLE_SETTING_COMMAND, the same gate less the dedicated server's, whose
file tools/test_port_config.py checks it refuses the game's settings in)

"setting <key>" says a setting's value, "setting <key> <value>" sets it as
config.toml would (the same words, and the [tuning] knobs held in range by
config_tuning_apply, which logs it) and writes it there, and "setting" with
nothing or the start of a key lists the settings. A network game's holds
stay: they are made where the settings are read (render.c's render_tuning,
particles.c, object_lights.c), and the command says so. */

/* what a network game holds, for the settings it holds where they could
hide or show a player (docs/settings.md, "Tuning") */
static const struct
{
	const char *name;
	const char *held;
} config_network_holds[] =
{
	{ "tuning.preset", "A network game keeps its knobs from hiding players." },
	{ "display.particle_limit", "A network game keeps at least 1024 particles." },
	{ "display.dynamic_light_limit", "A network game keeps at least 8 lights." },
	{ "display.specular_light_limit", "A network game keeps at least 2 lights with shine." },
	{ "tuning.particle_thinning", "A network game thins only past 1024 particles." },
	{ "tuning.effects", "A network game still draws the grass, rain and snow." },
	{ "tuning.object_cull_pixels", "A network game leaves out only debris." },
};

#define NUMBER_OF_NETWORK_HOLDS (sizeof(config_network_holds) / sizeof(config_network_holds[0]))

/* whether two words are the same in any case */
static int config_console_same(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
	{
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	}
	return *a == *b;
}

/* whether a setting's value is not shown (a token or a password) */
static int config_value_hidden(const char *name)
{
	size_t length = strlen(name);

	return (length > 6 && !strcmp(name + length - 6, "_token")) ||
		(length > 9 && !strcmp(name + length - 9, "_password"));
}

/* a setting's value as config.toml has it ("true", 60, "xbox" in quotes) */
static void config_console_value(const char *name, char *text, size_t size)
{
	char value[300];

	if (!config_text(name, value, sizeof(value)))
		value[0] = '\0';
	if (config_value_hidden(name) && value[0])
		snprintf(text, size, "(hidden)");
	else if (config_setting_kind(name) == CONFIG_KIND_STRING)
		snprintf(text, size, "\"%s\"", value);
	else
		snprintf(text, size, "%s", value);
}

/* a word setting's words, "a", "b" or "c" (empty for any text) */
static void config_console_words(const char *name, char *text, size_t size)
{
	size_t word_index;

	text[0] = '\0';
	for (word_index = 0; word_index < NUMBER_OF_CONFIG_WORDS; word_index++)
	{
		const char *const *words = config_words[word_index].words;
		size_t word;

		if (strcmp(config_words[word_index].name, name) || !config_words[word_index].otherwise)
			continue;
		for (word = 0; words[word]; word++)
		{
			size_t length = strlen(text);

			snprintf(text + length, size - length, "%s\"%s\"", !word ? "" : !words[word + 1] ? " or " : ", ",
				words[word]);
		}
		return;
	}
}

/* value as one of a word setting's words (in its case, an older word as
its new one: config_check_words): 1 when it is one, or the setting takes
any text */
static int config_console_word(const char *name, const char *value, char *word, size_t size)
{
	size_t word_index, old;

	snprintf(word, size, "%s", value);
	for (old = 0; old < NUMBER_OF_CONFIG_OLD_WORDS; old++)
	{
		if (!strcmp(config_old_words[old].name, name) && config_console_same(value, config_old_words[old].old_word))
		{
			snprintf(word, size, "%s", config_old_words[old].word);
			break;
		}
	}
	for (word_index = 0; word_index < NUMBER_OF_CONFIG_WORDS; word_index++)
	{
		const char *const *words = config_words[word_index].words;
		size_t index;

		if (strcmp(config_words[word_index].name, name))
			continue;
		for (index = 0; words[index]; index++)
		{
			if (config_console_same(word, words[index]))
			{
				snprintf(word, size, "%s", words[index]);
				return 1;
			}
		}
		/* (one whose reader takes other text too: display.hud_safe_zone's
		two numbers) */
		return !config_words[word_index].otherwise;
	}
	return 1;
}

void config_console_command(const char *arguments, int network_game, void (*say)(int kind, const char *text))
{
	char key[128], value[300], text[600], shown[320];
	const char *name, *end;
	size_t length;
	int index, kind, count = 0;

	while (*arguments == ' ')
		arguments++;
	for (end = arguments; *end && *end != ' '; end++)
	{
	}
	length = (size_t)(end - arguments);
	if (length >= sizeof(key))
	{
		say(CONFIG_SAY_ERROR, "setting: no setting has a name that long");
		return;
	}
	memcpy(key, arguments, length);
	key[length] = '\0';
	while (*end == ' ')
		end++;
	/* (a value in quotes, as config.toml writes one, without them) */
	snprintf(value, sizeof(value), "%s", end);
	length = strlen(value);
	while (length && value[length - 1] == ' ')
		value[--length] = '\0';
	if (length >= 2 && (value[0] == '"' || value[0] == '\'') && value[length - 1] == value[0])
	{
		memmove(value, value + 1, length - 2);
		value[length - 2] = '\0';
	}
	kind = key[0] ? config_setting_kind(key) : -1;
	if (kind < 0)
	{
		/* (none by that name: those whose names start with it) */
		for (index = 0; (name = config_setting_name(index)) != NULL; index++)
		{
			if (!name[0] || strncmp(name, key, strlen(key)))
				continue;
			config_console_value(name, shown, sizeof(shown));
			snprintf(text, sizeof(text), "%s = %s", name, shown);
			say(CONFIG_SAY_OUTPUT, text);
			count++;
		}
		if (!count)
		{
			snprintf(text, sizeof(text), "setting: no setting is named %s", key);
			say(CONFIG_SAY_ERROR, text);
			return;
		}
		snprintf(text, sizeof(text), "%d setting%s. setting <key> <value> sets one.", count, count == 1 ? "" : "s");
		say(CONFIG_SAY_NOTE, text);
		return;
	}
	if (!*end)
	{
		char fallback[300], words[200];

		config_console_value(key, shown, sizeof(shown));
		snprintf(text, sizeof(text), "%s = %s", key, shown);
		say(CONFIG_SAY_OUTPUT, text);
		config_console_words(key, words, sizeof(words));
		if (config_default(key, fallback, sizeof(fallback)) && !config_value_hidden(key))
		{
			snprintf(text, sizeof(text), "Default: %s%s%s.%s%s", kind == CONFIG_KIND_STRING ? "\"" : "", fallback,
				kind == CONFIG_KIND_STRING ? "\"" : "", words[0] ? " Takes " : "", words);
			if (words[0])
				strcat(text, ".");
			say(CONFIG_SAY_NOTE, text);
		}
		return;
	}
	switch (kind)
	{
	case CONFIG_KIND_BOOLEAN:
	{
		static const char *const yes[] = { "true", "on", "yes", "1" };
		static const char *const no[] = { "false", "off", "no", "0" };
		size_t word;
		int found = -1;

		for (word = 0; word < 4 && found < 0; word++)
		{
			if (config_console_same(value, yes[word]))
				found = 1;
			else if (config_console_same(value, no[word]))
				found = 0;
		}
		if (found < 0)
		{
			snprintf(text, sizeof(text), "setting: %s is true or false", key);
			say(CONFIG_SAY_ERROR, text);
			return;
		}
		snprintf(value, sizeof(value), "%s", found ? "true" : "false");
		break;
	}
	case CONFIG_KIND_INTEGER:
	case CONFIG_KIND_REAL:
	{
		char *after;

		errno = 0;
		if (kind == CONFIG_KIND_INTEGER)
			(void)strtol(value, &after, 10);
		else
			(void)strtod(value, &after);
		if (after == value || *after || errno)
		{
			snprintf(text, sizeof(text), "setting: %s takes %s", key,
				kind == CONFIG_KIND_INTEGER ? "a whole number" : "a number");
			say(CONFIG_SAY_ERROR, text);
			return;
		}
		break;
	}
	default:
	{
		char word[300], words[200];

		if (!config_console_word(key, value, word, sizeof(word)))
		{
			config_console_words(key, words, sizeof(words));
			snprintf(text, sizeof(text), "setting: %s takes %s", key, words);
			say(CONFIG_SAY_ERROR, text);
			return;
		}
		snprintf(value, sizeof(value), "%s", word);
		break;
	}
	}
	if (!config_write(key, value))
	{
		say(CONFIG_SAY_ERROR, "setting: config.toml could not be written (debug.txt says why)");
		return;
	}
	platform_log("settings: the console set %s = %s", key, config_value_hidden(key) ? "(hidden)" : value);
	config_console_value(key, shown, sizeof(shown));
	snprintf(text, sizeof(text), "%s = %s", key, shown);
	say(CONFIG_SAY_OUTPUT, text);
	if (network_game)
	{
		size_t hold;

		for (hold = 0; hold < NUMBER_OF_NETWORK_HOLDS; hold++)
		{
			if (!strcmp(config_network_holds[hold].name, key))
				say(CONFIG_SAY_NOTE, config_network_holds[hold].held);
		}
	}
}
#endif
