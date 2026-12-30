/*
GAME_ENGINE_PLAYLIST.H
*/

#ifndef __GAME_ENGINE_PLAYLIST_H
#define __GAME_ENGINE_PLAYLIST_H
#pragma once

/* ---------- headers */

#include "game/game_engine.h"

/* ---------- prototypes/GAME_ENGINE.C */

void game_engine_playlist_next(
	long parameter0,
	long parameter1,
	long playlist_type);

struct game_variant *build_game_variant_slayer(
	struct game_variant *variant);
struct game_variant *build_game_variant_slayer_pro(
	struct game_variant *variant);
struct game_variant *build_game_variant_elimination(
	struct game_variant *variant);
struct game_variant *build_game_variant_phantoms(
	struct game_variant *variant);
struct game_variant *build_game_variant_endurance(
	struct game_variant *variant);
struct game_variant *build_game_variant_rockets(
	struct game_variant *variant);
struct game_variant *build_game_variant_snipers(
	struct game_variant *variant);
struct game_variant *build_game_variant_oddball(
	struct game_variant *variant);
struct game_variant *build_game_variant_reverse_tag(
	struct game_variant *variant);
struct game_variant *build_game_variant_accumulation(
	struct game_variant *variant);
struct game_variant *build_game_variant_juggernaut(
	struct game_variant *variant);
struct game_variant *build_game_variant_stalker(
	struct game_variant *variant);
struct game_variant *build_game_variant_king(
	struct game_variant *variant);
struct game_variant *build_game_variant_king_pro(
	struct game_variant *variant);
struct game_variant *build_game_variant_crazy_king(
	struct game_variant *variant);
struct game_variant *build_game_variant_race(
	struct game_variant *variant);
struct game_variant *build_game_variant_rally(
	struct game_variant *variant);
struct game_variant *build_game_variant_ctf(
	struct game_variant *variant);
struct game_variant *build_game_variant_invasion(
	struct game_variant *variant);
struct game_variant *build_game_variant_iron_ctf(
	struct game_variant *variant);
struct game_variant *build_game_variant_ctf_pro(
	struct game_variant *variant);
struct game_variant *build_game_variant_team_race(
	struct game_variant *variant);
struct game_variant *build_game_variant_team_rally(
	struct game_variant *variant);
struct game_variant *build_game_variant_team_oddball(
	struct game_variant *variant);
/* port: the Shadowrun prototype's game type (game_engine_shadowrun.c), its
first default gametype in Shadowrun mode */
struct game_variant *build_game_variant_shadowrun_reversed(
	struct game_variant *variant);
struct game_variant *build_game_variant_shadowrun_assault(
	struct game_variant *variant);
struct game_variant *build_game_variant_shadowrun(
	struct game_variant *variant);
#ifdef HALO_GAME_BROWSER
/* port: Bomb and Grifball (game_engine_bomb.c) */
struct game_variant *build_game_variant_bomb(
	struct game_variant *variant);
struct game_variant *build_game_variant_grifball(
	struct game_variant *variant);
struct game_variant *build_game_variant_grifball_open_pitch(
	struct game_variant *variant);
/* port: the game modes layer's built-ins (game_modes.c, docs/modes.md):
SWAT, and Hardcore Slayer, CTF, Oddball and King */
struct game_variant *build_game_variant_swat(
	struct game_variant *variant);
struct game_variant *build_game_variant_hardcore(
	struct game_variant *variant);
struct game_variant *build_game_variant_hc_ctf(
	struct game_variant *variant);
struct game_variant *build_game_variant_hc_oddball(
	struct game_variant *variant);
struct game_variant *build_game_variant_hc_king(
	struct game_variant *variant);
/* port: and Gun Game */
struct game_variant *build_game_variant_gun_game(
	struct game_variant *variant);
/* port: and Infection */
struct game_variant *build_game_variant_infection(
	struct game_variant *variant);
/* port: and Headhunter's (port/linux/game/headhunter.c), free for all and
on teams */
struct game_variant *build_game_variant_headhunter(
	struct game_variant *variant);
struct game_variant *build_game_variant_team_headhunter(
	struct game_variant *variant);
#endif
struct game_variant *build_game_variant_team_king(
	struct game_variant *variant);
struct game_variant *build_game_variant_team_slayer(
	struct game_variant *variant);

#endif // __GAME_ENGINE_PLAYLIST_H
