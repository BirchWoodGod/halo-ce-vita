/*
IDENTITY.H

Delta's device identity (docs/delta/link.md, "Device identity" and "Devices"):
this copy's device key, the site's device certificates (CDEV) for it under an
issuer certificate (CISS) the identity root keys vouch for
(identity_key.h), the revocation list (CREV), the requests a device signs,
and when to enroll, refresh and get a token (browser.c's thread does the
asking).

No SDL and no game here, so it builds anywhere. Every binary
form is read and written byte by byte, little-endian, so big-endian hosts
read them the same. Times are Unix seconds.
*/

#ifndef IDENTITY_H
#define IDENTITY_H

enum
{
	IDENTITY_SEED_SIZE = 32,
	IDENTITY_KEY_SIZE = 32,
	IDENTITY_SIGNATURE_SIZE = 64,
	IDENTITY_ID_SIZE = 16,
	IDENTITY_KEY_ID_SIZE = 8,
	IDENTITY_NONCE_SIZE = 16,
	IDENTITY_ISSUER_SIZE = 112,
	/* a nameplate grant (CPLT): 40 bytes signed, and the signature */
	IDENTITY_NAMEPLATE_HEADER = 40,
	IDENTITY_NAMEPLATE_SIZE = IDENTITY_NAMEPLATE_HEADER + 64,
	/* the most grants a certificate answer carries (a title each) */
	IDENTITY_NAMEPLATES_MOST = 4,
	/* an account grant (CGRT): 48 bytes signed, and the signature; the most an answer carries */
	IDENTITY_GRANT_HEADER = 48,
	IDENTITY_GRANT_SIZE = IDENTITY_GRANT_HEADER + 64,
	IDENTITY_GRANTS_MOST = 8,
	IDENTITY_DEVICE_HEADER = 84,
	IDENTITY_HANDLE_MOST = 20,
	IDENTITY_DEVICE_MOST = IDENTITY_DEVICE_HEADER + IDENTITY_HANDLE_MOST + IDENTITY_SIGNATURE_SIZE,
	IDENTITY_REVOKED_HEADER = 32,
	IDENTITY_REVOKED_MOST = 4096,
	/* a token: opaque, at most 200 characters, and its NUL */
	IDENTITY_TOKEN_SIZE = 201,
	/* the site's host a device signature names (its audience) */
	IDENTITY_AUDIENCE_MOST = 253,
	/* (the longest signed message: the enroll's, with the longest audience) */
	IDENTITY_MESSAGE_MOST = 384,
	/* the time a check allows a clock to be off by */
	IDENTITY_GRACE = 600,
};

/* the Delta client this build signs in as (docs/delta/clients.md): sent
with Quick Connect's start and the player key's enroll. "chupathingy" is
Chupathingy's own builds; a fork registers its own at the site's
/delta/clients and builds with -DIDENTITY_CLIENT_ID='"its-id"'. Printable
ASCII, no quotes. A fork also needs a device key of its own: change the save
root's folder (save_folder_default) or the key's file name
(delta_device.key, browser.c). The site keeps a device key with the app it
first signed in through, so a fork that finds Chupathingy's key is refused
(409 other_client) */
#ifndef IDENTITY_CLIENT_ID
#define IDENTITY_CLIENT_ID "chupathingy"
#endif

/* a certificate's flags and capabilities */
enum
{
	IDENTITY_FLAG_LEGACY = 0x01,
	IDENTITY_FLAG_CONSOLE = 0x02,
	IDENTITY_CAN_PLAY = 0x01,
	IDENTITY_CAN_STATS = 0x02,
	IDENTITY_CAN_PROFILE = 0x04,
	IDENTITY_CAN_MODERATE = 0x08,
	IDENTITY_CAN_SOCIAL = 0x10,
	/* approve another device's code, revoke another device (stage B) */
	IDENTITY_CAN_DEVICES = 0x20,
};

