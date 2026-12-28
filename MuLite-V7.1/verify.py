#!/usr/bin/env python3
from install import ROOT, Path, sys, subprocess, installed, need, read, safe, tree, digest, check_file

def main():
    installed()
    files=tree()
    for k,row in files.items():
        check_file(ROOT/k,row)
    for k,h in read('base/base/keep.json').items():
        need(digest(Path(k))==h,f'道具或技能数据不一致 {k}')
    for table in ('base/remove.json','base/base/remove.json'):
        for name in read(table):
            need(not safe(Path(name)).exists(),f'旧版文件残留 {name}')
    for p in ROOT.rglob('*'):
        if p.is_file() and p.relative_to(ROOT).as_posix() not in files:
            need(p.suffix.lower() not in {'.mp3','.ttf','.otf','.ttc','.wav'} and '-hd.' not in p.name.lower(),f'额外资源 {p}')
    subprocess.run([sys.executable,'client/tools/mulite_maps.py'],check=True)
    total=sum(n for n,h in files.values())
    print(f'V7.1 核对通过。{len(files)} 个文件，{total:,} 字节，{total/1048576:.2f} MiB，65 个 WAV。')

if __name__=='__main__':
    try: main()
    except (ValueError,OSError,KeyError,subprocess.CalledProcessError) as e: sys.exit(str(e)[:220])
