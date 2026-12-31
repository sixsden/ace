// The job against a pretend game that behaves the way the real one was seen to behave:
// - a list drops pieces the game has not loaded and still says yes;
// - storing a piece that needs no place (the mark A752F342) says yes and stores nothing;
// - a piece can only be stored while it is loaded; a load drops pieces that are neither stored nor always there,
//   and reads the outfits before the stored pieces.
// Then every single call the job makes is made to fail, one after the other, in several ways. Nothing here is the real game.
#include "ace/hash/live.hpp"
#include "checks.hpp"
#include "items.hpp"
#include <algorithm>
#include <functional>
#include <map>
#include <set>

using namespace ace::hash;
using ace::swap::kPlaces;
using ace::swap::Poll;
using ace::swap::State;
namespace swp = ace::swap;

static Table g_table;
static ace::items::Index g_items;
constexpr std::uint32_t kJacket = 0x91ad10a3, kBracelet = 0xdaf10136, kHead919 = 0xaec9b72f, kUnknown = 0x12345678, kUnknown2 = 0x12345679;
constexpr std::uint32_t kLongHair = 0xd0ca3df5; // Nine1Nine #5's hair

enum class Fault { SaysNo, LiesYes, StaysBroken, Throws, KeepsThrowing };

struct Fake : Game {
    State truth; KitList body;
    std::map<int, std::uint32_t> requests; std::map<int, int> age;
    std::map<int, KitList> bodies;
    std::set<std::uint32_t> loose;                    // let go of just now: lists still take it, but a person loses it soon
    std::set<std::uint32_t> resident, marked, nobody; // always there / needs no place / no known wearer
    int next = 1, count = 0, saves = 0, tick_no = 0, helps_from = 0;
    bool is_ready = true, is_saving = false, never_loads = false, always_waiting = false, hides = false;
    int fail_at = -1; Fault fault = Fault::SaysNo; std::string failed_kind, broken_kind;
    std::set<int> write_ticks; int copies = 0; std::vector<std::string> lines;

    explicit Fake(State s) : truth(std::move(s))
    {
        for (std::uint32_t slot : {swp::kBaseLook, truth.active}) for (Kit k : truth.find(slot)->kits) if (std::none_of(body.begin(), body.end(), [&](Kit b) { return b.id == k.id; })) body.push_back(k);
        for (auto& r : truth.records) for (Kit k : r.kits) if (!in_place(k.id)) resident.insert(k.id);
    }
    int hit(const char* kind) // 0: works, 1: refuses, 2: only says yes
    {
        ++count;
        if (fault == Fault::KeepsThrowing && broken_kind == kind) throw 1;
        if (count == fail_at) {
            failed_kind = kind;
            if (fault == Fault::KeepsThrowing) { broken_kind = kind; throw 1; }
            if (fault == Fault::Throws) throw 1;
            if (fault == Fault::StaysBroken) broken_kind = kind;
            return fault == Fault::LiesYes ? 2 : 1;
        }
        return broken_kind == kind ? 1 : 0;
    }
    bool in_place(std::uint32_t k) const { return std::find(truth.places.begin(), truth.places.end(), k) != truth.places.end(); }
    bool knows(std::uint32_t k) const
    {
        if (g_table.is_own(truth.who, k) || resident.contains(k) || in_place(k) || loose.contains(k)) return true;
        for (auto& [id, kit] : requests) if (kit == k && age.at(id) >= 2 && !never_loads) return true;
        return false;
    }
    bool held(std::uint32_t k) const { for (auto& [id, kit] : requests) if (kit == k && age.at(id) >= 2) return true; return !loose.contains(k); }
    void lose() { std::erase_if(body, [&](Kit k) { return !held(k.id); }); }
    std::map<std::uint32_t, swp::Stored> stored_as; // whole, when nothing else is said
    std::set<std::uint32_t> broken_in_game;         // the copy the game draws came out of a save, without textures
    swp::Stored drawn_piece(Kit k) override { return broken_in_game.contains(k.id) ? swp::Stored::WontShow : swp::Stored::Unknown; }
    swp::Stored stored_piece(Who, int place, Kit k) override
    {
        if (const int h = hit("stored_piece")) return h == 2 ? swp::Stored::WontShow : swp::Stored::Unreadable;
        if (truth.places[static_cast<std::size_t>(place)] != k.id) return swp::Stored::Unknown;
        const auto i = stored_as.find(k.id);
        return i == stored_as.end() ? swp::Stored::Whole : i->second;
    }
    bool ready(Who) override { return hit("ready") ? false : is_ready; }
    bool saving() override { return hit("saving") ? true : is_saving; }
    int save_count() override { return saves; }
    bool read_state(Who, State& s) override { if (hit("read_state")) return false; s = truth; return true; }
    bool read_body(KitList& l) override { if (hit("read_body")) return false; l = body; if (hides) std::erase_if(l, [](Kit k) { return k.id == kUnknown || k.id == kJacket; }); return true; }
    bool keep_copy(const State&, const KitList&) override { if (hit("keep_copy")) return false; ++copies; return true; }
    void journal(const char* l) override { lines.push_back(l); }
    int request(const swp::Person&, int) override { CHECK(false); return 0; } // a custom hash asks by piece
    int request_wearer(Who, Kit k, int attempt) override
    {
        if (hit("request") || attempt > 3 || nobody.contains(k.id)) return 0;
        requests[next] = attempt >= helps_from ? k.id : 0; age[next] = 0;
        return next++;
    }
    Poll poll(int r) override { if (hit("poll") == 1) return Poll::Failed; return never_loads || always_waiting || age.at(r) < 2 ? Poll::Waiting : Poll::Ready; }
    void release(int r) override { CHECK(requests.erase(r) == 1); }
    bool loaded(Kit k) override { return hit("loaded") ? false : knows(k.id); }
    int prepare_body(const KitList& l) override { if (hit("prepare_body")) return 0; for (Kit k : l) if (!knows(k.id)) return 0; bodies[next] = l; return next++; }
    Poll poll_body(int b) override { if (hit("poll_body")) return Poll::Failed; CHECK(bodies.contains(b)); return Poll::Ready; }
    std::map<std::uint32_t, int> hats;              // the game writes these into their place 0, 1 or 22 when somebody wears them
    bool put_on(int b) override
    {
        const int h = hit("put_on"); if (h) return h == 2;
        body = bodies.at(b);
        for (Kit k : body) if (const auto i = hats.find(k.id); i != hats.end()) truth.places[static_cast<std::size_t>(i->second)] = k.id;
        return true;
    }
    void drop_body(int b) override { CHECK(bodies.erase(b) == 1); }
    bool store(Who, int place, std::uint32_t kit) override
    {
        write_ticks.insert(tick_no);
        CHECK(place >= 2 && place < 22);
        if (on_store) on_store();
        const int h = hit("store"); if (h) return h == 2;
        CHECK(truth.places[place] == 0); // never overwrites
        if (!knows(kit) || in_place(kit)) return false;
        if (!marked.contains(kit)) truth.places[place] = kit;
        return true;
    }
    std::function<void()> on_store;                 // the game does something of its own while Ace writes
    void clear(Who, int place) override { write_ticks.insert(tick_no); CHECK(place >= 2 && place < 22); if (!hit("clear")) truth.places[place] = 0; }
    bool write_record(Who, std::uint32_t slot, const KitList& l) override
    {
        write_ticks.insert(tick_no);
        const int h = hit("write_record"); if (h) return h == 2;
        KitList kept; for (Kit k : l) if (knows(k.id)) kept.push_back(k);
        truth.find(slot)->kits = kept; return true;
    }
    void set_active(Who, std::uint32_t a, std::uint32_t l) override { write_ticks.insert(tick_no); if (!hit("set_active")) { truth.active = a; truth.last = l; } }
    bool remove_hair_row(Who, std::uint32_t) override { CHECK(false); return false; }
    bool add_hair_row(Who, std::uint32_t) override { CHECK(false); return false; }
};

