# MuLite V8.3 工程维护

## 工作树和发布边界

运行 `python3 -B tools/prepare.py --apply` 后，在生成的 `Mu-Linux/` 目录下查看以下 C++ 模块。PC 和网页共用玩法、渲染入口和资源清单。游戏服负责角色、点数、装备、技能和掉落判定。网页网关只负责同源游客会话、静态资源和 WebSocket 转发。

| 修改目标 | 代码入口 | 必须保留的约束 |
| --- | --- | --- |
| 进入游戏、复活和重连 | `client/src/scenes/Scene_Dispatch.cpp`、`client/src/game/core/WorldTick.cpp` | 场景状态 1、2、3、5 分别表示初始化、连接、加载和游戏。复活继续确认 42 号回城门。 |
| 塔一地形和光照 | `client/src/game/terrain/TowerConfig.cpp`、`client/src/game/terrain/TowerFloor.h`、`client/src/scenes/TowerProps.cpp` | 线上地图编号为 4。客户端保留插值边界，服务端只存放可判定区域。 |
| 移动、视线及安全区 | `server/Source/MuServer/Common/TowerConfig.cpp`、`server/Source/MuServer/GameServer/Map.cpp` | 游戏服与 mu-data 共用配置解析。加载失败时已生效的点位、区域和占用状态不变。 |
| NPC 模型和名字 | `client/src/game/npc/`、`client/src/assets/data/ContentCatalog.cpp`、`server/Source/MuServer/GameServer/NpcRegistry.cpp` | NPC 类别 240、251 对应塞弗特和汉斯。模型槽分别为 346、338，翻译名优先，其次使用服务端名称。 |
| 角色动作、属性和表现 | `client/src/game/entity/CharacterActions.cpp`、`CharacterAppearance.cpp`、`client/src/game/combat/EquipmentStats.cpp` | 保留经典动作、装备光效和技能表现。演算与绘制使用同一组模型索引。 |
| 收包及协议检查 | `client/src/net/PacketStream.cpp`、`PacketInbox.h`、`server/Source/MuServer/GameServer/HackPacketCheck.cpp` | 协议版本为 20。收包按顺序处理，单帧上限 8,192 字节，最多排队 300 帧。删除接收分支前按收发方向分别核对。 |
| 贴图生命周期 | `client/src/render/Texture/Texture.cpp`、`client/src/rhi/WebGPU/Renderer.cpp` | 引用计数控制图形句柄释放。只有文字和地形需要长期保留 CPU 像素。绘制队列仍在引用的 GPU 纹理延后释放。 |

## 源码和配置目录

客户端根目录为 `Mu-Linux/client/`。新增或迁移文件时，同步更新 `cmake/sources/` 中的显式清单和引用路径。从客户端根目录运行 `python3 -B tools/check_sources.py`，检查主程序与平台库的源码和头文件是否有遗漏、失效路径或分组错误。Windows、SDL3、WebGPU 和守护组件仍按构建选项选择。

| 清单 | 对应源码 | 修改示例 |
| --- | --- | --- |
| `Client.cmake` | `src/` 下的基础代码、app、assets、audio、net、platform、scenes | 修改资源路径时同时检查内容目录和容错别名 |
| `Game.cmake` | `src/game/` | 地形与碰撞放在 terrain，寻路用 path，组队用 party，帧逻辑用 frame |
| `Render.cmake` | `src/render/` 与 `src/rhi/` | 镜头用 camera，模型用 model，特效用 effects，地形绘制用 terrain，后端实现放 rhi |
| `UI.cmake` | `src/ui/` | 背包用 inventory，聊天用 chat，两个 NPC 的面板用 arena，常驻界面用 hud，菜单用 menu |

服务端公共数据在 `Mu-Linux/server/MuServer/Data/`。旧自定义配置按下表迁移，保留启动目录 `GameServer/DATA/` 的大小写。

| 用途 | 当前位置 |
| --- | --- |
| 物品主表与附加规则 | `Item/Item.txt` 与 `Item/Extras/*.toml`，原 `Items/` 下的 14 个配置按原名移入 |
| 失落之塔一层碰撞、雾 | `Maps/04-LostTower/LostTower1.lt1` 与 `Maps/04-LostTower/MapFog.txt`，替代原 Terrain 和 Custom/Encoder 下的两个文件 |
| 中文 NPC 名称 | `Text/Chs/Npc.txt` 仅覆盖 240、251，英文名称由现有 NPC 数据提供 |

### 补丁与迁移

`release/patches/` 按客户端和服务端分组，客户端玩法细分至 `client/game/`。安装器依次核对上游文件、按 `manifest.json` 的 `moves` 把源码与配置迁到目标位置、应用目标路径的补丁、复制共用素材、转换音效、生成地形与文本，最后清除旧路径。未修改内容的迁移文件仍须与上游对象哈希相同。仅执行补丁不能完成安装。

