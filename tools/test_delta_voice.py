"""Delta voice chat in Halo 2 (port/linux/src/voice.c, voice_jitter.c,
delta_peer.c's routing, delta_wire.c; port/linux/game/voice_game.c and
port/linux/game/halo2/h2_voice.c).

- the codec round trip: a 440 Hz tone through Opus as voice.c sets it up
  (48 kHz mono, 20 ms frames, VOIP, 24 kbps, in-band FEC) and the jitter
  buffer, a frame lost on the way: what comes out is the tone, at its level;
- the GAME channel's routing, Halo 2's rules: the living heard by their team
  globally and by anyone near from where they stand, the dead only by their
  team's dead, everyone in the lobby, everyone a side without teams or in
  co-op; a host without the GAME bit relays none of it;
- the wire: channel 5 and the 0x20 bits read and written, and Halo 1's
  VOICE_UP and VOICE_CONFIG bytes as they were;
- mutes and blocks: a player muted here or blocked by the profile is never
  played, and Halo 2's VOICE rows and lobby speakers use them.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
OPUS = ROOT / "port" / "third_party" / "opus"
SRC = ROOT / "port" / "linux" / "src"
GAME = ROOT / "port" / "linux" / "game"

CODEC = r"""
#include "opus.h"
#include "voice_jitter.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { RATE = 48000, FRAME = 960, FRAMES = 100, LOST = 40 };

int main(void)
{
	static float in[FRAMES * FRAME], out[FRAMES * FRAME];
	struct voice_jitter jitter;
	int error = 0, k, length, made = 0, lost = 0, fec = 0, crossings = 0;
	unsigned long now = 0;
	double in_energy = 0.0, out_energy = 0.0;
	OpusEncoder *encoder = opus_encoder_create(RATE, 1, OPUS_APPLICATION_VOIP, &error);
	OpusDecoder *decoder = opus_decoder_create(RATE, 1, &error);

	if (!encoder || !decoder)
		return 2;
	opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
	opus_encoder_ctl(encoder, OPUS_SET_VBR(1));
	opus_encoder_ctl(encoder, OPUS_SET_INBAND_FEC(1));
	opus_encoder_ctl(encoder, OPUS_SET_PACKET_LOSS_PERC(10));
	opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(5));
	opus_encoder_ctl(encoder, OPUS_SET_BITRATE(24000));
	for (k = 0; k < FRAMES * FRAME; k++)
		in[k] = 0.25f * sinf(2.0f * 3.14159265f * 440.0f * (float)k / (float)RATE);
	voice_jitter_reset(&jitter);
	for (k = 0; k < FRAMES; k++)
	{
		unsigned char packet[255], data[VOICE_JITTER_PACKET_SIZE];
		int result;

		length = opus_encode_float(encoder, in + k * FRAME, FRAME, packet, 136);
		if (length <= 0 || length > 136)
		{
			printf("FAIL: frame %d encoded to %d bytes\n", k, length);
			return 1;
		}
		if (k != LOST)
			voice_jitter_put(&jitter, now, (unsigned short)k, packet, length);
		now += 20;
		while ((result = voice_jitter_take(&jitter, now, data, &length)) != _voice_jitter_wait &&
			result != _voice_jitter_end && made < FRAMES)
		{
			int got = result == _voice_jitter_frame ? opus_decode_float(decoder, data, length, out + made * FRAME, FRAME, 0) :
				result == _voice_jitter_fec ? opus_decode_float(decoder, data, length, out + made * FRAME, FRAME, 1) :
				opus_decode_float(decoder, NULL, 0, out + made * FRAME, FRAME, 0);

			fec += result == _voice_jitter_fec;
			lost += result == _voice_jitter_lost;
			if (got != FRAME)
			{
				printf("FAIL: decoded %d samples\n", got);
				return 1;
			}
			made++;
		}
	}
	/* (the first frames are the codec's start: measured from the tenth) */
	for (k = 10 * FRAME; k < made * FRAME; k++)
	{
		in_energy += (double)in[k] * in[k];
		out_energy += (double)out[k] * out[k];
		crossings += k > 10 * FRAME && (out[k - 1] < 0.0f) != (out[k] < 0.0f);
	}
	printf("frames %d fec %d lost %d in %.4f out %.4f crossings %d\n", made, fec, lost,
		sqrt(in_energy / (made * FRAME - 10 * FRAME)), sqrt(out_energy / (made * FRAME - 10 * FRAME)), crossings);
	return 0;
}
"""

ROUTES = r"""
#include "delta_peer.h"
#include "delta_wire.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static void member(struct delta_peer_voice_world *world, int machine, int team, int alive, float x)
{
	struct delta_peer_voice_member *m = &world->members[machine];

	m->present = 1;
	m->player = (unsigned char)machine;
	m->team = (unsigned char)team;
	m->alive = (unsigned char)alive;
	m->placed = 1;
	m->position[0] = x;
}

