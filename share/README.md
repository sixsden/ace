# share: what a code does to Lucia and Jason

Turns a pasted code into a plan (what goes on, what is left out and why, what can be saved), and what is worn into a code.
It only thinks: no natives, no files, no game. `codes/` reads and writes the texts, `hash/` and `catalog/` know the pieces, and
`swap::Job` writes the plan. The only header is `include/ace/share/share.hpp`.

Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage). This is a modified version, not the official one.
GPL-3.0, see `LICENSE` and `NOTICE`.

The tests use made-up characters, the pretend game of `hash/test/world.hpp`, and
Save Garage's own Python functions.

## Build and test

```
share\build.bat          library and tests, into share\build
share\build.bat test     and run them (the comparison needs ref\save-garage and Python)
share\build.bat asan     the same with the address sanitizer
share\build.bat table    make generated\garments.inc again from ref\ first
```

In a CMake project: `add_subdirectory(share)` after `codes` and `hash`, link `ace_share`, and compile `catalog/items.cpp` once.

## How the plugin uses it

1. `look_at(table, pasted)` says which code it is, with one sentence. Any thread.
   `Is::Npc`: `Found::npcs` has the pieces of Kerosene's saved NPCs. Those are a whole look, so `actions::Session::put_on_look` puts them on.
2. `plan_outfit`, `plan_slider`, `plan_body` or `plan_body_reset` with a fresh `swap::State`. Show `preview` and `lines`. When
   `asking` is not 0, ask the player and plan again with `unknown_too`. When `change.will_not_stay` is not empty, ask too.
3. Hold the new pieces: a request of our own for every piece in `change.hold`, also when the game says it is loaded. A piece
   nobody holds is taken off again within a second. Keep the requests for as long as the piece is on.
4. Write the first copy to disk (`Game::keep_copy`). `swap::Job` does not do it for this kind of request.
5. In one tick: `read_state`, plan again, `request.custom = hash::for_swap(kept)`, `swap_job.start(...)`. **A plan made
   earlier must not be started:** it would undo what the player changed since.
6. After `Done` or `NotSaved`: keep `plan.kept` as the kept list, and compare `read_body` with the plan. The job itself only checks
   head, eyes and hair on screen, not clothes.
7. The way back is `change.way_back()`. For everything at once: `Undo` with the first copy as `before` and `job.after()` as `after`.

The job's own messages speak of "the old look" and "this person". Show your own sentences for codes.

## Why swap::Job, and not hash::Job

- **Sliders:** `hash::Job` can't carry them. No part takes any of the 438 slider pieces, it has no "take out and put nothing in",
  and it does not know that sliders go before hair and beard.
- **Outfits:** `hash::Job` puts single pieces on. The other clothes stay on, it takes 32 pieces at most, and it refuses tights
  with underwear, the one pair that shares a slot. `Piece::entry` is still what `hash::check_entries` accepts, if one piece is wanted.
- `swap::Job` writes any wanted state through its `Undo` request: all or nothing, checked by reading back.

## Outfits: what goes on

Save Garage puts a code into a saved outfit slot. Ace puts it on, so it follows `npcdress.plan()`, Save Garage's own way to change
clothes over a look: all clothes come off, the code's go in where the first garment was, everything else in the list stays.
Kodak's chain and Niko's extra pieces stay on unless a new garment takes their slot. A saved outfit that is on is not changed;
the character wears the "outfit worn" list afterwards. Make-up, nails or tattoos that only that saved outfit has go off with it, and
the preview says so.

Pieces are left out one by one, and every reason has a sentence. The checks are those of `outfiteditor.garment()` with "allow
pieces the game hasn't given" on, as the page's import does.

