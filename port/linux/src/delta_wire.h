/*
DELTA_WIRE.H

Delta Peer's wire format (docs/delta/peer.md, "Wire format"): its datagrams'
header and messages, encoded and decoded. Every decoder takes the bytes as
hostile input: sizes are checked before anything is read, counts capped,
text kept to printable ASCII, and nothing is allocated. Trailing bytes after
the fields a message has are ignored, so a later version may append fields
without raising the major.

Plain C89 with no platform dependency (no stdint.h, no snprintf), so the
fuzz harness (port/linux/tests/delta_fuzz.c), the dedicated server and
Warthog's old toolchain build it as it is. Numbers are little-endian.
*/

#ifndef HALO_DELTA_WIRE_H
#define HALO_DELTA_WIRE_H

#include "delta.h"

/* (32 bits on every target the game has: ILP32, LP64 and LLP64) */
typedef unsigned int delta_u32;

enum
{
	/* "DP" */
	DELTA_WIRE_MAGIC_0 = 0x44,
	DELTA_WIRE_MAGIC_1 = 0x50,
	/* magic (2), major, type, payload length (2), reserved (2), session (4):
	this layout is the same in every major, so a machine of another major
	can always be answered with LEGACY */
	DELTA_WIRE_HEADER_SIZE = 12,
	/* a whole datagram, header included: under the game's own (1264) and
	the invite tunnel's (1400) */
	DELTA_WIRE_MAXIMUM_DATAGRAM = 1200,
	DELTA_WIRE_MAXIMUM_PAYLOAD = DELTA_WIRE_MAXIMUM_DATAGRAM - DELTA_WIRE_HEADER_SIZE,

	/* a build's version string, as sent (printable ASCII) */
	DELTA_WIRE_BUILD_SIZE = 31,
	/* a profile's player ID (raw bytes; 32 hex digits as the site shows it) */
	DELTA_WIRE_PLAYER_ID_SIZE = 16,

	DELTA_WIRE_HELLO_SIZE = 20,
	DELTA_WIRE_WELCOME_SIZE = 24,
	DELTA_WIRE_ROSTER_SIZE = 12,
	DELTA_WIRE_PROFILE_SIZE = 20,
	DELTA_WIRE_ROSTER_ENTRY_SIZE = 36,
	/* (32) */
	DELTA_WIRE_MAXIMUM_ROSTER_ENTRIES =
		(DELTA_WIRE_MAXIMUM_PAYLOAD - DELTA_WIRE_ROSTER_SIZE) / DELTA_WIRE_ROSTER_ENTRY_SIZE,

	/* TABLE: its fields, then a piece of the signed legacy table of at most
	this many bytes; every piece but the last is that long, at an offset
	a multiple of it */
	DELTA_WIRE_TABLE_SIZE = 16,
	DELTA_WIRE_TABLE_CHUNK = 1024,
	/* (65: a whole signed table, DELTA_LEGACY_SIGNED_SIZE) */
	DELTA_WIRE_TABLE_CHUNKS = (DELTA_LEGACY_SIGNED_SIZE + DELTA_WIRE_TABLE_CHUNK - 1) / DELTA_WIRE_TABLE_CHUNK,
	DELTA_WIRE_TABLE_HAVE_SIZE = 4,

	/* MAP: its fixed fields, then the map file's name (at most this long:
	letters, digits, '_', '-', '.' and ' ') */
	DELTA_WIRE_MAP_SIZE = 44,
	DELTA_WIRE_MAP_NAME_SIZE = 63,
	/* the map file's hash: BLAKE2b-256 of every byte of it */
	DELTA_WIRE_MAP_HASH_SIZE = 32,

	/* TRAITS: its fields (the game's kind, reserved), then everyone's and the
	bomb carrier's player traits */
	DELTA_WIRE_TRAITS_SIZE = 28,
	DELTA_WIRE_PLAYER_TRAITS_SIZE = 12,
	/* ... and after them, from bomb_movement's builds on (earlier builds
	read the first 28 bytes alone): a version (1), 3 reserved, then
	everyone's and the carrier's movement traits */
	DELTA_WIRE_TRAITS_MOVEMENT_SIZE = 48,
	DELTA_WIRE_TRAITS_MOVEMENT_VERSION = 1,
	DELTA_WIRE_PLAYER_MOVEMENT_SIZE = 8,
	/* a trait's range, in percent (the game's own: game_engine.h's
	player_traits); a value past one is refused, never mended */
	DELTA_WIRE_TRAIT_HEALTH_MINIMUM = 10,
	DELTA_WIRE_TRAIT_HEALTH_MAXIMUM = 400,
	DELTA_WIRE_TRAIT_DAMAGE_MINIMUM = 25,
	DELTA_WIRE_TRAIT_DAMAGE_MAXIMUM = 400,
	DELTA_WIRE_TRAIT_RESISTANCE_MINIMUM = 25,
	DELTA_WIRE_TRAIT_RESISTANCE_MAXIMUM = 400,
	DELTA_WIRE_TRAIT_SPEED_MINIMUM = 50,
	DELTA_WIRE_TRAIT_SPEED_MAXIMUM = 200,
	/* (0: unchanged, as a host before them sends it) */
	DELTA_WIRE_TRAIT_JUMP_MINIMUM = 50,
	DELTA_WIRE_TRAIT_JUMP_MAXIMUM = 200,
	DELTA_WIRE_TRAIT_GRAVITY_MINIMUM = 25,
	DELTA_WIRE_TRAIT_GRAVITY_MAXIMUM = 200,
	DELTA_WIRE_TRAIT_MELEE_MINIMUM = 50,
	DELTA_WIRE_TRAIT_MELEE_MAXIMUM = 200,

	/* a machine index none has (a dedicated server's own machine, or a
	client not yet given one) */
	DELTA_WIRE_NO_MACHINE = 0xFF,

	/* moderation (docs/delta/peer.md, Moderation): Ed25519's keys, signatures,
	and the challenge's nonce */
	DELTA_WIRE_MODERATION_KEY_SIZE = 32,
	DELTA_WIRE_MODERATION_SIGNATURE_SIZE = 64,
	DELTA_WIRE_MODERATION_NONCE_SIZE = 32,
	/* a challenge's binding: the host's internet identity as its invite
	starts (its key's hash, 32 hex digits), or none on a LAN */
	DELTA_WIRE_MODERATION_BINDING_SIZE = 64,
	/* an action's reason, a result's and a notice's text, a bind's account
	and server names (printable ASCII; their bytes, without an end) */
	DELTA_WIRE_MODERATION_REASON_SIZE = 63,
	DELTA_WIRE_MODERATION_TEXT_SIZE = 127,
	DELTA_WIRE_MODERATION_NAME_SIZE = 31,
	/* the messages' fixed parts (the text follows) */
	DELTA_WIRE_MOD_CHALLENGE_SIZE = 36,
	DELTA_WIRE_MOD_PROOF_SIZE = 96,
	DELTA_WIRE_MOD_STATE_SIZE = 12,
	DELTA_WIRE_MOD_ACTION_SIZE = 76,
	DELTA_WIRE_MOD_RESULT_SIZE = 8,
	DELTA_WIRE_MOD_NOTICE_SIZE = 4,
	DELTA_WIRE_MOD_BIND_SIZE = 8,
	DELTA_WIRE_MOD_BIND_ANSWER_SIZE = 104,
	/* MOD_STATE's actions byte (a host before them sends 0) */
	DELTA_WIRE_MOD_STATE_LOCK = 0x01,
	DELTA_WIRE_MOD_STATE_LOCKED = 0x02,
	DELTA_WIRE_MOD_STATE_KNOWN = 0x03,
	/* a signed message's bytes, at most (moderation_*_message) */
	DELTA_WIRE_MODERATION_MESSAGE_SIZE = 256,

	/* chat (docs/delta/peer.md, Chat): a player's line, at most this many bytes
	of UTF-8 and characters; the host's own (server and system lines) at
	most this many bytes; a speaker's name as the host gives it */
	DELTA_WIRE_CHAT_SAY_TEXT_SIZE = 120,
	DELTA_WIRE_CHAT_SAY_CHARACTERS = 80,
	DELTA_WIRE_CHAT_TEXT_SIZE = 200,
	DELTA_WIRE_CHAT_NAME_SIZE = 47,
	/* the messages' fixed parts (the text follows) */
	DELTA_WIRE_CHAT_CONFIG_SIZE = 8,
	DELTA_WIRE_CHAT_SAY_SIZE = 8,
	DELTA_WIRE_CHAT_LINE_SIZE = 12,
	DELTA_WIRE_CHAT_REFUSED_SIZE = 8,

	/* party teams (docs/delta/peer.md, Party teams): the party's tag */
	DELTA_WIRE_PARTY_TAG_SIZE = 8,
	/* reports (docs/delta/peer.md, Reports): REPORT's and REPORT_RESULT's sizes
	(REPORT_RESULT's first 8 bytes alone from a host before the clip
	token), and the clip token the host makes */
	DELTA_WIRE_REPORT_SIZE = 24,
	DELTA_WIRE_REPORT_RESULT_SIZE = 24,
	DELTA_WIRE_REPORT_RESULT_SHORT_SIZE = 8,
	DELTA_WIRE_REPORT_CLIP_TOKEN_SIZE = 16,
	/* REPORT's flags: a clip will follow to the site */
	DELTA_WIRE_REPORT_CLIP = 0x01,
	/* REPORT_RESULT's flags: send the clip (the host is linked to the site) */
	DELTA_WIRE_REPORT_SEND_CLIP = 0x01,

	/* team changes (docs/delta/peer.md, Team changes) */
	DELTA_WIRE_TEAM_REQUEST_SIZE = 8,
	DELTA_WIRE_TEAM_RESULT_SIZE = 8,
	/* TEAM_REQUEST's team: whichever team the player is not on */
	DELTA_WIRE_TEAM_OTHER = 0xFF,

