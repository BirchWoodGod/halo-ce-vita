"""The chat's repeat check for the server's lines (port/linux/game/chat.c's
server_line_repeated, game issue #1530): the same line again in a burst
(a host that sends it both ways, as a notice and over Delta, or a notice
sent every second) shows once, however long the burst goes on; a line the
host repeats on purpose, further apart (a reminder every ten seconds),
shows each time.

The function and its constants are taken from chat.c as they are and run
on a made-up clock."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CHAT = (ROOT / "port" / "linux" / "game" / "chat.c").read_text(encoding="utf-8")

HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef unsigned int delta_u32;
typedef int boolean;
#define TRUE 1
#define FALSE 0
enum { NOTICE_REPEAT_TIME = %(repeat)s, NOTICE_RECENT = %(recent)s };
static unsigned long clock_now;
static unsigned long system_milliseconds(void) { return clock_now; }
static delta_u32 delta_chat_fingerprint(const char *text, int length)
{
	delta_u32 hash = 2166136261u;
	while (length-- > 0)
		hash = (hash ^ (unsigned char)*text++) * 16777619u;
	return hash;
}
static struct
{
	delta_u32 notice_fingerprints[NOTICE_RECENT];
	unsigned long notice_times[NOTICE_RECENT];
	short notice_next;
} chat;
%(function)s
int main(void)
{
	char text[256];
	unsigned long at;

	while (scanf("%%lu %%255[^\n]\n", &at, text) == 2)
	{
		clock_now = at;
		printf("%%d\n", server_line_repeated(text, (int)strlen(text)) ? 0 : 1);
	}
	return 0;
}
"""


def constant(name):
    found = re.search(r"\b" + name + r" = (\d+),", CHAT)
    assert found, name
    return found.group(1)


@pytest.fixture(scope="module")
def shown(tmp_path_factory):
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    start = CHAT.index("static boolean server_line_repeated(")
    function = CHAT[start:CHAT.index("\n}\n", start) + 3]
    directory = tmp_path_factory.mktemp("server_lines")
    source = directory / "harness.c"
    source.write_text(HARNESS % {"repeat": constant("NOTICE_REPEAT_TIME"), "recent": constant("NOTICE_RECENT"),
                                 "function": function}, encoding="utf-8")
    program = directory / "harness"
    subprocess.run([cc, "-std=c99", "-Wall", "-Werror", "-o", str(program), str(source)], check=True)

    def run(lines):
        out = subprocess.run([str(program)], input="".join(f"{at} {text}\n" for at, text in lines),
                             capture_output=True, text=True, check=True).stdout.split()
        return [int(value) for value in out]
    return run


def test_a_line_sent_both_ways_shows_once(shown):
    assert shown([(1000, "Welcome to the server"), (1040, "Welcome to the server")]) == [1, 0]


def test_a_notice_every_second_shows_once(shown):
    lines = [(1000 + second * 1000, "Server is restarting") for second in range(30)]
    assert shown(lines) == [1] + [0] * 29


def test_a_reminder_the_host_repeats_shows_each_time(shown):
    lines = [(1000 + 10000 * time, "Type !rules for the rules") for time in range(4)]
    assert shown(lines) == [1, 1, 1, 1]


def test_spaces_at_either_end_do_not_count(shown):
    assert shown([(1000, "Double kill"), (1100, "  Double kill ")]) == [1, 0]


def test_other_lines_in_between_do_not_hide_a_repeat(shown):
    lines = [(1000, "Red team scores"), (1300, "Blue team scores"), (1600, "Red team scores")]
    assert shown(lines) == [1, 1, 0]
