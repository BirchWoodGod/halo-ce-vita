/*
CONTROL_LINK_PROTOCOL.H

Delta Control's link to the Chupathingy site as bytes (docs/delta/control.md, Delta
Control; control_link.c does the requests and the thread): the server's
signed requests (Ed25519, Monocypher's crypto_ed25519_sign), the site's
answers' MACs (BLAKE2b keyed with the link's secret), a small strict JSON
reader for the site's answers, and what they say: a link's code and state,
the commands the site relays and its role list. No files, sockets or
threads, so the tests (server/tests/control_test.c) run all of it.

Everything the site says is checked as a stranger's would be: sizes
bounded, strings printable ASCII, a command one of those the link takes
(control_link_command_line), and the whole answer refused if its MAC is
not right.
*/

#ifndef CONTROL_LINK_PROTOCOL_H
#define CONTROL_LINK_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#include "../../port/linux/host/server_bans.h"
#include "../../port/linux/host/server_reports.h"

enum
{
	CONTROL_LINK_SEED_BYTES = 32,
	CONTROL_LINK_SECRET_BYTES = 32,
	CONTROL_LINK_NONCE_BYTES = 16,
	CONTROL_LINK_SERVER_ID_SIZE = 64,
	CONTROL_LINK_HANDLE_SIZE = 32,
	CONTROL_LINK_CODE_SIZE = 16,
	CONTROL_LINK_TOKEN_SIZE = 72,
	/* a command's text and reason as the site sends them, at most */
	CONTROL_LINK_COMMAND_SIZE = 201,
	/* (a reason as long as a command line's: COMMAND_LINE_REASON_SIZE) */
	CONTROL_LINK_REASON_SIZE = 128,
	/* what one answer carries, at most */
	CONTROL_LINK_COMMANDS = 16,
	CONTROL_LINK_ROLE_ENTRIES = 128,
	CONTROL_LINK_ENTRY_KEYS = 8,
	/* a signed request's body, at most: the site refuses a bigger one before
	it reads it */
	CONTROL_LINK_BODY_MOST = 384 * 1024,
	/* the refs of reports an answer says the site took, at most */
	CONTROL_LINK_REPORTS_TAKEN = 20,
	/* a JSON answer's tokens, at most (a full shared ban list's take about
	twenty an entry) */
	CONTROL_JSON_TOKENS = 16384,
};

/* ---------- JSON */

enum
{
	CONTROL_JSON_OBJECT = 1,
	CONTROL_JSON_ARRAY,
	CONTROL_JSON_STRING,
	CONTROL_JSON_PRIMITIVE,
};

struct control_json_token
{
	int type;
	/* its bytes in the text: [start, end) (a string's without its quotes) */
	int start;
	int end;
	/* an object's members (key and value each a token) or an array's items */
	int size;
	/* the token after this one and all it holds */
	int next;
};

/* text (length bytes) read into tokens (at most count): how many, or -1 if
it is not one whole JSON value (or has more than count tokens, or nests
deeper than 16) */
int control_json_parse(const char *text, size_t length, struct control_json_token *tokens, int count);
/* an object's member's value (its token's index), by key; -1 none */
int control_json_member(const char *text, const struct control_json_token *tokens, int object, const char *key);
/* a string token's text, its escapes undone, into out: printable ASCII only
(\u escapes of it too). 1, else 0 */
int control_json_text(const char *text, const struct control_json_token *token, char *out, size_t size);
/* a primitive token as a whole number (no sign, at most 18 digits), or
true/false: 1, else 0 */
int control_json_number(const char *text, const struct control_json_token *token, uint64_t *value);
int control_json_boolean(const char *text, const struct control_json_token *token, int *value);

/* ---------- requests and answers */

/* the signed request's body, for a path ("/v1/control/poll"), the server's
id and key's seed, a time (unix seconds), a nonce (random bytes) and a
payload (JSON text): its length, or -1 if it does not fit */
int control_link_signed_body(const char *path, const char *server_id, const uint8_t seed[CONTROL_LINK_SEED_BYTES],
	int64_t time, const uint8_t nonce[CONTROL_LINK_NONCE_BYTES], const char *payload, char *out, size_t size);
/* the public key of a seed (to tell the site at the link's start) */
void control_link_public_key(const uint8_t seed[CONTROL_LINK_SEED_BYTES], uint8_t public_key[32]);

