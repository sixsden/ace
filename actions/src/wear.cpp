// Everything a character has on, read from the game and not from what Ace remembers, and how any of it comes off so that it
// stays off: out of every outfit that holds the look and out of the outfit worn. Saved outfits are never touched.
//
// Nobody is left with a hole. Hair, brows, lashes, beard and nails of somebody else give way to the character's own. Where
// clothes come off and nothing that surely covers is left, underwear goes on. The game's own bare pieces never count.
#include "ops.hpp"
#include "under.hpp"

namespace ace::actions {

namespace {
constexpr int kLower = 1, kChest = 2;
constexpr std::uint32_t kBare[] = {0x5de8bb60, 0xc0c41438, 0xcea5ad51, 0xde83cfed}; // the game's Nudist pieces and a G-string
constexpr std::uint32_t kBriefs = 0xf5434f36, kBra = 0x39d4343a, kBoxers = 0x6afb626b; // in the game's own outfits, always loaded
constexpr std::uint32_t kHerNails = 0x70dae552;                                      // her natural toenails, in every look the game gives Lucia
constexpr std::uint32_t kFingers = 0xb7f3eca1, kToes = 0xc9469a2b;                   // two layers. Natural fingernails are part of the hand: there is no piece for them
// more of what the game itself puts into every look: nobody knows what they do, so they stay
constexpr std::uint32_t kGiven[] = {0x343c3d48, 0x1058a252, 0x49400ca6, 0x6f26d753, 0x76978833, 0x7d49e472, 0xc8c73da0, 0x5d08bce5, 0xb2024167};
constexpr std::int64_t kLookAgain = 10'000;
constexpr std::string_view kOpen[] = {"Jackets and coats", "Shirts", "Hoodies", "Vests", "Body armor"}; // may be worn open
template <class L> bool among(const L& l, std::uint32_t k) { return std::find(std::begin(l), std::end(l), k) != std::end(l); }
bool one_of(std::string_view s, std::initializer_list<std::string_view> l) { return std::find(l.begin(), l.end(), s) != l.end(); }
KitList own_kits(Who who)
{
    const swap::Person& p = swap::own_look(who);
    KitList l;
    for (const auto* some : {&p.face, &p.hair, &p.body}) for (const Kit k : swap::kits(*some)) l.push_back(k);
    return l;
}
const KitList& own_of(Who who) { static const KitList l[2] = {own_kits(Who::Lucia), own_kits(Who::Jason)}; return l[static_cast<int>(who)]; }
} // namespace

items::Item Session::item(std::uint32_t kit) const
{
    const std::int64_t row = index_ && index_->ready() && !table_.is_child(kit) ? index_->find(kit) : -1; // a child's piece is never looked up: only its hash is shown
    return row < 0 ? items::Item{} : index_->at(static_cast<std::uint32_t>(row));
}
bool Session::of_a_person(Who who, std::uint32_t kit) const
{
    const auto [i, fresh] = of_a_person_.try_emplace({who, kit});
    if (fresh) i->second = !swap::people_with_kit(who, kit).empty();
    return i->second;
}
bool Session::can_bring(Who who, std::uint32_t kit) const
{
    return table_.is_own(who, kit) || under_->pieces.can_load(kit);
}

// The lists never change while Ace runs, and one plan asks this hundreds of times
Session::Sort Session::sort_of(Who who, std::uint32_t kit) const
{
    if (const auto i = sort_of_.find({who, kit}); i != sort_of_.end()) return i->second;
    const Sort s = find_sort(who, kit);
    if (s == Sort::Unknown) return s; // a piece Ace has made may be known a moment later
    sort_of_.emplace(std::pair{who, kit}, s);
    return s;
}
Session::Sort Session::find_sort(Who who, std::uint32_t kit) const
{
    using swap::Role;
    if (table_.is_child(kit)) return Sort::Unknown;
    const items::Item i = item(kit);
    const std::string_view kind = i.kind_name;
    switch (swap::role_of(who, kit)) {
    case Role::Head: case Role::Eyes: case Role::EyeCaps: case Role::Teeth: case Role::Hands: case Role::Feet: case Role::Build: case Role::Shape: case Role::Complexion: case Role::SkinSet: return Sort::Fixed;
    case Role::Brows: return kind == "Beards" ? Sort::Beard : Sort::Brows;
    case Role::Lashes: return Sort::Lashes;
    case Role::Hair: return Sort::Hair;
    case Role::HairColour: return Sort::HairColour;
    case Role::Tattoo: return kind == "Shop tattoos" ? Sort::ShopTattoo : Sort::Tattoo;
    default: break;
    }
    if (table_.is_head(who, kit) || one_of(kind, {"Heads", "Eyes", "Teeth", "Body parts", "Body shape", "Skin tones"})) return Sort::Fixed;
    if (kind == "Underwear and bikini bottoms" || kind == "Bras and bikini tops") return Sort::Underwear;
    // "Accessories" can be anything: harnesses, sleeves
    if (one_of(kind, {"Bags", "Bracelets", "Glasses", "Gloves", "Hats and caps", "Headphones", "Helmets", "Masks", "Necklaces and chains", "Rings", "Shoes", "Socks", "Watches"})) return Sort::Accessory;
    if (i.tab == items::Tab::clothing && i.id) return Sort::Garment;
    if (kind == "Hairstyles") return Sort::Hair;
    if (kind == "Hair colors" || kind == "Beard and brow colors") return Sort::HairColour;
    if (kind == "Beards") return Sort::Beard;
    if (kind == "Eyebrows") return Sort::Brows;
    if (kind == "Eyelashes") return Sort::Lashes;
    if (kind == "Body hair") return Sort::BodyHair;
    if (kind == "Body hair colors") return Sort::Skin;
    if (kind == "Shop tattoos") return Sort::ShopTattoo;
    if (kind == "Other tattoos") return Sort::Tattoo;
    if (kind == "Make-up") return Sort::MakeUp;
    if (one_of(kind, {"Fingernails", "Toenails"})) return Sort::Nails;
    if (kind == "Piercings and earrings" || kind == "Grills") return Sort::Piercing;
    if (kind == "Skin details") return Sort::Skin;
    const hash::Where w = table_.where(kit); // not in the list, but the game's files say where it goes
    if (w.found) switch (w.part) {
    case hash::Part::Head: case hash::Part::Skin: return Sort::Fixed;
    case hash::Part::Hair: return Sort::Hair;
    case hash::Part::HairColour: return Sort::HairColour;
    case hash::Part::Brows: return Sort::Brows;
    case hash::Part::Beard: return Sort::Beard;
    case hash::Part::Overlay: return Sort::MakeUp;
    case hash::Part::Tattoo: return Sort::Tattoo;
    case hash::Part::Piece: return w.slot ? Sort::Garment : Sort::Unknown;
    default: break;
    }
    return Sort::Unknown;
}

// Something the player can take off in the game itself. Underwear can't come off there
bool Session::can_go(Sort sort) { return sort != Sort::Fixed && sort != Sort::Hair && sort != Sort::HairColour && sort != Sort::Brows && sort != Sort::Beard && sort != Sort::Lashes && sort != Sort::Underwear && sort != Sort::BodyHair && sort != Sort::Skin; }

// The reason is short, and says how to change it
std::string Session::stays(Who who, std::uint32_t kit, bool mine) const
{
    const bool her = who == Who::Lucia;
    const auto look = [&](const char* what) { return std::string(what) + " Pick another person in People."; };
    if (mine) return {}; // what was there before comes back
    const bool given = among(kGiven, kit), own = holds(own_of(who), kit);
    switch (sort_of(who, kit)) {
    case Sort::Fixed: {
        if (foreign_head(who, kit)) return {}; // the own face comes back, see remove()
        const swap::Role r = swap::role_of(who, kit);
        return look(r == swap::Role::Head ? "The head can't come off." : r == swap::Role::Eyes || r == swap::Role::EyeCaps ? "Eyes can't come off." : r == swap::Role::Teeth ? "Teeth can't come off."
                    : r == swap::Role::Hands ? "Hands can't come off." : r == swap::Role::Feet ? "Feet can't come off." : "This is the body itself.");
    }
    case Sort::Underwear: return "Underwear stays on. Pick another one in Clothing.";
    case Sort::Hair: return own || !of_a_person(who, kit) || table_.is_own(who, kit) ? "This is " + std::string(her ? "her" : "his") + " own haircut. Pick another one in Hair." : "";
    case Sort::HairColour: return "The color changes with the hair. Pick another one in Hair.";
    case Sort::Brows: return own || !of_a_person(who, kit) || table_.is_own(who, kit) ? "Brows can't be left out. Pick others in Hair." : "";
    case Sort::Beard: return own || !of_a_person(who, kit) || table_.is_own(who, kit) ? "This is his own beard. Pick another one in Hair." : "";
    case Sort::Lashes: return own || given || table_.is_own(who, kit) ? look("Lashes can't be left out.") : "";
    case Sort::BodyHair: return "Pick another one in Hair.";
    case Sort::Nails: return kit == kHerNails ? "These are her natural toenails." : "";
    case Sort::Skin: return own ? look("This is part of the skin.") : "";
    case Sort::Unknown: case Sort::MakeUp:
        if (own) return look("This is part of the skin.");
        if (given) return std::string("The game itself puts this on ") + name_of(who) + ". Ace doesn't know what for, so it stays.";
        return {};
    default: return {};
    }
}

// ---- stored, and not on ---------------------------------------------------------------------------------------------------------
// The game keeps a copy of every hat, glasses and headphones on the wheel that it does not know by itself. No outfit has them, so no other
// page shows them, and Ace never took such a place by itself: it can't know if the player still wants them. Here the player says so
bool Session::is_spare(const State& s, int place) const
{
    const std::uint32_t k = s.places[static_cast<std::size_t>(place)];
    return k && !worn_place(place) && !is_worn(s, k) && !in_outfits(s, k);
}
State Session::under_mine(const State& s) const
{
    const Here& here = here_[static_cast<int>(s.who)];
    return here.has_base ? without(s, mine_on(here, s), &here.base) : s;
}
// One that was never made is empty: Under::read_state()
bool Session::may_need(const State& s) const
{
    const Here& here = here_[static_cast<int>(s.who)];
    return std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) {
        const auto* b = here.has_base ? here.base.find(r.slot) : nullptr;
        return !r.readable && (!b || (b->readable && !b->kits.empty()));
    });
}
std::string Session::spare_stays(const State& s, const State& base, std::uint32_t kit) const
{
    const int o = 1 - static_cast<int>(s.who);
    if (!seen_ok_[o]) return "Wait a moment. Ace is reading the outfits.";
    if (may_need(s)) return "One of the outfits can't be read, and it may need this.";
    if (holds(wanted_back(s.who), kit)) return "This came off after the last load. Ace keeps it, so that it can go back on.";
    if (!holds_place(seen_[o], kit)) { // then the other one has only this place, if it is needed there
        const Who other = seen_[o].who;
        if (in_outfits(seen_[o], kit)) return std::string(name_of(other)) + " wears it too, and needs this place.";
        if (may_need(seen_[o])) return std::string("One of ") + name_of(other) + "'s outfits can't be read, and it may need this.";
        if (holds(wanted_back(other), kit) || in_outfits(under_mine(seen_[o]), kit)) return std::string(name_of(other)) + " may get this back, and needs this place then.";
    }
    if (in_outfits(base, kit)) return "Something you put on with Ace is there instead. This comes back when you take that off.";
    if (table_.is_made(kit)) return "Ace made this, and gives the place away when something else needs it.";
    if (swap::is_core(s.who, kit)) return "This belongs to a face. Ace gives the place away when another look needs it.";
    return {};
}

