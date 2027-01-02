# Ace actions

What the menu's buttons do on Lucia and Jason: put a piece on, take it off, become a person, own look, piercings out, undo.
It also watches the saves and tells the player the truth about them. It draws nothing.

Every test runs against the pretend game of `facetest/test`. That one copies what was seen in the real game: a save is loaded
twice after a start, the game saves a piece without what it takes from its template (so eyes can be gone afterwards), and a piece
nobody holds disappears within a second. What else the real game does is not known.

Uses `live/` (the game), `swap/` (people), `hash/` (single pieces) and `catalog/` (names, and who wears a piece). `swap/` and
`hash/` are based on Save Garage by NotHGM, GPL-3.0. See their README files.

## Build

    actions\build.bat          build
    actions\build.bat test     build and run all tests (a few minutes)

In another CMake project: `add_subdirectory(../actions actions)`, link `ace_actions`, and compile `catalog/items.cpp` once.
`-DACE_LIBS=folder` builds against other copies of `live/`, `swap/`, `hash/`, `codes/`, `catalog/` and `facetest/`. `app/` uses all this.

## How the menu uses it

Everything is in one header, `include/ace/actions/session.hpp`. Script tick only, one thread.

```cpp
ace::actions::Session s(natives, table, &index, {.folder = folder, .build = "1.0.2.1", .hidden_people = false, .log = log});

s.tick(now_ms);                    // every script tick, first of all. ALSO WHEN THE MENU IS CLOSED:
                                   // it watches saves and loads, and puts back what a load has lost
s.show(menu_is_open);              // closing stops what has not written anything yet

Reply r = s.put_on(who, s.pick(who, item.id, version));      // from the item list
        s.put_on(who, s.pick_hash(who, part, hash, slot, version, anyway)); // from the hash page
        s.put_on(who, {a, b, c});  // several in one step, one per part or slot
        s.take_off(who, kit);      // what was there before comes back
        s.become(who, person.id, parts, keep_own_skin);
        s.match_body(who);         // "Match body to head": both halves of the body in the skin tone of the head that is on
        s.skin_tone(who, kit);     // one skin tone for the other, on any look. 0: the normal one of that look, for Lucia's own look none. s.tone(who) says what is on
        s.become_and_match(who, person.id, parts); // and both in one step. Untested in the real game
        s.own_look(who);  s.piercings_out(who);  s.undo(who);
        s.remove(who, {kit});      // anything the character has on, whoever put it on
        s.clothes_off(who);        // all clothes, after one question. Underwear stays
        s.spare_off(who);          // empties the places of what is stored and not on (`Wearing::spare`), after one question
const Wearing& w = s.wearing(who); // everything that is on: what, by whom, does it keep, can it go and why not

r = s.reply();                     // until it is Done or Failed
if (r.how == How::Asking) ...      // show r.text and "Yes" / "No", then s.answer(true or false)

Can c = s.can_go_on(who, item.id);  // for every card, every frame: c.now, else c.why. c.on: it is on. c.stays false: no place is free, a load takes it
const Status& now = s.status();    // what is on, places, can_undo, "Don't save", news. Any number of times
```

| In `Status` | What to do with it |
|---|---|
| `dont_save` | Show it large, also with the menu closed, until it is empty |
| `wait` | "Wait a moment before saving." Show it until it is empty |
| `notices()` instead of `status()` | The same warnings and news without reading the outfits. For every frame of the closed menu |
| `news`, `news_text` | The number went up: show the text once. "Saved." comes long after the button |
| `ready`, `why_not` | Buttons grey, with the reason |
| `only_undo` | "Don't save", and nothing but Undo starts. Damage that came with a save does not set it |
| `look[who].on` | What Ace has put on and what is still on, with version. `custom`: typed as a hash |
| `look[who].free_places` | Places Ace may use. **Never count the empty ones of all 23 yourself:** 0, 1 and 22 are the hat, glasses and headphones being worn |
| `look[who].note` | Show it: Ace can't tell which save this is, the face or eyes are missing from the save, or the player has to play this character for a moment |
| `look[who].offer` | A question that can wait: clothes that were on are off after this load, and still stored. `give_back(who, yes or no)` is the answer |

