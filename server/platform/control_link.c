/*
CONTROL_LINK.C

Delta Control's link to the Chupathingy site, stats.chupathingy.org (server_link.h; docs/delta/control.md,
Delta Control). Off until the server's owner links it (sv_link), and off
for good with HALO_DEDICATED_LINK=false.

Linking: the server makes an Ed25519 key and a secret, tells the site the
key's public half and the secret (HTTPS, the site's certificate checked),
and is given a code; the owner enters the code on the site, signed in, and
confirms; the server, asking every 3 seconds, learns it is linked and keeps
its credential (delta_link.key in the data folder, readable by its owner
alone). From then on a thread of its own asks the site every few seconds
(POST /v1/control/poll, signed with the key, its time and a nonce never
used again), with the server's state and the answers to the commands it
ran; the site answers (with a MAC of the secret over the request's nonce)
the commands its accounts sent and, when it changed, the role list. The
server dials out: no port is opened, and it works behind any router.

The site's word is checked here and again by the main thread: a command is
one of those the link takes (control_link_protocol.c), from a handle the
role list has, run with that role's permissions (server_commands.c), never
above HALO_DEDICATED_LINK_ROLE (admin unless set: the site's owner role is
taken as admin), and audited. sv_unlink deletes the credential at once,
whatever the site says; the site unlinking is heard on the next poll.

Requests go through posix_browser.c (one at a time across the program's
threads), so polls are short: one every few seconds, no long poll.
*/

#include "control_link_protocol.h"
#include "control_protocol.h"
#include "control_roles.h"
#include "../../port/linux/host/server_roles.h"
#include "../../port/linux/host/server_link.h"
#include "../../port/linux/host/server_bans.h"
#include "../../port/linux/host/server_reports.h"

#include "monocypher.h"
#include "monocypher-ed25519.h"

/* (the files and random bytes, on Linux and Windows) */
#include "../../port/linux/host/server_host.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
/* (the Windows server's C runtime has the mode bits, not the macro) */
#ifndef S_ISREG
#define S_ISREG(mode) (((mode) & _S_IFMT) == _S_IFREG)
#endif

/* the platform layer's (xbox_files.c, posix_browser.c, the game's log):
plain types */
const char *platform_data_root(void);
int posix_browser_request(const char *url, const char *body, const char *content_type, char *response,
	int response_size, char *error, int error_size);
void platform_log(const char *format, ...);

/* ---------- constants */

enum
{
	/* a code's state asked for this often while the owner enters it (several
	servers linked at once from one address stay under the site's limit) */
	STATUS_SECONDS = 5,
	/* the poll's room: an answer, and the status sent */
	ANSWER_SIZE = 512 * 1024,
	STATUS_SIZE = 24 * 1024,
	/* the commands waiting for the main thread, and the results waiting to
	be sent, at most */
	MAXIMUM_PENDING = 16,
	RESULT_SIZE = 1024,
	/* signed_request's: the body would be past CONTROL_LINK_BODY_MOST */
	REQUEST_TOO_BIG = -2,
	/* polls after a failure: this long at first, doubled up to the most */
	RETRY_SECONDS = 5,
	RETRY_MAXIMUM = 120,
};

enum
{
	LINK_OFF,
	/* asking the site for a code, or waiting for the owner to enter it */
	LINK_STARTING,
	LINK_WAITING,
	LINK_LINKED,
};

#define LINK_FILE "delta_link.key"
#define ROLES_FILE "delta_roles.cache"
#define BADGE_FILE "server_badge.cert"
#define SHARED_BANS_FILE "shared_bans.cache"

enum
{
	/* the role cache is written again at least this often while the site
	answers (its time heard, for the expiry after a restart) */
	ROLES_CACHE_SECONDS = 10 * 60,
	ROLES_CACHE_SIZE = 96 * 1024,
	/* a badge's certificate at most (server_badge.h's
	SERVER_BADGE_MAXIMUM_SIZE), and its file; the file looked at again
	this often */
	BADGE_SIZE = 143,
	BADGE_FILE_SIZE = 4096,
	BADGE_CHECK_SECONDS = 5,
	SHARED_BANS_CACHE_SIZE = 512 * 1024,
	/* the reports and shared bans a poll carries */
	EXTRAS_SIZE = 256 * 1024,
};

/* ---------- globals */

static pthread_mutex_t link_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t link_wake = PTHREAD_COND_INITIALIZER;

static struct
{
	int started;
	/* HALO_DEDICATED_LINK=false */
	int disabled;
	int state;
	char url[256];
	int cap;
	/* the credential */
	char server_id[CONTROL_LINK_SERVER_ID_SIZE];
	char owner[CONTROL_LINK_HANDLE_SIZE];
	uint8_t seed[CONTROL_LINK_SEED_BYTES];
	uint8_t secret[CONTROL_LINK_SECRET_BYTES];
	/* one more each time the credential is made or let go: an answer to a
	request made with an older one is not taken */
	uint64_t credential_epoch;
	/* linking: the code, its poll token, until when; the server's name */
	char code[CONTROL_LINK_CODE_SIZE];
	char token[CONTROL_LINK_TOKEN_SIZE];
	int64_t code_until;
	char server_name[32];
	char version[32];
	/* an unlink asked for (the thread tells the site, with the credential it
	keeps for that) */
	int unlink_pending;
	char unlink_server_id[CONTROL_LINK_SERVER_ID_SIZE];
	uint8_t unlink_seed[CONTROL_LINK_SEED_BYTES];
	/* the site last answered right, and what went wrong last */
	int64_t heard;
	char problem[160];
	uint64_t roles_version;
	/* the site's role list: where it stands (SERVER_SITE_ROLES_*), when the
	site last confirmed it, the hours it holds without the site, when the
	cache was last written, and the list itself (for the cache, and to tell
	what a new one takes away) */
	int roles_state;
	int64_t roles_heard;
	int roles_hours;
	int64_t roles_written;
	struct control_link_poll roles;
	/* the commands for the main thread */
	struct control_link_command commands[MAXIMUM_PENDING];
	int command_count;
	/* the bans the site may still send now */
	struct control_link_ban_budget ban_budget;
	/* their answers, for the next poll */
	struct
	{
		uint64_t id;
		int ok;
		char output[RESULT_SIZE];
	} results[MAXIMUM_PENDING];
	int result_count;
	char status[STATUS_SIZE];
	/* the badge's certificate (server_badge.cert): when its file was last
	looked at, as it was then, and its bytes (badge_size 0: none) */
	int64_t badge_checked;
	int64_t badge_modified;
	int64_t badge_file_size;
	int badge_exists;
	int badge_size;
	uint8_t badge[BADGE_SIZE];
	/* its certificate names another key than the link's (relinked since it
	was issued) */
	int badge_other_key;
	/* what the game made of it (server_link_set_badge_check) */
	int badge_check;
	char badge_tier[16];
	char badge_label[32];
	unsigned int badge_expires;
	/* matchmaking: the site's latest reservation, cancel and acknowledged
	result, for the main thread (server_link_take_match); and the match the
	game took, whose tickets server_link_check_ticket checks */
	int match_news;
	struct control_link_match match_heard;
	char match_cancel[CONTROL_LINK_MATCH_ID_SIZE];
	char match_done[CONTROL_LINK_MATCH_ID_SIZE];
	int has_match_taken;
	struct control_link_match match_taken;
	/* the site's clock less this server's when the reservation came (its
	"now"; 0 when the site didn't say): tickets are checked by the site's
	time, so a server whose clock is off still takes them */
	long long match_heard_offset;
	long long match_offset;
	/* a donated server's network's latest word, for the main thread
	(server_link_take_donate) */
	int donate_news;
	struct control_link_donate donate_heard;
} link_state;

/* ---------- private code */

static int64_t now_seconds(void)
{
	return (int64_t)time(NULL);
}

static int random_bytes(void *buffer, size_t size)
{
	return host_random_bytes(buffer, size);
}

static void data_file(const char *name, char *path, size_t size)
{
	const char *root = platform_data_root();

	snprintf(path, size, "%s/%s", root && root[0] ? root : ".", name);
}

static void link_path(char *path, size_t size)
{
	data_file(LINK_FILE, path, size);
}

static int hex_parse(const char *text, uint8_t *bytes, size_t count)
{
	size_t index;

	if (strlen(text) != 2 * count)
		return 0;
	for (index = 0; index < count; index++)
	{
		unsigned int value;

		if (sscanf(text + 2 * index, "%2x", &value) != 1 || !strchr("0123456789abcdef", text[2 * index]) ||
			!strchr("0123456789abcdef", text[2 * index + 1]))
		{
			return 0;
		}
		bytes[index] = (uint8_t)value;
	}
	return 1;
}

