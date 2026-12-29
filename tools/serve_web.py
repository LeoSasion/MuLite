#!/usr/bin/env python3
"""Serve the WebAssembly client and relay its binary WebSocket to one MuLite GameServer."""
import argparse
import asyncio
import gzip
import hashlib
import json
import tempfile
import re
import secrets
from pathlib import Path
from urllib.parse import urlsplit

from aiohttp import WSMsgType, web

DAY = 86400
BUNDLES = ("main.js", "main.data", "main.wasm")
MIME = {
    "index.html": "text/html",
    "browser.js": "text/javascript",
    "main.js": "text/javascript",
    "main.wasm": "application/wasm",
    "main.data": "application/octet-stream",
    "main.worker.js": "text/javascript",
    "main.aw.js": "text/javascript",
    "main.ww.js": "text/javascript",
}


def accepts_gzip(header):
    for token in header.lower().split(","):
        coding, *params = token.split(";")
        if coding.strip() != "gzip":
            continue
        for opt in params:
            key, _, value = opt.partition("=")
            if key.strip() == "q":
                try:
                    return 0 < float(value) <= 1
                except ValueError:
                    return False
        return True
    return False


async def response_headers(request, response):
    response.headers.update({
        "Cross-Origin-Opener-Policy": "same-origin",
        "Cross-Origin-Embedder-Policy": "require-corp",
        "Cross-Origin-Resource-Policy": "same-origin",
        "X-Content-Type-Options": "nosniff",
        "X-Frame-Options": "DENY",
        "Referrer-Policy": "no-referrer",
    })


def create_app(root, origin, game_host, game_port):
    public = urlsplit(origin)
    tls = public.scheme == "https"
    if not public.hostname or public.username is not None:
        raise ValueError("Expected an origin without credentials")
    if origin != f"{public.scheme}://{public.netloc}" or (
        not tls and not (public.scheme == "http" and public.hostname in {"localhost", "127.0.0.1", "::1"})
    ):
        raise ValueError("Use an HTTPS origin or loopback HTTP without a trailing slash")
    cookie = "__Host-MuLite" if tls else "MuLiteLocal"
    app = web.Application(client_max_size=1024)
    app.on_response_prepare.append(response_headers)

    # One immutable snapshot per gateway process. Keep compressed copies out
    # of the install tree. No per-request compression or in-memory file cache.
    versions = {}
    compressed = {}

    async def prepare_bundles(app):
        with tempfile.TemporaryDirectory(prefix="mulite-") as directory:
            for name in BUNDLES:
                source = root / name
                if not source.is_file() or source.is_symlink():
                    raise ValueError(f"Missing or invalid bundle {name}")
                target = Path(directory) / (name + ".packed")
                digest = hashlib.sha256()
                with source.open("rb") as src, target.open("wb") as out, gzip.GzipFile(
                        filename="", mode="wb", fileobj=out, compresslevel=6, mtime=0) as dst:
                    while block := src.read(256 * 1024):
                        digest.update(block)
                        dst.write(block)
                versions[name] = digest.hexdigest()
                compressed[name] = target
            yield

    app.cleanup_ctx.append(prepare_bundles)

    def same_origin(request):
        if request.headers.get("Origin") != origin:
            raise web.HTTPForbidden()

    async def session(request):
        same_origin(request)
        token = request.cookies.get(cookie, "")
        if not re.fullmatch("[0-9a-f]{64}", token):
            if request.path == "/renew":
                raise web.HTTPUnauthorized()
            token = secrets.token_hex(32)
        # Keep the browser's private token out of JS, file caches and access logs.
        # The client sends only the derived, server-compatible guest key over its
        # existing authenticated game channel. No gateway account database.
        key = hashlib.sha256(b"MuLite/guest/v1\0" + bytes.fromhex(token)).digest()[:16]
        response = web.Response(body=key if request.path == "/guest" else b"ok",
                                headers={"Cache-Control": "no-store"})
        if request.path == "/guest":
            response.headers["X-Mu-Assets"] = json.dumps(versions, separators=(",", ":"))
        response.set_cookie(cookie, token, max_age=DAY, httponly=True,
                            secure=tls, samesite="Strict", path="/")
        return response

    async def socket(request):
        same_origin(request)
        if not re.fullmatch("[0-9a-f]{64}", request.cookies.get(cookie, "")):
            raise web.HTTPUnauthorized()
        ws = web.WebSocketResponse(protocols=("binary",), compress=False, max_msg_size=256*1024)
        if not ws.can_prepare(request).ok:
            raise web.HTTPBadRequest()
        try:
            reader, writer = await asyncio.wait_for(asyncio.open_connection(game_host, game_port), 5)
        except (OSError, asyncio.TimeoutError) as exc:
            raise web.HTTPServiceUnavailable(text="GameServer unavailable") from exc

        async def to_server():
            async for message in ws:
                if message.type != WSMsgType.BINARY:
                    return
                writer.write(message.data)
                await writer.drain()

        async def to_browser():
            while data := await reader.read(16384):
                await ws.send_bytes(data)

        tasks = []
        try:
            await ws.prepare(request)
            tasks = [asyncio.create_task(to_server()), asyncio.create_task(to_browser())]
            await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        finally:
            writer.close()
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            if ws.prepared:
                await ws.close()
        return ws

    async def asset(request):
        name = request.match_info.get("name", "") or "index.html"
        path = root / name
        if name not in MIME or path.is_symlink() or not path.is_file():
            raise web.HTTPNotFound()
        headers = {"Content-Type": MIME[name], "Cache-Control": "no-cache"}
        if name in versions:
            version = request.query.get("v")
            if version is not None and version != versions[name]:
                raise web.HTTPNotFound(headers={"Cache-Control": "no-store"})
            if version:
                headers["Cache-Control"] = "public, max-age=31536000, immutable"
            headers["Vary"] = "Accept-Encoding"
            if accepts_gzip(request.headers.get("Accept-Encoding", "")):
                path = compressed[name]
                headers["Content-Encoding"] = "gzip"
        return web.FileResponse(path, headers=headers)

    app.router.add_post("/guest", session)
    app.router.add_post("/renew", session)
    app.router.add_get("/play/ws", socket)
    app.router.add_get("/", asset)
    app.router.add_get("/{name}", asset)
    return app


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--origin", help="Public HTTPS origin when behind a reverse proxy")
    parser.add_argument("--game-host", default="127.0.0.1")
    parser.add_argument("--game-port", type=int, default=55901)
    args = parser.parse_args()
    for filename in ("index.html", "browser.js", "main.js", "main.wasm", "main.data"):
        if not (args.site / filename).is_file():
            parser.error(f"Missing web build file {filename}")
    origin = args.origin or f"http://127.0.0.1:{args.port}"
    app = create_app(args.site.resolve(), origin, args.game_host, args.game_port)
    web.run_app(app, host="127.0.0.1", port=args.port, access_log=None)


if __name__ == "__main__":
    main()