**Hats, glasses and headphones** (`Can::again`, `Piece::again`): the game takes them off at every load and keeps them in its items menu. Show
`kAgain` ("After loading, put it on again in the items menu.") on the card and on Wearing. They need no storage place. Undo puts the old
one back. If there was none before, the new one stays in the items menu, and Ace says so. It was seen once in the real game with one cap;
glasses and headphones go by what the saves we looked at have in these places. About a thousand have no known layer in the lists. For them the kind
decides (hats 0, glasses 1, headphones 22); that the game does the same with them has not been seen. When Ace asks something else before a look, the lines name each new one too; a hat alone is no reason for a question.
In a `Planned` they are in `carry` (and in `load`), not in `after`.

**The log** has for every action what was asked, all places and the outfit before and after, each field that is another one now, and the sentence at the end.

A new action is possible as soon as the one before has said "On." It does not have to be saved first.

**Outfit codes and sliders** come from `share/`. It plans, `change()` does the rest:

```cpp
s.change(who, [=](const State& now, hash::Earlier kept) {    // is called more than once: capture by value
    const auto p = share::plan_outfit(lists, now, outfit, {.kept = kept});
    return Planned{p.can == share::Can::Yes, std::string(p.problem), p.change.after, p.change.load,
                   p.change.will_not_stay, p.kept, p.lines};
}, "Outfit code");
```

**Another plugin that changes clothes:** `s.hold_still("VANTA is here too ...")`. Ace goes on reading, refuses everything with that
sentence and puts nothing back after a load. `s.hold_still("")` ends it. `seen(who)` is the last state that was read.

**When the plugin goes:** `s.stop()`, then `tick()` until `s.quiet()`, then destroy it, all on the script tick. If there is no
script tick any more, call `s.end_disk()` and do not destroy it: letting go of things needs the game. VISE runs no tick after it has
told a plugin to stop, so `ace.asi` always goes this second way: what it has loaded then stays with the game until the game closes.

**What the lists alone can say** is in `pieces.hpp`: which pieces can be loaded, as what a piece goes on, and why one can't. The menu's
lists and the Session use the same object, so a card never promises what the button refuses. `can_load` goes by the list's `access`.
Pieces that were only ready because the save had them stored are not in it, so `Session::here(kit)` asks the running game, as the
loader does before it looks for somebody who wears the piece.

## Every kind of piece (`src/pieces.cpp`, `test/kinds_test.cpp`)

Clothes, hair, beards, brows and tattoos go by the parts of the hash page. All other kinds go by the game's own layer, the category in a piece's
definition. In the data everybody wears nearly always one piece of a layer: 1,429 people and 45 save states. So a new piece takes the place of the
one of its layer, in the same position of the list, and brings it back when it comes off. What belongs to the look goes into every outfit that
holds a face. The rest goes into the outfit worn.

- **Head:** never alone. It goes on as the face of a person who has it, with that person's eyes, teeth and lashes. On Wearing it comes off the same
  way: the whole own face is back. Nobody known with this head: refused.
- **Eyes, teeth, upper and lower body:** one for one, and only with a storage place. Without one they are refused, not asked about. Ace says that eyes
  may be made for another head. A strange pair of eyes on another head was seen to work by others on PS5, not by Ace.
- **No layer in the lists:** Ace reads it from the running game once the piece is loaded there. It never takes a head, eyes, teeth, a body, a haircut,
  the bare body or a layer nobody knows from that. A colour only replaces a colour.
- **Version:** the one people wear, the first in the list. Grills: the one from the saves.

The numbers are what the test over all pieces did in the pretend game: put on, look right, saved and loaded twice, off, on again with Undo, and back.
**The numbers in this table are from the pretend game.** Four numbers for each character: **goes on** / goes on **only if** the game has it
**loaded** just then, because Ace knows no way to load it / goes on once **the game** has **said** where it belongs, which the test had to make up /
made for the **other body** and refused. A piece of the own look that is on already counts as "goes on" without being tried. In the last column:
how many for Lucia, for Jason. Five heads for Jason fail because the pretend game can't store the other character's own pieces, see "Good to know".

