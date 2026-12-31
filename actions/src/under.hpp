// Between the two jobs and the game: people who bring a piece, the loading of pieces, and the last guards.
#pragma once
#include "ace/actions/session.hpp"
#include <algorithm>
#include <set>

namespace ace::actions {

constexpr const char* kUnderLater = "Underwear goes on too: something has to be on when the rest is gone after the next load.";
constexpr bool worn_place(int place) { return place == 0 || place == 1 || place == 22; } // hat, glasses, headphones being worn

struct Session::Under final : hash::Game {
    Under(live::Live& l, const hash::Table& t, const items::Index* i, std::function<void(const std::string&)> log) : live(l), table(t), index(i), say(std::move(log)), pieces(t, i) {}
    live::Live& live;
    const hash::Table& table;
    const items::Index* index;
    std::function<void(const std::string&)> say;
    const Pieces pieces;

    bool ready(Who w) override { return live.ready(w); }
    bool saving() override { return live.saving(); }
    int save_count() override { return live.save_count(); }
    // Outfits that had no list behind them when Ace made its last step, and have none now: never made, so nothing is in them.
    // Without this both planners say "one outfit can't be read" to themselves and never give a storage place back.
    std::vector<std::uint32_t> never_made[2];
    // Stored pieces that are in no outfit just now and still belong to somebody: see Session::reserved
    std::vector<std::uint32_t> reserved[2];
    std::function<bool(const State&, const KitList*, const KitList&)> is_covered; // Session::is_covered
    bool read_state(Who w, State& s) override
    {
        if (!live.read_state(w, s)) return false;
        const auto& l = never_made[static_cast<int>(w)];
        for (auto& r : s.records) if (!r.readable && std::find(l.begin(), l.end(), r.slot) != l.end()) r.readable = true;
        for (const std::uint32_t k : reserved[static_cast<int>(w)]) if (std::find(s.other_uses.begin(), s.other_uses.end(), k) == s.other_uses.end()) s.other_uses.push_back(k);
        return true;
    }
    bool read_lists(Who w, State& s) override { return live.look_at(w, s); }
    bool read_body(KitList& l) override { return live.read_body(l); }
    bool keep_copy(const State&, const KitList&) override { return true; } // Session::keep_step does that, with what comes after too
    void journal(const char* line) override { say(std::string("journal: ") + line); }
    int worn_place(std::uint32_t kit) override { return hash::worn_place(index, table, kit); }
    int request(const swap::Person& p, int attempt) override { return pieces.offered(p) ? live.request(p, attempt) : 0; }
    int request_bringer(std::uint32_t kit, int n) override { return table.is_child(kit) ? 0 : live.ask_bringer(kit, n); } // only somebody Ace has asked before
    void came_with(int r, const std::vector<std::uint32_t>& kits) override { live.came_with(r, kits); }
    swap::Poll poll(int r) override { return live.poll(r); }
    void release(int r) override { live.release(r); }
    bool loaded(Kit k) override { return live.loaded(k); }
    int prepare_body(const KitList& l) override { return live.prepare_body(l); }
    swap::Poll poll_body(int b) override { return live.poll_body(b); }
    bool put_on(int b) override { return live.put_on(b); }
    bool covered(const State& want, const KitList* exact, const KitList& shown) override { return !is_covered || is_covered(want, exact, shown); }
    void drop_body(int b) override { live.drop_body(b); }
    bool store(Who w, int place, std::uint32_t kit) override
    {
        if (swap::carried_place(place)) { say("refused: storing in place " + std::to_string(place)); return false; }
        return live.store(w, place, kit);
    }
    swap::Stored stored_piece(Who w, int place, Kit piece) override { return live.stored_piece(w, place, piece); } // would it still show after a restart?
    void clear(Who w, int place) override
    {
        if (swap::carried_place(place)) return say("refused: clearing place " + std::to_string(place));
        live.clear(w, place);
    }
    bool write_record(Who w, std::uint32_t slot, const KitList& l) override { return live.write_record(w, slot, l); }
    void set_active(Who w, std::uint32_t a, std::uint32_t l) override { live.set_active(w, a, l); }
    bool remove_hair_row(Who w, std::uint32_t i) override { return live.remove_hair_row(w, i); }
    bool add_hair_row(Who w, std::uint32_t i) override { return live.add_hair_row(w, i); }

    // Who brings a piece: people of Ace's own list who have it, then the item list's wearers whose model Ace may ask for.
    int request_wearer(Who who, Kit piece, int attempt) override;

private:
    struct From { const swap::Person* person; std::uint32_t outfit; }; // outfit 0: all the game lists for the model
    struct Cursor { int again = 0; /* so many who brought it before have been asked again. -1: all */ std::vector<From> from; std::size_t at = 0; std::vector<live::Live::Way> ways; std::size_t way = 0; bool open = false; };
    std::map<std::uint32_t, Cursor> cursors_;
};

// Loads pieces before a job starts and holds them. swap::Job alone only finds the pieces of people in its own list.
struct Session::Loader {
    explicit Loader(Under& g) : game(g) {}
    enum class Is : std::uint8_t { Busy, Ready, Failed };
    void start(Who who, const KitList& kits, const State& current, const std::vector<std::uint32_t>& losing, std::int64_t now);
    Is tick(std::int64_t now);
    void stop();                                        // what is under way
    void trim(const std::set<std::uint32_t>& on);       // lets go of what nothing on the characters needs
    void release_all();
    bool empty() const { return held_.empty() && loading_.empty(); }
    KitList missing;                                    // Failed: these
    std::vector<std::uint32_t> not_held;                // Ready: there, but nobody was found who brings them
private:
    static constexpr std::int64_t kRequest = 10'000, kAll = 60'000;
    static constexpr std::size_t kAtOnce = 2;
    static constexpr int kAttempts = 200, kLoose = 3;
    struct Source { Kit piece; int attempt; };
    struct Loading { int request; std::int64_t since; Source source; std::vector<std::uint32_t> lacked; };
    struct Held { int request; std::vector<std::uint32_t> pieces; };
    void check();
    Is ready() { not_held.clear(); for (const std::uint32_t k : first_loose_) if (!held(k)) not_held.push_back(k); loose_.clear(); return Is::Ready; }
    bool held(std::uint32_t kit) const { return std::any_of(held_.begin(), held_.end(), [&](const Held& h) { return std::find(h.pieces.begin(), h.pieces.end(), kit) != h.pieces.end(); }); }
    Under& game;
    Who who_ = Who::Lucia;
    KitList want_;
    std::vector<std::uint32_t> first_loose_;            // as start() found them
    std::vector<std::uint32_t> loose_;                  // there, but nobody holds them: the game takes them off again within a second
    std::deque<Source> sources_;
    std::vector<Loading> loading_;
    std::vector<Held> held_;
    std::int64_t since_ = 0;
};

} // namespace ace::actions
