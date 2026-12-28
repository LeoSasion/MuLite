#!/usr/bin/env python3
"""在 Mu-Linux 仓库根目录运行。默认只检查补丁能否应用。"""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
TOOL = Path("client/tools/mulite_maps.py")
BACKUP = Path("client/bin/Client.mulite-backup")
V1 = "6c3d696ab63582ed2830e6f69f6d28b4aebeadfc6783a26d617e1bb71fc5c6d5"
V2 = "453e9618f70a0e9010821af8ef7f9102a85414843d8ab675890c1f1d6831881b"


def signature():
    if not TOOL.is_file():
        return None
    if TOOL.is_symlink():
        raise ValueError("请先检查迁移脚本所在的符号链接。")
    return hashlib.sha256(TOOL.read_bytes().replace(b"\r\n", b"\n")).hexdigest()


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--apply", action="store_true", help="安装源码补丁并实际删除多余地图资源")
    apply = args.parse_args().apply
    if sys.version_info < (3, 11):
        raise ValueError("请使用 Python 3.11 或更新版本。")
    root = subprocess.check_output(["git", "rev-parse", "--show-toplevel"], text=True).strip()
    if Path(root).resolve() != Path.cwd() or not Path("client/CMakeLists.txt").is_file():
        raise ValueError("请在包含 client 的 Mu-Linux 仓库根目录运行。")
    if Path("client/bin/Client/Content").resolve() != Path("client/bin/Client/Content").absolute():
        raise ValueError("请使用本地资源目录，移除符号链接后再运行。")

    version = signature()
    if version not in (None, V1, V2):
        raise ValueError("现有迁移脚本有改动或版本未知，已停止以保护本地修改。")
    old = BACKUP.exists() or BACKUP.is_symlink()
    if old and (version != V1 or BACKUP.is_symlink()):
        raise ValueError("发现无法确认来源的旧备份，请单独核对后再迁移。")
    if version != V2:
        patch = HERE / ("from-v1.patch" if version == V1 else "from-upstream.patch")
        print("检查", patch.name, flush=True)
        subprocess.run(["git", "apply", "--check", patch], check=True)
        if old:
            print("检测到上一版备份。安装时会先用原脚本恢复，再执行裁剪。", flush=True)
    if not apply:
        print("源码检查通过。加 --apply 后将编译转换器、校验资源、删除旧地图并暂存资源改动。")
        return

    if old:
        subprocess.run([sys.executable, TOOL, "--restore"], check=True)
    patched = False
    try:
        if version != V2:
            subprocess.run(["git", "apply", patch], check=True)
            patched = True
        if signature() != V2:
            raise ValueError("迁移脚本校验失败。")
        subprocess.run([sys.executable, TOOL, "--apply"], check=True)
    except (OSError, ValueError, subprocess.CalledProcessError, KeyboardInterrupt):
        floor = Path("client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt")
        if patched and not floor.exists():
            subprocess.run(["git", "apply", "--reverse", patch], check=True)
            print("已撤销本次源码补丁。", file=sys.stderr)
        if old:
            print("旧备份已还原至 Content/map。", file=sys.stderr)
        raise
    print("完成。请检查 git status 后重新构建客户端，未创建提交。")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"MuLite: {exc}")
