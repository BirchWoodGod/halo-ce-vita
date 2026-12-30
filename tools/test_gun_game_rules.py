"""Gun Game's rules (docs/modes.md, Gun Game).

Gun Game is free for all Slayer with the further options' mode byte 3, as
OpenCE's hosts and clients have it since their version 35. Checked here,
from port/linux/game/network_rules.c, against our own specification of
their rules:

- the weapon list: of the eight loadout weapons, strongest first, those
  the map has; weakest first is its reverse; a random game's list is the
  strongest first one, shuffled by the host alone (every weapon still there
  once), and its length is all another machine needs;
- a player's level is their score, from 0 to the list's last;
- a weapon with rounds is spent with none loaded and none carried; a battery
  weapon when the battery is used up and the weapon is a second old;
- a melee kill takes the victim back one where the option is on (not
  friendly fire, not a suicide, not below 0), and no score stays below 0;
- the option bytes of the built-in, how they are sanitized, where the mode
  plays (free for all Slayer alone), its kind byte and name;
- this build plays it, and who is refused from a host's Gun Game.

The rules are compiled as the builds with the layer have them
(HALO_GAME_BROWSER). Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r"""
#include "port/linux/include/halo_port_limits.h"
#include "port/linux/game/network_rules.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

/* (a source that always picks the first: the list turned around once) */
static unsigned first(void *context, unsigned count) { (void)context; (void)count; return 0; }
/* (and a counting one) */
static unsigned counting(void *context, unsigned count) { unsigned *next = context; return (*next)++ % count; }