	/* the host's rules (docs/delta/peer.md, Host rules): version, flags, team
	changes, their margin, reserved; a later version may append fields */
	DELTA_WIRE_HOST_RULES_SIZE = 8,
	DELTA_WIRE_HOST_RULES_VERSION = 1,
	/* the number the host's game is played at (docs/delta/peer.md, Wire format: HOST_NUMBER):
	version, reserved, the number (16 bits, little-endian), reserved */
	DELTA_WIRE_HOST_NUMBER_SIZE = 8,
	/* the lobby's READY (docs/delta/peer.md, Lobby ready): LOBBY_READY is a
	sequence, the player (the game's player list index), ready (0 or 1),
	reserved; LOBBY_STATE is a version, flags, reserved, the host's
	generation, then a bit for each of the game's players, in player list
	order (128: the native builds' sessions), set while ready */
	DELTA_WIRE_LOBBY_READY_SIZE = 8,
	DELTA_WIRE_LOBBY_STATE_SIZE = 24,
	DELTA_WIRE_LOBBY_STATE_VERSION = 1,
	DELTA_WIRE_LOBBY_PLAYERS = 128,
	DELTA_WIRE_LOBBY_READY_BYTES = DELTA_WIRE_LOBBY_PLAYERS / 8,
	/* LOBBY_STATE's flags: the host started the countdown (START GAME), and
	the host waits for READY (its START GAME says who isn't) */
	DELTA_WIRE_LOBBY_STARTED = 0x01,
	DELTA_WIRE_LOBBY_WAITS = 0x02,
	DELTA_WIRE_LOBBY_KNOWN_FLAGS = 0x03,
	/* votes (docs/delta/peer.md, Votes): VOTE_STATE is a version, the
	vote's kind, state and result, the host's generation, seconds left,
	choices, the winner, flags, revotes or vetoes used and allowed, the
	votes needed, the voters, this machine's players' votes and reserved
	(24), then choices + 1 entries: votes, reserved, the two names' lengths
	and the names; VOTE_CHOICE is a sequence, the generation it answers, the
	local player, the choice and reserved */
	DELTA_WIRE_VOTE_STATE_SIZE = 24,
	DELTA_WIRE_VOTE_STATE_VERSION = 1,
	DELTA_WIRE_VOTE_ENTRY_SIZE = 64,
	DELTA_WIRE_VOTE_NAME_SIZE = 30,
	DELTA_WIRE_VOTE_MAXIMUM_CHOICES = 6,
	DELTA_WIRE_VOTE_LOCAL_PLAYERS = 4,
	DELTA_WIRE_VOTE_CHOICE_SIZE = 12,
	/* a choice: none, Revote */
	DELTA_WIRE_VOTE_NONE = 0xFF,
	DELTA_WIRE_VOTE_REVOTE = 6,
	/* VOTE_STATE's flags: Revote offered, a veto offered */
	DELTA_WIRE_VOTE_REVOTE_OFFERED = 0x01,
	DELTA_WIRE_VOTE_VETO_OFFERED = 0x02,
	DELTA_WIRE_VOTE_KNOWN_FLAGS = 0x03,
	DELTA_WIRE_HOST_NUMBER_VERSION = 1,
	/* HOST_RULES's team changes (team_change.h's policies), and the most
	their margin may be */
	DELTA_WIRE_HOST_TEAM_CHANGE_OFF = 0,
	DELTA_WIRE_HOST_TEAM_CHANGE_BALANCED = 1,
	DELTA_WIRE_HOST_TEAM_CHANGE_ALLOW = 2,
	DELTA_WIRE_HOST_TEAM_CHANGE_MAXIMUM_MARGIN = 16,

	/* grenade counts (docs/delta/peer.md, Grenade counts): GRENADE_COUNTS's
	count and reserved bytes, then 8-byte entries, as many as a datagram
	holds; a count is at most 127 (a unit's grenade count is a signed byte) */
	DELTA_WIRE_GRENADE_COUNTS_SIZE = 4,
	DELTA_WIRE_GRENADE_COUNTS_ENTRY_SIZE = 8,
	/* (148) */
	DELTA_WIRE_MAXIMUM_GRENADE_COUNTS =
		(DELTA_WIRE_MAXIMUM_PAYLOAD - DELTA_WIRE_GRENADE_COUNTS_SIZE) / DELTA_WIRE_GRENADE_COUNTS_ENTRY_SIZE,
	DELTA_WIRE_MAXIMUM_GRENADE_COUNT = 127,

	/* matchmaking (docs/delta/peer.md, Match tickets): MATCH_TICKET's
	payload, the network's signed ticket (CMTK) as it gave it */
	DELTA_WIRE_MATCH_TICKET_SIZE = 128,

	/* the scripts' rcon (server/docs/lua.md, Scripts' rcon): SCRIPT_LINE's
	length and reserved bytes, then its text; SCRIPT_COMMAND's password
	length, command length and reserved byte, then the password and the
	command. Text is printable ASCII (a script's line as Custom Edition's
	rcon carries it: SAPP's |n codes and all), a password has no space */
	DELTA_WIRE_SCRIPT_LINE_SIZE = 4,
	DELTA_WIRE_SCRIPT_COMMAND_SIZE = 4,
	DELTA_WIRE_SCRIPT_TEXT_SIZE = 255,
	DELTA_WIRE_SCRIPT_PASSWORD_SIZE = 31,

	/* object sync (docs/delta/peer.md, Object sync): UNIT_VITALS's count and
	reserved bytes, then 12-byte entries, as many as a datagram holds */
	DELTA_WIRE_UNIT_VITALS_SIZE = 4,
	DELTA_WIRE_UNIT_VITALS_ENTRY_SIZE = 12,
	/* (98) */
	DELTA_WIRE_MAXIMUM_UNIT_VITALS =
		(DELTA_WIRE_MAXIMUM_PAYLOAD - DELTA_WIRE_UNIT_VITALS_SIZE) / DELTA_WIRE_UNIT_VITALS_ENTRY_SIZE,
	/* ... OBJECT_NAMES's total, first and count, then 12-byte entries: the
	host's named objects and the names it removed (at most a scenario's
	names) in as many datagrams as it takes */
	DELTA_WIRE_OBJECT_NAMES_SIZE = 8,
	DELTA_WIRE_OBJECT_NAMES_ENTRY_SIZE = 12,
	/* (98) */
	DELTA_WIRE_MAXIMUM_OBJECT_NAMES_ENTRIES =
		(DELTA_WIRE_MAXIMUM_PAYLOAD - DELTA_WIRE_OBJECT_NAMES_SIZE) / DELTA_WIRE_OBJECT_NAMES_ENTRY_SIZE,
	/* (the game's MAXIMUM_OBJECT_NAMES_PER_SCENARIO) */
	DELTA_WIRE_MAXIMUM_OBJECT_NAMES = 512,

	/* voice (docs/delta/peer.md, Voice): VOICE_UP's and VOICE_DOWN's fixed
	parts (the Opus packet follows), VOICE_CONFIG's, a party's tag (after
	an empty VOICE_UP), the most an Opus packet may be (its length is a
	byte), and the host's quality's range and its proximity's (tenths of a
	world unit) */
	DELTA_WIRE_VOICE_UP_SIZE = 8,
	DELTA_WIRE_VOICE_DOWN_SIZE = 8,
	DELTA_WIRE_VOICE_CONFIG_SIZE = 12,
	DELTA_WIRE_VOICE_CONFIG_VERSION = 1,
	DELTA_WIRE_VOICE_PARTY_TAG_SIZE = 8,
	DELTA_WIRE_VOICE_PACKET_SIZE = 255,
	DELTA_WIRE_VOICE_MINIMUM_KBPS = 8,
	DELTA_WIRE_VOICE_MAXIMUM_KBPS = 64,
	DELTA_WIRE_VOICE_MINIMUM_PROXIMITY = 50,
	DELTA_WIRE_VOICE_MAXIMUM_PROXIMITY = 1000,

	/* server badges (docs/server-badges.md): the client's nonce, the
	host's signature of it, and its certificate, at most this long (a
	format 1 certificate with a 31-character label) */
	DELTA_WIRE_BADGE_NONCE_SIZE = 32,
	DELTA_WIRE_BADGE_SIGNATURE_SIZE = 64,
	DELTA_WIRE_BADGE_CERTIFICATE_SIZE = 143,
	/* the messages' fixed parts (the certificate follows BADGE's) */
	DELTA_WIRE_BADGE_ASK_SIZE = 32,
	DELTA_WIRE_BADGE_SIZE = 100,
	/* BADGE's proof: what the signature is of (server_badge.h). 2, the
	nonce, the invite and the session; anything else (0, the first
	drafts' nonce alone) shows no badge */
	DELTA_WIRE_BADGE_PROOF_BOUND = 2,
	/* verified names (docs/delta/peer.md, Verified names): the messages'
	version, the local players a machine proves (0 to 3), the host's nonce
	and binding, the certificates' sizes (identity.h's CISS and CDEV), a
	Delta Tag's bytes, an Ed25519 signature */
	DELTA_WIRE_IDENTITY_VERSION = 1,
	DELTA_WIRE_IDENTITY_LOCAL_PLAYERS = 4,
	DELTA_WIRE_IDENTITY_NONCE_SIZE = 32,
	DELTA_WIRE_IDENTITY_BINDING_SIZE = 64,
	DELTA_WIRE_IDENTITY_ISSUER_SIZE = 112,
	DELTA_WIRE_IDENTITY_CERTIFICATE_LEAST = 148,
	DELTA_WIRE_IDENTITY_CERTIFICATE_MOST = 168,
	DELTA_WIRE_IDENTITY_TAG_SIZE = 20,
	DELTA_WIRE_IDENTITY_SIGNATURE_SIZE = 64,
	/* the messages' fixed parts: ID_CHALLENGE's (its binding follows),
	ID_PROOF's and ID_CARD's heads (all a withdrawal has), and all their
	fixed fields (the certificate and name follow) */
	DELTA_WIRE_ID_CHALLENGE_SIZE = 36,
	DELTA_WIRE_ID_PROOF_HEAD = 4,
	DELTA_WIRE_ID_PROOF_SIZE = 188,
	DELTA_WIRE_ID_CARD_HEAD = 8,
	DELTA_WIRE_ID_CARD_SIZE = 224
};

