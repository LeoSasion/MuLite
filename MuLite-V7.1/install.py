#!/usr/bin/env python3
"""MuLite V7.1. Run in the root of a Mu-Linux checkout."""
import argparse, hashlib, json, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = Path('client/bin/Client')
PATCH = HERE/'cleanup.patch'
MARK = Path('client/tools/mulite-v7-player.json')
PLAYER = 'Content/player/base/player.bmd'
LAYERS = Path('client/src/platform/ContentLayers.cpp')

def need(ok, message):
    if not ok:
        raise ValueError(message)

def git(*args):
    return subprocess.check_output(['git','--literal-pathspecs',*args])

def read(name):
    return json.loads((HERE/name).read_text('utf8'))

def safe(p):
    need(not p.is_absolute() and '..' not in p.parts and p.resolve()==p.absolute() and not p.is_symlink(),f'异常路径 {p}')
    return p

def digest(p):
    raw = safe(p).read_bytes()
    return hashlib.sha1(b'blob %d\0'%len(raw)+raw).hexdigest()

def tree(version=''):
    files = read(version+'client.json')
    receipt = json.loads(safe(MARK).read_text('utf8'))
    need(receipt['slots']==[68,69,70,71,73] and receipt['actions']>131,'V7 动作记录异常')
    files[PLAYER] = receipt['player']
    return files

def plans():
    old, new, removed = tree('base/'),tree(),read('remove.json')
    need(len(removed)==57 and len(new)==2023 and set(old)-set(new)==set(removed) and not set(new)-set(old),'清单不一致')
    need({k for k in new if new[k]!=old[k]}=={'Config.ini','Content/skill/models.toml'},'保留内容不一致')
    need(sum(k.lower().endswith('.wav') for k in new)==65,'音效数量不符')
    need(sum(bool(t) for t in removed.values())==47,'重复文件数量不符')
    for k,t in removed.items():
        safe(ROOT/k)
        if t:
            need(t in new and old[k]==new[t] and old[k][1],f'共享文件版本有误 {k}')
        else:
            need(k.startswith(('Content/effect/model/Tama01/','Content/effect/model/AdminSign/','Content/effect/model/GmSign/')), f'移除范围异常 {k}')
    return old,new,removed

def check_file(p, record):
    n,h=record
    need(safe(p).is_file() and p.stat().st_size==n and (not h or digest(p)==h),f'文件缺失或已改动 {p}')

def installed():
    old,new,removed=plans()
    git('apply','--reverse','--check','--whitespace=nowarn',PATCH)
    source=safe(LAYERS).read_text('utf8')
    for k,t in removed.items():
        need(not safe(ROOT/k).exists(),f'残留文件 {k}')
        if t:
            row='{"'+k.removeprefix('Content/')+'", "'+t.removeprefix('Content/')+'"}'
            need(row in source, f'共享映射缺失 {k}')
            check_file(ROOT/t,new[t])
    for k in ('Config.ini','Content/skill/models.toml',PLAYER):
        check_file(ROOT/k,new[k])

def check_index(old, removed):
    paths = [ROOT/k for k in removed]
    rows = git('ls-files','--stage','-z','--',*paths)
    tracked = []
    for row in rows.split(b'\0'):
        if not row: continue
        meta,path = row.split(b'\t',1)
        mode,sha,stage = meta.split()
        p=Path(path.decode())
        need(stage==b'0' and mode.startswith(b'100') and sha.decode()==old[p.relative_to(ROOT).as_posix()][1],f'索引变化 {p}')
        tracked.append(p)
    need(len(tracked)==len(paths),'有未跟踪或已暂存删除的资源，请检查 git status')
    return tracked

def apply(old,removed,tracked):
    moved=[]
    with tempfile.TemporaryDirectory(prefix='.mulite71-',dir='.') as tmp:
        git('apply','--whitespace=error-all',PATCH)
        try:
            for k in removed:
                p=ROOT/k
                check_file(p,old[k])
                dest=Path(tmp)/k
                dest.parent.mkdir(parents=True,exist_ok=True)
                p.rename(dest)
                moved.append((p,dest))
            installed()
            for folder in ('Tama01','AdminSign','GmSign'):
                target=ROOT/'Content/effect/model'/folder
                if target.is_dir() and not any(target.iterdir()): target.rmdir()
            git('add','-u','--',*tracked)
        except BaseException:
            for p,dest in reversed(moved):
                p.parent.mkdir(exist_ok=True,parents=True)
                dest.replace(p)
            git('apply','--reverse','--whitespace=nowarn',PATCH)
            raise

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply',action='store_true')
    opt=parser.parse_args()
    need(sys.version_info>=(3,11),'需要 Python 3.11 或更高版本')
    need(Path(git('rev-parse','--show-toplevel').decode().strip()).resolve()==Path.cwd(),'请在仓库根目录执行')
    if not safe(MARK).is_file():
        subprocess.run([sys.executable,HERE/'base/install.py']+(['--apply'] if opt.apply else []),check=True)
        if not opt.apply:
            print('基础预检完成。应用时将先升级至 V7，再单独核对 V7.1。')
            return
    old,new,removed=plans()
    if 'constexpr SharedAsset sharedAssets[]' in safe(LAYERS).read_text('utf8'):
        installed()
        print('V7.1 已安装。')
        return
    git('apply','--check','--whitespace=error-all',PATCH)
    for k in ('Config.ini','Content/skill/models.toml',PLAYER):
        check_file(ROOT/k,old[k])
    for k,t in removed.items():
        check_file(ROOT/k,old[k])
        if t:
            check_file(ROOT/t,new[t])
            need((ROOT/k).read_bytes()==(ROOT/t).read_bytes(),f'副本内容不同 {k}')
    tracked=check_index(old,removed)
    size=sum(n for n,h in new.values())
    print(f'预检通过。移除 57 个文件，保留 2023 个资源，{size:,} 字节，{size/1048576:.2f} MiB。')
    if not opt.apply:
        print('加 --apply 执行升级。')
        return
    apply(old,removed,tracked)
    print('V7.1 已应用，请执行 verify.py 并重建双端。')

if __name__=='__main__':
    try: main()
    except (ValueError,OSError,KeyError,subprocess.CalledProcessError) as e: sys.exit('安装停止。'+str(e)[:220])
