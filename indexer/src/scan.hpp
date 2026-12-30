// The run itself: look at what is loaded, then have the game load one wardrobe after the other, read it, give it back.
// One step at a time on the script tick, never more work in a tick than Limits::budget_us.
#pragma once
#include "data.hpp"
#include "store.hpp"
#include <atomic>
#include <functional>
#include <mutex>
#include <unordered_map>

namespace ace::index {
enum class Action : uint8_t { None, Quick, Full, Stop, Close };
struct Entry { Action action = Action::Close; std::string text; bool on = true; };
struct Line { std::string text; int mood = 0; }; // 1 good, 2 bad
struct View { std::vector<Entry> menu; std::string status, progress, banner; std::vector<Line> lines; };

struct Limits {
    double budget_us = 700;
    int64_t load_ms = 10'000, entry_ms = 2'000, gone_ms = 5'000, calm_ms = 1'000, silent_ms = 1'000, full_ms = 60'000;
    int64_t gap_ms = 3'000, queued_ms = 20'000, late_ms = 1'500;
    int side_by_side = 2, outfits = 3, tries = 40, fails_in_a_row = 5, forgotten = 10;
    uint32_t growth = 5'000, most = 34'000, spare = 500;
};

class Scan {
public:
    using Log = std::function<void(const std::string&)>;
    // broken: why this game can't be read, or empty
    Scan(Game& game, Store& store, Data data, Limits limits, Log log, std::string broken);
    void press(Action a) { pending_.store(a); } // any thread
    View view() const;                          // any thread
    void block(const std::string& why);         // another plugin is in the way: nothing is started, what runs is stopped
    void tick(int64_t now_ms);
    void no_answer() { touch_lost_ = true; }     // for a while there was no way to ask the game anything
    void shut();                                // the plugin goes: note that this was no crash. Asks the game nothing
    bool idle() const { return phase_ == Phase::Idle && jobs_.empty(); }
    int held_requests() const;
private:
    enum class Phase : uint8_t { Idle, Look, Run };
    // Soft: nothing new is asked for. Save: nothing is asked for or given back, what is open stays open. Hard: the game is left alone
    enum class Pause : uint8_t { None, Soft, Save, Hard };
    enum class Stage : uint8_t { Ask, Loading, Entry, Pieces, Outfits, Check, Write, Release, Gone };
    struct Way { uint64_t model = 0; uint32_t outfit = 0; };
    struct Found { uint32_t id = 0; std::string text; };
    struct Job {
        uint32_t id = 0;
        std::vector<Way> ways;
        std::size_t way = 0;
        Stage stage = Stage::Ask;
        Handle request;
        int64_t since = 0, asked_at = 0;
        int tries = 0, rounds = 0;
        Wardrobe home;
        std::size_t at = 0;
        std::vector<Found> out;                  // finished lines, written when the whole wardrobe is known to be fine
        std::vector<uint32_t> missing;           // not in the list of loaded pieces the first time
        std::vector<uint32_t> lost;              // and not the second time either
        int64_t from = 0;                        // when reading began
        std::vector<std::string> notes;          // lines for wardrobes.txt
        std::unordered_set<uint32_t> seen;       // read in this round
        bool second = false;
        uint32_t child = 0;                      // a piece for a child was in it
        bool resident = false;                   // read where it was, without asking for it
        bool over = false, good = false, noted = false; // noted: the request is in progress.txt
    };
    struct Quick { uint64_t model = 0; uint32_t home = 0; std::size_t expected = 0, found = 0, pieces = 0; bool read = false, gone = false; int64_t ms = 0; std::string why; };