static constexpr swp::Limits kQuick{1000, 6000, 1500, 200, 1000, 500, 3000, 2000, 2, 6};

static void run(Fake& g, Job& j, const std::function<void(int)>& each = {}, bool save = true, bool yes = true)
{
    for (int t = 1; t < 4000 && j.busy(); ++t) {
        g.tick_no = t;
        for (auto& [id, a] : g.age) ++a;
        if (each) each(t);
        if (j.phase() == Job::Phase::Ask) j.answer(yes);
        if (save && j.phase() == Job::Phase::WaitSave) g.saves = 1;
        j.tick(t * 100);
    }
    CHECK(!j.busy());
}
static bool in(const KitList& l, std::uint32_t id) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == id; }); }

// the character's own look, a jacket and trousers of the item list, a hat and glasses in their places
static State clean(Who who)
{
    State s; s.who = who;
    const swp::Person& own = swp::own_look(who);
    KitList look = swp::kits(own.face);
    for (auto* l : {&own.hair, &own.body}) for (Kit k : swp::kits(*l)) look.push_back(k);
    KitList clothes;
    for (std::uint32_t want : {0x022bd537u, 0x7b3af719u, 0x85fc2386u})
        for (std::uint32_t i = 0; i < g_table.size(); ++i) if (const std::uint32_t k = g_table.id_at(i); g_table.is_clothing(who, k) && g_table.item_slot(who, k) == want) { clothes.push_back({k}); break; }
    CHECK(clothes.size() == 3);
    s.records = {{0x2750d0b2, look}, {swp::kBaseLook, look}, {0x13cbed55, {}}, {swp::kWornRecord, clothes}, {0xfefd631d, {{clothes[1]}, {clothes[2]}}}};
    s.places[0] = 0x55555551; s.places[1] = 0x55555552; s.places[2] = 0x55555553; s.places[12] = 0x55555554;
    s.hair_rows = {0x07f3877b};
    return s;
}
static Order put(std::vector<Entry> e, std::vector<Remembered> earlier = {}) { Order o; o.custom = std::move(e); o.earlier = std::move(earlier); return o; }
static Order off(std::vector<Remembered> earlier, const State* original) { Order o; o.kind = Order::Kind::TakeOff; o.earlier = std::move(earlier); o.original = original; return o; }
static void complain(const Job& j) { std::printf("  %s\n", j.message().c_str()); for (auto& l : j.log()) std::printf("    %s\n", l.c_str()); }

struct Case { const char* name; Who who; std::vector<Entry> custom; bool outfit = false, bare = false; };
static std::vector<Case> cases()
{
    return {{"a head somebody has", Who::Lucia, {{Part::Head, kHead919}}},
            {"an unknown head", Who::Lucia, {{Part::Head, kUnknown, 0, 0, true}}},
            {"hair and a tattoo", Who::Lucia, {{Part::Hair, kLongHair}, {Part::Tattoo, kUnknown2, 0, 0, true}}},
            {"body piercings", Who::Lucia, {piercing_entry(0x4b2b0cc9)}},
            {"a jacket, own clothes off", Who::Jason, {{Part::Piece, kJacket, 0x022bd537, 0x668eb5c3}}, false, true},
            {"a jacket over a saved outfit", Who::Jason, {{Part::Piece, kJacket, 0x022bd537}}, true},
            {"a skin tone", Who::Jason, {{Part::Skin, kUnknown, 0, 0, true}}}};
}

static void normal()
{
    for (auto& c : cases()) {
        State start = clean(c.who);
        if (c.outfit) start.active = start.last = 0xfefd631d;
        Fake g(start); const KitList body = g.body;
        g.helps_from = 1; // the first person asked does not bring it
        Job j(g, g_table, &g_items, kQuick);
        Order o = put(c.custom); o.bare = c.bare;
        j.start(c.who, o, 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Done && j.changed());
        if (j.phase() != Job::Phase::Done) { std::printf("  %s:\n", c.name); complain(j); continue; }
        CHECK(g.truth == j.after() && g.copies == 1 && g.write_ticks.size() == 1 && !g.requests.empty());
        for (auto& e : c.custom) {
            CHECK(in(g.body, e.kit) && in(g.truth.find(goes_on_worn(c.who, e.part) ? swp::kWornRecord : swp::kBaseLook)->kits, e.kit));
            if (e.part != Part::Piece) for (std::uint32_t r : {0x2750d0b2u, swp::kBaseLook}) CHECK(in(g.truth.find(r)->kits, e.kit));
            CHECK(place_need(&g_items, g_table, c.who, e.kit) == Need::No || g.in_place(e.kit));
        }
        for (int i : {0, 1, 2, 12}) CHECK(g.truth.places[i] == start.places[i]);
        CHECK(*g.truth.find(0xfefd631d) == *start.find(0xfefd631d) && g.truth.hair_rows == start.hair_rows);
        CHECK(j.plan().after.size() == c.custom.size());

        // Take it off again with Ace's own way back: exactly as before (a saved outfit stays copied: only Undo knows it was on)
        const State changed = g.truth;
        const auto kept = j.plan().after;
        {
            Fake g2(changed); g2.resident = g.resident; g2.body = g.body; Job b(g2, g_table, &g_items, kQuick);
            b.start(c.who, off(kept, &start), 0); run(g2, b);
            CHECK(b.phase() == Job::Phase::Done && b.plan().after.empty() && g2.write_ticks.size() == 1);
            if (b.phase() != Job::Phase::Done) { std::printf("  off, %s:\n", c.name); complain(b); }
            if (!c.outfit) { CHECK(g2.truth == start); }
            else { CHECK(g2.truth.places == start.places && g2.truth.find(swp::kWornRecord)->kits == start.find(0xfefd631d)->kits); }
            if (!c.outfit) { auto sorted = [](KitList l) { std::sort(l.begin(), l.end(), [](Kit x, Kit y) { return x.id < y.id; }); return l; }; CHECK(sorted(g2.body) == sorted(body)); }
        }
        { // the kept copy is lost: the face the game gives comes back, never an outfit without a head
            Fake g2(changed); g2.resident = g.resident; g2.body = g.body; Job b(g2, g_table, &g_items, kQuick);
            b.start(c.who, off(kept, nullptr), 0); run(g2, b);
            CHECK(b.phase() == Job::Phase::Done);
            for (auto& e : c.custom) for (auto& r : g2.truth.records) CHECK(!in(r.kits, e.kit));
            for (std::uint32_t r : {0x2750d0b2u, swp::kBaseLook}) CHECK(g2.truth.find(r)->kits == start.find(r)->kits);
        }
        { // and swap's exact Undo works with what this job leaves behind
            swp::Request u; u.kind = swp::Request::Kind::Undo; u.before = &start; u.after = &changed;
            const swp::Plan p = swp::make_plan(changed, u);
            CHECK(p.status == swp::Status::Ready && swp::after_plan(changed, p) == start);
        }
        j.release_all(); CHECK(g.requests.empty() && g.bodies.empty());
    }
}

