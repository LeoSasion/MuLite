#!/usr/bin/env python3
"""从 Mu-Linux 根目录安装 MuLite 双地图版。默认只检查。"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
PATCH = HERE / "server.patch"
DATA = Path("server/MuServer/Data")
CITY = DATA / "Terrain/Terrain1.att"
OLD = DATA / "Terrain/Terrain5.att"
FLOOR = DATA / "Terrain/LostTower1.lt1"
CLIENT_TOWER = Path("client/bin/Client/Content/map/04-LostTower/terrain")
FLOOR_SHA = "4bd131fc20366ae7b654bd583ce908578efe557d7d469e23776f2280a28ad2bc"
CITY_BLOB = "925876bf4186e6ddcd0a2febfae9ad6d86cb3f44"
KEEP = {"00-Lorencia", "04-LostTower"}


def git(*args, **kwargs):
    return subprocess.run(["git", *args], check=True, stdout=subprocess.PIPE, **kwargs).stdout


def require(ok, why):
    if not ok:
        raise ValueError(why)


def plain(p):
    require(p.resolve() == p.absolute() and not p.is_symlink(), f"不处理符号链接 {p}")


def inventory():
    removed = json.loads((HERE / "remove.json").read_text(encoding="utf8"))
    for name in removed:
        p = Path(name)
        require(not p.is_absolute() and ".." not in p.parts and
                p.parts[0] in {"Maps", "Terrain", "EventItemBag"}, f"非法资源名 {name}")
    return {DATA / name: sha for name, sha in removed.items()}


def blob(path):
    return git("hash-object", "--no-filters", "--", path).strip().decode()


def convert(raw):
    require(len(raw) == 65539 and raw[:3] == b"\x00\xff\xff", "地形文件格式不符")
    payload = b"".join(raw[3 + y*256 + 162:3 + y*256 + 248] for y in range(1, 139))
    require(len(payload) == 11868 and sum((c & 12) == 0 for c in payload) == 7258,
            "一层边界或可行走格数不符")
    return b"LT01" + payload


def validate(data):
    require(hashlib.sha256(data).hexdigest() == FLOOR_SHA, "塔一地形与适配版本不一致")


def compare_floor(server, *, converted):
    """Compare every playable, blocked and safe tile, excluding the rendering border."""
    path = CLIENT_TOWER / "Floor1.mlt"
    if not converted and not path.exists():
        path = CLIENT_TOWER / "Terrain5.att"
        if not path.exists():  # A V1 backup may need restoring first.
            return
        plain(path)
        tiles = convert(path.read_bytes())[4:]
    else:
        plain(path)
        data = path.read_bytes()
        require(len(data) == 129156 and data[:4] == b"MLT1", "客户端塔一地形格式不符")
        # MLT1 stores 90 columns starting at X=160, Y=0. Byte 3 is the attribute.
        attrs = data[7:4 + 12690 * 8:8]
        tiles = b"".join(attrs[90*y + 2:90*y + 88] for y in range(1, 139))
    require(len(tiles) == len(server) - 4 == 11868, "双端塔一尺寸不符")
    for i, (left, right) in enumerate(zip(tiles, server[4:])):
        require(left == right, f"塔一属性不一致 X={162+i%86} Y={1+i//86}")
    print("双端塔一 11,868 格地形属性逐格一致。", flush=True)


def check_tree(removed, installed):
    for path in [DATA, CITY, FLOOR, *removed]:
        plain(path)
    require(CITY.is_file() and blob(CITY) == CITY_BLOB, "勇者大陆地形缺失或版本不符")
    for dirname in KEEP:
        root = DATA / "Maps" / dirname
        plain(root)
        require(all((root / f).is_file() for f in ("Map.toml", "Spawns.toml", "Gates.toml")),
                f"地图不完整 {dirname}")
    for p in (DATA / "Maps").iterdir():
        plain(p)
        if p.name not in KEEP:
            require(not installed and any(p == f.parent for f in removed), f"发现额外地图 {p}")
            for f in p.rglob("*"):
                require(not f.is_symlink() and f.is_file() and f in removed, f"保留本地文件并停止 {f}")
    terrain = set((DATA / "Terrain").iterdir())
    expected = {CITY, FLOOR} if installed else {CITY} | {p for p in removed if p.parent == CITY.parent}
    require(terrain == expected, "Terrain 有多余文件或缺少必要文件")
    if installed:
        validate(FLOOR.read_bytes())
        require(not any(p.exists() for p in removed), "仍有旧地图或活动资源")
        return None
    # No modified, untracked, staged or replaced input can be consumed.
    listed = git("ls-files", "-s", "-z", "--", *removed)
    files = {}
    for row in listed.split(b"\0"):
        if row:
            meta, path = row.split(b"\t", 1)
            mode, oid, stage = meta.split()
            if stage == b"0" and mode.startswith(b"100"):
                files[Path(path.decode())] = oid.decode()
    for path, sha in removed.items():
        require(files.get(path) == sha and path.is_file() and blob(path) == sha,
                f"缺失、本地修改或非原版资源 {path}")
    git("diff", "--quiet", "--cached", "HEAD", "--", *removed)
    result = convert(OLD.read_bytes())
    validate(result)
    return result


def check(removed, announce=True):
    complete = FLOOR.exists()
    output = check_tree(removed, complete)
    if complete:
        git("apply", "--reverse", "--check", PATCH)
        if announce:
            print("服务端已安装，文件核对通过。", flush=True)
    else:
        git("apply", "--check", PATCH)
        if announce:
            print("服务端检查通过。将删除 16 个地图目录、17 份旧地形和 10 份活动奖励表，写入独立塔一。", flush=True)
    return output


def migrate(removed):
    output = check(removed, announce=False)
    if output is None:
        return
    # Only assets are staged. Git apply independently updates source and config.
    with tempfile.TemporaryDirectory(dir=DATA.parent, prefix=".mulite-") as folder:
        tmp = Path(folder)
        new = tmp / FLOOR.name
        new.write_bytes(output)
        moved = []
        installed = False
        git("apply", PATCH)
        try:
            for p in removed:
                dst = tmp / p.relative_to(DATA)
                dst.parent.mkdir(exist_ok=True, parents=True)
                p.rename(dst)
                moved.append((p, dst))
            for d in {p.parent for p in removed if p.parent.parent == DATA / "Maps"}:
                d.rmdir()
            new.rename(FLOOR)
            installed = True
            check_tree(removed, True)
            git("--literal-pathspecs", "add", "-f", "-A", "--", *removed, FLOOR)
        except BaseException:
            if installed:
                FLOOR.rename(new)
            for src, dst in reversed(moved):
                src.parent.mkdir(parents=True, exist_ok=True)
                dst.rename(src)
            git("apply", "--reverse", PATCH)
            raise
    print("服务端裁剪完成。资源已暂存，未提交。")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true", help="应用补丁并物理删除多余资源")
    parser.add_argument("--server-only", action="store_true", help="只处理服务端")
    args = parser.parse_args()
    require(sys.version_info >= (3, 11), "需要 Python 3.11 或更新版本")
    require(Path(git("rev-parse", "--show-toplevel").decode().strip()).resolve() == Path.cwd(),
            "请从 Mu-Linux 仓库根目录运行")
    removed = inventory()
    server = check(removed)
    client = [sys.executable, HERE / "client/install.py"]
    if not args.server_only:
        if server is None:
            server = FLOOR.read_bytes()
        compare_floor(server, converted=False)
        subprocess.run(client, check=True)
    if not args.apply:
        print("预检结束。加 --apply 执行删除。")
        return
    if not args.server_only:
        subprocess.run(client + ["--apply"], check=True)
        compare_floor(server, converted=True)
    migrate(removed)
    print("请检查 git status 并重新编译。客户端和服务端分开执行，任一端已完成时可以重复运行。")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as exc:
        sys.exit(f"MuLite: {exc.cmd[0]} {exc.cmd[1]} 退出码 {exc.returncode}，请查看上面的报错。")
    except (OSError, ValueError) as exc:
        sys.exit(f"MuLite: {exc}")
