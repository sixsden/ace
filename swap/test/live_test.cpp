// The job against a pretend game that behaves the way the notes say the real one does: it drops pieces it has not
// loaded and still says "yes", refuses a stored piece that sits in another place, and delivers heads only with a later request.
// A list does not keep its pieces loaded, and a body needs a moment to dress: let go of too early, it stays as it was.
// Then every single call the job makes is made to fail, one after the other, in several ways.
#include "ace/swap/live_steps.hpp"
#include "common.hpp"
#include <functional>
#include <map>
#include <memory>

enum class Fault { None, SaysNo, LiesYes, StaysBroken };

struct Fake : Game {
    State truth; KitList body;
    std::map<int, std::set<uint32_t>> requests; std::map<int, int> age;
    std::map<int, KitList> bodies;
    std::set<uint32_t> resident; // in a list without a place before the job began: it came through a load that way, so it is always loaded
    int next = 1, count = 0, saves = 0, tick_no = 0, head_from_attempt = 1;
    bool is_ready = true, is_saving = false, never_loads = false, wrong_face = false;
    // fault injection
    int fail_at = -1; Fault fault = Fault::None; std::string broken_kind, failed_kind;
    std::set<int> write_ticks; int copies = 0; std::vector<std::string> journal_lines;
    int dressing = 0, dress_due = 0, put_ons = 0;
    std::function<void()> on_write; // after every single change of what a save would hold
    void tick(int t)
    {
        tick_no = t;
        for (auto& [id, a] : age) ++a;
        if (dressing && t >= dress_due) { body = bodies.at(dressing); dressing = 0; for (Kit k : body) if (const auto i = hats.find(k.id); i != hats.end()) truth.places[i->second] = k.id; }
    }
    void wrote() { write_ticks.insert(tick_no); if (on_write) on_write(); }

    explicit Fake(State s) : truth(std::move(s))
    {
        for (uint32_t slot : {kBaseLook, truth.active}) for (Kit k : truth.find(slot)->kits) body.push_back(k);
        for (auto& r : truth.records) for (Kit k : r.kits) if (std::find(truth.places.begin(), truth.places.end(), k.id) == truth.places.end()) resident.insert(k.id);
    }
    // 0: work normally, 1: refuse, 2: pretend
    int hit(const char* kind)
    {
        ++count;
        if (count == fail_at) { failed_kind = kind; if (fault == Fault::StaysBroken) broken_kind = kind; return fault == Fault::LiesYes ? 2 : 1; }
        return broken_kind == kind ? 1 : 0;
    }
    std::set<uint32_t> not_loaded; bool whole_or_nothing = false; // whole_or_nothing: as Live::write_record, which writes no outfit with a piece the game refuses
    bool known(uint32_t k) const
    {
        if (not_loaded.contains(k)) return false;
        if (is_own(truth.who, k) || (k & 0xffff) == k >> 16) return true; // own pieces, and the test's plain clothes 1111 1111
        if (resident.contains(k) || held_by_game.contains(k)) return true;
        static std::map<std::pair<Who, uint32_t>, bool> always;
        auto [i, fresh] = always.try_emplace({truth.who, k});
        if (fresh) i->second = !needs_place(truth.who, k) && people_with_kit(truth.who, k).empty();
        if (i->second) return true;
        if (std::find(truth.places.begin(), truth.places.end(), k) != truth.places.end()) return true;
        for (auto& [id, s] : requests) if (age.at(id) >= 2 && s.contains(k)) return true;
        return false;
    }
    // the game keeps the first copy of a piece it got to know, as long as anything holds it. broken: out of a save, without textures
    std::set<uint32_t> broken, held_by_game; Stored is = Stored::Whole; std::set<uint32_t> is_for; // is: the answer for these (empty: for all)
    void forget() { std::erase_if(broken, [&](uint32_t k) { return !known(k) && !held_by_game.contains(k); }); std::erase_if(body, [&](Kit k) { return broken.contains(k.id); }); }
    Stored drawn_piece(Kit k) override { return broken.contains(k.id) && known(k.id) ? Stored::WontShow : Stored::Unknown; }
    Stored stored_piece(Who, int place, Kit k) override
    {
        if (const int h = hit("stored_piece")) return h == 2 ? Stored::WontShow : Stored::Unreadable;
        if (truth.places[place] != k.id) return Stored::Unknown;
        if (broken.contains(k.id)) return Stored::WontShow;
        return is_for.empty() || is_for.contains(k.id) ? is : Stored::Whole;
    }
    bool ready(Who) override { return hit("ready") ? false : is_ready; }
    bool saving() override { return hit("saving") ? true : is_saving; }
    int save_count() override { return saves; }
    bool read_state(Who, State& s) override { if (hit("read_state")) return false; s = truth; return true; }
    bool read_body(KitList& l) override
    {
        if (hit("read_body")) return false;
        l = body;
        if (wrong_face && tick_no > 3) for (Kit& k : l) if (role_of(truth.who, k.id) == Role::Head && !is_own(truth.who, k.id)) k.id = 0xda41b1ae;
        return true;
    }
    bool keep_copy(const State&, const KitList&) override { if (hit("keep_copy")) return false; ++copies; return true; }
    void journal(const char* l) override { journal_lines.push_back(l); }
    int request(const Person& p, int attempt) override
    {
        if (hit("request") || attempt > 3) return 0;
        std::set<uint32_t> s;
        for (auto* l : {&p.hair, &p.body, &p.outfit, &p.pieces}) for (Kit k : kits(*l)) s.insert(k.id);
        if (attempt >= head_from_attempt) for (Kit k : kits(p.face)) s.insert(k.id);
        for (auto& c : clothes_of(p)) for (Kit k : c.kits) s.insert(k.id);
        requests[next] = s; age[next] = 0;
        return next++;
    }
    Poll poll(int r) override { const int h = hit("poll"); if (h == 1) return Poll::Failed; return never_loads || age.at(r) < 2 ? Poll::Waiting : Poll::Ready; }
    void release(int r) override { CHECK(requests.erase(r) == 1); }
    bool loaded(Kit k) override { return hit("loaded") ? false : known(k.id); }
    int prepare_body(const KitList& l) override
    {
        if (hit("prepare_body")) return 0;
        for (Kit k : l) if (!known(k.id)) return 0;
        KitList seen = l; std::erase_if(seen, [&](Kit k) { return broken.contains(k.id); }); // nothing to draw
        bodies[next] = seen; return next++;
    }
    Poll poll_body(int b) override { if (hit("poll_body")) return Poll::Failed; CHECK(bodies.contains(b)); return Poll::Ready; }
    bool put_on(int b) override { ++put_ons; const int h = hit("put_on"); if (h) return h == 2; CHECK(bodies.contains(b)); dressing = b; dress_due = tick_no + 1; return true; }
    std::map<uint32_t, int> hats; // the game writes these into their place 0, 1 or 22 when somebody wears them
    void drop_body(int b) override { CHECK(bodies.erase(b) == 1); if (dressing == b) dressing = 0; }
    bool store(Who, int place, uint32_t kit) override
    {
        CHECK(place >= 0 && place < kPlaces);
        const int h = hit("store"); if (h) return h == 2;
        for (int i = 0; i < kPlaces; ++i) if (i != place && truth.places[i] == kit) return false;
        if (!known(kit)) return false;
        truth.places[place] = kit; wrote(); return true;
    }
    void clear(Who, int place) override { if (!hit("clear")) { truth.places[place] = 0; wrote(); forget(); } }
    bool write_record(Who, uint32_t slot, const KitList& l) override
    {
        const int h = hit("write_record"); if (h) return h == 2;
        if (whole_or_nothing && std::any_of(l.begin(), l.end(), [&](Kit k) { return !known(k.id); })) return false;
        KitList kept; for (Kit k : l) if (known(k.id)) kept.push_back(k); // refusals are silent
        truth.find(slot)->kits = kept; wrote(); return true;
    }
    void set_active(Who, uint32_t a, uint32_t l) override { if (!hit("set_active")) { truth.active = a; truth.last = l; wrote(); } }
    bool remove_hair_row(Who, uint32_t r) override { const int h = hit("hair_row"); if (h) return h == 2; std::erase(truth.hair_rows, r); if (on_write) on_write(); return true; }
    bool add_hair_row(Who, uint32_t r) override { const int h = hit("hair_row"); if (h) return h == 2; truth.hair_rows.push_back(r); return true; }
};

static constexpr Limits kQuick{1000, 6000, 1500, 200, 1000, 500, 3000, 2000, 2, 6};
static bool no_rows(State a, State b) { a.hair_rows.clear(); b.hair_rows.clear(); return a == b; }

// runs until the job is finished; the player saves as soon as it is written
static void run(Fake& g, Job& j, const std::function<void(int)>& each = {}, bool save = true, bool yes = true)
{
    for (int t = 1; t < 4000 && j.busy(); ++t) {
        g.tick(t);
        if (each) each(t);
        if (j.phase() == Job::Phase::Ask) j.answer(yes);
        if (save && j.phase() == Job::Phase::WaitSave) g.saves = 1;
        j.tick(t * 100);
    }
    CHECK(!j.busy());
}

static State wearing(Who w, const char* person) { const State s = clean(w); return person ? after_plan(s, make_plan(s, want(person))) : s; }

static void normal()
{
    struct Case { Who who; const char* before; const char* person; };
    for (auto& c : {Case{Who::Lucia, nullptr, "s_f_y_aa_dancernine1nine_00_face5"}, {Who::Lucia, nullptr, "s_f_x_pg_stripclubdancers_00_face10"}, {Who::Lucia, nullptr, "vicki"},
                    {Who::Lucia, "mandy", "andrea"}, {Who::Lucia, "vicki", "nicole"}, {Who::Jason, nullptr, "hitman"}, {Who::Jason, "hitman", "tal_kb"}, {Who::Jason, nullptr, "yago_jimenez"}}) {
        const State start = wearing(c.who, c.before);
        Fake g(start); Job j(g, kQuick);
        const KitList body = g.body;
        j.start(c.who, want(c.person), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Done);
        if (j.phase() != Job::Phase::Done) { std::printf("  %s: %s\n", c.person, j.message().c_str()); for (auto& l : j.log()) std::printf("    %s\n", l.c_str()); }
        CHECK(g.truth == j.after() && g.copies == 1 && g.write_ticks.size() == 1); // all writes in one tick
        CHECK(!g.requests.empty() || j.plan().must_load.empty());                  // still held while worn
        CHECK(g.put_ons == 1);
        const Person& p = *find_person(c.who, c.person);
        CHECK(check_face(p, g.truth.find(kBaseLook)->kits, start.find(kBaseLook)->kits).ok());
        CHECK(heads(c.who, g.body) == heads(c.who, kits(p.face)));
        // and back again, exactly
        const State left = j.after();
        Request u; u.kind = Request::Kind::Undo; u.before = &start; u.after = &left;
        Job back(g, kQuick); g.write_ticks.clear(); g.saves = 0;
        back.start(c.who, u, 0, &body); run(g, back);
        CHECK(back.phase() == Job::Phase::Done && g.truth == start && g.write_ticks.size() == 1);
        if (back.phase() != Job::Phase::Done) { std::printf("  undo %s: %s\n", c.person, back.message().c_str()); for (auto& l : back.log()) std::printf("    %s\n", l.c_str()); }
        CHECK(g.body == body);
        j.release_all(); back.release_all(); CHECK(g.requests.empty() && g.bodies.empty());
    }
}

