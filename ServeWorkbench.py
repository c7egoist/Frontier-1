#!/usr/bin/env python3
"""Zero-dependency HTTP server for the Frontier Vehicle Instrumentation GPU Workbench (binds 0.0.0.0)."""

import http.server
import mimetypes
import os
import socketserver
import sys

mimetypes.add_type("application/javascript", ".js")
mimetypes.add_type("application/javascript", ".mjs")
mimetypes.add_type("font/woff2", ".woff2")
mimetypes.add_type("application/octet-stream", ".face")


class WorkbenchRequestHandler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self) -> None:
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, fmt: str, *args) -> None:
        sys.stdout.write("[Workbench] " + (fmt % args) + "\n")
        sys.stdout.flush()


class ReusableTcpServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    allow_reuse_address = True
    daemon_threads = True


def main() -> None:
    port = int(os.environ.get("PORT", sys.argv[1] if len(sys.argv) > 1 else "8080"))
    root_dir = os.path.dirname(os.path.abspath(__file__))
    os.chdir(root_dir)
    server = ReusableTcpServer(("0.0.0.0", port), WorkbenchRequestHandler)
    print(f"Frontier Vehicle Instrumentation GPU Workbench listening on http://0.0.0.0:{port}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
