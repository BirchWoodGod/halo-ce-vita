/*
SERVER_BAN_FILE.H

A bans file several servers share (server/docs/moderation.md, "One ban
list for all your servers"): HALO_DEDICATED_SHARED_BANS names a folder
(its shared_bans.txt) or a file that every one of them reads beside its
own bans.txt, so a ban made on one keeps the machine out of all of them.

The file only grows: a ban is a line added, and lifting it is another line
("lift" and its id), so servers writing at once never undo each other.
Each write takes the file's lock (flock, or LockFileEx on Windows) and adds
its whole line at once. Addresses are kept as a keyed hash ("b2:" and hex)
with a key all the servers share, made beside the file the first time
(<file>.key, readable by the server's account alone), so the file names no
one's address. A line written by hand works as in bans.txt: ip= (a plain
address too), hwid=, account=, device=, name= (a name rule), until=.

Plain types only: built with the host's ABI (server/platform/
server_ban_file.c), called from the game's main thread.
*/

#ifndef SERVER_BAN_FILE_H
#define SERVER_BAN_FILE_H

enum
{
	/* a ban's id: 16 hex digits */
	SERVER_BAN_FILE_ID_SIZE = 17,
	/* the digits sv_banlist shows (G<them>) and sv_unban takes */
	SERVER_BAN_FILE_ID_SHOWN = 8,
	SERVER_BAN_FILE_SERVER_SIZE = 32,
	SERVER_BAN_FILE_HWID_SIZE = 33,
	SERVER_BAN_FILE_PLAYERS_SIZE = 96,
	SERVER_BAN_FILE_REASON_SIZE = 128,
	SERVER_BAN_FILE_NAME_SIZE = 96,
	SERVER_BAN_FILE_ACCOUNTS_SIZE = 168,
	/* the bans a list holds, at most */
	SERVER_BAN_FILE_MOST = 1000,
};

struct server_ban_file_entry
{
	char id[SERVER_BAN_FILE_ID_SIZE];
	/* unix seconds (0: not said); until 0: for ever */
	long long when;
	long long until;
	/* the server that wrote it (empty: by hand) */
	char server[SERVER_BAN_FILE_SERVER_SIZE];
	char hwid[SERVER_BAN_FILE_HWID_SIZE];
	int has_address;
	char players[SERVER_BAN_FILE_PLAYERS_SIZE];
	char reason[SERVER_BAN_FILE_REASON_SIZE];
	/* a name rule's name, as written (UTF-8 kept) */
	char name[SERVER_BAN_FILE_NAME_SIZE];
	/* its accounts (comma separated) and device, as bans.txt has them */
	char accounts[SERVER_BAN_FILE_ACCOUNTS_SIZE];
	char device[SERVER_BAN_FILE_HWID_SIZE];
};

/* the file: a folder (its shared_bans.txt) or a file; NULL or empty for
none. The file and its key are made if they aren't there. 1 if it can be
used, else 0 (and none) */
int server_ban_file_set(const char *path);
int server_ban_file_on(void);
/* the file's path (for the console and the log: a path on the server's own
machine) */
const char *server_ban_file_path(void);

/* whether a machine is banned: its address (dotted; empty if none), its
hardware id (empty if none), its proven accounts and device as a bans.txt
line has them ("account=<hex>[,<hex>]\tdevice=<hex>"; empty if none), at
now. 1 and the ban, else 0 */
int server_ban_file_match(const char *address, const char *hardware_id, const char *identity, long long now,
	struct server_ban_file_entry *entry);

/* a ban added, by this server (its name), at now, until then (0: for
ever): any of address, hardware id and identity, with the players' names
and why. 1 and its id, else 0 (nothing to ban by, or the file could not
be written) */
int server_ban_file_add(const char *address, const char *hardware_id, const char *identity, const char *players,
	const char *reason, const char *server, long long now, long long until, char *id, int id_size);

/* a ban lifted, by the beginning of its id (at least 4 hex digits): 1 and
the ban, 0 none, -1 more than one has it, -2 the file could not be
written */
int server_ban_file_lift(const char *id_prefix, const char *server, const char *by, long long now,
	struct server_ban_file_entry *lifted);

/* the bans in force at now (not lifted, not over), oldest first, at most
most of them into entries (entries may be NULL): how many there are */
int server_ban_file_list(long long now, struct server_ban_file_entry *entries, int most);

/* (the tests') an address as the file keeps it, with the file's key:
"b2:" and 32 hex digits; 1, else 0 */
int server_ban_file_address_hash(const char *address, char *text, int size);

#endif
