/*
DELTA_PEER.H

Delta Peer (docs/delta/peer.md): ChupathingyCE's own messages between the
machines of one game, beside OpenCE's game protocol, which stays as it is.

- A host that speaks it listens on DELTA_PEER_PORT (the game's port + 10)
  and puts the Delta tag in its advertisement.
- A client that joined such a host (the game's join, unchanged) sends HELLO;
  the host answers WELCOME, or LEGACY for another major. No answer within
  DELTA_PEER_HANDSHAKE_TIME means legacy only: the game never waits.
- Each pair uses the capabilities both have; the host sends every Delta
  client a ROSTER of every machine's claims (its platform key, its profile)
  and of what the whole room shares.
- Either side with a newer signed legacy table than the other's sends it
  (TABLE, in pieces; TABLE_HAVE says what each has): delta.c checks it.

Its sockets are the game's own Winsock layer's (xnet.c), so network.address
and the invite tunnel (p2p.c) carry them as they do the game's: no new path.

Two layers here: the sessions (struct delta_peer, delta_peer.c: no sockets,
no platform; the tests drive it directly) and the game's (delta_peer_game.c:
one session over real sockets, called from the shared source's hooks).
Nothing is trusted: a peer's claims are shown as claims and never decide
game state; its limits only make a host take fewer players.
*/

#ifndef HALO_DELTA_PEER_H
#define HALO_DELTA_PEER_H

#include "delta_chat_strikes.h"
#include "delta_wire.h"
#include "halo_console_features.h"

enum
{
	/* a game's machines and players (HALO_PORT_MAXIMUM_NETWORK_MACHINES and
	_PLAYERS): the original Xbox's game keeps 16 players and 17 machines (a
	dedicated host being machine 0; its 64 MB), so its sessions keep no more
	either */
#ifdef HALO_CONSOLE_PLAYERS
	/* (a console's own count: 16, or a test build's, configure.py
	--console-players) */
	DELTA_PEER_MAXIMUM_MACHINES = HALO_CONSOLE_PLAYERS + 1,
	DELTA_PEER_MAXIMUM_PLAYERS = HALO_CONSOLE_PLAYERS,
#else
	DELTA_PEER_MAXIMUM_MACHINES = 128,
	DELTA_PEER_MAXIMUM_PLAYERS = 128,
#endif
	/* a room limit nothing sets */
	DELTA_PEER_NO_LIMIT = 255,

	/* milliseconds: HELLO is sent again this often until answered, and the
	client gives up (legacy only) after the handshake time */
	DELTA_PEER_HELLO_INTERVAL = 500,
	DELTA_PEER_HANDSHAKE_TIME = 4000,
	/* the host sends its roster this often, and at once (no more often than
	the gap) when it changes */
	DELTA_PEER_ROSTER_INTERVAL = 5000,
	DELTA_PEER_ROSTER_GAP = 250,
	/* a client forgets a machine the roster has not named this long */
	DELTA_PEER_ROSTER_EXPIRY = 12000,
	/* a host takes a new session (a HELLO of a new session) from a machine
	at most this often */
	DELTA_PEER_NEW_SESSION_GAP = 1000,

	/* the messages a host takes from one machine, a second (and at once);
	a client from its host */
	DELTA_PEER_HOST_RATE = 10,
	DELTA_PEER_HOST_BURST = 20,
	DELTA_PEER_CLIENT_RATE = 50,
	DELTA_PEER_CLIENT_BURST = 100,
	/* the datagrams read in one frame */
	DELTA_PEER_FRAME_DATAGRAMS = 64,

	/* the legacy table's relay (milliseconds): a session's first pass waits
	this long after the handshake; a piece is sent to a machine at most this
	often (5 a second: under the host's DELTA_PEER_HOST_RATE from a machine,
	with room for the session's own messages); passes to one machine, at
	most this many a session, this far apart; a received table is checked
	(its signature) at most once a minute a machine; a piece-by-piece table
	from one machine is given up after this long without a piece; a host
	sends to at most this many machines at once */
	DELTA_PEER_TABLE_DELAY = 2000,
	DELTA_PEER_TABLE_GAP = 200,
	DELTA_PEER_TABLE_PASSES = 3,
	DELTA_PEER_TABLE_PASS_GAP = 60000,
	DELTA_PEER_TABLE_CHECK_GAP = 60000,
	DELTA_PEER_TABLE_STALE = 5000,
	DELTA_PEER_TABLE_SENDS = 4,
	/* (and says TABLE_HAVE to a machine at most once a second) */
	DELTA_PEER_TABLE_HAVE_GAP = 1000,
	/* the game's map (MAP) is sent to a client at once when it changes, and
	again this often (a datagram lost) */
	DELTA_PEER_MAP_INTERVAL = 5000,
	/* ... and the game's player traits (TRAITS) the same way */
	DELTA_PEER_TRAITS_INTERVAL = 5000,
	/* ... and the host's rules (HOST_RULES) */
	DELTA_PEER_HOST_RULES_INTERVAL = 5000,
	/* HOST_NUMBER: every second for this long after it changes, then as
	the host's rules are */
	DELTA_PEER_HOST_NUMBER_BURST = 20000,
	DELTA_PEER_HOST_NUMBER_BURST_INTERVAL = 1000,
	/* a client's party tag (PARTY_TAG): at once when it changes, and again
	this often (a datagram lost) */
	DELTA_PEER_PARTY_TAG_INTERVAL = 5000,
	/* (host) a machine's party tag, once it has one, changes no sooner than
	this after its last change: a tag is the client's word, and flipping it
	must not keep the host rearranging teams */
	DELTA_PEER_PARTY_TAG_HOLD = 30000,
	/* a client's match ticket (MATCH_TICKET): at once, and again this often
	while it has one; a host takes a machine's new ticket at most this often
	(the host checks each new one's signature) */
	DELTA_PEER_MATCH_TICKET_INTERVAL = 3000,
	/* (the first DELTA_PEER_MATCH_TICKET_QUICK sends after WELCOME or a new
	ticket go this often: a lost one is sent again well inside the host's
	shortest wait for it) */
	DELTA_PEER_MATCH_TICKET_SOON = 500,
	DELTA_PEER_MATCH_TICKET_QUICK = 4,
	DELTA_PEER_MATCH_TICKET_HOLD = 1000,

	/* moderation (milliseconds where a time): the host takes MOD_ACTION
	from a machine at most this often (and at once); checks a machine's
	signatures (PROOF, BIND_ANSWER) at most this often; says MOD_CHALLENGE
	again (to a machine that has not signed in), MOD_STATE (to one that
	has) and a waiting MOD_BIND with the roster; a bind waits this long for
	its answer; a client keeps a notice or result to show this long */
	DELTA_PEER_MODERATION_ACTION_RATE = 1,
	DELTA_PEER_MODERATION_ACTION_BURST = 3,
	DELTA_PEER_MODERATION_SIGNATURE_RATE = 2,
	DELTA_PEER_MODERATION_SIGNATURE_BURST = 2,
	DELTA_PEER_MODERATION_BIND_TIME = 120000,

	/* chat (docs/delta/peer.md, Chat): the host takes CHAT_SAY from a machine at
	most this often (and at once), says CHAT_CONFIG again this often (and on
	a change, no sooner than the roster's gap); a client takes CHAT_LINE at
	most this often (and at once), and keeps the last lines it heard */
	DELTA_PEER_CHAT_SAY_RATE = 1,
	DELTA_PEER_CHAT_SAY_BURST = 3,
	/* past the rate, a machine's lines refused this long (its chat paused;
	delta_peer_set_chat_cooldown) */
	DELTA_PEER_CHAT_COOLDOWN = 5000,
	DELTA_PEER_CHAT_CONFIG_INTERVAL = 10000,
	DELTA_PEER_CHAT_LINE_RATE = 10,
	DELTA_PEER_CHAT_LINE_BURST = 20,
	DELTA_PEER_CHAT_LINES = 32,

	/* team changes: TEAM_REQUEST a host takes from one machine (the host's
	own rules space them out further: team_change.c) */
	DELTA_PEER_TEAM_RATE = 1,
	DELTA_PEER_TEAM_BURST = 3,
	/* the lobby's READY: LOBBY_READY a host takes from one machine, and
	how often the state goes to each client unchanged */
	DELTA_PEER_LOBBY_RATE = 2,
	DELTA_PEER_LOBBY_BURST = 8,
	DELTA_PEER_LOBBY_STATE_INTERVAL = 3000,

	/* server badges (docs/server-badges.md): the client asks its host this
	often, at most this many times a session; the host answers one machine
	at most this often (and at once) */
	DELTA_PEER_BADGE_INTERVAL = 2000,
	DELTA_PEER_BADGE_ASKS = 3,
	DELTA_PEER_BADGE_RATE = 1,
	DELTA_PEER_BADGE_BURST = 1,
	/* reports: REPORT a host takes from one machine (the host's own rules,
	server_reports.c, take fewer still) */
	DELTA_PEER_REPORT_RATE = 1,
	DELTA_PEER_REPORT_BURST = 3,
	/* the scripts' rcon (server/docs/lua.md, Scripts' rcon), budgets of their
	own beside the ones above (a script's lines come as fast as it prints
	them): SCRIPT_COMMAND a host takes from one machine, and a client sends,
	a second (and at once); SCRIPT_LINE a client takes from its host (the
	host sends a machine at most DELTA_PEER_SCRIPT_RATE a second, so twice
	that leaves room for a late datagram) */
	DELTA_PEER_SCRIPT_RATE = 30,
	DELTA_PEER_SCRIPT_BURST = 30,
	DELTA_PEER_SCRIPT_LINE_RATE = 60,
	DELTA_PEER_SCRIPT_LINE_BURST = 120,

	/* voice (docs/delta/peer.md, Voice), budgets of its own beside the ones
	above (50 frames a second would take a machine's whole budget): VOICE_UP
	a host takes from a machine, a second (and at once), and VOICE_DOWN a
	client takes from its host; the machines talking at once, on a dedicated
	server and on a player's host, whose upload is a home connection's and
	sends each talker to every listener (one counts as
	talking for DELTA_PEER_VOICE_TALKING_TIME after its last frame, and keeps
	its place); a client says the channels it hears this often, and a host
	sends a machine voice only while it said so within the expiry; the host
	says VOICE_CONFIG this often (and on a change, no sooner than the
	roster's gap), and a client that hears none for the expiry forgets it
	(voice off); the voice datagrams read in one frame, beside the others */
	DELTA_PEER_VOICE_UP_RATE = 50,
	DELTA_PEER_VOICE_UP_BURST = 10,
	DELTA_PEER_VOICE_DOWN_RATE = 400,
	DELTA_PEER_VOICE_DOWN_BURST = 80,
	DELTA_PEER_VOICE_TALKERS = 8,
	DELTA_PEER_VOICE_TALKERS_LISTEN = 4,
	DELTA_PEER_VOICE_TALKING_TIME = 500,
	DELTA_PEER_VOICE_HEARS_INTERVAL = 2000,
	DELTA_PEER_VOICE_HEARS_EXPIRY = 6000,
	DELTA_PEER_VOICE_CONFIG_INTERVAL = 10000,
	DELTA_PEER_VOICE_CONFIG_EXPIRY = 25000,
	DELTA_PEER_VOICE_FRAME_DATAGRAMS = 256,

