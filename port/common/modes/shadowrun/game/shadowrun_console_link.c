/*
SHADOWRUN_CONSOLE_LINK.C

The Shadowrun game type's console link on the desktop (shadowrun_console_link.h).
An Xbox Shadowrun build hosting a system link game has no Delta Peer, so it
carries the game type's messages over one UDP socket of its own on port
5161 (the one after Delta Peer's), to the addresses the game's own
connections have (port/xbox/src/xbox_shadowrun_link.c in the Xbox Shadowrun build
repository). A desktop client joined to it speaks the same: this is that
file's code, on the desktop's Winsock names (xnet.c binds the socket to
network.address).

Each datagram is "SR", a kind (1 the host's state, 2 a client's requests,
3 a client's hello), the sender's machine index, then the message's bytes
(shadowrun_network.c's layout). A client says hello twice a second while it
is in a game; the host sends its state to the machines that said hello in
the last three seconds, each from the address the game knows it by. A
request is taken only from the address of the machine it names. The state
comes ten times a second and a request again until the host has taken it,
so a lost datagram is only late.

The host's half is used only by the test debug.shadowrun_console_host.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include <xtl.h>
#include <string.h>

#include "shadowrun_console_link.h"

void platform_log(const char *format, ...);

enum
{
	LINK_PORT = 5161,
	LINK_HEADER = 4,
	LINK_MAXIMUM = 1400,
	LINK_MACHINES = 16,
	LINK_HELLO_MS = 500,
	LINK_HEARD_MS = 3000,

	_link_state = 1,
	_link_request = 2,
	_link_hello = 3
};

static struct
{
	const struct shadowrun_console_link_handlers *handlers;
	SOCKET socket;
	int open;
	int failed;
	/* the host's: its machines' addresses, and when each last said hello */
	unsigned long addresses[LINK_MACHINES];
	DWORD heard[LINK_MACHINES];
	int listening[LINK_MACHINES];
	/* the client's */
	int joined;
	unsigned long host_address;
	int machine_index;
	DWORD last_hello;
	int state_logged;
} sr_link;

void shadowrun_console_link_set(const struct shadowrun_console_link_handlers *handlers)
{
	sr_link.handlers = handlers;
}

static int link_open(void)
{
	struct sockaddr_in address;
	u_long nonblocking = 1;

	if (sr_link.open)
		return 1;
	if (sr_link.failed)
		return 0;
	sr_link.socket = socket(AF_INET, SOCK_DGRAM, 0);
	if (sr_link.socket == INVALID_SOCKET)
	{
		sr_link.failed = 1;
		platform_log("shadowrun link: no socket (%d)", WSAGetLastError());
		return 0;
	}
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(LINK_PORT);
	address.sin_addr.s_addr = INADDR_ANY;
	if (bind(sr_link.socket, (struct sockaddr *)&address, sizeof(address)) != 0 ||
		ioctlsocket(sr_link.socket, FIONBIO, &nonblocking) != 0)
	{
		platform_log("shadowrun link: port %d refused (%d)", LINK_PORT, WSAGetLastError());
		closesocket(sr_link.socket);
		sr_link.failed = 1;
		return 0;
	}
	sr_link.open = 1;
	platform_log("shadowrun link: open on port %d", LINK_PORT);
	return 1;
}

static void link_close(void)
{
	if (sr_link.open)
		closesocket(sr_link.socket);
	sr_link.open = 0;
	sr_link.failed = 0;
	memset(sr_link.listening, 0, sizeof(sr_link.listening));
	sr_link.state_logged = 0;
}

static int link_send(unsigned long to, int kind, int machine_index, const unsigned char *bytes, int size)
{
	unsigned char datagram[LINK_HEADER + LINK_MAXIMUM];
	struct sockaddr_in address;

	if (!to || size < 0 || size > LINK_MAXIMUM || !link_open())
		return 0;
	datagram[0] = 'S';
	datagram[1] = 'R';
	datagram[2] = (unsigned char)kind;
	datagram[3] = (unsigned char)machine_index;
	if (size)
		memcpy(datagram + LINK_HEADER, bytes, (size_t)size);
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(LINK_PORT);
	address.sin_addr.s_addr = to;
	return sendto(sr_link.socket, (const char *)datagram, LINK_HEADER + size, 0,
		(struct sockaddr *)&address, sizeof(address)) == LINK_HEADER + size;
}

