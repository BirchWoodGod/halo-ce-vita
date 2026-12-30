"""What a new server has besides the program: the example custom game type
(server/gametypes, the text the server writes into admin/gametypes at its
first start, never a file of the download: admin/ is the host's) reads with
the server's own reader, every playlist's game types are a built-in's or
that example, and the README's links into docs/ name pages the download has
(tools/ci_build.py's server_dist copies them)."""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HOST = ROOT / "port" / "linux" / "host"
# (the server's units; their headers are still in HOST)
HOST_UNITS = ROOT / "port" / "common" / "server" / "host"
SERVER = ROOT / "server"

DRIVER = r"""
#include "server_config.h"
#include <stdio.h>
#include <string.h>

/* driver gametype|playlist <file>: the file read as the server reads one it
is given to save; a game type's base and file text again, a playlist's
entries */
int main(int argc, char **argv)
{
	static char text[SERVER_GAMETYPE_TEXT_SIZE * 4];
	static char out[SERVER_GAMETYPE_TEXT_SIZE];
	static struct server_playlist playlist;
	struct server_gametype gametype;
	char error[SERVER_CONFIG_ERROR_SIZE];
	FILE *file = argc == 3 ? fopen(argv[2], "rb") : NULL;
	size_t size;
	int index;

	if (argc == 2 && !strcmp(argv[1], "example"))
	{
		printf("%s\n%s", server_gametype_example_name, server_gametype_example_text);
		return 0;
	}
	if (!file)
		return 2;
	size = fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	if (!strcmp(argv[1], "gametype"))
	{
		if (!server_gametype_parse(text, size, &gametype, error, sizeof(error)))
		{
			printf("error: %s\n", error);
			return 1;
		}
		if (server_gametype_format(&gametype, "check", out, sizeof(out)) < 0)
			return 3;
		printf("base %s\n%s", server_builtins[gametype.values[SERVER_GAMETYPE_BASE]].name, out);
		return 0;
	}
	if (!server_playlist_parse(text, size, 1, &playlist, error, sizeof(error)))
	{
		printf("error: %s\n", error);
		return 1;
	}
	for (index = 0; index < playlist.count; index++)
		printf("%s %s\n", playlist.entries[index].map, playlist.entries[index].game_type);
	return 0;
}
"""


@pytest.fixture(scope="module")
def reader(tmp_path_factory):
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("download")
    driver = folder / "driver.c"
    driver.write_text(DRIVER, encoding="utf-8")
    binary = folder / "reader"
    result = subprocess.run(
        [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g", f"-I{HOST}", str(driver),
         str(HOST_UNITS / "server_config.c"), str(HOST_UNITS / "command_line.c"), "-o", str(binary)],
        capture_output=True, text=True)
    assert result.returncode == 0, result.stderr

    def read(kind, path):
        run = subprocess.run([str(binary), kind] + ([str(path)] if path else []), capture_output=True, text=True)
        return run.returncode, run.stdout

    return read


def builtins():
    source = (HOST_UNITS / "server_config.c").read_text()
    table = source[source.index("server_builtins[] ="):]
    return set(re.findall(r'\{ "(\w+)",', table[:table.index("\n};")]))


def test_the_example_game_type_reads(reader):
    files = sorted((SERVER / "gametypes").glob("*.toml"))
    assert [path.name for path in files] == ["example_snipers.toml"]
    for path in files:
        status, output = reader("gametype", path)
        assert status == 0, output
        # (a name the server takes, and never a built-in's, which would be played in its place)
        assert re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,30}", path.stem) and path.stem not in builtins()
    assert output.startswith("base team_slayer\n")
    for line in ('name = "Snipers"', "score_limit = 50", 'weapon_set = "sniping"', 'red = "none"'):
        assert line in output, output
    # (the server's own copy, written at a first start, is this file)
    status, output = reader("example", None)
    assert status == 0 and output == "example_snipers\n" + files[0].read_text()
    admin = (HOST_UNITS / "server_admin.c").read_text()
    first = admin[admin.index("void server_admin_first_start(void)"):]
    first = first[:first.index("\n}\n")]
    # (only into a folder it has just made: never over a host's file)
    assert "if (platform_make_folder(game_path) != 0)\n\t\treturn;" in first and "server_gametype_example_text" in first
    assert "server_admin_first_start();" in (HOST_UNITS / "dedicated.c").read_text()