	/* verified names (docs/delta/peer.md, Verified names; milliseconds where a
	time): the host says ID_CHALLENGE this often; checks a machine's proofs
	at most this often (and at once: one for each local player); sends every
	card to every client again this often, at most this many cards a frame
	to a client; keeps a withdrawn card this long (so every client hears it);
	a client sends a local player's proof again this often while the host
	has not relayed it, and proves again this often anyway (so its card is
	never older than the checkers take: identity.h's IDENTITY_PROOF_*) */
	DELTA_PEER_IDENTITY_CHALLENGE_INTERVAL = 5000,
	DELTA_PEER_IDENTITY_PROOF_RATE = 4,
	DELTA_PEER_IDENTITY_PROOF_BURST = 4,
	DELTA_PEER_IDENTITY_CARD_INTERVAL = 30000,
	DELTA_PEER_IDENTITY_CARDS_A_FRAME = 8,
	DELTA_PEER_IDENTITY_WITHDRAWN_TIME = 30000,
	DELTA_PEER_IDENTITY_PROOF_GAP = 10000,
	DELTA_PEER_IDENTITY_RENEW = 900000,
	/* every card kept is checked again this often (its proof's age, its
	certificate's dates, the revocation list as it is now): one that fails
	is withdrawn (the host) or dropped (a client) */
	DELTA_PEER_IDENTITY_RECHECK = 60000,
	/* (seconds) how old a proof may be when its host takes it, and when
	another client checks its card; and when the host checks a card it
	keeps again (its own age and the time its client proves again in) */
	DELTA_PEER_IDENTITY_HOST_AGE = 600,
	DELTA_PEER_IDENTITY_CARD_AGE = 1800,
	DELTA_PEER_IDENTITY_KEPT_AGE = 1500
};

/* a client's badge check with its host (delta_peer_client_badge) */
enum delta_peer_badge_state
{
	/* not asked: the host did not agree to server_badge, or no handshake */
	_delta_peer_badge_none = 0,
	/* BADGE_ASK sent, no answer yet */
	_delta_peer_badge_asking,
	/* BADGE heard for this session's nonce (checked by server_badge.c,
	not here) */
	_delta_peer_badge_answered,
	/* the handshake is done and the host did not agree to server_badge:
	it has no badge to show */
	_delta_peer_badge_unoffered
};

/* the verified players' cards a session keeps: one for each player the game
may have (a console leaves verified names out for now, and keeps one) */
#ifdef HALO_CONSOLE_NO_DELTA_IDENTITY
#define DELTA_PEER_IDENTITY_CARDS 1
#else
#define DELTA_PEER_IDENTITY_CARDS DELTA_PEER_MAXIMUM_PLAYERS
#endif

/* a verified player, as a checked proof says (docs/delta/peer.md, Verified
names): the device certificate's account, handle and the rest, and the tag
its proof claims (the site's own card has the last word on it) */
struct delta_peer_identity
{
	/* the account: the profile's player ID (the copy's while it has no
	profile, and no handle) */
	unsigned char account[DELTA_WIRE_PLAYER_ID_SIZE];
	unsigned char device_id[DELTA_WIRE_PLAYER_ID_SIZE];
	unsigned char device_key[32];
	/* lowercase a-z 0-9 _ -; empty with no profile */
	char handle[24];
	/* as the proof says it (empty: none) */
	char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
	/* its platform (enum delta_platform), certificate flags and
	capabilities (identity.h's IDENTITY_FLAG_ and IDENTITY_CAN_) */
	int platform;
	int flags;
	delta_u32 capabilities;
	/* the network the certificate belongs to (delta-spec's link.md,
	"Networks": the one whose root key signed its issuer certificate), its
	domain ("chupathingy.org"; empty where the checker doesn't say), and
	whether it is another network than this machine's own: such a player
	shows as Name:domain, and gets no role, ban or site card. The account
	is the pair of network and account */
	char network[254];
	int other_network;
	/* the proof said the challenge was bound to the host its player
	connected to (DELTA_WIRE_IDENTITY_BOUND): only such a player's account
	is given roles or bans; any other shows a name, and nothing more */
	int bound;
};

/* the room's limits (delta_peer_room_limit) */
enum delta_peer_limit
{
	/* the most players the game may have: the host's host_players and every
	Delta machine's join limit (join_players_opt_in for one opted in) */
	_delta_peer_limit_players = 0
};

/* a client's handshake */
enum delta_peer_client_state
{
	_delta_peer_client_off = 0,
	/* HELLO sent, no answer yet */
	_delta_peer_client_waiting,
	_delta_peer_client_delta,
	/* the host answered LEGACY, or nothing, or said BYE: the legacy
	protocol alone until the client leaves the game */
	_delta_peer_client_legacy
};

/* what a session asks of the machine it runs on */
struct delta_peer_env
{
	void *context;
	/* a datagram to ipv4 (as in_addr's s_addr: compared, never read) and
	port (host order) */
	void (*send_datagram)(void *context, delta_u32 ipv4, unsigned short port, const unsigned char *data, int size);
	/* a line for the log (never an address) */
	void (*log_line)(void *context, const char *text);
	/* a random number (sessions) */
	delta_u32 (*random_number)(void *context);
	/* (may be NULL: no relay) the legacy table's relay (delta.c's
	delta_legacy_serial, _signed and _offer): this machine's serial now (0
	the built-in table; DELTA_WIRE_TABLE_NONE: it takes no tables and
	sends none); its signed table into buffer (its size, 0 for none); a
	signed table from another machine, checked and taken if newer (1) */
	delta_u32 (*legacy_table_serial)(void *context);
	int (*legacy_table_signed)(void *context, unsigned char *buffer, int size);
	int (*legacy_table_offer)(void *context, const unsigned char *table, int size);
	/* (may be NULL: none) whether the legacy table's kill switch turns a
	capability off (delta_capability_disabled): never offered, agreed or
	used while it does, whatever local.capabilities has */
	int (*capability_disabled)(void *context, int capability);
	/* (may be NULL: delta.h's defaults) the platform policy's row for a
	platform, which the signed legacy table may tune
	(delta_peer_platform_policy): key holds the defaults on the way in */
	void (*platform_policy)(void *context, int platform, struct delta_platform_key *key);
	/* (a client's; may be NULL: it never signs) the moderator key's
	signature of message, and the key: 1, else 0 (no player key). Called
	only when the player acts (signs in, answers a bind) */
	int (*moderation_sign)(void *context, const unsigned char *message, int size,
		unsigned char key[DELTA_WIRE_MODERATION_KEY_SIZE], unsigned char signature[DELTA_WIRE_MODERATION_SIGNATURE_SIZE]);
	/* (a client's; may be NULL: none needed) the binding a challenge from
	the host at ipv4 must carry: 1 and it in binding (the invite's host
	identity this machine joined through), 0 if any will do (a LAN host),
	-1 if this machine cannot tell and signs nothing */
	int (*moderation_binding)(void *context, delta_u32 host_ipv4, char *binding, int size);
	/* verified names (may be NULL: the identity capability is never
	offered): a proof of a local player of machine_index checked against
	the nonce the host challenged that machine's session with and the
	host's binding (the root keys, the dates, the revocation list, the
	proof no older than age seconds, the signature): 1 and who it proves in
	identity, else 0 */
	int (*identity_check)(void *context, const struct delta_wire_id_proof *proof, const unsigned char *nonce,
		const char *binding, int binding_length, int machine_index, unsigned long age,
		struct delta_peer_identity *identity);
	/* (may be NULL: this machine proves no one) a proof of this machine's
	local player for the nonce and binding, as machine_index: 1 and it in
	proof, 0 if that local player proves nothing (no certificate, a guest
	Halo profile, not shared). It signs flags (DELTA_WIRE_IDENTITY_BOUND
	when this machine checked the binding against its connection) and the
	time now. With proof NULL, only whether it would: no signature made */
	int (*identity_prove)(void *context, int local_player, const unsigned char *nonce, const char *binding,
		int binding_length, int machine_index, int flags, struct delta_wire_id_proof *proof);
};

/* a host's moderation (the dedicated server's: delta_moderation.h's
struct, the session's view); a host with none does not offer moderation */
struct delta_peer_moderation_host
{
	void *context;
	/* a machine proved its moderator key this session (key), or it is
	forgotten (key NULL: the session ended, the machine left) */
	void (*machine_key)(void *context, int machine_index, const unsigned char *key);
	/* the role a key has now (enum delta_moderation_role), its permissions
	and its longest timed ban */
	int (*key_role)(void *context, const unsigned char *key, delta_u32 *permissions, delta_u32 *ban_minutes);
	/* a signed action of a machine's key (its signature, sequence and kind
	checked; its permission is the host's to check): 1 if done, and what to
	tell the player in result */
	int (*action)(void *context, int machine_index, const unsigned char *key, int action, int target_machine,
		int minutes, const char *reason, char *result, int result_size);
	/* a bind's answer, signed by key (for the request the host sent) */
	void (*bind_answer)(void *context, int machine_index, delta_u32 request, int accepted, const unsigned char *key);
	/* (may be NULL) a machine's local player proved who they are
	(identity), or no longer is (NULL: withdrawn, or the machine left) */
	void (*machine_identity)(void *context, int machine_index, int local_player,
		const struct delta_peer_identity *identity);
	/* (may be NULL: key_role alone) the role of a machine signed in with
	key: the key's, or one of its verified accounts' (whichever is higher),
	its permissions and its longest timed ban */
	int (*machine_role)(void *context, int machine_index, const unsigned char *key, delta_u32 *permissions,
		delta_u32 *ban_minutes);
	/* (may be NULL: none) the actions it takes beyond the first and their
	state, MOD_STATE's DELTA_WIRE_MOD_STATE_* (lock and unlock, joins
	locked now); a change goes out with delta_peer_moderation_roles_changed */
	int (*actions)(void *context);
};

/* a host's chat (the game's: delta_peer_game.c routes lines by team and
names their speakers); a host with none takes no CHAT_SAY */
struct delta_peer_chat_host
{
	void *context;
	/* a machine's player said a line (its session's sequence, rate, repeat,
	text, the host's mode and the machine's mute checked): 0 if it is
	relayed (the host sends it on with delta_peer_chat_line), else why not
	(enum delta_chat_refusal) */
	int (*say)(void *context, int machine_index, int scope, const char *text, int length);
};

/* a host's team changes (the game's: port/linux/game/team_change.c); a
host with none does not offer team_change */
struct delta_peer_team_host
{
	void *context;
	/* a machine asks for its player (the game's player list index) to
	change to a team (0, 1, or DELTA_WIRE_TEAM_OTHER): its answer (enum
	delta_team_result), the player's team now in team, and with too soon the
	seconds to wait in seconds */
	int (*request)(void *context, int machine_index, int player, int team, int *team_now, int *seconds);
};

/* a host's lobby (the game's: port/linux/game/lobby_screen.c); a host with
none (a dedicated server, the Xbox menus) does not offer lobby_ready */
struct delta_peer_lobby_host
{
	void *context;
	/* a machine says one of its players (the game's player list index) is
	ready, or not any more: 1 taken, 0 not (no such player of the machine) */
	int (*ready)(void *context, int machine_index, int player, int ready);
};

/* a host's reports (the dedicated server's: port/linux/host/server_reports.c); a
host with none does not offer reports */
struct delta_peer_report_host
{
	void *context;
	/* a machine's player reports another: its answer (enum
	delta_report_result), and in flags DELTA_WIRE_REPORT_SEND_CLIP when the
	clip should go to the site, with the token the host made for it in
	clip_token (DELTA_WIRE_REPORT_CLIP_TOKEN_SIZE bytes; the report it sends
	the site names it) */
	int (*report)(void *context, int machine_index, const struct delta_wire_report *report, int *flags,
		unsigned char *clip_token);
};

/* the scripts' rcon (server/docs/lua.md, Scripts' rcon): the host's server
scripts get a machine's command (its session agreed to script_rcon; read and
checked for its shape, not what it says) */
struct delta_peer_script_host
{
	void *context;
	void (*command)(void *context, int machine_index, const struct delta_wire_script_command *command);
};

/* ... and a client's scripts the host's lines for its player */
struct delta_peer_script_client
{
	void *context;
	void (*line)(void *context, const struct delta_wire_script_line *line);
};

