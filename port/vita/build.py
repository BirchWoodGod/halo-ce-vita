"""Ninja rules for the PlayStation Vita build (``ninja vita``): the port's
build.py, which the game's configure.py loads (the game's
tools/console_build.py). From this repository's root, with the game in
chupathingyce/ (a submodule):

    python3 chupathingyce/configure.py --console-port port/vita
    ninja vita

Target: the Vita's Cortex-A9 (ARMv7, 32-bit, little-endian), producing
build/vita/warthog.vpk.

Two compilers, as the Vita build has always had them. The game, the
platform layer it shares with the desktop (the game's port/linux/src) and
the port's own units in the platform layer's terms (port/vita/platform) are
compiled by clang for ARMv7 with the game's MSVC-compatible ABI: 32-bit
enums, 16-bit wchar_t, signed char, and no alignment assumed for pointer
accesses (the game reads floats from 2-byte aligned buffers, which the
Cortex-A9's VLDR faults on). The Vita side (port/vita/host) is compiled by
VitaSDK's GCC with the SDK's own ABI (small enums, 32-bit wchar_t), because
the Sce headers' structures depend on it; the two halves meet only through
port/vita/include/vita_host.h, whose parameters are 32-bit scalars and
pointers. VitaSDK's GCC links the whole, against its newlib, SDL3 and the
system's stub libraries.
"""

import argparse
import json
import os
import re
import shlex
from pathlib import Path
from typing import Any, List, Optional, Set

from tools.modules import manifest
from tools.console_build import ConsolePort, console_defines, console_https_flags, console_https_sources
from tools.ninja_syntax import Writer
from tools.version import base_version, version

# the game's own folders, under the game's directory
XDK_INCLUDE = Path("port/include/xdk")
LINUX_INCLUDE = Path("port/linux/include")
LINUX_SRC = Path("port/linux/src")
LINUX_GAME = Path("port/linux/game")
CONSOLE_INCLUDE = Path("port/console/include")
CONSOLE_GAME = Path("port/console/game")
CONSOLE_LINK = Path("port/console/link")
TOML_DIR = Path("port/third_party/tomlc17")
EXPAT_DIR = Path("port/third_party/expat")
EXPAT_SOURCES = ("xmlparse.c", "xmlrole.c", "xmltok.c")
KCP_DIR = Path("port/third_party/kcp")
QRCODEGEN_DIR = Path("port/third_party/qrcodegen")
MONOCYPHER_DIR = Path("port/third_party/monocypher")
MUSL_MATH_DIR = Path("port/third_party/musl-math")
STB_DIR = Path("port/third_party/stb")
ZLIB_DIR = Path("port/third_party/zlib")
ZLIB_SOURCES = ("adler32.c", "crc32.c", "inffast.c", "inflate.c", "inftrees.c", "uncompr.c", "zutil.c")
ZLIB_DEFINES = ("-DZ_PREFIX", "-Dz_errmsg=z_port_errmsg")

# The app's title ID and data folder. A release build (configure.py
# --release) is the release's: WRTV00001 and ux0:data/warthog-vita. Any other
# build is a dev build, WRTD00001 and ux0:data/warthog-vita-dev, so a tester
# keeps the release and its saves beside it. Neither is Halo CE Vita's
# (HCEV00001, ux0:data/haloce-vita). --vita-title-id and --vita-data-folder
# choose others.
RELEASE_TITLE_ID = "WRTV00001"
RELEASE_DATA_DIRECTORY = "ux0:data/warthog-vita"
DEV_TITLE_ID = "WRTD00001"
DEV_DATA_DIRECTORY = "ux0:data/warthog-vita-dev"
TITLE = "Warthog"
DEV_TITLE = "Warthog Dev"

# --vita-all-games: the other games' programs, each built with its game's
# memory window in a folder of its own under build/vita and put in the
# package under its name (name, folder, the window's option). eboot.bin
# plays Halo: Combat Evolved; CHOOSE A GAME starts the others
# (host/vita_setup.c)
GAME_PROGRAMS = (
    ("halo2.bin", "halo2", "vita_halo2_device"),
    ("halo3.bin", "halo3", "vita_halo3_device"),
)
# --vita-preview: the first public beta (owner, 12-29): Halo 2 and Halo 3
# multiplayer with bots, their campaigns greyed; the four Halo 3 maps whose
# level does not fit the device's tag cache yet hidden (High Ground,
# Isolation, Last Resort, Snowbound); Halo 3 with 2 bots by default and 3 at
# most (its frame rate with 4); Halo 3 labelled early access; the beta
# channel. Each is its own switch, given explicitly to override it
PREVIEW = {
    "vita_campaign": "off",
    "vita_h3_hidden_maps": "deadlock,isolation,snowbound,zanzibar",
    "vita_h3_bots": "2,3",
    "vita_h3_label": "early-access",
    "vita_update_channel": "beta",
    "vita_pc_play": "later",
    "vita_pc_tool": "setup",
}
PREVIEW_PLAIN = {"vita_campaign": "on", "vita_h3_hidden_maps": "", "vita_h3_bots": "0,4", "vita_h3_label": "none",
                 "vita_update_channel": "stable", "vita_pc_play": "on", "vita_pc_tool": "chupathingy"}


def preview_settings(args: Any) -> dict:
    """the preview switches' values: each as given, else --vita-preview's, else the plain build's"""
    chosen = {}
    for name, plain in PREVIEW_PLAIN.items():
        value = getattr(args, name, None)
        if value is None:
            value = PREVIEW[name] if getattr(args, "vita_preview", False) else plain
        chosen[name] = value
    if not re.fullmatch(r"[a-z0-9_]*(,[a-z0-9_]+)*", chosen["vita_h3_hidden_maps"]):
        raise SystemExit("--vita-h3-hidden-maps: map file names, comma separated (deadlock,zanzibar)")
    found = re.fullmatch(r"(\d+),(\d+)", chosen["vita_h3_bots"])
    if not found or int(found.group(1)) > int(found.group(2)) or int(found.group(2)) > 15:
        raise SystemExit("--vita-h3-bots DEFAULT,MOST: 0 <= DEFAULT <= MOST <= 15")
    return chosen


def preview_defines(args: Any, halo3_program: bool) -> List[str]:
    """the preview switches as the game's and the host's defines"""
    chosen = preview_settings(args)
    defines = [f"-DVITA_UPDATE_CHANNEL={['stable', 'beta', 'nightly'].index(chosen['vita_update_channel'])}"]
    if chosen["vita_campaign"] == "off":
        defines.append("-DVITA_CAMPAIGN_OFF=1")
    if chosen["vita_h3_hidden_maps"]:
        defines.append(f"'-DVITA_H3_HIDDEN_MAPS=\"{chosen['vita_h3_hidden_maps']}\"'")
    if chosen["vita_campaign"] == "off" or chosen["vita_h3_hidden_maps"]:
        defines.append("-DHALO_CONSOLE_LEVELS_CLOSED")
    if chosen["vita_pc_play"] == "later":
        defines.append("'-DHALO_CONSOLE_STAMP_WORDS=\"Playing Halo 2 and Halo 3 with PCs comes in the next update.\"'")
    if chosen["vita_pc_tool"] == "setup":
        defines.append("-DVITA_PC_TOOL_SETUP=1")
    if chosen["vita_h3_label"] == "early-access":
        defines.append("-DVITA_H3_EARLY_ACCESS=1")
    if halo3_program:
        default, most = chosen["vita_h3_bots"].split(",")
        defines.append(f"'-DVITA_MPBOTS_COUNT_DEFAULT=\"{int(default)}\"'")
    return defines


# what the build says of itself, for the tools that make a release from it
# (tools/vita_update_sign.py make --package, tools/vita_package.py)
PACKAGE_DESCRIPTION = "package.json"

# the CPU and the game's MSVC ABI on 32-bit ARM (clang)
TARGET_FLAGS = [
    "--target=armv7a-none-eabihf",
    "-mcpu=cortex-a9",
    "-mfpu=neon",
    "-mfloat-abi=hard",
    "-mthumb",
    "-D__vita__",
]

ABI_FLAGS = [
    # sqrtf and friends inline as VFP instructions instead of libm calls that
    # would set errno (the results are the same: IEEE exact)
    "-fno-math-errno",
    "-fms-extensions",
    "-fshort-wchar",
    "-fno-short-enums",
    "-fsigned-char",
    # the game reads floats through pointers of no particular alignment
    # (2-byte aligned tag data, byte arrays standing in for structures): the
    # Cortex-A9 faults on an unaligned VLDR, so clang assumes none
    "-fmax-type-align=1",
    "-femulated-tls",
    "-fcommon",
    "-fno-strict-aliasing",
    "-fwrapv",
    "-fno-delete-null-pointer-checks",
    "-fno-omit-frame-pointer",
    # the same floating point results on every port: no fused multiply-adds
    "-ffp-contract=off",
    "-ffunction-sections",
    "-fdata-sections",
    "-O2",
    "-g",
    # newlib's wide string functions assume a 32-bit wchar_t
    *(f"-fno-builtin-{name}" for name in (
        "wcslen", "wcsnlen", "wcschr", "wcsrchr", "wcscmp", "wcsncmp", "wcscpy",
        "wcsncpy", "wcscat", "wcsncat", "wmemchr", "wmemcmp", "wmemcpy",
        "wmemmove", "wmemset",
    )),
]

# --vita-halo2-device: the Halo 2/3 build's memory window on a real Vita,
# which has about 320 MB of user RAM beside the program and commits the
# whole window at once. A 72 MB game heap (Lockout's make peaks at 51 MB of
# the modes' heap beside 9 MB of the game's own; larger scratch goes to
# video and physically contiguous memory outside the window), and 96 MB of
# contiguous memory: a 32 MB tag cache (Lockout's tags and structure BSP
# are 21 MB), the 16 MB game state, the 22 MB texture cache and 26 MB for
# the vertex and index buffers, sounds and decals - what the 128 MB layout
# leaves them with its 64 MB tag cache. The host's files get
# HALO_VITA_SMALL_BUFFERS: 16 MB of frame rings and shader patcher in place
# of 46 (host/vita_gxm.c). 8 MB more of contiguous memory (104 MB) is for
# Halo 2's own menus: the caches leave 5.6 MB of the 96, and the lobby's
# pictures (2 MB each) found no room in it.
HALO2_DEVICE_WINDOW = {
    "low": "0x7B800000U",
    "high": "0x86800000U",
    "tag_cache": "0x2000000UL",
}
# --vita-halo3-device: the same for Halo 3 mode's multiplayer maps. A 48 MB
# tag cache (Guardian's tags and structure BSP are 40 MB with the Spartan's
# base armour alone, 43 MB with every armour permutation and the Elite), so
# 112 MB of contiguous memory, and an 88 MB game heap: the modes' chunk is
# all of it but 16 MB, 72 MB, where the level's make peaks at 61 MB (a block
# of 1 MB or more goes outside the window when the chunk is full). The window
# is 200 MB, as it was with a 40 MB tag cache and a 96 MB heap: the same user
# RAM, all of it committed at start. What the made level keeps for the loader
# is a file on the card (the game's h3_level.c spill). One program cannot be
# both: the window is sized when it is built (--vita-all-games builds one of
# each).
# 8 MB of the heap went to the contiguous memory (80 MB and 120 MB, the
# window still 200 MB): the tag cache, the game state, the texture cache and
# the level's buffers left 2.8 MB of the 112 in a match on Guardian with 4
# bots, where Halo 3's pause screen wants 3.9 MB and its carnage report more
# (they were refused, and this engine's report shown), while a level made on
# a PC uses 23 MB of the modes' chunk. The chunk is 64 MB now (a level's
# make on the Vita peaks at 61), and the game's own heap borrows from it
# when it is full.
HALO3_DEVICE_WINDOW = {
    "low": "0x7B000000U",
    "high": "0x87800000U",
    "tag_cache": "0x3000000UL",
}

