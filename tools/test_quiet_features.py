"""Features another system counts on, that stop without a word when the
game stops doing its part: the site hears nothing, and nothing on this
machine fails. A joined game's report went quiet for two months this way
(a Legacy host's game, 10-21 to 12-30: the join forgot the invite the report
was keyed by). Each test here fails when one of these chains breaks:

- the game list's thread still runs every sender (the reports, the claims,
  presence, the Guide's friends and party, matchmaking, the list, its names
  and its revoked keys), each only behind the gates it has today
  (port/linux/src/browser.c browser_thread);
- each sender is still fed: the game's end, the statistics recorder, the
  events, Halo 2's and Halo 3's results, presence and the hosted game's
  fields are still called, by functions the main loop still reaches;
- the desktop builds still compile those parts in (HALO_GAME_BROWSER, as
  tools/compile_flags/ records each unit's flags);
- the settings that turn each feature off are still on by default;
- a release's and a nightly's channel are still words that arm their crash
  reports (tools/version.py, crash_report.c);
- the updater still sees the next release as newer, and this VERSION is
  one it can read (update_manifest.c, built and run here);
- a server badge the site and command make is still one the game reads,
  and a dedicated server's signed announcement is still the bytes the site
  checks (server_badge.c, built and run here).

Needs a C compiler for the last two; no game assets, no network.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
BROWSER = ROOT / "port" / "linux" / "src" / "browser.c"
FLAGS = ROOT / "tools" / "compile_flags"


def read(relative):
    return (ROOT / relative).read_text(errors="replace")


def body_of(text, name):
    """a function's definition, from its first line to its closing brace"""
    found = re.search(r"^[A-Za-z_][^;\n]*?\b" + name + r"\s*\([^;{]*?\)\s*\{.*?^\}", text, re.M | re.S)
    assert found, name
    return found.group(0)


def without_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: " " * len(m.group(0)), text, flags=re.S)
    return re.sub(r"//[^\n]*", lambda m: " " * len(m.group(0)), text)


def gates(body, call):
    """the conditions of every if around the first call of call in body,
    outermost first, each with its spaces closed up (the preprocessor's
    lines are not gates here)"""
    text = "\n".join("" if line.lstrip().startswith("#") else line for line in without_comments(body).split("\n"))
    found = re.search(r"\b" + call + r"\s*\(", text)
    assert found, call
    stack, start = [], 0
    for index in range(found.start()):
        character = text[index]
        if character == "{":
            stack.append(text[start:index])
            start = index + 1
        elif character == "}":
            stack.pop()
            start = index + 1
        elif character == ";":
            start = index + 1
    # (the call's own statement may carry an if without braces)
    stack.append(text[start:found.start()])
    out = []
    for header in stack:
        for condition in conditions_in(header):
            out.append(condition)
    return out


def conditions_in(header):
    """each if's condition in a block's header (balanced parentheses)"""
    out = []
    for match in re.finditer(r"\bif\s*\(", header):
        depth, index = 1, match.end()
        while depth and index < len(header):
            depth += {"(": 1, ")": -1}.get(header[index], 0)
            index += 1
        # (an if whose condition is the call itself is no gate of it)
        if not depth:
            out.append(re.sub(r"\s+", "", header[match.end():index - 1]))
    return out


