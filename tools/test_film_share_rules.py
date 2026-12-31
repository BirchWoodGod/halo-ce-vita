"""A film shared to Files (port/linux/game/film_share_rules.h): the request
is what the services' /v2/fileshare/files takes, every part the services
would refuse is refused here first, and the answer's file, ticket and url
are read from the services' own answer (the File Share core's, mocked)."""
import json
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
HASH = "ab" * 32


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("film_share_rules") / "film_share_rules_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-I", str(GAME),
		str(ROOT / "tools/tests/film_share_rules_test.c"), "-o", str(built)], check=True)
	return built


def run(program, *args):
	return subprocess.run([str(program), *map(str, args)], capture_output=True, text=True, check=True).stdout.strip()


def test_request_is_the_services_form(program):
	body = json.loads(run(program, "request", "halo1", "  Gulch   snipes ", "BloodGulch", 1500000, HASH))
	assert body == {"title": "halo1", "kind": "film", "name": "Gulch snipes", "size": 1500000, "sha256": HASH,
		"map": "bloodgulch"}


@pytest.mark.parametrize("title, name, map_name, size, digest", [
	("halo1", "   ", "bloodgulch", 10, HASH),
	("halo1", "x" * 33, "bloodgulch", 10, HASH),
	("halo1", 'say "hi"', "bloodgulch", 10, HASH),
	("halo1", "ok", "blood/gulch", 10, HASH),
	("halo1", "ok", "m" * 49, 10, HASH),
	("halo1", "ok", "bloodgulch", 0, HASH),
	("halo1", "ok", "bloodgulch", 8 * 1024 * 1024 + 1, HASH),
	("halo1", "ok", "bloodgulch", 10, "AB" * 32),
	("halo1", "ok", "bloodgulch", 10, "ab" * 31),
	("halo3", "ok", "bloodgulch", 10, HASH),
])
def test_refused_before_it_is_sent(program, title, name, map_name, size, digest):
	assert run(program, "request", title, name, map_name, size, digest) == "refused"


def test_halo2_films_too(program):
	assert json.loads(run(program, "request", "halo2", "Lockout", "lockout", 10, HASH))["title"] == "halo2"


ANSWER = {"file_id": "f0123456789abcdef", "slot": 3, "title": "halo1", "kind": "film", "kind_name": "Film",
	"name": "Gulch", "size": 10, "sha256": HASH, "created_at": 1, "downloads": 0, "state": "waiting",
	"map": "bloodgulch", "upload": {"url": "/v2/fileshare/files/f0123456789abcdef/data", "method": "PUT",
	"header": "Delta-Upload", "ticket": "f0123456789abcdef.1767000000.abcd", "expires_at": 1767000000, "size": 10}}


def test_answer_gives_the_file_and_its_ticket(program):
	assert run(program, "answer", json.dumps(ANSWER)).split() == ["f0123456789abcdef",
		"f0123456789abcdef.1767000000.abcd", "/v2/fileshare/files/f0123456789abcdef/data"]


@pytest.mark.parametrize("change", [
	lambda a: a.pop("upload"),
	lambda a: a.pop("file_id"),
	lambda a: a.update(file_id="g0123456789abcdef"),
	lambda a: a["upload"].update(url="https://elsewhere.example/x"),
	lambda a: a["upload"].pop("ticket"),
])
def test_answer_without_its_parts_is_refused(program, change):
	answer = json.loads(json.dumps(ANSWER))
	change(answer)
	assert run(program, "answer", json.dumps(answer)) == "refused"


def test_an_error_answer_is_refused(program):
	refused = {"error": {"code": "over_quota", "message": "Every slot is in use. Delete a file first."}}
	assert run(program, "answer", json.dumps(refused)) == "refused"
