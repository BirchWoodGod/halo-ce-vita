/*
VITA_WIZARD_NET.C

Setup's Vita page over Wi-Fi (vita_wizard.h): the Vita's file server
(VitaShell's, port 1337) as a place to send to, and the search for it on the
local network.

The server takes one connection at a time and does not like being hurried:
one control connection, passive mode, a wait with an end on every step. A
file goes under a name ending .part and is renamed when it is whole; a
server that cannot rename gets it under its own name. Every socket call is
posix.h's, so this is the same code on Windows, macOS and Linux.

The search asks every address of this computer's own local network (its /24)
at once whether port 1337 answers as a file server, and waits two seconds
for the answers. Nothing is sent beyond the local network.
*/

#include "vita_wizard.h"

/* (no Setup on Android or iOS, launcher.h: nothing there asks for the page) */
#if (defined(HALO_HALO2) && !defined(HALO_ANDROID)) || defined(VITA_WIZARD_TEST)

#include "posix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	NET_LINE = 1024,
	NET_STEP_SECONDS = 30,
	NET_CONNECT_SECONDS = 5,
	NET_FIND_MILLISECONDS = 2000,
	NET_BUFFER = 64 * 1024,
	/* (Winsock's numbers, which posix.h's calls take on every system) */
	NET_AF_INET = 2,
	NET_SOCK_STREAM = 1
};

/* (Winsock's sockaddr_in, as posix.h's calls take it) */
struct net_address
{
	unsigned short family;
	unsigned char port[2];
	unsigned char ip[4];
	unsigned char zero[8];
};

struct net_server
{
	int control;
	unsigned char ip[4];
	int code;
	char reply[NET_LINE];
	int no_rename;
};

static int parse_address(const char *text, unsigned char ip[4])
{
	unsigned int a, b, c, d;
	char rest;

	if (sscanf(text, "%u.%u.%u.%u%c", &a, &b, &c, &d, &rest) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
		return 0;
	ip[0] = (unsigned char)a, ip[1] = (unsigned char)b, ip[2] = (unsigned char)c, ip[3] = (unsigned char)d;
	return 1;
}

/* (only this computer or its own local network: 127/8, 10/8, 172.16/12, 192.168/16, 169.254/16) */
static int local_address(const unsigned char ip[4])
{
	return ip[0] == 127 || ip[0] == 10 || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) || (ip[0] == 192 && ip[1] == 168) ||
		(ip[0] == 169 && ip[1] == 254);
}

static void fill_address(struct net_address *address, const unsigned char ip[4], int port)
{
	memset(address, 0, sizeof(*address));
	address->family = NET_AF_INET;
	address->port[0] = (unsigned char)(port >> 8);
	address->port[1] = (unsigned char)port;
	memcpy(address->ip, ip, 4);
}

/* whether the socket can be read (or written) within the wait */
static int net_wait(int socket, int for_write, int milliseconds)
{
	int list[1], count = 1;

	list[0] = socket;
	if (for_write)
		return posix_socket_select(NULL, NULL, list, &count, NULL, NULL, milliseconds / 1000, (milliseconds % 1000) * 1000, 0) > 0 &&
			count == 1;
	return posix_socket_select(list, &count, NULL, NULL, NULL, NULL, milliseconds / 1000, (milliseconds % 1000) * 1000, 0) > 0 &&
		count == 1;
}

static int net_connected(int socket)
{
	struct net_address peer;
	int size = (int)sizeof(peer);

	return posix_socket_getpeername(socket, &peer, &size) == 0;
}

/* a connection begun without waiting for it; -1 none */
static int net_begin(const unsigned char ip[4], int port)
{
	struct net_address address;
	int socket = posix_socket(NET_AF_INET, NET_SOCK_STREAM, 0);

	if (socket < 0)
		return -1;
	fill_address(&address, ip, port);
	posix_socket_set_nonblocking(socket, 1);
	posix_socket_connect(socket, &address, (int)sizeof(address));
	return socket;
}