/* the capabilities field's top byte: account marks, facts the issuing
network vouches for about the account (docs/delta/link.md, "Device
identity": account marks). A mark grants nothing, and counts only from a certificate this copy
checked, of its own network (the card's other_network clear), while its
player shows by their verified name. Unknown marks are ignored */
#define IDENTITY_CAPABILITY_BITS 0x00FFFFFFUL
#define IDENTITY_MARK_BITS 0xFF000000UL
enum
{
	/* a developer of the network's project: a red flame on the helmet
	(port/linux/game/developer_flames.c) */
	IDENTITY_MARK_DEVELOPER = 0x01000000,
	/* a tester of the network's project: a blue flame */
	IDENTITY_MARK_TESTER = 0x02000000,
	/* the network's project lead: a white flame */
	IDENTITY_MARK_OWNER = 0x04000000,
};

/* sign-in by code (Quick Connect): the code's characters (as a console's
Link Profile code), and the text the device shows, ABCD-EFGH and a NUL */
enum
{
	IDENTITY_CODE_LENGTH = 8,
	IDENTITY_CODE_TEXT = IDENTITY_CODE_LENGTH + 2,
	/* a poll token: 64 hex digits and a NUL */
	IDENTITY_POLL_TOKEN_SIZE = 65,
};

/* why a certificate or list is not one to trust (0: it is) */
enum
{
	IDENTITY_OK = 0,
	IDENTITY_MALFORMED,
	IDENTITY_NOT_ROOT_SIGNED,
	IDENTITY_WEAK_KEY,
	IDENTITY_NOT_YET,
	IDENTITY_EXPIRED,
	IDENTITY_OTHER_ISSUER,
	IDENTITY_NOT_ISSUER_SIGNED,
	IDENTITY_OUTSIDE_ISSUER,
	IDENTITY_REVOKED,
	IDENTITY_NOT_MINE,
	/* (a proof in a game: a certificate without play, and a signature that
	isn't the device's) */
	IDENTITY_CANNOT_PLAY,
	IDENTITY_NOT_DEVICE_SIGNED,
};

struct identity_issuer
{
	unsigned long valid_from, valid_until;
	unsigned char public_key[IDENTITY_KEY_SIZE];
	unsigned char key_id[IDENTITY_KEY_ID_SIZE];
};

struct identity_device
{
	int platform, flags;
	unsigned long issued, expires, capabilities;
	unsigned char serial[8];
	unsigned char issuer[IDENTITY_KEY_ID_SIZE];
	unsigned char account[IDENTITY_ID_SIZE];
	unsigned char public_key[IDENTITY_KEY_SIZE];
	unsigned char device_id[IDENTITY_ID_SIZE];
	char handle[IDENTITY_HANDLE_MOST + 1];
	/* (the signed part's size: the bytes before the signature) */
	int body_size;
};

/* a nameplate grant (CPLT, docs/delta/link.md, "Nameplates"): the plate the
issuing network gives an account in a title, display data alone */
struct identity_nameplate
{
	int title, plate;
	unsigned long issued, expires;
	unsigned char issuer[IDENTITY_KEY_ID_SIZE];
	unsigned char account[IDENTITY_ID_SIZE];
};

/* an account grant (CGRT): what staff gave an account in a title (its
unlock bits), or the account's own roles (title 0) */
struct identity_grant
{
	int title;
	unsigned long issued, expires, unlocks, roles;
	unsigned char issuer[IDENTITY_KEY_ID_SIZE];
	unsigned char account[IDENTITY_ID_SIZE];
};

struct identity_revoked
{
	unsigned long serial, issued, next_update;
	unsigned char issuer[IDENTITY_KEY_ID_SIZE];
	int count;
	/* (the sorted device IDs, inside the parsed data) */
	const unsigned char *ids;
	int body_size;
};

/* ---------- keys and signatures (Ed25519, RFC 8032, with Monocypher) */

void identity_sha256(const void *data, int size, unsigned char *digest);
void identity_public(const unsigned char *seed, unsigned char *public_key);
void identity_sign(const unsigned char *seed, const void *message, int size, unsigned char *signature);
/* the key's signature of the message, and the key not one of small order */
int identity_verify(const unsigned char *public_key, const void *message, int size, const unsigned char *signature);
/* the first 16 bytes of SHA-256("chupathingy device id\n" + key) */
void identity_device_id(const unsigned char *public_key, unsigned char *id);
/* an issuer's: the first 8 bytes of SHA-256(key) */
void identity_key_id(const unsigned char *public_key, unsigned char *id);

