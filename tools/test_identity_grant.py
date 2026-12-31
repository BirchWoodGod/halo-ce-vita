"""Delta's account grant (CGRT, port/linux/src/identity.c): format 1, 112
bytes, little-endian, signed by the issuer over "chupathingy grant v1\n" and
its first 48 bytes; taken as the nameplate grant (CPLT) is: the issuer's key
ID, its signature, issued inside the issuer's validity and in date. The
records here are made with keys of the test's own (Monocypher's, as the
game's), never the network's."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
LINUX = ROOT / "port" / "linux"

PROGRAM = r"""
#include <stdio.h>
#include <string.h>
#include "identity.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

static void u32le(unsigned char *p, unsigned long v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* a grant of title for account, signed with seed (key_id the issuer's) */
static void make(unsigned char *g, const unsigned char *seed, const unsigned char *key_id, int title, unsigned long issued,
	unsigned long expires, const unsigned char *account, unsigned long unlocks, unsigned long roles)
{
	unsigned char message[128];
	static const char label[] = "chupathingy grant v1\n";

	memset(g, 0, IDENTITY_GRANT_SIZE);
	memcpy(g, "CGRT", 4);
	g[4] = 1;
	g[5] = (unsigned char)title;
	u32le(g + 8, issued);
	u32le(g + 12, expires);
	memcpy(g + 16, key_id, IDENTITY_KEY_ID_SIZE);
	memcpy(g + 24, account, IDENTITY_ID_SIZE);
	u32le(g + 40, unlocks);
	u32le(g + 44, roles);
	memcpy(message, label, strlen(label));
	memcpy(message + strlen(label), g, IDENTITY_GRANT_HEADER);
	identity_sign(seed, message, (int)strlen(label) + IDENTITY_GRANT_HEADER, g + IDENTITY_GRANT_HEADER);
}

int main(void)
{
	int failed = 0;
	unsigned char seed[32], other_seed[32], account[16], g[IDENTITY_GRANT_SIZE];
	struct identity_issuer issuer, other;
	struct identity_grant grant;
	unsigned long now = 1767000000UL;

	memset(seed, 7, sizeof(seed));
	memset(other_seed, 9, sizeof(other_seed));
	memset(account, 0x5A, sizeof(account));
	identity_public(seed, issuer.public_key);
	identity_key_id(issuer.public_key, issuer.key_id);
	issuer.valid_from = now - 86400;
	issuer.valid_until = now + 86400 * 30;
	identity_public(other_seed, other.public_key);
	identity_key_id(other.public_key, other.key_id);
	other.valid_from = issuer.valid_from;
	other.valid_until = issuer.valid_until;

	/* a good one: its fields as written */
	make(g, seed, issuer.key_id, 3, now - 60, now + 3600, account, 0x202, 0);
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_OK);
	CHECK(grant.title == 3 && grant.unlocks == 0x202 && grant.roles == 0 && grant.issued == now - 60 && grant.expires == now + 3600);
	CHECK(!memcmp(grant.account, account, 16) && !memcmp(grant.issuer, issuer.key_id, 8));
	/* the roles' (title 0) */
	make(g, seed, issuer.key_id, 0, now - 60, now + 3600, account, 0, 0x1);
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_OK && grant.title == 0 && grant.roles == 1);
	/* a byte changed: not the issuer's signature */
	make(g, seed, issuer.key_id, 3, now - 60, now + 3600, account, 0x2, 0);
	g[40] = 0xFF;
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_NOT_ISSUER_SIGNED);
	/* another issuer's */
	make(g, other_seed, other.key_id, 3, now - 60, now + 3600, account, 0x2, 0);
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_OTHER_ISSUER);
	/* the issuer's key ID with another key's signature */
	make(g, other_seed, issuer.key_id, 3, now - 60, now + 3600, account, 0x2, 0);
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_NOT_ISSUER_SIGNED);
	/* issued outside the issuer's time */
	make(g, seed, issuer.key_id, 3, issuer.valid_from - 10, now + 3600, account, 0x2, 0);
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_OUTSIDE_ISSUER);
	/* past its time, beyond the grace; not yet */
	make(g, seed, issuer.key_id, 3, now - 7200, now - IDENTITY_GRACE - 1, account, 0x2, 0);
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_EXPIRED);
	make(g, seed, issuer.key_id, 3, now + IDENTITY_GRACE + 60, now + 7200, account, 0x2, 0);
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_NOT_YET);
	/* malformed: magic, format, reserved bytes, size, dates the wrong way */
	make(g, seed, issuer.key_id, 3, now - 60, now + 3600, account, 0x2, 0);
	CHECK(identity_parse_grant(g, IDENTITY_GRANT_SIZE, &grant) == 1);
	CHECK(identity_parse_grant(g, IDENTITY_GRANT_SIZE - 1, &grant) == 0);
	g[4] = 2;
	CHECK(identity_check_grant(g, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_MALFORMED);
	g[4] = 1;
	g[6] = 1;
	CHECK(identity_parse_grant(g, IDENTITY_GRANT_SIZE, &grant) == 0);
	g[6] = 0;
	g[0] = 'X';
	CHECK(identity_parse_grant(g, IDENTITY_GRANT_SIZE, &grant) == 0);
	make(g, seed, issuer.key_id, 3, now + 10, now, account, 0x2, 0);
	CHECK(identity_parse_grant(g, IDENTITY_GRANT_SIZE, &grant) == 0);
	CHECK(IDENTITY_GRANT_SIZE == 112);
	/* (grants ride with the certificate: a saved one over an hour old is
	refreshed at start, a newer one waits for its time) */
	{
		struct identity_state state;
		struct identity_device device;

		memset(&state, 0, sizeof(state));
		memset(&device, 0, sizeof(device));
		device.issued = now - 2 * 86400;
		device.expires = now + 5 * 86400;
		identity_have_certificate(&state, &device, 0, now);
		CHECK(identity_due(&state, 1, now) == IDENTITY_STEP_NONE);
		identity_saved_certificate_taken(&state, now);
		CHECK(identity_due(&state, 1, now) == IDENTITY_STEP_REFRESH);
		device.issued = now - 600;
		identity_have_certificate(&state, &device, 0, now);
		identity_saved_certificate_taken(&state, now);
		CHECK(identity_due(&state, 1, now) == IDENTITY_STEP_NONE);
	}
	printf("%s\n", failed ? "FAILED" : "ok");
	return failed != 0;
}
"""


@pytest.mark.skipif(not shutil.which("cc"), reason="no C compiler")
def test_identity_grant(tmp_path):
    source = tmp_path / "grant.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "grant"
    monocypher = ROOT / "port" / "third_party" / "monocypher"
    # (the port's own include folder wraps stdio.h for the game: only its feature header, beside the test)
    include = tmp_path / "include"
    include.mkdir()
    shutil.copy(LINUX / "include" / "halo_console_features.h", include)
    subprocess.run(["cc", "-std=c99", "-Wall", "-I", str(LINUX / "src"), "-I", str(include), "-I", str(LINUX / "game"),
                    "-I", str(monocypher), str(source), str(LINUX / "src" / "identity.c"), str(monocypher / "monocypher.c"),
                    str(monocypher / "monocypher-ed25519.c"), str(ROOT / "port" / "common" / "content" / "game" / "content_sha256.c"),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip() == "ok"
