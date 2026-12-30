// Outfits and sliders go on in a pretend game (hash/test/world.hpp, not the real one) through swap::Job, and come off again
// exactly. Also with every single game call failing once.
//   game_test.exe ace-hash.bin ace-items.bin
#include "common.hpp"
#include "world.hpp"

namespace {
using Phase = swap::Job::Phase;
std::mt19937 g_random(20261227);
int pick(int n) { return static_cast<int>(g_random() % static_cast<unsigned>(n)); }

struct Actions {                            // the least the plugin has to do around the job
    World& w;
    swap::Job job{w};
    std::int64_t clock = 0;
    std::vector<int> held;
    explicit Actions(World& world) : w(world) {}
    ~Actions() { for (const int r : held) w.release(r); }
    bool hold(Who who, const Change& c)
    {
        std::vector<int> asked;
        for (const Kit k : c.hold) if (const int r = w.request_wearer(who, k, 0)) { asked.push_back(r); held.push_back(r); } else return false;
        for (int i = 0; i < 10; ++i) w.frame();
        for (const int r : asked) if (w.poll(r) != Poll::Ready) return false;
        return std::all_of(c.load.begin(), c.load.end(), [&](Kit k) { return w.loaded(k); });
    }
    Phase run(Who who, const swap::Request& r, const KitList* body = nullptr)
    {
        job.start(who, r, clock, body);
        for (int i = 0; i < 3000 && job.busy(); ++i) {
            job.tick(clock += 100);
            if (job.phase() == Phase::Ask) job.answer(true);
            if (job.phase() == Phase::WaitSave && i % 40 == 39) w.save_now();
            w.frame();
        }
        return job.phase();
    }
};
bool same_state(const State& a, const State& b)
{
    if (a.places != b.places || a.active != b.active || a.last != b.last || a.records.size() != b.records.size() || a.hair_rows != b.hair_rows) return false;
    for (std::size_t i = 0; i < a.records.size(); ++i) if (a.records[i].slot != b.records[i].slot || sorted(a.records[i].kits) != sorted(b.records[i].kits)) return false;
    return true;
}
World make_world(const Data& d, Who who)
{
    State a = look_of(d.table, Who::Lucia), b = look_of(d.table, Who::Jason);
    if (pick(3) == 0) (who == Who::Lucia ? a : b).active = 0xfefd631d; // a saved outfit is on
    World w(d.table, a, b);
    w.played = World::idx(who);
    w.guard = {{0, 0x55555551}, {1, 0x55555552}, {2, 0x55555554}, {22, 0x55555553}};
    return w;
}
// pieces that need nobody to hold them are always there in the real game; the pretend one has to be told
void always(World& w, const Change& c) { for (const Kit k : c.load) if (!in(c.hold, k.id)) { w.always.insert(k.id); w.keeps.insert(k.id); } }

void round_trip(const Data& d, Who who, World& w, Actions& a, const Change& c, const std::vector<hash::Remembered>& kept, bool stays)
{
    always(w, c);
    const int me = World::idx(who);
    const State first = w.st[me], other = w.st[1 - me];
    const KitList body = w.ped[me];
    CHECK(same_state(first, c.before));
    CHECK(a.hold(who, c));
    swap::Request r = c.request();
    r.custom = hash::for_swap(d.table, kept);
    const Phase p = a.run(who, r);
    CHECK(p == Phase::Done);
    if (p != Phase::Done) std::printf("   %s\n", a.job.message().c_str());
    CHECK(same_state(w.st[me], c.after));
    CHECK(same_state(w.st[1 - me], other));
    for (const auto& x : c.records) if (x.slot == swap::kWornRecord) {
        for (const Kit k : x.after) CHECK(in(w.ped[me], k.id));
        for (const Kit k : x.before) if (!in(x.after, k.id)) { bool look = false; for (auto& l : c.after.records) look = look || (l.slot == swap::kBaseLook && in(l.kits, k.id)); CHECK(look || !in(w.ped[me], k.id)); }
    }
    if (stays && !w.files.empty()) {        // quit and load: every piece the plan does not warn about is there
        const auto [s, l] = w.reload(w.files.back(), me);
        for (std::size_t i = 0; i < s.records.size(); ++i) for (const Kit k : c.after.records[i].kits)
            if (std::find(c.will_not_stay.begin(), c.will_not_stay.end(), k.id) == c.will_not_stay.end() && (in(c.load, k.id) || d.table.is_own(who, k.id))) CHECK(in(s.records[i].kits, k.id));
    }
    const Phase back = a.run(who, c.way_back(), &body);
    CHECK(back == Phase::Done);
    CHECK(same_state(w.st[me], first));
    CHECK(sorted(w.ped[me]) == sorted(body));
    CHECK(w.err.empty());
    for (auto& e : w.err) std::printf("   %s\n", e.c_str());
}

codes::Outfit some_outfit(const Data& d, Who who)
{
    codes::Outfit o{to_codes(who), kPlainOutfit, 0, {}};
    const int n = 1 + pick(14);
    for (int i = 0; i < 40000 && static_cast<int>(o.garments.size()) < n; ++i) {
        const items::Item x = d.index.at(static_cast<u32>(pick(static_cast<int>(d.index.size()))));
        if (x.tab != items::Tab::clothing && pick(50)) continue;
        if (pick(3) && !(x.who & (who == Who::Lucia ? items::kLucia : items::kJason))) continue;
        o.garments.push_back({x.id, x.state_count ? x.states[0] : swap::kBaseState});
    }
    if (pick(3) == 0) o.garments.push_back({0x12345678u + g_random() % 1000, swap::kBaseState});
    return o;
}
codes::BodyShape some_body()
{
    codes::BodyShape b;
    for (const auto& s : codes::body_sliders()) if (pick(3)) CHECK(b.set(s.layer, s.steps[static_cast<std::size_t>(pick(static_cast<int>(s.steps.size())))].kit) == codes::Error::none);
    return b;
}
} // namespace

