#!/usr/bin/env python3
"""Makes and signs the list of files of a Warthog Vita update.

The Vita app's updater (port/vita/update/vita_update_core.c) installs an
update only from a list, warthog-vita-update.json, whose signature
(warthog-vita-update.json.sig: Ed25519 over the list's exact bytes, 128 hex
digits and a line feed) is by a key the app is built with
(port/vita/include/halo_port_update_keys.h). The list names each file of the
update, its size and its SHA-256. docs/vita-updater.md has the whole format
and the steps of a release.

    vita_update_sign.py keygen KEY.pem
        makes a new private key (never inside a repository) and prints its
        public half
    vita_update_sign.py public KEY.pem
        prints the key's public half, as the lines halo_port_update_keys.h has
    vita_update_sign.py make --key KEY.pem --out DIR --app WRTV00001 --build 13
            --version "0.9.3 (build 13)" [--channel stable|beta|nightly] [--tag TAG]
            [--minimum-updater 1] [--save-format N] eboot.bin [shaders.pak ...]
        writes into DIR what the release's assets are: each file under its
        asset name, the list and the list's signature. The release's tag is
        vita-b<build> for stable, vita-b<build>-beta or vita-b<build>-nightly
        (the app reads a release's channel and build from its tag).
        --save-format N: the version writes saves of format N; the app copies
        the saves folder before it starts a version whose N is higher than
        the running one's. A file is given as PATH,
        or as NAME=PATH when the app's name for it is not the path's last part
    vita_update_sign.py make --key KEY.pem --out DIR --package build/vita/package.json
            [--channel stable|beta|nightly] [--tag TAG] [--minimum-updater 1]
        the same, of a build as it describes itself (port/vita/build.py writes
        package.json when the build is configured): its title ID, build
        number, version, save format and every file an update holds -
        eboot.bin, the other games' programs (halo2.bin, halo3.bin) and
        shaders.pak - so that none of them is typed a second time
    vita_update_sign.py verify --public HEX DIR
        checks DIR's list against the key and every file against the list

It uses the openssl command (OpenSSL 3 or later, or the one $OPENSSL names)
for Ed25519, so nothing beyond Python's own library is needed. The key's path
is always an argument: nothing here reads a key from anywhere else.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

LIST_NAME = "warthog-vita-update.json"
LIST_FORMAT = "warthog-vita-update 1"
PROGRAM = "eboot.bin"
NAME = re.compile(r"^[A-Za-z0-9_-][A-Za-z0-9._-]{0,38}$")
WORD = re.compile(r"^[A-Za-z0-9._+-]{1,60}$")
VERSION = re.compile(r"^[A-Za-z0-9 ._+()-]{1,47}$")
APP = re.compile(r"^[A-Z]{4}[0-9]{5}$")
# (an Ed25519 public key's DER: this prefix, then its 32 bytes)
ED25519_SPKI_PREFIX = bytes.fromhex("302a300506032b6570032100")


def openssl() -> str:
    return os.environ.get("OPENSSL", "openssl")


def run(arguments, **kwargs) -> bytes:
    return subprocess.run([openssl(), *arguments], check=True, capture_output=True, **kwargs).stdout


def in_repository(path: Path) -> bool:
    folder = path.resolve().parent
    return any((parent / ".git").exists() for parent in [folder, *folder.parents])


def public_bytes(key: Path) -> bytes:
    der = run(["pkey", "-in", str(key), "-pubout", "-outform", "DER"])
    if len(der) != len(ED25519_SPKI_PREFIX) + 32 or not der.startswith(ED25519_SPKI_PREFIX):
        raise SystemExit(f"{key} is not an Ed25519 key")
    return der[-32:]


def public_lines(raw: bytes) -> str:
    rows = [", ".join(f"0x{byte:02x}" for byte in raw[start:start + 16]) + "," for start in (0, 16)]
    return "\t{\n" + "".join(f"\t\t{row}\n" for row in rows) + "\t},"


def sign_bytes(key: Path, data: bytes, scratch: Path) -> bytes:
    """data's Ed25519 signature; the two files openssl needs are made in scratch and removed"""
    text = scratch / ".sign-message"
    signature = scratch / ".sign-signature"
    try:
        text.write_bytes(data)
        run(["pkeyutl", "-sign", "-inkey", str(key), "-rawin", "-in", str(text), "-out", str(signature)])
        raw = signature.read_bytes()
    finally:
        text.unlink(missing_ok=True)
        signature.unlink(missing_ok=True)
    if len(raw) != 64:
        raise SystemExit(f"openssl gave a {len(raw)}-byte signature")
    return raw


