/*
PORT_CONFIG.H

The native ports' settings, read from config.toml (port_config.c): next to
the executable on the desktop, in the data folder (the one holding maps/)
on Android, beside default.xbe (D:\) on the original Xbox. A missing file
is written with the defaults, commented out, so that a setting the player
has not chosen follows the version's default (a file from before that is
updated once). Each setting can also be set for one run with its HALO_*
environment variable, which wins over the file (the tools and the Android
app pass settings that way; the console has none).

Settings are named "section.key", as in the file: "display.vsync".
*/

#ifndef PORT_CONFIG_H
#define PORT_CONFIG_H

#include <stddef.h>

int config_boolean(const char *name);
/* whether config.toml has been read (the settings above read it first) */
int config_loaded_yet(void);
/* this run reads the settings and writes none: a missing config.toml is not
made, nor an old one completed, and config_write changes nothing on the
disk (the dedicated server's --version, cmd and token, which only print or
ask the running server: server_platform.c) */
void config_read_only(void);
long config_integer(const char *name);
double config_real(const char *name);
/* never NULL; "" when unset */
const char *config_string(const char *name);
/* (Halo 2 and Halo 3 modes) the setting whose keys are in force for one of
[controls]' actions in a game (0 Halo, 2 Halo 2, 3 Halo 3): the game's own
table's ("controls_halo2.jump" for "controls.jump") when it names any, else
[controls]' own */
const char *config_game_binding(int game, const char *setting);
/* sets a setting from its value as text ("true", "60", "1.5", "all"), and
writes it into config.toml (only its line changes); 1 on success */
int config_write(const char *name, const char *value);
/* called after display.renderer is written, whatever its value (the game's
renderer record, sdl_platform.c); NULL in builds without one */
extern void (*config_renderer_written)(void);
/* (Windows: whether the GPU Direct3D starts on is NVIDIA's, d3d8_bgfx.inl;
NULL in builds without one) */
extern int (*config_renderer_nvidia)(void);
/* display.renderer as it draws: "d3d11" on an NVIDIA card while the setting
follows the default "d3d12" and display.vulkan_blocklist is on (#4712),
otherwise its value. The RENDERER row shows this, and a pick of "d3d12"
there is written, so it is chosen */
const char *config_renderer_shown(void);
int config_write_boolean(const char *name, int value);
/* sets a setting for this run only, as its environment variable does
(config.toml is not changed); 1 on success */
int config_set(const char *name, const char *value);
/* a title's value for a setting this session (title_overrides.c): read in
place of the player's until config_override_clear, never written to
config.toml, and the player's own value (written by config_write meanwhile
or not) back once it is cleared. note is what the setting's row says while
it stands (kept, not copied). 1 on success */
int config_override(const char *name, const char *value, const char *note);
void config_override_clear(const char *name);
/* the note of a setting's override while one stands ("" with none given),
else NULL */
const char *config_override_note(const char *name);
/* a setting's value as text ("true", "60", "1.5", "all"); 0 if there is no
such setting */
int config_text(const char *name, char *text, size_t size);
/* the folder config.toml is in, with its separator */
void config_folder(char *path, size_t size);
/* a whole file (a UTF-8 path), NUL terminated, or NULL; free() it (the Android
guest has no SDL_LoadFile) */
char *config_file_read(const char *path, size_t *size);
/* whether config.toml (as a value, not commented out) or the environment
gives a setting its value, rather than its default */
int config_chosen(const char *name);
/* a setting's default, as text; 0 if there is no such setting */
int config_default(const char *name, char *text, size_t size);
/* in a packaged install (platform_packaged), where update.auto is off: the
value config.toml or HALO_UPDATE_AUTO gave it, whether the game still looks
for a new version to say so (updater.c) */
int config_packaged_update_check(void);
/* The settings an existing config.toml has that a new version's defaults
would change (display.anti_aliasing, display.shadow_resolution,
display.menus, audio.buffer_frames on Android), until the player is asked:
the count, and in text one line a change, in words. They keep their old
values meanwhile, and the file is left as it is. A new file has the new
defaults and none pending; so has the dedicated server. */
int config_new_defaults_pending(char *text, size_t size);
/* the player's answer, once: 1 to follow the new defaults (a value an older
version wrote beside the commented one is taken out), 0 to keep the old
values, written into config.toml so that they stay. Either way
game.defaults_answered is written, so the question does not come again */
void config_new_defaults_answer(int use_new);
/* a setting the question would list that follows the default (commented
out, or not there) made to follow the new default without asking, when
nothing changes for the player: its commented line written at the new
default. 1 if it was pending */
int config_new_default_follow(const char *name);
/* whether display.menus names Gearbox's retired menus ("gearbox" or "pc"),
which are the Xbox's now, the player not yet told */
int config_menus_retired_pending(void);
/* the player was told: display.menus written as "xbox" */
void config_menus_retired_seen(void);
/* bgfx is display.renderer's default (0.9.3): on the 64-bit builds that
have it (Windows, Mac, Linux, FreeBSD and Android), and in a bgfx tester
build (tools/version.py). OpenGL (OpenGL ES on the phone) is one choice away
and the last fallback. The 32-bit builds keep OpenGL */
#if defined(HALO_BGFX) && (defined(HALO_64BIT) || defined(HALO_BGFX_TESTER)) && !defined(HALO_BGFX_DEFAULT)
#define HALO_BGFX_DEFAULT
#endif
/* on Windows that default is Direct3D 12 (display.renderer = "d3d12", 0.9.3):
Direct3D 11 draws the world black on some GPUs (game issue #2205), and
Vulkan is missing or bad on others. "bgfx" there is Vulkan, chosen on the
RENDERER row. tools/test_port_config.py defines it on its own to check a
Windows build's defaults */
#if defined(HALO_BGFX_DEFAULT) && defined(_WIN32) && !defined(HALO_BGFX_D3D12_DEFAULT)
#define HALO_BGFX_D3D12_DEFAULT
#endif
/* the Mac's one question about Metal (#2028): 0.9.1's setup screen offered
it as METAL, with no testing mark, so players who chose it are still on
display.renderer = "bgfx". They are asked once whether to go back to
OpenGL; display.metal_asked keeps the answer, so it is never asked again.
A build with Metal as its default (HALO_BGFX_DEFAULT) never asks */
#if defined(HALO_BGFX) && defined(__APPLE__) && !defined(HALO_IOS) && !defined(HALO_ANDROID) && \
	!defined(HALO_BGFX_DEFAULT) && !defined(HALO_METAL_ASK)
