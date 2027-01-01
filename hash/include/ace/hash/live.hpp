// Puts custom hashes on in the running game, or takes them off again. Knows no natives: everything goes through Game.
//
//   check -> copy -> plan -> (ask) -> load -> try on -> look -> store and write everything in ONE tick -> look -> wait for the save
//
// All waiting happens before the first write. If a step fails, what was there before is put back.
// The types, the game calls and the phases are those of ace::swap, so the plugin writes them once.
#pragma once
#include "ace/hash/hash.hpp"
#include "ace/swap/live_steps.hpp"

namespace ace::items { class Index; }

namespace ace::hash {

// ---- the 23 places ----------------------------------------------------------------------------------------------------
enum class Need : std::uint8_t { No, Yes, Unknown };                // does the piece need one of the places to survive a load
// from the item list. nullptr or a piece that is not in it: Unknown, and Unknown counts as needing one
Need place_need(const items::Index* catalog, const Table& t, Who who, std::uint32_t kit) noexcept;
// "Saves", "Should save", "Saves, uses 1 of 23 places", "Untested", "Can't be saved": the item list's label. Not in the list: "Untested".
// free_places: 0 and the piece needs one -> "Can't be saved", unless it is stored already. What was seen on the other
// character only is no proof for this one: "Untested"
std::string_view save_label(const items::Index* catalog, const Table& t, Who who, std::uint32_t kit, int free_places, bool stored = false) noexcept;

// Hats and scarves 0, glasses 1, headphones 22: the place where the game itself keeps such a piece while it is worn, outside every outfit.
// -1: any other piece. By the game's own layer, as seen in 44 real saves. Masks were never there. A piece whose layer nobody knows: -1, and
// if the game writes it into such a place all the same, the job sees that and treats it so
int worn_place(const items::Index* catalog, const Table& t, std::uint32_t kit) noexcept;

struct Room {
    int needed = 0;                         // places the pieces still need
    int free = 0;                           // empty places Ace may use
    std::vector<swap::Placed> put;          // was is always 0: a place that holds something is never overwritten
    std::vector<std::uint32_t> no_room;
    bool fits() const noexcept { return no_room.empty(); }
};
// kits: the ones that need a place, the most important first. Those already stored are left where they are.
bool find_room(std::span<const std::uint32_t, swap::kPlaces> places, std::span<const std::uint32_t> kits, Room& out) noexcept;

// ---- the plan ---------------------------------------------------------------------------------------------------------
struct Order {
    enum class Kind : std::uint8_t { PutOn, TakeOff } kind = Kind::PutOn;
    std::vector<Entry> custom;              // PutOn: from entries() or entry_from()
    bool bare = false;                      // PutOn: the character's own clothes come off where a piece covers the same
    std::vector<std::uint32_t> off;         // TakeOff: which ones; empty = all remembered
    std::vector<Remembered> earlier;        // the kept list of this save and character
    std::vector<std::uint32_t> give_back;   // PutOn: these leave their storage place when nothing uses them any more
    std::vector<std::uint32_t> game_keeps;  // more pieces for Plan::lists.carry: the running game has written them into place 0, 1 or 22
    const swap::State* original = nullptr;  // the kept copy from before Ace's first change. TakeOff uses it to put back what
                                            // was replaced; without it the character's own look is used
};
struct Plan {
    Error error = Error::None;              // why a hash is refused; lists.problem has the sentence
    std::uint32_t error_hash = 0;
    swap::Plan lists;                       // status, records, places, store, free, warnings, problem. carry: hats and the like, only on the person
    std::vector<Entry> custom;
    std::vector<Remembered> after;          // keep this list when the job is done
    std::vector<std::uint32_t> unsure;      // stored pieces the item list is not sure about: the game may skip storing them
    bool ready() const noexcept { return lists.status == swap::Status::Ready; }
};
Plan make_plan(const Table& t, const items::Index* catalog, const swap::State& now, const Order& order) noexcept;

// ---- in the game ------------------------------------------------------------------------------------------------------
struct Game : swap::Game {
    // Load a person who wears this piece (the item list's carriers, never a child model). attempt 0, 1, 2...: the next
    // person or outfit. 0 = nobody else is known. poll() and release() take the number as for swap::Game::request.
    virtual int request_wearer(Who who, Kit piece, int attempt) = 0;
};

class Job {
public:
    using Phase = swap::Job::Phase;         // Hair is never used: a custom hash leaves the barber's row alone
    // t and catalog (may be nullptr) have to live as long as the job
    Job(Game& game, const Table& t, const items::Index* catalog, swap::Limits limits = {}) noexcept : game_(game), table_(t), catalog_(catalog), limits_(limits) {}
    ~Job();
    Job(const Job&) = delete;
    Job& operator=(const Job&) = delete;