    double spent();
    // the questions of a tick can be slow: a quarter of the time is always left for the work, or the scan would stand still for ever
    bool time_left() { const double now = g_.now_us(); return now - started_us_ < limits_.budget_us || now - work_us_ < limits_.budget_us / 4; }
    void look_around(int64_t passed);
    void let_go();
    bool flag(std::size_t i, uint64_t hash);
    void start(Action a);
    void finish(const std::string& status, int mood = 0);
    void stop(const std::string& status);
    // the first look
    void look();
    bool look_models();
    bool look_wardrobes();
    Got look_closed(uint32_t id);
    bool look_late();
    bool look_pieces(uint8_t catalogue);
    void look_outfit_room();
    bool leftovers(bool all);
    void plan();
    // the run
    void feed();
    void work(Job& j);
    void ask(Job& j);
    void read(Job& j);
    Got take(uint8_t catalogue, uint32_t id, std::vector<Found>& out, std::unordered_set<uint32_t>& seen, uint32_t& child);
    void write(Job& j);
    void written(uint8_t catalogue, uint32_t id);
    void give_back(Job& j);
    void fail(Job& j, const std::string& why);
    void hold(Job& j);
    void judge_quick();
    bool save(Store::File f, const std::string& lines);
    void show();
    std::string name_of(uint32_t wardrobe) const;

    Game& g_;
    Reader r_;
    Store& store_;
    const Data data_;
    const Limits limits_;
    Log log_;
    std::string broken_, blocked_;
    std::atomic<Action> pending_{Action::None};
    mutable std::mutex lock_;
    View view_;

    Phase phase_ = Phase::Idle;
    Action what_ = Action::None;
    int64_t now_ = 0, shown_ = -1, calm_from_ = 0;
    double started_us_ = 0, work_us_ = 0;
    bool stopping_ = false, careful_ = false;
    std::string end_status_;
    int end_mood_ = 0;
    // what is going on
    struct Flag { bool value = false; int64_t at = -1; };
    std::array<Flag, 9> flags_;
    int64_t queued_since_ = -1;
    bool saving_ = false, ours_ = true, touch_lost_ = false; // ours_: nothing happened that could have taken our requests away
    Flag who_;
    Handle ped_;
    Pause pause_ = Pause::None;
    std::string why_;
    // the first look
    int step_ = 0;
    std::size_t at_ = 0;
    int again_ = 0, bad_ticks_ = 0, odd_ = 0;
    std::vector<uint32_t> ids_, homes_;               // homes_: all that may be asked for, in the order of our list
    std::vector<Job> looking_;                         // the loaded wardrobe being read, one or none
    std::unordered_set<uint32_t> closed_read_;         // loaded wardrobes that are left out, looked through
    std::unordered_set<uint32_t> open_ids_, closed_ids_; // pieces of loaded wardrobes: of grown people, and of the closed ones
    std::vector<Found> found_;
    std::unordered_set<uint32_t> seen_;
    std::unordered_map<uint32_t, std::vector<Way>> ways_;
    std::unordered_map<uint32_t, std::string> closed_; // wardrobes never asked for, and why
    std::unordered_set<uint32_t> unknown_;             // used by somebody nothing is known about
    std::unordered_map<uint64_t, uint32_t> home_of_;
    std::string buffer_;
    Room before_;
    // the run
    std::vector<uint32_t> queue_;
    std::size_t next_ = 0, total_ = 0, finished_ = 0;
    std::vector<Job> jobs_;
    std::vector<Handle> later_;                        // could not be given back yet
    int bad_run_ = 0, forgotten_ = 0;
    Room outfits_first_, outfits_last_;
    uint32_t outfits_most_ = 0;
    int64_t full_since_ = -1, silent_since_ = -1, run_ms_ = 0, last_tick_ = -1;
    std::vector<Quick> quick_;
    std::unordered_set<uint32_t> loaded_before_;
    std::size_t main_ = 0, new_ = 0, read_ = 0, stayed_ = 0;
    std::set<uint32_t> kids_seen_;
    double sum_us_ = 0, worst_us_ = 0;
    uint64_t ticks_ = 0;
};
} // namespace ace::index