## 容量和数据校验

- 塔一的服务端坐标范围为 X 162–247、Y 1–138，共 11,868 格。客户端 12,690 个采样点包含边界。修改碰撞数据后要重新生成两端地形，更新校验清单，并确认 42 号门和两个 NPC 仍在安全区。
- 服务端为两个 NPC 和 1,000 名玩家分配对象槽。NPC 对象编号为 0、1，玩家编号为 9000–9999。对象编号、NPC 类别、模型编号、队伍编号分别校验，不能混用。新增对象时同步核对遍历、消息队列、背包、组队及可见范围。
- `GameServer/CommandIds.h` 的枚举顺序必须与 `Data/Command.txt` 的 9 项命令一致。命令冷却按枚举长度分配。Linux x86-64 下对象结构从 1,824 缩到 1,456 字节，另移除每个已分配槽 720 字节的技能副本。每槽合计减少 1,088 字节的结构和数组容量，不含分配器开销。
- 骨骼、光照、碰撞和布料统一读取 `client/src/assets/model/MeshBudget.h`。当前 319 个模型最多使用 14 个网格，单网格顶点数或法线数最高为 840。运行时上限为 32 个网格、每网格各 1,024 个顶点和法线。加载前检查网格长度和三角形的顶点、法线、UV 索引。新增模型若超限，应重新评估上限和内存，不能截断几何数据。
- 服务器仍按原有协议同步物品、技能和 NPC。修改装备数据时运行完整安装校验，另检查 49 号音效、背包宝石注入、预留按钮的按下贴图以及角色卡模型。
- 仅将代码差异、哈希清单、工具和文档纳入 Git。生成的工作树、测试凭证、服务端身份密钥、客户端缓存和构建目录留在本机。

### 文本与音频内存

`GlobalTextTable` 的基础部分为 1,000 行，每行 300 字节。编号 1000–3999 的扩展行首次访问时分配，节点地址在同一份目录生效期间保持稳定。切换语言或重置目录会清空扩展表，调用方不能跨重置保留行地址。基础部分由 1,200,000 字节降至 300,000 字节，扩展节点的内存开销另计。

`client/src/platform/SDL3/SDLAudio.cpp` 用槽号索引按需创建的缓冲区。销毁时先从混音器解绑声音，再释放解码器及底层字节。最初的 420 个槽位编号仍然有效。分配占用和 BSS 不能简单相加。

## 塔一资源的引用检查

在整合后的工作树中运行 `python3 -B client/tools/mulite_maps.py`。从 MuLite 根目录执行 `python3 -B tools/install.py --verify` 也会调用它。后者还核对客户端与服务端碰撞、发布清单、物品、NPC 和音效。

| 资源来源 | 检查依据 | V8.3 保留内容 |
| --- | --- | --- |
| `Floor1.mlt` | 检查每个地块的图层、四角透明度、边界和可通行标记 | 8 种地表，7,258 个可通行格 |
| `map/maps.toml` | 场景实例的类型集合必须等于模型表。解析 BMD 网格中的纹理名，再比对地图目录 | 921 个实例，28 个静态场景模型 |
| `TowerBats.cpp` | 蝙蝠在运行时创建，不写入地形文件 | 5 只共用 176 号模型。含蝙蝠在内，场景合计 29 个模型和 18 张对象贴图 |
| `skill/models.toml` | 比对模型及贴图集合，单列坐骑、法杖和直接注册的粒子纹理 | 41 个特效模型。1241 号水滴归入 `effect/sprite`，1242–1244 保留花箭 |
| `sounds.toml` | 逐项核对音效槽与 WAV、FLAC 文件，额外检查宝石 49 号和界面预留图 | 53 个音效槽，42 个 FLAC 和 11 个 WAV |

`Content/item/13-helpers/` 按物品编号收纳宠物与坐骑。`lower_14m.OZT` 随 `set/18-GrandSoul/`，花箭和骷髅粒子随 `effect/sprite/`。旧 `unused`、`_sueltos`、`_texturas` 目录不再参与加载。保留的 `EventBloodCastle03.bmd` 是物品 14/21 的模型。其文件名不代表需要安装血色城堡地图。

### 地形网格与光照

