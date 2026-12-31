/*
FILM_SHARE_RULES.H

A film shared to Files (Delta's File Share, service 13): the request that
asks for a slot and an upload ticket, and the answer's file and ticket, as
the services' /v2 has them:

	POST /v2/fileshare/files
	{"title":"halo1","kind":"film","name":<name>,"size":<bytes>,
	 "sha256":<64 hex digits>,"map":<map>}
	-> {"file_id":"f<16 hex>", ..., "upload":{"url":..., "ticket":...,
	    "expires_at":...}}
	PUT <upload.url> with the ticket in Delta-Upload: the film's bytes

The name is the player's (spaces run together, at most 32 characters,
never empty), the map the film's in the services' form (lower case:
letters, digits, spaces, _ . and -, at most 48), the size at most a film's
8 MB.

Header only, no game dependency (tools/tests/film_share_rules_test.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef FILM_SHARE_RULES_H
#define FILM_SHARE_RULES_H

#include <stdio.h>
#include <string.h>

#include "../src/json_reader.h"

enum
{
	FILM_SHARE_NAME_MOST = 32,
	FILM_SHARE_MAP_MOST = 48,
	FILM_SHARE_SIZE_MOST = 8 * 1024 * 1024,
	FILM_SHARE_FILE_ID_SIZE = 18,
	FILM_SHARE_TICKET_SIZE = 256,
	FILM_SHARE_URL_SIZE = 96,
};

/* the share's request body into out (size bytes): its length, or 0 when a
part is not one the services take (an empty name, a map with other
characters, no size or too big, a hash that is not 64 hex digits) */
static int film_share_request(char *out, int size, char const *title, char const *name, char const *map,
	long long film_size, char const *sha256)
{
	char clean_name[FILM_SHARE_NAME_MOST * 2 + 1];
	char clean_map[FILM_SHARE_MAP_MOST + 1];
	int length = 0, count = 0, index, written;
	char const *c;

	/* (the name: spaces run together, quotes and controls refused) */
	for (c = name ? name : ""; *c; c++)
	{
		unsigned char ch = (unsigned char)*c;

		if (ch < 0x20 || ch == '"' || ch == '\\' || ch >= 0x7f)
			return 0;
		if (ch == ' ' && (!length || clean_name[length - 1] == ' '))
			continue;
		if (count >= FILM_SHARE_NAME_MOST)
			return 0;
		clean_name[length++] = (char)ch;
		count++;
	}
	while (length && clean_name[length - 1] == ' ')
		length--;
	clean_name[length] = 0;
	if (!length)
		return 0;
	length = 0;
	for (c = map ? map : ""; *c; c++)
	{
		char ch = *c;

		if (ch >= 'A' && ch <= 'Z')
			ch = (char)(ch - 'A' + 'a');
		if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == '_' || ch == '.' ||
			ch == '-') || length >= FILM_SHARE_MAP_MOST)
		{
			return 0;
		}
		clean_map[length++] = ch;
	}
	clean_map[length] = 0;
	if (film_size < 1 || film_size > FILM_SHARE_SIZE_MOST)
		return 0;
	if (!sha256 || strlen(sha256) != 64)
		return 0;
	for (index = 0; index < 64; index++)
	{
		char ch = sha256[index];

		if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')))
			return 0;
	}
	if (!title || (strcmp(title, "halo1") && strcmp(title, "halo2")))
		return 0;
	written = snprintf(out, (size_t)size,
		"{\"title\":\"%s\",\"kind\":\"film\",\"name\":\"%s\",\"size\":%lld,\"sha256\":\"%s\",\"map\":\"%s\"}",
		title, clean_name, film_size, sha256, clean_map);
	return written > 0 && written < size ? written : 0;
}

/* the answer's upload object: its ticket and url */
static int film_share_read_upload(struct json *json, char *ticket, char *url)
{
	int have_ticket = 0, have_url = 0;

	if (!take(json, '{'))
		return 0;
	if (take(json, '}'))
		return 0;
	do
	{
		char key[32];

		if (!json_string(json, key, sizeof(key)) || !take(json, ':'))
			return 0;
		if (!strcmp(key, "ticket"))
			have_ticket = json_string(json, ticket, FILM_SHARE_TICKET_SIZE);
		else if (!strcmp(key, "url"))
			have_url = json_string(json, url, FILM_SHARE_URL_SIZE);
		else if (!json_skip(json, 1))
			return 0;
	} while (take(json, ','));
	return take(json, '}') && have_ticket && have_url && !strncmp(url, "/v2/fileshare/files/", 20);
}

/* the answer to a share's request (length bytes of it): its file's id,
the upload ticket and the url to put the bytes at. 1, or 0 for an answer
without them */
static int film_share_answer(char const *answer, size_t length, char *file_id, char *ticket, char *url)
{
	struct json json;
	int have_id = 0, have_upload = 0;

	json.at = answer;
	json.end = answer + length;
	if (!take(&json, '{'))
		return 0;
	if (take(&json, '}'))
		return 0;
	do
	{
		char key[32];

		if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
			return 0;
		if (!strcmp(key, "file_id"))
		{
			int index;

			have_id = json_string(&json, file_id, FILM_SHARE_FILE_ID_SIZE) && file_id[0] == 'f' &&
				strlen(file_id) == 17;
			for (index = 1; have_id && index < 17; index++)
			{
				char ch = file_id[index];

				have_id = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
			}
		}
		else if (!strcmp(key, "upload"))
			have_upload = film_share_read_upload(&json, ticket, url);
		else if (!json_skip(&json, 1))
			return 0;
	} while (take(&json, ','));
	return take(&json, '}') && have_id && have_upload;
}

#endif
