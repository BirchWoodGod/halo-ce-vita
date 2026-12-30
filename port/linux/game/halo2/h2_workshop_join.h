/*
H2_WORKSHOP_JOIN.H

(port) Halo 2 and Halo 3: a join's Workshop map got from Steam. A game on
an MCC Workshop map the player doesn't have is not joined; the player is
asked, in the game's own dialog (Halo 2's choice dialog, Halo 3's front
end's), "Get <title> from the Steam Workshop?" with YES, ALWAYS and NO, as
network.workshop_downloads says (Halo 1's offer: browser_screen.c). YES
gets it with the game's own Steam download (workshop_browser.c's
workshop_join_*, the one Halo 1's offer uses), then joins the game again,
whose map is then checked in full before the join goes ahead
(halo2_mode.c's custom_identity_refused).

The bytes only ever come from Steam: a host never sends map files, and none
is asked of it. The item is the one the host's game names: its custom map
identity's Workshop item (delta_content_custom, the record's map name's
tail), else its level's <file>@<item id>. Steam is asked about it first:
only an item of MCC's tagged for the game being played is offered, under
Steam's own title and size, never the host's words.

Said instead of the question, in one plain line: an item its author asked
to keep in MCC (workshop_browser_opted_out); the mode's files not MCC's;
the game's Steam download not signed in (or steamcmd, or the Steam
client, where those are the downloader); MAPS WHEN JOINING set to NEVER;
an item Steam doesn't call the game's.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H2_WORKSHOP_JOIN_H
#define __H2_WORKSHOP_JOIN_H

/* (halo2_mode_join_refused) the game being joined is on map_name (the
record's map name, its custom identity's tail after it), which isn't here:
TRUE when it is a Workshop item's map, the join then left and the item
offered (or why not said); FALSE for any other map, refused as before.
ipv4 (first byte highest) and port are the host's, for the join again */
int h2_workshop_join_offer(char const *map_name, unsigned long ipv4, unsigned short port);

/* (each pass of the main loop: halo2_mode_menu_update) the offer followed:
Steam's answer, the question, the download, the join again */
void h2_workshop_join_update(void);

/* whether an offer is under way (asked, downloading) */
int h2_workshop_join_busy(void);

#endif