def test_the_list_thread_runs_every_sender_behind_its_own_gates():
    """Each sender of a feature another player or the site waits on is
    still called from the game list's thread, behind only the gates it has
    today: internet play on (site_allowed), and the chosen provider serving
    its service (network_service.h). A new gate, or a sender dropped from
    the loop, stops the feature for everyone without an error: change this
    table on purpose, with the feature's own test beside it."""
    thread = body_of(BROWSER.read_text(), "browser_thread")
    outer = ['config_string("network.browser_url")[0]']
    expected = {
        # Delta Stats: the host's report, a joined game's, the confirmed lines
        "send_report": ["stats"],
        "send_client_report": ["stats"],
        "send_claims": ["stats"],
        # Delta List: a hosted game's listing, the list, its anchors
        "update_hosting": ["list"],
        "update_list": ["list"],
        "update_anchors": ["list"],
        # the Guide: presence, friends and invites, the party, matchmaking
        "update_presence": ["allowed", "NETWORK_SERVICE_SERVED(NETWORK_SERVICE_PRESENCE)"],
        "update_social": ["allowed", "NETWORK_SERVICE_SERVED(NETWORK_SERVICE_SOCIAL)"],
        "update_party": ["allowed", "NETWORK_SERVICE_SERVED(NETWORK_SERVICE_SOCIAL)"],
        "update_match": ["allowed", "NETWORK_SERVICE_SERVED(NETWORK_SERVICE_MATCHMAKING)"],
        # profiles: the nameplates and cards, the blocked names, revoked keys
        "update_cards": ["allowed", "identity"],
        "update_names": ["allowed"],
        "update_revoked": ["allowed&&identity"],
        # what the player asks for there and then (internet play off too)
        "open_profile": ["identity"],
        "update_connect": ["identity"],
        "update_clip_upload": [],
        # Delta's game files (the message of the day, tips)
        "delta_adapter_game_files_poll": [],
    }
    for call, wanted in expected.items():
        assert gates(thread, call) == outer + wanted, (call, gates(thread, call))
    # (what the gates are)
    flat = re.sub(r"\s+", "", without_comments(thread))
    assert "intallowed=site_allowed();" in flat
    assert "intidentity=NETWORK_SERVICE_SERVED(NETWORK_SERVICE_IDENTITY);" in flat
    assert "intstats=allowed&&NETWORK_SERVICE_SERVED(NETWORK_SERVICE_STATS);" in flat
    assert "intlist=allowed&&NETWORK_SERVICE_SERVED(NETWORK_SERVICE_LIST);" in flat
    allowed = re.sub(r"\s+", "", without_comments(body_of(BROWSER.read_text(), "site_allowed")))
    assert 'returnconfig_boolean("network.online")||http_url_on_this_computer(config_string("network.browser_url"));' \
        in allowed


def test_the_list_thread_starts_when_a_report_is_queued():
    """A report, a joined game's report and a claim are queued for the
    thread and each starts it (pthread_once): a game that ends before
    anything else asked the list still sends its report"""
    source = BROWSER.read_text()
    for function in ("browser_report_game", "browser_client_report", "browser_claim_game"):
        body = body_of(source, function)
        start = body.index("pthread_once(&browser_once, start_thread);")
        assert body.index("pthread_mutex_lock(&browser_lock);", start) > start, function
    start = body_of(source, "start_thread")
    assert "pthread_create(&thread, NULL, browser_thread, NULL)" in start


