// What the check of the joined program found. Each part fails on the code from before
#include "ace/share/share.hpp" // before the test's own globals
#include "rig.hpp"
#include <windows.h>

namespace {
constexpr uint32_t kBriefs = 0xf5434f36, kBra = 0x39d4343a, kBoxers = 0x6afb626b, kShorts = 0x58dcfb15, kHaircut = 0x864b03ae;
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
std::string kind_of(uint32_t k) { const auto i = items_index.find(k); return i < 0 ? "" : std::string(items_index.at(static_cast<uint32_t>(i)).kind_name); }
bool of_kind(uint32_t k, std::initializer_list<const char*> l) { return std::any_of(l.begin(), l.end(), [&](const char* x) { return kind_of(k) == x; }); }
bool lower(const KitList& l) { return std::any_of(l.begin(), l.end(), [](Kit k) { return of_kind(k.id, {"Pants", "Shorts", "Skirts", "Leggings", "Underwear and bikini bottoms", "Dresses and jumpsuits", "Swimsuits and bodysuits"}); }); }
bool upper(const KitList& l) { return std::any_of(l.begin(), l.end(), [](Kit k) { return of_kind(k.id, {"T-shirts and tops", "Bras and bikini tops", "Sweatshirts", "Dresses and jumpsuits", "Swimsuits and bodysuits"}); }); }
const KitList& shown(const State& s) { const Record* r = s.find(s.active); return r && !r->kits.empty() ? r->kits : s.find(kWornRecord)->kits; }
bool said(const Reply& r, const std::string& t) { return r.text.find(t) != std::string::npos || std::any_of(r.lines.begin(), r.lines.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); }
std::string all(const Reply& r) { std::string t = r.text; for (auto& l : r.lines) t += " / " + l; return t; }
void yes(Rig& r) { r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } }
int place_of(const State& s, uint32_t k) { for (int i = 0; i < kPlaces; ++i) if (s.places[i] == k) return i; return -1; }
bool in_outfit(const State& s, uint32_t k) { return std::any_of(s.records.begin(), s.records.end(), [&](auto& r) { return has(r.kits, k); }); }

