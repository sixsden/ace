// Works out one action from the state that was just read. Changes nothing.
#include "ops.hpp"
#include <algorithm>
#include <set>

namespace ace::actions {

namespace {
KitList* kits_of(State& s, std::uint32_t slot) { swap::Record* r = s.find(slot); return r ? &r->kits : nullptr; }
constexpr std::uint32_t kEyeLayer = 0xea24b45e, kLashLayer = 0x83a664e7;
constexpr std::uint32_t kFingers = 0xb7f3eca1, kToes = 0xc9469a2b, kHerNails = 0x70dae552; // polish on the fingers, on the toes, and her natural toenails
// A character has one piece of each of these: head, eyes, eye caps, teeth, upper and lower body, hair and its colour, brows, beard, skin tone, lashes
constexpr std::uint32_t kOnce[] = {0x378ad10c, kEyeLayer, 0xf87ba513, 0x96edae5c, 0x3817131d, 0x44925bfd, 0x864b03ae, 0x83bc550a, 0x7c50ad43, 0x44d2709f, 0x2b7f9bc8, kLashLayer};
constexpr std::pair<std::uint32_t, const char*> kBody[] = {{0x378ad10c, "two heads"}, {kEyeLayer, "two pairs of eyes"}, {0x96edae5c, "two sets of teeth"}, {0x3817131d, "two upper bodies"}, {0x44925bfd, "two lower bodies"}};
constexpr const char* kNoUnderLater = "Put underwear on before you save: some of these clothes have no storage place and will be gone after the next load.";
constexpr const char* kUnder = "Underwear goes on with it, because nothing else surely covers.";
constexpr const char* kBareLater = "No storage place is free for this. It would be gone after the next load, and nothing would cover that part then. Nothing was changed.";
// Counted as the menu counts: what has to go into empty places, and how many of those there are
std::string no_room(const State& now, const swap::Plan& l)
{
    int free = 0, need = static_cast<int>(l.will_not_stay.size());
    for (std::size_t i = 0; i < now.places.size(); ++i) free += !now.places[i] && !worn_place(static_cast<int>(i));
    for (const auto& s : l.store) need += !s.was;
    return std::string("Not enough room to save this: it needs ") + (need == 1 ? "1 storage place" : std::to_string(need) + " storage places") + ", and " + (free ? std::to_string(free) : "none") + (free > 1 ? " are" : " is") + " free. Your outfits or another tool use the others. Nothing was changed.";
}
} // namespace

// Ace's pieces that are still in one of the outfits
std::vector<Session::Mine> Session::mine_on(const Here& here, const State& now) const
{
    std::vector<Mine> l;
    for (const Mine& m : here.mine) if (std::any_of(now.records.begin(), now.records.end(), [&](const auto& r) { return !r.readable || holds(r.kits, m.r.kit); })) l.push_back(m);
    return l;
}

// The look as it would be without Ace's pieces: what "take off" goes back to. Worked out anew before every step, so clothes
// the player has changed in the game since then stay changed.
State Session::without(const State& now, const std::vector<Mine>& mine, const State* base) const
{
    State s = now;
    if (mine.empty()) return s;
    std::vector<hash::Remembered> off;
    for (const Mine& m : mine) off.push_back(m.r);
    for (const std::uint32_t slot : look_and_worn(now)) {
        const swap::Record* r = now.find(slot);
        if (!r || !r->readable || std::none_of(off.begin(), off.end(), [&](const auto& m) { return holds(r->kits, m.kit); })) continue;
        const bool worn = slot == swap::kWornRecord;
        const swap::Record* old = base ? base->find(slot) : nullptr;
        if (base && worn) if (const swap::Record* a = base->find(base->active); a && a->readable && !a->kits.empty()) old = a;
        KitList out;
        if (hash::take_out(table_, now.who, r->kits, old && old->readable ? &old->kits : nullptr, off, off, worn, out)) *kits_of(s, slot) = std::move(out);
    }
    for (std::size_t i = 0; i < s.places.size(); ++i) {
        const std::uint32_t was = base ? base->places[i] : 0;
        if (was != s.places[i] && std::any_of(off.begin(), off.end(), [&](const auto& m) { return m.kit == s.places[i]; })) s.places[i] = 0;
    }
    if (base) for (std::size_t i = 0; i < s.places.size(); ++i) if (const std::uint32_t was = base->places[i]; was && !holds_place(s, was) && in_outfits(s, was) && under_->worn_place(was) < 0) {
        const int to = s.places[i] || worn_place(static_cast<int>(i)) ? free_place(s) : static_cast<int>(i); // the game can have given it to something else since
        if (to >= 0) s.places[static_cast<std::size_t>(to)] = was;
    }
    return s;
}

// The face, hair or body of somebody, and never clothes. Make-up, body hair and skin details can be of no group.
// Ace's steps do not tell for long who stored a piece: old ones are deleted
bool Session::of_a_look(Who who, std::uint32_t kit) const
{
    const swap::Group g = swap::group_of(who, kit);
    if (g != swap::Group::None) return g != swap::Group::Clothes;
    const Sort s = sort_of(who, kit);
    return s == Sort::MakeUp || s == Sort::Skin || s == Sort::BodyHair || s == Sort::Fixed;
}

// What must keep its place, also when no outfit has it (any more): what Ace's pieces have replaced and will come back, and clothes
// that somebody else has stored. Both planners would take such a place as "used by nobody".
std::vector<std::uint32_t> Session::reserved(const State& now) const
{
    std::vector<std::uint32_t> l;
    const Here& here = here_[static_cast<int>(now.who)];
    const auto on = [&](const State& s, std::uint32_t k) { return std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) { return holds(r.kits, k); }); };
    for (std::size_t i = 0; i < now.places.size(); ++i) {
        const std::uint32_t k = now.places[i];
        if (!k) continue;
        const swap::Group g = swap::group_of(now.who, k);
        const bool by_ace = std::any_of(history_->steps.begin(), history_->steps.end(), [&](const auto& x) { return x.second.who == now.who && holds_place(x.second.own_end(), k) && !holds_place(x.second.before.state, k); });
        const Repair& r = repair_[static_cast<int>(now.who)];
        if ((r.want && holds(r.of, k)) || (here.has_base && !on(now, k) && on(here.base, k)) || (!by_ace && (g == swap::Group::None || g == swap::Group::Clothes) && !of_a_look(now.who, k))) add(l, k);
    }
    return l;
}

// Places that can be used again, as the People page uses them: what is there is in no outfit of either character, not carried,
// and either Ace itself has stored it, or it belongs to the face, hair or body of a person who is off again. Undo puts it back
bool Session::give_up_leftovers(State& s) const
{
    bool any = false;
    for (std::size_t i = 0; i < s.places.size(); ++i) {
        const std::uint32_t k = s.places[i];
        if (!k || worn_place(static_cast<int>(i)) || holds(s.other_uses, k) || holds(s.carried, k)) continue;
        if (std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) { return !r.readable || holds(r.kits, k); })) continue;
        const swap::Group g = swap::group_of(s.who, k);
        const bool of_somebody = g == swap::Group::Face || g == swap::Group::Hair || g == swap::Group::Body;
        if (!can_bring(s.who, k)) continue;
        if (!of_somebody && std::none_of(history_->steps.begin(), history_->steps.end(), [&](const auto& x) { return x.second.who == s.who && x.second.own_end().places[i] == k && x.second.before.state.places[i] != k; })) continue;
        s.places[i] = 0;
        any = true;
    }
    return any;
}

