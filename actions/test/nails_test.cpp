// Fingernails and toenails: two layers, each with one piece at a time, and never a foot without nails.
// Layers and ids as counted in the game's own outfits and in saves the game wrote
#include "rig.hpp"

namespace {
constexpr uint32_t kFinger = 0xb7f3eca1, kToe = 0xc9469a2b;
constexpr uint32_t kNaturalToes = 0x70dae552;                         // in every look the game gives Lucia
constexpr uint32_t kFrench = 0x27297d1b, kCherry = 0x9d672b5d;        // two shop polishes, medium
constexpr uint32_t kLongPink = 0xab404a14, kLongBlack = 0x217a1fa3;   // from people, for fingers
constexpr uint32_t kToesPink = 0x3817d577, kToesBlack = 0x77a82db7;   // from people, for toes
constexpr uint32_t kHisFingers = 0x432f5278, kHisToes = 0x4357ea94;

int count(const KitList& l, uint32_t layer) { return static_cast<int>(std::count_if(l.begin(), l.end(), [&](Kit k) { return table.layer(k.id).id == layer; })); }
KitList drawn(const State& s) // what the game draws from: the look and the outfit that is on
{
    KitList l;
    const Record* a = s.find(s.active);
    if (!a || a->kits.empty()) a = s.find(kWornRecord);
    for (const Record* r : {s.find(kBaseLook), a}) for (Kit k : r->kits) if (!has(l, k.id)) l.push_back(k);
    return l;
}
void one_of_each(Rig& r, const std::string& when)
{
    const State s = r.now();
    for (const uint32_t slot : look_records(s)) {
        r.expect(count(s.find(slot)->kits, kFinger) <= 1 && count(s.find(slot)->kits, kToe) <= 1, when + ": one of each layer in a look");
        r.expect(count(s.find(slot)->kits, kToe) == 1, when + ": toes with nails in every look");
    }
    r.expect(count(drawn(s), kFinger) <= 1, when + ": never two polishes on the fingers");
    r.expect(count(drawn(s), kToe) <= 1, when + ": never two polishes on the toes");
}
// Lucia as in real saves: `nails` in every look (the natural toes only where no others are named)
std::function<void(World&)> her(std::initializer_list<uint32_t> nails, uint32_t saved = 0)
{
    const std::vector<uint32_t> l(nails);
    return [=](World& g) {
        g.who = Who::Lucia;
        for (const uint32_t k : {kNaturalToes, kFrench, kCherry, kLongPink, kLongBlack, kToesPink, kToesBlack, 0xf5434f36u, 0x39d4343au}) g.pinned.insert(k);
        for (const uint32_t slot : {0x2750d0b2u, static_cast<uint32_t>(kBaseLook), 0xa714bf1au}) {
            KitList& to = g.record(Who::Lucia, slot);
            std::erase_if(to, [](Kit k) { const uint32_t n = table.layer(k.id).id; return n == kFinger || n == kToe; });
            for (const uint32_t k : l) to.push_back({k});
        }
        KitList& body = g.bodies[0];
        std::erase_if(body, [](Kit k) { const uint32_t n = table.layer(k.id).id; return n == kFinger || n == kToe; });
        for (const uint32_t k : l) body.push_back({k});
        int place = 5;
        for (const uint32_t k : l) if (k != kNaturalToes && k != kFrench && k != kCherry) g.chars[0].places[static_cast<std::size_t>(place++)] = k; // stored by somebody else, or the load would take it
        if (saved) {
            g.record(Who::Lucia, 0xfefd631d).push_back({saved});
            g.wear_outfit(Who::Lucia, 0xfefd631d);
            g.chars[0].places[static_cast<std::size_t>(place++)] = saved;
        }
        g.sync_places();
    };
}
void off(Rig& r, std::vector<uint32_t> l, const std::string& what)
{
    (void)r.s->remove(r.who(), l);
    if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
    r.expect(r.s->reply().how == How::Done, what + ": comes off: " + r.s->reply().text);
    for (const uint32_t k : l) r.expect(!r.shows(k), what + ": it is off");
}
}

