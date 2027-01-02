// Two things the real game showed:
// - it answers a new look by changing something itself, and Ace stopped with "Something changed in the meantime";
// - hats, glasses and headphones: it keeps what is worn in place 0, 1 or 22 itself, and takes it off at every load.
#include "rig.hpp"

static const Piece* worn_piece(Rig& r, Who w, uint32_t k)
{
    r.run(900);
    for (const auto& p : r.s->wearing(w).pieces) if (p.kit.id == k) return &p;
    return nullptr;
}
static bool says(const Reply& r, const std::string& t) { return r.text.find(t) != std::string::npos || std::any_of(r.lines.begin(), r.lines.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); }
static bool in_records(const State& s, uint32_t k) { return std::any_of(s.records.begin(), s.records.end(), [&](auto& r) { return has(r.kits, k); }); }
static std::string where(const State& s, uint32_t k)
{
    std::string t;
    for (auto& r : s.records) if (has(r.kits, k)) { char b[16]; std::snprintf(b, sizeof b, " %08x", r.slot); t += b; }
    for (int i = 0; i < kPlaces; ++i) if (s.places[i] == k) t += " place " + std::to_string(i);
    return t.empty() ? " nowhere" : t;
}
static State with(State s, int place, uint32_t k) { s.places[place] = k; return s; }

