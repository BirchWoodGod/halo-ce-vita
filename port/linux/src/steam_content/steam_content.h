/*
STEAM_CONTENT.H

Chupathingy's own Steam content client: Halo: MCC's (app 976730) Workshop
items fetched straight from Steam's content network, on every platform,
with no Steam client or steamcmd. Plain C types only across this boundary.

Sign-in is by QR code, scanned with the Steam mobile app (or its link
opened in the app on the same phone), or, for a player with no way to
scan, by account name and password with Steam Guard's code. The password
is encrypted with Steam's own key (GetPasswordRSAPublicKey) before it is
sent, goes nowhere but Steam, and is wiped from memory once encrypted:
never logged, never written. The sign-in gives a refresh token, kept in the
game's data folder (owner-only permissions, never logged) with the
account's name, a LoginID made at random once per install, and the Steam
persona name to show; the token itself goes in the system's secret store
where there is one (sc_secret.c; the program's own on Android), else in
that file (never on Android: store_required). Sign out deletes both and
revokes the token at Steam.

The LoginID: Steam keeps one session per account, public address and
LoginID. The Steam client makes its LoginID from the computer's private
address, so another program on the same computer doing the same would
replace the player's running Steam session. Ours is random, never zero and
never taken from an address, and goes in every logon.

A download (steam_content_get_item): log on to a Steam CM over a TLS
WebSocket, ask for the item's manifest id (GetPublishedFileDetails'
hcontent_file), the manifest's request code, the depot's decryption key
and the content servers; then fetch the manifest (filenames decrypted),
and each file's chunks (AES, then LZMA or Zstandard, SHA-1 checked) from
the content servers, a few at a time, retried on another server when one
fails (a server that keeps failing rests a while; each chunk is tried for
about five minutes, the wait between tries growing). Files already whole (their SHA-1 matches) are kept, so a stopped
download resumes. The item lands in <library>/steamapps/workshop/content/
976730/<id>/, the same layout as Steam's, so the game's Workshop code
reads it in place (steam_workshop.c).

All network work is on the client's own threads; these calls only take
a lock, copy and return.

Errors are one or two words for the player (steam_content_error_text);
the reason goes to the log (debug.txt). The Steam name and SteamID are
for showing on this computer only: never logged and never sent anywhere
but Steam.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#ifndef STEAM_CONTENT_H
#define STEAM_CONTENT_H

enum
{
	STEAM_CONTENT_APP = 976730,
	STEAM_CONTENT_PERSONA_SIZE = 64,
	STEAM_CONTENT_QR_SIZE = 256,
	STEAM_CONTENT_PATH_SIZE = 512,
	/* how long a QR sign-in waits for the scan */
	STEAM_CONTENT_SIGN_IN_TIMEOUT = 5 * 60 * 1000,
	/* chunks fetched at once */
	STEAM_CONTENT_WORKERS = 4,
	/* a depot download's parts (steam_content_get_depot): how many, and each's length */
	STEAM_CONTENT_MAXIMUM_PARTS = 8,
	STEAM_CONTENT_PART_SIZE = 96,
	STEAM_CONTENT_INSTALL_SIZE = 128,
};

/* the player's words for what went wrong */
enum
{
	STEAM_CONTENT_OK = 0,
	/* the depot key (or the manifest) was refused: the account doesn't own MCC */
	STEAM_CONTENT_NOT_OWNED,
	/* no sign-in, or Steam refused the stored one */
	STEAM_CONTENT_SIGN_IN,
	/* Steam couldn't be reached */
	STEAM_CONTENT_OFFLINE,
	/* anything else (why: the log) */
	STEAM_CONTENT_FAILED,
	STEAM_CONTENT_CANCELLED,
	/* the item, or one of its files, is over the size limit (steam_content_host) */
	STEAM_CONTENT_TOO_LARGE,
	/* not enough free space on the disk for it */
	STEAM_CONTENT_DISK_FULL,
	/* Steam's content servers kept failing (they had answered: not offline) */
	STEAM_CONTENT_SERVERS,
	/* a password sign-in: Steam refused the name or password */
	STEAM_CONTENT_WRONG_PASSWORD,
	/* a password sign-in: Steam refused the Steam Guard code (asked again) */
	STEAM_CONTENT_WRONG_CODE,
	/* a password sign-in: too many tries, Steam wants a wait */
	STEAM_CONTENT_TOO_MANY,
};

/* the size limits when the program gives none: an item's files together, and one file */
#define STEAM_CONTENT_DEFAULT_ITEM_LIMIT (8ull * 1024 * 1024 * 1024)
#define STEAM_CONTENT_DEFAULT_FILE_LIMIT (4ull * 1024 * 1024 * 1024)

