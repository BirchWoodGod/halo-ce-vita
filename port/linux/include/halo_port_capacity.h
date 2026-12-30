/*
HALO_PORT_CAPACITY.H

Memory capacity of the native builds (Windows, Linux, Android), sized for the
session limits in halo_port_limits.h, which includes this file. The Xbox
sizes are given in parentheses below.

Every machine in a session must be built with the same values: the
distributed netcode names objects and players by their datum index, the
same on every machine (port/linux/game/network_objects.c tracks
MAXIMUM_TRACKED_OBJECTS = HALO_PORT_MAXIMUM_OBJECTS_PER_MAP objects, and a
client's own objects take the upper half of the object array).
*/

#ifndef __HALO_PORT_CAPACITY_H
#define __HALO_PORT_CAPACITY_H

/* a console's memory class (HALO_CONSOLE_MEMORY_EXTRAS: the sizes below
that a console above its baseline raises) */
#include "halo_console_memory.h"

/* ---------- game state

The Xbox game state is 0x345000 bytes at 0x80061000 and ends where the tag
cache begins (0x803A6000). Cache files are linked to that tag cache address,
so the game state cannot grow in place. The native builds put a 16 MB game
state above the tag cache (which ends at 0x819A6000), inside the Xbox memory
window (0x80000000 up, port/linux/src/platform.h) and below everything
the window hands out top-down (texture and sound caches, Direct3D resources).

The CPU part holds about 17.2 MB of pools at the sizes below (the Xbox pools
fill 3,165,260 of its 0x305000 bytes); the GPU part holds only the decal
vertices, as on the Xbox. A change to a pool's size changes the game state's
layout: saved games of builds before it no longer load. */

#ifdef HALO_XBOX_CONSOLE
/* the console (port/xbox) keeps the Xbox's game state and pools: its 64 MB
hold no more */

#if defined(HALO_CONSOLE_PLAYERS) && HALO_CONSOLE_PLAYERS > 16
/* a test build of more than 16 players (configure.py --console-players)
keeps the Xbox's game state, in its place and of its size: of what scales
with the players, only the players table is in it (0xD4 bytes a player:
24 players take 1,696 bytes more, 32 players 3,392), and the Xbox's pools
left 948 bytes free.
The room comes from the GPU part, whose decal vertices
(rasterizer_xbox_decals.c's DECAL_VERTEX_CACHE_SIZE) take 0x28000 of its
0x40000: 64 KB of the unused rest goes to the CPU part. Nothing else moves,
and no memory is added. The rest of what scales with the players is
outside the game state (the netcode's arrays and queues: about 170 KB at
24 players, 360 KB at 32; xbox_memory.c's log) */
#define HALO_PORT_GAME_STATE_BASE_ADDRESS 0x80061000
#define HALO_PORT_GAME_STATE_CPU_SIZE 0x315000
#define HALO_PORT_GAME_STATE_GPU_SIZE 0x30000
#else
#define HALO_PORT_GAME_STATE_BASE_ADDRESS 0x80061000
#define HALO_PORT_GAME_STATE_CPU_SIZE 0x305000
#define HALO_PORT_GAME_STATE_GPU_SIZE 0x40000
#endif
#define HALO_PORT_GAME_STATE_SIZE (HALO_PORT_GAME_STATE_CPU_SIZE+HALO_PORT_GAME_STATE_GPU_SIZE)

/* ---------- AI */

#define HALO_PORT_MAXIMUM_ACTORS 256
#define HALO_PORT_MAXIMUM_PROPS 768
#define HALO_PORT_MAXIMUM_SWARMS 32
#define HALO_PORT_MAXIMUM_SWARM_COMPONENTS 256

/* ---------- objects */