# what the Vita asks of the shared code (the game's
# port/linux/include/halo_console_features.h lists each capability)
CONSOLE_FEATURES = [
    "-DHALO_CONSOLE",
    "-DHALO_VITA_CONSOLE",
    # one AI debug record that every actor writes to and no kept paths, as
    # the original Xbox's build has them (source/ai/ai_debug.h): an array of
    # 1024 records and 32 paths was 29.6 MB of the game's heap at start-up
    "-DHALO_CONSOLE_AI_DEBUG_SHARED",
    # (the Vita side's own switch, as Halo CE Vita's code has it: the game
    # does not test it)
    "-DHALO_VITA=1",
    # the Xbox 360's layout: Xbox addresses translated into a window wherever
    # the kernel puts it (the Vita's program and heap are where the Xbox's
    # window was linked); the game's HALO_CONSOLE_WINDOW_LOW sizes it for the
    # Vita (a 48 MB heap below the 128 MB of contiguous memory), and the
    # renderer's targets are the Xbox's sizes (#1549 left the Vita's values
    # to its own build)
    "-DHALO_64BIT",
    "-DHALO_WINDOW_TRANSLATED",
    # (a 24 MB game heap, 48 until the AI debug records became one shared
    # record: they were 29.6 MB of it, so a level that fitted 48 MB needs
    # 18.4 MB at most; b30 carves 10.7 MB. The 24 MB go back to the system)
    "-DHALO_CONSOLE_WINDOW_LOW=0x7E800000U",
    "-DHALO_CONSOLE_XBOX_RENDER_SIZES",
    # Delta Peer as a client, the Vita's platform number (11, the registry's)
    "-DHALO_CONSOLE_DELTA",
    "-DHALO_DELTA_PLATFORM=_delta_platform_vita",
    # the menus' map list and the Xbox map packs
    "-DHALO_MAP_LIST",
    # the system's keyboard (the IME dialog, host/vita_ime.c) for the game's
    # text: its on-screen keyboard, the menus' text fields, the Guide's search
    # (console_system_keyboard_*, platform/vita_platform.c)
    "-DHALO_CONSOLE_SYSTEM_KEYBOARD",
    # the port's own updater (host/vita_update.c): the game's update
    # settings and its Updates rows, asked of the port
    "-DHALO_CONSOLE_PORT_UPDATER",
    # the port's own screens opened from the settings (host/vita_setup.c's
    # console_port_screen: YOUR GAMES, COPY OLD SAVES)
    "-DHALO_CONSOLE_PORT_SCREENS",
    # the port's own CHOOSE A GAME (setup/setup_pick.c, host/vita_setup.c):
    # the game's menus ask for it where the desktop's ask for the setup
    # screen, and ask the port which of the card's levels can be started
    "-DHALO_CONSOLE_GAME_PICKER",
    # no page protection for a user application
    "-DHALO_CONSOLE_NO_WRITE_WATCH",
    "-DHALO_CONSOLE_PARTICLE_TICKS",
    "-DHALO_CONSOLE_LIGHT_LIMITS",
    "-DHALO_CONSOLE_LOG_THROTTLE",
    # a Direct3D device of its own (platform/d3d8_gxm.c): the menus' art and the
    # high-res HUD read by it, not uploaded through OpenGL
    "-DHALO_CONSOLE_HOST_ART",
    # the Chupathingy menus' rows marked for a console (no QUIT, no duct
    # tape), and the Vita's own where a menu file names it
    "'-DHALO_CONSOLE_MENU_PLATFORM=\"vita\"'",
    # config.toml in the data folder (HALO_DATA_ROOT, host/vita_main.c)
    "-DHALO_CONSOLE_CONFIG_IN_DATA_ROOT",
    # the frames between ticks move the view only, as on the original Xbox:
    # no snapshot of every object's nodes after each tick nor blend of them
    # each frame (render_interpolation.c), 9-10 ms of a b30 frame's 100 on
    # the Vita, where the frames seldom outnumber the ticks
    "-DHALO_CONSOLE_VIEW_INTERPOLATION",
    # the level's surfaces walked as the original game walks them by default:
    # the culling's tests cost the Vita's processor more than the GPU work
    # they save
    "-DHALO_CONSOLE_NO_STRUCTURE_CULLING",
    # the same results with less of the processor (each from Halo CE Vita's
    # work, merged upstream): fewer walks over whole arrays for a deleted
    # object and an lruv cache, the last 128 marker lookups remembered, an
    # animation's frame index without the library's floor
    "-DHALO_CONSOLE_FEWER_WALKS",
    # the level in view for less, the same: a portal's hull made once a
    # traversal of the clusters and clipped only by the lines that cross it,
    # and each pass over the surfaces a step a material
    "-DHALO_CONSOLE_LEVEL_WALKS",
    # a tag asked for by name found where it was the last time
    "-DHALO_CONSOLE_TAG_LOOKUPS",
    "-DHALO_CONSOLE_MARKER_LOOKUPS",
    "-DHALO_CONSOLE_ANIMATION_FRAMES",
    # the Xbox's own maps: tables sized for them (lens flare results, the
    # vehicles that respawn), about 135 KB less
    "-DHALO_CONSOLE_XBOX_MAP_SIZES",
    # a still prop's node matrices left as they are when nothing they are
    # made from changed: the same matrices (overrides/source/objects/objects.c
    # until upstream has it)
    "-DHALO_CONSOLE_STATIC_SCENERY",
    # the collision tests' caches (upstream: #1620, #1624, #1557, #2136): a
    # location's weather and water from a table by cluster, sound
    # obstruction rays that stop at the first hit and reuse a repeated ray,
    # a cluster's object lists and types kept, the particles' point leaf cache
    "-DHALO_CONSOLE_COLLISION_CACHES",
    # a BSP lens flare marker's direction and definition kept once made (#2139)
    "-DHALO_CONSOLE_RENDER_CACHES",
    # an ADPCM stream decoded by the mixer as it plays (#2138)
    "-DHALO_CONSOLE_DECODE_IN_MIXER",
    # the mixer's steady blocks in passes of their own, the same output to
    # the bit (dsound_sdl.c; HALO_AUDIO_STEADY_MIX=0 turns them off)
    "-DHALO_CONSOLE_STEADY_MIX",
    # the saves' CRC by slices of 8, profiles written whole and held in
    # memory (#2140)
    "-DHALO_CONSOLE_SAFE_SAVES",
    # the dynamic lights' and shadows' passes scissored to their screen box
    # (#2171: platform/d3d8_gxm.c's halo_d3d_scissor); the late sky (#2180)
    # is not carried out by this device yet, so the sky is drawn first
    "-DHALO_CONSOLE_FILL_SAVERS",
    # the cheaper sound by default (audio.resampling "linear", audio.reverb
    # off; both still settings): the mixer shares the render worker's core,
    # and the Xbox's low pass and reverb took 35-44 ms of every b30 fight
    # frame there, the worker waiting on it (15 frames a second, 19 without);
    # Halo CE Vita 1.1.3 mixed this way, without reverb
    "-DHALO_CONSOLE_LIGHT_AUDIO",
    # the decals drawn in batches, their colours a stream of their own
    # (platform/d3d8_gxm.c's halo_d3d_stream_attribute), as Halo CE Vita
    # 1.1.3 drew them: ~750 draws a frame of a b30 fight were decals
    "-DHALO_CONSOLE_DECAL_BATCHES",
    # Halo CE Vita 1.1.3's graphics by default (the owner, 2026-12-03):
    # Medium models (display.model_detail 0.75) and no object shadows
    # (display.object_shadows), with 4 lights (port_config.c's
    # DEFAULT_DYNAMIC_LIGHT_LIMIT); all three still settings
    "-DHALO_CONSOLE_HANDHELD_DETAIL",
    # the Vita's own buttons in the prompts (START, SELECT, L, R), and no
    # settings for a keyboard, a Guide button or rumble in the Guide
    "-DHALO_CONSOLE_HANDHELD_BUTTONS",
    # the render's hottest math in NEON and done once where the game did it
    # twice, the same bytes either way, each off unless env.txt's
    # HALO_FAST_PATHS turns it on (platform/vita_fast_paths.c)
    "-DHALO_CONSOLE_FAST_PATHS",
    # the Xbox's own particle limit (1024: its pool holds no more)
    "'-DHALO_CONSOLE_PARTICLE_LIMIT=\"1024\"'",
    # a model's parts share what they can, and set the states every part
    # sets alike only when another draw changed one (the shared
    # rasterizer_xbox_models.c; platform/d3d8_gxm.c's halo_d3d_state_serial)
    "-DHALO_CONSOLE_MODEL_PARTS",
    "-DHALO_CONSOLE_SCREEN_QUAD_RUNS",
    # a checkpoint revert, a core or a saved game read straight into the
    # game state, as the Xbox did: the 48 MB heap has no room for a second
    # copy of the native builds' 20 MB state (source/saved games/
    # game_state_xbox.c)
    "-DHALO_CONSOLE_STATE_IN_PLACE",
    # the game tick on a thread of its own beside the render (the shared
    # port/linux/include/tick_overlap.h; the Vita's waits, core and clock:
    # platform/vita_platform.c), its stack as the game thread's
    "-DHALO_CONSOLE_TICK_OVERLAP",
    "-DHALO_CONSOLE_TICK_OVERLAP_STACK_SIZE=0x800000UL",
    # the render reads the objects the tick moves as the last update left
    # them, copied by the tick thread when it is done, not live as the next
    # update writes them (halo_console_features.h; HALO_RENDER_VIEW=0 in
    # env.txt reads them live, _VERIFY=1 checks, _AB=n alternates)
    "-DHALO_CONSOLE_RENDER_VIEW",
    # the game says where a frame's interface begins (render.c
    # render_interface_begin): the HUD and the menus drawn at the display's
    # 960x544 over the scaled picture (platform/d3d8_gxm.c's
    # halo_d3d_interface_begin, the Sharp interface)
    "-DHALO_CONSOLE_INTERFACE_SPLIT",
    # a Halo 2 / Halo 3 prompt's bumper ("Press RB to drive") names the Vita
    # control the button is on now (platform/vita_pad.c
    # halo_console_prompt_button_name)
    "-DHALO_CONSOLE_PROMPT_BUTTON_NAMES",
]

# the game list and the Delta Guide (the desktop's game browser, its Online
# Games and Link Profile, and the Guide over any screen), sized for the Vita:
# on unless configure.py --vita-no-guide
GUIDE_FEATURES = [
    "-DHALO_GAME_BROWSER",
    "-DHALO_CONSOLE_GUIDE",
    # the overlay drawn by the Vita's renderer (platform/vita_ui_overlay.c,
    # host/vita_gxm.c), its buffers sized for the Vita: 4096 quads (1.2 MB
    # of vertices, where the desktop's 16384 are 4.7 MB) and a 1024 square
    # atlas (1 MB, the desktop's 4 MB) for text at 544 lines
    "-DHALO_CONSOLE_OVERLAY_DRAW",
    "-DHALO_UI_OVERLAY_QUADS=4096",
    "-DHALO_UI_OVERLAY_ATLAS_SIZE=1024",
    # the game list's requests over the consoles' HTTPS (the game's
    # port/console/https/console_browser_http.c; host/vita_https.c)
    "-DHALO_CONSOLE_BROWSER_HTTPS",
    # without the medals' icons (a 64-pixel atlas) and DKrumpp's HD buttons
    # (30 icons of 128 pixels, 2 MB): the Guide's prompts are the
    # PlayStation font's, the medals the HUD's lines
    "-DHALO_CONSOLE_NO_MEDAL_ICONS",
    "-DHALO_CONSOLE_NO_HD_BUTTONS",
]