// exactly these clothes, always loaded; ready: loaded too. full: no storage place is free
std::function<void(World&)> wears(Who w, std::vector<uint32_t> l, bool full = false)
{
    return [=](World& g) {
        g.who = w;
        for (Who x : {Who::Lucia, Who::Jason}) for (uint32_t slot : ace::live::record_slots()) (void)g.record(x, slot);
        for (const uint32_t k : {kBriefs, kBra, kBoxers, kShorts}) g.pinned.insert(k); // always ready in the real game
        KitList& worn = g.record(w, kWornRecord), &body = g.bodies[static_cast<int>(w)];
        std::erase_if(body, [&](Kit k) { return has(worn, k.id); });
        worn.clear();
        for (const uint32_t k : l) { worn.push_back({k}); body.push_back({k}); }
        g.chars[static_cast<int>(w)].active = g.chars[static_cast<int>(w)].last = kWornRecord;
        if (full) for (int i = 2; i < 22; ++i) if (auto& p = g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(i)]; !p) p = 0x70007000u + static_cast<uint32_t>(i) * 0x10001u;
        g.sync_places();
    };
}
// a piece that needs a place and that some person brings
uint32_t brought(Rig& r, Who w, const char* kind, std::size_t skip = 0)
{
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto x = items_index.at(i);
        if (x.kind_name != kind || x.probably || x.label == ace::items::Label::cannot || (x.who && !(x.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason))) || table.is_child(x.id) || r.g.known(x.id)) continue;
        const auto from = people_with_kit(w, x.id);
        if (std::none_of(from.begin(), from.end(), [&](auto* p) { return p->model_key && r.s->offered(*p); }) || ace::hash::place_need(&items_index, table, w, x.id) != ace::hash::Need::Yes || !r.s->pick(w, x.id).ok()) continue;
        if (!skip--) return x.id;
    }
    return 0;
}
// saved, the PC restarted, and the save loaded without Ace: what the game itself shows then
State after_a_start(Rig& r)
{
    r.save();
    const Saved kept = r.g.last_save;
    r.s->end_disk(); r.s.reset();
    r.g.load(kept, true);
    for (const int64_t end = r.g.now + 30'000; r.g.now < end;) { r.g.step(66); r.the_game_reacts(); }
    return r.now();
}

void fill(Rig& r, Who w) { auto& l = r.g.chars[static_cast<int>(w)].places; for (int i = 2; i < 22; ++i) if (auto& p = l[static_cast<std::size_t>(i)]; !p) p = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u; r.g.sync_places(); }

// The game empties the place, or puts something of its own there, before the player saves. "Saved." was wrong: it is gone after a load
void lost_place(Who w, const Wardrobe& x, bool taken, bool earlier)
{
    Rig r(std::string("joined-place-") + called(w) + std::to_string(taken) + std::to_string(earlier), wears(w, {kShorts, kBra}));
    r.settle();
    const uint32_t k = x.shirts[1];
    r.does(r.s->put_on(w, r.s->pick(w, k)), "a shirt");
    if (earlier) r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes after it");
    const int at = place_of(r.now(), k);
    r.expect(at > 1 && at < 22, "it is stored");
    if (at < 0) return;
    r.g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(at)] = taken ? 0x74747474 : 0; r.g.sync_places();
    r.run(1'000); r.save();
    const std::string news = r.s->status().news_text;
    r.expect(!news.starts_with("Saved") && news.find(r.s->name(w, k)) != std::string::npos && news.find("will be gone after the next load") != std::string::npos, "says that it will be gone: " + news);
    // and what it tells the player to do has to help
    r.does(r.s->put_on(w, r.s->pick(w, k)), "on again");
    r.expect(place_of(r.now(), k) > 1, "it has a place again");
    r.save(); r.expect(r.s->status().news_text.starts_with("Saved."), "and is saved: " + r.s->status().news_text);
    r.expect(in_outfit(after_a_start(r), k), "it is there after a start");
}

// Nothing of Ace's is on any more, and the game writes its own copy of the look anew: nobody has changed anything
void undone_and_copied(Who w, const Wardrobe& x)
{
    for (const uint32_t slot : {0x2750d0b2u, 0x13cbed55u}) {
        Rig r(std::string("joined-copied-") + called(w) + ace::hash::hex(slot), wears(w, {kShorts, kBra}));
        r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        r.does(r.s->undo(w), "undo");
        KitList l = r.g.record(w, kBaseLook);
        std::reverse(l.begin(), l.end());
        for (Kit& k : l) if (table.layer(k.id).id == kHaircut || role_of(w, k.id) == Role::Hair) k.state = 0x5981c47e;
        r.g.record(w, slot) = l;
        r.run(1'000); r.save();
        r.expect(r.s->status().news_text.starts_with("Saved."), "the game's copy is no other look: " + r.s->status().news_text);
        r.nothing_left("copied");
    }
}

// The game stores the piece itself while Ace tries it on, and not whole. Ace says "Saved." only for what will show
void stored_by_the_game(Who w, const Wardrobe& x)
{
    int tried = 0;
    for (const int64_t at : {300, 900, 1500, 2100}) {
        Rig r(std::string("joined-own-") + called(w) + std::to_string(at), [w](World& g) { wears(w, {kShorts, kBra})(g); g.real_pieces(); });
        r.settle();
        const uint32_t k = x.shirts[1];
        (void)r.s->put_on(w, r.s->pick(w, k));
        const int64_t from = r.g.now;
        r.until([&] { return r.g.now - from >= at; }, at + 1);
        if (!r.s->busy() || in(r.now().places, k)) continue;
        auto d = r.g.catalogue_def(k);
        for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
        r.g.set_stored_def(w, 13, d);
        yes(r);
        if (r.s->reply().how != How::Done) continue;
        if (const auto is = r.g.stored_def(w, 13); is.vers.empty() || is.vers[0].tex_a) continue; // Ace has stored it anew
        ++tried;
        r.save();
        r.expect(!r.s->status().news_text.starts_with("Saved"), "it won't show after a restart: " + r.s->status().news_text);
    }
    std::lock_guard l(out);
    std::cout << "joined: " << called(w) << ", stored by the game itself and left so: " << tried << "\n";
}

// What covers now has no storage place: it is gone after the next load, and then nobody may be bare
void bare_after_a_load(Who w, const Wardrobe& x)
{
    const std::string me = std::string("joined-bare-") + called(w);
    const bool her = w == Who::Lucia;
    const auto checks_out = [&](Rig& r, const std::string& what) {
        const State s = after_a_start(r);
        r.expect(lower(shown(s)) && (!her || upper(shown(s))), what + ": covered after a start");
    };
    uint32_t k = 0, pants = 0, top = 0, other_top = 0, u = 0, under = 0; // pants: always loaded in these tests, k needs a place and has none
    { Rig r(me + "-pick"); r.settle(); k = brought(r, w, "Pants"); top = brought(r, w, "T-shirts and tops");
      // pieces of the game's own shops: of these the hash list knows the slot, so another one takes their place
      const auto shop = [&](const char* kind, uint32_t like) { for (uint32_t i = 0; i < items_index.size(); ++i) { const auto it = items_index.at(i);
          if (it.kind_name == kind && !it.probably && it.id != like && !table.is_child(it.id) && !table.is_own(w, it.id) && table.item_slot(w, it.id) == r.s->pick(w, like).entry.slot && ace::hash::place_need(&items_index, table, w, it.id) == ace::hash::Need::No) return it.id; } return 0u; };
      pants = shop("Pants", k); other_top = shop("T-shirts and tops", top);
      u = brought(r, w, "Underwear and bikini bottoms"); under = shop("Underwear and bikini bottoms", u);
      r.expect(k && pants && top && other_top && u && under, "pieces to try: " + ace::hash::hex(k) + " " + ace::hash::hex(pants) + " " + ace::hash::hex(top) + " " + ace::hash::hex(other_top)); }
    const auto with = [&](std::vector<uint32_t> l, uint32_t ready) { return [=](World& g) { wears(w, l, true)(g); if (ready) g.pinned.insert(ready); }; };
    { // pants in place of pants
        Rig r(me + "-pants", with({pants, kBra}, pants)); r.settle();
        (void)r.s->put_on(w, r.s->pick(w, k)); yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(k) && !in(r.now().places, k), "on, without a place: " + all(r.s->reply()));
        r.expect(said(r.s->reply(), "Underwear goes on"), "says that underwear goes on: " + all(r.s->reply()));
        // something else afterwards is no reason to say no
        (void)r.s->put_on(w, r.s->pick(w, x.shoes[1])); yes(r);
        r.expect(r.s->reply().how == How::Done, "shoes after that: " + all(r.s->reply()));
        r.rules("pants"); r.g.pinned.erase(pants); checks_out(r, "pants");
    }
    if (her) { // a top in place of a top, and nothing under it
        Rig r(me + "-top", with({kShorts, other_top}, other_top)); r.settle();
        (void)r.s->put_on(w, r.s->pick(w, top)); yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(top) && !r.shows(other_top), "a top is on: " + all(r.s->reply()));
        checks_out(r, "top");
    }
    { // underwear in place of underwear: there is no second one beside it, so no
        Rig r(me + "-underwear", with({under, kBra}, under)); r.settle();
        const State before = r.now();
        (void)r.s->put_on(w, r.s->pick(w, u)); yes(r);
        r.expect(r.s->reply().how == How::Failed && said(r.s->reply(), "nothing would cover"), "says why not: " + all(r.s->reply()));
        r.alike_now(before, "nothing changed");
    }
    { // a code or an outfit of the player's
        Rig r(me + "-change", wears(w, {kShorts, kBra}, true)); r.settle();
        (void)r.s->change(w, [k](const State& now, ace::hash::Earlier) {
            Planned p; p.ok = true; p.after = now; p.load.push_back({k}); p.will_not_stay.push_back(k);
            KitList& l = p.after.find(kWornRecord)->kits; std::erase_if(l, [](Kit q) { return q.id == kShorts; }); l.push_back({k}); return p; }, "Change");
        yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(k), "the change is on: " + all(r.s->reply()));
        checks_out(r, "change");
    }
    for (const bool page : {false, true}) { // what is under it has no storage place, and covers only as long as it is there
        Rig r(me + "-off-" + std::to_string(page), with(page ? std::vector<uint32_t>{kShorts, under, kBra} : std::vector<uint32_t>{under, kBra}, under)); r.settle();
        if (!page) r.does(r.s->put_on(w, r.s->pick(w, kShorts)), "shorts");
        (void)r.s->put_on(w, r.s->pick(w, u)); yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(u) && r.shows(kShorts) && !in(r.now().places, u), "under the shorts it may go on: " + all(r.s->reply()));
        const State before = r.now();
        if (page) (void)r.s->remove(w, {kShorts}); else (void)r.s->take_off(w, kShorts);
        yes(r);
        r.expect(r.s->reply().how == How::Done && !r.shows(kShorts) && lower(shown(r.now())), "the shorts are off: " + all(r.s->reply()));
        if (page) { (void)r.s->undo(w); yes(r); r.alike_now(before, "undo"); (void)r.s->remove(w, {kShorts}); yes(r); }
        r.rules("off"); r.g.pinned.erase(under); checks_out(r, "taken off");
    }
    int people_tried = 0;
    for (const Person& p : people()) if (p.who == w && p.has(kPClothes) && p.model_key && people_tried < 4) { // a person's clothes
        Rig r(me + "-person" + std::to_string(people_tried), wears(w, {kShorts, kBra}, true)); r.settle();
        if (!r.s->offered(p)) continue;
        (void)r.s->become(w, std::string(p.id), kClothes); yes(r);
        if (r.s->reply().how != How::Done) continue;
        ++people_tried;
        checks_out(r, std::string(p.id));
    }
    Rig r(me + "-people"); r.expect(people_tried > 0, "people with clothes to try");
}