std::vector<std::uint32_t> Session::only_freed(const Step& s) const
{
    const State &was = s.before.state, is = s.own_end();
    std::vector<std::uint32_t> l;
    if (was.active != is.active || was.records.size() != is.records.size()) return l;
    for (const auto& r : was.records) if (const auto* x = is.find(r.slot); !x || x->kits != r.kits) return l;
    for (std::size_t i = 0; i < was.places.size(); ++i) if (!worn_place(static_cast<int>(i)) && is.places[i] && is.places[i] != was.places[i]) return l; // something else went there
    for (std::size_t i = 0; i < was.places.size(); ++i) if (const std::uint32_t k = was.places[i]; k && !worn_place(static_cast<int>(i)) && !holds_place(is, k) && !in_outfits(was, k)) add(l, k);
    return l;
}

// ---- on, and can it go ------------------------------------------------------------------------------------------------------------
bool Session::only_worn(const State& s, std::uint32_t kit) const { return (is_worn(s, kit) || under_->worn_place(kit) >= 0) && !holds(screen_lists(s), kit); }
// A bra under another one, or briefs under trousers, leave nobody bare. But not out of the look itself: every outfit counts on that
std::string Session::why_on(const State& s, std::uint32_t kit, bool mine) const
{
    std::string why = stays(s.who, kit, mine);
    if (why.empty() || sort_of(s.who, kit) != Sort::Underwear) return why;
    for (const std::uint32_t slot : swap::look_records(s)) if (holds(s.find(slot)->kits, kit)) return "This underwear is part of the look itself, so it stays. Pick another one in Clothing.";
    int parts = covers(kit);
    if (!parts) parts = s.who == Who::Lucia ? kLower | kChest : kLower;
    for (const Kit k : screen_lists(s)) if (k.id != kit) parts &= ~covers(k.id);
    return parts ? "Underwear stays on while nothing else covers " + std::string(s.who == Who::Lucia ? "her" : "him") + ". Pick another one in Clothing." : "";
}