/* an answer to a signed request ({"payload": "...", "mac": "..."}) checked
with the link's secret and the request's nonce: 1 and the payload's text
in payload (its escapes undone), else 0 */
int control_link_open_answer(const char *answer, size_t length, const uint8_t secret[CONTROL_LINK_SECRET_BYTES],
	const uint8_t nonce[CONTROL_LINK_NONCE_BYTES], char *payload, size_t payload_size);

struct control_link_command
{
	uint64_t id;
	char actor[CONTROL_LINK_HANDLE_SIZE];
	char command[CONTROL_LINK_COMMAND_SIZE];
	char reason[CONTROL_LINK_REASON_SIZE];
};

struct control_link_role
{
	char handle[CONTROL_LINK_HANDLE_SIZE];
	/* control_roles.h's */
	int role;
	int key_count;
	uint8_t keys[CONTROL_LINK_ENTRY_KEYS][32];
	/* its Delta account (the profile's player ID), from a site that sends
	it: verified players' roles match by it */
	int has_account;
	uint8_t account[16];
};

/* ---------- matchmaking (the site's reservations: docs/delta/control.md,
Matchmaking)

A pool server (HALO_DEDICATED_MATCHMAKING) is given a match by the site in
its poll's answer: the match's ID, playlist, map, game type, its players'
places (account, slot, team, how many players on the machine) and the key
that signs their tickets. The site cancels one that has not started
(match_cancel) and acknowledges a finished one's result (match_done). */

enum
{
	CONTROL_LINK_MATCH_PLAYERS = 16,
	CONTROL_LINK_MATCH_ID_SIZE = 33,
	CONTROL_LINK_MATCH_TEXT_SIZE = 64,
	/* a veto's next picks, at most (Halo 3's hopper picks four games) */
	CONTROL_LINK_MATCH_PICKS = 3,
	/* the ticket (CMTK: docs/delta/peer.md, Match tickets) */
	CONTROL_LINK_TICKET_BYTES = 128,
	CONTROL_LINK_TICKET_SIGNED = 64,
	/* a ticket's team for a game without teams */
	CONTROL_LINK_TICKET_NO_TEAM = 255,
	/* seconds a ticket is still taken past its expiry, for clocks a little
	apart (the server checks by the site's clock where the site said it:
	the reservation's "now") */
	CONTROL_LINK_TICKET_SKEW = 30,
};

struct control_link_match_player
{
	uint8_t account[16];
	int slot;
	/* 0 red, 1 blue, -1 none */
	int team;
	int players;
	/* the slot is a profile's (its machine must be that account, verified):
	"kind": "profile"; 0 a guest's, or a site that doesn't say */
	int profile;
};

struct control_link_match
{
	char id[CONTROL_LINK_MATCH_ID_SIZE];
	char playlist[CONTROL_LINK_MATCH_TEXT_SIZE];
	char map[CONTROL_LINK_MATCH_TEXT_SIZE];
	char game_type[CONTROL_LINK_MATCH_TEXT_SIZE];
	/* (newer sites) the players' starting weapons over the game type's:
	"br" the battle rifle start (Halo 2, Halo 3); "" the game type's own */
	char loadout[CONTROL_LINK_MATCH_TEXT_SIZE];
	int teams;
	int minimum_players;
	/* (newer sites) the bots the server adds to the match's people, a match
	started short of its playlist's least: 0 none (an older site) */
	int bots;
	uint64_t expires;
	/* the site's clock when it answered (Unix seconds; 0: it didn't say) */
	uint64_t site_time;
	uint8_t ticket_key[32];
	int player_count;
	struct control_link_match_player players[CONTROL_LINK_MATCH_PLAYERS];
	/* (newer sites) the playlist's veto: the vetoes allowed (0: none, an
	older site's, or a playlist without), its seconds and the share of the
	players that passes it, and the picks that replace a vetoed one, in
	turn */
	int vetoes;
	int veto_seconds;
	int veto_percent;
	int pick_count;
	char pick_maps[CONTROL_LINK_MATCH_PICKS][CONTROL_LINK_MATCH_TEXT_SIZE];
	char pick_game_types[CONTROL_LINK_MATCH_PICKS][CONTROL_LINK_MATCH_TEXT_SIZE];
};

/* a ticket's fields, as control_link_check_ticket read them */
struct control_link_ticket
{
	int players;
	/* 0 red, 1 blue, -1 none */
	int team;
	int slot;
	uint32_t issued;
	uint32_t expires;
	uint8_t match[16];
	uint8_t server[8];
	uint8_t account[16];
	/* (the reservation's) the slot is a profile's */
	int profile;
};

