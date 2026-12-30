/*
CE_WIRE.H

The pieces of Halo Custom Edition 1.0.10's network wire that both sides
work the same way: the transport's challenge and its answer, the key
agreement, the cipher with its CRC, and the framing of game messages in a
payload. Our dedicated server's side (port/common/server/host/ce_transport.c) and
our client's side (ce_client.c) use them. Written from our own captures of
Custom Edition 1.0.10's client and dedicated server and from reading the
retail binaries' behavior; see ce_wire.c for the wire.

No game types and no sockets, and only int, char and pointers cross here,
so that either ABI (the game's or the host's) can call in and the build
machine can test it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_WIRE_H
#define CE_WIRE_H

enum
{
	CE_CHALLENGE_SIZE = 32,
	/* the 1.0.10 client's version, in its connect message */
	CE_CLIENT_VERSION = 616999,
	/* a payload, at most */
	CE_PACKET_SIZE = 1400,
	/* the key agreement: Diffie-Hellman modulo this, base CE_GENERATOR */
	CE_MODULUS = 65537,
	CE_GENERATOR = 3,
	/* a game message's version byte, and its header's flags */
	CE_MESSAGE_VERSION = 1,
	CE_MESSAGE_FLAGS = 0xc,
};

/* the transport's control packets (FE FE <type>) */
enum
{
	CE_PACKET_DATA = 0x00,
	CE_PACKET_CLIENT_CHALLENGE = 0x01,
	CE_PACKET_SERVER_CHALLENGE = 0x02,
	CE_PACKET_CLIENT_RESPONSE = 0x03,
	CE_PACKET_ACCEPT = 0x04,
	CE_PACKET_ACK = 0x64,
	CE_PACKET_CLOSED = 0x68,
};

/* the next number of a small generator (xorshift) kept in *state (0 starts
it); challenges and key exponents need no more */
unsigned int ce_random(unsigned int *state);
/* a challenge meets the transport's rule (its characters' parities) */
int ce_challenge_valid(const unsigned char challenge[CE_CHALLENGE_SIZE]);
/* a new challenge that meets it */
void ce_challenge_new(unsigned int *random_state, unsigned char challenge[CE_CHALLENGE_SIZE]);
/* the answer to a challenge; positions 0 and 13 (and the whole answer to a
challenge that breaks the rule) are any characters, from *random_state */
void ce_challenge_answer(const unsigned char challenge[CE_CHALLENGE_SIZE], unsigned char response[CE_CHALLENGE_SIZE],
	unsigned int *random_state);
/* a response matches the expected one (positions 0 and 13 not compared) */
int ce_response_matches(const unsigned char expected[CE_CHALLENGE_SIZE], const unsigned char response[CE_CHALLENGE_SIZE]);
/* base to the power exponent, modulo 65537 */
unsigned int ce_power(unsigned int base, unsigned int exponent);
/* the cipher's key from the agreed secret */
void ce_key_from_secret(unsigned int secret, unsigned int key[4]);
/* the CRC added to each payload */
unsigned int ce_crc32(const unsigned char *data, int length);
/* a payload with its CRC, enciphered (length + 4 bytes into out): its
length, or 0 */
int ce_seal(const unsigned int key[4], const unsigned char *payload, int length, unsigned char *out, int size);
/* the payload of a sealed packet (its CRC checked and dropped): its
length, or -1 */
int ce_open(const unsigned int key[4], const unsigned char *data, int length, unsigned char *out, int size);
/* the messages of a payload (its game messages, not its object updates):
each message's bytes (version first, type last) to visit; the count, or -1
when the payload is malformed */
int ce_payload_messages(const unsigned char *payload, int length,
	void (*visit)(void *context, const unsigned char *message, int message_length), void *context);
/* one message as a payload: its length, or 0 */
int ce_payload_from_message(const unsigned char *message, int message_length, unsigned char *out, int size);

/* a bit stream, least significant bit first (a payload's own) */
struct ce_bits
{
	unsigned char *data;
	int size;
	int position;
};

void ce_bits_begin(struct ce_bits *bits, unsigned char *data, int size);
/* bits not yet read or written */
int ce_bits_left(const struct ce_bits *bits);
/* count bits (0 to 32): 1, else 0 when they run past the end (nothing read
or written) */
int ce_bits_read(struct ce_bits *bits, int count, unsigned int *value);
int ce_bits_write(struct ce_bits *bits, int count, unsigned int value);

/* big-endian 16-bit and little-endian 32-bit numbers */
unsigned int ce_read_u16(const unsigned char *data);
void ce_write_u16(unsigned char *data, unsigned int value);
unsigned int ce_read_u32_le(const unsigned char *data);
void ce_write_u32_le(unsigned char *data, unsigned int value);

#endif
