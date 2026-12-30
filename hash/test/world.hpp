// A second pretend game, written from what was seen in the real game only.
// What it knows, with the section it comes from (nothing here is the real game):
//  - a definition is in the game while something holds it: the character's own data, a stored place, a finished request (live-look 4, swap-live 3)
//  - an outfit list silently drops what is not there and still says yes (live-look 3 "Traps")
//  - storing says no when the kit is not loaded or already in another place; a marked piece says yes and is skipped (swap-live 6a)
//  - clearing a place drops the definition when nothing else holds it
//  - a request that is let go takes its pieces with it: a dressed person fell from 29 to 17 pieces in a second (swap-live 3)
//  - dressing takes time; letting go of the collection before it is done stops it (swap-live 5.9 "after dressing, not before")
//  - the load reads the lists before the places, and is complete some seconds later
//  - the save counter goes up when a save starts; the save is over some ticks later
//  - optional: the game writes the person on screen into the look lists when it saves (live-look 8, "not determined")
#pragma once
#include "ace/hash/live.hpp"
#include "items.hpp"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
using namespace ace::hash;
using ace::swap::Poll; using ace::swap::State; using ace::swap::Record;
namespace swp = ace::swap;
using u32 = std::uint32_t;

inline int g_dress_ticks = 3; // how long dressing takes: 0 = at once
struct SaveFile { std::map<int, State> who; bool torn = false; };

struct World : Game {
    const Table& t;
    State st[2]; KitList ped[2]; int played = 0;
    std::set<u32> always;                         // definitions that are simply there
    std::set<u32> marked, nobody;   // marked: needs no place. nobody: no wearer known
    struct Req { std::set<u32> kits; int age = 0; bool never = false; };
    std::map<int, Req> req; std::map<int, KitList> coll; std::map<int, int> coll_age;
    struct Dressing { int coll = 0; int left = 0; int who = 0; KitList l; } dressing;
    int next = 1, dress_ticks = g_dress_ticks, load_ticks = 2, body_ticks = 2;
    int blocked = 0;                              // ticks in which ready() says no
    int save_left = 0, saves = 0, save_len = 5; std::vector<SaveFile> files;
    bool ped_into_lists = false, body_never = false, req_never = false, saving_forever = false;
    int help_from = 0, tick_no = 0, max_attempt = 3;
    bool u1_is_head = false;                      // for the test: the unknown piece U1 is a head in this run
    std::set<u32> also;                           // every wearer brings these too
    // faults: call number n of the job, or every call of one kind
    int calls = 0, fail_at = -1, mode = 0; std::string kind_at, sticky;   // mode 0 no, 1 lie, 2 sticky no, 3 throw once, 4 sticky throw, 5 a save begins inside this call
    std::vector<std::string> err;
    int max_pool = 0; std::set<int> write_ticks;
    std::vector<std::string> lines;
    std::map<int, u32> guard;                     // places that held something at the start: only the owner may clear them
    std::set<int> allowed_clear; bool guard_on = true;

    World(const Table& table, State a, State b) : t(table)
    {
        st[0] = std::move(a); st[1] = std::move(b);
        for (int w = 0; w < 2; ++w) {
            for (auto& r : st[w].records) for (Kit k : r.kits) if (!placed(k.id)) always.insert(k.id);
            redress(w);
        }
        share();
    }
    void bad(std::string s) { if (err.size() < 8) err.push_back(std::move(s)); }
    void share() { for (int w = 0; w < 2; ++w) { st[w].other_uses.clear(); for (auto& r : st[1 - w].records) for (Kit k : r.kits) st[w].other_uses.push_back(k.id); } }
    bool placed(u32 k) const { for (auto& s : st) if (std::find(s.places.begin(), s.places.end(), k) != s.places.end()) return true; return false; }
    bool there(u32 k) const
    {
        if (t.is_own(Who::Lucia, k) || t.is_own(Who::Jason, k) || always.contains(k) || placed(k)) return true;
        for (auto& [id, r] : req) if (!r.never && r.age >= load_ticks && r.kits.contains(k)) return true;
        return false;
    }
    static void uniq(KitList& to, const KitList& l) { for (Kit k : l) if (std::none_of(to.begin(), to.end(), [&](Kit x) { return x.id == k.id; })) to.push_back(k); }
    KitList from_lists(int w) const
    {
        KitList l; if (auto* r = st[w].find(swp::kBaseLook)) uniq(l, r->kits);
        const Record* a = st[w].find(st[w].active); if (!a || a->kits.empty()) a = st[w].find(swp::kWornRecord);
        if (a) uniq(l, a->kits);
        std::erase_if(l, [&](Kit k) { return !there(k.id); }); return l;
    }
    void redress(int w) { ped[w] = from_lists(w); }

