// Codes and sliders, planned by share/ and put on by Session::change: how the menu will do it.
#include "ace/share/share.hpp" // before the test's own globals
#include "rig.hpp"

namespace share = ace::share;

void codes(Who w, const Wardrobe& x)
{
    Rig r(std::string("codes-") + (w == Who::Lucia ? "lucia" : "jason"), [w, &x](World& g) {
        g.who = w;
        for (Who c : {Who::Lucia, Who::Jason}) for (uint32_t slot : ace::live::record_slots()) (void)g.record(c, slot); // as in the real game. Without them share/ moves no slider
        g.pinned.insert(x.caps.front());
    });
    r.settle();
    const share::Lists lists{table, &items_index};
    const State first = r.now();
    const auto say = [](std::string_view s) { return std::string(s); };

    // an outfit is made with ordinary pieces, exported, taken off and imported again
    r.does(r.s->put_on(w, std::vector<Pick>{r.s->pick(w, x.shoes[1]), r.s->pick(w, x.watches[1]), r.s->pick(w, x.shirts[1])}), "three pieces");
    const State dressed = r.now();
    const auto code = share::export_outfit(lists, dressed, r.s->kept(w));
    r.expect(code.done && code.pieces >= 3, "the outfit as a code: " + code.sentence);
    r.does(r.s->undo(w), "undo");
    r.does(r.s->put_on(w, r.s->pick(w, x.ink[1])), "a tattoo or make-up, which a code leaves alone");

    const auto found = share::look_at(table, code.code);
    r.expect(found.is == share::Is::Outfit, "the code is read: " + found.sentence);
    const auto outfit = [&, o = found.outfit](const State& now, ace::hash::Earlier kept) {
        const auto p = share::plan_outfit(lists, now, o, {.kept = kept});
        return Planned{p.can == share::Can::Yes, say(p.problem), p.change.after, p.change.load, p.change.will_not_stay, p.kept, p.lines, p.change.carry};
    };
    r.does(r.s->change(w, outfit, "Outfit code"), "the outfit code");
    r.run(700);
    for (const uint32_t k : {x.shoes[1], x.watches[1], x.shirts[1], x.ink[1]}) r.expect(r.listed(k), "on after the code: " + r.s->name(w, k));
    for (const uint32_t k : {x.shoes[1], x.watches[1], x.shirts[1]}) r.expect(in(r.now().places, k), "stored");
    r.save(); r.load(r.g.last_save, true);
    r.expect(r.listed(x.watches[1]) && r.shows(x.watches[1]), "and after a restart");
    const State with_code = r.now();

    // sliders: planned without a word about Ace's other pieces, which must not be forgotten
    int moved = 0;
    for (std::size_t slider = 0; slider < 35 && moved < 3; ++slider) {
        const auto one = [&](const State& now, ace::hash::Earlier) {
            const auto p = share::plan_slider(lists, now, slider, 0);
            return Planned{p.can == share::Can::Yes, say(p.problem), p.change.after, p.change.load, p.change.will_not_stay, {}, p.lines};
        };
        State now;
        if (!r.s->read(w, now) || share::plan_slider(lists, now, slider, 0).can != share::Can::Yes) continue;
        r.expect(r.s->change(w, one, "Slider").how == How::Working, "a slider starts");
        if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
        if (r.s->reply().how == How::Failed) { r.expect(r.s->reply().text.find("Couldn't load") != std::string::npos, "a slider nobody brings: " + r.s->reply().text); r.alike_now(with_code, "nothing changed"); continue; }
        ++moved;
        r.run(700);
        r.expect(r.listed(x.watches[1]) && r.listed(x.ink[1]), "Ace's pieces are still known");
        r.does(r.s->undo(w), "undo of a slider");
        r.alike_now(with_code, "as before the slider");
    }
    r.expect(moved > 0, "a slider was moved");
    r.does(r.s->undo(w), "undo of the code"); r.does(r.s->undo(w), "undo of the tattoo");
    r.alike_now(first, "as at first");

    // the other character's code
    auto other = found.outfit;
    other.character = share::to_codes(w == Who::Lucia ? Who::Jason : Who::Lucia);
    const auto wrong = [&](const State& now, ace::hash::Earlier kept) { const auto p = share::plan_outfit(lists, now, other, {.kept = kept}); return Planned{p.can == share::Can::Yes, say(p.problem), p.change.after, p.change.load, {}, p.kept, {}}; };
    r.expect(r.s->change(w, wrong, "Outfit code").how == How::Working && r.finish() == How::Failed, "the other one's code is refused: " + r.s->reply().text);
    r.alike_now(first, "and nothing changed");
    { // a code with a hat: it goes on the person only, takes no place, and Ace says that it has to be put on again
        const uint32_t cap = x.caps.front();
        auto with = found.outfit;
        with.garments.push_back({cap, ace::swap::kBaseState});
        const auto hat = [&](const State& now, ace::hash::Earlier kept) {
            const auto p = share::plan_outfit(lists, now, with, {.kept = kept});
            return Planned{p.can == share::Can::Yes, say(p.problem), p.change.after, p.change.load, p.change.will_not_stay, p.kept, p.lines, p.change.carry};
        };
        r.log.clear();
        r.does(r.s->change(w, hat, "Outfit code"), "a code with a hat");
        const State on = r.now();
        r.expect(r.shows(cap) && on.places[0] == cap && std::none_of(on.records.begin(), on.records.end(), [&](auto& l) { return has(l.kits, cap); }), "the hat is on, in the game's own place and in no outfit");
        r.expect(std::count(on.places.begin(), on.places.end(), cap) == 1 && r.listed(x.watches[1]), "it uses no storage place, and the rest is on");
        const auto& lines = r.s->reply().lines;
        r.expect(std::any_of(lines.begin(), lines.end(), [](const std::string& l) { return l.find("again in the items menu") != std::string::npos; }), "and what to do after a load is said");
        // the log alone tells what happened
        for (const char* must : {"---- Outfit code on ", "before: places", "before: outfit ", "changed: ", "place 0: ", "on the person: ", "after: places 0=", "after: outfit ", "done: "}) r.expect(r.logged(must), std::string("the log has \"") + must + "\"");
        r.expect(!r.logged("other character: ") && !r.logged("hair list: "), "and names nothing that has not changed");
        KitList only;
        r.run(900);
        for (const Piece& p : r.s->wearing(w).pieces) if (p.again && p.shows) only.push_back(p.kit);
        const auto copied = share::export_outfit(lists, r.now(), r.s->kept(w), only);
        const auto back = share::look_at(table, copied.code).outfit;
        r.expect(only.size() == 1 && std::any_of(back.garments.begin(), back.garments.end(), [&](auto& g) { return g.item == cap; }), "and copied as a code it has the hat again");
        r.does(r.s->undo(w), "undo of the code with a hat");
        r.expect(!r.shows(cap), "the hat is off");
        // a question about something else names the hat too
        const auto ask = [&](const State& now, ace::hash::Earlier) { Planned p; p.ok = true; p.after = now; p.after.find(kWornRecord)->kits.push_back({x.watches[2]}); p.load = {{x.watches[2]}, {cap}}; p.carry = {{cap}}; p.will_not_stay = {x.watches[2]}; return p; };
        r.expect(r.s->change(w, ask, "x").how == How::Working && r.finish() == How::Asking, "it asks: " + r.s->reply().text);
        const auto& asked = r.s->reply().lines;
        r.expect(std::any_of(asked.begin(), asked.end(), [&](const std::string& l) { return l == r.s->name(w, cap) + ": after loading, put it on again in the items menu"; }), "the question says what a load does to the hat");
        r.s->answer(false); r.finish();
        r.expect(!r.shows(cap), "stop: nothing goes on");
    }
    r.nothing_left("codes");
}
