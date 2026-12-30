"""The menus' button pictures drawn as the keyboard's keys or the device's
buttons (port/linux/game/menu_tags.c, pc_menu_key_cap_button):

- an MCC map's pause menu and its questions (mcc_pause_runtime.c's A and B
  pictures, named mcc_pause\\a_butn_sm and b_butn_sm): the keys with the
  keyboard, the device's buttons in the Chupathingy menus, the picture as it
  is in the Xbox menus with a pad, as the stock pause menu (#4430);
- a Custom Edition or HaloMD map's (the carnage report's, Halo PC's
  bitmaps.map pictures): the device's buttons with a pad too (#4401).

The function is taken from menu_tags.c and compiled with stand-ins."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
MENU_TAGS = (ROOT / "port" / "linux" / "game" / "menu_tags.c").read_text(encoding="utf-8")
PAUSE_RUNTIME = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_pause_runtime.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^static int " + name + r"\([^;{]*?\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def define(name):
    match = re.search(r"^#define " + name + r" .*$", MENU_TAGS, re.M)
    assert match, name
    return match.group(0)


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define PC_MENU_TAG_PREFIX "chupathingy_menus\\"
#define MAP_KIND_HALO_PC 6
#define UI_PROMPT_BUTTON_SIZE 20.0f
#define UI_PROMPT_BUTTON_SIZE_SMALL 16.0f
enum { UI_BUTTON_A, UI_BUTTON_B, UI_BUTTON_X, UI_BUTTON_Y, UI_BUTTON_LEFT_SHOULDER, UI_BUTTON_RIGHT_SHOULDER,
    UI_BUTTON_BACK, UI_BUTTON_START };
enum { _menus_xbox, _menus_chupathingy };
DEFINES
static struct { boolean loaded, chupathingy; } menu_tags;
static boolean keyboard, halo_pc_map;
static short menus;
static char const *names[] = { "mcc_pause\\a_butn_sm", "mcc_pause\\b_butn_sm", "mcc_pause\\art_3_64x64",
    "ui\\shell\\bitmaps\\a_butn_sm" };
static char const *tag_get_name(long index) { return names[index]; }
static boolean halo_keyboard_prompts(void) { return keyboard; }
static short menus_chosen(void) { return menus; }
static boolean map_kind_is(unsigned long kinds) { return kinds == MAP_KIND_HALO_PC && halo_pc_map; }

FUNCTION

int main(int argc, char **argv)
{
    char const *c = argv[1];
    float size = 0.f;
    int ok;
    if (!strcmp(c, "mcc-keyboard")) {
        keyboard = TRUE; menus = _menus_xbox;
        ok = pc_menu_key_cap_button(0, &size) == UI_BUTTON_A && size == UI_PROMPT_BUTTON_SIZE_SMALL &&
            pc_menu_key_cap_button(1, &size) == UI_BUTTON_B;
    } else if (!strcmp(c, "mcc-pad-chupathingy")) {
        /* (an MCC map: none of our menu tags loaded) */
        menus = _menus_chupathingy;
        ok = pc_menu_key_cap_button(0, &size) == UI_BUTTON_A && pc_menu_key_cap_button(1, &size) == UI_BUTTON_B;
    } else if (!strcmp(c, "mcc-pad-xbox")) {
        menus = _menus_xbox;
        ok = pc_menu_key_cap_button(0, &size) == -1 && pc_menu_key_cap_button(1, &size) == -1;
    } else if (!strcmp(c, "mcc-other-art")) {
        keyboard = TRUE; menus = _menus_chupathingy;
        ok = pc_menu_key_cap_button(2, &size) == -1;
    } else if (!strcmp(c, "ce-pad")) {
        halo_pc_map = TRUE; menus = _menus_xbox;
        ok = pc_menu_key_cap_button(3, &size) == UI_BUTTON_A && size == UI_PROMPT_BUTTON_SIZE_SMALL;
    } else if (!strcmp(c, "xbox-map-pad")) {
        menus = _menus_xbox;
        ok = pc_menu_key_cap_button(3, &size) == -1;
    } else return 2;
    printf("%s: %s\n", c, ok ? "ok" : "wrong");
    return ok ? 0 : 1;
}
"""


def run(tmp_path, case, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    body = function(MENU_TAGS, "pc_menu_key_cap_button")
    if fault:
        assert fault[0] in body
        body = body.replace(fault[0], fault[1])
    source = tmp_path / "prompts.c"
    source.write_text(HARNESS.replace("DEFINES", define("CHUPATHINGY_PROMPTS") + "\n" + define("MCC_PAUSE_PROMPTS"))
                      .replace("FUNCTION", body), encoding="utf-8")
    binary = tmp_path / "prompts"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-Wno-unused-variable",
                    str(source), "-o", str(binary)], check=True)
    return subprocess.run([str(binary), case], capture_output=True, text=True)


@pytest.mark.parametrize("case", ["mcc-keyboard", "mcc-pad-chupathingy", "mcc-pad-xbox", "mcc-other-art",
                                  "ce-pad", "xbox-map-pad"])
def test_prompt_pictures(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (the MCC pause menu's pictures not read: the Xbox's art for every pad)
    ("mcc-pad-chupathingy", ("strlen(MCC_PAUSE_PROMPTS)) &&", "strlen(MCC_PAUSE_PROMPTS)) && FALSE &&")),
    # (a Custom Edition map's drawn as they are: none with a pad)
    ("ce-pad", (" || map_kind_is(MAP_KIND_HALO_PC)", "")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout


def test_pause_pictures_named_as_ui_maps():
    assert '"mcc_pause\\\\%c_butn_sm",kind == MCC_PAUSE_ART_BUTTON_A ? \'a\' : \'b\'' in PAUSE_RUNTIME