/* ---------- the certificates and the list: parsed (1, or 0 for one that
is malformed), then checked (IDENTITY_OK, or why not) */

int identity_parse_issuer(const unsigned char *data, int size, struct identity_issuer *issuer);
/* signed by one of the root keys (count of them; an all-zero one is none)
and in date */
int identity_check_issuer(const unsigned char *data, int size, const unsigned char (*roots)[IDENTITY_KEY_SIZE],
	int root_count, unsigned long now, struct identity_issuer *issuer);
/* whether an issuer certificate is well-formed and signed by that one root
key (not all zero), whatever its dates: which network it belongs to
(networks.c) */
int identity_issuer_signed_by(const unsigned char *data, int size, const unsigned char *root);
/* whether a public key is of small order (never one to trust) */
int identity_key_weak(const unsigned char *public_key);
int identity_parse_device(const unsigned char *data, int size, struct identity_device *device);
/* signed by that (checked) issuer, issued in its time and in date */
int identity_check_device(const unsigned char *data, int size, const struct identity_issuer *issuer,
	unsigned long now, struct identity_device *device);
/* a nameplate grant: well-formed (1), then signed by that (checked) issuer,
issued in its time and in date (IDENTITY_OK) */
int identity_parse_nameplate(const unsigned char *data, int size, struct identity_nameplate *nameplate);
int identity_check_nameplate(const unsigned char *data, int size, const struct identity_issuer *issuer,
	unsigned long now, struct identity_nameplate *nameplate);
/* an account grant: well-formed (1), then signed by that (checked) issuer,
issued in its time and in date (IDENTITY_OK) */
int identity_parse_grant(const unsigned char *data, int size, struct identity_grant *grant);
int identity_check_grant(const unsigned char *data, int size, const struct identity_issuer *issuer,
	unsigned long now, struct identity_grant *grant);
/* an account grant another machine sent with its issuer's certificate (a
joiner's, to its host): the issuer signed by one of the root keys and in
date, the grant signed by that issuer, in date, for the title and naming the
account the player proved (IDENTITY_OK); IDENTITY_NOT_MINE for another
title's or account's. A grant is never taken on the sender's word */
int identity_check_account_grant(const unsigned char *grant_data, const unsigned char *issuer_data,
	const unsigned char (*roots)[IDENTITY_KEY_SIZE], int root_count, unsigned long now, int title,
	const unsigned char *account, struct identity_grant *grant);
int identity_parse_revoked(const unsigned char *data, int size, struct identity_revoked *revoked);
int identity_check_revoked(const unsigned char *data, int size, const struct identity_issuer *issuer,
	struct identity_revoked *revoked);
int identity_is_revoked(const struct identity_revoked *revoked, const unsigned char *device_id);
/* whether a revocation list may be taken given its issuer's check
(identity_check_issuer's answer): IDENTITY_OK always; IDENTITY_EXPIRED only
for the list this copy kept (saved 1), taken while its issuer was good,
never for one fetched; anything else never */
int identity_revoked_issuer_usable(int issuer_check, int saved);

/* this copy's own certificate and its issuer's, as the site answered: the
issuer checked against the root keys when any is not all zero (else only
well-formed: the keys aren't made yet), the device certificate signed by
the issuer, naming this device's key, and in date */
int identity_accept(const unsigned char *certificate, int certificate_size, const unsigned char *issuer_data,
	int issuer_size, const unsigned char (*roots)[IDENTITY_KEY_SIZE], int root_count,
	const unsigned char *own_key, unsigned long now, struct identity_device *device);

/* ---------- what a device signs: its label, the audience (a byte of
length, then the site's host), then the fields. The message's size in out
(IDENTITY_MESSAGE_MOST bytes), or -1 for an audience that isn't one */

int identity_enroll_message(const char *audience, const unsigned char *nonce, const unsigned char *copy_id,
	const unsigned char *public_key, unsigned char *out);
int identity_refresh_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	unsigned char *out);
int identity_token_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	unsigned char *out);
/* Quick Connect's: its start (the device's key), its answer to an approval
(yes or no, for the profile it showed), and signing out */
int identity_start_message(const char *audience, const unsigned char *nonce, const unsigned char *public_key,
	unsigned char *out);
