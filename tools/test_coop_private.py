"""An online co-op game starts PRIVATE again, unless network.coop_public is on.

The setting's only reader went with the retired Server Setup screen, and
co-op's GAME SETUP then started from network.host_public (on), so every
co-op game was listed in Online Games. GAME SETUP now starts a co-op game
from network.coop_public (off) and a multiplayer game from
network.host_public, PUBLIC in a co-op game writes its choice back to
network.coop_public, and a hosted game that becomes co-op (ONLINE CO-OP's
level) goes private at once (port/linux/game/menu_functions.c:
host_starts_private, host_private_set, pc_menus_host_cooperative_choose).

host_starts_private and host_private_set are taken from the game's source and
run against stand-ins for the settings and the listing."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
MENUS = (ROOT / "port" / "linux" / "game" / "menu_functions.c").read_text(encoding="utf-8")
CONFIG = (ROOT / "port" / "linux" / "src" / "port_config.c").read_text(encoding="utf-8")
ENGINE = (ROOT / "source" / "interface" / "ui_widget_event_handler_functions.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_the_defaults():
    assert re.search(r'\{ "network\.coop_public", _config_boolean, "false",', CONFIG)
    assert re.search(r'\{ "network\.host_public", _config_boolean, "true",', CONFIG)


def test_every_new_game_reads_its_own_setting():
    # no game's privacy taken from network.host_public alone any more
    assert 'game_private = !config_boolean("network.host_public")' not in MENUS
    assert MENUS.count("multiplayer.game_private = host_starts_private(hosting_cooperative());") == 2
    choose = function(MENUS, "pc_menus_host_cooperative_choose")
    level = choose.index("ui_widget_port_cooperative_level_choose(map_name, difficulty)")
    private = choose.index("multiplayer.game_private = host_starts_private(TRUE);")
    assert level < private < choose.index("p2p_set_hosting_public(!multiplayer.game_private);")
    assert "if (!was_cooperative)" in choose
    # GAME SETUP's PUBLIC goes through the one setter
    assert "host_private_set(!multiplayer.game_private);" in MENUS
    # the consoles' ONLINE CO-OP, which has no GAME SETUP
    # (the level's choice and the difficulty screen's both start the game
    # through console_host_cooperative_start)
    start = function(ENGINE, "console_host_cooperative_start")
    assert 'p2p_set_hosting_public(config_boolean("network.coop_public"));' in start
    assert start.index("ui_widget_port_cooperative_level_choose(map_name, difficulty)") < start.index("p2p_set_hosting_public(")
    assert "console_host_cooperative_start(widget, map_name," in function(ENGINE, "console_host_cooperative_choose")
    assert ENGINE.count("console_host_cooperative_start(widget, map_name,") == 2


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
static struct { boolean game_private; } multiplayer;
static boolean cooperative, host_public = TRUE, coop_public = FALSE, listed;
static int writes;
static int config_boolean(char const *name)
{
	if (!strcmp(name, "network.coop_public"))
		return coop_public;
	if (!strcmp(name, "network.host_public"))
		return host_public;
	printf("read %s\n", name);
	exit(1);
}
static int config_write(char const *name, char const *value)
{
	if (strcmp(name, "network.coop_public"))
	{
		printf("wrote %s\n", name);
		exit(1);
	}
	coop_public = !strcmp(value, "true");
	writes++;
	return 1;
}
static boolean hosting_cooperative(void)
{
	return cooperative;
}
static void p2p_set_hosting_public(int public)
{
	listed = public;
}
static void platform_log(char const *format, ...)
{
	(void)format;
}
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
int main(void)
{
	/* the defaults: multiplayer public, co-op private */
	CHECK(!host_starts_private(FALSE));
	CHECK(host_starts_private(TRUE));
	/* a multiplayer game made private: that game's only */
	cooperative = FALSE;
	host_private_set(TRUE);
	CHECK(multiplayer.game_private && !listed && writes == 0);
	CHECK(!host_starts_private(FALSE));
	/* a co-op game made public: kept for the next co-op game */
	cooperative = TRUE;
	host_private_set(FALSE);
	CHECK(!multiplayer.game_private && listed && writes == 1);
	CHECK(!host_starts_private(TRUE));
	/* and private again */
	host_private_set(TRUE);
	CHECK(multiplayer.game_private && !listed && writes == 2);
	CHECK(host_starts_private(TRUE));
	/* the same choice again writes nothing */
	host_private_set(TRUE);
	CHECK(writes == 2);
	/* network.host_public off: multiplayer starts private, co-op as its own */
	host_public = FALSE;
	CHECK(host_starts_private(FALSE));
	CHECK(host_starts_private(TRUE));
	printf("ok\n");
	return 0;
}
"""


def test_the_choice_and_what_is_kept(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    functions = function(MENUS, "host_starts_private") + function(MENUS, "host_private_set")
    source = tmp_path / "coop_private.c"
    source.write_text(HARNESS.replace("@FUNCTIONS@", functions), encoding="utf-8")
    program = tmp_path / "coop_private"
    subprocess.run([cc, "-std=c99", "-Wall", "-Werror", "-o", str(program), str(source)], check=True)
    result = subprocess.run([str(program)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