// every call the job makes fails once, lies once, or keeps failing from then on
static void every_step_fails()
{
    struct Case { Who who; const char* before; const char* person; bool outfit = false; };
    std::map<std::string, std::map<std::string, int>> table; int broken_once = 0;
    for (auto& c : {Case{Who::Lucia, nullptr, "s_f_y_aa_dancernine1nine_00_face5"}, {Who::Lucia, "mandy", "vicki"}, {Who::Jason, nullptr, "hitman"}, {Who::Lucia, "vicki", nullptr}, {Who::Jason, nullptr, "yago_jimenez", true}}) {
        const State clean_state = clean(c.who); State start = wearing(c.who, c.before);
        if (c.outfit) start.active = start.last = 0xfefd631d; // a saved outfit is on
        Request r = c.person ? want(c.person) : Request{};
        if (!c.person) { r.kind = Request::Kind::Undo; r.before = &clean_state; r.after = &start; }
        int calls = 0;
        { Fake g(start); Job j(g, kQuick); j.start(c.who, r, 0); run(g, j); CHECK(j.phase() == Job::Phase::Done); calls = g.count; }
        CHECK(calls > 20);
        for (Fault f : {Fault::SaysNo, Fault::LiesYes, Fault::StaysBroken}) for (int at = 1; at <= calls; ++at) {
            Fake g(start); g.fail_at = at; g.fault = f;
            const KitList body = g.body;
            Job j(g, kQuick); j.start(c.who, r, 0); run(g, j);
            const bool whole = no_rows(g.truth, j.after()), untouched = g.truth == start;
            const char* result = "?";
            switch (j.phase()) {
            case Job::Phase::Done: case Job::Phase::NotSaved: CHECK(whole); result = "finished"; break;
            case Job::Phase::Stopped: CHECK(untouched); if (f != Fault::StaysBroken) CHECK(g.body == body); if (j.message().find("looks wrong") == std::string::npos) CHECK(g.requests.empty()); result = "put back"; break;
            case Job::Phase::Broken: // allowed only when the game goes on failing
                CHECK(f == Fault::StaysBroken); CHECK(j.message().find("Don't save") != std::string::npos); result = "told not to save"; break;
            default: CHECK(false);
            }
CHECK(g.write_ticks.size() <= 1);
            CHECK(g.bodies.empty());
            if (!j.message().empty()) CHECK(j.message().find("no face") == std::string::npos);
            ++table[g.failed_kind][result]; broken_once += j.phase() == Job::Phase::Broken && f != Fault::StaysBroken;
        }
    }
    std::printf("  not restorable after a single failure: %d\n", broken_once);
    for (auto& [kind, m] : table) { std::printf("  %-14s", kind.c_str()); for (auto& [k, n] : m) std::printf(" %s: %d", k.c_str(), n); std::printf("\n"); }
    for (auto* k : {"ready", "saving", "read_state", "read_body", "keep_copy", "request", "poll", "loaded", "prepare_body", "poll_body", "put_on", "store", "clear", "write_record", "set_active", "hair_row"}) CHECK(table.contains(k));
}

static void bad_moments()
{
    const State start = clean(Who::Lucia);
    const Request r = want("s_f_y_aa_dancernine1nine_00_face5");
    auto stopped = [&](const std::function<void(Fake&)>& setup, const std::function<void(Fake&, Job&, int)>& each, const char* text) {
        Fake g(start); setup(g); const KitList body = g.body; Job j(g, kQuick); j.start(Who::Lucia, r, 0);
        run(g, j, [&](int t) { if (each) each(g, j, t); });
        CHECK(j.phase() == Job::Phase::Stopped && g.write_ticks.empty() && g.truth.places == start.places && g.body == body && g.requests.empty());
        CHECK(j.message().find(text) != std::string::npos);
        if (j.message().find(text) == std::string::npos) std::printf("  said: %s\n", j.message().c_str());
    };
    stopped([](Fake& g) { g.never_loads = true; }, {}, "Couldn't load this person. Try again.");   // slow is not "no face"
    stopped([](Fake& g) { g.head_from_attempt = 99; }, {}, "Couldn't load this person. Try again.");
    stopped([](Fake& g) { g.wrong_face = true; }, [](Fake& g, Job& j, int) { if (j.phase() == Job::Phase::PutBack) g.wrong_face = false; }, "another face");
    stopped([](Fake& g) { g.is_saving = true; }, {}, "saving");
    stopped([](Fake&) {}, [](Fake&, Job& j, int t) { if (t == 4) j.cancel(); }, "Cancelled");
    for (auto ph : {Job::Phase::Check, Job::Phase::Load, Job::Phase::Dress, Job::Phase::Settle, Job::Phase::Write}) // a cutscene starts, and ends again
        stopped([](Fake&) {}, [ph](Fake& g, Job& j, int) { g.is_ready = j.phase() != ph; }, "can't be done right now");
    for (auto ph : {Job::Phase::Load, Job::Phase::Dress, Job::Phase::Settle, Job::Phase::Write}) { // the player puts on a jacket in between
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0); bool once = false;
        run(g, j, [&](int) { if (j.phase() == ph && !once) { once = true; g.truth.find(kWornRecord)->kits.push_back({0x99999999}); } });
        CHECK(once && j.phase() == Job::Phase::Stopped && g.write_ticks.empty() && in(g.truth.find(kWornRecord)->kits, 0x99999999) && j.message().find("Something changed") != std::string::npos);
    }
    { // too little room: asks first, both answers
        State tight = start; for (int i = 0; i < kPlaces; ++i) if (i < 4 || i > 7) tight.places[i] = 0x66660000u + static_cast<uint32_t>(i);
        for (bool yes : {false, true}) { Fake g(tight); Job j(g, kQuick); j.start(Who::Lucia, r, 0); run(g, j, {}, true, yes); CHECK(j.phase() == (yes ? Job::Phase::Done : Job::Phase::Stopped)); CHECK((g.truth == tight) == !yes); }
        for (int i = 4; i < 8; ++i) tight.places[i] = 0x66660000u + static_cast<uint32_t>(i);
        Fake g(tight); Job j(g, kQuick); j.start(Who::Lucia, r, 0); run(g, j); CHECK(j.phase() == Job::Phase::Stopped && g.truth == tight && j.message().find("Not enough room") != std::string::npos);
    }
    { Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0); run(g, j, {}, false); CHECK(j.phase() == Job::Phase::NotSaved && g.truth == j.after()); } // never saved: says so
    { // a small piece never loads: goes on without it and says so. A piece of the face: stops
        const Person& vicki = *find_person(Who::Lucia, "vicki");
        uint32_t small = 0;
        for (Kit k : kits(vicki.body)) if (role_of(Who::Lucia, k.id) == Role::Tattoo || role_of(Who::Lucia, k.id) == Role::BodyDecal || role_of(Who::Lucia, k.id) == Role::Decal) small = k.id;
        for (Kit k : kits(vicki.face)) if (!small && role_of(Who::Lucia, k.id) == Role::Decal) small = k.id;
        CHECK(small != 0);
        struct Missing : Fake { uint32_t gone; Missing(State s, uint32_t k) : Fake(std::move(s)), gone(k) {} int request(const Person& p, int a) override { const int h = Fake::request(p, a); if (h) requests[h].erase(gone); return h; } };
        Missing g(start, small); Job j(g, kQuick); j.start(Who::Lucia, want("vicki"), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Done && !in(g.truth.find(kBaseLook)->kits, small) && std::any_of(j.warnings().begin(), j.warnings().end(), [](auto& w) { return w.find("Left out") != std::string::npos; }));
        Missing h(start, 0xf64d90b8); Job k(h, kQuick); k.start(Who::Lucia, r, 0); run(h, k); CHECK(k.phase() == Job::Phase::Stopped && h.truth == start);
    }
}