#define HALO_PORT_MAXIMUM_OBJECTS_PER_MAP 2048
#define HALO_PORT_OBJECT_MEMORY_POOL_SIZE 0x100000
/* each of the two reference lists of every cluster partition (collideable
objects, noncollideable objects, lights) */
#define HALO_PORT_MAXIMUM_CLUSTER_REFERENCES 2048
#define HALO_PORT_MAXIMUM_RENDERED_OBJECTS 256
#define HALO_PORT_MAXIMUM_CACHED_OBJECT_RENDER_STATES 256
/* objects one explosion can damage */
#define HALO_PORT_MAXIMUM_AREA_OF_EFFECT_OBJECTS 64
/* script object lists, and the object references they all share */
#define HALO_PORT_MAXIMUM_OBJECT_LISTS_PER_MAP 48
#define HALO_PORT_MAXIMUM_LISTED_OBJECTS_PER_MAP 128
/* widgets (light volumes, antennas, flags, glows, lightning) */
#define HALO_PORT_MAXIMUM_WIDGETS 64
#define HALO_PORT_MAXIMUM_LIGHT_VOLUMES 256

/* ---------- effects, particles, lights and sounds */

#define HALO_PORT_MAXIMUM_EFFECTS 256
#define HALO_PORT_MAXIMUM_EFFECT_LOCATIONS 512
#define HALO_PORT_MAXIMUM_PARTICLES 1024
#define HALO_PORT_MAXIMUM_PARTICLE_SYSTEMS 64
#define HALO_PORT_MAXIMUM_SYSTEM_PARTICLES 512
#define HALO_PORT_MAXIMUM_CONTRAILS 256
#define HALO_PORT_MAXIMUM_CONTRAIL_POINTS 1024
#define HALO_PORT_MAXIMUM_LIGHTS_PER_MAP 896
#define HALO_PORT_MAXIMUM_GAME_LOOPING_SOUNDS 1024

#elif defined(HALO_CONSOLE_LIMITS)
/* a desktop build with the console's limits (halo_port_limits.h): the
desktop's game state, the console's objects and effects, so its object
indices are the console's */

#define HALO_PORT_GAME_STATE_BASE_ADDRESS 0x81A00000
#define HALO_PORT_GAME_STATE_CPU_SIZE 0xFC0000
#define HALO_PORT_GAME_STATE_GPU_SIZE 0x40000
#define HALO_PORT_GAME_STATE_SIZE (HALO_PORT_GAME_STATE_CPU_SIZE+HALO_PORT_GAME_STATE_GPU_SIZE)

#define HALO_PORT_MAXIMUM_ACTORS 256
#define HALO_PORT_MAXIMUM_PROPS 768
#define HALO_PORT_MAXIMUM_SWARMS 32
#define HALO_PORT_MAXIMUM_SWARM_COMPONENTS 256
#define HALO_PORT_MAXIMUM_OBJECTS_PER_MAP 2048
#define HALO_PORT_OBJECT_MEMORY_POOL_SIZE 0x100000
#define HALO_PORT_MAXIMUM_CLUSTER_REFERENCES 2048
#define HALO_PORT_MAXIMUM_RENDERED_OBJECTS 256
#define HALO_PORT_MAXIMUM_CACHED_OBJECT_RENDER_STATES 256
#define HALO_PORT_MAXIMUM_AREA_OF_EFFECT_OBJECTS 64
#define HALO_PORT_MAXIMUM_OBJECT_LISTS_PER_MAP 48
#define HALO_PORT_MAXIMUM_LISTED_OBJECTS_PER_MAP 128
#define HALO_PORT_MAXIMUM_WIDGETS 64
#define HALO_PORT_MAXIMUM_LIGHT_VOLUMES 256
#define HALO_PORT_MAXIMUM_EFFECTS 256
#define HALO_PORT_MAXIMUM_EFFECT_LOCATIONS 512
#define HALO_PORT_MAXIMUM_PARTICLES 1024
#define HALO_PORT_MAXIMUM_PARTICLE_SYSTEMS 64
#define HALO_PORT_MAXIMUM_SYSTEM_PARTICLES 512
#define HALO_PORT_MAXIMUM_CONTRAILS 256
#define HALO_PORT_MAXIMUM_CONTRAIL_POINTS 1024
#define HALO_PORT_MAXIMUM_LIGHTS_PER_MAP 896
#define HALO_PORT_MAXIMUM_GAME_LOOPING_SOUNDS 1024

