/*
SERVER_LOG_QUIET.H

The game client's start-up lines that the dedicated server keeps off its
terminal: the screen, Direct3D, audio, menus and HUD, which a server never
shows. They still go to logs/debug.txt and the control panel's log, so the
token, the setup link and "How to reach this server" stand out when it
starts. Only the dedicated server (HALO_SERVER) includes it: the game's own
output is unchanged.

Header only, for xbox_kernel.c's platform_log and its test
(tools/test_server_control.py).
*/

#ifndef SERVER_LOG_QUIET_H
#define SERVER_LOG_QUIET_H

#include <string.h>

/* whether a log line (without its "chupathingyce: " prefix) stays off the
dedicated server's terminal */
static inline int server_log_quiet(const char *line)
{
	static const char *const prefixes[] = {
		"screen: ",
		"Direct3D: ",
		"renderer=",
		"audio: ",
		"anti-aliasing: ",
		"gametypes folder: ",
		"menus: ",
		"high-res hud: ",
		"high-res text: ",
	};
	size_t index;

	for (index = 0; index < sizeof(prefixes) / sizeof(prefixes[0]); index++)
	{
		if (!strncmp(line, prefixes[index], strlen(prefixes[index])))
			return 1;
	}
	return 0;
}

#endif