// The build: the one piece the game gives a character's body its proportions with. Every save has one of these, and which one changes with the story.
// A person's body takes its place. Save Garage's list of the own look has none, so the own look came back without it: the body was not hers any more.
namespace {
constexpr std::uint32_t kBuilds[] = { // the game's layer 1e047664, without what belongs to somebody else: Vicki 4f23a9d1, Kat c91ce06d, the bachelor ac77002e
    0x01b58f25, 0x0493f95d, 0x154286cd, 0x22a15897, 0x29a6278b, 0x3d95302f, 0x4515b980, 0x4eec8703, 0x595dfcfc, 0x60b2aa8f, 0x7a9cf563,
    0x8595c4c1, 0x9d40f390, 0xbe097ca3, 0xbe8672b5, 0xc7ac1e45, 0xd3dd051d, 0xd6304f1e, 0xd88fe72d, 0xe3213548, 0xf8be3faf};
const swap::Kit* build_in(const swap::Record* r, std::span<const std::uint32_t> of)
{
    if (r && r->readable) for (const Kit& k : r->kits) if (std::find(of.begin(), of.end(), k.id) != of.end()) return &k;
    return nullptr;
}
}
// Seen in saves that no tool had touched: in the outfits, and in no storage place. The first one is in most of them
std::span<const std::uint32_t> Session::seen_builds(Who who)
{
    static constexpr std::uint32_t hers[] = {0xe3213548, 0x9d40f390, 0x595dfcfc, 0xd3dd051d, 0x60b2aa8f}, his[] = {0x01b58f25, 0xd6304f1e, 0x3d95302f};
    return who == Who::Lucia ? std::span<const std::uint32_t>(hers) : his;
}
std::vector<std::pair<std::uint32_t, Kit>> Session::own_build(const State& now) const
{
    const Who who = now.who;
    const Here& here = here_[static_cast<int>(who)];
    const auto own_head = [&](const swap::Record* r) { return r && std::any_of(r->kits.begin(), r->kits.end(), [&](Kit k) { return swap::role_of(who, k.id) == swap::Role::Head && swap::is_own(who, k.id); }); };
    const auto ready = [&](const Kit* k) { return k && live_.loaded({k->id}); };
    struct Seen { const State* s; const std::vector<Mine>* mine; bool untouched; }; // mine: what Ace had put on then. untouched: by Ace, so every build in it is the game's
    // One that Ace put on, or that came with somebody's body out of a code, is not the character's own
    const auto its_own = [&](const swap::Record* r, const Seen& x) -> const Kit* {
        const Kit* k = own_head(r) ? build_in(r, x.untouched ? std::span<const std::uint32_t>(kBuilds) : seen_builds(who)) : nullptr;
        return k && ready(k) && (!x.mine || std::none_of(x.mine->begin(), x.mine->end(), [&](const Mine& m) { return m.r.kit == k->id; })) ? k : nullptr;
    };
    std::vector<Seen> looks, others; // the newest first: what led to this look, and all that Ace remembers of this character, from other saves too
    const auto both = [&](const Step& x, std::vector<Seen>& l) { l.push_back({&x.own_end(), &x.mine, false}); l.push_back({&x.before.state, &x.mine_before, !x.parent}); };
    for (const Step* x = history_->step(here.step); x; x = history_->step(x->parent)) if (x->who == who) both(*x, looks);
    for (auto x = history_->steps.rbegin(); x != history_->steps.rend(); ++x) if (x->second.who == who) both(x->second, others);
    for (auto m = history_->marks.rbegin(); m != history_->marks.rend(); ++m) if (m->who == who) {
        const Step* x = history_->step(m->step);
        others.push_back({&m->seen, x ? &x->mine : nullptr, !m->step});
    }
    std::vector<std::pair<std::uint32_t, Kit>> out;
    for (const std::uint32_t slot : swap::look_records(now)) {
        const swap::Record* is = now.find(slot);
        const Kit* k = its_own(is, {&now, &here.mine, !here.step});
        for (const bool same : {true, false}) for (const Seen& x : looks) {
            if (k) break;
            for (const auto& r : x.s->records) if ((!same || r.slot == slot) && !k) k = its_own(&r, x);
        }
        for (const Seen& x : others) if (!k) k = its_own(x.s->find(swap::kBaseLook), x); // of another save: the one of the base look, for every outfit
        if (!k) k = build_in(is, seen_builds(who)); // beside a person's: the game puts it back at a load
        const Kit usual{seen_builds(who).front()};
        if (!ready(k)) k = ready(&usual) ? &usual : nullptr;
        if (k) out.emplace_back(slot, *k);
    }
    return out;
}
std::vector<std::uint32_t> Session::left_behind(const State& now, const State& then) const
{
    std::vector<std::uint32_t> l;
    const Here& here = here_[static_cast<int>(now.who)];
    // An outfit that can't be read may need any of them. One that was never made is empty: Under::read_state()
    for (const auto& r : now.records) if (!r.readable) if (const auto* b = here.has_base ? here.base.find(r.slot) : nullptr; !b || (b->readable && !b->kits.empty())) return l;
    const auto stored_by_ace = [&](std::uint32_t k) { // on the way to this look. Put on alone is not enough: somebody else may have stored it
        for (const Step* x = history_->step(here.step); x; x = history_->step(x->parent)) if (x->who == now.who && holds_place(x->own_end(), k) && !holds_place(x->before.state, k)) return true;
        return false;
    };
    const auto keep = reserved(now);
    for (std::size_t i = 0; i < now.places.size(); ++i) {
        const std::uint32_t k = now.places[i];
        if (!k || worn_place(static_cast<int>(i)) || in_outfits(then, k) || holds(now.other_uses, k) || holds(keep, k) || table_.is_made(k)) continue; // a made piece is nowhere else
        if (under_->worn_place(k) < 0 && (of_a_look(now.who, k) || stored_by_ace(k)) && can_bring(now.who, k) && !other_needs(now.who, k)) add(l, k);
    }
    return l;
}

