// Carries a plan out in the running game, step by step. It knows no
// natives: everything goes through Game, so it can be tested with a fake one. Call tick() once per script tick.
//
//   check -> copy -> plan -> (ask) -> load -> try on -> look -> write everything in ONE tick -> haircut -> wait for the save
//
// All waiting happens before the first write. If a step fails, what was there before is put back.
#pragma once
#include "ace/swap/swap.hpp"
#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <set>

namespace ace::swap {

enum class Poll { Waiting, Ready, Failed };

// The game saves a stored piece without what it takes from its template. Such a piece
// can go into a list after a restart, but nobody sees it. So: how much of a stored piece would be in a save?
enum class Stored {
    Unknown,    // nobody can say here: a game that does not look at this
    Whole,
    Gaps,       // something small is missing. Such pieces were seen to show. Only for the log
    WontShow,   // it would be in the save, but not on the character after a restart
    Unreadable  // Ace should be able to say, and can't: another game build, or something odd in the game's memory
};

// What the job needs from the game. No call may wait. Every "bool" is only a hint: the job reads back what it wrote.
// Call the job (its destructor too: it lets go of what it holds) only from the script tick.
struct Game {
    virtual ~Game() = default;
    // may the character be changed now? The right one is played, no loading (and for 1 s after), cutscene, mission, shop
    // or vehicle, and no VISE native has switched itself off after a fault
    virtual bool ready(Who who) = 0;
    virtual bool saving() = 0;                       // a save is running or queued
    virtual int save_count() = 0;                    // goes up with every save the game STARTS (_STORY_SAVE_WRITE_COUNT)
    // false when anything could not be read: a list that failed must never look like an empty one. Both characters'
    // records are needed (State::other_uses). Handles that come from a record belong to the game: never release them
    virtual bool read_state(Who who, State& out) = 0;
    // The same for the Keeper, long after a load: an outfit or a whole look without a piece is an answer here. When every piece of it was a
    // stored one, the first load after a start leaves nothing
    virtual bool read_lists(Who who, State& out) { return read_state(who, out); }
    virtual bool read_body(KitList& out) = 0;        // what the person on screen wears, head included
    // put the first copy on disk (true also when one is there already), and lines in the journal:
    // "started", then "written", then "done: ..." or "broken". A journal that ends with "started" means: compare, offer Undo
    virtual bool keep_copy(const State& state, const KitList& body) = 0;
    virtual void journal(const char* line) = 0;
    // load a person's pieces. attempt 0, 1, 2...: the person's own outfits, then other ways. 0 = no more ways (an outfit
    // the game refuses, 16 zero bytes, is not the end: skip it and ask for the next)
    virtual int request(const Person& from, int attempt) = 0;
    virtual Poll poll(int request) = 0;
    virtual void release(int request) = 0;
    // The outfits that brought exactly this piece before, 0, 1... : loaded() can't tell that for a piece that is only still there. 0 = none is known
    virtual int request_bringer(uint32_t /*kit*/, int /*n*/) { return 0; }
    virtual void came_with(int /*request*/, const std::vector<uint32_t>& /*kits*/) {} // they were not loaded before it, and are now: for request_bringer
    virtual bool loaded(Kit kit) = 0;                // tested by really inserting the piece into an empty list
    // dress the person on screen; 0 = a piece was refused
    virtual int prepare_body(const KitList& kits) = 0;
    virtual Poll poll_body(int body) = 0;
    // The look is tried on and nothing is written yet. Is every part of the body that its clothes should cover really covered on screen? A piece
    // can be in a list and not on the person (seen in the game). exact: what an Undo puts on; else what counts are the outfits in `want`
    virtual bool covered(const State& /*want*/, const KitList* /*exact*/, const KitList& /*shown*/) { return true; }
    virtual bool put_on(int body) = 0;               // on whoever is played NOW: read the ped here, never keep it
    virtual void drop_body(int body) = 0;            // lets go of its collection: some time after dressing, or to give up
    // write
    virtual bool store(Who who, int place, uint32_t kit) = 0; // and fills in what the piece takes from its template, before it returns
    virtual void clear(Who who, int place) = 0;
    // the piece in this place, in the version the lists use. Unknown too when something else is in the place
    virtual Stored stored_piece(Who /*who*/, int /*place*/, Kit /*piece*/) { return Stored::Unknown; }
    // The copy the game draws from right now, which is not the one in the place. WontShow: it came out of a save without its
    // textures. The game keeps that copy until it is started again, whatever is loaded or stored since
    virtual Stored drawn_piece(Kit /*piece*/) { return Stored::Unknown; }
    // fill a new collection, copy it to the record, release it, but NOT when the record's handle is now the same one: then
    // the game has taken it over. The copy native does nothing with an empty list: for that, take the pieces out one by one
    virtual bool write_record(Who who, uint32_t slot, const KitList& kits) = 0;
    virtual void set_active(Who who, uint32_t active, uint32_t last) = 0;
    // a hat 0, glasses 1, headphones 22: the place the game itself keeps such a piece in while it is worn. -1: any other piece
    virtual int worn_place(uint32_t /*kit*/) { return -1; }
    virtual bool remove_hair_row(Who who, uint32_t item) = 0;
    virtual bool add_hair_row(Who who, uint32_t item) = 0; // may take a few ticks
};

struct Limits { // milliseconds
    int64_t request = 10'000, all_requests = 60'000, body = 15'000, settle = 1'000, wait_for_save = 10'000, hair = 5'000, put_back = 60'000, saved = 60'000;
    int at_once = 2, attempts = 200; // the two dancers have 101 and 127 outfits
    int64_t look = 2'000; // from putting it on until Ace looks: the game needs about a second to take off what nobody holds
    int follow = 3; // so often the game may change something as its answer to a new look, and Ace plans again
};

class Job {
public:
    enum class Phase {
        Idle, Check, Ask, Load, Dress, Settle, Write, Hair, WaitSave, PutBack, // busy
        Done,       // changed and saved by the game
        NotSaved,   // changed, but the player has not saved yet
        Stopped,    // nothing was changed, or everything is back as it was
        Broken      // could not be put back: do not save, load the last save
    };
    explicit Job(Game& game, Limits limits = {}) : game_(game), limits_(limits) {}
    ~Job();
    Job(const Job&) = delete;
    Job& operator=(const Job&) = delete;

