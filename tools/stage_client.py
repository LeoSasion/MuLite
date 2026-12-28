#!/usr/bin/env python3
"""按 client.json 生成独立的客户端资源目录。"""
import argparse
from contextlib import ExitStack
import hashlib
import json
import ntpath
from pathlib import Path, PureWindowsPath
import re
import stat
import sys


def safe(path):
    """检查所有父目录，包括 Windows 联接点。"""
    for p in (*reversed(path.parents), path):
        try:
            info = p.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(info.st_mode) or getattr(info, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError(f'拒绝符号链接或重解析点 {p}')
    return path.resolve()


def entries(pairs):
    reserved = getattr(ntpath, 'isreserved', lambda part: PureWindowsPath(part).is_reserved())
    files = {}
    for name, row in pairs:
        if (not name or '\\' in name or ':' in name or
                any(not part or part.endswith((' ', '.')) or reserved(part)
                    for part in name.split('/'))):
            raise ValueError(f'清单路径异常 {name!r}')
        if name in files or not isinstance(row, list) or len(row) != 2:
            raise ValueError(f'清单重复或格式异常 {name!r}')
        size, oid = row
        if (type(size) is not int or size < 0 or
                (oid is not None and (type(oid) is not str or not re.fullmatch('[0-9a-f]{40}', oid)))):
            raise ValueError(f'清单长度或哈希异常 {name!r}')
        files[name] = row
    return files


def stage(source, output, manifest):
    src, dst = safe(source.absolute()), safe(output.absolute())
    if not src.is_dir():
        raise ValueError(f'找不到资源目录 {src}')
    if dst.is_relative_to(src) or (dst.exists() and (not dst.is_dir() or any(dst.iterdir()))):
        raise ValueError(f'目标必须位于资源目录外，且为新目录或空目录 {dst}')
    files = json.loads(safe(manifest.absolute()).read_text('utf-8'), object_pairs_hook=entries)
    player = 'Content/player/base/player.bmd'
    if not isinstance(files, dict) or player not in files:
        raise ValueError('清单缺少角色模型或格式错误')
    receipt = safe(src.parent.parent / 'tools/mulite-v7-player.json')
    if json.loads(receipt.read_text('utf8'))['player'] != files[player]:
        raise ValueError('角色模型记录与发布清单不一致')

    total = unchecked = 0
    with ExitStack() as undo:
        for name, (size, oid) in files.items():
            path = safe(src / name)
            if not path.is_file():
                raise ValueError(f'缺少资源 {name}')
            data = path.read_bytes()
            if len(data) != size:
                raise ValueError(f'长度不符 {name}，应为 {size} 字节，实际 {len(data)}')
            digest = hashlib.sha1(b'blob %d\0' % size + data).hexdigest()
            if oid is not None and digest != oid:
                raise ValueError(f'Git 哈希不符 {name}，应为 {oid}，实际 {digest}')
            total += size
            unchecked += oid is None

            target = dst / name
            safe(target)
            for directory in reversed(target.parents):
                if not directory.exists():
                    directory.mkdir()
                    undo.callback(directory.rmdir)
            with target.open('xb') as out:
                undo.callback(target.unlink)
                out.write(data)
        undo.pop_all()
    print(f'已生成 {dst}，共 {len(files)} 个文件，逻辑大小 {total:,} 字节。')
    if unchecked:
        print(f'清单中 {unchecked} 个文件没有参考哈希，仅校验了长度。')


def main(manifest):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='新目录或空目录')
    parser.add_argument('--source', type=Path, default=Path('client/bin/Client'),
                        help='资源目录，默认使用当前仓库的 client/bin/Client')
    args = parser.parse_args()
    try:
        stage(args.source, args.output, manifest)
    except (ValueError, OSError, KeyError, TypeError) as exc:
        sys.exit(f'生成中止，{exc}')


if __name__ == '__main__':
    main(Path(__file__).resolve().parents[1] / 'release/client.json')
