"""Build the optional PRG1 body B profile for MU's standard 60-bone rig.

Positions use the parent bone's coordinate system. Scale just the rendered
segments along X/Z after forward kinematics. Hands, sword and shield sockets
inherit the new joint positions, without inheriting those scale factors.
"""
import struct
from pathlib import Path

# Bone, local XYZ, longitudinal scale, transverse scale.
PIVOTS = [
    # Pelvis and legs
    (2, 0, 0, 0, 1, 1.089),
    (3, 0, 0, 11.195, 49.75 / 49.43048, 1),
    (4, 49.75, 0, 0, 49.11 / 49.43046, 1),
    (5, 49.11, 0, 0, 1, 1),
    (10, 0, 0, -11.195, 49.69 / 49.43048, 1),
    (11, 49.69, 0, 0, 49.18 / 49.43046, 1),
    (12, 49.18, 0, 0, 1, 1),
    # Torso
    (17, 7.099, -0.01576, 0, 19.89 / 19.80148, 1.045),
    (18, 19.89, -0.02071, 0, 30.094 / 26.00976, 1.065),
    (19, 30.094, -0.00409, 0, 1, 1),
    # Sword arm
    (25, -2.759, -3.735, -11.668, 1, 1),
    (26, 8.493, 0, 0, 29.85 / 37.63044, 1),
    (27, 29.85, 0, 0, 28.47 / 27.4736, 1),
    (28, 28.47, 0, 0, 1, 1),
    # Shield arm
    (34, -2.757, -3.795, 12.09, 1, 1),
    (35, 8.061, 0, 0, 29.85 / 37.63042, 1),
    (36, 29.85, 0, 0, 27.83 / 27.4736, 1),
    (37, 27.83, 0, 0, 1, 1),
]


def encode():
    header = struct.pack('<4sI', b'PRG1', len(PIVOTS))
    return header + b''.join(struct.pack('<I5f', *row) for row in PIVOTS)


if __name__ == '__main__':
    path = Path(__file__).resolve().parent / 'pack/Packs/PaladinBodyB/player/paladin-rig.bin'
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(encode())
    print(path, path.stat().st_size, 'bytes')
