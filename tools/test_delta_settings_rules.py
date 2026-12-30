"""Settings that follow the profile (port/linux/src/delta_settings_rules.h):
the fields Halo 1 and Halo 2 sync, the site's name and value rules, a save
built as /v1/social/settings takes it, and which set wins.

The header is compiled with the system's C compiler and its rules run."""
import json
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "port" / "linux" / "src" / "delta_settings_rules.h"

PROGRAM = r"""
#include <stdio.h>
#include "delta_settings_rules.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

int main(int argc, char **argv)
{
	int failed = 0, k;
	char text[DELTA_SETTINGS_BYTES], fields[DELTA_SETTINGS_BYTES + 256];
	struct delta_settings_save save;
	const struct delta_settings_field *field;

	/* (the save's members, printed for the test to read as JSON) */
	if (argc > 1)
	{
		delta_settings_begin(&save, text, (int)sizeof(text));
		delta_settings_add(&save, argv[1], "controller.look_sensitivity", "7");
		delta_settings_add(&save, argv[1], "controller.invert_look", "true");
		delta_settings_add(&save, argv[1], "mouse.sensitivity", "1.25");
		delta_settings_add(&save, argv[1], "controller.button_layout", "Bumper Jumper");
		if (delta_settings_save_fields(fields, (int)sizeof(fields), argv[1], &save, 1800000000LL) < 0)
			return 2;
		printf("{%s}\n", fields);
		return 0;
	}

	/* the fields: Halo 1's and Halo 2's, every name one the site takes */
	for (k = 0; (field = delta_settings_field("halo2", k)) != NULL; k++)
		CHECK(delta_settings_name_valid(field->name));
	CHECK(k == 9);
	for (k = 0; (field = delta_settings_field("halo1", k)) != NULL; k++)
		CHECK(delta_settings_name_valid(field->name));
	CHECK(k == 8);
	CHECK(!delta_settings_field("halo3", 0));
	CHECK(!delta_settings_field("stubbs", 0));
	CHECK(!delta_settings_field(NULL, 0));
	CHECK(delta_settings_find("halo2", "controller.button_layout") != NULL);
	CHECK(delta_settings_find("halo1", "controller.button_layout") == NULL);
	CHECK(delta_settings_find("halo1", "video.resolution") == NULL);

	/* the site's names */
	CHECK(delta_settings_name_valid("mouse.invert"));
	CHECK(!delta_settings_name_valid(""));
	CHECK(!delta_settings_name_valid("Mouse"));
	CHECK(!delta_settings_name_valid("a b"));
	CHECK(!delta_settings_name_valid("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"));

	/* values: each its kind's */
	delta_settings_begin(&save, text, (int)sizeof(text));
	CHECK(delta_settings_add(&save, "halo1", "controller.look_sensitivity", "3"));
	CHECK(!delta_settings_add(&save, "halo1", "controller.look_sensitivity", "fast"));
	CHECK(!delta_settings_add(&save, "halo1", "controller.look_sensitivity", ""));
	CHECK(!delta_settings_add(&save, "halo1", "controller.look_sensitivity", "1e12"));
	CHECK(delta_settings_add(&save, "halo1", "controller.invert_look", "false"));
	CHECK(!delta_settings_add(&save, "halo1", "controller.invert_look", "1"));
	CHECK(!delta_settings_add(&save, "halo1", "controller.button_layout", "Default"));
	CHECK(!delta_settings_add(&save, "halo2", "controller.button_layout", "quote\"d"));
	CHECK(!delta_settings_add(&save, "halo1", "video.resolution", "1920x1080"));
	CHECK(save.count == 2);
	CHECK(!strcmp(text, "\"controller.look_sensitivity\": 3, \"controller.invert_look\": false"));

	/* a save: an empty one, or a title that doesn't sync, isn't one */
	delta_settings_begin(&save, text, (int)sizeof(text));
	CHECK(delta_settings_save_fields(fields, (int)sizeof(fields), "halo2", &save, 5) < 0);
	CHECK(delta_settings_add(&save, "halo2", "mouse.invert", "true"));
	CHECK(delta_settings_save_fields(fields, (int)sizeof(fields), "halo3", &save, 5) < 0);
	CHECK(delta_settings_save_fields(fields, 8, "halo2", &save, 5) < 0 && !fields[0]);
	CHECK(delta_settings_save_fields(fields, (int)sizeof(fields), "halo2", &save, 5) > 0);
	/* (no room: nothing half added) */
	delta_settings_begin(&save, text, 40);
	CHECK(delta_settings_add(&save, "halo2", "mouse.invert", "true"));
	CHECK(!delta_settings_add(&save, "halo2", "controller.look_sensitivity", "3"));
	CHECK(save.count == 1 && !strcmp(text, "\"mouse.invert\": true"));

	/* which set wins: the newest */
	CHECK(delta_settings_decide(0, 0, 0) == DELTA_SETTINGS_KEEP);
	CHECK(delta_settings_decide(100, 0, 0) == DELTA_SETTINGS_SEND);
	CHECK(delta_settings_decide(100, 100, 100) == DELTA_SETTINGS_KEEP);
	CHECK(delta_settings_decide(100, 100, 200) == DELTA_SETTINGS_TAKE);
	CHECK(delta_settings_decide(300, 100, 200) == DELTA_SETTINGS_SEND);
	CHECK(delta_settings_decide(150, 100, 200) == DELTA_SETTINGS_TAKE);
	CHECK(delta_settings_decide(0, 0, 200) == DELTA_SETTINGS_TAKE);
	return failed != 0;
}
"""


@pytest.fixture(scope="module")
def program(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("settings_rules")
    source = folder / "rules.c"
    source.write_text(PROGRAM, encoding="utf-8")
    built = folder / "rules"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(HEADER.parent), str(source), "-o", str(built)],
                   check=True)
    return built


def test_settings_rules(program):
    result = subprocess.run([str(program)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("title, names", [
    ("halo1", ["controller.look_sensitivity", "controller.invert_look", "mouse.sensitivity"]),
    ("halo2", ["controller.look_sensitivity", "controller.invert_look", "mouse.sensitivity", "controller.button_layout"]),
])
def test_a_save_is_what_the_site_takes(program, title, names):
    # (the site's own rules, docs: one flat object, names [a-z0-9_.]{1,64},
    # text, numbers, true or false; 8 KiB at most)
    body = json.loads(subprocess.run([str(program), title], capture_output=True, text=True, check=True).stdout)
    assert body["action"] == "save" and body["title"] == title and body["changed"] == 1800000000
    assert list(body["settings"]) == names
    assert body["settings"]["controller.look_sensitivity"] == 7
    assert body["settings"]["controller.invert_look"] is True
    assert body["settings"]["mouse.sensitivity"] == 1.25
    assert len(json.dumps(body["settings"]).encode()) <= 8192
