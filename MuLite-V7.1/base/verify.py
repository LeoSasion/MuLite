#!/usr/bin/env python3
from install import safe,need,ROOT,read,removed,tree,digest,Path,sys,subprocess
def main():
    data=tree()
    need(len(data)==2080 and sum(k.lower().endswith('.wav') for k in data)==65,'清单数量不符')
    keep={ROOT/n:v for n,v in data.items()}
    keep.update({Path(k):(None,h) for k,h in read('base/keep.json').items()})
    for p,(n,h) in keep.items():
        need(safe(p).is_file() and (n is None or p.stat().st_size==n) and (not h or digest(p)==h),f'文件缺失或版本不同 {p}')
    for p in [*removed(),*map(Path,read('base/remove.json'))]:
        need(not safe(p).exists(),f'文件仍存在 {p}')
    for p in ROOT.rglob('*'):
        if p.is_file() and p not in keep and (p.suffix.lower() in {'.mp3','.ttf','.otf','.ttc','.wav'} or '-hd.' in p.name.lower()):
            raise ValueError(f'清单之外的资源 {p}')
    subprocess.run([sys.executable,'client/tools/mulite_maps.py'],check=True)
    total=sum(n for n,h in data.values())
    print(f'V7 资源校验通过。{len(data)} 个文件，{total:,} 字节，{total/1048576:.2f} MiB，65 个 WAV。')
if __name__=='__main__':
    try:main()
    except (ValueError,OSError,KeyError) as e:sys.exit(str(e))
