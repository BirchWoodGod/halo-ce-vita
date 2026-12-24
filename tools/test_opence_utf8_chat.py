"""OpenCE's UTF-8 text chat (their network version 45), bridged both ways
(port/linux/src/delta_chat_bridge.h, port/linux/game/chat.c).

A line's 64-byte text field holds UTF-8 to a machine that takes it: a client
that offered join bit 14, a host whose chat settings set flag 0x08 (ours
always do). Anyone else gets ASCII. Text read from OpenCE is checked as
UTF-8: an invalid byte, a control or "|" becomes "?", and it is cut to 63
bytes where a character ends.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r"""
#include "delta_chat_bridge.h"
#include "delta_chat.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static int same(const char *in, int size, const char *expected)
{
	char out[DELTA_CHAT_BRIDGE_TEXT_SIZE];
	int length = delta_chat_bridge_clean_utf8(in, size, out);

	if (strcmp(out, expected) || length != (int)strlen(expected))
	{
		printf("  got [%s] (%d), wanted [%s]\n", out, length, expected);
		return 0;
	}
	return 1;
}

int main(void)
{
	char text[256], out[DELTA_CHAT_BRIDGE_TEXT_SIZE];
	unsigned char entry[DELTA_CHAT_BRIDGE_LINE_SIZE];
	struct delta_chat_bridge_line line, back;
	int index;

	CHECK(same("\xe4\xbd\xa0\xe5\xa5\xbd\xef\xbc\x8c\xe4\xb8\x96\xe7\x95\x8c", 64,
		"\xe4\xbd\xa0\xe5\xa5\xbd\xef\xbc\x8c\xe4\xb8\x96\xe7\x95\x8c"), "Chinese kept");
	CHECK(same("Caf\xc3\xa9 cr\xc3\xa8me br\xc3\xbbl\xc3\xa9""e, \xc3\xb1", 64,
		"Caf\xc3\xa9 cr\xc3\xa8me br\xc3\xbbl\xc3\xa9""e, \xc3\xb1"), "accented Latin kept");
	CHECK(same("gg \xf0\x9f\x98\x80", 64, "gg \xf0\x9f\x98\x80"), "four bytes kept");
	CHECK(same("  a|b\x01""c\x7f""d  ", 64, "a?b?c?d"), "controls and the bar as '?', spaces trimmed");
	CHECK(same("\xc2\x85x", 64, "?x"), "a C1 control as '?'");
	CHECK(same("\xff""a\xc3", 64, "?a?"), "an invalid byte, and a sequence cut short");
	CHECK(same("\xc0\xaf""a", 64, "??a"), "an overlong sequence");
	CHECK(same("\xed\xa0\x80""a", 64, "???a"), "a surrogate");
	CHECK(same("abc", 2, "ab"), "no more than its size");

	/* (63 bytes at most, cut where a character ends) */
	text[0] = 0;
	for (index = 0; index < 30; index++)
		strcat(text, "\xe4\xb8\xad");
	CHECK(delta_chat_bridge_clean_utf8(text, (int)strlen(text), out) == 63, "21 three-byte characters");
	text[0] = 'x';
	text[1] = 'y';
	text[2] = 0;
	for (index = 0; index < 40; index++)
		strcat(text, "\xc3\xa9");
	CHECK(delta_chat_bridge_clean_utf8(text, (int)strlen(text), out) == 62 && (unsigned char)out[61] == 0xa9,
		"cut before a character that would pass 63 bytes");

	/* (Delta's text for OpenCE: UTF-8, or ASCII to a machine without it) */
	CHECK(delta_chat_bridge_text_for("Caf\xc3\xa9", 5, 1, out) == 5 && !strcmp(out, "Caf\xc3\xa9"), "UTF-8 out");
	CHECK(delta_chat_bridge_text_for("Caf\xc3\xa9", 5, 0, out) == 4 && !strcmp(out, "Cafe"), "ASCII out");
	CHECK(delta_chat_bridge_text_for("\xe4\xbd\xa0", 3, 0, out) == 1 && !strcmp(out, "?"), "Chinese to ASCII");

	/* (a line's entry: the bytes as they are, read back as UTF-8) */
	memset(&line, 0, sizeof(line));
	line.player = 3;
	line.flags = DELTA_CHAT_BRIDGE_TEAM;
	strcpy(line.text, "\xe4\xbd\xa0\xe5\xa5\xbd caf\xc3\xa9");
	delta_chat_bridge_write_line(entry, &line);
	CHECK(delta_chat_bridge_read_line(entry, sizeof(entry), &back) && back.player == 3 &&
		!strcmp(back.text, line.text), "a line's UTF-8 read back");

	/* (our hosts take UTF-8: the settings' flag 0x08) */
	CHECK(DELTA_CHAT_BRIDGE_UTF8 == 0x08, "the flag's bit");
	CHECK(delta_chat_bridge_host_config(_delta_chat_mode_on, 1) & DELTA_CHAT_BRIDGE_UTF8, "a host with chat on takes UTF-8");
	CHECK(!delta_chat_bridge_host_config(_delta_chat_mode_on, 0), "a host that keeps OpenCE out of its chat sets nothing");
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_utf8_chat_bridge(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "utf8_chat.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "utf8_chat"
    sources = ["port/linux/src/delta_chat_bridge.c", "port/linux/src/delta_chat.c", "port/linux/src/delta_chat_words.c",
               "port/linux/src/delta_wire.c", "port/linux/src/delta_peer.c",
               "port/third_party/monocypher/monocypher.c", "port/third_party/monocypher/monocypher-ed25519.c"]
    built = subprocess.run([cc, "-std=gnu11", "-w", "-D__HALO_LINUX_PLATFORM_H", "-include", "pthread.h",
                            "-iquote", str(ROOT / "port/linux/include"), "-iquote", str(ROOT / "port/linux/src"),
                            "-I", str(ROOT / "port/third_party/monocypher"), str(source),
                            *[str(ROOT / name) for name in sources], "-lpthread", "-o", str(binary)],
                           capture_output=True, text=True)
    assert built.returncode == 0, built.stderr[-3000:]
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
