/*
TITLE_OVERRIDES.H

Settings a title (titles.h's: Halo 1, Project Ark's Halo 2 and 3, Stubbs,
Shadowrun), or content played in it (SPV3, OpenSauce maps), needs different
on a platform or renderer for it to work there, in one table
(title_overrides.c) rather than in checks spread through the renderers.
Each entry names its title and content, the platforms and renderers it is
for, a setting and the value it gets.

An entry's value stands for this session only (port_config.c's
config_override): nothing is written to config.toml, the Settings row shows
the value in effect and can't be changed meanwhile, with a short note why,
and the player's own value is back as soon as the title is left. One line
in the log each time an entry starts or stops applying.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef TITLE_OVERRIDES_H
#define TITLE_OVERRIDES_H

/* the content played in a title (title_overrides_content_now) */
enum
{
	/* SPV3 mode (spv3_mode.h) */
	TITLE_CONTENT_SPV3 = 1 << 0,
	/* a map with OpenSauce's header open, in any mode (opensauce.h) */
	TITLE_CONTENT_OPENSAUCE = 1 << 1,
};

/* the platforms */
enum
{
	TITLE_PLATFORM_WINDOWS = 1 << 0,
	TITLE_PLATFORM_LINUX = 1 << 1,
	TITLE_PLATFORM_MACOS = 1 << 2,
	TITLE_PLATFORM_ANDROID = 1 << 3,
	TITLE_PLATFORM_FREEBSD = 1 << 4,
	TITLE_PLATFORM_ANY = 0xff,
};

/* the renderers: bgfx's backends, and the game's own OpenGL and Vulkan */
enum
{
	TITLE_RENDERER_METAL = 1 << 0,
	TITLE_RENDERER_VULKAN = 1 << 1,
	TITLE_RENDERER_D3D11 = 1 << 2,
	TITLE_RENDERER_D3D12 = 1 << 3,
	/* bgfx's own OpenGL ("bgfx-gl") */
	TITLE_RENDERER_BGFX_GL = 1 << 4,
	/* the game's OpenGL path (display.renderer "gl") */
	TITLE_RENDERER_OPENGL = 1 << 5,
	/* the Android app's own Vulkan (display.renderer "vulkan" there) */
	TITLE_RENDERER_NATIVE_VULKAN = 1 << 6,
	TITLE_RENDERER_ANY = 0xff,
};

/* the platform this build is for (a TITLE_PLATFORM_*) */
#if defined(HALO_ANDROID) || defined(__ANDROID__)
#define TITLE_PLATFORM_NOW TITLE_PLATFORM_ANDROID
#elif defined(_WIN32)
#define TITLE_PLATFORM_NOW TITLE_PLATFORM_WINDOWS
#elif defined(__APPLE__)
#define TITLE_PLATFORM_NOW TITLE_PLATFORM_MACOS
#elif defined(__FreeBSD__)
#define TITLE_PLATFORM_NOW TITLE_PLATFORM_FREEBSD
#else
#define TITLE_PLATFORM_NOW TITLE_PLATFORM_LINUX
#endif

struct title_override
{
	/* the title it is for (titles.h's TITLE_*, title_current); TITLE_UNKNOWN
	(0) for every title */
	int title;
	/* the content it is for, any of it (TITLE_CONTENT_*); 0 for any */
	unsigned content;
	unsigned platforms;
	unsigned renderers;
	/* the setting, and its value for the session */
	const char *key;
	const char *value;
	/* what the row's note says the value is ("OFF") */
	const char *shown;
	/* why, for the log */
	const char *reason;
	/* whether it is needed now, beyond the title (NULL: always) */
	int (*needed)(void);
};

/* the renderer's TITLE_RENDERER_* from its word (d3d8_gl.c's
xgpu_renderer_word: "metal", "vulkan", "d3d11", "d3d12", "bgfx-gl",
"opengl", "native-vulkan"); 0 for none known */
unsigned title_renderer_of_word(const char *word);

/* the table's entries, in order: NULL past the last */
const struct title_override *title_override_at(int index);

/* whether an entry is for title (titles.h's), content (TITLE_CONTENT_*),
platform (a TITLE_PLATFORM_*) and renderer (a TITLE_RENDERER_*), its
needed() aside */
int title_override_matches(const struct title_override *entry, int title, unsigned content, unsigned platform,
	unsigned renderer);

/* the content played now (TITLE_CONTENT_*): the game's (map_kind.c); the
title is titles.h's title_current */
unsigned title_overrides_content_now(void);

/* each frame, between frames (d3d8_gl.c's halo_screen_commit): the entries
for what is played now on renderer (its word, as above) put in place, and
those that no longer are taken away */
void title_overrides_update(const char *renderer);

#endif
