# Compares our VISE with VISE's own Install-VISE.cmd: same made-up port, same made-up bundle, both ways, then every file of the two folders.
# Everything lies in ../sandbox/compare; the user folders are pointed there too.
import hashlib, json, os, shutil, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.normpath(here + "/../.."); box = root + "/sandbox/compare"
src, dist = sys.argv[1], sys.argv[2]
shutil.rmtree(box, ignore_errors=True)
for d in ("local", "roaming", "user", "temp"): os.makedirs(f"{box}/env/{d}")
w = lambda p: p.replace("/", "\\")
env = dict(os.environ, LOCALAPPDATA=w(box + "/env/local"), APPDATA=w(box + "/env/roaming"), USERPROFILE=w(box + "/env/user"), TEMP=w(box + "/env/temp"), TMP=w(box + "/env/temp"), VISE_MENU="vise")
subprocess.run([sys.executable, here + "/make_vise.py", src, "1.1.0", box + "/b.zip", box + "/VISE-Runner-Bundle-1.1.0-windows-x64"], check=True, stdout=subprocess.DEVNULL)
subprocess.run([sys.executable, here + "/make_vise.py", src, "1.0.0", box + "/old.zip", box + "/VISE-Runner-Bundle-1.0.0-windows-x64"], check=True, stdout=subprocess.DEVNULL)
def theirs(way, folder, bundle="VISE-Runner-Bundle-1.1.0-windows-x64"):
    r = subprocess.run(["cmd", "/c", w(f"{box}/{bundle}/Install-VISE.cmd"), "/" + way, w(folder)] , env=env, capture_output=True, encoding="utf8", errors="replace", stdin=subprocess.DEVNULL, timeout=300, creationflags=0x08000000)
    if r.returncode: print(r.stdout[-1500:], r.stderr[-800:])
    return r.returncode
def ours(way, folder, zip="b.zip", version="1.1.0"):
    r = subprocess.run([root + "/build/tests.exe", "do", way, "0", "1", w(folder), w(folder + "-data"), w(f"{box}/{zip}"), version, dist], env=env, capture_output=True, encoding="utf8", creationflags=0x08000000)
    if r.returncode: print(r.stdout[-800:])
    return r.returncode
def tree(f):
    t = {}
    for d, ds, fs in os.walk(f):
        rel = os.path.relpath(d, f).replace("\\", "/")
        for n in ds: t[(rel + "/" + n).removeprefix("./") + "/"] = "folder"
        for n in fs:
            b = open(os.path.join(d, n), "rb").read()
            if n == ".vise-install-manifest.json":
                j = json.loads(b.decode("utf-8-sig")); j.pop("installed_at_utc", 0); j.pop("runner_exes", 0); j["installed_files"] = sorted(j["installed_files"], key=str.lower); b = json.dumps(j, sort_keys=True, indent=1).encode()
            t[(rel + "/" + n).removeprefix("./")] = (hashlib.sha256(b).hexdigest(), b)
    return t
bad = 0
def same(name, a, b):
    global bad
    A, B = tree(a), tree(b); wrong = 0
    for n in sorted(set(A) | set(B)):
        if A.get(n) == B.get(n): continue
        wrong += 1
        if wrong <= 8:
            print(f"  {name}: {n}: ours {'-' if n not in A else A[n][0][:8]}, VISE's {'-' if n not in B else B[n][0][:8]}")
            if n in A and n in B and n.endswith((".json", ".ini")):
                import difflib; print("\n".join(list(difflib.unified_diff(B[n][1].decode().splitlines(), A[n][1].decode().splitlines(), "VISE", "ours", lineterm="", n=0))[:14]))
    print(f"{'same' if not wrong else str(wrong) + ' differences'}: {name}"); bad += wrong
def put(f, n, text):
    os.makedirs(os.path.dirname(f"{f}/{n}"), exist_ok=True); open(f"{f}/{n}", "wb").write(text)
def plain(f): put(f, "vodka.exe", open(root + "/build/dummy.exe", "rb").read()); put(f, "SDL3.dll", b"sdl"); os.makedirs(f + "/mods")
def loader(f): plain(f); put(f, "xinput1_4.dll", b"another loader"); put(f, "ViceHook.dll", b"another hook"); put(f, "plugins/ViceHook.dll", b"third"); put(f, "ViceHook.ini", b"; mine\r\n[keys]\r\nmenu=3"); put(f, "vise.ini", b"[vise]\nmine=1\n"); put(f, "plugins/vise-menu.asi", b"an older menu")
def between(f):
    put(f, "scripts/examples/chaos_guns.luau", b"mine"); put(f, "plugins/locales/vi.json", b"{}"); put(f, "vise.log", b"log"); put(f, "plugins/foreign.asi", b"mod")
    os.replace(f + "/plugins/vise-mnk.asi", f + "/plugins/.disabled/vise-mnk.asi")
for name, make, middle, upgrade in (("clean port", plain, None, False), ("another loader was there", loader, None, False), ("changed in between", plain, between, False), ("update from 1.0.0 with changes", plain, between, True)):
    a, b = box + "/ours", box + "/theirs"
    for f in (a, b, a + "-data"): shutil.rmtree(f, ignore_errors=True)
    make(a); make(b)
    if upgrade: # the older one is put in by VISE's installer on both sides, then both update it
        for f in (a, b): assert theirs("install", f, "VISE-Runner-Bundle-1.0.0-windows-x64") == 0; middle(f)
        # damaged on top, so that both have to repair it too
        for f in (a, b): os.remove(f + "/vise_core.dll")
    assert ours("in", a) == 0 and theirs("install", b) == 0; same(name + ", put in", a, b)
    if middle and not upgrade: middle(a); middle(b)
    assert ours("out", a) == 0 and theirs("uninstall", b) == 0; same(name + ", taken out", a, b)
print("differences in total:", bad, "(on removal only empty folders may differ: VISE leaves some and removes one that was there before)"); shutil.rmtree(box, ignore_errors=True)
