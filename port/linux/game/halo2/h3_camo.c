/*
H3_CAMO.C

A Halo 3 level's active camouflage (rasterizer_xbox_active_camouflage.c asks
here). It is drawn by this engine's camouflage pass, with two differences
measured against Halo 3:

- the refraction is not tinted: Halo 3's camouflaged gun turns to clear
  glass, where the engine's tint (the globals' 0.84 0.84 0.91) laid a cold
  cast over it;
- while the camouflage is partly on, the model under the refraction is drawn
  as its own object, so it has its lights and Halo 3's material passes (they
  look the object up by its identifier, which this draw had left unset): it
  came out white over the last 120 updates of the powerup, where Halo 3
  shows the player fading back in with his own colours.

HALO_H3_CAMO=0: the engine's camouflage as before.
*/

#include "cseries.h"
#include "halo2_mode.h"

#include <stdlib.h>

boolean h3_level_direct_loaded(void);

boolean h3_camo_level(void)
{
	static int setting = -1;

	if (setting < 0)
	{
		char const *v = getenv("HALO_H3_CAMO");

		setting = !(v && *v && !atoi(v));
	}
	return setting && halo3_mode_active() && h3_level_direct_loaded();
}
