"""The game's printf-style calls (console_printf, error, platform_log,
terminal_printf) are given a literal format: text that may hold a map's or
another machine's words (a name, a line) goes in as an argument, "%s", never
as the format itself, which would read its % as directions."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CALL = re.compile(r"\b(console_printf|terminal_printf|platform_log|error)\(\s*(?:(?:TRUE|FALSE|_error_\w+|\w+)\s*,\s*)?"
                  r"([A-Za-z_][\w.\->]*(?:\[[^\]]*\])?)\s*\)\s*;")


def test_no_format_from_a_variable():
    found = []
    for folder in ("source", "port/linux", "port/common"):
        for path in (ROOT / folder).rglob("*.c"):
            if "third_party" in path.parts:
                continue
            text = path.read_text(encoding="latin-1")
            for match in CALL.finditer(text):
                # (error's and console_printf's first argument alone, a format named by a variable)
                if match.group(2) in ("TRUE", "FALSE", "__VA_ARGS__") or match.group(2).startswith("_error_"):
                    continue
                line = text.count("\n", 0, match.start()) + 1
                found.append(f"{path.relative_to(ROOT)}:{line}: {match.group(0)}")
    assert not found, "a format from a variable:\n" + "\n".join(found)