#else
#ifdef HALO_HALO2
/* (Halo 2 mode's game state above its larger tag cache, 0x803A6000 + 64 MB:
port/linux/game/halo2_mode.c; elsewhere the address below) */
unsigned long halo2_mode_game_state_base(unsigned long halo_base);
#define HALO_PORT_GAME_STATE_BASE_ADDRESS (halo2_mode_game_state_base(0x81A00000UL))
#else
#define HALO_PORT_GAME_STATE_BASE_ADDRESS 0x81A00000 /* (0x80061000) */
#endif
#define HALO_PORT_GAME_STATE_CPU_SIZE 0x13C0000 /* (0x305000) */
#define HALO_PORT_GAME_STATE_GPU_SIZE 0x40000 /* (0x40000) */
#define HALO_PORT_GAME_STATE_SIZE (HALO_PORT_GAME_STATE_CPU_SIZE+HALO_PORT_GAME_STATE_GPU_SIZE)

/* ---------- AI

Network co-op adds enemies for its players (port/linux/game/coop_enemies.c):
the actors, and their knowledge of the units about them (props: with many
players, more each), have room for several times a level's own. */

#define HALO_PORT_MAXIMUM_ACTORS 1024 /* (256) */
#define HALO_PORT_MAXIMUM_PROPS 8192 /* (768) */
#define HALO_PORT_MAXIMUM_SWARMS 128 /* (32) */
#define HALO_PORT_MAXIMUM_SWARM_COMPONENTS 1024 /* (256) */

/* ---------- objects */

#define HALO_PORT_MAXIMUM_OBJECTS_PER_MAP 8192 /* (2048) */
#define HALO_PORT_OBJECT_MEMORY_POOL_SIZE 0x800000 /* (0x100000) */
/* each of the two reference lists of every cluster partition (collideable
objects, noncollideable objects, lights) */
#define HALO_PORT_MAXIMUM_CLUSTER_REFERENCES 8192 /* (2048) */
#define HALO_PORT_MAXIMUM_RENDERED_OBJECTS 1024 /* (256) */
#define HALO_PORT_MAXIMUM_CACHED_OBJECT_RENDER_STATES 1024 /* (256) */
/* objects one explosion can damage */
#define HALO_PORT_MAXIMUM_AREA_OF_EFFECT_OBJECTS 256 /* (64) */
/* script object lists, and the object references they all share. The
lists of a tick's scripts are freed after it (object_list_gc): a Halo PC
map whose scripts test (players) in many places a tick took more than the
Xbox's 48 (coldsnap's), and its game halted */
#define HALO_PORT_MAXIMUM_OBJECT_LISTS_PER_MAP 1024 /* (48) */
#define HALO_PORT_MAXIMUM_LISTED_OBJECTS_PER_MAP 8192 /* (128) */
/* widgets (light volumes, antennas, flags, glows, lightning), each made with
its object and kept for its life: an assault rifle's flashlight beam, held or
dropped, and a plasma bolt's light volume; a full pool draws the object
without its widget */
#define HALO_PORT_MAXIMUM_WIDGETS 2048 /* (64) */
#define HALO_PORT_MAXIMUM_LIGHT_VOLUMES 2048 /* (256) */

/* ---------- effects, particles, lights and sounds */

