"""The Delta services (port/linux/src/delta_services/, docs/delta/services.md).

- every service has its row; the ones not built yet say so, and their
  calls answer DELTA_SERVICE_NOT_YET with empty outputs;
- Halo CE is unchanged: its presence and invite requests are byte for byte
  social.c's, and a title field is added only for another title;
- identity: the 64-bit ID from the player ID, guests, the Delta Tag as the
  menus' name (cut, ASCII);
- sessions, content (Project Ark's map identity verdicts and their lines,
  as the join check said them), presence, social and playlists read a test
  backend and give the shapes the adapters show;
- the native Halo 2 core's stub table covers its 94 XOnline and 11 XNet
  calls, each with a service; Halo 3's started table is valid;
- the titles table matches titles.h, with ODST and Reach hidden.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"
INCLUDE = ROOT / "port" / "linux" / "include"
MONOCYPHER = ROOT / "port" / "third_party" / "monocypher"

PROGRAM = r"""
#include "delta_services.h"
#include "delta_titles.h"
#include "delta_identity.h"
#include "delta_sessions.h"
#include "delta_content.h"
#include "delta_presence.h"
#include "delta_social.h"
#include "delta_config_files.h"
#include "delta_playlists.h"
#include "delta_stats.h"
#include "delta_ratings.h"
#include "delta_bans.h"
#include "delta_inbox.h"
#include "delta_file_share.h"
#include "delta_achievements.h"
#include "adapters/delta_adapters.h"
#include "social.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

#define INVITE "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

/* ---------- a test backend */

static int fake_title = TITLE_HALO1;
static int fake_linked = 1;
static int fake_loaded = 1;
static int where_calls, where_open = -1, keep_calls;
static const char *fake_lobby = "";
static int fake_more, fake_act = -1, fake_act_answer = DELTA_SERVICE_WAITING;
static char fake_act_who[48];

static int title(void) { return fake_title; }
static int player_id(char *text, int size)
{
	snprintf(text, (size_t)size, "%s", "8123456789abcdef00112233445566ff");
	return 1;
}
static int linked(char *handle, int size)
{
	snprintf(handle, (size_t)size, "%s", fake_linked ? "alpaca" : "");
	return fake_linked;
}
static int state(struct social_state *out, int *serial)
{
	if (!fake_loaded)
		return DELTA_SERVICE_WAITING;
	memset(out, 0, sizeof(*out));
	snprintf(out->display, sizeof(out->display), "%s", "Alpaca \xC3\xA9 the Great Tagger");
	out->friend_count = 3;
	snprintf(out->friends[0].handle, sizeof(out->friends[0].handle), "%s", "church");
	snprintf(out->friends[0].display, sizeof(out->friends[0].display), "%s", "Church");
	out->friends[0].online = 1;
	snprintf(out->friends[1].handle, sizeof(out->friends[1].handle), "%s", "sarge");
	out->friends[1].online = 1;
	out->friends[1].playing = 1;
	snprintf(out->friends[2].handle, sizeof(out->friends[2].handle), "%s", "grif");
	out->request_count = 1;
	if (fake_more)
	{
		/* (a request in, one out, and an invite to Halo 3 kept on Delta) */
		snprintf(out->requests[0].handle, sizeof(out->requests[0].handle), "%s", "tucker");
		out->outgoing_count = 1;
		snprintf(out->outgoing[0].handle, sizeof(out->outgoing[0].handle), "%s", "caboose");
		out->invite_count = out->pending_count = 1;
		snprintf(out->invites[0].id, sizeof(out->invites[0].id), "%s", "ab12");
		snprintf(out->invites[0].from, sizeof(out->invites[0].from), "%s", "church");
		out->invites[0].title = TITLE_HALO3;
		out->pending[0] = out->invites[0];
		snprintf(out->friends[1].activity, sizeof(out->friends[1].activity), "%s", "custom");
		snprintf(out->friends[1].lobby, sizeof(out->friends[1].lobby), "%s", "invite");
	}
	*serial = 7;
	return DELTA_SERVICE_OK;
}
static int act(int which, const char *who)
{
	fake_act = which;
	snprintf(fake_act_who, sizeof(fake_act_who), "%s", who);
	return 5;
}
static int act_answer(int serial, char *link, int size, char *line, int line_size)
{
	(void)line; (void)line_size;
	if (serial == 5 && fake_act_answer == DELTA_SERVICE_OK && fake_act == DELTA_SOCIAL_ACT_INVITE_ACCEPT)
		snprintf(link, (size_t)size, "%s", "halo-invite:test");
	return fake_act_answer;
}
static void where(int in_game, int open) { (void)in_game; where_open = open; where_calls++; }
static void keep(void) { keep_calls++; }
static int match(struct social_match *out, int *serial)
{
	memset(out, 0, sizeof(*out));
	out->playlist_count = 2;
	snprintf(out->playlists[0].id, sizeof(out->playlists[0].id), "%s", "team_slayer");
	snprintf(out->playlists[0].name, sizeof(out->playlists[0].name), "%s", "Team Slayer");
	out->playlists[0].teams = 2;
	out->playlists[0].maximum = 8;
	snprintf(out->playlists[1].id, sizeof(out->playlists[1].id), "%s", "ffa");
	snprintf(out->playlists[1].name, sizeof(out->playlists[1].name), "%s", "Free for All");
	/* (a level the site said for this copy's player, and Halo 2's hopper rules) */
	out->playlists[1].level = 12;
	out->playlists[1].required_level = 3;
	out->playlists[1].always_listed = 1;
	*serial = 1;
	return 1;
}
static const char *lobby(void) { return fake_lobby; }

static const struct delta_services_backend backend =
	{ .title = title, .player_id = player_id, .profile_linked = linked, .social_state = state, .social_where = where,
	  .social_keep = keep, .match_state = match, .lobby_playlist = lobby, .social_act = act,
	  .social_act_answer = act_answer };

