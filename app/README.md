# Ace menu (`app/`)

The in-game menu: a VISE 1.1.0 plugin, `ace.asi`. It draws the menu, handles mouse, keyboard, search
and code pasting, and changes the character through `actions/` and `share/`.

Ace was played on VODKA 0.9.2 with VISE 1.1.0, game build 1.0.2.1. The tests use the fake game, and the pretend game of `facetest/` behind the natives.
That shows that the parts fit together. It does not show what GTA does.

Works in the pretend game: clothes, hair, tattoos, body pieces, nails, other pieces, people, custom hashes, body sliders, outfit and body codes in and out,
the page Patterns (another pattern or color for a piece of clothing), piercings out, own look, the list of everything the character is wearing, taking any of it off, Undo, and "Match body to head": under Body, "Sliders", and as a tick on the People page. The body gets the skin tone
of the head, everything else stays. The button, the Nails page and the Patterns page are Untested in the real game. Not in Ace yet, and Ace says so: drawing hair and body again. Cars come later: until then there is no tab and no button for them (`kCarsReady` in `src/model.hpp`).

## Build and test

    app\build.bat          builds ace.asi and makes dist\ with exactly the files that go into the game's folder
    app\build.bat test     the same, and runs every test first (over an hour: every part of chain_test runs three times); pictures go to build\shots
    fake_game.exe ... <part>, chain_test.exe ... <part>     one part alone, one to four minutes; the names are at the end of each file

Needs the Visual Studio 2022 Build Tools, `ref/vise`, and all the folders beside `app/`. (`'vswhere.exe' is not recognized` is harmless.)
The environment variables `ACE_LIBS` and `ACE_OUT` take the libraries from, and put the results into, another folder.

| File in `dist/` | What it is |
| --- | --- |
| `ace.asi` | the plugin |
| `ace.ini` | its settings |
| `ace-items.bin`, `ace-hash.bin`, `ace-patterns.bin` | the lists. They have to be in the same folder as `ace.asi`, and all four have to be from the same build |
| `ace-LICENSE.txt`, `ace-NOTICE.txt` | the licence, and who made what |

Copy all seven beside each other. Take VANTA, `ace-facetest.asi` and `ace-savetest.asi` out of the game's folder first: while one of
them is there, Ace only looks and says why. `build/` also has `ace-demo.asi`, `ace-empty.asi`, `ace-lists.asi` and `ace-real.asi`.
They are for the tests. Never put them in the game.

**What Ace writes,** all beside `ace.asi`: the folder `ace-files` (the looks for Undo; without it Undo and the check after a load
forget everything) and `ace.log` (1 MB at most, then it becomes `ace-old.log`). The log has times, pieces, decisions and errors. It has no
codes, no folder names and nothing about your account. For every action: `----` what on whom, `asked:` the pieces with version, part and slot,
`before:` and `after:` all storage places in use, the outfit that is on and its pieces, `changed:` each field that is another one now (place, outfit, hair list), `on the person:` what came on and went off (a hat is in no outfit),
`job:` what the game answered, and `done:` or `failed:` with the sentence the player saw. Beside that: menu opened and closed, camera on and given back.

## Settings (`ace.ini`, beside `ace.asi`)

`open_key = 36` a Windows key number, 36 is Home. `art = on/off` the moving letters. `art_rate = 16` pictures a second, 1 to 30.
`hidden_people = off`: with "on", Ace may make a person under the ground to borrow a face that no outfit brings. Leave it off.
With "off" Ace says that the face could not be loaded, and changes nothing.
`complete_clothes = on` (the default): with "on", clothes are stored with the hide masks and links that only their templates have, so that a shirt does not poke through a
jacket after a restart. That goes for pieces with another pattern too. Seen in the real game with normal clothes, not yet after a reload. How it works and what it can't do: `maker/include/ace/maker/whole.hpp`.
`preview = on/off`: the live picture of your character beside the menu. With "off" the game's own camera stays, and everything else works the same.

## Using it

