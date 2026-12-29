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
				if (match.playlists[index].required_level < 0 || match.playlists[index].required_level > 7 ||
					match.playlists[index].level)
					__builtin_trap();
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
		char playlists[SOCIAL_MATCH_PLAYLISTS][SOCIAL_MATCH_ID_SIZE];
		int levels[SOCIAL_MATCH_PLAYLISTS], count, k;

		/* (levels read are Halo 2's, each playlist inside its field, no
		more than room for) */
		count = delta_profile_parse_ratings(text, "halo2", playlists, levels, SOCIAL_MATCH_PLAYLISTS);
		if (count > SOCIAL_MATCH_PLAYLISTS || count < -1)
			__builtin_trap();
		for (k = 0; k < count; k++)
		{
			if (levels[k] < 1 || levels[k] > 50 || !playlists[k][0] || strlen(playlists[k]) >= SOCIAL_MATCH_ID_SIZE)
				__builtin_trap();
		}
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
