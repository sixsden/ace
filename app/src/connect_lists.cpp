// The real lists: pieces from catalog/, people from swap/, hashes from hash/. Runs on the loader thread.
//
// One card stands for all pieces with one shape: the same jacket in twelve colours. The order, for a beginner: pieces with the
// game's own name first, then the ones Ace only describes, then shapes with a number, then what has no name. What can't go on
// comes last and says why. "All" without a search takes one card of each kind in turn: sorted by name, its first pages would be
// nothing but T-shirts. A search looks on all pages and shows the best hit first, as catalog/ orders them.
#include "lists.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <unordered_map>

namespace ace {
namespace {
struct KindLook { std::string_view name; const char* shown; };
constexpr KindLook kKinds[] = { // the catalog's kinds with a shorter name on the filter row
    {"T-shirts and tops", "Tops"}, {"Jackets and coats", "Jackets"}, {"Dresses and jumpsuits", "Dresses"}, {"Bras and bikini tops", "Bras"},
    {"Underwear and bikini bottoms", "Underwear"}, {"Swimsuits and bodysuits", "Swimsuits"}, {"Hats and caps", "Hats"}, {"Necklaces and chains", "Chains"},
    {"Body armor", "Armor"}, {"Outfits and uniforms", "Outfits"},
    {"Eyebrows", "Brows"}, {"Piercings and earrings", "Piercings"}};
std::string shown_kind(std::string_view kind)
{
    for (const KindLook& k : kKinds)
        if (k.name == kind)
            return k.shown;
    return std::string(kind);
}
// The catalog's colours in the order to show. Only::colour is the place in here, from 1
struct ColourLook { std::string_view name; const char* shown; std::uint32_t rgb; };
constexpr ColourLook kColours[] = {
    {"white", "White", 0xFFFFFF}, {"silver", "Silver", 0xC3C9D1}, {"grey", "Gray", 0x85888C}, {"black", "Black", 0x101010}, {"cream", "Cream", 0xF6EBCB},
    {"beige", "Beige", 0xDCC6A0}, {"khaki", "Khaki", 0xB5A273}, {"brown", "Brown", 0x7B4A2A}, {"gold", "Gold", 0xD9A520}, {"yellow", "Yellow", 0xFFDD2E},
    {"orange", "Orange", 0xFF8A1F}, {"red", "Red", 0xE8202E}, {"pink", "Pink", 0xFF7DB4}, {"purple", "Purple", 0x8D45D6}, {"navy", "Navy", 0x1F2F6E},
    {"blue", "Blue", 0x2F7DF0}, {"green", "Green", 0x2FA84F}, {"olive", "Olive", 0x727531}, {"multicolored", "Many colors", kManyColours}};
constexpr int kColourCount = static_cast<int>(std::size(kColours));
int colour_of(std::string_view name) // 0: not known
{
    for (int i = 0; i < kColourCount; ++i)
        if (kColours[i].name == name)
            return i + 1;
    return 0;
}

std::uint32_t joaat(std::string_view s)
{
    std::uint32_t h = 0;
    for (const char c : s) {
        h += static_cast<std::uint8_t>(c >= 'A' && c <= 'Z' ? c + 32 : c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
// lower case, and the letters U+00C0 to U+00FF without their accents: nobody types "Bermúdez"
std::string plain(std::string_view s)
{
    static constexpr char base[] = "aaaaaaaceeeeiiiidnooooo ouuuuytsaaaaaaaceeeeiiiidnooooo ouuuuyty";
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<std::uint8_t>(s[i]);
        if (c == 0xC3 && i + 1 < s.size())
            out += base[static_cast<std::uint8_t>(s[++i]) & 63];
        else
            out += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : s[i];
    }
    return out;
}
// "#2" before "#10"
bool natural_less(std::string_view a, std::string_view b)
{
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            std::size_t m = i, n = j;
            while (m < a.size() && digit(a[m])) ++m;
            while (n < b.size() && digit(b[n])) ++n;
            std::string_view x = a.substr(i, m - i), y = b.substr(j, n - j);
            while (x.size() > 1 && x[0] == '0') x.remove_prefix(1);
            while (y.size() > 1 && y[0] == '0') y.remove_prefix(1);
            if (x.size() != y.size()) return x.size() < y.size();
            if (x != y) return x < y;
            i = m, j = n;
        } else {
            if (a[i] != b[j]) return static_cast<std::uint8_t>(a[i]) < static_cast<std::uint8_t>(b[j]);
            ++i, ++j;
        }
    }
    return a.size() - i < b.size() - j;
}

constexpr ItemId kLuciaBit = 1ull << 32, kPersonBit = 1ull << 33, kAlways = 1ull << 34;
std::size_t at(Who who) { return static_cast<std::size_t>(who); }
std::uint8_t bit(Who who) { return who == Who::lucia ? items::kLucia : items::kJason; }

// The same drawing on the same part of the body, or the same piece of clothing under another number, by the game's own definitions (catalog/lookalikes.py). Only named: nothing puts it on by itself
constexpr struct { std::uint32_t piece, like; bool strength; } kLookAlikes[] = {
#include "generated/lookalikes.inc"
};
// Nail polish of one color: the average color the game's data has for other pieces with the same palette and number (catalog/build_items.py)
constexpr struct { std::uint32_t piece, rgb; } kNailColours[] = {
#include "generated/nail-colors.inc"
};
const std::uint32_t* nail_colour(std::uint32_t id) // null: only the word is known
{
    const auto i = std::lower_bound(std::begin(kNailColours), std::end(kNailColours), id, [](const auto& a, std::uint32_t b) { return a.piece < b; });
    return i != std::end(kNailColours) && i->piece == id ? &i->rgb : nullptr;
}
// Names that players know somebody by, made and checked by catalog/second_names.py. They only help the search: nobody comes in through them
constexpr struct { std::string_view model, name; } kSecondNames[] = {
#include "generated/second-names.inc"
};
struct PersonRow { const swap::Person* person; std::string name, search, also; }; // also: second names, "Encounter - HOPAM"
// Both characters, sorted by name, the names made different
const std::array<std::vector<PersonRow>, 2>& people()
{
    static const std::array<std::vector<PersonRow>, 2> all = [] {
        std::array<std::vector<PersonRow>, 2> out;
        for (const swap::Person& p : swap::people())
            out[at(from_swap(p.who))].push_back({&p, p.name, {}, {}});
        for (auto& list : out) {
            std::map<std::string, int> seen;
            for (const PersonRow& r : list) ++seen[plain(r.name)];
            for (PersonRow& r : list) {
                if (seen[plain(r.name)] > 1) // the same person is offered whole, and as a face with hair
                    r.name += r.person->body.count ? " (whole body)" : " (face and hair)";
                for (const auto& other : kSecondNames)
                    if (other.model == r.person->model)
                        r.also += (r.also.empty() ? "" : ", ") + std::string(other.name);
                r.search = plain(r.name + ' ' + r.person->model + ' ' + r.person->id + ' ' + r.also);
                for (const std::uint32_t head : swap::head_ids(*r.person))
                    r.search += ' ' + plain(hash::hex(head));
            }
            std::sort(list.begin(), list.end(), [](const PersonRow& a, const PersonRow& b) {
                const std::string x = plain(a.name), y = plain(b.name);
                return x != y ? natural_less(x, y) : std::string_view(a.person->id) < b.person->id;
            });
        }
        return out;
    }();
    return all;
}
const swap::Person* person_of(Who who, std::uint32_t key)
{
    static const auto by_key = [] {
        std::array<std::map<std::uint32_t, const swap::Person*>, 2> out;
        for (const swap::Person& p : swap::people())
            out[at(from_swap(p.who))].emplace(joaat(p.id), &p);
        return out;
    }();
    const auto it = by_key[at(who)].find(key);
    return it == by_key[at(who)].end() ? nullptr : it->second;
}

// How useful a piece is to somebody who only wants to dress up. late: it can't go on, as far as the lists know
enum Tier : std::uint8_t { named, described, shape_only, unnamed, ask_game, late, absent }; // absent: not on this list
Tier tier_of(const items::Item& i, const actions::Pick& as, bool loads)
{
    if (!loads || !as.ok())
        return late;
    if (as.ask_game)
        return ask_game;
    if (i.name_from == items::NameFrom::code)
        return unnamed;
    if (i.name_from == items::NameFrom::shape || i.reason == "shop_name_only" || i.reason == "hides_outfit")
        return shape_only;
    return i.name_from == items::NameFrom::game ? named : described;
}
// Of a piece that Ace can't put on: what happens to it when the character has it already
std::string when_on(Who who, Saves saves)
{
    const std::string on = std::string("If it is already on ") + (who == Who::lucia ? "Lucia" : "Jason") + ", ";
    switch (saves) {
    case Saves::itself: return on + "it stays.";
    case Saves::should: return on + "it should stay.";
    case Saves::uses_place: return on + "it stays as long as it has its storage place.";
    case Saves::cannot: return on + "it is gone after the next load.";
    case Saves::again: return on + "it is off after loading. Put it on again in the items menu.";
    default: return on + "nobody has tested if it stays.";
    }
}
class ListCatalog final : public Catalog {
public:
    explicit ListCatalog(const std::filesystem::path& folder) : lists_(load_lists(folder)), pieces_of_(lists_.table, lists_.index_problem.empty() ? &lists_.index : nullptr) { sort_pieces(); }

