"""The shelf's GET ART (port/common/ui/host/launcher.c, launcher.game_list =
"shelf"): a title's banner and hero from SteamGridDB, with the player's own
API key. The fetch's code, taken from the source, compiled with a plain HTTP
stand-in for the game's client and the game's own picture check (stb_image),
and run against a stand-in for SteamGridDB's API on this computer, which
serves answers of the API's shape and pictures made here.

    python3 -m pytest tools/test_launcher_steamgriddb.py
"""
import http.server
import json
import shutil
import struct
import subprocess
import threading
import zlib
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "common" / "ui" / "host" / "launcher.c").read_text(encoding="utf-8")
STB = ROOT / "port" / "third_party" / "stb"
KEY = "0123456789abcdef0123456789abcdef"


def fetch_code():
	start = SOURCE.index("#ifdef HALO_GAME_BROWSER\n\n#define SHELF_FETCH_API")
	start = SOURCE.index("\n", start) + 1
	end = SOURCE.index("\n#endif\n\n/* ---------- the rows of each screen", start)
	return SOURCE[start:end]


PROGRAM = r"""
#define _GNU_SOURCE
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* (ui_font.h's, as posix_ui_font.c has them) */
static unsigned char *posix_ui_image_decode_up_to(const unsigned char *data, int size, int largest, int *width,
	int *height)
{
	int channels = 0;

	if (!stbi_info_from_memory(data, size, width, height, &channels) || *width > largest || *height > largest)
		return NULL;
	return stbi_load_from_memory(data, size, width, height, &channels, 4);
}
static void posix_ui_image_free(unsigned char *pixels) { stbi_image_free(pixels); }
static int posix_replace_file(const char *from, const char *to) { return rename(from, to); }
static const char *build_identity_user_agent(void) { return "Chupathingy-test"; }

/* (browser_http.h's, stood in for: plain HTTP to this computer) */
static int test_connect(const char *url, const char *headers)
{
	char request[4096];
	struct sockaddr_in address;
	int port = 0, descriptor;
	const char *path;

	if (strncmp(url, "http://127.0.0.1:", 17))
		return -1;
	port = atoi(url + 17);
	path = strchr(url + 17, '/');
	descriptor = socket(AF_INET, SOCK_STREAM, 0);
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons((unsigned short)port);
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (descriptor < 0 || connect(descriptor, (struct sockaddr *)&address, sizeof(address)))
		return -1;
	snprintf(request, sizeof(request), "GET %%s HTTP/1.0\r\nHost: 127.0.0.1\r\nUser-Agent: %%s\r\n%%s\r\n",
		path ? path : "/", build_identity_user_agent(), headers ? headers : "");
	if (write(descriptor, request, strlen(request)) != (ssize_t)strlen(request))
		return -1;
	return descriptor;
}
/* the head read, byte by byte: its status and Content-Length (-1 none) */
static int test_head(int descriptor, int *length)
{
	char head[8192];
	size_t used = 0;
	int status = 0;
	const char *found;

	while (used + 1 < sizeof(head) && read(descriptor, head + used, 1) == 1)
	{
		used++;
		if (used >= 4 && !memcmp(head + used - 4, "\r\n\r\n", 4))
			break;
	}
	head[used] = 0;
	sscanf(head, "HTTP/%%*d.%%*d %%d", &status);
	found = strcasestr(head, "\r\nContent-Length:");
	*length = found ? atoi(found + 17) : -1;
	return status;
}
static int posix_browser_send(const char *url, const char *body, size_t body_length, const char *content_type,
	const char *headers, char *response, int response_size, char *error, int error_size)
{
	int descriptor = test_connect(url, headers), length, status, used = 0, count;

	(void)body; (void)body_length; (void)content_type;
	if (descriptor < 0)
	{
		snprintf(error, error_size, "no answer");
		return 0;
	}
	status = test_head(descriptor, &length);
	while (used + 1 < response_size && (count = (int)read(descriptor, response + used, response_size - 1 - used)) > 0)
		used += count;
	response[used] = 0;
	close(descriptor);
	return status;
}
static int test_download = -1;
static int posix_browser_download_open(const char *url, const char *user_agent, int *status, int *length,
	char *error, int error_size)
{
	(void)user_agent;
	test_download = test_connect(url, NULL);
	if (test_download < 0)
	{
		*status = 0;
		snprintf(error, error_size, "no answer");
		return 0;
	}
	*status = test_head(test_download, length);
	if (*status != 200)
	{
		close(test_download);
		snprintf(error, error_size, "HTTP %%d", *status);
		return 0;
	}
	return 1;
}
static int posix_browser_download_read(int download, void *buffer, int size)
{
	(void)download;
	return (int)read(test_download, buffer, (size_t)size);
}
static void posix_browser_download_deadline(int download, int milliseconds) { (void)download; (void)milliseconds; }
static void posix_browser_download_close(int download)
{
	(void)download;
	close(test_download);
}

%s

int main(int argc, char **argv)
{
	/* fetch <api> <key> <folder> <mode id> | key <text> | game <mode id> | url <json file> */
	if (argc >= 6 && !strcmp(argv[1], "fetch"))
	{
		struct shelf_fetch fetch;

		memset(&fetch, 0, sizeof(fetch));
		snprintf(fetch.api, sizeof(fetch.api), "%%s", argv[2]);
		snprintf(fetch.key, sizeof(fetch.key), "%%s", argv[3]);
		snprintf(fetch.folder, sizeof(fetch.folder), "%%s", argv[4]);
		snprintf(fetch.id, sizeof(fetch.id), "%%s", argv[5]);
		fetch.game = shelf_fetch_game(fetch.id);
		shelf_fetch_run(&fetch);
		printf("%%d %%d %%d|%%s\n", fetch.result, fetch.saved[0], fetch.saved[1], fetch.why);
	}
	else if (argc >= 3 && !strcmp(argv[1], "key"))
	{
		char key[72];

		if (shelf_fetch_key_take(argv[2], key, sizeof(key)))
			printf("%%s\n", key);
		else
			printf("-\n");
	}
	else if (argc >= 3 && !strcmp(argv[1], "game"))
		printf("%%lu\n", shelf_fetch_game(argv[2]));
	else
		return 2;
	return 0;
}
"""