// ---- nobody is bare ---------------------------------------------------------------------------------------------------------
int Session::covers(std::uint32_t kit, bool guess) const
{
    if (among(kBare, kit) || table_.is_child(kit) || (!guess && holds(not_shown_, kit))) return 0;
    const items::Item i = item(kit);
    if ((i.probably && !guess) || among(kGiven, kit)) return 0; // a guess, or a piece that is always there
    if (i.name.find("Story Piece") != std::string_view::npos || i.name.find("Nudist") != std::string_view::npos) return 0;
    if (one_of(i.kind_name, {"Coveralls", "Dresses and jumpsuits", "Swimsuits and bodysuits"})) return kLower | kChest;
    if (one_of(i.kind_name, {"Pants", "Shorts", "Skirts", "Leggings", "Underwear and bikini bottoms"})) return kLower;
    if (one_of(i.kind_name, {"T-shirts and tops", "Sweatshirts", "Bras and bikini tops"})) return i.slot == 0x34596ce1 ? 0 : kChest; // that slot is sleeves only
    if (i.id) return 0;
    switch (table_.where(kit).slot) { // not in the list
    case 0x7b3af719: case 0x75eb6957: return kLower;
    case 0x3edc3c10: case 0x025dd593: return kChest;
    case 0x2d09b655: return kLower | kChest;
    default: return 0;
    }
}
// What was covered and is not any more after a change. Where a guess or an open shirt goes, something sure has to come: a piece nobody
// knows, a vest or an ankle monitor is not enough. mine: pieces of Ace's come off and the look from before is back. An open shirt that
// was in it is the player's own choice, and nobody can say what an unknown piece of Ace's had covered
int Session::bare(const State& before, const State& after, const std::vector<Mine>* mine) const
{
    const int need = before.who == Who::Lucia ? kLower | kChest : kLower;
    const auto open = [&](std::uint32_t k) { const items::Item i = item(k); return !i.probably && std::find(std::begin(kOpen), std::end(kOpen), i.kind_name) != std::end(kOpen); };
    const auto is_mine = [&](std::uint32_t k) { return mine && std::any_of(mine->begin(), mine->end(), [&](const Mine& m) { return m.r.kit == k; }); };
    const KitList from = screen_lists(before), to = screen_lists(after);
    int was = 0, is = 0;
    for (const Kit k : from) {
        was |= covers(k.id, true);
        if (holds(to, k.id)) continue;
        if (open(k.id)) was |= kChest;
        else if (is_mine(k.id) && (among(kBare, k.id) || sort_of(before.who, k.id) == Sort::Unknown)) was |= kLower | kChest;
    }
    for (const Kit k : to) is |= covers(k.id) | (mine && open(k.id) && !is_mine(k.id) ? kChest : 0);
    if (const int parts = need & ~is & was) return parts;
    const swap::Record *a = after.find(swap::kWornRecord), *b = before.find(swap::kWornRecord);
    return a && b && a->kits.empty() && (!b->kits.empty() || (after.active == swap::kWornRecord && before.active != swap::kWornRecord)) ? kLower : 0; // the game never keeps an empty outfit
}
// The game stores no copy of a piece with its mark "always there", and one of them was not there by itself (3efa68a5). Where the underwear
// would sit on the same layer there is no room for both: those pieces stayed in every save we could compare
int Session::may_go(Who who, std::uint32_t kit) const
{
    const int parts = covers(kit);
    if (!parts || table_.is_own(who, kit)) return 0;
    if (const items::Item i = item(kit); !holds(doubtful_, kit) && i.reason != "mark_not_loaded" && i.reason != "always_loaded") return 0;
    const std::uint32_t layer = table_.layer(kit).id;
    for (const Kit c : cover_of(who, parts)) if (layer && table_.layer(c.id).id == layer) return 0;
    return parts;
}
// The lists are no proof. Seen in the game: a piece was in the outfit, nobody held it, and it was off the person within a second
bool Session::is_covered(const State& want, const KitList* exact, const KitList& shown)
{
    KitList asked = exact ? *exact : screen_lists(want);
    // Undo gives back what was on the person, no more: a piece that was only in the lists then must not close the way back
    if (!ops_.empty() && ops_.front().kind == Op::Kind::Undo) if (const Step* s = history_->step(here_[static_cast<int>(want.who)].step)) std::erase_if(asked, [&](Kit k) { return !holds(s->before.body, k.id); });
    int should = 0, is = 0;
    for (const Kit k : asked) should |= covers(k.id);
    for (const Kit k : shown) is |= covers(k.id);
    const int gap = (want.who == Who::Lucia ? kLower | kChest : kLower) & should & ~is;
    std::vector<std::uint32_t> off; // new, and not on, though the underwear covers
    const KitList had = log_before_ ? screen_lists(*log_before_) : KitList{};
    if (!exact) for (const Kit k : asked) if (may_go(want.who, k.id) && !holds(had, k.id) && !holds(not_shown_, k.id) && !holds(shown, k.id)) off.push_back(k.id);
    if (!gap && off.empty()) return true;
    for (const std::uint32_t k : off) add(not_shown_, k);
    if (!gap) { say("not on the person: " + names(want.who, off)); return false; }
    std::string all;
    for (const Kit k : asked) if ((covers(k.id) & gap) && !holds(shown, k.id)) all += " " + hash::hex(k.id).substr(2);
    say("should cover, and is not on the person:" + all);
    // Ace's own underwear is the last thing there is: when not even that shows, no other plan helps, and nothing is written
    for (const Kit k : asked) if ((covers(k.id) & gap) && !holds(shown, k.id) && k.id != kBriefs && k.id != kBra && k.id != kBoxers) add(not_shown_, k.id);
    return false;
}
KitList Session::cover_of(Who who, int parts) const
{
    KitList l;
    if (parts & kLower) l.push_back({who == Who::Lucia ? kBriefs : kBoxers});
    if (parts & kChest) l.push_back({kBra});
    return l;
}
bool Session::cover_up(State& s, int parts) const
{
    swap::Record* worn = s.find(swap::kWornRecord);
    if (!parts || !worn) return false;
    into_worn(s);
    std::erase_if(worn->kits, [](Kit k) { return among(kBare, k.id); }); // they are in the same slots
    for (const Kit k : cover_of(s.who, parts)) if (!holds(worn->kits, k.id)) worn->kits.push_back(k);
    return true;
}

