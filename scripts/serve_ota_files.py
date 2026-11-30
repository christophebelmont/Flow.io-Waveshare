#!/usr/bin/env python3
"""Serve Flow.io release files with browser-readable CORS headers.

Run from anywhere:
    python3 scripts/serve_ota_files.py --port 8000

The document root is the repository root, so release paths keep the form
http://HOST:8000/binary/manifest.json. This is a read-only HTTP server.
Use only on a trusted LAN; do not expose this service to the Internet.
"""
from __future__ import annotations

import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class ReleaseHandler(SimpleHTTPRequestHandler):
    def end_headers(self) -> None:
        # Firmware files are fetched by the Flow.io browser UI from another
        # LAN origin. The standard python -m http.server omits this header,
        # causing fetch(..., mode="cors") to reject even after HTTP 200.
        if self.path.split("?", 1)[0].startswith("/binary/"):
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Access-Control-Allow-Methods", "GET, HEAD, OPTIONS")
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
        super().end_headers()

    def do_OPTIONS(self) -> None:
        if not self.path.split("?", 1)[0].startswith("/binary/"):
            self.send_error(404)
            return
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, HEAD, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Access-Control-Max-Age", "600")
        self.end_headers()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="0.0.0.0", help="Listening interface")
    parser.add_argument("--port", type=int, default=8000, help="HTTP port")
    args = parser.parse_args()
    handler = partial(ReleaseHandler, directory=str(ROOT))
    with ThreadingHTTPServer((args.bind, args.port), handler) as server:
        print(f"Serving {ROOT}/binary via http://{args.bind}:{args.port}/binary/ (CORS enabled)")
        server.serve_forever()


if __name__ == "__main__":
    main()
