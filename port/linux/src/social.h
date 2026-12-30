/*
SOCIAL.H

The Guide's data (port/linux/game/guide.c draws it): the rows its sections
list (a player's tag, one status line, their platform and what can be done
with them), kept in a cache the Guide reads each frame, the schedule of the
site's friends polling and what its answer holds (browser.c's thread asks,
delta_profile.c reads it), and when this copy tells the site it is playing
(presence: POST /v1/presence, browser.c's thread sends it).

No SDL, no drawing and no game here, so it builds anywhere. Times are a
millisecond clock's (p2p_now, system_milliseconds), compared by difference
so that they may wrap.
*/

#ifndef SOCIAL_H
#define SOCIAL_H

struct discord_activity_game;

/* the Guide's sections, in the order the panel has them */
enum
{
	SOCIAL_SECTION_FRIENDS = 0,
	SOCIAL_SECTION_PARTY,
	SOCIAL_SECTION_CLAN,
	SOCIAL_SECTION_PLAYERS_HERE,
	SOCIAL_SECTION_RECENT,
	/* Halo: MCC's Steam Workshop items, only with MCC on this computer
	(port/linux/game/guide_workshop.c) */
	SOCIAL_SECTION_WORKSHOP,
	/* the player's medals and totals (port/linux/game/guide_record.c) */
	SOCIAL_SECTION_SERVICE_RECORD,
	SOCIAL_SECTION_SETTINGS,
#ifdef HALO_HALO2
	/* port, the Halo 2 / Halo 3 build: SWITCH GAME, the setup screen's Play
	(port/linux/game/guide_switch.c) */
	SOCIAL_SECTION_SWITCH_GAME,
#endif
	NUMBER_OF_SOCIAL_SECTIONS
};

/* a section's name on the panel ("PLAYERS HERE"); "" past the last */
const char *social_section_name(int section);

/* a row's player: their dot on the panel */
enum
{
	SOCIAL_STATE_OFFLINE = 0,
	SOCIAL_STATE_ONLINE,
	SOCIAL_STATE_IN_GAME,
	SOCIAL_STATE_AWAY,
};

/* what can be done with a row's player (bits of social_row.actions) */
enum
{
	SOCIAL_ACTION_MUTE = 1 << 0,
	SOCIAL_ACTION_JOIN = 1 << 1,
	SOCIAL_ACTION_INVITE = 1 << 2,
	SOCIAL_ACTION_ADD_FRIEND = 1 << 3,
	SOCIAL_ACTION_VIEW_PROFILE = 1 << 4,
};

enum
{
	/* a Delta Tag of 24 characters, any of them up to 4 bytes of UTF-8 */
	SOCIAL_TAG_SIZE = 100,
	SOCIAL_STATUS_SIZE = 96,
	/* the rows a list keeps (the largest game's players) */
	SOCIAL_MAXIMUM_ROWS = 32,
};

struct social_row
{
	/* the name shown (UTF-8): a Delta Tag, else the game name */
	char tag[SOCIAL_TAG_SIZE];
	/* one line of what they're doing ("Slayer · Blood Gulch · 11/16"); ""
	shows none */
	char status[SOCIAL_STATUS_SIZE];
	/* delta.h's enum delta_platform (0: not known, no logo) */
	int platform;
	int state;
	unsigned int actions;
	/* muted on this copy (the chat log's mute) */
	int muted;
	/* shares a Delta profile in this game (verified by the site) */
	int verified;
	/* the list's own key for the row: Players here's machine index */
	int key;
};

struct social_list
{
	int count;
	/* raised each time the rows change (social_list_commit) */
	unsigned int serial;
	struct social_row rows[SOCIAL_MAXIMUM_ROWS];
};

void social_list_clear(struct social_list *list);
/* a row added at the end: its index, or -1 when the list is full. The
row's texts are cut to fit, never past a character */
int social_list_add(struct social_list *list, const struct social_row *row);
/* fresh's rows into the cache, its serial raised if they differ: 1 if they
did */
int social_list_commit(struct social_list *cache, const struct social_list *fresh);

/* text copied into a field of size bytes, cut at a whole UTF-8 character */
void social_copy_text(char *destination, int size, const char *text);

/* this player's own line on the card: how they play ("Online", "Split
screen", "System Link", "Offline": the game's where) and what they're doing
(discord_activity_status_line), or that word alone; its length, -1 if it
does not fit */
int social_own_status(const struct discord_activity_game *game, char *text, int size);

/* ---------- polling the site's friends (POST /v1/social/state {key,
since}: browser.c's thread asks, on this schedule) */

enum
{
	/* how often: in the menus or with the Guide open, and in a game */
	SOCIAL_POLL_MENUS = 20000,
	SOCIAL_POLL_GAME = 60000,
	/* after an action or the Guide opening, sooner, but never sooner than
	this after the last (the site takes 6 a minute from a key) */
	SOCIAL_POLL_SOONEST = 10000,
	/* too many (429), and a copy the site says is linked to no profile */
	SOCIAL_POLL_BUSY_WAIT = 5 * 60000,
	SOCIAL_POLL_UNLINKED_WAIT = 10 * 60000,
	/* no answer, or an answer not understood: the wait doubles from the
	interval up to this */
	SOCIAL_POLL_FAILED_WAIT = 5 * 60000,
	/* the doorbell (p2p_doorbell) rang: polled at once, at least this long
	after the last poll, while fewer than SOCIAL_POLL_RING_ROOM polls went out
	for a ring in the last SOCIAL_POLL_RING_WINDOW and fewer than
	SOCIAL_POLL_ROOM went out at all (the menus' 3 a minute and a ring's 2
	stay under the site's 6, with one left for a join or an invite) */
	SOCIAL_POLL_RING_GAP = 2000,
	SOCIAL_POLL_RING_ROOM = 2,
	SOCIAL_POLL_ROOM = 5,
	SOCIAL_POLL_RING_WINDOW = 61000,
	SOCIAL_POLL_TIMES = 8,
};

