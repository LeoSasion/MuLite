"""Measure the direct retarget before stance correction or controller blending.

Use the prepared client's compact player model. No meshes or motion assets
are written to the repository.
"""
from pathlib import Path
import struct
import sys

import numpy as np

import bake
import gait
import source

CLIENT = Path(__file__).resolve().parents[2] / 'Mu-Linux/client'
sys.path.insert(0, str(CLIENT / 'tools'))
from skin import model_stream

# Each group starts with the shoulder/hip joint that anchors the limb.
LIMBS = [([11, 12, 29], [35, 36, 37]), ([9, 13, 14], [26, 27, 28]),
         ([43, 44, 63], [3, 4, 5]), ([6, 7, 57], [10, 11, 12])]


def offsets():
    data = model_stream.unpack((CLIENT / 'bin/Client/Content/player/base/player.bmd').read_bytes())
    meshes, bones, actions = struct.unpack_from('<3h', data, 36)
    if bones != 60 or actions < 1:
        raise ValueError('Expected the original 60-slot MU player')
    at = 42
    for _ in range(meshes):
        nv, nn, nt, nf = struct.unpack_from('<4h', data, at)
        at += 10 + 16*nv + 20*nn + 8*nt + 18*nf + 32
    frames = 0
    for _ in range(actions):
        size, locked = struct.unpack_from('<hB', data, at)
        at += 3 + (12*size if locked else 0)
        frames += size
    result = {}
    for i in range(bones):
        dummy = data[at]
        at += 1
        if not dummy:
            parent, *pos = struct.unpack_from('<h3f', data, at)
            if i in bake.ids and parent != bake.parent[bake.ids.index(i)]:
                raise ValueError(f'Unexpected parent of bone {i}')
            result[i] = np.array(pos)
            at += 2 + 24*frames
    if at != len(data):
        raise ValueError('Unexpected compact animation size')
    return result


def measure():
    rest = offsets()
    joints = []
    for name in gait.CLIPS:
        p = source.sample(name)[0] @ bake.M.T * gait.UNIT
        p -= ((p[:, 43]+p[:, 6])/2)[:, None]
        _, q = bake.convert(name, sword=True)
        rotation = gait.world(q)
        pos = {0: np.zeros((len(p), 3))}
        for bone, parent in zip(bake.ids[1:], bake.parent[1:]):
            pos[bone] = pos[parent] + rotation[parent] @ rest[bone]
        limb = []
        for (start, _, end), (base, _, tip) in LIMBS:
            delta = pos[tip] - p[:, end]
            offset = pos[base] - p[:, start]
            limb.append(np.stack([delta-offset, delta], axis=1))
        joints.append(np.stack(limb, axis=1))
    errors = np.linalg.norm(np.concatenate(joints), axis=-1)
    print('Pose samples:', len(errors))
    print('Mean 3D distances (shield wrist, sword wrist, left ankle, right ankle)')
    for i, label in enumerate(['Individual limb origins', 'Midpoint of hips']):
        print(label, errors[:, :, i].mean(0).round(2))
    return errors


if __name__ == '__main__':
    measure()
