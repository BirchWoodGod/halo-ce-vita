"""A network co-op client that takes the host's newer checkpoint epoch (a
skipped cutscene, a revert) in the middle of a cutscene gives the camera
back to the director. Before, the record of the host's camera was cleared
with the director still scripted, so the client stayed on the cutscene's
last shot: a black screen after a skipped a10 intro, then Keyes' view after
the bridge.

client_host_camera_set, client_cinematic_end and
network_coop_checkpoint_reset are taken from port/linux/game/network_coop.c
and compiled with stand-ins."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
COOP = (ROOT / "port" / "linux" / "game" / "network_coop.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define csmemset memset
enum { _game_connection_network_client = 2 };
static int connection = _game_connection_network_client;
static int game_connection(void) { return connection; }
static int director_scripted = FALSE;
static int director_calls = 0;
static void director_script_camera(boolean scripted) { director_scripted = scripted; director_calls++; }
static int cinematic_on = FALSE;
static void cinematic_stop(void) { cinematic_on = FALSE; }
static void client_stop_script_sounds(void) {}
static void coop_spectate_reset(void) {}
static void skip_vote_clear(void) {}
static struct { boolean cinematic_started; boolean host_camera; long heard_time; } coop_presentation;
static struct { int any; } coop_events, client_devices, host_resend;
static char client_names_differing[4];
static short host_player_structure_bsps[4];
static struct { boolean offered; short voters; } skip_vote;
@FUNCTIONS@
int main(void)
{
	/* a client in a cutscene, looking through the host's camera */
	coop_presentation.cinematic_started = TRUE;
	cinematic_on = TRUE;
	client_host_camera_set(TRUE);
	/* the host skips it: a newer checkpoint epoch */
	network_coop_checkpoint_reset();
	printf("after_reset %d %d\n", director_scripted, cinematic_on);
	/* the next presentation, no cutscene: its own camera */
	client_host_camera_set(FALSE);
	printf("own_camera %d\n", director_scripted);
	/* a second cutscene and a second epoch the same way */
	client_host_camera_set(TRUE);
	network_coop_checkpoint_reset();
	printf("second %d\n", director_scripted);
	/* a reset with no host camera leaves the director alone */
	director_calls = 0;
	network_coop_checkpoint_reset();
	printf("idle_calls %d\n", director_calls);
	return 0;
}
"""


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    source = HARNESS.replace("@FUNCTIONS@",
        function(COOP, "client_host_camera_set") + function(COOP, "client_cinematic_end") +
        function(COOP, "network_coop_checkpoint_reset"))
    folder = tmp_path_factory.mktemp("coop_checkpoint_camera")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-o", str(folder / "test"),
        str(folder / "test.c")], check=True)
    lines = subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()
    return dict(line.split(" ", 1) for line in lines)


def test_an_epoch_mid_cutscene_gives_the_camera_back(output):
    assert output["after_reset"] == "0 0"


def test_the_own_camera_after_it_stays(output):
    assert output["own_camera"] == "0"


def test_a_second_cutscene_and_epoch(output):
    assert output["second"] == "0"


def test_a_reset_with_no_host_camera_leaves_the_director_alone(output):
    assert output["idle_calls"] == "0"


def test_the_camera_is_given_back_before_the_record_is_cleared():
    reset = function(COOP, "network_coop_checkpoint_reset")
    assert reset.index("client_host_camera_set(FALSE);") < reset.index("csmemset(&coop_presentation, 0")
