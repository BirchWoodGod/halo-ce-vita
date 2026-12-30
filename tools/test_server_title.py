"""What a dedicated server says it plays (port/common/server/host/server_commands.c's
server_commands_title): the game and its set of files in sv_status, in
/v1/status and in the line the log has at the start; and the quieter log
of a server (no lights or mixer lines, UPnP's refusal said once, no "no
such setting" for the Halo 2 HUD's size).

server_commands_title is taken from the source as it is and compiled with
made-up modes; the rest is read from the source."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
COMMANDS = (ROOT / "port" / "common" / "server" / "host" / "server_commands.c").read_text(encoding="utf-8")
DEDICATED = (ROOT / "port" / "common" / "server" / "host" / "dedicated.c").read_text(encoding="utf-8")
P2P = (ROOT / "port" / "linux" / "src" / "p2p.c").read_text(encoding="utf-8")
MIXER = (ROOT / "port" / "linux" / "src" / "dsound_sdl.c").read_text(encoding="utf-8")
LIGHTS = (ROOT / "source" / "objects" / "object_lights.c").read_text(encoding="utf-8")
HUD = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_hud.c").read_text(encoding="utf-8")
QUICKSTART = (ROOT / "server" / "docs" / "quickstart.md").read_text(encoding="utf-8")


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
#define HALO_HALO2 1
static int mode_game, mode_odst, mode_shadowrun;
static char const *set2, *set3;
static boolean shadowrun_mode_active(void) { return mode_shadowrun; }
static boolean halo2_mode_active(void) { return mode_game != 0; }
static boolean halo3_mode_active(void) { return mode_game == 3; }
static boolean halo3odst_mode_active(void) { return mode_odst; }
static char const *halo2_files_set(void) { return set2; }
static char const *halo3_files_set(void) { return set3; }
%(function)s
static void say(int game, int odst, int shadowrun, char const *two, char const *three)
{
	char const *id, *name, *files, *files_name;

	mode_game = game; mode_odst = odst; mode_shadowrun = shadowrun; set2 = two; set3 = three;
	server_commands_title(&id, &name, &files, &files_name);
	printf("%%s|%%s|%%s|%%s\n", id, name, files ? files : "-", files_name ? files_name : "-");
}
int main(void)
{
	say(0, 0, 0, NULL, NULL);
	say(0, 0, 1, NULL, NULL);
	say(2, 0, 0, "mcc", NULL);
	say(2, 0, 0, "xbox", NULL);
	say(3, 0, 0, NULL, "mcc");
	say(3, 0, 0, NULL, "xbox360");
	say(3, 1, 0, NULL, "mcc");
	return 0;
}
"""


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("title")
    source = folder / "title.c"
    source.write_text(HARNESS % {"function": function(COMMANDS, "server_commands_title")}, encoding="utf-8")
    program = folder / "title"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(program), str(source)], check=True)
    return subprocess.run([str(program)], check=True, capture_output=True, text=True).stdout.splitlines()


def test_each_game_and_its_files(output):
    assert output == [
        "halo|Halo|-|-",
        "shadowrun|Shadowrun|-|-",
        "halo2|Halo 2|mcc|MCC",
        "halo2|Halo 2|xbox|Xbox",
        "halo3|Halo 3|mcc|MCC",
        "halo3|Halo 3|xbox360|Xbox 360",
        "halo3odst|Halo 3: ODST|-|-",
    ]


def test_sv_status_says_the_game_and_its_files():
    status = function(COMMANDS, "print_status")
    assert '"game: %s (%s files)\\n"' in status and '"game: %s\\n"' in status
    assert '"playlist title: %s\\n"' in status
    # (additive JSON members: the panel and the site read the rest as before)
    assert '\\"game\\": \\"%s\\", \\"files\\": ' in status
    assert '\\"playlist_title\\": ' in status
    assert status.index('\\"game\\"') > status.index('\\"uptime_seconds\\"')


def test_the_log_says_what_it_plays_once_at_the_start():
    say = function(COMMANDS, "server_commands_say_what_it_plays")
    assert '"dedicated: plays %s: the playlist %s' in say
    assert "mpbots.dedicated" in say and "server_matchmaking_active()" in say
    update = function(DEDICATED, "dedicated_server_update")
    assert "if (!dedicated.said_what_it_plays)" in update
    assert update.index("server_commands_say_what_it_plays()") < update.index("global_network_game_server_get()")


def test_a_missing_halo2_or_halo3_map_names_the_folder_read():
    check = COMMANDS[COMMANDS.index("no Halo %d multiplayer map"):]
    before = COMMANDS[:COMMANDS.index("no Halo %d multiplayer map")]
    block = before[before.rindex("if (!halo2_mode_multiplayer_map(map))"):]
    assert "halo3_files_folder(folder, sizeof(folder))" in block and "halo2_files_folder(folder, sizeof(folder))" in block
    assert "MCC's \" HALO3_FILES_MCC_FOLDER" in block
    assert check.startswith('no Halo %d multiplayer map %s in %s')