/* the credential file: "v1 <server id> <seed> <secret> <owner>" */
static int load_credential(void)
{
	char path[1024];
	char line[512];
	char server_id[CONTROL_LINK_SERVER_ID_SIZE], seed[80], secret[80], owner[CONTROL_LINK_HANDLE_SIZE];
	FILE *file;
	int ok = 0;

	link_path(path, sizeof(path));
	file = fopen(path, "r");
	if (!file)
		return 0;
	while (fgets(line, sizeof(line), file))
	{
		if (line[0] == '#')
			continue;
		owner[0] = 0;
		if (sscanf(line, "v1 %63s %79s %79s %31s", server_id, seed, secret, owner) >= 3 &&
			hex_parse(seed, link_state.seed, sizeof(link_state.seed)) &&
			hex_parse(secret, link_state.secret, sizeof(link_state.secret)))
		{
			snprintf(link_state.server_id, sizeof(link_state.server_id), "%s", server_id);
			snprintf(link_state.owner, sizeof(link_state.owner), "%s", owner);
			ok = 1;
		}
		break;
	}
	crypto_wipe(line, sizeof(line));
	crypto_wipe(seed, sizeof(seed));
	crypto_wipe(secret, sizeof(secret));
	fclose(file);
	return ok;
}

static int save_credential(void)
{
	char path[1024];
	char temporary[1040];
	char seed[2 * CONTROL_LINK_SEED_BYTES + 1];
	char secret[2 * CONTROL_LINK_SECRET_BYTES + 1];
	int fd;
	FILE *out;
	int ok;

	link_path(path, sizeof(path));
	snprintf(temporary, sizeof(temporary), "%s.new", path);
	unlink(temporary);
	fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
	out = fd >= 0 ? fdopen(fd, "w") : NULL;
	if (!out)
	{
		if (fd >= 0)
			close(fd);
		return 0;
	}
	control_hex_text(link_state.seed, sizeof(link_state.seed), seed);
	control_hex_text(link_state.secret, sizeof(link_state.secret), secret);
	fprintf(out, "# The Chupathingy Dedicated Server's link to the Chupathingy site (Delta Control). Keep it\n"
		"# private; delete it (or sv_unlink) to unlink.\nv1 %s %s %s %s\n", link_state.server_id, seed, secret,
		link_state.owner[0] ? link_state.owner : "-");
	crypto_wipe(seed, sizeof(seed));
	crypto_wipe(secret, sizeof(secret));
	ok = !fflush(out) && !fsync(fileno(out)) && !fclose(out) && !rename(temporary, path);
	if (!ok)
		unlink(temporary);
	return ok;
}

static void forget_credential(void)
{
	char path[1024];

	link_path(path, sizeof(path));
	unlink(path);
	link_state.credential_epoch++;
	crypto_wipe(link_state.seed, sizeof(link_state.seed));
	crypto_wipe(link_state.secret, sizeof(link_state.secret));
	link_state.server_id[0] = 0;
	link_state.owner[0] = 0;
	link_state.roles_version = 0;
	link_state.command_count = 0;
	link_state.result_count = 0;
	data_file(ROLES_FILE, path, sizeof(path));
	unlink(path);
	link_state.roles_state = SERVER_SITE_ROLES_NONE;
	link_state.roles_heard = 0;
	memset(&link_state.roles, 0, sizeof(link_state.roles));
	server_roles_set_site(0, NULL, NULL, NULL, 0);
	server_roles_set_site_handles(0, NULL, NULL, NULL, NULL, NULL);
	server_roles_set_site_state(SERVER_SITE_ROLES_NONE, 0, link_state.cap, link_state.roles_hours);
	/* (the shared lists were the site's: gone with it) */
	data_file(SHARED_BANS_FILE, path, sizeof(path));
	unlink(path);
	server_bans_set_shared(NULL, 0, 0, 0);
	server_bans_share_answered(NULL);
}

static void set_problem(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(link_state.problem, sizeof(link_state.problem), format, arguments);
	va_end(arguments);
}

/* a request to the site: its status, and its answer in answer (the lock not
held: it may take seconds) */
static int request(const char *path, const char *body, char *answer, int answer_size, char *error, int error_size)
{
	char url[400];

	snprintf(url, sizeof(url), "%s%s", link_state.url, path);
	return posix_browser_request(url, body, "application/json", answer, answer_size, error, error_size);
}

/* the thread's wait after a 429 (the site's limit for this address: the
other servers there are refused too while it lasts), said once until the
site answers again (the link thread alone) */
static int busy_said;

static int busy_wait(int status, const char *error)
{
	int seconds = control_link_busy_seconds(status, error);

	if (seconds && !busy_said)
		platform_log("Delta Control: the site says this address asks too often (HTTP 429): waiting %d seconds "
			"before asking again", seconds);
	if (seconds)
		busy_said = 1;
	else if (status == 200)
		busy_said = 0;
	return seconds;
}

/* the role cache written (the lock held): the list kept, and when the site
last confirmed it */
static void write_roles_cache(void)
{
	static char text[ROLES_CACHE_SIZE];
	char path[1024];
	char temporary[1040];
	int length;
	int fd;

	if (!link_state.roles.has_roles)
		return;
	length = control_link_roles_cache_text(&link_state.roles, link_state.roles_heard, link_state.secret, text,
		sizeof(text));
	if (length < 0)
		return;
	data_file(ROLES_FILE, path, sizeof(path));
	snprintf(temporary, sizeof(temporary), "%s.new", path);
	unlink(temporary);
	fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
	if (fd < 0)
		return;
	if (write(fd, text, (size_t)length) != length || close(fd) || rename(temporary, path))
	{
		unlink(temporary);
		return;
	}
	link_state.roles_written = now_seconds();
}

/* the site's role list taken (the lock held), never above the link's cap,
and kept; what it takes away from the list before logged and audited */
static void take_roles(const struct control_link_poll *poll, int state)
{
	static unsigned char keys[CONTROL_LINK_ROLE_ENTRIES * CONTROL_LINK_ENTRY_KEYS * 32];
	static int key_roles[CONTROL_LINK_ROLE_ENTRIES * CONTROL_LINK_ENTRY_KEYS];
	static const char *key_names[CONTROL_LINK_ROLE_ENTRIES * CONTROL_LINK_ENTRY_KEYS];
	static const char *handles[CONTROL_LINK_ROLE_ENTRIES];
	static int handle_roles[CONTROL_LINK_ROLE_ENTRIES];
	static int site_roles[CONTROL_LINK_ROLE_ENTRIES];
	static int key_counts[CONTROL_LINK_ROLE_ENTRIES];
	static unsigned char accounts[CONTROL_LINK_ROLE_ENTRIES * 16];
	int key_count = 0;
	int index;

	/* (a role taken away, or lowered, since the list before: a revocation
	the site made, perhaps while it could not be heard) */
	for (index = 0; index < link_state.roles.role_count; index++)
	{
		const struct control_link_role *old = &link_state.roles.roles[index];
		int now_role = CONTROL_ROLE_NONE;
		int other;

		for (other = 0; other < poll->role_count; other++)
		{
			if (!strcmp(poll->roles[other].handle, old->handle))
				now_role = poll->roles[other].role;
		}
		if (now_role < old->role)
		{
			platform_log("Delta Control: the site's role list takes %s from %s to %s", old->handle,
				control_role_name(old->role), control_role_name(now_role));
			server_audit("site", old->handle, old->role > link_state.cap ? link_state.cap : old->role, "role",
				old->handle, now_role ? "lowered on the site" : "revoked on the site", 1, control_role_name(now_role));
		}
	}
	if (poll != &link_state.roles)
		link_state.roles = *poll;
	for (index = 0; index < poll->role_count; index++)
	{
		const struct control_link_role *role = &poll->roles[index];
		int capped = role->role > link_state.cap ? link_state.cap : role->role;
		int key;

		handles[index] = role->handle;
		handle_roles[index] = capped;
		site_roles[index] = role->role;
		key_counts[index] = role->key_count;
		if (role->has_account)
			memcpy(accounts + index * 16, role->account, 16);
		else
			memset(accounts + index * 16, 0, 16);
		for (key = 0; key < role->key_count; key++)
		{
			memcpy(keys + key_count * 32, role->keys[key], 32);
			key_roles[key_count] = capped;
			key_names[key_count] = role->handle;
			key_count++;
		}
	}
	server_roles_set_site_handles(poll->role_count, handles, handle_roles, site_roles, key_counts, accounts);
	server_roles_set_site(key_count, keys, key_roles, key_names, (unsigned int)poll->roles_version);
	link_state.roles_state = state;
	server_roles_set_site_state(state, (long long)link_state.roles_heard, link_state.cap, link_state.roles_hours);
}