Home opens and closes, Escape closes. Arrow keys and Tab move, Enter or Space presses, Page Up/Down or the wheel turns
the page, Ctrl+Z undoes. Just start typing to search. Clicking the open tab starts that page over. A double click puts an item on.
"More" shows the other kinds when the row is too short for all. The body sliders are on Body, behind "Sliders".

**Colors.** On Body, behind "Colors": 44 skin tones from light to dark, and below them 14 eye colors. A click or the arrow keys choose, Enter, a double click or
"Put on" puts it on, on your own look and on any other person. A white ring marks what is on, a red one what you chose.
"Normal" brings back the tone or the eyes that belong to the face; Lucia's own look has no extra tone, so there it takes the tone off. The face can keep its own shade.
Another person brings their own tone, unless "Keep own skin" is ticked. Skin tones say if they save, piece by piece; most of them are "Should save", and four need a
storage place. Eyes with another color take 1 of the 23 storage places. Seen in the real game on Lucia: all 14 eye colors, a tone on her own look and on two other people, Undo, and a tone with
green eyes after a save and a restart. Not tried there yet: Jason.
A pair with another color is nowhere but in its storage place. When a change needs that place too, Ace refuses and says to set the eyes to Normal first.

**Copy hash.** Under Undo the panel shows the hash of the chosen piece, and "Copy hash" puts it on the clipboard as `0x4C919E47`: for Ace's search, Custom hash and SaveGarage.
Tab reaches it after the big button and Undo. For a card with colors it is the hash of the chosen color. On People it is called "Face hash": it brings only the face, not the whole look.
A hash alone always starts with the normal version. When another one is chosen or on, "as version 2 of 3" stands under the hash, and the line at the bottom says what to pick in Custom hash.
Cards, Wearing and Custom hash count the versions in the same order. Eyes, teeth and body shapes say "for Ace's search only": Custom hash has no part for them.
There is none for sliders, for the few people with two heads, for what can't go on in Custom hash, and for a child's piece that something else put on.

**Patterns.** Pick a piece of clothing, then another pattern, or another color if the piece has none. The page says how sure Ace is that it works, and how many storage
places it takes, before anything changes. "Copy code" there copies a code that only Ace can read; a SaveGarage outfit code gets the original piece. How it works: `patterns/README.md` and `maker/README.md`.

## The live picture beside the menu

While Ace is open, a camera of its own films the character you play, beside the menu (`preview/README.md`). First the whole body. After you go to
another card, the part where that piece goes: the face for a hat, the feet for shoes. On People, Wearing, the sliders and Custom hash it is the whole
body, on Colors too for a skin tone, and the face for eyes. While a piece goes on or off the camera does not follow the cards.
Drag beside the menu to turn her, scroll there to zoom; the line under "Credits" says so while she is filmed. That stays while you look at more
of the same kind (all hair and brows count as one kind, all tattoos too). Another page or another kind of piece starts from the front again.

- In a car, a cutscene, a mission, a fight, water, or with too little room there is no picture, and one line in its place says why. The menu works as usual.
- Closing the menu gives the game its camera back in the next tick, also in the middle of an action. No action and no save waits for the picture.
- The camera has to be asked for by the same script thread all the time. If the game changes that, the line says "The preview is off right now."
- To make room, the menu is a little narrower than the draft: 28.7 % of a 16:9 screen is free (22.5 % before). The five numbers, with the old ones beside
  them, are in `namespace room` in `src/painter.hpp`. Put the old ones back there to undo that.

## If Ace crashes

VISE takes a plugin that crashed out without a word. So Ace catches its own first crash, in a tick, a key or while drawing: the camera and the controls go
back to the game, the menu is gone for good, and a box at the top says "Ace has stopped working and is off." and how to use it again. If something was only
half changed, or there was a warning before, the box is red and says "DON'T SAVE". The key that opens Ace hides and shows it. Where it happened is in
`ace.log` and VISE's log. A second crash, or one on another thread of Ace, goes to VISE or Windows as before.