#define HALO_PORT_MAXIMUM_EFFECTS 2048 /* (256) */
#define HALO_PORT_MAXIMUM_EFFECT_LOCATIONS 4096 /* (512) */
#define HALO_PORT_MAXIMUM_PARTICLES 8192 /* (1024) */
/* the frame's sprite, contrail and glow vertices (rasterizer.h: without
this, eight a particle - 65536 here): a Halo 2 particle model is drawn a quad
a triangle, up to 16384 vertices a run, and 03b's busiest frames filled four
such runs and had no room for the contrails after them. Not on the Vita: its
contiguous memory has no 4.5 MB more for the buffer at the renderer's start
(rasterizer.h's eight a particle there, as before) */
#if !defined(HALO_VITA)
#define HALO_PORT_MAXIMUM_DYNAMIC_UNLIT_VERTICES 262144 /* (4096) */
#endif
#define HALO_PORT_MAXIMUM_PARTICLE_SYSTEMS 256 /* (64) */
#define HALO_PORT_MAXIMUM_SYSTEM_PARTICLES 4096 /* (512) */
#define HALO_PORT_MAXIMUM_CONTRAILS 1024 /* (256) */
#define HALO_PORT_MAXIMUM_CONTRAIL_POINTS 8192 /* (1024) */
#define HALO_PORT_MAXIMUM_LIGHTS_PER_MAP 4096 /* (896) */
#define HALO_PORT_MAXIMUM_GAME_LOOPING_SOUNDS 4096 /* (1024) */

#endif /* HALO_XBOX_CONSOLE */

/* ---------- texture cache

The texture cache (cache/xbox_texture_cache.c) holds the pixels of the
bitmaps the renderer draws, in 16 KB pages, and is allocated top-down in
the Xbox memory window (cache/physical_memory_map.c). When a frame's
bitmaps do not fit, the cache cannot load the rest ("YOU GOT STABBED" in
debug.txt) and the surfaces drawn with them show whatever is at their
pixels' addresses. The Xbox's maps fit the Xbox's 22 MB. Halo PC's maps
keep their bump maps in 32 bits a pixel, not the Xbox's 8-bit palettized
ones, and community maps draw many large ones at once: Portent's busiest
frames draw 23 MB, Foundation's 66 MB.

The desktop builds (Linux, macOS and Windows, 32-bit and 64-bit) are not
held to the Xbox's memory. The 32-bit ones' window, and that of the 64-bit
dedicated server, iOS and tvOS, is 512 MB (port/linux/src/platform.h) and
their cache 256 MB, about four times Foundation's busiest frame and more
than bigass_v3's (over 64 MB, DamnationCE's measurement, as OpenCE's
build-145 has it). SPV3's maps draw their art in 32 bits a pixel at 2048
texels and more: from Silent Cartographer's beach a frame draws up to 228
MB, the cache filled ("YOU GOT STABBED") and the bitmaps of one frame
pushed out those of the next, loaded again frame after frame. The 64-bit
desktop clients' window (and the native 64-bit Android build's) is 1 GB
and their cache 448 MB, twice that frame, with the rest the window holds
there (the tag cache, the game state, the sound cache and Direct3D's
resources: about 120 MB on that map) and room to spare. With OpenSauce's
tag window mapped (SPV3, and the other OpenSauce maps) it is 704 MB: the
OpenSauce shader extensions' normal and specular maps, 5.5 MB each for
SPV3's models, came on top of a frame of The Silent Cartographer's or Truth
and Reconciliation's own art, and a frame's bitmaps filled the 448 MB.
Those touched in a frame cannot be let go in it, so a bitmap with no room
left was drawn as its default (the vector normalization cube map behind the
cliffs' bump mapping, a HUD meter), cliffs red and green and the shield
meter gone at random. A cache has at most 32767 blocks (they are counted
in a short: data.c, lruv_cache.c), more than its bitmaps ever are.
A block's pages are taken only as the game writes them (xbox_memory.c), so
a map that fills a fraction of the cache takes no more; on Windows the
window is only reserved and each block is committed as it is allocated,
so the commit charge follows the blocks, not the window. Nothing of the
cache's size reaches the network or the game state.

Android's guest build keeps the development kit's 128 MB window (its
guest image is linked just above it), 82 MB of it above the game state. Besides the
texture cache, Portent and Foundation take about 23 MB of that in a game
(the sound cache and Direct3D's resources), so Android's cache is twice
the Xbox's, 44 MB, and leaves about 15 MB free: Portent's busiest frames
fit, Foundation's (66 MB) do not, and some of its surfaces can show the
wrong pixels there. The native 64-bit Android build has no guest image
and the desktop's window and cache. The Xbox builds (HALO_XBOX_CONSOLE)
keep the Xbox's cache, as does a console that asks for the Xbox's sizes
(HALO_CONSOLE_XBOX_RENDER_SIZES: the Xbox 360's).

The Switch's guest (HALO_ANDROID with HALO_WINDOW_REBASE) is told at start-up
how large a window its host found room for (platform_contiguous_size, up to
256 MB: port/linux/src/platform.h), and the cache is half of it where that is
more than a development kit's 128 MB, as on the desktop, and Android's
otherwise; the tables kept per page of the cache are sized for the largest
(HALO_PORT_TEXTURE_CACHE_MAXIMUM_SIZE). A console that finds room for its
window itself (HALO_CONSOLE_WINDOW_MAXIMUM, the Wii U's 256 MB) has the
same. */

