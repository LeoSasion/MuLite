# 快餐奇迹 · MuLite V7.7.0

基于 [Mu-Linux](https://github.com/EmanuelCatania/Mu-Linux) 的精简原生双端实验项目，面向短时游客 PK。固定基线为 [2465ad0](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06)，双端协议为 **20**。

## V7.7.0 · 统一锻造点

**客户端与游戏服必须同步升级到协议 20。** 角色进入、复活、物品目录、装备查询和请求拒绝消息的格式均有调整。请在新目录安装，沿用本服身份密钥和守护配置。替换游戏服进程会结束所有游客会话。

- 三个角色共用一份锻造点。背包、汉斯和塞弗特都显示服务器返回的余额。删除 Zen 结算、金币堆渲染、买卖估价、旧修理模式及其配置和消息。保留原物品编号、模型和界面入口占位。
- `Command.txt` 仅保留九条玩家命令，按分发顺序读取名称、开关和冷却秒数。`ItemMove.txt` 仅保留物品编号和丢弃权限。请使用新版物品表和配置，避免列错位。
- 移除旧 GM 命令、旧装备概率表、地图导入器、SMD 导入和客户端资源包写入逻辑。保留汉斯的生成规则、塔一地形转换、资源读取和校验、守护验证、组队、PK 与 WebGPU 源码。
- 删除金币落地、两段烟花和奖章音效。宝石落地、拾取、注入共用 49 号 `eGem.wav`。保留战斗、技能和装备光效。
- Linux 上使用 GCC 或 Clang 进行 Release 构建时会清除不可达代码和符号。调试请使用 Debug 或 RelWithDebInfo。

### 游客会话

客户端直连 GameServer。双端已移除旧账号注册、密码登录、角色列表、选服跳转、JoinServer、DataServer、ConnectServer、SQL 数据访问、Web 管理端和旧发布工具。游戏服和可选的 mu-guard 均无需 MySQL 或 MariaDB。

- 角色和背包随游客会话保存在内存中。物品直接保留序列号、耐久小数、磨损进度、强化和附加属性。切换角色前必须成功保存当前槽。
- 移除血色城堡、恶魔广场和转职任务的 11 件道具，包括编号 435 的大天使任务物品。保留可装备的大天使武器。角色卡的卷轴模型及贴图独立维护。
- 使用可选的 mu-guard 时，机器告警与机器/IP 封禁写入 `server/MuServer/Data/Guard/guest-guard.state`。该文件与游客存档分开，重启后保留。旧数据库的封禁记录不会自动迁移。需保留本服的 `MachineSalt.key`。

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
git clone --branch main https://github.com/LeoSasion/MuLite.git
cd MuLite
python3 -B tools/prepare.py --apply
```

准备工具固定上游提交，按精简清单进行稀疏检出，不下载已退役地图、模型、音乐等不必要文件的内容。少量被迁移的共有素材和地形转换输入会先取得并校验，在本机生成塔一地形和精简角色模型后清除旧文件。补丁一次性应用，无需安装任何旧版本。默认生成 `Mu-Linux/`。整个过程在临时目录中完成，失败不会覆盖已有工作树；已有目录请用 `--dest Mu-Linux-clean` 指定新目标。

```bash
python3 -B tools/install.py --game Mu-Linux --verify
```

通过校验后可自行修改游戏参数并编译。校验针对未经本地修改的发布版本；用户定制配置会改变校验结果。源码与资源是同一版本，旧版客户端、旧资源不应与新服混用。

## 构建与运行

准备 Linux 图形桌面、CMake 3.25+、Ninja/Make、pkg-config、C/C++ 工具链及 SDL/OpenGL 相关系统开发库，中文字体建议安装 Noto CJK。具体依赖见 [固定版本上游 Linux 构建说明](https://github.com/EmanuelCatania/Mu-Linux/blob/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06/client/README.en.md#linux-x64)。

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

从 `server/MuServer/GameServer` 启动。Linux 区分大小写，当前目录的 `DATA/` 存放启动与战斗配置，上一级的 `../Data/` 存放地图、物品等共享数据。两者都要保留。

```bash
(
  cd "$GAME/server/MuServer/GameServer"
  MU_DATA_PATH=../Data "$GAME/server/out/build/linux-x64-release/bin/GameServer"
)
```

游戏端口默认为 55901。服务端可能监听所有网卡，请先在受控环境使用防火墙限制访问，不要直接开放公网。首次启动生成本服身份密钥，在 `GameServer/LOG/` 的当日日志中查找 `[ServerIdentity] Clave publica:` 及 64 位十六进制公钥；只将公钥交给客户端，**不得共享私钥或用户凭证**。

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
    -DMU_GAME_SERVER="$GAME_ADDR" \
    -DMU_SERVER_KEY="$MU_SERVER_KEY" \
    -DMU_RENDER_WEBGPU=OFF
  cmake --build --preset linux-x64-release --target mu97k -j4
)
python3 -B tools/stage_client.py "$OUT" --source "$GAME/client/bin/Client"
MU_CLIENT_ROOT="$OUT" MU_ASSET_ROOT="$OUT" "$GAME/client/build/linux-x64-release/bin/main"
```

客户端资源导出目录必须是新目录或空目录。发布清单含 **1,195 项，21,788,157 字节（约 20.78 MiB）**，不含客户端程序和运行库。系统字体不计入该体积。客户端可执行文件为 `client/build/linux-x64-release/bin/main`；分发时按系统配齐运行库。双开使用两份独立客户端用户目录，以避免共用游客凭证。

### 3. 体积实测

按清单路径排序，使用 ZIP Deflate 9 压缩。下表中的程序为 Linux x86-64、SDL3、OpenGL、启用守护的本地构建，C++ 编译选项为 `-O1 -DNDEBUG`。未打包系统动态库、字体、缓存、日志或构建中间文件。不同工具链的程序大小会有差异。

| 测量对象 | 文件大小合计 | ZIP |
| --- | ---: | ---: |
| V7.5.0 纯资源 | 25.22 MiB | 17.23 MiB |
| V7.6.0 纯资源 | 21.21 MiB | 14.39 MiB |
| V7.6.0 资源与 Linux 主程序 | 30.70 MiB | 17.77 MiB |
| V7.7.0 纯资源 | 20.78 MiB | 14.04 MiB |
| V7.7.0 资源与 Linux 主程序 | 28.90 MiB | 16.98 MiB |

与 V7.6.0 的完整安装目录相比，资源减少 452,307 字节。按 C/C++ 源码和头文件的物理行数统计，客户端净减 3,104 行，服务端净减 3,108 行。补丁按文件重新拆分，仓库的补丁差异行数不代表运行时代码量。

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

相对固定上游，本版包含 404 项源码和配置变更，移除 6,654 个上游文件，迁移 20 项共用资源。补丁中不含测试角色、注入代码、运行密钥、录像、可执行程序或构建缓存。

本版在 Linux x86-64 上验证了全新安装、资源导出、原生客户端和服务端构建。安装校验覆盖塔一双端地形、两名 NPC、224 项物品、28 件武器、角色卡模型、命令顺序、丢弃权限格式、宝石音效、资源别名和发布清单。双客户端离屏联调覆盖旧目录缓存和空缓存、不同游客同时进服、客户端重启后重连。服务端回归覆盖四职业打造、材料消耗、修理、强化失败、宝石注入、三槽切换、套卡、跨游客拾取、装备属性和超时回收。校验命令只执行静态检查，运行时回归需单独进行。

## 许可

上游代码版权归 Emanuel B. Catania 所有，见 [MIT 许可原文](LICENSE.upstream)。第三方库及游戏资源遵循各自权利与许可，代码许可不自动授予原版游戏美术和音频的使用或分发权限。仓库不附这些资源。
