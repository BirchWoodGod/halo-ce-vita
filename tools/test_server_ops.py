"""A dedicated server's OPs (sv_op, server/docs/moderation.md "OPs"): the codes,
the "!op <code>" sign-in line, the chat commands an OP may say, the "[OP]"
claim, and ops.txt's lines.

The functions are taken from port/common/server/host/server_commands.c and compiled
with port/common/content/game/content_sha256.c; where the host's chat asks about a
line (chat.c's host_line), what the audit keeps of sv_op and where sv_op is
taken from are read from the source.

Based on work by Guven and chester (OpenCE #888), relicensed GPL-3.0 under
the 12-05 grant."""
import hashlib
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
COMMANDS = (ROOT / "port" / "common" / "server" / "host" / "server_commands.c").read_text(encoding="utf-8")
CHAT = (ROOT / "port" / "linux" / "game" / "chat.c").read_text(encoding="utf-8")
ROLES = (ROOT / "server" / "platform" / "control_roles.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def block(source, start, end):
    first = source.index(start)
    return source[first:source.index(end, first) + len(end)]


HARNESS = r"""
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "content_sha256.h"
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define csstrcasecmp strcasecmp
@ENUM@
@DEFINES@
@STRUCT@
static unsigned char bytes[64];
static int next;
static unsigned char const *byte_from_list(void) { return &bytes[next++ % 64]; }
@FUNCTIONS@
int main(void)
{
	char code[OP_CODE_LENGTH + 1];
	char hash[OP_CODE_HASH_SIZE];
	char line[256];
	char const *rest;
	struct server_op ops[2];
	int index;

	/* every byte from 0 to 255 in turn: 248 and up skipped (31 letters) */
	for (index = 0; index < 64; index++)
		bytes[index] = (unsigned char)(index * 4 + 3);
	op_code_make(code, byte_from_list);
	printf("code %s\n", code);
	op_code_hash("  AbcDefGhjk  ", hash);
	printf("hash %s\n", hash);
	op_code_hash("abcdefghj", hash);
	printf("short [%s]\n", hash);
	op_code_hash("abcdefghjk x", hash);
	printf("more [%s]\n", hash);
	printf("login %d", op_login_line("!OP abc", &rest));
	printf(" [%s]", rest);
	printf(" %d %d %d\n", op_login_line("!op", &rest), op_login_line("!opx", &rest), op_login_line("op 1", &rest));
	printf("kick %d", op_chat_line("!Kick 3 camping", line, sizeof(line)));
	printf(" [%s]\n", line);
	printf("ban %d", op_chat_line("!ban 3 1d", line, sizeof(line)));
	printf(" [%s]\n", line);
	printf("none %d %d %d %d\n", op_chat_line("!kicker 3", line, sizeof(line)), op_chat_line("!next", line, sizeof(line)),
		op_chat_line("!map bloodgulch ctf", line, sizeof(line)), op_chat_line("kick 3", line, sizeof(line)));
	printf("claimed %d %d %d %d\n", op_claimed("[OP] hi", 7), op_claimed("  [op]hi", 8), op_claimed("[O] hi", 6),
		op_claimed("hi [OP]", 7));
	op_code_hash("abcdefghjk", hash);
	snprintf(line, sizeof(line), "%s\tPlayer1", hash);
	printf("parse %d", op_parse_line(line, &ops[0]));
	printf(" [%s]", ops[0].name);
	printf(" %d %d\n", op_parse_line("abc\tPlayer1", &ops[1]), op_parse_line("", &ops[1]));
	snprintf(ops[1].code_hash, sizeof(ops[1].code_hash), "%s", "");
	snprintf(ops[1].name, sizeof(ops[1].name), "%s", "Other");
	printf("find %ld %ld %ld %ld\n", op_find(ops, 2, hash), op_find(ops, 2, ""), op_find_name(ops, 2, "player1"),
		op_find_name(ops, 2, "nobody"));
	return 0;
}
"""


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    ops = COMMANDS[COMMANDS.index("/* ---------- OPs:"):]
    enum = block(ops, "enum\n{\n\tMAXIMUM_OPS", "};")
    defines = "\n".join(re.findall(r"^#define OP_CODE_LETTERS .*$", ops, re.M))
    struct = block(ops, "struct server_op\n{", "};")
    names = ["op_find", "op_find_name", "op_parse_line", "op_code_make", "op_code_hash", "op_login_line",
             "op_chat_line", "op_claimed"]
    source = HARNESS.replace("@ENUM@", enum).replace("@DEFINES@", defines).replace("@STRUCT@", struct)
    source = source.replace("@FUNCTIONS@", "\n".join(function(ops, name) for name in names))
    folder = tmp_path_factory.mktemp("server_ops")
    (folder / "test.c").write_text(source, encoding="utf-8")
    game = ROOT / "port" / "linux" / "game"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-I", str(game),
                    "-o", str(folder / "test"), str(folder / "test.c"), str(ROOT / "port" / "common" / "content" / "game" / "content_sha256.c")], check=True)
    lines = subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()
    return dict(line.split(" ", 1) for line in lines)