static void every_step_fails()
{
    std::map<std::string, std::map<std::string, int>> table;
    for (auto& c : cases()) for (bool taking_off : {false, true}) {
        State start = clean(c.who); const State first = start;
        if (c.outfit) start.active = start.last = 0xfefd631d;
        Order o = put(c.custom); o.bare = c.bare;
        const State original = start;
        std::set<std::uint32_t> resident;
        KitList worn_body;
        if (taking_off) {
            Fake g(start); Job j(g, g_table, &g_items, kQuick); j.start(c.who, o, 0); run(g, j);
            start = g.truth; resident = g.resident; worn_body = g.body; o = off(j.plan().after, &original);
        }
        const auto game = [&] { Fake g(start); if (taking_off) { g.resident = resident; g.body = worn_body; } return g; };
        int calls = 0;
        { Fake g = game(); Job j(g, g_table, &g_items, kQuick); j.start(c.who, o, 0); run(g, j); CHECK(j.phase() == Job::Phase::Done); calls = g.count; }
        CHECK(calls > 15);
        for (Fault f : {Fault::SaysNo, Fault::LiesYes, Fault::StaysBroken, Fault::Throws, Fault::KeepsThrowing}) for (int at = 1; at <= calls; ++at) {
            Fake g = game(); g.fail_at = at; g.fault = f;
            const KitList body = g.body;
            const int failed = g_failed;
            Job j(g, g_table, &g_items, kQuick); j.start(c.who, o, 0); run(g, j);
            const char* result = "?";
            switch (j.phase()) {
            case Job::Phase::Done: case Job::Phase::NotSaved: CHECK(j.changed() && g.truth == j.after()); result = "finished"; break;
            case Job::Phase::Stopped:
                CHECK(!j.changed() && g.truth == start);
                if (f != Fault::StaysBroken && f != Fault::KeepsThrowing) CHECK(g.body == body);
                // the person may still wear the new pieces: then they stay loaded until the next job, or until the job is told
                if (j.message().find("looks wrong") != std::string::npos) { g.broken_kind.clear(); j.release_all(); }
                CHECK(g.requests.empty()); result = "put back"; break;
            case Job::Phase::Broken: CHECK((f == Fault::StaysBroken || f == Fault::KeepsThrowing) && j.message().find("Don't save") != std::string::npos); result = "told not to save"; break;
            default: CHECK(false);
            }
            if (g_failed != failed && g_failed < 40) { std::printf("  %s%s, call %d %s, fault %d\n", c.name, taking_off ? " (off)" : "", at, g.failed_kind.c_str(), static_cast<int>(f)); }
            CHECK(g.write_ticks.size() <= 1 && g.bodies.empty() && !j.message().empty());
            for (int i : {0, 1, 2, 12}) CHECK(g.truth.places[i] == start.places[i]);
            ++table[g.failed_kind][result];
        }
    }
    for (auto& [kind, m] : table) { std::printf("  %-14s", kind.c_str()); for (auto& [k, n] : m) std::printf(" %s: %d", k.c_str(), n); std::printf("\n"); }
    for (auto* k : {"ready", "saving", "read_state", "read_body", "keep_copy", "request", "poll", "loaded", "prepare_body", "poll_body", "put_on", "store", "clear", "write_record", "set_active"}) CHECK(table.contains(k));
}

static void bad_moments()
{
    const State start = clean(Who::Lucia);
    const Order order = put({{Part::Head, kUnknown, 0, 0, true}});
    const auto stopped = [&](const std::function<void(Fake&)>& setup, const std::function<void(Fake&, Job&, int)>& each, const char* text) {
        Fake g(start); setup(g); const KitList body = g.body; Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, order, 0);
        run(g, j, [&](int t) { if (each) each(g, j, t); });
        CHECK(j.phase() == Job::Phase::Stopped && !j.changed() && g.write_ticks.empty() && g.truth == start && g.body == body && g.requests.empty());
        CHECK(j.message().find(text) != std::string::npos);
        if (j.message().find(text) == std::string::npos) std::printf("  wanted: %s, said: %s\n", text, j.message().c_str());
    };
    stopped([](Fake& g) { g.nobody.insert(kUnknown); }, {}, "found nobody who brings it");
    stopped([](Fake& g) { g.never_loads = true; }, {}, "Couldn't load 0x12345678. Try again.");
    stopped([](Fake& g) { g.hides = true; }, {}, "didn't show it");
    stopped([](Fake& g) { g.is_saving = true; }, {}, "saving");
    stopped([](Fake&) {}, [](Fake&, Job& j, int t) { if (t == 4) j.cancel(); }, "Cancelled");
    for (auto ph : {Job::Phase::Check, Job::Phase::Load, Job::Phase::Dress, Job::Phase::Settle, Job::Phase::Write})
        stopped([](Fake&) {}, [ph](Fake& g, Job& j, int) { g.is_ready = j.phase() != ph; }, "can't be done right now");
    for (auto ph : {Job::Phase::Load, Job::Phase::Dress, Job::Phase::Settle, Job::Phase::Write}) { // the player changes clothes in between
        Fake g(start); Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, order, 0); bool once = false;
        run(g, j, [&](int) { if (j.phase() == ph && !once) { once = true; g.truth.find(swp::kWornRecord)->kits.pop_back(); } });
        CHECK(once && j.phase() == Job::Phase::Stopped && g.write_ticks.empty() && j.message().find("Something changed") != std::string::npos);
    }
    { Fake g(start); Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, order, 0); run(g, j, {}, false); CHECK(j.phase() == Job::Phase::NotSaved && j.changed() && g.truth == j.after()); }

    // the piece is there although the request still says "waiting": it is kept, not given back
    { Fake g(start); g.always_waiting = true; Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, order, 0); run(g, j); CHECK(j.phase() == Job::Phase::Done && g.requests.size() == 1 && g.next == 3); }

    // Seen in the real game: loaded, but nobody holds it. It has to be asked for all the same, or it falls off again
    for (bool known : {true, false}) {
        Fake g(start); g.loose = {kUnknown}; if (!known) g.nobody = {kUnknown};
        Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, order, 0);
        run(g, j, [&](int t) { if (t % 5 == 0) g.lose(); });
        if (known) CHECK(j.phase() == Job::Phase::Done && g.requests.size() == 1 && std::any_of(g.body.begin(), g.body.end(), [](Kit k) { return k.id == kUnknown; }));
        else CHECK(j.phase() == Job::Phase::Stopped && g.truth == start && g.write_ticks.empty()); // nobody to ask: it is tried, seen to fall off, and nothing is written
    }

    // no free place: a head is refused, a tattoo is asked about. Nothing that is stored is ever overwritten
    State full = start;
    for (int i = 0; i < kPlaces; ++i) if (!full.places[i]) full.places[i] = 0x66660000u + static_cast<std::uint32_t>(i);
    { Fake g(full); Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, order, 0); run(g, j); CHECK(j.phase() == Job::Phase::Stopped && g.truth == full && j.message().find("Not enough room") != std::string::npos); }
    for (bool yes : {false, true}) {
        Fake g(full); Job j(g, g_table, &g_items, kQuick); bool asked = false;
        j.start(Who::Lucia, put({{Part::Tattoo, kUnknown, 0, 0, true}}), 0);
        run(g, j, [&](int) { if (j.phase() == Job::Phase::Ask) asked = asked || j.message().find("Can't be saved") != std::string::npos; }, true, yes);
        CHECK(asked && j.phase() == (yes ? Job::Phase::Done : Job::Phase::Stopped) && g.truth.places == full.places && (g.truth == full) == !yes);
    }
    CHECK(save_label(&g_items, g_table, Who::Lucia, kUnknown, 0) == "Can't be saved" && save_label(&g_items, g_table, Who::Lucia, kUnknown, 1) == "Untested");
    { // the game says yes and stores nothing: believed for a tattoo nobody knows, never for a head
        for (Part part : {Part::Tattoo, Part::Head}) {
            Fake g(start); g.marked.insert(kUnknown); Job j(g, g_table, &g_items, kQuick);
            j.start(Who::Lucia, put({{part, kUnknown, 0, 0, true}}), 0); run(g, j);
            if (part == Part::Tattoo) { CHECK(j.phase() == Job::Phase::Done && g.truth.places == start.places && g.truth == j.after() && std::any_of(j.warnings().begin(), j.warnings().end(), [](auto& w) { return w.find("didn't store") != std::string::npos; })); }
            else { CHECK(j.phase() == Job::Phase::Stopped && g.truth == start); }
        }
    }
    for (const Entry& e : {Entry{Part::Head, 0x045f5069, 0, 0, true}, Entry{Part::Head, kUnknown}, Entry{Part::Head, kJacket, 0, 0, true}, Entry{Part::Tattoo, 0x44e21c90, 0, 0, true}, Entry{Part::Beard, kUnknown, 0, 0, true}, Entry{Part::Piece, kBodyPiercings, 0, 0x11111111}}) {
        Fake g(start); Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, put({e}), 0); run(g, j); // the live plan checks again
        CHECK(j.phase() == Job::Phase::Stopped && g.truth == start && g.copies == 0 && j.plan().error != Error::None && !j.message().empty());
    }
}

