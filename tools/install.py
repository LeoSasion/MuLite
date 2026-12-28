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

ROOT = Path(__file__).resolve().parents[1]
REL = ROOT / "release"
M = json.loads((REL / "manifest.json").read_text("utf-8"))
ASSETS = Path("client/bin/Client")
MODEL = ASSETS / "Content/player/base/player.bmd"
FLOOR = ASSETS / "Content/map/04-LostTower/terrain/Floor1.mlt"
SERVER_FLOOR = Path("server/MuServer/Data/Terrain/LostTower1.lt1")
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
    for p in M["remove"]:
        if (game / p).exists() or (game / p).is_symlink():
            raise ValueError(f"仍存在已退役文件 {p}")
    for p, src in M["copies"].items():
        check(game / p, M["inputs"][src])
    for p, info in M["generated"].items():
        check(game / p, info)
    files = json.loads((REL / "client.json").read_text("utf-8"))
    actual = {p.relative_to(game / ASSETS).as_posix() for p in (game / ASSETS).rglob("*") if p.is_file()}
    if actual != set(files):
        raise ValueError(f"客户端资源清单不一致：缺失 {sorted(set(files)-actual)[:8]}；额外 {sorted(actual-set(files))[:8]}")
    for p, info in files.items():
        check(game / ASSETS / p, info)
    # The rendered floor's floating point representation can vary by compiler.
    # Validate its structure, model IDs, and every server-side collision tile.
    floor = (game / FLOOR).read_bytes()
    attrs = floor[7:4+12690*8:8]
    server = (game / SERVER_FLOOR).read_bytes()
    if server != b"LT01" + b"".join(attrs[y*90+2:y*90+88] for y in range(1,139)):
        raise ValueError("双端地形碰撞不一致")
    for p in ("client/tools/mulite_maps.py", "server/tools/check-npcs.py"):
        subprocess.run([sys.executable, "-B", p], cwd=game, check=True)
    subprocess.run([sys.executable, "-B", "-c",
                    "import sys; from pathlib import Path; sys.path.insert(0,sys.argv[1]); "
                    "from check_items import verify_items; verify_items(Path('client/bin/Client'),cards=True)",
                    str(ROOT / "tools")], cwd=game, check=True)
    print(f"MuLite V{M['version']} 校验通过：{len(M['changes'])} 项源码/配置，"
          f"{len(M['remove'])} 项退役文件，{len(files)} 项资源，{sum(x[0] for x in files.values()):,} 字节。", flush=True)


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
    check(player, M["generated"][MODEL.as_posix()])
    shutil.copyfile(player, game / MODEL)
    out = game / RECEIPT
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(dict(player=record(player),slots=[68,69,70,71,73],actions=count),indent=2)+"\n","utf-8")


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


def apply_fresh(game):
    """Only called by prepare.py for an unpublished temporary checkout."""
    if git(game, "rev-parse", "HEAD").decode().strip() != M["upstream"]:
        raise ValueError("上游提交不同")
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
        generate_player(game, work)
        generate_floor(game, work)
    present = set()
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
