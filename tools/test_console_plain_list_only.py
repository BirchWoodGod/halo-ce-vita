"""A console's plain HTTP is for reading the public game list alone.

The consoles ask for the game list over HTTPS (port/console/https, the
site's key pinned) and, when the site can't be reached that way, over plain
HTTP: that fallback lives in each console's own list fetch (warthog-xbox's
xbox_game_list_fetch.c, warthog-360's x360_online.c, ...). The shared code
here never falls back for anything else:

- console_https.c's plain_get fetches only the signed pin document (checked
  against the key built in before it is used), never a request of the
  caller's;
- Link Profile (console_link.c: sign-in by code, the profile's name, the
  one-use challenge) goes over the port's https_request whenever the port
  has one, and a request that fails there is not sent again another way;
- the joined games' reports (console_reports.c) go over the port's one
  HTTPS request.

(The game claims, console_claims.h, are plain HTTP by design, not a
fallback: signed, nothing secret, documented there.)

Reads the source.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONSOLE = ROOT / "port" / "console"
HTTPS = (CONSOLE / "https" / "console_https.c").read_text()
LINK = (CONSOLE / "link" / "console_link.c").read_text()
REPORTS = (CONSOLE / "reports" / "console_reports.c").read_text()
REPORTS_H = (CONSOLE / "reports" / "console_reports.h").read_text()


def function(text, name):
    m = re.search(r"\n[^\n(]*\b%s\(([^)]*)\)\n\{(.*?)\n\}" % re.escape(name), text, re.S)
    assert m, name
    return m.group(2)


def test_plain_get_fetches_only_the_pin_document():
    calls = [m.start() for m in re.finditer(r"->plain_get\(", HTTPS)]
    assert len(calls) == 1
    # (the one call: the pin document's own host and path, in pins_get)
    pins_get = function(HTTPS, "pins_get")
    assert "plain_get(CONSOLE_HTTPS_PINS_PLAIN_HOST, path" in pins_get
    for name in ("console_https_request", "console_https_call", "console_https_site_request",
                 "console_https_get_stream"):
        assert "plain_get" not in function(HTTPS, name), name


def test_pin_document_is_checked_before_use():
    refresh = function(HTTPS, "pins_refresh")
    taken = refresh.index("saved_pins = pins")
    assert refresh.index("pins_get(plain") < refresh.index("console_pins_check(") < taken


def test_link_never_falls_back_to_plain():
    assert LINK.count("port->request") == 1
    send = function(LINK, "send_request")
    assert "port->https_request ? port->https_request : port->request" in send
    # (one request, one answer: no second try another way)
    assert send.count("request(path") == 1
    assert "port->https_request(" not in LINK and "port->request(" not in LINK


def test_reports_go_over_https_alone():
    assert re.search(r"one HTTPS request to the site", REPORTS_H)
    assert "plain" not in " ".join(re.findall(r"port->\w+\(", REPORTS))
