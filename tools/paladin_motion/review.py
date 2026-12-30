"""Build the 25 Hz Lost Tower sword-and-shield review for a local test hero.

Only the movement constants are shared with the source controller. The route,
camera-relative staging, blends and cue timings are specific to this test.
This script never reads game scripts or changes a live player's movement.
"""
import json
import math
from pathlib import Path


def build():
    # Traversal controller. Distances are in source units, times in seconds.
    walk, run, sprint = 1.68, 4.45, 7.69
    jump, longjump, arc = 0.88, 1.26, 7.2
    dash, dashspeed = 0.38, 11.0
    hurt, knock = 0.36, 5.1
    U = 114.195
    size = 0.9
    DT = 0.04
    dist = U * size
    x, y, yaw = (21450.0, 835.0, 42.0)
    frames = []
    marks = []
    air_events = []
    events = []

    def mark(title, sub):
        marks.append([len(frames), title, sub])

    def ease(t):
        t = min(1.0, max(0.0, t))
        return t * t * (3 - 2 * t)

    # Keep lift in model space. The review driver applies actor scale once.
    def step(i, phase, move=0.0, side=0.0, face=None, up=0.0):
        nonlocal x, y, yaw
        if face is not None:
            yaw = face
        b = math.radians(yaw)
        x += dist * (move * math.sin(b) + side * math.cos(b))
        y += dist * (-move * math.cos(b) + side * math.sin(b))
        frames.append([i, phase, U * up, x, y, yaw])

    def add(i, n, forward=0.0, side=0.0, angle=None, beg=0.0, end=1.0, linear=False, lift=None):
        initial = yaw
        yf = yaw if angle is None else angle
        f = (lambda t: t) if linear else ease
        for k in range(n):
            t = k / max(n - 1, 1)
            d = f((k + 1) / n) - f(k / n)
            phase = -1.0 if i == 1 or 23 <= i <= 41 else beg + t * (end - beg)
            step(i, phase, d * forward, d * side, initial + (yf - initial) * ease(t),
                 0.0 if not lift else lift(t))

    def stride(i, n, speed, start=None, ramp=6, angle=None):
        a0 = yaw
        a1 = angle if angle is not None else yaw
        a = (i - 23) % 8 if i < 39 else {39: 2, 40: 6, 41: 0}[i]
        phi = math.radians(45 * a)
        for f in range(n):
            v = speed if start is None else start + (speed - start) * ease((f + 1) / ramp)
            step(i, -1.0, v * DT * math.cos(phi), v * DT * math.sin(phi), a0 + (a1 - a0) * ease((f + 1) / n))

    # The crouch ends at frame 15 of 28. Integrate only the remaining
    # fraction on the last tick. Guard and attack use the same trajectory.
    def leap(duration, speed, kind='normal', end_v=0.0):
        for k in range(10):
            step(3, k * 15 / (9 * 28), speed * DT)
        first = len(frames) - 1
        n = math.ceil(duration / DT - 1e-06)
        for j in range(1, n + 1):
            t = min(duration, j * DT)
            u = t / duration
            delta = speed * (t - min(duration, (j - 1) * DT))
            if j <= 6:
                i, p = (3, (15 + 13 * j / 6) / 28)
            elif kind == 'attack':
                i, p = (16, (j - 7) * 0.8 * DT / 4.55)
            elif j > n - 6:
                i, p = (42, (j - (n - 6)) / 6 * 0.265)
            elif kind == 'guard' and j > 11 and (j <= n - 9):
                i, p = (8, (j - 12) * DT / 0.375 % 1)
            else:
                i, p = (2, (j - 7) * DT / 0.375 % 1)
            step(i, p, delta, up=arc * u * (1 - u))
        air_events.append([first, len(frames) - 1, kind, duration, speed])
        if kind == 'attack':
            for j in range(n + 1, 7 + 114):
                t = (j - n) / 2
                step(16, min(0.48 / 4.55 + (j - n) * (1 - 0.48 / 4.55) / 98, 1.0), speed * DT * (1 - ease(t)))
        else:
            for j in range(1, 12):
                step(42, 0.265 + 0.47 * j / 11, DT * (speed + (end_v - speed) * ease(j / 2)))

    def evade(i):
        n = math.ceil(dash / DT)
        a = (i - 10) * math.pi / 2
        events.append((len(frames), n, i))
        for j in range(n):
            m = dashspeed * (min((j + 1) * DT, dash) - j * DT)
            step(i, j / (n - 1), math.cos(a) * m, math.sin(a) * m)

    def line(i, vx, vy):
        l = math.hypot(vx, vy)
        n = round(l / (dist * DT * run))
        add(i, n, vy / dist * -1, vx / dist, linear=True)

    mark('01   起步与加速', '持盾待机   →   转身   →   走   →   跑')
    add(1, 40, angle=90)
    stride(23, 47, walk, 0.0, 7)
    stride(31, 32, run, walk, 7)

    mark('02   跑跳接斩', '跑步蹬地   →   普通跳   →   落地接双斩')
    leap(jump, run)
    add(44, 18, 0.45, angle=72, end=0.52)
    add(45, 23, 0.52, angle=62, end=0.68)

    mark('03   连击与再起步', '三连斩   →   收剑   →   转身追击')
    add(15, 69, 0.87, angle=89, end=0.935)
    add(1, 16, angle=268)

    mark('04   疾跑与长跳', '跑   →   疾跑   →   长跳   →   空中举盾')
    stride(31, 10, run, 0.0, 5)
    stride(41, 22, sprint, run, 6)
    leap(longjump, sprint, 'guard')

    mark('05   落地反击', '落地   →   举盾   →   弹反   →   盾击')
    add(7, 12, angle=299)
    add(7, 6, beg=1)
    add(9, 19, -0.22, angle=315)
    add(20, 39, 0.36, angle=347)
    add(7, 9, beg=0.35)
    add(43, 17, angle=391, end=0.9)
    add(1, 10, angle=450)

    # The full aerial combo continues after horizontal travel stops.
    mark('06   空中追斩', '走   →   跑   →   起跳   →   空中连击   →   收招')
    stride(23, 22, walk, 0.0, 6)
    stride(31, 21, run, walk, 6)
    leap(jump, run, 'attack')
    add(1, 15, angle=360)

    mark('07   八向步法', '前   →   左   →   左后   →   右后   →   右   →   右前   →   左前   →   后')
    if y < 840:
        add(27, round((850 - y) / (dist * walk * DT)), (y - 850) / dist, linear=True)
    if y > 870:
        add(23, round((y - 850) / (dist * walk * DT)), (y - 850) / dist, linear=True)
    for j in [0, 2, 3, 5, 6, 7, 1, 4]:
        stride(23 + j, 30, walk)

    mark('08   八向跑动', '八向变向   →   左右大跨步')
    # Pure lateral motion at 4.45 selects only the wide step. Include
    # normal side jogs at the blend threshold before both wide steps.
    for j in [0, 2, 3, 5, 6, 7, 1, 4]:
        stride(31 + j, 17, 3.1 if j in (2, 6) else run)
    stride(39, 20, run)
    stride(40, 20, run)

    mark('09   闪避穿插', '前闪   →   左闪   →   后闪   →   右闪   →   后滚')
    line(31, 0, 558 - y)
    add(1, 14, angle=450)
    for j in (10, 11, 12, 13):
        evade(j)
        add(1, 5)
    add(14, 21, -2.04)
    add(1, 13, angle=450)

    mark('10   突进技', '起跑   →   K 突进   →   L 回旋')
    stride(31, 16, run, 0.0, 5)
    add(17, 78, 1.14, angle=477)
    add(18, 65, 0.74, angle=472)

    mark('11   腾跃与收招', '起跳   →   D 下劈   →   B 追击   →   G 收招')
    # Downward strike on the descent of the fourth jump.
    for j in range(10):
        step(3, j * 15 / (9 * 28), 0.042)
    a0 = len(frames) - 1
    for j in range(1, 23):
        u = j * DT / jump
        if j <= 6:
            i, p = (3, (15 + 13 * j / 6) / 28)
        elif j <= 10:
            i, p = (2, (j - 7) * 0.1)
        else:
            i, p = (19, (j - 11) * DT / 1.85)
        step(i, p, walk * DT, up=arc * u * (1 - u))
    air_events.append([a0, len(frames) - 1, 'skill', jump, walk])
    add(19, 36, 0.33, angle=462, beg=12 * DT / 1.85)
    add(21, 47, 0.53, angle=438)
    add(22, 99, 0.46, angle=432)
    add(1, 15, angle=410)

    mark('12   受击与倒地', '轻击   →   重击   →   击飞   →   后滚起身   →   倒地')
    for j in range(round(hurt / DT)):
        step(4, j / (round(hurt / DT) - 1), -DT * knock * (1 - (j + 0.5) * DT / hurt) ** 2)
    add(0, 10, -0.3)
    add(14, 7, -0.42, end=0.18, linear=True)
    add(5, 9, -0.5, lift=lambda t: 1.04 * t * (1 - t), linear=True)
    add(14, 20, -0.76, beg=0.207)
    add(1, 11)
    add(6, 59, -0.35)
    add(6, 22, beg=1.0)

    if set(range(46)) != {row[0] for row in frames}:
        raise ValueError('Expected cues for all 46 slots')
    if not all(math.isfinite(x) for row in frames for x in row):
        raise ValueError('Non-finite trajectory')
    for low, high, kind, duration, speed in air_events:
        path = frames[low:high+1]
        distance = math.dist(path[0][3:5], path[-1][3:5]) / dist
        peak = max(row[2] for row in path) / U
        if abs(distance - duration*speed) > 1e-6 or abs(peak - arc/4) > 0.002:
            raise ValueError(f'Incorrect flight: {kind}')
        if abs(path[-1][2]) > 1e-6:
            raise ValueError(f'Missed landing: {kind}')
    return frames, dict(marks=marks, flight=air_events, dash=events, n=len(frames))


if __name__ == '__main__':
    output = Path(__file__).resolve().parent / 'pack/review'
    output.mkdir(parents=True, exist_ok=True)
    rows, info = build()
    with (output / 'demo.inc').open('w', encoding='utf-8') as handle:
        for slot, *values in rows:
            print('{%s,' % slot, ','.join('%.6ff' % v for v in values), '},', file=handle)
    (output / 'timeline.json').write_text(json.dumps(info, ensure_ascii=False), encoding='utf-8')
    print(len(rows), 'ticks at 25 Hz,', len(info['marks']), 'chapters')
