/*
LEGACY_GAME_KEY_RULES.H

A joined game's key, for the report of a game joined without an invite
(browser_client_report): a host of a Legacy build (OpenCE's) joined by its
address, from the list or by a server's change of game sends no carnage
report and has no invite of ours to name its game by. Its players' reports
name it by the host's address and game port instead, hashed: SHA-256 of
LEGACY_GAME_KEY_LABEL and "a.b.c.d:port", in hexadecimal. Every player who
joined the host at that address sends the same key, and the game list
merges their reports by it (list_server.py's Reports.add_client). The
address itself never leaves this machine.

Only an internet host's: one on this machine, the local network (system
link), a carrier's shared range (100.64.0.0/10, where internet play's
peers are too: the same host has another address on each player's machine)
or a link-local, multicast or reserved address has no key.

Header only, plain C: the host tests build it too.
*/

#ifndef LEGACY_GAME_KEY_RULES_H
#define LEGACY_GAME_KEY_RULES_H

#include <stdio.h>

#define LEGACY_GAME_KEY_LABEL "chupathingy legacy game v1\n"
/* the key's bytes (SHA-256's), sent as twice as many hex digits */
#define LEGACY_GAME_KEY_SIZE 32
/* the label and "255.255.255.255:65535" */
#define LEGACY_GAME_KEY_PREIMAGE_SIZE 64

/* whether an IPv4 address (first byte highest) is an internet host's */
static inline int legacy_game_key_internet(unsigned long address)
{
	unsigned long a = (address >> 24) & 0xFF, b = (address >> 16) & 0xFF;

	if (a == 0 || a == 10 || a == 127 || a >= 224)
		return 0;
	if (a == 100 && (b & 0xC0) == 64)
		return 0;
	if ((a == 169 && b == 254) || (a == 172 && (b & 0xF0) == 16) || (a == 192 && b == 168))
		return 0;
	/* (192.0.0.0/24, the protocols' own) */
	if (a == 192 && b == 0 && ((address >> 8) & 0xFF) == 0)
		return 0;
	return 1;
}

/* what is hashed for the key of the host at address and port: its length,
or 0 for a host that has none */
static inline int legacy_game_key_preimage(unsigned long address, unsigned short port, char *text, int size)
{
	int length;

	if (!port || !legacy_game_key_internet(address) || size < LEGACY_GAME_KEY_PREIMAGE_SIZE)
		return 0;
	length = snprintf(text, (size_t)size, "%s%lu.%lu.%lu.%lu:%u", LEGACY_GAME_KEY_LABEL, (address >> 24) & 0xFF,
		(address >> 16) & 0xFF, (address >> 8) & 0xFF, address & 0xFF, (unsigned)port);
	return length > 0 && length < size ? length : 0;
}

#endif
