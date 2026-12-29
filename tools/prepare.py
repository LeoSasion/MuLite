#!/usr/bin/env python3
"""一次性下载固定上游提交，自动整合 MuLite；不覆盖旧工作树。"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from install import ROOT, M, git, apply_fresh


def skip_paths():
    return set(M["remove"]) - set(M["inputs"]) - set(M["moves"])


def escape(path):
    # Non-cone sparse-checkout uses gitignore-style patterns.
    return "".join("\\"+c if c in "\\[]*?" or (c == " " and i == len(path)-1) else c for i,c in enumerate(path))


def init(checkout):
    checkout.mkdir()
    git(checkout, "init", "-q")
    git(checkout, "config", "core.autocrlf", "false")
    (checkout / ".git/info/attributes").write_text("* -text !eol\n", encoding="ascii")


def checkout_sparse(checkout):
    skipped = skip_paths()
    patterns = "/*\n" + "".join("!/"+escape(p)+"\n" for p in sorted(skipped))
    git(checkout, "sparse-checkout", "set", "--no-cone", "--stdin", data=patterns.encode())
    git(checkout, "checkout", "-q", "--detach", M["upstream"])
    indexed = {os.fsdecode(row[2:]) for row in git(checkout, "ls-files", "-t", "-z").split(b"\0")
               if row.startswith(b"S ")}
    if indexed != skipped:
        raise ValueError(f"检出范围异常：多跳过 {sorted(indexed-skipped)[:8]}；少跳过 {sorted(skipped-indexed)[:8]}")
    git(checkout, "update-index", "--force-remove", "-z", "--stdin",
        data=b"\0".join(os.fsencode(p) for p in skipped) + b"\0")
    git(checkout, "sparse-checkout", "disable")
    print(f"跳过 {len(skipped)} 个退役文件（含全部音乐），无需下载它们的内容。", flush=True)


def prepare(target):
    if target.exists() or target.is_symlink():
        raise ValueError(f"目标已存在，未修改 {target}；请使用 --dest 新目录。")
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".mulite-", dir=target.parent) as tmp:
        checkout = Path(tmp) / "Mu-Linux"
        init(checkout)
        git(checkout, "remote", "add", "origin", M["upstream_url"])
        git(checkout, "config", "remote.origin.promisor", "true")
        git(checkout, "config", "remote.origin.partialclonefilter", "blob:none")
        git(checkout, "fetch", "--no-tags", "--no-recurse-submodules", "--depth=1", "--filter=blob:none", "origin", M["upstream"])
        if git(checkout, "rev-parse", "FETCH_HEAD").decode().strip() != M["upstream"]:
            raise ValueError("上游提交校验失败")
        checkout_sparse(checkout)
        apply_fresh(checkout)
        if target.exists() or target.is_symlink():
            raise ValueError(f"目标已存在，未修改 {target}")
        checkout.rename(target)
    print(f"已整合到 {target}。请按 README 构建双端。")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dest", type=Path, default=ROOT / "Mu-Linux", help="新工作目录")
    parser.add_argument("--apply", action="store_true", help="兼容旧命令；本工具始终完成整合")
    args = parser.parse_args()
    try:
        if sys.version_info < (3,11) or not shutil.which(os.environ.get("CXX","c++")):
            raise ValueError("需要 Python 3.11+ 和支持 C++17 的编译器")
        prepare(args.dest.absolute())
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"准备失败：{exc}")