/* the site's roles dropped (the lock held) once it has not been heard for
the expiry's hours: the moderators file's and the accounts' stand, and the
site sends its whole list again when it answers */
static void expire_roles(void)
{
	if ((link_state.roles_state != SERVER_SITE_ROLES_LIVE && link_state.roles_state != SERVER_SITE_ROLES_CACHED) ||
		control_link_roles_fresh(link_state.roles_heard, now_seconds(), link_state.roles_hours))
	{
		return;
	}
	server_roles_set_site(0, NULL, NULL, NULL, 0);
	server_roles_set_site_handles(0, NULL, NULL, NULL, NULL, NULL);
	link_state.roles_version = 0;
	link_state.roles_state = SERVER_SITE_ROLES_EXPIRED;
	server_roles_set_site_state(SERVER_SITE_ROLES_EXPIRED, (long long)link_state.roles_heard, link_state.cap,
		link_state.roles_hours);
	platform_log("Delta Control: the site has not answered for %d hours: its roles (%d accounts) are dropped until it "
		"does (HALO_DEDICATED_LINK_ROLE_HOURS); moderators.txt and the panel's accounts keep theirs",
		link_state.roles_hours, link_state.roles.role_count);
	server_audit("site", "", CONTROL_ROLE_NONE, "roles expired", NULL, "the site was not heard", 1, NULL);
}

/* the shared lists' cache written (the lock held), from the answer that had
them */
static void write_shared_bans_cache(const char *payload, const struct control_link_poll *poll)
{
	static char text[SHARED_BANS_CACHE_SIZE];
	char path[1024];
	char temporary[1040];
	int length;
	int fd;

	length = control_link_shared_bans_cache_text(payload, poll, now_seconds(), link_state.secret, text, sizeof(text));
	if (length < 0)
		return;
	data_file(SHARED_BANS_FILE, path, sizeof(path));
	snprintf(temporary, sizeof(temporary), "%s.new", path);
	unlink(temporary);
	fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
	if (fd < 0)
		return;
	if (write(fd, text, (size_t)length) != length || close(fd) || rename(temporary, path))
		unlink(temporary);
}

/* the shared lists' cache read at start (the lock held), once linked */
static void load_shared_bans_cache(void)
{
	static char text[SHARED_BANS_CACHE_SIZE + 1];
	static struct control_link_poll cached;
	char path[1024];
	int64_t heard = 0;
	ssize_t length;
	int fd;

	data_file(SHARED_BANS_FILE, path, sizeof(path));
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return;
	length = read(fd, text, SHARED_BANS_CACHE_SIZE);
	close(fd);
	if (length <= 0)
		return;
	text[length] = 0;
	if (!control_link_shared_bans_cache_open(text, (size_t)length, link_state.secret, &cached, &heard))
	{
		platform_log("Delta Control: %s is not this link's, or was edited: left out (the lists come with the site's "
			"next answer)", SHARED_BANS_FILE);
		return;
	}
	server_bans_set_shared(cached.shared_bans, cached.shared_ban_count, cached.shared_bans_version, 1);
	platform_log("Delta Control: %d shared bans from %s", cached.shared_ban_count, SHARED_BANS_FILE);
}

/* the role cache read at start (the lock held), once linked: its list
taken while it is fresh */
static void load_roles_cache(void)
{
	static char text[ROLES_CACHE_SIZE + 1];
	static struct control_link_poll cached;
	char path[1024];
	int64_t heard = 0;
	ssize_t length;
	int fd;

	data_file(ROLES_FILE, path, sizeof(path));
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return;
	length = read(fd, text, ROLES_CACHE_SIZE);
	close(fd);
	if (length <= 0)
		return;
	text[length] = 0;
	if (!control_link_roles_cache_open(text, (size_t)length, link_state.secret, &cached, &heard))
	{
		platform_log("Delta Control: %s is not this link's, or was edited: left out (the site's roles come with "
			"its next answer)", ROLES_FILE);
		return;
	}
	if (!control_link_roles_fresh(heard, now_seconds(), link_state.roles_hours))
	{
		platform_log("Delta Control: %s is older than %d hours: its roles are left out until the site answers",
			ROLES_FILE, link_state.roles_hours);
		return;
	}
	link_state.roles_heard = heard;
	link_state.roles_written = heard;
	link_state.roles_version = cached.roles_version;
	take_roles(&cached, SERVER_SITE_ROLES_CACHED);
	platform_log("Delta Control: the site's roles from %s (%d accounts, the site last heard %lld minutes ago); they "
		"hold %d hours without the site", ROLES_FILE, cached.role_count, (long long)(now_seconds() - heard) / 60,
		link_state.roles_hours);
}

/* the linking's part of the thread: a code asked for, then its state */
static void run_linking(void)
{
	static char answer[4096];
	char body[512];
	char error[256] = "";
	int status;
	uint8_t public_key[32];
	char public_text[65], secret_text[65];
	char code[CONTROL_LINK_CODE_SIZE], token[CONTROL_LINK_TOKEN_SIZE];
	int expires = 600;

	pthread_mutex_lock(&link_mutex);
	control_link_public_key(link_state.seed, public_key);
	control_hex_text(public_key, sizeof(public_key), public_text);
	control_hex_text(link_state.secret, sizeof(link_state.secret), secret_text);
	{
		char name[96], version[96];

		control_json_string(link_state.server_name, name, sizeof(name));
		control_json_string(link_state.version, version, sizeof(version));
		snprintf(body, sizeof(body), "{\"public_key\": \"%s\", \"secret\": \"%s\", \"name\": %s, \"version\": %s}",
			public_text, secret_text, name, version);
	}
	crypto_wipe(secret_text, sizeof(secret_text));
	pthread_mutex_unlock(&link_mutex);
	status = request("/v1/control/link/start", body, answer, sizeof(answer), error, sizeof(error));
	crypto_wipe(body, sizeof(body));
	pthread_mutex_lock(&link_mutex);
	if (status != 200 || !control_link_parse_start(answer, strlen(answer), code, sizeof(code), token, sizeof(token),
		&expires))
	{
		link_state.state = LINK_OFF;
		set_problem(status ? "the site refused to link (HTTP %d)" : "the site could not be reached (%s)",
			status ? status : 0, error);
		if (status)
			set_problem("the site refused to link (HTTP %d)", status);
		pthread_mutex_unlock(&link_mutex);
		platform_log("Delta Control: %s", link_state.problem);
		return;
	}
	snprintf(link_state.code, sizeof(link_state.code), "%s", code);
	snprintf(link_state.token, sizeof(link_state.token), "%s", token);
	link_state.code_until = now_seconds() + expires;
	link_state.state = LINK_WAITING;
	pthread_mutex_unlock(&link_mutex);
	/* (on the console, as sv_link said it would be: the code is good once,
	for a few minutes, and only with the owner's account) */
	{
		char page[600], bare[600];

		control_link_page(link_state.url, code, page, sizeof(page));
		control_link_page(link_state.url, "", bare, sizeof(bare));
		printf("\nChupathingy Dedicated Server: to link this server to your account, open\n\n    %s\n\n"
			"signed in (or sign in at %s and enter the code %s). It is good for %d minutes.\n\n", page, bare, code,
			expires / 60);
	}
	fflush(stdout);
	/* (not the code itself: the log is every role's to read) */
	platform_log("Delta Control: a link code is ready, on the console (and sv_link_status, for the owner)");
	for (;;)
	{
		char state[16], server_id[CONTROL_LINK_SERVER_ID_SIZE], owner[CONTROL_LINK_HANDLE_SIZE];

		sleep(STATUS_SECONDS);
		pthread_mutex_lock(&link_mutex);
		if (link_state.state != LINK_WAITING)
		{
			pthread_mutex_unlock(&link_mutex);
			return;
		}
		if (now_seconds() >= link_state.code_until)
		{
			link_state.state = LINK_OFF;
			set_problem("the code ran out before it was entered: sv_link for another");
			pthread_mutex_unlock(&link_mutex);
			platform_log("Delta Control: %s", link_state.problem);
			return;
		}
		snprintf(body, sizeof(body), "{\"token\": \"%s\"}", link_state.token);
		pthread_mutex_unlock(&link_mutex);
		status = request("/v1/control/link/status", body, answer, sizeof(answer), error, sizeof(error));
		{
			int busy = busy_wait(status, error);

			if (busy > STATUS_SECONDS)
				sleep((unsigned int)(busy - STATUS_SECONDS));
		}
		if (status != 200 || !control_link_parse_status(answer, strlen(answer), state, sizeof(state), server_id,
			sizeof(server_id), owner, sizeof(owner)))
		{
			continue;
		}
		if (!strcmp(state, "pending"))
			continue;
		pthread_mutex_lock(&link_mutex);
		if (link_state.state != LINK_WAITING)
		{
			pthread_mutex_unlock(&link_mutex);
			return;
		}
		if (strcmp(state, "linked"))
		{
			link_state.state = LINK_OFF;
			set_problem("the link was %s on the site", state);
			pthread_mutex_unlock(&link_mutex);
			platform_log("Delta Control: %s", link_state.problem);
			return;
		}
		snprintf(link_state.server_id, sizeof(link_state.server_id), "%s", server_id);
		snprintf(link_state.owner, sizeof(link_state.owner), "%s", owner);
		link_state.code[0] = 0;
		crypto_wipe(link_state.token, sizeof(link_state.token));
		if (!save_credential())
		{
			link_state.state = LINK_OFF;
			set_problem("cannot write %s in the data folder: the link is not kept (sv_unlink, then sv_link again)",
				LINK_FILE);
			pthread_mutex_unlock(&link_mutex);
			platform_log("Delta Control: %s", link_state.problem);
			return;
		}
		link_state.state = LINK_LINKED;
		link_state.credential_epoch++;
		link_state.problem[0] = 0;
		pthread_mutex_unlock(&link_mutex);
		server_audit("console", "", CONTROL_ROLE_OWNER, "link", owner, NULL, 1, NULL);
		platform_log("Delta Control: linked to %s's account (%s)", owner[0] ? owner : "the site", server_id);
		return;
	}
}