// A person or the own look. swap/ only takes out what it knows. A piece of another tool, or one of Ace's own when its files are gone,
// would stay next to the new one: so what the new look brings a piece of the same layer for goes out as well
swap::Plan Session::plan_look(const State& now, const Op& op, swap::Request& q, bool& covered, bool& under_later) const
{
    const Who who = op.who;
    const bool own = op.kind == Op::Kind::OwnLook;
    const swap::Person* p = own ? &swap::own_look(who) : swap::find_person(who, op.person);
    q.kind = own ? swap::Request::Kind::OwnLook : swap::Request::Kind::Person;
    q.person = op.person;
    q.parts = op.parts;
    q.keep_own_skin = op.keep_skin;
    q.no_sunburn = op.no_sunburn;
    if (p) for (const Kit k : swap::part_kits(*p, swap::Group::Clothes)) if (under_->worn_place(k.id) >= 0) q.game_keeps.push_back(k.id);
    const int parts = !p || p->has(swap::kPRecipe) || p->has(swap::kPRawWorn) ? 0 : op.parts < 0 ? swap::default_parts(*p) : op.parts;
    std::map<std::uint32_t, int> brings;    // a layer, and the part of the look it comes with
    KitList theirs;
    for (const auto g : {swap::Group::Face, swap::Group::Hair, swap::Group::Body}) if (const int part = 1 << (static_cast<int>(g) - 1); parts & part) for (const Kit k : swap::part_kits(*p, g)) {
        theirs.push_back(k);
        const swap::Role r = swap::role_of(who, k.id);
        if (op.keep_skin && (r == swap::Role::Hands || r == swap::Role::Feet || r == swap::Role::Complexion || r == swap::Role::Overlay || r == swap::Role::SkinSet)) continue;
        if (const hash::Layer l = table_.layer(k.id); !l.many && std::find(std::begin(kOnce), std::end(kOnce), l.id) != std::end(kOnce)) brings.emplace(l.id, part);
    }
    const auto goes = [&](const KitList& kits, bool look) {
        for (const Kit k : kits) if (const auto b = brings.find(table_.layer(k.id).id); b != brings.end() && !holds(theirs, k.id)) {
            // the barber's brows and beard are the player's choice: they stay in the outfit worn
            const bool strange = !table_.is_own(who, k.id) && swap::role_of(who, k.id) == swap::Role::None && swap::group_of(who, k.id) == swap::Group::None && (look || swap::needs_place(who, k.id));
            if (strange || k.id == kHisLashes) q.custom.push_back({k.id, b->second});
        }
    };
    for (const std::uint32_t slot : swap::look_records(now)) goes(now.find(slot)->kits, true);
    for (const swap::Record* r : {now.find(swap::kWornRecord), shown_outfit(now)}) if (r) goes(r->kits, false);
    // Polish that comes with their clothes takes the place of the polish in the look. Else both would be drawn at once
    if (parts & swap::kClothes) for (const std::uint32_t layer : {kFingers, kToes}) {
        const KitList l = swap::part_kits(*p, swap::Group::Clothes);
        const auto of = [&](Kit k) { return table_.layer(k.id).id == layer; };
        if (std::none_of(l.begin(), l.end(), of)) continue;
        for (const std::uint32_t slot : swap::look_records(now)) for (const Kit k : now.find(slot)->kits) if (of(k) && k.id != kHerNails && !holds(l, k.id)) q.custom.push_back({k.id, swap::kClothes});
    }
    std::vector<hash::Remembered> kept;
    const bool own_skin = op.keep_skin && p && p->has(swap::kPOwnSkinChoice) && !p->has(swap::kPRecipe); // then a skin tone Ace has put on stays too
    for (const Mine& m : mine_on(here_[static_cast<int>(who)], now)) if (!own_skin || !is_tone(m.r.kit)) kept.push_back(m.r);
    for (const auto& c : hash::for_swap(table_, kept)) q.custom.push_back(c);

    // swap/ knows only the skin tones of its people: it would take away one of somebody's, and give the own one back beside another
    if (own_skin) for (const Mine& m : mine_on(here_[static_cast<int>(who)], now)) if (is_tone(m.r.kit) && holds(screen_lists(now), m.r.kit)) {
        const swap::Person& self = swap::own_look(who);
        for (const auto* some : {&self.face, &self.hair, &self.body}) for (const Kit k : swap::kits(*some)) if (k.id != m.r.kit && is_tone(k.id)) q.custom.push_back({k.id, -1});
        if (live_.loaded({m.r.kit})) q.look_too.push_back({m.r.kit, m.version});
    }

    if (own && (parts & swap::kBody)) q.look_back = own_build(now);

    // tried on, and the game did not show it: it stays out
    for (const std::uint32_t k : not_shown_) if (!holds(screen_lists(now), k)) q.custom.insert(q.custom.begin(), {k, -1});

    swap::Plan l = swap::make_plan(now, q);
    const auto again = [&] { return l.status == swap::Status::Ready || l.status == swap::Status::NothingToDo; };
    if (own && who == Who::Jason && (parts & swap::kFace) && again() && live_.loaded({kHisLashes})) {
        const State then = swap::after_plan(now, l);
        const swap::Record* r = then.find(swap::kBaseLook);
        if (r && std::none_of(r->kits.begin(), r->kits.end(), [&](Kit k) { return table_.layer(k.id).id == kLashLayer; })) { q.look_too.push_back({kHisLashes}); l = swap::make_plan(now, q); }
    }
    // A foot always has a nail piece in the look: polish, or the natural toenails. The polish goes with the old body when it was Ace's, and with the old
    // clothes when the new ones bring some. Then the natural ones come in, whatever took it out. Also when they were missing before this.
    // Not while the game does not have them ready: asking for them would stop the whole change. plan() tells the player then
    if (who == Who::Lucia && again()) {
        const auto toes = [&](const State& s, std::uint32_t slot) { KitList t; if (const swap::Record* r = s.find(slot)) for (const Kit k : r->kits) if (table_.layer(k.id).id == kToes) t.push_back(k); return t; };
        const State then = swap::after_plan(now, l);
        bool gap = false, made = false; // made: by this plan
        KitList others;
        for (const std::uint32_t slot : swap::look_records(then)) {
            const KitList t = toes(then, slot);
            if (t.empty()) { gap = true; made = made || !toes(now, slot).empty(); }
            for (const Kit k : t) if (k.id != kHerNails && !holds(others, k.id)) others.push_back(k);
        }
        // look_too goes into all of them, and none may get two. Polish that is only in some goes out for a gap made here, not for an old one
        if (gap && (made || others.empty()) && live_.loaded({kHerNails})) {
            for (const Kit k : others) q.custom.push_back({k.id, -1});
            q.look_too.push_back({kHerNails});
            l = swap::make_plan(now, q);
        }
    }
    if (again()) if (const int gap = bare(now, swap::after_plan(now, l), nullptr)) { q.worn_too = cover_of(who, gap); covered = true; l = swap::make_plan(now, q); }
    if (again()) {
        const State then = swap::after_plan(now, l);
        const auto lost = gone_later(now, then, l);
        if (no_way_to_cover(now, then, lost)) { l.status = swap::Status::BadRequest; l.problem = kBareLater; return l; }
        if (State covered_too = then; cover_what_is_left(now, covered_too, lost)) {
            const KitList &a = shown_outfit(then)->kits, &b = covered_too.find(swap::kWornRecord)->kits;
            for (const Kit k : b) if (!holds(a, k.id)) add(q.worn_too, k);
            for (const Kit k : a) if (!holds(b, k.id)) q.custom.insert(q.custom.begin(), {k.id, -1}); // goes out, whatever part is picked
            under_later = true;
            l = swap::make_plan(now, q);
        }
    }
    // Nobody is on any more: what they had stored gives its place back at once. It used to wait there for Undo, and the menu showed a full storage
    if (own && again()) if (q.give_back = left_behind(now, swap::after_plan(now, l)); !q.give_back.empty()) l = swap::make_plan(now, q);
    return l;
}
// The pieces that a load takes off after this: those without a storage place, from earlier too and whoever put them on, and what a new hat pushes out
std::vector<std::uint32_t> Session::gone_later(const State& now, const State& want, const swap::Plan& l) const
{
    std::vector<std::uint32_t> lost;
    for (const auto& k : l.will_not_stay) add(lost, k.kit);
    for (const Loss& x : losses(want)) add(lost, x.kit);
    for (const std::uint32_t k : pushed_out(now, want, l.carry)) add(lost, k);
    int sure = 0; // what covers now for sure. Where nothing else did, everything stays as the player had it
    const KitList on = screen_lists(now);
    for (const Kit k : on) if (!may_go(now.who, k.id)) sure |= covers(k.id);
    for (const Kit k : screen_lists(want)) if (const int parts = may_go(now.who, k.id); parts && (!holds(on, k.id) || !(parts & ~sure))) add(lost, k.id);
    return lost;
}
// The game writes a hat, glasses or headphones into place 0, 1 or 22 itself. In some saves something else is stored there, and outfits need it
std::vector<std::uint32_t> Session::pushed_out(const State& now, const State& want, const KitList& carry) const
{
    std::vector<std::uint32_t> l;
    KitList hats = carry; // and one that an outfit brings back on
    const KitList on = screen_lists(now);
    for (const Kit k : screen_lists(want)) if (!holds(on, k.id) && !holds(hats, k.id)) hats.push_back(k);
    for (const Kit k : hats) if (const int i = under_->worn_place(k.id); i >= 0)
        if (const std::uint32_t old = now.places[static_cast<std::size_t>(i)]; old && old != k.id && under_->worn_place(old) < 0 && in_outfits(want, old) && std::count(now.places.begin(), now.places.end(), old) == 1 && hash::place_need(index_, table_, now.who, old) != hash::Need::No) add(l, old);
    return l;
}
// What would be bare after the next load, because the pieces that cover it now are gone then
int Session::bare_later(const State& now, State want, const std::vector<std::uint32_t>& lost) const
{
    int by_them = 0;
    for (const std::uint32_t k : lost) by_them |= covers(k, true);
    if (!by_them) return 0;
    for (auto& r : want.records) std::erase_if(r.kits, [&](Kit k) { return holds(lost, k.id); });
    return bare(now, want, nullptr) & by_them;
}
// What covers now is gone after the next load, and the new piece itself is where the underwear would go: no save has two pieces of
// underwear of one layer in an outfit
bool Session::no_way_to_cover(const State& now, const State& want, const std::vector<std::uint32_t>& lost) const
{
    const swap::Record* worn = shown_outfit(want);
    for (const Kit c : cover_of(now.who, bare_later(now, want, lost))) for (const Kit k : worn ? worn->kits : KitList{})
        if (k.id != c.id && holds(lost, k.id) && !in_outfits(now, k.id) && table_.layer(k.id).id && table_.layer(k.id).id == table_.layer(c.id).id) return true;
    return false;
}
// Underwear for then. An older one that has no storage place gives way to it
bool Session::cover_what_is_left(const State& now, State& want, const std::vector<std::uint32_t>& lost) const
{
    const int parts = bare_later(now, want, lost);
    swap::Record* worn = want.find(swap::kWornRecord);
    if (!parts || !worn) return false;
    into_worn(want);
    for (const Kit c : cover_of(now.who, parts)) std::erase_if(worn->kits, [&](Kit k) { return holds(lost, k.id) && table_.layer(k.id).id && table_.layer(k.id).id == table_.layer(c.id).id; });
    return cover_up(want, parts);
}
// A tattoo or make-up of the person who is on goes with that person and needs no question. Ace's own steps say it, or most of that
// person's face, hair or body is on
bool Session::came_with_a_person(const State& now, std::uint32_t kit) const
{
    for (const auto& [id, s] : history_->steps) if (s.who == now.who && in_outfits(s.own_end(), kit) && !in_outfits(s.before.state, kit) && std::none_of(s.mine.begin(), s.mine.end(), [&](const Mine& m) { return m.r.kit == kit; })) return true;
    const KitList on = screen_lists(now);
    for (const swap::Person& p : swap::people()) if (p.who == now.who && p.kind != swap::PersonKind::Own) for (const auto g : {swap::Group::Face, swap::Group::Hair, swap::Group::Body})
        if (const KitList l = swap::part_kits(p, g); holds(l, kit) && std::count_if(l.begin(), l.end(), [&](Kit k) { return holds(on, k.id); }) * 3 >= static_cast<std::ptrdiff_t>(l.size() * 2)) return true;
    return false;
}
// What the player has put on or bought, and a new person takes off. What only gives way to the new one of its kind (hair for hair) is
// what was asked for. Tattoos, make-up and piercings sit side by side: they would be gone without a word
std::vector<std::uint32_t> Session::own_that_go(const State& now, const State& after, const std::vector<Mine>& mine) const
{
    const auto all = [](const State& s) { KitList l; for (const std::uint32_t slot : swap::look_records(s)) for (const Kit k : s.find(slot)->kits) if (!holds(l, k.id)) l.push_back(k); for (const Kit k : screen_lists(s)) if (!holds(l, k.id)) l.push_back(k); return l; };
    const KitList from = all(now), to = all(after);
    // Fingers and toes are two things. And the natural toenails are no new polish: what goes for them has to be named
    const auto kind = [&](std::uint32_t k) { const Sort s = sort_of(now.who, k); return std::pair{s, s == Sort::Nails ? table_.layer(k).id : 0u}; };
    std::set<std::pair<Sort, std::uint32_t>> comes;
    for (const Kit k : to) if (!holds(from, k.id) && k.id != kHerNails) comes.insert(kind(k.id));
    std::vector<std::uint32_t> l;
    for (const Kit k : from) {
        if (holds(to, k.id) || table_.is_own(now.who, k.id)) continue;
        const Sort s = sort_of(now.who, k.id);
        const bool beside = s == Sort::Tattoo || s == Sort::ShopTattoo || s == Sort::MakeUp || s == Sort::Piercing;
        const bool ours = std::any_of(mine.begin(), mine.end(), [&](const Mine& m) { return m.r.kit == k.id; });
        if (ours ? beside || s == Sort::Skin || !comes.contains(kind(k.id)) : beside && !came_with_a_person(now, k.id)) l.push_back(k.id);
    }
    return l;
}
// The last look at a plan: nobody gets a second head, second eyes, teeth or a second body beside the one there is
std::string Session::two_of_a_kind(const State& before, const State& after, const Op& op) const
{
    const auto count = [&](std::initializer_list<const KitList*> lists, std::uint32_t layer) { std::set<std::uint32_t> l; for (const KitList* x : lists) for (const Kit k : *x) if (table_.layer(k.id).id == layer) l.insert(k.id); return l.size(); };
    const swap::Person* p = op.kind == Op::Kind::OwnLook ? &swap::own_look(op.who) : swap::find_person(op.who, op.person);
    const KitList face = p ? swap::kits(p->face) : KitList{}, body = p ? swap::kits(p->body) : KitList{};
    for (const std::uint32_t slot : swap::look_records(after)) for (const auto& [layer, what] : kBody) {
        const swap::Record *a = before.find(slot), *x = shown_outfit(before), *y = shown_outfit(after);
        const KitList none;
        if (count({&after.find(slot)->kits, y ? &y->kits : &none}, layer) > std::max({std::size_t{1}, count({a ? &a->kits : &none, x ? &x->kits : &none}, layer), count({&face, &body}, layer)}))
            return std::string("This would leave ") + what + " on " + name_of(op.who) + ". Nothing was changed.";
    }
    return {};
}

