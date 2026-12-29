# 快餐奇迹 · MuLite V8.7.2

基于 [Mu-Linux](https://github.com/EmanuelCatania/Mu-Linux) 的精简版，支持 PC 原生客户端和浏览器客户端，面向短时游客 PK。固定基线为 [2465ad0](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06)，两个客户端与同一 GameServer 的协议版本为 **21**。

## V8.7.2 · 圣骑士红盾与动态披风

- 圣骑士的红盾和披风采用同一套金色翼剑纹样。盾牌跟随左前臂，披风固定在肩部，起步时后扬，急转和停步时下摆会随惯性摆动。
- 盾牌网格和披风纹样由客户端生成。资源清单仍为 867 项，沿用 V8.7.1 的动作、技能和装备规则。原剑士和魔剑士保留原有外观。
- 从 V8.7.1 升级只需更新客户端，协议保持 21。本次实测 Linux 原生 PC 客户端，网页端未构建。见[工程维护](docs/ENGINEERING.md)。

## V8.7.1 · 圣骑士盾技与步战钻云枪（历史）

- 徒步装备一面有效的盾牌，离开安全区后按 **Z 格挡、X 盾击、F 冲锋**。盾击和冲锋优先选择鼠标指向的有效目标，其次选择范围内最近的可见非队友。距离、冷却和减伤见[圣骑士规则](docs/GAMEPLAY.md#圣骑士)。
- **47 号钻云枪**沿用原技能栏和消耗。圣骑士可持剑徒步施放，无需长矛、坐骑或盾牌。默认按住 Ctrl 右击普通玩家。F 冲锋是单独的盾技。
- 41、42、43、47、48 号技能复用奇迹原动作。步战钻云枪使用原版上身动作和站姿下身，骑乘仍使用完整原动作。原剑士的技能条件和动作表保留。没有新增模型、贴图或动画文件。
- PC 客户端和 GameServer 需一起更新。此版本验证的是 Linux 原生 PC 客户端，网页端未构建或实测。测试命令见[工程维护](docs/ENGINEERING.md)。

## V8.6.0 · 圣骑士（历史）

在失落之塔一层找塞弗特 (202, 75)，点空槽，选 **圣骑士**，花 30 锻造点购买，再点切换。原剑士和新角色可以同时留在两个槽中，背包与装备分别保存。

- 左手只收盾，右手可用符合职业和属性条件的单手或双手重型武器。重武器与盾的穿戴顺序不限。其他角色沿用原规则。
- 红披风随动作摆动，红盾固定在左前臂。盾外观常驻，空槽不增加防御。复用剑士身体、骨架、铠甲、武器和技能。资源清单与 V8.5.0 完全相同。
- **三端统一升级到协议 21**。使用新工作树编译 GameServer、PC 客户端和 Web 客户端。升级前留存本服身份密钥及守护配置，重启会清空内存中的临时游客。
- 维护入口与回归测试见[工程维护](docs/ENGINEERING.md)。本版继续使用相同的网页网关和游客机制。

## V8.5.0 · 资源目录与运行时代码精简（历史）

PC 通过 TCP 直连 GameServer，[网页端](#3-网页客户端)通过同源 WebSocket 网关进入同一服。两个客户端共享 C++ 玩法、界面和资源清单。PC 使用本机凭证，浏览器使用有效期 24 小时的 HttpOnly Cookie。两个设备各自创建游客身份。

- **请从全新目录生成资源，重新编译 PC 和网页客户端。** 新版统一从 `Content/alias.toml` 读取目录和共享文件映射，旧版的分散配置不再生效。协议仍为 20。
- 发布文件从 1,057 项减至 867 项。184 份小配置合入目录清单，移除 4 张无用或空白贴图和空宏模板。两个宝箱模型共用一份 MLB1 文件，游戏内仍有各自的模型槽和覆盖路径。
- 删除旧选角预览、怪物坐标导出、登录镜头路径、闲置物理对象链表和未调用的纹理读取代码。布料、特效、网络与地形导入按职责分开。
- 服务端按槽位分配角色和 NPC 的数据。发送队列积压时再申请额外空间，排空或断开后释放，单连接积压上限仍为 256 KiB。详见[工程维护](docs/ENGINEERING.md)。
- 保留 53 个音效槽，其中 42 个使用无损 FLAC，11 个使用原始 WAV。塔一保留 7,258 个可通行格和 921 个场景物件。
- 地图编号 4、回城门 42、NPC、物品和技能编号保持不变。宝石落地和注入均保留 49 号音效。战盟、交易等预留按钮仍可替换。
- 网关提供 gzip 和按内容校验的静态文件地址。网页缓存一份资源包，更新代码时可以复用未变化的资源。详见[工程维护与部署](docs/ENGINEERING.md)。
- 升级时使用全新的工作树和资源导出目录，把原服身份密钥和守护配置单独留存。旧版本的自定义设置请按新版字段合并。替换游戏服进程会结束内存中的游客会话。

### 游客会话

两个客户端都由 GameServer 处理登录与游戏逻辑。已移除旧账号注册、密码登录、角色列表、选服跳转、JoinServer、DataServer、ConnectServer、SQL 数据访问、Web 管理端和旧发布工具。游戏服和可选的 mu-guard 均无需 MySQL 或 MariaDB。

- 角色和背包随游客会话保存在内存中。物品直接保留序列号、耐久小数、磨损进度、强化和附加属性。切换角色前必须成功保存当前槽。
- 移除血色城堡、恶魔广场和转职任务的 11 件道具，包括编号 435 的大天使任务物品。保留可装备的大天使武器。角色卡的卷轴模型及贴图独立维护。
- 使用可选的 mu-guard 时，机器告警与机器/IP 封禁写入 `server/MuServer/Data/Guard/guest-guard.state`。该文件与游客存档分开，重启后保留。旧数据库的封禁记录不会自动迁移。需保留本服的 `MachineSalt.key`。

## 游戏玩法

- 仅保留失落之塔一层。游客直接进入安全区，免费随机获得一个满级、满本职业技能的普通职业角色。
- 塞弗特负责三个角色槽、切换、购买及角色卡。普通职业卡及圣骑士卡 30 点，魔剑士卡 90 点；允许套卡和地面交换，死亡不掉卡。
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

准备工具固定上游提交，按精简清单进行稀疏检出，不下载已退役地图、模型、音乐等不必要文件的内容。少量被迁移的共有素材和地形转换输入会先取得并校验，在本机生成塔一地形、经典角色动作和 MLB1 模型后清除旧文件。补丁一次性应用，无需安装任何旧版本。默认生成 `Mu-Linux/`。整个过程在临时目录中完成，失败不会覆盖已有工作树；已有目录请用 `--dest Mu-Linux-clean` 指定新目标。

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

客户端资源导出目录必须是新目录或空目录。发布清单含 **867 项，12,288,712 字节（约 11.72 MiB）**，不含客户端程序和运行库。系统字体不计入该体积。客户端可执行文件为 `client/build/linux-x64-release/bin/main`；分发时按系统配齐运行库。双开使用两份独立客户端用户目录，以避免共用游客凭证。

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
| V8.4.0 纯资源 | 11.80 MiB | 9.06 MiB |
| V8.5.0 纯资源 | 11.72 MiB | 9.00 MiB |
| V8.4.0 资源与 Linux 主程序 | 19.71 MiB | 11.91 MiB |
| V8.5.0 资源与 Linux 主程序 | 19.62 MiB | 11.84 MiB |
| V8.4.0 网页客户端（含资源） | 15.07 MiB | 9.09 MiB |
| V8.5.0 网页客户端（含资源） | 14.93 MiB | 9.06 MiB |
| V8.6.0 纯资源 | 11.72 MiB | 9.00 MiB |
| V8.6.0 资源与 Linux 主程序 | 19.32 MiB | 11.66 MiB |
| V8.6.0 网页客户端（含资源） | 14.95 MiB | 9.06 MiB |

V8.6.0 本地网关实测的 5 个静态文件响应体合计 9,520,012 字节，其中 `main.data` 为 8,445,289 字节。请求接受 gzip，未计 HTTP 头、登录或对战流量。与此前版本的主程序比较时需考虑工具链差异。

V8.5.0 与 V8.4.0 相比，资源净减 80,099 字节。保留的 318 个 MLB1 文件共 3,134,428 字节。867 项资源中有 865 项与上版逐字节一致，只有两份清单更新。整合后的客户端 C/C++ 源文件和头文件净减 3,702 行，服务端净减 338 行，均包含注释和空行。

Linux 客户端 BSS 为 9.82 MiB。WebAssembly 初始线性内存为 192 MiB，允许按需增长。两者都不能直接用来估算进程实际占用。

### 5. 核验导出目录

从 MuLite 根目录运行下列命令。将最后的路径换成实际导出位置。只检查全新导出目录，已运行的 PC 目录包含本机游客凭证和缓存，无法通过严格校验。

```bash
python3 -B tools/stage_client.py --verify work/web-assets
```

安装、导出和网页构建共用 `release/client.json`。普通文件核对长度和 Git 对象 ID。塔一地形由本机生成，`mlt1:` 校验值覆盖头部、两层纹理、透明度、碰撞、高度及全部场景对象。只有每个地块的三个光照颜色字节允许因 JPEG 解码差异而变化。完整安装另核对游戏服碰撞表、物品、NPC、声音映射和 HUD 预留按钮。

## 仓库结构与维护

| 路径 | 用途 |
| --- | --- |
| `release/patches/client/` | 按构建、玩法、渲染、界面等模块划分的客户端补丁 |
| `release/patches/server/` | 服务端构建、程序和数据补丁 |
| `release/manifest.json` | 修改/删除/迁移及本地生成的精确文件记录、哈希与上游固定版本 |
| `release/client.json` | 唯一客户端资源发布清单 |
| `tools/prepare.py` | 全新安装、一键整合 |
| `tools/install.py` | 校验源码、清理结果、资源、地图和 NPC |
| `tools/stage_client.py` | PC 与网页共用的资源导出、内容和路径校验 |
| `tools/compact_audio.py` | 以 Python 标准库转换固定的 16 位音效，保留原 RIFF 元数据 |
| `tools/check_items.py` | 核对物品、指令、NPC、音效和界面依赖 |
| `tools/serve_web.py` | 托管网页入口、压缩静态文件、续期游客 Cookie、转发游戏连接 |
| [游戏规则](docs/GAMEPLAY.md) | 游戏设计与默认数值 |
| [工程维护](docs/ENGINEERING.md) | 模块位置、容量限制、部署和验收 |

相对固定上游，本版包含 525 项源码和配置变更，清除 7,300 个旧路径（含 163 个源码与配置迁移原路径），迁移 46 项共用资源。补丁中不含测试角色、注入代码、运行密钥、录像、可执行程序或构建缓存。

### V8.7.2 验证范围

校验 27 份补丁与 525 项源码和配置，运行角色、装备、布料、盾技和钻云枪回归测试。Linux 原生客户端连接本地 GameServer，检查近景与默认镜头中的持盾、移动、转向和停步。资源总大小保持 12,288,712 字节。

### V8.7.1 验证范围

Linux 原生客户端构建、五个技能的动作轨迹选择和三种盾技回归测试。技能与角色属性未修改。

### V8.7.0 验证范围

从固定基线重新生成工作树，校验 522 项源码与配置和 867 项资源（12,288,712 字节）。Linux 原生客户端与本地 GameServer 联调，使用预置装备的两名游客测试盾技及 41、42、43、47、48 号技能。录制使用逐帧采集，测试预置、采集程序和登录凭证均不进入发布补丁。上文网页体积仍为历史版本的实测数据。

### V8.6.0 验证范围

- Linux x86-64 全新安装并校验 525 个客户端源文件与头文件的构建归属。编译游戏服、PC 及 WebAssembly 客户端，验证网关 gzip 响应与构建产物逐字节匹配。
- PC OpenGL 软件渲染下实测购买、切换、红披风、红盾和另一客户端的可见性。在独立测试服预置重剑、盾与 Great Dragon 套装，检查装备显示和右键换装，确认左手为空时第二把剑也不能装入左手。正式角色卡不赠送装备。
- `bash tests/check_paladin.sh` 检查角色槽、重连、卡片封装与装回、动画姿态、协议布局和穿戴矩阵。未覆盖浏览器实机渲染、实体显卡和全部技能的碰撞表现。

### V8.5.0 历史验证范围

- Linux x86-64 全新安装，按清单导出资源，编译 PC、WebAssembly 客户端和协议 20 游戏服。安装校验覆盖塔一双端地形、两名 NPC、224 项物品、28 件武器、角色卡模型、命令顺序、丢弃权限格式、宝石音效、资源别名和发布清单。
- PC 原生客户端和 Chrome 151（WebGPU、SwiftShader）同时连接一个 GameServer。核对 224 项物品、37 个技能、两名 NPC、网页背包、中文显示、同服聊天和刷新重连。
- 额外文件、丢失的宝石音效、等长的地形内容损坏和路径异常均应被拒绝。网关单独校验 Cookie 有效期和标志、清除后的新身份、跨站拒绝、文件白名单和二进制双向转发。
- 服务端回归覆盖四职业打造、材料消耗、修理、强化失败、宝石注入、三槽切换、套卡、跨游客拾取、装备属性和超时回收。

V8.5.0 额外核对了 521 个客户端源文件和头文件的构建归属、6,012 次 PC 与 WebAssembly 资源寻址、572 个网格的纹理名称、484 张保留贴图及原始空白文字贴图的解码结果。服务端测试覆盖 1,002 个对象槽和 30,000 次随机队列操作。图形和音频测试使用软件渲染与混音，未覆盖 Windows、实体显卡和扬声器试听。安装校验只执行静态检查，运行时回归需单独进行。

## 许可

上游代码版权归 Emanuel B. Catania 所有，见 [MIT 许可原文](LICENSE.upstream)。第三方库及游戏资源遵循各自权利与许可，代码许可不自动授予原版游戏美术和音频的使用或分发权限。仓库不附这些资源。