#if (defined(HALO_ANDROID) && !defined(HALO_64BIT) && defined(HALO_WINDOW_REBASE)) || \
	defined(HALO_CONSOLE_WINDOW_MAXIMUM)
extern unsigned long platform_contiguous_size;
#define HALO_PORT_TEXTURE_CACHE_SIZE \
	(platform_contiguous_size > 0x08000000UL ? platform_contiguous_size / 2 : 0x2C00000UL) /* (0x1600000) */
#define HALO_PORT_TEXTURE_CACHE_MAXIMUM_SIZE 0x8000000
/* (the size is known only at start-up: cache/xbox_texture_cache.c) */
#define HALO_PORT_TEXTURE_CACHE_SIZE_VARIES
#elif defined(HALO_ANDROID) && !defined(HALO_64BIT)
#define HALO_PORT_TEXTURE_CACHE_SIZE 0x2C00000 /* (0x1600000) */
#elif defined(HALO_64BIT) && !defined(HALO_SERVER) && !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE) && \
	!defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_IOS) && !defined(HALO_TVOS) && \
	!defined(HALO_CONSOLE_XBOX_RENDER_SIZES) && !defined(HALO_WINDOW_REBASE) && !defined(HALO_WINDOW_TRANSLATED)
/* (the 64-bit desktop clients and Android's, with platform.h's 1 GB window:
the same test) */
#ifdef HALO_CUSTOM_EDITION
/* (704 MB with OpenSauce's tag window mapped, for SPV3 and the other
OpenSauce maps: decided once, as the cache is made, xbox_heap.c) */
unsigned long xbox_heap_texture_cache_size(unsigned long standard, unsigned long opensauce);
int xbox_heap_texture_cache_size_standard(void);
#define HALO_PORT_TEXTURE_CACHE_STANDARD_IF_REFUSED xbox_heap_texture_cache_size_standard()
#define HALO_PORT_TEXTURE_CACHE_SIZE \
	xbox_heap_texture_cache_size(0x1C000000UL, 0x2C000000UL) /* (0x1600000) */
#define HALO_PORT_TEXTURE_CACHE_MAXIMUM_SIZE 0x2C000000
#define HALO_PORT_TEXTURE_CACHE_SIZE_VARIES
#else
#define HALO_PORT_TEXTURE_CACHE_SIZE 0x1C000000 /* (0x1600000) */
#endif
#elif !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_XBOX_RENDER_SIZES)
#define HALO_PORT_TEXTURE_CACHE_SIZE 0x10000000 /* (0x1600000) */
#else
#define HALO_PORT_TEXTURE_CACHE_SIZE 0x1600000 /* (0x1600000) */
#endif
#ifdef HALO_XBOX_CONSOLE
/* the console's cache is HALO_PORT_TEXTURE_CACHE_SIZE on a 64 MB Xbox; one
above that baseline takes more (port/xbox/src/xbox_memory.c: 44 MB on a 128
MB console), up to this */
#define HALO_PORT_TEXTURE_CACHE_MAXIMUM_SIZE 0x4000000
#endif

