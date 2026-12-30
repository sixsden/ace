# Ace share codes

Reads and writes the text codes and files SaveGarage players share, so an outfit copied from a chat works in Ace and one
made in Ace works in SaveGarage. Plain C++20, standard library only: no game, no VISE, no network.

## What is supported

| | read | write |
|---|---|---|
| Outfit code `SG2-L-...`, `SG2-J-...` (SaveGarage 1.57.0 and later) | yes | yes, the same text SaveGarage writes |
| Outfit code `SG1-...` (1.52.0 to 1.56.0) | yes | no, SG2 is shorter |
| A whole chat message with a code in it (bold, quotes, line breaks, odd dashes, invisible characters) | yes | |
| Outfit file `.sgoutfit.json`, 1 to 50 outfits | yes | yes, the same text SaveGarage writes |
| The older single-outfit export (1.51.0) | yes | no |
| Body slider code `SGBODY1-...` | yes | yes, the same text SaveGarage writes |
| Car code `SGV2-...` (1.57.0 and later) | yes | yes, the same text SaveGarage writes |
| Car code `SGV1-...` (1.52.0 to 1.56.0) | yes | no, SGV2 is shorter |
| Car file `.sgvehicle.json`, 1 to 40 cars | yes | yes, the same text SaveGarage writes |

The reference is SaveGarage 1.69.1 (`docs/outfit-share.md`, `docs/vehicle-share.md`, `engine/outfitshare.py`,
`engine/vehicleshare.py`, `engine/sharecode2.py`).

## Use

```cpp
#include "outfits.hpp"

const auto read = ace::codes::read_outfit_code(clipboard);   // UTF-8
if (!read) show(read.message());                             // "A character in this code is wrong or missing. ..."
else       use(read.value());                                // character, label, flag, garments

const auto code = ace::codes::write_outfit_code(outfit);     // "SG2-L-..."
```

`read_outfit_file` and `write_outfit_file` do the same for files. Nothing throws. Every function may be called from any
thread. `error_name` gives SaveGarage's name for an error (`share_checksum`), for logs.

A code that reads well is not yet safe to wear. The import step still has to:

- refuse an outfit for the other character;
- put the flag to 0 unless it is 0 or the destination slot's own, and the label to `cbe62f7c` ("Outfit") unless this save
  uses it. Both belong to the sender's save (`outfitshare.fit`);
- check that the character can wear each garment.

## Cars

```cpp
#include "cars.hpp"

const auto car = ace::codes::read_car_code(clipboard);
if (!car) show(car.message());
else      preview(ace::codes::summarize_car(car.value()).value());   // "Chavos XS", plate, app name, parts, rows, paint

const auto code = ace::codes::write_car_code(car.value());           // "SGV2-..."
```

`read_car_file` and `write_car_file` do the same for files. As in SaveGarage, a car code has to be all of the pasted text:
spaces, line breaks, invisible characters and quotes around it are ignored, other words are `share_not_code`.

- `summarize_car` names a paint finish, a livery and the finish of single parts where SaveGarage has a name for them. Paint
  colours have none.
- A code can be written as the changes from a build SaveGarage has. When that build is different here the answer is
  `share_base_changed`, never another car. After a SaveGarage update run `make_car_tables.py` so both have the same builds.
- A car of hundreds of parts no table knows can give a code longer than 8,000 characters (`kMaxCarCode`), which neither tool
  reads back. SaveGarage writes it too. Check the size and offer the file.

A car that reads well is not yet safe to put in a save. The import step still has to do what SaveGarage's `catalogue_check`,
`prepare` and `edition` checks do:

- refuse the models it holds back, edition cars, and an edition's car on a save without that edition;
- refuse tracker words and rows, the non-spawnable marker, and a boost on the vehicles that crash with one;
- refuse a row that is not a car's own: a quantity other than 1, a gun or garment, another vehicle, another model's mod
  slot, a wrong trunk or registration row;
- leave out body parts of other models in a slot this model does not have, and say so;
- drop the plate-text words when the car brings a plate of its own, and add the trunk row when the model has a trunk;
- refuse a model without an internal name (there is no spec to write), and give the car its own GUIDs, serial and key;
- say when a livery or part is another model's. `summarize_car` names it but does not notice that.

A car also has to be cleaned **before `write_car_code` or `write_car_file`**, or SaveGarage refuses what Ace wrote. As
SaveGarage's own export does (`_share_parts`):