struct social_poll
{
	int started;
	unsigned long last;
	/* the wait the site's last answer asked for (0: the interval) */
	unsigned long wait;
	int failures;
	/* asked for sooner (social_poll_soon) */
	int soon;
	/* the doorbell rang since the last poll (social_poll_ring) */
	int rung;
	/* when the latest polls went out (the ring's room), newest at
	times[(next + SOCIAL_POLL_TIMES - 1) % SOCIAL_POLL_TIMES], and which of
	them only went out early for a ring */
	unsigned long times[SOCIAL_POLL_TIMES];
	int rang[SOCIAL_POLL_TIMES];
	int time_count;
	int next_time;
	/* in a party: the menus' interval is SOCIAL_POLL_PARTY */
	int party;
};

/* whether it is time to poll: signed in to Delta, and the interval of
where the player is since the last poll (the first at once), or the
longer wait the last answer asked for */
int social_poll_due(struct social_poll *poll, unsigned long now, int in_game, int signed_in);
/* the poll's answer: its HTTP status (0: none) and whether it was read */
void social_poll_answer(struct social_poll *poll, int status, int understood);
/* polled again soon (an action, the Guide opening), unless the site asked
for a wait */
void social_poll_soon(struct social_poll *poll);
/* the doorbell rang (something changed for this profile): polled at once
when there is room (SOCIAL_POLL_RING_*), else as soon as there is, unless
the site asked for a wait */
void social_poll_ring(struct social_poll *poll);

/* ---------- the site's friends: what the state answer holds (the parts
the Guide shows). Only Delta profiles, by handle: nothing of an OpenCE
player, no address, no player ID */

enum
{
	/* a handle: 3 to 20 of a-z, 0-9, _ and - */
	SOCIAL_HANDLE_SIZE = 24,
	SOCIAL_GAME_TEXT_SIZE = 64,
	SOCIAL_CURSOR_SIZE = 40,
	/* this copy's doorbell (p2p_doorbell): 32 of 0-9 and a-f */
	SOCIAL_DOORBELL_SIZE = 33,
	SOCIAL_INVITE_ID_SIZE = 40,
	/* the site keeps 200 friends at most, 50 requests waiting */
	SOCIAL_MAXIMUM_FRIENDS = 200,
	SOCIAL_MAXIMUM_REQUESTS = 50,
	/* (the handles this player blocks: FRIENDS' BLOCKED) */
	SOCIAL_MAXIMUM_BLOCKED = 500, /* (the site keeps up to 500) */
	SOCIAL_MAXIMUM_INVITES = 20,
	/* a presence's activity and lobby keys, as the site sends them
	("matchmaking", "invite") */
	SOCIAL_PRESENCE_KEY_SIZE = 16,
	/* a presence detail's key ("heroic", "team_slayer"), its end included */
	SOCIAL_PRESENCE_DETAIL_SIZE = 32,
};

/* a friend's game, as the game list has it (none when not listed) */
struct social_game
{
	int listed;
	/* the game's name and map, as listed ("bloodgulch") */
	char name[SOCIAL_GAME_TEXT_SIZE];
	char map[SOCIAL_GAME_TEXT_SIZE];
	/* the game type (1 CTF, 2 Slayer, 3 Oddball, 4 King, 5 Race, 6 Bomb),
	a campaign level played together, teams */
	int engine;
	int coop;
	int teams;
	int players;
	int maximum_players;
};

struct social_friend
{
	char handle[SOCIAL_HANDLE_SIZE];
	char display[SOCIAL_TAG_SIZE];
	/* friends since (Unix time) */
	long long since;
	int online;
	int playing;
	/* the site would let this player join now */
	int joinable;
	struct social_game game;
	/* the title they play (titles.h's; 0: the site said none, as a site
	from before titles does, and for a friend not online or who hides it;
	-1: one this build doesn't know) */
	int title;
	/* their party, as the site shows it to friends (party_size 0: none, or
	not said): its size and largest, its title, whether this player is in
	it and whether it takes them now */
	int party_size;
	int party_largest;
	int party_title;
	int party_with_you;
	int party_joinable;
	/* what they're doing and who their lobby takes, as their copy says it
	("custom", "friends"; "" not said: a site or a copy from before) */
	char activity[SOCIAL_PRESENCE_KEY_SIZE];
	char lobby[SOCIAL_PRESENCE_KEY_SIZE];
	/* the detail their copy says with it, as keys (a campaign's
	"difficulty" and "coop", a game's "game_type"; "" and 0 not said) */
	char difficulty[SOCIAL_PRESENCE_DETAIL_SIZE];
	char game_type[SOCIAL_PRESENCE_DETAIL_SIZE];
	int coop;
	/* their voice chat is on (Halo 2's friend record's voice flag), as
	their copy says it: 0 not said, as a site or a copy from before */
	int voice;
};

/* a friend request to this player */
struct social_request
{
	char handle[SOCIAL_HANDLE_SIZE];
	char display[SOCIAL_TAG_SIZE];
	long long time;
};

