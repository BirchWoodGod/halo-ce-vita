/*
VITA_WIZARD_PAGE.H

Setup's Vita page as the launcher shows it (vita_wizard_page.c): the
guide's screens (vita_wizard.h) with the maker's process, the worker
thread and the app's own finders behind them.
*/

#ifndef __HALO_LINUX_VITA_WIZARD_PAGE_H
#define __HALO_LINUX_VITA_WIZARD_PAGE_H

#include "vita_wizard.h"

/* the name players know a level by, read from the player's own files in the maps folder path (launcher.c's) */
typedef void (*vita_wizard_name_proc)(const char *path, const char *name, int halo3, char *out, size_t size);

/* the page opened: the data folder, the Xbox maps folder in it, this program's own file (the maker is a copy of
it); 0 if it could not be */
int vita_wizard_page_open(const char *data_root, const char *xbox_maps, const char *executable, vita_wizard_name_proc name);
/* closed: a make or a send going on is stopped first, safely */
void vita_wizard_page_close(void);
/* the screen as it is now */
const struct vw_view *vita_wizard_page_view(void);
void vita_wizard_page_act(int action, int argument);
void vita_wizard_page_cycle(int action, int argument, int step);
/* 0: the page is left */
int vita_wizard_page_back(void);
/* every frame: the maker's lines, the worker's end */
void vita_wizard_page_poll(void);
/* a folder or file dialog the page wants opened: its action (VW_ACT_PICK_*) and the dialog's sentence; 0 none.
Its answer goes to vita_wizard_page_picked */
int vita_wizard_page_wants_pick(const char **text);
void vita_wizard_page_picked(int action, const char *path);
/* a disc image the page wants taken in as MAPS' ADD MAPS FROM A FILE does: 1 and its path; then _imported */
int vita_wizard_page_wants_import(char *path, size_t size);
void vita_wizard_page_imported(void);
/* a key typed (a digit, '.', 8 for backspace) */
void vita_wizard_page_typed(int key);
const char *vita_wizard_page_status(int *good);

#endif