# each feed: (file, function, what it calls, gates around the call), from
# the call into the list's queue up to the main loop. Each function's
# caller is the next row's function.
FEEDS = {
    "a hosted game's report (POST /v1/report)": [
        ("source/game/game_engine.c", "game_engine_report_game", "browser_report_game", []),
        ("source/game/game_engine.c", "game_engine_end_game", "game_engine_report_game",
         ["game_engine_globals.postgame_state==game_engine_mode_active", "global_network_game_server_get()"]),
    ],
    "a joined game's report (POST /v1/client_report)": [
        ("port/linux/game/game_stats.c", "stats_client_report", "stats_send_client_report", []),
        ("port/linux/game/game_stats.c", "game_stats_update", "stats_client_report", [
            "!game_stats.client_reported&&game_connection()==_game_connection_network_client&&"
            "system_milliseconds()-game_stats.over_time>=CLIENT_REPORT_DELAY_MILLISECONDS"]),
        ("source/main/main.c", "main_loop", "game_stats_update", ["!shell_application_is_paused()"]),
    ],
    "the confirmed lines (POST /v1/claim)": [
        ("port/linux/game/game_list_claims.c", "game_list_claims_update", "browser_claim_game", None),
        ("source/main/main.c", "main_loop", "game_list_claims_update", ["!shell_application_is_paused()"]),
    ],
    "Delta Stats' events (POST /v1/events)": [
        ("port/linux/game/game_events.c", "send_game", "event_upload_submit", None),
        ("port/linux/game/game_events.c", "game_events_update", "send_game", None),
        ("port/linux/game/game_stats.c", "game_stats_update", "game_events_update", []),
    ],
    "Halo 2's and Halo 3's results (POST /v1/title_results)": [
        ("port/linux/game/halo2/title_results_game.c", "finish", "event_upload_submit_title_results", []),
        ("port/linux/game/halo2/title_results_game.c", "title_results_update", "finish",
         ["!game_engine_can_score()"]),
        ("port/linux/game/game_events.c", "game_events_update", "title_results_update", None),
    ],
    "Halo 1's presence (POST /v1/presence)": [
        ("port/linux/game/discord_game.c", "discord_game_update", "browser_presence_activity", None),
        ("source/main/main.c", "main_loop", "discord_game_update", ["!shell_application_is_paused()"]),
    ],
    "Halo 2's presence": [
        ("port/linux/game/halo2/h2_menu.c", "h2_menu_presence_update", "browser_presence_activity", None),
    ],
    "Halo 3's presence": [
        ("port/linux/game/halo2/h3_online.c", "h3_online_update", "browser_presence_activity", None),
        ("port/linux/game/halo2/h3_menu.c", None, "h3_online_update", None),
    ],
    "a hosted game's listing (POST /v1/announce)": [
        ("source/networking/network_server_manager.c", "network_game_server_idle", "browser_host_update", None),
        ("source/networking/network_game_globals.c", "network_game_server_start_frame", "network_game_server_idle",
         None),
    ],
}


@pytest.mark.parametrize("feature", sorted(FEEDS))
def test_each_sender_is_still_fed(feature):
    """Each feature's data still reaches the list's queue: the function that
    queues it is still called, by a function the game still calls, up to
    the main loop, behind the gates it has today (None: the gates are that
    function's own business, a test of its own has them). A producer left
    with no caller compiles and runs, and sends nothing."""
    for path, function, call, wanted in FEEDS[feature]:
        text = read(path)
        body = body_of(text, function) if function else without_comments(text)
        assert re.search(r"\b" + call + r"\s*\(", without_comments(body)), (feature, path, function, call)
        if wanted is not None:
            assert gates(body, call) == wanted, (feature, function, call, gates(body, call))


def test_halo2_presence_is_called_each_frame_of_the_menus():
    """Halo 2's presence (the Guide's friends see it) is told from the
    menus' frame"""
    menu = read("port/linux/game/halo2/h2_menu.c")
    callers = [match.start() for match in re.finditer(r"\bh2_menu_presence_update\s*\(\s*\)\s*;", menu)]
    assert callers, "nothing tells Halo 2's presence"


def test_the_desktop_builds_compile_the_list_in():
    """The game list (browser.c) and what feeds it are compiled with
    HALO_GAME_BROWSER in every desktop build and the Android one; without
    it the reports, presence and the list are compiled out and nothing
    says so (tools/compile_flags/ is each unit's flags, held by CI)"""
    units = ("port/linux/src/browser.c", "source/main/main.c", "source/game/game_engine.c",
             "port/linux/game/game_stats.c", "port/linux/game/game_list_claims.c", "port/linux/game/discord_game.c")
    for rule in ("linux64_cc", "macos_cc", "windows64_cc", "android64_cc"):
        path = FLAGS / f"{rule}.txt"
        if not path.exists():
            pytest.fail(f"{path.name} is gone")
        flags, seen = "", set()
        for line in path.read_text().splitlines():
            if line.startswith("flags: "):
                flags = line
            elif " -> " in line:
                source = line.strip().split(" -> ")[0].replace("\\", "/")
                for unit in units:
                    if source == unit or source.endswith("/" + unit):
                        assert " -DHALO_GAME_BROWSER " in flags + " ", (rule, unit)
                        seen.add(unit)
        assert seen == set(units), (rule, set(units) - seen)
    features = read("port/linux/include/halo_port_features.h")
    assert re.search(r"#if defined\(HALO_GAME_BROWSER\) \|\| defined\(HALO_CONSOLE_GAME_REPORTS\)\n"
                     r"#define HALO_PORT_GAME_REPORTS", features)


