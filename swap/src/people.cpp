// Who can be picked, what their pieces are, and whether a finished face is really theirs.
#include "tables.hpp"
#include <algorithm>
#include <array>
#include <deque>
#include <mutex>
#include <set>

namespace ace::swap {
using namespace detail;

std::span<const Person> people() { return std::span(kPeople).subspan(2); } // the first two are the characters' own looks
const Person& own_look(Who who) { return kPeople[at(who)]; }
std::span<const Person> only_wearers() { return kWearers; }
std::span<const Faceless> people_without_face_data() { return kFaceless; }

namespace {
// People who are in no list: a look out of a code. Added while Ace runs and never taken away, so a pointer to one stays good
struct Guest { std::string id, name; Person person{}; KitList group[3], worn; };
constexpr uint32_t kGuestList = 0x80000000; // in ListRef::first: guest * 4 + list
std::mutex guests_lock;
std::deque<Guest> guests;
KitList guest_list(const ListRef& l)
{
    const std::lock_guard lock(guests_lock);
    const uint32_t n = (l.first & ~kGuestList) / 4, which = l.first & 3;
    return n < guests.size() ? which < 3 ? guests[n].group[which] : guests[n].worn : KitList{};
}
// SaveGarage's WORN_ROLES: these pieces of somebody else also go into the outfit worn, in this order
int worn_order(Who w, uint32_t kit)
{
    static constexpr Role hers[] = {Role::Head, Role::Eyes, Role::Hands, Role::Feet, Role::Lashes, Role::Hair, Role::EyeCaps, Role::Teeth, Role::Overlay, Role::Decal, Role::Tattoo};
    static constexpr Role his[] = {Role::Hair, Role::Brows, Role::Feet, Role::Hands, Role::Head, Role::Eyes, Role::BodyDecal, Role::Lashes, Role::EyeCaps, Role::Teeth, Role::Overlay, Role::Decal, Role::Tattoo};
    const std::span<const Role> all = w == Who::Lucia ? std::span<const Role>(hers) : std::span<const Role>(his);
    const auto at = std::find(all.begin(), all.end(), role_of(w, kit));
    return at == all.end() || is_own(w, kit) || !flag(kit, kWorn) ? -1 : static_cast<int>(at - all.begin());
}
} // namespace

KitList worn_with(Who who, const KitList& look)
{
    KitList l;
    for (Kit k : look) if (worn_order(who, k.id) >= 0 && !has(l, k.id)) l.push_back(k);
    std::stable_sort(l.begin(), l.end(), [&](Kit a, Kit b) { return worn_order(who, a.id) < worn_order(who, b.id); });
    return l;
}
const Person& add_guest(Who who, std::string_view name, const KitList& pieces)
{
    Guest g;
    std::set<uint32_t> once;
    for (Kit k : pieces) if (const Group of = group_of(who, k.id); of >= Group::Face && of <= Group::Body && once.insert(k.id).second) g.group[static_cast<int>(of) - 1].push_back(k);
    KitList all;
    for (auto& l : g.group) all.insert(all.end(), l.begin(), l.end());
    g.worn = worn_with(who, all);
    const std::lock_guard lock(guests_lock);
    for (Guest& x : guests) if (x.person.who == who && x.name == name && std::equal(std::begin(x.group), std::end(x.group), std::begin(g.group))) return x.person;
    const uint32_t n = static_cast<uint32_t>(guests.size());
    g.id = "code-" + std::to_string(n + 1); // no id of the list begins like that
    g.name = name;
    guests.push_back(std::move(g));
    Guest& x = guests.back(); // from here on it stays where it is
    Person& p = x.person;
    p.id = x.id.c_str(); p.name = x.name.c_str(); p.model = "";
    p.who = who; p.kind = PersonKind::Library; // no model: the game is never asked for them, only for people of the list who have the same pieces
    const auto ref = [&](uint32_t which, const KitList& l) { return ListRef{kGuestList | (n * 4 + which), static_cast<uint32_t>(l.size())}; };
    p.face = ref(0, x.group[0]); p.hair = ref(1, x.group[1]); p.body = ref(2, x.group[2]); p.worn = ref(3, x.worn);
    return p;
}
bool is_guest(const Person& p) { return (p.worn.first & kGuestList) != 0; }

const Person* find_person(Who who, std::string_view id)
{
    for (auto& p : people()) if (p.who == who && id == p.id) return &p;
    if (!id.starts_with("code-")) return nullptr;
    const std::lock_guard lock(guests_lock);
    for (const Guest& x : guests) if (x.person.who == who && x.id == id) return &x.person;
    return nullptr;
}
KitList kits(const ListRef& l)
{
    if (l.first & kGuestList) return guest_list(l);
    KitList r; r.reserve(l.count);
    for (uint32_t i = 0; i < l.count; ++i) r.push_back(unpack(kPool[l.first + i]));
    return r;
}
KitList part_kits(const Person& p, Group g)
{
    return g == Group::Face ? kits(p.face) : g == Group::Hair ? kits(p.hair) : g == Group::Body ? kits(p.body) : g == Group::Clothes ? kits(p.outfit) : KitList{};
}
std::vector<uint32_t> head_ids(const Person& p)
{
    std::vector<uint32_t> r;
    for (Kit k : kits(p.face)) if (role_of(p.who, k.id) == Role::Head) r.push_back(k.id);
    return r;
}
std::vector<Clothes> clothes_of(const Person& p)
{
    std::vector<Clothes> r;
    for (int i = 0; i < p.wears_count; ++i) {
        const WearRow& w = kWears[p.wears_first + i];
        Clothes c{w.name, {}, w.missing};
        for (uint32_t j = 0; j < w.count; ++j) c.kits.push_back(unpack(kWearPieces[w.first + j].kit));
        r.push_back(std::move(c));
    }
    return r;
}
// Going through all the people for each piece took about 0.02 ms, and a look asks for forty pieces and more in one tick. So it is done once
std::vector<const Person*> people_with_kit(Who who, uint32_t kit)
{
    using Row = std::pair<uint32_t, uint32_t>; // a piece, and who has it: the number in people(). Sorted
    static const std::array<std::vector<Row>, 2> all = [] {
        std::array<std::vector<Row>, 2> out;
        for (uint32_t n = 0; n < people().size(); ++n) {
            const Person& p = people()[n];
            if (!p.model_key) continue;
            auto& l = out[at(p.who)];
            for (const ListRef* some : {&p.face, &p.hair, &p.body, &p.outfit, &p.pieces}) for (uint32_t i = 0; i < some->count; ++i) l.push_back({unpack(kPool[some->first + i]).id, n});
            for (int i = 0; i < p.wears_count; ++i) { const WearRow& w = kWears[p.wears_first + i]; for (uint32_t j = 0; j < w.count; ++j) l.push_back({unpack(kWearPieces[w.first + j].kit).id, n}); }
        }
        for (auto& l : out) { std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end()); l.shrink_to_fit(); }
        return out;
    }();
    std::vector<const Person*> r;
    const auto& l = all[at(who)];
    for (auto i = std::lower_bound(l.begin(), l.end(), Row{kit, 0}); i != l.end() && i->first == kit; ++i) r.push_back(&people()[i->second]);
    return r;
}

