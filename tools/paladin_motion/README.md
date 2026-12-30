# 圣骑士单手剑盾 V7 · B 版身材

沿用 V6 的 46 段动作和 MU 的 60 个骨槽。可选的 B 版文件单独给出 18 个关节的父级偏移与局部缩放。客户端在计算关节世界位置前替换骨长，算完子骨位置后再调整对应网格的尺寸。武器和盾的挂点沿用原编号。这样可以复用原装备与动作，不必再分发一套 46 段的动画数据。

## 安装与回退

使用 `feature/paladin` 的 V7 客户端。将两个目录放到运行目录的 `Packs` 下并重启。

- `PaladinSword/player/paladin-sword.bin` 为 V6 的原文件，577,858 字节。
- `PaladinBodyB/player/paladin-rig.bin` 为 B 版 PRG1 配置，440 字节。只在剑盾姿态生效时使用，缺失或格式异常时保留默认骨架。移走 `PaladinBodyB` 并重启即可单独还原身材。

仅对徒步、未变身、右手单手剑、左手盾的圣骑士启用。原剑士、其他武器、坐骑和服务器技能判定保持原样。动作触发条件见下方 V6 表格。未接入实战的动作仍只由本地审阅脚本触发。

## 重建与单机审阅

从仓库根目录运行下列命令。V6 动作资源的重建步骤在下方单列。身材配置与走位脚本仅需 Python 标准库。

```bash
python3 -B tools/paladin_motion/rig_b.py
python3 -B tools/paladin_motion/review.py
(cd tools/paladin_motion && sha256sum -c v7.sha256)
```

`pack/review/demo.inc` 是失落之塔的 25 Hz 测试序列，`timeline.json` 记录 12 个章节、跳跃和闪避。它们仅用于本地开发构建，无需装入运行目录。在 `MU_BENCHMARK` 下的离线测试场景中，创建无防具、持单手剑与盾的圣骑士，角色缩放 0.90。每次模拟更新前先应用这一帧，再由客户端更新人物和镜头。预热 6 帧，预热期间重复首帧。完整序列共 1,747 帧。

```cpp
struct Step { int id; float phase, lift, x, y, yaw; };
static const Step steps[] = {
#include "demo.inc"
};
// h 是离线测试角色，tick 是有效的序列下标。
const Step& r = steps[tick];
auto& o = h->Object;
PaladinSword::preview = {r.id, r.phase, 0.f};
o.Angle[2] = std::fmod(r.yaw, 360.f);
o.Position[0] = r.x;
o.Position[1] = r.y;
o.Position[2] = RequestTerrainHeight(r.x, r.y) + o.Scale*r.lift;
h->PositionX = h->TargetX = int(r.x/100);
h->PositionY = h->TargetY = int(r.y/100);
if (PaladinSword::locomotion(r.id)) {
    h->Run = r.id < 31 ? 0 : 40;
    SetPlayerWalk(h);
} else {
    SetPlayerStop(h);
}
```

高度只写入世界坐标一次，默认镜头自然跟随。审阅结束后清空 `PaladinSword::preview`。正常客户端不执行这条线路。步态混合以实际位移和方向驱动。跑动起跳时，下肢沿用最后一步，上身提前转入起跳动作。蹬地后再将腿部混回腾空姿势。普通侧跑用 3.10 的速度参与混合，随后提速至 4.45 展示大跨步。

| 参数 | 数值 | 用途 |
| --- | --- | --- |
| 步行 | 1.68 | 剑盾动作定义的标称速度 |
| 跑步、疾跑 | 4.45、7.69 | 移动控制器的两档速度，单位为源单位每秒 |
| 普通跳、长跳 | 0.88 秒、1.26 秒 | 同一控制器的腾空时间，按比例 u 取高度 7.2u(1−u)，峰值 1.8 |
| 闪避 | 11 × 0.38 秒 | 每方向 4.18 个源单位，末帧只累加剩余时间 |
| 受击 | 0.36 秒、初速 5.1 | 采用受击配置，回退衰减按本地测试线路设置 |

