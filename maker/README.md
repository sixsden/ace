# ace_maker

New looks for clothes. The game stores a copy of a piece in a free storage place, Ace gives the copy another pattern (or, for a piece
without a pattern, another palette with its three numbers) and a number of its own, and hands it to the game's list. From then on it is a
piece like any other: outfits can use it, and the game saves it.

License: GPL-3.0, like `hash/` and `actions/` (see `LICENSE`).

**Status.** The tests use a pretend game. The way it uses was proven in the real game with small test plugins. What exactly is proven is listed below.

    maker/build.bat [LIBS]                 builds and runs all tests. LIBS: where live, swap, hash, actions, catalog are. Default: beside this folder
    maker/test/break_it.bat LIBS WORK      puts 51 mistakes into a copy of the code, one by one, and looks if the tests notice

## The parts

| target | what it is | needs |
|---|---|---|
| `ace_maker` | the maker (`maker.hpp`) and the interface to the game's own step (`engine.hpp`) | `ace_live` |
| `ace_maker_menu` | `menu.hpp`: who may get a new look, whom to load for it, from the item list and the hash table. `steps.hpp`: the calls in the right order | `ace_actions`, and `catalog/items.cpp` in the program once |
| `ace_maker_vise` | `vise_engine.hpp`: finds the step in the running game, checks the build first | `ace_live_vise` |

## Interface

    ace::maker::Options o = ace::maker::options(table, index, pieces,      // refuse, of_the_game, wearers, originals
        [&](uint32_t piece, uint32_t pattern) { return list.fit(piece, pattern).no == ace::patterns::No::fine; });
    o.folder = ...; o.log = ...;
    o.lender = [&](uint32_t palette) { return /* a piece that has this palette */; };
    o.wait   = [&] { return session.busy() || !session.status().wait.empty(); };
    ace::maker::Maker maker(natives, session.game(), engine, std::move(o)); // after the Session, destroyed before it, script tick only

| call | what it does |
|---|---|
| `id_of(choice)` | the number of the new piece. The same choice gives the same number, on every PC |
| `count(who, choices)` | reads only. `text`: "This uses 2 storage places. 5 are free." or why not. `lines`: the same for each choice |
| `make(who, choices)` | 1 to 20 pieces, all of them or none. Then `reply()` until it is not `Working` any more |
| `remove(who, ids)` | empties their places. Refused while an outfit or the character still uses one |
| `unused(who)` | made pieces that take a place but that nobody uses |
| `made(who)` | made pieces in the places now, also after a restart, from another PC or without Ace's file |
| `choice_of(id)`, `stand_in(id)` | what a piece was made from. Any thread |
| `dont_save()` | not empty: show it large, and give it to `session.hold_still()` |
| `blocked()` | an error happened inside the game: nothing more is made until the game is started again |

A `Choice` is `{original, pattern}`, `{original, 0, palette, {n, n, n}, lender}`, or for eyes `{.original = eyes, .picture = iris}`. One of the three, never two.

**The number.** The first 4 bytes of SHA-256 over `ace-piece-2|original|pattern|palette|n|n|n|00000000|0`, fixed for all versions of Ace. If the number
is one Ace knows from the game, or belongs to another made piece, the choice is refused. There is no second try, because then the same choice
could get two numbers. With one pattern on all 34,707 originals no number hit a piece Ace knows and none came twice.
For eyes with another iris the text is `ace-piece-3|original|picture`, the picture with 16 hex digits. With all 14 irises on every pair of the item list
none came twice and 2 hit a piece Ace knows: those two are refused.

Ace knows the numbers of the item list, of the hash table and of the project's scan of the running game (`src/scan_numbers.inc`). **It does not know
every number the game has.** If 4,000 were missing, the chance to hit one would be about 1 in a million for each new piece. If the game
has its own piece loaded then, Ace sees that it is another one and refuses. If the game loads it later, its list keeps Ace's piece under the number
(so in the pretend game), and whoever should wear the game's piece would show Ace's. After a new scan or a new item list run
`python -I -B make_numbers.py`.

