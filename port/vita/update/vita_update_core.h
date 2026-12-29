/*
VITA_UPDATE_CORE.H

The Vita app's self-updater, the part with no Vita in it (vita_update_core.c):
the release feed read, the signed list of an update's files checked, the files
downloaded into a slot on the card and checked, and which slot the app starts.
host/vita_update.c gives it the Vita's files and network; tests/update_test.c
builds it on a PC. docs/vita-updater.md has the formats and the recovery table.

How an update is kept safe:

- The installed app's files (the VPK's eboot.bin and the rest) are never
  written. An update's files go into one of two slots, <slot folder>/a or /b,
  whichever the app is not running from. When the app starts, the installed
  eboot.bin reads the journal and, when a slot holds a newer version, starts
  that slot's eboot.bin in its place (vita_update_boot:
  _vita_update_boot_chain). The slot folder is in the app's own folder, the
  only place the system starts a program from.
- Every name this unit hands to the port lies in the update folder or the
  slot folder (update_path builds them all, from a fixed list of names and a
  list's file names of letters, digits, '.', '_' and '-'). It has no way to
  name the maps, the made levels or the saves.
- An update holds every program of the app (eboot.bin, and the other games'
  halo2.bin and halo3.bin) and its data files, and a slot is whole only with
  them all. A file of the update that the card already has - in the other
  slot by the journal's SHA-256, or in the installed app, which is only ever
  read (installed_size, installed_open: a name, never a path) - is copied
  into the slot and checked against the list, not downloaded.
- The journal is two files written in turn, each with a sequence number and a
  sum: a write cut off by a power loss leaves the other one, so the journal is
  always the state before or after a step, never between.
- A slot is used only after every file in it matched the list's size and
  SHA-256, and the list matched its Ed25519 signature by a key the app is built
  with (the game's update_signature.c). The step from "downloaded" to "this is
  the version that starts" is one journal write.
- A new version is on trial until it says it started well
  (vita_update_boot_ok). After two starts that never said so, the installed
  eboot.bin goes back to the version before and never offers that build again
  by itself.

- The saves are never written, moved or deleted. One step reads them: when
  an update's list says the new version changes a save format ("save_format"
  higher than the running version's), the saves folder is copied whole to a
  dated folder beside it (saves-backup-YYYYMMDD-b<old build>, never one that
  exists) and the copy checked, before the slot is made the one that starts.
  A copy that cannot be made leaves the update not installed. The port makes
  the copy (saves_backup); this unit only names it.

Only integers and strings cross to the port.
*/

#ifndef VITA_UPDATE_CORE_H
#define VITA_UPDATE_CORE_H

/* what this updater understands: a list asking for more ("minimum_updater")
is not installed by it */
#define VITA_UPDATE_UPDATER_VERSION 1

#define VITA_UPDATE_MAXIMUM_FILES 12
#define VITA_UPDATE_NAME_SIZE 48
#define VITA_UPDATE_ASSET_SIZE 96
#define VITA_UPDATE_VERSION_SIZE 48
#define VITA_UPDATE_TAG_SIZE 64
#define VITA_UPDATE_SHA256_SIZE 65
#define VITA_UPDATE_URL_SIZE 1024
#define VITA_UPDATE_PATH_SIZE 256

/* the release's assets: the list and its signature (128 hex digits) */
#define VITA_UPDATE_LIST_NAME "warthog-vita-update.json"
#define VITA_UPDATE_LIST_FORMAT "warthog-vita-update 1"
#define VITA_UPDATE_LIST_MAXIMUM (16 * 1024)
/* the file every list must have: the program a slot starts */
#define VITA_UPDATE_PROGRAM "eboot.bin"

/* ---------- the port */

struct vita_update_request
{
	const char *url;
	/* If-None-Match, or NULL */
	const char *etag;
	/* the first byte asked for (Range), 0 for the whole */
	unsigned long long offset;
	/* the answer's body, a piece at a time, for a 200 or a 206: 0 stops */
	int (*body)(void *context, const unsigned char *data, unsigned long size);
	void *context;
};

struct vita_update_reply
{
	int status;
	char etag[160];
	/* seconds the server asks to wait (Retry-After), or 0 */
	long retry_after;
	/* when the rate limit ends (X-RateLimit-Reset, seconds since 1970), or 0 */
	long long limit_reset;
	/* requests left in this window (X-RateLimit-Remaining), or -1 */
	long limit_remaining;
};

enum
{
	_vita_update_open_read,
	_vita_update_open_write,
	_vita_update_open_append,
};

