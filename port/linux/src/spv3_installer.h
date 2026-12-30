/*
SPV3_INSTALLER.H

SPV3 put in place from the player's own copy of its release (spv3_installer.c):
its maps into maps_spv3 and its Lua scripts into lua/spv3, for SPV3 mode
(port/common/modes/spv3/game/spv3_mode.c). The player brings the release; the game never
downloads it.
*/

#ifndef __HALO_LINUX_SPV3_INSTALLER_H
#define __HALO_LINUX_SPV3_INSTALLER_H

#include "cabinet.h"

/* on Android, a zip open already, as a path for the two below: "fd:<number>" (its
file picker gives a descriptor, which can't be opened again by its path:
port/android/native64/android64_spv3.c); the descriptor is read, never
closed */
#define SPV3_DESCRIPTOR_PREFIX "fd:"

/* whether the path is SPV3's release: its zip, the folder it was unpacked to,
or that folder's data folder or data/manifest.bin (any version: which one is
told when it is installed) */
int spv3_installer_is_release(const char *path);

/* SPV3's maps and scripts written under destination (the data folder: its
maps_spv3 and lua/spv3), each checked against the release this build knows;
what is there already and right is kept, so a second run resumes or repairs.
A file there whole that isn't the release's (another version's the player
copied in, or one changed) is kept as it is and counted
(spv3_installer_kept), unless the player said yes
(spv3_installer_replace_others). As pc_disc_extract_maps (pc_disc.h): 1 on
success, else 0 with a line for the player in error */
int spv3_installer_install(const char *release_path, const char *destination, cabinet_progress_proc progress,
	void *context, char *error, int error_size);

/* the player's answer to the setup screen's question, for the next install
alone: its files that are there and aren't the release's are written over
with the release's (1), or kept (0, as every install starts) */
void spv3_installer_replace_others(int replace);

/* how many files the last install found there that aren't the release's
and kept as they are (0 after one that failed or stopped), and the names of
the first few for the player ("spv3a10.yelo, spv3b30.yelo and 3 more") into
names when not NULL */
int spv3_installer_kept(char *names, int names_size);

/* the install under way stopped at its next chunk, its .part removed
(the setup screen's Cancel, on the game's thread) */
void spv3_installer_cancel(void);

/* whether data (size bytes) is one of the Lua files the installer writes for
the release this build knows: relative is its path under the data folder
(lua/spv3/..., case ignored, either slash), and its size and SHA-256 must be
that file's. SPV3 mode's scripts run without lua.scripts only from these
(port/linux/game/lua_scripting.c) */
int spv3_installer_known_lua(const char *relative, const void *data, unsigned long long size);

/* the release this build installs, as the player reads it ("3.3.0") */
const char *spv3_installer_release_name(void);

/* whether a file of SPV3's folder (its name there, case ignored, either
slash: spv3a10.yelo, bink/attract.bik) of that size is that release's, by
its size alone: nothing is read (spv3_updates.c tells an install of this
release from one with newer files so) */
int spv3_installer_known_size(const char *name, unsigned long long size);

#endif
