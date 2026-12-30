# Patterns and colors

The list behind the pattern and color page: which patterns the game has, what they look like, and which clothes can take them. It is a list with a reader, not a page. Nothing here starts the game or changes a save.

## What is in it

- 12,462 of the game's 15,704 patterns, 12,221 of them on clothing. The other 3,242 are on no piece Ace knows, so they are left out.
- For each pattern: a name of its own, the look, the colors, the fabric, the kinds of clothing the game uses it on, and a real piece to put on and see it.
- 266 plain colors as dots, each with a name of its own.

What is not known is said, not guessed (12,221 clothing patterns):

| | known | not known |
|---|---|---|
| look (camo, plaid, plain ...) | 4,444 | 7,777 |
| color | 11,762 | 459 |
| fabric | 1,705 | 10,516 |
| a piece Jason or Lucia can put on to see it | 11,993 | 228 |

The words come from shop names, the game's own tags, and six patterns seen in the game. Nobody has looked at the other pictures. Only 2,422 patterns have a color the game itself measured; for the others the dot only stands for the color word (`Pattern::measured` is false). The game's color tag is not always right: in 7.6% of the names it says something else than the shop name.

## What the words mean

| Word | Meaning |
|---|---|
| On it now | The piece has this pattern now |
| Works | We saw it on this very piece in the real game |
| The game has it | The game has this shape with this pattern |
| Likely | The game has it on pieces of the same kind that share patterns with this one, or it worked on a piece that is drawn the same |
| Untested | Nobody knows |
| Doesn't show on this piece | We tried it in the real game, here or on a piece that is drawn the same |
| Not possible | Ace can't change this piece, and says why |

Underwear, bras, bikinis and swimsuits never get "Untested" patterns, none this list does not know, and none that may be see-through, also when the game itself has that pair. The last part also counts for swim shorts, bustiers, bodysuits and corsets, which are filed under other kinds and found by their name. "May be see-through" comes from the names and fabrics of the game's own pieces: nobody has looked at each pattern. The maker asks this list before it changes underwear, and without it refuses.

## How many

| | pieces | can take a pattern | of these with "The game has it" or "Likely" | how many (middle / most) | plain pieces with a color to choose |
|---|---|---|---|---|---|
| Jason, clothing | 12,033 | 8,629 | 6,579 | 130 / 1,032 | 1,669 |
| Lucia, clothing | 13,448 | 9,731 | 7,563 | 81 / 1,045 | 1,818 |
| Jason, hats, glasses, masks, headphones, helmets | 5,172 | 124 | 112 | 37 / 50 | 1 |
| Lucia, the same | 3,373 | 90 | 84 | 37 / 50 | 3 |

All other clothing patterns are "Untested" on such a piece. "Can take a pattern" means Ace knows the piece well enough to try, not that each one was tried. The rest can't be changed because the game keeps no copy of it, Ace can't get it, or Ace doesn't know how it is drawn.

Hats, glasses, masks and headphones are "Not possible": the game moves them between storage places by itself, and the maker refuses them. In the last two rows only some helmets are left.

## How good is "Likely"?

`check_rule.py` hides 5,000 combinations the game has and asks the rule for them (`generated/rule-check.txt`):

- It finds 44.8% again. Where the pattern is on another piece of that kind at all: 86.3%.
- Without the closest twins (his and her version of one garment): 33.0% and 79.3%.
- **The fair comparison:** another pattern that is just as common in that kind is offered 36.4% of the time, against 86.3%. Without twins it is 32.2% against 63.5%. A purely random pattern is offered less often (15.8%), but most of those are rare, so that number flatters the rule.
- With a fifth of all patterns hidden at once it finds 43.7% again. Only 1.7% of what it offers then is known to be in the game. Whether the rest looks good, nobody knows.

So the rule is clearly better than chance, about twice as good, not five times. "Likely" is a hint, not a promise.

The test shows how the game combines things. It does not show that every "Likely" one looks good: the game's data has no failed combinations to learn from. We tried 12 combinations in the real game. Four are in the game anyway; the rule calls the other eight "Untested", and six of those worked. So no "Likely" combination has been checked in the game with this rule.

## Why did 0e666096 stay dark on the gloves and the cross pants?

**Not solved.** No rule in the data explains it. It worked on 858eaa22 and 4146e0e7 and not on 3d087751 and 052e6d72. Looked at and ruled out:

- Palette and numbers: 858eaa22 (worked) and 3d087751 (failed) have the same ones.
- Shared patterns: 0e666096 is on one cap only and shares nothing with any of the four.
- An extra picture (1d543995) that only the two failing pieces have: f5dc2c7d shows on both, and in the game patterns are on pieces with and without it as often as by chance.

A guess, not proven: a pattern colors several zones of a piece, and the main zone of these two gets the black part of this purple and black pattern. The zones are in pictures we don't read. Offer f5dc2c7d as the purple camo: it showed on all three pieces it was tried on, and on 052e6d72 it was saved and still there after a restart.

## Plain colors

- They are for pieces without a pattern whose palette is one of four. Proven on one piece with one color: purple on the gloves 3eb23070. Navy on them was tried too, but it looks nearly the same as their black, so that try decides nothing.
- The first number says the color. With all pieces of a shape hidden, the right color word came out for 3,334 of 3,470 plain pieces (70 wrong, 66 no answer).
- A piece with a pattern keeps its colors: purple numbers changed nothing on a brown camo vest (one try). So the reader offers none there.
- The average color does nothing you can see up close (one try, green on 6a2f99fe).

## Use it

`patterns.hpp` and `patterns.cpp` need nothing else. The top of `patterns.hpp` has an example.

    python -I -B make_patterns.py      makes generated/ (half a minute)
    test\build.bat                     checks the list, builds the reader, tests it twice (once with the address checker)
    python -I -B check_rule.py         the numbers above

All three read the folders beside this one and the result of the scan plugin, `scan/ace-index`. That one is not in the repository (`BUILD.md`), so the finished list in `generated/` is. Make it again after the clothing sources change, because then Ace can get more pieces. A new try in the game is one more line in `evidence/tries.tsv`: answer `yes`, `no`, or `unclear` when nobody could tell. `unclear` proves nothing and changes no label.

The layout of `ace-patterns.bin` is in `pack()` in `make_patterns.py`. The reader refuses files that are cut, changed or of another version.

## Limits

- No pattern was tried on a helmet.
- Prints (logos, the crosses) stay when the pattern changes. Seen on 052e6d72 only.
- Children's pieces, and pieces only held-back people wear, are never offered or used as an example. The test checks that.

## Where the data is from

The scan of the running game, Ace's own item list, and Save Garage by NotHGM (GPL-3.0) for pieces that were not in the scan. Because of that last part, keep its name and licence with the list when it is shared. Nothing from VANTA is in it.
