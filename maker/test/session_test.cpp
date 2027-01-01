// The maker together with the real ace::actions::Session, the real item list and the real hash table, on the pretend game: the calls the menu
// makes, in order.
#include "ace/actions/session.hpp"
#include "ace/maker/menu.hpp"
#ifdef ACE_MADE
#include "ace/maker/steps.hpp"
#endif
#include "check.hpp"
#include "ace/maker/irises.hpp"
#include "patterns.hpp"
#include "pretend.hpp"
#include "text.hpp"
#include <chrono>
#include <fstream>

using namespace pretend;
using namespace ace::maker;
using check::expect;
using ace::actions::Session;
namespace fs = std::filesystem;
namespace {
#ifdef ACE_MADE
constexpr bool kKnows = true;
#else
constexpr bool kKnows = false;
#endif
fs::path root;
bool show = false; // a sixth argument: write down how it looks once the piece is on
ace::hash::Table table;
ace::items::Index index_;
std::unique_ptr<ace::actions::Pieces> pieces;
std::string list_bytes;
ace::patterns::List list_;
std::vector<uint32_t> scan_;             // every number the scan of the running game has
bool covers(uint32_t piece, uint32_t pattern) { return list_.fit(piece, pattern).no == ace::patterns::No::fine; } // as the menu asks it
constexpr uint32_t kPurple = 0xf5dc2c7d, kOtherPurple = 0x0e666096;
const Choice kVestP{0x858eaa22, kPurple}, kVestO{0x858eaa22, kOtherPurple}, kGlovesP{0x3d087751, kPurple}, kPantsP{0x052e6d72, kPurple}, kNavy{0x3eb23070, 0, 0x3b8b3457, {175, 16, 175}, 0x1bd029b3};
std::vector<std::pair<uint32_t, uint32_t>> her_clothes; // hers, and the piece of the pretend game that lends its shape: shoes, pants, a shirt
std::map<uint32_t, uint32_t> hers;       // for Lucia the same pieces under numbers that fit her by the list: all of these fit only Jason
Choice fit(Who w, Choice c) { if (w == Who::Lucia) { c.original = hers.at(c.original); if (c.lender) c.lender = hers.at(c.lender); } return c; }
std::vector<Choice> fit(Who w, std::vector<Choice> l) { for (auto& c : l) c = fit(w, c); return l; }
std::string how(ace::actions::How h) { return h == ace::actions::How::Done ? "done" : h == ace::actions::How::Failed ? "failed" : h == ace::actions::How::Asking ? "asking" : "working"; }

struct Rig {
    Who who;
    World g;
    std::vector<std::string> log;
    fs::path folder;
    std::unique_ptr<Session> s;
    std::unique_ptr<Maker> m;
    explicit Rig(Who w, bool whole = false) : who(w), whole_(whole)
    {
        static int count = 0;
        folder = root / ("rig" + std::to_string(count++ % 8));
        fs::remove_all(folder); fs::create_directories(folder);
        g.as_in_the_scan();
        g.live_fills = true; g.anybody = true; g.own_memory = whole; g.quiet_let_go = true;
        g.who = who;
        for (auto& [his, her] : hers) { Def d = g.files.at(his); d.id = her; g.files[her] = std::move(d); }
        for (auto& c : fit(w, {kVestP, kVestO, kGlovesP, kPantsP, kNavy})) { g.may_make({c.original, id_of(c), c.pattern, c.palette, c.numbers, true, 0}); g.resident.insert(c.original); if (c.lender) g.resident.insert(c.lender); }
        for (const Who x : {Who::Lucia, Who::Jason}) { // the Session looks for a real face in the save
            for (const Kit k : ace::swap::kits(ace::swap::own_look(x).face)) {
                const auto role = ace::swap::role_of(x, k.id);
                uint32_t* to = role == ace::swap::Role::Head ? g.heads : role == ace::swap::Role::Eyes ? g.eyes : nullptr;
                if (!to) continue;
                to[x == Who::Jason ? 1 : 0] = k.id;
                Def d = g.files.at(kMyHead); d.id = k.id; g.files[k.id] = std::move(d); g.resident.insert(k.id);
            }
        }
        for (auto& [k, like] : her_clothes) { Def d = g.files.at(like); d.id = k; g.files[k] = std::move(d); g.resident.insert(k); g.she_wears.push_back({k}); }
        g.round_b_save();
        start();
        run(30'000);
    }
    ~Rig() { stop(); ace::swap::set_made_eyes(nullptr, nullptr); }
#ifdef ACE_MADE
    std::unique_ptr<Steps> steps;
    void stop() { if (s) s->end_disk(); steps.reset(); m.reset(); s.reset(); }
    ace::actions::Reply all(ace::actions::Reply r) // a button that goes through Steps, until it has ended
    {
        for (int i = 0; i < 6'000 && steps->busy(); ++i) { if (steps->reply().how == ace::actions::How::Asking) { asked += steps->reply().text + " "; s->answer(yes); } step(); }
        expect(!steps->busy(), "it has to end");
        run(1'000);
        return r.how == ace::actions::How::Failed ? r : steps->reply();
    }
    bool yes = true;
#else
    void stop() { if (s) s->end_disk(); m.reset(); s.reset(); }
#endif
    void start()
    {
        ace::actions::Options a;
        a.folder = folder; a.build = "test"; a.disk_thread = false;
        a.log = [this](const std::string& t) { log.push_back("s " + t); };
        s = std::make_unique<Session>(g, table, &index_, a);
        ace::maker::Options o = options(table, index_, *pieces, covers);
        o.folder = folder; o.whole_copies = whole_;
        o.log = [this](const std::string& t) { log.push_back("m " + t); };
        o.wait = [this] { return s->busy() || !s->status().wait.empty(); };
        m = std::make_unique<Maker>(g, s->game(), g, std::move(o));
#ifdef ACE_MADE
        table.set_made(&Maker::made_from, m.get());
        index_.set_made(&Maker::made_from, m.get());
        ace::swap::set_made_eyes(&Maker::made_eyes, m.get());
#endif
        seen_ = -1;
#ifdef ACE_MADE
        steps = std::make_unique<Steps>(*s, *m, table, index_);
#endif
    }
    void step()
    {
        g.step(100);
        s->tick(g.now);
        m->tick(g.now);
#ifdef ACE_MADE
        steps->tick();
#endif
        if (s->game().calm() && seen_ != s->game().loads()) { seen_ = s->game().loads(); (void)m->made(Who::Lucia); (void)m->made(Who::Jason); } // after every load: who made what is known before the Session asks
        (void)s->status();
    }
    void run(int64_t ms) { for (const int64_t end = g.now + ms; g.now < end;) step(); }
    ace::actions::Reply end(ace::actions::Reply r)
    {
        for (int i = 0; i < 3'000 && r.how != ace::actions::How::Failed; ++i) {
            r = s->reply();
            if (r.how == ace::actions::How::Asking) { asked += r.text + " "; s->answer(true); }
            else if (!s->busy()) break;
            step();
        }
        run(1'000);
        return s->reply().how == ace::actions::How::Working ? r : r.how == ace::actions::How::Failed ? r : s->reply();
    }
    Reply make(std::vector<Choice> c) { Reply r = m->make(who, std::move(c)); for (int i = 0; i < 3'000 && m->busy(); ++i) step(); return r.how == How::Failed ? r : m->reply(); }
    Reply remove(std::vector<uint32_t> l) { Reply r = m->remove(who, std::move(l)); for (int i = 0; i < 3'000 && m->busy(); ++i) step(); return r.how == How::Failed ? r : m->reply(); }
    bool does(const ace::actions::Reply& r, const std::string& what) { const auto e = end(r); expect(e.how == ace::actions::How::Done, what + ": " + how(e.how) + ", " + e.text + tail()); return e.how == ace::actions::How::Done; }
    bool put_on(const std::vector<Choice>& l, const std::string& what)
    {
        const Reply a = make(l);
        expect(a.how == How::Done, what + ", made: " + a.text + tail());
        std::vector<ace::actions::Pick> p;
        for (uint32_t id : a.ids) p.push_back(s->pick(who, id));
        return does(s->put_on(who, p), what);
    }
    bool on(const Choice& c) const { return std::any_of(g.body().begin(), g.body().end(), [&](Kit k) { return k.id == id_of(c); }); }
    int place(uint32_t id) const { for (int i = 0; i < 23; ++i) if (g.in_place(who, i) == id) return i; return -1; }
    const ace::actions::Piece* wearing(uint32_t id) { run(3'000); for (auto& p : s->wearing(who).pieces) if (p.kit.id == id) return &p; return nullptr; }
    void load(const Saved& x, bool restart) { if (restart) stop(); g.load(x, restart); if (restart) start(); run(40'000); }
    std::vector<uint32_t> has_on() const // the clothes that are on, and what is in every place
    {
        std::vector<uint32_t> v;
        for (Kit k : g.body()) v.push_back(k.id);
        std::sort(v.begin(), v.end());
        for (int i = 0; i < 23; ++i) v.push_back(g.in_place(who, i));
        return v;
    }
    std::string outside() const { return g.snapshot().substr(0, g.snapshot().find("\nloaded")); }
    std::string tail() const { std::string t; for (std::size_t i = log.size() > 9 ? log.size() - 9 : 0; i < log.size(); ++i) t += "\n   | " + log[i].substr(0, 260); return t; }
    void clean(const std::string& w) { std::string t; for (auto& x : g.mistakes) t += "\n   ! " + x; expect(g.mistakes.empty(), w + ": the game was treated wrongly" + t); g.mistakes.clear(); }
    std::string asked;
private:
    bool whole_;
    int seen_ = -1;
};

void rules()
{
    const auto all = [](uint32_t, uint32_t) { return true; }; // only what does not depend on the pattern
    int no_slot = 0, legs = 0;
    for (uint32_t i = 0; i < index_.size(); ++i) if (const auto x = index_.at(i); x.tab == ace::items::Tab::clothing && x.kind_name == "Pants" && x.who == ace::items::kLucia) { ++legs; no_slot += !table.item_slot(Who::Lucia, x.id); }
    std::cout << "note pants for Lucia: " << legs << ", in the hash table without a slot for her: " << no_slot << ". The Session does not take those off for other pants\n";
    int may = 0, hats = 0, glasses = 0, phones = 0, masks = 0, other = 0, lucia = 0, jason = 0, wearers = 0, bodies = 0, undrawn = 0;
    const Options o = options(table, index_, *pieces, covers);
    for (uint32_t i = 0; i < index_.size(); ++i) {
        const ace::items::Item x = index_.at(i);
        const std::string l = refuse(table, index_, Who::Lucia, {x.id, kPurple}, all), j = refuse(table, index_, Who::Jason, {x.id, kPurple}, all);
        if (x.tab != ace::items::Tab::clothing) { bodies += l.empty() || j.empty(); continue; }
        if (x.kind_name == "Hats and caps") expect(!l.empty() && !j.empty(), "a hat: " + hex(x.id));
        if (x.kind_name == "Glasses" || x.kind_name == "Headphones" || x.kind_name == "Masks") expect(!l.empty() && !j.empty(), "a piece the game moves itself: " + hex(x.id));
        if (table.is_child(x.id)) expect(!l.empty() && !j.empty(), "a child's piece: " + hex(x.id));
        lucia += l.empty(); jason += j.empty(); may += l.empty() || j.empty(); undrawn += (l.empty() || j.empty()) && !table.has_drawing_data(x.id);
        if (!l.empty() && !j.empty()) { hats += j.starts_with("Hats"); glasses += j.starts_with("Glasses"); phones += j.starts_with("Headphones"); masks += j.starts_with("Masks"); other += !j.starts_with("Hats") && !j.starts_with("Glasses") && !j.starts_with("Headphones") && !j.starts_with("Masks"); }
        if ((l.empty() || j.empty()) && i % 7 == 0) for (const Wearer& w : o.wearers(j.empty() ? Who::Jason : Who::Lucia, x.id)) { ++wearers; expect(w.person && pieces->offered(*w.person), "nobody who is held back is loaded for " + hex(x.id)); }
    }
    expect(!bodies, "only clothes: " + std::to_string(bodies));
    expect(may > 10'000 && hats > 3'000 && glasses > 3'000 && wearers > 1'000, "the list is there");
    for (const uint32_t k : {0x3cb0712cu, 0x92501c6au, 0x5c535057u, 0x39fc8baau, 0xaa9decefu}) expect(!refuse(table, index_, Who::Lucia, {k, kPurple}, all).empty() && !refuse(table, index_, Who::Jason, {k, kPurple}, all).empty(), "named in the notes as impossible: " + hex(k));
    std::cout << "note clothes that may get a new look by the lists: " << may << " (Lucia " << lucia << ", Jason " << jason << "). Refused: hats " << hats << ", glasses " << glasses << ", headphones " << phones << ", masks " << masks << ", others " << other << "\n";
    std::cout << "note of those " << undrawn << " are not known to have a shape the game can draw. The Session takes nothing off for them, the originals included\n";
    // finding out what a number was made from, over the whole list
    const auto t = std::chrono::steady_clock::now();
    uint32_t found = 0, tried = 0;
    o.originals([&](uint32_t k) { ++tried; if (id_of({k, kPurple}) == id_of(kPantsP)) found = k; return false; });
    std::cout << "note " << tried << " originals tried in " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() << " ms\n";
    expect(found == kPantsP.original, "found out again");
    // does any number made with this pattern hit a piece of the game, or another one?
    std::set<uint32_t> ids; int hit = 0, twice = 0;
    o.originals([&](uint32_t k) { const uint32_t id = id_of({k, kPurple}); hit += o.of_the_game(id); twice += !ids.insert(id).second; return false; });
    std::cout << "note with one pattern on all of them: " << hit << " numbers belong to a piece of the game, " << twice << " come twice. Those are refused\n";
    // numbers the item list does not have, but the game does
    int unknown = 0; for (const uint32_t k : scan_) unknown += !o.of_the_game(k);
    expect(scan_.size() > 60'000 && !unknown, std::to_string(unknown) + " of " + std::to_string(scan_.size()) + " numbers of the scan could be given to a new piece. Run make_numbers.py");
    const Choice taken{0x4adbd306, 0x09979259}; // comes out as 12d0debc, a piece of the scan
    expect(id_of(taken) == 0x12d0debc && o.of_the_game(id_of(taken)), "a number the scan has is refused");
}

// Every pair of eyes of the list, and everything else, with an iris
void eye_rules()
{
    constexpr uint64_t blue = 0xf4840ef42714d070;
    const auto all = [](uint32_t, uint32_t) { return true; };
    const Options o = options(table, index_, *pieces, covers);
    int pairs = 0, lucia = 0, jason = 0, others = 0, no_layer = 0, taken = 0, back = 0;
    std::set<uint32_t> ids;
    for (uint32_t i = 0; i < index_.size(); ++i) {
        const ace::items::Item x = index_.at(i);
        const Choice c{.original = x.id, .picture = blue};
        const std::string l = refuse(table, index_, Who::Lucia, c, all), j = refuse(table, index_, Who::Jason, c, all);
        if (x.kind_name != "Eyes") { ++others; if (l.empty() || j.empty()) expect(false, "no eyes: " + hex(x.id)); continue; }
        ++pairs;
        if (table.layer(x.id).id != kEyes) { ++no_layer; expect(!l.empty() && !j.empty(), "eye caps and the like: " + hex(x.id)); continue; }
        expect(!table.is_child(x.id) || (!l.empty() && !j.empty()), "a child's eyes: " + hex(x.id));
        lucia += l.empty(); jason += j.empty();
        if (!l.empty() && !j.empty()) continue;
        if (x.who == ace::items::kLucia) expect(!j.empty(), "hers are not for him: " + hex(x.id));
        if (x.who == ace::items::kJason) expect(!l.empty(), "his are not for her: " + hex(x.id));
        for (const Choice& no : {Choice{x.id, kPurple}, Choice{x.id, 0, 0x3b8b3457, {1, 2, 3}, 0x1bd029b3}, Choice{.original = x.id, .picture = 5}}) expect(!refuse(table, index_, Who::Lucia, no, all).empty() && !refuse(table, index_, Who::Jason, no, all).empty(), "no clothes, and no unknown iris: " + hex(x.id));
        for (const Iris& n : kIrises) { const uint32_t id = id_of({.original = x.id, .picture = n.picture}); taken += o.of_the_game(id); expect(ids.insert(id).second, "a number comes twice: " + hex(id)); }
    }
    std::cout << "note pairs of eyes in the list: " << pairs << ", another iris for " << lucia << " of Lucia's and " << jason << " of Jason's. Not in the layer of eyes: " << no_layer << ". Numbers that belong to a piece of the game: " << taken << "\n";
    expect(pairs > 2'000 && lucia + jason > 2'000 && others > 50'000 && no_layer < 100 && taken < 5, "the list is there");
    for (const uint32_t k : {0xadb206b7u, 0xbf43d9ddu, 0x11ad73a0u, 0x86aeae58u}) expect(refuse(table, index_, Who::Lucia, {.original = k, .picture = blue}, all) == "Only eyes can get an eye color.", "eye caps: " + hex(k));
    expect(refuse(table, index_, Who::Lucia, {.original = 0xb70bb068, .picture = 1}, all) == "Ace doesn't know this eye color." && refuse(table, index_, Who::Jason, {.original = 0xb70bb068, .picture = blue}, all) == "This piece only fits Lucia.", "the words");
    // the number alone says what it was made from: also for the real eyes of both
    o.originals([&](uint32_t k) { for (const Def& d : kRealEyes) back += k == d.id; return false; });
    expect(back == static_cast<int>(kRealEyes.size()), "the pairs of the tests are among the originals: " + std::to_string(back));
}

// The pattern list and the maker say the same about every piece
void list()
{
    int fine = 0, under = 0, pairs = 0, printed = 0;
    std::vector<uint32_t> thin; for (std::size_t i = 0; i < list_.count(); ++i) if (const auto p = list_.pattern(i); p.maybe_see_through) thin.push_back(p.id);
    expect(thin.size() > 100, "there are patterns that may be see-through");
    for (uint32_t i = 0; i < index_.size(); ++i) {
        const auto x = index_.at(i);
        const auto p = list_.piece(x.id);
        for (const Who w : {Who::Jason, Who::Lucia}) if (p.no == ace::patterns::No::fine && (w == Who::Jason ? p.jason : p.lucia)) {
            const auto offers = list_.offers(x.id, ace::patterns::Level::likely, 1);
            if (p.underwear && offers.empty()) continue;
            const std::string why = refuse(table, index_, w, {x.id, offers.empty() ? kPurple : list_.pattern(offers[0].pattern).id}, covers);
            ++fine;
            if (!why.empty() && printed++ < 5) expect(false, "the list offers patterns for " + hex(x.id) + ", the maker says: " + why);
        }
        const bool is = is_underwear(x) && x.tab == ace::items::Tab::clothing;
        expect(is == p.underwear || p.no == ace::patterns::No::unknown_piece, "both call the same pieces underwear: " + hex(x.id));
        if (!is) continue;
        const Who w = x.who == ace::items::kJason ? Who::Jason : Who::Lucia;
        ++under;
        for (const uint32_t t : thin) if (!covers(x.id, t)) { ++pairs; if (refuse(table, index_, w, {x.id, t}, covers).empty() && printed++ < 5) expect(false, "underwear " + hex(x.id) + " may get the see-through pattern " + hex(t)); }
        if (refuse(table, index_, w, {x.id, 0x12345678}, covers).empty() && printed++ < 5) expect(false, "underwear " + hex(x.id) + " may get a pattern nobody knows");
        if (refuse(table, index_, w, {x.id, kPurple}, {}).empty() && printed++ < 5) expect(false, "without the list underwear " + hex(x.id) + " may get a pattern");
    }
    expect(!printed && fine > 15'000 && under > 500 && pairs > 100'000, "compared: " + std::to_string(fine) + " pieces, " + std::to_string(under) + " of underwear, " + std::to_string(pairs) + " pairs");
    std::cout << "note " << fine << " times the list says a pattern may be tried and the maker agrees; " << pairs << " pairs of underwear and a pattern that may be see-through are refused\n";
}

void today() // what the Session of ACE_LIBS says about a made piece, whether it knows them or not
{
    for (const Who w : {Who::Jason, Who::Lucia}) {
        Rig r(w);
        const Choice vest = fit(w, ::kVestP);
        const Reply a = r.make({vest});
        expect(a.how == How::Done, "made: " + a.text + r.tail());
        const uint32_t id = id_of(vest);
        const auto p = r.s->pick(w, id);
        std::cout << "note pick: " << (p.ok() ? "ok" : p.problem) << "\n";
        const auto h = r.s->pick_hash(w, ace::hash::Part::Piece, id, 0, 0, true);
        std::cout << "note as a typed hash: " << (h.ok() ? "ok, part " + std::to_string(static_cast<int>(h.entry.part)) + " slot " + hex(h.entry.slot) : h.problem) << "\n";
        const auto e = r.end(r.s->put_on(w, p.ok() ? p : h));
        std::cout << "note put on: " << how(e.how) << ", " << e.text << " asked: " << r.asked << "\n";
        if (const auto* x = r.wearing(id)) std::cout << "note Wearing: " << r.s->name(w, id) << ", area " << static_cast<int>(x->area) << ", keeps " << static_cast<int>(x->keeps) << ", known " << x->known << ", by " << static_cast<int>(x->by) << "\n";
        r.g.start_save(); r.run(5'000);
        std::cout << "note after a save: " << r.s->status().news_text << " | " << r.s->status().dont_save << "\n";
        r.clean("today");
    }
}

// Not about the maker: the ORIGINAL pants over pants of hers that the hash table has no slot for. Nothing is checked, it is only written down
void two_pants()
{
    uint32_t odd = 0;
    for (uint32_t i = 0; i < index_.size() && !odd; ++i) if (const auto x = index_.at(i); x.tab == ace::items::Tab::clothing && x.kind_name == "Pants" && x.who == ace::items::kLucia && x.slot && !x.probably && !table.item_slot(Who::Lucia, x.id)) odd = x.id;
    const auto was = her_clothes;
    her_clothes[1].first = odd;
    {
        Rig r(Who::Lucia);
        const uint32_t pants = hers.at(kPantsP.original);
        const auto e = r.end(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, pants)));
        const auto on = r.has_on();
        std::cout << "note without the maker, " << hex(pants) << " put on over " << hex(odd) << ": " << how(e.how) << ", both on: " << (std::count(on.begin(), on.begin() + static_cast<int>(r.g.body().size()), odd) && std::count(on.begin(), on.begin() + static_cast<int>(r.g.body().size()), pants) ? "yes" : "no") << "\n";
        r.g.mistakes.clear();
        expect(e.how == ace::actions::How::Done, "the original goes on: " + e.text);
    }
    her_clothes = was;
}

void one_piece(Who w, const Choice& as, bool whole)
{
    Rig r(w, whole);
    const Choice c = fit(w, as);
    const std::string t = std::string(w == Who::Jason ? "Jason " : "Lucia ") + hex(c.original), before = r.outside();
    const uint32_t id = id_of(c);
    if (!r.put_on({c}, t + ": put on")) return;
    expect(r.on(c) && r.place(id) >= 0, t + ": it is on and stored");
    if (show) std::cout << r.outside() << r.tail() << "\n";
    const auto* p = r.wearing(id);
    expect(p && p->known && p->area == ace::actions::Area::Clothing && p->by == ace::actions::Piece::By::Ace && p->keeps == ace::actions::Keeps::Place && p->place == r.place(id), t + ": the Wearing page knows it" + (p ? " keeps " + std::to_string(static_cast<int>(p->keeps)) : ""));
    expect(r.s->name(w, id) == r.s->name(w, c.original), t + ": with the name of its original: " + r.s->name(w, id));
    expect(r.remove({id}).how == How::Failed && r.on(c), t + ": its place stays while it is on");
    r.g.start_save(); r.run(5'000);
    expect(r.s->status().news_text.find("Saved") == 0 && r.s->status().news_text.find("except") == std::string::npos && r.s->status().dont_save.empty(), t + ": after a save: " + r.s->status().news_text + r.s->status().dont_save);
    const Saved with = r.g.made_saves.back();
    for (const bool restart : {true, false, true}) {
        r.load(with, restart);
        expect(r.on(c) && r.s->status().dont_save.empty(), t + ": on after a load: " + r.s->status().dont_save + r.tail());
        const auto* q = r.wearing(id);
        expect(q && q->known && q->by == ace::actions::Piece::By::Ace && q->keeps == ace::actions::Keeps::Place, t + ": and known");
        expect(r.s->status().look[static_cast<int>(w)].note.empty(), t + ": no note: " + r.s->status().look[static_cast<int>(w)].note);
    }
    expect(r.s->status().can_undo, t + ": Undo is there after a restart");
    r.does(r.s->undo(w), t + ": Undo");
    expect(!r.on(c), t + ": it is off");
    const Reply out = r.remove(r.m->unused(w));
    expect(r.outside() == before, t + ": Undo and an empty place are the exact start: " + out.text + "\n" + before + "\n---\n" + r.outside() + r.tail());
    r.g.start_save(); r.run(5'000);
    expect(r.s->status().dont_save.empty(), t + ": no alarm afterwards: " + r.s->status().dont_save);
    r.clean(t);
}

void again() // change again, take off, empty the place, and back with Undo
{
    for (const Who w : {Who::Jason, Who::Lucia}) for (const bool whole : {false, true}) {
        Rig r(w, whole);
        const Choice vest = fit(w, ::kVestP), other = fit(w, ::kVestO);
        const std::string t = w == Who::Jason ? "Jason" : "Lucia", before = r.outside();
        const auto at_first = r.has_on();
        if (!r.put_on({vest}, t + ": first look")) return;
        if (!r.put_on({other}, t + ": second look")) return;
        expect(r.on(other) && !r.on(vest), t + ": the second one took the place of the first" + r.tail());
        // Undo goes back to the first look. If the first one's place was emptied, it is made again before
        if (const auto free = r.m->unused(w); !free.empty()) expect(r.remove(free).how == How::Done, t + ": the first one's place is emptied: " + r.m->reply().text);
        expect(r.place(id_of(vest)) < 0 && r.place(id_of(other)) >= 0, t + ": one place, not two");
#ifdef ACE_MADE
        r.run(2'000);
        std::vector<Choice> need;
        for (const uint32_t k : r.s->undo_needs(w)) if (const auto c = r.m->choice_of(k)) need.push_back(*c);
        expect(need.size() == 1, t + ": Undo needs the first one: " + std::to_string(need.size()));
        if (!need.empty()) expect(r.make(need).how == How::Done, t + (whole ? " whole" : "") + ": made again " + r.m->reply().text + r.tail());
#endif
        r.does(r.s->undo(w), t + ": Undo of the second");
        expect(r.on(vest) && !r.on(other), t + ": the first look is back" + r.tail());
        r.does(r.s->undo(w), t + ": Undo of the first");
        (void)r.remove(r.m->unused(w));
        expect(r.outside() == before, t + ": the exact start" + r.tail());
        // taken off instead of Undo
        if (!r.put_on({vest}, t + ": once more")) return;
        r.does(r.s->take_off(w, id_of(vest)), t + ": taken off");
        (void)r.remove(r.m->unused(w));
        // Taking off is not Undo: Ace may leave the clothes in the worn outfit instead of the saved one. But she wears what she wore, and the places are as they were
        expect(!r.on(vest) && r.place(id_of(vest)) < 0 && r.has_on() == at_first, t + ": off and out of its place\n" + before + "\n---\n" + r.outside() + r.tail());
        r.clean(t);
    }
}

void together()
{
    for (const Who w : {Who::Jason, Who::Lucia}) {
        Rig r(w);
        const std::string t = w == Who::Jason ? "Jason" : "Lucia", before = r.outside();
        const std::vector<Choice> l = fit(w, {kVestP, kGlovesP, kPantsP});
        expect(r.m->count(w, l).text == "This uses 3 storage places. 9 are free.", "count: " + r.m->count(w, l).text);
        if (!r.put_on(l, t + ": three at once")) return;
        for (auto& c : l) expect(r.on(c), t + ": all are on");
        r.g.start_save(); r.run(5'000);
        r.load(r.g.made_saves.back(), true);
        for (auto& c : l) expect(r.on(c), t + ": all are on after a restart");
        r.does(r.s->undo(w), t + ": one Undo for all");
        (void)r.remove(r.m->unused(w));
        expect(r.outside() == before, t + ": the exact start\n" + before + "\n---\n" + r.outside() + r.tail());
        r.clean(t);
    }
}
#ifdef ACE_MADE
int free_now(const Rig& r) { int n = 0; for (int i = 2; i < 22; ++i) n += !r.g.in_place(r.who, i); return n; }
void fill(Rig& r, int leave) // so many places stay free, the others hold something nobody of ours knows
{
    std::vector<int> f; for (int i = 2; i < 22; ++i) if (!r.g.in_place(r.who, i)) f.push_back(i);
    for (std::size_t k = static_cast<std::size_t>(leave); k < f.size(); ++k) { Def d = r.g.place(r.who, 3); d.id = 0x70000000 + static_cast<uint32_t>(f[k]); r.g.set_place(r.who, f[k], d); }
    r.run(2'000);
}
bool wears(const Rig& r, uint32_t k) { return std::any_of(r.g.body().begin(), r.g.body().end(), [&](Kit x) { return x.id == k; }); }
void save_and_restart(Rig& r, const std::string& t)
{
    r.g.start_save(); r.run(5'000);
    expect(r.s->status().news_text.find("Saved.") == 0 && r.s->status().dont_save.empty(), t + ": after a save: " + r.s->status().news_text + r.s->status().dont_save);
    r.load(r.g.made_saves.back(), true);
}

// A made piece is on in the last storage place, and a piece of the game that needs a place goes on over it
void no_place_free()
{
    using H = ace::actions::How;
    const uint32_t k = 0x1bd029b3;
    Rig r(Who::Jason);
    for (const uint32_t x : {k, 0x3eb23070u}) { r.g.allowed.insert(x); r.g.resident.insert(x); }
    r.load(r.g.save(), true);
    fill(r, 1);
    const std::string before = r.outside();
    const auto a = r.all(r.steps->look(Who::Jason, {::kNavy}));
    expect(a.how == H::Done && r.on(::kNavy) && !free_now(r), "the made gloves are on and no place is free: " + a.text + r.tail());
    const auto b = r.all(r.steps->put_on(Who::Jason, {r.s->pick(Who::Jason, k)}));
    expect(b.how == H::Done && b.text == "On. Save the game to keep it." && r.asked.empty(), "other gloves: " + b.text + " asked: " + r.asked + r.tail());
    expect(wears(r, k) && r.place(k) >= 0 && r.place(id_of(::kNavy)) < 0, "they are on and have the storage place");
    r.g.resident.erase(k);
    save_and_restart(r, "other gloves");
    expect(wears(r, k), "they are on after a restart" + r.tail());
    r.g.resident.insert(k);
    const auto u = r.all(r.steps->undo(Who::Jason)), v = r.all(r.steps->undo(Who::Jason));
    expect(u.how == H::Done && v.how == H::Done && r.on(::kNavy) && !wears(r, k), "Undo, twice: the made gloves are back: " + u.text + v.text + r.tail());
    const auto w = r.all(r.steps->undo(Who::Jason));
    expect(w.how == H::Done && r.outside() == before, "and once more: the exact start: " + w.text + "\n" + before + "\n---\n" + r.outside() + r.tail());
    r.clean("no place free");
}
// The look is changed again, and the only place is the one of the look that is on
void again_no_place()
{
    using H = ace::actions::How;
    for (const Who w : {Who::Jason, Who::Lucia}) for (const int leave : {1, 2}) {
        Rig r(w);
        const std::string t = std::string(w == Who::Jason ? "Jason, " : "Lucia, ") + std::to_string(leave) + " free";
        const Choice one = fit(w, ::kVestP), two = fit(w, ::kVestO), other = fit(w, ::kGlovesP);
        fill(r, leave);
        const std::string before = r.outside();
        expect(r.all(r.steps->look(w, {one})).how == H::Done, t + ": first look" + r.tail());
        const Count c = r.steps->count(w, {two});
        expect(c.ok && c.text == (leave == 1 ? "This uses the storage place of the look that is on now." : "This uses 1 storage place. 1 is free."), t + ": counted: " + c.text);
        expect(leave == 2 || !r.steps->count(w, {other}).ok, t + ": but not for another part of the body");
        const auto b = r.all(r.steps->look(w, {two}));
        expect(b.how == H::Done && r.on(two) && !r.on(one) && r.place(id_of(two)) >= 0 && r.place(id_of(one)) < 0, t + ": second look: " + b.text + r.tail());
        save_and_restart(r, t);
        expect(r.on(two), t + ": on after a restart");
        // with one place it was two steps: the first look came off before
        for (int i = 0; i < (leave == 1 ? 2 : 1); ++i) { const auto u = r.all(r.steps->undo(w)); expect(u.how == H::Done, t + ": Undo: " + u.text + r.tail()); }
        expect(r.on(one) && !r.on(two), t + ": the first look is back" + r.tail());
        if (leave == 2) { // the last places are used for something else: an honest no, and nothing changes
            expect(r.all(r.steps->look(w, {two})).how == H::Done, t + ": second look again");
            fill(r, 0);
            const std::string full = r.outside();
            const auto u = r.all(r.steps->undo(w));
            expect(u.how == H::Failed && u.text.starts_with("Undo can't make the piece from before again. This needs 1 storage place, and none is free.") && u.text.ends_with("Nothing was changed.") && r.outside() == full, t + ": no place for Undo: " + u.text);
            r.clean(t);
            continue;
        }
        const auto z = r.all(r.steps->undo(w));
        expect(z.how == H::Done && r.outside() == before, t + ": the exact start: " + z.text + "\n" + before + "\n---\n" + r.outside() + r.tail());
        r.clean(t);
    }
}
// It fails after the first look has come off: that one goes on again
void steps_fail()
{
    using H = ace::actions::How;
    for (const Who w : {Who::Jason, Who::Lucia}) {
        Rig r(w);
        const std::string t = w == Who::Jason ? "Jason" : "Lucia";
        const Choice one = fit(w, ::kVestP), two = fit(w, ::kVestO);
        fill(r, 1);
        expect(r.all(r.steps->look(w, {one})).how == H::Done, t + ": first look" + r.tail());
        const auto on = r.has_on();
        auto a = r.steps->look(w, {two});
        expect(a.how == H::Working && r.steps->undo(w).how == H::Failed, t + ": one thing at a time");
        for (int i = 0; i < 3'000 && r.steps->busy() && r.on(one); ++i) r.step();
        expect(!r.on(one), t + ": the first look is off for a moment");
        r.g.add_fault = World::Fault::SayNo;
        for (int i = 0; i < 3'000 && r.steps->busy() && !r.m->busy(); ++i) r.step();       // empties the place
        for (int i = 0; i < 3'000 && r.steps->busy() && r.m->busy(); ++i) r.step();
        for (int i = 0; i < 3'000 && r.steps->busy() && r.steps->reply().text.find("did not take") == std::string::npos; ++i) r.step();
        r.g.add_fault = World::Fault::None;
        a = r.all(a);
        expect(a.how == H::Failed && a.text.find("The game did not take the new piece.") != std::string::npos, t + ": says what went wrong: " + a.text + r.tail());
        expect(r.on(one) && r.has_on() == on && r.s->status().dont_save.empty(), t + ": the first look is on again" + r.tail());
        r.clean(t);
    }
}
// Another save is loaded after the first look has come off: nothing goes on there, and nothing of that save is undone
void steps_load()
{
    using H = ace::actions::How;
    for (const Who w : {Who::Jason, Who::Lucia}) {
        Rig r(w);
        const std::string t = w == Who::Jason ? "Jason" : "Lucia";
        const Choice one = fit(w, ::kVestP), two = fit(w, ::kVestO);
        fill(r, 1);
        expect(r.all(r.steps->look(w, {one})).how == H::Done, t + ": first look" + r.tail());
        r.g.start_save(); r.run(5'000);
        const Saved save = r.g.made_saves.back();
        r.load(save, false); // what a load alone changes does not count
        const std::string saved = r.outside();
        const auto on = r.has_on();
        (void)r.steps->look(w, {two});
        for (int i = 0; i < 3'000 && r.steps->busy() && r.on(one); ++i) r.step();
        expect(!r.on(one) && r.steps->busy(), t + ": the first look is off for a moment");
        r.load(save, false); // the save in which it is on, and can be undone
        const auto a = r.all(r.steps->reply());
        expect(a.how == H::Failed && a.text == "A save was loaded in between, so Ace stopped.", t + ": says so: " + a.text);
        expect(r.on(one) && !r.on(two) && r.has_on() == on && r.outside() == saved, t + ": the loaded save is as it was\n" + saved + "\n---\n" + r.outside() + r.tail());
        r.clean(t);
    }
}
// Once its place is empty only Ace's file says what a piece was made from
void lost_file()
{
    using H = ace::actions::How;
    for (const int lose : {0, 1, 2, 3}) { // nothing, the file, its copy, both
        Rig r(Who::Jason);
        const std::string t = "files lost: " + std::to_string(lose), before = r.outside();
        expect(r.all(r.steps->look(Who::Jason, {::kVestP})).how == H::Done && r.all(r.steps->look(Who::Jason, {::kVestO})).how == H::Done && r.place(id_of(::kVestP)) < 0, t + ": two looks, one place" + r.tail());
        { std::ifstream f(r.folder / "ace-made.txt"); std::string first; std::getline(f, first); expect(first.find("Safe to delete") == std::string::npos && first.find("Keep this file") != std::string::npos, t + ": the file does not say it may be deleted: " + first); }
        r.g.start_save(); r.run(5'000);
        r.stop();
        if (lose & 1) expect(fs::remove(r.folder / "ace-made.txt"), "there was a file");
        if (lose & 2) expect(fs::remove(r.folder / "ace-made-copy.txt"), "there was a copy");
        r.load(r.g.made_saves.back(), true);
        const std::string now = r.outside();
        const auto u = r.all(r.steps->undo(Who::Jason));
        if (lose == 3) { expect(u.how == H::Failed && u.text.ends_with("Nothing was changed.") && r.outside() == now, t + ": says so, nothing is changed: " + u.text); continue; }
        expect(u.how == H::Done && r.on(::kVestP), t + ": the first look is back: " + u.text + r.tail());
        expect(r.all(r.steps->undo(Who::Jason)).how == H::Done && r.outside() == before, t + ": the exact start" + r.tail());
        expect(fs::exists(r.folder / "ace-made.txt") && fs::exists(r.folder / "ace-made-copy.txt"), t + ": both files are there again");
        r.clean(t);
    }
}
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc < 7) return 2; // folder, part, hash table, item list, pattern list, numbers of the scan
    root = argv[1];
    show = argc > 7;
    { std::ifstream f(argv[5], std::ios::binary); list_bytes.assign(std::istreambuf_iterator<char>(f), {}); }
    if (const char* why = list_.open(list_bytes.data(), list_bytes.size())) { std::cout << "FAILED: " << why << "\n"; return 1; }
    { std::ifstream f(argv[6]); for (uint32_t k; f >> std::hex >> k;) scan_.push_back(k); }
    fs::create_directories(root);
    if (table.open(fs::path(argv[3]).c_str()) != ace::hash::FileError::None || index_.open(fs::path(argv[4]).c_str()) != ace::items::Error::none) { std::cout << "FAILED: the lists can't be read\n"; return 1; }
    pieces = std::make_unique<ace::actions::Pieces>(table, &index_);
    const auto one = [&](std::string_view kind, int skip) { for (uint32_t i = 0; i < index_.size(); ++i) if (const auto x = index_.at(i); x.tab == ace::items::Tab::clothing && x.kind_name == kind && x.who == ace::items::kLucia && x.slot && !x.probably && table.has_drawing_data(x.id) && (kind != "Pants" || table.item_slot(Who::Lucia, x.id)) && refuse(table, index_, Who::Lucia, {x.id, kPurple}, covers).empty() && !skip--) return x.id; return 0u; };
    hers = {{0x858eaa22, one("Vests", 0)}, {0x3d087751, one("Gloves", 0)}, {0x3eb23070, one("Gloves", 1)}, {0x1bd029b3, one("Vests", 1)}, {0x052e6d72, one("Pants", 0)}};
    for (auto& [his, her] : hers) if (!her) { std::cout << "FAILED: no piece of hers for " << hex(his) << "\n"; return 1; }
    her_clothes = {{one("Shoes", 0), kMyShoes}, {one("Pants", 1), kSaveShorts}, {one("T-shirts and tops", 0), kMyShirt}};
    for (auto& [k, like] : her_clothes) if (!k) { std::cout << "FAILED: no clothes of hers like " << hex(like) << "\n"; return 1; }
    check::Parts parts{{"rules", rules}, {"eye-rules", eye_rules}, {"today", today}, {"two-pants", two_pants}, {"same-list", list}};
    if (kKnows) {
        for (const Who w : {Who::Jason, Who::Lucia}) for (const bool whole : {false, true}) for (const auto& [name, c] : {std::pair{"vest", kVestP}, {"gloves", kGlovesP}, {"pants", kPantsP}, {"colors", kNavy}})
            parts.push_back({std::string(name) + (w == Who::Jason ? "-jason" : "-lucia") + (whole ? "-whole" : ""), [=] { one_piece(w, c, whole); }});
        parts.push_back({"again", again}); parts.push_back({"together", together});
#ifdef ACE_MADE
        parts.push_back({"no-place-free", no_place_free}); parts.push_back({"again-no-place", again_no_place}); parts.push_back({"steps-fail", steps_fail}); parts.push_back({"steps-load", steps_load}); parts.push_back({"lost-file", lost_file});
#endif
    }
    if (std::string(argv[2]) == "list") { for (auto& p : parts) std::cout << p.first << "\n"; return 0; }
    return check::run(parts, argv[2]);
}
