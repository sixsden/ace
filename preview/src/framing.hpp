// The camera math. No game in it.
#pragma once
#include "ace/preview/preview.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace ace::preview {

inline constexpr double kRad = std::numbers::pi / 180;
inline constexpr double kLens = 32, kWidest = 45, kWidestTight = 55, kNearest = .6, kBehind = .3; // degrees, degrees, metres, metres

struct V3 { double x = 0, y = 0, z = 0; bool operator==(const V3&) const = default; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double length(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline double wrap(double degrees) { return degrees - 360 * std::floor((degrees + 180) / 360); } // -180..180
inline V3 away(double side, double up) { return {std::cos(up * kRad) * std::cos(side * kRad), std::cos(up * kRad) * std::sin(side * kRad), std::sin(up * kRad)}; }

// metres, and how far the camera looks down in degrees. lift: the middle is that much higher. over: may reach that far into the menu's fade.
// widest: the widest lens it may take
// sink: where it stands when there is more height than it needs: -1 at the top, 0 in the middle, 1 at the bottom
// cloud: what has to be seen, when that is known better than as a box: seen from the camera's side, x towards it, y to the right, in her size
struct Size {
    double tall, wide, deep, down, lift = 0, over = 0, widest = kWidest, sink = 0;
    std::array<V3, 24> cloud{};
    int points = 0;
    bool operator==(const Size&) const = default;
};
enum class Way : std::uint8_t { normal, raised, tight };  // raised: from higher up, over something low. tight: the edges are cut off, for small rooms
Size size_of(View view, Way way = Way::normal);
bool has_way(View view, Way way);
struct Screen { double from = .775, down = .8, aspect = 16. / 9; bool operator==(const Screen&) const = default; }; // the free part
struct Aim { double pitch = 0, yaw = 0; };                // radians
struct Fit { double lens = kLens, distance = 0, x = 0, y = 0; }; // x, y: where the middle of the view lands, -1..1

// The turn that puts what lies at -`back` seen from the camera at (x, y) of the picture
Aim aim(V3 back, double x, double y, double lens, double aspect);
// Where a point ends up in the picture, 0..1 from the left and from the top. `d` is seen from the camera
struct Dot { double x, y; bool ahead; };
Dot project(V3 d, Aim a, double lens, double aspect);
// So near that the view just fits into the free part with 2 % air
Fit fit(Size size, double tall, const Screen& screen, double lens);
// The same with a wider lens when there is less room than that. Nothing: not even the widest lens is enough
std::optional<Fit> fit_into(Size size, double tall, const Screen& screen, double room);

// The exact step of a critically damped spring: the same path at any number of ticks
struct Spring {
    double x = 0, v = 0, goal = 0;
    void set(double to) { x = goal = to; v = 0; }
    void step(double w, double dt)
    {
        const double d = x - goal, k = v + w * d, e = std::exp(-w * dt);
        x = goal + (d + k * dt) * e;
        v = (v - w * k * dt) * e;
    }
};

} // namespace ace::preview
