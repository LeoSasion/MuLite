"""V8 local review. Reuse V7's input timings and locomotion, let the C++
action controller decide how far to move during each attack. Each output row
has id, clip phase, lift, delta X, delta Y, yaw, optional time and an action serial number.
"""
import json
import math
from pathlib import Path

from review import build as base_route

DRIVEN = {0, 4, 6, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 44, 45}


def ease(t):
    t = min(1., max(0., t))
    return t*t*(3 - 2*t)


def build():
    base, info = base_route()
    if len(base) != 1747:
        raise ValueError('V7 timeline changed')
    cues = []
    serial = 0
    x0, y0 = base[0][3:5]
    # Turns are staged along the open corridor. Leave the player's default
    # camera and both speeds untouched.
    turns = [(161, 90), (180, 80), (203, 72), (272, 90), (287, 268),
             (372, 268), (403, 274), (409, 274), (448, 270), (474, 270),
             (484, 450), (657, 450), (672, 360), (1103, 360), (1117, 450),
             (1286, 450), (1305, 626), (1371, 630), (1467, 630),
             (1485, 450), (1599, 450), (1670, 450), (1746, 450)]
    prior = -1
    start = 0
    for frame, (slot, phase, lift, x, y, angle) in enumerate(base):
        dx, dy = x-x0, y-y0
        x0, y0 = x, y
        for (left, a), (right, b) in zip(turns, turns[1:]):
            if left <= frame <= right:
                angle = a+(b-a)*ease((frame-left)/(right-left))
                break
        if slot != prior:
            serial += 1
            prior = slot
            start = frame
        blocked = slot == 7 and frame < 391
        cast = serial if slot in DRIVEN or blocked else 0
        elapsed = min(.38, .04*(frame-start+1)) if 10 <= slot <= 13 else -1.
        if slot == 16:
            phase = (frame-544)/(657-544)
        if slot == 19:
            phase = (frame-1391)/(1438-1391)
        if cast:
            # A knocked-down recovery is a continuation of the same roll.
            # Keep both partial clips on the continuous reaction trajectory.
            if slot == 14 and frame >= 1600:
                cast = 0
            else:
                dx = dy = lift = 0.
        elif slot in (2, 3) and frame >= 1371:
            dx = -abs(dx)
            dy = 0.
        if 1619 <= frame < 1655:
            dx, dy = -math.hypot(dx, dy), 0.
        cues.append([slot, phase, lift, dx, dy, angle, elapsed, cast])
    info['marks'][5][2] = '跑跳   →   空中连斩   →   盾砸落地'
    info['marks'][9][1:] = ['10   盾冲与跃击', '冲盾接突刺   →   转身   →   跃起盾砸']
    info['marks'][10][1:] = ['11   俯冲与终结', '空中下刺   →   回旋斩   →   三斩接盾砸']
    info['flight'] = info['flight'][:2]
    info['marks'][4][2] = '格挡受力   →   弹反   →   两段盾击'
    return cues, info


def write(output):
    cues, info = build()
    output.mkdir(exist_ok=True, parents=True)
    with (output/'demo.inc').open('w', encoding='utf-8') as f:
        for i, *vals, serial in cues:
            if not all(math.isfinite(x) for x in vals):
                raise ValueError('Invalid motion')
            f.write('{%d, %s, %d},\n' % (i, ','.join('%.8ff' % x for x in vals), serial))
    (output/'timeline.json').write_text(json.dumps(info, ensure_ascii=False), encoding='utf-8')


if __name__ == '__main__':
    write(Path(__file__).resolve().parent/'pack/review-v8')
