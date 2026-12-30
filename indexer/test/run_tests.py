"""All tests, two at a time, at the priority of whoever starts this. python -I -B run_tests.py"""
import concurrent.futures, os, pathlib, subprocess, sys, time
HERE = pathlib.Path(__file__).resolve().parent
B, W = HERE.parent / 'build', HERE.parent / 'build/run'
GAME = os.environ.get('ACE_GAME', '')     # the path of the game's program, only read by locate_test
W.mkdir(parents=True, exist_ok=True)
py = [sys.executable, '-I', '-B']
scan = lambda part, *more: (part, [[str(B / 'scan_test.exe'), part, str(W), *more]])
real = str(W / 'real.txt')
JOBS = [('locate', [[str(B / 'locate_test.exe'), GAME]]), *(scan(p) for p in ('whole', 'churn', 'natives', 'trouble', 'pause', 'load', 'look', 'stop0', 'stop1', 'stop2', 'stop3', 'many')),
        ('race', [[str(B / 'race_test.exe'), '15']]),
        ('real pieces', [[*py, str(HERE / 'real_pieces.py'), 'make', real], [str(B / 'scan_test.exe'), 'data', str(W), real], [*py, str(HERE / 'real_pieces.py'), 'check', str(W / 'data')]]),
        ('tool', [[*py, str(HERE / 'tool_test.py'), str(W / 'tool')]]), ('plugin', [[str(B / 'plugin_test.exe'), str(B / 'ace-index-fake.asi'), str(W / 'shots')]])]
if not (HERE.parents[1] / 'sources').is_dir(): JOBS = [j for j in JOBS if j[0] not in ('real pieces', 'tool')]     # they need inputs that are not in the repository (BUILD.md)
if not GAME: JOBS = [j for j in JOBS if j[0] != 'locate']
def run(job):
    name, steps = job; t = time.time(); out = ''
    for s in steps:
        r = subprocess.run(s, capture_output=True, text=True, encoding='utf-8', errors='replace'); out += r.stdout + r.stderr
        if r.returncode: break
    (W / (name.replace(' ', '-') + '.log')).write_text(out, encoding='utf-8')
    skipped = name == 'locate' and r.returncode == 3 # the game is not on this PC
    return name, r.returncode == 0 or skipped, out.strip().split('\n')[-1], time.time() - t, [l for l in out.split('\n') if 'FAILED' in l][:8]
bad = 0
with concurrent.futures.ThreadPoolExecutor(2) as pool:
    for name, good, last, took, failed in pool.map(run, JOBS):
        bad += not good; print(f"{'ok    ' if good else 'FAILED'} {name:12} {took:5.1f} s  {last}")
        for f in failed: print("       ", f)
print('all tests passed' if not bad else f'{bad} parts failed'); sys.exit(bool(bad))
