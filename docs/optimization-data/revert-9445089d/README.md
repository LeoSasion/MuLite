# 第七轮九项 CPU 改动的单项回退

每份差分都从 [9445089d 的发布输入](https://github.com/LeoSasion/MuLite/tree/9445089d1c50949e39861ccb6b1c19547536a5a8/release) 出发，撤回一项并保留其余八项。差分同步更新补丁、源文件长度、Git 对象 ID 和补丁 SHA-256。部分提交修改了相同函数，不能把这里的差分依次叠加。多个改动一起回退、或后续提交已改动同一发布树时，需按新的内容重算。

| 选择一份 | 应用后的行为 |
| --- | --- |
| [9f8bbaad.diff](9f8bbaad.diff) | 恢复在取姿态时才排除空角色和地面物品 |
| [0b7a8c1a.diff](0b7a8c1a.diff) | 各部件独立读取角色归属与连续性，继续使用精简的动画帧计算 |
| [8da19ced.diff](8da19ced.diff) | 为部件计算完整插值姿态，保留共享归属判断 |
| [8d539309.diff](8d539309.diff) | 每个临时记录分别保存偏移，保留复用时的循环查找 |
| [f10cfee9.diff](f10cfee9.diff) | 从两份完整的 Effects 结构取字段，保留后续线性分量和视图改动 |
| [05baf156.diff](05baf156.diff) | 恢复原有的关节、粒子和拖尾分量运算 |
| [7bf8f3f8.diff](7bf8f3f8.diff) | 恢复特效读取时的重复视图解析 |
| [ca730768.diff](ca730768.diff) | 恢复标量四元数判断，并移除仅调用已撤回内部函数的两份专项测试文件 |
| [9445089d.diff](9445089d.diff) | 对已保存槽位执行全表失效检查，保持紧凑记录布局 |

例如，要撤回最后一项，在仓库根目录执行以下命令。先检查发布输入与基准树相同，保留嵌套补丁中的空白行前缀。

```bash
r=docs/optimization-data/revert-9445089d/9445089d.diff
git diff --exit-code 9445089d -- release/ &&
git apply --check "$r" &&
git apply --whitespace=nowarn "$r" &&
python3 -B tests/check_release.py
```

按[安装说明](../../../README.md)在独立目录重新构建，然后按[第七轮复测说明](../../OPTIMIZATION-ROUND-7.md)运行相关测试。此操作不会自动改写已安装的客户端。若只想撤销刚刚应用且尚未提交的差分，可先用 `git apply -R --check "$r"` 核实，再执行 `git apply -R --whitespace=nowarn "$r"`。

各份差分都分别验证了正向和反向应用。固定上游的 27 份发布补丁分别按正向、反向、再次正向应用，逐项核对 538 个文件的长度和对象 ID。八份帧逻辑回退还分别编译并检查角色、装备、物品和绘制状态。四元数回退另行对照了 318 个模型的完整姿态轨迹。
