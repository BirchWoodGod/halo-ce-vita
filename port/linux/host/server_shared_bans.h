/*
SERVER_SHARED_BANS.H

The dedicated server's side of the bans file several servers share
(server_ban_file.h; server/docs/moderation.md, "One ban list for all your
servers"): set from HALO_DEDICATED_SHARED_BANS at start, checked at every
join after bans.txt, written by sv_ban_shared, by a name rule of the file,
and by anything else of the server that bans for every server (a suspicion
rule's ban, say: server_shared_bans_ban_machine).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SERVER_SHARED_BANS_H
#define SERVER_SHARED_BANS_H

#if defined(HALO_GAME_BROWSER) && defined(HALO_SERVER)

struct command_output;

/* the file or folder (NULL or empty: none); TRUE if it is used */
boolean server_shared_bans_set(char const *path);
boolean server_shared_bans_on(void);

/* a machine banned on every server sharing the file: its address (as
network_game_server_machine_address has it; 0 if none), its hardware id and
Delta proofs (machine_index NONE for a Custom Edition player: their address
alone), the players' names, why, and until (unix seconds; 0 for ever).
TRUE and its id (16 hex digits, sv_banlist's G and the first 8 of them) */
boolean server_shared_bans_ban_machine(long machine_index, unsigned long address, char const *names,
	char const *reason, unsigned long until, char *id, int id_size);

/* whether a name (count characters, as Unicode code points) is one of the
file's name rules, the rule kept to printable ASCII in rule */
boolean server_shared_bans_name_banned(unsigned int const *name, int count, char *rule, long rule_size);

/* sv_banlist's part: the file's bans, G<8 hex digits> each (json: the
"file" array's entries and its count, after the shared lists'; the caller
writes the separators around it) */
void server_shared_bans_list(boolean json, struct command_output *output);

/* sv_unban G<digits>: TRUE if lifted (a line in the file: every server
lets them in) */
boolean server_shared_bans_unban(char const *word, char const *by, struct command_output *output);

#endif

#endif