## Saving

- "On. Save the game to keep it." means what it says: Ace changes the running game, the game writes the save.
- **DON'T SAVE** on a red field, also with the menu closed: something is broken or missing. It stays until a save without the
  damage is loaded, or Undo has mended it. A restart does not end it.
- "Wait before you save" after a load: the game is still loading pieces, or Ace is putting back what the load lost.
- "Saved." appears only when Ace has read back that nothing either character has on will be missing after the next load. Else it names the pieces,
  after every save, also a later one. With the menu closed it is a box at the top for 8 seconds. Open the menu within a minute and it is in the
  bottom line too, unless something was changed or another save was loaded since.
- What can't be saved is asked first, with "Go on" and "Stop". Enter is "Go on"; Tab and Enter, Escape, or closing Ace is "Stop".
- "After this load": clothes that were on are off now, and still stored. "Put back on" or "Leave it off". Escape leaves the question
  for the next time the menu is opened. Ace never puts clothes back on without being asked.
- Too few storage places: the count under the button turns red, and the button still works. Ace then uses a stored face, hair or
  body piece that no outfit needs any more, asks, or refuses and says why. Taking clothes off rarely makes room: your own outfits
  or another tool hold those places.
- Don't unload or reload Ace while it is working. VISE runs no script tick after that, so what Ace has loaded then stays with the
  game until the game closes.
