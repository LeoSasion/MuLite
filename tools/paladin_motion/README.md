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
