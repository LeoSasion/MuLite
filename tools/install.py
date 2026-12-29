#!/usr/bin/env python3
"""Apply the consolidated release in a fresh checkout, or verify an installation."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from check_items import verify_items
from compact_ozj import compact_ozj
from compact_audio import compact_audio
from stage_client import load_manifest, verify_client

ROOT = Path(__file__).resolve().parents[1]
REL = ROOT / "release"
M = json.loads((REL / "manifest.json").read_text("utf-8"))
ASSETS = Path("client/bin/Client")
MODEL = ASSETS / "Content/player/base/player.bmd"
FLOOR = ASSETS / "Content/map/04-LostTower/terrain/Floor1.mlt"
SERVER_FLOOR = Path("server/MuServer/Data/Maps/04-LostTower/LostTower1.lt1")
RECEIPT = Path("client/tools/mulite-v7-player.json")


def git(game, *args, data=None):
    return subprocess.check_output(["git", "-C", str(game), *args], input=data)


def record(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"缺少常规文件 {path}")
    data = path.read_bytes()
    return [len(data), hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()]


def check(path, expected):
    actual = record(path)
    if actual[0] != expected[0] or (expected[1] is not None and actual[1] != expected[1]):
        raise ValueError(f"文件校验失败 {path}: {actual} != {expected}")


def verify(game):
    for p, info in M["changes"].items():
        check(game / p, info["after"])
    for old, new in M["moves"].items():
        if new not in M["changes"]:
            check(game / new, M["remove"][old])
    for p in M["remove"]:
        if (game / p).exists() or (game / p).is_symlink():
            raise ValueError(f"仍存在已退役文件 {p}")
    for p, src in M["copies"].items():
        # Copied models and JPEG textures are compacted after import. verify_client below
        # checks the final hashes of all files, including the converted assets.
        if not p.lower().endswith((".ozj", ".bmd")):
            check(game / p, M["inputs"][src])
    for p, info in M["generated"].items():
        check(game / p, info)
    files = verify_client(game / ASSETS)
    # The rendered floor's floating point representation can vary by compiler.
    # Validate its structure, model IDs, and every server-side collision tile.
    floor = (game / FLOOR).read_bytes()
    attrs = floor[7:4+12690*8:8]
    server = (game / SERVER_FLOOR).read_bytes()
    if server != b"LT01" + b"".join(attrs[y*90+2:y*90+88] for y in range(1,139)):
        raise ValueError("双端地形碰撞不一致")
    for p in ("client/tools/check_sources.py", "client/tools/mulite_maps.py", "server/tools/check-npcs.py"):
        subprocess.run([sys.executable, "-B", p], cwd=game, check=True)
    verify_items(game / ASSETS, game / "server/MuServer/Data")
    print(f"MuLite V{M['version']} 校验通过：{len(M['changes'])} 项源码/配置，"
          f"{len(M['remove'])} 项退役文件，{len(files)} 项资源，{sum(x[0] for x in files.values()):,} 字节。", flush=True)


def generate_text(path):
    """Import the fixed upstream table. Keep wire IDs and raw localized rows."""
    # TextDecode.cpp and the 0.97 table use a repeating 3-byte mask per row.
    raw = path.read_bytes()
    if len(raw) != 1000 * 300:
        raise ValueError("Unexpected size of GlobalText source")
    retired = {30, 31, 32, 33, 36, 37, 38, 39, 55, 56, 261, 262, 263,
               *range(640, 663), *range(710, 728), 814, *range(824, 867), 897}
    out = bytearray(b"MLTX")
    for row in range(1000):
        if row in retired:
            continue
        field = raw[row*300:(row+1)*300]
        data = bytes(v ^ b"\xfc\xcf\xab"[j % 3] for j, v in enumerate(field)).split(b"\0", 1)[0]
        if len(data) >= 300:
            raise ValueError(f"Unterminated GlobalText row {row}")
        if data:
            out += row.to_bytes(2, "little") + len(data).to_bytes(2, "little") + data
    path.with_suffix(".mltx").write_bytes(out)


def generate_player(game, work):
    for name in ("gen_customanim.py", "patch_player_actions.py"):
        shutil.copyfile(game / "client/tools" / name, work / name)
    player = work / "clean.bmd"
    count = int(subprocess.check_output([sys.executable, "-I", "-S", "-B", "-c", """
import sys,runpy
from pathlib import Path
sys.path.insert(0,str(Path.cwd()))
import gen_customanim as model
src,dst=sys.argv[1:]
slots=[68,69,70,71,73]
a,b=model.load(src)
if len(a)<=131 or not b: raise ValueError('Unexpected player skeleton')
sys.argv=['patch_player_actions.py',src,src,','.join(str(i)+':1' for i in slots),dst]
runpy.run_path('patch_player_actions.py',run_name='__main__')
c,d=model.load(dst)
if len(c)!=len(a) or len(b)!=len(d): raise ValueError('Action or bone count changed')
for i in range(len(a)):
    j=1 if i in slots else i
    if a[j]!=c[i]: raise ValueError('Action mismatch '+str(i))
    for x,y in zip(b,d):
        if (x is None)!=(y is None) or (x and (x[:2]!=y[:2] or x[2][j]!=y[2][i])):
            raise ValueError('Bone mismatch '+str(i))
