"""The Vita levels' maker without a game (port/linux/game/halo2/h3_vita_maps.c): chupathingy --make-vita-maps.

The maker is built into a small program with the system's own process and file units (posix_process.c, posix_files.c
and posix_net.c; on Windows win32_process.c, win32_files.c, win32_net.c and win32_p2p.c). Started with no arguments but the
settings the maker gives its copies, that program is a stand-in for the copy that makes one level: it checks the
settings it was given, prints progress and writes made-up files where the game's make writes the level's. So the
tests run what differs between systems - the copy started and read, its environment, the folders, the files' line
ends, a copy stopped, a copy that must not outlive the maker - on Linux, Windows and macOS alike, with no game and no
game files. --send-vita-maps (vita_maps_send.c) sends what was made to a stand-in for the Vita's file server."""
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_vita_wizard import Server  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
WINDOWS = ROOT / "port" / "windows" / "src"
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"
ZLIB = ROOT / "port" / "third_party" / "zlib"
ZLIB_SOURCES = ("adler32.c", "crc32.c", "inffast.c", "inflate.c", "inftrees.c", "uncompr.c", "zutil.c")
WINDOWS_HOST = os.name == "nt"

HARNESS = r"""
/* makertool: h3_vita_maps.c's maker, and a stand-in for the copy of the game it runs for each level */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define nap(milliseconds) Sleep(milliseconds)
#else
#include <unistd.h>
#define nap(milliseconds) usleep((milliseconds) * 1000)
#endif
#include "h3_vita_maps.h"
#include "made_delta.h"

void platform_log(const char *format, ...)
{
	va_list list;

	va_start(list, format);
	vfprintf(stderr, format, list);
	va_end(list);
	fputc('\n', stderr);
}

/* (what the platform units call of the app's, none of it reached here) */
#ifdef _WIN32
int discord_register_windows(void) { return 0; }
int link_register_windows(void) { return 0; }
#else
int discord_register_desktop_file(void) { return 0; }
int link_register_desktop_file(void) { return 0; }
int link_register_query_answer(void) { return 0; }
#ifdef __APPLE__
int discord_register_application_valid(void) { return 0; }
int discord_register_old_json_ours(void) { return 0; }
int macos_register_discord_scheme(void) { return 0; }
#endif
#endif

static int is(char const *name, char const *value)
{
	char const *got = getenv(name);

	return got && !strcmp(got, value);
}

static void made_up(char const *folder, char const *level, char const *suffix, unsigned seed, long size)
{
	char path[1400];
	FILE *file;
	long k;

	snprintf(path, sizeof(path), "%s/%s%s", folder, level, suffix);
	if (!(file = fopen(path, "wb")))
		return;
	for (k = 0; k < size; k++)
	{
		seed = seed * 1664525u + 1013904223u;
		/* (line ends among the bytes: a file opened as text on Windows would not keep them) */
		fputc(k % 97 == 0 ? '\n' : k % 89 == 0 ? '\r' : (int)(seed >> 24), file);
	}
	fclose(file);
}

/* the copy: one level "made" as the game's make leaves it (h3_level.c's and h2_level.c's vita_make_result) */
static int copy(char const *result_path)
{
	char const *test = getenv("HALO_NETWORK_TEST"), *halo2 = getenv("HALO_H2_VITA_MAKE_FOLDER"),
		*halo3 = getenv("HALO_H3_PIXEL_PACK_FOLDER"), *folder = halo2 ? halo2 : halo3, *seed = getenv("MAKER_TEST_SEED");
	char level[128] = "", path[1400], why[200] = "";
	int image_pass = is("HALO_H3_LEVEL_IMAGE_WRITE", "1"), k;
	FILE *file;

	/* (a local game: the copy never takes the network's port, so a make runs beside a game that holds it) */
	if (test && !strncmp(test, "local:", 6))
	{
		snprintf(level, sizeof(level), "%s", test + 6);
		if (strchr(level, ':'))
			*strchr(level, ':') = 0;
	}
	/* (what the maker must have set, and what it must have left of its own environment) */
	if (!folder || !level[0] || !is("HALO_H3_VITA_MAKE_EXIT", "1") || !is("HALO_HIDDEN_WINDOW", "true") ||
		!is("HALO_NET_ONLINE", "false") || !is("SDL_AUDIO_DRIVER", "dummy") || !is("MAKER_TEST_KEPT", "kept as it was") ||
		!getenv("HALO_DISCORD_APPLICATION") || !is("HALO_H3_VITA_MAKE", "1") || !is("HALO_H2_CAPS", "vita"))
		snprintf(why, sizeof(why), "the copy's settings are not the maker's");
	if (halo2 && (!is("HALO_H2_DIRECT", "0") || !getenv("HALO_PACK_MENUS") || strncmp(getenv("HALO_PACK_MENUS"), "halo2", 5)))
		snprintf(why, sizeof(why), "the Halo 2 copy's settings are not the maker's");
	if (halo3 && !image_pass && !is("HALO_H3_PIXEL_PACK_WRITE", "1"))
		snprintf(why, sizeof(why), "the pack's make was not asked to write the pack");
	/* (the second make reads the pack: the first one's setting must be gone, not empty) */
	if (halo3 && image_pass && (getenv("HALO_H3_PIXEL_PACK_WRITE") || !is("HALO_H3_PIXEL_PACK", "1")))
		snprintf(why, sizeof(why), "the image's make still has the pack's make's settings");
	printf("stand-in copy: %s%s\n", level, image_pass ? " (image)" : "");
	fflush(stdout);
	if (!strcmp(level, "slow"))
	{
		/* (a make that takes long: a line a tenth of a second for as long as this copy lives) */
		snprintf(path, sizeof(path), "%s/alive.txt", folder);
		for (k = 0; k < 600; k++)
		{
			if ((file = fopen(path, "ab")) != NULL)
			{
				fputc('.', file);
				fclose(file);
			}
			nap(100);
		}
	}
	if (!strcmp(level, "crash"))
	{
		fprintf(stderr, "the level's tags could not be read\n");
		fflush(stderr);
#ifdef _WIN32
		/* (no window asking what to do about it: a test machine has no one to answer) */
		SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
		_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
		abort();
	}
	if (!strcmp(level, "broken"))
		snprintf(why, sizeof(why), "the map is cut short");
	for (k = 10; k <= 100 && !why[0]; k += 30)
	{
		printf("vita make progress: %d\n", k);
		fflush(stdout);
	}
	/* (a last line with no end to it) */
	fprintf(stderr, "stand-in copy done");
	if (!why[0] && halo2)
		made_up(folder, level, ".map", 7u + (unsigned)atoi(seed ? seed : "0"), 300000);
	else if (!why[0] && !image_pass)
		made_up(folder, level, ".h3pixels", 11u + (unsigned)atoi(seed ? seed : "0"), 200000);
	else if (!why[0])
	{
		made_up(folder, level, ".h3level", 13u, 150000);
		made_up(folder, level, ".h3bind", 17u, 4000);
	}
	/* (as the game writes it: a text file, with the system's own line ends) */
	if (!(file = fopen(result_path, "w")))
		return 4;
	fprintf(file, "made %d\nwhy %s\nlevel %s\n", why[0] ? 0 : 1, why, level);
	fprintf(file, "source_map %s.map\nsource_size 12345\nsource_check 0badf00d\n", level);
	fprintf(file, "source_files %s\nformat 7\ntag_cache_room 1048576\n", halo2 ? "xbox" : "xbox360");
	fprintf(file, "pack_bitmaps 3\npack_maps 4\npack_pieces 5\ntextures_smaller 1\ntexture a\\b 512 -> 256\n");
	fprintf(file, "audit_pc tag_cache 00000001 header 00000002 ranges 00000003 places 00000004\n");
	fclose(file);
	return why[0] ? 3 : 0;
}

int main(int argc, char **argv)
{
	char const *result = getenv("HALO_H3_VITA_MAKE_RESULT");
	char why[MADE_DELTA_WHY];

	/* (the Vita's side of a send: what was sent to a level's folder put in place) */
	if (argc == 3 && !strcmp(argv[1], "settle"))
	{
		made_delta_host_paths(1);
		if (!made_delta_settle(argv[2], why, sizeof(why)))
		{
			printf("settle: %s\n", why);
			return 1;
		}
		return 0;
	}
	if (result && argc == 1)
		return copy(result);
	if (!h3_vita_maps_wanted())
		return 9;
	return h3_vita_maps_main();
}
"""


