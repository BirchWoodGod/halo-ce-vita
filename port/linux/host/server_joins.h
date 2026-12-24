/*
SERVER_JOINS.H

The dedicated server's join history (server/docs/moderation.md, "Join
history"): a line in join_history.txt in the data folder for each player
who joins, or changes their name, with when, their name, their machine's
hardware id and address, their client (Delta, with the account it proved,
or Legacy, or Custom Edition) and its version. The file is the server's
alone (readable by its user only) and keeps a line for join_history_days
(90 unless set); older lines are dropped as the server goes on.

It answers moderators' one question about someone who renames: every name
a machine used, and every machine a name was used from, by hardware id or
address. The answer shows an address only as a tag (addr#3f2a9c, the same
for the same address while the server runs): the address itself stays in
the file, for the people who run the server.

Plain types only: built with the host's ABI (server/platform/
server_joins.c), and called from the game's main thread alone.
*/

#ifndef SERVER_JOINS_H
#define SERVER_JOINS_H

enum
{
	SERVER_JOINS_NAME_SIZE = 48,
	SERVER_JOINS_HWID_SIZE = 33,
	SERVER_JOINS_ADDRESS_SIZE = 48,
	SERVER_JOINS_CLIENT_SIZE = 12,
	SERVER_JOINS_ACCOUNT_SIZE = 33,
	SERVER_JOINS_HANDLE_SIZE = 40,
	SERVER_JOINS_VERSION_SIZE = 64,
	/* an address tag ("addr#" and 6 hex digits) */
	SERVER_JOINS_TAG_SIZE = 16,
	SERVER_JOINS_DEFAULT_DAYS = 90,
	SERVER_JOINS_MAXIMUM_DAYS = 365,
	/* a lookup's machines and each one's names, at most */
	SERVER_JOINS_MACHINES = 24,
	SERVER_JOINS_NAMES = 24,
};

/* one join, as a line of the file */
struct server_join
{
	/* unix seconds */
	long long when;
	char name[SERVER_JOINS_NAME_SIZE];
	/* 32 hex digits, or empty: none told */
	char hwid[SERVER_JOINS_HWID_SIZE];
	/* dotted, or empty: none known */
	char address[SERVER_JOINS_ADDRESS_SIZE];
	/* "delta", "legacy", "ce" or "unknown" */
	char client[SERVER_JOINS_CLIENT_SIZE];
	/* a verified Delta account's 32 hex digits and its handle, or empty */
	char account[SERVER_JOINS_ACCOUNT_SIZE];
	char handle[SERVER_JOINS_HANDLE_SIZE];
	/* its build, as it told it (Delta's HELLO; empty if none), and the
	network version */
	char version[SERVER_JOINS_VERSION_SIZE];
};

/* a name a machine used, in a lookup */
struct server_joins_name
{
	char name[SERVER_JOINS_NAME_SIZE];
	char client[SERVER_JOINS_CLIENT_SIZE];
	char account[SERVER_JOINS_ACCOUNT_SIZE];
	char handle[SERVER_JOINS_HANDLE_SIZE];
	char version[SERVER_JOINS_VERSION_SIZE];
	long long first;
	long long last;
	int joins;
};

/* a machine in a lookup: its hardware id (or none), its last address (as a
tag alone), when it was first and last seen, and the names it used */
struct server_joins_machine
{
	char hwid[SERVER_JOINS_HWID_SIZE];
	char address_tag[SERVER_JOINS_TAG_SIZE];
	int addresses;
	long long first;
	long long last;
	int joins;
	int name_count;
	/* more names than it holds (the rest not listed) */
	int more_names;
	struct server_joins_name names[SERVER_JOINS_NAMES];
};

/* the file (a path; NULL or empty: none, joins not kept) and how many days
its lines are kept (1 to SERVER_JOINS_MAXIMUM_DAYS). Lines older than that
go at once */
void server_joins_set(const char *path, int days, long long now);
int server_joins_on(void);
int server_joins_days(void);

/* a join kept: 1, else 0 (the file could not be written) */
int server_joins_record(const struct server_join *join);

/* the lines older than the days kept taken out, at most once every few
hours (or at once with force): 1 if the file was rewritten */
int server_joins_prune(long long now, int force);

/* every machine that used a name (the whole name, in either case), or the
hardware id, or the address (dotted, or a tag as a lookup shows it),
whichever are given (NULL or empty: not asked), and every name each of
those machines used, by its hardware id or by any of its addresses: the
machines (most recent first, at most most), how many there were (more than
most: the rest left out) */
int server_joins_lookup(const char *name, const char *hwid, const char *address, struct server_joins_machine *machines,
	int most);

/* an address as a lookup shows it ("addr#" and 6 hex digits, the same for
the same address while the server runs) */
void server_joins_address_tag(const char *address, char *tag, int size);

/* (the tests') a line of the file as a join: 1, else 0 */
int server_joins_parse_line(const char *line, struct server_join *join);

#endif