# the game's C89, as MSVC took it
GAME_FLAGS = [
    "-std=gnu89",
    "-D__STRICT_ANSI__",
    "-w",
    "-Wno-error=incompatible-pointer-types",
    "-Wno-error=incompatible-function-pointer-types",
    "-Wno-error=int-conversion",
    "-Wno-error=implicit-function-declaration",
    "-Wno-error=implicit-int",
    "-Wno-error=return-type",
]

PLATFORM_FLAGS = [
    "-std=gnu11",
    "-D_GNU_SOURCE",
    "-DHALO_LINUX_PLATFORM_LAYER",
    "-w",
    "-Werror=incompatible-pointer-types",
    "-Werror=int-conversion",
    "-Werror=implicit-function-declaration",
]

# the Vita side: VitaSDK's GCC with the SDK's ABI
HOST_FLAGS = [
    "-mcpu=cortex-a9",
    "-mfpu=neon",
    "-mthumb",
    "-O2",
    "-g",
    "-Wall",
    "-Wno-unused-function",
    "-ffunction-sections",
    "-fdata-sections",
    "-D__vita__",
    "-DHALO_VITA_CONSOLE",
    "-DHALO_VITA=1",
]

# the desktop platform layer's units the Vita does its own way, or has no
# use for
REPLACED_PLATFORM_SOURCES = {
    # the window, the input and the touch screen (platform/vita_platform.c,
    # vita_input.c; dsound_sdl.c's mixer stays, over VitaSDK's SDL3)
    "sdl_platform.c", "xinput_sdl.c", "touch_input.c", "touch_menu.c",
    # the window and the OpenGL renderer: the Vita's own Direct3D device on
    # GXM (platform/d3d8_gxm.c and its texture and shader units)
    "d3d8_gl.c", "gl_functions.c", "nv2a_vsh.c", "nv2a_psh.c", "xbox_textures.c",
    # page protection and its fault handler (platform/vita_memory_watch.c)
    "memory_watch.c",
    # the sockets (host/vita_net.c)
    "posix_net.c",
    # the desktop crash reports and the self-updater
    "posix_crash.c", "posix_update.c", "updater.c", "update_signature.c",
    # UPnP and the desktop game browser's HTTPS
    "posix_upnp.c", "posix_browser.c",
}

# with MCC maps (--vita-mcc): the Steam bridge's child processes and
# library loading (posix_steam_bridge.c: steamcmd, Steam's own library) and
# the MCC previews' descriptor-relative reads (posix_mcc_preview.c), which
# the Vita answers its own way (host/vita_mcc.c)
MCC_REPLACED_PLATFORM_SOURCES = {"posix_steam_bridge.c", "posix_mcc_preview.c"}

# a profile that does not quite match the Vita's units (another platform's,
# or older code): the functions it does not fit go without
# (recorded from the game's scenes in Vita3K: --vita-pgo-record; only counts
# by function, nothing of the game's files)
VITA_PROFILE = Path(__file__).resolve().parent / "pgo" / "vita.profdata"
ALIGNMENT_CHECK_FLAGS = " -fsanitize=alignment -fsanitize-minimal-runtime -fsanitize-recover=alignment"
PROFILE_RUNTIME_SOURCES = ("InstrProfiling.c", "InstrProfilingBuffer.c", "InstrProfilingInternal.c",
                           "InstrProfilingPlatformLinux.c", "InstrProfilingVersionVar.c", "InstrProfilingWriter.c")
PROFILE_USE_FLAGS = [
    "-Wno-profile-instr-unprofiled", "-Wno-profile-instr-out-of-date", "-Wno-profile-instr-missing",
    "-Wno-backend-plugin",
]

# --vita-aligned hot: the game's directories compiled without
# -fmax-type-align=1, which makes clang take every pointer as unaligned, so
# each float the game loads or stores through one goes through an integer
# register and a transfer (a stall on the Cortex-A9), and its atomics become
# library calls. The flag is needed where the game reads floats from 2-byte
# aligned data (the script engine, hs/) or keeps a structure as a byte array:
# Halo CE Vita's UBSan sweep of every campaign level saw misaligned accesses
# only in hs/, cseries/debug_memory.c and the files excepted below.
# actions.c keeps a struct path_collision_result as a byte array on the
# stack and reads its floats through a pointer (actor_move_try_evasion_vector):
# a fault in the b30 fight on Halo CE Vita, whose copy aligned the array;
# Chupathingy's does not
VITA_ALIGNED_DIRS = (
    "source/objects/", "source/physics/", "source/ai/", "source/render/", "source/rasterizer/",
    "source/math/", "source/structures/", "source/models/", "source/units/", "source/items/",
    "source/effects/", "source/camera/", "source/game/", "source/memory/",
)
VITA_ALIGNED_EXCEPTIONS = {"source/physics/breakable_surfaces.c", "source/ai/actions.c"}

# --vita-frame-split objects: what the tick's objects_update calls, timed too
# (inclusive: a vehicle's update is inside its object's type update)
FRAME_SPLIT_OBJECTS_WRAPPED = (
    "object_type_update", "object_damage_update", "unit_update", "biped_update", "vehicle_update", "weapon_update",
    "item_update", "projectile_update", "device_update", "objects_garbage_collection", "physics_update",
    "collision_test_vector", "object_compute_node_matrices", "memory_pool_compact", "unit_get_head_position",
    "players_get_combined_pvs",
)

# --vita-frame-split: the game's functions timed from outside it
# (platform/vita_frame_split.c), and the Direct3D device's units whose time on
# the game thread it counts
FRAME_SPLIT_WRAPPED = (
    "input_update", "process_ui_widgets", "player_control_update", "game_time_update", "director_update",
    "observer_update", "sound_render", "render_frame", "render_frame_present",
    "halo_tick_overlap_start", "halo_tick_overlap_join",
    "game_tick", "units_update", "ai_update", "effects_update", "objects_update", "players_update_before_game",
    "players_update_after_game", "hud_update", "hs_update", "game_engine_update", "first_person_weapons_update",
    "antennas_update", "player_effect_update", "recorded_animations_update", "scenario_tick_update",
    "lua_scripting_tick", "game_allegiance_update",
    "render_interpolation_tick", "game_frame", "particles_update", "game_sound_update",
    "structure_visibility_compute", "render_sky", "lights_preprocess_scene", "structure_render_preprocess",
    "structure_render_lightmaps", "structure_render_diffuse_texture", "lights_render_diffuse",
    "structure_render_specular_lightmaps", "lights_render_specular", "structure_render_reflections",
    "structure_render_transparent_geometry", "structure_render_fog", "render_objects", "render_object_shadows",
    "render_particles", "particle_systems_render", "weather_particle_systems_render", "render_contrails_normal",
    "rasterizer_transparent_geometry_draw", "rasterizer_decals_draw", "structure_render_detail_objects",
    "rasterizer_lens_flares_draw", "interface_draw_screen", "render_ui_widgets", "rasterizer_frame_begin",
    "rasterizer_frame_end",
    "structure_visibility_find_objects", "render_model", "rasterizer_model_draw", "first_person_weapon_draw",
    "widgets_render",
    # (the Delta Guide's and the overlay's)
    "guide_update", "guide_process", "guide_render", "vita_ui_overlay_present", "posix_ui_font_advance",
    "ui_overlay_text", "ui_overlay_text_glow", "ui_overlay_text_width", "ui_style_panel", "ui_style_card", "config_string",
)
# the render's passes, wrapped in every build so that each draw is recorded
# with the pass it is in (platform/vita_render_pass.c; the frame split's
# wrappers of the same functions do it in a --vita-frame-split build): the
# Direct3D device's direct draw packets per pass (d3d8_gxm.c HALO_DIRECT)
RENDER_PASS_WRAPPED = (
    "render_sky", "structure_render_lightmaps", "structure_render_diffuse_texture", "lights_render_diffuse",
    "structure_render_specular_lightmaps", "lights_render_specular", "structure_render_reflections",
    "structure_render_transparent_geometry", "structure_render_fog", "render_objects", "render_object_shadows",
    "render_particles", "particle_systems_render", "weather_particle_systems_render", "render_contrails_normal",
    "rasterizer_transparent_geometry_draw", "rasterizer_decals_draw", "structure_render_detail_objects",
    "rasterizer_lens_flares_draw", "interface_draw_screen",
)
# the platform layer's units that read nothing of the game's through a
# pointer of no particular alignment, built without -fmax-type-align=1: the
# sound mixer (dsound_sdl.c, the Xbox's reverb with it), whose every float
# through a pointer otherwise goes through an integer register and a
# transfer - 50 to 96% of a core in the b30 fight (HALO_MIX_TIMING) on the
# A9. Its arithmetic is the same either way; the sound the game hands it is
# its own buffers' and the game's structures, naturally aligned
ALIGNED_PLATFORM_SOURCES = {"dsound_sdl.c"}
# --vita-frame-split funcs: the game's directories timed function by function
FRAME_SPLIT_FUNCS_DIRS = ("source/render/", "source/rasterizer/", "source/models/", "source/structures/",
                          "source/interface/", "source/effects/", "source/objects/", "source/math/")
DEVICE_SOURCES = {
    "d3d8_gxm.c", "vita_textures.c", "nv2a_psh_cg.c", "nv2a_vsh_cg.c", "blend_constant.c", "dynamic_resolution.c",
    "fill_stats.c",
}

VITA_LIBRARIES = [
    "SDL3", "SceGxm_stub", "SceDisplay_stub", "SceCtrl_stub", "SceAudio_stub", "SceAudioIn_stub",
    "SceSysmodule_stub", "SceShellSvc_stub", "SceHid_stub", "SceTouch_stub", "SceMotion_stub", "ScePower_stub",
    "SceAppUtil_stub", "SceAppMgr_stub", "SceCommonDialog_stub", "SceIme_stub", "SceKernelDmacMgr_stub",
    "SceShaccCg_stub", "SceAvPlayer_stub", "SceCamera_stub", "SceRtc_stub", "SceNet_stub", "SceNetCtl_stub", "ScePspnetAdhoc_stub",
    "SceLibKernel_stub", "SceKernelThreadMgr_stub", "pthread", "m", "c",
]


def _quote(path: Any) -> str:
    return shlex.quote(str(path).replace(os.sep, "/"))


def _vitasdk(sln: Any) -> Optional[Path]:
    for candidate in (getattr(sln.args, "vitasdk", None), os.environ.get("VITASDK"), Path.home() / "vitasdk"):
        if candidate and (Path(candidate) / "bin" / "arm-vita-eabi-gcc").is_file():
            return Path(candidate).expanduser().resolve()
    return None