def compiler():
    if WINDOWS_HOST:
        return shutil.which("clang")
    return shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")


_built = {}


def tool(work, minder=False):
    """the maker's program; minder: with the way a copy is ended on the systems whose kernel has none (macOS's), on
    Linux too"""
    if minder in _built:
        return _built[minder]
    # (a space in its path: the copy is started by that path)
    folder = work / ("maker tool minder" if minder else "maker tool")
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "harness.c").write_text(HARNESS)
    # (the game's header the maker includes for its types, of which it uses none)
    (folder / "cseries.h").write_text("/* (the test's: the maker uses nothing of the game's but the type the sound pack's\n"
                                      "header declares its functions with) */\ntypedef unsigned char boolean;\n")
    binary = folder / ("makertool.exe" if WINDOWS_HOST else "makertool")
    common = [HALO2 / "h3_vita_maps.c", HALO2 / "vita_maps_send.c", HALO2 / "made_delta.c",
              *[ZLIB / name for name in ZLIB_SOURCES]]
    flags = ["-O1", "-g", "-Wall", "-Wno-unused-function", "-Wno-format-truncation", "-Wno-comment", "-Wno-unknown-warning-option",
             "-DHALO_LINUX=1", "-DZ_PREFIX", "-Dz_errmsg=z_port_errmsg", "-I", str(folder), "-I", str(SRC), "-I", str(HALO2),
             "-I", str(ZLIB)]
    if WINDOWS_HOST:
        command = [compiler(), *flags, "-D_CRT_SECURE_NO_WARNINGS", "-D_CRT_NONSTDC_NO_WARNINGS",
                   "-D_WINSOCK_DEPRECATED_NO_WARNINGS", "-Wno-deprecated-declarations", "-o", str(binary),
                   str(folder / "harness.c"), *map(str, common),
                   *[str(WINDOWS / name) for name in ("win32_process.c", "win32_files.c", "win32_net.c", "win32_p2p.c")],
                   "-lws2_32", "-liphlpapi", "-ladvapi32", "-luser32", "-lbcrypt", "-lshell32"]
    else:
        command = [compiler(), "-std=gnu11", *flags, "-D_GNU_SOURCE", "-D_FILE_OFFSET_BITS=64",
                   *(["-DPOSIX_PROCESS_MINDER"] if minder else []), "-o", str(binary), str(folder / "harness.c"),
                   *map(str, common), *[str(SRC / name) for name in ("posix_process.c", "posix_files.c", "posix_net.c")],
                   "-lpthread", "-ldl"]
        if sys.platform == "darwin":
            command += ["-framework", "CoreFoundation", "-framework", "CoreGraphics", "-framework", "CoreServices",
                        "-framework", "Security"]
    result = subprocess.run(command, capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    for unit in ("h3_vita_maps.c", "vita_maps_send.c", "posix_process.c", "win32_process.c", "harness.c"):
        assert unit not in result.stderr, result.stderr
    _built[minder] = binary
    return binary


def environment(**more):
    env = dict(os.environ, MAKER_TEST_KEPT="kept as it was", HALO_H3_PIXEL_PACK_WRITE="0")
    for name in ("HALO_H3_VITA_MAKE_RESULT", "HALO_PACK_MENUS", "HALO_VITA_MAPS_TIMEOUT", "HALO_VITA_FTP_ROOT"):
        env.pop(name, None)
    env.update(more)
    return env


def make(binary, out, *levels, check=True, **more):
    result = subprocess.run([str(binary), "--make-vita-maps", str(out), *levels], capture_output=True, text=True,
                            env=environment(**more), timeout=120)
    if check:
        assert result.returncode == 0, result.stdout + result.stderr
    return result


# (Linux: the kernel's way and the other systems' way both; elsewhere the one the system has)
WAYS = [False, True] if sys.platform.startswith("linux") else [False]


@pytest.fixture(params=WAYS, ids=lambda minder: "minded" if minder else "own")
def binary(request, tmp_path_factory):
    if not compiler():
        pytest.skip("no C compiler")
    return tool(tmp_path_factory.getbasetemp() / "maker", request.param)


def test_levels_are_made_and_told_line_by_line(binary, tmp_path):
    out = tmp_path / "made here" / "deeper"
    result = make(binary, out, "halo2:lockout", "halo3:Guardian", "narrows")
    lines = result.stdout.splitlines()
    assert lines[0].startswith("making 3 levels for the Vita into ")
    assert lines[-1] == "3 of 3 levels made"
    # (each level: 0%, its progress going up, done)
    for index, name in enumerate(("halo2/lockout", "halo3/guardian", "halo3/chill"), 1):
        mine = [line for line in lines if line.startswith(f"level {index}/3 {name}: ")]
        assert mine[0].endswith(": 0%") and ": done (" in mine[-1], mine
        percents = [int(line.rsplit(" ", 1)[1].rstrip("%")) for line in mine[1:-1]]
        assert len(percents) >= 3 and percents == sorted(percents) and percents[-1] <= 99, mine
    halo2, halo3 = out / "vitamaps/halo2/lockout", out / "vitamaps/halo3/guardian"
    assert sorted(path.name for path in halo2.iterdir()) == ["delta.idx", "lockout.map", "make.log", "make.result",
                                                             "manifest.txt"]
    assert sorted(path.name for path in halo3.iterdir()) == ["delta.idx", "guardian.h3bind", "guardian.h3level",
                                                             "guardian.h3pixels", "make.log", "make.result", "manifest.txt"]
    assert (out / "vitamaps/halo3/chill/chill.h3pixels").stat().st_size == 200000
    assert (halo2 / "lockout.map").stat().st_size == 300000
    for folder, title in ((halo2, b"halo2"), (halo3, b"halo3")):
        manifest = (folder / "manifest.txt").read_bytes()
        # (the Vita reads it, and a send compares it byte by byte: the same bytes whatever system made it)
        assert b"\r" not in manifest
        assert b"\ntitle " + title + b"\n" in manifest and b"\nsource_size 12345\n" in manifest
        assert b"\nsource_check 0badf00d\n" in manifest and b"\nformat 7\n" in manifest
        log = (folder / "make.log").read_bytes()
        # (a Halo 3 level's log goes on with the sound pack's load, which the stand-in copy does not make)
        assert b"\r" not in log and b"vita make progress: 100\n" in log and b"stand-in copy done\n" in log
    manifest = (halo3 / "manifest.txt").read_text()
    assert "files h3pixels h3level h3bind\n" in manifest and "pack_size 200000\n" in manifest
    assert "image_size 150000\n" in manifest and "bind_size 4000\n" in manifest
    assert "reduction texture a\\b 512 -> 256\n" in manifest and "audit_pc tag_cache 00000001" in manifest
    assert "---------- the make that reads the pixel pack" in (halo3 / "make.log").read_text()
    assert "fits_device_tag_cache yes\n" in (halo2 / "manifest.txt").read_text()


def test_a_level_made_twice_is_the_same_bytes(binary, tmp_path):
    for name in ("a", "b"):
        make(binary, tmp_path / name, "halo2:lockout", "guardian")
    for relative in ("vitamaps/halo2/lockout/lockout.map", "vitamaps/halo2/lockout/delta.idx",
                     "vitamaps/halo3/guardian/guardian.h3level", "vitamaps/halo3/guardian/delta.idx"):
        assert (tmp_path / "a" / relative).read_bytes() == (tmp_path / "b" / relative).read_bytes(), relative


def test_a_level_that_cannot_be_made_says_why_and_the_others_are_made(binary, tmp_path):
    result = make(binary, tmp_path / "out", "halo2:broken", "halo2:crash", "halo3:guardian", "halo9:x", check=False)
    assert result.returncode == 1, result.stdout + result.stderr
    out = result.stdout
    assert "level 1/4 halo2/broken: failed: the map is cut short\n" in out
    assert "level 2/4 halo2/crash: failed: the copy stopped before the level was made (" in out
    assert "its last error: the level's tags could not be read" in out
    assert "level 3/4 halo3/guardian: done (" in out
    assert "level 4/4 halo9/x: failed: this game's levels are not made for the Vita\n" in out
    assert out.splitlines()[-1] == "1 of 4 levels made"
    assert not (tmp_path / "out/vitamaps/halo2/broken/manifest.txt").exists()


def test_a_bad_command_line_is_status_2(binary, tmp_path):
    result = subprocess.run([str(binary), "--make-vita-maps", str(tmp_path / "out")], capture_output=True, text=True,
                            env=environment())
    assert result.returncode == 2 and result.stdout.startswith("usage: ")


def alive(folder):
    file = folder / "alive.txt"
    return file.stat().st_size if file.is_file() else 0


def test_a_make_that_takes_too_long_is_stopped(binary, tmp_path):
    started = time.time()
    result = make(binary, tmp_path / "out", "halo2:slow", "halo2:lockout", check=False, HALO_VITA_MAPS_TIMEOUT="2")
    assert result.returncode == 1 and time.time() - started < 30
    assert "level 1/2 halo2/slow: failed: the make took more than 2 s and was stopped\n" in result.stdout
    assert "level 2/2 halo2/lockout: done (" in result.stdout
    # (the copy is gone: it writes nothing more)
    folder = tmp_path / "out/vitamaps/halo2/slow"
    before = alive(folder)
    assert before > 0
    time.sleep(1.0)
    assert alive(folder) == before


def test_a_copy_does_not_outlive_its_maker(binary, tmp_path):
    folder = tmp_path / "out/vitamaps/halo3/slow"
    maker = subprocess.Popen([str(binary), "--make-vita-maps", str(tmp_path / "out"), "halo3:slow"],
                             stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=environment())
    try:
        until = time.time() + 30
        while alive(folder) < 3 and time.time() < until:
            time.sleep(0.05)
        assert alive(folder) >= 3, "the copy never started"
        # (ended as Setup ends it, or as a crash would: with no chance to tidy up)
        maker.kill()
        maker.wait(timeout=10)
        time.sleep(1.5)
        before = alive(folder)
        time.sleep(1.0)
        assert alive(folder) == before, "the copy went on after its maker was gone"
    finally:
        if maker.poll() is None:
            maker.kill()
        maker.stdout.close()


MAC_DRIVES = r"""
/* the Vita page's macOS file (port/macos/src/macos_vita_wizard.c) with the system's own headers: its drives and
Steam folders listed */
#include <stdio.h>
#include "vita_wizard.h"

int main(void)
{
	static char roots[16][VW_PATH], labels[16][VW_NAME], steam[16][VW_PATH];
	int drives = vw_os_drives(roots, labels, 16), folders = vw_os_steam_roots(steam, 16), k;

	printf("own files first %d\n", vw_os_own_files_first());
	for (k = 0; k < drives; k++)
		printf("drive [%s] [%s]\n", roots[k], labels[k]);
	for (k = 0; k < folders; k++)
		printf("steam [%s]\n", steam[k]);
	printf("drives %d steam %d\n", drives, folders);
	return drives < 0 || drives > 16 || folders < 0 || folders > 16;
}
"""


@pytest.mark.skipif(sys.platform != "darwin", reason="the Mac's own file, with the Mac's headers")
def test_the_macs_drives_and_steam_folders_build_and_list(tmp_path):
    """macos_vita_wizard.c, compiled as the Mac's build compiles its own units (with none of the game's switches),
    compiles with the system's headers and no warning, links against Core Foundation and Disk Arbitration, and lists
    the drives of whatever Mac this is (a test machine has none to offer: the boot disk is not removable) and the
    folders Steam may be in"""
    (tmp_path / "drives.c").write_text(MAC_DRIVES)
    binary = tmp_path / "drives"
    result = subprocess.run([compiler(), "-std=gnu11", "-O1", "-g", "-Wall",
                             "-I", str(SRC), "-o", str(binary), str(tmp_path / "drives.c"),
                             str(ROOT / "port" / "macos" / "src" / "macos_vita_wizard.c"), "-framework", "CoreFoundation",
                             "-framework", "DiskArbitration"], capture_output=True, text=True)
    assert result.returncode == 0 and "warning" not in result.stderr, result.stderr
    listed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60,
                            env=dict(os.environ, HOME=str(tmp_path / "home")))
    assert listed.returncode == 0, listed.stdout + listed.stderr
    print(listed.stdout)
    assert "own files first 1\n" in listed.stdout
    # (the Mac's Steam folder and the bottles', under the home folder it was given)
    assert f"steam [{tmp_path / 'home'}/Library/Application Support/Steam]" in listed.stdout