    // before / after in the request may point to anything that lives during this call; old_body: the list kept with the
    // copy, for an exact Undo of what is on screen
    void start(Who who, const Request& request, int64_t now_ms, const KitList* old_body = nullptr);
    void answer(bool go_on);   // after Ask: some pieces will not stay
    void cancel();             // takes effect until the write
    void tick(int64_t now_ms);

    Phase phase() const { return phase_; }
    bool busy() const { return phase_ != Phase::Idle && phase_ < Phase::Done; }
    const std::string& message() const { return message_; } // for the player
    const std::vector<std::string>& warnings() const { return warnings_; }
    const std::vector<std::string>& log() const { return log_; }
    const Plan& plan() const { return plan_; }
    const State& before() const { return was_; }            // keep it for Undo if it was the first swap
    const KitList& body_before() const { return body_; }
    const State& after() const { return want_; }            // what was left behind: Request::after of a later Undo, and Keeper
    // The person's pieces stay loaded as long as the job holds them. Use the same Job for the next look: it lets go of the
    // old one's pieces only when the new look is on. Nothing happens while the job is busy.
    void release_all();

private:
    struct Held { int request; const Person* from; uint32_t sure = 0; Who who = Who::Lucia; }; // sure: asked for as an outfit that brings this piece. Then there is no person
    void let_go(std::vector<Held>& held);
    void let_go_of_older();                                 // the new look is on: what only the one before needed
    void drop_body();
    void stop(Phase phase, std::string message);
    void fail(std::string message);                         // puts the body back if it was changed, then stops
    enum class Seen { Same, Wait, Again, Other };           // Wait: planned again on what the game has changed. Again: from the start
    Seen look_again(int64_t now);
    std::string wrong_on(const KitList& found);             // what is not on the person as asked for, as a message. Empty: all right
    KitList with_carry(KitList body) const;
    KitList tried() const;                                  // on the person only because of this job
    void carried_words();                                   // what the player has to know about hats, glasses and headphones
    std::string ending(std::string why);                    // nobody says "nothing was changed" while the game has another hat than before
    void check(int64_t now);
    void begin_load(int64_t now);
    void load(int64_t now);
    bool leave_out(const std::vector<uint32_t>& kits);
    void dress(int64_t now);
    void write(int64_t now);
    bool write_all();
    bool stored_well(int place, uint32_t kit);              // false: it would be gone after a restart, store_problem_ says so
    bool restore_all();
    bool needs_none(uint32_t kit) const;
    void hair(int64_t now);
    void put_back(int64_t now);
    std::vector<uint32_t> missing(bool must) const;
    std::vector<uint32_t> not_held(const std::vector<uint32_t>& of) const; // loaded, but not because of a request of ours
    std::vector<uint32_t> unloaded_now() const;             // pieces of the lists to write, or to put back, the game would drop
    KitList body_for_plan() const;
    bool undoing() const { return request_.kind == Request::Kind::Undo || request_.kind == Request::Kind::UndoAnyway; }
    std::string not_loaded() const;