static void plans()
{
    const State start = clean(Who::Lucia);
    const auto plan = [&](const State& s, const Order& o) { return make_plan(g_table, &g_items, s, o); };
    { // a later hash of the same part takes the place of an unknown earlier one, whose place is given back
        const Plan a = plan(start, put({{Part::Head, kUnknown, 0, 0, true}}));
        const State one = swp::after_plan(start, a.lists);
        CHECK(a.ready() && a.lists.needed == 1 && a.lists.store.size() == 1 && a.lists.store[0].place == 11 && a.unsure.size() == 1);
        Order o = put({{Part::Head, kHead919}}, a.after); o.original = &start;
        const Plan b = plan(one, o);
        const State two = swp::after_plan(one, b.lists);
        CHECK(b.ready() && !in(two.find(swp::kBaseLook)->kits, kUnknown) && in(two.find(swp::kBaseLook)->kits, kHead919) && two.places[11] == 0 && two.places[10] == kHead919);
        CHECK(b.after.size() == 2 && b.after[1].kit == kHead919);
        CHECK(swp::after_plan(two, plan(two, off(b.after, &start)).lists) == start);
        CHECK(plan(one, put({{Part::Head, kUnknown, 0, 0, true}}, a.after)).lists.status == swp::Status::NothingToDo);
        // without the list an unknown head would stay beside the new one, as in SaveGarage; with it there is one head
        int heads = 0; for (Kit k : two.find(swp::kBaseLook)->kits) heads += g_table.fits(Who::Lucia, k.id, Part::Head) || k.id == kUnknown;
        CHECK(heads == 1);
        State shared = one; shared.other_uses = {kUnknown}; // the other character uses the same definition
        CHECK(swp::after_plan(shared, plan(shared, o).lists).places[11] == kUnknown);
    }
    { // a second unknown piece in the slot of a first one: taking off only the second brings the first back, place and all
        const Entry a{Part::Piece, kUnknown, 0x022bd537, 0, true}, b{Part::Piece, kUnknown2, 0x022bd537, 0, true};
        const Plan pa = plan(start, put({a}));
        const State one = swp::after_plan(start, pa.lists);
        Order o = put({b}, pa.after); o.original = &one;
        const Plan pb = plan(one, o);
        const State two = swp::after_plan(one, pb.lists);
        CHECK(pb.ready() && in(two.find(swp::kWornRecord)->kits, kUnknown2) && !in(two.find(swp::kWornRecord)->kits, kUnknown));
        Order back = off(pb.after, &one); back.off = {kUnknown2};
        const Plan pc = plan(two, back);
        CHECK(pc.ready() && swp::after_plan(two, pc.lists) == one && pc.after.size() == 1 && pc.after[0].kit == kUnknown);
        // and then the first one too, with the copy from before it
        CHECK(swp::after_plan(one, plan(one, off(pc.after, &start)).lists) == start);
    }
    { // an outfit whose only face piece is the head: an unknown head would leave nothing the look can be found by
        State s = start; s.find(0x2750d0b2)->kits = {{0}}; s.find(0x2750d0b2)->kits.clear();
        for (Kit k : start.find(swp::kBaseLook)->kits) if (g_table.fits(Who::Lucia, k.id, Part::Head)) s.find(0x2750d0b2)->kits.push_back(k);
        const Plan p = plan(s, put({{Part::Head, kUnknown, 0, 0, true}}));
        CHECK(p.error == Error::NoFace && !p.ready() && p.lists.problem.find("without a face") != std::string::npos);
        CHECK(plan(s, put({{Part::Head, kHead919}})).ready());
    }
    { State s = start; for (auto& r : s.records) if (r.slot != swp::kWornRecord) r.kits.clear(); CHECK(plan(s, put({{Part::Head, kHead919}})).lists.status == swp::Status::NoLook); }
    { State s = start; s.find(swp::kBaseLook)->readable = false; CHECK(plan(s, put({{Part::Head, kHead919}})).lists.status == swp::Status::Unreadable); }
    { State s = start; std::erase_if(s.records, [](auto& r) { return r.slot == swp::kWornRecord; }); CHECK(plan(s, put({piercing_entry(0)})).lists.status == swp::Status::Unreadable && plan(s, put({{Part::Skin, kUnknown, 0, 0, true}})).ready()); }
    CHECK(plan(start, off({}, &start)).lists.status == swp::Status::NothingToDo && plan(start, off({{kUnknown, Part::Head}}, &start)).lists.status == swp::Status::NothingToDo);
    { // one of two comes off, the other stays; the player's new trousers stay too
        const Plan a = plan(start, put({{Part::Hair, kLongHair}, {Part::Overlay, kUnknown, 0, 0, true}}));
        State s = swp::after_plan(start, a.lists);
        s.find(swp::kWornRecord)->kits[1].id = 0x77777777;
        Order o = off(a.after, &start); o.off = {kUnknown};
        const Plan b = plan(s, o); const State t = swp::after_plan(s, b.lists);
        CHECK(b.after.size() == 1 && in(t.find(swp::kWornRecord)->kits, kLongHair) && in(t.find(swp::kWornRecord)->kits, 0x77777777) && !in(t.find(swp::kBaseLook)->kits, kUnknown));
    }
    // the item list decides who needs a place
    CHECK(place_need(&g_items, g_table, Who::Jason, kJacket) == Need::Yes && place_need(&g_items, g_table, Who::Jason, kBracelet) == Need::No);
    CHECK(place_need(&g_items, g_table, Who::Jason, kUnknown) == Need::Unknown && place_need(nullptr, g_table, Who::Jason, kJacket) == Need::Unknown);
    CHECK(place_need(&g_items, g_table, Who::Lucia, swp::kits(swp::own_look(Who::Lucia).face)[0].id) == Need::No);
    // every own piece of the item list is free for its owner only, and its label is the list's own
    int own = 0, wrong = 0;
    for (std::uint32_t row = 0; row < g_items.size(); ++row) {
        const ace::items::Item i = g_items.at(row);
        if (!i.reason.starts_with("own_piece")) continue;
        for (const Who w : {Who::Lucia, Who::Jason}) {
            const bool mine = i.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason);
            own += mine;
            if (mine) wrong += place_need(&g_items, g_table, w, i.id) != Need::No || save_label(&g_items, g_table, w, i.id, 0) != i.label_text;
            else if (!g_table.is_own(w, i.id)) wrong += place_need(&g_items, g_table, w, i.id) != Need::Unknown || save_label(&g_items, g_table, w, i.id, 23) != "Untested";
        }
    }
    CHECK(own > 860 && own < 1000 && wrong == 0);
    CHECK(place_need(&g_items, g_table, Who::Lucia, 0x3efa68a5) == Need::Unknown && place_need(&g_items, g_table, Who::Lucia, 0xf5434f36) == Need::No); // in an outfit of hers, and still not always there
    Room room; std::uint32_t kits[40]; for (std::uint32_t i = 0; i < 40; ++i) kits[i] = 0x70000000 + i;
    CHECK(find_room(start.places, kits, room) && room.needed == 40 && room.free == 18 && room.put.size() == 18 && room.no_room.size() == 22 && !room.fits());
    std::set<int> once; for (auto& x : room.put) { CHECK(start.places[x.place] == 0 && x.place != 0 && x.place != 1 && x.place != 22 && x.was == 0); once.insert(x.place); } CHECK(once.size() == 18);
    const std::uint32_t twice[] = {0x55555553, 5, 5, 0};
    CHECK(find_room(start.places, twice, room) && room.needed == 1 && room.put.size() == 1 && room.fits());
}