SAVED, KEPT, NONE, KEY_REFUSED, FAILED, NO_KEY = range(6)


def png(width, height, seed):
	"""A picture made here: a seeded pattern of colors."""
	raw = b""
	for y in range(height):
		raw += b"\x00" + b"".join(bytes(((x * 7 + seed) % 256, (y * 3 + seed * 40) % 256, ((x + y) * 5) % 256))
			for x in range(width))

	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

	return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
		chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


class StandIn:
	"""SteamGridDB's API as far as GET ART asks it, and a picture host."""

	def __init__(self):
		self.requests = []
		self.grids = {}
		self.heroes = {}
		self.files = {}
		self.unsized_grids = {}
		stand_in = self

		class Handler(http.server.BaseHTTPRequestHandler):
			def log_message(self, *arguments):
				pass

			def do_GET(self):
				parts = urlsplit(self.path)
				stand_in.requests.append({"path": parts.path, "query": parse_qs(parts.query),
					"authorization": self.headers.get("Authorization"), "headers": dict(self.headers)})
				if parts.path.startswith("/files/"):
					body = stand_in.files.get(parts.path[7:])
					if body is None:
						return self.answer(404, b"")
					if isinstance(body, tuple):
						# (a body that never says how long it is)
						self.send_response(200)
						self.send_header("Content-Type", "application/octet-stream")
						self.end_headers()
						self.wfile.write(body[0])
						return
					return self.answer(200, body, "image/png")
				if self.headers.get("Authorization") != "Bearer " + KEY:
					return self.answer(401, json.dumps({"success": False, "errors": ["Invalid key format"]}).encode())
				pieces = parts.path.split("/")
				# /api/v2/<grids|heroes>/game/<id>
				if len(pieces) != 6 or pieces[1:3] != ["api", "v2"] or pieces[4] != "game":
					return self.answer(404, b"{}")
				query = parse_qs(parts.query)
				table = stand_in.grids if pieces[3] == "grids" else stand_in.heroes
				if pieces[3] == "grids" and "dimensions" not in query:
					table = stand_in.unsized_grids
				names = table.get(int(pieces[5]), [])
				port = self.server.server_address[1]
				data = [{"id": index + 1, "score": 0, "style": "alternate", "width": 920, "height": 430,
					"nsfw": False, "humor": False, "mime": "image/png", "language": "en",
					"author": {"name": "someone", "avatar": "http:\\/\\/127.0.0.1:%d\\/files\\/avatar.png" % port},
					"url": "http:\\/\\/127.0.0.1:%d\\/files\\/%s" % (port, name),
					"thumb": "http:\\/\\/127.0.0.1:%d\\/files\\/thumb.png" % port} for index, name in enumerate(names)]
				text = '{"success":true,"page":0,"total":%d,"limit":50,"data":[%s]}' % (len(data),
					",".join(json.dumps(item).replace("\\\\/", "\\/") for item in data))
				self.answer(200, text.encode(), "application/json")

			def answer(self, status, body, kind="application/json"):
				self.send_response(status)
				self.send_header("Content-Type", kind)
				self.send_header("Content-Length", str(len(body)))
				self.end_headers()
				self.wfile.write(body)

		self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
		self.api = "http://127.0.0.1:%d/api/v2" % self.server.server_address[1]
		self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
		self.thread.start()

	def close(self):
		self.server.shutdown()
		self.server.server_close()


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
	if not cc:
		pytest.skip("no C compiler")
	directory = tmp_path_factory.mktemp("steamgriddb")
	source = directory / "fetch.c"
	source.write_text(PROGRAM % fetch_code())
	binary = directory / "fetch"
	subprocess.run([cc, "-std=gnu11", "-Wall", "-Werror", "-Wno-unused-function", "-I", str(STB), str(source),
		"-o", str(binary), "-lm"], check=True)
	return binary