def add_arguments(parser: Any) -> None:
    """the port's own configure.py options"""
    parser.add_argument("--vitasdk", metavar="DIR", type=Path,
                        help="VitaSDK for `ninja vita` (default: VITASDK or ~/vitasdk)")
    parser.add_argument("--vita-cc", metavar="BINARY", default="clang",
                        help="the clang that compiles the game for the Vita (default: clang)")
    parser.add_argument("--vita-title-id", metavar="ID",
                        help=f"the VPK's title ID (default {RELEASE_TITLE_ID} with --release, else {DEV_TITLE_ID})")
    parser.add_argument("--vita-data-folder", metavar="PATH",
                        help=f"the app's data folder on the card (default {RELEASE_DATA_DIRECTORY} with --release, "
                             f"else {DEV_DATA_DIRECTORY})")
    parser.add_argument("--vita-aligned", choices=["none", "hot"], default="none",
                        help="hot: the game's hot directories compiled without -fmax-type-align=1 (VITA_ALIGNED_DIRS); "
                             "none (the default): every game unit assumes nothing aligned. Not for a release: "
                             "--vita-alignment-check finds reads of the AI's and the animations' that are not")
    parser.add_argument("--vita-frame-split", nargs="?", const="device", choices=["steps", "device", "objects", "funcs"],
                        help="a test build that times the game thread's steps (steps), and the Direct3D device's "
                             "part of them (device, the default; its timing slows the device), or the steps and what "
                             "the tick's objects_update calls (objects; its timing slows the tick) "
                             "(platform/vita_frame_split.c; HALO_FRAME_TIMING=n in env.txt)")
    parser.add_argument("--vita-perf-log", action="store_true",
                        help="a test build with the game's frame timing hooks on (the engine's halo_perf_log.h; "
                             "platform/vita_perf_log.c): HALO_PERF_LOG=n in env.txt writes the frame's parts, a "
                             "tick's parts and the draw and object counts to halo.log every n frames")
    parser.add_argument("--vita-pgo-record", metavar="DIR", type=Path,
                        help="a build that records the profile the others are optimised with (pgo/vita.profdata; "
                             "tools/vita_pgo.md): instrumented, with LLVM's profile runtime from DIR "
                             "(compiler-rt/lib/profile of this clang's release). HALO_PROFILE_FRAMES=n in env.txt "
                             "writes profile.profraw to the data folder at the nth frame")
    parser.add_argument("--vita-alignment-check", action="store_true",
                        help="a test build that logs each place the game's hot directories (VITA_ALIGNED_DIRS) read "
                             "or write through a pointer less aligned than its type, with --vita-aligned hot "
                             "(host/vita_alignment_check.c)")
    parser.add_argument("--vita-test-runs", action="store_true",
                        help="a test build whose runs repeat: HALO_FIXED_STEP=1 moves the game's clock a tick a frame, "
                             "HALO_NETWORK_TEST plays automated games, and the card's file calls are timed "
                             "(HALO_CONSOLE_TEST_RUNS). Without it a --vita-halo2 build has the network test's host "
                             "for its menus' games alone (HALO_CONSOLE_MENU_HOST)")
    parser.add_argument("--vita-no-guide", action="store_true",
                        help="leave out the game list and the Delta Guide (GUIDE_FEATURES)")
    parser.add_argument("--vita-mcc", action="store_true",
                        help="MCC maps and the Delta Guide's WORKSHOP section (HALO_MCC=1; a work in progress on "
                             "the Vita: MCC maps' textures are not drawn by its renderer yet)")
    parser.add_argument("--vita-halo2", action="store_true",
                        help="the game's Halo 2 and Halo 3 modes (HALO_HALO2: port/linux/game/halo2) in this one "
                             "program, without Jolt's physics (the modes' own particle solver); the app's own "
                             "programs for them: --vita-all-games")
    parser.add_argument("--vita-halo2-device", action="store_true",
                        help="with --vita-halo2: the memory window sized for a real Vita and Halo 2's multiplayer "
                             "maps (HALO2_DEVICE_WINDOW: a smaller game heap, tag cache and contiguous memory); "
                             "without it the window is the 256 MB that only the emulator has room for")
    parser.add_argument("--vita-halo3-device", action="store_true",
                        help="with --vita-halo2: the memory window sized for a real Vita and Halo 3's multiplayer "
                             "maps (HALO3_DEVICE_WINDOW); not with --vita-halo2-device")
    parser.add_argument("--vita-all-games", action="store_true",
                        help="the whole app from this one configure: eboot.bin (Halo: Combat Evolved) and, built beside "
                             "it with their own memory windows, halo2.bin (--vita-halo2 --vita-halo2-device) and "
                             "halo3.bin (--vita-halo3-device), all three in warthog.vpk with one version, build "
                             "number and title ID. Not with --vita-halo2 or --vita-game-program")
    parser.add_argument("--vita-game-program", metavar="NAME=FILE", action="append",
                        help="another game's program put in the package beside eboot.bin: halo2.bin=FILE (an eboot.bin "
                             "built with --vita-halo2 --vita-halo2-device) and halo3.bin=FILE (--vita-halo3-device), "
                             "of the same version and title ID. The package's own eboot.bin is then built without "
                             "--vita-halo2 and plays Halo: Combat Evolved; CHOOSE A GAME starts the others")
    parser.add_argument("--vita-delta-standin", action="store_true",
                        help="a dev build whose HTTPS can be pointed at a stand-in for the site in env.txt "
                             "(HALO_DELTA_STANDIN, HALO_DELTA_STANDIN_PIN: host/vita_https.c); never with --release, "
                             "but for the updater's test build (--vita-update-test)")
    parser.add_argument("--vita-build-number", metavar="N", type=int, default=1,
                        help="the Vita's build count after the game's version, \"0.9.3 (build N)\" (default 1); "
                             "the updater's order of versions: an update is a release with a higher one")
    parser.add_argument("--vita-save-format", metavar="N", type=int, default=1,
                        help="the format of the saves this version writes (default 1). Raise it when a version "
                             "changes it, and give the same number to tools/vita_update_sign.py --save-format: the "
                             "updater copies the saves folder before such a version starts")
    parser.add_argument("--vita-unsafe", action="store_true",
                        help="the eboot.bin made without the safe flag (vita-make-fself -s): an app that may write "
                             "its own folder, where the updater keeps an update's files (host/vita_update.c). "
                             "VitaShell asks before it installs such an app")
    # the preview / beta switches (each one line to turn back: docs/vita-preview.md)
    parser.add_argument("--vita-preview", action="store_true",
                        help="the first public beta's shape, each part its own switch below unless given: "
                             + ", ".join(f"--{name.replace('_', '-')} {value}" for name, value in PREVIEW.items()))
    parser.add_argument("--vita-campaign", choices=["on", "off"],
                        help="off: Halo 2's and Halo 3's campaigns greyed, \"Campaign coming in a later update\", and no "
                             "campaign level ever loaded (VITA_CAMPAIGN_OFF; default on)")
    parser.add_argument("--vita-h3-hidden-maps", metavar="FILE,FILE",
                        help="Halo 3 maps left off every list and never loaded, by file name (VITA_H3_HIDDEN_MAPS; "
                             "default none)")
    parser.add_argument("--vita-h3-bots", metavar="DEFAULT,MOST",
                        help="the Halo 3 program's bots: those a game starts with when nobody set mpbots.count, and "
                             "the most that join (default 0,4)")
    parser.add_argument("--vita-h3-label", choices=["none", "early-access"],
                        help="the label beside Halo 3 on CHOOSE A GAME (default none)")
    parser.add_argument("--vita-update-channel", choices=["stable", "beta", "nightly"],
                        help="the updater's channel until the player picks one (default stable)")
    parser.add_argument("--vita-modes-setup", choices=["ready", "soon"], default="ready",
                        help="soon: Halo 2 and Halo 3 listed on CHOOSE A GAME and YOUR GAMES as \"Needs "
                             "Chupathingy's Vita setup, coming soon\", and not started, for a release out before the "
                             "PC's setup page (VITA_MODES_SETUP_SOON; default ready)")
    parser.add_argument("--vita-pc-play", choices=["on", "later"],
                        help="later: a Halo 2 / Halo 3 game left because a PC's build differs says \"Playing Halo 2 "
                             "and Halo 3 with PCs comes in the next update.\" (HALO_CONSOLE_STAMP_WORDS; such games "
                             "are left either way, by the build stamp); on: the engine's own words (default on)")
    parser.add_argument("--vita-pc-tool", choices=["setup", "chupathingy"],
                        help="what the Vita's screens tell players to open on the PC: setup = the release's own "
                             "\"Warthog Vita Setup\" tool (VITA_PC_TOOL_SETUP), chupathingy = desktop Chupathingy, Maps, "
                             "Set Up Your Vita (default chupathingy)")
    parser.add_argument("--vita-version-base", metavar="TEXT", default="",
                        help="the version the Vita shows in place of the game's VERSION, with the suffix after it: "
                             "\"0.9.3\" with \"-beta.1\" is 0.9.3-beta.1 (build N), Beta 1's name in its release "
                             "while VERSION reads 0.9.3a; the network's version (HALO_VERSION) and APP_VER stay VERSION's")
    parser.add_argument("--vita-version-suffix", metavar="TEXT", default="",
                        help="put after the game's version where the Vita shows it and in the update's list, "
                             "\"-beta.1\": 0.9.3-beta.1 (build N); the network's version is the game's own")
    parser.add_argument("--vita-update-test", action="store_true",
                        help="a build for the updater's tests: it takes updates signed with the test key "
                             "(include/halo_port_update_keys.h) from http:// addresses too, and reads the tests' "
                             f"switches in env.txt (host/vita_update.c); never with the title ID {RELEASE_TITLE_ID}")


def configure_inputs(port: ConsolePort) -> List[Path]:
    """Files whose change must re-run configure.py."""
    # (every folder of the port's: a file added in a subfolder of overrides/
    # changes that subfolder's time, not overrides/'s)
    # (only the ones that exist: game/ is optional, and git doesn't keep empty folders)
    folders = [port.path(name) for name in ("host", "platform", "include", "game", "overrides", "app0", "sce_sys", "update")]
    folders = [folder for folder in folders if folder.is_dir()]
    folders += [path for folder in folders if folder.is_dir() for path in folder.rglob("*") if path.is_dir()]
    return [*folders, port.path("build.py"),
            port.game_path(LINUX_SRC), port.game_path(LINUX_GAME), port.game_path(CONSOLE_GAME),
            port.game_path("port", "linux", "port.json")]


def _missing(n: Writer, text: str) -> None:
    n.comment("PlayStation Vita build (ninja vita): not available")
    n.rule(name="vita_missing", command=f"echo {shlex.quote('ninja vita needs: ' + text)} && exit 1",
           description="VITA not configured")
    n.build(outputs="vita", rule="vita_missing")
    n.newline()


def made_level_versions(game: Path) -> str:
    """the versions of the compiled levels' makers (the game's h3_level.h and
    h2_level.h), in host/vita_setup.c's order, for the program without the
    Halo 2 and Halo 3 modes: CHOOSE A GAME judges the card's levels by them
    when the two games' programs are beside it"""
    names = [("h3_level.h", "H3_LEVEL_BSP_VERSION"), ("h3_level.h", "H3_LEVEL_BITMAPS_VERSION"),
             ("h3_level.h", "H3_LEVEL_LIGHT_VERSION"), ("h3_level.h", "H3_LEVEL_MAKE_VERSION"),
             ("h2_level.h", "H2_MAKE_VERSION"), ("h2_level.h", "H2_VITA_MAPS_FORMAT")]
    values = []
    for header, name in names:
        found = re.search(rf"\b{name}\s*=\s*(\d+)", (game / LINUX_GAME / "halo2" / header).read_text(errors="replace"))
        if not found:
            raise SystemExit(f"Vita: {name} not found in the game's {header}")
        values.append(found.group(1))
    return ",".join(values)


def vita_version(sln: Any, args: Any = None) -> str:
    """the version the Vita says it is: the game's VERSION and the Vita's
    build count after it, as the other Warthog ports say theirs ("0.9.1a
    (build 7)" on the Switch)"""
    number = getattr(args or sln.args, "vita_build_number", 1)
    suffix = getattr(args or sln.args, "vita_version_suffix", "") or ""
    base = getattr(args or sln.args, "vita_version_base", "") or base_version()
    return f"{base}{suffix} (build {number})"


