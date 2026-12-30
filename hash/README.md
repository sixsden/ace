# Ace custom hash

The logic of the "Custom hash" section: type any piece's hash, see what it is, pick part, slot and version, put it on.

**This is a modified version of parts of Save Garage, not the official one.**
Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)

Hash versions, the hash checker, pasted lines and body piercings in Save Garage are by [Boyley1996](https://github.com/Boyley1996).
The list of child pieces is by KLVS and Z-ROX. Who wears a piece, and which models are children, is from VANTA / Modmee Character Editor 11.20.

The live part is tested against a pretend game.

## Build

    hash\build.bat          build
    hash\build.bat test     build and run all tests (about two minutes)
    hash\build.bat table    make generated\ace-hash.bin again from ref\ and catalog\generated\ace-items.tsv

C++20, standard library only. It uses `swap/` (types, game calls, planner) and the item list of `catalog/`.
`generated/ace-hash.bin` (2.5 MB) ships with Ace. It knows 77,079 pieces: parts, body, slot, name, versions. All 65,001 of the item list are in it.
Make it again after every change of the list, and ship the two files together.
The game's drawing data (157 MB) is not in it. The game's own store call takes that from the running game, and `live/` fills
in what the game leaves out (what a piece only has from its template). So Ace only needs to know whether a piece has any. No part of the live write needs the data itself.

## How the menu uses it

```cpp
ace::hash::Table table;                       // open once
table.open(L"...\\ace-hash.bin");

// while the player types. Part::None: Ace picks part and slot
Check c = table.check(who, Part::None, typed);
for (auto& s : sentences(table, who, c)) show(s);
//   c.part None      -> the player picks the part. c.go_part / c.go_slot -> "Use this part and slot"
//   c.versions       -> version list, version_text() names them. c.line_state is picked first
//   c.needs_anyway() -> show the kAnyway tick. c.can_add(ticked) -> "Add" works
//   save_label(catalog, table, who, c.hash, free_places, stored_already) -> "Saves", "Untested", "Can't be saved" ...
add(list, entry_from(c, version));            // same part or slot: takes its place. At most 32

// The sentences use the player's words, never the labels of the game's files. "This belongs to another part" is only said when the
// player has picked one; else it is "Ace can't put this on: it is ..."

// put on
Order o; o.custom = list; o.bare = own_clothes_off; o.earlier = kept_list; o.original = &kept_copy;
job.start(who, o, now_ms);                    // then job.tick(now_ms) every frame
//   Phase::Ask -> show message(), then answer(true or false)
//   changed()  -> keep plan().after as the new kept_list. before() is for Undo, after() for swap::Keeper

// take off, also hashes nobody knows
o.kind = Order::Kind::TakeOff; o.off = {hash};   // empty: all of them
```

- Show `kWarning` above the box. Lucia's body piercings are one click: `piercing_entry(version)`, `piercing_now(worn)`.
- `kept_list` belongs to one save and one character. `kept_copy` is the state from before Ace's first change.
- Use one `Job` for all custom hashes. It keeps the pieces that are on loaded, and lets go of older ones only when the next look is on.
- The plugin writes `hash::Game`. It is `swap::Game` plus `request_wearer`: load an adult who wears this piece.
  Make a real request also when the piece is loaded already. The game takes a piece off again within a second when no
  request holds it, so the job asks for every new piece that needs one.
- `swap::Request::Kind::Undo` with `before()` and `after()` also works for custom hashes.

## Layers

`Part::FaceLayer`, `HairLayer`, `BodyLayer` and `WornLayer` are for pieces that have no part on the page: eyes, make-up, piercings and so on. They come
after `Part::None`, so a loop over the parts never meets them. `Entry::slot` is the layer, the game's own category. `table.layer(kit)` has it for
52,820 pieces, from the definitions and saves (`layers()` in `tools/make_hash_tables.py`). `layer_named(category)` is for a category that was read
from the running game. `worn_place()` says which hats, glasses and headphones the game keeps itself; without a layer it goes by the kind of the item list. `check_entries()` refuses an entry that says something else than the table. `Layer::spot` says for tattoos, make-up and other drawings if they are on the face or on the body, from the
game's own category (`catalog/spots.py`). `group_of()` goes by it, so a change of only the face leaves the tattoos on arms, legs, chest, belly, back, neck and hands. `must_stay()`: a head, hair, eyes, teeth and the
body need a storage place, or nothing is put on.

## The live write

Check, copy for Undo, load a wearer, try on, look at the character, then store and write everything in one tick, read it all back.
Any failure puts the old state back. If even that fails the player reads "Don't save. Load your last save."

- 23 places keep a piece over a load. Ace uses empty ones only, never the worn hat, glasses and headphones places, and never
  overwrites one. The item list says who needs one. Not known counts as needing one.
- No room for a head or hair: refused. No room for something else: Ace asks first.
- The game says "stored" and stores nothing for pieces that need no place. So Ace reads the place back. If the item list is not
  sure about the piece this becomes a warning, for a head or hair it is a failure.
- Nothing is written if a piece of the old or new outfits is not loaded any more: the game would drop it silently.
- A save that began before everything was written does not count as "saved". The message says so when a piece will be gone.
- If another save is loaded in between, the old body is not put on in it.
- If the clothes or the look were changed by somebody else in between, Ace stops. It does not say "The old look is on.": the message says
  that the old clothes are still on the screen, and to change clothes once.
- If the game writes down a look that was only being tried on, the player reads "Don't save. Load your last save."

`test/attack_test.cpp` runs all this against a second pretend game (`test/world.hpp`): every call failing, a save or a save
load at every tick, full places, two hashes in a row.

## What Ace adds

- Picks part and slot itself where it is clear.
- Child pieces (166) are refused. There is no "anyway" for them. They are exactly the ones `catalog/` leaves out (`catalog/children.py`): the 103 of
  Z-ROX's list, `ca9e0ac5` (only child models are known to wear it), 53 whose body tag names children and nothing only grown people have, 5 of the
  group "kids", and 4 that draw the same 3D model as one of these. Some may be harmless. Ace can't tell, so it refuses them.
- 80 layers of the bare body, genitals and pubic hair (`catalog/bare.py`) are refused as well, except Lucia's own two skin layers on Lucia.
  So are the colors of pubic hair (the game's layer `ceaa17c8`): Z-ROX's list calls four of them hair colors, and one took the place of the character's own hair color.
- Pieces only the item list knows keep the verdict "unknown", as in Save Garage, but have their versions, place and name.
- Custom hashes can be taken off one by one, and what was there before comes back.

## Differences to Save Garage

`test/table_test.py` compares the table with the item list: every listed piece with its versions, the same refusals on both sides, and no piece on a
character's list that the table calls the other one's. For pieces Save Garage knows itself the list changes three things and nothing else:

- Versions are added to pieces without a definition.
- **Whom a piece is for:** Save Garage knows it from the looks it has. Where the item list knows more, the character is added (738 pieces for Lucia, 228 for Jason), never taken away.
- Two names of a place. `75eb5122` is "Tattoo, Left Leg": Save Garage says right, the game's own word for it is `tattoolegsleevelt`. `69dabb8b` is "Tattoo,
  Chest or Belly": Save Garage says chest, and one of its tattoos is on the stomach in the game.

`test/diff_test.py` compares over a million answers with Save Garage's own Python. Only these may differ:

| Name | What |
| --- | --- |
| `child_piece` | `entries()` refuses child pieces, also with "anyway". |
| `bare_body` | `entries()` refuses the bare body, genitals, pubic hair and its color (layer ceaa17c8), except the character's own. |
| `version_code` | `entries()` refuses the code of a version, also with "anyway". Save Garage's page does too, its engine does not. |
| `long_text` | More than 1200 bytes is no hash. Only matters with hundreds of spaces around one. |
| `bad_utf8` | Text that is not UTF-8 is no hash. Save Garage never gets such text. |
| `other_colour` | A new hair color takes away only the color of the hair on the head. Save Garage also takes some colors of brows, beards and armpit hair, whose layer is the same: with six people and Lucia they went without a word. |
| `bad_request_detail` | Ace returns the reason and the hash, not the typed text again. |

The way back after putting on is Ace's own. The test asks for it on every accepted pick, except lists that hold a piece twice.

## Limits

- `swap/` must be told which custom hashes are on: `request.custom = for_swap(kept_list)` for every look, own look
  and "Put it back anyway". They then go out with the parts that are replaced, as in SaveGarage. Without it an unknown head
  stays in, next to the new one. After the swap: `kept_list = still_on(job.after(), kept_list)`.
- The barber's haircut may come back over custom hair: Ace leaves the barber's entry alone.
- If a saved outfit was on, its clothes are copied to the worn outfit first. Taking off does not switch back to it, Undo does.
- `ace::hash` never throws. Out of memory is `false`, an empty list or `Error::NoMemory`.

Licence: GNU General Public License version 3, see LICENSE, NOTICE and NOTICE-Z-ROX.md. No warranty.
