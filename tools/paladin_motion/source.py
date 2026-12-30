"""Read a user-supplied Sword & Shield pack into world-space poses.

Set DUSKWARD_ZIP to the input archive or unpack it beside this file. Only
three data records are read. Nothing from the uploaded source tree is run.
"""

import gzip
from functools import lru_cache
import io
import json
import os
from pathlib import Path
import struct
import zipfile

import numpy as np


root = Path(__file__).resolve().parent / "sword-shield-character" / "assets"
_zip_path = os.environ.get("DUSKWARD_ZIP")


def _read(filename):
    cap = 16 * 1024 * 1024
    if _zip_path:
        with zipfile.ZipFile(_zip_path) as archive:
            name = "sword-shield-character/assets/" + filename
            if archive.getinfo(name).file_size > cap:
                raise ValueError("Unexpectedly large bundle entry: " + name)
            return archive.read(name)
    p = root / filename
    if p.stat().st_size > cap:
        raise ValueError("Unexpectedly large data record: " + str(p))
    return p.read_bytes()


_cast = json.loads(_read("cast/index.json"))
_shell = _cast["geometry"]["hero"]["shell"]
_hero = _cast["hero"]
_motion = json.loads(_read("motions/solo-sword-shield.json"))
centers = np.asarray(_hero["centers"]).reshape(-1, 3)
marker_names = tuple(_hero["keys"])
if (_motion["stride"], _motion["count"], len(centers)) != (549, 66, 66):
    raise ValueError("Unsupported Sword & Shield sample layout")


def clips():
    """Metadata keyed by full clip ID. 'frames' counts intervals."""
    return {c["id"]: c for c in _motion["clips"]}


def decode(data):
    """Restore the four byte planes and integrate the two delta stages."""
    if data.startswith(b"\x1f\x8b"):
        cap = 32 * 1024 * 1024
        with gzip.GzipFile(fileobj=io.BytesIO(data)) as src:
            data = src.read(cap + 1)
        if len(data) > cap:
            raise ValueError("Unexpectedly large pose stream")
    if len(data) < 12:
        raise ValueError("Truncated pose header")
    magic, stride, n = struct.unpack_from("<4sII", data)
    if magic not in (b"DWP1", b"DWP2"):
        raise ValueError("Unexpected pose compression: " + repr(magic))
    if len(data) != 12 + 4 * n or not 1 <= stride <= 65536:
        raise ValueError("Invalid pose size or stride")
    planes = np.frombuffer(data, dtype=np.uint8, offset=12).reshape(4, n)
    r = planes.T.copy().view("<u4").ravel().astype(np.uint32, copy=False)
    delta = (r >> 1).view(np.int32) ^ -(r & 1).view(np.int32)
    output = np.empty(n, np.int32)
    start = 0
    for i in range(min(stride, n)):
        dest = output[i::stride]
        x = delta[start:start + dest.size]
        velocity = np.cumsum(x, dtype=np.int32)
        dest[:] = np.cumsum(velocity, dtype=np.int32)
        start += dest.size
    if magic == b"DWP2":
        return np.where(output == -2147483648, -0., output.astype(np.float32) / 16384.)
    return output.view(np.float32)


@lru_cache(maxsize=1)
def raw():
    return decode(_read("motions/solo-sword-shield.bin.pack"))


def _rotation(q):
    length = np.linalg.norm(q, axis=-1, keepdims=True)
    if np.any(length < 1.e-8):
        raise ValueError("Invalid zero quaternion")
    x, y, z, w = np.moveaxis(q / length, -1, 0)
    return np.stack([
        1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w),
        2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w),
        2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)
    ], axis=-1).reshape(q.shape[:-1] + (3, 3))


@lru_cache(maxsize=1)
def _blocks():
    r = raw()
    if not np.isfinite(r).all():
        raise ValueError("Nonfinite data in pose stream")
    offset = 0
    samples = {}
    for name, c in clips().items():
        n = c["frames"] + 1
        if n < 2 or c["gripStride"] != 7 or c["seconds"] <= 0:
            raise ValueError("Unexpected clip layout for " + name)
        block = r[offset:offset + n*549].reshape(n, 549)
        q = block[:, :528].reshape(n, 66, 8)
        if not np.allclose(q[:, :, 7], 1, atol=1e-5):
            raise ValueError("Unexpected bone scale in " + name)
        offset += n*549
        grips = r[offset:offset + n*7].reshape(n, 7)
        offset += grips.size
        samples[name] = q, block[:, 528:].reshape(n, 7, 3), grips
    paths = {}
    for name, c in clips().items():
        if "anchors" not in c:
            continue
        n = c["anchors"]
        times = r[offset:offset + n]
        vals = r[offset + n:offset + n*25].reshape(n, 8, 3)
        if np.any(np.diff(times) < 0):
            raise ValueError("Non-monotonic anchors in " + name)
        paths[name] = times, vals
        offset += n*25
    if offset != r.size:
        raise ValueError("Metadata and binary disagree on float count")
    return samples, paths


# The compact animation palette and the larger costume rig are separate.
# Semantic aliases below are inferred from the hand IDs, bind centres,
# joint constraints, and labelled markers. The parent IDs need not be sorted.
bones = [(f"aux_{i:02d}", 0) for i in range(66)]


def _chain(parent, entries):
    for number, name in entries:
        bones[number] = (name, parent)
        parent = number


_chain(-1, [
    (0, "root"), (47, "pelvis"), (1, "spine_01"), (59, "spine_02"),
    (48, "spine_03"), (10, "spine_04"), (46, "spine_05"),
    (2, "neck_01"), (3, "neck_02"), (4, "head")
])
for side, arm, leg in [("l", [45, 11, 12, 29], [43, 44, 63, 64]),
                       ("r", [8, 9, 13, 14], [6, 7, 57, 58])]:
    _chain(46, zip(arm, [n+"_"+side for n in ["clavicle", "upperarm", "lowerarm", "hand"]]))
    _chain(47, zip(leg, [n+"_"+side for n in ["thigh", "calf", "foot", "ball"]]))
bones[5] = ("pelvis_aux", 47)
bones[65] = ("weapon_r", 14)
for side, hand, fingers in [
    ("r", 14, ((15, 16, 17, 18), (19, 20, 21, 60), (22, 23, 53, 54),
               (24, 25, 49, 50), (26, 27, 28))),
    ("l", 29, ((37, 38, 39, 40), (41, 42, 61, 62), (32, 33, 51, 52),
               (30, 31, 55, 56), (34, 35, 36))),
]:
    for ids in fingers:
        _chain(hand, [(i, f"finger_{side}_{i}") for i in ids])

index = {name: i for i, (name, parent) in enumerate(bones)}
skeleton = bones


def _canonical(name):
    return name if name.startswith("sword_shield_") else "sword_shield_" + name


@lru_cache(maxsize=1)
def _joint_bind():
    """Find the common pivots of adjacent transforms across all clips.

    The compact tracks store transformed skinning centres rather than joint
    origins. For adjacent segments A and B, their joint J satisfies
    (R_A - R_B) J = t_B - t_A. Co-rigid channels have no unique pivot, so
    retain a representative point on the segment. Finger markers retain the
    provided skinning centres and are not needed for MU weapon placement.
    """
    q, m, _ = (np.concatenate(a) for a in zip(*_blocks()[0].values()))
    rot = _rotation(q[:, :, :4].astype(float))
    t = q[:, :, 4:7] - (rot @ centers[..., None]).squeeze(-1)
    pivots = centers.copy()
    for i, (name, parent) in enumerate(bones):
        if parent < 0 or i in (47, 65) or "finger" in name:
            continue
        A = (rot[:, parent] - rot[:, i]).reshape(-1, 3)
        B = (t[:, i] - t[:, parent]).reshape(-1)
        j, _, _, sing = np.linalg.lstsq(A, B, rcond=.00001)
        if sing[-1] > .0001:
            if np.sqrt(np.mean(((A @ j) - B)**2)) > 1e-5:
                raise ValueError("Inconsistent joint " + name)
            pivots[i] = j
    for i, mi in [(47, 2), (46, 3), (4, 4), (63, 5), (57, 6)]:
        pivots[i] = np.einsum("tij,ti->tj", rot[:, i], m[:, mi] - t[:, i]).mean(axis=0)
    pivots[65] = 0.
    return pivots


bind = _joint_bind()


def sample(name):
    """World joint positions, bind-world to posed-world rotations, and generic markers.

    Every array has frames+1 samples, including the authored endpoint.
    Bind basis +X forward, +Y up, -Z left. Posed basis +Z forward, +Y up, +X left.
    Use equipment() for the class-specific sword and shield directions.
    """
    q, markers, _ = _blocks()[0][_canonical(name)]
    rot = _rotation(q[:, :, :4].astype(float))
    pos = q[:, :, 4:7] + (rot @ (bind-centers)[..., None]).squeeze(-1)
    return pos, rot, markers.copy()


def grip(name):
    return _blocks()[0][_canonical(name)][2].copy()


def path(name):
    """Optional high-frequency (seconds, root/chest/base/tip/shield/normal/up/forward) tracks."""
    return _blocks()[1].get(_canonical(name))


def equipment(name):
    """Sword base, tip, shield centre, outward normal and up in dynamic world space.

    Eight clips have authored anchors. The others use the same weapon axis
    and shield orientation with grip offsets fitted to the authored tracks.
    """
    data = path(name)
    if data is not None:
        t, p = data
        c = clips()[_canonical(name)]
        at = np.linspace(0, c["seconds"], c["frames"] + 1)
        i = np.minimum(np.searchsorted(t, at), len(t)-1)
        prev = np.maximum(i-1, 0)
        i = np.where(abs(t[i]-at) < abs(t[prev]-at), i, prev)
        if np.max(abs(t[i]-at)) > 1.e-5:
            raise ValueError("Missing authored frame in anchor track")
        return tuple(p[i, j].astype(float) for j in range(2, 7))
    pos, rot, _ = sample(name)
    q = _rotation(grip(name)[:, 3:].astype(float))
    base = pos[:, 14] + rot[:, 65] @ np.array([-.14489469, .08110826, -.03562490])
    tip = base - .72 * rot[:, 65, :, 0]
    shield = pos[:, 29] + q @ np.array([.01778719, .09368038, .21900552])
    return base, tip, shield, q[:, :, 2], q[:, :, 1]
