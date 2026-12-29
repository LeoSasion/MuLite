#!/usr/bin/env python3
"""Check the guest edition's item catalog and runtime dependencies."""
from pathlib import Path
import re
import tomllib


def verify_routes(content):
    """Check all three base-content lookup tables without optional user packs."""
    routes = tomllib.loads((content / "alias.toml").read_text("utf-8-sig"))
    if set(routes) != {"alias", "folders", "shared"}:
        raise ValueError("资源路径表分组异常")
    for section, entries in routes.items():
        if not entries or len(set(map(str.casefold, entries))) != len(entries):
            raise ValueError(f"资源路径表 {section} 为空或存在同名条目")
        for path in (*entries, *entries.values()):
            if (not isinstance(path, str) or ":" in path or "\\" in path
                    or any(p in ("", ".", "..") for p in path.split("/"))):
                raise ValueError(f"资源路径异常 {path!r}")
    for key, target in routes["alias"].items():
        if not (content / target).exists():
            raise ValueError(f"资源别名 {key} 缺少目标 {target}")
    virtual = set()
    for key, target in routes["shared"].items():
        parent = key.rpartition("/")[0]
        if parent not in routes["folders"] or not (content / target).is_file() or (content / key).exists():
            raise ValueError(f"共享资源未注册、缺少目标或存在重复文件 {key} → {target}")
        virtual.add(parent)
    # A shared-only directory need not exist in the exported tree.
    for folder in routes["folders"]:
        if folder not in virtual and not any(p.is_file() and p.suffix.lower() != ".toml"
                                             for p in (content / folder).glob("*")):
            raise ValueError(f"资源目录没有实体或共享文件 {folder}")


def verify_items(root, data):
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
    if (14, 31) not in items:
        raise ValueError("角色卡定义与服务端版本不符")
    if (len(items) != 224 or len(weapons) != 28 or min(weapons.values()) != 56
            or weapons.get((0, 12)) != 56):
        raise ValueError("武器表或物品总数异常")
    retired = {(2, 8), (13, 400)} | {(13, i) for i in range(16, 20)}
    retired.update((14, i) for i in (17, 18, 19, 23, 24, 25, 26))
    if retired & items or not {(4, 7), (4, 15)} <= items:
        raise ValueError("特殊物品或弹药异常")
    configs = sorted((data / "Item/Extras").glob("[0-9][0-9]-*.toml"))
    if [int(cfg.name[:2]) for cfg in configs] != [0, *range(2, 15)]:
        raise ValueError("物品附加配置缺失或分组重复")
    for cfg in configs:
        for idx in tomllib.loads(cfg.read_text("utf-8-sig")):
            if (int(cfg.name[:2]), int(idx)) not in items:
                raise ValueError(f"额外配置未找到物品 {cfg} [{idx}]")
    content = root / "Content"
    verify_routes(content)
    for name in ("item/14-potions/031/RoleCard.bmd", "item/14-potions/031/Ktext.OZJ",
                 "item/13-helpers/003/Reddragont.ozj", "item/14-potions/021/EventBloodCastle03.bmd",
                 "item/14-potions/021/stone02.OZJ", "set/18-GrandSoul/lower_14m.OZT"):
        if not (content / name).is_file():
            raise ValueError(f"缺少角色卡或共享资源 {name}")
    for folder in ("item/unused", "player/unused", "item/_sueltos", "effect/model/_texturas"):
        if (content / folder).exists():
            raise ValueError(f"不应依赖旧资源目录 {folder}")
    for name in ("Items", "Npc/Models.txt", "Terrain/LostTower1.lt1", "Custom/Encoder/MapFog.txt",
                 "ChaosMix", "Shop", "ShopManager.txt", "EventItemBag", "EventItemBagManager.txt", "Move/Move.txt",
                 "Item/ItemOptionRate.txt", "Util/GameMaster.txt", "Text/Reference/Eng/GlobalText.txt"):
        if (data / name).exists():
            raise ValueError(f"旧系统仍在安装目录中 {name}")
    # The command index follows file order. Reject obsolete GM and price columns.
    commands = [line.split("//")[0].split() for line in
                (data / "Command.txt").read_text("utf-8-sig").splitlines()]
    commands = [row for row in commands if row and row != ["end"]]
    names = ["move", "post", "str", "agi", "vit", "ene", "pkclear", "onlines", "re"]
    if ([row[0] for row in commands] != [f'"/{name}"' for name in names]
            or any(len(row) != 3 or row[1] not in ("0", "1") or not row[2].isdigit() for row in commands)):
        raise ValueError("Command.txt 的命令顺序或字段错误")
    for line in (data / "Item/ItemMove.txt").read_text("utf-8-sig").splitlines():
        rule = line.split("//")[0].strip()
        if rule and rule != "end" and not re.fullmatch(r"[0-9]+,[0-9]+\s+[01]", rule):
            raise ValueError(f"丢弃权限只接受物品编号和开关 {rule}")
    audio = content / "audio/sound"
    sounds = tomllib.loads((audio / "sounds.toml").read_text("utf-8-sig"))["sound"]
    clips = set()
    for path in audio.rglob("*"):
        if not path.is_file() or path.suffix == ".toml":
            continue
        magic = {".wav": b"RIFF", ".flac": b"fLaC"}.get(path.suffix)
        with path.open("rb") as stream:
            if not magic or stream.read(4) != magic or path.name in clips:
                raise ValueError(f"音效文件格式或名称异常 {path.name}")
        clips.add(path.name)
    mapped = {row[0] for row in sounds.values()}
    if len(sounds) != 53 or any(not 0 <= int(k) < 420 or not 1 <= row[1] <= 4
                                for k, row in sounds.items()):
        raise ValueError("音效槽位或声道配置异常")
    if clips != mapped:
        raise ValueError(f"音效清单与文件不一致 {sorted(clips ^ mapped)}")
    textures = tomllib.loads((content / "interface/textures.toml").read_text("utf-8-sig"))
    if (textures["basic"]["250"][0] != "Interface/Guild.jpg" or
            not (content / "ui/interface/Guild.ozj").is_file()):
        raise ValueError("缺少预留按钮按下时的贴图")
    gem = audio / "effect/eGem.wav"
    if sounds.get("49") != ["eGem.wav", 1] or not gem.is_file() or gem.read_bytes()[:4] != b"RIFF":
        raise ValueError("缺少宝石音效 eGem.wav 或 49 号映射")
    retired = {"pDropMoney.wav", "eFirecracker1.wav", "eFirecracker2.wav", "eMedal.wav",
               "mBone1.WAV", "mBone2.wav", "eBreak.wav", "ePhoenixExp.wav"}
    if ({"31", "48", "68", "69", "70", "73", "93", "94"} & sounds.keys()
            or {Path(x).stem for x in retired} & {Path(x).stem for x in clips}):
        raise ValueError("退役音效仍在发布目录")
    spawn = tomllib.loads((root / "Content/npc/spawn.toml").read_text("utf-8-sig"))
    expected = {"240": (346, "Storage"), "251": (338, "Smith")}
    if set(spawn["spawn"]) != set(expected):
        raise ValueError("塔一只允许塞弗特和汉斯")
    for npc, (model, file) in expected.items():
        row = spawn["spawn"][npc]
        if (row["model"], row["file"]) != (model, file):
            raise ValueError(f"NPC {npc} 模型槽或文件不符")
        if len(list((root / "Content/npc").glob(f"{npc}-*/{file}01.bmd"))) != 1:
            raise ValueError(f"NPC {npc} 缺少唯一的模型文件")
    print(f"{len(items)} 项物品，28 件武器。弹药、NPC 模型、别名和附加配置正常。")
