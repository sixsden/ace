// Outfit codes. The list is SaveGarage's npcdress.plan() (clothes over whatever look is on); what may go on follows
// outfiteditor.garment() and slot_clash(). README.md says where Ace does something else, and why.
#include "internal.hpp"

namespace ace::share {
using namespace detail;
namespace {
bool same_pieces(const KitList& a, const KitList& b)
{
    const auto sorted = [](KitList l) { std::sort(l.begin(), l.end(), [](Kit x, Kit y) { return x.id != y.id ? x.id < y.id : x.state < y.state; }); return l; };
    return a.size() == b.size() && sorted(a) == sorted(b);
}
// the outfit the game shows: an empty saved outfit shows the outfit worn
const swap::Record* shown(const State& s) noexcept
{
    const swap::Record* r = s.find(s.active);
    return r && !(r->readable && r->kits.empty()) ? r : s.find(swap::kWornRecord);
}

struct Planner {
    const Lists& lists;
    const hash::Table& t;
    const State& now;
    const OutfitOptions& options;
    OutfitPlan p;

    OutfitPlan no(std::string_view why, Can can = Can::No) { p.can = can; p.problem = why; return std::move(p); }

    // worn like this somewhere in the character's outfits already: that beats the lists of what does not fit
    bool in_save(std::uint32_t kit) const noexcept { return std::any_of(now.records.begin(), now.records.end(), [&](const swap::Record& r) { return holds(r.kits, kit); }); }
    bool good_state(Kit k) const noexcept
    {
        if (known_state(now.who, k.state)) return true;
        const auto v = t.versions(k.id);
        if (std::find(v.begin(), v.end(), k.state) != v.end()) return true;
        return std::any_of(now.records.begin(), now.records.end(), [&](const swap::Record& r) { return std::any_of(r.kits.begin(), r.kits.end(), [&](Kit x) { return x.state == k.state; }); });
    }

    Why judge(Kit k) const noexcept
    {
        if (!k.id || !k.state) return Why::BadVersion; // no code holds that
        const Who who = now.who;
        const Garment g = garment(k.id);
        if (t.is_child(k.id)) return Why::Child;
        if (t.is_bare(who, k.id)) return Why::BareBody;
        if (item_of(lists.catalog, k.id).reason == "car_part") return Why::CarPart;
        const Kind kind = kind_of(lists, who, k.id, options.kept);
        if (kind == Kind::Unknown && t.is_version(k.id)) return Why::VersionCode;
        if (kind == Kind::NotClothes) return Why::NotClothes;
        if (g.bits & of(who, kHidesL)) return Why::HidesOutfit;
        if (!good_state(k)) return Why::BadVersion;
        if (seen_worn(who, k)) return Why::None;
        const bool seen = in_save(k.id), fresh = g.bits & of(who, kNewL) && !seen;
        if (!seen && (g.bits & of(who, kOtherL) || t.verdict(who, hash::Part::Piece, k.id) == hash::Verdict::OtherBody)) return Why::OtherBody;
        if (g.bits & kNotShown) return Why::NotShown;
        if (fresh && g.bits & kHidesAny) return Why::HidesOutfit;
        if (fresh && g.bits & kDropped) return Why::Dropped;
        return kind == Kind::Unknown ? Why::Unknown : Why::None;
    }
    // SaveGarage's slot_clash for one more piece
    static bool clash(std::uint32_t kit, std::span<const Kit> put) noexcept
    {
        const Garment g = garment(kit);
        const std::uint32_t slot = slot_of(g);
        if (!slot) return false;
        int there = 0;
        bool pair = false;
        for (const Kit o : put) if (const Garment x = garment(o.id); slot_of(x) == slot) {
            ++there;
            pair = slot == 0x75eb6957 && ((g.bits & kTights && x.bits & kUndies) || (g.bits & kUndies && x.bits & kTights));
        }
        return there > 1 || (there == 1 && !pair);
    }