/* a signed request: its status, and the answer's payload (MAC checked) */
static int signed_request(const char *path, const char *payload, char *opened, size_t opened_size, char *error,
	int error_size)
{
	static char body[CONTROL_LINK_BODY_MOST + 1];
	static char answer[ANSWER_SIZE];
	uint8_t nonce[CONTROL_LINK_NONCE_BYTES];
	uint8_t seed[CONTROL_LINK_SEED_BYTES];
	uint8_t secret[CONTROL_LINK_SECRET_BYTES];
	char server_id[CONTROL_LINK_SERVER_ID_SIZE];
	int status;
	int length;

	if (!random_bytes(nonce, sizeof(nonce)))
		return 0;
	pthread_mutex_lock(&link_mutex);
	memcpy(seed, link_state.seed, sizeof(seed));
	memcpy(secret, link_state.secret, sizeof(secret));
	snprintf(server_id, sizeof(server_id), "%s", link_state.server_id);
	pthread_mutex_unlock(&link_mutex);
	length = control_link_signed_body(path, server_id, seed, now_seconds(), nonce, payload, body, sizeof(body));
	crypto_wipe(seed, sizeof(seed));
	if (length < 0)
	{
		crypto_wipe(secret, sizeof(secret));
		snprintf(error, (size_t)error_size, "the request does not fit");
		return REQUEST_TOO_BIG;
	}
	status = request(path, body, answer, sizeof(answer), error, error_size);
	if (status == 200 && !control_link_open_answer(answer, strlen(answer), secret, nonce, opened, opened_size))
	{
		snprintf(error, (size_t)error_size, "the site's answer was not signed with the link's secret: ignored");
		status = -1;
	}
	crypto_wipe(secret, sizeof(secret));
	return status;
}

/* the last poll's 429 wait (0: none; the link thread alone) */
static int poll_busy;

/* a poll: the state and the results sent; the commands and roles taken */
static int run_poll(void)
{
	static char payload[STATUS_SIZE + MAXIMUM_PENDING * (RESULT_SIZE * 6 + 64) + 2 * EXTRAS_SIZE + 256];
	static char extras[EXTRAS_SIZE];
	static char opened[ANSWER_SIZE];
	static struct control_link_poll poll;
	char error[256] = "";
	size_t length, base;
	int index;
	int status = 0;
	int sent_results;
	int extras_sent;
	uint64_t epoch;

	pthread_mutex_lock(&link_mutex);
	epoch = link_state.credential_epoch;
	length = (size_t)snprintf(payload, sizeof(payload), "{\"status\": %s, \"results\": [",
		link_state.status[0] ? link_state.status : "null");
	for (index = 0; index < link_state.result_count && length < sizeof(payload); index++)
	{
		char output[RESULT_SIZE * 6 + 3];

		if (control_json_string(link_state.results[index].output, output, sizeof(output)) < 0)
			snprintf(output, sizeof(output), "\"\"");
		length += (size_t)snprintf(payload + length, sizeof(payload) - length, "%s{\"id\": %llu, \"ok\": %s, "
			"\"output\": %s}", index ? ", " : "", (unsigned long long)link_state.results[index].id,
			link_state.results[index].ok ? "true" : "false", output);
	}
	sent_results = link_state.result_count;
	if (length < sizeof(payload))
	{
		length += (size_t)snprintf(payload + length, sizeof(payload) - length, "], \"roles_version\": %llu, "
			"\"shared_bans_version\": %llu, \"wait\": 0", (unsigned long long)link_state.roles_version,
			server_bans_shared_version());
	}
	pthread_mutex_unlock(&link_mutex);
	/* (newer sites: the reports taken, and this server's shared bans when
	they changed; an older site leaves them. A poll whose body would be
	past what the site reads goes without the shared bans, then without the
	reports too: they go with a later poll, and the commands and results
	never wait for them) */
	base = length;
	for (extras_sent = 2; extras_sent >= 0; extras_sent--)
	{
		length = base;
		if (extras_sent >= 1 && length < sizeof(payload) && server_reports_site_payload(extras, (int)sizeof(extras)) > 0)
			length += (size_t)snprintf(payload + length, sizeof(payload) - length, ", %s", extras);
		if (extras_sent >= 2 && length < sizeof(payload) && server_bans_share_payload(extras, (int)sizeof(extras)) > 0)
			length += (size_t)snprintf(payload + length, sizeof(payload) - length, ", %s", extras);
		if (length < sizeof(payload))
			length += (size_t)snprintf(payload + length, sizeof(payload) - length, "}");
		if (length >= sizeof(payload))
			continue;
		status = signed_request("/v1/control/poll", payload, opened, sizeof(opened), error, sizeof(error));
		if (status != REQUEST_TOO_BIG)
			break;
	}
	poll_busy = busy_wait(status, error);
	if (extras_sent < 0)
	{
		pthread_mutex_lock(&link_mutex);
		set_problem("%s", "the poll does not fit");
		pthread_mutex_unlock(&link_mutex);
		return 0;
	}
	pthread_mutex_lock(&link_mutex);
	/* (unlinked, or linked again, while the poll was out: its answer is for
	a credential the server no longer has) */
	if (link_state.state != LINK_LINKED || link_state.credential_epoch != epoch)
	{
		pthread_mutex_unlock(&link_mutex);
		return 0;
	}
	if (status != 200)
	{
		set_problem(status > 0 ? "the site answered HTTP %d" : "%s", status > 0 ? status : 0);
		if (status <= 0)
			set_problem("%s", error);
		pthread_mutex_unlock(&link_mutex);
		return 0;
	}
	if (!control_link_parse_poll(opened, strlen(opened), &poll))
	{
		set_problem("the site's answer was not one the server takes");
		pthread_mutex_unlock(&link_mutex);
		return 0;
	}
	/* (the results sent are the site's now) */
	memmove(&link_state.results[0], &link_state.results[sent_results],
		(size_t)(link_state.result_count - sent_results) * sizeof(link_state.results[0]));
	link_state.result_count -= sent_results;
	link_state.heard = now_seconds();
	link_state.problem[0] = 0;
	link_state.roles_heard = link_state.heard;
	if (poll.unlinked)
	{
		forget_credential();
		link_state.state = LINK_OFF;
		set_problem("unlinked on the site");
		pthread_mutex_unlock(&link_mutex);
		server_audit("site", "", CONTROL_ROLE_NONE, "unlink", NULL, "unlinked on the site", 1, NULL);
		platform_log("Delta Control: the server was unlinked on the site; its credential is deleted");
		return 1;
	}
	if (poll.has_roles)
	{
		if (link_state.roles_state == SERVER_SITE_ROLES_EXPIRED)
			platform_log("Delta Control: the site answers again: its roles are back");
		link_state.roles_version = poll.roles_version;
		take_roles(&poll, SERVER_SITE_ROLES_LIVE);
		platform_log("Delta Control: the site's role list, version %llu: %d accounts",
			(unsigned long long)poll.roles_version, poll.role_count);
		write_roles_cache();
	}
	else if (link_state.roles_state == SERVER_SITE_ROLES_EXPIRED)
	{
		/* (the site has no list for this server: nothing to bring back) */
		link_state.roles_state = SERVER_SITE_ROLES_LIVE;
		memset(&link_state.roles, 0, sizeof(link_state.roles));
		platform_log("Delta Control: the site answers again (it gives no roles here)");
	}
	else if (link_state.roles_state == SERVER_SITE_ROLES_CACHED)
	{
		/* (the site has the cache's version: the list is its word again) */
		link_state.roles_state = SERVER_SITE_ROLES_LIVE;
		platform_log("Delta Control: the site confirms the cached role list");
	}
	if (link_state.roles_state != SERVER_SITE_ROLES_NONE && link_state.roles_state != SERVER_SITE_ROLES_EXPIRED)
	{
		server_roles_set_site_state(link_state.roles_state, (long long)link_state.roles_heard, link_state.cap,
			link_state.roles_hours);
		if (link_state.heard - link_state.roles_written >= ROLES_CACHE_SECONDS)
			write_roles_cache();
	}
	/* (matchmaking sites) a reservation, a cancel, a result taken: for the
	main thread */
	if (poll.has_match)
	{
		link_state.match_heard = poll.match;
		link_state.match_heard_offset = poll.match.site_time ?
			(long long)poll.match.site_time - (long long)time(NULL) : 0;
		link_state.match_news |= SERVER_LINK_MATCH_NEW;
	}
	else if (poll.match_refused)
		platform_log("Delta Control: the site's match was not one the server takes (%s): left out", poll.match_refused);
	if (poll.match_cancel[0])
	{
		snprintf(link_state.match_cancel, sizeof(link_state.match_cancel), "%s", poll.match_cancel);
		link_state.match_news |= SERVER_LINK_MATCH_CANCEL;
	}
	if (poll.match_done[0])
	{
		snprintf(link_state.match_done, sizeof(link_state.match_done), "%s", poll.match_done);
		link_state.match_news |= SERVER_LINK_MATCH_DONE;
	}
	/* (a donated server's network) its state and line, the digests it wants */
	if (poll.has_donate)
	{
		link_state.donate_heard = poll.donate;
		link_state.donate_news = 1;
	}
	/* (newer sites) the reports it took, what it has of the shared bans, the
	lists this server takes */
	if (poll.reports_taken_count)
		server_reports_site_taken((const char (*)[SERVER_REPORT_ID_SIZE])poll.reports_taken, poll.reports_taken_count);
	if (poll.has_bans_digest)
		server_bans_share_answered(poll.bans_digest);
	if (poll.has_shared_bans)
	{
		server_bans_set_shared(poll.shared_bans, poll.shared_ban_count, poll.shared_bans_version, 0);
		write_shared_bans_cache(opened, &poll);
		platform_log("Delta Control: the shared ban lists, version %llu: %d bans%s", (unsigned long long)
			poll.shared_bans_version, poll.shared_ban_count, poll.shared_bans_skipped ? " (some entries were not "
			"right and were left out)" : "");
	}
	for (index = 0; index < poll.command_count; index++)
	{
		if (link_state.command_count < MAXIMUM_PENDING)
			link_state.commands[link_state.command_count++] = poll.commands[index];
		else if (link_state.result_count < MAXIMUM_PENDING)
		{
			/* (too many waiting: answered so at once) */
			link_state.results[link_state.result_count].id = poll.commands[index].id;
			link_state.results[link_state.result_count].ok = 0;
			snprintf(link_state.results[link_state.result_count].output, RESULT_SIZE, "the server is busy: try again");
			link_state.result_count++;
		}
	}
	index = poll.poll_seconds;
	pthread_mutex_unlock(&link_mutex);
	return index;
}