#define HALO_METAL_ASK
#endif
#ifdef HALO_METAL_ASK
/* whether to ask: display.renderer is "bgfx" and display.metal_asked unset */
int config_metal_ask_pending(void);
/* the answer: 1 writes display.renderer = "gl"; either way
display.metal_asked is written */
void config_metal_ask_answer(int use_opengl);
#endif
/* how many times config_write has changed a setting: what keeps one reads
it again when this moves */
unsigned long config_changes(void);

/* ---------- display.preset: one preset for how the game looks and what
it costs to draw ("xbox", "chupathingy", "performance"), port_config.c's
config_presets_apply */

/* what the PRESET row shows: the preset's word, or "custom" when a setting
it sets has another value than the preset gives it (the player's own);
NULL on a build without display.preset */
const char *config_preset_shown(void);
/* the settings a preset sets on this build, in order: NULL past the last */
const char *config_preset_setting(int index);
/* the preset chosen: display.preset written, and each setting it sets
back to following it (config_reset). Whether it was written */
int config_preset_choose(const char *preset);

/* ---------- display.lighting: the lighting's level ("xbox", "enhanced",
"max"), port_config.c's config_lighting_apply */

/* what the LIGHTING row shows: the level's word, or "custom" when a setting
it sets has another value than the level gives it; NULL on a build without
display.lighting */
const char *config_lighting_shown(void);
/* the settings the level sets, in order: "" for one that is not this
build's, NULL past the last */
const char *config_lighting_knob(int index);
/* the level chosen: display.lighting written, and each setting it sets
back to following it (config_reset). Whether it was written */
int config_lighting_choose(const char *level);

/* ---------- display.mode and display.window_size, as the window takes
them: while one is empty (or not one of its values), what an older file's
or the environment's display.fullscreen or display.window_scale gives
(both still read, nothing written) */

/* "fullscreen", "borderless" or "windowed" */
const char *config_display_mode(void);
/* "<width>x<height>", 640x480 or more */
void config_window_size(char *text, size_t size);

