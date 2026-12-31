"""Exercise real loopback HTTP with synthetic binaries. No game login required."""
import gzip
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

from aiohttp.test_utils import TestClient, TestServer

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from serve_web import BUNDLES, create_app


ORIGIN = "http://localhost"
PACK = bytes(range(256)) * 2049


class Gateway(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.site = Path(tmp.name)
        for name in (*BUNDLES, "index.html", "browser.js"):
            (self.site / name).write_bytes(PACK if name == "main.data" else name.encode())
        (self.site / "main.aw.js").write_bytes(b"worker")
        app = create_app(self.site, ORIGIN, "127.0.0.1", 55901)
        self.client = TestClient(TestServer(app), auto_decompress=False)
        self.addAsyncCleanup(self.client.close)
        await self.client.start_server()
        self.path = "/main.data?v=" + hashlib.sha256(PACK).hexdigest()

    async def fetch(self, *, coding="identity", path=None, **headers):
        r = await self.client.get(path or self.path, headers={"Accept-Encoding": coding, **headers})
        return r, await r.read()

    async def test_manifest_and_caching(self):
        guest = await self.client.post("/guest", headers={"Origin": ORIGIN})
        self.assertEqual(guest.status, 200)
        self.assertEqual(len(await guest.read()), 16)
        self.assertEqual(guest.headers["Cache-Control"], "no-store")
        versions = json.loads(guest.headers["X-Mu-Assets"])
        self.assertEqual(set(versions), set(BUNDLES))
        self.assertEqual(self.path, "/main.data?v=" + versions["main.data"])
        bad, _ = await self.fetch(path="/main.data?v=old")
        self.assertEqual((bad.status, bad.headers["Cache-Control"]), (404, "no-store"))
        raw, content = await self.fetch()
        self.assertEqual(content, PACK)
        self.assertIn("immutable", raw.headers["Cache-Control"])
        self.assertEqual(raw.headers["Vary"], "Accept-Encoding")
        self.assertEqual(raw.headers["Cross-Origin-Embedder-Policy"], "require-corp")
        hot, content = await self.fetch(**{"If-None-Match": raw.headers["ETag"]})
        self.assertEqual((hot.status, content), (304, b""))
        enc, body = await self.fetch(coding="br, gzip")
        self.assertEqual(enc.headers["Content-Encoding"], "gzip")
        self.assertEqual(gzip.decompress(body), PACK)
        self.assertNotEqual(raw.headers["ETag"], enc.headers["ETag"])
        plain, _ = await self.fetch(path="/main.data")
        self.assertEqual(plain.headers["Cache-Control"], "no-cache")

    async def test_bootstrap_and_workers_revalidate(self):
        for path, body in (("/", b"index.html"), ("/browser.js", b"browser.js"), ("/main.aw.js", b"worker")):
            r, packed = await self.fetch(path=path, coding="gzip")
            self.assertEqual(r.headers["Cache-Control"], "no-cache")
            self.assertEqual(r.headers["Vary"], "Accept-Encoding")
            self.assertEqual(r.headers["Content-Encoding"], "gzip")
            self.assertEqual(gzip.decompress(packed), body)
            hot, data = await self.fetch(path=path, coding="gzip", **{"If-None-Match": r.headers["ETag"]})
            self.assertEqual((hot.status, data), (304, b""))

    async def test_snapshot_survives_rebuild(self):
        (self.site / "main.data").write_bytes(bytes(len(PACK)))
        (self.site / "browser.js").unlink()
        plain, data = await self.fetch()
        self.assertEqual(plain.status, 200)
        self.assertTrue(data == PACK)
        encoded, data = await self.fetch(coding="gzip")
        self.assertEqual(encoded.status, 200)
        self.assertTrue(gzip.decompress(data) == PACK)
        self.assertEqual((await self.fetch(path="/browser.js"))[1], b"browser.js")
        (self.site / "main.aw.js").write_bytes(b"replaced")
        (self.site / "main.ww.js").write_bytes(b"new")
        self.assertEqual((await self.fetch(path="/main.aw.js"))[1], b"worker")
        self.assertEqual((await self.fetch(path="/main.ww.js"))[0].status, 404)

    async def test_ranges_use_pack_offsets(self):
        for start, stop in [(0, 0), (23, 127), (len(PACK) - 13, len(PACK) - 1)]:
            r, data = await self.fetch(coding="gzip", Range=f"bytes={start}-{stop}")
            self.assertEqual(r.status, 206)
            self.assertNotIn("Content-Encoding", r.headers)
            self.assertEqual(r.headers["Content-Range"], f"bytes {start}-{stop}/{len(PACK)}")
            self.assertEqual(data, PACK[start:stop+1])
        r, _ = await self.fetch(coding="gzip", Range=f"bytes={len(PACK)}-")
        self.assertEqual(r.status, 416)
        self.assertEqual(r.headers["Content-Range"], f"bytes */{len(PACK)}")

    async def test_if_range_validators(self):
        # Even the unversioned URL must not splice bytes into an old pack.
        raw, _ = await self.fetch(path="/main.data")
        for validator in ('"outdated"', 'W/"weak"', 'invalid', 'Thu, 01 Jan 1970 00:00:00 GMT'):
            r, data = await self.fetch(path="/main.data", Range="bytes=12-19", **{"If-Range": validator})
            self.assertEqual(r.status, 200, validator)
            self.assertNotIn("Content-Range", r.headers)
            self.assertTrue(data == PACK)
        r, data = await self.fetch(Range="bytes=12-19", **{"If-Range": raw.headers["Last-Modified"]})
        self.assertEqual((r.status, data), (206, PACK[12:20]))
        r, data = await self.fetch(coding="gzip, identity;q=0", Range="bytes=12-19",
                                   **{"If-Range": '"outdated"'})
        self.assertTrue(r.status == 200 and gzip.decompress(data) == PACK)

    async def test_multiple_encoding_fields(self):
        for offers, status in [(("gzip;q=0.3", "identity;q=1"), 200), (("br", "identity;q=0"), 406)]:
            headers = [("Accept-Encoding", offer) for offer in offers]
            async with self.client.get(self.path, headers=headers) as response:
                self.assertEqual(response.status, status)
                self.assertNotIn("Content-Encoding", response.headers)
                if status == 200:
                    self.assertTrue(await response.read() == PACK)

    async def test_encoding_preferences(self):
        for offer in ("gzip;q=0.3, identity;q=1", "gzip;q=oops", "*;q=1, gzip;q=0"):
            r, data = await self.fetch(coding=offer)
            self.assertTrue(r.status == 200 and data == PACK)
        for offer in ("GZIP; q=0.5", "gzip, identity;q=0", "*"):
            r, data = await self.fetch(coding=offer)
            self.assertTrue(r.status == 200 and gzip.decompress(data) == PACK)
        self.assertEqual((await self.fetch(coding="*;q=0"))[0].status, 406)
        r, _ = await self.fetch(coding="gzip, identity;q=0", Range="bytes=-80")
        self.assertEqual(r.status, 406)
        self.assertEqual(r.headers["Cache-Control"], "no-store")

    async def test_stale_sidecar_ignored(self):
        (self.site / "main.data.gz").write_bytes(gzip.compress(b"stale"))
        r, data = await self.fetch(coding="gzip;q=0, identity")
        self.assertNotIn("Content-Encoding", r.headers)
        self.assertTrue(data == PACK)


if __name__ == "__main__":
    unittest.main()
