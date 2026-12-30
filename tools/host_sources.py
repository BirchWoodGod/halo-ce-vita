"""The game's hosting code (port/common/server/host, its headers still in
port/linux/host): the dedicated server's
director, which every build with the game browser compiles (a listen host
runs it too), and beside it the units only the dedicated server links (its
headless platform, Custom Edition 1.0.10's join wire and the GameSpy-style
listing; tools/server_build.py). Which is which is the module manifest's
(tools/modules.txt): the director set and the server-host set."""

from pathlib import Path
from typing import List

from .modules import manifest

HOST_DIR = Path("port/linux/host")
# (its units: port/common/server/host)
HOST_UNITS_DIR = Path("port/common/server/host")

# the units only the dedicated server links (tools/server_build.py,
# tools/windows_build.py's server-windows64): the manifest's server-host set
SERVER_ONLY_SOURCES = frozenset(path.name for path in manifest().units("server-host"))


def director_sources(root: Path = Path(".")) -> List[Path]:
    """the director's units (the manifest's director set), under root"""
    return manifest(root).units("director")