- leave out the tracker words and rows (`TRACKERS` in garage.py, and the model's `slotid_vmod_<name>_base_tracker` slot), the
  non-spawnable marker `41c9fac3`, and everything under the trunk row (keep the trunk row itself);
- leave out the plate-text words when the car has a plate of its own;
- put both name words to 0 when one is not in the game's list;
- stop with a clear reason when a row has a quantity other than 1, or anything under it that is not the trunk's.

The error sentences are about reading. When writing fails, show a sentence of the export button's own.

A share file must be UTF-8, as SaveGarage's engine wants. SaveGarage's window is laxer: it shows damaged letters in a name
as U+FFFD and goes on.

## Body sliders

```cpp
#include "body.hpp"

const auto body = ace::codes::read_body_code(clipboard);
if (!body) show(ace::codes::body_error_message(body.error()));
else       edit = ace::codes::apply_body_pick(who, record, ace::codes::BodyPick(body.value()));

const auto code = ace::codes::write_body_code(ace::codes::read_body_sliders(record).shape);   // "SGBODY1-452ea98b.e136982c"
```

`SGBODY1` is SaveGarage's own body code, unchanged, so it works both ways with SaveGarage 1.69.1 and the zemabinks fork.
It holds the sliders only: no name, no character, no checksum, and SaveGarage refuses any text around it.

- **Show the number of sliders and their amounts before applying.** A wrong digit is always caught, also when the
  dot before it was lost, but a code that lost whole amounts at its end still reads as a smaller body.
- A code sets the whole body. A slider it does not name becomes neutral.
- Use `apply_body_pick` on every look record of the character, not on saved outfits. It is SaveGarage's rule: slider kits go
  after the last body-shape kit but before hair and beard. `placed == false` means the record has no body to put them on.
  `BodyPick(BodyShape{})` resets the body.
- A live value between two steps goes through `nearest_body_step`. Tell the player when `snapped` is true.
- `BodyReading::unlisted` counts shape kits that are no slider step. A code cannot carry them, so say so.
- Slider kits in an SG2 outfit code are only garments to SaveGarage, so never export sliders that way. To take them out of one,
  give its garments to `read_body_sliders`. The fork's `.sgcharacter.json` files are not read.

`test/body_diff.py` runs SaveGarage's page functions, so it needs Node.js as well as Python.

## Files

- `bits.hpp`: errors, bits, Elias gamma, checksums, Crockford base32, base62, base64url, table references. Shared by every
  kind of code.
- `outfits.hpp`, `outfits.cpp`: outfits, and a small strict JSON reader (`ace::codes::json`) that is not tied to outfits.
- `cars.hpp`, `cars.cpp`: cars. `tools/make_car_tables.py` writes their tables (`generated/car_*.inc`, about 330 KB compiled)
  and refuses to move anything a code names by its place.
- `body.hpp`, `body.cpp`: body sliders. `tools/make_body_tables.py` writes their table and refuses to drop or change a step.
- `tools/make_tables.py`: writes `generated/*.inc` from `ref/save-garage`. Run it when SaveGarage gets a new table set. It
  refuses to change the place of anything already in a table, because old codes name garments by place.
- `test/`: a command-line tool and the test that compares it with SaveGarage's own Python.

## Build and test

```
codes\build.bat          build into codes\build
codes\build.bat test     build and compare with SaveGarage, about a minute and a half
codes\build.bat asan     the same with the address sanitizer
python -I -B codes\tools\make_tables.py --check
python -I -B codes\tools\make_car_tables.py --check
python -I -B codes\tools\make_body_tables.py --check
```

The test needs Python 3 and `ref/save-garage`, which it only reads. `--only`, `--seed` and `--scale` of
`test/outfit_diff.py` and `test/car_diff.py` run a part of it, other made-up data, or less or more.

To add another kind of code: put the `.cpp` in `ACE_CODES_SOURCES` and the name in `ACE_CODES_TESTS` in `CMakeLists.txt`,
and add a function to `MODULES` in `make_tables.py` for its tables.

## Differences from SaveGarage

The same input is accepted or refused with the same error. The values differ in two display-only cases in files:

- half of a surrogate pair written as an escape (`"\ud800"`) in a name becomes U+FFFD, because Ace's text is always valid
  UTF-8;
- an empty `pieces` object, or an empty `label` or `note` of a car, is the same as none.

Input that is not valid UTF-8 has no SaveGarage equivalent (it reads text, not bytes). In a pasted text each damaged part
counts as one U+FFFD; in a file it is `share_bad_file`, as in SaveGarage's engine.

Two limits copy Python 3.12, which the comparison was made with: JSON nested more than 2,997 deep and integers of more than 4,300
digits are `share_bad_file`. Neither can appear in a real file.

## Licence

Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)

The tables in `generated/` are derived from Save Garage's data, and the code here follows its implementation. Save Garage
is Copyright (C) 2026 NotHGM, GNU General Public License version 3 with the additional terms in its NOTICE file. Ace is a
separate, modified work and is not made, checked or supported by NotHGM.

Whoever releases something that contains this folder must respect that licence: release the source under
GPL-3.0, include Save Garage's LICENSE and NOTICE, keep the line above in the README and in the app's credits, say
clearly that it is a modified version and not the official one, and not use the Save Garage name or logo as its own or to
ask for money.