def tree(path):
    return {file.relative_to(path).as_posix(): file.read_bytes() for file in sorted(path.rglob("*")) if file.is_file()}


def test_made_levels_are_sent_and_only_what_changed_again(binary, tmp_path):
    made, card = tmp_path / "made", tmp_path / "card"
    make(binary, made, "halo2:lockout", "halo3:guardian")
    levels = ("vitamaps/halo2/lockout", "vitamaps/halo3/guardian")
    for level in levels:
        (card / "data/warthog-vita-dev" / level).mkdir(parents=True)
    server = Server(card)
    try:
        def send():
            result = subprocess.run([str(binary), "--send-vita-maps", str(made), f"127.0.0.1:{server.port}"],
                                    capture_output=True, text=True, env=environment(), timeout=120)
            assert result.returncode == 0, result.stdout + result.stderr
            return result.stdout

        out = send()
        assert out.splitlines()[-1].startswith("2 of 2 levels sent")
        for level in levels:
            subprocess.run([str(binary), "settle", str(card / "data/warthog-vita-dev" / level) + "/"], check=True)
            here = {name: data for name, data in tree(made / level).items() if not name.startswith("make.")}
            assert tree(card / "data/warthog-vita-dev" / level) == here
        first = server.stored
        # (one level made again from other bytes: its file alone goes, the other level's nothing)
        make(binary, made, "halo2:lockout", MAKER_TEST_SEED="5")
        send()
        assert 0 < server.stored - first < first
        subprocess.run([str(binary), "settle", str(card / "data/warthog-vita-dev" / levels[0]) + "/"], check=True)
        here = {name: data for name, data in tree(made / levels[0]).items() if not name.startswith("make.")}
        assert tree(card / "data/warthog-vita-dev" / levels[0]) == here
        # (nothing of the send's own left beside the made files)
        assert not [name for name in tree(made) if name.endswith(".sending")]
    finally:
        server.close()


def test_a_send_goes_only_to_the_local_network(binary, tmp_path):
    """--send-vita-maps sends only to this computer or its local network (127/8, 10/8, 172.16/12, 192.168/16,
    169.254/16: Milenko's chupathingyce #4616): a public address is refused before anything is sent, and says why"""
    made = tmp_path / "made"
    make(binary, made, "halo2:lockout")
    for address in ("8.8.8.8:1337", "172.32.0.1:1337", "193.168.0.2:1337"):
        result = subprocess.run([str(binary), "--send-vita-maps", str(made), address],
                                capture_output=True, text=True, env=environment(), timeout=60)
        assert result.returncode != 0, result.stdout + result.stderr
        assert "is not on this computer's local network" in result.stdout + result.stderr, result.stdout + result.stderr


if __name__ == "__main__":
    sys.exit(subprocess.call([sys.executable, "-m", "pytest", "-q", __file__]))
