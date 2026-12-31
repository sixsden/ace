# Ace's item list

One file, `generated/ace-items.bin` (7.2 MB), holds everything Ace knows about 65,001 pieces: name, group, character, colour, model,
who wears it, whether Ace can bring it into the game, and whether it stays in a save. The plugin reads it with `items.hpp` and `items.cpp`.

## Make it again
The finished lists are in `generated/`, and Ace is built from them. **They can't be made again from this repository alone.** These inputs are not here:
- `sources/vanta-catalog.jsonl` and `sources/catalog-draft.json`: working copies of names and data, joined from the projects in `NOTICE`;
- `evidence/scan/`: what the plugin `indexer/` wrote down in the running game (36 MB);
- `evidence/ace-scan-*.txt`, `save-pairs.json`, `save-definitions.json`, `missing-ids.tsv` and `missing-states.tsv`: notes from private save files.

`generated/ace-items.tsv` is the whole list as text, with the reason for every label. The scripts show every rule. Always in this order:
1. `python -I -B indexer/read_index.py <folder ace-index> catalog/evidence/scan`
2. `python -I -B catalog/build_items.py` (under a minute). It writes `generated/`. The same input gives the same file.
3. `python -I -B hash/tools/make_hash_tables.py`. `hash/` takes its pieces, versions and refusals from this list. **The two files belong together:** ship both.
4. `catalog\test\build.bat` builds the reader and checks it.
5. `python -B catalog/evidence/skin/make_skin.py`, then copy its `generated/skin_data.inc` to `actions/src/`: the skin tones for "Match body to head".

The file is **version 4** (4: the tab Nails). An older reader refuses it and this reader refuses older files, so build everything that contains `items.cpp` again.

## The in-game scan
It plugs in at one place, `evidence/scan/` (the format is at the top of `scan.py`):

    python -I -B indexer/read_index.py <folder ace-index> catalog/evidence/scan
    then steps 2 to 4

The scan is in the finished list (25,433 pieces that had no known way before have a wearer now). It shows that a piece can be **loaded**, never that it saves: no label got better,
except that 14 pieces "not found" before are "Untested" now. A piece that had a name keeps it. Three got a number behind it, because the wearer the scan found made two cards look the same. A piece keeps its known wearers and gets at most 24 more, those Ace may ask for first.
The outfit of a wearer is the one Ace asked the game for when the piece came, not the number the wardrobe has for its own outfits: the game's list of outfits does not have those.
1,884 pieces in no list before were loaded, but nobody we may look at wears them (`index-unsure.tsv` of the scan). Don't add them unseen.

It adds wearers and versions to known pieces, and gives group, character, name and colour to those that lack them. A piece in no list before is added when it
has its full definition and a body tag for grown people. Everything else (93 ids) waits and is never offered.

## People who only bring clothes
298 grown people of the scan are on no page of Ace (`swap/src/wearers_data.inc`). The game is only asked for what they wear: 3,521 pieces can only be loaded through them, 1,760 of them clothes, the racer
jacket `4c919e47` among them. The others are hair, tattoos, make-up, skin details, eyes, body parts and the like. Never a head: 102 heads that only they have stay "may not ask", so nobody can get their face.
`evidence/heads-left-out.tsv` names three more heads, from wardrobes the scan left out: the list knows no wearer for them.
No label got better. Somebody looked at these 298 (`indexer/wearers-yes.txt`). `indexer/make_wearers.py` checks each one again. 9 of them stayed out for a while, because their wardrobes hold a hairstyle of a "kids" group.
They bring clothes too. The three hairstyles themselves are not offered (`generated/left-out.tsv`).
It reads `left-out.tsv`, so run it again when that file changes, and then `build_items.py`.

## Children
166 pieces are made for children, or may be. They are not in the list, and `hash/` refuses exactly these (`generated/left-out.tsv`, with the reason and
who wears them). `children.py` decides: the known list, the piece's own body tag and group tag, and the 3D model it draws. When in doubt a piece is out.

## The bare body
80 definitions are the body itself: skin layers, genitals, pubic hair, and lower bodies that draw nothing else. One rule in `bare.py` finds them, also among
ids that only a scan brings. They are not in the list. `generated/left-out-body.tsv` names each with the reason. `hash/` refuses exactly these too, on every way
in (custom hash, outfit codes, people), except the ones that are the character's own layers. Every definition we have is in exactly one of `ace-items.tsv`, `left-out.tsv`, `left-out-body.tsv`, or it waits.

