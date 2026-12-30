// Sentences shown in the real game that were not true:
// 0 - with a person: "the haircut comes off, Undo brings it back" and right after it "the haircut may come back"
// 1 - after an outfit code with a cap: the cap named twice
// 2 - after a face alone: "Lucia looks like someone Ace can't name"
#include "ace/share/share.hpp" // before the test's own globals
#include "rig.hpp"

namespace share = ace::share;
namespace {
std::string all(const Reply& r) { std::string t = r.text; for (const auto& l : r.lines) t += " | " + l; return t; }
int times(const std::string& t, const std::string& what) { int n = 0; for (std::size_t at = 0; (at = t.find(what, at)) != std::string::npos; at += what.size()) ++n; return n; }
bool in_theirs(const Person& p, uint32_t k) { return has(kits(p.face), k) || has(kits(p.hair), k); }
void yes(Rig& r) { r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } }
}

void notes(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x, const std::string& his_person)
{
    const std::string me = std::string("notes-") + (w == Who::Lucia ? "lucia" : "jason") + std::to_string(part);
    if (part == 0) for (const bool goes : {true, false}) { // the wardrobe lets go of the barber's row, or answers 0 as the real one did
        Rig r(me + (goes ? "-goes" : "-stays"), start);
        r.settle();
        const auto rows = r.now().hair_rows;
        r.expect(!rows.empty(), "there is a haircut from the barber");
        if (!goes) r.g.break_native(ace::live::n::kRemoveRow, Bad::Zero);
        (void)r.s->become(w, w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : his_person, kFace | kHair); yes(r);
        const std::string said = all(r.s->reply());
        r.expect(r.s->reply().how == How::Done && (r.now().hair_rows != rows) == goes, "the person is on, and the row is " + std::string(goes ? "gone: " : "still there: ") + said);
        const auto& lines = r.s->reply().lines;
        r.expect(std::count_if(lines.begin(), lines.end(), [](auto& l) { return l.find("haircut") != std::string::npos; }) == 1, "one note about the haircut: " + said);
        r.expect((said.find("comes off") != std::string::npos) == goes && (said.find("pick another cut at the barber") != std::string::npos) == !goes, "and it is the true one: " + said);
        r.g.mend();
        r.does(r.s->undo(w), "undo");
        r.expect(r.now().hair_rows == rows, "the haircut is as before");
    }
    if (part == 1) for (const int hats : {1, 2}) for (const bool taken : {true, false}) {
        Rig r(me + "-" + std::to_string(hats) + (taken ? "" : "-not-taken"), [&](World& g) {
            g.who = w;
            for (Who c : {Who::Lucia, Who::Jason}) for (uint32_t slot : ace::live::record_slots()) (void)g.record(c, slot);
            g.pinned.insert(x.caps.front()); g.pinned.insert(x.glasses.front());
        });
        r.keeps_hats = taken;
        r.settle();
        const share::Lists lists{table, &items_index};
        const State first = r.now();
        r.does(r.s->put_on(w, std::vector<Pick>{r.s->pick(w, x.shoes[1]), r.s->pick(w, x.shirts[1])}), "two pieces");
        auto outfit = share::look_at(table, share::export_outfit(lists, r.now(), r.s->kept(w)).code).outfit;
        r.does(r.s->undo(w), "undo");
        outfit.garments.push_back({x.caps.front(), kBaseState});
        if (hats == 2) outfit.garments.push_back({x.glasses.front(), kBaseState});
        (void)r.s->change(w, [&](const State& now, ace::hash::Earlier kept) {
            const auto p = share::plan_outfit(lists, now, outfit, {.kept = kept});
            return Planned{p.can == share::Can::Yes, std::string(p.problem), p.change.after, p.change.load, p.change.will_not_stay, p.kept, p.lines, p.change.carry};
        }, "Outfit code"); yes(r);
        const std::string said = all(r.s->reply());
        r.expect(r.s->reply().how == How::Done && r.shows(x.caps.front()), "the code is on: " + said);
        std::string notes;
        for (const auto& l : r.s->reply().lines) notes += l + " | ";
        for (const uint32_t k : hats == 2 ? std::vector<uint32_t>{x.caps.front(), x.glasses.front()} : std::vector<uint32_t>{x.caps.front()}) r.expect(times(notes, r.s->name(w, k)) == 1, r.s->name(w, k) + " is named once: " + notes);
        r.expect((notes.find("on again in the items menu") != std::string::npos) == taken, std::string(taken ? "what to do after a load is said: " : "nothing false is said about the items menu: ") + notes);
    }
    if (part == 2) {
        // two people with one head, and two that differ only in their hair: the one that was put on, not the other
        const std::vector<std::string> people = w == Who::Lucia ? std::vector<std::string>{"s_f_y_aa_dancernine1nine_00", "s_f_y_aa_dancernine1nine_00_face2", "cm_k26", "g_f_m_san4san_00_hair13", "g_f_m_san4san_00_hair6"} : std::vector<std::string>{his_person};
        for (const std::string& id : people) {
            const Person* p = find_person(w, id);
            Rig r(me + "-" + id, start);
            r.settle();
            r.expect(p != nullptr, "the person is in the list");
            if (!p) continue;
            const auto look = [&]() -> const Look& { r.run(700); return r.s->status().look[static_cast<int>(w)]; };
            const auto named = [&](const std::string& when, bool face_only) {
                const Look& l = look();
                r.expect(l.person == p, id + ", " + when + ": it is said whose face it is, not " + (l.person ? std::string(l.person->name) : l.own_face ? "the own one" : "nobody Ace can name"));
                r.expect(l.face_only == face_only, id + ", " + when + (face_only ? ": only the face" : ": face and hair"));
            };
            r.expect(look().own_face && !look().person, "the own face first");
            (void)r.s->become(w, id, kFace); yes(r);
            r.expect(r.s->reply().how == How::Done, "the face alone: " + all(r.s->reply()));
            named("the face alone", true);
            r.save(); r.load(r.g.last_save, true);
            named("after a restart", true);
            const auto other = [&](const std::vector<uint32_t>& l) { for (const uint32_t k : l) if (!in_theirs(*p, k)) return k; return l[0]; };
            (void)r.s->put_on(w, r.s->pick(w, other(x.brows))); yes(r);
            r.expect(r.s->reply().how == How::Done, "other brows: " + all(r.s->reply()));
            named("with other brows", true);
            (void)r.s->put_on(w, r.s->pick(w, other(x.hair))); yes(r);
            named("with other hair", true);
            r.save(); r.load(r.g.last_save, true);
            named("with both, after a restart", true);
            for (int i = 0; i < 3; ++i) r.does(r.s->undo(w), "undo");
            r.expect(look().own_face && !look().person, "undone: the own face");
            (void)r.s->become(w, id, kFace | kHair); yes(r);
            named("face and hair", false);
            r.does(r.s->own_look(w), "own look");
            r.expect(look().own_face && !look().person, "the own look: nobody else is named");
        }
    }
}
