"""A unit given the dead flag without dying (its body depleted by a damage
region that kills it, or a script setting its vitality to 0) kept its AI
actor: only unit_died takes it away. Its encounter counted it living, its
nav points stayed on the body, and Mercury Rising's science complex waited
for good in network co-op. The AI update now gives such a unit its death
(source/ai/actors.c), off the Xbox's own maps.

actors_port_unit_dead_without_dying is taken from the game's source and
compiled with stand-ins."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
ACTORS = (ROOT / "source" / "ai" / "actors.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <stddef.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define _object_dead_bit 3
#define MAP_KIND_XBOX 1
static unsigned long map_kind = 2;
static boolean map_kind_is(unsigned long kinds) { return (map_kind & kinds) != 0; }
struct actor_datum { struct { boolean swarm; long unit_index; } meta; };
struct unit_datum { struct { unsigned short damage_flags; } object;
	struct { short feign_death_timer; long player_index; long actor_index; } unit; };
static struct unit_datum unit;
static struct unit_datum *unit_try_and_get(long index) { return index == 4 ? &unit : NULL; }
@FUNCTION@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	struct actor_datum actor = { { FALSE, 4 } };

	unit.unit.player_index = NONE;
	unit.unit.actor_index = 9;
	/* alive: nothing */
	CHECK(!actors_port_unit_dead_without_dying(9, &actor));
	/* dead flag, actor still its own: its death is due */
	unit.object.damage_flags = FLAG(_object_dead_bit);
	CHECK(actors_port_unit_dead_without_dying(9, &actor));
	/* not when it's another actor's unit */
	CHECK(!actors_port_unit_dead_without_dying(8, &actor));
	/* not while it feigns death */
	unit.unit.feign_death_timer = 30;
	CHECK(!actors_port_unit_dead_without_dying(9, &actor));
	unit.unit.feign_death_timer = 0;
	/* not a player's */
	unit.unit.player_index = 0;
	CHECK(!actors_port_unit_dead_without_dying(9, &actor));
	unit.unit.player_index = NONE;
	/* not a swarm's, nor an actor with no unit */
	actor.meta.swarm = TRUE;
	CHECK(!actors_port_unit_dead_without_dying(9, &actor));
	actor.meta.swarm = FALSE;
	actor.meta.unit_index = NONE;
	CHECK(!actors_port_unit_dead_without_dying(9, &actor));
	actor.meta.unit_index = 4;
	/* the Xbox's own maps play as retail */
	map_kind = MAP_KIND_XBOX;
	CHECK(!actors_port_unit_dead_without_dying(9, &actor));
	printf("ok\n");
	return 0;
}
"""


def test_a_unit_dead_without_dying_loses_its_actor(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "dead.c"
    source.write_text(HARNESS.replace("@FUNCTION@", function(ACTORS, "actors_port_unit_dead_without_dying")))
    binary = tmp_path / "dead"
    subprocess.run([cc, "-std=c99", "-o", str(binary), str(source)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout


def test_the_ai_update_gives_it_its_death():
    body = function(ACTORS, "actors_update")
    check = body.index("else if (actors_port_unit_dead_without_dying(iterator.index, actor))")
    assert body.index("actor_erase(iterator.index, FALSE);") < check < body.index("actor_update(iterator.index);")
    assert "unit_died(actor->meta.unit_index, FALSE);" in body[check:]
