#!/usr/bin/env python3
"""在 Git 工作树中核对 V6 原始资源。只读，不做修复或覆盖。"""
from install import CLIENT, HERE, V6, blob, read, safe, manifest, check_dirs
from pathlib import Path
import subprocess
import sys


def main():
    if not safe(V6).is_file():
        sys.exit('请从已安装 V6 的仓库根目录执行。')
    files,_ = manifest()
    check_dirs(files,True)
    client = read('client.json')
    kept = {CLIENT/k:v for k,v in client.items()}
    kept.update({Path(k):(None,h) for k,h in read('keep.json').items()})
    removed = set(files) | {Path(k) for k in read('base/remove.json')}
    removed |= {Path(k) for k in read('base/base/assets.json')['remove']}
    errors = 0
    for p,(n,h) in kept.items():
        if not safe(p).is_file():
            print('缺失',p)
        elif (n is not None and p.stat().st_size != n) or (h and blob(p) != h):
            print('版本不同',p)
        else:
            continue
        errors += 1
    for p in sorted(removed):
        if safe(p).exists():
            errors += 1
            print('仍存在',p)
    for p in CLIENT.rglob('*'):
        if p not in kept and p.is_file() and (p.suffix.lower() in {'.ttf','.otf','.ttc','.otc','.mp3'}
                                              or '-hd.' in p.name.lower()):
            errors += 1
            print('额外的旧资源',p)
    if errors:
        sys.exit(f'共 {errors} 处差异。自定义配置或换行符也会造成差异。未修改文件。')
    subprocess.run([sys.executable,'client/tools/mulite_maps.py'],check=True)
    total = sum(v[0] for v in client.values())
    print(f'通过。{len(client)} 个客户端文件，共 {total:,} 字节，{total/1048576:.2f} MiB。')
    print('另通过服务端物品、装备选项、技能和特效清单检查。')


if __name__=='__main__':
    try:
        main()
    except (ValueError,OSError,subprocess.CalledProcessError) as err:
        sys.exit(f'核对中止，{err}')