Session::Prepared Session::plan(const Op& op, const State& now) const
{
    using Is = Prepared::Can;
    using Kind = Op::Kind;
    Prepared p;
    const Here& here = here_[static_cast<int>(op.who)];
    p.mine = mine_on(here, now);
    p.base = without(now, p.mine, here.has_base ? &here.base : nullptr);
    std::vector<hash::Remembered> kept;
    for (const Mine& m : p.mine) kept.push_back(m.r);
    const auto no = [&](std::string why) { p.can = Is::No; p.problem = std::move(why); return std::move(p); };
    const auto nothing = [&](std::string why) { p.can = Is::Nothing; p.problem = std::move(why); return std::move(p); };

    const swap::Plan* lists = nullptr;
    hash::Plan by_hash;
    swap::Plan by_swap;
    const auto exact = [&](State want) { // swap::Job's Undo makes the lists equal to any state
        want.other_uses = now.other_uses; want.carried = now.carried;
        p.before = std::move(want); p.after = now;
        p.has_before = p.has_after = true;
        p.request.kind = swap::Request::Kind::Undo;
    };

    switch (op.kind) {
    case Kind::PutOn: {
        p.order.kind = hash::Order::Kind::PutOn;
        p.order.bare = op.bare;
        for (const Pick& k : op.picks) p.order.custom.push_back(k.entry);
        p.order.earlier = kept;
        p.order.original = &p.base;
        const auto fits_the_head = [&](std::uint32_t eyes) { // the pair that is on with another color, or that pair again: the same eyeball
            const auto from = [&](std::uint32_t k) { const std::uint32_t o = index_ ? index_->made_from(k) : 0; return o ? o : k; };
            const swap::Record* look = now.find(swap::kBaseLook);
            return look && std::any_of(look->kits.begin(), look->kits.end(), [&](Kit k) { return from(k.id) == from(eyes); });
        };
        for (const Pick& k : op.picks) if (k.entry.part == hash::Part::FaceLayer && k.entry.slot == kEyeLayer && !table_.is_own(op.who, k.entry.kit) && !fits_the_head(k.entry.kit)) p.lines.push_back("These eyes may be made for another head. If they look wrong, press Undo before you save.");
        if (std::any_of(op.picks.begin(), op.picks.end(), [&](const Pick& k) { return item(k.entry.kit).big_body; })) p.lines.push_back("This is made for a bigger body. It may not fit.");
        if (kept.size() + op.picks.size() > hash::kMaxRemembered) return no("Too many pieces are on. Take some off first.");
        // Eyes with another color: the pair they were made from gives its place back, or every change would end with one free place less. Undo stores it again
        for (const Pick& k : op.picks) if (const std::uint32_t from = index_ && table_.is_made(k.entry.kit) && swap::is_core(op.who, k.entry.kit) ? index_->made_from(k.entry.kit) : 0; from && can_bring(op.who, from) && !other_needs(op.who, from)) p.order.give_back.push_back(from);
        by_hash = hash::make_plan(table_, index_, now, p.order);
        // No room, but places are still taken by pieces of a person who is off again (swap/ leaves them there for Undo, and
        // only counts them as free itself). Then those places are used.
        bool cleared = false;
        if (by_hash.lists.status == swap::Status::NotEnoughRoom || !by_hash.lists.will_not_stay.empty()) if (State roomy = now; give_up_leftovers(roomy)) {
            hash::Plan again = hash::make_plan(table_, index_, roomy, p.order);
            if (again.ready() && (!by_hash.ready() || again.lists.will_not_stay.size() < by_hash.lists.will_not_stay.size())) {
                for (std::size_t i = 0; i < now.places.size(); ++i) if (!again.lists.places[i] && !roomy.places[i]) again.lists.places[i] = now.places[i]; // the others stay
                by_hash = std::move(again);
                cleared = true;
            }
        }
        if (by_hash.lists.status == swap::Status::NotEnoughRoom) return no(no_room(now, by_hash.lists));
        if (by_hash.lists.status != swap::Status::Ready && by_hash.lists.status != swap::Status::NothingToDo) return no(by_hash.lists.problem.empty() ? "Not enough memory. Nothing was changed." : by_hash.lists.problem);
        p.by_hash = true;
        // a version hash/ does not know: the same lists with that version in them, written by the other job
        const State lists_only = swap::after_plan(now, by_hash.lists);
        State want = lists_only;
        for (const std::uint32_t slot : look_and_worn(want)) if (KitList* l = kits_of(want, slot)) for (Kit& k : *l) for (const Pick& o : op.picks) if (k.id == o.entry.kit) k.state = o.version;
        (void)without_came_back(want);
        // whatever a piece turns out to be: what covered before gives way only to something that covers, or underwear goes on
        if (cover_up(want, bare(now, want, nullptr))) p.lines.push_back(kUnder);
        // and what is on without a place covers only until the next load
        const auto lost = gone_later(now, want, by_hash.lists);
        if (no_way_to_cover(now, want, lost)) return no(kBareLater);
        // A skin tone, eyes or hair take no clothes away: when the game does not have the underwear ready, that is no reason to refuse them
        const auto ready = [&](const State& covered) { const KitList on = screen_lists(now); for (const Kit k : screen_lists(covered)) if (!holds(on, k.id) && covers(k.id) && !under_->loaded(k)) return false; return true; };
        if (State covered = want; cover_what_is_left(now, covered, lost)) {
            const bool with = by_hash.lists.find(swap::kWornRecord) || ready(covered);
            p.lines.push_back(with ? kUnderLater : kNoUnderLater);
            if (with) want = std::move(covered);
        }
        KitList carry = by_hash.lists.carry; // hats, glasses, headphones: only on the person
        bool other_version = false;
        for (Kit& k : carry) for (const Pick& o : op.picks) if (k.id == o.entry.kit && o.version && k.state != o.version) { k.state = o.version; other_version = true; }
        if (cleared || other_version || !same_look(want, lists_only)) {
            if (carry.empty() && same_look(want, now)) return nothing("This is already on.");
            p.request.carry = std::move(carry);
            p.by_hash = false;
            p.lines.insert(p.lines.end(), by_hash.lists.warnings.begin(), by_hash.lists.warnings.end());
            for (const auto& k : by_hash.lists.will_not_stay) add(p.lost, k.kit);
            exact(std::move(want));
            p.planned = p.mine;
        } else if (by_hash.lists.status == swap::Status::NothingToDo) return nothing(by_hash.lists.problem);
        else lists = &by_hash.lists;
        break;
    }
    case Kind::TakeOff: {
        if (p.mine.empty() || (!op.off.empty() && std::none_of(p.mine.begin(), p.mine.end(), [&](const Mine& m) { return holds(op.off, m.r.kit); })))
            return nothing(std::any_of(op.off.begin(), op.off.end(), [&](std::uint32_t k) { return is_worn(now, k); }) ? "Take this off in the items menu." : "Ace didn't put this on. Take it off in the wardrobe.");
        p.order.kind = hash::Order::Kind::TakeOff;
        p.order.off = op.off;
        p.order.earlier = kept;
        p.order.original = &p.base;
        by_hash = hash::make_plan(table_, index_, now, p.order);
        if (by_hash.lists.status == swap::Status::NothingToDo) return nothing("It is only part of a saved outfit. Put on other clothes in the wardrobe.");
        if (!by_hash.ready()) return no(by_hash.lists.problem.empty() ? "Not enough memory. Nothing was changed." : by_hash.lists.problem);
        if (State want = swap::after_plan(now, by_hash.lists); cover_up(want, bare(now, want, &p.mine))) { // there was nothing under it
            p.lines.push_back(kUnder);
            exact(std::move(want));
            break;
        } else if (cover_what_is_left(now, want, gone_later(now, want, by_hash.lists))) {
            p.lines.push_back(kUnderLater);
            for (const auto& k : by_hash.lists.will_not_stay) if (in_outfits(want, k.kit)) add(p.lost, k.kit);
            exact(std::move(want));
            break;
        }
        p.by_hash = true;
        lists = &by_hash.lists;
        break;
    }
    case Kind::Remove: {
        State want;
        if (std::string why = plan_remove(op, now, p, want); !why.empty()) return no(std::move(why));
        if (same_look(want, now) && p.request.take_off.empty()) return nothing("Nothing would change.");
        want.hair_rows = now.hair_rows;
        exact(std::move(want));
        break;
    }
    case Kind::Person: case Kind::OwnLook: case Kind::Piercings:
        p.request.kind = swap::Request::Kind::TakePiercingsOut; // a person and the own look: plan_look()
        break;
    case Kind::Undo: {
        const Step* s = history_->step(here.step);
        if (!s) return nothing("There is nothing to undo.");
        // Only what this step changed goes back. Places, haircut and active outfit it did not touch stay as they are now.
        State old = s->before.state, left = s->own_end();
        // The game took it out of this list while Ace was at work, nobody else: no change of the player's, and it comes back with the old look
        for (const Slip& x : slipped_) for (auto& r : left.records) if (const auto* n = now.find(r.slot); r.slot == x.outfit && n && !holds(n->kits, x.kit)) std::erase_if(r.kits, [&](Kit k) { return k.id == x.kit; });
        // What the load lost and a repair still tries to put back is not Undo's matter: the game may refuse it again, and Undo has to work all the same
        const Repair& repair = repair_[static_cast<int>(now.who)];
        const auto waits = [&](std::uint32_t slot, std::uint32_t k) { const auto* n = now.find(slot); return repair.want && holds(repair.of, k) && n && !holds(n->kits, k); };
        for (State* x : {&old, &left}) for (auto& r : x->records) std::erase_if(r.kits, [&](Kit k) { return waits(r.slot, k.id); });
        // A saved outfit that is gone since stays gone: the game has no list for it any more, or an empty one. When the look before was that
        // outfit, its clothes go on as the outfit worn
        const auto gone = [&](std::uint32_t slot) {
            if (slot == swap::kWornRecord || !swap::wardrobe_outfit(slot)) return false;
            const auto *a = old.find(slot), *n = now.find(slot);
            return (!a || !a->kits.empty()) && (!n || !n->readable || n->kits.empty());
        };
        // Or the player has saved another look in it since. That stays too
        const auto sorted = [](KitList l) { std::sort(l.begin(), l.end(), [](Kit a, Kit b) { return a.id != b.id ? a.id < b.id : a.state < b.state; }); return l; };
        const auto others_now = [&](std::uint32_t slot) {
            if (slot == swap::kWornRecord || !swap::wardrobe_outfit(slot)) return false;
            const auto *a = old.find(slot), *l = left.find(slot), *n = now.find(slot);
            return a && l && n && n->readable && !a->kits.empty() && sorted(a->kits) == sorted(l->kits) && sorted(n->kits) != sorted(a->kits);
        };
        bool as_worn = false;
        const bool is_gone = gone(old.active);
        if (old.active != left.active && (is_gone || others_now(old.active))) if (auto *worn = old.find(swap::kWornRecord), *a = old.find(old.active); worn && a) {
            worn->kits = a->kits;
            old.active = old.last = swap::kWornRecord;
            as_worn = true;
            p.lines.push_back(is_gone ? "The saved outfit from before is gone. Its clothes are on again, but not as a saved outfit."
                                      : "The saved outfit from before has been changed since, and stays like that. The clothes from before are on again, but not as a saved outfit.");
        }
        if (old.last != left.last && gone(old.last)) old.last = old.active;
        bool left_gone = false, left_off = false;
        for (const auto& r : s->before.state.records) if (const auto* l = left.find(r.slot); gone(r.slot) && l && print_of(l->kits) != print_of(r.kits)) {
            left_gone = true;
            for (State* x : {&old, &left}) std::erase_if(x->records, [&](const auto& y) { return y.slot == r.slot; });
        }
        if (left_gone) p.lines.push_back("A saved outfit is gone since. Ace can't bring it back.");
        // The step only put the same pieces in another order, and somebody has changed this outfit since: nothing of the step is left to take back there
        for (auto& r : old.records) if (const auto *l = left.find(r.slot), *n = now.find(r.slot); l && n && n->kits != l->kits && r.kits != l->kits && sorted(r.kits) == sorted(l->kits)) r.kits = l->kits;
        // Somebody else has taken these off since, and the game does not have them any more: they stay off, or Undo could never be done
        if (std::vector<std::uint32_t> away; true) {
            for (auto& r : old.records) if (const auto *l = left.find(r.slot), *n = now.find(r.slot); l && n && print_of(l->kits) != print_of(r.kits)) std::erase_if(r.kits, [&](Kit k) {
                if (!holds(l->kits, k.id) || holds(n->kits, k.id) || swap::is_core(now.who, k.id) || under_->loaded(k) || (can_bring(now.who, k.id) && !holds(op.leave, k.id))) return false;
                add(away, k.id);
                return true;
            });
            if (!away.empty()) p.lines.push_back("Ace couldn't load " + names(now.who, away) + ", so " + (away.size() == 1 ? "it stays off." : "they stay off."));
            for (const std::uint32_t k : away) if (!in_outfits(old, k)) for (std::size_t i = 0; i < old.places.size(); ++i) if (old.places[i] == k && now.places[i] != k) old.places[i] = now.places[i] == left.places[i] ? 0 : now.places[i];
            left_off = !away.empty();
        }
        // A piece Ace had made that was not made again, because the head, eyes or hair of the look before need the last places: undo_needs()
        if (std::vector<std::uint32_t> without; true) {
            // Nobody is left without eyes: eyes with another color are made again, or there is no Undo
            for (const auto& r : old.records) if (const auto* l = left.find(r.slot); l && print_of(l->kits) != print_of(r.kits)) for (const Kit k : r.kits)
                if (table_.is_made(k.id) && swap::is_core(now.who, k.id) && !holds_place(now, k.id) && !in_outfits(now, k.id) && !under_->loaded(k)) return no("Undo can't bring back the eyes with their color: Ace has to make them again first, and that needs a free storage place. Nothing was changed.");
            const State all = old;
            for (auto& r : old.records) if (const auto* l = left.find(r.slot); l && print_of(l->kits) != print_of(r.kits)) std::erase_if(r.kits, [&](Kit k) {
                if (!table_.is_made(k.id) || holds_place(now, k.id) || in_outfits(now, k.id) || under_->loaded(k)) return false;
                add(without, k.id);
                return true;
            });
            for (const std::uint32_t k : without) for (std::size_t i = 0; i < old.places.size(); ++i) if (old.places[i] == k) old.places[i] = now.places[i] == left.places[i] ? 0 : now.places[i];
            if (!without.empty()) {
                p.question = "No storage place is free for " + names(now.who, without) + ", so " + (without.size() == 1 ? "it stays off." : "they stay off.");
                if (cover_up(old, bare(all, old, nullptr))) p.lines.push_back(kUnder);
                left_off = true;
            }
        }
        // It counts which pieces are stored, not where: a made piece gets any free place when it is made again, and the others make way
        swap::lie_as_now(old, now); swap::lie_as_now(left, now);
        for (std::size_t i = 0; i < old.places.size(); ++i) if (const std::uint32_t k = old.places[i]; k && k != left.places[i] && !worn_place(static_cast<int>(i)) && !holds_place(now, k)) { // stored before and after this step, and not now
            const auto l = std::find(left.places.begin(), left.places.end(), k);
            if (l == left.places.end() || worn_place(static_cast<int>(l - left.places.begin()))) continue;
            *l = 0;
            old.places[i] = now.places[i] == left.places[i] ? 0 : now.places[i];
        }
        for (std::size_t i = 0; i < old.places.size(); ++i) if (old.places[i] == left.places[i]) old.places[i] = left.places[i] = now.places[i];
        // Eyes with another color that come off here: the maker had stored them before the step. The pair they were made from needs a place now, and gets theirs
        for (std::size_t i = 0; i < old.places.size(); ++i) if (const std::uint32_t k = now.places[i]; k && k == old.places[i] && k == left.places[i] && !worn_place(static_cast<int>(i)) && table_.is_made(k) && swap::is_core(now.who, k)
            && !in_outfits(old, k) && in_outfits(left, k) && !other_needs(now.who, k) && !holds(now.other_uses, k) && !holds(now.carried, k)) old.places[i] = 0;
        // A piece of this step that the other character wears too, without a place of its own: this one may be all that keeps it there. It
        // stays, as with Take off, when what was here before finds another place. Else the sentence after the save names the loss
        for (const int o : kOrder) {
            const auto i = static_cast<std::size_t>(o);
            const std::uint32_t k = now.places[i], q = old.places[i];
            const bool other = k && other_needs(now.who, k);
            // Or the head, eyes or hair of the look before, that had lost their place when the step was made. The step gave them one again
            const bool core = k && swap::is_core(now.who, k) && in_outfits(old, k) && holds(s->doubt, k);
            if (!k || k == q || k != left.places[i] || holds_place(old, k) || (!other && !core)) continue;
            if (q && !holds_place(now, q)) {
                std::size_t to = old.places.size();
                for (const int f : kOrder) if (const auto n = static_cast<std::size_t>(f); to == old.places.size() && !old.places[n] && !now.places[n]) to = n;
                if (to == old.places.size() || !(under_->loaded(Kit{q}) || can_bring(now.who, q))) continue;
                old.places[to] = q;
            }
            old.places[i] = left.places[i] = k;
            if (other) p.lines.push_back("The storage place of " + name(now.who, k) + " stays in use: " + name_of(now.who == Who::Lucia ? Who::Jason : Who::Lucia) + " wears it too.");
        }
        // A step that only freed places. No outfit needs these, so the planner would put them back where they were or not at all
        if (const auto freed = only_freed(*s); !freed.empty()) {
            std::vector<std::uint32_t> none;
            for (const std::uint32_t k : freed) {
                const auto was = std::find(old.places.begin(), old.places.end(), k);
                if (was == old.places.end() || holds(op.leave, k) || holds_place(now, k) || !now.places[static_cast<std::size_t>(was - old.places.begin())]) continue;
                for (std::size_t i = 0; i < old.places.size(); ++i) if (old.places[i] == k) old.places[i] = left.places[i] = now.places[i];
                const auto to = std::find_if(std::begin(kOrder), std::end(kOrder), [&](int i) { return !old.places[static_cast<std::size_t>(i)] && !now.places[static_cast<std::size_t>(i)]; });
                if (to != std::end(kOrder)) old.places[static_cast<std::size_t>(*to)] = k; else none.push_back(k);
            }
            if (!none.empty()) p.lines.push_back("No storage place is free for " + names(now.who, none) + ", so Undo leaves " + (none.size() == 1 ? "it" : "them") + " out.");
        }
        if (int n = 0; !op.leave.empty()) {
            for (std::size_t i = 0; i < old.places.size(); ++i) if (old.places[i] != now.places[i] && holds(op.leave, old.places[i])) old.places[i] = now.places[i] == left.places[i] ? 0 : now.places[i], ++n;
            if (n) p.lines.push_back(n == 1 ? "One stored piece could not go back into its place. No outfit uses it." : std::to_string(n) + " stored pieces could not go back into their places. No outfit uses them.");
        }
        // The hat, glasses or headphones: the ones from before are put on again. But when the player has taken others since, those stay
        bool other_hat = false;
        for (const std::size_t i : {0, 1, 22}) other_hat = other_hat || now.places[i] != s->own_end().places[i];
        // put on again after a load: the lists were the same before, only the person was not
        for (const Kit k : s->after.body) if (under_->worn_place(k.id) >= 0 && is_worn(now, k.id) && is_worn(s->before.state, k.id)) {
            if (!holds(s->before.body, k.id)) p.request.take_off.push_back(k.id);
            for (const Kit b : s->before.body) if (b.id == k.id && b.state != k.state) p.request.carry.push_back(b); // the same one in another version
        }
        // Taken off the person only, and the game still has it: it goes on again, unless another one is on now
        if (KitList body; live_.read_body(body)) for (const Kit k : s->before.body) if (!holds(s->after.body, k.id) && !holds(body, k.id) && !in_outfits(s->before.state, k.id) && !holds(p.request.carry, k.id)) {
            const int at = under_->worn_place(k.id);
            const bool menu = is_worn(s->before.state, k.id) && is_worn(now, k.id);
            if ((menu || (at >= 0 && !is_worn(s->before.state, k.id))) && std::none_of(body.begin(), body.end(), [&](Kit x) { return at >= 0 && under_->worn_place(x.id) == at; })) p.request.carry.push_back(k);
        }
        // The game had not taken it into the items menu when the step was done, or never does: no list says it is on, only the person shows it
        if (KitList body; live_.read_body(body)) for (const Kit k : s->after.body) if (const int at = under_->worn_place(k.id); at >= 0 && holds(body, k.id) && !holds(s->before.body, k.id) && !is_worn(s->before.state, k.id) && !is_worn(s->own_end(), k.id)) {
            add(p.request.take_off, k.id);
            for (const Kit b : s->before.body) if (under_->worn_place(b.id) == at && !holds(p.request.carry, b.id)) p.request.carry.push_back(b); // what it took the place of
        }
        // What the hat pushed out of there was no hat: it gets a place of Ace's. Ace never writes these three
        for (const std::size_t i : {0, 1, 22}) if (const std::uint32_t k = old.places[i]; k && k != left.places[i] && under_->worn_place(k) < 0 && in_outfits(old, k)) old.places[i] = 0;
        for (const std::uint32_t k : now.places) if (k && (!holds_place(s->before.state, k) || !holds_place(s->own_end(), k) || other_needs(now.who, k) || (hash::place_need(index_, table_, now.who, k) != hash::Need::No && !can_bring(now.who, k)))) p.request.fixed.push_back(k);
        // Small pieces Ace has stored. The player can have saved them in an outfit since, and then they keep their place, but not when the look that
        // comes back would have no head, eyes or hair after a load. All of it is asked before
        if (!op.keep_all) for (const std::uint32_t k : now.places) if (k && !swap::is_core(now.who, k) && !table_.is_made(k) && by_ace(now.who, k) && !other_needs(now.who, k) && can_bring(now.who, k)) p.request.gives_way.push_back(k);
        // Every piece that was stored before this step has to be stored after Undo too. The game can have emptied or taken its place since
        for (const auto& r : old.records) {
            const swap::Record* l = left.find(r.slot);
            for (const Kit k : r.kits) if (!holds_place(old, k.id) && under_->worn_place(k.id) < 0 && ((l && l->kits != r.kits) || r.slot == swap::kBaseLook || is_worn(s->before.state, k.id)) && hash::place_need(index_, table_, now.who, k.id) != hash::Need::No) {
                // The head, eyes or hair had lost their place already when the step was made: they get one again
                const bool had = holds_place(s->before.state, k.id), again = !had && swap::is_core(now.who, k.id) && holds(s->doubt, k.id) && !holds_place(now, k.id);
                if (!had && !again) continue;
                if (!in_outfits(now, k.id) || under_->loaded(k) || can_bring(now.who, k.id)) add(p.request.store_too, k.id); // which place, and who has none when they are short: swap::undo()
                else if (had) add(p.lost, k.id);
            }
        }
        for (const std::size_t i : {0, 1, 22}) if (old.places[i] != left.places[i] && left.places[i] != now.places[i]) old.places[i] = left.places[i] = now.places[i];
        const auto rows = [](std::vector<std::uint32_t> v) { std::sort(v.begin(), v.end()); return v; };
        if (rows(old.hair_rows) == rows(left.hair_rows)) old.hair_rows = now.hair_rows;
        bool other_look = false; // something has changed since, whether Undo takes that back or not
        // The player has saved the look of this step as an outfit, and wears that one. It stays as he saved it, and its clothes stay on: he has chosen
        // them. But with a head, eyes or hair of the step in it there would be two after Undo: then the same outfit goes on as the outfit worn, with
        // the step taken back in it
        if (const auto *n = now.find(now.active), *o = shown_outfit(old), *l = shown_outfit(left); old.active == left.active && !as_worn && now.active != left.active && now.active != swap::kWornRecord && swap::wardrobe_outfit(now.active)
            && !(danger_.on && danger_.who == now.who) && n && n->readable && o && l) {
            const auto came = [&](Kit k) { return holds(l->kits, k.id) && !holds(o->kits, k.id); };
            const auto* worn_now = now.find(swap::kWornRecord);
            auto *worn = old.find(swap::kWornRecord), *worn_left = left.find(swap::kWornRecord);
            if (std::vector<std::uint32_t> on; std::none_of(n->kits.begin(), n->kits.end(), [&](Kit k) { return came(k) && swap::is_core(now.who, k.id); })) {
                for (const Kit k : n->kits) if (came(k)) add(on, k.id);
                if (!on.empty()) p.lines.push_back("The saved outfit you wear has " + names(now.who, on) + " too, so " + (on.size() == 1 ? "it stays on." : "they stay on."));
            } else if (worn_now && worn_now->readable && worn && worn_left) {
                KitList kits = n->kits;
                std::erase_if(kits, came);
                for (const Kit k : o->kits) if (!holds(l->kits, k.id) && !holds(kits, k.id)) kits.push_back(k);
                worn->kits = std::move(kits);
                worn_left->kits = worn_now->kits;
                old.active = old.last = swap::kWornRecord;
                left.active = now.active; left.last = now.last;
                as_worn = other_look = true;
                p.lines.push_back("Your saved outfit stays as it is. The look from before is on again, but not as a saved outfit.");
            }
        }
        const State& is = danger_.on && danger_.who == now.who ? s->after.state : now; // a half look is never what the step left: no question about that
        if (old.active == left.active && !as_worn) { other_look = now.active != left.active; old.active = left.active = now.active; }
        else if (is.active != left.active) if (const auto *n = shown_outfit(is), *o = shown_outfit(old), *l = shown_outfit(left); n && o && l) // the player wears another outfit now
            for (const Kit k : n->kits) if (!holds(o->kits, k.id) && !holds(l->kits, k.id)) add(p.off_too, k.id);
        if (old.last == left.last && !as_worn) old.last = left.last = now.last;
        // the game's own copy of the look, made anew since: nobody has changed anything
        if (const auto* base = now.find(swap::kBaseLook)) for (auto& r : left.records) if (const auto looks = swap::look_records(now); r.slot != swap::kBaseLook && std::find(looks.begin(), looks.end(), r.slot) != looks.end())
            if (const auto* n = now.find(r.slot); n && n->kits.size() == base->kits.size() && std::all_of(n->kits.begin(), n->kits.end(), [&](Kit k) { return holds(base->kits, k.id); })) {
                if (auto* o = old.find(r.slot); o && print_of(o->kits) == print_of(r.kits)) o->kits = n->kits;
                r.kits = n->kits;
            }
        // Seen in the real game: the game leaves out of that copy what another piece of the same layer hides, and the base look keeps both. That is no
        // question either. What Undo does with the lists stays the same
        const auto *base_now = now.find(swap::kBaseLook), *base_left = std::as_const(left).find(swap::kBaseLook);
        const auto looks_now = swap::look_records(now);
        const auto made_anew = [&](const swap::Record& n) {
            const auto hidden = [&](Kit k) { const hash::Layer l = table_.layer(k.id); return l.id && !l.many && std::any_of(n.kits.begin(), n.kits.end(), [&](Kit x) { return table_.layer(x.id).id == l.id; }); };
            return base_now && base_left && n.slot != swap::kBaseLook && std::find(looks_now.begin(), looks_now.end(), n.slot) != looks_now.end()
                && std::all_of(n.kits.begin(), n.kits.end(), [&](Kit k) { return holds(base_now->kits, k.id); })
                && std::all_of(base_now->kits.begin(), base_now->kits.end(), [&](Kit k) { return holds(n.kits, k.id) || hidden(k); });
        };
        const auto stayed = [&](Kit k) { return holds(base_now->kits, k.id) == holds(base_left->kits, k.id); }; // in the base look, or not in it, as after this step
        bool somebody = !p.off_too.empty();
        for (const auto& r : left.records) if (const auto *o = old.find(r.slot), *n = is.find(r.slot); o && n && o->kits != r.kits) {
            if (const auto* x = now.find(r.slot); print_of(x->kits) != print_of(r.kits)) other_look = true;
            const bool by_game = made_anew(*n);
            for (const Kit k : n->kits) if (!holds(r.kits, k.id) && !holds(o->kits, k.id)) { add(p.off_too, k.id); somebody = somebody || !by_game || !stayed(k); }
            for (const Kit k : r.kits) if (!holds(n->kits, k.id) && holds(o->kits, k.id)) { add(p.back_too, k.id); somebody = somebody || !by_game || !stayed(k); }
        }
        p.changed = somebody;
        // other clothes in an outfit this step did not touch: they stay in it, so they stay on the person too
        bool other_clothes = false;
        for (const auto& r : s->own_end().records) if (const auto* n = now.find(r.slot); n && (r.slot == swap::kBaseLook || r.slot == swap::kWornRecord || r.slot == now.active))
            other_clothes = other_clothes || r.kits.size() != n->kits.size() || std::any_of(n->kits.begin(), n->kits.end(), [&](Kit k) { return !holds(r.kits, k.id); });
        if (p.off_too.empty() && p.back_too.empty() && !left_off && !other_look && !other_hat && !other_clothes) p.body = s->before.body; // else it wore something else then
        if (p.body) std::erase_if(*p.body, [&](Kit k) { return waits(swap::kBaseLook, k.id); });
        // Ace puts no child's piece on, not even one it took off itself
        bool left_out = false;
        for (auto& r : old.records) left_out = std::erase_if(r.kits, [&](Kit k) { return table_.is_child(k.id) && !in_outfits(now, k.id); }) || left_out;
        for (std::size_t i = 0; i < old.places.size(); ++i) if (old.places[i] != now.places[i] && table_.is_child(old.places[i])) old.places[i] = now.places[i];
        if (left_out) { p.body.reset(); p.lines.push_back("One piece is left out: Ace never puts on a child's piece."); }
        p.before = std::move(old); p.after = std::move(left);
        p.has_before = p.has_after = true;
        p.request.kind = swap::Request::Kind::Undo;
        p.planned = s->mine_before;
        break;
    }
    case Kind::Change: {
        Planned want;
        try { want = op.planner(now, kept); } catch (...) { return no("Something went wrong. Nothing was changed."); }
        if (!want.ok) return no(want.problem.empty() ? "This can't go on. Nothing was changed." : want.problem);
        if (want.after.who != now.who || want.after.records.size() != now.records.size()) return no("This is for the other character. Nothing was changed.");
        const auto was_on = [&](std::uint32_t k) { return std::any_of(now.records.begin(), now.records.end(), [&](const auto& r) { return holds(r.kits, k); }); };
        const auto shown_now = [&](std::uint32_t k) { const auto* r = shown_outfit(now); return (r && holds(r->kits, k)) || std::any_of(now.records.begin(), now.records.end(), [&](const auto& x) { return !swap::wardrobe_outfit(x.slot) && x.slot != swap::kWornRecord && holds(x.kits, k); }); };
        const auto will_be = [&](std::uint32_t k) { return std::any_of(want.after.records.begin(), want.after.records.end(), [&](const auto& r) { return holds(r.kits, k); }); };
        const auto never = [&](std::uint32_t k) -> std::string { // why not, or nothing
            if (const auto e = table_.is_child(k) ? hash::Error::ChildPiece : table_.is_bare(now.who, k) ? hash::Error::BareBody : hash::Error::None; e != hash::Error::None) return hash::sentence(table_, now.who, e, k);
            return under_->pieces.off_limits(k) && !was_on(k) ? std::string(Pieces::kOffLimits) : std::string();
        };
        for (const auto& r : want.after.records) for (const Kit k : r.kits) if (!was_on(k.id)) if (const std::string why = never(k.id); !why.empty()) return no(why);
        for (std::size_t i = 0; i < now.places.size(); ++i) { // the last look at the places: whoever planned this
            const std::uint32_t a = now.places[i], b = want.after.places[i];
            if (a == b) continue;
            if (worn_place(static_cast<int>(i)) || (a && (was_on(a) && will_be(a))) || (a && (holds(now.other_uses, a) || holds(now.carried, a)))) return no("This would take a storage place something else needs. Nothing was changed.");
            if (b) if (const std::string why = never(b); !why.empty()) return no(why);
        }
        for (const Kit k : want.carry) {
            if (under_->worn_place(k.id) < 0 && !is_worn(now, k.id)) return no("This can't go on. Nothing was changed.");
            if (const std::string why = never(k.id); !why.empty()) return no(why);
            add(p.request.carry, k);
        }
        // And when whoever planned this gave them an outfit and a place: the game keeps them itself
        for (auto& r : want.after.records) std::erase_if(r.kits, [&](Kit k) {
            if (const auto* had = now.find(r.slot); shown_now(k.id) || (had && holds(had->kits, k.id)) || (under_->worn_place(k.id) < 0 && !is_worn(now, k.id))) return false; // in another saved outfit it is not on
            if (!holds(p.request.carry, k.id)) p.request.carry.push_back(k);
            return true;
        });
        for (std::size_t i = 0; i < now.places.size(); ++i) if (const std::uint32_t b = want.after.places[i]; b != now.places[i] && holds(p.request.carry, b)) want.after.places[i] = now.places[i];
        std::erase_if(want.will_not_stay, [&](std::uint32_t k) { return holds(p.request.carry, k); });
        std::erase_if(want.kept, [&](const auto& r) { return holds(p.request.carry, r.kit); });
        for (const std::uint32_t k : not_shown_) if (!shown_now(k)) { // tried, and the game did not show it: it stays out. A saved outfit that has it keeps it
            for (auto& r : want.after.records) if (const auto* had = now.find(r.slot); !had || !holds(had->kits, k)) std::erase_if(r.kits, [&](Kit x) { return x.id == k; });
            for (std::size_t i = 0; i < now.places.size(); ++i) if (want.after.places[i] == k && now.places[i] != k) want.after.places[i] = 0;
            std::erase_if(want.load, [&](Kit x) { return x.id == k; });
            std::erase(want.will_not_stay, k);
            std::erase_if(want.kept, [&](const auto& r) { return r.kit == k; });
        }
        (void)without_came_back(want.after);
        if (cover_up(want.after, bare(now, want.after, nullptr))) want.lines.push_back(kUnder);
        swap::Plan then; // what of it stays, in the words of a plan
        for (const std::uint32_t k : want.will_not_stay) then.will_not_stay.push_back({k, swap::Role::None, {}});
        then.carry = p.request.carry;
        const auto lost = gone_later(now, want.after, then);
        if (no_way_to_cover(now, want.after, lost)) return no(kBareLater);
        if (cover_what_is_left(now, want.after, lost)) want.lines.push_back(kUnderLater);
        if (p.request.carry.empty() && same_look(want.after, now)) return nothing("It is like that already.");
        want.after.hair_rows = now.hair_rows;
        p.lines = std::move(want.lines);
        p.lost = std::move(want.will_not_stay);
        for (const Kit k : want.load) add(p.load, k);
        for (const auto& r : want.kept) {
            Mine m{r, 0, table_.verdict(now.who, r.part, r.kit) == hash::Verdict::Unknown, false};
            for (const Mine& o : p.mine) if (o.r.kit == r.kit) m = {r, 0, o.anyway, o.custom};
            p.planned.push_back(m);
        }
        // a planner that says nothing about Ace's other pieces (the sliders) does not make Ace forget them
        for (const Mine& o : p.mine) if (will_be(o.r.kit) && std::none_of(p.planned.begin(), p.planned.end(), [&](const Mine& m) { return m.r.kit == o.r.kit; })) p.planned.push_back(o);
        exact(std::move(want.after));
        break;
    }
    }

    if (!p.by_hash) {
        const bool look = op.kind == Kind::Person || op.kind == Kind::OwnLook;
        if (bool covered = false, later = false; look) { by_swap = plan_look(now, op, p.request, covered, later); if (covered) p.lines.push_back(kUnder); if (later) p.lines.push_back(kUnderLater); }
        else for (const auto& c : hash::for_swap(table_, kept)) p.request.custom.push_back(c);
        p.request.before = p.has_before ? &p.before : nullptr;
        p.request.after = p.has_after ? &p.after : nullptr;
        if (!look) by_swap = swap::make_plan(now, p.request);
        if (op.kind == Kind::Piercings && !not_shown_.empty() && by_swap.status == swap::Status::Ready) // what should cover is in the lists and not on the person: underwear goes on with this too
            if (State want = swap::after_plan(now, by_swap); cover_up(want, bare(now, want, nullptr))) {
                p.lines.push_back(kUnder);
                exact(std::move(want));
                p.request.before = &p.before; p.request.after = &p.after;
                by_swap = swap::make_plan(now, p.request);
            }
        p.request.before = p.request.after = nullptr;           // p may move: launch() sets them again
        if (by_swap.status == swap::Status::NothingToDo) return nothing(op.kind == Kind::Piercings ? "There are no piercings to take out." : op.kind == Kind::Undo ? (p.undone = true, "The look from before is on already.") : op.kind == Kind::OwnLook ? std::string("This is ") + name_of(now.who) + "'s own look already." : "This look is already on.");
        if (by_swap.status == swap::Status::NotEnoughRoom) return no(no_room(now, by_swap));
        if (by_swap.status != swap::Status::Ready) return no(by_swap.problem.empty() ? "This can't be done. Nothing was changed." : by_swap.problem);
        const auto looks = swap::look_records(now);
        if (op.kind == Kind::Piercings && std::any_of(by_swap.records.begin(), by_swap.records.end(), [&](const auto& r) { return r.slot != swap::kWornRecord && std::find(looks.begin(), looks.end(), r.slot) == looks.end(); })) p.lines.push_back("They are out of your saved outfits too. Undo brings them back.");
        lists = &by_swap;
    }
    if (op.kind != Kind::Undo && op.kind != Kind::TakeOff && op.kind != Kind::Remove) if (std::string why = two_of_a_kind(now, swap::after_plan(now, *lists), op); !why.empty()) return no(std::move(why));
    p.order.original = nullptr;
    for (const auto& k : lists->will_not_stay) if (op.kind != Kind::Undo || !needs_no_place(now.who, k.kit)) add(p.lost, k.kit);
    if (op.kind != Kind::Undo) for (const Kit k : lists->carry) add(p.again, k.id);
    for (const auto& s : lists->store) if (!s.was && !holds_place(now, s.kit)) ++p.needed;
    // The game leaves out without a word what it has not loaded. For a person, swap::Job itself finds the new pieces, and
    // knows which small ones it can do without.
    const bool person = op.kind == Kind::Person || op.kind == Kind::OwnLook;
    for (const auto& r : lists->records) {
        for (const Kit k : r.before) add(p.load, k);
        if (!person) for (const Kit k : r.after) add(p.load, k);
        // swap::Job only asks people of its own list. What none of them has is looked for by the item list
        else if (op.code) for (const Kit k : r.after) if (!holds(r.before, k.id) && !table_.is_own(op.who, k.id) && swap::people_with_kit(op.who, k.id).empty()) add(p.load, k);
    }
    if (op.kind != Kind::Undo && !person) for (const Kit k : lists->carry) add(p.load, k);
    const State after = swap::after_plan(now, *lists);
    if (person && op.who == Who::Lucia) { // plan_look() brings the natural toenails. When the game does not have them ready, the player has to know
        const auto bare_feet = [&](const State& s) { const auto l = swap::look_records(s); return std::any_of(l.begin(), l.end(), [&](std::uint32_t slot) { const KitList& k = s.find(slot)->kits; return std::none_of(k.begin(), k.end(), [&](Kit x) { return table_.layer(x.id).id == kToes; }); }); };
        if (bare_feet(after) && !bare_feet(now)) p.lines.push_back("Her toe polish comes off, and the game does not have her natural toenails ready. If her feet look wrong, put on toenails from the list.");
    }
    // what comes back and had a place, and none is free for it now
    // On now and after Undo too, but its place goes: this step had given it one. Exactly as before, only that has to be said before
    if (op.kind == Kind::Undo) for (const auto& r : after.records) for (const Kit k : r.kits) if (holds_place(now, k.id) && !holds_place(after, k.id) && in_outfits(now, k.id) && under_->worn_place(k.id) < 0 && !needs_no_place(now.who, k.id)) add(p.lost, k.id); // the same rule as after the save: a load can have shown that it needs none
    if (op.kind != Kind::Undo && here.has_base) for (const auto& r : after.records) for (const Kit k : r.kits) if (!holds_place(after, k.id) && holds_place(here.base, k.id) && !in_outfits(now, k.id) && under_->worn_place(k.id) < 0 && !needs_no_place(now.who, k.id)) add(p.lost, k.id);
    if (op.kind != Kind::Undo) for (const std::uint32_t k : pushed_out(now, after, lists->carry)) {
        const int i = static_cast<int>(std::find(now.places.begin(), now.places.end(), k) - now.places.begin());
        const auto it = [&](const char* hat, const char* glasses, const char* phones) { return std::string(i == 0 ? hat : i == 1 ? glasses : phones); };
        if (const hash::Layer l = table_.layer(k); swap::is_core(now.who, k) || hash::must_stay({l.part, k, l.id})) return no(name(now.who, k) + " is stored where the game keeps " + it("hats", "glasses", "headphones") + ", and the look needs it. " + it("With a hat", "With glasses", "With headphones") + " on it would be gone after the next load. Nothing was changed.");
        const auto n = std::count_if(after.records.begin(), after.records.end(), [&](const auto& r) { return holds(r.kits, k); });
        p.question += (p.question.empty() ? "" : " ") + it("This hat takes", "These glasses take", "These headphones take") + " the storage place of " + name(now.who, k) + ". That will be gone from " + (n == 1 ? "1 outfit" : std::to_string(n) + " outfits") + " after the next load.";
    }
    if (person && !op.may_be_nothing) if (p.own_off = own_that_go(now, after, p.mine), std::erase_if(p.own_off, [&](std::uint32_t k) { return holds(op.later, k); }); !p.own_off.empty()) // "Put back her own look" says itself that all of it goes
        p.question += std::string(p.question.empty() ? "" : " ") + "This also takes off " + names(now.who, p.own_off) + ". Undo brings " + (p.own_off.size() == 1 ? "it" : "them") + " back.";
    if (op.kind == Kind::Undo) p.wish = lists->carry;
    else for (const Kit k : lists->carry) if (const int i = under_->worn_place(k.id); i >= 0) if (const std::uint32_t old = now.places[static_cast<std::size_t>(i)]; old && old != k.id) add(p.wish, Kit{old});
    if (!person) for (const auto& s : lists->store) if (std::none_of(p.load.begin(), p.load.end(), [&](Kit k) { return k.id == s.kit; })) p.load.push_back({s.kit});
    for (const auto& s : lists->store) if (s.was) { add(p.losing, s.was); if (!std::any_of(p.load.begin(), p.load.end(), [&](Kit k) { return k.id == s.was; })) p.load.push_back({s.was}); }
    // Places that are free afterwards, also those of made pieces that nobody uses then: maker/ empties them
    for (std::size_t i = 0; i < after.places.size(); ++i) if (const std::uint32_t k = after.places[i]; !worn_place(static_cast<int>(i))) p.free_after += !k || (table_.is_made(k) && !in_outfits(after, k) && !other_needs(now.who, k) && !holds(wanted_back(now.who), k));
    for (const std::uint32_t k : p.lost) if (only_kept(after, {k})) p.kept_only.push_back(k);
    p.can = Is::Ready;
    return p;
}

} // namespace ace::actions