/* voice: where a game's machines' players are, as the host's game has them
each frame (delta_peer_set_voice_world), for its routing (delta_peer_voice_route) */
struct delta_peer_voice_member
{
	/* a machine of the game with a player: its first player's index (the
	game's player list), team, whether it is alive, and where it is (the
	game's world units) */
	unsigned char present;
	unsigned char player;
	unsigned char team;
	unsigned char alive;
	float position[3];
	/* (the game's rules, _delta_voice_channel_game) position is where the
	player is, or where they died: alive, or dead with a body */
	unsigned char placed;
};

struct delta_peer_voice_world
{
	/* a game is being played (not the pregame lobby or the postgame), its
	game type has teams, it is co-op (everyone a teammate) */
	unsigned char in_game;
	unsigned char teams;
	unsigned char coop;
	struct delta_peer_voice_member members[DELTA_PEER_MAXIMUM_MACHINES];
};

/* where frames heard go: a client's from its host (VOICE_DOWN), and a
player's host's own player's from its clients (the same, made by the host);
the frame's bytes are down->length, read in place */
struct delta_peer_voice_client
{
	void *context;
	void (*heard)(void *context, const struct delta_wire_voice_down *down, const unsigned char *packet);
};

/* the host's voice with a client's session */
struct delta_peer_host_voice
{
	struct delta_rate rate;
	/* the channels it hears (VOICE_UP's), its party's tag, and when it last
	said them (any VOICE_UP) */
	int has_hears;
	unsigned char hears;
	unsigned char party[DELTA_WIRE_VOICE_PARTY_TAG_SIZE];
	delta_u32 hears_time;
	/* VOICE_CONFIG as last sent, and when */
	int config_sent;
	struct delta_wire_voice_config config;
	delta_u32 config_time;
};

/* the client's object sync (docs/delta/peer.md, Object sync): what its host's
UNIT_VITALS and OBJECT_NAMES said, each as it comes (both agreed to
object_sync; read and checked for their shape, not what they name) */
struct delta_peer_objects_client
{
	void *context;
	void (*vitals)(void *context, const struct delta_wire_unit_vitals *vitals);
	void (*names)(void *context, const struct delta_wire_object_names *names);
};

/* the client's grenade counts (docs/delta/peer.md, Grenade counts): what its
host's GRENADE_COUNTS said, as it comes (both agreed to grenade_counts;
read and checked for its shape, not what it names) */
struct delta_peer_grenades_client
{
	void *context;
	void (*counts)(void *context, const struct delta_wire_grenade_counts *counts);
};

/* the Shadowrun game type's (port/linux/game/shadowrun_network.c): a
client's state from its host, a host's request from a machine (its bytes,
as they come: the game type checks them). Set only in Shadowrun mode; a
machine without it does not offer shadowrun */
struct delta_peer_shadowrun
{
	void *context;
	void (*state)(void *context, const unsigned char *bytes, int size);
	void (*request)(void *context, int machine_index, const unsigned char *bytes, int size);
};

/* a host's server badge (the dedicated server's: its certificate and its
link key, port/linux/host/server_link.h); a host with none does not offer
server_badge */
struct delta_peer_badge_host
{
	void *context;
	/* the certificate (at most size bytes) and the key's signature of the
	nonce, the host's invite and the client's session (server_badge.h's
	proof message, DELTA_WIRE_BADGE_PROOF_BOUND): the certificate's length,
	0 if there is none now */
	int (*answer)(void *context, const unsigned char *nonce, delta_u32 session, unsigned char *signature,
		unsigned char *certificate, int size);
};

/* a client's badge check with its host */
struct delta_peer_client_badge
{
	/* enum delta_peer_badge_state */
	int state;
	int asks;
	delta_u32 ask_time;
	unsigned char nonce[DELTA_WIRE_BADGE_NONCE_SIZE];
	struct delta_wire_badge badge;
};

/* the host's chat with a client's session */
struct delta_peer_host_chat
{
	/* the last CHAT_SAY's sequence */
	delta_u32 sequence;
	struct delta_rate rate;
	/* the last line relayed: its fingerprint and when */
	int has_last;
	delta_u32 last_fingerprint;
	delta_u32 last_time;
	/* its lines refused until then, once it said too much too fast; and
	its pauses, which grow with repeat spam (delta_peer_set_chat_grows) */
	int paused;
	delta_u32 paused_until;
	struct delta_chat_strikes strikes;
	/* CHAT_CONFIG as last sent, and when */
	int config_sent;
	struct delta_wire_chat_config config;
	delta_u32 config_time;
};

/* a client's chat with its host */
struct delta_peer_client_chat
{
	delta_u32 sequence;
	/* CHAT_CONFIG as heard (has_config: some heard) */
	int has_config;
	struct delta_wire_chat_config config;
	delta_u32 config_time;
	struct delta_rate rate;
	/* the lines heard, the last DELTA_PEER_CHAT_LINES of them: line n
	(from 0) is at n % DELTA_PEER_CHAT_LINES while n >= received - that */
	delta_u32 received;
	struct delta_wire_chat_line lines[DELTA_PEER_CHAT_LINES];
	/* the last refusal, and how many have come */
	delta_u32 refused_count;
	struct delta_wire_chat_refused refused;
};

/* the host's moderation with a client's session */
struct delta_peer_host_moderation
{
	/* the challenge said (its nonce and binding) */
	int challenged;
	unsigned char nonce[DELTA_WIRE_MODERATION_NONCE_SIZE];
	int binding_length;
	char binding[DELTA_WIRE_MODERATION_BINDING_SIZE + 1];
	/* its key proved */
	int verified;
	unsigned char key[DELTA_WIRE_MODERATION_KEY_SIZE];
	/* the last action's sequence */
	delta_u32 sequence;
	struct delta_rate action_rate;
	struct delta_rate signature_rate;
	/* MOD_STATE as last sent */
	int state_sent;
	struct delta_wire_mod_state state;
	/* a bind waiting for its answer */
	int binding_request;
	struct delta_wire_mod_bind bind;
	delta_u32 bind_time;
};

/* a client's moderation with its host */
struct delta_peer_client_moderation
{
	int challenged;
	unsigned char nonce[DELTA_WIRE_MODERATION_NONCE_SIZE];
	int binding_length;
	char binding[DELTA_WIRE_MODERATION_BINDING_SIZE + 1];
	/* PROOF sent (the player signed in); MOD_STATE heard */
	int signed_in;
	int has_state;
	struct delta_wire_mod_state state;
	delta_u32 sequence;
	/* the last result and notice heard (count: how many so far) */
	delta_u32 result_count;
	struct delta_wire_mod_result result;
	delta_u32 notice_count;
	struct delta_wire_mod_notice notice;
	/* a bind waiting for the player's answer */
	int bind_waiting;
	struct delta_wire_mod_bind bind;
	delta_u32 bind_time;
};

/* a verified player's card: the host's, proved to it (its own players' too);
a client's, relayed by its host and checked again */
struct delta_peer_card
{
	int used;
	unsigned char machine_index;
	unsigned char local_player;
	/* (the host's) raised whenever it changes; and when it was withdrawn
	(proof.certificate_length 0), kept a while so that every client hears */
	delta_u32 generation;
	delta_u32 withdrawn_time;
	/* when it was last checked (DELTA_PEER_IDENTITY_RECHECK) */
	delta_u32 checked_time;
	/* the nonce its machine's session was challenged with */
	unsigned char nonce[DELTA_WIRE_IDENTITY_NONCE_SIZE];
	struct delta_wire_id_proof proof;
	struct delta_peer_identity identity;
};

/* this machine */
struct delta_peer_local
{
	delta_u32 capabilities;
	/* the second capability word (bits 32 to 63: 1 << _delta_capability_2_...)
	and the title's own features (registry.md, Title features), said in its
	HELLO and WELCOME; 0 offers none */
	delta_u32 capabilities_2;
	delta_u32 title_features;
	/* the game modes it plays (network_rules.h's NETWORK_RULES_MODES_*),
	said in its HELLO and WELCOME (docs/modes.md) */
	delta_u32 modes;
	/* the players it may play with, said in its HELLO (1 to 4: its first
	and each other controller that could join; 0 not said) */
	unsigned char local_players;
	unsigned short legacy_version;
	/* (with no legacy_table_serial in the env: this, which never changes) */
	delta_u32 legacy_table_serial;
	struct delta_platform_key key;
	char build[DELTA_WIRE_BUILD_SIZE + 1];
	int has_profile;
	struct delta_wire_profile profile;
	/* a host that applies no platform caveats (network.host_platform_limits
	= false: for testing) */
	int ignore_platform_limits;
};

/* a machine of the game, as the game says (the host's view) */
struct delta_peer_game_machine
{
	unsigned char machine_index;
	/* the host's own */
	unsigned char local;
	delta_u32 ipv4;
};

/* what is known of a machine: the host's from the handshakes, a client's
from the roster */
struct delta_peer_machine
{
	int known;
	/* DELTA_ROSTER_* */
	unsigned char flags;
	delta_u32 capabilities;
	/* (the host's) its agreed second word */
	delta_u32 capabilities_2;
	struct delta_platform_key key;
	struct delta_wire_profile profile;
	delta_u32 seen_time;
	/* (a client's) the roster named it without Delta, and not as a bot: a
	Legacy game's machine (OpenCE's), for the scoreboard */
	unsigned char legacy;
};

/* the legacy table's relay with one machine (the host's with each client,
a client's with its host) */
struct delta_peer_relay
{
	/* its serial, from the handshake and TABLE_HAVE */
	delta_u32 their_serial;
	/* the session's start (passes wait DELTA_PEER_TABLE_DELAY) */
	delta_u32 start_time;
	/* sending to it: the serial, the next piece's offset, when the last
	piece went */
	int sending;
	delta_u32 sending_serial;
	delta_u32 offset;
	delta_u32 piece_time;
	/* passes begun, and when the last began */
	int passes;
	delta_u32 pass_time;
	/* a table from it checked, and when */
	int checked;
	delta_u32 check_time;
	/* TABLE_HAVE said to it, and when */
	int said;
	delta_u32 said_time;
	/* the serial last said to it in TABLE_HAVE (this machine's changed:
	said again) */
	delta_u32 said_serial;
};

/* the host's view of a client machine's session */
struct delta_peer_host_peer
{
	int used;
	delta_u32 ipv4;
	unsigned short port;
	delta_u32 session;
	delta_u32 session_time;
	delta_u32 agreed;
	/* the agreed second word and title features */
	delta_u32 agreed_2;
	delta_u32 title_features_agreed;
	struct delta_wire_hello hello;
	int has_profile;
	struct delta_wire_profile profile;
	struct delta_peer_relay relay;
	/* the game's map as last sent to it (the host's map_generation; 0:
	none), and when */
	delta_u32 map_sent_generation;
	delta_u32 map_time;
	/* the game's traits as last sent to it (traits_generation), and when */
	delta_u32 traits_sent_generation;
	delta_u32 traits_time;
	/* the host's rules as last sent to it (rules_generation), and when */
	delta_u32 rules_sent_generation;
	delta_u32 rules_time;
	/* the host's number as last sent to it (number_generation), and when */
	delta_u32 number_sent_generation;
	delta_u32 number_time;
	struct delta_peer_host_moderation moderation;
	struct delta_peer_host_chat chat;
	/* team changes: the last TEAM_REQUEST's sequence, and their rate */
	delta_u32 team_sequence;
	struct delta_rate team_rate;
	/* reports: the last REPORT's sequence, and their rate */
	delta_u32 report_sequence;
	struct delta_rate report_rate;
	/* the lobby's READY: the last LOBBY_READY's sequence and their rate,
	and the lobby's state as last sent to it (lobby_generation), and when */
	delta_u32 lobby_sequence;
	struct delta_rate lobby_rate;
	delta_u32 lobby_sent_generation;
	delta_u32 lobby_time;
	struct delta_peer_host_voice voice;
	/* verified names: its proofs' rate, the challenge last said, and each
	card's generation as last sent to it (0: not sent), and when every card
	was last sent again */
	struct delta_rate identity_rate;
	/* the nonce of this session (a new one with every session: a new HELLO,
	a machine joining or taking another's index) */
	unsigned char identity_nonce[DELTA_WIRE_IDENTITY_NONCE_SIZE];
	int identity_challenged;
	delta_u32 identity_challenge_time;
	delta_u32 identity_card_sent[DELTA_PEER_IDENTITY_CARDS];
	delta_u32 identity_cards_time;
	/* BADGE_ASK's rate */
	struct delta_rate badge_rate;
	/* party teams: the party tag it sent (zeros: none), and when it last
	changed (party_tag_changes: how often, so the first one isn't held) */
	int has_party_tag;
	unsigned char party_tag[DELTA_WIRE_PARTY_TAG_SIZE];
	delta_u32 party_tag_time;
	int party_tag_changes;
	/* matchmaking: the ticket it showed (has_match_ticket 0: none), when it
	last changed, and how many times (the game checks each new one) */
	int has_match_ticket;
	unsigned char match_ticket[DELTA_WIRE_MATCH_TICKET_SIZE];
	delta_u32 match_ticket_time;
	unsigned int match_ticket_serial;
};

