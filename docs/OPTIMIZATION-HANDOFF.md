# MuLite 8.9.0 优化交接记录

**暂停于 2027-01-01 07:04 左右（东京时间）。** 本轮约 59 分钟，原计划的两小时尚未完成。最后一项代码提交 `dc089a1f`，随后 `316e5120` 加入[原始 54 项清单](MuNew-Optimization-Checklist.md)。本文保留暂停时的判断，后续接手先核对远端新增提交。

1. 继续使用 `perf/mulite-8.9-visual-baseline`。先看 `git status -sb` 和 `git log --oneline 316e5120..HEAD`，保留已有工作。每项优化单独验证、提交、推送到该分支，核对远端 SHA。不要强推。
2. 优先复查下文 H02 远端观察者的路线变化。临时版本在正例上有效，缺少反例，未并入。再复跑联机与画面回归。
3. 获准恢复后从零启动长测，分别保存版本、环境、种子、采样和退出码。最后处理 D03、E06、E08 的整机采样。短测、微基准和长测分开汇报。

## 54 项分析草稿

共 21 项已改、7 项已测、15 项保留、8 项跳过、3 项待测。编号对应原始清单，状态按条目统计，一次提交可能涉及多项。

本次逐项检查了 MuNew 清单的 54 条建议。MuLite 使用原生 C++ 和 WebAssembly，网页只开放 WebGPU，玩法限定在失落之塔一层。清单里的 Babylon.js 对象、分片格式、赛季资源和性能数字均不作为本项目的基线。