/* a friend's invite to their game */
struct social_invite
{
	char id[SOCIAL_INVITE_ID_SIZE];
	char from[SOCIAL_HANDLE_SIZE];
	char display[SOCIAL_TAG_SIZE];
	long long time;
	long long expires;
	struct social_game game;
	/* the title of the game it leads to (titles.h's; 0: Halo 1's, or a
	site that says none) */
	int title;
};

/* ---------- messages (the site's /v1/social/messages, and "messages" in
the state: newer sites'): everything waiting for this player's answer -
friend requests, game invites, party invites and clan recruits - as one
list, newest first, with what this player has read (kept on Delta, so the
count is the same on every copy). Text only; by handle, never an address
or a player ID */

enum
{
	SOCIAL_MAXIMUM_MESSAGES = 24,
	/* "friend:<handle>:<time>", "invite:<ID>", "party:<ID>:<time>",
	"clan:<ID>:<time>" */
	SOCIAL_MESSAGE_ID_SIZE = 64,
	SOCIAL_MESSAGE_TEXT_SIZE = 96,
};

/* a message's kind (the site's "kind") */
enum
{
	SOCIAL_MESSAGE_OTHER = 0,
	SOCIAL_MESSAGE_FRIEND_REQUEST,
	SOCIAL_MESSAGE_GAME_INVITE,
	SOCIAL_MESSAGE_PARTY_INVITE,
	SOCIAL_MESSAGE_CLAN_INVITE,
};

struct social_message
{
	char id[SOCIAL_MESSAGE_ID_SIZE];
	int kind;
	char from[SOCIAL_HANDLE_SIZE];
	char display[SOCIAL_TAG_SIZE];
	long long time;
	long long expires;
	int unread;
	/* the site's plain line ("Wants to be your friend.") */
	char text[SOCIAL_MESSAGE_TEXT_SIZE];
	/* a game invite's: its pending invite's ID, the title it leads to
	(titles.h's; 0 Halo 1's or not said, -1 one not known here) */
	char invite[SOCIAL_INVITE_ID_SIZE];
	int title;
	/* a clan recruit's: the clan's name and tag */
	char clan[SOCIAL_GAME_TEXT_SIZE];
	char clan_tag[12];
};

/* a kind by the site's word ("friend_request"): SOCIAL_MESSAGE_* */
int social_message_kind(const char *kind);
/* whether text is a message's ID as the site makes them (sent back as it
is) */
int social_message_id_valid(const char *id);
/* POST /v1/social/messages: a message read, accepted or declined
(action "read", "accept", "decline") by its ID; -1 when not valid */
int social_message_fields(char *fields, int size, const char *action, const char *id);

/* ---------- parties (the site's /v1/party, and the party in the state):
up to SOCIAL_PARTY_LARGEST players who follow their leader into games */

enum
{
	SOCIAL_PARTY_LARGEST = 8,
	SOCIAL_PARTY_ID_SIZE = 20,
	/* a code's 6 letters and digits (no 0, O, 1, I or L) */
	SOCIAL_PARTY_CODE_LENGTH = 6,
	SOCIAL_PARTY_CODE_SIZE = 8,
	SOCIAL_PARTY_MEMBER_ID_SIZE = 12,
	/* 16 hexadecimal digits: the 8 bytes the members tell their game's host
	(Delta Peer's party_teams) */
	SOCIAL_PARTY_TAG_SIZE = 20,
	SOCIAL_PARTY_PLATFORM_SIZE = 16,
	SOCIAL_PARTY_RULE_SIZE = 12,
	SOCIAL_PARTY_LINK_SIZE = 192,
	SOCIAL_MAXIMUM_PARTY_INVITES = 8,
	/* the leader's game offered this long before the member's copy follows */
	SOCIAL_FOLLOW_TIME = 5000,
	/* polled this often in the menus while in a party (the leader's go comes
	sooner) */
	SOCIAL_POLL_PARTY = 15000,
};

struct social_party_member
{
	char id[SOCIAL_PARTY_MEMBER_ID_SIZE];
	/* their profile's name, or the game name of a copy with none */
	char name[SOCIAL_TAG_SIZE];
	/* "" for a copy with no profile */
	char handle[SOCIAL_HANDLE_SIZE];
	/* Delta's registry name ("pc_macos"; "unknown") */
	char platform[SOCIAL_PARTY_PLATFORM_SIZE];
	int leader;
	int you;
};

/* the leader's game, for a member (never the leader's own) */
struct social_party_go
{
	int has;
	long long serial;
	long long time;
	struct social_game game;
	/* its halo://join link, or why the member can't follow ("full") and the
	site's words for it */
	char join[SOCIAL_PARTY_LINK_SIZE];
	char reason[16];
	char error[96];
	/* the leader's game's title (titles.h's; 0: Halo 1's, or not said) */
	int title;
};

struct social_party
{
	int has;
	char id[SOCIAL_PARTY_ID_SIZE];
	char code[SOCIAL_PARTY_CODE_SIZE];
	/* this player leads it */
	int leader;
	/* who the code lets in: "anyone", "friends" or "invite" */
	char who_can_join[SOCIAL_PARTY_RULE_SIZE];
	int largest;
	int member_count;
	struct social_party_member members[SOCIAL_PARTY_LARGEST];
	char tag[SOCIAL_PARTY_TAG_SIZE];
	struct social_party_go go;
	/* what the party plays, its leader's title (titles.h's; 0: not said, a
	site from before titled parties: Halo 1's) */
	int title;
};