- A pasted code is shown first: what is in it, what it needs and what won't stay. Nothing changes before "Go on".
- NPC codes (Kerosene's saved NPCs) have a card of their own: ticks for the four groups and for each piece, the storage places that are needed for
  what is ticked, and why a piece can't go on. The code names no versions, so every piece goes on in its normal one. The head, eyes and teeth are one tick.
- A hat, glasses or headphones that are on show "It is on" on the button. Ace can't take them off: that is done in the game's items menu, and the
  panel says so. With several versions the button is "Change version" as soon as another one is chosen.
- What is on and stays on (eyes, teeth, hands, hair, the own head) shows "It is on" too, and the text says why it stays. Only what the page Wearing can take off sends you there.
  The page Custom hash knows as well when a piece is on already.
- A mask or another piece that may look wrong after a reload although it is stored: "It has its storage place. It may look wrong after a reload. Not tested yet." (`note_placed`)
- Any other piece that has its storage place says so, unless the list knows something that counts more, like "it was off after a restart" in a test in the game.
- People: "Lucia looks like ..." when face and hair are from that person, "Lucia has the face of ..." when only the face is, also with other brows or
  make-up on. The head decides whose face it is. A few people share one head: then it is the one Ace put on, else the one that fits best.
- "Saves, uses 1 place" becomes "Saves, has its place" for a piece that is stored already.
- The big number counts the places Ace may use. The game keeps three for the hat, glasses and headphones you pick up.

## The lists

| Page | Jason: cards, pieces | Lucia: cards, pieces |
| --- | --- | --- |
| Clothing | 2,866, 17,884 | 2,924, 17,501 |
| Hair | 4,997, 5,920 | 4,561, 5,074 |
| Tattoos | 2,472, 4,901 | 2,460, 4,889 |
| Body | 4,987, 11,446 | 4,412, 10,799 |
| Nails | 6, 7 | 98, 399 |
| Other | 413, 654 | 346, 461 |
| People | 853 | 662 |

- Pieces whose character is not known are on both lists. Child pieces are on none, and a person who wears one is not listed.
  Also left out: what is made for the other body, animal parts (2,641), car parts (34) phone cases (3), and nails that look exactly like another one (31). All other 62,292 pieces are on a page.
- **One card for one shape.** Pieces with the same 3D model and kind share a card, which says "12 colors", or "12 styles" when no color is
  known. The panel beside it has Back, Next and a dot for each colour: a ring with "?" is a colour Ace doesn't know, a dim dot can't go on.
  Heads each have their own card: they share a model and are still different people.
- **Order:** the game's own names first, then pieces Ace only describes, then shapes with a number, then what has no name, then what Ace has
  to ask the game about. What can't go on comes last, is grey, and says why on the card. The lists and the button ask the same rules
  (`ace::actions::Pieces`). While the game runs, `Session::can_go_on` is asked for every card on the screen, 4 times a second, and
  wins over the list. The order does not change then, so a grey card can also be among the others.
- **Filters:** a colour, "Can put on now", "Saves for sure" (only the labels Saves and Saves, uses 1 place). "Clear all filters" also takes the
  kind away, and leaves the words. When nothing is left the page names each filter that helps when it goes, and how many cards there are then.
  Only about 4 in 10 pieces have a known colour: hardly any hair and no tattoo. Where fewer than 10 cards have one, there is no colour button.
  "Can put on now" goes by the lists: it leaves out what the game has to be asked about, and does not know what the running game has loaded.
- **Second line of a card:** what it is when the name doesn't say it ("Probably shoes" when that is a guess), the color, who wears it, and "Ace asks the game where it goes"
  when only the running game knows. A name comes from the People page. Where the wearer is part of a piece's name and Ace leaves that person out, the card says "(not on People)".
- A piece no list knows a way to can still be there: the save may have it stored. Then the card is not grey,
  and the text says "The game has it ready just now."
- Body hair is under Hair and goes on as a piece of the outfit. All of it is "Untested".
- "All" without a search takes one piece of each kind in turn, so the first page shows a bit of everything. Sorted by
  name it would start with hundreds of T-shirts. With a kind, the order is by kind and name.
- A search looks on all six pages, whichever is open; the row below then has the pages with their counts. With a kind chosen it stays in that kind.
  Whole words come first ("scar" before "Scarlet"), of those the open page, then the order of `catalog/`, and what can't go on after all others. Only when everything with the
  whole word can't go on, it still comes first. When nothing has every word, one letter may be wrong ("jaket"), or else the closest pieces come, and the line below says so.
- The words stay when another page with pieces is opened, and the next letter typed starts a new search. On People they stay when somebody there has that name: "3 people match.
  Open People" is then below the cards. On Wearing they never stay. On an empty list Enter does nothing, and Esc clears the words.
- People are also found by second names that players use: "HOPAM" is Koltandassoc (F), and the panel says "Also called Encounter - HOPAM". The list is `catalog/evidence/second-names.tsv`.
- After a mouse click on a page, a kind or a filter the arrow keys and Enter are on the cards.
- The text also says when the kind of a piece is only a good guess, when the game lists it for the other one only, and when only the
  other one is known to wear it.
- Search also finds an id typed as hex, with or without `0x`. If it is in no list, "Open in Custom hash" takes it there and checks it.
- The labels are the catalog's (`catalog/README.md`). A character's own pieces are only on that character's list, and
  should save there. That includes the pieces of the story outfits; `hash/` takes those from the item list.
  A disc: Saves. A ring with a dot: Should save. A half disc: Saves, uses 1 place. A dashed ring: Untested. A cross: Can't be saved.
  A ring with an arrow: Off after loading. A ring with a bar: Can't put on.
- **Can't put on**: Ace refuses the piece or knows no way to load it. If the game's data has the same drawing, or a twin of a hat or another piece, under a number Ace can load, the card names it (`catalog/lookalikes.py`). Then the card promises nothing about saving. The text says why, and what the save does with it when it is on
  already: "If it is already on Lucia, it stays". While the game has it ready, or it is on, the card has its usual label. These pieces are never under "Saves for sure".
  Custom hash says the same for a listed piece, but keeps the label "Can't be saved" where that is known.
- **Hats, glasses and headphones** have the label "Off after loading", whatever the catalog says (unless that is "Can't be saved"): the game keeps them itself, outside every outfit
  and storage place, and takes them off at every load. The player puts them on again in the items menu. The card, the panel, Custom hash, Wearing, a pasted code
  and the question before a big look all say so. The text adds "Not tested yet." where the catalog has no proof. Where the hash list has no layer for one, its kind decides. They are not under "Saves for sure".
- A missing, damaged or older data file gives a sentence that names the file. People need no file. Without `ace-hash.bin`
  the piece lists stay closed too, because Ace could not tell which pieces belong to children.
- Everything the player reads says "color" and "gray", as the game's own names do. "(F, young)" is only "(F)": the game's "y" is a grown person.
- Beards are on Jason's list only. The Custom hash page says the same about a listed piece as its card: where it goes, whether it saves, and that Ace can't load it.
  An eyelash, brow, beard or body hair color is a "hair color" to hash/. It goes where its card puts it, and the page says "It has a place of its own there, so the hair color stays."
  What its card refuses is refused with the same words (`Pieces::own_place`). A head goes on alone there: "The eyes and teeth stay as they are, so it may look wrong."
  The look-alike of a piece Ace can't load comes right after the first sentence, and the panel has six lines there, so its hash is never cut off.

**Use mouse or keyboard.** A controller does not work in Ace; the bottom line says so when the menu opens, unless there is news of a save.

## Wearing

Everything the character has on, read from the running game: clothes, hair, tattoos, body, sliders that are not in the middle, and
pieces Ace doesn't know, by their hash. It does not matter who put it on: a shop, VANTA, Save Garage or Ace. A click on
Lucia or Jason shows that one's list; only the one you play can be changed. The list follows by itself. When the outfits can't be
read for three seconds the page says so and shows no old list.

- **Take off** works on one piece, **Take off all clothes** on all of them, after one question. Each is one step for Undo.
- Hats, glasses and headphones come off the person. The game keeps them in its items menu, so they can go on again there.
- Underwear stays on while nothing else covers the body. Under trousers, or as a second piece, it can go. Where nothing covers the body any more, Ace puts underwear on. No button leaves anybody bare.
- The character's own head, eyes, teeth, hands, feet, skin and body stay. The card says what to do: pick another person in People.
  The head of another person comes off only as a whole face: the own head, eyes, teeth and lashes come back with it.
- Her or his own hair, brows, lashes and beard can't be left out either. Pick others in Hair. What a person brought can go.
- A tattoo bought in the shop comes off like any other. The game still has it as bought, so check after loading that it is still off.
- Something in a saved outfit comes back when that outfit is put on. The saved outfit itself is not changed.
- After taking off something Ace put on, what was there before is back.
- "Stored, but not complete": it may not show after the next start of the game.
- **Not on (6)**, the last filter, shows what sits in a storage place without being on or in any outfit: the hats and glasses on the item wheel mostly.
  **Free its place** empties one, **Free all places** all of them, after a question. The game may drop them from the items menu then. Undo stores them again.
  What belongs to a look Ace has to bring back, or what the other character needs, stays and says so.
- **Won't stay (4)** shows only what is gone after the next load. The question before a big look goes by the same rule: these "will" not stay, untested ones "may" not.
  When it gets long it gives numbers only, and the list below it has the names. The card has six lines for it, so "Go on?" is always there.

A gray button means that nothing would start now: a mission, a vehicle, a cutscene, or a piece Ace can't load. Pressing it says why. Below the storage places stands how many are kept
free for the game, and what the places hold that is not worn now: pieces on the wheel, in other outfits, or not on at all. If the damage came with the save you loaded, "DON'T SAVE"
is shown but the buttons work: another look is one way out, Undo is the other.

## Custom hash (inside People)

Paste or type a hash and press Check or Enter. Ace says what it knows and picks the part, the slot and the version; all
three can be changed. Enter again puts it on. A hash Ace doesn't know needs a part and the tick "Put it on anyway".
A piece of Ace's own list needs no tick, as on its card, as long as part and slot are the ones of the list (`HashAnswer::listed`).
A child's piece and a car part can't be put on at all, nor a head that only people have who are not on People: the page says the same as its card. What the lists call "Can't be saved" is called that here too.
"On now" lists what is on, up to 32, with Take off. Ctrl+V works from anywhere on the page. A SaveGarage code belongs in the
line at the bottom, and the hash box says so.

## How the actions are connected

`src/connect_actions.cpp` has `connect_actions`: it turns what the menu sends into calls of `actions/` and `share/`. `ACE_CONNECT` in
`CMakeLists.txt` picks that file; `src/connect_none.cpp` in its place gives a build that can only look. `connected(...)` says what
works, and the engine refuses the rest with a plain sentence.

`src/lists.hpp` turns a menu number into the real thing: `lists_if_loaded()->meaning(item_id)` gives the character and the piece or
the person. `item_id(who, piece)` and `item_id(person)` go the other way.

| Interface | Runs on | Rules |
| --- | --- | --- |
| `Catalog` | Ace's loader thread | may be slow, no natives. Checking a hash is here too |
| `Actions` | the script tick | natives allowed, under 1 ms a call; return `working` and go on in `go_on()` |

- Actions run one at a time. `done` means it was read back from the game, not just sent.
- `places_needed` is asked before anything goes on, also a hash, and only shown. It blocks nothing: the action itself asks or refuses.
- `Look::offer` is a question that can wait; `give_back(who, yes)` is the answer.
- `Saves` labels must come from tests in the game.
- `asking` waits for `answer(yes)`; the menu shows the text and lines of the reply with "Go on" and "Stop".
- `tick()` comes first on every script tick, also with the menu closed: it watches loads and saves.
- Closing the menu drops waiting actions and answers a question with "Stop". A running action keeps getting `go_on()` until it ends.
- `Status::can_undo` and slider undo are up to `Actions`; the menu only sends `undo()`.

## How it is built

| Files | Job |
| --- | --- |
| `plugin.cpp` | start, stop, settings, the three VISE callbacks |
| `menu`, `ui`, `painter` | the pages; buttons, fields and focus; drawing in the draft's 1600x900 units |
| `art`, `pictures` | the moving letters and letter pictures, painted on a worker thread from GDI glyphs |
| `input` | mouse hook on its own thread, typing by keyboard layout, giving the controls back |
| `engine` | the queue to the script tick; holds the game's controls while open |
| `loader` | catalog lookups, hash checks and the clipboard, on a thread |
| `connect_lists`, `hash_check`, `lists.hpp` | the real lists; the Custom hash answers; the way back from a menu number to a piece or person |
| `connect_actions` | the real actions, codes, warnings, and the look for other plugins that change clothes |
| `connect_none` | no action connected |
| `log` | `ace.log` |
| `test/film_test.cpp` | the real menu with the live picture, a pretend street, car and cutscenes (from `preview/test`); screen sizes, crashes, `preview = off` |
| `test/fake_game.cpp` | the menu alone, without real actions |
| `test/chain_test.cpp` | the real plugin with the pretend game: a key or a click changes the character, a save keeps it. Its part `dist` starts a copy of `dist/` itself. `film=on`, `off` or `blind` (a game that knows no cameras) picks how every part runs |
| `test/pattern_work_test.cpp`, `pattern_page_test.cpp`, `together_test.cpp` | the game side of the Patterns page; the page in the real menu; made pieces together with matched skin, nails, another face, few places and a restart |
| `tools/make_data.py` | makes `src/sliders.inc` |
| `skin_tones.inc` | the skin tones of the page Colors, from Save Garage 1.70.0 |

The game's input is held only while Ace is open, its window is in front, and frames keep coming. It is given back on
close, on focus loss, on unload, and by a watchdog if Ace stops being called (about 2 seconds). After closing it
is held until every key that went down while Ace was open is released, one second at most, so that the same press does not open the game's own menu
or answer the phone. While Ace holds nothing back it takes no key either.

Four ways at once, every tick or for as long as Ace is open: the game's named controls are off (also the names its scripts use, so a call is not
answered with the up arrow), window messages are swallowed by VISE, polled keys are blocked by ViceHook, where Ace is in the list of who has the input
(so the block does not lapse between two ticks), and Ace's own mouse hook keeps clicks, wheel and movement.
**Not promised, because only the real game can show it:** a control the game reads under a name nobody knows, a read that ignores switched off
controls, the mouse when the game or VODKA reads it raw. F keys still arrive as window messages, and the release of a mouse button always goes through. Without ViceHook.dll polled keys go through.

