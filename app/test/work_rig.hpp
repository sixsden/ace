// The Session, PatternWork and the lists on the maker's pretend game, as the menu uses them. For pattern_work_test and together_test
#pragma once
#include "check.hpp"
#include "pattern_rig.hpp"
#include "pattern_work.hpp"

#include <fstream>
#include <functional>
#include <iterator>

using check::expect;
using namespace rig;
using ace::PatternOrder; using ace::PatternWork; using ace::actions::How; using ace::actions::Session;
namespace fs = std::filesystem;
namespace {
fs::path root;
std::string list_bytes;
const char* name(Who w) { return w == Who::jason ? "Jason" : "Lucia"; }
constexpr Who kBoth[] = {Who::jason, Who::lucia};
// complete_clothes of ace.ini. With ACE_COMPLETE set every test here runs with it on
inline bool complete_clothes = [] { char t[8]{}; std::size_t n = 0; return !getenv_s(&n, t, sizeof t, "ACE_COMPLETE") && n > 1; }();

struct Desk {
    Who who;
    ace::swap::Who sw;
    Clothes c;
    World g;
    std::vector<std::string> log;
    fs::path folder;
    std::unique_ptr<ace::maker::WholeCopies> whole; // outlives the Session
    std::unique_ptr<Session> s;
    std::unique_ptr<PatternWork> w;
    explicit Desk(Who x, const std::function<void(World&)>& more = {}) : who(x), sw(ace::to_swap(x)), c(clothes(x))
    {
        static int count = 0;
        folder = root / ("desk" + std::to_string(count++));
        fs::remove_all(folder); fs::create_directories(folder);
        fill_world(g, x, c);
        if (more) more(g);
        start();
        run(30'000);
    }
    ~Desk() { stop(); }
    void stop() { if (s) s->end_disk(); w.reset(); s.reset(); }
    ace::actions::Options options()
    {
        ace::actions::Options o;
        o.folder = folder; o.build = "test"; o.disk_thread = false;
        o.log = [this](const std::string& t) { log.push_back("s " + t); };
        return o;
    }
    void start()
    {
        s = std::make_unique<Session>(g, lists->table, &lists->index, options());
        whole.reset(); g.whole_store = complete_clothes;
        if (complete_clothes) { // as LiveActions::make
            whole = std::make_unique<ace::maker::WholeCopies>(g, g, ace::maker::whole_options(lists->table, lists->index, [this](const std::string& t) { log.push_back("c " + t); }));
            s->game().store_whole_with(whole.get());
        }
        w = std::make_unique<PatternWork>(PatternWork::Parts{g, *s, g, lists->table, lists->index, complete_clothes}, folder, list_bytes, [this](const std::string& t) { log.push_back("m " + t); });
    }
    std::string dont_save() const { return whole && !whole->dont_save().empty() ? whole->dont_save() : w->dont_save(); }
    void step() { g.step(100); s->hold_still(dont_save()); s->tick(g.now); w->tick(g.now); (void)s->status(); }
    void run(std::int64_t ms) { for (const auto end = g.now + ms; g.now < end;) step(); }
    ace::actions::Reply all(ace::actions::Reply r) // as the menu: until it has ended
    {
        for (int i = 0; i < 6'000 && w->busy(); ++i) { if (w->reply().how == How::Asking) s->answer(true); step(); }
        expect(!w->busy(), "it has to end");
        run(1'500);
        return r.how == How::Working ? w->reply() : r;
    }
    ace::actions::Reply put(const NewLook& l) { return all(w->order(who, {.look = l})); }
    ace::PatternCount count(const NewLook& l)
    {
        for (int i = 0; i < 40; ++i) { w->ask(who, l); step(); if (const auto st = w->state(); st->count.look == l && st->count.who == who && i > 12) return st->count; }
        return {};
    }
    std::vector<ace::MyPattern> mine() const { return w->state()->mine; }
    void load(const Saved& x, bool restart) { if (restart) stop(); g.load(x, restart); if (restart) start(); run(40'000); }
    Saved save() { g.start_save(); run(5'000); return g.made_saves.back(); }
    // The first load after a start of the game reads the outfits before the stored pieces: each of them keeps its place and is off everywhere
    Saved all_off(Saved x) const
    {
        const int me = static_cast<int>(g.who);
        for (const pretend::Def& p : x.places[me]) if (p.id) for (auto& [slot, l] : x.chars[me].records) std::erase_if(l, [&](Kit k) { return k.id == p.id; });
        return x;
    }
    std::string offer() const { return s->status().look[static_cast<int>(sw)].offer; }
    std::string tail() const { std::string t; for (std::size_t i = log.size() > 9 ? log.size() - 9 : 0; i < log.size(); ++i) t += "\n   | " + log[i].substr(0, 220); return t; }
    void clean(const std::string& t) { std::string all; for (auto& m : g.mistakes) all += "\n   ! " + m; expect(g.mistakes.empty(), t + ": the game was treated wrongly" + all); g.mistakes.clear(); }
};
// outside(), without the versions a stored copy has. With complete_clothes they differ when the add step says no: then a piece comes back the normal way
std::string outside_but_versions(const World& g)
{
    std::string s = outside(g), t;
    if (!complete_clothes) return s;
    for (std::size_t i = 0; i < s.size(); ++i) if (s[i] == ',') i += 8; else t += s[i];
    return t;
}
} // namespace