@pytest.mark.parametrize("setting, default", [
    ("network.online", "true"),
    ("network.service", '"delta"'),
    ("network.browser_url", '"https://stats.chupathingy.org"'),
    ("network.share_presence", "true"),
    ("network.report_hosted_games", "true"),
    ("network.report_joined_games", "true"),
    ("network.report_events", "true"),
    ("network.map_downloads", '"ask"'),
    ("network.map_downloads_from_host", '"ask"'),
    ("update.auto", "true"),
    ("crash_reports.upload", '"ask"'),
])
def test_quiet_features_are_on_by_default(setting, default):
    """The settings that stop a feature quietly keep their defaults: a
    default turned off stops it for every new player (ask first:
    docs/settings)"""
    config = read("port/linux/src/port_config.c")
    row = re.search(r'\{ "' + re.escape(setting) + r'", _config_\w+, ("(?:[^"\\]|\\.)*"),', config)
    assert row, setting
    # (the default as the table writes it into config.toml: a C string of TOML)
    assert row.group(1)[1:-1].replace('\\"', '"') == default, (setting, row.group(1))


UPDATE_PROGRAM = r"""
#include <stdio.h>
#include "update_manifest.h"

int main(int argc, char **argv)
{
	int comparable = 0, order;

	if (argc == 4 && argv[1][0] == 'c')
	{
		order = update_version_compare(argv[2], argv[3], &comparable);
		printf("%d %d\n", order, comparable);
	}
	else if (argc == 5 && argv[1][0] == 'r')
		printf("%d\n", update_release_newer(argv[2], argv[3][0] ? argv[3] : NULL, argv[4]));
	else if (argc == 3 && argv[1][0] == 'k')
		printf("%d\n", update_version_release(argv[2]));
	else
		return 2;
	return 0;
}
"""


@pytest.fixture(scope="module")
def updater(tmp_path_factory):
    found = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not found:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("updater")
    (folder / "main.c").write_text(UPDATE_PROGRAM)
    binary = folder / "run"
    subprocess.run([found, "-std=gnu11", "-w", f"-I{ROOT / 'port/linux/src'}", "-o", str(binary),
                    str(folder / "main.c"), str(ROOT / "port/linux/src/update_manifest.c"),
                    str(ROOT / "port/common/content/game/content_sha256.c")], check=True)

    def run(*words):
        return subprocess.run([str(binary), *words], capture_output=True, text=True, check=True).stdout.split()
    return run


@pytest.mark.parametrize("newer, older", [
    ("0.9.3c", "0.9.3b"), ("v0.9.3c", "0.9.3b"), ("0.9.3a", "0.9.3"), ("0.9.4", "0.9.3f"),
    ("0.9.10", "0.9.9"), ("1.0.0", "0.9.3c"), ("0.9.3", "0.9.3-nightly.202612300400"),
    ("0.9.3-nightly.202612310400", "0.9.3-testing.202612300400"),
])
def test_the_updater_sees_the_next_release_as_newer(updater, newer, older):
    """A copy offered nothing never says so: the next release, a hotfix
    letter, a two-digit number and 1.0 are newer than what came before,
    a release newer than its own nightlies (update_version_compare)"""
    assert updater("c", newer, older) == ["1", "1"]
    assert updater("c", older, newer) == ["-1", "1"]
    assert updater("c", newer, newer) == ["0", "1"]