## The calls the menu makes

Every tick: `session.tick(now)`, then `maker.tick(now)`. If `maker.dont_save()` is not empty: `session.hold_still(maker.dont_save())`.

**After every load, before the Session is asked about clothes:** `maker.made(Who::Lucia); maker.made(Who::Jason);`. This finds out what the
save brought. It costs one look at each place. A number nobody knows costs one search through all originals, once (0.1 s and more for each).

A made piece needs a storage place, nobody in the game wears it, and the Session knows neither. So putting things on, taking them off and Undo go
through `steps.hpp`, which makes the calls in the right order.

    ace::maker::Steps steps(session, maker, table, index);     // destroyed before both
    // every tick, after the other two: steps.tick();

| the player | the call |
|---|---|
| looks at a pattern | `steps.count(who, choices)`, show `text`, ask |
| says yes, or changes it again | `steps.look(who, choices)` |
| puts on **any** other piece | `steps.put_on(who, picks)`, not `session.put_on` |
| takes something off | `steps.take_off(who, kits)` |
| Undo | `steps.undo(who)` |

Then show `steps.reply()` until `steps.busy()` is false. It can be `Asking` like the Session's own: `session.answer(yes)`.

What it does, for whoever wants to call the parts:

- **All places full, and a game piece goes on over a made one.** The Session alone would not use the made piece's place, and the new piece would be
  gone after the next load. So the made piece comes off first, its place is emptied, and then the new piece goes on and gets that place.
- **All places full, and the look is changed again:** the same. `count()` says "This uses the storage place of the look that is on now."
- If it fails after that, the first look is made again and goes back on.
- If another save is loaded in the middle it stops, and leaves that save alone.
- All of this is one piece of work for the Session (`work_begins`): a save of the game in the middle is no finished look.
- In these two cases Undo needs two steps to the look before, because it was two steps.
- **Undo** makes the pieces again that the look before had (`session.undo_needs(who)`), then `session.undo(who)`, then empties what nobody uses.
  The number is the same, so the history fits.
- `steps` does nothing for the Session's other buttons (another person, own look, everything off). With all places full those can still say that there is
  no room. When one of them is done, call `maker.remove(who, steps.idle(who))`, or a made piece keeps its place for nothing.
- **`idle(who)`** is `unused(who)` without what the Session still wants to put back on after a load (`session.wanted_back(who)`). A "no" or a failure takes away only what
  this action made. So the question "Put it back on?" stays true.
- **The original is in a storage place** (an outfit code brought it, for example): the game keeps no second copy of it, so the look can't be made beside it (it can when Ace puts the piece together itself, `whole_copies`). Undo then takes the original
  off first, makes the look before again, and undoes both steps in one go (`session.undo(who, true)`). If the making fails, or the player says no, the original goes on again and nothing has changed.
  What somebody else changed between the two steps is in neither of them: Ace asks before it takes such a thing off.
  When another outfit uses the original too, its place never gets free: then Undo says no, and why.
- **Limit:** Undo needs a free place for such a piece. If all were filled with other things since, it says "Undo can't make the piece from before again.
  This needs 1 storage place, and none is free. ..." and changes nothing.

In the tests the exact start comes back (outfits, places, body): for both characters after a changed look with one free place, also after a save and a restart.
`remove()` is only for pieces nobody uses. Its answer says why not: worn, not made by Ace, in no place, or can't be read right now.

## Eyes with another color

A pair of eyes is a piece of the layer ea24b45e. In each of its versions the first file is the eyeball, made for one head, and the second is the picture
of the iris. All 2,110 pairs of the game share 14 irises (`irises.hpp`). There is no color value in them. So another eye color is a copy of the pair **that is on**
with another second file: it fits every head, because the eyeball stays.

- All versions get the new iris, also those only a template has: in 1,824 pairs a version of a template has another iris than the pair itself.
- It needs `whole_copies`. Without it nothing is made: the versions would come from the template after a load, with the old iris.
- Copies are always made from the original, never from a copy. Wanting the iris the original has itself is no copy: `make()` says so, the answer begins with
  `kSameEyes`, and whoever asked puts the original on instead (`PatternWork::eyes` does).
