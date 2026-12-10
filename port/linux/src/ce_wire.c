/*
CE_WIRE.C

The pieces of Halo Custom Edition 1.0.10's network wire both sides share
(ce_wire.h), written from our own captures of its client and dedicated
server and from reading the retail binaries' behavior. No other project's
code.

  - a challenge is 32 characters 0x21 to 0x7e with a parity rule; its
    answer is worked from it and a fixed key, character by character,
    except positions 0 and 13 (anything);
  - the key agreement is Diffie-Hellman modulo 65537, base 3; the secret, as
    16 big-endian bytes, is the key of a 32-round TEA (little-endian words)
    over each payload in 8-byte blocks, a last partial block covered by
    enciphering the last 8 bytes again, a payload under 8 bytes as it is.
    A CRC32 (reflected, no final inversion; little-endian) ends each
    payload before it is enciphered.

A payload is a bit stream, least significant bit first: 11 bits of its
length in bytes, then messages, each a bit 0 and a 16-bit header (4 bits
of flags, 0xc, and the message's size with the header in bytes), then the
message's bytes (a version byte, its fields, its type last), or a bit 1
and the game's other stream (state and object updates; not read here).
Fields are big-endian.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_wire.h"

#include <string.h>

static const char transport_key[] = "3b8dd8995f7c40a9a5c5b7dd5b481341";

/* ---------- small things */

unsigned int ce_random(unsigned int *state)
{
	unsigned int x = *state ? *state : 0x9e3779b9u;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x;
	return x;
}

static unsigned char random_character(unsigned int *state)
{
	return (unsigned char)(ce_random(state) % 93 + 0x21);
}

unsigned int ce_read_u16(const unsigned char *data)
{
	return ((unsigned int)data[0] << 8) | data[1];
}

void ce_write_u16(unsigned char *data, unsigned int value)
{
	data[0] = (unsigned char)(value >> 8);
	data[1] = (unsigned char)value;
}

unsigned int ce_read_u32_le(const unsigned char *data)
{
	return (unsigned int)data[0] | ((unsigned int)data[1] << 8) | ((unsigned int)data[2] << 16) |
		((unsigned int)data[3] << 24);
}

void ce_write_u32_le(unsigned char *data, unsigned int value)
{
	data[0] = (unsigned char)value;
	data[1] = (unsigned char)(value >> 8);
	data[2] = (unsigned char)(value >> 16);
	data[3] = (unsigned char)(value >> 24);
}

/* ---------- the challenge */

int ce_challenge_valid(const unsigned char challenge[CE_CHALLENGE_SIZE])
{
	unsigned int first = challenge[0];
	unsigned int parity = 0;
	int index;

	for (index = 1; index < CE_CHALLENGE_SIZE; index++)
	{
		unsigned int previous = challenge[index - 1];

		parity ^= (((previous ^ first) ^ (unsigned int)index) & 1) ^ (previous < first ? 1 : 0) ^ (first < 0x4f ? 1 : 0);
		if ((challenge[index] & 1) != parity)
			return 0;
	}
	return 1;
}

void ce_challenge_new(unsigned int *random_state, unsigned char challenge[CE_CHALLENGE_SIZE])
{
	unsigned int parity = 0;
	int index;

	challenge[0] = random_character(random_state);
	for (index = 1; index < CE_CHALLENGE_SIZE; index++)
	{
		unsigned int previous = challenge[index - 1];
		unsigned char character = random_character(random_state);

		parity ^= (((previous ^ challenge[0]) ^ (unsigned int)index) & 1) ^ (previous < challenge[0] ? 1 : 0) ^
			(challenge[0] < 0x4f ? 1 : 0);
		if ((character & 1) != parity)
			character++;
		challenge[index] = character;
	}
}

