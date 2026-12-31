// The people and the pieces of the lists: see pieces.hpp
#include "ace/actions/pieces.hpp"
#include <algorithm>
#include <set>
#include <utility>

namespace ace::actions {
namespace {
constexpr std::uint32_t kPubicColour = 0xceaa17c8;
constexpr std::uint32_t kHaircut = 0x864b03ae, kColours[] = {0xbc5d1108, 0x435c1aa9, 0x670e0ae9, 0x9b1a6338, 0x83bc550a}; // brows, beard, sideburns, moustache, hair
constexpr std::uint32_t kBeardColours[] = {0x435c1aa9, 0x670e0ae9, 0x9b1a6338};     // beard, sideburns, moustache
// bare skin under the clothes, genitals and what belongs to them, and the bodies of children: never, also when the running game names them
constexpr std::uint32_t kNeverLayers[] = {0xc8bc4e01, 0x560bfb65, 0x2a7a13a4, 0x8c8f5410, 0xb2e7c4a5, kPubicColour, 0x08b8fe19, 0x1804b3c6, 0xae4c493d, 0xa51e4df7};
// Their wardrobes hold a piece that may be a child's. Ace asks for nothing of these people until somebody has looked at them.
// catalog/access.py has the same list (NOT_LOOKED_AT): keep the two the same
constexpr std::uint64_t kNotLookedAt[] = {
    0x81d06b37b96821f6, // cs_catfish: 25fd1f01, a piece with a child's body tag
    0x397adc12ac14eee3, 0x51e85dcde2e476a1, 0x7ca631fedd1f9b70, 0x94d07ef2a436a0d3, 0xc3710a826b814ad4, 0xf78bb15d0a04c78b, // a23818c0, eyes on a list
    // of children's pieces: Prison Guard, Police Dispatch LC, Tourist High, Police Boat KC and Police Ambient LC (all F), m_bil_fun_f_00
};
template <class L, class K> bool among(const L& l, K k) { return std::find(std::begin(l), std::end(l), k) != std::end(l); }
}
using hash::Part;
using hash::Verdict;
using swap::Kit;
using swap::Who;

Pieces::Pieces(const hash::Table& table, const items::Index* index) : table_(table), index_(index)
{
    std::set<std::uint32_t> worn;
    for (const swap::Person& p : swap::people()) {
        bool young = false; // the hash list knows children's pieces that swap/ does not: such a person is never loaded
        std::vector<std::uint32_t> all;
        for (const auto* some : {&p.face, &p.hair, &p.body, &p.outfit, &p.worn, &p.pieces}) for (const Kit k : swap::kits(*some)) { all.push_back(k.id); young = young || table.is_child(k.id); }
        if (young || std::find(std::begin(kNotLookedAt), std::end(kNotLookedAt), p.model_key) != std::end(kNotLookedAt)) { never_.push_back(&p); continue; }
        if (!p.model_key) continue;
        by_model_.emplace(p.model_key, &p);
        worn.insert(all.begin(), all.end());
    }
    for (const swap::Person& p : swap::only_wearers()) if (!among(kNotLookedAt, p.model_key)) if (by_model_.emplace(p.model_key, &p).second) no_page_.push_back(p.model_key); // on no page: they only bring pieces, and never a head
    std::sort(no_page_.begin(), no_page_.end());
    worn_.assign(worn.begin(), worn.end());
    for (const swap::Person& p : swap::people()) if (offered(p) && (p.kind == swap::PersonKind::Own || p.model_key) && !p.has(swap::kPRecipe) && !p.has(swap::kPRawWorn) && (swap::possible_parts(p) & swap::kFace))
        for (const std::uint32_t h : swap::head_ids(p)) {
            const swap::Person*& to = heads_[static_cast<int>(p.who)][h];
            if (!to || p.kind == swap::PersonKind::Own) to = &p; // her own head brings her own face
        }
    if (!index_ || !index_->ready()) return;
    std::map<std::uint8_t, std::map<std::uint32_t, int>> count; // many pieces of the list have no slot of their own: take the one nearly all others of the kind have
    for (std::uint32_t i = 0; i < index_->size(); ++i) if (const items::Item x = index_->at(i); x.tab == items::Tab::clothing && x.slot) ++count[x.kind][x.slot];
    // One rule for all heads: somebody is known to have it, and nobody on the People page has. Whoever has it is then held back, left out or only brings clothes.
    // "may not ask" is the list's word for heads that were only seen in a wardrobe the scan left out: it names no wearer for them (catalog/access.py)
    const auto on_page = [&](std::uint32_t h) { return can_load(h) || heads_[0].contains(h) || heads_[1].contains(h); };
    for (std::uint32_t i = 0; i < index_->size(); ++i) if (const items::Item x = index_->at(i); x.kind_name == "Heads" && !table.is_child(x.id) && (x.carrier_count || x.access == items::Access::may_not_ask) && !on_page(x.id)) off_limits_.push_back(x.id);
    for (const swap::Person* p : never_) for (const std::uint32_t h : swap::head_ids(*p)) if (!table.is_child(h) && !on_page(h)) off_limits_.push_back(h); // also one the list does not have
    std::sort(off_limits_.begin(), off_limits_.end());
    off_limits_.erase(std::unique(off_limits_.begin(), off_limits_.end()), off_limits_.end());
    for (const auto& [kind, slots] : count) {
        int all = 0;
        for (const auto& [slot, n] : slots) all += n;
        for (const auto& [slot, n] : slots) if (n * 10 >= all * 6 && !table_.slot_name(slot).empty()) kind_slot_[kind] = slot;
    }
}
bool Pieces::offered(const swap::Person& p) const { return std::find(never_.begin(), never_.end(), &p) == never_.end(); }
const swap::Person* Pieces::of_model(std::uint64_t model) const { const auto i = by_model_.find(model); return i == by_model_.end() ? nullptr : i->second; }
const swap::Person* Pieces::to_ask(std::uint64_t model, const items::Item& piece) const { return piece.kind_name == "Heads" && std::binary_search(no_page_.begin(), no_page_.end(), model) ? nullptr : of_model(model); }
bool Pieces::off_limits(std::uint32_t kit) const { return std::binary_search(off_limits_.begin(), off_limits_.end(), kit); }
bool Pieces::bare_body(Who who, std::uint32_t kit) const { return table_.is_bare(who, kit) || (!table_.is_own(who, kit) && among(kNeverLayers, table_.layer(kit).id)); }
bool Pieces::can_load(std::uint32_t kit) const
{
    if (table_.is_child(kit)) return false;
    const std::int64_t row = index_ && index_->ready() ? index_->find(kit) : -1;
    if (row < 0) return std::binary_search(worn_.begin(), worn_.end(), kit);
    const items::Item item = index_->at(static_cast<std::uint32_t>(row));
    if (item.access == items::Access::loaded) return true;
    for (std::uint32_t n = 0; item.access == items::Access::can_ask && n < item.carrier_count; ++n) if (to_ask(index_->carrier(static_cast<std::uint32_t>(row), n).model, item)) return true;
    return false;
}

void Pieces::place(Who who, Pick& p, hash::Layer l) const
{
    // Only the running game named it: nothing that a character needs to be whole is replaced on that word alone, and a colour only by a colour
    if (std::exchange(p.ask_game, false) && (l.part == Part::None || hash::must_stay({l.part, p.entry.kit, l.id}) || l.id == kHaircut || (p.colour && !among(kColours, l.id)))) l = {};
    if (!l.id) p.problem = "Ace doesn't know where on the body this goes.";
    else if (among(kNeverLayers, l.id)) p.problem = "This belongs to the bare body. Ace leaves that alone.";
    else if (among(kBeardColours, l.id) && who == Who::Lucia) p.problem = "Only Jason can have a beard.", p.never = true;
    p.entry.part = l.part;
    p.entry.slot = l.many ? 0 : l.id;
}

std::optional<Pick> Pieces::own_place(Who who, Part part, std::uint32_t id, std::uint32_t version) const
{
    if (part < Part::Hair || part > Part::Beard || table_.verdict(who, part, id) != Verdict::Ok || !index_ || !index_->ready() || index_->find(id) < 0) return {};
    Pick p = pick(who, id, version);
    if (p.ok() && !p.ask_game && !hash::is_layer(p.entry.part)) return {};
    return p;
}

Pick Pieces::pick(Who who, std::uint32_t id, std::uint32_t version) const
{
    Pick p;
    const auto no = [&](std::string why, bool never = false) { p.problem = std::move(why); p.never = never; return p; };
    if (table_.is_child(id)) return no(hash::sentence(table_, who, hash::Error::ChildPiece));
    const std::int64_t row = index_ && index_->ready() ? index_->find(id) : -1;
    if (row < 0) return no("This piece is not in Ace's list.");
    const items::Item item = index_->at(static_cast<std::uint32_t>(row));
    const std::string typed = hash::hex(id);
    hash::Check c = table_.check(who, Part::None, typed);
    const auto as = [&](Part part, std::uint32_t slot = 0) { c = table_.check(who, part, typed, slot); };
    const std::string_view kind = item.kind_name;
    if (item.animal || kind == "Animal parts") return no("This is made for an animal. Ace never puts it on.", true);
    if (kind == "Car parts") return no("This is a part for a car. Nobody can wear it.");
    if (item.name.find("Phone Case") != std::string_view::npos) return no("This is a case for the phone. Nobody wears it.", true);
    const bool body = item.tab == items::Tab::body || item.tab == items::Tab::nails || item.tab == items::Tab::other || kind == "Body hair" || kind == "Beard and brow colors"; // by the game's own layers
    if (item.tab == items::Tab::clothing) {
        if (c.verdict != Verdict::Ok || c.part == Part::Piece) { // a few are filed under clothing and are hair or a tattoo to the game
            std::uint32_t slot = item.slot;
            if (!slot) if (const auto usual = kind_slot_.find(item.kind); usual != kind_slot_.end()) slot = usual->second;
            as(Part::Piece, slot);
        }
    } else if (item.tab == items::Tab::hair) {
        if (!body && (c.part == Part::None || c.verdict == Verdict::Unknown)) {
            const Part part = item.kind_name == "Hairstyles" ? Part::Hair : item.kind_name == "Hair colors" ? Part::HairColour : item.kind_name == "Beards" ? Part::Beard : item.kind_name == "Eyebrows" ? Part::Brows : c.part;
            if (part == Part::Beard && who == Who::Lucia) return no("Only Jason can have a beard.", true);
            if (part != Part::None) as(part);
        }
    } else if (item.tab == items::Tab::tattoos) {
        if (c.part == Part::None) as(Part::Tattoo);
    }
    if (body) {
        if (item.who && !(item.who & (who == Who::Lucia ? items::kLucia : items::kJason))) return no(hash::sentence(table_, who, hash::Error::OtherBody), true);
        p.entry.kit = id;
        if (kind == "Heads") { // never alone: the eyes and teeth of another head would stay
            if (off_limits(id)) return no(std::string(kOffLimits));
            const auto h = heads_[static_cast<int>(who)].find(id);
            if (h == heads_[static_cast<int>(who)].end()) return no("Ace knows nobody with this head, so it can't bring the eyes and teeth for it.");
            if (version && version != swap::kBaseState) return no("Ace knows nobody who has this head in that version."); // everybody has theirs in the normal one
            p.person = h->second;
            p.version = swap::kBaseState;
            p.entry.part = Part::Head;
            return p;
        }
        if (const hash::Layer l = table_.layer(id); l.id) place(who, p, l); else p.ask_game = true;
        p.colour = kind == "Beard and brow colors";
        if (!p.problem.empty()) return p;
    } else if (c.part == Part::None || !c.can_add(true)) {
        const auto lines = hash::sentences(table_, who, c);
        return no(lines.empty() ? "Ace can't put this on." : lines.back(), c.verdict == Verdict::OtherBody || c.known.what == hash::What::Item);
    }
    if (!body) p.entry = hash::entry_from(c);
    // the version: the item list knows more of them than hash/ does
    const std::span<const std::uint32_t> states(item.states, item.state_count);
    const auto in = [](std::span<const std::uint32_t> l, std::uint32_t s) { return std::find(l.begin(), l.end(), s) != l.end(); };
    p.version = version ? version : states.empty() || (in(states, swap::kBaseState) && !body) ? swap::kBaseState : states[0]; // the first one is the one people wear
    if (!version && kind == "Grills" && states.size() == 2) p.version = states[states[0] == swap::kBaseState]; // of these, the saves only ever have the other one
    if (!in(states, p.version) && !in(c.versions, p.version) && p.version != swap::kBaseState) return no("This piece doesn't come in that version.");
    if (in(c.versions, p.version)) p.entry.state = p.version; // the base too: else a piece that is on in another version would keep that
    return p;
}

} // namespace ace::actions