- `game/terrain/TowerFloor.h` 读取 90 × 141 的文件采样区。`game/terrain/TowerGrid.h` 定义 108 × 152 的渲染网格，横坐标为 148–255，纵坐标为 0–151，包含墙外物件、插值边界和完整的 4 × 4 绘制块。921 个物件中有 74 个的原点超出地板插值范围。
- `game/terrain/Terrain.cpp` 先载入高度，再逐点计算法线和环境光。网格保留高度、贴图索引、层透明度、环境光与动态光，合计 558,144 字节。旧版对应数组为 3,801,088 字节。碰撞、寻路和技能仍用 256 × 256 的独立字节表 `TerrainWall`。
- `render/terrain/TerrainFrame.cpp` 将可见光照复制范围裁至渲染网格，5 号地表动画仍按世界列计算。`rhi/GL/TerrainRenderer.cpp` 的缓冲绘制使用相同的局部索引，着色器从纹理读取实际宽度。调整边界时要同时覆盖鼠标拾取、物件光照、动态光源、普通绘制与缓冲绘制。
- 新旧实现对比覆盖 65,536 个协议格、327,680 次高度插值、80 组相机边界、3,600 次动态光照和 73,680 次物件光照查询。llvmpipe 下在 5 个位置切换底层、透明层、合成绘制、雾与透明度测试，共 540 帧 RGBA 输出逐字节一致。

### 无损音效

`tools/compact_audio.py` 在安装阶段只转换音效表中指定的 42 个 16 位 PCM 文件，保留 RIFF 文件头和包含署名的附加块。生成结果通过清单校验后，成品不再保留同名 WAV。安装器只依赖 Python 标准库，客户端直接使用现有 miniaudio 解码。

本版所用解码器对 8 位无符号 PCM 和 FLAC 的归一化方式不同，所以 10 段 8 位音效沿用 WAV。49 号宝石音效保持原文件。替换音效时要验证相同采样率、声道、帧数、逐样本输出、重播和播放中释放，不能只核对扩展名。

### 原始资源迁移

上游安装时还会取四个来自其他地图目录的文件。地下城目录提供蝙蝠模型和两张贴图，亚特兰蒂斯目录提供战斗水滴贴图。安装工具将其归入塔一和技能目录后移除原路径。成品没有其他地图的地形、实例表或资源目录。

地面覆盖层编号 255 表示该格没有第二层。即使相邻格的角点透明度大于零，也只画底层。旧逻辑在 (205, 51)、(211, 72)、(212, 72)、(213, 72) 会误选 290 号界面贴图。塔一滚动地表仍使用原有计时和 UV 动画。独立海面、波纹模拟、海底滤镜和室外天空已从渲染后端、配置和菜单移除。

安装阶段用固定上游输入生成 `Text.mltx`。文件以 `MLTX` 开头，每行依次为小端 16 位原始编号、小端 16 位字节数和正文。客户端沿用原字符集转换和格式符检查。原始 1,000 行中，802 条仍有内容，101 条为空，97 条为已退役的地图或活动文本。不要重新编号，客户端中文覆盖和服务端语言表仍按旧编号取值。

`tools/compact_ozj.py` 在导出前清理已识别的编辑器预览和默认元数据。保留 OZJ 的 24 字节头、JPEG 编码图像、ICC、EXIF、版权字段和未知段。本版 412 张成品中有 411 张缩小，与相应的原始图相比共节省 944,510 字节。更新上游时先验证编辑器模板、解码像素和重复运行结果，再更新成品校验值。

## 网页缓存和部署

1. 使用全新导出目录编译。为每次部署生成独立的 `site/`，同一实例运行期间保持目录内容不变。
2. 网关启动时对 `main.js`、`main.wasm`、`main.data` 的原始内容分别计算 SHA-256，使用临时目录存储 gzip 副本。更新站点后重新启动网关。部署切换时同时更新网关和站点。
3. 反向代理保留查询参数、`X-Mu-Assets`、`Vary`、`Content-Encoding` 和浏览器隔离响应头。入口文件每次重新验证，带正确摘要的静态文件可长期缓存。旧摘要请求返回 404，刷新页面获取新版本。
4. 网页在验证 Cookie 后并行载入程序和数据。浏览器的 `mulite-assets-v1` 缓存只存一份资源包，命中后重新核对摘要。损坏或版本变化会重新下载，禁用存储或配额不足时仍可在线运行。游客凭证只由 HttpOnly Cookie 管理。`/guest` 和 `/renew` 必须保持 `no-store`。
5. 浏览器端用 `performance.getEntriesByName('mulite-ready')` 查看从导航开始至游戏就绪的耗时，用 `performance.getEntriesByName('mulite-pack-hit')` 核对资源包命中。对比冷、热启动时保持分辨率、图形适配器和游戏服一致。普通刷新时保留 Cookie，检查游客 ID 和余额。

## 发布验收

按 [README](../README.md) 的步骤，从固定上游准备全新目录、执行完整校验、导出资源并编译三个目标。用两个独立游客同时进入安全区。确认双方可见、网页背包正常、聊天能到达服务端，随后刷新网页，检查 PC 仍在线、网页恢复原游客。另行验证角色卡嵌套与转移、死亡掉落、四职业材料打造、修理、强化失败和宝石操作。变更存储结构时还需覆盖空编号、组队边界和错误配置回滚。
