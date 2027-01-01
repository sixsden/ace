// The maker against the pretend game: both characters, one piece and several, every refusal, a failure at every single step, a save at every
// single step, a stop in the middle, restart and load. The pretend game writes down everything Ace must never do (World::mistakes): a write into
// the game's list of pieces or into a template is one of them.
#include "check.hpp"
#include "ace/maker/irises.hpp"
#include "piece_id.hpp"
#include "pretend.hpp"
#include "text.hpp"
#include <algorithm>
#include <fstream>

using namespace pretend;
using namespace ace::maker;
using check::expect;
using K = World::Kind;
namespace fs = std::filesystem;
namespace {
fs::path root;
constexpr uint32_t kOlive = 0x858eaa22, kCamoVest = 0x6a2f99fe, kBlackGloves = 0x3d087751, kPlainGloves = 0x3eb23070, kNavyGloves = 0x1bd029b3, kCross = 0x052e6d72, kKhaki = 0x984fa1ba;
constexpr uint32_t kPurple = 0xf5dc2c7d, kOtherPurple = 0x0e666096;
const Choice kVestP{kOlive, kPurple}, kGlovesP{kBlackGloves, kPurple}, kPantsP{kCross, kPurple}, kNavy{kPlainGloves, 0, 0x3b8b3457, {175, 16, 175}, kNavyGloves};
const std::vector<Choice> kAll{kVestP, kGlovesP, kPantsP, kNavy};
const Who kBoth[]{Who::Jason, Who::Lucia};
std::string of(Who w) { return w == Who::Jason ? "Jason" : "Lucia"; }
World::Makes makes_of(const Choice& c) { return {c.original, id_of(c), c.pattern, c.palette, c.numbers, true, 0, c.picture}; }
const ace::swap::Person* person(uint64_t model) { for (auto& p : ace::swap::people()) if (p.model_key == model) return &p; return nullptr; }

struct Setup { Who who = Who::Jason; bool whole = false, resident = true, wearers = false; std::function<void(World&)> also; };
struct Rig {
    Setup is;
    World g;
    std::vector<std::string> log;
    fs::path folder;
    ace::maker::Options options;
    std::unique_ptr<ace::live::Live> live;
    std::unique_ptr<Maker> m;
    bool wait = false;
    explicit Rig(Setup s = {}) : is(std::move(s))
    {
        static int count = 0;
        folder = root / ("rig" + std::to_string(count++ % 8));
        fs::remove_all(folder); fs::create_directories(folder);
        g.as_in_the_scan();
        g.own_memory = is.whole;
        g.who = is.who;
        for (auto& c : kAll) g.may_make(makes_of(c));
        for (auto& c : kAll) for (const uint32_t k : {c.original, c.lender}) if (k && is.resident) g.resident.insert(k);
        if (is.also) is.also(g);
        g.round_b_save();
        options.folder = folder; options.files = "t";
        options.log = [this](const std::string& t) { log.push_back(t); };
        options.whole_copies = is.whole;
        options.of_the_game = [this](uint32_t id) { return g.files.contains(id); };
        options.originals = [this](const std::function<bool(uint32_t)>& f) { for (auto& [id, d] : g.files) if (f(id)) return; };
        options.wait = [this] { return wait; };
        if (is.wearers) options.wearers = [this](Who, uint32_t kit) { // the first one never brings anything, as if the list were wrong
            std::vector<Wearer> l;
            for (auto& [model, outfits] : g.models) for (auto& o : outfits) if (std::find(o.second.begin(), o.second.end(), kit) != o.second.end()) if (const auto* p = person(model)) l.push_back({p, o.first});
            if (!l.empty()) for (auto& o : g.models[l[0].person->model_key]) if (std::find(o.second.begin(), o.second.end(), kit) == o.second.end()) { l.insert(l.begin(), {l[0].person, o.first}); break; }
            return l;
        };
        start();
        run(12'000);
    }
    void start()
    {
        m.reset(); live.reset();
        ace::live::Options o;
        o.folder = folder; o.files = "t"; o.build = "test";
        live = std::make_unique<ace::live::Live>(g, o);
        m = std::make_unique<Maker>(g, *live, g, options);
    }
    void step() { g.step(100); live->tick(g.now); m->tick(g.now); }
    void run(int64_t ms) { for (const int64_t end = g.now + ms; g.now < end;) step(); }
    Reply end(Reply r) { if (r.how != How::Working) return r; for (int i = 0; i < 3'000 && m->busy(); ++i) step(); expect(!m->busy(), "it has to end"); return m->reply(); }
    Reply make(std::vector<Choice> c) { return end(m->make(is.who, std::move(c))); }
    Reply remove(std::vector<uint32_t> ids) { return end(m->remove(is.who, std::move(ids))); }
    void load(const Saved& s, bool restart) { if (restart) { m.reset(); live.reset(); } g.load(s, restart); if (restart) start(); run(12'000); }
    int place(uint32_t id, std::optional<Who> w = {}) const { for (int i = 0; i < 23; ++i) if (g.in_place(w.value_or(is.who), i) == id) return i; return -1; }
    int stored() const { int n = 0; for (int i = 2; i < 22; ++i) n += g.in_place(is.who, i) != 0; return n; }
    Def should_be(const Choice& c) const
    {
        Def d = is.whole ? full(c) : g.made_from(makes_of(c));
        for (uint32_t up = g.files.at(c.original).link; up && !d.category; up = g.files.at(up).link) d.category = g.files.at(up).category; // a layer from the template has to be in the piece itself
        return d;
    }
    Def full(const Choice& c) const // everything the templates have
    {
        return g.made_whole(makes_of(c)); // the pretend game's own rule, not the code of complete.cpp
    }
    std::string tail() const { std::string s; for (std::size_t i = log.size() > 6 ? log.size() - 6 : 0; i < log.size(); ++i) s += "\n   | " + log[i].substr(0, 240); return s; }
    void clean(const std::string& when) { std::string s; for (auto& x : g.mistakes) s += "\n   ! " + x; expect(g.mistakes.empty(), when + ": the game was treated wrongly" + s + tail()); g.mistakes.clear(); }
    std::string outside() const { return g.snapshot().substr(0, g.snapshot().find("\nloaded")); } // what a save or the player could notice
    std::string originals() const { std::string s; for (auto& [id, d] : g.files) if (const Def l = g.listed(id); l.id) { s += hex(id); if (!(l == d)) s += " CHANGED"; s += "\n"; } return s; }
};

void ids()
{
    std::string h;
    for (uint8_t b : sha256("abc")) h += hex(b, 2);
    expect(h == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 of abc");
    expect(id_of(kPantsP) == 0x9d8d8d2a, "the number that is in a real save: " + hex(id_of(kPantsP)));
    expect(id_of({kOlive, kPurple, 0, {}, 0, 2}) == 0x62b943a5 && id_of({kBlackGloves, kPurple, 0, {}, 0, 2}) == 0x619018dc && id_of({0xfffc9516, 0x826b2ca0, 0, {}, 0, 1}) == 0x99de8207, "and those of the tests before this library");
    Choice c = kNavy;
    c.lender = 5;
    expect(id_of(c) == id_of(kNavy), "who lends the palette does not count");
    c.numbers[2] = 1;
    expect(id_of(c) != id_of(kNavy), "every number counts");
    c = kVestP; c.numbers = {1, 2, 3};
    expect(id_of(c) == id_of(kVestP), "numbers without a palette do not");
    expect(!id_of({kOlive}) && !id_of({0, kPurple}), "no choice, no number");
    // eyes with another iris. These numbers are in saves too, and never change again
    const auto eyes = [](uint32_t of, uint64_t picture) { return id_of({.original = of, .picture = picture}); };
    expect(eyes(0xb70bb068, 0xf4840ef42714d070) == 0x3386f1f4 && eyes(0x9b098d4e, 0xf4840ef42714d070) == 0x412a1070 && eyes(0x90355d25, 0x307eedd0f1687fbc) == 0x4468b66e && eyes(0x9342c964, 0x047a0ccd9ec53d59) == 0x0f91fcb4,
        "eyes: " + hex(eyes(0xb70bb068, 0xf4840ef42714d070)) + " " + hex(eyes(0x9342c964, 0x047a0ccd9ec53d59)));
    std::set<uint32_t> all;
    for (const Def& d : kRealEyes) for (const Iris& i : kIrises) all.insert(eyes(d.id, i.picture));
    expect(all.size() == kRealEyes.size() * std::size(kIrises), "each pair with each iris has its own");
    c = {.original = 0xb70bb068, .pattern = kPurple, .picture = 0xf4840ef42714d070};
    expect(!id_of(c), "a pattern and an iris: no number");
    c.pattern = 0; c.palette = 0x3b8b3457;
    expect(!id_of(c) && !eyes(0, 0xf4840ef42714d070), "a palette and an iris: no number");
}

void straight(bool whole)
{
    for (const Who w : kBoth) for (const Choice& c : kAll) {
        Rig r({.who = w, .whole = whole});
        const std::string t = of(w) + " " + hex(c.original), before = r.outside(), originals = r.originals();
        const Count n = r.m->count(w, {c});
        expect(n.ok && n.needed == 1 && n.free == 9 && n.text == "This uses 1 storage place. 9 are free." && r.outside() == before, t + ": counted first: " + n.text);
        const Reply a = r.make({c});
        const uint32_t id = id_of(c);
        const int p = r.place(id);
        expect(a.how == How::Done && a.ids == std::vector{id} && p == 6 && a.text == "The new piece is ready. It uses 1 storage place.", t + ": " + a.text + r.tail());
        if (p < 0) continue;
        expect(r.g.place(w, p) == r.should_be(c) && r.g.listed(id) == r.should_be(c), t + ": in the place and in the list, whole");
        expect(r.originals() == originals && originals.find("CHANGED") == std::string::npos, t + ": no piece of the game is changed");
        expect(!whole || !r.g.memory_writes, t + ": a whole copy writes nothing at all");
        const auto made = r.m->made(w);
        expect(made.size() == 1 && made[0].id == id && made[0].whole && made[0].place == p && r.m->stand_in(id) == c.original, t + ": Ace knows it again" + (made.empty() ? "" : made[0].trouble));
        expect(r.m->count(w, {c}).needed == 0 && r.make({c}).text == "It is stored already." && r.stored() == 12, t + ": the same choice again uses no other place");
        const Reply b = r.remove({id});
        expect(b.how == How::Done && r.outside() == before, t + ": taken out, and the start is back: " + b.text + r.tail());
        // the game's list may still have it. The same choice then is the same piece
        expect(r.make({c}).how == How::Done && r.g.place(w, 6) == r.should_be(c) && r.remove({id}).how == How::Done && r.outside() == before, t + ": once more" + r.tail());
        r.clean(t);
    }
}

void several(bool whole)
{
    for (const Who w : kBoth) {
        Rig r({.who = w, .whole = whole});
        const std::string before = r.outside();
        expect(r.m->count(w, kAll).text == "This uses 4 storage places. 9 are free.", "count: " + r.m->count(w, kAll).text);
        expect(r.m->count(w, {kVestP, kVestP}).needed == 1, "the same one twice is one");
        const Reply a = r.make(kAll);
        expect(a.how == How::Done && a.ids.size() == 4 && r.stored() == 15, of(w) + ": four at once: " + a.text + r.tail());
        for (auto& c : kAll) expect(r.place(id_of(c)) >= 0 && r.g.place(w, r.place(id_of(c))) == r.should_be(c), "each of them is whole");
        // change again: another pattern on the same piece is another number
        const Choice other{kOlive, kOtherPurple};
        r.g.may_make(makes_of(other));
        expect(r.make({other}).how == How::Done && r.place(id_of(other)) >= 0 && r.place(id_of(kVestP)) >= 0, "changed again: both are there until the old one is removed" + r.tail());
        std::vector<uint32_t> all = r.m->unused(w);
        expect(all.size() == 5, "all unused: " + std::to_string(all.size()));
        expect(r.remove(all).how == How::Done && r.outside() == before, "all out again, and the start is back" + r.tail());
        r.clean(of(w));
    }
}

void both_characters(bool whole)
{
    Rig r({.whole = whole});
    const std::string before = r.outside();
    expect(r.make({kVestP}).how == How::Done, "Jason has it");
    r.g.who = Who::Lucia; r.is.who = Who::Lucia;
    r.run(3'000);
    expect(r.make({kVestP}).how == How::Done && r.place(id_of(kVestP), Who::Lucia) >= 0, "Lucia gets the same piece" + r.tail());
    expect(r.m->made(Who::Jason).size() == 1 && r.m->made(Who::Lucia).size() == 1, "both are known");
    expect(r.remove({id_of(kVestP)}).how == How::Done && r.g.listed(id_of(kVestP)).id, "Lucia's place is free, Jason's piece stays");
    expect(r.m->remove(Who::Jason, {id_of(kVestP)}).how == How::Failed, "not while Lucia is played");
    r.g.who = Who::Jason; r.is.who = Who::Jason;
    r.run(3'000);
    expect(r.remove({id_of(kVestP)}).how == How::Done && r.outside() == before, "and the start is back" + r.tail());
    r.clean("both");
}

void full()
{
    for (int leave = 0; leave <= 4; ++leave) {
        Rig r;
        for (int i = 2, empty = 0; i < 22; ++i) if (!r.g.in_place(Who::Jason, i) && ++empty > leave) { Def d = r.g.place(Who::Jason, 3); d.id = 0x70000000 + static_cast<uint32_t>(i); r.g.set_place(Who::Jason, i, d); }
        const std::string before = r.outside(), w = std::to_string(leave) + " free";
        const int writes = r.g.memory_writes, stores = r.g.called[n::kStore];
        const Count c = r.m->count(Who::Jason, kAll);
        const Reply a = r.make(kAll);
        if (leave == 4) { expect(c.ok && a.how == How::Done && r.stored() == 20, w + ": just enough" + r.tail()); continue; }
        expect(!c.ok && c.needed == 4 && c.free == leave && a.how == How::Failed && a.text.ends_with("Nothing was changed."), w + ": " + a.text);
        expect(a.text.starts_with(leave ? leave == 1 ? "This needs 4 storage places, and only 1 is free." : "This needs 4 storage places, and only " : "This needs 4 storage places, and none is free."), w + ": " + a.text);
        expect(r.outside() == before && r.g.memory_writes == writes && r.g.called[n::kStore] == stores, w + ": nothing was touched");
        r.clean(w);
    }
}

void refusals()
{
    const auto one = [&](const std::string& what, const std::string& says, const Choice& c, const std::function<void(World&)>& set = {}, bool whole = false, const std::function<void(Rig&)>& then = {}) {
        Rig r({.whole = whole, .also = set});
        if (then) then(r);
        const std::string before = r.outside();
        const int stores = r.g.called[n::kStore];
        const Reply a = r.make({c});
        expect(a.how == How::Failed && a.text.find(says) != std::string::npos, what + ": says " + a.text + r.tail());
        expect(r.outside() == before && !r.g.memory_writes && r.g.called[n::kStore] == stores && !r.g.adds, what + ": nothing was touched");
        r.clean(what);
    };
    const auto change = [](uint32_t id, const std::function<void(Def&)>& f) { return [=](World& g) { f(g.files.at(id)); }; };
    const auto layer = [&](uint32_t c) { return change(0x45be4a85, [=](Def& d) { d.category = c; }); };
    const auto vest_layer = [&](uint32_t c) { return [=](World& g) { g.files.at(kOlive).category = 0; layer(c)(g); }; }; // it comes from the template
    for (uint32_t c : {0x9925c067u, 0xb8f8d0aeu}) one("a hat", "Hats can't", kVestP, vest_layer(c));
    for (uint32_t c : {0xd49a5421u, 0xaa762282u}) one("glasses", "Glasses can't", kVestP, vest_layer(c));
    one("headphones", "Headphones can't", kVestP, vest_layer(0xbcc9a791));
    one("a mask", "Masks can't", kVestP, vest_layer(0xbf718b3a));
    one("the mark", "never keeps copies", kVestP, change(kOlive, [](Def& d) { d.tags.push_back({0xa752f342, {1}}); }));
    one("a child", "belongs to a child", kVestP, change(kOlive, [](Def& d) { d.tags.push_back({0x3a57a0fc, {0xdf3d37b1}}); }));
    one("run-time data", "while it runs", kPantsP, change(kCross, [](Def& d) { d.vers.at(0).own = 2; }));
    one("odd files", "extra files of a kind", kPantsP, change(kCross, [](Def& d) { d.vers.at(0).extras.push_back({5, 3, 0, {1}}); }));
    one("nothing to show", "nothing to show", kVestP, change(kOlive, [](Def& d) { d.link = 0; }));
    one("a template is gone", "not loaded", kVestP, change(0x45be4a85, [](Def& d) { d.link = 0x01020304; }));
    one("a pattern the game lacks", "doesn't have this pattern", {kOlive, 0x12345678});
    one("the same pattern", "has this pattern already", {kOlive, 0xa2c76512});
    one("colors on a pattern", "colors do nothing", {kOlive, 0, 0x3b8b3457, {1, 2, 3}, kNavyGloves});
    one("a lender with another palette", "can't tell if the game has these colors", {kPlainGloves, 0, 0x3b8b3457, {1, 2, 3}, kOlive});
    one("no lender", "can't tell if the game has these colors", {kPlainGloves, 0, 0x3b8b3457, {1, 2, 3}});
    one("the same colors", "has these colors already", {kPlainGloves, 0, 0x05317603, {0x12, 0x2b, 0x12}, kPlainGloves});
    one("both", "not both", {kPlainGloves, kPurple, 0x3b8b3457, {1, 2, 3}, kNavyGloves});
    one("nothing chosen", "Pick a piece", {kOlive});
    one("pictures only in a farther template", "would not show any more after loading", kVestP, change(0x45be4a85, [](Def& d) { d.vers.at(0).tex_a = 0; }));
    one("the list of pieces is full", "almost full", kVestP, {}, false, [](Rig& r) { r.g.grow_list(r.g.count() + 999); });
    one("not in the list of loaded pieces", "knows nobody who wears it", {0x20000001, kPurple});
    // an original that is stored itself: the game keeps no second copy of it
    const auto stored = [](Rig& r) { r.g.set_place(Who::Jason, 9, r.g.files.at(kOlive)); };
    one("stored itself", "keeps no second copy", kVestP, {}, false, stored);
    {
        Rig r({.whole = true});
        stored(r);
        const std::string before = r.outside();
        expect(r.make({kVestP}).how == How::Done && r.g.place(Who::Jason, 6) == r.full(kVestP) && r.remove({id_of(kVestP)}).how == How::Done && r.outside() == before, "but with whole copies it works" + r.tail());
        r.clean("stored itself, whole");
    }
    { // made, taken out, and then the original comes back from a save without its template: the game still knows the made one, with the link
        Rig r({.whole = true});
        expect(r.make({kVestP}).how == How::Done && r.remove({id_of(kVestP)}).how == How::Done && r.g.listed(id_of(kVestP)).link, "the game still knows it" + r.tail());
        while (r.g.listed(kOlive).id) r.g.let_go(kOlive);
        Def saved = r.g.seen(kOlive, true);
        expect(!saved.link, "as a save has it");
        r.g.set_place(Who::Jason, 9, saved);
        const Reply a = r.make({kVestP});
        expect(a.how == How::Done && r.place(id_of(kVestP)) >= 0, "the same look again: " + a.text + r.tail());
        r.clean("the original without its template");
    }
    { // What Ace can't copy whole is made the way from before, and the log says why
        Rig r({.whole = true, .also = [](World& g) { g.files.at(0x45be4a85).vers.at(0).tags = {{9, {1}}, {5, {1}}}; }});
        r.g.own_memory = false;
        const std::string before = r.outside();
        const Reply a = r.make({kVestP});
        expect(a.how == How::Done && r.g.place(Who::Jason, 6) == r.g.made_from(makes_of(kVestP)) && r.g.memory_writes, "not to be copied whole: the old way: " + a.text + r.tail());
        expect(std::any_of(r.log.begin(), r.log.end(), [&](auto& l) { return l.find(", the old way: a list in ") != std::string::npos; }), "and the log says why" + r.tail());
        expect(r.remove({id_of(kVestP)}).how == How::Done && r.outside() == before, "and out again" + r.tail());
        r.clean("the old way");
    }
    // Seen in the real game (vest 9b271dea): one extra texture Ace can't copy, in a farther template. Only that one stays out, not the hide masks and links too.
    // near: in the nearest template. Then its version stays there, and the save writer brings it
    for (const bool near : {false, true}) for (const Who w : kBoth) {
        const std::string t = of(w) + (near ? " odd in the nearest template" : " odd in a farther template");
        Rig r({.who = w, .whole = true, .also = [near](World& g) { g.files.at(near ? 0x45be4a85 : 0xee68e407).vers.at(0).extras = {{5, 3, 0, {}}}; }});
        const std::string before = r.outside();
        const uint32_t id = id_of(kVestP);
        const Reply a = r.make({kVestP});
        const int p = r.place(id);
        expect(a.how == How::Done && p >= 0 && !r.g.memory_writes, t + ": made, and nothing written: " + a.text + r.tail());
        if (p < 0) continue;
        const Def is = r.g.place(w, p), all = r.g.seen(kOlive, true);
        expect(is == r.full(kVestP) && is.vers.size() == (near ? 2u : 3u), t + ": whole but for that" + r.tail());
        for (auto& v : is.vers) for (auto& x : all.vers) if (x.id == v.id) expect(v.masks == x.masks && v.links == x.links && v.layer == x.layer && v.tags == x.tags && !(v.masks.empty() && v.links.empty()), t + ": hide masks and links are there in " + hex(v.id));
        expect(std::any_of(r.log.begin(), r.log.end(), [&](auto& l) { return l.find(near ? ", put together by Ace. A save will lack: lists in 44e21c90, layer in 44e21c90" : ", put together by Ace. A save will lack: extra textures in 44e21c90") != std::string::npos; }), t + ": the log says what is missing" + r.tail());
        const auto saved = r.g.save();
        r.load(saved, true);
        const auto made = r.m->made(w);
        expect(made.size() == 1 && made[0].id == id && made[0].whole && r.make({kVestP}).text == "It is stored already.", t + ": after a restart Ace knows it again" + r.tail());
        expect(r.remove({id}).how == How::Done && r.place(id) < 0, t + ": out again" + r.tail());
        const Reply again = r.make({kVestP});
        expect(again.how == How::Done && r.place(id) >= 0, t + ": and once more: " + again.text + r.tail());
        expect(r.remove({id}).how == How::Done && r.outside() == before, t + ": nothing is left" + r.tail());
        r.clean(t);
    }
    for (const char* what : {"a rule of the list", "no memory", "no add step", "in a car", "a loading screen", "too many"}) {
        Rig r;
        const std::string w = what, before = r.outside();
        std::vector<Choice> all{kVestP};
        if (w == "a rule of the list") { r.options.refuse = [](Who, const Choice&) { return std::string("No."); }; r.start(); r.run(3'000); }
        if (w == "no memory") r.g.memory_ok = false;
        if (w == "no add step") r.g.engine_ok = false;
        if (w == "in a car") r.g.vehicle = true;
        if (w == "a loading screen") r.g.loading = true;
        if (w == "too many") all.assign(21, kVestP);
        if (w == "in a car") r.run(1'000);
        if (w == "a loading screen") { r.live->tick(r.g.now += 1'000); }
        const Reply a = r.end(r.m->make(Who::Jason, all));
        r.g.loading = false;
        expect(a.how == How::Failed && !a.text.empty() && r.outside() == before && !r.g.memory_writes, w + ": " + a.text);
        r.clean(w);
    }
}

// A number that is taken by something else is never written over
void taken()
{
    for (const bool whole : {false, true}) {
        Rig r({.whole = whole});
        Def d = r.g.files.at(kCross); // the game knows something else under it
        d.id = id_of(kVestP);
        r.g.quiet_let_go = true;
        r.g.set_place(Who::Lucia, 9, d);
        const std::string before = r.outside();
        const Def was = r.g.listed(d.id);
        const Reply a = r.make({kVestP});
        expect(a.how == How::Failed && a.text.find("already knows another piece") != std::string::npos && r.g.listed(d.id) == was && r.outside() == before, "the game has it: " + a.text);
        r.g.mistakes.clear();
    }
    Rig r;
    r.options.of_the_game = [](uint32_t id) { return id == id_of(kVestP); };
    r.start(); r.run(3'000);
    expect(r.make({kVestP}).text.find("belongs to another piece") != std::string::npos, "the item list has it");
    r.clean("taken");
}

// One step of the game fails, or all from there on, with a word or without. Then: done and right, or as before, or "Don't save"
void failures(K kind, bool forever, bool silent, bool whole)
{
    const std::vector<Choice> two{kPantsP, kNavy};
    int done = 0, back = 0, broken = 0, stays = 0;
    auto r = std::make_unique<Rig>(Setup{.whole = whole});
    r->g.quiet_let_go = forever;
    for (int at = 0, clean_steps = 0; clean_steps < 1; ++at) {
        const std::string before = r->outside();
        (void)r->m->make(Who::Jason, two);
        r->g.arm(kind, at, forever ? 1 << 30 : 1, silent);
        Reply a = r->m->reply();
        for (int i = 0; i < 1'500 && r->m->busy(); ++i) r->step();
        const bool hit = r->g.steps > at;
        r->g.disarm();
        a = r->m->reply();
        const std::string w = "failure " + std::to_string(at) + ": " + a.text;
        bool fresh = false;
        expect(!r->m->busy(), w + ": has to end");
        if (a.how == How::Done) {
            ++done;
            r->run(300);
            for (auto& c : two) expect(r->place(id_of(c)) >= 0 && r->g.place(Who::Jason, r->place(id_of(c))) == r->should_be(c) && r->g.listed(id_of(c)) == r->should_be(c), w + ": not right" + r->tail());
            const Reply out = r->remove({id_of(two[0]), id_of(two[1])});
            expect(out.how == How::Done && r->outside() == before, w + ": can't be taken out: " + out.text + r->tail());
        } else if (!r->m->dont_save().empty()) {
            ++broken; fresh = true;
            expect(forever, w + ": one single failure must not break it" + r->tail());
            expect(a.text.find("Don't save") != std::string::npos, w);
        } else if (a.text.find("still in") != std::string::npos) { // the first piece is whole, and the game does not take it back
            ++stays; fresh = true;
            const uint32_t id = id_of(two[0]);
            expect(forever, w + ": one single failure must not leave a piece" + r->tail());
            expect(a.text.find("Nothing was changed") == std::string::npos && a.text.ends_with("One new piece is still in a storage place. Nobody wears it, and Ace can empty that place later."), w + ": says it");
            expect(r->place(id) >= 0 && r->g.place(Who::Jason, r->place(id)) == r->should_be(two[0]) && r->g.listed(id) == r->should_be(two[0]) && r->place(id_of(two[1])) < 0, w + ": it is not whole" + r->tail());
            r->run(1'000);
            expect(r->m->unused(Who::Jason) == std::vector<uint32_t>{id}, w + ": it is offered for emptying");
            const Reply out = r->remove({id});
            expect(out.how == How::Done && r->outside() == before, w + ": and that works: " + out.text + r->tail());
        } else {
            ++back;
            expect(r->outside() == before, w + ": not as before" + r->tail());
        }
        expect(r->originals().find("CHANGED") == std::string::npos, w + ": a piece of the game is changed");
        r->clean(w);
        if (!hit) ++clean_steps;
        if (fresh || forever) { r = std::make_unique<Rig>(Setup{.whole = whole}); r->g.quiet_let_go = forever; }
        else r->run(500);
        if (at > 20'000) { expect(false, "no end"); break; }
        if (forever && at > 60) at += 6;
    }
    std::cout << "note done " << done << ", as before " << back << ", one piece stays " << stays << ", don't save " << broken << "\n";
    expect(done && (back || kind == K::Read || kind == K::Lookup), "the failures reached the middle");
}

// The game saves at every single step. No save may hold anything half done, and it ends well
void saves(bool whole)
{
    const std::vector<Choice> two{kPantsP, kNavy};
    int done = 0, inside = 0;
    for (int at = 0;; ++at) {
        Rig r({.whole = whole});
        const std::string before = r.outside();
        int step = 0;
        bool hit = false;
        const auto look = [&](const Saved& s, const std::string& w) {
            for (const Def& d : s.places[static_cast<int>(Who::Jason)]) for (auto& c : two) if (d.id == id_of(c)) {
                ++inside;
                expect(d.pattern == r.should_be(c).pattern && d.palette == r.should_be(c).palette && d.tints == r.should_be(c).tints && d.vers.size() == r.full(c).vers.size(), w + ": half a piece in a save");
            }
        };
        r.g.watch = [&](K, uint64_t) { if (step++ == at && !hit) { hit = true; r.g.start_save(); } };
        const Reply a = r.make(two);
        r.g.watch = nullptr;
        const std::string w = "a save at step " + std::to_string(at) + ": " + a.text;
        // the save writer copies the places on another thread, so every state in between has to be fine as well: see World::check()
        for (auto& s : r.g.made_saves) look(s, w);
        // the call that is under way in the moment the save begins can't know of it
        std::erase_if(r.g.mistakes, [](const std::string& m) { return m.find("while the game was saving") != std::string::npos; });
        expect(a.how == How::Done, w + r.tail());
        done += a.how == How::Done;
        if (a.how == How::Done) for (auto& c : two) expect(r.place(id_of(c)) >= 0 && r.g.place(Who::Jason, r.place(id_of(c))) == r.should_be(c), w + ": right in the end");
        r.run(1'000);
        expect(r.remove({id_of(two[0]), id_of(two[1])}).how == How::Done && r.outside() == before, w + ": out again" + r.tail());
        r.clean(w);
        if (!hit) break;
        if (at > 60) at += 16;
        if (at > 20'000) { expect(false, "no end"); break; }
    }
    std::cout << "note " << done << " times, " << inside << " new pieces seen in saves\n";
}

// The game or the PC stops at any step. The last save is loaded, and Ace starts anew
void stops()
{
    int notes = 0, times = 0;
    for (int at = 0;; at += at > 40 ? 23 : 1) {
        Rig r;
        const Saved last = r.g.save();
        const std::string before = r.outside();
        int step = 0;
        bool hit = false;
        struct Stop {};
        r.g.watch = [&](K, uint64_t) { if (step++ >= at) { hit = true; throw Stop{}; } }; // from here on nothing reaches the game any more
        try { (void)r.make({kPantsP, kNavy}); } catch (const Stop&) {}
        r.g.watch = nullptr;
        r.g.quiet_let_go = true;
        r.load(last, true);
        const std::string w = "stopped at step " + std::to_string(at);
        expect(r.outside() == before, w + ": the save is as it was");
        notes += !r.m->note().empty(); ++times;
        const Reply a = r.make({kPantsP, kNavy});
        expect(a.how == How::Done && r.m->made(Who::Jason).size() == 2, w + ": works again: " + a.text + r.tail());
        r.clean(w);
        if (!hit) break;
    }
    std::cout << "note " << times << " stops, " << notes << " with a word about it at the next start\n";
    expect(notes > 0, "some stops are noticed");
}

void add_step()
{
    using F = World::Fault;
    for (const bool whole : {false, true}) for (const F f : {F::SayNo, F::NotAdded, F::WrongCopy, F::Crash}) for (int field = 0; field < (f == F::WrongCopy ? 5 : 1); ++field) for (const bool locked : {false, true}) {
        if (locked && f != F::Crash) continue;
        Rig r({.whole = whole});
        const std::string before = r.outside(), w = "add step " + std::to_string(static_cast<int>(f)) + " " + std::to_string(field) + (whole ? " whole" : "");
        r.g.add_fault = f; r.g.wrong_field = field; r.g.fault_keeps_lock = locked;
        const Reply a = r.make({kPantsP});
        expect(a.how == How::Failed, w + ": " + a.text);
        if (f == F::Crash) {
            expect(r.m->blocked() && a.text.find("Don't save") != std::string::npos && !r.m->dont_save().empty(), w + ": " + a.text);
            expect(r.place(id_of(kPantsP)) < 0, w + ": the new number is gone from the place");
            const int stores = r.g.called[n::kStore];
            expect(r.make({kVestP}).how == How::Failed && r.g.called[n::kStore] == stores, w + ": nothing more is changed");
        } else expect(r.outside() == before && r.m->dont_save().empty() && a.text.ends_with("Nothing was changed."), w + ": as before: " + a.text + r.tail());
        r.clean(w);
    }
}

void wrong_copies() // the game's store native did not copy truly: nothing is written into that copy
{
    for (const bool whole : {false, true}) for (int field = 0; field < 4; ++field) {
        Rig r({.whole = whole});
        const std::string before = r.outside(), w = "wrong copy " + std::to_string(field) + (whole ? " whole" : "");
        r.g.wrong_store = field;
        const int writes = r.g.memory_writes;
        const Reply a = r.make({kPantsP});
        expect(a.how == How::Failed && a.text == "The stored piece is not a true copy. Nothing was changed.", w + ": " + a.text + r.tail());
        expect(r.g.memory_writes == writes, w + ": nothing was written: " + std::to_string(r.g.memory_writes - writes));
        expect(r.outside() == before && r.m->dont_save().empty(), w + ": as before");
        r.g.wrong_store = -1;
        if (whole) std::erase_if(r.g.mistakes, [](const std::string& x) { return x.starts_with("a save made now would hold"); }); // the game's own wrong copy, until Ace has emptied the place in the same moment
        r.clean(w);
    }
}

void restart()
{
    for (const Who who : kBoth) for (const bool whole : {false, true}) for (const bool book : {true, false}) {
        Rig r({.who = who, .whole = whole});
        const std::string w = of(who) + (whole ? " whole" : "") + (book ? "" : " without the file");
        const Saved first = r.g.save();
        const std::string before = [&] { r.load(first, false); return r.outside(); }();
        expect(r.make(kAll).how == How::Done, w + ": made" + r.tail());
        // put on, as ace::actions does it: into the outfit
        auto& records = r.g.chars[static_cast<int>(who)].records;
        const auto worn = records[r.g.chars[static_cast<int>(who)].active];
        records[r.g.chars[static_cast<int>(who)].active].push_back({id_of(kVestP)});
        r.g.body().push_back({id_of(kVestP)});
        expect(r.remove({id_of(kVestP)}).text.find("An outfit still uses it") != std::string::npos, w + ": not while it is worn: " + r.m->reply().text);
        expect(r.m->unused(who).size() == 3, w + ": the others are free");
        r.g.start_save(); r.run(1'000);
        const Saved save = r.g.made_saves.back();
        for (const int times : {1, 2, 3}) {
            if (!book) for (const char* f : {"t-made.txt", "t-made-copy.txt"}) fs::remove(r.folder / f);
            r.load(save, times != 2); // restart, the same save again, restart
            const auto made = r.m->made(who);
            expect(made.size() == 4 && std::all_of(made.begin(), made.end(), [](const Made& m) { return m.whole; }), w + ": all four are known again" + (made.empty() ? "" : made[0].trouble) + r.tail());
            for (auto& c : kAll) expect(r.m->stand_in(id_of(c)) == c.original && std::any_of(made.begin(), made.end(), [&](const Made& m) { return m.id == id_of(c) && m.choice.pattern == c.pattern && m.choice.palette == c.palette; }), w + ": made from the right one");
            // The game's list now has what the save had. The same choice is still the same piece
            expect(r.make(kAll).text == "It is stored already.", w + ": " + r.m->reply().text);
        }
        for (auto& c : kAll) { // a whole copy has every small list in the save, the proven way has gaps there
            const Def d = r.g.place(who, r.place(id_of(c)));
            const Def f = r.full(c);
            bool lists = d.vers.size() == f.vers.size();
            for (auto& v : f.vers) lists = lists && std::any_of(d.vers.begin(), d.vers.end(), [&](const Ver& x) { return x.id == v.id && x.links == v.links && x.layer == v.layer && x.extras == v.extras; });
            if (whole) expect(lists, w + ": complete in the save");
            else if (c.original == kCross) expect(!lists, w + ": the known gap is there, or this test proves nothing");
            for (auto& v : d.vers) expect(v.shape && v.tex_a && v.tex_b && v.material, w + ": every version can be shown");
        }
        // Undo: off, and out of the places
        r.g.chars[static_cast<int>(who)].records[r.g.chars[static_cast<int>(who)].active] = worn;
        std::erase_if(r.g.body(), [](Kit k) { return k.id == id_of(kVestP); });
        expect(r.remove(r.m->unused(who)).how == How::Done && r.outside() == before, w + ": the exact start is back" + r.tail());
        // and an Undo that needs it again: from what Ace remembers
        const auto c = r.m->choice_of(id_of(kVestP));
        expect(c && r.make({*c}).how == How::Done && r.place(id_of(kVestP)) >= 0, w + ": made again from the file or the number" + r.tail());
        r.clean(w);
    }
}

void loading()
{
    { // nobody has the pieces loaded: people who wear them are asked for, and let go again
        Rig r({.resident = false, .wearers = true});
        expect(!r.live->loaded({kOlive}), "not loaded");
        expect(r.m->count(Who::Jason, kAll).ok, "can be counted before");
        const Reply a = r.make(kAll);
        expect(a.how == How::Done && r.stored() == 15, "loaded and made: " + a.text + r.tail());
        r.run(3'000);
        expect(!r.g.open_things(), "everybody is let go");
        for (auto& c : kAll) expect(r.g.listed(id_of(c)).id != 0, "and the pieces stay");
        r.clean("wearers");
    }
    { Rig r({.resident = false, .wearers = true}); r.g.never_loads = true; const std::string b = r.outside(); const Reply a = r.make({kVestP}); expect(a.how == How::Failed && r.outside() == b, "never loads: " + a.text); r.run(1'000); expect(!r.g.open_things(), "let go"); r.clean("never"); }
    { Rig r({.resident = false, .wearers = true}); r.g.outfit_ms = 3'000; (void)r.m->make(Who::Jason, {kVestP}); r.run(500); r.m->cancel(); expect(r.m->reply().text == "Cancelled. Nothing was changed." && !r.m->busy(), "cancelled"); r.run(1'000); expect(!r.g.open_things(), "let go"); r.clean("cancel"); }
    { Rig r({.resident = false, .wearers = true}); r.g.outfit_ms = 3'000; const Saved s = r.g.save(); (void)r.m->make(Who::Jason, {kVestP}); r.run(500); r.g.load(s, false); r.run(12'000); expect(r.m->reply().how == How::Failed && !r.m->busy() && r.stored() == 11, "a load in the middle: " + r.m->reply().text); expect(r.make({kVestP}).how == How::Done, "and then it works"); r.clean("load"); }
    { Rig r; r.wait = true; (void)r.m->make(Who::Jason, {kVestP}); r.run(5'000); expect(r.m->busy() && r.stored() == 11 && !r.g.memory_writes, "waits while clothes are changed"); expect(r.m->make(Who::Jason, {kGlovesP}).how == How::Failed, "one thing at a time"); r.wait = false; expect(r.end(r.m->reply()).how == How::Done, "then goes on"); r.clean("wait"); }
    { Rig r; r.wait = true; (void)r.m->make(Who::Jason, {kVestP}); r.run(70'000); expect(!r.m->busy() && r.m->reply().how == How::Failed && r.stored() == 11, "not for ever: " + r.m->reply().text); }
    { Rig r; const std::string b = r.outside(); (void)r.m->make(Who::Jason, {kVestP}); r.g.cutscene = true; r.run(3'000); expect(r.outside() == b, "nothing during a scene"); r.g.cutscene = false; expect(r.end(r.m->reply()).how == How::Done, "after it"); r.clean("scene"); }
}

void meddling() // the game empties the place itself, or moves its list, at any step
{
    for (const Choice& c : {kPantsP, kVestP}) for (const bool moves : {false, true}) for (int at = 0;; at += c.original == kCross && at > 60 ? 7 : 1) { // the vest at every step, and with its layer in the template: there Ace writes over a 0, and an emptied place is all zeros
        Rig r({.also = [](World& g) { g.files.at(kOlive).category = 0; }});
        r.g.quiet_let_go = true;
        int step = 0;
        bool hit = false, inside = false, blind = false;
        r.g.watch = [&](K k, uint64_t what) {
            if (inside || step++ != at) return;
            hit = inside = true;
            blind = !moves && (k == K::Write || k == K::Any || (k == K::Native && (what == n::kClearStored || what == n::kStore))); // between the last look and the write itself nobody can see anything
            if (moves) r.g.list_moves(); else for (int i = 6; i < 12; ++i) if (r.g.in_place(Who::Jason, i)) r.g.game_empties(Who::Jason, i);
            inside = false;
        };
        const Reply a = r.make({c});
        r.g.watch = nullptr;
        const std::string w = std::string(moves ? "the list moves" : "the place is emptied") + " at step " + std::to_string(at) + ": " + a.text;
        if (!hit) break;
        if (blind) continue;
        r.clean(w);
        const int p = r.place(id_of(c));
        expect(p < 0 ? r.stored() == 11 : r.g.place(Who::Jason, p) == r.should_be(c), w + ": nothing or a whole piece" + r.tail());
        expect(!moves || a.how == How::Done, w + r.tail());
        expect(r.originals().find("CHANGED") == std::string::npos, w + ": a piece of the game is changed");
        if (at > 20'000) { expect(false, "no end"); break; }
    }
}

void in_use() // a piece keeps its place while any outfit of either character asks for it, also one that is not on
{
    for (const Who who : kBoth) {
        Rig r({.who = who});
        const std::string w = of(who);
        const uint32_t id = id_of(kVestP);
        expect(r.make({kVestP}).how == How::Done && r.m->unused(who).size() == 1, w + ": made and not used yet" + r.tail());
        auto& mine = r.g.chars[static_cast<int>(who)].records[0x765d2dbe];
        const auto was = mine;
        mine.push_back({id});
        expect(r.m->unused(who).empty(), w + ": a saved outfit uses it");
        const Reply no = r.remove({id});
        expect(no.how == How::Failed && no.text.find("An outfit still uses it") != std::string::npos && r.place(id) >= 0, w + ": it stays: " + no.text);
        mine = was;
        auto& other = r.g.chars[1 - static_cast<int>(who)].records[0x765d2dbe]; // the other one has no place of its own for it
        const auto others = other;
        other.push_back({id});
        expect(r.m->unused(who).empty() && r.remove({id}).how == How::Failed && r.place(id) >= 0, w + ": the other character's outfit uses it");
        other = others;
        expect(r.remove({id}).how == How::Done && r.place(id) < 0, w + ": now it goes");
        r.clean(w + ": in use");
    }
}

void waiting() // the Session is changing clothes: nothing happens until it is done
{
    Rig r;
    r.wait = true;
    const std::string before = r.outside();
    (void)r.m->make(Who::Jason, {kVestP});
    r.run(3'000);
    expect(r.m->busy() && r.outside() == before && !r.g.called[n::kStore], "it waits");
    r.wait = false;
    r.run(2'000);
    expect(!r.m->busy() && r.m->reply().how == How::Done, "then it goes on: " + r.m->reply().text);
    r.wait = true;
    (void)r.m->remove(Who::Jason, {id_of(kVestP)});
    r.run(3'000);
    expect(r.m->busy() && r.place(id_of(kVestP)) >= 0, "removing waits too");
    r.wait = false;
    r.run(2'000);
    expect(!r.m->busy() && r.outside() == before, "and then it is out");
    r.clean("waiting");
}

// The player loads a save while Ace is at it: nothing is half done any more, and no later start may claim that the game ended in the middle
void note()
{
    int times = 0;
    for (int at = 0; at < 4'000; at += at < 60 ? 3 : 17) {
        Rig r;
        const Saved s = r.g.save();
        int step = 0; bool hit = false;
        r.g.watch = [&](K, uint64_t) { if (step++ == at && !hit) { hit = true; r.g.start_save(); } };
        (void)r.m->make(Who::Jason, {kPantsP, kNavy});
        r.step();
        r.g.watch = nullptr;
        if (!hit) break;
        if (!r.m->busy()) continue;
        ++times;
        r.g.load(s, false); r.run(12'000);
        const std::string w = "a load at step " + std::to_string(at) + ": ";
        expect(!r.m->busy() && r.m->reply().how == How::Failed, w + "it has ended");
        for (int i = 0; i < 2; ++i) { r.start(); r.run(1'000); expect(r.m->note().empty(), w + "note at start " + std::to_string(i + 1) + ": " + r.m->note()); }
    }
    expect(times > 10, "loads in the middle: " + std::to_string(times));
    // and when it is true, it is said once
    Rig r;
    (void)r.m->make(Who::Jason, {kPantsP, kNavy});
    const auto running = [&] { std::string all; std::ifstream f(r.folder / "t-made.txt"); std::getline(f, all, '\0'); return all.find("running") != std::string::npos; };
    bool hit = false;
    r.g.watch = [&](K, uint64_t) { if (!hit && running()) { hit = true; r.g.start_save(); } };
    r.step();
    r.g.watch = nullptr;
    expect(r.m->busy() && running(), "in the middle");
    r.start(); r.run(1'000);
    expect(r.m->note() == "The game ended while Ace was making a new piece.", "said at the next start: " + r.m->note());
    r.start(); r.run(1'000);
    expect(r.m->note().empty(), "and not again: " + r.m->note());
}
// A save begins in the middle, and then the player drives or plays the other one for two minutes. Everything there is whole: no reason for an alarm
void away()
{
    for (const bool switches : {false, true}) {
        int times = 0, left = 0;
        for (int at = 0; at < 6'000; at += 5) {
            Rig r;
            const std::string before = r.outside();
            int step = 0; bool hit = false;
            r.g.watch = [&](K, uint64_t) { if (step++ == at && !hit) { hit = true; r.g.start_save(); } };
            (void)r.m->make(Who::Jason, {kPantsP, kNavy});
            r.step();
            r.g.watch = nullptr;
            if (!hit) break;
            if (!r.m->busy()) continue;
            ++times;
            if (switches) r.g.who = Who::Lucia; else r.g.vehicle = true;
            r.run(140'000);
            const std::string w = std::string(switches ? "switched" : "car") + ", step " + std::to_string(at) + ": " + r.m->reply().text;
            const int p = r.place(id_of(kPantsP));
            expect(r.m->dont_save().empty() && r.m->reply().text.find("Don't save") == std::string::npos && !r.m->busy(), w + r.tail());
            expect(p < 0 || (r.g.place(Who::Jason, p) == r.should_be(kPantsP) && r.g.listed(id_of(kPantsP)) == r.should_be(kPantsP)), w + ": whole");
            expect((p >= 0) == (r.m->reply().text.find("One new piece is still in a storage place") != std::string::npos), w + ": says what is there");
            left += p >= 0;
            r.g.who = Who::Jason; r.g.vehicle = false; r.run(5'000);
            if (p >= 0) expect(r.remove(r.m->unused(Who::Jason)).how == How::Done, w + ": can be emptied: " + r.m->reply().text);
            expect(r.outside() == before, w + ": as before" + r.tail());
        }
        expect(times > 50 && left > 10, "saves in the middle: " + std::to_string(times) + ", with a whole piece left: " + std::to_string(left));
        std::cout << "note " << (switches ? "switched" : "car") << ": " << times << " saves in the middle, " << left << " times a whole piece stays, no alarm\n";
    }
}
// What the player is told has to be so
void words()
{
    {   // its own place has the number, and something else inside
        Rig r; Def d = r.g.files.at(kCross); d.id = id_of(kVestP);
        r.g.quiet_let_go = true; r.g.set_place(Who::Jason, 9, d); r.g.mistakes.clear();
        const std::string b = r.outside();
        const Count n = r.m->count(Who::Jason, {kVestP});
        const Reply a = r.make({kVestP});
        expect(!n.ok && n.lines[0].stored && n.text == "What is stored under the number of this new piece is something else, or not whole. Pick another pattern or color.", "count: " + n.text);
        expect(a.how == How::Failed && a.text == n.text + " Nothing was changed." && r.outside() == b, "make: " + a.text);
    }
    {   // a piece of the game with the same number that no list of Ace knows is there first: another one, so no
        Rig r; Def real = r.g.files.at(kCross); real.id = id_of(kVestP);
        const uint64_t at = r.g.mem.take(0x58); r.g.mem.write(at, real); r.g.game_add(at);
        const std::string b = r.outside();
        const Reply a = r.make({kVestP});
        expect(a.how == How::Failed && r.outside() == b && r.g.listed(id_of(kVestP)) == real, "the game has it already: " + a.text);
    }
    {   // it comes later: Ace's stays under that number, as README.md says
        Rig r; expect(r.make({kVestP}).how == How::Done, "made");
        Def real = r.g.files.at(kCross); real.id = id_of(kVestP);
        const uint64_t at = r.g.mem.take(0x58); r.g.mem.write(at, real); r.g.game_add(at);
        expect(r.g.listed(id_of(kVestP)) == r.should_be(kVestP), "the list keeps the first one");
    }
    {   // not worn, only unreadable
        Rig r; expect(r.make({kVestP}).how == How::Done, "made");
        const auto body = r.g.body();
        r.g.body().clear();
        const Reply a = r.remove({id_of(kVestP)});
        expect(a.how == How::Failed && a.text == "Ace can't read what Jason wears right now. Try again." && r.place(id_of(kVestP)) >= 0, "clothes can't be read: " + a.text);
        r.g.body() = body;
        expect(r.remove({id_of(kVestP)}).how == How::Done, "a moment later: " + r.m->reply().text);
        expect(r.remove({id_of(kVestP)}).text == "It is in no storage place.", "and again: " + r.m->reply().text);
        r.clean("unreadable");
    }
}

void file()
{
    Rig r;
    expect(r.make({kVestP, kNavy}).how == How::Done, "made");
    std::string all; { std::ifstream f(r.folder / "t-made.txt"); std::getline(f, all, '\0'); }
    expect(all.find("piece " + hex(id_of(kVestP)) + " 858eaa22 f5dc2c7d 00000000 0 0 0 00000000 0") != std::string::npos && all.find("running") == std::string::npos, "the file: " + all);
    expect(all.starts_with("What Ace has made. Keep this file and its copy: Undo needs them.\n"), "it does not say that it may be deleted: " + all.substr(0, 80));
    std::string copy; { std::ifstream f(r.folder / "t-made-copy.txt"); std::getline(f, copy, '\0'); }
    expect(copy == all, "the copy has the same");
    // one of the two is damaged or gone: the other one knows everything, and both are whole again
    for (const char* one : {"t-made.txt", "t-made-copy.txt"}) for (const bool gone : {false, true}) {
        r.m.reset();
        if (gone) fs::remove(r.folder / one); else std::ofstream(r.folder / one) << "piece " << hex(id_of(kVestP)) << " 858e";
        r.start();
        std::string now; { std::ifstream f(r.folder / one); std::getline(f, now, '\0'); }
        expect(r.m->choice_of(id_of(kVestP)) && r.m->choice_of(id_of(kNavy)) && now == all, std::string(one) + (gone ? " gone" : " damaged") + ": nothing is lost: " + now);
        r.run(1'000);
    }
    // the file can't be written: then nothing is taken out, or Undo could not bring it back
    fs::create_directories(r.folder / "t-made.new" / "full");
    const std::string with = r.outside();
    const Reply no = r.remove({id_of(kVestP)});
    expect(no.how == How::Failed && no.text == "Ace can't write its file, and without it Undo could not bring this back. Nothing was changed." && r.outside() == with, "no file, no emptying: " + no.text);
    fs::remove_all(r.folder / "t-made.new");
    for (const char* name : {"t-made.txt", "t-made-copy.txt"}) { std::ofstream f(r.folder / name); f << "piece " << hex(id_of(kVestP)) << " 858eaa23 f5dc2c7d 00000000 0 0 0 00000000 0\npiece\npiece zz\n\x01\x02\nrunning 62b943a5\n" << "piece " << hex(id_of(kNavy)) << " 3eb23070 00000000 3b8b3457 175 16 175 1bd029b3 0\n"; }
    r.start(); r.run(3'000);
    expect(!r.m->stand_in(id_of(kVestP)) && r.m->stand_in(id_of(kNavy)) == kPlainGloves && !r.m->note().empty(), "a damaged line is left out, the others count");
    expect(r.m->made(Who::Jason).size() == 2 && r.m->stand_in(id_of(kVestP)) == kOlive, "and what is stored is found out again");
    // a piece somebody else has made is none of ours
    Def d = r.g.place(Who::Jason, 6); d.id = 0x13572468;
    r.g.set_place(Who::Jason, 11, d);
    expect(r.m->made(Who::Jason).size() == 2 && r.remove({0x13572468}).text.find("Ace didn't make") != std::string::npos && r.place(0x13572468) == 11, "another tool's piece stays: " + r.m->reply().text);
    r.clean("file");
}

// ---- eyes ----
constexpr uint32_t kDancer = 0xb70bb068, kMandy = 0x9342c964, kLuciasOwn = 0x9b098d4e, kJasonsOwn = 0x90355d25, kAndres = 0x99572eec, kBush = 0x59843a41;
constexpr uint64_t kBlue = 0xf4840ef42714d070;
uint64_t iris_in(World& g, uint32_t id) { for (auto& v : g.seen(id).vers) if (v.id == kEyesBase) return v.tex_a; return 0; }
Setup eyes_of(Who w, std::vector<Choice> all) { return {.who = w, .whole = true, .also = [all](World& g) { g.real_eyes(true); for (auto& c : all) g.may_make(makes_of(c)); }}; }
Choice other_iris(uint32_t of, uint64_t picture) { return {.original = of, .picture = picture}; }

void eyes()
{
    // every pair of the real data, one new iris each, and what stands in the place against the pretend game's own rule
    for (const Who w : kBoth) for (const Def& d : kRealEyes) {
        const bool his = std::any_of(d.vers.begin(), d.vers.end(), [](const Ver& v) { return v.id == 0x6fa34840; }) || [&] { World g; g.real_eyes(true); const Def s = g.seen(d.id); return s.vers.size() == 4; }();
        if (his != (w == Who::Jason)) continue;
        uint64_t now = 0;
        { World g; g.real_eyes(true); now = iris_in(g, d.id); }
        const Choice c = other_iris(d.id, now == kBlue ? kIrises[0].picture : kBlue), same = other_iris(d.id, now);
        Rig r(eyes_of(w, {c}));
        const std::string t = of(w) + " " + hex(d.id), before = r.outside(), originals = r.originals();
        expect(now && iris(now) && r.m->picture_of(d.id) == now, t + ": the iris is read out of the game: " + hex(r.m->picture_of(d.id), 16));
        const Reply no = r.make({same});
        expect(no.how == How::Failed && no.text.starts_with(kSameEyes) && r.outside() == before, t + ": the iris it has: " + no.text);
        const Reply a = r.make({c});
        const uint32_t id = id_of(c);
        const int p = r.place(id);
        expect(a.how == How::Done && p >= 0, t + ": " + a.text + r.tail());
        if (p < 0) { r.clean(t); continue; }
        const Def is = r.g.place(w, p), was = r.g.seen(d.id);
        expect(is == r.full(c) && r.g.listed(id) == r.full(c) && is.category == kEyes, t + ": whole, as the pretend game puts it together");
        // by hand too: the same versions, each with the new iris and nothing else that is new
        bool good = is.vers.size() == was.vers.size() && is.vers.size() == (his ? 4u : 2u) && is.palette == r.full(c).palette;
        for (auto& v : was.vers) { const auto x = std::find_if(is.vers.begin(), is.vers.end(), [&](const Ver& y) { return y.id == v.id; });
            good = good && x != is.vers.end() && x->tex_a == c.picture && x->shape == v.shape && x->tex_b == v.tex_b && x->material == v.material && x->layer == v.layer && x->tags == v.tags && x->masks == v.masks; }
        expect(good, t + ": only the iris is another one, in every version");
        expect(r.m->picture_of(id) == c.picture && r.m->stand_in(id) == d.id && Maker::made_eyes(r.m.get(), id) && !Maker::made_eyes(r.m.get(), d.id), t + ": Ace knows it as eyes");
        expect(r.originals() == originals && !r.g.memory_writes, t + ": no piece of the game is changed");
        expect(r.make({c}).text == "It is stored already.", t + ": again: " + r.m->reply().text);
        expect(r.remove({id}).how == How::Done && r.outside() == before, t + ": out again" + r.tail());
        r.clean(t);
    }
}

void eyes_all() // all 14 on one pair, from the original each time
{
    std::vector<Choice> all;
    for (const Iris& i : kIrises) all.push_back(other_iris(kDancer, i.picture));
    Rig r(eyes_of(Who::Lucia, all));
    const std::string before = r.outside();
    const uint64_t own = iris_in(r.g, kDancer);
    int made = 0;
    for (const Choice& c : all) {
        const Reply a = r.make({c});
        if (c.picture == own) { expect(a.text.starts_with(kSameEyes), "its own: " + a.text); continue; }
        expect(a.how == How::Done && r.place(id_of(c)) >= 0 && r.g.place(Who::Lucia, r.place(id_of(c))) == r.full(c), hex(c.picture, 16) + ": " + a.text + r.tail());
        expect(r.remove({id_of(c)}).how == How::Done && r.outside() == before, hex(c.picture, 16) + ": out");
        ++made;
    }
    expect(made == static_cast<int>(std::size(kIrises)) - 1, "all but its own");
    r.clean("all of them");
}

void eyes_refused()
{
    const Choice c = other_iris(kDancer, kBlue);
    const auto one = [&](const std::string& what, const std::string& says, const Choice& wanted, Setup s) {
        Rig r(std::move(s));
        const std::string before = r.outside();
        const Reply a = r.make({wanted});
        expect(a.how == How::Failed && a.text.find(says) != std::string::npos, what + ": says " + a.text + r.tail());
        expect(r.outside() == before && !r.g.memory_writes && !r.g.adds, what + ": nothing was touched");
        r.clean(what);
    };
    Setup part = eyes_of(Who::Lucia, {c}); part.whole = false;
    one("without whole copies", "Another eye color needs \"complete_clothes = on\" in the file ace.ini.", c, part);
    Choice both = c; both.pattern = kPurple;
    one("a pattern too", "Eyes only take another eye color.", both, eyes_of(Who::Lucia, {c}));
    Setup bare = eyes_of(Who::Lucia, {c});
    bare.also = [also = bare.also](World& g) { also(g); for (uint32_t k = kDancer; k; k = g.files.at(k).link) for (auto& v : g.files.at(k).vers) v.tex_a = 0; };
    one("no picture at all", "Ace can't read the color of these eyes.", c, bare);
}

void eyes_restart() // a save and a new start, with the file and without it
{
    for (const auto& [w, kit] : {std::pair{Who::Lucia, kDancer}, {Who::Lucia, kMandy}, {Who::Lucia, kLuciasOwn}, {Who::Jason, kJasonsOwn}, {Who::Jason, kAndres}, {Who::Jason, kBush}}) for (const bool book : {true, false}) {
        const Choice c = other_iris(kit, [&] { World g; g.real_eyes(true); return iris_in(g, kit) == kBlue ? kIrises[0].picture : kBlue; }());
        Rig r(eyes_of(w, {c}));
        const std::string t = of(w) + " " + hex(kit) + (book ? "" : " without the file");
        expect(r.make({c}).how == How::Done, t + ": made" + r.tail());
        r.g.start_save(); r.run(1'000);
        const Saved save = r.g.made_saves.back();
        for (const int times : {1, 2, 3}) {
            if (!book) for (const char* f : {"t-made.txt", "t-made-copy.txt"}) fs::remove(r.folder / f);
            r.load(save, times != 2);
            const auto made = r.m->made(w);
            expect(made.size() == 1 && made[0].whole && made[0].id == id_of(c) && made[0].choice.picture == c.picture && made[0].choice.original == kit && !made[0].choice.pattern, t + ": known again" + (made.empty() ? "" : made[0].trouble) + r.tail());
            expect(r.m->picture_of(id_of(c)) == c.picture && r.m->stand_in(id_of(c)) == kit && Maker::made_eyes(r.m.get(), id_of(c)), t + ": as eyes");
            const Def d = r.g.place(w, r.place(id_of(c)));
            expect(std::all_of(d.vers.begin(), d.vers.end(), [&](const Ver& v) { return v.tex_a == c.picture && v.tex_b && (v.shape || v.id == 0x337b1e77 /* the game itself has no eyeball there */); }) && !d.link && d.vers.size() == (w == Who::Jason ? 4u : 2u), t + ": the save has every version");
            expect(r.make({c}).text == "It is stored already.", t + ": " + r.m->reply().text);
        }
        expect(r.remove({id_of(c)}).how == How::Done && r.make({c}).how == How::Done, t + ": and made again: " + r.m->reply().text + r.tail());
        r.clean(t);
    }
}

void eyes_file()
{
    const Choice c = other_iris(kDancer, kBlue);
    Setup s = eyes_of(Who::Lucia, {c});
    Rig r(s);
    expect(r.make({kVestP}).how == How::Done && r.make({c}).how == How::Done, "made" + r.tail());
    const auto text = [&] { std::string all; std::ifstream f(r.folder / "t-made.txt"); std::getline(f, all, '\0'); return all; };
    const std::string all = text(), vest = "piece " + hex(id_of(kVestP)) + " 858eaa22 f5dc2c7d 00000000 0 0 0 00000000 0", line = "piece " + hex(id_of(c)) + " b70bb068 00000000 00000000 0 0 0 00000000 0 f4840ef42714d070";
    expect(all.find(vest + "\n") != std::string::npos, "clothes stay as an older Ace writes them: " + all);
    expect(all.find(line + "\n") != std::string::npos, "eyes say their iris: " + all);
    // what an older Ace reads of that line: no pattern, no palette. Its number is 0, and it leaves the line out
    expect(!id_of({kDancer}), "an older Ace leaves it out");
    const auto with = [&](const std::string& lines) { r.m.reset(); for (const char* f : {"t-made.txt", "t-made-copy.txt"}) std::ofstream(r.folder / f) << lines; r.start(); };
    with(vest + "\n" + line + "\n");
    expect(r.m->choice_of(id_of(kVestP)) && r.m->choice_of(id_of(c)) && r.m->choice_of(id_of(c))->picture == kBlue, "both are read");
    with(vest + "\r\n" + line + "\r\n");
    expect(r.m->choice_of(id_of(kVestP)) && r.m->choice_of(id_of(c)), "also with the line ends of Windows");
    with(line + "\n" + vest);
    expect(r.m->choice_of(id_of(kVestP)) && r.m->choice_of(id_of(c)), "also without a last line end");
    with(vest + " \n" + line.substr(0, line.size() - 1) + "1\n");
    expect(r.m->choice_of(id_of(kVestP)) && !r.m->choice_of(id_of(c)), "a wrong iris is left out");
    with(vest + " f4840ef42714d070\n" + line.substr(0, line.size() - 17) + "\n");
    expect(!r.m->choice_of(id_of(kVestP)) && !r.m->choice_of(id_of(c)), "an iris on clothes, and eyes without one, are left out");
    r.run(3'000);
    expect(r.m->made(Who::Lucia).size() == 2 && r.m->stand_in(id_of(c)) == kDancer, "and what is stored is found out again");
    r.clean("file");
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    root = argv[1];
    fs::create_directories(root);
    check::Parts parts{{"ids", ids}, {"straight", [] { straight(false); }}, {"straight-whole", [] { straight(true); }}, {"several", [] { several(false); }}, {"several-whole", [] { several(true); }},
        {"both", [] { both_characters(false); }}, {"both-whole", [] { both_characters(true); }}, {"full", full}, {"refusals", refusals}, {"taken", taken}, {"saves", [] { saves(false); }}, {"saves-whole", [] { saves(true); }},
        {"stops", stops}, {"add-step", add_step}, {"wrong-copies", wrong_copies}, {"restart", restart}, {"loading", loading}, {"meddling", meddling}, {"file", file}, {"note", note}, {"away", away}, {"words", words}, {"in-use", in_use}, {"waiting", waiting},
        {"eyes", eyes}, {"eyes-all", eyes_all}, {"eyes-refused", eyes_refused}, {"eyes-restart", eyes_restart}, {"eyes-file", eyes_file}};
    for (const auto& [name, kind] : {std::pair{"native", K::Native}, {"read", K::Read}, {"write", K::Write}, {"lookup", K::Lookup}}) for (const bool whole : {false, true}) for (int how = 0; how < 4; ++how) {
        const bool forever = how & 1, silent = how & 2;
        if ((silent && kind != K::Native && kind != K::Write) || (whole && kind == K::Write)) continue;
        parts.push_back({std::string("fail-") + name + (whole ? "-whole" : "") + (forever ? "-forever" : "") + (silent ? "-silent" : ""), [=] { failures(kind, forever, silent, whole); }});
    }
    if (argc > 2 && std::string(argv[2]) == "list") { for (auto& p : parts) std::cout << p.first << "\n"; return 0; }
    return check::run(parts, argc > 2 ? argv[2] : "");
}