// LOOK-1: the outfits still list a piece that was never stored and is not loaded. The game refuses every outfit with it, and the head, the eyes
// and the hair stayed off too because of that
static void listed_but_not_loaded()
{
    constexpr uint32_t kGhost = 0x0badf00d, kSaved = 0xfefd631d;
    using R = Keeper::Result;
    enum How { Never, Late, Whole, HadPlace, IsHead, SavedOutfit, Stored, Count };
    for (const Who who : {Who::Lucia, Who::Jason}) for (int how = 0; how < Count; ++how) {
        const State first = clean(who);
        State look = after_plan(first, make_plan(first, want(who == Who::Lucia ? "mandy" : "hitman")));
        uint32_t ghost = kGhost, head = 0;
        for (const Kit k : look.find(kBaseLook)->kits) if (role_of(who, k.id) == Role::Head) head = k.id;
        CHECK(head && !is_own(who, head));
        const auto free = static_cast<std::size_t>(std::find(look.places.begin() + 2, look.places.end(), 0u) - look.places.begin());
        CHECK(free < 22);
        if (how == IsHead) { ghost = head; std::replace(look.places.begin(), look.places.end(), head, 0u); }
        else for (const uint32_t slot : {uint32_t{kBaseLook}, look.active}) look.find(slot)->kits.push_back({ghost});
        if (how == HadPlace || how == Stored) look.places[free] = ghost;
        if (how == SavedOutfit) { std::erase_if(look.records, [&](const Record& r) { return r.slot == kSaved; }); look.records.push_back({kSaved, look.find(look.active)->kits, true}); }
        State bad = look, right = look;
        if (how == HadPlace) bad.places[free] = right.places[free] = 0;
        std::vector<uint32_t> written; // the outfits that have lost something
        for (auto& r : bad.records) if (how != Whole && (how != SavedOutfit || r.slot == kSaved)) if (std::erase_if(r.kits, [&](Kit k) { return k.id != ghost && std::find(look.places.begin(), look.places.end(), k.id) != look.places.end(); })) written.push_back(r.slot);
        CHECK(written.empty() == (how == Whole));
        const bool out = how == Never || how == HadPlace || how == SavedOutfit;
        for (auto& r : right.records) if (out && std::find(written.begin(), written.end(), r.slot) != written.end()) std::erase_if(r.kits, [&](Kit k) { return k.id == ghost; });
        Fake g(bad);
        g.whole_or_nothing = true;
        g.not_loaded = {ghost};
        std::erase_if(g.body, [&](Kit k) { return k.id == ghost; });
        Keeper k(g, look, 0);
        auto r = R::Busy;
        for (int t = 0; t < 900 && r == R::Busy; ++t) { g.tick(t); if (how == Late && t == 15) g.not_loaded.clear(); r = k.tick(t * 100); }
        const bool none = how == IsHead || how == Stored; // a look without a head is not written, and a stored piece is not thrown out
        const bool kept = std::all_of(bad.records.begin(), bad.records.end(), [&](const Record& x) { return !in(x.kits, ghost) || g.truth.find(x.slot)->kits == x.kits; });
        const bool good = (none ? kept && g.truth.places == bad.places : g.truth == right) && r == (how == Whole ? R::Right : none || how == HadPlace ? R::StillMissing : R::Repaired);
        CHECK(good);
        if (!good) std::printf("  %s, case %d: result %d, %zu writes, the outfits are %s\n", who == Who::Lucia ? "Lucia" : "Jason", how, static_cast<int>(r), g.write_ticks.size(), g.truth == right ? "right" : g.truth == bad ? "as the load left them" : "something else");
        CHECK(k.gone() == (how == Never || how == SavedOutfit ? std::vector<uint32_t>{ghost} : std::vector<uint32_t>{}));
        if (how == HadPlace) CHECK(k.missing() == std::vector<uint32_t>{ghost}); // it had a place, so it is missing, and only that is said
        if (how == Never || how == Late) CHECK(k.shows() && in(g.body, head));
        CHECK(g.bodies.empty() && k.left_out().empty() && g.write_ticks.size() <= 4);
        if (how == Never) { // another Keeper with what this one expects now has nothing to do
            Keeper again(g, k.expected(), 0);
            auto r2 = R::Busy; const auto n = g.write_ticks.size();
            for (int t = 900; t < 1'800 && r2 == R::Busy; ++t) { g.tick(t); r2 = again.tick(t * 100); }
            CHECK(r2 == R::Right && g.write_ticks.size() == n);
        }
    }
}
// LAST-4: a saved outfit is on, and only that one has the piece. In the lists again is not enough: it has to be on the character too
static void saved_outfit_is_on()
{
    constexpr uint32_t kPiece = 0x0badf00d, kSaved = 0xfefd631d, kOther = 0x0badbeef;
    for (const Who who : {Who::Lucia, Who::Jason}) for (const bool changed : {false, true}) { // changed: the player has saved other clothes there since
        const State first = clean(who);
        State look = after_plan(first, make_plan(first, want(who == Who::Lucia ? "mandy" : "hitman")));
        uint32_t head = 0;
        for (const Kit k : look.find(kBaseLook)->kits) if (role_of(who, k.id) == Role::Head) head = k.id;
        KitList outfit = look.find(kWornRecord)->kits;
        outfit.push_back({kPiece});
        std::erase_if(look.records, [&](const Record& r) { return r.slot == kSaved; });
        look.records.push_back({kSaved, outfit, true});
        look.active = look.last = kSaved;
        look.places[static_cast<std::size_t>(std::find(look.places.begin() + 2, look.places.end(), 0u) - look.places.begin())] = kPiece;
        State bad = look;
        for (auto& r : bad.records) std::erase_if(r.kits, [&](Kit k) { return k.id == kPiece || k.id == head; });
        if (changed) bad.find(kSaved)->kits.push_back({kOther});
        Fake g(bad);
        std::erase_if(g.body, [&](Kit k) { return k.id == kPiece || k.id == head; });
        Keeper k(g, look, 0);
        auto r = Keeper::Result::Busy;
        for (int t = 0; t < 900 && r == Keeper::Result::Busy; ++t) { g.tick(t); r = k.tick(t * 100); }
        CHECK(r == Keeper::Result::Repaired && k.shows() && in(g.body, head) && in(g.body, kPiece) == !changed);
        CHECK(changed ? g.truth.find(kSaved)->kits == bad.find(kSaved)->kits : g.truth == look);
        if (r != Keeper::Result::Repaired || in(g.body, kPiece) == changed) std::printf("  %s, changed %d: result %d, piece on %d, head on %d\n", who == Who::Lucia ? "Lucia" : "Jason", changed, static_cast<int>(r), in(g.body, kPiece), in(g.body, head));
    }
}
static void after_a_load()
{
    const State start = clean(Who::Lucia);
    const State look = after_plan(start, make_plan(start, want("s_f_x_pg_stripclubdancers_00_face10")));
    auto stripped = [&] { State s = look; for (auto& r : s.records) std::erase_if(r.kits, [&](Kit k) { return std::find(look.places.begin(), look.places.end(), k.id) != look.places.end(); }); return s; };
    bool shows = false;
    auto keep = [&](Fake& g, const std::function<void(int)>& each = {}) {
        auto r = Keeper::Result::Busy;
        { Keeper k(g, look, 0); for (int t = 0; t < 600 && r == Keeper::Result::Busy; ++t) { g.tick(t); if (each) each(t); r = k.tick(t * 100); } shows = k.shows(); }
        CHECK(g.bodies.empty()); // nothing is held afterwards
        return r;
    };
    auto eyes_out = [&](KitList& l) { std::erase_if(l, [&](Kit k) { return role_of(Who::Lucia, k.id) == Role::Eyes; }); };
    auto eyes_on = [&](const Fake& g) { return std::count_if(g.body.begin(), g.body.end(), [&](Kit k) { return role_of(Who::Lucia, k.id) == Role::Eyes; }); };
    { // seen in the real game: only the eyes are gone, only from the look, and they are not on the person either
        State s = look; eyes_out(s.find(kBaseLook)->kits);
        Fake g(s); eyes_out(g.body); g.resident.clear(); for (auto& r : look.records) for (Kit k : r.kits) if (std::find(look.places.begin(), look.places.end(), k.id) == look.places.end()) g.resident.insert(k.id);
        CHECK(keep(g) == Keeper::Result::Repaired && shows && g.truth == look && eyes_on(g) == 1);
        Fake again(s); eyes_out(again.body); int times = 0; // the game takes them out twice more
        CHECK(keep(again, [&](int t) { if ((t == 25 || t == 48) && ++times) { eyes_out(again.truth.find(kBaseLook)->kits); eyes_out(again.body); } }) == Keeper::Result::Repaired && shows && times == 2 && again.truth == look && eyes_on(again) == 1);
        Fake always(s); eyes_out(always.body); // every time: it gives up, says so and does not write for ever
        CHECK(keep(always, [&](int) { eyes_out(always.truth.find(kBaseLook)->kits); eyes_out(always.body); }) == Keeper::Result::StillMissing && always.write_ticks.size() <= 8);
        Fake odd(s); eyes_out(odd.body); odd.body.push_back({0x9b098d4e, kBaseState}); // her own eyes on the person: not two pairs
        CHECK(keep(odd) == Keeper::Result::Repaired && shows && eyes_on(odd) == 1);
        for (Fault f : {Fault::SaysNo, Fault::LiesYes, Fault::StaysBroken}) for (int i = 1; i < 120; ++i) { // one call goes wrong
            Fake b(s); eyes_out(b.body); b.fail_at = i; b.fault = f;
            const auto r = keep(b);
            CHECK(r == Keeper::Result::StillMissing || (r == Keeper::Result::Repaired && b.truth == look) || (r == Keeper::Result::Right && b.truth == look));
            if (r == Keeper::Result::Repaired && shows && b.failed_kind != "read_body" && b.failed_kind != "put_on") { CHECK(eyes_on(b) == 1); if (eyes_on(b) != 1) std::printf("  fault %d at %d %s, eyes %d\n", static_cast<int>(f), i, b.failed_kind.c_str(), static_cast<int>(eyes_on(b))); }
        }
        Fake busy(s); eyes_out(busy.body); // a save runs for a while: nothing is written meanwhile
        CHECK(keep(busy, [&](int t) { busy.is_saving = t < 100; if (t == 99) CHECK(busy.write_ticks.empty()); }) == Keeper::Result::Repaired && busy.truth == look);
    }
    { // real game: a tattoo written into the outfits again and again did not stay, "Put on" by hand worked at once. Here the
      // game takes out what the person doesn't wear. That it does is worked out from the log, not seen
        const auto unworn_out = [](Fake& g) { for (auto& r : g.truth.records) if (!r.kits.empty()) std::erase_if(r.kits, [&](Kit k) { return std::find(g.truth.places.begin(), g.truth.places.end(), k.id) != g.truth.places.end() && !in(g.body, k.id); }); };
        State s = look; eyes_out(s.find(kBaseLook)->kits);
        uint32_t eyes = 0; for (Kit k : look.find(kBaseLook)->kits) if (role_of(Who::Lucia, k.id) == Role::Eyes) eyes = k.id;
        for (const bool first : {false, true}) for (const bool can : {true, false}) {
            Fake g(s); eyes_out(g.body); if (!can) { g.broken_kind = "put_on"; }
            Keeper k(g, look, 0, 30'000, first ? std::vector<uint32_t>{eyes} : std::vector<uint32_t>{});
            auto r = Keeper::Result::Busy;
            bool unworn = false;
            for (int t = 0; t < 600 && r == Keeper::Result::Busy; ++t) { g.tick(t); const auto n = g.write_ticks.size(); r = k.tick(t * 100); unworn = unworn || (g.write_ticks.size() != n && !in(g.body, eyes)); unworn_out(g); }
            CHECK(r == (can ? Keeper::Result::Repaired : Keeper::Result::StillMissing) && g.write_ticks.size() <= 8 && !k.lost_place());
            CHECK(!can || (g.truth == look && eyes_on(g) == 1));
            CHECK(!can || unworn == !first); // asked for by the player: never into the outfits before it shows
        }
    }
    { Fake g(look); CHECK(keep(g) == Keeper::Result::Right && g.write_ticks.empty()); }
    // SAV-3: a saved outfit that is not on lost its stored pieces too. It gets them back, and nobody is dressed for it
    for (const Who who : {Who::Lucia, Who::Jason}) for (int how = 0; how < 4; ++how) { // 0: only that outfit. 1: the look too. 2: the player saved other clothes there. 3: the game never takes it
        const State first = clean(who);
        State good = after_plan(first, make_plan(first, want(who == Who::Lucia ? "mandy" : "hitman")));
        KitList stored;
        for (const Kit k : good.find(good.active)->kits) if (std::find(good.places.begin(), good.places.end(), k.id) != good.places.end()) stored.push_back(k);
        CHECK(!stored.empty());
        const uint32_t slot = 0xfefd631d; // one of the outfits a player can save
        CHECK(!good.find(slot) || good.active != slot);
        std::erase_if(good.records, [&](const Record& r) { return r.slot == slot; });
        good.records.push_back({slot, good.find(good.active)->kits, true});
        if (stored.empty()) continue;
        State bad = good;
        const auto out = [&](uint32_t s) { std::erase_if(bad.find(s)->kits, [&](Kit k) { return std::any_of(stored.begin(), stored.end(), [&](Kit x) { return x.id == k.id; }); }); };
        out(slot);
        if (how == 1) { out(kBaseLook); out(good.active); }
        if (how == 2) bad.find(slot)->kits.push_back({0x11111111, kBaseState});
        Fake g(bad);
        const KitList body = g.body;
        auto r = Keeper::Result::Busy;
        Keeper k(g, good, 0);
        for (int t = 0; t < 900 && r == Keeper::Result::Busy; ++t) { g.tick(t); if (how == 3) out(slot), g.truth.find(slot)->kits = bad.find(slot)->kits; r = k.tick(t * 100); }
        if (how < 2) CHECK(g.truth == good && r != Keeper::Result::StillMissing && r != Keeper::Result::Busy && k.left_out().empty());
        if (how == 0) CHECK(g.put_ons == 0 && g.body == body);
        if (how == 2) CHECK(g.truth == bad && r == Keeper::Result::Right && g.write_ticks.empty());
        if (how == 3) CHECK(!k.left_out().empty() && r != Keeper::Result::Busy && g.write_ticks.size() <= 4);
    }
    { Fake g(stripped()); CHECK(g.truth != look); CHECK(keep(g) == Keeper::Result::Repaired && g.truth == look); } // the first load of a session
    { State s = stripped(); s.places = {}; Fake g(s); CHECK(keep(g) == Keeper::Result::StillMissing && g.truth == s); }
    { // the pieces are loaded by chance but not stored: written into the list they would be gone after the next load
        State s = stripped(); s.places = {}; Fake g(s); for (uint32_t k : look.places) if (k) g.resident.insert(k);
        CHECK(keep(g) == Keeper::Result::StillMissing && g.truth == s); }
    { State s = after_plan(look, make_plan(look, want("mandy"))); Fake g(s); CHECK(keep(g) == Keeper::Result::PlayerChangedIt && g.truth == s); } // another save, or a new look
}

// ---- things the real game does at a bad moment -------------------------------------------------------------------------

// what a load would keep of a save made right now: pieces without a place go, unless they never needed one
static std::vector<uint32_t> lost_on_load(const Fake& g)
{
    std::vector<uint32_t> gone;
    for (auto& r : g.truth.records) for (Kit k : r.kits)
        if (needs_place(g.truth.who, k.id) && !g.resident.contains(k.id) && std::find(g.truth.places.begin(), g.truth.places.end(), k.id) == g.truth.places.end() && (k.id & 0xffff) != k.id >> 16) gone.push_back(k.id);
    return gone;
}
// The game saves between any two calls: every list a save can catch must keep all its pieces.
static void a_save_at_any_moment()
{
    struct Case { Who who; const char *before, *person; };
    for (auto& c : {Case{Who::Lucia, nullptr, "s_f_y_aa_dancernine1nine_00_face5"}, {Who::Lucia, "mandy", "andrea"}, {Who::Jason, "hitman", "tal_kb"}, {Who::Lucia, nullptr, "s_f_x_pg_stripclubdancers_00_face10"}}) {
        const State start = wearing(c.who, c.before);
        Fake g(start); Job j(g, kQuick);
        int moments = 0;
        g.on_write = [&] {
            ++moments;
            for (uint32_t k : lost_on_load(g)) { // only what has to wait for the place of a piece from the look before, never the face or the hair
                const auto& st = j.plan().store;
                CHECK(std::any_of(st.begin(), st.end(), [&](auto& x) { return x.kit == k && x.was; }));
                CHECK(role_of(c.who, k) != Role::Head && role_of(c.who, k) != Role::Eyes && role_of(c.who, k) != Role::Hair);
            }
            for (uint32_t slot : look_records(g.truth)) CHECK(heads(c.who, g.truth.find(slot)->kits).size() == 1);
        };
        j.start(c.who, want(c.person), 0);
        run(g, j, [&](int) { // between two ticks the barber's haircut never belongs to another look
            const bool new_look = heads(c.who, g.truth.find(kBaseLook)->kits) == heads(c.who, kits(find_person(c.who, c.person)->face));
            if (new_look && !j.plan().hair_rows_out.empty()) CHECK(g.truth.hair_rows == j.after().hair_rows);
        });
        CHECK(j.phase() == Job::Phase::Done && moments > 5);
    }
}

static void saves_that_do_not_count()
{
    const State start = clean(Who::Lucia);
    const Request r = want("s_f_y_aa_dancernine1nine_00_face5");
    { // a save starts while the last call is running, and only that one: it may hold the half that was there
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0); int left = -1;
        g.on_write = [&] { if (left < 0) { left = 5; g.saves = 1; g.is_saving = true; } };
        run(g, j, [&](int) { if (left > 0 && --left == 0) g.is_saving = false; }, false);
        CHECK(j.phase() == Job::Phase::NotSaved);
    }
    { // the same, but the count goes up only later, when everything has long been written
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0); int seen = 0;
        g.on_write = [&] { if (!seen) g.is_saving = true; };
        run(g, j, [&](int) { if (j.phase() == Job::Phase::WaitSave) { ++seen; if (seen == 3) g.saves = 1; if (seen == 5) g.is_saving = false; } }, false);
        CHECK(seen > 5 && j.phase() == Job::Phase::NotSaved);
    }
    { // the look is saved, but the game was at it again right after: "Saved" only when it is quiet
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0); int quiet = 0, seen = 0;
        run(g, j, [&](int) { if (j.phase() == Job::Phase::WaitSave) { ++seen; g.saves = 1; g.is_saving = seen >= 2 && seen <= 10; quiet = g.is_saving ? 0 : quiet + 1; } }, false);
        CHECK(j.phase() == Job::Phase::Done && quiet >= 2);
    }
    { // nobody saves and the old look comes back by itself: not "save to keep the look"
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0);
        run(g, j, [&](int) { if (j.phase() == Job::Phase::WaitSave) g.truth = start; }, false);
        CHECK(j.phase() == Job::Phase::NotSaved && j.message().find("Not saved yet") == std::string::npos);
    }
}

