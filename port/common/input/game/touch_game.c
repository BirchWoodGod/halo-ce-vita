/*
TOUCH_GAME.C

What the touch controls (port/common/input/host/touch_input.c) need to know of the
game. The platform layer cannot see the game's types, so it asks here
(this file is compiled as the game's own sources are).
*/

#include "cseries.h"
#include "game/game.h"
#include "cutscene/cinematics.h"
#include "bink/bink_playback.h"
#include "interface/ui_widget.h"

/* ui_widget.c: the game paused (or let go) as a menu that pauses it does */
void ui_widgets_port_pause_game(boolean pause);

/* asks whether a cinematic is playing that A would skip
(player_control.c, player_control_action_test_check_reset_input_blob); tests
cinematic_globals first because the controller is read before the game exists
during input_initialize and shell_initialize, and game_initialize makes it
after the game time globals that game_in_progress reads (game.c) */
int touch_game_cinematic_skippable(void)
{
	return cinematic_globals && game_in_progress() && cinematic_in_progress() &&
		cinematic_can_be_skipped();
}

/* asks whether a cinematic is playing, skippable or not: the player has no
controls, so the on-screen touch controls hide (touch_input.c) */
int touch_game_cinematic_playing(void)
{
	return cinematic_globals && game_in_progress() && cinematic_in_progress();
}

/* asks whether a game is up to play: a map running and no movie over it; not
while the game starts, before its first map, and not on the main menu's map,
which runs for a moment before its menus are up (the controls drew over the
title then: seconds of them at a first start, while its shaders are made) */
int touch_game_playing(void)
{
	return cinematic_globals && game_in_progress() && !main_menu_is_active() && !bink_playback_in_progress();
}

#ifdef HALO_ANDROID
/* the touch controls' Options or layout editor is open (touch_input.c,
port/android/host/host_touch.c): a game on this phone alone pauses, as its
pause menu pauses it, and goes on when they close; a network game does not
stop, as it does not for the pause menu either. A game that ended under it
lets go of its pause, as the Guide's does (guide.c) */
void touch_game_overlay_pause(int open)
{
	static boolean paused;
	boolean pause = open && touch_game_playing() && !main_menu_is_active() &&
		game_connection() == _game_connection_local;

	if (pause == paused)
		return;
	ui_widgets_port_pause_game(pause);
	paused = pause;
}
#endif
