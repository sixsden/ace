// One new piece in one storage place, or out of it again.
//
// The way that is proven in the real game:
//   checks -> the game's own store native puts a copy of the original into a free place -> what the copy has empty and its templates have,
//   pattern, three numbers, palette, and the new number LAST -> read back -> the game's add step -> read back from the game's list
// One thing is different here: ace::live also filled values into the templates in the game's own list. Those belong to the game's
// originals, so nothing is written there. What a save then lacks: lost() below.
//
// A number the game knows already with the right content (made before, or on the other character) needs only the store native.
//
// whole_copies: the piece is put together in Ace's own memory with all lists of its templates and given to the add step, then stored by the game's native.
// That way of adding and storing is the one of whole.cpp, seen in the real game. A piece it can't be done for goes the way above.
//
// All of it in one script tick. Whatever goes wrong: the old values come back, the number of the piece first, then the place is emptied.
// If that can't be proven the answer is Broken: don't save. After an error inside the add step nothing is changed any more.
// When the game begins to save in the middle, a whole piece stays where it is until the save is done: Later, then go_on().
#pragma once
#include "ace/live/live.hpp"
#include "ace/maker/maker.hpp"
#include "last_look.hpp"
#include "tables.hpp"

namespace ace::maker {
// So many more pieces must fit into the game's list. The loaders make room first, let go of the lock, and then add without looking
// (027A35B0, 03E4A090): a piece of Ace's in between must never take the last place away from them
constexpr uint32_t kRoom = 1000;
constexpr const char* kDontSave = " Don't save. Close the game.";

enum class End : uint8_t { Done, NotStarted, TakenBack, Broken, Later };
struct Outcome { End end = End::NotStarted; std::string text; int place = -1; bool saving = false; bool fresh = false; }; // saving: it was only that, so try again when the save is done. fresh: this call has filled the place

// What the new piece will be, worked out from the original and its templates. Reads only
struct Plan {
    Piece original, want;               // want: in the place. As the game's copy of the original, filled in and changed
    std::vector<Piece> up;              // the templates, the nearest first
    Piece full;                         // with all versions and lists of the templates
    std::vector<Version> stays;         // versions only a template has, with extra textures Ace can't copy: they are not in `full`, the game finds them there
    std::string lost;                   // for the log: what a save will lack
    bool eyes = false;                  // only the iris is another one
    std::string not_whole;              // why `full` can't be used. Empty: it can
    bool whole() const { return not_whole.empty(); }
};

class Copier {
public:
    using Log = std::function<void(const std::string&)>;
    Copier(LastLook& n, live::Live& live, Engine& engine, bool whole_copies, Log log);
    ~Copier();

    std::string can(const Choice& c, uint32_t id, const swap::State& mine); // everything that can be known before. Empty: yes
    Outcome make(Who who, const Choice& c, uint32_t id);
    Outcome take_out(Who who, int place, uint32_t id);
    bool gone(Who who, int place, uint32_t id);             // read, and it is not there. false also when nobody can say
    bool pending() const { return job_ != nullptr; }
    Outcome go_on(bool last);
    void forget();                                          // another save was loaded: the places are other ones now
    bool half() const;                                      // a place may hold something that is not whole
    bool blocked() const { return blocked_; }
    Got piece(uint32_t id, Piece& out);
    bool stored_piece(Who who, int place, uint32_t id, Piece& out);
    // Is the piece in this place whole, and does the game's list have it the same way? Empty: yes
    std::string wrong_with(Who who, int place, uint32_t id, const Choice& c);
    std::string other_inside(Who who, int place, uint32_t id, const Choice& c); // the same for the player, before this piece is used. Empty: it is the right one

private:
    struct Job;
    enum class Back : uint8_t { Done, Later, Failed };
    void say(const std::string& s) const { if (log_) log_(s); }
    std::string plan(const Choice& c, uint32_t id, Plan& out); // empty: worked out
    bool fits(const Piece& p, const Plan& plan) const;      // the game's piece with this number is the one of the plan
    std::string room(const char* when);
    uint64_t place_at(Who who, int place);
    std::optional<uint32_t> stored(Who who, int place);
    Got piece_at(uint64_t at, uint32_t id, Piece& out);
    bool still_there(const Job& j, uint32_t id);
    bool put(Job& j, std::size_t i);
    bool write_all(Job& j);
    bool old_values(const Job& j);
    bool store(Job& j, uint32_t kit);
    bool list_writes(Job& j, const Piece& copy);
    std::optional<Outcome> store_known(Job& j);
    std::optional<Outcome> add(Job& j, uint64_t at, const Piece& want);
    Back take_back(Job& j);
    Outcome undone(Job& j, const std::string& text);
    Outcome settle(Job& j);
    Outcome run(Job& j, const Choice& c);

    LastLook& n_;
    live::Live& live_;
    Engine& engine_;
    Tables tables_;
    bool whole_, blocked_ = false;
    Log log_;
    std::unique_ptr<Job> job_;
    std::string why_;
};
} // namespace ace::maker