// In some saves a piece of an outfit is stored where the game keeps the worn hat. Ace says what the hat costs before it goes on
void hat_over_a_piece(Who w, const Wardrobe& x, const std::string& his_person)
{
    struct Case { const std::vector<uint32_t>* l; int place; };
    for (const Case& c : {Case{&x.caps, 0}, Case{&x.glasses, 1}, Case{&x.phones, 22}}) {
        if (c.l->empty()) continue;
        const uint32_t old = x.shirts.back(), hat = c.l->front();
        Rig r(std::string("joined-hat-") + called(w) + std::to_string(c.place), [&](World& g) {
            wears(w, {kShorts, kBra})(g); g.pinned.insert(hat);
            g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(c.place)] = old;
            for (const uint32_t slot : {kWornRecord, 0xfefd631du}) g.record(w, slot).push_back({old});
            g.body().push_back({old}); g.sync_places();
        });
        r.settle();
        const State before = r.now();
        (void)r.s->put_on(w, r.s->pick(w, hat)); r.finish();
        r.expect(r.s->reply().how == How::Asking && said(r.s->reply(), "storage place of " + r.s->name(w, old)) && said(r.s->reply(), "gone from 2 outfits after the next load"), "asks and says what it costs: " + all(r.s->reply()));
        r.s->answer(false); r.finish();
        r.alike_now(before, "no: nothing changes");
        (void)r.s->put_on(w, r.s->pick(w, hat)); yes(r);
        r.expect(r.s->reply().how == How::Done && r.now().places[static_cast<std::size_t>(c.place)] == hat, "yes: it is on: " + all(r.s->reply()));
        (void)r.s->undo(w); yes(r);
        const int to = place_of(r.now(), old);
        r.expect(r.s->reply().how == How::Done && !r.shows(hat) && ((to > 1 && to < 22) || said(r.s->reply(), "gone after the next load: " + r.s->name(w, old))), "undo: the piece has a place of its own, or Ace says that it has none: " + all(r.s->reply()));
        r.rules("hat");
        if (to > 1) r.expect(in_outfit(after_a_start(r), old), "and is there after a start");
    }
    if (x.caps.empty()) return;
    Rig r(std::string("joined-hat-head-") + called(w), [&](World& g) { wears(w, {kShorts, kBra})(g); g.pinned.insert(x.caps.front()); });
    r.settle();
    r.does(r.s->become(w, his_person, kFace | kHair), "somebody's face");
    uint32_t head = 0; // a head, or whatever else of the look is stored and can't be missing
    for (int i = 2; i < 22; ++i) if (const uint32_t k = r.now().places[static_cast<std::size_t>(i)]; k && !head && is_core(w, k)) head = k;
    r.expect(head != 0, "a piece of the face is stored:" + [&] { std::string t; for (uint32_t k : r.now().places) if (k) t += " " + ace::hash::hex(k); return t; }());
    auto& places = r.g.chars[static_cast<int>(w)].places;
    for (auto& p : places) if (p == head) p = 0;
    places[0] = head; r.first_places[static_cast<int>(w)][0] = head; r.g.sync_places(); r.run(1'500);
    const State before = r.now();
    (void)r.s->put_on(w, r.s->pick(w, x.caps.front())); r.finish();
    r.expect(r.s->reply().how == How::Failed && said(r.s->reply(), "the look needs it"), "no hat instead of a head: " + all(r.s->reply()));
    r.alike_now(before, "and nothing changed");
}

