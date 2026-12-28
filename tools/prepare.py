#!/usr/bin/env python3
"""在全新的目录中取得 MuLite 所用的 Mu-Linux 双端源码和客户端基础文件。"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = "https://github.com/EmanuelCatania/Mu-Linux.git"
PIN = "2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06"
MUSIC = b"client/bin/Client/Content/audio/music/"
PATTERNS = b"/*\n!/" + MUSIC + b"\n!*.[mM][pP]3\n"


def prepare(target: Path):
    if target.exists() or target.is_symlink():
        raise ValueError(f"目标已存在，未修改 {target}。请用 --dest 指定新目录。")
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".mulite-", dir=target.parent) as tmp:
        checkout = Path(tmp) / "Mu-Linux"

        def git(*args, data=None, read=False):
            result = subprocess.run(["git", "-C", str(checkout), *args], check=True,
                                    input=data, stdout=subprocess.PIPE if read else None)
            return result.stdout

        checkout.mkdir()
        git("init", "-q")
        git("config", "core.autocrlf", "false")
        git("remote", "add", "origin", UPSTREAM)
        git("config", "remote.origin.promisor", "true")
        git("config", "remote.origin.partialclonefilter", "blob:none")
        git("fetch", "--no-tags", "--no-recurse-submodules", "--depth=1",
            "--filter=blob:none", "origin", PIN)
        if git("rev-parse", "FETCH_HEAD", read=True).strip().decode() != PIN:
            raise ValueError("上游提交校验失败")
        git("sparse-checkout", "set", "--no-cone", "--stdin", data=PATTERNS)
        git("checkout", "-q", "--detach", PIN)

        # The map installer checks every tracked path. Stage only the skipped files
        # in this new checkout, without materializing their contents.
        excluded = []
        for entry in git("ls-files", "-t", "-z", read=True).split(b"\0"):
            if not entry:
                continue
            path = entry[2:]
            skip = path.startswith(MUSIC) or path.lower().endswith(b".mp3")
            if entry.startswith(b"S ") != skip:
                raise ValueError(f"检出范围异常 {path!r}")
            if skip:
                excluded.append(path)
        if excluded:
            git("update-index", "--force-remove", "-z", "--stdin",
                data=b"\0".join(excluded) + b"\0")
        git("sparse-checkout", "disable")
        for path in ("client/CMakeLists.txt", "server/CMakeLists.txt",
                     "client/bin/Client/Content/map/maps.toml"):
            if not (checkout / path).is_file():
                raise ValueError(f"缺少上游文件 {path}")
        if target.exists() or target.is_symlink():
            raise ValueError(f"目标已存在，未修改 {target}")
        checkout.rename(target)
    print(f"已就绪 {target} ({PIN[:7]})。跳过 {len(excluded)} 个音频文件。", flush=True)


def install(target):
    for version in ("7.1", "7.2", "7.3"):
        package = ROOT / f"MuLite-V{version}"
        print(f"正在安装 MuLite V{version}", flush=True)
        for args in (("install.py",), ("install.py", "--apply"), ("verify.py",)):
            program, *options = args
            subprocess.run([sys.executable, package / program, *options], cwd=target, check=True)
    print("MuLite V7.3 已通过文件校验。请按 README 构建客户端和服务端。")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dest", type=Path, default=ROOT / "Mu-Linux",
                        help="新建的工作目录，默认 Mu-Linux")
    parser.add_argument("--apply", action="store_true",
                        help="在刚下载的工作树内安装 V7.1、V7.2 和 V7.3，实际删除多余文件并执行校验")
    args = parser.parse_args()
    target = args.dest.absolute()
    try:
        if sys.version_info < (3, 11):
            raise ValueError("需要 Python 3.11 或更新版本")
        if args.apply and not shutil.which("g++"):
            raise ValueError("需要安装 g++，用于生成塔一地形和角色模型")
        prepare(target)
        if args.apply:
            install(target)
        else:
            print("只下载了上游文件，手动安装步骤见 README。")
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"准备失败，{exc}")


if __name__ == "__main__":
    main()