## Face or body
`spots.py` says for every tattoo and make-up if it is on the face or on the body, by the game's own category. `hash/tools/make_hash_tables.py` and
`swap/tools/make_people.py` use it. After a change run both.

## Second names of people
`evidence/second-names.tsv` has other names players know a person by, for the search on the People page. `python -I -B catalog/second_names.py` checks it and writes
`generated/second-names.inc` (`build_items.py` does it too). To add one, write the model, the name and who says so in a new line, and build the menu again.
A line never adds anybody: for a model Ace doesn't offer, or a person who is left out, the script stops.

## The same drawing
`lookalikes.py` names, for a piece that Ace knows no way to load, another one that looks the same and that it can load: 894 pieces have one. 743 are tattoos, make-up, skin details and the like,
and 151 are mostly hats and glasses that are in the game twice, the same to the last value under another number.
The definitions have to be the same in everything but the strength (a number and its tag), and have to say which part of the body it is for. `generated/lookalikes.inc`
goes into the menu, which only names it on the card. Nobody has compared two of them in the game.

## Use it
Add `items.cpp` to the plugin and see the example at the top of `items.hpp`. Notes for the menu:
- `search` takes words (part of a word is enough, accents do not matter) or an id, plus tab, kind, character, label, colour and access.
  It returns indexes for `at()`, one page at a time, and the total. **The best hit comes first, so show them in this order:** the piece's own name counts more than
  its group, that more than the name of a wearer, and a whole word always more than the beginning of one or letters inside. `Query::whole` finds only whole words. Then comes what Ace can bring in. The points are in `search.py`.
- Everyday words are found through others ("jumper", "bulletproof", "stockings": `SAME_AS` in `search.py`). Brands find nothing on purpose.
- `Query::closest`: when nothing has every word, one letter of a word may be wrong ("jaket", "hodie"), or else take what the last word names ("belly piercing" gives piercings). Ask a second time with it and tell the player.
- `Item::known_from`: fits both, but so far it is known from this one (1,205 pieces). `Item::not_listed_for`: the game's tag names only the other one, but
  a person with this one's body wears it (36).
- `Kind::hidden`: "Animal parts" (2,641). No search finds them unless `hidden` is set. Leave that kind out of the menu.
- `Item::probably`: the group is a good guess (4,109 pieces). Show it as one. Never build a safety rule on it.
- `Item::access`: **loaded** in the first scan 20,833, **can ask** a grown wearer 36,799, **may not ask** any known wearer 649, **nothing known** 6,720 (2,641 of them animal parts).
  Use this and not `loaded`: 41 pieces were loaded only because the loaded save had them stored. The running game always knows better, so ask it first.
- `Item::family`: pieces with the same 3D model (6,476 models, 51,453 pieces). One card for each, with its colours.
- `Item::color`: one of 19 words for the filter, or empty. Known for 26,649. `Item::big_body`: made for a bigger body (222).
- Items whose character is not known show up for both characters. `Item::fit` says how sure the character is.
- Jason's and Lucia's version of a piece can have the same name. Within one character's list no name appears twice.
- Names are at most 70 letters long, 21 have more than 60. A name says one wearer; `carrier()` gives all of them for a second line.

## Groups
| Tab | Groups |
|---|---|
| Clothing | T-shirts and tops 5,378, Shoes 4,726, Hats and caps 4,031, Glasses 3,503, Pants 2,983, Shirts 1,980, Shorts 1,958, Bras and bikini tops 1,119, Jackets and coats 1,046, Underwear and bikini bottoms 902, Necklaces and chains 714, Masks 701, Dresses and jumpsuits 673, Bracelets 592, Watches 544, Skirts 477, Hoodies 471, Swimsuits and bodysuits 367, Rings 332, Helmets 316, Gloves 288, Bags 288, Leggings 269, Sweatshirts 215, Coveralls 202, Body armor 157, Accessories 130, Vests 110, Headphones 103, Socks 97, Outfits and uniforms 35 |
| Hair | Hairstyles 2,656, Beard and brow colors 2,310, Hair colors 1,189, Beards 560, Eyebrows 77, Body hair 62 |
| Tattoos | Other tattoos 4,447, Shop tattoos 828 |
| Body | Skin details 5,849, Eyes 2,197, Heads 2,108, Make-up 1,905, Piercings and earrings 627, Body shape 492, Body parts 413, Body hair colors 270, Skin tones 127, Eyelashes 56, Grills 41, Teeth 9 |
| Nails | Fingernails 384, Toenails 53 |
| Other | Animal parts 2,641, Other pieces 595, Unsorted 364, Car parts 34 |