void set_made_eyes(MadeEyes is, const void* of) noexcept { set_eyes(is, of); }
Role role_of(Who w, uint32_t kit) { const Role r = own(w, kit); return r != Role::None ? r : any_role(kit); }
Group group_of(Who w, uint32_t kit) { return static_cast<Group>(row(kit).group[at(w)]); }
bool is_own(Who w, uint32_t kit) { return own(w, kit) != Role::None; }
bool is_sunburn(uint32_t kit) { return std::binary_search(std::begin(kSunburn), std::end(kSunburn), kit); }
bool needs_place(Who w, uint32_t kit) { return !flag(kit, of(w, kSafeL) | kTagged); }
const char* kit_word(Who w, uint32_t kit)
{
    static constexpr const char* names[] = {"", "head", "eyes", "eye caps", "teeth", "eyebrows", "eyelashes", "skin detail", "skin tone", "make-up",
        "hair", "hair color", "hands", "feet", "body build", "body shape", "tattoo", "body mark", "skin"};
    const Role r = role_of(w, kit);
    if (r != Role::None) return names[static_cast<int>(r)];
    switch (group_of(w, kit)) {
    case Group::Face: return "face piece";
    case Group::Hair: return "hair";
    case Group::Body: return "body piece";
    default: return "clothes";
    }
}