int identity_confirm_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	int accept, const char *handle, unsigned char *out);
int identity_signout_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	unsigned char *out);
/* the code a device shows (ABCD-EFGH) for its key and the site's code
nonce: IDENTITY_CODE_TEXT bytes into code */
void identity_device_code(const unsigned char *public_key, const unsigned char *code_nonce, char *code);
/* a code another device approves (Link a device): a device's or console's
(8 characters) or an older copy's Link Profile code (6), as typed; its
characters without the dash into code (IDENTITY_CODE_LENGTH + 1): 1, or 0
for one that isn't */
int identity_approval_code(const char *typed, char *code);
/* the audience of a site's address (network.browser_url): its host,
lowercase, without the scheme, port or path; 1 to 253 of a-z 0-9 . -.
Its length, or 0 when the address has none */
int identity_audience(const char *url, char *audience, int size);
/* bytes wiped so the compiler can't leave them (seeds, tokens, signatures) */
void identity_wipe(void *data, int size);

/* ---------- text */

void identity_hex(const unsigned char *bytes, int size, char *text);
/* text's 2 * size lowercase or uppercase hex digits into bytes: 1, or 0 */
int identity_unhex(const char *text, int length, unsigned char *bytes, int size);
/* a JSON object's top-level member name: its string value into out (cut
to size - 1), or a literal's text (true, 3600); its length, or -1 when it
has none */
int identity_json_member(const char *json, const char *name, char *out, int size);
int identity_json_true(const char *json, const char *name);

/* the requests' bodies: their length, or -1 when out is too small */
int identity_enroll_body(char *out, int size, const char *player_key_hex, const unsigned char *public_key,
	const char *nonce_hex, const unsigned char *signature, const char *platform, const char *build);
int identity_signed_body(char *out, int size, const unsigned char *device_id, const char *nonce_hex,
	const unsigned char *signature);
int identity_start_body(char *out, int size, const unsigned char *public_key, const char *nonce_hex,
	const unsigned char *signature, const char *platform, const char *build, const char *name);
int identity_confirm_body(char *out, int size, const char *poll_token, const unsigned char *device_id,
	const char *nonce_hex, const unsigned char *signature, int accept);
/* an answer's parts: 1, or 0 for an answer without them */
int identity_nonce_answer(const char *json, char *nonce_hex, unsigned char *nonce);
int identity_certificate_answer(const char *json, unsigned char *certificate, int *certificate_size,
	unsigned char *issuer, int *issuer_size);
int identity_token_answer(const char *json, char *token, int size, unsigned long *lifetime);
/* /v1/identity/device/start's: the code nonce (16 bytes), the poll token,
how often to poll and how long the code lives (seconds) */
int identity_start_answer(const char *json, unsigned char *code_nonce, char *poll_token, unsigned long *interval,
	unsigned long *lifetime);

/* ---------- when to ask (browser.c's thread keeps the state) */

enum
{
	IDENTITY_STEP_NONE = 0,
	IDENTITY_STEP_ENROLL,
	IDENTITY_STEP_REFRESH,
};

/* what an answer from the identity paths means */
enum
{
	IDENTITY_ANSWER_OK = 0,
	/* no answer, or refused for now: tried again after a growing wait (a
	minute, to an hour) */
	IDENTITY_ANSWER_RETRY,
	/* an older site, which doesn't speak identity: an hour */
	IDENTITY_ANSWER_LATER,
	/* busy, or not issuing yet (503): ten minutes, to an hour */
	IDENTITY_ANSWER_BUSY,
	/* a locked account, too many devices: a day, and given up for this run
	after IDENTITY_DAY_TRIES */
	IDENTITY_ANSWER_DAY,
	/* a copy the site hasn't seen yet: again after the player's next
	confirmed game or report (identity_confirmed), or within an hour */
	IDENTITY_ANSWER_UNKNOWN_COPY,
	/* the device key is another copy's: a new device key, once */
	IDENTITY_ANSWER_NEW_KEY,
	/* the site doesn't know the device: enroll again */
	IDENTITY_ANSWER_ENROLL,
	/* revoked or signed out: the certificate dropped, and signed out (no key
	either) until it signs in again by code */
	IDENTITY_ANSWER_OFF,
};