At most 9 canvases are used, usually 7. Without canvases (`frame_gen_compat = safe`) the letters and the big title font are
missing; everything else stays readable. Above 4K the pictures are painted smaller and stretched: VISE allows 1024 pixels a side.

## Measured in the fake game (on one fast PC)

0.2 to 0.45 ms of render-thread work a frame, under 1 ms in 99 of 100 frames, plus about 0.1 ms for VISE's own copy;
14 to 16 pictures a second. Closed: 0.05 to 0.24 microseconds a frame, no canvases, art thread asleep. With the PC loaded
by other work, two of six earlier runs went over 1 ms (99% at up to 1.7 ms). The graphics card's share is not measured.

With the real lists, all frames while somebody opens pages, turns 120 pages, types and picks colours (part `pages`, 1920x1080 and 3440x1440):
0.3 to 0.5 ms of work on average, the longest 1.4 ms. By the clock, which also counts waiting for other programs: 0.3 to 1.0 ms
on average, the longest single frame 13.8 ms with other tests running beside it, 5.6 ms with none. Searching and sorting are on the loader thread, so no frame waits for them.

Reading both data files takes 15 to 34 ms and sorting the lists 115 to 130 ms (up to 320 ms with other tests running), once, on the loader thread. From the first press
of Home to the list on the screen: 42 to 138 ms (up to 329 ms with other tests running). A search takes up to 4 ms, also on the loader thread.

