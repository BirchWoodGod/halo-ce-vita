/*
APPEARANCE_SYNC.H

(Halo 2 mode) appearance sync: the first profile's Halo 2 and Halo 3 looks
kept on its Delta profile, so they come back on any device it signs in on
(appearance_sync.c; src/delta_services/delta_appearance.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __APPEARANCE_SYNC_H
#define __APPEARANCE_SYNC_H

/* a profile's look for the title (title_profile.h) changed here: it goes
up a few seconds later */
void appearance_sync_edited(long profile_index, int title);
/* (the menus, each pass) the reads and saves, one at a time */
void appearance_sync_update(void);
/* how many looks have come from Delta so far: a menu that holds a copy
of the look reads it again when this changes */
unsigned long appearance_sync_taken(void);

#endif
