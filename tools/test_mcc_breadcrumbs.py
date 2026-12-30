"""MCC's improved nav points ("breadcrumbs") are off unless the player's
setting (game.mcc_nav_points, off by default as MCC ships them) or the map's
breadcrumbs_navpoints_enabled_override turns them on (#4429). While off, the
breadcrumbs_activate_* functions do nothing; the deactivations always run.

The answer and the gate are taken from port/common/mcc/game/mcc_campaign.c
and compiled with stand-ins for the setting and the map's global."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CAMPAIGN = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_campaign.c").read_text(encoding="utf-8")
SCRIPTS = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_scripts.c").read_text(encoding="utf-8")
CONFIG = (ROOT / "port" / "linux" / "src" / "port_config.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^static [a-z]+ " + name + r"\([^;{]*?\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
enum { _hs_unparsed, _hs_type_boolean = 5, _hs_type_real };
static boolean setting;
static long override_value;
static short override_type = _hs_unparsed;
static int config_boolean(char const *name) { return !strcmp(name, "game.mcc_nav_points") && setting; }
static short hs_runtime_scenario_global(char const *name, long **value)
{
    *value = NULL;
    if (strcmp(name, "breadcrumbs_navpoints_enabled_override") || override_type == _hs_unparsed)
        return _hs_unparsed;
    *value = &override_value;
    return override_type;
}

FUNCTIONS

int main(int argc, char **argv)
{
    char const *c = argv[1];
    int ok;
    if (!strcmp(c, "default")) ok = !mcc_breadcrumbs_active();
    else if (!strcmp(c, "setting")) { setting = TRUE; ok = mcc_breadcrumbs_active(); }
    else if (!strcmp(c, "map-on")) { override_type = _hs_type_boolean; override_value = TRUE; ok = mcc_breadcrumbs_active(); }
    else if (!strcmp(c, "map-off")) { override_type = _hs_type_boolean; override_value = FALSE; ok = !mcc_breadcrumbs_active(); }
    else if (!strcmp(c, "gate"))
        ok = !mcc_nav_deactivation(7) && mcc_nav_deactivation(8) && !mcc_nav_deactivation(9) &&
            mcc_nav_deactivation(10) && !mcc_nav_deactivation(11) && mcc_nav_deactivation(12);
    else return 2;
    printf("%s: %s\n", c, ok ? "as MCC" : "not as MCC");
    return ok ? 0 : 1;
}
"""


def run(tmp_path, case, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    body = function(CAMPAIGN, "mcc_breadcrumbs_active") + function(CAMPAIGN, "mcc_nav_deactivation")
    if fault:
        assert fault[0] in body
        body = body.replace(fault[0], fault[1])
    source = tmp_path / "breadcrumbs.c"
    source.write_text(HARNESS.replace("FUNCTIONS", body), encoding="utf-8")
    binary = tmp_path / "breadcrumbs"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    return subprocess.run([str(binary), case], capture_output=True, text=True)


@pytest.mark.parametrize("case", ["default", "setting", "map-on", "map-off", "gate"])
def test_breadcrumbs(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (always on, as before)
    ("default", ("return config_boolean", "return TRUE || config_boolean")),
    # (the map's override not read)
    ("map-on", ("value && *value", "FALSE")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout


def test_activations_gated_deactivations_not():
    nav = CAMPAIGN[CAMPAIGN.index("static void mcc_nav_evaluate(short function, long thread, boolean initialize)\n{"):]
    nav = nav[:nav.index("\n}\n")]
    assert "(mcc_nav_deactivation(function-MCC_HS_CAMPAIGN_FIRST) || mcc_breadcrumbs_active())" in nav
    assert "hs_return(thread,mcc_breadcrumbs_active());" in CAMPAIGN


def test_override_is_map_storage_off_by_default():
    assert 'breadcrumbs=mcc_local_global(runtime,scenario,syntax,\n                    "breadcrumbs_navpoints_enabled_override",_hs_type_boolean);' in SCRIPTS
    assert '"breadcrumbs_navpoints_enabled_override"))) {' not in SCRIPTS
    assert '{ "game.mcc_nav_points", _config_boolean, "false",' in CONFIG