enum
{
	IDENTITY_LATER = 3600,
	IDENTITY_RETRY_FIRST = 60,
	IDENTITY_BUSY_FIRST = 600,
	IDENTITY_DAY = 86400,
	IDENTITY_DAY_TRIES = 3,
	/* a token is asked for again this long before it runs out */
	IDENTITY_TOKEN_MARGIN = 300,
};

struct identity_state
{
	/* (a certificate, maybe expired: it refreshes, never enrolls again) */
	int has_certificate;
	unsigned long issued, expires, refresh_at;
	int off;
	int must_enroll;
	/* nothing asked of the identity paths before this */
	unsigned long wait_until;
	int failures, busy_failures, day_tries;
	/* (a new device key made once this run for another copy's) */
	int new_key_made;
	/* (an unknown copy, waiting for a confirmed game or report) */
	int waiting_for_game;
	char token[IDENTITY_TOKEN_SIZE];
	unsigned long token_until;
	/* tokens not sent before this (a site that wants the key) */
	unsigned long tokens_off_until;
	/* signed out by its player (stage B): nothing goes to the site as the
	account, the key neither, until it signs in again by code */
	int signed_out;
};

/* the step due now (the player key's file there or not) */
int identity_due(const struct identity_state *state, int has_player_key, unsigned long now);
/* a certificate taken (identity_accept's device; an expired saved one too),
refreshed refresh_after seconds from now (the site's answer; 0: at half
its life) */
void identity_have_certificate(struct identity_state *state, const struct identity_device *device,
	unsigned long refresh_after, unsigned long now);
/* the saved certificate taken at start: refreshed now when it was issued
over an hour ago, so the account's grants, plates and marks given since
(they ride with each certificate) are in this run, not days later */
void identity_saved_certificate_taken(struct identity_state *state, unsigned long now);
/* how an identity path answered (status 0: none), and the state updated */
int identity_answered(struct identity_state *state, int status, const char *response, unsigned long now);
/* a token to send now, copied to token: 1; 0 to send the key */
int identity_token(const struct identity_state *state, unsigned long now, char *token, int size);
/* whether to ask for a token now (a certificate, and no token in date) */
int identity_token_due(const struct identity_state *state, unsigned long now);
void identity_set_token(struct identity_state *state, const char *token, unsigned long lifetime, unsigned long now);
/* what to do after a request sent with the token was answered status */
enum
{
	/* the answer stands: never sent again (the site may have acted on it) */
	IDENTITY_SENT_DONE = 0,
	/* a 401 for the token, which is dropped: a new token, and again with it
	once (the answer returned when there is none) */
	IDENTITY_SENT_NEW_TOKEN,
	/* the same for a token the site calls "unknown": with no new token to
	be had, the site may not speak identity, and the key goes */
	IDENTITY_SENT_UNKNOWN_TOKEN,
};
int identity_token_sent(struct identity_state *state, int status, const char *response, unsigned long now);

/* whether a request may go with the player key now (stage C): only with no
certificate and not signed out, or to a site that doesn't speak identity */
int identity_key_allowed(const struct identity_state *state, unsigned long now);
/* a game or report of the player's confirmed: an unknown copy asks again soon */
void identity_confirmed(struct identity_state *state, unsigned long now);

/* ---------- proofs in games (Delta Peer's identity capability; docs/delta/peer.md,
"Verified names") */

enum
{
	/* a player's name: their handle (the Delta Tag) in the capitals they
	picked, 3 to 20 of A-Z a-z 0-9 _ - */
	IDENTITY_TAG_LEAST = 3,
	IDENTITY_TAG_MOST = IDENTITY_HANDLE_MOST,
	/* the host's nonce, its binding (its invite's first 32 hex digits, or
	none on a LAN) and the local players a machine proves */
	IDENTITY_PROOF_NONCE_SIZE = 32,
	IDENTITY_BINDING_MOST = 64,
	IDENTITY_LOCAL_PLAYERS = 4,
	/* label (24), nonce, binding's length and it, machine, local player,
	serial, flags, time, the name's length and it */
	IDENTITY_PROOF_MESSAGE_MOST = 24 + IDENTITY_PROOF_NONCE_SIZE + 1 + IDENTITY_BINDING_MOST + 1 + 1 + 8 + 1 + 4 + 1 +
		IDENTITY_TAG_MOST,
	/* how old a proof may be (seconds, by the checker's clock, past
	IDENTITY_GRACE either way): when its host takes it, and when another
	player checks the card the host relays (a client proves again every
	IDENTITY_PROOF_RENEW seconds, so its card never gets that old) */
	IDENTITY_PROOF_HOST_AGE = 600,
	IDENTITY_PROOF_CARD_AGE = 1800,
	IDENTITY_PROOF_RENEW = 900,
	/* a name's look-alike key: at most this many bytes, and its end */
	IDENTITY_LOOKALIKE_MOST = 64,
};