/* the room for a signed legacy table going out or coming in: the console
relays none (it sets only the serial hook, to DELTA_WIRE_TABLE_NONE: relaying()
is false),
and its 64 MB do not keep 128 KB for one */
#ifdef HALO_XBOX_CONSOLE
#define DELTA_PEER_TABLE_BYTES 1
#else
#define DELTA_PEER_TABLE_BYTES DELTA_LEGACY_SIGNED_SIZE
#endif

/* a signed legacy table coming in, piece by piece: one at a time, from one
machine */
struct delta_peer_table_in
{
	int active;
	/* its machine (the host's client), or -1 (a client's host) */
	int from;
	delta_u32 serial;
	delta_u32 total;
	/* the pieces in (bit n % 32 of word n / 32: the piece at
	n * DELTA_WIRE_TABLE_CHUNK) */
	delta_u32 pieces[(DELTA_WIRE_TABLE_CHUNKS + 31) / 32];
	delta_u32 time;
	unsigned char data[DELTA_PEER_TABLE_BYTES];
};

struct delta_peer
{
	struct delta_peer_env env;
	struct delta_peer_local local;
	/* 0 off, 1 client, 2 host */
	int mode;

	/* the host's */
	struct delta_peer_game_machine game_machines[DELTA_PEER_MAXIMUM_MACHINES];
	int game_machine_count;
	struct delta_peer_host_peer peers[DELTA_PEER_MAXIMUM_MACHINES];
	struct delta_rate rates[DELTA_PEER_MAXIMUM_MACHINES];
	/* a table from each machine checked, and when (as the rates, the
	machine's for the game: a new session keeps it) */
	unsigned char table_checked[DELTA_PEER_MAXIMUM_MACHINES];
	delta_u32 table_check_time[DELTA_PEER_MAXIMUM_MACHINES];
	int roster_dirty;
	delta_u32 roster_time;
	int roster_sent;
	/* the machines of the game that are the host's computer players
	(delta_peer_set_bot_machines) */
	unsigned char bot_machines[DELTA_PEER_MAXIMUM_MACHINES];
	/* the game's map (delta_peer_set_map), and a number raised each time it
	changes (0: none set) */
	struct delta_wire_map map;
	delta_u32 map_generation;
	/* the game's player traits (delta_peer_set_traits), and a number raised
	each time they change (0: none set) */
	struct delta_wire_traits traits;
	delta_u32 traits_generation;
	/* the host's rules (delta_peer_set_host_rules), and a number raised
	each time they change (0: none set) */
	struct delta_wire_host_rules rules;
	delta_u32 rules_generation;
	/* the lobby's state (delta_peer_set_lobby_state): its generation is
	the state's own (0: none set) */
	struct delta_wire_lobby_state lobby_state;
	/* whether it is sent (the lobby up): off between lobbies, its generation
	kept, so that the next lobby's state is newer than any a client holds */
	int lobby_state_active;
	/* the host's number (delta_peer_set_host_number), and a number raised
	each time it changes (0: none set) */
	unsigned number;
	delta_u32 number_generation;
	/* when the host first sent a new number (number_burst_generation's):
	for DELTA_PEER_HOST_NUMBER_BURST it is sent every second, as a lost
	datagram would leave a client on the number before */
	delta_u32 number_burst_generation;
	delta_u32 number_burst_time;
	/* each game machine's address and when the host first saw it in the
	game with it (0 address: not in the game): its handshake's window starts
	there (delta_peer_machine_lacks) */
	delta_u32 machine_seen_ipv4[DELTA_PEER_MAXIMUM_MACHINES];
	delta_u32 machine_seen_time[DELTA_PEER_MAXIMUM_MACHINES];
	unsigned char machine_seen[DELTA_PEER_MAXIMUM_MACHINES];

	/* the client's */
	int client_state;
	delta_u32 host_ipv4;
	unsigned short host_port;
	delta_u32 session;
	delta_u32 handshake_start;
	delta_u32 hello_time;
	unsigned char machine_index;
	struct delta_wire_welcome welcome;
	delta_u32 agreed;
	/* the agreed second word and title features with the host */
	delta_u32 agreed_2;
	delta_u32 title_features_agreed;
	struct delta_rate host_rate;
	struct delta_peer_relay host_relay;
	/* the host's map (MAP), and a number raised each time it changes (0:
	none heard) */
	struct delta_wire_map host_map;
	delta_u32 host_map_generation;
	/* the host's traits (TRAITS), and a number raised each time they change
	(0: none heard) */
	struct delta_wire_traits host_traits;
	delta_u32 host_traits_generation;
	/* the host's rules (HOST_RULES), and a number raised each time they
	change (0: none heard) */
	struct delta_wire_host_rules host_rules;
	delta_u32 host_rules_generation;
	/* the lobby's state (LOBBY_STATE) as last heard (its generation 0:
	none heard), and the client's last LOBBY_READY's sequence */
	struct delta_wire_lobby_state host_lobby_state;
	delta_u32 lobby_sequence;
	/* the host's number (HOST_NUMBER), and a number raised each time it
	changes (0: none heard) */
	unsigned host_number;
	delta_u32 host_number_generation;

	/* both: the legacy table relayed; this machine's signed table as it
	goes out (its serial: 0 not read yet), and one coming in */
	delta_u32 table_out_serial;
	int table_out_size;
	unsigned char table_out[DELTA_PEER_TABLE_BYTES];
	struct delta_peer_table_in table_in;

	/* both: what is known of each machine, the room, and each player's
	machine (-1: none) */
	struct delta_peer_machine machines[DELTA_PEER_MAXIMUM_MACHINES];
	delta_u32 room_capabilities;
	/* the room's second capability word */
	delta_u32 room_capabilities_2;
	unsigned char room_players;
	signed char player_machines[DELTA_PEER_MAXIMUM_PLAYERS];

	/* moderation: the host's (NULL: none, and not offered), and the
	client's with its host */
	const struct delta_peer_moderation_host *moderation_host;
	int moderation_binding_length;
	char moderation_binding[DELTA_WIRE_MODERATION_BINDING_SIZE + 1];
	int moderation_roles_dirty;
	delta_u32 moderation_time;
	struct delta_peer_client_moderation client_moderation;

	/* chat: the host's (NULL: none, and no CHAT_SAY taken), its mode and
	flags (CHAT_CONFIG's), each machine's mute (until the game drops the
	machine: chat_muted[machine] set, and chat_mute_until its end, 0 for
	none) and the lines it has sent; the client's with its host */
	const struct delta_peer_chat_host *chat_host;
	unsigned char chat_mode;
	unsigned char chat_flags;
	/* (milliseconds a machine's chat pauses past the rate; 0: none) */
	delta_u32 chat_cooldown;
	/* each pause twice the last within a quiet stretch, and long lines
	counting for two (delta_chat_strikes.h; off unless set) */
	int chat_grows;
	int chat_dirty;
	unsigned char chat_muted[DELTA_PEER_MAXIMUM_MACHINES];
	delta_u32 chat_mute_until[DELTA_PEER_MAXIMUM_MACHINES];
	delta_u32 chat_lines_sent;
	struct delta_peer_client_chat client_chat;

	/* team changes: the host's (NULL: none, not offered); the client's last
	TEAM_REQUEST's sequence, and the results heard (how many, the last) */
	const struct delta_peer_team_host *team_host;
	delta_u32 team_sequence;
	delta_u32 team_results;
	struct delta_wire_team_result team_result;
	/* the lobby's READY: the host's (NULL: none, not offered) */
	const struct delta_peer_lobby_host *lobby_host;
	/* reports: the host's (NULL: none, not offered); the client's last
	REPORT's sequence, and the results heard (how many, the last) */
	const struct delta_peer_report_host *report_host;
	/* the scripts' rcon: the host's and the client's (NULL: none, and
	script_rcon not offered), each machine's SCRIPT_COMMAND budget (the
	host's), and the client's budgets for SCRIPT_LINE and its own commands */
	const struct delta_peer_script_host *script_host;
	const struct delta_peer_script_client *script_client;
	struct delta_rate script_rates[DELTA_PEER_MAXIMUM_MACHINES];
	struct delta_rate client_script_line_rate;
	struct delta_rate client_script_command_rate;
	delta_u32 report_sequence;
	delta_u32 report_results;
	struct delta_wire_report_result report_result;

	/* party teams: the client's party tag (zeros: none) and when it last
	went to the host (0: not since it changed) */
	unsigned char party_tag[DELTA_WIRE_PARTY_TAG_SIZE];
	delta_u32 party_tag_time;
	int party_tag_sent;

	/* matchmaking: the client's ticket (has_match_ticket 0: none) and when
	it last went to the host (0: not since it changed); the host's word that
	it is in matchmaking mode (it offers match_ticket then) */
	int has_match_ticket;
	unsigned char match_ticket[DELTA_WIRE_MATCH_TICKET_SIZE];
	delta_u32 match_ticket_time;
	/* (sends since WELCOME or the ticket changed) */
	int match_ticket_sent;
	int match_host;

	/* object sync: the client's (NULL: none, and what the host says of its
	objects is dropped) */
	const struct delta_peer_objects_client *objects_client;
	/* grenade counts: the client's (NULL: none, and GRENADE_COUNTS is
	dropped) */
	const struct delta_peer_grenades_client *grenades_client;
	/* the Shadowrun game type's (NULL: none, not offered) */
	const struct delta_peer_shadowrun *shadowrun;

