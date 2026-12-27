"""The online service providers (port/linux/include/network_service.h,
docs/delta/services.md "Online service providers").

- with Delta chosen (the default, or any word that isn't a provider's),
  every service of every title asks network.browser_url, as before;
- Halo 1 always uses Delta, whatever network.service says, and so do the
  titles OGH.Live doesn't cover (Stubbs, Shadowrun);
- with OGH.Live chosen, Halo 2, Halo 3 and ODST ask no site for any
  service (it serves none yet), while Chupathingy's own requests (updates,
  clips, the chat filter's names, Delta's tables) stay Delta's;
- every request path the game builds has its service in the header's table;
- network.service is a setting with "delta" its default, and ONLINE
  SERVICE is hidden unless debug.service_choice is on or another provider
  is picked.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
INCLUDE = ROOT / "port" / "linux" / "include"
SRC = ROOT / "port" / "linux" / "src"

PROGRAM = r"""
#include "network_service.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static const char *const site = "https://list.example";

int main(void)
{
	static const char *const words[] = { "delta", "ogh_live", "", "nonsense", "DELTA", NULL };
	int word, title, service;

	CHECK(network_provider_from_key(NULL) == NETWORK_PROVIDER_DELTA, "no word is Delta");
	CHECK(network_provider_from_key("delta") == NETWORK_PROVIDER_DELTA, "delta is Delta");
	CHECK(network_provider_from_key("ogh_live") == NETWORK_PROVIDER_OGH_LIVE, "ogh_live is OGH.Live");
	CHECK(network_provider_from_key("ogh_live2") == NETWORK_PROVIDER_DELTA, "a longer word is Delta");
	CHECK(network_provider_from_key("ogh") == NETWORK_PROVIDER_DELTA, "a shorter word is Delta");
	CHECK(!strcmp(network_provider_row(NETWORK_PROVIDER_OGH_LIVE)->name, "OGH.Live"), "OGH.Live's name");
	CHECK(network_provider_row(99) == network_provider_row(NETWORK_PROVIDER_DELTA), "an unknown provider is Delta");
	CHECK(network_provider_available(NETWORK_PROVIDER_DELTA), "Delta serves");
	CHECK(!network_provider_available(NETWORK_PROVIDER_OGH_LIVE), "OGH.Live serves nothing yet");

	for (word = 0; words[word]; word++)
	{
		int ogh = !strcmp(words[word], "ogh_live");

		for (title = TITLE_UNKNOWN; title < NUMBER_OF_TITLES + 2; title++)
		{
			int covered = ogh && (title == TITLE_HALO2 || title == TITLE_HALO3 || title == TITLE_HALO3ODST);

			CHECK(network_provider_for(words[word], title) ==
				(covered ? NETWORK_PROVIDER_OGH_LIVE : NETWORK_PROVIDER_DELTA), "the provider a title uses");
			for (service = -1; service <= NUMBER_OF_NETWORK_SERVICES; service++)
			{
				int own = service <= NETWORK_SERVICE_NONE || service >= NUMBER_OF_NETWORK_SERVICES;
				const char *asked = network_service_site_for(service, words[word], title, site);

				if (!covered || own)
					CHECK(asked == site, "Delta's site, the very string, as before");
				else
					CHECK(asked[0] == 0, "nothing asked of a provider with no adapter");
				CHECK(network_provider_serves(network_provider_for(words[word], title), service) == (!covered || own),
					"served as the site says");
			}
		}
	}
	CHECK(network_provider_for("ogh_live", TITLE_HALO1) == NETWORK_PROVIDER_DELTA, "Halo 1 is always Delta's");
	CHECK(network_service_site_for(NETWORK_SERVICE_LIST, "delta", TITLE_HALO2, NULL)[0] == 0, "no site: none");

	/* (the paths: each with its service) */
	{
		static const struct { const char *path; int service; } paths[] =
		{
			{ "/v1/identity/nonce", NETWORK_SERVICE_IDENTITY },
			{ "/v1/identity/device/approve", NETWORK_SERVICE_IDENTITY },
			{ "/v1/link", NETWORK_SERVICE_IDENTITY },
			{ "/v1/connect/status", NETWORK_SERVICE_IDENTITY },
			{ "/v1/profiles/0123", NETWORK_SERVICE_IDENTITY },
			{ "/v1/game/profile", NETWORK_SERVICE_IDENTITY },
			{ "/v1/game/players", NETWORK_SERVICE_IDENTITY },
			{ "/v1/presence", NETWORK_SERVICE_PRESENCE },
			{ "/v1/social/state", NETWORK_SERVICE_SOCIAL },
			{ "/v1/social/join", NETWORK_SERVICE_SOCIAL },
			{ "/v1/social/messages", NETWORK_SERVICE_MESSAGES },
			{ "/v1/game/friends", NETWORK_SERVICE_SOCIAL },
			{ "/v1/game/clan", NETWORK_SERVICE_SOCIAL },
			{ "/v1/party", NETWORK_SERVICE_SOCIAL },
			{ "/v1/games.txt?fields=30&coop=1&title=all", NETWORK_SERVICE_LIST },
			{ "/v1/announce", NETWORK_SERVICE_LIST },
			{ "/v1/withdraw", NETWORK_SERVICE_LIST },
			{ "/v1/anchors.txt", NETWORK_SERVICE_LIST },
			{ "/v1/match?title=halo2", NETWORK_SERVICE_MATCHMAKING },
			{ "/v1/report", NETWORK_SERVICE_STATS },
			{ "/v1/client_report", NETWORK_SERVICE_STATS },
			{ "/v1/claim", NETWORK_SERVICE_STATS },
			{ "/v1/events", NETWORK_SERVICE_STATS },
			{ "/v1/title_results", NETWORK_SERVICE_STATS },
			{ "/v1/files/halo2/en/manifest.json", NETWORK_SERVICE_STORAGE },
			{ "/v1/playlists/7/maps.json", NETWORK_SERVICE_STORAGE },
			{ "/v1/delta/legacy", NETWORK_SERVICE_NONE },
			{ "/v1/delta/networks.sig", NETWORK_SERVICE_NONE },
			{ "/v1/blocked-names", NETWORK_SERVICE_NONE },
			{ "/v1/game/clip/start", NETWORK_SERVICE_NONE },
			{ "/v1/somethingnew", NETWORK_SERVICE_NONE },
			{ NULL, 0 },
		};
		int index;

		for (index = 0; paths[index].path; index++)
		{
			if (network_service_of_path(paths[index].path) != paths[index].service)
			{
				printf("FAIL: %s is service %d, not %d\n", paths[index].path,
					network_service_of_path(paths[index].path), paths[index].service);
				failures++;
			}
		}
		CHECK(network_service_of_path(NULL) == NETWORK_SERVICE_NONE, "no path");
	}
	/* (a site and a path joined as snprintf("%.*s%s") did, the final slashes
	dropped, cut to fit) */
	{
		char url[32];

		network_service_join(url, sizeof(url), "https://list.example//", "/v1/events");
		CHECK(!strcmp(url, "https://list.example/v1/events"), "joined without the final slashes");
		network_service_join(url, sizeof(url), "", "/v1/games.txt");
		CHECK(!strcmp(url, "/v1/games.txt"), "no site: the path alone, as before");
		network_service_join(url, 12, "https://list.example", "/v1/events");
		CHECK(!strcmp(url, "https://lis"), "cut to fit, ended");
		network_service_join(url, sizeof(url), NULL, NULL);
		CHECK(url[0] == 0, "nothing: empty");
	}
	if (!failures)
		printf("ok\n");
	return failures != 0;
}
"""

# what network_service_of_path leaves to Delta on purpose (Chupathingy's own)
OWN_PATHS = ("/v1/delta/", "/v1/blocked-names", "/v1/game/clip/")


def compiler():
    for name in ("cc", "clang", "gcc"):
        if shutil.which(name):
            return name
    pytest.skip("no C compiler")


def test_providers(tmp_path):
    # (the two headers alone: port/linux/include's own stdio.h is the game's)
    for name in ("network_service.h", "titles.h"):
        shutil.copy(INCLUDE / name, tmp_path / name)
    source = tmp_path / "network_service_check.c"
    source.write_text(PROGRAM, encoding="utf-8")
    binary = tmp_path / "network_service_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Werror", f"-I{tmp_path}", str(source), "-o", str(binary)],
                   check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr


def test_every_request_path_has_a_service():
    """Each "/v1/..." the client asks of the site has a row: a service, or
    one of Chupathingy's own (a new request that has neither shows here)."""
    header = (INCLUDE / "network_service.h").read_text(encoding="utf-8")
    prefixes = re.findall(r'\{ "(/v1/[^"]*)", NETWORK_SERVICE_[A-Z]+ \}', header)
    assert prefixes
    files = [SRC / "browser.c", SRC / "event_upload.c", SRC / "playlist_download.c",
             SRC / "delta_services" / "delta_config_files.c"]
    missing = []
    for path in files:
        text = path.read_text(encoding="utf-8")
        for found in re.findall(r'(?:"|%\.\*s|%s)(/v1/[a-z_./-]*)', text):
            if not any(found.startswith(prefix) or prefix.startswith(found) for prefix in prefixes):
                missing.append(f"{path.name}: {found}")
    assert not missing, missing


