# MuLite 8.9 第八轮 CPU 优化

2027-01-02，东京时间 12:14 开始，最后一组本地回归于 14:32 完成。分支 `perf/mulite-8.9-visual-baseline`。本轮从 [aaf95aaf](https://github.com/LeoSasion/MuLite/commit/aaf95aafa089ff8ae5ca87a2a8f185398a88826b) 开始，最终发布输入为 [8cd6eb6e](https://github.com/LeoSasion/MuLite/tree/8cd6eb6edf5cea655c2e44607d559f57518d381b/release)。[54 项进度表](OPTIMIZATION-PROGRESS.md)保留各轮结论。以下耗时只比较本轮增量。画面与行为对照使用原版 [c3f370e2](https://github.com/LeoSasion/MuLite/commit/c3f370e2f381541606556aee2f9527eb73bbdb82) 或明确注明的上一版。

本轮最稳定的收益在密集角色的姿态捕获。400 个角色各穿戴 11 个部件，另有 1,000 件地面物品，采集 CPU 配对中位数下降 34.75%。七池首次满载发布的申请次数从 62 次减至 7 次，最终保留容量相同。两批独立进程的分阶段增密测试中，每轮采集 CPU 配对中位数分别上升 25.09% 和 22.56%。预热后满载的结果也有波动。未测 GPU 或实机帧率。

## 追击和纠正

先核对提交和实际接收路径，再复跑本地 GameServer。H02 已由 `dc089a1f`、`565c7826`、`8ef1a029`、`eb5a7815` 等提交处理。发送者续报、`NetRecv_10` 接收和位置纠正分开处理。新目标即使与旧终点相同，也可能是绕行指令。只有经核验的续报才可保留原路线进度。方向照常更新，明确的坐标纠正会终止旧路径。本轮未改网络代码、服务端移动校验或协议 21。

- 784 个追击输入按 6 种时序产生 4,704 次停步，每次检验 9 条旁观轨迹，共 42,336 条。回放经过 GameServer 广播、`PacketInbox` 和 `Net_ProcessPacket`，以上用例全部通过。检查了发送者确认、真实改道和非法跳步拒绝。
- 受影响的 265 条路线各测 9 种时序。启用续报标记时轨迹变化为 0。去掉标记的对照组有 1,384 条偏差超过 0.01 格，零偏移组有 146 条，最大偏差 2.423 格，有 418 条到达时刻改变。交接记录中 148 条和约 2.28 格来自早期测试，不能直接相减。
- 另验 48 组位置纠正及改道、48 组视野刷新及重入、60 组临时绕行，覆盖两种弓弩、Run 39/40、装备 9 槽和非对齐输入。公网、实机双客户端和混合版本仍待测。

## 角色和地面物品

| 生产提交 | 改动 | 独立验证 |
| --- | --- | --- |
| [b13d7e43](https://github.com/LeoSasion/MuLite/commit/b13d7e436e525ef97e416beb8ee4c7bc454d98c8) | 每条轨迹保留一份完整身份、上一姿态与存活位。开始时确认身份和传送状态，结束时复核，失配即中断 | 100 人采集 −4.40%，27/28 对更快。400 人 −5.77%，17/28 对更快 |
| [cb26166e](https://github.com/LeoSasion/MuLite/commit/cb26166e983d4f30e627ada7d0d0d7d0aea7da15) | 绘制装备先核对代次、角色、类型、等级、选项和绑定骨。失配保留现场帧，匹配且不连续时仍使用已发布帧。跨整数关键帧规则不变 | 100 人应用插值 −5.99%，28/28 对更快。400 人 −6.44%，22/28 对更快 |
| [20a52b95](https://github.com/LeoSasion/MuLite/commit/20a52b95479a90e0d1cac86a05e8014851ebc9c2) | 捕获时复用角色身份，分别处理已装备和空部件，保留步内换装时的前态 | 100 人采集 −29.46%，400 人 −32.73%，两组都为 24/24。空场 +1.95%，只有 9/24 对更快 |

[固定轨迹大小](optimization-data/round8-tracks.csv)来自对应目标文件。401 条角色、4,411 条装备、1,000 条物品和 100 条伤害点合计 5,912 条。Linux x64 每条 200 → 160 B，固定总量 1,182,400 → 945,920 B，减少 236,480 B。Wasm32 每条 184 → 152 B，固定总量 1,087,808 → 898,624 B，减少 189,184 B。按地图创建的物件轨迹另计。固定存储节省与进程常驻内存分开统计。

### 同输入配对

以下为三项叠加后相对本轮起点的结果。列内时间是两侧各自的中位数，单位为微秒。百分比先逐对计算 `新耗时 / 旧耗时 - 1`，再取中位数。两者可能和直接用表内两数相除不同。采集统计 `BeginStep` 和 `EndStep`，应用统计 `RenderInterpolation_Begin`。两阶段的百分比不能相加。

| 角色 × 每人部件，地面物品 | 采集 CPU | 配对变化 | 更快 | 应用 CPU | 配对变化 | 更快 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 空场 | 14.252 → 13.899 | +0.45% | 11/24 | 1.436 → 1.434 | −0.24% | 13/24 |
| 1 × 0，0 | 14.451 → 14.014 | −2.56% | 12/24 | 1.591 → 1.577 | −0.84% | 21/24 |
| 1 × 5，1 | 14.771 → 14.124 | −4.22% | 15/24 | 1.827 → 1.772 | −2.68% | 21/24 |
| 17 × 8，24 | 21.329 → 18.237 | −13.11% | 24/24 | 7.013 → 6.651 | −5.07% | 24/24 |
| 100 × 11，100 | 66.148 → 44.942 | −31.39% | 24/24 | 32.910 → 30.686 | −6.43% | 23/24 |
| 400 × 11，1,000 | 279.846 → 180.658 | −34.75% | 24/24 | 210.633 → 193.505 | −5.14% | 16/24 |

[原始角色配对](optimization-data/round8-actor-pairs.csv)共 2,952 行。每次进程包含旧、新两套姿态逻辑，使用同一现场输入和空特效池。交换链接顺序 A/B/B/A，并交替先运行哪一版。预热 3 步后，对 17 步的线程 CPU 时间取中位数。独立比较选 `confirm/track`、`confirm/both` 和 `reuse/reuseB`，每项与紧邻的上一版比较。总表选 `reuse/overall`，种子 9551–9574。另用正式脚本 `cli-median/cli` 复查 12 对，400 人采集 −38.62%、应用 −8.92%，各 11/12 对更快。最早的 `first` 组使用进程均值，布局试验和同版本对照也保留在 CSV，均未混入表中。

[轨迹摘要](optimization-data/round8-actor-traces.csv)覆盖原版、本轮起点及三个生产步骤。每版核对 185 次角色绘制，包含中途替换主人或部件、发布后改变现场帧、重复捕获与绘制后还原。原生角色记录 12,506,284 B、归属记录 539,552 B，Wasm SIMD 角色记录 12,086,505 B。各平台分别与自身原版逐字节一致。

## 七类特效池

`base` 表示本轮起点，`prefix` 表示只改当前层，`bounded` 表示两项都生效。每个逻辑步开始的 Begin 采集历史层，结束的 End 发布当前层。以下“冷”指清空逻辑层后的首次捕获，分配器和操作系统仍可复用内存。

- [a724abb3](https://github.com/LeoSasion/MuLite/commit/a724abb3d0cb3194db7123b638ec604aba718be9) 在当前层确需扩容时，只向后看到第一个空槽或池尾，用已知活槽数量跳过必然淘汰的中间容量。仍逐槽复制，保留原有顺序、身份、归属和拖尾数据。
- [8cd6eb6e](https://github.com/LeoSasion/MuLite/commit/8cd6eb6edf5cea655c2e44607d559f57518d381b) 在候选负载至少 16 KiB 且超过历史层现有大小两倍时，依次检查已配对、未配对的候选。只有连续通过存活与身份检查的数量足以保证达到目标档，才预留空间。遇到失效、死亡或换槽回到原有逐级增长。容量仍受各池上限约束。

### 首次捕获

[独立步骤](optimization-data/round8-fx-cold.csv)中，满载 9,215 槽首次 End 从 62 次、13,035,892 B 降为 7 次、6,312,560 B。32 组各含 3 种相同首次发布，96 对 CPU 中位数 12,652.5 → 6,554.0 µs，配对 −47.58%，86 对更快。满载后的三种处理分别为全部保留、每池只留首槽、同身份全部替换。三种处理对应的首次 End 的工作相同，后续 Begin 的计算量不同。实际开图可能只有少数辅助槽存活。

[最终版复查](optimization-data/round8-fx-reload.csv)每种分布有 24 组 × 7 档。环形布局按偏移连续填充，跨池尾时分成两段。离散布局使用与各池长度互质的步长 73。每组交换执行先后。表中仅统计首次 End，最后一行合并三种全满发布。

| 活槽 | 环形申请次数 | 环形 CPU 变化 | 离散申请次数 | 离散 CPU 变化 |
| ---: | ---: | ---: | ---: | ---: |
| 94 | 22 → 7 | −31.95% | 22 → 22 | −3.95% |
| 723 | 32 → 5 | −21.19% | 32 → 25 | −7.57% |
| 3,585 | 46 → 7 | −24.39% | 46 → 28 | +6.00% |
| 9,215 | 62 → 7 | −55.75% | 62 → 7 | −51.58% |

满载后的首次 Begin 在全部保留时从 21 次、6,381,696 B 降为 14 次、6,322,768 B。只留首槽仍为 7 次、5,244 B，同身份全部重建仍为 0 次。以上申请量包括随后被释放的中间缓冲。

### 收益边界

历史层单项在 94 和 723 槽时，配对 CPU 中位数分别下降 44.22% 和 18.49%。[单版本进程复测](optimization-data/round8-fx-first-history.csv)按种子及轮次对齐，每档 48 对，分别下降 46.89% 和 8.21%。3,585 和 9,215 槽时同进程分别为 −2.48% 和 −17.71%，独立进程则为 +8.85% 和 +1.61%。高密度历史层目前只能确认特定分布的分配减少。

[连续增密、切图和恢复](optimization-data/round8-fx-ramp.csv)每轮 11 步，含部分清池、增密到满载、回落、中断与恢复。20 轮两项合测时，每轮 Begin 申请中位数从 62 次、13,035,892 B 降至 38 次、10,073,456 B，End 从 62 次、13,035,892 B 降至 23 次、10,391,984 B。按轮累计 CPU 配对中位数分别为 +11.04%、+7.24%。单独改历史层时 Begin 为 −17.18%，单独改当前层时 End 为 −5.34%。该组不能证明连续增密更快。

未采用的候选也留有对照。[稀疏测试](optimization-data/round8-fx-sparse.csv)中，扫描整个后缀的 `outline` 在池头只有 1 个粒子时增加 42.15%，最终的连续前缀方案为 −2.12%。放宽预留并直接扩大历史层大小的 `compact` 在 3,585 槽独立进程首轮历史捕获增加 51.25%，只预留的 `reserve` 增加 42.36%。这两项均未进入发布补丁。另测的 `delayed` 使用 64 KiB 门槛，`sparse` 只降低原有空历史层门槛。

### 预热后的捕获

[第一批 16 对](optimization-data/round8-fx-warm.csv)中，`base:bounded` 的静态满池为 +8.53%，有替换的满池为 +2.32%。为区分版本影响与运行顺序，用[48 个新种子复查](optimization-data/round8-fx-confirm.csv)。分两种链接顺序，先预热 3 步，再交错计时各 13 次，取线程 CPU 中位数。每个种子另运行两份相同旧版作为对照，进程间隔 27 秒。复查覆盖 10 档，以下列出常用分布。

| 活槽与分布 | 最终版相对起点 | 同一旧版两份副本之间 |
| --- | ---: | ---: |
| 空池 | −1.52% | +0.10% |
| 94，带替换 | −0.72% | +0.26% |
| 723，带替换 | −0.91% | −0.28% |
| 3,585，带替换 | +0.92% | −2.61% |
| 9,215，静态 | −4.13% | −4.34% |
| 9,215，带替换 | −3.65% | −7.11% |

满池的前后两批结果方向不同，同版本对照也有相近或更大的偏移。保留冷扩容申请减少的结论，预热后满池捕获的提速或退化仍需在其他 CPU 上验证。

### 独立进程的容量与常驻内存

[四版独立进程回放](optimization-data/round8-fx-layers.csv)共有 8 个种子 × 4 个版本 × 6 轮 × 12 步，合计 2,304 行。种子为 98421–98428，每个版本每个种子单独启动进程。相邻种子调换执行顺序。每步间隔 940 ms。测试包含立即满载、逐步增密、回落到空池、再满载及重置。

| 每个版本 576 步 | 起点 | 最终版 |
| --- | ---: | ---: |
| Begin 累计申请 | 2,320 次，519,255,680 B | 1,440 次，423,514,880 B |
| End 累计申请 | 2,976 次，625,722,816 B | 838 次，433,372,288 B |
| 两层累计申请 | 5,296 次，1,144,978,496 B | 2,278 次，856,887,168 B |
| 每层保留容量最大值 | 6,312,560 B | 6,312,560 B |
| 各进程 RSS 采样峰值的中位数 | 27,456 KiB | 25,526 KiB |
| 各进程 `ru_maxrss` 的中位数 | 27,376 KiB | 25,390 KiB |

合计申请字节减少 25.16%。四版两层实际保留容量逐步一致。回落到空场时沿用高水位，显式重置后释放。Linux/libstdc++ 夹具直接核对两层大小、容量和当前层负载字节，历史层内容与身份另由双版本特效回放检查。常驻内存来自整个测试进程，`/proc/self/statm` 与 `getrusage` 的采样方法不同。这里观察到的峰值变化不能外推为游戏常驻量的固定降幅。

## 长测和慢步

各项在单个逻辑核上低优先级分段运行。下列“整步”数据包含夹具、输入生成和检查成本。实际耗时包含调度等待，进程 CPU 时间单列。主动休眠不计入单步。角色与特效逐步数据采用最近秩 P99。逻辑步、战斗和复活的 CSV 只有窗口统计，分位数按原脚本分窗计算。

### 角色和物品长测

[5,166 步记录](optimization-data/round8-actor-soak.csv)使用 `20a52b95` 的角色逻辑，特效池为空。6 档场景各 41 个插值余量，共 21 轮，每步检查两种余量及状态恢复，共 10,332 次，步间隔 765 ms。经过 3,977.29 秒，进程 CPU 11.89 秒，约占一个逻辑核时间的 0.30%。后半段 RSS 在 5,808–5,812 KiB 之间。

整步 CPU 中位数 0.782 ms，P99 为 13.664 ms，最长 72.896 ms。实际耗时超过 50 ms 的有 21 步，其中 6 步的 CPU 时间也超限。这 6 步包括 2 个空场、1 个 100 人场景和 3 个 400 人场景。最慢实际耗时为 204.590 ms，该步的 CPU 时间为 35.029 ms。单凭计时无法定位调度或分配原因。

### 七池逐步回放

[3,001 步最终版记录](optimization-data/round8-fx-soak.csv)使用种子 92317，两步之间休眠 1,020 ms，经过 3,123.80 秒。首个样本到末个样本进程 CPU 增量 47.45 秒。600 步有 8,662–9,207 个活槽，另 2,401 步有 22–1,377 个。逐步核对两版快照和插值，另对照[第七轮](optimization-data/round7-fx-soak.csv)的活槽数及旧版各阶段申请量，一致。双版本进程每 500 步 RSS 采样峰值依次为 48,708、53,360、53,592、53,356、53,276、50,740 KiB。进程包含两版缓冲和校验副本。

| 计数或进程 CPU 时间 | 本轮起点 | 最终发布版 |
| --- | ---: | ---: |
| Begin 累计申请 | 3,408 次，306,387,592 B | 1,637 次，275,378,692 B |
| End 累计申请 | 4,897 次，488,917,300 B | 3,887 次，458,332,664 B |
| 两段合计 | 8,305 次，795,304,892 B | 5,524 次，733,711,356 B |
| 两段同一步之和的 P99 | 26.526 ms | 13.466 ms |
| 两段同一步之和超过 50 ms | 11 步 | 4 步 |
| 插值阶段申请 | 0 次 | 0 次 |
| 重置累计 CPU | 5.303 ms | 72.094 ms |

本组累计申请次数减少 33.49%，累计字节减少 7.74%。固定先运行旧版再运行新版，内存分配、缓存和代码顺序都可能影响结果。不能根据表内两列推断速度提升。最终版在第 938 和 985 步有分配且捕获超过 50 ms，第 798 和 3,000 步没有分配也超过 50 ms。按整步计，CPU 的 P99 为 67.663 ms，52 步超过 50 ms，实际耗时有 152 步超过 50 ms。第 938 步的整步实际耗时 580.002 ms，CPU 154.758 ms。

重置代码未变，仍逐池释放两层向量。在同一进程中，最终版单次重置最大值为 5.819 ms，旧版为 2.375 ms。仅凭这组固定顺序样本不能排除分配器的影响。

[单版本进程重置复查](optimization-data/round8-fx-reset.csv)按容量测试的 8 个种子 × 6 轮配对，同一轮使用相同的 12 步，每步间隔 495 ms。两个版本分进程运行，每个种子交换一次先后。48 对每轮开始及结束捕获的申请量与容量测试完全对应。释放前每轮保留两层共 12,625,120 B，释放后两层容量均为 0。重置 CPU 单独统计为 1,151.5 → 1,213.0 µs，逐对变化中位数 −0.58%，24/48 对更快。不同进程未复现固定顺序双版本测试中的重置差距。

**增密存在退化风险。** 每轮先对 12 步的 Begin 和 End 求和，再按相同种子和轮次比较。独立重置复查的 48 对采集 CPU 变化中位数为 +10.11%，计入重置后为 +8.94%。分开看起始负载，结果如下。

| 每轮 12 步的采集 CPU 变化 | 第一批独立容量测试 | 第二批独立重置复查 |
| --- | ---: | ---: |
| 开始即满载，16 对 | −28.62%，10 对更快 | +3.08%，7 对更快 |
| 从空池分阶段增密，32 对 | +25.09%，10 对更快 | +22.56%，13 对更快 |

分阶段增密按总时间之比计算，两批分别为 +21.15% 和 −3.96%，受少数高耗时样本影响。两批配对中位数均显示退化。保留两项扩容改动的依据是确定的申请削减和首次密集发布的同输入收益。实际游戏中连续增密、立即满载和空场的出现频率尚无实测，无法判定整局净收益。若目标场景主要是逐步增密，应优先在该输入上分别复测[当前层回退](optimization-data/revert-8cd6eb6e/a724abb3.diff)和[历史层回退](optimization-data/revert-8cd6eb6e/8cd6eb6e.diff)。

### 寻路、收包和披风

[25 Hz 合成测试](optimization-data/round8-runtime-cpu.csv)持续 1,800 秒。逐分钟对照[上一轮计数](optimization-data/round7-runtime-cpu.csv)，45,000 步、49,950 次寻路、45,330 次成功、137,213 个收包队列事件、30 次披风重置全部一致。后半段 RSS 为 2,716–2,744 KiB。38 步实际耗时超过 50 ms，其中 7 步的进程 CPU 也超过 50 ms。第 9,113 步实际耗时 270.579 ms，进程 CPU 106.953 ms，包含两版寻路和校验。

另做 10,000 组原版 A* 对照，8,939 次成功，返回值与全部 33 字节路径相同。自动行走 1,034 条路线，815 条成功，索引、长度、两个缓冲均一致。在实际塔一地形上用 ASan 和 UBSan 核对 2,560 次复活相关寻路，2,177 次成功，383 次失败时保留旧路径，601 次达到完整前缀长度。

[指定步复测](optimization-data/round8-revisit.csv)取每分钟实际耗时最大的一步，另加第 1、101、501 步作突发输入对照。每个目标从原始顺序推进到对应状态，测一次，再恢复随机数、收包队列、缓冲预留空间、地图墙体和披风状态，间隔 300 ms 重试 8 次。重新检查每条路径、包序和最终状态。分段时钟仅在诊断构建启用，收包段包含测试数据生成及检查。复测能还原逻辑输入，无法还原当时的调度、缓存和分配器状态。

30 个窗口目标共 270 次测量，整步 CPU 最高 9.789 ms，实际耗时最高 9.792 ms。第 9,113 步含 1 个路径请求和 4 个包，9 次整步 CPU 中位数为 0.277 ms，最大 0.725 ms。没有复现原始尖峰。窗口数据只保存最慢实际耗时的步号，不能据此断言 7 个 CPU 超限样本都已复测。

新增 `--timeline` 在计算分位数前把每一步的两种时钟按原序保存，窗口结束时写出。独立做了 125 秒验证，3,125 个[逐步样本](optimization-data/round8-timeline.csv)重算出的分位数、最慢步、峰值与超限数均和[三个窗口](optimization-data/round8-windows.csv)一致，含末尾 125 步的部分窗口。第 2,677、2,689、2,706、2,709 步同时出现实际耗时和 CPU 超过 50 ms。对这组输入[另测 36 次](optimization-data/round8-timeline-repeat.csv)，最大 CPU 时间 1.010 ms，实际耗时 1.015 ms，未再次超限。

### 战斗与复活

- [6,145 次本地战斗](optimization-data/round8-duel.csv)间隔 285 ms，历时 1,761.52 秒。链接 GameServer 目标文件，验证 E9 技能、地形、PvP、冷却、发包顺序、槽位重置和未骑乘技能 47。单次 CPU 最大 35.185 ms，无超过 40 ms 的事件。实际耗时有 4 次超过 50 ms。RSS 采样峰值 3,092 KiB。
- [12,300 次复活](optimization-data/round8-revival.csv)间隔 250 ms，历时 3,091.77 秒。检查 F3:04 处理、取消原自动行走、接受新路线、清理过期动作和短包。单次 CPU 最大 88.307 ms，4 次超过 40 ms。实际耗时有 4 次超过 50 ms，统计窗口没有给出两组超限事件的逐次对应关系。RSS 采样峰值 2,272 KiB，末值 2,260 KiB。

最后的本地联机逻辑回归通过背包原子更新与边缘格、1–14 步报文方向及终点、途中追击续报、受阻和离线处理、攻击前停步、复活动作清理、宽数值和同层回城。弓弩投射物的本地与远端武器、发光隔离合计 720 个用例通过。

## 画面与兼容性

[52 帧特效软件光栅图及绘制轨迹](optimization-data/round8-fx-ppm.csv)与原版逐字节一致，52 帧每帧变化像素为 0，4,679,148 B 轨迹包含负载和绘制顺序。场景归属另外核对 164 帧和 539,552 B。圣骑士测试覆盖 224 项物品的左右手、12 件武器与 13 面盾牌的组合，几何检查覆盖盾、枪和披风。未修改资源、分辨率、特效上限、动作速度或玩法。

最终原生版通过 ASan 和 UBSan 下的角色、归属、绘制派生状态和七池回放。七池回放包括 100 次满池切换、52 次历史边界、5 次中断及恢复和 154 步随机输入。Node 中另做 Wasm SIMD 角色和派生状态回放。环境中 LeakSanitizer 不能正常运行，本轮 ASan 测试使用 `ASAN_OPTIONS=detect_leaks=0`。RSS 平稳的区间不足以证明没有泄漏。本轮未测 GPU 或浏览器实机帧率，也未验证桌面整局画面和公网联机。

## 下一阶段优先级

1. 记录实际切图前后七个池的存活分布、首次扩容、释放和分配器等待。优先解释离散 3,585 槽、连续增密及重置的慢样本。继续保留原始画质、池容量和逐槽语义。
2. 在不同 CPU 上复查角色空场、小队和 400 人混合职业的采集及应用成本。结合多地图切换和骨骼工作线程等待检查长期峰值。保留单版本进程、同版本对照与双版本交错三种测法。
3. 使用新增的逐步计时定位实际耗时与 CPU 不一致的长帧，增加现场分配、工作线程和资源读取上下文。补测网络延迟、混合版本、真实联机切图和长时内存。B04、D03、E08 继续保留待验证状态。

## 提交索引

[从本轮起点到数据归档的提交记录](https://github.com/LeoSasion/MuLite/compare/aaf95aafa089ff8ae5ca87a2a8f185398a88826b...ed34b5a043fb9aec9092731a0e50cc65a2d4f6bf)包含下列 21 个提交。

| 类别 | 提交 |
| --- | --- |
| 姿态与装备 | `b13d7e43`、`cb26166e`、`20a52b95` |
| 特效扩容 | `a724abb3`、`8cd6eb6e` |
| 角色回放和计时 | `c8f78845`、`44de8e31` |
| 特效回放和内存测量 | `8ec641e3`、`30d69fc6`、`f012992d`、`2de5b9de`、`eeace826` |
| 分段慢步复测 | `57d718a7`、`a5eaf0af` |
| 原始数据和统计 | `983c6714`、`7925ac59`、`bb62cee3`、`04f98931`、`598d9fea`、`ed34b5a0` |
| 单项回退 | `db9aee0a` |

## 发布和回退

本轮仅改两份生成后的 C++ 源文件。五项生产提交各自同步 [frame.patch](../release/patches/client/game/frame.patch) 和 [manifest.json](../release/manifest.json)，更新文件长度、Git 对象 ID 和补丁 SHA-256。固定上游为 `2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06`。每次都用干净输入验证 27 份补丁的正向、反向及再次正向应用。最终另从干净检出重建，538 个目标与本地安装一致。发布校验覆盖 867 项资源、12,288,712 B，原生和 Web 源码清单共 516 项。

[五份单项回退](optimization-data/revert-8cd6eb6e/README.md)随 `db9aee0a` 提交。每份单独从 `8cd6eb6e` 撤回一项，保留其余四项，已分别复验补丁、重新编译并回放。多人并行时应先比较发布输入，避免将针对同一基准的多个差分连续叠加。

## 复测入口

在仓库根目录可直接运行[统计脚本](optimization-data/round8-summary.py)，无需编译客户端或重跑长测。

```bash
python3 -B docs/optimization-data/round8-summary.py
```

功能复测需按 [README](../README.md) 准备独立源码树及本地 GameServer。`ORIGINAL` 指向原版 `c3f370e2`，`BEFORE` 指向 `aaf95aaf`，`Mu-Linux` 为候选版。无需切换分支。以下命令是逐项选择的入口，输出 CSV 需使用新路径。本轮运行环境为 Linux x86-64、GCC 14.2.0、Node 24.24.0。复用了未变化的目标文件。测试降低了调度和 I/O 优先级，限制在一个逻辑核，长测间隔休眠。运行配对时可另加 `--reverse-link` 切换特效对象链接顺序。重新运行最终提交可复核机制与计数，临时淘汰的候选和当时主机负载不能由最终版复现。

```bash
python3 -B tests/check_release.py
(cd Mu-Linux/client && python3 -B tools/check_sources.py)
bash tests/test_observer.sh
bash tests/check_observer_viewport.sh
python3 -B tests/check_pathfinding.py
python3 -B tests/check_respawn_paths.py Mu-Linux --cycles 64 --sanitize
bash tests/check_paladin.sh
bash tests/test_online.sh
python3 -B tests/check_actor_interpolation.py Mu-Linux --before "$ORIGINAL" --sanitize
python3 -B tests/check_actor_interpolation.py Mu-Linux --before "$ORIGINAL" --wasm
python3 -B tests/check_render_owners.py Mu-Linux --before "$ORIGINAL" --sanitize
python3 -B tests/check_derived_state.py Mu-Linux --sanitize
python3 -B tests/check_actor_apply.py Mu-Linux --before "$BEFORE" --pairs 24 --seed 9551 --capture --median --interval-ms 6000
python3 -B tests/check_actor_apply.py Mu-Linux --before "$BEFORE" --pairs 12 --seed 9871 --capture --median --interval-ms 6000
python3 -B tests/check_fx.py --game Mu-Linux --sanitize --steps 154 --seed 92317 --interval-ms 790
python3 -B tests/check_fx_frames.py "$ORIGINAL" Mu-Linux
python3 -B tests/check_fx.py --before "$BEFORE" --cold 24 --seed 92750 --interval-ms 1520 --samples ring.csv
python3 -B tests/check_fx.py --before "$BEFORE" --cold 24 --scatter --seed 92750 --interval-ms 1520 --samples scatter.csv
python3 -B tests/check_fx.py --before "$BEFORE" --ramp 2 --seed 97901 --interval-ms 1200 --samples ramp.csv
python3 -B tests/check_fx.py --before "$BEFORE" --occupancy 1 --median --seed 98101
python3 -B tests/check_fx_storage.py Mu-Linux --seed 98421 --rounds 6 --interval-ms 940
python3 -B tests/check_fx_storage.py Mu-Linux --first-history --seed 9970 --rounds 16 --interval-ms 282
python3 -B tests/check_fx_storage.py Mu-Linux --reset-cost --seed 98421 --rounds 6 --interval-ms 495
```

Wasm 派生状态单独使用 Emscripten 编译并在 Node 中执行。以下 Bash 命令采用相同源码和编译选项，按本机环境设置好 `em++` 与 `node` 后即可运行。

```bash
src=Mu-Linux/client/src
out=$(mktemp -d)
EMCC_CORES=1 BINARYEN_CORES=1 em++ -std=c++17 -O2 -msimd128 -msse2 -UNDEBUG \
  -ffp-contract=off -fno-strict-aliasing -ffunction-sections -fdata-sections \
  -sNODERAWFS=1 -sENVIRONMENT=node -sINITIAL_MEMORY=268435456 -sSTACK_SIZE=2097152 \
  -sEXIT_RUNTIME=1 -Wl,--gc-sections -I"$src" tests/derived_state.cpp \
  "$src"/render/effects/Particle_Spawn.cpp \
  "$src"/game/frame/{RenderDerivedState,RenderFxSnapshots,RenderSnapshots}.cpp \
  "$src"/{render/ResourceTables,globals}.cpp -o "$out/derived.js" &&
node "$out/derived.js"
```

长测的等待时间计入实际经过时间，单步计时不包含主动休眠。仅在需要重新采样时逐项执行。慢步复测也可以单独指定少量步号，例如 `--revisit 1 101 501`。

```bash
python3 -B tests/check_soak.py Mu-Linux --seconds 1800 --profile-cpu > runtime.csv
python3 -B tests/check_soak.py Mu-Linux --seconds 125 --timeline timeline.csv > windows.csv
mapfile -t slow < <(awk -F, 'NR>1 && ($2>50000 || $3>50000) {print $1}' timeline.csv)
if (( ${#slow[@]} )); then
    python3 -B tests/check_soak.py Mu-Linux --revisit "${slow[@]}" > timeline-repeat.csv
fi
mapfile -t ticks < <(awk -F, 'NR>1 {print $17}' docs/optimization-data/round8-runtime-cpu.csv)
python3 -B tests/check_soak.py Mu-Linux --revisit 1 101 501 "${ticks[@]}" > revisit.csv
python3 -B tests/check_actor_interpolation.py Mu-Linux --before "$ORIGINAL" --soak 5166 --interval-ms 765 --samples actor.csv
python3 -B tests/check_fx.py --before "$BEFORE" --reverse-link --steps 3001 --seed 92317 --interval-ms 1020 --phases --samples fx.csv
MU_COMBAT_ROUNDS=6145 MU_COMBAT_INTERVAL_MS=285 bash tests/test_paladin_cast.sh
MU_COMBAT_ROUNDS=1230 MU_COMBAT_INTERVAL_MS=250 bash tests/check_revival.sh
```