def check_signature(public: bytes, data: bytes, signature: bytes, scratch: Path) -> bool:
    key = scratch / ".verify-public.der"
    text = scratch / ".verify-message"
    sig = scratch / ".verify-signature"
    try:
        key.write_bytes(ED25519_SPKI_PREFIX + public)
        text.write_bytes(data)
        sig.write_bytes(signature)
        done = subprocess.run([openssl(), "pkeyutl", "-verify", "-pubin", "-inkey", str(key), "-keyform", "DER",
                               "-rawin", "-in", str(text), "-sigfile", str(sig)], capture_output=True)
    finally:
        for path in (key, text, sig):
            path.unlink(missing_ok=True)
    return done.returncode == 0


def keygen(key: Path) -> int:
    if key.exists():
        raise SystemExit(f"{key} exists: a key is never written over")
    if in_repository(key):
        raise SystemExit(f"{key} is inside a repository: keep the private key somewhere that is never committed")
    run(["genpkey", "-algorithm", "ed25519", "-out", str(key)])
    os.chmod(key, 0o600)
    print(f"made {key}: keep it private, and keep a copy somewhere safe.")
    return public(key)


def public(key: Path) -> int:
    raw = public_bytes(key)
    print("the public half, for port/vita/include/halo_port_update_keys.h (the release key's lines):")
    print(public_lines(raw))
    print(f"as hex (vita_update_sign.py verify --public): {raw.hex()}")
    return 0


def asset_name(build: int, name: str) -> str:
    return f"warthog-vita-b{build}-{name}"


def package_read(arguments) -> None:
    """--package: the build's own description in place of --app, --build, --version, --save-format and the files"""
    described = json.loads(Path(arguments.package).read_text(encoding="utf-8"))
    for given in ("app", "build", "version"):
        if getattr(arguments, given) is not None:
            raise SystemExit(f"--{given} is the package's: not with --package")
    if arguments.files or arguments.save_format:
        raise SystemExit("the files and the save format are the package's: not with --package")
    arguments.app = described["app"]
    arguments.build = int(described["build"])
    arguments.version = described["version"]
    arguments.save_format = int(described.get("save_format", 0))
    # (the paths are from where the build was configured: the folder build/ is in)
    root = Path(arguments.package).resolve().parent
    while root != root.parent and not all((root / path).is_file() for path in described["files"].values()):
        root = root.parent
    arguments.files = [f"{name}={root / path}" for name, path in described["files"].items()]