// ---- taking off ----------------------------------------------------------------------------------------------------------------
// The whole character as it will be. The answer: why it can't be done. p gets everything else the plan needs
std::string Session::plan_remove(const Op& op, const State& now, Prepared& p, State& s) const
{
    const Who who = now.who;
    const bool all = op.off.empty();
    s = now;
    // Only stored: the places are emptied, and nothing that anybody wears is touched
    const auto spare = [&](std::uint32_t k) { for (int i = 0; i < swap::kPlaces; ++i) if (now.places[static_cast<std::size_t>(i)] == k && is_spare(now, i)) return true; return false; };
    if (!all && std::any_of(op.off.begin(), op.off.end(), spare)) {
        std::vector<std::uint32_t> once;
        bool wheel = false;
        int freed = 0; // places: one piece in two of them was seen in a real save
        for (const std::uint32_t k : op.off) {
            if (!spare(k)) return in_outfits(now, k) || is_worn(now, k) ? "Some of this is on, and some is only stored. Take that off one after the other." : "Something has changed in the meantime. Nothing was changed by Ace. Try again.";
            if (std::string why = spare_stays(now, p.base, k); !why.empty()) return why;
            for (std::size_t i = 0; i < s.places.size(); ++i) if (s.places[i] == k && !worn_place(static_cast<int>(i))) s.places[i] = 0, ++freed;
            wheel = wheel || under_->worn_place(k) >= 0;
            if (!can_bring(who, k)) once.push_back(k);
            add(p.wish, Kit{k}); // for Undo, when somebody brings it
        }
        p.removed = op.off;
        p.planned = p.mine;
        const bool one = op.off.size() == 1;
        p.question = std::string("This frees ") + (freed == 1 ? "the storage place" : std::to_string(freed) + " storage places") + " of " + names(who, op.off, 3) + "."
                   + (wheel ? std::string(one ? " It" : " They") + " may be gone from the items menu then." : "") + " Nothing that is on changes.";
        if (!once.empty()) p.question += " Ace knows no way to load this again later: " + names(who, once, 3) + ". Undo may not bring it back.";
        return {};
    }
    // Hats, glasses and headphones: the game has them on the person, mostly in no outfit. Here they only come off the person, and the
    // items menu keeps them. One that is in the outfit too comes off both
    std::vector<std::uint32_t> hats;
    if (KitList body; live_.played() == who && live_.read_body(body)) for (const Kit k : body)
        if ((all || holds(op.off, k.id)) && (is_worn(now, k.id) || under_->worn_place(k.id) >= 0) && stays(who, k.id, true).empty()) add(hats, k.id);
    const auto hats_go = [&] {
        p.request.take_off = hats;
        std::vector<std::uint32_t> menu;
        for (const std::uint32_t k : hats) if (is_worn(now, k)) menu.push_back(k);
        if (!menu.empty()) p.lines.push_back("Still in the items menu, if you want " + std::string(menu.size() == 1 ? "it" : "them") + " back: " + names(who, menu) + ".");
    };
    const KitList in_lists = screen_lists(now);
    if (!hats.empty() && (all ? std::none_of(in_lists.begin(), in_lists.end(), [&](Kit k) { const Sort t = sort_of(who, k.id); return (t == Sort::Garment || t == Sort::Accessory) && stays(who, k.id, false).empty(); })
                              : std::all_of(op.off.begin(), op.off.end(), [&](std::uint32_t k) { return holds(hats, k) && only_worn(now, k); }))) { // no outfit changes
        p.removed = hats;
        p.planned = p.mine;
        hats_go();
        return {};
    }
    const swap::Record *shown = shown_outfit(now), *worn = now.find(swap::kWornRecord);
    if (!shown || !worn || !worn->readable || std::any_of(now.records.begin(), now.records.end(), [](const auto& r) { return !r.readable; })) return "One of the outfits can't be read. Nothing was changed.";
    if (swap::look_records(now).empty()) return "There is no face in this save's look. Nothing was changed.";

    const bool copied = shown->slot != swap::kWornRecord;
    into_worn(s);
    into_worn(p.base);

    const auto is_mine = [&](std::uint32_t k) { return std::any_of(p.mine.begin(), p.mine.end(), [&](const Mine& m) { return m.r.kit == k; }); };
    const auto on = [&](const State& x, std::uint32_t k) { return std::any_of(x.records.begin(), x.records.end(), [&](const auto& r) { return (r.slot == swap::kWornRecord || r.slot == x.active || among(swap::look_records(x), r.slot)) && holds(r.kits, k); }); };
    const auto garment = [&](std::uint32_t k) { const Sort t = sort_of(who, k); return t == Sort::Garment || t == Sort::Accessory; };
    std::vector<std::uint32_t> off = op.off;
    if (all) {
        for (const Kit k : screen_lists(s)) if (garment(k.id) && stays(who, k.id, is_mine(k.id)).empty()) off.push_back(k.id);
        if (off.empty()) return "There are no clothes that can come off. Underwear stays on.";
    }
    std::erase_if(off, [&](std::uint32_t k) { return !on(s, k); });
    if (off.empty()) {
        for (const std::uint32_t k : op.off) if (const auto i = std::find(now.places.begin(), now.places.end(), k); i != now.places.end() && worn_place(static_cast<int>(i - now.places.begin()))) return "This is not on right now. It is in the items menu.";
        return "This is not on any more. Nothing was changed.";
    }
    if (!op.tone) for (const std::uint32_t k : off) if (const std::string why = why_on(s, k, is_mine(k)); !why.empty()) return why;

    // Ace's own pieces first: what they replaced comes back
    std::vector<hash::Remembered> gone, kept;
    for (const Mine& m : p.mine) { kept.push_back(m.r); if (holds(off, m.r.kit)) gone.push_back(m.r); }
    const State with = s;
    if (!gone.empty()) for (const std::uint32_t slot : look_and_worn(with)) {
        const swap::Record *r = with.find(slot), *old = p.base.find(slot);
        KitList out;
        if (!hash::take_out(table_, who, r->kits, old && old->readable ? &old->kits : nullptr, gone, kept, slot == swap::kWornRecord, out)) return "Not enough memory. Nothing was changed.";
        s.find(slot)->kits = std::move(out);
    }
    std::vector<std::uint32_t> back;
    const KitList was_on = screen_lists(with);
    for (const Kit k : screen_lists(s)) if (!holds(was_on, k.id)) back.push_back(k.id);
    if (all) { for (const std::uint32_t k : back) if (garment(k) && stays(who, k, false).empty()) off.push_back(k); }
    if (op.tone) for (const std::uint32_t k : back) if (is_tone(k)) off.push_back(k); // of the person from before
    std::erase_if(back, [&](std::uint32_t k) { return holds(off, k); });

    // then the rest, from every outfit of the look. The other look outfits can hold it in another place than the one shown
    std::vector<std::uint32_t> more; // other hair of the same person goes with the hair
    if (std::any_of(off.begin(), off.end(), [&](std::uint32_t k) { return !holds(back, k) && sort_of(who, k) == Sort::Hair; }))
        for (const std::uint32_t slot : look_and_worn(s)) for (const Kit k : s.find(slot)->kits) if (const Sort t = sort_of(who, k.id); (t == Sort::Hair || t == Sort::HairColour) && !table_.is_own(who, k.id) && !holds(off, k.id) && !holds(back, k.id) && !is_mine(k.id)) more.push_back(k.id);
    const State taken = s;
    for (State* x : {&s, &p.base}) for (const std::uint32_t slot : look_and_worn(taken)) if (swap::Record* r = x->find(slot)) std::erase_if(r->kits, [&](Kit k) { return holds(off, k.id) || holds(more, k.id); });
    // his or her own takes the place of hair, brows, lashes, beard and nails
    std::vector<std::uint32_t> instead;
    KitList own = own_of(who);
    if (who == Who::Lucia) own.push_back({kHerNails});
    for (const std::uint32_t k : now.hair_rows) if (sort_of(who, k) == Sort::Hair) { // the barber's cut: the game would put it back over any other
        if (holds(off, k)) return "This haircut is from the barber. Pick another one in Hair.";
        std::erase_if(own, [&](Kit o) { return sort_of(who, o.id) == Sort::Hair; });
        own.push_back({k});
        break;
    }
    const auto looks = swap::look_records(taken);
    const auto a_face = [&](const KitList& l) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return swap::role_of(who, k.id) == swap::Role::Head || table_.fits(who, k.id, hash::Part::Head); }) && hash::face_ok(table_, who, l); };
    for (const std::uint32_t slot : looks) {
        swap::Record& r = *s.find(slot);
        for (const Sort t : {Sort::Hair, Sort::HairColour, Sort::Brows, Sort::Lashes, Sort::Beard, Sort::Nails}) {
            // of the nails only the toes need something: polish on the fingers is no reason to leave the feet without
            const auto of = [&](Kit k) { return sort_of(who, k.id) == t && (t != Sort::Nails || table_.layer(k.id).id == kToes); };
            const KitList& was = with.find(slot)->kits;
            if (std::none_of(was.begin(), was.end(), of) || std::any_of(r.kits.begin(), r.kits.end(), of)) continue;
            for (const Kit k : own) if (of(k)) {
                if (t == Sort::Nails && std::none_of(was.begin(), was.end(), [&](Kit x) { return of(x) && !is_mine(x.id); })) continue; // Ace's own polish had replaced nothing here
                r.kits.push_back(k);
                if (!holds(instead, k.id) && t != Sort::HairColour) instead.push_back(k.id);
            }
        }
        // a save can have lost the face before: that is no reason to keep the clothes on
        if (!a_face(r.kits) && a_face(with.find(slot)->kits)) return "Without this there is no head left. Pick another person in People.";
    }

    // clothes that surely cover, or underwear
    const auto touches = [&](std::uint32_t k) { const Sort t = sort_of(who, k); return t == Sort::Garment || t == Sort::Unknown || t == Sort::Underwear; };
    const bool strict = all || s.find(swap::kWornRecord)->kits.empty() || std::any_of(off.begin(), off.end(), [&](std::uint32_t k) { return !is_mine(k) && touches(k); });
    int parts = 0;
    if (strict) {
        for (const Kit k : screen_lists(s)) parts |= covers(k.id);
        parts = (who == Who::Lucia ? kLower | kChest : kLower) & ~parts;
    } else if (std::any_of(off.begin(), off.end(), touches)) parts = bare(now, s, &p.mine);
    if (s.find(swap::kWornRecord)->kits.empty() && !parts) parts = kLower; // the game never keeps an empty outfit
    if (cover_up(s, parts)) p.lines.push_back(std::string("Underwear is on now, because nothing else covers ") + (who == Who::Lucia ? "her." : "him."));

    // Places. Only what Ace itself has stored gives its place back, and only when it can be loaded again for Undo
    const auto used = [&](std::uint32_t k) { return in_outfits(s, k) || holds(now.other_uses, k) || holds(now.carried, k); };
    const auto by_ace = [&](std::uint32_t k) { return std::any_of(history_->steps.begin(), history_->steps.end(), [&](const auto& x) { return x.second.who == who && holds_place(x.second.own_end(), k) && !holds_place(x.second.before.state, k); }); };
    bool stays_stored = false;
    for (std::size_t i = 0; i < s.places.size(); ++i) if (const std::uint32_t k = s.places[i]; k && !worn_place(static_cast<int>(i)) && (holds(off, k) || holds(more, k)) && !used(k)) {
        if (by_ace(k) && can_bring(who, k)) s.places[i] = 0; else stays_stored = true;
    }
    for (std::size_t i = 0; i < s.places.size(); ++i) { // what comes back needs its place again
        const std::uint32_t k = p.base.places[i];
        if (!k || !holds(back, k) || holds_place(s, k)) continue;
        const int to = s.places[i] || worn_place(static_cast<int>(i)) ? free_place(s) : static_cast<int>(i);
        if (to >= 0) s.places[static_cast<std::size_t>(to)] = k; else p.lost.push_back(k);
    }

    swap::Plan then; // what of it stays, in the words of a plan
    for (const std::uint32_t k : p.lost) then.will_not_stay.push_back({k, swap::Role::None, {}});
    if (cover_what_is_left(now, s, gone_later(now, s, then))) {
        p.lines.push_back(kUnderLater);
        std::erase_if(p.lost, [&](std::uint32_t k) { return !in_outfits(s, k); });
    }

    for (const Mine& m : p.mine) if (!holds(off, m.r.kit)) p.planned.push_back(m);
    p.removed = off;
    for (const std::uint32_t k : hats) add(p.removed, k);
    if (!hats.empty()) hats_go();
    if (copied) p.lines.push_back("A saved outfit was on. It stays as it is: its clothes were copied first.");
    if (!back.empty()) p.lines.push_back("Back on, as before: " + names(who, back) + ".");
    if (!instead.empty()) p.lines.push_back(std::string(name_of(who)) + "'s own is there instead: " + names(who, instead) + ".");
    const auto a_finger = [&](std::uint32_t k) { return sort_of(who, k) == Sort::Nails && table_.layer(k).id == kFingers; };
    const KitList shows = screen_lists(s);
    if (std::any_of(off.begin(), off.end(), a_finger) && std::none_of(shows.begin(), shows.end(), [&](Kit k) { return a_finger(k.id); })) p.lines.push_back("The natural fingernails are back.");
    const auto look_now = look_and_worn(s);
    int saved = 0;
    for (const std::uint32_t k : off) saved += std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) { return !among(look_now, r.slot) && holds(r.kits, k); });
    if (saved) p.lines.push_back(off.size() == 1 ? "It is in a saved outfit too, and comes back when you put that outfit on." : "Some of it is in a saved outfit too, and comes back when you put that outfit on.");
    if (stays_stored) p.lines.push_back("Its storage place stays in use: Ace didn't store it, or could not load it again for Undo. Wearing can free it, under Not on.");

    if (const auto n = std::count_if(off.begin(), off.end(), [&](std::uint32_t k) { return !is_mine(k) && sort_of(who, k) == Sort::ShopTattoo && !came_with_a_person(now, k); }))
        p.lines.push_back(std::string("The game still knows the ") + (n == 1 ? "tattoo" : "tattoos") + " as bought. After loading, check that " + (n == 1 ? "it is" : "they are") + " still off.");

    std::vector<std::uint32_t> strange, once;
    for (const std::uint32_t k : off) if (!is_mine(k)) {
        if (sort_of(who, k) == Sort::Unknown) strange.push_back(k);
        else if (!can_bring(who, k) && !holds_place(s, k)) once.push_back(k);
    }
    if (all) p.question = "This takes off all clothes. Underwear stays on, and saved outfits stay as they are.";
    if (!strange.empty()) p.question += (p.question.empty() ? "" : " ") + std::string("Ace doesn't know ") + names(who, strange) + (strange.size() == 1 ? ". If something looks wrong without it, press Undo before you save." : ". If something looks wrong without them, press Undo before you save.");
    if (!once.empty()) p.question += (p.question.empty() ? "" : " ") + std::string("Ace knows no way to load this again later: ") + names(who, once) + ". Undo may not bring it back.";
    return {};
}

