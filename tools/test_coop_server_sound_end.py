"""A co-op cutscene's music or dialogue that plays once (a fake impulse
looping sound) ends when the sound system has played it. A host that plays
no sound (the dedicated server) never got there, so its copy stayed in
host_looping_sounds: resent every two seconds, and to every machine that
joined, long after the cutscene. Such a host now stops a play-once sound
itself, as the scripts' stop would, once it has played for its length (of
its tracks, the longest start, loop and stop) and a margin, and doesn't
resend it in the margin. Looping music, a sound with no length and a host
that plays sound behave as before.

host_send_looping_sounds, network_coop_note_sound and the length helpers
are taken from port/linux/game/network_coop.c, and the scripted looping
sound functions from source/sound/game_sound.c, compiled with stand-ins for
the tags, the event queue and the sound system.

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


def static_array(source, name):
    match = re.search(r"^static struct\n\{\n[^}]*\} " + name + r"\[[A-Z_]+\];\n", source, re.M)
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
#define TICKS_PER_SECOND 30
#define FLAG(bit) (1U << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(f, b, v) ((f) = (v) ? (f) | FLAG(b) : (f) & ~FLAG(b))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define match_assert(file, line, condition) ((void)0)
enum { _game_looping_sound_unattached_bit = 0, _game_looping_sound_unattached_stop_bit = 1,
	_game_looping_sound_unattached_stop_fixed_fadeout_bit = 2, _game_looping_sound_alternate_bit = 3,
	_game_looping_sound_scripted_bit = 4 };
@TYPES@
struct tag_reference { unsigned long group_tag; long index; };
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
struct sound_definition { long longest_permutation_length; };
struct looping_sound_track
{
	struct tag_reference start_sound, loop_sound, stop_sound, alternate_loop_sound, alternate_stop_sound;
};
struct looping_sound_definition { unsigned long flags; long runtime_scripting_sound_index; struct tag_block tracks; };

/* the sounds, by their longest permutation (milliseconds) */
enum { START = 0, LOOP = 1, ALTERNATE_LOOP = 2, STOP = 3, LONG = 4, SOUNDS = 5 };
static struct sound_definition sounds[SOUNDS] = { { 1000 }, { 3000 }, { 5000 }, { 500 }, { 3 * 60 * 60 * 1000 } };
static struct sound_definition *sound_definition_get(long index) { return &sounds[index]; }

/* the map's looping sounds: ONCE plays once (two tracks; the longer is
1000 + 5000 + 500 ms, 195 ticks), MUSIC loops, SILENT plays once with no
sounds, BAD plays once with a three-hour loop (capped at ten minutes) */
enum { ONCE = 0, MUSIC = 1, SILENT = 2, BAD = 3, DEFINITIONS = 4 };
static struct looping_sound_track once_tracks[2], music_tracks[1], bad_tracks[1];
static struct looping_sound_definition definitions[DEFINITIONS];
static struct looping_sound_definition *looping_sound_definition_get(long index) { return &definitions[index]; }
static void *object_try_and_get(long object_index) { (void)object_index; return NULL; }
static void scripted_music_stop_all(void) {}

/* the playing looping sounds (the host's own copies, which never end here) */
struct game_looping_sound_datum { long definition_index; unsigned long flags; real scale; boolean used; };
static struct game_looping_sound_datum playing[8];
static long game_looping_sound_new(long object_index, long definition_index, char const *marker, long node)
{
	long index;

	(void)object_index; (void)marker; (void)node;
	for (index = 0; index < 8; index++)
	{
		if (!playing[index].used)
		{
			memset(&playing[index], 0, sizeof(playing[index]));
			playing[index].used = TRUE;
			playing[index].definition_index = definition_index;
			return index;
		}
	}
	return NONE;
}
static struct game_looping_sound_datum *game_looping_sound_get(long index) { return &playing[index]; }

/* the game's clock, whether anything draws, the host's resends and its
event queue */
static long now;
static long game_time_get(void) { return now; }
static boolean debug_no_drawing;
static struct { boolean joined; boolean refresh; } host_resend;
static struct distributed_coop_event events[64];
static int event_count;
static struct distributed_coop_event *event_new(byte kind)
{
	struct distributed_coop_event *event = &events[event_count++ % 64];

	memset(event, 0, sizeof(*event));
	event->kind = kind;
	event->object_index = NONE;
	event->tag_index = NONE;
	return event;
}
@STATE@
void scripted_looping_sound_stop(long);
void network_coop_note_sound(short, long, long, real);
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("tick %ld, line %d: %s\n", now, __LINE__, #x); return 1; } } while (0)
static int sent(int type, long definition_index)
{
	int index, count = 0;

	for (index = 0; index < event_count && index < 64; index++)
		count += events[index].kind == _coop_event_sound && events[index].type == type &&
			events[index].tag_index == definition_index;
	return count;
}
static boolean listed(long definition_index) { return host_looping_sound_find(definition_index) != NONE; }
static boolean is_playing(long definition_index) { return definitions[definition_index].runtime_scripting_sound_index != NONE; }
/* the host's tick at the time given: a refresh every two seconds */
static void tick(long time)
{
	now = time;
	host_resend.refresh = host_resend.joined || now % (2 * TICKS_PER_SECOND) == 0;
	event_count = 0;
	host_send_looping_sounds();
	host_resend.joined = FALSE;
}
static void reference(struct tag_reference *reference, long index) { reference->index = index; }
int main(int argc, char **argv)
{
	char const *name = argv[1];
	long time;
	int definition;

	for (definition = 0; definition < DEFINITIONS; definition++)
		definitions[definition].runtime_scripting_sound_index = NONE;
	memset(once_tracks, 0xFF, sizeof(once_tracks));
	memset(music_tracks, 0xFF, sizeof(music_tracks));
	memset(bad_tracks, 0xFF, sizeof(bad_tracks));
	reference(&once_tracks[0].start_sound, START);
	reference(&once_tracks[0].loop_sound, LOOP);
	reference(&once_tracks[0].alternate_loop_sound, ALTERNATE_LOOP);
	reference(&once_tracks[0].stop_sound, STOP);
	reference(&once_tracks[1].loop_sound, LOOP);
	reference(&music_tracks[0].loop_sound, LOOP);
	reference(&bad_tracks[0].loop_sound, LONG);
	definitions[ONCE].tracks.count = 2;
	definitions[ONCE].tracks.address = once_tracks;
	definitions[MUSIC].tracks.count = 1;
	definitions[MUSIC].tracks.address = music_tracks;
	definitions[BAD].tracks.count = 1;
	definitions[BAD].tracks.address = bad_tracks;
	SET_FLAG(definitions[ONCE].flags, _looping_sound_fake_impulse_sound_bit, TRUE);
	SET_FLAG(definitions[SILENT].flags, _looping_sound_fake_impulse_sound_bit, TRUE);
	SET_FLAG(definitions[BAD].flags, _looping_sound_fake_impulse_sound_bit, TRUE);
	debug_no_drawing = TRUE;
	if (!strcmp(name, "lengths"))
	{
		CHECK(play_once_ticks(ONCE) == 195);
		CHECK(play_once_ticks(MUSIC) == 0);
		CHECK(play_once_ticks(SILENT) == 0);
		CHECK(play_once_ticks(BAD) == 10 * 60 * TICKS_PER_SECOND);
	}
	else if (!strcmp(name, "ends"))
	{
		/* resent while it plays, not in the margin, then stopped once */
		now = 0;
		scripted_looping_sound_start(ONCE, NONE, 1.0f);
		for (time = 1; time < 195; time++)
		{
			tick(time);
			CHECK(listed(ONCE) && is_playing(ONCE) && !sent(_coop_sound_looping_stop, ONCE));
			CHECK(sent(_coop_sound_looping_start, ONCE) == (time % 60 == 0));
		}
		for (; time < 195 + 60; time++)
		{
			tick(time);
			CHECK(listed(ONCE) && !sent(_coop_sound_looping_start, ONCE) && !sent(_coop_sound_looping_stop, ONCE));
		}
		tick(time);
		CHECK(!listed(ONCE) && !is_playing(ONCE) && sent(_coop_sound_looping_stop, ONCE) == 1);
		for (time++; time < 1000; time++)
		{
			tick(time);
			CHECK(event_count == 0);
		}
	}
	else if (!strcmp(name, "joiner-in-margin"))
	{
		/* a machine that joins after its length doesn't get it */
		now = 0;
		scripted_looping_sound_start(ONCE, NONE, 1.0f);
		host_resend.joined = TRUE;
		tick(200);
		CHECK(listed(ONCE) && !sent(_coop_sound_looping_start, ONCE));
		host_resend.joined = TRUE;
		tick(100);
		CHECK(sent(_coop_sound_looping_start, ONCE) == 1);
	}
	else if (!strcmp(name, "draws"))
	{
		/* a host that plays sound hears it end itself: as before */
		debug_no_drawing = FALSE;
		now = 0;
		scripted_looping_sound_start(ONCE, NONE, 1.0f);
		for (time = 1; time < 1000; time++)
		{
			tick(time);
			CHECK(listed(ONCE) && !sent(_coop_sound_looping_stop, ONCE));
			CHECK(sent(_coop_sound_looping_start, ONCE) == (time % 60 == 0));
		}
	}
	else if (!strcmp(name, "music"))
	{
		/* music that loops, and a play-once sound with no length, are kept */
		now = 0;
		scripted_looping_sound_start(MUSIC, NONE, 1.0f);
		scripted_looping_sound_start(SILENT, NONE, 1.0f);
		for (time = 1; time <= 3000; time++)
			tick(time);
		CHECK(listed(MUSIC) && listed(SILENT) && sent(_coop_sound_looping_start, MUSIC) == 1 &&
			sent(_coop_sound_looping_start, SILENT) == 1);
	}
	else if (!strcmp(name, "started-again"))
	{
		/* the scripts start it again after the host ended it: a new length */
		now = 0;
		scripted_looping_sound_start(ONCE, NONE, 1.0f);
		for (time = 1; time <= 255; time++)
			tick(time);
		CHECK(!listed(ONCE));
		now = 300;
		scripted_looping_sound_start(ONCE, NONE, 1.0f);
		CHECK(listed(ONCE) && is_playing(ONCE));
		for (time = 301; time < 300 + 255; time++)
		{
			tick(time);
			CHECK(listed(ONCE));
		}
		tick(time);
		CHECK(!listed(ONCE) && sent(_coop_sound_looping_stop, ONCE) == 1);
	}
	else if (!strcmp(name, "stopped"))
	{
		/* the scripts stop it first: no second stop */
		now = 0;
		scripted_looping_sound_start(ONCE, NONE, 1.0f);
		tick(10);
		now = 11;
		scripted_looping_sound_stop(ONCE);
		for (time = 12; time < 1000; time++)
		{
			tick(time);
			CHECK(event_count == 0);
		}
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
    sound = "\n".join(function(SOUND, name) for name in (
        "unattached_looping_sound_stop", "scripted_looping_sound_stop_internal", "scripted_looping_sound_stop",
        "unattached_looping_sound_start", "scripted_looping_sound_start"))
    coop = "\n".join(function(COOP, name) for name in (
        "host_looping_sound_find", "play_once_part_milliseconds", "play_once_ticks", "host_plays_no_sound",
        "host_send_looping_sounds", "network_coop_note_sound"))
    if fault:
        assert fault[0] in coop, fault[0]
        coop = coop.replace(fault[0], fault[1])
    types = "\n".join((structure(COOP, "distributed_coop_event"), enum_with(COOP, "_coop_event_sound,"),
                       enum_with(DISTRIBUTED_H, "_coop_sound_impulse,"),
                       enum_with(DEFINITIONS_H, "_looping_sound_fake_impulse_sound_bit,")))
    state = "\n".join((enum_with(COOP, "MAXIMUM_PLAY_ONCE_PART_MILLISECONDS ="),
                       static_array(COOP, "host_looping_sounds"), "static short host_looping_sound_count;"))
    prototypes = ("void unattached_looping_sound_stop(long);\n"
                  "long unattached_looping_sound_start(long, long, real);\n")
    return (HARNESS.replace("@TYPES@", types).replace("@STATE@", state)
            .replace("@FUNCTIONS@", prototypes + coop + "\n" + sound))


def run(tmp_path, case, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "server_sound_end.c"
    source.write_text(generated(fault), encoding="utf-8")
    binary = tmp_path / "server_sound_end"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    return subprocess.run([str(binary), case], capture_output=True, text=True)


@pytest.mark.parametrize("case", ["lengths", "ends", "joiner-in-margin", "draws", "music", "started-again",
                                  "stopped"])
def test_server_sound_end(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (never ended: resent for as long as the level lasts, as before)
    ("ends", ("played >= play_once + PLAY_ONCE_END_MARGIN_TICKS", "FALSE")),
    # (resent in the margin, when a client's copy may have ended)
    ("joiner-in-margin", ("if (played >= play_once)\n", "if (FALSE)\n")),
    # (the caps gone: a bad tag's loop keeps it for hours)
    ("lengths", ("MAXIMUM_PLAY_ONCE_PART_MILLISECONDS)", "0x7FFFFFFF)")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout
