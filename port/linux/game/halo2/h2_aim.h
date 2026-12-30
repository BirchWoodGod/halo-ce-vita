/*
H2_AIM.H

port: Halo 2's aim assist on a Halo 2 level (h2_aim.c).
*/

#ifndef __H2_AIM_H
#define __H2_AIM_H
#pragma once

enum
{
	H2_AIM_MAXIMUM_TARGETS = 8
};

/* one of a model's targets (Halo 2's hlmt "targets", 0x1C each) */
struct h2_aim_target
{
	char marker[32];            /* its marker's name, this engine's spelling (spaces) */
	real size;                  /* the sphere's radius round it (a capsule's between two of the name) */
	real cone;                  /* radians: seen only from within this of the marker's forward (0: from anywhere) */
	real relevance;             /* the magnetism's scale */
	unsigned long flags;
	real lock_distance;
};

/* h2_biped.c, as a biped is made: its model's targets, by the made tag's name */
void h2_aim_targets_note(char const *tag_name, int count, struct h2_aim_target const *targets);

#endif