static int net_open(const unsigned char ip[4], int port, int seconds)
{
	int socket = net_begin(ip, port);

	if (socket >= 0 && (!net_wait(socket, 1, seconds * 1000) || !net_connected(socket)))
	{
		posix_socket_close(socket);
		socket = -1;
	}
	return socket;
}

static int net_send(int socket, const void *bytes, int size)
{
	const char *at = bytes;

	while (size > 0)
	{
		int sent;

		if (!net_wait(socket, 1, NET_STEP_SECONDS * 1000))
			return 0;
		sent = posix_socket_send(socket, at, size, 0);
		if (sent <= 0)
			return 0;
		at += sent;
		size -= sent;
	}
	return 1;
}

/* bytes read: more than 0, 0 the other end closed, -1 none came in time */
static int net_receive(int socket, void *buffer, int size, int milliseconds)
{
	int got;

	if (!net_wait(socket, 0, milliseconds))
		return -1;
	got = posix_socket_recv(socket, buffer, size, 0);
	return got < 0 ? -1 : got;
}

/* a reply read (its last line's code): 0 none (the connection lost, or nothing in time) */
static int server_reply(struct net_server *server, int milliseconds)
{
	int used = 0;
	char c;

	server->code = 0;
	for (;;)
	{
		if (net_receive(server->control, &c, 1, milliseconds) != 1)
			return 0;
		if (c == '\r')
			continue;
		if (c != '\n')
		{
			if (used + 1 < (int)sizeof(server->reply))
				server->reply[used++] = c;
			continue;
		}
		server->reply[used] = 0;
		if (used >= 4 && server->reply[0] >= '1' && server->reply[0] <= '5' && server->reply[3] == ' ')
		{
			server->code = atoi(server->reply);
			return server->code;
		}
		used = 0;
	}
}

static int server_command(struct net_server *server, const char *word, const char *argument)
{
	char line[NET_LINE + VW_PATH];
	int length = snprintf(line, sizeof(line), "%s%s%s\r\n", word, argument ? " " : "", argument ? argument : "");

	server->reply[0] = 0;
	if (!net_send(server->control, line, length))
		return server->code = 0;
	return server_reply(server, NET_STEP_SECONDS * 1000);
}

/* a passive data connection opened; -1 none */
static int server_passive(struct net_server *server)
{
	unsigned int h[4], p[2];
	unsigned char ip[4];
	const char *open;

	if (server_command(server, "PASV", NULL) != 227 || !(open = strchr(server->reply, '(')) ||
		sscanf(open, "(%u,%u,%u,%u,%u,%u)", &h[0], &h[1], &h[2], &h[3], &p[0], &p[1]) != 6)
		return -1;
	/* (the data connection goes to the address the control one went to, whatever address the reply names) */
	memcpy(ip, server->ip, 4);
	return net_open(ip, (int)(p[0] * 256 + p[1]), NET_CONNECT_SECONDS);
}

static int server_open(struct net_server *server, const char *address, int port, int seconds, char *why, int why_size)
{
	unsigned char ip[4];

	memset(server, 0, sizeof(*server));
	server->control = -1;
	if (!parse_address(address, ip))
	{
		snprintf(why, (size_t)why_size, "%s is not an address", address);
		return 0;
	}
	if (!local_address(ip))
	{
		snprintf(why, (size_t)why_size, "%s is not on this computer's local network", address);
		return 0;
	}
	memcpy(server->ip, ip, 4);
	server->control = net_open(ip, port, seconds);
	if (server->control < 0 || server_reply(server, seconds * 1000) != 220)
	{
		snprintf(why, (size_t)why_size, "nothing answered at %s", address);
		if (server->control >= 0)
			posix_socket_close(server->control);
		server->control = -1;
		return 0;
	}
	if (server_command(server, "USER", "anonymous") == 331)
		server_command(server, "PASS", "warthog");
	if (server_command(server, "TYPE", "I") != 200)
	{
		snprintf(why, (size_t)why_size, "%s does not take files as they are", address);
		posix_socket_close(server->control);
		server->control = -1;
		return 0;
	}
	return 1;
}