static void *link_thread(void *argument)
{
	int retry = RETRY_SECONDS;

	(void)argument;
	for (;;)
	{
		int state;
		int unlink_pending;

		pthread_mutex_lock(&link_mutex);
		state = link_state.state;
		unlink_pending = link_state.unlink_pending;
		pthread_mutex_unlock(&link_mutex);
		if (unlink_pending)
		{
			/* the site told (with the credential kept for it), once */
			static char opened[4096];
			char error[256];
			char saved_id[CONTROL_LINK_SERVER_ID_SIZE];
			uint8_t saved_seed[CONTROL_LINK_SEED_BYTES];
			int status;

			pthread_mutex_lock(&link_mutex);
			snprintf(saved_id, sizeof(saved_id), "%s", link_state.server_id);
			memcpy(saved_seed, link_state.seed, sizeof(saved_seed));
			snprintf(link_state.server_id, sizeof(link_state.server_id), "%s", link_state.unlink_server_id);
			memcpy(link_state.seed, link_state.unlink_seed, sizeof(link_state.seed));
			pthread_mutex_unlock(&link_mutex);
			status = signed_request("/v1/control/unlink", "{}", opened, sizeof(opened), error, sizeof(error));
			pthread_mutex_lock(&link_mutex);
			snprintf(link_state.server_id, sizeof(link_state.server_id), "%s", saved_id);
			memcpy(link_state.seed, saved_seed, sizeof(link_state.seed));
			crypto_wipe(saved_seed, sizeof(saved_seed));
			crypto_wipe(link_state.unlink_seed, sizeof(link_state.unlink_seed));
			link_state.unlink_pending = 0;
			pthread_mutex_unlock(&link_mutex);
			platform_log("Delta Control: the site was told of the unlink (%s)", status == 200 ? "done" :
				"it did not answer: it unlinks the server when the server stops asking");
			continue;
		}
		if (state == LINK_STARTING)
		{
			run_linking();
			continue;
		}
		if (state == LINK_LINKED)
		{
			int seconds;

			pthread_mutex_lock(&link_mutex);
			expire_roles();
			pthread_mutex_unlock(&link_mutex);
			seconds = run_poll();

			if (seconds > 0)
				retry = RETRY_SECONDS;
			else
			{
				seconds = retry;
				retry = retry * 2 > RETRY_MAXIMUM ? RETRY_MAXIMUM : retry * 2;
				/* (refused for asking too often: as long as the site says) */
				if (poll_busy > seconds)
					seconds = poll_busy;
			}
			/* (at least every 3 seconds while commands come; the site may
			say less often) */
			sleep((unsigned int)(seconds < 3 ? 3 : seconds));
			continue;
		}
		/* (nothing to do: asleep until sv_link or sv_unlink) */
		pthread_mutex_lock(&link_mutex);
		while (link_state.state == LINK_OFF && !link_state.unlink_pending)
			pthread_cond_wait(&link_wake, &link_mutex);
		pthread_mutex_unlock(&link_mutex);
	}
	return NULL;
}

static int start_thread(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int ok;

	if (link_state.started)
		return 1;
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 1024 * 1024);
	ok = !pthread_create(&thread, &attributes, link_thread, NULL);
	pthread_attr_destroy(&attributes);
	link_state.started = ok;
	return ok;
}

/* ---------- public code */