    // one frame of the game itself
    void frame()
    {
        ++tick_no;
        for (auto& [id, r] : req) ++r.age;
        for (auto& [id, a] : coll_age) ++a;
        if (dressing.coll) {
            if (!coll.contains(dressing.coll)) { dressing = {}; }  // let go too early: the person stays as she was
            else if (--dressing.left <= 0) { ped[dressing.who] = dressing.l; dressing = {}; }
        }
        for (auto& p : ped) std::erase_if(p, [&](Kit k) { return !there(k.id); });
        if (save_left) --save_left;
        if (blocked) --blocked;
        max_pool = std::max(max_pool, static_cast<int>(coll.size() + req.size()));
    }
    void snap(bool torn)
    {
        SaveFile f; ++saves; f.torn = torn && write_ticks.contains(tick_no);
        if (ped_into_lists) for (auto& r : st[played].records) if (!r.kits.empty() && r.slot != swp::kWornRecord && r.slot != 0xfefd631d) {
            // heads and eyes of the person on screen
            KitList l; for (Kit k : r.kits) if (!t.is_head(who(played), k.id) && !shown_new(k.id)) l.push_back(k);
            KitList h; for (Kit k : ped[played]) if (t.is_head(who(played), k.id) || extra.contains(k.id)) h.push_back(k);
            if (!h.empty()) { h.insert(h.end(), l.begin(), l.end()); r.kits = h; }
        }
        f.who[0] = st[0]; f.who[1] = st[1]; files.push_back(f); save_left = save_len;
    }
    std::set<u32> extra; // custom pieces the ped may be written back with
    bool shown_new(u32 k) const { return extra.contains(k); }
    static Who who(int w) { return w ? Who::Jason : Who::Lucia; }
    static int idx(Who w) { return w == Who::Jason ? 1 : 0; }
    void save_now() { if (!save_left) snap(false); }
    // another save, or the same one again: everything that lives in the save changes, requests of the plugin stay
    void load(const State& a, const State& b, int not_ready)
    {
        dressing = {};
        st[0] = a; st[1] = b; share(); redress(0); redress(1); blocked = not_ready; save_left = 0;
    }
    // what the game shows after quitting and loading this file: nothing of this session is loaded
    std::pair<State, KitList> reload(const SaveFile& f, int w) const
    {
        World n(t, f.who.at(0), f.who.at(1)); n.always = keeps; n.req.clear(); n.marked = marked;
        const auto stays = [&](u32 k) { return n.there(k) || marked.contains(k); };
        for (auto& s : n.st) for (auto& r : s.records) std::erase_if(r.kits, [&](Kit k) { return !stays(k.id); });
        KitList l; if (auto* r = n.st[w].find(swp::kBaseLook)) uniq(l, r->kits); if (auto* r = n.st[w].find(n.st[w].active)) uniq(l, r->kits);
        return {n.st[w], l};
    }
    std::set<u32> keeps; // definitions that are there after a restart too

    int hit(const char* k)
    {
        ++calls;
        if (mode == 4 && sticky == k) throw 7;
        if (calls == fail_at) {
            kind_at = k;
            if (mode == 5) { snap(true); return 0; }
            if (mode == 2) sticky = k;
            if (mode == 4) { sticky = k; throw 7; }
            if (mode == 3) throw 7;
            return mode == 1 ? 2 : 1;
        }
        return mode == 2 && sticky == k ? 1 : 0;
    }
    void check_who(Who w, const char* what) { if (idx(w) != played) bad(std::string(what) + " while the other character is played"); }