| Kind | Pieces | Part | Takes the place of | Lucia: goes on, only if loaded, game must say, other body | Jason: the same | Refused for another reason | Evidence |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Heads | 2,108 | Face, all outfits of the look | Never alone: the whole face of a person who has it (head, eyes, teeth, lashes) | 531 / 0 / 0 / 1,300 | 793 / 0 / 0 / 808 | Ace knows nobody with this head, so it can't bring the eyes and teeth for it. (245, 438) Only people who are not on the People page have this head. Ace never puts it on. (36, 65) failed: The look could not be stored. The old look is back. (0, 5) | 1,336 heads are on a known person |
| Eyes | 2,197 | Face | The eyes, one for one | 447 / 423 / 0 / 1,327 | 643 / 686 / 0 / 868 | - | One in every person; eyes swapped alone on Lucia worked for others on PS5 |
| Teeth | 9 | Face | The teeth, one for one | 3 / 0 / 0 / 6 | 5 / 1 / 0 / 3 | - | The same two sets on 1,262 heads |
| Eyelashes | 56 | Face; their colour with the hair | The lashes, or their colour | 40 / 3 / 0 / 13 | 11 / 6 / 0 / 39 | - | One set on 662 heads |
| Skin tones | 127 | Face | The skin tone | 112 / 11 / 0 / 4 | 115 / 11 / 0 / 1 | - | One in every person |
| Body shape | 492 | Body, before the hair | The same shape layer (39 of them) | 490 / 0 / 0 / 2 | 486 / 0 / 0 / 6 | - | Save Garage's list of shape layers |
| Body parts | 413 | Body | Upper or lower body, hands: one for one | 111 / 79 / 0 / 223 | 136 / 109 / 0 / 168 | - | One each in every person |
| Skin details | 5,845 | Face or body | The same layer (about 300) | 771 / 4,813 / 0 / 255 | 812 / 4,813 / 0 / 214 | nothing is known of it, not even how to load it (6, 6) | People, 45 save states |
| Make-up | 1,905 | Face or body | The same layer | 319 / 1,523 / 58 / 5 | 179 / 1,522 / 58 / 146 | - | People, shop items |
| Piercings and earrings | 627 | Outfit worn; the 27 from the shop: face | The same layer; shop ones side by side | 230 / 136 / 141 / 120 | 86 / 44 / 107 / 390 | - | People; saves with up to four together |
| Grills | 41 | Face | The grill | 5 / 0 / 2 / 34 | 18 / 16 / 2 / 5 | - | 36 outfits in the saves, in the version Ace uses |
| Nails | 437 | Body | Finger or toe nails | 285 / 119 / 26 / 7 | 2 / 5 / 21 / 409 | - | Saves; Lucia's own toenails |
| Body hair | 62 | Body | The same layer: body, legs, armpits, chest | 2 / 1 / 0 / 59 | 42 / 18 / 0 / 2 | - | Saves: Jason's and Lucia's own are there |
| Body hair colors | 270 | With the hair | The same colour layer | 206 / 3 / 0 / 6 | 212 / 3 / 0 / 0 | This belongs to the bare body. Ace leaves that alone. (55, 55) | People |
| Beard and brow colors | 2,310 | With the hair | The colour of brows, beard or sideburns | 133 / 1 / 1,960 / 13 | 305 / 38 / 1,966 / 1 | Only Jason can have a beard. (203, 0) | People: 551 men and no woman have a beard colour |
| Other pieces | 595 | Outfit worn | The same layer | 117 / 68 / 47 / 361 | 186 / 150 / 50 / 207 | nothing is known of it, not even how to load it (2, 2) | People |
| Unsorted | 364 | Outfit worn, a few on the body | The same layer | 99 / 36 / 81 / 137 | 101 / 52 / 102 / 98 | nothing is known of it, not even how to load it (11, 11) | People, definitions |
| Car parts | 34 | None | - | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 | This is a part for a car. Nobody can wear it. (34, 34) | Names in the game |
| Animal parts | 2,641 | None | - | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 | This is made for an animal. Ace never puts it on. (2641, 2641) | Names in the game |
| Phone cases | 3 | None | - | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 | This is a case for the phone. Nobody wears it. (3, 3) | The shop's list: an item for the phone |

## Taking anything off (`src/wear.cpp`)

`wearing(who)` is made from what `status()` reads, one part of it every 0.125 seconds, and only made anew when something is different.
`known` is false when nothing could be read for 3 seconds. `change` counts up with every new list.