static void server_close(struct net_server *server)
{
	if (server->control >= 0)
	{
		server_command(server, "QUIT", NULL);
		posix_socket_close(server->control);
	}
	server->control = -1;
}

/* a file read whole (malloc'd, a 0 after it); NULL when it is not there (*lost: the connection was) */
static unsigned char *server_get(struct net_server *server, const char *path, unsigned int most, unsigned int *size, int *lost)
{
	unsigned char *data = NULL, *buffer = malloc(NET_BUFFER);
	unsigned int used = 0, capacity = 0;
	int data_socket, code, got = 0;

	*size = 0;
	*lost = 0;
	if (!buffer || (data_socket = server_passive(server)) < 0)
	{
		*lost = 1;
		free(buffer);
		return NULL;
	}
	code = server_command(server, "RETR", path);
	if (code != 150 && code != 125)
	{
		*lost = !code;
		posix_socket_close(data_socket);
		free(buffer);
		return NULL;
	}
	while ((got = net_receive(data_socket, buffer, NET_BUFFER, NET_STEP_SECONDS * 1000)) > 0)
	{
		if (used + (unsigned int)got > capacity)
		{
			unsigned char *grown;

			capacity = 2 * (used + (unsigned int)got) + 65536;
			if (capacity > most + NET_BUFFER || !(grown = realloc(data, capacity)))
			{
				got = -1;
				break;
			}
			data = grown;
		}
		memcpy(data + used, buffer, (size_t)got);
		used += (unsigned int)got;
	}
	posix_socket_close(data_socket);
	free(buffer);
	if (server_reply(server, NET_STEP_SECONDS * 1000) != 226 || got < 0)
	{
		*lost = !server->code;
		free(data);
		return NULL;
	}
	/* (a 0 after it, as a file read from a folder has: the lists are read as text) */
	{
		unsigned char *whole = realloc(data, (size_t)used + 1);

		if (!whole)
		{
			free(data);
			return NULL;
		}
		whole[used] = 0;
		*size = used;
		return whole;
	}
}

/* bytes (a file's, or memory's) stored under a name */
static int server_store(struct net_server *server, const char *path, FILE *file, const void *bytes, unsigned int size,
	vw_progress_proc progress, void *context)
{
	unsigned char *buffer = malloc(NET_BUFFER);
	int data_socket, code, ok = buffer != NULL;
	size_t got;

	if (!ok || (data_socket = server_passive(server)) < 0)
	{
		free(buffer);
		return 0;
	}
	code = server_command(server, "STOR", path);
	if (code != 150 && code != 125)
	{
		posix_socket_close(data_socket);
		free(buffer);
		return 0;
	}
	if (file)
	{
		while (ok && (got = fread(buffer, 1, NET_BUFFER, file)) > 0)
		{
			ok = net_send(data_socket, buffer, (int)got);
			if (ok && progress && !progress(context, got))
				ok = 0;
		}
	}
	else
		ok = net_send(data_socket, bytes, (int)size);
	posix_socket_close(data_socket);
	free(buffer);
	return server_reply(server, NET_STEP_SECONDS * 1000) == 226 && ok;
}

/* ---------- the target */

static void target_why(struct vw_target *target, const char *what)
{
	struct net_server *server = target->context;

	snprintf(target->why, sizeof(target->why), "%s (%s)", what, server->code ? server->reply : "the connection was lost");
}

static int remote_path(const struct vw_target *target, const char *path, char *out, int size)
{
	if (!path[0] || path[0] == '/' || strstr(path, "..") || strchr(path, ':') || strchr(path, '\\'))
		return 0;
	return snprintf(out, (size_t)size, "%s%s", target->root, path) < size;
}

static unsigned char *net_get(struct vw_target *target, const char *path, unsigned int *size)
{
	char remote[VW_PATH];
	unsigned char *bytes;
	int lost = 0;

	*size = 0;
	target->why[0] = 0;
	if (!remote_path(target, path, remote, sizeof(remote)))
		return NULL;
	bytes = server_get(target->context, remote, 4 * 1024 * 1024, size, &lost);
	if (!bytes && lost)
		target_why(target, "the Vita could not be asked for a file");
	return bytes;
}

