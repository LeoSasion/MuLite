#!/usr/bin/env python3
"""MuLite V7.2 → V7.3. Run from the root of a V7.2 checkout."""
import argparse, hashlib, json, subprocess, sys, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
PATCH = HERE / 'update.patch'
ROOT = Path('client/bin/Client')
RECEIPT = Path('client/tools/mulite-v7-player.json')
SENTINEL = Path('server/Source/MuServer/GameServer/GuestSession.h')

def need(condition, message):
    if not condition:
        raise ValueError(message)

def safe(path):
    path = Path(path)
    need(not path.is_absolute() and '..' not in path.parts and path.resolve() == path.absolute() and not path.is_symlink(), f'不安全的路径 {path}')
    return path

def read(filename):
    return json.loads((HERE/filename).read_text('utf8'))

def digest(path):
    data = path.read_bytes()
    return hashlib.sha1(b'blob %d\0'%len(data) + data).hexdigest()

def check(path, record):
    path = safe(path)
    if record is None:
        need(not path.exists(), f'路径已有文件 {path}')
    else:
        size, expected = record
        need(path.is_file() and path.stat().st_size == size and (not expected or digest(path) == expected),f'缺失或版本不符 {path}')

def patch(*flags):
    subprocess.run(['git','apply',*flags,('--whitespace=nowarn' if '--reverse' in flags else '--whitespace=error-all'),str(PATCH)],check=True)

def plan():
    need(Path(subprocess.check_output(['git','rev-parse','--show-toplevel']).decode().strip()).resolve()==Path.cwd(),'请在 Git 仓库根目录运行')
    meta = read('upgrade.json')
    need(digest(PATCH) == meta['patch'], '补丁已变动')
    current = read('client.json')
    receipt = json.loads(safe(RECEIPT).read_text('utf8'))
    need(receipt['slots']==[68,69,70,71,73] and receipt['actions']>131,'缺少 V7 角色动作记录')
    current['Content/player/base/player.bmd'] = receipt['player']
    before, moved = meta['assets'], meta['move']
    need(len(before) == 316 and len(moved) == 11 and len(current) == 1551, '客户端资源数量异常')
    need(before.keys().isdisjoint(current) and moved.keys() <= before.keys()
         and len(set(moved.values())) == len(moved), '资源清单路径冲突')
    for k, row in before.items():
        safe(ROOT/k)
        need(k.startswith(('Content/map/00-Lorencia/', 'Content/ui/login/')) or
             k in ('Content/ui/loading/Everyone.OZJ', 'Content/ui/loading/Webzenlogo.ozj'),
             f'超出地图和登录资源范围 {k}')
        need(row[1], f'缺少清理前哈希 {k}')
    for src, dst in moved.items():
        need(current.get(dst) == before[src] and Path(src).name == Path(dst).name,
             f'共用贴图不匹配 {dst}')
        safe(ROOT/dst)
    need(meta['terrain'] == {'server/MuServer/Data/Terrain/Terrain1.att':
                              [65539,'925876bf4186e6ddcd0a2febfae9ad6d86cb3f44']},
         '服务端地形不匹配')
    retired = meta['retired']
    need(len(retired) == 26 and retired.keys().isdisjoint(meta['changes']),
         '废弃代码清单与源码补丁冲突')
    for name, (size, oid) in retired.items():
        path = safe(name)
        code = name.startswith(('client/src/', 'server/Source/MuServer/GameServer/'))
        config = name.startswith('server/MuServer/Data/Maps/00-Lorencia/')
        need((code and path.suffix in ('.cpp', '.h')) or (config and path.suffix == '.toml')
             or name == 'client/tests/CharacterCreationPointer.py', f'超出清理范围 {name}')
        need(size > 0 and oid and len(oid) == 40, f'缺少原文件校验信息 {name}')
    for path in meta['changes']:
        safe(path)
    return meta, current


def relocations(meta):
    for src, record in meta['assets'].items():
        target = ROOT/meta['move'][src] if src in meta['move'] else None
        yield ROOT/src, record, target
    for group in ('terrain', 'retired'):
        for src, record in meta[group].items():
            yield Path(src), record, None


def verify(meta, current):
    for path, rows in meta['changes'].items():
        check(path, rows[1])
    for src, _, _ in relocations(meta):
        check(src, None)
    for k, record in current.items():
        check(ROOT/k, record)
    need(sum(k.lower().endswith('.ozj') for k in current) == 622, 'OZJ 数量异常')
    need(sum(k.lower().endswith('.wav') for k in current) == 65, '音效数量异常')
    print('V7.3 校验通过。资源 %d 个，%.2f MiB。' %
          (len(current), sum(r[0] for r in current.values()) / 2**20))


def preflight(meta, current):
    for path, rows in meta['changes'].items():
        check(path, rows[0])
    for src, record, dst in relocations(meta):
        check(src, record)
        if dst is not None:
            check(dst, None)
    for k, record in current.items():
        if k not in meta['move'].values() and str(ROOT/k) not in meta['changes']:
            check(ROOT/k, record)
    patch('--check')


def apply(meta, current):
    saved = []
    created = []
    backup = Path(tempfile.mkdtemp(prefix='.mulite73-', dir='.')).resolve().relative_to(Path.cwd())
    changed = False
    try:
        patch()
        changed = True
        for src, record, target in relocations(meta):
            check(src, record)
            dest = target if target is not None else backup/src
            safe(dest)
            for directory in reversed(dest.parents):
                if not directory.exists():
                    directory.mkdir()
                    if target is not None:
                        created.append(directory)
            check(dest, None)
            src.rename(dest)
            saved.append((src, dest))
        verify(meta, current)
    except BaseException:
        for src, dest in reversed(saved):
            if src.exists() or src.is_symlink():
                raise RuntimeError(f'回滚冲突，保留恢复目录 {backup}')
            dest.rename(src)
        if changed:
            patch('--reverse')
        for directory in reversed(created):
            if directory.is_dir() and not any(directory.iterdir()):
                directory.rmdir()
        raise
    else:
        for _, dest in saved:
            if backup in dest.parents:
                dest.unlink()
    finally:
        # Keep a nonempty backup for recovery if rollback was interrupted.
        for path in sorted(backup.rglob('*'), key=lambda p: len(p.parts), reverse=True):
            if path.is_dir() and not any(path.iterdir()):
                path.rmdir()
        if not any(backup.iterdir()):
            backup.rmdir()

    # Only remove empty resource directories and the retired map folder.
    old_map = Path('server/MuServer/Data/Maps/00-Lorencia')
    for src, _ in saved:
        directory = src.parent
        while ROOT in directory.parents or directory == old_map:
            if not directory.is_dir() or any(directory.iterdir()):
                break
            directory.rmdir()
            directory = directory.parent


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--apply', action='store_true')
    opt = args.parse_args()
    meta, current = plan()
    if safe(SENTINEL).is_file():
        if digest(SENTINEL) == 'c768bfbac226f61a5fe8df0782bac92fdb28c331':
            sys.exit('检测到早期 V7.3，未修改文件。请在 MuLite 根目录运行 python3 tools/prepare.py --dest Mu-Linux-clean --apply。')
        verify(meta, current)
        print('已安装，没有重复执行。')
        return
    preflight(meta, current)
    if not opt.apply:
        print('V7.2 预检通过。将删除 305 个客户端资源、迁移 11 张贴图，移除服务端旧地形及 26 个旧源码、配置和测试文件。添加 --apply 执行。')
        return
    apply(meta, current)
    print('工作树已更新。未操作数据库，未自动暂存或提交。')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