| What | What `remove()` does |
|---|---|
| Ace's own piece | The same as `take_off()`: what was there before is back |
| Clothes, jewellery, bags, unknown pieces | Out of the outfit that is worn. A saved outfit that is on is copied first and stays as it is |
| Hair, brows, lashes, beard, nails a person brought | The character's own ones go in, so nobody is bald |
| Tattoos, make-up, piercings a person or Ace brought | Out of the look outfits too, or the game would bring them back |
| The head of another person | The whole own face comes back, as with "Own face". By itself, not with other pieces |
| Own head, eyes, teeth, hands, feet, skin, own hair, if Ace didn't put them on | Refused, with a reason. `Piece::off` is false and `why` has the sentence |
| A tattoo from the shop | Out of every look outfit. The game's own row that it was bought stays, and a line says so |
| Stored, and in no outfit of either character (`Wearing::spare`: the wheel) | Its place is emptied, after a question. Refused for what `spare_stays()` names |
| The hat, glasses or headphones that are on (place 0, 1, 22) | Off the person. The place is the game's own and stays, so the items menu still has it. Undo puts it on again |
| Underwear | Only from the outfit worn, and only while something else covers the same part: `why_on()` |

Where something covered the body and nothing sure does any more, underwear goes on, for every action. What counts as sure: `covers()`
in `src/wear.cpp`. A watch, a vest, a piece nobody knows or a guess does not. The outfit worn never ends up empty: the game does not
keep that. A person and the own look replace everything of a layer they bring themselves (head, eyes, eye caps, teeth, upper and lower
body, hair and its colour, brows, beard, skin tone, lashes), also a piece no list knows; a plan with a second head, eyes, teeth or body
is refused. Jason's own lashes `5d08bce5`, which the game puts into every look, give way to a person's and come back with the own look.
"Take piercings out" also takes them out of the saved outfits, and says so. A storage place is freed
only if Ace filled it, nobody else uses it, and the piece can be loaded again for Undo.

A piece that is on without a storage place covers only until the next load, whoever put it on and whenever. For every plan, also one made
again because the game took a place in the meantime, Ace looks at what would be left then (`cover_what_is_left()`): underwear goes on with it,
older underwear that will be lost goes out for one that stays, or Ace refuses.

A list is no proof. In a test a piece was in the outfit, nobody in the game kept it loaded, and it was off the character within a second.
So both jobs ask `Session::is_covered()` while the look is only tried on: is every part that the outfit should cover covered on screen? If not,
the old look comes back, nothing is written, and Ace tries once more without that piece and with underwear. Clothes that nobody brings,
or that the game keeps no copy of, get underwear from the start (`may_go()`). For a piece that is picked alone and that nobody brings, there is no
underwear beforehand: if the game drops it, it is missing for the two seconds of the try-on, and then the old look is back.

A hat, glasses or headphones take place 0, 1 or 22. In some saves another piece is stored there that outfits need. Then Ace asks first
and names it, and refuses if the look needs it (a head, for example), also when a code brings the hat or another saved outfit has it.

Undo and "Take off" give every piece that comes back a place, a new one if the old one is taken. If there is none, Ace asks and names it.
If the player has done the last step back himself, Undo goes past it, or says that the next press takes back the step before.

A step that only gives back the look from before Ace has nothing to undo after a restart: that look is the first one in the history.

## What happens with one press

1. Read both characters, plan the change. Nothing is changed yet.
2. Pieces that can't be saved: ask, with their names. "No" changes nothing.
   Tattoos, make-up and piercings the player put on: a new face takes only what is on the face, a new body only what is on the body (`spot()` in `catalog/spots.py`).
   Before a person takes one off, Ace names it and asks: "This also takes off ... Undo brings it back." "Put back her own look" does not ask: that button is there to take off everything Ace put on.
3. Load the pieces and hold them. Who wears a piece comes from the people list and the item list.
4. Read and plan again in the same tick the job starts. The player has gone on playing.
5. Try it on and look at the character.
6. **Write the old and the new look to disk.** Without that file nothing is written into the save. If another program holds a file, the
   disk thread tries for seven seconds, and the action waits up to 30, by the clock of the PC. "The disk is full" is said only when it is.