// ---- what a load takes away ------------------------------------------------------------------------------------------------------------
// The one answer to "will it be there after a save and a load?": the Wearing page, the plans, the sentence after a change and "Saved." ask here
Keeps Session::keeps(const State& s, std::uint32_t kit) const
{
    const Who who = s.who;
    const int w = static_cast<int>(who);
    for (std::size_t i = 0; i < s.places.size(); ++i) if (s.places[i] == kit) return kept_well_[w][i].kit == kit && kept_well_[w][i].is == swap::Stored::WontShow ? Keeps::Broken : Keeps::Place;
    return without_place(who, kit);
}
Keeps Session::without_place(Who who, std::uint32_t kit) const
{
    const int w = static_cast<int>(who);
    if (const items::Item i = item(kit); i.id && i.label == items::Label::cannot) return Keeps::No;
    if (holds(own_of(who), kit) || kit == kHerNails || among(kGiven, kit) || among(seen_builds(who), kit) || holds(needs_none_[w], kit)) return Keeps::Yes;
    if (lent_[w].contains(kit) && on_other(who, kit)) return Keeps::Yes;
    if (item(kit).reason == "salon_polish") return Keeps::NotKnown; // no place would hold it better, and nobody has seen it stay without the salon's own row
    const hash::Need need = hash::place_need(index_, table_, who, kit);
    return need == hash::Need::No ? Keeps::Yes : need == hash::Need::Yes ? Keeps::No : Keeps::NotKnown;
}
// Without a storage place, and still there after a load: the lists say it, or a load has shown it
bool Session::needs_no_place(Who who, std::uint32_t kit) const { return hash::place_need(index_, table_, who, kit) == hash::Need::No || without_place(who, kit) == Keeps::Yes; }
bool Session::on_other(Who who, std::uint32_t kit) const { const int o = 1 - static_cast<int>(who); return seen_ok_[o] && holds_place(seen_[o], kit); }
bool Session::other_needs(Who who, std::uint32_t kit) const
{
    const int o = 1 - static_cast<int>(who);
    if (!seen_ok_[o] || !in_outfits(seen_[o], kit) || holds_place(seen_[o], kit)) return false;
    const Keeps is = keeps(seen_[o], kit);
    return is == Keeps::No || is == Keeps::NotKnown || lent_[o].contains(kit);
}
bool Session::by_ace(Who who, std::uint32_t kit) const // put on or stored by a step this look comes from
{
    for (const Step* x = history_->step(here_[static_cast<int>(who)].step); x; x = history_->step(x->parent))
        if ((holds_place(x->own_end(), kit) && !holds_place(x->before.state, kit)) || (in_outfits(x->own_end(), kit) && !in_outfits(x->before.state, kit))) return true;
    return false;
}
void Session::saw_on(const State& s) { for (const auto& r : s.records) for (const Kit k : r.kits) on_since_[static_cast<int>(s.who)].insert(k.id); }
void Session::saw_places(const State& s) { for (const std::uint32_t k : s.places) if (k) had_place_[static_cast<int>(s.who)].insert(k); }
// Pieces in the outfits that a load takes off, whoever put them on. What nobody has tested counts only when it is Ace's, or had a place.
// A piece that is only in a saved outfit and never had a place is the player's or the game's own business
std::vector<Session::Loss> Session::losses(const State& s) const
{
    std::vector<Loss> l;
    const int w = static_cast<int>(s.who);
    const KitList on = screen_lists(s);
    std::set<std::uint32_t> once;
    for (const auto& r : s.records) for (const Kit k : r.kits) {
        if (!once.insert(k.id).second) continue;
        const Keeps is = keeps(s, k.id);
        if (is != Keeps::No && is != Keeps::NotKnown) continue;
        const bool had = had_place_[w].contains(k.id) || lent_[w].contains(k.id), ours = had || by_ace(s.who, k.id);
        if (ours || (is == Keeps::No && holds(on, k.id))) l.push_back({s.who, k.id, is == Keeps::No, had, ours});
    }
    return l;
}