/* ---------- display.opensauce_effects: whether an OpenSauce map's look
(its post-processing, its shader extensions) is drawn, on every renderer.
Its own value once set; while it isn't, false if an older file or the
environment has display.opensauce_post_processing or
display.opensauce_shaders false (both still read, nothing written) */
int config_opensauce_effects(void);

/* ---------- MAP DOWNLOADS: whether a playlist's missing maps are
downloaded ("ask", "always" or "never"): network.map_downloads's, as a
missing map's are, once it is set. While it isn't, an older file's
network.playlist_downloads (read, never written), as before; while both
are set, the stricter of the two (never, ask, always); and
HALO_NET_PLAYLIST_DOWNLOADS, over both */
const char *config_playlist_downloads(void);
/* MAP DOWNLOADS chosen (its rows, the launcher's DOWNLOADS, either offer's
Don't ask again): network.map_downloads written, and an older file's
network.playlist_downloads commented out where it is (nothing added), so
the choice decides for playlists from now on. Whether it was written */
int config_map_downloads_choose(const char *word);
/* MAP DOWNLOADS back to its default, the older one commented out too */
void config_map_downloads_reset(void);

/* ---------- how the game starts, with more than one way to play (the
setup screen's Play, launcher.c): launcher.mode, "ask" or the mode to
start in. While it isn't set, an older file's launcher.mode_choice and
launcher.default_mode (read, never written) decide, as before. While
HALO_LAUNCHER_MODE isn't set, their environment variables each decide
their own part over launcher.mode: HALO_LAUNCHER_MODE_CHOICE whether it
asks, HALO_LAUNCHER_DEFAULT_MODE the mode it names */

/* whether the setup screen asks each time */
int config_launcher_mode_asks(void);
/* the mode to start in without asking, as written ("" for none: the pack
whose menus game.pack_menus names, else vanilla): launcher.mode's, or
while it asks, an older file's launcher.default_mode, which Steam Deck
Game Mode plays and Play shows first */
const char *config_launcher_mode_named(void);
/* whether the player answered how to start (launcher.mode set, or an
older file's launcher.mode_choice) */
int config_launcher_mode_answered(void);
/* whether the player chose "ask each time" (launcher.mode written "ask"),
not only left it at its default */
int config_launcher_mode_asks_chosen(void);
/* a choice made ("ask", or a mode's id): launcher.mode written, and an
older file's launcher.mode_choice commented out where it is (nothing
added); and with a mode, its launcher.default_mode too. Whether it was
written */
int config_launcher_mode_choose(const char *mode);

/* ---------- 3D AUDIO (the settings rows, the pages' Audio Setup, the
mixer: dsound_sdl.c): audio.spatial, "headphones" (the HRTF and the reverb, the
Xbox's), "reverb", "auto" (headphones on an output named so, else reverb),
"off", or "hrtf" (the HRTF alone). While it isn't set, an older file's
audio.hrtf and audio.reverb (read, never written) decide, as before; and
their environment variables, over audio.spatial, while HALO_AUDIO_SPATIAL isn't set */

/* the HRTF in effect: "on", "off" or "auto" */
const char *config_audio_hrtf(void);
/* whether the reverb plays */
int config_audio_reverb(void);
/* the row's word for what is in effect: one of audio.spatial's, or "custom"
for an older file's HRTF "auto" without the reverb; NULL where the build
hasn't the setting */
const char *config_audio_spatial_word(void);
/* 3D AUDIO picked: audio.spatial written, and an older file's audio.hrtf and
audio.reverb commented out where they are (nothing added). Whether it was
written */
int config_audio_spatial_choose(const char *word);
/* 3D AUDIO back to its default, the older two commented out too */
void config_audio_spatial_reset(void);

/* ---------- the HDR row: display.hdr and display.hdr_output read as one
("off", "tone_mapped", "hdr_display"); both stay in config.toml */

/* what the HDR row shows: "off" without display.hdr, "hdr_display" with
display.hdr_output too, else "tone_mapped"; NULL on a build without them */
const char *config_hdr_shown(void);
/* the level chosen: display.hdr written, and display.hdr_output where the
level needs it changed. Whether it was written */
int config_hdr_choose(const char *level);

