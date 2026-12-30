/*
VIEW_DARK.C

Whether the view is dark on purpose now, for the renderers (d3d8_bgfx.inl's
HDR check, which has no engine headers): a cinematic playing, or the
scripts' screen fade under way or faded out (mcc_campaign.c's test of it).
*/

#include "cseries.h"
#include "cutscene/cinematics.h"
#include "effects/player_effects.h"
#include "game/game.h"

int xgpu_view_dark_on_purpose(void)
{
	real_rgb_color color;
	short ticks;
	boolean fading_out;
	long start;

	if (cinematic_in_progress())
		return 1;
	player_effect_port_screen_fade_get(&color, &ticks, &fading_out, &start);
	return ticks >= 0 && (fading_out || game_time_get() - start <= ticks);
}
