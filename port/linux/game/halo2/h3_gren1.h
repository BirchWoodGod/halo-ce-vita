/*
H3_GREN1.H

port: the switches of the grenades round "h3-gren1" (Halo 3's own grenades,
spec h3/grenades.md, effects.md EF-4, ai-model.md AM-11): each part on by
default on a Halo 3 level (every caller is Halo 3 mode's), off with
HALO_H3_GREN1_<PART>=0; HALO_H3_GREN1=0 turns every part off (the build
before the round; any value atoi reads as 0 - "false", "" - is off).
Parts: LIGHTS (grenade projectiles' own lights and lens flares, the kit's
dropped), EFFECTS (bounce/stick effects and the spike's attach effect from
Halo 3's material effects), COUNTS (frag/plasma carried at most 2),
FIREBOMB (the thrown firebomb's own impact hit), CAMPAIGN (spike and
firebomb made on campaign levels), AI_TYPES (an AI throws the kind it
carries, none for "none"), SAVED (live grenades and fires in the saved game
state), BLACKPOINT (particles' black point cut - OFF unless =1, Q-GR1-8), FLASH (additive particles'
colour times their alpha over life), CONTRAIL (a grenade's contrail from
its release).

Desktop only, as the Halo 3 files that call it.
*/

#ifndef __H3_GREN1_H
#define __H3_GREN1_H

#include <stdlib.h>
#include <stdio.h>

static __inline__ int h3_gren1_on(char const *part)
{
	char name[64];
	char const *all = getenv("HALO_H3_GREN1"), *one;

	if (all && !atoi(all))
		return 0;
	snprintf(name, sizeof(name), "HALO_H3_GREN1_%s", part);
	one = getenv(name);
	return !one || atoi(one) != 0;
}

#endif
