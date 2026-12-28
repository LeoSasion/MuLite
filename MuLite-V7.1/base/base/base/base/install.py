#!/usr/bin/env python3
"""在完整 Mu-Linux 根目录预检或安装 MuLite V4。"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
PATCH = HERE / 'npc.patch'
DATA = Path('server/MuServer/Data')
CONTENT = Path('client/bin/Client/Content')
OLD = (CONTENT / 'monster', CONTENT / 'audio/sound/monster')
NEW = (CONTENT / 'npc', CONTENT / 'audio/sound/effect', CONTENT / 'effect/sprite')
NPC = DATA / 'Npc/Npc.txt'
BASELINE = DATA / 'Terrain/LostTower1.lt1'
CLIENT = CONTENT / 'map/04-LostTower/terrain/Floor1.mlt'


def require(condition, message):
    if not condition:
        raise ValueError(message)


def git(*args, **kwargs):
    return subprocess.run(['git', '--literal-pathspecs', *args], check=True,
                          stdout=subprocess.PIPE, **kwargs).stdout


def safe(path):
    require(not path.is_absolute() and '..' not in path.parts and
            path.absolute() == path.resolve() and not path.is_symlink(), f'不处理非本地路径 {path}')


def blob(p):
    data = p.read_bytes()
    return hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()


def manifest():
    rows = json.loads((HERE / 'assets.json').read_text('utf-8'))
    assets = {Path(k): v for k, v in rows['remove'].items()}
    moves = {Path(k): Path(v) for k, v in rows['move'].items()}
    require(set(moves) <= assets.keys() and len(moves) == len(set(moves.values())), '资源迁移清单冲突')
    for p in assets:
        require(any(p.is_relative_to(d) for d in OLD) or p.parent == DATA / 'EventItemBag',
                f'清单路径超出范围 {p}')
    for p in moves.values():
        require(any(p.is_relative_to(d) for d in NEW), f'迁移目标超出范围 {p}')
    return assets, moves


def preflight(assets, moves, done):
    for p in (NPC, BASELINE, CLIENT, *OLD, *assets, *moves.values()):
        safe(p)
    if done:
        for p in (*OLD, *assets):
            require(not p.exists(), f'旧资源已重新出现 {p}')
        for src, dst in moves.items():
            require(dst.is_file() and blob(dst) == assets[src], f'共享资源损坏或缺失 {dst}')
        require(BASELINE.is_file() and CLIENT.is_file(), '缺少双端塔一地形')
        git('apply', '--whitespace=nowarn', '--check', '--reverse', PATCH)
        return
    for root in OLD:
        require(root.is_dir(), f'缺少原版目录 {root}')
        for path in root.rglob('*'):
            require(not path.is_symlink() and (path.is_dir() or path in assets),
                    f'发现清单外资源，保留并停止 {path}')
    index = {}
    for row in git('ls-files', '-s', '-z', '--', *assets, *moves.values()).split(b'\0'):
        if not row:
            continue
        meta, path = row.split(b'\t', 1)
        mode, oid, stage = meta.split()
        require(stage == b'0' and mode.startswith(b'100'), f'索引冲突 {path!r}')
        index[Path(path.decode())] = oid.decode()
    for p, sha in assets.items():
        require(p.is_file() and index.get(p) == sha and blob(p) == sha, f'资源缺失或不是原版，保留并停止 {p}')
    for p in moves.values():
        require(not p.exists() and p not in index, f'目标已存在 {p}')
    git('diff', '--quiet', '--cached', 'HEAD', '--', *assets, *moves.values())


def migrate(assets, moves):
    git('apply', '--check', PATCH)
    preflight(assets, moves, False)
    with tempfile.TemporaryDirectory(prefix='.mulite-npcs-', dir='.') as tmp:
        backup = Path(tmp)
        moved = []
        git('apply', PATCH)
        try:
            for src in assets:
                dst = moves.get(src, backup / src)
                require(not dst.exists() and not dst.is_symlink(), f'目标路径已存在 {dst}')
                dst.parent.mkdir(parents=True, exist_ok=True)
                src.rename(dst)
                moved.append((src, dst))
            for root in OLD:
                for d in sorted(root.rglob('*'), key=lambda p: -len(p.parts)):
                    d.rmdir()
                root.rmdir()
            preflight(assets, moves, True)
            git('add', '-A', '-f', '--', *assets, *moves.values())
        except BaseException:
            for src, dst in reversed(moved):
                src.parent.mkdir(parents=True, exist_ok=True)
                dst.rename(src)
            git('apply', '--whitespace=nowarn', '--reverse', PATCH)
            raise


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--apply', action='store_true', help='执行源码改造并物理删除已核对的旧资源')
    opt = args.parse_args()
    require(sys.version_info >= (3, 11), '请使用 Python 3.11+')
    require(Path(git('rev-parse', '--show-toplevel').decode().strip()).resolve() == Path.cwd(),
            '请在 Mu-Linux 根目录运行')
    assets, moves = manifest()
    done = NPC.exists()
    preflight(assets, moves, done)
    if done:
        print('MuLite V4 已安装。补丁及共享资源核对通过。')
        return
    if not (BASELINE.is_file() and CLIENT.is_file()):
        print('将先应用双地图改动，再安装 NPC 版本。', flush=True)
        subprocess.run([sys.executable, HERE / 'maps/install.py'] + (['--apply'] if opt.apply else []),
                       check=True)
        if not opt.apply:
            print('基础地图预检通过。NPC 补丁会在基础地图安装后再次检查。')
            return
    git('apply', '--check', PATCH)
    if not opt.apply:
        print(f'V4 预检通过。将迁移 {len(moves)} 个共享文件，删除 {len(assets)-len(moves)} 个资源或掉落表并更新源码。')
        print('加 --apply 执行。')
        return
    migrate(assets, moves)
    print('MuLite V4 完成。仅暂存资源变动，请检查源码、配置及未跟踪文件，重新构建两端。')


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as exc:
        sys.exit(f'MuLite 安装中止，{exc.cmd[0]} 退出码 {exc.returncode}。')
    except (OSError, ValueError) as exc:
        sys.exit(f'MuLite 安装中止，{exc}')