/* ---------- FRAME RATE: whether the frames between the 30 Hz ticks are
drawn (smooth motion). display.max_fps decides once it is set: 30 is the
Xbox's own frames, any other smooth. While it isn't, an older file's
display.interpolation (read, never written) does, as before; and
HALO_INTERPOLATION, over both */
int config_interpolation(void);
/* FRAME RATE picked: display.max_fps written, and an older file's
display.interpolation false commented out where it is (nothing added), so
the pick decides from now on. Whether it was written */
int config_frame_rate_choose(const char *value);
/* FRAME RATE back to its default: display.max_fps reset, and an older
file's display.interpolation false commented out the same way */
void config_frame_rate_reset(void);

/* ---------- the V-SYNC row: display.vsync and tuning.present_mode read as
one ("off", "on", "adaptive"); both stay in config.toml. "adaptive" only
on a build with tuning.present_mode */

/* what the V-SYNC row shows: "off" without display.vsync, "adaptive" with
tuning.present_mode "adaptive", else "on"; NULL on a build without it */
const char *config_vsync_shown(void);
/* the level chosen: display.vsync written, and tuning.present_mode where
the level needs it changed. Whether it was written */
int config_vsync_choose(const char *level);

/* ---------- [tuning]: knobs that change only what is drawn
(port_config.c's config_tuning_apply), which Performance sets */

/* every knob's value in one short line, the same in the log, the crash
reports and Send my logs: "preset=performance lights=8(preset) particles=512(hand)
present=vblank ...", a value followed by where it came from when that is not
the default: (preset), (hand), (clamped) or (invalid). Its length */
int config_tuning_summary(char *text, size_t size);
/* the log's "tuning: at=<where> <summary>" line (at=map at each map's start) */
void config_tuning_log(const char *where);
/* the knobs' settings in order ("display.particle_limit", ...): NULL past
the last, "" for one that is not this build's */
const char *config_tuning_knob(int index);
/* the value a preset ("performance") gives a knob, as text: NULL for none
(it keeps its default, or the look's) */
const char *config_tuning_preset_value(const char *preset, const char *name);

/* ---------- the preset's look ("chupathingy", "xbox"; Performance keeps
the build's own), port_config.c's config_look_apply */

/* the look and its settings, as the log says them: "look=xbox
shadows=128(look) doors_block_light=false(look) ...", a value followed by
where it came from when that is not the default: (look), (hand) or
(tuning). Its length (0 on a build without display.preset) */
int config_look_summary(char *text, size_t size);
/* the log's "look: at=<where> <summary>" line (at=map at each map's start) */
void config_look_log(const char *where);
/* the look's value for a setting now, as text: NULL where the look leaves
the setting's own default */
const char *config_look_value(const char *name);

/* ---------- every setting, for the setup screen's Settings (launcher.c) */

enum
{
	CONFIG_KIND_BOOLEAN,
	CONFIG_KIND_INTEGER,
	CONFIG_KIND_REAL,
	CONFIG_KIND_STRING,
};

/* the table's setting at index, in its order: NULL past the end, "" for one
that is not this build's */
const char *config_setting_name(int index);
/* the file's section at index, in the file's order ("display", "tuning",
...): NULL past the last */
const char *config_section_name(int index);
/* whether a setting of this build is an older one a newer setting took the
place of (read for older files, never written in a new one) */
int config_setting_retired(const char *name);
/* a setting's kind (CONFIG_KIND_*), -1 for none of this build's */
int config_setting_kind(const char *name);
/* the words a setting takes (display.mode's "windowed", ...), as config.toml
is checked against them: the one at index, NULL past the last or for a
setting that takes any text */
const char *config_setting_word(const char *name, int index);
/* a setting back to its default: its line in config.toml commented out, so
that it follows the version's default again; 1 on success */
int config_reset(const char *name);

/* ---------- the console's setting command (source/main/console.c) */

/* what a line the command says is: plain output, a note, a refusal */
enum
{
	CONFIG_SAY_OUTPUT,
	CONFIG_SAY_NOTE,
	CONFIG_SAY_ERROR,
};

/* "setting <key> [<value>]", arguments being what follows the word: with
a value, the setting set as config.toml would set it and written there,
then said; without one, said with its default; with nothing, or a key's
start, the settings whose names start so listed. A key that is none is
refused in a plain line. network_game: a network game is on, whose holds
the command says of a setting it holds. Each line goes to say */
void config_console_command(const char *arguments, int network_game, void (*say)(int kind, const char *text));

#endif
