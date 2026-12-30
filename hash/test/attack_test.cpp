// The job in bad moments, against the pretend game of world.hpp: every call failing in six ways, saves and save loads at every
// tick, the other character, full places, two hashes in a row. After every run the same rules are checked.
//   attack_test.exe ace-hash.bin ace-items.bin [speed]
#include "world.hpp"
#include <chrono>
static Table T; static ace::items::Index C;
static std::map<std::string, int> g_fail; static std::map<std::string, std::string> g_first; static int g_checks = 0;
static std::string g_where;
#define EXPECT(x, name) do { ++g_checks; if (!(x)) { if (!g_fail[name]++) g_first[name] = g_where; } } while (0)
using Phase = Job::Phase;
constexpr u32 U1 = 0x12345678, U2 = 0x12345679, U3 = 0x1234567a, HEAD = 0xaec9b72f, HAIR = 0xd0ca3df5, JACKET = 0x91ad10a3, JSLOT = 0x022bd537;
static constexpr swp::Limits Q{1000, 6000, 1500, 300, 1000, 500, 3000, 2500, 2, 6};
static State L, J;

struct Case { const char* name; Who who; std::vector<Entry> e; bool outfit = false, bare = false; };
static std::vector<Case> cases()
{
    return {{"known head", Who::Lucia, {{Part::Head, HEAD}}}, {"unknown head", Who::Lucia, {{Part::Head, U1, 0, 0, true}}},
            {"hair+tattoo", Who::Lucia, {{Part::Hair, HAIR}, {Part::Tattoo, U2, 0, 0, true}}}, {"jacket bare", Who::Jason, {{Part::Piece, JACKET, JSLOT}}, false, true},
            {"jacket, saved outfit on", Who::Jason, {{Part::Piece, JACKET, JSLOT}}, true}, {"skin", Who::Jason, {{Part::Skin, U3, 0, 0, true}}}};
}
static World world(const Case* c = nullptr)
{
    State l = L, j = J; if (c && c->outfit) (c->who == Who::Lucia ? l : j).active = (c->who == Who::Lucia ? l : j).last = 0xfefd631d;
    World w(T, l, j); w.played = c && c->who == Who::Jason; w.keeps = w.always; w.extra = {U1, HEAD}; if (c) for (auto& e : c->e) w.u1_is_head = w.u1_is_head || e.part == Part::Head;
    for (int i = 0; i < 23; ++i) if (w.st[w.played].places[i]) w.guard[i] = w.st[w.played].places[i];
    w.home = World::sorted_ids(w.ped[w.played]);
    return w;
}
static Order put(const Case& c) { Order o; o.custom = c.e; o.bare = c.bare; return o; }
struct Run { std::function<void(World&, Job&, int)> before; int max = 3000; bool save = true, yes = true; };
static bool lost(const Job& j) { for (auto& w : j.warnings()) if (w.find("gone after the next load") != std::string::npos) return true; return j.message().find("gone after the next load") != std::string::npos; }
static int go(World& w, Job& j, const Run& r = {})
{
    int t = 1;
    for (; t < r.max && j.busy(); ++t) {
        w.frame();
        if (r.before) r.before(w, j, t);
        if (j.phase() == Phase::Ask) j.answer(r.yes);
        if (r.save && j.phase() == Phase::WaitSave && !w.save_left && t % 12 == 0) w.save_now();
        j.tick(t * 100);
    }
    return t;
}
static std::string where(const char* c, const char* what, int n = 0) { return std::string(c) + ", " + what + " " + std::to_string(n); }
static bool one_head(const State& s, const State& was, bool u1)
{
    // unknown heads count as heads here
    for (auto& r : s.records) {
        const Record* o = was.find(r.slot); if (!o) continue;
        const auto heads = [&](const KitList& l) { int n = 0; for (Kit k : l) n += T.fits(s.who, k.id, Part::Head) || (u1 && (k.id == U1 || k.id == 0x00c0ffee)); return n; };
        if (heads(o->kits) != heads(r.kits) && !(r.slot == swp::kWornRecord && heads(r.kits) <= 1)) return false;
    }
    return true;
}
static bool same(const State& a, const State& b) { return a.records == b.records && a.places == b.places && a.active == b.active && a.last == b.last && a.hair_rows == b.hair_rows; }
// the rules that hold after EVERY run
static void rules(World& w, Job& j, const State& start, const KitList& body, const Case& c, bool permanent = false)
{
    const int me = World::idx(c.who); const std::string m = j.message();
    for (auto& e : w.err) EXPECT(false, e);
    EXPECT(!j.busy(), "the job never ends");
    EXPECT(w.write_ticks.size() <= 1, "writes in more than one tick");
    EXPECT(!m.empty(), "no message");
    if (j.phase() == Phase::Stopped) {
        EXPECT(same(w.st[me], start), "Stopped, but the lists or places are different");
        EXPECT(!j.changed(), "Stopped, but changed() is true");
        if (!permanent && m.find("looks wrong") == std::string::npos) { for (int i = 0; i < 20; ++i) w.frame(); EXPECT(sorted(w.ped[me]) == sorted(body), "Stopped without a hint, but the body is different"); }
    }
    if (j.phase() == Phase::Done || j.phase() == Phase::NotSaved) EXPECT(one_head(w.st[me], start, w.u1_is_head), "an outfit has no head or two");
    if (j.phase() == Phase::Broken) EXPECT(m.find("Don't save") != std::string::npos, "Broken without a warning");
    if (j.phase() == Phase::Done) {
        EXPECT(!w.files.empty(), "Done without a save");
        if (!w.files.empty()) {
            const auto& f = w.files.back(); auto [s, l] = w.reload(f, me);
            bool all = same(f.who.at(me), w.st[me]); for (auto& e : j.plan().custom) all = all && in(l, e.kit);
            EXPECT(all || lost(j), "says Saved, but the save does not hold the look");
            const bool plain = m.find("aved") != std::string::npos && m.find("gone") == std::string::npos;
            if (c.e.size()) for (auto& e : c.e) EXPECT(in(w.ped[me], e.kit), "Done, but the piece is not on the person");
            EXPECT(all || !plain, "the message itself says Saved without the loss");
        }
    }
    for (auto& f : w.files) if (j.phase() == Phase::Stopped) { // nothing may be left in a save that was made on the way
        auto [s, l] = w.reload(f, me); bool head = false; for (Kit k : l) head = head || T.fits(c.who, k.id, Part::Head);
        EXPECT(head || m.find("save") != std::string::npos, "a save made on the way has no head, and the player is not told");
        EXPECT(!f.torn || same(f.who.at(me), start) || m.find("save") != std::string::npos, "a save caught the half-written lists, and the player is not told");
    }
}
static void leaks(World& w) { const std::size_t own = w.kind_at == "release" || w.kind_at == "drop_body"; if (w.sticky != "release") EXPECT(w.req.size() <= own, "requests are never let go"); if (w.sticky != "drop_body") EXPECT(w.coll.size() <= own, "a collection is never let go"); for (auto& e : w.err) EXPECT(false, e); }

