/*
H3_WARM.C

A Halo 3 level's reads that would hold up a frame of play, made ahead of it
(h3_warm.h).

The HUD: its definitions, its sprites' bitmaps, the score display's parts
and the waypoints' sheet are read from the map at the HUD's first draw. On
an MCC map that is over a second of inflating the bitmaps' pages, in the
first frame the player sees after the loading screen. h3_warm_hud reads
them while the screen still covers the level's first frame: the same reads,
earlier.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "cseries.h"

#include "h3_warm.h"

#include <stdlib.h>

/* ---------- prototypes */

#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
void platform_log(char const *format, ...);
unsigned long long vita_host_time_us(void);
boolean h3_level_direct_loaded(void);
/* (h3_hud.c, h3_hud_scoreboard.c, h3_hud_waypoints.c: each one's read, as its first draw makes it) */
void h3_hud_read(void);
void h3_hud_scoreboard_read(void);
void h3_hud_waypoints_read(void);
#endif

/* ---------- public code */

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

/* (the Vita and the null build: Halo 3 levels are the desktop's) */
void h3_warm_hud(void) {}

#else

void h3_warm_hud(void)
{
	char const *setting = getenv("HALO_H3_WARM");
	unsigned long long began;

	if ((setting && *setting && !atoi(setting)) || !h3_level_direct_loaded())
		return;
	began = vita_host_time_us();
	h3_hud_read();
	h3_hud_scoreboard_read();
	h3_hud_waypoints_read();
	platform_log("h3 warm: the HUD read under the loading screen in %.0f ms", (double)(vita_host_time_us() - began) / 1e3);
}

#endif
