// What Ace did, on disk: for Undo and "take off" after a restart, and to tell one save from another.
//
// No native says which save is loaded. So every step keeps the look before and after it, and every time the game saves,
// Ace keeps a picture of what it looked like. After a load the outfits are compared with all of them (Session::match).
//
//   <folder>/<files>-history/000012-before.txt, -after.txt, -base.txt   live::LookCopy, checksummed
//                            000012-left.txt                            only of a step made of two: Step::left
//                            000012-step.txt                            the rest, checksummed, written last
//                            000031-seen.txt, 000031-mark.txt           a save the game made
//                            danger.txt, danger-2.txt, danger-look.txt  "Don't save" that has to outlive a restart, twice
#pragma once
#include "ace/actions/session.hpp"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace ace::actions {

struct Session::Mine {                  // a piece Ace put on
    hash::Remembered r;
    std::uint32_t version = 0;
    bool anyway = false, custom = false;
    bool operator==(const Mine&) const = default;
};
struct Session::Step {
    enum class Is : std::uint8_t { Started, Done, Undoing, Broken } is = Is::Started; // Started, Undoing: the lists may be half written
    int id = 0, parent = 0;
    Who who = Who::Lucia;
    bool saved = false;                 // the game has saved with it on
    std::uint64_t other = 0;            // print of the other character at that time
    std::string what;
    std::vector<Mine> mine_before, mine;
    live::LookCopy before, after;
    std::optional<State> left;          // two steps in one: the look after it, without what others (the player, the game) changed between the two. Else that is `after`
    State base;                         // after it, without Ace's pieces
    bool looked = false;                // doubt was filled in. False: from a version of Ace that did not know it
    std::vector<std::uint32_t> doubt;   // on before it without a place, and had one or was lost by a load: not safe when Undo brings it back
    std::vector<std::uint32_t> safe;    // on before it without a place, and a start of the game has shown that they need none
    std::uint64_t print_before = 0, print_after = 0, key = 0; // key: the same for two steps with the same past
    void prints();
    const State& own_end() const { return left ? *left : after.state; } // what others have changed since is what differs from this
    void take_in(const Step& first);    // this one came right after `first`: one step out of both, with the number and the end of this one
};
// `on`, changed as somebody changed `from` into `to`
State with_change(State on, const State& from, const State& to);

// order inside a list does not count, hair rows are left out: a half loaded save can't tell them
std::uint64_t print_of(const State& s);
std::uint64_t print_of(const KitList& l);
bool same_look(const State& a, const State& b);
bool holds(const KitList& l, std::uint32_t kit);
bool holds(const std::vector<std::uint32_t>& l, std::uint32_t kit);

struct Session::History {
    struct Mark { int id = 0, step = 0; Who who = Who::Lucia; std::uint64_t other = 0, print = 0; State seen;
                  bool no_undo = false;                                     // Ace could not tell what was before that step
                  std::vector<std::pair<std::uint32_t, Kit>> waiting;       // outfit and piece: off after a load, still stored, and the player had not said yet if they go back on
                  bool open = false;                                        // saved in the middle of something, or with pieces off that are meant to be on: no finished look
                  bool asked = false;                                       // open only because Ace was asking "Put them back on?": the look itself stood still, and what was off in it was off
                  std::vector<std::uint32_t> off;                           // of open: what was on before or after it, and not in this save
                  bool same(const Mark& o) const { return step == o.step && print == o.print && who == o.who && other == o.other && no_undo == o.no_undo && waiting == o.waiting && open == o.open && asked == o.asked && off == o.off; } };
    struct Read { std::vector<Step> steps; std::vector<Mark> marks; std::optional<Danger> danger; int last = 0, damaged = 0, locked = 0; bool failed = false; };

    History(std::filesystem::path folder, bool thread, std::function<void(const std::string&)> log);
    ~History() { end(); }
    void end();                         // finishes what is waiting to be written

    bool ready();                       // everything from the last time has been read
    const Step* step(int id) const { const auto i = steps.find(id); return i == steps.end() ? nullptr : &i->second; }
    int next() { return ++last; }

    int keep(Step s);                   // a ticket: on disk when done(ticket) says 1
    void set(int id, Step::Is is, bool saved = false); // later, in order
    void drop(int id);                  // nothing came of it
    int keep_mark(Mark m, int instead = 0); // its number, by which the later one of two saves is known. instead: this one goes
    void drop_mark(int id);
    const Mark* mark(int id) const { const auto i = std::find_if(marks.begin(), marks.end(), [&](const Mark& m) { return m.id == id; }); return i == marks.end() ? nullptr : &*i; }
    const Mark* last_mark(Who who, std::uint64_t print) const { const auto i = std::find_if(marks.rbegin(), marks.rend(), [&](const Mark& m) { return m.who == who && m.print == print; }); return i == marks.rend() ? nullptr : &*i; } // of the saves that looked like this
    void keep_danger(const Danger* d);  // nullptr: over
    int done(int ticket);               // 0 not yet, 1 written and read back, -1 failed

    std::map<int, Step> steps;
    std::vector<Mark> marks;            // oldest first
    std::optional<Danger> danger;
    int damaged = 0;                    // so many files could not be read, or belong to one that is gone
    int locked = 0;                     // so many files another program did not let go of
    bool failed = false;                // nothing could be read at all

private:
    static constexpr std::size_t kSteps = 60, kMarks = 60; // per character
    std::filesystem::path file(int id, const char* what) const;
    int later(std::function<bool()> f);
    void work();
    Read read() const;
    bool write(const Step& s) const;
    void prune(Who who);

    std::filesystem::path folder_;
    std::function<void(const std::string&)> log_;
    int last = 0, ticket_ = 0;
    bool ready_ = false;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::pair<int, std::function<bool()>>> todo_;
    std::map<int, bool> results_;
    std::optional<Read> read_;
    bool ending_ = false, flush_ = false;
    std::thread thread_;
};

} // namespace ace::actions
