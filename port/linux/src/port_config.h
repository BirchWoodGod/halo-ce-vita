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
long config_integer(const char *name);
double config_real(const char *name);
/* never NULL; "" when unset */
const char *config_string(const char *name);
/* sets a setting from its value as text ("true", "60", "1.5", "all"), and
writes it into config.toml (only its line changes); 1 on success */
int config_write(const char *name, const char *value);
/* called after display.renderer is written, whatever its value (the game's
renderer record, sdl_platform.c); NULL in builds without one */
extern void (*config_renderer_written)(void);
int config_write_boolean(const char *name, int value);
/* sets a setting for this run only, as its environment variable does
(config.toml is not changed); 1 on success */
int config_set(const char *name, const char *value);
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
/* a setting's kind (CONFIG_KIND_*), -1 for none of this build's */
int config_setting_kind(const char *name);
/* the words a setting takes (display.mode's "windowed", ...), as config.toml
is checked against them: the one at index, NULL past the last or for a
setting that takes any text */
const char *config_setting_word(const char *name, int index);
/* a setting back to its default: its line in config.toml commented out, so
that it follows the version's default again; 1 on success */
int config_reset(const char *name);

#endif
