#!/usr/bin/env python3
from install import *
import re,tomllib

def main():
    meta,files=plan()
    verify(meta,files)
    section=None
    itemset=set()
    weapons={}
    for raw in Path('server/MuServer/Data/Item/Item.txt').read_text('utf-8-sig').splitlines():
        line=raw.split('//')[0].strip()
        if line.isdigit(): section=int(line)
        elif line and line!='end':
            row=re.findall(r'"[^"]*"|\S+',line)
            key=section,int(row[0])
            need(key not in itemset,f'重复编号 {key}')
            itemset.add(key)
            if section<6 and key not in ((4,7),(4,15)):weapons[key]=int(row[9])
    need(len(itemset)==234 and len(weapons)==28 and min(weapons.values())==56 and weapons[0,12]==56,'武器表异常')
    need(not {(2,8),(13,400)}&itemset and {(4,7),(4,15)}<=itemset, '特殊物品异常')
    for cfg in Path('server/MuServer/Data/Items').glob('[0-9][0-9]-*.toml'):
        for idx in tomllib.loads(cfg.read_text('utf-8-sig')):
            need((int(cfg.name[:2]),int(idx)) in itemset, f'额外配置未找到物品 {cfg} [{idx}]')
    for npc,settings in tomllib.loads((ROOT/'Content/npc/spawn.toml').read_text('utf-8-sig'))['spawn'].items():
        for side in ['left','right']:
            if side in settings:need(tuple(settings[side]) in itemset,f'NPC {npc} 使用已移除物品')
    print('234 项物品。28 件武器，弹药保留，NPC 手持和附加配置正常。')

if __name__=='__main__':
    try: main()
    except (OSError,ValueError,KeyError,RuntimeError,subprocess.CalledProcessError) as exc:sys.exit(str(exc))