Two groups are apart for a reason. "Body hair colors" is on the Body tab and brow, beard and eyelash colours are not among the hair colours: Save Garage files them
all as hair colour, and put on as one they take the character's own hair colour away. And three pieces a name table calls "Balcony Bra" stay unsorted:
one is in every look of Lucia's and is not seen, so it must not count as underwear.

The game's own category decides for beards, rings, bracelets, heads and the like, also where a source files the piece elsewhere (`OWN_CATEGORY`).

Places of tattoos are the game's own words, left and right as the character sees it. Save Garage has a few wrong (`75eb5122` is on the **left** leg). Everyday words
for a few pieces are in `evidence/extra-words.tsv` and are found too, also where they differ from the game's: `f66a1dc0` is in the zone the game calls the whole chest.
Two names follow what is seen in the game and not the game's word (`SEEN_TATTOO`): `cb2d9dcc` is on the left leg (the word says right thigh) and `ec17d8c8` on the right leg (left ribs). That is no rule for
the others in these zones (47 and 32): left and right agree in the other tattoos that were looked at and in 14 of Save Garage's 15 places, so nothing is swapped in general.
Two zones hold tattoos that the game's word does not fit, so they have a name that is true for all in them (`SEEN` in `gamewords.py`): `69dabb8b` (82 tattoos,
`f66a1dc0` is on the stomach) is "chest or belly" and not "chest, whole", and `a34e73fa` (8, `e267b179` is one of them) is "face" and not "right eyebrow".

## What the labels mean
The first rule that fits decides. "Untested" is the answer whenever nothing better is known. The texts are the ones the player reads.

| Label | Reason code | Items | Text |
|---|---|---:|---|
| Saves | `game_test_free` | 3 | Tested in the game: still worn after saving and restarting |
| Saves | `seen_in_save` | 1,928 | Seen in a save the game wrote, or kept by a PS5 after loading |
| Saves | `stayed_twice` | 74 | It stayed through at least two reloads without a storage place |
| Saves | `stayed_once` | 127 | It stayed through a reload without a storage place, and so did every piece like it |
| Saves | `own_piece_stayed` | 124 | This character's own piece. It stayed through a reload without a storage place |
| Saves | `own_piece_tested` | 1 | This character's own piece. Tested in the game: still worn after saving and restarting |
| Should save | `item_list` | 3,894 | Pieces of this kind stay in the save. This one was not tested yet |
| Should save | `own_piece` | 751 | This character's own pieces stay in the save. This one was not tested yet |
| Should save | `always_loaded` | 1,772 | Pieces the game always keeps ready stay in the save. This one was not tested yet |
| Saves, uses 1 of 23 places | `game_test_place` | 20 | Tested in the game: with a storage place it was still there after saving and restarting |
| Saves, uses 1 of 23 places | `stayed_in_place` | 64 | It stayed in a real save while it had a storage place |
| Untested | `needs_place` | 34,735 | It needs a storage place. Most pieces like it stayed in one. This one was not tested yet |
| Untested | `needs_place_masks` | 8,059 | It needs a storage place, and it may look wrong after a reload. Not tested yet |
| Untested | `gone_without_place` | 18 | Without a storage place it was gone after a reload. With one it was not tested yet |
| Untested | `was_lost` | 5 | It was lost once in a reload, even with a storage place |
| Untested | `off_after_load` | 1 | Tested once in the game: it was stored, but off after a restart. Then put it on again by hand |
| Untested | `own_outfit` | 184 | It is in one of this character's own outfits. It may need a storage place all the same. Not tested yet |
| Untested | `mark_not_loaded` | 1,223 | The game may not keep it in a storage place, and it may be gone after a restart. Not tested yet |
| Untested | `loaded_once` | 9,751 | The game had it ready when we looked. It may not need a storage place. Not tested yet |
| Untested | `list_not_loaded` | 72 | It is in the game's own item list, but the game did not accept it when we looked |
| Untested | `list_kind_unseen` | 103 | It is in the game's own item list, but no piece of this kind was seen in a save yet |
| Untested | `salon_polish` | 115 | Salon polish. Ace doesn't write the salon's own note into the save. One polish stayed after a restart all the same, the others were not tested |
| Untested | `shop_name_only` | 112 | This is only the shop entry. The game wears another piece for it, so this one may not work |
| Untested | `ps5_removed` | 934 | A PS5 took it out of the wardrobe. Wearing it was not tested yet |
| Untested | `only_in_save` | 1 | Known only from a saved game. It may have been made with an editor. Not tested yet |
| Untested | `hides_outfit` | 3 | It can make a whole outfit disappear |
| Untested | `body_hair` | 62 | Ace puts it on as a piece of the outfit. Not tested yet |
| Untested | `no_record` | 3 | Seen on a person, but we have no data for it |
| Can't be saved | `not_found` | 828 | We found it in neither the game's files nor the running game. It may not exist |
| Can't be saved | `car_part` | 34 | This is a car part. It cannot be worn |

