"""Headhunter's numbers on the wire (docs/modes.md, Headhunter).

Headhunter is King of the Hill with the further options' mode byte 4, as
OpenCE's hosts and clients have it. Checked here, from
port/linux/game/network_rules.c:

- the mode byte 4 is Headhunter on King alone; on any other engine it is no
  mode, and Slayer's modes never read it;
- a listing's and an advertisement's kind byte is 4 (0x84 with Hardcore) on
  King, and its name HEADHUNTER;
- Headhunter needs no Delta modes bit: an older client plays it as King;
- a Bomb game's kind stays 0.

Needs a C compiler; no game assets.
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

int main(void)
{
	uint8_t options[NETWORK_RULES_EXTENDED_OPTIONS_SIZE];
	int hardcore = 0;
	int engine;

	network_rules_extended_options_default(options);
	options[NETWORK_RULES_OPTION_MODE] = NETWORK_RULES_MODE_HEADHUNTER;
	network_rules_extended_options_sanitize(options);
	CHECK(options[NETWORK_RULES_OPTION_MODE] == 4, "the mode byte 4 is kept");
	CHECK(network_rules_extended_options_engine_mode(options, NETWORK_RULES_ENGINE_KING, 0, &hardcore) ==
		NETWORK_RULES_MODE_HEADHUNTER && !hardcore, "4 on King is Headhunter");
	CHECK(network_rules_extended_options_engine_mode(options, NETWORK_RULES_ENGINE_KING, 1, &hardcore) ==
		NETWORK_RULES_MODE_HEADHUNTER, "4 on team King is Headhunter");
	for (engine = 0; engine < 8; engine++)
	{
		if (engine != NETWORK_RULES_ENGINE_KING)
			CHECK(network_rules_extended_options_engine_mode(options, engine, 0, &hardcore) == NETWORK_RULES_MODE_NONE,
				"4 is no mode off King");
	}
	CHECK(network_rules_extended_options_mode(options, 1, 0, &hardcore) == NETWORK_RULES_MODE_NONE,
		"Slayer's modes never read 4");
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_KING, 0) == 4, "King's kind is 4");
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_SLAYER, 0) == 0, "Slayer's kind is 0");
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_BOMB, 0) == 0, "Bomb's kind is 0");
	CHECK(network_rules_modes_needed(options, NETWORK_RULES_ENGINE_KING, 0) == 0, "Headhunter needs no modes bit");
	CHECK(!strcmp(network_rules_kind_name(4, NETWORK_RULES_ENGINE_KING, 0), "HEADHUNTER"), "its name");
	CHECK(network_rules_kind_name(4, NETWORK_RULES_ENGINE_SLAYER, 0) == NULL, "a Slayer listing of 4 is plain Slayer");
	options[NETWORK_RULES_OPTION_HARDCORE] = 1;
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_KING, 0) == 0x84, "Hardcore Headhunter's kind is 0x84");
	CHECK(!strcmp(network_rules_kind_name(0x84, NETWORK_RULES_ENGINE_KING, 0), "HARDCORE HEADHUNTER"),
		"Hardcore Headhunter's name");
	CHECK(network_rules_modes_needed(options, NETWORK_RULES_ENGINE_KING, 0) == NETWORK_RULES_MODES_HARDCORE,
		"Hardcore Headhunter needs Hardcore alone");
	options[NETWORK_RULES_OPTION_MODE] = NETWORK_RULES_MODE_SWAT;
	options[NETWORK_RULES_OPTION_HARDCORE] = 0;
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_SLAYER, 0) == 1, "SWAT's kind is still 1");
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_KING, 0) == 0, "SWAT on King is still none");
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_headhunter_numbers(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "headhunter_rules.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "headhunter_rules"
    subprocess.run([cc, "-std=c11", "-Wall", "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), str(ROOT / "source/networking/opence_wire.c"),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
