#!/usr/bin/env python3
"""MuLite V7.1 → V7.2. Run from the root of a V7.1 checkout."""
import argparse, hashlib, json, os, subprocess, sys, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
PATCH = HERE / 'update.patch'
ROOT = Path('client/bin/Client')
RECEIPT = Path('client/tools/mulite-v7-player.json')
SENTINEL = Path('client/src/game/combat/SkillSlots.h')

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
    need(len(before)==172 and len(moved)==5 and len(current)==1856, '清单数量异常')
    need(not set(current).intersection(before) and set(moved)<=set(before) and len(set(moved.values()))==5,'清单路径冲突')
    for k, row in before.items():
        safe(ROOT/k)
        need(k.startswith('Content/item/') and Path(k).suffix.lower() in ('.bmd','.ozj','.ozt','.toml') and row[1],f'清理范围异常 {k}')
    for src,dst in moved.items():
        need(current.get(dst)==before[src] and Path(src).name==Path(dst).name, f'共享贴图不匹配 {dst}')
        safe(ROOT/dst)
    for path in meta['changes']:
        safe(path)
    return meta,current

def verify(meta, current, full=True):
    for path, rows in meta['changes'].items():
        check(path,rows[1])
    for k in meta['assets']:
        check(ROOT/k,None)
    for k,record in current.items():
        if full or k in meta['move'].values():
            check(ROOT/k,record)
    need(sum(k.lower().endswith('.ozj') for k in current)==744,'OZJ 数量异常')
    need(sum(k.lower().endswith('.wav') for k in current)==65,'音效数量异常')
    print('V7.2 校验通过。资源 %d 个，%.2f MiB。'%(len(current),sum(r[0] for r in current.values())/2**20))

def preflight(meta,current):
    for path,rows in meta['changes'].items():
        check(path,rows[0])
    for src,record in meta['assets'].items():
        check(ROOT/src,record)
    for dst in meta['move'].values():
        check(ROOT/dst,None)
        need((ROOT/dst).parent.is_dir(),f'缺少目标目录 {dst}')
    check(ROOT/'Content/player/base/player.bmd',current['Content/player/base/player.bmd'])
    patch('--check')

def apply(meta,current):
    # Keep moved assets available until final verification has passed.
    saved=[]
    backup=Path(tempfile.mkdtemp(prefix='.mulite72-',dir='.'))
    changed=False
    try:
        patch()
        changed=True
        for src,record in meta['assets'].items():
            p=ROOT/src
            check(p,record)
            dest=ROOT/meta['move'][src] if src in meta['move'] else backup/src
            dest.parent.mkdir(parents=True,exist_ok=True)
            need(not dest.exists() and not dest.is_symlink(),f'迁移冲突 {dest}')
            p.rename(dest)
            saved.append((p,dest))
        verify(meta,current,False)
    except BaseException:
        for p,dest in reversed(saved):
            if p.exists() or p.is_symlink():
                raise RuntimeError(f'回滚冲突，保留恢复目录 {backup}')
            dest.rename(p)
        if changed:
            patch('--reverse')
        raise
    finally:
        # Never erase a backup if rollback itself failed.
        if not any(backup.rglob('*')):
            backup.rmdir()
    for p,dest in saved:
        if backup in dest.parents:
            dest.unlink()
    for p in sorted(backup.rglob('*'),key=lambda k:len(k.parts),reverse=True):
        if p.is_dir(): p.rmdir()
    backup.rmdir()
    for p in {p.parent for p,_ in saved}:
        if p.is_dir() and not any(p.iterdir()): p.rmdir()
    axes=ROOT/'Content/item/01-axes'
    if axes.is_dir() and not any(axes.iterdir()): axes.rmdir()

def main():
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('--apply',action='store_true')
    opt=args.parse_args()
    meta,current=plan()
    if safe(SENTINEL).is_file():
        verify(meta,current,False)
        print('已安装，没有重复执行。')
        return
    preflight(meta,current)
    if not opt.apply:
        print('V7.1 预检通过。将删除 167 个客户端资源并迁移 5 张贴图。添加 --apply 执行。')
        return
    apply(meta,current)
    print('工作树已更新。未操作数据库，未自动暂存或提交。请在仓库根目录执行 verify.py。')

if __name__=='__main__':
    try: main()
    except (OSError,ValueError,KeyError,RuntimeError,subprocess.CalledProcessError) as exc:sys.exit(str(exc))