def app_version() -> str:
    """param.sfo's APP_VER ("NN.NN": what the LiveArea shows), from the game's
    VERSION as vita_version's is: 0.9.3 is 00.93. It has no room for the
    build count, which the app's own screens say"""
    found = re.match(r"(\d+)\.(\d+)\.(\d+)", base_version())
    if not found or int(found.group(1)) > 99 or int(found.group(2)) > 9 or int(found.group(3)) > 9:
        raise SystemExit(f"Vita: the game's version {base_version()!r} does not fit param.sfo's APP_VER")
    return f"{int(found.group(1)):02d}.{found.group(2)}{found.group(3)}"


class _Once:
    """build.ninja's writer for an app of several programs: a rule, and a
    file made once for all of them (the generated headers and sources), is
    written the first time it is asked for and passed over after"""

    def __init__(self, writer: Writer) -> None:
        self.writer = writer
        self.rules: Set[str] = set()
        self.outputs: Set[str] = set()

    def rule(self, **arguments: Any) -> None:
        if arguments["name"] not in self.rules:
            self.rules.add(arguments["name"])
            self.writer.rule(**arguments)

    def build(self, **arguments: Any) -> None:
        outputs = arguments["outputs"]
        key = " ".join(str(output) for output in (outputs if isinstance(outputs, (list, tuple)) else [outputs]))
        if key not in self.outputs:
            self.outputs.add(key)
            self.writer.build(**arguments)

    def __getattr__(self, name: str) -> Any:
        return getattr(self.writer, name)


def generate(n: Writer, sln: Any, port: ConsolePort) -> None:
    sdk = _vitasdk(sln)
    if not sdk:
        _missing(n, "VitaSDK (--vitasdk DIR or VITASDK; port/vita/README.md)")
        return
    once = _Once(n)
    build_dir: Path = sln.build_dir / "vita"
    programs = []
    if getattr(sln.args, "vita_all_games", False):
        if (getattr(sln.args, "vita_game_program", None) or
                any(getattr(sln.args, name, False) for name in ("vita_halo2", "vita_halo2_device", "vita_halo3_device"))):
            raise SystemExit("--vita-all-games builds the Halo 2 and Halo 3 programs itself: not with --vita-halo2, "
                             "--vita-halo2-device, --vita-halo3-device or --vita-game-program")
        for name, folder, window in GAME_PROGRAMS:
            arguments = argparse.Namespace(**vars(sln.args))
            arguments.vita_halo2 = True
            setattr(arguments, window, True)
            programs.append((name, _program(once, sln, port, sdk, arguments, build_dir / folder, None)))
    _program(once, sln, port, sdk, sln.args, build_dir, programs)