print(len(a))
""", str(game / MODEL), str(player)], cwd=work, text=True).splitlines()[-1])
    check(player, M["source_player"])
    shutil.copyfile(player, game / MODEL)
    return count


def compact_models(game, count):
    # Import only the verified converter from the prepared checkout. Text.bmd
    # and retired source models must never be included in the shipping list.
    names = [p for p in load_manifest() if p.lower().endswith(".bmd")]
    subprocess.run([sys.executable, "-I", "-S", "-B", "-c", """
import json, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from skin import bmdfile, model_stream
root = Path(sys.argv[2])
for name in json.load(sys.stdin):
    path = root / name
    path.write_bytes(model_stream.pack(bmdfile.payload(path)))
""", str(game / "client/tools"), str(game / ASSETS)], input=json.dumps(names).encode(), check=True)
    out = game / RECEIPT
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(dict(player=record(game / MODEL),slots=[68,69,70,71,73],actions=count),indent=2)+"\n","utf-8")


def generate_floor(game, work):
    exe = work / "mulite-floor"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-ffunction-sections",
                    "-fdata-sections", "-Wl,--gc-sections", "-Isrc", "tools/mulite_floor.cpp",
                    "src/render/Texture/ImageCodec.cpp", "src/net/Net_Bux.cpp", "-o", str(exe)],
                   cwd=game / "client", check=True)
    subprocess.run([str(exe), str(game / FLOOR)], cwd=(game / FLOOR).parent, check=True)
    raw = (game / "server/MuServer/Data/Terrain/Terrain5.att").read_bytes()
    if len(raw) != 65539 or raw[:3] != b"\x00\xff\xff":
        raise ValueError("Unexpected upstream server terrain")
    (game / SERVER_FLOOR).write_bytes(b"LT01"+b"".join(raw[3+y*256+162:3+y*256+248] for y in range(1,139)))


def relocate(game):
    """Move verified upstream sources before applying edits at their new paths."""
    for old, new in M["moves"].items():
        src, dst = game / old, game / new
        check(src, M["remove"][old])
        if dst.exists() or dst.is_symlink():
            raise ValueError(f"迁移目标已存在 {new}")
        dst.parent.mkdir(parents=True, exist_ok=True)
        src.rename(dst)


def apply_fresh(game):
    """Only called by prepare.py for an unpublished temporary checkout."""
    if git(game, "rev-parse", "HEAD").decode().strip() != M["upstream"]:
        raise ValueError("上游提交不同")
    relocate(game)
    for p, info in M["changes"].items():
        if info["before"] is None:
            if (game / p).exists(): raise ValueError(f"新文件已存在 {p}")
        else:
            check(game / p, info["before"])
    for p, info in M["inputs"].items():
        check(game / p, info)
    patches = []
    for name, expected in M["patches"].items():
        p = REL / name
        if hashlib.sha256(p.read_bytes()).hexdigest() != expected:
            raise ValueError(f"补丁校验失败 {name}")
        patches.append(str(p))
    git(game, "apply", "--check", "--whitespace=nowarn", *patches)
    git(game, "apply", "--whitespace=nowarn", *patches)
    with tempfile.TemporaryDirectory(prefix="generate-", dir=game.parent) as temp:
        work = Path(temp)
        for p, src in M["copies"].items():
            dest = game / p
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(game / src, dest)
        compact_audio(game / ASSETS / "Content/audio/sound")
        generate_text(game / ASSETS / "Content/text/eng/Text.bmd")
        actions = generate_player(game, work)
        compact_models(game, actions)
        generate_floor(game, work)
    # Only touch shipped textures. Conversion inputs awaiting removal must
    # remain byte-identical to the pinned checkout for the checks below.
    for name in load_manifest():
        if name.lower().endswith(".ozj"):
            image = game / ASSETS / name
            original = image.read_bytes()
            reduced = compact_ozj(original)
            if reduced != original:
                image.write_bytes(reduced)
    present = set(M["moves"])
    for p, info in M["remove"].items():
        target = game / p
        if target.exists():
            check(target, info)
            target.unlink()
            present.add(p)
    # Remove tracked paths from the index as well, without fetching skipped blobs.
    git(game, "update-index", "--force-remove", "-z", "--stdin",
        data=b"\0".join(os.fsencode(p) for p in M["remove"]) + b"\0")
    for p in sorted(present, key=lambda x: -len(Path(x).parts)):
        for d in (game / p).parents:
            if d == game: break
            if d.is_dir() and not any(d.iterdir()): d.rmdir()
            elif d.exists(): break
    verify(game)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, default=ROOT / "Mu-Linux")
    parser.add_argument("--verify", action="store_true", help="只做校验，不修改文件")
    args = parser.parse_args()
    try:
        verify(args.game.resolve())
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"校验失败：{exc}")