// what the first game test saw: the jacket was gone on the first read after a load and back later, a piece without a place was gone
static void after_a_load()
{
    const State start = clean(Who::Jason);
    Fake g(start); Job j(g, g_table, &g_items, kQuick);
    j.start(Who::Jason, put({{Part::Piece, kJacket, 0x022bd537}, {Part::Piece, kBracelet, 0x0c065c44, 0, true}}), 0); run(g, j);
    CHECK(j.phase() == Job::Phase::Done && g.in_place(kJacket) && !g.in_place(kBracelet));
    State loaded = j.after();
    for (auto& r : loaded.records) std::erase_if(r.kits, [&](Kit k) { return k.id == kJacket; }); // read before the places
    Fake after(loaded);
    swp::Keeper keeper(after, j.after(), 0);
    auto r = swp::Keeper::Result::Busy;
    for (int t = 0; t < 400 && r == swp::Keeper::Result::Busy; ++t) r = keeper.tick(t * 100);
    CHECK(r == swp::Keeper::Result::Repaired && after.truth == j.after()); // swap's Keeper works for custom hashes as it is
}

// a chosen piece that would not show after a restart does not stay on
static void not_stored_in_full()
{
    using S = swp::Stored;
    const auto told = [](const std::vector<std::string>& l, const char* t) { return std::any_of(l.begin(), l.end(), [&](auto& s) { return s.find(t) != std::string::npos; }); };
    struct { Who who; Entry e; } all[] = {{Who::Lucia, {Part::Head, kHead919}}, {Who::Lucia, {Part::Hair, kLongHair}}, {Who::Jason, {Part::Piece, kJacket, 0x022bd537}}};
    for (auto& x : all) for (const S is : {S::WontShow, S::Unreadable, S::Gaps, S::Unknown}) {
        const State start = clean(x.who);
        Fake g(start); const KitList body = g.body; g.stored_as[x.e.kit] = is;
        Job j(g, g_table, &g_items, kQuick); j.start(x.who, put({x.e}), 0); run(g, j);
        const bool face = x.e.part != Part::Piece, stays = is == S::Gaps || is == S::Unknown || (is == S::Unreadable && !face);
        CHECK(j.phase() == (stays ? Job::Phase::Done : Job::Phase::Stopped));
        if (!stays) CHECK(g.truth == start && g.body == body && j.message().find("Nothing was changed.") != std::string::npos && j.message().find(is == S::WontShow ? "It would be gone after a restart." : "Ace can't check in this game version if") != std::string::npos);
        else CHECK(told(j.warnings(), "can't check in this game version") == (is == S::Unreadable));
        if (is == S::Gaps) CHECK(told(j.log(), "small gaps in ") && !told(j.warnings(), "gap"));
    }
    // the game still draws the broken copy of a save that was loaded: nothing is tried on, and it says what helps
    const State start = clean(Who::Jason);
    {
        Fake g(start); const KitList body = g.body; g.broken_in_game = {kJacket};
        Job j(g, g_table, &g_items, kQuick); j.start(Who::Jason, put({{Part::Piece, kJacket, 0x022bd537}}), 0); run(g, j);
        CHECK(j.phase() == Job::Phase::Stopped && g.truth == start && g.body == body && g.write_ticks.empty());
        CHECK(j.message().find("The game still has an incomplete 0x") == 0 && j.message().ends_with(" from a save you loaded. Nothing was changed. If you took it off or pressed Undo, save now. Then close the game, start it again and put it on."));
    }
    // it is in the save already, and broken: putting it on again would not mend it. Taking it off always works
    Fake g(start); Job j(g, g_table, &g_items, kQuick); j.start(Who::Jason, put({{Part::Piece, kJacket, 0x022bd537}}), 0); run(g, j);
    const State on = g.truth; const auto kept = j.plan().after;
    g.stored_as[kJacket] = S::WontShow; g.saves = 0;
    j.start(Who::Jason, put({{Part::Piece, kJacket, 0x022bd537, 0x668eb5c3}}, kept), 0); run(g, j);
    g.saves = 0;
    CHECK(j.phase() == Job::Phase::Stopped && j.message().find("in this save is not complete. Take it off or press Undo, and save. Close the game and start it again. Then put it on.") != std::string::npos && g.truth == on);
    if (j.phase() != Job::Phase::Stopped) complain(j);
    j.start(Who::Jason, off(kept, &start), 0); run(g, j);
    CHECK(j.phase() == Job::Phase::Done && g.truth == start);
    if (j.phase() != Job::Phase::Done || g.truth != start) complain(j);
}