/* a friend's invite to their party */
struct social_party_invite
{
	char party[SOCIAL_PARTY_ID_SIZE];
	char from[SOCIAL_HANDLE_SIZE];
	char display[SOCIAL_TAG_SIZE];
	int size;
	long long time;
	long long expires;
	/* the party's title (titles.h's; 0: Halo 1's) */
	int title;
};

/* ---------- RECENT: the Delta players this player shared a game with
(the site's, from its confirmed report lines, and those verified in games
this run: the identity capability's roster). Only Delta profiles, by handle:
never an OpenCE player, a name alone or an address */

enum
{
	/* the site sends 24 at most; this run's own, as many */
	SOCIAL_MAXIMUM_RECENT = 24,
};

struct social_recent
{
	char handle[SOCIAL_HANDLE_SIZE];
	char display[SOCIAL_TAG_SIZE];
	/* the last game shared (Unix time) and its map ("bloodgulch"; "" not
	known) */
	long long time;
	char map[SOCIAL_GAME_TEXT_SIZE];
	/* already a friend; this player's request to them waiting */
	int is_friend;
	int requested;
	/* verified in a game this run (not from the site) */
	int here;
	/* their Halo 2 look as appearance sync keeps it (8 numbers: colors,
	emblem, flags, model), "" not said (a site from before) */
	char halo2_look[48];
};

/* this run's verified players, newest first */
struct social_recent_seen
{
	int count;
	struct social_recent players[SOCIAL_MAXIMUM_RECENT];
};

struct social_state
{
	char cursor[SOCIAL_CURSOR_SIZE];
	/* this copy's doorbell (empty: the site has none for it) */
	char doorbell[SOCIAL_DOORBELL_SIZE];
	/* this player: their handle and name, and whether they appear offline */
	char handle[SOCIAL_HANDLE_SIZE];
	char display[SOCIAL_TAG_SIZE];
	int appear_offline;
	/* online first, then in a game, then by handle (the site's order) */
	int friend_count;
	struct social_friend friends[SOCIAL_MAXIMUM_FRIENDS];
	int request_count;
	struct social_request requests[SOCIAL_MAXIMUM_REQUESTS];
	/* the requests this player sent (CANCEL), and the players they block
	(UNBLOCK), newest first */
	int outgoing_count;
	struct social_request outgoing[SOCIAL_MAXIMUM_REQUESTS];
	int blocked_count;
	char blocked[SOCIAL_MAXIMUM_BLOCKED][SOCIAL_HANDLE_SIZE];
	int invite_count;
	struct social_invite invites[SOCIAL_MAXIMUM_INVITES];
	/* the invites kept on Delta until answered (pending_invites: newer
	sites'), newest first; their IDs are the short-lived ones' */
	int pending_count;
	struct social_invite pending[SOCIAL_MAXIMUM_INVITES];
	/* the party this player is in (has 0: none), and invites to others */
	struct social_party party;
	int party_invite_count;
	struct social_party_invite party_invites[SOCIAL_MAXIMUM_PARTY_INVITES];
	/* RECENT as the site says, newest first */
	int recent_count;
	struct social_recent recent[SOCIAL_MAXIMUM_RECENT];
	/* the messages (messages_said: the site sent them - a site from before
	doesn't), newest first, and how many are unread */
	int messages_said;
	int message_count;
	int messages_unread;
	struct social_message messages[SOCIAL_MAXIMUM_MESSAGES];
};

/* the name a profile shows: its display name, else its handle */
const char *social_name(const char *display, const char *handle);
/* whether text is a handle the site could have given (sent back in a
request as it is) */
int social_handle_valid(const char *handle);
/* a game's line ("Slayer · Blood Gulch · 11/16"): its
length, -1 for none (not listed, or it does not fit) */
int social_game_line(const struct social_game *game, char *text, int size);
/* a friend's status line: their game's line, "In a game" (one not
listed), "Online" or "Offline" */
void social_friend_status(const struct social_friend *buddy, char *text, int size);
/* the same as a copy of own_title shows it: a friend online in another
title is "Playing <its plain name>" ("Playing Halo 2", titles.h's), or
"Playing another game" for a hidden title or one not known here; with no
title said, as social_friend_status */
void social_friend_status_in(const struct social_friend *buddy, int own_title, char *text, int size);

/* whether a copy of own_title can join a friend's game (A on their row) */
enum
{
	/* ask the site (POST /v1/social/join): it hands out the invite, or
	says why not (social_join_refusal) */
	SOCIAL_FRIEND_JOIN_ASK = 0,
	/* they play another title: text is "Playing Halo 3" (or "Playing
	another game"), nothing else is offered */
	SOCIAL_FRIEND_JOIN_OTHER_TITLE,
	/* not now: text says why, in the site's words ("They're offline.") */
	SOCIAL_FRIEND_JOIN_NO,
};
/* which (a friend online with no title said plays Halo 1, as any record
without one) */
int social_friend_join_check(const struct social_friend *buddy, int own_title, char *text, int size);
/* how many friends are online */
int social_online_count(const struct social_state *state);

/* a player verified in this run's game noted (a valid handle; display may
be ""), at the front of seen: once each, the oldest let go when full */
void social_recent_note(struct social_recent_seen *seen, const char *handle, const char *display, const char *map,
	long long time);
/* a handle let go of seen (blocked) */
void social_recent_forget(struct social_recent_seen *seen, const char *handle);
/* RECENT's rows into out (most of them): this run's first, then the
site's, each handle once, never this player's own (own_handle); "friend"
and "requested" from the state where it knows them. Returns the count */
int social_recent_merge(const struct social_state *state, const struct social_recent_seen *seen,
	const char *own_handle, struct social_recent *out, int most);
