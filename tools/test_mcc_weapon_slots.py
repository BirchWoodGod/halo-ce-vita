"""The globals' weapon list's second and third slots (the Xbox's unfinished
flamethrower and gravity rifle) become rocket launchers on the Xbox's maps.
A Halo PC or MCC map keeps the weapons it puts there (the Aerial pack's
Workshop maps have a chaingun in the flamethrower's slot) in Normal, No
Grenades and custom loadouts; the sets that restrict weapons (Classic,
Covenant, Pistols and the rest) get the Xbox's rocket launcher there and then
the set's own, so a Pistols game doesn't hand out the map's gauss sniper.
The Shadowrun prototype keeps its own, then the set.

game_engine_remap_weapon is taken from source/game/game_engine.c and compiled
with stand-ins for the map kind checks, the weapon list and the variant."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
ENGINE = (ROOT / "source" / "game" / "game_engine.c").read_text(encoding="utf-8")
ENGINE_H = (ROOT / "source" / "game" / "game_engine.h").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def enum_with(source, member):
    """the enum declaration that has member"""
    position = source.index(member)
    start = source.rindex("\nenum", 0, position) + 1
    return source[start:source.index("};", position) + 2]


HARNESS = r"""
#include <stdio.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
@ENUMS@
/* a weapon's definition index is 100 more than its slot in the list */
static long weapon_definition_index_to_list_index(long definition_index)
{
	return definition_index >= 100 && definition_index < 100 + 16 ? definition_index - 100 : NONE;
}
static long list_index_to_weapon_definition_index(long list_index) { return 100 + list_index; }
static struct { long loadout; } options;
#define game_variant_options_get() (&options)
static struct { struct { long weapon_set; } universal_variant; } global_variant;
static boolean custom_edition, mcc, shadowrun;
#define CACHE_FILE_TAGS_ARE_CE() custom_edition
static boolean mcc_cache_tags_loaded(void) { return mcc; }
static boolean shadowrun_mode_active(void) { return shadowrun; }
@FUNCTION@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s (set %ld, slot %ld)\n", __LINE__, #x, set, slot); return 1; } } while (0)
static long remap(long slot) { return game_engine_remap_weapon(100 + slot) - 100; }
int main(int argc, char **argv)
{
	char const *kind = argv[1];
	long set = 0, slot = 0, xbox;

	custom_edition = !strcmp(kind, "ce");
	mcc = !strcmp(kind, "mcc");
	shadowrun = !strcmp(kind, "shadowrun");
	xbox = !strcmp(kind, "xbox");
	CHECK(xbox || custom_edition || mcc || shadowrun);
	for (set = 0; set < NUMBER_OF_GAME_ENGINE_WEAPON_SETS; set++)
	{
		global_variant.universal_variant.weapon_set = set;
		for (slot = _weapon_list_flamethrower; slot <= _weapon_list_gravity_rifle; slot++)
		{
			long kept, as_rocket_launcher;

			options.loadout = _loadout_category;
			as_rocket_launcher = remap(_weapon_list_rocket_launcher);
			if (xbox)
			{
				/* the Xbox's maps: the slot is a rocket launcher, then the weapon set */
				CHECK(remap(slot) == as_rocket_launcher);
			}
			else if (shadowrun)
			{
				/* the Shadowrun prototype: its own weapon, then the weapon set */
				kept = remap(slot);
				if (set == _game_engine_weapons_normal || set == _game_engine_weapons_no_grenades ||
					set == _game_engine_weapons_classic)
				{
					CHECK(kept == slot);
				}
			}
			else if (set == _game_engine_weapons_normal || set == _game_engine_weapons_no_grenades)
			{
				/* a Halo PC or MCC map in a set that restricts nothing: the map's own */
				CHECK(remap(slot) == slot);
			}
			else
			{
				/* a set that restricts weapons: as on the Xbox's maps */
				CHECK(remap(slot) == as_rocket_launcher);
			}
			/* a custom loadout has no weapon set */
			options.loadout = _loadout_custom;
			CHECK(remap(slot) == (xbox ? _weapon_list_rocket_launcher : slot));
		}
	}
	/* the other slots are left to the weapon set as before */
	options.loadout = _loadout_category;
	global_variant.universal_variant.weapon_set = _game_engine_weapons_normal;
	for (slot = 0; slot <= _weapon_list_plasma_grenade; slot++)
	{
		if (slot != _weapon_list_flamethrower && slot != _weapon_list_gravity_rifle)
			CHECK(remap(slot) == slot);
	}
	printf("ok\n");
	return 0;
}
"""


def generated(fault=None):
    code = function(ENGINE, "game_engine_remap_weapon")
    if fault:
        assert fault[0] in code, fault[0]
        code = code.replace(fault[0], fault[1])
    enums = "\n".join((enum_with(ENGINE, "_game_engine_weapons_pistols,"), enum_with(ENGINE, "_weapon_list_flamethrower,"),
                       enum_with(ENGINE_H, "_loadout_custom,")))
    return "#include <string.h>\n" + HARNESS.replace("@ENUMS@", enums).replace("@FUNCTION@", code)


def run(tmp_path, kind, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "remap.c"
    source.write_text(generated(fault), encoding="utf-8")
    binary = tmp_path / "remap"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    return subprocess.run([str(binary), kind], capture_output=True, text=True)


@pytest.mark.parametrize("kind", ["xbox", "ce", "mcc", "shadowrun"])
def test_remap(tmp_path, kind):
    result = run(tmp_path, kind)
    assert result.returncode == 0, result.stdout


def test_negative_control(tmp_path):
    # (without the MCC check, the Aerial pack's chaingun is a rocket launcher again)
    result = run(tmp_path, "mcc", ("CACHE_FILE_TAGS_ARE_CE() || mcc_cache_tags_loaded()", "CACHE_FILE_TAGS_ARE_CE()"))
    assert result.returncode == 1, result.stdout


@pytest.mark.parametrize("kind", ["ce", "mcc"])
def test_restricted_sets_negative_control(tmp_path, kind):
    # (keeping the map's weapon in every set: a Pistols game hands out the map's own)
    result = run(tmp_path, kind, ("(weapon_set == _game_engine_weapons_normal ||", "(weapon_set >= 0 ||"))
    assert result.returncode == 1, result.stdout