@pytest.fixture
def stand_in():
	server = StandIn()
	yield server
	server.close()


def fetch(program, stand_in, folder, mode, key=KEY):
	folder.mkdir(parents=True, exist_ok=True)
	line = subprocess.run([str(program), "fetch", stand_in.api, key, str(folder), mode], capture_output=True,
		text=True, check=True, timeout=60).stdout.strip()
	numbers, why = line.split("|", 1)
	result, banner, hero = map(int, numbers.split())
	return result, banner, hero, why


def api_requests(stand_in):
	return [request for request in stand_in.requests if request["path"].startswith("/api/")]


def test_games_by_mode(program):
	def game(mode):
		return int(subprocess.run([str(program), "game", mode], capture_output=True, text=True,
			check=True).stdout)

	assert game("vanilla") == 38383
	assert game("cex") == 38383, "CE+ Xbox is Halo's"
	assert game("halo2") == 35275
	assert game("halo3") == 37017
	assert game("stubbs") == 24676
	assert game("spv3") == 5252528
	assert game("s") == 0, "a mode with no game of SteamGridDB's gets no GET ART"
	assert game("covenant") == 0, "nor a map pack"


def test_key_taken_from_a_paste(program):
	def take(text):
		return subprocess.run([str(program), "key", text], capture_output=True, text=True, check=True).stdout.strip()

	assert take(KEY) == KEY
	assert take("  " + KEY + "\n") == KEY
	assert take("") == "-"
	assert take("not a key at all") == "-"
	assert take(KEY + "; rm") == "-"
	assert take("short") == "-"


def test_no_key_asks_nothing(program, stand_in, tmp_path):
	result, banner, hero, _ = fetch(program, stand_in, tmp_path / "banners", "halo2", key="")
	assert (result, banner, hero) == (NO_KEY, 0, 0)
	assert stand_in.requests == []


def test_saved_and_only_the_game_and_key_sent(program, stand_in, tmp_path):
	stand_in.grids[35275] = ["grid.png", "other.png"]
	stand_in.heroes[35275] = ["hero.png"]
	stand_in.files["grid.png"] = png(92, 43, 1)
	stand_in.files["other.png"] = png(92, 43, 2)
	stand_in.files["hero.png"] = png(192, 62, 3)
	folder = tmp_path / "banners"
	assert fetch(program, stand_in, folder, "halo2")[:3] == (SAVED, 1, 1)
	assert (folder / "halo2.png").read_bytes() == stand_in.files["grid.png"], "the top result"
	assert (folder / "halo2_hero.png").read_bytes() == stand_in.files["hero.png"]
	assert not list(folder.glob("*.part"))
	asked = api_requests(stand_in)
	assert [request["path"] for request in asked] == ["/api/v2/grids/game/35275", "/api/v2/heroes/game/35275"]
	for request in asked:
		assert request["authorization"] == "Bearer " + KEY
		for name in ("nsfw", "humor", "epilepsy"):
			assert request["query"][name] == ["false"]
		assert set(request["headers"]) <= {"Host", "User-Agent", "Authorization", "Accept"}
	assert asked[0]["query"]["dimensions"] == ["460x215,920x430"]
	assert "dimensions" not in asked[1]["query"]
	# the key goes to the API alone, never to where the pictures are
	assert all(request["authorization"] is None for request in stand_in.requests if request not in asked)