Script tick, with the pretend game behind it and its own time taken off: usually under 0.1 ms, under 1 ms in 99 of 100 ticks. The
longest of 132,678 ticks, with other tests running, took 1.8 ms, and 31 were over 1 ms (reading both characters after a load, starting an action). `ace.log` notes the slowest one in the real game.

## Different from the draft

- The hill is lower (`hill_row` in `src/painter.hpp`) and more of the right side is free, with darker letters over the legs, and no smoke, red glow or caption is over the character: the real one stands there.
- Fonts are VISE's Segoe UI, not Segoe UI Variable; only "ace" and the big number use the draft's font. Some names wrap differently.
- All 35 sliders are on two pages, so the rows start higher and have a pager.
- Custom hash: the hash's id stands beside its name, each stepper is on one line with its label, and "On now" has pages.
- Nine wider cards instead of twelve, so that name, colour and wearer have room. A text that is too long keeps its end, so no two pieces that can go on look the same.
- People: a tick this look has nothing for is greyed out and says so.
- New: the question, the preview of a code, "Good to know", Credits, the "Don't save" field (also with the menu closed), the name of the step on the Undo button.
- New: "More" beside the kinds (the real clothing has 30), a version row on the side panel, the "On"/places preview in white, "Not connected yet" texts, a white ring for keyboard focus.

## Not tested in the game

- Mouse hook, camera and controls under VODKA; whether `blockGameInput` stops every key.
- A key held while opening Ace may stay "pressed" in the game until it is pressed again.
- Canvases, fonts and real frame times in VISE's overlay; the fake game only imitates them.
- The live picture inside this menu. The camera itself has worked in the real game with a small test plugin, and the
  strength of the lamps (1600) comes from there. Not known: how it looks beside the menu, and whether the character flickers while a piece goes on.
- The box after a crash, with a real crash in the real game.
- Typing was run with the US layout only. Joining accents was tested separately.

## Licence

Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)

Ace is a modified version of parts of Save Garage, not the official one. NotHGM does not make, check or support it. GNU GPL version 3,
no warranty. `NOTICE` names everybody whose work is in `ace.asi` and the lists; the Credits button in Ace shows the short form. Whoever
shares Ace has to share its source and all the notices with it.