	/* voice: the host's rules (voice_hosting: it relays, and offers voice),
	its game's players (voice_world), each machine's last frame's time
	plus DELTA_PEER_VOICE_TALKING_TIME while it talks, and its own player's
	channels heard and party's tag; where frames heard go (both: the
	client's, and a player's host's own); the client's: the host's config
	and when heard, the channels it hears and its party's tag, when it said
	them last, and VOICE_DOWN's budget */
	int voice_hosting;
	struct delta_wire_voice_config voice_rules;
	int voice_dirty;
	struct delta_peer_voice_world voice_world;
	delta_u32 voice_talking_until[DELTA_PEER_MAXIMUM_MACHINES];
	struct delta_rate voice_rates[DELTA_PEER_MAXIMUM_MACHINES];
	unsigned char voice_local_hears;
	unsigned char voice_local_party[DELTA_WIRE_VOICE_PARTY_TAG_SIZE];
	const struct delta_peer_voice_client *voice_client;
	int client_voice_has_config;
	struct delta_wire_voice_config client_voice_config;
	delta_u32 client_voice_config_time;
	unsigned char client_voice_hears;
	unsigned char client_voice_party[DELTA_WIRE_VOICE_PARTY_TAG_SIZE];
	int client_voice_said;
	delta_u32 client_voice_said_time;
	struct delta_rate client_voice_rate;
	/* frames relayed (host) and heard (client), for the log and the tests */
	unsigned long voice_relayed;
	unsigned long voice_heard;
	/* verified names: the cards (the host's: of its own players and its
	clients'; a client's: relayed and checked), a number raised with each
	change; the host's nonce for its game (made once a host starts) and
	when its own players were last proved; the client's challenge as heard,
	and each local player's proof as last sent (1 sent, and when; 2 a
	withdrawal sent) */
	struct delta_peer_card cards[DELTA_PEER_IDENTITY_CARDS];
	delta_u32 identity_generation;
	/* (every card checked again on the next frame: delta_peer_identity_recheck) */
	int identity_recheck;
	/* (the host's own players' nonce, made once it hosts, and the binding
	they were proved with: proved again when it changes) */
	int identity_nonce_made;
	unsigned char identity_nonce[DELTA_WIRE_IDENTITY_NONCE_SIZE];
	delta_u32 identity_own_time;
	int identity_own_binding_length;
	char identity_own_binding[DELTA_WIRE_IDENTITY_BINDING_SIZE + 1];
	int identity_challenged;
	struct delta_wire_id_challenge identity_challenge;
	unsigned char identity_sent[DELTA_WIRE_IDENTITY_LOCAL_PLAYERS];
	delta_u32 identity_sent_time[DELTA_WIRE_IDENTITY_LOCAL_PLAYERS];
	/* server badges: the host's (NULL: none, not offered); the client's
	check with its host */
	const struct delta_peer_badge_host *badge_host;
	struct delta_peer_client_badge client_badge;

	/* counted for the tests and the log */
	unsigned long dropped;
};

/* ---------- sessions (delta_peer.c) */

void delta_peer_initialize(struct delta_peer *peer, const struct delta_peer_env *env,
	const struct delta_peer_local *local);

/* each frame while hosting: the game's machines and each player's machine
(player_machines[player]: -1 for none). Sends what is due */
void delta_peer_host_frame(struct delta_peer *peer, delta_u32 now, const struct delta_peer_game_machine *machines,
	int count, const signed char *player_machines);
/* each frame while a client of another machine's game: joined (in its
pregame, game or postgame), the host's address and Delta port, whether its
advertisement says it speaks Delta (delta_peer_advertised_speaks_delta), this machine's index in the game
(DELTA_WIRE_NO_MACHINE: not yet) and each player's machine */
void delta_peer_client_frame(struct delta_peer *peer, delta_u32 now, int joined, delta_u32 host_ipv4,
	unsigned short host_port, int host_speaks_delta, unsigned char machine_index, const signed char *player_machines);
/* leaving: BYE to whoever has a session, and everything forgotten */
void delta_peer_stop(struct delta_peer *peer);
/* a datagram that came to the Delta socket */
void delta_peer_receive(struct delta_peer *peer, delta_u32 now, delta_u32 ipv4, unsigned short port,
	const unsigned char *data, int size);

/* the host's: the game's map, sent to each client that agreed to ce_maps
(NULL: none, nothing sent). Called each frame; a map the same as the last
changes nothing */
void delta_peer_set_map(struct delta_peer *peer, const struct delta_wire_map *map);
/* the client's: the host's map as MAP said it last, and the number raised
each time it changed (0 if none heard: a host without Delta, or that did not
agree to ce_maps) */
delta_u32 delta_peer_host_map(const struct delta_peer *peer, struct delta_wire_map *map);

/* the host's: the game's player traits, sent to each client that agreed to
bomb (NULL: none, nothing sent). Called each frame; traits the same as the
last change nothing */
void delta_peer_set_traits(struct delta_peer *peer, const struct delta_wire_traits *traits);
/* the client's: the host's traits as TRAITS said them last, and the number
raised each time they changed (0 if none heard) */
delta_u32 delta_peer_host_traits(const struct delta_peer *peer, struct delta_wire_traits *traits);
/* the host's: its rules for its players' extras, sent to each client that
agreed to host_rules (NULL: none, nothing sent). Called each frame; rules
the same as the last change nothing */
void delta_peer_set_host_rules(struct delta_peer *peer, const struct delta_wire_host_rules *rules);
/* the client's: the host's rules as HOST_RULES said them last, and the
number raised each time they changed (0 if none heard: a host without
Delta, or an older one, whose players play by the Xbox's rules) */
delta_u32 delta_peer_host_rules(const struct delta_peer *peer, struct delta_wire_host_rules *rules);
/* the host's: the OpenCE number its game is played at, sent to each client
that agreed to mcc_maps (0: none sent). Called each frame */
void delta_peer_set_host_number(struct delta_peer *peer, unsigned number);
/* the client's: the host's number as HOST_NUMBER said it last, and the
number raised each time it changed (0 if none heard) */
delta_u32 delta_peer_host_number(const struct delta_peer *peer, unsigned *number);
/* the host's: whether a machine of its game lacks a capability: it speaks
Delta and did not agree to it (at once), or it has said nothing for the
handshake's window (DELTA_PEER_HANDSHAKE_TIME) since the host first saw it
in the game (an OpenCE machine, one of another major, or one whose Delta
cannot reach the host). 0 for one that has it, one still in its window, the
host's own, or a machine not in the game; a capability this host does not
offer itself is lacked by every other machine */
int delta_peer_machine_lacks(const struct delta_peer *peer, delta_u32 now, int machine_index, int capability);
/* (the host's) the game modes a machine's HELLO said it plays (0 while this
machine is not the host, the machine has no session, or its build said none:
docs/modes.md) */
delta_u32 delta_peer_machine_modes(const struct delta_peer *peer, int machine_index);
/* the second capability word (docs/delta/peer.md, The second capability
word): the one a machine agreed with the host (a host's, by machine; a
client's with its host, any machine_index), the room's, and the title
features agreed the same way (0: none, or a build before them) */
delta_u32 delta_peer_agreed_2(const struct delta_peer *peer, int machine_index);
delta_u32 delta_peer_room_capabilities_2(const struct delta_peer *peer);
delta_u32 delta_peer_title_features_agreed(const struct delta_peer *peer, int machine_index);
/* (the host's) the players a machine's HELLO said it may play with (1 to 4;
0 while this machine is not the host, the machine has no session, or its
build said none) */
int delta_peer_machine_local_players(const struct delta_peer *peer, int machine_index);
/* ... and whether one is still in its window: in the game, not the host's,
no session yet and its window not over (a game that needs the capability
waits for it) */
int delta_peer_machine_pending(const struct delta_peer *peer, delta_u32 now, int machine_index);
/* ... and whether a machine of the game speaks Delta with the host: 1 a
session, 0 none after its window (an OpenCE machine, or one whose Delta
cannot reach the host), -1 not known (still in its window, the host's own,
a machine not in the game, or not the host) */
int delta_peer_machine_session(const struct delta_peer *peer, delta_u32 now, int machine_index);
/* ... and the OpenCE network version a machine of the game said in its
HELLO, the newest whose rules it plays (DELTA_LEGACY_NEWEST; earlier builds
said their HALO_PORT_NETWORK_VERSION, 32 or older): 0 for one without a session
(an OpenCE machine, or one whose HELLO has not come yet) */
int delta_peer_machine_legacy_version(const struct delta_peer *peer, int machine_index);
/* (the host's) the build text a machine's HELLO said, into text: 1, else 0
(no session) */
int delta_peer_machine_build(const struct delta_peer *peer, int machine_index, char *text, int size);
/* ... and the platform its HELLO's key names: 0 (unknown) for one without a
session */
int delta_peer_machine_platform(const struct delta_peer *peer, int machine_index);
int delta_peer_machine_memory_class(const struct delta_peer *peer, int machine_index);
/* the host's: which machines of its game are its own computer players (the
multiplayer bots, port/linux/game/mpbots.c: a machine with no connection,
one player each), bots[machine_index] not 0 for each (NULL: none). Each
client that agreed to platform is told in its roster (DELTA_ROSTER_BOT);
others hear nothing of them. Called each frame, before delta_peer_host_frame */
void delta_peer_set_bot_machines(struct delta_peer *peer, const unsigned char *bots);
/* whether a machine of the game is a computer player's: the host's as it
set them, a client's as its host's roster said (12 seconds after the roster
last named it, no longer) */
int delta_peer_machine_is_bot(const struct delta_peer *peer, delta_u32 now, int machine_index);
/* whether a machine of the game is a Legacy game's (no Delta: OpenCE's):
the host's from its handshakes (delta_peer_machine_session 0, not a bot), a
client's as its host's roster said (an entry without Delta and not a bot;
12 seconds after the roster last named it, no longer) */
int delta_peer_machine_is_legacy(const struct delta_peer *peer, delta_u32 now, int machine_index);

/* ---------- moderation (docs/delta/peer.md, Moderation)

The host's: a client that agreed to moderation is sent a challenge (a nonce
of its session, and the host's binding); it signs in by signing it with its
moderator key; its actions are signed the same way, each with a sequence
above the last. The host's moderation (set_moderation_host) decides what a
key may do. */

/* the host's moderation (NULL: none; moderation is then not offered to
clients that say HELLO from now) */
void delta_peer_set_moderation_host(struct delta_peer *peer, const struct delta_peer_moderation_host *host);
/* the host's binding: what its challenges carry (none: a LAN host) */
void delta_peer_set_moderation_binding(struct delta_peer *peer, const char *binding);
/* every verified player's card kept is checked again on the next frame
(the revocation list changed: a device on it is withdrawn, or dropped) */
void delta_peer_identity_recheck(struct delta_peer *peer);
/* (host) a machine's key proved this session: 1 and it in key */
int delta_peer_moderation_key(const struct delta_peer *peer, int machine_index, unsigned char *key);
/* (host) whether a machine's session agreed to moderation */
int delta_peer_moderation_capable(const struct delta_peer *peer, int machine_index);
/* (host) a notice to a machine's player (kind: _delta_moderation_notice_*):
1 if sent */
int delta_peer_moderation_notice(struct delta_peer *peer, int machine_index, int kind, const char *text);
/* (host) asks a machine's player to link the game to an account (the
server's panel's) on a server: 1 if sent; the answer comes to bind_answer */
int delta_peer_moderation_bind(struct delta_peer *peer, delta_u32 now, int machine_index, delta_u32 request,
	const char *account, const char *server);
/* (host) the roles changed: MOD_STATE said again to every machine signed in */
void delta_peer_moderation_roles_changed(struct delta_peer *peer);

/* (client) whether the host agreed to moderation, and has said its
challenge */
int delta_peer_client_moderation_ready(const struct delta_peer *peer);
/* (client) the player signs in: PROOF sent, 1; 0 if not ready, no key, or
the challenge's binding is not the host this machine joined (a relay) */
int delta_peer_client_moderation_sign_in(struct delta_peer *peer);
/* (client) an action signed and sent: its sequence, 0 if not */
delta_u32 delta_peer_client_moderation_action(struct delta_peer *peer, int action, int target_machine, int minutes,
	const char *reason);
/* (client) the player's answer to the waiting bind: 1 if sent */
int delta_peer_client_moderation_bind_answer(struct delta_peer *peer, int accepted);

/* ---------- chat (docs/delta/peer.md, Chat)

Player lines need chat agreed by both sides; the host's own lines (server
and system kinds) need server_messages. The host checks each CHAT_SAY's
session, sequence, rate, repeat and text, its mode and the machine's mute,
then asks its chat (set_chat_host) to route the line; lines go out with
delta_peer_chat_line. */

