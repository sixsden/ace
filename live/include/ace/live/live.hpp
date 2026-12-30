// The real game behind ace::swap::Game. Everything here belongs on the script tick: call tick() first, then the job.
// Rules it keeps: a handle that comes from a record belongs to the game and is never let go
// of; every list and request of Ace's own is let go of once; a read that fails is a failed read, never an empty list.
#pragma once
#include "ace/live/copies.hpp"
#include "ace/live/natives.hpp"
#include "ace/live/stored.hpp"
#include "ace/live/whole.hpp"
#include <functional>
#include <map>
#include <memory>
#include <set>

namespace ace::live {

using swap::Kit; using swap::KitList; using swap::Person; using swap::State; using swap::Who;

constexpr uint32_t hash_of(Who w) { return w == Who::Lucia ? 0xD058819Fu : 0x072B3FF4u; }
std::span<const uint32_t> record_slots(); // the 31 outfit records every character has

struct Options {
    std::filesystem::path folder;    // the files go here
    std::string files = "ace";       // how their names begin
    std::string build = "unknown";   // the game build: outfits that brought a piece are remembered per build
    // Last way to load a face no outfit brings: a person of that model, 10 m under the ground for a few seconds, one at
    // a time. The game picks the face, so it can take many tries. Ask the player first
    bool hidden_people = false;
    int hidden_tries = 40;
    std::function<void(const std::string&)> log;
};

class Live final : public swap::Game {
public:
    Live(Natives& natives, Options options);
    ~Live() override = default;      // lets go of nothing: at the end there is no script tick any more
    void tick(int64_t now_ms);