/* ---------- sound cache

The sound cache holds the samples of the sounds playing and recently
played, in 4 KB pages (cache/xbox_sound_cache.c): the Xbox's 4 MB, 1024
pages. A sound that finds no run of pages free of the ones playing isn't
played (the log's "SOUND CACHE BLOWN"). Stock maps fit it; SPV3's levels
don't: their decoded permutations reach 900 KB each and the ones playing
filled the run, 9 of its 22 levels blowing it with 75 of the 512 sounds
held. The desktop builds (and 64-bit Android) take 32 MB (8192 pages) and
2048 sounds, its pages taken only as sounds are written (xbox_memory.c);
Android's guest build, with less window (82 MB above the game state), 16 MB
and 1024. Only which sounds stay loaded changes: nothing reaches the network
or the game state. The dedicated server (no sound) and every console
(the Xbox, the Xbox 360, the Wii U, the Switch's guest build, the Vita
(HALO_VITA), the PSP (HALO_PSP, which also defines HALO_ANDROID) and any
HALO_CONSOLE port: their own repositories size theirs, or their memory class,
physical_memory_map.h) keep the Xbox's 4 MB and 512 sounds. A permutation's
most samples stay the Xbox's 4 MB (tag_schema_effects.c, ce_resources.c's
split): that decides which sounds are split, which is the content's. */

/* the Xbox's cache, which every build that sizes none of its own keeps
(physical_memory_map.h), and the most samples a permutation has on every
build (tag_schema_effects.c, ce_resources.c's CE_SOUND_SPLIT_SIZE) */
#define HALO_PORT_XBOX_SOUND_CACHE_SIZE 0x400000
#define HALO_PORT_XBOX_SOUND_CACHE_SOUNDS 512
/* a console above its memory baseline (HALO_CONSOLE_MEMORY_CLASS): at most
twice the Xbox's, 8 MB, holding twice the sounds (xbox_sound_cache.c) */
#define HALO_PORT_CONSOLE_SOUND_CACHE_MAXIMUM_SIZE 0x800000

#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_XBOX360_CONSOLE) && \
	!defined(HALO_WIIU_CONSOLE) && !defined(HALO_SWITCH_CONSOLE) && !defined(HALO_CONSOLE_GL_LAYER) && \
	!defined(HALO_CONSOLE_WINDOW_MAXIMUM) && !defined(HALO_CONSOLE_MEMORY_CLASS) && \
	!defined(HALO_CONSOLE_XBOX_RENDER_SIZES) && !defined(HALO_SERVER) && !defined(HALO_VITA) && !defined(HALO_PSP)
#if defined(HALO_ANDROID) && !defined(HALO_64BIT)
#define HALO_PORT_SOUND_CACHE_SIZE 0x1000000 /* (0x400000) */
#define HALO_PORT_SOUND_CACHE_SOUNDS 1024 /* (512) */
#else
#define HALO_PORT_SOUND_CACHE_SIZE 0x2000000 /* (0x400000) */
#define HALO_PORT_SOUND_CACHE_SOUNDS 2048 /* (512) */
#endif
#endif

