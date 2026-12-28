# MuLite

基于 [Mu-Linux](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06) 的双地图 PK 版。保留勇者大陆和失落之塔一层，角色登录满级并学习职业技能。V7.2 保留 234 项物品，其中有 28 件武器。剑士和魔剑士登录学习突刺、上挑，持有能用的近战武器时可施放。

仓库包含 [V7.1 基础补丁](MuLite-V7.1/README.md)、[V7.2 双端增量](MuLite-V7.2/README.md) 和本地安装工具。客户端资源从上游取得，在本地裁剪。当前没有发布可直接运行的 MuLite 客户端。

## 客户端下载

首次安装请使用 Linux x86-64 或 WSL 的 Linux 文件系统，准备 Git 2.35+、Python 3.11+ 和支持 C++17 的 GCC/G++。已有 V7.1 工作树可直接[升级到 V7.2](#升级到-v72)。

```bash
git clone https://github.com/LeoSasion/MuLite.git
cd MuLite
python3 tools/prepare.py --apply
```

脚本从 [Mu-Linux 上游仓库](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06) 取得双端源码及资源，固定到提交 `2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06`。它在 `Mu-Linux/` 新建独立的 Git 工作树，跳过音乐目录和 MP3，依次安装并校验 V7.1 和 V7.2。完成后直接进入[构建和导出客户端](#构建和导出客户端)。

- `--apply` 会在新建的工作树里删除多余资源，部分变动会自动暂存。已有目录不会被覆盖。脚本不提交、不推送，也不操作数据库。
- 只想下载基础文件时，用 `python3 tools/prepare.py` 代替上面的最后一行。之后可在 `Mu-Linux/` 依次按 [V7.1 安装说明](MuLite-V7.1/README.md) 和 [V7.2 安装说明](MuLite-V7.2/README.md) 操作。安装中断时，已经完成的阶段会保留。
- [上游预编译包](https://github.com/EmanuelCatania/Mu-Linux/releases) 适合体验原版。MuLite 修改了双端代码、地图和物品配置，需要配套构建。首次下载包含尚未裁剪的上游文件，体积会大于最终资源目录。

## 升级到 V7.2

仅供已安装 V7.1 的工作树使用。以下命令从本仓库根目录执行。把 `GAME` 改为已有工作树的绝对路径，并保留 V7 生成的角色动作记录。

**已有服务器先备份数据库与工作树。** 暂停写入，在数据库副本上执行[只读库存检查](MuLite-V7.2/audit_inventory.sql)，处理旧物品后再开放登录。新版存档可能清空已移除物品的槽位。请勿对旧库重跑建库脚本。

```bash
set -eu
PKG="$PWD/MuLite-V7.2"
GAME="$PWD/Mu-Linux"
cd "$GAME"
test -f client/tools/mulite-v7-player.json
python3 "$PKG/install.py"
python3 "$PKG/install.py" --apply
python3 "$PKG/verify.py"
git status --short
```

第一条安装命令只预检。`--apply` 会修改双端源码和配置，移除 167 个资源文件并迁移 5 张共用贴图。安装器不会连接数据库。

## 构建和导出客户端

需要 CMake 3.25+、GCC/G++、Ninja、Make、pkg-config、已配置 `VCPKG_ROOT` 的 vcpkg 和 MariaDB Connector/C 开发文件。桌面库及系统依赖详见[上游 Linux 构建说明](https://github.com/EmanuelCatania/Mu-Linux/blob/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06/client/README.en.md#linux-x64)。

从本仓库根目录执行，必要时调整 `GAME`。导出目标必须为空目录或新路径。

```bash
set -eu
PKG="$PWD/MuLite-V7.2"
GAME="$PWD/Mu-Linux"
OUT="$PWD/work/Client"
cd "$GAME"
python3 "$PKG/verify.py"
(
  cd client
  cmake --preset linux-x64-release
  cmake --build --preset linux-x64-release --target mu97k
)
(
  cd server
  cmake --preset linux-x64-release
  cmake --build --preset linux-x64-release --target GameServer DataServer mu-data
)
python3 "$PKG/stage.py" "$OUT"
MU_ASSET_ROOT="$OUT" ./client/build/linux-x64-release/bin/main
```

| 产物 | 位置 |
| --- | --- |
| Linux 客户端程序 | `Mu-Linux/client/build/linux-x64-release/bin/main` |
| 精简客户端资源 | `work/Client/`，按标准角色动作记录共 1,856 个文件、37.34 MiB，含 65 个 WAV 音效 |
| 升级脚本与清单 | [版本说明](MuLite-V7.2/README.md) · [武器清单](MuLite-V7.2/weapons.csv) · [资源迁移](MuLite-V7.2/assets.csv) · [OZJ 排名](MuLite-V7.2/OZJ.csv) |

资源大小不包含程序和动态库。联机前请配置对应服务端地址，并同步更新服务端数据和启动器清单。

## 校验仓库

```bash
python3 -m unittest discover -s tests -v
```

离线测试使用临时 Git 仓库检查下载范围和已有目录保护，并核对补丁衔接、安装顺序、资源清单、退役物品与库存查询。双端运行测试见[版本说明](MuLite-V7.2/README.md)。

## 来源

上游代码版权归 Emanuel B. Catania 所有，见 [MIT 许可原文](LICENSE.upstream)。本仓库保留代码补丁、工具和清单。游戏模型、贴图、音效、音乐、字体和可执行包均不随仓库分发。