// ---- what the game itself does as its answer to a new look ----------------------------------------------------------------
// Seen in the real game: after a new hairstyle Ace said "Something changed in the meantime", and the save shows the
// game's own copy of the look made anew, with the hair in another version. After a new cap the game had written it into place 0.
struct Answer { const char* name; std::function<void(Fake&)> does; };
static std::vector<Answer> answers()
{
    const auto copy_look = [](Fake& g, std::uint32_t slot) { // as the game makes it: the base look, in another order, the hair in another version
        KitList l = g.truth.find(swp::kBaseLook)->kits;
        std::reverse(l.begin(), l.end());
        for (Kit& k : l) if (g_table.fits(g.truth.who, k.id, Part::Hair)) k.state = 0x5981c47e;
        g.truth.find(slot)->kits = l;
    };
    std::vector<Answer> l{
        {"the copy of the look is made anew", [=](Fake& g) { copy_look(g, 0x2750d0b2); }},
        {"another copy of the look is made", [=](Fake& g) { copy_look(g, 0x13cbed55); }},
        {"the hair of the base look in another version", [](Fake& g) { for (Kit& k : g.truth.find(swp::kBaseLook)->kits) if (g_table.fits(g.truth.who, k.id, Part::Hair)) k.state = 0x5981c47e; }},
        {"the hair list", [](Fake& g) { g.truth.hair_rows.push_back(kLongHair); }},
        {"the last outfit", [](Fake& g) { g.truth.last = g.truth.last == 0xfefd631d ? swp::kWornRecord : 0xfefd631d; }},
        {"the outfit that is on, with the same in it", [](Fake& g) { const std::uint32_t other = g.truth.active == 0xfefd631d ? swp::kWornRecord : 0xfefd631d; g.truth.find(other)->kits = g.truth.find(g.truth.active)->kits; g.truth.active = g.truth.last = other; }},
        {"a hat in place 0", [](Fake& g) { g.truth.places[0] = 0x55550001; }},
        {"glasses in place 1", [](Fake& g) { g.truth.places[1] = 0x55550002; }},
        {"headphones in place 22", [](Fake& g) { g.truth.places[22] = 0x55550003; }},
        {"the hat is gone from place 0", [](Fake& g) { g.truth.places[0] = 0; }},
        {"a carried pair of glasses in place 11", [](Fake& g) { g.truth.places[11] = 0x55550004; }}, // the first one Ace would take
        {"the list of what is carried", [](Fake& g) { g.truth.carried.push_back(0x55550005); }},
        {"the other character", [](Fake& g) { g.truth.other_uses.push_back(0x55550006); }}};
    l.push_back({"all of that at once", [l](Fake& g) { for (const auto& a : l) if (std::string_view(a.name).find("outfit") == std::string_view::npos && !std::string_view(a.name).starts_with("a hat")) a.does(g); }});
    return l;
}
// the first piece of the list with this layer that can go on
static Entry of_layer(Who w, std::uint32_t layer, std::uint32_t slot)
{
    for (std::uint32_t i = 0; i < g_table.size(); ++i) if (const Layer l = g_table.layer(g_table.id_at(i)); l.id && (layer ? l.id == layer : l.part == static_cast<Part>(slot) && !l.many)) {
        const Entry e = layer ? Entry{Part::Piece, g_table.id_at(i), slot} : Entry{l.part, g_table.id_at(i), l.id};
        const std::vector<Entry> one{e};
        std::uint32_t which = 0;
        const auto row = g_items.find(e.kit);
        if (row >= 0 && g_items.at(static_cast<std::uint32_t>(row)).kind_name != "Masks" && !g_table.is_own(w, e.kit) && !g_table.is_bare(w, e.kit) && check_entries(g_table, w, one, &which) == Error::None) return e;
    }
    CHECK(false);
    return {};
}
static std::vector<Case> more_cases()
{
    auto l = cases();
    for (const Who w : {Who::Lucia, Who::Jason}) for (const Part p : {Part::Head, Part::Hair, Part::HairColour, Part::Brows, Part::Beard, Part::Overlay, Part::Skin, Part::Tattoo, Part::Piece})
        if (w == Who::Jason || p != Part::Beard) l.push_back({"an unknown piece of each part", w, {{p, kUnknown, 0, 0, true}}});
    for (const Who w : {Who::Lucia, Who::Jason}) for (const Part p : {Part::FaceLayer, Part::HairLayer, Part::BodyLayer, Part::WornLayer}) l.push_back({"a piece of each kind of layer", w, {of_layer(w, 0, static_cast<std::uint32_t>(p))}});
    return l;
}
static void the_game_answers()
{
    using Phase = Job::Phase;
    int refused = 0, tried = 0;
    for (const auto& c : more_cases()) for (const auto& a : answers()) for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) {
        State start = clean(c.who);
        if (c.outfit) start.active = start.last = 0xfefd631d;
        start.find(0x2750d0b2)->kits.push_back({0x77770001}); // the game drops such pieces when it makes the copy anew
        Fake g(start); Job j(g, g_table, &g_items, kQuick);
        Order o = put(c.custom); o.bare = c.bare;
        j.start(c.who, o, 0);
        bool once = false;
        State then; int when = 0;
        run(g, j, [&](int t) { if (j.phase() == at && !once) { once = true; when = t; a.does(g); then = g.truth; } });
        ++tried;
        const bool good = once && j.phase() == Phase::Done && g.truth == j.after() && g.write_ticks.size() == 1;
        refused += j.message().find("Something changed") != std::string::npos;
        CHECK(good);
        if (!good) { if (g_failed < 12) { std::printf("  %s, %s, %d:\n", c.name, a.name, static_cast<int>(at)); complain(j); } continue; }
        if (at == Phase::Write && !(then == start)) CHECK(*g.write_ticks.begin() >= when + kQuick.settle / 100); // it waits if more comes: never in the tick after
        const auto& log = j.log();
        CHECK(std::any_of(log.begin(), log.end(), [](auto& x) { return x.starts_with("changed ") && x.find(": ") != std::string::npos; })); // it can be read afterwards what it was
        for (int i = 0; i < kPlaces; ++i) if (then.places[i]) CHECK(g.truth.places[i] == then.places[i]);                              // nothing the game wrote is taken
        for (const auto& e : c.custom) CHECK(in(g.body, e.kit) && (place_need(&g_items, g_table, c.who, e.kit) == Need::No || g.in_place(e.kit)));
        // Undo goes back to the look without the piece, and leaves the game's own places alone
        const State left = j.after(), before = j.before();
        swp::Request u; u.kind = swp::Request::Kind::Undo; u.before = &before; u.after = &left;
        const swp::Plan p = swp::make_plan(left, u);
        CHECK(p.status == swp::Status::Ready);
        const State back = swp::after_plan(left, p);
        for (const auto& e : c.custom) for (const auto& r : back.records) CHECK(!in(r.kits, e.kit));
        for (int i = 0; i < kPlaces; ++i) CHECK(back.places[i] == then.places[i]);
    }
    std::printf("  the game changes something itself: %d times, %d refused\n", tried, refused);

    // a change that is not the game's: it stops, writes nothing, and the log says what it was
    const std::vector<Answer> real{
        {"other clothes", [](Fake& g) { g.truth.find(g.truth.active)->kits.pop_back(); }},
        {"another outfit", [](Fake& g) { g.truth.active = g.truth.last = 0xfefd631d; }},
        {"another person", [](Fake& g) { for (Kit& k : g.truth.find(swp::kBaseLook)->kits) if (swp::role_of(Who::Lucia, k.id) == swp::Role::Head) k.id = kHead919; }},
        {"another save", [](Fake& g) { const State s = clean(Who::Lucia); g.truth = s; g.truth.find(swp::kWornRecord)->kits = {{0x44440001}}; g.truth.places[2] = 0; }},
        {"an outfit less", [](Fake& g) { g.truth.records.pop_back(); }}};
    for (const auto& a : real) for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) {
        const State start = clean(Who::Lucia);
        Fake g(start); Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, put({{Part::Hair, kLongHair}}), 0);
        bool once = false; State then;
        run(g, j, [&](int) { if (j.phase() == at && !once) { once = true; a.does(g); then = g.truth; } });
        CHECK(once && j.phase() == Phase::Stopped && !j.changed() && g.write_ticks.empty() && g.truth == then && j.message().find("Something changed") != std::string::npos);
        if (j.phase() != Phase::Stopped) { std::printf("  %s:\n", a.name); complain(j); }
        const bool others = !swp::shows_the_same(start, then), old_is_on = j.message().find("The old look is on.") != std::string::npos; // the lists are others: the screen is not what the game has
        CHECK(!others || !old_is_on);
        if (others && old_is_on) { std::printf("  %s, says the old look is on:\n", a.name); complain(j); }
        if (others && at == Phase::Write && std::string(a.name) != "another save") CHECK(j.message().find("Change clothes once to see the new ones.") != std::string::npos);
        CHECK(std::any_of(j.log().begin(), j.log().end(), [](auto& x) { return x.starts_with("changed "); }));
    }
    { // the game has written down the look that was only tried on: never followed
        const State start = clean(Who::Lucia);
        Fake g(start); Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, put({{Part::Hair, kLongHair}}), 0); bool once = false;
        run(g, j, [&](int) { if (j.phase() == Phase::Write && !once) { once = true; g.truth.find(0x2750d0b2)->kits.push_back({kLongHair}); } });
        CHECK(once && !j.changed() && g.write_ticks.empty() && j.phase() == Phase::Broken && j.message().find("Don't save") != std::string::npos);
    }
    { // Take off: the old jacket comes back on, the game makes its copy anew and takes the jacket off again
        const State start = clean(Who::Jason); const std::uint32_t old = start.find(swp::kWornRecord)->kits[0].id;
        Fake g(start); Job j(g, g_table, &g_items, kQuick);
        j.start(Who::Jason, put({{Part::Piece, kJacket, 0x022bd537}}), 0); run(g, j);
        CHECK(j.phase() == Phase::Done && !in(g.body, old));
        const auto kept = j.plan().after;
        g.saves = 0; g.write_ticks.clear(); Order o = off(kept, &start); o.off = {kJacket}; j.start(Who::Jason, o, 0); bool once = false, came = false;
        run(g, j, [&](int) { if (j.phase() == Phase::Write && !once) { once = true; came = in(g.body, old); answers()[0].does(g); std::erase_if(g.body, [&](Kit k) { return k.id == old; }); } });
        const bool good = once && came && j.phase() == Phase::Stopped && g.write_ticks.empty() && std::any_of(j.log().begin(), j.log().end(), [](auto& x) { return x.starts_with("stops: the new look is off again"); });
        CHECK(good); if (!good) { std::printf("  the old jacket, came %d:\n", came); complain(j); }
    }
    // Take off brings back what Ace had put on before, and the place that one had kept is taken by the game: it gets another one, or Ace stops
    for (const std::uint32_t into : {0u, 0x5555000bu}) for (const bool full : {false, true}) for (const Phase at : {Phase::Dress, Phase::Settle, Phase::Write}) {
        const State start = clean(Who::Jason);
        const Entry a{Part::Piece, kUnknown, 0x022bd537, 0, true}, b{Part::Piece, kUnknown2, 0x022bd537, 0, true};
        Fake g(start); Job j(g, g_table, &g_items, kQuick);
        j.start(Who::Jason, put({a}), 0); run(g, j);
        const State one = g.truth; const auto first = j.plan().after;
        g.saves = 0; Order second = put({b}, first); second.original = &one;
        j.start(Who::Jason, second, 0); run(g, j);
        CHECK(j.phase() == Phase::Done && in(g.body, kUnknown2) && !in(g.body, kUnknown));
        const auto kept = j.plan().after;
        for (int i = 2; i < 22; ++i) if (one.places[i] == kUnknown && !g.truth.places[i]) g.truth.places[i] = kUnknown; // kept for Undo
        const auto place = std::find(g.truth.places.begin(), g.truth.places.end(), kUnknown);
        if (place == g.truth.places.end()) { CHECK(false); continue; }
        if (full) for (int i = 2; i < 22; ++i) if (!g.truth.places[i]) g.truth.places[i] = 0x66660000u + static_cast<std::uint32_t>(i);
        g.saves = 0; g.write_ticks.clear(); Order o = off(kept, &one); o.off = {kUnknown2}; j.start(Who::Jason, o, 0); bool once = false;
        run(g, j, [&](int) { if (j.phase() == at && !once) { once = true; *place = into; } }, true, false);
        const bool on = in(g.truth.find(swp::kWornRecord)->kits, kUnknown);
        const bool good = once && (!into || *place == into) && (j.phase() == Phase::Done ? on && g.in_place(kUnknown) : j.phase() == Phase::Stopped && !on && g.write_ticks.empty());
        CHECK(good);
        if (!good) { std::printf("  the place of the one before gets %08x, full %d, %d, on %d, has a place %d:\n", into, full, static_cast<int>(at), on, g.in_place(kUnknown)); complain(j); }
    }
    { // storing goes wrong while the game writes a hat into place 0: that one is not Ace's to take out
        const State start = clean(Who::Jason);
        for (const std::uint32_t hat : {0x55550001u, 0u}) {
            Fake g(start); g.broken_kind = "store"; g.on_store = [&] { g.truth.places[0] = hat; };
            Job j(g, g_table, &g_items, kQuick); j.start(Who::Jason, put({{Part::Piece, kJacket, 0x022bd537}}), 0); run(g, j);
            CHECK(j.phase() == Phase::Stopped && g.truth.places[0] == hat && !g.in_place(kJacket));
            if (j.phase() != Phase::Stopped || g.truth.places[0] != hat) complain(j);
        }
    }
    { // it never stops changing: a few times, then the old look is back
        const State start = clean(Who::Lucia);
        Fake g(start); const KitList body = g.body; Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, put({{Part::Hair, kLongHair}}), 0);
        int n = 0;
        run(g, j, [&](int) { if (j.phase() == Phase::Write) for (Kit& k : g.truth.find(0x2750d0b2)->kits) k.state = static_cast<std::uint32_t>(++n); });
        CHECK(j.phase() == Phase::Stopped && g.write_ticks.empty() && g.body == body && g.requests.empty() && j.message().find("Something changed") != std::string::npos);
    }
    { // no room is left because of what the game wrote: a head that can't be stored is not left on
        const State start = clean(Who::Lucia);
        Fake g(start); const KitList body = g.body; Job j(g, g_table, &g_items, kQuick); j.start(Who::Lucia, put({{Part::Head, kUnknown, 0, 0, true}}), 0); bool once = false;
        run(g, j, [&](int) { if (j.phase() == Phase::Write && !once) { once = true; for (int i = 2; i < 22; ++i) if (!g.truth.places[i]) g.truth.places[i] = 0x66660000u + static_cast<std::uint32_t>(i); } });
        CHECK(once && j.phase() == Phase::Stopped && g.write_ticks.empty() && g.body == body);
    }
}

