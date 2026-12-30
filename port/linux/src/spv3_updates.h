/*
SPV3_UPDATES.H

SPV3's news and updated files, as SPV3.4's own launcher reads them: news.json
in the SPV3 team's repository (github.com/Masterz1337/SPV3.4, MIT), its news
line and the files of each release with their SHA-256. The setup screen
(launcher.c) shows the news and how many of the player's SPV3 files have
newer ones, and opens SPV3's own release page. Nothing here downloads an SPV3
file: SPV3's files come from SPV3's pages (spv3_updates.c).
*/

#ifndef __HALO_LINUX_SPV3_UPDATES_H
#define __HALO_LINUX_SPV3_UPDATES_H

enum
{
	/* not looked yet */
	SPV3_UPDATES_IDLE,
	/* not looked: network.online or network.spv3_news_url off, or a build
	without the game's requests */
	SPV3_UPDATES_OFF,
	SPV3_UPDATES_CHECKING,
	SPV3_UPDATES_DONE,
	/* news.json not read (no answer, or not news.json) */
	SPV3_UPDATES_FAILED,
};

/* a look begun, on a thread of its own, at the files under folder (SPV3's
folder, assets_halo/spv3): once a session, unless again; not while one runs */
void spv3_updates_check(const char *folder, int again);

/* the last look's state; when done, how many of the player's SPV3 files
have newer ones (count), the news line (news, "" for none) and the page
SPV3's files are got from (page), any of them NULL when not wanted */
int spv3_updates_state(int *count, char *news, int news_size, char *page, int page_size);

/* when the last look is done and found the player's files to be the release
ADD SPV3 installs while news.json lists a newer one: that one's name ("3.4"),
else NULL. The count is 0 then: the files are right for their release, and
ADD SPV3 doesn't take the newer one yet */
const char *spv3_updates_newer_release(void);

#endif