void server_link_begin(void)
{
	const char *setting = getenv("HALO_DEDICATED_LINK");
	const char *url = getenv("HALO_DEDICATED_LINK_URL");
	const char *cap = getenv("HALO_DEDICATED_LINK_ROLE");
	const char *hours = getenv("HALO_DEDICATED_LINK_ROLE_HOURS");

	pthread_mutex_lock(&link_mutex);
	if (setting && (!strcmp(setting, "0") || !strcasecmp(setting, "false") || !strcasecmp(setting, "no") ||
		!strcasecmp(setting, "off")))
	{
		link_state.disabled = 1;
		pthread_mutex_unlock(&link_mutex);
		platform_log("Delta Control: the link to the Chupathingy site is off (HALO_DEDICATED_LINK)");
		return;
	}
	if (!url || !url[0])
		url = getenv("HALO_NET_BROWSER");
	if (!url || !url[0])
		url = "https://stats.chupathingy.org";
	/* (HTTPS, or this machine for tests) */
	if (!control_link_url_allowed(url))
	{
		link_state.disabled = 1;
		pthread_mutex_unlock(&link_mutex);
		platform_log("Delta Control: HALO_DEDICATED_LINK_URL is not an https:// address: the link is off");
		return;
	}
	snprintf(link_state.url, sizeof(link_state.url), "%s", url);
	while (strlen(link_state.url) && link_state.url[strlen(link_state.url) - 1] == '/')
		link_state.url[strlen(link_state.url) - 1] = 0;
	link_state.cap = CONTROL_ROLE_ADMIN;
	if (cap && cap[0])
	{
		int role = control_role_parse(cap);

		/* (moderator or admin: the site is never the owner here) */
		if (role == CONTROL_ROLE_MODERATOR || role == CONTROL_ROLE_ADMIN)
			link_state.cap = role;
		else
			platform_log("Delta Control: HALO_DEDICATED_LINK_ROLE is moderator or admin; admin it is");
	}
	link_state.roles_hours = CONTROL_LINK_ROLES_HOURS_DEFAULT;
	if (hours && hours[0])
	{
		char *end;
		long value = strtol(hours, &end, 10);

		if (*end || value < 1)
		{
			platform_log("Delta Control: HALO_DEDICATED_LINK_ROLE_HOURS is a number of hours from 1 to %d; %d it is",
				(int)CONTROL_LINK_ROLES_HOURS_MAXIMUM, (int)CONTROL_LINK_ROLES_HOURS_DEFAULT);
		}
		else if (value > CONTROL_LINK_ROLES_HOURS_MAXIMUM)
		{
			link_state.roles_hours = CONTROL_LINK_ROLES_HOURS_MAXIMUM;
			platform_log("Delta Control: HALO_DEDICATED_LINK_ROLE_HOURS is at most %d hours; %d it is",
				(int)CONTROL_LINK_ROLES_HOURS_MAXIMUM, (int)CONTROL_LINK_ROLES_HOURS_MAXIMUM);
		}
		else
			link_state.roles_hours = (int)value;
	}
	if (load_credential())
	{
		link_state.state = LINK_LINKED;
		platform_log("Delta Control: linked to %s (%s, %s's); site roles at most %s", link_state.url, link_state.server_id,
			link_state.owner, control_role_name(link_state.cap));
		load_roles_cache();
		load_shared_bans_cache();
		start_thread();
	}
	pthread_mutex_unlock(&link_mutex);
}

int server_link_start(const char *server_name, const char *version, char *text, int text_size)
{
	int ok = 0;

	pthread_mutex_lock(&link_mutex);
	if (link_state.disabled || !link_state.url[0])
		snprintf(text, (size_t)text_size, "the link to the Chupathingy site is off on this server (HALO_DEDICATED_LINK)");
	else if (link_state.state == LINK_LINKED)
		snprintf(text, (size_t)text_size, "linked already, to %s's account (sv_unlink first)", link_state.owner);
	else if (link_state.state != LINK_OFF)
	{
		if (link_state.code[0])
		{
			char page[600];

			control_link_page(link_state.url, link_state.code, page, sizeof(page));
			snprintf(text, (size_t)text_size, "linking: open %s, signed in", page);
		}
		else
			snprintf(text, (size_t)text_size, "linking: asking the site for a code");
	}
	else if (!random_bytes(link_state.seed, sizeof(link_state.seed)) ||
		!random_bytes(link_state.secret, sizeof(link_state.secret)))
	{
		snprintf(text, (size_t)text_size, "no random bytes for the link's key");
	}
	else
	{
		snprintf(link_state.server_name, sizeof(link_state.server_name), "%s", server_name);
		snprintf(link_state.version, sizeof(link_state.version), "%s", version);
		link_state.state = LINK_STARTING;
		link_state.code[0] = 0;
		link_state.problem[0] = 0;
		if (!start_thread())
		{
			link_state.state = LINK_OFF;
			snprintf(text, (size_t)text_size, "the link's thread cannot start");
		}
		else
		{
			char page[600];

			pthread_cond_signal(&link_wake);
			control_link_page(link_state.url, "<code>", page, sizeof(page));
			snprintf(text, (size_t)text_size, "asking %s for a code: the link to open, %s, is printed on the server's "
				"console in a moment (sv_link_status shows it too)", link_state.url, page);
			ok = 1;
		}
	}
	pthread_mutex_unlock(&link_mutex);
	return ok;
}

int server_link_stop(char *text, int text_size)
{
	int ok = 0;

	pthread_mutex_lock(&link_mutex);
	if (link_state.state == LINK_LINKED)
	{
		/* (the credential gone at once; the site told after, with a copy) */
		snprintf(link_state.unlink_server_id, sizeof(link_state.unlink_server_id), "%s", link_state.server_id);
		memcpy(link_state.unlink_seed, link_state.seed, sizeof(link_state.unlink_seed));
		link_state.unlink_pending = 1;
		forget_credential();
		link_state.state = LINK_OFF;
		pthread_cond_signal(&link_wake);
		snprintf(text, (size_t)text_size, "unlinked: the credential is deleted, and the site is told");
		ok = 1;
	}
	else if (link_state.state == LINK_WAITING || link_state.state == LINK_STARTING)
	{
		link_state.state = LINK_OFF;
		link_state.code[0] = 0;
		crypto_wipe(link_state.seed, sizeof(link_state.seed));
		crypto_wipe(link_state.secret, sizeof(link_state.secret));
		snprintf(text, (size_t)text_size, "linking stopped");
		ok = 1;
	}
	else
		snprintf(text, (size_t)text_size, "the server is not linked");
	pthread_mutex_unlock(&link_mutex);
	return ok;
}

static const char *badge_state(void);

void server_link_status(int json, int show_code, char *text, int text_size)
{
	static const char *const names[] = { "off", "linking", "linking", "linked" };
	static const char *const role_states[] = { "none", "live", "cached", "expired" };
	int64_t now = now_seconds();
	const char *code;

	pthread_mutex_lock(&link_mutex);
	/* (the pending code only for those who may link the server: whoever
	enters it on the site first becomes the server's owner there) */
	code = show_code ? link_state.code : "";
	if (json)
	{
		struct control_link_status status;

		status.enabled = !link_state.disabled;
		status.state = link_state.disabled ? "off" : names[link_state.state];
		status.site = link_state.url;
		status.server_id = link_state.server_id;
		status.owner = link_state.owner;
		status.code = code;
		status.heard_seconds_ago = link_state.heard ? (long long)(now - link_state.heard) : -1LL;
		status.role_cap = control_role_name(link_state.cap ? link_state.cap : CONTROL_ROLE_ADMIN);
		status.problem = link_state.problem;
		status.roles_state = role_states[link_state.roles_state];
		status.role_accounts = link_state.roles_state == SERVER_SITE_ROLES_EXPIRED ? 0 : link_state.roles.role_count;
		status.roles_version = (unsigned long long)link_state.roles_version;
		status.roles_hours = link_state.roles_hours;
		status.badge_state = badge_state();
		status.badge_tier = strcmp(status.badge_state, "off") ? link_state.badge_tier : "";
		status.badge_label = strcmp(status.badge_state, "off") ? link_state.badge_label : "";
		status.badge_expires = strcmp(status.badge_state, "off") ? link_state.badge_expires : 0;
		if (control_link_status_json(&status, text, (size_t)text_size) < 0)
			snprintf(text, (size_t)text_size, "{\"error\": \"the status does not fit\"}");
	}
	else if (link_state.disabled)
		snprintf(text, (size_t)text_size, "the link to the Chupathingy site is off (HALO_DEDICATED_LINK)");
	else if (link_state.state == LINK_LINKED)
		snprintf(text, (size_t)text_size, "linked to %s's account on %s (%s); site roles at most %s; last heard %s; "
			"server badge: %s%s%s%s%s", link_state.owner, link_state.url, link_state.server_id,
			control_role_name(link_state.cap), link_state.heard ? "a few seconds ago" : "not yet",
			!strcmp(badge_state(), "good") ? link_state.badge_tier : badge_state(),
			!strcmp(badge_state(), "good") && link_state.badge_label[0] ? " " : "",
			!strcmp(badge_state(), "good") ? link_state.badge_label : "", link_state.problem[0] ? "; " : "",
			link_state.problem);
	else if (link_state.state == LINK_WAITING && code[0])
	{
		char page[600];

		control_link_page(link_state.url, code, page, sizeof(page));
		snprintf(text, (size_t)text_size, "linking: open %s, signed in", page);
	}
	else if (link_state.state == LINK_WAITING)
		snprintf(text, (size_t)text_size, "linking: waiting for the owner to enter the code on the site");
	else if (link_state.state == LINK_STARTING)
		snprintf(text, (size_t)text_size, "linking: asking the site for a code");
	else
		snprintf(text, (size_t)text_size, "not linked (sv_link links it)%s%s", link_state.problem[0] ? ": " : "",
			link_state.problem);
	pthread_mutex_unlock(&link_mutex);
}