def test_this_version_is_one_the_updater_reads(updater):
    """VERSION (the shipped builds' HALO_VERSION, tools/version.py) is of
    the shape the updater compares, and a release: one of another shape is
    never offered an update, nor offered to anyone"""
    version = (ROOT / "VERSION").read_text().strip()
    assert updater("c", version, "0.9.0") == ["1", "1"], version
    assert updater("k", version) == ["1"], version
    assert updater("k", version + "-nightly.202612300400") == ["0"]


def test_a_nightly_is_offered_the_release_made_after_it(updater):
    """A nightly built before a release's commit is offered the release; one
    built after it is not (update_release_newer, by the made time)"""
    nightly = "0.9.3-nightly.202612300400"
    assert updater("r", "0.9.3", "2026-12-31T02:15:07Z", nightly) == ["1"]
    assert updater("r", "0.9.3", "2026-12-29T02:15:07Z", nightly) == ["0"]
    assert updater("r", "0.9.3a", "", "0.9.3") == ["1"]


@pytest.mark.parametrize("environment, channel", [
    ({"HALO_RELEASE_BUILD": "1", "HALO_VERSION": "0.9.3c"}, "release"),
    ({"HALO_RELEASE_BUILD": "", "HALO_VERSION": "0.9.3c-nightly.202612300400"}, "nightly"),
])
def test_shipped_builds_send_their_crash_reports(monkeypatch, environment, channel):
    """A release's and a nightly's crash reports go to the site (POST
    /v1/crash, when crash_reports.upload allows): their channel, as
    tools/version.py gives the build (HALO_CHANNEL), is one
    crash_reports_armed takes. A channel renamed on one side alone arms no
    copy, and no crash is ever heard of"""
    monkeypatch.syspath_prepend(str(ROOT / "tools"))
    import version
    for name, value in environment.items():
        monkeypatch.setenv(name, value)
    assert version.channel() == channel
    armed = re.sub(r"\s+", "", without_comments(body_of(read("port/linux/src/crash_report.c"), "crash_reports_armed")))
    assert f'!strcmp(channel,"{channel}")' in armed
    assert "channel=build_identity_channel();" in armed
    identity = read("port/linux/src/build_identity.c")
    assert re.search(r"build_identity_channel\(void\)\s*\{\s*return HALO_CHANNEL;", identity)
    assert 'defines = f\'-DHALO_CHANNEL=\\\\"{channel()}\\\\"' in read("tools/version.py")


# the certificate the site's tests and command's use (the list server's
# test_server_badges.py CERTIFICATE): developer, "Milenko", for the server
# link key below, signed with the test badge key
BADGE_CERTIFICATE = ("4342444701020700803bb16a006f926c6f6421c59884c5326d6481d5d812d4e1398e8d1ed9384ce79d4ec9e286d529594d"
                     "696c656e6b6f24a6259f21586863f10db74522f7ce7668dc4a00d64ea92c5d961319a743df0a82a408c079b1b7e59e7845"
                     "9c3666b100e2d44900a2ca44a0cea847df12974403")
BADGE_TEST_KEY = "a32edf54a17391184c72e23278f2908175f62951817ffdd7db8fc61bd0d074fd"
BADGE_SERVER_KEY = "6f6421c59884c5326d6481d5d812d4e1398e8d1ed9384ce79d4ec9e286d52959"
# the site's server_badges.announce_message("ab" * 32, 1790000100), and that
# test server key's signature of it (ed25519 of SHA-256 of "chupathingy
# test server key"), as the site checks an announcement's
BADGE_ANNOUNCE = b"chupathingy server badge announce v1\n" + b"ab" * 32 + b"\n1790000100\n"
BADGE_ANNOUNCE_SIGNATURE = ("f7c68f8a544784badef0595eeec4f7e7191feb2b180966c003904da57b62bda3049a45120ad582e9750709d80bfda9c0"
                            "1a2e4bc5d170b8a5ae8d7c3f621e160d")

