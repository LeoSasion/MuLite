# 第九轮 CPU 改动的单项回退

每份差分都从 [68d09ab8 的发布输入](https://github.com/LeoSasion/MuLite/tree/68d09ab80da43be386d544c254b2d351c9676030/release) 撤回一项，同时保留其余三项。两次特效改动使用了同一个源码文件。撤回身份核对时专门保留了后加的分段存储。

| 差分 | 恢复的行为 | 单独还原后的检查 |
| --- | --- | --- |
| [e1386af5.diff](e1386af5.diff) | 主线程逐骨回读矩阵及四元数 | 318 个模型和原版 30,418,357 字节记录 |
| [0234039e.diff](0234039e.diff) | 对象失效时从上次命中的位置继续查找 | 52 帧软件画面及 4,679,148 字节特效轨迹 |
| [a6a373bf.diff](a6a373bf.diff) | 构造完整的现场身份后再核对 | 同上 |
| [68d09ab8.diff](68d09ab8.diff) | 恢复连续缓冲及第八轮的容量预留 | 同上 |

在干净的仓库根目录操作。例如，单独恢复原先的特效缓冲可执行以下命令。差分内容包含嵌套补丁，须保留上下文行前缀。

```bash
r=docs/optimization-data/revert-68d09ab8/68d09ab8.diff
git diff --exit-code 68d09ab8 -- release/ &&
git apply --check "$r" &&
git apply --whitespace=nowarn "$r" &&
python3 -B tests/check_release.py
```

需要撤销这次操作时，先检查工作区是否有其他改动，再对同一份差分执行 `git apply -R --check "$r"` 和 `git apply -R --whitespace=nowarn "$r"`。差分只更新发布输入。按[工程文档](../../ENGINEERING.md)重新生成客户端并复测。后续提交若改动了发布树，先按目标版本重新生成差分，不要连续套用多份。

每份均已独立验证外层差分正反向应用、内层补丁从固定上游应用、撤销、重新应用及清单指纹。上表为针对各自还原源码重新编译后的原生 CPU 结果。