    bool connected(Page page) const override { return page <= Page::people; }
    // Without the hash list Ace can't tell which pieces belong to children, so it shows none at all.
    std::string problem(Page page) const override
    {
        return page == Page::people ? std::string{} : !lists_.index_problem.empty() ? lists_.index_problem : lists_.table_problem;
    }
    std::vector<Kind> kinds(Page page, Who who) override
    {
        std::vector<Kind> out;
        if (has_pieces(page))
            for (const std::uint32_t k : list(page, who).kinds)
                out.push_back({shown_kind(lists_.index.kind(k).name)});
        return out;
    }
    Found search(const Query& q) override
    {
        Query there = q; // the same on the other character
        there.who = q.who == Who::jason ? Who::lucia : Who::jason;
        there.kind = -1;
        const bool typed = has_words(q);
        if (q.page == Page::people) {
            Found out;
            out.items = find_people(q.who, q.words);
            out.pieces = out.items.size();
            out.on_other = typed ? static_cast<std::uint32_t>(find_people(there.who, q.words).size()) : 0;
            return out;
        }
        if (!has_pieces(q.page) || !problem(q.page).empty())
            return {};
        if (q.only.pattern)
            mark_patterns();
        Found out = find_pieces(q);
        if (typed && (out.items.empty() || out.closest))
            if (const Found other = find_pieces(there); !other.closest)
                out.on_other = static_cast<std::uint32_t>(other.items.size());
        if (typed)
            out.people = people_named(q.who, q.words);
        if (out.items.empty()) // which filter hides everything?
            for (std::size_t i = 0; i < out.without.size(); ++i) {
                Query less = q;
                if (i == 0) less.only.colour = 0;
                else if (i == 1) less.only.can_go = false;
                else if (i == 2) less.only.saved = false;
                else less.kind = less.tab = -1;
                if (!(less == q))
                    out.without[i] = find_pieces(less).items.size();
            }
        return out;
    }
    std::vector<ItemId> family(const Query& q, ItemId id) override
    {
        const auto m = lists_.meaning(id);
        std::vector<ItemId> out;
        if (!m || m->person || !has_pieces(q.page) || facts_[at(m->who)].empty())
            return out;
        const Side& side = sides_[at(m->who)];
        const Fact& f = facts_[at(m->who)][m->row];
        if (f.tier == absent)
            return out;
        for (const std::uint32_t row : side.groups[f.group])
            if (passes(facts_[at(m->who)][row], q.only))
                out.push_back(item_id(m->who, lists_.index.at(row).id));
        return out.size() > 1 ? out : std::vector<ItemId>{};
    }
    std::optional<Item> item(ItemId id) override
    {
        const auto m = lists_.meaning(id);
        if (!m)
            return std::nullopt;
        Item out;
        out.id = id;
        if (m->person) {
            const swap::Person& p = *m->person;
            std::string also;
            for (const PersonRow& r : people()[at(m->who)])
                if (r.person == &p)
                    out.name = r.name, also = r.also;
            const int parts = swap::possible_parts(p);
            out.shape = "person";
            out.has = {(parts & swap::kFace) != 0, (parts & swap::kHair) != 0, (parts & swap::kBody) != 0, (parts & swap::kClothes) != 0, p.has(swap::kPOwnSkinChoice)};
            for (const auto g : {swap::Group::Face, swap::Group::Hair, swap::Group::Body})
                for (const swap::Kit k : swap::part_kits(p, g))
                    out.has.no_sunburn = out.has.no_sunburn || swap::is_sunburn(k.id);
            if (const auto heads = swap::head_ids(p); heads.size() == 1) // the one the search finds too. Two people have two heads: no single one
                out.hash = heads[0];
            out.offers_redraw = p.who == swap::Who::Lucia && std::string_view(p.id) == "vicki"; // as on SaveGarage's page
            // status is about edited saves on consoles, which proves nothing about Ace
            out.note = p.status == 2 ? "Worked on consoles. Not tested in Ace yet." : p.status == 1 ? "Players say it works. Not tested in Ace." : p.has(swap::kPSkinUnsure) ? "The skin color may be off." : "";
            if (!also.empty())
                out.note += (out.note.empty() ? "Also called " : " Also called ") + also + '.';
            return out;
        }
        const items::Item& piece = m->piece;
        const bool no_name = piece.name_from == items::NameFrom::code, no_way = !pieces_of_.can_load(piece.id);
        out.hash = piece.id;
        out.by_hash = pieces_of_.off_limits(piece.id) ? ByHash::search : by_hash(lists_, m->who, piece.id);
        out.name = std::string(piece.name);
        out.worn_by = take_wearer(out.name);
        if (out.worn_by.empty())
            out.worn_by = wearers(*m);
        else { // the wearer is part of the name, so somebody else can't stand here
            const std::size_t from = out.worn_by.starts_with("As on ") ? 6 : 8, others = out.worn_by.rfind(" and "), end = others != std::string::npos && out.worn_by.find(" other", others) != std::string::npos ? others : out.worn_by.size();
            if (!on_people(std::string_view(out.worn_by).substr(from, end - from)))
                out.worn_by.insert(end, " (not on People)");
        }
        out.shape = shape_of(piece.kind_name);
        if (const int colour = colour_of(piece.color)) {
            out.colour = kColours[colour - 1].shown;
            out.rgb = kColours[colour - 1].rgb;
            if (piece.tab == items::Tab::nails) {
                if (const std::uint32_t* measured = nail_colour(piece.id))
                    out.rgb = *measured;
                const std::string_view one = piece.name.substr(0, piece.name.find(',')); // "Red 3" of "Red 3, short nails"
                if (const auto n = one.find_last_not_of("0123456789"); n != std::string_view::npos && n + 1 < one.size() && one[n] == ' ')
                    out.mark = std::string(one.substr(n + 1));
            }
        }
        if (piece.probably && !out.name.starts_with("Probably")) { // the name says it already
            std::string one(lists_.index.kind(piece.kind).one);
            one[0] = static_cast<char>(one[0] | 32);
            out.guess = piece.tab == items::Tab::other ? "Only a good guess" : "Probably " + one;
        } else if (const std::string_view one = lists_.index.kind(piece.kind).one; !one.empty() && plain(out.name).find(plain(one)) == std::string::npos) {
            out.guess = std::string(one);
            if (out.guess[0] >= 'a' && out.guess[0] <= 'z')
                out.guess[0] -= 32;
        }
        const Promise p = promise(lists_, piece);
        const actions::Pick as = pieces_of_.pick(to_swap(m->who), piece.id); // the button would say the same
        if (as.ask_game)
            out.asks = "Ace asks the game where it goes";
        const std::string more = std::string(as.ask_game ? " Ace has to ask the game where it goes." : "") + (piece.probably ? " This group is only a good guess." : "") +
                                 (piece.not_listed_for == bit(m->who) ? (m->who == Who::jason ? " The game lists it for women, but men wear it too." : " The game lists it for men, but women wear it too.")
                                  : piece.known_from && piece.known_from != bit(m->who) ? (piece.known_from == items::kJason ? " Fits both. So far known from Jason." : " Fits both. So far known from Lucia.") : "");
        const std::string nails = piece.tab != items::Tab::nails ? "" : std::string(piece.kind_name == "Toenails" ? " Closed shoes and socks hide them." : " Gloves hide them.") +
                                  (piece.name.find(", shape ") != std::string_view::npos ? " Nobody has looked at this shape yet." : "");
        const std::string rough = out.mark.empty() || nail_colour(piece.id) ? "" : " The dot is only a rough color.";
        const std::string unnamed_text = no_name ? "It has no name yet. " : "";
        out.saves = p.saves;
        out.note_placed = p.placed.empty() ? std::string() : unnamed_text + p.placed + more + nails + rough;
        out.note = unnamed_text + p.says + more + nails + rough;
        out.note_shirt = p.shirt;
        if (!as.problem.empty() || no_way) { // no promise about saving for what can't go on. But the save can have it, or the player's own outfit
            out.saves = Saves::no_way;
            out.saves_here = p.saves;
            out.why = as.problem.empty() ? "Ace can't put this on. It knows no way to load it." : as.problem;
            const bool head = piece.kind_name == "Heads" && !as.problem.empty() && !as.never && !pieces_of_.off_limits(piece.id) && out.by_hash == ByHash::custom;
            // the panel has five lines: what the piece is comes before its twin, and the twin's strength only when there is room
            out.note = out.why + (head ? " Custom hash can put on the head alone. " : " ") + when_on(m->who, p.saves) + (as.problem.empty() ? more + same_drawing(m->who, piece.id, more.empty()) : std::string()) + (no_name ? " It has no name yet." : "");
            if (as.problem.empty())
                out.note_here = unnamed_text + "The game has it ready just now. " + p.says + more + nails + (nails.find(" shape ") == std::string::npos ? rough : ""); // five lines
        }
        if (piece.states_known)
            for (const std::uint32_t v : versions_of(piece))
                out.versions.push_back({v, std::string(lists_.table.version_name(piece.id, v))});
        return out;
    }
    std::vector<Item> skin_tones(Who who) override
    {
        static constexpr struct { std::uint32_t kit, rgb; } all[] = {
#include "skin_tones.inc"
        };
        std::vector<Item> out;
        for (const auto& t : all) {
            Item one = item(item_id(who, t.kit)).value_or(Item{.saves = Saves::no_way, .why = "This piece is not in Ace's list.", .hash = t.kit});
            one.name = "Skin tone " + std::to_string(out.size() + 1);
            one.rgb = t.rgb;
            one.versions.clear();
            out.push_back(std::move(one));
        }
        return out;
    }
    HashPage hash_page() override { return ace::hash_page(lists_); }
    HashAnswer check_hash(const HashQuestion& q) override
    {
        HashAnswer a = check_listed(q);
        if (const PatternDesk* desk = made_by; desk && a.hash && desk->made(a.hash)) { // the lists answer with the original, but the number alone brings nothing
            a = {.of = q, .hash = a.hash, .name = a.name, .shape = a.shape, .says = "Ace made this piece itself. The page Patterns puts it on, and copies a code for it that works on other PCs."};
            a.note = "This number only means something on your PC.";
            return a;
        }
        if (a.hash && (a.good || a.needs_anyway) && problem(Page::clothing).empty() && lists_.index.find(a.hash) >= 0 && !pieces_of_.can_load(a.hash)) { // as on its card
            const bool risky = a.note.find("Keep a copy") != std::string::npos; // hash/ says what can go wrong: that stays
            const std::string like = same_drawing(q.who, a.hash); // first: the panel has only so many lines, and the left side says already what Ace can't check
            a.note = "Ace knows no way to load this." + like + (risky && !like.empty() ? " " : " It only goes on while the game has it ready. ") + (risky ? a.note : when_on(q.who, a.saves) + (a.needs_anyway && like.empty() ? " Ace can't check that it fits here." : ""));
            if (a.saves != Saves::cannot) // that says more, and is no promise
                a.saves = Saves::no_way;
        }
        if ((a.good || a.needs_anyway) && a.part == HashPart::face && problem(Page::body).empty()) // the head alone goes on. Its card brings the rest, or refuses
            if (const std::int64_t row = lists_.index.find(a.hash); row >= 0 && lists_.index.at(static_cast<std::uint32_t>(row)).kind_name == "Heads") {
                if (!pieces_of_.pick(to_swap(q.who), a.hash).ok() && (a.saves == Saves::itself || a.saves == Saves::should || a.saves == Saves::uses_place)) { // what is known is about the whole face, and nobody Ace knows has it
                    a.saves = Saves::untested;
                    a.note = "Nobody has tested if the head alone stays in a save.";
                }
                a.note += " The eyes and teeth stay as they are, so it may look wrong.";
            }
        return a;
    }

private:
    std::string same_drawing(Who who, std::uint32_t id, bool strength = true) const // of a piece Ace can't load: one it can load and put on. Empty: none known
    {
        const auto less = [](const auto& a, std::uint32_t b) { return a.piece < b; };
        for (auto i = std::lower_bound(std::begin(kLookAlikes), std::end(kLookAlikes), id, less); i != std::end(kLookAlikes) && i->piece == id; ++i)
            if (const std::int64_t row = lists_.index.find(i->like); row >= 0 && pieces_of_.can_load(i->like) && pieces_of_.pick(to_swap(who), i->like).ok()) {
                const items::Item like = lists_.index.at(static_cast<std::uint32_t>(row));
                if (like.who && !(like.who & bit(who))) // not on this character's list: the search would not find it
                    continue;
                const bool flat = like.tab == items::Tab::tattoos || like.kind_name == "Make-up" || like.kind_name == "Skin details";
                return std::string(flat ? " Ace can load the same drawing: search for " : " Ace can load a twin of it: search for ") + hash::hex(i->like) + "." + (strength && i->strength ? " Its strength may differ." : "");
            }
        return {};
    }
    HashAnswer check_listed(const HashQuestion& q)
    {
        HashAnswer a = ace::check_hash(lists_, q);
        if (a.hash && problem(Page::clothing).empty() && pieces_of_.off_limits(a.hash)) { // as on its card, and the session refuses it too
            a.good = a.needs_anyway = a.listed = false;
            a.saves = Saves::no_way;
            a.versions.clear();
            a.version = 0;
            a.says = actions::Pieces::kOffLimits;
            a.note = "This one can't go on.";
            return a;
        }
        const std::int64_t row = a.hash && problem(Page::clothing).empty() && !lists_.table.is_child(a.hash) ? lists_.index.find(a.hash) : -1;
        if (row < 0 || !(a.good || a.needs_anyway))
            return a;
        // the same story as on the piece's card: where it goes, whether it saves, and that Ace can't load it
        const items::Item piece = lists_.index.at(static_cast<std::uint32_t>(row));
        const actions::Pick as = pieces_of_.pick(to_swap(q.who), a.hash);
        const auto own = a.good ? pieces_of_.own_place(to_swap(q.who), to_hash(a.part), a.hash) : std::nullopt; // what the session does then
        if (own && !own->ok()) {
            a.good = false;
            a.saves = Saves::untested;
            a.versions.clear();
            a.version = 0;
            a.says = own->problem;
            a.note = "This one can't go on.";
            return a;
        }
        if (as.never || (piece.who && !(piece.who & bit(q.who)))) // not on this character's list
            return a;
        if (as.ok() && q.choose && a.part == HashPart::none && !as.ask_game && as.entry.part <= hash::Part::Piece && as.entry.part != hash::Part::None) {
            a = ace::check_hash(lists_, {q.who, q.typed, from_hash(as.entry.part), as.entry.slot, false});
            a.of = q;
        }
        if (as.ok() && (a.good || a.needs_anyway)) {
            Promise p = promise(lists_, piece);
            a.saves = p.saves;
            a.note_placed = p.placed;
            a.note = p.says;
            // hash/ doesn't know it, but the list does, and its card puts it on right there without a question. Anywhere else nobody has looked
            if (a.needs_anyway && !as.ask_game && !piece.probably && a.saves != Saves::cannot && a.part == from_hash(as.entry.part) && a.slot == as.entry.slot) {
                a.good = a.listed = true;
                a.needs_anyway = false;
                a.says = "This is the right part for it.";
            } else if (a.needs_anyway)
                a.note += " But Ace can't check that it fits here.";
        }
        if (own)
            a.says += std::string(" It has a place of its own there, so the ") + (a.part == HashPart::hair ? "hairstyle stays." : a.part == HashPart::hair_colour ? "hair color stays." : a.part == HashPart::brows ? "brows stay." : "beard stays.");
        return a;
    }
    struct PieceList {
        std::vector<std::uint32_t> kinds;     // the index's numbers, only those with something in them
        std::vector<std::uint32_t> by_name;   // groups: best first, then by kind and name
        std::vector<std::uint32_t> in_turn;   // the same groups, one of each kind in turn
    };
    struct Side {                             // one character
        std::vector<std::vector<std::uint32_t>> groups; // rows of the index with one shape: what can't go on last, then by colour
        std::array<PieceList, kPiecePages> pages;
    };
    struct Fact { Tier tier = absent; bool saved = false, pattern = false; std::uint8_t kind = 0, colour = 0, tab = 0; std::uint32_t group = 0; }; // of a row
    const PieceList& list(Page page, Who who) const { return sides_[at(who)].pages[static_cast<std::size_t>(page)]; }
    static bool passes(const Fact& f, const Only& only) { return (!only.colour || f.colour == only.colour) && (!only.can_go || f.tier < ask_game) && (!only.saved || f.saved) && (!only.pattern || f.pattern); }
    void mark_patterns() // once, when the page Patterns asks for the first time and is ready
    {
        const PatternDesk* desk = made_by;
        if (patterns_marked_ || !desk || !desk->list())
            return;
        patterns_marked_ = true;
        for (const Who who : {Who::jason, Who::lucia})
            for (std::uint32_t row = 0; row < facts_[at(who)].size(); ++row)
                if (Fact& f = facts_[at(who)][row]; f.tier < late && f.tab == static_cast<std::uint8_t>(items::Tab::clothing))
                    f.pattern = desk->why_no_piece(who, lists_.index.at(row).id).empty();
    }
    bool patterns_marked_ = false;
    static bool has_words(const Query& q) { return q.words.find_first_not_of(' ') != std::string::npos; }