/* a recent player's line ("Blood Gulch · 2 hours ago", "In this game"),
now in Unix time */
void social_recent_status(const struct social_recent *player, long long now, char *text, int size);

/* ---------- DELTA's CLAN: a clan's ranks as the site has them ("leader",
"officer", "member") */

/* a rank's order: 3 the leader, 2 an officer, 1 a member, 0 anything else */
int social_clan_rank(const char *rank);
/* whether a rank may invite (the leader and officers), and kick a member of
another rank (the leader anyone but themself, an officer members) */
int social_clan_can_invite(const char *rank);
int social_clan_can_kick(const char *rank, const char *their_rank);
/* a new clan's name and tag as the site's rules take them (clans.py's
NAME_PATTERN and TAG_PATTERN): a name 2 to 32 letters, digits, spaces and
' . & _ -, starting with a letter or digit; a tag 2 to 8 letters and
digits. 1 if so */
int social_clan_name_valid(const char *name);
int social_clan_tag_valid(const char *tag);
/* a member's line: their rank, then their game's line, "In a game",
"Online" or "Offline" ("Officer \xC2\xB7 Online"); "You \xC2\xB7 Leader"
for the player's own */
void social_clan_status(const char *rank, int you, int online, int playing, const struct social_game *game, char *text,
	int size);

/* what changed between two states, for the toasts: the first invite and
the first request that are new (-1: none), and the first friend who came
online (-1: none), as indexes in fresh */
struct social_news
{
	int invite;
	int request;
	int online;
};
void social_news(const struct social_state *old, const struct social_state *fresh, struct social_news *news);

/* ---------- toasts waiting (DELTA's): news that came with other news
in one poll shows after the toast before it, not never. A key already
waiting isn't queued twice; a full queue drops its oldest. */

enum
{
	SOCIAL_TOAST_QUEUE_MOST = 6,
	SOCIAL_TOAST_TEXT_SIZE = 96,
};

struct social_toast
{
	/* the Guide's toast kind, and its item (an invite's ID, a handle) */
	int kind;
	char key[SOCIAL_TOAST_TEXT_SIZE];
	char title[SOCIAL_TOAST_TEXT_SIZE];
	char line[SOCIAL_TOAST_TEXT_SIZE];
	/* whose initial the toast shows ("" for none) */
	char name[SOCIAL_TOAST_TEXT_SIZE];
};

struct social_toast_queue
{
	struct social_toast toasts[SOCIAL_TOAST_QUEUE_MOST];
	int count;
};

void social_toast_push(struct social_toast_queue *queue, int kind, const char *key, const char *title, const char *line,
	const char *name);
/* the next (1), or none waiting (0) */
int social_toast_pop(struct social_toast_queue *queue, struct social_toast *toast);
/* one answered elsewhere (its kind and key): no longer waiting */
void social_toast_forget(struct social_toast_queue *queue, int kind, const char *key);

/* the requests' members besides the key (browser.c's game_request): -1
when they do not fit, or for a handle the site could not have given. The
state asks for the profile's clan too ("clan": DELTA's CLAN, its roster
with presence; a site from before it leaves it out) and the invites kept
until answered ("pending": a site from before leaves them out) */
int social_state_fields(char *fields, int size, const char *cursor, int limit);
/* POST /v1/social/invites: a pending invite answered (action "accept" or
"decline") by its ID (social_invite_id_valid); -1 when not valid */
int social_pending_fields(char *fields, int size, const char *action, const char *id);
/* whether text is an invite's ID as the site makes them: 1 to 39 of 0-9
and a-f */
int social_invite_id_valid(const char *id);
/* action: "accept", "decline", "remove", "block" or "request"
(/v1/game/friends) */
int social_action_fields(char *fields, int size, const char *action, const char *handle);
int social_join_fields(char *fields, int size, const char *handle);
/* /v1/game/friends' privacy change: who may send requests, who may join,
who sees this player's status, who sees its game on its page on the site
(each NULL or "" left as it is); -1 for a value the site doesn't take, or
none */
int social_friends_privacy_fields(char *fields, int size, const char *requests, const char *join,
	const char *clan_presence, const char *page_presence);
/* invite: the game's invite (social_presence_invite_valid), or "" for the
one presence told the site */
int social_invite_fields(char *fields, int size, const char *handle, const char *invite);

/* the line shown when the site says no: a join's (its "reason"), an
invite's (its "reason", else by status) */
const char *social_join_refusal(const char *reason);
const char *social_invite_refusal(const char *reason, int status);

/* ---------- parties' helpers */

/* the site's party page, before the code: the link COPY PARTY LINK copies
and the party's QR code holds (the page opens halo://party/CODE in the game) */
#define SOCIAL_PARTY_PAGE "https://stats.chupathingy.org/party/"

/* a code as typed or linked ("abc-def", "halo://party/ABCDEF", the party
page's https://stats.chupathingy.org/party/ABCDEF) in its 6 capitals into
code (SOCIAL_PARTY_CODE_SIZE): 1, or 0 if it can't be one */
int social_party_code_clean(const char *text, char *code);
/* a code as shown ("ABC-DEF"); and its link to share, the party page
(SOCIAL_PARTY_PAGE "ABCDEF") */
void social_party_code_shown(const char *code, char *text, int size);
int social_party_link(const char *code, char *link, int size);
/* whether a 16-digit tag (Delta Peer's party_teams) reads as 8 bytes */
int social_party_tag_bytes(const char *tag, unsigned char *bytes);
/* the party's leader (NULL: none) */
const struct social_party_member *social_party_leader(const struct social_party *party);

