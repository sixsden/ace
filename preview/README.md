# Live preview

Films the character you play beside Ace's menu, with one camera of its own. It only shows: it never dresses anybody, never makes anybody, and never saves.
It has worked in the real game.

`include/ace/preview/preview.hpp` is all that `app/` needs. `src/preview.cpp` has the states and gives the camera back, `src/framing.cpp` the camera math,
`src/shots.cpp` which view fits which piece, `src/used.hpp` every native it calls.

`plugin/main.cpp` is a small test plugin with the same picture and no menu. Keys: Home opens and closes, 1 to 6 pick the view, the arrow keys turn and lift,
Page Up and Page Down zoom, L changes the lamps, F the free part, K twice crashes it on purpose. Take Ace out of the plugin folder first. Nobody needs it to play.

- `build.bat` builds, runs all tests and only then fills `dist\`. One part alone: `build\frame_test.exe walls`, `build\state_test.exe crashes`.
- `ms` is the PC's own clock (`QueryPerformanceCounter`), in `tick` and in `end_of_tick`. Never VISE's time step added up: that one stands still in a pause.
- `test/stage.cpp` is the pretend game. It writes down everything that must never happen, for example a native that is not on the list.
- Ace's own code. The places and colors of the lamps are from VANTA / Modmee Character Editor 11.20 (GPL-3.0). Licence: GPL-3.0, like the rest of Ace.
