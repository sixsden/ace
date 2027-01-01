#include "ace/maker/menu.hpp"
#include "ace/maker/irises.hpp"
#include "ace/hash/live.hpp"
#include <algorithm>
#include <set>

namespace ace::maker {
namespace {
// 3cb0712c, 92501c6a, 5c535057: marked, the game keeps no copy. 39fc8baa, aa9decef: named there as no good start either
constexpr uint32_t kNot[]{0x3cb0712c, 0x92501c6a, 0x5c535057, 0x39fc8baa, 0xaa9decef};
constexpr std::size_t kMost = 24;
// Numbers the scan of the running game has and the item list does not: templates, parts of held-back people and the like. Sorted (make_numbers.py)
constexpr uint32_t kScan[]{
#include "scan_numbers.inc"
};
bool of_the_game(const hash::Table& table, const items::Index& index, uint32_t id)
{
    if (const auto row = index.find(id); row >= 0 && index.at(static_cast<uint32_t>(row)).id != id) return false; // the index answers for a made piece with its original
    return index.find(id) >= 0 || table.known(Who::Lucia, id).known || table.known(Who::Jason, id).known || table.has_drawing_data(id) || table.is_child(id) || table.is_version(id) || std::binary_search(std::begin(kScan), std::end(kScan), id);
}
items::Item item(const items::Index& index, uint32_t id) { const auto row = index.find(id); return row < 0 ? items::Item{} : index.at(static_cast<uint32_t>(row)); }
constexpr const char* kEyesKind = "Eyes";
bool fits(const items::Item& i, Who who) { return !i.who || (i.who & (who == Who::Jason ? items::kJason : items::kLucia)); }
const char* for_the_other(Who who) { return who == Who::Jason ? "This piece only fits Lucia." : "This piece only fits Jason."; }
// The eyeball stays, so any pair that is on can have any iris the game has
std::string refuse_eyes(const hash::Table& table, const items::Item& i, Who who, const Choice& c)
{
    if (i.kind_name != kEyesKind || i.animal || table.layer(c.original).id != kEyes) return "Only eyes can get an eye color.";
    if (!iris(c.picture)) return "Ace doesn't know this eye color.";
    return fits(i, who) ? "" : for_the_other(who);
}
} // namespace

bool is_underwear(const items::Item& i) { return i.kind_name == "Underwear and bikini bottoms" || i.kind_name == "Bras and bikini tops" || i.kind_name == "Swimsuits and bodysuits"; }

std::string refuse(const hash::Table& table, const items::Index& index, Who who, const Choice& c, const Covers& covers)
{
    if (table.is_child(c.original) || table.is_child(c.lender)) return "This piece belongs to a child. Ace never uses those.";
    const items::Item i = item(index, c.original);
    if (!i.id) return "This piece is not in Ace's list, so it can't get a new look.";
    if (i.id != c.original) return "Ace made this piece itself. Start from the piece it was made from.";
    if (c.picture) return refuse_eyes(table, i, who, c);
    if (i.tab != items::Tab::clothing || i.animal || i.kind_name == "Car parts") return "Only clothes can get a new look.";
    const int place = hash::worn_place(&index, table, c.original);
    if (place == 0 || i.kind_name == "Hats and caps") return "Hats can't get a new look: the game moves a hat between storage places by itself.";
    if (place == 1 || i.kind_name == "Glasses") return "Glasses can't get a new look: the game moves them between storage places by itself.";
    if (place == 22 || i.kind_name == "Headphones") return "Headphones can't get a new look: the game moves them between storage places by itself.";
    if (i.kind_name == "Masks") return "Masks can't get a new look: the game handles them by itself.";
    if (table.is_bare(who, c.original)) return "This belongs to the bare body. Ace leaves that alone.";
    if (!fits(i, who)) return for_the_other(who);
    if (std::find(std::begin(kNot), std::end(kNot), c.original) != std::end(kNot)) return "The game never keeps copies of this piece, so it can't get a new look.";
    if (c.pattern && is_underwear(i) && !(covers && covers(c.original, c.pattern))) return "Underwear only takes patterns the game uses on underwear.";
    return {};
}

WholeCopies::Options whole_options(const hash::Table& table, const items::Index& index, std::function<void(const std::string&)> log)
{
    WholeCopies::Options o;
    o.log = std::move(log);
    o.wanted = [&](uint32_t id) {
        const items::Item i = item(index, id);
        if (i.id != id || !id || i.tab != items::Tab::clothing || i.animal || table.is_child(id)) return false;
        for (const char* by_itself : {"Hats and caps", "Glasses", "Headphones", "Masks", "Car parts"}) if (i.kind_name == by_itself) return false;
        return true;
    };
    // a number that Ace gave to a piece of its own is refused too: the index knows it
    o.of_the_game = [&](uint32_t id) { return index.find(id) >= 0 || of_the_game(table, index, id); };
    return o;
}

Options options(const hash::Table& table, const items::Index& index, const actions::Pieces& pieces, Covers covers)
{
    Options o;
    o.refuse = [&table, &index, covers = std::move(covers)](Who who, const Choice& c) { return refuse(table, index, who, c, covers); };
    o.of_the_game = [&](uint32_t id) { return of_the_game(table, index, id); };
    o.originals = [&](const std::function<bool(uint32_t)>& f) { for (uint32_t i = 0; i < index.size(); ++i) if (const items::Item x = index.at(i); (x.tab == items::Tab::clothing || x.kind_name == kEyesKind) && f(x.id)) return; };
    // as in actions/src/under.cpp: people of swap/ first, then those the item list knows, and never anybody Ace does not know to be an adult
    o.wearers = [&](Who who, uint32_t kit) {
        std::vector<Wearer> sure, first;
        if (table.is_child(kit)) return sure;
        std::set<std::uint64_t> once;
        if (const auto row = index.find(kit); row >= 0) for (uint32_t n = 0; n < index.at(static_cast<uint32_t>(row)).carrier_count && n < actions::Pieces::kCarriers && sure.size() + first.size() < kMost; ++n) {
            const items::Carrier a = index.carrier(static_cast<uint32_t>(row), n);
            const swap::Person* p = pieces.of_model(a.model);
            if (!p) continue;
            if (a.outfit_is == items::OutfitIs::known && a.outfit) sure.push_back({p, a.outfit});
            if (once.insert(a.model).second) first.push_back({p, 0});
        }
        for (const Who w : {who, who == Who::Lucia ? Who::Jason : Who::Lucia}) for (const swap::Person* p : swap::people_with_kit(w, kit)) if (p->model_key && pieces.offered(*p) && once.insert(p->model_key).second) first.push_back({p, 0});
        sure.insert(sure.end(), first.begin(), first.end());
        return sure;
    };
    return o;
}
} // namespace ace::maker