static void pieces_stay_loaded()
{
    const State start = clean(Who::Lucia);
    { // the same job again, stopped before anything happens: the look that is on must not lose its pieces
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, want("vicki"), 0); run(g, j); CHECK(j.phase() == Job::Phase::Done);
        const auto held = g.requests.size(); CHECK(held > 0);
        j.start(Who::Lucia, want("nobody_at_all"), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Stopped && g.requests.size() == held);
        g.saves = 0; j.start(Who::Lucia, want("mandy"), 0); // and a second look: the first one's go when the second is on, not before
        run(g, j, [&](int) { if (j.phase() < Job::Phase::Settle) CHECK(g.requests.size() >= held); });
        CHECK(j.phase() == Job::Phase::Done && !g.requests.empty() && g.truth == j.after());
        for (auto& [id, s] : g.requests) CHECK(std::any_of(s.begin(), s.end(), [&](uint32_t k) { return !is_own(Who::Lucia, k) && in(g.body, k); })); // nothing is kept that nobody wears
        j.release_all(); CHECK(g.requests.empty() && g.bodies.empty());
    }
    { // Lucia, then Jason: her pieces stay
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, want("s_f_y_aa_dancernine1nine_00_face5"), 0); run(g, j);
        const auto hers = g.requests; CHECK(!hers.empty());
        const State his = clean(Who::Jason); g.truth = his; g.body = Fake(his).body; for (Kit k : g.body) g.resident.insert(k.id);
        g.saves = 0; j.start(Who::Jason, want("hitman"), 0); run(g, j); CHECK(j.phase() == Job::Phase::Done);
        for (auto& [id, s] : hers) CHECK(g.requests.contains(id));
    }
    { // two ticks in the same millisecond: the haircut is taken off once
        struct Count : Fake { using Fake::Fake; int n = 0; bool remove_hair_row(Who, uint32_t) override { ++n; return false; } };
        Count g(start); Job j(g, kQuick); j.start(Who::Lucia, want("mandy"), 0);
        for (int t = 1; t < 4000 && j.busy(); ++t) { g.tick(t); if (j.phase() == Job::Phase::WaitSave) g.saves = 1; j.tick(t * 100); j.tick(t * 100); }
        CHECK(j.phase() == Job::Phase::Done && g.n == 1);
    }
    { // letting go in the middle of a job is ignored
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, want("vicki"), 0);
        run(g, j, [&](int) { if (j.busy()) j.release_all(); }); CHECK(j.phase() == Job::Phase::Done && !g.requests.empty());
    }
    { // the job is thrown away while the body is loading
        Fake g(start);
        { Job j(g, kQuick); j.start(Who::Lucia, want("mandy"), 0); for (int t = 1; t < 400 && j.phase() < Job::Phase::Settle; ++t) { g.tick(t); j.tick(t * 100); } CHECK(j.phase() == Job::Phase::Settle); }
        CHECK(g.requests.empty() && g.bodies.empty());
    }
    { // a piece in the list of now is not loaded any more: the game would drop it silently, and it could not be put back
        State s = start; s.find(kBaseLook)->kits.push_back({0x12345678});
        Fake g(s); g.resident.erase(0x12345678); Job j(g, kQuick); j.start(Who::Lucia, want("mandy"), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Stopped && g.truth == s && g.write_ticks.empty() && j.message().find("Load your last save") != std::string::npos);
    }
    { // it goes at the last moment
        State s = start; s.find(kBaseLook)->kits.push_back({0x12345678});
        Fake g(s); Job j(g, kQuick); const KitList body = g.body; j.start(Who::Lucia, want("mandy"), 0);
        run(g, j, [&](int) { if (j.phase() == Job::Phase::Write) g.resident.erase(0x12345678); if (j.phase() == Job::Phase::PutBack) g.resident.insert(0x12345678); });
        CHECK(j.phase() == Job::Phase::Stopped && g.truth == s && g.write_ticks.empty() && g.body == body);
    }
    { // a dancer with more than a hundred outfits: her head comes late, and the outfits without it are not kept
        struct Late : Fake { using Fake::Fake; int request(const Person& p, int a) override {
            if (std::string(p.id) != "s_f_y_aa_dancernine1nine_00_face5") return 0;
            requests[next] = {}; age[next] = 0;
            if (a >= 100) for (auto* l : {&p.face, &p.hair, &p.body}) for (Kit k : kits(*l)) requests[next].insert(k.id);
            return next++; } };
        Late g(start); Job j(g); j.start(Who::Lucia, want("s_f_y_aa_dancernine1nine_00_face5"), 0); std::size_t most = 0;
        run(g, j, [&](int) { most = std::max(most, g.requests.size()); });
        CHECK(j.phase() == Job::Phase::Done && most <= 4);
        if (j.phase() != Job::Phase::Done) std::printf("  late head: %s\n", j.message().c_str());
    }
}

static void other_character_or_save()
{
    const State start = clean(Who::Lucia);
    const Request r = want("s_f_y_aa_dancernine1nine_00_face5");
    { // another save is loaded while the look is being tried on: its person must not get the old body
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0);
        const State other = wearing(Who::Lucia, "mandy"); const KitList hers = Fake(other).body; int away = 0;
        run(g, j, [&](int) {
            if (j.phase() == Job::Phase::Settle && !away) { away = 5; g.is_ready = false; g.dressing = 0; g.truth = other; g.body = hers; }
            else if (away > 1 && --away == 1) g.is_ready = true;
        });
        CHECK(away && j.phase() == Job::Phase::Stopped && g.body == hers && g.truth == other && g.put_ons == 1);
    }
    { // the player switches to Jason right after the write: his wardrobe is not touched
        struct Switched : Fake { using Fake::Fake; bool remove_hair_row(Who w, uint32_t k) override { CHECK(is_ready); return Fake::remove_hair_row(w, k); } bool add_hair_row(Who w, uint32_t k) override { CHECK(is_ready); return Fake::add_hair_row(w, k); } };
        const State left = wearing(Who::Lucia, "s_f_y_aa_dancernine1nine_00_face5");
        Request u; u.kind = Request::Kind::Undo; u.before = &start; u.after = &left;
        for (const Request* q : {&r, static_cast<const Request*>(&u)}) {
            Switched g(q == &r ? start : left); Job j(g, kQuick); j.start(Who::Lucia, *q, 0);
            g.on_write = [&] { g.is_ready = false; };
            run(g, j); CHECK(j.phase() == Job::Phase::Done && !j.warnings().empty());
        }
    }
    { // the game writes the look that is only being tried on into the lists, without places: say it, do not call it "nothing changed"
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0); bool once = false;
        run(g, j, [&](int) { if (j.phase() == Job::Phase::Settle && !once && !g.dressing) { once = true; g.truth.find(kBaseLook)->kits = g.body; } });
        CHECK(once && j.phase() == Job::Phase::Broken && j.message().find("Don't save") != std::string::npos);
    }
}

// a custom head, hair and tattoo nobody knows are on. A list with two heads is a broken face
static void custom_hashes()
{
    const State own = clean(Who::Lucia);
    constexpr uint32_t head = 0x12345678, hair = 0x12345679, tattoo = 0x1234567a, jacket = 0x1234567b;
    State start = own;
    for (uint32_t slot : look_records(own)) {
        auto& l = start.find(slot)->kits;
        std::erase_if(l, [](Kit k) { return role_of(Who::Lucia, k.id) == Role::Head || role_of(Who::Lucia, k.id) == Role::Hair; });
        for (uint32_t k : {head, hair, tattoo}) l.push_back({k});
    }
    start.find(kWornRecord)->kits.push_back({jacket});
    const std::array<uint32_t, 4> all{head, hair, tattoo, jacket};
    for (int i = 0; i < 4; ++i) start.places[static_cast<std::size_t>(11 - i)] = all[static_cast<std::size_t>(i)];
    const std::vector<CustomHash> list{{head, kFace}, {hair, kHair}, {tattoo, kBody}, {jacket, 0}};
    for (const char* person : {static_cast<const char*>(nullptr), "s_f_y_aa_dancernine1nine_00_face5", "s_f_x_pg_stripclubdancers_00_face10", "vicki"}) for (bool saved_outfit : {false, true}) {
        Request r = person ? want(person) : Request{};
        if (!person) r.kind = Request::Kind::OwnLook;
        r.custom = list;
        State s = start;
        if (saved_outfit) { s.active = s.last = 0xfefd631d; s.find(0xfefd631d)->kits.clear(); } // an empty saved outfit is on: the game shows the worn one
        Fake g(s); if (saved_outfit) for (Kit k : s.find(kWornRecord)->kits) g.body.push_back(k);
        Job j(g, kQuick); j.start(Who::Lucia, r, 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Done && g.truth == j.after());
        if (j.phase() != Job::Phase::Done) { std::printf("  custom under %s: %s\n", person ? person : "own look", j.message().c_str()); for (auto& l : j.log()) std::printf("    %s\n", l.c_str()); }
        const int parts = person ? possible_parts(*find_person(Who::Lucia, person)) : kFace | kHair | kBody;
        for (auto [k, part] : {std::pair{head, int(kFace)}, {hair, int(kHair)}, {tattoo, int(kBody)}}) { // the dancers bring no body: the tattoo stays, as in SaveGarage
            const bool stays = !(parts & part);
            CHECK(in(g.body, k) == stays);
            for (uint32_t slot : look_records(g.truth)) CHECK(in(g.truth.find(slot)->kits, k) == stays);
            if (stays) CHECK(std::find(g.truth.places.begin(), g.truth.places.end(), k) != g.truth.places.end());
        }
        const bool jacket_stays = person && !(parts & kClothes); // Vicki brings her own clothes
        CHECK(in(g.truth.find(kWornRecord)->kits, jacket) == jacket_stays && in(g.body, jacket) == jacket_stays);
        for (uint32_t slot : look_records(g.truth)) CHECK(heads(Who::Lucia, g.truth.find(slot)->kits).size() == 1);
        // and the way back is exact, the unknown pieces included
        const State left = j.after(); Request u; u.kind = Request::Kind::Undo; u.before = &s; u.after = &left;
        for (uint32_t k : all) g.resident.insert(k);
        g.saves = 0; j.start(Who::Lucia, u, 0); run(g, j); CHECK(j.phase() == Job::Phase::Done && g.truth == s);
    }
    // their places: free again when no way back needs them, but never while an outfit that can't be read may still use them
    Request r; r.kind = Request::Kind::OwnLook; r.custom = list; r.before = &own;
    const Plan p = make_plan(start, r);
    CHECK(p.status == Status::Ready && p.places == own.places);
    State dark = start; dark.find(0xfefd631d)->readable = false;
    const Plan q = make_plan(dark, r);
    CHECK(q.status == Status::Ready && q.places == start.places && q.free.empty());
    r.custom.clear(); // without the list they are pieces Ace does not know: left in and left stored
    CHECK(after_plan(start, make_plan(start, r)).places == start.places);
}