**"Saves" means this exact piece was seen staying**: labels follow test results, not guesses.
**"Should save"** is for three groups (`item_list`, `own_piece`, `always_loaded`) in which every loaded piece we could check stayed, but nobody watched these ones.
Most `seen_in_save` pieces are there because a PS5 kept them in the wardrobe. That is not the same as seeing them worn after a reload.
A save pair proves something only for a record that got nothing new in between, and only for pieces whose place did not change.
`body_hair` is a decision, not evidence: Ace puts body hair on as a piece of the outfit, and nobody has watched one of these stay that way. Six of the 62 were seen staying
in another way, and still say "Untested".
`own_outfit` came from a test too. `3efa68a5` is in one of Lucia's outfits and was loaded in the scan, so it counted as her own. In the game it was off her within a second,
because Ace had asked nobody to keep it loaded. It has the mark `a752f342` too, so it is under `mark_not_loaded` now, as are the others like it. So a piece that others wear as well counts as own only when it is part of the character's own look, or has stayed through a load.
A new game test goes into `GAME_TEST` in `build_items.py`.
`off_after_load` is one tattoo, `00635cf8`: saved in place 2, complete, and off after a restart without Ace, while the 17 other stored pieces of that look were on.
It is the only one of them with the mark `a752f342` and the only tattoo with a template. That may be the reason, but one piece is no rule, so the others with the mark
keep their own text. The next test of one of them would tell.

## Counts
| Tab | Items | Saves | Should save | Uses a place | Untested | Can't |
|---|---:|---:|---:|---:|---:|---:|
| Clothing | 34,707 | 2,029 | 2,954 | 29 | 29,695 | 0 |
| Hair | 6,854 | 43 | 772 | 9 | 5,202 | 828 |
| Tattoos | 5,275 | 28 | 1,239 | 12 | 3,996 | 0 |
| Body | 14,531 | 147 | 1,434 | 32 | 12,918 | 0 |
| Other | 3,634 | 10 | 128 | 1 | 3,461 | 34 |
| **All** | **65,001** | **2,257** | **6,527** | **83** | **55,272** | **862** |

| Character | Items | Saves | Should save | Uses a place | Untested | Can't |
|---|---:|---:|---:|---:|---:|---:|
| Jason | 22,934 | 931 | 2,436 | 28 | 19,539 | 0 |
| Lucia | 21,491 | 1,214 | 2,419 | 39 | 17,819 | 0 |
| Both | 13,094 | 107 | 1,630 | 16 | 11,341 | 0 |
| Not known | 7,482 | 5 | 42 | 0 | 6,573 | 862 |

"Not known" includes the 2,641 animal parts.

## What is still missing
- **Unsorted:** 364. Nothing in the data says what they are.
- **Names:** 6,288 come from the game, 17,241 are descriptions, 4,989 say who wears it, 32,831 are a shape with a number, and 3,652 have only a kind and the id.
  1,670 of those are on the Hair tab, mostly colours of beards and brows.
- **Way in:** for 6,720 pieces Ace knows neither a wearer nor that the game loads them, and 649 are only on people Ace may not ask for, 128 of them heads.
- "Outfit Slot 1", "Swimwear" and the like in "Outfits and uniforms" are names of menus, not pieces.
- 1,661 items have no known version. They list the base one with `states_known = false`.

## Tests
`test_items` compares every row and 870 searches with the generator's text output, checks named pieces by code and by word, the new groups and fields, and
opens cut, altered and deliberately broken files. It runs a second time with the compiler's address checker on. The tests do not run the game.

## Thanks
Names and data come from Save Garage by NotHGM (GPL-3.0, with its NOTICE and CREDITS), VANTA (GPL-3.0) and the projects in its
NOTICE files (Kerosene, Z-ROX), VICEHOOK, and the VISE cookbook. `ace-items.bin` contains data from them, so
their licences and notices have to go with Ace.