/* every datagram waiting: the host takes hellos and requests, a client the
state, each only from the address it should come from */
static void link_read(int host)
{
	unsigned char datagram[LINK_HEADER + LINK_MAXIMUM];
	int reads;

	for (reads = 0; reads < 64; reads++)
	{
		struct sockaddr_in from;
		int from_size = sizeof(from);
		int size = recvfrom(sr_link.socket, (char *)datagram, sizeof(datagram), 0, (struct sockaddr *)&from, &from_size);
		int machine;

		if (size < LINK_HEADER)
		{
			if (size == SOCKET_ERROR)
				return;
			continue;
		}
		if (datagram[0] != 'S' || datagram[1] != 'R')
			continue;
		machine = datagram[3];
		if (host)
		{
			if (machine >= LINK_MACHINES || !sr_link.addresses[machine] ||
				sr_link.addresses[machine] != from.sin_addr.s_addr)
			{
				continue;
			}
			if (!sr_link.listening[machine])
				platform_log("shadowrun link: machine %d listens", machine);
			sr_link.listening[machine] = 1;
			sr_link.heard[machine] = GetTickCount();
			if (datagram[2] == _link_request && sr_link.handlers && sr_link.handlers->request)
				sr_link.handlers->request(machine, datagram + LINK_HEADER, size - LINK_HEADER);
		}
		else if (datagram[2] == _link_state && from.sin_addr.s_addr == sr_link.host_address &&
			sr_link.handlers && sr_link.handlers->state)
		{
			if (!sr_link.state_logged)
				platform_log("shadowrun link: the host's state heard");
			sr_link.state_logged = 1;
			sr_link.handlers->state(datagram + LINK_HEADER, size - LINK_HEADER);
		}
	}
}

void shadowrun_console_link_host_frame(const unsigned char *machine_indices, const unsigned long *addresses, int count)
{
	DWORD now = GetTickCount();
	int index;

	sr_link.joined = 0;
	memset(sr_link.addresses, 0, sizeof(sr_link.addresses));
	for (index = 0; index < count; index++)
	{
		if (machine_indices[index] < LINK_MACHINES)
			sr_link.addresses[machine_indices[index]] = addresses[index];
	}
	if (!link_open())
		return;
	for (index = 0; index < LINK_MACHINES; index++)
	{
		if (sr_link.listening[index] && (!sr_link.addresses[index] || now - sr_link.heard[index] > LINK_HEARD_MS))
			sr_link.listening[index] = 0;
	}
	link_read(1);
}

void shadowrun_console_link_client_frame(int joined, unsigned long host_address, int machine_index)
{
	DWORD now = GetTickCount();

	if (!joined || !host_address || machine_index < 0 || machine_index >= LINK_MACHINES)
	{
		if (sr_link.joined)
			link_close();
		sr_link.joined = 0;
		return;
	}
	if (!sr_link.joined || sr_link.host_address != host_address)
		sr_link.last_hello = now - LINK_HELLO_MS;
	sr_link.joined = 1;
	sr_link.host_address = host_address;
	sr_link.machine_index = machine_index;
	if (now - sr_link.last_hello >= LINK_HELLO_MS)
	{
		link_send(host_address, _link_hello, machine_index, NULL, 0);
		sr_link.last_hello = now;
	}
	if (sr_link.open)
		link_read(0);
}

int shadowrun_console_link_client_joined(void)
{
	return sr_link.joined;
}

int shadowrun_console_link_clients(void)
{
	int index, count = 0;

	for (index = 0; index < LINK_MACHINES; index++)
		count += sr_link.listening[index] && sr_link.addresses[index];
	return count;
}

int shadowrun_console_link_send_state(const unsigned char *bytes, int size)
{
	int index, sent = 0;

	for (index = 0; index < LINK_MACHINES; index++)
	{
		if (sr_link.listening[index] && sr_link.addresses[index])
			sent += link_send(sr_link.addresses[index], _link_state, 0, bytes, size);
	}
	return sent;
}

int shadowrun_console_link_send_request(const unsigned char *bytes, int size)
{
	if (!sr_link.joined)
		return 0;
	return link_send(sr_link.host_address, _link_request, sr_link.machine_index, bytes, size);
}