    void sort_pieces()
    {
        if (!problem(Page::clothing).empty())
            return;
        const items::Index& index = lists_.index;
        std::vector<std::uint32_t> shown(index.size());
        shown.resize(index.search({}, shown.data(), index.size())); // by tab, kind and name, without the hidden kinds
        std::vector<items::Item> all(index.size());
        std::vector<std::uint8_t> loads(index.size());
        for (const std::uint32_t row : shown) {
            all[row] = index.at(row);
            loads[row] = pieces_of_.can_load(all[row].id);
        }
        for (const Who who : {Who::jason, Who::lucia}) {
            Side& side = sides_[at(who)];
            std::vector<Fact>& facts = facts_[at(who)];
            facts.assign(index.size(), {});
            std::unordered_map<std::uint64_t, std::uint32_t> known; // by shape and kind
            for (const std::uint32_t row : shown) {
                const items::Item& i = all[row];
                if ((i.who && !(i.who & bit(who))) || i.reason == "car_part" || lists_.table.is_child(i.id)) // no car part can be worn
                    continue;
                if (i.tab == items::Tab::nails && i.fit == items::Fit::tag_only) // drawn exactly like another one of the list. The page Custom hash and Wearing know it
                    continue;
                const actions::Pick as = pieces_of_.pick(to_swap(who), i.id);
                if (as.never) // made for the other body, or no part of a look: nothing for this list
                    continue;
                // Heads share a shape and are still different people
                const bool alone = !i.family || i.kind_name == "Heads";
                const auto [it, fresh] = known.try_emplace(alone ? 1ull << 40 | row : std::uint64_t{i.family} << 8 | i.kind, static_cast<std::uint32_t>(side.groups.size()));
                if (fresh)
                    side.groups.emplace_back();
                side.groups[it->second].push_back(row);
                facts[row] = {.tier = tier_of(i, as, loads[row]), .saved = loads[row] && as.ok() && (i.label == items::Label::saves || i.label == items::Label::uses_place) && !comes_off(lists_, i.id), .kind = i.kind, .colour = static_cast<std::uint8_t>(colour_of(i.color)), .tab = static_cast<std::uint8_t>(i.tab), .group = it->second};
                auto& kinds = side.pages[static_cast<std::size_t>(i.tab)].kinds;
                if (std::find(kinds.begin(), kinds.end(), i.kind) == kinds.end())
                    kinds.push_back(i.kind);
            }
            std::vector<Tier> best(side.groups.size(), absent);
            for (std::size_t g = 0; g < best.size(); ++g) {
                for (const std::uint32_t row : side.groups[g])
                    best[g] = std::min(best[g], facts[row].tier);
                std::stable_sort(side.groups[g].begin(), side.groups[g].end(), [&](std::uint32_t a, std::uint32_t b) {
                    const auto key = [&](const Fact& f) { return (f.tier == late) * 256 + (f.colour ? f.colour : 255); };
                    return key(facts[a]) < key(facts[b]);
                });
            }
            for (int tier = named; tier < absent; ++tier) {
                std::array<std::size_t, 256> place{};
                std::vector<std::pair<std::size_t, std::uint32_t>> turns[kPiecePages]; // how many of its kind came before it, and the group
                for (std::uint32_t g = 0; g < best.size(); ++g)
                    if (best[g] == tier) {
                        const Fact& f = facts[side.groups[g][0]];
                        side.pages[f.tab].by_name.push_back(g);
                        turns[f.tab].emplace_back(place[f.kind]++, g);
                    }
                for (std::size_t page = 0; page < kPiecePages; ++page) {
                    std::stable_sort(turns[page].begin(), turns[page].end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                    for (const auto& t : turns[page])
                        side.pages[page].in_turn.push_back(t.second);
                }
            }
        }
    }
    Found find_pieces(const Query& q)
    {
        Found out;
        const Side& side = sides_[at(q.who)];
        const std::vector<Fact>& facts = facts_[at(q.who)];
        const PieceList& l = list(q.page, q.who);
        const bool typed = has_words(q), one_kind = q.kind >= 0 && static_cast<std::size_t>(q.kind) < l.kinds.size(), everywhere = typed && !one_kind;
        const std::uint32_t kind = one_kind ? l.kinds[static_cast<std::size_t>(q.kind)] : 0;
        Only but_colour = q.only;
        but_colour.colour = 0;
        std::vector<std::uint32_t> colours(side.groups.size()); // the ones a group has, as bits
        std::vector<std::uint32_t> first;                       // the row each card starts with
        std::array<std::uint32_t, kPiecePages> tabs{};

        if (typed) {
            const auto ask = [&](bool closest) {
                rows_.resize(lists_.index.size());
                rows_.resize(lists_.index.search({.words = q.words, .tab = everywhere ? -1 : static_cast<int>(q.page), .who = bit(q.who), .closest = closest}, rows_.data(), lists_.index.size()));
                std::erase_if(rows_, [&](std::uint32_t row) { return facts[row].tier == absent || (one_kind && facts[row].kind != kind); });
                return !rows_.empty();
            };
            out.closest = !ask(false) && ask(true);
            std::vector<std::uint8_t> partly(lists_.index.size()); // only the beginning of a word, "scarlet" for "scar"
            if (!out.closest) {
                std::vector<std::uint32_t> whole(lists_.index.size());
                whole.resize(lists_.index.search({.words = q.words, .who = bit(q.who), .whole = true}, whole.data(), lists_.index.size()));
                partly.assign(partly.size(), 1);
                for (const std::uint32_t row : whole) partly[row] = 0;
            }
            // What can't go on after all others, then whole words first, then the open page first, then the best hit. Only when all that has
            // the whole word can't go on, it still comes first and says why: "scar" is not looking for a scarlet shirt
            const bool none_ready = std::none_of(rows_.begin(), rows_.end(), [&](std::uint32_t row) { return !partly[row] && facts[row].tier < late; });
            const auto key = [&](std::uint32_t row) { return (facts[row].tier >= late && (partly[row] || !none_ready)) * 4 + partly[row] * 2 + (everywhere && facts[row].tab != static_cast<std::uint8_t>(q.page)); };
            std::stable_sort(rows_.begin(), rows_.end(), [&](std::uint32_t a, std::uint32_t b) { return key(a) < key(b); });
            std::vector<bool> seen(side.groups.size());
            for (const std::uint32_t row : rows_) {
                const Fact& f = facts[row];
                const bool here = !everywhere || q.tab < 0 || q.tab == f.tab;
                if (here && passes(f, but_colour))
                    colours[f.group] |= 1u << f.colour;
                if (!passes(f, q.only))
                    continue;
                out.pieces += here;
                if (seen[f.group])
                    continue;
                seen[f.group] = true;
                ++tabs[f.tab];
                if (here)
                    first.push_back(row);
            }
        } else {
            for (const std::uint32_t g : one_kind ? l.by_name : l.in_turn) {
                if (one_kind && facts[side.groups[g][0]].kind != kind)
                    continue;
                std::uint32_t start = ~0u;
                for (const std::uint32_t row : side.groups[g]) {
                    const Fact& f = facts[row];
                    if (passes(f, but_colour))
                        colours[g] |= 1u << f.colour;
                    if (!passes(f, q.only))
                        continue;
                    ++out.pieces;
                    if (start == ~0u || f.tier < facts[start].tier)
                        start = row;
                }
                if (start != ~0u)
                    first.push_back(start);
            }
            std::stable_partition(first.begin(), first.end(), [&](std::uint32_t row) { return facts[row].tier < late; });
        }
        for (const std::uint32_t row : first) {
            if (facts[row].tier != late)
                out.last_from = ~std::size_t{0};
            else if (out.last_from == ~std::size_t{0})
                out.last_from = out.items.size();
            out.items.push_back(item_id(q.who, lists_.index.at(row).id));
        }
        if (everywhere)
            for (std::size_t i = 0; i < kPiecePages; ++i)
                out.tabs.push_back({std::string(lists_.index.tab_name(static_cast<items::Tab>(i))), tabs[i]});
        std::array<std::uint32_t, kColourCount + 1> count{};
        for (const std::uint32_t bits : colours)
            for (std::uint32_t c = 1; bits >> c; ++c)
                count[c] += bits >> c & 1;
        for (int c = 1; c <= kColourCount; ++c)
            out.colours.push_back({c, kColours[c - 1].shown, kColours[c - 1].rgb, count[static_cast<std::size_t>(c)]});
        return out;
    }
    // Only somebody Ace offers is named: no child is among them. The others are counted
    std::string wearers(const Meaning& m) const
    {
        std::vector<std::string_view> names;
        std::string_view name;
        for (std::uint32_t n = 0; n < std::min(m.piece.carrier_count, 50u); ++n) {
            const items::Carrier c = lists_.index.carrier(m.row, n);
            if (c.person.empty() || std::find(names.begin(), names.end(), c.person) != names.end())
                continue;
            names.push_back(c.person);
            if (name.empty() && pieces_of_.of_model(c.model) && on_people(c.person))
                name = c.person;
        }
        if (name.empty())
            return {};
        const std::size_t more = names.size() - 1;
        return "Worn by " + std::string(name) + (more ? " and " + std::to_string(more) + (more == 1 ? " other" : " others") : "");
    }
    bool on_people(std::string_view name) const // can the player find somebody of this name there?
    {
        static std::map<std::string, bool, std::less<>> known; // one thread asks, thousands of times for the same few
        const auto [it, fresh] = known.try_emplace(plain(name), false);
        if (fresh)
            for (const Who who : {Who::jason, Who::lucia})
                for (const PersonRow& r : people()[at(who)])
                    it->second = it->second || (plain(r.name).starts_with(it->first) && pieces_of_.offered(*r.person));
        return it->second;
    }
    std::uint32_t people_named(Who who, const std::string& typed) const // every word begins one of the name: "red" is not Fred
    {
        const std::vector<std::string> words = words_of(typed);
        std::uint32_t n = 0;
        for (const PersonRow& r : people()[at(who)]) {
            const std::string name = ' ' + plain(r.name + ' ' + r.also);
            n += pieces_of_.offered(*r.person) && std::all_of(words.begin(), words.end(), [&](const std::string& w) { return name.find(' ' + w) != std::string::npos; });
        }
        return n;
    }
    static std::vector<std::string> words_of(const std::string& typed)
    {
        std::vector<std::string> words(1);
        for (const char c : plain(typed))
            if (c != ' ') words.back() += c;
            else if (!words.back().empty()) words.emplace_back();
        if (words.back().empty()) words.pop_back();
        return words;
    }
    static bool has_all(const std::string& text, const std::vector<std::string>& words)
    {
        return std::all_of(words.begin(), words.end(), [&](const std::string& w) { return text.find(w) != std::string::npos; });
    }
    // Without the hash list nobody is left out here, but then nobody can be put on either.
    std::vector<ItemId> find_people(Who who, const std::string& typed)
    {
        const std::vector<std::string> words = words_of(typed);
        std::vector<ItemId> out;
        for (const PersonRow& r : people()[at(who)])
            if (has_all(r.search, words) && pieces_of_.offered(*r.person))
                out.push_back(item_id(*r.person));
        return out;
    }

    const Lists& lists_;
    const actions::Pieces pieces_of_;       // what can be loaded, and as what it goes on: the same answers as the button
    std::array<std::vector<Fact>, 2> facts_; // by character and row of the index
    std::array<Side, 2> sides_;
    std::vector<std::uint32_t> rows_;       // what a search found
};

std::string sentence(const char* file, bool missing, bool other_version)
{
    const std::string name(file);
    if (missing)
        return name + " is missing. Copy it into the same folder as ace.asi, then restart the game.";
    if (other_version)
        return name + " belongs to another version of Ace. Copy all the Ace files again, then restart the game.";
    return name + " is damaged. Copy it into the folder of ace.asi again, then restart the game.";
}
std::atomic<const Lists*> loaded{nullptr};
} // namespace
std::string take_wearer(std::string& name)
{
    for (const auto& [begin, says] : {std::pair{" (worn by ", "Worn by "}, {" (as on ", "As on "}}) {
        const std::size_t at = name.find(begin), from = at + std::string_view(begin).size();
        if (at == std::string::npos)
            continue;
        std::size_t end = from;
        for (int deep = 1; end < name.size() && (deep += (name[end] == '(') - (name[end] == ')')) > 0; ++end) {}
        std::string who = says + name.substr(from, end - from);
        name.erase(at, end + 1 - at);
        return who;
    }
    return {};
}

ItemId item_id(Who who, std::uint32_t piece) { return kAlways | (who == Who::lucia ? kLuciaBit : 0) | piece; }
ItemId item_id(const swap::Person& person) { return kAlways | kPersonBit | (person.who == swap::Who::Lucia ? kLuciaBit : 0) | joaat(person.id); }
std::optional<Meaning> Lists::meaning(ItemId id) const
{
    Meaning m;
    m.who = id & kLuciaBit ? Who::lucia : Who::jason;
    const auto key = static_cast<std::uint32_t>(id);
    if (!(id & kAlways) || id >> 35)
        return std::nullopt;
    if (id & kPersonBit) {
        m.person = person_of(m.who, key);
        return m.person ? std::optional(m) : std::nullopt;
    }
    const std::int64_t row = index.find(key);
    if (row < 0 || !table.ready() || table.is_child(key))
        return std::nullopt;
    m.row = static_cast<std::uint32_t>(row);
    m.piece = index.at(m.row);
    return m;
}
std::atomic<const PatternDesk*> made_by{nullptr};
namespace {
std::uint32_t made_from(const void*, std::uint32_t id) noexcept
{
    try {
        const PatternDesk* desk = made_by.load(std::memory_order_acquire);
        const auto look = desk ? desk->made(id) : std::nullopt;
        return look ? look->original : 0;
    } catch (...) {
        return 0;
    }
}
} // namespace
const Lists& load_lists(const std::filesystem::path& folder)
{
    static Lists lists;
    static std::once_flag once;
    std::call_once(once, [&] {
        if (const auto e = lists.index.open((folder / "ace-items.bin").c_str()); e != items::Error::none)
            lists.index_problem = sentence("ace-items.bin", e == items::Error::no_file, e == items::Error::wrong_version);
        if (const auto e = lists.table.open((folder / "ace-hash.bin").c_str()); e != hash::FileError::None)
            lists.table_problem = sentence("ace-hash.bin", e == hash::FileError::NoFile, e == hash::FileError::WrongVersion);
        lists.index.set_made(&made_from, nullptr); // now, before any other thread reads them
        lists.table.set_made(&made_from, nullptr);
        loaded = &lists;
    });
    return lists;
}
const Lists* lists_if_loaded() { return loaded; }

std::unique_ptr<Catalog> connect_catalog(const std::filesystem::path& folder) { return std::make_unique<ListCatalog>(folder); }
} // namespace ace