    bool ready(Who w) override { if (hit("ready") == 1) return false; return !blocked && idx(w) == played; }
    bool saving() override { if (hit("saving") == 1) return true; return save_left > 0 || saving_forever; }
    int save_count() override { hit("save_count"); return saves; }
    bool read_state(Who w, State& s) override { if (hit("read_state")) return false; s = st[idx(w)]; return true; }
    bool read_body(KitList& l) override { if (hit("read_body")) return false; l = ped[played]; return true; }
    bool keep_copy(const State&, const KitList&) override { return !hit("keep_copy"); }
    void journal(const char* l) override { hit("journal"); lines.push_back(l); }
    int request(const swp::Person& p, int attempt) override
    {
        if (hit("request") || attempt > 0) return 0;
        Req r; r.never = req_never; for (auto* l : {&p.face, &p.hair, &p.body}) for (Kit k : swp::kits(*l)) r.kits.insert(k.id);
        req[next] = r; return next++;
    }
    int request_wearer(Who, Kit k, int attempt) override
    {
        if (hit("request") || attempt > max_attempt || nobody.contains(k.id)) return 0;
        Req r; r.never = req_never; if (attempt >= help_from) { r.kits.insert(k.id); r.kits.insert(also.begin(), also.end()); }
        req[next] = r; return next++;
    }
    Poll poll(int r) override
    {
        if (!req.contains(r)) { bad("poll of a request that was let go"); return Poll::Failed; }
        if (hit("poll") == 1) return Poll::Failed;
        return req[r].never || req[r].age < load_ticks ? Poll::Waiting : Poll::Ready;
    }
    void release(int r) override { const int h = hit("release"); if (!req.erase(r)) bad("a request let go twice"); (void)h; }
    bool loaded(Kit k) override { return hit("loaded") ? false : there(k.id); }
    int prepare_body(const KitList& l) override
    {
        if (hit("prepare_body")) return 0;
        for (Kit k : l) if (!there(k.id)) return 0;
        coll[next] = l; coll_age[next] = 0; return next++;
    }
    Poll poll_body(int b) override
    {
        if (!coll.contains(b)) { bad("poll of a collection that was let go"); return Poll::Failed; }
        if (hit("poll_body") == 1) return Poll::Failed;
        return body_never || coll_age[b] < body_ticks ? Poll::Waiting : Poll::Ready;
    }
    bool put_on(int b) override
    {
        if (!coll.contains(b)) { bad("put on after let go"); return false; }
        const int h = hit("put_on"); if (h) return h == 2;
        if (save_left && sorted_ids(coll[b]) != home) ++puts_in_save; if (blocked) bad("dressed while loading");
        dressing = {b, dress_ticks, played, coll[b]};
        if (!dress_ticks) { ped[played] = coll[b]; dressing = {}; }
        return true;
    }
    int puts_in_save = 0; std::set<u32> home; // home: what the played person wore at the start
    static std::set<u32> sorted_ids(const KitList& l) { std::set<u32> s; for (Kit k : l) s.insert(k.id); return s; }
    void drop_body(int b) override { hit("drop_body"); if (!coll.erase(b)) bad("a collection let go twice"); coll_age.erase(b); }
    void writing(Who w) { check_who(w, "write"); if (blocked) bad("write while loading"); if (save_left && mode != 5) bad("write into a running save"); write_ticks.insert(tick_no); }
    bool store(Who w, int place, u32 kit) override
    {
        writing(w); const int h = hit("store"); if (h) return h == 2;
        State& s = st[idx(w)];
        if (place < 0 || place > 22) { bad("place outside 0..22"); return false; }
        if (s.places[place]) bad("STORED OVER a full place " + std::to_string(place));
        if (!there(kit)) return false;
        if (std::find(s.places.begin(), s.places.end(), kit) != s.places.end()) return false;
        if (marked.contains(kit)) return true;
        s.places[place] = kit; return true;
    }
    void clear(Who w, int place) override
    {
        writing(w); if (hit("clear")) return;
        if (auto g = guard.find(place); guard_on && g != guard.end() && st[idx(w)].places[place] == g->second && !allowed_clear.contains(place)) bad("CLEARED somebody else's place " + std::to_string(place));
        st[idx(w)].places[place] = 0;
    }
    bool write_record(Who w, u32 slot, const KitList& l) override
    {
        writing(w); const int h = hit("write_record"); if (h) return h == 2;
        Record* r = st[idx(w)].find(slot); if (!r) return false;
        KitList k; for (Kit x : l) if (there(x.id)) k.push_back(x);
        r->kits = k; return true;
    }
    void set_active(Who w, u32 a, u32 l) override { writing(w); if (!hit("set_active")) { st[idx(w)].active = a; st[idx(w)].last = l; } }
    bool remove_hair_row(Who, u32) override { bad("hair row removed"); return false; }
    bool add_hair_row(Who, u32) override { bad("hair row added"); return false; }
};
inline bool in(const KitList& l, u32 id) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == id; }); }
inline KitList sorted(KitList l) { std::sort(l.begin(), l.end(), [](Kit a, Kit b) { return a.id != b.id ? a.id < b.id : a.state < b.state; }); return l; }
inline State look_of(const Table& t, Who who)
{
    State s; s.who = who; const swp::Person& own = swp::own_look(who); KitList look;
    for (auto* l : {&own.face, &own.hair, &own.body}) for (Kit k : swp::kits(*l)) look.push_back(k);
    KitList clothes; std::set<u32> slots;
    for (u32 i = 0; i < t.size() && clothes.size() < 4; ++i) { const u32 k = t.id_at(i); if (t.is_clothing(who, k) && t.item_slot(who, k) && slots.insert(t.item_slot(who, k)).second) clothes.push_back({k}); }
    s.records = {{0xa714bf1a, look}, {0x2750d0b2, look}, {0x13cbed55, look}, {swp::kBaseLook, look}, {swp::kWornRecord, clothes}, {0xfefd631d, {clothes[0], clothes[1]}}, {0xa1205245, {}}};
    s.places[0] = 0x55555551; s.places[1] = 0x55555552; s.places[22] = 0x55555553; s.places[2] = 0x55555554;
    s.hair_rows = {0x07f3877b};
    return s;
}