def _program(n: Any, sln: Any, port: ConsolePort, sdk: Path, args: Any, build_dir: Path,
             programs: Optional[List[Any]]) -> Path:
    """one program's build, its eboot.bin's path returned: with args'
    options, in build_dir. programs: None for another game's program
    (--vita-all-games), which is built and no more; else the package is
    made around this one, with those programs (name, eboot.bin) in it"""
    game = port.game
    port_dir = port.root
    TLSF_DIR = port_dir / "third_party" / "tlsf"
    sysroot = sdk / "arm-vita-eabi"
    obj_dir = build_dir / "obj"
    # (what tools generate from the repositories' own files: once, for every program)
    gen_dir = sln.build_dir / "vita" / "gen"
    prefix_header = port_dir / "include" / "halo_vita_prefix.h"
    semantics_header = gen_dir / "halo_msvc_semantics.h"
    platform_semantics_header = gen_dir / "platform_msvc_semantics.h"
    release = bool(getattr(sln, "port_release", False))
    title_id = getattr(args, "vita_title_id", None) or (RELEASE_TITLE_ID if release else DEV_TITLE_ID)
    if not re.fullmatch(r"[A-Z]{4}\d{5}", title_id):
        raise SystemExit(f"--vita-title-id {title_id!r}: four capital letters and five digits")
    data_directory = getattr(args, "vita_data_folder", None) or (
        RELEASE_DATA_DIRECTORY if release else DEV_DATA_DIRECTORY)
    if not re.fullmatch(r"ux0:data/[A-Za-z0-9_.-]{1,48}", data_directory):
        raise SystemExit(f"--vita-data-folder {data_directory!r}: a folder in ux0:data")
    title = TITLE if release else DEV_TITLE
    n.comment(f"Vita app: {title_id} ({title}), data in {data_directory}")

    n.comment("PlayStation Vita build (ninja vita); see port/vita/README.md")
    n.variable("vita_cc", getattr(args, "vita_cc", "clang"))
    n.variable("vita_sdk_bin", _quote(sdk / "bin"))
    n.rule(name="vita_cc", command="$vita_cc -MMD -MF $out.d $cflags -c $in -o $out",
           description="VITA CC $out", depfile="$out.d", deps="gcc")
    n.rule(name="vita_host_cc", command="$vita_sdk_bin/arm-vita-eabi-gcc -MMD -MF $out.d $cflags -c $in -o $out",
           description="VITA HOST CC $out", depfile="$out.d", deps="gcc")
    n.rule(name="vita_msvc_semantics",
           command=f"$python {_quote(game / 'tools' / 'linux_msvc_semantics.py')} --output $out $scan",
           description="VITA MSVC SEMANTICS $out", restat=True)
    # (the game's assets with the Vita's own menu files in the game's place:
    # tools/vita_menus.py, tools/vita_embed_assets.py)
    embed_tool = port_dir.parent.parent / "tools" / "vita_embed_assets.py"
    menus_tool = port_dir.parent.parent / "tools" / "vita_menus.py"
    n.rule(name="vita_embed_assets", command=f"$python {_quote(embed_tool)} $out",
           description="VITA EMBED $out")

    game_headers = port.game_headers()
    xdk_headers = sorted((game / XDK_INCLUDE).glob("*.h"))
    n.build(outputs=semantics_header, rule="vita_msvc_semantics",
            implicit=[game / "tools" / "linux_msvc_semantics.py", *xdk_headers, *game_headers],
            variables={"scan": f"--all-inlines --tags {_quote(game / 'source')} --inlines {_quote(game / 'source')} "
                               f"--inlines {_quote(game / XDK_INCLUDE)}"})
    n.build(outputs=platform_semantics_header, rule="vita_msvc_semantics",
            implicit=[game / "tools" / "linux_msvc_semantics.py", *xdk_headers],
            variables={"scan": f"--inlines {_quote(game / XDK_INCLUDE)}"})
    hud_assets = gen_dir / "hud_hires_assets.c"
    n.build(outputs=hud_assets, rule="vita_embed_assets",
            implicit=[game / "tools" / "embed_assets.py", game / "tools" / "port_settings.py", embed_tool, menus_tool])

    # The port's overrides of the game's files (port/vita/overrides, laid out
    # as the game is), compiled in the game file's place with its flags, so
    # that the submodule stays at upstream's commit; overrides/README.md
    # says what each is for
    overrides_dir = port_dir / "overrides"
    overrides_left: Set[str] = {path.relative_to(overrides_dir).as_posix() for path in overrides_dir.rglob("*")
                                if path.is_file() and path.suffix in (".c", ".h")} if overrides_dir.is_dir() else set()
    header_folders = ("source/cseries", "source/objects", "source/physics", "source/scenario", "port/linux/src",
                      "port/linux/include", "port/linux/game")
    # (and source itself, for the game's "scenario/scenario.h" form)
    override_includes = " ".join(f"-I{_quote(overrides_dir / where)}" for where in ("source",) + header_folders
                                 if (overrides_dir / where).is_dir())
    # (a header override is found first in those folders: in use)
    overrides_left -= {name for name in overrides_left if name.endswith(".h") and name.rsplit("/", 1)[0] in header_folders}
    additions = {name for name in overrides_left if name.startswith("port/linux/game/") and name.endswith(".c")
                 and not (game / name).is_file()}

    def override_of(source: Path) -> Path:
        name = port.game_relative(source)
        if name in overrides_left:
            overrides_left.discard(name)
            return overrides_dir / name
        return source

    # link-time optimisation of the clang side (configure.py --lto full or
    # thin, Halo CE Vita's way): the game and platform objects are bitcode,
    # partially linked into one relocatable object by lld and optimised as
    # one module at -O2, then linked with the Vita side by VitaSDK's GCC.
    # lld -r leaves the game's common symbols (-fcommon) common for the final
    # link, but also writes a COMMON section of their size that no symbol is
    # in, which the final link would place in .bss besides them: removed.
    # The wrapped functions that the clang side defines are wrapped inside
    # the module too, before its calls to them are resolved
    lto = getattr(sln, "port_lto", "off") != "off"
    split_wraps = (*FRAME_SPLIT_WRAPPED, *(FRAME_SPLIT_OBJECTS_WRAPPED
                                         if getattr(args, "vita_frame_split", None) == "objects" else ()))
    pass_wraps = split_wraps if getattr(args, "vita_frame_split", False) else RENDER_PASS_WRAPPED
    lto_wraps = ["D3DTexture_LockRect", *pass_wraps]
    n.rule(name="vita_lto",
           command=("ld.lld -r -m armelf_linux_eabi --lto-O2 -mllvm -mcpu=cortex-a9 -mllvm -float-abi=hard "
                    "-mllvm -emulated-tls " + " ".join(f"--wrap={name}" for name in lto_wraps) +
                    " -o $out @$out.rsp && $vita_sdk_bin/arm-vita-eabi-objcopy --remove-section=COMMON $out"),
           description="VITA LTO $out", rspfile="$out.rsp", rspfile_content="$in_newline")
    objects: List[Path] = []
    clang_objects: List[Path] = []
    clang_implicit = [prefix_header, semantics_header, platform_semantics_header, *xdk_headers]

    def add(source: Path, rule: str, cflags: str, implicit: List[Path] = ()) -> None:
        obj = (obj_dir / "gen" / source.name if gen_dir in source.parents
               else port.output_path(obj_dir, source)).with_suffix(".o")
        (clang_objects if rule == "vita_cc" and lto else objects).append(obj)
        n.build(outputs=obj, rule=rule, inputs=source,
                implicit=(clang_implicit if rule == "vita_cc" else []) + list(implicit),
                variables={"cflags": cflags + (" -flto" if rule == "vita_cc" and lto else "")})

    guide = not getattr(args, "vita_no_guide", False)
    standin = bool(getattr(args, "vita_delta_standin", False))
    update_test = bool(getattr(args, "vita_update_test", False))
    if update_test and title_id == RELEASE_TITLE_ID:
        raise SystemExit(f"--vita-update-test: never the release's app ({RELEASE_TITLE_ID}), whose updates are "
                         "signed with the release key alone")
    # (the updater's test build may have the stand-in too, with --release's
    # optimisation: it is never the release's app)
    if standin and ((release and not update_test) or not guide):
        raise SystemExit("--vita-delta-standin: a dev build with the Guide only")
    mcc = bool(getattr(args, "vita_mcc", False))
    if mcc and not guide:
        raise SystemExit("--vita-mcc: with the Guide only")
    halo2 = bool(getattr(args, "vita_halo2", False))
    defines = [*console_defines(sln), *CONSOLE_FEATURES, *(GUIDE_FEATURES if guide else []),
               *(["-DHALO_MCC=1", "-DMCC_MAPS_MAXIMUM=256"] if mcc else []),
               *(["-DHALO_HALO2"] if halo2 else [])]
    # (the Halo 2 and Halo 3 modes' units allocate from the game's heap in
    # the window, where a 32-bit field can hold their pointers
    # (h2_host_compat.c): 128 MB of it in place of 48, a 256 MB window, and
    # a C heap of 24 MB in place of 40, host/vita_main.c)
    halo2_device = bool(getattr(args, "vita_halo2_device", False))
    halo3_device = bool(getattr(args, "vita_halo3_device", False))
    if (halo2_device or halo3_device) and not halo2:
        raise SystemExit("--vita-halo2-device, --vita-halo3-device: with --vita-halo2 only")
    if halo2_device and halo3_device:
        raise SystemExit("--vita-halo2-device or --vita-halo3-device, not both: the window is one size")
    device_window = HALO2_DEVICE_WINDOW if halo2_device else HALO3_DEVICE_WINDOW if halo3_device else None
    if halo2:
        low = device_window["low"] if device_window else "0x78000000U"
        defines = [f"-DHALO_CONSOLE_WINDOW_LOW={low}" if flag.startswith("-DHALO_CONSOLE_WINDOW_LOW=") else flag
                   for flag in defines]
        if device_window:
            defines += [f"-DHALO_CONSOLE_WINDOW_HIGH={device_window['high']}",
                        f"-DHALO_CONSOLE_HALO2_TAG_CACHE_SIZE={device_window['tag_cache']}"]
            # a device build's stacks: 2 MB each for the tick's thread and a
            # Halo 3 level's make, 8 MB each elsewhere. A thread's stack is
            # user RAM for as long as the thread lives; on Guardian (HALO_STACK_LOG=1
            # in env.txt) the game thread went 101 KB deep, the tick 99 KB, the
            # make 196 KB. The game thread's 2 MB: host/vita_main.c
            defines = ["-DHALO_CONSOLE_TICK_OVERLAP_STACK_SIZE=0x200000UL"
                       if flag.startswith("-DHALO_CONSOLE_TICK_OVERLAP_STACK_SIZE=") else flag for flag in defines]
            defines.append("-DHALO_CONSOLE_H3_MAKE_STACK_BYTES=0x200000")
            # and the two multi-core workers' 256 KB (1 MB elsewhere; 4 KB deep on
            # Guardian): chupathingyce mt_pool.c
            defines.append("-DHALO_CONSOLE_MT_POOL_STACK_BYTES=0x40000")
            # and the game's own threads at least 256 KB, not 1 MB (three of
            # them on Guardian, 4 KB deep each): chupathingyce xbox_kernel.c
            defines.append("-DHALO_CONSOLE_XBOX_THREAD_MINIMUM_STACK=0x40000")
        if halo2_device or halo3_device:
            # the multiplayer bots and their map navigation, which every
            # console build leaves out for memory (halo_port_features.h): on
            # Halo 2's multiplayer maps they fit the device build's memory
            # (the same user RAM free, the game heap 0.4-1 MB more). At most
            # 4 join: on a Vita, Lockout and Coagulation play at a 31 and 36
            # fps median with 4, at 27 and 32 with 8 (the lowest 10 s 16-19).
            # The Halo 3 device build has them too (the same bots' code).
            # mpbots.count is 0 unless set
            most = int(preview_settings(args)["vita_h3_bots"].split(",")[1]) if halo3_device else 4
            defines += ["-DHALO_MPBOTS=1", "-DHALO_AI_NAV=1", f"-DMPBOTS_WANTED_MOST={most}"]
    # a release build is the release-style build too: the debug decomp's
    # asserts compiled out as retail compiled them out, but for the memory
    # checks (configure.py --console-no-debug-asserts), and the busiest
    # units' accessors inline (b30 on the Vita: 8.8 -> 10.5 frames a second).
    # A dev build keeps them, to stop at the first that fails
    if release and "-DHALO_CONSOLE_NO_DEBUG_ASSERTS" not in defines:
        defines.append("-DHALO_CONSOLE_NO_DEBUG_ASSERTS")
    if getattr(args, "vita_test_runs", False):
        defines.append("-DHALO_CONSOLE_TEST_RUNS")
    elif halo2:
        # (Halo 2's menus host their games through the network test's host:
        # that unit built for them alone, none of the tests' settings read -
        # the game's halo_port_features.h)
        defines.append("-DHALO_CONSOLE_MENU_HOST")
    # (the Halo 2 and Halo 3 programs: a host with no other machine in its game
    # runs three ticks a frame at most - the game slows where its ticks cost
    # more than the Vita has, in place of a frame a second; game_time.c)
    if getattr(args, "vita_halo2", False):
        defines.append("-DHALO_CONSOLE_HOST_ALONE_TICKS=3")
    # (the preview switches: build.py's PREVIEW)
    preview = preview_defines(args, halo3_device)
    defines += preview
    # (--vita-perf-log: the game's own frame timing hooks, halo_perf_log.h, on;
    # platform/vita_perf_log.c keeps the times, HALO_PERF_LOG=n in env.txt logs them)
    if getattr(args, "vita_perf_log", False):
        defines.append("-DHALO_PERF_LOG")
    sysroot_flags = [f"--sysroot={_quote(sysroot)}", f"-isystem {_quote(sysroot / 'include')}"]
    abi = " ".join([*TARGET_FLAGS, *ABI_FLAGS, *sysroot_flags, *defines])
    # (the game's own version, which its network and Delta read, and the
    # Vita's, which its screens and halo.log say)
    version_define = (f"'-DHALO_VERSION=\"{version()}\"' "
                      f"'-DHALO_VITA_VERSION_TEXT=\"{vita_version(sln, args)}\"'")
    file_names = f"-fmacro-prefix-map={_quote(game.as_posix() + '/')}=" if game != Path(".") else ""
    sdk_flags = f"-idirafter {_quote(game / XDK_INCLUDE)}"
    config = port.load_port_config()

    # ---------- the game
    game_cflags = " ".join([
        abi, " ".join(GAME_FLAGS), file_names,
        f"-include {_quote(prefix_header)}", f"-include {_quote(semantics_header)}",
        override_includes,
        f"-iquote {_quote(game)}",
        f"-I{_quote(port_dir / 'include')}",
        f"-I{_quote(game / LINUX_INCLUDE)}",
        f"-I{_quote(game / CONSOLE_INCLUDE)}",
        f"-iquote {_quote(game / LINUX_GAME)}",
        *([f"-iquote {_quote(game / LINUX_GAME / 'halo2')}"] if halo2 else []),
        port.game_defines_and_includes(config, _quote),
        sdk_flags,
    ])
    # profile-guided optimisation of the game's and the platform's units, from
    # the Vita's own profile, or one named with configure.py --pgo-profile
    # (the game's pgo/ profiles are the desktops')
    profile = getattr(sln, "port_pgo_profile", None)
    record = getattr(args, "vita_pgo_record", None)
    alignment_check = bool(getattr(args, "vita_alignment_check", False))
    if not profile and VITA_PROFILE.is_file() and not alignment_check and not getattr(args, "vita_frame_split", None):
        profile = VITA_PROFILE
    profile_flags = ""
    if record:
        profile_flags = " -fprofile-generate -mllvm -disable-vp"
    elif profile and getattr(sln, "port_pgo", "use") != "off":
        profile = Path(profile).resolve()
        n.comment(f"profile-guided optimisation of the game from {profile}")
        profile_flags = f" -fprofile-use={_quote(profile)} " + " ".join(PROFILE_USE_FLAGS)
        clang_implicit.append(profile)
    game_cflags += profile_flags
    for source, flags in port.game_units(sln, config):
        cflags = " ".join([game_cflags, *flags])
        # the process's main is the host's (port/vita/host/vita_main.c)
        name = port.game_relative(source)
        if name == "source/shell/shell_xbox.c":
            cflags += " -Dmain=halo_main"
        if (getattr(args, "vita_aligned", "none") == "hot" and name.startswith(VITA_ALIGNED_DIRS) and
                name not in VITA_ALIGNED_EXCEPTIONS):
            cflags = cflags.replace(" -fmax-type-align=1 ", " ")
            if alignment_check:
                cflags += ALIGNMENT_CHECK_FLAGS
        # (--vita-frame-split funcs: the render's units timed function by
        # function on the game thread, platform/vita_frame_split.c)
        if getattr(args, "vita_frame_split", None) == "funcs" and name.startswith(FRAME_SPLIT_FUNCS_DIRS):
            cflags += " -finstrument-functions-after-inlining"
        add(override_of(source), "vita_cc", cflags)
    # (the game's port units: the module manifest's port-game set - port/linux/game and port/common's game folders, as
    # the desktop builds take them)
    for source in manifest(game).units("port-game"):
        add(override_of(source), "vita_cc", game_cflags)
    # the dedicated server's units, which the game list's builds share (its
    # game type parser, the probe), as every build with the game list has them
    if guide:
        # (port/linux/host: the module manifest's director set)
        for source in manifest(game).units("director"):
            add(override_of(source), "vita_cc", f"{game_cflags} -I{_quote(game / 'port' / 'linux' / 'host')}")
    # the Halo 2 and Halo 3 modes' units (the manifest's halo2 set), as the
    # desktop builds compile them: h2_port.h ahead of each, the WMA decoder
    if halo2:
        halo2_dir = game / LINUX_GAME / "halo2"
        wma_dir = game / "port" / "third_party" / "ffmpeg-wma"
        halo2_cflags = (f"{game_cflags} -iquote {_quote(halo2_dir)} -DHALO2_UNIT -DHALO_H2_WMA -I{_quote(wma_dir)} "
                        f"-I{_quote(port_dir / 'include')} -idirafter {_quote(port_dir / 'include' / 'posix')} "
                        f"-include {_quote(halo2_dir / 'h2_port.h')}")
        for source in manifest(game).units("halo2"):
            add(source, "vita_cc", halo2_cflags)
        # (MCC's Halo CE sounds' CELT decoder, fsb_celt.c: its stand-ins alone - no decoder on the Vita)
        for source in manifest(game).units("halo2-celt"):
            add(source, "vita_cc", f"{halo2_cflags} -DHALO_OGG_SOUND_NO_DECODER")
        add(wma_dir / "wma_decoder.c", "vita_cc", " ".join([abi, "-std=gnu11", "-O2", "-w"]))
    for name in sorted(additions):
        overrides_left.discard(name)
        add(overrides_dir / name, "vita_cc", game_cflags)
    for source in sorted((port_dir / "game").glob("*.c")):
        add(source, "vita_cc", f"{game_cflags} -I{_quote(game / CONSOLE_LINK)}" +
            (f" -iquote {_quote(game / LINUX_GAME / 'halo2')}" if halo2 else ""))
    add(game / CONSOLE_LINK / "console_link_panel.c", "vita_cc", f"{game_cflags} -I{_quote(game / CONSOLE_LINK)}")

    # ---------- the platform layer shared with the desktop
    platform_cflags = " ".join([
        abi, " ".join(PLATFORM_FLAGS), version_define, file_names,
        f"-include {_quote(prefix_header)}", f"-include {_quote(platform_semantics_header)}",
        override_includes,
        f"-iquote {_quote(game)}",
        f"-I{_quote(game / LINUX_SRC)}",
        f"-I{_quote(port_dir / 'include')}",
        f"-I{_quote(game / LINUX_INCLUDE)}",
        f"-I{_quote(game / CONSOLE_INCLUDE)}",
        f"-I{_quote(game / TOML_DIR)}", f"-I{_quote(game / EXPAT_DIR)}", f"-I{_quote(game / KCP_DIR)}",
        f"-I{_quote(game / QRCODEGEN_DIR)}", f"-I{_quote(game / MONOCYPHER_DIR)}", f"-I{_quote(game / ZLIB_DIR)}",
        f"-I{_quote(game / STB_DIR)}",
        f"-I{_quote(game / 'source')} -I{_quote(game / 'source' / 'cseries')}",
        sdk_flags,
        f"-idirafter {_quote(port_dir / 'include' / 'posix')}",
    ])
    platform_cflags += profile_flags
    # a device build of the modes: the render worker's and the texture
    # decoder's stacks 256 KB (1 MB elsewhere; 12 KB and 4 KB deep on
    # Guardian): platform/d3d8_gxm.c, platform/vita_textures.c
    if halo2 and device_window:
        platform_cflags += " -DHALO_VITA_RENDER_WORKER_STACK_BYTES=0x40000 -DHALO_VITA_DECODER_STACK_BYTES=0x40000"
    platform_cflags += f" '-DVITA_DATA_DIRECTORY=\"{data_directory}\"'"
    https_defines = " ".join(["-DHALO_CONSOLE_HTTPS", *console_https_flags(game)])
    posix_cflags = " ".join(HOST_FLAGS + [
        *defines, "-std=gnu11", "-D_GNU_SOURCE", "-fsigned-char", "-ffp-contract=off", version_define,
        f"-I{_quote(game / LINUX_SRC)}", f"-I{_quote(game / STB_DIR)}",
        f"-idirafter {_quote(port_dir / 'include' / 'posix')}",
        f"-include {_quote(port_dir / 'include' / 'posix' / 'vita_posix.h')}",
    ])
    # (the platform layer's units: the module manifest's platform set - port/linux/src and port/common's host folders,
    # as the desktop builds take them -; Delta's services below)
    for source in manifest(game).units("platform"):
        if "delta_services" in source.parts:
            continue
        if source.name in REPLACED_PLATFORM_SOURCES or source.name in MCC_REPLACED_PLATFORM_SOURCES:
            continue
        # (with MCC maps, built with the Steam content client below)
        if mcc and source.name == "steam_bridge_pipe.c":
            continue
        if source.name.startswith("posix_"):
            # (posix_*.c talk to the C library alone: the SDK's ABI, as the
            # Vita side has it, without the game's headers)
            add(override_of(source), "vita_host_cc", f"{posix_cflags}")
            continue
        profile_id = " -DHALO_CONSOLE_PROFILE_ID" if source.name == "delta_peer_game.c" else ""
        extra = f" {https_defines}" if source.name in ("delta.c", "delta_peer_game.c") else ""
        cflags = platform_cflags + extra + profile_id
        if source.name in ALIGNED_PLATFORM_SOURCES:
            cflags = cflags.replace(" -fmax-type-align=1 ", " ")
        add(override_of(source), "vita_cc", cflags)
    # Delta's services and their Halo CE adapter (port/linux/src/delta_services:
    # the manifest's platform set's units there; the Halo 2 and Halo 3 modes'
    # adapters are those modes' set)
    for source in manifest(game).units("platform"):
        if "delta_services" in source.parts:
            add(source, "vita_cc", platform_cflags)
    add(game / CONSOLE_LINK / "console_link.c", "vita_cc", f"{platform_cflags} -I{_quote(game / CONSOLE_LINK)}")
    add(hud_assets, "vita_cc", platform_cflags)
    if guide:
        # the overlay's fonts and button icons (posix_ui_font.c's) sized for
        # the Vita: tools/vita_embed_fonts.py
        ui_fonts = gen_dir / "ui_fonts.c"
        fonts_tool = port_dir.parent.parent / "tools" / "vita_embed_fonts.py"
        n.rule(name="vita_embed_fonts", command=f"$python {_quote(fonts_tool)} $out", description="VITA EMBED $out")
        n.build(outputs=ui_fonts, rule="vita_embed_fonts", implicit=[game / "tools" / "embed_assets.py", fonts_tool])
        add(ui_fonts, "vita_cc", platform_cflags)
        # the game list's requests over the consoles' HTTPS
        add(game / "port" / "console" / "https" / "console_browser_http.c", "vita_cc",
            f"{platform_cflags} -I{_quote(game / 'port' / 'console' / 'https')}")
    # the port's units in the platform layer's terms: the Vita's Direct3D
    # device on GXM and its Cg translators, which read the game's xgpu.h
    # with the Vita's own pixel shader key (include/vita_xgpu_game.h)
    frame_split = bool(getattr(args, "vita_frame_split", False))
    for source in sorted((port_dir / "platform").glob("*.c")):
        if source.name == "vita_alignment_test.c":
            if alignment_check:
                add(source, "vita_cc", platform_cflags.replace(" -fmax-type-align=1 ", " ") + ALIGNMENT_CHECK_FLAGS)
            continue
        if source.name == "vita_frame_split.c" and not frame_split:
            continue
        if source.name == "vita_render_pass.c" and frame_split:
            continue
        instrument = (" -finstrument-functions-after-inlining"
                      if getattr(args, "vita_frame_split", None) in ("device", "funcs") and source.name in DEVICE_SOURCES
                      else "")
        if source.name == "vita_frame_split.c" and getattr(args, "vita_frame_split", None) == "objects":
            instrument += " -DVITA_FRAME_SPLIT_OBJECTS"
        if source.name == "vita_frame_split.c" and getattr(args, "vita_frame_split", None) == "funcs":
            instrument += " -DVITA_FRAME_SPLIT_FUNCS"
        add(source, "vita_cc", f"{platform_cflags} -I{_quote(port_dir / 'host')} "
                               f"-include {_quote(port_dir / 'include' / 'vita_xgpu_game.h')} "
                               f"-include {_quote(port_dir / 'include' / 'vita_glue.h')}{instrument}")

    # ---------- third-party libraries, with the platform layer's ABI
    third_party = " ".join([abi, "-std=gnu11", "-w"])
    # (the consoles' Mbed TLS, with what the Workshop's Steam content client
    # needs too in a --vita-mcc build: include/vita_mbedtls_config.h)
    tls_flags = [flag.replace('\\"console_mbedtls_config.h\\"', '\\"vita_mbedtls_config.h\\"')
                 for flag in console_https_flags(game)] + [f"-I{_quote(port_dir / 'include')}"]
    if mcc:
        tls_flags.append("-DVITA_STEAM_CONTENT")
    https_cflags = " ".join([*TARGET_FLAGS, *sysroot_flags, "-std=gnu11", "-w", "-Os", *tls_flags])
    # (a dev build's stand-in for the site: its key taken for the site's name,
    # console_https_trust_for_tests; host/vita_https.c)
    if standin:
        https_cflags += " -DCONSOLE_HTTPS_TESTS"
    for source in console_https_sources():
        add(game / source, "vita_cc", https_cflags)
    if mcc:
        # the Workshop's own Steam content client (sign-in by QR, items from
        # Steam's content servers: port/linux/src/steam_content), plugged in
        # as the Steam bridge's installer (steam_bridge_pipe.c), with the
        # consoles' Mbed TLS, zlib, Zstandard's decoder and the LZMA SDK's
        # (the content client with the same flags as the Mbed TLS it shares
        # structures with: the C library's ABI, not the game's; only plain
        # types cross to steam_bridge_pipe.c, built as the platform layer)
        add(game / LINUX_SRC / "steam_bridge_pipe.c", "vita_cc",
            " ".join([platform_cflags, "-DHALO_STEAM_CONTENT", f"-I{_quote(game / QRCODEGEN_DIR)}"]))
        steam_flags = " ".join([https_cflags, "-D_GNU_SOURCE", "-DHALO_MCC=1", "-DHALO_GAME_BROWSER", "-DHALO_STEAM_CONTENT",
                                "-DSC_SECRET_FILE_ONLY", f"-I{_quote(game / LINUX_SRC)}", f"-I{_quote(game / ZLIB_DIR)}",
                                f"-I{_quote(game / 'port' / 'third_party' / 'zstd' / 'lib')}",
                                f"-I{_quote(game / 'port' / 'third_party' / 'lzma')}", *ZLIB_DEFINES])
        for source in sorted((game / LINUX_SRC / "steam_content").glob("*.c")):
            add(source, "vita_cc", steam_flags)
        add(game / "port" / "third_party" / "lzma" / "LzmaDec.c", "vita_cc", third_party)
        zstd_lib = game / "port" / "third_party" / "zstd" / "lib"
        for name in ("common/debug.c", "common/entropy_common.c", "common/error_private.c", "common/fse_decompress.c", "common/xxhash.c",
                     "common/zstd_common.c", "decompress/huf_decompress.c", "decompress/zstd_ddict.c",
                     "decompress/zstd_decompress.c", "decompress/zstd_decompress_block.c"):
            add(zstd_lib / name, "vita_cc", " ".join([third_party, "-DZSTD_DISABLE_ASM=1", "-DZSTD_LEGACY_SUPPORT=0", "-DZSTD_TRACE=0",
                                                    "-DDEBUGLEVEL=0", f"-I{_quote(zstd_lib)}"]))
    add(game / TOML_DIR / "tomlc17.c", "vita_cc", third_party)
    for name in EXPAT_SOURCES:
        add(game / EXPAT_DIR / name, "vita_cc", f"{third_party} -I{_quote(game / EXPAT_DIR)}")
    add(game / KCP_DIR / "ikcp.c", "vita_cc", third_party)
    add(game / QRCODEGEN_DIR / "qrcodegen.c", "vita_cc", third_party)
    # (Monocypher's own word-aligned loads: the game's -fmax-type-align=1
    # would make Argon2 crawl)
    for name in ("monocypher.c", "monocypher-ed25519.c"):
        add(game / MONOCYPHER_DIR / name, "vita_cc", third_party.replace("-fmax-type-align=1", ""))
    for name in ZLIB_SOURCES:
        add(game / ZLIB_DIR / name, "vita_cc", " ".join([third_party, *ZLIB_DEFINES]))
    musl_math = " ".join([third_party, f"-I{_quote(game / MUSL_MATH_DIR / 'include')}",
                          f"-include {_quote(game / MUSL_MATH_DIR / 'include' / 'libm.h')}"])
    for source in sorted((game / MUSL_MATH_DIR / "src").glob("*.c")):
        add(source, "vita_cc", musl_math)

    # ---------- the Vita side, with the SDK's ABI
    # (the games the program plays, for CHOOSE A GAME - host/vita_setup.c: a
    # bit each, Halo: Combat Evolved, Halo 2, Halo 3. A device window fits
    # its own game; the emulator's 256 MB one both)
    program_games = 1 if not halo2 else 3 if halo2_device else 5 if halo3_device else 7
    host_cflags = " ".join(HOST_FLAGS + (["-DHALO_HALO2"] if halo2 else []) +
                           (["-DVITA_FILE_TIMES", "-DVITA_TEST_RUNS"] if getattr(args, "vita_test_runs", False) else []) +
                           preview + (["-DVITA_MODES_SETUP_SOON=1"] if getattr(args, "vita_modes_setup", "ready") == "soon"
                                      else []) + [
        f"-DVITA_PROGRAM_GAMES={program_games}", f"-DVITA_MADE_LEVEL_VERSIONS={made_level_versions(game)}"] +
                           (["-DHALO_VITA_SMALL_BUFFERS"] if getattr(args, "vita_halo2_device", False) or
                            getattr(args, "vita_halo3_device", False) else []) + [
        version_define,
        f"'-DVITA_TITLE_ID=\"{title_id}\"'",
        f"'-DVITA_DATA_DIRECTORY=\"{data_directory}\"'",
        f"-I{_quote(port_dir / 'include')}",
        f"-I{_quote(port_dir / 'host')}",
        f"-I{_quote(game / LINUX_SRC)}",
        f"-I{_quote(game / MONOCYPHER_DIR)}",
        f"-I{_quote(game / 'port' / 'console' / 'https')}",
        *(["-DVITA_GAME_LIST"] if guide else []),
        *(["-DVITA_DELTA_STANDIN", "-DCONSOLE_HTTPS_TESTS"] if standin else []),
        f"-DVITA_BUILD_NUMBER={int(getattr(args, 'vita_build_number', 1))}",
        f"-DVITA_SAVE_FORMAT={int(getattr(args, 'vita_save_format', 1))}",
        f"-I{_quote(port_dir / 'update')}",
        f"-I{_quote(game / 'port' / 'linux' / 'game')}",
        *(["-DVITA_UPDATE_TEST"] if update_test else []),
    ])
    # the shader generator id (vita_gxm.c's shader cache): a hash of the
    # sources that write the Cg (tools/vita_shader_generator_id.py)
    generator_header = gen_dir / "vita_shader_generator_id.h"
    generator_tool = port_dir.parent.parent / "tools" / "vita_shader_generator_id.py"
    n.rule(name="vita_shader_generator_id", command=f"$python {_quote(generator_tool)} --header $out",
           description="VITA SHADER GENERATOR ID $out", restat=True)
    n.build(outputs=generator_header, rule="vita_shader_generator_id",
            implicit=[generator_tool, port_dir / "platform" / "nv2a_psh_cg.c", port_dir / "platform" / "nv2a_vsh_cg.c",
                      port_dir / "include" / "vita_xgpu.h"])
    host_cflags += f" -I{_quote(gen_dir)} -I{_quote(TLSF_DIR)} -I{_quote(port_dir / 'setup')}"
    if record:
        host_cflags += " -DVITA_PROFILE_RECORD"
        for name in PROFILE_RUNTIME_SOURCES:
            source = Path(record).resolve() / name
            obj = obj_dir / "profile_runtime" / (source.stem + ".o")
            objects.append(obj)
            n.build(outputs=obj, rule="vita_host_cc", inputs=source, variables={
                "cflags": " ".join([*HOST_FLAGS, "-w", "-DCOMPILER_RT_HAS_ATOMICS=1",
                                    "-DCOMPILER_RT_PROFILE_BAREMETAL=1", f"-I{_quote(source.parent)}",
                                    f"-I{_quote(source.parent.parent.parent / 'include')}"])})
    for source in sorted((port_dir / "host").glob("*.c")):
        if source.name == "vita_alignment_check.c" and not alignment_check:
            continue
        flags = host_cflags
        if alignment_check and source.name == "vita_main.c":
            flags += " -DVITA_ALIGNMENT_CHECK"
        add(source, "vita_host_cc", flags, [generator_header] if source.name == "vita_gxm.c" else [])
    # the updater (update/, host/vita_update.c): its core, and the game's
    # check of a release's signature with the port's keys
    # (include/halo_port_update_keys.h: the game's update_key.h)
    for source in sorted((port_dir / "update").glob("*.c")):
        add(source, "vita_host_cc", host_cflags)
    add(game / LINUX_SRC / "update_signature.c", "vita_host_cc", host_cflags + " '-DHALO_PORT_UPDATE_API=\"vita\"'")
    # the first start's screens (setup/, host/vita_setup.c): the game's disc
    # reader (xiso.h, the port's override until upstream has it) and
    # stb_truetype, the faces from tools/vita_setup_fonts.py
    setup_fonts = gen_dir / "setup_fonts.c"
    fonts_tool = port_dir.parent.parent / "tools" / "vita_setup_fonts.py"
    n.rule(name="vita_setup_fonts", command=f"$python {_quote(fonts_tool)} {_quote(game)} $out",
           description="VITA SETUP FONTS $out", restat=True)
    n.build(outputs=setup_fonts, rule="vita_setup_fonts", implicit=[fonts_tool])
    # (the override's xiso.h before the game's)
    setup_cflags = " ".join([f"-I{_quote(overrides_dir / 'port' / 'linux' / 'src')}", host_cflags,
                             f"-I{_quote(game / STB_DIR)}"])
    for source in sorted((port_dir / "setup").glob("*.c")):
        add(source, "vita_host_cc", setup_cflags)
    add(setup_fonts, "vita_host_cc", setup_cflags)
    # the shader compiler's heap (vita_gxm.c): TLSF (third_party/tlsf, BSD)
    # (with the Halo 2 mode its own copy of TLSF is the one linked: h2_tlsf.c)
    if not halo2:
        add(TLSF_DIR / "tlsf.c", "vita_host_cc", " ".join(HOST_FLAGS + ["-DNDEBUG", "-w"]))

    if overrides_left:
        raise SystemExit("Vita: overrides of no game file: " + ", ".join(sorted(overrides_left)))

    # ---------- the program and the package
    elf = build_dir / "warthog.elf"
    velf = build_dir / "warthog.velf"
    eboot = build_dir / "eboot.bin"
    sfo = build_dir / "param.sfo"
    vpk = build_dir / "warthog.vpk"
    n.rule(name="vita_link",
           command=("$vita_sdk_bin/arm-vita-eabi-gcc -Wl,-q,--defsym=__sce_headroom=0x1000 "
                    "-Wl,--no-enum-size-warning -Wl,--no-wchar-size-warning -Wl,--gc-sections -Wl,--wrap=exit,--wrap=abort,--wrap=_exit,--wrap=fork,--wrap=fopen,--wrap=open,--wrap=opendir,--wrap=stat,--wrap=sceKernelCreateThread,--wrap=sceKernelAllocMemBlock,--wrap=sceKernelExitProcess,--wrap=D3DTexture_LockRect,--wrap=getenv,--wrap=setenv,--wrap=unsetenv,--wrap=putenv" + (",--wrap=posix_ui_font_glyph" if guide else "") + " $wraps "
                    # (the counters' records name every function, so none
                    # is left out, those with parts the Vita has not too:
                    # nothing calls these)
                    + ("-Wl,--unresolved-symbols=ignore-all " if record else "") +
                    "-Wl,-Map,$map -o $out @$out.rsp $libs"),
           description="VITA LINK $out", rspfile="$out.rsp", rspfile_content="$in_newline")
    n.rule(name="vita_velf", command="$vita_sdk_bin/vita-elf-create $in $out", description="VITA VELF $out")
    safe = "" if getattr(args, "vita_unsafe", False) else "-s "
    # (a test build: the card's file calls timed by path, host/vita_file_times.c)
    file_wraps = (("sceIoOpen", "sceIoClose", "sceIoGetstat", "sceIoRead", "sceIoPread", "sceIoWrite", "sceIoPwrite")
                  if getattr(args, "vita_test_runs", False) else ())
    n.rule(name="vita_eboot", command=f"$vita_sdk_bin/vita-make-fself {safe}-c $in $out", description="VITA EBOOT $out")
    n.rule(name="vita_sfo",
           command=(f"$vita_sdk_bin/vita-mksfoex -s TITLE_ID={title_id} -s APP_VER={app_version()} "
                    f"-d ATTRIBUTE2=12 {shlex.quote(title)} $out"),
           description="VITA SFO $out")
    n.rule(name="vita_vpk", command="$vita_sdk_bin/vita-pack-vpk -s $sfo -b $eboot $assets $out",
           description="VITA VPK $out")
    if lto:
        lto_object = obj_dir / "warthog_lto.o"
        n.build(outputs=lto_object, rule="vita_lto", inputs=clang_objects)
        objects.insert(0, lto_object)
    n.build(outputs=elf, rule="vita_link", inputs=objects, implicit_outputs=[build_dir / "warthog.map"],
            variables={"libs": " ".join(f"-l{lib}" for lib in VITA_LIBRARIES),
                       "map": _quote(build_dir / "warthog.map"),
                       "wraps": "-Wl," + ",".join(f"--wrap={name}" for name in (*pass_wraps, *file_wraps))})
    n.build(outputs=velf, rule="vita_velf", inputs=elf)
    n.build(outputs=eboot, rule="vita_eboot", inputs=velf)
    if programs is None:
        n.build(outputs=f"vita_{build_dir.name}", rule="phony", inputs=[eboot])
        n.newline()
        return eboot
    n.build(outputs=sfo, rule="vita_sfo", implicit=[port_dir / "build.py", game / "VERSION"])
    assets = []
    asset_files = []
    for asset in sorted((port_dir / "sce_sys").rglob("*")) if (port_dir / "sce_sys").is_dir() else []:
        if asset.is_file():
            assets.append(f"-a {_quote(asset)}={_quote(asset.relative_to(port_dir))}")
            asset_files.append(asset)
    # files at app0:'s root: the shipped shader programs (app0/shaders.pak,
    # tools/vita_shader_pack.py), stamped with this build's generator id
    pack_tool = port_dir.parent.parent / "tools" / "vita_shader_pack.py"
    n.rule(name="vita_shader_pack_stamp",
           command=f"$python {_quote(pack_tool)} --stamp $in --generator-header {_quote(generator_header)} --output $out",
           description="VITA SHADER PACK $out", restat=True)
    for asset in sorted((port_dir / "app0").rglob("*")) if (port_dir / "app0").is_dir() else []:
        if asset.is_file():
            source = asset
            if asset.name == "shaders.pak":
                source = build_dir / "app0" / asset.relative_to(port_dir / "app0")
                n.build(outputs=source, rule="vita_shader_pack_stamp", inputs=asset, implicit=[generator_header, pack_tool])
            assets.append(f"-a {_quote(source)}={_quote(asset.relative_to(port_dir / 'app0'))}")
            asset_files.append(source)
    # the other games' programs, each built on its own with its game's memory
    # window (--vita-halo2-device, --vita-halo3-device) and put beside
    # eboot.bin: CHOOSE A GAME starts them (host/vita_setup.c)
    for program in getattr(args, "vita_game_program", None) or []:
        name, _, path = program.partition("=")
        if name not in [known[0] for known in GAME_PROGRAMS] or not path:
            raise SystemExit("--vita-game-program: halo2.bin=FILE or halo3.bin=FILE")
        programs.append((name, Path(path).resolve()))
    for name, path in programs:
        assets.append(f"-a {_quote(path)}={name}")
        asset_files.append(path)
    # what this build is, for the tools that make a release of it: the files
    # an update holds (the programs and app0's files, not sce_sys: the system
    # reads that from the installed app alone) and the one version of them all
    description = {
        "app": title_id,
        "title": title,
        "version": vita_version(sln, args),
        "build": int(getattr(args, "vita_build_number", 1)),
        "save_format": int(getattr(args, "vita_save_format", 1)),
        "app_version": app_version(),
        "switches": {**preview_settings(args), "vita_modes_setup": getattr(args, "vita_modes_setup", "ready")},
        "vpk": vpk.as_posix(),
        "files": {"eboot.bin": eboot.as_posix(), **{name: Path(os.path.relpath(path)).as_posix() for name, path in programs},
                  **{asset.name: asset.as_posix() for asset in asset_files
                     if asset.parent == build_dir / "app0" or asset.parent == port_dir / "app0"}},
    }
    build_dir.mkdir(parents=True, exist_ok=True)
    (build_dir / PACKAGE_DESCRIPTION).write_text(json.dumps(description, indent=2) + "\n", encoding="utf-8")
    n.build(outputs=vpk, rule="vita_vpk", inputs=[eboot, sfo], implicit=asset_files,
            variables={"sfo": _quote(sfo), "eboot": _quote(eboot), "assets": " ".join(assets)})
    n.build(outputs="vita", rule="phony", inputs=[vpk])
    n.build(outputs="vita_objects", rule="phony", inputs=objects)
    n.newline()
    return eboot
