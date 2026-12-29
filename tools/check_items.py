#!/usr/bin/env python3
"""Check the guest edition's item catalog and runtime dependencies."""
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
    if (len(items) != 223 + cards or len(weapons) != 28 or min(weapons.values()) != 56
            or weapons.get((0, 12)) != 56):
        raise ValueError("武器表或物品总数异常")
    retired = {(2, 8), (13, 400)} | {(13, i) for i in range(16, 20)}
    retired.update((14, i) for i in (17, 18, 19, 23, 24, 25, 26))
    if retired & items or not {(4, 7), (4, 15)} <= items:
        raise ValueError("特殊物品或弹药异常")
    for cfg in (data / "Items").glob("[0-9][0-9]-*.toml"):
        for idx in tomllib.loads(cfg.read_text("utf-8-sig")):
            if (int(cfg.name[:2]), int(idx)) not in items:
                raise ValueError(f"额外配置未找到物品 {cfg} [{idx}]")
    if cards:
        folder = root / "Content/item/14-potions/031"
        for name in ("RoleCard.bmd", "Ktext.OZJ"):
            if not (folder / name).is_file():
                raise ValueError(f"角色卡缺少资源 {name}")
    recipes = tomllib.loads((data / "ChaosMix/Recipes.toml").read_text("utf-8-sig"))
    for recipe in recipes["recipe"]:
        for entry in [*recipe.get("ingredients", []), recipe.get("result", {})]:
            if "item" in entry and tuple(entry["item"]) not in items:
                raise ValueError(f"配方 {recipe['id']} 引用了已移除的物品 {entry['item']}")
    spawn = tomllib.loads((root / "Content/npc/spawn.toml").read_text("utf-8-sig"))
    for npc, settings in spawn["spawn"].items():
        for hand in ("left", "right"):
            if hand in settings and tuple(settings[hand]) not in items:
                raise ValueError(f"NPC {npc} 使用了已移除的物品")
    print(f"{len(items)} 项物品，28 件武器。弹药、NPC 手持和附加配置正常。")