/* ---------- structure rendering

The structure BSP's surfaces (its triangles) drawn in a frame
(render/render.h: past them, the farther are not drawn) and the dynamic
triangles a frame's draws take, the BSP's among them (rasterizer.h). The
Xbox's maps fit the Xbox's 16384 surfaces; big community maps draw more
(Halo PC's own engine stopped at 16384 too, and the PC community's tools
for those maps raise it to 32767 surfaces with a 65536-triangle buffer).
The desktop builds draw up to 32767 (the count is a short), with twice the
dynamic triangles, so the BSP's do not leave the rest of a frame's draws
none. Only what is drawn changes: nothing reaches the network or the game
state. Android's guest build and the Xbox builds keep the Xbox's, as does a
console with HALO_CONSOLE_XBOX_RENDER_SIZES - but for the Vita's build with
the Halo 2 and Halo 3 modes: a Halo 3 level's BSP (Valhalla's 47,000
surfaces, Guardian's 54,000) passed the Xbox's 16384 in common views, and
the surfaces past it - whole clusters, the ground ahead at Valhalla, a lit
hall at Guardian - were not drawn. That build draws the desktop's 32767
(about 260 KB more: the surfaces' list and a 384 KB index buffer for the
dynamic triangles); the Vita's Halo CE build keeps the Xbox's.

A Halo 3 level holds its instanced geometry as level surfaces, and one view
of Ghost Town takes in more than 32767 of them: the farthest clusters were
left undrawn. The 64-bit desktop builds with the Halo 2 and Halo 3 modes
hold 131072 a frame (the count a long there, render/render.h) and four
times the dynamic triangles; a Halo 3 level alone draws past 32767, every
other game stops where a build without the modes does
(RENDERED_ENVIRONMENT_SURFACES_LIMIT). */

#if !(defined(HALO_ANDROID) && !defined(HALO_64BIT)) && !defined(HALO_XBOX_CONSOLE) && \
	(!defined(HALO_CONSOLE_XBOX_RENDER_SIZES) || (defined(HALO_VITA) && defined(HALO_HALO2)))
#if defined(HALO_HALO2) && defined(HALO_64BIT) && !defined(HALO_ANDROID) && !defined(HALO_CONSOLE) && \
	!defined(HALO_SWITCH_CONSOLE) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_VITA) && !defined(HALO_PSP)
#define HALO_PORT_MAXIMUM_RENDERED_ENVIRONMENT_SURFACES 131072 /* (16384) */
#define HALO_PORT_MAXIMUM_DYNAMIC_TRIANGLES 262144 /* (32768) */
#else
#define HALO_PORT_MAXIMUM_RENDERED_ENVIRONMENT_SURFACES 32767 /* (16384) */
#define HALO_PORT_MAXIMUM_DYNAMIC_TRIANGLES 65536 /* (32768) */
#endif
#else
#define HALO_PORT_MAXIMUM_RENDERED_ENVIRONMENT_SURFACES 16384 /* (16384) */
#define HALO_PORT_MAXIMUM_DYNAMIC_TRIANGLES 32768 /* (32768) */
#endif
/* ---------- a Halo 3 level's room

Halo 3 mode makes a level from the player's map as it loads: its tags and
its structure BSP go into the tag cache, and the BSP holds the level's
instanced geometry as its own surfaces and vertices. Two sizes bound what
a level can hold, both fixed when the game starts: the tag cache
(cache/physical_memory_map.h, the game state right above it) and the
surfaces a structure BSP may have (render/render.h, which sizes the
per-surface flags).

At 96 MB and 393216 surfaces three of the larger multiplayer levels did
not fit with all of their instanced geometry, and pieces of them were
missing. The 64-bit desktop clients and the 64-bit dedicated server, whose
window is 1 GB of address space backed only where it is written
(port/linux/src/platform.h), keep
HALO_PORT_H3_TAG_CACHE_SIZE of it for the tag cache and hold
HALO_PORT_H3_SURFACES_PER_STRUCTURE surfaces: room for every level's own
count, with nothing left out. A level takes memory only for what it
holds, so one that fit before uses what it did. The level maker has no
budget of its own there (HALO_PORT_H3_WHOLE_LEVELS): what a level's data
hold is what is made, and one that would still pass the room is made
smaller as before.

The dedicated server has the clients' sizes because a level's instanced
geometry is its collision too: a server that made a level with less of it
would stop players and shots at other places than its clients show.

The other builds - 32-bit ones, the consoles and handhelds - keep the
sizes they had. */

