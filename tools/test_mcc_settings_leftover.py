"""SETTINGS in an MCC map's pause menu with an editor left over.

Settings on other maps ends its editing at OK and CANCEL only, so closing it
with the pause button, or the game ending, leaves the profile (or a gametype)
being edited. The next MCC map's Settings refused to open then ("Settings
could not be opened for this player.") until the game was restarted. With
one local player nothing else can be editing there, so the leftover editor is
ended and Settings opens; split screen is still refused.

mcc_ui_settings_begin is taken from port/common/mcc/game/mcc_ui.c and compiled
with stand-ins for the profile editor (Guven's fix, OpenCE ea7336466c)."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
UI = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_ui.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^static boolean " + name + r"\(", source, re.M)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


PROGRAM = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
typedef unsigned short word;
#define TRUE 1
#define FALSE 0
#define NONE -1
struct player_profile { int id; };
static struct player_profile profiles[4];
static struct player_profile *editing, *editing_playlist;
static int players = 1, ended;
static short mcc_settings_controller = NONE;
static short local_player_count(void) { return (short)players; }
static struct player_profile *player_ui_get_edit_player_profile(void) { return editing; }
static void *player_ui_get_edit_playlist_profile(void) { return editing_playlist; }
static void player_ui_end_editing_profile(void) { editing = NULL; editing_playlist = NULL; ended++; }
static long player_ui_get_active_player_profile_index(short controller) { return controller; }
static void player_ui_begin_editing_profile(long index) { if (!editing && !editing_playlist) editing = &profiles[index]; }
static long player_ui_get_player1_last_used_profile_index(void) { return 0; }
static void player_profiles_enumerate_available_to_local_player_index(short c, word *count, long *index, boolean f)
{ (void)c; (void)f; *count = 0; *index = NONE; }
static void player_ui_set_active_player_profile(short c, long index, struct player_profile *p) { (void)c; (void)index; (void)p; }
@FUNCTION@
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	/* nothing left over: opens, editing the player's profile */
	CHECK(mcc_ui_settings_begin(1) && editing == &profiles[1] && mcc_settings_controller == 1);
	/* a profile left over from an earlier map's Settings: ended, then opens */
	editing = &profiles[3];
	ended = 0;
	CHECK(mcc_ui_settings_begin(1) && editing == &profiles[1] && ended == 1);
	/* a gametype left being edited: the same */
	editing = NULL;
	editing_playlist = (void *)&profiles[2];
	CHECK(mcc_ui_settings_begin(2) && editing == &profiles[2] && !editing_playlist);
	/* split screen: still refused, nothing ended */
	players = 2;
	editing = &profiles[3];
	ended = 0;
	CHECK(!mcc_ui_settings_begin(1) && editing == &profiles[3] && ended == 0);
	printf("ok\n");
	return 0;
}
"""


def run(tmp_path, code):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "settings.c"
    source.write_text(PROGRAM.replace("@FUNCTION@", code), encoding="utf-8")
    binary = tmp_path / "settings"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    return subprocess.run([str(binary)], capture_output=True, text=True)


def test_leftover_editor_is_ended(tmp_path):
    result = run(tmp_path, function(UI, "mcc_ui_settings_begin"))
    assert result.returncode == 0, result.stdout


def test_negative_control(tmp_path):
    # (refusing while an editor is open, as before: the leftover case fails)
    code = function(UI, "mcc_ui_settings_begin")
    before = "player_ui_end_editing_profile();\n    mcc_settings_controller = NONE;"
    assert before in code
    code = code.replace(before, "return FALSE;\n    mcc_settings_controller = NONE;")
    result = run(tmp_path, code)
    assert result.returncode == 1, result.stdout
