#!/usr/bin/env python3
"""Verify the V7.2 weapon cutoff and the item IDs used by both endpoints."""
from pathlib import Path
import re
import tomllib


def verify_items(root, cards=False):
    data = Path("server/MuServer/Data")
    items, weapons = set(), {}
    section = None
    for raw in (data / "Item/Item.txt").read_text("utf-8-sig").splitlines():
        line = raw.split("//")[0].strip()
        if not line or line == "end":
            continue
        if line.isdigit():
            section = int(line)
            continue
        parts = re.findall(r'"[^"]*"|\S+', line)
        key = section, int(parts[0])
        if key in items:
            raise ValueError(f"重复的物品编号 {key}")
        items.add(key)
        if section < 6 and key not in {(4, 7), (4, 15)}:
            weapons[key] = int(parts[9])
    if cards != ((14, 31) in items):
        raise ValueError("角色卡定义与服务端版本不符")
    if (len(items) != 234 + cards or len(weapons) != 28 or min(weapons.values()) != 56
            or weapons.get((0, 12)) != 56):
        raise ValueError("武器表或物品总数异常")
    if {(2, 8), (13, 400)} & items or not {(4, 7), (4, 15)} <= items:
        raise ValueError("特殊物品或弹药异常")
    for cfg in (data / "Items").glob("[0-9][0-9]-*.toml"):
        for idx in tomllib.loads(cfg.read_text("utf-8-sig")):
            if (int(cfg.name[:2]), int(idx)) not in items:
                raise ValueError(f"额外配置未找到物品 {cfg} [{idx}]")
    spawn = tomllib.loads((root / "Content/npc/spawn.toml").read_text("utf-8-sig"))
    for npc, settings in spawn["spawn"].items():
        for hand in ("left", "right"):
            if hand in settings and tuple(settings[hand]) not in items:
                raise ValueError(f"NPC {npc} 使用了已移除的物品")
    print(f"{len(items)} 项物品，28 件武器。弹药、NPC 手持和附加配置正常。")
