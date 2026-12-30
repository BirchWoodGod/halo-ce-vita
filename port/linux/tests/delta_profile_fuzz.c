/*
DELTA_PROFILE_FUZZ.C

libFuzzer's entry for the readers of the site's answers about Delta
profiles (delta_profile.c): each input, ended where it ends (as the
browser's buffer ends an answer), given to every one of them.
*/

#include "../src/delta_profile.h"
#include "../src/social.h"
#include "../src/delta_services/delta_file_share.h"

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
		struct delta_file_share share;
		struct delta_file_slot files[8];
		long long bytes_used = 0;
		int count, k;

		/* (files read are ones this copy can name and check, no more than
		room for; the slots never fewer than those used) */
		count = delta_profile_parse_file_share(text, &share, &bytes_used, files, 8);
		if (count < -1 || count > 8)
			__builtin_trap();
		if (count >= 0 && (share.used < 0 || share.used > share.slots || share.quota_bytes < 0 || bytes_used < 0))
			__builtin_trap();
		for (k = 0; k < count; k++)
		{
			if (files[k].slot < 1 || files[k].size <= 0 || !files[k].title || !files[k].kind || files[k].state < 0 ||
				strlen(files[k].id) != 17 || strlen(files[k].sha256) != 64 || !files[k].name[0] ||
				strlen(files[k].name) >= sizeof(files[k].name))
				__builtin_trap();
		}
	}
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
				if (!match.playlists[index].id[0] || match.playlists[index].searching < 0 || match.playlists[index].playing < 0 ||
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
