/*
VITA_MAIN_STUBS.C - (port/vita) the desktop platform layer's calls the Vita's
build has no unit for: the units they live in are replaced here
(build.py's REPLACED_PLATFORM_SOURCES) or are the desktop's alone.

- network_player_asks_begin / _end (posix_browser.c on the desktop): a
  player's own request's span; the Vita's requests go through its own HTTPS.
- updater_launcher_managed (updater.c): the Vita's updater is its own
  (host/vita_update.c), never a launcher's.
- steam_link_progress (steam_bridge_pipe.c): no Steam on the Vita.
*/

void network_player_asks_begin(void)
{
}

void network_player_asks_end(void)
{
}

int updater_launcher_managed(void)
{
	return 0;
}

int steam_link_progress(const char *id_text, unsigned long long *done, unsigned long long *total, char *error,
	int error_size)
{
	(void)id_text;
	if (done)
		*done = 0;
	if (total)
		*total = 0;
	if (error && error_size > 0)
		error[0] = 0;
	return 0;
}