/* the QR sign-in */
enum
{
	STEAM_CONTENT_QR_IDLE = 0,
	/* asking Steam for a QR */
	STEAM_CONTENT_QR_STARTING,
	/* the QR's text is ready to draw: waiting for the scan */
	STEAM_CONTENT_QR_WAITING,
	/* the phone has seen it: waiting for the player to approve */
	STEAM_CONTENT_QR_SCANNED,
	STEAM_CONTENT_QR_DONE,
	STEAM_CONTENT_QR_FAILED,
	/* a password sign-in waits for Steam Guard's code
	(steam_content_sign_in_code_kind says which) */
	STEAM_CONTENT_QR_CODE,
};

/* the Steam Guard code a password sign-in asks for */
enum
{
	STEAM_CONTENT_CODE_NONE = 0,
	/* the code the Steam app's Steam Guard shows */
	STEAM_CONTENT_CODE_APP,
	/* the code Steam emailed */
	STEAM_CONTENT_CODE_EMAIL,
};

/* a download */
enum
{
	STEAM_CONTENT_ITEM_NONE = 0,
	STEAM_CONTENT_ITEM_QUEUED,
	STEAM_CONTENT_ITEM_DOWNLOADING,
	STEAM_CONTENT_ITEM_INSTALLED,
	STEAM_CONTENT_ITEM_FAILED,
};

struct steam_content_progress
{
	int state;
	/* STEAM_CONTENT_* when FAILED */
	int error;
	/* the item's files' bytes: written (or found whole) and all */
	unsigned long long done;
	unsigned long long total;
	/* DOWNLOADING: a chunk has failed more than once and is being tried
	again (with a growing wait, on other content servers) */
	int retrying;
};

/* ---------- the program's side (set before anything else) */

struct steam_content_host
{
	/* the folder the sign-in file lives in (the game's data folder) */
	char data_folder[STEAM_CONTENT_PATH_SIZE];
	/* the program's lock around Mbed TLS (posix_browser_lock), or NULL */
	void (*tls_lock)(void);
	void (*tls_unlock)(void);
	/* the certificate authorities (an mbedtls_x509_crt *), or NULL for
	the system's bundle (/etc/ssl/cert.pem and the usual places) */
	void *(*certificates)(void);
	/* debug.txt */
	void (*log)(const char *format, ...);
	/* 1: the token only in the sign-in file, never the system's secret store (tests) */
	int file_only;
	/* the program's own secret store, where the system's is reached only
	through the program (Android: a key in the Android Keystore, through
	Java): its name for the player, and the token put, got (1 when found)
	and deleted, as sc_secret.c's. Any thread calls them, one at a time.
	NULL where the system's store is called directly (sc_secret.c) */
	const char *secret_store_name;
	int (*secret_put)(const char *account, const char *token);
	int (*secret_get)(const char *account, char *token, int size);
	void (*secret_delete)(const char *account);
	/* 1: the token is never written in the sign-in file: a sign-in the
	secret store won't take isn't kept (Android, whose data folder is
	shared storage) */
	int store_required;
	/* the largest item (its files together) and file a download takes, in
	bytes; 0 for STEAM_CONTENT_DEFAULT_ITEM_LIMIT and _FILE_LIMIT */
	unsigned long long item_limit;
	unsigned long long file_limit;
	/* the disk space a download leaves free, in bytes: one that would take
	more fails as STEAM_CONTENT_DISK_FULL before it starts; 0 for 64 MB */
	unsigned long long keep_free;
};

void steam_content_init(const struct steam_content_host *host);

/* ---------- the interface */

/* a sign-in is stored: 1, with the Steam persona name to show (may be "" until the first logon) */
int steam_content_linked(char *persona, int size);

/* a QR sign-in started (one at a time; any previous one ends) */
void steam_content_sign_in_qr(void);
/* where it stands (STEAM_CONTENT_QR_*), with the QR's text to draw while
WAITING or SCANNED (it can change: draw it each time), and the error when FAILED */
int steam_content_sign_in_poll(char *qr_text, int size, int *error);
/* the QR screen closed */
void steam_content_sign_in_cancel(void);
/* a sign-in with the account's name and password started in the QR's place
(one at a time; any previous one ends), polled with steam_content_sign_in_poll:
STARTING, then CODE while Steam Guard wants a code, SCANNED while it
waits for an approval in the Steam app or an email, DONE or FAILED
(STEAM_CONTENT_WRONG_PASSWORD, _TOO_MANY, OFFLINE...). The password is
copied and the copy wiped as soon as it is encrypted; the caller wipes its own */
void steam_content_sign_in_password(const char *account, const char *password);
/* while CODE: the code Steam Guard asks for (STEAM_CONTENT_CODE_*) */
int steam_content_sign_in_code_kind(void);
/* while CODE: Steam Guard's code sent. A wrong one: CODE again, error
STEAM_CONTENT_WRONG_CODE */
void steam_content_sign_in_code(const char *code);

