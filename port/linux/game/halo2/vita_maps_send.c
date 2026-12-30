/*
VITA_MAPS_SEND.C - the Vita's level files sent to it over FTP, only what changed: chupathingy --send-vita-maps FOLDER HOST[:PORT]

FOLDER is what --make-vita-maps filled (FOLDER/vitamaps/<title>/<level>/, each with its delta.idx: made_delta.h).
For each level this reads the card's index of that folder (ux0:/data/warthog-vita-dev/vitamaps/<title>/<level>/delta.idx
on the Vita's FTP server: VitaShell's, port 1337), and for each file that the card does not have as it is here, sends
a patch from the card's copy (the chunks it has, by place; the others' bytes, deflated) - or from nothing, the whole
file deflated, when the card has none - and the target index last (delta.idx.next). The Vita puts them in place the
next time the level is opened (made_delta_settle), checking each new file chunk by chunk first: nothing on the card
is changed by a send cut short, and nothing needs reading back over the network to be checked.

The Vita's FTP server is one connection at a time and does not like being hurried: one connection, passive mode, a
timeout on every step, and no probes (no SIZE, no LIST): the card's index says what is there. Progress goes to stdout
in plain lines - "send 1/3 halo3/guardian: guardian.h3level: patch 98 KB of 110 MB", "send 1/3 halo3/guardian: done
(105 KB sent, 0.4 s)", "send 2/3 halo2/lockout: failed: <why>" - which Setup reads. HALO_VITA_FTP_ROOT: the card's
data folder (ux0:/data/warthog-vita-dev/). The exit status: 0 every level sent, 1 some failed, 2 a bad command line.
*/

/* (not cseries.h: its debug allocator is not the one made_delta.c's memory comes from) */
#include "h3_vita_maps.h"
#include "made_delta.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(__ANDROID__) && !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)

/* (the sockets, the folders' lists and the clock: the same calls on Linux, Windows, macOS and FreeBSD) */
#include "../../src/posix.h"

/* (the computer's own paths: this unit's fopen and remove are not the modes' Xbox paths, h2_port.h) */
#undef fopen
#undef remove

enum
{
	SEND_LINE = 1024,
	SEND_PATH = 1200,
	SEND_TIMEOUT_SECONDS = 30,
	/* (Winsock's numbers, which posix.h's calls take on every system) */
	SEND_AF_INET = 2,
	SEND_SOCK_STREAM = 1
};

/* (Winsock's sockaddr_in, as posix.h's calls take it) */
struct send_address
{
	unsigned short family;
	unsigned char port[2];
	unsigned char ip[4];
	unsigned char zero[8];
};

struct send_ftp
{
	int control;
	char reply[SEND_LINE];
	int code;
	char host[64];
};

/* (only this computer or its own local network: 127/8, 10/8, 172.16/12, 192.168/16, 169.254/16) */
static int send_local_address(unsigned a, unsigned b)
{
	return a == 127 || a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 169 && b == 254);
}

/* seconds since this program first asked */
static double send_now(void)
{
	static unsigned long first;
	static int asked;
	unsigned long now = posix_process_milliseconds();

	if (!asked)
	{
		asked = 1;
		first = now;
	}
	return (double)((now - first) & 0xFFFFFFFFUL) / 1000.0;
}

/* whether the socket can be read (or written) within the timeout */
static int send_wait(int s, int for_write)
{
	int list[1], count = 1;

	list[0] = s;
	if (for_write)
		return posix_socket_select(NULL, NULL, list, &count, NULL, NULL, SEND_TIMEOUT_SECONDS, 0, 0) > 0 && count == 1;
	return posix_socket_select(list, &count, NULL, NULL, NULL, NULL, SEND_TIMEOUT_SECONDS, 0, 0) > 0 && count == 1;
}

