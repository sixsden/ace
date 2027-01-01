// The skin tone: everybody wears one piece for it, and those pieces only differ in their color. One for one, as from the item list, with two
// differences: the normal one can be asked for, and Lucia's own look has none, so there it comes off again.
#include "ops.hpp"

namespace ace::actions {
namespace { constexpr std::uint32_t kToneLayer = 0x2b7f9bc8; }

bool Session::is_tone(std::uint32_t kit) const { return table_.layer(kit).id == kToneLayer; } // all of them, and nothing else: actions/test/tone_test.cpp

SkinTone Session::tone_of(const State& s, const swap::Person* p, bool own) const // whose look is on: person_of
{
    SkinTone t;
    const swap::Record *look = s.find(swap::kBaseLook), *worn = shown_outfit(s);
    if (!look || !look->readable || look->kits.empty() || (worn && !worn->readable)) return t;
    t.known = true;
    const auto first = [&](const KitList& l) { for (const Kit k : l) if (is_tone(k.id)) return k.id; return 0u; };
    t.on = first(screen_lists(s));
    // Whose it would be: the person's whose look is on. Of a face nobody knows: the one from before Ace changed it
    if (!p && own) p = &swap::own_look(s.who);
    const Here& here = here_[static_cast<int>(s.who)];
    if (p) {
        for (const auto g : {swap::Group::Face, swap::Group::Hair, swap::Group::Body}) if (!t.normal) t.normal = first(swap::part_kits(*p, g));
        t.normal_known = true;
    } else if (std::any_of(here.mine.begin(), here.mine.end(), [&](const Mine& m) { return m.r.kit == t.on; })) {
        t.normal = here.has_base ? first(screen_lists(here.base)) : 0;
        t.normal_known = here.has_base;
    } else {
        t.normal = t.on;
        t.normal_known = true;
    }
    return t;
}
SkinTone Session::tone(Who who) const
{
    const int w = static_cast<int>(who);
    return seen_ok_[w] && !arrival_.on ? tone_of(seen_[w], status_.look[w].person, status_.look[w].own_face) : SkinTone{};
}

Reply Session::skin_tone(Who who, std::uint32_t kit)
{
    if (kit && !is_tone(kit)) return refuse("This is no skin tone.");
    if (const std::string why = why_not(who, false); !why.empty()) return refuse(why);
    State s;
    if (!live_.calm() || !live_.look_at(who, s)) return refuse("The outfits can't be read. Nothing was changed. Try again.");
    bool own = false;
    const swap::Person* person = person_of(who, s, own);
    const SkinTone t = tone_of(s, person, own);
    if (!t.known) return refuse("The outfits can't be read. Nothing was changed. Try again.");
    if (!kit && !t.normal_known) return refuse("Ace can't tell the normal skin tone of this face. Nothing was changed.");
    const std::uint32_t to = kit ? kit : t.normal;
    if (to == t.on) return refuse(kit ? "This skin tone is already on." : "The normal skin tone is already on.");
    std::vector<Op> ops;
    if (to) {
        const Pick p = pick(who, to);
        const Here& here = here_[static_cast<int>(who)];
        if (p.ok() && !p.ask_game) ops.push_back({.kind = Op::Kind::PutOn, .who = who, .what = kSkinTone, .picks = {p}});
        // A few people have one the lists give to the other body. It can't be put on, but it is what was there before
        else if (!kit && here.has_base && holds(screen_lists(here.base), to) && std::any_of(here.mine.begin(), here.mine.end(), [&](const Mine& m) { return m.r.kit == t.on; }))
            ops.push_back({.kind = Op::Kind::TakeOff, .who = who, .what = kSkinTone, .off = {t.on}, .tone = true});
        else return refuse(p.problem.empty() ? "This can't go on." : p.problem);
    } else { // Lucia's own look
        Op off{.kind = Op::Kind::Remove, .who = who, .what = kSkinTone, .tone = true};
        for (const std::uint32_t slot : look_and_worn(s)) if (const swap::Record* r = s.find(slot)) for (const Kit k : r->kits) if (is_tone(k.id)) add(off.off, k.id);
        ops.push_back(std::move(off));
    }
    return begin(std::move(ops));
}

} // namespace ace::actions
