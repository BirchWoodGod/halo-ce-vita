"""Halo 2 and Halo 3 modes' tags by name (port/linux/game/halo2/h2_tag_map.c):
the messages that name tags carry each tag's key (its group and name) on the
wire, turned into this machine's index as they come in, so that a Halo 2
player on the Xbox's files plays with one on MCC's. A join across the sets
is let through on a measured map alone, and the host's digest of its level's
play comes with its build stamp. MCC's multiplayer tags take the Xbox's words
where they change play (h2_xbox_tags.c).

These read the source, and work the key's hash in Python as the C does.
tools/h2_loopback_match.py --client-h2-maps XBOX,MCC plays it."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
TAG_MAP = GAME / "halo2" / "h2_tag_map.c"
DISTRIBUTED = GAME / "network_distributed.c"
HEADER = GAME / "network_distributed.h"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def function(text, start):
    body = text[text.index(start):]
    return body[:body.index("\n}\n")]


def key(group, name):
    """h2_tag_map_hash: FNV-1a over the group's four characters, then the name in lower case"""
    value = 2166136261
    for byte in group.encode("ascii") + name.lower().encode("latin-1"):
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return 1 if value in (0, 0xFFFFFFFF) else value


def test_the_key_is_the_group_and_the_name_in_lower_case():
    hash_text = function(read(TAG_MAP), "static unsigned long h2_tag_map_hash(")
    assert "2166136261UL" in hash_text and "16777619UL" in hash_text and "tolower(" in hash_text
    assert key("weap", "h2\\weapons\\battle_rifle") == key("weap", "H2\\Weapons\\Battle_Rifle")
    assert key("weap", "h2\\weapons\\battle_rifle") != key("eqip", "h2\\weapons\\battle_rifle")


def test_every_send_and_the_handler_turn_the_tags():
    text = read(DISTRIBUTED)
    assert text.count("HALO2(message = h2_tag_map_out(message, size);) WIRE_MESSAGE_OUT(message, size);") == 3
    handle = function(text, "static void distributed_handle_message(")
    assert "message = (word const *)h2_tag_map_in(message, size);" in handle
    # (before the message is read, and a batch's messages each as it is handled)
    assert handle.index("h2_tag_map_in(") < handle.index("csmemcpy(&header, message, sizeof(header));")


def test_the_kinds_that_name_tags_are_listed_and_their_offsets_checked():
    kinds = read(TAG_MAP)
    for kind in ("object_changes", "damage_events", "hit_reports", "pickups", "props_states", "actor_states"):
        assert f"_distributed_message_{kind}," in kinds
    offsets = dict(re.findall(r"(H2_TAG_MAP_[A-Z_]+) = (\d+),", read(HEADER)))
    assert offsets["H2_TAG_MAP_OBJECT_CHANGE_DEFINITION"] == "8"
    for path, name in ((GAME / "network_objects.c", "H2_TAG_MAP_OBJECT_CHANGE_DEFINITION"),
                       (GAME / "network_damage.c", "H2_TAG_MAP_DAMAGE_EVENT_DEFINITION"),
                       (GAME / "network_damage.c", "H2_TAG_MAP_HIT_REPORT_DEFINITION"),
                       (DISTRIBUTED, "H2_TAG_MAP_PICKUP_DEFINITION"),
                       (GAME / "halo2" / "ragdolls_props.c", "H2_TAG_MAP_PROPS_STATE_DEFINITION"),
                       (GAME / "network_actors.c", "H2_TAG_MAP_ACTOR_STATE_SPEECH")):
        assert f"== {name}" in read(path), (path.name, name)


def test_none_stays_none_and_an_unknown_key_is_none():
    turn = function(read(TAG_MAP), "static void const *h2_tag_map_turn(")
    assert "if (value == 0xFFFFFFFFUL)\n\t\t\t\tcontinue;" in turn
    assert "if (index == NONE)" in turn and "h2_tag_map.unknown++" in turn
    assert "!h2_net_kinds_on()" in turn


def test_the_stamp_was_raised_and_carries_the_digest():
    stamp = read(GAME / "halo2" / "h2_net_stamp.c")
    assert int(re.search(r"#define H2_NET_BUILD_STAMP (\d+)", stamp).group(1)) >= 3
    send = function(stamp, "void h2_net_stamp_send(long machine_index)")
    assert "h2_tag_map_digest()" in send and "message.entry[7]" in send
    handle = function(stamp, "void h2_net_stamp_handle(")
    assert "h2_tag_map_other_set()" in handle and "plays differently from your files" in handle


def test_a_join_across_sets_is_for_measured_maps_alone():
    mode = function(read(GAME / "halo2_mode.c"), "static boolean identity_refused(")
    assert "h2_tag_map_set_other_set(FALSE);" in mode
    assert "delta_content_other_set_playable(title, version, mine, name)" in mode
    content = read(ROOT / "port" / "linux" / "src" / "delta_services" / "delta_content.c")
    measured = re.search(r"delta_content_halo2_measured\[\] =\s*\{(.*?)\};", content, re.S).group(1)
    names = re.findall(r'"([a-z_]+)"', measured)
    assert sorted(names) == sorted(["ascension", "beavercreek", "burial_mounds", "coagulation", "colossus", "cyclotron",
                                    "foundation", "headlong", "lockout", "midship", "waterworks", "zanzibar",
                                    # (the Xbox's map packs')
                                    "backwash", "containment", "deltatap", "derelict", "dune", "elongation", "gemini",
                                    "highplains", "triplicate", "turf", "warlock"])
    # (the maps only MCC has: Uplift and District)
    assert "needle" not in names and "street_sweeper" not in names
    measured = re.search(r"delta_content_halo3_measured\[\] =\s*\{(.*?)\};", content, re.S).group(1)
    names = re.findall(r'"([a-z_]+)"', measured)
    # (seven of the eleven on the Xbox 360's disc: The Pit, Sandtrap, Snowbound and Last Resort make their
    # instanced pieces in another order on each set; the downloadable maps have no 360 files to measure)
    assert sorted(names) == sorted(["chill", "construct", "deadlock", "guardian", "isolation", "riverworld", "salvation"])


