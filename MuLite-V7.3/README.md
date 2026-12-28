# MuLite V7.3 · 塔一游客版

[首次安装、编译和导出客户端](../README.md) ｜ [游客与存档](#游客与存档) ｜ [安全区与 NPC](#安全区与-npc) ｜ [测试](#测试)

## 从 V7.2 升级

本目录的补丁以 V7.2 为基线。使用 `tools/prepare.py --apply` 全新安装后无需再执行本节。**早期 V7.3 请在新目录重建**，当前安装程序遇到已安装的 V7.3 只校验，不会覆盖旧工作树。

先停服并备份工作树、配置和个人用户目录。保留 `client/tools/mulite-v7-player.json` 角色动作记录和仓库的 `tools/` 目录。从 MuLite 根目录执行以下命令，将 `GAME` 设置为现有 V7.2 工作树。

```bash
GAME="$PWD/Mu-Linux"
(
  set -eu
  PKG="$PWD/MuLite-V7.3"
  cd "$GAME"
  python3 "$PKG/install.py"
  python3 "$PKG/install.py" --apply
  python3 "$PKG/verify.py"
  git status --short
)
```

不带参数的安装命令只预检。加上 `--apply` 后，安装器应用源码补丁、移除 305 个客户端资源、迁移 11 张共用贴图，删除勇者大陆服务端地形和 26 个旧源码、配置及测试文件。完整删除清单在 [upgrade.json](upgrade.json)。待删除文件的长度或哈希不匹配时会停止，保留本地改动。安装中校验失败会尝试回滚，如遇冲突，请保留 `.mulite73-*` 恢复目录。

本版使用协议 17，请[配套构建双端](../README.md#构建游戏服)。升级不导入原有账号库，不会为旧角色创建游客。若有启动器或资源同步服务，请一并更新资源清单。

## 游客与存档

| 场景 | 行为 |
|---|---|
| 第一次进入 | 原生客户端按游戏服地址和端口生成 16 字节随机凭证，存入用户目录下的 `guest-*.bin`。服务端分配显示名和职业。 |
| 退出或确认断线 | GameServer 缓存角色、装备、背包、金币、属性和技能。每次离线重新计算 24 小时，持续在线不受此限制。 |
| 离线未满 24 小时 | 带原凭证连回同一 GameServer 进程，恢复角色并回到安全区。同一凭证只允许一个在线会话。 |
| 离线满 24 小时 | 角色过期。服务端每分钟清理一次，重连时立即检查。即使凭证文件仍在，也会分配新角色。 |
| 游戏服重启或凭证丢失 | 无法恢复原角色。不同游戏服之间不共享缓存。 |
| 缓存已满 | 在线与离线角色合计上限为 10,000。满额时拒绝新凭证，保留未过期角色。 |

请像保管密码一样保管本机凭证。共用电脑时请分开使用系统用户目录。默认目录通常为 `User/`，设置 `MU_CLIENT_ROOT` 时遵循客户端的用户目录规则。显示名、IP、机器码或 MAC 均不能单独恢复角色。加密通道、版本检查、设备黑名单和 MU-Guard 检查仍保留。游客缓存不包含仓库、战盟等依赖持久化服务的数据。

## 安全区与 NPC

失落之塔一层为地图 4，出生坐标为 (205, 75)。死亡复活、回城卷轴和地图回城使用 42 号门。安全区有 294 个可通行格。保留 30 类 NPC 定义，目前只放置了药水商人 Amy，坐标为 (207, 75)。

在游戏工作树根目录运行 `python3 server/tools/check-npcs.py --candidates 8` 可查看备选位置。脚本检查相邻八格，并避开已放置的 NPC、传送门、阻挡格和擂台。

## 测试

在已应用补丁的游戏工作树根目录执行。凭证测试使用临时目录，服务端测试用模拟时间检查离线过期。

```bash
(
  set -eu
  tmp=$(mktemp -d)
  trap 'rm -f "$tmp/maps" && rmdir "$tmp"' EXIT
  python3 client/tools/mulite_maps.py
  bash client/tests/test-lite-guest.sh
  c++ -std=c++17 -Iclient/src client/tests/LiteMaps.cpp -o "$tmp/maps"
  "$tmp/maps"
  bash server/tests/test-lite-maps.sh
  bash server/tests/test-lite-pvp.sh
)
```

实际部署后，用两个独立用户目录进入同一游戏服，检查出生点、退出再入、装备恢复、安全区保护和区外 PK。