    void judge_all(const codes::Outfit& outfit, KitList& put)
    {
        for (const codes::Garment& g : outfit.garments) {
            Piece x;
            x.entry = {hash::Part::Piece, g.item, t.piece_slot(g.item, 0), g.state == swap::kBaseState ? 0 : g.state, false};
            x.state = g.state;
            x.name = item_of(lists.catalog, g.item).name;
            if (x.name.empty()) x.name = t.name(g.item);
            x.why = judge({g.item, g.state});
            if ((x.why == Why::None || x.why == Why::Unknown) && (holds(put, g.item) || clash(g.item, put))) x.why = Why::SamePlace;
            const bool yes = x.why == Why::None || (x.why == Why::Unknown && options.unknown_too);
            x.entry.anyway = yes && t.verdict(now.who, hash::Part::Piece, g.item) == hash::Verdict::Unknown; // as hash::check_entries wants it
            x.fate = yes ? Fate::GoesOn : x.why == Why::Unknown ? Fate::AskFirst : Fate::LeftOut;
            ++(yes ? p.going : x.why == Why::Unknown ? p.asking : p.left_out);
            if (yes) put.push_back({g.item, g.state});
            p.pieces.push_back(x);
        }
    }

    // npcdress.plan(): where the first garment was, the new ones; the rest stays where it is
    KitList dress(const KitList& worn, const KitList& put)
    {
        std::vector<std::uint32_t> taken;
        for (const Kit k : put) if (const Garment g = garment(k.id); g.bits & of(now.who, kItemL)) if (const auto s = item_slot_of(g)) taken.push_back(s);
        KitList l;
        bool done = false;
        for (const Kit k : worn) {
            if (kind_of(lists, now.who, k.id, options.kept) == Kind::Clothes) {
                if (!done) { l.insert(l.end(), put.begin(), put.end()); done = true; }
                if (!stays_on(now.who, k.id, taken)) { if (!holds(put, k.id)) p.taken_off.push_back(k); continue; }
            }
            if (!holds(put, k.id)) l.push_back(k);
        }
        if (!done) l.insert(l.begin(), put.begin(), put.end());
        return l;
    }

    void labels()
    {
        const int free = static_cast<int>(std::count(p.change.after.places.begin() + 2, p.change.after.places.end() - 1, 0u));
        for (Piece& x : p.pieces) if (x.fate == Fate::GoesOn) {
            const std::uint32_t k = x.entry.kit;
            x.uses_place = holds(p.change.after.places, k);
            x.stays = !holds(p.change.will_not_stay, k);
            x.again = holds(p.change.carry, k) || hash::worn_place(lists.catalog, t, k) >= 0;
            x.label = x.stays ? hash::save_label(lists.catalog, t, now.who, k, free, x.uses_place) : std::string_view("Can't be saved");
            x.new_here = !holds(shown(now)->kits, k);
        }
    }
    void words(const codes::Outfit& outfit)
    {
        int stay = 0, place = 0, gone = 0, unsure = 0, again = 0;
        std::string hats;
        for (const Piece& x : p.pieces) if (x.fate == Fate::GoesOn) {
            ++(!x.stays ? gone : x.again ? again : x.uses_place ? place : x.label == "Untested" ? unsure : stay);
            if (x.stays && x.again) hats += (hats.empty() ? "" : ", ") + (x.name.empty() ? hash::hex(x.entry.kit) : std::string(x.name));
        }
        std::string s = std::string("Outfit for ") + name_of(now.who) + ", " + count(static_cast<int>(outfit.garments.size()), "piece", "pieces") + '.';
        std::string more;
        const auto add = [&](int n, const char* one, const char* many) { if (n) more += (more.empty() ? " " : ", ") + count(n, one, many); };
        add(stay, "should stay", "should stay");
        add(place, "uses a storage place", "use a storage place");
        add(unsure, "is untested", "are untested");
        add(again, "comes off at every load", "come off at every load");
        add(gone, "will be gone after a load", "will be gone after a load");
        add(p.asking, "is unknown", "are unknown");
        add(p.left_out, "is left out", "are left out");
        p.preview = s + more + (more.empty() ? "" : ".");
        for (int w = static_cast<int>(Why::Unknown); w <= static_cast<int>(Why::BareBody); ++w) {
            const Why why = static_cast<Why>(w);
            const int n = static_cast<int>(std::count_if(p.pieces.begin(), p.pieces.end(), [&](const Piece& x) { return x.why == why && x.fate != Fate::GoesOn; }));
            if (n) p.lines.push_back(why_sentence(why, n, now.who));
        }
        if (p.can == Can::No) return;
        if (p.change.needed) p.lines.push_back("It needs " + std::to_string(p.change.needed) + " of the 23 places. " + std::to_string(p.change.room) + " can be used.");
        if (again) p.lines.push_back("After loading, put " + std::string(again == 1 ? "this" : "these") + " on again in the items menu: " + hats + ".");
        if (gone) p.lines.push_back("Not all of it can be saved: " + count(gone, "piece", "pieces") + " will be gone after the next load.");
        if (!p.change.store.empty() && swap::little_room(p.change.after.places)) p.lines.push_back("Don't pick up hats or glasses while this is on. The game may need the room.");
        if (now.active != swap::kWornRecord) {
            std::string line = "You wear a saved outfit now. That outfit itself stays as it is.";
            // it can hold more than clothes, and the code is put into the other outfit, which has none of that
            const auto stays = [&](std::uint32_t k) {
                return std::any_of(p.change.after.records.begin(), p.change.after.records.end(), [&](const swap::Record& r) {
                    return (r.slot == swap::kWornRecord || r.slot == swap::kBaseLook) && holds(r.kits, k); });
            };
            if (const auto& on = shown(now)->kits; std::any_of(on.begin(), on.end(), [&](Kit k) { return kind_of(lists, now.who, k.id, options.kept) != Kind::Clothes && !stays(k.id); }))
                line += " Make-up, nails or tattoos that only that outfit has go off with it.";
            p.lines.push_back(std::move(line));
        }
    }