| Different from Save Garage | Why |
|---|---|
| Written into the outfit worn, never into a slot. Name and flag are not used (`fit()` is there for later) | The outfit worn has neither |
| A bad piece is left out, the rest goes on. Save Garage refuses the whole outfit until it is fixed in its editor | Ace has no outfit editor |
| Two pieces for one slot: the first one stays | The same |
| Child pieces are always left out | Ace's rule |
| Pieces of the bare body are always left out (`catalog/bare.py`) | Ace's rule: nobody is made naked |
| Car parts and codes of versions are left out | They are no clothes |
| Face, hair, body, tattoo and slider pieces in an outfit code are left out. Save Garage would put them into the slot | They belong to the look. The game's own story outfits hold some |
| Pieces for the other body are also refused when only the hash list knows it. Save Garage lets those through as "untested" | They can't fit |
| A piece no list knows needs the player's yes. Save Garage turns its switch on by itself | The player decides |
| Nothing is added to the wardrobe, and no "worn" mark is set there | The plugin does not write wardrobe rows |
| A version Save Garage would ask about ("worn in a way this save hasn't shown") goes on without a question | Only versions the game never writes are refused |
| A version the item list knows is allowed, also when Save Garage has no data for the piece and calls the version wrong | The list has it from the game's own data or from a save |
| An empty outfit code does nothing | It would undress the character |
| The names and the wardrobe of the save are not known here, so its own slots for garments are not either | `swap::State` does not have them |

**Hats, glasses and headphones** (`hash::worn_place`) are in no outfit and use none of Ace's places: the game keeps what is worn in its places 0, 1 and 22, and takes it
off at every load. A new one goes into `change.carry`, which `change.request()` hands to `swap::Job`: it is put on the person only. The preview counts it as "comes off
at every load", and a line names what to put on again. One that the outfit worn has already stays in it; what other saved outfits have makes no difference. (Before, they were written into the outfit with a place, as
Save Garage does. The real game doesn't keep them that way. `diff_test.py` still checks that everything else stands where Save Garage puts it.)

Pieces that need one of the 23 places get an empty one, in the order of `swap/` and `hash/`. When there is none left, a place is
used again only if Ace filled it (it is in the kept list, or it is a slider piece), no list of either character uses the piece,
and every list could be read. Places 0, 1 and 22 are never touched. What gets no place is in `will_not_stay`.

`kept` gets the pieces that have a place, and clothes only this list knows to be clothes. That way the place is given back
later. The other side of it: when the character's own look is put back, `swap::Job` takes these pieces off, like a custom hash.

## What is worn, as a code

The outfit the game shows (the active one, or the outfit worn when that is empty), clothes only: Save Garage's `is_clothes`, and
clothes only Ace's lists know. No face, hair, body, tattoos, sliders or child pieces. Flag 0 and the name "Outfit" (`cbe62f7c`), as
the page does for "from what is worn", so there is nothing to fit on the other side. Save Garage only leaves out the pieces of
another person's look; Ace also leaves out the character's own face and hair pieces.

The hat, glasses and headphones that are only on the person stand in no list: give them to `export_outfit` as `carried`, or the code is without them.

## Body sliders

**The app's slider list has another order than `codes::body_sliders()`.** Never pass a number from one to the other: use
`codes::find_body_slider(id)` with the id in `app/src/sliders.inc`. The steps of each slider are the same in both.

35 sliders, the same for Lucia and Jason, all in `codes::body_sliders()`. They live in every look outfit (the lists with a head),
never in the outfit worn or a saved outfit. `read_sliders` shows the first look outfit, as Save Garage does.

| Different from Save Garage | Why |
|---|---|
| An amount of 0.0 is "no piece". Save Garage writes a piece for 0.0 | Neutral is the same, with nothing to load or store. A code with 0.0 in it comes out without it |
| A pasted code sets exactly this body in every look outfit. Save Garage changes only what differs from the first one | No old slider stays behind in another look outfit |
| One look outfit without a body, or any list that can't be read, stops it | All or nothing |

All 438 pieces were loaded in every scan of the item list. 399 need no place ("Saves" or "Should save"). For 39 it is not known,
15 of them 0.0 steps Ace never writes; the others get a place.

## Which code is it

Outfit, body, car, hash, another Save Garage code (Studio presets), broken, or nothing. A car code is read and summed up, and
always ends with "Cars are not in Ace yet." A plain word is only called a hash when the lists know it.

## Tests

- `share_test`: the rules one by one, all sliders and steps, and how long it takes.
- `game_test`: outfits and bodies on and off again exactly in the pretend game, five changes in a row and back in one step, a
  save and a load, and every game call failing once.
- `attack_test`: broken lists, hostile texts, damaged codes.
- `diff_test.py`: against Save Garage's functions, with every outfit it knows, the codes players posted, every code in `ref/`, and
  thousands of random ones.

Not tested: the real game. The checks against consoles ("hides an outfit", "gone after a load") are Save Garage's and come from
consoles, not from the PC.
