#!/usr/bin/env python3
"""Makes Ace-<version>.zip, the file a release of Ace needs, from the seven files of Ace.

    python pack_ace.py <folder with the seven files> [<folder for the ZIP>] [--version X.Y.Z]

The seven files lie flat in the ZIP. The same files always give the same ZIP, byte for byte.
On GitHub the tag has to be v<version>, and the ZIP has to be added under its own name.
"""
import argparse, hashlib, pathlib, re, sys, zipfile

FILES = ("ace.asi", "ace.ini", "ace-items.bin", "ace-hash.bin", "ace-patterns.bin", "ace-LICENSE.txt", "ace-NOTICE.txt")


def main():
    here = pathlib.Path(__file__).resolve().parent
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("files", type=pathlib.Path)
    a.add_argument("out", type=pathlib.Path, nargs="?", default=pathlib.Path("."))
    a.add_argument("--version", help="without it: ACE_VERSION in src/version.h")
    o = a.parse_args()
    if not o.version:
        o.version = re.search(r'ACE_VERSION "([^"]+)"', (here / "src" / "version.h").read_text("utf-8"))[1]
    if not re.fullmatch(r"(0|[1-9]\d{0,4})(\.(0|[1-9]\d{0,4})){1,3}", o.version):
        sys.exit("The version has to look like 0.2.0.")
    missing = [n for n in FILES if not (o.files / n).is_file()]
    if missing:
        sys.exit("Not there: " + ", ".join(missing))
    if f'{o.version}\0'.encode() not in (o.files / 'ace.asi').read_bytes():
        sys.exit(f'ace.asi calls itself another version than {o.version}: kVersion in app/src/plugin.cpp.')
    o.out.mkdir(parents=True, exist_ok=True)
    target = o.out / f"Ace-{o.version}.zip"
    with zipfile.ZipFile(target, "w") as z:
        for name in sorted(FILES):
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 0
            z.writestr(info, (o.files / name).read_bytes(), compresslevel=9)
    data = target.read_bytes()
    print(f"{target.name}  {len(data)} bytes  sha256 {hashlib.sha256(data).hexdigest()}")
    if not 512 * 1024 <= len(data) <= 64 * 1024 * 1024:
        sys.exit("The installer only takes 0.5 to 64 MB. This one would be left out.")


main()
