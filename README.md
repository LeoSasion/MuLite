# MuLite · 失落之塔 PK 版

MuLite V7.3 基于 [Mu-Linux](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06)。打开原生客户端即可进入失落之塔一层的安全区。首次进入时，服务端随机分配游客 ID 和四个职业之一，角色为 400 级，带本职业技能。当前版本保留 234 项物品、[28 件武器](MuLite-V7.2/weapons.csv)和 65 个 WAV 音效。抽装备尚未加入。

**离线未满 24 小时可恢复角色和背包。** 请保留本机用户目录，连回同一个 GameServer。游客数据只存在进程内存中，游戏服重启后清空。[查看游客规则、NPC 位置和测试方法](MuLite-V7.3/README.md)

## 客户端下载

仓库提供源码补丁、清单和安装工具。客户端基础资源从上游获取，双端需要在本地构建。当前没有预编译的 MuLite 客户端。[上游发行包](https://github.com/EmanuelCatania/Mu-Linux/releases)对应原版，不能直接连接本版游戏服。

在 Linux x86-64 或 WSL 的 Linux 文件系统中准备 Git 2.35+、Python 3.11+ 和支持 C++17 的 GCC/G++，然后执行以下命令。

```bash
git clone --branch feat/guest-tower https://github.com/LeoSasion/MuLite.git
cd MuLite
python3 tools/prepare.py --apply
```

脚本将 [上游 2465ad0](https://github.com/EmanuelCatania/Mu-Linux/commit/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06) 检出到新目录 `Mu-Linux/`，跳过音乐目录和 MP3，依次安装并验证 V7.1、V7.2、V7.3。首次下载量大于最终资源体积。请保留整个 MuLite 仓库，各版共用 `tools/` 内的脚本。

- `--apply` 会实际删除新工作树中的多余文件，部分变动会自动暂存。脚本拒绝覆盖已有目录，不提交、不推送，也不连接数据库。
- 只下载上游文件可省略 `--apply`。手动安装或中断后续装，请依次查看 [V7.1](MuLite-V7.1/README.md)、[V7.2](MuLite-V7.2/README.md) 和 [V7.3](MuLite-V7.3/README.md#从-v72-升级)。已完成的阶段会保留。
- 已安装早期 V7.3 的用户，请用 `python3 tools/prepare.py --dest Mu-Linux-clean --apply` 在新目录重建，保留旧配置供核对。以下命令中的 `GAME` 相应改为 `"$PWD/Mu-Linux-clean"`。

## 构建游戏服

准备 CMake 3.25+、Ninja、Make、pkg-config、MariaDB Connector/C 开发文件和 vcpkg，设置 `VCPKG_ROOT`。桌面库等依赖见[上游 Linux 构建说明](https://github.com/EmanuelCatania/Mu-Linux/blob/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06/client/README.en.md#linux-x64)。

以下命令都从 **MuLite 仓库根目录** 执行，`GAME` 指向已完成安装的游戏工作树。

```bash
GAME="$PWD/Mu-Linux"
(
  set -eu
  cd "$GAME/server"
  cmake --preset linux-x64-release
  cmake --build --preset linux-x64-release --target GameServer
)
```

按上游配置启动 GameServer，保持其工作目录和 Data 目录结构。游客进服无需启动 JoinServer 或 DataServer。启用 MU-Guard 时需要配套的守护进程。

## 构建和导出客户端

将 `GAME_ADDR` 改为实际游戏服地址。在当前终端设置环境变量 `MU_SERVER_KEY`，值为本服启动日志中的 64 位十六进制公钥。确认版本和序列号与服务端一致。

```bash
(
  set -eu
  PKG="$PWD/MuLite-V7.3"
  OUT="$PWD/work/Client"
  GAME_ADDR="127.0.0.1:55901"
  cd "${GAME:?请先设置 GAME 工作树路径}"
  python3 "$PKG/verify.py"
  (
    cd client
    cmake --preset linux-x64-release -DMU_CONNECT_SERVER=127.0.0.1:0 \
      -DMU_GAME_SERVER="$GAME_ADDR" -DMU_SERVER_KEY="${MU_SERVER_KEY:?请先设置游戏服公钥}"
    cmake --build --preset linux-x64-release --target mu97k
  )
  python3 "$PKG/stage.py" "$OUT"
  MU_ASSET_ROOT="$OUT" ./client/build/linux-x64-release/bin/main
)
```

导出目标必须为新路径或空目录。按标准角色模型计算，`work/Client/` 包含 **1,551 个资源文件，30,082,742 字节，约 28.69 MiB**。可执行文件和运行库需另行配套。只分发清单内的资源，切勿附上个人用户目录或游客凭证。

## 校验与许可

在仓库根目录运行 `python3 -B -m unittest discover -s tests -v` 可离线检查下载范围、补丁衔接、清理回滚和导出规则。游戏内验证步骤见 [V7.3 测试](MuLite-V7.3/README.md#测试)。

上游代码版权归 Emanuel B. Catania 所有，见 [MIT 许可原文](LICENSE.upstream)。游戏模型、贴图、音效、音乐、字体和可执行包均不随本仓库分发。
