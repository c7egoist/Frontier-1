#!/usr/bin/env python3
"""Dev server for the prototype: static files with caching DISABLED.
Browsers aggressively cache ES modules; without no-store headers a stale
build keeps running after the code changes (bit us in playtesting)."""
import http.server
import functools

class NoCacheHandler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store, must-revalidate")
        self.send_header("Pragma", "no-cache")
        self.send_header("Expires", "0")
        super().end_headers()

if __name__ == "__main__":
    handler = functools.partial(NoCacheHandler, directory=".")
    http.server.ThreadingHTTPServer(("0.0.0.0", 8126), handler).serve_forever()
