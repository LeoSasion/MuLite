# 第十一轮单项回退

六份文件各自基于 `4f8a8539` 的发布树，任选一份可撤销一项并保留另外五项。每份文件都包含补丁、目标长度、Git 对象 ID 和补丁 SHA-256 的对应变化。对同一文件的先后修改做了独立拆分。

| 文件 | 撤销内容 |
| --- | --- |
| [f739b0e8.diff](f739b0e8.diff) | 恢复披风弹簧原排列与固定边，保留按行限位 |
| [7af04b72.diff](7af04b72.diff) | 恢复按节点计算限位，保留依赖排序 |
| [37f3a7f2.diff](37f3a7f2.diff) | 恢复满池分配尝试，仍省去无用偏移 |
| [c1af9ef3.diff](c1af9ef3.diff) | 恢复偏移计算，仍跳过耗尽后的分配 |
| [64a417fb.diff](64a417fb.diff) | 恢复完整粒子扫描，保留火花位移复用 |
| [4f8a8539.diff](4f8a8539.diff) | 恢复只缓存矩阵，保留扫描边界 |

先核对 `release/` 与起点一致，再按所需项目选择对应文件。以下命令以单独撤销扫描边界为例。

```bash
git diff --exit-code 4f8a8539 -- release/
p=docs/optimization-data/revert-4f8a8539/64a417fb.diff
git apply --check --whitespace=nowarn "$p"
git apply --whitespace=nowarn "$p"
python3 -B tests/check_release.py
```

按仓库安装流程从固定上游生成独立测试目录。现有安装树不会因修改发布输入而自动改变。若需取消这次回退，先确认没有后续改动，再用 `git apply -R --check --whitespace=nowarn "$p"` 检查，并用 `git apply -R --whitespace=nowarn "$p"` 恢复。

每份差异均在隔离目录检查过正反应用、发布清单及固定上游的 538 个目标文件。六份差异会修改相同的补丁摘要，不能直接叠加。需要组合回退时，应从仍要保留的源码变更重新生成发布输入。