def test_mcc_relic_takes_the_xboxs_teleporter_entrances():
    rules = read(GAME / "halo2" / "h2_rules.c")
    places = function(rules, "static void h2_rules_xbox_places(")
    assert "h2_cache_is_mcc(cache)" in places and "h2_cache_is_workshop(cache)" in places and "HALO_H2_MCC_FLAGS" in places
    assert '"scenarios\\\\multi\\\\dune\\\\dune", _netgame_flag_teleporter_source' in rules
    assert "h2_rules_xbox_places(cache, map_name);" in function(rules, "void h2_rules_map_loaded(")



def test_halo3_made_objects_are_keyed_by_their_shape():
    """Halo 3's level makers number the instanced objects they make in the order they meet them, which differs
    between the 360's and MCC's files, so those are keyed by their bounds, collision and graph, not their number"""
    text = read(TAG_MAP)
    key = function(text, "static unsigned long h3_tag_map_made_object_key(")
    assert "halo2_mode_game() != 3" in key and "h3\\\\instances\\\\object " in key
    assert "bounding_radius" in key and "pathfinding_box" in key and "animations.count" in key
    make = function(text, "static boolean h2_tag_map_make(void)")
    assert make.index("h3_tag_map_made_object_key(") < make.index("key = h2_tag_map_hash(tag_get_group_tag(tag_index)")


def test_halo3_digest_takes_its_placements_weapons_and_globals():
    text = read(TAG_MAP)
    digest = function(text, "unsigned long h2_tag_map_digest(void)")
    # (Halo 2's digest is as it was: Halo 3 adds its own parts after it)
    assert "if (halo2_mode_game() == 3)\n\t\th3_tag_map_digest_more(&context, scenario);" in digest
    more = function(text, "static void h3_tag_map_digest_more(")
    for block in ("scenery", "vehicles", "equipment", "weapons", "machines"):
        assert f"&scenario->{block}," in more
    assert "h3_tag_map_level_weapons(scenario, weapons)" in more and "player_information" in more and "grenades" in more


def test_mcc_takes_the_xboxs_words_that_change_play():
    tags = read(GAME / "halo2" / "h2_xbox_tags.c")
    apply = function(tags, "H2_ALIGN void h2_xbox_flags_apply(")
    assert "h2_cache_is_mcc(cache)" in apply and "HALO_H2_MCC_FLAGS" in apply
    assert '"objects\\\\weapons\\\\multiplayer\\\\ball\\\\ball", 0x12C, 1UL << 7' in tags
    assert "1UL << 14" in tags and "1UL << 25" in apply
    assert "active_camouflage\\\\active_camouflage" in apply
    cache = read(GAME / "halo2" / "h2_cache.c")
    assert cache.count("h2_xbox_values_apply(cache);\n\th2_xbox_flags_apply(cache);") == 2


def test_an_animation_goes_by_name():
    """The two sets' player graphs differ (MCC's spartan has 605 animations, the Xbox's 570), so a damage
    animation's and an actor's custom animation's index goes as its name's key, the graph's keys all different"""
    text = read(TAG_MAP)
    table = re.search(r"h2_tag_map_animations\[\] =\s*\{(.*?)\};", text, re.S).group(1)
    assert "_distributed_message_damage_animations, H2_TAG_MAP_DAMAGE_ANIMATION_UNIT" in table
    assert "_distributed_message_actor_states, H2_TAG_MAP_NO_FIELD, H2_TAG_MAP_ACTOR_STATE_GRAPH" in table
    keys = function(text, "static boolean h2_tag_map_animation_keys(")
    assert "seen[key]" in keys and "'#'" in keys
    turn = function(text, "static void const *h2_tag_map_turn(")
    # out: the animation before its graph is turned; in: after
    assert turn.index("if (out && animation_kind != NONE)") < turn.index("for (field = 0;")
    assert turn.index("if (!out && animation_kind != NONE)") > turn.index("h2_tag_map.turned++;")
    assert "== H2_TAG_MAP_DAMAGE_ANIMATION ?" in read(GAME / "network_objects.c")
    assert "== H2_TAG_MAP_ACTOR_STATE_ANIMATION ?" in read(GAME / "network_actors.c")


def test_places_are_digested_rounded():
    digest = function(read(TAG_MAP), "unsigned long h2_tag_map_digest(void)")
    for place in ("&start->position.x, 3", "&flag->position.x, 3", "&equipment->position.x, 3", "&flag->facing, 1"):
        assert f"h2_tag_map_digest_place(&context, {place});" in digest
    assert "* 64.0 + 0.5" in function(read(TAG_MAP), "static void h2_tag_map_digest_place(")