def test_every_playlist_names_game_types_the_download_has(reader):
    known = builtins() | {path.stem for path in (SERVER / "gametypes").glob("*.toml")}
    assert "slayer" in known and "grifball" in known
    playlists = sorted((SERVER / "playlists").glob("*.txt"))
    assert len(playlists) >= 10
    for path in playlists:
        status, output = reader("playlist", path)
        assert status == 0, f"{path.name}: {output}"
        types = [line.split()[-1] for line in output.splitlines()]
        assert types and [name for name in types if name not in known] == [], path.name
    status, output = reader("playlist", SERVER / "playlists" / "custom_game_types.txt")
    assert "bloodgulch example_snipers" in output.splitlines()


def test_the_download_has_what_its_readme_links_to():
    readme = (SERVER / "README.md").read_text()
    pages = set(re.findall(r"\]\((docs/[\w.-]+\.md)", readme))
    assert "docs/playlists.md" in pages and "docs/quickstart.md" in pages
    assert [page for page in sorted(pages) if not (SERVER / page).is_file()] == []
    build = (ROOT / "tools" / "ci_build.py").read_text()
    dist = build[build.index("def server_dist("):]
    dist = dist[:dist.index("write_licenses(dist")]
    assert '(ROOT / "server/docs").glob("*.md")' in dist and 'dist / "docs"' in dist
    # (nothing of the host's own folders: an update would write over it)
    assert '"admin"' not in dist
    # (the docs say where a host finds them)
    for page in (SERVER / "docs" / "playlists.md", ROOT / "docs" / "site" / "pages" / "hosting-and-servers.md"):
        text = page.read_text()
        assert "ustom game types" in text and "admin/gametypes/" in text and "sv_gametype_new" in text, page.name


def test_the_linux_download_has_a_start_script(tmp_path):
    """start-server.sh: a POSIX shell script the download carries (not
    Windows', which has start-server.bat), executable, that sets the
    playlist and name and runs the server from its own folder."""
    import os
    import stat
    script = SERVER / "linux" / "start-server.sh"
    text = script.read_text()
    assert text.startswith("#!/bin/sh\n") and "\r" not in text
    assert script.stat().st_mode & stat.S_IXUSR
    assert subprocess.run(["sh", "-n", str(script)]).returncode == 0
    build = (ROOT / "tools" / "ci_build.py").read_text()
    dist = build[build.index("def server_dist("):]
    assert 'shutil.copy2(ROOT / "server/linux/start-server.sh", dist / "start-server.sh")' in dist
    assert "start-server.sh" in (SERVER / "README.md").read_text()
    # (run in a folder with a stand-in server: it gets the settings, the
    # folder, and the arguments)
    shutil.copy2(script, tmp_path / "start-server.sh")
    stand_in = tmp_path / "chupathingyce-server"
    stand_in.write_text('#!/bin/sh\necho "$HALO_DEDICATED|$HALO_DEDICATED_NAME|$(pwd -P)|$*"\n')
    stand_in.chmod(0o755)
    environment = {key: value for key, value in os.environ.items() if not key.startswith("HALO_")}
    run = subprocess.run([str(tmp_path / "start-server.sh"), "cmd", "sv_status"], capture_output=True, text=True,
                         cwd="/", env=environment)
    assert run.stdout.strip() == f"playlists/free_for_all.txt|My Server|{tmp_path.resolve()}|cmd sv_status", run
