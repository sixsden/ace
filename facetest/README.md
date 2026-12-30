# Face test

A small plugin from the first days of Ace. It put a person's face on, watched a save and a load, and wrote down what stayed. Nobody needs it to play.
It never saves the game.

`test/pretend.*` is the reason why the folder is still here: the pretend game under the table of natives, which the tests of `actions/`, `app/` and others use.

What it showed in the real game: a stored piece is saved without what it takes from its template, so eyes could be gone after a restart. `live/src/stored.cpp` fills that in.

- `build.bat` builds the plugin, runs all tests and only then fills `dist\`. `face_test` and `plugin_test` share one pretend game, `user_test` has its own
  and only presses keys and reads the screen.
- `restart_test` is about saves: definitions with templates in readable memory, a save that drops what a piece only inherits, a load that keeps the broken copy
  until the game is closed (`World::gives_back`: both possibilities are tested).
- `src/session.cpp` has the choices, `src/check.cpp` the face check, `src/main.cpp` the window. The game itself is in `../live`.
- The code for faces comes from `swap/`, which is based on Save Garage by NotHGM (GPL-3.0). See `swap/NOTICE`.