def make(arguments) -> int:
    out = Path(arguments.out)
    if arguments.package:
        package_read(arguments)
    elif arguments.app is None or arguments.build is None or arguments.version is None or not arguments.files:
        raise SystemExit("make needs --package, or --app, --build, --version and the files")
    if not APP.match(arguments.app):
        raise SystemExit(f"not a title ID: {arguments.app!r}")
    if not VERSION.match(arguments.version):
        raise SystemExit(f"not a version the Vita shows: {arguments.version!r}")
    tag = arguments.tag or f"vita-b{arguments.build}" + ("" if arguments.channel == "stable" else f"-{arguments.channel}")
    if not WORD.match(tag):
        raise SystemExit(f"not a tag: {tag!r}")
    if not re.match(rf"^.*b{arguments.build}{'' if arguments.channel == 'stable' else '-' + arguments.channel}$", tag) or \
            (arguments.channel == "stable" and tag.endswith(("-beta", "-nightly"))):
        raise SystemExit(f"the tag {tag!r} does not say build {arguments.build} on the {arguments.channel} channel")
    if arguments.build < 1 or arguments.minimum_updater < 1:
        raise SystemExit("the build and the minimum updater are 1 or more")
    files = []
    for given in arguments.files:
        name, _, path = given.rpartition("=")
        path = Path(path)
        name = name or path.name
        if not NAME.match(name):
            raise SystemExit(f"not a file name the updater takes: {name!r}")
        if any(name == other for other, _ in files):
            raise SystemExit(f"{name} is given twice")
        if not path.is_file() or not path.stat().st_size:
            raise SystemExit(f"{path} is not a file with something in it")
        files.append((name, path))
    if not any(name == PROGRAM for name, _ in files):
        raise SystemExit(f"an update needs the program, {PROGRAM}")
    public_bytes(arguments.key)
    out.mkdir(parents=True, exist_ok=True)
    listed = []
    for name, path in files:
        asset = asset_name(arguments.build, name)
        data = path.read_bytes()
        if (out / asset).resolve() != path.resolve():
            shutil.copyfile(path, out / asset)
        listed.append({"name": name, "asset": asset, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
    fields = {"format": LIST_FORMAT, "app": arguments.app, "channel": arguments.channel,
              "version": arguments.version, "build": arguments.build, "tag": tag,
              "minimum_updater": arguments.minimum_updater}
    if arguments.save_format:
        fields["save_format"] = arguments.save_format
    text = (json.dumps({**fields, "files": listed}, indent=2) + "\n").encode()
    signature = sign_bytes(arguments.key, text, out)
    (out / LIST_NAME).write_bytes(text)
    (out / (LIST_NAME + ".sig")).write_text(signature.hex() + "\n")
    print(f"{out}: {LIST_NAME}, {LIST_NAME}.sig and {len(listed)} file(s) for release {tag}"
          f"{'' if arguments.channel == 'stable' else ' (publish it as a prerelease)'}:")
    for entry in listed:
        print(f"  {entry['asset']}  {entry['size']} bytes  sha256 {entry['sha256']}")
    return 0


def verify(arguments) -> int:
    folder = Path(arguments.folder)
    try:
        public = bytes.fromhex(arguments.public)
    except ValueError:
        public = b""
    if len(public) != 32:
        raise SystemExit("--public is the key's 64 hex digits")
    text = (folder / LIST_NAME).read_bytes()
    try:
        signature = bytes.fromhex((folder / (LIST_NAME + ".sig")).read_text().strip())
    except ValueError:
        signature = b""
    if len(signature) != 64 or not check_signature(public, text, signature, folder):
        print("the list's signature is NOT this key's")
        return 1
    failed = 0
    for entry in json.loads(text)["files"]:
        data = (folder / entry["asset"]).read_bytes() if (folder / entry["asset"]).is_file() else None
        good = data is not None and len(data) == entry["size"] and hashlib.sha256(data).hexdigest() == entry["sha256"]
        print(f"  {entry['asset']}: {'ok' if good else 'DOES NOT MATCH'}")
        failed += not good
    print("signed by this key" + ("" if not failed else f", {failed} file(s) do not match"))
    return 1 if failed else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    for name in ("keygen", "public"):
        commands.add_parser(name).add_argument("key", type=Path)
    making = commands.add_parser("make")
    making.add_argument("--key", type=Path, required=True)
    making.add_argument("--out", required=True)
    making.add_argument("--package")
    making.add_argument("--app")
    making.add_argument("--build", type=int)
    making.add_argument("--version")
    making.add_argument("--tag")
    making.add_argument("--channel", choices=("stable", "beta", "nightly"), default="stable")
    making.add_argument("--minimum-updater", type=int, default=1)
    making.add_argument("--save-format", type=int, default=0)
    making.add_argument("files", nargs="*")
    checking = commands.add_parser("verify")
    checking.add_argument("--public", required=True)
    checking.add_argument("folder")
    arguments = parser.parse_args()
    if arguments.command == "keygen":
        return keygen(arguments.key)
    if arguments.command == "public":
        return public(arguments.key)
    if arguments.command == "make":
        return make(arguments)
    return verify(arguments)


if __name__ == "__main__":
    sys.exit(main())