int server_link_next_command(char *line, int line_size, char *handle, int handle_size, unsigned int *id)
{
	int found = 0;

	pthread_mutex_lock(&link_mutex);
	while (link_state.command_count && !found)
	{
		struct control_link_command command = link_state.commands[0];
		const char *why = "";

		memmove(&link_state.commands[0], &link_state.commands[1],
			(size_t)(link_state.command_count - 1) * sizeof(link_state.commands[0]));
		link_state.command_count--;
		if (!control_link_command_line(command.command, command.reason, line, (size_t)line_size, &why) ||
			(control_link_command_bans(command.command) &&
			!control_link_ban_allowed(&link_state.ban_budget, now_seconds()) &&
			(why = "too many bans from the site at once; try again in a minute")))
		{
			/* (refused here: answered so, and audited) */
			if (link_state.result_count < MAXIMUM_PENDING)
			{
				link_state.results[link_state.result_count].id = command.id;
				link_state.results[link_state.result_count].ok = 0;
				snprintf(link_state.results[link_state.result_count].output, RESULT_SIZE, "refused: %s", why);
				link_state.result_count++;
			}
			pthread_mutex_unlock(&link_mutex);
			server_audit("site", command.actor, server_roles_site_handle_role(command.actor), "command", NULL, why, 0,
				NULL);
			pthread_mutex_lock(&link_mutex);
			continue;
		}
		snprintf(handle, (size_t)handle_size, "%s", command.actor);
		*id = (unsigned int)command.id;
		found = 1;
	}
	pthread_mutex_unlock(&link_mutex);
	return found;
}

void server_link_finish_command(unsigned int id, int ok, const char *output)
{
	pthread_mutex_lock(&link_mutex);
	if (link_state.result_count < MAXIMUM_PENDING)
	{
		link_state.results[link_state.result_count].id = id;
		link_state.results[link_state.result_count].ok = ok;
		snprintf(link_state.results[link_state.result_count].output, RESULT_SIZE, "%s", output);
		link_state.result_count++;
	}
	pthread_mutex_unlock(&link_mutex);
}

int server_link_linked(void)
{
	int linked;

	pthread_mutex_lock(&link_mutex);
	linked = link_state.state == LINK_LINKED;
	pthread_mutex_unlock(&link_mutex);
	return linked;
}

void server_link_set_status(const char *json)
{
	pthread_mutex_lock(&link_mutex);
	if (link_state.state == LINK_LINKED && strlen(json) < sizeof(link_state.status))
		snprintf(link_state.status, sizeof(link_state.status), "%s", json);
	pthread_mutex_unlock(&link_mutex);
}

/* ---------- donated servers (server_link.h) */

int server_link_take_donate(struct server_link_donate *donate)
{
	int news;
	int index;

	pthread_mutex_lock(&link_mutex);
	news = link_state.donate_news;
	link_state.donate_news = 0;
	if (news)
	{
		const struct control_link_donate *heard = &link_state.donate_heard;

		memset(donate, 0, sizeof(*donate));
		snprintf(donate->state, sizeof(donate->state), "%s", heard->state);
		snprintf(donate->line, sizeof(donate->line), "%s", heard->line);
		for (index = 0; index < heard->wanted_count && index < SERVER_LINK_DONATE_WANTED; index++)
			snprintf(donate->wanted[donate->wanted_count++], SERVER_LINK_DONATE_MAP_SIZE, "%s", heard->wanted[index]);
		for (index = 0; index < heard->problem_count && index < SERVER_LINK_DONATE_PROBLEMS; index++)
		{
			snprintf(donate->problems[donate->problem_count++], SERVER_LINK_DONATE_PROBLEM_SIZE, "%s",
				heard->problems[index]);
		}
	}
	pthread_mutex_unlock(&link_mutex);
	return news;
}

int server_link_donate_check(const char *domain, const char *handle, const char *invite, char *clean_invite,
	char *why, int why_size)
{
	const char *url = getenv("HALO_DEDICATED_LINK_URL");
	char made[512];

	if (!control_link_donate_domain_valid(domain))
	{
		snprintf(why, (size_t)why_size, "--donate takes a network's domain, such as chupathingy.org (lowercase, "
			"no https:// and no path)");
		return 0;
	}
	if (!handle || !control_link_donate_handle_valid(handle))
	{
		snprintf(why, (size_t)why_size, "--donor takes the name you are credited by: 1 to 24 letters, digits, "
			"spaces, _, . and -");
		return 0;
	}
	if (!invite || !control_link_donate_invite_clean(invite, clean_invite))
	{
		snprintf(why, (size_t)why_size, "--donate-invite takes the invite the network's staff gave you (ABCD-EFGH)");
		return 0;
	}
	/* (the link goes to the network the server is donated to, and nowhere
	else. With no address set: the one the link would use (HALO_NET_BROWSER,
	else the built-in site's) when it is that network's, else the domain's) */
	if (!url || !url[0])
	{
		const char *usual = getenv("HALO_NET_BROWSER");

		if (!usual || !usual[0])
			usual = "https://stats.chupathingy.org";
		if (control_link_donate_url_matches(usual, domain))
			snprintf(made, sizeof(made), "%s", usual);
		else
			snprintf(made, sizeof(made), "https://%s", domain);
#ifdef _WIN32
		{
			char variable[sizeof(made) + 32];

			snprintf(variable, sizeof(variable), "HALO_DEDICATED_LINK_URL=%s", made);
			_putenv(variable);
		}
#else
		setenv("HALO_DEDICATED_LINK_URL", made, 1);
#endif
		url = made;
	}
	if (!control_link_url_allowed(url) || !control_link_donate_url_matches(url, domain))
	{
		snprintf(why, (size_t)why_size, "HALO_DEDICATED_LINK_URL is not %s's address: a donated server links to "
			"the network it is donated to", domain);
		return 0;
	}
	{
		const char *setting = getenv("HALO_DEDICATED_LINK");

		if (setting && (!strcmp(setting, "0") || !strcasecmp(setting, "false") || !strcasecmp(setting, "no") ||
			!strcasecmp(setting, "off")))
		{
			snprintf(why, (size_t)why_size, "HALO_DEDICATED_LINK is off: a donated server needs its link");
			return 0;
		}
	}
	return 1;
}

int server_link_donate_map_valid(const char *name)
{
	return control_link_donate_map_valid(name);
}

void server_link_mask_address(char *text)
{
	control_link_mask_address(text);
}

/* ---------- matchmaking (server_link.h) */

int server_link_take_match(struct server_link_match *match, char *cancel, char *done)
{
	int news;
	int index;

	pthread_mutex_lock(&link_mutex);
	news = link_state.match_news;
	link_state.match_news = 0;
	if (news & SERVER_LINK_MATCH_NEW)
	{
		const struct control_link_match *heard = &link_state.match_heard;

		memset(match, 0, sizeof(*match));
		snprintf(match->id, sizeof(match->id), "%s", heard->id);
		snprintf(match->playlist, sizeof(match->playlist), "%s", heard->playlist);
		snprintf(match->map, sizeof(match->map), "%s", heard->map);
		snprintf(match->game_type, sizeof(match->game_type), "%s", heard->game_type);
		snprintf(match->loadout, sizeof(match->loadout), "%s", heard->loadout);
		match->teams = heard->teams;
		match->minimum_players = heard->minimum_players;
		match->bots = heard->bots;
		/* (the site's expiry by this server's clock: the site said its own
		time with the reservation, "now") */
		{
			long long expires = heard->expires ? (long long)heard->expires - link_state.match_heard_offset : 0;

			match->expires = expires <= 0 ? (heard->expires ? 1u : 0u) :
				expires > 0xFFFFFFFFll ? 0xFFFFFFFFu : (unsigned int)expires;
		}
		match->player_count = heard->player_count;
		for (index = 0; index < heard->player_count && index < SERVER_LINK_MATCH_PLAYERS; index++)
		{
			memcpy(match->players[index].account, heard->players[index].account, 16);
			match->players[index].slot = heard->players[index].slot;
			match->players[index].team = heard->players[index].team;
			match->players[index].players = heard->players[index].players;
			match->players[index].profile = heard->players[index].profile;
		}
		match->vetoes = heard->vetoes;
		match->veto_seconds = heard->veto_seconds;
		match->veto_percent = heard->veto_percent;
		match->pick_count = heard->pick_count < SERVER_LINK_MATCH_PICKS ? heard->pick_count : SERVER_LINK_MATCH_PICKS;
		for (index = 0; index < match->pick_count; index++)
		{
			snprintf(match->pick_maps[index], sizeof(match->pick_maps[index]), "%s", heard->pick_maps[index]);
			snprintf(match->pick_game_types[index], sizeof(match->pick_game_types[index]), "%s",
				heard->pick_game_types[index]);
		}
	}
	snprintf(cancel, SERVER_LINK_MATCH_ID_SIZE, "%s", news & SERVER_LINK_MATCH_CANCEL ? link_state.match_cancel : "");
	snprintf(done, SERVER_LINK_MATCH_ID_SIZE, "%s", news & SERVER_LINK_MATCH_DONE ? link_state.match_done : "");
	pthread_mutex_unlock(&link_mutex);
	return news;
}