- 画面和路径的发布基线为 [V8.9.0 · c3f370e](https://github.com/LeoSasion/MuLite/commit/c3f370e2f381541606556aee2f9527eb73bbdb82)，上游保持 `2465ad00`，协议保持 21。分支本轮起点为 `2fc79d1c`，已经有装备网格、寻路工作表和锻造选位优化。
- 本次改动都在 `perf/mulite-8.9-visual-baseline`。期间同分支也合入了其他工作。联合回归包含这些变更，表内标出依赖。只在同一基准、输入和测量范围内比较数据。
- 表中的“已改”表示已有代码和对应测试，“已测”表示补回归或验证原有机制，“保留”表示现有实现符合项目需求，“跳过”表示当前没有对应场景，“待测”表示需要整机数据才能判断。单项测试通过仍需经过整机验收才能发布。

## A　采样与基线

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| A01 | 已改 | `5016c6fa` 分开记录 Web 适配器、会话、资源校验、交付、就绪与失败。`b4af226b` 给 Shift+F12 的两秒窗口增加 CPU、GPU 的 P50 与 P99，另计严格超过 50 ms 的 CPU 帧。按原有采样开关启用。 |
| A02 | 已测 | 分别回放移动、施法、背包、复活、光环、装备、拖尾、地形、拾取和 GL 提交。逻辑核对路径与发包顺序，渲染核对顶点、状态、像素和复用后的恢复。合入分支上的 `4d7d096f` 后可用同一入口跑六组画面对照。 |
| A03 | 已改 | `56ae536f` 在取上游前检查补丁集合、路径、模式、文件长度及对象 ID。能还原完整文件的差分还会重算对象 ID。另从固定输入实际应用全套补丁，核对每个输出。 |

## B　启动与下载

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| B01 | 保留 | `Scene_LoadGameAssets` 直接装载角色、装备、技能和界面。游客直接入塔，没有独立的多服登录资源阶段。若要延后头像或装备加载，需先测首次显示和换装时的停顿。 |
| B02 | 已改 | `6d755ed3` 校验后构造独立响应快照，缓存落盘与启动并行。JS、Wasm 仍由预加载拉取。关闭页面可能中断写入，下次会重新校验或下载。 |
| B03 | 跳过 | 只有一个 `Floor1.mlt` 和一个 `Text.mltx`，Emscripten 交付完整 `main.data`。按地图、语言和近期装备拆包将同时改变挂载与加载次序。 |
| B04 | 保留 | 以内容摘要复用整个数据包。网关区分压缩响应与 Range 的原始字节，客户端没有分段索引和分段校验，不能沿用旧版本的压缩偏移。 |
| B05 | 已测 | `check_web.mjs` 覆盖损坏、错误长度、缓存拒绝、会话失败与缺失摘要。只有一个数据包请求，错误时不交付。分支上的 `7dad0420` 让本地读缓存与续期重叠，网络资源请求仍等会话通过。 |
| B06 | 保留 | `alias.toml` 已有 17 项共享路由，发布清单中 867 组长度与指纹均唯一。没有独立高清网址层，未添加内容重定向。 |

## C　资源存储

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| C01 | 保留 | 409 份 OZJ、75 份 OZT 走现有解码器。`compact_ozj.py` 保留 JPEG 载荷。没有原始无损图和跨设备对照前，保留既有透明度与色键语义。 |
| C02 | 保留 | 贴图表与模型分开寻址，共用资源按内容层路由。Web 运行期从已挂载包读取，拆成模型独立请求没有现成消费者。 |
| C03 | 保留 | `model_stream.py` 和 `CompactModel.h` 已处理紧凑模型与动画轨道。清单中 318 个 BMD 共 3,134,428 字节，保持现有精度和骨骼次序。 |
| C04 | 跳过 | 装备从已装载的模型和贴图表按槽获取，没有按套装发起的远程请求。使用 F04 的整包发布减少重复刷新。 |
| C05 | 跳过 | 仅发布塔一地形，没有多个地图集合间的重复贴图。 |
| C06 | 保留 | 每个站点用一个 `/main.data` 键，读取后重算摘要。`ContentCatalog` 在目录发布后释放临时接收区，`Texture.cpp` 只对指定槽位保留 CPU 像素。 |
| C07 | 已测 | 保留 `ContentLayers.cpp` 的别名、覆盖层和可编辑源文件。校验导出与发布映射，拒绝退役路径和内容冲突，不合并不同来源的编辑文件。 |

## D　场景进入与清理

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| D01 | 保留 | 地形来自本地紧凑塔层数据，碰撞、高度与资源共享同一就绪状态。没有第二个远程地形加载器可并行。 |
| D02 | 跳过 | 当前没有按远近分块下载场景的接口。优先优化本地块筛选，见 E01。 |
| D03 | 待测 | 主角、物件、碰撞与拾取相互依赖。需在完整客户端记录首次入塔的实例化长帧，确认峰值来源后再分帧。 |
| D04 | 已改 | `2c6a9fbb` 同层回城在位置验证通过后取消旧寻路与待执行命令。保留一次 F3/12 视野确认、六步输入冷却和 `gate=0` 的技能传送语义。没有跨图下载队列。 |
| D05 | 保留 | `LiteMaps::AllowsArrival` 校验地图与格子，`Tower::ready` 由塔层安装设置。网页在游戏状态为 5 且已经绘制后才能就绪。该事件不能证明全部装饰都已显示。 |
| D06 | 已改 | `3510fc73` 把角色护盾清理由每个角色遍历关节池改成一次遍历，保留英雄和非角色归属。24 次重置核对 400 个角色、2,000 个关节与释放回调。 |
| D07 | 跳过 | 单层常驻，没有跨地图模板或招牌缓存。保留场景重置时对快照和引用的失效处理。 |

## E　场景绘制

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| E01 | 已改 | `6aff8ca5` 保留物件分桶，对完全落在塔外的 4×4 纯绘制块逆序找最后一个可见格，保留拾取暂存区写入。跨界块和鼠标拾取仍走完整检查。 |
| E02 | 保留 | `MeshTopology`、GL/WebGPU 网格路径及 `BufferedDraw` 已共享拓扑或按状态合批。尚无实机数据表明跨物件合批能抵消屏外绘制，也不能随意交换半透明提交顺序。 |
| E03 | 已改 | `a4e34e96` 在可选的 GL 实例化地形路径中按可见角点矩形上传灯光，保留最右及最下边界，纹理仍为 108×152。常规绘制回退保留。 |
| E04 | 跳过 | `TowerFloor.h` 的两个 TileGrass 文件是地表纹理。没有逐叶片色带的着色器或已确认的缺槽。 |
| E05 | 跳过 | 没有按随机密度生成草叶实例的构建循环，不能把 MuNew 的草地缓存移植到地表纹理上。 |
| E06 | 待测 | 阴影视图依赖相机、光照和动态遮挡。未建立静态投影失效的整机对照前，保留每帧更新。 |
| E07 | 保留 | `WebGPU/Renderer.cpp` 的 `EnsureBloom` 已把中间目标宽高各缩到四分之一。继续降低分辨率需先看实际光晕边缘和混合效果。 |
| E08 | 待测 | 网页入口检查 WebGPU 和 JSPI，记录软件适配器信息。Mesa 软件 GL 只能验证 GL 分支，未据此改变后端选择、默认画质或计算路径。 |

## F　角色、交互与寻路

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| F01 | 已改 | `c5dc1f97` 将插值候选缩到同一模拟步前后连续的槽，保持池内顺序，绘制时再核对身份和复用代次。模拟更新仍执行。 |
| F02 | 保留 | `BuildAnimationTracks` 在加载模型时生成共享轨道。角色持有播放状态，没有逐角色创建全部动画组的过程。 |
| F03 | 保留 | `ObjectPose.cpp` 已核对模型、动作、角度、头部及骨骼状态再复用。动态包围盒仍参与选中，未放宽失效条件。 |
| F04 | 已改 | `5bd2de7e` 在本地全量背包解码结束后统一通知装备观察器。`aaa5acd4` 用实际属性与装备观察逻辑核对变化。远端外观走既有视野更新，不引入异步换装队列。 |
| F05 | 已改 | `e7eeff8e` 一次遍历完成地面物品高亮和最近候选选择。仍按当前投影更新，不跨相机变化缓存屏幕坐标。 |
| F06 | 已改 | `3f8df295` 调整 A* 堆时每层移动一个节点，保留相同代价时的父节点和左子节点优先级。保留数值墙阈值、斜角、攻击半径、最近可达点与 14 步上限。自动寻路按行展开来自分支上的 `53984d7e`。 |
| F07 | 已测 | 对地面掉落核对 4,104 次选择和整个物品池，覆盖同距离、24 像素边界与极端屏外坐标。角色精确碰撞仍有选中和队伍交互副作用，未给点击或拖动增加近似筛选。 |

## G　特效与地面光

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| G01 | 已改 | `f05fba53` 用前帧样本索引替换第二份完整身份表。`11efc802` 对新槽先查已保存地址，避免扫描所有备份。已保存的同址对象仍连同骨骼一起失效，空指针的全局块处理保留。 |
| G02 | 已改 | `04ba8907` 将关节的四个 XYZ 角点和拖尾两侧的 XYZ 按行插值，保持首尾取值及伸长时的上一行选择。武器拖尾相邻边共享另见同分支 `c8f2ec15`。 |
| G03 | 保留 | 地面效果已有直接网格索引与批量顶点提交。贴花的高度、遮罩和材质可能不同，未跨实例共享可变采样。 |
| G04 | 已改 | `7092cdbe` 复活和传送光环的相邻段共用旋转边。每圈旋转矩阵 24→13 次，向量旋转 48→26 次，保留独立的 360° 端点。原批处理已合并提交，不能把减少 Begin/End 的次数当成减少 GPU 绘制调用。 |
| G05 | 已改 | `47faf804` 排除半径外和零权重候选。`37ca3678` 用 304 字节记录每行已恢复的连续区间，点光写入前使该行失效。偏移、地图接缝、负色、超过 1 的亮度、屏外旧值及重载均回放。 |
| G06 | 已改 | 塔一没有雪痕或灼烧画布，将矩形上传思路用于 E03 的 GL 地形灯光。同一项节省只统计一次。 |
| G07 | 已改 | 跳过不连续、已释放或已换代的插值候选，保留原生粒子数量、随机序列、寿命及远处闪光。没有引入距离降质阈值。 |

## H　联机行为

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| H01 | 已改 | F3/10 先检查帧长度、数量、槽、重复及多格占用，再一次发布 12 个穿戴槽和 64 个背包槽。支持 C2 和归一化后的长 C4。`d977b51c` 修复 0x26、0x27 宽窄字段交替时旧生命、魔力和 AG 重新出现的兼容问题。当前服务器通常发送完整字段。 |
| H02 | 已改 | `4b47a6da` 修复弓弩与技能续追只在本地行走的问题。先发既有移动路径，到达后仍在实际停步格发停止，再攻击。分支上的 `7dad4064` 支持 1 至 14 步。`dc089a1f` 增加长距离跑射追击的单次中途同步，远端观察仍待核对。禁行、断线和无路时不发新的追击。 |
| H03 | 已改 | `6c20c6c2` 在合法 F3/04 复活时清旧路线、动作和目标。同分支 `36b6f48a` 处理地图双击。结合 `fef939ed` 的输入复位和 D04 的同层回城修复，验证短包无副作用，复活后静止且可接新命令。 |
| H04 | 已测 | 当前是游客会话，未发现清单所述的多账号簿和自动重连器。覆盖 Cookie 拒绝、游客身份错误、角色槽复用、装备隔离及重连，不改账号模型。 |
| H05 | 已测 | `ca8f1784` 用 17 种弓弩和空手、本地和远端、两档强化与两种染色状态、五种发射配置做 720 组回放。检查效果编号、着色与退出清理。技能命中和伤害时序另走服务端测试。 |

## I　检出、安装与发布

| 编号 | 处理 | 在 MuLite 中的判断和证据 |
| --- | --- | --- |
| I01 | 保留 | `prepare.py` 依据清单排除 7,057 个无需参与制作的退役文件。源树、玩家资源导出和浏览器实际传输分开统计。 |
| I02 | 跳过 | 当前没有要从原件还原的多份相同分片。按清单复核资源，不引入硬链接或多份同步更新机制。 |
| I03 | 已测 | 用固定上游的真实输入验证源码补丁可还原。没有跨版本玩家二进制差分协议，也没有旧版装机样本，不能承诺增量下载大小。 |
| I04 | 已改 | `9c44199c` 对导出目录只遍历一次，校验父目录、文件和指纹。`56ae536f` 增加离线发布检查。分支上的 `ed5b8ce0` 另加入元数据复用和大资源流式校验。 |

## H02 交接重点

### 已提交的本地追击同步

`Player_InputTick` 调用 `Combat_AdvanceHeroPath`。活着且可移动的弓弩精灵处于跑动追击（`MovementType=3`、`Run>=40`）时，9–14 步路线在已走完的中间格补发一次剩余路径。保持原终点、冷却、停步后攻击的顺序和服务端判定。短程、步行、近战、技能与受限状态不增加这一包。

- 本地离线串联真实 `CGMoveRecv`、ACK、`ObjectMoveProc`。速度 12/15 的 3,920 例初始路线均通过。客户端每 40 ms、服务端每 100 ms 推进，距上一步 0/100/200/300/400/1000 ms，按客户端时点停步从 4,536/4,704 提高到 4,704/4,704。140 条路线在六种时序下共补发 840 次。另做过 8,064 个偏移样本和 13,776 个强化靴样本，复验应重建输入。
- 实时时钟例子从 (204,5) 追击 (219,5)，2,680 ms 在 (214,5) 停步。原服务端位置 (209,5)，相差 5 格超过容差 4。1,320 ms 补发后相差 2 格，停步获准。未放宽服务端容差。

### 未提交的观察者实验

在 `client/src/net/Recv/Recv_Viewport.cpp` 的 `NetRecv_10`，远端收到同终点 0x10 可能从缓存格重新寻路，选中另一条等代价路线。对比只收到首包和加收中途包的逐帧坐标。零偏移时 265 条中 148 条偏离超过 0.01 格，最大约 2.28 格，到达时差最多 40 ms，终点一致。负 120 ms 还观察到一次回退。

临时试验先更新 `TargetAngle`，仅在远端角色类型 390、职业低三位为 2、跑动值至少 40、正在移动、非出现阶段、持弓弩、`last=PathNum-1` 在 9–14、`0 < PathCurrent` 且 `PathCurrent+1 < last`、缓存目标和路径尾格均等于新终点时保留当前插值。九档各 265 条正例中偏离降为零。**同一终点也可能是合法纠偏**，接手时先确认当前分支是否已有修复，再补死亡、传送、0x11、换目标、路径失效、动态阻塞、乱序、同终点真实改道、非弓角色和本地英雄反例。校验朝向更新、逐帧位置、到达时刻和最终停步，无法区分纠偏时暂缓合入。

## 临时实验与取舍

以下数值只适用于各自的测试负载。百分比按每对候选耗时除以原耗时再减一取中位数，负值代表耗时下降。

| 实验 | 观察 | 后续判断 |
| --- | --- | --- |
| F06 寻路 | 17 轮，单步、空图 5/30 步、15% 墙 5/30 步分别为 −0.7%、−13.5%、−14.5%、−9.3%、−7.0%。另跑 25 万条，成功 223,949 条，全部 33 字节输出一致 | 保留堆调整。短路与邻格特判没有足够理由增加分支，墙阈值与平局顺序保持原样 |
| G01 地址复用 | 1,024/4,096 个存量各新增 64 个，97.706→54.336、328.740→147.633 µs。4,096 中复用 16 个有一次 185.760→228.127 µs | 49 轮复核未显示稳定复用收益，放弃加宽指针表，保留新增槽快速检查 |
| G02 逐行插值 | 16 轮，94/922/9,215 个活跃槽，singlerow 普通 apply −8.48/−16.28/−16.68%，长尾 −57.48/−54.78/−25.92% | 选局部逐行实现，避免调整全局数学函数。另一个 inlinerow 变体未采用 |
| G05 地面光 | 17 轮，40×40 静止无新增光源 −46.3%，移动且 64 光源 +0.2%。首帧/静止/平移/重照复制 19,200/0/1,920/2,400 字节 | 收益依赖相机和脏行，移动重负载接近持平 |
| B02/B05 启动 | Node 合成 101 轮，5016c6fa 与含 7dad0420 的组合对比，热启动脚本 P50 94.37→53.83 ms，冷启动脚本 P99 512.87→549.82 ms | 无法拆分每次提交的贡献。网关临时字节 10,967,182→26,633,827，需在含 605a676a 的版本复测，不能据此推断当前浏览器峰值 |
| 批量复制 | 旧实现自比作为噪声对照。连续复制在 9,215 槽有收益，在 922 槽反向变化。见下表 | 未提交。按密度和分布分别观察，暂不引入切换阈值 |

## 回归范围

`37ca3678` 时联合回归通过 19 组，含 52 帧特效、18 帧地形零差异。此前盾牌和长枪对照 8 帧中 3 帧分别差 4、3、1 像素，最大占比 0.00588%，需保留这一例外。另做过 20 个翻译单元独立编译、532 个输入还原和 27 个补丁往返。服务端用 Linux G++ -O2 本地构建，部分测试用 ASan/UBSan，未开启泄漏检测。`dc089a1f` 后有定向回归，未在该版本重跑完整 19 组。尚缺干净安装后的完整客户端、真机 GPU 和真实联网验收。

## 七组被中断的长测

暂停时主动中断，退出码 130。表内为最后落盘的检查点。多任务同时运行会影响尾延迟，历史数据不能拼接成一次连续运行。没有完整稳态内存或无泄漏结论。

| 原日志 | 负载与计划 | 暂停前证据 |
| --- | --- | --- |
| soak.txt | c5dc1f97 后早期 FX，种子 20270101，25 Hz，162,500 步 | 69,000 步，2,760 s。末列空对象表示未采到内存 |
| rows-soak.txt | 04ba8907 逐行版，种子 20270102，25 Hz，108,000 步 | 28,500 步，1,140.16 s |
| memsoak.txt | 较早的双实现 FX 对照进程，种子 3208，25 Hz，91,500 步，每 15 s 读子进程 /proc 状态 | 49,500 步，1,980 s，末次 RSS 51,748 KiB，HWM 53,600 KiB。含对照实现与测试夹具 |
| runtime-75.csv | 路径、收包与披风合成负载，计划 4,500 s | 1,440 s，36,000 tick，39,960 条路线，109,817 包。计数累计，时间分位和超过 50 ms 次数按窗口，不能视为游戏帧率 |
| fx-long.txt | 早期版，每 180 s 一轮，500 步，种子 341+11i，31 轮 | 15 轮有记录 |
| rows-long.txt | 逐行版，同间隔和步数，种子 202701+29i，21 轮 | 7 轮有记录，后缀 25 表示长尾 25 节 |
| bulk.txt | 24 轮 × 5 变体 × 9 档活跃槽，间隔 67 s，随机顺序种子 8792，每轮种子 731+i | 450 条，10 轮。仅汇总完整配对，原记录保留零槽 |

### 批量复制的配对耗时变化

单位为 %。reference 是同实现自比。3,069 和 4,607 为连续分布，勿与相近的周期分布混算。

| 活跃槽 | reference | contiguous | stride8 | stride32 | stride128 |
| --- | --- | --- | --- | --- | --- |
| 0 | -0.94 | -1.33 | -2.47 | -1.82 | -0.74 |
| 94 | -2.60 | +1.05 | -0.47 | -0.06 | +0.87 |
| 922 | +1.17 | +8.46 | +3.52 | +6.24 | +8.47 |
| 3069 | -0.00 | -0.42 | +4.60 | -5.36 | +3.32 |
| 3075 | +0.50 | +3.58 | +8.47 | +2.49 | +10.10 |
| 4607 | +5.36 | -6.55 | +14.25 | +1.45 | +2.57 |
| 4608 | +1.99 | +5.00 | +9.32 | +8.68 | +6.49 |
| 8293 | -2.60 | -8.57 | +2.22 | -6.12 | -6.84 |
| 9215 | +2.64 | -9.20 | +13.13 | +4.47 | -1.46 |

### 两版 FX 分轮采样

每格为各轮 CPU 中位耗时的中位数（参考→候选，µs），括号为配对变化中位数。两版测试时段和种子不同，分别对照各自参考实现。

| 日志 | 阶段 | 活跃槽 | 轮数 | 耗时与变化 |
| --- | --- | --- | --- | --- |
| fx-long | capture | 0 | 15 | 147.610 → 27.020 (-81.49%) |
| fx-long | apply | 0 | 15 | 127.435 → 0.050 (-99.96%) |
| fx-long | capture | 94 | 15 | 157.450 → 34.645 (-77.84%) |
| fx-long | apply | 94 | 15 | 132.040 → 7.335 (-94.50%) |
| fx-long | capture | 922 | 15 | 201.120 → 93.270 (-54.63%) |
| fx-long | apply | 922 | 15 | 254.900 → 113.435 (-53.00%) |
| fx-long | capture | 9215 | 15 | 2079.900 → 2066.100 (-11.81%) |
| fx-long | apply | 9215 | 15 | 1674.450 → 1881.750 (+5.11%) |
| rows-long | capture | 0 | 7 | 161.455 → 26.380 (-83.29%) |
| rows-long | apply | 0 | 7 | 120.355 → 0.055 (-99.95%) |
| rows-long | capture | 94 | 7 | 162.730 → 37.090 (-77.35%) |
| rows-long | apply | 94 | 7 | 135.650 → 6.790 (-95.22%) |
| rows-long | capture | 922 | 7 | 270.890 → 135.505 (-52.86%) |
| rows-long | apply | 922 | 7 | 252.825 → 89.325 (-66.82%) |
| rows-long | capture | 9215 | 7 | 2392.350 → 2189.050 (-6.14%) |
| rows-long | apply | 9215 | 7 | 1873.700 → 1547.950 (-17.39%) |
| rows-long | capture25 | 94 | 7 | 155.885 → 34.720 (-77.49%) |
| rows-long | apply25 | 94 | 7 | 156.255 → 10.075 (-93.90%) |
| rows-long | capture25 | 922 | 7 | 244.110 → 93.190 (-57.01%) |
| rows-long | apply25 | 922 | 7 | 407.815 → 120.085 (-70.00%) |
| rows-long | capture25 | 9215 | 7 | 2441.300 → 2098.950 (-10.07%) |
| rows-long | apply25 | 9215 | 7 | 4202.500 → 2869.100 (-22.70%) |

## 本轮提交索引

按提交顺序列出本轮工作。同分支其他提交见 Git 历史。

- [6d755ed3](https://github.com/LeoSasion/MuLite/commit/6d755ed3a5393cb2631810d026ef829db6ea09a7) web: start after pack verification without waiting on Cache Storage (B02/B05)
- [9c44199c](https://github.com/LeoSasion/MuLite/commit/9c44199c773eb702f8818b2580b25ed1fa77788d) build: verify exported files during one directory walk (I04)
- [47faf804](https://github.com/LeoSasion/MuLite/commit/47faf804231c1b5f4fb1f41f48062be5ba4cc5dd) terrain: skip zero-weight rows and exterior light samples (G05)
- [5016c6fa](https://github.com/LeoSasion/MuLite/commit/5016c6fa5a3c07e3f207543f679e9659e766144f) web: distinguish adapter, session, verified pack and playable milestones (A01)
- [f05fba53](https://github.com/LeoSasion/MuLite/commit/f05fba534cd0af49c57db157831ac34f288f2ac7) fx: store the previous sample index instead of a second identity table (G01)
- [c5dc1f97](https://github.com/LeoSasion/MuLite/commit/c5dc1f97f5031bf522a710270b7269df1f890e35) fx: interpolate only slots with a continuous sample pair (F01/G07)
- [5bd2de7e](https://github.com/LeoSasion/MuLite/commit/5bd2de7e5a94ee5636c24e744f88351713c6b296) inventory: validate and publish a complete F3:10 snapshot once (H01/F04)
- [6c20c6c2](https://github.com/LeoSasion/MuLite/commit/6c20c6c20f70c1b473eeaafc8f7ab2c3e2a4eae3) net: discard pre-death autowalk and pending actions after a valid revival (H03)
- [3510fc73](https://github.com/LeoSasion/MuLite/commit/3510fc731a8c6660555b071509cb0d332fd9670d) scene: clear character-bound shields in one joint pass (D06/G01)
- [aaa5acd4](https://github.com/LeoSasion/MuLite/commit/aaa5acd49b93ea2f239a0b63d541a95f19517a73) test: exercise inventory refresh with the production equipment observer (H01/F04)
- [e7eeff8e](https://github.com/LeoSasion/MuLite/commit/e7eeff8e999c19c136e4a0f603e38fc9dfb7bd05) input: update ground highlights and select the nearest drop in one pass (F05/F07)
- [a4e34e96](https://github.com/LeoSasion/MuLite/commit/a4e34e96dce40010a259edf5c6144c1a631f81fc) gl: restrict terrain light uploads to the validated corner rectangle (E03/G06)
- [7092cdbe](https://github.com/LeoSasion/MuLite/commit/7092cdbe0106ed1a76c0b9597e8e725e0b9bedb8) fx: reuse the shared edges of the two revival rings (G02/G04)
- [6aff8ca5](https://github.com/LeoSasion/MuLite/commit/6aff8ca51ba1410b2184511fba0242becb95a302) terrain: skip redundant tile draws in blocks wholly outside LT1 (E01)
- [2c6a9fbb](https://github.com/LeoSasion/MuLite/commit/2c6a9fbb572f9c2f8dd55450877a563b991c7dca) net: cancel a pre-gate route on same-floor returns (D04/H03)
- [b4af226b](https://github.com/LeoSasion/MuLite/commit/b4af226b0d3b2b17b4c6274c215ab71056a1c387) profile: report frame P50/P99 and strict >50 ms counts without extra copies (A01)
- [56ae536f](https://github.com/LeoSasion/MuLite/commit/56ae536f637608a6e64820509998fc587db42724) test: validate release deltas and asset records before preparing a checkout (A03/I04)
- [4b47a6da](https://github.com/LeoSasion/MuLite/commit/4b47a6da4b3bb7d4bd566ffb680ad61731eec3dc) combat: publish queued approach paths before starting local movement (H02)
- [3f8df295](https://github.com/LeoSasion/MuLite/commit/3f8df295204b913340faedabd200be56923857f1) path: move one heap node per level during A* sifting (F06)
- [11efc802](https://github.com/LeoSasion/MuLite/commit/11efc8027adf86c1e67a135e101ad314abfa5175) fx: avoid scanning saved render blocks for fresh slots (G01)
- [d977b51c](https://github.com/LeoSasion/MuLite/commit/d977b51cb4666e6ba41b3d719efefe5a3115b5b5) net: retire superseded wide vital values on legacy updates (H01)
- [ca8f1784](https://github.com/LeoSasion/MuLite/commit/ca8f178470453e46401c69ea251f34af5390f05c) test: cover all stocked bows, crossbows and unarmed launches (H05)
- [04ba8907](https://github.com/LeoSasion/MuLite/commit/04ba8907f8e71894703eeace4ab147c1e4d6e7a7) fx: blend joint corners and trail coordinates one row at a time (G02/G04)
- [37ca3678](https://github.com/LeoSasion/MuLite/commit/37ca367837f3bdcf5f1b3771d382dc06a7736b67) terrain: restore only dirty or newly visible light spans (G05)
- [dc089a1f](https://github.com/LeoSasion/MuLite/commit/dc089a1f03694931b593afbc25e1511f32b623ab) combat: synchronize long running bow pursuits at a completed tile (H02)
- [316e5120](https://github.com/LeoSasion/MuLite/commit/316e5120c489c69f993b5eca60a133f945f1515c) docs: add the original MuNew optimization migration checklist

## 新机器复跑

在仓库根目录按 README 准备依赖和上游，使用含 `c3f370e` 历史的检出。以下为新工作区命令，已有开发树先保护本地改动。原实验夹具、临时二进制和候选代码未随本文提交，文末嵌入的是历史输出。仓库脚本跑的是检出版本，复现旧实现要在相应提交另建工作目录。

```bash
git fetch origin
git switch perf/mulite-8.9-visual-baseline
git pull --ff-only
git rev-parse HEAD
python3 -B tests/check_release.py
python3 -B tools/prepare.py --apply
python3 -B tools/install.py --game Mu-Linux --verify
bash tests/test_online.sh Mu-Linux
bash tests/check_revival.sh Mu-Linux/client/src
python3 -B tests/check_visual_suite.py Mu-Linux
python3 -B tests/check_pathfinding.py --bench
python3 -B tests/check_fx.py --game Mu-Linux --bench
```

确认恢复长测后使用独立日志目录。以下顺序执行，全部跑完超过两小时。报告时按实际经过时间注明未完成项。内存复测时另每 15 s 采集测试子进程的 VmRSS、VmHWM 和 VmData，避免误采 Python 启动器。长测中断后保留日志，另起目录重跑。

```bash
set -euo pipefail
out=$(mktemp -d)
echo "$out"
git rev-parse HEAD > "$out/revision"
python3 -B tests/check_soak.py Mu-Linux --seconds 4500 | tee "$out/runtime-75.csv"
for spec in 20270102:108000 20270101:162500 3208:91500; do
  seed=${spec%:*}
  python3 -B tests/check_fx.py --game Mu-Linux --seed "$seed" --steps "${spec#*:}" --hz 25 | tee "$out/fx-$seed.log"
done
```

分轮基准使用 `tests/check_fx.py --game Mu-Linux --bench --steps 500 --seed N`，按表中从 0 开始的 i 计算 N，以开始时间为准定时。批量复制实验需重建五个变体，每轮交替链接顺序，每个变体先通过 70 步一致性回放，再收集九档耗时。保留自比对照，避免把噪声当成收益。

## 历史输出

下列文件名是实验时的标签，内容已嵌入。时间戳为 UTC，经过时间为秒。bulk 每行依次为轮次、变体、活跃槽、参考微秒、候选微秒、经过秒数。

<details>
<summary>H02 本地服务端与观察者原版、临时版</summary>

```text
--- baseline.log ---
GameServer movement policy 2, tolerance 4, budget 2000, ms per tile 250
STOP rejected src=(202,28) requested=(191,17) server=(196,22) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,28) requested=(191,17) server=(196,22) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,28) requested=(191,17) server=(196,22) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,28) requested=(191,17) server=(196,22) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,28) requested=(191,17) server=(196,22) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,28) requested=(191,17) server=(196,22) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,28) requested=(191,17) server=(196,22) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(219,5) requested=(210,5) server=(215,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(219,5) requested=(210,5) server=(215,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(219,5) requested=(210,5) server=(215,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(219,5) requested=(210,5) server=(215,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(219,5) requested=(210,5) server=(215,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(219,5) requested=(210,5) server=(215,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(219,5) requested=(210,5) server=(215,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(219,5) requested=(209,5) server=(214,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(202,20) requested=(191,31) server=(196,26) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,20) requested=(191,31) server=(196,26) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,20) requested=(191,31) server=(196,26) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,20) requested=(191,31) server=(196,26) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,20) requested=(191,31) server=(196,26) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,20) requested=(191,31) server=(196,26) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(202,20) requested=(191,31) server=(196,26) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(162,16) requested=(162,7) server=(162,12) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,16) requested=(162,7) server=(162,12) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,16) requested=(162,7) server=(162,12) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,16) requested=(162,7) server=(162,12) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,16) requested=(162,7) server=(162,12) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,16) requested=(162,7) server=(162,12) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,16) requested=(162,7) server=(162,12) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,16) requested=(162,6) server=(162,11) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,1) requested=(162,10) server=(162,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,1) requested=(162,10) server=(162,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,1) requested=(162,10) server=(162,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,1) requested=(162,10) server=(162,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,1) requested=(162,10) server=(162,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,1) requested=(162,10) server=(162,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,1) requested=(162,10) server=(162,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(162,1) requested=(162,11) server=(162,6) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(187,35) requested=(198,24) server=(193,29) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,35) requested=(198,24) server=(193,29) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,35) requested=(198,24) server=(193,29) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,35) requested=(198,24) server=(193,29) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,35) requested=(198,24) server=(193,29) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,35) requested=(198,24) server=(193,29) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,35) requested=(198,24) server=(193,29) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(204,5) requested=(213,5) server=(208,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(204,5) requested=(213,5) server=(208,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(204,5) requested=(213,5) server=(208,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(204,5) requested=(213,5) server=(208,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(204,5) requested=(213,5) server=(208,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(204,5) requested=(213,5) server=(208,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(204,5) requested=(213,5) server=(208,5) gap=5 steps=9 speed=15 age=0 elapsed=2400
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=0 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=100 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=200 elapsed=2680
STOP rejected src=(204,5) requested=(214,5) server=(209,5) gap=5 steps=10 speed=15 age=300 elapsed=2680
STOP rejected src=(187,13) requested=(198,24) server=(193,19) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,13) requested=(198,24) server=(193,19) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,13) requested=(198,24) server=(193,19) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,13) requested=(198,24) server=(193,19) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,13) requested=(198,24) server=(193,19) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,13) requested=(198,24) server=(193,19) gap=5 steps=11 speed=15 age=0 elapsed=4160
STOP rejected src=(187,13) requested=(198,24) server=(193,19) gap=5 steps=11 speed=15 age=0 elapsed=4160
PASS real CGMoveRecv, ACK, ObjectMoveProc and all endpoints 3920/3920; client-paced stops 4536/4704
refresh frames 0

--- updated.log ---
GameServer movement policy 2, tolerance 4, budget 2000, ms per tile 250
PASS real CGMoveRecv, ACK, ObjectMoveProc and all endpoints 3920/3920; client-paced stops 4704/4704
refresh frames 840

--- base_real.log ---
GameServer movement policy 2, tolerance 4, budget 2000, ms per tile 250
trace baseline.bin, tile=(204,5) target=(219,5), previous step 0 ms ago, client 2680 ms, update at 0 ms
actual server step times (ms) 403 900 1400 1900 2400
baseline.bin stop rejected, grid difference 5, final=(209,5), expected=(214,5), response count 2

--- updated_real.log ---
GameServer movement policy 2, tolerance 4, budget 2000, ms per tile 250
trace updated.bin, tile=(204,5) target=(219,5), previous step 0 ms ago, client 2680 ms, update at 1320 ms
actual server step times (ms) 400 900 1400 1900 2400
updated.bin stop accepted, grid difference 2, final=(214,5), expected=(214,5), response count 1

--- original.log ---
delay -200ms: 265 flights, deviated 162, back 0, longer 9, shorter 55, max delta 40ms 228.14/100 units
delay -120ms: 265 flights, deviated 162, back 1, longer 15, shorter 47, max delta 40ms 228.17/100 units
delay -80ms: 265 flights, deviated 155, back 0, longer 15, shorter 45, max delta 40ms 228.07/100 units
delay -40ms: 265 flights, deviated 150, back 0, longer 16, shorter 33, max delta 40ms 228.11/100 units
delay +0ms: 265 flights, deviated 148, back 0, longer 32, shorter 18, max delta 40ms 228.01/100 units
delay +40ms: 265 flights, deviated 155, back 0, longer 6, shorter 52, max delta 40ms 169.49/100 units
delay +80ms: 265 flights, deviated 153, back 0, longer 6, shorter 50, max delta 40ms 169.71/100 units
delay +120ms: 265 flights, deviated 141, back 0, longer 5, shorter 48, max delta 40ms 169.91/100 units
delay +200ms: 265 flights, deviated 139, back 0, longer 4, shorter 40, max delta 40ms 168.82/100 units

--- updated.log ---
delay -200ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay -120ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay -80ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay -40ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay +0ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay +40ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay +80ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay +120ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
delay +200ms: 265 flights, deviated 0, back 0, longer 0, shorter 0, max delta 0ms 0.00/100 units
```

</details>

<details>
<summary>短测、微基准与 H02 后的定向回归</summary>

```text
--- ring-current.txt ---
PASS 14400 rings, 691200 vertices, submission order, color and UV
Median CPU ns/ring 1373.2 -> 735.0

--- hover2.txt ---
PASS 4104 picks and complete pool byte comparisons
  0% visible: 2257.2 -> 1205.4 CPU ns/query, checksum 0
  1% visible: 3087.0 -> 1484.6 CPU ns/query, checksum 1136172
 10% visible: 2968.5 -> 1448.2 CPU ns/query, checksum 13236972
 50% visible: 8205.2 -> 3874.9 CPU ns/query, checksum 36936312
100% visible: 6696.0 -> 5849.6 CPU ns/query, checksum 46671048

--- blocks.txt ---
Window (140,116) 48x48: 2304 -> 1494 tile calls
Window (180,60) 40x40: 1600 -> 1600 tile calls
1024 cases: 485458 faces, 431784 picks matched. Draw tests 1019494 -> 716860, tile calls 911926 -> 630757

--- gl.txt ---
llvmpipe (LLVM 19.1.7, 256 bits), 4.5 (Core Profile) Mesa 25.0.7-2+deb13u1
PASS 10 views, 368640 RGBA pixels matched, 558144 -> 158800 light bytes
llvmpipe (LLVM 19.1.7, 256 bits), 4.5 (Core Profile) Mesa 25.0.7-2+deb13u1
PASS 10 views, 368640 RGBA pixels matched, 558144 -> 158800 light bytes

--- web-start.txt ---
{
  renew: 40,
  fetch: 50,
  match: 3,
  put: 30,
  rounds: 101,
  warmup: 5,
  size: 12288712
}
cold preload P50/P95/P99 41.55/49.73/71.85 -> 41.71/45.37/52.09
cold script P50/P95/P99 176.09/397.83/512.87 -> 164.94/304.96/549.82
cold finished P50/P95/P99 222.11/512.39/558.02 -> 216.68/377.27/593.17
cold requests P50/P95/P99 1.00/1.00/1.00 -> 1.00/1.00/1.00
hot preload P50/P95/P99 41.55/52.29/86.84 -> 42.07/102.56/144.14
hot script P50/P95/P99 94.37/172.46/211.16 -> 53.83/134.34/166.31
hot finished P50/P95/P99 94.37/172.46/211.16 -> 53.83/134.34/166.31
hot requests P50/P95/P99 0.00/0.00/0.00 -> 0.00/0.00/0.00
cold script median paired change (ms) -7.42 faster pairs 60/101
hot script median paired change (ms) -40.10 faster pairs 94/101

--- gateway.txt ---
HTTP current
/main.data       gzip     8609525 B, revalidation 304/0 B
/main.js         gzip     114895 B, revalidation 304/0 B
/main.wasm       gzip     2242762 B, revalidation 304/0 B
/                gzip     963 B, revalidation 304/0 B
/browser.js      gzip     3348 B, revalidation 304/0 B
HTTP original
/main.data       gzip     8609525 B, revalidation 304/0 B
/main.js         gzip     114895 B, revalidation 304/0 B
/main.wasm       gzip     2242762 B, revalidation 304/0 B
/                identity 1597 B, revalidation 304/0 B
/browser.js      identity 7726 B, revalidation 304/0 B
original wall_ms P50 369.937108 P95 540.280963
original cpu_ms P50 357.337316 P95 540.240383
original temporary_bytes P50 10967182 P95 10967182
current wall_ms P50 370.10068 P95 483.416137
current cpu_ms P50 370.065413 P95 483.3879
current temporary_bytes P50 26633827 P95 26633827

--- stage-current.txt ---
867 synthetic files, verify median 197.037 ms, peak 630609 B
export median 403.720 ms

--- add.txt ---
PASS 8192 accumulated light grids and GPU calls, 132100 RGB samples
add range=2 median CPU ns/call 143.75 -> 104.46
add range=3 median CPU ns/call 284.13 -> 216.09
add range=6 median CPU ns/call 1120.32 -> 936.42
sample range=0 median CPU ns/call 12.28 -> 12.22

--- restore.txt ---
PASS 8192 accumulated light grids and GPU calls, 132100 RGB samples
PASS 2052 full-grid frame checks. 40x40 bytes first=19200 idle=0 pan=1920 relight=2400
add range=2 median CPU ns/call 169.45 -> 126.74
add range=3 median CPU ns/call 351.81 -> 290.57
add range=6 median CPU ns/call 1142.27 -> 1055.28
sample range=0 median CPU ns/call 13.62 -> 12.92

--- derived.txt ---
PASS fresh and reused slots, generations, bones, duplicates, growth, globals and reload
PASS fresh and reused slots, generations, bones, duplicates, growth, globals and reload
live_kind_burst before current
128_new_0 31.588 36.23
128_new_1 30.914 30.058
128_new_16 31.424 26.012
128_new_64 37.222 33.502
128_reuse_16 29.13 33.262
1024_new_0 51.232 54.998
1024_new_1 52.724 56.098
1024_new_16 59.278 49.758
1024_new_64 97.706 54.336
1024_reuse_16 72.654 60.242
4096_new_0 171.46 143.907
4096_new_1 164.56 153.173
4096_new_16 185.76 144.633
4096_new_64 328.74 147.633
4096_reuse_16 185.76 228.127

--- path-bulk.txt ---
PASS path boundaries, scratch reuse, radius, corners and partial paths
PASS 250000 routes, 223949 successful, all 33 output bytes identical
PASS path boundaries, scratch reuse, radius, corners and partial paths
PASS 10000 routes, 8939 successful, all 33 output bytes identical

--- roundtrip.txt ---
reverse OK 532
apply, rollback and reapply OK 27 0e8f0030f15d3d8ce9a1777e9fde495d606386a5

--- merge-h02.txt ---
PASS F3:10 atomic inventory, 2x2 edge, C2/C4, empty snapshot
PASS C1:10 directions and endpoints for 1-14 steps, mid-chase refresh, wall, busy, empty, oversized and lost server
PASS queued ranged and skill approaches, stop before attack, no route while blocked or offline
PASS 0x26/27 inventory and vitals, F3:04 reset for movement, pickup, NPC, attack and skill, stale and fresh map double clicks, wide stats and 0x1C home gate
PASS bow and crossbow launch dispatch, local and remote weapons, glow isolation, 720 cases
```

</details>

<details>
<summary>runtime-75.csv</summary>

```text
tick,elapsed_s,routes,successful,packets,resets,rss_kib,p50_us,p95_us,p99_us,max_us,over_50ms
1500,60.000,1665,1523,4601,1,2416,201,2225,5704,30189,0
3000,120.000,3330,3037,9154,2,2552,203,2359,9855,35623,0
4500,180.000,4995,4538,13715,3,2552,225,2841,13700,85418,3
6000,240.003,6660,6039,18348,4,2552,208,2087,10485,28411,0
7500,300.000,8325,7535,22850,5,2552,224,1802,9359,25163,0
9000,360.007,9990,9061,27336,6,2664,195,1173,5044,63854,1
10500,420.000,11655,10573,31946,7,2672,211,1935,7638,38140,0
12000,480.000,13320,12099,36518,8,2680,202,1936,9386,38024,0
13500,540.000,14985,13608,41098,9,2676,210,2017,11314,52802,1
15000,600.000,16650,15090,45625,10,2684,230,6026,17367,73598,2
16500,660.000,18315,16605,50150,11,2692,219,6037,15805,65611,1
18000,720.056,19980,18121,54682,12,2692,200,2084,16096,89483,1
19500,780.005,21645,19607,59295,13,2692,205,9700,29685,105963,6
21000,840.001,23310,21132,63871,14,2692,216,6701,18735,96415,2
22500,900.001,24975,22628,68535,15,2692,230,2081,12692,37496,0
24000,960.007,26640,24164,73068,16,2696,196,3935,16877,66255,1
25500,1020.000,28305,25672,77639,17,2696,202,3508,28620,78403,5
27000,1080.013,29970,27191,82208,18,2700,205,987,21501,78882,2
28500,1140.026,31635,28698,86823,19,2696,202,1073,23009,70096,2
30000,1200.014,33300,30177,91406,20,2700,229,14497,30866,84463,5
31500,1260.008,34965,31699,96002,21,2708,201,3311,15328,43740,0
33000,1320.008,36630,33227,100666,22,2712,204,3292,29780,75365,4
34500,1380.009,38295,34753,105256,23,2716,212,9242,28031,66889,4
36000,1440.000,39960,36268,109817,24,2716,214,7962,17869,57001,1
```

</details>

<details>
<summary>soak.txt</summary>

```text
2026-12-31T21:17:34 ['python3', '-B', 'MuLite/tests/check_fx.py', '--game', 'game', '--reference', 'fxbase/frame.patch', '--seed', '20270101', '--steps', '162500', '--hz', '25']
2026-12-31T21:18:42 PASS 1500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 60.03s {}
2026-12-31T21:19:42 PASS 3000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 120.00s {}
2026-12-31T21:20:42 PASS 4500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 180.00s {}
2026-12-31T21:21:42 PASS 6000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 240.22s {}
2026-12-31T21:22:42 PASS 7500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 300.00s {}
2026-12-31T21:23:42 PASS 9000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 360.19s {}
2026-12-31T21:24:42 PASS 10500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 420.40s {}
2026-12-31T21:25:42 PASS 12000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 480.00s {}
2026-12-31T21:26:42 PASS 13500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 540.00s {}
2026-12-31T21:27:42 PASS 15000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 600.00s {}
2026-12-31T21:28:42 PASS 16500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 660.02s {}
2026-12-31T21:29:42 PASS 18000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 720.10s {}
2026-12-31T21:30:42 PASS 19500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 780.00s {}
2026-12-31T21:31:42 PASS 21000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 840.05s {}
2026-12-31T21:32:42 PASS 22500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 900.01s {}
2026-12-31T21:33:42 PASS 24000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 960.00s {}
2026-12-31T21:34:42 PASS 25500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1020.01s {}
2026-12-31T21:35:42 PASS 27000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1080.00s {}
2026-12-31T21:36:42 PASS 28500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1140.12s {}
2026-12-31T21:37:42 PASS 30000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1200.00s {}
2026-12-31T21:38:42 PASS 31500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1260.00s {}
2026-12-31T21:39:42 PASS 33000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1320.00s {}
2026-12-31T21:40:42 PASS 34500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1380.04s {}
2026-12-31T21:41:43 PASS 36000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1440.44s {}
2026-12-31T21:42:42 PASS 37500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1500.00s {}
2026-12-31T21:43:42 PASS 39000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1560.00s {}
2026-12-31T21:44:42 PASS 40500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1620.00s {}
2026-12-31T21:45:42 PASS 42000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1680.21s {}
2026-12-31T21:46:42 PASS 43500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1740.00s {}
2026-12-31T21:47:42 PASS 45000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1800.00s {}
2026-12-31T21:48:42 PASS 46500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1860.07s {}
2026-12-31T21:49:42 PASS 48000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1920.00s {}
2026-12-31T21:50:42 PASS 49500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 1980.00s {}
2026-12-31T21:51:42 PASS 51000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2040.03s {}
2026-12-31T21:52:43 PASS 52500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2100.50s {}
2026-12-31T21:53:42 PASS 54000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2160.05s {}
2026-12-31T21:54:42 PASS 55500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2220.00s {}
2026-12-31T21:55:42 PASS 57000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2280.34s {}
2026-12-31T21:56:42 PASS 58500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2340.04s {}
2026-12-31T21:57:43 PASS 60000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2401.29s {}
2026-12-31T21:58:43 PASS 61500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2460.45s {}
2026-12-31T21:59:42 PASS 63000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2520.00s {}
2026-12-31T22:00:42 PASS 64500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2580.02s {}
2026-12-31T22:01:44 PASS 66000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2642.30s {}
2026-12-31T22:02:42 PASS 67500 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2700.13s {}
2026-12-31T22:03:42 PASS 69000 steps, 7 pools, snapshots and interpolated bytes, seed=20270101, 2760.00s {}
```

</details>

<details>
<summary>rows-soak.txt</summary>

```text
PASS 1500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 60.00s
PASS 3000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 120.00s
PASS 4500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 180.00s
PASS 6000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 240.07s
PASS 7500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 300.00s
PASS 9000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 360.00s
PASS 10500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 420.01s
PASS 12000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 480.19s
PASS 13500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 540.00s
PASS 15000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 600.00s
PASS 16500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 660.00s
PASS 18000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 720.02s
PASS 19500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 781.54s
PASS 21000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 840.68s
PASS 22500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 900.24s
PASS 24000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 960.09s
PASS 25500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 1020.49s
PASS 27000 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 1080.02s
PASS 28500 steps, 7 pools, snapshots and interpolated bytes, seed=20270102, 1140.16s
```

</details>

<details>
<summary>memsoak.txt</summary>

```text
0 {'VmHWM': 168, 'VmRSS': 168, 'VmData': 6200}
15 {'VmHWM': 28864, 'VmRSS': 28772, 'VmData': 27448}
30 {'VmHWM': 51308, 'VmRSS': 30516, 'VmData': 29184}
45 {'VmHWM': 53228, 'VmRSS': 29964, 'VmData': 28632}
60 {'VmHWM': 53304, 'VmRSS': 51472, 'VmData': 50140}
PASS 1500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 60.00s
75 {'VmHWM': 53304, 'VmRSS': 30072, 'VmData': 28648}
90 {'VmHWM': 53304, 'VmRSS': 30464, 'VmData': 29040}
105 {'VmHWM': 53304, 'VmRSS': 29676, 'VmData': 28252}
120 {'VmHWM': 53304, 'VmRSS': 51580, 'VmData': 50156}
PASS 3000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 120.00s
135 {'VmHWM': 53304, 'VmRSS': 30464, 'VmData': 29040}
150 {'VmHWM': 53304, 'VmRSS': 30464, 'VmData': 29040}
165 {'VmHWM': 53304, 'VmRSS': 30464, 'VmData': 29040}
PASS 4500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 180.00s
180 {'VmHWM': 53304, 'VmRSS': 51580, 'VmData': 50156}
195 {'VmHWM': 53304, 'VmRSS': 30072, 'VmData': 28648}
210 {'VmHWM': 53304, 'VmRSS': 30188, 'VmData': 28764}
225 {'VmHWM': 53304, 'VmRSS': 30388, 'VmData': 28964}
PASS 6000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 240.00s
240 {'VmHWM': 53304, 'VmRSS': 51748, 'VmData': 50324}
255 {'VmHWM': 53304, 'VmRSS': 30556, 'VmData': 29132}
270 {'VmHWM': 53304, 'VmRSS': 30556, 'VmData': 29132}
285 {'VmHWM': 53304, 'VmRSS': 30556, 'VmData': 29132}
PASS 7500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 300.00s
300 {'VmHWM': 53308, 'VmRSS': 51748, 'VmData': 50324}
315 {'VmHWM': 53308, 'VmRSS': 30556, 'VmData': 29132}
330 {'VmHWM': 53308, 'VmRSS': 30556, 'VmData': 29132}
345 {'VmHWM': 53308, 'VmRSS': 29216, 'VmData': 27792}
PASS 9000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 360.00s
360 {'VmHWM': 53308, 'VmRSS': 51748, 'VmData': 50324}
375 {'VmHWM': 53308, 'VmRSS': 30556, 'VmData': 29132}
390 {'VmHWM': 53444, 'VmRSS': 30200, 'VmData': 28776}
405 {'VmHWM': 53444, 'VmRSS': 30556, 'VmData': 29132}
PASS 10500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 420.01s
420 {'VmHWM': 53444, 'VmRSS': 51748, 'VmData': 50324}
435 {'VmHWM': 53444, 'VmRSS': 30556, 'VmData': 29132}
450 {'VmHWM': 53444, 'VmRSS': 30556, 'VmData': 29132}
465 {'VmHWM': 53444, 'VmRSS': 28980, 'VmData': 27512}
PASS 12000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 480.00s
480 {'VmHWM': 53444, 'VmRSS': 51748, 'VmData': 50324}
495 {'VmHWM': 53444, 'VmRSS': 30556, 'VmData': 29132}
510 {'VmHWM': 53444, 'VmRSS': 30200, 'VmData': 28776}
525 {'VmHWM': 53444, 'VmRSS': 28980, 'VmData': 27556}
PASS 13500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 540.00s
540 {'VmHWM': 53444, 'VmRSS': 51748, 'VmData': 50324}
555 {'VmHWM': 53444, 'VmRSS': 30556, 'VmData': 29132}
570 {'VmHWM': 53444, 'VmRSS': 30200, 'VmData': 28776}
585 {'VmHWM': 53444, 'VmRSS': 30556, 'VmData': 29132}
PASS 15000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 600.07s
600 {'VmHWM': 53512, 'VmRSS': 47332, 'VmData': 50324}
615 {'VmHWM': 53512, 'VmRSS': 30556, 'VmData': 29132}
630 {'VmHWM': 53512, 'VmRSS': 30556, 'VmData': 29132}
645 {'VmHWM': 53548, 'VmRSS': 28980, 'VmData': 27544}
660 {'VmHWM': 53548, 'VmRSS': 51748, 'VmData': 50324}
PASS 16500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 660.10s
675 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
690 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
705 {'VmHWM': 53548, 'VmRSS': 28980, 'VmData': 27556}
PASS 18000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 720.08s
720 {'VmHWM': 53548, 'VmRSS': 51748, 'VmData': 50324}
735 {'VmHWM': 53548, 'VmRSS': 30200, 'VmData': 28776}
750 {'VmHWM': 53548, 'VmRSS': 30200, 'VmData': 28776}
765 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
PASS 19500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 780.06s
780 {'VmHWM': 53548, 'VmRSS': 51748, 'VmData': 50324}
795 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
810 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
825 {'VmHWM': 53548, 'VmRSS': 30200, 'VmData': 28776}
PASS 21000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 840.00s
840 {'VmHWM': 53548, 'VmRSS': 51748, 'VmData': 50324}
855 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
870 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
885 {'VmHWM': 53548, 'VmRSS': 29684, 'VmData': 28260}
PASS 22500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 900.00s
900 {'VmHWM': 53548, 'VmRSS': 21692, 'VmData': 20140}
915 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
930 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
945 {'VmHWM': 53548, 'VmRSS': 28980, 'VmData': 27556}
PASS 24000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 960.00s
960 {'VmHWM': 53548, 'VmRSS': 51748, 'VmData': 50324}
975 {'VmHWM': 53548, 'VmRSS': 30556, 'VmData': 29132}
990 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1005 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
PASS 25500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1020.00s
1020 {'VmHWM': 53560, 'VmRSS': 51748, 'VmData': 50324}
1035 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1050 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1065 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1080 {'VmHWM': 53560, 'VmRSS': 51748, 'VmData': 50324}
PASS 27000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1080.21s
1095 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1110 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1125 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1140 {'VmHWM': 53560, 'VmRSS': 51748, 'VmData': 50324}
PASS 28500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1140.22s
1155 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1170 {'VmHWM': 53560, 'VmRSS': 30200, 'VmData': 28776}
1185 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
PASS 30000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1200.00s
1200 {'VmHWM': 53560, 'VmRSS': 51748, 'VmData': 50324}
1215 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1230 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1245 {'VmHWM': 53560, 'VmRSS': 28980, 'VmData': 27556}
1260 {'VmHWM': 53560, 'VmRSS': 51748, 'VmData': 50324}
PASS 31500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1260.64s
1275 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1290 {'VmHWM': 53560, 'VmRSS': 30200, 'VmData': 28776}
1305 {'VmHWM': 53560, 'VmRSS': 28980, 'VmData': 27556}
PASS 33000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1320.00s
1320 {'VmHWM': 53560, 'VmRSS': 51748, 'VmData': 50324}
1335 {'VmHWM': 53560, 'VmRSS': 30556, 'VmData': 29132}
1350 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29008}
1365 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
PASS 34500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1380.00s
1380 {'VmHWM': 53600, 'VmRSS': 39364, 'VmData': 37940}
1395 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1410 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1425 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
PASS 36000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1440.00s
1440 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
1455 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1470 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1485 {'VmHWM': 53600, 'VmRSS': 28980, 'VmData': 27556}
PASS 37500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1500.00s
1500 {'VmHWM': 53600, 'VmRSS': 22392, 'VmData': 20968}
1515 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1530 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1545 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1560 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
PASS 39000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1560.80s
1575 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1590 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1605 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1620 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
PASS 40500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1624.52s
1635 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1650 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1665 {'VmHWM': 53600, 'VmRSS': 25824, 'VmData': 24400}
1680 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
PASS 42000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1682.32s
1695 {'VmHWM': 53600, 'VmRSS': 30316, 'VmData': 28892}
1710 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1725 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
PASS 43500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1740.28s
1740 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
1755 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1770 {'VmHWM': 53600, 'VmRSS': 30228, 'VmData': 28776}
1785 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1800 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
PASS 45000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1801.47s
1815 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1830 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1845 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1860 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
PASS 46500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1861.40s
1875 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1890 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1905 {'VmHWM': 53600, 'VmRSS': 28980, 'VmData': 27556}
PASS 48000 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1920.54s
1920 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
1935 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
1950 {'VmHWM': 53600, 'VmRSS': 30200, 'VmData': 28776}
1965 {'VmHWM': 53600, 'VmRSS': 30556, 'VmData': 29132}
PASS 49500 steps, 7 pools, snapshots and interpolated bytes, seed=3208, 1980.00s
1980 {'VmHWM': 53600, 'VmRSS': 51748, 'VmData': 50324}
```

</details>

<details>
<summary>fx-long.txt</summary>

```text
0 5 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=341, 4.82s {"VmHWM": 51200, "VmRSS": 49368, "VmData": 50168}
0 11 capture live=0 median CPU us 136.850 -> 26.755 {}
0 11 apply live=0 median CPU us 123.455 -> 0.055 {}
0 11 capture live=94 median CPU us 157.450 -> 34.535 {}
0 11 apply live=94 median CPU us 131.775 -> 7.995 {}
0 11 capture live=922 median CPU us 244.470 -> 104.565 {}
0 11 apply live=922 median CPU us 230.555 -> 96.330 {}
0 11 capture live=9215 median CPU us 1415.100 -> 2412.200 {}
0 11 apply live=9215 median CPU us 1614.500 -> 1744.950 {}
1 185 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=352, 4.67s {"VmHWM": 51292, "VmRSS": 22628, "VmData": 21080}
1 190 capture live=0 median CPU us 146.685 -> 26.400 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
1 190 apply live=0 median CPU us 114.055 -> 0.050 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
1 190 capture live=94 median CPU us 153.145 -> 34.670 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
1 190 apply live=94 median CPU us 133.705 -> 7.335 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
1 190 capture live=922 median CPU us 196.230 -> 90.310 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
1 190 apply live=922 median CPU us 231.970 -> 113.435 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
1 190 capture live=9215 median CPU us 1991.000 -> 1485.300 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
1 190 apply live=9215 median CPU us 2239.350 -> 2074.300 {"VmHWM": 51292, "VmRSS": 8804, "VmData": 7224}
2 367 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=363, 6.67s {"VmHWM": 51540, "VmRSS": 21732, "VmData": 20184}
2 375 capture live=0 median CPU us 189.385 -> 37.365 {}
2 375 apply live=0 median CPU us 159.245 -> 0.050 {}
2 375 capture live=94 median CPU us 162.755 -> 36.070 {}
2 375 apply live=94 median CPU us 134.805 -> 8.130 {}
2 375 capture live=922 median CPU us 196.155 -> 87.990 {}
2 375 apply live=922 median CPU us 383.235 -> 113.420 {}
2 375 capture live=9215 median CPU us 1415.550 -> 1285.550 {}
2 375 apply live=9215 median CPU us 1530.400 -> 1523.400 {}
3 546 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=374, 5.59s {"VmHWM": 51408, "VmRSS": 34088, "VmData": 38884}
3 551 capture live=0 median CPU us 150.975 -> 29.750 {}
3 551 apply live=0 median CPU us 234.385 -> 0.055 {}
3 551 capture live=94 median CPU us 145.970 -> 33.870 {}
3 551 apply live=94 median CPU us 136.070 -> 7.480 {}
3 551 capture live=922 median CPU us 201.120 -> 93.375 {}
3 551 apply live=922 median CPU us 235.990 -> 115.635 {}
3 551 capture live=9215 median CPU us 1832.550 -> 1834.800 {}
3 551 apply live=9215 median CPU us 1275.200 -> 1294.500 {}
4 724 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=385, 4.22s {"VmHWM": 51364, "VmRSS": 44708, "VmData": 50200}
4 729 capture live=0 median CPU us 143.450 -> 24.825 {}
4 729 apply live=0 median CPU us 104.735 -> 0.040 {}
4 729 capture live=94 median CPU us 158.055 -> 34.645 {}
4 729 apply live=94 median CPU us 118.270 -> 6.735 {}
4 729 capture live=922 median CPU us 193.195 -> 90.570 {}
4 729 apply live=922 median CPU us 216.820 -> 101.910 {}
4 729 capture live=9215 median CPU us 1977.450 -> 1444.850 {}
4 729 apply live=9215 median CPU us 2064.100 -> 1881.750 {}
5 906 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=396, 5.92s {"VmHWM": 51576, "VmRSS": 51576, "VmData": 50160}
5 914 capture live=0 median CPU us 140.460 -> 26.685 {}
5 914 apply live=0 median CPU us 179.550 -> 0.040 {}
5 914 capture live=94 median CPU us 207.640 -> 35.180 {}
5 914 apply live=94 median CPU us 129.165 -> 7.400 {}
5 914 capture live=922 median CPU us 190.760 -> 86.540 {}
5 914 apply live=922 median CPU us 308.390 -> 194.835 {}
5 914 capture live=9215 median CPU us 2861.150 -> 2027.450 {}
5 914 apply live=9215 median CPU us 2321.150 -> 3827.550 {}
6 1083 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=407, 3.32s {"VmHWM": 51376, "VmRSS": 21620, "VmData": 20076}
6 1088 capture live=0 median CPU us 147.610 -> 28.765 {}
6 1088 apply live=0 median CPU us 127.435 -> 0.055 {}
6 1088 capture live=94 median CPU us 140.150 -> 31.625 {}
6 1088 apply live=94 median CPU us 139.000 -> 7.505 {}
6 1088 capture live=922 median CPU us 208.050 -> 93.270 {}
6 1088 apply live=922 median CPU us 222.375 -> 106.280 {}
6 1088 capture live=9215 median CPU us 1241.450 -> 1265.700 {}
6 1088 apply live=9215 median CPU us 1531.250 -> 1624.900 {}
7 1264 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=418, 4.14s {"VmHWM": 51220, "VmRSS": 22524, "VmData": 20976}
7 1269 capture live=0 median CPU us 136.315 -> 25.520 {}
7 1269 apply live=0 median CPU us 116.355 -> 0.050 {}
7 1269 capture live=94 median CPU us 146.400 -> 32.385 {}
7 1269 apply live=94 median CPU us 129.095 -> 7.135 {}
7 1269 capture live=922 median CPU us 187.020 -> 85.875 {}
7 1269 apply live=922 median CPU us 214.830 -> 101.550 {}
7 1269 capture live=9215 median CPU us 2079.900 -> 2205.850 {}
7 1269 apply live=9215 median CPU us 1461.200 -> 1408.800 {}
8 1447 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=429, 6.81s {"VmHWM": 51368, "VmRSS": 47388, "VmData": 50148}
8 1454 capture live=0 median CPU us 437.110 -> 96.685 {}
8 1454 apply live=0 median CPU us 192.265 -> 0.045 {}
8 1454 capture live=94 median CPU us 254.390 -> 43.575 {}
8 1454 apply live=94 median CPU us 122.965 -> 5.120 {}
8 1454 capture live=922 median CPU us 236.190 -> 119.810 {}
8 1454 apply live=922 median CPU us 225.635 -> 106.365 {}
8 1454 capture live=9215 median CPU us 1685.550 -> 1486.550 {}
8 1454 apply live=9215 median CPU us 1674.450 -> 1760.000 {}
9 1625 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=440, 4.76s {"VmHWM": 51564, "VmRSS": 51524, "VmData": 50160}
9 1631 capture live=0 median CPU us 142.795 -> 25.665 {}
9 1631 apply live=0 median CPU us 119.720 -> 0.055 {}
9 1631 capture live=94 median CPU us 166.000 -> 56.680 {}
9 1631 apply live=94 median CPU us 110.500 -> 5.260 {}
9 1631 capture live=922 median CPU us 232.925 -> 93.655 {}
9 1631 apply live=922 median CPU us 271.270 -> 133.085 {}
9 1631 capture live=9215 median CPU us 2206.700 -> 2160.050 {}
9 1631 apply live=9215 median CPU us 1053.600 -> 1180.700 {}
10 1806 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=451, 6.40s {"VmHWM": 51228, "VmRSS": 37060, "VmData": 38860}
10 1814 capture live=0 median CPU us 144.635 -> 25.680 {}
10 1814 apply live=0 median CPU us 121.740 -> 0.045 {}
10 1814 capture live=94 median CPU us 143.805 -> 31.145 {}
10 1814 apply live=94 median CPU us 147.040 -> 7.535 {}
10 1814 capture live=922 median CPU us 196.320 -> 91.540 {}
10 1814 apply live=922 median CPU us 278.435 -> 129.390 {}
10 1814 capture live=9215 median CPU us 3817.300 -> 2786.200 {}
10 1814 apply live=9215 median CPU us 2761.200 -> 2618.850 {}
11 1985 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=462, 4.94s {"VmHWM": 52328, "VmRSS": 48548, "VmData": 51120}
11 1993 capture live=0 median CPU us 187.285 -> 34.660 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
11 1993 apply live=0 median CPU us 133.815 -> 0.040 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
11 1993 capture live=94 median CPU us 145.005 -> 32.295 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
11 1993 apply live=94 median CPU us 122.900 -> 7.045 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
11 1993 capture live=922 median CPU us 190.200 -> 89.255 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
11 1993 apply live=922 median CPU us 271.050 -> 116.775 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
11 1993 capture live=9215 median CPU us 3207.800 -> 2372.100 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
11 1993 apply live=9215 median CPU us 1624.900 -> 2010.300 {"VmHWM": 52328, "VmRSS": 11616, "VmData": 10040}
12 2165 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=473, 4.72s {"VmHWM": 52460, "VmRSS": 35200, "VmData": 51156}
12 2171 capture live=0 median CPU us 157.650 -> 27.020 {}
12 2171 apply live=0 median CPU us 126.930 -> 0.050 {}
12 2171 capture live=94 median CPU us 143.350 -> 32.605 {}
12 2171 apply live=94 median CPU us 132.040 -> 7.415 {}
12 2171 capture live=922 median CPU us 240.050 -> 97.710 {}
12 2171 apply live=922 median CPU us 267.890 -> 117.725 {}
12 2171 capture live=9215 median CPU us 2462.550 -> 2066.100 {}
12 2171 apply live=9215 median CPU us 1985.000 -> 2157.450 {}
13 2354 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=484, 14.32s {"VmHWM": 51432, "VmRSS": 47452, "VmData": 50152}
13 2369 capture live=0 median CPU us 166.655 -> 30.330 {}
13 2369 apply live=0 median CPU us 131.870 -> 0.055 {}
13 2369 capture live=94 median CPU us 185.735 -> 34.785 {}
13 2369 apply live=94 median CPU us 138.755 -> 7.070 {}
13 2369 capture live=922 median CPU us 275.810 -> 109.840 {}
13 2369 apply live=922 median CPU us 273.605 -> 113.250 {}
13 2369 capture live=9215 median CPU us 3108.200 -> 2486.300 {}
13 2369 apply live=9215 median CPU us 2874.400 -> 2697.600 {}
14 2534 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=495, 14.07s {"VmHWM": 51584, "VmRSS": 51584, "VmData": 50168}
14 2550 capture live=0 median CPU us 188.985 -> 29.595 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
14 2550 apply live=0 median CPU us 129.805 -> 0.045 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
14 2550 capture live=94 median CPU us 199.715 -> 50.290 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
14 2550 apply live=94 median CPU us 138.760 -> 7.215 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
14 2550 capture live=922 median CPU us 249.030 -> 108.680 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
14 2550 apply live=922 median CPU us 254.900 -> 114.050 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
14 2550 capture live=9215 median CPU us 2579.200 -> 2384.350 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
14 2550 apply live=9215 median CPU us 2305.850 -> 2766.450 {"VmHWM": 51404, "VmRSS": 8836, "VmData": 7252}
```

</details>

<details>
<summary>rows-long.txt</summary>

```text
0 3 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=202701, 3.39s {"VmHWM": 51564, "VmRSS": 35740, "VmData": 38880}
0 21 capture live=0 median CPU us 135.715 -> 25.730 {}
0 21 apply live=0 median CPU us 118.200 -> 0.055 {}
0 21 capture live=94 median CPU us 144.175 -> 34.345 {}
0 21 apply live=94 median CPU us 192.420 -> 9.400 {}
0 21 capture live=922 median CPU us 270.890 -> 135.505 {}
0 21 apply live=922 median CPU us 298.020 -> 100.485 {}
0 21 capture live=9215 median CPU us 3219.350 -> 2765.250 {}
0 21 apply live=9215 median CPU us 2788.200 -> 2337.400 {}
0 21 capture25 live=94 median CPU us 195.675 -> 62.740 {}
0 21 apply25 live=94 median CPU us 487.450 -> 29.755 {}
0 21 capture25 live=922 median CPU us 244.110 -> 110.565 {}
0 21 apply25 live=922 median CPU us 475.025 -> 218.865 {}
0 21 capture25 live=9215 median CPU us 3857.950 -> 2587.550 {}
0 21 apply25 live=9215 median CPU us 4436.850 -> 3295.750 {}
1 186 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=202730, 6.14s {"VmHWM": 51700, "VmRSS": 22788, "VmData": 21240}
1 201 capture live=0 median CPU us 148.570 -> 27.725 {}
1 201 apply live=0 median CPU us 116.615 -> 0.055 {}
1 201 capture live=94 median CPU us 186.200 -> 51.155 {}
1 201 apply live=94 median CPU us 142.445 -> 6.790 {}
1 201 capture live=922 median CPU us 519.665 -> 165.810 {}
1 201 apply live=922 median CPU us 238.435 -> 89.325 {}
1 201 capture live=9215 median CPU us 2785.200 -> 2189.050 {}
1 201 apply live=9215 median CPU us 1873.700 -> 1547.950 {}
1 201 capture25 live=94 median CPU us 147.555 -> 33.220 {}
1 201 apply25 live=94 median CPU us 141.905 -> 9.520 {}
1 201 capture25 live=922 median CPU us 192.495 -> 89.670 {}
1 201 apply25 live=922 median CPU us 359.765 -> 107.940 {}
1 201 capture25 live=9215 median CPU us 2441.300 -> 2497.200 {}
1 201 apply25 live=9215 median CPU us 3483.100 -> 2869.100 {}
2 365 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=202759, 5.13s {"VmHWM": 50916, "VmRSS": 40432, "VmData": 50164}
2 385 capture live=0 median CPU us 179.800 -> 26.380 {}
2 385 apply live=0 median CPU us 122.065 -> 0.040 {}
2 385 capture live=94 median CPU us 217.180 -> 41.175 {}
2 385 apply live=94 median CPU us 150.885 -> 6.225 {}
2 385 capture live=922 median CPU us 299.975 -> 163.225 {}
2 385 apply live=922 median CPU us 254.850 -> 95.595 {}
2 385 capture live=9215 median CPU us 2394.900 -> 2867.000 {}
2 385 apply live=9215 median CPU us 1834.500 -> 1344.100 {}
2 385 capture25 live=94 median CPU us 155.885 -> 35.575 {}
2 385 apply25 live=94 median CPU us 156.255 -> 10.130 {}
2 385 capture25 live=922 median CPU us 278.010 -> 104.200 {}
2 385 apply25 live=922 median CPU us 449.085 -> 136.930 {}
2 385 capture25 live=9215 median CPU us 2902.700 -> 4995.850 {}
2 385 apply25 live=9215 median CPU us 10648.600 -> 7687.250 {}
3 544 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=202788, 3.88s {"VmHWM": 52416, "VmRSS": 44520, "VmData": 51120}
3 555 capture live=0 median CPU us 137.805 -> 26.340 {}
3 555 apply live=0 median CPU us 120.355 -> 0.055 {}
3 555 capture live=94 median CPU us 140.310 -> 31.775 {}
3 555 apply live=94 median CPU us 135.650 -> 6.805 {}
3 555 capture live=922 median CPU us 188.740 -> 88.970 {}
3 555 apply live=922 median CPU us 237.215 -> 74.865 {}
3 555 capture live=9215 median CPU us 1556.300 -> 1386.150 {}
3 555 apply live=9215 median CPU us 1989.550 -> 1108.950 {}
3 555 capture25 live=94 median CPU us 140.415 -> 32.820 {}
3 555 apply25 live=94 median CPU us 151.330 -> 10.075 {}
3 555 capture25 live=922 median CPU us 262.385 -> 90.810 {}
3 555 apply25 live=922 median CPU us 379.210 -> 106.060 {}
3 555 capture25 live=9215 median CPU us 1636.400 -> 1427.900 {}
3 555 apply25 live=9215 median CPU us 4202.500 -> 2805.050 {}
4 728 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=202817, 8.21s {"VmHWM": 51364, "VmRSS": 40528, "VmData": 50260}
4 746 capture live=0 median CPU us 275.285 -> 31.755 {}
4 746 apply live=0 median CPU us 133.245 -> 0.060 {}
4 746 capture live=94 median CPU us 162.730 -> 37.090 {}
4 746 apply live=94 median CPU us 132.355 -> 6.925 {}
4 746 capture live=922 median CPU us 252.805 -> 126.205 {}
4 746 apply live=922 median CPU us 252.825 -> 81.595 {}
4 746 capture live=9215 median CPU us 2312.700 -> 2170.650 {}
4 746 apply live=9215 median CPU us 2279.450 -> 2113.550 {}
4 746 capture25 live=94 median CPU us 189.020 -> 41.410 {}
4 746 apply25 live=94 median CPU us 157.375 -> 9.560 {}
4 746 capture25 live=922 median CPU us 224.295 -> 96.420 {}
4 746 apply25 live=922 median CPU us 399.760 -> 103.145 {}
4 746 capture25 live=9215 median CPU us 1716.150 -> 1543.250 {}
4 746 apply25 live=9215 median CPU us 3532.050 -> 2756.650 {}
5 905 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=202846, 4.90s {"VmHWM": 51568, "VmRSS": 51568, "VmData": 50148}
5 926 capture live=0 median CPU us 161.455 -> 26.985 {}
5 926 apply live=0 median CPU us 122.200 -> 0.050 {}
5 926 capture live=94 median CPU us 160.865 -> 34.115 {}
5 926 apply live=94 median CPU us 134.100 -> 6.415 {}
5 926 capture live=922 median CPU us 228.105 -> 105.340 {}
5 926 apply live=922 median CPU us 320.015 -> 92.135 {}
5 926 capture live=9215 median CPU us 2392.350 -> 2548.650 {}
5 926 apply live=9215 median CPU us 1822.000 -> 1582.900 {}
5 926 capture25 live=94 median CPU us 208.500 -> 34.720 {}
5 926 apply25 live=94 median CPU us 171.840 -> 10.455 {}
5 926 capture25 live=922 median CPU us 261.320 -> 93.190 {}
5 926 apply25 live=922 median CPU us 430.970 -> 120.085 {}
5 926 capture25 live=9215 median CPU us 2482.200 -> 2098.950 {}
5 926 apply25 live=9215 median CPU us 4446.350 -> 3724.150 {}
6 1087 PASS 500 steps, 7 pools, snapshots and interpolated bytes, seed=202875, 6.80s {"VmHWM": 51400, "VmRSS": 40400, "VmData": 50132}
6 1101 capture live=0 median CPU us 188.570 -> 25.890 {}
6 1101 apply live=0 median CPU us 93.925 -> 0.040 {}
6 1101 capture live=94 median CPU us 179.085 -> 37.465 {}
6 1101 apply live=94 median CPU us 111.975 -> 4.755 {}
6 1101 capture live=922 median CPU us 787.840 -> 369.715 {}
6 1101 apply live=922 median CPU us 216.260 -> 71.750 {}
6 1101 capture live=9215 median CPU us 1219.350 -> 1265.650 {}
6 1101 apply live=9215 median CPU us 1511.200 -> 1158.950 {}
6 1101 capture25 live=94 median CPU us 144.895 -> 25.545 {}
6 1101 apply25 live=94 median CPU us 126.995 -> 7.370 {}
6 1101 capture25 live=922 median CPU us 201.050 -> 88.330 {}
6 1101 apply25 live=922 median CPU us 407.815 -> 130.380 {}
6 1101 capture25 live=9215 median CPU us 1221.350 -> 1322.750 {}
6 1101 apply25 live=9215 median CPU us 2847.350 -> 2201.050 {}
```

</details>

<details>
<summary>bulk.txt</summary>

```text
0 contiguous 0 30.353 32.173 7
0 contiguous 94 37.313 36.087 7
0 contiguous 922 114.700 131.167 7
0 contiguous 3075 269.167 276.033 7
0 contiguous 4608 597.033 520.033 7
0 contiguous 9215 2318.567 2074.333 7
0 contiguous 8293 2414.267 2397.433 7
0 contiguous 4607 454.800 395.600 7
0 contiguous 3069 329.500 388.267 7
0 stride32 0 56.747 51.587 13
0 stride32 94 57.740 54.840 13
0 stride32 922 114.507 136.240 13
0 stride32 3075 319.367 299.967 13
0 stride32 4608 378.300 419.733 13
0 stride32 9215 932.667 1055.333 13
0 stride32 8293 2233.033 2223.600 13
0 stride32 4607 474.367 662.333 13
0 stride32 3069 242.767 261.000 13
0 stride8 0 38.420 37.193 21
0 stride8 94 39.767 44.427 21
0 stride8 922 85.673 88.140 21
0 stride8 3075 266.433 283.133 21
0 stride8 4608 552.933 450.733 21
0 stride8 9215 2071.133 2194.967 21
0 stride8 8293 2710.567 3171.467 21
0 stride8 4607 651.467 793.367 21
0 stride8 3069 272.233 347.433 21
0 stride128 0 26.460 26.300 27
0 stride128 94 33.953 35.013 27
0 stride128 922 105.080 128.640 27
0 stride128 3075 254.567 283.800 27
0 stride128 4608 553.833 558.567 27
0 stride128 9215 2020.867 1975.767 27
0 stride128 8293 2434.600 2176.733 27
0 stride128 4607 616.400 932.367 27
0 stride128 3069 601.067 621.200 27
0 reference 0 28.927 26.300 34
0 reference 94 42.960 47.187 34
0 reference 922 153.867 165.060 34
0 reference 3075 384.200 417.367 34
0 reference 4608 1008.300 692.500 34
0 reference 9215 1934.767 2058.467 34
0 reference 8293 1769.967 1991.433 34
0 reference 4607 419.667 477.600 34
0 reference 3069 319.200 369.233 34
1 contiguous 0 40.200 39.760 72
1 contiguous 94 39.267 42.160 72
1 contiguous 922 110.227 127.020 72
1 contiguous 3075 276.767 275.033 72
1 contiguous 4608 534.067 605.833 72
1 contiguous 9215 1223.933 1176.300 72
1 contiguous 8293 1501.367 1450.933 72
1 contiguous 4607 340.833 342.033 72
1 contiguous 3069 216.733 215.700 72
1 stride8 0 26.660 24.680 78
1 stride8 94 33.720 33.033 78
1 stride8 922 87.007 99.400 78
1 stride8 3075 278.933 267.033 78
1 stride8 4608 387.067 449.300 78
1 stride8 9215 1328.600 1886.200 78
1 stride8 8293 2410.900 2986.767 78
1 stride8 4607 700.067 910.733 78
1 stride8 3069 251.133 262.500 78
1 stride128 0 91.227 52.133 83
1 stride128 94 37.480 44.433 83
1 stride128 922 97.820 134.013 83
1 stride128 3075 312.667 325.000 83
1 stride128 4608 378.933 478.700 83
1 stride128 9215 1476.267 1456.533 83
1 stride128 8293 1947.233 1615.767 83
1 stride128 4607 397.467 383.567 83
1 stride128 3069 220.333 231.633 83
1 stride32 0 29.687 29.133 88
1 stride32 94 31.853 32.053 88
1 stride32 922 98.573 101.600 88
1 stride32 3075 261.667 266.367 88
1 stride32 4608 420.500 418.633 88
1 stride32 9215 1600.733 1633.133 88
1 stride32 8293 2073.800 2029.967 88
1 stride32 4607 472.800 461.167 88
1 stride32 3069 244.667 227.867 88
1 reference 0 23.540 23.273 94
1 reference 94 36.027 33.053 94
1 reference 922 89.380 92.520 94
1 reference 3075 258.433 254.333 94
1 reference 4608 429.900 400.633 94
1 reference 9215 1665.733 1992.500 94
1 reference 8293 1957.433 1757.767 94
1 reference 4607 489.667 549.800 94
1 reference 3069 296.833 277.700 94
2 stride8 0 21.827 20.013 141
2 stride8 94 30.307 28.720 141
2 stride8 922 87.340 94.633 141
2 stride8 3075 255.500 284.667 141
2 stride8 4608 962.100 719.333 141
2 stride8 9215 1775.800 2474.167 141
2 stride8 8293 3054.367 2265.133 141
2 stride8 4607 325.167 372.433 141
2 stride8 3069 219.433 234.633 141
2 reference 0 26.013 25.667 147
2 reference 94 26.393 25.213 147
2 reference 922 85.680 88.140 147
2 reference 3075 264.533 271.367 147
2 reference 4608 619.200 621.200 147
2 reference 9215 1440.667 1520.767 147
2 reference 8293 1923.567 1955.300 147
2 reference 4607 403.300 430.700 147
2 reference 3069 233.367 251.300 147
2 stride32 0 26.173 25.707 154
2 stride32 94 32.507 32.640 154
2 stride32 922 124.253 156.747 154
2 stride32 3075 267.867 315.733 154
2 stride32 4608 419.567 465.933 154
2 stride32 9215 1919.933 1738.567 154
2 stride32 8293 2019.700 1913.833 154
2 stride32 4607 474.100 431.533 154
2 stride32 3069 272.800 256.167 154
2 contiguous 0 36.460 30.060 159
2 contiguous 94 33.047 32.573 159
2 contiguous 922 85.527 93.373 159
2 contiguous 3075 244.133 258.233 159
2 contiguous 4608 427.433 478.933 159
2 contiguous 9215 1836.833 1608.933 159
2 contiguous 8293 1678.067 1669.133 159
2 contiguous 4607 482.467 421.200 159
2 contiguous 3069 235.467 241.567 159
2 stride128 0 21.207 21.833 163
2 stride128 94 32.580 33.813 163
2 stride128 922 92.120 93.320 163
2 stride128 3075 261.700 284.500 163
2 stride128 4608 364.400 387.733 163
2 stride128 9215 1634.067 1530.233 163
2 stride128 8293 1883.300 1677.200 163
2 stride128 4607 394.400 390.733 163
2 stride128 3069 239.700 247.567 163
3 reference 0 28.133 29.180 212
3 reference 94 36.013 35.020 212
3 reference 922 101.493 100.953 212
3 reference 3075 379.967 319.967 212
3 reference 4608 532.933 762.433 212
3 reference 9215 2127.767 1707.467 212
3 reference 8293 1885.300 1895.600 212
3 reference 4607 334.300 336.300 212
3 reference 3069 282.300 270.933 212
3 stride32 0 26.887 26.740 218
3 stride32 94 33.720 33.367 218
3 stride32 922 85.693 92.633 218
3 stride32 3075 244.333 245.500 218
3 stride32 4608 416.933 465.100 218
3 stride32 9215 1653.800 1484.200 218
3 stride32 8293 1986.233 1847.200 218
3 stride32 4607 495.700 597.367 218
3 stride32 3069 329.300 286.633 218
3 stride8 0 29.120 29.560 226
3 stride8 94 35.353 33.533 226
3 stride8 922 90.873 92.813 226
3 stride8 3075 364.233 368.367 226
3 stride8 4608 581.600 979.133 226
3 stride8 9215 1900.067 2197.400 226
3 stride8 8293 2157.200 2087.600 226
3 stride8 4607 528.967 537.700 226
3 stride8 3069 225.033 255.667 226
3 stride128 0 27.700 27.367 233
3 stride128 94 34.213 34.667 233
3 stride128 922 99.347 106.507 233
3 stride128 3075 383.133 298.067 233
3 stride128 4608 881.967 845.400 233
3 stride128 9215 2022.467 2318.867 233
3 stride128 8293 2026.333 1963.667 233
3 stride128 4607 483.000 481.967 233
3 stride128 3069 302.967 293.733 233
3 contiguous 0 25.780 26.060 243
3 contiguous 94 67.767 65.527 243
3 contiguous 922 96.900 95.973 243
3 contiguous 3075 267.233 279.567 243
3 contiguous 4608 1197.233 1497.067 243
3 contiguous 9215 2408.167 1915.200 243
3 contiguous 8293 2009.033 2730.800 243
3 contiguous 4607 496.400 370.333 243
3 contiguous 3069 237.500 234.600 243
4 stride8 0 31.027 28.693 290
4 stride8 94 43.700 38.987 290
4 stride8 922 91.880 95.700 290
4 stride8 3075 321.533 382.667 290
4 stride8 4608 1103.867 1206.600 290
4 stride8 9215 1950.100 2200.533 290
4 stride8 8293 2202.967 2177.600 290
4 stride8 4607 436.067 661.567 290
4 stride8 3069 273.133 284.333 290
4 reference 0 21.527 21.420 305
4 reference 94 27.647 26.207 305
4 reference 922 83.380 79.720 305
4 reference 3075 263.733 275.333 305
4 reference 4608 753.667 625.000 305
4 reference 9215 1745.767 1716.867 305
4 reference 8293 2140.300 2475.467 305
4 reference 4607 596.900 620.367 305
4 reference 3069 558.600 370.133 305
4 stride32 0 41.407 37.667 323
4 stride32 94 35.907 37.507 323
4 stride32 922 132.693 126.907 323
4 stride32 3075 498.767 610.800 323
4 stride32 4608 1120.000 1230.267 323
4 stride32 9215 2730.933 2736.633 323
4 stride32 8293 2863.833 2464.633 323
4 stride32 4607 417.567 459.967 323
4 stride32 3069 394.967 360.867 323
4 contiguous 0 29.693 26.953 336
4 contiguous 94 38.620 39.013 336
4 contiguous 922 168.053 185.727 336
4 contiguous 3075 371.900 433.100 336
4 contiguous 4608 1008.067 1034.967 336
4 contiguous 9215 2880.867 2153.633 336
4 contiguous 8293 2865.933 2066.500 336
4 contiguous 4607 411.167 375.300 336
4 contiguous 3069 276.267 267.033 336
4 stride128 0 29.953 29.693 348
4 stride128 94 36.273 36.367 348
4 stride128 922 88.567 101.700 348
4 stride128 3075 354.800 442.400 348
4 stride128 4608 472.533 551.400 348
4 stride128 9215 2590.700 2819.167 348
4 stride128 8293 1863.367 1629.367 348
4 stride128 4607 2324.033 645.367 348
4 stride128 3069 305.633 297.567 348
5 stride128 0 28.927 30.867 358
5 stride128 94 42.453 40.140 358
5 stride128 922 105.313 108.353 358
5 stride128 3075 317.633 395.867 358
5 stride128 4608 612.700 724.667 358
5 stride128 9215 992.500 1166.433 358
5 stride128 8293 2400.700 2617.167 358
5 stride128 4607 408.833 430.733 358
5 stride128 3069 253.533 269.300 358
5 reference 0 53.640 34.973 367
5 reference 94 25.513 24.953 367
5 reference 922 110.513 108.127 367
5 reference 3075 308.533 299.433 367
5 reference 4608 582.533 515.300 367
5 reference 9215 2496.133 2062.833 367
5 reference 8293 2170.567 2045.667 367
5 reference 4607 381.633 526.200 367
5 reference 3069 393.900 574.533 367
5 stride8 0 26.980 28.500 376
5 stride8 94 36.093 36.413 376
5 stride8 922 123.433 103.093 376
5 stride8 3075 262.200 301.633 376
5 stride8 4608 825.533 765.200 376
5 stride8 9215 2124.233 2274.467 376
5 stride8 8293 2244.233 2369.633 376
5 stride8 4607 375.900 428.400 376
5 stride8 3069 283.300 285.200 376
5 contiguous 0 28.713 27.453 383
5 contiguous 94 54.567 42.520 383
5 contiguous 922 205.220 378.787 383
5 contiguous 3075 332.133 349.367 383
5 contiguous 4608 456.167 477.800 383
5 contiguous 9215 1904.367 1929.533 383
5 contiguous 8293 3239.633 2118.500 383
5 contiguous 4607 382.633 444.367 383
5 contiguous 3069 264.833 253.600 383
5 stride32 0 34.440 92.200 392
5 stride32 94 34.540 31.927 392
5 stride32 922 91.513 98.833 392
5 stride32 3075 317.067 339.667 392
5 stride32 4608 739.000 781.733 392
5 stride32 9215 2170.400 2248.500 392
5 stride32 8293 2529.733 2204.000 392
5 stride32 4607 418.600 415.500 392
5 stride32 3069 287.700 288.900 392
6 stride8 0 27.207 26.733 412
6 stride8 94 36.060 36.000 412
6 stride8 922 125.660 126.867 412
6 stride8 3075 295.267 248.533 412
6 stride8 4608 674.100 783.433 412
6 stride8 9215 1782.867 1945.833 412
6 stride8 8293 2439.633 2386.400 412
6 stride8 4607 911.533 1156.800 412
6 stride8 3069 335.333 363.267 412
6 contiguous 0 25.807 24.720 422
6 contiguous 94 32.840 33.193 422
6 contiguous 922 87.740 94.533 422
6 contiguous 3075 334.533 285.300 422
6 contiguous 4608 642.233 601.800 422
6 contiguous 9215 1737.300 1600.800 422
6 contiguous 8293 2692.733 2321.867 422
6 contiguous 4607 718.000 768.833 422
6 contiguous 3069 282.333 281.300 422
6 reference 0 22.927 28.893 429
6 reference 94 33.747 38.673 429
6 reference 922 94.287 97.587 429
6 reference 3075 356.233 291.500 429
6 reference 4608 588.500 610.033 429
6 reference 9215 2114.533 2158.033 429
6 reference 8293 1689.333 1735.600 429
6 reference 4607 372.167 442.267 429
6 reference 3069 309.700 315.000 429
6 stride128 0 19.920 21.787 437
6 stride128 94 26.113 25.373 437
6 stride128 922 96.027 90.633 437
6 stride128 3075 254.700 293.200 437
6 stride128 4608 416.333 441.033 437
6 stride128 9215 1727.733 1748.200 437
6 stride128 8293 2035.067 1662.800 437
6 stride128 4607 368.100 394.967 437
6 stride128 3069 268.967 286.733 437
6 stride32 0 27.493 28.160 453
6 stride32 94 39.927 44.407 453
6 stride32 922 114.200 114.060 453
6 stride32 3075 302.633 268.100 453
6 stride32 4608 905.333 1187.667 453
6 stride32 9215 1976.267 2081.733 453
6 stride32 8293 2497.233 2280.267 453
6 stride32 4607 880.933 919.300 453
6 stride32 3069 363.933 347.100 453
7 reference 0 27.667 28.147 481
7 reference 94 49.060 43.387 481
7 reference 922 197.473 195.833 481
7 reference 3075 337.567 272.400 481
7 reference 4608 401.600 432.800 481
7 reference 9215 1704.667 1770.133 481
7 reference 8293 2403.600 2174.667 481
7 reference 4607 1288.367 1093.300 481
7 reference 3069 348.067 303.600 481
7 stride32 0 27.580 29.127 491
7 stride32 94 47.187 46.933 491
7 stride32 922 104.860 109.560 491
7 stride32 3075 354.033 383.800 491
7 stride32 4608 730.233 715.167 491
7 stride32 9215 1851.733 2082.967 491
7 stride32 8293 2821.800 2481.833 491
7 stride32 4607 458.000 444.000 491
7 stride32 3069 416.300 359.533 491
7 stride8 0 27.793 27.920 508
7 stride8 94 34.360 34.113 508
7 stride8 922 94.300 101.493 508
7 stride8 3075 294.200 348.533 508
7 stride8 4608 1352.067 1073.700 508
7 stride8 9215 2221.833 2519.800 508
7 stride8 8293 2330.167 2526.633 508
7 stride8 4607 1612.033 1746.933 508
7 stride8 3069 491.567 359.633 508
7 stride128 0 28.840 29.307 517
7 stride128 94 37.953 37.580 517
7 stride128 922 92.007 101.240 517
7 stride128 3075 284.900 319.633 517
7 stride128 4608 1578.033 1184.200 517
7 stride128 9215 2197.900 1955.900 517
7 stride128 8293 1401.733 1603.500 517
7 stride128 4607 481.367 536.300 517
7 stride128 3069 413.733 355.100 517
7 contiguous 0 28.087 27.647 525
7 contiguous 94 35.073 36.560 525
7 contiguous 922 97.960 100.720 525
7 contiguous 3075 344.800 374.533 525
7 contiguous 4608 1437.433 1486.900 525
7 contiguous 9215 2803.933 1948.067 525
7 contiguous 8293 2002.267 1672.500 525
7 contiguous 4607 409.267 391.367 525
7 contiguous 3069 247.933 231.900 525
8 contiguous 0 28.287 28.153 542
8 contiguous 94 31.813 32.407 542
8 contiguous 922 98.527 100.600 542
8 contiguous 3075 286.467 281.833 542
8 contiguous 4608 450.100 516.167 542
8 contiguous 9215 1727.000 1601.967 542
8 contiguous 8293 1097.267 1316.967 542
8 contiguous 4607 348.500 344.000 542
8 contiguous 3069 573.900 580.233 542
8 stride128 0 26.527 25.953 549
8 stride128 94 31.467 31.600 549
8 stride128 922 88.413 97.027 549
8 stride128 3075 250.900 263.333 549
8 stride128 4608 370.167 394.533 549
8 stride128 9215 1576.000 1505.500 549
8 stride128 8293 1150.967 1585.500 549
8 stride128 4607 405.867 386.800 549
8 stride128 3069 254.033 252.733 549
8 reference 0 26.207 26.013 555
8 reference 94 34.473 43.767 555
8 reference 922 100.287 106.933 555
8 reference 3075 318.133 356.600 555
8 reference 4608 427.367 452.100 555
8 reference 9215 1318.033 1246.200 555
8 reference 8293 1752.867 1471.467 555
8 reference 4607 405.767 386.400 555
8 reference 3069 236.567 232.500 555
8 stride8 0 26.353 26.340 561
8 stride8 94 32.140 32.067 561
8 stride8 922 93.140 98.400 561
8 stride8 3075 226.833 251.033 561
8 stride8 4608 369.367 429.033 561
8 stride8 9215 1296.267 1222.933 561
8 stride8 8293 1928.300 2180.000 561
8 stride8 4607 325.100 367.800 561
8 stride8 3069 225.133 235.667 561
8 stride32 0 67.453 49.220 568
8 stride32 94 93.800 183.293 568
8 stride32 922 63.553 65.340 568
8 stride32 3075 239.600 247.233 568
8 stride32 4608 409.333 440.100 568
8 stride32 9215 1137.600 1200.667 568
8 stride32 8293 1823.633 2204.167 568
8 stride32 4607 372.633 384.167 568
8 stride32 3069 207.767 219.067 568
9 reference 0 21.680 18.973 608
9 reference 94 22.333 21.787 608
9 reference 922 72.033 69.067 608
9 reference 3075 210.833 225.900 608
9 reference 4608 343.100 392.333 608
9 reference 9215 1044.333 1078.067 608
9 reference 8293 990.867 864.333 608
9 reference 4607 327.400 313.333 608
9 reference 3069 223.400 228.667 608
9 stride128 0 20.460 19.913 612
9 stride128 94 22.753 23.527 612
9 stride128 922 66.160 70.027 612
9 stride128 3075 214.933 218.433 612
9 stride128 4608 338.467 376.067 612
9 stride128 9215 1203.367 1184.200 612
9 stride128 8293 853.567 986.000 612
9 stride128 4607 346.433 378.033 612
9 stride128 3069 271.400 319.067 612
9 stride8 0 20.740 19.347 619
9 stride8 94 23.773 24.273 619
9 stride8 922 71.720 71.147 619
9 stride8 3075 262.300 271.933 619
9 stride8 4608 450.900 492.967 619
9 stride8 9215 1714.000 2095.100 619
9 stride8 8293 1478.967 1319.133 619
9 stride8 4607 403.933 391.300 619
9 stride8 3069 412.700 319.967 619
9 stride32 0 27.000 22.260 624
9 stride32 94 34.733 33.100 624
9 stride32 922 102.293 114.160 624
9 stride32 3075 390.033 273.333 624
9 stride32 4608 769.867 587.267 624
9 stride32 9215 1623.400 1710.767 624
9 stride32 8293 1653.533 1585.167 624
9 stride32 4607 348.067 347.400 624
9 stride32 3069 215.333 235.300 624
9 contiguous 0 21.507 21.953 628
9 contiguous 94 26.247 27.873 628
9 contiguous 922 70.227 71.253 628
9 contiguous 3075 251.733 251.900 628
9 contiguous 4608 399.367 420.400 628
9 contiguous 9215 1276.133 1467.133 628
9 contiguous 8293 1468.167 1207.700 628
9 contiguous 4607 447.000 403.267 628
9 contiguous 3069 264.600 267.700 628
```

</details>
