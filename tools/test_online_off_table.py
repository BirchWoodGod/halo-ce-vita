"""With internet play off (network.online false) the game asks nobody for
the signed legacy table: not the list server, and not the copy on GitHub it
falls back to (port/linux/src/delta.c). The cached or built-in table stands.

Both ways the table is fetched are read here: the desktop's thread and a
console's call. Each looks at the setting before it asks, and nothing else
asks."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DELTA = (ROOT / "port/linux/src/delta.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-zA-Z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def calls(name):
    return [match.start() for match in re.finditer(r"(?<![a-z_])" + name + r"\(", DELTA)]


def test_only_the_refresh_fetches_and_it_asks_both_places():
    refresh = function(DELTA, "delta_refresh")
    assert '"Delta List"' in refresh and 'DELTA_GITHUB_URL, "GitHub"' in refresh
    start = DELTA.index(refresh)
    # (delta_fetch: its own definition, and the refresh's two calls)
    inside = [at for at in calls("delta_fetch") if start <= at < start + len(refresh)]
    assert len(inside) == 2 and len(calls("delta_fetch")) == 3
    # (the address is used nowhere else)
    assert DELTA.count("DELTA_GITHUB_URL") == 2


def test_the_desktops_thread_asks_only_with_internet_play_on():
    thread = function(DELTA, "delta_thread")
    assert 'online = config_boolean("network.online")' in thread
    assert "if (!delta_legacy_override() && online)\n\t\t\tdelta_refresh(&failed);" in thread
    assert thread.count("delta_refresh(") == 1


def test_a_consoles_call_asks_only_with_internet_play_on():
    refresh = function(DELTA, "delta_legacy_refresh")
    gate = refresh.index('!config_boolean("network.online")')
    assert gate < refresh.index("return 0;") < refresh.index("delta_refresh(&failed);")
    assert refresh.count("delta_refresh(") == 1


def test_nothing_else_refreshes():
    # (its definition, the thread's call and the console's)
    assert len(calls("delta_refresh")) == 3
