/*
BUILD_IDENTITY.H

Which ChupathingyCE build this is, for its logs and its requests: the
version, channel and commit the build was given (tools/version.py), and the
platform it was compiled for. build_identity.c has it; plain C, for the
platform layer and the system side (posix_*.c, win32_*.c) alike.
*/

#ifndef BUILD_IDENTITY_H
#define BUILD_IDENTITY_H

/* the start of each line of the platform layer's log (platform_log:
standard error, debug.txt) */
#define PLATFORM_LOG_PREFIX "chupathingyce: "

/* "ChupathingyCE 0.7.0b (release, release config, commit 65d3130d, built
2026-10-06) macOS arm64" */
const char *build_identity(void);

/* the User-Agent of this build's own requests: "ChupathingyCE/0.7.0b
(macOS arm64)" */
const char *build_identity_user_agent(void);

/* its parts, as build_identity has them: "0.7.0b", "release" (or nightly,
dev, custom), "61eb5615", "macOS" (Windows, Linux, Android), "arm64" (x64,
x86) */
const char *build_identity_version(void);
/* the version the menus show players: a console port's product version (the Vita's), else the engine's */
const char *build_identity_shown(void);
const char *build_identity_channel(void);
const char *build_identity_commit(void);
const char *build_identity_platform(void);
const char *build_identity_architecture(void);
/* the version the menus show, and the game with display.version_watermark:
"0.7.5a (5c1a363)", or "dev" for a build made without
tools/version.py */
const char *build_identity_watermark(void);
/* the same, telling of a newer version where no dialog can ask about it
(updater.c, under gamescope): "0.7.5a (5c1a363) - 0.7.6 is out: update
from Desktop Mode" */
void build_identity_watermark_update(const char *version, const char *where);
/* the same with a note of its own: "0.9.0d (5c1a363) - <note>" */
void build_identity_watermark_note(const char *note);

/* the log's header, first in debug.txt for this run (before the game's own
"halobeta xbox" line) and on standard error: build_identity, then the
network's numbers (OpenCE network version, Delta, the legacy table,
network.protocol) */
void build_identity_log(void);

#endif