def test_browser_requests_go_through_the_seam():
    """browser.c builds every URL in server_url, which asks the seam; the
    other files that build their own ask it too."""
    browser = (SRC / "browser.c").read_text(encoding="utf-8")
    body = browser[browser.index("static void server_url("):]
    body = body[:body.index("\n}\n")]
    assert "service_site(network_service_of_path(path))" in body
    assert "network_service_join(url, size, base, path)" in body
    for path, service in ((SRC / "event_upload.c", "STATS"), (SRC / "playlist_download.c", "STORAGE"),
                          (SRC / "delta_services" / "adapters" / "game_files_io.c", "STORAGE")):
        assert f"NETWORK_SERVICE_SITE(NETWORK_SERVICE_{service})" in path.read_text(encoding="utf-8"), path.name


def test_the_setting_and_its_row():
    config = (SRC / "port_config.c").read_text(encoding="utf-8")
    assert re.search(r'\{ "network\.service", _config_string, "\\"delta\\""', config)
    assert '{ "network.service", { "delta", "ogh_live", NULL }, "\\"delta\\"" }' in config
    assert re.search(r'\{ "debug\.service_choice", _config_boolean, "false"', config)
    rows = (SRC / "settings_rows.c").read_text(encoding="utf-8")
    assert '"ONLINE SERVICE", "network.service"' in rows
    shown = rows[rows.index("static int row_shown(int row)"):]
    assert 'config_boolean("debug.service_choice")' in shown[:shown.index("\n}\n")]
    screens = (ROOT / "port" / "common" / "ui" / "game" / "menu_screens.c").read_text(encoding="utf-8")
    assert '"network.online", "network.service"' in screens
    for doc in (ROOT / "docs" / "settings.md", ROOT / "port" / "linux" / "README.md",
                ROOT / "docs" / "delta" / "services.md"):
        assert "network.service" in doc.read_text(encoding="utf-8"), doc.name


def test_halo_ce_is_never_another_providers():
    """Halo 1's compat with older releases and Legacy rides Delta's tables:
    the header never lets a provider cover Halo 1."""
    header = (INCLUDE / "network_service.h").read_text(encoding="utf-8")
    assert "title == TITLE_HALO1 ||" in header
    ogh = header[header.index('{ "ogh_live"'):]
    ogh = ogh[:ogh.index("},")]
    assert "TITLE_HALO1" not in ogh
