from pathlib import Path
import json
from route import ease

# A second continuous pass in the same corridor. Camera remains fixed
# throughout. The same travel code runs on straight casts in either direction.
def build():
    cues, marks = [], []
    yaw = 90.
    def turn(to, n=15):
        nonlocal yaw
        for i in range(n):
            cues.append((1, -1, 0, 0, 0, yaw+(to-yaw)*ease((i+1)/n), -1, 0))
        yaw = to
    def cast(slot, n, name, end=1.):
        marks.append((len(cues), name))
        for i in range(n):
            cues.append((slot, end*i/(n-1), 0, 0, 0, yaw, -1, len(marks)))
    def leap(ticks):
        unit = 114.195
        for j in range(10):
            cues.append((3, j*15/(9*28), 0, 0, 0, yaw, -1, 0))
        for j in range(1, ticks+1):
            u = j/22
            slot, phase = (3, (15+13*j/6)/28) if j <= 6 else (2, (j-7)*.1)
            cues.append((slot, phase, unit*7.2*u*(1-u), 0, 0, yaw, -1, 0))
    turn(90)
    cast(17,78,'盾冲接突刺')
    turn(270)
    cast(18,65,'跃起盾砸')
    turn(90)
    cast(7,15,'格挡后撤')
    cast(9,20,'弹反')
    cast(20,39,'两段盾击')
    cast(15,62,'三连斩',.84)
    turn(270)
    leap(11)
    cast(19,47,'空中下刺')
    cast(21,47,'回旋斩')
    turn(90)
    leap(7)
    cast(16,114,'空中连击')
    cast(22,92,'终结盾砸',.93)
    cast(14,21,'后翻滚')
    turn(90,17)
    return cues, dict(marks=marks, n=len(cues))

def write(out):
    out.mkdir(exist_ok=True, parents=True)
    cues, info = build()
    with (out/'side.inc').open('w', encoding='utf-8') as f:
        for i, *vals, serial in cues:
            f.write('{%d, %s, %d},\n' % (i, ','.join('%.8ff' % x for x in vals), serial))
    (out/'side.json').write_text(json.dumps(info, ensure_ascii=False), encoding='utf-8')

if __name__ == '__main__':
    write(Path(__file__).resolve().parent/'pack/review-v8')
