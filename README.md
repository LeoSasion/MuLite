# 快餐奇迹 · MuLite V8.0.0

基于 [Mu-Linux](https://github.com/EmanuelCatania/Mu-Linux) 的精简版，支持 PC 原生客户端和浏览器客户端，面向短时游客 PK。固定基线为 [2465ad0](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06)，两个客户端与同一 GameServer 的协议版本为 **20**。

## V8.0.0 · 单地图架构与网页加载

PC 通过 TCP 直连 GameServer，[网页端](#3-网页客户端)通过同源 WebSocket 网关进入同一服。两个客户端共享 C++ 玩法、界面和资源清单。PC 使用本机凭证，浏览器使用有效期 24 小时的 HttpOnly Cookie。两个设备各自创建游客身份。

- 游戏服和 mu-data 共用塔一配置，先验证地形、区域、回城门和 NPC，再应用到游戏世界。玩家 ID 保留 9000–9999。地图编号仍为 4，回城门仍为 42。
- 客户端将旧角色选择模块拆分到角色、战斗、地形、网络和渲染目录。删除旧启动器和补丁包路径、跨服及活动空处理。网络队列按实际包长分配。
- 塞弗特、汉斯共用两行 NPC 模型配置。合并贴图解码与上传，缩小骨骼计算缓冲，保留装备光效、PK 音效、49 号宝石音效和预留按钮。
- 网关提供 gzip 和按内容校验的静态文件地址。网页缓存一份资源包，更新代码时可以复用未变化的资源。详见[工程维护与部署](docs/ENGINEERING.md)。
- 升级时使用新工作树和新的资源导出目录，把原服身份密钥和守护配置单独留存。旧版本的自定义设置请按新版字段合并。替换游戏服进程会结束内存中的游客会话。

### 游客会话

两个客户端都由 GameServer 处理登录与游戏逻辑。已移除旧账号注册、密码登录、角色列表、选服跳转、JoinServer、DataServer、ConnectServer、SQL 数据访问、Web 管理端和旧发布工具。游戏服和可选的 mu-guard 均无需 MySQL 或 MariaDB。

- 角色和背包随游客会话保存在内存中。物品直接保留序列号、耐久小数、磨损进度、强化和附加属性。切换角色前必须成功保存当前槽。
- 移除血色城堡、恶魔广场和转职任务的 11 件道具，包括编号 435 的大天使任务物品。保留可装备的大天使武器。角色卡的卷轴模型及贴图独立维护。
- 使用可选的 mu-guard 时，机器告警与机器/IP 封禁写入 `server/MuServer/Data/Guard/guest-guard.state`。该文件与游客存档分开，重启后保留。旧数据库的封禁记录不会自动迁移。需保留本服的 `MachineSalt.key`。

## 游戏玩法

- 仅保留失落之塔一层。游客直接进入安全区，免费随机获得一个满级、满本职业技能的普通职业角色。
- 塞弗特负责三个角色槽、切换、购买及角色卡。普通职业卡 30 点，魔剑士卡 90 点；允许套卡和地面交换，死亡不掉卡。
- 汉斯负责单件/全部修理、随机打造和点数强化。最高 +11，冲 +10/+11 失败不会销毁装备。宝石继续采用背包拾起后点击装备的交互。
- 三个角色共享锻造点；在线每 10 秒 1 点，有效击杀奖励 12 点。死亡只掉一项：装备 70%、灵魂 25%、生命 5%；翅膀不掉。装备分支无候选则不掉。
- 保留组队、聊天、经典角色和技能表现、PK 音效及装备光效；免弹药和无限冷却药水。默认相机 35°，F10 自由视角，F11 重置；默认无边框聊天，F4 切换聊天历史。
- 游戏服仅在内存中维护临时游客，PC 本机凭证或网页 Cookie 用于同服重连；连续离线 24 小时后回收，停服/重启则全部清空。没有传统注册登录步骤。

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

### 2. PC 原生客户端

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

客户端资源导出目录必须是新目录或空目录。发布清单含 **1,147 项，20,699,248 字节（约 19.74 MiB）**，不含客户端程序和运行库。系统字体不计入该体积。客户端可执行文件为 `client/build/linux-x64-release/bin/main`；分发时按系统配齐运行库。双开使用两份独立客户端用户目录，以避免共用游客凭证。

### 3. 网页客户端

在 MuLite 根目录执行。先启动上面的 GameServer，并在本终端设置同一个 `MU_SERVER_KEY` 公钥。使用 Emscripten SDK 4.0.23、CMake、Ninja 和 Python 3.11+。先激活 emsdk 并加载其 `emsdk_env.sh`，确保环境变量 `EMSDK` 已设置。首次编译需要下载依赖和 emdawnwebgpu。网关建议使用独立 Python 虚拟环境。

```bash
GAME="$PWD/Mu-Linux"
WEB_ASSETS="$PWD/work/web-assets"
python3 -B tools/stage_client.py "$WEB_ASSETS" --source "$GAME/client/bin/Client"
(
  set -eu
  cd "$GAME/client"
  cmake --preset web-release -DMU_GAME_SERVER=127.0.0.1:55901 \
    -DMU_SERVER_KEY="${MU_SERVER_KEY:?请先设置游戏服公钥}" \
    -DMU_WEB_ASSETS="$WEB_ASSETS"
  cmake --build --preset web-release -j4
)
python3 -m venv work/web-env
work/web-env/bin/python -m pip install 'aiohttp>=3.12,<4'
work/web-env/bin/python tools/serve_web.py "$GAME/client/build/web-release/site"
```

在本机使用支持 WebGPU 和 WebAssembly JSPI 的新版桌面 Chrome 或 Edge 打开 [http://127.0.0.1:8080/](http://127.0.0.1:8080/)，允许 Cookie 并开启图形加速。点击游戏画面激活键鼠与声音，Alt + Enter 切换全屏。用不同浏览器配置文件或独立隐私会话测试两个网页游客。同一浏览器配置文件下的同站标签页会共用游客凭证。

当浏览器报告使用软件适配器时，网页临时改用 800 × 600、关闭抗锯齿，并按该分辨率使用 13 像素字体。硬件加速默认读取 PC 的显示配置。软件渲染适合验证流程，首次编译着色器耗时较长。

- 使用全新导出目录。每次构建均按发布清单核对资源，拒绝链接、游客凭证、日志和额外文件。若准备工作树放在仓库外，配置时另传 `-DMU_WEB_PROJECT=/path/to/MuLite`。
- 网关仅监听本机，默认将 `/play/ws` 二进制流转发到 `127.0.0.1:55901`。远端游戏服可用 `--game-host` 和 `--game-port` 指定。网页实际连接目标由网关决定，编译公钥须匹配目标游戏服。
- 外部访问需在同一域名根路径反向代理到网关，使用 HTTPS 和 WSS，保留 Origin、WebSocket Upgrade、COOP、COEP 及 Set-Cookie 响应头。启动网关时加 `--origin https://play.example.com`，替换成实际站点地址，末尾不加斜线。不要缓存 `/guest` 或 `/renew`。不应直接公开构建目录或使用普通静态文件服务。
- HTTPS 使用 Secure、HttpOnly、SameSite=Strict 的 `__Host-MuLite` Cookie，回环 HTTP 使用 `MuLiteLocal`。首次打开生成随机凭证，进入后每 15 分钟及正常离开时尝试续至 24 小时。关闭浏览器时若请求未送达，以最后成功续期为准。角色、背包和点数仅由游戏服保管。清除 Cookie 后将以新游客进入。
- 每次更新都用独立站点目录重启网关，运行中不要原地替换文件。代理需保留版本查询参数、`X-Mu-Assets`、`Vary` 和 `Content-Encoding`。不要缓存 `/guest`、`/renew`。浏览器的资源缓存与游客 Cookie 独立，禁用资源缓存仍可游戏。
- 网页不运行原生 mu-guard。强制要求原生守护凭据的游戏服不支持网页访问。游戏服看到的是网关 IP，来自同一网关的连接共用 `MaxIpConnection` 限额（默认 10），上线前应根据容量配置并在反向代理按实际来访地址限流。

### 4. 体积实测

按清单路径排序，使用 ZIP Deflate 9 压缩。下表中的 PC 程序为 Linux x86-64、SDL3、OpenGL、启用守护的本地构建，C++ 编译选项为 `-O1 -DNDEBUG`。未打包系统动态库、字体、缓存、日志或构建中间文件。网页 Release 链接阶段使用 `-Os`，统计包括 HTML、JavaScript、Wasm 和内嵌资源包，ZIP 列用于比较压缩体积。实际传输量取决于 HTTP 压缩和缓存。不同工具链的程序大小会有差异。

| 测量对象 | 文件大小合计 | ZIP |
| --- | ---: | ---: |
| V7.9.0 纯资源 | 19.74 MiB | 13.28 MiB |
| V8.0.0 纯资源 | 19.74 MiB | 13.28 MiB |
| V7.9.0 资源与 Linux 主程序 | 27.83 MiB | 16.22 MiB |
| V8.0.0 资源与 Linux 主程序 | 27.72 MiB | 16.17 MiB |
| V7.9.0 网页客户端（含资源） | 23.20 MiB | 13.31 MiB |
| V8.0.0 网页客户端（含资源） | 23.13 MiB | 13.28 MiB |

相较 V7.9.0，NPC 两份配置合一，资源净减 33 字节。对比还原后工作树的 C/C++ 源文件和头文件，客户端净减 6,789 行，服务端净减 2,218 行。仓库补丁仍保留从固定上游删除旧代码所需的差异。

| 实测指标 | V7.9.0 | V8.0.0 |
| --- | ---: | ---: |
| Linux 客户端 BSS | 40.15 MiB | 18.67 MiB |
| GameServer BSS | 3.24 MiB | 0.32 MiB |
| WebAssembly 初始线性内存 | 384 MiB | 192 MiB |
| 网页冷启动三个主文件响应体合计 | 23.20 MiB | 13.30 MiB |

BSS 按 GNU `size` 统计。WebAssembly 允许按需增长。两者均不能直接推算进程常驻内存或独立显存占用。

网络数据来自同机 Chrome 与随仓网关，统计 `main.data`、`main.wasm`、`main.js` 的 `encodedBodySize`，不含 HTTP 头、HTML、入口脚本和游客请求。V8.0.0 启用 gzip，首访三个响应体共 13,949,515 字节。普通刷新命中缓存时没有重新请求资源包，另外两个文件的 `transferSize` 均为 0。实际进场耗时还受图形适配器、着色器编译及网络影响。

在同服联调的 Linux 软件渲染环境中，V8.0.0 两次冷启动分别约为 9.9 和 17.2 秒，V7.9.0 一次约为 11.3 秒。PC 进程常驻内存采样为 V8.0.0 约 277–281 MiB，V7.9.0 约 270–276 MiB，未观察到 PC 常驻内存稳定下降。该环境不能测量独立显卡的显存占用。下载量和静态分配有明确减少，进场速度需在目标设备复测。

### 5. 核验导出目录

从 MuLite 根目录运行下列命令。将最后的路径换成实际导出位置。只检查全新导出目录，已运行的 PC 目录包含本机游客凭证和缓存，无法通过严格校验。

```bash
python3 -B tools/stage_client.py --verify work/web-assets
```

安装、导出和网页构建共用 `release/client.json`。普通文件核对长度和 Git 对象 ID。塔一地形由本机生成，`mlt1:` 校验值覆盖头部、两层纹理、透明度、碰撞、高度及全部场景对象。只有每个地块的三个光照颜色字节允许因 JPEG 解码差异而变化。完整安装另核对游戏服碰撞表、物品、NPC、声音映射和 HUD 预留按钮。

## 仓库结构与维护

| 路径 | 用途 |
| --- | --- |
| `release/changes-*.patch` | 一套直接针对固定上游提交的双端生产代码补丁，按文件拆分，无历史增量依赖 |
| `release/manifest.json` | 修改/删除/迁移及本地生成的精确文件记录、哈希与上游固定版本 |
| `release/client.json` | 唯一客户端资源发布清单 |
| `tools/prepare.py` | 全新安装、一键整合 |
| `tools/install.py` | 校验源码、清理结果、资源、地图和 NPC |
| `tools/stage_client.py` | PC 与网页共用的资源导出、内容和路径校验 |
| `tools/check_items.py` | 核对物品、指令、NPC、音效和界面依赖 |
| `tools/serve_web.py` | 托管网页入口、压缩静态文件、续期游客 Cookie、转发游戏连接 |
| [游戏规则](docs/GAMEPLAY.md) | 游戏设计与默认数值 |
| [工程维护](docs/ENGINEERING.md) | 模块位置、容量限制、部署和验收 |

相对固定上游，本版包含 435 项源码和配置变更，移除 6,755 个上游文件，迁移 17 项共用资源。补丁中不含测试角色、注入代码、运行密钥、录像、可执行程序或构建缓存。

### 验证范围

- Linux x86-64 全新安装，按清单导出资源，编译 PC、WebAssembly 客户端和协议 20 游戏服。安装校验覆盖塔一双端地形、两名 NPC、224 项物品、28 件武器、角色卡模型、命令顺序、丢弃权限格式、宝石音效、资源别名和发布清单。
- PC 原生客户端和 Chrome 151（WebGPU、SwiftShader）同时连接一个 GameServer。核对 224 项物品、37 个技能、两名 NPC、网页背包、中文显示、同服聊天和刷新重连。
- 额外文件、丢失的宝石音效、等长的地形内容损坏和路径异常均应被拒绝。网关单独校验 Cookie 有效期和标志、清除后的新身份、跨站拒绝、文件白名单和二进制双向转发。
- 服务端回归覆盖四职业打造、材料消耗、修理、强化失败、宝石注入、三槽切换、套卡、跨游客拾取、装备属性和超时回收。

V8.0.0 另核对了 350 个模型的网格与索引、全部坐标和塔一视线、65,536 种协议检查组合，并验证缓存损坏或不可用时的处理。安装校验命令只执行静态检查，运行时回归需单独进行。

## 许可

上游代码版权归 Emanuel B. Catania 所有，见 [MIT 许可原文](LICENSE.upstream)。第三方库及游戏资源遵循各自权利与许可，代码许可不自动授予原版游戏美术和音频的使用或分发权限。仓库不附这些资源。
