/*
HALO3_CORE_STUBS.C

A plan, not wired: a native Halo 3 core's stub map, started. The online
calls such a core would link (the console's user, session, friends, Guide,
voice, content and achievement calls, by their public names) are mapped to
the Delta service that would answer each, as Halo 2's table does
(halo2_core_stubs.c). Nothing in the game calls it: no native Halo 3 core
exists, and only the services' tests read it. Names and answers only: no
library code.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../delta_services.h"
#include "delta_adapters.h"

static const struct delta_stub_row rows[] =
{
	/* (users: identity) */
	{ "XamUserGetXUID", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID; guests on split screen" },
	{ "XamUserGetName", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the Delta Tag as gamertag" },
	{ "XamUserGetSigninState", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "signed in once the profile is linked" },
	{ "XamUserGetSigninInfo", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the ID, the name, guest or not" },
	{ "XamUserCheckPrivilege", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "multiplayer allowed; voice by the profile" },
	{ "XamUserAreUsersFriends", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the profile's friends" },
	{ "XamUserReadProfileSettings", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the title's settings on the profile store" },
	{ "XamUserWriteProfileSettings", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the title's settings on the profile store" },
	/* (sessions and the game list) */
	{ "XSessionCreate", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "a session record with the title, slots, privacy" },
	{ "XSessionStart", DELTA_SERVICE_SESSIONS, DELTA_STUB_SUCCEED, "the game list's announce" },
	{ "XSessionEnd", DELTA_SERVICE_SESSIONS, DELTA_STUB_SUCCEED, "" },
	{ "XSessionModify", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "slots and privacy" },
	{ "XSessionJoinLocal", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "" },
	{ "XSessionJoinRemote", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "" },
	{ "XSessionLeaveLocal", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "" },
	{ "XSessionLeaveRemote", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "" },
	{ "XSessionDelete", DELTA_SERVICE_SESSIONS, DELTA_STUB_SUCCEED, "the game list's withdraw" },
	{ "XSessionSearch", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "the game list by title and playlist" },
	{ "XSessionWriteStats", DELTA_SERVICE_STATS, DELTA_STUB_EMPTY, "per title and playlist; nothing yet" },
	{ "XSessionArbitrationRegister", DELTA_SERVICE_STATS, DELTA_STUB_SUCCEED, "always registered: the host reports" },
	/* (transport) */
	{ "XNetQosListen", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "QoS: the tunnel's probe and ping" },
	{ "XNetQosLookup", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "QoS: the tunnel's probe and ping" },
	{ "XNetQosServiceLookup", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "QoS: the tunnel's probe and ping" },
	{ "XNetQosGetListenStats", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "" },
	/* (friends, invites, the Guide's screens: the Delta Guide's) */
	{ "XFriendsCreateEnumerator", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends" },
	{ "XInviteSend", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "an invite naming the game" },
	{ "XamShowSigninUI", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the Delta Guide's sign in" },
	{ "XamShowFriendsUI", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the Delta Guide's friends" },
	{ "XamShowFriendRequestUI", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the Delta Guide's add friend" },
	{ "XamShowGamerCardUI", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the Delta Guide's player card" },
	{ "XamShowPlayerReviewUI", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "a Delta report" },
	{ "XamShowMessageComposeUI", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "messages later" },
	{ "XamShowKeyboardUI", DELTA_SERVICE_TITLES, DELTA_STUB_SERVICE, "the engine's own keyboard" },
	/* (presence: rich presence) */
	{ "XUserSetContext", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the activity" },
	{ "XUserSetProperty", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the activity's details" },
	/* (voice) */
	{ "XamVoiceCreate", DELTA_SERVICE_SOCIAL, DELTA_STUB_FAIL, "Delta voice later" },
	{ "XamVoiceHeadsetPresent", DELTA_SERVICE_SOCIAL, DELTA_STUB_FAIL, "" },
	{ "XamVoiceSubmitPacket", DELTA_SERVICE_SOCIAL, DELTA_STUB_FAIL, "" },
	{ "XamVoiceClose", DELTA_SERVICE_SOCIAL, DELTA_STUB_SUCCEED, "" },
	/* (content) */
	{ "XContentCreateEnumerator", DELTA_SERVICE_CONTENT, DELTA_STUB_SERVICE, "the player's own map files" },
	{ "XContentCreate", DELTA_SERVICE_CONTENT, DELTA_STUB_SERVICE, "" },
	{ "XContentClose", DELTA_SERVICE_CONTENT, DELTA_STUB_SUCCEED, "" },
	{ "XMarketplaceCreateOfferEnumerator", DELTA_SERVICE_CONTENT, DELTA_STUB_EMPTY, "no store: never" },
	{ "XamShowMarketplaceUI", DELTA_SERVICE_CONTENT, DELTA_STUB_FAIL, "no store: never" },
	/* (the game's own web requests, by path, not library calls: its title
	files and file share) */
	{ "/storage/title", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; the defaults until then" },
	{ "/gameapi/FilesGetCatalog", DELTA_SERVICE_FILE_SHARE, DELTA_STUB_EMPTY, "file share later" },
	/* (achievements) */
	{ "XUserWriteAchievements", DELTA_SERVICE_ACHIEVEMENTS, DELTA_STUB_SUCCEED, "per title badges later" },
	{ "XUserCreateAchievementEnumerator", DELTA_SERVICE_ACHIEVEMENTS, DELTA_STUB_EMPTY, "" },
};

int delta_stubs_halo3(const struct delta_stub_row **found)
{
	*found = rows;
	return (int)(sizeof(rows) / sizeof(rows[0]));
}