BADGE_PROGRAM = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "server_badge.h"

static int bytes(const char *hex, unsigned char *out)
{
	int count = 0;

	for (; hex[0] && hex[1]; hex += 2)
	{
		unsigned int value;

		sscanf(hex, "%2x", &value);
		out[count++] = (unsigned char)value;
	}
	return count;
}

int main(int argc, char **argv)
{
	unsigned char certificate[256], signature[64], message[SERVER_BADGE_MESSAGE_SIZE];
	struct server_badge badge;
	int size, length, index;

	(void)argc;
	size = bytes(argv[1], certificate);
	printf("good %d\n", server_badge_verdict(certificate, size, strtoull(argv[2], NULL, 10), &badge) ==
		_server_badge_good);
	printf("tier %s\nlabel %s\nkey ", server_badge_tier_name(badge.tier), badge.label);
	for (index = 0; index < SERVER_BADGE_KEY_SIZE; index++)
		printf("%02x", badge.server_key[index]);
	length = server_badge_announce_message(message, "abababababababababababababababababababababababababababababababab",
		1790000100ULL);
	printf("\nmessage ");
	for (index = 0; index < length; index++)
		printf("%02x", message[index]);
	bytes(argv[3], signature);
	printf("\nsigned %d\n", server_badge_signature_valid(&badge, message, length, signature));
	return 0;
}
"""


@pytest.fixture(scope="module")
def badge_check(tmp_path_factory):
    found = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not found:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("badge")
    (folder / "main.c").write_text(BADGE_PROGRAM)
    binary = folder / "run"
    key = ",".join(f"0x{BADGE_TEST_KEY[i:i + 2]}" for i in range(0, 64, 2))
    monocypher = ROOT / "port/third_party/monocypher"
    subprocess.run([found, "-std=gnu11", "-w", f"-DHALO_BADGE_TEST_KEY={key}",
                    f"-DHALO_BADGE_TEST_RECOVERY_KEY={','.join(['0'] * 32)}",
                    f"-I{ROOT / 'port/linux/src'}", f"-I{monocypher}", "-o", str(binary), str(folder / "main.c"),
                    str(ROOT / "port/linux/src/server_badge.c"), str(monocypher / "monocypher.c"),
                    str(monocypher / "monocypher-ed25519.c")], check=True)

    def run(certificate, now, signature=BADGE_ANNOUNCE_SIGNATURE):
        out = subprocess.run([str(binary), certificate, str(now), signature], capture_output=True, text=True,
                             check=True).stdout
        return dict(line.split(" ", 1) if " " in line else (line, "") for line in out.splitlines())
    return run


def test_server_badges_read_what_the_site_and_command_make(badge_check):
    """A dedicated server's badge is a certificate command's workflow signs
    and the site hands out (server_badges.py): the game reads the same
    bytes, takes the same signature, and makes the announcement's signed
    message byte for byte as the site checks it. A format that drifts on
    one side shows no badge, with no error anywhere"""
    good = badge_check(BADGE_CERTIFICATE, 1790000200)
    assert good["good"] == "1", good
    assert (good["tier"], good["label"], good["key"]) == ("developer", "Milenko", BADGE_SERVER_KEY)
    assert bytes.fromhex(good["message"]) == BADGE_ANNOUNCE
    assert good["signed"] == "1"
    # (one byte of the label changed: not signed; a signature of another
    # message: not the server's)
    tampered = BADGE_CERTIFICATE[:110] + ("4e" if BADGE_CERTIFICATE[110:112] != "4e" else "4f") + BADGE_CERTIFICATE[112:]
    assert badge_check(tampered, 1790000200)["good"] == "0"
    # (nor past its time)
    assert badge_check(BADGE_CERTIFICATE, 1821536000)["good"] == "0"
    assert badge_check(BADGE_CERTIFICATE, 1790000200, "00" * 64)["signed"] == "0"

