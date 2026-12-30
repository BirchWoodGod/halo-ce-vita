"""A vehicle the host says is dead shows its wreck on a client too.

The client kills its copy with an instant kill (unit_kill_no_statistics,
then object_damage_update deals the falling damage outright). That depletes
the body at once, so object_damage_body never reaches its loop over the
regions that die with the object, and their "~damaged" permutations stay
off: a destroyed Banshee or Ghost exploded on the client but kept its
intact model. The client now destroys those regions itself right after the
kill (damage.c's damage_replay_dying_regions), unless the vehicle is gone.

The source is read for the order of the calls; no game assets."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OBJECTS = (ROOT / "port/linux/game/network_objects.c").read_text(encoding="latin-1")
DAMAGE = (ROOT / "source/objects/damage.c").read_text(encoding="latin-1")
DAMAGE_H = (ROOT / "source/objects/damage.h").read_text(encoding="latin-1")


def body(text, start, end):
    at = text.index(start)
    return text[at:text.index(end, at)]


def test_the_client_destroys_the_dying_regions_after_the_kill():
    dead = body(OBJECTS, "static void distributed_client_dead_vehicle(", "\n}\n")
    kill = dead.index("unit_kill_no_statistics(object_index);")
    update = dead.index("object_damage_update(object_index);")
    regions = dead.index("damage_replay_dying_regions(object_index);")
    assert kill < update < regions
    # (only while the copy is still a vehicle: a tag can destroy it outright)
    assert "object_try_and_get_and_verify_type(object_index, _object_mask_vehicle)" in dead[update:regions]


def test_the_replay_destroys_only_dying_regions_of_a_dead_object():
    replay = body(DAMAGE, "void damage_replay_dying_regions(", "\n}\n")
    assert "collision_model_index == NONE" in replay
    assert "!TEST_FLAG(object->object.damage_flags, _object_dead_bit)" in replay
    assert "MIN(damage_resistance->regions.count, MAXIMUM_REGIONS_PER_OBJECT)" in replay
    assert "TEST_FLAG(region->flags, _object_region_dies_when_object_dies_bit)" in replay
    assert "object_destroy_region(object_index, region_index);" in replay
    assert "void damage_replay_dying_regions(long object_index);" in DAMAGE_H


def test_the_original_loop_is_the_one_replayed():
    # object_damage_body's own loop, which an instant kill skips
    damage_body = body(DAMAGE, "static void object_damage_body(", "\n}\n")
    assert "_object_region_dies_when_object_dies_bit" in damage_body
    assert "object_destroy_region(object_index, dying_region_index);" in damage_body