/* the item downloaded into library/steamapps/workshop/content/976730/<id>/
(queued: one item at a time, all on one logon while they keep coming; its
progress through steam_content_progress).
0 when not signed in or the id or folder is bad */
int steam_content_get_item(unsigned long long id, const char *library);
/* an MCC title's files: a depot of MCC (app 976730; Steam gives its key
only to an account that owns it), its manifest id from the app's info
(the public branch), only the files under one of parts (path prefixes
inside the depot, "halo2/h2_maps_win64_dx11/"; part_count 0: all of it).
Put together in library/steamapps/downloading/976730/<depot>/, then each
file moved into library/steamapps/common/<install>/ (MCC's install folder
name) once all are whole; a file already whole there is left as it is,
and nothing else there is touched. Queued with the items; its progress
and cancel by STEAM_CONTENT_DEPOT_ID(depot). 0 when not signed in or an
argument is bad */
#define STEAM_CONTENT_DEPOT_BIT 0x8000000000000000ull
#define STEAM_CONTENT_DEPOT_ID(depot) (STEAM_CONTENT_DEPOT_BIT | (unsigned long long)(depot))
int steam_content_get_depot(unsigned depot, const char *const *parts, int part_count, const char *library,
	const char *install);
/* where a depot's files go (steam_content_get_depot_placed and
steam_content_check_depot): the files under each of parts (path prefixes
inside the depot, each ending in '/') into the folder of the same index in
targets (a whole path), the part's own path left off:
"halo2/h2_maps_win64_dx11/shared.map" into <target>/shared.map. keep, when
given, says which of those files are wanted (by their name inside the
depot; 0 leaves one out). Nothing else in the targets is touched */
struct steam_content_place
{
	const char *const *parts;
	const char *const *targets;
	int count;
	int (*keep)(const char *name);
};
/* a depot of MCC put together as steam_content_get_depot's are, its files
then moved into place's targets in place of MCC's install folder; queued
with the items, its progress and cancel by STEAM_CONTENT_DEPOT_ID(depot) */
int steam_content_get_depot_placed(unsigned depot, const struct steam_content_place *place, const char *library);
/* a depot looked at, nothing downloaded: Steam asked for its key (given
only to an account that owns it) and its manifest. Its progress by
STEAM_CONTENT_CHECK_ID(depot): INSTALLED, with total the bytes of the files
place wants and done those of them already in their targets at their size;
or FAILED (STEAM_CONTENT_NOT_OWNED: the account doesn't own it) */
#define STEAM_CONTENT_CHECK_BIT 0x4000000000000000ull
#define STEAM_CONTENT_CHECK_ID(depot) (STEAM_CONTENT_DEPOT_BIT | STEAM_CONTENT_CHECK_BIT | (unsigned long long)(depot))
int steam_content_check_depot(unsigned depot, const struct steam_content_place *place, const char *library);
/* an item's (or a depot's) progress: 1 if known this run */
int steam_content_progress(unsigned long long id, struct steam_content_progress *progress);
/* stop the item's download (or take it off the queue); files kept for a resume */
void steam_content_cancel(unsigned long long id);
/* minutes until Steam is asked for a logon again, after it refused one
(too many in a while); 0 when not waiting. Items asked for meanwhile fail
with no logon of their own */
int steam_content_logon_rest(void);
/* 0 when the stored token is linked but only in the private file (no
secret store took it), so the program can say so; 1 otherwise */
int steam_content_store_secure(void);
/* stop everything, forget the sign-in (the file and the stored token
deleted, LoginID with them) and revoke the token at Steam (in the background) */
void steam_content_sign_out(void);
/* the threads told to stop and waited for (the game closing) */
void steam_content_shutdown(void);

/* "Not owned", "Sign in", "Offline", "Steam busy", "Failed", "Cancelled",
"Wrong password", "Wrong code", "Too many tries"; "" for OK */
const char *steam_content_error_text(int error);

/* ---------- the pieces, for the tests */

/* the player's word for a Steam EResult at a step of the download */
enum
{
	STEAM_CONTENT_STEP_CONNECT = 0,
	STEAM_CONTENT_STEP_LOGON,
	STEAM_CONTENT_STEP_DEPOT_KEY,
	STEAM_CONTENT_STEP_MANIFEST,
	STEAM_CONTENT_STEP_CHUNK,
};
int steam_content_error_from_result(int step, int eresult);

#endif
