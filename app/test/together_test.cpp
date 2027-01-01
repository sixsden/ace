// The parts of Ace together: a piece with another pattern, the skin of the body matched to the head, nails, another person's face. Each part has
// tests of its own; this is about what they do to each other. On the maker's pretend game, with people who bring real pieces of the lists.
//   together_test <empty folder> <folder with the .bin files> [part]
#include "work_rig.hpp"

#include "ace/actions/skin.hpp"

#include <map>
#include <set>
#include <sstream>

namespace {
namespace skin = ace::actions::skin;
using ace::swap::Person; using ace::swap::KitList;
using Is = ace::actions::SkinMatch::Is;
constexpr std::uint32_t kNaturalToes = 0x70dae552, kGel = 0x66dfcb73, kGelShort = 0x76730b25, kToes = 0x3817d577, kUpper = 0x3817131d, kLower = 0x44925bfd;
struct Halves { std::uint32_t upper, lower; bool operator==(const Halves&) const = default; };
constexpr Halves kOwn[] = {{0x492eee75, 0x07d27af3}, {0xb9bab173, 0x25789079}}; // Lucia, Jason

const Person* with_tone(ace::swap::Who w, int tone, int skip = 0) // somebody of the People page whose head has this skin
{
    for (const Person& p : ace::swap::people())
        if (p.who == w && p.kind != ace::swap::PersonKind::Own && p.model_key && pieces->offered(p) && !p.has(ace::swap::kPRecipe) && !p.has(ace::swap::kPRawWorn) && (ace::swap::possible_parts(p) & ace::swap::kFace)
            && ace::swap::head_ids(p).size() == 1 && skin::head(ace::swap::head_ids(p)[0]).tone == tone && !ace::swap::is_own(w, ace::swap::head_ids(p)[0]) && !skip--) return &p;
    return nullptr;
}
// Pieces of the lists as things of the pretend game: whole, and of a kind it has no rule for
void file(World& g, std::uint32_t id, bool ready = false)
{
    if (!g.files.contains(id)) {
        Def d;
        d.id = id; d.category = 0x500; d.tints = {255, 255, 255, 0};
        d.tags = {{0x002f77d9, {0x17259839, 0x4fb8605e}}, {0x1630a5bc, {id ^ 3}}};
        for (const std::uint32_t v : {ace::swap::kBaseState}) d.vers.push_back({v, 0, id + 0x100ull, id + 0x200ull, id + 0x300ull, id + 0x400ull, 0x64b4d967, {id ^ 5, id ^ 6}, 0, {{0x2d497cdb, {id, 9}}}});
        g.files[id] = std::move(d);
    }
    g.allowed.insert(id);
    const auto row = lists->index.find(id);
    if (ready || (row >= 0 && lists->index.at(static_cast<std::uint32_t>(row)).access == ace::items::Access::loaded)) g.resident.insert(id); // the lists say the game always has it ready
}
void person(World& g, const Person& p, const std::vector<std::uint32_t>& also = {}) // what the game brings when Ace asks for this person
{
    std::vector<std::uint32_t> all = also;
    for (const auto& l : {p.face, p.hair, p.body, p.outfit, p.worn, p.pieces}) for (const Kit k : ace::swap::kits(l)) all.push_back(k.id);
    std::erase_if(all, [](std::uint32_t k) { return lists->table.is_child(k); });
    for (const std::uint32_t k : all) file(g, k);
    auto& o = g.models[p.model_key];
    if (o.empty()) o.push_back({0xA001, all});
    else o.front().second.insert(o.front().second.end(), all.begin(), all.end());
}
struct Cast { const Person *one = nullptr, *two = nullptr; }; // two heads whose skin is another one than the own, and than each other
Cast cast(Who who)
{
    const auto w = ace::to_swap(who);
    const int own = skin::body(kOwn[static_cast<int>(w)].upper).tone;
    Cast c;
    for (int t = 1; t <= 4; ++t) if (t != own) if (const Person* p = with_tone(w, t)) (c.one ? c.two : c.one) = c.two ? c.two : p;
    return c;
}
void with_people(World& g, Who who) // the own body and toenails, two people, nails, and everybody who brings the own body in another skin
{
    const auto w = ace::to_swap(who);
    const Cast c = cast(who);
    g.real_eyes(); // whoever has one of these pairs has it as in the real game
    person(g, *c.one); person(g, *c.two);
    const Halves own = kOwn[static_cast<int>(w)];
    for (const std::uint32_t k : {own.upper, own.lower}) file(g, k, true);
    const Person& self = ace::swap::own_look(w); // the game has the own look and plain underwear ready
    for (const auto& l : {self.face, self.hair, self.body, self.outfit, self.worn, self.pieces}) for (const Kit k : ace::swap::kits(l)) if (!lists->table.is_child(k.id)) file(g, k.id, true);
    for (const std::uint32_t k : {0x6afb626bu, 0xf5434f36u, 0x39d4343au}) file(g, k, true); // the underwear Ace puts on where nothing else covers
    for (const std::uint32_t k : {0x6afb626bu, 0xf5434f36u}) g.files.at(k).category = pretend::kShorts; // the pretend game asks if there is something on the legs
    for (const std::uint32_t k : {pretend::kMyShirt, pretend::kMyShoes, pretend::kMySocks, pretend::kSaveShorts}) g.allowed.insert(k); // his own clothes get a place when the new outfit holds them
    for (const auto& [hers, his] : clothes(who).like) g.allowed.insert(hers);
    if (who == Who::lucia) { for (const std::uint32_t k : {kNaturalToes, kGel, kGelShort, kToes}) file(g, k, true); }
    for (std::uint32_t i = 0; i < lists->index.size(); ++i) {
        const auto it = lists->index.at(i);
        const skin::Body b = skin::body(it.id);
        if (!b.known || b.shape != skin::body(b.lower ? own.lower : own.upper).shape || b.jason != (who == Who::jason) || lists->table.is_child(it.id)) continue;
        if (it.access == ace::items::Access::loaded) { file(g, it.id, true); continue; }
        for (std::uint32_t n = 0; n < it.carrier_count; ++n)
            if (const Person* p = pieces->to_ask(lists->index.carrier(i, n).model, it)) { person(g, *p, {it.id}); break; }
    }
    auto& look = g.chars[static_cast<int>(w)].records[ace::swap::kBaseLook];
    for (const std::uint32_t k : {own.upper, own.lower}) look.push_back({k});
    if (who == Who::lucia) look.push_back({kNaturalToes});
    Saved start = g.save(); // the save of the maker's tests has nine free places, a face alone can need eight
    for (std::size_t i = 12; i < 19; ++i) start.places[static_cast<int>(w)][i] = {};
    g.load(start, true);
}
int many(const World& g, std::uint32_t layer) { return static_cast<int>(std::count_if(g.body().begin(), g.body().end(), [&](Kit k) { return lists->table.layer(k.id).id == layer; })); }
int tone_of(const World& g, bool lower) { for (const Kit k : g.body()) if (const skin::Body b = skin::body(k.id); b.known && b.lower == lower) return b.tone; return -1; }
std::string worn(const World& g) { std::string t; char c[12]; for (const Kit k : g.body()) std::snprintf(c, sizeof c, " %08x", k.id), t += c; return t; }

// Everything a save or the player could notice. A place after a load also has the versions that came from the templates: the pretend game writes
// them into the save, as the real one does. That is no difference (the stored copies themselves are maker_test's subject)
std::string facts(const World& g)
{
    std::istringstream in(outside(g));
    std::string line, t;
    while (std::getline(in, line)) {
        if (line.starts_with("places")) { std::istringstream p(line); for (std::string k; p >> k;) t += k.substr(0, k.find(',')) + " "; }
        else if (line.starts_with("body")) { std::istringstream p(line); std::set<std::string> kits{std::istream_iterator<std::string>(p), {}}; for (const auto& k : kits) t += k + " "; } // the order on the person says nothing
        else t += line;
        t += "\n";
    }
    return t;
}
std::string differs(const std::string& was, const std::string& is) // only what is another one
{
    std::istringstream a(was), b(is);
    std::string x, y, t;
    while (std::getline(a, x), std::getline(b, y), a || b) {
        if (x == y) continue;
        std::istringstream p(x), q(y);
        std::multiset<std::string> m{std::istream_iterator<std::string>(p), {}}, n{std::istream_iterator<std::string>(q), {}};
        t += "\n   ~ " + x.substr(0, 9) + ":";
        for (const auto& k : m) if (const auto at = n.find(k); at != n.end()) n.erase(at); else t += " -" + k;
        for (const auto& k : n) t += " +" + k;
    }
    return t;
}

// The first look, but a piece that was worn there without a storage place has kept the one Ace gave it: Undo leaves such a place, or the next load could take the piece off
bool all_but_kept(const std::string& was, const World& g)
{
    const std::string d = differs(was, facts(g));
    if (d.find("\n   ~ places") != 0 || d.find('\n', 1) != std::string::npos) return false;
    std::istringstream in(d.substr(d.find(':') + 1));
    for (std::string k; in >> k;) if (k[0] == '-' ? !k.starts_with("-00000000/") : !on(g, static_cast<std::uint32_t>(std::stoul(k.substr(1, 8), nullptr, 16))) || was.find(k.substr(1, 8) + ":") == std::string::npos) return false;
    return true;
}
struct Together : Desk {
    Cast people;
    explicit Together(Who x) : Desk(x, [x](World& to) { with_people(to, x); }), people(cast(x)) {}
    // As LiveActions::start: every action of the Session that does not go through the page Patterns
    ace::actions::Reply other(const ace::actions::Reply& r)
    {
        if (r.how != How::Working) return r;
        w->others_changed(sw);
        for (int i = 0; i < 9'000 && s->busy(); ++i) { if (s->reply().how == How::Asking) s->answer(true); step(); }
        const auto ended = s->reply();
        expect(!s->busy(), "it has to end: " + ended.text);
        for (int i = 0; i < 3'000 && w->settling(); ++i) step();
        run(1'500);
        return ended;
    }
    ace::actions::Reply back() { return all(w->undo(sw)); }
    ace::actions::Reply wear(std::uint32_t kit) { return all(w->put_on(sw, {s->pick(sw, kit)})); }
    std::string kits_and(const std::string& t) const { return t + "\n   on:" + worn(g) + tail(); }
};

struct Step {
    std::string name;
    std::function<int(Together&)> says;                        // how many places Ace says beforehand
    std::function<ace::actions::Reply(Together&)> go;
    std::function<bool(const Together&)> there;                // what this step brought is on
};
std::vector<Step> steps(Who who, const Cast& c)
{
    const auto look = [](const char* n, NewLook l) { return Step{n, [l](Together& d) { const auto k = d.count(l); return k.ok ? k.more : -1; }, [l](Together& d) { return d.put(l); }, [l](const Together& d) { return on(d.g, id_of(l)) && place(d.g, id_of(l)) >= 0; }}; };
    const auto piece = [](const char* n, std::uint32_t k) { return Step{n, [k](Together& d) { return d.s->places_needed(d.sw, {d.s->pick(d.sw, k)}).more; }, [k](Together& d) { return d.wear(k); }, [k](const Together& d) { return on(d.g, k); }}; };
    const std::uint32_t head = ace::swap::head_ids(*c.one)[0];
    const int tone = skin::head(head).tone;
    const Clothes x = clothes(who);
    std::vector<Step> l{look("the vest with the camo", x.vest),
        {"another face", [p = c.one](Together& d) { return d.s->places_needed(d.sw, p->id, ace::swap::kFace).more; }, [p = c.one](Together& d) { return d.other(d.s->become(d.sw, p->id, ace::swap::kFace)); }, [head](const Together& d) { return on(d.g, head); }},
        {"the skin", [](Together& d) { d.run(1'500); const auto m = d.s->body_match(d.sw); return m.is == Is::Ready ? m.places.more : -1; }, [](Together& d) { return d.other(d.s->match_body(d.sw)); },
            [tone](const Together& d) { return many(d.g, kUpper) == 1 && many(d.g, kLower) == 1 && tone_of(d.g, false) == tone && tone_of(d.g, true) == tone; }}};
    if (who == Who::lucia) { l.push_back(piece("fingernails", kGel)); l.push_back(piece("toenails", kToes)); }
    else l.push_back(look("the gloves in a color", x.color));
    l.push_back(look("the pants with the camo", x.pants));
    return l;
}

// Everything on top of each other: counted right each time, nothing pushes something else off, a save and a restart keep it, and Undo goes back step by step
void chain()
{
    for (const Who who : kBoth) {
        Together d(who);
        const auto all = steps(who, d.people);
        std::vector<std::string> before;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const std::string t = std::string(name(who)) + ", " + all[i].name;
            before.push_back(facts(d.g));
            const int free = free_now(d.g), says = all[i].says(d);
            expect(facts(d.g) == before.back(), t + ": counting changes nothing");
            const auto r = all[i].go(d);
            if (!expect(r.how == How::Done && all[i].there(d), d.kits_and(t + ": on: " + r.text))) return;
            expect(says >= 0 && free - free_now(d.g) == says, t + ": needs the " + std::to_string(says) + " places it said, not " + std::to_string(free - free_now(d.g)) + d.tail());
            for (std::size_t k = 0; k < i; ++k) expect(all[k].there(d), d.kits_and(t + ": " + all[k].name + " stays"));
            const auto& st = d.s->status();
            expect(st.dont_save.empty() && d.w->dont_save().empty() && st.look[static_cast<int>(d.sw)].free_places == free_now(d.g), t + ": the menu shows the free places the game has: " + std::to_string(st.look[static_cast<int>(d.sw)].free_places) + " " + std::to_string(free_now(d.g)));
        }
        const std::string full = facts(d.g), me = name(who);
        const Saved save = d.save();
        expect(d.s->status().news_text.starts_with("Saved"), me + ": the save is noticed: " + d.s->status().news_text);
        for (const bool restart : {false, true}) {
            const std::string t = me + (restart ? ", after a restart" : ", after a load");
            d.load(save, restart);
            for (const Step& s : all) expect(s.there(d), d.kits_and(t + ": " + s.name + " is on"));
            expect(facts(d.g) == full, t + ": all is as it was saved" + differs(full, facts(d.g)) + d.tail());
            expect(d.s->status().dont_save.empty() && d.w->dont_save().empty(), t + ": no alarm: " + d.s->status().dont_save + d.w->dont_save());
        }
        for (std::size_t i = all.size(); i-- > 0;) {
            const auto u = d.back();
            expect(u.how == How::Done && facts(d.g) == before[i], me + ", Undo of " + all[i].name + " is exact: " + u.text + differs(before[i], facts(d.g)) + d.tail());
        }
        expect(!d.s->status().can_undo, me + ": nothing is left to undo");
        d.clean(me);
    }
}
// In another order, with "its own look" and the own look of the character in the middle
void own_again()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who), first = facts(d.g);
        const std::uint32_t vest = id_of(d.c.vest), head = ace::swap::head_ids(*d.people.two)[0];
        const auto r = d.other(d.s->become_and_match(d.sw, d.people.two->id, ace::swap::kFace));
        const int tone = skin::head(head).tone;
        expect(r.how == How::Done && on(d.g, head) && tone_of(d.g, false) == tone && tone_of(d.g, true) == tone, d.kits_and(t + ": face and skin in one step: " + r.text));
        const std::string face = facts(d.g);
        expect(d.put(d.c.vest).how == How::Done && d.put(d.c.pants).how == How::Done, d.kits_and(t + ": vest and pants"));
        const std::string dressed = facts(d.g);
        const auto own = d.all(d.w->order(who, {PatternOrder::Do::own_look, d.c.pants}));
        expect(own.how == How::Done && !on(d.g, id_of(d.c.pants)) && place(d.g, id_of(d.c.pants)) < 0 && on(d.g, d.c.pants.original), d.kits_and(t + ": the pants have their own look again: " + own.text));
        expect(on(d.g, vest) && on(d.g, head) && tone_of(d.g, false) == tone, d.kits_and(t + ": the vest, the face and the skin stay"));
        d.load(d.save(), true);
        expect(on(d.g, vest) && place(d.g, vest) >= 0 && on(d.g, head) && tone_of(d.g, true) == tone && d.s->status().dont_save.empty(), d.kits_and(t + ": also after a restart"));
        const auto back = d.other(d.s->own_look(d.sw));
        const Halves h = kOwn[static_cast<int>(d.sw)];
        expect(back.how == How::Done && !on(d.g, head) && on(d.g, h.upper) && on(d.g, h.lower), d.kits_and(t + ": the own face and the own body: " + back.text));
        expect(!on(d.g, vest) == (place(d.g, vest) < 0), t + ": a made piece that went off gave its place back, one that is on kept it");
        const auto u = d.back();
        expect(u.how == How::Done && on(d.g, vest) && place(d.g, vest) >= 0 && on(d.g, head) && tone_of(d.g, false) == tone, d.kits_and(t + ": Undo brings all of it back, the made vest too: " + u.text));
        // the rest of the way back
        for (int i = 0; i < 8 && d.s->status().can_undo; ++i) if (const auto x = d.back(); x.how != How::Done) { expect(false, d.kits_and(t + ": Undo goes on: " + x.text)); break; } else if (!d.g.mistakes.empty()) { std::string l; for (std::size_t k = d.log.size() > 40 ? d.log.size() - 40 : 0; k < d.log.size(); ++k) l += "\n   | " + d.log[k].substr(0, 330); expect(false, t + ": Undo " + std::to_string(i) + " treats the game wrongly" + l); d.g.mistakes.clear(); }
        expect(facts(d.g) == first || all_but_kept(first, d.g), t + ": and at the end the very first look" + differs(first, facts(d.g)));
        (void)face; (void)dressed;
        d.clean(t);
    }
}
// Hardly any room: whatever Ace says, it is true, and a "no" changes nothing. The made piece never loses its place to something else
void little_room()
{
    for (const Who who : kBoth) for (const int from_need : {-20, -1, 0, 1}) {
        Together d(who);
        expect(d.put(d.c.vest).how == How::Done, d.kits_and("the vest"));
        const int need = d.s->places_with_skin(d.sw, d.people.one->id, ace::swap::kFace).more, leave = std::max(0, need + from_need);
        const std::string t = std::string(name(who)) + ", " + std::to_string(leave) + " places left";
        const std::uint32_t vest = id_of(d.c.vest), head = ace::swap::head_ids(*d.people.one)[0];
        fill(d.g, leave);
        d.run(2'000);
        const std::string before = facts(d.g);
        const auto says = d.s->places_with_skin(d.sw, d.people.one->id, ace::swap::kFace);
        const auto r = d.other(d.s->become_and_match(d.sw, d.people.one->id, ace::swap::kFace));
        expect(on(d.g, vest) && place(d.g, vest) >= 0, d.kits_and(t + ": the vest keeps its place: " + r.text));
        if (r.how == How::Done) {
            expect(from_need >= 0 && on(d.g, head) && leave - free_now(d.g) <= std::max(says.more, 0), t + ": it fits as it said: " + std::to_string(says.more) + " of " + std::to_string(leave) + ", used " + std::to_string(leave - free_now(d.g)) + " " + says.problem);
            const auto u = d.back();
            expect(u.how == How::Done && facts(d.g) == before, t + ": Undo is exact: " + u.text + d.tail());
        } else
            expect(from_need < 0 && facts(d.g) == before && (!says.problem.empty() || says.more > leave), t + ": it said so before, and nothing was changed: " + r.text + " / " + says.problem);
        std::printf("     %s: %d needed. %s\n", t.c_str(), says.more, r.text.substr(0, 150).c_str());
        d.clean(t);
    }
}
// Lucia: nails come and go while a made vest is on, and the made gloves hide the fingers
void nails()
{
    Together d(Who::lucia);
    const std::uint32_t vest = id_of(d.c.vest), gloves = id_of(d.c.gloves);
    const auto whole = [&](const std::string& t) { expect(on(d.g, vest) && place(d.g, vest) >= 0, d.kits_and(t + ": the vest is on")); };
    expect(d.put(d.c.vest).how == How::Done, "the vest" + d.tail());
    const std::string dressed = facts(d.g);
    expect(d.wear(kGel).how == How::Done && on(d.g, kGel) && on(d.g, kNaturalToes), d.kits_and("fingernails"));
    expect(d.wear(kToes).how == How::Done && on(d.g, kToes) && on(d.g, kGel) && !on(d.g, kNaturalToes), d.kits_and("toenails"));
    whole("with nails");
    expect(d.wear(kGelShort).how == How::Done && on(d.g, kGelShort) && !on(d.g, kGel) && place(d.g, kGel) < 0, d.kits_and("other fingernails take the place of the first"));
    expect(d.put(d.c.gloves).how == How::Done && on(d.g, gloves) && on(d.g, kGelShort) && on(d.g, kToes), d.kits_and("made gloves go over the nails"));
    whole("with gloves");
    const Saved save = d.save();
    d.load(save, true);
    expect(on(d.g, gloves) && on(d.g, kGelShort) && on(d.g, kToes), d.kits_and("after a restart"));
    whole("after a restart");
    const auto off = d.all(d.w->take_off(d.sw, gloves));
    expect(off.how == How::Done && !on(d.g, gloves) && place(d.g, gloves) < 0 && on(d.g, kGelShort), d.kits_and("gloves off, nails stay: " + off.text));
    const auto toes = d.all(d.w->take_off(d.sw, kToes));
    expect(toes.how == How::Done && !on(d.g, kToes) && on(d.g, kNaturalToes) && on(d.g, kGelShort), d.kits_and("her natural toenails are back: " + toes.text));
    whole("without toe polish");
    int n = 0;
    while (d.s->status().can_undo && facts(d.g) != dressed && ++n < 9) { const auto u = d.back(); expect(u.how == How::Done, "Undo " + std::to_string(n) + ": " + u.text + d.tail()); whole("Undo " + std::to_string(n)); }
    expect(facts(d.g) == dressed, d.kits_and("Undo back to the vest alone, after " + std::to_string(n)));
    d.clean("nails");
}
// A person's clothes and "Take off all clothes" over made pieces: their places are free afterwards, and Undo makes them again
void clothes_over_it()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        const int free = free_now(d.g);
        const auto r = d.other(d.s->become_and_match(d.sw, d.people.one->id, ace::swap::kFace));
        expect(r.how == How::Done, d.kits_and(t + ": face and skin: " + r.text));
        const int with = free_now(d.g);
        expect(d.put(d.c.vest).how == How::Done && d.put(d.c.gloves).how == How::Done, d.kits_and(t + ": vest and gloves"));
        expect(free_now(d.g) == with - 2, t + ": two places");
        const std::string dressed = facts(d.g);
        const auto off = d.other(d.s->clothes_off(d.sw));
        expect(off.how == How::Done && !on(d.g, id_of(d.c.vest)) && !on(d.g, id_of(d.c.gloves)), d.kits_and(t + ": all clothes off: " + off.text));
        expect(place(d.g, id_of(d.c.vest)) < 0 && place(d.g, id_of(d.c.gloves)) < 0, t + ": and their places are free: " + std::to_string(free_now(d.g)) + " of " + std::to_string(free) + d.tail());
        expect(on(d.g, ace::swap::head_ids(*d.people.one)[0]) && many(d.g, kUpper) == 1 && many(d.g, kLower) == 1, d.kits_and(t + ": face and body stay"));
        const auto u = d.back();
        expect(u.how == How::Done && facts(d.g) == dressed, t + ": Undo makes both again: " + u.text + differs(dressed, facts(d.g)) + d.tail());
        d.clean(t);
    }
}
// Loaded in the middle of every one of these steps: the made piece and its place are as in the save, no alarm, and the next try works
void load_in_the_middle()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": the vest"));
        const Saved save = d.save();
        d.load(save, false);
        const std::string saved = facts(d.g);
        int in_the_middle = 0;
        for (int at = 1; at < 70; at += 6) {
            const auto r = d.s->become_and_match(d.sw, d.people.one->id, ace::swap::kFace);
            expect(r.how == How::Working, t + ": it starts: " + r.text);
            d.w->others_changed(d.sw);
            for (int i = 0; i < at && d.s->busy(); ++i) { if (d.s->reply().how == How::Asking) d.s->answer(true); d.step(); }
            in_the_middle += d.s->busy();
            d.g.load(save, false);
            for (int i = 0; i < 6'000 && (d.s->busy() || d.w->settling()); ++i) d.step();
            d.run(30'000);
            expect(facts(d.g) == saved && d.s->status().dont_save.empty() && d.w->dont_save().empty(), t + ": a load after " + std::to_string(at * 100) + " ms: " + d.s->status().dont_save + differs(saved, facts(d.g)) + d.tail());
        }
        expect(in_the_middle > 2, t + ": it was in the middle " + std::to_string(in_the_middle) + " times");
        expect(d.other(d.s->become_and_match(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done && on(d.g, id_of(d.c.vest)), d.kits_and(t + ": afterwards it works"));
        d.clean(t);
    }
}
// SAV-1, SAV-3: the first load after a start takes every stored piece off, also a made one that was the last thing put on. With a face in the look
// Ace puts all of it back by itself, and what it says is true: the look is whole, the save after it too, also a saved outfit that is not on
void first_load()
{
    for (const Who who : kBoth) for (int last = 0; last < 4; ++last) {
        Together d(who);
        const NewLook l = last == 0 ? d.c.vest : last == 1 ? d.c.gloves : last == 2 ? d.c.color : d.c.pants;
        const std::string t = std::string(name(who)) + ", " + std::to_string(last);
        expect(d.other(d.s->become_and_match(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done && d.put(l).how == How::Done, d.kits_and(t + ": a face, then a made piece"));
        const std::uint32_t id = id_of(l);
        auto& records = d.g.chars[static_cast<int>(d.sw)].records;
        constexpr std::uint32_t kSaved = 0xfefd631d;
        records[kSaved] = records[ace::swap::kWornRecord]; // the player saves the outfit in the wardrobe
        d.run(2'000);
        const std::string whole = facts(d.g);
        d.load(d.all_off(d.save()), true);
        d.run(30'000);
        const std::string said = d.s->status().news_text;
        expect(facts(d.g) == whole && on(d.g, id), t + ": all of it is on again: " + said + differs(whole, facts(d.g)) + d.tail());
        if (said.find("This load had left ") == 0) { // SAVE-2: the number is that of all that was off
            int off = 0;
            for (const Kit k : d.g.body()) off += place(d.g, k.id) >= 0;
            expect(said.find("This load had left " + std::to_string(off) + " stored piece") == 0, t + ": " + std::to_string(off) + " were off: " + said);
        }
        expect(said.find("Save the game to keep it.") != std::string::npos && d.offer().empty() && d.s->status().dont_save.empty(), t + ": and Ace says so: " + said + d.offer() + d.s->status().dont_save);
        expect(std::any_of(records[kSaved].begin(), records[kSaved].end(), [&](Kit k) { return k.id == id; }), t + ": the saved outfit has it again too");
        const Saved after = d.save();
        d.load(after, true);
        expect(facts(d.g) == whole && d.offer().empty() && d.s->status().dont_save.empty(), t + ": the save after it is whole" + differs(whole, facts(d.g)));
        const auto u = d.back();
        expect(u.how == How::Done && on(d.g, ace::swap::head_ids(*d.people.one)[0]) && std::none_of(d.g.body().begin(), d.g.body().end(), [&](Kit k) { return k.id == id; }), d.kits_and(t + ": Undo takes back the made piece only: " + u.text));
    }
}
// SAV-3: a look that is all of another person has a place for each of its pieces, so that load leaves an outfit with nothing in it
void empty_outfits()
{
    for (const Who who : kBoth) for (const bool two : {false, true}) {
        if (two && who == Who::jason) continue; // no room for both
        Together d(who);
        const std::string t = std::string(name(who)) + (two ? ", two people" : ", one person");
        expect(d.other(d.s->become_and_match(d.sw, d.people.one->id, ace::swap::kAllParts)).how == How::Done, d.kits_and(t + ": all of a person"));
        if (two) { const auto r = d.other(d.s->become_and_match(d.sw, d.people.two->id, ace::swap::kFace)); expect(r.how == How::Done, d.kits_and(t + ": the face of another: " + r.text)); }
        d.run(2'000);
        const std::string whole = facts(d.g);
        Saved s = d.save();
        // every outfit of this character is empty after the load, whatever was in it. The places stay
        for (auto& [slot, l] : s.chars[static_cast<int>(d.g.who)].records) if (slot == ace::swap::kBaseLook || slot == ace::swap::kWornRecord) std::erase_if(l, [&](Kit k) { return place(d.g, k.id) >= 0; });
        d.load(s, true);
        d.run(60'000);
        const auto& now = d.s->status();
        expect(facts(d.g) == whole, t + ": all of it is on again: " + now.news_text + differs(whole, facts(d.g)) + d.tail());
        expect(now.dont_save.empty() && now.why_not.empty() && (now.news_text.find("Ace has put them back on. Save the game to keep it.") != std::string::npos || now.news_text.find("Ace put them back.") != std::string::npos), t + ": and Ace says so: " + now.news_text + " | " + now.dont_save + " | " + now.why_not);
        d.load(d.save(), true);
        expect(facts(d.g) == whole && d.s->status().dont_save.empty(), t + ": the save after it is whole" + differs(whole, facts(d.g)));
    }
}
// LOOK-1: with too few places Ace says what will be gone after the next load. That load can leave the stored pieces off as well. The outfits still
// list what was never stored, and the game takes no outfit with a piece it has not loaded: the head, eyes and hair have to come back all the same
void first_load_without_room()
{
    int tried = 0;
    for (const Who who : kBoth) for (const int leave : {4, 6, 8, 10}) {
        Together d(who);
        fill(d.g, leave);
        d.run(2'000);
        const std::string t = std::string(name(who)) + ", " + std::to_string(leave) + " places left";
        const auto r = d.other(d.s->become(d.sw, d.people.one->id, -1));
        if (r.how != How::Done) continue; // not even the face has room
        constexpr std::uint32_t kSaved = 0xfefd631d;
        auto& records = d.g.chars[static_cast<int>(d.g.who)].records;
        records[kSaved] = records[ace::swap::kBaseLook]; // an outfit the player has saved, and everything is in it
        for (const Kit k : records[ace::swap::kWornRecord]) if (std::none_of(records[kSaved].begin(), records[kSaved].end(), [&](Kit x) { return x.id == k.id; })) records[kSaved].push_back(k);
        d.run(2'000);
        const Saved kept = d.save();
        // what this very save looks like after a load that loses nothing: that is all there is to bring back
        d.load(kept, true);
        std::set<std::uint32_t> left, listed, there;
        for (const Kit k : d.g.body()) left.insert(k.id);
        for (const auto& [slot, l] : d.g.chars[static_cast<int>(d.g.who)].records) if (slot == ace::swap::kBaseLook || slot == ace::swap::kWornRecord) for (const Kit k : l) listed.insert(k.id);
        std::vector<std::uint32_t> ghosts;
        std::set_difference(listed.begin(), listed.end(), left.begin(), left.end(), std::back_inserter(ghosts));
        if (ghosts.empty()) continue;
        ++tried;
        d.load(d.all_off(kept), true);
        d.run(60'000);
        for (const Kit k : d.g.body()) there.insert(k.id);
        const std::string said = d.s->status().news_text;
        expect(there == left, d.kits_and(t + ": all that was stored is on again: " + said + d.s->status().dont_save));
        expect(d.s->status().dont_save.empty() && d.offer().empty(), t + ": no alarm: " + d.s->status().dont_save + d.offer());
        expect(said.find("Gone after the load, because it could not be saved: ") != std::string::npos, t + ": and the rest is named: " + said);
        const Saved after = d.save();
        for (const Kit k : d.g.body()) if (place(d.g, k.id) >= 0) expect(std::any_of(records[kSaved].begin(), records[kSaved].end(), [&](Kit x) { return x.id == k.id; }), t + ": the saved outfit has its stored pieces again too");
        Saved elsewhere = kept; // what was never stored is in the saved outfit only: just its name is left there
        for (auto& [slot, l] : elsewhere.chars[static_cast<int>(d.g.who)].records) if (slot != kSaved) std::erase_if(l, [&](Kit k) { return std::find(ghosts.begin(), ghosts.end(), k.id) != ghosts.end(); });
        for (const int again : {0, 1, 2}) { // the save after it is whole, also when that load loses the stored pieces once more
            d.load(again == 0 ? after : again == 1 ? d.all_off(after) : elsewhere, true);
            d.run(60'000);
            there.clear();
            for (const Kit k : d.g.body()) there.insert(k.id);
            expect(there == left && d.s->status().dont_save.empty(), d.kits_and(t + (again == 0 ? ": the save after it: " : again == 1 ? ": and once more: " : ": still listed in another outfit: ") + d.s->status().news_text + d.s->status().dont_save));
        }
        std::printf("     %s: %zu never stored. %s\n", t.c_str(), ghosts.size(), said.substr(0, 200).c_str());
        d.clean(t);
    }
    expect(tried >= 2, "it happened " + std::to_string(tried) + " times");
}
// facts(), but not which place a piece is in: that says nothing
std::string aside(const std::string& f) { std::istringstream in(f); std::string l, t; while (std::getline(in, l)) { std::istringstream p(l); const std::multiset<std::string> k{std::istream_iterator<std::string>(p), {}}; for (const auto& x : k) t += x + " "; t += "\n"; } return t; }
// Two made pieces, and both get the piece itself back by hand. Undo makes them again, and they don't get the places they had: one lay where the other one belonged.
// Undo then moved the one that was on. Its place was empty for a moment, so the game had let go of it: DON'T SAVE, with half a look on
void both_plain_again()
{
    int twice = 0;
    for (const Who who : kBoth) for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) {
        if (a == b || a + b == 4) continue; // 1 and 3 are both gloves
        Together d(who);
        const NewLook all[] = {d.c.vest, d.c.gloves, d.c.pants, d.c.color};
        const NewLook one = all[a], two = all[b];
        const std::string t = std::string(name(who)) + ", " + std::to_string(a) + " and " + std::to_string(b);
        std::vector<std::string> before;
        const auto does = [&](const std::string& what, const std::function<ace::actions::Reply()>& go) { before.push_back(aside(facts(d.g))); const auto r = go(); expect(r.how == How::Done, d.kits_and(t + ": " + what + ": " + r.text)); };
        does("the first is made", [&] { return d.put(one); });
        does("the second is made", [&] { return d.put(two); });
        does("the first one plain", [&] { return d.wear(one.original); });
        does("the second one plain", [&] { return d.wear(two.original); });
        twice += place(d.g, one.original) >= 0 && place(d.g, two.original) >= 0;
        while (!before.empty()) {
            const auto u = d.back();
            const std::string is = aside(facts(d.g));
            if (!expect(u.how == How::Done && is == before.back() && d.s->status().dont_save.empty(), t + ": Undo " + std::to_string(before.size()) + " is exact: " + u.text + d.s->status().dont_save + differs(before.back(), is) + d.tail())) break;
            before.pop_back();
            if (before.size() != 2) continue;
            const Saved both = d.save(); // both are made again: a save now is whole
            d.load(both, true);
            expect(aside(facts(d.g)) == is && on(d.g, id_of(one)) && on(d.g, id_of(two)) && d.s->status().dont_save.empty(), d.kits_and(t + ": and a save and a restart keep both: " + d.s->status().dont_save));
        }
        d.clean(t);
    }
    expect(twice > 6, "the pieces themselves had places too, " + std::to_string(twice) + " times");
}
// Every place is taken, and one by a piece no outfit uses any more: a new piece gets that place. The game may not have the old one ready
// when Undo wants it back. That is no reason to keep the player from going back
void unused_piece()
{
    for (const Who who : kBoth) { int tried = 0; for (int n = 0; n < 4; ++n) {
        Together d(who);
        const std::uint32_t piece = (n == 0 ? d.c.vest : n == 1 ? d.c.gloves : n == 2 ? d.c.pants : d.c.color).original;
        const std::string t = std::string(name(who)) + ", " + std::to_string(n);
        const std::uint32_t old = ace::swap::head_ids(*d.people.two)[0];
        fill(d.g, 1);
        for (int i = 2, left = 1; i < 22 && left; ++i) if (!d.g.in_place(d.g.who, i)) { d.g.set_place(d.g.who, i, d.g.files.at(old)); --left; }
        d.g.files.erase(old); // no outfit brings it
        d.run(2'000);
        const std::string before = facts(d.g), look = before.substr(0, before.find("places"));
        const auto r = d.wear(piece);
        if (r.how != How::Done || place(d.g, piece) < 0) continue; // it needs no place
        ++tried;
        expect(place(d.g, old) < 0, d.kits_and(t + ": it gets the place: " + r.text));
        const auto u = d.back();
        const std::string after = facts(d.g);
        expect(u.how == How::Done && !on(d.g, piece) && place(d.g, piece) < 0 && after.substr(0, after.find("places")) == look && d.s->status().dont_save.empty(), d.kits_and(t + ": Undo works: " + u.text));
        d.clean(t);
    } expect(tried > 0, std::string(name(who)) + ": something was tried"); }
}
} // namespace

// ---- Undo when somebody else has changed something since -------------------------------------------------------------------
struct Asked { ace::actions::Reply end; std::string text; }; // text: every question, with the list below it
Asked undo_and_say(Together& d, bool yes)
{
    Asked a;
    const auto first = d.w->undo(d.sw);
    for (int i = 0; i < 6'000 && d.w->busy(); ++i) {
        if (const auto r = d.w->reply(); r.how == How::Asking) { a.text += r.text + "\n"; for (const auto& l : r.lines) a.text += l + "\n"; d.s->answer(yes); }
        d.step();
    }
    d.run(1'500);
    a.end = first.how == How::Working ? d.w->reply() : first;
    return a;
}
constexpr std::uint32_t kSlot = 0xfefd631d; // a saved outfit
KitList& outfit(Together& d, std::uint32_t slot) { return d.g.chars[static_cast<int>(d.sw)].records[slot]; }
std::uint32_t& worn_slot(Together& d) { return d.g.chars[static_cast<int>(d.sw)].active; }
bool has(const KitList& l, std::uint32_t id) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == id; }); }
void show(Together& d)
{
    auto& b = d.g.body(); b.clear();
    for (const std::uint32_t slot : {worn_slot(d), ace::swap::kBaseLook}) for (const Kit k : outfit(d, slot)) if (d.g.listed(k.id).id && !has(b, k.id)) b.push_back(k);
}
// The game gives the player a piece: in an outfit, with a storage place
void gets(Together& d, std::uint32_t id, std::uint32_t slot)
{
    file(d.g, id, false);
    for (int i = 21; i > 12; --i) if (!d.g.in_place(d.g.who, i)) { d.g.set_place(d.g.who, i, d.g.files.at(id)); break; }
    outfit(d, slot).push_back({id});
    if (slot == worn_slot(d)) show(d);
    d.run(2'000);
}
// The piece itself has a storage place, so Undo takes it off first and joins two steps. A piece the player got in between was in none of them
void others_between()
{
    for (const Who who : kBoth) for (const char* what : {"vest", "gloves", "pants", "color"}) for (const int way : {0, 1, 2}) { // yes, no, in a saved outfit
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + what + " " + std::to_string(way);
        const NewLook& l = what[0] == 'v' ? d.c.vest : what[0] == 'g' ? d.c.gloves : what[0] == 'p' ? d.c.pants : d.c.color;
        if (way == 2) outfit(d, kSlot) = outfit(d, worn_slot(d));
        d.run(2'000);
        expect(d.put(l).how == How::Done && d.wear(l.original).how == How::Done, d.kits_and(t + ": made, then the piece itself"));
        constexpr std::uint32_t mine = 0x7a000001;
        gets(d, mine, way == 2 ? kSlot : worn_slot(d));
        const std::string before = facts(d.g);
        const Asked a = undo_and_say(d, way != 1);
        expect(place(d.g, mine) >= 0, d.kits_and(t + ": the piece of the player keeps its place"));
        if (way == 2) expect(a.text.empty() && a.end.how == How::Done && has(outfit(d, kSlot), mine), d.kits_and(t + ": it stays in the saved outfit, and nobody has to be asked: " + a.text + a.end.text));
        else expect(a.text.find("The look was changed since. Undo takes that back too: 0x7A000001 comes off. Go on?") != std::string::npos, d.kits_and(t + ": asked, by its name: " + a.text + a.end.text));
        if (way == 1) expect(a.end.how == How::Failed && facts(d.g) == before && d.s->status().can_undo, t + ": after a no all is as it was: " + a.end.text + differs(before, facts(d.g)) + d.tail());
        else expect(a.end.how == How::Done && on(d.g, id_of(l)) && !on(d.g, l.original), d.kits_and(t + ": Undo is done: " + a.end.text));
        d.clean(t);
    }
}
// The look before was a saved outfit, and the player has saved the new look in it since. His outfit stays as he saved it, and the look before is on again
void outfit_saved_over()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        const std::uint32_t slot = worn_slot(d);
        if (slot == ace::swap::kWornRecord) { outfit(d, kSlot) = outfit(d, slot); worn_slot(d) = d.g.chars[static_cast<int>(d.sw)].last = kSlot; show(d); d.run(2'000); }
        const std::uint32_t mine = worn_slot(d);
        const std::string before = worn(d.g);
        expect(d.wear(d.c.gloves.original).how == How::Done && worn_slot(d) == ace::swap::kWornRecord, d.kits_and(t + ": gloves over the saved outfit"));
        outfit(d, mine) = outfit(d, worn_slot(d));
        d.run(2'000);
        const KitList saved = outfit(d, mine);
        const Asked a = undo_and_say(d, true);
        std::string said = a.end.text; for (const auto& x : a.end.lines) said += "\n" + x;
        expect(a.end.how == How::Done && outfit(d, mine) == saved, d.kits_and(t + ": the saved outfit stays: " + said));
        expect(worn(d.g) == before && !on(d.g, d.c.gloves.original) && !has(outfit(d, worn_slot(d)), d.c.gloves.original), d.kits_and(t + ": the look before is on, and in the list of what is worn: " + said));
        expect(said.find("has been changed since, and stays like that") != std::string::npos, t + ": it says so: " + said);
        d.clean(t);
    }
}
// "Own look" is two jobs in one step. What the player changes between them is no part of it
void between_two_jobs()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        outfit(d, kSlot) = outfit(d, worn_slot(d));
        expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done && d.wear(d.c.vest.original).how == How::Done, d.kits_and(t + ": a face and a vest"));
        const std::string dressed = facts(d.g);
        const int steps = static_cast<int>(d.log.size());
        (void)d.s->own_look(d.sw);
        bool between = false;
        for (int i = 0; i < 9'000 && d.s->busy(); ++i) {
            if (d.s->reply().how == How::Asking) d.s->answer(true);
            d.step();
            if (!between && std::any_of(d.log.begin() + steps, d.log.end(), [](const std::string& x) { return x.find("Not saved yet.") != std::string::npos; })) { between = true; outfit(d, kSlot).push_back({0x7a000002}); file(d.g, 0x7a000002, false); d.g.set_place(d.g.who, 13, d.g.files.at(0x7a000002)); }
        }
        d.run(1'500);
        expect(between && d.s->reply().how == How::Done && has(outfit(d, kSlot), 0x7a000002), d.kits_and(t + ": the own look, and a piece in a saved outfit meanwhile: " + d.s->reply().text));
        const Asked a = undo_and_say(d, true);
        expect(a.end.how == How::Done && has(outfit(d, kSlot), 0x7a000002) && place(d.g, 0x7a000002) == 13, d.kits_and(t + ": that piece is still there after Undo: " + a.text + a.end.text));
        std::erase_if(outfit(d, kSlot), [](Kit k) { return k.id == 0x7a000002; }); d.g.game_empties(d.g.who, 13);
        expect(facts(d.g) == dressed, t + ": and all else is as before" + differs(dressed, facts(d.g)));
        d.g.mistakes.clear();
    }
}
// The next load, whole, after a new start of the game. What is on the person then?
std::set<std::uint32_t> after_a_start(Together& d)
{
    d.load(d.save(), true);
    d.run(20'000);
    std::set<std::uint32_t> l; for (const Kit k : d.g.body()) l.insert(k.id);
    return l;
}
std::set<std::uint32_t> body_of(const World& g) { std::set<std::uint32_t> l; for (const Kit k : g.body()) l.insert(k.id); return l; }
// The player saves the look with a made piece in it as an outfit. Undo takes the piece off, but its place still belongs to that outfit
void saved_with_it()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        expect(d.wear(d.c.pants.original).how == How::Done && d.put(d.c.gloves).how == How::Done, d.kits_and(t + ": pants, and gloves with a new pattern"));
        outfit(d, kSlot) = outfit(d, worn_slot(d));
        d.run(2'000);
        expect(place(d.g, d.c.pants.original) >= 0, t + ": the pants have a place");
        for (int i = 0; i < 2; ++i) { const Asked a = undo_and_say(d, true); expect(a.end.how == How::Done && a.text.empty(), d.kits_and(t + ": Undo: " + a.text + a.end.text)); }
        expect(!has(outfit(d, worn_slot(d)), id_of(d.c.gloves)) && has(outfit(d, kSlot), id_of(d.c.gloves)) && place(d.g, id_of(d.c.gloves)) >= 0 && place(d.g, d.c.pants.original) >= 0, d.kits_and(t + ": the saved outfit keeps both, and their places"));
        d.clean(t);
    }
}
// SAVE-4: the same, and he wears that saved outfit when he presses Undo. It stays as he saved it. Clothes in it stay on, and Ace says so. A face in it comes off: there would be two heads
void saved_and_worn()
{
    for (const Who who : kBoth) for (const char* what : {"face", "vest", "gloves"}) for (const bool more : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + what + (more ? ", with one more piece" : "");
        if (const std::uint32_t slot = worn_slot(d); slot != ace::swap::kWornRecord) { outfit(d, ace::swap::kWornRecord) = outfit(d, slot); worn_slot(d) = d.g.chars[static_cast<int>(d.sw)].last = ace::swap::kWornRecord; show(d); d.run(2'000); } // else the saved outfit from before goes on again
        const auto was = body_of(d.g);
        const auto r = what[0] == 'f' ? d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)) : what[0] == 'v' ? d.put(d.c.vest) : d.wear(d.c.gloves.original);
        expect(r.how == How::Done, d.kits_and(t + ": it is on: " + r.text));
        const auto with = body_of(d.g);
        outfit(d, kSlot) = outfit(d, worn_slot(d));
        d.run(2'000);
        constexpr std::uint32_t mine = 0x7a000005;
        if (more) gets(d, mine, kSlot);
        worn_slot(d) = d.g.chars[static_cast<int>(d.sw)].last = kSlot; show(d); d.run(2'000);
        const KitList saved = outfit(d, kSlot);
        const Asked a = undo_and_say(d, true);
        std::string said = a.end.text; for (const auto& x : a.end.lines) said += "\n" + x;
        auto is = body_of(d.g);
        expect(is.contains(mine) == more && a.text.find("0x7A000005") == std::string::npos, d.kits_and(t + ": the piece of the player stays on: " + a.text));
        is.erase(mine);
        if (what[0] != 'f') {
            expect(a.end.how == How::Done && is == with && outfit(d, kSlot) == saved && worn_slot(d) == kSlot && said.find("The saved outfit you wear has ") != std::string::npos, d.kits_and(t + ": his outfit stays on, and Ace says why: " + said));
            d.g.mistakes.clear();
            continue;
        }
        expect(a.end.how == How::Done && is == was, d.kits_and(t + ": nothing of the step is on the person: " + said));
        expect(outfit(d, kSlot) == saved && worn_slot(d) == ace::swap::kWornRecord && said.find("Your saved outfit stays as it is.") != std::string::npos, d.kits_and(t + ": the saved outfit stays, and it says so: " + said));
        for (const Kit k : saved) if (with.contains(k.id) && !was.contains(k.id) && place(d.g, k.id) < 0) expect(!ace::swap::is_core(d.sw, k.id), d.kits_and(t + ": it keeps its places: " + d.s->name(d.sw, k.id)));
        auto then = after_a_start(d); then.erase(mine);
        expect(then == was, d.kits_and(t + ": the same after the next load"));
        d.g.mistakes.clear();
    }
}
// The look before was a saved outfit, and the player has deleted it since
void outfit_deleted()
{
    for (const Who who : kBoth) for (const bool empty : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (empty ? ", emptied" : ", deleted");
        constexpr std::uint32_t mine = 0x7a000003;
        outfit(d, kSlot) = outfit(d, worn_slot(d));
        gets(d, mine, kSlot);
        worn_slot(d) = d.g.chars[static_cast<int>(d.sw)].last = kSlot; show(d); d.run(2'000);
        expect(d.put(d.c.vest).how == How::Done && worn_slot(d) == ace::swap::kWornRecord, d.kits_and(t + ": a vest over the saved outfit"));
        if (empty) outfit(d, kSlot).clear(); else d.g.chars[static_cast<int>(d.sw)].records.erase(kSlot);
        d.run(2'000);
        const Asked a = undo_and_say(d, true);
        std::string said = a.end.text; for (const auto& x : a.end.lines) said += "\n" + x;
        expect(d.s->status().dont_save.empty(), t + ": no alarm: " + d.s->status().dont_save);
        expect(a.end.how == How::Done && said.find("The saved outfit from before is gone.") != std::string::npos, d.kits_and(t + ": done, and it says so: " + said));
        expect(worn_slot(d) == ace::swap::kWornRecord && has(outfit(d, ace::swap::kWornRecord), mine) && !on(d.g, id_of(d.c.vest)) && many(d.g, kUpper) == 1 && many(d.g, kLower) == 1, d.kits_and(t + ": its clothes are on, the vest is off"));
        d.clean(t);
    }
}
// A save from before Ace did anything looks like a later one with the clothes off. Ace has seen it, or not; the player has changed something before the first step, or not
void save_from_before()
{
    for (const Who who : kBoth) for (const bool seen : {true, false}) for (const bool other : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (seen ? "" : ", never seen") + (other ? ", another outfit since" : "");
        d.run(2'000);
        Saved save = d.save();
        if (!seen) { d.stop(); fs::remove_all(d.folder); fs::create_directories(d.folder); d.start(); d.run(30'000); }
        const std::string first = facts(d.g);
        if (other) { outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000); }
        expect(d.put(d.c.vest_other).how == How::Done && d.put(d.c.gloves).how == How::Done, d.kits_and(t + ": a vest and gloves"));
        d.load(save, false);
        expect(facts(d.g) == first, t + ": the save is as it was" + differs(first, facts(d.g)) + d.tail()); // also the saved outfit it never had
        const Asked a = undo_and_say(d, true);
        expect(facts(d.g) == first && !on(d.g, id_of(d.c.vest_other)), t + ": Undo puts nothing on that this save never had: " + a.end.text + differs(first, facts(d.g)) + d.tail());
        expect(a.end.how == How::Failed && (a.end.text == "There is nothing to undo." || a.end.text.starts_with("Ace can't tell which look was there before.")), t + ": and says why: " + a.end.text);
        d.clean(t);
    }
}
// The same look twice, its two pieces made in another order the second time. The save was made of the first one, and Undo knows that
void made_in_another_order()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": the vest"));
        const std::string one = facts(d.g);
        expect(d.put(d.c.gloves).how == How::Done, d.kits_and(t + ": the gloves"));
        const Saved save = d.save();
        d.run(2'000);
        expect(d.wear(d.c.vest.original).how == How::Done, d.kits_and(t + ": a plain vest"));
        expect(d.put(d.c.vest).how == How::Done && d.wear(d.c.gloves.original).how == How::Done, d.kits_and(t + ": the vest again, and plain gloves"));
        d.load(save, false);
        const Asked a = undo_and_say(d, true);
        expect(a.end.how == How::Done && on(d.g, id_of(d.c.vest)) && !on(d.g, id_of(d.c.gloves)) && facts(d.g) == one, t + ": the gloves are undone: " + a.end.text + differs(one, facts(d.g)) + d.tail());
        d.clean(t);
    }
}
// Too few places for the look before: the head, eyes and hair have theirs, and what has none is named before
void short_of_places()
{
    int off = 0, without = 0;
    for (const Who who : kBoth) for (const bool made : {false, true}) for (int left = 1; left < 6; ++left) {
        Together d(who);
        const std::string t = std::string(name(who)) + (made ? ", with a made vest" : "") + ", " + std::to_string(left) + " free";
        const auto id = [&](std::uint32_t k) { return ace::swap::role_of(d.sw, k); };
        const KitList own = d.g.body(); // of these nobody in the game brings one: Ace never takes such a place, it could not load the piece again
        expect(d.other(d.s->become(d.sw, d.people.one->id, -1)).how == How::Done, d.kits_and(t + ": a person"));
        if (made) expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": a vest"));
        std::vector<std::uint32_t> core, all;
        for (int i = 2; i < 22; ++i) if (const auto k = d.g.in_place(d.g.who, i); k && on(d.g, k) && !has(own, k)) { all.push_back(k); if (id(k) == ace::swap::Role::Head || id(k) == ace::swap::Role::Eyes || id(k) == ace::swap::Role::Hair) core.push_back(k); }
        expect(d.other(d.s->own_look(d.sw)).how == How::Done, d.kits_and(t + ": the own look"));
        if (static_cast<int>(all.size()) <= left) continue;
        for (int i = 2; i < 22; ++i) if (std::find(all.begin(), all.end(), d.g.in_place(d.g.who, i)) != all.end() && !on(d.g, d.g.in_place(d.g.who, i))) d.g.game_empties(d.g.who, i); // Ace had left them there for Undo. The game needs the places
        fill(d.g, left); d.run(2'000);
        const Asked a = undo_and_say(d, true);
        if (a.end.how != How::Done) { expect(made && a.end.text.find("Undo can't make the piece from before again.") == 0, d.kits_and(t + ": refused: " + a.end.text)); continue; }
        int kept = 0, others = 0; // others: less important pieces of that look that have one
        for (const auto k : all) (std::find(core.begin(), core.end(), k) != core.end() ? kept : others) += place(d.g, k) >= 0;
        expect(kept >= std::min(left, static_cast<int>(core.size())) && (kept == static_cast<int>(core.size()) || !others), d.kits_and(t + ": " + std::to_string(kept) + " of head, eyes and hair have a place, and " + std::to_string(others) + " others: " + a.text));
        for (const auto k : all) if (place(d.g, k) < 0) expect(a.text.find(d.s->name(d.sw, k)) != std::string::npos, d.kits_and(t + ": named before: " + d.s->name(d.sw, k) + ". Asked: " + a.text));
        if (made && !on(d.g, id_of(d.c.vest))) ++off, expect(a.text.find("No storage place is free for") != std::string::npos && many(d.g, kUpper) == 1, d.kits_and(t + ": the made vest stays off, and that is asked: " + a.text));
        else if (made && place(d.g, id_of(d.c.vest)) < 0) ++without, expect(complete_clothes && a.text.find("will not stay") != std::string::npos && a.text.find("gone after the next load") != std::string::npos, d.kits_and(t + ": on without a place, and that is asked: " + a.text));
        d.g.mistakes.clear();
    }
    // With complete_clothes the game knows a made piece until it is closed, so it can go on without a place, as any other
    expect(complete_clothes ? without > 0 && !off : off > 0 && !without, "a made vest had to stay off at least once, or go on without a place: " + std::to_string(off) + ", " + std::to_string(without));
}
// ---- what Ace says about Undo and about a load is what happens ---------------------------------------------------------------
// CU-1, CU-2: the own clothes came through the first load without a storage place, so they need none. A step stored them, and Undo takes that back.
// "They will be gone" was false then, and so was "No storage place is free"
void undo_no_false_word()
{
    for (const Who who : kBoth) for (const bool two : {false, true}) for (const int leave : {30, 12}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (two ? ", the second face, " : ", ") + std::to_string(leave) + " free";
        fill(d.g, leave); d.run(2'000);
        const auto was = body_of(d.g);
        expect(d.other(d.s->become(d.sw, (two ? d.people.two : d.people.one)->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        const Asked a = undo_and_say(d, true);
        expect(a.end.how == How::Done && body_of(d.g) == was, d.kits_and(t + ": Undo: " + a.end.text));
        const auto then = after_a_start(d);
        for (const auto k : was) {
            const std::string n = d.s->name(d.sw, k);
            const bool said = (a.text + a.end.text).find(n) != std::string::npos;
            expect(said != then.contains(k), d.kits_and(t + ": " + n + (said ? " is there after the next load, and Ace said it goes: " : " is gone after the next load, and Ace said nothing: ") + a.text + a.end.text));
        }
        expect(a.text.find("No storage place is free") == std::string::npos, t + ": no reason that is not true: " + a.text);
        std::erase_if(d.g.mistakes, [&](const std::string& m) { return m.starts_with("emptied a place an outfit needs: 5fef5160"); }); // his shirt: the pretend game wants a place for it, and has it all the same after every start
        d.clean(t);
    }
}
// CU-3: the look before a second face comes back while a saved outfit holds the places. The head, eyes and hair have to have one
void undo_keeps_the_eyes()
{
    int gave = 0, asked = 0;
    for (const Who who : kBoth) for (int leave = 6; leave < 20; ++leave) {
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + std::to_string(leave) + " free";
        fill(d.g, leave); d.run(2'000);
        if (d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how != How::Done) continue;
        const auto was = body_of(d.g);
        std::vector<std::uint32_t> core; for (const auto k : was) if (ace::swap::is_core(d.sw, k) && place(d.g, k) >= 0) core.push_back(k);
        if (d.other(d.s->become(d.sw, d.people.two->id, ace::swap::kFace)).how != How::Done) continue;
        outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000); // the player saves the second face in the wardrobe
        fill(d.g, 0); d.run(2'000);
        const KitList saved = outfit(d, kSlot);
        const Asked a = undo_and_say(d, true);
        if (!expect(a.end.how == How::Done && body_of(d.g) == was, d.kits_and(t + ": Undo: " + a.text + a.end.text))) continue;
        int others = 0;
        for (const auto k : was) others += !ace::swap::is_core(d.sw, k) && place(d.g, k) >= 0;
        for (const Kit k : saved) others += !was.contains(k.id) && !ace::swap::is_core(d.sw, k.id) && place(d.g, k.id) >= 0;
        const std::string question = a.text.substr(0, a.text.find('\n'));
        std::vector<std::uint32_t> lost;
        for (const auto k : core) if (place(d.g, k) < 0) {
            lost.push_back(k);
            expect(!others, d.kits_and(t + ": " + d.s->name(d.sw, k) + " has no place, and " + std::to_string(others) + " small ones have: " + a.text));
            const auto r = ace::swap::role_of(d.sw, k);
            const char* word = r == ace::swap::Role::Head ? "head" : r == ace::swap::Role::Eyes ? "eyes" : "hair";
            asked += expect(question.find(word) != std::string::npos, t + ": the question itself says so: " + question);
        }
        for (const Kit k : saved) if (!ace::swap::is_core(d.sw, k.id) && !was.contains(k.id) && place(d.g, k.id) < 0 && d.g.listed(k.id).id && a.text.find(d.s->name(d.sw, k.id) + ", in a saved outfit") != std::string::npos) ++gave;
        const auto then = after_a_start(d);
        for (const auto k : was) if (!then.contains(k)) expect(a.text.find(d.s->name(d.sw, k)) != std::string::npos, d.kits_and(t + ": named before: " + d.s->name(d.sw, k) + ". Asked: " + a.text));
        for (const auto k : core) if (std::find(lost.begin(), lost.end(), k) == lost.end()) expect(then.contains(k), d.kits_and(t + ": there after the next load: " + d.s->name(d.sw, k)));
        d.g.mistakes.clear();
    }
    std::printf("     %d pieces of a saved outfit gave their place away, %d times the question named a head, eyes or hair\n", gave, asked);
    expect(gave > 0, "a small piece of a saved outfit gave its place away, and that was asked");
}
// CU-5, CU-4: the game has taken the place of the eyes. Undo of what came after it gives them one again. And as long as they have none, Ace doesn't
// say that a new start of the game brings them back
void eyes_without_a_place()
{
    for (const Who who : kBoth) for (const bool all : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (all ? ", all of a person" : ", a face");
        const int parts = all ? -1 : ace::swap::kFace;
        expect(d.other(d.s->become(d.sw, d.people.one->id, parts)).how == How::Done, d.kits_and(t + ": the first"));
        std::uint32_t eyes = 0;
        for (const Kit k : d.g.body()) if (ace::swap::role_of(d.sw, k.id) == ace::swap::Role::Eyes) eyes = k.id;
        if (!expect(eyes && place(d.g, eyes) >= 0, t + ": the eyes have a place")) continue;
        d.g.game_empties(d.g.who, place(d.g, eyes)); d.run(3'000);
        std::erase_if(d.g.body(), [&](Kit k) { return k.id == eyes; });
        d.run(30'000);
        const std::string said = d.s->status().news_text;
        expect(said.find("close the game") == std::string::npos && said.find("no storage place") != std::string::npos && said.find("People") != std::string::npos, t + ": what helps, and nothing else: " + said);
        show(d); d.run(2'000);
        const auto r = d.other(d.s->become(d.sw, d.people.two->id, parts));
        expect(r.how == How::Done, d.kits_and(t + ": the second: " + r.text));
        const Asked a = undo_and_say(d, true);
        expect(a.end.how == How::Done && place(d.g, eyes) >= 0, d.kits_and(t + ": the eyes have a place again: " + a.text + a.end.text));
        expect(after_a_start(d).contains(eyes), d.kits_and(t + ": and are there after the next load"));
        d.g.mistakes.clear();
    }
}
// The hair has lost its place, and the next step, the face and hair of the same person, gives it one again. Undo of that step does not take the place away
void hair_keeps_the_new_place()
{
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kHair)).how == How::Done, d.kits_and(t + ": the first"));
        std::uint32_t hair = 0;
        for (const Kit k : d.g.body()) if (ace::swap::is_core(d.sw, k.id) && ace::swap::role_of(d.sw, k.id) != ace::swap::Role::Head && ace::swap::role_of(d.sw, k.id) != ace::swap::Role::Eyes && place(d.g, k.id) >= 0) hair = k.id;
        if (!expect(hair != 0, d.kits_and(t + ": the hair has a place"))) continue;
        d.g.game_empties(d.g.who, place(d.g, hair)); d.run(3'000);
        std::erase_if(d.g.body(), [&](Kit k) { return k.id == hair; });
        d.run(30'000); show(d); d.run(2'000);
        const auto r = d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace | ace::swap::kHair));
        if (!expect(r.how == How::Done && place(d.g, hair) >= 0, d.kits_and(t + ": the step gives it a place: " + r.text))) continue;
        const Asked a = undo_and_say(d, true);
        expect(a.end.how == How::Done && place(d.g, hair) >= 0, d.kits_and(t + ": the hair keeps it: " + a.text + a.end.text));
        expect(after_a_start(d).contains(hair), d.kits_and(t + ": and is there after the next load"));
        d.g.mistakes.clear();
    }
}
// SAVE-NEW-1: after a load Ace can't tell what was there before. Saves are remembered all the same: the next damaged load is not silent
void remembers_without_undo()
{
    for (const Who who : kBoth) for (const bool face : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (face ? ", with a face" : "");
        if (face) expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        expect(d.put(d.c.vest_other).how == How::Done, d.kits_and(t + ": a made vest"));
        Saved x = d.save();
        expect(d.wear(d.c.gloves.original).how == How::Done, d.kits_and(t + ": gloves"));
        const std::uint32_t vest = id_of(d.c.vest_other);
        const auto damaged = [&](const Saved& s) {
            d.load(d.all_off(s), true); d.run(60'000);
            const std::string said = d.s->status().news_text + " " + d.offer() + " " + d.s->status().dont_save;
            expect(on(d.g, vest) || said.find(d.s->name(d.sw, vest)) != std::string::npos, d.kits_and(t + ": the vest is off, and no word: " + said));
            if (!d.offer().empty()) { expect(d.s->give_back(d.sw, true).how == How::Done, t + ": back on"); d.run(60'000); }
            expect(on(d.g, vest) && place(d.g, vest) >= 0, d.kits_and(t + ": it is on again"));
        };
        damaged(x);
        for (int n = 0; n < 2; ++n) {
            outfit(d, kSlot) = outfit(d, worn_slot(d)); // the player saves the outfit: nothing Ace does
            if (n) outfit(d, kSlot).push_back({d.c.gloves.original});
            d.run(2'000);
            damaged(d.save());
        }
        d.g.mistakes.clear();
    }
}
// SAVE-1: the game saves by itself while Ace asks "Put them back on?". That save lacks the clothes, and nobody has said that they stay off.
// The question comes again, their places stay taken, and an answer is remembered. Another action in between does not end it
void question_outlives_a_save()
{
    for (const Who who : kBoth) for (const bool other_played : {false, true}) for (const int answer : {0, 1, 2}) { // no, yes, a piece over it first
        Together d(who);
        const std::string t = std::string(name(who)) + (other_played ? ", the other one is played, " : ", ") + std::to_string(answer);
        expect(d.put(d.c.vest).how == How::Done && d.put(d.c.pants).how == How::Done, d.kits_and(t + ": a vest and pants"));
        const std::uint32_t vest = id_of(d.c.vest), pants = id_of(d.c.pants);
        const Saved whole = d.save(), off = d.all_off(whole);
        const auto play = [&](bool other) { d.g.who = other ? (d.sw == ace::swap::Who::Lucia ? ace::swap::Who::Jason : ace::swap::Who::Lucia) : d.sw; };
        const auto asks = [&](const std::string& when) {
            expect(d.offer().find(d.s->name(d.sw, vest)) != std::string::npos && d.offer().find(d.s->name(d.sw, pants)) != std::string::npos, t + when + ": Ace asks: " + d.offer() + " | " + d.s->status().news_text + d.tail());
            for (const auto k : {vest, pants}) { bool stored = false; for (int i = 2; i < 22; ++i) stored = stored || d.g.in_place(d.sw, i) == k; expect(stored, t + when + ": and the made piece keeps its place"); }
        };
        play(other_played);
        d.load(off, true); d.run(30'000);
        asks(": after the first load");
        if (other_played) expect(d.s->status().news_text.find(std::string(name(who) == std::string("jason") || d.sw == ace::swap::Who::Jason ? "Jason" : "Lucia") + ": ") == 0, t + ": it says who: " + d.s->status().news_text);
        const Saved autosave = d.save();
        d.load(autosave, true); d.run(30'000);
        asks(": after a load of the autosave");
        play(false); d.run(20'000);
        if (answer == 2) {
            expect(d.wear(d.c.gloves.original).how == How::Done, d.kits_and(t + ": gloves in between"));
            d.run(20'000);
            asks(": after another action");
        }
        const bool yes = answer != 0;
        expect(d.s->give_back(d.sw, yes).how == How::Done, t + ": the answer");
        d.run(60'000);
        expect(on(d.g, vest) == yes && on(d.g, pants) == yes && d.offer().empty(), d.kits_and(t + ": it is done: " + d.s->status().news_text + d.offer()));
        d.load(d.save(), true); d.run(30'000);
        expect(on(d.g, vest) == yes && on(d.g, pants) == yes && d.offer().empty(), d.kits_and(t + ": the save after it, and no question again: " + d.offer()));
        d.g.mistakes.clear();
    }
}
// Extra 1: many share a hairstyle in the lists, and the game brings it only with a few of them. The one it came with is asked first
void hair_from_the_same_one()
{
    int tried = 0;
    for (const Who who : kBoth) {
        const auto w = ace::to_swap(who);
        int here = 0;
        for (const Person& p : ace::swap::people()) {
            if (here == 4) break;
            if (p.who != w || p.kind == ace::swap::PersonKind::Own || !p.model_key || !pieces->offered(p) || p.has(ace::swap::kPRecipe) || p.has(ace::swap::kPRawWorn) || !(ace::swap::possible_parts(p) & ace::swap::kHair)) continue;
            std::uint32_t hair = 0;
            for (const Kit k : ace::swap::kits(p.hair)) if (ace::swap::role_of(w, k.id) == ace::swap::Role::Hair) hair = k.id;
            if (!hair) continue;
            // whom Ace finds in the lists: 12 people and 24 models. This one is not among them
            std::set<std::uint64_t> asked;
            for (const auto x : {w, w == ace::swap::Who::Lucia ? ace::swap::Who::Jason : ace::swap::Who::Lucia}) for (const Person* q : ace::swap::people_with_kit(x, hair)) if (q->model_key && pieces->offered(*q) && asked.size() < 12) asked.insert(q->model_key);
            if (const auto row = lists->index.find(hair); row >= 0) {
                const auto item = lists->index.at(static_cast<std::uint32_t>(row));
                for (std::uint32_t n = 0, found = 0; n < item.carrier_count && found < 24; ++n) if (const auto c = lists->index.carrier(static_cast<std::uint32_t>(row), n); pieces->to_ask(c.model, item))
                    found += (c.outfit_is == ace::items::OutfitIs::known && c.outfit) + asked.insert(c.model).second;
            }
            if (asked.contains(p.model_key)) continue;
            static std::set<std::uint32_t> others[2]; // the hairstyles the other people of this pretend game bring
            if (others[static_cast<int>(w)].contains(hair)) continue;
            Together d(who);
            for (const auto& [model, l] : d.g.models) for (const auto& [slot, kits] : l) others[static_cast<int>(w)].insert(kits.begin(), kits.end());
            if (others[static_cast<int>(w)].contains(hair)) continue;
            person(d.g, p);
            if (d.g.resident.contains(hair)) continue; // the game always has it
            const std::string t = std::string(name(who)) + ", " + p.name;
            if (d.other(d.s->become(d.sw, p.id, ace::swap::kHair)).how != How::Done) continue;
            if (!on(d.g, hair)) continue;
            ++here; ++tried;
            expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kHair)).how == How::Done && !on(d.g, hair), d.kits_and(t + ": another hairstyle"));
            expect(d.other(d.s->become(d.sw, d.people.two->id, -1)).how == How::Done, d.kits_and(t + ": and all of a third")); // nothing holds the first hairstyle any more
            if (place(d.g, hair) >= 0) d.g.game_empties(d.g.who, place(d.g, hair)); // the game needed its place too
            d.run(60'000);
            expect(undo_and_say(d, true).end.how == How::Done, t + ": the first Undo");
            const Asked a = undo_and_say(d, true);
            expect(a.end.how == How::Done && on(d.g, hair), d.kits_and(t + ": Undo brings it back: " + a.end.text));
            d.g.mistakes.clear();
        }
    }
    expect(tried > 0, "a shared hairstyle was tried, " + std::to_string(tried));
}
// Extra 3: a made piece has the piece itself under it, and the player picks that. It is on when the made one is off: done, and the place is free
void what_is_under_it()
{
    for (const Who who : kBoth) for (const char* what : {"vest", "gloves", "pants"}) {
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + what;
        const NewLook& l = what[0] == 'v' ? d.c.vest : what[0] == 'g' ? d.c.gloves : d.c.pants;
        expect(d.put(l).how == How::Done, d.kits_and(t + ": made"));
        std::erase_if(outfit(d, worn_slot(d)), [&](Kit k) { return k.id == l.original; });
        outfit(d, worn_slot(d)).push_back({l.original}); file(d.g, l.original, true); show(d); d.run(2'000); // the game has the plain one in the outfit too
        const auto r = d.wear(l.original);
        expect(r.how == How::Done && r.text.find("Only half") == std::string::npos && !on(d.g, id_of(l)) && on(d.g, l.original), d.kits_and(t + ": the plain one is on: " + r.text));
        expect(place(d.g, id_of(l)) < 0, d.kits_and(t + ": and the made one has given its place back"));
        d.g.mistakes.clear();
    }
}
// ---- which look a save had (LAST-1 to LAST-6, and what of LAST-2 was Ace's fault) ----
std::string words(const Together& d) { const auto& st = d.s->status(); return st.news_text + " " + st.look[0].offer + " " + st.look[1].offer + " " + st.dont_save + " " + d.w->dont_save(); }
bool named(const Together& d, std::uint32_t k) { return words(d).find(d.s->name(d.sw, k)) != std::string::npos; }
// What came off is on again: by itself, or after a yes. Said before is what stood there first
std::string yes_if_asked(Together& d) { std::string said = words(d); if (!d.offer().empty()) { (void)d.s->give_back(d.sw, true); d.run(60'000); } return said; }

// LAST-1: the game saves by itself while a pattern piece is being put on. It has its place then and is in no outfit, and a damaged load of the good
// save afterwards looks exactly like that. The look in the middle is no look of the player's
void half_a_step_is_no_look()
{
    int middle = 0;
    for (const Who who : kBoth) for (const bool over : {false, true}) for (int at = 100; at <= 4'000; at += 300) { // over: in the place of another made piece
        Together d(who);
        const std::string t = std::string(name(who)) + (over ? ", over another, " : ", ") + std::to_string(at) + " ms";
        const NewLook l = over ? d.c.vest_other : d.c.vest;
        if (over) expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": the first"));
        const std::uint32_t old = over ? id_of(d.c.vest) : 0, vest = id_of(l);
        const auto first = d.w->order(who, {.look = l});
        const std::size_t saves = d.g.made_saves.size();
        for (const auto end = d.g.now + at; d.g.now < end;) { if (d.w->reply().how == How::Asking) d.s->answer(true); d.step(); }
        d.g.start_save();
        expect(d.all(first).how == How::Done && on(d.g, vest), d.kits_and(t + ": the vest is on"));
        d.run(2'000);
        if (!expect(d.g.made_saves.size() == saves + 1, t + ": one save in the middle")) continue;
        const Saved half = d.g.made_saves.back();
        const auto& worn_then = half.chars[static_cast<int>(d.sw)].records.at(half.chars[static_cast<int>(d.sw)].active);
        const bool stored = std::any_of(half.places[static_cast<int>(d.sw)].begin(), half.places[static_cast<int>(d.sw)].end(), [&](const auto& p) { return p.id == vest; });
        const bool between = stored && !has(worn_then, vest);
        middle += between;
        const Saved whole = d.save();
        d.load(d.all_off(whole), true); d.run(60'000);
        expect(on(d.g, vest) || named(d, vest), d.kits_and(t + ": the good save, and the vest is off without a word: " + words(d)));
        (void)yes_if_asked(d);
        expect(on(d.g, vest) && place(d.g, vest) >= 0, d.kits_and(t + ": it is on again"));
        // and the save from the middle itself: whatever is off is named
        d.load(half, true); d.run(60'000);
        if (between) expect(on(d.g, vest) || named(d, vest), d.kits_and(t + ": the save from the middle, and the vest is off without a word: " + words(d)));
        if (old && !has(worn_then, old) && !has(worn_then, vest)) expect(named(d, old) || named(d, vest), d.kits_and(t + ": neither vest is in it, and no word: " + words(d)));
        d.g.mistakes.clear();
    }
    std::printf("     %d saves had the new piece in its place and in no outfit\n", middle);
    expect(middle >= 4, "some saves came in the middle");
}
// The same moment, and what is said at once: that save has neither the old look nor the new one
void says_that_a_save_is_half()
{
    int half = 0;
    for (const Who who : kBoth) for (int at = 100; at <= 6'000; at += 300) {
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + std::to_string(at) + " ms";
        d.g.resident.insert(d.c.pants.original);
        expect(d.wear(d.c.pants.original).how == How::Done, d.kits_and(t + ": the plain pants"));
        d.g.resident.erase(d.c.pants.original); d.run(2'000);
        const auto first = d.w->order(who, {.look = d.c.pants});
        for (const auto end = d.g.now + at; d.g.now < end;) { if (d.w->reply().how == How::Asking) d.s->answer(true); d.step(); }
        const std::size_t saves = d.g.made_saves.size();
        d.g.start_save();
        (void)d.all(first); d.run(4'000);
        if (!expect(d.g.made_saves.size() == saves + 1, t + ": one save")) continue;
        const auto& me = d.g.made_saves.back().chars[static_cast<int>(d.sw)]; // the lists count: the character is undressed a moment before them
        if (has(me.records.at(me.active), d.c.pants.original) || has(me.records.at(me.active), id_of(d.c.pants))) { d.g.mistakes.clear(); continue; }
        ++half;
        expect(words(d).find("in the middle of this change") != std::string::npos, d.kits_and(t + ": Ace says that this save is half done: " + words(d)));
        d.g.mistakes.clear();
    }
    std::printf("     %d saves without any pants\n", half);
    expect(complete_clothes ? !half : half >= 2, "some saves came while the pants were off. With complete_clothes they never are: " + std::to_string(half));
}
// LAST-3: "Put on" is refused, and for a moment the pants were off. That look was never in a save, so after a damaged load Ace doesn't take it for the one
void a_try_is_no_look()
{
    for (const Who who : kBoth) for (const bool kept : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (kept ? ", also in a saved outfit" : "");
        const std::uint32_t pants = d.c.pants.original;
        d.g.resident.insert(pants);
        expect(d.wear(pants).how == How::Done && place(d.g, pants) >= 0, d.kits_and(t + ": the plain pants, stored"));
        if (kept) { outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000); }
        const Saved x = d.save();
        const auto was = body_of(d.g);
        d.g.resident.erase(pants); // the game has no second copy ready
        const auto r = d.put(d.c.pants);
        expect(body_of(d.g).contains(r.how == How::Done ? id_of(d.c.pants) : pants), d.kits_and(t + ": on, or as before: " + r.text));
        d.load(d.all_off(x), true); d.run(60'000);
        const std::string said = yes_if_asked(d);
        expect(on(d.g, pants) || said.find(d.s->name(d.sw, pants)) != std::string::npos, d.kits_and(t + ": the pants of the save are off without a word: " + said));
        expect(on(d.g, pants), d.kits_and(t + ": they are on again: " + said));
        for (const auto k : body_of(d.g)) expect(was.contains(k), d.kits_and(t + ": on, and not in that save: " + d.s->name(d.sw, k) + " | " + said));
        d.g.mistakes.clear();
    }
}
// LAST-4: the outfit that is on is a saved one, and only that one has the piece. "Back on" has to be true on the character too
void on_in_the_saved_outfit()
{
    for (const Who who : kBoth) for (const bool face : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (face ? ", with a face" : "");
        const std::uint32_t vest = id_of(d.c.vest);
        if (face) expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": a vest"));
        outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000);
        expect(d.put(d.c.vest_other).how == How::Done && place(d.g, vest) >= 0, d.kits_and(t + ": another one, the saved outfit keeps the first"));
        worn_slot(d) = d.g.chars[static_cast<int>(d.sw)].last = kSlot; show(d); d.run(2'000);
        expect(on(d.g, vest), d.kits_and(t + ": the saved outfit is on"));
        const Saved x = d.save();
        d.load(d.all_off(x), true); d.run(60'000);
        const std::string said = yes_if_asked(d);
        expect(has(outfit(d, kSlot), vest) && on(d.g, vest), d.kits_and(t + ": in the outfit and on the character: " + said));
        expect(!on(d.g, id_of(d.c.vest_other)), d.kits_and(t + ": and not the other one"));
        d.g.mistakes.clear();
    }
}
// LAST-5: taken off, and still in a saved outfit. After a damaged load it goes back into that outfit, not onto the character. way 1: Undo has taken it off, so
// the last save is one step earlier than the save before it
void taken_off_stays_off()
{
    for (const Who who : kBoth) for (const bool face : {false, true}) for (const int way : {0, 1, 2}) { // 2: the face came after the vest
        Together d(who);
        const std::string t = std::string(name(who)) + (face ? ", with a face" : "") + (way == 1 ? ", by Undo" : way ? ", the face last" : "");
        const std::uint32_t vest = id_of(d.c.vest);
        if (way == 2 && !face) continue;
        if (face && way < 2) expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": a vest"));
        outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000);
        if (way == 2) expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        if (way == 1) (void)d.save();
        const auto r = way == 1 ? d.back() : d.all(d.w->take_off(d.sw, vest));
        expect(r.how == How::Done && !on(d.g, vest), d.kits_and(t + ": off: " + r.text));
        const Saved x = d.save();
        d.load(d.all_off(x), true); d.run(60'000);
        const std::string said = yes_if_asked(d);
        expect(!on(d.g, vest), d.kits_and(t + ": it stays off: " + said));
        expect(has(outfit(d, kSlot), vest), d.kits_and(t + ": and is in the saved outfit again: " + said));
        if (face) expect(on(d.g, ace::swap::head_ids(*d.people.one)[0]), d.kits_and(t + ": the face is on again"));
        d.g.mistakes.clear();
    }
}
// The same with something of the player's own, that the wardrobe has in a saved outfit: it got its storage place from the step with the face
void own_piece_taken_off()
{
    for (const Who who : kBoth) for (const int parts : {static_cast<int>(ace::swap::kFace), -1}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (parts < 0 ? ", all of a person" : ", a face");
        const std::uint32_t own = who == Who::jason ? 0x5fef5160u : outfit(d, worn_slot(d)).back().id;
        if (!has(outfit(d, worn_slot(d)), own)) { expect(false, d.kits_and(t + ": it is on")); continue; }
        outfit(d, kSlot) = outfit(d, worn_slot(d));
        if (place(d.g, own) < 0) for (int i = 21; i > 12; --i) if (!d.g.in_place(d.sw, i)) { d.g.set_place(d.sw, i, d.g.files.at(own)); break; }
        d.run(2'000);
        (void)d.other(d.s->become(d.sw, d.people.one->id, parts));
        if (!on(d.g, own)) { d.g.mistakes.clear(); continue; } // the person brought something else
        const auto r = d.other(d.s->remove(d.sw, {own}));
        expect(r.how == How::Done && !on(d.g, own), d.kits_and(t + ": off: " + r.text));
        const Saved x = d.save();
        const bool stored = place(d.g, own) >= 0;
        d.load(d.all_off(x), true); d.run(60'000);
        const std::string said = yes_if_asked(d);
        expect(!on(d.g, own), d.kits_and(t + ": " + d.s->name(d.sw, own) + " stays off: " + said));
        if (stored) expect(has(outfit(d, kSlot), own), d.kits_and(t + ": and is in the saved outfit again: " + said));
        d.g.mistakes.clear();
    }
}
// LAST-6: the teeth of the own look need no storage place, and the first load of the game has shown it. After a restart with another face on, only Ace's
// file knows that: Undo must not say that they will be gone
void needs_no_place_over_a_start()
{
    for (const Who who : kBoth) for (const bool two : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (two ? ", two faces" : "");
        const auto was = body_of(d.g);
        expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        if (two) { d.load(d.save(), true); d.run(20'000); expect(d.other(d.s->become(d.sw, d.people.two->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": another one")); }
        d.load(d.save(), true); d.run(20'000);
        std::string said;
        for (int n = 0; n < (two ? 2 : 1); ++n) { const Asked a = undo_and_say(d, true); expect(a.end.how == How::Done, d.kits_and(t + ": Undo: " + a.end.text)); said += a.text + a.end.text; }
        expect(body_of(d.g) == was, d.kits_and(t + ": the own look is back"));
        const auto then = after_a_start(d);
        for (const auto k : was) {
            const std::string n = d.s->name(d.sw, k);
            expect((said.find(n) != std::string::npos) != then.contains(k), d.kits_and(t + ": " + n + (then.contains(k) ? " is there after the next load, and Ace said it goes: " : " is gone after the next load, and Ace said nothing: ") + said));
        }
        d.g.mistakes.clear();
    }
}
// What was on in a save and is off after a load is named. Without any file of Ace's nobody knows if it was on: then only the log has it
void stored_and_in_no_outfit()
{
    for (const Who who : kBoth) for (const bool files : {true, false}) for (const bool other_played : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (files ? "" : ", Ace has no files") + (other_played ? ", the other one is played" : "");
        const std::uint32_t vest = id_of(d.c.vest);
        expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": a vest"));
        const Saved x = d.all_off(d.save());
        if (other_played) d.g.who = d.sw == ace::swap::Who::Lucia ? ace::swap::Who::Jason : ace::swap::Who::Lucia;
        d.stop();
        if (!files) for (const auto& f : fs::recursive_directory_iterator(d.folder)) if (f.is_regular_file() && f.path().parent_path().filename() == "ace-history") { std::error_code e; fs::remove(f.path(), e); }
        d.load(x, true); d.run(60'000);
        if (files) expect(named(d, vest), t + ": the vest is stored, was on, and has to be named: " + words(d) + d.tail());
        else expect(std::any_of(d.log.begin(), d.log.end(), [&](const std::string& l) { return l.find("stored, in no outfit") != std::string::npos && l.find(d.s->name(d.sw, vest)) != std::string::npos; }), t + ": the log has it: " + words(d) + d.tail());
        if (files) { // "Leave it off": that is the look now
            (void)d.s->give_back(d.sw, false); d.run(2'000);
            d.load(d.save(), true); d.run(60'000);
            expect(d.offer().empty() && !on(d.g, vest) && !named(d, vest), t + ": after the no there is nothing to tell: " + words(d) + d.tail());
        }
        d.g.mistakes.clear();
    }
}
// UNDO-1: the first load has left the vest off, and while the question about it is still open the player takes the gloves off, which another saved outfit
// has too. They stay off after every load, and the question comes again
void taken_off_while_asked()
{
    for (const Who who : kBoth) for (const bool damaged : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (damaged ? ", a damaged load" : ", a whole load");
        const std::uint32_t vest = id_of(d.c.vest), gloves = id_of(d.c.color);
        expect(d.put(d.c.color).how == How::Done, d.kits_and(t + ": the gloves"));
        outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000);
        expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": the vest"));
        Saved x = d.save();
        for (auto& [slot, l] : x.chars[static_cast<int>(d.sw)].records) std::erase_if(l, [&](Kit k) { return k.id == vest; });
        d.load(x, true); d.run(20'000);
        if (!expect(!d.offer().empty() && !on(d.g, vest) && on(d.g, gloves), d.kits_and(t + ": Ace asks about the vest: " + words(d)))) continue;
        const auto r = d.other(d.s->remove(d.sw, {gloves}));
        expect(r.how == How::Done && !on(d.g, gloves), d.kits_and(t + ": the gloves are off: " + r.text));
        const Saved y = d.save();
        for (int n = 0; n < 2; ++n) {
            d.load(damaged ? d.all_off(y) : y, true); d.run(60'000);
            const std::string said = words(d);
            expect(!on(d.g, gloves), d.kits_and(t + ": the gloves stay off: " + said));
            expect(said.find("Ace put") == std::string::npos && said.find("Gone after") == std::string::npos, d.kits_and(t + ": and no false word: " + said));
            expect(!on(d.g, vest) && d.offer().find(d.s->name(d.sw, vest)) != std::string::npos, d.kits_and(t + ": the question about the vest comes again: " + said));
        }
        (void)d.s->give_back(d.sw, true); d.run(60'000);
        expect(on(d.g, vest) && !on(d.g, gloves), d.kits_and(t + ": after a yes the vest is on, and the gloves are not: " + words(d)));
        d.g.mistakes.clear();
    }
}
// SAVE3-1: a made piece was taken off and its place is still filled, because another outfit had it or the game's own wardrobe took it off. The save after
// that is a finished look: the piece is off, and Ace neither asks nor puts it back
void made_piece_taken_off()
{
    for (const Who who : kBoth) for (const bool face : {false, true}) for (const bool wardrobe : {false, true}) for (const bool damaged : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (face ? ", with a face" : "") + (wardrobe ? ", in the game's wardrobe" : ", the outfit saved again") + (damaged ? ", a damaged load" : ", a whole load");
        const std::uint32_t vest = id_of(d.c.vest);
        if (face) expect(d.other(d.s->become(d.sw, d.people.one->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": the vest"));
        if (!wardrobe) { outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000); }
        (void)d.save();
        if (wardrobe) { std::erase_if(outfit(d, worn_slot(d)), [&](Kit k) { return k.id == vest; }); std::erase_if(d.g.body(), [&](Kit k) { return k.id == vest; }); }
        else { expect(d.other(d.s->remove(d.sw, {vest})).how == How::Done, d.kits_and(t + ": taken off")); outfit(d, kSlot) = outfit(d, worn_slot(d)); }
        d.run(2'000);
        if (!expect(place(d.g, vest) >= 0 && !on(d.g, vest), d.kits_and(t + ": off, and still in its place"))) continue;
        const Saved x = d.save();
        d.load(damaged ? d.all_off(x) : x, true); d.run(60'000);
        const std::string said = words(d);
        expect(!on(d.g, vest) && !named(d, vest), d.kits_and(t + ": the vest is off, and that is right: " + said));
        if (!damaged) expect(d.offer().empty(), d.kits_and(t + ": nothing to ask: " + said));
        if (face) expect(on(d.g, ace::swap::head_ids(*d.people.one)[0]), d.kits_and(t + ": the face is on: " + said));
        d.g.mistakes.clear();
    }
}
// UNDO-2: what lies in a place and in no outfit is mostly no loss, and Ace has nothing to say. The hats and glasses are from a real save
void no_word_without_a_loss()
{
    const std::vector<std::uint32_t> items[2] = {{0x9d1647a6, 0x5d41ac9a, 0x33355c07, 0x78b79ccd, 0xff3ca8a3}, {0xddc18e39, 0x7714ce5e, 0xf258974b, 0x46ade77b, 0x937c88c8, 0x24c25467}};
    for (const Who who : kBoth) for (const int way : {0, 1, 2}) { // hats and glasses; two faces one after the other; a person and then the own look
        Together d(who);
        const std::string t = std::string(name(who)) + (way == 0 ? ", hats and glasses" : way == 1 ? ", two faces" : ", the own look again");
        if (way == 0) for (int w = 0; w < 2; ++w) for (const std::uint32_t k : items[w]) {
            const auto x = static_cast<ace::swap::Who>(w);
            file(d.g, k);
            for (int i = 2; i < 22; ++i) if (!d.g.in_place(x, i)) { d.g.set_place(x, i, d.g.files.at(k)); break; }
        }
        if (way == 1) for (const Person* p : {d.people.one, d.people.two}) expect(d.other(d.s->become(d.sw, p->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": " + p->name));
        if (way == 2) { expect(d.other(d.s->become(d.sw, d.people.two->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face")); expect(d.other(d.s->own_look(d.sw)).how == How::Done, d.kits_and(t + ": the own look")); }
        d.run(2'000);
        const Saved x = d.save();
        for (const bool restart : {true, false, true}) {
            d.load(x, restart); d.run(60'000);
            expect(words(d).find("in no outfit") == std::string::npos && d.offer().empty(), t + ": nothing is lost, and no word: " + words(d) + d.tail());
        }
        d.g.mistakes.clear();
    }
}
// SAVE3-3: without Ace another outfit was put on and saved, so Ace doesn't know this save. The load leaves the head and the eyes off: that comes first, with what to do
void head_and_eyes_first()
{
    for (const Who who : kBoth) for (const bool vest : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (vest ? ", with a vest" : "");
        expect(d.other(d.s->become(d.sw, d.people.two->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": a face"));
        if (vest) expect(d.put(d.c.vest).how == How::Done, d.kits_and(t + ": the vest"));
        outfit(d, kSlot) = {{pretend::kMyShoes}};
        d.run(2'000);
        Saved x = d.save();
        d.stop();
        auto& me = x.chars[static_cast<int>(d.sw)];
        me.active = me.last = kSlot;
        d.load(d.all_off(x), true); d.run(60'000);
        const std::string said = d.s->status().news_text;
        const std::uint32_t head = ace::swap::head_ids(*d.people.two)[0];
        if (!expect(!on(d.g, head), d.kits_and(t + ": the load has left the head off: " + said))) continue;
        expect(said.starts_with("The head") && said.find("eyes") != std::string::npos && said.find("Don't save. Load this save again.") != std::string::npos, d.kits_and(t + ": head and eyes first, and what to do: " + said));
        d.load(x, true); d.run(60'000); // the next load brings them
        expect(on(d.g, head) && words(d).find("Don't save") == std::string::npos, d.kits_and(t + ": a whole load: all there, and nothing to tell: " + words(d)));
        d.g.mistakes.clear();
    }
}
// "No sunburn" on the People page: the layers of the person and the own ones go, and only they. Counted right, saved, kept over a load and a restart, one Undo
void no_sunburn()
{
    const auto burnt = [](const World& g) { return static_cast<int>(std::count_if(g.body().begin(), g.body().end(), [](Kit k) { return ace::swap::is_sunburn(k.id); })); };
    const auto rest = [](const World& g) { std::set<std::uint32_t> l; for (const Kit k : g.body()) if (!ace::swap::is_sunburn(k.id)) l.insert(k.id); return l; };
    for (const Who who : kBoth) {
        const auto w = ace::to_swap(who);
        std::vector<const Person*> some{cast(who).one}; // brings none; the own ones stay on under it
        for (const Person& p : ace::swap::people()) if (p.who == w && p.kind != ace::swap::PersonKind::Own && p.model_key && pieces->offered(p) && some.size() < 6)
            for (const Kit k : ace::swap::kits(p.face)) if (ace::swap::is_sunburn(k.id)) { some.push_back(&p); break; }
        std::printf("     %s: %d people with sunburn\n", name(who), static_cast<int>(some.size()) - 1);
        expect(some.size() >= 2, std::string(name(who)) + ": somebody brings sunburn");
        for (const Person* p : some) for (const int parts : {static_cast<int>(ace::swap::kFace), -1}) {
            Together d(who);
            const std::string t = std::string(name(who)) + ", " + p->name + (parts < 0 ? ", all" : ", face");
            person(d.g, *p);
            int own = 0;
            for (auto& [slot, l] : d.g.chars[static_cast<int>(d.sw)].records) if (slot == ace::swap::kBaseLook)
                for (const Kit k : ace::swap::kits(ace::swap::own_look(d.sw).face)) if (ace::swap::is_sunburn(k.id)) { l.push_back(k); ++own; }
            { const Saved x = d.g.save(); d.load(x, true); } // the character as the game makes them: with the own layers
            d.run(3'000);
            const auto look = [&]() -> const ace::actions::Look& { return d.s->status().look[static_cast<int>(d.sw)]; }; // a restart makes another Session
            if (!expect(own > 0 && burnt(d.g) == own && look().sunburn, d.kits_and(t + ": the own sunburn is on, and Ace sees it"))) continue;
            const std::string was = facts(d.g);
            const auto state = [&] { return " (" + std::to_string(burnt(d.g)) + " on, Ace sees " + (look().sunburn ? "some" : "none") + ", face of " + (look().person ? look().person->name : "nobody") + ")"; };
            const int theirs = [&] { int n = 0; for (const Kit k : ace::swap::kits(p->face)) n += ace::swap::is_sunburn(k.id) && ace::swap::needs_place(d.sw, k.id); return n; }(); // with a storage place each
            // without the tick, as before
            const int plain_says = d.s->places_needed(d.sw, p->id, parts).more, free = free_now(d.g);
            expect(d.other(d.s->become(d.sw, p->id, parts)).how == How::Done && burnt(d.g) >= std::max(theirs, 1) && look().sunburn, d.kits_and(t + ": without the tick it stays"));
            const auto plain = rest(d.g);
            const std::string plain_all = facts(d.g);
            const Person* known = look().person; // whom Ace takes it for
            { const Saved x = d.save(); d.load(x, true); d.run(20'000); } // is Undo exact after a restart without the tick?
            const auto old_undo = d.back();
            expect(old_undo.how == How::Done && (facts(d.g) == was || all_but_kept(was, d.g)), d.kits_and(t + ": Undo without the tick: " + old_undo.text + differs(was, facts(d.g))));
            const std::string home = facts(d.g); // a piece that was worn without a place can have kept the one Ace gave it
            const int free_home = free_now(d.g), says_home = d.s->places_needed(d.sw, p->id, parts).more;
            expect(d.other(d.s->become(d.sw, p->id, parts)).how == How::Done && facts(d.g) == plain_all, d.kits_and(t + ": on again, the same" + differs(plain_all, facts(d.g))));
            expect(free - free_now(d.g) == plain_says, t + ": the places without the tick");
            // the same person again, now with it: it comes off, and gives its places back
            const auto off = d.other(d.s->become(d.sw, p->id, parts, false, true));
            expect(off.how == How::Done && !burnt(d.g) && rest(d.g) == plain && !look().sunburn, d.kits_and(t + ": the tick takes it off afterwards, and only it: " + off.text + state()));
            expect(free - free_now(d.g) <= plain_says && free - free_now(d.g) >= plain_says - theirs, t + ": and takes no new place (Undo may keep the old ones): " + std::to_string(free - free_now(d.g)) + ", " + std::to_string(plain_says));
            expect(d.back().how == How::Done && facts(d.g) == plain_all, d.kits_and(t + ": Undo brings it back" + differs(plain_all, facts(d.g))));
            const auto two = d.back();
            expect(two.how == How::Done && facts(d.g) == home, d.kits_and(t + ": and the own look: " + two.text + differs(home, facts(d.g))));
            // with the tick at once
            const int says = d.s->places_needed(d.sw, p->id, parts, false, true).more;
            expect(says == says_home - theirs, t + ": says fewer places: " + std::to_string(says) + ", " + std::to_string(says_home));
            const auto r = d.other(d.s->become(d.sw, p->id, parts, false, true));
            expect(r.how == How::Done && !burnt(d.g) && rest(d.g) == plain && !look().sunburn, d.kits_and(t + ": with the tick: " + r.text + state()));
            expect(free_home - free_now(d.g) == says && look().person == known, t + ": the places it said, " + std::to_string(says) + " and not " + std::to_string(free_home - free_now(d.g)) + ", and whose face it is: " + (known ? known->name : "nobody") + state());
            const std::string now = facts(d.g);
            const Saved x = d.save();
            for (const bool restart : {false, true}) {
                d.load(x, restart); d.run(20'000);
                expect(facts(d.g) == now && !burnt(d.g), d.kits_and(t + (restart ? ": after a restart" : ": after a load") + differs(now, facts(d.g))));
                expect(d.offer().empty() && d.s->status().dont_save.empty(), t + ": and no word about it: " + words(d));
            }
            const auto u = d.back();
            expect(u.how == How::Done && facts(d.g) == home && burnt(d.g) == own, d.kits_and(t + ": one Undo, after the restart too: " + u.text + differs(home, facts(d.g))));
            // and "her own look" brings the own ones back
            expect(d.other(d.s->become(d.sw, p->id, parts, false, true)).how == How::Done && d.other(d.s->own_look(d.sw)).how == How::Done && burnt(d.g) == own, d.kits_and(t + ": the own look has its own again"));
            d.g.mistakes.clear();
        }
    }
}
// ---- another color for the eyes ----
struct WholeOn { bool was = std::exchange(complete_clothes, true); ~WholeOn() { complete_clothes = was; } }; // it needs whole copies, as the shipped ace.ini has them
constexpr std::uint64_t kEyeBlue = 0xf4840ef42714d070;
using ace::maker::kIrises;
std::uint32_t eyes_id(std::uint32_t original, std::uint64_t picture) { return ace::maker::id_of({.original = original, .picture = picture}); }
void may_color(World& g, std::uint32_t original) { for (const auto& i : kIrises) g.may_make({.from = original, .id = eyes_id(original, i.picture), .average = true, .picture = i.picture}); }
std::uint64_t iris_of(const World& g, std::uint32_t kit) { for (const auto& v : g.seen(kit).vers) if (v.id == ace::swap::kBaseState) return v.tex_a; return 0; }
std::uint32_t eyes_of(const World& g) { std::uint32_t k = 0; for (const Kit x : g.body()) if (lists->table.layer(x.id).id == ace::maker::kEyes) k = x.id; return k; }
std::uint32_t eyes_of(const Person& p) { for (const Kit k : ace::swap::kits(p.face)) if (ace::swap::role_of(p.who, k.id) == ace::swap::Role::Eyes) return k.id; return 0; }
const Person* called(ace::swap::Who w, const std::string& n) { for (const Person& p : ace::swap::people()) if (p.who == w && n == p.name && p.kind != ace::swap::PersonKind::Own) return &p; return nullptr; }
std::vector<const Person*> with_real_eyes(Who who) // nullptr first: the character's own. Then people whose eyes are in the real data
{
    std::vector<const Person*> l{nullptr};
    const auto w = ace::to_swap(who);
    if (who == Who::lucia) l.push_back(called(w, "Dancer Nine1Nine (F)"));
    for (const Person& p : ace::swap::people()) {
        if (p.who != w || p.kind == ace::swap::PersonKind::Own || !p.model_key || !pieces->offered(p) || p.has(ace::swap::kPRecipe) || p.has(ace::swap::kPRawWorn) || l.size() > 8 || std::find(l.begin(), l.end(), &p) != l.end()) continue;
        if (const std::uint32_t k = eyes_of(p); k && std::any_of(pretend::kRealEyes.begin(), pretend::kRealEyes.end(), [&](const Def& d) { return d.id == k; })) l.push_back(&p);
    }
    return l;
}
std::string but_eyes_of(const std::string& s) // facts() without the eyes and their places
{
    std::string t;
    std::istringstream in(s);
    for (std::string line; std::getline(in, line); t += "\n") {
        std::istringstream p(line);
        for (std::string k; p >> k;) {
            std::uint32_t id = 0;
            try { id = static_cast<std::uint32_t>(std::stoul(k.substr(0, 8), nullptr, 16)); } catch (const std::exception&) {}
            if (k.size() < 8 || (id && lists->table.layer(id).id != ace::maker::kEyes)) t += k + " ";
        }
    }
    return t;
}
std::string but_eyes(const World& g) { return but_eyes_of(facts(g)); }
std::string all_of(const PatternWork::Eyes& e) { char c[120]; std::snprintf(c, sizeof c, "known %d kit %08x original %08x picture %016llx places %d ", e.known, e.kit, e.original, static_cast<unsigned long long>(e.picture), e.places); return c + e.why_not; }
bool says(const Together& d, const char* what) { return std::any_of(d.log.begin(), d.log.end(), [&](const std::string& l) { return l.find(what) != std::string::npos; }); }
bool same_but_order(const std::string& was, const World& g) { const std::string d = differs(was, facts(g)); return d.find(" +") == std::string::npos && d.find(" -") == std::string::npos; } // a piece that is made again takes any free place
// Exactly this pair is on, in the look and on the body, has its place, and the menu knows all about it
bool eyes_are(Together& d, std::uint32_t original, std::uint64_t picture, bool made, const std::string& t)
{
    d.run(1'500);
    const std::uint32_t kit = made ? eyes_id(original, picture) : original;
    const auto e = d.w->eyes_on(d.sw);
    bool ok = expect(many(d.g, ace::maker::kEyes) == 1 && eyes_of(d.g) == kit, d.kits_and(t + ": exactly this pair is on"));
    if (made) ok &= expect(place(d.g, kit) >= 0 && iris_of(d.g, original) != picture, t + ": and has a storage place" + d.tail());
    ok &= expect(e.known && e.kit == kit && e.original == original && e.picture == picture, t + ": the menu knows it: " + all_of(e));
    ok &= expect(ace::swap::role_of(d.sw, kit) == ace::swap::Role::Eyes && ace::swap::is_core(d.sw, kit), t + ": it counts as eyes");
    int stored = 0;
    for (int i = 0; i < 23; ++i) if (const auto k = d.g.in_place(d.g.who, i); k && d.w->made(k) && lists->table.layer(k).id == ace::maker::kEyes) ++stored;
    ok &= expect(stored == (made ? 1 : 0), t + ": no made pair is left in a place: " + std::to_string(stored) + d.tail());
    return ok;
}
std::uint64_t another(std::uint64_t than, std::uint64_t and_than = 0) { for (const auto& i : kIrises) if (i.picture != than && i.picture != and_than) return i.picture; return 0; }

// The own eyes and those of eight people: another color, a save and a restart, another one from there, the way back, and Undo of it all
void eyes_people()
{
    const WholeOn on_;
    for (const Who who : kBoth) for (const Person* p : with_real_eyes(who)) {
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + (p ? p->name : "own look");
        std::vector<std::string> was;
        if (p) {
            person(d.g, *p);
            const auto r = d.other(d.s->become(d.sw, p->id, ace::swap::kFace));
            if (!expect(r.how == How::Done, d.kits_and(t + ": the face: " + r.text))) continue;
            d.run(1'500);
        }
        if (many(d.g, ace::maker::kEyes) > 1) { // Donnie, the only one
            const std::string before = facts(d.g);
            const auto e = d.w->eyes_on(d.sw);
            const auto r = d.all(d.w->eyes(d.sw, kEyeBlue));
            std::printf("     %s: %s\n", t.c_str(), r.text.c_str());
            expect(!e.known && e.why_not.starts_with("Two pairs of eyes are on") && r.how == How::Failed && facts(d.g) == before, d.kits_and(t + ": two pairs: " + all_of(e)));
            continue;
        }
        const std::uint32_t original = p ? eyes_of(*p) : eyes_of(ace::swap::own_look(d.sw));
        may_color(d.g, original);
        const std::uint64_t own = iris_of(d.g, original), one = own == kEyeBlue ? another(own) : kEyeBlue, two = another(own, one);
        if (!expect(own && ace::maker::iris(own), d.kits_and(t + ": real eyes")) || !eyes_are(d, original, own, false, t + ", first")) continue;
        std::printf("     %s: eyes %08x, iris %016llx, %s place\n", t.c_str(), original, static_cast<unsigned long long>(own), place(d.g, original) >= 0 ? "with a" : "without a");
        const bool had = place(d.g, original) >= 0;
        const Person* person_before = d.s->status().look[static_cast<int>(d.sw)].person;
        const auto e = d.w->eyes_on(d.sw);
        expect(e.places == 1 && e.why_not.empty(), t + ": one place, and nothing against it: " + all_of(e));
        const std::string before = facts(d.g), rest = but_eyes(d.g);
        const int free = free_now(d.g);
        d.log.clear();
        const auto a = d.all(d.w->eyes(d.sw, one));
        expect(a.how == How::Done, d.kits_and(t + ": another color: " + a.text));
        if (!eyes_are(d, original, one, true, t + ", another color")) continue;
        expect(but_eyes(d.g) == rest, t + ": nothing but the eyes is another one" + differs(rest, but_eyes(d.g)));
        expect(a.text.find("another head") == std::string::npos && !says(d, "made for another head"), t + ": no word about another head: " + a.text);
        expect(free - free_now(d.g) <= 1 && free - free_now(d.g) >= 0, t + ": at most the one place: " + std::to_string(free - free_now(d.g)));
        expect(place(d.g, original) < 0 && free_now(d.g) == free - (had ? 0 : 1), t + ": the original gave its place back" + d.tail());
        const auto person_now = d.s->status().look[static_cast<int>(d.sw)].person;
        expect(person_now == person_before, t + ": still the same person: " + (person_now ? person_now->name : "nobody") + ", before " + (person_before ? person_before->name : "nobody"));
        expect(d.s->status().dont_save.empty() && d.w->dont_save().empty(), t + ": it can be saved: " + words(d));
        const std::string colored = facts(d.g);
        const Saved save = d.save();
        for (const bool restart : {true, false}) {
            d.load(save, restart);
            expect(facts(d.g) == colored && d.offer().empty() && d.s->status().dont_save.empty(), t + ": after a " + (restart ? "restart" : "load") + differs(colored, facts(d.g)) + words(d));
            eyes_are(d, original, one, true, t + ", loaded");
        }
        // from there, always out of the original
        const auto b = d.all(d.w->eyes(d.sw, two));
        expect(b.how == How::Done, d.kits_and(t + ": a second color: " + b.text));
        eyes_are(d, original, two, true, t + ", second color");
        expect(but_eyes(d.g) == rest && place(d.g, eyes_id(original, one)) < 0, t + ": the first made pair is gone" + differs(rest, but_eyes(d.g)));
        const std::string second = facts(d.g);
        const auto c = d.all(d.w->eyes(d.sw, 0));
        expect(c.how == How::Done, d.kits_and(t + ": the own color: " + c.text));
        eyes_are(d, original, own, false, t + ", own color");
        expect(but_eyes(d.g) == rest, t + ": nothing else" + differs(rest, but_eyes(d.g)));
        const std::string home = facts(d.g);
        // both ways again, then Undo all the way
        const auto u1 = d.back();
        expect(u1.how == How::Done && same_but_order(second, d.g), t + ": Undo brings the second color: " + u1.text + differs(second, facts(d.g)) + d.tail());
        eyes_are(d, original, two, true, t + ", Undo 1");
        const auto u2 = d.back();
        expect(u2.how == How::Done, t + ": Undo brings the first color: " + u2.text + d.tail());
        eyes_are(d, original, one, true, t + ", Undo 2");
        const auto u3 = d.back();
        expect(u3.how == How::Done && (facts(d.g) == before || all_but_kept(before, d.g)), t + ": and the own ones: " + u3.text + differs(before, facts(d.g)) + d.tail());
        eyes_are(d, original, own, false, t + ", Undo 3");
        (void)home;
        d.clean(t);
    }
}
// All of them on the dancer, one after the other. One is her own: then no copy is made
void eyes_all()
{
    const WholeOn on_;
    Together d(Who::lucia);
    const Person* p = called(d.sw, "Dancer Nine1Nine (F)");
    person(d.g, *p);
    expect(d.other(d.s->become(d.sw, p->id, ace::swap::kFace)).how == How::Done, d.kits_and("the dancer"));
    const std::uint32_t original = eyes_of(*p);
    may_color(d.g, original);
    const std::uint64_t own = iris_of(d.g, original);
    const std::string rest = but_eyes(d.g), first = facts(d.g);
    std::vector<std::string> looks;
    for (const auto& i : kIrises) {
        const std::string t = std::string("the dancer, ") + i.name;
        const auto e = d.w->eyes_on(d.sw);
        if (e.picture == i.picture) { const auto r = d.all(d.w->eyes(d.sw, i.picture)); expect(r.how == How::Failed && r.text.starts_with(ace::maker::kSameEyes) && r.text.find("changed") == std::string::npos, t + ": it is on: " + r.text); continue; }
        looks.push_back(facts(d.g));
        const auto r = d.all(d.w->eyes(d.sw, i.picture));
        expect(r.how == How::Done, d.kits_and(t + ": " + r.text));
        eyes_are(d, original, i.picture, i.picture != own, t);
        expect(but_eyes(d.g) == rest, t + ": nothing else" + differs(rest, but_eyes(d.g)));
    }
    const auto bad = d.all(d.w->eyes(d.sw, 5));
    expect(bad.how == How::Failed && bad.text == "Ace doesn't know this eye color.", "an unknown one: " + bad.text);
    int n = 0;
    while (!looks.empty() && d.s->status().can_undo) {
        const auto u = d.back();
        ++n;
        if (!expect(u.how == How::Done && many(d.g, ace::maker::kEyes) == 1 && but_eyes(d.g) == rest, d.kits_and("Undo " + std::to_string(n) + ": " + u.text))) break;
        expect(facts(d.g) == looks.back() || all_but_kept(looks.back(), d.g), "Undo " + std::to_string(n) + " is exact" + differs(looks.back(), facts(d.g)));
        looks.pop_back();
        if (looks.empty()) break;
    }
    std::printf("     %d steps back, %d left\n", n, static_cast<int>(looks.size()));
    expect(n >= 5, "Undo goes back several colors");
    d.clean("all of them");
}
// The eyes and everything else Ace does: another person, the own look, the skin, a pattern, own look of a pattern. In both directions
void eyes_and_the_rest()
{
    const WholeOn on_;
    for (const Who who : kBoth) {
        Together d(who);
        const std::string t = name(who);
        const Person &one = *d.people.one, &two = *d.people.two;
        const std::uint32_t original = eyes_of(one), next = eyes_of(two);
        for (const std::uint32_t k : {original, next, eyes_of(ace::swap::own_look(d.sw))}) may_color(d.g, k);
        const auto color = [&](std::uint32_t of) { return iris_of(d.g, of) == kEyeBlue ? another(kEyeBlue) : kEyeBlue; };
        std::vector<std::pair<std::string, std::string>> back;
        const auto step = [&](const std::string& n, const ace::actions::Reply& r) { expect(r.how == How::Done, d.kits_and(t + ", " + n + ": " + r.text)); expect(r.text.find("another head") == std::string::npos || n.find("person") != std::string::npos, t + ", " + n + ": " + r.text); };
        const auto now = [&](const std::string& n) { back.push_back({n, facts(d.g)}); };
        now("the start");
        step("a person", d.other(d.s->become(d.sw, one.id, ace::swap::kFace))); now("a person");
        const std::uint64_t mine = color(original);
        step("eyes", d.all(d.w->eyes(d.sw, mine))); eyes_are(d, original, mine, true, t + ", eyes"); now("eyes");
        step("the skin", d.other(d.s->match_body(d.sw))); eyes_are(d, original, mine, true, t + ", eyes after the skin"); now("the skin");
        step("a pattern", d.put(d.c.vest)); eyes_are(d, original, mine, true, t + ", eyes after a pattern"); now("a pattern");
        step("eyes after a pattern", d.all(d.w->eyes(d.sw, another(mine, iris_of(d.g, original)))));
        expect(rig::on(d.g, id_of(d.c.vest)), t + ": the pattern stays"); now("eyes after a pattern");
        d.load(d.save(), true);
        expect(facts(d.g) == back.back().second, t + ": after a restart" + differs(back.back().second, facts(d.g)) + words(d));
        const std::uint32_t made = eyes_of(d.g);
        step("another person", d.other(d.s->become(d.sw, two.id, ace::swap::kFace)));
        expect(place(d.g, made) < 0, d.kits_and(t + ": the made pair is gone, and its place is free"));
        eyes_are(d, next, iris_of(d.g, next), false, t + ", another person"); now("another person");
        step("their eyes", d.all(d.w->eyes(d.sw, color(next)))); eyes_are(d, next, color(next), true, t + ", their eyes"); now("their eyes");
        step("the own look", d.other(d.s->own_look(d.sw)));
        const std::uint32_t own = eyes_of(ace::swap::own_look(d.sw));
        eyes_are(d, own, iris_of(d.g, own), false, t + ", the own look"); now("the own look");
        for (std::size_t i = back.size() - 1; i-- > 0;) {
            const auto u = d.back();
            const std::string n = t + ", Undo of " + back[i + 1].first;
            if (!expect(u.how == How::Done && many(d.g, ace::maker::kEyes) == 1, d.kits_and(n + ": " + u.text))) break;
            expect(facts(d.g) == back[i].second || all_but_kept(back[i].second, d.g), n + " is exact" + differs(back[i].second, facts(d.g)) + d.tail());
            expect(d.s->status().dont_save.empty(), n + ": " + words(d));
        }
        d.clean(t);
    }
}
// Hardly any room. With none free nothing is changed and Ace says why, with one it works, and the way back to the own color never needs a new one it has not got
void eyes_full()
{
    const WholeOn on_;
    for (const Who who : kBoth) for (const int leave : {0, 1}) {
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + std::to_string(leave) + " free";
        const Person& p = *d.people.one;
        expect(d.other(d.s->become(d.sw, p.id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": the face"));
        const std::uint32_t original = eyes_of(p);
        may_color(d.g, original);
        const std::uint64_t own = iris_of(d.g, original), one = another(own), two = another(own, one);
        fill(d.g, leave); d.run(2'000);
        const std::string before = facts(d.g);
        const auto e = d.w->eyes_on(d.sw);
        const auto r = d.all(d.w->eyes(d.sw, one));
        if (!leave) {
            expect(e.known && e.picture == own && e.places == 1 && e.why_not.find("storage place") != std::string::npos, t + ": says so before: " + all_of(e));
            expect(r.how == How::Failed && facts(d.g) == before && r.text.ends_with("Nothing was changed."), d.kits_and(t + ": " + r.text));
            std::printf("     %s: %s / %s\n", t.c_str(), e.why_not.c_str(), r.text.c_str());
            // made with one free, which is filled then: no other color, and the way back
            continue;
        }
        expect(e.why_not.empty() && r.how == How::Done, d.kits_and(t + ": " + r.text + all_of(e)));
        eyes_are(d, original, one, true, t);
        const auto again = d.all(d.w->eyes(d.sw, two)); // the first pair has given its place back, so there is room for as many colors as the player likes
        expect(again.how == How::Done && free_now(d.g) == leave, d.kits_and(t + ", a second color: " + again.text));
        expect(d.back().how == How::Done, t + ": and back");
        eyes_are(d, original, one, true, t + ", back");
        fill(d.g, 0); d.run(2'000);
        const std::string colored = facts(d.g);
        const auto x = d.w->eyes_on(d.sw);
        const auto no = d.all(d.w->eyes(d.sw, two));
        std::printf("     %s, then none: %s / %s\n", t.c_str(), x.why_not.c_str(), no.text.c_str());
        if (no.how == How::Failed) expect(facts(d.g) == colored && !x.why_not.empty(), d.kits_and(t + ", then none: nothing was changed: " + no.text));
        const auto home = d.all(d.w->eyes(d.sw, 0));
        std::printf("     %s, the way back with none free: %s\n", t.c_str(), home.text.c_str());
        expect(many(d.g, ace::maker::kEyes) == 1 && (home.how == How::Done ? eyes_of(d.g) == original : facts(d.g) == colored), d.kits_and(t + ", the way back: " + home.text));
        const auto u = d.back();
        std::printf("     %s, Undo with none free: %s\n", t.c_str(), u.text.c_str());
        eyes_are(d, original, own, false, t + ", Undo with none free");
        expect(u.how == How::Done && u.text.starts_with("Undone") && u.text.find("eyes") == std::string::npos && place(d.g, original) >= 0 && but_eyes(d.g) == but_eyes_of(colored), d.kits_and(t + ", Undo with none free: " + u.text));
        d.clean(t);
    }
}
// Another eye color is on and somebody new needs every place, the one of the eyes too. Made eyes are nowhere else, so they can't be held while the
// change is made: then Ace says what is in the way and what to do, and doing that helps. Seen in the real game with Vicki
void eyes_crowded()
{
    const WholeOn on_;
    int said = 0;
    for (const Who who : kBoth) for (const Person* p : {cast(who).two, called(ace::to_swap(who), "Vicki")}) if (p) for (const int from_need : {-4, -1, 0, 1}) {
        Together d(who);
        person(d.g, *p);
        const std::uint32_t original = eyes_of(ace::swap::own_look(d.sw));
        may_color(d.g, original);
        const std::uint64_t own = iris_of(d.g, original), one = another(own);
        if (!expect(d.all(d.w->eyes(d.sw, one)).how == How::Done, d.kits_and("another color"))) continue;
        const int leave = std::max(0, d.s->places_needed(d.sw, p->id).more + from_need);
        if (leave > free_now(d.g)) continue;
        fill(d.g, leave); d.run(2'000);
        const std::string t = std::string(name(who)) + ", " + p->name + ", " + std::to_string(leave) + " places left", before = facts(d.g);
        const auto r = d.other(d.s->become(d.sw, p->id));
        std::printf("     %s: %s\n", t.c_str(), r.text.substr(0, 170).c_str());
        if (r.how == How::Done) { expect(many(d.g, ace::maker::kEyes) == 1, d.kits_and(t + ": one pair of eyes")); d.clean(t); continue; }
        expect(facts(d.g) == before, d.kits_and(t + ": nothing was changed: " + r.text));
        eyes_are(d, original, one, true, t);
        if (r.text.find("Set Eye color to Normal first") == std::string::npos) { expect(r.text.find("too little room for this") == std::string::npos, d.kits_and(t + ": the eyes are what is in the way: " + r.text)); d.clean(t); continue; }
        ++said;
        const auto home = d.all(d.w->eyes(d.sw, 0));
        const auto again = d.other(d.s->become(d.sw, p->id));
        expect(home.how == How::Done && again.how == How::Done, d.kits_and(t + ": what it says helps: " + home.text + " / " + again.text));
        d.clean(t);
    }
    expect(said > 0, "the case from the game was there " + std::to_string(said) + " times");
}
// The first load after a start takes everything stored off, and the game can take a place by itself
void eyes_lost()
{
    const WholeOn on_;
    for (const Who who : kBoth) for (const bool taken : {false, true}) {
        Together d(who);
        const std::string t = std::string(name(who)) + (taken ? ", the place is taken" : ", all off after a start");
        const Person& p = *d.people.one;
        expect(d.other(d.s->become(d.sw, p.id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": the face"));
        const std::uint32_t original = eyes_of(p);
        may_color(d.g, original);
        const std::uint64_t color = another(iris_of(d.g, original));
        expect(d.all(d.w->eyes(d.sw, color)).how == How::Done, d.kits_and(t + ": another color"));
        d.run(2'000);
        const std::string whole = facts(d.g);
        const std::uint32_t made = eyes_id(original, color);
        if (!taken) {
            d.load(d.all_off(d.save()), true);
            d.run(30'000);
            expect(facts(d.g) == whole, t + ": all of it is on again" + differs(whole, facts(d.g)) + words(d) + d.tail());
            eyes_are(d, original, color, true, t);
            expect(d.offer().empty() && d.s->status().dont_save.empty() && (d.s->status().news_text.find("Save the game to keep it.") != std::string::npos || d.s->status().news_text.find("Ace put them back") != std::string::npos), t + ": and Ace says so: " + words(d));
        } else {
            d.g.game_empties(d.g.who, place(d.g, made)); d.run(3'000);
            std::erase_if(d.g.body(), [&](Kit k) { return k.id == made; });
            d.run(30'000);
            const std::string said = d.s->status().news_text;
            std::printf("     %s: %s\n", t.c_str(), said.c_str());
            expect(said.find("eyes") != std::string::npos && said.find("no storage place") != std::string::npos, t + ": Ace says it as for any other pair: " + said);
            const auto r = d.other(d.s->become(d.sw, d.people.two->id, ace::swap::kFace));
            expect(r.how == How::Done && many(d.g, ace::maker::kEyes) == 1, d.kits_and(t + ": another person: " + r.text));
            const auto u = d.back();
            expect(u.how == How::Done && place(d.g, made) >= 0 && place(d.g, eyes_of(*d.people.two)) < 0, d.kits_and(t + ": Undo, and the pair has a place again: " + u.text)); // on the person it is as it was: not there
            expect(after_a_start(d).contains(made), d.kits_and(t + ": it is there after the next load"));
            eyes_are(d, original, color, true, t + ", loaded");
        }
        d.g.mistakes.clear();
    }
}
// A color that is the original's own while the original is not loaded, a saved outfit with a made pair, no room for Undo, an error, and a load in the middle
void eyes_more()
{
    const WholeOn on_;
    for (const Who who : kBoth) for (const Person* p : {static_cast<const Person*>(nullptr), cast(who).one, cast(who).two}) {
        Together d(who);
        const std::string t = std::string(name(who)) + ", " + (p ? p->name : "own look");
        if (p) expect(d.other(d.s->become(d.sw, p->id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": the face"));
        const std::uint32_t original = p ? eyes_of(*p) : eyes_of(ace::swap::own_look(d.sw));
        may_color(d.g, original);
        const std::uint64_t own = iris_of(d.g, original), one = another(own), two = another(own, one);
        const std::string first = facts(d.g);
        // an error of the maker: the eyes stay as they are
        d.g.add_fault = World::Fault::SayNo;
        const auto bad = d.all(d.w->eyes(d.sw, one));
        d.g.add_fault = World::Fault::None;
        expect(bad.how == How::Failed && facts(d.g) == first, d.kits_and(t + ": the maker can't: " + bad.text + differs(first, facts(d.g))));
        eyes_are(d, original, own, false, t + ", after an error");
        expect(d.all(d.w->eyes(d.sw, one)).how == How::Done, d.kits_and(t + ": another color"));
        const std::string colored = facts(d.g);
        const Saved save = d.save();
        // after a start the original is not loaded: nobody knows its own color yet
        d.load(save, true);
        const bool loaded = d.g.listed(original).id != 0;
        const auto r = d.all(d.w->eyes(d.sw, own));
        std::printf("     %s: the original is %sloaded after a start. Its own color: %s\n", t.c_str(), loaded ? "" : "not ", r.text.c_str());
        expect(r.how == How::Done, d.kits_and(t + ": its own color, from the list of colors: " + r.text));
        eyes_are(d, original, own, false, t + ", its own color");
        const auto u = d.back();
        expect(u.how == How::Done && same_but_order(colored, d.g), d.kits_and(t + ": one Undo: " + u.text + differs(colored, facts(d.g))));
        // loaded while Ace is at work: as it was in the save
        for (int at = 1; at < 40; at += 3) {
            d.load(save, false);
            const auto go = d.w->eyes(d.sw, at % 2 ? two : own);
            expect(go.how == How::Working, t + ": it starts: " + go.text);
            for (int i = 0; i < at && d.w->busy(); ++i) d.step();
            d.g.load(save, false);
            for (int i = 0; i < 6'000 && (d.w->busy() || d.w->settling()); ++i) d.step();
            d.run(30'000);
            expect(facts(d.g) == colored && d.s->status().dont_save.empty() && d.w->dont_save().empty(), t + ": a load after " + std::to_string(at * 100) + " ms: " + words(d) + differs(colored, facts(d.g)) + d.tail());
            eyes_are(d, original, one, true, t + ", loaded in the middle");
        }
        // the player saves the look in the wardrobe: this pair keeps its place, also when another color is on
        outfit(d, kSlot) = outfit(d, worn_slot(d)); d.run(2'000);
        const bool in_it = has(outfit(d, kSlot), eyes_id(original, one));
        expect(d.all(d.w->eyes(d.sw, two)).how == How::Done && many(d.g, ace::maker::kEyes) == 1 && eyes_of(d.g) == eyes_id(original, two), d.kits_and(t + ": a second color"));
        expect((place(d.g, eyes_id(original, one)) >= 0) == in_it, d.kits_and(t + ": the pair of the saved outfit keeps its place" + (in_it ? "" : ", but it is not in there")));
        // Undo needs the first color again, and there is no room to make it
        if (!in_it) {
            fill(d.g, 0); d.run(2'000);
            const std::string full = facts(d.g);
            const auto no = d.back();
            std::printf("     %s, no room to make the first color again: %s\n", t.c_str(), no.text.c_str());
            expect(no.how == How::Failed && facts(d.g) == full && no.text.find("storage place") != std::string::npos, d.kits_and(t + ": Undo without room changes nothing: " + no.text));
        }
        d.g.mistakes.clear();
    }
}
// A story look has the character's own head, so all of its face says which one it is. With another color of the eyes it is still that look
void eyes_and_the_name()
{
    const WholeOn on_;
    for (const Who who : kBoth) {
        int known = 0, tried = 0;
        for (const Person& p : ace::swap::people()) {
            const auto w = ace::to_swap(who);
            const auto heads = ace::swap::head_ids(p);
            if (known == 3 || tried == 12 || p.who != w || p.kind == ace::swap::PersonKind::Own || !pieces->offered(p) || p.has(ace::swap::kPRecipe) || !eyes_of(p) || heads.size() != 1 || !ace::swap::is_own(w, heads[0])) continue;
            Together d(who);
            const std::string t = std::string(name(who)) + ", " + p.name;
            person(d.g, p);
            ++tried;
            if (d.other(d.s->become(d.sw, p.id, -1)).how != How::Done) continue;
            // their hair does not go on in the pretend game, and without it nobody is known: it is put there by hand
            for (auto& [slot, l] : d.g.chars[static_cast<int>(d.sw)].records) if (slot == ace::swap::kBaseLook || slot == ace::swap::kWornRecord)
                for (const Kit k : ace::swap::kits(p.hair)) if (!has(l, k.id) && !lists->table.is_child(k.id)) { file(d.g, k.id, true); l.push_back(k); }
            { const Saved x = d.g.save(); d.load(x, true); }
            const auto now = [&] { return d.s->status().look[static_cast<int>(d.sw)].person; };
            const Person* was = now();
            if (!was || many(d.g, ace::maker::kEyes) != 1) continue;
            ++known;
            const std::uint32_t original = eyes_of(d.g);
            may_color(d.g, original);
            const auto r = d.all(d.w->eyes(d.sw, another(iris_of(d.g, original))));
            expect(r.how == How::Done && eyes_of(d.g) != original && now() == was, d.kits_and(t + ": still " + was->name + ", not " + (now() ? now()->name : "nobody") + ": " + r.text));
            d.load(d.save(), true);
            expect(now() == was, t + ": also after a restart: " + (now() ? now()->name : "nobody"));
        }
        std::printf("     %s: %d story looks known, of %d\n", name(who), known, tried);
        expect(known > 0, std::string(name(who)) + ": there is one to look at");
    }
}
// The words: the page Wearing, codes, and everything that says no
void eyes_words()
{
    for (const bool whole : {false, true}) {
        const WholeOn on_;
        complete_clothes = whole;
        Together d(Who::lucia);
        const Person& p = *d.people.one;
        expect(d.other(d.s->become(d.sw, p.id, ace::swap::kFace)).how == How::Done, d.kits_and("the face"));
        const std::uint32_t original = eyes_of(p);
        may_color(d.g, original);
        const std::uint64_t own = iris_of(d.g, original), color = another(own);
        const std::string before = facts(d.g);
        if (!whole) {
            const auto e = d.w->eyes_on(d.sw);
            const auto r = d.all(d.w->eyes(d.sw, color));
            expect(e.known && e.picture == own && e.why_not.find("complete_clothes = on") != std::string::npos, "says it before: " + all_of(e));
            expect(r.how == How::Failed && r.text.find("complete_clothes = on") != std::string::npos && facts(d.g) == before, d.kits_and("without whole copies: " + r.text));
            continue;
        }
        const auto same = d.all(d.w->eyes(d.sw, 0));
        expect(same.how == How::Failed && same.text == "These eyes have their own color already.", "the own color again: " + same.text);
        expect(d.all(d.w->eyes(d.sw, color)).how == How::Done, d.kits_and("another color"));
        const std::uint32_t made = eyes_id(original, color);
        ace::Item card;
        card.name = "Eyes (worn by Mandy)"; card.hash = made;
        d.w->name_made(made, card);
        const auto* is = ace::maker::iris(color);
        std::printf("     the page Wearing: %s\n", card.name.c_str());
        expect(card.name == std::string("Eyes (worn by Mandy), ") + is->name && !card.hash, "its name: " + card.name);
        ace::swap::State s;
        expect(d.s->read(d.sw, s) && d.w->with_originals(s) == 0, "a code gets the game's own eyes, and no word about patterns");
        for (const auto& r : s.records) for (const Kit k : r.kits) expect(k.id != made, "and never the made pair");
        const auto l = d.w->made(made);
        expect(l && l->original == original && !l->any(), "the lists take it for the pair it was made from");
        expect(!d.w->why_not(Who::lucia, {.original = original, .pattern = kPurple}).empty() && !d.w->why_no_piece(Who::lucia, original).empty(), "no pattern for eyes");
        expect(d.mine().empty(), "eyes are none of the patterns");
        d.g.who = ace::swap::Who::Jason; d.run(3'000);
        const auto e = d.w->eyes_on(ace::swap::Who::Lucia);
        const auto r = d.all(d.w->eyes(ace::swap::Who::Lucia, own));
        expect(r.how == How::Failed, "not while Jason is played: " + r.text + " / " + all_of(e));
    }
}
// Beside the other things that touch a face: always exactly one pair, and Undo finds the look from before
void eyes_beside()
{
    const WholeOn on_;
    for (const Who who : kBoth) for (int part = 0; part < 9; ++part) {
        Together d(who);
        const Person &one = *d.people.one, &two = *d.people.two;
        static const char* const words[] = {"the files are lost", "a code of somebody", "taken off on the page Wearing", "the same person again", "only the body of somebody", "only the hair of somebody", "other eyes from the list", "the clothes come off", "the face with the clothes"};
        const std::string t = std::string(name(who)) + ", " + words[part];
        expect(d.other(d.s->become(d.sw, one.id, ace::swap::kFace)).how == How::Done, d.kits_and(t + ": the face"));
        const std::uint32_t original = eyes_of(one), next = eyes_of(two);
        may_color(d.g, original); may_color(d.g, next);
        const std::uint64_t color = another(iris_of(d.g, original));
        expect(d.all(d.w->eyes(d.sw, color)).how == How::Done, d.kits_and(t + ": another color"));
        const std::uint32_t made = eyes_id(original, color);
        std::string before = facts(d.g);
        ace::actions::Reply r;
        switch (part) {
        case 0: {
            const Saved x = d.save();
            d.stop();
            for (const auto& f : fs::directory_iterator(d.folder)) { std::printf("     goes: %s\n", f.path().filename().string().c_str()); fs::remove_all(f.path()); }
            d.g.load(x, true); d.start(); d.run(40'000);
            eyes_are(d, original, color, true, t + ", loaded");
            before = facts(d.g);
            r = d.other(d.s->become(d.sw, two.id, ace::swap::kFace));
            break;
        }
        case 1: {
            std::vector<std::uint32_t> l;
            for (const auto* k : {&two.face, &two.hair}) for (const Kit x : ace::swap::kits(*k)) l.push_back(x.id);
            r = d.other(d.s->put_on_look(d.sw, l, {}, {}));
            break;
        }
        case 2: r = d.all(d.w->take_off(d.sw, made)); break;
        case 3: r = d.other(d.s->become(d.sw, one.id, ace::swap::kFace)); break;
        case 4: r = d.other(d.s->become(d.sw, two.id, ace::swap::kBody)); break;
        case 5: r = d.other(d.s->become(d.sw, two.id, ace::swap::kHair)); break;
        case 6: r = d.all(d.w->put_on(d.sw, {d.s->pick(d.sw, next)})); break;
        case 7: r = d.other(d.s->clothes_off(d.sw)); break;
        case 8: r = d.other(d.s->become(d.sw, two.id, -1)); break;
        }
        d.run(1'500);
        std::printf("     %s: %d %s, eyes %08x (made %08x, original %08x, next %08x)\n", t.c_str(), static_cast<int>(r.how), r.text.c_str(), eyes_of(d.g), made, original, next);
        expect(many(d.g, ace::maker::kEyes) == 1, d.kits_and(t + ": one pair"));
        for (const auto& [slot, l] : d.g.chars[static_cast<int>(d.sw)].records) {
            const auto n = std::count_if(l.begin(), l.end(), [&](Kit k) { return lists->table.layer(k.id).id == ace::maker::kEyes; });
            const bool head = std::any_of(l.begin(), l.end(), [&](Kit k) { return ace::swap::role_of(d.sw, k.id) == ace::swap::Role::Head; });
            expect(n <= 1 && (!head || n == 1), t + ": every outfit has one pair, " + std::to_string(n));
        }
        if (r.how == How::Done) {
            const bool stays = part == 4 || part == 5 || part == 7;
            if (stays) eyes_are(d, original, color, true, t);
            else if (part == 3) eyes_are(d, original, iris_of(d.g, original), false, t);
            else expect(eyes_of(d.g) != made && place(d.g, made) < 0, d.kits_and(t + ": the made pair is gone"));
            if (part && part != 2) expect(d.w->eyes_on(d.sw).known, t + ": the menu knows it: " + all_of(d.w->eyes_on(d.sw)));
            const auto u = d.back();
            expect(u.how == How::Done && (same_but_order(before, d.g) || all_but_kept(before, d.g)), d.kits_and(t + ": Undo: " + u.text + differs(before, facts(d.g))));
            eyes_are(d, original, color, true, t + ", Undo");
            const Saved x = d.save();
            d.load(x, true);
            eyes_are(d, original, color, true, t + ", Undo and a restart");
        }
        d.clean(t);
    }
}
// People with all their clothes on, as they walk around: another color, a restart, and back
void eyes_dressed()
{
    const WholeOn on_;
    for (const Who who : kBoth) {
        int n = 0, done = 0;
        std::vector<const Person*> l;
        for (const Person& p : ace::swap::people()) if (p.who == ace::to_swap(who) && p.model_key && p.kind != ace::swap::PersonKind::Own && pieces->offered(p) && !p.has(ace::swap::kPRecipe) && !p.has(ace::swap::kPRawWorn) && eyes_of(p) && ace::swap::head_ids(p).size() == 1) l.push_back(&p);
        std::map<std::uint64_t, std::map<std::string, std::uint32_t>> wardrobes; // model -> kind -> one piece of clothing the item list has seen on it
        for (std::uint32_t i = 0; i < lists->index.size(); ++i) {
            const auto it = lists->index.at(i);
            if (it.tab != ace::items::Tab::clothing || it.animal || lists->table.is_child(it.id) || !pieces->can_load(it.id) || (it.who && !(it.who & (who == Who::jason ? ace::items::kJason : ace::items::kLucia)))) continue;
            for (const char* kind : {"T-shirts and tops", "Jackets and coats", "Shoes", "Watches", "Gloves"}) if (it.kind_name == kind)
                for (std::uint32_t c = 0; c < it.carrier_count; ++c) wardrobes[lists->index.carrier(i, c).model].try_emplace(kind, it.id);
        }
        std::erase_if(l, [&](const Person* p) { const auto w = wardrobes.find(p->model_key); return w == wardrobes.end() || w->second.size() < 2; });
        for (std::size_t i = 0; i < l.size() && n < 18; i += std::max<std::size_t>(1, l.size() / 18)) {
            const Person& p = *l[i];
            Together d(who);
            const std::string t = std::string(name(who)) + ", " + p.name + " dressed";
            std::vector<std::uint32_t> clothes;
            for (const auto& [kind, k] : wardrobes.at(p.model_key)) clothes.push_back(k);
            person(d.g, p, clothes);
            if (Def e = d.g.files.at(eyes_of(p)); std::none_of(pretend::kRealEyes.begin(), pretend::kRealEyes.end(), [&](const Def& x) { return x.id == e.id; })) { // like a real pair
                e = pretend::kRealEyes[i % pretend::kRealEyes.size()]; e.id = eyes_of(p); d.g.files[e.id] = e;
            }
            const auto r = d.other(d.s->become(d.sw, p.id, ace::swap::kFace | ace::swap::kHair | ace::swap::kBody));
            ++n;
            if (r.how != How::Done) { std::printf("     %s: %s\n", t.c_str(), r.text.c_str()); continue; }
            for (const std::uint32_t k : clothes) (void)d.wear(k);
            const auto dressed = std::count_if(clothes.begin(), clothes.end(), [&](std::uint32_t k) { return on(d.g, k); });
            d.run(3'000);
            if (many(d.g, ace::maker::kEyes) != 1) { std::printf("     %s: %d pairs\n", t.c_str(), many(d.g, ace::maker::kEyes)); continue; }
            const std::uint32_t original = eyes_of(d.g);
            may_color(d.g, original);
            const std::uint64_t color = another(iris_of(d.g, original));
            const std::string before = facts(d.g), rest = but_eyes(d.g);
            const int free = free_now(d.g);
            const auto e = d.w->eyes_on(d.sw);
            const auto x = d.all(d.w->eyes(d.sw, color));
            std::printf("     %s in %d pieces: %d free, %s\n", t.c_str(), static_cast<int>(dressed), free, x.text.c_str());
            if (!e.why_not.empty()) { expect(x.how == How::Failed && facts(d.g) == before, t + ": nothing was changed" + differs(before, facts(d.g))); continue; }
            if (!expect(x.how == How::Done, d.kits_and(t + ": another color: " + x.text))) continue;
            eyes_are(d, original, color, true, t);
            expect(but_eyes(d.g) == rest, t + ": nothing else" + differs(rest, but_eyes(d.g)));
            const std::string colored = facts(d.g);
            d.load(d.save(), true);
            eyes_are(d, original, color, true, t + ", after a restart");
            const auto home = d.all(d.w->eyes(d.sw, 0));
            expect(home.how == How::Done, d.kits_and(t + ": back: " + home.text));
            eyes_are(d, original, iris_of(d.g, original), false, t + ", back");
            ++done;
        }
        std::printf("     %s: %d dressed people of %d, tried %d\n", name(who), done, static_cast<int>(l.size()), n);
        expect(done >= 12, std::string(name(who)) + ": at least 12 dressed people");
    }
}
int main(int argc, char** argv)
{
    if (argc < 3) return 2;
    root = argv[1];
    fs::create_directories(root);
    { std::ifstream f(fs::path(argv[2]) / "ace-patterns.bin", std::ios::binary); list_bytes.assign(std::istreambuf_iterator<char>(f), {}); }
    lists = &ace::load_lists(argv[2]);
    if (!lists->index_problem.empty() || patterns_.open(list_bytes.data(), list_bytes.size())) return std::puts("FAILED: the lists can't be read"), 1;
    pieces = std::make_unique<ace::actions::Pieces>(lists->table, &lists->index);
    for (const Who x : kBoth) if (const Cast c = cast(x); !c.one || !c.two) return std::puts("FAILED: nobody to try"), 1; else std::printf("     %s: %s, %s\n", name(x), c.one->name, c.two->name);
    return check::run({{"chain", chain}, {"sunburn", no_sunburn}, {"own-again", own_again}, {"little-room", little_room}, {"nails", nails}, {"clothes", clothes_over_it}, {"load", load_in_the_middle}, {"first-load", first_load}, {"empty-outfits", empty_outfits}, {"first-load-no-room", first_load_without_room}, {"both-plain-again", both_plain_again}, {"unused-piece", unused_piece},
        {"others-between", others_between}, {"between-two-jobs", between_two_jobs}, {"saved-with-it", saved_with_it}, {"outfit-deleted", outfit_deleted}, {"outfit-saved-over", outfit_saved_over}, {"save-from-before", save_from_before}, {"made-in-another-order", made_in_another_order}, {"short-of-places", short_of_places},
        {"hair-keeps-the-new-place", hair_keeps_the_new_place}, {"saved-and-worn", saved_and_worn}, {"undo-no-false-word", undo_no_false_word}, {"undo-keeps-the-eyes", undo_keeps_the_eyes}, {"eyes-without-a-place", eyes_without_a_place}, {"remembers-without-undo", remembers_without_undo}, {"question-outlives-a-save", question_outlives_a_save}, {"hair-from-the-same-one", hair_from_the_same_one}, {"what-is-under-it", what_is_under_it},
        {"half-a-step-is-no-look", half_a_step_is_no_look}, {"says-that-a-save-is-half", says_that_a_save_is_half}, {"a-try-is-no-look", a_try_is_no_look}, {"on-in-the-saved-outfit", on_in_the_saved_outfit}, {"taken-off-stays-off", taken_off_stays_off}, {"own-piece-taken-off", own_piece_taken_off}, {"needs-no-place-over-a-start", needs_no_place_over_a_start}, {"stored-and-in-no-outfit", stored_and_in_no_outfit},
        {"taken-off-while-asked", taken_off_while_asked}, {"made-piece-taken-off", made_piece_taken_off}, {"no-word-without-a-loss", no_word_without_a_loss}, {"head-and-eyes-first", head_and_eyes_first},
        {"eyes-people", eyes_people}, {"eyes-all", eyes_all}, {"eyes-and-the-rest", eyes_and_the_rest}, {"eyes-full", eyes_full}, {"eyes-crowded", eyes_crowded}, {"eyes-lost", eyes_lost}, {"eyes-words", eyes_words}, {"eyes-more", eyes_more}, {"eyes-and-the-name", eyes_and_the_name}, {"eyes-beside", eyes_beside}, {"eyes-dressed", eyes_dressed}}, argc > 3 ? argv[3] : "");
}
