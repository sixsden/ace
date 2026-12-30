# swap: put on another person's look

Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)

This is a modified version of parts of Save Garage, rewritten in C++ for Ace. It is not the official Save Garage, and
NotHGM does not make, check or support it. Licence: GPL-3.0, see `LICENSE`, `NOTICE` and `NOTICE-Z-ROX.md`.

## What it does

1. **Plan** (`include/ace/swap/swap.hpp`). You give it what the character has now, a person, and which parts are ticked
   (face and make-up, hair, body and skin, clothes). It returns the full change: the new list for every outfit, what gets
   stored in which place, what is taken away, and warnings in simple English. It touches nothing.
   One difference to Save Garage: it files some tattoos of the body (`cb2d9dcc`, `ec17d8c8`) under the face and some face paint under the body. Here the
   game's own category decides (`catalog/spots.py`): what is on the face goes with the face, all other tattoos with the body.
2. **Steps** (`include/ace/swap/live_steps.hpp`). `Job` carries a plan out in the running game. It knows no natives:
   the plugin implements `Game`. If a step fails, the state from before is put back.
3. **People** (`src/people_data.inc`, generated). 1,532 people: 676 for Lucia, 856 for Jason. One row per person *and
   variant*, so "Nine1Nine dancer variant 5" has her own head, not the head of the model.

```cpp
ace::swap::Request r;
r.person = "s_f_y_aa_dancernine1nine_00_face5";      // all ticks on, like Save Garage
ace::swap::Job job(game);                            // game: your implementation of ace::swap::Game
job.start(ace::swap::Who::Lucia, r, now_ms);
// every script tick:
job.tick(now_ms);
if (job.phase() == ace::swap::Job::Phase::Ask) { /* show job.plan().will_not_stay, then job.answer(true or false) */ }
```

If custom hashes are on, put them in `r.custom` (see `hash/README.md`). They go out with the parts the look replaces;
without the list Ace leaves pieces it does not know in, and two heads in one look are a broken face.

Use **one** `Job` for all swaps: it keeps the pieces of the look that is on loaded until the next look is on. Keep
`job.before()` and `job.body_before()` of the first swap for Undo, and `job.after()` of the last one. Fill
`State::carried` and `State::other_uses` completely: a stored piece that is in no list there counts as unused.

## The three old bugs

| Bug | What prevents it |
|---|---|
| Broken faces | `check_face` finds missing and mixed pieces. The job reads the face back before it writes anything, and reads every list back after. |
| The wrong person's face | Heads belong to a person and variant. The tests swap to every person and check the head, and the job refuses to write if another face shows up on screen. |
| "Has no face" for people who have one | Not loaded in time says "Couldn't load this person. Try again." Eleven people really are missing from the data. For them it says that Ace does not have the face, not that they have none. |

## How the steps run

check, copy for Undo, plan, ask if something will not stay, load the pieces, try the look on, read the face back,
**write everything and take the barber's haircut off in one tick**, wait for the save. Nothing is written before the face
on screen is right.
When the game does not let go of the barber's haircut, the note about it is replaced: one sentence, that it may come back and what to do then.
Ends: `Done`, `NotSaved` (on, but the player has not saved), `Stopped` (nothing changed, or put back),
`Broken` (could not be put back: "Don't save. Load your last save.").

What the steps watch out for in the real game (`test/live_test.cpp` has a test for each):

- **A save at any moment.** New pieces are stored first, then the outfits that need them, and old ones go last. A save that
  began before the last write does not count as "saved". Only when a look takes over places of the look before can a save
  in the middle of that one tick miss a small piece. Undo can have the face among those, so it always asks for a new save.
- **Pieces that are not loaded.** The game drops them from an outfit without a word. The job checks all of them, old and
  new, right before it writes, and changes nothing if one is missing.
- **Another save or character.** The old body goes back on only if the new look is still on screen. The haircut is
  touched only while the right character is played.
- **Custom hashes, also unknown ones.** If one that should be gone is still on screen, nothing is written.
- **A person who is still dressing.** After a failure or Cancel the job waits for that before it puts the old body back,
  and it dresses nobody while the game is saving.