// Another program holds a file of Undo for a moment. That is no full disk
void a_held_file(Who w, const Wardrobe& x)
{
    for (const bool for_good : {false, true}) {
        Rig r(std::string("joined-held-") + called(w) + std::to_string(for_good), wears(w, {kShorts, kBra}));
        r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        const State before = r.now();
        std::vector<HANDLE> held;
        std::vector<fs::path> next; // the files the next step will move into place: there already, and somebody reads them
        for (auto& e : fs::recursive_directory_iterator(r.folder)) if (e.is_regular_file()) {
            next.push_back(e.path());
            std::string n = e.path().filename().string();
            if (const auto at = n.find_first_of("0123456789"); at != std::string::npos) { std::size_t end = at; while (end < n.size() && std::isdigit(static_cast<unsigned char>(n[end]))) ++end;
                std::string number = std::to_string(std::stoul(n.substr(at, end - at)) + 1); number.insert(0, end - at > number.size() ? end - at - number.size() : 0, '0');
                next.push_back(e.path().parent_path() / (n.substr(0, at) + number + n.substr(end))); }
        }
        for (auto& f : next) if (const HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr); h != INVALID_HANDLE_VALUE) held.push_back(h);
        r.expect(!held.empty(), "there are files to hold");
        const auto let_go = [&] { for (HANDLE h : held) CloseHandle(h); held.clear(); };
        std::thread other;
        if (!for_good) other = std::thread([&] { std::this_thread::sleep_for(std::chrono::milliseconds(4'000)); let_go(); });
        (void)r.s->put_on(w, r.s->pick(w, x.shirts[1])); yes(r);
        if (other.joinable()) other.join();
        if (for_good) {
            r.expect(r.s->reply().how == How::Failed && said(r.s->reply(), "can't be written right now") && !said(r.s->reply(), "The disk is full"), "held all the time: no word of a full disk that isn't: " + all(r.s->reply()));
            r.alike_now(before, "and nothing changed");
        } else r.expect(r.s->reply().how == How::Done, "held for four seconds: it waits: " + all(r.s->reply()));
        let_go();
        r.rules("held");
    }
}

// "Saved." is a promise. Each of these four rules could be taken out and no test said so
void what_saved_means(Who w, const Wardrobe& x, const std::string& person)
{
    const std::string me = std::string("joined-promise-") + called(w);
    { // the player takes the new piece off in the game's own menu, then saves
        Rig r(me + "-off", wears(w, {kShorts, kBra})); r.settle();
        const uint32_t k = x.shirts[1];
        r.does(r.s->put_on(w, r.s->pick(w, k)), "a shirt");
        for (const uint32_t slot : ace::live::record_slots()) std::erase_if(r.g.record(w, slot), [&](Kit q) { return q.id == k; });
        std::erase_if(r.g.body(), [&](Kit q) { return q.id == k; });
        r.run(1'000); r.save();
        r.expect(r.s->status().news_text.find("the look has changed since") != std::string::npos, "the shirt is in no outfit any more: " + r.s->status().news_text);
    }
    for (const bool other : {false, true}) if (x.caps.size() > 1) { // another cap from the items menu, then saves
        Rig r(me + "-cap" + std::to_string(other), [&](World& g) { wears(w, {kShorts, kBra})(g); for (const uint32_t k : x.caps) g.pinned.insert(k); }); r.settle();
        (void)r.s->put_on(w, r.s->pick(w, x.caps[0])); yes(r);
        r.expect(r.s->reply().how == How::Done && r.now().places[0] == x.caps[0], "a cap is on: " + all(r.s->reply()));
        if (other) {
            std::erase_if(r.g.body(), [&](Kit q) { return q.id == x.caps[0]; });
            r.g.body().push_back({x.caps[1]});
            r.g.chars[static_cast<int>(w)].places[0] = x.caps[1]; r.g.sync_places();
        }
        r.run(1'000); r.save();
        const std::string news = r.s->status().news_text;
        r.expect(other ? news.find("the look has changed since") != std::string::npos : news.starts_with("Saved."), "the cap of the save is looked at: " + news);
    }
    { // an autosave is queued while the barber's haircut is still being taken out, and begins when Ace is done: it may hold only a part
        Rig r(me + "-between", wears(w, {kShorts, kBra})); r.settle();
        r.g.break_native(n::kRemoveRow, Bad::Zero);
        (void)r.s->become(w, person, kFace | kHair);
        const uint32_t head = head_ids(*find_person(w, person)).front();
        r.expect(r.until([&] { return in_outfit(r.now(), head) || r.s->reply().how == How::Asking; }, 90'000) && r.s->busy(), "the face is written, and it waits for the barber's list: " + all(r.s->reply()));
        r.g.saving_until = r.g.now + 12'000;
        r.finish(10'000);
        r.expect(r.s->reply().how == How::Done && r.g.now < r.g.saving_until, "it ends well while the save waits: " + all(r.s->reply()));
        r.g.mend(); r.run(200); ++r.g.saves; r.run(20'000);
        r.expect(r.s->status().unsaved && !r.s->status().news_text.starts_with("Saved."), "that save does not count: " + r.s->status().news_text);
        r.save();
        r.expect(r.s->status().news_text.starts_with("Saved."), "the next one does: " + r.s->status().news_text);
    }
    if (w == Who::Jason) return;
    uint32_t dress = 0, pants = 0; // she wears only a jumpsuit, and pants take its place
    { Rig r(me + "-pick"); r.settle(); pants = brought(r, w, "Pants");
      const auto slot = r.s->pick(w, pants).entry.slot;
      for (uint32_t i = 0; i < items_index.size() && !dress; ++i) if (const auto it = items_index.at(i); it.kind_name == "Dresses and jumpsuits" && !it.probably && !table.is_child(it.id) && table.item_slot(w, it.id) == slot) dress = it.id;
      r.expect(pants && dress, "pieces to try"); }
    Rig r(me + "-dress", [&](World& g) { wears(w, {dress})(g); g.pinned.insert(dress); }); r.settle();
    (void)r.s->put_on(w, r.s->pick(w, pants)); yes(r);
    r.expect(r.s->reply().how == How::Done && r.shows(pants) && !r.shows(dress), "the pants are on instead of the jumpsuit: " + all(r.s->reply()));
    r.expect(upper(r.g.body()) && said(r.s->reply(), "because nothing else surely covers"), "a bra goes on at once, and Ace says why: " + all(r.s->reply()));
}

// cs_catfish brings a piece with a child's tag: not offered, not asked for, and what only he wears can't be loaded
void not_looked_at()
{
    Rig r("joined-catfish"); r.settle();
    const Person* p = find_person(Who::Jason, "catfish");
    r.expect(p && p->model_key == 0x81d06b37b96821f6, "he is in the list of swap/");
    if (!p) return;
    r.expect(!r.s->offered(*p), "he is not offered");
    r.refuses(r.s->become(Who::Jason, "catfish", kFace | kHair), "may be a child's", "and can't be put on");
    const Pieces pieces(table, &items_index);
    r.expect(!pieces.of_model(p->model_key), "nobody asks him for clothes");
    r.expect(!pieces.can_load(0x38ca0701) && !pieces.can_load(0x461ad456) && pieces.can_load(0xaf883635), "what only he wears can't be loaded, what others wear too can");
    // out for a few hours for a hairstyle in his wardrobe, and back by decision. The hairstyle itself stays out
    const Person* rural = find_person(Who::Jason, "ped_2bd58839");
    r.expect(rural && rural->model_key == 0xbc385c3d47ec9e43 && r.s->offered(*rural) && pieces.of_model(rural->model_key), "Genpop Rural (M) #2 is offered, and Ace may ask for his clothes");
    for (const uint32_t k : {0x119e45bbu, 0x64845cc0u, 0x9fbfd433u, 0xdb860622u, 0x5f56b8dcu, 0xb84aa372u}) r.expect(pieces.can_load(k), "what only he wears can be loaded: " + ace::hash::hex(k));
    for (const uint32_t k : {0x4b7b8cddu, 0x4b6daa84u, 0x20b35510u}) r.expect(!pieces.can_load(k) && !r.s->pick(Who::Jason, k).ok() && !r.s->pick_hash(Who::Jason, ace::hash::Part::Hair, k, 0, 0, true).ok(), "the three hairstyles of a \"kids\" group stay out: " + ace::hash::hex(k));
    r.g.who = Who::Jason; r.run(2'000);
    for (const uint32_t k : {0x38ca0701u, 0xd2d5caf6u, 0xaf883635u}) {
        std::vector<uint64_t> asked;
        (void)r.s->put_on(Who::Jason, r.s->pick(Who::Jason, k)); yes(r);
        for (auto& [id, q] : r.g.requests) r.expect(!q.kits.contains(0x25fd1f01u), "his outfit is never loaded");
        (void)r.s->undo(Who::Jason); yes(r);
    }
    // the scan held six wardrobes back because of a23818c0, eyes on a list of children's pieces. Five of them belong to people of swap/
    Rig h("joined-held"); h.settle();
    h.g.who = Who::Lucia; h.run(2'000);
    std::set<uint64_t> held;
    std::vector<uint32_t> theirs{0x1422f2a4, 0x40080023, 0x8ed3742f, 0x9ecf52ce, 0x11a95c0c}; // the lists know nobody else Ace may ask for these
    for (const char* id : {"s_f_m_prison_guard_00", "s_f_x_lc_policedispatch_00", "ped_b870c20d", "s_f_x_kc_policeboat_00", "s_f_x_lc_policeambient_00"}) {
        const Person* q = find_person(Who::Lucia, id);
        h.expect(q && q->model_key, std::string(id) + " is in the list of swap/");
        if (!q) continue;
        held.insert(q->model_key);
        h.expect(!h.s->offered(*q) && !pieces.of_model(q->model_key), std::string(id) + " is not offered, and nobody asks for her clothes");
        h.refuses(h.s->become(Who::Lucia, id, kFace | kHair), "may be a child's", std::string(id) + " can't be put on");
        for (const auto* some : {&q->hair, &q->outfit}) for (Kit k : kits(*some)) theirs.push_back(k.id); // others wear these too
    }
    held.insert(0xf78bb15d0a04c78b);
    for (const uint64_t m : held) h.expect(!pieces.of_model(m), "never asked");
    for (int i = 0; i < 5; ++i) h.expect(!pieces.can_load(theirs[static_cast<std::size_t>(i)]), "what only they wear can't be loaded: " + ace::hash::hex(theirs[static_cast<std::size_t>(i)]));
    int on = 0;
    for (const uint32_t k : theirs) {
        const Pick p2 = h.s->pick(Who::Lucia, k);
        if (!p2.ok()) continue;
        (void)h.s->put_on(Who::Lucia, p2); yes(h);
        if (h.s->reply().how == How::Done) { ++on; (void)h.s->undo(Who::Lucia); yes(h); }
    }
    for (const uint64_t m : held) h.expect(!h.g.models_asked.contains(m), "her model is never asked for");
    h.expect(!h.g.models_asked.empty() && on, "others were asked instead");
}
// ---- What three checks found ----
Who other_of(Who w) { return w == Who::Lucia ? Who::Jason : Who::Lucia; }
std::string saved(Rig& r) { r.run(1'000); r.save(); return r.s->status().news_text; }
bool names(const std::string& t, Rig& r, Who w, uint32_t k) { return t.find(r.s->name(w, k)) != std::string::npos; }
void to(Rig& r, Who w) { r.g.who = w; r.run(3'000, 66); r.settle(); r.run(1'000); }
void empty_place(Rig& r, Who w, uint32_t k, uint32_t with = 0) { for (int i = 2; i < 22; ++i) if (auto& p = r.g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(i)]; p == k) p = with; r.g.sync_places(); r.run(1'000); }
bool in_look(const State& s, uint32_t k) { return has(s.find(kBaseLook)->kits, k) || has(s.find(kWornRecord)->kits, k); }

// a piece of the game's own shops that another one of its kind takes the place of, and that needs no storage place
uint32_t instead_of(Rig& r, Who w, uint32_t like)
{
    const auto kind = kind_of(like);
    for (uint32_t i = 0; i < items_index.size(); ++i) if (const auto it = items_index.at(i); it.kind_name == kind && !it.probably && it.id != like && !table.is_child(it.id) && !table.is_own(w, it.id) && table.item_slot(w, it.id) == r.s->pick(w, like).entry.slot && ace::hash::place_need(&items_index, table, w, it.id) == ace::hash::Need::No) return it.id;
    return 0;
}
// Two steps with full storage: underwear without a place, then pants without a place. Each alone still leaves something on after a load
void bare_after_two(Who w)
{
    const std::string me = std::string("joined-two-") + called(w);
    for (const char* second : {"Pants", "Shorts", "T-shirts and tops"}) {
        const bool top = second[0] == 'T';
        if (top && w == Who::Jason) continue;
        uint32_t under = 0, over = 0, now_on = 0;
        { Rig r(me + "-pick"); r.settle(); under = brought(r, w, top ? "Bras and bikini tops" : "Underwear and bikini bottoms"); over = brought(r, w, second);
          now_on = instead_of(r, w, over); }
        Rig r(me + "-" + second, [&](World& g) { wears(w, {now_on, top ? kShorts : kBra}, true)(g); g.pinned.insert(now_on); });
        r.settle();
        r.expect(under && over && now_on, "pieces to try");
        (void)r.s->put_on(w, r.s->pick(w, under)); yes(r);
        r.expect(r.s->reply().how == How::Done && !in(r.now().places, under), "underwear, without a place: " + all(r.s->reply()));
        (void)r.s->put_on(w, r.s->pick(w, over)); yes(r);
        r.expect(r.s->reply().how == How::Done && said(r.s->reply(), "Underwear goes on"), "then what covers it, and Ace puts on something that stays: " + all(r.s->reply()));
        r.rules("two steps"); r.g.pinned.erase(now_on);
        const State s = after_a_start(r);
        r.expect(top ? upper(shown(s)) : lower(shown(s)), std::string(second) + ": covered after a start");
    }
}

// The game takes the last free place while Ace is at work: the plan made then has to cover the body too
void bare_after_a_late_loss(Who w)
{
    uint32_t k = 0, now_on = 0;
    { Rig r(std::string("joined-late-pick-") + called(w)); r.settle(); k = brought(r, w, "Pants"); now_on = instead_of(r, w, k); r.expect(k && now_on, "pieces to try"); }
    int without = 0;
    for (const int64_t at : {100, 300, 600, 900, 1'200, 1'500, 1'800, 2'100}) {
        Rig r(std::string("joined-late-") + called(w) + std::to_string(at), [&](World& g) { wears(w, {now_on, kBra}, true)(g); g.pinned.insert(now_on); g.chars[static_cast<int>(w)].places[14] = 0; g.sync_places(); });
        r.settle();
        r.foreign[static_cast<int>(w)].erase(0u);
        (void)r.s->put_on(w, r.s->pick(w, k));
        const int64_t from = r.g.now;
        r.until([&] { return r.g.now - from >= at; }, at + 1);
        auto& p = r.g.chars[static_cast<int>(w)].places[14];
        if (!r.s->busy() || p) continue;
        p = 0x74747474; r.g.sync_places();
        yes(r); yes(r);
        if (r.s->reply().how != How::Done) continue;
        without += !in(r.now().places, k);
        r.expect(in(r.now().places, k) || said(r.s->reply(), "gone after the next load"), "says what is lost: " + all(r.s->reply()));
        r.g.pinned.erase(now_on);
        r.expect(lower(shown(after_a_start(r))), "taken after " + std::to_string(at) + " ms: covered after a start");
    }
    Rig r(std::string("joined-late-") + called(w)); r.expect(without > 0, "the place was taken in time at least once");
}

// A cap or glasses that only another saved outfit has: they go on, and what they cost is asked. From the catalog, and with a code
void hat_of_another_outfit(Who w, const Wardrobe& x)
{
    for (const bool code : {false, true}) for (const bool full : {false, true}) {
        const uint32_t hat = x.caps.front(), old = x.shirts.back(), with_hat = 0x44a72b72;
        Rig r(std::string("joined-other-hat-") + called(w) + std::to_string(code) + std::to_string(full), [&](World& g) {
            wears(w, {kShorts, kBra})(g); g.pinned.insert(hat); g.pinned.insert(old);
            for (const uint32_t k : {kShorts, kBra, hat}) g.record(w, with_hat).push_back({k});
            if (!full) return;
            g.chars[static_cast<int>(w)].places[0] = old;
            g.record(w, 0xfefd631du).push_back({old});
            g.sync_places();
        });
        r.settle();
        const State before = r.now();
        const auto put = [&] {
            if (!code) return (void)r.s->put_on(w, r.s->pick(w, hat));
            State from = before; from.active = with_hat;
            const ace::share::Lists lists{table, &items_index};
            const auto text = ace::share::export_outfit(lists, from, {});
            r.expect(text.done, "the outfit as a code: " + text.sentence);
            (void)r.s->change(w, [o = ace::share::look_at(table, text.code).outfit](const State& now, ace::hash::Earlier kept) {
                const auto p = ace::share::plan_outfit({table, &items_index}, now, o, {.kept = kept});
                return Planned{p.can == ace::share::Can::Yes, std::string(p.problem), p.change.after, p.change.load, p.change.will_not_stay, p.kept, p.lines, p.change.carry};
            }, "Outfit code");
        };
        put(); r.finish();
        if (full) {
            r.expect(r.s->reply().how == How::Asking && said(r.s->reply(), "storage place of " + r.s->name(w, old)), "asks and says what it costs: " + all(r.s->reply()));
            r.s->answer(false); r.finish();
            r.alike_now(before, "no: nothing changes");
            put();
        }
        yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(hat), "it is on: " + all(r.s->reply()));
        r.expect(!full || r.now().places[0] == hat, "and the game keeps it in its own place");
        r.rules("a hat of another outfit");
    }
}

// Ace's list knows no layer for some thousand hats, glasses and headphones. Then their kind says where the game keeps them
void hat_without_a_layer(Who w, const Wardrobe& x)
{
    struct Case { const char* kind; int place; };
    int tried = 0;
    for (const Case& c : {Case{"Hats and caps", 0}, Case{"Glasses", 1}, Case{"Headphones", 22}}) {
        uint32_t hat = 0;
        { Rig r(std::string("joined-layer-pick-") + called(w), wears(w, {kShorts, kBra})); r.settle();
          const auto goes = [&](uint32_t k) { const bool had = r.g.pinned.contains(k); r.g.pinned.insert(k); const bool now = r.s->can_go_on(w, k).now; if (!had) r.g.pinned.erase(k); return now; };
          for (uint32_t i = 0; i < items_index.size() && !hat; ++i) if (const auto it = items_index.at(i); it.kind_name == c.kind && !it.probably && !table.layer(it.id).id && !table.is_child(it.id) && it.label != ace::items::Label::cannot && (!it.who || it.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason)) && r.s->pick(w, it.id).ok() && goes(it.id)) hat = it.id; }
        if (!hat) continue;
        ++tried;
        const uint32_t old = x.shirts.back();
        Rig r(std::string("joined-layer-") + called(w) + std::to_string(c.place), [&](World& g) {
            wears(w, {kShorts, kBra})(g); g.pinned.insert(hat);
            g.chars[static_cast<int>(w)].places[static_cast<std::size_t>(c.place)] = old;
            for (const uint32_t slot : {kWornRecord, 0xfefd631du}) g.record(w, slot).push_back({old});
            g.body().push_back({old}); g.sync_places();
        });
        r.settle();
        const Can can = r.s->can_go_on(w, hat);
        r.expect(can.now && can.again, std::string(c.kind) + " " + ace::hash::hex(hat) + ": the card says that it has to go on again after a load: " + can.why);
        const State before = r.now();
        (void)r.s->put_on(w, r.s->pick(w, hat)); r.finish();
        r.expect(r.s->reply().how == How::Asking && said(r.s->reply(), "storage place of " + r.s->name(w, old)), "asks and says what it costs: " + all(r.s->reply()));
        r.s->answer(false); r.finish();
        r.alike_now(before, "no: nothing changes");
        (void)r.s->put_on(w, r.s->pick(w, hat)); yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(hat) && said(r.s->reply(), "on again in the items menu"), "on, and Ace says what to do after a load: " + all(r.s->reply()));
        r.expect(!in_outfit(r.now(), hat), "and it is in no outfit, as the game does it");
        r.rules("a hat without a layer");
    }
    Rig r(std::string("joined-layer-") + called(w)); r.expect(tried >= 2, "hats, glasses and headphones to try: " + std::to_string(tried));
}

// "Saved." is about everything in the save: both characters, every save, and pieces that Ace has not put on
void all_that_is_saved(Who w, const Wardrobe& x, const Wardrobe& his)
{
    const std::string me = std::string("joined-all-") + called(w);
    const Who o = other_of(w);
    const auto both = [w, o](World& g) { wears(o, {kShorts, kBra})(g); wears(w, {kShorts, kBra})(g); };
    for (const bool between : {false, true}) { // the character of the step before
        Rig r(me + "-both" + std::to_string(between), both); r.settle();
        const uint32_t k = x.shirts[1];
        r.does(r.s->put_on(w, r.s->pick(w, k)), "a shirt");
        if (between) { const std::string n = saved(r); r.expect(n.starts_with("Saved."), "all is there: " + n); }
        empty_place(r, w, k);
        to(r, o);
        r.does(r.s->put_on(o, r.s->pick(o, his.shoes[1])), "shoes for the other one");
        const std::string n = saved(r);
        r.expect(!n.starts_with("Saved.") && names(n, r, w, k) && n.find(w == Who::Lucia ? "(Lucia)" : "(Jason)") != std::string::npos && n.find("gone after the next load") != std::string::npos, "whose piece is lost: " + n);
        to(r, w);
        r.does(r.s->put_on(w, r.s->pick(w, k)), "on again, as Ace says");
        const std::string m = saved(r);
        r.expect(m.starts_with("Saved."), "now it is: " + m);
        r.expect(in_outfit(after_a_start(r), k), "it is there after a start");
    }
    { // stored, but not whole, for the one who isn't played
        Rig r(me + "-half", [&](World& g) { both(g); g.real_pieces(); }); r.settle();
        const uint32_t k = x.shirts[1];
        r.does(r.s->put_on(w, r.s->pick(w, k)), "a shirt");
        const int at = place_of(r.now(), k);
        auto d = r.g.catalogue_def(k);
        for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
        r.expect(at > 1, "it is stored"); if (at < 0) return;
        r.g.set_stored_def(w, at, d);
        to(r, o);
        r.does(r.s->put_on(o, r.s->pick(o, his.shoes[1])), "shoes for the other one");
        const std::string n = saved(r);
        r.expect(!n.starts_with("Saved.") && names(n, r, w, k) && n.find("not stored completely") != std::string::npos, "it may not show after a restart: " + n);
    }
    { // only a later save loses it, and no action comes before that save
        Rig r(me + "-later", both); r.settle();
        const uint32_t k = x.shirts[1];
        r.does(r.s->put_on(w, r.s->pick(w, k)), "a shirt");
        const std::string first = saved(r); r.expect(first.starts_with("Saved."), "the first save has it: " + first);
        const int news = r.s->status().news;
        r.run(90'000, 66); r.save();
        r.expect(r.s->status().news == news, "a save with nothing new says nothing: " + r.s->status().news_text);
        empty_place(r, w, k);
        const std::string n = saved(r);
        r.expect(r.s->status().news > news && !n.starts_with("Saved.") && names(n, r, w, k), "a later save that loses it is noticed: " + n);
        const int told = r.s->status().news;
        r.run(5'000); r.save();
        r.expect(r.s->status().news == told, "said once, not after every save");
    }
    for (const uint32_t k : {x.hair[0], x.shirts.back()}) for (const uint32_t with : {0u, 0x9305fdd5u}) { // stored by another tool, long before
        Rig r(me + "-foreign" + ace::hash::hex(k) + std::to_string(with != 0), [&](World& g) {
            both(g); g.chars[static_cast<int>(w)].places[12] = k; g.record(w, k == x.hair[0] ? kBaseLook : kWornRecord).push_back({k}); g.body().push_back({k}); g.pinned.insert(k); g.sync_places(); });
        r.settle(); r.run(1'000);
        r.foreign[static_cast<int>(w)].erase(k); // the game takes it itself
        empty_place(r, w, k, with);
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "something small");
        const std::string n = saved(r);
        r.expect(!n.starts_with("Saved.") && names(n, r, w, k), "not Ace's piece, and all the same it will be gone: " + n);
    }
    { // a piece of an earlier step loses its place before the next step
        Rig r(me + "-earlier", both); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        empty_place(r, w, x.shoes[1]);
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "then something else");
        const std::string n = saved(r);
        r.expect(!n.starts_with("Saved.") && names(n, r, w, x.shoes[1]), "the shoes will be gone: " + n);
    }
    { // another save is loaded: "Saved." was about the look before
        Rig r(me + "-load", both); r.settle(); r.save();
        const Saved old = r.g.last_save;
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        const std::string n = saved(r); r.expect(n.starts_with("Saved."), "saved: " + n);
        const int news = r.s->status().news;
        r.load(old, false);
        r.expect(r.s->status().news_text.empty() && r.s->status().news > news, "after the load it is gone: " + r.s->status().news_text);
    }
}

// Normal play: nothing is lost, so no save may bring a warning
void quiet_in_normal_play(Who w, const Wardrobe& x, const Wardrobe& his, const std::string& person)
{
    const Who o = other_of(w);
    Rig r(std::string("joined-quiet-") + called(w), [&](World& g) {
        for (const Who c : {o, w}) { wears(c, {kShorts, kBra})(g); const uint32_t own = (c == w ? x : his).shoes[0]; g.record(c, kWornRecord).push_back({own}); g.bodies[static_cast<int>(c)].push_back({own}); g.chars[static_cast<int>(c)].places[5] = own; }
        // in real saves some pieces that the lists take for ones that need a place have none, and are there after every load
        g.record(w, kWornRecord).push_back({x.shirts.back()}); g.body().push_back({x.shirts.back()}); g.pinned.insert(x.shirts.back());
        for (const uint32_t k : x.caps) g.pinned.insert(k);
        g.sync_places(); });
    r.settle();
    int said_so = 0;
    const auto look_at = [&](const std::string& when) { const std::string n = saved(r); said_so += n.starts_with("Saved."); r.expect(n.empty() || n.starts_with("Saved."), when + ": quiet: " + n); r.expect(r.s->status().dont_save.empty(), when + ": no alarm: " + r.s->status().dont_save); };
    look_at("nothing done");
    r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes"); look_at("shoes");
    r.does(r.s->put_on(w, r.s->pick(w, x.ink[1])), "a tattoo or make-up"); look_at("ink");
    r.does(r.s->become(w, person, kFace | kHair), "a person's face"); look_at("a person");
    to(r, o); look_at("the other character");
    r.does(r.s->put_on(o, r.s->pick(o, his.shirts[1])), "a shirt"); look_at("a shirt");
    to(r, w); look_at("back again");
    (void)r.s->put_on(w, r.s->pick(w, x.caps[0])); yes(r); look_at("a cap");
    std::erase_if(r.g.body(), [&](Kit q) { return q.id == x.caps[0]; }); r.run(1'000); // the player takes it off
    { r.save(); const std::string n = r.s->status().news_text; r.expect(n.find("gone after the next load") == std::string::npos, "the cap taken off: " + n); }
    r.does(r.s->undo(w), "undo of the cap, or past it"); look_at("undo");
    r.does(r.s->undo(w), "undo"); look_at("undo again");
    r.load(r.g.last_save, false); look_at("after a load");
    r.load(r.g.last_save, true); look_at("after a start");
    r.expect(said_so >= 6, "it did say Saved.: " + std::to_string(said_so));
}

// What Undo brings back needs a place again, or Ace says that it has none
void undo_and_places(Who w, const Wardrobe& x)
{
    const std::string me = std::string("joined-undo-") + called(w);
    const int c = static_cast<int>(w);
    const auto own = [&](World& g) { wears(w, {kShorts, kBra, x.shoes[0]})(g); g.chars[c].places[5] = x.shoes[0]; g.sync_places(); };
    for (const int off : {0, 1}) for (const uint32_t with : {0u, 0x9305fdd5u}) for (const bool room : {true, false}) { // his own stored shoes: taken off, their place is lost, undo
        Rig r(me + "-shoes" + std::to_string(off) + std::to_string(with != 0) + std::to_string(room), own); r.settle(); r.run(900);
        (void)r.s->wearing(w);
        if (off == 0) (void)r.s->remove(w, {x.shoes[0]}); else (void)r.s->clothes_off(w);
        yes(r);
        if (r.s->reply().how != How::Done) { r.expect(false, "off: " + all(r.s->reply())); continue; }
        r.foreign[c].erase(x.shoes[0]);
        empty_place(r, w, x.shoes[0], with ? with : 0u);
        if (!room) { fill(r, w); if (!with) for (auto& p : r.g.chars[c].places) if (p == 0) p = 0x72007200; r.g.sync_places(); r.run(500); }
        (void)r.s->undo(w);
        yes(r);
        const std::string t = all(r.s->reply());
        const int at = place_of(r.now(), x.shoes[0]);
        r.expect(r.s->reply().how == How::Done && r.shows(x.shoes[0]), "the shoes are back: " + t);
        r.expect(at > 1 || names(t, r, w, x.shoes[0]), "with a place, or named: " + t);
        if (room) r.expect(at > 1 && at < 22, "there is room, so they have a place: " + t);
        const std::string n = saved(r);
        r.expect(at > 1 ? n.starts_with("Saved.") : names(n, r, w, x.shoes[0]) && !n.starts_with("Saved."), "after the save: " + n);
        r.expect(in_outfit(after_a_start(r), x.shoes[0]) == (at > 1), "and that is so after a start");
    }
    for (const bool room : {true, false}) for (const bool undo : {false, true}) { // Ace's own first shoes: other ones on, the first ones' place is taken, and they come back
        Rig r(me + "-first" + std::to_string(room) + std::to_string(undo), wears(w, {kShorts, kBra})); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        const int a = place_of(r.now(), x.shoes[1]);
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[2])), "other shoes");
        r.expect(a > 1 && !r.shows(x.shoes[1]), "in place of the first ones"); if (a < 0) return;
        const int b = place_of(r.now(), x.shoes[2]);
        if (a != b) r.g.chars[c].places[static_cast<std::size_t>(a)] = 0x9305fdd5;
        if (!room) fill(r, w);
        r.g.sync_places(); r.run(1'000);
        if (undo) (void)r.s->undo(w); else (void)r.s->take_off(w, x.shoes[2]);
        yes(r);
        const int at = place_of(r.now(), x.shoes[1]);
        r.expect(r.s->reply().how == How::Done && !r.shows(x.shoes[2]), "off: " + all(r.s->reply()));
        if (r.shows(x.shoes[1])) r.expect(at > 1 && at < 22, "the first ones are back, with a place: " + all(r.s->reply()));
        const std::string n = saved(r); r.expect(n.starts_with("Saved."), "saved: " + n);
    }
    for (const int left : {0, 1}) { // Ace's old hair gave its place free, and the game takes it. The new hair frees one in any case
        Rig r(me + "-hair" + std::to_string(left), wears(w, {kShorts, kBra})); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.hair[0])), "hair");
        const int a = place_of(r.now(), x.hair[0]);
        r.does(r.s->put_on(w, r.s->pick(w, x.hair[1])), "other hair");
        r.expect(a > 1 && a < 22, "the first one was stored"); if (a < 0) return;
        auto& pl = r.g.chars[c].places;
        if (!pl[static_cast<std::size_t>(a)]) pl[static_cast<std::size_t>(a)] = 0x9305fdd5;
        int free = 0;
        for (int i = 2; i < 22; ++i) if (auto& p = pl[static_cast<std::size_t>(i)]; !p && ++free > left) p = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u;
        r.g.sync_places(); r.run(1'000);
        const bool moved = pl[static_cast<std::size_t>(a)] == 0x9305fdd5;
        (void)r.s->undo(w); r.finish();
        r.expect(!moved || r.s->reply().how == How::Done, "no question, there is a place: " + all(r.s->reply()));
        yes(r);
        const int at = place_of(r.now(), x.hair[0]);
        r.expect(at > 1 && at < 22 && r.shows(x.hair[0]), "the old hair has a place again: " + all(r.s->reply()));
        const std::string n = saved(r); r.expect(n.starts_with("Saved."), "and is saved: " + n);
        r.expect(in_look(after_a_start(r), x.hair[0]), "it is there after a start");
    }
    { // nothing free at all, not even by Undo itself: it asks, and names the piece
        Rig r(me + "-ask", own); r.settle(); r.run(900);
        (void)r.s->wearing(w); (void)r.s->remove(w, {x.shoes[0]}); yes(r);
        r.foreign[c].erase(x.shoes[0]); empty_place(r, w, x.shoes[0], 0x9305fdd5); fill(r, w); r.run(500);
        const State before = r.now();
        (void)r.s->undo(w); r.finish();
        r.expect(r.s->reply().how == How::Asking && said(r.s->reply(), r.s->name(w, x.shoes[0])), "asks before it brings back what can't be saved: " + all(r.s->reply()));
        r.s->answer(false); r.finish(); r.alike_now(before, "no: nothing changes");
    }
    { // agreed to once, off, and back with Undo: it is said again
        Rig r(me + "-again", wears(w, {kShorts, kBra}, true)); r.settle();
        const uint32_t k = x.shoes[1];
        (void)r.s->put_on(w, r.s->pick(w, k)); yes(r);
        r.expect(r.s->reply().how == How::Done && !in(r.now().places, k), "on without a place: " + all(r.s->reply()));
        r.run(1'000); r.save();
        (void)r.s->put_on(w, r.s->pick(w, x.shoes[2])); yes(r);
        r.expect(r.s->reply().how == How::Done && !r.shows(k), "another one instead: " + all(r.s->reply()));
        (void)r.s->undo(w); yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(k) && said(r.s->reply(), "one after the next load") && names(all(r.s->reply()), r, w, k), "back, and Undo says that it can't be saved: " + all(r.s->reply()));
        const std::string n = saved(r);
        r.expect(!n.starts_with("Saved.") && names(n, r, w, k), "and so does the save: " + n);
        r.expect(!in_outfit(after_a_start(r), k), "it is really gone");
    }
    { // the game changes a place that the step never touched: Undo leaves it alone
        Rig r(me + "-untouched", [&](World& g) { own(g); g.chars[c].places[7] = 0x65676569; g.sync_places(); }); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shirts[1])), "a shirt");
        r.foreign[c].erase(0x65676569u); r.g.chars[c].places[7] = 0; r.g.sync_places(); r.run(1'000);
        r.does(r.s->undo(w), "undo");
        r.expect(r.now().places[7] == 0, "what the game has taken out stays out");
    }
    for (const bool hair : {false, true}) { // all places full: the place of his own shoes, or of his own hair under another one, is not given away
        const uint32_t own_one = hair ? x.hair[0] : x.shoes[0];
        const std::size_t at = hair ? 12 : 5;
        Rig r(me + "-reserved" + std::to_string(hair), [&](World& g) {
            wears(w, {kShorts, kBra}, true)(g); g.pinned.insert(own_one); g.pinned.insert(x.hair[1]);
            g.record(w, hair ? kBaseLook : kWornRecord).push_back({own_one}); g.body().push_back({own_one}); g.chars[c].places[at] = own_one; if (hair) g.chars[c].places[13] = 0; g.sync_places(); }); r.settle(); r.run(900);
        r.foreign[c].erase(0u);
        if (hair) (void)r.s->put_on(w, r.s->pick(w, x.hair[1])); else { (void)r.s->wearing(w); (void)r.s->remove(w, {own_one}); }
        yes(r);
        r.expect(r.s->reply().how == How::Done && !r.shows(own_one), "his own one is off: " + all(r.s->reply()));
        (void)r.s->put_on(w, r.s->pick(w, x.watches[1])); yes(r);
        r.expect(r.now().places[at] == own_one, "its place is still its own: " + all(r.s->reply()));
        r.rules("reserved");
    }
}

// Undo goes on when the player has done the last step back himself, and a stopped Undo still knows how far it goes
void undo_goes_on(Who w, const Wardrobe& x)
{
    const std::string me = std::string("joined-past-") + called(w);
    const int c = static_cast<int>(w);
    for (const bool restart : {false, true}) if (!x.caps.empty()) {
        Rig r(me + std::to_string(restart), [&](World& g) { wears(w, {kShorts, kBra})(g); g.pinned.insert(x.caps[0]); }); r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, x.hair[1])), "hair");
        (void)r.s->put_on(w, r.s->pick(w, x.caps[0])); yes(r);
        std::erase_if(r.g.body(), [&](Kit q) { return q.id == x.caps[0]; }); r.g.chars[c].places[0] = 0; r.g.sync_places(); r.run(2'000);
        if (restart) { r.save(); r.load(r.g.last_save, false); r.run(1'000); }
        (void)r.s->undo(w); yes(r);
        if (r.shows(x.hair[1])) { r.expect(said(r.s->reply(), "Press Undo again"), "the cap is off already, and Ace says how to go on: " + all(r.s->reply())); (void)r.s->undo(w); yes(r); }
        r.expect(r.s->reply().how == How::Done && !r.shows(x.hair[1]), "the hair is undone too: " + all(r.s->reply()));
        State now = r.now(), want = first; for (const std::size_t i : {0u, 1u, 22u}) now.places[i] = want.places[i];
        r.expect(alike(now, want), "all as before:" + differs(now, want));
        r.expect(!r.s->status().can_undo, "and nothing is left to undo");
    }
    for (const bool stop : {false, true}) { // the stored hair can't show after a load, so Undo goes back to before it, in one go
        Rig r(me + "-deep" + std::to_string(stop), [&](World& g) { wears(w, {kShorts, kBra})(g); g.real_pieces(); }); r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, x.hair[1])), "hair"); r.does(r.s->put_on(w, r.s->pick(w, x.ink[1])), "ink"); r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        r.save();
        Saved s = r.g.last_save;
        for (int i = 0; i < kPlaces; ++i) if (auto& f = s.defs[c][i]; f.id == x.hair[1]) for (auto& v : f.vers) v.tex_a = v.tex_b = v.material = 0;
        r.g.gives_back = false; r.load(s, true); r.run(120'000, 100);
        if (stop) { (void)r.s->undo(w); r.run(33); r.s->cancel(); yes(r); r.expect(r.s->reply().how == How::Failed, "stopped: " + all(r.s->reply())); r.run(1'000); }
        (void)r.s->undo(w); yes(r);
        r.expect(r.s->reply().how == How::Done && alike(r.now(), first), "back to before the hair: " + all(r.s->reply()) + differs(r.now(), first));
        r.expect(said(r.s->reply(), "What you put on after that is off too"), std::string(stop ? "after a stopped one it still says" : "it says") + " that it goes further: " + all(r.s->reply()));
    }
}

// Files of Undo that can't be read at the start, or not written before a change
void undo_files(Who w, const Wardrobe& x)
{
    for (const char* what : {"before", "after", "base", "step"}) { // only one of the four files of a step can't be written: then nothing may change
        Rig r(std::string("joined-write-") + called(w) + what, wears(w, {kShorts, kBra})); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        const State before = r.now();
        fs::path of;
        int last = 0;
        for (auto& e : fs::recursive_directory_iterator(r.folder)) if (const std::string n = e.path().filename().string(); n.ends_with("-step.txt")) { last = std::max(last, std::stoi(n)); of = e.path().parent_path(); }
        r.expect(last > 0, "the files of the first step"); if (!last) return;
        char n[32]; std::snprintf(n, sizeof n, "%06d-%s.txt", last + 1, what);
        fs::create_directories(of / n / "in the way"); // a file can't take the place of a folder
        (void)r.s->put_on(w, r.s->pick(w, x.shirts[1])); yes(r);
        r.expect(r.s->reply().how == How::Failed, std::string("without \"") + what + "\" there is no way back: " + all(r.s->reply()));
        r.alike_now(before, "so nothing changed");
        fs::remove_all(of / n);
    }
    for (const std::string damage : {"", "-before.txt", "-step.txt"}) { // one number in a file is another one, and its end is still there: that step must not be used
        Rig r(std::string("joined-sum-") + called(w), wears(w, {kShorts, kBra})); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes"); r.save();
        const Saved s = r.g.last_save;
        r.s->end_disk();
        int changed = 0;
        for (auto& e : fs::recursive_directory_iterator(r.folder)) if (const std::string of = damage.empty() ? "-before.txt" : damage; e.path().filename().string().ends_with(of)) {
            std::string t; { std::ifstream in(e.path(), std::ios::binary); t.assign(std::istreambuf_iterator<char>(in), {}); }
            if (const auto mine = t.find("\nmine "); of == "-step.txt" && mine != std::string::npos) { t[mine + 6] = t[mine + 6] == '7' ? '6' : '7'; ++changed; }
            else for (std::size_t at = 0; at + 8 <= t.size(); ++at) if (std::string k = t.substr(at, 8); _stricmp(k.c_str(), "39d4343a") == 0 || _stricmp(k.c_str(), "58dcfb15") == 0) { t[at] = '7'; ++changed; }
            if (!damage.empty()) std::ofstream(e.path(), std::ios::binary) << t;
        }
        r.expect(changed > 0, "the number is in the file" + damage);
        r.load(s, true);
        r.expect(r.s->status().can_undo == damage.empty(), damage.empty() ? "an intact step is used" : "a damaged one is not: " + damage);
    }
    const auto hold = [](Rig& r) {
        std::vector<HANDLE> l;
        for (auto& e : fs::recursive_directory_iterator(r.folder)) if (e.is_regular_file())
            if (const HANDLE h = CreateFileW(e.path().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr); h != INVALID_HANDLE_VALUE) l.push_back(h);
        return l;
    };
    const auto let_go = [](std::vector<HANDLE>& l) { for (const HANDLE h : l) CloseHandle(h); l.clear(); };
    for (const bool for_good : {false, true}) {
        Rig r(std::string("joined-start-") + called(w) + std::to_string(for_good), wears(w, {kShorts, kBra})); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes"); r.save();
        const Saved s = r.g.last_save;
        r.s->end_disk();
        auto held = hold(r);
        r.expect(!held.empty(), "there are files to hold");
        std::thread other;
        if (!for_good) other = std::thread([&] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); let_go(held); });
        r.load(s, true);
        if (other.joinable()) other.join();
        if (for_good) { r.expect(!r.s->status().can_undo && r.s->status().look[static_cast<int>(w)].note.find("Another program is using some of Ace's files") != std::string::npos, "says why Undo is missing: " + r.s->status().look[static_cast<int>(w)].note); let_go(held); }
        else { r.expect(r.s->status().can_undo, "held for 0.3 s: Undo is there: " + r.s->status().look[static_cast<int>(w)].note); r.does(r.s->undo(w), "undo"); r.expect(!r.shows(x.shoes[1]), "the shoes are off"); }
    }
}
} // namespace

void joined(Who w, int part, const Wardrobe& x, const Wardrobe& his, const std::string& his_person)
{
    const std::string person = w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : his_person;
    switch (part) {
    case 0: for (const bool taken : {false, true}) for (const bool earlier : {false, true}) lost_place(w, x, taken, earlier); return;
    case 1: return undone_and_copied(w, x);
    case 2: return stored_by_the_game(w, x);
    case 3: return bare_after_a_load(w, x);
    case 4: return hat_over_a_piece(w, x, person);
    case 5: return a_held_file(w, x);
    case 6: what_saved_means(w, x, person); if (w == Who::Jason) not_looked_at(); return;
    case 7: return bare_after_two(w);
    case 8: return bare_after_a_late_loss(w);
    case 9: return hat_of_another_outfit(w, x);
    case 10: return hat_without_a_layer(w, x);
    case 11: return all_that_is_saved(w, x, his);
    case 12: return quiet_in_normal_play(w, x, his, person);
    case 13: return undo_and_places(w, x);
    case 14: return undo_goes_on(w, x);
    case 15: return undo_files(w, x);
    }
}