def test_upnp_refusal_said_once_while_it_stays_the_same():
    thread = function(P2P, "upnp_thread")
    assert "static char said[160];" in thread
    assert 'if (strcmp(said, error))' in thread
    # (a forwarding in between: the next refusal is said again)
    assert "said[0] = 0;" in thread


def test_a_server_logs_no_lights_or_mixer_lines():
    assert "said = !dedicated_server_active();" in LIGHTS
    mixer = function(MIXER, "mix_cost_say")
    assert "if (browser_headless())" in mixer
    assert mixer.index("browser_headless()") < mixer.index('platform_log("audio: the mixer took')


def test_the_halo2_hud_size_is_a_registered_setting():
    # (registered, so the read never logs "no such setting", a server's too)
    assert 'value = (real)config_real("display.hud_scale");' in HUD
    config = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '{ "display.hud_scale", _config_real, "1.0", "HALO_HUD_SCALE"' in config


def test_the_halo2_brightness_is_a_registered_setting():
    # (the menu's Brightness: registered, so its read and write never log "no such setting")
    config = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '{ "display.brightness", _config_integer, "5", "HALO_BRIGHTNESS"' in config
    assert config.index('"display.brightness"') > config.index("#if defined(HALO_HALO2)")


def test_the_halo2_subtitles_are_a_registered_setting():
    # (the menu's Subtitles: registered, so its write is kept and the cutscene text reads it back)
    config = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '{ "game.h2_subtitles", _config_string, "\\"auto\\"", "HALO_H2_SUBTITLES"' in config
    entry = config.index('"game.h2_subtitles"')
    assert config.rindex("#if defined(HALO_HALO2)", 0, entry) > config.rindex("#endif", 0, entry)


def test_the_halo2_modes_other_settings_are_registered():
    # (#3805: each name the Halo 2 and Ark code reads or writes has its entry, guarded for those builds,
    # so a write is kept and a read never logs "no such setting")
    config = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    entries = {
        "game.h2_skulls": '_config_integer, "0", "HALO_H2_SKULLS"',
        "game.h2_blue_windshield": '_config_boolean, "false", "HALO_H2_BLUE_WINDSHIELD"',
        "halo2.materials": '_config_string, "\\"full\\"", "HALO_H2_MATERIALS"',
        "halo2.shadows": '_config_string, "\\"\\"", "HALO_H2_SHADOWS"',
        "halo2.physics": '_config_string, "\\"\\"", "HALO_H2_PHYSICS"',
        "halo2.player_models": '_config_boolean, "false", "HALO_PLAYER_MODELS"',
    }
    for name, rest in entries.items():
        assert '{ "%s", %s' % (name, rest) in config, name
        entry = config.index('{ "%s",' % name)
        assert config.rindex("#if defined(HALO_HALO2)", 0, entry) > config.rindex("#endif", 0, entry), name
        assert "_platform_when_used" in config[entry:config.index("},", entry)], name
    for folder in ("halo2",):
        game = ROOT / "port/linux/game" / folder
        code = "".join(path.read_text(encoding="utf-8", errors="replace") for path in game.glob("*.c"))
        for old in ("graphics.h2_", "menus.player_models"):
            assert old not in code, (folder, old)
    settings = (ROOT / "docs/settings.md").read_text(encoding="utf-8")
    for name in entries:
        assert "| `%s` |" % name in settings, name


def test_the_quick_start_covers_halo2_and_halo3_servers():
    part = QUICKSTART[QUICKSTART.index("## Halo 2 and Halo 3 servers"):]
    for word in ("--halo2", "HALO_PACK_MENUS", "HALO_FILES_SET", "HALO_MPBOTS_DEDICATED", "HALO_NET_PREGAME_LOAD_TIMEOUT",
                 "maps_halo2_mcc", "maps_halo2_xbox", "maps_halo3_mcc", "maps_halo3_xbox360", "halo3_beta.txt"):
        assert word in part, word
    for name in ("server/README.md", "docs/dedicated-server.md"):
        assert "quickstart.md#halo-2-and-halo-3-servers" in (ROOT / name).read_text(encoding="utf-8"), name


def test_the_halo2_server_has_the_stick_clicks_the_loading_screen_asks():
    # (Halo 3's loading screen's date egg, h3_loading_ui.inc: the game's is
    # xinput_sdl.c's, which a server doesn't link)
    loading = (ROOT / "port" / "linux" / "game" / "halo2" / "h3_loading_ui.inc").read_text(encoding="utf-8")
    server_input = (ROOT / "port" / "common" / "server" / "host" / "server_input.c").read_text(encoding="utf-8")
    if "halo_stick_clicks_held()" not in loading:
        pytest.skip("the loading screen asks no stick clicks")
    stub = server_input[server_input.index("int halo_stick_clicks_held(void)"):]
    assert "return FALSE;" in stub[:80]
    assert server_input.rindex("#ifdef HALO_HALO2", 0, server_input.index("int halo_stick_clicks_held(void)")) > 0