// Hats, glasses and headphones: the game itself writes what is worn into place 0, 1 or 22 (seen in the real game). Ace lets it, looks if it
// did, uses none of its own places, and says that it has to be put on again after a load
static void hats()
{
    using Phase = Job::Phase;
    struct Hat { const char* name; std::uint32_t layer, slot; int place; }; // layer 0: a hat nobody knows
    const Hat all[] = {{"a cap", 0x9925c067, 0xa037e99f, 0}, {"a scarf", 0xb8f8d0ae, 0xa037e99f, 0}, {"glasses", 0xd49a5421, 0x671df70d, 1}, {"other glasses", 0xaa762282, 0x671df70d, 1}, {"headphones", 0xbcc9a791, 0x1078a25f, 22}, {"a hat nobody knows", 0, 0xa037e99f, 0}};
    const auto said = [](const Job& j, const char* text) { return j.message().find(text) != std::string::npos || std::any_of(j.warnings().begin(), j.warnings().end(), [&](auto& w) { return w.find(text) != std::string::npos; }); };
    for (const Hat& one : all) for (const Who w : {Who::Lucia, Who::Jason}) for (const bool outfit : {false, true}) {
        const Entry e = one.layer ? of_layer(w, one.layer, one.slot) : Entry{Part::Piece, kUnknown, one.slot, 0, true};
        struct { const char* name; std::uint32_t kit; int place; } h{one.name, e.kit, one.place};
        State start = clean(w);
        if (outfit) start.active = start.last = 0xfefd631d;
        const Order o = put({e});
        const auto what = [&](const Job& j) { std::printf("  %s, %s%s:\n", h.name, w == Who::Lucia ? "Lucia" : "Jason", outfit ? ", a saved outfit on" : ""); complain(j); };
        {
            Fake g(start); g.hats = {{h.kit, h.place}}; Job j(g, g_table, &g_items, kQuick);
            j.start(w, o, 0); run(g, j);
            State want = start; want.places[h.place] = h.kit;
            CHECK(j.phase() == Phase::Done && g.truth == want && g.truth == j.after());                  // in no outfit, and in none of Ace's places
            CHECK(in(g.body, h.kit) && said(j, "on again in the items menu"));
            if (j.phase() != Phase::Done || g.truth != want) { what(j); continue; }
            j.start(w, o, 0); g.saves = 0; run(g, j);
            CHECK(j.phase() == Phase::Stopped && g.truth == want);                                       // a second time does nothing
            CHECK(j.message().find("already on") != std::string::npos);
        }
        if (h.kit != kUnknown) { // the game does not take it: on, and Ace does not promise anything
            Fake g(start); Job j(g, g_table, &g_items, kQuick);
            j.start(w, o, 0); run(g, j);
            CHECK(j.phase() == Phase::Done && g.truth == start && said(j, "gone after the next load") && !said(j, "on again in the items menu"));
        }
        for (const bool loads : {true, false}) for (const Phase at : {Phase::Settle, Phase::Write}) { // it fails after it was on: the old one goes back
            Fake g(start); g.hats = {{h.kit, h.place}, {start.places[h.place], h.place}}; Job j(g, g_table, &g_items, kQuick);
            if (loads && start.places[h.place]) g.resident.insert(start.places[h.place]);
            const KitList body = g.body;
            j.start(w, o, 0); bool once = false; int off = 0;
            run(g, j, [&](int) { once = once || (j.phase() == at && in(g.body, h.kit)); g.is_ready = !once || ++off > 3; });
            const bool back = g.truth.places == start.places;
            CHECK(once && j.phase() == Phase::Stopped && !j.changed() && g.write_ticks.empty() && g.body == body && back == (loads && start.places[h.place]));
            CHECK(back != said(j, "items menu") && (back || (!said(j, "Nothing was changed") && !said(j, "Nothing was stored"))));
            if (j.phase() != Phase::Stopped || g.body != body) what(j);
        }
    }
    for (const Hat& one : {all[0], all[2], all[4]}) for (const Who w : {Who::Lucia, Who::Jason}) { // other clothes in the meantime, and the game has dressed the person anew: the new hat is still in its place
        const State start = clean(w); const Entry e = of_layer(w, one.layer, one.slot);
        Fake g(start); g.hats = {{e.kit, one.place}, {start.places[one.place], one.place}}; Job j(g, g_table, &g_items, kQuick);
        j.start(w, put({e}), 0); bool once = false;
        run(g, j, [&](int) { if (!once && j.phase() == Phase::Write && in(g.body, e.kit)) { once = true; g.truth.find(g.truth.active)->kits = {{0x44440001}}; g.resident.insert(0x44440001); g.body = g.truth.find(swp::kBaseLook)->kits; g.body.push_back({0x44440001}); } });
        const bool good = once && j.phase() == Phase::Stopped && g.truth.places[one.place] == e.kit && !said(j, "Nothing was changed") && !said(j, "Nothing was stored") && said(j, "may be others now. Look in the items menu.");
        CHECK(good); if (!good) { std::printf("  %s, dressed anew:\n", one.name); complain(j); }
    }
    for (const Who w : {Who::Lucia, Who::Jason}) { // place 0 has a piece of an outfit in it, and no hat: it is never worn to get it back there, and it isn't called a hat
        const Hat& one = all[0]; const Entry e = of_layer(w, one.layer, one.slot);
        State start = clean(w); start.places[0] = kJacket; start.find(0xfefd631d)->kits.push_back({kJacket});
        Fake g(start); g.hats = {{e.kit, 0}}; g.resident.insert(kJacket); Job j(g, g_table, &g_items, kQuick); const KitList body = g.body;
        j.start(w, put({e}), 0); bool once = false; int off = 0, wore = 0;
        run(g, j, [&](int) { once = once || (j.phase() == Phase::Write && in(g.body, e.kit)); g.is_ready = !once || ++off > 3; wore += in(g.body, kJacket); });
        const bool good = once && j.phase() == Phase::Stopped && g.body == body && !wore && said(j, "has lost its storage place") && !said(j, "Your hat is") && !said(j, "Nothing was changed");
        CHECK(good); if (!good) { std::printf("  no hat in place 0, worn %d times:\n", wore); complain(j); }
    }
    const auto place = [&](std::uint32_t k) { return worn_place(&g_items, g_table, k); };
    CHECK(place(0x6413ce09) == 0 && place(0x80c75958) == 0 && place(0xcb81cbef) == -1 && place(kJacket) == -1 && place(kUnknown) == -1); // cb81cbef: a mask with the layer of a scarf
}