- `picture_of(id)` reads the iris of a loaded pair out of the game, along its templates. 0: it can't be read.
- Only pairs of the kind "Eyes" in that layer, for the right character. No eye caps (f87ba513), no child's eyes, no patterns and no palettes.
- **Nobody goes without eyes.** So the pair that is on is never taken off to get its place: one free place is needed for the change. Afterwards a made
  pair from before has given its place back, and the original too, if Ace can load it again. Undo swaps the two and needs no free place, but an Undo
  that has to make a color again needs one.
- The line in the file of made pieces has the iris at its end. Lines of clothes are as they were. An older Ace leaves the lines of eyes out, and would
  take such a pair in a storage place for a piece it doesn't know.
- `swap::role_of` and all that `swap/` says about a piece must know a made pair as eyes. Set it with the other two, and take it away before the maker is destroyed:

      ace::swap::set_made_eyes(&ace::maker::Maker::made_eyes, &maker);

**Untested in the real game:** all of it. What is known: Save Garage changes the same file in a save. Open is above all whether the game loads the picture of an iris that nobody
near the player wears.

`test/real_eyes.inc` has 42 real pairs with their templates for the tests, made by `test/make_real_eyes.py` out of the scan of the running game.

## What actions/, hash/ and catalog/ must know

All of this is in the code here:

- `items::Index::find(id)` and the rows of `hash::Table` answer for a made piece with its original: name, kind, slot, layer, area, who.
  Set it once, after both are open:

      table.set_made(&ace::maker::Maker::made_from, &maker);
      index.set_made(&ace::maker::Maker::made_from, &maker);

  Set both to `nullptr, nullptr` before the maker is destroyed.
- **`index.at(row).id` is then the number of the original.** Whoever asks "is this one of the game's numbers?" has to compare it. (The maker's
  own rule did not at first, and then refused to make a piece again.)
- `hash::place_need` says Yes: only the place keeps a made piece. It never counts as the character's own piece, even if the original is one.
- `Session::sort_of` does not remember "unknown": the piece may be known a moment later.
- `Session::undo_needs(who)` is new. It reads the places at that moment, so not every frame.

The history and the "Saved." check need nothing else: tested with the real Session on the pretend game. The keeper puts a piece back that fell
out of its place only while the game still knows it (read in its code, not tested here). After that only `maker.make()` can bring it back.

## What is refused

- hats, glasses, headphones and masks: the game moves them between storage places by itself. Checked by the item list and by the piece itself;
- pieces of children, animals and cars, the bare body, pieces of the other character, pieces Ace made itself;
- pieces marked with a752f342 and 3cb0712c, 92501c6a, 5c535057, 39fc8baa, aa9decef (the notes name them), and pieces with data the game makes while it runs;
- a pattern the game does not have, and colors on a piece that has a pattern (they do nothing there, seen in the real game);
- a piece whose original is in a storage place itself: the game keeps no second copy. (Not with `whole_copies`, and Undo goes round it, see above);
- 8 pieces of underwear that would lose their shape or pictures in a save;
- underwear, bras, bikinis and swimsuits with a pattern the pattern list does not allow there (it may be see-through). The maker asks the list itself, so a typed
  number or a shared code can't get around it. Without the list these get no pattern at all;
- a number whose storage place holds something else;
- too few places, a list of pieces that is almost full, a build Ace does not know.

People who wear a piece are only loaded, never put anywhere, and only those `actions::Pieces::offered` allows.

By the lists 26,358 clothes may get a new look (Lucia 14,154, Jason 12,781, some fit both). That is not proven for each: a piece is looked at
once more when it is loaded.

5,548 of them are not known to have a shape the game can draw. The Session takes nothing off for those, so the old piece would stay on.

**The page should only offer patterns that some piece of the game wears.** 3,006 patterns are on no known piece. And a pattern does not work
on every piece, see below, so the page can't promise a result.