int main(void)
{
	uint8_t options[NETWORK_RULES_EXTENDED_OPTIONS_SIZE];
	uint8_t list[NETWORK_RULES_GUN_GAME_WEAPONS], shuffled[NETWORK_RULES_GUN_GAME_WEAPONS];
	static uint8_t const built_in[16] = { 0x03, 0x00, 0x01, 0x96, 0xC8, 0x05, 0x0A, 0x01, 0x00, 0x01 };
	unsigned next = 5, seen;
	int hardcore = 0, index, length;

	/* the list */
	length = network_rules_gun_game_list(0xFF, NETWORK_RULES_WEAPON_ORDER_STRONGEST, list);
	CHECK(length == 8, "a map with all eight has eight levels");
	for (index = 0; index < 8; index++)
		CHECK(list[index] == index, "strongest first is the order of the eight");
	CHECK(list[0] == NETWORK_RULES_GUN_ROCKET_LAUNCHER && list[1] == NETWORK_RULES_GUN_SHOTGUN &&
		list[2] == NETWORK_RULES_GUN_SNIPER_RIFLE && list[3] == NETWORK_RULES_GUN_PLASMA_RIFLE &&
		list[4] == NETWORK_RULES_GUN_ASSAULT_RIFLE && list[5] == NETWORK_RULES_GUN_NEEDLER &&
		list[6] == NETWORK_RULES_GUN_PLASMA_PISTOL && list[7] == NETWORK_RULES_GUN_PISTOL,
		"rocket launcher, shotgun, sniper rifle, plasma rifle, assault rifle, needler, plasma pistol, pistol");
	length = network_rules_gun_game_list(0xFF, NETWORK_RULES_WEAPON_ORDER_WEAKEST, list);
	CHECK(length == 8 && list[0] == NETWORK_RULES_GUN_PISTOL && list[7] == NETWORK_RULES_GUN_ROCKET_LAUNCHER,
		"weakest first is the reverse");
	/* (a map without the rocket launcher, the sniper rifle and the needler) */
	length = network_rules_gun_game_list(0xFF & ~(1u << 0) & ~(1u << 2) & ~(1u << 5), 0, list);
	CHECK(length == 5 && list[0] == NETWORK_RULES_GUN_SHOTGUN && list[1] == NETWORK_RULES_GUN_PLASMA_RIFLE &&
		list[2] == NETWORK_RULES_GUN_ASSAULT_RIFLE && list[3] == NETWORK_RULES_GUN_PLASMA_PISTOL &&
		list[4] == NETWORK_RULES_GUN_PISTOL, "a map missing some has the rest, in order");
	length = network_rules_gun_game_list(0xFF & ~(1u << 0) & ~(1u << 2) & ~(1u << 5), 1, list);
	CHECK(length == 5 && list[0] == NETWORK_RULES_GUN_PISTOL && list[4] == NETWORK_RULES_GUN_SHOTGUN,
		"... and reversed");
	CHECK(network_rules_gun_game_list(0, 0, list) == 0, "a map with none has no list (the score to win is left)");
	CHECK(network_rules_gun_game_list(0xFFFFFF00u, 0, list) == 0, "bits past the eight are no weapons");
	/* a random game: the unshuffled list everywhere, the host's shuffled */
	length = network_rules_gun_game_list(0xFF, NETWORK_RULES_WEAPON_ORDER_RANDOM, list);
	CHECK(length == 8 && list[0] == 0 && list[7] == 7, "a random game's list is the strongest first one, unshuffled");
	memcpy(shuffled, list, sizeof(shuffled));
	network_rules_gun_game_shuffle(shuffled, length, counting, &next);
	for (seen = 0, index = 0; index < length; index++)
		seen |= 1u << shuffled[index];
	CHECK(seen == 0xFF, "a shuffle keeps every weapon once");
	CHECK(memcmp(shuffled, list, sizeof(shuffled)) != 0, "a shuffle changes the order");
	memcpy(shuffled, list, sizeof(shuffled));
	network_rules_gun_game_shuffle(shuffled, length, first, NULL);
	for (seen = 0, index = 0; index < length; index++)
		seen |= 1u << shuffled[index];
	CHECK(seen == 0xFF, "any source keeps every weapon once");
	network_rules_gun_game_shuffle(shuffled, 0, first, NULL);
	network_rules_gun_game_shuffle(shuffled, 1, first, NULL);

	/* levels */
	CHECK(network_rules_gun_game_level(0, 8) == 0 && network_rules_gun_game_level(3, 8) == 3 &&
		network_rules_gun_game_level(7, 8) == 7, "the level is the score");
	CHECK(network_rules_gun_game_level(-1, 8) == 0 && network_rules_gun_game_level(8, 8) == 7 &&
		network_rules_gun_game_level(50, 8) == 7, "... from 0 to the list's last");
	CHECK(network_rules_gun_game_level(3, 0) == 0, "no list, level 0");

	/* a spent weapon: rounds */
	CHECK(!network_rules_gun_game_spent(1, 12, 48, 0.0f, 0, 30), "rounds loaded and carried: not spent");
	CHECK(!network_rules_gun_game_spent(1, 0, 12, 0.0f, 0, 30), "none loaded, some carried: not spent");
	CHECK(!network_rules_gun_game_spent(1, 3, 0, 0.0f, 0, 30), "some loaded, none carried: not spent");
	CHECK(network_rules_gun_game_spent(1, 0, 0, 0.0f, 0, 30), "none loaded, none carried: spent at once");
	CHECK(network_rules_gun_game_spent(1, 0, 0, 0.0f, 900, 30), "... at any age");
	/* ... and a battery (OpenCE's version 39: only once it is a second old) */
	CHECK(!network_rules_gun_game_spent(0, 0, 0, 0.5f, 900, 30), "half a battery: not spent");
	CHECK(!network_rules_gun_game_spent(0, 0, 0, 1.0f, 29, 30), "a used-up battery under a second old: not yet");
	CHECK(network_rules_gun_game_spent(0, 0, 0, 1.0f, 30, 30), "... a second old: spent");
	CHECK(network_rules_gun_game_spent(0, 0, 0, 1.0f, 31, 30), "... and past it");
	CHECK(!network_rules_gun_game_spent(0, 0, 0, 0.99f, 300, 30), "a battery with charge left: not spent");

	/* a death's score */
	CHECK(network_rules_gun_game_death_score(3, 1, 0, 0, 1) == 2, "a melee kill takes the victim back one");
	CHECK(network_rules_gun_game_death_score(3, 1, 0, 0, 0) == 3, "... not with the option off");
	CHECK(network_rules_gun_game_death_score(3, 0, 0, 0, 1) == 3, "... not a shot");
	CHECK(network_rules_gun_game_death_score(3, 1, 1, 0, 1) == 3, "... not friendly fire");
	CHECK(network_rules_gun_game_death_score(3, 1, 0, 1, 1) == 3, "... not a suicide");
	CHECK(network_rules_gun_game_death_score(0, 1, 0, 0, 1) == 0, "a score of 0 stays 0");
	CHECK(network_rules_gun_game_death_score(-1, 0, 0, 1, 1) == 0, "a score below 0 after a death comes back to 0");
	CHECK(network_rules_gun_game_death_score(-1, 0, 0, 1, 0) == 0, "... whatever the option");

	/* the option bytes */
	network_rules_mode_options_builtin(NETWORK_RULES_MODE_GUN_GAME, 0, options);
	CHECK(!memcmp(options, built_in, sizeof(built_in)), "the built-in's option bytes are the specification's");
	options[NETWORK_RULES_OPTION_WEAPON_ORDER] = 3;
	options[NETWORK_RULES_OPTION_MELEE_DEMOTES] = 7;
	network_rules_extended_options_sanitize(options);
	CHECK(options[NETWORK_RULES_OPTION_WEAPON_ORDER] == 0, "an order past random is strongest first");
	CHECK(options[NETWORK_RULES_OPTION_MELEE_DEMOTES] == 1, "the demotion flag is 0 or 1");
	options[NETWORK_RULES_OPTION_WEAPON_ORDER] = 2;
	network_rules_extended_options_sanitize(options);
	CHECK(options[NETWORK_RULES_OPTION_WEAPON_ORDER] == 2, "random is kept");

	/* where it plays */
	CHECK(network_rules_extended_options_mode(options, 1, 0, &hardcore) == NETWORK_RULES_MODE_GUN_GAME,
		"mode 3 on free for all Slayer is Gun Game");
	CHECK(network_rules_extended_options_mode(options, 1, 1, &hardcore) == NETWORK_RULES_MODE_NONE,
		"mode 3 on team Slayer plays plain Slayer");
	CHECK(network_rules_extended_options_mode(options, 0, 0, &hardcore) == NETWORK_RULES_MODE_NONE,
		"mode 3 on another engine plays that engine");
	CHECK(network_rules_modes_needed(options, NETWORK_RULES_ENGINE_SLAYER, 0) == NETWORK_RULES_MODES_GUN_GAME,
		"a Gun Game needs the Gun Game bit");
	CHECK(network_rules_modes_needed(options, NETWORK_RULES_ENGINE_SLAYER, 1) == 0, "team Slayer with mode 3 needs none");
	CHECK(network_rules_modes_needed(options, NETWORK_RULES_ENGINE_BOMB, 0) == 0, "a Bomb game needs none");
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_SLAYER, 0) == 3, "its kind byte is 3");
	CHECK(!strcmp(network_rules_kind_name(3, NETWORK_RULES_ENGINE_SLAYER, 0), "GUN GAME"), "its name");
	options[NETWORK_RULES_OPTION_HARDCORE] = 1;
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_SLAYER, 0) == 0x83, "Hardcore Gun Game's kind is 0x83");
	CHECK(network_rules_modes_needed(options, NETWORK_RULES_ENGINE_SLAYER, 0) ==
		(NETWORK_RULES_MODES_GUN_GAME | NETWORK_RULES_MODES_HARDCORE), "... and it needs both bits");
	options[NETWORK_RULES_OPTION_HARDCORE] = 0;

	/* this build plays it, and its host sends it */
	CHECK(NETWORK_RULES_MODES_PLAYED & NETWORK_RULES_MODES_GUN_GAME, "this build plays Gun Game");
	CHECK(network_rules_modes_unplayed(NETWORK_RULES_MODES_GUN_GAME) == NULL, "a client does not leave a Gun Game");
	network_rules_mode_options_host(options);
	CHECK(options[NETWORK_RULES_OPTION_MODE] == NETWORK_RULES_MODE_GUN_GAME, "a host sends its Gun Game's mode byte");

	/* who plays a host's Gun Game */
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_GUN_GAME, 1, 1, NETWORK_RULES_MODES_PLAYED, 32) ==
		NETWORK_RULES_MODE_PLAYS, "a Delta machine of this build plays, whatever the host announces");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_GUN_GAME, 1, 1,
		NETWORK_RULES_MODES_SWAT | NETWORK_RULES_MODES_HARDCORE, 44) == NETWORK_RULES_MODE_REFUSE_BUILD,
		"a Delta machine of a build before Gun Game is refused for its build");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_GUN_GAME, 1, 0, 0, 44) == NETWORK_RULES_MODE_REFUSE_BUILD,
		"a Delta machine without the capability is refused for its build");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_GUN_GAME, 0, 0, 0, 44) == NETWORK_RULES_MODE_PLAYS,
		"a machine without Delta plays on a host announcing 35 or later");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_GUN_GAME, 0, 0, 0, 34) == NETWORK_RULES_MODE_REFUSE_VERSION,
		"... and is refused on one announcing less");
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_gun_game_rules(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "gun_game_rules.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "gun_game_rules"
    subprocess.run([compiler, "-std=c11", "-Wall", "-DHALO_GAME_BROWSER", "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), str(ROOT / "source/networking/opence_wire.c"),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