/* ID_PROOF's flags (signed with the rest) */
enum
{
	/* the client checked that the challenge's binding is the host it
	connected to (its invite's key, through the invite tunnel): the only
	proof a host may give a role for. Without it a proof shows a name, and
	nothing more */
	DELTA_WIRE_IDENTITY_BOUND = 0x01,
	DELTA_WIRE_IDENTITY_KNOWN_FLAGS = 0x01
};

/* UNIT_VITALS's entry flags: the unit's shield, as the game's own unit
states say it */
enum
{
	DELTA_WIRE_VITALS_SHIELD_DEPLETED = 0x01,
	DELTA_WIRE_VITALS_SHIELD_CHARGING = 0x02,
	DELTA_WIRE_VITALS_SHIELD_OVER_CHARGING = 0x04,
	DELTA_WIRE_VITALS_FLAGS = 0x07
};

/* UNIT_VITALS's own flags (its second byte) */
enum
{
	/* the last datagram of a full pass: every unit the host's vitals
	cover, sent when a client asks for the host's objects */
	DELTA_WIRE_UNIT_VITALS_PASS = 0x01
};

/* TEAM_RESULT's results; a number is never reused */
enum delta_team_result
{
	/* the player is on the new team (dead, back on it at their respawn) */
	_delta_team_changed = 0,
	/* the change waits for the player's next respawn (a round-based game
	type: Bomb) */
	_delta_team_changes_at_respawn = 1,
	/* this host takes no team changes */
	_delta_team_refused_off = 2,
	/* the teams would be uneven */
	_delta_team_refused_uneven = 3,
	/* a game without teams */
	_delta_team_refused_no_teams = 4,
	/* too soon after the player's last change (TEAM_RESULT's seconds: how
	long until the next) */
	_delta_team_refused_too_soon = 5,
	/* not while no game is being played (the lobby, the carnage report) */
	_delta_team_refused_not_now = 6,
	/* no such player of the machine */
	_delta_team_refused_player = 7,
	/* the player is on that team already */
	_delta_team_refused_same = 8,
	/* the player is the last of their team (a team game with everyone on
	one team is over) */
	_delta_team_refused_last = 9
};

/* CHAT_CONFIG's text mode: what the host relays */
enum delta_chat_mode
{
	_delta_chat_mode_off = 0,
	_delta_chat_mode_team = 1,
	_delta_chat_mode_on = 2
};

/* CHAT_CONFIG's flags */
enum
{
	/* this player's lines are not relayed (a moderator's mute) */
	DELTA_CHAT_CONFIG_MUTED = 0x01,
	/* the host refuses lines with blocked words */
	DELTA_CHAT_CONFIG_FILTERED = 0x02
};

/* CHAT_SAY's and CHAT_LINE's scope */
enum delta_chat_scope
{
	_delta_chat_scope_all = 0,
	_delta_chat_scope_team = 1,

	NUMBER_OF_DELTA_CHAT_SCOPES
};

/* CHAT_LINE's kinds: who speaks */
enum delta_chat_kind
{
	/* a player */
	_delta_chat_kind_player = 0,
	/* a player signed in as a moderator of the server */
	_delta_chat_kind_moderator = 1,
	/* the server (its admin: sv_say, a notice) */
	_delta_chat_kind_server = 2,
	/* the game itself (needs server_messages, as server lines) */
	_delta_chat_kind_system = 3,

	NUMBER_OF_DELTA_CHAT_KINDS
};

/* CHAT_REFUSED's reasons; a number is never reused */
enum delta_chat_refusal
{
	_delta_chat_refused_none = 0,
	_delta_chat_refused_off = 1,
	/* team only on this host, or team chat in a game without teams */
	_delta_chat_refused_scope = 2,
	_delta_chat_refused_muted = 3,
	_delta_chat_refused_too_fast = 4,
	_delta_chat_refused_blocked = 5,
	_delta_chat_refused_bad_text = 6
};

/* a moderator's role (MOD_STATE): none, then each with more than the last */
enum delta_moderation_role
{
	_delta_moderation_role_none = 0,
	_delta_moderation_role_moderator = 1,
	_delta_moderation_role_admin = 2,
	_delta_moderation_role_owner = 3
};

/* a role's permissions (MOD_STATE's, and the dedicated server's table:
server/README.md) */
enum
{
	DELTA_MODERATION_VIEW = 0x001,
	DELTA_MODERATION_WARN = 0x002,
	DELTA_MODERATION_KICK = 0x004,
	/* a ban no longer than MOD_STATE's ban minutes */
	DELTA_MODERATION_BAN_TIMED = 0x008,
	/* a ban of any length, for ever too */
	DELTA_MODERATION_BAN = 0x010,
	DELTA_MODERATION_UNBAN = 0x020,
	/* the map: end the game, play the next */
	DELTA_MODERATION_MAP = 0x040,
	DELTA_MODERATION_SETTINGS = 0x080,
	DELTA_MODERATION_ROLES = 0x100
};

/* MOD_ACTION's actions; a number is never reused, and a host refuses one it
does not know */
enum delta_moderation_action
{
	_delta_moderation_action_warn = 1,
	_delta_moderation_action_kick = 2,
	_delta_moderation_action_ban = 3,
	_delta_moderation_action_end_game = 4,
	_delta_moderation_action_next_map = 5,
	/* chat: the target's lines not relayed (minutes, 0 until the game ends),
	and relayed again */
	_delta_moderation_action_mute = 6,
	_delta_moderation_action_unmute = 7,
	/* joins: no new machines until unlocked (no target; MOD_STATE says
	whether a host takes them) */
	_delta_moderation_action_lock = 8,
	_delta_moderation_action_unlock = 9,

	NUMBER_OF_DELTA_MODERATION_ACTIONS
};

/* MOD_NOTICE's kinds */
enum
{
	_delta_moderation_notice_warning = 1,
	_delta_moderation_notice_info = 2
};

/* TABLE_HAVE's serial for a machine that takes no tables (a local legacy
table in use, or no key to check one with) */
#define DELTA_WIRE_TABLE_NONE 0xFFFFFFFFu

/* the message types; a number is never reused, and a machine ignores types
it does not know */
enum delta_message_type
{
	/* client to host: who it is and what it speaks */
	_delta_message_hello = 1,
	/* host to client: the same, and what the two will use */
	_delta_message_welcome = 2,
	/* host to client: another major; nothing more is said (its number and
	empty payload are the same in every major) */
	_delta_message_legacy = 3,
	/* host to client: every machine's claims, and the room's capabilities */
	_delta_message_roster = 4,
	/* either way: leaving; the other side forgets the session */
	_delta_message_bye = 5,
	/* client to host, after WELCOME, if both agreed to profile: its player
	ID and profile revision */
	_delta_message_profile = 6,
	/* either way: a piece of the sender's signed legacy table, sent to a
	machine whose serial is older (delta.c checks the whole) */
	_delta_message_table = 7,
	/* either way: the serial of the legacy table the sender has now
	(DELTA_WIRE_TABLE_NONE: it takes none) */
	_delta_message_table_have = 8,
	/* moderation (both agreed to it): host to client, the session's nonce
	and the host's binding */
	_delta_message_mod_challenge = 9,
	/* client to host: its moderator key, and the nonce signed with it */
	_delta_message_mod_proof = 10,
	/* host to client: the role and permissions its key has */
	_delta_message_mod_state = 11,
	/* client to host: a signed action (kick, ban, ...) */
	_delta_message_mod_action = 12,
	/* host to client: what an action did */
	_delta_message_mod_result = 13,
	/* host to client: a warning or notice to show its player */
	_delta_message_mod_notice = 14,
	/* host to client: link this game to an account of the server's panel? */
	_delta_message_mod_bind = 15,
	/* client to host: the player's answer, signed */
	_delta_message_mod_bind_answer = 16,
	/* host to client, if both agreed to ce_maps: the game's map (its family,
	its file's name, size and hash), whenever it changes and with each
	roster */
	_delta_message_map = 17,
	/* chat (docs/delta/peer.md, Chat): host to client, if both agreed to chat or
	server_messages: what the host relays, and whether this player is
	muted */
	_delta_message_chat_config = 18,
	/* client to host, if both agreed to chat: a line its player says */
	_delta_message_chat_say = 19,
	/* host to client: a line to show (a player's needs chat; the server's
	and the game's, server_messages) */
	_delta_message_chat_line = 20,
	/* host to client, if both agreed to chat: a CHAT_SAY not relayed */
	_delta_message_chat_refused = 21,
	/* host to client, if both agreed to bomb and bomb_traits: the game's
	player traits (for a Bomb game type), whenever they change and every few
	seconds. Grifball test builds 2 and 3 sent it as 18, chat's number */
	_delta_message_traits = 22,
	/* team changes (both agreed to team_change): client to host, its
	player asks to change teams */
	_delta_message_team_request = 23,
	/* host to client: what the host did with it */
	_delta_message_team_result = 24,
	/* server badges (both agreed to server_badge): client to host, a
	fresh nonce */
	_delta_message_badge_ask = 25,
	/* host to client: its certificate and its signature of the nonce */
	_delta_message_badge = 26,
	/* object sync (both agreed to object_sync): host to client, units'
	shield and health as they changed, and a few of the rest in turn */
	_delta_message_unit_vitals = 27,
	/* host to client: the scenario names of the host's objects, whenever
	they change and every few seconds */
	_delta_message_object_names = 28,
	/* host to client, if both agreed to host_rules: the host's rules for
	its players' extras, whenever they change and every few seconds */
	_delta_message_host_rules = 29,
	/* verified names (both agreed to identity): host to client, the host's
	nonce for its game and its binding */
	_delta_message_id_challenge = 30,
	/* client to host: a local player's device certificate, its issuer's,
	and the nonce signed with the device key (or the proof withdrawn) */
	_delta_message_id_proof = 31,
	/* host to client: a verified player's proof, relayed, which the client
	checks itself (or withdrawn) */
	_delta_message_id_card = 32,
	/* client to host, if both agreed to party_teams: its party's tag (8
	bytes; zeros: in no party), as it changes and every few seconds */
	_delta_message_party_tag = 33,
	/* voice (both agreed to voice): client to host, a frame its player
	said on a channel, or with no frame, the channels it hears (every
	DELTA_PEER_VOICE_HEARS_INTERVAL) */
	_delta_message_voice_up = 34,
	/* host to client: a frame of another machine's player, for a channel
	the client hears, and how to play it (its route) */
	_delta_message_voice_down = 35,
	/* host to client: the host's voice rules (the channels it relays, its
	quality, its proximity) and this machine's mute */
	_delta_message_voice_config = 36,
	/* reports (both agreed to reports): client to host, its player reports
	another */
	_delta_message_report = 37,
	/* host to client: what the host did with it */
	_delta_message_report_result = 38,
	/* host to client, if both agreed to mcc_maps: the OpenCE network version
	its game is played at, whenever it changes in the lobby (an MCC map's
	game at 43, another's at the usual number) and every few seconds; the
	client plays the host's next record and messages at it, without leaving */
	_delta_message_host_number = 39,
	/* the lobby's READY (both agreed to lobby_ready): client to host, one
	of its players is ready, or not any more */
	_delta_message_lobby_ready = 40,
	/* host to client: who is ready, and whether the host started the
	countdown, whenever it changes and every few seconds */
	_delta_message_lobby_state = 41,
	/* host to client, if both agreed to grenade_counts: units' third and
	fourth grenade counts, as they change and every second */
	_delta_message_grenade_counts = 42,
	/* client to host, if both agreed to match_ticket: the ticket the
	network signed for this machine's place in the host's match, at once
	and every few seconds while it has one */
	_delta_message_match_ticket = 43,
	/* the scripts' rcon (both agreed to script_rcon): host to client, a
	line the host's scripts sent this machine's player (SAPP's rprint), for
	its scripts' "rcon message" */
	_delta_message_script_line = 44,
	/* client to host: its scripts' (or its player's) rcon command, for the
	host's scripts' EVENT_COMMAND */
	_delta_message_script_command = 45,
	/* host to client, if both agreed to shadowrun: its game type's state
	(port/linux/game/shadowrun_network.c lays it out), ten times a second */
	_delta_message_shadowrun_state = 46,
	/* client to host, if both agreed to shadowrun: its players' purchases
	and magic selections, sent again until the host's state says it has
	them */
	_delta_message_shadowrun_request = 47,
	/* host to client, if both agreed to vote: the vote's state, at once
	when it changes and every 2 seconds while it runs */
	_delta_message_vote_state = 48,
	/* client to host: one of its players' choice in the vote */
	_delta_message_vote_choice = 49
};