static void slow_dressing_and_put_back()
{
    const State start = clean(Who::Lucia);
    const Request r = want("s_f_y_aa_dancernine1nine_00_face5");
    { // cancelled while the person is still dressing: the old body is really back, and nothing goes on during a save
        Fake g(start); const KitList body = g.body; Job j(g, kQuick); j.start(Who::Lucia, r, 0); bool once = false; int quiet = 0, ons = 0;
        run(g, j, [&](int) {
            if (j.phase() == Job::Phase::Settle && !once) { once = true; j.cancel(); g.is_saving = true; ons = g.put_ons; }
            if (once && ++quiet < 6) CHECK(g.put_ons == ons); else g.is_saving = false;
        });
        CHECK(once && j.phase() == Job::Phase::Stopped && g.body == body && g.truth == start && g.requests.empty() && g.bodies.empty());
    }
    { // a save that holds the same person is loaded while she is being tried on: that is no reason for "Don't save"
        const State other = wearing(Who::Lucia, "s_f_y_aa_dancernine1nine_00_face5"); const KitList hers = Fake(other).body;
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, r, 0); int away = 0;
        run(g, j, [&](int) {
            if (j.phase() == Job::Phase::Settle && !away) { away = 5; g.is_ready = false; g.dressing = 0; g.truth = other; g.body = hers; }
            else if (away > 1 && --away == 1) g.is_ready = true;
        });
        CHECK(away && j.phase() == Job::Phase::Stopped && g.truth == other && g.body == hers && g.put_ons == 1);
    }
    { // the same save is loaded in the middle of an Undo: the game has dressed her itself, with one small piece still missing
        const State left = wearing(Who::Lucia, "s_f_y_aa_dancernine1nine_00_face5");
        Request u; u.kind = Request::Kind::Undo; u.before = &start; u.after = &left;
        Fake g(left); KitList again = g.body; again.pop_back(); Job j(g, kQuick); j.start(Who::Lucia, u, 0); int away = 0;
        run(g, j, [&](int) {
            if (j.phase() == Job::Phase::Settle && !away) { away = 5; g.is_ready = false; g.dressing = 0; g.body = again; }
            else if (away > 1 && --away == 1) g.is_ready = true;
        });
        CHECK(away && j.phase() == Job::Phase::Stopped && g.truth == left && g.body == again && g.put_ons == 1 && g.write_ticks.empty());
    }
}

// A piece that would not show after a restart: the job puts everything back and says it. Small gaps are only in the log.
static bool in_places(const State& s, uint32_t k) { return std::find(s.places.begin(), s.places.end(), k) != s.places.end(); }
static void not_stored_in_full()
{
    const char* dancer = "s_f_x_pg_stripclubdancers_00_face10";
    const State start = clean(Who::Lucia);
    struct { uint32_t kit; Stored is; const char* says; } all[] = {
        {0x39c2df7a, Stored::WontShow, "Ace could not store the eyes completely. They would be gone after a restart. Nothing was changed."},
        {0xa21ba642, Stored::WontShow, "Ace could not store the head completely. It would be gone after a restart. Nothing was changed."},
        {0x9e2dd625, Stored::WontShow, "Ace could not store the hair completely. It would be gone after a restart. Nothing was changed."},
        {0x39c2df7a, Stored::Unreadable, "Ace can't check in this game version if the eyes are stored completely. Nothing was changed."}};
    for (auto& x : all) {
        Fake g(start); const KitList body = g.body; g.is = x.is; g.is_for = {x.kit};
        Job j(g, kQuick); j.start(Who::Lucia, want(dancer), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Stopped && j.message() == x.says && g.truth == start && g.body == body && g.write_ticks.size() == 1);
        if (j.message() != x.says) std::printf("  %s\n", j.message().c_str());
    }
    for (const Stored is : {Stored::Gaps, Stored::Unknown, Stored::Whole}) {
        Fake g(start); g.is = is; Job j(g, kQuick); j.start(Who::Lucia, want(dancer), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Done && g.truth == j.after());
        const auto told = [&](const std::vector<std::string>& l, const char* t) { return std::any_of(l.begin(), l.end(), [&](auto& s) { return s.find(t) != std::string::npos; }); };
        CHECK(told(j.log(), "small gaps") == (is == Stored::Gaps) && !told(j.warnings(), "complete") && !told(j.warnings(), "gap"));
    }
    { // something small can't be seen after a restart: a warning, the look stays
        Fake g(start); g.is = Stored::WontShow; g.is_for = {0xb5d23a86};
        Job j(g, kQuick); j.start(Who::Lucia, want(dancer), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Done && std::any_of(j.warnings().begin(), j.warnings().end(), [](auto& w) { return w == "Not stored completely: eyelashes. It may be gone after a restart."; }));
    }
    { // the same person over a broken save does not mend it, and Undo works from there, also when no head shows
        const State look = after_plan(start, make_plan(start, want(dancer)));
        Fake g(look); g.broken = {0x39c2df7a, 0xa21ba642}; g.forget();
        Job j(g, kQuick); j.start(Who::Lucia, want("s_f_y_aa_dancernine1nine_00_face5"), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Stopped); // no head to be seen: only Undo goes on from here
        g.broken = {0x39c2df7a}; g.body.push_back({0xa21ba642});
        j.start(Who::Lucia, want(dancer), 0); run(g, j);
        CHECK(j.message() == "The eyes in this save are not complete. Press Undo and save. Close the game and start it again. Then put the look on." && g.truth == look);
        g.broken.insert(0xa21ba642); g.forget();
        Request u; u.kind = Request::Kind::Undo; u.before = &start; u.after = &look;
        Fake g2(look); const KitList own = Fake(start).body; g2.broken = {0x39c2df7a, 0xa21ba642}; g2.forget();
        Job k(g2, kQuick); k.start(Who::Lucia, u, 0, &own); run(g2, k);
        CHECK(k.phase() == Job::Phase::Done && g2.truth == start);
        if (k.phase() != Job::Phase::Done) std::printf("  %s\n", k.message().c_str());
    }
}

// The game still holds the broken copy of a save that was loaded, or the eyes are only missing on screen
static void broken_in_the_game()
{
    const State start = clean(Who::Lucia);
    const Request dancer = want("s_f_x_pg_stripclubdancers_00_face10");
    const State look = after_plan(start, make_plan(start, dancer));
    { // no trying on, no "another face", nothing written, and a sentence that helps
        Fake g(start); const KitList body = g.body; g.broken = g.held_by_game = {0x39c2df7a};
        Job j(g, kQuick); j.start(Who::Lucia, dancer, 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Stopped && g.truth == start && g.body == body && g.put_ons == 0 && g.write_ticks.empty());
        CHECK(j.message() == "The game still has the incomplete eyes from a save you loaded. Nothing was changed. If you pressed Undo, save now. Then close the game, start it again and put the look on.");
    }
    { // a small piece is no reason to refuse
        Fake g(start); g.broken = g.held_by_game = {0xb5d23a86};
        Job j(g, kQuick); j.start(Who::Lucia, dancer, 0); run(g, j);
        CHECK(j.message().find("The game still has") == std::string::npos);
    }
    { // Undo never talks about "this person", or about another face
        Fake g(look); const KitList own = Fake(start).body; g.never_loads = true; g.broken_kind = "poll"; g.fault = Fault::StaysBroken;
        Request u; u.kind = Request::Kind::Undo; u.before = &start; u.after = &look;
        g.truth.places[5] = 0; std::erase_if(g.resident, [](uint32_t) { return true; });
        Job j(g, kQuick); j.start(Who::Lucia, u, 0, &own); run(g, j);
        CHECK(j.message().find("this person") == std::string::npos && j.message().find("another face") == std::string::npos);
        Fake h(look); h.broken_kind = "put_on"; h.fault = Fault::StaysBroken;
        Job k(h, kQuick); k.start(Who::Lucia, u, 0, &own); run(h, k);
        CHECK(k.phase() == Job::Phase::Stopped && k.message() == "The old look did not come on right. Nothing was changed. Try again.");
    }
    { // everything is stored and listed, and the person on screen has no eyes
        Fake g(look); std::erase_if(g.body, [](Kit k) { return k.id == 0x39c2df7a; });
        Job j(g, kQuick); j.start(Who::Lucia, dancer, 0); run(g, j);
        CHECK(j.message() == "This look is already on, but the eyes are not on screen. If you have saved, close the game and start it again." && g.truth == look);
        Fake h(look); Job k(h, kQuick); k.start(Who::Lucia, dancer, 0); run(h, k);
        CHECK(k.message() == "This look is already on.");
    }
    { // the eyes fell out of one list and off the person: the plan for the body has them, a hidden piece of hers does not come back
        State fell = look; for (auto& r : fell.records) if (r.slot == kBaseLook) std::erase_if(r.kits, [](Kit k) { return k.id == 0x39c2df7a; });
        fell.find(fell.active)->kits.push_back({0x39c2df7a});
        KitList body = Fake(look).body; std::erase_if(body, [](Kit k) { return k.id == 0x39c2df7a || k.id == 0x9a20772d; });
        const Plan p = make_plan(fell, dancer);
        const KitList will = planned_body(fell, p, body);
        CHECK(p.status != Status::NothingToDo && in(will, 0x39c2df7a) && !in(will, 0x9a20772d));
    }
}

// One piece in two places, as in a real save. The game's native never stores it a second time
static void twins()
{
    State start = clean(Who::Lucia);
    const Request dancer = want("s_f_x_pg_stripclubdancers_00_face10");
    uint32_t mine = 0; // a piece of the look that has a place, and is taken away for the dancer

    const State look0 = after_plan(clean(Who::Lucia), make_plan(clean(Who::Lucia), want("s_f_y_aa_dancernine1nine_00_face5")));
    start = look0; // another dancer is on, her head is stored twice
    for (std::size_t i = 0; i < start.places.size(); ++i) if (start.places[i] == 0xaec9b72f) mine = start.places[i];
    CHECK(mine);
    int room = -1, there = -1;
    for (int i = 3; i < 22; ++i) if (!start.places[static_cast<std::size_t>(i)]) room = i; else if (start.places[static_cast<std::size_t>(i)] == mine) there = i;
    start.places[static_cast<std::size_t>(room)] = mine;
    for (int i = 3; i < 22; ++i) if (!start.places[static_cast<std::size_t>(i)]) start.places[static_cast<std::size_t>(i)] = 0x66660000u + static_cast<uint32_t>(i); // no other room
    Fake g(start); const KitList body = g.body;
    Job j(g, kQuick); j.start(Who::Lucia, dancer, 0); run(g, j);
    CHECK(j.phase() == Job::Phase::Done && g.truth.places != start.places);
    if (j.phase() != Job::Phase::Done) { std::printf("  %s\n", j.message().c_str()); return; }
    const State look = g.truth;
    Request u; u.kind = Request::Kind::Undo; u.before = &start; u.after = &look;
    g.saves = 0; j.start(Who::Lucia, u, 0, &body); run(g, j);
    CHECK(j.phase() == Job::Phase::Done && only_a_twin_gone(g.truth, start) && in_places(g.truth, mine) && in(g.body, mine));
    if (j.phase() != Job::Phase::Done) std::printf("  %s\n", j.message().c_str());
    CHECK(std::count(g.truth.places.begin(), g.truth.places.end(), mine) == 1 && (g.truth.places[static_cast<std::size_t>(there)] == mine || g.truth.places[static_cast<std::size_t>(room)] == mine));
    // both copies had to go: the way back stores one of them, and that is enough
    State after = look; after.places[static_cast<std::size_t>(there)] = after.places[static_cast<std::size_t>(room)] = 0;
    Request both; both.kind = Request::Kind::Undo; both.before = &start; both.after = &after;
    Fake h(after); Job back(h, kQuick); back.start(Who::Lucia, both, 0, &body); run(h, back);
    CHECK(back.phase() == Job::Phase::Done && std::count(h.truth.places.begin(), h.truth.places.end(), mine) == 1 && only_a_twin_gone(h.truth, start) && in(h.body, mine));
    // one step refused: put back, and no alarm about the copy that can't be stored twice
    int calls = 0; { Fake a(start); Job k(a, kQuick); k.start(Who::Lucia, dancer, 0); run(a, k); calls = a.count; }
    for (int at = 1; at <= calls; ++at) {
        Fake a(start); a.fail_at = at; a.fault = Fault::SaysNo;
        Job k(a, kQuick); k.start(Who::Lucia, dancer, 0); run(a, k);
        if (k.phase() == Job::Phase::Broken && a.failed_kind == "stored_piece") continue; // too little room, and the old piece is out of the game already: then it says "Don't save"
        CHECK(k.phase() != Job::Phase::Broken && (k.phase() != Job::Phase::Stopped || only_a_twin_gone(a.truth, start)));
        if (k.phase() == Job::Phase::Broken) std::printf("  broken: call %d %s\n", at, a.failed_kind.c_str());
    }
    // a piece an outfit needs is really gone: not taken for a twin. One that nothing needs may go
    CHECK(only_a_twin_gone(start, start));
    int needed = 0, spare = 0;
    for (std::size_t i = 0; i < start.places.size(); ++i) if (const uint32_t k = start.places[i]; k && k != mine) {
        State other = start; other.places[i] = 0;
        const bool used = !nothing_needs(start, k);
        ++(used ? needed : spare);
        CHECK(only_a_twin_gone(other, start) == !used);
        if (!used) { State carried = start; carried.carried = {k}; CHECK(!only_a_twin_gone(other, carried)); carried = start; carried.other_uses = {k}; CHECK(!only_a_twin_gone(other, carried)); }
    }
    CHECK(needed && spare);
}

