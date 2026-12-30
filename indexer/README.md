# Ace index

A small plugin that lets the game list its own clothes, hair, tattoos and faces: what is loaded, and what other people wear.
It finds pieces that are in none of our lists, and people who wear the pieces we have no way to load.

**It only reads.** It puts nothing on, stores nothing and saves nothing. It is a tool for whoever works on Ace's lists. Nobody needs it to play.

Take Ace and VANTA out of the game's plugin folder first and work on a copy of your save. Home opens the window. **1 Quick test** loads six wardrobes it knows and compares
them, **2 Scan everything** goes over all of them, **3 Stop** stops; the next start goes on from there. Don't load a save while it runs. It writes the folder `ace-index`
(about 70 MB) and `ace-index.log` beside itself.

## After the run

`python -I -B indexer/read_index.py <folder ace-index>` writes to `indexer/build/result`:

| File | What |
|---|---|
| `report.txt` | The numbers, the named pieces, differences from our drawing data, what was left out and why |
| `index-pieces.tsv` | One row for each piece that may be worn, for `catalog/build_items.py` (`catalog/README.md`, "The in-game scan"). The outfit of a wearer is the one Ace asked for when the piece came |
| `index-unsure.tsv` | The same for pieces a person has to check first, with the reason in the last column. Don't add them unseen |
| `index-drawings.txt` | Full definitions our drawing data lacks, written like VANTA's `rpf_drawings.txt` |

## Children

- `models.py` sorts all 2,803 known models. `models-left-out.txt` has the full lists with reasons.
- Asked for: 1,782. Children, never: 17. Held back, to be checked by a person: 297. Nothing known about them: 431. Not people: 276.
- **Nothing known** means: a name like `ie_ccrash_m_00`, in none of our lists of people, and no known clothes. Nobody can say how old they are, so
  they are not asked for. New pieces are most likely there. Look at them in the game, then put the names of grown people into
  `indexer/looked-at.txt`, one in a line, and build again. Children and people with a known piece of a child stay out even then.
- Models with `s_` in front are people at work (police, fire brigade, shops) and count as grown. That is our judgement, not a fact from the game.
- Models without a name, and story persons nobody has looked at, need at least three known clothes or shoes for a grown body. Hats, masks,
  glasses and the like don't count.
- A wardrobe that a child or a held-back model uses is not asked for, also when a grown person shares it. One that only people we know nothing
  about use is not asked for either.
- If a wardrobe holds one piece made for a child, nothing of that wardrobe is listed as something to wear. One exception, by name:
  `10db4714` is an empty placeholder tagged "infant", without shape, texture or template. The game puts it into the wardrobes of bus drivers
  and builders. It is never listed itself, and Ace checks in the game that it is really empty.
- If the plugin can't tell a child's wardrobe apart, it asks for nothing at all.
- A piece whose template is a known child's piece counts as a child's, also when the template is not loaded.
- Before anything is written, Ace looks once more whether a left-out wardrobe was loaded in the meantime.
- `read_index.py` applies all of this again. It refuses when the list of people is not complete.
- The wearer of the racer jacket 4c919e47, `b690372a3e5ef3db`, has no name. It is asked for: we know 22 pieces of it, 17 of them clothes or
  shoes for a grown body (sport suits, biker jackets), and none is for a child.

## People who only bring clothes

`python -I -B indexer/make_wearers.py <folder ace-index>` writes `swap/src/wearers_data.inc`: grown people who are on no page, whom Ace asks the game for only to get what they wear:
clothes, hair, tattoos and the like. Never a head: the 102 heads that only they have can't go on.
Each one has to be in `wearers-yes.txt` (298 people somebody looked at; no script adds a line), and has to pass all rules at the top of the script. All 298 do. Nine of them have a hairstyle of a "kids" group in their
wardrobe: that does not count against the person, and the hairstyles stay out. The script also writes `catalog/evidence/heads-left-out.tsv`.
`looked-at-adults.txt`: twelve people that `models.py` holds back and that somebody has looked at: they are adults. They stay on the People page. The test is
`python -I -B indexer/test/wearers_test.py <empty folder>`.

## The files

Four text files. Every line ends with ` .`; a line without it was cut off and does not count. Numbers are hexadecimal unless noted.

