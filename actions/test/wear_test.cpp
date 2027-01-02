// Everything a character has on, and taking any of it off. Own test clothes, real items of the list, unknown pieces.
#include "rig.hpp"

namespace {
constexpr const char* kNine = "s_f_y_aa_dancernine1nine_00_face5";
constexpr uint32_t kStrange = 0x12340077, kBriefs = 0xf5434f36, kBra = 0x39d4343a, kBoxers = 0x6afb626b;
constexpr uint32_t kNudist[] = {0x5de8bb60, 0xc0c41438, 0xcea5ad51, 0xde83cfed};
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }

// a piece of this kind that the game has loaded by itself and that no person of the list wears
uint32_t shop(Who w, std::string_view kind, int nth = 0, bool worn = false)
{
    const int bit = w == Who::Lucia ? ace::items::kLucia : ace::items::kJason;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        if (it.kind_name != kind || !it.loaded || it.who != bit || table.is_child(it.id) || std::find(std::begin(kNudist), std::end(kNudist), it.id) != std::end(kNudist)) continue;
        if (it.name.find("Nudist") != std::string_view::npos || it.name.find("Story Piece") != std::string_view::npos || (!worn && !people_with_kit(w, it.id).empty())) continue;
        if (nth-- == 0) return it.id;
    }
    return 0;
}
void on(World& g, Who w, std::initializer_list<uint32_t> l, uint32_t slot = kWornRecord)
{
    for (const uint32_t k : l) if (k) {
        g.pinned.insert(k);
        g.record(w, slot).push_back({k});
        if (slot == kWornRecord) g.bodies[static_cast<int>(w)].push_back({k});
    }
}
struct Own { uint32_t top, trousers, watch, shoes; };
Own own(Who w) { return {shop(w, "T-shirts and tops"), shop(w, "Pants"), shop(w, "Watches"), shop(w, "Shoes")}; }
std::function<void(World&)> own_clothes(Who w, bool real = false)
{
    return [=](World& g) {
        g.who = w;
        for (const uint32_t k : {kBriefs, kBra, kBoxers}) g.pinned.insert(k); // always loaded in the real game
        for (Who x : {Who::Lucia, Who::Jason}) { g.record(x, kWornRecord).clear(); std::erase_if(g.bodies[static_cast<int>(x)], [](Kit k) { return (k.id & 0xffff) == k.id >> 16; }); }
        for (Who x : {Who::Lucia, Who::Jason}) { const Own o = own(x); on(g, x, {o.top, o.trousers, o.watch, o.shoes}); }
        if (real) g.real_pieces();
    };
}
const Piece* find(Rig& r, uint32_t k)
{
    r.run(900);
    for (const Piece& p : r.s->wearing(r.who()).pieces) if (p.kit.id == k) return &p;
    return nullptr;
}
bool outside_saved(const State& s, uint32_t k)
{
    auto l = look_records(s); l.push_back(kWornRecord);
    return std::any_of(l.begin(), l.end(), [&](uint32_t slot) { return has(s.find(slot)->kits, k); });
}
bool covered(Rig& r) // by something of the list that surely covers, never by the game's bare pieces
{
    bool low = false, chest = r.who() == Who::Jason;
    for (Kit k : r.g.body()) {
        const auto i = items_index.find(k.id);
        if (i < 0 || std::find(std::begin(kNudist), std::end(kNudist), k.id) != std::end(kNudist)) continue;
        const auto kind = items_index.at(static_cast<uint32_t>(i)).kind_name;
        for (auto x : {"Pants", "Shorts", "Skirts", "Leggings", "Underwear and bikini bottoms"}) low = low || kind == x;
        for (auto x : {"T-shirts and tops", "Sweatshirts", "Bras and bikini tops"}) chest = chest || kind == x;
        for (auto x : {"Coveralls", "Dresses and jumpsuits", "Swimsuits and bodysuits"}) if (kind == x) low = chest = true;
    }
    return low && chest;
}
bool complete(Rig& r) // a head, eyes, hair and brows
{
    int head = 0, eyes = 0, hair = 0, brows = 0;
    for (Kit k : r.g.body()) { const Role x = role_of(r.who(), k.id); head += x == Role::Head; eyes += x == Role::Eyes; hair += x == Role::Hair; brows += x == Role::Brows; }
    return head == 1 && eyes == 1 && hair == 1 && brows >= 1;
}
// off, saved, started again, still off. Then that save goes on with `back`: the state before comes back with Undo
bool off_for_good(Rig& r, const std::vector<uint32_t>& kits, const std::string& what, bool restart = true)
{
    const State before = r.now();
    const KitList body = r.g.body();
    Reply a = r.s->remove(r.who(), kits);
    r.expect(a.how == How::Working, what + ": starts, says " + a.text);
    if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
    r.expect(r.s->reply().how == How::Done, what + ": off, says " + r.s->reply().text);
    r.rules(what);
    if (r.failed) return false;
    const auto gone = [&](const std::string& when) { for (const uint32_t k : kits) r.expect(!r.shows(k) && !outside_saved(r.now(), k), what + ": " + r.s->name(r.who(), k) + " is gone " + when); r.expect(complete(r), what + ": head, eyes, hair and brows are there " + when); };
    gone("at once");
    r.expect(r.s->status().unsaved && r.s->status().can_undo, what + ": unsaved, with one Undo");
    r.save();
    if (restart) {
        const State off = r.now();
        r.load(r.g.last_save, true);
        r.expect(r.s->status().dont_save.empty(), what + ": no alarm after the start, " + r.s->status().dont_save);
        r.alike_now(off, what + ": the same after the start");
        gone("after a save and a start");
    }
    r.does(r.s->undo(r.who()), what + ": undo");
    r.alike_now(before, what + ": undo brings back exactly what was there");
    if (!restart) r.expect(same_set(r.g.body(), body), what + ": also on the character");
    return !r.failed;
}
// The outfit worn before and after a removal, for diff_test.py: SaveGarage's own code has to write the same one
void for_save_garage(Who w, const std::string& his_person)
{
    static std::mutex one;
    std::string all;
    std::mt19937 dice(w == Who::Lucia ? 7u : 11u);
    std::vector<uint32_t> of[8];
    constexpr std::string_view kinds[] = {"T-shirts and tops", "Pants", "Shoes", "Socks", "Watches", "Necklaces and chains", "Glasses", "Bags"};
    for (int i = 0; i < 8; ++i) for (int n = 0; n < 200 && of[i].size() < 12; ++n) {
        const uint32_t k = shop(w, kinds[i], n);
        if (!k) break;
        if (items_index.at(static_cast<uint32_t>(items_index.find(k))).name_from != ace::items::NameFrom::code) of[i].push_back(k); // one the shops sell, or SaveGarage doesn't know it
    }
    for (int turn = 0; turn < 40; ++turn) {
        std::vector<uint32_t> on_now;
        for (const auto& l : of) if (!l.empty() && dice() % 4) on_now.push_back(l[dice() % l.size()]);
        if (on_now.size() < 3) continue;
        Rig r("wear-garage-" + std::string(called(w)) + std::to_string(turn), [&](World& g) {
            own_clothes(w)(g);
            g.record(w, kWornRecord).clear();
            for (const uint32_t k : on_now) on(g, w, {k});
        });
        r.settle();
        if (!r.does(r.s->become(w, w == Who::Lucia ? kNine : his_person, kFace | kHair), "a person")) return;
        std::vector<uint32_t> off;
        for (const uint32_t k : on_now) if (dice() % 3 == 0) off.push_back(k);
        if (off.empty()) off.push_back(on_now.front());
        const State before = r.now();
        r.s->remove(w, off); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
        r.expect(r.s->reply().how == How::Done, "off: " + r.s->reply().text);
        const State after = r.now();
        const auto list = [&](const KitList& l) { std::string t; char c[24]; for (Kit k : l) { std::snprintf(c, sizeof c, "%08x.%08x,", k.id, k.state); t += c; } return t.empty() ? std::string("-") : t; };
        KitList gone; for (const uint32_t k : off) gone.push_back({k});
        all += std::string(called(w)) + " " + list(before.find(kWornRecord)->kits) + " " + list(gone) + " " + list(after.find(kWornRecord)->kits) + "\n";
        for (const uint32_t slot : look_records(before)) r.expect(same_set(before.find(slot)->kits, after.find(slot)->kits), "clothes off: the look outfits are as they were");
    }
    std::lock_guard l(one);
    std::ofstream(root / "removals.txt", std::ios::app) << all;
}
// "Take off" takes at least what "Take piercings out" takes (swap/ has compared that with SaveGarage; it leaves pieces no
// shop sells), and nothing but the pieces that were picked
void piercings_too()
{
    std::vector<uint32_t> story; // three that the shops sell
    for (int n = 0; n < 200 && story.size() < 3; ++n) if (const uint32_t k = shop(Who::Lucia, "Piercings and earrings", n, true); k && items_index.at(static_cast<uint32_t>(items_index.find(k))).name_from == ace::items::NameFrom::game) story.push_back(k);
    Rig r("wear-piercings", [&](World& g) { own_clothes(Who::Lucia)(g); for (const uint32_t slot : {0x2750d0b2u, kBaseLook, 0xa714bf1au, kWornRecord}) for (const uint32_t k : story) { g.pinned.insert(k); g.record(Who::Lucia, slot).push_back({k}); } for (const uint32_t k : story) g.body().push_back({k}); });
    r.settle(); r.run(1'500);
    std::vector<uint32_t> all;
    for (const Piece& p : r.s->wearing(Who::Lucia).pieces) { const auto i = items_index.find(p.kit.id); if (p.off && i >= 0 && items_index.at(static_cast<uint32_t>(i)).kind_name == "Piercings and earrings") all.push_back(p.kit.id); }
    r.expect(!all.empty(), "she has piercings");
    const State before = r.now();
    r.does(r.s->piercings_out(Who::Lucia), "piercings out"); const State want = r.now();
    r.does(r.s->undo(Who::Lucia), "undo"); r.alike_now(before, "as before");
    r.s->remove(Who::Lucia, all); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
    r.expect(r.s->reply().how == How::Done, "off: " + r.s->reply().text);
    State rest = want, only = before;
    for (State* s : {&rest, &only}) for (auto& rec : s->records) std::erase_if(rec.kits, [&](Kit k) { return std::find(all.begin(), all.end(), k.id) != all.end(); });
    r.expect(!alike(want, before), "\"Take piercings out\" took something");
    r.alike_now(rest, "all that \"Take piercings out\" takes is off");
    r.alike_now(only, "and nothing else");
}
} // namespace