#if defined(HALO_HALO2) && defined(HALO_64BIT) && !defined(HALO_ANDROID) && \
	!defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_SWITCH_CONSOLE) && \
	!defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_VITA) && !defined(HALO_PSP) && !defined(HALO_IOS) && \
	!defined(HALO_TVOS) && !defined(HALO_WINDOW_REBASE) && !defined(HALO_WINDOW_TRANSLATED)
#define HALO_PORT_H3_WHOLE_LEVELS
#define HALO_PORT_H3_TAG_CACHE_SIZE 0x10000000UL
#define HALO_PORT_H3_SURFACES_PER_STRUCTURE 0x100000
#else
#define HALO_PORT_H3_TAG_CACHE_SIZE 0x6000000UL
#define HALO_PORT_H3_SURFACES_PER_STRUCTURE 0x60000
#endif

/* the dynamic triangles of a console above its memory baseline
(halo_console_memory.h): the desktop builds' 65536, in its index buffer
(192 KB more), made at the start; the baseline's stay the Xbox's */
#ifdef HALO_XBOX_CONSOLE
#define HALO_PORT_MAXIMUM_DYNAMIC_TRIANGLES_EXTRAS 65536
#else
#define HALO_PORT_MAXIMUM_DYNAMIC_TRIANGLES_EXTRAS HALO_PORT_MAXIMUM_DYNAMIC_TRIANGLES
#endif
/* ---------- transparent geometry, particles and lights a frame draws

What one view draws in a frame, past which the rest is not drawn: its
transparent geometry groups (each a projectile's or an effect's transparent
model, glow, light volume or run of particles: a busy multiplayer fight
spends the Xbox's 384, and plasma bolts, the plasma pistol's charge glow
and the rest stop drawing), the runs of particles that share a definition,
and the dynamic lights (an assault rifle's flashlight, each plasma bolt's
light) found in the clusters it sees. The desktop builds draw several
times as many. Only what is drawn changes: these are rebuilt every frame,
outside the game state, and nothing of them reaches the network, so
machines with other limits still play the same game. Android's guest build
and the Xbox builds keep the Xbox's. */

#if !(defined(HALO_ANDROID) && !defined(HALO_64BIT)) && !defined(HALO_XBOX_CONSOLE)
#define HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS 2048 /* (384) */
#define HALO_PORT_MAXIMUM_RENDERED_PARTICLE_GROUPS 2048 /* (512) */
#define HALO_PORT_MAXIMUM_RENDERED_LIGHTS 512 /* (128) */
#else
#define HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS 384 /* (384) */
#define HALO_PORT_MAXIMUM_RENDERED_PARTICLE_GROUPS 512 /* (512) */
#define HALO_PORT_MAXIMUM_RENDERED_LIGHTS 128 /* (128) */
#endif
/* the transparent geometry groups of a console above its memory baseline
(halo_console_memory.h): 1024, so a busy fight's plasma and glows keep
drawing (160 bytes each on the heap, 100 KB more, made at the start); the
baseline's stay the Xbox's */
#ifdef HALO_XBOX_CONSOLE
#define HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS_EXTRAS 1024
#elif defined(HALO_HALO2) && !defined(HALO_VITA)
/* (not the Vita: it plays no Halo 2 campaign, and its heap has no 1.3 MB to spare) the builds with the Halo 2 and
Halo 3 modes: a Halo 2 campaign level's
frame (03b's streets, 05a's and 08b's halls, 06b's swamp) spends more than
2048 groups and the rest of its glass and effects stopped drawing; 8192 in
those modes (1.3 MB on the heap), the 2048 above for every other game
(rasterizer_transparent_geometry.c) */
#define HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS_EXTRAS 8192
#else
#define HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS_EXTRAS HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS
#endif

#endif /* __HALO_PORT_CAPACITY_H */
