/*
VITA_UPDATE.H

The app's self-updater on the Vita (host/vita_update.c; how it works:
update/vita_update_core.h, docs/vita-updater.md).
*/

#ifndef VITA_UPDATE_H
#define VITA_UPDATE_H

/* first thing in main: 1 and the program to start in this one's place
(vita_update_chain), when a slot on the card holds a newer version */
int vita_update_boot_step(char *path, int size);
/* what the step said, into the log (it runs before the log is opened) */
void vita_update_boot_log(void);
/* path started in this program's place; it returns only when that failed,
and this program then goes on */
void vita_update_chain(const char *path);
/* before the game starts, on the setup screens: a version that was put back
is said, and an update found earlier is asked about and downloaded. 1 and
the program to start when one was installed */
int vita_update_before_game(char *path, int size);
/* once the game has drawn for a while: a version on trial is kept, and the
launch's one check starts */
void vita_update_frames(void);
/* a file of the app's by name ("shaders.pak"): this version's own in its
slot (1), else the installed one in app0: (0) */
int vita_update_app_file(const char *name, char *path, int size);
/* whether this is the first start of this build (after an update or an
install) */
int vita_update_first_start(void);
/* (host/vita_made_levels.c) the card's levels compiled on a PC that were
made for another version of the makers than this build's: how many, their
names into listed ("guardian (Halo 3), 03a_oldmombasa (Halo 2)"), and how
many more the Vita makes anew by itself when they are opened. It reads the
levels' first bytes and writes nothing */
int vita_made_levels_check(char *listed, int listed_size, int *made_here);

#endif