移动与跳跃取自所提供的 Morrow 场景控制参数，另一份脚本用于核对平滑插值与受击参数。每源单位对应 114.195 个模型单位，再乘角色缩放。起步加速、落地减速、技能推进、混合与剪辑时机为本次离线测试设置。走位、空中变招与攻击顺序不代表联网输入或伤害逻辑。侧向步态参与混合，攻击选取部分片段衔接，录像没有逐一播放每段动画的所有关键帧。

# 圣骑士单手剑盾 V6

当前改动仅作用于徒步、未变身、右手单手剑、左手盾的圣骑士。使用 `feature/paladin` 分支重新编译，解压独立包，将 `Packs/PaladinSword` 放入 PC 客户端运行目录，与已有的 `Packs/PaladinMotion` 并列。重启生效。移走 `PaladinSword` 并重启即可回退。旧包可保留，供其他武器和未覆盖动作使用。原剑士、双手剑、坐骑、矛及服务端技能判定沿用此前逻辑。

## 动作覆盖

独立文件 `player/paladin-sword.bin` 为 577,858 字节。PLS1 采用小端整数、24 条局部旋转、根高度与横向、纵向重心偏移。整套加载，验证槽位、轨道次序、完整性和四元数长度后才启用。未装或文件无效时回退到已有动作。V4 的 PLM1 文件和校验值保持不变。

| PLS1 槽位 | 内容 | 连接方式 |
| --- | --- | --- |
| 1、23–41 | 待机、八向走跑、左右大跨步和疾跑 | 由实际移动速度、方向和转身角速度驱动 |
| 7、43、20、17 | 举盾、放盾、盾击、冲锋收尾 | 接现有圣骑士技能时钟，冲锋移动阶段使用步态混合 |
| 44、45、15、16、19、21 | 两段斩击、三连击、空中连段、D 和 B | 现有普攻和部分技能按 MU 动作进度取样，个别槽位只用其中一段 |
| 4、6 | 受击和倒地 | 对应 130、131 |
| 0、2、3、5、8–14、18、22、42 | 重受击、起跳与空中动作、弹反、闪避、后翻滚、L 和 G、落地 | 可由离线审阅入口点播，尚无独立实战输入 |

完整审阅录像采用单机客户端失落之塔、默认摄像机、无防具及单手剑盾。开头走跑由原客户端驱动。后续用固定 25 Hz 的离线脚本给出位置、朝向、片段和时刻。开发构建可通过 `MU_BENCHMARK` 下的 `PaladinSword::preview` 输入本机角色的 `{id, phase, lift}`，清空后回到正常动作。非负 phase 在指定动作中取样，负值对地面动作启用步态混合。lift 仅供离线审阅模拟跳跃高度。录制不涉及服务端战斗、额外伤害或技能解锁。

## 移动与落脚

`gait.py` 使用剑盾动作定义中的单周期时间、标称速度和分方向落脚相位。离线将触地点对齐后再重采样，游戏运行时全方向共享步态相位。MuLite 的 60 槽骨架保留骨长。双腿依据支撑脚、脚跟及前脚掌支点求解屈膝，混合后再检查鞋底高度，避免两姿势中间帧穿地。使用的是基础鞋底近似，特殊鞋型和斜坡仍需单独验收。

根据用户提供的步态控制脚本实现了相邻方向混合、步幅加权、速度驱动的走跑及疾跑切换、转身踏步和迎向转身速度限制。按 25 Hz 计算，单位换算采用 1 米约为 114.195 个未缩放 MU 模型单位。对未附带的数学辅助函数按调用方式采用平滑阶跃和指数跟随。行走的世界位移由 MU 控制，动作包仅改变姿势。V6 录像后半段的位移、跳跃弧线和部分动作间的过渡时长为当时的本地调试值。V7 的跳跃轨迹见上方参数表。

## 从授权源文件复现

使用下方 V4 环境及 `DUSKWARD_ZIP`，在仓库根目录运行。脚本读取本地数据文件，不执行任何上传的 JS。测量工具额外要求已准备好的客户端资源。

```bash
python3 -B tools/paladin_motion/gait.py
(cd tools/paladin_motion && sha256sum -c v6.sha256)
python3 -B tools/paladin_motion/compare_rigs.py
bash tests/paladin_motion/run.sh tools/paladin_motion/pack/Packs/PaladinMotion/player/paladin-motion.bin Mu-Linux tools/paladin_motion/pack/Packs/PaladinSword/player/paladin-sword.bin
```

