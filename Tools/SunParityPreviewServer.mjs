#!/usr/bin/env node
import http from "node:http";
import { readFile, stat } from "node:fs/promises";
import { extname, normalize, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const RepoRoot  = resolve(fileURLToPath(new URL("..", import.meta.url)));
const ParityDir = resolve(RepoRoot, "Exhibits/Images/SunInspectorParity");
const Port      = Number(process.env.PORT || 4173);

const MimeTypes = {
  ".html": "text/html; charset=utf-8",
  ".css":  "text/css; charset=utf-8",
  ".js":   "text/javascript; charset=utf-8",
  ".mjs":  "text/javascript; charset=utf-8",
  ".jsx":  "text/javascript; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".md":   "text/plain; charset=utf-8",
  ".svg":  "image/svg+xml",
  ".png":  "image/png",
  ".jpg":  "image/jpeg",
  ".jpeg": "image/jpeg",
  ".webp": "image/webp",
  ".woff": "font/woff",
  ".woff2":"font/woff2",
  ".ttf":  "font/ttf",
};

function safeResolve(baseDir, relPath) {
  const cleaned = normalize(relPath).replace(/^(\.\.(\/|\\|$))+/, "");
  const full    = resolve(baseDir, "." + (cleaned.startsWith("/") ? cleaned : "/" + cleaned));
  return full.startsWith(baseDir) ? full : null;
}

const server = http.createServer(async (req, res) => {
  try {
    const urlObj  = new URL(req.url || "/", "http://0.0.0.0");
    let   reqPath = decodeURIComponent(urlObj.pathname);

    if (reqPath === "/" || reqPath === "/index.html") {
      reqPath = "/Exhibits/Images/SunInspectorParity/index.html";
    }

    // Try ParityDir first for relative assets (./captures/*, ./01-*.png), then RepoRoot
    const candidates = [
      safeResolve(ParityDir, reqPath),
      safeResolve(RepoRoot,  reqPath),
    ].filter(Boolean);

    for (const candidate of candidates) {
      try {
        let target = candidate;
        const st   = await stat(target);
        if (st.isDirectory()) {
          target = resolve(target, "index.html");
        }
        const body = await readFile(target);
        const ext  = extname(target).toLowerCase();
        res.writeHead(200, {
          "Content-Type":                MimeTypes[ext] || "application/octet-stream",
          "Cache-Control":               "no-cache",
          "Access-Control-Allow-Origin": "*",
        });
        res.end(body);
        return;
      } catch (_) {
        // Try next candidate
      }
    }

    res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
    res.end("Not found: " + reqPath);
  } catch (err) {
    res.writeHead(500, { "Content-Type": "text/plain; charset=utf-8" });
    res.end("Internal server error: " + String(err?.message || err));
  }
});

server.listen(Port, "0.0.0.0", () => {
  console.log(`Sun Parity Preview Server listening on http://0.0.0.0:${Port}`);
});