int main(void)
{
	char a[512], b[512], text[256];
	int service, count, n;

	/* (no backend: offline, Halo 1) */
	CHECK(delta_title_current() == TITLE_HALO1, "no backend is Halo 1");
	{
		struct delta_identity_user user;
		CHECK(delta_identity_user(TITLE_HALO2, 0, "Spartan", &user) == DELTA_SERVICE_OFFLINE, "no backend: offline");
		CHECK(!strcmp(user.name, "Spartan") && !user.id, "offline keeps the local name");
	}
	delta_services_use(&backend);

	/* ---------- the table */
	for (service = 1; service < NUMBER_OF_DELTA_SERVICES; service++)
	{
		const struct delta_service_row *row = delta_service_row(service);
		CHECK(row && row->service == service && row->key[0] && row->name[0], "each service has its row");
		/* (bans and messages promise nothing: no voice messages, ever) */
		if (row && row->status != DELTA_SERVICE_LIVE && service != DELTA_SERVICE_BANS && service != DELTA_SERVICE_INBOX)
			CHECK(delta_service_not_yet(service)[0], "a service not done says what's coming");
	}
	CHECK(!delta_service_not_yet(DELTA_SERVICE_INBOX)[0], "messages: no voice messages promised");
	CHECK(!delta_service_row(0) && !delta_service_row(NUMBER_OF_DELTA_SERVICES), "no row past the ends");
	CHECK(!strcmp(delta_service_result_text(DELTA_SERVICE_NOT_YET), "not yet"), "result words");

	/* ---------- titles */
	for (n = 0; n < NUMBER_OF_TITLES; n++)
	{
		const struct delta_title *row = delta_title(n);
		/* (titles.h reads 0 as Halo 1's row) */
		CHECK(row && (n == 0 || (!strcmp(row->key, titles_key(n)) && !strcmp(row->tag, titles_tag(n)) &&
			!strcmp(row->name, titles_name(n)))), "the table is titles.h's");
		CHECK(n == 0 || n == DELTA_TITLE_ODST || !row->hidden, "every mode's title shows (ODST's hidden)");
	}
	CHECK(delta_title(DELTA_TITLE_ODST)->hidden && delta_title(DELTA_TITLE_REACH)->hidden, "ODST and Reach hidden");
	for (n = 0; delta_title_at(n, 0); n++)
		CHECK(!delta_title_at(n, 0)->hidden, "a list leaves the hidden out");
	CHECK(n == 5 && delta_title_at(6, 1) && !delta_title_at(7, 1), "five shown, seven with the hidden");
	CHECK(delta_title_by_console_id(0x4D530064ul)->title == TITLE_HALO2, "Halo 2's console title ID");
	CHECK(delta_title_by_console_id(0x4D5307E6ul)->title == TITLE_HALO3, "Halo 3's console title ID");
	CHECK(!delta_title_by_console_id(0) && !delta_title_by_console_id(0x12345678ul), "no title for another ID");

	/* ---------- Halo CE unchanged: byte for byte */
	CHECK(social_presence_fields(a, sizeof(a), INVITE) > 0, "social.c's presence");
	CHECK(delta_presence_fields(b, sizeof(b), TITLE_HALO1, DELTA_ACTIVITY_MULTIPLAYER, INVITE) == (int)strlen(a) &&
		!strcmp(a, b), "Halo 1's presence is social.c's, byte for byte");
	CHECK(delta_presence_fields(b, sizeof(b), TITLE_UNKNOWN, DELTA_ACTIVITY_MENUS, INVITE) > 0 && !strcmp(a, b),
		"no title's presence is Halo 1's");
	CHECK(delta_presence_fields(b, sizeof(b), TITLE_HALO1, 0, "") == -1,
		"Halo 1 sends no presence with no invite and no activity, as before");
	CHECK(delta_presence_fields(b, sizeof(b), TITLE_HALO1, DELTA_ACTIVITY_MENUS, "") > 0 &&
		!strcmp(b, "\"activity\": \"menus\""), "Halo 1 without an invite: its activity alone");
	CHECK(delta_presence_fields_lobby(b, sizeof(b), TITLE_HALO1, DELTA_ACTIVITY_MULTIPLAYER, INVITE, DELTA_LOBBY_INVITE) ==
		(int)strlen(a) && !strcmp(a, b), "Halo 1 says no lobby: social.c's, byte for byte");
	CHECK(delta_presence_fields_lobby(b, sizeof(b), TITLE_HALO2, DELTA_ACTIVITY_CUSTOM, INVITE, DELTA_LOBBY_FRIENDS) > 0 &&
		strstr(b, "\"activity\": \"custom\"") && strstr(b, "\"lobby\": \"friends\""), "Halo 2's custom game and its lobby");
	CHECK(delta_presence_fields_lobby(b, sizeof(b), TITLE_HALO2, DELTA_ACTIVITY_MATCHMAKING, "", DELTA_LOBBY_NONE) > 0 &&
		strstr(b, "\"matchmaking\"") && !strstr(b, "lobby"), "matchmaking, no lobby said");
	CHECK(delta_presence_lobby_of("invite") == DELTA_LOBBY_INVITE && delta_presence_lobby_of("party") == DELTA_LOBBY_NONE &&
		delta_presence_activity_of("custom") == DELTA_ACTIVITY_CUSTOM && delta_presence_activity_of("x") == DELTA_ACTIVITY_NONE,
		"lobby and activity keys read back");
	{
		struct delta_presence_schedule schedule;

		memset(&schedule, 0, sizeof(schedule));
		CHECK(delta_presence_due(&schedule, "\"activity\": \"menus\"", 1000), "the first presence goes at once");
		CHECK(!delta_presence_due(&schedule, "\"activity\": \"menus\"", 2000), "the same, soon: not again");
		CHECK(!delta_presence_due(&schedule, "\"activity\": \"custom\"", 5000), "a change within 10 s waits");
		CHECK(delta_presence_due(&schedule, "\"activity\": \"custom\"", 11000), "the change goes 10 s on");
		CHECK(!delta_presence_due(&schedule, "\"activity\": \"custom\"", 60000), "no change: none before the heartbeat");
		CHECK(delta_presence_due(&schedule, "\"activity\": \"custom\"", 71000), "the 60 s heartbeat");
		delta_presence_restart(&schedule);
		CHECK(delta_presence_due(&schedule, "\"activity\": \"custom\"", 71500), "started over: at once");
	}
	CHECK(delta_presence_fields(b, sizeof(b), TITLE_HALO1, 0, "nothex") == -1, "a bad invite: nothing");
	CHECK(social_invite_fields(a, sizeof(a), "church", INVITE) > 0, "social.c's invite");
	CHECK(delta_social_invite_fields(b, sizeof(b), TITLE_HALO1, "church", INVITE) == (int)strlen(a) && !strcmp(a, b),
		"Halo 1's invite is social.c's, byte for byte");
	CHECK(social_invite_fields(a, sizeof(a), "church", "") > 0 &&
		delta_social_invite_fields(b, sizeof(b), TITLE_HALO2, "church", "") > 0 && !strcmp(a, b),
		"an invite with no game names no title");
	/* (a party's go, as browser.c makes it: Halo 1's social.c's alone) */
	CHECK(social_party_fields(a, sizeof(a), "go", INVITE, "", "pc_macos") > 0, "social.c's party go");
	snprintf(b, sizeof(b), "%s", a);
	CHECK(delta_title_append_field(b, sizeof(b), TITLE_HALO1) == (int)strlen(a) && !strcmp(a, b),
		"Halo 1's party go is social.c's, byte for byte");
	snprintf(b, sizeof(b), "%s", a);
	CHECK(delta_title_append_field(b, sizeof(b), TITLE_HALO2) > (int)strlen(a) && !strncmp(a, b, strlen(a)) &&
		!strcmp(b + strlen(a), ", \"title\": \"halo2\""), "Halo 2's party go: the same, then its title");
	snprintf(a, sizeof(a), "%s", "\"x\": 1");
	CHECK(delta_title_append_field(a, sizeof(a), TITLE_HALO1) == 6 && !strcmp(a, "\"x\": 1"), "Halo 1 adds nothing");
	CHECK(delta_title_append_field(a, sizeof(a), TITLE_STUBBS) == 6, "a title that says none adds nothing");

	/* ---------- another title says it */
	CHECK(delta_title_append_field(a, sizeof(a), TITLE_HALO2) > 6 && !strcmp(a, "\"x\": 1, \"title\": \"halo2\""),
		"Halo 2 adds its title");
	snprintf(a, sizeof(a), "%s", "\"x\": 1");
	CHECK(delta_title_append_field(a, 12, TITLE_HALO2) == -1 && !strcmp(a, "\"x\": 1"), "no room: as it was");
	CHECK(delta_presence_fields(b, sizeof(b), TITLE_HALO2, DELTA_ACTIVITY_CAMPAIGN, "") > 0 &&
		!strcmp(b, "\"title\": \"halo2\", \"activity\": \"campaign\""), "Halo 2's presence without a game");
	CHECK(delta_presence_fields(b, sizeof(b), TITLE_HALO3, DELTA_ACTIVITY_MULTIPLAYER, INVITE) > 0 &&
		!strcmp(b, "\"invite\": \"" INVITE "\", \"title\": \"halo3\", \"activity\": \"multiplayer\""),
		"Halo 3's presence with its game");
	CHECK(delta_social_invite_fields(b, sizeof(b), TITLE_HALO2, "church", INVITE) > 0 &&
		!strcmp(b, "\"to\": \"church\", \"invite\": \"" INVITE "\", \"title\": \"halo2\""), "Halo 2's invite names it");
	{
		struct delta_presence_detail detail;

		memset(&detail, 0, sizeof(detail));
		detail.stage = "playing";
		detail.difficulty = "legendary";
		detail.coop = 1;
		CHECK(delta_presence_detail_fields(b, sizeof(b), TITLE_HALO3, &detail) > 0 &&
			!strcmp(b, ", \"stage\": \"playing\", \"difficulty\": \"legendary\", \"coop\": true"), "Halo 3's presence detail");
		CHECK(delta_presence_detail_fields(b, sizeof(b), TITLE_HALO1, &detail) == 0 && !b[0], "Halo 1 says no detail");
		detail.map = "Last Resort";
		CHECK(delta_presence_detail_fields(b, sizeof(b), TITLE_HALO3, &detail) == -1 && !b[0], "a detail that is not a key: none");
		detail.map = "zanzibar";
		CHECK(delta_presence_detail_fields(b, 20, TITLE_HALO3, &detail) == -1 && !b[0], "no room: none");
		CHECK(delta_presence_activity_of("forge") == DELTA_ACTIVITY_FORGE && delta_presence_activity_of("theater") == DELTA_ACTIVITY_THEATER &&
			!strcmp(delta_presence_activity_words(DELTA_ACTIVITY_FORGE), "Forge"), "Halo 3's Forge and Theater activities");
	}
	delta_presence_line(TITLE_HALO2, DELTA_ACTIVITY_CAMPAIGN, text, sizeof(text));
	CHECK(!strcmp(text, "Project Ark (Halo 2) \xC2\xB7 Campaign"), "a friend's presence line");
	delta_presence_line(TITLE_HALO1, 0, text, 7);
	CHECK(!strcmp(text, "Halo"), "a presence line cut whole");

	/* ---------- identity */
	CHECK(delta_identity_id_of("8123456789abcdef00112233445566ff") == 0x0123456789abcdefull, "the ID's first 8 bytes");
	CHECK(!delta_identity_id_of("8123") && !delta_identity_id_of("zz23456789abcdef00112233445566ff"), "not an ID");
	{
		unsigned long long owner = 0x0123456789abcdefull;
		unsigned long long g1 = delta_identity_guest_id(owner, 1), g3 = delta_identity_guest_id(owner, 3);
		CHECK(g1 != owner && g3 != g1 && delta_identity_guest_of(g1) == 1 && delta_identity_guest_of(g3) == 3 &&
			!delta_identity_guest_of(owner), "guests have their own IDs");
		CHECK(!delta_identity_same(g1, owner) && delta_identity_same(owner, owner), "a guest is not the owner");
	}
	CHECK(delta_identity_menu_name("Alpaca \xC3\xA9 the Great Tagger", 15, text, sizeof(text)) == 15 &&
		!strcmp(text, "Alpaca ? the Gr"), "a Delta Tag as the menus' name");
	CHECK(delta_identity_menu_name("Sarge   ", 15, text, sizeof(text)) == 5, "no space at the end");
	{
		struct delta_identity_user user;
		CHECK(delta_identity_user(TITLE_HALO2, 0, "Spartan", &user) == DELTA_SERVICE_OK, "the owner");
		CHECK(user.delta && !strcmp(user.name, "Alpaca ? the Gr") && !strcmp(user.handle, "alpaca") &&
			user.id == 0x0123456789abcdefull, "the owner's Delta Tag and ID");
		CHECK(delta_identity_user(TITLE_HALO2, 2, "Guest Two", &user) == DELTA_SERVICE_OK && !user.delta &&
			!strcmp(user.name, "Guest Two") && delta_identity_guest_of(user.id) == 2, "a guest keeps their name");
		CHECK(delta_identity_user(TITLE_HALO2, 4, "", &user) == DELTA_SERVICE_BAD, "four local players at most");
		fake_linked = 0;
		CHECK(delta_identity_user(TITLE_HALO2, 0, "Spartan", &user) == DELTA_SERVICE_OK && !user.delta &&
			!strcmp(user.name, "Spartan") && user.id, "no profile: the local name, the key's ID");
		fake_linked = 1;
	}

	/* ---------- sessions */
	CHECK(delta_session_join_link(INVITE, text, sizeof(text)) > 0 && !strcmp(text, "halo://join/" INVITE), "join link");
	CHECK(delta_session_join_link("nope", text, sizeof(text)) == -1 && !text[0], "no link for a bad invite");
	CHECK(delta_session_list_query(TITLE_HALO1, text, sizeof(text)) == 0 && !text[0], "Halo 1 asks as today");
	CHECK(delta_session_list_query(TITLE_HALO2, text, sizeof(text)) > 0 && !strcmp(text, "title=halo2"), "Halo 2's");
	CHECK(delta_session_listed_for(TITLE_UNKNOWN, TITLE_HALO1) && !delta_session_listed_for(TITLE_HALO2, TITLE_HALO1) &&
		delta_session_listed_for(TITLE_HALO2, TITLE_HALO2), "each title lists its own");
	{
		struct delta_session session;
		memset(&session, 0, sizeof(session));
		session.players = 5;
		session.maximum_players = 16;
		delta_session_slots(&session, 2);
		CHECK(session.public_open == 9 && session.private_open == 2, "open slots");
		CHECK(delta_session_create_matchmade(TITLE_HALO2, "ts", &session) == DELTA_SERVICE_NOT_YET, "matchmade: not yet");
	}

	/* ---------- content (Project Ark's map identity) */
	{
		unsigned long xbox = delta_content_identity(DELTA_CONTENT_KIND_XBOX, 0x1234, 0x56);
		unsigned long mcc = delta_content_identity(DELTA_CONTENT_KIND_MCC, 0x1234, 0x56);
		unsigned long other_map = delta_content_identity(DELTA_CONTENT_KIND_MCC, 0x4321, 0x56);
		unsigned long other_shared = delta_content_identity(DELTA_CONTENT_KIND_MCC, 0x1234, 0x65);

		CHECK(xbox == (1ul << 28 | 0x1234ul << 12 | 0x56), "an identity's parts");
		CHECK(delta_content_check(TITLE_HALO2, mcc, mcc) == DELTA_CONTENT_SAME, "same files");
		CHECK(delta_content_check(TITLE_HALO2, 0, mcc) == DELTA_CONTENT_NOT_CHECKED, "an older host: not checked");
		CHECK(delta_content_check(TITLE_HALO2, mcc, 0) == DELTA_CONTENT_NOT_CHECKED, "ours not known: not checked");
		CHECK(delta_content_check(TITLE_HALO1, mcc, xbox) == DELTA_CONTENT_NOT_CHECKED, "Halo CE checks its own way");
		CHECK(delta_content_check(TITLE_HALO2, mcc, xbox) == DELTA_CONTENT_OTHER_FILES, "other files");
		CHECK(delta_content_check(TITLE_HALO2, other_map, mcc) == DELTA_CONTENT_OTHER_MAP, "another map version");
		CHECK(delta_content_check(TITLE_HALO3, other_shared, mcc) == DELTA_CONTENT_OTHER_SHARED, "another shared.map");
		CHECK(!delta_content_refused(DELTA_CONTENT_SAME) && !delta_content_refused(DELTA_CONTENT_NOT_CHECKED) &&
			delta_content_refused(DELTA_CONTENT_OTHER_FILES), "which keep the player out");
		delta_content_refusal(TITLE_HALO2, DELTA_CONTENT_OTHER_FILES, mcc, xbox, "Zanzibar", text, sizeof(text));
		CHECK(!strcmp(text, "This server uses MCC's Halo 2 files. Yours are the Xbox files."), "MCC host, Xbox client");
		delta_content_refusal(TITLE_HALO2, DELTA_CONTENT_OTHER_FILES, xbox, mcc, "Zanzibar", text, sizeof(text));
		CHECK(!strcmp(text, "This server uses the Xbox Halo 2 files. Yours are the MCC files."), "the reverse");
		delta_content_refusal(TITLE_HALO3, DELTA_CONTENT_OTHER_FILES, mcc,
			delta_content_identity(DELTA_CONTENT_KIND_XBOX360, 1, 1), "Guardian", text, sizeof(text));
		CHECK(!strcmp(text, "This server uses MCC's Halo 3 files. Yours are the Xbox 360 files."), "Halo 3's");
		delta_content_refusal(TITLE_HALO2, DELTA_CONTENT_OTHER_MAP, other_map, mcc, "Zanzibar", text, sizeof(text));
		CHECK(!strcmp(text, "This server has a different version of Zanzibar."), "map version line");
		delta_content_refusal(TITLE_HALO2, DELTA_CONTENT_OTHER_SHARED, other_shared, mcc, "Zanzibar", text, sizeof(text));
		CHECK(!strcmp(text, "This server has a different version of Halo 2's shared.map."), "shared.map line");
		CHECK(delta_content_refusal(TITLE_HALO2, DELTA_CONTENT_SAME, mcc, mcc, "", text, sizeof(text)) == 0 && !text[0],
			"no line when it joins");
		CHECK(delta_content_other_set_playable(TITLE_HALO2, xbox, mcc, "lockout") &&
			delta_content_other_set_playable(TITLE_HALO2, mcc, xbox, "zanzibar"), "a measured map: both sets join");
		CHECK(delta_content_other_set_playable(TITLE_HALO2, mcc, xbox, "containment"), "a map pack's map: both sets join");
		CHECK(!delta_content_other_set_playable(TITLE_HALO2, mcc, xbox, "needle") &&
			!delta_content_other_set_playable(TITLE_HALO2, xbox, mcc, "street_sweeper"), "a map the Xbox never had: refused");
		CHECK(!delta_content_other_set_playable(TITLE_HALO2, other_map, mcc, "lockout") &&
			!delta_content_other_set_playable(TITLE_HALO2, mcc, mcc, "lockout"), "the same set: the plain check");
		{
			unsigned long x360 = delta_content_identity(DELTA_CONTENT_KIND_XBOX360, 0x1234, 0x56);

			CHECK(delta_content_other_set_playable(TITLE_HALO3, mcc, x360, "guardian") &&
				delta_content_other_set_playable(TITLE_HALO3, x360, mcc, "riverworld"), "Halo 3: a measured map, both sets join");
			CHECK(!delta_content_other_set_playable(TITLE_HALO3, mcc, x360, "sandbox"), "Halo 3: a map the 360 files lack: refused");
			CHECK(!delta_content_other_set_playable(TITLE_HALO3, x360, mcc, "cyberdyne"),
				"Halo 3: a map whose pieces are made in another order: refused");
			CHECK(!delta_content_other_set_playable(TITLE_HALO3, xbox, mcc, "guardian"),
				"Halo 3: Halo 2's Xbox kind is no Halo 3 set");
			CHECK(!delta_content_other_set_playable(TITLE_HALO2, x360, mcc, "lockout"), "Halo 2: the 360's kind is no Halo 2 set");
			CHECK(!delta_content_other_set_playable(TITLE_HALO3, x360, x360, "guardian"), "Halo 3: the same set: the plain check");
		}
		CHECK(!delta_content_other_set_playable(TITLE_HALO2, xbox, mcc, NULL), "no map named: refused");
		CHECK(delta_content_map_sets(TITLE_HALO2, "ts", text, sizeof(text)) == DELTA_SERVICE_NOT_YET, "map sets: not yet");
	}

	/* ---------- content: custom maps (their whole identity in the map name) */
	{
		struct delta_content_custom host, mine, got;
		unsigned long stock = delta_content_identity(DELTA_CONTENT_KIND_MCC, 0x1234, 0x56);
		unsigned long custom = DELTA_CONTENT_CUSTOM | delta_content_identity(DELTA_CONTENT_KIND_MCC, 0xABCD, 0x56);
		char name[128];
		int k;

		memset(&host, 0, sizeof(host));
		host.title = TITLE_HALO3;
		host.workshop_id = 3837531017ull;
		host.version[0] = 1; host.version[1] = 0; host.version[2] = 1;
		for (k = 0; k < 32; k++)
			host.digest[k] = (unsigned char)(k * 7 + 1);
		mine = host;
		memset(name, 0x5A, sizeof(name));
		strcpy(name, "levels\\multi\\coldsnap\\coldsnap");
		CHECK(delta_content_custom_pack(name, &host) == 1, "packed");
		CHECK(!strcmp(name, "levels\\multi\\coldsnap\\coldsnap"), "the name itself kept");
		CHECK((unsigned char)name[64] == 'C' && (unsigned char)name[65] == 'M' && name[66] == 1 && name[67] == TITLE_HALO3,
			"its marks");
		CHECK((unsigned char)name[68] == (3837531017ull & 0xFF) && name[76] == 1 && name[78] == 0 && name[80] == 1,
			"little-endian id and version");
		for (k = 116; k < 128 && !name[k]; k++)
			;
		CHECK(k == 128, "zeros after the digest");
		CHECK(delta_content_custom_unpack(name, &got) == 1 && !memcmp(&got, &host, sizeof(got)), "unpacked the same");
		CHECK(delta_content_custom_pack(name, NULL) == 0 && !delta_content_custom_unpack(name, &got), "cleared: none");
		memset(name, 'x', 70);
		name[70] = 0;
		CHECK(delta_content_custom_pack(name, &host) == 0 && name[64] == 'x', "a name too long: nothing written");
		CHECK(!delta_content_custom_unpack(NULL, &got) && !delta_content_custom_unpack(name, &got), "nothing to read");

		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host, custom, &mine) == DELTA_CONTENT_SAME, "the same map");
		CHECK(delta_content_custom_check(TITLE_HALO3, stock, NULL, stock, NULL) == DELTA_CONTENT_SAME,
			"stock on both: the stock check");
		CHECK(delta_content_custom_check(TITLE_HALO3, 0, NULL, stock, NULL) == DELTA_CONTENT_NOT_CHECKED,
			"stock, an older host: as before");
		CHECK(delta_content_custom_check(TITLE_HALO3, 0, NULL, custom, &mine) == DELTA_CONTENT_CUSTOM_UNCHECKED,
			"custom, a host of 0: refused");
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, NULL, custom, &mine) == DELTA_CONTENT_CUSTOM_UNCHECKED,
			"the custom bit with no identity: refused");
		CHECK(delta_content_custom_check(TITLE_HALO2, custom, &host, custom, &mine) == DELTA_CONTENT_CUSTOM_UNCHECKED,
			"another title's identity: refused");
		CHECK(delta_content_custom_check(TITLE_HALO3, stock, NULL, custom, &mine) == DELTA_CONTENT_CUSTOM_STOCK,
			"a stock host, a custom map here");
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host, stock, NULL) == DELTA_CONTENT_CUSTOM_STOCK,
			"a custom host, the stock map here");
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host, 0, &mine) == DELTA_CONTENT_CUSTOM_UNCHECKED,
			"ours unread: refused");
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host,
			DELTA_CONTENT_CUSTOM | delta_content_identity(DELTA_CONTENT_KIND_XBOX360, 0xABCD, 0x56), &mine) ==
			DELTA_CONTENT_OTHER_FILES, "another set");
		mine.workshop_id = 1;
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host, custom, &mine) == DELTA_CONTENT_CUSTOM_OTHER_ITEM,
			"another item");
		mine = host;
		mine.version[2] = 0;
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host, custom, &mine) == DELTA_CONTENT_CUSTOM_OTHER_VERSION,
			"another version");
		delta_content_custom_refusal(TITLE_HALO3, DELTA_CONTENT_CUSTOM_OTHER_VERSION, custom, &host, custom, &mine,
			"Coldsnap", text, sizeof(text));
		CHECK(!strcmp(text, "This server has version 1.0.1 of Coldsnap. Yours is 1.0.0."), "the version line");
		mine = host;
		mine.digest[31] ^= 1;
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host, custom, &mine) == DELTA_CONTENT_CUSTOM_OTHER_COPY,
			"another copy");
		CHECK(delta_content_custom_check(TITLE_HALO3, custom, &host, custom ^ 1, &host) == DELTA_CONTENT_OTHER_SHARED,
			"another shared.map");
		CHECK(delta_content_custom_check(TITLE_HALO1, custom, &host, custom, &host) == DELTA_CONTENT_NOT_CHECKED,
			"Halo CE: its own check");
		for (k = DELTA_CONTENT_CUSTOM_UNCHECKED; k <= DELTA_CONTENT_CUSTOM_OTHER_COPY; k++)
			CHECK(delta_content_refused(k) && delta_content_custom_refusal(TITLE_HALO3, k, custom, &host, custom, &mine,
				"Coldsnap", text, sizeof(text)) > 0, "each custom verdict refuses, with a line");
		delta_content_custom_refusal(TITLE_HALO3, DELTA_CONTENT_CUSTOM_UNCHECKED, 0, NULL, custom, &mine, "Coldsnap",
			text, sizeof(text));
		CHECK(!strcmp(text, "This server's custom map can't be checked. The host needs a newer version of the game."),
			"the unchecked line");
		delta_content_custom_refusal(TITLE_HALO3, DELTA_CONTENT_CUSTOM_OTHER_ITEM, custom, &host, custom, &mine,
			"Coldsnap", text, sizeof(text));
		CHECK(!strcmp(text, "This server's Coldsnap is a different map (Workshop item 3837531017)."), "the item line");
		delta_content_refusal(TITLE_HALO3, DELTA_CONTENT_OTHER_FILES, custom,
			DELTA_CONTENT_CUSTOM | delta_content_identity(DELTA_CONTENT_KIND_XBOX360, 1, 1), "Coldsnap", text,
			sizeof(text));
		CHECK(!strcmp(text, "This server uses MCC's Halo 3 files. Yours are the Xbox 360 files."),
			"the custom bit kept out of the files' line");
	}

	/* ---------- social */
	{
		struct delta_social_friend rows[8];
		struct delta_social_summary summary;

		where_calls = keep_calls = 0;
		count = delta_social_friends(TITLE_HALO2, rows, 8);
		CHECK(count == 3 && keep_calls > 0, "the friends, still wanted while read");
		delta_social_summarize(&summary);
		CHECK(where_calls == 0, "a read says nothing of where the player is");
		/* (a friends screen: told once as it opens, once as it closes) */
		for (n = 0; n < 4; n++)
			delta_social_screen(1);
		CHECK(where_calls == 1 && where_open == 1, "a friends screen opening: told once");
		delta_social_friends(TITLE_HALO2, rows, 8);
		delta_social_screen(1);
		CHECK(where_calls == 1, "reads while it's open: nothing more said");
		delta_social_screen(0);
		delta_social_screen(0);
		CHECK(where_calls == 2 && where_open == 0, "closing: told once");
		CHECK(!strcmp(rows[0].name, "Church") && rows[0].online && !strcmp(rows[0].status, "Online"), "a friend online");
		CHECK(!strcmp(rows[1].name, "sarge") && !strcmp(rows[1].status, "In a game"), "a friend in a game");
		CHECK(!strcmp(rows[2].status, "Offline"), "a friend offline");
		CHECK(delta_social_friends(TITLE_HALO2, rows, 2) == 2, "no more than asked");
		delta_social_summarize(&summary);
		delta_social_summary_line(&summary, text, sizeof(text));
		CHECK(summary.state == DELTA_SERVICE_OK && summary.online == 2 && summary.requests == 1 &&
			!strcmp(text, "2 of 3 friends online"), "the summary");
		fake_linked = 0;
		CHECK(delta_social_friends(TITLE_HALO2, rows, 8) == DELTA_SERVICE_OFFLINE, "no profile: offline");
		delta_social_summarize(&summary);
		delta_social_summary_line(&summary, text, sizeof(text));
		CHECK(!strcmp(text, "Not signed in to Delta"), "the offline line");
		fake_linked = 1;
		CHECK(delta_social_messages(TITLE_HALO2) == 0, "messages: none from a site that sends none");
		CHECK(delta_social_own_tag(text, sizeof(text), a, 24) == 1 && !strcmp(a, "alpaca"), "own tag");

		/* (Halo 2's FRIENDS: everyone with the game's own flags, invites first) */
		{
			struct delta_social_friend people[16];
			struct delta_social_invite invites[4];

			fake_more = 1;
			count = delta_social_people(TITLE_HALO2, people, 16);
			CHECK(count == 5, "invites, requests in, online, offline, requests out");
			CHECK(count == 5 && !strcmp(people[0].handle, "church") && (people[0].flags & DELTA_FRIEND_INVITE_OTHER) &&
				!(people[0].flags & DELTA_FRIEND_INVITE_HERE) && !strcmp(people[0].invite, "ab12") &&
				!strcmp(people[0].status, "Invited you to Halo 3"), "an invite to another title first");
			CHECK(count == 5 && !strcmp(people[1].handle, "tucker") && people[1].flags == DELTA_FRIEND_REQUEST_IN &&
				!strcmp(people[1].status, "Wants to be your friend"), "a request in");
			CHECK(count == 5 && !strcmp(people[2].handle, "sarge") && (people[2].flags & DELTA_FRIEND_ONLINE) &&
				(people[2].flags & DELTA_FRIEND_PLAYING) && strstr(people[2].status, "Invite only"), "a friend online, invite only");
			CHECK(count == 5 && !strcmp(people[3].handle, "grif") && !(people[3].flags & DELTA_FRIEND_ONLINE), "offline");
			CHECK(count == 5 && !strcmp(people[4].handle, "caboose") && people[4].flags == DELTA_FRIEND_REQUEST_OUT,
				"a request out last");
			CHECK(delta_social_flags(TITLE_HALO3, "church") & DELTA_FRIEND_INVITE_HERE, "the invite is Halo 3's own there");
			CHECK(delta_social_pending(TITLE_HALO2, invites, 4) == 1 && !strcmp(invites[0].id, "ab12") &&
				!strcmp(invites[0].handle, "church") && invites[0].title == TITLE_HALO3, "the invite kept on Delta");

			/* (an action: asked, waited on, answered) */
			CHECK(delta_social_act(DELTA_SOCIAL_ACT_ADD, "no spaces!", text, sizeof(text)) == DELTA_SERVICE_BAD,
				"a bad handle: nothing sent");
			CHECK(delta_social_act(DELTA_SOCIAL_ACT_INVITE_ACCEPT, "nothex", text, sizeof(text)) == DELTA_SERVICE_BAD,
				"a bad invite ID: nothing sent");
			CHECK(delta_social_act(DELTA_SOCIAL_ACT_INVITE, "sarge", text, sizeof(text)) == DELTA_SERVICE_WAITING &&
				fake_act == DELTA_SOCIAL_ACT_INVITE && !strcmp(fake_act_who, "sarge"), "an invite sent");
			fake_act_answer = DELTA_SERVICE_WAITING;
			CHECK(delta_social_act_answer(a, sizeof(a), text, sizeof(text)) == DELTA_SERVICE_WAITING, "waiting");
			fake_act_answer = DELTA_SERVICE_OK;
			CHECK(delta_social_act_answer(a, sizeof(a), text, sizeof(text)) == DELTA_SERVICE_OK, "answered");
			CHECK(delta_social_act_answer(a, sizeof(a), text, sizeof(text)) == DELTA_SERVICE_BAD, "answered once");
			CHECK(delta_social_flags(TITLE_HALO2, "sarge") & DELTA_FRIEND_INVITE_SENT, "the invite sent is flagged");
			CHECK(delta_social_act(DELTA_SOCIAL_ACT_INVITE_ACCEPT, "ab12", text, sizeof(text)) == DELTA_SERVICE_WAITING &&
				delta_social_act_answer(a, sizeof(a), text, sizeof(text)) == DELTA_SERVICE_OK && !strcmp(a, "halo-invite:test"),
				"an invite accepted: its join link");
			fake_more = 0;
		}
	}

	/* ---------- one profile on two machines: the site's refusal, as it says it */
	CHECK(!strcmp(social_party_refusal("other_machine", 409), "You're playing on another machine."),
		"a party refused for the other machine");
	CHECK(!strcmp(social_party_action_refusal("invite", "other_machine", 409), "You're playing on another machine."),
		"an invite refused for the other machine");

	/* ---------- playlists */
	{
		struct delta_playlist rows[DELTA_PLAYLISTS_MOST];

		count = delta_playlists_list(TITLE_HALO1, rows, DELTA_PLAYLISTS_MOST);
		CHECK(count == 2 && !strcmp(rows[0].name, "Team Slayer") && rows[0].type == DELTA_PLAYLIST_TEAMS &&
			rows[1].type == DELTA_PLAYLIST_ANY_PARTY && rows[0].title == TITLE_HALO1, "the site's playlists are this copy's title's");
		CHECK(delta_playlists_list(TITLE_HALO2, rows, DELTA_PLAYLISTS_MOST) == DELTA_SERVICE_NOT_YET,
			"another title's playlists: not heard by this copy");
		delta_playlists_line(TITLE_HALO2, text, sizeof(text));
		CHECK(!strcmp(text, "Custom games"), "no lobby, no playlists: custom games");
		delta_playlists_line(TITLE_HALO1, text, sizeof(text));
		CHECK(!strcmp(text, "2 playlists"), "Halo 1's playlists counted");
		fake_lobby = "H2 Team Slayer";
		delta_playlists_line(TITLE_HALO2, text, sizeof(text));
		CHECK(!strcmp(text, "H2 Team Slayer"), "the dedicated server's playlist first");
		fake_lobby = "";
		CHECK(delta_playlists_search(TITLE_HALO2, "ts", 1) == DELTA_SERVICE_NOT_YET, "search: not yet");
		CHECK(delta_playlists_list(TITLE_HALO1, rows, DELTA_PLAYLISTS_MOST) == 2 && rows[1].level == 12 &&
			rows[1].required_level == 3 && rows[1].always_listed && !rows[0].level && !rows[0].required_level,
			"a playlist's level and hopper rules, as the site said them");
	}

	/* ---------- ranks: this copy's own level, as the playlists say it */
	{
		struct delta_rating rating;

		CHECK(delta_ratings_get(TITLE_HALO1, "ffa", 0, &rating) == DELTA_SERVICE_OK && rating.level == 12 &&
			rating.title == TITLE_HALO1, "this copy's level in a playlist");
		CHECK(delta_ratings_get(TITLE_HALO1, "team_slayer", 0, &rating) == DELTA_SERVICE_NOT_YET && !rating.level,
			"a playlist with no level yet: no rank");
		CHECK(delta_ratings_get(TITLE_HALO1, "nope", 0, &rating) == DELTA_SERVICE_NOT_YET, "no such playlist");
		CHECK(delta_ratings_get(TITLE_HALO1, "ffa", 7, &rating) == DELTA_SERVICE_NOT_YET && !rating.level,
			"another player's: not yet");
		CHECK(delta_ratings_best(TITLE_HALO1, text, sizeof(text)) == 12 && !strcmp(text, "Free for All"),
			"the best level, and where");
		CHECK(delta_ratings_best(TITLE_HALO2, text, sizeof(text)) == 0 && !text[0], "another title's: none");
	}

	/* ---------- the services not built yet */
	{
		struct delta_config_file file;
		struct delta_rating rating;
		struct delta_ban ban;
		struct delta_file_share share;
		int level = 5;

		/* (game files: none until a set is fetched, tools/test_game_files.py) */
		CHECK(delta_config_file_get(TITLE_HALO2, DELTA_CONFIG_MOTD, "en", &file) == DELTA_SERVICE_OFFLINE &&
			!file.size, "game files: no set");
		CHECK(delta_stats_reported_today(TITLE_HALO1) && delta_stats_reported_today(TITLE_HALO2) &&
			!delta_stats_reported_today(TITLE_STUBBS), "who reports today");
		CHECK(delta_stats_report(TITLE_HALO2, "", NULL, 0) == DELTA_SERVICE_NOT_YET, "stats v3: not yet");
		CHECK(delta_ratings_get(TITLE_HALO2, "ts", 1, &rating) == DELTA_SERVICE_NOT_YET && !rating.level &&
			rating.title == TITLE_HALO2, "ranks: not yet, no rank");
		CHECK(delta_bans_matchmaking(TITLE_HALO2, 1, &ban) == DELTA_SERVICE_NOT_YET && !ban.banned, "bans: no one");
		CHECK(delta_inbox_clan(TITLE_HALO2, text, sizeof(text), &level) == DELTA_SERVICE_NOT_YET && !text[0] && !level,
			"clans in menus: not yet");
		CHECK(delta_file_share_get(TITLE_HALO3, 1, &share) == DELTA_SERVICE_NOT_YET && !share.slots, "file share");
		CHECK(delta_achievements_award(TITLE_HALO3, 1, 3) == DELTA_SERVICE_NOT_YET, "achievements");
	}

	/* ---------- the native cores' tables */
	{
		const struct delta_stub_row *rows;
		int xonline = 0, xnet = 0, index, other;

		count = delta_stubs_halo2(&rows);
		for (index = 0; index < count; index++)
		{
			xonline += !strncmp(rows[index].name, "XOnline", 7);
			xnet += !strncmp(rows[index].name, "XNet", 4);
			CHECK(delta_service_row(rows[index].service) != NULL, "each Halo 2 stub has a service");
			for (other = index + 1; other < count; other++)
				CHECK(strcmp(rows[index].name, rows[other].name), "each Halo 2 stub once");
		}
		CHECK(xonline == 94 && xnet == 11, "Halo 2's 94 XOnline and 11 XNet calls");
		CHECK(delta_stub_find(rows, count, "XOnlineGetUsers")->service == DELTA_SERVICE_IDENTITY, "GetUsers: identity");
		CHECK(delta_stub_find(rows, count, "XOnlineFriendsEnumerate")->service == DELTA_SERVICE_SOCIAL, "friends");
		CHECK(delta_stub_find(rows, count, "XOnlineMatchSearch")->service == DELTA_SERVICE_SESSIONS, "match search");
		CHECK(delta_stub_find(rows, count, "XOnlineStorageDownload")->service == DELTA_SERVICE_CONFIG_FILES, "storage");
		CHECK(!delta_stub_find(rows, count, "NotACall"), "no row for another name");
		count = delta_stubs_halo3(&rows);
		CHECK(count > 20, "Halo 3's table started");
		for (index = 0; index < count; index++)
			CHECK(delta_service_row(rows[index].service) != NULL, "each Halo 3 stub has a service");
		CHECK(delta_stub_find(rows, count, "XamUserGetName")->service == DELTA_SERVICE_IDENTITY, "XamUserGetName");
	}

	/* ---------- the Halo CE adapter's activity */
	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = sorted(SERVICES.glob("*.c")) + [SERVICES / "adapters" / "halo2_core_stubs.c",
                                          SERVICES / "adapters" / "halo3_core_stubs.c",
                                          SRC / "social.c", SRC / "discord_activity.c",
                                          SRC / "game_files.c", ROOT / "port" / "common" / "content" / "game" / "content_sha256.c",
                                          MONOCYPHER / "monocypher.c", MONOCYPHER / "monocypher-ed25519.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_services(tmp_path):
    # (titles.h alone from port/linux/include, whose other headers stand in
    # for the C library's)
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "services_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "services_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", f"-I{MONOCYPHER}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_every_service_has_a_header():
    keys = ["titles", "identity", "sessions", "content", "presence", "social", "config_files", "playlists",
            "stats", "ratings", "bans", "inbox", "file_share", "achievements"]
    for key in keys:
        assert (SERVICES / f"delta_{key}.h").is_file(), key
    table = (SERVICES / "delta_services.c").read_text(encoding="utf-8")
    assert re.findall(r'DELTA_SERVICE_[A-Z_]+, "([a-z_]+)"', table) == keys
    # (and the public page lists each)
    page = (ROOT / "docs" / "delta" / "services.md").read_text(encoding="utf-8")
    for key in keys:
        assert f"`{key}`" in page, key


def test_halo_ce_requests_name_no_title():
    # (browser.c adds a title only through delta_title_append_field, which
    # leaves a Halo 1 request as it was: the unit check above)
    source = (SRC / "browser.c").read_text(encoding="utf-8")
    assert source.count("delta_title_append_field(fields, sizeof(fields), title_current())") >= 2
    assert '"title"' not in source[source.index("static void update_presence("):source.index("/* ---------- ", source.index("static void update_presence("))]


def test_the_page_is_public_safe():
    page = (ROOT / "docs" / "delta" / "services.md").read_text(encoding="utf-8")
    for word in ("/Volumes", "NVMe", "chupathingyce-work", "puma", "boogerflix", "Christmas", "milenko.org"):
        assert word not in page, word
    assert not re.search(r"\b\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}\b", page)
