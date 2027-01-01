// What stays and what Ace says about it: pieces that came through a restart, advice that works, tattoos that were on before and
// make-up when somebody's face, hair or body goes on, and what is written down about an Undo. Each part fails on the code from before
#include "rig.hpp"

namespace {
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
ace::items::Item item(uint32_t k) { const auto i = items_index.find(k); return i < 0 ? ace::items::Item{} : items_index.at(static_cast<uint32_t>(i)); }
bool in_outfit(const State& s, uint32_t k) { return std::any_of(s.records.begin(), s.records.end(), [&](auto& r) { return has(r.kits, k); }); }
void yes(Rig& r) { r.finish(); for (int i = 0; i < 4 && r.s->reply().how == How::Asking; ++i) { r.s->answer(true); r.finish(); } }
std::string all(const Reply& r) { std::string t = r.text; for (auto& l : r.lines) t += " / " + l; return t; }
bool puts(Rig& r, Who w, uint32_t k) { (void)r.s->put_on(w, r.s->pick(w, k)); yes(r); r.expect(r.s->reply().how == How::Done, "on: " + r.s->reply().text); return r.s->reply().how == How::Done; }
std::string saved(Rig& r) { const int n = r.s->status().news; r.save(); return r.s->status().news == n ? "(nothing)" : r.s->status().news_text; }
std::array<uint32_t, kPlaces>& places(Rig& r, Who w) { return r.g.chars[static_cast<int>(w)].places; }
void no_place_for(Rig& r, Who w, uint32_t k) { for (auto& p : places(r, w)) if (p == k) p = 0x74747474; r.g.sync_places(); r.run(1'000); }
void fill(Rig& r, Who w) { for (int i = 2; i < 22; ++i) if (auto& p = places(r, w)[static_cast<std::size_t>(i)]; !p) p = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u; r.g.sync_places(); r.run(1'000); }
int steps_on_disk(Rig& r, char is = 0) // how many steps are written down; is: only those in this state (session's Step::Is)
{
    int n = 0;
    std::error_code e;
    for (const auto& f : fs::directory_iterator(r.folder / "ace-history", e)) if (f.path().filename().string().ends_with("-step.txt")) {
        std::ifstream in(f.path());
        std::string line, word, id, parent, who, state;
        std::getline(in, line); in >> word >> id >> parent >> who >> state;
        n += !is || state == std::string(1, is);
    }
    return n;
}

// in shorts, and Lucia in a bra too: these are always loaded in the real game
void dressed(Who w, World& g)
{
    g.who = w;
    for (Who x : {Who::Lucia, Who::Jason}) for (uint32_t slot : ace::live::record_slots()) (void)g.record(x, slot);
    for (const uint32_t k : {0xf5434f36u, 0x39d4343au, 0x6afb626bu, 0x58dcfb15u}) g.pinned.insert(k);
    KitList& worn = g.record(w, kWornRecord), &body = g.bodies[static_cast<int>(w)];
    for (const uint32_t k : {0x58dcfb15u, 0x39d4343au}) if (k == 0x58dcfb15u || w == Who::Lucia) { worn.push_back({k}); body.push_back({k}); }
}
std::function<void(World&)> start(Who w) { return [w](World& g) { dressed(w, g); }; }

// ---- a piece nobody has tested, without a storage place ----------------------------------------------------------------------
// It came through a start of the game: then it needs none, and "Saved." comes. One that the load took out of the outfits, or out of one of
// them, and that is on again keeps its warning
void came_through(Who w, const Wardrobe& x)
{
    int tried[3]{}; // it stayed; gone, and put on again by hand; gone from one outfit, and Ace put it back
    for (const Person& p : people()) {
        const int how = static_cast<int>(std::min_element(std::begin(tried), std::end(tried)) - std::begin(tried));
        if (tried[how] >= 4) break;
        if (p.who != w || p.kind == PersonKind::Own || !p.model_key) continue;
        const KitList face = kits(p.face);
        if (std::none_of(face.begin(), face.end(), [&](Kit k) { return ace::hash::place_need(&items_index, table, w, k.id) == ace::hash::Need::Unknown; })) continue;
        Rig r(std::string("kept-through-") + called(w) + std::to_string(how) + std::to_string(tried[how]), start(w));
        r.settle();
        if (!r.s->offered(p)) continue;
        const State before = r.now();
        const auto become = [&] { (void)r.s->become(w, std::string(p.id), kFace | kHair); yes(r); return r.s->reply().how == How::Done; };
        if (!become()) continue;
        // the game has no copy of these, so they are on without a place
        const auto no_copy = [&] { for (const Kit k : face) if (ace::hash::place_need(&items_index, table, w, k.id) == ace::hash::Need::Unknown) r.g.pinned.insert(k.id), no_place_for(r, w, k.id); };
        no_copy();
        std::set<uint32_t> open;
        const State on = r.now();
        for (auto& rec : on.records) for (Kit k : rec.kits) if (!in(on.places, k.id) && !in_outfit(before, k.id) && ace::hash::place_need(&items_index, table, w, k.id) == ace::hash::Need::Unknown) open.insert(k.id);
        if (open.empty()) continue;
        for (const uint32_t k : open) r.g.pinned.insert(k); // the truth, which nobody knows before the start
        const std::string first = saved(r);
        if (first.starts_with("Saved.")) continue;
        ++tried[how];
        Saved save = r.g.last_save;
        for (auto& [slot, l] : save.records[static_cast<int>(w)]) if (how == 1 || (how == 2 && slot == kBaseLook)) std::erase_if(l, [&](Kit k) { return open.contains(k.id); });
        r.load(save, true); r.run(30'000, 66);
        const auto there = [&] { return std::all_of(open.begin(), open.end(), [&](uint32_t k) { return has(r.now().find(kBaseLook)->kits, k); }); };
        if (how == 0) r.expect(there(), "it stayed");
        if (how == 1) { r.expect(!there(), "it is gone"); r.expect(become(), "on again by hand: " + r.s->reply().text); }
        r.expect(there(), "it is on");
        puts(r, w, x.watches[1]);
        no_copy();
        const std::string second = saved(r);
        if (how == 0) r.expect(second.starts_with("Saved."), std::string(p.id) + ": it came through a start: " + second);
        else r.expect(!second.starts_with("Saved.") && second != "(nothing)", std::string(p.id) + ": it was gone, so the warning stays: " + second);
        r.load(r.g.last_save, true); r.run(5'000);
        if (how == 0) r.expect(there(), "and it is really there");
        r.nothing_left("through");
    }
    ++checks;
    // one that had its place at the start and loses it later: having come through that start proves nothing
    int stored = 0;
    for (uint32_t i = 0; i < items_index.size() && stored < 3; i += 7) {
        const auto it = items_index.at(i);
        const uint32_t k = it.id;
        if ((it.kind_name != "Shoes" && it.kind_name != "T-shirts and tops") || !(it.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason)) || table.is_child(k) || ace::hash::place_need(&items_index, table, w, k) != ace::hash::Need::Unknown) continue;
        Rig r(std::string("kept-stored-") + called(w) + std::to_string(stored), start(w));
        r.settle();
        if (!r.s->pick(w, k).ok()) continue;
        (void)r.s->put_on(w, r.s->pick(w, k)); yes(r);
        if (r.s->reply().how != How::Done || !in(r.now().places, k)) continue;
        ++stored;
        const std::string first = saved(r);
        r.expect(first.starts_with("Saved."), "with a place: " + first);
        const Saved save = r.g.last_save;
        const auto loses_it = [&](Rig& g, const char* whose) {
            g.load(save, true); g.run(30'000, 66);
            g.expect(in(g.now().places, k), std::string(whose) + ": it has its place after the start");
            no_place_for(g, w, k);
            const std::string t = saved(g);
            g.expect(!t.starts_with("Saved.") && t.find(g.s->name(w, k)) != std::string::npos, std::string(whose) + ": its place is gone, and Ace says so: " + t);
        };
        loses_it(r, "put on with Ace");
        Rig other(std::string("kept-stored-not-ace-") + called(w) + std::to_string(stored), start(w)); // the same save where Ace has never done anything
        other.settle();
        loses_it(other, "not from Ace");
    }
    if (!stored) { ++failures; std::cout << "FAILED kept-stored: nothing to try\n"; }
    if (*std::min_element(std::begin(tried), std::end(tried)) < 2) { ++failures; std::cout << "FAILED kept-through: too few to try, " << tried[0] << " " << tried[1] << " " << tried[2] << "\n"; }
}

// ---- a piece that has lost its storage place, and a load in the same run of the game --------------------------------------------------
// The game still has the piece from before, so it comes through that load. After the next start it is gone, and "Saved." would be wrong
void same_run(Who w, const Wardrobe& x)
{
    int tried = 0, back = 0;
    for (uint32_t i = 0; i < items_index.size() && (tried < 3 || back < 3); ++i) {
        const auto it = items_index.at(i);
        const uint32_t k = it.id;
        if (it.kind_name != "Hairstyles" || !(it.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason)) || table.is_child(k) || table.is_own(w, k) || ace::hash::place_need(&items_index, table, w, k) != ace::hash::Need::Unknown) continue;
        const auto wears = [&](World& g) { // stored and on when Ace comes, so not Ace's
            dressed(w, g);
            for (const uint32_t slot : ace::swap::look_records(g.state(w))) { KitList& l = g.record(w, slot); std::erase_if(l, [&](Kit y) { return role_of(w, y.id) == Role::Hair; }); l.push_back({k}); }
            std::erase_if(g.body(), [&](Kit y) { return role_of(w, y.id) == Role::Hair; }); g.body().push_back({k});
            g.chars[static_cast<int>(w)].places[5] = k;
        };
        if (tried < 3) {
            Rig r(std::string("kept-run-") + called(w) + std::to_string(tried), wears);
            r.settle();
            if (!in(r.now().places, k) || !r.s->pick(w, k).ok()) continue;
            ++tried;
            r.g.gives_back = false; // the game keeps what was stored when a save is loaded
            r.load(r.g.save(), true);
            r.expect(in(r.now().places, k) && in_outfit(r.now(), k), "it is there after the start");
            r.foreign[static_cast<int>(w)].erase(k); // here the game takes the place away
            no_place_for(r, w, k);
            const std::string name = r.s->name(w, k), first = saved(r);
            r.expect(first.find(name) != std::string::npos, "its place is gone, and Ace says so: " + first);
            const Saved bad = r.g.last_save;
            r.load(bad, false);
            r.expect(in_outfit(r.now(), k) && !in(r.now().places, k), "the game still has it after a load in the same run");
            r.expect(saved(r) == "(nothing)", "a save without Ace says nothing new");
            puts(r, w, x.watches[1]);
            const std::string second = saved(r);
            r.expect(!second.starts_with("Saved.") && second.find(name) != std::string::npos, "it is still named after that load: " + second);
            r.load(r.g.last_save, true);
            r.expect(!in_outfit(r.now(), k), "and after a start it is really gone");
            r.nothing_left("run");
        }
        if (back < 3 && x.hair[0] != k) { // another hair goes on, and Undo brings the lost one back after a new start
            Rig r(std::string("kept-back-") + called(w) + std::to_string(back), wears);
            r.settle();
            r.foreign[static_cast<int>(w)].erase(k);
            no_place_for(r, w, k);
            (void)r.s->put_on(w, r.s->pick(w, x.hair[0])); yes(r);
            if (r.s->reply().how != How::Done || in_outfit(r.now(), k)) continue; // most hair can't be loaded again here
            ++back;
            const std::string first = saved(r);
            r.expect(first.starts_with("Saved."), "the new hair is saved: " + first);
            r.load(r.g.last_save, true); r.run(20'000, 66);
            r.load(r.g.last_save, true); r.run(20'000, 66);
            (void)r.s->undo(w); yes(r);
            r.expect(r.s->reply().how == How::Done && in_outfit(r.now(), k), "Undo brings it back: " + r.s->reply().text);
            if (in(r.now().places, k)) continue; // with a place: fine
            r.expect(r.s->reply().text.find(r.s->name(w, k)) != std::string::npos, "and says that it may not stay: " + r.s->reply().text);
            const std::string second = saved(r);
            r.expect(!second.starts_with("Saved.") && second.find(r.s->name(w, k)) != std::string::npos, "so does the save: " + second);
            r.nothing_left("back");
        }
    }
    { // an unknown piece that came through a start without a place: off, saved, a start, Undo. It is as safe as before, and Ace doesn't doubt it
        constexpr uint32_t kStrangeOne = 0x12340077;
        Rig r(std::string("kept-proved-") + called(w), [&](World& g) { dressed(w, g); g.record(w, kWornRecord).push_back({kStrangeOne}); g.body().push_back({kStrangeOne}); g.pinned.insert(kStrangeOne); });
        r.settle();
        r.load(r.g.save(), true);
        r.expect(in_outfit(r.now(), kStrangeOne) && !in(r.now().places, kStrangeOne), "the unknown piece is on without a place after a start");
        (void)r.s->remove(w, {kStrangeOne}); yes(r);
        r.expect(r.s->reply().how == How::Done && !in_outfit(r.now(), kStrangeOne), "it comes off: " + r.s->reply().text);
        r.expect(saved(r).starts_with("Saved."), "saved without it");
        r.load(r.g.last_save, true); r.run(20'000, 66);
        (void)r.s->undo(w); yes(r);
        r.expect(in_outfit(r.now(), kStrangeOne) && r.s->reply().text.find("may be gone") == std::string::npos, "Undo brings it back without a false warning: " + r.s->reply().text);
        const std::string last = saved(r);
        r.expect(last.starts_with("Saved."), "and it is saved: " + last);
        r.load(r.g.last_save, true);
        r.expect(in_outfit(r.now(), kStrangeOne), "and really there after the next start");
        r.nothing_left("proved");
    }
    ++checks;
    if (tried < 3 || back < 3) { ++failures; std::cout << "FAILED kept-run-" << called(w) << ": too few to try, " << tried << " and " << back << "\n"; }
}

// ---- the eyes of somebody else -----------------------------------------------------------------------------------------------------------
// Put on, saved, two starts WITHOUT Ace: they are there, whole and on screen. Then with Ace: it has nothing to put back and says nothing
void eyes_stay(Who w)
{
    int tried = 0, n = 0;
    bool seen = false; // the game can lose eyes: those stored without their textures are gone
    for (const Person& p : people()) {
        if (p.who != w || p.kind == PersonKind::Own || !p.model_key || ++n % 6) continue;
        const KitList face = kits(p.face);
        const auto e = std::find_if(face.begin(), face.end(), [&](Kit k) { return role_of(w, k.id) == Role::Eyes && !is_own(w, k.id); });
        if (e == face.end()) continue;
        const uint32_t eyes = e->id;
        Rig r(std::string("kept-eyes-") + called(w) + std::to_string(n), [w](World& g) { dressed(w, g); g.real_pieces(); });
        r.settle();
        if (!r.s->offered(p)) continue;
        (void)r.s->become(w, std::string(p.id), kFace); yes(r);
        if (r.s->reply().how != How::Done || !in(r.now().places, eyes)) continue;
        ++tried;
        const std::string first = saved(r);
        const auto without = [&](Saved x) {
            World g;
            g.who = w; g.templates = true; g.pinned = r.g.pinned; g.gives_back = false;
            for (int i = 0; i < 2; ++i) { g.load(x, true); for (const int64_t end = g.now + 20'000; g.now < end;) g.step(66); x = g.save(); }
            return has(g.record(w, kBaseLook), eyes) && has(g.body(), eyes) && g.draws(eyes);
        };
        const Saved save = r.g.last_save;
        r.expect(without(save), std::string(p.id) + ": the eyes are there after two starts without Ace, " + first);
        Saved bare = save;
        for (auto& l : bare.defs) for (auto& d : l) if (d.id == eyes) for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
        seen = seen || !without(bare);
        r.load(save, true); r.run(5'000, 66);
        r.expect(r.shows(eyes) && r.s->status().news_text.find("Missing") == std::string::npos && !r.logged("still missing"), std::string(p.id) + ": and Ace has nothing to put back: " + r.s->status().news_text);
        r.nothing_left("eyes");
    }
    ++checks;
    if (tried < 40 || !seen) { ++failures; std::cout << "FAILED kept-eyes-" << called(w) << ": " << tried << " tried, eyes without textures " << (seen ? "" : "never ") << "gone\n"; }
}

// ---- the advice --------------------------------------------------------------------------------------------------------------
void advice(Who w, const Wardrobe& x)
{
    const uint32_t k = x.shirts[1], other = x.shoes[1];
    const auto again = [&](Rig& r) { r.does(r.s->take_off(w, k), "off, as Ace says"); r.does(r.s->put_on(w, r.s->pick(w, k)), "on again, as Ace says"); };
    { Rig r(std::string("kept-advice-") + called(w), start(w)); // a place is free
      r.settle(); puts(r, w, k); no_place_for(r, w, k);
      const std::string t = saved(r);
      r.expect(!t.starts_with("Saved.") && t.find("Take this off, put it on again and save once more: " + r.s->name(w, k)) != std::string::npos && t.find("no free storage place") == std::string::npos, "says what works: " + t);
      r.expect(r.listed(k), "the card says Take off");
      again(r);
      const std::string n = saved(r);
      r.expect(n.starts_with("Saved."), "and it works: " + n);
      r.load(r.g.last_save, true); r.expect(in_outfit(r.now(), k), "it is there after a start"); }
    { Rig r(std::string("kept-advice-full-") + called(w), start(w)); // none is free, and other shoes of Ace's have one
      r.settle(); puts(r, w, k); puts(r, w, other); no_place_for(r, w, k); fill(r, w);
      const std::string t = saved(r);
      const auto full = t.find("no free storage place"), first = t.find("First take off something else you put on with Ace"), then = t.find("take this off, put it on again and save once more");
      r.expect(!t.starts_with("Saved.") && full != std::string::npos && first > full && first != std::string::npos && then != std::string::npos && then > first, "the place first, then what to do: " + t);
      r.does(r.s->take_off(w, other), "the shoes off");
      again(r);
      const std::string n = saved(r);
      r.expect(n.starts_with("Saved."), "and it works: " + n);
      r.load(r.g.last_save, true); r.expect(in_outfit(r.now(), k), "it is there after a start"); }
    { Rig r(std::string("kept-advice-stuck-") + called(w), start(w)); // none is free, and nothing of Ace's has one
      r.settle(); puts(r, w, k); no_place_for(r, w, k); fill(r, w);
      const std::string t = saved(r);
      r.expect(!t.starts_with("Saved.") && t.find("no free storage place, and Ace can't free one") != std::string::npos && t.find("put it on again") == std::string::npos, "no advice that can't work: " + t); }
}

// The storage is full, nothing of Ace's has a place, and the head has lost its own. Putting it on again can still store it: the brows it
// replaces give up their place. Ace says so then, and only then
void head_again(Who w)
{
    int works = 0, stuck = 0;
    std::vector<uint32_t> brows;
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key) for (const Kit k : kits(p.face)) if (role_of(w, k.id) == Role::Brows && !table.is_own(w, k.id) && needs_place(w, k.id) && std::find(brows.begin(), brows.end(), k.id) == brows.end()) brows.push_back(k.id);
    for (const Person& p : people()) {
        if (works >= 3 && stuck >= 3) break;
        if (p.who != w || p.kind == PersonKind::Own || !p.model_key || p.has(kPRecipe) || p.has(kPRawWorn)) continue;
        uint32_t head = 0, brow = 0;
        for (const Kit k : kits(p.face)) if (role_of(w, k.id) == Role::Head) head = k.id;
        for (const uint32_t k : brows) if (!has(kits(p.face), k)) brow = k;
        if (!head || table.is_own(w, head)) continue;
        const bool room = works < 3;
        Rig r(std::string("kept-head-") + called(w) + std::string(p.id), [&](World& g) {
            dressed(w, g);
            const State s = g.state(w);
            auto& to = g.chars[static_cast<int>(w)].places;
            std::size_t at = 4;
            const auto store = [&](uint32_t k) { if (needs_place(w, k) && !in(to, k) && at < 22) { while (to[at]) ++at; to[at] = k; } };
            const auto wear = [&](KitList& l) {
                std::erase_if(l, [&](Kit k) { return group_of(w, k.id) == Group::Face; });
                for (const Kit k : kits(p.face)) if (!room || role_of(w, k.id) != Role::Brows) l.push_back(k);
                if (room && brow) l.push_back({brow});
            };
            for (const uint32_t slot : ace::swap::look_records(s)) wear(g.record(w, slot));
            wear(g.bodies[static_cast<int>(w)]);
            for (const Kit k : g.bodies[static_cast<int>(w)]) { g.pinned.insert(k.id); if (k.id != head) store(k.id); }
            for (int i = 2; i < 22; ++i) if (auto& q = to[static_cast<std::size_t>(i)]; !q) q = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u;
            to[21] = head;
            g.eyes_fall = false;
        });
        r.settle();
        if (!r.s->offered(p)) continue;
        const Pick again = r.s->pick(w, head);
        r.foreign[static_cast<int>(w)].clear();
        no_place_for(r, w, head);
        const std::string t = saved(r);
        if (!r.s->pick(w, head).ok()) continue;
        (void)r.s->put_on(w, again); yes(r);
        const bool stored = r.s->reply().how == How::Done && in(r.now().places, head);
        const bool advised = t.find("Put this on again and save once more: " + r.s->name(w, head)) != std::string::npos;
        if (t.find("free storage place") == std::string::npos) continue;
        ++(stored ? works : stuck);
        r.expect(advised == stored && (t.find("can't free one") == std::string::npos) == stored, std::string(p.id) + (stored ? ": it would be stored, and Ace says so: " : ": it would not be stored, and Ace doesn't say it would: ") + t + " | " + r.s->reply().text);
        if (!stored) continue;
        (void)saved(r);
        r.load(r.g.last_save, true);
        r.expect(in_outfit(r.now(), head), "and it is there after a start");
    }
    ++checks;
    if (works < 2 || stuck < 2) { ++failures; std::cout << "FAILED kept-head-" << called(w) << ": too few to try, " << works << " " << stuck << "\n"; }
}

// A question with many names: the card has room for six lines of it. All of it stands there up to "Go on?", and every name is in it or in the list
void questions(Who w)
{
    int asked = 0, many = 0;
    std::size_t longest = 0;
    std::string words;
    for (const Person& p : people()) {
        if (p.who != w || p.kind == PersonKind::Own || !p.model_key || (asked >= 60 && many >= 10)) continue;
        Rig r(std::string("kept-ask-") + called(w) + std::string(p.id), [&](World& g) { dressed(w, g); for (int i = 2; i < 22; ++i) if (auto& q = g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(i)]; !q && i % 7) q = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u; });
        r.settle();
        if (!r.s->offered(p)) continue;
        (void)r.s->become(w, std::string(p.id), -1);
        r.finish();
        const Reply a = r.s->reply();
        if (a.how != How::Asking) continue;
        ++asked;
        if (a.text.size() > longest) longest = a.text.size(), words = a.text;
        many += a.lines.size() > 4;
        r.expect(a.text.ends_with(" Go on?") && a.text.size() <= 460, "it is not too long: " + std::to_string(a.text.size()) + ", " + a.text);
        r.expect(a.text.find("not stay") != std::string::npos && a.text.find("after the next load") != std::string::npos, "and says what happens: " + a.text);
        const State before = r.now();
        yes(r);
        if (r.s->reply().how != How::Done) continue;
        std::set<uint32_t> lost;
        for (const auto& rec : r.now().records) for (const Kit k : rec.kits) if (!in(r.now().places, k.id) && !in_outfit(before, k.id) && !table.is_own(w, k.id) && ace::hash::place_need(&items_index, table, w, k.id) == ace::hash::Need::Yes) lost.insert(k.id);
        for (const uint32_t k : lost) r.expect(all(a).find(r.s->name(w, k)) != std::string::npos, "it names " + r.s->name(w, k) + ": " + all(a));
    }
    ++checks;
    if (asked < 20 || many < 5) { ++failures; std::cout << "FAILED kept-ask-" << called(w) << ": too few to try, " << asked << " " << many << "\n"; }
    std::lock_guard l(out);
    std::cout << "the longest question for " << called(w) << ", " << longest << ": " << words << "\n";
}

// ---- tattoos and make-up when a part of somebody goes on -----------------------------------------------------------------------
bool on_the_head(uint32_t k) // by the name in the list, not by the table that Ace asks
{
    const auto i = item(k);
    if (i.kind_name == "Shop tattoos") return false; // the list does not say where, and the body is where nearly all are
    if (i.kind_name == "Make-up") return !i.name.starts_with("Body glitter");
    for (const char* t : {"cheek", "forehead", "face", "eyebrow", "chin", "jaw", "temple", "mustache", "head", " ear", " lip"}) if (i.name.find(t) != std::string_view::npos) return true;
    return false;
}
// every tattoo and make-up of the list, every mix of ticks, as plans
void every_tattoo(Who w, unsigned part, unsigned of)
{
    Rig r(std::string("kept-plans-") + called(w) + std::to_string(part), start(w));
    r.settle();
    const State start = r.now();
    std::vector<const Person*> some; // a person of a model for each mix of ticks
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && possible_parts(p) >= 7 && !p.has(kPRecipe) && !p.has(kPRawWorn) && some.size() < 40) some.push_back(&p);
    int plans = 0, wrong = 0, seen = 0;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        if (it.kind_name != "Other tattoos" && it.kind_name != "Shop tattoos" && it.kind_name != "Make-up") continue;
        if (++seen % of != part) continue;
        const Pick pick = r.s->pick(w, it.id);
        if (!pick.ok() || table.is_own(w, it.id)) continue;
        for (int ticks = 1; ticks < 8; ++ticks) {
            const Person* p = nullptr;
            for (std::size_t n = 0; n < some.size() && !p; ++n) if (const Person* q = some[(i + static_cast<uint32_t>(ticks) + n) % some.size()]; true) {
                bool has_it = false;
                for (const auto* l : {&q->face, &q->hair, &q->body, &q->outfit, &q->worn, &q->pieces}) has_it = has_it || has(kits(*l), it.id);
                if (!has_it) p = q;
            }
            State s = start;
            for (auto& rec : s.records) if (rec.slot == kBaseLook || rec.slot == kWornRecord) rec.kits.push_back({it.id});
            // as Ace has written it down, today and before this day: then every place was Part::Overlay
            for (const Part was : {pick.entry.part, Part::Overlay}) {
                const std::vector<ace::hash::Remembered> kept{{it.id, was, was == pick.entry.part ? pick.entry.slot : 0}};
                ace::swap::Request q; q.person = p->id; q.parts = ticks; q.custom = ace::hash::for_swap(table, kept);
                const auto plan = ace::swap::make_plan(s, q);
                if (plan.status != ace::swap::Status::Ready) continue;
                ++plans;
                const State after = ace::swap::after_plan(s, plan);
                const bool goes = (ticks & (on_the_head(it.id) ? kFace : kBody)) != 0, gone = !has(after.find(kBaseLook)->kits, it.id);
                if (was == pick.entry.part || table.layer(it.id).spot != ace::swap::Group::None) if (goes != gone && wrong++ < 5) r.expect(false, std::string(it.name) + " " + ace::hash::hex(it.id) + (gone ? " goes" : " stays") + " with ticks " + std::to_string(ticks) + " of " + p->id);
            }
        }
    }
    r.expect(plans > 1000 && !wrong, std::to_string(wrong) + " of " + std::to_string(plans) + " plans are wrong");
}
const Person* somebody(Rig& r, Who w, std::mt19937& dice, uint32_t without)
{
    const auto all_of = people();
    for (int t = 0; t < 5000; ++t) {
        const Person& p = all_of[dice() % all_of.size()];
        if (p.who != w || p.kind == PersonKind::Own || !p.model_key || possible_parts(p) < 7 || p.has(kPRecipe) || p.has(kPRawWorn) || !r.s->offered(p)) continue;
        bool has_it = false;
        for (const auto* l : {&p.face, &p.hair, &p.body, &p.worn}) has_it = has_it || has(kits(*l), without);
        if (!has_it) return &p;
    }
    return nullptr;
}
// The whole way, with Undo: put on, then people in random order and ticks. What comes off is named and asked for, and nothing else ever goes
void tattoos_stay(Who w, unsigned seed)
{
    std::mt19937 dice(seed * 77 + static_cast<unsigned>(w));
    Rig r(std::string("kept-tattoos-") + called(w) + std::to_string(seed), start(w));
    r.settle();
    std::vector<uint32_t> list;
    for (uint32_t i = 0; i < items_index.size(); ++i) if (const auto it = items_index.at(i); it.kind_name == "Other tattoos" || it.kind_name == "Make-up") if (!table.is_own(w, it.id) && r.s->pick(w, it.id).ok()) list.push_back(it.id);
    std::vector<uint32_t> mine;
    if (seed < 3) for (const uint32_t k : {0xcb2d9dccu, 0xec17d8c8u, 0x91b55e7au}) if (r.s->pick(w, k).ok() && !table.is_own(w, k)) mine.push_back(k); // three tattoos with a known place
    while (mine.size() < 5) if (const uint32_t k = list[dice() % list.size()]; std::none_of(mine.begin(), mine.end(), [&](uint32_t m) { return table.layer(m).id && table.layer(m).id == table.layer(k).id; })) mine.push_back(k);
    for (const uint32_t k : mine) r.g.pinned.insert(k);
    std::vector<uint32_t> on;
    for (const uint32_t k : mine) if (puts(r, w, k) && in_outfit(r.now(), k)) on.push_back(k);
    r.expect(on.size() > 2, "some are on");
    int asked = 0, done = 0;
    for (int n = 0; n < 7; ++n) {
        const Person* p = somebody(r, w, dice, 0);
        const int ticks = 1 + static_cast<int>((dice() + static_cast<unsigned>(n)) % 7);
        const State before = r.now();
        const KitList body = r.g.body();
        const std::string what = std::string(p->id) + " ticks " + std::to_string(ticks);
        (void)r.s->become(w, std::string(p->id), ticks); r.finish();
        std::string words;
        for (int i = 0; i < 4 && r.s->reply().how == How::Asking; ++i) {
            words += all(r.s->reply());
            r.alike_now(before, what + ": nothing before the answer");
            r.s->answer(true); r.finish();
        }
        if (r.s->reply().how != How::Done) { r.alike_now(before, what + ": not done, nothing changed: " + r.s->reply().text); continue; }
        ++done;
        const State now = r.now();
        for (const uint32_t k : on) {
            const bool was = has(before.find(kBaseLook)->kits, k) || has(before.find(kWornRecord)->kits, k), is = has(now.find(kBaseLook)->kits, k) || has(now.find(kWornRecord)->kits, k);
            if (!was || is) { if (was) r.expect(words.find("takes off") == std::string::npos || words.find(r.s->name(w, k)) == std::string::npos || words.find("not stay") != std::string::npos, what + ": " + r.s->name(w, k) + " stays, so nobody says it goes: " + words); continue; }
            r.expect((ticks & (on_the_head(k) ? kFace : kBody)) != 0, what + ": " + r.s->name(w, k) + " belongs to a part that stayed");
            const bool named = words.find("This also takes off") != std::string::npos && words.find(r.s->name(w, k)) != std::string::npos;
            r.expect(named, what + ": " + r.s->name(w, k) + " went without a word: " + words);
            asked += named;
        }
        if (dice() % 2) { r.does(r.s->undo(w), what + ": undo"); r.alike_now(before, what + ": undo is exact"); r.expect(same_set(r.g.body(), body), what + ": on the person too"); }
    }
    r.rules("tattoos");
    r.nothing_left("tattoos");
    std::lock_guard l(out);
    std::cout << "kept: " << called(w) << ", people over " << on.size() << " tattoos and make-up: " << done << " on, " << asked << " pieces asked about\n";
}
// "No" changes nothing, and what belongs to the person who is on needs no question
void asks_first(Who w)
{
    Rig r(std::string("kept-asks-") + called(w), start(w));
    r.settle();
    uint32_t arm = 0, face = 0;
    for (uint32_t i = 0; i < items_index.size() && (!arm || !face); ++i) if (const auto it = items_index.at(i); it.kind_name == "Other tattoos" && !table.is_own(w, it.id) && r.s->pick(w, it.id).ok()) {
        if (!arm && it.name.starts_with("Tattoo, left forearm")) arm = it.id;
        if (!face && it.name.starts_with("Tattoo, left cheek")) face = it.id;
    }
    r.g.pinned.insert(arm); r.g.pinned.insert(face);
    puts(r, w, arm); puts(r, w, face);
    std::mt19937 dice(5);
    const Person* p = somebody(r, w, dice, arm);
    const State before = r.now();
    const auto starts = [&](int ticks) { (void)r.s->become(w, std::string(p->id), ticks); r.finish(); return r.s->reply().how == How::Asking ? all(r.s->reply()) : std::string(); };
    const auto names_it = [&](const std::string& t, uint32_t k) { return t.find("This also takes off") != std::string::npos && t.find(r.s->name(w, k)) != std::string::npos; };
    std::string t = starts(kFace);
    r.expect(names_it(t, face) && !names_it(t, arm), "the face: asks about the cheek only: " + t);
    r.s->answer(false); r.run(200);
    r.alike_now(before, "no: nothing was changed");
    t = starts(kBody);
    r.expect(names_it(t, arm) && !names_it(t, face), "the body: asks about the arm only: " + t);
    yes(r);
    r.expect(r.s->reply().how == How::Done && !in_outfit(r.now(), arm) && in_outfit(r.now(), face), "yes: the arm goes, the cheek stays: " + r.s->reply().text);
    r.does(r.s->undo(w), "undo"); r.alike_now(before, "undo is exact");
    // somebody with tattoos, then somebody else: those of the first one are not the player's
    for (const Person& q : people()) {
        if (q.who != w || q.kind == PersonKind::Own || !q.model_key || q.has(kPRecipe) || q.has(kPRawWorn) || possible_parts(q) < 7 || !r.s->offered(q)) continue;
        const KitList body = kits(q.body);
        if (std::none_of(body.begin(), body.end(), [&](Kit k) { return item(k.id).kind_name == "Other tattoos"; })) continue;
        Rig c(std::string("kept-theirs-") + called(w), start(w));
        c.settle();
        (void)c.s->become(w, std::string(q.id), 7); yes(c);
        if (c.s->reply().how != How::Done) continue;
        (void)c.s->become(w, std::string(p->id), 7); c.finish();
        c.expect(c.s->reply().text.find("This also takes off") == std::string::npos, "no question about " + std::string(q.id) + "'s own: " + c.s->reply().text);
        break;
    }
}

// ---- what is written down about an Undo ------------------------------------------------------------------------------------------
void undo_is_written(Who w, const Wardrobe& x)
{
    const auto fine = [&](Rig& r, const std::string& what) {
        r.expect(steps_on_disk(r, '1') == steps_on_disk(r), what + ": every step is written down as done");
        const std::size_t from = r.log.size();
        r.crash(r.g.last_save); r.settle();
        r.expect(std::none_of(r.log.begin() + static_cast<std::ptrdiff_t>(from), r.log.end(), [](auto& l) { return l.find("was cut off") != std::string::npos; }) && r.s->status().dont_save.empty(), what + ": nothing was cut off");
    };
    { Rig r(std::string("kept-undone-") + called(w), start(w)); // it worked
      r.settle(); puts(r, w, x.shirts[1]); r.save(); r.does(r.s->undo(w), "undo"); r.save();
      fine(r, "undo"); }
    { Rig r(std::string("kept-undo-stopped-") + called(w), start(w)); // it did not
      r.settle(); puts(r, w, x.shirts[1]); r.save();
      const State before = r.now();
      (void)r.s->undo(w);
      r.expect(r.until([&] { return steps_on_disk(r, '2') == 1; }, 60'000, 33), "it has begun");
      r.s->cancel(); r.finish(); r.run(500);
      r.expect(r.s->reply().how == How::Failed, "stopped: " + r.s->reply().text);
      r.alike_now(before, "nothing was changed");
      fine(r, "a stopped undo");
      r.does(r.s->undo(w), "undo again"); r.expect(!in_outfit(r.now(), x.shirts[1]), "it goes back"); }
    { Rig r(std::string("kept-put-stopped-") + called(w), start(w)); // a piece that never went on leaves no step behind
      r.settle();
      const State before = r.now();
      (void)r.s->put_on(w, r.s->pick(w, x.shirts[1]));
      r.expect(r.until([&] { return steps_on_disk(r) == 1; }, 60'000, 33), "its step is written first");
      r.s->cancel(); r.finish(); r.run(500);
      r.expect(r.s->reply().how == How::Failed, "stopped: " + r.s->reply().text);
      r.alike_now(before, "nothing was changed");
      r.expect(steps_on_disk(r) == 0, "and nothing is written down"); }
}
// One character has a piece nobody has tested without a storage place, and the other one has it in a place. After a start it is on both: that
// place may be all that keeps it. Undo on the other one leaves the place alone, and when the place is gone all the same, Ace names the piece
void lent(Who a)
{
    const Who b = a == Who::Lucia ? Who::Jason : Who::Lucia;
    int tried[3]{}; // Undo; Undo when something else had been in the place; the game takes the place
    for (uint32_t i = 0; i < items_index.size() && *std::min_element(std::begin(tried), std::end(tried)) < 3; ++i) {
        const auto it = items_index.at(i);
        const uint32_t k = it.id;
        if (it.kind_name != "Other tattoos" || it.who != 3 || it.access != ace::items::Access::can_ask || table.is_child(k) || ace::hash::place_need(&items_index, table, a, k) != ace::hash::Need::Unknown || ace::hash::place_need(&items_index, table, b, k) != ace::hash::Need::Unknown) continue;
        std::pair<uint64_t, uint32_t> from{};
        for (uint32_t n = 0; n < it.carrier_count && !from.first; ++n) for (const Person& p : people()) if (p.model_key == items_index.carrier(i, n).model) from = {p.model_key, 0xA002};
        if (!from.first) continue;
        const int how = static_cast<int>(std::min_element(std::begin(tried), std::end(tried)) - std::begin(tried));
        Rig r(std::string("kept-lent-") + called(a) + std::to_string(how) + "-" + std::to_string(tried[how]), [&](World& g) {
            dressed(b, g); dressed(a, g);
            for (Who w : {a, b}) for (int n = 2; n < 22; ++n) if (auto& p = g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(n)]; !p && (w == a || (how == 1 && n > 4))) p = 0x71007100u + static_cast<uint32_t>(n) * 0x10001u;
            g.gives_back = false;
        });
        r.wears[k] = from;
        r.settle();
        if (!r.s->pick(a, k).ok() || !r.s->pick(b, k).ok()) continue;
        (void)r.s->put_on(a, r.s->pick(a, k)); yes(r);
        if (r.s->reply().how != How::Done || in(r.now().places, k)) continue;
        const std::string name = r.s->name(a, k), first = saved(r);
        r.expect(first.find(name) != std::string::npos, "no place: Ace says so: " + first);
        r.g.play(b); r.run(3'000); r.settle();
        (void)r.s->put_on(b, r.s->pick(b, k)); yes(r);
        if (r.s->reply().how != How::Done || !in(r.now().places, k)) continue;
        ++tried[how];
        (void)saved(r);
        r.load(r.g.last_save, true); r.run(3'000);
        r.expect(in_outfit(r.g.state(a), k) && in_outfit(r.g.state(b), k), "after the start it is on both");
        const std::string quiet = saved(r);
        r.expect(quiet == "(nothing)", "and nothing is said about it: " + quiet);
        const bool undo = how < 2;
        if (undo) {
            r.does(r.s->undo(b), "Undo on the other one");
            r.expect(!in_outfit(r.g.state(b), k), "it is off there");
            r.expect(in(r.g.state(b).places, k), "its place stays, the other one may need it");
            r.expect(all(r.s->reply()).find("stays in use") != std::string::npos, "and that is said: " + all(r.s->reply()));
        } else no_place_for(r, b, k);
        const std::string last = undo ? saved(r) : (r.g.record(b, kWornRecord), puts(r, b, wardrobe[static_cast<int>(b)].watches[1]), saved(r));
        if (undo) r.expect(last.starts_with("Saved."), "saved: " + last);
        else r.expect(!last.starts_with("Saved.") && last.find(name + " (" + (a == Who::Lucia ? "Lucia" : "Jason") + ")") != std::string::npos, "the place is gone, and Ace names the piece: " + last);
        r.load(r.g.last_save, true); r.run(3'000);
        r.expect(in_outfit(r.g.state(a), k) == undo, undo ? "and it is really there after a start" : "after a start it is really gone");
        if (undo) { // it takes no place for good: when it comes off the first one too, the place can go
            r.g.play(a); r.run(2'000); r.settle();
            r.expect(saved(r) == "(nothing)", "a later save says nothing new");
        }
        r.nothing_left("lent");
    }
    ++checks;
    if (*std::min_element(std::begin(tried), std::end(tried)) < 2) { ++failures; std::cout << "FAILED kept-lent-" << called(a) << ": too few to try, " << tried[0] << " " << tried[1] << " " << tried[2] << "\n"; }
}
// Undo left a place empty, because the game does not store that tattoo again: it needs none. The next loads take the eyes off, as they do, and Ace
// puts them back. It must not take the empty place for a hole in the save
void needs_none(Who w, const Wardrobe& x)
{
    int tried = 0;
    uint32_t eyes = 0;
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key) for (const Kit k : kits(p.face)) if (!eyes && role_of(w, k.id) == Role::Eyes && !table.is_own(w, k.id)) eyes = k.id;
    for (const Person& p : people()) {
        if (tried >= 4) break;
        if (p.who != w || p.kind == PersonKind::Own || !p.model_key || !(possible_parts(p) & kBody)) continue;
        for (const uint32_t ink : {0x049183a7u, 0x89e235c7u, 0xc2036540u}) {
            if (tried >= 4) break;
            Rig r(std::string("kept-none-") + called(w) + std::to_string(tried), [&](World& g) {
                dressed(w, g);
                const State s = g.state(w);
                const auto wear = [&](KitList& l) { std::erase_if(l, [&](Kit k) { return role_of(w, k.id) == Role::Eyes; }); l.push_back({eyes}); l.push_back({ink}); };
                for (const uint32_t slot : ace::swap::look_records(s)) wear(g.record(w, slot));
                wear(g.bodies[static_cast<int>(w)]);
                auto& to = g.chars[static_cast<int>(w)].places;
                to[5] = eyes; to[6] = ink;
                for (int i = 2; i < 22; ++i) if (auto& q = to[static_cast<std::size_t>(i)]; !q) q = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u;
                g.real_pieces(); g.eyes_fall = true; g.gives_back = false;
                g.pinned.insert(ink); g.pinned.insert(eyes);
            });
            r.settle();
            r.foreign[static_cast<int>(w)].erase(ink); r.foreign[static_cast<int>(w)].erase(eyes);
            if (!r.s->offered(p)) break;
            (void)r.s->become(w, std::string(p.id), -1); yes(r);
            if (r.s->reply().how != How::Done || in(r.now().places, ink)) continue;
            (void)saved(r);
            (void)r.s->undo(w); yes(r);
            if (r.s->reply().how != How::Done || in(r.now().places, ink) || !in_outfit(r.now(), ink)) continue;
            ++tried;
            const std::string t = saved(r);
            r.expect(t.starts_with("Saved."), "after Undo: " + t);
            for (int n = 0; n < 2; ++n) {
                r.load(r.g.last_save, true); r.run(30'000, 66);
                r.expect(r.s->status().dont_save.empty(), std::string(p.id) + ": nothing is wrong with this save: " + r.s->status().dont_save);
                r.expect(in_outfit(r.now(), ink) && in_outfit(r.now(), eyes) && r.shows(eyes), "the eyes are back, and the tattoo never went");
                r.save();
            }
        }
    }
    for (const bool undo : {false, true}) { // the eyes really are broken, and nobody brings them: "press Undo" only when there is something to undo
        Rig r(std::string("kept-none-advice-") + called(w) + (undo ? "-undo" : ""), [&](World& g) {
            dressed(w, g);
            const auto wear = [&](KitList& l) { std::erase_if(l, [&](Kit k) { return role_of(w, k.id) == Role::Eyes; }); l.push_back({eyes}); };
            for (const uint32_t slot : ace::swap::look_records(g.state(w))) wear(g.record(w, slot));
            wear(g.bodies[static_cast<int>(w)]);
            g.chars[static_cast<int>(w)].places[5] = eyes;
            g.real_pieces(); g.eyes_fall = true; g.gives_back = false; g.pinned.insert(eyes);
        });
        r.settle();
        puts(r, w, x.watches[1]);
        if (!undo) { (void)r.s->undo(w); yes(r); }
        r.save();
        Saved s = r.g.last_save;
        for (auto& d : s.defs[static_cast<int>(w)]) if (d.id == eyes) for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
        r.g.pinned.erase(eyes); r.g.break_native(n::kLoadList, Bad::Zero);
        r.load(s, true); r.run(200'000, 100);
        const std::string t = r.s->status().dont_save;
        r.expect(t.starts_with("Don't save yet.") && t.find("not complete") != std::string::npos, "it is said: " + t);
        r.expect(r.s->status().can_undo == undo && (t.find("Undo") != std::string::npos) == undo && (undo || t.find("Load an older save.") != std::string::npos), "and the advice can be followed: " + t);
    }
    ++checks;
    if (tried < 2) { ++failures; std::cout << "FAILED kept-none-" << called(w) << ": too few to try, " << tried << "\n"; }
}
// The page Custom hash takes the color of eyelashes, brows, a beard or body hair for a "hair color". It goes where its card puts it, and the
// character's own hair color stays. The color of pubic hair never goes on, and neither does a head as a hair color
void by_hash(Who w)
{
    constexpr uint32_t kHairColour = 0x83bc550a, kPubic = 0xceaa17c8;
    for (const uint32_t k : {0xe272209fu, 0x1093610au, 0x6c3f1c5eu, 0xef908bacu}) {
        Rig r(std::string("kept-hash-") + called(w) + std::to_string(k), start(w));
        r.settle(); r.g.pinned.insert(k);
        for (const Part part : {Part::HairColour, Part::Hair, Part::Overlay, Part::Skin, Part::Piece}) for (const bool any : {false, true}) r.expect(!r.s->pick_hash(w, part, k, 0, 0, any).ok(), "the color of pubic hair is refused: " + ace::hash::hex(k));
        r.expect(table.layer(k).id == kPubic && r.s->pick_hash(w, Part::HairColour, k, 0, 0, false).problem.starts_with("This belongs to the bare body."), "and it says why");
    }
    std::map<std::string, int> tried; // by layer and kind
    int real = 0, refused = 0;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const uint32_t k = items_index.at(i).id;
        if (table.is_child(k) || !table.check(w, Part::None, ace::hash::hex(k)).can_add(false) || table.check(w, Part::None, ace::hash::hex(k)).part != Part::HairColour) continue;
        const bool hair = item(k).kind_name == "Hair colors";
        if (int& n = tried[ace::hash::hex(table.layer(k).id) + std::string(item(k).kind_name)]; n >= 2) continue; else ++n;
        Rig r(std::string("kept-hash-") + called(w) + ace::hash::hex(k), start(w));
        r.settle(); r.g.pinned.insert(k);
        const auto colour = [&] { std::set<uint32_t> l; const State s = r.now(); for (Kit x : s.find(kBaseLook)->kits) if (table.layer(x.id).id == kHairColour) l.insert(x.id); return l; };
        const auto own = colour();
        const Pick card = r.s->pick(w, k), typed = r.s->pick_hash(w, Part::HairColour, k, 0, 0, false);
        r.expect(own.size() == 1, "there is a hair color to lose");
        r.expect(typed.custom && typed.ok() == card.ok(), "a typed one goes on when its card does: " + typed.problem + " | " + card.problem);
        if (!typed.ok()) { ++refused; r.expect(typed.problem == card.problem, "and is refused with the same words: " + typed.problem); continue; }
        (void)r.s->put_on(w, typed); yes(r);
        if (r.s->reply().how != How::Done) continue;
        r.expect(in_outfit(r.now(), k), "it is on: " + ace::hash::hex(k));
        real += hair;
        r.expect(hair ? !in_outfit(r.now(), *own.begin()) : colour() == own, (hair ? "a real hair color takes the place of the old one: " : "the hair color is still there: ") + ace::hash::hex(k) + " " + r.s->name(w, k));
        r.does(r.s->undo(w), "Undo");
        r.expect(!in_outfit(r.now(), k) && colour() == own, "and Undo takes only that back");
    }
    ++checks;
    if (tried.size() < 8 || real < 1 || !refused) { ++failures; std::cout << "FAILED kept-hash-" << called(w) << ": too few to try, " << tried.size() << " " << real << " " << refused << "\n"; }
}
// Undo goes back in one go to before a piece that can't show. What came after it is not Ace's any more, also when the player buys it later
void deep_undo(Who w, const Wardrobe& x)
{
    const uint32_t broken = x.shirts[1], later = x.shoes[1], last = x.watches[1];
    bool tried = false;
    for (int at = 0; at < 30 && !tried; ++at) {
        Rig r(std::string("kept-deep-") + called(w) + std::to_string(at), [w](World& g) { dressed(w, g); g.real_pieces(); });
        r.settle();
        puts(r, w, broken); puts(r, w, later); puts(r, w, last);
        int writes = 0;
        r.g.watch = [&](uint64_t h) { if (is_write(h) && h != n::kApply && writes++ == at) r.g.break_native(h, Bad::Silent); };
        (void)r.s->become(w, w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : "billy", kFace | kHair); yes(r);
        r.g.mend(); r.g.watch = {};
        if (r.s->status().dont_save.empty()) continue;
        int place = -1;
        for (int i = 2; i < 22; ++i) if (places(r, w)[static_cast<std::size_t>(i)] == broken) place = i;
        if (place < 0) continue;
        auto d = r.g.stored_def(w, place);
        for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
        r.g.set_stored_def(w, place, d);
        r.load(r.g.save(), false); r.run(3'000);
        if (r.s->status().dont_save.empty() || !r.s->status().can_undo) continue;
        (void)r.s->undo(w); yes(r);
        if (!r.logged("undo goes back to before step") || r.s->reply().how != How::Done) continue;
        tried = true;
        r.expect(!in_outfit(r.now(), broken) && !in_outfit(r.now(), later), "both are off");
        r.g.pinned.insert(later); r.g.record(w, kWornRecord).push_back({later}); r.g.bodies[static_cast<int>(w)].push_back({later}); // bought in the shop
        r.run(2'000);
        r.expect(!r.listed(later), "the player's own shoes are not Ace's");
    }
    ++checks;
    if (!tried) { ++failures; std::cout << "FAILED kept-deep-" << called(w) << ": Undo never went further back\n"; }
}
// "Don't save" is written twice. With one good copy everything is as with two: the words, and that Undo mends it
void second_copy(Who w)
{
    int alarms = 0;
    for (int at = 0; at < 30 && alarms < 3; ++at) {
        std::string words;
        bool undo = false;
        for (int harm = 0; harm < 5; ++harm) { // 0: both are good
            Rig r(std::string("kept-copy-") + called(w) + std::to_string(at) + "-" + std::to_string(harm), start(w));
            r.settle(); r.save();
            int writes = 0;
            r.g.watch = [&](uint64_t h) { if (is_write(h) && h != n::kApply && writes++ == at) r.g.break_native(h, Bad::Silent); };
            (void)r.s->become(w, w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : "billy", kFace | kHair); yes(r);
            r.g.mend(); r.g.watch = {}; r.run(2'000);
            if (r.s->status().dont_save.empty()) break;
            const Saved bad = r.g.save();
            r.s->end_disk(); r.s.reset();
            const fs::path f = r.folder / "ace-history" / (harm < 3 ? "danger.txt" : "danger-2.txt");
            std::error_code e;
            r.expect(fs::exists(f, e), "it is on the disk twice");
            if (harm == 1 || harm == 3) fs::resize_file(f, fs::file_size(f, e) / 2, e);
            if (harm == 2 || harm == 4) fs::remove(f, e);
            r.g.load(bad, true); r.start(); r.run(60'000, 66);
            const auto& now = r.s->status();
            if (!harm) { words = now.dont_save; undo = now.can_undo; if (!undo) break; ++alarms; continue; }
            r.expect(now.dont_save == words && now.can_undo == undo, "harm " + std::to_string(harm) + " changes nothing: " + now.dont_save + (now.can_undo ? " (Undo)" : " (no Undo)") + ", not " + words);
        }
    }
    ++checks;
    if (!alarms) { ++failures; std::cout << "FAILED kept-copy-" << called(w) << ": never an alarm that Undo mends\n"; }
}
} // namespace

void kept(Who w, int part, const Wardrobe& x)
{
    if (part == 0) return came_through(w, x);
    if (part == 1) return advice(w, x);
    if (part == 2) return asks_first(w);
    if (part == 3) return undo_is_written(w, x);
    if (part == 4) return deep_undo(w, x);
    if (part == 5) return second_copy(w);
    if (part < 10) return every_tattoo(w, static_cast<unsigned>(part - 6), 4);
    if (part < 22) return tattoos_stay(w, static_cast<unsigned>(part - 10));
    if (part == 22) return same_run(w, x);
    if (part == 23) return eyes_stay(w);
    if (part == 24) return lent(w);
    if (part == 25) return needs_none(w, x);
    if (part == 26) return by_hash(w);
    if (part == 27) return head_again(w);
    if (part == 28) return questions(w);
}