    std::optional<Who> played() const { return played_; }
    bool loading() const { return black_; }      // loading screen, or the screen is black
    int loads() const { return loads_; }         // how often the game has come up: 1 = the first save
    bool calm() const { return played_ && !black_ && (black_at_ < 0 || now_ - black_at_ >= 1'000); } // loaded, for a second
    bool usable() const { return why_[0].empty() || why_[1].empty(); }
    const std::string& why_not(Who who) const { return why_[static_cast<int>(who)]; } // empty = ready. For the player
    const std::string& alarm() const { return alarm_; } // not empty = something else in the wardrobe is gone: don't save
    const std::string& trouble() const { return trouble_; } // why the last read failed. For the log

    // swap::Game
    bool ready(Who who) override { return why_not(who).empty(); }
    bool saving() override;
    int save_count() override;
    bool read_state(Who who, State& out) override;
    bool read_body(KitList& out) override;
    bool keep_copy(const State& state, const KitList& body) override;
    void journal(const char* line) override;
    int request(const Person& from, int attempt) override;
    swap::Poll poll(int request) override;
    void release(int request) override;
    bool loaded(Kit kit) override;
    int prepare_body(const KitList& kits) override;
    swap::Poll poll_body(int body) override;
    bool put_on(int body) override;
    void drop_body(int body) override;
    // Stores the piece and fills in what it takes from its template, both before the call returns: no save can come between.
    // False too when the filling in went wrong: then the place is empty again. When nothing could be checked the piece stays
    // as the game stored it, and stored_piece() says Unreadable
    bool store(Who who, int place, uint32_t kit) override;
    void clear(Who who, int place) override;
    // store() asks this one first. nullptr: as before. It has to live as long as this object
    void store_whole_with(WholeStore* w) { whole_ = w; pieces_.judge_lists_exactly(w != nullptr); }
    swap::Stored stored_piece(Who who, int place, Kit piece) override; // the log says why, once per answer
    swap::Stored drawn_piece(Kit piece) override { return pieces_.drawn(piece); }
    bool write_record(Who who, uint32_t slot, const KitList& kits) override;
    void set_active(Who who, uint32_t active, uint32_t last) override;
    bool remove_hair_row(Who who, uint32_t item) override; // refuses a row that has rows of its own under it
    bool add_hair_row(Who who, uint32_t item) override;

    // Lists, places and active outfit of one character, also half loaded ones: for watching a load. False = no answer
    bool look_at(Who who, State& out);

    std::string stored_fields(Who who, int place) { return pieces_.fields(hash_of(who), place); } // for the log. Empty: nothing there, or not readable

    // one way to load a person, for whoever wants to choose it (request() goes through ways() in order)
    struct Way { uint32_t outfit = 0; bool hidden = false; bool operator==(const Way&) const = default; };
    std::vector<Way> ways(const Person& p);
    int listed(const Person& p);                 // how many outfits the game lists for the model, -1 = can't be read
    int ask(const Person& p, Way way);           // 0 = refused
    std::vector<uint32_t> brought(int request) const; // face and hair pieces that were not loaded before and came with it
    KitList seen(int request) const;             // what the hidden person wore
    void came_with(int request, const std::vector<uint32_t>& kits) override;
    int ask_bringer(uint32_t kit, int n);        // the n-th outfit that brought this piece since Ace started, the last one first. 0: refused, or no more
    void remember(const Person& p, Way way);     // it brought the head: try it first the next time
    void hidden_only(const Person* p) { hidden_only_ = p; } // request() makes hidden people of nobody else; nullptr = of anybody
    bool somebody_hidden() const { return person_ != nullptr; }
    bool hidden_allowed() const { return options_.hidden_people && !hidden_off_; }
    bool busy_below() const { return person_ != nullptr || !later_lists_.empty() || !later_requests_.empty() || !unsure_.empty(); } // still has something to remove
    int left_behind() const { return left_; }    // hidden people that may still be there

    // files. The copy from before the first change, and what Ace left behind (for Undo after a restart)
    std::optional<LookCopy> before(Who who) const { return load_look(file(who, "before")); }
    std::optional<LookCopy> after(Who who) const { return load_look(file(who, "after")); }
    bool has_before(Who who) const;
    bool save_after(Who who, const LookCopy& look) { return save_look(file(who, "after"), look); }
    void drop_after(Who who);
    bool put_away(Who who);                      // the copies are done with: renamed, never deleted
    bool keep_pair(Who who);                     // another person goes on over the one that is on: a save with that one may exist
    // The pairs that were put away, the newest first, by name. An older save can still hold the look they are about
    std::vector<std::string> old_copies(Who who) const;
    std::optional<LookCopy> old_before(Who who, const std::string& name) const { return load_look(file(who, "before-old-" + name)); }
    std::optional<LookCopy> old_after(Who who, const std::string& name) const { return load_look(file(who, "after-old-" + name)); }
    bool bring_back(Who who, const std::string& name); // that pair is the current one again, and the current one is put away
    std::string last_journal_line() const;

private:
    struct Row { uint64_t guid[2]{}; uint32_t item = 0, slot = 0, kids = 0; };
    struct Wardrobe { int32_t inventory = -1; Row self; std::vector<Row> rows; int loads = 0; int64_t at = 0; };
    struct Removal { Who who; Row target; std::vector<Row> others; int64_t since; };
    struct Flag { bool value = false; int64_t at = -1; };
    struct Body { int32_t list; Handle request; };
    struct Shared { Handle handle; int users; };
    enum class Below { Queued, Waiting, Ready, Failed };
    struct Request { const Person* person; Way way; Handle handle; std::vector<uint32_t> lacked, brought; int64_t since; bool told = false;
                     Below below = Below::Queued; int32_t list = -1; KitList seen; };
    struct Hidden { enum Step { Spawn, Asked, Look, Hold, Remove, Gone } step = Spawn; int request = 0; const Person* person = nullptr; uint32_t spawn = 0; Handle ped;
                    int32_t thread = 0; int64_t since = 0, first = 0; std::vector<uint32_t> lacked; KitList seen; int64_t seen_at = 0; int32_t list = -1; bool good = false, hid = false, slow = false; int tries = 0, failed = 0, loads = 0; int64_t tried_at = 0; };
    struct Unsure { Who who; uint32_t slot; int32_t list; }; // nobody knows yet whether the game took this list over

    void say(const std::string& s) const { if (options_.log) options_.log(s); }
    bool fail(std::string why) { trouble_ = std::move(why); return false; }
    std::filesystem::path file(Who who, const std::string& what) const;
    std::string new_name(Who who) const;
    std::filesystem::path file(const std::string& what) const;
    bool flag(Flag& f, uint64_t hash, const char* name);
    void look_around();

    // lists
    static bool valid(int32_t c) { return (static_cast<uint32_t>(c) & 0xFFFFu) != 0xFFFFu; }
    int32_t new_list();
    void drop_list(int32_t& c);
    void drop_request(Handle h);
    bool insert(int32_t c, Kit k) { return n_.ask<bool>(n::kInsert, c, uint64_t{k.state} << 32 | k.id).value_or(false); }
    std::optional<KitList> list(int32_t c);
    bool fill(int32_t c, const KitList& kits);   // all of them, or false
    std::optional<KitList> worn_by(Handle ped);
    std::optional<int32_t> record(Who who, uint32_t slot) { return n_.ask<int32_t>(n::kRecordHandle, hash_of(who), slot); }
    std::vector<uint32_t> unloaded(const Person& p);
    void note_brought(Request& r, const char* how);
    void came(const Request& r, const std::vector<uint32_t>& kits);

    // wardrobe.cpp
    std::optional<Row> row_at(int32_t inventory, const uint64_t (&guid)[2]);
    std::optional<Row> child_of(int32_t inventory, const Row& parent, uint32_t i);
    std::optional<Wardrobe> walk(Who who);
    std::optional<std::vector<uint32_t>> hair_rows(Who who);
    void check_removal(Who who, const Wardrobe& now);

    // hidden.cpp
    void step_hidden();
    void remove_hidden(bool good);
    void hidden_gone();
    bool in_its_thread();

    // known outfits
    void read_known();
    void write_known() const;

    Natives& n_;
    StoredPieces pieces_{n_};
    WholeStore* whole_ = nullptr;
    std::map<std::pair<Who, int>, std::string> told_;        // what the log knows about each place
    void keep_complete();                                    // once a second, until a load: what was filled in is still there
    std::map<std::pair<Who, int>, uint32_t> kept_;           // place -> piece whose template was filled in
    std::map<std::pair<Who, int>, std::string> kept_trouble_; // said once
    int64_t keep_at_ = 0;
    std::set<std::pair<Who, int>> odd_;                      // stored, but not what it should be: nothing was filled in
    Options options_;
    int64_t now_ = 0, black_at_ = -1;
    std::optional<Who> played_;
    Handle ped_;
    std::string why_[2]{"Load a save first.", "Load a save first."};
    std::string alarm_, trouble_;
    Flag screen_, out_, fading_, cutscene_, switching_, mission_, vehicle_, dead_;
    bool black_ = false, saw_screen_ = true;
    int loads_ = 0, count_ = 0, adds_ = 0;
    int next_ = 1;
    std::map<int, Request> requests_;
    std::map<std::pair<uint64_t, uint32_t>, Shared> shared_; // one request per outfit, however many people need it
    std::map<const Person*, std::pair<std::vector<Way>, std::size_t>> cursor_;
    std::map<int, Body> bodies_;
    std::vector<int32_t> later_lists_;                       // letting go did not answer: again next tick
    std::vector<Handle> later_requests_;
    std::vector<Unsure> unsure_;
    std::unique_ptr<Hidden> person_;
    bool hidden_off_ = false;
    int unsure_people_ = 0;                       // removed by a call that does not say whether it worked
    const Person* hidden_only_ = nullptr;
    int left_ = 0;
    std::map<std::string, std::vector<Way>> known_;
    std::map<uint32_t, std::vector<std::pair<const Person*, Way>>> bringers_; // of a piece: who brought it while it was not loaded
    Wardrobe wardrobe_[2];
    std::optional<Removal> removal_;
};

} // namespace ace::live
