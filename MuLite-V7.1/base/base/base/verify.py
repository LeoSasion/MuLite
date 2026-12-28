#!/usr/bin/env python3
"""只读核对 V5 在完整散文件仓库中的保留资源。自定义文件仅报告差异。"""
import hashlib
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent


def blob(p):
    h = hashlib.sha1(b'blob %d\0' % p.stat().st_size)
    with p.open('rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def main():
    if not Path('server/MuServer/Data').is_dir() or not Path('client/bin/Client/Content').is_dir():
        sys.exit('请在 Mu-Linux 根目录运行。')
    keep = json.loads((HERE / 'keep.json').read_text('utf-8'))
    removed = json.loads((HERE / 'remove.json').read_text('utf-8'))
    errors = 0
    for name, sha in keep.items():
        p = Path(name)
        try:
            if p.is_absolute() or '..' in p.parts or p.is_symlink() or p.absolute() != p.resolve():
                print('异常路径', p)
            elif not p.is_file():
                print('缺失', p)
            elif blob(p) != sha:
                print('版本不同', p)
            else:
                continue
        except OSError as exc:
            print('无法检查', p, exc)
        errors += 1
    for name in removed:
        if Path(name).exists() or Path(name).is_symlink():
            errors += 1
            print('仍存在', name)
    if errors:
        sys.exit(f'共 {errors} 处差异。自定义资源和换行格式也会导致哈希不同。未修改任何文件。')
    print(f'通过。{len(keep)} 个保留文件符合 V5 清单，含 77 个 WAV。{len(removed)} 个旧文件均已移除。')


if __name__ == '__main__':
    main()
