"""Builds everything and runs every test, at low priority, on at most 4 threads. build.bat calls this.
  python -I -B test/run_all.py LIBS BUILD GAME.exe [build]     GAME.exe is only read, and may be missing. build: no tests"""
import concurrent.futures as cf, pathlib, re, subprocess, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
import make_numbers
HERE = pathlib.Path(__file__).resolve().parent.parent
LIBS, B, GAME = (pathlib.Path(a).resolve() for a in sys.argv[1:4])
LOW = subprocess.IDLE_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW


def call(name, *cmd):
    start = time.time()
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors='replace', creationflags=LOW, cwd=HERE)
    return name, r.returncode, r.stdout + r.stderr, time.time() - start


for cmd in (['cmake', '-S', HERE, '-B', B, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DACE_MAKER_TESTS=ON', f'-DACE_LIBS={LIBS.as_posix()}'],
            ['cmake', '--build', B, '--parallel', '4']):
    _, code, out, _ = call('build', *cmd)
    if code: sys.exit('\n'.join(x[:260] for x in out.splitlines() if 'error' in x.lower() or 'warning' in x.lower())[:6000] or out[-3000:])
if sys.argv[4:] == ['build']: sys.exit(0)
jobs = []
PATTERNS = HERE.parent / 'patterns'
SCAN = HERE.parent / 'scan/ace-index'     # not in the repository (BUILD.md). Without it: the item list and src/scan_numbers.inc, which hold all its numbers
if SCAN.is_dir(): numbers = ['%08x' % x for x in sorted(set().union(*make_numbers.scan(SCAN)))]
else: numbers = re.findall(r'0x([0-9a-f]{8})', (HERE / 'src/scan_numbers.inc').read_text(encoding='ascii')) + [l[:8] for l in (LIBS / 'catalog/generated/ace-items.tsv').read_text(encoding='utf-8').splitlines()[1:]]
(B / 'scan-numbers.txt').write_text('\n'.join(numbers), encoding='ascii')
for test, *more in (('maker_test',), ('session_test', LIBS / 'hash/generated/ace-hash.bin', LIBS / 'catalog/generated/ace-items.bin', PATTERNS / 'generated/ace-patterns.bin', B / 'scan-numbers.txt')):
    parts = subprocess.run([str(B / f'{test}.exe'), str(B / 'run/list'), 'list', *map(str, more)], capture_output=True, text=True, creationflags=LOW).stdout.split()
    if len(parts) < 2: sys.exit(f'{test} has only {len(parts)} parts')
    jobs += [(f'{test} {p}', B / f'{test}.exe', B / f'run/{test}-{p}', p, *more) for p in parts]
if GAME.is_file(): jobs += [('locate_test', B / 'locate_test.exe', GAME)]
start, bad, checks, sums = time.time(), [], 0, {}
with cf.ThreadPoolExecutor(4) as pool:
    for f in cf.as_completed([pool.submit(call, *j) for j in jobs]):
        name, code, out, took = f.result()
        n = sum(int(x) for x in re.findall(r'^(\d+) checks, 0 failures', out, re.M))
        checks += n
        sums[name.split()[0]] = sums.get(name.split()[0], 0) + n
        for x in out.splitlines():
            if x.startswith('note '): print(name + ': ' + x[5:])
        if code or not n or 'FAILED' in out:
            bad.append(name)
            print(f'FAILED {name}, code {code}, {took:.0f} s\n' + '\n'.join(x[:300] for x in out.splitlines() if 'FAILED' in x or '   ' in x)[:3000], flush=True)
print(f'{len(jobs) - len(bad)} of {len(jobs)} parts passed, {checks} checks, {time.time() - start:.0f} s: ' + ', '.join(f'{k} {v}' for k, v in sums.items()))
if bad: sys.exit('Not passed: ' + ', '.join(bad))