struct vita_update_port
{
	/* the update folder (the journal, the feed's notes, the offer) and the
	slot folder (the slots a and b), without a closing slash: every path
	below starts with one of them */
	const char *root;
	const char *slot_root;
	void *(*open)(const char *path, int mode);
	long (*read)(void *file, void *buffer, unsigned long size);
	long (*write)(void *file, const void *data, unsigned long size);
	/* closed, and for a written file its bytes on the card: 1 when so */
	int (*close)(void *file);
	/* a file's size, -1 when there is none */
	long long (*size)(const char *path);
	int (*remove)(const char *path);
	/* (never onto a file that exists) */
	int (*rename)(const char *from, const char *to);
	int (*make_folder)(const char *path);
	/* each file's name in a folder */
	void (*list)(const char *folder, void (*each)(void *context, const char *name), void *context);
	/* the card's free bytes, -1 if it can't say */
	long long (*free_space)(void);
	/* seconds since 1970, 0 if the clock is not set */
	long long (*unix_seconds)(void);
	/* one request: 1 when an answer came (reply), 0 when none did */
	int (*fetch)(const struct vita_update_request *request, struct vita_update_reply *reply);
	void (*log)(const char *line);
	/* the saves folder copied whole into a new folder of this name beside
	it, and the copy checked against the saves: 1 when done; 2 when a folder
	of that name exists (nothing is written); 0 when it could not be made
	(why: a plain line), with nothing of the copy left. NULL: no saves here */
	int (*saves_backup)(const char *folder, char *why, int why_size);
	/* (tests) called at named steps: a test ends the run there */
	void (*test_point)(const char *name);
	/* a file of the installed app's by its name in the app (no folder), for
	reading alone: its size, -1 when the app has none of that name; and the
	file opened, for read and close. NULL: nothing of the installed app is
	read */
	long long (*installed_size)(const char *name);
	void *(*installed_open)(const char *name);
};

struct vita_update_settings
{
	/* the release list's address, laid out as GitHub's API:
	https://api.github.com */
	const char *api;
	/* owner/name */
	const char *repository;
	/* where a release's files are, NULL or empty for the usual place
	(vita_update_downloads) */
	const char *downloads;
	/* which releases are taken (_vita_update_channel_*): a channel takes its
	own and the steadier ones' */
	int channel;
	/* this app: its title ID and build number */
	const char *title_id;
	unsigned long build;
	/* (tests) http:// addresses taken; else https:// only */
	int plain_http;
};

/* the channels, steadiest first. A release's channel is its tag's ending:
vita-b13 (stable), vita-b14-beta, vita-b15-nightly; the number after the
last 'b' is its build. Beta and nightly releases are prereleases on GitHub */
enum
{
	_vita_update_channel_stable,
	_vita_update_channel_beta,
	_vita_update_channel_nightly,
	NUMBER_OF_VITA_UPDATE_CHANNELS
};

/* ---------- the list of an update's files */

struct vita_update_file
{
	char name[VITA_UPDATE_NAME_SIZE];
	char asset[VITA_UPDATE_ASSET_SIZE];
	unsigned long long size;
	char sha256[VITA_UPDATE_SHA256_SIZE];
};

struct vita_update_list
{
	char version[VITA_UPDATE_VERSION_SIZE];
	char tag[VITA_UPDATE_TAG_SIZE];
	char title_id[16];
	unsigned long build;
	int minimum_updater;
	/* the channel the list says it is (_vita_update_channel_*) */
	int channel;
	/* the save format the version writes, 0 when the list does not say */
	int save_format;
	int file_count;
	struct vita_update_file files[VITA_UPDATE_MAXIMUM_FILES];
};

/* the list in text (size bytes): 1, else 0 and why in error. Its signature
is not checked here (vita_update_list_signed) */
int vita_update_list_parse(const char *text, unsigned long size, struct vita_update_list *list, char *error,
	int error_size);
/* whether signature (the .sig's text) is the list's bytes signed by a key
this app is built with; 0 and why when not, or when the app has no key */
int vita_update_list_signed(const char *text, unsigned long size, const char *signature, unsigned long signature_size,
	char *error, int error_size);
/* whether name may be a file of a list: letters, digits, '.', '_', '-',
no leading '.', nothing that names a folder */
int vita_update_name_valid(const char *name);

/* ---------- the release feed */

struct vita_update_release
{
	char tag[VITA_UPDATE_TAG_SIZE];
	/* the list asset's id, which changes when it is uploaded again */
	char list_id[24];
	int prerelease;
	/* by its tag: its channel, and its build (0 when the tag names none) */
	int channel;
	unsigned long build;
};

/* in the feed's answer (one release, or an array of them): of the releases
that are published, have the list among their assets and are of channel or a
steadier one (a stable one never a prerelease), the one of the highest build;
1 when there is one. The one answer decides: no list is fetched to choose */
int vita_update_feed_release(const char *text, unsigned long size, int channel, struct vita_update_release *release);
/* a tag's channel and build into release */
void vita_update_tag_read(struct vita_update_release *release);