/* a vote's kind and state on the wire (VOTE_STATE); a number is never
reused */
enum delta_vote_kind
{
	_delta_vote_ballot = 0,
	_delta_vote_veto = 1,
	_delta_vote_kick = 2,
	_delta_vote_shuffle = 3,
	_delta_vote_end_game = 4,
	NUMBER_OF_DELTA_VOTE_KINDS
};

enum delta_vote_state
{
	_delta_vote_none = 0,
	_delta_vote_voting = 1,
	_delta_vote_decided = 2,
	NUMBER_OF_DELTA_VOTE_STATES
};

enum delta_vote_result
{
	_delta_vote_running = 0,
	_delta_vote_winner = 1,
	_delta_vote_deal_again = 2,
	_delta_vote_passed = 3,
	_delta_vote_failed = 4,
	NUMBER_OF_DELTA_VOTE_RESULTS
};

/* voice's channels: who a player talks to (VOICE_UP, VOICE_DOWN); a number
is never reused */
enum delta_voice_channel
{
	_delta_voice_channel_none = 0,
	/* the player's team in the game (everyone in the lobby) */
	_delta_voice_channel_team = 1,
	/* the players near the player in the game, heard from where they are
	(everyone in the lobby) */
	_delta_voice_channel_proximity = 2,
	/* everyone in the game, when the host allows it */
	_delta_voice_channel_everyone = 3,
	/* the player's party (the machines whose VOICE_UP says the same tag) */
	_delta_voice_channel_party = 4,
	/* the game's own rules, the host's to apply (Halo 2's: the team by
	radio, anyone near from where the speaker stands, the dead with the
	dead; delta_peer_voice_game_route). Only said to a host whose
	VOICE_CONFIG has DELTA_VOICE_GAME */
	_delta_voice_channel_game = 5,

	NUMBER_OF_DELTA_VOICE_CHANNELS
};

/* VOICE_UP's hears: the channels a machine plays (0: none, the host sends
it no voice); VOICE_CONFIG's channels: those the host relays, and its lobby
voice. A bit a build does not know is ignored */
enum
{
	DELTA_VOICE_TEAM = 0x01,
	DELTA_VOICE_PROXIMITY = 0x02,
	DELTA_VOICE_EVERYONE = 0x04,
	DELTA_VOICE_PARTY = 0x08,
	/* the game's own rules (_delta_voice_channel_game); an older build
	never says or offers it */
	DELTA_VOICE_GAME = 0x20,
	DELTA_VOICE_CHANNELS = 0x2F,
	/* (VOICE_CONFIG's alone) everyone hears everyone outside a game: the
	pregame lobby and the postgame */
	DELTA_VOICE_LOBBY = 0x10,
	DELTA_VOICE_KNOWN_CONFIG = 0x3F
};

/* VOICE_DOWN's routes: how the listener plays a frame */
enum delta_voice_route
{
	_delta_voice_route_none = 0,
	/* as it was said, at the voices' volume */
	_delta_voice_route_global = 1,
	/* from where the speaker's player is, fading with distance */
	_delta_voice_route_proximity = 2
};

/* VOICE_CONFIG's flags */
enum
{
	/* this machine's voice is not relayed (the host's mute, or a
	moderator's: chat's, which covers both) */
	DELTA_VOICE_CONFIG_MUTED = 0x01
};

/* REPORT's reasons; a number is never reused, and a host refuses one it
does not know */
enum delta_report_reason
{
	_delta_report_cheating = 1,
	/* abuse in chat or voice */
	_delta_report_abuse = 2,
	/* griefing or betraying */
	_delta_report_griefing = 3,
	_delta_report_name = 4,
	_delta_report_other = 5,

	NUMBER_OF_DELTA_REPORT_REASONS
};

/* REPORT_RESULT's results; a number is never reused */
enum delta_report_result
{
	_delta_report_taken = 0,
	/* more than the host takes from one machine (a minute's, a game's) */
	_delta_report_too_soon = 1,
	/* no such player, or the reporter's own */
	_delta_report_no_player = 2,
	/* this host takes no reports */
	_delta_report_not_taken = 3,
	/* this machine reported that player this game already */
	_delta_report_already = 4,

	NUMBER_OF_DELTA_REPORT_RESULTS
};

/* HOST_RULES's flags: what the host lets its players turn on (a flag a
build does not know is ignored) */
enum
{
	/* names above other players' heads (display.player_names): without it
	a name shows only on the player aimed at, as on the Xbox */
	DELTA_WIRE_HOST_PLAYER_NAMES = 0x01,
	/* a follow camera while waiting to respawn (display.follow_camera) */
	DELTA_WIRE_HOST_FOLLOW_CAMERA = 0x02,
	/* a player who joins a game in progress waits for the next game, and
	watches (docs/delta/peer.md, Host rules) */
	DELTA_WIRE_HOST_LATE_JOIN_HOLD = 0x04,
	/* the host takes no new machines now (sv_lock) */
	DELTA_WIRE_HOST_JOINS_LOCKED = 0x08,
	/* a shot fired while turned in mid-air goes where the player aims (the
	180 glitch fixed: network.air_turn_aim). Without it the Xbox's shot */
	DELTA_WIRE_HOST_AIR_TURN_AIM = 0x10,
	/* the host takes Delta machines only (a dedicated server's delta_only):
	a Legacy machine is told, then dropped */
	DELTA_WIRE_HOST_DELTA_ONLY = 0x20,
	DELTA_WIRE_HOST_KNOWN_FLAGS = 0x3F
};

/* TRAITS's game kinds: what the traits are for */
enum
{
	/* none: no traits (the host's game is no Bomb game type) */
	DELTA_WIRE_TRAITS_NONE = 0,
	DELTA_WIRE_TRAITS_BOMB = 1
};

/* a player trait's shields */
enum
{
	/* the game type's (its variant's shields option) */
	DELTA_WIRE_SHIELDS_UNCHANGED = 0,
	DELTA_WIRE_SHIELDS_NONE = 1,
	DELTA_WIRE_SHIELDS_NORMAL = 2,
	/* charged past full, as the overshield powerup charges them, and
	charged again while not hit */
	DELTA_WIRE_SHIELDS_OVERSHIELD = 3,
	NUMBER_OF_DELTA_WIRE_SHIELDS
};

/* MAP's flags */
enum
{
	/* the size and hash are the map file's (a Halo PC map's); without it
	the map is the Xbox's own, named alone */
	DELTA_WIRE_MAP_HASHED = 0x01
};

struct delta_wire_header
{
	unsigned char major;
	unsigned char type;
	unsigned short length;
	/* the client's, chosen for each handshake (never 0); every message of
	the session carries it */
	delta_u32 session;
};