## What it writes

Only into the copy in the storage place: average color (cleared), pictures and layer of its versions where only a template has them, pattern,
palette, numbers. The new number comes last, so a save in the middle holds the untouched original. Every value is read back. **Nothing is
written into the game's list, its originals or their templates.** After a failure the old values go back in the other direction, the number first.
When the game saves in between, the maker waits, and says "save once more" if that save could have an extra piece in it.

**Keep the files.** `<folder>/<files>-made.txt` and its copy `<files>-made-copy.txt` say what each piece was made from. While a piece is in a
storage place, `made()` can find that out without them. Once its place is empty nothing else knows it, and Undo needs it. One file is enough: the
other one is written again at the next start. A file that another program holds is never
written over: Ace reads it again every 5 seconds and adds to it then. `learn(choice)` tells the maker what the page My patterns knows.
If both are gone, Undo can't bring such a piece back; it says so and changes nothing. Every line proves
itself by its number, a damaged one is left out. No place is emptied while the files can't be written.

**"Don't save. Close the game."** only comes when a place may hold something half done, or after an error inside the game. If the player drives off or switches while
Ace is at it, whole new pieces can stay in their places. Ace then says so, and they can be emptied later.

## Open questions

**4 of 6 versions of a saved made piece lack one or two small lists.** Most likely that is the game, not our copy: its save writer seems to put the versions of the
templates into the saved piece, but not to add a template's lists to a version the piece has itself. The saved copies show it: 9d8d8d2a is
exactly what that rule gives (missing: links and hide masks in 44e21c90, 0ca9532a, 9e1e338d, f75298dc; the two whole versions come from the
template ec440259). 9d8d8d2a was seen after a restart and nothing showed through.

The saved games that were looked at do not prove the rule: some stored pieces lack the lists of their templates, others have them.

**Can it be completed before the save?** Not the way it is done for stored pieces: a list needs new memory and new pointers, not one value.
With `Options.whole_copies` it can: Ace puts the piece together in its own memory with everything the templates have, hands that to the game's
add step, and then the game's own native stores it. Nothing is written into the game's memory, and the save has all lists. All tests pass both
ways. Ace switches it on with `complete_clothes` in `ace.ini`. The lists come together as for normal clothes (`src/complete.hpp`), and the link to the
template stays. A made jacket (171e9872 with pattern c27b2216) was seen complete in the real game, in the save and after a restart. Extra textures of a kind Ace
doesn't know stay out, and the rest comes along: the log says "A save will lack: extra textures in ...". A version that has them in the nearest template stays
there. A piece with a list in an odd order is made the way from before, and the log says why.

To try it there: pants 052e6d72 with pattern f5dc2c7d, count, make, put on, save, restart, then compare the lists of
9d8d8d2a in the copied save (`hide masks` and `links` should be in all 6 versions).

## Seen on the way: two pants (not about made pieces)

With the real tables the Session leaves Lucia's old pants on when new ones go on, if `hash::Table::item_slot` knows no slot for the old ones.
That is so for 1,121 of her 1,307 pants in the item list, for the game's own pieces too (`session_test two-pants`: 43bcf80b over 00001afc, both
are in the outfit then). Seen in the pretend game only. What the real game shows is not known. It belongs into `actions/` or `hash/`.

## Proven in the real game (with small test plugins)

- pattern f5dc2c7d on vest 858eaa22, gloves 3d087751 and pants 052e6d72. The pants were also saved and there after a restart;
- pattern 0e666096 on vest 858eaa22 and gloves 4146e0e7, but **not** on gloves 3d087751 and pants 052e6d72;
- pattern 826b2ca0; palette 05317603 with 156, 156, 156 on gloves 3eb23070.

**Untested:** Lucia, several made pieces at once, every other piece and pattern, helmets, `whole_copies`, and the way this library leaves the templates alone.

A save with a piece from those tests is known too: their numbers were made a little differently, and `made()` tries those ways as well.