// ---- the list ----------------------------------------------------------------------------------------------------------------------
void Session::look_at_all(Who who)
{
    const int w = static_cast<int>(who);
    Wearing& to = wearing_[w];
    if (!seen_ok_[w]) { if (to.known) { to.known = false; to.pieces.clear(); to.spare.clear(); ++to.change; } wearing_print_[w] = 0; return; }
    const State& s = seen_[w];
    const Here& here = here_[w];
    const KitList* body = body_who_ == who ? &body_ : nullptr;

    // a few stored copies at a time: looking at one takes the game a moment
    int looks = 0;
    for (std::size_t i = 0; i < s.places.size(); ++i) {
        Kept& k = kept_well_[w][i];
        if (!s.places[i]) { k = {}; continue; }
        Kit kit{s.places[i]};
        for (const auto& r : s.records) for (const Kit x : r.kits) if (x.id == kit.id) kit = x;
        if (k.kit == kit.id && k.state == kit.state && now_ - k.at < kLookAgain + static_cast<std::int64_t>(i) * 300) continue;
        if (++looks > 2) continue;
        k = {kit.id, kit.state, under_->stored_piece(who, static_cast<int>(i), kit), now_};
    }

    std::uint64_t print = print_of(s) * 31 + (body ? print_of(*body) : 1);
    for (const Mine& m : here.mine) print = print * 31 + m.r.kit;
    for (const Kept& k : kept_well_[w]) print = print * 7 + static_cast<unsigned>(k.is) + k.kit;
    std::vector<Spare> spare;
    std::optional<State> under;
    for (int i = 0; i < swap::kPlaces; ++i) if (const std::uint32_t k = s.places[static_cast<std::size_t>(i)]; is_spare(s, i) && std::none_of(spare.begin(), spare.end(), [&](const Spare& x) { return x.kit.id == k; })) {
        if (!under) under = under_mine(s);
        Spare x{.kit = {k}, .place = i, .wheel = under_->worn_place(k) >= 0, .why = spare_stays(s, *under, k)};
        x.off = x.why.empty();
        print = print * 31 + std::hash<std::string>{}(x.why);
        spare.push_back(std::move(x));
    }
    print |= 1;
    if (to.known && print == wearing_print_[w]) return;
    wearing_print_[w] = print;
    to = {.known = true, .screen = body != nullptr, .change = to.change + 1, .pieces = {}, .spare = {}};

    const swap::Record *base = s.find(swap::kBaseLook), *outfit = shown_outfit(s);
    bool own_face = false;
    const swap::Person* person = person_of(who, s, own_face);
    KitList theirs;
    if (person && !own_face) for (const auto* some : {&person->face, &person->hair, &person->body, &person->outfit, &person->worn, &person->pieces}) for (const Kit k : swap::kits(*some)) theirs.push_back(k);
    // a load can have lost a part of the look, and then it is not clear which look of this head it is: any of them will do
    if (!own_face && base) for (const Kit k : base->kits) if (const auto h = heads_[w].find(k.id); h != heads_[w].end())
        for (const swap::Person* x : h->second) for (const auto* some : {&x->face, &x->hair}) for (const Kit y : swap::kits(*some)) theirs.push_back(y);
    const auto look_now = look_and_worn(s);

    KitList l = screen_lists(s);
    if (body) for (const Kit k : *body) if (!holds(l, k.id)) l.push_back(k); // on the character, in no outfit
    if (!body) for (const int i : {0, 1, 22}) if (const std::uint32_t k = s.places[static_cast<std::size_t>(i)]; k && !holds(l, k)) l.push_back({k});
    std::erase_if(spare, [&](const Spare& x) { return holds(l, x.kit.id); }); // on the screen all the same
    to.spare = std::move(spare);
    for (const Kit k : l) {
        const Sort sort = sort_of(who, k.id);
        const items::Item i = item(k.id);
        const bool mine = std::any_of(here.mine.begin(), here.mine.end(), [&](const Mine& m) { return m.r.kit == k.id; });
        const bool listed = (base && holds(base->kits, k.id)) || (outfit && holds(outfit->kits, k.id));
        Piece p;
        p.kit = k;
        p.known = !table_.is_child(k.id) && (i.id || !table_.name(k.id).empty() || swap::role_of(who, k.id) != swap::Role::None);
        switch (sort) {
        case Sort::Garment: case Sort::Accessory: case Sort::Underwear: p.area = Area::Clothing; break;
        case Sort::Hair: case Sort::HairColour: case Sort::Brows: case Sort::Lashes: case Sort::Beard: case Sort::MakeUp: case Sort::Piercing: p.area = Area::Face; break;
        case Sort::Tattoo: case Sort::ShopTattoo: p.area = Area::Tattoos; break;
        case Sort::BodyHair: case Sort::Nails: case Sort::Skin: case Sort::Fixed: p.area = Area::Body; break;
        case Sort::Unknown: break;
        }
        const bool own = holds(own_of(who), k.id) || k.id == kHerNails || among(kGiven, k.id);
        p.by = mine ? Piece::By::Ace : own ? Piece::By::Own : holds(theirs, k.id) ? Piece::By::Person : Piece::By::Other;
        for (std::size_t n = 0; n < s.places.size(); ++n) if (s.places[n] == k.id) p.place = static_cast<int>(n);
        p.shows = !body || holds(*body, k.id);
        p.saved_outfit = std::any_of(s.records.begin(), s.records.end(), [&](const auto& r) { return !among(look_now, r.slot) && holds(r.kits, k.id); });
        p.keeps = keeps(s, k.id);
        p.gaps = p.place >= 0 && kept_well_[w][static_cast<std::size_t>(p.place)].kit == k.id && kept_well_[w][static_cast<std::size_t>(p.place)].is == swap::Stored::Gaps;
        p.why = listed ? why_on(s, k.id, mine) : only_worn(s, k.id) ? "" : "It is only on the screen, in no outfit. It goes when you change clothes.";
        p.again = !listed && p.place >= 0 && worn_place(p.place);
        if (!listed && p.place < 0 && under_->worn_place(k.id) >= 0) p.keeps = Keeps::No; // the game did not take it into the items menu
        p.off = p.why.empty();
        to.pieces.push_back(std::move(p));
    }
    std::stable_sort(to.pieces.begin(), to.pieces.end(), [](const Piece& a, const Piece& b) { return a.area < b.area; });
}