FaceCheck check_face(const Person& person, std::span<const Kit> found, std::span<const Kit> had, int parts, bool own_skin)
{
    FaceCheck c;
    const Who w = person.who;
    Look p = look_of(person);
    if (own_skin) p = with_own_skin(std::move(p));
    const auto is = [](std::span<const Kit> l, uint32_t kit) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == kit; }); };
    const auto collect = [&](Role r, auto&& list) { std::set<uint32_t> s; for (Kit k : list) if (role_of(w, k.id) == r) s.insert(k.id); return s; };
    const auto want = collect(Role::Head, p.group[0]), got = collect(Role::Head, found);
    const std::string name = person.name;
    if (want.empty()) { c.text = name + " has no face of their own in the game's data."; return c; }
    for (int g = 0; g < 2; ++g) {
        if (!(parts & (1 << g))) continue;
        for (Kit k : p.group[g]) if (!is(found, k.id)) c.missing.push_back(k.id);
    }
    for (Kit k : found) {
        const Group g = group_of(w, k.id);
        const bool ticked = (g == Group::Face && (parts & kFace)) || (g == Group::Hair && (parts & kHair));
        if (ticked && !p.in(k.id) && !keeps(k.id, p)) c.foreign.push_back(k.id);
    }
    // the player's own teeth, eye caps and skin tone stay when the person brings none
    if (!p.has(kPRecipe)) for (Kit k : had) if ((parts & kFace) && group_of(w, k.id) == Group::Face && keeps(k.id, p) && is_own(w, k.id) && !is(found, k.id)) c.missing.push_back(k.id);
    c.right_person = got == want && (!(parts & kFace) || collect(Role::Eyes, found) == collect(Role::Eyes, p.group[0])) && c.foreign.empty();
    c.complete = c.missing.empty() && !got.empty();
    if (c.ok()) { c.text = "This is " + name + "'s face, and nothing is missing."; return c; }
    if (got.empty()) c.text = "The face has not loaded. Try again.";
    else if (got != want) c.text = "This is not " + name + "'s face.";
    else if (!c.right_person) c.text = "Part of another face is still on.";
    else c.text = std::string("Something is missing: ") + kit_word(w, c.missing.front()) + ".";
    return c;
}

std::vector<std::string> check_data()
{
    std::vector<std::string> bad;
    std::set<std::pair<Who, std::string>> ids;
    std::set<std::tuple<Who, std::string, int, uint32_t>> variants; // two numbered faces of one model must be two heads
    std::set<std::pair<std::string, std::pair<Who, int>>> numbered;
    for (auto& p : people()) {
        auto no = [&](const std::string& s) { bad.push_back(std::string(p.id) + ": " + s); };
        const Look l = look_of(p);
        const auto heads = head_ids(p);
        int eyes = 0;
        for (Kit k : l.group[0]) eyes += role_of(p.who, k.id) == Role::Eyes;
        if (!ids.insert({p.who, p.id}).second) no("listed twice");
        if (p.has(kPRawWorn)) { if (!heads.empty()) no("marked as having no head but has one"); }
        else {
            if (heads.empty()) no("no head");
            if (!eyes) no("no eyes");
            if (!p.has(kPKeepsNothing)) for (uint32_t h : heads) if (is_own(p.who, h)) no("has the player's own head");
        }
        if (l.group[0].empty() && !p.has(kPRawWorn)) no("no face");
        for (int g = 0; g < 3; ++g) {
            std::set<uint32_t> once;
            for (Kit k : l.group[g]) {
                if (!once.insert(k.id).second) no("a piece is in one part twice");
                if (row(k.id).id != k.id) no("a piece the table does not know");
            }
        }
        if (!p.has(kPRecipe)) for (Kit k : l.worn) if (!l.in(k.id) && !has(l.outfit, k.id)) no("wears a piece that is in no part");
        if (p.face_no && !p.hair_no && !heads.empty()) {
            if (!numbered.insert({p.model, {p.who, p.face_no}}).second) no("face number used twice");
            if (!variants.insert({p.who, p.model, 0, heads[0]}).second) no("same head as another numbered face of this model");
        }
    }
    for (std::size_t i = 1; i < std::size(kKits); ++i) if (kKits[i - 1].id >= kKits[i].id) { bad.push_back("the piece table is not in order"); break; }
    return bad;
}

} // namespace ace::swap