/* a list's chosen item, kept on the same one when the list changes under it
(PARTY's: a member joins, VOICE shows): its kind and number, and for an item
that moves around (a member, an invite) its ID */
enum { SOCIAL_LIST_KEY_ID_SIZE = 20 };
struct social_list_key
{
	int kind;
	int index;
	char id[SOCIAL_LIST_KEY_ID_SIZE];
};
/* the row to choose now: kept and kept_row, the item chosen and its row as
last remembered; keys and count, the list now; row, the row chosen now. With
the row as remembered, the item there or, if the list moved it, wherever it
went; with the row moved since (by a press, or the code), that row. *changed
is 1 when the item at the row returned isn't the one remembered (anything
armed on it no longer applies), else 0 */
int social_list_keep(const struct social_list_key *kept, int kept_row, const struct social_list_key *keys, int count,
	int row, int *changed);
/* whether the item at index now (keys, count) is the one drawn there
(drawn, drawn_count: the list as last drawn), so a tap on that row, aimed at
what the player saw, still lands on it (0: the list changed under the tap) */
int social_list_same_item(const struct social_list_key *drawn, int drawn_count, const struct social_list_key *keys,
	int count, int index);
/* "WHO CAN JOIN"'s value as shown (ANYONE, FRIENDS, INVITE ONLY), and the
next one (A or right; back with a direction below 0) */
const char *social_party_rule_shown(const char *rule);
const char *social_party_rule_next(const char *rule, int direction);

/* /v1/party's request members besides the key: an action ("create",
"invite" a handle, "accept" or "decline" a party ID, "join" a code,
"leave", "kick" or "lead" a member ID, "rule" (who can join), "code" (a
new party code), "go" an invite, "join_friend" a friend's handle: the
party they're in), with this copy's name (a quote or a
backslash in it left out) and platform; -1 when something is not
what the site could take, or does not fit */
int social_party_fields(char *fields, int size, const char *action, const char *value, const char *name,
	const char *platform);
/* ---------- invites this player sent (DELTA's INVITED on a friend's row)

Kept on this machine alone, as long as the site keeps an invite
(SOCIAL_SENT_LIFETIME, party.py's and friends.py's INVITE_LIFETIME), or
until the friend answers by joining (social_sent_forget). */

enum
{
	SOCIAL_SENT_PARTY,
	SOCIAL_SENT_GAME,
	SOCIAL_SENT_REQUEST,
	NUMBER_OF_SOCIAL_SENT_KINDS
};

enum
{
	SOCIAL_MAXIMUM_SENT = 16,
	/* (ms) */
	SOCIAL_SENT_LIFETIME = 5 * 60000,
};

struct social_sent
{
	char handle[SOCIAL_HANDLE_SIZE];
	int kind;
	unsigned long time;
};

struct social_sent_list
{
	struct social_sent sent[SOCIAL_MAXIMUM_SENT];
	int count;
};

/* an invite sent now (the same one again starts its time over; a full
list drops its oldest) */
void social_sent_add(struct social_sent_list *list, const char *handle, int kind, unsigned long now);
/* whether one of that kind is out to them still */
int social_sent_has(const struct social_sent_list *list, const char *handle, int kind, unsigned long now);
/* one answered (or all of a kind, handle NULL) */
void social_sent_forget(struct social_sent_list *list, const char *handle, int kind);
/* the line an invite's answer shows: "Invite sent to Grif" (with the
offline friend's wait said), a request's "Request sent to Grif", or the
refusal as the site's answer says it (refusal: "" when it went) */
void social_sent_line(char *text, int size, int kind, const char *name, int online, const char *refusal);

/* the actions /v1/party takes, NULL after the last */
extern const char *const social_party_actions[];
/* the line a refusal shows (/v1/party's "reason", else by status) */
const char *social_party_refusal(const char *reason, int status);
/* the same for an action: an invite's said as its sender sees it */
const char *social_party_action_refusal(const char *action, const char *reason, int status);

/* what a member's copy does with the leader's game (social_follow_decide) */
enum
{
	/* nothing: no go, the leader's own, one seen already */
	SOCIAL_FOLLOW_NONE = 0,
	/* offer it: "Following Sarge to Blood Gulch", B to stay */
	SOCIAL_FOLLOW_OFFER,
	/* can't: a line why (social_follow_reason) */
	SOCIAL_FOLLOW_CANT,
	/* in that game already: seen, nothing shown */
	SOCIAL_FOLLOW_THERE,
};

struct social_follow_inputs
{
	/* the go's serial last acted on (0: none) */
	long long seen_serial;
	/* this copy hosts a game others are in (leaving would end it) */
	int hosting_others;
	/* the game this copy is in now (its invite's code; "" for none) */
	const char *current_invite;
	/* delta.follow_leader (social_follow_mode) */
	int mode;
};

/* delta.follow_leader: when a member's copy follows the leader. ASK (the
default) offers it with a countdown that joins when it ends in the menus,
and stays when it ends in a game (A joins); ALWAYS joins when it ends
either way; NEVER offers nothing */
enum
{
	SOCIAL_FOLLOW_ASK = 0,
	SOCIAL_FOLLOW_ALWAYS,
	SOCIAL_FOLLOW_NEVER,
};

