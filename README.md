# 快餐奇迹 · MuLite V7.4.3

基于 [Mu-Linux](https://github.com/EmanuelCatania/Mu-Linux) 的精简原生双端实验项目，面向短时游客 PK。固定基线为 [2465ad0](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06)，双端协议为 **18**。

## 游戏玩法

- 仅保留失落之塔一层。游客直接进入安全区，免费随机获得一个满级、满本职业技能的普通职业角色。
- 塞弗特负责三个角色槽、切换、购买及角色卡。普通职业卡 30 点，魔剑士卡 90 点；允许套卡和地面交换，死亡不掉卡。
- 汉斯负责单件/全部修理、随机打造和点数强化。最高 +11，冲 +10/+11 失败不会销毁装备。宝石继续采用背包拾起后点击装备的交互。
- 三个角色共享锻造点；在线每 10 秒 1 点，有效击杀奖励 12 点。死亡只掉一项：装备 70%、灵魂 25%、生命 5%；翅膀不掉。装备分支无候选则不掉。
- 保留组队、聊天、经典角色和技能表现、PK 音效及装备光效；免弹药和无限冷却药水。默认相机 35°，F10 自由视角，F11 重置；默认无边框聊天，F4 切换聊天历史。
- 游戏服仅在内存中维护临时游客，本机随机凭证用于同服重连；连续离线 24 小时后回收，停服/重启则全部清空。没有传统注册登录步骤。

详细操作、费率、属性生成概率和角色卡资产规则：[游戏设计文档](docs/GAMEPLAY.md)。

## 下载客户端源码与资源准备

本仓库只维护代码差异、精简清单和准备工具，**不提供预编译客户端、游戏服或原版资源下载包**。以下流程生成可编译的完整双端工作树。原版游戏资源仅应在已取得相应使用权限的环境中准备。

需要 Git 2.35+、Python 3.11+ 和支持 C++17 的编译器（当前验证平台为 Linux x86-64）。在全新目录执行：

```bash
git clone https://github.com/LeoSasion/MuLite.git
cd MuLite
python3 -B tools/prepare.py --apply
```

准备工具固定上游提交，按精简清单进行稀疏检出，不下载已退役地图、模型、音乐等不必要文件的内容。少量被迁移的共有素材和地形转换输入会先取得并校验，在本机生成塔一地形和精简角色模型后清除旧文件。补丁一次性应用，不需要顺序安装 V7.1、V7.2、V7.3 或 V7.4。默认生成 `Mu-Linux/`。整个过程在临时目录中完成，失败不会覆盖已有工作树；已有目录请用 `--dest Mu-Linux-clean` 指定新目标。

```bash
python3 -B tools/install.py --game Mu-Linux --verify
```

通过校验后可自行修改游戏参数并编译。校验针对未经本地修改的发布版本；用户定制配置会改变校验结果。源码与资源是同一版本，旧版客户端、旧资源不应与新服混用。

## 构建与运行

准备 Linux 图形桌面、CMake 3.25+、Ninja/Make、pkg-config、C/C++ 工具链、MariaDB Connector/C 开发库及 SDL/OpenGL 相关系统开发库，中文字体建议安装 Noto CJK。具体依赖见 [固定版本上游 Linux 构建说明](https://github.com/EmanuelCatania/Mu-Linux/blob/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06/client/README.en.md#linux-x64)。

### 1. 游戏服

从 MuLite 根目录执行：

```bash
GAME="$PWD/Mu-Linux"
(
  set -eu
  cd "$GAME/server"
  cmake --preset linux-x64-release
  cmake --build --preset linux-x64-release --target GameServer -j4
)
```

保持运行工作目录为 GameServer，`DATA/` 与同级 `../Data/` 数据目录必须保留。只需要 GameServer 处理游客；不用启动 JoinServer、DataServer 或配置账户数据库。服务端仍保留部分兼容工具和上游构建目标，它们不是游客运行的依赖。

```bash
(
  cd "$GAME/server/MuServer/GameServer"
  MU_DATA_PATH=../Data "$GAME/server/out/build/linux-x64-release/bin/GameServer"
)
```

游戏端口默认为 55901。服务端可能监听所有网卡，请先在受控环境使用防火墙限制访问，不要直接开放公网。首次启动生成本服身份密钥，日志显示 `[ServerIdentity] Clave publica:` 及 64 位十六进制公钥；只将公钥交给客户端，**不得共享私钥或用户凭证**。

### 2. 客户端

在另一终端从 MuLite 根目录执行，先设置实际地址和本服公钥：

```bash
GAME="$PWD/Mu-Linux"
OUT="$PWD/work/Client"
GAME_ADDR=127.0.0.1:55901
# 将下一行的占位符替换为游戏服日志中的实际公钥
export MU_SERVER_KEY='REPLACE_WITH_SERVER_PUBLIC_KEY'
(
  set -eu
  cd "$GAME/client"
  cmake --preset linux-x64-release \
    -DMU_CONNECT_SERVER=127.0.0.1:0 \
    -DMU_GAME_SERVER="$GAME_ADDR" \
    -DMU_SERVER_KEY="$MU_SERVER_KEY" \
    -DMU_RENDER_WEBGPU=OFF
  cmake --build --preset linux-x64-release --target mu97k -j4
)
python3 -B tools/stage_client.py "$OUT" --source "$GAME/client/bin/Client"
MU_CLIENT_ROOT="$OUT" MU_ASSET_ROOT="$OUT" "$GAME/client/build/linux-x64-release/bin/main"
```

客户端资源导出目录必须是新目录或空目录。发布清单含 **1,450 项，26,606,690 字节（约 25.37 MiB）**，不含客户端程序和运行库。系统字体不计入该体积。客户端可执行文件为 `client/build/linux-x64-release/bin/main`；分发时按系统配齐运行库。双开使用两份独立客户端用户目录，以避免共用游客凭证。

## 仓库结构与维护

| 路径 | 用途 |
| --- | --- |
| `release/changes-*.patch` | 一套直接针对固定上游提交的双端生产代码补丁，按文件拆分，无历史增量依赖 |
| `release/manifest.json` | 修改/删除/迁移及本地生成的精确文件记录、哈希与上游固定版本 |
| `release/client.json` | 唯一客户端资源发布清单 |
| `tools/prepare.py` | 全新安装、一键整合 |
| `tools/install.py` | 校验源码、清理结果、资源、地图和 NPC |
| `tools/stage_client.py` | 以清单导出客户端资源 |
| `docs/GAMEPLAY.md` | 游戏设计与默认数值 |

本次合并保留 455 项源码或配置变更，移除 5,150 项上游文件（含退役测试与 CI 入口），迁移 18 项仍被引用的共有素材。清单和补丁不包含联调专用装备注入、测试角色、录像、截图、可执行程序、构建缓存或生成资源。旧的版本记录仍保留于 Git 历史中。

本次整合在本地固定上游对象上完成了干净安装、文件校验、资源导出，以及 Linux x86-64 原生客户端和 GameServer 的完整编译链接。文件校验确认仅有塔一、两名 NPC、235 项物品（含 28 件武器）、双端地形一致及完整资源清单。整合前回归验证覆盖游客、角色卡、铁匠、PK 死亡和收益、补给、宝石、视角及 F4 聊天切换。校验命令不启动游戏，不会修改数据。

## 许可

上游代码版权归 Emanuel B. Catania 所有，见 [MIT 许可原文](LICENSE.upstream)。第三方库及游戏资源遵循各自权利与许可，代码许可不自动授予原版游戏美术和音频的使用或分发权限。仓库不附这些资源。
