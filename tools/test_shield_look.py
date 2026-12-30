"""The player shield's look (port/linux/game/shield_look.c, shield_arcs.inl):
Classic by default, Enhanced only where the host allows it (its own
network.allow_shield_look, a dedicated server's allow_shield_look, OpenCE's
message 113 to a client), only on the stock player shield. Based on work by
chester (OpenCE #939)."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


LOOK = read("port/linux/game/shield_look.c")
ARCS = read("port/linux/game/shield_arcs.inl")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


PROGRAM = r"""
#include <stdio.h>
#include <stdint.h>
typedef float real;
typedef unsigned char boolean;
typedef unsigned char byte;
#define TRUE 1
#define FALSE 0
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
enum { _shield_bitmap_format_a8y8 = 3, _shield_bitmap_format_a8r8g8b8 = 11 };
struct shield_recharge { long object_index; real seen, full; boolean charging, retreating; };
%(functions)s
static int failures;
#define CHECK(x, what) do { if (!(x)) { printf("FAIL %%s\n", what); failures++; } } while (0)
int main(void)
{
	struct shield_recharge state = { 0 };
	real fade;
	byte none[4] = { 0 };

	/* (a full shield that never charged: no flare) */
	CHECK(shield_recharge_fade(&state, 7, 1.f, 1.f, FALSE) == 0.f, "full and still: none");
	/* (charging: up over the first 6 percent) */
	CHECK(shield_recharge_fade(&state, 7, 1.1f, .03f, TRUE) == .5f, "half way up at 3 percent");
	CHECK(shield_recharge_fade(&state, 7, 1.2f, .5f, TRUE) == 1.f, "all of it while charging");
	/* (full: back down over half a second) */
	CHECK(shield_recharge_fade(&state, 7, 1.3f, 1.f, FALSE) == 1.f, "full: starts back down");
	fade = shield_recharge_fade(&state, 7, 1.55f, 1.f, FALSE);
	CHECK(fade > .4f && fade < .6f, "a quarter second on: about half");
	CHECK(shield_recharge_fade(&state, 7, 1.9f, 1.f, FALSE) == 0.f, "half a second on: none");
	/* (another unit in the slot, or a jump in time, starts again) */
	shield_recharge_fade(&state, 7, 2.f, .5f, TRUE);
	CHECK(shield_recharge_fade(&state, 8, 2.1f, 1.f, FALSE) == 0.f, "another unit: no flare carried over");
	shield_recharge_fade(&state, 8, 3.f, .5f, TRUE);
	CHECK(shield_recharge_fade(&state, 8, 5.f, 1.f, FALSE) == 0.f, "a second unseen: no flare carried over");
	/* (a shield down, not charging: none) */
	CHECK(shield_recharge_fade(&state, 8, 5.1f, 0.f, FALSE) == 0.f, "down: no flare");

	/* (the stock noise's hashes: an Xbox map's swizzled A8Y8, Halo PC's A8R8G8B8 either way) */
	CHECK(shield_stock_noise_hash(_shield_bitmap_format_a8y8, TRUE) == 0xf2f70788u, "Xbox noise");
	CHECK(shield_stock_noise_hash(_shield_bitmap_format_a8y8, FALSE) == 0, "unswizzled A8Y8: not stock");
	CHECK(shield_stock_noise_hash(_shield_bitmap_format_a8r8g8b8, TRUE) == 0x18ac1e94u, "PC noise, swizzled");
	CHECK(shield_stock_noise_hash(_shield_bitmap_format_a8r8g8b8, FALSE) == 0xe7f72da4u, "PC noise");
	CHECK(shield_stock_noise_hash(14, TRUE) == 0, "another format: not stock");
	CHECK(shield_noise_hash(none, 0) == 2166136261u && shield_noise_hash(none, 4) != 2166136261u, "FNV-1a");

	printf("%%d failures\n", failures);
	return failures != 0;
}
"""


def compiler():
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    return cc


def test_the_recharge_flare_and_the_stock_noise(tmp_path):
    functions = "\n".join(function(LOOK, name) for name in
                          ("shield_noise_hash", "shield_stock_noise_hash", "shield_ease", "shield_recharge_fade"))
    source = tmp_path / "shield_look_test.c"
    source.write_text(PROGRAM % {"functions": functions})
    binary = tmp_path / "shield_look_test"
    subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", str(source), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_classic_by_default_and_for_xbox_and_shadowrun():
    config = read("port/linux/src/port_config.c")
    assert re.search(r'\{ "display\.shield_look", _config_string, "\\"classic\\""', config)
    assert re.search(r'\{ "network\.allow_shield_look", _config_boolean, "false"', config)
    # (the Xbox look and Shadowrun's session draw the Classic look)
    assert '{ "display.shield_look", "shield_look", { NULL, "classic" } },' in config
    assert '{ "display.shield_look", "classic" },' in config
    # (only "enhanced" turns it on)
    assert '!strcmp(config_string("display.shield_look"), "enhanced")' in function(LOOK, "shield_look_wanted")
    rows = read("port/linux/src/settings_rows.c")
    assert '"SHIELD LOOK", "display.shield_look", _kind_choices, shield_look_choices' in rows
    assert '{ "classic", "enhanced", NULL }' in rows
    assert '"ALLOW SHIELD LOOK"' in rows
    # (bgfx only, as the CRT filter)
    assert '!strcmp(key, "display.crt_filter") || !strcmp(key, "display.shield_look")' in rows


def test_the_host_decides():
    update = function(LOOK, "shield_look_update")
    assert "shield_look_wanted() && opence_wire_shield_look_allowed() && halo_ml_renderer_bgfx()" in update
    wire = read("source/networking/opence_wire_game.c")
    allowed = function(wire, "opence_wire_shield_look_allowed")
    # (co-op always; a host by its own permission; a client by its host's 113)
    assert allowed.index("network_coop_active()") < allowed.index("_game_connection_network_server")
    assert "return network_distributed_host_allows_shield_look();" in allowed
    assert "return opence_wire_shield_look.allowed;" in allowed
    distributed = read("port/linux/game/network_distributed.c")
    host = function(distributed, "network_distributed_host_allows_shield_look")
    assert "network_coop_active()" in host and 'config_boolean("network.allow_shield_look")' in host
    # (113 only to the machines that joined with the lobby bit: OpenCE 46's and ours)
    send = function(distributed, "distributed_send_shield_look_to")
    assert "if (!opence_wire_host_machine_reads_shield_look(machine_index))\n\t\treturn;" in send
    reads = function(wire, "opence_wire_host_machine_reads_shield_look")
    assert "opence_wire_host_machine_features(machine_index) & HALO_PORT_JOIN_LOBBY" in reads
    assert "network_rules_shield_look_write(" in send
    # (told when a client has loaded, on a change, and from a new game)
    assert "distributed_tell_shield_look(machine_index);" in distributed
    assert "distributed_tell_shield_look(NONE);" in distributed
    assert "distributed_shield_look_sent = NONE;" in distributed
    server = read("port/common/server/host/server_config.c")
    assert '{ "allow_shield_look", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_ALLOW_SHIELD_LOOK",' in server
    assert "network_distributed_set_shield_look_allowed(allowed);" in read("port/common/server/host/dedicated.c")


def test_only_the_stock_player_shield_and_only_drawing():
    apply = function(LOOK, "shield_look_apply")
    assert "_object_type_biped" in apply and "unit->unit.player_index == NONE" in apply
    assert "shield_stock(unit->definition_index, plasma)" in apply
    # (a copy of the shader for the frame: the map's tag is never changed)
    assert "plasma = rasterizer_memory_alloc(plasma, sizeof(*plasma));" in apply
    assert apply.index("rasterizer_memory_alloc") < apply.index("plasma->offset_amount")
    # (nothing drawn under camouflage or for the dead)
    assert "unit->unit.active_camouflage > 0.f" in apply and "_object_dead_bit" in apply
    # (the arcs pick their nodes without the game's random numbers)
    assert "random_range" not in ARCS and "global_random" not in ARCS
    # (the noise is read into the game's heap and let go there)
    noise = function(LOOK, "shield_stock_noise")
    assert "debug_malloc(" in noise and "debug_free(pixels" in noise
    assert "calloc(" not in noise and "free(pixels)" not in noise.replace("debug_free(pixels", "")


def test_the_arcs_sheet_is_a_group_in_the_games_memory():
    prepare = function(ARCS, "shield_arcs_prepare")
    for address in ("sequence.sprites.address = xbox_address(", "group.sequences.address = xbox_address(",
                    "group.bitmaps.address = xbox_address(bitmap)"):
        assert address in prepare
    sprite = read("source/render/render_sprite.c")
    assert "build_sprite_from_bitmap_group(bitmap_group_get(data->bitmap_group_index), data" in \
        function(sprite, "build_sprite")


def test_hooks():
    objects = read("source/render/render_objects.c")
    assert "shield_look_apply(object_index, definition->object.model.index," in objects
    assert "shield_look_update();" in read("source/render/render.c")
    lights = read("source/objects/object_lights.c")
    assert lights.count("shield_look_reset();") == 3