bool Session::foreign_head(Who who, std::uint32_t kit) const { return swap::role_of(who, kit) == swap::Role::Head && !holds(own_of(who), kit); } // a face from the story is one too
Reply Session::remove(Who who, std::vector<std::uint32_t> kits)
{
    if (kits.empty()) return refuse("There is nothing to take off.");
    if (std::any_of(kits.begin(), kits.end(), [&](std::uint32_t k) { return foreign_head(who, k); })) {
        if (kits.size() > 1) return refuse("Take the head off by itself. The own face comes back then.");
        std::vector<Op> ops;
        ops.push_back({.kind = Op::Kind::OwnLook, .who = who, .what = "Take off " + names(who, kits, 1), .parts = swap::kFace});
        return begin(std::move(ops));
    }
    std::vector<Op> ops;
    const int w = static_cast<int>(who);
    const auto stored = [&](std::uint32_t k) { for (int i = 0; i < swap::kPlaces; ++i) if (seen_[w].places[static_cast<std::size_t>(i)] == k && is_spare(seen_[w], i)) return true; return false; };
    const bool spare = seen_ok_[w] && std::all_of(kits.begin(), kits.end(), stored);
    std::string what = spare ? kits.size() == 1 ? "Free the place of " + names(who, kits, 1) : "Free " + std::to_string(kits.size()) + " storage places" : "Take off " + names(who, kits, 2);
    ops.push_back({.kind = Op::Kind::Remove, .who = who, .what = std::move(what), .off = std::move(kits)});
    return begin(std::move(ops));
}
Reply Session::spare_off(Who who)
{
    std::vector<std::uint32_t> kits;
    for (const Spare& x : wearing_[static_cast<int>(who)].spare) if (x.off) add(kits, x.kit.id);
    return kits.empty() ? refuse("No storage place can be freed here.") : remove(who, std::move(kits));
}
Reply Session::clothes_off(Who who)
{
    std::vector<Op> ops;
    ops.push_back({.kind = Op::Kind::Remove, .who = who, .what = "Take off all clothes"});
    return begin(std::move(ops));
}

} // namespace ace::actions