    void start(Who who, const Order& order, std::int64_t now_ms) noexcept;  // order.original has to live during this call only
    void answer(bool go_on) noexcept;       // after Phase::Ask
    void cancel() noexcept;                 // takes effect until the write
    void tick(std::int64_t now_ms) noexcept;

    Phase phase() const noexcept { return phase_; }
    bool busy() const noexcept { return phase_ != Phase::Idle && phase_ < Phase::Done; }
    // the change is on the character and in the outfit lists, saved by the game or not yet
    bool changed() const noexcept { return written_; }
    const std::string& message() const noexcept { return message_; }        // for the player
    const std::vector<std::string>& warnings() const noexcept { return warnings_; }
    const std::vector<std::string>& log() const noexcept { return log_; }
    const Plan& plan() const noexcept { return plan_; }
    const swap::State& before() const noexcept { return was_; }             // of the first change: keep it for Undo
    const KitList& body_before() const noexcept { return body_; }
    const swap::State& after() const noexcept { return want_; }             // for swap's Undo and swap::Keeper
    // The pieces stay loaded as long as the job holds them. Use the same Job for the next hash: it lets go of older pieces
    // only when the new look is on and does not need them. Nothing happens while the job is busy.
    void release_all() noexcept;

private:
    struct Held { int request; Who who; std::vector<std::uint32_t> pieces; }; // pieces: what is loaded because of it
    void release(int request) noexcept;
    void let_go(std::vector<Held>& held) noexcept;
    void let_go_of_older();
    void drop_body() noexcept;
    std::vector<Kit> unloaded_now();        // pieces of the lists to write, or to put back, the game would drop
    void step(std::int64_t now);
    void say(std::string message);
    void stop(Phase phase, std::string message);
    void fail(std::string message);
    KitList tried() const;                  // on the person only because of this job
    KitList target() const;                 // the person as the plan wants him
    enum class Seen : std::uint8_t { Same, Wait, Again, Other }; // as in swap::Job
    Seen look_again(std::int64_t now);
    std::string ending(std::string why);    // nobody says "nothing was changed" while the game has another hat than before
    void check(std::int64_t now);
    Kit planned(std::uint32_t id) const;    // with the version the lists have it in
    std::vector<Kit> missing();
    std::vector<Kit> not_held() const;      // new pieces no request of ours holds, loaded or not
    void load(std::int64_t now);
    void dress(std::int64_t now);
    bool body_right(const KitList& found);
    void write(std::int64_t now);
    bool write_all();
    bool stored_well(int place, std::uint32_t kit); // false: it would be gone after a restart, store_problem_ says so
    void free_places() noexcept;
    bool restore_all();
    void wait_save(std::int64_t now);
    void put_back(std::int64_t now);

    Game& game_;
    const Table& table_;
    const items::Index* catalog_;
    swap::Limits limits_;
    Phase phase_ = Phase::Idle;
    Who who_ = Who::Lucia;
    Order order_;
    swap::State original_, was_, now_, want_; // was_: before the person was dressed. now_: with what the game did since
    KitList body_, target_, seen_on_;       // seen_on_: the person, as Ace saw the new look
    Plan plan_;
    std::string message_, store_problem_;
    std::vector<std::string> warnings_, log_;
    std::int64_t started_ = 0, since_ = 0;
    struct Source { Kit piece; int attempt; };
    struct Loading { int request; std::int64_t since; Source source; std::vector<std::uint32_t> lacked; }; // lacked: missing when it began
    std::deque<Source> sources_;
    std::vector<Loading> loading_;
    std::vector<Held> held_, older_;        // older_: what an earlier hash of this job may still need
    std::vector<std::uint32_t> agreed_;     // pieces the player agreed to lose
    int dressing_ = 0, saves_ = 0, tries_ = 0, follows_ = 0, hat_tries_ = 0;
    std::int64_t steady_ = 0;               // from then on it counts that nothing changes any more
    bool uneven_ = false;                   // stopped, and the game keeps another hat than before
    std::int64_t worn_at_ = -1, tried_at_ = 0; // worn_at_: when the person was dressed, as long as the collection is held
    bool body_changed_ = false, cancel_ = false, writing_ = false, written_ = false, slow_ = false;
    bool not_stored_ = false;               // the game said yes to storing a piece and did not
    bool early_save_ = false;               // a save that began before everything was written is running
};

} // namespace ace::hash
