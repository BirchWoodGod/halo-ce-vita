#!/usr/bin/env python3
"""A local stand-in for the GitHub Releases API and its downloads, for the Vita updater's tests.

    feed.py DIR [PORT]      serves on 127.0.0.1 only (default port 8930)

DIR/releases.json: a list, newest first, of {"tag": "vita-b13", "prerelease": false, "draft": false, "dir": "b13"}
(dir: a folder in DIR whose files are the release's assets, as tools/vita_update_sign.py make writes them).
DIR/state.json (read at every request; all optional):
  "rate_limit": true          every API request answers 403 with x-ratelimit-remaining 0 (and "retry_after": N adds it)
  "status": 429 | 500 ...     every API request answers that
  "cut_after": N              a file download's answer is closed after N bytes of its body (the list and .sig are sent whole)
  "bad_hash": true            a file download has one byte changed
  "only": "halo3.bin"         cut_after and bad_hash are for the files whose asset name ends so, not for every file
  "bad_signature": true       the list's .sig has one digit changed
  "latest_prerelease": true   /releases/latest answers the newest release even when it is a prerelease
  "no_range": true            Range is ignored (the whole file, 200)
  "chunked": true             API answers are sent chunked
  "redirect": true            a download first answers 302 to /blob/..., as GitHub does to its file host
                              ("redirect": "https://host": to that address's /blob/..., for a TLS front before this)
  "down": true                every connection is closed without an answer
  "now": N                    the clock the rate limit's reset time is told by (seconds since 1970)
DIR/requests.log: one line per request (time, method, path, status, Range, If-None-Match).
"""
import hashlib
import json
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse, parse_qs

ROOT = Path(sys.argv[1]).resolve()
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 8930


def load(name, default):
    try:
        return json.loads((ROOT / name).read_text())
    except (OSError, ValueError):
        return default


