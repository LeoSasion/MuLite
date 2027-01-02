# 第十轮单项回退

这四个差异文件均以 `52f3b041` 的发布树为起点。每个文件只撤销表中对应的一项，保留其余三项。每份差异文件同步更新目标文件的长度、Git blob ID、发布补丁内容和补丁 SHA-256。请一次选择一个文件。

| 文件 | 撤销的改动 |
| --- | --- |
| `eaabda9c.diff` | 粒子槽到渲染状态保存块的直接索引 |
| `0cc3d423.diff` | 初始捕获的重复嵌套计时消除 |
| `3ef54b57.diff` | 原生端固定长度恢复 |
| `52f3b041.diff` | 粒子旋转矩阵复用 |

先确认当前树的 `release/` 与 `52f3b041` 相同，并检查工作区没有其他待保留的发布改动。以下命令以只撤销直接索引为例。

```bash
git diff --exit-code 52f3b041 -- release/
p=docs/optimization-data/revert-52f3b041/eaabda9c.diff
git apply --check --whitespace=nowarn "$p"
git apply --whitespace=nowarn "$p"
python3 -B tests/check_release.py
```

按仓库的安装流程在独立目录从固定上游重新生成测试树。回退补丁只改变发布输入，已有安装目录不会自动更新。若要在同一未提交的发布树上恢复此项，可用 `git apply -R --whitespace=nowarn "$p"`。发布输入有后续变化或要同时撤回多个提交时，应根据新的源文件重新生成差异与清单。不要依次叠加这四个差异文件。

验证时逐项运行发布检查，取上游 `2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06` 的原始 Git 对象，应用、反向应用并再次应用全部 27 个补丁，逐项核对 538 个目标。前三项的单独回退版本另测了软件图像、对象恢复、Wasm 和 ASan/UBSan。第四项的回退结果与第九轮的 `Particle_Move.cpp` 完全相同。