// shop clothes in a saved outfit that is on
void in_a_saved_outfit(World& g, Who w)
{
    own_clothes(w)(g);
    g.record(w, 0xfefd631d) = g.record(w, kWornRecord);
    g.wear_outfit(w, 0xfefd631d);
}

void wear(Who w, const Wardrobe& x, const std::string& his_person)
{
    const std::string c = std::string("-") + called(w);
    for_save_garage(w, his_person);
    if (w == Who::Lucia) piercings_too();
    const std::string person = w == Who::Lucia ? kNine : his_person;
    const Own mine = own(w);
    const Who other = w == Who::Lucia ? Who::Jason : Who::Lucia;
    { // the list: everything, with the right group, and what is said about it
        Rig r("wear-list" + c, own_clothes(w));
        on(r.g, w, {kStrange});
        r.start(); r.settle(); r.run(1'500);
        r.expect(mine.top && mine.trousers && mine.watch && mine.shoes, "the test has clothes");
        const Wearing& l = r.s->wearing(w);
        r.expect(l.known && l.screen, "it is read, also from the screen");
        for (Kit k : r.g.body()) r.expect(std::count_if(l.pieces.begin(), l.pieces.end(), [&](auto& p) { return p.kit.id == k.id; }) == 1, "every piece on the character is there once: " + r.s->name(w, k.id));
        for (const Piece& p : l.pieces) {
            const Role role = role_of(w, p.kit.id);
            if (role == Role::Head || role == Role::Eyes || role == Role::Hands || role == Role::Feet) r.expect(!p.off && p.area == Area::Body && p.why.find("Pick another person in People.") != std::string::npos, "the body can't go: " + p.why);
            r.expect(p.off == p.why.empty(), "one of the two");
        }
        const Piece* p = find(r, mine.trousers);
        r.expect(p && p->area == Area::Clothing && p->off && p->known && p->by == Piece::By::Other, "trousers from the shop");
        p = find(r, kStrange);
        r.expect(p && p->area == Area::Unknown && !p->known && p->off && r.s->name(w, kStrange).find("12340077") != std::string::npos, "an unknown piece by its hash: " + r.s->name(w, kStrange));
        // nothing that is said to stay can be taken off by another way
        const State before = r.now();
        const auto pieces = r.s->wearing(w).pieces;
        for (const Piece& q : pieces) if (!q.off) { r.expect(r.s->remove(w, {q.kit.id}).how == How::Working && r.finish() == How::Failed && r.s->reply().text == q.why, "refused with the same reason: " + r.s->reply().text + " / " + q.why); }
        r.alike_now(before, "and nothing has changed");
        const unsigned change = r.s->wearing(w).change;
        r.run(3'000);
        r.expect(r.s->wearing(w).change == change, "a list that stays the same is not made anew");
        for (KitList* k : {&r.g.record(w, kWornRecord), &r.g.body()}) k->push_back({0x99999999}); // the player changes clothes
        r.expect(find(r, 0x99999999) && r.s->wearing(w).change != change, "it follows");
        r.g.play(other); r.run(4'000);
        r.expect(r.s->wearing(other).known && r.s->wearing(other).screen && !r.s->wearing(w).screen, "and a switch");
        r.g.play(w); r.run(4'000);
        r.g.loading = true; r.run(1'000);
        r.expect(!r.s->wearing(w).known && r.s->wearing(w).pieces.empty(), "nothing is claimed while the game loads");
        r.g.loading = false; r.run(40'000, 66);
        r.expect(r.s->wearing(w).known, "and it comes back");
        // the outfits can't be read any more: no old list. One character's broken outfit doesn't stop the other's list
        r.g.break_native(n::kListItem, Bad::Silent); r.run(6'000);
        r.expect(!r.s->wearing(w).known && r.s->wearing(w).pieces.empty(), "nothing is claimed while the outfits can't be read");
        r.g.mend(); r.run(3'000);
        r.expect(r.s->wearing(w).known && r.s->wearing(w).screen, "and it comes back again");
        r.g.record(other, kWornRecord).push_back({0}); r.run(6'000);
        r.expect(!r.s->wearing(other).known && r.s->wearing(w).known, "the other one has an outfit that can't be read");
        for (KitList* k : {&r.g.record(w, kWornRecord), &r.g.body()}) k->push_back({0x99999998});
        r.expect(find(r, 0x99999998), "and this one's list still follows");
        r.g.record(other, kWornRecord).pop_back(); r.run(3'000);
        r.expect(r.s->wearing(other).known, "both again");
        r.nothing_left("list");
    }
    { // every single piece that can go
        Rig r("wear-each" + c, own_clothes(w));
        on(r.g, w, {kStrange, shop(w, "Necklaces and chains"), shop(w, "Bags"), shop(w, "Hats and caps"), shop(w, "Glasses")});
        r.g.last_save = r.g.save();
        r.start(); r.settle(); r.run(1'500);
        std::vector<uint32_t> all;
        for (const Piece& p : r.s->wearing(w).pieces) if (p.off) all.push_back(p.kit.id);
        r.expect(all.size() >= 6, "there is something to take off: " + std::to_string(all.size()));
        for (const uint32_t k : all) if (!off_for_good(r, {k}, r.s->name(w, k))) return;
        r.nothing_left("each");
    }
    { // a tattoo from the shop: off like any other, and the player hears that the game still knows it
        Rig r("wear-inked" + c, own_clothes(w));
        const uint32_t ink = shop(w, "Shop tattoos");
        r.expect(ink != 0, "the list has shop tattoos");
        for (const uint32_t slot : look_records(r.g.state(w))) r.g.record(w, slot).push_back({ink});
        r.g.pinned.insert(ink); r.g.body().push_back({ink}); r.g.last_save = r.g.save();
        r.start(); r.settle(); r.run(1'500);
        const Piece* p = find(r, ink);
        r.expect(p && p->off && p->area == Area::Tattoos, "it can go: " + (p ? p->why : std::string("not listed")));
        if (!off_for_good(r, {ink}, "a shop tattoo")) return;
        r.s->remove(w, {ink}); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
        bool told = false; for (auto& t : r.s->reply().lines) told = told || t.find("as bought") != std::string::npos;
        r.expect(r.s->reply().how == How::Done && told, "and it is said that the game has it as bought");
        r.nothing_left("inked");
    }
    { // on the wheel, and not on: listed apart, and its place can be freed
        const uint32_t hat = shop(w, "Hats and caps", 1), shades = shop(w, "Glasses", 1), kept = shop(w, "Hats and caps", 2);
        Rig r("wear-wheel" + c, own_clothes(w));
        const int at = static_cast<int>(w), oth = static_cast<int>(other);
        r.expect(hat && shades && kept, "the list has hats and glasses");
        for (const uint32_t k : {hat, shades, kept}) r.g.pinned.insert(k);
        r.g.chars[at].places[2] = hat; r.g.chars[at].places[3] = shades; r.g.chars[at].places[4] = kept;
        on(r.g, other, {kept}); // the other one wears it from this very place
        r.g.chars[oth].places[2] = hat; // and has the same hat on the own wheel: no reason to keep this one
        r.g.last_save = r.g.save();
        r.start(); r.settle(); r.run(1'500);
        const State before = r.now();
        const KitList body = r.g.body();
        const auto spare = [&](uint32_t k) -> const Spare* { r.run(900); for (const Spare& x : r.s->wearing(w).spare) if (x.kit.id == k) return &x; return nullptr; };
        const Spare* one = spare(hat);
        r.expect(one && one->off && one->wheel && one->place == 2 && !find(r, hat), "the hat is stored, not on");
        r.expect(!spare(kept) || !spare(kept)->off, "what the other character wears is not offered");
        r.expect(!spare(before.places[1]), "the glasses that are worn are the game's own");
        r.expect(r.s->remove(w, {hat}).how == How::Working && r.finish() == How::Asking && r.s->reply().text.find("frees the storage place") != std::string::npos, "one question: " + r.s->reply().text);
        r.s->answer(false); r.finish(); r.alike_now(before, "no means no");
        r.s->remove(w, {hat}); r.finish(); r.s->answer(true);
        r.expect(r.finish() == How::Done && r.s->reply().text.find("1 storage place is free now") != std::string::npos, "free: " + r.s->reply().text);
        r.alike_now([&] { State s = before; s.places[2] = 0; return s; }(), "one place less, and nothing else");
        r.expect(same_set(r.g.body(), body) && !spare(hat), "nothing on the character has changed");
        const State off = r.now();
        r.save(); r.load(r.g.last_save, true); r.alike_now(off, "still free after a start");
        r.expect(r.s->status().dont_save.empty(), "no alarm: " + r.s->status().dont_save);
        r.does(r.s->undo(w), "undo"); r.alike_now(before, "undo stores it again");
        r.s->remove(w, {kept}); r.expect(r.finish() == How::Failed, "the other one's stays: " + r.s->reply().text); r.alike_now(before, "and nothing has changed");
        r.expect(r.s->spare_off(w).how == How::Working && r.finish() == How::Asking, "all at once: " + r.s->reply().text);
        r.s->answer(true); r.expect(r.finish() == How::Done, "all free: " + r.s->reply().text);
        const State all = r.now();
        r.expect(!in(all.places, hat) && !in(all.places, shades) && in(all.places, kept) && all.places[0] == before.places[0] && all.places[1] == before.places[1] && all.places[22] == before.places[22], "the wheel is off, the rest stays");
        r.does(r.s->undo(w), "undo of all"); r.alike_now(before, "one Undo stores all again");
        r.nothing_left("wheel");
    }
    { // Undo of a freed place that is not free any more, of one piece in two places, and of a piece nobody has any more
        const uint32_t hat = shop(w, "Hats and caps", 1), strange = 0x72330077;
        Rig r("wear-freed" + c, own_clothes(w));
        const int at = static_cast<int>(w);
        r.g.pinned.insert(hat);
        r.g.chars[at].places[2] = r.g.chars[at].places[3] = hat; r.g.chars[at].places[5] = strange;
        r.g.last_save = r.g.save(); r.start(); r.settle(); r.run(1'500);
        const auto free = [&](uint32_t k) { r.s->remove(w, {k}); r.expect(r.finish() == How::Asking, "asks: " + r.s->reply().text); const std::string q = r.s->reply().text; r.s->answer(true); r.expect(r.finish() == How::Done, "free: " + r.s->reply().text); return q; };
        r.expect(std::count_if(r.s->wearing(w).spare.begin(), r.s->wearing(w).spare.end(), [&](const Spare& x) { return x.kit.id == hat; }) == 1, "in two places, and listed once");
        r.expect(free(hat).find("2 storage places") != std::string::npos && r.s->reply().text.find("2 storage places are free") != std::string::npos && !in(r.now().places, hat), "both are free: " + r.s->reply().text);
        r.g.chars[at].places[2] = r.g.chars[at].places[3] = 0x66660066; // the player picks up others
        r.does(r.s->undo(w), "undo");
        const State moved = r.now();
        r.expect(std::count(moved.places.begin(), moved.places.end(), hat) == 1 && moved.places[2] == 0x66660066, "stored again in another place");
        free(hat);
        for (int i = 2; i < 22; ++i) if (!r.g.chars[at].places[i]) r.g.chars[at].places[i] = 0x66670000u + static_cast<uint32_t>(i);
        const State full = r.now();
        r.s->undo(w); r.expect(r.finish() == How::Done && r.s->reply().text.find("No storage place is free") != std::string::npos, "all full: " + r.s->reply().text);
        r.alike_now(full, "and nothing was pushed out");
        r.expect(free(strange).find("knows no way to load this again") != std::string::npos, "nobody brings it: said before");
        r.save(); r.load(r.g.last_save, true); r.run(1'500);
        const State gone = r.now();
        r.s->undo(w); r.expect(r.finish() == How::Failed && r.s->reply().text.find("Try Undo again") != std::string::npos && r.s->status().can_undo, "it can't be loaded, and the step is kept: " + r.s->reply().text);
        r.s->undo(w); r.expect(r.finish() == How::Done && r.s->reply().text.find("couldn't load") != std::string::npos, "the second time it goes on without: " + r.s->reply().text);
        r.alike_now(gone, "nothing else has changed");
        r.nothing_left("freed");
    }
    { // a hat and glasses: all clothes take them too. And glasses that the outfit has as well, as in a real save
        Rig r("wear-hats" + c, own_clothes(w));
        r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.caps[0])), "a cap"); r.does(r.s->put_on(w, r.s->pick(w, x.glasses[0])), "glasses");
        on(r.g, w, {x.glasses[0]}); std::erase_if(r.g.body(), [n = 0, k = x.glasses[0]](Kit a) mutable { return a.id == k && n++; });
        r.run(1'500);
        const State before = r.now(); const KitList body = r.g.body();
        const Piece* p = find(r, x.glasses[0]);
        r.expect(p && p->off && in(before.places, x.glasses[0]) && before.places[1] == x.glasses[0], "glasses in the outfit and in the game's own place");
        r.does(r.s->remove(w, {x.glasses[0]}), "glasses");
        r.expect(!r.shows(x.glasses[0]) && !outside_saved(r.now(), x.glasses[0]) && r.shows(x.caps[0]), "off the person too, and the cap stays on");
        r.does(r.s->undo(w), "undo"); r.alike_now(before, "both back"); r.expect(same_set(r.g.body(), body), "also on the person");
        r.s->clothes_off(w); r.finish(); r.s->answer(true); r.expect(r.finish() == How::Done, "all off: " + r.s->reply().text);
        r.expect(!r.shows(x.glasses[0]) && !r.shows(x.caps[0]) && covered(r), "the hat and the glasses too");
        r.does(r.s->undo(w), "undo of all"); r.alike_now(before, "all back"); r.expect(same_set(r.g.body(), body), "also on the person");
        r.nothing_left("hats");
    }
    { // underwear under something that covers can go, the last one never
        Rig r("wear-under" + c, own_clothes(w));
        const uint32_t pants = w == Who::Lucia ? kBriefs : kBoxers;
        on(r.g, w, {pants}); r.g.last_save = r.g.save();
        r.start(); r.settle(); r.run(1'500);
        const Piece* p = find(r, pants);
        r.expect(p && p->off, "under trousers: " + (p ? p->why : std::string("not listed")));
        if (!off_for_good(r, {pants}, "underwear under trousers")) return;
        r.does(r.s->remove(w, {mine.trousers}), "trousers");
        p = find(r, pants);
        r.expect(p && !p->off && p->why.find("nothing else covers") != std::string::npos && covered(r), "now it is the last one, and stays");
        r.s->remove(w, {pants}); r.expect(r.finish() == How::Failed && r.shows(pants), "also when asked: " + r.s->reply().text);
        r.nothing_left("under");
    }
    { // trousers and top off: never bare. Then all clothes, with one question
        Rig r("wear-clothes" + c, own_clothes(w));
        r.settle(); r.run(1'500);
        const State before = r.now();
        for (const uint32_t k : {mine.trousers, mine.top}) {
            r.does(r.s->remove(w, {k}), r.s->name(w, k));
            r.expect(covered(r), "nobody is bare without " + r.s->name(w, k));
        }
        r.expect(r.shows(w == Who::Lucia ? kBriefs : kBoxers) && r.shows(kBra) == (w == Who::Lucia), "underwear is on");
        r.does(r.s->undo(w), "undo"); r.does(r.s->undo(w), "undo");
        r.alike_now(before, "both back");
        r.expect(r.s->clothes_off(w).how == How::Working && r.finish() == How::Asking && r.s->reply().text.find("Underwear stays on") != std::string::npos, "one question: " + r.s->reply().text);
        r.s->answer(false); r.finish();
        r.alike_now(before, "no means no");
        r.s->clothes_off(w); r.finish(); r.s->answer(true);
        r.expect(r.finish() == How::Done, "all off: " + r.s->reply().text);
        r.expect(covered(r) && complete(r), "underwear stays");
        r.run(900);
        for (const Piece& p : r.s->wearing(w).pieces) r.expect(p.area != Area::Clothing || !p.off, "nothing that can go is left: " + r.s->name(w, p.kit.id));
        r.expect(r.s->clothes_off(w).how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("no clothes") != std::string::npos, "a second time: " + r.s->reply().text);
        const State off = r.now();
        r.save(); r.load(r.g.last_save, true);
        r.alike_now(off, "still off after a start");
        r.does(r.s->undo(w), "undo"); r.alike_now(before, "one Undo brings all back");
        r.nothing_left("clothes");
    }
    { // a person look: hair, brows and lashes give way to the own ones
        Rig r("wear-person" + c, own_clothes(w));
        r.settle();
        r.does(r.s->become(w, person, kFace | kHair), "a person"); r.save(); r.run(1'500);
        std::vector<uint32_t> all;
        uint32_t its_head = 0;
        for (const Piece& p : r.s->wearing(w).pieces) {
            const bool head = role_of(w, p.kit.id) == Role::Head;
            if (p.off && p.by == Piece::By::Person && !head) all.push_back(p.kit.id);
            if (head) { r.expect(p.off && p.by == Piece::By::Person && p.keeps == Keeps::Place, "the head is the person's, and can go: the own face comes back"); its_head = p.kit.id; }
        }
        r.expect(!all.empty(), "something of the person can go");
        for (const uint32_t k : all) if (!off_for_good(r, {k}, person + " without " + r.s->name(w, k) + " " + kit_word(w, k))) return;
        { // the head: never alone, the whole face of the person goes and the own one comes, with its eyes and teeth
            const State with = r.now();
            r.does(r.s->remove(w, {its_head}), "the head off");
            const State own = r.now();
            for (const uint32_t slot : look_records(own)) for (const Kit k : kits(own_look(w).face))
                if (const Role is = role_of(w, k.id); is == Role::Head || is == Role::Eyes || is == Role::Teeth || is == Role::EyeCaps) r.expect(has(own.find(slot)->kits, k.id), std::string("the own ") + kit_word(w, k.id) + " is back");
            r.expect(!r.shows(its_head), "the head is off");
            r.save(); r.load(r.g.last_save, true); r.alike_now(own, "the own face stays after a start");
            r.does(r.s->undo(w), "undo"); r.alike_now(with, "undo brings the person's face back");
        }
        r.nothing_left("person");
    }
    { // Ace's own piece: what was there before comes back, and its place is free again
        Rig r("wear-ace" + c, own_clothes(w));
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes"); r.save();
        const Piece* p = find(r, x.shoes[1]);
        r.expect(p && p->by == Piece::By::Ace && p->off && p->place >= 0 && p->keeps == Keeps::Place, "they are Ace's, from a place");
        const bool replaced = !r.shows(mine.shoes);
        if (!off_for_good(r, {x.shoes[1]}, "Ace's shoes", false)) return;
        r.does(r.s->remove(w, {x.shoes[1]}), "off again");
        r.expect(!replaced || r.shows(mine.shoes), "the shoes from before are back");
        r.alike_now(first, "as before Ace");
        // This is the very look from before Ace, so after a start the first step counts: nothing of Ace's, and nothing to undo
        r.save(); r.load(r.g.last_save, true);
        r.alike_now(first, "and after a start"); r.expect(!r.s->status().can_undo && r.s->status().dont_save.empty(), "nothing to undo");
        // with a second character who wears them too the place stays
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
        on(r.g, other, {x.shoes[1]});
        const auto place = [&] { return in(r.now().places, x.shoes[1]); };
        const bool was = place();
        r.does(r.s->remove(w, {x.shoes[1]}), "off once more");
        r.expect(was && place(), "a place somebody else needs is not freed");
    }
    { // a saved outfit is on
        Rig r("wear-saved" + c, own_clothes(w));
        const uint32_t bag = shop(w, "Bags");
        for (const uint32_t k : {mine.top, mine.trousers, bag}) on(r.g, w, {k}, 0xfefd631d);
        r.g.body() = {}; for (Kit k : r.g.record(w, kBaseLook)) r.g.body().push_back(k);
        for (Kit k : r.g.record(w, 0xfefd631d)) r.g.body().push_back(k);
        r.g.wear_outfit(w, 0xfefd631d); r.g.last_save = r.g.save();
        r.start(); r.settle(); r.run(1'500);
        const State before = r.now();
        const Piece* p = find(r, bag);
        r.expect(p && p->saved_outfit && p->off, "it is known to be in a saved outfit");
        r.does(r.s->remove(w, {bag}), "bag");
        const State now = r.now();
        r.expect(now.find(0xfefd631d)->kits == before.find(0xfefd631d)->kits && now.active == kWornRecord, "the saved outfit is as it was");
        r.expect(!r.shows(bag) && r.shows(mine.trousers), "only the bag is gone");
        bool told = false; for (auto& t : r.s->reply().lines) told = told || t.find("comes back when you put that outfit on") != std::string::npos;
        r.expect(told, "and it says that it comes back");
        r.does(r.s->undo(w), "undo"); r.alike_now(before, "back in the saved outfit");
        r.nothing_left("saved");
    }
    { // a child's piece somebody else put there: only its hash is shown, it can go, and Ace never puts it on again
        const uint32_t young = table.is_child(0x0d30b509) ? 0x0d30b509 : 0; // the item list has none any more
        ++checks; if (!young) { ++failures; std::cout << "FAILED wear-refused: the list has no such piece\n"; }
        if (young) {
            Rig r("wear-refused" + c, own_clothes(w));
            on(r.g, w, {young}); r.g.last_save = r.g.save();
            r.start(); r.settle(); r.run(1'500);
            const Piece* p = find(r, young);
            char hex[16]; std::snprintf(hex, sizeof hex, "%08X", young);
            r.expect(p && p->off && p->area == Area::Unknown && !p->known, "it is listed as unknown");
            r.expect(r.s->name(w, young).find(hex) != std::string::npos, "by its hash only: " + r.s->name(w, young));
            r.s->remove(w, {young}); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
            r.expect(r.s->reply().how == How::Done && !r.shows(young), "it goes: " + r.s->reply().text);
            r.s->undo(w); r.finish();
            r.expect(!r.shows(young) && !outside_saved(r.now(), young), "and Undo leaves it out: " + r.s->reply().text);
        }
    }
    { // very many pieces, a big wardrobe, real definitions: still quick
        Rig r("wear-60" + c, own_clothes(w, true));
        for (uint32_t i = 0; i < 60; ++i) on(r.g, w, {i % 3 ? 0x40000001u + i * 0x111 : shop(w, "Rings", static_cast<int>(i / 3))});
        r.g.more_rows(2'500); r.g.last_save = r.g.save();
        r.start(); r.settle(); r.run(2'000);
        r.expect(r.s->wearing(w).pieces.size() >= r.g.body().size(), "all of them: " + std::to_string(r.s->wearing(w).pieces.size()));
        r.timed = true; r.run(5'000);
        std::sort(r.times.begin(), r.times.end());
        const double mid = r.times[r.times.size() / 2], most = r.times[r.times.size() * 99 / 100];
        r.expect(most < 1, "under a millisecond: " + std::to_string(most));
        std::lock_guard l(out);
        std::cout << "wear-60" << c << ": " << r.s->wearing(w).pieces.size() << " pieces, " << mid << " ms in the middle, 99 of 100 under " << most << ", worst " << r.times.back() << " ms\n";
    }
}

// no way of the menu leaves anybody bare
void bare_checks(Who w, const Wardrobe&)
{
    const Own mine = own(w);
    Rig r(std::string("bare-") + called(w), own_clothes(w));
    r.settle();
    const State first = r.now();
    // Ace's trousers replace the shop's; those go; then Ace's go
    const uint32_t others = shop(w, "Shorts", 0, true) ? shop(w, "Shorts", 0, true) : shop(w, "Pants", 3, true);
    r.g.pinned.insert(others);
    const Pick p = r.s->pick(w, others);
    if (p.ok()) {
        r.does(r.s->put_on(w, p), "shorts"); r.expect(covered(r), "with shorts");
        r.does(r.s->take_off(w, others), "shorts off"); r.expect(covered(r), "without them");
        r.alike_now(first, "as before");
    }
    // the player has nothing on below and Ace's trousers are the only ones
    for (KitList* l : {&r.g.record(w, kWornRecord), &r.g.body()}) std::erase_if(*l, [&](Kit k) { return k.id == mine.trousers; });
    if (p.ok()) {
        r.does(r.s->put_on(w, p), "shorts"); r.does(r.s->take_off(w, others), "shorts off");
        r.expect(covered(r), "underwear goes on when there was nothing: " + r.s->reply().text);
    }
    // the top is the last thing
    for (const uint32_t k : {mine.watch, mine.shoes, mine.top}) if (r.shows(k)) { r.does(r.s->remove(w, {k}), r.s->name(w, k)); r.expect(covered(r), "still covered"); }
    r.nothing_left("bare");
}