7. Write, read everything back, and put everything back if one thing is wrong.
8. "On. Save the game to keep it." When the game has saved: "Saved. If that was the autosave, save in your own slot too."
   What Ace says then comes from one check, after every save the game finishes and for both characters (`losses()` in `src/wear.cpp`):
   which pieces of the looks and outfits will be missing or incomplete after the next load, whoever put them on? It names them, with
   "(Lucia)" or "(Jason)" for the one who isn't played, or says "Saved." Wearing and the answer of Undo use the same check.
   For a piece that lost its place it says what helps, first: with a free place "Take this off, put it on again and save once more"; without one, that no
   place is free and that something else put on with Ace has to come off first, or that Ace can't free one. A face that goes on can take the places of what it
   replaces: when putting a lost head on again would store it, Ace says "Put this on again" also with no place free (`head_again()`).
   After later saves it speaks only about something new. If a stored copy can't be checked in this version of the game, it says so.
   **What needs no place:** a piece that was on without one when Ace first saw the save has come through a load, whatever the lists say.
   Pieces that Ace put on count too, at the first load after a start: in the outfits, without a place in that save, not lost and not put back by Ace. Only for a
   piece whose need for a place nobody knows. One that was gone and that Ace had to put back keeps its warning.
   When the other character has the piece in a storage place, that place may be what kept it (`lent_`). Then "Saved." counts it only as long as that place is there,
   and names it after that. Undo leaves such a place alone, as Take off does, and says "The storage place of ... stays in use: Lucia wears it too."
   Not known: whether the real game keeps a piece for both. Seen in the pretend game only.
   A load in the same run of the game proves nothing: the game can still hold the piece from before (`had_place_`, `saw_on`). Each step keeps on disk what was in doubt then (`Step::doubt`), for Undo after a restart. A piece that lost its place, and a hair
   that Undo brings back without one, are named until a load after a start has shown that they stay.

It stops by itself on death, a mission, a cutscene, another character, a loading screen, a save in the middle, a closed menu
and when a time limit is over. Before step 7 that changes nothing.

## How saves are told apart

The game does not say which save was loaded. So Ace compares: all 31 outfits, the 23 places and the active outfit of both
characters, with every look it has written and every look it has seen being saved (60 steps and 60 saves per character, in
`<folder>\ace-history`). Looks that a save really had come before looks that only a step knows. One place writes saves down: `Session::remember` in `src/remember.cpp`. A save counts also when Ace could not tell what was there before (`no-undo` in the file): Undo stays off after a load of it, but a damaged load is noticed. If another program holds one of these files at the start, Ace waits for it, 10 seconds at most, and then says in
`Look::note` that Undo may be missing. A load clears the last `news_text`: "Saved." was about the look before.

| After a load | Then |
|---|---|
| The same as a look Ace knows | Its pieces are on, and Undo goes back from there |
| The same, but a stored piece can't show | It was saved without its textures. `swap::Keeper` stores it again in full. Then the game has to be saved. If the game keeps its broken copy until a restart, Ace says so: Undo, save, start again, put it on again. That Undo goes in one go to before the piece, because no look with it can be read back. With nothing to undo it says "Load an older save." instead |
| The same, with pieces missing | Head, eyes, hair and body pieces: the load lost them. Ace waits until the look has settled, puts them back (`swap::Keeper`) and says so. Seen in the real game only with eyes stored without their textures. Complete ones stayed, so the pretend game keeps them too (`World::eyes_fall` for the other case) |
| The same, and an outfit still lists a piece that was never stored and is not loaded | The game takes no outfit with such a piece, so the head and the eyes stayed off as well. `swap::Keeper` leaves it out, puts the rest back, and Ace says "Gone after the load, because it could not be saved: ...". If only another outfit still lists it, it counts as gone too. Not known if the real game leaves such a piece in an outfit |
| The same, and a place is empty whose piece needs none and is still on | Nothing. Undo can have left it empty, because the game doesn't store such a piece again |
| The same, with clothes or tattoos missing | Nobody can tell a loss from a player who took them off. Still stored: Ace asks (`Look::offer`). Else they stay off |
| The save was made while Ace was asking "Put them back on?", an autosave for example | Nobody has said that the pieces stay off, so Ace asks again. The save's file lists them (`waiting`). The look itself stood still (`asked`), so it counts like a finished one: what the player took off meanwhile stays off. After "No" the same look is remembered without them, and the last word counts |
| The same, with all stored pieces off, and it is the first load after a start or the face or body is off too | That is the game (it reads the outfits before the stored pieces), so Ace puts all of them back by itself and says so. Only if every one is stored and complete, there are at least two (or face or body are gone as well), none of the player's stored pieces is still on (and no stored face either, if nothing of face or body is off), and it is not clothes only. What was taken off while Ace was there is known from the save and never counts |
| The same, with a stored piece missing that a step had just put on | The maker fills the place of a new piece before the step, so the look before the step fits just as well as the look with the piece lost. That look was hardly ever saved: when the look on the other side of the step fits but for this piece, it counts, and Ace asks (`doubtful` in `Session::match`) |
| The same, with a stored piece missing from an outfit that is not on | It goes back into that outfit too, nobody is dressed for it. If only such an outfit lost it, Ace asks: "... was in a saved outfit when Ace saw it last. It is still stored. Put it back in?" If the game doesn't take it: "A saved outfit still lacks ... Load this save once more before you save." An outfit with other clothes in it now stays as it is |
| A step fits badly, and a file of the history is damaged | Ace says that the save doesn't fit what it remembers, and leaves everything alone |
| The same face, other clothes | Ace's pieces that are still there are on. Undo asks first |
| The save was made in the middle of an action | The file says `open`, with the pieces that were on their way. It never decides alone: if a finished save fits but for stored pieces, that one is meant. Else Ace names what was not on. Right after such an action Ace says "The game saved in the middle of this change. Save once more." |
| Two saves fit, one of them only but for stored pieces | The later one is meant, and Ace names what the older one had on too |
| A stored piece is in no outfit | Named only if it was on in the save this look is taken for: "... is stored, but in no outfit." Hats and glasses of the items menu, places Ace has left filled, and what the player took off are no loss: only the log has them |
| Head or eyes are not on, others are stored, and Ace has nothing to put back (a save from a session without Ace) | First of all: "The head and eyes of this look are stored, but not on. Don't save. Load this save again." The next load brings them |
| Several saves fit, with different pasts | Undo is off. Pieces can only be taken off if that is the same in all of them |
| Nothing fits | Nothing of Ace's is on, nothing to undo |

