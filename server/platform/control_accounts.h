/*
CONTROL_ACCOUNTS.H

Delta Control's accounts as bytes (server/docs/moderation.md): one login for
each person who runs a server with its owner, a name and a password (its
Argon2id hash kept, as the control API's tokens are), a role, an optional
TOTP second factor (RFC 6238: SHA-1, 30 seconds, 6 digits, as every
authenticator app reads an otpauth:// link), and an optional moderator key
(the person's game, bound to the account over Delta Peer). Invitations: a
code good once, for a while, that makes an account of a role (or sets a
new password for one). And the backoff that slows guessing one account's
password. No files, sockets or threads here, so the tests run all of it;
server_control.c keeps control_accounts.txt and serves the pages.

The file's lines (control_accounts.txt in the data folder, readable by its
owner alone):
  v1 account <name> <id> <role> <kib> <passes> <salt> <hash> <totp secret|->
     <totp last step> <moderator key|-> <created>
(the TOTP secret sealed, "s" and its nonce, tag and sealed bytes, while a
key is set for it: control_account_totp_key; older files' in clear are
still read, and sealed when the file is written again)
  v1 invite <id> <role> <code hash> <expires> <account|-> <made by>
  v1 require_2fa <0|1>
(each on one line; hex for the bytes, seconds since 1970 for the times).
*/

#ifndef CONTROL_ACCOUNTS_H
#define CONTROL_ACCOUNTS_H

#include "control_protocol.h"
#include "control_roles.h"

#include <stddef.h>
#include <stdint.h>

enum
{
	CONTROL_ACCOUNT_NAME_SIZE = 32,
	CONTROL_PASSWORD_MINIMUM = 8,
	CONTROL_PASSWORD_MAXIMUM = 128,
	CONTROL_TOTP_SECRET_BYTES = 20,
	/* base32, unpadded: 32 characters for 20 bytes */
	CONTROL_TOTP_SECRET_TEXT = 32,
	CONTROL_TOTP_STEP = 30,
	CONTROL_TOTP_DIGITS = 6,
	/* an invitation's and the first owner's setup code: random bytes, in
	hex after a prefix of four characters ("inv_", "set_") */
	CONTROL_CODE_BYTES = 16,
	CONTROL_CODE_TEXT = 4 + 2 * CONTROL_CODE_BYTES,
	/* an account's recovery codes (made as its second factor is turned on,
	each good once in a code's place): how many, their random bytes, their
	text ("xxxx-xxxx-xxxx", hex), and what the file keeps of each (a hash) */
	CONTROL_RECOVERY_CODES = 8,
	CONTROL_RECOVERY_BYTES = 6,
	CONTROL_RECOVERY_TEXT = 14,
	CONTROL_RECOVERY_HASH_BYTES = 16,
	/* an invitation is good this long */
	CONTROL_INVITE_SECONDS = 48 * 60 * 60,
	/* a line of the file, at most, with its end */
	CONTROL_ACCOUNT_LINE = 512,

	/* one account's wrong passwords or codes from one source: this many in
	a row ... */
	CONTROL_ACCOUNT_FAILURES = 5,
	/* ... lock it for that source this long, doubled for each further one,
	up to the most ... */
	CONTROL_ACCOUNT_LOCK_SECONDS = 60,
	CONTROL_ACCOUNT_LOCK_MAXIMUM = 60 * 60,
	/* ... and forgotten after this long with none */
	CONTROL_ACCOUNT_DECAY_SECONDS = 15 * 60,
	/* the sources one account's backoff keeps apart, at most */
	CONTROL_BACKOFF_SOURCES = 8,
};

struct control_account
{
	char name[CONTROL_ACCOUNT_NAME_SIZE];
	char id[CONTROL_ID_LENGTH + 1];
	int role;
	uint32_t kib;
	uint32_t passes;
	uint8_t salt[CONTROL_SALT_BYTES];
	uint8_t hash[CONTROL_HASH_BYTES];
	int has_totp;
	uint8_t totp_secret[CONTROL_TOTP_SECRET_BYTES];
	/* the last TOTP step taken (a code is good once) */
	int64_t totp_last_step;
	/* (read from the file in clear: it is sealed when written again) */
	int totp_clear;
	int has_key;
	uint8_t key[CONTROL_KEY_BYTES];
	int64_t created;
	/* the recovery codes left (their hashes) */
	int recovery_count;
	uint8_t recovery[CONTROL_RECOVERY_CODES][CONTROL_RECOVERY_HASH_BYTES];
};

struct control_invite
{
	char id[CONTROL_ID_LENGTH + 1];
	int role;
	uint8_t code_hash[32];
	int64_t expires;
	/* a new password for this account (a reset), or empty: a new account */
	char account[CONTROL_ACCOUNT_NAME_SIZE];
	char made_by[CONTROL_ACCOUNT_NAME_SIZE];
};

/* whether text may name an account: 1 to 31 of a-z, 0-9, _ . - (lowercase),
beginning with a letter or digit */
int control_account_name_valid(const char *text);
/* whether a password is one the server takes: CONTROL_PASSWORD_MINIMUM to
_MAXIMUM printable ASCII characters (spaces too), not all one character.
1, else 0 and why */
int control_password_acceptable(const char *password, const char **reason);