/* whether text (length bytes) is a name: a handle's characters in any
capitals */
int identity_tag_valid(const char *tag, int length);
/* whether a name is the handle in its owner's capitals (the only name that
shows: "Milenko" for milenko) */
int identity_tag_is_handle(const char *tag, const char *handle);
/* what a device signs to prove a local player in a game: "delta identity
proof v1\n", the nonce its host challenged this machine's session with,
the binding's length and it, the machine and the local player, the
certificate's serial, the flags (DELTA_WIRE_IDENTITY_BOUND), the time (4,
little-endian), the name's length and it. Its size, or -1 for a field out
of its range */
int identity_proof_message(const unsigned char *nonce, const char *binding, int binding_length, int machine_index,
	int local_player, const unsigned char *serial, int flags, unsigned long time, const char *tag, int tag_length,
	unsigned char *out);
/* whether a proof signed at time is fresh at now: no more than age
seconds old, nor from the future (IDENTITY_GRACE either way) */
int identity_proof_fresh(unsigned long time, unsigned long now, unsigned long age);
/* a name's look-alike key (UTF-8 in, lowercase a-z and digits out, into
out of IDENTITY_LOOKALIKE_MOST + 1): digits and signs read as the letters
they look like (0 o, 1 i, 3 e, 4 a, 5 s, 7 t, 8 b, @ a, $ s, ! i, | i;
2, 6 and 9 stay digits), full-width digits and letters as the plain ones,
accented Latin letters (Latin-1 and Latin Extended-A) as their base letters, Cyrillic and Greek look-alikes as Latin,
everything else dropped, then rn read as m, vv as w and l as i; the site's
(puma's lookalike_key) is the same. Its length */
int identity_lookalike_key(const char *name, char *out);
/* an unverified player's game name as shown while verified names carry the
Delta mark (UCS-2, as the game's names: length letters at most, into out of
size): every @ taken out (and its full-width and small forms, and the
copyright sign, the circled a's and the enclosing circle that read as one),
wherever it is (a handle's sign), and every combining mark and Hangul
filler, then any spaces, invisible marks, dots, Deltas and
triangles left at the front (" @Name", ".@Name", "\u00B7@Name", "\u0394Name"
and "\u25B2 Name" all show "Name"). Its length (0: nothing left) */
int identity_unverified_name(const unsigned short *name, int length, unsigned short *out, int size);
/* whether a game name (UTF-8) reads as a verified player's handle: its
look-alike key, as written and with every @ dropped (the way it shows),
is the handle's, or that of the handle cut to cut letters, as a linked
profile's game name is (0: no cut) */
int identity_impersonates(const char *name, const char *handle, int cut);
/* a Halo profile's delta_account.txt (its first line, as read): 0 a guest
("guest"), 2 that account (32 hex digits, into account), 1 the copy's
own account. A byte order mark and spaces and line ends around it are left
out. A line that is neither is the copy's own account for the copy owner's
Halo profile (owner: the first local player's), a guest for any other */
int identity_account_choice(const char *line, int owner, unsigned char *account);
/* a proof checked as a host or another player checks it: the issuer
certificate signed by one of the root keys and in date, the device
certificate by it and in date, play among its capabilities, its device not
on the list (revoked may be NULL: none known), and the message's signature
the device key's. IDENTITY_OK and the certificate in device, or why not */
int identity_check_proof(const unsigned char *issuer, int issuer_size, const unsigned char *certificate,
	int certificate_size, const unsigned char (*roots)[IDENTITY_KEY_SIZE], int root_count,
	const struct identity_revoked *revoked, unsigned long now, const unsigned char *message, int message_size,
	const unsigned char *signature, struct identity_device *device);

#endif