def test_a_code_is_ten_letters_none_that_look_alike(output):
    code = output["code"]
    assert re.fullmatch(r"[a-hj-km-np-z2-9]{10}", code)
    # (bytes 3, 7, 11 ... : the first letter is 3 % 31's)
    assert code[0] == "abcdefghjkmnpqrstuvwxyz23456789"[3]


def test_the_hash_is_the_codes_sha256_as_typed(output):
    assert output["hash"] == hashlib.sha256(b"abcdefghjk").hexdigest()
    assert output["short"] == "[]" and output["more"] == "[]"


def test_the_sign_in_line(output):
    assert output["login"] == "1 [ abc] 1 0 0"


def test_an_ops_commands_are_four_with_a_moderators_role(output):
    assert output["kick"] == "1 [sv_kick 3 camping]"
    assert output["ban"] == "1 [sv_ban 3 1d]"
    # (no map commands: a moderator here has no map permission)
    assert output["none"] == "0 0 0 0"


def test_a_claim_of_op(output):
    assert output["claimed"] == "1 1 0 0"


def test_ops_txt_lines(output):
    assert output["parse"] == "1 [Player1] 0 0"
    assert output["find"] == "0 -1 0 -1"


SAVE_HARNESS = r"""
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define HALO_PORT_MAXIMUM_NETWORK_PLAYERS 32
#define COMMAND_LINE_MAXIMUM_LENGTH 255
#define OPS_FILE "ops.txt"
#define OPS_FILE_NEW "ops.txt.new"
@ENUM@
@STRUCT@
@STATE@
int posix_stream_owner_only(void *stream);
@FUNCTIONS@
int main(void)
{
	snprintf(server_ops.list[0].code_hash, OP_CODE_HASH_SIZE, "%064d", 0);
	snprintf(server_ops.list[0].name, sizeof(server_ops.list[0].name), "Player1");
	server_ops.count = 1;
	return server_ops_save() ? 0 : 1;
}
"""


def test_ops_txt_is_its_owners_alone_to_read(tmp_path):
    import os
    import stat
    import sys

    if sys.platform == "win32":
        pytest.skip("a file's access is its folder's on Windows")
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    ops = COMMANDS[COMMANDS.index("/* ---------- OPs:"):]
    source = SAVE_HARNESS.replace("@ENUM@", block(ops, "enum\n{\n\tMAXIMUM_OPS", "};"))
    source = source.replace("@STRUCT@", block(ops, "struct server_op\n{", "};"))
    source = source.replace("@STATE@", block(ops, "static struct\n{\n\tstruct server_op list", "} server_ops;"))
    source = source.replace("@FUNCTIONS@", function(ops, "server_ops_save"))
    (tmp_path / "test.c").write_text(source, encoding="utf-8")
    # (with the platform's own posix_stream_owner_only, taken from its file)
    files = (ROOT / "port" / "linux" / "src" / "posix_files.c").read_text(encoding="utf-8")
    (tmp_path / "owner.c").write_text("#include <stdio.h>\n#include <sys/stat.h>\n"
        + function(files, "posix_stream_owner_only"), encoding="utf-8")
    subprocess.run([compiler, "-std=gnu99", "-Wall", "-Werror", "-o", str(tmp_path / "test"),
                    str(tmp_path / "test.c"), str(tmp_path / "owner.c")], check=True)
    # (over a list an older server wrote, which others could read)
    old = tmp_path / "ops.txt"
    old.write_text("old\n")
    old.chmod(0o644)
    previous = os.umask(0o022)
    try:
        subprocess.run([str(tmp_path / "test")], check=True, cwd=tmp_path)
    finally:
        os.umask(previous)
    assert old.read_text() == "0" * 64 + "\tPlayer1\n"
    assert stat.S_IMODE(old.stat().st_mode) == 0o600
    assert not (tmp_path / "ops.txt.new").exists()


def test_the_chat_asks_before_anything_else_hears_the_line():
    host_line = function(CHAT, "host_line")
    assert host_line.index("chat.op_check(") < host_line.index("lua_sapp_chat(")
    assert host_line.index("CHAT_OP_LINE_TAKEN") < host_line.index("route(")
    assert '"[OP] "' in host_line


def test_the_code_stays_out_of_the_audit_and_the_console():
    op = function(COMMANDS, "command_op")
    assert op.index('strcmp(server_command_running.actor->via, "web")') < op.index("op_code_make(")
    assert "server_command_running.secret = TRUE;" in op
    assert "server_command_running.secret ? NULL : output->text" in COMMANDS
    # (the sign-in's log lines name the player, never what they said)
    for log in re.findall(r"platform_log\([^;]*;", function(COMMANDS, "server_ops_login_line")):
        assert ", code" not in log and "hash" not in log, log
    assert "platform_log(\"%s said an OP code that is none\", name)" in function(COMMANDS, "server_ops_login_line")


def test_making_ops_needs_the_roles_permission():
    for name in ("sv_op", "sv_deop", "sv_ops"):
        assert re.search(r'\{ "' + name + r'", CONTROL_PERMISSION_ROLES,', ROLES), name


def test_an_op_acts_as_a_moderator():
    update = function(COMMANDS, "server_ops_update")
    assert "SERVER_ROLE_MODERATOR" in update and "server_role_permissions(SERVER_ROLE_MODERATOR)" in update
    assert "network_player_is_valid(&game->players[index])" in update