/* the setting's text ("ask", "always", "never"; anything else: ASK) */
int social_follow_mode(const char *text);
/* the next setting's text after this one's (a row cycling them) */
const char *social_follow_mode_next(const char *text);
/* whether the offer's countdown ending joins the leader's game (else the
member stays): never while the member is in a game unless ALWAYS */
int social_follow_timeout_joins(int mode, int in_game);

int social_follow_decide(const struct social_party *party, const struct social_follow_inputs *inputs);
/* the one line shown when the member can't follow */
void social_follow_reason(const struct social_party *party, const struct social_follow_inputs *inputs, char *text,
	int size);
/* the line of the offer ("Following Sarge to Blood Gulch"), the leader's
name and the game's map as the status lines show it */
void social_follow_line(const struct social_party *party, char *text, int size);

/* ---------- presence: this copy tells the site it is playing
(network.share_presence), about once a minute while it is in a Delta game
that has an invite: the game's own invite (the one the game list and
halo://join/ links carry), so that the site can show which game it is.
The site shows the game only to those the player allows, and the invite
itself only to those allowed to join. Nothing in the menus (the site's
social state covers "online"), never for another player, never for a game
without Delta (an OpenCE host's). */

enum
{
	SOCIAL_PRESENCE_INTERVAL = 60000,
	/* the site said "off" (no profile, "Show when I'm playing" off, or a
	hidden service record), or it does not take the request: asked again
	in half an hour */
	SOCIAL_PRESENCE_OFF_WAIT = 30 * 60000,
	/* too many from this address (429) */
	SOCIAL_PRESENCE_BUSY_WAIT = 10 * 60000,
};

/* what presence decides by */
struct social_presence_inputs
{
	/* network.share_presence */
	int share;
	/* in a multiplayer game over the network */
	int in_game;
	/* the game is a Delta one (delta_peer_game_on_delta: not an OpenCE
	host's) */
	int on_delta;
	/* this copy counts for a Delta profile */
	int linked;
	/* the site's privacy, when known: "Show when I'm playing" off */
	int hidden;
	/* the game's invite is known (social_presence_invite_valid) */
	int has_invite;
};

struct social_presence
{
	/* sending: the inputs allowed it at the last look */
	int active;
	/* the player's own choices at the last look (share, linked, hidden as
	bits; -1 before the first): a change starts the schedule over */
	int choices;
	/* a request is out, not answered yet */
	int waiting;
	unsigned long last;
	/* nothing sent until this long after last */
	unsigned long wait;
	/* how many were sent, and the site's last word (enum below) */
	int sent;
	int answer;
};

/* the site's last word */
enum
{
	SOCIAL_PRESENCE_NONE = 0,
	SOCIAL_PRESENCE_OK,
	SOCIAL_PRESENCE_OFF,
	SOCIAL_PRESENCE_BUSY,
	SOCIAL_PRESENCE_REFUSED,
	SOCIAL_PRESENCE_NO_ANSWER,
};

/* whether one is sent now; with 1, the request is counted as out (the
answer comes to social_presence_answer). The wait the site's last answer
asked for holds across gaps in the game (a map loading, the next game), so
"off" and too many are not asked again each round; only a change of the
player's own choices (share, linked, hidden) starts it over */
int social_presence_due(struct social_presence *presence, const struct social_presence_inputs *inputs,
	unsigned long now);
/* the site's answer: its HTTP status (0: none) and its body ("ok", "off");
the next one waits by it. Returns the word (SOCIAL_PRESENCE_*) */
int social_presence_answer(struct social_presence *presence, int status, const char *body, unsigned long now);
/* whether text is an invite the site takes: 64 or 44 lowercase
hexadecimal digits (a code, without halo://join/) */
int social_presence_invite_valid(const char *invite);
/* the request's members besides the key, as browser.c's game_request takes
them: the game's invite; -1 for an invite the site would not take, or when
it does not fit */
int social_presence_fields(char *fields, int size, const char *invite);

/* ---------- matchmaking (the site's /v1/match: FIND GAME on PARTY)

GET /v1/match lists the playlists (no answer, or 404: no FIND GAME);
POST /v1/match searches, cancels, says joined or failed, and is polled every
SOCIAL_MATCH_POLL while searching or found. Only counts of players are
shown, never a stranger's name.

Map sets: every POST says the sets of maps this copy has ("has": "xbox",
and "ce" with Custom Edition's stock maps), sets and never map names. The
site plays an entry of a playlist only when every player of the match has
its set; a playlist whose every entry needs a set lists them ("needs"), and
the pick greys it when this copy has none of them. */

enum
{
	SOCIAL_MATCH_PLAYLISTS = 8,
	SOCIAL_MATCH_ID_SIZE = 40,
	SOCIAL_MATCH_NAME_SIZE = 48,
	/* a playlist's sets ("needs"), each a name of 1 to 16 letters, digits
	and _; this copy's sets as text ("xbox,ce") */
	SOCIAL_MATCH_SETS = 4,
	SOCIAL_MATCH_SET_SIZE = 17,
	SOCIAL_MATCH_HAS_SIZE = 64,
	/* the CMTK ticket's bytes, and its 256 hexadecimal digits */
	SOCIAL_MATCH_TICKET_BYTES = 128,
	SOCIAL_MATCH_TICKET_SIZE = 2 * 128 + 1,
	SOCIAL_MATCH_POLL = 3000,
	/* (a party's member while not searching: whether its leader did) */
	SOCIAL_MATCH_POLL_PARTY = 5000,
	/* (a join's failure read only this long after it started) */
	SOCIAL_MATCH_JOIN_SETTLE = 10000,
	/* the playlists asked for again this often (and when the Guide opens) */
	SOCIAL_MATCH_PLAYLISTS_AGAIN = 5 * 60000,
	/* a found game not reached in this long: failed */
	SOCIAL_MATCH_JOIN_TIME = 30000,
};