// All room is taken by pieces nothing uses, and the game refuses one piece. That must neither end in "Don't save" nor close the way back
static void spare_pieces_refused()
{
    struct Refuses : Fake { std::set<uint32_t> no; using Fake::Fake; bool store(Who w, int place, uint32_t kit) override { return !no.contains(kit) && Fake::store(w, place, kit); } };
    const State plain = clean(Who::Lucia);
    State full = plain; // somebody was put on and taken off again: the pieces are still stored
    full.places = after_plan(plain, make_plan(plain, want("s_f_x_pg_stripclubdancers_00_face10"))).places;
    for (int i = 2; i < 22; ++i) if (!full.places[static_cast<std::size_t>(i)]) full.places[static_cast<std::size_t>(i)] = 0x66660000u + static_cast<uint32_t>(i);
    full.other_uses = {}; for (uint32_t k : full.places) if (k >> 16 == 0x6666) full.other_uses.push_back(k); // these are needed
    const Request nine = want("s_f_y_aa_dancernine1nine_00_face5");
    std::vector<uint32_t> taken, brought;
    { Refuses g(full); Job j(g, kQuick); j.start(Who::Lucia, nine, 0); run(g, j); CHECK(j.phase() == Job::Phase::Done); for (auto& s : j.plan().store) if (s.was) { taken.push_back(s.was); brought.push_back(s.kit); } }
    CHECK(taken.size() > 1);
    for (const uint32_t bad : brought) { // the new person can't be stored
        Refuses g(full); g.no = {bad}; const KitList body = g.body;
        Job j(g, kQuick); j.start(Who::Lucia, nine, 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Stopped && g.truth.records == full.records && g.truth.active == full.active && g.body == body);
        CHECK(j.message().find("The old look is back.") != std::string::npos && j.message().find("Don't save") == std::string::npos);
        const auto gone = std::count_if(full.places.begin(), full.places.end(), [&](uint32_t k) { return k && !in_places(g.truth, k); });
        CHECK((gone == 1) == (j.message().find(" One stored piece that no outfit uses is gone.") != std::string::npos));
        CHECK((gone > 1) == (j.message().find(" " + std::to_string(gone) + " stored pieces that no outfit uses are gone.") != std::string::npos));
        for (uint32_t k : full.other_uses) CHECK(in_places(g.truth, k));
    }
    for (const uint32_t bad : taken) { // Undo: what nothing uses can't be stored again
        Refuses g(full); const KitList body = g.body;
        Job j(g, kQuick); j.start(Who::Lucia, nine, 0); run(g, j);
        const State left = j.after();
        g.no = {bad}; g.saves = 0;
        Request u; u.kind = Request::Kind::Undo; u.before = &full; u.after = &left;
        j.start(Who::Lucia, u, 0, &body); run(g, j);
        CHECK(j.phase() == Job::Phase::Done && g.truth.records == full.records && g.body == body && g.truth == j.after() && !in_places(g.truth, bad));
        CHECK(std::any_of(j.warnings().begin(), j.warnings().end(), [](auto& w) { return w.find("could not go back into its place") != std::string::npos; }));
        if (j.phase() != Job::Phase::Done) std::printf("  %s\n", j.message().c_str());
    }
    { // but a piece an outfit needs still stops it
        State used = full; used.find(kBaseLook)->kits.push_back({taken[0]});
        Refuses g(used); Job j(g, kQuick); j.start(Who::Lucia, nine, 0); run(g, j);
        if (j.phase() == Job::Phase::Done && !in_places(j.after(), taken[0])) {
            const State left = j.after(); g.no = {taken[0]}; g.saves = 0;
            Request u; u.kind = Request::Kind::Undo; u.before = &used; u.after = &left;
            j.start(Who::Lucia, u, 0); run(g, j);
            CHECK(j.phase() != Job::Phase::Done && g.truth == left);
        } else CHECK(j.phase() != Job::Phase::Broken);
    }
}