def test_bad_key(program, stand_in, tmp_path):
	stand_in.grids[38383] = ["grid.png"]
	stand_in.files["grid.png"] = png(92, 43, 1)
	folder = tmp_path / "banners"
	assert fetch(program, stand_in, folder, "vanilla", key="ffffffffffffffffffffffffffffffff")[:3] == \
		(KEY_REFUSED, 0, 0)
	assert len(api_requests(stand_in)) == 1, "nothing more asked once the key is refused"
	assert not any(folder.iterdir())


def test_no_results_then_any_size(program, stand_in, tmp_path):
	folder = tmp_path / "banners"
	assert fetch(program, stand_in, folder, "spv3")[:3] == (NONE, 0, 0)
	assert [request["path"] for request in api_requests(stand_in)] == ["/api/v2/grids/game/5252528"] * 2 + \
		["/api/v2/heroes/game/5252528"]
	assert "dimensions" not in api_requests(stand_in)[1]["query"], "asked again without the size"
	assert not any(folder.iterdir())
	# a banner of another size is taken when none is of Steam's
	stand_in.unsized_grids[5252528] = ["tall.png"]
	stand_in.files["tall.png"] = png(60, 90, 4)
	assert fetch(program, stand_in, folder, "spv3")[:3] == (SAVED, 1, 0)
	assert (folder / "spv3.png").read_bytes() == stand_in.files["tall.png"]


def test_oversize_refused(program, stand_in, tmp_path):
	stand_in.grids[24676] = ["big.png"]
	stand_in.heroes[24676] = ["endless.png"]
	stand_in.files["big.png"] = png(8, 8, 1) + b"\0" * (8 * 1024 * 1024)
	# (no length said: it is cut off past the most)
	stand_in.files["endless.png"] = (png(8, 8, 2) + b"\0" * (8 * 1024 * 1024 + 10),)
	folder = tmp_path / "banners"
	result, banner, hero, why = fetch(program, stand_in, folder, "stubbs")
	assert (result, banner, hero) == (FAILED, 0, 0)
	assert "too large" in why
	assert not any(folder.iterdir())


def test_not_a_picture_refused(program, stand_in, tmp_path):
	stand_in.grids[37017] = ["page.png"]
	stand_in.heroes[37017] = ["broken.png"]
	stand_in.files["page.png"] = b"<html>not a picture</html>"
	stand_in.files["broken.png"] = b"\x89PNG\r\n\x1a\n" + b"not really" * 20
	folder = tmp_path / "banners"
	result, banner, hero, why = fetch(program, stand_in, folder, "halo3")
	assert (result, banner, hero) == (FAILED, 0, 0)
	assert "not a PNG or JPEG" in why
	assert not any(folder.iterdir())


def test_the_players_own_kept(program, stand_in, tmp_path):
	stand_in.grids[38383] = ["grid.png"]
	stand_in.heroes[38383] = ["hero.png"]
	stand_in.files["grid.png"] = png(92, 43, 1)
	stand_in.files["hero.png"] = png(192, 62, 3)
	folder = tmp_path / "banners"
	folder.mkdir()
	(folder / "cex.jpg").write_bytes(b"mine")
	# their banner kept; only the hero they have none of is asked for
	assert fetch(program, stand_in, folder, "cex")[:3] == (SAVED, 0, 1)
	assert (folder / "cex.jpg").read_bytes() == b"mine"
	assert not (folder / "cex.png").exists()
	assert [request["path"] for request in api_requests(stand_in)] == ["/api/v2/heroes/game/38383"]
	# both of theirs: nothing asked for at all
	stand_in.requests.clear()
	(folder / "cex_hero.png").write_bytes(b"also mine")
	assert fetch(program, stand_in, folder, "cex")[:3] == (KEPT, 0, 0)
	assert (folder / "cex_hero.png").read_bytes() == b"also mine"
	assert stand_in.requests == []
