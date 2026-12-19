"""A game type's starting grenades (Item Options' FRAG GRENADES and PLASMA
GRENADES).

The further options keep them in bytes 0x27 and 0x28 (network_rules.h), as
the count plus one, so the 0 an older build leaves is the game's own count:
sanitizing keeps 0 to 5 and makes anything else 0, and still clears the
reserved bytes around them. The spawn's count (game_engine.c's
game_engine_starting_grenade_count, built alone) keeps the game's count for
0 or an unknown value, and otherwise gives the count, never more than a
player carries.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

RULES = r"""
#include "port/linux/game/network_rules.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

int main(void)
{
	uint8_t options[NETWORK_RULES_EXTENDED_OPTIONS_SIZE];
	int value;

	CHECK(NETWORK_RULES_OPTION_FRAG_GRENADES == 11 && NETWORK_RULES_OPTION_PLASMA_GRENADES == 12,
		"bytes 0x27 and 0x28 of the options");
	network_rules_extended_options_default(options);
	CHECK(options[NETWORK_RULES_OPTION_FRAG_GRENADES] == 0 && options[NETWORK_RULES_OPTION_PLASMA_GRENADES] == 0,
		"the defaults: the game's own counts");
	for (value = 0; value < 256; value++)
	{
		network_rules_extended_options_default(options);
		memset(options + NETWORK_RULES_OPTION_RESERVED_10, value, NETWORK_RULES_EXTENDED_OPTIONS_SIZE -
			NETWORK_RULES_OPTION_RESERVED_10);
		network_rules_extended_options_sanitize(options);
		CHECK(options[NETWORK_RULES_OPTION_FRAG_GRENADES] == (value <= 5 ? value : 0), "frag grenades kept or 0");
		CHECK(options[NETWORK_RULES_OPTION_PLASMA_GRENADES] == (value <= 5 ? value : 0), "plasma grenades kept or 0");
		CHECK(options[NETWORK_RULES_OPTION_RESERVED_10] == 0 && options[13] == 0 && options[14] == 0 && options[15] == 0,
			"the reserved bytes cleared");
		CHECK(options[NETWORK_RULES_OPTION_MELEE_DEMOTES] == 1, "the bytes before them left alone");
	}
	printf("%d failures\n", failures);
	return failures != 0;
}
"""

SPAWN = r"""
#include <stdio.h>

typedef unsigned char byte;
#define MIN(a, b) ((a) < (b) ? (a) : (b))
struct game_globals_grenade { short maximum_count; };
enum { _starting_grenades_game = 0, MAXIMUM_STARTING_GRENADES = 4,
	NUMBER_OF_STARTING_GRENADES_VALUES = MAXIMUM_STARTING_GRENADES + 2 };

FUNCTION

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

int main(void)
{
	struct game_globals_grenade four = { 4 }, two = { 2 };
	int count;

	CHECK(game_engine_starting_grenade_count(0, 3, &four) == 3, "DEFAULT: the game's count");
	for (count = 0; count <= 4; count++)
		CHECK(game_engine_starting_grenade_count((byte)(count + 1), 1, &four) == count, "a count replaces the game's");
	CHECK(game_engine_starting_grenade_count(5, 1, &two) == 2, "never more than a player carries");
	CHECK(game_engine_starting_grenade_count(6, 3, &four) == 3, "an unknown value: the game's count");
	CHECK(game_engine_starting_grenade_count(255, 0, &four) == 0, "and another");
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def compiler():
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    return cc


def run(tmp_path, name, program, *sources):
    source = tmp_path / f"{name}.c"
    source.write_text(program)
    binary = tmp_path / name
    subprocess.run([compiler(), "-std=c11", "-Wall", "-Werror", "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"),
                    str(source), *sources, "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_further_options_keep_the_grenades(tmp_path):
    run(tmp_path, "rules", RULES, str(ROOT / "port/linux/game/network_rules.c"))


def test_spawn_count(tmp_path):
    engine = (ROOT / "source/game/game_engine.c").read_text(encoding="latin-1")
    match = re.search(r"static long game_engine_starting_grenade_count\(.*?\n\}\n", engine, re.S)
    assert match, "game_engine_starting_grenade_count"
    run(tmp_path, "spawn", SPAWN.replace("FUNCTION", match.group(0)))


def test_spawn_reads_the_modes_layer():
    """the spawn reads both kinds from the further options, after the counts' limits"""
    engine = (ROOT / "source/game/game_engine.c").read_text(encoding="latin-1")
    body = engine[engine.index("void game_engine_postspawn_player_update("):]
    body = body[:body.index("\n}\n")]
    limits = body.index("plasma_grenade_count);")
    for kind in ("_unit_grenade_human_fragmentation", "_unit_grenade_covenant_plasma"):
        assert body.index(f"game_mode_starting_grenades({kind})") > limits
