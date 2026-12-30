// Every piece of the pages Body and Other, body hair, and the colours of brows, beards and body hair: on, saved and loaded twice, off, undo.
#include "rig.hpp"

namespace {
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
std::map<std::string, std::map<std::string, int>> outcome; // "lucia|Eyes" -> what became of the pieces

bool of_these(const ace::items::Item& i)
{
    return i.tab == ace::items::Tab::body || i.tab == ace::items::Tab::other || i.kind_name == "Body hair" || i.kind_name == "Beard and brow colors" || i.name.find("Phone Case") != std::string_view::npos;
}
uint32_t layer_of(const Pick& p, uint32_t k) { return p.entry.kit == k ? p.entry.slot : table.layer(k).id; }

// What putting `p` on may change, and nothing else: in each outfit at most the one piece of the same layer goes, and the new one comes
void only_this(Rig& r, Who w, const State& before, const State& after, const Pick& p, const std::string& what)
{
    const uint32_t k = p.entry.kit;
    const bool look = p.entry.part != Part::WornLayer;
    for (const Record& b : before.records) {
        const Record* a = after.find(b.slot);
        if (!a) { r.expect(false, what + ": an outfit is gone"); continue; }
        const bool a_look = std::any_of(b.kits.begin(), b.kits.end(), [&](Kit x) { return table.is_head(w, x.id); });
        if (!a_look && b.slot != kWornRecord) { r.expect(same_set(a->kits, b.kits), what + ": an outfit that is not worn changed"); continue; }
        int gone = 0, fresh = 0;
        for (Kit x : b.kits) if (std::none_of(a->kits.begin(), a->kits.end(), [&](Kit y) { return y.id == x.id && y.state == x.state; })) {
            ++gone;
            r.expect(x.id == k || (p.entry.slot && layer_of(p, x.id) == p.entry.slot), what + ": also took away " + r.s->name(w, x.id) + " " + kit_word(w, x.id));
        }
        for (Kit y : a->kits) if (std::none_of(b.kits.begin(), b.kits.end(), [&](Kit x) { return y.id == x.id && y.state == x.state; })) { ++fresh; r.expect(y.id == k && y.state == p.version, what + ": something else came: " + kit_word(w, y.id)); }
        r.expect(gone <= 1 && fresh <= 1, what + ": one for one");
        if (a_look && look) r.expect(has(a->kits, k), what + ": in every outfit with the face");
        if (p.entry.slot) r.expect(std::count_if(a->kits.begin(), a->kits.end(), [&](Kit x) { return layer_of(p, x.id) == p.entry.slot; }) <= 1, what + ": one piece of a layer");
        if (a_look) for (const uint32_t whole : {0x378ad10cu, 0xea24b45eu}) // the face stays whole
            r.expect(std::count_if(a->kits.begin(), a->kits.end(), [&](Kit x) { return table.layer(x.id).id == whole; }) == std::count_if(b.kits.begin(), b.kits.end(), [&](Kit x) { return table.layer(x.id).id == whole; }), what + ": a head and eyes, as before");
    }
}
// The category the running game would give for a piece the lists have none for. Which one it really is, only the real game can say
uint32_t made_up_layer(Who w, std::string_view kind)
{
    if (kind == "Beard and brow colors") return w == Who::Lucia ? 0xbc5d1108 : 0x435c1aa9;
    if (kind == "Fingernails") return 0xb7f3eca1;
    if (kind == "Toenails") return 0xc9469a2b;
    if (kind == "Make-up") return 0xd45cc3ce;
    if (kind == "Skin details") return 0x0afc53c1;
    if (kind == "Piercings and earrings") return 0x1b2ae76c;
    if (kind == "Grills") return 0xb1b19590;
    return kind == "Unsorted" ? 0x8821ab7c : 0xcb9390d3;
}
bool worn_piece(Rig& r, Who w, uint32_t k) // the Wearing tab has it, and it can come off there
{
    r.run(1'300);
    for (const Piece& p : r.s->wearing(w).pieces) if (p.kit.id == k) { r.expect(p.off, "it can come off: " + p.why); return true; }
    return false;
}

void one(Rig& r, Who w, const ace::items::Item& it, std::string& end)
{
    const uint32_t k = it.id;
    char id[16]; std::snprintf(id, sizeof id, "%08x ", k);
    const std::string what = id + std::string(it.kind_name);
    Pick p = r.s->pick(w, k);
    if (p.person) { end = "on, as a person's face"; } else end = "on";
    if (p.ok() && !p.person && it.access > ace::items::Access::can_ask) end = "only while the game has it loaded: Ace knows no way to load it";
    const Can can = r.s->can_go_on(w, k);
    if (!p.ok() && p.never) { end = "refused: " + p.problem; r.expect(!can.now && !can.why.empty(), what + ": the short question refuses it too"); return; }
    const bool unknown = !table.layer(k).id && it.kind_name != "Heads";
    if (!p.ok() && !unknown) { end = "refused: " + p.problem; r.expect(!can.now && can.why == p.problem, what + ": the short question says the same: " + can.why); r.expect(r.s->put_on(w, p).how == How::Failed, what + ": refused"); return; }
    if (!p.ok() || unknown) { // the running game has to say where it goes
        if (it.kind_name == "Car parts" || p.problem.find("the phone") != std::string::npos) { end = "refused: " + p.problem; return; }
        r.expect(!can.now, what + ": not before the game has it");
        r.expect(r.s->put_on(w, p).how == How::Failed, what + ": and refused till then");
        if (!it.loaded) { end = "refused: nothing is known of it, not even how to load it"; return; }
        end = "on, once the running game has said where it goes";
        for (const uint32_t never : {0u, 0xc8bc4e01u, 0x378ad10cu, 0x864b03aeu, 0x12345678u}) { // none, bare body, a head, a haircut, one Ace doesn't know
            Def d = from_files(k, Kin::Whole); d.category = never;
            r.g.odd_defs[k] = d; r.g.pinned.insert(k);
            const Pick bad = r.s->pick(w, k);
            r.expect(!bad.ok() && r.s->put_on(w, bad).how == How::Failed, what + ": never as a head, bare body or something unknown");
        }
        r.g.odd_defs[k].category = made_up_layer(w, it.kind_name);
        r.run(2'200);
        p = r.s->pick(w, k);
        r.expect(p.ok() && !p.ask_game && p.entry.slot == made_up_layer(w, it.kind_name), what + ": the game has said it: " + p.problem);
        if (!p.ok()) return;
    }
    if (table.is_own(w, k)) { end = "own piece, on already or part of the own look"; if (has(r.g.body(), k)) return; }
    if (!p.person) { r.g.pinned.insert(k); r.carry(); }
    const State before = r.now();
    const KitList body = r.g.body();
    if (!can.now) { r.run(2'200); }
    const Can again = r.s->can_go_on(w, k);
    const Reply start = r.s->put_on(w, p);
    if (start.how != How::Working) { end = "refused: " + start.text; r.expect(!again.now, what + ": the short question said yes, and it is refused: " + start.text); r.g.pinned.erase(k); return; }
    if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
    if (r.s->reply().how != How::Done) {
        end = "failed: " + r.s->reply().text;
        r.expect(alike(r.now(), before), what + ": it failed and changed something:" + differs(r.now(), before));
        r.g.pinned.erase(k);
        r.run(500);
        return;
    }
    r.expect(again.now || again.on, what + ": the short question said no, and it goes on: " + again.why);
    r.rules(what);
    const State on = r.now();
    r.expect(r.shows(k), what + ": it shows");
    if (const int place = Rig::game_place(k); place >= 0) { // the game keeps it itself: no outfit, no storage place, and off after a load
        State want = before; want.places[place] = k;
        r.alike_now(want, what + ": only in the game's own place");
        const Can now = r.s->can_go_on(w, k);
        r.expect(now.on && now.again, what + ": the short question knows that it is on, and what a load does");
        r.save();
        for (int i = 0; i < 2; ++i) { r.load(r.g.last_save, true); r.alike_now(want, what + ": after load " + std::to_string(i + 1)); r.expect(!r.shows(k), what + ": off after a load"); r.save(); }
        r.does(r.s->put_on(w, p), what + ": on again"); r.alike_now(want, what + ": the same place"); r.expect(r.shows(k), what + ": it shows again");
        r.does(r.s->undo(w), what + ": undo of that"); r.does(r.s->undo(w), what + ": undo");
        r.expect(same_set(r.g.body(), body), what + ": off");
        for (const Record& b : before.records) r.expect(same_set(r.now().find(b.slot)->kits, b.kits), what + ": the outfits are as before");
        r.rules(what);
        r.g.chars[static_cast<int>(w)].places[place] = before.places[place]; r.g.sync_places(); // as the player would do in the items menu
        r.g.pinned.erase(k); r.g.odd_defs.erase(k);
        end = "on, kept by the game in its own place";
        return;
    }
    if (!p.person) only_this(r, w, before, on, p, what);
    r.expect(worn_piece(r, w, k), what + ": the Wearing tab has it");
    r.expect(r.s->can_go_on(w, k).on, what + ": the short question knows that it is on");
    r.save();
    for (int i = 0; i < 2; ++i) { r.load(r.g.last_save, true); r.alike_now(on, what + ": after load " + std::to_string(i + 1)); r.expect(r.shows(k), what + ": it shows after a load"); r.save(); }
    r.s->remove(w, {k});
    if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
    r.expect(r.s->reply().how == How::Done, what + ": comes off: " + r.s->reply().text);
    r.expect(!r.shows(k), what + ": it is off");
    const State off = r.now(); // the storage place may stay in use: a piece Ace can't load again is kept there for Undo
    if (!p.person) for (const Record& b : before.records) { const Record* a = off.find(b.slot); r.expect(a && same_set(a->kits, b.kits), what + ": off gives back what was there:" + differs(off, before)); }
    r.does(r.s->undo(w), what + ": undo of taking it off"); r.alike_now(on, what + ": on again");
    r.does(r.s->undo(w), what + ": undo"); r.alike_now(before, what + ": the look from before");
    r.expect(same_set(r.g.body(), body), what + ": and on the character");
    r.rules(what);
    r.g.pinned.erase(k);
    r.g.odd_defs.erase(k);
}
}

void kinds(Who w, int part, int parts, const std::function<void(World&)>& start)
{
    const std::string n = std::string("kinds-") + called(w) + "-" + std::to_string(part);
    std::unique_ptr<Rig> r;
    int number = 0, turn = 0, bad = 0;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        if (!of_these(it) || turn++ % parts != part) continue;
        if (!r || r->failed) { if (r && ++bad > 8) return; r.reset(); r = std::make_unique<Rig>(n + "-" + std::to_string(number++), [&](World& g) { start(g); g.real_pieces(); }); for (int c = 0; c < 2; ++c) for (auto& x : r->g.state(static_cast<Who>(c)).records) for (Kit y : x.kits) if (const auto at = items_index.find(y.id); at >= 0 && items_index.at(static_cast<uint32_t>(at)).loaded) r->g.pinned.insert(y.id); r->settle(); }
        std::string end;
        one(*r, w, it, end);
        std::lock_guard l(out);
        ++outcome[std::string(called(w)) + "|" + std::string(it.kind_name)][r->failed ? "TEST FAILED" : end];
    }
    if (r) r->nothing_left("kinds");
}
// Several kinds on together, taken off in another order, with loads in between: at the end nothing is left of them
void kinds_mixed(Who w, unsigned seed, const std::function<void(World&)>& start)
{
    std::mt19937 dice(seed);
    static const std::vector<uint32_t> all = [] { std::vector<uint32_t> l; for (uint32_t i = 0; i < items_index.size(); ++i) if (const auto it = items_index.at(i); of_these(it) && it.loaded && !it.animal && it.kind_name != "Heads" && Rig::game_place(it.id) < 0) l.push_back(it.id); /* hats: a load takes them off, hats_test.cpp */ return l; }();
    std::map<std::string_view, std::vector<uint32_t>> by;
    for (const uint32_t k : all) by[items_index.at(static_cast<uint32_t>(items_index.find(k))).kind_name].push_back(k);
    Rig r(std::string("kindmix-") + called(w) + std::to_string(seed), [&](World& g) { start(g); g.real_pieces(); });
    for (auto& x : r.now().records) for (Kit y : x.kits) if (items_index.find(y.id) >= 0) r.g.pinned.insert(y.id);
    r.settle();
    const State first = r.now();
    std::vector<uint32_t> on;
    std::vector<State> before;
    for (int n = 0; n < 40 && on.size() < 9; ++n) {
        auto kind = by.begin(); std::advance(kind, dice() % by.size());
        const uint32_t k = kind->second[dice() % kind->second.size()];
        r.g.pinned.insert(k);
        const Pick p = r.s->pick(w, k);
        if (!p.ok() || p.ask_game || table.is_own(w, k) || has(r.g.body(), k)) continue;
        const State was = r.now();
        const Reply a = r.s->put_on(w, p);
        if (a.how != How::Working) continue;
        if (r.finish() == How::Asking) { r.s->answer(false); r.finish(); r.alike_now(was, "asked, and the answer was no"); continue; }
        if (r.s->reply().how != How::Done) { r.alike_now(was, "not done: " + r.s->reply().text); continue; }
        r.rules("mixed");
        const uint32_t layer = p.entry.slot;
        std::erase_if(on, [&](uint32_t x) { const bool gone = !r.shows(x); r.expect(!gone || (layer && table.layer(x).id == layer) || !layer, "only the same layer gives way"); return gone; });
        on.push_back(k);
        before.push_back(was);
        if (dice() % 4 == 0) { r.save(); const State s = r.now(); r.load(r.g.last_save, true); r.alike_now(s, "mixed: after a load"); }
        for (const uint32_t x : on) r.expect(r.shows(x), "mixed: all are still on");
    }
    r.expect(on.size() > 3, "several are on");
    if (seed % 2) for (std::size_t i = before.size(); i-- > 0;) { r.does(r.s->undo(w), "mixed: undo"); r.alike_now(before[i], "mixed: undo gives the step before"); if (r.failed) return; }
    else {
        std::shuffle(on.begin(), on.end(), dice);
        for (const uint32_t k : on) { (void)r.s->remove(w, {k}); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); } r.expect(r.s->reply().how == How::Done && !r.shows(k), "mixed: off: " + r.s->reply().text); if (r.failed) return; }
        const State end = r.now();
        for (const Record& b : first.records) r.expect(same_set(end.find(b.slot)->kits, b.kits), "mixed: nothing is left of them:" + differs(end, first));
    }
    r.nothing_left("mixed");
}
// No storage place free, piercings side by side, and what a page of cards costs
void kinds_more(Who w, const std::function<void(World&)>& start)
{
    const uint32_t eyes = w == Who::Lucia ? 0x56fa904d : 0x75cdc97b, ring = 0x01c26b79, bar = 0x1a212810;
    { // eyes only where they surely stay
        Rig r(std::string("kinds-full-") + called(w), [&](World& g) { start(g); uint32_t n = 0x70000001; for (int i = 2; i < 22; ++i) if (uint32_t& p = g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(i)]; !p) p = n += 0x10001; g.pinned.insert(ring); });
        r.settle();
        uint32_t other = 0;
        for (uint32_t i = 0; i < items_index.size() && !other; ++i) if (const auto it = items_index.at(i); it.kind_name == "Eyes" && it.loaded && !table.is_own(w, it.id) && r.s->pick(w, it.id).ok()) other = it.id;
        r.g.pinned.insert(other); r.g.pinned.insert(eyes);
        const State was = r.now();
        const Can c = r.s->can_go_on(w, other);
        r.expect(!c.now && c.why.find("storage place") != std::string::npos, "no place for eyes: the short question says so: " + c.why);
        (void)r.s->put_on(w, r.s->pick(w, other)); r.finish();
        r.expect(r.s->reply().how == How::Failed, "eyes without a place are refused, not asked about: " + r.s->reply().text);
        r.alike_now(was, "nothing was changed");
        r.nothing_left("full");
    }
    { // two shop piercings together, and the same one in another metal instead of it
        Rig r(std::string("kinds-ring-") + called(w), [&](World& g) { start(g); for (const uint32_t k : {ring, bar, 0x514d4b1au}) g.pinned.insert(k); });
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, ring)), "a ring"); r.does(r.s->put_on(w, r.s->pick(w, bar)), "a bar");
        r.expect(r.shows(ring) && r.shows(bar), "both are on");
        if (const Pick gold = r.s->pick(w, 0x514d4b1a); gold.ok()) { r.does(r.s->put_on(w, gold), "the ring in gold"); r.expect(r.shows(0x514d4b1a) && !r.shows(ring) && r.shows(bar), "gold instead of silver"); }
        r.save(); const State on = r.now(); r.load(r.g.last_save, true); r.alike_now(on, "after a load");
        while (r.s->status().can_undo && !r.failed) r.does(r.s->undo(w), "undo");
        r.alike_now(first, "back to the first look");
        r.nothing_left("rings");
    }
    { // cards
        Rig r(std::string("kinds-cards-") + called(w), start);
        r.settle();
        std::vector<uint32_t> page;
        for (uint32_t i = 0; i < items_index.size() && page.size() < 4000; ++i) if (const auto it = items_index.at(i); of_these(it) && !it.animal) page.push_back(it.id);
        const auto ask = [&](std::size_t from, std::size_t n) { const auto t = std::chrono::steady_clock::now(); for (std::size_t i = from; i < from + n; ++i) (void)r.s->can_go_on(w, page[i % page.size()]); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); };
        double first = 0, again = 0;
        for (std::size_t p = 0; p + 50 <= page.size(); p += 50) { first = std::max(first, ask(p, 50)); r.run(66); again = std::max(again, ask(p, 50)); }
        const State was = r.now(); r.run(2'000); r.alike_now(was, "asking changes nothing"); r.expect(r.g.script_lists() <= 60, "asking leaves no lists: " + std::to_string(r.g.script_lists()));
        r.expect(first < 20 && again < 4, "cheap enough for a page of cards"); // before the lock: expect takes it too when it fails
        std::lock_guard l(out);
        std::cout << "a page of 50 cards, " << called(w) << ": the slowest first time " << first << " ms, after that " << again << " ms\n";
    }
}
void kinds_table()
{
    for (auto& [k, l] : outcome) for (auto& [t, c] : l) std::cout << "TABLE|" << k << "|" << t << "|" << c << "\n";
}