enum control_link_ticket_check
{
	CONTROL_LINK_TICKET_GOOD = 0,
	/* not a ticket of this format */
	CONTROL_LINK_TICKET_MALFORMED,
	/* not signed by the reservation's ticket key */
	CONTROL_LINK_TICKET_NOT_SIGNED,
	/* for another match, or another server */
	CONTROL_LINK_TICKET_OTHER_MATCH,
	CONTROL_LINK_TICKET_OTHER_SERVER,
	CONTROL_LINK_TICKET_EXPIRED,
	/* its account and slot not the reservation's */
	CONTROL_LINK_TICKET_NOT_RESERVED,
};

/* a ticket (CONTROL_LINK_TICKET_BYTES) checked for the match, this server
(its ID as the site gives it: "s" and 16 hex digits) and the time now
(Unix seconds): CONTROL_LINK_TICKET_GOOD and its fields in ticket, else
why not */
int control_link_check_ticket(const uint8_t *bytes, const struct control_link_match *match, const char *server_id,
	uint32_t now, struct control_link_ticket *ticket);
/* (tests) a ticket's bytes signed with seed, as the site makes them */
void control_link_sign_ticket(const struct control_link_ticket *ticket, const uint8_t seed[32],
	uint8_t bytes[CONTROL_LINK_TICKET_BYTES]);
/* a check's result in a few words, for the log */
const char *control_link_ticket_check_name(int check);

/* matchmaking's admission rules: port/linux/host/server_match_rules.h (plain
types: the game's units read it too) */
#include "../../port/linux/host/server_match_rules.h"


/* ---------- donated servers (docs/delta/control.md, Donated servers)

A server whose host donates it to a network's matchmaking (HALO_DEDICATED_
DONATE, the network's domain) says so in its status ("donate": the network,
the donor's handle, the invite staff gave them, and the digests of the maps
the site asked for); the site answers its state ("pending", "approved",
"suspended", "rejected", "wrong_network", "invite", "off"), the maps whose
digests it wants, what its checks found, and, once staff approved the
server and the donor's handle, the line its players are shown. */

enum
{
	/* a network's domain, with its end: a host name, a port after it */
	CONTROL_LINK_DONATE_DOMAIN_SIZE = 128,
	/* the donor's handle (24 characters at most), with its end */
	CONTROL_LINK_DONATE_HANDLE_SIZE = 25,
	/* an invite ("ABCD-EFGH"), with its end */
	CONTROL_LINK_DONATE_INVITE_SIZE = 10,
	CONTROL_LINK_DONATE_STATE_SIZE = 16,
	/* the line the players are shown, with its end */
	CONTROL_LINK_DONATE_LINE_SIZE = 128,
	/* the maps the site wants digests of, at most, and a name's size */
	CONTROL_LINK_DONATE_WANTED = 64,
	CONTROL_LINK_DONATE_MAP_SIZE = 64,
	/* what the site's checks found, at most (a word or two each) */
	CONTROL_LINK_DONATE_PROBLEMS = 8,
	CONTROL_LINK_DONATE_PROBLEM_SIZE = 64,
};

struct control_link_donate
{
	char state[CONTROL_LINK_DONATE_STATE_SIZE];
	/* "" until staff approved the server and its donor's handle */
	char line[CONTROL_LINK_DONATE_LINE_SIZE];
	int wanted_count;
	char wanted[CONTROL_LINK_DONATE_WANTED][CONTROL_LINK_DONATE_MAP_SIZE];
	int problem_count;
	char problems[CONTROL_LINK_DONATE_PROBLEMS][CONTROL_LINK_DONATE_PROBLEM_SIZE];
};