/* bytes read: more than 0; 0 the other end closed; -1 none came in time, or the connection failed */
static int send_receive(int s, void *buffer, int size)
{
	return send_wait(s, 0) ? posix_socket_recv(s, buffer, size, 0) : -1;
}

/* bytes written: more than 0; else none could be in time, or the connection failed */
static int send_some(int s, void const *bytes, int size)
{
	return send_wait(s, 1) ? posix_socket_send(s, bytes, size, 0) : -1;
}

/* (the Vita's address as its FTP server shows it: a dotted quad; "localhost" the computer's own) */
static int send_connect(char const *host, int port)
{
	struct send_address address, peer;
	unsigned a, b, c, d;
	int s, peer_size = (int)sizeof(peer);

	if (!strcmp(host, "localhost"))
		host = "127.0.0.1";
	if (sscanf(host, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255 || port <= 0 || port > 65535)
		return -1;
	if (!send_local_address(a, b))
	{
		printf("error: %s is not on this computer's local network: the Vita's address starts 192.168., 10. or 172.16-31.\n", host);
		return -1;
	}
	memset(&address, 0, sizeof(address));
	address.family = SEND_AF_INET;
	address.port[0] = (unsigned char)(port >> 8);
	address.port[1] = (unsigned char)port;
	address.ip[0] = (unsigned char)a, address.ip[1] = (unsigned char)b, address.ip[2] = (unsigned char)c, address.ip[3] = (unsigned char)d;
	if ((s = posix_socket(SEND_AF_INET, SEND_SOCK_STREAM, 0)) < 0)
		return -1;
	/* (begun without waiting, then waited for: every later step waits its own timeout, send_wait) */
	posix_socket_set_nonblocking(s, 1);
	posix_socket_connect(s, &address, (int)sizeof(address));
	if (!send_wait(s, 1) || posix_socket_getpeername(s, &peer, &peer_size) != 0)
	{
		posix_socket_close(s);
		return -1;
	}
	return s;
}

/* a reply read (its last line's code; a multi-line reply's lines skipped): 0 none (the connection lost or timed out) */
static int send_reply(struct send_ftp *ftp)
{
	size_t used = 0;
	char c;

	ftp->code = 0;
	for (;;)
	{
		int got = send_receive(ftp->control, &c, 1);

		if (got <= 0)
			return 0;
		if (c == '\r')
			continue;
		if (c != '\n')
		{
			if (used + 1 < sizeof(ftp->reply))
				ftp->reply[used++] = c;
			continue;
		}
		ftp->reply[used] = 0;
		if (used >= 4 && ftp->reply[0] >= '1' && ftp->reply[0] <= '5' && ftp->reply[3] == ' ')
		{
			ftp->code = atoi(ftp->reply);
			return ftp->code;
		}
		used = 0;
	}
}

static int send_command(struct send_ftp *ftp, char const *format, char const *argument)
{
	char line[SEND_LINE + 16];
	int n = snprintf(line, sizeof(line) - 2, format, argument ? argument : ""), done = 0;

	memcpy(line + n, "\r\n", 3);
	while (done < n + 2)
	{
		int sent = send_some(ftp->control, line + done, n + 2 - done);

		if (sent <= 0)
			return 0;
		done += sent;
	}
	return send_reply(ftp);
}

/* a passive data connection opened */
static int send_passive(struct send_ftp *ftp)
{
	unsigned h[4], p[2];
	char const *open;
	char host[64];

	if (send_command(ftp, "PASV", NULL) != 227 || !(open = strchr(ftp->reply, '(')) ||
		sscanf(open, "(%u,%u,%u,%u,%u,%u)", &h[0], &h[1], &h[2], &h[3], &p[0], &p[1]) != 6)
		return -1;
	/* (the data connection goes to the address the control one went to, whatever address the reply names) */
	snprintf(host, sizeof(host), "%s", ftp->host);
	return send_connect(host, (int)(p[0] * 256 + p[1]));
}

/* a remote file read whole (malloc'd; *size its length); NULL: not there or not read */
static unsigned char *send_get(struct send_ftp *ftp, char const *path, unsigned long *size)
{
	unsigned char *data = NULL, buffer[65536];
	unsigned long used = 0, capacity = 0;
	int data_socket = send_passive(ftp), code, got;

	*size = 0;
	if (data_socket < 0)
		return NULL;
	code = send_command(ftp, "RETR %s", path);
	if (code != 150 && code != 125)
	{
		posix_socket_close(data_socket);
		return NULL;
	}
	while ((got = send_receive(data_socket, buffer, (int)sizeof(buffer))) > 0)
	{
		if (used + (unsigned long)got > capacity)
		{
			unsigned char *grown;

			capacity = 2 * (used + (unsigned long)got) + 65536;
			if (!(grown = realloc(data, capacity)))
				break;
			data = grown;
		}
		memcpy(data + used, buffer, (size_t)got);
		used += (unsigned long)got;
	}
	posix_socket_close(data_socket);
	if (send_reply(ftp) != 226 || got < 0)
	{
		free(data);
		return NULL;
	}
	*size = used;
	return data ? data : malloc(1);
}

/* a local file sent as a remote one; FALSE: not sent */
static int send_put(struct send_ftp *ftp, char const *local, char const *path, unsigned long long *bytes)
{
	unsigned char buffer[65536];
	FILE *file = fopen(local, "rb");
	int data_socket, code, ok = 1;
	size_t got;

	if (!file)
		return 0;
	if ((data_socket = send_passive(ftp)) < 0)
	{
		fclose(file);
		return 0;
	}
	code = send_command(ftp, "STOR %s", path);
	if (code != 150 && code != 125)
	{
		posix_socket_close(data_socket);
		fclose(file);
		return 0;
	}
	while (ok && (got = fread(buffer, 1, sizeof(buffer), file)) > 0)
	{
		size_t done = 0;

		while (ok && done < got)
		{
			int n = send_some(data_socket, buffer + done, (int)(got - done));

			if (n <= 0)
				ok = 0;
			else
				done += (size_t)n, *bytes += (unsigned long long)n;
		}
	}
	fclose(file);
	posix_socket_close(data_socket);
	return send_reply(ftp) == 226 && ok;
}

static int send_bytes_put(struct send_ftp *ftp, char const *scratch, unsigned char const *bytes, unsigned long size,
	char const *path, unsigned long long *sent)
{
	FILE *file = fopen(scratch, "wb");
	int ok = file && fwrite(bytes, 1, size, file) == size;

	if (file && fclose(file))
		ok = 0;
	ok = ok && send_put(ftp, scratch, path, sent);
	remove(scratch);
	return ok;
}

/* one level's folder sent; FALSE (why) not all of it */
static int send_level(struct send_ftp *ftp, char const *root, char const *local, char const *title, char const *level, int index,
	int count, char *why, size_t why_size)
{
	struct made_delta_index here, card, target;
	char remote[SEND_PATH], path[SEND_PATH], file[SEND_PATH], scratch[SEND_PATH];
	unsigned char *bytes;
	unsigned long size;
	unsigned long long sent = 0, whole = 0;
	double started = send_now();
	long k;
	int ok = 1;

	why[0] = 0;
	memset(&card, 0, sizeof(card));
	memset(&target, 0, sizeof(target));
	snprintf(path, sizeof(path), "%s/delta.idx", local);
	if (!made_delta_index_read(path, &here))
	{
		snprintf(why, why_size, "it has no index (delta.idx): make it again with MAKE VITA MAPS");
		return 0;
	}
	/* (the files here as the index says them: chunked again, so a file changed since is sent as it is now) */
	target.files = calloc((size_t)here.file_count + 1, sizeof(*target.files));
	for (k = 0; ok && target.files && k < here.file_count; k++)
	{
		snprintf(file, sizeof(file), "%s/%s", local, here.files[k].name);
		if (!made_delta_file_chunks(file, here.files[k].name, &target.files[target.file_count]))
			ok = 0, snprintf(why, why_size, "%s cannot be read", here.files[k].name);
		else
			whole += target.files[target.file_count++].size;
	}
	/* (the card's folder made, its index read: none, every file sent whole) */
	snprintf(remote, sizeof(remote), "%svitamaps", root);
	send_command(ftp, "MKD %s", remote);
	snprintf(remote, sizeof(remote), "%svitamaps/%s", root, title);
	send_command(ftp, "MKD %s", remote);
	snprintf(remote, sizeof(remote), "%svitamaps/%s/%s/", root, title, level);
	snprintf(path, sizeof(path), "%.*s", (int)strlen(remote) - 1, remote);
	send_command(ftp, "MKD %s", path);
	snprintf(path, sizeof(path), "%sdelta.idx", remote);
	if (ok && (bytes = send_get(ftp, path, &size)) != NULL)
	{
		if (!made_delta_index_parse(bytes, size, &card))
			memset(&card, 0, sizeof(card));
		free(bytes);
	}
	for (k = 0; ok && k < target.file_count; k++)
	{
		struct made_delta_file const *to = &target.files[k], *from = made_delta_index_find(&card, to->name);
		unsigned long long literal = 0, patch_size = 0;
		FILE *out;

		snprintf(path, sizeof(path), "%s%s%s", remote, to->name, MADE_DELTA_PATCH_SUFFIX);
		if (from && from->size == to->size && from->hash == to->hash)
		{
			/* (the card's copy is this one: a patch an earlier send left for it, not put in place yet, not wanted) */
			send_command(ftp, "DELE %s", path);
			printf("send %d/%d %s/%s: %s: the card's copy is this one\n", index, count, title, level, to->name);
			continue;
		}
		snprintf(file, sizeof(file), "%s/%s", local, to->name);
		snprintf(scratch, sizeof(scratch), "%s/%s.sending", local, to->name);
		out = fopen(scratch, "wb");
		ok = out && made_delta_patch_write(out, from, file, to, &literal, &patch_size);
		if (out && fclose(out))
			ok = 0;
		ok = ok && send_put(ftp, scratch, path, &sent);
		remove(scratch);
		if (!ok)
			snprintf(why, why_size, "%s could not be sent (%s)", to->name, ftp->reply[0] ? ftp->reply : "the connection was lost");
		else
			printf("send %d/%d %s/%s: %s: %s %llu KB of %llu KB\n", index, count, title, level, to->name, from ? "patch" :
				"whole, deflated,", patch_size >> 10, to->size >> 10);
		fflush(stdout);
	}
	if (ok)
	{
		/* (the target index last: the card puts nothing in place before it is there) */
		bytes = made_delta_index_bytes(&target, &size);
		snprintf(path, sizeof(path), "%s%s", remote, MADE_DELTA_NEXT_NAME);
		snprintf(scratch, sizeof(scratch), "%s/delta.idx.sending", local);
		ok = bytes && send_bytes_put(ftp, scratch, bytes, size, path, &sent);
		free(bytes);
		if (!ok)
			snprintf(why, why_size, "the index could not be sent (%s)", ftp->reply[0] ? ftp->reply : "the connection was lost");
	}
	if (ok)
		printf("send %d/%d %s/%s: done (%llu KB sent of %llu MB, %.1f s; the Vita puts it in place when the level is next "
			"opened)\n", index, count, title, level, sent >> 10, whole >> 20, send_now() - started);
	fflush(stdout);
	made_delta_index_free(&here);
	made_delta_index_free(&card);
	made_delta_index_free(&target);
	return ok;
}

int vita_maps_send_main(int argc, char const *const *argv)
{
	char const *root = getenv("HALO_VITA_FTP_ROOT"), *colon;
	char host[256], titles_path[SEND_PATH], level_path[SEND_PATH], why[600];
	struct send_ftp ftp;
	char levels[128][2][128];
	int port = 1337, count = 0, sent = 0, k;
	double started = send_now();

	if (argc < 4)
	{
		printf("usage: chupathingy --send-vita-maps FOLDER HOST[:PORT]  (the Vita's FTP server: VitaShell's, port 1337)\n");
		return 2;
	}
	if (!root || !*root)
		root = "ux0:/data/warthog-vita-dev/";
	snprintf(host, sizeof(host), "%s", argv[3]);
	if ((colon = strchr(host, ':')) != NULL)
	{
		port = atoi(colon + 1);
		host[colon - host] = 0;
	}
	/* (the folder's levels: vitamaps/<title>/<level>/ with an index) */
	{
		static char const *const titles[] = { "halo3", "halo2" };
		int t;

		for (t = 0; t < 2; t++)
		{
			void *d;
			char name[256];

			snprintf(titles_path, sizeof(titles_path), "%s/vitamaps/%s", argv[2], titles[t]);
			if (!(d = posix_directory_open(titles_path)))
				continue;
			while (count < 128 && posix_directory_next(d, name, sizeof(name)))
			{
				FILE *index;

				snprintf(level_path, sizeof(level_path), "%s/%s/delta.idx", titles_path, name);
				if (name[0] == '.' || !(index = fopen(level_path, "rb")))
					continue;
				fclose(index);
				snprintf(levels[count][0], sizeof(levels[0][0]), "%s", titles[t]);
				snprintf(levels[count][1], sizeof(levels[0][1]), "%s", name);
				count++;
			}
			posix_directory_close(d);
		}
	}
	if (!count)
	{
		printf("error: %s has no levels made for the Vita (vitamaps/<title>/<level>/ with delta.idx)\n", argv[2]);
		return 2;
	}
	memset(&ftp, 0, sizeof(ftp));
	snprintf(ftp.host, sizeof(ftp.host), "%s", strcmp(host, "localhost") ? host : "127.0.0.1");
	ftp.control = send_connect(host, port);
	if (ftp.control < 0 || send_reply(&ftp) != 220)
	{
		printf("error: no FTP server answered at %s:%d (on the Vita: VitaShell, SELECT for its FTP server)\n", host, port);
		if (ftp.control >= 0)
			posix_socket_close(ftp.control);
		return 1;
	}
	if (send_command(&ftp, "USER %s", "anonymous") == 331)
		send_command(&ftp, "PASS %s", "warthog");
	if (send_command(&ftp, "TYPE I", NULL) != 200)
	{
		printf("error: the FTP server at %s:%d would not take binary files (%s)\n", host, port, ftp.reply);
		posix_socket_close(ftp.control);
		return 1;
	}
	made_delta_host_paths(1);
	printf("sending %d level%s to %s:%d\n", count, count == 1 ? "" : "s", host, port);
	fflush(stdout);
	for (k = 0; k < count; k++)
	{
		snprintf(level_path, sizeof(level_path), "%s/vitamaps/%s/%s", argv[2], levels[k][0], levels[k][1]);
		if (send_level(&ftp, root, level_path, levels[k][0], levels[k][1], k + 1, count, why, sizeof(why)))
			sent++;
		else
		{
			printf("send %d/%d %s/%s: failed: %s\n", k + 1, count, levels[k][0], levels[k][1], why);
			fflush(stdout);
			if (!ftp.code)
				break;
		}
	}
	send_command(&ftp, "QUIT", NULL);
	posix_socket_close(ftp.control);
	printf("%d of %d level%s sent (%.1f s)\n", sent, count, count == 1 ? "" : "s", send_now() - started);
	return sent == count ? 0 : 1;
}

#else

int vita_maps_send_main(int argc, char const *const *argv)
{
	(void)argc;
	(void)argv;
	return 2;
}

#endif