def release_json(release, repo):
    folder = ROOT / release["dir"]
    assets = []
    for path in sorted(folder.iterdir()) if folder.is_dir() else []:
        if not path.is_file() or path.name.startswith("."):
            continue
        stat = path.stat()
        ident = int(hashlib.sha256(f"{release['tag']}/{path.name}/{stat.st_size}/{stat.st_mtime_ns}".encode()).hexdigest()[:12], 16)
        assets.append({"url": f"http://127.0.0.1:{PORT}/repos/{repo}/releases/assets/{ident}", "id": ident, "name": path.name,
                       "label": None, "uploader": {"login": "someone", "id": 1, "site_admin": False},
                       "content_type": "application/octet-stream", "state": "uploaded", "size": stat.st_size,
                       "download_count": 3, "created_at": "2026-12-28T10:00:00Z", "updated_at": "2026-12-28T10:00:00Z",
                       "browser_download_url": f"http://127.0.0.1:{PORT}/{repo}/releases/download/{release['tag']}/{path.name}"})
    return {"url": f"http://127.0.0.1:{PORT}/repos/{repo}/releases/1", "id": abs(hash(release["tag"])) % 10**9,
            "author": {"login": "someone", "id": 1, "type": "User", "site_admin": False},
            "node_id": "RE_x", "tag_name": release["tag"], "target_commitish": "main", "name": release.get("name", release["tag"]),
            "draft": bool(release.get("draft")), "prerelease": bool(release.get("prerelease")),
            "created_at": "2026-12-28T10:00:00Z", "published_at": "2026-12-28T10:00:00Z", "assets": assets,
            "tarball_url": None, "zipball_url": None,
            "body": release.get("body", "Notes with \"quotes\", a \\ backslash,\r\nlines and unicode \u00e9 {braces} [brackets]."),
            "reactions": {"total_count": 2, "+1": 2, "nested": {"deep": [1, 2.5e3, -4, True, None]}}}


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def note(self, status):
        with open(ROOT / "requests.log", "a") as log:
            log.write(f"{time.strftime('%H:%M:%S')} {self.command} {self.path} -> {status} range={self.headers.get('Range')} "
                      f"inm={self.headers.get('If-None-Match')} ua={self.headers.get('User-Agent')}\n")

    def answer(self, status, body=b"", headers=None, chunked=False, cut=None):
        self.note(status if cut is None else f"{status} cut@{cut}")
        self.send_response(status)
        for key, value in (headers or {}).items():
            self.send_header(key, value)
        self.send_header("Connection", "close")
        if chunked:
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for start in range(0, len(body), 700):
                piece = body[start:start + 700]
                self.wfile.write(f"{len(piece):x}\r\n".encode() + piece + b"\r\n")
            self.wfile.write(b"0\r\n\r\n")
        else:
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            if cut is not None:
                self.wfile.write(body[:cut])
                self.wfile.flush()
                self.close_connection = True
                return
            if self.command != "HEAD":
                self.wfile.write(body)
        self.close_connection = True

    def do_GET(self):
        state = load("state.json", {})
        releases = load("releases.json", [])
        url = urlparse(self.path)
        parts = [part for part in url.path.split("/") if part]
        if state.get("down"):
            self.note("down")
            self.connection.close()
            return
        limits = {"x-ratelimit-limit": "60", "x-ratelimit-remaining": "57", "x-ratelimit-reset": str(int(state.get("now", time.time())) + 1800)}
        if len(parts) >= 4 and parts[0] == "repos" and parts[3] == "releases":
            repo = f"{parts[1]}/{parts[2]}"
            if state.get("rate_limit"):
                limits["x-ratelimit-remaining"] = "0"
                if state.get("retry_after"):
                    limits["Retry-After"] = str(state["retry_after"])
                body = json.dumps({"message": "API rate limit exceeded for 127.0.0.1.", "documentation_url": "x"}).encode()
                return self.answer(403, body, {**limits, "Content-Type": "application/json"})
            if state.get("status"):
                return self.answer(int(state["status"]), b'{"message":"no"}', {"Content-Type": "application/json"})
            public = [release for release in releases if not release.get("draft")]
            if len(parts) == 5 and parts[4] == "latest":
                stable = public if state.get("latest_prerelease") else [r for r in public if not r.get("prerelease")]
                if not stable:
                    return self.answer(404, b'{"message":"Not Found","status":"404"}', {**limits, "Content-Type": "application/json"})
                body = json.dumps(release_json(stable[0], repo)).encode()
            elif len(parts) == 4:
                count = int(parse_qs(url.query).get("per_page", ["30"])[0])
                body = json.dumps([release_json(release, repo) for release in public[:count]]).encode()
            else:
                return self.answer(404, b'{"message":"Not Found"}', limits)
            etag = 'W/"' + hashlib.sha256(body).hexdigest()[:32] + '"'
            if self.headers.get("If-None-Match") == etag:
                return self.answer(304, b"", {**limits, "ETag": etag})
            return self.answer(200, body, {**limits, "ETag": etag, "Content-Type": "application/json; charset=utf-8"},
                               chunked=bool(state.get("chunked")))
        blob = len(parts) == 3 and parts[0] == "blob"
        if blob or (len(parts) == 6 and parts[2] == "releases" and parts[3] == "download"):
            tag, name = (parts[1], parts[2]) if blob else (parts[4], parts[5])
            release = next((r for r in releases if r["tag"] == tag), None)
            path = ROOT / release["dir"] / name if release else None
            if not path or not path.is_file() or "/" in name or name.startswith("."):
                return self.answer(404, b"Not Found")
            if state.get("redirect") and not blob:
                base = state["redirect"] if isinstance(state["redirect"], str) else f"http://127.0.0.1:{PORT}"
                return self.answer(302, b"", {"Location": f"{base}/blob/{tag}/{name}?sig=abc&se=2026"})
            data = path.read_bytes()
            small = name.endswith(".json") or name.endswith(".sig")
            if state.get("bad_signature") and name.endswith(".sig"):
                data = (b"0" if data[:1] != b"0" else b"1") + data[1:]
            if state.get("only") and not name.endswith(state["only"]):
                small = True
            if state.get("bad_hash") and not small:
                data = data[:len(data) // 2] + bytes([data[len(data) // 2] ^ 0x55]) + data[len(data) // 2 + 1:]
            status, headers, start = 200, {"Content-Type": "application/octet-stream", "Accept-Ranges": "bytes"}, 0
            rng = self.headers.get("Range")
            if rng and rng.startswith("bytes=") and not state.get("no_range"):
                first, _, last = rng[6:].partition("-")
                start = int(first)
                if start >= len(data):
                    return self.answer(416, b"", {"Content-Range": f"bytes */{len(data)}"})
                end = min(int(last), len(data) - 1) if last else len(data) - 1
                headers["Content-Range"] = f"bytes {start}-{end}/{len(data)}"
                status, data = 206, data[start:end + 1]
            cut = state.get("cut_after") if not small else None
            if cut is not None and cut >= len(data):
                cut = None
            return self.answer(status, data, headers, cut=cut)
        return self.answer(404, b"Not Found")

    do_HEAD = do_GET


if __name__ == "__main__":
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    (ROOT / "feed.pid").write_text(str(__import__("os").getpid()))
    server.serve_forever()
