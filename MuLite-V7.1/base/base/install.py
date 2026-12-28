#!/usr/bin/env python3
"""MuLite V6 双端升级。默认只检查，加 --apply 才更改工作树。"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
PATCH = HERE / 'lite.patch'
CLIENT = Path('client/bin/Client')
CONTENT = CLIENT / 'Content'
DATA = Path('server/MuServer/Data')
V5 = Path('server/tests/LitePvP.cpp')
V6 = DATA / 'Message_Chs.txt'
EXCLUSIVE = (CLIENT / 'System/Font', CONTENT / 'quest', CONTENT / 'text/spn',
             CONTENT / 'text/por', CONTENT / 'text/kor', Path('client/tools/web'),
             Path('client/src/platform/Web/touch'))
PATCH_FILES = (CONTENT / 'text/kor/NPCName.txt', Path('client/tools/web/boot-files.txt'))


def require(condition, why):
    if not condition:
        raise ValueError(why)


def git(*args):
    return subprocess.check_output(['git', '--literal-pathspecs', *args])


def read(file):
    return json.loads((HERE / file).read_text('utf-8'))


def safe(p):
    require(not p.is_absolute() and '..' not in p.parts and not p.is_symlink()
            and p.resolve() == p.absolute(), f'不安全的路径 {p}')
    return p


def blob(p):
    data = p.read_bytes()
    return hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()


def manifest():
    files = {safe(Path(k)): h for k, h in read('remove.json').items()}
    old = {Path(k): safe(Path(v)) for k, v in read('before.json').items()}
    require(len(files) == 1108 and len(old) == 14 and old.keys() <= files.keys(), '清单不完整')
    for p in files:
        valid = (p.is_relative_to(CONTENT) and '-hd.' in p.name.lower()
                 or any(p.is_relative_to(d) for d in EXCLUSIVE)
                 or p.parent == Path('client/src/platform/Web') and p.name in
                 ('WebFiles.cpp', 'WebPage.cpp', 'WebIdentity.h')
                 or p.is_relative_to(DATA) and p.relative_to(DATA).parts[0] in
                 ('Event','EventItemBag','Quest','Text','Message_Spn.txt','Message_Por.txt'))
        require(valid and p not in PATCH_FILES, f'超出清理范围 {p}')
    return files, old


def check_dirs(files, done=False):
    for d in EXCLUSIVE:
        if not safe(d).exists():
            continue
        require(d.is_dir(), f'目录异常 {d}')
        for p in d.rglob('*'):
            require(not p.is_symlink() and (p.is_dir() or not done and (p in files or p in PATCH_FILES)),
                    f'发现非预期文件，保留并停止 {p}')


def check_assets(files, old, early=False):
    check_dirs(files)
    # V3 and V4 relocate fourteen of these textures. Validate both before
    # and after those stages, including a staged move in a V5 working tree.
    paths = {old.get(p,p) if early and not p.exists() else p: h for p,h in files.items()}
    require(len(paths) == len(files), '重定位清单冲突')
    index = {}
    for row in git('ls-files','--stage','-z','--',*paths).split(b'\0'):
        if row:
            meta, key = row.split(b'\t',1)
            mode, sha, stage = meta.split()
            require(stage == b'0' and mode.startswith(b'100'), f'索引冲突 {key!r}')
            index[Path(key.decode('utf-8'))] = sha.decode()
    for p,h in paths.items():
        require(p.is_file() and index.get(p) == h and blob(p) == h, f'文件缺失或内容不同，保留并停止 {p}')
    git('diff','--cached','--quiet','HEAD','--',*(p for p in paths if p not in old))
    if not early:
        # Every HD texture has a standard counterpart. Check it before deletion.
        refs = read('client.json')
        for p in files:
            if '-hd.' not in p.name.lower():
                continue
            twin = safe(p.with_name(p.name.replace('-hd.', '.')))
            key = twin.relative_to(CLIENT).as_posix()
            require(key in refs and twin.is_file() and twin.stat().st_size > 0, f'缺少普通版 {twin}')


def installed(files):
    check_dirs(files, True)
    for p in files:
        require(not p.exists(), f'应已删除 {p}')
    for p in (V5,V6,DATA/'Npc/Npc.txt',CONTENT/'map/04-LostTower/terrain/Floor1.mlt'):
        require(safe(p).is_file(), f'缺少 {p}')
    git('apply','--reverse','--check','--whitespace=nowarn',PATCH)


def apply(files):
    with tempfile.TemporaryDirectory(dir='.',prefix='.mulite-v6-') as tmp:
        moved = []
        git('apply','--whitespace=error-all',PATCH)
        try:
            for p,h in files.items():
                require(safe(p).is_file() and blob(p) == h, f'执行期间文件发生变化 {p}')
                dest = Path(tmp)/p
                dest.parent.mkdir(parents=True,exist_ok=True)
                p.rename(dest)
                moved.append((p,dest))
            installed(files)
            for d in EXCLUSIVE:
                if d.exists():
                    for sub in sorted(d.rglob('*'),key=lambda p:-len(p.parts)):
                        sub.rmdir()
                    d.rmdir()
            git('add','-A','-f','--',*files)
        except BaseException:
            for p,dest in reversed(moved):
                p.parent.mkdir(parents=True,exist_ok=True)
                dest.rename(p)
            git('apply','--reverse','--whitespace=nowarn',PATCH)
            raise


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--apply',action='store_true',help='安装补丁并移除已验证的原始文件')
    opt = args.parse_args()
    require(sys.version_info >= (3,11), '需要 Python 3.11+')
    require(Path(git('rev-parse','--show-toplevel').decode().strip()).resolve()==Path.cwd(),
            '请在完整 Mu-Linux 仓库根目录运行')
    files,old = manifest()
    if safe(V6).exists():
        installed(files)
        print('V6 已安装，补丁及删除清单核对通过。')
        return
    if not safe(V5).is_file():
        check_assets(files,old,True)
        subprocess.run([sys.executable,HERE/'base/install.py']+(['--apply'] if opt.apply else []),check=True)
        if not opt.apply:
            print('初步检查通过。--apply 将先安装基础版本，逐阶段核对后再执行 V6。')
            return
    git('apply','--check','--whitespace=error-all',PATCH)
    check_assets(files,old)
    if not opt.apply:
        print('V6 预检通过。--apply 会应用双端补丁并移除 1,108 个清单文件，含全部随包字体和高清副本。')
        return
    apply(files)
    print('V6 完成，清单删除已暂存。请运行 verify.py 并重新构建双端及启动器。')


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as err:
        sys.exit(f'安装中止，{err.cmd[0]} 返回 {err.returncode}。')
    except (OSError,ValueError) as err:
        sys.exit(f'安装中止，{err}')