struct delta_wire_hello
{
	/* capability bits (1 << _delta_capability_...) */
	delta_u32 capabilities;
	/* the OpenCE network version it plays (HALO_PORT_NETWORK_VERSION) */
	unsigned short legacy_version;
	/* its machine in the game the host gave it (DELTA_WIRE_NO_MACHINE: not
	known yet) */
	unsigned char machine_index;
	/* its legacy table's serial (0: the built-in table) */
	delta_u32 legacy_table_serial;
	struct delta_platform_key key;
	char build[DELTA_WIRE_BUILD_SIZE + 1];
	/* the game modes it plays (network_rules.h's NETWORK_RULES_MODES_*),
	after the build text; 0 from a build before them (docs/modes.md) */
	delta_u32 modes;
	/* the players it may play with (its first and each other controller
	that could join: split screen), 1 to 4, after the modes; 0 not said (a
	build before it). A host waits for a late joiner's other players only
	when it says it has some */
	unsigned char local_players;
	/* the second capability word (1 << _delta_capability_2_...: bits 32 to
	63) and the title's own features (registry.md, Title features), after
	the local players; 0 from a build before them */
	delta_u32 capabilities_2;
	delta_u32 title_features;
};

struct delta_wire_welcome
{
	delta_u32 capabilities;
	/* the bits both have: what this client and the host use */
	delta_u32 agreed;
	unsigned short legacy_version;
	/* the host's own machine (DELTA_WIRE_NO_MACHINE: a dedicated server's
	has no players) */
	unsigned char host_machine_index;
	delta_u32 legacy_table_serial;
	struct delta_platform_key key;
	char build[DELTA_WIRE_BUILD_SIZE + 1];
	/* the game modes the host plays, after the build text (as HELLO's) */
	delta_u32 modes;
	/* after the modes: the host's second capability word and the agreed
	one, the host's title features and the agreed ones (0 from a build
	before them) */
	delta_u32 capabilities_2;
	delta_u32 agreed_2;
	delta_u32 title_features;
	delta_u32 title_features_agreed;
};

/* the modes field's size, after the build text of a HELLO or WELCOME */
#define DELTA_WIRE_MODES_SIZE 4
/* HELLO's local players field, after its modes: the count (1) and 3
reserved bytes */
#define DELTA_WIRE_LOCAL_PLAYERS_SIZE 4
/* HELLO's second capability word and title features, after its local
players (4 each); WELCOME's, after its modes (the host's and the agreed,
4 each); ROSTER's room second word, after its entries */
#define DELTA_WIRE_HELLO_WORDS_SIZE 8
#define DELTA_WIRE_WELCOME_WORDS_SIZE 16
#define DELTA_WIRE_ROSTER_WORDS_SIZE 4

enum
{
	/* the machine speaks Delta Peer (else the rest is zeros) */
	DELTA_ROSTER_DELTA = 0x01,
	/* key holds its platform key (it agreed to platform) */
	DELTA_ROSTER_PLATFORM = 0x02,
	/* player_id and profile_revision hold its profile (it agreed to
	profile) */
	DELTA_ROSTER_PROFILE = 0x04,
	/* a computer player's machine of the host's own (the multiplayer bots:
	a machine with no connection, one player), sent without DELTA_ROSTER_DELTA
	and only to a client that agreed to platform, which marks its player as
	a bot (a build before it passes over an entry without Delta) */
	DELTA_ROSTER_BOT = 0x08
};

struct delta_wire_roster_entry
{
	unsigned char machine_index;
	unsigned char flags;
	/* what it agreed with the host */
	delta_u32 capabilities;
	struct delta_platform_key key;
	delta_u32 profile_revision;
	unsigned char player_id[DELTA_WIRE_PLAYER_ID_SIZE];
};

struct delta_wire_profile
{
	delta_u32 revision;
	unsigned char player_id[DELTA_WIRE_PLAYER_ID_SIZE];
};

struct delta_wire_table
{
	/* the table's serial */
	delta_u32 serial;
	/* the whole signed table's size (at most DELTA_LEGACY_SIGNED_SIZE) */
	delta_u32 total;
	/* where this piece goes (a multiple of DELTA_WIRE_TABLE_CHUNK) */
	delta_u32 offset;
	/* its bytes: DELTA_WIRE_TABLE_CHUNK, or what is left of the table */
	int length;
	/* (read: into the payload, nothing copied) */
	const unsigned char *data;
};

struct delta_wire_map
{
	/* the map's family (halo_map_families.h: 0 the Xbox's, 1 Custom
	Edition, 2 HaloMD, 3 Halo PC; a number this build does not know is
	carried as it is) */
	unsigned char family;
	/* DELTA_WIRE_MAP_* */
	unsigned char flags;
	/* the file's size in bytes, low and high words */
	delta_u32 size_low;
	delta_u32 size_high;
	unsigned char hash[DELTA_WIRE_MAP_HASH_SIZE];
	/* the file's name, without its family's suffix or ".map" */
	char name[DELTA_WIRE_MAP_NAME_SIZE + 1];
};

/* a set of player traits: percents (100 changes nothing) */
struct delta_wire_player_traits
{
	/* of the unit's vitality (10: a tenth: it dies of a tenth the damage) */
	unsigned short health;
	/* of the damage it deals */
	unsigned short damage;
	/* of the damage it resists (150: it takes two thirds) */
	unsigned short resistance;
	/* of its speed */
	unsigned short speed;
	/* DELTA_WIRE_SHIELDS_* */
	unsigned char shields;
	/* drawn in a bright color of its own (1), else its team's (0) */
	unsigned char highlight;
	/* of its jump's speed, of gravity on it in the air, and of its melee
	blow's reach (0: unchanged; only for players whose machine agreed to
	bomb_movement) */
	unsigned short jump;
	unsigned short gravity;
	unsigned short melee;
};

struct delta_wire_traits
{
	/* DELTA_WIRE_TRAITS_* */
	unsigned char kind;
	/* every player's, and the bomb carrier's on top of them */
	struct delta_wire_player_traits everyone;
	struct delta_wire_player_traits carrier;
};

struct delta_wire_roster
{
	/* the capabilities every machine in the game has now (0 while one has
	no Delta) */
	delta_u32 room_capabilities;
	/* the most players the room's machines take (delta_peer_room_limit) */
	unsigned char room_players;
	unsigned char count;
	/* the room's second capability word, after the entries when it fits
	(0 from a build before it) */
	delta_u32 room_capabilities_2;
	struct delta_wire_roster_entry entries[DELTA_WIRE_MAXIMUM_ROSTER_ENTRIES];
};

struct delta_wire_mod_challenge
{
	unsigned char nonce[DELTA_WIRE_MODERATION_NONCE_SIZE];
	int binding_length;
	char binding[DELTA_WIRE_MODERATION_BINDING_SIZE + 1];
};

/* verified names (docs/delta/peer.md, Verified names) */
struct delta_wire_id_challenge
{
	unsigned char nonce[DELTA_WIRE_IDENTITY_NONCE_SIZE];
	int binding_length;
	char binding[DELTA_WIRE_IDENTITY_BINDING_SIZE + 1];
};

/* a local player's proof: what ID_PROOF carries, and ID_CARD relays */
struct delta_wire_id_proof
{
	/* the machine's local player (0 to 3) */
	int local_player;
	/* the device certificate's bytes (0: the proof withdrawn, and nothing
	else is read) */
	int certificate_length;
	int tag_length;
	/* DELTA_WIRE_IDENTITY_BOUND, and when it was signed (Unix seconds, by
	the signer's clock) */
	int flags;
	delta_u32 time;
	unsigned char signature[DELTA_WIRE_IDENTITY_SIGNATURE_SIZE];
	unsigned char issuer[DELTA_WIRE_IDENTITY_ISSUER_SIZE];
	unsigned char certificate[DELTA_WIRE_IDENTITY_CERTIFICATE_MOST];
	/* the player's name: their handle (the Delta Tag) in the capitals they
	picked, A-Z a-z 0-9 _ - (empty: none, the handle shows) */
	char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
};

struct delta_wire_id_card
{
	/* the player's machine, and the nonce the host challenged that
	machine's session with (what the proof signed) */
	int machine_index;
	unsigned char nonce[DELTA_WIRE_IDENTITY_NONCE_SIZE];
	struct delta_wire_id_proof proof;
};

struct delta_wire_mod_proof
{
	unsigned char key[DELTA_WIRE_MODERATION_KEY_SIZE];
	unsigned char signature[DELTA_WIRE_MODERATION_SIGNATURE_SIZE];
};

struct delta_wire_mod_state
{
	/* enum delta_moderation_role */
	unsigned char role;
	/* DELTA_WIRE_MOD_STATE_LOCK and _LOCKED: what the host takes beyond the
	first actions (0 from a host before them) */
	unsigned char actions;
	/* DELTA_MODERATION_* */
	delta_u32 permissions;
	/* the longest ban DELTA_MODERATION_BAN_TIMED allows */
	delta_u32 ban_minutes;
};

struct delta_wire_mod_action
{
	/* strictly more than the session's last */
	delta_u32 sequence;
	/* enum delta_moderation_action */
	unsigned char action;
	/* the machine acted on (DELTA_WIRE_NO_MACHINE: none, as for end game) */
	unsigned char target;
	/* a ban's length (0: for ever) */
	unsigned short minutes;
	int reason_length;
	char reason[DELTA_WIRE_MODERATION_REASON_SIZE + 1];
	unsigned char signature[DELTA_WIRE_MODERATION_SIGNATURE_SIZE];
};

struct delta_wire_mod_result
{
	delta_u32 sequence;
	unsigned char ok;
	char text[DELTA_WIRE_MODERATION_TEXT_SIZE + 1];
};

struct delta_wire_mod_notice
{
	unsigned char kind;
	char text[DELTA_WIRE_MODERATION_TEXT_SIZE + 1];
};

struct delta_wire_mod_bind
{
	delta_u32 request;
	char account[DELTA_WIRE_MODERATION_NAME_SIZE + 1];
	char server[DELTA_WIRE_MODERATION_NAME_SIZE + 1];
};

struct delta_wire_mod_bind_answer
{
	delta_u32 request;
	unsigned char accepted;
	unsigned char key[DELTA_WIRE_MODERATION_KEY_SIZE];
	unsigned char signature[DELTA_WIRE_MODERATION_SIGNATURE_SIZE];
};

