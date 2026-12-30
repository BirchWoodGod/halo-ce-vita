"""Halo 2 mode: the sound classes and the sound mix are the tags the globals
name (Halo 2's globals, its sound globals block at +0xC0: the classes'
reference at +0, the mix's at +0x10), the classic one of MCC's two classes
tags, as this engine plays MCC's classic sounds; the whole mix is read."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOUND = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_sound.c").read_text(encoding="utf-8")


def body(name):
    at = SOUND.index("\nstatic void " + name + "(")
    return SOUND[at:SOUND.index("\n}\n", at)]


def test_both_readers_take_the_globals_tag_first():
    assert "GLOBALS_SOUND_GLOBALS = 0xC0" in SOUND
    assert "sound_globals_reference(caches, SOUND_GLOBALS_CLASSES, 'sncl'" in body("sound_classes_read")
    assert "sound_globals_reference(caches, SOUND_GLOBALS_MIX, 'snmx'" in body("sound_mix_read")


def test_the_name_is_the_fallback():
    assert 'named != NONE || !strcmp(h2_cache_tag_name(caches->cache[c], i), "sound\\\\sound_classes")' in body("sound_classes_read")
    assert 'named != NONE || !strcmp(h2_cache_tag_name(caches->cache[c], i), "sound\\\\sound_mix")' in body("sound_mix_read")
    assert 'setting("HALO_H2_SOUND_GLOBALS_REFERENCE", 1)' in SOUND


def test_mcc_remastered_tag_gives_way_to_its_classic_twin():
    assert '"sound_remastered\\\\", 17' in SOUND
    assert 'snprintf(classic, sizeof(classic), "sound\\\\%s"' in SOUND


def test_the_whole_mix_is_read():
    assert "SOUND_MIX_BYTES = 0x58" in SOUND
    assert "SOUND_MIX_STEREO_TO_3D = 0x2C / 4" in SOUND
    assert SOUND.count('"stereo to 3D"') == 1