void hats(Who w, int part, const Wardrobe& x, const std::string& his_person)
{
    const auto plays = [w](World& g) { g.who = w; };
    const std::string me = std::string("hats-") + (w == Who::Lucia ? "lucia" : "jason") + std::to_string(part);
    struct Kind { const char* name; const std::vector<uint32_t>* l; int place; };
    const Kind kinds[] = {{"cap", &x.caps, 0}, {"glasses", &x.glasses, 1}, {"headphones", &x.phones, 22}};
    if (part == 0) for (const Kind& kind : kinds) { // on, saved, loaded, on again, undone
        Rig r(me + kind.name, [&](World& g) { plays(g); if (!kind.l->empty()) g.pinned.insert(kind.l->front()); }); // pinned: her only headphones go on only while the game has them loaded
        r.settle();
        r.expect(!kind.l->empty(), "there is one to test");
        if (kind.l->empty()) continue;
        const State first = r.now(); const KitList body = r.g.body();
        const uint32_t k = kind.l->front();
        const Can before = r.s->can_go_on(w, k);
        r.expect(before.now && !before.on && before.stays && before.again, "it can go on, and the menu can say that it has to be put on again: " + before.why + (before.now ? "" : " not now") + (before.on ? " on" : "") + (before.stays ? "" : " does not stay") + (before.again ? "" : " not again"));
        const auto need = r.s->places_needed(w, {r.s->pick(w, k)});
        r.expect(need.known && need.more == 0, "it needs no storage place, says " + std::to_string(need.more));
        r.does(r.s->put_on(w, r.s->pick(w, k)), "on");
        const State on = with(first, kind.place, k);
        r.alike_now(on, "only the game's own place is different");
        r.expect(r.shows(k) && !in_records(r.now(), k), "it is on, and in no outfit");
        r.expect(says(r.s->reply(), "Save the game to keep it.") && says(r.s->reply(), "on again in the items menu."), "says what to do after a load: " + (r.s->reply().lines.empty() ? std::string("nothing") : r.s->reply().lines[0]));
        const Piece* p = worn_piece(r, w, k);
        r.expect(p && p->again && p->keeps == Keeps::Place && p->place == kind.place && p->off && p->why.empty(), "the Wearing page knows it, and can take it off");
        const Can now = r.s->can_go_on(w, k);
        r.expect(now.on && now.again && !now.now, "the card says that it is on");
        r.expect(r.s->put_on(w, r.s->pick(w, k)).how == How::Working && r.finish() == How::Failed && says(r.s->reply(), "already on"), "a second time does nothing: " + r.s->reply().text);
        for (const bool page : {false, true}) { // off the person only, by the card and by the Wearing page. The items menu keeps it
            const KitList dressed = r.g.body();
            r.does(page ? r.s->remove(w, {k}) : r.s->take_off(w, k), "off");
            r.expect(!r.shows(k) && says(r.s->reply(), "Still in the items menu"), "it is off, and it says where it is: " + r.s->reply().text);
            KitList less = dressed; std::erase_if(less, [&](Kit x) { return x.id == k; });
            r.expect(same_set(r.g.body(), less), "and nothing else is");
            r.alike_now(on, "the lists and places are as they were");
            r.expect(!worn_piece(r, w, k), "Wearing has it no more");
            r.expect(r.s->remove(w, {k}).how == How::Working && r.finish() == How::Failed && says(r.s->reply(), "not on right now"), "a second time: " + r.s->reply().text);
            r.does(r.s->undo(w), "undo of off"); r.expect(r.shows(k) && same_set(r.g.body(), dressed), "on again"); r.alike_now(on, "as before");
        }
        r.save();
        r.expect(r.s->status().news_text.starts_with("Saved."), "saved: " + r.s->status().news_text);
        r.load(r.g.last_save, true);
        r.alike_now(on, "after a restart");
        r.expect(!r.shows(k), "the pretend game takes it off at a load, as the real one does");
        r.expect(r.s->can_go_on(w, k).now, "it can go on again");
        r.does(r.s->put_on(w, r.s->pick(w, k)), "on again"); r.alike_now(on, "the same place"); r.expect(r.shows(k), "on again");
        r.does(r.s->undo(w), "undo of that");
        r.alike_now(on, "it was in the items menu before that too");
        r.does(r.s->undo(w), "undo of the first");
        r.expect(same_set(r.g.body(), body), "nothing of it is on");
        if (first.places[kind.place]) r.alike_now(first, "the one from before is back");
        else r.expect(alike(r.now(), on) && says(r.s->reply(), "is still in the items menu. Take it off there."), "there was none before: says so");
        r.nothing_left("end");
    }
    if (part == 1) { // one after the other, other clothes in between, and every storage place full
        Rig r(me, [&](World& g) { g.who = w; for (auto& c : g.chars) for (int i = 2; i < 22; ++i) if (!c.places[i]) c.places[i] = 0x72007200u + static_cast<uint32_t>(i) * 0x10001u; });
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[0])), "a cap with no storage place left"); r.alike_now(with(first, 0, x.caps[0]), "cap");
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[1])), "another cap"); r.alike_now(with(first, 0, x.caps[1]), "another cap");
        r.expect(r.shows(x.caps[1]) && !r.shows(x.caps[0]), "only one is on");
        r.does(r.s->put_on(w, r.s->pick(w, x.glasses[0])), "glasses"); r.alike_now(with(with(first, 0, x.caps[1]), 1, x.glasses[0]), "glasses");
        r.expect(r.shows(x.caps[1]) && r.shows(x.glasses[0]), "both are on");
        r.does(r.s->undo(w), "undo glasses"); r.alike_now(with(first, 0, x.caps[1]), "glasses undone");
        r.does(r.s->undo(w), "undo the second cap"); r.alike_now(with(first, 0, x.caps[0]), "the first cap is back");
        r.expect(r.shows(x.caps[0]) && !r.shows(x.caps[1]), "and on");
        int n = 0; // versions: no outfit holds them, only the person shows them
        for (uint32_t i = 0; i < items_index.size() && n < 3; ++i) {
            const auto it = items_index.at(i);
            if (it.state_count < 2 || Rig::game_place(it.id) < 0 || (it.who && !(it.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason)))) continue;
            const uint32_t v = it.states[0] == kBaseState ? it.states[1] : it.states[0];
            r.g.pinned.insert(it.id); r.run(700);
            const Pick a = r.s->pick(w, it.id, v), b = r.s->pick(w, it.id, kBaseState);
            if (!a.ok() || !b.ok() || a.ask_game) continue;
            ++n;
            const auto shown = [&] { for (Kit k : r.g.body()) if (k.id == it.id) return k.state ? k.state : kBaseState; return 0u; };
            const std::string what = std::string(it.name) + ", another version";
            r.does(r.s->put_on(w, a), what); r.expect(shown() == v, what + ": shows");
            r.does(r.s->put_on(w, b), what + ": normal"); r.expect(shown() == kBaseState, what + ": the normal one shows");
            r.expect(!in_records(r.now(), it.id) && r.now().places[Rig::game_place(it.id)] == it.id, what + ": only in the game's place");
            r.does(r.s->undo(w), what + ": undo"); r.expect(shown() == v, what + ": Undo brings the version back");
            r.does(r.s->undo(w), what + ": undo of the first"); r.expect(shown() == 0, what + ": off");
        }
        r.expect(n > 0, "a hat with versions was tried");
        r.nothing_left("end");
    }
    if (part == 2) { // with other pieces in one step, and with a person
        Rig r(me, plays);
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, {r.s->pick(w, x.caps[0]), r.s->pick(w, x.shoes[1]), r.s->pick(w, x.glasses[0])}), "cap, shoes and glasses");
        r.expect(r.now().places[0] == x.caps[0] && r.now().places[1] == x.glasses[0] && r.listed(x.shoes[1]) && in(r.now().places, x.shoes[1]) && !in_records(r.now(), x.caps[0]), "each where it belongs");
        r.does(r.s->undo(w), "undo"); r.alike_now(first.places[0] ? first : with(first, 0, x.caps[0]), "all three");
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[0])), "cap");
        r.does(r.s->become(w, w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : his_person, kFace | kHair), "a person under the cap");
        r.expect(r.now().places[0] == x.caps[0], "the cap stays");
        r.does(r.s->undo(w), "undo the person"); r.alike_now(with(first, 0, x.caps[0]), "the cap is still there");
        int n = 0;
        for (const Person& p : people()) if (p.who == w && p.has(kPClothes) && p.model_key && n < 6 && r.s->offered(p)) { // people whose clothes have a hat or glasses in them
            uint32_t hat = 0; for (Kit k : part_kits(p, Group::Clothes)) if (Rig::game_place(k.id) >= 0) hat = k.id;
            if (!hat) continue;
            const State was = r.now();
            const Reply a = r.s->become(w, p.id, kClothes);
            if (a.how != How::Working || r.finish() == How::Failed) continue;
            if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); }
            r.expect(r.s->reply().how == How::Done, std::string(p.id) + " goes on, says " + r.s->reply().text);
            if (!r.shows(hat)) continue; // it did not load
            ++n;
            const State on = r.now();
            r.expect(!in_records(on, hat) && on.places[Rig::game_place(hat)] == hat && std::count(on.places.begin(), on.places.end(), hat) == 1, std::string(p.id) + ": the hat " + r.s->name(w, hat) + " is only in the game's place, " + where(was, hat) + " before, now" + where(r.now(), hat));
            r.expect(says(r.s->reply(), "on again in the items menu."), std::string(p.id) + ": says so");
            r.rules(p.id);
            r.does(r.s->undo(w), std::string("undo ") + p.id); r.alike_now(was, std::string("undo ") + p.id);
        }
        r.expect(n == (w == Who::Jason), "the one whole person with glasses among his clothes, the hitman: " + std::to_string(n));
        r.nothing_left("end");
    }
    if (part == 3) { // the game does not take it: Ace promises nothing
        Rig r(me, plays);
        r.keeps_hats = false;
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[0])), "on");
        r.alike_now(first, "nothing is written"); r.expect(r.shows(x.caps[0]), "it shows");
        r.expect(says(r.s->reply(), "Gone after the next load") && !says(r.s->reply(), "on again in the items menu"), "the truth: " + r.s->reply().text);
        const Piece* p = worn_piece(r, w, x.caps[0]);
        r.expect(p && !p->again && p->keeps == Keeps::No, "and on the Wearing page");
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "undo writes nothing either");
        r.expect(!r.shows(x.caps[0]) && !r.s->status().can_undo, "it is off again, and nothing is left to undo: " + r.s->reply().text);
        r.does(r.s->put_on(w, r.s->pick(w, x.shirts[1])), "a shirt"); const State shirt = r.now(); const KitList in_shirt = r.g.body();
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[0])), "the cap over it"); r.does(r.s->put_on(w, r.s->pick(w, x.caps[1])), "another cap");
        r.does(r.s->undo(w), "undo of the other"); r.expect(r.shows(x.caps[0]) && !r.shows(x.caps[1]), "the first cap is on again: " + r.s->reply().text);
        r.does(r.s->undo(w), "undo of the cap"); r.alike_now(shirt, "the shirt stays"); r.expect(same_set(r.g.body(), in_shirt), "only the shirt");
        r.does(r.s->undo(w), "undo of the shirt"); r.alike_now(first, "all as before"); r.expect(!r.shows(x.caps[0]), "no cap");
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[0])), "on once more");
        r.keeps_hats = true; r.run(2'000); // the game takes it only now
        r.expect(r.now().places[0] == x.caps[0], "the game has taken it late");
        r.does(r.s->undo(w), "undo of that"); r.expect(!r.shows(x.caps[0]), "it is off: " + r.s->reply().text);
    }
    if (part == 4) for (const bool holds : {true, false}) { // it goes wrong after it was on, and with an old cap nobody brings any more
        Rig r(me + (holds ? "a" : "b"), [&](World& g) { g.who = w; g.chars[static_cast<int>(w)].places[0] = holds ? x.caps[1] : 0x65656566; });
        r.settle();
        const State first = r.now(); const KitList body = r.g.body();
        r.s->put_on(w, r.s->pick(w, x.caps[0]));
        r.expect(r.until([&] { return r.shows(x.caps[0]); }, 100'000), "it is tried on");
        r.s->cancel();
        r.expect(r.finish() == How::Failed, "stopped, says " + r.s->reply().text);
        r.expect(same_set(r.g.body(), body), "it is off again");
        if (holds) { r.alike_now(first, "the old cap is in its place again"); r.expect(!says(r.s->reply(), "items menu"), "nothing to tell"); }
        else r.expect(says(r.s->reply(), "Your hat is not back yet.") && !says(r.s->reply(), "Nothing was"), "says what is not as before: " + r.s->reply().text);
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[2])), "the next one works"); r.does(r.s->undo(w), "undo");
        r.expect(same_set(r.g.body(), body), "off");
        r.nothing_left("end");
    }
    if (part == 5) { // the player takes another cap in the items menu: Undo leaves that one alone
        Rig r(me, plays);
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, {r.s->pick(w, x.caps[0]), r.s->pick(w, x.shoes[1])}), "cap and shoes"); r.save();
        std::erase_if(r.g.body(), [&](Kit k) { return k.id == x.caps[0]; });
        r.g.pinned.insert(x.caps[3]); r.g.body().push_back({x.caps[3]}); // the game does this itself
        r.run(2'000);
        r.expect(r.now().places[0] == x.caps[3], "the player's own cap");
        r.does(r.s->undo(w), "undo");
        r.alike_now(with(first, 0, x.caps[3]), "the shoes go, the player's cap stays");
        r.expect(r.shows(x.caps[3]) && !r.shows(x.shoes[1]), "on screen too");
        r.nothing_left("end");
    }
}

