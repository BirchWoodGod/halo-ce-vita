/*
FILM_SHARE_RULES_TEST.C

A film shared to Files (port/linux/game/film_share_rules.h), for
tools/test_film_share_rules.py: "request <title> <name> <map> <size>
<sha256>" prints the body or "refused"; "answer <json>" prints the file,
ticket and url or "refused".

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <stdlib.h>

#include "film_share_rules.h"

int main(int argc, char **argv)
{
	if (argc >= 7 && !strcmp(argv[1], "request"))
	{
		char body[512];

		if (film_share_request(body, sizeof(body), argv[2], argv[3], argv[4], atoll(argv[5]), argv[6]))
			printf("%s\n", body);
		else
			printf("refused\n");
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "answer"))
	{
		char file_id[FILM_SHARE_FILE_ID_SIZE], ticket[FILM_SHARE_TICKET_SIZE], url[FILM_SHARE_URL_SIZE];

		if (film_share_answer(argv[2], strlen(argv[2]), file_id, ticket, url))
			printf("%s %s %s\n", file_id, ticket, url);
		else
			printf("refused\n");
		return 0;
	}
	return 9;
}