void ce_challenge_answer(const unsigned char challenge[CE_CHALLENGE_SIZE], unsigned char response[CE_CHALLENGE_SIZE],
	unsigned int *random_state)
{
	int key_length = (int)strlen(transport_key);
	int valid = ce_challenge_valid(challenge);
	int index;

	for (index = 0; index < CE_CHALLENGE_SIZE; index++)
	{
		int earlier, picked, value;

		if (!valid || index == 0 || index == 13)
		{
			response[index] = random_character(random_state);
			continue;
		}
		earlier = (index == 1 || index == 14) ? challenge[index] : challenge[index - 1];
		picked = (transport_key[(challenge[index] + index) % key_length] + challenge[index] * index) & 31;
		value = challenge[picked] ^ transport_key[(earlier * index * 0x4647) % key_length];
		if (value < 0)
			value = -value;
		response[index] = (unsigned char)(value % 93 + 0x21);
	}
}

int ce_response_matches(const unsigned char expected[CE_CHALLENGE_SIZE], const unsigned char response[CE_CHALLENGE_SIZE])
{
	int index;

	for (index = 0; index < CE_CHALLENGE_SIZE; index++)
	{
		if (index != 0 && index != 13 && expected[index] != response[index])
			return 0;
	}
	return 1;
}

/* ---------- the key and the cipher */

unsigned int ce_power(unsigned int base, unsigned int exponent)
{
	unsigned long long result = 1;
	unsigned long long square = base % CE_MODULUS;

	while (exponent)
	{
		if (exponent & 1)
			result = result * square % CE_MODULUS;
		square = square * square % CE_MODULUS;
		exponent >>= 1;
	}
	return (unsigned int)result;
}

void ce_key_from_secret(unsigned int secret, unsigned int key[4])
{
	unsigned char bytes[16];
	int index;

	memset(bytes, 0, sizeof(bytes));
	bytes[12] = (unsigned char)(secret >> 24);
	bytes[13] = (unsigned char)(secret >> 16);
	bytes[14] = (unsigned char)(secret >> 8);
	bytes[15] = (unsigned char)secret;
	for (index = 0; index < 4; index++)
		key[index] = ce_read_u32_le(bytes + index * 4);
}

static void encipher_block(const unsigned int key[4], unsigned char *block)
{
	unsigned int v0 = ce_read_u32_le(block), v1 = ce_read_u32_le(block + 4);
	unsigned int sum = 0;
	int round;

	for (round = 0; round < 32; round++)
	{
		sum += 0x9e3779b9u;
		v0 += ((v1 << 4) + key[0]) ^ (v1 + sum) ^ ((v1 >> 5) + key[1]);
		v1 += ((v0 << 4) + key[2]) ^ (v0 + sum) ^ ((v0 >> 5) + key[3]);
	}
	ce_write_u32_le(block, v0);
	ce_write_u32_le(block + 4, v1);
}

static void decipher_block(const unsigned int key[4], unsigned char *block)
{
	unsigned int v0 = ce_read_u32_le(block), v1 = ce_read_u32_le(block + 4);
	unsigned int sum = 0xc6ef3720u;
	int round;

	for (round = 0; round < 32; round++)
	{
		v1 -= ((v0 << 4) + key[2]) ^ (v0 + sum) ^ ((v0 >> 5) + key[3]);
		v0 -= ((v1 << 4) + key[0]) ^ (v1 + sum) ^ ((v1 >> 5) + key[1]);
		sum -= 0x9e3779b9u;
	}
	ce_write_u32_le(block, v0);
	ce_write_u32_le(block + 4, v1);
}

