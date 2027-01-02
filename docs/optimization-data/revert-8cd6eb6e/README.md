# 第八轮五项 CPU 优化的单项回退

每份差分以 [8cd6eb6e 的发布输入](https://github.com/LeoSasion/MuLite/tree/8cd6eb6edf5cea655c2e44607d559f57518d381b/release) 为起点，撤销一项并保留其余四项。差分同时维护发布补丁、源码长度、Git 对象 ID 和补丁的 SHA-256。多项改动涉及相同函数及清单记录，不能逐份叠加。需要组合回退或发布树有后续修改时，应基于最新内容重新生成差分。

| 选择一份 | 应用后的行为 |
| --- | --- |
| [b13d7e43.diff](b13d7e43.diff) | 为前后两次姿态各自保存身份，保留装备帧读取和归属复用 |
| [cb26166e.diff](cb26166e.diff) | 在绘制前为每件装备重新读取现场姿态，保留精简轨迹和捕获时的归属复用 |
| [20a52b95.diff](20a52b95.diff) | 采集时为每个部件单独查找所属角色，保留绘制时的身份匹配 |
| [a724abb3.diff](a724abb3.diff) | 当前层恢复逐级扩容，历史层仍可跨级预留 |
| [8cd6eb6e.diff](8cd6eb6e.diff) | 历史层恢复逐级扩容，当前层仍可按连续存活槽预留 |

例如，要单独撤销历史层的预留，在干净工作区根目录执行以下命令。先比较发布输入，应用时保留内层补丁的空白前缀。

```bash
r=docs/optimization-data/revert-8cd6eb6e/8cd6eb6e.diff
git diff --exit-code 8cd6eb6e -- release/ &&
git apply --check "$r" &&
git apply --whitespace=nowarn "$r" &&
python3 -B tests/check_release.py
```

按[安装说明](../../../README.md)在独立目录重新生成客户端并复测。上述操作只改发布输入。若要撤销刚应用且尚未提交的差分，可先执行 `git apply -R --check "$r"`，检查通过后执行 `git apply -R --whitespace=nowarn "$r"`。

五份差分均单独验证了正向和反向应用。每次都从固定上游的原始文件出发，对 27 份发布补丁逐轮执行正向、反向、再次正向应用，核对 538 项长度和对象 ID。逐份重新编译后，185 次角色绘制和 539,552 字节归属记录均与原始基线一致。各版本七类特效均通过 100 次满池切换、52 次冷历史边界、5 次中断与恢复和 12 步随机回放。
