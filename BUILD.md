# Build Ace

Windows 10 or 11, 64 bit. Building does not touch the game or a save.

## What you need

1. **Visual Studio 2022 Build Tools** with "Desktop development with C++" (it brings CMake and Ninja). If they are not in the standard folder,
   set `BT` to the folder `...\Microsoft Visual Studio\2022\BuildTools` first.
2. **The source of VISE 1.1.0** in `ref\vise`. Ace uses its plugin headers:

       git clone --depth 1 --branch v1.1.0 https://github.com/letilav0/VISE ref/vise

3. **Python 3.12** or newer, only for some tests and for making tables again. Nothing has to be installed with pip.
4. **Save Garage 1.69.1** in `ref\save-garage`, only for the tests that compare Ace with it, and for making tables again:
   https://github.com/NotHGM/save-garage

`ref/` is in `.gitignore`. Nothing in it belongs into this repository.

## Build

    app\build.bat

makes `app\dist\` with the seven files that go into the game's plugin folder: `ace.asi`, `ace.ini`, `ace-items.bin`, `ace-hash.bin`, `ace-patterns.bin`,
`ace-LICENSE.txt` and `ace-NOTICE.txt`. It takes two or three minutes. `'vswhere.exe' is not recognized` is harmless.

Two builds of the same source are not the same to the last byte: the compiler writes the time and a number that depends on the folder into `ace.asi`. The code in it is the same.

## Build the installer

`Ace-Installer.exe` is made from `installer\src`. First `app\build.bat`, then:

    set ACE_PREVIEW=0
    installer\src\build.bat app\dist "30 December 2026"

makes `installer\dist\Ace-Installer.exe`, with the seven files of `app\dist` inside. The text is what the installer calls this Ace. Without
`ACE_PREVIEW=0` it calls itself a preview. A third argument, the official ZIP of VISE (`VISE-Runner-Bundle-...-windows-x64.zip`), puts VISE inside too.
This `build.bat` looks for the Build Tools only in their standard folder and does not read `BT`: for another folder, change the line in it.

`python installer\pack_ace.py app\dist` makes `Ace-<version>.zip` for a release. The installer looks for that file in the releases of this repository.

A published release is posted in the Discord channel #updates by `.github/workflows/discord.yml`: the version as a picture, the release notes and
the links. It needs the secret `DISCORD_UPDATES`, the link of a webhook in that channel; without it nothing is posted. Drafts and later edits post
nothing. *Run workflow* under Actions draws the post of any release without posting it.

## Test

No test needs the game.

| Command | What it tests |
|---|---|
| `app\build.bat test` | everything together, more than an hour. It makes pictures in `app\build\shots` |
| `swap\build.bat`, `hash\build.bat test`, `share\build.bat test`, `actions\build.bat test` | people, single pieces, codes, all actions |
| `catalog\test\build.bat` | the item list and its reader |
| `maker\build.bat`, `preview\build.bat`, `facetest\build.bat`, `indexer\build.bat` | patterns, the live picture, the two small test plugins |

The tests of the installer use made-up VISE ZIPs and only the folder `installer\sandbox`. Make the four ZIPs once, then run the tests:

    mkdir installer\sandbox
    python installer\src\test\make_vise.py ref\vise 0.6.0 installer\sandbox\vise-0.6.0.zip
    python installer\src\test\make_vise.py ref\vise 1.1.0 installer\sandbox\vise-1.1.0.zip
    python installer\src\test\make_vise.py ref\vise 1.2.2 installer\sandbox\vise-1.2.2.zip
    python installer\src\test\make_vise.py ref\vise 1.1.0 installer\sandbox\vise-slim.zip slim
    installer\src\build.bat test app\dist

The path has to contain `\installer\sandbox`, else the tests stop at once: that keeps them away from a real game.

Comparisons with saves are skipped: there are no saves here. To run them, put unpacked saves of your own into `saves/` (also in `.gitignore`).

## What is not here

The finished lists (`catalog/generated/`, `hash/generated/`, `patterns/generated/` and the `.inc` files) are here, and Ace is built from them. The scripts that made
them are here too, so that everybody can read the rules. Some of their inputs are not:

- `scan/ace-index`: what the plugin `indexer/` wrote down in the running game, and `catalog/evidence/scan/`, made from it;
- `sources/`: working copies of names and data joined from the projects in `NOTICE`;
- notes from private save files.

So `catalog/build_items.py`, `patterns/make_patterns.py`, `patterns/test/`, `indexer/make_data.py` and `maker/make_numbers.py` don't run from this repository alone, and
`hash/tools/make_hash_tables.py` and `swap/tools/make_sunburn.py` need them too. `swap/tools/make_people.py` needs the source of VANTA 11.20 in `ref/vanta-1120`. `catalog/generated/ace-items.tsv` is the whole item list as text.
