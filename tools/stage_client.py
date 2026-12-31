#!/usr/bin/env python3
"""按统一清单导出或核验 PC 和网页客户端资源。"""
import argparse
from contextlib import ExitStack
import hashlib
import json
import ntpath
from pathlib import Path, PureWindowsPath
import re
import stat
import sys


MANIFEST = Path(__file__).resolve().parents[1] / 'release/client.json'
FLOOR = 'Content/map/04-LostTower/terrain/Floor1.mlt'
PLAYER = 'Content/player/base/player.bmd'


def checked_stat(path, *, undo=None):
    """检查各级链接和 Windows 联接点。导出时同时创建缺少的父目录。"""
    for p in (*reversed(path.parents), path):
        try:
            info = p.lstat()
        except FileNotFoundError:
            if undo is not None and p != path:
                p.mkdir()
                undo.callback(p.rmdir)
            info = None
            continue
        if stat.S_ISLNK(info.st_mode) or getattr(info, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError(f'拒绝符号链接或重解析点 {p}')
    return info


def safe(path):
    checked_stat(path)
    return path.resolve()


def entries(pairs):
    reserved = getattr(ntpath, 'isreserved', lambda part: PureWindowsPath(part).is_reserved())
    files = {}
    seen = set()
    for name, row in pairs:
        if (not name or '\\' in name or ':' in name or
                any(not part or part.endswith((' ', '.')) or reserved(part)
                    for part in name.split('/'))):
            raise ValueError(f'清单路径异常 {name!r}')
        if name.casefold() in seen or not isinstance(row, list) or len(row) != 2:
            raise ValueError(f'清单重复或格式异常 {name!r}')
        seen.add(name.casefold())
        size, oid = row
        pattern = r'mlt1:[0-9a-f]{64}' if name == FLOOR else r'[0-9a-f]{40}'
        if (type(size) is not int or size < 0 or
                type(oid) is not str or not re.fullmatch(pattern, oid)):
            raise ValueError(f'清单长度或哈希异常 {name!r}')
        files[name] = row
    return files


def load_manifest(manifest=MANIFEST):
    files = json.loads(safe(manifest.absolute()).read_text('utf-8'), object_pairs_hook=entries)
    if not isinstance(files, dict) or PLAYER not in files or FLOOR not in files:
        raise ValueError('清单缺少角色模型或地形')
    return files


def blob_digest(size):
    return hashlib.sha1(b'blob %d\0' % size)


def fingerprint(name, data):
    if name == FLOOR:
        # RGB comes from a locally decoded JPEG and may vary across compilers.
        # Cover every other byte including both tile layers and every object.
        end = 4 + 12690 * 8
        if len(data) != end + 2 + 921 * 30 or data[:4] != b'MLT1':
            raise ValueError('失落之塔地形结构异常')
        masked = bytearray(data)
        for i in range(5, 8):
            masked[4+i:end:8] = bytes(12690)
        return 'mlt1:' + hashlib.sha256(masked).hexdigest()
    digest = blob_digest(len(data))
    digest.update(data)
    return digest.hexdigest()


def checked_bytes(root, name, expected, *, verify_only=False):
    # root was resolved once and entries() rejects absolute paths and "..".
    # Recheck all links at each access, reusing the final lstat for type/size.
    path = root / name
    info = checked_stat(path)
    if info is None or not stat.S_ISREG(info.st_mode) or info.st_size != expected[0]:
        raise ValueError(f'资源缺失或长度异常 {name}')
    if verify_only and name != FLOOR and info.st_size > 256 * 1024:
        # Hash large models in chunks. Export still receives the checked bytes.
        with path.open('rb') as src:
            digest = hashlib.file_digest(src, lambda: blob_digest(info.st_size))
        data = None
        valid = digest.hexdigest() == expected[1]
    else:
        data = path.read_bytes()
        valid = len(data) == expected[0] and fingerprint(name, data) == expected[1]
    if not valid:
        raise ValueError(f'资源内容与清单不符 {name}')
    return data


def verify_client(root, manifest=MANIFEST):
    root = safe(root.absolute())
    files = load_manifest(manifest)
    # Validate each entry once. checked_bytes still checks every parent
    # for links immediately before reading a file. Never descend into a link.
    remaining = files.copy()
    directories = [root]
    while directories:
        for path in directories.pop().iterdir():
            name = path.relative_to(root).as_posix()
            expected = remaining.pop(name, None)
            if expected is not None:
                checked_bytes(root, name, expected, verify_only=True)
            elif (info := checked_stat(path)) and stat.S_ISDIR(info.st_mode):
                directories.append(path)
            else:
                raise ValueError(f'发布清单以外的文件 {path}')
    if remaining:
        raise ValueError(f'资源缺失 {min(remaining)}')
    return files


def stage(source, output, manifest=MANIFEST):
    src, dst = safe(source.absolute()), safe(output.absolute())
    if not src.is_dir():
        raise ValueError(f'找不到资源目录 {src}')
    if dst.is_relative_to(src) or (dst.exists() and (not dst.is_dir() or any(dst.iterdir()))):
        raise ValueError(f'目标必须位于资源目录外，且为新目录或空目录 {dst}')
    files = load_manifest(manifest)
    receipt = safe(src.parent.parent / 'tools/mulite-v7-player.json')
    if json.loads(receipt.read_text('utf8'))['player'] != files[PLAYER]:
        raise ValueError('角色模型记录与发布清单不一致')

    total = 0
    with ExitStack() as undo:
        for name, expected in files.items():
            data = checked_bytes(src, name, expected)
            total += len(data)

            target = dst / name
            checked_stat(target, undo=undo)
            with target.open('xb') as out:
                undo.callback(target.unlink)
                out.write(data)
        undo.pop_all()
    print(f'已生成 {dst}，共 {len(files)} 个文件，逻辑大小 {total:,} 字节。')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='资源目录，导出时须为新目录或空目录')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--verify', action='store_true', help='严格核对已导出目录，拒绝额外文件')
    mode.add_argument('--source', type=Path, default=Path('client/bin/Client'),
                      help='导出来源，默认使用当前仓库的 client/bin/Client')
    args = parser.parse_args()
    try:
        if args.verify:
            print(f'已核对 {len(verify_client(args.output))} 项客户端资源')
        else:
            stage(args.source, args.output)
    except (ValueError, OSError, KeyError, TypeError) as exc:
        sys.exit(f'客户端资源处理失败，{exc}')


if __name__ == '__main__':
    main()
