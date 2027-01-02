# MuLite 8.9 第九轮 CPU 优化

2027-01-02 东京时间 15:45 开始，最后一组长测复验于 17:50 完成。工作分支 `perf/mulite-8.9-visual-baseline`。本轮对照为[第八轮末尾](https://github.com/LeoSasion/MuLite/commit/2623b62259622f5f082ba9b9c44e2bfbfdfa47e6)，最终发布输入为 [68d09ab8](https://github.com/LeoSasion/MuLite/tree/68d09ab80da43be386d544c254b2d351c9676030/release)。画面和行为另与 [c3f370e2](https://github.com/LeoSasion/MuLite/commit/c3f370e2f381541606556aee2f9527eb73bbdb82) 核对。进度总表见 [MuLite 54 项](OPTIMIZATION-PROGRESS.md)。

**最可靠的变化是高密度特效逐步增加时的扩容成本下降。** 七池从空场到 9,215 槽，12 步采集 CPU 相对第八轮在连续与分散布局下分别下降 40.92% 和 37.31%。4,096 个活跃粒子逆序失效 64 次时，捕获、失效和恢复合计下降 45.78%。常规顺序分配、开场直接满池及整批角色动画没有稳定的提速证据。预热后十种输入的采集中位变化为 +0.04%。本轮没有测试 GPU。

## 追击和纠正

本轮先复查 H02。`Combat.cpp`、`Player_InputTick.cpp` 的发送逻辑和 `Recv_Viewport.cpp` 的 `NetRecv_10` 已包含 `dc089a1f`、`565c7826`、`8ef1a029`、`eb5a7815` 等修复。只有续报标记和路线校验都成立时才能保留进度。相同终点可能来自真实改道。朝向继续更新，位置纠正终止旧路径，死亡和传送沿用原清理流程。此轮没有修改移动、战斗、服务端校验或协议 21。

- 本地 GameServer、`PacketInbox` 和 `Net_ProcessPacket` 复验通过。784 种追击输入按 6 种时序检查 4,704 次停步，逐次对照 9 条旁观轨迹，共 42,336 条。覆盖发送方确认、改道和拒绝非法跳步。
- 另看 265 条受影响路线各 9 种偏移。保留续报标记时轨迹变化为 0。移除标记后 1,384 条偏差超过 0.01 格，零偏移子组中有 146 条，所有时序的最大偏差为 2.423 格，418 条到达时刻变化。早期交接记录的 148 条和 2.28 格来自不同测试条件。
- 48 组纠正或改道、48 组视野刷新或重入、60 组临时绕行通过，覆盖两种弓弩、Run 39/40、九槽装备和非对齐输入。公网、混合版本和双客户端实机还需验证。

## 数据口径

原生 Linux x64 计时均为合成回放。长测降低调度优先级，限制在同一个逻辑 CPU 上并留出间隔。工作线程可用，但单核调度无法代表多核并行的墙钟收益。分开记录主线程 CPU、进程 CPU 和实际经过时间。超过 50 ms 指测试样本中的长步。Node 下的 Wasm32 SIMD、软件光栅和原生回放只用于独立验证。未运行 GPU 测试，没有实机 FPS 或浏览器端到端帧率结论。

下文的变化率先在相同输入内计算 `新耗时 / 旧耗时 − 1`，再取配对中位数。表中两个耗时是各列的中位数，直接相除会得到不同的数。正数表示耗时增加。自对照表示两侧运行同一实现，帮助识别代码布局、缓存和调度带来的波动。不同阶段的百分比不能相加。

## 角色姿态

[e1386af5](https://github.com/LeoSasion/MuLite/commit/e1386af58e8c7e1b4f69ef915a270ced219bac89) 在每批首次冻结模型时记录非 Dummy 骨骼的连续区间。原有模型头校验通过后，主线程按区间回读矩阵和四元数，继续跳过 Dummy 骨骼。区间超过 8 个时走逐骨复制。该上限只控制优化路径，不限制模型和动画。

[318 个模型的分布](optimization-data/round9-bones.csv)中，164 个只有 1 段，129 个有 7 段，22 个有 8 段，另各 1 个有 3、4、6 段。`player.bmd` 共 60 根骨骼，50 根有效，分为 7 段。每次命中执行的两类复制合计从 100 次减至 14 次，字节数不变。合成的 200 骨交错掩码验证了回退路径。

### 主线程回读

[分阶段数据](optimization-data/round9-pose.csv)按两种链接顺序轮换，交换执行先后。每组 13 次回读取中位数，每档 40 对。17 人处于串行路径，18 人开始进入本用例的批处理。表中不含工作线程的准备时间。

| 人数 | 回读 CPU，微秒 | 配对变化 | 更快 | 同版对照变化 |
| ---: | ---: | ---: | ---: | ---: |
| 17 | 24.72 → 24.77 | −0.12% | 20/40 | −0.81% |
| 18 | 3.79 → 3.63 | −4.70% | 38/40 | 0.00% |
| 100 | 21.91 → 19.27 | −11.64% | 35/40 | −0.58% |
| 400 | 122.04 → 118.59 | −4.86% | 26/40 | +2.23% |

### 包含工作线程的批次

[同进程对照](optimization-data/round9-batch.csv)记录每个种子的准备、回读和总 CPU。最初的 `whole` 对比混用了包含测试断言和独立编译的两种翻译单元，`plain` 已改为两侧独立编译。这两批各 64 个种子，始终让旧版额外参加同版对照，对两侧缓存预热不均。两批 400 人的总耗时分别为 +5.48% 和 +7.37%，只保留作方法检查。

`fresh` 改用两侧独立编译、轮换两种链接顺序，同一个种子里交替运行旧对新、旧对旧和新对新，控制列分别为 0、1 和 2。每档每个种子有 16 个跨版本样本和两组各 8 个同版样本。36 个种子按相同输入测量，包含工作线程的进程 CPU 如下。最后一列用两份旧代码单独编译，仍比较控制列 0。

| 人数 | 准备 | 回读 | 合计 | 两份旧代码合计 |
| ---: | ---: | ---: | ---: | ---: |
| 17 | +0.84% | +0.05% | −0.28% | −0.31% |
| 18 | −0.94% | −5.29% | −1.32% | +0.84% |
| 100 | +3.54% | −3.76% | +4.43% | −0.60% |
| 400 | −2.13% | +1.61% | +0.10% | −5.63% |

[另一次独立进程回放](optimization-data/round9-isolated.csv)让 400 人每帧有 1 人在冻结后改变朝向，强制走串行回退，并抽验 1 人的命中结果。每个版本 48 个种子，每次测 31 帧，计入两次串行比对。每帧间隔 25 ms。总 CPU 变化 +0.39%，23/48 对更快，同版对照 +3.52%。

为排除同进程相互影响，再用[独立二进制对照](optimization-data/round9-individual.csv)按 `fresh` 的 440–475 相同种子运行。每批 4 次预热、16 次正式测量，两种链接顺序，各进程轮换先后。每帧另抽一人比对串行结果，计时不含这次核验。100 人的回读进程 CPU 为 −5.86%，总 CPU 为 −1.87%，同版总 CPU 为 −1.89%。400 人的回读为 −0.57%，总 CPU 为 −2.90%，同版总 CPU 为 +1.04%。综合各组，只把部分负载的主线程回读减少作为收益。整批 CPU、工作线程等待及多核收益仍需验证。

### 未采用的姿态实验

`runs` 和 `spans` 为模型留出最坏 100 段的空间，后者另对单骨区间做专门处理。实际目录只需要 8 段，因此采用 `compact` 和逐骨回退。另试过普通轨道直接使用旋转键 `direct`、按圣骑士分开编译 `splitpose` 以及两者合并 `both`。三者以 `compact` 为起点。

[单角色轨道](optimization-data/round9-solo.csv)按待机、跑动、战斗、圣骑士及骑乘测试，每个输入 6 对、32 个种子。旧版与旧版对照的骑乘差异已达 −10.30%。`verify` 又用 32 个种子复测，`direct` 相较 `compact` 的 100 人总耗时 −0.58%，400 人 +2.55%。`fresh` 中 `both` 相较 `compact` 的 100 人 −2.19%，400 人 +2.79%。没有稳定覆盖不同人数和动作的收益，这些改法未进入发布补丁。

## 渲染临时状态

[0234039e](https://github.com/LeoSasion/MuLite/commit/0234039e66a5289dc58e083acd4a925073df9100) 让原来的去重表直接存储从 1 开始的 32 位块号，0 表示空。查找时从保存块取回对象地址做精确比较。重分配后索引仍有效。对象失效时连同紧邻的骨骼块一起失效，保留去重项以免同址新对象被旧数据恢复。超出索引表示范围时顺序查找尾部。其他只需要地址集合的调用仍用 `FramePointerSet`。

[指定失效顺序](optimization-data/round9-retire.csv)的测试在 128、1,024 和 4,096 个活跃粒子中每次失效 64 次，6 次测量取中位数，再按 32 个种子配对。下表为 4,096 个粒子的进程 CPU。合计包括捕获、失效与恢复，排除测试设置和断言。

| 顺序 | 失效，微秒 | 失效变化 | 合计，微秒 | 合计变化 | 合计更快 | 同版合计变化 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 顺序 | 3.481 → 1.218 | −64.92% | 138.47 → 133.15 | −4.29% | 20/32 | −3.90% |
| 逆序 | 96.080 → 1.153 | −98.85% | 244.76 → 130.54 | −45.78% | 31/32 | −5.04% |
| 乱序 | 49.843 → 1.233 | −97.63% | 186.57 → 143.56 | −24.29% | 28/32 | +2.29% |
| 8 个对象重复失效 | 49.701 → 0.829 | −98.42% | 187.84 → 133.36 | −29.41% | 28/32 | −0.71% |

[真实粒子分配入口](optimization-data/round9-spawn.csv)通常按递增槽位取用。16 和 64 次突发各 32 个种子。4,096 个粒子时，复用的生成阶段减少 32.92%，63/64 对更快。捕获增加 5.83%，三阶段合计增加 1.73%，同版合计增加 3.31%。新槽的三阶段合计减少 0.69%。1,024 个粒子时复用和新建的合计分别增加 1.71% 和 3.30%。额外 512 次未命中探测独立计时，未计入生成。保留索引的理由是降低非顺序失效的最坏开销。顺序分配场景的净收益仍不明确。

## 七池快照

[a6a373bf](https://github.com/LeoSasion/MuLite/commit/a6a373bfb8c56d8acade2508965f7c6291a1cc3c) 对存活槽直接核对发布时记录的身份。先查存活，再按原宽度比较类型的 2 或 4 字节，按池定义核对子类型和归属。新建、替换、断步、切场景及无历史样本保留原处理。未省略逐槽身份判断。

[68d09ab8](https://github.com/LeoSasion/MuLite/commit/68d09ab80da43be386d544c254b2d351c9676030) 保持当前层与历史层的容量档位。每次增长只申请新增部分，不搬运已写入的样本。前 16 个样本各用一个索引，随后每 16 个样本共用一个页指针，负载中不插入填充。发布前写满当前样本，重置时释放所有负载块并清空页指针。保留原逐槽复制，不合并不同槽的内容。

### 扩容和重置

[同输入的扩容试验](optimization-data/round9-growth.csv)中，每次进程执行 6 轮，每轮 12 步。活跃槽数为 0、94、723、3,585、9,215、9,215、94、0、9,215、9,215、94、0。第 0 和第 3 轮把第一步改成 9,215。`ring` 在池内轮转起点，`scatter` 用与池大小互质的 73 打散位置。按种子、布局及轮次配对。每次发布核对活跃集合、当前字节、历史字节及连续性。时间合计两层的 `BeginStep` 与 `EndStep`，不含生成输入、校验和主动休眠。

| 布局与开始方式 | 配对数 | 前一项提交后 → 分段存储，毫秒 | 相对前一项 | 相对第八轮 | 相对第八轮更快 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 连续，逐步增密 | 48 | 43.10 → 24.05 | −42.17% | −40.92% | 42/48 |
| 分散，逐步增密 | 48 | 39.43 → 26.58 | −42.59% | −37.31% | 41/48 |
| 连续，开场满池 | 24 | 39.17 → 34.08 | −9.12% | +2.04% | 12/24 |
| 分散，开场满池 | 24 | 41.77 → 33.35 | −15.06% | −14.04% | 16/24 |

逐步增密时，连续与分散每轮的申请字节中位数分别从 20,443,680 和 22,719,812 降至 12,625,120。对应的两层满载保留容量始终为 12,625,120 B。申请次数未减少。两侧在相同步骤的活跃数和容量一致。相比只改身份核对的版本，两种布局在采集时的次缺页中位数分别从 3,859 和 4,033 次降至 5.5 和 1.5 次。每轮采样 RSS 最大值的中位数分别从 25,176 和 26,228 KiB 降至 20,568 和 20,556 KiB。分配器、预热和进程内存复用影响缺页及 RSS，开场满池的 RSS 反而高约 0.2%。

[首次使用前开销](optimization-data/round9-metadata.csv)单列。原生 x64 七池描述符 1,288 → 3,416 B，首次构造的堆申请 28 → 42 次、202,730 → 213,674 B。两者合计增加 13,072 B，不含分配器自身开销。最大负载相等并不意味着总内存相等。

[计入重置的独立试验](optimization-data/round9-reload.csv)用新种子另跑 12 次，每次 6 轮，每轮后释放两层。相较直接核对身份的版本，连续和分散逐步增密的采集加重置 CPU 分别减少 20.51% 和 41.51%。分散开场满池减少 3.89%，连续开场满池却增加 23.32%，只有 5/24 对更快。连续开场满池相对第八轮增加 10.08%。

再用[连续布局复测](optimization-data/round9-ring-check.csv)单独检查这个退化。种子 128303–128318，轮换四个进程的先后，`control` 重复执行 `key` 同一个二进制。开场满池的首次与后续两类分别为 −0.15% 和 −3.75%，合计 32 对为 −0.91%，相对第八轮为 −5.29%。同版对照为 +13.51%。逐步增密的 64 对相对 `key` 为 −18.00%，相对第八轮为 −27.72%。保留开场满池的负面记录，现有计时无法确认这个场景会变快或变慢。

数据里 `base` 为第八轮，`key` 仅改特效身份，`map16` 为最终特效实现。`confirm` 的 `before` 是上一轮之前的实现，`seg`、`tier`、`ship` 为分段及分档寻址实验。`identities` 还比较了不同的身份字节读取方式，`pages-vs-key` 比较了 16 和 32 个样本的索引粒度。表中数字取自 `mapped`，并与 `reload` 和 `ring-check` 分开统计。

### 预热后

[四组预热试验](optimization-data/round9-steady.csv)各自交替链接顺序与执行先后。采集用线程 CPU 时钟，先预热 3 次，每个种子 13 次取中位数，排除 `New` 调用和校验。查询和 `ApplyFx` 用进程 CPU，5 对测量后左右各取中位数。先在同一场景跨种子计算配对变化，再取不同场景变化的中位数，场景等权。

| 试验，旧版 → 新版 | 种子数 | 采集，10 种 | 已配对槽查询，9 种 | 插值，9 种 |
| --- | ---: | ---: | ---: | ---: |
| `final` 第八轮 → 直接核对身份 | 32 | −0.23% | −20.69% | −4.41% |
| `final` 直接核对身份 → 分档寻址试验 | 32 | +0.22% | +22.29% | +4.17% |
| `mfinal` 直接核对身份 → 最终分段存储 | 24 | +0.30% | +9.73% | +2.13% |
| `mfinal` 第八轮 → 最终分段存储 | 24 | +0.04% | −12.66% | +0.34% |
| `mfinal` 第八轮 → 第八轮 | 24 | −0.52% | −0.28% | −1.86% |

场景 0 至 9 依次为空场、94 槽替换、723 槽、3,585 槽、全满、全满且替换、600 粒子、仅特效、仅连接、仅粒子。查询跳过空场，插值编号为相应编号加 10。全满且替换时有 444 个槽重建，插值使用静态输入和 12 段尾迹。第八轮到本轮的预热采集中，94 槽 +2.56%，723 槽 +1.79%，3,585 槽 −5.98%，满池 −5.07%，满池且替换 +1.89%。同版对照的满池变化为 −4.73%。因此不把满池变化作为已确认的常驻收益。分段存储抵消了部分查询收益，主要价值在扩容。


## 回归结果

| 范围 | 对照和结果 |
| --- | --- |
| 全目录姿态 | 318 个模型，472 个动作，9,027 个姿态，457,687 个骨骼槽。原版与本轮的 30,418,357 字节一致 |
| 400 人工作线程 | 每个平台分别核对 32 批、49,766,400 字节。原生 ASan 和 UBSan、Node 下 Wasm32 SIMD 均通过。覆盖模型与对象失效、父骨修复、计数回绕和几何预算 |
| 渲染状态 | 新槽、复用、代次、骨骼、重复记录、扩容、变长块和重载通过。164 帧回放匹配 539,552 字节。原生检测和 Node Wasm 测试通过 |
| 七池特效 | 原生 ASan 和 UBSan 对照第八轮到身份核对版 154 步，身份核对版到最终版 198 步，原版到最终版 231 步。每组另有 100 次满载切换、52 次冷历史边界和 5 次中断及恢复 |
| 软件画面 | [逐帧哈希](optimization-data/round9-ppm.csv)对应 52 帧 PPM 和 4,679,148 字节轨迹。与原版逐字节匹配，绘制顺序和特效载荷无差异。只覆盖这套软件光栅输入 |
| 路径 | 独立寻路 10,000 条中 8,939 条找到路径，另有 1,034 条自动寻路中 815 条找到路径。成功与失败均匹配，核对 33 字节结果或两份自动寻路缓冲及计数 |
| 玩法 | 联机回放覆盖背包原子更新、跨格物品、追击与攻击顺序、状态清理及 720 组弓弩表现。圣骑士测试核对 224 种物品的双手放置及 12 种武器与 13 种盾牌组合 |
| 地形光照 | 8,192 次网格及模拟调用检查，132,100 个 RGB 样本，另有 2,052 次整网格检查。调用在内存中捕获 |
| 发布 | 固定上游 `2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06`，27 个补丁，538 项源码或配置。应用、反向应用、重新应用以及第二份干净检出的所有生成结果都一致。校验 516 项客户端源码、867 项资源共 12,288,712 B 及 7,313 项退役记录 |

四项发布改动只涉及 `release/patches/client/game/entity.patch`、`release/patches/client/game/frame.patch` 及 `release/manifest.json`，已同步长度、Git 对象 ID 和补丁 SHA-256。未调整分辨率、效果数量、模型、动画速度或技能时序。检测未启用 LeakSanitizer。有限的 RSS 采样不能排除泄漏，也不能代表浏览器内存。

## 低频长测

### 密集角色

[一小时回放](optimization-data/round9-pose-soak.csv)每秒 1 批，每批 400 人，包含冻结后改动方向的回退和缓存命中两种串行核对。3,600 批共计算 1,440,000 次姿态，抽检 7,200 次。实际耗时超过 50 ms 的有 41 批，最大 200.986 ms。RSS 首次、最高与最终分别为 9,216、9,272 和 9,264 KiB。

用相同的 3,600 批输入在 1,800 秒内复跑，新增[逐步计时](optimization-data/round9-pose-timeline.csv)，用[逐分钟结果](optimization-data/round9-pose-replay.csv)复核分位数和长步数。计时包含输入设置、工作线程、主线程回读和两次串行抽检。进程 CPU 中位数 1.767 ms、P99 为 15.254 ms、最大 45.501 ms，没有超过 50 ms 的批次。实际耗时中位数 1.817 ms、P99 为 19.573 ms、最大 117.755 ms，8 批超过 50 ms。8 批均记录到上下文切换，均无缺页。RSS 为 9,220、9,276 和 9,240 KiB。两次运行频率和主机负载不同，不能把长步数的差异解释成优化效果。

### 特效分配与长步

[最终版逐步记录](optimization-data/round9-map-soak.csv)对照第八轮，种子 92317，步间休眠 1,020 ms。3,001 步用时 3,123.43 秒。七池快照、插值和复原结果匹配。对照端的每步占用量及开始、结束、应用和重置的申请次数和字节数也与第八轮归档一致。

| 指标 | 第八轮 | 最终版 |
| --- | ---: | ---: |
| 两层累计申请次数 | 5,524 | 5,524 |
| 两层累计申请量 | 733,711,356 B | 477,830,960 B |
| 应用及重置的额外申请次数 | 0 | 0 |

累计申请量少 34.87%。双版本同进程回放的 RSS 首次、最高和最终样本为 23,680、46,448 和 44,716 KiB。进程 CPU 时间的中位数、P99 和最大值为 9.345、53.439 和 117.571 ms，32 步超过 50 ms。实际耗时对应为 12.079、127.442 和 427.234 ms，181 步超过 50 ms。这里包括运行两版、生成输入与核对结果，不能用来估算单版 FPS。

[早期分档寻址对照](optimization-data/round9-ship-soak.csv)也完成 3,001 步，两层累计申请数据与最终版相同。它的名称 `ship` 仅为实验标签，未作为最终实现。最终文件使用 `map16`。

### 路径、收包与披风

两次各 3,600 秒、25 Hz 的同输入原生回放均完成 90,000 步。每次 99,900 次路径请求，90,721 次成功，274,323 个完整包，60 次披风状态重置。每步都比较原版与候选版的寻路结果，检查拆包、队列清空和披风边界。保存逐分钟统计及所有超过 50 ms 的输入。两轮每个窗口的累计计数一致，前 30 个窗口与第八轮也一致。表中是整个对照过程的耗时。

| 输入 | 实际超过 50 ms | CPU 超过 50 ms | 两者都超过 | 最大实际时间 | 最大 CPU | RSS 首次 / 最高 / 最终，KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [第一次](optimization-data/round9-runtime-plain.csv)及[慢步](optimization-data/round9-slow-plain.csv) | 53 | 6 | 6 | 357.451 ms | 88.803 ms | 2,468 / 2,784 / 2,784 |
| [增加系统计数](optimization-data/round9-runtime-usage.csv)及[慢步](optimization-data/round9-slow-usage.csv) | 30 | 10 | 10 | 227.456 ms | 96.012 ms | 2,528 / 2,820 / 2,816 |

第一次第 28,617 步实际经过 357.451 ms，进程 CPU 只有 4.076 ms。第二次有 256 次比计划开始晚 40 ms 以上，最大晚 194.456 ms。整轮测量区间内有 451 次次缺页、0 次主缺页，1,440 次非自愿上下文切换。30 个慢步都记录到非自愿切换，均未记录到缺页。两轮慢步编号无交集。调度与长步同时出现不能说明全部耗时来自等待，仍有 16 步的进程 CPU 本身超过 50 ms。

[第一批复测](optimization-data/round9-revisit.csv)取首轮前 33,000 步里 CPU 和实际耗时最大的各 10 个输入，合并第 1、101、501 步并去重，得到 22 个输入。每个输入先测一次，再恢复伪随机状态、网格和披风数据重试 8 次，核对输出与最终状态。198 次中最大的实际耗时为 20.254 ms，最大 CPU 为 6.130 ms。

第二轮前 84,000 步的 [29 个慢步](optimization-data/round9-revisit-usage.csv)共复测 261 次。最大实际时间 18.147 ms，最大 CPU 为 2.626 ms。第二轮结束后把两轮全部慢步合并，[83 个输入各测 9 次](optimization-data/round9-revisit-all.csv)，747 次均未超过 50 ms。实际耗时最大 11.784 ms，CPU 最大 5.279 ms。候选寻路、收包和披风各自的 CPU 最大值为 1.076、1.081 和 5.248 ms，分属不同样本。慢步在这些条件下未复现，无法据此排除负载或调度问题。

三批复测的目标步时钟和 300 ms 重试间隔不变。通过 `--revisit-gap-ms` 把不计时的状态推进步骤间隔从默认 40 ms 分别调整至 10 ms 和 7 ms，以低占用重建相同状态。改变推进间隔可能影响缓存和调度。原始日志均来自正常 25 Hz 长测。

### 连续战斗和复活

[战斗](optimization-data/round9-duel.csv)和[复活](optimization-data/round9-revival.csv)是各自进程内的无界面合成测试。前者验证 E9、地形、PvP、冷却、协议顺序、槽位重置和未骑乘的技能 47。后者每轮触发 10 次 F3:04，共 1,230 轮，断言自动走路取消、旧攻击及拾取清空、新路线生效、短包处理与骨骼释放。这两组不包含公网往返。

| 输入 | 完成数 | 秒 | 实际耗时超过 50 ms | 最大实际耗时 | 最大进程 CPU | RSS 首次 / 最大 / 最终，KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 战斗 | 6,145 | 2,621.12 | 1 | 85.992 ms | 9.713 ms | 3,056 / 3,116 / 3,084 |
| 复活 | 12,300 | 3,756.29 | 7 | 140.159 ms | 71.448 ms | 2,188 / 2,272 / 2,264 |

两列最大值可能来自不同事件。战斗和复活的进程 CPU 按窗口汇总，当前日志无法还原每个事件的调度情况。

## 数据和复测

[数据核查脚本](optimization-data/round9-summary.py)直接读取同目录的 CSV，不编译游戏。包括第八轮特效与路径计数的交叉检查。`assert` 用于检测记录缺失和不一致，请使用默认的 Python 断言设置。

```bash
python3 -B docs/optimization-data/round9-summary.py
```

环境为 Linux x86-64、GCC 14.2.0 和 Node 24.24.0。按 [README](../README.md) 和[工程说明](ENGINEERING.md)准备各自的源码树及本地服务端。以下示例中 `ORIGINAL` 指向从 `c3f370e2` 生成的原版，`BEFORE` 指向 `2623b622` 生成的第八轮版本，`Mu-Linux` 为本轮生成结果。使用不同输出目录，无需切换工作分支。复测任选对应入口，长测输出需使用新文件名。编译和加载用时不计入样本。

```bash
python3 -B tests/check_release.py
(cd Mu-Linux/client && python3 -B tools/check_sources.py)
bash tests/test_observer.sh
bash tests/check_observer_viewport.sh
bash tests/test_online.sh
bash tests/check_paladin.sh
python3 -B tests/check_pathfinding.py
python3 -B tests/check_terrain_light.py
python3 -B tests/check_pose.py Mu-Linux --sanitize
python3 -B tests/check_pose_batch.py Mu-Linux --before "$BEFORE" --sanitize
python3 -B tests/check_pose_batch.py Mu-Linux --before "$BEFORE" --wasm
python3 -B tests/check_derived_state.py Mu-Linux --sanitize
python3 -B tests/check_fx.py --sanitize --steps 231 --seed 92317 --interval-ms 1020
python3 -B tests/check_fx_frames.py "$ORIGINAL" Mu-Linux
```

配对性能入口如下。姿态的 `--frame-pairs` 在同一进程核对每个角色骨骼结果，`--isolated-pairs` 对各版本独立启动进程并轮换串行抽检角色。`--first-seed` 可指定相同输入。特效可增加 `--reverse-link` 比较不同的链接顺序。扩容和重置需要在两棵树上分别运行相同参数，以下示例只列一个种子。

```bash
python3 -B tests/check_pose_batch.py Mu-Linux --before "$BEFORE" --consume-pairs 40 --interval-ms 5000
python3 -B tests/check_pose_batch.py Mu-Linux --before "$BEFORE" --frame-pairs 36 --first-seed 440 --interval-ms 8500
python3 -B tests/check_pose_batch.py Mu-Linux --before "$BEFORE" --isolated-pairs 36 --first-seed 440 --interval-ms 8500
python3 -B tests/check_derived_state.py Mu-Linux --before "$BEFORE" --order-pairs 32 --interval-ms 4000
python3 -B tests/check_derived_state.py Mu-Linux --before "$BEFORE" --burst-pairs 32 --interval-ms 4000
python3 -B tests/check_fx.py --before "$BEFORE" --occupancy 1 --median --seed 125211
python3 -B tests/check_fx.py --before "$BEFORE" --access 5 --seed 125211
for tree in "$BEFORE" Mu-Linux
do
  python3 -B tests/check_fx_storage.py "$tree" --metadata
  python3 -B tests/check_fx_storage.py "$tree" --growth --seed 122581 --rounds 6 --interval-ms 370
  python3 -B tests/check_fx_storage.py "$tree" --growth --scatter --seed 122581 --rounds 6 --interval-ms 370
  python3 -B tests/check_fx_storage.py "$tree" --reset-cost --seed 128303 --rounds 6 --interval-ms 260
done
```

长测入口按各自的间隔运行。`--timeline` 为诊断输出单独写入新文件。`--revisit` 的编号从 1 开始，可以指定多个已排序的目标步。以下命令包含三组固定输入和两轮慢步的完整复测。

```bash
python3 -B tests/check_pose_batch.py Mu-Linux --before "$BEFORE" --seconds 3600 --hz 1 > pose.csv
python3 -B tests/check_pose_batch.py Mu-Linux --before "$BEFORE" --seconds 1800 --hz 2 --timeline batches.csv > replay.csv
python3 -B tests/check_fx.py --before "$BEFORE" --steps 3001 --seed 92317 --interval-ms 1020 --phases --samples fx.csv
python3 -B tests/check_soak.py Mu-Linux --seconds 3600 --timeline ticks.csv > windows.csv
python3 -B tests/check_soak.py Mu-Linux --seconds 3600 --timeline usage.csv --resources > resources.csv
python3 -B tests/check_soak.py Mu-Linux --revisit 1 101 501 > revisit.csv
mapfile -t ticks < <(awk -F, '$1=="plain" || $1=="usage" {print $2}' docs/optimization-data/round9-slow-{plain,usage}.csv | sort -nu)
python3 -B tests/check_soak.py Mu-Linux --revisit-gap-ms 7 --revisit "${ticks[@]}" > all-slow.csv
MU_COMBAT_ROUNDS=6145 MU_COMBAT_INTERVAL_MS=425 bash tests/test_paladin_cast.sh
MU_COMBAT_ROUNDS=1230 MU_COMBAT_INTERVAL_MS=305 bash tests/check_revival.sh
```

## 提交与回退

[本轮起点到最后一组测试数据的差异](https://github.com/LeoSasion/MuLite/compare/2623b62259622f5f082ba9b9c44e2bfbfdfa47e6...1f08248a5688e2343d1042a478c879725e3ae47c)。下表按提交顺序列出发布代码、回归工具和数据。进度表与本记录另作一次文档提交。

| 提交 | 类型 | 内容 |
| --- | --- | --- |
| [562ededd](https://github.com/LeoSasion/MuLite/commit/562ededdac68a88374b3abda2b793ccc05e5364f) | 验证 | 检查分散与连续布局的历史数据和缺页 |
| [386c47ee](https://github.com/LeoSasion/MuLite/commit/386c47ee8d71927cc76bca473757bb56c06030fc) | 验证 | 独立测量主线程读回，覆盖不连续骨骼 |
| [e0a825b9](https://github.com/LeoSasion/MuLite/commit/e0a825b90e87225cf6be9322e227d80af477c813) | 验证 | 综合回放增加调度和缺页计数 |
| [e1386af5](https://github.com/LeoSasion/MuLite/commit/e1386af58e8c7e1b4f69ef915a270ced219bac89) | 生产 | 冻结并复用有效骨骼区间 |
| [f2557994](https://github.com/LeoSasion/MuLite/commit/f255799464c0d187758c992c3928b3a6a074a675) | 验证 | 隔离四种槽位失效顺序 |
| [c32d2e3c](https://github.com/LeoSasion/MuLite/commit/c32d2e3cb13276fd4b0a5a5a5d84a94435c6d2cf) | 验证 | 增加完整批次配对试验 |
| [0234039e](https://github.com/LeoSasion/MuLite/commit/0234039e66a5289dc58e083acd4a925073df9100) | 生产 | 按对象索引保存块 |
| [bdda597e](https://github.com/LeoSasion/MuLite/commit/bdda597e1c800ad0ae1bee26cabe458577e3e326) | 验证 | 用独立编译单元消除测试代码对内联的影响 |
| [a6a373bf](https://github.com/LeoSasion/MuLite/commit/a6a373bfb8c56d8acade2508965f7c6291a1cc3c) | 生产 | 直接核对存活槽的身份 |
| [7b5df598](https://github.com/LeoSasion/MuLite/commit/7b5df598fb6968cecfcab03200d50dde15f001fc) | 验证 | 轮换同版对照以均衡缓存预热 |
| [53c9e51d](https://github.com/LeoSasion/MuLite/commit/53c9e51d4876b84a486828d52398e9d0c0a51ee2) | 验证 | 归档模型和槽位采样 |
| [e38f72ea](https://github.com/LeoSasion/MuLite/commit/e38f72eaf58cf4fb60c28a388a4074cd496afc67) | 验证 | 统计首次使用时的固定元数据与堆申请 |
| [68d09ab8](https://github.com/LeoSasion/MuLite/commit/68d09ab80da43be386d544c254b2d351c9676030) | 生产 | 两层快照分段增长 |
| [0e2df2c3](https://github.com/LeoSasion/MuLite/commit/0e2df2c3c316d8d621e772edfa58a8789cbd5ddc) | 回退文档 | 四份独立回退 |
| [af529c20](https://github.com/LeoSasion/MuLite/commit/af529c20650e4bf04f9144e9ceebb912cd04ef77) | 验证 | 软件画面逐帧哈希与首轮慢步复测 |
| [7be66ce4](https://github.com/LeoSasion/MuLite/commit/7be66ce432ef72bfa884cf667d862e6666f62455) | 验证 | 预热采集、读取与插值试验 |
| [5d3441eb](https://github.com/LeoSasion/MuLite/commit/5d3441eb2a7eb82a1cd971e9c8784c1e09397fec) | 验证 | 低频角色回放逐步计时 |
| [f6716c2a](https://github.com/LeoSasion/MuLite/commit/f6716c2af6c394957ef3bb8b4ab9caeb28e00491) | 验证 | 扩容、重置与分档对照长测 |
| [e73c9049](https://github.com/LeoSasion/MuLite/commit/e73c9049d28d32b1a7cac9bf23e85491575613f9) | 验证 | 同进程配对、单角色及一小时回放 |
| [62756b1f](https://github.com/LeoSasion/MuLite/commit/62756b1f61e78037415bc9d6179a7d2ebc92e6ae) | 验证 | 相同动作输入的独立进程对照 |
| [bc7b7452](https://github.com/LeoSasion/MuLite/commit/bc7b7452a12f892f3f6434c831fa414bdcb08a06) | 验证 | 单独配置复测前的状态重建间隔 |
| [7c6b6de5](https://github.com/LeoSasion/MuLite/commit/7c6b6de5ea4fdf804c6c286c497da95f239a955b) | 验证 | 最终版特效、路径、战斗及复活记录 |
| [d0b20030](https://github.com/LeoSasion/MuLite/commit/d0b200302192c2f2cc8854d268ae05ebd787689b) | 验证 | 独立进程动画和开场满池对照 |
| [1f08248a](https://github.com/LeoSasion/MuLite/commit/1f08248a5688e2343d1042a478c879725e3ae47c) | 验证 | 全量慢步、姿态时间线与归档核查工具 |

[四份单项回退和使用步骤](optimization-data/revert-68d09ab8/README.md)针对本轮最终发布树。每份只移除一项，已单独正反应用、重建并核对相应回放。同文件的两项特效改动均有独立差分。

## 下一轮优先级

1. 在真实 CPU 客户端记录七池占用与重置序列。区分首次满池、地图重载与连续增密，补测分配器高水位及连续换图后的回收，优先复查开场满池的波动。
2. 在多核原生环境把工作线程排队、执行、等待和主线程回读分别计时。使用混合职业、换装及不同数量的可见角色复核整批收益。
3. 统计实际战斗中粒子回收的顺序、复用率和每帧调用数。普通顺序分配的捕获开销值得追踪，暂不扩大对象索引的使用范围。
4. 用实机记录长帧时的输入、调度和分配，把慢步复测与真实显示时间分开。继续验证公网和混合版本的 H02。B04、D03、E08 维持待验证，后端与 GPU 测量按当前安排暂缓。