struct delta_wire_chat_config
{
	/* enum delta_chat_mode */
	unsigned char mode;
	/* DELTA_CHAT_CONFIG_* */
	unsigned char flags;
	/* a timed mute's seconds left (0: none, or until the game ends) */
	delta_u32 mute_seconds;
};

struct delta_wire_chat_say
{
	/* strictly more than the session's last */
	delta_u32 sequence;
	/* enum delta_chat_scope */
	unsigned char scope;
	/* its bytes as sent (UTF-8: delta_wire_chat_text_valid checks them) */
	int length;
	char text[DELTA_WIRE_CHAT_SAY_TEXT_SIZE + 1];
};

struct delta_wire_chat_line
{
	/* the host's count of lines */
	delta_u32 line;
	/* enum delta_chat_kind */
	unsigned char kind;
	/* enum delta_chat_scope */
	unsigned char scope;
	/* who said it (DELTA_WIRE_NO_MACHINE, and player 255: nobody, as the
	server's own) */
	unsigned char speaker_machine;
	unsigned char speaker_player;
	int name_length;
	char name[DELTA_WIRE_CHAT_NAME_SIZE + 1];
	int length;
	char text[DELTA_WIRE_CHAT_TEXT_SIZE + 1];
};

/* a script's line (SCRIPT_LINE), and a script's rcon command
(SCRIPT_COMMAND): their text ended with a 0 here, never on the wire */
struct delta_wire_script_line
{
	int length;
	char text[DELTA_WIRE_SCRIPT_TEXT_SIZE + 1];
};

struct delta_wire_script_command
{
	int password_length;
	char password[DELTA_WIRE_SCRIPT_PASSWORD_SIZE + 1];
	int length;
	char text[DELTA_WIRE_SCRIPT_TEXT_SIZE + 1];
};

struct delta_wire_chat_refused
{
	/* the CHAT_SAY's */
	delta_u32 sequence;
	/* enum delta_chat_refusal */
	unsigned char reason;
	/* (too fast) the seconds the player's chat is paused; 0: none, or a host
	that does not say (one older than 0.8.0 reads it as reserved) */
	unsigned short paused_seconds;
};

struct delta_wire_team_request
{
	/* strictly more than the session's last */
	delta_u32 sequence;
	/* the player: its index in the game's player list (the host's) */
	unsigned char player;
	/* 0 red, 1 blue, DELTA_WIRE_TEAM_OTHER the other one */
	unsigned char team;
};

/* the host's rules (HOST_RULES) */
struct delta_wire_host_rules
{
	/* DELTA_WIRE_HOST_* flags (those this build knows) */
	unsigned char flags;
	/* DELTA_WIRE_HOST_TEAM_CHANGE_*, and its margin (balanced's) */
	unsigned char team_change;
	unsigned char team_change_margin;
};

/* the lobby's READY (LOBBY_READY, LOBBY_STATE) */
struct delta_wire_lobby_ready
{
	delta_u32 sequence;
	/* the game's player list index */
	unsigned char player;
	unsigned char ready;
};

struct delta_wire_lobby_state
{
	/* DELTA_WIRE_LOBBY_* flags (those this build knows) */
	unsigned char flags;
	/* the host's count, raised each time the state changes (never 0) */
	delta_u32 generation;
	/* bit n: the player at player list index n is ready */
	unsigned char ready[DELTA_WIRE_LOBBY_READY_BYTES];
};

/* votes (VOTE_STATE, VOTE_CHOICE) */
struct delta_wire_vote_entry
{
	unsigned char votes;
	/* a map's name, or the player a kick is about; a game type's name
	(UTF-8, NUL-ended here) */
	char first[DELTA_WIRE_VOTE_NAME_SIZE + 1];
	char second[DELTA_WIRE_VOTE_NAME_SIZE + 1];
};

struct delta_wire_vote_state
{
	/* enum delta_vote_kind, delta_vote_state, delta_vote_result */
	unsigned char kind;
	unsigned char state;
	unsigned char result;
	/* the host's count, raised with each new vote or deal (never 0) */
	delta_u32 generation;
	unsigned char seconds_left;
	/* 1 to DELTA_WIRE_VOTE_MAXIMUM_CHOICES */
	unsigned char choices;
	/* the choice that won, DELTA_WIRE_VOTE_NONE for none */
	unsigned char winner;
	/* DELTA_WIRE_VOTE_*_OFFERED */
	unsigned char flags;
	unsigned char dealt_again;
	unsigned char deals_again;
	unsigned char needed;
	unsigned char voters;
	/* this machine's local players' choices, DELTA_WIRE_VOTE_NONE for none */
	unsigned char mine[DELTA_WIRE_VOTE_LOCAL_PLAYERS];
	/* choices + 1: the last is Revote's, or a veto's or a chat vote's yes */
	struct delta_wire_vote_entry entries[DELTA_WIRE_VOTE_MAXIMUM_CHOICES + 1];
};

struct delta_wire_vote_choice
{
	delta_u32 sequence;
	delta_u32 generation;
	/* the machine's local player, 0 to 3 */
	unsigned char player;
	/* a ballot's 0 to 5, DELTA_WIRE_VOTE_REVOTE, a veto's 0, a chat vote's
	1 yes or 0 no; DELTA_WIRE_VOTE_NONE takes the vote back */
	unsigned char choice;
};

/* voice (VOICE_UP, VOICE_DOWN, VOICE_CONFIG); the Opus packet itself is
read in place: payload + DELTA_WIRE_VOICE_*_SIZE, length bytes */
struct delta_wire_voice_up
{
	/* the speaker's own count, passed on as it is */
	unsigned short sequence;
	/* the Opus packet's bytes (0: no frame, the channels heard, and maybe
	a party's tag) */
	unsigned char length;
	/* enum delta_voice_channel (none with no frame) */
	unsigned char channel;
	/* DELTA_VOICE_* channels this machine plays */
	unsigned char hears;
	/* (with no frame) its party's tag, the same as party teams' PARTY_TAG:
	all 0 for none */
	unsigned char party[DELTA_WIRE_VOICE_PARTY_TAG_SIZE];
};

struct delta_wire_voice_down
{
	unsigned short sequence;
	/* who said it: the machine, and its player (the game's player list
	index; DELTA_WIRE_NO_MACHINE: none) */
	unsigned char speaker_machine;
	unsigned char speaker_player;
	/* enum delta_voice_route, and the channel it was said on */
	unsigned char route;
	unsigned char channel;
	/* the Opus packet's bytes, 1 or more */
	unsigned char length;
};

struct delta_wire_voice_config
{
	/* DELTA_VOICE_* channels relayed, and DELTA_VOICE_LOBBY */
	unsigned char channels;
	/* DELTA_VOICE_CONFIG_* */
	unsigned char flags;
	/* the quality each machine encodes at (kbps), and the size cap it gives
	(delta_wire_voice_packet_cap) */
	unsigned char kbps;
	/* how near is near, in tenths of a world unit */
	unsigned short proximity;
	/* a timed mute's seconds left (0: none, or until the game ends) */
	delta_u32 mute_seconds;
};

struct delta_wire_team_result
{
	/* the TEAM_REQUEST's */
	delta_u32 sequence;
	/* enum delta_team_result */
	unsigned char result;
	/* the player's team now (changed: the new one) */
	unsigned char team;
	/* (too soon) the seconds until the player may change again */
	unsigned short seconds;
};

/* a player's report of another (REPORT) */
struct delta_wire_report
{
	/* strictly more than the session's last */
	delta_u32 sequence;
	/* the reported player: their machine, and the absolute index of their
	player datum in the host's player data (DATUM_INDEX_TO_ABSOLUTE_INDEX
	of the game's player index, which every machine's copy shares) */
	unsigned char target_machine;
	unsigned char target_player;
	/* enum delta_report_reason */
	unsigned char reason;
	/* DELTA_WIRE_REPORT_CLIP */
	unsigned char flags;
	/* (kept for its place: a host ignores it, and makes the clip's token
	itself, REPORT_RESULT's; this build sends zeros) */
	unsigned char clip_token[DELTA_WIRE_REPORT_CLIP_TOKEN_SIZE];
};

/* what the host did with a report (REPORT_RESULT) */
struct delta_wire_report_result
{
	/* the REPORT's */
	delta_u32 sequence;
	/* enum delta_report_result */
	unsigned char result;
	/* DELTA_WIRE_REPORT_SEND_CLIP */
	unsigned char flags;
	/* (with DELTA_WIRE_REPORT_SEND_CLIP) the token the host made for the
	clip, which the site takes it by: its report names it. Without the flag,
	or from a host before it, zeros (and no clip goes) */
	unsigned char clip_token[DELTA_WIRE_REPORT_CLIP_TOKEN_SIZE];
};

/* a unit's third and fourth grenade counts (GRENADE_COUNTS) */
struct delta_wire_grenade_count
{
	/* the host's object (its datum index: a client's copy has the same) */
	delta_u32 object;
	/* the third and fourth grenade types' counts, 0 to 127 */
	unsigned char counts[2];
};

struct delta_wire_grenade_counts
{
	int count;
	struct delta_wire_grenade_count entries[DELTA_WIRE_MAXIMUM_GRENADE_COUNTS];
};

/* a unit's shield and health (UNIT_VITALS) */
struct delta_wire_unit_vital
{
	/* the host's object (its datum index: a client's copy has the same) */
	delta_u32 object;
	/* DELTA_WIRE_VITALS_* */
	unsigned char flags;
	/* body and shield vitality, in 16384ths (the game's distributed unit
	states' scale: up to 4) */
	unsigned short body;
	unsigned short shield;
};

struct delta_wire_unit_vitals
{
	/* DELTA_WIRE_UNIT_VITALS_* (others a later build's: ignored) */
	unsigned char flags;
	int count;
	struct delta_wire_unit_vital entries[DELTA_WIRE_MAXIMUM_UNIT_VITALS];
};

