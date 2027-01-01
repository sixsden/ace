<img src="readme/ace-1.svg" width="100%" alt="ace. Change how Lucia and Jason look, inside the game.">

A menu inside GTA VI. Press **Home**, pick something, and it is on. Every piece has a label that says what is known about saving it. Story mode only.

<img src="readme/game.webp" width="100%" alt="Four pictures from the game: Lucia with a new face, tattoos and a red cap, Lucia after a restart without the cap, Jason in a purple camo vest, Jason in purple camo pants">

From the real game, made with earlier test builds. Lucia before saving and after a restart (hats come off at every load, and Ace says so), then a vest and pants with another pattern.

## Install

1. Get `Ace-Installer.exe` from [Releases](https://github.com/sixsden/ace/releases).
2. Close the game and start the installer. It finds your port, puts in Ace and [VISE](https://github.com/letilav0/VISE), which loads it, and looks on GitHub for newer versions of both.
3. Start the game and press **Home**.

Windows warns about an unknown publisher, because the installer is not signed. Press *More info*, then *Run anyway*.

## What it changes

<img src="readme/person-1.svg" width="100%" alt="A person made of letters, with red lines to the words people, tattoos, nails, hair, clothes, patterns and body">

**Clothing, Hair, Tattoos, Nails, Body, Other.** Search, filter by color, put on.

<img src="readme/clothing.webp" width="100%" alt="The page Clothing: cards with a name, a color and a label like Saves or Should save, and beside them the chosen piece with the button Put on">

**Patterns.** Give a piece of clothing another pattern or color. Ace says how sure it is before anything changes.

<img src="readme/patterns.webp" width="100%" alt="The page Patterns: camo and plain patterns for a body armor, marked Works, The game has it or Untested">

**Wearing.** Everything the character has on, whoever put it there. Take off one piece or all clothes.

<img src="readme/wearing.webp" width="100%" alt="The page Wearing: shoes, shirt, pants, bracelet, brows and hair, each with its label and the button Take off">

**People.** Take the face, hair, body or clothes of somebody else in the game. **Custom hash** is there too: paste the number of a piece, and Ace says what it is. Outfit and body codes from Save Garage work as well.

**Skin tone and eye color.** On Body, press **Colors**: 44 skin tones and 14 eye colors, for your own look and for anybody you take from People. **Normal** brings back what belongs to the face.

**NPC codes.** Copy a line of Kerosene's saved NPCs (it starts with `npc.`), then press **Paste NPC code** on the page People. Ace shows every piece that is in it, and you tick what you want: the face, hair, body or clothes, or single pieces. Several codes can be pasted at once. One Undo takes all of it off.

The menu pictures come from Ace's test program, so your character is not in them. In the game a camera shows Lucia or Jason beside the menu.

| | |
|---|---|
| `Home` | open and close |
| just type | search |
| arrow keys, `Enter` | choose, put on |
| `Ctrl Z` | undo |
| drag and scroll beside the menu | turn the character, zoom |

Mouse and keyboard only. The key and a few other things are in `ace.ini`.

## Good to know

- **Keep a copy of your saves.** Ace changes the running game, and the game writes the save. Try new things in an empty slot first.
- Played so far only on VODKA 0.9.2 with VISE 1.1.0 and 1.2.2 and game build 1.0.2.1. Other ports and console saves are not tried.
- Most pieces are marked **Untested**. That means nobody knows yet if a save keeps them.
- What can't be saved says so, and Ace asks before it goes on. If you see a red **DON'T SAVE**, don't.
- Checked after a save and a restart, with one save on VODKA: a jacket with another pattern came back complete, so no shirt pokes through it, "No sunburn" stayed, and so did a skin tone and green eyes on another person. A few clothes have an extra texture that Ace can't copy into a save. The rest of the piece is saved.

## Build it

Needs Windows and the Visual Studio 2022 Build Tools with C++ and CMake.

```bat
git clone https://github.com/sixsden/ace
cd ace
git clone --branch v1.1.0 --depth 1 https://github.com/letilav0/VISE ref/vise
app\build.bat
```

The seven files in `app\dist` go into the folder `plugins` of your port. They belong together: never mix two versions. How Ace works inside is in [app/README.md](app/README.md).

How to build the installer, the tests, and what can't be made again from here: [BUILD.md](BUILD.md).

## Credits

Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)

Ace is a modified version of parts of Save Garage, not the official one. NotHGM does not make, check or support it.

Also with work and data from [Boyley1996](https://github.com/Boyley1996), KLVS and Z-ROX, VANTA / Modmee Character Editor, Kerosene, VICEHOOK, and VISE by letilav0. Who made what is in [NOTICE](NOTICE).

Licence: [GPL-3.0](LICENSE), no warranty. The fonts in the pictures are Archivo and JetBrains Mono, under the Open Font License.

Made by fans. Not made or approved by Rockstar Games or Take-Two Interactive. The pictures from the game show their work.
