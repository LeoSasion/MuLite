# 第六轮单项回退

以下差分以 [f53d26a7 的 release 目录](https://github.com/LeoSasion/MuLite/tree/f53d26a75269c358778b642d643c012bd3770c86/release) 为起点。每份只撤回一项生产改动，保留其他七项及测试。差分同时更新发布补丁、源文件长度、Git 对象 ID 和补丁 SHA-256。七项涉及同一份 ObjectPose.cpp，撤回多项或目标发布树变化后需重新生成差分。

| 选择一份 | 撤回后的变化 |
| --- | --- |
| [65d19867.diff](65d19867.diff) | 按角色复制完整 OBJECT，继续使用单份 BMD |
| [719bdbc9.diff](719bdbc9.diff) | 重新保留输入 BMD 副本 |
| [c9acf717.diff](c9acf717.diff) | 每个角色单独校验父骨拓扑 |
| [0700555a.diff](0700555a.diff) | 估算阶段遍历所有角色槽 |
| [63206939.diff](63206939.diff) | 恢复旧的计数器回绕行为。模拟回绕的候选端断言预计失败 |
| [5ea1c75f.diff](5ea1c75f.diff) | 特效历史层从首个幸存槽开始逐级申请 |
| [2b167e95.diff](2b167e95.diff) | 每个角色固定保留 200 根骨骼的矩阵和四元数 |
| [f53d26a7.diff](f53d26a7.diff) | 还原每个角色的网格引用骨骼标记副本 |

例如，只撤回按骨数分配时，在仓库根目录执行以下命令。保留内层补丁的空格前缀。

```bash
r=docs/optimization-data/revert-f53d26a7/2b167e95.diff
git diff --exit-code f53d26a7 -- release/ &&
git apply --check "$r" &&
git apply --whitespace=nowarn "$r" &&
python3 -B tests/check_release.py
```

命令只更改发布输入。按[安装说明](../../../README.md)在独立目录重建，随后运行对应的角色或特效回放。若差分尚未提交且相关文件没有其他修改，可用 `git apply -R --check "$r" && git apply -R --whitespace=nowarn "$r"` 还原。

八份差分均在独立临时树中核验。每次从固定上游重新应用全部 27 份补丁、反向应用、再次正向应用，逐一比对 537 个目标。七份角色回退分别编译并对照常规批次与全模型轨迹。人工回绕单独测试，只在保留修复时要求通过。特效回退按文件逐字节核对本轮起点。