    OutfitPlan run(const codes::Outfit& outfit)
    {
        if (!t.ready()) return no(kNoList);
        if (from_codes(outfit.character) != now.who)
            return no(now.who == Who::Lucia ? "This outfit is made for Jason. It can't go on Lucia. Play as Jason to use it." : "This outfit is made for Lucia. It can't go on Jason. Play as Lucia to use it.");
        if (outfit.garments.empty()) return no("This code is an empty outfit. There is nothing to put on.");
        const swap::Record* worn = now.find(swap::kWornRecord);
        if (!worn || !worn->readable || !shown(now)->readable) return no(kUnreadable);
        if (swap::look_records(now).empty()) return no(kNoFace);

        KitList put;
        judge_all(outfit, put);
        if (put.empty()) {
            words(outfit);
            return no(p.asking ? "Ace doesn't know any piece of this outfit that could go on." : "No piece of this outfit can go on.");
        }
        Change& c = p.change;
        c.before = now; c.after = now;
        KitList& on = c.after.find(swap::kWornRecord)->kits;
        on = dress(worn->kits, put);
        // A new hat, glasses or headphones: on the person only, as hash/ does it. One in the outfit that is on stays as it is
        for (const Kit k : put) if (!holds(shown(now)->kits, k.id) && hash::worn_place(lists.catalog, t, k.id) >= 0) c.carry.push_back(k);
        std::erase_if(on, [&](Kit k) { return holds(c.carry, k.id); });
        c.after.active = c.after.last = swap::kWornRecord;
        std::vector<std::uint32_t> wants;
        for (const Kit k : put) if (!holds(c.carry, k.id) && hash::place_need(lists.catalog, t, now.who, k.id) != hash::Need::No) wants.push_back(k.id);
        finish(c, wants, options.kept);
        for (const Kit k : c.carry) { c.load.push_back(k); c.hold.push_back(k); }
        for (const Kit k : put) if (item_of(lists.catalog, k.id).label == items::Label::cannot && !holds(c.will_not_stay, k.id)) c.will_not_stay.push_back(k.id);

        // kept: what needs a place, so that the place is given back one day, and clothes only this list knows to be clothes
        p.kept.assign(options.kept.begin(), options.kept.end());
        for (const Piece& x : p.pieces) if (x.fate == Fate::GoesOn && !holds(c.carry, x.entry.kit) && (holds(c.after.places, x.entry.kit) || !(garment(x.entry.kit).bits & of(now.who, kClothesL))))
            if (!hash::remember(p.kept, x.entry)) throw std::bad_alloc();
        p.kept = hash::still_on(c.after, p.kept);

        // the order in the list means nothing to the player: the same pieces are "already on"
        const bool same = !c.records.empty() && same_pieces(c.records[0].before, c.records[0].after);
        if (same) { c.records.clear(); c.after.find(swap::kWornRecord)->kits = worn->kits; }
        p.can = c.any() ? Can::Yes : Can::Nothing;
        labels();
        words(outfit);
        if (p.can == Can::Nothing) p.problem = kOn;
        return std::move(p);
    }
};

std::string sentence(Why why, int n, Who who)
{
    const bool one = n == 1;
    const std::string s = count(n, "piece", "pieces");
    const char* other = who == Who::Lucia ? "Jason" : "Lucia";
    switch (why) {
    case Why::None: break;
    case Why::Unknown: return "Ace doesn't know " + s + ". " + (one ? "It" : "They") + " may not work. You decide.";
    case Why::Child: return s + (one ? " belongs" : " belong") + " to a child character, or may do. Ace never puts " + (one ? "it" : "them") + " on.";
    case Why::CarPart: return s + (one ? " is a car part." : " are car parts.") + " Left out.";
    case Why::OtherBody: return s + (one ? " is" : " are") + " made for " + other + "'s body. Left out.";
    case Why::NotClothes: return s + (one ? " is" : " are") + " not clothes (face, hair, body or tattoo). Left out.";
    case Why::VersionCode: return s + (one ? " is the code of a color or style" : " are codes of colors or styles") + ", not clothes. Left out.";
    case Why::BadVersion: return s + (one ? " is" : " are") + " worn in a way the game doesn't know. Left out.";
    case Why::SamePlace: return s + (one ? " goes" : " go") + " where another piece is already. Left out.";
    case Why::HidesOutfit: return s + " made a whole outfit disappear on a console. Left out.";
    case Why::Dropped: return s + (one ? " was" : " were") + " gone after a load on a console. Left out.";
    case Why::NotShown: return s + (one ? " does" : " do") + " not show in the game (seen on a console). Left out.";
    case Why::BareBody: return s + (one ? " belongs" : " belong") + " to the bare body. Ace never puts " + (one ? "it" : "them") + " on.";
    }
    return {};
}
} // namespace

std::string why_sentence(Why why, int pieces, Who who) noexcept
{
    try { return sentence(why, pieces, who); } catch (...) { return {}; }
}

OutfitPlan plan_outfit(const Lists& lists, const State& now, const codes::Outfit& outfit, const OutfitOptions& options) noexcept
{
    try { return Planner{lists, lists.table, now, options, {}}.run(outfit); }
    catch (...) { OutfitPlan p; p.problem = kNoMemory; return p; }
}

Fitted fit(const codes::Outfit& outfit, std::span<const std::uint32_t> labels, std::uint32_t slot_flag) noexcept
{
    Fitted f{outfit.label, outfit.flag, false, false};
    if (outfit.garments.empty()) return f;
    if (f.flag && f.flag != slot_flag) { f.flag = 0; f.flag_changed = true; }
    if (f.label != kPlainOutfit && !holds(labels, f.label)) { f.label = kPlainOutfit; f.label_changed = true; }
    return f;
}

Export export_outfit(const Lists& lists, const State& now, hash::Earlier kept, const KitList& carried) noexcept
{
    Export e;
    try {
        const swap::Record* r = shown(now);
        if (!lists.table.ready()) { e.sentence = kNoList; return e; }
        if (!r || !r->readable) { e.sentence = "The outfit can't be read. Try again in a moment."; return e; }
        codes::Outfit o{to_codes(now.who), kPlainOutfit, 0, {}};
        int more = 0;
        KitList all = r->kits;
        all.insert(all.end(), carried.begin(), carried.end());
        for (const Kit k : all) {
            if (!k.id || std::any_of(o.garments.begin(), o.garments.end(), [&](const codes::Garment& g) { return g.item == k.id; })) continue;
            if (lists.table.is_child(k.id) || kind_of(lists, now.who, k.id, kept) != Kind::Clothes) { if (!holds(e.left_out, k.id)) e.left_out.push_back(k.id); continue; }
            if (o.garments.size() == codes::kMaxOutfitGarments) { ++more; continue; }
            o.garments.push_back({k.id, k.state ? k.state : swap::kBaseState});
        }
        if (o.garments.empty()) { e.sentence = std::string(name_of(now.who)) + " wears no clothes Ace could put into a code."; return e; }
        auto code = codes::write_outfit_code(o);
        if (!code.ok()) { e.sentence = "This outfit can't be put into a code."; return e; }
        e.pieces = static_cast<int>(o.garments.size());
        e.sentence = std::string("Outfit code for ") + name_of(now.who) + ", " + count(e.pieces, "piece", "pieces") + ". Face, hair, body and tattoos are not in it.";
        if (more) e.sentence += " A code holds 60 pieces, so " + std::to_string(more) + " more are missing.";
        e.code = std::move(code).value();
        e.done = true;
    } catch (...) { e = {}; }
    return e;
}

} // namespace ace::share
