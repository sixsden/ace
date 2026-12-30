// Puts a normal piece of the game into a storage place with all the lists its templates have, so that the save has them. The piece keeps its own number.
//
// The game's list of loaded pieces keeps the first definition of a number until nobody uses it, so a fuller one can't be added under the same number,
// and Ace never changes the one that is there. So, all in one script tick:
//   1. the piece is put together in Ace's own memory: its own values, then what the game itself finds along the templates, under a helper number
//   2. the game's add step takes that into its list. It makes a deep copy, so Ace's memory is free again after the call (engine.hpp)
//   3. the add step once more, with the piece as it is in the list: only its users and those of its templates go up by one. That is the use the
//      place will have, and what the game gives back when the place is emptied
//   4. the game's own native stores the helper piece: every list in the place is the game's own memory
//   5. one value of 4 bytes is written: the piece's own number over the helper number. (The maker does that too: seen in the real game)
// The link to the template stays in the place, as in every piece the game stores. Nothing is written into the list, the piece itself or its templates.
// What stays behind until the game is closed: the helper piece in the list. No outfit, no place and no save has it.
//
// How lists come together: links, hide masks and 7e43b9a9 from the nearest one that is not empty, extra textures too,
// state tags from all. The same as Save Garage's full copies in 112,381 of 112,381 states. 3b7601de belongs to the running game: never copied.
//
// Anything odd before step 4: nothing is stored, and the caller does it the old way. After step 4: the place is emptied again, then the same.
// complete_clothes in ace.ini switches it. Seen in the real game: jackets of both characters, complete in the place. Not yet after a save and a load.
#pragma once
#include "ace/live/whole.hpp"
#include "ace/maker/engine.hpp"
#include "ace/maker/maker.hpp"

namespace ace::maker {
class WholeCopies final : public live::WholeStore {
public:
    struct Options {
        std::function<void(const std::string&)> log;
        std::function<bool(uint32_t)> wanted;      // only these pieces
        std::function<bool(uint32_t)> of_the_game; // no helper number may be one of these. menu.hpp
    };
    WholeCopies(live::Natives& natives, Engine& engine, Options options);
    ~WholeCopies() override;
    Result store(Who who, int place, uint32_t kit) override;
    // Not empty: show it large, and hold the Session still. Until the game is closed
    const std::string& dont_save() const { return dont_save_; }

private:
    struct Work;
    std::unique_ptr<Work> work_;
    std::string dont_save_;
};
} // namespace ace::maker