int main(int argc, char** argv)
{
    Data d;
    if (!d.open(argc, argv)) return 2;
    const int scale = argc > 3 ? std::atoi(argv[3]) : 1;
    int outfits = 0, bodies = 0, stored = 0, faults = 0, broken = 0;
    for (int n = 0; n < 250 * scale; ++n) {  // one change and back
        const Who who = pick(2) ? Who::Jason : Who::Lucia;
        World w = make_world(d, who);
        Actions a(w);
        const State now = w.st[World::idx(who)];
        if (n % 2) {
            const auto p = plan_outfit(d.lists, now, some_outfit(d, who), {.unknown_too = true});
            if (p.can != Can::Yes) continue;
            ++outfits; stored += static_cast<int>(p.change.store.size());
            round_trip(d, who, w, a, p.change, p.kept, true);
        } else {
            const auto p = pick(2) ? plan_body(d.lists, now, some_body()) : plan_slider(d.lists, now, static_cast<std::size_t>(pick(35)), pick(5));
            if (p.can != Can::Yes) continue;
            ++bodies; stored += static_cast<int>(p.change.store.size());
            round_trip(d, who, w, a, p.change, {}, true);
        }
    }
    int chains = 0;
    for (int n = 0; n < 60 * scale; ++n) {   // five changes on top of each other, then all the way back in one step
        const Who who = pick(2) ? Who::Jason : Who::Lucia;
        World w = make_world(d, who);
        Actions a(w);
        const int me = World::idx(who);
        const State first = w.st[me];
        const KitList body = w.ped[me];
        std::vector<hash::Remembered> kept;
        State last = first;
        for (int i = 0; i < 5; ++i) {
            Change c;
            std::vector<hash::Remembered> then = kept;
            if (pick(2)) { auto p = plan_outfit(d.lists, w.st[me], some_outfit(d, who), {.unknown_too = true, .kept = kept}); if (p.can != Can::Yes) continue; c = std::move(p.change); then = p.kept; }
            else { auto p = plan_body(d.lists, w.st[me], some_body()); if (p.can != Can::Yes) continue; c = std::move(p.change); }
            always(w, c);
            CHECK(a.hold(who, c));
            swap::Request r = c.request();
            r.custom = hash::for_swap(d.table, then);
            CHECK(a.run(who, r) == Phase::Done);
            CHECK(same_state(w.st[me], c.after));
            kept = then; last = w.st[me];
            for (int i2 = 0; i2 < swap::kPlaces; ++i2) if (const u32 k = last.places[static_cast<std::size_t>(i2)]; k && k != first.places[static_cast<std::size_t>(i2)]) {
                bool used = false; // nothing Ace stored is left behind
                for (auto& r2 : last.records) used = used || in(r2.kits, k);
                CHECK(used);
            }
        }
        swap::Request undo;
        undo.kind = swap::Request::Kind::Undo; undo.before = &first; undo.after = &last;
        if (same_state(first, last)) continue;
        CHECK(a.run(who, undo, &body) == Phase::Done);
        CHECK(same_state(w.st[me], first));
        CHECK(sorted(w.ped[me]) == sorted(body));
        CHECK(w.err.empty());
        for (auto& e : w.err) std::printf("   %s\n", e.c_str());
        ++chains;
    }
    for (int n = 0; n < 6 * scale; ++n) for (const int mode : {1, 2, 5}) { // every call fails once: all or nothing, or "do not save"
        const Who who = n % 2 ? Who::Jason : Who::Lucia;
        const unsigned seed = g_random();
        for (int at = 1; at < 400; ++at) {
            g_random.seed(seed);
            World w = make_world(d, who);
            Actions a(w);
            const int me = World::idx(who);
            Change c;
            if (n % 3) c = plan_outfit(d.lists, w.st[me], some_outfit(d, who), {.unknown_too = true}).change; else c = plan_body(d.lists, w.st[me], some_body()).change;
            if (!c.any()) break;
            always(w, c);
            CHECK(a.hold(who, c));
            const State first = w.st[me];
            w.calls = 0; w.fail_at = at; w.mode = mode;
            const Phase p = a.run(who, c.request());
            if (w.kind_at.empty()) break;    // the job needs fewer calls than that
            ++faults;
            if (p == Phase::Broken) ++broken;
            else CHECK(same_state(w.st[me], p == Phase::Stopped ? first : c.after));
            CHECK(p >= Phase::Done);
            if (mode != 5) CHECK(w.err.empty());
        }
        g_random.seed(seed + 1);
    }
    std::printf("game_test: %d outfits, %d bodies, %d chains, %d places used, %d faults (%d ended with \"don't save\"); %d checks, %d failed\n", outfits, bodies, chains, stored, faults, broken, g_checks, g_failed);
    return g_failed ? 1 : 0;
}