/* ---------- checking, downloading */

enum
{
	/* nothing newer */
	_vita_update_latest,
	/* a newer version is offered (version, build) */
	_vita_update_newer,
	/* no answer: the Vita is offline, or the server is */
	_vita_update_unreachable,
	/* the server said to slow down: nothing is asked before wait_until */
	_vita_update_wait,
	/* the list or a file did not match: nothing of it is used */
	_vita_update_refused,
	/* the update needs a newer updater: install the VPK */
	_vita_update_needs_install,
	/* this build has no key to check updates with */
	_vita_update_no_key,
	_vita_update_no_space,
	/* the download stopped part way; the next try goes on from there */
	_vita_update_interrupted,
	/* downloaded and checked: it starts at the next launch */
	_vita_update_ready,
	/* the card could not be written */
	_vita_update_card,
	NUMBER_OF_VITA_UPDATE_RESULTS
};

struct vita_update_result
{
	int result;
	char version[VITA_UPDATE_VERSION_SIZE];
	unsigned long build;
	/* (_vita_update_wait) seconds since 1970 */
	long long wait_until;
	/* (_vita_update_no_space) */
	unsigned long long needed, free_bytes;
	/* how many requests this call made */
	int requests;
	/* (a download) how many of the update's files were copied from what the
	card already had */
	int reused;
	/* a plain line for the screen and the log */
	char line[200];
};

/* one look at the feed: one request, plus the list and its signature when
the release is one not seen before. manual: the player asked (a build that
was declined, or one that failed its trial, is offered again) */
int vita_update_check(const struct vita_update_port *port, const struct vita_update_settings *settings, int manual,
	struct vita_update_result *result);

/* the offer the last check kept, read from the card and its signature
checked again: _vita_update_newer when it is still one for this build */
int vita_update_offer(const struct vita_update_port *port, const struct vita_update_settings *settings, int manual,
	struct vita_update_result *result);

/* the player said no to the offer: it is not asked about again at a start */
void vita_update_decline(const struct vita_update_port *port, const struct vita_update_settings *settings);

/* the offer's files put into the slot the app is not running from and
checked: one the card already has (the other slot's or the installed app's,
the same bytes by the list's SHA-256) is copied, the others are downloaded
(a download cut off before goes on from where it stopped); progress told as
it goes (0 from it stops). _vita_update_ready when the slot is whole: it is
started at the next launch */
typedef int (*vita_update_progress)(void *context, unsigned long long done, unsigned long long total);
int vita_update_download(const struct vita_update_port *port, const struct vita_update_settings *settings,
	vita_update_progress progress, void *context, struct vita_update_result *result);

/* ---------- starting */

enum
{
	/* go on as this program */
	_vita_update_boot_continue,
	/* start the program at path in this one's place */
	_vita_update_boot_chain,
};

struct vita_update_boot
{
	int action;
	char path[VITA_UPDATE_PATH_SIZE];
	/* this program is a slot's (its files are in folder), not the installed one */
	int from_slot;
	char folder[VITA_UPDATE_PATH_SIZE];
	/* a version went back to the one before at this start: say so */
	int rolled_back;
	unsigned long rolled_back_build;
	/* the first start of this build (after an update or an install) */
	int first_start;
	/* the saves were copied at this start, before a version that changes
	their format (backup: the folder's name, beside the saves) */
	int backup_made;
	/* that copy could not be made, and the update was not installed
	(backup_why: a plain line) */
	int backup_failed;
	/* the newest such copy's folder (also said when a version is put back) */
	char backup[VITA_UPDATE_NAME_SIZE];
	char backup_why[160];
};

/* at the app's start, before anything else: a downloaded slot checked and
made the one that starts (the saves copied first when it changes their
format from save_format, this program's, or the running slot's), a version
on trial counted or put back, and what this program does next */
void vita_update_boot(const struct vita_update_port *port, unsigned long build, int save_format,
	struct vita_update_boot *boot);
/* the program started well (it reached its menus): a version on trial is
kept. 1 when this was a trial's end */
int vita_update_boot_ok(const struct vita_update_port *port, unsigned long build);
/* the slot's program could not be started (vita_update_boot's chain): the
installed one goes on, and the slot's trial is counted as failed */
void vita_update_chain_failed(const struct vita_update_port *port);

/* what the journal says, for the log and the tests: 1 when there is one */
int vita_update_describe(const struct vita_update_port *port, char *text, int size);

/* where a release's files are: downloads, else GitHub's place for the
repository, or the API's own address for another server */
void vita_update_downloads(const struct vita_update_settings *settings, char *url, int size);

const char *vita_update_result_name(int result);

#endif