void server_link_use_match(const char *id)
{
	int taken;
	long long offset;

	pthread_mutex_lock(&link_mutex);
	link_state.has_match_taken = id && id[0] && !strcmp(id, link_state.match_heard.id);
	link_state.match_offset = 0;
	if (link_state.has_match_taken)
	{
		link_state.match_taken = link_state.match_heard;
		link_state.match_offset = link_state.match_heard_offset;
	}
	else
		memset(&link_state.match_taken, 0, sizeof(link_state.match_taken));
	taken = link_state.has_match_taken;
	offset = link_state.match_offset;
	pthread_mutex_unlock(&link_mutex);
	/* (a clock far from the site's: said, as the tickets are checked by the
	site's time) */
	if (taken && (offset > 10 || offset < -10))
	{
		platform_log("Delta Control: this server's clock is %lld s %s the site's; match tickets are checked by the "
			"site's", offset < 0 ? -offset : offset, offset < 0 ? "ahead of" : "behind");
	}
}

int server_link_check_ticket(const unsigned char *ticket, unsigned int now, unsigned char *account, int *slot,
	int *team, int *players, int *profile, const char **why)
{
	struct control_link_ticket read;
	int check;

	pthread_mutex_lock(&link_mutex);
	if (!link_state.has_match_taken || link_state.state != LINK_LINKED)
	{
		pthread_mutex_unlock(&link_mutex);
		*why = "no match here";
		return -1;
	}
	check = control_link_check_ticket(ticket, &link_state.match_taken, link_state.server_id,
		(uint32_t)((long long)now + link_state.match_offset), &read);
	pthread_mutex_unlock(&link_mutex);
	*why = control_link_ticket_check_name(check);
	if (check != CONTROL_LINK_TICKET_GOOD)
		return check;
	memcpy(account, read.account, 16);
	*slot = read.slot;
	*team = read.team;
	*players = read.players;
	*profile = read.profile;
	return 0;
}

/* ---------- the badge (docs/server-badges.md) */

static int badge_hex(char character)
{
	if (character >= '0' && character <= '9')
		return character - '0';
	if (character >= 'a' && character <= 'f')
		return character - 'a' + 10;
	if (character >= 'A' && character <= 'F')
		return character - 'A' + 10;
	return -1;
}

/* server_badge.cert read again if it changed (the lock held): its first
line of hexadecimal digits, '#' lines skipped */
static void refresh_badge(void)
{
	char path[1024];
	char text[BADGE_FILE_SIZE + 1];
	struct stat information;
	int64_t now = now_seconds();
	int exists;
	size_t count = 0;
	FILE *file;
	char *line;

	if (link_state.badge_checked && now - link_state.badge_checked < BADGE_CHECK_SECONDS &&
		now >= link_state.badge_checked)
	{
		return;
	}
	link_state.badge_checked = now;
	data_file(BADGE_FILE, path, sizeof(path));
	exists = !stat(path, &information) && S_ISREG(information.st_mode);
	if (exists == link_state.badge_exists && (!exists || ((int64_t)information.st_mtime == link_state.badge_modified &&
		(int64_t)information.st_size == link_state.badge_file_size)))
	{
		return;
	}
	link_state.badge_exists = exists;
	link_state.badge_size = 0;
	if (!exists)
	{
		platform_log("Delta Control: no %s in the data folder: no server badge", BADGE_FILE);
		return;
	}
	link_state.badge_modified = (int64_t)information.st_mtime;
	link_state.badge_file_size = (int64_t)information.st_size;
	file = fopen(path, "r");
	if (file)
	{
		count = fread(text, 1, BADGE_FILE_SIZE, file);
		fclose(file);
	}
	text[count] = 0;
	for (line = text; *line;)
	{
		char *end = line + strcspn(line, "\r\n");
		char *cursor = line;
		int size = 0;

		while (cursor < end && (*cursor == ' ' || *cursor == '\t'))
			cursor++;
		if (cursor < end && *cursor != '#')
		{
			while (cursor + 1 < end && badge_hex(cursor[0]) >= 0 && badge_hex(cursor[1]) >= 0 && size < BADGE_SIZE)
			{
				link_state.badge[size++] = (uint8_t)(badge_hex(cursor[0]) << 4 | badge_hex(cursor[1]));
				cursor += 2;
			}
			while (cursor < end && (*cursor == ' ' || *cursor == '\t'))
				cursor++;
			if (cursor == end)
				link_state.badge_size = size;
			break;
		}
		line = *end ? end + 1 : end;
	}
	if (!link_state.badge_size)
		platform_log("Delta Control: %s is not a certificate (one line of hexadecimal digits): no server badge", BADGE_FILE);
	else
		platform_log("Delta Control: read %s (%d bytes)", BADGE_FILE, link_state.badge_size);
}

int server_link_badge_certificate(unsigned char *certificate, int size)
{
	uint8_t public_key[32];
	int length = 0;

	pthread_mutex_lock(&link_mutex);
	if (link_state.state == LINK_LINKED && !link_state.disabled)
	{
		refresh_badge();
		/* (format 1's server key, at 16: the link key's, or no badge) */
		control_link_public_key(link_state.seed, public_key);
		link_state.badge_other_key = link_state.badge_size >= 48 &&
			memcmp(link_state.badge + 16, public_key, sizeof(public_key)) != 0;
		if (link_state.badge_size >= 48 && link_state.badge_size <= size && !link_state.badge_other_key)
		{
			memcpy(certificate, link_state.badge, (size_t)link_state.badge_size);
			length = link_state.badge_size;
		}
	}
	pthread_mutex_unlock(&link_mutex);
	return length;
}

int server_link_badge_sign(const unsigned char *message, int size, unsigned char *signature)
{
	uint8_t secret[64];
	uint8_t public_key[32];
	uint8_t seed[CONTROL_LINK_SEED_BYTES];
	int ok = 0;

	pthread_mutex_lock(&link_mutex);
	if (link_state.state == LINK_LINKED && !link_state.disabled && size >= 0)
	{
		/* (Monocypher wipes the seed it is given) */
		memcpy(seed, link_state.seed, sizeof(seed));
		crypto_ed25519_key_pair(secret, public_key, seed);
		crypto_ed25519_sign(signature, secret, message, (size_t)size);
		crypto_wipe(secret, sizeof(secret));
		ok = 1;
	}
	pthread_mutex_unlock(&link_mutex);
	return ok;
}

void server_link_set_badge_check(int check, const char *tier, const char *label, unsigned int expires)
{
	pthread_mutex_lock(&link_mutex);
	link_state.badge_check = check;
	snprintf(link_state.badge_tier, sizeof(link_state.badge_tier), "%s", tier ? tier : "");
	snprintf(link_state.badge_label, sizeof(link_state.badge_label), "%s", label ? label : "");
	link_state.badge_expires = expires;
	pthread_mutex_unlock(&link_mutex);
}

/* the badge's state for sv_link_status and the panel (the lock held) */
static const char *badge_state(void)
{
	static const char *const checks[] = { "checking", "good", "not_signed", "unknown_tier", "expired", "not_yet",
		"unreadable" };

	if (link_state.disabled || link_state.state != LINK_LINKED)
		return "off";
	if (!link_state.badge_exists)
		return "none";
	if (!link_state.badge_size)
		return "unreadable";
	if (link_state.badge_other_key)
		return "other_server";
	if (link_state.badge_check < 0 || link_state.badge_check >= (int)(sizeof(checks) / sizeof(*checks)))
		return "checking";
	return checks[link_state.badge_check];
}
