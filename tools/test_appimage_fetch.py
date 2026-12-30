"""tools/linux_appimage.py downloads two files: appimagetool, which it runs,
and the runtime that becomes the start of every AppImage it makes. Both
came from releases that are rebuilt in place (the tool downloaded the
runtime itself). Each is now a fixed release's file, used only when its
SHA-256 is the one written in the script.

The download is run here against files on this machine."""
import hashlib
import re
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools import linux_appimage  # noqa: E402

SCRIPT = (ROOT / "tools/linux_appimage.py").read_text(encoding="utf-8")


def test_a_fixed_release_of_each_with_its_digest():
    for name in ("APPIMAGETOOL", "RUNTIME"):
        url = getattr(linux_appimage, name + "_URL")
        assert "/continuous/" not in url and "/latest/" not in url
        assert re.search(r"/releases/download/[0-9][0-9.]*/", url), url
        assert re.fullmatch(r"[0-9a-f]{64}", getattr(linux_appimage, name + "_SHA256"))


def test_the_tool_is_given_the_runtime():
    assert '"--runtime-file",' in SCRIPT
    assert "fetched(RUNTIME_URL, RUNTIME_SHA256, WORK)" in SCRIPT
    assert "fetched(APPIMAGETOOL_URL, APPIMAGETOOL_SHA256, WORK)" in SCRIPT


def test_only_the_pinned_file_is_kept(tmp_path):
    source = tmp_path / "source"
    source.mkdir()
    folder = tmp_path / "build"
    folder.mkdir()
    (source / "tool").write_bytes(b"the release's file")
    url = (source / "tool").as_uri()
    digest = hashlib.sha256(b"the release's file").hexdigest()

    # the right file: kept, and not fetched again
    target = linux_appimage.fetched(url, digest, folder)
    assert target == folder / "tool" and target.read_bytes() == b"the release's file"
    (source / "tool").write_bytes(b"changed where it is served")
    assert linux_appimage.fetched(url, digest, folder).read_bytes() == b"the release's file"

    # another file at the same address: refused, nothing of it left
    target.unlink()
    with pytest.raises(SystemExit) as stopped:
        linux_appimage.fetched(url, digest, folder)
    assert "not the file pinned" in str(stopped.value)
    assert list(folder.iterdir()) == []

    # a file already there that is not the pinned one is replaced
    (folder / "tool").write_bytes(b"left by an older build")
    (source / "tool").write_bytes(b"the release's file")
    assert linux_appimage.fetched(url, digest, folder).read_bytes() == b"the release's file"
    assert sorted(path.name for path in folder.iterdir()) == ["tool"]
