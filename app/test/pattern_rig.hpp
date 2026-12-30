// The pretend game of maker/ with the clothes the tests of the page Patterns need. Jason: the very pieces of the real tests. Lucia: pieces of her
// own list, drawn like his in the pretend game. It proves Ace's own logic, not the game.
#pragma once
#include "pretend.hpp"

#include "lists.hpp"
#include "pattern_code.hpp"
#include "pattern_rows.hpp"

#include "ace/actions/session.hpp"
#include "ace/maker/maker.hpp"
#include "ace/maker/menu.hpp"
#include "ace/swap/swap.hpp"

namespace rig {
using pretend::World; using pretend::Def; using pretend::Saved;
using ace::NewLook; using ace::Who;
using ace::swap::Kit;
inline constexpr std::uint32_t kPurple = ace::kPurpleCamo, kOtherPurple = 0x0E666096;
inline const ace::Lists* lists = nullptr;
inline ace::patterns::List patterns_;
inline std::unique_ptr<ace::actions::Pieces> pieces;

inline bool covers(std::uint32_t piece, std::uint32_t pattern) { return patterns_.fit(piece, pattern).no == ace::patterns::No::fine; }
inline std::uint32_t id_of(const NewLook& l) { return ace::maker::id_of({.original = l.original, .pattern = l.pattern, .palette = l.palette, .numbers = l.numbers}); }

struct Clothes {
    NewLook vest, vest_other, gloves, pants, color, color_other; // what may be made
    std::uint32_t lender = 0, lender_other = 0;                  // real pieces that have the two palettes
    std::vector<std::pair<std::uint32_t, std::uint32_t>> like;   // hers, and the piece of the pretend game it is drawn like
    std::vector<std::uint32_t> wears;                            // of these she has on from the start
};
inline std::uint32_t lender_of(std::uint32_t palette) // as PatternWork::lender
{
    for (std::uint32_t i = 0; i < lists->index.size(); ++i)
        if (const auto x = lists->index.at(i); x.tab == ace::items::Tab::clothing && !lists->table.is_child(x.id))
            if (const auto is = patterns_.piece(x.id); is.palette == palette && is.no == ace::patterns::No::fine && pieces->can_load(x.id)) return x.id;
    return 0;
}
inline Clothes clothes(Who who)
{
    const auto w = ace::to_swap(who);
    const auto one = [&](std::string_view kind, int skip, bool plain = false, bool worn = false) { // worn: pants the Session knows a slot for, so that it takes them off for others (maker/README.md: two pants)
        for (std::uint32_t i = 0; i < lists->index.size(); ++i)
            if (const auto x = lists->index.at(i); x.tab == ace::items::Tab::clothing && x.kind_name == kind && x.who == ace::items::kLucia && (x.slot || plain) && !x.probably && lists->table.has_drawing_data(x.id) && (!plain || patterns_.colors(x.id).size() > 3) && ace::maker::refuse(lists->table, lists->index, w, {.original = x.id, .pattern = kPurple}, covers).empty()
                && (worn ? lists->table.item_slot(w, x.id) != 0 : ace::can_try(patterns_.fit(x.id, kPurple).level)) && !skip--) return x.id;
        return 0u;
    };
    Clothes c;
    const bool his = who == Who::jason;
    c.vest = {.original = his ? 0x858EAA22 : one("Vests", 0), .pattern = kPurple};
    c.vest_other = {.original = c.vest.original, .pattern = kOtherPurple};
    c.gloves = {.original = his ? 0x3D087751 : one("Gloves", 0), .pattern = kPurple};
    c.pants = {.original = his ? 0x052E6D72 : one("Pants", 0), .pattern = kPurple};
    const std::uint32_t plain = his ? 0x3EB23070 : one("Gloves", 1, true);
    for (const auto& k : patterns_.colors(plain)) { // two with a palette that a real piece can lend
        if (k.level == ace::patterns::Level::has_it) continue;
        NewLook& to = c.color.any() ? c.color_other : c.color;
        if (to.any() || (c.color.any() && c.color.palette == k.palette)) continue;
        if (const std::uint32_t from = lender_of(k.palette)) to = {.original = plain, .palette = k.palette, .numbers = {k.numbers[0], k.numbers[1], k.numbers[2]}}, (&to == &c.color ? c.lender : c.lender_other) = from;
    }
    if (!his) {
        c.like = {{c.vest.original, 0x858EAA22}, {c.gloves.original, 0x3D087751}, {c.pants.original, 0x052E6D72}, {plain, 0x3EB23070}, {one("Shoes", 0), pretend::kMyShoes}, {one("Pants", 0, false, true), pretend::kSaveShorts}, {one("T-shirts and tops", 0), pretend::kMyShirt}};
        for (std::size_t i = 4; i < 7; ++i) c.wears.push_back(c.like[i].first);
    }
    return c;
}
inline void fill_world(World& g, Who who, const Clothes& c)
{
    using namespace pretend;
    g.as_in_the_scan();
    g.live_fills = true; g.anybody = true; g.quiet_let_go = true;
    g.who = ace::to_swap(who);
    for (const auto& [hers, his] : c.like) { Def d = g.files.at(his); d.id = hers; g.files[hers] = std::move(d); }
    for (const auto& [id, palette] : {std::pair{c.lender, c.color.palette}, {c.lender_other, c.color_other.palette}}) if (id && !g.files.contains(id)) { Def d = g.files.at(0x1BD029B3); d.id = id; d.palette = palette; g.files[id] = std::move(d); }
    for (const std::uint32_t id : {c.lender, c.lender_other}) if (id) g.resident.insert(id);
    for (const NewLook& l : {c.vest, c.vest_other, c.gloves, c.pants, c.color, c.color_other}) { g.may_make({l.original, id_of(l), l.pattern, l.palette, l.numbers, true, 0}); g.resident.insert(l.original); }
    for (const auto x : {ace::swap::Who::Lucia, ace::swap::Who::Jason}) // the Session looks for a real face in the save
        for (const Kit k : ace::swap::kits(ace::swap::own_look(x).face)) {
            const auto role = ace::swap::role_of(x, k.id);
            std::uint32_t* to = role == ace::swap::Role::Head ? g.heads : role == ace::swap::Role::Eyes ? g.eyes : nullptr;
            if (!to) continue;
            to[x == ace::swap::Who::Jason ? 1 : 0] = k.id;
            Def d = g.files.at(kMyHead); d.id = k.id; g.files[k.id] = std::move(d); g.resident.insert(k.id);
        }
    for (const std::uint32_t k : c.wears) g.resident.insert(k), g.she_wears.push_back({k});
    g.round_b_save();
}
inline bool on(const World& g, std::uint32_t id) { return std::any_of(g.body().begin(), g.body().end(), [&](Kit k) { return k.id == id; }); }
inline int place(const World& g, std::uint32_t id) { for (int i = 0; i < 23; ++i) if (g.in_place(g.who, i) == id) return i; return -1; }
inline int free_now(const World& g) { int n = 0; for (int i = 2; i < 22; ++i) n += !g.in_place(g.who, i); return n; }
inline void fill(World& g, int leave) // so many places stay free, the others hold something nobody of ours knows
{
    std::vector<int> f;
    for (int i = 2; i < 22; ++i) if (!g.in_place(g.who, i)) f.push_back(i);
    for (std::size_t k = static_cast<std::size_t>(leave); k < f.size(); ++k) { Def d = g.place(g.who, 3); d.id = 0x70000000 + static_cast<std::uint32_t>(f[k]); g.set_place(g.who, f[k], d); }
}
inline std::string outside(const World& g) { const std::string s = g.snapshot(); return s.substr(0, s.find("\nloaded")); }
} // namespace rig