/* whether text is a network's domain as --donate takes it: 1 to 127 of
a-z, 0-9, "." and "-" (not first), and a port (":" and 1 to 5 digits) at
most: 1, else 0 */
int control_link_donate_domain_valid(const char *text);
/* whether text is a donor's handle: 1 to 24 of A-Z, a-z, 0-9, space, "_",
"." and "-", neither first nor last a space: 1, else 0 */
int control_link_donate_handle_valid(const char *text);
/* an invite as typed ("abcd-efgh", "ABCDEFGH") as the site gives it
("ABCD-EFGH", out: CONTROL_LINK_DONATE_INVITE_SIZE): 1, else 0 */
int control_link_donate_invite_clean(const char *text, char *out);
/* whether the link's address (control_link_url_allowed's) is the network's:
its host and port are the domain exactly, case aside: 1, else 0 */
int control_link_donate_url_matches(const char *url, const char *domain);
/* whether a map's name may be asked for and told (a-z, 0-9, "_", "-" and one
"@" with a family after it; 1 to 63): 1, else 0 */
int control_link_donate_map_valid(const char *name);
/* a player's address as a donated server's files keep it, in place: an
IPv4 one's last number "x" ("203.0.113.x", a port after it kept), an IPv6
one's past its first three groups "x" ("2001:db8:1::x"); a tag, a name or
nothing is left as it is */
void control_link_mask_address(char *text);

struct control_link_poll
{
	int command_count;
	struct control_link_command commands[CONTROL_LINK_COMMANDS];
	int has_roles;
	uint64_t roles_version;
	int role_count;
	struct control_link_role roles[CONTROL_LINK_ROLE_ENTRIES];
	int unlinked;
	int poll_seconds;
	/* (newer sites) the reports the site took (their refs) */
	int reports_taken_count;
	char reports_taken[CONTROL_LINK_REPORTS_TAKEN][SERVER_REPORT_ID_SIZE];
	/* what the site has of this server's shared bans (its digest) */
	int has_bans_digest;
	char bans_digest[65];
	/* the entries of the lists the server takes, when their version is not
	the server's; and where the member's text is in the payload (for the
	cache) */
	int has_shared_bans;
	uint64_t shared_bans_version;
	int shared_ban_count;
	struct server_shared_ban shared_bans[SERVER_BAN_SHARED_MOST];
	/* the entries left out: not right, or past the most */
	int shared_bans_skipped;
	int shared_bans_start;
	int shared_bans_end;
	/* (matchmaking sites) a reservation, a cancel and a result taken (their
	match IDs); a reservation that is not right is left out (match_refused:
	why, for the log), never the whole answer */
	int has_match;
	struct control_link_match match;
	const char *match_refused;
	char match_cancel[CONTROL_LINK_MATCH_ID_SIZE];
	char match_done[CONTROL_LINK_MATCH_ID_SIZE];
	/* (a donated server's network) its state, line and wants; an answer
	whose "donate" is not right leaves it out (has_donate 0) */
	int has_donate;
	struct control_link_donate donate;
};

/* a poll's payload: 1, else 0 (not one: nothing of it is taken) */
int control_link_parse_poll(const char *payload, size_t length, struct control_link_poll *poll);

/* the link's start's answer ({"code", "expires", "token"}) and its state's
({"state", "server_id", "owner"}): 1, else 0. state: "pending", "linked",
"expired", "declined" */
int control_link_parse_start(const char *answer, size_t length, char *code, size_t code_size, char *token,
	size_t token_size, int *expires);
int control_link_parse_status(const char *answer, size_t length, char *state, size_t state_size, char *server_id,
	size_t server_id_size, char *owner, size_t owner_size);

/* ---------- the shared ban lists, kept (shared_bans.cache)

As the role cache: a line "v1 <heard> <version> <mac>", then the poll's
"shared_bans" member as an object of its own ({"shared_bans": {...}}), the
MAC BLAKE2b keyed with the link's secret. */

/* the file's text for a poll's shared bans (its payload, which has the
member at poll->shared_bans_start to _end): its length, or -1 */
int control_link_shared_bans_cache_text(const char *payload, const struct control_link_poll *poll, int64_t heard,
	const uint8_t secret[CONTROL_LINK_SECRET_BYTES], char *out, size_t size);
/* the file's text read back into poll (its shared bans): 1, else 0 */
int control_link_shared_bans_cache_open(const char *text, size_t length,
	const uint8_t secret[CONTROL_LINK_SECRET_BYTES], struct control_link_poll *poll, int64_t *heard);

/* ---------- the site's role list, kept (delta_roles.cache)

The last role list the site sent, kept beside the link's credential so a
restart while the site cannot be reached does not strip every role it
gave: a line "v1 <heard> <version> <mac>", then the list as the poll's
"roles" member ({"roles": {"version", "entries"}}), the MAC BLAKE2b keyed
with the link's secret over all of it (so a file edited by hand, or another
link's, is refused). heard: when the site last answered, unix seconds. */

