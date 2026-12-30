// From a typed hash to what goes on. And the names the player reads. Pieces of the item list: pieces.cpp
#include "ops.hpp"
#include "under.hpp"
#include <algorithm>
#include <cstring>

namespace ace::actions {
using hash::Part;

Pick Session::pick(Who who, std::uint32_t id, std::uint32_t version) const
{
    Pick p = under_->pieces.pick(who, id, version);
    ask_game(who, p);
    return p;
}
void Session::ask_game(Who who, Pick& p) const
{
    if (!p.ok() || !p.ask_game) return;
    if (live_.calm() && live_.loaded({p.entry.kit})) under_->pieces.place(who, p, layer_in_game(p.entry.kit));
    else p.problem = "The game has not loaded this, so Ace can't tell where it goes.";
}
// The game's own category of a piece it has loaded, from the piece or the nearest template that has one. The lists have no data of these
hash::Layer Session::layer_in_game(std::uint32_t kit) const
{
    const live::StoredPieces::Chain chain = reader_.before(kit);
    for (const auto& d : chain.all) {
        std::uint32_t category = 0;
        std::memcpy(&category, d.raw.data() + 0x18, sizeof category);
        if (!category) continue;
        return table_.layer_named(category);
    }
    return {};
}

Pick Session::pick_hash(Who who, Part part, std::uint32_t id, std::uint32_t slot, std::uint32_t version, bool anyway) const
{
    Pick p;
    p.custom = true;
    if (under_->pieces.off_limits(id)) { p.problem = Pieces::kOffLimits; return p; } // as on its card, also with "anyway"
    const hash::Check c = table_.check(who, part, hash::hex(id), slot);
    if (!c.can_add(anyway)) {
        const auto lines = hash::sentences(table_, who, c);
        p.problem = c.needs_anyway() && c.part != Part::None ? hash::sentence(table_, who, hash::Error::Unknown, id) : lines.empty() ? "This one can't go on." : lines.back();
        return p;
    }
    if (auto own = under_->pieces.own_place(who, c.part, c.hash, version)) {
        own->custom = true;
        ask_game(who, *own);
        return *own;
    }
    p.entry = hash::entry_from(c);
    p.version = version ? version : swap::kBaseState;
    const bool known = std::find(c.versions.begin(), c.versions.end(), p.version) != c.versions.end();
    if (!known && p.version != swap::kBaseState) p.problem = "This piece doesn't come in that version.";
    if (known) p.entry.state = p.version;
    return p;
}

std::string Session::name(Who who, std::uint32_t kit) const
{
    if (table_.is_child(kit)) return hash::hex(kit);
    if (const std::int64_t row = index_ && index_->ready() ? index_->find(kit) : -1; row >= 0)
        if (const items::Item i = index_->at(static_cast<std::uint32_t>(row)); i.name_from != items::NameFrom::code && !i.name.empty()) return std::string(i.name);
    if (const auto n = table_.name(kit); !n.empty()) return std::string(n);
    if (swap::role_of(who, kit) != swap::Role::None) return swap::kit_word(who, kit);
    return hash::hex(kit);
}
std::string Session::names(Who who, const std::vector<std::uint32_t>& kits, std::size_t most) const
{
    std::vector<std::string> all;
    for (const std::uint32_t k : kits) if (std::string n = name(who, k); std::find(all.begin(), all.end(), n) == all.end()) all.push_back(std::move(n));
    std::string s;
    for (std::size_t i = 0; i < all.size() && i < most; ++i) s += (i ? ", " : "") + all[i];
    if (all.size() > most) s += " and " + std::to_string(all.size() - most) + " more";
    return s;
}

} // namespace ace::actions
