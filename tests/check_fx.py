"""Replay the two shipping FX implementations against the same native pools."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCH = 'release/patches/client/game/frame.patch'
ORIGINAL = 'c3f370e2f381541606556aee2f9527eb73bbdb82'
DIGEST = '328d3f65e7c5b85d10a143c9cef58e7891d994f4f33a6e8b2d0ee264db61ed9e'
FRAME = Path('client/src/game/frame')
UNITS = ('RenderFxSnapshots.cpp', 'RenderFxSnapshots.h', 'RenderInterpolation.cpp')


def restore(work, args):
    source = args.game.resolve()
    baseline = (args.reference.read_bytes() if args.reference else
                subprocess.check_output(['git', 'show', ORIGINAL + ':' + PATCH], cwd=ROOT))
    if hashlib.sha256(baseline).hexdigest() != DIGEST:
        raise ValueError('expected original V8.9.0 frame.patch')
    # Undo only the tested units in a private copy. Never touch the prepared game.
    subprocess.run(['git', 'init', '-q'], cwd=work, check=True)
    (work / FRAME).mkdir(parents=True)
    for name in UNITS:
        shutil.copyfile(source / FRAME / name, work / FRAME / name)
    includes = ['--include=' + (FRAME / name).as_posix() for name in UNITS]
    for flags, patch in [(['-R'], (ROOT / PATCH).read_bytes()), ([], baseline)]:
        subprocess.run(['git', 'apply', *flags, *includes, '-'], cwd=work, input=patch, check=True)

    return work


def run(work, args):
    source = args.game.resolve()
    before = args.before.resolve() if args.before else restore(work, args)
    # Keep the actual internal ApplyFx implementation and the shipping blend math.
    # Compile the reference under separate symbols to share the live slot addresses.
    cxx = os.environ.get('CXX', 'c++')
    flags = ['-std=c++17', '-ffunction-sections', '-fdata-sections', '-ffp-contract=off']
    flags += (['-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
              if args.sanitize else ['-O3'])
    if args.before:
        flags.append('-DFX_COMPARE_PAIRS')
    objects = []
    revisions = [(before, 'Old'), (source, '')]
    for tree, prefix in reversed(revisions) if args.reverse_link else revisions:
        wrap = work / (prefix + 'Blend.cpp')
        wrap.write_text('#include "game/frame/RenderInterpolation.cpp"\n'
                        f'void {prefix}DrawFx(float t) {{ fraction=t; ApplyFx(); }}\n')
        rename = ['-DRenderFxSnapshots_' + x + '=Old' + x
                  for x in ('BeginStep', 'EndStep', 'New', 'Reset', 'Owner', 'Read',
                            'Count', 'SaveRenderState', 'Paired')] if prefix else []
        if prefix:
            rename += ['-DRenderInterpolation_' + x + '=Old' + x
                       for x in ('Alpha', 'OwnerContinuous', 'OwnerOffset', 'Begin', 'End')]
        for unit in (tree / FRAME / 'RenderFxSnapshots.cpp', wrap):
            obj = work / (prefix + unit.stem + '.o')
            subprocess.run([cxx, *flags, *rename, '-I', tree / 'client/src', '-I', source / 'client/src',
                            '-c', unit, '-o', obj], check=True)
            objects.append(obj)
    exe = work / 'fx'
    if args.scatter:
        flags.append('-DFX_SCATTER')
    if args.median:
        flags.append('-DFX_MEDIAN')
    if args.samples:
        flags.append('-DFX_SAMPLE_STEPS')
    if args.diagnostics:
        flags.append('-DFX_DIAGNOSTICS')
    if args.phases or args.cold or args.ramp:
        flags.append('-DFX_PROFILE_PHASES')
    subprocess.run([cxx, *flags, '-I', source / 'client/src', ROOT / 'tests/fx_replay.cpp',
                    source / FRAME / 'RenderSnapshots.cpp', source / FRAME / 'RenderInterpolationMath.cpp',
                    *objects, '-Wl,--gc-sections', '-o', exe], check=True)
    mode = 'saturated' if args.saturated else 'bench' if args.bench else 'check'
    if args.cold or args.ramp:
        mode = 'cold' if args.cold else 'ramp'
    if args.occupancy or args.access:
        mode = 'access' if args.access else 'occupancy'
    cmd = [exe, str(args.steps), str(args.seed), mode, str(args.hz),
           str(args.cold or args.ramp or args.patterns or args.occupancy or args.access), str(args.interval_ms)]
    if args.samples:
        cmd.append(args.samples)
    subprocess.run(cmd, check=True)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--game', type=Path, default=ROOT / 'Mu-Linux', help='prepared MuLite checkout')
    reference = ap.add_mutually_exclusive_group()
    reference.add_argument('--before', type=Path, help='prepared comparison tree with the paired-slot API')
    reference.add_argument('--reference', type=Path, help='V8.9.0 frame.patch for shallow clones')
    ap.add_argument('--steps', type=int, default=500)
    ap.add_argument('--seed', type=int, default=890)
    pace = ap.add_mutually_exclusive_group()
    pace.add_argument('--hz', type=int, default=0, help='pace long replays, e.g. 25 ticks/s')
    pace.add_argument('--interval-ms', type=int, default=0,
                      help='sleep between completed replay steps without catching up after delays')
    ap.add_argument('--samples', type=Path, help='new per-step CPU, wall and RSS CSV for Linux replays')
    ap.add_argument('--phases', action='store_true',
                    help='with --samples, split comparison CPU and C++ allocations by phase and version')
    ap.add_argument('--diagnostics', action='store_true',
                    help='add comparison phases, elapsed time and scheduling counters to --phases')
    ap.add_argument('--saturated', action='store_true',
                    help='keep all seven pools live and report the cost of the entire comparison')
    mode = ap.add_mutually_exclusive_group()
    ap.add_argument('--reverse-link', action='store_true', help='link current objects first to check code layout effects')
    ap.add_argument('--scatter', action='store_true',
                    help='spread --cold or --ramp inputs across each pool at unchanged occupancy')
    ap.add_argument('--median', action='store_true',
                    help='with --occupancy, take median thread CPU time of 13 alternating captures')
    mode.add_argument('--patterns', type=int, default=0, metavar='PAIRS',
                      help='report per-pair capture CPU times for 16 slot distributions')
    mode.add_argument('--occupancy', type=int, default=0, metavar='PAIRS',
                      help='time capture with slot replacements and synthetic solo/crowd distributions')
    mode.add_argument('--access', type=int, default=0, metavar='PAIRS',
                      help='with --before, time paired slot reads (1-9) and interpolation (11-19)')
    mode.add_argument('--cold', type=int, default=0, metavar='PAIRS',
                      help='with --samples, alternate cold end/begin captures at seven occupancies per pair')
    mode.add_argument('--ramp', type=int, default=0, metavar='ROUNDS',
                      help='with --samples, measure reload, progressive growth, interruption and recovery')
    mode.add_argument('--bench', action='store_true')
    mode.add_argument('--sanitize', action='store_true')
    args = ap.parse_args()
    if args.scatter and not (args.cold or args.ramp):
        ap.error('--scatter requires --cold or --ramp')
    if args.median and not args.occupancy:
        ap.error('--median requires --occupancy')
    if args.ramp and (not args.samples or args.hz or args.saturated or args.ramp >= 2**31):
        ap.error('--ramp needs --samples, at most 2147483647 rounds and no --hz or --saturated')
    if args.cold and (not args.samples or args.hz or args.saturated or args.cold >= 2**31):
        ap.error('--cold needs --samples, at most 2147483647 pairs and no --hz or --saturated')
    if args.saturated and (args.bench or args.patterns or args.occupancy or args.access):
        ap.error('run saturated stress separately from CPU benchmarks')
    if args.access and not args.before:
        ap.error('--access needs a compatible paired-slot tree via --before')
    if min(args.cold, args.ramp, args.patterns, args.occupancy, args.access) < 0:
        ap.error('expected nonnegative pairs')
    if not (0 < args.steps < 2**31 and 0 <= args.hz < 2**31 and 0 <= args.interval_ms < 2**31):
        ap.error('expected positive steps and nonnegative pacing in signed int range')
    if args.diagnostics and (not args.phases or args.cold or args.ramp):
        ap.error('--diagnostics needs --phases on a normal or saturated replay')
    if args.phases and (not args.samples or args.sanitize):
        ap.error('--phases needs --samples without sanitizers')
    if args.samples and not sys.platform.startswith('linux'):
        ap.error('--samples requires Linux /proc/self/statm')
    if args.samples and args.samples.exists():
        ap.error('--samples needs a new output file')
    if (args.samples or args.interval_ms) and (args.patterns or args.occupancy or args.access or args.bench):
        ap.error('run paced or sampled replays separately from CPU benchmarks')
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp).resolve(), args)