int main(void)
{
	struct delta_wire_voice_config rules;
	struct delta_peer_voice_world world;
	struct delta_wire_voice_up up, read_up;
	struct delta_wire_voice_config config, read_config;
	unsigned char data[DELTA_WIRE_MAXIMUM_DATAGRAM], frame[3] = { 1, 2, 3 };
	const unsigned char *packet;
	int size;

	memset(&rules, 0, sizeof(rules));
	rules.channels = DELTA_VOICE_TEAM | DELTA_VOICE_PROXIMITY | DELTA_VOICE_GAME | DELTA_VOICE_LOBBY;
	rules.kbps = 24;
	rules.proximity = 95;
	memset(&world, 0, sizeof(world));
	world.in_game = 1;
	world.teams = 1;
	/* (Church 0 and Tucker 1 red, far apart; Tex 2 blue, near Church;
	Caboose 3 red, dead near Church; Sarge 4 blue, dead far away) */
	member(&world, 0, 0, 1, 0.0f);
	member(&world, 1, 0, 1, 50.0f);
	member(&world, 2, 1, 1, 5.0f);
	member(&world, 3, 0, 0, 3.0f);
	member(&world, 4, 1, 0, 80.0f);

	CHECK(delta_peer_voice_route(&rules, &world, 0, 1, _delta_voice_channel_game) == _delta_voice_route_global,
		"a teammate far away hears the radio");
	CHECK(delta_peer_voice_route(&rules, &world, 0, 2, _delta_voice_channel_game) == _delta_voice_route_proximity,
		"an enemy near hears from where the speaker stands");
	CHECK(delta_peer_voice_route(&rules, &world, 1, 2, _delta_voice_channel_game) == _delta_voice_route_none,
		"an enemy far away hears nothing");
	CHECK(delta_peer_voice_route(&rules, &world, 0, 3, _delta_voice_channel_game) == _delta_voice_route_global,
		"a dead teammate hears the living's radio");
	CHECK(delta_peer_voice_route(&rules, &world, 3, 0, _delta_voice_channel_game) == _delta_voice_route_none,
		"the living never hear the dead");
	CHECK(delta_peer_voice_route(&rules, &world, 3, 4, _delta_voice_channel_game) == _delta_voice_route_none,
		"the dead hear only their own team's dead");
	world.members[4].team = 0;
	CHECK(delta_peer_voice_route(&rules, &world, 3, 4, _delta_voice_channel_game) == _delta_voice_route_global,
		"the dead of a team hear each other");
	world.members[4].team = 1;
	CHECK(delta_peer_voice_route(&rules, &world, 2, 3, _delta_voice_channel_game) == _delta_voice_route_proximity,
		"a dead enemy hears a living one near where they fell");
	world.teams = 0;
	CHECK(delta_peer_voice_route(&rules, &world, 1, 2, _delta_voice_channel_game) == _delta_voice_route_global,
		"without teams, everyone is one side");
	world.teams = 1;
	world.coop = 1;
	CHECK(delta_peer_voice_route(&rules, &world, 1, 2, _delta_voice_channel_game) == _delta_voice_route_global,
		"co-op: everyone is one side");
	world.coop = 0;
	world.in_game = 0;
	CHECK(delta_peer_voice_route(&rules, &world, 3, 4, _delta_voice_channel_game) == _delta_voice_route_global,
		"the lobby: everyone hears everyone");
	world.in_game = 1;
	rules.channels &= ~DELTA_VOICE_GAME;
	CHECK(delta_peer_voice_route(&rules, &world, 0, 1, _delta_voice_channel_game) == _delta_voice_route_none,
		"a host without GAME relays none of it");
	CHECK(delta_peer_voice_route(&rules, &world, 0, 1, _delta_voice_channel_team) == _delta_voice_route_global,
		"Halo 1's team channel as it was");
	CHECK(delta_peer_voice_route(&rules, &world, 0, 2, _delta_voice_channel_team) == _delta_voice_route_none,
		"Halo 1's team channel: no enemies");
	CHECK(delta_peer_voice_route(&rules, &world, 0, 2, _delta_voice_channel_proximity) == _delta_voice_route_proximity,
		"Halo 1's proximity channel as it was");

	/* (the wire: GAME read and written) */
	memset(&up, 0, sizeof(up));
	up.sequence = 7;
	up.length = 3;
	up.channel = _delta_voice_channel_game;
	up.hears = DELTA_VOICE_GAME | DELTA_VOICE_PARTY;
	size = delta_wire_write_voice_up(data, 0x01020304u, &up, frame);
	CHECK(size > 0, "a GAME frame is written");
	CHECK(delta_wire_read_voice_up(data + DELTA_WIRE_HEADER_SIZE, size - DELTA_WIRE_HEADER_SIZE, &read_up, &packet) &&
		read_up.channel == _delta_voice_channel_game && read_up.hears == (DELTA_VOICE_GAME | DELTA_VOICE_PARTY),
		"a GAME frame is read back");
	/* (Halo 1's bytes: a team frame, hearing team and proximity) */
	up.channel = _delta_voice_channel_team;
	up.hears = DELTA_VOICE_TEAM | DELTA_VOICE_PROXIMITY;
	size = delta_wire_write_voice_up(data, 0x01020304u, &up, frame);
	{
		static const unsigned char halo1[] = { 7, 0, 3, 1, 3, 0, 0, 0, 1, 2, 3 };

		CHECK(size == DELTA_WIRE_HEADER_SIZE + (int)sizeof(halo1) &&
			!memcmp(data + DELTA_WIRE_HEADER_SIZE, halo1, sizeof(halo1)), "Halo 1's VOICE_UP bytes as they were");
	}
	memset(&config, 0, sizeof(config));
	config.channels = DELTA_VOICE_TEAM | DELTA_VOICE_PROXIMITY | DELTA_VOICE_LOBBY;
	config.kbps = 24;
	config.proximity = 150;
	size = delta_wire_write_voice_config(data, 0x01020304u, &config);
	CHECK(size > 0 && data[DELTA_WIRE_HEADER_SIZE + 1] == 0x13, "Halo 1's VOICE_CONFIG channels as they were");
	config.channels |= DELTA_VOICE_GAME;
	config.proximity = 95;
	size = delta_wire_write_voice_config(data, 0x01020304u, &config);
	CHECK(size > 0 && delta_wire_read_voice_config(data + DELTA_WIRE_HEADER_SIZE, size - DELTA_WIRE_HEADER_SIZE,
		&read_config) && (read_config.channels & DELTA_VOICE_GAME), "a Halo 2 host's VOICE_CONFIG says GAME");
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def compiler():
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    return cc


def test_codec_round_trip(tmp_path):
    cc = compiler()
    source = tmp_path / "codec.c"
    source.write_text(CODEC)
    binary = tmp_path / "codec"
    opus = [str(OPUS / line.strip()) for line in (OPUS / "sources.txt").read_text().splitlines() if line.strip()]
    built = subprocess.run([cc, "-std=gnu11", "-O1", "-w", "-DOPUS_BUILD", "-DVAR_ARRAYS", "-DHAVE_LRINTF", "-DHAVE_LRINT",
                            *[f"-I{OPUS / name}" for name in ("include", "celt", "silk", "silk/float")],
                            "-iquote", str(SRC), str(source), str(SRC / "voice_jitter.c"), *opus, "-lm",
                            "-o", str(binary)], capture_output=True, text=True)
    assert built.returncode == 0, built.stderr[-3000:]
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    words = result.stdout.split()
    values = dict(zip(words[::2], words[1::2]))
    assert int(values["frames"]) >= 95, result.stdout
    # (the lost frame was rebuilt from the next one's FEC, or concealed)
    assert int(values["fec"]) + int(values["lost"]) >= 1, result.stdout
    level_in, level_out = float(values["in"]), float(values["out"])
    assert 0.6 * level_in < level_out < 1.4 * level_in, result.stdout
    # (440 Hz: 880 crossings a second, 20 ms a frame)
    seconds = (int(values["frames"]) - 10) * 0.02
    assert abs(int(values["crossings"]) / seconds - 880) < 60, result.stdout


def test_game_channel_routes_and_wire(tmp_path):
    cc = compiler()
    source = tmp_path / "routes.c"
    source.write_text(ROUTES)
    binary = tmp_path / "routes"
    sources = ["port/linux/src/delta_chat_bridge.c", "port/linux/src/delta_chat.c", "port/linux/src/delta_chat_words.c",
               "port/linux/src/delta_wire.c", "port/linux/src/delta_peer.c",
               "port/third_party/monocypher/monocypher.c", "port/third_party/monocypher/monocypher-ed25519.c"]
    built = subprocess.run([cc, "-std=gnu11", "-w", "-D__HALO_LINUX_PLATFORM_H", "-include", "pthread.h",
                            "-iquote", str(ROOT / "port/linux/include"), "-iquote", str(SRC),
                            "-I", str(ROOT / "port/third_party/monocypher"), str(source),
                            *[str(ROOT / name) for name in sources], "-lpthread", "-o", str(binary)],
                           capture_output=True, text=True)
    assert built.returncode == 0, built.stderr[-3000:]
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_mutes_and_blocks():
    game = (GAME / "voice_game.c").read_text()
    heard = game[game.index("static void heard("):]
    heard = heard[:heard.index("\n}\n")]
    # (muted here, then blocked by the profile: neither is played)
    assert "chat_local_muted(" in heard and "blocked(machine, player)" in heard
    assert heard.index("blocked(machine, player)") < heard.index("voice_heard(")
    assert "state.blocked[index]" in game and "identity.handle" in game
    # (Halo 2's rules: GAME offered by a Halo 2 host, its proximity Halo 2's)
    assert "config->channels |= DELTA_VOICE_GAME" in game and "HALO2_PROXIMITY = 95" in game
    voice = (GAME / "halo2" / "h2_voice.c").read_text()
    assert "chat_local_mute(player->machine_index" in voice
    assert "voice_game_machine_talking(player->machine_index)" in voice
    menu = (GAME / "halo2" / "h2_menu.c").read_text()
    # (Voice Output opens VOICE; Voice Masking stays grayed)
    unavailable = menu[menu.index("static boolean h2_menu_item_unavailable(short screen, char const *id)\n{"):]
    unavailable = unavailable[:unavailable.index("};")]
    assert '"voice_output"' not in unavailable and '"voice_masking"' in unavailable
    assert "_h2_menu_dialog_voice" in menu and "h2_voice_lobby_speaker(player" in menu
    # (a mute is this copy's alone: nothing of it goes to the host)
    assert "#include \"../../src/delta_peer.h\"" not in voice and "delta_peer_game_" not in voice
