# MuLite

基于 [Mu-Linux](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06) 的原生游客 PK 版。V7.3 只保留失落之塔一层。打开客户端后，首次进入会随机分配游客 ID 和四个职业之一，直接在安全区出生，满级并学会职业技能。保留 V7.2 的 234 项物品、28 件武器和 65 个 WAV 音效。抽装备留待后续版本。

**同一客户端用户目录、同一游戏服，离线未满 24 小时可以继续玩。** 游戏服把角色和背包放在进程内存里，重启会清空。凭证文件与游戏服地址和端口关联，不要把个人用户目录打进客户端包。详见 [V7.3 会话和地图说明](MuLite-V7.3/README.md)。

## 客户端下载

本仓库只分发代码补丁、工具和清单。客户端基础资源从上游下载后在本机裁剪。当前没有预编译的 MuLite 客户端。首次安装请使用 Linux x86-64 或 WSL 的 Linux 文件系统，准备 Git 2.35+、Python 3.11+ 和支持 C++17 的 GCC/G++。

```bash
git clone --branch feat/guest-tower https://github.com/LeoSasion/MuLite.git
cd MuLite
python3 tools/prepare.py --apply
```

脚本从 [Mu-Linux 上游仓库](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06) 取得双端源码及资源，固定到提交 `2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06`。它在 `Mu-Linux/` 新建独立的 Git 工作树，跳过音乐目录和 MP3，依次安装并校验 V7.1、V7.2 和 V7.3。完成后直接进入[构建和导出客户端](#构建和导出客户端)。

- `--apply` 会在新建的工作树里删除多余资源，部分变动会自动暂存。已有目录不会被覆盖。脚本不提交、不推送，也不操作数据库。
- 只想下载基础文件时，用 `python3 tools/prepare.py` 代替上面的最后一行。之后可在 `Mu-Linux/` 依次按 [V7.1 安装说明](MuLite-V7.1/README.md)、[V7.2 安装说明](MuLite-V7.2/README.md) 和 [V7.3 安装说明](MuLite-V7.3/README.md) 操作。安装中断时，已经完成的阶段会保留。
- [上游预编译包](https://github.com/EmanuelCatania/Mu-Linux/releases) 适合体验原版。MuLite 修改了双端代码、地图和物品配置，需要配套构建。首次下载包含尚未裁剪的上游文件，体积会大于最终资源目录。

## 升级已有的 V7.2

先备份工作树。V7.3 使用协议 17，客户端和服务端需要配套更新。不会导入或修改原账号库。以下命令从本仓库根目录执行，`GAME` 指向现有 V7.2 工作树。

```bash
set -eu
PKG="$PWD/MuLite-V7.3"
GAME="$PWD/Mu-Linux"
cd "$GAME"
python3 "$PKG/install.py"
python3 "$PKG/install.py" --apply
python3 "$PKG/verify.py"
git status --short
```

第一条安装命令只预检。`--apply` 删除 305 个旧客户端资源并迁移 11 张共用贴图，同时更新双端源码、地图配置并删除旧地形。保留原 V7 生成的角色动作记录。

## 构建和导出客户端

需要 CMake 3.25+、GCC/G++、Ninja、Make、pkg-config、已配置 `VCPKG_ROOT` 的 vcpkg 和 MariaDB Connector/C 开发文件。桌面库及系统依赖详见[上游 Linux 构建说明](https://github.com/EmanuelCatania/Mu-Linux/blob/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06/client/README.en.md#linux-x64)。

从本仓库根目录执行，先构建 GameServer。部署时保持上游的 GameServer 工作目录和 Data 目录结构，按上游配置启动游戏服。游客进服不需要启动 JoinServer 或 DataServer。若启用了 MU-Guard，还需要对应守护进程。

```bash
set -eu
cd Mu-Linux/server
cmake --preset linux-x64-release
cmake --build --preset linux-x64-release --target GameServer
```

客户端默认直连本机端口 55901。把 `GAME_ADDR` 改为实际运行的服务器地址和端口。构建前将环境变量 `MU_SERVER_KEY` 设为本服启动日志中显示的 64 位十六进制公钥，确保版本、序列号与服务端配置一致。导出目标必须是空目录或新路径。

```bash
set -eu
PKG="$PWD/MuLite-V7.3"
GAME="$PWD/Mu-Linux"
OUT="$PWD/work/Client"
GAME_ADDR="127.0.0.1:55901"
cd "$GAME"
python3 "$PKG/verify.py"
(
  cd client
  cmake --preset linux-x64-release -DMU_CONNECT_SERVER=127.0.0.1:0 \
    -DMU_GAME_SERVER="$GAME_ADDR" -DMU_SERVER_KEY="${MU_SERVER_KEY:?set the server public key}"
  cmake --build --preset linux-x64-release --target mu97k
)
python3 "$PKG/stage.py" "$OUT"
MU_ASSET_ROOT="$OUT" ./client/build/linux-x64-release/bin/main
```

标准角色动作记录下，导出资源为 **1,551 个文件，30,082,742 字节，约 28.69 MiB**。这项统计不包括可执行程序、动态库或用户目录。武器沿用 [V7.2 清单](MuLite-V7.2/weapons.csv)。

## 校验仓库

```bash
python3 -m unittest discover -s tests -v
```

离线测试覆盖下载范围、补丁衔接、安装顺序、资源迁移和物品清单。双端测试见 [V7.3 版本说明](MuLite-V7.3/README.md)。

## 来源

上游代码版权归 Emanuel B. Catania 所有，见 [MIT 许可原文](LICENSE.upstream)。本仓库保留代码补丁、工具和清单。游戏模型、贴图、音效、音乐、字体和可执行包均不随仓库分发。
