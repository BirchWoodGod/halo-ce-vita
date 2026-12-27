"""tools/sdl-patches: our changes to SDL3's source (tools/linux_sysroot.py
applies them once SDL is unpacked). Each is a git patch of SDL's tree, and
each is in the stamp, so a changed one unpacks SDL again. The Steam Deck's:
the controller's watchdog fed from a thread of its own, never from the
event pump (the stall with Steam Input off), and the pump only tries the
lock the thread holds."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools import linux_sysroot  # noqa: E402


def test_each_patch_is_a_git_patch_of_sdl():
    patches = linux_sysroot.sdl_patches()
    assert patches, "no SDL patches"
    for name, text in patches:
        assert name.endswith(".patch")
        assert text.startswith(b"diff --git a/src/"), name
        assert b"\r\n" not in text


def test_the_patches_are_in_the_stamp():
    stamp = linux_sysroot.stamp_text()
    for name, _ in linux_sysroot.sdl_patches():
        assert name in stamp


def test_the_deck_watchdog_is_fed_off_the_pump():
    text = dict(linux_sysroot.sdl_patches())["0001-steamdeck-watchdog-thread.patch"].decode()
    added = "\n".join(line[1:] for line in text.splitlines() if line.startswith("+") and not line.startswith("+++"))
    assert "SDL_CreateThread(HIDAPI_DriverSteamDeck_WatchdogThread" in added
    # (the pump never waits for the thread: it tries the lock, and skips)
    assert "SDL_TryLockMutex(ctx->lock)" in added
    assert "HIDAPI_DriverSteamDeck_StopWatchdog(ctx)" in added
