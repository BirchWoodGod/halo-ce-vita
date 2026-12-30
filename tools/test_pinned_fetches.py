"""What the workflows and the build tools fetch from others is named by
what cannot change under it: an action by its commit (a tag or a branch can
be moved to other code, and the job that uses it may hold a token), a
cloned library by its commit.

GitHub's own actions (actions/*) and this repository's (./) are left to
their tags."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
USES = re.compile(r"^\s*(?:-\s*)?uses:\s*([^\s#]+)", re.M)
ANDROID = (ROOT / "tools/android_build.py").read_text(encoding="utf-8")


def workflow_files():
    github = ROOT / ".github"
    return sorted(list(github.glob("workflows/*.yml")) + list(github.glob("actions/*/action.yml")))


def test_other_peoples_actions_are_named_by_commit():
    assert workflow_files()
    seen = 0
    for path in workflow_files():
        for used in USES.findall(path.read_text(encoding="utf-8")):
            if used.startswith(("./", "actions/")) or used.startswith("ChupathingyCE/"):
                continue
            seen += 1
            assert re.fullmatch(r"[\w.-]+/[\w./-]+@[0-9a-f]{40}", used), f"{path.name}: {used}"
    assert seen


def test_glslang_is_checked_against_its_commit():
    commit = re.search(r'^GLSLANG_COMMIT = "([0-9a-f]{40})"$', ANDROID, re.M)
    assert commit
    clone = ANDROID.index('"--branch", GLSLANG_TAG, GLSLANG_URL')
    check = ANDROID.index("if fetched != GLSLANG_COMMIT:", clone)
    # (a clone that is not the pinned commit is removed and the configure stops)
    refused = ANDROID[check:check + 400]
    assert "shutil.rmtree(GLSLANG_DIR" in refused and "sys.exit(" in refused


def test_libadrenotools_is_fetched_by_commit():
    assert re.search(r'^ADRENOTOOLS_COMMIT = "[0-9a-f]{40}"$', ANDROID, re.M)
    assert '"checkout", "-q", ADRENOTOOLS_COMMIT' in ANDROID