static int calls_of(const Case& c, int save_len = 5) { World w = world(&c); w.save_len = save_len; Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j); if (j.phase() != Phase::Done) { std::printf("%s: %s\n", c.name, j.message().c_str()); for (auto& l : j.log()) std::printf("   %s\n", l.c_str()); } return w.calls; }

static void plain()
{
    for (auto& c : cases()) { g_where = c.name; World w = world(&c); const State s = w.st[w.played]; const KitList b = w.ped[w.played];
        { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j); EXPECT(j.phase() == Phase::Done, "a plain run is not Done"); if (j.phase() == Phase::Done) for (auto& e : c.e) EXPECT(in(w.ped[w.played], e.kit), "a plain run is Done, but the piece is not on the person"); rules(w, j, s, b, c); } leaks(w); }
}
static void every_call()
{
    std::map<std::string, std::map<std::string, int>> out;
    for (auto& c : cases()) { const int n = calls_of(c) + 5;
        for (int mode = 0; mode < 6; ++mode) for (int at = 1; at <= n; ++at) {
            World w = world(&c); w.fail_at = at; w.mode = mode; const State s = w.st[w.played]; const KitList b = w.ped[w.played];
            static const char* names[] = {"says no at call", "lies at call", "stays broken from call", "throws at call", "keeps throwing from call", "a save starts inside call"};
            { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j); g_where = where(c.name, names[mode], at) + " (" + w.kind_at + ") -> " + j.message(); rules(w, j, s, b, c, mode == 2 || mode == 4); ++out[names[mode]][j.phase() == Phase::Done ? "done" : j.phase() == Phase::NotSaved ? "not saved" : j.phase() == Phase::Stopped ? "stopped" : "broken"]; }
            w.mode = 0; leaks(w);
        } }
    for (auto& [k, m] : out) { std::printf("  %-28s", k.c_str()); for (auto& [a, b] : m) std::printf(" %s %d", a.c_str(), b); std::puts(""); }
}
static void never_answers()
{
    for (auto& c : cases()) for (int kind = 0; kind < 4; ++kind) {
        World w = world(&c); const State s = w.st[w.played]; const KitList b = w.ped[w.played];
        (kind == 0 ? w.req_never : kind == 1 ? w.body_never : kind == 2 ? w.saving_forever : w.saving_forever) = true;
        { Job j(w, T, &C, Q); j.start(c.who, put(c), 0);
          go(w, j, {[&](World& x, Job& k, int) { if (kind == 3) x.saving_forever = k.phase() == Phase::WaitSave; }, 3000, false}); g_where = where(c.name, "never answers", kind) + " -> " + j.message(); rules(w, j, s, b, c); } leaks(w);
    }
}
static void switches_and_loads()
{
    State other = L; { // another save of the same character: other hair colour list, other clothes, other places
        other.find(swp::kWornRecord)->kits.pop_back(); for (auto& r : other.records) if (r.slot != swp::kWornRecord && r.kits.size() > 3) r.kits.pop_back(); other.places[5] = 0x55555557; }
    State otherj = J; otherj.find(swp::kWornRecord)->kits.pop_back(); otherj.places[5] = 0x55555558;
    for (auto& c : cases()) for (int hold : {0, 1, 8, 60}) for (int at = 1; at < 45; ++at) for (int what = 0; what < 5; ++what) {
        World w = world(&c); const int me = w.played; State s = w.st[me]; KitList b = w.ped[me]; bool did = false; w.guard_on = what < 2;
        { Job j(w, T, &C, Q); j.start(c.who, put(c), 0);
          const bool never_save = what == 4;
          go(w, j, {[&](World& x, Job& k, int t) {
              if (t == at) { did = true;
                  if (what == 0) x.played = 1 - me;                                       // the other character, for a while
                  else if (what == 1) x.blocked = hold;                                   // cutscene
                  else if (what == 2 || what == 4) { x.load(other, otherj, hold); s = x.st[me]; b = x.ped[me]; } // another save
                  else { x.load(L, J, hold); s = x.st[me]; b = x.ped[me]; }               // the last save again
              }
              if (what == 0 && t == at + hold + 1) { x.played = me; x.redress(me); }
              (void)k; }, 3000, !never_save});
          static const char* n[] = {"other character at tick", "not ready at tick", "another save loaded at tick", "the save loaded again at tick", "another save loaded, nothing saved after, at tick"};
          g_where = where(c.name, n[what], at) + " for " + std::to_string(hold) + " -> " + j.message();
          if (did && what >= 2) {
              for (auto& e : w.err) EXPECT(false, e);
              for (int i = 0; i < 30; ++i) w.frame();
              const bool on = !same(w.st[me], s);
              if (!j.changed()) { EXPECT(!on, "a loaded save was changed by a job that says it changed nothing"); if (j.message().find("looks wrong") == std::string::npos) EXPECT(sorted(w.ped[me]) == sorted(b), "the look of the old save was put on in the loaded save"); else EXPECT(sorted(w.ped[me]) == sorted(b), "the look of the old save was put on in the loaded save (with a hint)"); }
              if (j.phase() == Phase::Done) EXPECT(on, "Done, but the loaded save has nothing of it");
              if (j.phase() == Phase::NotSaved && !on) EXPECT(j.message().find("Save the game to keep") == std::string::npos, "says \"save the game to keep this\" after another save was loaded without it");
          } else rules(w, j, s, b, c);
        } leaks(w);
    }
}
static void saves_at_every_tick()
{
    for (auto& c : cases()) for (bool writes_back : {false, true}) for (int len : {1, 5, 25}) for (int at = 1; at < 50; ++at) {
        World w = world(&c); w.save_len = len; w.ped_into_lists = writes_back; const State s = w.st[w.played]; const KitList b = w.ped[w.played];
        { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j, {[&](World& x, Job&, int t) { if (t == at) x.save_now(); }, 3000, false});
          g_where = where(c.name, writes_back ? "save (game writes the person into the lists) at tick" : "save at tick", at) + ", length " + std::to_string(len) + " -> " + j.message();
          const auto pieces = [](const State& a, const State& b2) { for (auto& r : a.records) if (sorted(r.kits) != sorted(b2.find(r.slot)->kits)) return false; return true; };
          if (writes_back && pieces(w.st[w.played], s) && !same(w.st[w.played], s)) continue;
          if (writes_back && !same(w.st[w.played], s) && j.phase() == Phase::Stopped) { EXPECT(false, "Stopped, but the save wrote the tried-on look into the lists"); }
          else rules(w, j, s, b, c);
          EXPECT(w.puts_in_save == 0, "dressed while a save was running");
        } leaks(w);
    }
}
static void places_full()
{
    for (auto& c : cases()) for (int free = 0; free <= 18; ++free) for (bool yes : {true, false}) for (bool nobody : {false, true}) {
        World w = world(&c); const int me = w.played; int left = free;
        for (int i : {4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 3, 12}) if (!w.st[me].places[i]) { if (left) --left; else { w.st[me].places[i] = 0x66660000u + i; w.guard[i] = w.st[me].places[i]; } }
        if (nobody) for (auto& e : c.e) w.nobody.insert(e.kit);
        const State s = w.st[me]; const KitList b = w.ped[me];
        { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j, {{}, 3000, true, yes}); g_where = where(c.name, "free places", free) + (nobody ? ", nobody wears it" : "") + " -> " + j.message();
          rules(w, j, s, b, c); if (nobody) EXPECT(j.phase() == Phase::Stopped, "nobody wears it, but it went on"); } leaks(w);
    }
}
// the second change starts when the first is saved
static void two_in_a_row()
{
    const Entry a[] = {{Part::Tattoo, U1, 0, 0, true}, {Part::Overlay, U1, 0, 0, true}, {Part::Piece, U1, JSLOT, 0, true}, {Part::Head, HEAD}};
    const Entry b[] = {{Part::Tattoo, U2, 0, 0, true}, {Part::Hair, HAIR}, {Part::Piece, U2, JSLOT, 0, true}, {Part::Head, U1, 0, 0, true}};
    for (int x = 0; x < 4; ++x) for (int y = 0; y < 4; ++y) for (int free : {0, 1, 2, 9}) for (int ending = 0; ending < 4; ++ending) {
        if (a[x].kit == b[y].kit) continue;
        Case c{"two in a row", Who::Lucia, {a[x]}}; World w = world(&c); int left = free;
        for (int i : {4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 3, 12}) if (!w.st[0].places[i]) { if (left) --left; else { w.st[0].places[i] = 0x66660000u + i; w.guard[i] = w.st[0].places[i]; } }
        const State first = w.st[0]; const KitList firstbody = w.ped[0];
        { Job j(w, T, &C, Q); j.start(Who::Lucia, put(c), 0); go(w, j);
          g_where = "two in a row: first " + hex(a[x].kit) + " part " + std::to_string(int(a[x].part)) + ", free " + std::to_string(free) + " -> " + j.message(); rules(w, j, first, firstbody, c);
          if (j.phase() != Phase::Done) continue;
          const State one = w.st[0]; const KitList onebody = w.ped[0]; const auto kept = j.plan().after; w.files.clear(); w.write_ticks.clear(); w.err.clear();
          Case d{"", Who::Lucia, {b[y]}}; for (auto& e : d.e) w.u1_is_head = w.u1_is_head || e.part == Part::Head; Order o = put(d); o.earlier = kept; o.original = &first; if (ending == 1) w.nobody.insert(b[y].kit);
          if (ending == 3) { o = {}; o.kind = Order::Kind::TakeOff; o.earlier = kept; o.original = &first; d.e.clear(); }
          j.start(Who::Lucia, o, 0); go(w, j, {[&](World&, Job& k, int t) { if (ending == 2 && t == 8) k.cancel(); }});
          static const char* n[] = {"", " (the second is not found)", " (the second is cancelled)", " (taken off)"};
          g_where = "two in a row: " + hex(a[x].kit) + " part " + std::to_string(int(a[x].part)) + " then " + hex(b[y].kit) + " part " + std::to_string(int(b[y].part)) + n[ending] + ", free " + std::to_string(free) + " -> " + j.message();
          EXPECT(j.phase() != Phase::Broken, "a second change without any fault ends in \"Don't save\"");
          rules(w, j, one, onebody, d);
          if (j.phase() == Phase::Done && ending == 3) { EXPECT(same(w.st[0], first), "taken off, but not as before"); EXPECT(sorted(w.ped[0]) == sorted(firstbody), "taken off, but the body is not as before"); }
          if (j.phase() == Phase::Done && ending == 0 && a[x].part != b[y].part) { EXPECT(in(w.st[0].find(swp::kWornRecord)->kits, a[x].kit) || in(w.st[0].find(swp::kBaseLook)->kits, a[x].kit), "the first hash fell off when the second came"); EXPECT(in(w.ped[0], a[x].kit), "the first hash fell off the person when the second came"); }
        } leaks(w);
    }
}
static void after_restart_take_off()
{
    // a new session: nothing is loaded but the stored pieces. Unknown hashes that nobody wears come off and what was there comes back
    for (auto& c : cases()) for (bool copy : {true, false}) { World w = world(&c); const State first = w.st[w.played]; State one; std::vector<Remembered> kept;
        { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j); one = w.st[w.played]; kept = j.plan().after; } if (kept.empty()) continue;
        World n = world(&c); n.st[n.played] = one; n.share(); n.redress(n.played); n.nobody = {U1, U2, U3}; n.guard_on = false; const State s = n.st[n.played]; const KitList b = n.ped[n.played];
        { Job j(n, T, &C, Q); Order o; o.kind = Order::Kind::TakeOff; o.earlier = kept; if (copy) o.original = &first; j.start(c.who, o, 0); go(n, j); g_where = std::string(c.name) + ", taken off after a restart -> " + j.message();
          EXPECT(j.phase() == Phase::Done, "take off after a restart fails"); if (copy && !c.outfit) EXPECT(same(n.st[n.played], first), "take off after a restart is not as before"); for (auto& e : c.e) for (auto& r : n.st[n.played].records) EXPECT(!in(r.kits, e.kit), "still there after take off"); Case d = c; d.e.clear(); rules(n, j, s, b, d); } leaks(n);
        // swap's Undo with the job's own copies
        if (copy) { World u = world(&c); u.st[u.played] = one; u.share(); u.redress(u.played); swp::Job j(u, Q); swp::Request r; r.kind = swp::Request::Kind::Undo; r.before = &first; r.after = &one; j.start(c.who, r, 0);
          for (int t = 1; t < 3000 && j.busy(); ++t) { u.frame(); if (j.phase() == swp::Job::Phase::WaitSave && u.files.empty()) u.save_now(); j.tick(t * 100); }
          g_where = std::string(c.name) + ", swap Undo -> " + j.message(); EXPECT(j.phase() == swp::Job::Phase::Done && same(u.st[u.played], first), "swap's Undo is not as before"); }
    }
}
static void destroyed_and_misused()
{
    for (auto& c : cases()) for (int at = 1; at < 45; ++at) { World w = world(&c); { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); for (int t = 1; t < at; ++t) { w.frame(); j.tick(t * 100); } } g_where = where(c.name, "job destroyed at tick", at); leaks(w);
        World v = world(&c); const State s = v.st[v.played]; const KitList b = v.ped[v.played]; { Job j(v, T, &C, Q); j.start(c.who, put(c), 0); go(v, j, {[&](World&, Job& k, int t) { if (t == at) k.release_all(); }}); g_where = where(c.name, "release_all while busy at tick", at) + " -> " + j.message(); rules(v, j, s, b, c); } leaks(v);
        World q = world(&c); const State s2 = q.st[q.played]; const KitList b2 = q.ped[q.played]; { Job j(q, T, &C, Q); j.start(c.who, put(c), 0); go(q, j, {[&](World&, Job& k, int t) { if (t == at) k.cancel(); }}); g_where = where(c.name, "cancelled at tick", at) + " -> " + j.message(); rules(q, j, s2, b2, c); } leaks(q); }
}
// a piece of the outfit worn now is not loaded any more (something let it go)
static void old_piece_gone()
{
    for (auto& c : cases()) { if (c.outfit) continue; World w = world(&c); const int me = w.played; w.nobody = {0x0dead001}; const u32 gone = 0x0dead001; w.st[me].find(swp::kWornRecord)->kits.push_back({gone}); w.redress(me); const State s = w.st[me]; const KitList b = w.ped[me];
        { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j); g_where = std::string(c.name) + ", an old piece is not loaded -> " + j.message(); EXPECT(in(w.st[me].find(swp::kWornRecord)->kits, gone), "an old piece that was not loaded was thrown out of the outfit"); if (c.e[0].part != Part::Skin) rules(w, j, s, b, c); } leaks(w); }
}
static void unreadable_outfit()
{
    // a hash sits in a saved outfit that cannot be read; the next hash replaces it elsewhere. Its place must stay
    State s = L; s.places[11] = U1; for (auto& r : s.records) if (r.slot == swp::kBaseLook) r.kits.push_back({U1});
    s.find(0xfefd631d)->kits.clear(); s.find(0xfefd631d)->readable = false;
    Order o; o.kind = Order::Kind::TakeOff; o.earlier = {{U1, Part::Tattoo}}; const Plan p = make_plan(T, &C, s, o); g_where = "TakeOff with an outfit that cannot be read";
    EXPECT(p.lists.free.empty(), "a place is given back although one outfit could not be read");
}
// the same faults while a hash is taken off again, and while a second one replaces the first
static void every_call_of_the_next_job()
{
    for (auto& c : cases()) for (bool off : {true, false}) {
        World base = world(&c); const State first = base.st[base.played]; int n = 0;
        const auto second = [&](const std::vector<Remembered>& kept) { Order o; if (off) o.kind = Order::Kind::TakeOff; else { o.custom = c.e; for (auto& e : o.custom) { e.kit = e.part == Part::Head ? HEAD == e.kit ? 0x00c0ffee : HEAD : 0x22000000 + int(e.part); e.anyway = !T.known(c.who, e.kit).known; } } o.earlier = kept; o.original = &first; return o; };
        for (int mode = -1; mode < 6; ++mode) for (int at = 1; at <= (mode < 0 ? 1 : n + 4); ++at) {
            World w = world(&c); w.u1_is_head = c.e[0].part == Part::Head;
            { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); go(w, j); if (j.phase() != Phase::Done) { EXPECT(false, "the first hash is not Done"); return; }
              const State s = w.st[w.played]; const KitList b = w.ped[w.played]; const Order o = second(j.plan().after); w.files.clear(); w.write_ticks.clear(); w.guard.clear(); w.err.clear(); w.calls = 0;
              if (mode >= 0) { w.fail_at = at; w.mode = mode; }
              j.start(c.who, o, 0); go(w, j); if (mode < 0) n = w.calls;
              g_where = where(c.name, off ? "taken off, fault mode/call" : "replaced, fault mode/call", mode * 1000 + at) + " (" + w.kind_at + ") -> " + j.message();
              if (mode < 0) EXPECT(j.phase() == Phase::Done, "the next job is not Done without a fault");
              Case d = c; d.e = o.custom; rules(w, j, s, b, d, mode == 2 || mode == 4); w.mode = 0; }
            leaks(w);
        }
    }
}
// a stored piece makes room for a custom one; then something else clears its place. Taking the hash off brings it back: with its place, or with a warning
static void comes_back()
{
    for (int room : {0, 1, 3}) for (bool copy_place_used : {false, true}) {
        Case c{"comes back", Who::Jason, {{Part::Piece, U1, JSLOT, 0, true}}}; World w = world(&c); State& s = w.st[1];
        auto& worn = s.find(swp::kWornRecord)->kits; std::erase_if(worn, [](Kit k) { return T.item_slot(Who::Jason, k.id) == JSLOT; }); worn.push_back({JACKET}); s.places[7] = JACKET; w.redress(1); w.guard.clear(); w.keeps.erase(JACKET); w.always.erase(JACKET);
        const State first = s; Order on = put(c); on.earlier = {{JACKET, Part::Piece, JSLOT}}; on.original = &first;
        Job j(w, T, &C, Q); j.start(Who::Jason, on, 0); go(w, j); g_where = "comes back, put on -> " + j.message(); EXPECT(j.phase() == Phase::Done && !in(s.find(swp::kWornRecord)->kits, JACKET), "comes back: the put on is not Done"); if (j.phase() != Phase::Done) continue;
        s.places[7] = copy_place_used ? 0x66667777 : 0; int left = room;                     // swap frees places nothing uses
        for (int i : {4, 5, 6, 8, 9, 10, 13, 14, 15, 16, 17, 18, 19, 20, 21, 3, 12, 7}) if (!s.places[i]) { if (left) --left; else s.places[i] = 0x66660000u + i; }
        Order o; o.kind = Order::Kind::TakeOff; o.earlier = j.plan().after; o.off = {U1}; o.original = &first; w.files.clear(); w.write_ticks.clear(); const State before = s; const KitList b = w.ped[1];
        j.start(Who::Jason, o, 0); go(w, j); g_where = "comes back, free " + std::to_string(room) + (copy_place_used ? ", old place used" : ", old place empty") + " -> " + j.message();
        EXPECT(j.phase() == Phase::Done && in(w.st[1].find(swp::kWornRecord)->kits, JACKET), "comes back: the take off is not Done");
        if (w.files.empty()) continue;
        const auto [saved, l] = w.reload(w.files.back(), 1); EXPECT(in(l, JACKET) || lost(j), "says Saved, but the piece that came back is gone after the next load"); (void)saved;
        Case d = c; d.e.clear(); rules(w, j, before, b, d);
    }
}
static void empty_saved_outfit()
{
    // live-look-api 2: the game shows the worn outfit when the active one is empty
    for (bool bare : {false, true}) { Case c{"active outfit is empty", Who::Jason, {{Part::Piece, U1, JSLOT, 0, true}}, false, bare}; World w = world(&c); w.st[1].active = w.st[1].last = 0xa1205245; w.redress(1); const State s = w.st[1]; const KitList b = w.ped[1];
        Job j(w, T, &C, Q); j.start(Who::Jason, put(c), 0); go(w, j); g_where = std::string("the active saved outfit is empty -> ") + j.message(); rules(w, j, s, b, c);
        for (Kit k : s.find(swp::kWornRecord)->kits) if (T.item_slot(Who::Jason, k.id) != JSLOT) EXPECT(in(w.st[1].find(swp::kWornRecord)->kits, k.id) || bare, "clothes are lost because the active outfit was empty");
        auto want = w.from_lists(1); EXPECT(sorted(w.ped[1]) == sorted(want), "the person does not wear what the lists say"); }
}
static void one_person_brings_two()
{
    // the person asked for the first hash also brings the second. The first request must stay when only the second piece is on
    for (int drop = 0; drop < 3; ++drop) { Case c{"", Who::Lucia, {{Part::Tattoo, U1, 0, 0, true}}}; World w = world(&c); w.marked = {U1, U2}; w.also = {U2}; Job j(w, T, &C, Q); j.start(Who::Lucia, put(c), 0); go(w, j); const auto kept = j.plan().after; const State first = L;
        Order o = put(Case{"", Who::Lucia, {{Part::Overlay, U2, 0, 0, true}}}); o.earlier = kept; o.original = &first; j.start(Who::Lucia, o, 0); go(w, j); const auto both = j.plan().after;
        Order p; p.kind = Order::Kind::TakeOff; p.off = {U1}; p.earlier = both; p.original = &first; j.start(Who::Lucia, p, 0); go(w, j); for (int i = 0; i < 20; ++i) w.frame();
        g_where = "one person brings two pieces -> " + j.message(); EXPECT(j.phase() == Phase::Done && in(w.ped[0], U2) && !in(w.ped[0], U1), "a piece fell off because an older request was let go"); }
}
static void pool()
{
    Case c{"", Who::Lucia, {{Part::Head, U1, 0, 0, true}}}; World w = world(&c); w.help_from = 60; w.max_attempt = 80; const State s = w.st[0]; const KitList b = w.ped[0];
    { Job j(w, T, &C, swp::Limits{1000, 60000, 1500, 300, 1000, 500, 3000, 2500, 2, 200}); j.start(Who::Lucia, put(c), 0); go(w, j); g_where = "the 61st outfit brings it; most held at once: " + std::to_string(w.max_pool) + " -> " + j.message(); EXPECT(j.phase() == Phase::Done, "61 outfits: not Done"); EXPECT(w.max_pool <= 8, "requests that brought nothing are kept, the pool is small"); rules(w, j, s, b, c); } leaks(w);
}
// the loaded save already has the piece that is being tried on
static void loads_a_save_that_has_it()
{
    int alarms = 0;
    for (auto& c : cases()) { World d = world(&c); { Job j(d, T, &C, Q); j.start(c.who, put(c), 0); go(d, j); } const State has[2] = {d.st[0], d.st[1]};
        for (int at = 1; at < 40; ++at) for (int hold : {0, 8}) { World w = world(&c); const int me = w.played; bool did = false; w.guard_on = false;
            { Job j(w, T, &C, Q); j.start(c.who, put(c), 0); KitList b; go(w, j, {[&](World& x, Job& k, int t) { if (t == at && k.busy()) { did = true; x.load(has[0], has[1], hold); b = x.ped[me]; } }, 3000, false});
              if (!did) continue; g_where = where(c.name, "a save that has the piece loaded at tick", at) + " for " + std::to_string(hold) + " -> " + j.message(); for (int i = 0; i < 20; ++i) w.frame();
              for (auto& e : w.err) EXPECT(false, e); EXPECT(same(w.st[me], has[me]), "a loaded save that has the piece was changed"); EXPECT(sorted(w.ped[me]) == sorted(b), "a loaded save that has the piece: the old body was put on"); alarms += j.phase() == Phase::Broken; } leaks(w); } }
    std::printf("  a save that has the piece is loaded: %d needless \"Don't save\"\n", alarms);
}
// a TakeOff without anything that comes back, and another save loaded while the job runs
static void take_off_and_load()
{
    Case c{"", Who::Lucia, {{Part::Tattoo, U1, 0, 0, true}}}; State other = J; other = L; other.find(swp::kWornRecord)->kits.pop_back(); World d = world(&c); std::vector<Remembered> kept; { Job j(d, T, &C, Q); j.start(c.who, put(c), 0); go(d, j); kept = j.plan().after; } const State has = d.st[0];
    for (int at = 1; at < 30; ++at) for (int hold : {0, 8}) { World w = world(&c); w.st[0] = has; w.share(); w.redress(0); w.guard_on = false; KitList b; bool did = false;
        { Job j(w, T, &C, Q); Order o; o.kind = Order::Kind::TakeOff; o.earlier = kept; o.original = &L; j.start(Who::Lucia, o, 0); go(w, j, {[&](World& x, Job& k, int t) { if (t == at && k.busy()) { did = true; x.load(other, J, hold); b = x.ped[0]; } }, 3000, false}); if (!did) continue;
          g_where = where("tattoo taken off", "another save loaded at tick", at) + " for " + std::to_string(hold) + " -> " + j.message(); for (int i = 0; i < 20; ++i) w.frame(); EXPECT(sorted(w.ped[0]) == sorted(b) && same(w.st[0], other), "taking off touched another save"); } leaks(w); }
}
static void fills_up_while_asking()
{
    // the player agrees to lose one piece; until the answer the last places are used, and now more would be lost
    Case c{"", Who::Lucia, {{Part::Tattoo, U1, 0, 0, true}, {Part::Overlay, U2, 0, 0, true}}}; World w = world(&c); int left = 1; for (int i : {4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 3, 12}) if (!w.st[0].places[i]) { if (left) --left; else w.st[0].places[i] = 0x66660000u + i; }
    int asks = 0; { Job j(w, T, &C, Q); j.start(Who::Lucia, put(c), 0); for (int t = 1; t < 3000 && j.busy(); ++t) { w.frame(); if (j.phase() == Phase::Ask) { if (!asks++) for (auto& p : w.st[0].places) if (!p) p = 0x66668888; j.answer(true); } if (j.phase() == Phase::WaitSave && w.files.empty()) w.save_now(); j.tick(t * 100); } g_where = "the last place is used while Ace asks -> " + j.message(); EXPECT(asks == 2, "more would be lost than what the player agreed to, and Ace does not ask again"); } leaks(w);
}
static void cannot_label()
{
    // the item list says "Can't be saved": Ace has to ask before it goes on
    int n = 0; for (u32 i = 0; i < C.size() && n < 200; ++i) { const auto it = C.at(i); if (it.label != ace::items::Label::cannot) continue; for (Who who : {Who::Lucia, Who::Jason}) for (int p = 0; p < 9; ++p) { const Entry e{static_cast<Part>(p), it.id, 0, 0, true}; if (check_entries(T, who, {&e, 1}) != Error::None) continue; Order o; o.custom = {e}; const Plan pl = make_plan(T, &C, who == Who::Lucia ? L : J, o); if (!pl.ready()) continue; ++n; g_where = "label says Can't be saved: " + hex(it.id); EXPECT(pl.lists.ask_first(), "the label says \"Can't be saved\", but Ace does not ask"); } }
    EXPECT(n > 0, "no piece to try the label with");
    // no promise without the item list's proof for this character
    for (u32 i = 0; i < C.size(); ++i) for (Who who : {Who::Lucia, Who::Jason}) { const auto it = C.at(i); const auto l = save_label(&C, T, who, it.id, 9); if (l == "Untested" || l == "Can't be saved") continue; g_where = hex(it.id) + " " + std::string(l);
        EXPECT(l == it.label_text && it.label != ace::items::Label::untested && (!it.who || it.who & (who == Who::Lucia ? 2 : 1)) && place_need(&C, T, who, it.id) != Need::Unknown, "a save label promises more than is known"); }
    g_where = "no free place, but stored already"; EXPECT(save_label(&C, T, Who::Jason, JACKET, 0) == "Can't be saved" && save_label(&C, T, Who::Jason, JACKET, 0, true) != "Can't be saved", "the label of a stored piece is wrong");
}
static void speed()
{
    using clk = std::chrono::steady_clock; double worst = 0, sum = 0; int n = 0; const char* what = "";
    for (const char* s : {"0x809A989F", "809A989F 4B2B0CC9", "HEAD_NAME_WITH_LETTERS", "12345678", "91AD10A3"}) for (Who who : {Who::Lucia, Who::Jason}) for (int i = 0; i < 20000; ++i) { const auto a = clk::now(); const Check c = T.check(who, Part::None, s); const double d = std::chrono::duration<double, std::micro>(clk::now() - a).count(); sum += d; ++n; if (d > worst) worst = d, what = s; if (!c.hash) std::puts("?"); }
    std::string junk; for (int i = 0; i < 300; ++i) junk += i % 9 == 8 ? ' ' : 'a'; double jw = 0; for (int i = 0; i < 2000; ++i) { const auto a = clk::now(); (void)T.check(Who::Lucia, Part::None, junk); jw += std::chrono::duration<double, std::micro>(clk::now() - a).count(); }
    std::printf("  check(): average %.2f us, worst %.0f us (%s); 300 letters of junk %.2f us\n", sum / n, worst, what, jw / 2000);
    double tw = 0, ts = 0; int tn = 0; Phase tp{}; std::map<int, double> best;
    std::vector<Entry> many; for (u32 i = 0; i < 32; ++i) many.push_back({Part::Tattoo, 0x20000000 + i, 0, 0, true});
    for (int rep = 0; rep < 40; ++rep) { Case c{"", Who::Lucia, many}; World w = world(&c); Job j(w, T, &C, Q); Order o = put(c); for (u32 i = 0; i < 64; ++i) o.earlier.push_back({0x30000000 + i, Part::Tattoo}); j.start(c.who, o, 0);
        for (int t = 1; t < 300 && j.busy(); ++t) { w.frame(); if (j.phase() == Phase::Ask) j.answer(true); if (j.phase() == Phase::WaitSave && w.files.empty()) w.save_now(); const Phase p = j.phase(); const auto a = clk::now(); j.tick(t * 100); const double d = std::chrono::duration<double, std::micro>(clk::now() - a).count(); ts += d; ++tn; auto& m = best[int(p) * 1000 + t]; m = m == 0 ? d : std::min(m, d); if (d > tw) tw = d, tp = p; } if (rep == 0) std::printf("  32 hashes: %s\n", j.message().c_str()); }
    double steady = 0; int sp = 0; for (auto& [k, v] : best) if (v > steady) steady = v, sp = k / 1000;
    std::printf("  tick(): average %.1f us, worst single %.0f us (phase %d), slowest step in its best of 40 runs %.0f us (phase %d); the pretend game's own work is included\n", ts / tn, tw, int(tp), steady, sp);
}
int wmain(int argc, wchar_t** argv)
{
    if (argc < 3 || T.open(argv[1]) != FileError::None || C.open(argv[2]) != ace::items::Error::none) { std::puts("files?"); return 2; }
    ::L = look_of(T, Who::Lucia); J = look_of(T, Who::Jason);
    for (const int ticks : {3, 0}) { g_dress_ticks = ticks;
    plain(); every_call(); never_answers(); switches_and_loads(); saves_at_every_tick(); places_full(); two_in_a_row(); after_restart_take_off(); destroyed_and_misused(); old_piece_gone(); unreadable_outfit();
    every_call_of_the_next_job(); comes_back(); empty_saved_outfit(); one_person_brings_two(); pool(); loads_a_save_that_has_it(); take_off_and_load(); fills_up_while_asking(); cannot_label(); }
    for (int i = 3; i < argc; ++i) if (std::wstring_view(argv[i]) == L"speed") speed();
    int total = 0; for (auto& [k, n] : g_fail) { total += n; std::printf("FAILED %6d x  %s\n          first: %s\n", n, k.c_str(), g_first[k].c_str()); }
    std::printf("attack_test: %d checks, %d failed, %zu kinds\n", g_checks, total, g_fail.size());
    return total != 0;
}
