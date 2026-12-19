"""A co-op cutscene's music or dialogue that plays once (a fake impulse
looping sound) ends on each client, but a dedicated server renders no sound,
so its copy never ends. The host resends its looping sounds every two seconds
and when a machine joins, and a client started any that wasn't playing there:
the cutscene's sound started over each time it ended. A client now remembers
such sounds the host started on it and doesn't start one again once it has
played out there; the host's stop forgets it, so the scripts can start it
again. Looping music, a start that found no room and a late joiner's first
start behave as before.

client_apply_sound and its helpers are taken from
port/linux/game/network_coop.c, and the scripted looping sound functions from
source/sound/game_sound.c, compiled with stand-ins for the sound system.

Based on work by Guven (OpenCE #579), relicensed GPL-3.0 under the 12-05
grant."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
COOP = (ROOT / "port" / "linux" / "game" / "network_coop.c").read_text(encoding="utf-8")
SOUND = (ROOT / "source" / "sound" / "game_sound.c").read_text(encoding="utf-8")
DISTRIBUTED_H = (ROOT / "port" / "linux" / "game" / "network_distributed.h").read_text(encoding="utf-8")
DEFINITIONS_H = (ROOT / "source" / "sound" / "sound_definitions.h").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def enum_with(source, member):
    position = source.index(member)
    start = source.rindex("\nenum", 0, position) + 1
    return source[start:source.index("};", position) + 2]


def structure(source, name):
    start = source.index(f"struct {name}\n{{")
    return source[start:source.index("};", start) + 2]


def static_structure(source, name):
    match = re.search(r"^static struct\n\{\n[^}]*\} " + name + ";\n", source, re.M)
    assert match, name
    return match.group(0)


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
typedef float real;
typedef unsigned char byte;
typedef unsigned short word;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define FLAG(bit) (1U << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(f, b, v) ((f) = (v) ? (f) | FLAG(b) : (f) & ~FLAG(b))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define SOUND_DEFINITION_TAG 0x736e6421UL
#define LOOPING_SOUND_DEFINITION_TAG 0x6c736e64UL
#define match_assert(file, line, condition) ((void)0)
enum { MAXIMUM_LOOPING_SOUNDS = 32, CLIENT_SCRIPT_SOUND_COUNT = 16 };
enum { _game_looping_sound_unattached_bit = 0, _game_looping_sound_unattached_stop_bit = 1,
	_game_looping_sound_unattached_stop_fixed_fadeout_bit = 2, _game_looping_sound_alternate_bit = 3,
	_game_looping_sound_scripted_bit = 4 };
@TYPES@
struct looping_sound_definition { unsigned long flags; long runtime_scripting_sound_index; };

/* the map's looping sounds: ONCE plays once (fake impulse), MUSIC loops */
enum { ONCE = 0, MUSIC = 1, DEFINITIONS = 2 };
static struct looping_sound_definition definitions[DEFINITIONS];
static struct looping_sound_definition *looping_sound_definition_get(long index) { return &definitions[index]; }
static boolean distributed_tag_of_group(long tag_index, unsigned long group)
{
	return group == LOOPING_SOUND_DEFINITION_TAG && tag_index >= 0 && tag_index < DEFINITIONS;
}
static boolean network_objects_client_has(long object_index) { (void)object_index; return FALSE; }
static void *object_try_and_get(long object_index) { (void)object_index; return NULL; }

/* the playing looping sounds */
struct game_looping_sound_datum { long definition_index; unsigned long flags; real scale; boolean used; };
static struct game_looping_sound_datum playing[8];
static int starts[DEFINITIONS], full;
static long game_looping_sound_new(long object_index, long definition_index, char const *marker, long node)
{
	long index;

	(void)object_index; (void)marker; (void)node;
	for (index = 0; !full && index < 8; index++)
	{
		if (!playing[index].used)
		{
			memset(&playing[index], 0, sizeof(playing[index]));
			playing[index].used = TRUE;
			playing[index].definition_index = definition_index;
			starts[definition_index]++;
			return index;
		}
	}
	return NONE;
}
static struct game_looping_sound_datum *game_looping_sound_get(long index) { return &playing[index]; }
static void network_coop_note_sound(short kind, long definition_index, long object_index, real scale)
{
	(void)kind; (void)definition_index; (void)object_index; (void)scale;
}
static void scripted_music_stop_all(void) {}
static void scripted_sound_new(long tag, long object, real scale) { (void)tag; (void)object; (void)scale; }
static struct { long definition_indices[CLIENT_SCRIPT_SOUND_COUNT]; short next; } client_script_sounds;
@STATE@
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
/* as game_sound.c's update when a fake impulse sound's permutations have all played */
static void play_out(long definition_index)
{
	long index = definitions[definition_index].runtime_scripting_sound_index;

	definitions[definition_index].runtime_scripting_sound_index = NONE;
	if (index != NONE)
		playing[index].used = FALSE;
}
static boolean is_playing(long definition_index) { return definitions[definition_index].runtime_scripting_sound_index != NONE; }
static void send(int type, long definition_index)
{
	struct distributed_coop_event event;

	memset(&event, 0, sizeof(event));
	event.type = (byte)type;
	event.tag_index = definition_index;
	event.object_index = NONE;
	event.reals[0] = 1.0f;
	client_apply_sound(&event);
}
/* the host's two-second resend, or the one when a machine joins */
static void resend(long definition_index) { send(_coop_sound_looping_start, definition_index); }
int main(int argc, char **argv)
{
	char const *name = argv[1];

	definitions[ONCE].runtime_scripting_sound_index = definitions[MUSIC].runtime_scripting_sound_index = NONE;
	SET_FLAG(definitions[ONCE].flags, _looping_sound_fake_impulse_sound_bit, TRUE);
	if (!strcmp(name, "played-out"))
	{
		/* it starts, plays to its end here, and the host, whose copy never ends, resends it */
		send(_coop_sound_looping_start, ONCE);
		CHECK(is_playing(ONCE) && starts[ONCE] == 1);
		play_out(ONCE);
		resend(ONCE);
		resend(ONCE);
		resend(ONCE);
		CHECK(!is_playing(ONCE) && starts[ONCE] == 1);
	}
	else if (!strcmp(name, "playing"))
	{
		send(_coop_sound_looping_start, ONCE);
		resend(ONCE);
		resend(ONCE);
		CHECK(is_playing(ONCE) && starts[ONCE] == 1);
	}
	else if (!strcmp(name, "started-again"))
	{
		/* the scripts start it again: the host sends a stop, then a start */
		send(_coop_sound_looping_start, ONCE);
		play_out(ONCE);
		send(_coop_sound_looping_stop, ONCE);
		send(_coop_sound_looping_start, ONCE);
		CHECK(is_playing(ONCE) && starts[ONCE] == 2);
		play_out(ONCE);
		resend(ONCE);
		CHECK(!is_playing(ONCE) && starts[ONCE] == 2);
	}
	else if (!strcmp(name, "late-joiner"))
	{
		/* a client that joins after the start hears it from its join's resend, once */
		resend(ONCE);
		CHECK(is_playing(ONCE) && starts[ONCE] == 1);
		play_out(ONCE);
		resend(ONCE);
		CHECK(!is_playing(ONCE) && starts[ONCE] == 1);
	}
	else if (!strcmp(name, "music"))
	{
		/* music that loops, lost here some other way, is started again as before */
		send(_coop_sound_looping_start, MUSIC);
		play_out(MUSIC);
		resend(MUSIC);
		CHECK(is_playing(MUSIC) && starts[MUSIC] == 2);
		CHECK(client_looping_sounds.count == 0);
	}
	else if (!strcmp(name, "no-room"))
	{
		/* a start that found no room is tried again by the next resend */
		full = TRUE;
		send(_coop_sound_looping_start, ONCE);
		CHECK(!is_playing(ONCE));
		full = FALSE;
		resend(ONCE);
		CHECK(is_playing(ONCE) && starts[ONCE] == 1);
	}
	else if (!strcmp(name, "stopped"))
	{
		/* the host stops it while it plays: stopped here and forgotten */
		send(_coop_sound_looping_start, ONCE);
		send(_coop_sound_looping_stop, ONCE);
		CHECK(!is_playing(ONCE) && client_looping_sounds.count == 0);
	}
	else
	{
		return 2;
	}
	printf("ok\n");
	return 0;
}
"""