/* (host) its chat (NULL: none, no CHAT_SAY taken) */
void delta_peer_set_chat_host(struct delta_peer *peer, const struct delta_peer_chat_host *host);
/* (host) what it relays (enum delta_chat_mode) and CHAT_CONFIG's flags
(DELTA_CHAT_CONFIG_FILTERED); each client told on a change */
void delta_peer_set_chat_mode(struct delta_peer *peer, int mode, int flags);
/* (host) the seconds a machine's chat pauses once it says too much too fast
(past DELTA_PEER_CHAT_SAY_RATE and _BURST): its lines refused, CHAT_REFUSED
saying how long; 0: each line past the rate refused alone */
void delta_peer_set_chat_cooldown(struct delta_peer *peer, int seconds);
/* (the host) whether each pause past the cooldown is twice the last within
a quiet stretch, and a long line counts for two (delta_chat_strikes.h) */
void delta_peer_set_chat_grows(struct delta_peer *peer, int grows);
/* (host) a machine's lines not relayed: for minutes (0: until it leaves
the game), or relayed again (mute 0) */
void delta_peer_chat_mute(struct delta_peer *peer, delta_u32 now, int machine_index, int mute, int minutes);
/* (host) whether a machine is muted now */
int delta_peer_chat_muted(const struct delta_peer *peer, delta_u32 now, int machine_index);
/* (host) whether a machine's session takes a line of the kind (chat
agreed for a player's, server_messages for the host's own) */
int delta_peer_chat_capable(const struct delta_peer *peer, int machine_index, int kind);
/* (host) a line to a machine (its line number is the host's): 1 if sent */
int delta_peer_chat_line(struct delta_peer *peer, int machine_index, const struct delta_wire_chat_line *line);

/* (client) whether the host agreed to chat (player lines may be said) */
int delta_peer_client_chat_ready(const struct delta_peer *peer);
/* (client) a line its player says (UTF-8; checked as the host will):
its sequence, 0 if not sent */
delta_u32 delta_peer_client_chat_say(struct delta_peer *peer, int scope, const char *text, int length);
/* (client) the lines heard so far (a count that only grows), and line
number index of them: 1 if it is still kept */
delta_u32 delta_peer_client_chat_received(const struct delta_peer *peer);
int delta_peer_client_chat_get(const struct delta_peer *peer, delta_u32 index, struct delta_wire_chat_line *line);

/* ---------- team changes (docs/delta/peer.md, Team changes)

A client asks for its player to change teams (TEAM_REQUEST, both agreed to
team_change); the host checks the session, the rising sequence and its
budget, then asks its team host, and answers TEAM_RESULT. The change itself
reaches every machine through the game. */

/* (host) its team changes (NULL: none; team_change is then not offered to
clients that say HELLO from now) */
void delta_peer_set_team_host(struct delta_peer *peer, const struct delta_peer_team_host *host);
/* (client) whether the host agreed to team_change */
int delta_peer_client_team_ready(const struct delta_peer *peer);
/* (client) its player (the game's player list index) asks for a team (0,
1, DELTA_WIRE_TEAM_OTHER): the request's sequence, 0 if not sent */
delta_u32 delta_peer_client_team_request(struct delta_peer *peer, int player, int team);
/* (client) the results heard so far (a count that only grows), and the
last in result */
delta_u32 delta_peer_client_team_result(const struct delta_peer *peer, struct delta_wire_team_result *result);

/* ---------- the lobby's READY (docs/delta/peer.md, Lobby ready)

A client says one of its players is ready, or not any more (LOBBY_READY,
both agreed to lobby_ready); the host keeps who is ready and tells every
client that agreed (LOBBY_STATE) at once when it changes and every few
seconds. A machine without lobby_ready counts as ready: the host decides
that, not the wire. */

/* (host) its lobby (NULL: none; lobby_ready is then not offered to clients
that say HELLO from now) */
void delta_peer_set_lobby_host(struct delta_peer *peer, const struct delta_peer_lobby_host *host);
/* (host) the lobby's state, sent to each client that agreed to lobby_ready
(NULL: none, nothing sent). Called each frame; the state's generation is
raised here each time it differs from the last */
void delta_peer_set_lobby_state(struct delta_peer *peer, const struct delta_wire_lobby_state *state);
/* (client) whether the host agreed to lobby_ready */
int delta_peer_client_lobby_ready(const struct delta_peer *peer);
/* (client) its player (the game's player list index) is ready, or not any
more: the message's sequence, 0 if not sent */
delta_u32 delta_peer_client_lobby_say(struct delta_peer *peer, int player, int ready);
/* (client) the lobby's state as last heard, in state, and its generation
(0: none heard) */
delta_u32 delta_peer_client_lobby_state(const struct delta_peer *peer, struct delta_wire_lobby_state *state);

/* ---------- party teams (docs/delta/peer.md, Party teams)

A client in a party sends its host the party's tag (PARTY_TAG, both agreed
to party_teams), as it changes and every DELTA_PEER_PARTY_TAG_INTERVAL; the
host keeps each machine's last. What the host does with it is the game's
(port/linux/game/party_teams.c). */

/* (client) its party's tag (NULL or zeros: in no party) */
void delta_peer_client_set_party_tag(struct delta_peer *peer, const unsigned char *tag);
/* (host) a machine's party tag into tag: 1, or 0 for none (no session,
not agreed, in no party) */
int delta_peer_machine_party_tag(const struct delta_peer *peer, int machine_index, unsigned char *tag);

/* ---------- match tickets (docs/delta/peer.md, Match tickets)

A client the network matched into a host's game shows the host its ticket
(MATCH_TICKET, both agreed to match_ticket), at once and every
DELTA_PEER_MATCH_TICKET_INTERVAL; the host keeps each machine's last, and
offers match_ticket only while it is in matchmaking mode. Checking the
ticket is the game's (port/linux/host/server_matchmaking.c). */

/* (client) its ticket (NULL: none) */
void delta_peer_client_set_match_ticket(struct delta_peer *peer, const unsigned char *ticket);
/* (host) whether it is in matchmaking mode (it offers match_ticket) */
void delta_peer_set_match_host(struct delta_peer *peer, int on);
/* (host) a machine's ticket into ticket (DELTA_WIRE_MATCH_TICKET_SIZE) and
its serial (raised each time it changes): 1, or 0 for none */
int delta_peer_machine_match_ticket(const struct delta_peer *peer, int machine_index, unsigned char *ticket,
	unsigned int *serial);

/* ---------- the scripts' rcon (server/docs/lua.md, Scripts' rcon)

The host's server scripts send a machine's player a line (SCRIPT_LINE),
and a client's scripts send the host a command (SCRIPT_COMMAND), each only
where both agreed to script_rcon. Each side keeps to its budget; what is
past it is dropped (the game's side paces its lines to stay under it). */

/* (host) its scripts (NULL: none; script_rcon is then not offered to
clients that say HELLO from now) */
void delta_peer_set_script_host(struct delta_peer *peer, const struct delta_peer_script_host *host);
/* (host) whether a machine's session agreed to script_rcon */
int delta_peer_script_capable(const struct delta_peer *peer, int machine_index);
/* (host) a line to a machine: 1 if it went */
int delta_peer_send_script_line(struct delta_peer *peer, int machine_index, const struct delta_wire_script_line *line);
/* (client) where its host's lines go (NULL: none; script_rcon is then not
offered in the HELLOs from now) */
void delta_peer_set_script_client(struct delta_peer *peer, const struct delta_peer_script_client *client);
/* (client) whether the host agreed to script_rcon */
int delta_peer_client_script_ready(const struct delta_peer *peer);
/* (client) a command to the host: 1 if it went (0: not agreed, refused by
the writer, or past the budget) */
int delta_peer_client_script_command(struct delta_peer *peer, delta_u32 now,
	const struct delta_wire_script_command *command);

/* ---------- reports (docs/delta/peer.md, Reports)

A client's player reports another (REPORT, both agreed to reports); the
host checks the session, the rising sequence and its budget, then asks its
report host, and answers REPORT_RESULT. */

/* (host) its reports (NULL: none; reports is then not offered to clients
that say HELLO from now) */
void delta_peer_set_report_host(struct delta_peer *peer, const struct delta_peer_report_host *host);
/* (client) whether the host agreed to reports */
int delta_peer_client_report_ready(const struct delta_peer *peer);
/* (client) a report (its sequence is set here): the sequence, 0 if not sent */
delta_u32 delta_peer_client_report(struct delta_peer *peer, const struct delta_wire_report *report);
/* (client) the results heard so far (a count that only grows), and the
last in result */
delta_u32 delta_peer_client_report_result(const struct delta_peer *peer, struct delta_wire_report_result *result);

/* ---------- object sync (docs/delta/peer.md, Object sync)

The host's game says what the game's own messages leave out of its objects:
units' shield and health (UNIT_VITALS) and objects' scenario names
(OBJECT_NAMES), to every client that agreed to object_sync. */

/* (host) the clients that agreed to object_sync now */
int delta_peer_objects_clients(const struct delta_peer *peer);
/* (host) to each of them (machine_index -1), or to one: how many it went
to */
int delta_peer_send_unit_vitals(struct delta_peer *peer, int machine_index, const struct delta_wire_unit_vitals *vitals);
int delta_peer_send_object_names(struct delta_peer *peer, int machine_index, const struct delta_wire_object_names *names);
/* (client) whether the host agreed to object_sync */
int delta_peer_client_objects_ready(const struct delta_peer *peer);
/* (client) where what the host says goes (NULL: nowhere, dropped) */
void delta_peer_set_objects_client(struct delta_peer *peer, const struct delta_peer_objects_client *client);

/* ---------- grenade counts (docs/delta/peer.md, Grenade counts)

The host's game says its units' third and fourth grenade counts, which the
game's own messages leave out (an OpenSauce map's four grenade types), to
every client that agreed to grenade_counts. */

/* (host) the clients that agreed to grenade_counts now */
int delta_peer_grenades_clients(const struct delta_peer *peer);
/* (host) to each of them (machine_index -1), or to one: how many it went
to */
int delta_peer_send_grenade_counts(struct delta_peer *peer, int machine_index,
	const struct delta_wire_grenade_counts *counts);
/* (client) where what the host says goes (NULL: nowhere, dropped) */
void delta_peer_set_grenades_client(struct delta_peer *peer, const struct delta_peer_grenades_client *client);

/* ---------- the Shadowrun game type's (port/linux/game/shadowrun_network.c)

Its host's state to every client that agreed to shadowrun, and a client's
requests to its host. */

/* where they go (NULL: nowhere, and shadowrun not offered) */
void delta_peer_set_shadowrun(struct delta_peer *peer, const struct delta_peer_shadowrun *shadowrun);
/* (host) the clients that agreed to it now */
int delta_peer_shadowrun_clients(const struct delta_peer *peer);
/* (host) its state to each of them (machine_index -1), or to one: how many
it went to */
int delta_peer_send_shadowrun_state(struct delta_peer *peer, int machine_index, const unsigned char *bytes, int size);
/* (client) whether its host agreed to it; a request to it (1 sent) */
int delta_peer_client_shadowrun_ready(const struct delta_peer *peer);
int delta_peer_client_send_shadowrun_request(struct delta_peer *peer, const unsigned char *bytes, int size);

/* ---------- voice (docs/delta/peer.md, Voice)

A client says its player's frames on a channel (VOICE_UP); with no frame,
every DELTA_PEER_VOICE_HEARS_INTERVAL, it says the channels it hears and its
party's tag. The host checks the session, the voice budget, the frame's size
against its quality, its rules and the machine's mute (chat's) and the
talkers' cap, then sends the frame to each machine whose player may hear it
(delta_peer_voice_route), as it is: the host never decodes. A player's host
is a speaker and a listener like any other. */

/* (host) its rules: the channels it relays, its quality and its proximity
(rules NULL: no voice, and voice is not offered to clients that say HELLO
from now; flags and mute_seconds are each machine's own) */
void delta_peer_set_voice_rules(struct delta_peer *peer, const struct delta_wire_voice_config *rules);
/* (host) where its game's players are, each frame (copied) */
void delta_peer_set_voice_world(struct delta_peer *peer, const struct delta_peer_voice_world *world);
/* (host) its own player's frame (none for a dedicated server): routed as a
client's */
int delta_peer_host_voice_say(struct delta_peer *peer, delta_u32 now, int channel, unsigned short sequence,
	const unsigned char *packet, int length);
/* (host) the channels its own player hears and its party's tag (party
NULL: none) */
void delta_peer_set_voice_local(struct delta_peer *peer, int hears, const unsigned char *party);
/* (host) whether a machine talks now (its frames relayed within
DELTA_PEER_VOICE_TALKING_TIME) */
int delta_peer_voice_talking(const struct delta_peer *peer, delta_u32 now, int machine_index);
/* (both) where frames heard go (NULL: nowhere) */
void delta_peer_set_voice_client(struct delta_peer *peer, const struct delta_peer_voice_client *client);
/* (client) the host's voice rules as VOICE_CONFIG said them (0: none heard
within DELTA_PEER_VOICE_CONFIG_EXPIRY, or the host did not agree to voice) */
int delta_peer_client_voice_config(const struct delta_peer *peer, delta_u32 now, struct delta_wire_voice_config *config);
/* (client) the channels its player hears (DELTA_VOICE_*; 0: none, the host
sends it no voice) and its party's tag (NULL: none); said to the host at once
if they changed */
void delta_peer_client_set_voice_hears(struct delta_peer *peer, int hears, const unsigned char *party);
/* (client) a frame its player says on a channel: 1 if sent */
int delta_peer_client_voice_say(struct delta_peer *peer, delta_u32 now, int channel, unsigned short sequence,
	const unsigned char *packet, int length);
/* who hears a frame of the speaker's machine on a channel (enum
delta_voice_channel), as the host's rules and its game decide: enum
delta_voice_route (none: not this listener). The listener's channels heard,
the mute and the parties' tags are the caller's to check (a party's frame
is global for any listener of the same party) */
int delta_peer_voice_route(const struct delta_wire_voice_config *rules, const struct delta_peer_voice_world *world,
	int speaker_machine, int listener_machine, int channel);
/* the game's own rules' route (_delta_voice_channel_game, in a game; range
in world units), Halo 2's: the living heard by their side (their team; all
in co-op or without teams), the dead of it too, globally; a living speaker
also by anyone placed within range, from where they stand; the dead heard
only by the dead of their side. Outside a game, everyone */
int delta_peer_voice_game_route(const struct delta_peer_voice_world *world, int speaker_machine, int listener_machine,
	float range);

/* ---------- verified names (docs/delta/peer.md, Verified names)

With identity agreed, the host challenges each client's session with a
nonce of its own and its binding (ID_CHALLENGE); each local player whose
copy holds a device certificate proves it (ID_PROOF: the certificate, its
issuer's, the time, whether the binding is the host the client connected
to, and the device key's signature). The host checks it (env
identity_check) and relays the card, with that session's nonce, to every
client that agreed (ID_CARD), which checks it again itself, so a host
cannot make up a verified player. A device or account verified on one
machine is refused on another. Only a verified player shows by their
profile; everyone else, an older build's PROFILE claim too, by their game
name. Only a bound proof gives roles or bans (the host's moderation hears
of no other). */

/* a verified player (machine and local player, 0 to 3): 1 and who in
identity (may be NULL), else 0 */
int delta_peer_identity(const struct delta_peer *peer, int machine_index, int local_player,
	struct delta_peer_identity *identity);
/* ---------- server badges (docs/server-badges.md)

A client whose host agreed to server_badge asks it once (BADGE_ASK, a fresh
nonce, said again a few times while unanswered); the host answers with its
certificate and its signature of the nonce (BADGE). What the answer proves
is server_badge.c's to check: here it is only kept, for this session's
nonce alone. */

/* (host) its badge (NULL: none; server_badge is then not offered to
clients that say HELLO from now) */
void delta_peer_set_badge_host(struct delta_peer *peer, const struct delta_peer_badge_host *host);
/* (client) the check's state (enum delta_peer_badge_state), the answer in
badge once answered, and when the handshake began (the session's time) */
int delta_peer_client_badge(const struct delta_peer *peer, struct delta_wire_badge *badge, delta_u32 *handshake_start);

/* what is known of a machine (0 if nothing) */
int delta_peer_machine(const struct delta_peer *peer, int machine_index, struct delta_peer_machine *machine);
/* the room's limit (enum delta_peer_limit); DELTA_PEER_NO_LIMIT if none */
int delta_peer_room_limit(const struct delta_peer *peer, int limit);
/* whether the host's game may be network co-op: no machine of it (its
own, or a Delta machine's platform) is of a platform the policy keeps out
of co-op (delta_platform_policy_coop); 1 when not hosting, or for a host
that ignores the platform caveats (network.host_platform_limits = false) */
int delta_peer_room_coop(const struct delta_peer *peer);
/* the most players a game with this platform key's machine may have
without harm to it: the platform policy's join limit for its platform, or
the key's own if lower; no limit if its player opted in
(DELTA_PLATFORM_KEY_OPTED_IN: network.platform_limits = "off") */
int delta_peer_key_join_limit(const struct delta_peer *peer, const struct delta_platform_key *key);

/* ---------- the game's (delta_peer_game.c): one session over the game's
sockets. The hooks are called from the shared source (network_*.c) under
HALO_GAME_BROWSER; everything else reads them. */

/* network.protocol: "auto" (the default), "delta" or "opence" */
enum delta_peer_protocol
{
	_delta_peer_protocol_auto = 0,
	/* (for now as auto: only marks the intent; Delta-only rooms and their
	listing come later) */
	_delta_peer_protocol_delta,
	/* Delta Peer off: no socket, no flag, no handshake */
	_delta_peer_protocol_opence
};
int delta_peer_protocol(void);

/* whether this machine hosts with Delta Peer now: its socket open and
network.protocol not "opence" */
int delta_peer_hosting_delta(void);
/* the host's advertisement flags to add: 0x04 on a dedicated server that
announces HALO_PORT_ADVERTISED_DEDICATED_VERSION or later, or hosts with
Delta (OpenCE's dedicated flag, and the old layout's Delta flag, which
released clients read), else 0 */
unsigned char delta_peer_advertised_flags(void);
/* the advertisement's reserved bytes (size of them) past the port's version
and flags: the kind (0: this build plays none of OpenCE's game types), and
while hosting with Delta the Delta tag at their tail (delta_compat.h), and,
with the flag 0x04 already in the flags and a game engine (engine, its stock
index) other than DELTA_ADVERTISED_KIND_ENGINE, the old layout's major and
slot for released clients (docs/delta/peer.md, "The transition") */
void delta_peer_advertised_wire(unsigned char *reserved, int size, int engine, int kind);
/* whether this host's advertisement has had the old layout: then a released
client from before the tag may say HELLO with an older network version
(DELTA_TAG_OLDEST_LEGACY, delta.h) */
int delta_peer_advertised_old_layout(void);
/* whether a host's advertisement (its reserved bytes) says it speaks Delta
Peer, so that this client says HELLO (delta_compat_speaks_delta); 0 on the
legacy protocol */
int delta_peer_advertised_speaks_delta(const unsigned char *reserved, int size);
/* whether a host's advertisement (its reserved bytes) is of a wire this
machine plays with, by its Delta tag, else the old layout: 1 when both speak
Delta, of one major, and the host's wire is in this machine's compatible
range or this machine's in the host's (the OpenCE numbers then don't
matter), 0 when it is not (the host's wire into theirs, of theirs_size), -1
when either side doesn't say (this machine on the legacy protocol, a host
without Delta, of another major, or built before the wire was advertised):
the OpenCE numbers decide */
int delta_peer_advertised_wire_matches(const unsigned char *reserved, int size, char *theirs, int theirs_size);
/* the number of the wire a host's advertisement says it plays (32 for
chupa-32a); 0 when it says none, or this machine does not read it */
int delta_peer_advertised_host_wire(const unsigned char *reserved, int size);
/* the hosted game's player limit: DELTA_PEER_NO_LIMIT unless a Delta
machine (or this host's own key) takes fewer */
int delta_peer_host_player_limit(void);
/* whether this host offers network co-op now: not while a machine of a
platform without it (the original Xbox) is in its game (1 when not hosting
with Delta) */
int delta_peer_host_coop(void);

/* the hooks: the host's game each frame (machines and players as above);
the client each frame (not while this machine hosts: its own client is the
host's machine); the host's game or the client gone (host: which) */
void delta_peer_game_host_frame(const struct delta_peer_game_machine *machines, int count,
	const signed char *player_machines);
void delta_peer_game_client_frame(int joined, delta_u32 host_ipv4, int host_speaks_delta, int machine_index,
	const signed char *player_machines);
void delta_peer_game_stop(int host);

/* the platform policy's row for a platform (delta.h's defaults, in key on
the way in). The signed legacy table's "platform_policy" section is to tune
it here; for now the defaults stand */
void delta_peer_platform_policy(int platform, struct delta_platform_key *key);

/* this machine's platform key */
void delta_peer_local_key(struct delta_platform_key *key);
/* a player's platform (enum delta_platform; unknown if its machine did not
say, or did not agree to platform): for the scoreboard's icons */
int delta_peer_player_platform(int player_index);
/* whether this game is played over Delta Peer: hosted with it, or joined
with the host's welcome (a machine knows its own platform either way, so
the scoreboard asks this before it shows any) */
int delta_peer_game_on_delta(void);
/* the name a local player plays under while its Halo profile is linked to
a Delta profile (choice and account: profile_names.c's, 2 that account, 1
the copy's own): the handle, in the capitals the profile picked; 0 when it
is not linked (a guest, no certificate, or not shared) */
int delta_peer_game_linked_name(int choice, const unsigned char *account, char *name, int size);
/* nameplates (docs/delta/link.md, "Nameplates"): a local player's grant for
a title (Delta's title number) and its issuer's certificate, as its Halo
profile proves as (1; 0 none); and a grant checked for a player of the game
(own: one of this machine's, local_player its local player; else the
machine's player as its bound proof says): the plate (0 to 7), or -1 when
it is no grant of that player's, on Delta, by the home network's keys */
int delta_peer_game_local_nameplate(int local_player, int title, unsigned char *grant, unsigned char *issuer);
int delta_peer_game_nameplate_check(int machine_index, int local_player, int own, int title, const unsigned char *grant,
	const unsigned char *issuer_data);
/* a local player's own plate in a title (0 to 7) from its grant, checked
against the home network's root keys with no game (the menus': Halo 2's
access level for its playlists); -1 with no grant that checks */
int delta_peer_game_local_plate(int local_player, int title);
/* armor unlocks (port/linux/src/armor_unlock_rules.h): whether a player
proves staff, an account mark on a certificate of the home network checked
against its root keys (own: this machine's local_player, from its own
certificate, offline too; else the machine's player by its checked card,
bound to the host in an internet game, unbound counting on system link).
1 staff, 0 not */
int delta_peer_game_player_staff(int machine_index, int local_player, int own);
/* account grants (CGRT, docs/delta/link.md): a local player's grant for a
title (3 Halo 3; 0 the account's own roles) that came with this copy's
certificate, for the account its Halo profile proves as, checked against
the home network's root keys (offline too): 1 with its unlock and role bits,
0 none */
int delta_peer_game_local_grant(int local_player, int title, unsigned long *unlocks, unsigned long *roles);
/* ... the same grant's record and its issuer's certificate as they came
(IDENTITY_GRANT_SIZE and IDENTITY_ISSUER_SIZE bytes), for a joiner to tell
its host: 1, or 0 none */
int delta_peer_game_local_grant_record(int local_player, int title, unsigned char *grant_data, unsigned char *issuer_data);
/* ... and the host's check of a grant a machine's player told it (Halo 3's
joiners: h2_nameplate.c's kind 58, direction 2): the issuer by the home
network's root keys, the grant by the issuer, in date, for the title and
for the account the player's checked card proves (bound in an internet
game, as the account marks are): 1 with its unlock bits, 0 none */
int delta_peer_game_player_grant(int machine_index, int local_player, int title, const unsigned char *grant_data,
	const unsigned char *issuer_data, unsigned long *unlocks);
