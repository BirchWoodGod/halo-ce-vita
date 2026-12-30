/*
H3_SKY_CARDS.H

A Halo 3 sky's cards of light. A Halo 3 sky's sun is not a lens flare: it is
cards in the sky's render model whose render methods are added to the sky
behind them (blend mode "additive") and light themselves - Valhalla's
sundisk is its map times a colour times an intensity of 50, Chill's 86 - at
many times white in the frame's light. The soft glow round the sun is the
frame's own bloom of that light, and level geometry hides the card pixel by
pixel as it hides the rest of the sky. Here the card's light is read from
its render method, for the sky's draws to carry (h3_frame.h's
sky_layer_lights).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H3_SKY_CARDS_H
#define __H3_SKY_CARDS_H

#include "cseries.h"

struct h3_cache;

/* whether the render method tag is a sky card of its own light, and that
light: its self-illumination colour times its intensity, each channel as
the tag has it (past 1 for a sun). Self-illumination "simple" (the map
times the colour times the intensity) and "from diffuse" (the albedo times
them); FALSE for any other render method. albedo: its albedo colour, what
the light that falls on the card is times before its own is added (0 0 0
for a card that is its own light alone - Cold Storage's disc; Snowbound's
disc, 3 times a blue, is as much its lit map) */
boolean h3_sky_card_light(
	struct h3_cache *cache,
	long tag,
	float light[3],
	float albedo[3]);

#endif
