// The face test without its window: what each choice does. Script tick only, except view() and press().
#pragma once
#include "check.hpp"
#include <atomic>
#include <memory>
#include <mutex>

namespace ace::facetest {
using live::LookCopy; using swap::Job; using swap::KitList; using swap::State;

enum class Action { None, Check, Nine, Strip, Undo, Read, Stop, Yes, Close };
struct Line { std::string text; int mood = 0; }; // 0 plain, 1 good, 2 bad
struct Entry { Action action; std::string text; bool on; };
struct View { // everything the window shows
    std::string who = "-", status, progress;
    std::string banner; // big and red, stays until a save without the damage is loaded
    std::vector<Line> lines;
    std::vector<Entry> menu;
};

class Session {
public:
    Session(live::Natives& natives, live::Options options, CheckLimits check = {});
    // Never destroyed in the game: letting go of things belongs on the script tick, and at the end there is none
    void block(std::string why) { blocked_ = std::move(why); } // VANTA is there: only looking is allowed
    void tick(int64_t now_ms);
    void press(Action a) { pressed_.store(a); }
    View view() const { std::lock_guard lock(mutex_); return view_; }

    Live& game() { return live_; }
    const Job& job() const { return job_; }
    const Checker& check() const { return check_; }
    bool idle() const { return !job_.busy() && !check_.running() && !watch_.on && next_ == Action::None; }

private:
    struct Watch { std::unique_ptr<swap::Keeper> keeper; bool tried = false; Line repaired; bool on = false; int64_t start = 0, next = 0; State seen[2]; KitList body; bool first = true, before = false; int missing_until = -1; std::vector<uint32_t> missing; bool compared = false; std::vector<uint32_t> broken; bool look_is_aces = false, chosen = false; };
    enum class Look { NoCopy, Before, Ace, Other }; // which look is that, going by the two copies on disk
    struct SaveWatch { bool on = false, early = false, undo = false; State want; int saves = 0; int64_t quiet = -1; };

    void say(const std::string& s) const { if (log_) log_(s); }
    void status(std::string s, std::vector<Line> lines = {});
    void act(Action a, int64_t now);
    void put_on(const char* id, const char* name, int64_t now);
    void undo(int64_t now);
    void read();
    void after_job();
    void step_job(int64_t now);
    void step_watch(int64_t now);
    void step_repair(int64_t now);                        // puts back what the game lost while loading
    void trace(int64_t now);                              // log only: every change on the body from putting on to 20 s later
    void step_save(int64_t now);
    void show();
    void alarm(std::string text);
    void after_load(int64_t now);                         // may the "Don't save" go?
    bool stopped_in_the_middle() const;        // the journal says so
    bool half_changed(const State& s) const;
    Look which(const State& s) const;
    void log_state(const State& s);
    void log_list(const char* head, const KitList& l);
    // is every stored piece complete, as a save made now would hold it? The values go to the log when they are new, or always
    struct StoredNow { std::vector<uint32_t> broken; int pieces = 0, gaps = 0, unread = 0, unknown = 0; };
    StoredNow stored_now(const State& s, const char* when, bool always);
    static Line stored_line(swap::Who who, const StoredNow& n);
    bool aces_in(const State& s) const;                     // is a piece in it that only the look Ace left has?
    bool undoable(const State& s) const;                    // Undo would go on. Whoever says "press Undo" asks this first
    void choose_copies(swap::Who who, const State& s);      // the pair of copies on disk that is about this save, also an older one
    void eyes_not_on_screen(const State& s, const KitList& body, std::vector<Line>& lines);
    void still_drawn_broken(const State& s, const std::vector<uint32_t>& broken, std::vector<Line>& lines); // the save is fine, the picture is not
    std::vector<uint32_t> missing_of(const State& now, const State& want) const;
    std::string words(swap::Who who, const std::vector<uint32_t>& kits) const;

    std::function<void(const std::string&)> log_;
    Live live_;
    Job job_;
    Checker check_;
    std::atomic<Action> pressed_{Action::None};
    mutable std::mutex mutex_;
    View view_;
    std::string blocked_, status_ = "Load your spare save as Lucia, stand on the street, then wait half a minute.", banner_;
    std::vector<Line> lines_;
    int banner_loads_ = 0, loads_ = 0;
    std::optional<State> bad_;                  // the look that must not be saved, or be there after a load
    bool lost_rows_ = false, deciding_ = false, can_undo_ = false, no_copy_ = false, over_other_ = false;
    int64_t decide_at_ = 0;
    std::size_t logged_ = 0, logged_repair_ = 0;
    Job::Phase phase_ = Job::Phase::Idle;
    swap::Who job_who_ = swap::Who::Lucia;
    bool undoing_ = false, after_kept_ = false;
    std::optional<LookCopy> old_after_;
    std::string what_;
    int written_saves_ = 0, job_loads_ = 0;
    bool written_early_ = false;
    Watch watch_;
    std::optional<KitList> traced_;
    int64_t trace_at_ = 0, trace_end_ = 0, trace_from_ = 0;
    SaveWatch save_;
    std::string stored_logged_[2];              // the values as the log has them
    bool was_saving_ = false;
    Action next_ = Action::None; // asked for while the job only waits for a save
};

bool same_look(const State& a, const State& b);

} // namespace ace::facetest