| File | Line | Meaning |
|---|---|---|
| models.txt | `G` | pieces, room, pieces for other bodies, room (decimal) |
| | `M model use wardrobe body person outfits...` | use: 0 asked for, 1 held back, 2 child, 4 nothing known |
| | `L wardrobe outfits [nobody]` | every wardrobe the game lists (outfits decimal). nobody: no model of ours has it |
| | `B wardrobe reason` | left out |
| | `Z` | the list is complete. It is written to `models.new` first, and replaces `models.txt` only when it is whole |
| pieces.txt | `P list id template category palette colour colour colour a41d353b e13ebaf8 tags tags2 states`, then 13 words a state | the full definition. list: 0 for Jason and Lucia, 1 for other bodies |
| | a state: `id 46d26d93 shape texture texture material layer extras links masks own more tags` | extras b70a22c1, links 83698d93, masks 35ff19d7 (what it hides), own 3b7601de, more 7e43b9a9 |
| | `K id` | seen, but made for a child: every wardrobe that has it is left out |
| | `N id` | seen, but only in a left-out wardrobe at that moment. An ordinary piece: other wardrobes that have it stay free |
| wardrobes.txt | `W wardrobe l/r pieces...` | l: Ace asked for it, r: it was loaded already |
| | `O wardrobe outfit piece[/state]...` | without a state it is 44e21c90 |
| | `X` and `Y` | a piece or outfit the wardrobe names, but the game did not give. After a second `W` of the same wardrobe only the new ones count |
| | `C wardrobe pieces...` | a left-out wardrobe that was loaded |
| | `E wardrobe` | read to the end |
| progress.txt | `begin part ask done fail held stays drop again quick complete end` | the journal: how it goes on after a restart |

Lists are `key:value,value;key:value`, and `-` when empty. Known values are not worked out here: what comes from a template stays 0.

## The tables (game 1.0.2.1, stamp 6af783d4)

Checked in the program file on the disk, not in the running game. `locate_test` looks for the code patterns again at each build: each is there
once, and one changed byte makes the plugin refuse.

| What | Address | Read from |
|---|---|---|
| Loaded wardrobes | 0AB56D50 | 03E4C500, 03E4C6A0 (ready), 03E4D460 (pieces), 03E4D350 (outfits), 03E4CDF0 (removal) |
| Lists of loaded pieces | 0AB566C0 | 03E4A090, 00065FB0 with 03E24460, 03E4A410 (removal) |
| Lists of loaded outfits | 0AB56730 | 0076AE80, 006D2A80 with 03E22FC0 |
| Outfits of all wardrobes | 078A9640 | 00FB4C70 (this one function is also called) |
| Lock of both lists (pieces and outfits) | 098D4618 | 03E4A0AE and 0076AE90, taken by 00004B40, released by 04D9DAB0 |
| Lock of the loaded wardrobes | 098D45F8 | 03E4C507 |
| Models | 076D5CD0, 076D5C98, 076D5CA0, 076D5CC0 | 000BF810, 04E929D0 |
| A piece, 0x58 bytes, and its states, 0xB8 | | `live/include/ace/live/stored.hpp` |

Ace never takes a lock of the game, it only looks at it. Everything is read, then the lock must be free, then everything is read again and must
be the same. Without the look at the lock a half-moved piece can be read the same way twice: 99 of 7.2 million in a test with two threads.
No address is kept.

**Requests.** The game keeps a request only by what was asked for, without a name on it. If a save is loaded, the old requests are probably thrown
away (our reading of the code), and the same request can then belong to somebody in the street. So Ace gives its requests back when the
screen starts to fade out. If the loading comes without a sign, or Ace can't tell, it does not give them back. Up to two wardrobes then stay
loaded. After more than ten of these it stops and asks for a new start.

## Limits

- At most two wardrobes at a time, each given back once. Each may take 10 seconds; up to three outfits are tried, two rounds.
- After giving back it waits up to 5 seconds until the wardrobe is gone.
- It waits, and after a minute stops, when the game's list has 5,000 pieces more than at the start, more than 34,000, or fewer than 500 free.
- Five failures in a row: it stops. Not in the second try.
- The list of outfits also has a limited room. Nobody knows how much is normal, so Ace does not wait for it. The log says how full it was at the
  start, at the end and at most.
- Its own work: 0.7 ms a tick is the limit it aims for, and a quarter of it is always kept for the reading when the game answers slowly. The log says how much it really was.
- It refuses to start beside VANTA or another Ace plugin.

## Build

`indexer\build.bat` makes the data, builds, runs all tests at low priority and puts `ace-index.asi` in `dist\` only when every test passed.
The tests use a pretend game that keeps its tables like the real one. That it behaves like the real one is our reading of the code.