/* the file's text for a poll's role list (poll->has_roles): its length, or
-1 if it does not fit */
int control_link_roles_cache_text(const struct control_link_poll *poll, int64_t heard,
	const uint8_t secret[CONTROL_LINK_SECRET_BYTES], char *out, size_t size);
/* the file's text (length bytes, and a 0 after them) read back into poll
(its roles and roles_version) and heard: 1, else 0 (not one, or its MAC is not this secret's) */
int control_link_roles_cache_open(const char *text, size_t length, const uint8_t secret[CONTROL_LINK_SECRET_BYTES],
	struct control_link_poll *poll, int64_t *heard);
/* whether a role list last confirmed by the site at heard still holds at
now, for hours (1 to CONTROL_LINK_ROLES_HOURS_MAXIMUM): 1, else 0 */
int control_link_roles_fresh(int64_t heard, int64_t now, int hours);

/* the bans the site may send (sv_ban, sv_ban_account): a few at once, then
one a minute; a site that sends more has the rest refused */
struct control_link_ban_budget
{
	int left;
	int64_t time;
	int started;
};

enum
{
	CONTROL_LINK_BANS_AT_ONCE = 10,
	CONTROL_LINK_BAN_SECONDS = 60,
};

/* whether a command from the site is one the budget counts (a ban) */
int control_link_command_bans(const char *command);
/* whether a ban from the site at now (seconds) is within the budget (and
spent from it): 1, else 0 */
int control_link_ban_allowed(struct control_link_ban_budget *budget, int64_t now);

enum
{
	CONTROL_LINK_ROLES_HOURS_DEFAULT = 24,
	/* (three days: a role taken away on the site, while the site cannot
	be reached, holds no longer than this) */
	CONTROL_LINK_ROLES_HOURS_MAXIMUM = 3 * 24,
};

/* a command the site relays as the server's command line: one of those the
link takes (sv_warn, sv_kick, sv_ban, sv_unban, sv_map, sv_mapcycle_next,
sv_end_game, sv_name, sv_maxplayers, sv_ban_account, sv_lock, sv_unlock),
and its reason, if any, its last word in quotes (sv_warn, sv_kick, sv_ban
and sv_ban_account only). 1, else 0 and why */
int control_link_command_line(const char *command, const char *reason, char *line, size_t size, const char **why);

/* sv_link_status's JSON (GET /v1/link), each string escaped; an empty
server_id, owner or code is null (the caller leaves the code out for those
who may not link the server), an empty problem null: its length, or -1 if
it does not fit */
struct control_link_status
{
	int enabled;
	/* off, linking, linked */
	const char *state;
	const char *site;
	const char *server_id;
	const char *owner;
	const char *code;
	long long heard_seconds_ago;
	const char *role_cap;
	const char *problem;
	/* none, live, cached, expired */
	const char *roles_state;
	int role_accounts;
	unsigned long long roles_version;
	int roles_hours;
	/* the server badge (docs/server-badges.md): off (not linked), none,
	unreadable, other_server, checking, not_signed, unknown_tier, expired,
	not_yet, good; and a good or checked certificate's tier name, label and
	expiry (Unix seconds, 0 none) */
	const char *badge_state;
	const char *badge_tier;
	const char *badge_label;
	unsigned long long badge_expires;
};

int control_link_status_json(const struct control_link_status *status, char *out, size_t size);

/* the page an owner opens to link a server, with the code when there is one
(out has size bytes): our network's (the site is chupathingy.org, a name
under it, or the old halo.milenko.org) is Add a server in the account on
chupathingy.org; another network's is <site>/servers/link. The length, or -1
if it does not fit */
int control_link_page(const char *site, const char *code, char *out, size_t size);

/* how long to leave the site after an answer: on a 429 (too many requests
from this address), what its Retry-After says (in error, posix_browser.c's
"HTTP 429, Retry-After: 120"), else CONTROL_LINK_BUSY_SECONDS, at most
CONTROL_LINK_BUSY_MOST; 0 for any other answer */
enum
{
	CONTROL_LINK_BUSY_SECONDS = 60,
	CONTROL_LINK_BUSY_MOST = 600,
};
int control_link_busy_seconds(int status, const char *error);

/* whether the site's address may be the link's: https://<host>..., or plain
http:// to this machine alone for tests (the host exactly 127.0.0.1,
localhost or [::1], then a port, a path or nothing): 1, else 0 */
int control_link_url_allowed(const char *url);

#endif