/* Bomb game types (docs/bomb.md): the host's game's player traits, sent to
the clients that agreed to bomb (NULL: none: the game is no Bomb game
type); the client's: the host's traits, and the number raised each time
they changed (0: none heard, or not a client); whether a machine of the
hosted game lacks a capability (delta_peer_machine_lacks: every other
machine does while this host has no Delta), and whether it is still in its
handshake's window */
void delta_peer_game_set_traits(const struct delta_wire_traits *traits);
delta_u32 delta_peer_game_host_traits(struct delta_wire_traits *traits);
/* the host's rules (port/linux/game/host_rules.c): the host's, sent to the
clients that agreed to host_rules; the client's, its host's as last heard
(0: none, or not a client) */
void delta_peer_game_set_host_rules(const struct delta_wire_host_rules *rules);
/* (the client's) the number the host's game is played at, as its HOST_NUMBER
said last; 0 for none (no Delta host, or one without mcc_maps) */
unsigned delta_peer_game_host_number(void);
/* (the client's) whether its host speaks Delta and agreed to mcc_maps */
int delta_peer_game_host_agreed_mcc_maps(void);
delta_u32 delta_peer_game_host_rules(struct delta_wire_host_rules *rules);
int delta_peer_game_machine_lacks(int machine_index, int capability);
/* ... and the game modes its HELLO said it plays (delta_peer_machine_modes;
0 while this host has no Delta, or the machine no session) */
unsigned delta_peer_game_machine_modes(int machine_index);
/* ... and the players its HELLO said it may play with (1 to 4; 0 not
said, or no Delta: delta_peer_machine_local_players) */
int delta_peer_game_machine_local_players(int machine_index);
/* whether a machine of the game is a computer player's (the multiplayer
bots): this machine's own, or, on a client, as its host's roster says (only
to a client that agreed to platform: DELTA_ROSTER_BOT). 0 for any other, and
in a game of a host that says nothing of them (an older build, OpenCE's) */
int delta_peer_game_machine_is_bot(int machine_index);
/* ... and whether it is a Legacy game's (delta_peer_machine_is_legacy): 0
while this game isn't on Delta, so a Legacy host's game marks nobody */
int delta_peer_game_machine_is_legacy(int machine_index);
/* whether a player's machine agreed to a capability with the host, as this
machine knows it (its own, the host's, the roster's); none for a player
without one */
int delta_peer_game_player_has(int player_index, int capability);
int delta_peer_game_machine_pending(int machine_index);
/* ... and whether it speaks Delta with this host (delta_peer_machine_session;
-1 while this host has no Delta) */
int delta_peer_game_machine_session(int machine_index);
/* (a client) whether the host's map, as its MAP names it, is map_name and this
machine's file of it is the host's (size and hash): 1 yes, 2 no (another
file, or none here), 0 not known yet (HELLO not answered, no MAP of that map
yet, the file still being hashed), -1 no Delta with this host (a legacy
host, or none) */
int delta_peer_game_host_map_state(const char *map_name);
/* ... and the network version its HELLO said (delta_peer_machine_legacy_version;
0 while this host has no Delta, or the machine no session) */
int delta_peer_game_machine_legacy_version(int machine_index);
/* ... and the build text its HELLO said (delta_peer_machine_build; 0 as for
the version) */
int delta_peer_game_machine_build(int machine_index, char *text, int size);
/* ... and whether its HELLO is under its platform's floor in the legacy
table in use (delta_platform_floor_refuses: delta.h): 0 while this host has
no Delta, or the machine no session */
int delta_peer_game_machine_under_floor(int machine_index);
/* ... and the platform its HELLO's key names (0 as for the version) */
int delta_peer_game_machine_platform(int machine_index);
/* ... and the memory class its HELLO's key names (log2 of megabytes: 6 a
64 MB Xbox; 0 as for the version, or unknown) */
int delta_peer_game_machine_memory_class(int machine_index);
/* whether this machine is under its own platform's floor in the legacy
table in use, by the network version its HELLO says: a host of ours drops
it, so it joins no Delta host (and the floor, through *oldest, if asked) */
int delta_peer_game_under_floor(int *oldest);

/* team changes (port/linux/game/team_change.c): the host's team host (NULL:
none); the client's request for its player (the game's player list index)
and the results heard (a count that grows, and the last) */
void delta_peer_game_set_team_host(const struct delta_peer_team_host *host);
/* party teams: this machine's party tag, the Guide's (NULL: in no party),
and, on the host, a machine's (delta_peer_machine_party_tag) */
void delta_peer_game_set_party_tag(const unsigned char *tag);
int delta_peer_game_machine_party_tag(int machine_index, unsigned char *tag);
/* match tickets: this machine's ticket for the game it joins (the
matchmaking client's; NULL: none), and, on the host, matchmaking mode on or
off and a machine's ticket (delta_peer_machine_match_ticket) */
void delta_peer_game_set_match_ticket(const unsigned char *ticket);
void delta_peer_game_set_match_host(int on);
int delta_peer_game_machine_match_ticket(int machine_index, unsigned char *ticket, unsigned int *serial);
/* (host) the account a machine's first local player is verified as, with a
proof bound to this host and of this network (DELTA_WIRE_PLAYER_ID_SIZE
bytes into account): 1, else 0 (none yet, or not such a proof). A
matchmaking server admits a profile's ticket only from that account */
int delta_peer_game_machine_verified_account(int machine_index, unsigned char *account);
int delta_peer_game_team_ready(void);
unsigned int delta_peer_game_team_request(int player, int team);
unsigned int delta_peer_game_team_result(struct delta_wire_team_result *result);

/* server badges (docs/server-badges.md): the joined host's badge as it
proved it on joining. 1 and its fields in badge; 0 not known yet; -1 none
(not offered, not answered, or a proof that failed) */
struct server_badge;
int delta_peer_game_server_badge(struct server_badge *badge);

/* reports (port/linux/game/report_player.c, port/linux/host/server_reports.c):
the host's report host (NULL: none); the client's report of a machine's
player (the absolute index of their player datum), with clip when the
reporter would attach one, and the results heard (a clip goes with the
token the host sent back) */
void delta_peer_game_set_report_host(const struct delta_peer_report_host *host);
int delta_peer_game_report_ready(void);
/* the scripts' rcon (port/linux/game/script_rcon.c): the host's scripts
(NULL: none), the machines that agreed to it and a line to one; the
client's scripts, whether its host agreed, and a command to it */
void delta_peer_game_set_script_host(const struct delta_peer_script_host *host);
int delta_peer_game_script_capable(int machine_index);
int delta_peer_game_send_script_line(int machine_index, const struct delta_wire_script_line *line);
void delta_peer_game_set_script_client(const struct delta_peer_script_client *client);
int delta_peer_game_script_ready(void);
int delta_peer_game_script_command(const struct delta_wire_script_command *command);
/* the lobby's READY (port/linux/game/lobby_screen.c): the host's lobby
(NULL: none, lobby_ready not offered) and its state for the clients; the
client's word for its player, and the host's state as last heard (its
generation, 0 for none) */
void delta_peer_game_set_lobby_host(const struct delta_peer_lobby_host *host);
void delta_peer_game_set_lobby_state(const struct delta_wire_lobby_state *state);
int delta_peer_game_lobby_ready(void);
unsigned int delta_peer_game_lobby_say(int player, int ready);
unsigned int delta_peer_game_lobby_state(struct delta_wire_lobby_state *state);
unsigned int delta_peer_game_report(int machine_index, int player, int reason, int clip);
unsigned int delta_peer_game_report_result(struct delta_wire_report_result *result);

/* object sync (port/linux/game/network_objects.c): the host's, the clients
that agreed to it and what goes to them; the client's, where what its host
says goes */
int delta_peer_game_objects_clients(void);
int delta_peer_game_send_unit_vitals(int machine_index, const struct delta_wire_unit_vitals *vitals);
/* (client) whether the host agreed to object_sync */
int delta_peer_game_objects_ready(void);
int delta_peer_game_send_object_names(int machine_index, const struct delta_wire_object_names *names);
void delta_peer_game_set_objects_client(const struct delta_peer_objects_client *client);

/* grenade counts (port/linux/game/mcc_network.c): the host's, the clients
that agreed to it and what goes to them; the client's, where what its host
says goes */
int delta_peer_game_grenades_clients(void);
int delta_peer_game_send_grenade_counts(int machine_index, const struct delta_wire_grenade_counts *counts);
void delta_peer_game_set_grenades_client(const struct delta_peer_grenades_client *client);

/* the Shadowrun game type's (port/linux/game/shadowrun_network.c): where its
messages go, the host's clients that agreed to it and its state to them,
the client's word that its host did and its requests */
void delta_peer_game_set_shadowrun(const struct delta_peer_shadowrun *shadowrun);
int delta_peer_game_shadowrun_clients(void);
int delta_peer_game_send_shadowrun_state(int machine_index, const unsigned char *bytes, int size);
int delta_peer_game_shadowrun_ready(void);
int delta_peer_game_send_shadowrun_request(const unsigned char *bytes, int size);

/* voice (port/linux/game/voice_game.c): the host's rules (NULL: none),
its game's players each frame, its own player's frames and what it hears;
the client's frames, what it hears and its host's rules; where frames heard
go; whether a machine talks (the host's view: its frames relayed now) */
void delta_peer_game_set_voice_rules(const struct delta_wire_voice_config *rules);
void delta_peer_game_set_voice_world(const struct delta_peer_voice_world *world);
void delta_peer_game_set_voice_client(const struct delta_peer_voice_client *client);
void delta_peer_game_set_voice_hears(int hears, const unsigned char *party);
int delta_peer_game_voice_say(int channel, unsigned short sequence, const unsigned char *packet, int length);
/* (client) the host's voice rules (0: none: the host has no Delta voice);
(host) its own, 1 */
int delta_peer_game_voice_config(struct delta_wire_voice_config *config);

/* ---------- what Delta List says of a hosted game (browser.c's
announcement; docs/delta/list.md, Delta List) */

/* a game's machines by platform: the registry's numbers, then those
without Delta (OpenCE's) */
#define DELTA_PEER_MACHINE_LEGACY NUMBER_OF_DELTA_PLATFORMS
#define DELTA_PEER_MACHINE_KINDS (NUMBER_OF_DELTA_PLATFORMS + 1)

struct delta_peer_host_summary
{
	/* hosting with Delta now (its socket open: the advertisement's Delta
	tag); 0 for a game hosted on the legacy protocol
	alone (network.protocol = "opence", or its port taken) */
	int delta;
	/* this machine's platform key and the capabilities it offers */
	struct delta_platform_key key;
	delta_u32 capabilities;
	/* the game's machines by platform, as Delta Peer knows them: a Delta
	machine that does not share its platform is unknown; a dedicated
	server leaves itself out (it has no players). Counts only, and only
	while delta */
	unsigned char machines[DELTA_PEER_MACHINE_KINDS];
};

/* the hosted game's summary (on the game's thread, as the hooks); 0 if
this machine is not hosting */
int delta_peer_game_host_summary(struct delta_peer_host_summary *summary);
/* (the host: cheats.c's object quota) whether an original Xbox (Warthog)
machine is in the game, whose object array is the PC's eighth: 0 when not
hosting with Delta, or none */
int delta_peer_game_hosting_xbox(void);
/* a platform's registry name ("pc_linux"; "unknown" for a number this
build does not know), and a name's number (-1 for none) */
const char *delta_peer_platform_name(int platform);
int delta_peer_platform_number(const char *name);


#endif
