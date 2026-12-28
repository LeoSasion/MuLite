#!/usr/bin/env python3
"""MuLite V5 直达版。默认预检，--apply 执行迁移。"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
PATCH = HERE / 'pk.patch'
CONTENT = Path('client/bin/Client/Content')
AUDIO = CONTENT / 'audio'
DATA = Path('server/MuServer/Data')
ONLY_OLD = (AUDIO / 'music', AUDIO / 'sound/ambient', AUDIO / 'sound/Dances')
TABLES = {DATA / p for p in ('Skill/SkillElect.hit', 'Util/ExperienceTable.txt', 'Util/ResetTable.txt')}
EXTRA = {AUDIO / 'sound/effect' / f'{k}.wav' for k in
         ('eCrow', 'eDownGate', 'eHitCristal', 'eHitGate', 'eHitGate2')}
EXTRA.add(AUDIO / 'sound/interface/iBloodCastle.wav')
EARLY = {AUDIO / 'music/map' / f'{k}.mp3' for k in
         ('Atlans', 'Cathedral', 'Devias', 'Dungeon', 'Icarus', 'Noria', 'lost_tower_b', 'tarkan')}
EARLY.update(AUDIO / 'music/event' / f'{k}.mp3' for k in
             ('DuelArena', 'devil_square_intro', 'devil_square_outro'))
NPC = DATA / 'Npc/Npc.txt'
TOWER = DATA / 'Terrain/LostTower1.lt1'
CLIENT = CONTENT / 'map/04-LostTower/terrain/Floor1.mlt'
V5 = Path('server/tests/LitePvP.cpp')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def git(*args):
    return subprocess.check_output(['git', '--literal-pathspecs', *args])


def safe(p):
    require(not p.is_absolute() and '..' not in p.parts and p.resolve() == p.absolute()
            and not p.is_symlink(), f'拒绝处理符号链接或非常规路径 {p}')


def manifest():
    files = {Path(p): sha for p, sha in json.loads((HERE / 'remove.json').read_text('utf-8')).items()}
    require(len(files) == 142 and (TABLES | EXTRA) <= files.keys(), '清单不完整')
    for p in files:
        require(p in TABLES or p in EXTRA or any(p.is_relative_to(d) for d in ONLY_OLD),
                f'清单路径不在允许范围内 {p}')
        safe(p)
    return files


def pending_files(files):
    """Account for MP3 files excluded by the initial partial checkout."""
    missing = {p for p in files if p.suffix.lower() == '.mp3' and not p.exists()}
    if not missing:
        return files
    # Inspect the tree and index only. Reading a blob would trigger a download.
    require(not git('ls-files', '-z', '--', *missing), '发现未暂存的音乐文件删除，请检查工作树')
    original = {}
    for row in git('ls-tree', '-r', '-z', 'HEAD', '--', *missing).split(b'\0'):
        if row:
            meta, name = row.split(b'\t', 1)
            mode, kind, oid = meta.split()
            if kind == b'blob' and mode.startswith(b'100'):
                original[Path(name.decode('utf-8'))] = oid.decode()
    for p in missing:
        require(not p.is_symlink() and original.get(p) == files[p], f'跳过的音乐文件版本不符 {p}')
    print(f'已核对 {len(missing)} 个无需下载的 MP3 文件。')
    return {p: oid for p, oid in files.items() if p not in missing}


def blob(p):
    b = p.read_bytes()
    return hashlib.sha1(b'blob %d\0' % len(b) + b).hexdigest()


def check_resources(files, base, done=False):
    for folder in ONLY_OLD:
        safe(folder)
        if not folder.exists():
            continue
        require(folder.is_dir(), f'目录异常 {folder}')
        for p in folder.rglob('*'):
            # On a fresh checkout, the map conversion owns 11 other music files.
            earlier = not base and p in EARLY
            require(not p.is_symlink() and (p.is_dir() or p in files or earlier),
                    f'发现清单外文件，保留并停止 {p}')
    if done:
        for p in files:
            require(not p.exists(), f'已删除文件重新出现 {p}')
        for p in (NPC, TOWER, CLIENT, V5):
            require(p.is_file(), f'缺少基础文件 {p}')
        git('apply', '--whitespace=nowarn', '--reverse', '--check', PATCH)
        return
    entries = {}
    for row in git('ls-files', '--stage', '-z', '--', *files).split(b'\0'):
        if not row:
            continue
        meta, name = row.split(b'\t', 1)
        mode, oid, stage = meta.split()
        require(stage == b'0' and mode.startswith(b'100'), f'索引冲突 {name!r}')
        entries[Path(name.decode('utf-8'))] = oid.decode()
    for p, sha in files.items():
        require(p.is_file() and entries.get(p) == sha and blob(p) == sha,
                f'资源缺失或不是原版，保留并停止 {p}')
    git('diff', '--cached', '--quiet', 'HEAD', '--', *files)


def apply(files):
    git('apply', '--check', '--whitespace=error-all', PATCH)
    check_resources(files, True)
    with tempfile.TemporaryDirectory(prefix='.mulite-pk-', dir='.') as work:
        moved = []
        git('apply', '--whitespace=error-all', PATCH)
        try:
            for path in files:
                dest = Path(work) / path
                dest.parent.mkdir(parents=True, exist_ok=True)
                path.rename(dest)
                moved.append((path, dest))
            for folder in ONLY_OLD:
                if folder.exists():
                    for directory in sorted(folder.rglob('*'), key=lambda p: -len(p.parts)):
                        directory.rmdir()
                    folder.rmdir()
            check_resources(files, True, True)
            git('add', '-A', '-f', '--', *files)
        except BaseException:
            for path, dest in reversed(moved):
                path.parent.mkdir(parents=True, exist_ok=True)
                dest.rename(path)
            git('apply', '--whitespace=nowarn', '--reverse', PATCH)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true', help='应用补丁并删除校验过的原版资源')
    opt = parser.parse_args()
    require(sys.version_info >= (3, 11), '需要 Python 3.11 或更高版本')
    require(Path(git('rev-parse', '--show-toplevel').decode().strip()).resolve() == Path.cwd(),
            '请在完整的 Mu-Linux 仓库根目录运行')
    for p in (V5, NPC, TOWER, CLIENT):
        safe(p)
    files = manifest()
    ready = NPC.exists()
    done = V5.exists()
    if not done:
        files = pending_files(files)
    check_resources(files, ready, done)
    if done:
        print('MuLite V5 已安装，源码补丁与资源删除状态核对通过。')
        return
    if not ready:
        print('先检查或安装 V4 双地图与 NPC 基础版本。', flush=True)
        subprocess.run([sys.executable, HERE / 'base/install.py'] + (['--apply'] if opt.apply else []),
                       check=True)
        if not opt.apply:
            print('基础版本预检通过。应用过程中将在各阶段重新核对下一步的补丁。')
            return
    require(all(p.is_file() for p in (NPC, TOWER, CLIENT)), '缺少 V4 基础文件，安装不完整')
    git('apply', '--check', '--whitespace=error-all', PATCH)
    if not opt.apply:
        print(f'V5 预检通过。将从 V4 删除 {len(files)-len(TABLES)} 个音频相关文件和 3 个服务端旧表，并更新双端源码与配置。')
        print('加 --apply 执行。')
        return
    apply(files)
    print('MuLite V5 已完成。删除清单已暂存，请检查工作树和新增文件，重新构建双端。')


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as exc:
        sys.exit(f'安装中止，命令 {exc.cmd[0]} 返回 {exc.returncode}。')
    except (ValueError, OSError) as exc:
        sys.exit(f'安装中止，{exc}')
