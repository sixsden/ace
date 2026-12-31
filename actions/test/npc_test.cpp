// Looks out of the codes of another tool: read by share/, put on by Session::put_on_look, in the pretend game
#include "ace/share/share.hpp"
#include "rig.hpp"
#include "../../share/test/npc_codes.hpp"

namespace share = ace::share;
namespace {
using Part2 = CodePiece::Part;
std::function<Planner(const std::vector<uint32_t>&)> clothes_of(Who w)
{
    return [w](const std::vector<uint32_t>& list) -> Planner {
        ace::codes::Outfit o; o.character = share::to_codes(w);
        for (uint32_t k : list) o.garments.push_back({k, ace::swap::kBaseState});
        return [o](const State& now, ace::hash::Earlier kept) {
            const auto p = share::plan_outfit({table, &items_index}, now, o, {.kept = kept});
            return Planned{p.can == share::Can::Yes, std::string(p.problem), p.change.after, p.change.load, p.change.will_not_stay, p.kept, p.lines, p.change.carry};
        };
    };
}
How on(Rig& r, Who w, const std::vector<uint32_t>& pieces, const std::vector<uint32_t>& without = {})
{
    const Reply a = r.s->put_on_look(w, pieces, without, clothes_of(w));
    if (a.how != How::Working) return a.how;
    for (int i = 0; i < 6 && r.finish() == How::Asking; ++i) r.s->answer(true);
    r.run(1'500);
    return r.s->reply().how;
}
bool worn(Rig& r, uint32_t k) { const State s = r.now(); return r.shows(k) || std::any_of(s.records.begin(), s.records.end(), [&](auto& x) { return (x.slot == kBaseLook || x.slot == kWornRecord) && has(x.kits, k); }); }
}

void npc_code(Who w, int part, const std::function<void(World&)>& start)
{
    const std::string c = w == Who::Lucia ? "lucia" : "jason";
    const auto a = share::read_npcs(kNpcHostess)[0].pieces, b = share::read_npcs(kNpcTourist)[0].pieces;
    Rig r("npc-" + c + std::to_string(part), [&](World& g) { start(g); for (auto* l : {&a, &b}) for (uint32_t k : *l) if (!g.known(k)) g.pinned.insert(k); });
    r.settle(); r.run(1'000);
    const State first = r.now();
    if (w == Who::Jason) { // both are women
        for (auto* l : {&a, &b}) { const auto look = r.s->read_look(w, *l); r.expect(look.problem.find("Play as Lucia") != std::string::npos, "refused: " + look.problem); r.refuses(r.s->put_on_look(w, *l, {}, clothes_of(w)), "Lucia", "a code for the other one"); }
        r.alike_now(first, "nothing changed");
        return r.nothing_left("npc");
    }
    const auto& code = part % 2 ? b : a;
    const auto look = r.s->read_look(w, code);
    if (part < 2) {
        std::lock_guard l(out);
        std::cout << "code " << part << ": " << (look.person ? look.person->name : "nobody") << " " << look.problem << " places " << look.places << " free " << look.free << "\n";
        for (auto& p : look.pieces) std::cout << "   " << std::hex << p.kit << std::dec << " part " << int(p.part) << (p.core ? " core" : "") << (p.skin ? " skin" : "") << (p.place ? " place " : " ") << p.name << " [" << p.label << "] " << p.why << "\n";
    }
    r.expect(look.problem.empty() && look.person && look.pieces.size() == code.size(), "the code is understood: " + look.problem);
    const auto of = [&](Part2 q) { std::vector<uint32_t> l; for (auto& p : look.pieces) if (p.part == q) l.push_back(p.kit); return l; };
    const auto put = [&](const std::vector<uint32_t>& without, const std::string& what) {
        r.expect(on(r, w, code, without) == How::Done, what + ": " + r.s->reply().text);
        r.rules(what);
        for (auto& p : look.pieces) {
            const bool off = !p.why.empty() || std::find(without.begin(), without.end(), p.kit) != without.end();
            if (!off) r.expect(worn(r, p.kit), what + ": on is " + p.name);
            else if (!has(first.find(kBaseLook)->kits, p.kit) && !table.is_own(w, p.kit)) r.expect(!worn(r, p.kit), what + ": left out is " + p.name);
        }
        r.expect(r.s->status().can_undo, what + ": can be undone");
    };
    const auto back = [&](const std::string& what) { r.does(r.s->undo(w), what + ": undo"); r.alike_now(first, what + ": one Undo gives everything back"); };
    if (part < 2) {
        put({}, "all of it");
        r.expect(r.s->reply().text.find("Save the game") != std::string::npos, "says to save: " + r.s->reply().text);
        const Look& shown = r.s->status().look[0];
        r.expect(shown.person && shown.person->name == std::string(look.person->name), "the menu knows whose face it is");
        r.refuses(r.s->put_on_look(w, code, {}, clothes_of(w)), "already on", "a second time");
        // taken off with something of the code on already: no question about pieces that come right back
        r.does(r.s->undo(w), "undo");
        r.does(r.s->put_on(w, r.s->pick(w, code[part ? 20 : 10])), "one piece of it by hand"); r.run(1'500);
        const State one = r.now();
        r.expect(r.s->put_on_look(w, code, {}, clothes_of(w)).how == How::Working, "starts");
        r.finish();
        r.expect(r.s->reply().text.find("also takes off") == std::string::npos, "no question about its own piece: " + r.s->reply().text);
        for (int i = 0; i < 6 && r.s->reply().how == How::Asking; ++i) { r.s->answer(true); r.finish(); }
        r.run(1'500);
        r.does(r.s->undo(w), "undo"); r.alike_now(one, "the piece from before is back"); r.does(r.s->undo(w), "undo");
        r.expect(on(r, w, code) == How::Done, "on again");
        r.save(); r.run(2'000);
        back("all of it");
    } else if (part < 4) {
        for (Part2 q : {Part2::Face, Part2::Hair, Part2::Body, Part2::Clothes}) { // each group alone
            std::vector<uint32_t> without;
            for (auto& p : look.pieces) if (p.part != q) without.push_back(p.kit);
            if (of(q).empty()) continue;
            const std::string what = "only group " + std::to_string(int(q));
            put(without, what); back(what);
        }
        for (Part2 q : {Part2::Face, Part2::Hair, Part2::Body, Part2::Clothes}) { const std::string what = "all but group " + std::to_string(int(q)); put(of(q), what); back(what); }
    } else if (part < 6) {
        std::vector<uint32_t> core;
        for (auto& p : look.pieces) if (p.core) core.push_back(p.kit);
        for (auto& p : look.pieces) if (!p.core && p.why.empty()) { put({p.kit}, "without " + p.name); back("without " + p.name); }
        r.refuses(r.s->put_on_look(w, code, {core[0]}, clothes_of(w)), "together", "half a face");
        std::vector<uint32_t> all = code;
        r.refuses(r.s->put_on_look(w, code, all, clothes_of(w)), "Nothing is ticked", "nothing ticked");
        r.alike_now(first, "nothing changed");
    } else {
        uint32_t child = 0;
        for (uint32_t i = 0; i < table.size() && !child; ++i) if (table.is_child(table.id_at(i))) child = table.id_at(i);
        auto bad = code; bad.push_back(child);
        r.expect(r.s->read_look(w, bad).pieces.empty(), "a child's piece: nothing of the code is offered");
        r.refuses(r.s->put_on_look(w, bad, {child}, clothes_of(w)), "child", "also when it is not ticked");
        bad = code; bad.push_back(0x12341234);
        const auto odd = r.s->read_look(w, bad);
        r.expect(odd.problem.empty() && odd.pieces.back().why == "Ace doesn't know this piece.", "an unknown piece is left out");
        r.expect(on(r, w, bad) == How::Done && !worn(r, 0x12341234), "and the rest goes on: " + r.s->reply().text);
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "as before");
        auto headless = code;
        std::erase_if(headless, [&](uint32_t k) { return ace::swap::role_of(w, k) == Role::Head; });
        const auto h = r.s->read_look(w, headless);
        for (auto& p : h.pieces) if (p.core) r.expect(!p.why.empty(), "eyes without the head stay off");
        r.expect(on(r, w, headless) == How::Done, "without a head in it: " + r.s->reply().text);
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "as before");
        r.expect(!r.s->read_look(w, {}).problem.empty() && !r.s->read_look(w, {0x12341234}).problem.empty(), "nothing in it");
        // saved, and after a restart
        r.expect(on(r, w, code) == How::Done, "on: " + r.s->reply().text);
        r.save(); r.load(r.g.last_save, true);
        r.expect(worn(r, code.back()) || part == 6, "still on after a restart");
        r.rules("after a restart");
    }
    r.nothing_left("npc");
}

// Seen in the real game: a piece of the code was in the outfit and not on her, and it was the one that should have covered.
void npc_not_shown(int part, const std::function<void(World&)>& start)
{
    constexpr uint32_t kPiece = 0x3efa68a5, kOwnBriefs = 0xf5434f36, kOwnBra = 0x39d4343a;
    const Who w = Who::Lucia;
    const auto code = share::read_npcs(kNpcHostess)[0].pieces;
    const bool brought = part == 0, undrawn = part == 1 || part == 4, already = part == 3; // 2: nobody can be found who brings it
    Rig r("npc-not-shown" + std::to_string(part), [&](World& g) {
        start(g);
        for (uint32_t k : code) if (!g.known(k) && k != kPiece) g.pinned.insert(k);
        if (undrawn || already) g.pinned.insert(kPiece), g.undrawn.insert(kPiece);
        else g.lingering[kPiece] = g.now + 3'000'000; // still there, and nobody holds it
        if (already) { auto& l = g.record(w, kWornRecord); std::erase_if(l, [&](Kit k) { return k.id == kOwnBriefs; }); l.push_back({kPiece}); std::erase_if(g.body(), [&](Kit k) { return k.id == kOwnBriefs; }); }
        if (part == 4) g.undrawn.insert(kOwnBriefs);
    });
    r.g.stores_nowhere.insert(kPiece); // it has the game's mark: storing it says yes and does nothing
    if (brought) r.g.more_outfits.insert(0x31979dc0u), r.wears[kPiece] = {0x93c2cf3838498dd7ull, 0x31979dc0u};
    r.settle(); r.run(1'000);
    const State first = r.now();
    const auto listed_on = [&](uint32_t k) { const State s = r.now(); return has(s.find(kWornRecord)->kits, k); };
    if (already) { // any other action finds it, and mends it
        const auto shirt = wardrobe[static_cast<int>(w)].watches.front();
        r.does(r.s->put_on(w, r.s->pick(w, shirt)), "another piece"); r.run(1'500);
        r.expect(r.shows(kOwnBriefs) && r.shows(shirt), "underwear is on with it: " + r.s->reply().text);
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "Undo is exact, also here");
        return r.nothing_left("not shown");
    }
    bool open = false; // at any moment, also while it is tried on
    const auto old_watch = r.g.watch;
    r.g.watch = [&](uint64_t h) { if (old_watch) old_watch(h); if (r.g.who == w && !r.shows(kOwnBriefs) && !r.shows(kPiece)) open = true; };
    const How how = on(r, w, code);
    r.g.watch = old_watch;
    if (part != 4) r.expect(!open, "covered the whole time");
    if (part == 4) { // not even her own underwear shows: nothing may be written
        r.expect(how == How::Failed, "refused: " + r.s->reply().text);
        r.alike_now(first, "nothing is written");
        return r.nothing_left("not shown");
    }
    r.expect(how == How::Done, "it goes on: " + r.s->reply().text);
    r.rules("on");
    if (brought) {
        r.expect(r.shows(kPiece) && listed_on(kPiece), "somebody was asked for it: it shows");
        r.expect(listed_on(kOwnBriefs) && r.shows(kOwnBriefs), "nothing says that it is there after a load: underwear is on with it");
        r.run(20'000); r.expect(r.shows(kPiece), "and it stays on");
        r.save(); r.load(r.g.last_save, true);
        r.expect(r.shows(kOwnBriefs) && r.shows(kOwnBra), "covered after a restart, whatever became of it");
    } else {
        std::string all; for (auto& x : r.s->reply().lines) all += x + " | ";
        r.expect(!listed_on(kPiece) && !in(r.now().places, kPiece), "what does not show stays out");
        r.expect(r.shows(kOwnBriefs) && r.shows(kOwnBra) && listed_on(kOwnBriefs), "her own underwear is on instead");
        r.expect(all.find("doesn't show") != std::string::npos && all.find("Underwear") != std::string::npos, "it says so: " + all);
        r.expect(r.shows(0xd43cf37d), "the rest of the clothes is on");
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "one Undo gives everything back");
    }
    r.nothing_left("not shown");
}

// The same piece with every other action: picked alone, with a person, in a saved outfit, before an Undo, with the piercings
void npc_not_shown_else(int part, const std::function<void(World&)>& start)
{
    constexpr uint32_t kPiece = 0x3efa68a5, kOwnBriefs = 0xf5434f36, kOwnBra = 0x39d4343a, kSuit = 0x77da5ffb, kSaved = 0xfefd631d;
    const Who w = Who::Lucia;
    const auto code = share::read_npcs(kNpcHostess)[0].pieces;
    uint32_t ring = 0; // a piercing that "Piercings out" takes out of the clothes
    for (uint32_t i = 0; i < items_index.size() && !ring; ++i) if (const auto it = items_index.at(i); it.kind_name == "Piercings and earrings" && !table.is_child(it.id)) {
        State x; x.who = w; x.records = {{kWornRecord, {{it.id}, {kOwnBriefs}}}}; x.active = x.last = kWornRecord;
        if (make_plan(x, Request{.kind = Request::Kind::TakePiercingsOut}).status == ace::swap::Status::Ready) ring = it.id;
    }
    uint32_t pants = 0, other = 0; // pants of the shops have a slot. Others get one on the page Custom hash, and take the place of the only thing that covers
    for (uint32_t i = 0; i < items_index.size() && !(pants && other); ++i) if (const auto it = items_index.at(i); it.kind_name == "Pants" && !it.probably && (it.who & ace::items::kLucia)) {
        if (!other && it.reason == "item_list" && table.piece_slot(it.id, 0)) other = it.id;
        if (!pants && !it.carrier_count && people_with_kit(w, it.id).empty() && it.place != ace::items::Place::no && !table.piece_slot(it.id, 0)) pants = it.id;
    }
    const bool dead = part == 0 || part == 1; // in the outfit from before, and not on the person
    Rig r("npc-not-shown-else" + std::to_string(part), [&](World& g) {
        start(g);
        g.pinned.insert(kPiece); g.undrawn.insert(kPiece); g.pinned.insert(kSuit);
        auto& l = g.record(w, kWornRecord);
        const auto off = [&](uint32_t k) { std::erase_if(l, [&](Kit x) { return x.id == k; }); std::erase_if(g.body(), [&](Kit x) { return x.id == k; }); };
        if (dead) off(kOwnBriefs), l.push_back({kPiece});
        if (part == 4) off(kOwnBra), l.push_back({kSuit}), g.body().push_back({kSuit});
        if (part == 6) off(kOwnBriefs), g.pinned.insert(pants), g.pinned.insert(pants), g.undrawn.insert(pants), g.pinned.insert(other), l.push_back({other}), g.body().push_back({other});
        if (part == 5) { g.record(w, kSaved).push_back({kPiece}); for (uint32_t k : code) if (!g.known(k)) g.pinned.insert(k); }
        if (part == 1) { g.pinned.insert(ring); l.push_back({ring}); g.body().push_back({ring}); }
    });
    r.g.stores_nowhere.insert(kPiece); r.g.stores_nowhere.insert(kSuit);
    r.settle(); r.run(1'000);
    const State first = r.now();
    const auto listed_on = [&](uint32_t k) { const State s = r.now(); return has(s.find(kWornRecord)->kits, k); };
    const auto watch = wardrobe[static_cast<int>(w)].watches.front();
    const auto go = [&] { for (int i = 0; i < 6 && r.finish() == How::Asking; ++i) r.s->answer(true); r.run(1'500); return r.s->reply().how; };
    if (part == 0) { // the player changes something himself, so Ace does not know the old body any more: Undo has to work all the same
        r.does(r.s->put_on(w, r.s->pick(w, watch)), "a watch"); r.run(1'500);
        r.expect(r.shows(kOwnBriefs), "underwear is on with it");
        const uint32_t shoe = wardrobe[static_cast<int>(w)].shoes[1];
        r.g.pinned.insert(shoe); r.g.record(w, kWornRecord).push_back({shoe}); r.g.body().push_back({shoe}); r.run(500);
        r.expect(r.s->undo(w).how == How::Working && go() == How::Done, "Undo is not closed: " + r.s->reply().text);
        r.expect(!r.shows(watch), "the watch is off");
    }
    if (part == 1) {
        r.expect(r.s->piercings_out(w).how == How::Working && go() == How::Done, "piercings out: " + r.s->reply().text);
        r.expect(!r.shows(ring) && r.shows(kOwnBriefs) && listed_on(kOwnBriefs), "they are out, and underwear is on");
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "exact");
    }
    if (part == 2) {
        r.expect(r.s->put_on(w, r.s->pick(w, kPiece)).how == How::Working && go() == How::Failed, "the piece alone: says that it does not show: " + r.s->reply().text);
        r.expect(r.s->reply().text.find("doesn't show") != std::string::npos || r.s->reply().text.find("didn't show") != std::string::npos, "and why: " + r.s->reply().text);
        r.alike_now(first, "nothing is written");
        r.expect(r.shows(kOwnBriefs) && r.shows(kOwnBra), "as before on the person too");
    }
    if (part == 6) { // for the only thing that covers
        r.expect(r.s->put_on(w, r.s->pick_hash(w, Part::Piece, pants, table.piece_slot(other, 0), 0, true)).how == How::Working && go() == How::Failed, "pants alone: says that it does not show: " + r.s->reply().text);
        r.expect(r.s->reply().text.find("n't show") != std::string::npos, "and why: " + r.s->reply().text);
        r.alike_now(first, "nothing is written");
        r.expect(other && r.shows(other) && !r.shows(pants), "as before on the person too");
    }
    if (part == 3) {
        int tried = 0;
        for (const Person& x : people()) { // whose pants are all that covers
            if (tried == 3) break;
            const Person* p = &x;
            uint32_t bottoms = 0; int covers = 0;
            if (p->who == w && p->model_key) for (const Kit k : part_kits(*p, Group::Clothes)) if (const auto row = items_index.find(k.id); row >= 0) {
                const auto it = items_index.at(static_cast<uint32_t>(row));
                if (it.probably) continue;
                if (it.kind_name == "Pants") bottoms = k.id;
                for (const auto n : {"Pants", "Shorts", "Skirts", "Leggings", "Underwear and bikini bottoms", "Coveralls", "Dresses and jumpsuits", "Swimsuits and bodysuits"}) covers += it.kind_name == n;
            }
            if (!bottoms || covers != 1) continue;
            r.g.undrawn = {bottoms};
            if (r.s->become(w, std::string(p->id), kClothes).how != How::Working) continue;
            ++tried;
            const How how = go();
            r.expect(!listed_on(bottoms), std::string(p->id) + ": what does not show is not written: " + r.s->reply().text);
            if (how != How::Done) { r.alike_now(first, "nothing is written"); continue; }
            r.expect(r.shows(kOwnBriefs) && listed_on(kOwnBriefs), "underwear instead");
            r.does(r.s->undo(w), "undo"); r.alike_now(first, "exact");
        }
        r.expect(tried > 0, "somebody like that");
    }
    if (part == 4) { // a suit that shows, over briefs: nothing else is touched
        r.does(r.s->put_on(w, r.s->pick(w, watch)), "a watch"); r.run(1'500);
        r.expect(!listed_on(kOwnBra) && listed_on(kSuit) && r.shows(kSuit), "no bra comes with a watch");
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "exact");
    }
    if (part == 5) {
        r.expect(on(r, w, code) == How::Done, "it goes on: " + r.s->reply().text);
        const State s = r.now();
        r.expect(!listed_on(kPiece) && has(s.find(kSaved)->kits, kPiece), "out of the outfit worn, and the saved outfit is untouched");
        r.expect(r.shows(kOwnBriefs) && listed_on(kOwnBriefs), "underwear instead");
        r.does(r.s->undo(w), "undo"); r.alike_now(first, "exact");
    }
    r.nothing_left("not shown");
}

// Seen in the real game (31 Dec): while the last pieces of a code went on, the game put her own brows and lashes back beside those of the code. The save had
// both, and after a restart the look had only the own ones, and her own body shape again. Ace did not know the look any more and said nothing.
void npc_own_back(int part, const std::function<void(World&)>& start)
{
    constexpr uint32_t kBrows = 0x2e50b2e8, kLashes = 0x5305781b, kShape = 0xe3213548;
    const std::vector<uint32_t> lost{0x90831591, 0xed030e9a, 0x076fa456}; // lashes, brows and their colour, out of the code
    const Who w = Who::Lucia;
    const auto code = share::read_npcs(kNpcTourist)[0].pieces;
    Rig r("npc-own-back" + std::to_string(part), [&](World& g) {
        start(g);
        for (uint32_t k : code) if (!g.known(k)) g.pinned.insert(k);
        for (uint32_t k : {kBrows, kLashes, kShape}) { g.pinned.insert(k); if (!has(g.record(w, kBaseLook), k)) g.record(w, kBaseLook).push_back({k}); if (!has(g.body(), k)) g.body().push_back({k}); }
    });
    r.settle(); r.run(1'000);
    const State first = r.now();
    const auto base = [&](uint32_t k) { const State s = r.now(); return has(s.find(kBaseLook)->kits, k); };
    const auto own_in = [&](World& g) { auto& l = g.record(w, kBaseLook); for (uint32_t k : {kBrows, kLashes}) if (!has(l, k)) l.push_back({k}); };
    const auto hex = [](uint32_t k) { char c[12]; std::snprintf(c, sizeof c, "%08x", k); return std::string(c); };
    int times = 0;
    std::function<void(World&)> game = [&](World& g) { // only once the face of the code is in the lists: then the small pieces go on
        if (has(g.record(w, kBaseLook), lost[0]) && !has(g.record(w, kBaseLook), kBrows)) { own_in(g); ++times; }
        if (part == 1 ? times < 9 : !times) r.answer = game;
    };
    if (part < 2) r.answer = game;
    r.expect(on(r, w, code) == How::Done, "the code goes on: " + r.s->reply().text);
    r.answer = {};
    for (uint32_t k : lost) r.expect(base(k), "of the code, in the look: " + hex(k));
    if (part == 0) {
        r.expect(times == 1 && !base(kBrows) && !base(kLashes), "the own ones are out again, " + std::to_string(times));
        r.rules("own brows came back");
    }
    if (part == 1) r.expect(times > 1 && times < 6, "it does not go on for ever: " + std::to_string(times));
    if (part < 2) { r.does(r.s->undo(w), "undo"); r.alike_now(first, "exactly as before"); return r.nothing_left("own back"); }

    const State clean = r.now();
    r.expect(!base(kBrows) && !base(kLashes) && !base(kShape), "a clean look");
    if (part == 2 || part == 5) { own_in(r.g); r.run(500); }          // the save has both
    r.save();
    Saved bad = r.g.last_save;
    KitList& kits = bad.records[static_cast<int>(w)][kBaseLook];
    if (part != 4) std::erase_if(kits, [&](Kit k) { return std::find(lost.begin(), lost.end(), k.id) != lost.end(); });
    for (uint32_t k : {kBrows, kLashes, kShape}) if (!has(kits, k)) kits.push_back({k});
    if (part == 5) for (uint32_t& p : bad.places[static_cast<int>(w)]) if (p == lost[0]) p = 0; // the place is empty too: no load does that
    r.s->end_disk(); r.s.reset(); r.g.load(bad, false); r.g.reread_at = -1; r.log.clear(); r.start(); r.run(75'000, 66);
    if (part == 2 || part == 3) {
        for (uint32_t k : lost) r.expect(base(k), "back after the load: " + hex(k));
        for (uint32_t k : {kBrows, kLashes, kShape}) r.expect(!base(k), "and the own one is out: " + hex(k));
        r.expect(r.logged("Ace put them back"), "it says so");
        r.expect(alike(r.now(), clean), "the whole look is as it was put on:" + differs(r.now(), clean));
        r.save(); r.load(r.g.last_save, true);
        r.expect(alike(r.now(), clean) && r.logged("Lucia: exactly"), "saved again it needs no repair:" + differs(r.now(), clean));
    }
    if (part == 4) r.expect(!r.logged("nothing of Ace's") && r.s->status().dont_save.empty(), "nothing is missing, so nothing is written, and Ace still knows the look");
    r.expect(r.s->status().dont_save.empty() || part == 5, "no alarm: " + r.s->status().dont_save);
    if (part == 5) return;
    r.expect(r.s->status().can_undo, "Undo is there after the restart");
    (void)r.s->undo(w);
    for (int i = 0; i < 6 && r.finish() == How::Asking; ++i) r.s->answer(true);
    r.run(1'500);
    r.expect(r.s->reply().how == How::Done && base(kBrows) && base(kLashes) && !base(lost[0]) && !base(lost[2]), "Undo gives her own look back: " + r.s->reply().text);
    r.nothing_left("own back");
}