void nails(int part)
{
    const std::string name = "nails-" + std::to_string(part) + ".";
    switch (part) {
    case 0: { // the lists: every piece has one of the two layers, and nobody gets the other one's
        Rig r(name, her({kNaturalToes}));
        r.settle();
        int fingers = 0, toes = 0, his = 0;
        std::string bad; // all of them in one line
        for (uint32_t i = 0; i < items_index.size(); ++i) {
            const auto it = items_index.at(i);
            if (it.tab != ace::items::Tab::nails) continue;
            const uint32_t layer = table.layer(it.id).id;
            (it.kind_name == "Fingernails" ? fingers : toes) += 1;
            const bool man = it.who == ace::items::kJason;
            his += man;
            char id[16]; std::snprintf(id, sizeof id, "%08x", it.id);
            if (layer && (layer == kFinger) != (it.kind_name == "Fingernails")) bad += std::string(" on the wrong list ") + id;
            ++checks;
            if (layer != kFinger && layer != kToe) bad += std::string(" no layer ") + id;
            if (const auto x = r.s->pick(man ? Who::Jason : Who::Lucia, it.id); !x.ok()) bad += std::string(" can't be picked ") + id + " (" + x.problem + ")";
            if (r.s->pick(man ? Who::Lucia : Who::Jason, it.id).ok()) bad += std::string(" other hands ") + id;
        }
        r.expect(bad.empty(), "every piece:" + bad);
        r.expect(fingers == 384 && toes == 53 && his == 7, "384 for fingers, 53 for toes, 7 of them for Jason: " + std::to_string(fingers) + " " + std::to_string(toes) + " " + std::to_string(his));
        r.nothing_left(name);
        break;
    }
    case 1: { // fingers replace fingers, toes replace toes, and the way back is exact
        Rig r(name, her({kNaturalToes, kFrench}));
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kCherry)), "a polish"); one_of_each(r, "polish");
        r.expect(r.shows(kCherry) && !r.shows(kFrench) && r.shows(kNaturalToes), "the new polish, the same toes");
        r.does(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kToesPink)), "toes"); one_of_each(r, "toes");
        r.expect(r.shows(kCherry) && r.shows(kToesPink) && !r.shows(kNaturalToes), "new toes, the same polish");
        r.does(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kLongPink)), "long ones"); one_of_each(r, "long");
        r.save(); const State on = r.now(); r.load(r.g.last_save, true); r.alike_now(on, "after a load"); one_of_each(r, "after a load");
        off(r, {kToesPink}, "toes"); one_of_each(r, "toes off");
        r.expect(r.shows(kNaturalToes) && r.shows(kLongPink), "natural toes are back, fingers stay");
        off(r, {kLongPink}, "fingers"); one_of_each(r, "fingers off");
        r.expect(r.shows(kFrench), "the polish from before is back");
        for (const Record& b : first.records) r.expect(same_set(r.now().find(b.slot)->kits, b.kits), "all as before");
        r.nothing_left(name);
        break;
    }
    case 2: { // toenails somebody else has put on come off while polish stays on the fingers: the natural ones have to come back
        Rig r(name, her({kToesBlack, kLongBlack}));
        r.settle();
        off(r, {kToesBlack}, "foreign toes"); one_of_each(r, "foreign toes off");
        r.expect(r.shows(kNaturalToes) && r.shows(kLongBlack), "natural toes, and the fingers stay");
        r.s->undo(Who::Lucia); r.finish();
        r.expect(r.shows(kToesBlack) && !r.shows(kNaturalToes), "undo");
        r.nothing_left(name);
        break;
    }
    case 3: { // the other way round, and both at once
        Rig r(name, her({kToesBlack, kLongBlack}));
        r.settle();
        off(r, {kLongBlack}, "foreign fingers"); one_of_each(r, "foreign fingers off");
        r.expect(r.shows(kToesBlack) && !count(r.g.body(), kFinger), "toes stay, fingers are natural");
        r.s->undo(Who::Lucia); r.finish();
        off(r, {kToesBlack, kLongBlack}, "both"); one_of_each(r, "both off");
        r.expect(r.shows(kNaturalToes) && !count(r.g.body(), kFinger), "both natural");
        r.nothing_left(name);
        break;
    }
    case 4: { // a saved outfit with polish of its own is on, as in a real save
        Rig r(name, her({kNaturalToes, kFrench}, kLongPink));
        r.settle();
        r.does(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kCherry)), "a polish over a saved outfit"); one_of_each(r, "over a saved outfit");
        r.expect(r.shows(kCherry) && !r.shows(kLongPink), "the new one shows");
        r.expect(has(r.now().find(0xfefd631d)->kits, kLongPink), "the saved outfit stays as it is");
        r.nothing_left(name);
        break;
    }
    case 5: { // whole people: their outfit brings polish while the look has one
        int tried = 0;
        for (const Person& p : people()) {
            if (p.who != Who::Lucia || p.kind == PersonKind::Own || tried >= 40) continue;
            int brings = 0;
            for (const auto* some : {&p.outfit, &p.worn, &p.pieces}) for (Kit k : kits(*some)) brings += table.layer(k.id).id == kFinger || table.layer(k.id).id == kToe;
            if (!brings) continue;
            Rig r(name + std::string(p.id), her({kToesBlack, kFrench}));
            r.settle();
            if (r.s->become(Who::Lucia, std::string(p.id)).how != How::Working) continue;
            if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
            if (r.s->reply().how != How::Done) continue;
            ++tried;
            one_of_each(r, "person " + std::string(p.id));
            r.does(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kCherry)), "another polish on " + std::string(p.id));
            one_of_each(r, "another polish on " + std::string(p.id));
            r.expect(r.shows(kCherry), "the new polish shows");
        }
        std::lock_guard l(out);
        std::cout << "people with nails in their outfit: " << tried << "\n";
        ++checks; if (tried < 4) { ++failures; std::cout << "FAILED nails-5: too few people\n"; }
        break;
    }
    case 7: { // Ace's own toe polish is on, then every person there is. The polish stays, or the natural toenails come and the question names what goes
        int on = 0, gone = 0, asked = 0, looked = 0, refused = 0;
        for (const Person& p : people()) {
            if (p.who != Who::Lucia || p.kind == PersonKind::Own) continue;
            const std::string who = "toe polish, then " + std::string(p.id);
            Rig r(name, her({kNaturalToes, kFrench}));
            r.settle();
            r.does(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kToesBlack)), "toes");
            const State polished = r.now();
            if (r.s->become(Who::Lucia, std::string(p.id)).how != How::Working) continue;
            bool named = false;
            if (r.finish() == How::Asking) { named = r.s->reply().text.find("oenails") != std::string::npos; r.s->answer(true); r.finish(); }
            if (r.s->reply().how != How::Done) continue;
            ++on; one_of_each(r, who);
            r.expect(count(r.g.body(), kToe) == 1, who + ": one toe piece on the body");
            if (r.shows(kToesBlack)) continue;
            asked += named;
            r.expect(named, who + ": the question names the polish that goes");
            if (++gone % 20 != 1) continue; // the whole way back, for some of them
            ++looked;
            const State there = r.now();
            r.s->undo(Who::Lucia); r.finish();
            r.expect(alike(r.now(), polished) && r.shows(kToesBlack) && !r.shows(kNaturalToes), who + ": Undo brings the polish back");
            (void)r.s->become(Who::Lucia, std::string(p.id)); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
            // Right after Undo the pretend game doesn't bring the head of some people a second time. The code from before does the same, and nothing changes then
            if (r.s->reply().how == How::Done) r.expect(alike(r.now(), there), who + ": the same again"); else { ++refused; r.expect(alike(r.now(), polished), who + ": refused, and nothing changed"); }
            r.save(); r.load(r.g.last_save, true); one_of_each(r, who + ", after a load");
            (void)r.s->own_look(Who::Lucia); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
            one_of_each(r, who + ", own look");
            r.expect(r.shows(kNaturalToes), who + ": natural toenails with her own look");
        }
        std::lock_guard l(out);
        std::cout << "toe polish by Ace, then a person: " << on << " people, the polish went for " << gone << ", named in " << asked << ", way back looked at for " << looked << ", refused a second time " << refused << "\n";
        ++checks; if (on < 600 || gone < 100) { ++failures; std::cout << "FAILED nails-7: too few people\n"; }
        break;
    }
    case 8: { // looks that came without toenails (an older Ace left them so), and polish that is in one look only
        const auto go = [](Rig& r, const char* p) { (void)(*p ? r.s->become(Who::Lucia, p) : r.s->own_look(Who::Lucia)); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); } };
        for (const char* p : {"", "andrea", "ali", "mandy"}) {
            const std::string who = std::string("no toenails, then ") + (*p ? p : "own look");
            Rig r(name, her({kFrench}));
            r.settle();
            const State first = r.now();
            r.expect(!count(drawn(first), kToe), who + ": the start has none");
            go(r, p);
            r.expect(r.s->reply().how == How::Done, who + ": " + r.s->reply().text);
            one_of_each(r, who);
            r.expect(r.shows(kNaturalToes), who + ": the natural ones are there");
            r.s->undo(Who::Lucia); r.finish();
            r.expect(alike(r.now(), first), who + ": Undo is exact:" + differs(r.now(), first));
        }
        const auto uneven = [](uint32_t others) { return [=](World& g) { // black toes in the look that shows, `others` in the rest
            her({kToesBlack, kFrench})(g);
            for (const uint32_t slot : {0x2750d0b2u, 0xa714bf1au}) { KitList& l = g.record(Who::Lucia, slot); std::erase_if(l, [](Kit k) { return k.id == kToesBlack; }); if (others) l.push_back({others}); }
        }; };
        for (const uint32_t others : {kNaturalToes, 0u}) for (const char* p : {"andrea", "mandy", ""}) {
            const std::string who = std::string(others ? "natural" : "none") + " in the other looks, then " + (*p ? p : "own look");
            Rig r(name, uneven(others));
            r.settle();
            go(r, p);
            const State s = r.now();
            for (const uint32_t slot : look_records(s)) r.expect(count(s.find(slot)->kits, kToe) <= 1, who + ": never two in one look");
            r.expect(count(drawn(s), kToe) == 1 && count(r.g.body(), kToe) == 1, who + ": the look that shows has one");
        }
        { // the game does not have the natural ones ready: the person goes on all the same, and Ace says what is missing
            Rig r(name, her({kToesBlack, kFrench}));
            r.g.pinned.erase(kNaturalToes);
            r.settle();
            r.does(r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kToesPink)), "pink toes");
            go(r, "andrea");
            r.expect(r.s->reply().how == How::Done, "natural ones not ready: the person is on: " + r.s->reply().text);
            const auto& l = r.s->reply().lines;
            r.expect(count(r.g.body(), kToe) == 1 || std::any_of(l.begin(), l.end(), [](const std::string& x) { return x.find("natural toenails ready") != std::string::npos; }), "natural ones not ready: Ace says so");
            r.expect(!r.shows(kNaturalToes), "natural ones not ready: they really were not there");
        }
        break;
    }
    case 6: { // Jason: his own have none, his pieces go on and off without a trace
        Rig r(name, [](World& g) { g.who = Who::Jason; for (const uint32_t k : {kHisFingers, kHisToes, 0x6afb626bu}) g.pinned.insert(k); });
        r.settle();
        const State first = r.now();
        for (const uint32_t k : {kHisFingers, kHisToes}) r.does(r.s->put_on(Who::Jason, r.s->pick(Who::Jason, k)), "his nails");
        r.expect(r.shows(kHisFingers) && r.shows(kHisToes), "both on");
        off(r, {kHisFingers}, "his fingers"); off(r, {kHisToes}, "his toes");
        for (const Record& b : first.records) r.expect(same_set(r.now().find(b.slot)->kits, b.kits), "nothing is left");
        r.nothing_left(name);
        break;
    }
    }
}
