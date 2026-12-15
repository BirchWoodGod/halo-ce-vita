/*
H3_GREN1.H

port: the switches of the grenades round "h3-gren1" (Halo 3's own grenades,
spec h3/grenades.md, effects.md EF-4, ai-model.md AM-11): each part on by
default on a Halo 3 level (every caller is Halo 3 mode's), off with
HALO_H3_GREN1_<PART>=0; HALO_H3_GREN1=0 turns every part off (the build
before the round). Parts: FIREBOMB (the thrown firebomb's own impact hit),
CAMPAIGN (the spike and firebomb grenades made on a campaign level too, so
Brutes throw spikes), AI_TYPES (an AI's Halo 3 grenade type kept: spike and
firebomb, not plasma), RESPONSES (the grenades' material responses Halo 3's),
SOUNDS (the grenades' own Halo 3 sounds), EFFECTS (the frag's ground
detonation from its material effect: dust on sand).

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