/* the folders of a path made, each in turn (one that is there already answers with an error: passed over) */
static void net_make_folders(struct vw_target *target, const char *remote)
{
	char part[VW_PATH];
	/* (Warthog's own folder and what is below it: the card's data folder itself is the Vita's, and always there) */
	size_t index, start = strlen(target->root) - 1;

	snprintf(part, sizeof(part), "%s", remote);
	for (index = start; part[index]; index++)
	{
		if (part[index] == '/')
		{
			part[index] = 0;
			server_command(target->context, "MKD", part);
			part[index] = '/';
		}
	}
}

static int net_put_any(struct vw_target *target, FILE *file, const void *bytes, unsigned int size, const char *path,
	vw_progress_proc progress, void *context)
{
	struct net_server *server = target->context;
	char remote[VW_PATH], part[VW_PATH + 8];
	int ok;

	if (!remote_path(target, path, remote, sizeof(remote)))
	{
		snprintf(target->why, sizeof(target->why), "%s is not a place of Warthog's folder", path);
		return 0;
	}
	net_make_folders(target, remote);
	snprintf(part, sizeof(part), "%s.part", remote);
	ok = server_store(server, server->no_rename ? remote : part, file, bytes, size, progress, context);
	if (ok && !server->no_rename)
	{
		int code = server_command(server, "RNFR", part);

		if (code == 350)
		{
			/* (a file of the name there already is taken away first: the Vita's server does not rename over one) */
			server_command(server, "DELE", remote);
			server_command(server, "RNFR", part);
			ok = server_command(server, "RNTO", remote) == 250;
		}
		else if (code)
		{
			/* (a server that cannot rename: the file again, under its own name) */
			server->no_rename = 1;
			server_command(server, "DELE", part);
			if (file)
				rewind(file);
			ok = server_store(server, remote, file, bytes, size, NULL, NULL);
		}
		else
			ok = 0;
	}
	if (!ok)
		target_why(target, "a file could not be sent");
	return ok;
}

static int net_put(struct vw_target *target, const char *local, const char *path, vw_progress_proc progress, void *context)
{
	FILE *file = fopen(local, "rb");
	int ok;

	if (!file)
	{
		snprintf(target->why, sizeof(target->why), "%s could not be read", local);
		return 0;
	}
	ok = net_put_any(target, file, NULL, 0, path, progress, context);
	fclose(file);
	return ok;
}

static int net_put_bytes(struct vw_target *target, const void *bytes, unsigned int size, const char *path)
{
	return net_put_any(target, NULL, bytes, size, path, NULL, NULL);
}

static int net_make_folder(struct vw_target *target, const char *path)
{
	char remote[VW_PATH + 2];

	if (!remote_path(target, path, remote, VW_PATH))
		return 0;
	strcat(remote, "/");
	net_make_folders(target, remote);
	return 1;
}

static int net_remove(struct vw_target *target, const char *path)
{
	char remote[VW_PATH];

	if (!remote_path(target, path, remote, sizeof(remote)))
		return 0;
	server_command(target->context, "DELE", remote);
	return 1;
}

static void net_close(struct vw_target *target)
{
	if (target->context)
	{
		server_close(target->context);
		free(target->context);
	}
	target->context = NULL;
}

int vw_net_target(struct vw_target *target, const char *address, int port, const char *data_folder)
{
	struct net_server *server = calloc(1, sizeof(*server));

	memset(target, 0, sizeof(*target));
	if (!server || !server_open(server, address, port, NET_CONNECT_SECONDS, target->why, sizeof(target->why)))
	{
		free(server);
		return 0;
	}
	target->context = server;
	target->get = net_get;
	target->put = net_put;
	target->put_bytes = net_put_bytes;
	target->make_folder = net_make_folder;
	target->remove = net_remove;
	target->close = net_close;
	snprintf(target->root, sizeof(target->root), "ux0:/%s/", data_folder);
	return 1;
}