- **The game writes down a look that is only being tried on.** Then the job says "Don't save. Load your last save."
- **The game answers a new look by changing something itself** (its own copy of the look made anew, a hat written into
  place 0). `only_the_game()` tells that from a real change: the same pieces in the base look and in the outfit that is on, and no
  stored piece an outfit needs gone. Then the job reads and plans again, at most three times, and goes on if the same look comes out
  and nothing more is lost than the player agreed to. Anything else stops it. The log always says what was different ("changed
  after putting it on: ...") and why it stopped ("stops: ...").
- **A piece that is only still there.** After Undo, or after another person, the game still has a head nobody holds any more. It takes it into a list and drops it from the
  person a second later. `loaded()` can't show that, and a face comes with one outfit only. So the game side remembers which outfit really brought a piece
  (`came_with()`, `request_bringer()`), and the job asks that one first and counts only that as holding it. In the pretend game 134 of 1398 people were refused the second time without this,
  with it nobody (`actions/test/again_test.cpp`). It counts for the time since Ace started.
- **Hats, glasses and headphones** belong to the game: it writes what is worn into place 0, 1 or 22 itself, and a load takes them off.
  They are in no outfit and in no place of Ace's (`Plan::carry`, `Request::game_keeps`). Undo and a failure wear the old one for a
  moment, so that the game has it again. If that does not work, the message says so. A piece in such a place that outfits need is no
  hat: it is not worn to get it back there, and the message says that it has lost its storage place.
- **A place is taken when Undo wants it back.** The piece gets another one, also one that this Undo gives back. If there is none, it is in `will_not_stay`.
  With too few places the less important piece goes without, as in every swap (`importance()`: head, eyes, hair last). `Request::store_too`: pieces that need a place, any.
  `Request::fixed`: stored pieces that never give theirs up, because somebody else stored them or nobody could bring them again.
  `Request::gives_way`: pieces that only saved outfits use. They give theirs to a head, eyes or hair that would have none, never to anything else.
- **Somebody really changed the clothes or the look.** The job stops, and the message says that the old ones are still on the screen
  (`shows_the_same()`).

What the plugin has to do is written at each function of `Game` in `live_steps.hpp`.

**A stored piece must be complete.** The game stores a piece without what it only has from its template, and then it can't be
drawn after a restart. `live/` fills that in when it stores (`live/src/stored.cpp`). `Game::stored_piece` says how the stored
copy is: head, eyes or hair that would not show means everything goes back, small gaps are only in the log. A piece that is
already stored broken can't be mended by putting the same look on again: Undo, save, start the game again, then put it on.

A stored piece that can't show after a load is taken out by `Keeper`, loaded with somebody who wears it, and stored again in
full. If the game still has the broken copy after that, `Keeper` puts it back in the same tick, so no save misses it, and says
what to do. After a start the game probably always has it. It says `Repaired`
only when the body shows everything. Show the player `message()`. (Not tried in the real game yet.)

`Game::drawn_piece` says if the copy that the game draws is one of those. `Job` asks it before it dresses anybody and refuses
with a sentence that helps. One stored piece can sit in two places (seen in a real save). The game never stores it a second
time, so Undo and putting back store it once.

**A full wardrobe.** A stored piece that no outfit uses may have to give up its place. If the game then refuses to store it again,
that is no broken look: the job and Undo go on without it, the place stays empty, and the message says how many stored pieces are gone. The same for a piece that the game answers "yes" for
and does not store, while it is still loaded: it needs no place. Never for a head, eyes or hair.
A piece that an outfit needs still stops everything, as before.

`Keeper` is for after a load. The game reads outfits before stored pieces, so a look can be incomplete for some seconds.
It writes the missing pieces into the outfits. In the real game a tattoo never stayed there that way, and "Put on" worked at once: that dresses the person
first. So `Keeper` does the same now, for everything that is off in one go: at once with a piece in `on_first`, else after two writings that did not hold. One piece that can't go
on stops nobody else: the rest goes into the outfits and on the person, and is looked for on the person (`unseen()`), not only in the lists. (That the game takes a
piece out again because nobody wears it is read from the log, not seen.) `lost_place()` says that a stored piece is out of its place for good: that is damage.
If a saved outfit is the one that is on, the person is dressed from it too, unless the player has changed it since.
The outfits that are not on get their stored pieces back too (`others()`), at most three writings; what still lacks there is in `left_out()`. For all this the
Keeper reads with `read_lists()`: right after a load an outfit can be quite empty, and `read_state()` calls that "not there yet".
An outfit can still list a piece that never had a storage place and is not loaded. The game takes no outfit with such a piece, so the head and the
eyes stayed off because of it. `Keeper` leaves it out after 2.5 seconds, only where something else has to go back in, and names it in `gone()`: it
can't be brought back by anything here. Never a head, eyes or hair, and never a stored piece. One that had a place counts as missing, and Ace says so.
Whether the real game leaves such a piece in the outfit after a load is not known.
While it has a piece out of its place `out()` is true: then it has to be ticked until it is false, whatever else happens. `cut_short()`
says that it could not finish because the character was not free, so a later try makes sense. The time in which it has to wait (a cutscene, a mission, the other character, a pause)
does not count, also when nobody ticks it meanwhile. `PlayerChangedIt` is neither a success nor a failure: somebody else has changed the look, so make a new target and look again.

## Where it differs from Save Garage, and why

The lists and their order are the same. These things are different on purpose:

1. **Places.** A piece the item database does not know survives a load only in places 0 to 22. Ace never plans 23 or more,
   and never uses 0, 1 and 22 (worn hat, glasses, headphones). It takes any other empty place, not only 12 to 21, moves
   nothing, and also stores hair colour, brows and the like.
2. **Too little room.** The plan names the pieces that will not stay, before anything is written. Head, eyes and hair get
   places first. If those do not fit, the swap is refused.
3. **A saved outfit is on.** Its clothes are copied to the worn outfit first. Otherwise the clothes would change too.
   Switch: `keep_clothes_worn_now`.
4. **Niko.** A fourth outfit with a head gets the normal rule, or the old face would come back with it. Sweat, dirt and
   the director rows are not written.
5. **Left out.** Phil Jr. (`phil_jr`), because the model is a child. `alien_npc15` is not offered, as on Save Garage's page.
   Genitals and pubic hair (`catalog/generated/left-out-body.tsv`): seven of the men had them in Save Garage, here nobody brings any.
   Seven people brought two bodies there, from two outfits of their wardrobe with the same skin. Here they bring the first one (`SECOND_BODY` in `tools/make_people.py`).
6. **Own skin** ticked for a person who brings no skin is ignored, not refused.
7. **Undo** puts back every list and haircut row exactly, and the same pieces are stored. One that both looks have stored stays where it lies now. Things the game stored since stay. A piece that is
   stored already keeps the place it has now, even if it had another one then: which place it is says nothing, and a made piece can't be moved.
   "Put it back anyway" is kept.
8. **The player's own head is in the worn outfit** (Jason, rare). SaveGarage refuses the swap, because his own brows would
   stay next to the person's. Ace takes them out and goes on.
9. **An empty saved outfit is on.** The game shows the worn outfit then, so that is what Ace keeps.
10. **An outfit cannot be read.** No storage place is given back, because that outfit may still need it.
11. **Not here:** body sliders, looks by code (`hash/`), "write anyway" when the save could not be read, and "Redraw the hair
   colour and body": SaveGarage offers it for the Vicki look only, and it changes a save file in a way that may do nothing live.

The plugin must also leave the haircut row alone and stop when that row has rows of its own under it, as SaveGarage does.

## Tests

`build.bat` builds and runs everything (about three minutes). `build.bat full` runs the long comparison (about ten minutes).
`build.bat only` just builds.

- `test/swap_test.cpp`: the rules above, and a clean swap to every person.
- `test/live_test.cpp`: the steps against a pretend game. Every single call is made to fail in three ways.
- `test/diff_test.py`: list by list against Save Garage's own engine, on copies of real saves and
  on made-up lists. Needs `ref/` and saves of your own in `saves/`.

The pretend game behaves the way the real one was seen to behave.

## Where the data comes from

The names are Save Garage's without ", young": the game's "y" is a grown person. Where two people had the same name then, the second is "... (F) 2".
`tools/make_people.py` builds `src/people_data.inc` from Save Garage 1.69.1 (GPL-3.0). Model names and the list of child
models come from VANTA / Modmee Character Editor 11.20 (GPL-3.0), the list of child pieces from Z-ROX by KLVS and Z-ROX
(GPL-3.0-or-later). To build it again: `python -I -B tools/make_people.py`.

Whoever gets a copy of Ace with this library in it must also get the source under GPL-3.0, with both notices. Ace's own
credits page has to show the "Based on Save Garage" line, say that it is a modified version, and credit KLVS and Z-ROX.
