// The custom hash page's questions, answered by hash/. Reads only: nothing here can change a character.
#include "lists.hpp"

#include "ace/hash/live.hpp"

#include <algorithm>

namespace ace {
namespace {
const char* shape_of(HashPart part, std::string_view slot)
{
    switch (part) {
    case HashPart::face: return "person";
    case HashPart::hair: return "hair";
    case HashPart::hair_colour: case HashPart::skin: return "drop";
    case HashPart::brows: return "brows";
    case HashPart::beard: return "beard";
    case HashPart::clothing: break;
    default: return "ink";
    }
    static constexpr struct { std::string_view slot; const char* shape; } shapes[] = {
        {"Shirt", "jacket"}, {"Jacket", "jacket"}, {"Sweater or hoodie", "jacket"}, {"Trousers, shorts or skirt", "pants"}, {"Shoes", "shoe"}, {"Socks", "sock"},
        {"Hat", "cap"}, {"Mask", "mask"}, {"Glasses", "glasses"}, {"Watch", "watch"}, {"Bracelet", "ring"}, {"Necklace", "chain"}, {"Earrings", "ring"},
        {"Bra or bikini top", "bra"}, {"Underwear", "briefs"}, {"Swimsuit", "swimsuit"}, {"Bag", "bag"}};
    for (const auto& s : shapes)
        if (s.slot == slot)
            return s.shape;
    return "tee";
}
std::string version_name(const hash::Table& table, std::uint32_t piece, std::uint32_t version)
{
    const std::string name(table.version_name(piece, version));
    return !name.empty() ? name : version == swap::kBaseState ? "Base" : hash::hex(version);
}
} // namespace

const char* shape_of(std::string_view kind)
{
    static constexpr struct { std::string_view kind; const char* shape; } shapes[] = {
        {"T-shirts and tops", "tee"}, {"Shirts", "jacket"}, {"Sweatshirts", "jacket"}, {"Hoodies", "jacket"}, {"Jackets and coats", "jacket"}, {"Vests", "vest"},
        {"Dresses and jumpsuits", "dress"}, {"Coveralls", "jacket"}, {"Pants", "pants"}, {"Shorts", "shorts"}, {"Skirts", "skirt"}, {"Leggings", "pants"},
        {"Bras and bikini tops", "bra"}, {"Underwear and bikini bottoms", "briefs"}, {"Swimsuits and bodysuits", "swimsuit"}, {"Shoes", "shoe"}, {"Socks", "sock"},
        {"Hats and caps", "cap"}, {"Helmets", "helmet"}, {"Masks", "mask"}, {"Glasses", "glasses"}, {"Headphones", "headphones"}, {"Necklaces and chains", "chain"},
        {"Watches", "watch"}, {"Bracelets", "ring"}, {"Rings", "ring"}, {"Gloves", "glove"}, {"Bags", "bag"}, {"Body armor", "vest"}, {"Outfits and uniforms", "jacket"},
        {"Accessories", "chain"}, {"Hairstyles", "hair"}, {"Hair colors", "drop"}, {"Beards", "beard"}, {"Beard and brow colors", "drop"}, {"Eyebrows", "brows"},
        {"Eyelashes", "brows"}, {"Body hair", "beard"}, {"Body hair colors", "drop"}, {"Piercings and earrings", "ring"}, {"Skin tones", "drop"}, {"Make-up", "drop"}, {"Fingernails", "polish"}, {"Toenails", "foot"},
        {"Heads", "person"}, {"Eyes", "eye"}, {"Teeth", "mouth"}, {"Grills", "mouth"}, {"Body parts", "person"}, {"Body shape", "person"}, {"Skin details", "person"}};
    for (const auto& s : shapes)
        if (s.kind == kind)
            return s.shape;
    return "ink";
}
// The racer jacket: saved and still on after a restart, twice. But its normal stored copy lacks the hide masks of its template
constexpr std::uint32_t kShirtShows = 0x4c919e47;
Promise promise(const items::Item& piece)
{
    static constexpr Saves of[] = {Saves::itself, Saves::should, Saves::uses_place, Saves::untested, Saves::cannot}; // by items::Label
    static_assert(static_cast<int>(items::Label::saves) == 0 && static_cast<int>(items::Label::should_save) == 1 && static_cast<int>(items::Label::uses_place) == 2 &&
                  static_cast<int>(items::Label::untested) == 3 && static_cast<int>(items::Label::cannot) == 4);
    // Only these say no more than "it needs a place" and "nobody has tried it"
    const bool only_place = piece.reason == "needs_place" || piece.reason == "loaded_once", untested = piece.label == items::Label::untested;
    return {of[static_cast<std::size_t>(piece.label)], std::string(piece.reason_text), !untested || only_place ? std::string()
            : piece.reason == "needs_place_masks" ? "It has its storage place. It may look wrong after a reload. Not tested yet." : std::string(piece.reason_text),
            piece.id == kShirtShows ? "A thick shirt can show through it after loading: wear a thin one or none." : std::string()};
}
bool comes_off(const Lists& lists, std::uint32_t piece) { return hash::worn_place(&lists.index, lists.table, piece) >= 0; }
Promise promise(const Lists& lists, const items::Item& piece)
{
    Promise p = promise(piece);
    if (p.saves == Saves::cannot || !comes_off(lists, piece.id))
        return p;
    const bool tested = p.saves == Saves::itself || p.saves == Saves::uses_place;
    return {Saves::again, std::string("After loading, put it on again in the items menu. It uses no storage place.") + (tested ? "" : " Not tested yet.")};
}
std::vector<std::uint32_t> versions_of(const items::Item& piece)
{
    std::vector<std::uint32_t> out(piece.states, piece.states + piece.state_count);
    if (const auto base = std::find(out.begin(), out.end(), items::kBaseState); base != out.end())
        std::rotate(out.begin(), base, base + 1);
    return out;
}
std::vector<std::uint32_t> versions_of(const Lists& lists, std::uint32_t piece)
{
    const auto all = lists.table.versions(piece);
    std::vector<std::uint32_t> out(all.begin(), all.end());
    if (const std::int64_t row = lists.index.find(piece); row >= 0)
        if (auto card = versions_of(lists.index.at(static_cast<std::uint32_t>(row))); std::is_permutation(card.begin(), card.end(), out.begin(), out.end()))
            return card;
    if (const auto base = std::find(out.begin(), out.end(), swap::kBaseState); base != out.end())
        std::rotate(out.begin(), base, base + 1);
    return out;
}
ByHash by_hash(const Lists& lists, Who who, std::uint32_t piece)
{
    const hash::Check c = lists.table.check(to_swap(who), hash::Part::None, hash::hex(piece));
    const std::int64_t row = lists.index.find(piece);
    const items::Item item = row < 0 ? items::Item{} : lists.index.at(static_cast<std::uint32_t>(row));
    const bool other = item.kind_name == "Heads" && c.can_add(false) && c.part != hash::Part::Head; // a head that the game keeps with the hair colors: Pieces::own_place refuses it
    if ((c.can_add(false) || c.needs_anyway()) && item.reason != "car_part" && !other) // as check_hash below
        return ByHash::custom;
    return item.id && !item.animal && (!item.who || item.who & (who == Who::lucia ? items::kLucia : items::kJason)) ? ByHash::search : ByHash::no;
}
HashPage hash_page(const Lists& lists)
{
    HashPage page;
    page.connected = true;
    page.problem = lists.table_problem;
    page.slots.push_back({0, "No slot, beside the clothes"});
    for (std::uint32_t i = 0; i < lists.table.slot_count(); ++i) {
        const hash::Slot slot = lists.table.slot(i);
        page.slots.push_back({slot.id, std::string(slot.name)});
    }
    return page;
}

HashAnswer check_hash(const Lists& lists, const HashQuestion& q)
{
    HashAnswer a{.of = q};
    const hash::Table& table = lists.table;
    if (!table.ready()) {
        a.says = lists.table_problem;
        return a;
    }
    const std::size_t begin = q.typed.find_first_not_of(" \t\r\n");
    const std::string_view typed = begin == std::string::npos ? std::string_view{} : std::string_view(q.typed).substr(begin);
    if (typed.empty()) {
        a.says = "Paste a hash first.";
        return a;
    }
    if (typed.size() > 4 && (typed[0] | 32) == 'n' && (typed[1] | 32) == 'p' && (typed[2] | 32) == 'c' && typed[3] == '.') {
        a.says = "This is an NPC code, not a hash. Press People, then Paste NPC code.";
        return a;
    }
    // "SG2-..." reads as a name the game could hash, but nobody means that
    const auto is_digit = [&](std::size_t i) { return i < typed.size() && typed[i] >= '0' && typed[i] <= '9'; };
    if (typed.size() > 3 && (typed[0] | 32) == 's' && (typed[1] | 32) == 'g') {
        const std::size_t digit = (typed[2] | 32) == 'v' ? 3u : 2u;
        if (is_digit(digit) && digit + 1 < typed.size() && typed[digit + 1] == '-') {
            a.says = "This is a SaveGarage code, not a hash. Paste it into the line at the bottom.";
            return a;
        }
    }
    const swap::Who who = to_swap(q.who);
    hash::Check c = table.check(who, q.choose ? hash::Part::None : to_hash(q.part), typed, q.choose ? 0 : q.slot); // a new hash: not the slot of the one before, it would push that one out
    if (q.choose && c.hash && c.part == hash::Part::None && !c.child && !c.version_code && q.part != HashPart::none && hash::offered(who, to_hash(q.part)))
        c = table.check(who, to_hash(q.part), typed, q.slot); // Ace can't tell: take the part the player has picked
    for (const std::string& s : hash::sentences(table, who, c))
        a.says += (a.says.empty() ? "" : " ") + s;
    a.hash = c.hash;
    if (!c.hash)
        return a;
    const std::int64_t row = lists.index.find(c.hash);
    const items::Item piece = row < 0 ? items::Item{} : lists.index.at(static_cast<std::uint32_t>(row));
    const bool car_part = piece.reason == "car_part"; // hash/ only knows that it doesn't know it
    a.good = c.can_add(false) && !car_part;
    a.needs_anyway = c.needs_anyway() && !car_part;
    if (car_part)
        a.says = std::string(piece.reason_text);
    a.part = from_hash(c.part);
    a.slot = c.slot;
    if (c.part == hash::Part::Piece) { // some garments have their slot from the game, whatever is asked for
        const std::uint32_t one = table.slot(0).id, two = table.slot(1).id;
        a.slot_fixed = table.piece_slot(c.hash, one) != one || table.piece_slot(c.hash, two) != two;
    }
    if (a.good || a.needs_anyway) {
        const std::vector<std::uint32_t> versions = versions_of(lists, c.hash);
        a.version = versions.size();
        for (std::size_t i = 0; i < versions.size(); ++i) {
            a.versions.push_back({versions[i], version_name(table, c.hash, versions[i])});
            if (versions[i] == (c.line_state ? c.line_state : swap::kBaseState))
                a.version = i;
        }
        if (a.version == versions.size())
            a.version = 0;
    }

    if (!c.child) // a child's piece gets no name; otherwise the name the lists show
        a.name = std::string(c.hash != hash::kBodyPiercings && piece.id && piece.name_from != items::NameFrom::code ? piece.name : c.name);
    static constexpr std::string_view unknown = "Ace doesn't know this hash, so it can't check that it fits.";
    if (const std::size_t at = a.says.find(unknown); at != std::string::npos && !a.name.empty()) // under a name that would be odd
        a.says.replace(at, unknown.size(), std::string("Ace can't check that it fits ") + (q.who == Who::lucia ? "Lucia." : "Jason."));
    a.shape = shape_of(a.part, table.slot_name(c.slot));
    // The label belongs to the piece as the item list knows it, and to the character it was seen on.
    if (c.child || c.version_code || (!a.good && !a.needs_anyway)) {
        a.note = "This one can't go on.";
    } else if (a.good && piece.id && (!piece.who || piece.who & (q.who == Who::lucia ? items::kLucia : items::kJason))) {
        Promise p = promise(lists, piece);
        a.saves = p.saves;
        a.note_placed = std::move(p.placed);
        a.note = std::move(p.says);
    } else if (piece.id && piece.label == items::Label::cannot) { // it may be tried, but the label stays the one of the lists
        a.saves = Saves::cannot;
        a.note = std::string(piece.reason_text) + " Keep a copy of your save.";
    } else {
        a.note = "It may not show, show wrongly, or make the character load oddly. Keep a copy of your save.";
        if (c.part == hash::Part::Piece && comes_off(lists, c.hash)) {
            a.saves = Saves::again;
            a.note += " After loading, put it on again in the items menu.";
        }
    }
    return a;
}

} // namespace ace