unsigned int ce_crc32(const unsigned char *data, int length)
{
	unsigned int crc = 0xffffffffu;
	int index, bit;

	for (index = 0; index < length; index++)
	{
		crc ^= data[index];
		for (bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
	}
	return crc;
}

int ce_seal(const unsigned int key[4], const unsigned char *payload, int length, unsigned char *out, int size)
{
	int total = length + 4;
	int offset;

	if (length < 0 || total > size)
		return 0;
	memcpy(out, payload, (size_t)length);
	ce_write_u32_le(out + length, ce_crc32(payload, length));
	if (total >= 8)
	{
		for (offset = 0; offset + 8 <= total; offset += 8)
			encipher_block(key, out + offset);
		if (total % 8)
			encipher_block(key, out + total - 8);
	}
	return total;
}

int ce_open(const unsigned int key[4], const unsigned char *data, int length, unsigned char *out, int size)
{
	int offset;

	if (length < 4 || length > size)
		return -1;
	memcpy(out, data, (size_t)length);
	if (length >= 8)
	{
		if (length % 8)
			decipher_block(key, out + length - 8);
		for (offset = 0; offset + 8 <= length; offset += 8)
			decipher_block(key, out + offset);
	}
	if (ce_read_u32_le(out + length - 4) != ce_crc32(out, length - 4))
		return -1;
	return length - 4;
}

/* ---------- the bit stream */

void ce_bits_begin(struct ce_bits *bits, unsigned char *data, int size)
{
	bits->data = data;
	bits->size = size > 0 ? size : 0;
	bits->position = 0;
}

int ce_bits_left(const struct ce_bits *bits)
{
	return bits->size * 8 - bits->position;
}

int ce_bits_read(struct ce_bits *bits, int count, unsigned int *value)
{
	int index;

	if (count < 0 || count > 32 || bits->position + count > bits->size * 8)
		return 0;
	*value = 0;
	for (index = 0; index < count; index++, bits->position++)
		*value |= (unsigned int)((bits->data[bits->position >> 3] >> (bits->position & 7)) & 1) << index;
	return 1;
}

int ce_bits_write(struct ce_bits *bits, int count, unsigned int value)
{
	int index;

	if (count < 0 || count > 32 || bits->position + count > bits->size * 8)
		return 0;
	for (index = 0; index < count; index++, bits->position++)
	{
		unsigned char mask = (unsigned char)(1 << (bits->position & 7));

		if ((value >> index) & 1)
			bits->data[bits->position >> 3] |= mask;
		else
			bits->data[bits->position >> 3] &= (unsigned char)~mask;
	}
	return 1;
}

int ce_payload_messages(const unsigned char *payload, int length,
	void (*visit)(void *context, const unsigned char *message, int message_length), void *context)
{
	struct ce_bits bits;
	unsigned int total, kind, header;
	int count = 0;

	bits.data = (unsigned char *)payload;
	bits.size = length;
	bits.position = 0;
	if (!ce_bits_read(&bits, 11, &total) || (int)total != length)
		return -1;
	while (bits.size * 8 - bits.position >= 17)
	{
		unsigned char message[CE_PACKET_SIZE];
		int size, index;

		ce_bits_read(&bits, 1, &kind);
		/* (the other stream runs to the payload's end) */
		if (kind)
			break;
		ce_bits_read(&bits, 16, &header);
		size = (int)(header >> 4) - 2;
		if (size < 2 || size > (int)sizeof(message) || bits.position + size * 8 > bits.size * 8)
			return -1;
		for (index = 0; index < size; index++)
		{
			unsigned int byte;

			ce_bits_read(&bits, 8, &byte);
			message[index] = (unsigned char)byte;
		}
		if (visit)
			visit(context, message, size);
		count++;
	}
	return count;
}

int ce_payload_from_message(const unsigned char *message, int message_length, unsigned char *out, int size)
{
	struct ce_bits bits;
	int total_bits = 11 + 1 + 16 + message_length * 8;
	int total = (total_bits + 7) / 8;
	int index;

	if (message_length < 2 || message_length + 2 > 0xfff || total > size || total > 0x7ff)
		return 0;
	memset(out, 0, (size_t)total);
	bits.data = out;
	bits.size = total;
	bits.position = 0;
	ce_bits_write(&bits, 11, (unsigned int)total);
	ce_bits_write(&bits, 1, 0);
	ce_bits_write(&bits, 16, CE_MESSAGE_FLAGS | ((unsigned int)(message_length + 2) << 4));
	for (index = 0; index < message_length; index++)
		ce_bits_write(&bits, 8, message[index]);
	return total;
}