// For some thousand hats, glasses and headphones the list knows no layer. Then their kind says where the game keeps them, or a label
// would promise that they stay on after a load
static void hats_without_a_layer()
{
    int kinds[3] = {}, masks = 0;
    for (std::uint32_t row = 0; row < g_items.size(); ++row) {
        const auto i = g_items.at(row);
        if (g_table.layer(i.id).id) continue;
        const int kind = i.kind_name == "Hats and caps" ? 0 : i.kind_name == "Glasses" ? 1 : i.kind_name == "Headphones" ? 2 : -1;
        const int place = worn_place(&g_items, g_table, i.id);
        if (i.kind_name == "Masks") { ++masks; CHECK(place == -1); }
        if (kind < 0 || i.probably) { CHECK(place == -1); continue; } // what only looks like a hat is no hat
        ++kinds[kind];
        CHECK(place == (kind == 0 ? 0 : kind == 1 ? 1 : 22));
    }
    CHECK(kinds[0] > 300 && kinds[1] > 300 && kinds[2] > 10);
    CHECK(worn_place(&g_items, g_table, 0xed843525) == 0 && worn_place(nullptr, g_table, 0xed843525) == -1); // the first card under Hats for Jason
    std::printf("  without a layer: %d hats, %d glasses, %d headphones, %d masks\n", kinds[0], kinds[1], kinds[2], masks);
}
// A new hair color takes the old hair color away and nothing else: the older lists call the colors of armpits, legs, brows and
// beards a hair color too, and those of 12 pieces went off without a word.
static bool g_show = false; // a third argument: name every color that goes
static void only_the_hair_colour()
{
    constexpr std::uint32_t kScalp = 0x83bc550a, kJetBlack = 0x09002d44;
    int looks = 0, others = 0; std::set<std::uint32_t> kinds, seen;
    for (const auto& p : swp::people()) for (const auto* some : {&p.face, &p.hair, &p.body}) {
        const KitList l = swp::kits(*some);
        const Entry e{Part::HairColour, kJetBlack, 0, 0, false};
        KitList out; ++looks;
        CHECK(record(g_table, p.who, l, {&e, 1}, {}, out));
        int went = 0;
        for (const Kit k : l) {
            const Layer at = g_table.layer(k.id);
            if (at.id && at.id != kScalp) {
                if (g_table.known(p.who, k.id).parts & bit(Part::HairColour)) { ++others; kinds.insert(at.id); seen.insert(k.id); }
                if (!in(out, k.id)) std::printf("  %s: %08x of layer %08x went with the hair color\n", p.id, k.id, at.id);
                CHECK(in(out, k.id));
            }
            went += !in(out, k.id);
            if (g_show && !in(out, k.id) && k.id != kJetBlack) { const auto i = g_items.find(k.id); std::printf("  goes %s %08x layer %08x %s\n", p.id, k.id, at.id, i < 0 ? "-" : std::string(g_items.at(static_cast<std::uint32_t>(i)).name).c_str()); }
        }
        CHECK(went <= 1 || !g_table.layer(kJetBlack).id);
    }
    std::printf("hair color: %d lists of people, %d pieces of other layers in them (%d different, on %d layers) stay\n", looks, others, static_cast<int>(seen.size()), static_cast<int>(kinds.size()));
    CHECK(others > 0);
}

int wmain(
int argc, wchar_t** argv)
{
    if (argc < 3 || g_table.open(argv[1]) != FileError::None) { std::puts("no hash table"); return 1; }
    if (const auto e = g_items.open(argv[2]); e != ace::items::Error::none) { std::printf("%s\n", ace::items::text(e)); return 1; }
    g_show = argc > 3;
    only_the_hair_colour(); the_game_answers(); hats(); hats_without_a_layer();
    normal(); not_stored_in_full(); plans(); bad_moments(); after_a_load(); every_step_fails();
    std::printf("live_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