// The game changes something itself in the moment somebody is dressed anew, for every kind of piece. Before, every one of these ended
// with "Something changed in the meantime. Try again."
void answers(Who w, int kind, const Wardrobe& x, const std::string& his_person)
{
    const std::string me = std::string("answers-") + (w == Who::Lucia ? "lucia" : "jason") + std::to_string(kind);
    const auto copy_look = [w](World& g, uint32_t slot) {
        KitList l = g.record(w, kBaseLook);
        std::reverse(l.begin(), l.end());
        for (Kit& k : l) if (role_of(w, k.id) == Role::Hair || k.id == 0x07f3877b) k.state = 0x5981c47e;
        g.record(w, slot) = l;
    };
    const auto free_place = [w](World& g) { for (int i : {11, 10, 9, 8, 7, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21}) if (auto& p = g.chars[static_cast<int>(w)].places[i]; !p) { p = 0x65656567; break; } g.sync_places(); };
    struct Answer { const char* name; std::function<void(World&)> does; };
    const Answer all[] = {
        {"look", [=](World& g) { copy_look(g, 0x2750d0b2); }}, // this one is in the real save
        {"other", [=](World& g) { copy_look(g, 0x13cbed55); }},
        {"last", [=](World& g) { g.chars[static_cast<int>(w)].last = 0xfefd631d; }},
        {"place", free_place},
        {"both", [=](World& g) { copy_look(g, 0x2750d0b2); copy_look(g, 0x13cbed55); free_place(g); }}};
    const std::vector<uint32_t>* lists[] = {&x.shoes, &x.watches, &x.shirts, &x.hair, &x.colours, &x.brows, &x.beards, &x.ink, &x.caps, &x.glasses};
    for (const Answer& a : all) {
        if (kind < 10 && lists[kind]->size() < 2) return; // Lucia has no beards
        Rig r(me + a.name, [&](World& g) { g.who = w; });
        r.settle();
        const State first = r.now();
        r.answer = a.does;
        const uint32_t k = kind < 10 ? (*lists[kind])[1] : 0;
        const std::string what = std::string(a.name) + (k ? ", " + r.s->name(w, k) : kind == 10 ? ", a person" : ", own look");
        if (kind == 11) { r.answer = {}; r.does(r.s->become(w, w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : his_person, kFace | kHair), "first a person"); r.answer = a.does; }
        r.does(k ? r.s->put_on(w, r.s->pick(w, k)) : kind == 10 ? r.s->become(w, w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : his_person, kFace | kHair) : r.s->own_look(w), what);
        r.expect(!r.answer, what + ": the game did change something");
        r.expect(r.logged("job: changed after putting it on: "), what + ": the log says what");
        r.expect(!k || r.shows(k), what + ": it is on");
        copy_look(r.g, 0x2750d0b2); // and once more before the save, as in the real game
        r.save();
        r.expect(r.s->status().news_text.starts_with("Saved."), what + ": saved, says " + r.s->status().news_text);
        const State then = r.now();
        r.load(r.g.last_save, true);
        r.alike_now(then, what + ": after a restart");
        r.expect(r.s->status().dont_save.empty() && r.s->status().can_undo, what + ": known again");
        r.does(r.s->undo(w), what + ": undo");
        if (kind != 11) {
            r.expect(!k || !in_records(r.now(), k), what + ": it is in no outfit any more");
            r.expect(same_set(r.now().find(kBaseLook)->kits, first.find(kBaseLook)->kits), what + ": the own face and hair");
        }
        r.nothing_left(what);
    }
}
