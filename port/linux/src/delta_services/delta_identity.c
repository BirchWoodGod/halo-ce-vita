/*
DELTA_IDENTITY.C

Service 2, identity (delta_identity.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_identity.h"
#include "delta_titles.h"
#include "delta_social.h"
#include "../social.h"

#include <string.h>

enum
{
	GUEST_SHIFT = 62,
};

#define OWNER_MASK 0x3FFFFFFFFFFFFFFFull

static int hex_digit(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

unsigned long long delta_identity_id_of(const char *player_id)
{
	unsigned long long id = 0;
	int index;

	if (!player_id || strlen(player_id) != 32)
		return 0;
	for (index = 0; index < 32; index++)
	{
		int digit = hex_digit(player_id[index]);

		if (digit < 0)
			return 0;
		if (index < 16)
			id = id << 4 | (unsigned long long)digit;
	}
	id &= OWNER_MASK;
	/* (never 0, which is no player) */
	return id ? id : 1;
}

unsigned long long delta_identity_guest_id(unsigned long long owner, int guest)
{
	if (guest < 0 || guest >= DELTA_IDENTITY_LOCAL_PLAYERS)
		guest = 0;
	return (owner & OWNER_MASK) | (unsigned long long)guest << GUEST_SHIFT;
}

int delta_identity_guest_of(unsigned long long id)
{
	return (int)(id >> GUEST_SHIFT);
}

int delta_identity_same(unsigned long long a, unsigned long long b)
{
	return a && a == b;
}

int delta_identity_menu_name(const char *name, int length, char *out, int size)
{
	int read = 0, written = 0;

	if (!out || size <= 0)
		return 0;
	if (length > size - 1)
		length = size - 1;
	while (name && name[read] && written < length)
	{
		unsigned char c = (unsigned char)name[read++];

		if (c >= 0x80)
		{
			/* (one '?' for a whole UTF-8 character) */
			while (((unsigned char)name[read] & 0xC0) == 0x80)
				read++;
			c = '?';
		}
		else if (c < ' ' || c == 0x7F)
			c = '?';
		out[written++] = (char)c;
	}
	/* (no space at the end) */
	while (written > 0 && out[written - 1] == ' ')
		written--;
	out[written] = 0;
	return written;
}

int delta_identity_user(int title, int local, const char *local_name, struct delta_identity_user *user)
{
	const struct delta_title *row = delta_title(titles_known(title));
	const struct delta_services_backend *backend = delta_services_backend();
	int length = row && row->name_length > 0 ? row->name_length : 15;
	char tag[SOCIAL_TAG_SIZE];

	if (!user)
		return DELTA_SERVICE_BAD;
	memset(user, 0, sizeof(*user));
	if (local < 0 || local >= DELTA_IDENTITY_LOCAL_PLAYERS)
		return DELTA_SERVICE_BAD;
	user->guest = local;
	delta_identity_menu_name(local_name, length, user->name, (int)sizeof(user->name));
	if (!backend->player_id || !backend->player_id(user->player_id, (int)sizeof(user->player_id)))
	{
		user->player_id[0] = 0;
		return DELTA_SERVICE_OFFLINE;
	}
	user->id = delta_identity_guest_id(delta_identity_id_of(user->player_id), local);
	/* (the owner: the profile's Delta Tag; a guest keeps their own name) */
	if (local == 0 && delta_social_own_tag(tag, (int)sizeof(tag), user->handle, (int)sizeof(user->handle)) && tag[0])
	{
		delta_identity_menu_name(tag, length, user->name, (int)sizeof(user->name));
		user->delta = 1;
	}
	return DELTA_SERVICE_OK;
}