def generated(fault=None):
    code = "\n".join(function(SOUND, name) for name in (
        "unattached_looping_sound_stop", "scripted_looping_sound_stop_internal", "scripted_looping_sound_stop",
        "unattached_looping_sound_start", "scripted_looping_sound_start"))
    apply = "\n".join(function(COOP, name) for name in (
        "client_looping_sound_find", "client_looping_sound_started", "client_looping_sound_forget",
        "client_apply_sound"))
    if fault:
        assert fault[0] in apply, fault[0]
        apply = apply.replace(fault[0], fault[1])
    types = "\n".join((structure(COOP, "distributed_coop_event"), enum_with(DISTRIBUTED_H, "_coop_sound_impulse,"),
                       enum_with(DEFINITIONS_H, "_looping_sound_fake_impulse_sound_bit,")))
    # (the prototypes game_sound.c's functions need ahead of them)
    prototypes = ("void unattached_looping_sound_stop(long);\n"
                  "long unattached_looping_sound_start(long, long, real);\n")
    return (HARNESS.replace("@TYPES@", types).replace("@STATE@", static_structure(COOP, "client_looping_sounds"))
            .replace("@FUNCTIONS@", prototypes + code + "\n" + apply))


def run(tmp_path, case, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "cutscene_sound.c"
    source.write_text(generated(fault), encoding="utf-8")
    binary = tmp_path / "cutscene_sound"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    return subprocess.run([str(binary), case], capture_output=True, text=True)


@pytest.mark.parametrize("case", ["played-out", "playing", "started-again", "late-joiner", "music", "no-room",
                                  "stopped"])
def test_cutscene_sound(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (a played-out sound started again by the resends, as before)
    ("played-out", (" &&\n\t\t\tclient_looping_sound_find(event->tag_index) == NONE)", ")")),
    ("late-joiner", (" &&\n\t\t\tclient_looping_sound_find(event->tag_index) == NONE)", ")")),
    # (the host's stop not forgetting it: the scripts' new start refused)
    ("started-again", ("\t\t\tclient_looping_sound_forget(event->tag_index);\n", "")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout
