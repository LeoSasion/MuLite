#!/usr/bin/env python3
"""Compare terrain decals through the real particle dispatcher and BufferedDraw."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
BILLBOARD = 'render/sprite/Render_LegacyBillboards.cpp'
TERRAIN = 'render/terrain/Terrain_LegacyRender.cpp'
PIN = {
    BILLBOARD: 'dfb0bebe6c8184d20dbe6f527a4d9e89457197351c7aa5844c1b977c50e0b5c1',
    TERRAIN: 'd547e4489c61c95961ee452aad1dc93ce0a922de41ebbda99c19dc68995f6531',
}


def run(work, args):
    original = args.original.resolve() / 'client/src'
    current = args.current.resolve() / 'client/src'
    for unit, digest in PIN.items():
        if hashlib.sha256((original / unit).read_bytes()).hexdigest() != digest:
            raise ValueError(f'expected {unit} from V8.9.0')

    flags = (['-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
             if args.sanitize else ['-O3'])
    cxx = [os.environ.get('CXX', 'c++'), '-std=c++17', *flags, '-fno-strict-aliasing',
           '-ffp-contract=off', '-ffunction-sections', '-fdata-sections', '-I', current]
    # Compile two copies of the same caller, sharing the production math, rings
    # and vertex buffer. Only the two decal functions vary between runs.
    rename = ['-D' + name + '=Before' + name for name in
              ('RenderTerrainAlphaBitmap', 'Terrain_RenderQuad', 'Particle_PrepareRender',
               'Particle_RenderAll', 'Particle_InvalidateRender')]
    producer = current / 'render/effects/Particle_Render.cpp'
    # Only the decal function at the end of this file is needed. The other
    # render helpers in the original TU would collide with the current ones.
    bill = (original / BILLBOARD).read_bytes()
    start = bill.index(b'void __cdecl RenderTerrainAlphaBitmap(')
    (work / 'original.cpp').write_bytes(
        b'#include "stdafx.h"\n#include "render/BufferedDraw.h"\n' + bill[start:])
    subprocess.run([*cxx, *rename, '-c', 'original.cpp', original / TERRAIN, producer],
                   cwd=work, check=True)
    subprocess.run([*cxx, HERE / 'decals.cpp', current / BILLBOARD, current / TERRAIN, producer,
                    current / 'render/BufferedDraw.cpp', current / 'game/math/Math_3D.cpp',
                    current / 'render/Render_LegacyTransforms.cpp', current / 'render/effects/Effect_Tick.cpp',
                    current / 'render/effects/EffectMotion.cpp', *sorted(work.glob('*.o')),
                    '-Wl,--gc-sections', '-o', 'decals'], cwd=work, check=True)
    subprocess.run(['./decals'] + (['--bench'] if args.bench else []), cwd=work, check=True)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('original', type=Path, help='prepared c3f370e tree')
    ap.add_argument('current', type=Path, help='prepared candidate tree')
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument('--bench', action='store_true')
    mode.add_argument('--sanitize', action='store_true')
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp), ap.parse_args())
