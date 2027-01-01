// New looks for clothes: a copy of a piece the game has, with another pattern, or for a piece without a pattern with another palette and
// its three numbers. The copy gets a number of its own, stands in one of the 23 storage places, and so the game saves it.
//
//   Maker m(natives, session.game(), engine, maker::options(...));   // one for the whole run of the game, script tick only
//   every script tick:       m.tick(now_ms);                         // after session.tick()
//   before the question:     Count c = m.count(who, choices);        // reads only. Show c.text: how many places, how many are free
//   the button:              m.make(who, choices);                   // all of them or none
//   until it has ended:      m.reply();                              // Working, Done, Failed
//   Done:                    the pieces are in storage places and the game knows them. Now they go on like any other piece
//   m.dont_save() not empty: show it large until the game is closed
//
// It never dresses anybody and never writes an outfit: that stays with ace::actions. See README.md for the calls in order.
#pragma once
#include "ace/live/live.hpp"
#include "ace/maker/engine.hpp"
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <shared_mutex>

namespace ace::maker {
using swap::Who;

struct Choice {
    uint32_t original = 0;              // the piece it starts from
    uint32_t pattern = 0;               // one the game has. 0: none is chosen, then a palette has to be
    uint32_t palette = 0;               // only for a piece without a pattern: on others it does nothing (seen in the real game)
    std::array<uint8_t, 3> numbers{};   // rows of that palette
    uint32_t lender = 0;                // a piece that has this palette. It is loaded first: that proves that the game has the palette. Not part of the number
    uint8_t test = 0;                   // only for pieces that Ace's tests made before this library, so that a save with one is known. Leave it 0
    uint64_t picture = 0;               // only for eyes, and then alone: the iris, one of irises.hpp. Everything else stays as in the original
};
// The number of the new piece: always the same for the same choice, on every PC. The first 4 bytes (low byte first) of SHA-256 over
// "ace-piece-2|original|pattern|palette|n|n|n|00000000|0". 0: the choice makes no sense
// For eyes with another iris: "ace-piece-3|original|picture", the picture with 16 digits
// The two at the end of the first one: the average color is cleared, because it belongs to the old look, and there is no second try. A number that is taken is refused
uint32_t id_of(const Choice& c);
inline constexpr const char* kSameEyes = "These eyes have this color already."; // how the answer begins when the original has the wanted iris itself: then it goes on, and no copy is needed
inline constexpr uint32_t kEyesBase = 0x44e21c90; // the version of eyes that says which iris they have. Every pair has it, itself or from a template

struct Wearer { const swap::Person* person = nullptr; uint32_t outfit = 0; }; // somebody whose clothes bring a piece into the game

struct Options {
    std::filesystem::path folder;       // <folder>/<files>-made.txt and -made-copy.txt: what was made. Undo needs one of them: when a place is empty again nothing else knows it
    std::string files = "ace";
    std::function<void(const std::string&)> log;
    // What the item list says. menu.hpp fills these in
    std::function<std::string(Who, const Choice&)> refuse;               // why not, for the player. Empty: it may be made
    std::function<bool(uint32_t)> of_the_game;                           // the number belongs to a piece of the game
    std::function<std::vector<Wearer>(Who, uint32_t)> wearers;           // whom to load for a piece, the best first. Never a child
    std::function<uint32_t(uint32_t)> lender;                            // a piece that has this palette, for a choice without one
    std::function<void(const std::function<bool(uint32_t)>&)> originals; // calls back with every piece that can be an original, until it gets true
    std::function<bool()> wait;                                          // true: somebody else is changing clothes right now
    // complete_clothes in ace.ini switches it on. The new piece is put together in Ace's own memory, with everything its templates have, and handed
    // to the game's add step. Then nothing at all is written into the game's memory, a saved piece has all its small lists, and an original
    // that is stored already is no obstacle. A piece Ace can't copy whole is made the other way, and the log says why
    bool whole_copies = false;
};

enum class How : uint8_t { Done, Failed, Working };
struct Reply {
    How how = How::Failed;
    std::string text;                   // for the player
    std::vector<uint32_t> ids;          // make(), Done: one for each choice, in the same order
};
struct Line {
    uint32_t id = 0;
    bool stored = false;                // in a place of this character already: uses no other one
    std::string why;                    // not empty: it can't be made
};
struct Count {
    bool ok = false;                    // all of them can be made, as far as can be said before they are loaded
    int needed = 0, free = 0;           // places
    std::vector<Line> lines;            // for each choice
    std::string text;                   // "This uses 2 storage places. 5 are free."
};
struct Made { uint32_t id = 0; int place = -1; Choice choice; bool whole = true; std::string trouble; }; // whole: false: `trouble` says for the log what is wrong

class Copier; class Tables; class LastLook;

class Maker {
public:
    // natives: the same the Live works on. All of them outlive the maker
    Maker(live::Natives& natives, live::Live& live, Engine& engine, Options options);
    ~Maker();                                               // on the script tick: lets go of the people it loaded
    Maker(const Maker&) = delete;
    Maker& operator=(const Maker&) = delete;

