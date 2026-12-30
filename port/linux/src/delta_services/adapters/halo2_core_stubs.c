/*
HALO2_CORE_STUBS.C

A plan, not wired: a native Halo 2 core's stub map. Each online library
call such a core would link (the Xbox's XOnline and XNet calls, and
voice's XHV) is mapped to the Delta service that would answer it, and how.
Nothing in the game calls this table: no native Halo 2 core exists, and
Halo 2 mode reaches the services through Project Ark (ark_halo2.c) and the
Halo 1 engine's own calls. Only tools/test_delta_services.py and
tools/test_delta_party.py read it, to check each row names a real service.
When a native core lands, its stubs ask this table. Names and answers
only: no library code here or anywhere in the game.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../delta_services.h"
#include "delta_adapters.h"

#include <string.h>

static const struct delta_stub_row rows[] =
{
	{ "XHVEngineCreate", DELTA_SERVICE_SOCIAL, DELTA_STUB_FAIL, "voice: Delta voice later; answers offline as today" },
	{ "XNetConnect", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "transport: an address is an opaque tunnel peer handle" },
	{ "XNetGetConnectStatus", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "transport: an address is an opaque tunnel peer handle" },
	{ "XNetGetTitleXnAddr", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "transport: an address is an opaque tunnel peer handle" },
	{ "XNetInAddrToXnAddr", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "transport: an address is an opaque tunnel peer handle" },
	{ "XNetQosListen", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "QoS: the tunnel's probe and ping" },
	{ "XNetQosLookup", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "QoS: the tunnel's probe and ping" },
	{ "XNetQosRelease", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "QoS: the tunnel's probe and ping" },
	{ "XNetQosServiceLookup", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "QoS: the tunnel's probe and ping" },
	{ "XNetStartup", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "transport: an address is an opaque tunnel peer handle" },
	{ "XNetTsAddrToInAddr", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "transport: an address is an opaque tunnel peer handle" },
	{ "XNetXnAddrToInAddr", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "transport: an address is an opaque tunnel peer handle" },
	{ "XOnlineArbitrationCreateRoundID", DELTA_SERVICE_STATS, DELTA_STUB_SUCCEED, "always registered: the host reports" },
	{ "XOnlineArbitrationExtendRound", DELTA_SERVICE_STATS, DELTA_STUB_SUCCEED, "always registered: the host reports" },
	{ "XOnlineArbitrationRegister", DELTA_SERVICE_STATS, DELTA_STUB_SUCCEED, "always registered: the host reports" },
	{ "XOnlineArbitrationReport", DELTA_SERVICE_STATS, DELTA_STUB_SUCCEED, "always registered: the host reports" },
	{ "XOnlineAreUsersIdentical", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineChangeLogonUsers", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineChangeLogonUsersTaskGetResults", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineCleanup", DELTA_SERVICE_SESSIONS, DELTA_STUB_SUCCEED, "session core: started; a task completes the next frame" },
	{ "XOnlineFeedbackSend", DELTA_SERVICE_SOCIAL, DELTA_STUB_SUCCEED, "a Delta report" },
	{ "XOnlineFriendsAnswerGameInvite", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsAnswerRequest", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsEnumerate", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsEnumerateFinish", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsGameInvite", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsGetLatest", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsGetTitleName", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsJoinGame", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsRemove", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsRequestByNameEx", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsRequestEx", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineFriendsStartup", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineGameInviteAnswer", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineGameInviteSend", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineGetAcceptedGameInvite", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "Delta friends; an invite is a halo://join link naming the game" },
	{ "XOnlineGetLogonUsers", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineGetNatType", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "open: the tunnel reaches every peer" },
	{ "XOnlineGetNotificationEx", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlineGetServiceInfo", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "every service there once the profile is linked" },
	{ "XOnlineGetUsers", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineIsUserGuest", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineLogon", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineLogonTaskGetResults", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineMatchSearch", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "the game list by title and playlist" },
	{ "XOnlineMatchSearchGetResults", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "the game list by title and playlist" },
	{ "XOnlineMatchSearchParse", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "the game list by title and playlist" },
	{ "XOnlineMatchSearchResultsLen", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "the game list by title and playlist" },
	{ "XOnlineMatchSessionCreate", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "a session record; its join token in the key and address" },
	{ "XOnlineMatchSessionDelete", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "a session record; its join token in the key and address" },
	{ "XOnlineMatchSessionFindFromID", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "a session record; its join token in the key and address" },
	{ "XOnlineMatchSessionGetInfo", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "a session record; its join token in the key and address" },
	{ "XOnlineMatchSessionUpdate", DELTA_SERVICE_SESSIONS, DELTA_STUB_SERVICE, "a session record; its join token in the key and address" },
	{ "XOnlineMessageCreate", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageDelete", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageDestroy", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageDetails", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageDetailsGetResultsProperty", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageDownloadAttachmentToMemory", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageDownloadAttachmentToMemoryGetResults", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageEnumerate", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageSend", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMessageSetProperty", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "no messages yet; then invites and requests" },
	{ "XOnlineMutelistAdd", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the profile's block list" },
	{ "XOnlineMutelistGet", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the profile's block list" },
	{ "XOnlineMutelistRemove", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the profile's block list" },
	{ "XOnlineMutelistStartup", DELTA_SERVICE_SOCIAL, DELTA_STUB_SERVICE, "the profile's block list" },
	{ "XOnlineNotificationSetState", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlineOfferingIsNewContentAvailable", DELTA_SERVICE_CONTENT, DELTA_STUB_EMPTY, "no new content; a missing map gets its message" },
	{ "XOnlinePresenceAdd", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlinePresenceClear", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlinePresenceGetLatest", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlinePresenceInit", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlinePresenceSubmit", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlineQuerySearch", DELTA_SERVICE_STATS, DELTA_STUB_SERVICE, "one stats server: Delta's report" },
	{ "XOnlineQuerySearchGetResults", DELTA_SERVICE_STATS, DELTA_STUB_SERVICE, "one stats server: Delta's report" },
	{ "XOnlineSaveLogonState", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
	{ "XOnlineStartup", DELTA_SERVICE_SESSIONS, DELTA_STUB_SUCCEED, "session core: started; a task completes the next frame" },
	{ "XOnlineStatRead", DELTA_SERVICE_STATS, DELTA_STUB_EMPTY, "per title and playlist; nothing yet" },
	{ "XOnlineStatReadGetResult", DELTA_SERVICE_STATS, DELTA_STUB_EMPTY, "per title and playlist; nothing yet" },
	{ "XOnlineStatWrite", DELTA_SERVICE_STATS, DELTA_STUB_EMPTY, "per title and playlist; nothing yet" },
	{ "XOnlineStatWriteGetResult", DELTA_SERVICE_STATS, DELTA_STUB_EMPTY, "per title and playlist; nothing yet" },
	{ "XOnlineStorageCreateServerPath", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; none yet, so the defaults" },
	{ "XOnlineStorageDownload", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; none yet, so the defaults" },
	{ "XOnlineStorageDownloadToMemory", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; none yet, so the defaults" },
	{ "XOnlineStorageDownloadToMemoryGetResults", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; none yet, so the defaults" },
	{ "XOnlineStorageGetProgress", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; none yet, so the defaults" },
	{ "XOnlineStorageUploadByServerPath", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; none yet, so the defaults" },
	{ "XOnlineStorageUploadFromMemory", DELTA_SERVICE_CONFIG_FILES, DELTA_STUB_FAIL, "the signed game files; none yet, so the defaults" },
	{ "XOnlineTaskClose", DELTA_SERVICE_SESSIONS, DELTA_STUB_SUCCEED, "session core: started; a task completes the next frame" },
	{ "XOnlineTaskContinue", DELTA_SERVICE_SESSIONS, DELTA_STUB_SUCCEED, "session core: started; a task completes the next frame" },
	{ "XOnlineTeamCreate", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamDelete", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamEnumerateByUserXUID", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamEnumerateGetResults", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamGetDetails", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMemberAnswerRecruit", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMemberGetDetails", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMemberRecruit", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMemberRecruitByName", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMemberRemove", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMemberSetProperties", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMembersEnumerate", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTeamMembersEnumerateGetResults", DELTA_SERVICE_INBOX, DELTA_STUB_EMPTY, "clans: the site's clans, read only first" },
	{ "XOnlineTitleIdIsSameTitle", DELTA_SERVICE_PRESENCE, DELTA_STUB_SERVICE, "the 4-byte blob as title, activity and invite" },
	{ "XOnlineUserGuestNumber", DELTA_SERVICE_IDENTITY, DELTA_STUB_SERVICE, "the 64-bit ID, the Delta Tag as gamertag, split screen guests" },
};

int delta_stubs_halo2(const struct delta_stub_row **found)
{
	*found = rows;
	return (int)(sizeof(rows) / sizeof(rows[0]));
}

const struct delta_stub_row *delta_stub_find(const struct delta_stub_row *table, int count, const char *name)
{
	int index;

	for (index = 0; table && name && index < count; index++)
	{
		if (!strcmp(table[index].name, name))
			return &table[index];
	}
	return NULL;
}
