# MuLite V8.0 工程维护

## 工作树和发布边界

运行 `python3 -B tools/prepare.py --apply` 后，在生成的 `Mu-Linux/` 目录下查看以下 C++ 模块。PC 和网页共用玩法、渲染入口和资源清单。游戏服负责角色、点数、装备、技能和掉落判定。网页网关只负责同源游客会话、静态资源和 WebSocket 转发。

| 修改目标 | 代码入口 | 必须保留的约束 |
| --- | --- | --- |
| 进入游戏、复活和重连 | `client/src/scenes/Scene_Dispatch.cpp`、`client/src/game/core/WorldTick.cpp` | 场景状态 1、2、3、5 分别表示初始化、连接、加载和游戏。复活继续确认 42 号回城门。 |
| 塔一地形和光照 | `client/src/game/core/TowerConfig.cpp`、`client/src/game/terrain/TowerFloor.h`、`client/src/scenes/TowerProps.cpp` | 线上地图编号为 4。客户端保留插值边界，服务端只存放可判定区域。 |
| 移动、视线及安全区 | `server/Source/MuServer/Common/TowerConfig.cpp`、`server/Source/MuServer/GameServer/Map.cpp` | 游戏服与 mu-data 共用配置解析。加载失败时已生效的点位、区域和占用状态不变。 |
| NPC 模型和名字 | `client/src/game/npc/`、`client/src/assets/data/ContentCatalog.cpp`、`server/Source/MuServer/GameServer/NpcRegistry.cpp` | NPC 类别 240、251 对应塞弗特和汉斯。模型槽分别为 346、338，翻译名优先，其次使用服务端名称。 |
| 角色动作、属性和表现 | `client/src/game/entity/CharacterActions.cpp`、`CharacterAppearance.cpp`、`client/src/game/combat/EquipmentStats.cpp` | 保留经典动作、装备光效和技能表现。演算与绘制使用同一组模型索引。 |
| 收包及协议检查 | `client/src/net/PacketStream.cpp`、`PacketInbox.h`、`server/Source/MuServer/GameServer/HackPacketCheck.cpp` | 协议版本为 20。收包按顺序处理，单帧上限 8,192 字节，最多排队 300 帧。删除接收分支前按收发方向分别核对。 |
| 贴图生命周期 | `client/src/render/Texture/Texture.cpp`、`client/src/rhi/WebGPU/Renderer.cpp` | 引用计数控制图形句柄释放。只有文字和地形需要长期保留 CPU 像素。绘制队列仍在引用的 GPU 纹理延后释放。 |

## 容量和数据校验

- 塔一的服务端坐标范围为 X 162–247、Y 1–138，共 11,868 格。客户端 12,690 个采样点包含边界。修改碰撞数据后要重新生成两端地形，更新校验清单，并确认 42 号门和两个 NPC 仍在安全区。
- 服务端为两个 NPC 和 1,000 名玩家分配对象槽。NPC 对象编号为 0、1，玩家编号为 9000–9999。对象编号、NPC 类别、模型编号、队伍编号分别校验，不能混用。新增对象时同步核对遍历、消息队列、背包、组队及可见范围。
- 骨骼、光照、碰撞和布料统一读取 `client/src/assets/model/MeshBudget.h`。当前 350 个模型最多使用 14 个网格，单网格顶点数或法线数最高为 840。运行时上限为 32 个网格、每网格各 1,024 个顶点和法线。加载前检查网格长度和三角形的顶点、法线、UV 索引。新增模型若超限，应重新评估上限和内存，不能截断几何数据。
- 服务器仍按原有协议同步物品、技能和 NPC。修改装备数据时运行完整安装校验，另检查 49 号音效、背包宝石注入、预留按钮的按下贴图以及角色卡模型。
- 仅将代码差异、哈希清单、工具和文档纳入 Git。生成的工作树、测试凭证、服务端身份密钥、客户端缓存和构建目录留在本机。

## 网页缓存和部署

1. 使用全新导出目录编译。为每次部署生成独立的 `site/`，同一实例运行期间保持目录内容不变。
2. 网关启动时对 `main.js`、`main.wasm`、`main.data` 的原始内容分别计算 SHA-256，使用临时目录存储 gzip 副本。更新站点后重新启动网关。部署切换时同时更新网关和站点。
3. 反向代理保留查询参数、`X-Mu-Assets`、`Vary`、`Content-Encoding` 和浏览器隔离响应头。入口文件每次重新验证，带正确摘要的静态文件可长期缓存。旧摘要请求返回 404，刷新页面获取新版本。
4. 网页在验证 Cookie 后并行载入程序和数据。浏览器的 `mulite-assets-v1` 缓存只存一份资源包，命中后重新核对摘要。损坏或版本变化会重新下载，禁用存储或配额不足时仍可在线运行。游客凭证只由 HttpOnly Cookie 管理。`/guest` 和 `/renew` 必须保持 `no-store`。
5. 浏览器端用 `performance.getEntriesByName('mulite-ready')` 查看从导航开始至游戏就绪的耗时，用 `performance.getEntriesByName('mulite-pack-hit')` 核对资源包命中。对比冷、热启动时保持分辨率、图形适配器和游戏服一致。普通刷新时保留 Cookie，检查游客 ID 和余额。

## 发布验收

按 [README](../README.md) 的步骤，从固定上游准备全新目录、执行完整校验、导出资源并编译三个目标。用两个独立游客同时进入安全区。确认双方可见、网页背包正常、聊天能到达服务端，随后刷新网页，检查 PC 仍在线、网页恢复原游客。另行验证角色卡嵌套与转移、死亡掉落、四职业材料打造、修理、强化失败和宝石操作。变更存储结构时还需覆盖空编号、组队边界和错误配置回滚。