    void tick(int64_t now_ms);

    Count count(Who who, const std::vector<Choice>& choices);
    Reply make(Who who, std::vector<Choice> choices);       // 1 to 20
    Reply remove(Who who, std::vector<uint32_t> ids);       // empties their places. Refused while an outfit or the character still has one
    const Reply& reply() const { return reply_; }
    bool busy() const { return stage_ != Stage::Idle; }
    void cancel();                                          // while people are loaded. After that it runs to its end
    const std::string& dont_save() const { return dont_save_; }
    bool blocked() const;                                   // an error happened inside the game: nothing is made any more until it is started again
    const std::string& note() const { return note_; }       // the last run ended in the middle of a piece. For the log or a small line

    // What Ace has made. Everybody who asks a list of the game's pieces about a number asks here first: see stand_in
    void learn(const Choice& c);                            // somebody else has kept what a piece was made from: fills a gap in the file. The number proves it
    std::optional<Choice> choice_of(uint32_t id) const;     // from the file, and what made() has found out. No natives, any thread
    uint32_t stand_in(uint32_t id) const { const auto c = choice_of(id); return c ? c->original : 0; } // the piece whose name, kind, slot and wearers count. 0: Ace has not made it
    static uint32_t made_from(const void* maker, uint32_t id) noexcept { try { return static_cast<const Maker*>(maker)->stand_in(id); } catch (...) { return 0; } } // for Index::set_made and Table::set_made
    uint64_t picture_of(uint32_t id);                       // the iris of a loaded pair of eyes, out of the game itself, also when only a template names it. 0: it can't be read right now, or has none
    static bool made_eyes(const void* maker, uint32_t id) noexcept { try { const auto c = static_cast<const Maker*>(maker)->choice_of(id); return c && c->picture; } catch (...) { return false; } } // for swap::set_made_eyes
    std::vector<Made> made(Who who);                        // in places of this character now. Also what another PC has made. Not every frame
    std::vector<uint32_t> unused(Who who);                  // of these: in no outfit and not on the character. remove() takes them out. Empty too while the clothes can't be read

private:
    enum class Stage : uint8_t { Idle, Load, Make, GoOn, Back, Remove };
    struct Loading { int request = 0; uint32_t kit = 0; int64_t since = 0; };
    void say(const std::string& s) const { if (options_.log) options_.log(s); }
    Reply refuse(std::string why) { say("maker: refused: " + why); return {How::Failed, std::move(why), {}}; }
    void finish(How how, std::string text);
    void broken(std::string text);
    std::string no_sense(Who who, const Choice& c) const;
    uint32_t lender_of(const Choice& c) const;
    std::vector<uint32_t> missing();
    void load(int64_t now);
    void work(int64_t now);
    void go_on(int64_t now);
    void back(int64_t now);
    void take_out(int64_t now);
    void let_go();
    std::string left() const;
    std::optional<std::vector<uint32_t>> not_in_use(Who who); // nullopt: it can't be read right now
    std::filesystem::path book(int n) const;                // 0: the file, 1: its copy
    void read_book();                                       // what has not been read yet. Again and again while another program holds one of them
    std::optional<std::size_t> read_book(const std::filesystem::path& file); // how many good lines. None: it is there and can't be read
    bool write_book(const std::string& running);
    bool write_book(const std::filesystem::path& to, const std::filesystem::path& part, const std::string& running);
    std::optional<Choice> find_out(uint32_t id, uint32_t pattern, uint32_t palette, std::array<uint8_t, 3> numbers, uint64_t picture);

    live::Live& live_;
    Options options_;
    std::unique_ptr<LastLook> look_;
    std::unique_ptr<Copier> copier_;
    void remember(uint32_t id, const Choice& c);
    mutable std::shared_mutex lock_;                        // of book_: the menu's drawing thread may ask stand_in()
    std::map<uint32_t, Choice> book_;
    std::map<uint32_t, bool> strange_;                      // looked at, and not made by Ace
    Stage stage_ = Stage::Idle;
    Reply reply_;
    std::string dont_save_, note_, why_;
    bool not_the_same_ = false;                             // the two files
    std::optional<std::size_t> lines_[2];                   // read, with so many good lines. Until then nothing is written over that file
    int64_t read_at_ = 0;
    Who who_ = Who::Lucia;
    std::vector<Choice> choices_;
    std::vector<uint32_t> ids_;                             // of choices_, or what has to be taken out
    std::size_t next_ = 0;
    struct Done { uint32_t id; int place; };
    std::vector<Done> done_;                                // by this make(): taken back when a later one fails
    std::vector<Loading> loading_;                          // held until the end
    std::map<uint32_t, std::size_t> asked_;                 // so many wearers of a piece were asked
    int64_t since_ = -1, now_ = 0;
    int loads_ = 0;
    bool saved_between_ = false;
};
} // namespace ace::maker