/* ---------- finding the Vita */

/* whether the server has an installed app's own file (read, a few hundred bytes) */
static int server_has_app(struct net_server *server, const char *title)
{
	char path[128];
	unsigned char *bytes;
	unsigned int size;
	int lost;

	snprintf(path, sizeof(path), "ux0:/app/%s/sce_sys/param.sfo", title);
	bytes = server_get(server, path, 1024 * 1024, &size, &lost);
	free(bytes);
	return bytes != NULL;
}

int vw_net_probe(const char *address, int port, struct vw_vita *vita, char *why, int why_size)
{
	struct net_server server;

	memset(vita, 0, sizeof(*vita));
	if (!server_open(&server, address, port, NET_CONNECT_SECONDS, why, why_size))
		return 0;
	snprintf(vita->address, sizeof(vita->address), "%s", address);
	vita->port = port;
	vita->has_app = server_has_app(&server, "WRTV00001");
	vita->has_dev_app = server_has_app(&server, "WRTD00001");
	server_close(&server);
	return 1;
}

void vw_net_prefix(char *out, int size)
{
	posix_ulong address = posix_local_ipv4_address();
	const unsigned char *ip = (const unsigned char *)&address;

	out[0] = 0;
	/* (the search asks a private network's addresses alone, never a public one's neighbors) */
	if (address && ip[0] != 127 && local_address(ip))
		snprintf(out, (size_t)size, "%u.%u.%u.", ip[0], ip[1], ip[2]);
}

int vw_net_find(struct vw_vita *found, int maximum, volatile int *stop)
{
	const char *named = getenv("HALO_VITA_WIZARD_FIND");
	char prefix[32], why[VW_WHY];
	int sockets[256], last[256], ports[256], count = 0, result = 0, index, waited;

	if (named && named[0])
	{
		/* (a test's: these, asked one by one) */
		while (*named && result < maximum)
		{
			char address[VW_NAME];
			int length = (int)strcspn(named, ","), port = VW_VITA_PORT;
			char *colon;

			snprintf(address, sizeof(address), "%.*s", length, named);
			if ((colon = strchr(address, ':')) != NULL)
			{
				port = atoi(colon + 1);
				*colon = 0;
			}
			if (vw_net_probe(address, port, &found[result], why, sizeof(why)))
				result++;
			named += length + (named[length] == ',');
		}
		return result;
	}
	vw_net_prefix(prefix, sizeof(prefix));
	if (!prefix[0])
		return 0;
	for (index = 1; index < 255; index++)
	{
		char address[VW_NAME];
		unsigned char ip[4];

		snprintf(address, sizeof(address), "%s%d", prefix, index);
		if (parse_address(address, ip) && (sockets[count] = net_begin(ip, VW_VITA_PORT)) >= 0)
		{
			last[count] = index;
			ports[count] = VW_VITA_PORT;
			count++;
		}
	}
	/* (the answers of two seconds: a Vita on the same network answers in a few milliseconds. The wait is on a socket
	nothing is ever sent to, in pieces, so that a stop is seen) */
	{
		int idle = posix_socket(NET_AF_INET, 2, 0);

		for (waited = 0; idle >= 0 && waited < NET_FIND_MILLISECONDS && !(stop && *stop); waited += 100)
			net_wait(idle, 0, 100);
		if (idle >= 0)
			posix_socket_close(idle);
	}
	for (index = 0; index < count; index++)
	{
		int answers = net_wait(sockets[index], 1, 0) && net_connected(sockets[index]);

		posix_socket_close(sockets[index]);
		if (answers && result < maximum && !(stop && *stop))
		{
			char address[VW_NAME];

			snprintf(address, sizeof(address), "%s%d", prefix, last[index]);
			if (vw_net_probe(address, ports[index], &found[result], why, sizeof(why)))
				result++;
		}
	}
	return result;
}

#endif