/* OBJECT_NAMES's entry flags */
enum
{
	/* the host had an object of this name and has none now (its object is
	NONE): a client's own copy goes, after a tick with the vitals given */
	DELTA_WIRE_NAME_REMOVED = 0x01,
	DELTA_WIRE_NAME_FLAGS = 0x01
};

/* an object's scenario name (OBJECT_NAMES), or a name the host removed */
struct delta_wire_object_name
{
	/* (0xFFFFFFFF for a removed name) */
	delta_u32 object;
	/* the scenario's object name index */
	unsigned short name;
	/* DELTA_WIRE_NAME_* (others a later build's: ignored) */
	unsigned char flags;
	/* a removed name's unit as the host last had it (DELTA_WIRE_VITALS_*,
	and vitality in 16384ths; a full shield and body for one that was not a
	unit); 0 for the others */
	unsigned char vitals_flags;
	unsigned short body;
	unsigned short shield;
};

/* the host's named objects, total in all; this datagram's count of them
from first on */
struct delta_wire_object_names
{
	int total;
	int first;
	int count;
	struct delta_wire_object_name entries[DELTA_WIRE_MAXIMUM_OBJECT_NAMES_ENTRIES];
};

struct delta_wire_badge
{
	/* the BADGE_ASK's */
	unsigned char nonce[DELTA_WIRE_BADGE_NONCE_SIZE];
	/* the certificate's server key's signature of the nonce
	(server_badge.h's proof message) */
	unsigned char signature[DELTA_WIRE_BADGE_SIGNATURE_SIZE];
	/* what the signature is of (DELTA_WIRE_BADGE_PROOF_BOUND) */
	unsigned char proof;
	/* the certificate as the host has it, 0 bytes for none (server_badge.h
	reads it) */
	unsigned short certificate_length;
	unsigned char certificate[DELTA_WIRE_BADGE_CERTIFICATE_SIZE];
};

/* a datagram's header: 1 if it is Delta's (the magic) and its length is the
datagram's; the payload follows at data + DELTA_WIRE_HEADER_SIZE. A header of
another major is still read (to answer it with LEGACY) */
int delta_wire_read_header(const unsigned char *data, int size, struct delta_wire_header *header);
/* a header for a payload of length bytes into data (DELTA_WIRE_HEADER_SIZE) */
void delta_wire_write_header(unsigned char *data, int major, int type, int length, delta_u32 session);

/* a message's payload (the header's length): 1 if it holds the message.
Text that is not printable ASCII is replaced by '?', and a roster's count
is the entries it holds, at most DELTA_WIRE_MAXIMUM_ROSTER_ENTRIES */
int delta_wire_read_hello(const unsigned char *payload, int size, struct delta_wire_hello *hello);
int delta_wire_read_welcome(const unsigned char *payload, int size, struct delta_wire_welcome *welcome);
int delta_wire_read_roster(const unsigned char *payload, int size, struct delta_wire_roster *roster);
int delta_wire_read_profile(const unsigned char *payload, int size, struct delta_wire_profile *profile);
/* (a piece that is not where the serial's table has one: a size over the
cap, an offset off the grid or past the end, a length not the piece's) */
int delta_wire_read_table(const unsigned char *payload, int size, struct delta_wire_table *table);
int delta_wire_read_table_have(const unsigned char *payload, int size, delta_u32 *serial);
/* (a name that is empty or not a plain file name, longer than its field, or
of a Halo PC family without its hash is refused, never mended) */
int delta_wire_read_map(const unsigned char *payload, int size, struct delta_wire_map *map);

/* a whole datagram of the message into data (DELTA_WIRE_MAXIMUM_DATAGRAM
bytes); returns its size, 0 if it does not fit */
int delta_wire_write_hello(unsigned char *data, delta_u32 session, const struct delta_wire_hello *hello);
int delta_wire_write_welcome(unsigned char *data, delta_u32 session, const struct delta_wire_welcome *welcome);
int delta_wire_write_roster(unsigned char *data, delta_u32 session, const struct delta_wire_roster *roster);
int delta_wire_write_profile(unsigned char *data, delta_u32 session, const struct delta_wire_profile *profile);
int delta_wire_write_table(unsigned char *data, delta_u32 session, const struct delta_wire_table *table);
int delta_wire_write_table_have(unsigned char *data, delta_u32 session, delta_u32 serial);
/* (0 for a map delta_wire_read_map would refuse) */
int delta_wire_write_map(unsigned char *data, delta_u32 session, const struct delta_wire_map *map);
/* (a kind, shields or highlight this build does not know, or a percent
past its range, is refused) */
int delta_wire_read_traits(const unsigned char *payload, int size, struct delta_wire_traits *traits);
/* (0 for traits delta_wire_read_traits would refuse) */
int delta_wire_write_traits(unsigned char *data, delta_u32 session, const struct delta_wire_traits *traits);
/* whether traits are ones TRAITS carries (in their ranges, known values) */
int delta_wire_traits_valid(const struct delta_wire_traits *traits);
/* whether a map's name is one MAP carries: 1 to DELTA_WIRE_MAP_NAME_SIZE
characters, each a letter, digit, '_', '-', '.' or ' ', and not "." or
".." or holding ".." */
int delta_wire_map_name_valid(const char *name);
/* LEGACY and BYE: a header alone */
int delta_wire_write_empty(unsigned char *data, int major, int type, delta_u32 session);

/* moderation's messages (both sides must have agreed to moderation). An
action's reason must be printable ASCII (it is signed as sent: one that is
not is refused whole); other text that is not is read as '?'. A binding is
printable ASCII or refused */
int delta_wire_read_mod_challenge(const unsigned char *payload, int size, struct delta_wire_mod_challenge *challenge);
int delta_wire_read_mod_proof(const unsigned char *payload, int size, struct delta_wire_mod_proof *proof);
int delta_wire_read_mod_state(const unsigned char *payload, int size, struct delta_wire_mod_state *state);
int delta_wire_read_mod_action(const unsigned char *payload, int size, struct delta_wire_mod_action *action);
int delta_wire_read_mod_result(const unsigned char *payload, int size, struct delta_wire_mod_result *result);
int delta_wire_read_mod_notice(const unsigned char *payload, int size, struct delta_wire_mod_notice *notice);
int delta_wire_read_mod_bind(const unsigned char *payload, int size, struct delta_wire_mod_bind *bind);
int delta_wire_read_mod_bind_answer(const unsigned char *payload, int size, struct delta_wire_mod_bind_answer *answer);

/* (0 if a field does not fit or is not what the reader takes: an action's
reason not printable, a binding not printable) */
int delta_wire_write_mod_challenge(unsigned char *data, delta_u32 session,
	const struct delta_wire_mod_challenge *challenge);
int delta_wire_write_mod_proof(unsigned char *data, delta_u32 session, const struct delta_wire_mod_proof *proof);
int delta_wire_write_mod_state(unsigned char *data, delta_u32 session, const struct delta_wire_mod_state *state);
int delta_wire_write_mod_action(unsigned char *data, delta_u32 session, const struct delta_wire_mod_action *action);
int delta_wire_write_mod_result(unsigned char *data, delta_u32 session, const struct delta_wire_mod_result *result);
int delta_wire_write_mod_notice(unsigned char *data, delta_u32 session, const struct delta_wire_mod_notice *notice);
int delta_wire_write_mod_bind(unsigned char *data, delta_u32 session, const struct delta_wire_mod_bind *bind);
int delta_wire_write_mod_bind_answer(unsigned char *data, delta_u32 session,
	const struct delta_wire_mod_bind_answer *answer);

/* chat's messages. A text's bytes are read as they came (their length
checked, nothing else): delta_wire_chat_text_valid says whether they may be
shown. A name or text that does not fit its field, an unknown kind or
scope, or an empty line is refused */
int delta_wire_read_chat_config(const unsigned char *payload, int size, struct delta_wire_chat_config *config);
int delta_wire_read_chat_say(const unsigned char *payload, int size, struct delta_wire_chat_say *say);
int delta_wire_read_chat_line(const unsigned char *payload, int size, struct delta_wire_chat_line *line);
int delta_wire_read_chat_refused(const unsigned char *payload, int size, struct delta_wire_chat_refused *refused);
/* (0 for what the reader would refuse) */
int delta_wire_write_chat_config(unsigned char *data, delta_u32 session, const struct delta_wire_chat_config *config);
int delta_wire_write_chat_say(unsigned char *data, delta_u32 session, const struct delta_wire_chat_say *say);
int delta_wire_write_chat_line(unsigned char *data, delta_u32 session, const struct delta_wire_chat_line *line);
int delta_wire_write_chat_refused(unsigned char *data, delta_u32 session,
	const struct delta_wire_chat_refused *refused);
/* team changes' messages. A team other than 0, 1 and DELTA_WIRE_TEAM_OTHER,
or a result this build does not know, is refused */
int delta_wire_read_team_request(const unsigned char *payload, int size, struct delta_wire_team_request *request);
int delta_wire_read_team_result(const unsigned char *payload, int size, struct delta_wire_team_result *result);
/* (0 for what the reader would refuse) */
int delta_wire_write_team_request(unsigned char *data, delta_u32 session,
	const struct delta_wire_team_request *request);
int delta_wire_write_team_result(unsigned char *data, delta_u32 session, const struct delta_wire_team_result *result);
/* a party's tag (DELTA_WIRE_PARTY_TAG_SIZE bytes; a longer payload is read
as far as this build knows) */
int delta_wire_read_party_tag(const unsigned char *payload, int size, unsigned char *tag);
int delta_wire_write_party_tag(unsigned char *data, delta_u32 session, const unsigned char *tag);
/* a match ticket (DELTA_WIRE_MATCH_TICKET_SIZE bytes, read as they are: the
host checks the ticket itself; a longer payload is read as far as this
build knows) */
int delta_wire_read_match_ticket(const unsigned char *payload, int size, unsigned char *ticket);
int delta_wire_write_match_ticket(unsigned char *data, delta_u32 session, const unsigned char *ticket);

