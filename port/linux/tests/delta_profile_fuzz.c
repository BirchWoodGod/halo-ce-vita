/*
DELTA_PROFILE_FUZZ.C

libFuzzer's entry for the readers of the site's answers about Delta
profiles (delta_profile.c): each input, ended where it ends (as the
browser's buffer ends an answer), given to every one of them.
*/

#include "../src/delta_profile.h"
#include "../src/social.h"

#include <stdlib.h>
#include <string.h>

static void found(void *context, const char *id, const struct delta_profile_card *card)
{
	(void)context;
	(void)id;
	(void)card;
}

int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
	static struct delta_profile profile;
	static struct social_state state;
	char *text = malloc(size + 1);
	char small[64];

	if (!text)
		return 0;
	memcpy(text, data, size);
	text[size] = 0;
	memset(&profile, 0, sizeof(profile));
	delta_profile_parse(text, &profile);
	delta_profile_parse_privacy(text, &profile);
	delta_profile_parse_clan(text, &profile);
	delta_profile_parse_cards(text, found, NULL);
	memset(&state, 0, sizeof(state));
	delta_profile_parse_social(text, &state);
	delta_profile_parse_party(text, &state);
	{
		static struct social_match match;
		int index;

		/* (what is read stays inside its fields) */
		if (delta_profile_parse_match(text, &match))
		{
			if (match.playlist_count < 0 || match.playlist_count > SOCIAL_MATCH_PLAYLISTS ||
				strlen(match.ticket) >= sizeof(match.ticket) || strlen(match.join) >= sizeof(match.join))
				__builtin_trap();
			for (index = 0; index < match.playlist_count; index++)
			{
				if (!match.playlists[index].id[0] || match.playlists[index].searching < 0 ||
					match.playlists[index].need_count < 0 || match.playlists[index].need_count > SOCIAL_MATCH_SETS)
					__builtin_trap();
				/* (playable with no sets only when it needs none) */
				if (social_match_playable(&match.playlists[index], "") != (match.playlists[index].need_count == 0))
					__builtin_trap();
			}
		}
	}
	{
		char platform[SOCIAL_SEAT_PLATFORM_SIZE];
		int seat, busy;

		/* (a seat read is one of the three, its platform inside its field
		and only for elsewhere) */
		if (delta_profile_parse_seat(text, &seat, &busy, platform, (int)sizeof(platform)))
		{
			if ((seat != SOCIAL_SEAT_HERE && seat != SOCIAL_SEAT_FREE && seat != SOCIAL_SEAT_ELSEWHERE) ||
				strlen(platform) >= sizeof(platform) || (seat != SOCIAL_SEAT_ELSEWHERE && platform[0]))
				__builtin_trap();
		}
		else if (seat != SOCIAL_SEAT_UNKNOWN || busy || platform[0])
			__builtin_trap();
	}
	{
		char fields[384];
		int length;

		/* (the input as this copy's map sets: only set names go out, and
		the fields never quote anything else) */
		length = social_match_fields(fields, (int)sizeof(fields), "", "", 1, "", "linux", text);
		if (length < 0 || strlen(fields) != (size_t)length || !strstr(fields, "\"has\": ["))
			__builtin_trap();
		if (strstr(strstr(fields, "\"has\": [") + 9, "\\") != NULL)
			__builtin_trap();
	}
	delta_profile_parse_text(text, "reason", small, (int)sizeof(small));
	delta_profile_parse_join(text, small, (int)sizeof(small));
	free(text);
	return 0;
}
