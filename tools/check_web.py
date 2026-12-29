#!/usr/bin/env python3
"""Allow only the release asset export into the public browser bundle."""
import hashlib
import json
from pathlib import Path
import sys
from stage_client import entries, safe


def check(root):
    root = safe(root.absolute())
    manifest = Path(__file__).resolve().parents[1] / "release/client.json"
    expected = json.loads(manifest.read_text("utf-8"), object_pairs_hook=entries)
    seen = set()
    for path in root.rglob("*"):
        name = path.relative_to(root).as_posix()
        if path.is_symlink():
            raise ValueError(f"网页资源目录含链接 {name}")
        if path.is_dir():
            continue
        if name not in expected or not path.is_file():
            raise ValueError(f"发布清单以外的文件 {name}，请重新导出到空目录")
        size, digest = expected[name]
        raw = path.read_bytes()
        if len(raw) != size or (digest and hashlib.sha1(b"blob %d\0" % size + raw).hexdigest() != digest):
            raise ValueError(f"资源与客户端清单不符 {name}")
        seen.add(name)
    if seen != expected.keys():
        raise ValueError(f"网页资源缺失 {sorted(expected.keys() - seen)[:3]}")
    print(f"已核对 {len(seen)} 项网页资源")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