/* the scripts' rcon: an empty line or command, one past
DELTA_WIRE_SCRIPT_TEXT_SIZE, a password past DELTA_WIRE_SCRIPT_PASSWORD_SIZE
or with a space, or a byte that is not printable ASCII, is refused; the
reserved bytes are ignored */
int delta_wire_read_script_line(const unsigned char *payload, int size, struct delta_wire_script_line *line);
int delta_wire_read_script_command(const unsigned char *payload, int size, struct delta_wire_script_command *command);
/* (0 for what the reader would refuse) */
int delta_wire_write_script_line(unsigned char *data, delta_u32 session, const struct delta_wire_script_line *line);
int delta_wire_write_script_command(unsigned char *data, delta_u32 session,
	const struct delta_wire_script_command *command);

/* reports: an unknown reason, or unknown flags, are refused; a clip token
without the clip flag is read as zeros */
int delta_wire_read_report(const unsigned char *payload, int size, struct delta_wire_report *report);
int delta_wire_write_report(unsigned char *data, delta_u32 session, const struct delta_wire_report *report);
int delta_wire_read_report_result(const unsigned char *payload, int size, struct delta_wire_report_result *result);
int delta_wire_write_report_result(unsigned char *data, delta_u32 session,
	const struct delta_wire_report_result *result);
/* the host's rules: a version past this build's is read as far as it
knows; a team change or margin past their ranges is refused */
int delta_wire_read_host_rules(const unsigned char *payload, int size, struct delta_wire_host_rules *rules);
int delta_wire_write_host_rules(unsigned char *data, delta_u32 session, const struct delta_wire_host_rules *rules);
/* the lobby's READY: a ready other than 0 or 1 is refused; a state of a
later version is read as far as this build knows, unknown flags ignored,
version 0 or generation 0 refused */
int delta_wire_read_lobby_ready(const unsigned char *payload, int size, struct delta_wire_lobby_ready *ready);
int delta_wire_write_lobby_ready(unsigned char *data, delta_u32 session, const struct delta_wire_lobby_ready *ready);
int delta_wire_read_lobby_state(const unsigned char *payload, int size, struct delta_wire_lobby_state *state);
int delta_wire_write_lobby_state(unsigned char *data, delta_u32 session, const struct delta_wire_lobby_state *state);
/* a player's bit of a LOBBY_STATE (0 past its players) */
int delta_wire_lobby_state_ready(const struct delta_wire_lobby_state *state, int player);
void delta_wire_lobby_state_set(struct delta_wire_lobby_state *state, int player, int ready);
/* votes (docs/delta/peer.md, Votes) */
int delta_wire_read_vote_state(const unsigned char *payload, int size, struct delta_wire_vote_state *state);
int delta_wire_write_vote_state(unsigned char *data, delta_u32 session, const struct delta_wire_vote_state *state);
int delta_wire_read_vote_choice(const unsigned char *payload, int size, struct delta_wire_vote_choice *choice);
int delta_wire_write_vote_choice(unsigned char *data, delta_u32 session, const struct delta_wire_vote_choice *choice);
/* the host's number: 1 to 65535 (0 is refused); a later version is read as
far as this build knows */
int delta_wire_read_host_number(const unsigned char *payload, int size, unsigned *number);
int delta_wire_write_host_number(unsigned char *data, delta_u32 session, unsigned number);
/* voice's messages. VOICE_UP's and VOICE_DOWN's length must be the bytes
that came after their fixed part, exactly (a party's tag aside), and no more
than DELTA_WIRE_VOICE_PACKET_SIZE; a channel or route this build does not
know, a VOICE_DOWN of no frame, a frame said on no channel, or a quality or
proximity past its range is refused. packet is set to the Opus packet's
bytes, in payload */
int delta_wire_read_voice_up(const unsigned char *payload, int size, struct delta_wire_voice_up *up,
	const unsigned char **packet);
int delta_wire_read_voice_down(const unsigned char *payload, int size, struct delta_wire_voice_down *down,
	const unsigned char **packet);
int delta_wire_read_voice_config(const unsigned char *payload, int size, struct delta_wire_voice_config *config);
/* (0 for what the reader would refuse; packet: up's or down's length bytes) */
int delta_wire_write_voice_up(unsigned char *data, delta_u32 session, const struct delta_wire_voice_up *up,
	const unsigned char *packet);
int delta_wire_write_voice_down(unsigned char *data, delta_u32 session, const struct delta_wire_voice_down *down,
	const unsigned char *packet);
int delta_wire_write_voice_config(unsigned char *data, delta_u32 session, const struct delta_wire_voice_config *config);
/* the most bytes a frame may be at a quality (kbps): twice a 20 ms frame's
average share, and 16 more, never past DELTA_WIRE_VOICE_PACKET_SIZE */
int delta_wire_voice_packet_cap(int kbps);
/* GRENADE_COUNTS. A count of entries past what the datagram holds, or a
grenade count past 127, is refused; the reserved bytes are ignored */
int delta_wire_read_grenade_counts(const unsigned char *payload, int size, struct delta_wire_grenade_counts *counts);
/* (0 for what the reader would refuse) */
int delta_wire_write_grenade_counts(unsigned char *data, delta_u32 session, const struct delta_wire_grenade_counts *counts);

/* SHADOWRUN_STATE and SHADOWRUN_REQUEST: the Shadowrun game type's own
bytes (port/linux/game/shadowrun_network.c checks them), 1 to
DELTA_WIRE_MAXIMUM_PAYLOAD of them. The written size, 0 when they do not
fit */
int delta_wire_write_shadowrun(unsigned char *data, int type, delta_u32 session, const unsigned char *bytes, int size);
/* object sync's messages. A count past what the datagram holds, unknown
flags, or names past DELTA_WIRE_MAXIMUM_OBJECT_NAMES are refused */
int delta_wire_read_unit_vitals(const unsigned char *payload, int size, struct delta_wire_unit_vitals *vitals);
int delta_wire_read_object_names(const unsigned char *payload, int size, struct delta_wire_object_names *names);
/* (0 for what the reader would refuse) */
int delta_wire_write_unit_vitals(unsigned char *data, delta_u32 session, const struct delta_wire_unit_vitals *vitals);
int delta_wire_write_object_names(unsigned char *data, delta_u32 session, const struct delta_wire_object_names *names);

/* verified names' messages. A version of 0, a local player past 3, a
certificate's length outside 148 to 168 (but 0, a withdrawal), or a name
of other characters than A-Z a-z 0-9 _ - is refused; a later version is read as far as this
build knows it */
int delta_wire_read_id_challenge(const unsigned char *payload, int size, struct delta_wire_id_challenge *challenge);
int delta_wire_read_id_proof(const unsigned char *payload, int size, struct delta_wire_id_proof *proof);
int delta_wire_read_id_card(const unsigned char *payload, int size, struct delta_wire_id_card *card);
/* (0 for what the reader would refuse) */
int delta_wire_write_id_challenge(unsigned char *data, delta_u32 session,
	const struct delta_wire_id_challenge *challenge);
int delta_wire_write_id_proof(unsigned char *data, delta_u32 session, const struct delta_wire_id_proof *proof);
int delta_wire_write_id_card(unsigned char *data, delta_u32 session, const struct delta_wire_id_card *card);
/* server badges' messages. A certificate longer than its field is refused
(its bytes are not read here: server_badge.c does) */
int delta_wire_read_badge_ask(const unsigned char *payload, int size, unsigned char *nonce);
int delta_wire_read_badge(const unsigned char *payload, int size, struct delta_wire_badge *badge);
/* (0 for what the reader would refuse) */
int delta_wire_write_badge_ask(unsigned char *data, delta_u32 session, const unsigned char *nonce);
int delta_wire_write_badge(unsigned char *data, delta_u32 session, const struct delta_wire_badge *badge);

/* whether length bytes of text are a line to show: valid UTF-8 (shortest
forms, no surrogates, nothing past U+10FFFF), no control characters (C0,
DEL, C1), no bidirectional overrides or isolates (U+202A to U+202E, U+2066
to U+2069), no zero-width characters (U+200B to U+200D, U+2060, U+FEFF),
not blank, and at most maximum_characters characters (0: any). Its
characters, else -1 */
int delta_wire_chat_text_valid(const char *text, int length, int maximum_characters);

/* the bytes a moderator key signs, into message (at least
DELTA_WIRE_MODERATION_MESSAGE_SIZE): a proof, an action (its fields but the
signature), a bind answer; each starts with a label of its own, then the
session's nonce. Their length */
int delta_wire_moderation_proof_message(unsigned char *message, const unsigned char *nonce, const char *binding,
	int binding_length);
int delta_wire_moderation_action_message(unsigned char *message, const unsigned char *nonce,
	const struct delta_wire_mod_action *action);
int delta_wire_moderation_bind_message(unsigned char *message, const unsigned char *nonce, delta_u32 request,
	int accepted, const char *binding, int binding_length);

/* a platform key's 8 bytes, each way (a key of a newer version is read for
the fields this one knows) */
void delta_wire_read_key(const unsigned char *data, struct delta_platform_key *key);
void delta_wire_write_key(unsigned char *data, const struct delta_platform_key *key);

/* the platform policy's defaults for a platform (DELTA_PLATFORM_POLICY in
delta.h) as a key: platform, version, limits and memory class; an unknown
platform's row for one this build does not know */
void delta_platform_policy_default(int platform, struct delta_platform_key *key);
/* the platform policy's co-op column: whether a machine of the platform
plays network co-op (an unknown platform's row for one this build does not
know) */
int delta_platform_policy_coop(int platform);

/* A token bucket: up to burst messages at once, refilled rate a second.
1 if a message may be taken now (and takes it). Times in milliseconds,
wrapping */
struct delta_rate
{
	delta_u32 tokens_milli;
	delta_u32 time;
	int started;
};
int delta_rate_take(struct delta_rate *rate, delta_u32 now, int rate_per_second, int burst);

#endif
