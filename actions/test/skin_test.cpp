// "Match body to head" against the pretend game. The known answers are from real looks and from the scan; nothing here writes them into the rule.
#include "rig.hpp"
#include "ace/actions/pieces.hpp"
#include "ace/actions/skin.hpp"

namespace {
constexpr uint32_t kDancer = 0x8af697f2, kUpper = 0x3817131d, kLower = 0x44925bfd;
struct Pair { uint32_t upper, lower; bool operator==(const Pair&) const = default; };
constexpr Pair kOwn[] = {{0x492eee75, 0x07d27af3}, {0xb9bab173, 0x25789079}}, kDancers{0x806b7d17, 0x2d338191};
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
int at(Who w) { return static_cast<int>(w); }
Pair of(const KitList& l) { Pair p{}; for (Kit k : l) { const auto n = table.layer(k.id).id; if (n == kUpper) p.upper = k.id; if (n == kLower) p.lower = k.id; } return p; }
int count(const KitList& l, uint32_t layer) { return static_cast<int>(std::count_if(l.begin(), l.end(), [&](Kit k) { return table.layer(k.id).id == layer; })); }
KitList look(const State& s) { KitList l; for (const uint32_t slot : {kBaseLook, s.active}) if (const Record* r = s.find(slot)) for (Kit k : r->kits) if (!has(l, k.id)) l.push_back(k); return l; }
Pair body_of(Rig& r) { const Pair a = of(look(r.now())), b = of(r.g.body()); r.expect(a == b, "the lists and the screen have the same body"); return a; }
std::string text(Pair p) { char c[24]; std::snprintf(c, sizeof c, "%08x+%08x", p.upper, p.lower); return c; }
std::string all(const Reply& r) { std::string t = r.text; for (auto& l : r.lines) t += " / " + l; return t; }
int free_places(const State& s) { int n = 0; for (std::size_t i = 0; i < kPlaces; ++i) n += !s.places[i] && i != 0 && i != 1 && i != 22; return n; }
void fill_up(Rig& r, Who w, int leave) // stored and worn by a saved outfit, so nobody may take the place
{
    World& g = r.g;
    KitList& other = g.record(w, ace::live::record_slots().back());
    int left = free_places(r.now());
    for (std::size_t i = 0; i < kPlaces && left > leave; ++i) if (!g.chars[at(w)].places[i] && i != 0 && i != 1 && i != 22) { const uint32_t k = 0x51000000 + static_cast<uint32_t>(i); g.pinned.insert(k); g.chars[at(w)].places[i] = k; other.push_back({k}); r.foreign[at(w)].insert(k); --left; }
    g.sync_places();
}
const Person* with_head(Who w, uint32_t head) { for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && (possible_parts(p) & kFace) && has(kits(p.face), head)) return &p; return nullptr; }
// a person whose face can go on and whose head has this tone, 0: unknown
const Person* with_tone(Rig& r, Who w, int tone, int skip = 0)
{
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && r.s->offered(p) && !p.has(kPRecipe) && !p.has(kPRawWorn) && (possible_parts(p) & kFace) && !head_ids(p).empty()
        && skin::head(head_ids(p)[0]).tone == tone && !is_own(w, head_ids(p)[0]) && !skip--) return &p;
    return nullptr;
}
int used(const State& s) { return static_cast<int>(kPlaces - std::count(s.places.begin(), s.places.end(), 0u)); }
void yes(Rig& r) { r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } }
bool face_on(Rig& r, Who w, const Person* p) { r.expect(p != nullptr, "there is such a person"); if (!p) return false; const Reply x = r.s->become(w, p->id, kFace); r.expect(x.how == How::Working, "the face starts: " + x.text); yes(r); r.expect(r.s->reply().how == How::Done, std::string("the face of ") + p->id + ": " + r.s->reply().text); r.run(1'500); return r.s->reply().how == How::Done; }
SkinMatch button(Rig& r, Who w) { r.run(1'500); return r.s->body_match(w); }
// Runs the action and looks at every tick: always one upper and one lower body, on the person and in the lists
bool match(Rig& r, Who w, const std::string& what)
{
    const SkinMatch m = button(r, w);
    const State before = r.now();
    r.expect(m.is == SkinMatch::Is::Ready && m.places.known && m.places.problem.empty(), what + ": the button can be pressed: " + m.says + m.places.problem);
    const Reply x = r.s->match_body(w);
    r.expect(x.how == How::Working, what + ": starts: " + x.text);
    bool whole = true;
    for (int i = 0; i < 12'000 && r.s->busy() && r.s->reply().how != How::Asking; ++i) {
        r.step(33);
        const State s = r.now();
        for (const KitList& l : {r.g.body(), look(s)}) whole = whole && count(l, kUpper) == 1 && count(l, kLower) == 1;
    }
    r.expect(r.s->reply().how == How::Done, what + ": done: " + r.s->reply().text);
    r.expect(whole, what + ": never without a body part and never with two");
    r.expect(r.s->reply().text.starts_with("On"), what + ": says that it is on: " + r.s->reply().text);
    r.rules(what);
    const State after = r.now();
    int fresh = 0; // the new pieces go into empty places first, then the old ones give theirs back
    for (std::size_t i = 0; i < kPlaces; ++i) fresh += !before.places[i] && after.places[i];
    r.expect(fresh == m.places.more && used(after) - used(before) <= fresh, what + ": needs " + std::to_string(m.places.more) + " places as it said, not " + std::to_string(fresh));
    for (const uint32_t k : m.kits) r.expect(r.shows(k) && (in(after.places, k) || is_own(w, k)), what + ": on and stored");
    // nothing else is another one: every list is the same but for the body
    for (const auto& a : before.records) if (const Record* b = after.find(a.slot)) {
        KitList p = a.kits, q = b->kits;
        for (KitList* l : {&p, &q}) std::erase_if(*l, [](Kit k) { const auto n = table.layer(k.id).id; return n == kUpper || n == kLower; });
        r.expect(same_set(p, q), what + ": only the body is another one");
    }
    r.expect(button(r, w).is == SkinMatch::Is::Already, what + ": then it matches: " + r.s->body_match(w).says);
    const State there = r.now();
    r.refuses(r.s->match_body(w), "The body already matches the head. Nothing was changed.", what + ": pressed twice");
    r.expect(!r.s->busy() && alike(there, r.now()), what + ": twice changes nothing");
    return r.s->reply().how != How::Working;
}
} // namespace

void skin_rule(const std::string& file) // the same answers as the Python side, which was tested on people it had not seen
{
    std::ifstream f(file);
    std::string a[2], b[2]; int tone, own, fit, n = 0, bad = 0;
    const auto id = [](const std::string& x) { return static_cast<uint32_t>(std::stoul(x, nullptr, 16)); };
    constexpr skin::Fit kFit[] = {skin::Fit::None, skin::Fit::Same, skin::Fit::Relief, skin::Fit::Near, skin::Fit::Already};
    while (f >> a[0] >> a[1] >> tone >> own >> b[0] >> b[1] >> fit) {
        const skin::Choice c = skin::choose({id(a[0]), id(a[1])}, {tone, own != 0}, [](uint32_t) { return true; });
        ++n, bad += c.kits != skin::Halves{id(b[0]), id(b[1])} || c.fit != kFit[fit];
        if (c.fit != skin::Fit::None && c.kits.upper && c.kits.lower && skin::body(c.kits.upper).set != skin::body(c.kits.lower).set && skin::body(id(a[0])).set == skin::body(id(a[1])).set) ++bad, std::cout << "    two sets of skin pictures: " << a[0] << "+" << a[1] << " tone " << tone << "\n";
    }
    checks += n; failures += bad + (n < 5000);
    std::cout << "  the rule in C++ and in Python: " << n << " questions, " << bad << " different answers\n";
}

void skin_test(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x)
{
    Rig r(std::string("skin-") + called(w) + std::to_string(part), start);
    r.settle();
    // who brings a body piece: from the item list, which has it from the scan of the running game. The people data of swap/ know fewer.
    // Also grown people who are on no page (swap::only_wearers)
    const Pieces lists(table, &items_index);
    for (uint32_t i = 0; i < items_index.size(); ++i) if (const auto it = items_index.at(i); it.carrier_count && skin::body(it.id).known) 
        for (uint32_t n = 0; n < it.carrier_count && !r.wears.contains(it.id); ++n) if (const auto c = items_index.carrier(i, n); lists.to_ask(c.model, it)) r.wears[it.id] = {c.model, 0xA002};
    const State first = r.now();
    const Pair own = kOwn[at(w)];
    const int own_tone = skin::body(own.upper).tone, other_tone = own_tone == 1 ? 2 : 1;
    r.expect(body_of(r) == own, "starts with the own body: " + text(body_of(r)));
    switch (part) {
    case 0: { // the known answer
        r.expect(button(r, w).is == SkinMatch::Is::Already, "own head and own body match: " + r.s->body_match(w).says);
        if (w == Who::Lucia) {
            const Person* nine = with_head(w, kDancer);
            r.expect(nine != nullptr, "somebody brings the head of Dancer Nine1Nine");
            if (!nine || !face_on(r, w, nine)) return;
            match(r, w, "the dancer");
            r.expect(body_of(r) == kDancers, "the dancer's own body comes out by itself: " + text(body_of(r)));
            r.expect(all(r.s->reply()).find("color fits") == std::string::npos && all(r.s->reply()).find("nearest") == std::string::npos, "it fits exactly: " + all(r.s->reply()));
        } else {
            if (!face_on(r, w, with_tone(r, w, other_tone))) return;
            match(r, w, "another head on Jason's own body");
            r.expect(r.logged("The muscles can look a little different."), "says that the muscles are not the same");
        }
        r.save();
        r.expect(r.s->status().news_text.starts_with("Saved."), "the save is noticed: " + r.s->status().news_text);
        const State saved = r.now();
        const Pair on = body_of(r);
        r.load(r.g.last_save, false);
        r.expect(body_of(r) == on && button(r, w).is == SkinMatch::Is::Already, "after a load");
        r.load(r.g.last_save, true);
        r.expect(body_of(r) == on && button(r, w).is == SkinMatch::Is::Already, "after a restart");
        r.alike_now(saved, "after a restart all is as it was saved");
        r.expect(r.s->status().dont_save.empty(), "no alarm: " + r.s->status().dont_save);
        r.does(r.s->undo(w), "undo after a restart");
        r.expect(body_of(r) == own, "one Undo: the body from before");
        r.does(r.s->undo(w), "undo the face"); r.alike_now(first, "and the very first look");
        break;
    }
    case 1: { // head after head: no drift, and home again
        std::set<uint32_t> asked; // pieces only an allowed person brings
        for (int tone : {other_tone, 3, own_tone, 4, other_tone, 6, 3}) {
            const Person* p = with_tone(r, w, tone);
            if (!p || !face_on(r, w, p)) return;
            if (button(r, w).is != SkinMatch::Is::Already) match(r, w, "tone " + std::to_string(tone));
            const Pair b = body_of(r);
            for (const uint32_t k : {b.upper, b.lower}) if (const auto n = items_index.find(k); n >= 0 && items_index.at(static_cast<uint32_t>(n)).access == ace::items::Access::can_ask) asked.insert(k);
            r.expect(skin::body(b.upper).tone == tone && skin::body(b.lower).tone == tone, "tone " + std::to_string(tone) + ": upper and lower body have it");
            r.expect(skin::body(b.upper).shape == skin::body(own.upper).shape && skin::body(b.lower).shape == skin::body(own.lower).shape, "the shape is the same");
        }
        // no card of the menu brings only the own face back when Ace knows nobody with it: this is what put_head() does for one it knows
        std::cout << "  " << called(w) << ": body pieces that came from a person: " << asked.size() << "\n";
        Pick mine{.entry = {}, .version = kBaseState};
        mine.entry.kit = w == Who::Lucia ? 0x144e6ee3 : 0x1ffa54dc; mine.entry.part = Part::Head; mine.person = &ace::swap::own_look(w);
        const Reply back = r.s->put_on(w, mine);
        r.expect(back.how == How::Working, "the own head starts: " + back.text); yes(r);
        r.expect(r.s->reply().how == How::Done, "the own face is back: " + r.s->reply().text);
        r.expect(has(look(r.now()), w == Who::Lucia ? 0x144e6ee3 : 0x1ffa54dc), "the own head is on");
        if (button(r, w).is == SkinMatch::Is::Already) std::cout << "  " << called(w) << ": the own face brought " << text(body_of(r)) << "\n"; else match(r, w, "the own head");
        r.expect(body_of(r) == own, "the own body is back, the very pieces: " + text(body_of(r)));
        break;
    }
    case 2: { // with a lot on: nothing of it changes (match() compares every list), and Undo is exact
        std::vector<uint32_t> l;
        for (auto* k : {&x.shoes, &x.hair, &x.colours, &x.brows, &x.ink}) if (k->size() > 1) l.push_back((*k)[1]);
        for (const uint32_t k : l) { r.s->put_on(w, r.s->pick(w, k)); yes(r); r.expect(r.s->reply().how == How::Done, "put on: " + r.s->reply().text); }
        if (!face_on(r, w, with_tone(r, w, other_tone))) return;
        const State before = r.now();
        r.run(1'500);
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; i < 200; ++i) (void)r.s->body_match(w);
        std::cout << "  " << called(w) << ": asking the button takes " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 200 << " ms\n";
        match(r, w, "with a lot on");
        r.does(r.s->undo(w), "undo"); r.alike_now(before, "one Undo gives exactly the look before");
        break;
    }
    case 3: { // no good answer: it says why and changes nothing
        int with = 0, without = 0;
        for (const Person& p : people()) if (p.who == w && p.model_key && r.s->offered(p) && (possible_parts(p) & kFace) && !head_ids(p).empty()) ++(skin::head(head_ids(p)[0]).tone ? with : without);
        std::cout << "  " << called(w) << ": people on the People page whose head has a known skin: " << with << ", not known: " << without << "\n";
        const Person* p = with_tone(r, w, 0);
        if (!p || !face_on(r, w, p)) return;
        const State before = r.now();
        r.expect(button(r, w).is == SkinMatch::Is::Unknown, "a head nobody knows the skin of");
        r.refuses(r.s->match_body(w), "Ace doesn't know which skin belongs to this head. Nothing was changed.", "unknown head");
        r.alike_now(before, "nothing changed");
        r.does(r.s->undo(w), "undo"); r.run(1'500);
        const Reply y = r.s->become_and_match(w, p->id, kFace);
        r.expect(y.how == How::Working, "with the tick the face goes on all the same: " + y.text); yes(r);
        r.expect(all(r.s->reply()).find("The body keeps its skin.") != std::string::npos, "and it says that the body stays: " + all(r.s->reply()));
        r.expect(body_of(r) == own, "the body stays");
        break;
    }
    case 4: { // no room
        const Person* p = with_tone(r, w, other_tone);
        if (!p || !face_on(r, w, p)) return;
        r.save();
        World& g = r.g;
        int n = 0;
        const uint32_t fill = 0x51000000; // stored and worn by a saved outfit, so nobody may take the place
        KitList& other = g.record(w, ace::live::record_slots().back());
        for (std::size_t i = 0; i < kPlaces; ++i) if (!g.chars[at(w)].places[i] && i != 0 && i != 1 && i != 22) { const uint32_t k = fill + static_cast<uint32_t>(i); g.pinned.insert(k); g.chars[at(w)].places[i] = k; other.push_back({k}); r.foreign[at(w)].insert(k); ++n; }
        g.sync_places();
        const State full = r.now();
        const SkinMatch m = button(r, w);
        r.expect(n > 0 && m.is == SkinMatch::Is::Ready && !m.places.problem.empty() && m.says.find("room") != std::string::npos, "no storage place is free: the button says so: " + m.says);
        const Reply y = r.s->match_body(w);
        if (y.how == How::Working) r.finish();
        r.expect(r.s->reply().how == How::Failed && r.s->reply().text.find("Not enough room") != std::string::npos, "and it is refused: " + r.s->reply().text);
        r.alike_now(full, "nothing changed");
        break;
    }
    case 5: { // the tick: the face and the skin in one go, one Undo
        const Person* p = with_tone(r, w, other_tone);
        if (!p) return;
        const Reply y = r.s->become_and_match(w, p->id, kFace);
        r.expect(y.how == How::Working, "starts: " + y.text);
        yes(r);
        r.expect(r.s->reply().how == How::Done, "is done: " + r.s->reply().text);
        r.expect(skin::body(body_of(r).upper).tone == other_tone && skin::body(body_of(r).lower).tone == other_tone, "the body has the skin of the new head");
        r.run(900);
        r.expect(r.s->status().undo_what == p->name, "Undo has the name of the person: " + r.s->status().undo_what);
        r.save();
        r.expect(r.s->status().news_text.starts_with("Saved") && r.s->status().news_text.find("body") == std::string::npos, "saved: " + r.s->status().news_text);
        r.expect(all(r.s->reply()).find("another skin tone") == std::string::npos, "it does not say that the skin is another one: " + all(r.s->reply()));
        r.load(r.g.last_save, true);
        r.expect(button(r, w).is == SkinMatch::Is::Already, "still right after a restart");
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "one Undo takes both back");
        r.expect(!r.s->status().can_undo, "there was one step only");
        const Person* same = with_tone(r, w, own_tone);
        r.s->become_and_match(w, same->id, kFace); yes(r);
        r.expect(r.s->reply().how == How::Done && body_of(r) == own, "a head of the same skin: the body stays: " + r.s->reply().text);
        break;
    }
    case 6: { // stopped between the two halves, and a piece that nobody brings
        const Person* p = with_tone(r, w, other_tone);
        if (!p) return;
        r.s->become_and_match(w, p->id, kFace);
        const uint32_t head = head_ids(*p)[0];
        r.until([&] { return r.s->reply().how == How::Asking || has(look(r.now()), head) || !r.s->busy(); }, 60'000);
        if (r.s->reply().how == How::Asking) { r.s->answer(true); r.until([&] { return has(look(r.now()), head) || !r.s->busy(); }, 60'000); }
        r.g.never_loads = true; r.g.outfit_count = 0;
        r.until([&] { return r.s->status().can_undo || !r.s->busy(); }, 60'000); // the first half is written
        r.s->cancel();
        r.finish();
        r.g.never_loads = false; r.g.outfit_count = 16;
        r.expect(r.s->reply().how == How::Failed && r.s->reply().text.starts_with("Only the face is on. The body keeps its skin. Undo takes the face off."), "says what is true: " + r.s->reply().text);
        r.expect(body_of(r) == own && r.shows(head), "the face is on, the body is whole");
        match(r, w, "then with the button");
        r.does(r.s->undo(w), "undo the skin"); r.does(r.s->undo(w), "undo the face"); r.alike_now(first, "as at the start");
        break;
    }
    case 7: { // a load loses one body piece: the keeper puts it back
        r.g.pinned.insert(x.shoes[0]); // this is about the body
        if (!face_on(r, w, with_tone(r, w, other_tone))) return;
        match(r, w, "match");
        r.save();
        const Pair on = body_of(r);
        const State want = r.now();
        Saved bad = r.g.last_save;
        for (auto& [slot, l] : bad.records[at(w)]) std::erase_if(l, [&](Kit k) { return k.id == on.upper; });
        r.s->end_disk(); r.s.reset(); r.g.load(bad, true); r.g.reread_at = -1; r.start();
        r.run(90'000, 66);
        r.expect(body_of(r) == on, "the body is whole again: " + text(body_of(r)) + " " + r.s->status().dont_save + r.s->status().news_text);
        r.alike_now(want, "exactly as saved");
        r.expect(button(r, w).is == SkinMatch::Is::Already, "and still matches");
        break;
    }
    case 9: { // a body whose skin is not known, one that comes in no other skin, and one that has only the nearest
        for (const skin::Fit want : {skin::Fit::Already, skin::Fit::None, skin::Fit::Near}) { // Already: stands for not known
            const bool known = want != skin::Fit::Already;
            uint32_t k = 0;
            int tone = 0;
            for (uint32_t i = 0; i < items_index.size() && !k; ++i) {
                const uint32_t id = items_index.at(i).id;
                const skin::Body b = skin::body(id);
                if (!b.known || b.lower || b.jason != (w == Who::Jason) || (!known && b.tone) || (known && (!b.tone || b.shape == skin::body(own.upper).shape))) continue;
                if (!known) k = id;
                else for (int t = 1; t <= 6 && !k; ++t) if (with_tone(r, w, t) && skin::choose({id, 0}, {t, false}, [&](uint32_t q) { return r.s->can_go_on(w, q).now; }).fit == want) k = id, tone = t;
            }
            if (!k) { std::cout << "  " << called(w) << ": there is no body that has " << (!known ? "an unknown skin" : want == skin::Fit::Near ? "only the nearest skin" : "no other skin") << "\n"; continue; }
            r.g.pinned.insert(k);
            const State before = r.now();
            r.s->put_on(w, r.s->pick(w, k)); yes(r);
            r.expect(r.s->reply().how == How::Done, "the body goes on: " + r.s->reply().text);
            if (known && !face_on(r, w, with_tone(r, w, tone))) return;
            const State there = r.now();
            const SkinMatch m = button(r, w);
            if (want == skin::Fit::Near) {
                r.expect(m.is == SkinMatch::Is::Ready && m.says.find("the nearest one") != std::string::npos, "says that it is the nearest: " + m.says);
                r.does(r.s->match_body(w), "the nearest skin");
                const Pair b = body_of(r);
                r.expect(skin::body(b.upper).tone == skin::body(b.lower).tone && skin::body(b.upper).tone == skin::near_tones(tone)[0], "both halves have the nearest skin: " + text(b));
                const SkinMatch again = button(r, w);
                r.expect(again.is == SkinMatch::Is::Already && again.says.find("nearest") != std::string::npos, "and pressed twice it changes nothing: " + again.says);
                r.does(r.s->undo(w), "undo");
                std::cout << "  " << called(w) << ": the nearest skin was tried\n";
            } else {
                r.expect(m.is == (known ? SkinMatch::Is::NoVersion : SkinMatch::Is::Unknown), "the button says it can't: " + m.says);
                r.refuses(r.s->match_body(w), known ? "Ace knows no version of this body in the skin of this head. Nothing was changed." : "Ace doesn't know the skin of this body. Nothing was changed.", "no version");
            }
            r.alike_now(there, "nothing changed, not one half either");
            r.does(r.s->undo(w), "undo"); if (known) r.does(r.s->undo(w), "undo");
            r.alike_now(before, "as before");
        }
        break;
    }
    case 8: { // another body is on: its shape stays
        int tried = 0;
        std::set<int> shapes;
        for (uint32_t i = 0; i < items_index.size() && tried < 5; ++i) {
            const uint32_t k = items_index.at(i).id;
            const skin::Body b = skin::body(k);
            if (!b.known || b.lower || !b.tone || b.jason != (w == Who::Jason) || b.shape == skin::body(own.upper).shape || shapes.contains(b.shape) || !r.s->pick(w, k).ok()) continue;
            const auto usable = [&](uint32_t q) { const Can c = r.s->can_go_on(w, q); return c.now || c.on; };
            int to = 0;
            for (int t = 1; t <= 4 && !to; ++t) if (t != b.tone && with_tone(r, w, t) && skin::in_tone({k, 0}, t, false, usable).fit != skin::Fit::None && (skin::body(own.lower).tone == t || skin::in_tone({0, own.lower}, t, false, usable).fit != skin::Fit::None)) to = t;
            if (!to || !usable(k)) continue;
            shapes.insert(b.shape); ++tried;
            // the pretend game does not know who wears these: it has them ready
            r.g.pinned.insert(k), r.g.pinned.insert(skin::in_tone({k, 0}, to, false, usable).kits.upper), r.g.pinned.insert(skin::in_tone({k, skin::body(own.lower).tone == b.tone ? own.lower : 0u}, to, false, usable).kits.upper);
            const State before = r.now();
            r.s->put_on(w, r.s->pick(w, k)); yes(r);
            r.expect(r.s->reply().how == How::Done, "another body: " + r.s->reply().text);
            if (!face_on(r, w, with_tone(r, w, to))) return;
            match(r, w, "a body of shape " + std::to_string(b.shape));
            r.expect(skin::body(body_of(r).upper).shape == b.shape && skin::body(body_of(r).upper).tone == to && skin::body(body_of(r).lower).tone == to, "its shape stays, and both halves have the skin");
            for (int u = 0; u < 3; ++u) r.does(r.s->undo(w), "undo");
            r.alike_now(before, "as before");
        }
        std::cout << "  " << called(w) << ": " << tried << " upper bodies of another shape tried\n";
        break;
    }
    case 10: { // both halves get skin pictures that people wear together. Their muscles come in two sets of pictures
        struct Case { Who who; Pair body; uint32_t head; int tone; Pair want; };
        const Case all_of_them[] = {
            {Who::Lucia, {0x6a54ab80, 0x6e4a125f}, 0, 2, {0x47756642, 0x31a2cfa7}}, {Who::Lucia, {0x58c1192a, 0x6c6b7602}, 0, 2, {0x8e2911d8, 0x899ea17f}},
            {Who::Lucia, {0x48f70771, 0xe85b5efb}, 0, 1, {}}, {Who::Jason, {0x11dbdfbf, 0xb812545a}, 0, 6, {0xc8d1932d, 0xb3f74cf7}}}; // since b3f74cf7 can be loaded: the upper half keeps its own muscles. Before: ad345c49 + 6a6c6808
        for (const Case& c : all_of_them) if (c.who == w) {
            const Person* who = nullptr;
            for (const Person& p : people()) if (!who && p.who == w && p.kind != PersonKind::Own && p.model_key && r.s->offered(p) && !p.has(kPRecipe) && !p.has(kPRawWorn) && has(kits(p.body), c.body.upper) && has(kits(p.body), c.body.lower)) who = &p;
            r.expect(who != nullptr, "somebody has the body " + text(c.body));
            if (!who) continue;
            r.s->become(w, who->id, kFace | kBody); yes(r);
            r.expect(r.s->reply().how == How::Done && body_of(r) == c.body, std::string(who->id) + " is on: " + r.s->reply().text + " " + text(body_of(r)));
            if (!face_on(r, w, with_tone(r, w, c.tone))) return;
            match(r, w, std::string("the body of ") + who->id);
            const Pair b = body_of(r);
            r.expect(skin::body(b.upper).set == skin::body(b.lower).set, "both halves are from one set of skin pictures: " + text(b));
            r.expect(!c.want.upper || b == c.want, "and the very pieces the rule names: " + text(b));
            for (int u = 0; u < 3; ++u) r.does(r.s->undo(w), "undo");
            r.alike_now(first, "as before");
        }
        break;
    }
    case 11: { // the tick, while somebody else's face and skin are on: their places are free again after the face
        int refused = 0, tried = 0;
        std::string enough[8]; int alone = 0, left_out = 0; // what the save says with a lot of room
        for (int skip = 0; skip < 8; ++skip) for (int less = -1, no = 0; less < 9 && !no; ++less) { // one place fewer each time, until it is refused
            Rig q(std::string("skin-room-") + called(w) + std::to_string(skip) + std::to_string(less), start);
            q.settle(); q.wears = r.wears;
            const Person *a = with_tone(q, w, other_tone, skip), *b = with_tone(q, w, 3, skip * 3 + 1);
            q.expect(a && b, "there are two people");
            if (!a || !b) continue;
            const bool first_on = skip < 4; // else the own look is on, and gives no place back
            if (first_on) { q.s->become_and_match(w, a->id, kFace); yes(q); q.run(1'500); q.expect(q.s->reply().how == How::Done, "the first person: " + q.s->reply().text); }
            if (less < 0) { // a face that does not go on by itself in the pretend game says nothing about the skin
                q.s->become(w, b->id, kFace); yes(q); q.run(1'500);
                if (q.s->reply().how != How::Done) { std::cout << "  " << b->id << " left out, the face alone: " << q.s->reply().text << "\n"; ++left_out; break; }
                q.s->undo(w); yes(q); q.run(1'500);
            }
            const int need = q.s->places_with_skin(w, b->id, kFace).more;
            if (need - less < 0) continue;
            if (less >= 0) fill_up(q, w, need - less);
            q.run(1'500);
            const State before = q.now();
            const Places said = q.s->places_with_skin(w, b->id, kFace);
            const Reply y = q.s->become_and_match(w, b->id, kFace); yes(q); q.run(1'000);
            const std::string what = std::string(first_on ? a->id : "own look") + ", then " + b->id + ", " + std::to_string(need - less) + " places free: ";
            ++tried;
            if (y.how == How::Working) {
                q.expect(q.s->reply().how == How::Done, what + "done: " + q.s->reply().text);
                q.expect(said.more <= said.free, what + "and it said before that there is room");
                q.expect(q.s->body_match(w).is == SkinMatch::Is::Already, what + "it matches");
                q.save();
                if (less < 0) enough[skip] = q.s->status().news_text;
                q.expect(q.s->status().news_text.starts_with("Saved") && q.s->status().news_text == enough[skip], what + "as well saved as with a lot of room: " + q.s->status().news_text + " / " + enough[skip]);
                const State saved = q.now();
                q.load(q.g.last_save, true); q.alike_now(saved, what + "after a restart");
            } else { // refused: then two presses must not work either, and with as many places as it says it must
                ++refused, ++no, alone += !first_on;
                q.expect(y.text.find("Not enough room") != std::string::npos && alike(before, q.now()), what + "refused, and nothing is changed: " + y.text);
                q.expect(said.more > said.free, what + "and it said before that there is no room");
                q.s->become(w, b->id, kFace); yes(q); q.run(1'500);
                bool both = q.s->reply().how == How::Done;
                if (both) { q.s->match_body(w); yes(q); both = q.s->reply().how == How::Done; }
                q.save();
                q.expect(!both || q.s->status().news_text != enough[skip], what + "in two presses it works, so it was wrong to refuse: " + y.text);
            }
            q.nothing_left("room");
        }
        r.expect(refused > 0 && refused < tried, "some are refused and some are not");
        r.expect(left_out < 2, "nearly everybody goes on");
        r.expect(alone == 4, "from the own look there is always a number of places that is too small");
        std::cout << "  " << called(w) << ": the tick with little room: " << tried << " tried, " << refused << " refused\n";
        break;
    }
    case 12: { // people with two bodies or two heads in Ace's list
        // Nobody brings two bodies any more: seven people did, with two outfits of their wardrobe
        for (const Person& p : people()) if (p.who == w) for (const uint32_t half : {kUpper, kLower}) r.expect(count(kits(p.body), half) < 2, std::string(p.id) + " brings one body");
        // A look from before can still have both
        struct Second { const char* id; Pair more; };
        const std::vector<Second> had = w == Who::Lucia ? std::vector<Second>{{"swamp_witch", {0xa6577e3d, 0x085575a3}}}
            : std::vector<Second>{{"andres_deleon", {0xbd301170, 0x566682c8}}, {"dj_tipdollaz", {0x8669b4b1, 0xb54c5b99}}, {"donnie", {0x2bf65238, 0x2199dbd1}}, {"burim", {0xbd301170, 0x566682c8}},
                {"hollow_earther", {0x8c352341, 0x6326fdcb}}, {"liquid_wilson", {0x8669b4b1, 0xb54c5b99}}};
        int bodies = 0, heads = 0;
        for (const auto& [id, more] : had) {
            Rig q("skin-two-" + std::string(id), start);
            q.wears = r.wears;
            q.settle();
            q.s->become(w, id, kFace | kBody); yes(q); q.run(1'500);
            q.expect(q.s->reply().how == How::Done, std::string(id) + " is on: " + q.s->reply().text);
            const Pair one = body_of(q);
            q.expect(count(look(q.now()), kUpper) == 1 && count(look(q.now()), kLower) == 1 && one != more, std::string(id) + ": one body comes");
            int place = 2;
            for (const uint32_t k : {more.upper, more.lower}) {
                q.g.pinned.insert(k);
                for (KitList* l : {&q.g.record(w, kBaseLook), &q.g.record(w, q.now().active), &q.g.bodies[at(w)]}) if (!has(*l, k) && count(*l, k == more.upper ? kUpper : kLower)) l->push_back({k});
                while (place < 21 && q.g.chars[at(w)].places[static_cast<std::size_t>(place)]) ++place;
                q.g.chars[at(w)].places[static_cast<std::size_t>(place)] = k;
                q.foreign[at(w)].insert(k);
            }
            q.g.sync_places();
            q.run(5'000);
            const SkinMatch now = button(q, w);
            q.expect(now.is == SkinMatch::Is::Already || now.is == SkinMatch::Is::Ready, std::string(id) + ": the button knows two bodies: " + now.says);
            const int tone = skin::body(one.upper).tone == 1 ? 2 : 1; // a head of another tone
            if (!face_on(q, w, with_tone(q, w, tone))) break;
            const SkinMatch m = button(q, w);
            q.expect(m.is == SkinMatch::Is::Ready && m.says.starts_with("Two bodies are on. Ace keeps one."), std::string(id) + ": can be matched, and says what happens: " + m.says);
            const KitList both = look(q.now());
            q.does(q.s->match_body(w), std::string(id) + ": match");
            const Pair on = body_of(q);
            q.expect(count(look(q.now()), kUpper) == 1 && count(look(q.now()), kLower) == 1, std::string(id) + ": one body is on");
            q.expect(skin::body(on.upper).tone == tone && skin::body(on.lower).tone == tone && skin::body(on.upper).set == skin::body(on.lower).set, std::string(id) + ": it has the skin of the head: " + text(on));
            q.expect(button(q, w).is == SkinMatch::Is::Already, std::string(id) + ": then it matches");
            q.does(q.s->undo(w), "undo the skin");
            const KitList again = look(q.now());
            q.expect(again.size() == both.size() && std::all_of(both.begin(), both.end(), [&](Kit k) { return has(again, k.id); }), std::string(id) + ": both bodies are back");
            ++bodies;
        }
        for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && r.s->offered(p) && !p.has(kPRecipe) && !p.has(kPRawWorn) && head_ids(p).size() > 1) {
            const int tone = skin::head(head_ids(p)[0]).tone;
            const auto two = head_ids(p);
            const bool same = std::all_of(two.begin(), two.end(), [&](uint32_t h) { return skin::head(h).tone == tone; });
            const Places said = r.s->places_with_skin(w, p.id, kFace);
            r.s->become_and_match(w, p.id, kFace); yes(r); r.run(1'500);
            r.expect(r.s->reply().how == How::Done, std::string(p.id) + ", two heads, with the tick: " + all(r.s->reply()));
            r.expect(!same || !tone || (skin::body(body_of(r).upper).tone == tone && button(r, w).is == SkinMatch::Is::Already), std::string(p.id) + ": both heads have one skin, the body gets it: " + all(r.s->reply()));
            r.expect((same && tone) || all(r.s->reply()).find("The body keeps its skin.") != std::string::npos, std::string(p.id) + ": else it says that the body stays: " + all(r.s->reply()));
            r.expect(said.known, "it said how many places");
            r.does(r.s->undo(w), "undo"); r.alike_now(first, "one Undo takes all of it back");
            ++heads;
        }
        std::cout << "  " << called(w) << ": looks with two bodies: " << bodies << ", people with two heads: " << heads << "\n";
        r.expect(bodies == static_cast<int>(had.size()) && (w == Who::Lucia || heads > 0), "there are such people");
        break;
    }
    }
    r.nothing_left("skin");
}
