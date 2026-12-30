# Makes a made-up VISE ZIP with the same shape as the official one: real scripts and lists from the source copy, invented programs.
# make_vise.py <VISE source> <version> <out.zip> [extracted folder | slim]
import hashlib, os, sys, zipfile
src, version, out = sys.argv[1:4]
top = f"VISE-Runner-Bundle-{version}-windows-x64/"
f = {}
def dll(name, *texts): return b"MZ made-up " + name.encode() + b" " + version.encode() + b"\0" + b"\0".join(texts) + b"\0" * 64
f["xinput1_4.dll"] = dll("xinput", b"VISE_XINPUT", b"vise_core.dll")
f["vise_core.dll"] = dll("core")
f["ViceHook.dll"] = dll("hook")
f["vise-bundle.json"] = ('{ "schema": "vise.bundle_manifest.v1", "version": "%s", "target_build": "1.0.2.1" }\n' % version).encode()
f["vise.ini"] = b"[vise]\ntick_hz = 60\ngame_tick = frame\nlog_level = info\nenable_luau_watch = true\n# Optional QoL: set any to true to enable.\nhide_cursor = false\nauto_skip_intro = false\nskip_intro_videos = false\n"
for n in ("vise-luau", "vise-menu", "vise-mnk", "vise-textures", "vise-vfs"): f[f"plugins/{n}.asi"] = dll(n)
for n in ("hello", "vise-console"): f[f"plugins/.disabled/{n}.asi"] = dll(n)
def take(folder, to, ends):
    for n in sorted(os.listdir(os.path.join(src, folder))):
        p = os.path.join(src, folder, n)
        if os.path.isfile(p) and n.endswith(ends): f[f"{to}/{n}"] = open(p, "rb").read()
take("plugins/vise-menu/locales", "plugins/locales", (".json", "README.txt"))
take("scripts/lib", "scripts/lib", (".luau", ".png"))
take("scripts/examples", "scripts/examples", (".luau",))
f["scripts/examples/game_ui_demo/icon.png"] = b"png " * 20
for n in ("1.0.2.1.json", "natives.1.0.2.1.json"): f[f"profiles/{n}"] = ('{"made up": "%s"}' % n).encode()
for n in ("vise-manage.py", "vise-manage.ps1", "vise-manage.sh", "validate-luau-scripts.py"): f[f"tools/{n}"] = open(os.path.join(src, "scripts", n), "rb").read()
f["mods/README.txt"] = b"a guide\r\n"; f["mods/stream/README.txt"] = b"another guide\r\n"; f["mods/textures/README.txt"] = b"not installed\r\n"
f["licenses/VISE-LICENSE.txt"] = open(os.path.join(src, "LICENSE"), "rb").read()
f["Install-VISE.cmd"] = open(os.path.join(src, "scripts", "Install-VISE.cmd"), "rb").read()
f["README.md"] = b"made up for a test\n"
if "slim" in sys.argv: # fewer files, for the tests that fail at every step
    keep = {"xinput1_4.dll", "vise_core.dll", "ViceHook.dll", "vise-bundle.json", "vise.ini", "plugins/vise-menu.asi", "plugins/.disabled/hello.asi", "scripts/lib/vise.luau", "mods/README.txt", "profiles/1.0.2.1.json"}
    f = {n: d for n, d in f.items() if n in keep}
f["SHA256SUMS.txt"] = "".join(f"{hashlib.sha256(d).hexdigest()}  {n}\n" for n, d in sorted(f.items())).encode()
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for n, d in sorted(f.items()): z.writestr(zipfile.ZipInfo(top + n, (2026, 12, 27, 0, 0, 0)), d, zipfile.ZIP_DEFLATED if len(d) > 60 else zipfile.ZIP_STORED)
if len(sys.argv) > 4 and sys.argv[4] != "slim":
    for n, d in f.items():
        p = os.path.join(sys.argv[4], n); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "wb").write(d)
print(out, len(f), "files", os.path.getsize(out), "bytes")