# 圣骑士动作 V4 恢复说明

这是重做五件防具前的步战动作基线。客户端提交 `73abf94` 继承 `68cf84c` 的单片软披风，基础版本为 MuLite 8.9.0 的 `c3f370e`。后续动作、技能和模型统一在 `feature/paladin` 上迭代。可用本次提交中的映射和校验值回放对比。

## 直接恢复上一版

用本分支的客户端代码按根目录说明编译、导出并校验基础资源。将单独保存的 `MuLite-Paladin-Motion-V4.zip` 根目录中的 `Packs/PaladinMotion` 放入 PC 运行目录的 `Packs` 下，重启生效。运行目录的 `Content` 和 `Packs` 同级。这个分支已包含客户端补丁，无需再应用 ZIP 中的补丁。移走动作包并重启即可恢复未装包的动作。

## 双手剑持姿

更新分支后重新编译客户端，继续使用同一个 V4 包。圣骑士徒步使用双手剑时，客户端会在待机、行走、奔跑的右臂与剑柄挂点上叠加低位持剑姿势。左臂、普攻和技能保留已有动作。武器类别和双手标记取自游戏装备数据。单手剑、其他武器和未安装动作包的角色沿用原逻辑。

在失落之塔用黑龙王五件、Dark Breaker 和盾检查转向、走跑、停步、三段攻击与格挡。用无防具、Knight Blade 和盾复查单手动作。需要复现调整前的客户端时，选择提交 `142e928`。

## 从授权素材重建

仓库保存转换代码、映射、测量结果和校验值。原始素材、成品动作与贴图单独保管。使用自己获准使用的源 ZIP，无需解压。复现环境为 Linux x86-64、Python 3.12、NumPy 2.3.5、SciPy 1.17.0、C++17。以下命令从仓库根目录执行，替换输入路径即可。脚本会重新生成本工具目录下的 `pack/` 中的动作文件和 `mapping.json`，不会写入运行目录。

```bash
set -eu
export DUSKWARD_ZIP=/path/to/Duskward-SwordShield-Character.zip
export OPENBLAS_NUM_THREADS=1
python3 -m venv work/motion-env
. work/motion-env/bin/activate
python3 -m pip install -r tools/paladin_motion/requirements.txt
python3 -B tools/paladin_motion/validate_source.py
python3 -B tools/paladin_motion/bake.py
(
  cd tools/paladin_motion
  cmp mapping-v4.json mapping.json
  sha256sum -c v4.sha256
)
bash tests/paladin_motion/run.sh tools/paladin_motion/pack/Packs/PaladinMotion/player/paladin-motion.bin
```

初次检出时测试会校验格式、引用及插值。运行根目录的 `tools/prepare.py` 生成 Mu-Linux 后，测试还会检查实际的客户端姿态采样器。若已整合在其他目录，将其路径作为测试脚本的第二个参数。

## 建模对照

- `source.py` 读取本地动作数据，恢复骨骼关节中心与持握方向。`validate_source.py` 核对 46 段源动作、2,343 个姿态以及 8 段精细装备轨迹。
- `bake.py` 保存骨骼对应、剪辑时刻、循环衔接、根高度校正、前臂盾面朝向以及长枪俯角约束。客户端继续使用 MU 的 60 个骨槽，动作包覆盖其中 24 条局部旋转轨道及根高度。水平位移由游戏控制。
- `mapping-v4.json` 记录所选的 17 个源片段和 45 个入口，其中 42 个是 BMD 动作槽，201 至 203 对应三种盾技。最终文件 `paladin-motion.bin` 为 181,390 字节。校验值对应保存时的源数据及上述环境。
- [骨架测量](measurements.md)记录长度与肩宽的差别。更换模型时重点检查右手武器挂点 33、左前臂 36、后颈 19 及左右脚踝 5 和 12。若修改靴底形状或长枪尺寸，重新评估 `finish()` 的接地和枪尖高度。该基线不包含五件防具模型。
