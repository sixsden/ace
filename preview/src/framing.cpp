#include "framing.hpp"

namespace ace::preview {

bool has_way(View view, Way way)
{
    switch (way) {
    case Way::raised: return view == View::upper || view == View::legs || view == View::feet || view == View::hands;
    case Way::tight: return view == View::upper || view == View::legs || view == View::feet;
    default: return true;
    }
}
Size size_of(View view, Way way)
{
    const bool raised = way == Way::raised;
    if (way == Way::tight) switch (view) {
    case View::upper: return {.80, .50, .28, 10, .07, .04, kWidestTight};   // crown to waist, without the elbows
    case View::legs: return {.85, .45, .30, 25, .095, .04, kWidestTight};   // waist to shin
    case View::feet: return {.34, .42, .36, 35, -.07, .04, kWidestTight};   // the shoes alone
    default: break;
    }
    switch (view) {
    case View::upper: return {1.02, .56, .28, raised ? 15. : 3.};
    case View::legs: return {1.15, .57, .30, raised ? 20. : 8.};
    case View::feet: return {.52, .42, .40, raised ? 35. : 14.};
    case View::face: return {.42, .29, .24, 2};
    case View::hands: return {.35, .30, .30, raised ? 30. : 10.};
    default: return {2.00, .75, .30, 3};
    }
}

Aim aim(V3 back, double x, double y, double lens, double aspect)
{
    const double tv = std::tan(lens * kRad / 2), th = tv * aspect, far = length(back);
    const V3 d = back * (-1 / far);
    V3 c{x * th, 1, y * tv};
    c = c * (1 / length(c));
    const double pitch = std::asin(std::clamp(d.z / std::hypot(c.y, c.z), -1., 1.)) - std::atan2(c.z, c.y);
    const double yaw = std::atan2(d.y, d.x) - std::atan2(c.y * std::cos(pitch) - c.z * std::sin(pitch), c.x);
    return {pitch, std::remainder(yaw, 2 * std::numbers::pi)};
}

Dot project(V3 d, Aim a, double lens, double aspect)
{
    const double tv = std::tan(lens * kRad / 2), sp = std::sin(a.pitch), cp = std::cos(a.pitch), sy = std::sin(a.yaw), cy = std::cos(a.yaw);
    const double right = d.x * cy + d.y * sy, ahead = -d.x * sy * cp + d.y * cy * cp + d.z * sp, up = d.x * sy * sp - d.y * cy * sp + d.z * cp;
    if (ahead <= 1e-6) return {0, 0, false};
    return {(right / ahead / (tv * aspect) + 1) / 2, (1 - up / ahead / tv) / 2, true};
}

Fit fit(Size size, double tall, const Screen& s, double lens)
{
    constexpr double air = .02;
    const double left = s.from + air / s.aspect, right = 1 - air / s.aspect, top = air, low = s.down - air;
    const double b = size.tall * tall / 2, w = size.wide * tall / 2, depth = size.deep * tall / 2;
    Fit f{lens, b / std::tan(lens * kRad / 2), left + right - 1, 1 - (top + low)};
    std::array<V3, 24> corner{};
    int count = 0;
    if (size.points) for (; count < size.points; ++count) corner[static_cast<std::size_t>(count)] = size.cloud[static_cast<std::size_t>(count)] * tall;
    else for (const double x : {-depth, depth}) for (const double y : {-w, w}) for (const double z : {-b, b}) corner[static_cast<std::size_t>(count++)] = {x, y, z};
    struct Box { double x0 = 9, x1 = -9, y0 = 9, y1 = -9; };
    const auto box = [&] {
        const V3 back = away(0, size.down) * f.distance;
        const Aim a = aim(back, f.x, f.y, lens, s.aspect);
        Box q;
        for (int i = 0; i < count; ++i) {
            const Dot p = project(corner[static_cast<std::size_t>(i)] - back, a, lens, s.aspect);
            if (!p.ahead) return Box{-9, 9, -9, 9}; // far too near: go away from her
            q = {std::min(q.x0, p.x), std::max(q.x1, p.x), std::min(q.y0, p.y), std::max(q.y1, p.y)};
        }
        return q;
    };
    for (int i = 0; i < 6; ++i) {
        Box q = box();
        f.distance *= std::max((q.x1 - q.x0) / (right - left), (q.y1 - q.y0) / (low - top));
        q = box();
        f.x += left + right - (q.x0 + q.x1);
        f.y -= top + low + size.sink * std::max(0., low - top - (q.y1 - q.y0)) - (q.y0 + q.y1);
    }
    return f;
}

std::optional<Fit> fit_into(Size size, double tall, const Screen& screen, double room)
{
    Fit f = fit(size, tall, screen, kLens);
    if (f.distance <= room) return f;
    if (room < kNearest) return std::nullopt;
    f = fit(size, tall, screen, size.widest);
    if (f.distance > room) return std::nullopt;
    double narrow = kLens, wide = size.widest;
    for (int i = 0; i < 9; ++i) {
        const double lens = (narrow + wide) / 2;
        const Fit t = fit(size, tall, screen, lens);
        if (t.distance > room) narrow = lens;
        else { wide = lens; f = t; }
    }
    return f;
}

} // namespace ace::preview