    Game& game_;
    Limits limits_;
    Phase phase_ = Phase::Idle;
    Who who_ = Who::Lucia;
    Request request_;
    State before_, last_;                                   // copies of what the request pointed to
    bool has_before_ = false, has_last_ = false, has_old_body_ = false;
    State was_, now_, want_;                                // was_: before the person was dressed. now_: with what the game did since
    KitList body_, old_body_, target_;
    KitList seen_on_;                                       // the person, as Ace saw the new look
    bool for_a_moment_ = false;                             // Undo: a hat the person did not wear is on, until the game has it in its place
    std::vector<uint32_t> left_out_;                        // did not load
    Plan plan_;
    std::string message_, store_problem_;
    std::vector<std::string> warnings_, log_;
    int64_t started_ = 0, since_ = 0;
    struct Source { const Person* from; int attempt; uint32_t kit = 0; }; // kit: an outfit that brought this piece before
    struct Loading { int request; int64_t since; Source source; std::vector<uint32_t> lacked; }; // lacked: missing when it began
    std::deque<Source> sources_;
    std::vector<Loading> loading_;
    std::set<uint32_t> known_from_;                         // pieces with a known outfit: only that one counts as holding them
    std::vector<Held> held_, older_;                        // older_: what an earlier look of this job still needs
    std::vector<uint32_t> agreed_;                          // pieces the player agreed to lose
    int dressing_ = 0, tries_ = 0;
    int64_t worn_at_ = -1, tried_at_ = 0, steady_ = 0;      // steady_: from then on it counts that nothing changes any more
    int saves_ = 0, follows_ = 0, hat_tries_ = 0;
    bool uneven_ = false;                                   // stopped, and the game keeps another hat than before
    bool body_changed_ = false, cancel_ = false, rows_sent_ = false;
    bool early_save_ = false;                               // a save that began before everything was written is running
};

// "the eyes", "the head", "the hair", or the word for something smaller. core: without it the person is not that person
std::string stored_word(Who who, uint32_t kit);
// no outfit of either character has it, and it is not carried
bool nothing_needs(const State& s, uint32_t kit);
// The look is `was`. Only a stored piece is gone that nothing needs, or the second copy of one: a native may refuse to bring that back
bool only_a_twin_gone(const State& now, const State& was);
std::string spare_gone(const State& now, const State& was); // the sentences for the player, or nothing
bool is_core(Who who, uint32_t kit);
// the core pieces of a look that this save holds in a way that nobody can see after a restart
std::vector<uint32_t> broken_core(Game& game, const State& now);
// "Ace could not store the eyes completely. They would be gone after a restart. Nothing was changed."
std::string store_sentence(Stored is, const std::string& what);

// ---- what the game itself changes as its answer to a new look, for both jobs --------------------------------------------
bool states_match(const State& a, const State& b);             // outfits, places and the outfit that is on. Not the hair rows
State but_carried(State s, const State& from);              // s with the hat, glasses and headphones of the other
// Short, for the log: "place 0: 6413ce09 -> 03ae045e; outfit 2750d0b2: -07f3877b/44e21c90 +07f3877b/5981c47e"
std::string what_differs(const State& was, const State& is);
// The same look and the same outfit are on, and nothing is lost: only the game's own copies, versions, lists and places are
// different. False: something else has happened, like other clothes or another save. tried: on the person only because of the job
bool only_the_game(const State& was, const State& is, const KitList& tried);
bool shows_the_same(const State& was, const State& is);     // the same pieces in the base look and in the outfit that is on
KitList with_carry(KitList body, const Plan& plan, const std::function<int(uint32_t)>& worn_place); // the new hat takes the place of the one that is worn
std::vector<std::string> carry_words(const Plan& plan, const State& is, const std::function<bool(uint32_t)>& fresh); // fresh: put on now, not back from before
KitList not_back(const State& was, const State& is);        // the hat, glasses and headphones that have to be worn once, so that the game has them in their places again
std::string not_back_words(const State& was, const State& is); // the same as sentences. Empty: all as before

// what the body has to wear for a plan: the pieces on screen, with the planned change
KitList planned_body(const State& now, const Plan& plan, const KitList& body);

// After a load the game reads the outfits before it stores the 23 definitions, so stored pieces can be missing at first.
// Give it the state a finished job left behind and call tick() until it is not busy any more.
// It writes the lists again, dresses the person on screen and then makes sure for five seconds that everything stays.
// A head, eyes or hair that is stored without its textures (saved before Ace filled them in, or by another tool) is taken
// out, loaded from somebody who wears it, and stored again in full. That
// needs the game to forget the broken copy first. After a start it probably can't: it loads the save twice and counts the
// copy twice (section 11). Then the piece goes back into its place in the same tick, and the player has to start again.
// A place that has lost its piece, while others of this look are still stored, gets it back in the same way.
// "Repaired" is only said when the person on screen has it all.
class Keeper {
public:
    enum class Result { Busy, Right, Repaired, PlayerChangedIt, StillMissing };
    enum class Why { None, Missing, NotComplete, NotShown }; // of StillMissing: not in the lists; stored without textures; in the lists but not on the person
    // on_first: these go on the person before they go into the lists, as when the player puts them on. In the real game a list did not
    // keep a tattoo that nobody wore. Everything else does the same when two writings did not hold
    // before: what an earlier Keeper for this look has found missing, or the player wants to see again. The person is looked at for
    // these also when the lists are right from the start
    Keeper(Game& game, State expected, int64_t now_ms, int64_t limit_ms = 30'000, std::vector<uint32_t> on_first = {}, std::vector<uint32_t> before = {})
        : game_(game), expected_(std::move(expected)), on_first_(std::move(on_first)), start_(now_ms), next_(now_ms), limit_(limit_ms), lost_(std::move(before)), look_too_(!lost_.empty()) {}
    ~Keeper();                                              // like everything here: only on the script tick
    void goes_out(std::vector<uint32_t> kits) { out_ = std::move(kits); } // the load itself has put these into the look. They are no change of the player's, and go out when the outfit is written
    Keeper(const Keeper&) = delete;
    Keeper& operator=(const Keeper&) = delete;
    Result tick(int64_t now_ms);
    const std::vector<uint32_t>& missing() const { return missing_; }
    const std::vector<uint32_t>& unseen() const { return unseen_; } // of put_back(): in the lists, and not on the person when that was looked at last
    const std::vector<uint32_t>& put_back() const { return lost_; } // everything that was missing at some moment
    bool dressed_again_needed() const { return wrote_; }    // the lists were repaired
    const std::vector<uint32_t>& left_out() const { return left_out_; } // a saved outfit that is not on still lacks these. No damage, but a save now would keep it like that
    bool shows() const { return shows_; }                   // the person on screen wears it all. Always true with Repaired
    Why why() const { return why_; }
    // Pieces are out of their places right now. A save made now would lose them, so go on calling tick() until this is over,
    // also when nothing new should be started
    bool out() const { return std::any_of(broken_.begin(), broken_.end(), [](const Broken& b) { return !b.was_empty; }); }
    bool lost_place() const { return unsaved_; }            // of StillMissing: a piece is out of its storage place and could not go back. A save would lose it
    bool cut_short() const { return cut_short_; }           // of StillMissing: the character could not be changed for too long. A new Keeper can still do it
    const std::vector<uint32_t>& replaced() const { return replaced_; } // stored again in full
    const std::vector<std::string>& log() const { return log_; }
    // The look as it can still be. A piece that is only listed, never had a place and is not loaded can't be written, and the game refuses the
    // whole outfit because of it: that one is left out where something else had to go back in
    const State& expected() const { return expected_; }
    const std::vector<uint32_t>& gone() const { return gone_; } // those pieces
    std::string message() const { return message(why_, missing_); } // the end in plain words for the player. Empty: nothing to say
    std::string message(Why why, const std::vector<uint32_t>& kits) const; // the same, as if it had ended for this reason with these
private:
    enum class Step { Look, Load, Lists };
    void drop();
    bool dress(const State& now, int64_t at);               // true: nothing (more) to do on screen
    bool others(const State& now, const std::vector<uint32_t>& done, int64_t at); // the outfits that are not on. true: something may still go back into them
    enum class Listed { Goes, Wait, Out };
    Listed listed(Kit k, const State& now, int64_t at);     // a piece the outfit still has: can it be written? Out: not loaded for a while, and no place keeps it
    bool leave_out(Record& fits, const std::set<uint32_t>& have, const State& now, int64_t at); // false: not to be written (yet)
    bool wear(const State& now, int64_t at);                // what was lost on the person, before the lists. true: it shows, or it was tried often enough
    void paused(int64_t ms);                                // nothing could be done for so long: that time does not count
    bool trying_on(int64_t at, int64_t rest);               // a collection is being loaded or put on
    KitList not_on(uint32_t active, const State& lists, const KitList& body, const std::vector<uint32_t>& of) const; // of these, what the lists put on the person and the body lacks
    void start_dressing(KitList body, const KitList& more, int64_t at);
    Result end(Result r, Why why = Why::None);
    Result give_up(const std::vector<uint32_t>& kits, Why why);
    void replace(const State& now, int64_t at);
    bool store_again(int64_t at);
    void put_broken_back();
    void take_out(int64_t at);                              // then Step::Load, or done, or back in the place and once more
    Game& game_;
    State expected_;
    std::vector<uint32_t> on_first_, out_;
    int64_t start_, next_, limit_;
    std::vector<uint32_t> lost_;
    bool look_too_;
    std::vector<uint32_t> missing_, unseen_, replaced_, left_out_, gone_;
    std::map<uint32_t, int64_t> unloaded_;                  // listed and not loaded, since when
    std::vector<std::string> log_;
    Result result_ = Result::Busy;
    Why why_ = Why::None;
    bool wrote_ = false, shows_ = true, on_ = false, looked_ = false, unsaved_ = false;
    int writes_ = 0, other_writes_ = 0, dressing_ = 0, dressed_ = 0, worn_ = 0;
    int64_t dress_at_ = 0, whole_since_ = -1, ticked_at_ = -1, stuck_since_ = -1; // stuck_since_: since when the character can't be changed
    bool cut_short_ = false, told_why_ = false, wearing_ = false; // wearing_: the collection is wear()'s
    // taking a broken piece out and storing it again
    struct Broken { uint32_t kit; int place; bool was_empty = false; };
    std::vector<Broken> broken_;                            // out of their places right now
    std::vector<uint32_t> stuck_;                           // the game keeps the broken copy: only a new start helps
    static constexpr int kFails = 5;                        // so often it may still let go of it
    struct Source { const Person* from; int attempt; };
    std::deque<Source> sources_;
    int request_ = 0, fails_ = 0, restarts_ = 0;
    std::vector<int> held_;                                 // they brought something: held until the end
    int64_t request_at_ = 0, load_since_ = 0;
    Step step_ = Step::Look;
};

} // namespace ace::swap