**When Ace looks.** The real game brings lashes and brows by itself 10 to 13 seconds after a load, and Ace once called them missing. If anything
is off, it waits until the outfits and places of both characters have stood still for 3 seconds, and at least 15 seconds when it knows the look and has all missing pieces
stored, else 20 (a look it doesn't know) or 30. After 30 seconds it looks in any case. A look that fits exactly needs no waiting.

**What could not be put back.** "Don't save" is for damage: head, eyes, hair, hair color, body parts or skin that stay missing or are not complete, a piece Ace doesn't know, a
stored piece that is out of its place and could not go back, a job that left half a look, lost hair of the wardrobe, and a save with one of these in it. Clothes, tattoos and
make-up that are only off give one calm sentence: off, still stored, put it on by hand or leave it off. Before it says "off", Ace looks at the outfits and at the person.
A minute in a cutscene, in a mission or with the other character is no failed repair. If Ace has to wait very long, `wait` says so, not the red text.

**Something else happens during a repair.** The barber, another "Put on", Undo, a "yes" or a "No" don't end it: Ace makes a new target out of the look as it is now, and goes on with
what is still off and still wanted. Red text about missing eyes stays until they are back, whatever was put on meanwhile, and a save of the game at that moment is called what it is.
"No" counts at once, also while another piece is being put back. What the player takes off meanwhile is not wanted any more.
If the lists are whole but a piece is not on the person, the repair goes on for the person too. A piece whose storage place somebody has emptied meanwhile stays off, and the ending says so:
"... has lost its storage place since, so it stays off. Put it on again by hand." If the game saves while a piece is in the save and only not on the person, the text says that, and not that it is gone.

**The question "Put them back on?" stays open** after another action too (`Session::keep_offer`), and its pieces keep their places. It ends for a piece that is on, has no place any more, was taken off by the
player, or would lie where the new piece is, for clothes that come with a whole person, and with "Take off all" and the own look.

**News after a load** is one message for both characters, first about the one who is played. For the other one it starts with the name: "Jason: ...".

**`undo(who, both)`** takes the last two steps back in one go, for an Undo that has to take something off first (`maker/steps`). After a "no" or a failure they are two steps again.
Wherever two steps become one, `Step::left` keeps what the look would be without the things others changed between them (`Steps::take_in`; file `NNNNNN-left.txt`, older versions of Ace don't read it).

**Undo and what others changed.** Undo takes back what the step did, nothing else. What the player or the game changed since in a saved outfit stays. In the outfit worn Undo has to go over it:
then Ace asks and names what comes off and what comes back. A piece that has been taken off since and can't be loaded any more stays off, and Ace says so.
The game's own second copy of the look is no such change: it makes that anew from the base look now and then, without what another piece of the same layer hides. Then nothing is asked.
When the player has saved the look of the step as an outfit and wears that, the outfit stays as it is. Clothes in it stay on, and a line says so. With a head, eyes or hair of the step in it there would be two of them:
then the same outfit goes on as the outfit worn, with the step taken back.
A saved outfit that is gone stays gone. When the look before was that outfit, its clothes go on again as the outfit worn, and a line says so. The same when the player has saved another look in it since: that one stays.
Hats, glasses and headphones the game did not take into the items menu are in no list. Undo sees them on the person and takes them off.
With too few places the head, eyes and hair have theirs first (`swap::importance`). They even get the place of a small piece Ace has stored, when only a saved outfit has it (`Request::gives_way`): never of a made
piece, of one the other character needs, or of one that nobody could bring again. What has none is named before, "in a saved outfit" where that is so, and a head, eyes or hair without a place stand in the question itself.
Eyes, head or hair that had lost their place already when the step was made get one again. A made piece without a place stays off. What a load has shown to need no place is not named (`needs_no_place`).
"No storage place is free" is said only when that is so before and after it.
After a load of a save from before Ace did anything there is nothing to undo. When Ace can't tell which look was there before, it says so and changes nothing.

**The game takes something out of a copy of the look** while a job works (seen in the real game: make-up out of `3db5f65a`, right after a repair). If that is all, the piece is still
stored or needs no place, and it is still in another outfit or on the person, the job starts once more without a word. If it is on the person only, in no outfit any more, a note says
that it will be gone after the next load. Undo puts the piece back into that copy. After anything else
a note names it. A second time it is an error.

**The game puts own brows and lashes back** beside those of a person or a code while a job works (seen in the real game, twice). A save with both sets loses the
new ones on the next load. So the job starts once more, and the own ones go out with it (`without_came_back()`). If the game insists, the second try leaves them in.
A load can also bring the own brows, lashes and body shape by itself. Ace then still knows the look (`Match::extra`), puts back what is missing, and takes these out again
(`Keeper::goes_out()`). When nothing is missing it only knows the look and writes nothing.

**"Don't save"** stays until a save without the damage was loaded, or Undo has mended it. A loading screen does not end it, and
neither does a restart: it is in `danger.txt` and once more in `danger-2.txt`, and with both damaged Ace still says that there was a
warning. If a crash or an autosave caught half a change, Ace sees that after the load.

A repair that has taken a piece out of its place runs to its end, also when another plugin comes, a mission starts or Ace is told to
stop, because a save in that moment would lose the piece. Until then `wait` says so, and whom to play as if that is what is missing.

## Rules that never bend

- Child pieces and child models are refused here once more, on every way in, also in codes.
- Places 0, 1 and 22 are never written. A place that something else uses is never taken,
  also when no outfit has that piece on just now (the character's own shoes under Ace's shoes).
- A piece that has to give up its place is loaded and held first. If that can't be done: "There is too little room to do this
  safely." and nothing changes.
- A person with a piece the hash list calls a child's is left out: `offered()` is false (one at the moment, "arnica").
- `hidden_people` is off. A face that no outfit brings gives a sentence and changes nothing. The first
  real face test loaded all 23 people it tried without it.
- Undo gives exactly the look from before, or says why not. The places and clothes the step did not touch stay as they are.
  A stored piece that nothing uses, or that the game says needs no place, can be left without one. Then it says how many.

## Good to know

- After 60 more steps with a character, or once Ace could not tell a save apart, Ace may call nothing in that save its own.
  "Take off" on Wearing still works there. Undo does not go back over it, and a piece the load lost there is not put back.
- The own look gives the places of the person who was on back at once (`left_behind()`), and Undo loads and stores their pieces again. It also puts the
  character's own build back (`own_build()`), the one piece on the layer `1e047664` that the game gives the body its proportions with. Save Garage's list
  of the own look has none. Which one a character has changes with the story, so it is taken from the looks Ace remembers, outfit by outfit, and else it is
  the one most saves have. The ones seen in untouched saves are in no storage place there, so they count as kept. `Look::own_open`: the own face is on, but one of the two is still to be done, as after Ace 0.1.5 and older.
- After another person is put on, the pieces of the one before keep their places so that Undo works. Clothes that find no empty place use them. The same goes for a stored face, hair or body piece that no outfit of either character
  uses, whoever stored it, but only if Ace can load it again for Undo. Clothes that somebody else stored are never touched.
- Shoes and other clothes whose slot is not known don't push each other out, as in Save Garage. The slot is known only for pieces of
  the game's own item list, and for those Ace has put on itself.
- Six people are not offered and never asked for clothes until somebody has looked at them (`kNotLookedAt` in `src/pieces.cpp`, `NOT_LOOKED_AT` in
  `catalog/access.py`: keep the two the same). `cs_catfish`: the game's list has a piece with a child's body tag on him (`25fd1f01`). The scan
  held six wardrobes back for the eyes `a23818c0`, which are on a list of children's pieces: Prison Guard, Police Dispatch LC, Tourist High, Police Boat KC and
  Police Ambient LC (all F), and `m_bil_fun_f_00`. That takes five women from the People page.
- Body hair goes into the look, where the saves of Jason and Lucia have theirs. People have it in their outfit. Nobody has seen it in the
  game yet. "Hairy Chest" and "Shaved Chest" only have a name: that they are chest hair is a guess from it.
- A piece whose kind is only a guess (`Item::probably`) never counts as cover. Where one gives way, something sure or underwear comes.
- Some pieces have versions only the item list knows. `hash/` refuses those, so they are written through `swap::Job`. Such a
  piece may need clothes to be changed once before it shows. Ace says so when it does not see it on the character.
- 752 of the 17,886 clothes for Jason and 822 of the 17,502 for Lucia have no known wearer whom Ace may load. They go on only if the game
  has them loaded at that moment. Otherwise: "Couldn't load ...".
- 298 people are on no page (`swap::only_wearers`). They bring what they wear, never a head: `Pieces::to_ask`.
- One rule for heads (`Pieces::off_limits`): when nobody on the People page has a head, and somebody is known to have it who is held back, left out or only
  brings clothes, it never goes on. Those go on neither by the card or a hash with "anyway", nor in a code, nor when the game has them ready.
- In the pretend game a piece of the other character's own body can't be stored. 27 of 676 people for Lucia and 88 of 856 for
  Jason have one in the face or hair. If the real game does that too, they are refused and nothing changes.

## The files

| File | What is in it |
|---|---|
| `src/session.cpp` | The order of things: start, load, job, save, load of a save, "Don't save", status |
| `src/plan.cpp` | What one action changes |
| `src/wear.cpp` | What is on, what may go, and what has to take its place |
| `src/pick.cpp` | From a hash to a piece, and the names |
| `src/pieces.cpp` | What the lists alone say: who may be asked for, what can be loaded, from an item to a piece |
| `src/history.cpp` | The files for Undo, written on their own thread |
| `src/tone.cpp` | the skin tone: which piece is one, which is the normal one, and putting it on |
| `src/skin.cpp`, `src/skin_data.inc` | "Match body to head". The list is made by `catalog/evidence/skin/make_skin.py`: make it again after every new item list |
| `src/under.cpp` | Who brings a piece, loading, the last guards |
| `test/` | `rig.hpp` one pretend game, `actions_test.cpp` everything, `codes_test.cpp` codes and sliders with `share/`, `wear_test.cpp` taking off, `older_test.cpp` faults the face test once had, `found_test.cpp` and `checked_test.cpp` faults checkers found, `joined_test.cpp` what the checks of the joined program found, `kinds_test.cpp` every piece of the kinds that go by layer, `hats_test.cpp` hats, glasses and headphones, and what the game changes itself, `kept_test.cpp` what stays: "Saved." after a restart, all tattoos and make-up with every mix of ticks, and the Undo files, `real_test.cpp` what the second real game test found |

`actions_test.exe <folder> <ace-hash.bin> <ace-items.bin> [part] [random runs]` runs one part, for example `saves` or `random`.
The parts `kinds-lucia-0.` to `kinds-jason-99.` go over every piece. They only run when asked for: about 20 minutes for all.
A sixth word, `kind`, runs them in a game that mends an incomplete piece when it is loaded again. Without it the game is strict. Both have to pass.

`python -I -B actions\test\diff_test.py <folder>\removals.txt` compares what is left after "Take off" with what Save Garage's own code
writes for the same clothes. The part `wear` makes that file. Pieces Save Garage doesn't list can't be compared and are counted.