// The character can't be changed for a long time while a piece is out of its place (a mission): it says so, does not count that
// time as a failed search, and a new Keeper puts it right
static void keeper_cut_short()
{
    const State start = clean(Who::Lucia), look = after_plan(start, make_plan(start, want("s_f_x_pg_stripclubdancers_00_face10")));
    const uint32_t eyes = 0x39c2df7a;
    using R = Keeper::Result;
    for (const int pause : {700, 3'000}) { // 70 s: goes on by itself. 300 s: ends
        Fake g(look); g.broken = {eyes}; g.forget();
        auto k = std::make_unique<Keeper>(g, look, 0, 20'000);
        int t = 1;
        for (; t < 4'000 && in_places(g.truth, eyes); ++t) { g.tick(t); CHECK(k->tick(t * 100) == R::Busy); }
        CHECK(!in_places(g.truth, eyes));
        g.is_ready = false;
        for (const int end = t + pause; t < end; ++t) { g.tick(t); k->tick(t * 100); }
        g.is_ready = true;
        if (pause > 2'000) {
            CHECK(k->tick(t * 100) == R::StillMissing && k->message().find("Don't save") != std::string::npos);
            k = std::make_unique<Keeper>(g, look, t * 100, 20'000);
        }
        for (const int end = t + 3'000; t < end && k->tick(t * 100) == R::Busy; ++t) g.tick(t);
        CHECK(k->tick(t * 100) == R::Repaired && no_rows(g.truth, look) && in(g.body, eyes));
        if (!no_rows(g.truth, look)) for (auto& l : k->log()) std::printf("    %s\n", l.c_str());
    }
}

// Two pieces are broken, and the game lets go of only one of them; or a place lost its piece
static void keeper_mixed()
{
    const State start = clean(Who::Lucia), look = after_plan(start, make_plan(start, want("s_f_x_pg_stripclubdancers_00_face10")));
    const uint32_t eyes = 0x39c2df7a, head = 0xa21ba642;
    const auto at = [&](uint32_t k) { return static_cast<std::size_t>(std::find(look.places.begin(), look.places.end(), k) - look.places.begin()); };
    using R = Keeper::Result;
    const auto go = [&](Fake& g) { auto k = std::make_unique<Keeper>(g, look, 0, 20'000); int saves_without = 0; g.on_write = [&g] {}; for (int t = 1; t < 4'000 && k->tick(t * 100) == R::Busy; ++t) { g.tick(t); if (!in_places(g.truth, eyes)) ++saves_without; } return std::pair{std::move(k), saves_without}; };
    for (int stuck = 0; stuck < 2; ++stuck) {
        Fake g(look); g.broken = {eyes, head}; g.held_by_game = {stuck ? eyes : head}; g.forget();
        auto [k, without] = go(g);
        CHECK(k->tick(1'000'000) == R::StillMissing && no_rows(g.truth, look));
        CHECK(g.broken == std::set<uint32_t>{stuck ? eyes : head});                       // the other one is whole again
        CHECK(!stuck || without == 0);                                                     // what can't be helped is never away between two ticks
        CHECK(k->message().find("Undo and save. Close the game and start it again.") != std::string::npos);
    }
    { // both stay: not one tick in which a save would miss them
        Fake g(look); g.broken = g.held_by_game = {eyes, head}; g.forget();
        auto [k, without] = go(g);
        CHECK(k->tick(1'000'000) == R::StillMissing && without == 0 && no_rows(g.truth, look));
    }
    { // saved in the moment in which the place was empty
        Fake g(look); g.truth.places[at(eyes)] = 0; for (auto& r : g.truth.records) std::erase_if(r.kits, [&](Kit k) { return k.id == eyes; }); std::erase_if(g.body, [&](Kit k) { return k.id == eyes; });
        auto [k, without] = go(g); (void)without;
        CHECK(k->tick(1'000'000) == R::Repaired && no_rows(g.truth, look) && in(g.body, eyes));
        if (!no_rows(g.truth, look)) for (auto& l : k->log()) std::printf("    %s\n", l.c_str());
    }
    { // nothing of the look is stored: another save. Nothing is stored into it
        Fake g(start);
        auto [k, without] = go(g); (void)without;
        CHECK(g.truth.places == start.places);
    }
}

// The Keeper after the load of such a save: a full copy again, or the honest sentence. In every way it can fail, too.
static void keeper_and_broken_pieces()
{
    const State start = clean(Who::Lucia), look = after_plan(start, make_plan(start, want("s_f_x_pg_stripclubdancers_00_face10")));
    using R = Keeper::Result;
    using Each = std::function<void(int, Keeper&)>;
    const auto go = [&look](Fake& g, const Each& each = Each()) {
        auto k = std::make_unique<Keeper>(g, look, 0, 20'000);
        for (int t = 1; t < 4'000 && k->tick(t * 100) == R::Busy; ++t) { g.tick(t); if (each) each(t, *k); }
        return k;
    };
    const auto shown = [](Fake& g, uint32_t k) { return in(g.body, k); };
    for (const std::set<uint32_t>& bad : {std::set<uint32_t>{0x39c2df7a}, std::set<uint32_t>{0x39c2df7a, 0xa21ba642}}) for (int how = 0; how < 7; ++how) {
        Fake g(look); g.broken = bad; g.forget();
        if (how == 1) g.held_by_game = bad;                       // somebody else has it: the broken copy stays
        if (how == 2) g.never_loads = true;
        if (how == 3) for (auto& r : g.truth.records) if (r.slot == kBaseLook) std::erase_if(r.kits, [](Kit k) { return k.id == 0x39c2df7a; }); // and gone from a list, as seen in the game
        if (how == 4) { g.broken_kind = "put_on"; g.fault = Fault::StaysBroken; }
        if (how == 5) { g.broken_kind = "request"; g.fault = Fault::StaysBroken; }
        const auto k = go(g, [&](int t, Keeper&) { if (how == 6) g.is_saving = t > 11 && t < 60; });
        const auto r = k->tick(1'000'000);
        CHECK(r != R::Busy);
        const bool good = how == 0 || how == 3 || how == 6;
        CHECK(r == (good ? R::Repaired : R::StillMissing));
        for (uint32_t b : bad) CHECK(shown(g, b) == good);
        if (good) { CHECK(no_rows(g.truth, look) && k->shows() && k->replaced().size() == bad.size() && k->message().find("again in full") != std::string::npos); }
        else CHECK(k->message().find("Undo") != std::string::npos && k->message().find("put it back") == std::string::npos && !k->missing().empty());
        if (how == 1) CHECK(no_rows(g.truth, look) && k->why() == Keeper::Why::NotComplete); // as it was found
        if (how == 4) CHECK(k->why() == Keeper::Why::NotShown);
        if (how == 2 || how == 5) CHECK(k->message().find("Don't save. Load this save again") != std::string::npos); // the piece is out of the game now
        if ((r == R::Repaired) != good) { std::printf("  way %d: %s\n", how, k->message().c_str()); for (auto& l : k->log()) std::printf("    %s\n", l.c_str()); }
    }
    { // nobody is known who wears it: nothing is touched
        State odd = look; for (auto& r : odd.records) for (Kit& x : r.kits) if (x.id == 0x39c2df7a) x.id = 0x7e57ab1e; for (auto& p : odd.places) if (p == 0x39c2df7a) p = 0x7e57ab1e;
        Fake g(odd); g.broken = {0x7e57ab1e}; g.forget();
        Keeper k(g, odd, 0, 20'000); auto r = R::Busy; for (int t = 1; t < 900 && r == R::Busy; ++t) { g.tick(t); r = k.tick(t * 100); }
        CHECK(r == R::StillMissing && g.truth == odd && g.write_ticks.empty() && k.why() == Keeper::Why::NotComplete);
    }
    { // every single call fails once, in each way: it ends, and only says "repaired" when the person has the eyes
        int calls = 0;
        { Fake g(look); g.broken = {0x39c2df7a}; g.forget(); go(g); calls = g.count; }
        CHECK(calls > 100);
        for (const Fault f : {Fault::SaysNo, Fault::LiesYes, Fault::StaysBroken}) for (int at = 1; at <= calls; ++at) {
            Fake g(look); g.broken = {0x39c2df7a}; g.forget(); g.fail_at = at; g.fault = f;
            const auto k = go(g); const auto r = k->tick(1'000'000);
            CHECK(r != R::Busy);
            if (r == R::Busy) std::printf("  busy: fault %d at %d %s\n", static_cast<int>(f), at, g.failed_kind.c_str());
            const bool lying = f != Fault::SaysNo && (g.failed_kind == "stored_piece" || g.failed_kind == "ready" || g.failed_kind == "saving"); // an answer nobody can see through
            if (r == R::Repaired) CHECK(shown(g, 0x39c2df7a) && no_rows(g.truth, look));
            if (r == R::Right && !lying) CHECK(g.failed_kind == "stored_piece"); // the one question about it was refused
        }
    }
    { // the calls are all let go of
        Fake g(look); g.broken = {0x39c2df7a}; g.forget(); go(g).reset(); CHECK(g.requests.empty() && g.bodies.empty());
    }
}

static void ask_again()
{
    State tight = clean(Who::Lucia); for (int i = 0; i < kPlaces; ++i) if (i < 4 || i > 7) tight.places[i] = 0x66660000u + static_cast<uint32_t>(i);
    Fake g(tight); Job j(g, kQuick); j.start(Who::Lucia, want("s_f_y_aa_dancernine1nine_00_face5"), 0);
    int asked = 0; auto before = j.phase();
    for (int t = 1; t < 400 && j.busy(); ++t) {
        g.tick(t);
        if (j.phase() == Job::Phase::Ask) { ++asked; if (asked == 1) g.truth.places[7] = 0x66660007u; j.answer(asked == 1); } // meanwhile a place was taken: one more piece will go
        before = j.phase(); j.tick(t * 100);
    }
    CHECK(asked == 2 && j.phase() == Job::Phase::Stopped && g.write_ticks.empty());
}

// ---- what the game itself does as its answer to a new look ----------------------------------------------------------------
// Seen in the real game: after a new hairstyle Ace said "Something changed in the meantime", and the save shows the
// game's own copy of the look made anew, with the hair in another version. After a new cap the game had written it into place 0.
struct Answer { const char* name; std::function<void(Fake&)> does; };
static std::vector<Answer> answers()
{
    const auto version = [](KitList& l) { for (Kit& k : l) for (Who w : {Who::Lucia, Who::Jason}) if (role_of(w, k.id) == Role::Hair || role_of(w, k.id) == Role::Brows) k.state = 0x5981c47e; };
    const auto copy_look = [=](Fake& g, uint32_t slot) { KitList l = g.truth.find(kBaseLook)->kits; std::reverse(l.begin(), l.end()); version(l); g.truth.find(slot)->kits = l; };
    std::vector<Answer> l{
        {"the copy of the look is made anew", [=](Fake& g) { copy_look(g, 0x2750d0b2); }},
        {"another copy of the look is made", [=](Fake& g) { copy_look(g, 0x13cbed55); }},
        {"the hair of the base look in another version", [=](Fake& g) { version(g.truth.find(kBaseLook)->kits); }},
        {"the hair list", [](Fake& g) { g.truth.hair_rows.push_back(0x55550007); }},
        {"the last outfit", [](Fake& g) { g.truth.last = g.truth.last == 0xfefd631d ? kWornRecord : 0xfefd631d; }},
        {"the outfit that is on, with the same in it", [](Fake& g) { const uint32_t other = g.truth.active == 0xfefd631d ? kWornRecord : 0xfefd631d; g.truth.find(other)->kits = g.truth.find(g.truth.active)->kits; g.truth.active = g.truth.last = other; }},
        {"a hat in place 0", [](Fake& g) { g.truth.places[0] = 0x55550001; }},
        {"glasses in place 1", [](Fake& g) { g.truth.places[1] = 0x55550002; }},
        {"headphones in place 22", [](Fake& g) { g.truth.places[22] = 0x55550003; }},
        {"a carried pair of glasses", [](Fake& g) { for (int i : {11, 10, 9, 8}) if (!g.truth.places[i]) { g.truth.places[i] = 0x55550004; break; } }}};
    l.push_back({"all of that at once", [l](Fake& g) { for (auto& a : l) if (std::string(a.name).find("outfit") == std::string::npos) a.does(g); }});
    return l;
}
static void the_game_answers()
{
    using Phase = Job::Phase;
    struct Case { Who who; const char *before, *person; int parts = -1; bool outfit = false; };
    int refused = 0, tried = 0, roomless = 0;
    for (auto& c : {Case{Who::Lucia, nullptr, "s_f_y_aa_dancernine1nine_00_face5"}, {Who::Lucia, nullptr, "vicki"}, {Who::Lucia, "mandy", "andrea"}, {Who::Lucia, nullptr, "vicki", kHair}, {Who::Lucia, nullptr, "vicki", kFace}, {Who::Lucia, nullptr, "vicki", kFace | kHair, true},
                    {Who::Jason, nullptr, "hitman"}, {Who::Jason, "hitman", "tal_kb"}, {Who::Jason, nullptr, "yago_jimenez", -1, true}, {Who::Lucia, "vicki", nullptr}, {Who::Jason, "hitman", nullptr}}) for (auto& a : answers()) for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) {
        const State first = clean(c.who);
        State start = wearing(c.who, c.before);
        const State left = start;
        const bool own_state = c.person != nullptr;
        if (own_state) start.find(0x2750d0b2)->kits.push_back({0x77777777}); // the game drops such pieces when it makes the copy anew
        if (c.outfit) start.active = start.last = 0xfefd631d;
        Request r = c.person ? want(c.person, c.parts) : Request{};
        if (!c.person) { r.kind = Request::Kind::Undo; r.before = &first; r.after = &left; }
        Fake g(start); Job j(g, kQuick);
        j.start(c.who, r, 0);
        bool once = false, differs = false; State then; int when = 0;
        run(g, j, [&](int t) { if (j.phase() == at && !once) { once = true; when = t; const State was = g.truth; a.does(g); then = g.truth; differs = !(then == was); } });
        ++tried;
        refused += j.message().find("Something changed") != std::string::npos;
        // what the game wrote can leave less room than the player was told: that is not followed, but asked again or stopped
        const Plan was = make_plan(start, r), is = make_plan(then, r);
        if (at != Phase::Dress && (is.status != Status::Ready || is.will_not_stay.size() > was.will_not_stay.size())) {
            ++roomless;
            CHECK(once && j.phase() == Phase::Stopped && g.write_ticks.empty() && std::any_of(j.log().begin(), j.log().end(), [](auto& x) { return x.rfind("stops: the same look does not fit any more, ", 0) == 0; }));
            continue;
        }
        const bool good = once && j.phase() == Phase::Done && no_rows(g.truth, j.after()) && g.write_ticks.size() == 1;
        CHECK(good);
        if (!good) { if (g_failed < 12) { std::printf("  %s, %s, %d: %s\n", c.person ? c.person : "undo", a.name, static_cast<int>(at), j.message().c_str()); for (auto& l : j.log()) std::printf("    %s\n", l.substr(0, 300).c_str()); } continue; }
        if (differs && at == Phase::Write) CHECK(*g.write_ticks.begin() >= when + kQuick.settle / 100); // it waits if more comes: never in the tick after
        CHECK(!differs || std::any_of(j.log().begin(), j.log().end(), [](auto& x) { return x.rfind("changed ", 0) == 0 && x.find(": ") != std::string::npos; }));
        if (!differs) std::printf("  nothing to change: %s, %s\n", c.person ? c.person : "undo", a.name);
        for (int i = 0; i < kPlaces; ++i) if (then.places[i] != start.places[i]) CHECK(g.truth.places[i] == then.places[i]); // nothing the game wrote is taken
        const auto had = heads(c.who, g.truth.find(kBaseLook)->kits), should = c.person ? c.parts == kHair ? heads(c.who, start.find(kBaseLook)->kits) : heads(c.who, kits(find_person(c.who, c.person)->face)) : heads(c.who, first.find(kBaseLook)->kits);
        CHECK(had == should && heads(c.who, g.body) == should);
        if (had != should || heads(c.who, g.body) != should) { std::printf("  other head: %s, %s, %d: %s\n", c.person ? c.person : "undo", a.name, static_cast<int>(at), j.message().c_str()); for (auto& l : j.log()) std::printf("    %s\n", l.substr(0, 300).c_str()); }
        for (auto& w : j.warnings()) CHECK(w.find("You changed the look since") == std::string::npos);                       // the player did not
        if (!c.person) {
            if (then.last != start.last) CHECK(g.truth.last == then.last); // Undo leaves alone what the game wrote meanwhile
            continue;
        }
        const State after = j.after(), before = j.before(); // and Undo still finds the way back
        Request u; u.kind = Request::Kind::Undo; u.before = &before; u.after = &after;
        const Plan p = make_plan(after, u);
        CHECK(p.status == Status::Ready);
        const State back = after_plan(after, p);
        CHECK(heads(c.who, back.find(kBaseLook)->kits) == heads(c.who, start.find(kBaseLook)->kits));
        for (int i : {0, 1, 22}) CHECK(back.places[i] == then.places[i]);
    }
    std::printf("  the game changes something itself: %d times, %d refused, %d of them because less room is left\n", tried, refused, roomless);
    CHECK(roomless > 0 && roomless < tried / 20);

    const std::vector<Answer> real{ // not the game's: it stops, writes nothing, and the log says what it was
        {"other clothes", [](Fake& g) { g.truth.find(kWornRecord)->kits.pop_back(); }},
        {"another outfit", [](Fake& g) { g.truth.active = g.truth.last = 0xfefd631d; }},
        {"another person", [](Fake& g) { g.truth.find(kBaseLook)->kits = wearing(Who::Lucia, "andrea").find(kBaseLook)->kits; }},
        {"clothes in a list that is not on", [](Fake& g) { g.truth.find(0xfefd631d)->kits.push_back({0x55550009}); }}, // with a saved outfit on this is the worn list, and Ace would write over it
        {"another save", [](Fake& g) { g.truth = wearing(Who::Lucia, "mandy"); }}};
    for (auto& a : real) for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) {
        const State start = clean(Who::Lucia);
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, want("vicki"), 0);
        bool once = false; State then;
        run(g, j, [&](int) { if (j.phase() == at && !once) { once = true; a.does(g); then = g.truth; } });
        CHECK(once && (j.phase() == Phase::Stopped) && g.write_ticks.empty() && g.truth == then && j.message().find("Something changed") != std::string::npos);
        if (j.phase() != Phase::Stopped) std::printf("  %s: %s\n", a.name, j.message().c_str());
        const std::string name = a.name; // the lists are others now, the old look is still on the screen: it says so
        if (at == Phase::Write && (name == "other clothes" || name == "another outfit" || name == "another person")) { const bool told = j.message().find("Change clothes once to see the new ones.") != std::string::npos; CHECK(told); if (!told) std::printf("  %s, on the screen: %s\n", a.name, j.message().c_str()); }
        CHECK(std::any_of(j.log().begin(), j.log().end(), [](auto& x) { return x.rfind("changed ", 0) == 0; }));
    }
    { // a stored piece loses its place: one that an outfit needs is no answer of the game's, one that nothing needs may go
        for (const bool needed : {true, false}) for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) {
            State start = clean(Who::Lucia);
            start.places[15] = 0x55550009; if (needed) start.find(0xfefd631d)->kits.push_back({0x55550009});
            Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, want("vicki"), 0);
            bool once = false;
            run(g, j, [&](int) { if (j.phase() == at && !once) { once = true; g.truth.places[15] = 0; } });
            CHECK(once && j.phase() == (needed ? Phase::Stopped : Phase::Done) && g.write_ticks.empty() == needed);
            if (j.phase() != (needed ? Phase::Stopped : Phase::Done)) std::printf("  a place is lost, needed %d: %s\n", needed, j.message().c_str());
        }
    }
    for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) { // while Undo works the game stores somebody's face piece that no outfit has. Undo may not take it out
        const State before = clean(Who::Lucia), after = wearing(Who::Lucia, "andrea");
        const uint32_t head = *heads(Who::Lucia, kits(find_person(Who::Lucia, "vicki")->face)).begin();
        Request u; u.kind = Request::Kind::Undo; u.before = &before; u.after = &after;
        Fake g(after); Job j(g, kQuick); j.start(Who::Lucia, u, 0);
        int place = -1;
        run(g, j, [&](int) { if (j.phase() == at && place < 0) for (int i = 2; i < 22; ++i) if (!g.truth.places[i] && !before.places[i]) { g.truth.places[place = i] = head; break; } });
        const bool good = place > 1 && j.phase() == Phase::Done && g.truth.places[place] == head && heads(Who::Lucia, g.body) == heads(Who::Lucia, before.find(kBaseLook)->kits);
        CHECK(good); if (!good) std::printf("  a face stored meanwhile, place %d: %s\n", place, j.message().c_str());
    }
    // Undo brings a person back whose pieces have kept their places, and meanwhile the game takes one of these places. No outfit needs the
    // piece at that moment, but the look that comes back does: it gets another place, or Undo stops. Never on without a place and no word
    for (const char* who : {"vicki", "andrea"}) for (const uint32_t into : {0u, 0x5555000bu}) for (const bool full : {false, true}) for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) {
        const State first = clean(Who::Lucia), before = wearing(Who::Lucia, who);
        State after = before; after.records = first.records;
        int place = -1; for (int i = 2; i < 22; ++i) if (!first.places[i] && before.places[i] && place < 0) place = i;
        if (place < 0) { CHECK(false); continue; }
        const uint32_t piece = before.places[place];
        State start = after;
        if (full) for (int i = 2; i < 22; ++i) if (!start.places[i]) start.places[i] = 0x66660000u + static_cast<uint32_t>(i);
        State b = before, a = start; b.places = start.places;
        Request u; u.kind = Request::Kind::Undo; u.before = &b; u.after = &a;
        Fake g(start); Job j(g, kQuick); j.start(Who::Lucia, u, 0);
        bool once = false;
        run(g, j, [&](int) { if (j.phase() == at && !once) { once = true; g.truth.places[place] = into; } });
        const bool has_place = std::find(g.truth.places.begin(), g.truth.places.end(), piece) != g.truth.places.end();
        const bool good = once && (into ? g.truth.places[place] == into : true) && (j.phase() == Phase::Done ? has_place && in(g.truth.find(kBaseLook)->kits, piece) : j.phase() == Phase::Stopped && g.write_ticks.empty());
        bool room = !into; for (int i = 2; i < 22; ++i) room = room || !b.places[i]; // vicki needs all of them
        const bool as_it_should = good && j.phase() == (room ? Phase::Done : Phase::Stopped);
        CHECK(as_it_should);
        if (!as_it_should) std::printf("  undo to %s, place %d of %08x gets %08x, full %d, %d: %s\n", who, place, piece, into, full, static_cast<int>(at), j.message().c_str());
    }
    { // which lists the game may write: a copy of the look has a head in it, and nothing that is only being tried on
        const State was = clean(Who::Lucia);
        State is = was; KitList& copy = is.find(0x2750d0b2)->kits; copy = was.find(kBaseLook)->kits;
        CHECK(only_the_game(was, is, {}));
        std::erase_if(copy, [](Kit k) { return role_of(Who::Lucia, k.id) == Role::Head || role_of(Who::Lucia, k.id) == Role::Eyes; });
        CHECK(!only_the_game(was, is, {}));
        is = was; is.find(0x2750d0b2)->kits.push_back({0x55550008});
        CHECK(!only_the_game(was, is, {{0x55550008}}) && !only_the_game(was, is, {}));
        State bare = was; const Kit last = bare.find(kBaseLook)->kits.back(); // in the base look, not on the person before: Ace has just put it on
        std::erase_if(bare.find(0x2750d0b2)->kits, [&](Kit k) { return k.id == last.id; });
        is = bare; is.find(0x2750d0b2)->kits = bare.find(kBaseLook)->kits;
        CHECK(!only_the_game(bare, is, {last}) && only_the_game(bare, is, {}));
    }
    { // the game makes its copy anew and takes the new clothes off again
        const State start = clean(Who::Lucia);
        Fake g(start); const KitList body = g.body; Job j(g, kQuick); j.start(Who::Lucia, want("vicki", kClothes), 0);
        bool once = false;
        run(g, j, [&](int) { if (j.phase() == Phase::Write && !once) { once = true; answers()[0].does(g); g.body = body; } });
        CHECK(once && j.phase() == Phase::Stopped && g.write_ticks.empty());
        CHECK(std::any_of(j.log().begin(), j.log().end(), [](auto& x) { return x.rfind("stops: the new look is off again", 0) == 0; }));
    }
    { // it never stops changing: a few times, then the old look is back
        const State start = clean(Who::Lucia);
        Fake g(start); const KitList body = g.body; Job j(g, kQuick); j.start(Who::Lucia, want("vicki"), 0);
        uint32_t n = 0;
        run(g, j, [&](int) { if (j.phase() == Phase::Write) for (Kit& k : g.truth.find(0x2750d0b2)->kits) k.state = ++n; });
        CHECK(j.phase() == Phase::Stopped && g.write_ticks.empty() && g.body == body && g.requests.empty() && j.message().find("Something changed") != std::string::npos);
    }
}

// Clothes of a person with a hat or glasses in them. The game writes what is worn into place 0 or 1 itself. It works when Ace knows that
// before (worn_place) and when it only sees it afterwards
static void hats()
{
    using Phase = Job::Phase;
    int seen = 0;
    for (auto& p : people()) {
        if (!p.has(kPClothes) || !p.model_key || seen >= 12) continue;
        uint32_t hat = 0; // any one piece of the clothes that needs a place can play the hat: this test has no item list
        const auto skin = [&](uint32_t k) { for (auto* l : {&p.face, &p.hair, &p.body}) if (in(kits(*l), k)) return true; return false; }; // no person of the list has a hat there
        for (Kit k : part_kits(p, Group::Clothes)) if (needs_place(p.who, k.id) && role_of(p.who, k.id) == Role::None && !skin(k.id)) hat = k.id;
        if (!hat) continue;
        const State start = clean(p.who);
        const Request r = want(p.id, kClothes);
        if (make_plan(start, r).status != Status::Ready) continue;
        ++seen;
        for (const bool known : {true, false}) {
            Fake g(start); g.hats = {{hat, 0}, {start.places[0], 0}}; g.resident.insert(start.places[0]);
            const KitList body = g.body;
            Request one = r;
            if (known) one.game_keeps = {hat};
            Job j(g, kQuick); j.start(p.who, one, 0); run(g, j);
            CHECK(j.phase() == Phase::Done && g.truth.places[0] == hat && no_rows(g.truth, j.after()) && in(g.body, hat));
            if (j.phase() != Phase::Done) { std::printf("  %s: %s\n", p.id, j.message().c_str()); for (auto& l : j.log()) std::printf("    %s\n", l.substr(0, 300).c_str()); continue; }
            for (auto& rec : g.truth.records) { CHECK(!in(rec.kits, hat)); if (in(rec.kits, hat)) { std::printf("  in an outfit: %s, %08x, known %d, before %d, in %08x\n", p.id, hat, known, in(start.find(rec.slot)->kits, hat), rec.slot); for (auto& l : j.log()) std::printf("    %s\n", l.substr(0, 300).c_str()); } }
            CHECK(std::count(g.truth.places.begin(), g.truth.places.end(), hat) == 1);
            CHECK(std::any_of(j.warnings().begin(), j.warnings().end(), [](auto& w) { return w.find("After loading, put 0x") == 0; }));
            // Undo: the old hat was only in the items menu. It is worn for a moment, so that the game has it there again
            const State before = j.before(), after = j.after();
            CHECK(before.places[0] == start.places[0]);
            Request u; u.kind = Request::Kind::Undo; u.before = &before; u.after = &after;
            g.saves = 0; g.put_ons = 0;
            Job back(g, kQuick); back.start(p.who, u, 0, &body); run(g, back);
            CHECK(back.phase() == Phase::Done && no_rows(g.truth, start) && g.body == body);
            if (back.phase() != Phase::Done || g.body != body) { std::printf("  undo %s: %s\n", p.id, back.message().c_str()); for (auto& l : back.log()) std::printf("    %s\n", l.substr(0, 300).c_str()); }
            // and when the old hat can't be loaded any more, everything else goes back all the same, and it says so
            Fake h(after); h.resident.erase(start.places[0]); h.body = g.body; h.hats = g.hats; for (Kit k : after.find(kWornRecord)->kits) h.resident.insert(k.id);
            for (auto& rec : start.records) for (Kit k : rec.kits) h.resident.insert(k.id);
            Job other(h, kQuick); other.start(p.who, u, 0, &body); run(h, other);
            State most = start; most.places[0] = hat;
            CHECK(other.phase() == Phase::Done && no_rows(h.truth, most));
            CHECK(std::any_of(other.warnings().begin(), other.warnings().end(), [](auto& w) { return w.find("is not back in the items menu. Pick it there.") != std::string::npos; }));
        }
        for (const bool loads : {true, false}) { // it fails after it was on
            Fake g(start); g.hats = {{hat, 0}, {start.places[0], 0}}; if (loads) g.resident.insert(start.places[0]);
            const KitList body = g.body;
            Request one = r; one.game_keeps = {hat};
            Job j(g, kQuick); j.start(p.who, one, 0); bool once = false; int off = 0;
            run(g, j, [&](int) { once = once || (j.phase() == Phase::Write && in(g.body, hat)); g.is_ready = !once || ++off > 3; });
            const auto says = [&](const char* t) { return j.message().find(t) != std::string::npos; };
            CHECK(once && j.phase() == Phase::Stopped && g.write_ticks.empty() && g.body == body && (g.truth == start) == loads);
            if (g.body != body || (g.truth == start) != loads) { std::printf("  failure %s, %08x, loads %d: once %d phase %d writes %d: %s\n   %s\n", p.id, hat, loads, once, static_cast<int>(j.phase()), static_cast<int>(g.write_ticks.size()), j.message().c_str(), what_differs(start, g.truth).c_str()); for (Kit k : body) if (!in(g.body, k.id)) std::printf("   body -%08x\n", k.id); for (Kit k : g.body) if (!in(body, k.id)) std::printf("   body +%08x\n", k.id); for (auto& l : j.log()) std::printf("    %s\n", l.substr(0, 300).c_str()); }
            CHECK(loads != says("items menu") && (loads || (!says("Nothing was changed") && !says("Nothing was stored"))));
        }
    }
    { // storing goes wrong after the hat was on, and the old hat does not come back: then the old look is not back, and Ace doesn't say so
        const State start = clean(Who::Lucia);
        uint32_t hat = 0;
        const Person* p = nullptr;
        for (auto& x : people()) if (!hat && x.who == Who::Lucia && x.has(kPClothes) && x.model_key && make_plan(start, want(x.id, kFace | kClothes)).status == Status::Ready) for (Kit k : part_kits(x, Group::Clothes)) if (needs_place(x.who, k.id) && role_of(x.who, k.id) == Role::None) hat = k.id, p = &x;
        CHECK(p);
        for (const bool loads : {true, false}) if (p) {
            Fake g(start); g.hats = {{hat, 0}, {start.places[0], 0}}; if (loads) g.resident.insert(start.places[0]);
            Request r = want(p->id, kFace | kClothes); r.game_keeps = {hat};
            Job j(g, kQuick); j.start(Who::Lucia, r, 0);
            run(g, j, [&](int) { if (j.phase() == Phase::Write) g.broken_kind = "store"; });
            const bool says_back = j.message().find("The old look is back.") != std::string::npos;
            CHECK(j.phase() == Phase::Stopped && says_back == loads && (j.message().find("items menu") != std::string::npos) != loads);
            if (says_back != loads) std::printf("  storing fails with a hat, loads %d: %s\n", loads, j.message().c_str());
        }
    }
    std::printf("  people with a hat: %d\n", seen);
    CHECK(seen >= 6); // all that this list of people gives
}

int main()
{
    the_game_answers(); hats();
    a_save_at_any_moment(); saves_that_do_not_count(); pieces_stay_loaded(); other_character_or_save(); ask_again(); custom_hashes(); slow_dressing_and_put_back();
    not_stored_in_full(); keeper_and_broken_pieces(); broken_in_the_game(); keeper_mixed(); twins(); spare_pieces_refused(); keeper_cut_short();
    normal(); bad_moments(); after_a_load(); listed_but_not_loaded(); saved_outfit_is_on(); every_step_fails();
    std::printf("live_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