/* one profile on two machines (POST /v1/social/seat {}: which machine of
the profile may search and be in a party; a site without it, or Halo 1's
copy, which doesn't ask: unknown) */
enum
{
	SOCIAL_SEAT_UNKNOWN = 0,
	SOCIAL_SEAT_HERE,
	SOCIAL_SEAT_FREE,
	SOCIAL_SEAT_ELSEWHERE,
	SOCIAL_SEAT_PLATFORM_SIZE = 24,
};

/* the state the site says */
enum
{
	SOCIAL_MATCH_IDLE = 0,
	SOCIAL_MATCH_SEARCHING,
	SOCIAL_MATCH_FOUND,
	SOCIAL_MATCH_NO_GAME,
};

struct social_match_playlist
{
	char id[SOCIAL_MATCH_ID_SIZE];
	char name[SOCIAL_MATCH_NAME_SIZE];
	/* 0: free for all */
	int teams;
	int minimum;
	int maximum;
	int largest_party;
	/* players searching it now */
	int searching;
	/* players in its games now (the site's "playing"; 0 when it doesn't
	say): with those searching, its players, Halo 3's hopper population */
	int playing;
	/* the map sets one of which a player needs to play it (none: anyone) */
	int need_count;
	char needs[SOCIAL_MATCH_SETS][SOCIAL_MATCH_SET_SIZE];
	/* (Halo 2's hopper rules: 0 each when the site leaves them out) this
	copy's player's level in it, 1 to 50 as shown (0 none yet: browser.c
	fills it from the ratings service, GET /v2/ratings/players/<account>,
	never /v1/match); the access level (0 to 7) a player needs to see and
	search it ("required_level"), and whether it is listed to everyone
	anyway ("always_listed") */
	int level;
	int required_level;
	int always_listed;
};

struct social_match
{
	int playlist_count;
	struct social_match_playlist playlists[SOCIAL_MATCH_PLAYLISTS];
	/* (a POST's answer) SOCIAL_MATCH_*; has_state 0 for a GET's */
	int has_state;
	int state;
	/* searching: the playlist, seconds, whether this copy leads the search,
	the players searching, and no server free yet */
	char playlist[SOCIAL_MATCH_ID_SIZE];
	int seconds;
	int leader;
	int searching;
	int looking;
	/* found */
	char match[SOCIAL_MATCH_ID_SIZE];
	char map[SOCIAL_MATCH_NAME_SIZE];
	char game_type[SOCIAL_MATCH_NAME_SIZE];
	/* the starting weapons over the game type's ("br": the battle rifle start; "" its own) */
	char loadout[SOCIAL_MATCH_NAME_SIZE];
	/* 0 red, 1 blue, -1 none */
	int team;
	char join[SOCIAL_PARTY_LINK_SIZE];
	char ticket[SOCIAL_MATCH_TICKET_SIZE];
	long long expires;
	int poll_seconds;
	/* (kept by browser.c from its own ask, not from /v1/match) the
	profile's seat, whether the profile is busy (searching, in a match or
	a party: on the other machine when the seat is elsewhere), and the
	other machine's platform */
	int seat;
	int seat_busy;
	char seat_platform[SOCIAL_SEAT_PLATFORM_SIZE];
};

/* the playlist of that ID in match, or NULL */
const struct social_match_playlist *social_match_playlist(const struct social_match *match, const char *id);
/* whether a copy with the map sets has ("xbox,ce") can play the playlist:
it needs no set, or has one of those it needs */
int social_match_playable(const struct social_match_playlist *playlist, const char *has);

/* FIND GAME's link, halo://find/<playlist> (the site's Play page): the
playlist's ID as /v1/match lists it, 1 to SOCIAL_FIND_KEY_LENGTH of a-z,
0-9 and _ (capitals read as small letters), one slash at its end allowed,
nothing else. 1: a find link, its ID in key (size SOCIAL_MATCH_ID_SIZE);
-1: a find link whose playlist doesn't read (key ""); 0: not a find link.
The link only opens FIND GAME with the playlist chosen: the player's A
searches, never the link */
#define SOCIAL_FIND_LINK "halo://find/"
#define SOCIAL_FIND_KEY_LENGTH 32
int social_find_link_key(const char *text, char *key, int size);
/* whether a link given to a second copy of the game is one it passes to
the copy running (p2p_hand_off_invite), besides invites: a party's link,
halo://party/CODE (shorter than 64), or FIND GAME's (any halo://find/:
the running copy reads it, and says so when it doesn't read) */
int social_link_handed_over(const char *text);
/* the members of POST /v1/match besides the key: action ("" a poll,
"search" with value a playlist ID, "cancel", "joined" and "failed" with
value the match ID), the local players (1 to 4), the name and platform as
the party's, and the map sets this copy has ("xbox,ce"; a name that is not
one left out); -1 when something is not what the site could take */
int social_match_fields(char *fields, int size, const char *action, const char *value, int players, const char *name,
	const char *platform, const char *has);
/* a ticket's hexadecimal digits as its SOCIAL_MATCH_TICKET_BYTES bytes: 1,
else 0 */
int social_match_ticket_bytes(const char *hex, unsigned char *bytes);
/* "m:ss" of seconds into text */
void social_match_time(int seconds, char *text, int size);

#endif
