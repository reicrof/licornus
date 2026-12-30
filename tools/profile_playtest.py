"""Run the Linux offscreen Tank Rumble or Frontline Arcade comparison."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = {
    'tank_rumble': (720, '0:128,1:9'),
    'frontline_arcade': (1500, '0:41,1:9,154:1,300:33,301:1,664:33,665:1,940:33,941:1'),
}


def measure(binary, game, sand, dolls, run, logs, no_highlights):
    duration, controls = SCRIPTS[game]
    env = {k: v for k, v in os.environ.items() if not k.startswith(('LC_', 'LICORNUS_'))}
    env.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy', LC_REVIEW_PROFILE='1',
               LC_REVIEW_GAME=game, LC_BOTS='7', LC_REVIEW_TICK=str(duration),
               LC_REVIEW_STEPS=controls)
    if no_highlights:
        env['LC_NO_TRACK'] = '1'
    if game == 'frontline_arcade':
        env['LC_REVIEW_OPTIONS'] = f'1:{sand},2:{dolls}'
    with tempfile.TemporaryDirectory() as work:
        env['LICORNUS_PROFILE'] = str(Path(work)/'player.sav')
        log = logs/f'{game}-{sand}{dolls}-{run}.txt'
        with log.open('w') as stream:
            job = subprocess.Popen([binary, '--smoke'], cwd=ROOT, env=env,
                                   stdout=stream, stderr=subprocess.STDOUT)
            _, status, usage = os.wait4(job.pid, 0)
            job.returncode = os.waitstatus_to_exitcode(status)
        if job.returncode:
            raise RuntimeError(f'Offscreen run failed. See {log}')
        records = [line.split() for line in log.read_text().splitlines()]
    activation = next(r for r in records if r and r[0] == 'activation')
    if activation[-1] != '1':
        raise RuntimeError('Expected worker physics')
    frames = [list(map(float, r[1:])) for r in records if r and r[0] == 'frame' and int(r[1]) > 0]
    if [int(r[0]) for r in frames] != list(range(1, duration+1)):
        raise RuntimeError(f'Missing frame in {log}')
    return float(activation[1]), usage.ru_maxrss/1024, frames


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('game', choices=list(SCRIPTS))
    ap.add_argument('--app', type=Path, default=ROOT/'build/linux-x64-release/app/licornus')
    ap.add_argument('--logs', type=Path, default=ROOT/'build/playtest-profiles')
    ap.add_argument('--runs', type=int)
    ap.add_argument('--long-drive', action='store_true', help='Run the 100-second Tank Rumble drive')
    ap.add_argument('--no-highlights', action='store_true', help='Isolate the cost of recording highlights')
    opt = ap.parse_args()
    if opt.runs is not None and opt.runs < 1:
        ap.error('--runs must be positive')
    if opt.long_drive:
        if opt.game != 'tank_rumble':
            ap.error('--long-drive needs tank_rumble')
        SCRIPTS[opt.game] = (6000, '0:128,1:9,932:1,1062:5,1190:9,1672:5,1830:9')
        opt.logs /= 'long-drive'
    if opt.no_highlights:
        opt.logs /= 'no-highlights'
    opt.logs.mkdir(parents=True, exist_ok=True)
    tank = opt.game == 'tank_rumble'
    flags = [(0, 0)] if tank else [(0, 0), (1, 0), (0, 1), (1, 1)]
    count = opt.runs or (3 if tank else 1)
    baseline = None
    print('sand dolls load_ms frame_ms p95_ms max_ms max_tick solve_ms doll_ms doll_max_ms rss_MiB marks bodies')
    for sand, dolls in flags:
        loads, memory, frames = [], [], []
        for i in range(count):
            ms, rss, sample = measure(opt.app.resolve(), opt.game, sand, dolls, i, opt.logs, opt.no_highlights)
            loads.append(ms)
            memory.append(rss)
            frames.extend(sample)
        # RNG progression must match even when the presentation options differ.
        ticks = [r[-1] for r in frames]
        if baseline is not None and ticks != baseline:
            raise RuntimeError('The comparison followed different random decisions')
        baseline = ticks
        times = sorted(r[1] for r in frames)
        physical = [r[7] for r in frames]
        marks = max(int(r[8]) for r in frames)
        bodies = max(int(r[9]).bit_count() for r in frames)
        if not tank and (bool(marks) != bool(sand) or bool(bodies) != bool(dolls)):
            raise RuntimeError('Selected options did not take effect')
        print(sand, dolls, *(round(x, 3) for x in (
            statistics.median(loads), statistics.mean(times), times[int(.95*len(times))], times[-1],
            int(max(frames, key=lambda r:r[1])[0]), max(r[2] for r in frames), statistics.mean(physical),
            max(physical), max(memory), marks, bodies)), flush=True)


if __name__ == '__main__':
    main()