/* an account for a password: its name, id (random bytes, in hex), role,
salt, and the password's Argon2id hash. 1, else 0 (no memory) */
int control_account_make(const char *name, const uint8_t id_bytes[CONTROL_ID_LENGTH / 2], int role,
	const char *password, const uint8_t salt[CONTROL_SALT_BYTES], uint32_t kib, uint32_t passes,
	int64_t created, struct control_account *account);
/* a new password for an account (a new salt) */
int control_account_set_password(struct control_account *account, const char *password,
	const uint8_t salt[CONTROL_SALT_BYTES], uint32_t kib, uint32_t passes);
/* whether a password is the account's (constant time): 1, 0, -1 no memory */
int control_account_check(const struct control_account *account, const char *password);

/* the key the accounts' TOTP secrets are sealed with in the file (its
lines below), or NULL: none, and they are written in clear (and a sealed
one is not read). The server's, from a file of its own beside the accounts
(server_control.c) */
enum
{
	CONTROL_TOTP_KEY_BYTES = 32,
	/* a sealed secret: "s", then its nonce, tag and bytes in hex */
	CONTROL_TOTP_SEALED_TEXT = 1 + 2 * (24 + 16 + CONTROL_TOTP_SECRET_BYTES),
};
void control_account_totp_key(const uint8_t *key);

/* the file's lines: an account, an invitation, the setting; parse: 1 if the
line is one, else 0 */
int control_account_line(const struct control_account *account, char *out, size_t size);
int control_account_parse(const char *line, struct control_account *account);
int control_invite_line(const struct control_invite *invite, char *out, size_t size);
int control_invite_parse(const char *line, struct control_invite *invite);
/* "v1 require_2fa 1": 1 and the value, else 0 */
int control_require_2fa_parse(const char *line, int *value);

/* an account's recovery codes made anew from random bytes: their text out
(shown once), their hashes kept */
void control_recovery_make(struct control_account *account,
	const uint8_t random[CONTROL_RECOVERY_CODES][CONTROL_RECOVERY_BYTES],
	char codes[CONTROL_RECOVERY_CODES][CONTROL_RECOVERY_TEXT + 1]);
/* a recovery code as it was typed (any case, with or without its dashes or
spaces): 1 and it is spent if it is one of the account's, else 0 */
int control_recovery_take(struct control_account *account, const char *text);
/* an account's recovery codes as the file's line, "v1 recovery <id>
<hash>...": its length, 0 with none left, -1 if it does not fit */
int control_recovery_line(const struct control_account *account, char *out, size_t size);
/* that line read: 1 with the account's id (CONTROL_ID_LENGTH + 1 bytes),
the hashes and their count, else 0 */
int control_recovery_parse(const char *line, char *id, uint8_t hashes[CONTROL_RECOVERY_CODES][CONTROL_RECOVERY_HASH_BYTES],
	int *count);

/* a code from random bytes: prefix ("inv_", "set_") and hex; its hash (the
file keeps only that); whether text is a code's form */
void control_code_text(const char *prefix, const uint8_t bytes[CONTROL_CODE_BYTES], char *text, size_t size);
void control_code_hash(const char *code, uint8_t hash[32]);
int control_code_valid(const char *prefix, const char *text);

/* ---------- TOTP (RFC 6238 over RFC 4226's HOTP, HMAC-SHA-1 from Mbed TLS) */

/* the code for a step (time / CONTROL_TOTP_STEP) as text: 1, else 0 */
int control_totp_code(const uint8_t secret[CONTROL_TOTP_SECRET_BYTES], int64_t step,
	char code[CONTROL_TOTP_DIGITS + 1]);
/* whether a code is right at time now (unix seconds), a step either side,
and newer than *last_step (each code once): 1 and *last_step moved on,
else 0 */
int control_totp_check(const uint8_t secret[CONTROL_TOTP_SECRET_BYTES], const char *code, int64_t now,
	int64_t *last_step);
/* a secret as base32 (RFC 4648, no padding) */
void control_base32(const uint8_t *bytes, size_t count, char *text, size_t size);
/* the otpauth:// link an authenticator app takes: label "<issuer>:<name>" */
int control_totp_uri(const uint8_t secret[CONTROL_TOTP_SECRET_BYTES], const char *issuer, const char *name,
	char *out, size_t size);

/* ---------- one account's wrong passwords

Kept apart for each source (a keyed hash of the address the server sees):
someone guessing from one place locks that place out of the account, never
the account's owner from another. */

struct control_account_backoff
{
	struct
	{
		int used;
		uint8_t source[16];
		int failures;
		int64_t last_failure;
		int64_t locked_until;
	} sources[CONTROL_BACKOFF_SOURCES];
};

/* whether the account may be tried from a source now (seconds); if not, how
long until */
int control_backoff_allowed(const struct control_account_backoff *backoff, const uint8_t source[16], int64_t now,
	int64_t *retry_after);
void control_backoff_failed(struct control_account_backoff *backoff, const uint8_t source[16], int64_t now);
/* a right password from a source: its count forgotten */
void control_backoff_succeeded(struct control_account_backoff *backoff, const uint8_t source[16]);
/* every source's count forgotten (a password set again) */
void control_backoff_clear(struct control_account_backoff *backoff);
/* whether some source is locked out of the account now */
int control_backoff_locked(const struct control_account_backoff *backoff, int64_t now);

#endif
