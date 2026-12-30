// "Match body to head": the skin tone of a head, and the same body in that tone. The rule is also in catalog/evidence/skin/choose.py,
// where it is tested on people it has not seen.
#include "ops.hpp"
#include "ace/actions/skin.hpp"
#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <optional>
#include <tuple>

namespace ace::actions {
namespace skin {
namespace {
struct BodyRow { std::uint32_t kit; std::uint8_t lower, jason, shape, relief, build, tone, set; std::uint16_t worn; };
struct HeadRow { std::uint32_t kit; std::uint8_t tone, own; };
constexpr std::uint8_t kOwnSet = 3; // the skin pictures only Lucia or Jason has. The other sets of a tone count 0, 1, 2, 4, ...
#include "skin_data.inc"
template <class Row, std::size_t N> const Row* find(const Row (&all)[N], std::uint32_t kit)
{
    const Row* r = std::lower_bound(std::begin(all), std::end(all), kit, [](const Row& a, std::uint32_t k) { return a.kit < k; });
    return r != std::end(all) && r->kit == kit ? r : nullptr;
}
} // namespace

Head head(std::uint32_t kit) { const HeadRow* r = find(kHeads, kit); return r ? Head{r->tone, r->own != 0} : Head{}; }
Body body(std::uint32_t kit) { const BodyRow* r = find(kBodies, kit); return r ? Body{true, r->lower != 0, r->jason != 0, r->shape, r->tone, r->set} : Body{}; }

Choice in_tone(Halves now, int tone, bool own, const std::function<bool(std::uint32_t)>& usable)
{
    using Cost = std::array<int, 6>; // the smallest is the best
    struct Best { Cost cost{}; std::uint32_t kit = 0; };
    const std::uint32_t kits[] = {now.upper, now.lower};
    const BodyRow* is[2]{};
    bool matches = true;
    for (const int i : {0, 1}) if (kits[i]) {
        is[i] = find(kBodies, kits[i]);
        if (!is[i] || !is[i]->tone || is[i]->lower != i) return {};
        matches = matches && is[i]->tone == tone;
    }
    if (!tone || (!is[0] && !is[1])) return {};
    if (matches) return {Fit::Already, now};
    const auto cost = [&](const BodyRow& x, const BodyRow& from) {
        const bool same = x.relief == from.relief;
        return Cost{!same, x.build != from.build, !(own && same && x.set == kOwnSet), same && x.set != from.set, x.set, -static_cast<int>(x.worn)};
    };
    std::map<int, Best> best[2]; // for each set of skin pictures
    for (const int i : {0, 1}) {
        if (!is[i]) { best[i][-1] = {}; continue; }
        for (const BodyRow& x : kBodies) {
            if (is[i]->tone == tone ? &x != is[i] : x.tone != tone || x.lower != is[i]->lower || x.jason != is[i]->jason || x.shape != is[i]->shape) continue;
            const Best b{cost(x, *is[i]), x.kit};
            const auto at = best[i].find(x.set);
            if ((at == best[i].end() || std::tie(b.cost, b.kit) < std::tie(at->second.cost, at->second.kit)) && usable(x.kit)) best[i][x.set] = b;
        }
    }
    std::optional<std::tuple<bool, Cost, std::uint32_t, std::uint32_t>> first;
    for (const auto& [a, u] : best[0]) for (const auto& [b, l] : best[1]) { // people wear both halves from one set: a pair from two comes last
        Cost sum = u.cost;
        for (std::size_t k = 0; k < sum.size(); ++k) sum[k] += l.cost[k];
        const std::tuple one{a >= 0 && b >= 0 && a != b, sum, u.kit, l.kit};
        if (!first || one < *first) first = one;
    }
    if (!first) return {};
    const Halves to{std::get<2>(*first), std::get<3>(*first)};
    const bool relief = (is[0] && find(kBodies, to.upper)->relief != is[0]->relief) || (is[1] && find(kBodies, to.lower)->relief != is[1]->relief);
    return {relief ? Fit::Relief : Fit::Same, to};
}
std::vector<int> near_tones(int tone)
{
    std::vector<int> l;
    for (const auto& n : kNear) for (const int k : {0, 1}) if (n[k] == tone) l.push_back(n[1 - k]);
    return l;
}
Choice choose(Halves now, Head head, const std::function<bool(std::uint32_t)>& usable)
{
    if (const Choice c = in_tone(now, head.tone, head.own, usable); c.fit != Fit::None) return c;
    for (const int t : near_tones(head.tone)) if (const Choice c = in_tone(now, t, false, usable); c.fit != Fit::None) return {Fit::Near, c.kits};
    return {};
}
std::vector<Halves> pairs(const std::vector<std::uint32_t>& upper, const std::vector<std::uint32_t>& lower)
{
    std::vector<std::tuple<bool, int, std::uint32_t, std::uint32_t>> l; // halves with the same muscles belong together, then what people wear most
    for (const std::uint32_t u : upper) for (const std::uint32_t d : lower)
        if (const BodyRow *a = find(kBodies, u), *b = find(kBodies, d); a && b) l.emplace_back(a->build != b->build, -(a->worn + b->worn), u, d);
    std::sort(l.begin(), l.end());
    std::vector<Halves> r;
    for (const auto& x : l) r.push_back({std::get<2>(x), std::get<3>(x)});
    return r;
}
} // namespace skin

namespace {
constexpr std::uint32_t kHeadLayer = 0x378ad10c, kBodyLayers[] = {0x3817131d, 0x44925bfd}; // upper, lower
constexpr const char* kNothing = " Nothing was changed.";
}

// What the button would do with this look
SkinMatch Session::skin_match(const State& now) const
{
    SkinMatch m;
    const auto no = [&](SkinMatch::Is is, std::string why) { m.is = is; m.says = std::move(why); m.kits.clear(); return m; };
    const auto halves = [&](const State& s, std::vector<std::uint32_t> (&on)[2], std::vector<std::uint32_t>* heads) {
        for (const Kit k : screen_lists(s)) {
            const std::uint32_t layer = table_.layer(k.id).id;
            const skin::Body b = skin::body(k.id);
            if (heads && (layer == kHeadLayer || swap::role_of(s.who, k.id) == swap::Role::Head)) add(*heads, k.id);
            for (const int i : {0, 1}) if (layer == kBodyLayers[i] || (b.known && b.lower == (i == 1))) add(on[i], k.id);
        }
    };
    std::vector<std::uint32_t> heads, on[2], base[2];
    halves(now, on, &heads);
    // A few people have two heads or two bodies in Ace's list. Two heads of one skin are as good as one
    if (heads.empty()) return no(SkinMatch::Is::Unknown, "Ace can't tell which head is on.");
    skin::Head head = skin::head(heads[0]);
    for (const std::uint32_t k : heads) {
        const skin::Head h = skin::head(k);
        if (!h.tone) return no(SkinMatch::Is::Unknown, "Ace doesn't know which skin belongs to this head.");
        if (h.tone != head.tone) return no(SkinMatch::Is::Unknown, "Two heads are on, and each has another skin.");
        head.own = head.own && h.own;
    }
    if (on[0].empty() || on[1].empty()) return no(SkinMatch::Is::Unknown, "Ace can't tell which body is on.");
    std::vector<std::uint32_t> from[2]; // of two pieces the one with a known skin is enough
    for (const int i : {0, 1}) {
        for (const std::uint32_t k : on[i]) if (skin::body(k).tone) from[i].push_back(k);
        if (from[i].empty()) return no(SkinMatch::Is::Unknown, "Ace doesn't know the skin of this body.");
    }
    const bool two = on[0].size() > 1 || on[1].size() > 1;
    const Here& here = here_[static_cast<int>(now.who)];
    if (here.has_base) halves(here.base, base, nullptr);
    const auto usable = [&](std::uint32_t k) { return !table_.is_child(k) && !table_.is_bare(now.who, k) && (can_bring(now.who, k) || live_.loaded({k})); };
    // A body Ace has colored before: start again from the one it was made of, so that many heads in a row never change its muscles, and the own body comes back
    const auto before = [&](skin::Halves worn) {
        skin::Halves r = worn;
        const skin::Body is[] = {skin::body(worn.upper), skin::body(worn.lower)};
        std::vector<std::uint32_t> old[2];
        for (const int i : {0, 1}) for (const std::uint32_t k : base[i]) if (const skin::Body b = skin::body(k); b.tone && b.shape == is[i].shape) old[i].push_back(k);
        std::vector<skin::Halves> l = skin::pairs(old[0], old[1]);
        for (const int i : {0, 1}) for (const std::uint32_t k : old[i]) if (old[1 - i].empty()) l.push_back(i ? skin::Halves{0, k} : skin::Halves{k, 0});
        for (auto x = l.rbegin(); x != l.rend(); ++x) { // the first one has the last word
            if (x->upper && skin::in_tone(*x, is[0].tone, false, usable).kits.upper == worn.upper) r.upper = x->upper;
            if (x->lower && skin::in_tone(*x, is[1].tone, false, usable).kits.lower == worn.lower) r.lower = x->lower;
        }
        return r;
    };
    std::vector<int> tones = skin::near_tones(head.tone);
    tones.insert(tones.begin(), head.tone);
    for (const int tone : tones) { // upper and lower body get the same tone, or both stay
        const auto has = [&](std::uint32_t k) { return skin::body(k).tone == tone; };
        if (std::all_of(on[0].begin(), on[0].end(), has) && std::all_of(on[1].begin(), on[1].end(), has))
            return no(SkinMatch::Is::Already, tone == head.tone ? "The body already matches the head." : "The body already has the nearest skin Ace knows.");
        for (const skin::Halves worn : skin::pairs(from[0], from[1])) {
            skin::Halves start = before(worn);
            if (has(worn.upper)) start.upper = worn.upper; // it stays
            if (has(worn.lower)) start.lower = worn.lower;
            const skin::Choice c = skin::in_tone(start, tone, head.own, usable);
            if (c.fit == skin::Fit::None) continue;
            for (const auto& [i, k] : {std::pair{0, c.kits.upper}, std::pair{1, c.kits.lower}}) if (on[i] != std::vector{k}) m.kits.push_back(k);
            m.is = SkinMatch::Is::Ready;
            m.says = tone != head.tone ? "Not the same skin, but the nearest one Ace knows." : c.fit == skin::Fit::Relief ? "The color fits. The muscles can look a little different." : "";
            if (two) m.says = "Two bodies are on. Ace keeps one." + (m.says.empty() ? "" : " " + m.says);
            return m;
        }
    }
    return no(SkinMatch::Is::NoVersion, "Ace knows no version of this body in the skin of this head.");
}
std::vector<Pick> Session::skin_picks(Who who, const SkinMatch& m) const
{
    std::vector<Pick> l;
    for (const std::uint32_t k : m.kits) l.push_back(pick(who, k));
    return l;
}

SkinMatch Session::body_match(Who who)
{
    const int w = static_cast<int>(who);
    if (!seen_ok_[w] || arrival_.on) return {};
    SkinMatch m = skin_match(seen_[w]);
    if (m.is == SkinMatch::Is::Ready) {
        m.places = places_needed(who, skin_picks(who, m));
        if (!m.places.problem.empty()) m.says = m.places.problem;
    }
    return m;
}
Reply Session::match_body(Who who)
{
    if (const std::string why = why_not(who, false); !why.empty()) return refuse(why);
    State s;
    if (!live_.calm() || !live_.look_at(who, s)) return refuse("The outfits can't be read. Nothing was changed. Try again.");
    if (const SkinMatch m = skin_match(s); m.is != SkinMatch::Is::Ready) return refuse(m.says + kNothing);
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::PutOn, .who = who, .what = kMatchBody, .skin = true});
    return begin(std::move(ops));
}
bool Session::takes_skin(const swap::Person& p, int parts) { return parts >= 0 && (parts & swap::kFace) && !(parts & swap::kBody) && !swap::head_ids(p).empty(); }
// The face, and then the skin on the look as it will be then: which head and body are on, and which places the old face has given back.
// Asked of the plan, so that it is the same answer the second step gets
Session::FaceAndSkin Session::face_and_skin(const State& seen, const Op& face)
{
    FaceAndSkin r;
    const int w = static_cast<int>(face.who);
    State now = seen;
    if (seen_ok_[1 - w]) for (const auto& x : seen_[1 - w].records) for (const Kit k : x.kits) now.other_uses.push_back(k.id);
    const auto others = now.other_uses;
    for (const std::uint32_t k : reserved(now)) now.other_uses.push_back(k);
    swap::Request q;
    bool covered = false, later = false;
    const swap::Plan p = plan_look(now, face, q, covered, later);
    if (p.status != swap::Status::Ready && p.status != swap::Status::NothingToDo && p.status != swap::Status::NotEnoughRoom) return r; // the face itself says why
    const auto free = [](const State& s) { int n = 0; for (std::size_t i = 0; i < s.places.size(); ++i) n += !s.places[i] && !worn_place(static_cast<int>(i)); return n; };
    State then = swap::after_plan(now, p);
    then.other_uses = others;
    const std::vector<Mine> mine = mine_on(here_[w], now);
    const State base = without(now, mine, here_[w].has_base ? &here_[w].base : nullptr);
    Here next = here_[w];
    next.mine = mine_on(here_[w], then);
    next.base = without(then, next.mine, &base);
    next.has_base = true;
    std::swap(here_[w], next); // only for the two questions
    r.match = skin_match(then);
    const int room_then = room(then);
    std::swap(here_[w], next);
    r.known = true;
    r.places.known = true;
    const int have = r.places.free = free(now);
    int face_new = 0, skin_new = 0;
    for (const auto& x : p.store) face_new += !x.was; // the others take the place of a piece that goes
    for (const std::uint32_t k : r.match.kits) skin_new += !holds_place(then, k) && hash::place_need(index_, table_, face.who, k) != hash::Need::No;
    const int homeless = static_cast<int>(p.will_not_stay.size()), short_of = std::max(0, skin_new - room_then);
    r.fits = !short_of;
    r.places.more = homeless || short_of ? have + homeless + short_of : std::min(have, face_new + std::max(0, skin_new - (free(then) - (have - face_new))));
    return r;
}
Places Session::places_with_skin(Who who, const std::string& id, int parts, bool keep_own_skin, bool no_sunburn)
{
    const Places all = places_needed(who, id, parts, keep_own_skin, no_sunburn);
    const swap::Person* p = swap::find_person(who, id);
    if (!all.known || !p || !takes_skin(*p, parts)) return all;
    const FaceAndSkin both = face_and_skin(seen_[static_cast<int>(who)], {.kind = Op::Kind::Person, .who = who, .person = id, .parts = parts, .keep_skin = keep_own_skin, .no_sunburn = no_sunburn});
    if (!both.known || both.match.is != SkinMatch::Is::Ready) return all;
    Places r = both.places;
    r.problem = all.problem;
    return r;
}
// The face of a person, and then the skin of the body: two steps for the game, one for Undo
Reply Session::become_and_match(Who who, const std::string& id, int parts, bool keep_own_skin, bool no_sunburn)
{
    const swap::Person* p = swap::find_person(who, id);
    if (!p || !offered(*p) || !takes_skin(*p, parts)) return become(who, id, parts, keep_own_skin, no_sunburn); // says why, or there is no skin to match
    if (const std::string why = why_not(who, false); !why.empty()) return refuse(why);
    State s;
    if (!live_.calm() || !live_.look_at(who, s)) return refuse("The outfits can't be read. Nothing was changed. Try again.");
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::Person, .who = who, .what = p->name, .person = id, .parts = parts, .keep_skin = keep_own_skin, .no_sunburn = no_sunburn});
    const FaceAndSkin both = face_and_skin(s, ops[0]);
    if (both.match.is == SkinMatch::Is::Ready) {
        // Before anything is written: a face without its skin is not what was asked for
        if (const Places& need = both.places; !both.fits)
            return refuse("Not enough room to save this and the skin. It needs " + std::to_string(need.more) + " storage places, " + std::to_string(need.free) + (need.free == 1 ? " is" : " are") + " free. Untick \"" + kMatchBody + "\", or take something off.");
        ops.push_back({.kind = Op::Kind::PutOn, .who = who, .what = p->name, .skin = true});
    }
    const Reply r = begin(std::move(ops));
    if (r.how == How::Working && (both.match.is == SkinMatch::Is::Unknown || both.match.is == SkinMatch::Is::NoVersion)) notes_.push_back(both.match.says + " The body keeps its skin.");
    return r;
}

} // namespace ace::actions
