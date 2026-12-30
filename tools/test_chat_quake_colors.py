"""Quake color codes in names and chat lines (#2974): chat.c's
colored_text leaves the codes out ("^^" a "^") and gives each character
the code it is drawn in, quake_color gives a code its color (Chimera's
table), and both ways of drawing the lines (over the HUD, over the lobby)
draw each run in its color. Built here from chat.c's own functions, with
the game's types stubbed."""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CHAT = (ROOT / "port" / "linux" / "game" / "chat.c").read_text(encoding="utf-8")
CONFIG = (ROOT / "port" / "linux" / "src" / "port_config.c").read_text(encoding="utf-8")

HARNESS = r"""
#include <stdio.h>
#include <string.h>
#include <wchar.h>
typedef int boolean;
typedef unsigned char byte;
typedef float real;
typedef struct { real alpha, red, green, blue; } real_argb_color;
#define TRUE 1
#define FALSE 0
#define NUMBEROF(a) ((long)(sizeof(a) / sizeof((a)[0])))
static int colors_on = 1;
static boolean config_boolean(char const *name) { return !strcmp(name, "chat.colors") && colors_on; }

%s

static void show(wchar_t const *text)
{
	wchar_t out[64];
	byte codes[64];
	long length = colored_text(text, out, codes, 64), index;

	for (index = 0; index < length; index++)
		printf("%%c", (char)out[index]);
	printf("|");
	for (index = 0; index < length; index++)
		printf("%%c", codes[index] ? (char)codes[index] : '.');
	printf("\n");
}

int main(void)
{
	real_argb_color color = { 0.5f, 0, 0, 0 };

	show(L"^1Red^7White");
	show(L"a^^b");
	show(L"^1x^;y");
	show(L"end^");
	show(L"plain");
	colors_on = 0;
	show(L"^1Red^7White");
	printf("%%d %%.2f %%.0f %%.0f %%.0f\n", quake_color('1', 0.5f, &color), color.alpha, color.red * 255,
		color.green * 255, color.blue * 255);
	printf("%%d\n", quake_color(';', 1.0f, &color));
	printf("%%d %%.0f %%.0f %%.0f\n", quake_color('q', 1.0f, &color), color.red * 255, color.green * 255,
		color.blue * 255);
	return 0;
}
"""


def function(name):
    start = CHAT.index(name)
    end = CHAT.index("\n}\n", start) + 3
    return CHAT[start:end]


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    cc = next((shutil.which(n) for n in ("clang", "cc", "gcc") if shutil.which(n)), None)
    if not cc:
        pytest.skip("no C compiler")
    table_start = CHAT.index("static struct\n{\n\tchar code;")
    table = CHAT[table_start:CHAT.index("};\n", table_start) + 3]
    source = "\n".join([table, function("static boolean quake_color("), function("static long colored_text(")])
    folder = tmp_path_factory.mktemp("quake")
    (folder / "harness.c").write_text(HARNESS % source, encoding="utf-8")
    result = subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(folder / "harness.c"), "-o",
                             str(folder / "harness")], capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    return subprocess.run([str(folder / "harness")], capture_output=True, text=True, check=True).stdout.splitlines()


def test_codes_are_left_out_and_each_letter_keeps_its_code(output):
    assert output[0] == "RedWhite|11177777"
    assert output[1] == "a^b|..."
    assert output[2] == "xy|1."
    assert output[3] == "end^|...."
    assert output[4] == "plain|....."


def test_off_hides_the_codes_without_their_colors(output):
    assert output[5] == "RedWhite|........"


def test_a_code_is_chimeras_color_with_the_lines_alpha(output):
    assert output[6] == "1 0.50 255 0 0"
    assert output[7] == "0"
    assert output[8] == "1 188 188 188"


def test_both_ways_of_drawing_draw_each_run_in_its_color():
    draw = function("static short draw_entry(")
    assert "part[run] == part[index] && code[run] == code[index]" in draw
    assert "quake_color(code[index], color.alpha, &color);" in draw
    overlay = function("static float overlay_entry(")
    assert overlay.count("overlay_runs(") == 2
    assert "overlay_colored(entry->text, caret," in overlay
    # (the line being typed shows its codes)
    assert "if (caret)\n\t{\n\t\tfor (count = 0; entry->text[count]" in draw


def test_the_setting_is_on_by_default_everywhere():
    entry = CONFIG[CONFIG.index('{ "chat.colors"'):]
    entry = entry[:entry.index("},")]
    assert '_config_boolean, "true"' in entry and "_platform_all | _platform_xbox" in entry


def test_the_name_suffix_and_each_run_start_in_place():
    draw = function("static short draw_entry(")
    assert "name_suffix_plain(plain, plain_codes, count);" in draw
    # (a run after the line's start less the leading width its own drawing
    # adds: no gap inside a word whose colors change)
    assert "(index > breaks[line] ? lead : 0)" in draw
    assert "overlay_name_suffix_plain(name, name_codes);" in function("static float overlay_entry(")

