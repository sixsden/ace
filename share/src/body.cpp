// Body sliders. codes/body.cpp has the table and the list rule (SaveGarage's body_shape); here it goes to every look outfit.
#include "internal.hpp"

namespace ace::share {
using namespace detail;
namespace {
std::vector<codes::Garment> to_garments(const KitList& l)
{
    std::vector<codes::Garment> g;
    g.reserve(l.size());
    for (const Kit k : l) g.push_back({k.id, k.state});
    return g;
}
int zero_step(const codes::BodySlider& s) noexcept
{
    for (std::size_t i = 0; i < s.steps.size(); ++i) if (s.steps[i].tenths == 0) return static_cast<int>(i);
    return -1;
}
std::string amount(int tenths)
{
    const int n = tenths < 0 ? -tenths : tenths;
    return (tenths < 0 ? "-" : tenths ? "+" : "") + std::to_string(n / 10) + '.' + std::to_string(n % 10);
}

BodyPlan plan(const Lists& lists, const State& now, const codes::BodyPick& pick, std::string preview)
{
    BodyPlan p;
    const auto no = [&](std::string_view why, Can can = Can::No) { p.can = can; p.problem = why; return std::move(p); };
    p.preview = std::move(preview);
    if (!lists.table.ready()) return no(kNoList);
    // a look that can't be read must not end up with another body than the rest
    if (std::any_of(now.records.begin(), now.records.end(), [](const swap::Record& r) { return !r.readable; })) return no(kUnreadable);
    const auto looks = swap::look_records(now);
    if (looks.empty()) return no(kNoFace);
    Change& c = p.change;
    c.before = now; c.after = now;
    for (const std::uint32_t slot : looks) {
        swap::Record& r = *c.after.find(slot);
        auto e = codes::apply_body_pick(to_codes(now.who), to_garments(r.kits), pick);
        if (!e.ok()) return no(kNoMemory);
        if (!e.value().placed) return no("There is no body in one of the look outfits, so the sliders can't be set.");
        r.kits.clear();
        for (const codes::Garment& g : e.value().kits) r.kits.push_back({g.item, g.state});
    }
    std::vector<std::uint32_t> wants;
    for (const std::uint32_t slot : looks) {
        const KitList &was = now.find(slot)->kits, &is = c.after.find(slot)->kits;
        for (const Kit k : was) if (!holds(is, k.id) && !holds(p.out, k.id)) p.out.push_back(k);
        for (const Kit k : is) {
            if (!holds(was, k.id) && !holds(p.in, k.id)) p.in.push_back(k);
            const bool picked = k.id && [&] { for (std::size_t i = 0; i < codes::kBodySliders; ++i) if (pick.kit(i).value_or(0) == k.id) return true; return false; }();
            if (picked && !holds(wants, k.id) && hash::place_need(lists.catalog, lists.table, now.who, k.id) != hash::Need::No) wants.push_back(k.id);
        }
    }
    finish(c, wants, {});
    if (!c.any()) return no("The body is like that already.", Can::Nothing);
    p.can = Can::Yes;
    if (c.needed) p.lines.push_back("It is not known if " + count(c.needed, "of these amounts stays", "of these amounts stay") + ". A storage place is used for " + (c.needed == 1 ? "it." : "them."));
    if (!c.will_not_stay.empty()) p.lines.push_back("There are not enough places: " + count(static_cast<int>(c.will_not_stay.size()), "amount", "amounts") + " may be gone after the next load.");
    return p;
}
BodyPlan no_memory() noexcept { BodyPlan p; p.problem = kNoMemory; return p; }
} // namespace

Sliders read_sliders(const State& now) noexcept
{
    Sliders s;
    try {
        const auto sliders = codes::body_sliders();
        for (const std::uint32_t slot : swap::look_records(now)) {
            const swap::Record& r = *now.find(slot);
            if (!r.readable) { s.same_everywhere = false; continue; }
            const auto got = codes::read_body_sliders(to_garments(r.kits));
            if (s.known) { s.same_everywhere = s.same_everywhere && got.shape == s.shape; continue; }
            s.known = true;
            s.shape = got.shape;
            s.unlisted = static_cast<int>(got.unlisted);
        }
        if (s.known) for (std::size_t i = 0; i < sliders.size(); ++i) {
            const std::uint32_t kit = s.shape.kit(i);
            int at = zero_step(sliders[i]);
            for (std::size_t n = 0; kit && n < sliders[i].steps.size(); ++n) if (sliders[i].steps[n].kit == kit) at = static_cast<int>(n);
            s.step[i] = static_cast<std::int8_t>(at);
        }
    } catch (...) { return {}; }
    return s;
}

BodyPlan plan_slider(const Lists& lists, const State& now, std::size_t slider, int step) noexcept
{
    try {
        BodyPlan p;
        const auto sliders = codes::body_sliders();
        if (slider >= sliders.size() || step < kNeutral || step >= static_cast<int>(sliders[slider].steps.size())) { p.problem = "This slider has no such step."; return p; }
        const codes::BodySlider& s = sliders[slider];
        const bool neutral = step == kNeutral || s.steps[static_cast<std::size_t>(step)].tenths == 0;
        codes::BodyPick pick;
        if (pick.set(s.layer, neutral ? 0 : s.steps[static_cast<std::size_t>(step)].kit) != codes::Error::none) { p.problem = "This slider has no such step."; return p; }
        return plan(lists, now, pick, std::string(s.name) + (neutral ? " back to normal." : " to " + amount(s.steps[static_cast<std::size_t>(step)].tenths) + '.'));
    } catch (...) { return no_memory(); }
}

BodyPlan plan_body(const Lists& lists, const State& now, const codes::BodyShape& body) noexcept
{
    try {
        // an amount of 0.0 is neutral: the piece for it changes nothing, and for some nobody knows if it can be loaded
        codes::BodyShape shape = body;
        const auto sliders = codes::body_sliders();
        for (std::size_t i = 0; i < sliders.size(); ++i) if (shape.kit(i) && shape.tenths(i) == 0 && shape.set(sliders[i].layer, 0) != codes::Error::none) return no_memory();
        const int n = static_cast<int>(shape.count());
        return plan(lists, now, codes::BodyPick(shape), n ? "Body with " + count(n, "slider", "sliders") + " set. The others go back to normal." : "All body sliders back to normal.");
    } catch (...) { return no_memory(); }
}

Export export_body(const State& now) noexcept
{
    Export e;
    try {
        const Sliders s = read_sliders(now);
        if (!s.known) { e.sentence = "The body can't be read. Try again in a moment."; return e; }
        auto code = codes::write_body_code(s.shape);
        if (!code.ok()) { e.sentence = "No body slider is set, so there is no code to copy."; return e; }
        e.pieces = static_cast<int>(s.shape.count());
        e.sentence = "Body code, " + count(e.pieces, "slider", "sliders") + ". It works for Lucia and Jason.";
        if (s.unlisted) e.sentence += " " + count(s.unlisted, "body piece has", "body pieces have") + " no slider and can't be in a code.";
        e.code = std::move(code).value();
        e.done = true;
    } catch (...) { e = {}; }
    return e;
}

} // namespace ace::share
