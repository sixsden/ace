// The camera math and the picture it gives: framing on every kind of screen, turning and zooming by hand, walls, tick rates, views
#include "check.hpp"
#include "stage.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <random>
#include <sstream>

using namespace stage;
using namespace ace::preview;
using check::expect; using check::fmt;
namespace {
const char* g_items = nullptr;
struct Wide { const char* name; double aspect, now, shorter; }; // where the free part begins: today's menu, and with the shorter fade
const Wide kScreens[] = {{"16:9", 16. / 9, .775, .7125}, {"16:10", 1.6, .775, .7125}, {"21:9", 3440. / 1440, .705, .6581}, {"32:9", 5120. / 1440, .638, .6055}};
constexpr View kViews[] = {View::whole, View::upper, View::legs, View::feet, View::face, View::hands};
constexpr int kTable = 5;              // how many of them the table of the plan and the places below have
double down(View v) { return v == View::upper || v == View::face ? 1 : .8; }

// Written on its own, from what the camera in the game was told: a camera looks along y, first tipped round x, then turned round z
struct Seen { double x, y; bool ahead; };
Seen see(const Camera& c, V3 p, double aspect)
{
    const V3 d = p - c.at;
    const double cz = std::cos(c.turn.z), sz = std::sin(c.turn.z), cx = std::cos(c.turn.x), sx = std::sin(c.turn.x);
    const V3 a{cz * d.x + sz * d.y, -sz * d.x + cz * d.y, d.z};           // the turn taken back
    const V3 b{a.x, cx * a.y + sx * a.z, -sx * a.y + cx * a.z};           // and the tip
    const double half = std::tan(c.lens * std::numbers::pi / 360);
    return {.5 + .5 * b.x / b.y / (half * aspect), .5 - .5 * b.z / b.y / half, b.y > 0};
}
double around(const Stage& s, const Camera& c) { return std::remainder(std::atan2(c.at.y - s.place.y, c.at.x - s.place.x) / kRad - s.heading, 360); }
// How far her outline leaves the free part, in picture widths or heights. 0 or less: all inside
double outside(const Stage& s, View v, double from, double low, double aspect, bool tight = false)
{
    const Camera* c = s.ours();
    if (!c) return 9;
    double worst = -9;
    if (tight) from -= .04;            // it may reach into the menu's fade a little
    const double up = s.body;
    for (const V3 p : s.outline(v, around(s, *c) < 0)) {
        if (tight && v == View::upper && (p.z - s.place.z < 1.05 * up || std::abs(p.z - s.place.z - 1.15 * up) < .05)) continue; // cut tighter: from the crown to the waist, without the elbows
        if (tight && v == View::legs && p.z - s.place.z < .25 * up) continue;                   // to the shin
        const Seen q = see(*c, p, aspect);
        if (!q.ahead) return 9;
        worst = std::max({worst, from - q.x, q.x - 1, -q.y, q.y - low});
    }
    return worst;
}
void report(const Player& p) { for (std::size_t i = p.log.size() > 25 ? p.log.size() - 25 : 0; i < p.log.size(); ++i) std::cout << "    " << p.log[i] << "\n"; }
void clean(Stage& s, const std::string& what) { for (const auto& m : s.mistakes) expect(false, what + ": the game was treated wrongly: " + m); }

void math()
{
    std::mt19937 random(1);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(random); };
    double worst = 0;
    for (int i = 0; i < 4000; ++i) {
        const double x = any(-.95, .95), y = any(-.6, .6), lens = any(20, 50), aspect = any(1.3, 3.6);
        const V3 back = away(any(-180, 180), any(-10, 35)) * any(.5, 8);
        const Aim a = aim(back, x, y, lens, aspect);
        const Dot d = project(back * -1, a, lens, aspect);
        worst = std::max({worst, std::abs(d.x * 2 - 1 - x), std::abs(1 - d.y * 2 - y), d.ahead ? 0. : 9.});
    }
    expect(worst < 1e-9, fmt("the point lands where it should: %.2e", worst));
    int tried = 0;
    double most = -9;
    for (const Wide& w : kScreens) for (const double from : {w.now, w.shorter}) for (const double lens : {32., 38., 45.}) for (const View v : kViews) for (const double tall : {.85, 1., 1.25, 1.6}) {
        const Size size = size_of(v);
        const Fit f = fit(size, tall, {from, down(v), w.aspect}, lens);
        const V3 back = away(0, size.down) * f.distance;
        const Aim a = aim(back, f.x, f.y, lens, w.aspect);
        for (const double x : {-.5, .5}) for (const double y : {-.5, .5}) for (const double z : {-.5, .5}) {
            const Dot d = project(V3{x * size.deep * tall, y * size.wide * tall, z * size.tall * tall} - back, a, lens, w.aspect);
            most = std::max({most, from - d.x, d.x - 1, -d.y, d.y - down(v)});
        }
        ++tried;
    }
    expect(most <= 0 && tried == 576, fmt("%d framings, the nearest corner stays %.4f inside", tried, -most));
    const double table[4][5] = {{5.23, 3.39, 3.83, 2.87, 1.78}, {5.20, 3.69, 4.13, 3.09, 1.93}, {5.42, 2.32, 3.17, 1.77, 1.08}, {5.85, 2.51, 3.41, 1.82, 1.11}};
    for (int i = 0; i < 4; ++i) for (int j = 0; j < kTable; ++j) {
        const double d = fit(size_of(kViews[j]), 1, {kScreens[i].now, down(kViews[j]), kScreens[i].aspect}, 32).distance;
        expect(std::abs(d - table[i][j]) < .006, fmt("the table of the plan: %s %s %.3f, %.2f there", kScreens[i].name, name_of(kViews[j]), d, table[i][j]));
    }
}

// What a player would see: everything the view is about stays in the free part, from the first bright picture on
void framing()
{
    double tightest = 9;
    std::string where;
    int pictures = 0;
    for (const Wide& w : kScreens) for (const double from : {w.now, w.shorter}) for (const double body : {.85, 1., 1.25, 1.6}) for (const Pose pose : {Pose::Standing, Pose::Leaning}) for (const float side : {0.f, 90.f}) {
        Stage s;
        s.body = body;
        s.pose = pose;
        s.heading = 37 * body * 10;
        Player p(s);
        p.now.free_from = static_cast<float>(from);
        p.now.aspect = static_cast<float>(w.aspect);
        for (const View v : kViews) {
            const std::string what = fmt("%s from %.3f, body %.2f, %s, %s", w.name, from, body, pose == Pose::Leaning ? "leaning" : "standing", name_of(v));
            p.now.shot = {v, side};
            if (v == View::whole) {
                p.now.show = true;
                double glide = -9;
                p.until([&] { if (p.live() && p.shown.curtain < 1) glide = std::max(glide, outside(s, v, from, .8, w.aspect)); return p.live() && p.shown.curtain == 0; }, 8);
                for (int i = 0; i < 100; ++i) { p.tick(16); glide = std::max(glide, outside(s, v, from, .8, w.aspect)); }
                expect(glide <= 0, what + fmt(", while it opens: %.4f outside", glide));
            } else p.run(3);
            if (!expect(p.live() && s.ours(), what + ": there is a picture")) { report(p); return; }
            const double out = outside(s, v, from, down(v), w.aspect);
            expect(out <= 0, what + fmt(": %.4f outside", out));
            if (-out < tightest) { tightest = -out; where = what; }
            ++pictures;
        }
        double drift = -9;             // the slow drift too
        p.now.shot = {View::whole, side};
        p.run(3);
        for (int i = 0; i < 500; ++i) { p.tick(60); drift = std::max(drift, outside(s, View::whole, from, .8, w.aspect)); }
        expect(drift <= 0, fmt("%s body %.2f, 30 s of drift: %.4f outside", w.name, body, drift));
        clean(s, w.name);
    }
    std::cout << "  " << pictures << " pictures, the tightest: " << fmt("%.4f of the picture inside, ", tightest) << where << "\n";
}

void by_hand()
{
    for (int k = 0; k < kTable; ++k) {     // the hands have a middle of their own: hands()
        const View v = kViews[k];
        Stage s;
        Player p(s);
        p.now.shot = {v, 0};
        expect(p.open(), "opens");
        p.run(2);
        double jump = 0, nearest = 99, farthest = 0, low = 99, sum = 0;
        std::optional<Camera> before;
        const auto look = [&] {
            const Camera* c = s.ours();
            if (!expect(c != nullptr, "a picture while turning")) return;
            const V3 at = c->at - s.place;
            nearest = std::min(nearest, std::hypot(at.x, at.y));
            farthest = std::max(farthest, std::hypot(at.x, at.y));
            low = std::min(low, at.z);
            if (before) { jump = std::max(jump, length(c->at - before->at)); sum += std::remainder(around(s, *c) - around(s, *before), 360); }
            before = *c;
        };
        for (int i = 0; i < 400; ++i) { p.now.turn = 3; p.tick(16); look(); } // 1200 degrees in 6.4 s
        for (int i = 0; i < 40; ++i) { p.tick(16); look(); }
        expect(std::abs(sum - 1200) < 5, fmt("%s: all the way round, three times and more: %.0f of 1200 degrees", name_of(v), sum));
        const double d = std::hypot(before->at.x - s.place.x, before->at.y - s.place.y);
        expect(jump < 2 * d * std::sin(8 * kRad / 2) + .02, fmt("%s: no jump while turning: %.3f m in a tick at %.2f m", name_of(v), jump, d));
        for (int i = 0; i < 100; ++i) { p.now.turn = -3; p.tick(16); look(); }
        for (int i = 0; i < 60; ++i) { p.now.tilt = 4; p.tick(16); look(); }
        p.run(.6);
        const double from = v == View::whole ? .92 : v == View::upper ? 1.33 : v == View::legs ? .53 : v == View::feet ? .22 : 1.62;
        const double up = std::asin(std::min(1., (s.ours()->at.z - s.place.z - from) / p.p->numbers().distance)) / kRad;
        expect(up > 25 && up < 37, fmt("%s: looks down 35 degrees at most: %.0f", name_of(v), up));
        for (int i = 0; i < 90; ++i) { p.now.tilt = -4; p.tick(16); look(); }
        for (int i = 0; i < 60; ++i) { p.now.zoom = 1; p.tick(16); look(); }
        p.run(1); look();
        expect(p.p->numbers().distance >= .44 && nearest > .3, fmt("%s: nearest %.2f m, %.2f from her middle", name_of(v), p.p->numbers().distance, nearest));
        if (v == View::whole) { // the wheel ends at her face
            const Seen q = see(*s.ours(), s.bone(0), p.now.aspect);
            expect(q.x > .775 && q.x < 1 && q.y > .1 && q.y < .7, fmt("zoomed in, her head is in the free part: %.2f %.2f", q.x, q.y));
        }
        for (int i = 0; i < 90; ++i) { p.now.zoom = -1; p.tick(16); look(); }
        p.run(1); look();
        const double normal = fit(size_of(v), 1, {.775, down(v), 16. / 9}, 32).distance;
        expect(std::abs(p.p->numbers().distance / normal - 1.25) < .02, fmt("%s: farthest %.2f, normal %.2f", name_of(v), p.p->numbers().distance, normal));
        expect(low > .02, fmt("%s: never in the ground: %.2f", name_of(v), low));
        // nonsense from outside
        p.now.turn = std::nanf(""); p.now.zoom = INFINITY; p.now.tilt = -INFINITY; p.now.free_from = std::nanf(""); p.now.aspect = 0;
        p.tick(16);
        p.now.free_from = .775f; p.now.aspect = 16.f / 9;
        p.run(1);
        expect(p.live(), "nonsense numbers from the menu do no harm");
        clean(s, name_of(v));
    }
}

using World = std::vector<Box>;
World room(double size);
constexpr double kReal = .555 / .64;   // her size on the balcony of the real game's log
Box wall(double x) { return {{x, -9, 0}, {x + .2, 9, 3}}; }
Box behind(double x) { return {{x - .2, -9, 0}, {x, 9, 3}}; }
const Box kHouse{{-2.4, -9, 0}, {-2.2, 9, 3}}, kJason{{-.3, .7, 0}, {.3, 1.2, 1.8}, true};
struct Place { const char* name; World world; Pose pose; double sides[5]; }; // the side for each view, 999 = no room at all, 0.5 = anything
const std::vector<Place> kPlaces = { // legs and feet over a solid railing: it was 90 degrees until the camera came nearer for leaning
    {"open street", {}, Pose::Standing, {0, 0, 0, 0, 0}},
    {"wall 0.6 m before her", {wall(.6)}, Pose::Standing, {90, 90, 90, 90, 75}},
    {"balcony with a solid railing", {{{.45, -9, 0}, {.55, 9, 1.05}}, kHouse, kJason}, Pose::Leaning, {0, 0, -75, -75, 0}}, // whole: her upper body from the front, not all of her from the side
    {"balcony with a top bar", {{{.45, -9, 1.0}, {.55, 9, 1.05}}, kHouse, kJason}, Pose::Leaning, {.5, 0, .5, 0, 0}},
    {"room of 3 x 3 m", {wall(1.5), behind(-1.5), {{-9, 1.5, 0}, {9, 1.7, 3}}, {{-9, -1.7, 0}, {9, -1.5, 3}}}, Pose::Standing, {.5, .5, 999, 999, .5}},
    {"passage 1.4 m wide", {wall(.7), behind(-.7)}, Pose::Standing, {90, 90, 90, 90, 75}},
    {"a cupboard", {wall(.5), behind(-.5), {{-9, .5, 0}, {9, .7, 3}}, {{-9, -.7, 0}, {9, -.5, 3}}}, Pose::Standing, {999, 999, 999, 999, 999}},
};
// Nothing may stand between the camera and what the view is about, in every bright picture
double blocked_for(const Stage& s, const Player& p, double& now, int ms)
{
    const Camera* c = s.ours();
    if (!c || p.shown.curtain >= 1) return now = 0;
    const V3 head = s.bone(0), hips = s.bone(1), feet = (s.bone(2) + s.bone(3)) * .5;
    V3 from = (head + hips + feet) * (1. / 3);
    switch (p.p->numbers().view) {
    case View::face: from = head; break;
    case View::upper: from = (head + hips) * .5; break;
    case View::legs: from = (hips + feet) * .5; break;
    case View::feet: from = feet + V3{0, 0, .12}; break;
    default: break;
    }
    const auto t = s.hit(from, c->at);
    return now = t ? now + ms : 0;
}
void walls()
{
    for (const Place& place : kPlaces) {
        std::string line = std::string("  ") + place.name + ":";
        for (int i = 0; i < 5; ++i) {
            Stage s;
            s.pose = place.pose;
            s.world = place.world;
            s.heading = 200;
            Player p(s);
            p.now.shot = {kViews[i], 0};
            p.now.show = true;
            const std::string what = std::string(place.name) + ", " + name_of(kViews[i]);
            double blocked = 0, longest = 0;
            const bool on = p.until([&] { longest = std::max(longest, blocked_for(s, p, blocked, 16)); return p.live() && p.shown.curtain == 0; }, 8);
            if (place.sides[i] == 999) {
                expect(!on && std::string_view(p.shown.line) == "There is no room for the camera here." && p.shown.curtain == 0 && s.picture() == Picture::Game, what + ": the line, and the game's camera");
                line += " no room;";
                continue;
            }
            if (!expect(on, what + ": there is a picture")) { report(p); continue; }
            for (int k = 0; k < 250; ++k) { p.tick(16); longest = std::max(longest, blocked_for(s, p, blocked, 16)); }
            const double side = around(s, *s.ours());
            const auto n = p.p->numbers();
            if (place.sides[i] != .5) expect(std::abs(std::abs(side) - std::abs(place.sides[i])) < 12 && (place.sides[i] >= 0 || side < 0), what + fmt(": filmed from %.0f", side));
            expect(longest <= 0, what + fmt(": nothing between her and the camera, %.0f ms", longest));
            expect(n.lens <= (n.tight ? 55.01 : 45.01) && n.distance >= .59, what + fmt(": lens %.1f, distance %.2f", n.lens, n.distance));
            const double out = outside(s, n.view, .775, down(n.view), 16. / 9, n.tight);
            expect(out <= 0, what + fmt(": %.4f outside the free part", out));
            // turned by hand once all the way round between all that: never behind a wall for long, never lost
            for (int k = 0; k < 360; ++k) { p.now.turn = 1; p.tick(16); longest = std::max(longest, blocked_for(s, p, blocked, 16)); if (blocked == 16) p.log.push_back(std::to_string(s.now) + fmt(" BLOCKED, camera from %.0f, %.2f %.2f", around(s, *s.ours()), std::hypot(s.ours()->at.x - s.place.x, s.ours()->at.y - s.place.y), s.ours()->at.z - s.place.z)); }
            p.run(3);
            if (!expect(longest < 200, what + fmt(": turned by hand, blocked for %.0f ms at most", longest))) report(p);
            line += fmt(" %s %+.0f lens %.0f %.2f m;", name_of(n.view), side, n.lens, n.distance);
            clean(s, what);
        }
        std::cout << line << "\n";
    }
}

// Her face and her front before everything else, also when she turns. Where that can't be, one line says what helps (G2)
void front_first()
{
    const auto line = [](const Player& p) { return std::string_view(p.shown.line); };
    const auto helps = [&](const Player& p) { return line(p).find("Step away from walls and railings.") != std::string_view::npos; };
    const World beside{{{-9, .7, 0}, {9, .9, 3}}, {{-9, -.9, 0}, {9, -.7, 3}}};
    struct Case { const char* name; World world; Pose pose; View wanted; double most; bool says; }; // most: so far from her front at most
    const Case cases[] = {
        {"leaning on a railing, the open air before her", {{{.36, -9, 0}, {.50, 9, 1.14}}}, Pose::Balcony, View::whole, 10, true},
        {"the same, a jacket is chosen", {{{.36, -9, 0}, {.50, 9, 1.14}}}, Pose::Balcony, View::upper, 10, false},
        {"a wall 2 m before her", {wall(2)}, Pose::Standing, View::whole, 80, true},
        {"a wall 2 m before her, a jacket is chosen", {wall(2)}, Pose::Standing, View::upper, 62, true},
        {"a wall 3 m before her", {wall(3)}, Pose::Standing, View::whole, 32, true},
        {"close to a wall", {wall(.6)}, Pose::Standing, View::whole, 92, true},
        {"close to a wall, a jacket is chosen", {wall(.6)}, Pose::Standing, View::upper, 92, true},
        {"a low wall before her", {{{.8, -9, 0}, {.9, 9, .9}}}, Pose::Standing, View::whole, 10, true},
    };
    for (const Case& c : cases) {
        Stage s;
        s.pose = c.pose; s.world = c.world; s.heading = 85;
        if (c.pose == Pose::Balcony) s.body = kReal;
        Player p(s);
        p.now.shot = {c.wanted, 0};
        if (!expect(p.open() && s.ours(), std::string(c.name) + ": there is a picture")) { report(p); continue; }
        p.run(2);
        const double side = around(s, *s.ours());
        std::cout << "  " << c.name << fmt(": %s from %+.0f. ", name_of(p.shown.view), side) << p.shown.line << "\n";
        expect(std::abs(side) <= c.most, std::string(c.name) + fmt(": filmed from %.0f, at most %.0f", side, c.most));
        expect(helps(p) == c.says && (c.says || line(p).empty()), std::string(c.name) + ": the line: " + p.shown.line);
        clean(s, c.name);
    }
    { // she turns round to the wall: from the side, with the line. She turns back: from the front, without it
        Stage s;
        s.world = {wall(.8)};
        s.heading = 0;
        Player p(s);
        s.world = {{{-1.0, -9, 0}, {-.8, 9, 3}}}; // behind her
        expect(p.open(), "a wall behind her: opens");
        p.run(2);
        expect(std::abs(around(s, *s.ours())) < 10 && line(p).empty(), "a wall behind her is no matter");
        s.heading = 180; s.world = {wall(.8)}; // the world is round her: the same wall, but before her now
        p.run(5);
        expect(p.live() && s.ours() && std::abs(around(s, *s.ours())) < 95 && helps(p), fmt("she has turned to the wall: from %.0f, never from behind, ", s.ours() ? around(s, *s.ours()) : 999) + p.shown.line);
        s.heading = 90; s.world = {{{-9, .8, 0}, {9, 1.0, 3}}};
        p.run(5);
        expect(p.live() && s.ours() && std::abs(around(s, *s.ours())) < 20 && line(p).empty(), fmt("she turns away from it: from the front again, %.0f", s.ours() ? around(s, *s.ours()) : 999));
        clean(s, "she turns to a wall");
    }
    { // only her back is free: that is the least bad, and it is said
        Stage s;
        s.world = beside;
        s.world.push_back(wall(.45));
        Player p(s);
        expect(p.open(), "only her back is free: there is a picture");
        p.run(2);
        expect(std::abs(around(s, *s.ours())) > 100 && helps(p), std::string("only her back is free: the line helps: ") + p.shown.line);
        clean(s, "only her back is free");
    }
    {
        Stage s;
        s.world = {wall(.6)};
        Player p(s);
        expect(p.open() && helps(p), "close to a wall: the line");
        for (int i = 0; i < 10; ++i) { p.now.turn = 3; p.tick(16); }
        p.run(1);
        expect(p.live() && line(p).empty(), std::string("turned by hand: he has chosen it, nothing is said: ") + p.shown.line);
        clean(s, "turned by hand beside a wall");
    }
    { // what is to be seen from behind is filmed from behind, and nothing is said about it
        Stage s;
        Player p(s);
        p.now.shot = {View::upper, 180};
        expect(p.open(), "a tattoo on her back: opens");
        p.run(2);
        expect(std::abs(around(s, *s.ours())) > 170 && line(p).empty(), "a tattoo on her back: from behind, no line");
        clean(s, "her back");
    }
}

// What was turned and zoomed by hand ends with the page or the kind of piece, and the zoom stays while he looks through one kind (G1)
void fresh_view()
{
    Stage s;
    Player p(s);
    p.now.about = 1;
    p.now.shot = {View::face, 0};      // hats
    if (!expect(p.open(), "opens")) return;
    p.run(2);
    const double normal = p.p->numbers().distance;
    const auto zoom = [&] { for (int i = 0; i < 4; ++i) { p.now.zoom = 1; p.tick(16); } p.run(.5); };
    const auto turn = [&] { for (int i = 0; i < 40; ++i) { p.now.turn = 3; p.tick(16); } p.run(.5); };
    const auto near_to = [&] { return p.p->numbers().distance / normal; };
    const auto is_front = [&] { return std::abs(around(s, *s.ours())) < 5; };
    zoom(); turn();
    const double near_by = near_to();
    expect(near_by < .75 && std::abs(around(s, *s.ours()) - 120) < 6, fmt("zoomed to %.2f and turned to %.0f by hand", near_by, around(s, *s.ours())));
    p.run(5);
    expect(std::abs(near_to() - near_by) < .03 && !is_front(), "the same kind of piece: it stays as he has left it");
    p.now.about = 2;                   // hair: the same view
    p.run(3);
    expect(p.live() && is_front() && std::abs(near_to() - 1) < .04, fmt("another kind of piece with the same view: from the front (%.0f), at %.2f of the distance", around(s, *s.ours()), near_to()));
    // only zoomed
    zoom();
    p.now.about = 3;
    p.run(3);
    expect(std::abs(near_to() - 1) < .04, fmt("only zoomed, then another kind: %.2f of the distance", near_to()));
    // within one kind another view (a tattoo on the arm, then one on her back) and another direction of hers: his zoom stays, the side is the right one
    p.now.about = 4;
    p.now.shot = {View::upper, 40};
    p.run(3);
    const double far_off = p.p->numbers().distance;
    zoom();
    const double nearer = p.p->numbers().distance / far_off;
    expect(nearer < .75, "zoomed at a tattoo");
    p.now.shot = {View::upper, 180};
    p.run(4);
    expect(std::abs(p.p->numbers().distance / far_off - nearer) < .05 && std::abs(around(s, *s.ours())) > 172, fmt("the next tattoo is on her back: seen from %.0f, still zoomed: %.2f, it was %.2f", around(s, *s.ours()), p.p->numbers().distance / far_off, nearer));
    s.heading += 80;
    p.run(4);
    expect(std::abs(p.p->numbers().distance / far_off - nearer) < .05 && std::abs(around(s, *s.ours())) > 172, "she turns round: still zoomed, and her back again");
    // the way to another page goes past a car part, which changes nothing by itself
    const V3 at = s.ours()->at;
    p.now.about = 5; p.now.shot = {View::keep, 0};
    p.run(2);
    expect(length(s.ours()->at - at) < .25, fmt("a page without a view of its own: it stays where it is, %.2f m", length(s.ours()->at - at)));
    p.now.about = 6; p.now.shot = {View::whole, 0};
    p.run(4);
    expect(p.shown.view == View::whole && is_front() && std::abs(p.p->numbers().distance - 5.1) < .3, fmt("people: whole and from the front, %.2f m", p.p->numbers().distance));
    // zoomed in, and it goes on for a long time: the zoom doesn't creep
    zoom();
    const double start = p.p->numbers().distance;
    for (int i = 0; i < 12; ++i) { s.heading += 60; p.run(12); }
    expect(std::abs(p.p->numbers().distance / start - 1) < .04, fmt("she turned 12 times: the zoom is what it was, %.3f", p.p->numbers().distance / start));
    // no side is free for the new kind: at least the zoom ends
    s.world = room(3);
    p.now.about = 7; p.now.shot = {View::feet, 0};
    p.run(3);
    expect(p.live() || *p.shown.line, "no room for shoes: a picture or a line");
    s.world.clear();
    // it was closed and opened: nothing of all that is left
    p.now.about = 8; p.now.shot = {View::face, 0};
    p.run(8);
    zoom();
    p.now.show = false; p.run(1);
    expect(p.open(), "opened again");
    p.run(2);
    expect(is_front() && std::abs(near_to() - 1) < .04, "opened again: the normal view");
    clean(s, "another kind");
}

void changing()
{
    // from view to view: always round her, never through her, and dark when the way is blocked
    {
        Stage s;
        Player p(s);
        expect(p.open(), "opens");
        p.run(2);
        float dark = 0;
        double nearest = 99, jump = 0;
        V3 last = s.ours()->at;
        for (const Shot shot : {Shot{View::upper, 180}, Shot{View::feet, 0}, Shot{View::face, -60}, Shot{View::legs, 180}, Shot{View::whole, 0}, Shot{View::upper, 40}}) {
            p.now.shot = shot;
            const double way = std::abs(std::remainder(shot.turn - around(s, *s.ours()), 360));
            double swept = 0, side = around(s, *s.ours());
            for (int i = 0; i < 160; ++i) {
                p.tick(16);
                if (!expect(s.ours(), "a picture all the time")) return;
                swept += std::abs(std::remainder(around(s, *s.ours()) - side, 360));
                side = around(s, *s.ours());
                const V3 d = s.ours()->at - s.place;
                nearest = std::min(nearest, std::hypot(d.x, d.y));
                jump = std::max(jump, length(s.ours()->at - last));
                last = s.ours()->at;
                dark = std::max(dark, p.shown.curtain);
            }
            expect(swept < way + 12, fmt("the short way round: %.0f degrees of %.0f", swept, way));
            expect(std::abs(std::remainder(around(s, *s.ours()) - shot.turn, 360)) < 9, fmt("turned to %.0f, is at %.0f", shot.turn, around(s, *s.ours())));
        }
        expect(dark == 0, "no dark: the way is free");
        expect(nearest > .9 && jump < .5, fmt("never through her: %.2f m, at most %.2f m a tick", nearest, jump));
        // an arrow key held down: the camera waits until the choice rests
        const V3 at = s.ours()->at;
        for (int i = 0; i < 60; ++i) { p.now.shot = {i % 2 ? View::face : View::feet, 0}; p.run(.1); }
        expect(length(s.ours()->at - at) < .5, fmt("holding an arrow key does not swing the camera: %.2f m", length(s.ours()->at - at)));
        p.now.shot = {View::keep, 0};
        p.run(2);
        expect(p.live() && p.p->numbers().view != View::keep, "a car part changes nothing");
        clean(s, "changing");
    }
    { // a post at her left: the way to her back is not free on that side
        Stage s;
        s.world = {{{-.6, 1.0, 0}, {.6, 9, 3}}, {{-.6, -9, 0}, {.6, -1.0, 3}}};
        Player p(s);
        p.now.shot = {View::upper, 0};
        expect(p.open(), "between two walls");
        p.run(2);
        p.now.shot = {View::upper, 180};
        bool dark = false;
        double now = 0, longest = 0;
        for (int i = 0; i < 200; ++i) { p.tick(16); dark = dark || p.shown.curtain >= 1; longest = std::max(longest, blocked_for(s, p, now, 16)); }
        expect(dark && p.live() && p.shown.curtain == 0 && std::abs(std::abs(around(s, *s.ours())) - 180) < 10 && longest <= 0, fmt("the way is blocked: dark for a moment, then her back. At %.0f, blocked %.0f ms", around(s, *s.ours()), longest));
        clean(s, "between two walls");
    }
    { // a person walks through, and then one stays
        Stage s;
        Player p(s);
        expect(p.open(), "opens");
        p.run(2);
        const V3 at = s.ours()->at;
        s.world = {{{1.8, -.3, 0}, {2.1, .3, 1.8}, true}};
        p.run(.3);
        s.world.clear();
        p.run(.5);
        expect(length(s.ours()->at - at) < .15, "somebody walks through: the camera stays");
        s.world = {{{1.8, -.3, 0}, {2.1, .3, 1.8}, true}};
        p.run(4);
        expect(p.live() && !s.hit(s.place + V3{0, 0, .92}, s.ours()->at), "somebody stays: nothing is between them any more");
        s.world.clear();
        p.run(4);
        expect(p.live() && outside(s, View::whole, .775, .8, 16. / 9) <= 0, "and she is whole in the picture again");
        // a wall comes up all round her (a lift): no room, the game's camera, the line
        s.world = {wall(.5), behind(-.5), {{-9, .5, 0}, {9, .7, 3}}, {{-9, -.7, 0}, {9, -.5, 3}}};
        p.run(2);
        expect(!s.script_cameras() && std::string_view(p.shown.line) == "There is no room for the camera here.", std::string("walls all round: the game's camera and the line: ") + p.shown.line);
        s.world.clear();
        expect(p.until([&] { return p.live() && p.shown.curtain == 0; }, 6), "room again: it starts by itself");
        clean(s, "somebody comes in between");
    }
    { // she turns round slowly on her own (a new idle pose)
        Stage s;
        Player p(s);
        expect(p.open(), "opens");
        p.run(2);
        s.heading += 20;
        p.run(3);
        expect(std::abs(around(s, *s.ours()) + 20) < 8, "small steps don't swing the camera");
        s.heading += 60;
        p.run(3);
        expect(std::abs(around(s, *s.ours())) < 8, fmt("she turned 80 degrees: the camera is before her again: %.0f", around(s, *s.ours())));
        clean(s, "she turns");
    }
}

// A square room, or the middle of nowhere
World room(double size) { return {wall(size / 2), behind(-size / 2), {{-9, size / 2, 0}, {9, size / 2 + .2, 3}}, {{-9, -size / 2 - .2, 0}, {9, -size / 2, 3}}}; }
void rooms()
{
    for (const Wide& w : {kScreens[0], {"16:9 with the shorter fade", 16. / 9, .7125, 0}}) for (const double size : {3., 3.5, 4., 5., 6., 8.}) for (const View v : kViews) {
        Stage s;
        s.body = .97;
        s.world = room(size);
        Player p(s);
        p.now.free_from = static_cast<float>(w.now);
        p.now.shot = {v, v == View::hands ? 50.f : 0.f};
        const std::string what = fmt("%s, a room of %.1f m, %s", w.name, size, name_of(v));
        const bool on = p.open();
        const auto n = p.p->numbers();
        if (v == View::legs || v == View::feet) {
            if (!on) { expect(size < 3.5 && w.now > .75 && std::string_view(p.shown.line) == "There is no room for the camera here.", what + ": no picture, and it says why: " + p.shown.line); continue; }
            expect(n.view == v && p.shown.as_wanted, what + ": shown, never her face instead");
        }
        if (!expect(on, what + ": there is a picture")) continue;
        expect((n.view == v) == p.shown.as_wanted && p.shown.view == n.view, what + ": the menu is told which view it is");
        expect(!*p.shown.line == p.shown.as_wanted, what + ": and why it is another one: " + p.shown.line);
        if (size >= 3.5 && v == View::upper) expect(n.view == v, what + ": her top is shown");
        if (size == 5 && w.now > .75 && v == View::legs) expect(!n.tight && n.lens > 33 && n.lens <= 45.01, what + fmt(": a wider lens is enough: %.0f", n.lens));
        p.run(2);
        const double out = outside(s, n.view, w.now, down(n.view), w.aspect, n.tight);
        expect(out <= 0, what + fmt(": %.4f outside the free part%s", out, n.tight ? ", cut tighter" : ""));
        clean(s, what);
    }
    // she is filmed whole, and then the shoes don't fit: the old picture stays, and the line says so. Outside they come by themselves
    Stage s;
    Player p(s);
    p.now.shot = {View::face, 0};
    s.world = room(3);
    expect(p.open(), "opens");
    p.now.shot = {View::feet, 0};
    p.run(3);
    expect(p.live() && p.shown.view == View::face && !p.shown.as_wanted && std::string_view(p.shown.line) == "Too little room here to show the shoes. Take a few steps.", std::string("no room for the shoes: ") + p.shown.line);
    s.world.clear();
    p.run(8);
    expect(p.live() && p.shown.view == View::feet && p.shown.as_wanted && !*p.shown.line, "there is room again: the shoes come by themselves");
    clean(s, "from face to feet");
}

void hands()
{
    for (const Wide& w : kScreens) for (const double body : {.85, 1., 1.25}) for (const Pose pose : {Pose::Standing, Pose::Leaning}) for (const float side : {50.f, -50.f}) for (const bool answers : {true, false}) {
        if (!answers && pose == Pose::Leaning) continue; // the place beside her hip is only a stand-in for hanging arms
        Stage s;
        s.body = body;
        s.pose = pose;
        Player p(s);
        p.now.free_from = static_cast<float>(w.now);
        p.now.aspect = static_cast<float>(w.aspect);
        p.now.shot = {View::hands, side};
        const std::string what = fmt("%s, body %.2f, %s, the %s hand%s", w.name, body, pose == Pose::Leaning ? "leaning" : "standing", side > 0 ? "left" : "right", answers ? "" : ", which has no bone");
        s.no_hands = !answers;
        if (!expect(p.open(), what + ": there is a picture")) { report(p); continue; }
        p.run(3);
        const Camera& c = *s.ours();
        double out = -9, near_by = 0;
        for (const V3 q : s.outline(View::hands, side < 0)) { const Seen d = see(c, q, w.aspect); out = std::max({out, w.now - d.x, d.x - 1, -d.y, d.y - .8}); }
        near_by = .01 / (2 * std::tan(c.lens * kRad / 2) * length(c.at - s.bone(side > 0 ? 4 : 5))) * 1080;
        expect(out <= 0, what + fmt(": all of it in the free part: %.4f outside", out));
        expect(near_by > 6.9, what + fmt(": a ring of 1 cm is %.1f pixels wide", near_by));
        clean(s, what);
    }
}

// A wall close to her left side: her left hand can only be seen from there, so it is the upper body, never her back with the hand behind it
void hand_behind_her()
{
    Stage s;
    s.world = {{{-9, .45, 0}, {9, .65, 3}}};
    Player p(s);
    p.now.shot = {View::hands, 50};
    expect(p.open(), "a wall at her left: there is a picture");
    const double side = around(s, *s.ours());
    expect(p.p->numbers().view != View::hands || std::abs(std::remainder(side - 90, 360)) < 101, fmt("a wall at her left: %s from %.0f", name_of(p.p->numbers().view), side));
    clean(s, "a wall at her left");
    // only the side before her and to the right is free: the rays would reach the hand from there, but they don't see that she is in between
    Stage t;
    t.world = {{{.9, -.5, 0}, {1.1, 9, 3}}, {{-9, .45, 0}, {9, .65, 3}}, {{-.7, -9, 0}, {-.5, 9, 3}}};
    Player q(t);
    q.now.shot = {View::hands, 50};
    expect(q.open() && q.p->numbers().view != View::hands && !q.shown.as_wanted, std::string("only her right side is free: not the left hand, but ") + name_of(q.p->numbers().view));
    clean(t, "only her right side is free");
}

// Cut away whatever is in between, as VANTA does
void through()
{
    for (const Wide& w : kScreens) for (const View v : kViews) {
        Stage s;
        s.world = room(3);
        s.world.push_back({{.45, -9, 0}, {.55, 9, 1.05}});
        Player p(s);
        p.now.through = p.now.far_cut = true;
        p.now.free_from = static_cast<float>(w.now);
        p.now.aspect = static_cast<float>(w.aspect);
        p.now.shot = {v, v == View::hands ? 50.f : 0.f};
        const std::string what = fmt("through walls, %s, %s", w.name, name_of(v));
        if (!expect(p.open(), what + ": opens")) continue;
        p.run(30);                     // the slow movement too
        const Camera& c = *s.ours();
        expect(p.shown.as_wanted && p.p->numbers().view == v && !p.p->numbers().tight && std::abs(around(s, c) - p.now.shot.turn) < 12, what + ": the view that was wanted, from the front");
        const double cz = std::cos(c.turn.z), sz = std::sin(c.turn.z), cx = std::cos(c.turn.x), sx = std::sin(c.turn.x);
        const auto deep = [&](V3 q) { const V3 d = q - c.at; return cx * (-sz * d.x + cz * d.y) + sx * d.z; };
        double nearest = 99, farthest = 0;
        for (const V3 q : s.outline(v)) { nearest = std::min(nearest, deep(q)); farthest = std::max(farthest, deep(q)); }
        expect(nearest > c.near_clip + .3, what + fmt(": nothing of her is cut: she begins at %.2f m, cut at %.2f", nearest, c.near_clip));
        expect(farthest < c.far_clip - 1, what + fmt(": nor behind: %.2f m, cut at %.2f", farthest, c.far_clip));
        if (v == View::whole || v == View::legs) expect(c.near_clip > 1.5, what + ": the wall in between is cut away");
        p.now.through = p.now.far_cut = false;
        p.run(4);
        expect(!p.live() || (std::abs(s.ours()->near_clip - .1) < .01 && s.ours()->far_clip > 1000), what + ": switched off: as before");
        clean(s, what);
    }
}

// Things pass between her and the camera, long after opening, with the slow movement on
void passing()
{
    struct Thing { const char* name; double speed, length, tall; int every; double stops; };
    for (const Thing& t : {Thing{"somebody walks past", 1.4, .35, 1.8, 0, 0}, {"a slow car", 4.2, 4.5, 1.45, 0, 0}, {"a car at 30 km/h", 8.3, 4.5, 1.45, 0, 0}, {"somebody every 8 s", 1.4, .35, 1.8, 8, 0}, {"a car that stops for 12 s", 4.2, 4.5, 1.45, 0, 12}, {"somebody who stops for 12 s", 1.4, .35, 1.8, 0, 12}}) {
        Stage s;
        s.body = .97;
        s.breath = 0;
        Player p(s);
        expect(p.open(), "opens");
        p.run(20);
        const double normal = p.p->numbers().distance;
        double jump = 0, farthest = 0, nearest = 99;
        int searches = 0, dark = 0;
        const std::size_t from = p.log.size();
        V3 last = s.ours()->at;
        float before = 0;
        const double stops_at = t.length / 2 / t.speed + 3 / t.speed;
        for (int i = 0; i < 60'000 / 16; ++i) {
            double at = i * .016;
            if (t.every) at = std::fmod(at, t.every);
            if (t.stops > 0) at = at < stops_at ? at : std::max(stops_at, at - t.stops);
            const double y = -3 + at * t.speed;
            s.world.clear();
            if (y < 14) s.world = {{{2.5, y - t.length, 0}, {t.length > 1 ? 4.3 : 3., y, t.tall}, t.length < 1}};
            p.tick(16);
            if (!expect(s.ours() != nullptr, std::string(t.name) + ": there is a picture all the time")) { report(p); return; }
            if (p.shown.curtain < 1 && before < 1) jump = std::max(jump, length(s.ours()->at - last));
            dark += p.shown.curtain >= 1 && before < 1;
            before = p.shown.curtain;
            last = s.ours()->at;
            farthest = std::max(farthest, std::abs(around(s, *s.ours())));
            nearest = std::min(nearest, p.p->numbers().distance);
        }
        for (std::size_t i = from; i < p.log.size(); ++i) searches += p.log[i].find("is looked for") != std::string::npos;
        std::cout << fmt("  %s: at most %.2f m in a tick, %d searches, dark %d times, side at most %.0f, at the end %+.0f, distance %.2f of %.2f\n", t.name, jump, searches, dark, farthest, around(s, *s.ours()), p.p->numbers().distance, normal);
        if (t.stops == 0) expect(jump < .05 && searches == 0 && farthest < 6 && dark == 0 && nearest > normal * .95, std::string(t.name) + ": the camera doesn't mind");
        else expect(searches > 0 && dark > 0 && jump < .3, std::string(t.name) + ": another place, in the dark, no jump");
        expect(std::none_of(p.log.begin() + static_cast<std::ptrdiff_t>(from), p.log.end(), [](auto& l) { return l.find("on its way the camera") != l.npos; }), std::string(t.name) + ": it is dark before the camera sets off");
        expect(std::abs(around(s, *s.ours())) < 5 && std::abs(p.p->numbers().distance - normal) < .15, std::string(t.name) + ": a minute later she is filmed from the front again");
        clean(s, t.name);
    }
    { // something hides only her head
        Stage s;
        Player p(s);
        expect(p.open(), "opens");
        p.run(3);
        const Box sign{{1.0, -.35, 1.45}, {1.2, .35, 1.9}};
        s.world = {sign};
        expect(s.hit(s.bone(0), s.ours()->at) && !s.hit(s.place + V3{0, 0, .9}, s.ours()->at), "a sign before her head, the way to her middle is free");
        p.run(8);
        if (!s.ours()) report(p);
        expect(p.live() && s.ours() && !s.hit(s.bone(0), s.ours()->at), "a few seconds later her head can be seen");
        clean(s, "a sign");
    }
    { // a car before her: her top from the front, over the car
        Stage s;
        s.world = {{{1.0, -2.2, 0}, {2.8, 2.3, 1.45}}};
        Player p(s);
        p.now.shot = {View::upper, 0};
        const bool on = p.open();
        if (!expect(on && s.ours() && std::abs(around(s, *s.ours())) < 10, fmt("a car before her: her top from %.0f degrees", s.ours() ? around(s, *s.ours()) : 999))) report(p);
        clean(s, "a car before her");
    }
}

void drift()
{
    Stage s;
    Player p(s);
    expect(p.open(), "opens");
    double fastest = 0, most = 0, after = 0;
    std::optional<double> last;
    for (int i = 0; i < 6000; ++i) {
        p.tick(16);
        const double a = std::atan2(s.ours()->at.y - s.place.y, s.ours()->at.x - s.place.x) / kRad;
        if (last && i > 250) { const double v = std::abs(std::remainder(a - *last, 360)) / .016; fastest = std::max(fastest, v); }
        last = a;
        if (i > 250) most = std::max(most, std::abs(around(s, *s.ours())));
    }
    expect(most > 1.5 && most < 3, fmt("it drifts %.1f degrees to each side", most));
    expect(fastest < .75, fmt("at most %.2f degrees a second", fastest)); // the float places alone give 0.05
    p.now.turn = .01f; p.tick(16);
    p.run(.3);
    const double a = around(s, *s.ours());
    p.run(3);
    after = std::abs(std::remainder(around(s, *s.ours()) - a, 360));
    expect(after < .15, fmt("after a touch it rests: %.2f degrees in 3 s", after));
    p.now.drift = 0;
    p.run(8);
    const double b = around(s, *s.ours());
    p.run(8);
    expect(std::abs(std::remainder(around(s, *s.ours()) - b, 360)) < .1, "switched off: it stands still");
    // a wall at the end of its way: it stays out
    Stage t;
    t.world = {{{2, .28, 0}, {9, .5, 3}}, {{2, -.5, 0}, {9, -.28, 3}}};
    Player q(t);
    expect(q.open(), "in a narrow lane");
    q.run(5);
    const double c = around(t, *t.ours());
    q.run(15);
    expect(std::abs(around(t, *t.ours()) - c) < .3, "no room to drift: it stands still");
}

void rates() // the same path at 84, 37 and 10 ticks a second
{
    std::map<int, std::vector<V3>> paths;
    for (const int hz : {84, 37, 10, 2}) {
        Stage s;
        s.breath = 0;
        Player p(s);
        const int ms = 1000 / hz;
        p.now.drift = 0;
        p.now.show = true;
        p.until([&] { return p.live() && p.shown.curtain == 0; }, 40, ms);
        p.run(6, ms);
        expect(p.live(), fmt("%d ticks a second: it opens", hz));
        p.now.shot = {View::upper, 90};
        const std::size_t before = p.log.size();
        while (std::none_of(p.log.begin() + static_cast<std::ptrdiff_t>(before), p.log.end(), [](auto& l) { return l.find("moving there") != l.npos; }) && s.now < 60'000) p.tick(ms);
        const std::int64_t start = s.now;
        double over = 0;
        std::vector<V3> path;
        for (int i = 0; i < 20; ++i) {
            while (s.now < start + (i + 1) * 100) p.tick(ms);
            path.push_back(s.ours()->at - s.place);
            over = std::max(over, around(s, *s.ours()) - 90);
        }
        p.run(4, ms);
        over = std::max(over, around(s, *s.ours()) - 90);
        expect(over < .5, fmt("%d ticks a second: never beyond the goal: %.2f degrees", hz, over));
        expect(std::abs(around(s, *s.ours()) - 90) < 1, fmt("%d ticks a second: arrives: %.1f", hz, around(s, *s.ours())));
        paths[hz] = path;
        clean(s, fmt("%d ticks a second", hz));
    }
    for (const int hz : {37, 10}) {
        double most = 9;               // the first step may come up to a tick later or earlier
        for (int late = 0; late <= 1; ++late) {
            double m = 0;
            for (int i = 0; i + late < 20; ++i) m = std::max(m, length(paths[hz][static_cast<std::size_t>(i)] - paths[84][static_cast<std::size_t>(i + late)]));
            most = std::min(most, m);
        }
        expect(most < .4, fmt("%d and 84 ticks a second: at most %.2f m apart on the way", hz, most));
    }
}

void views()
{
    const auto is = [](std::string_view kind, std::string_view name, View v, float turn) { const Shot s = shot_for(kind, name); expect(s.view == v && s.turn == turn, fmt("%.*s / %.*s: %s %.0f", static_cast<int>(kind.size()), kind.data(), static_cast<int>(name.size()), name.data(), name_of(s.view), s.turn)); };
    is("Shoes", "Boots 3", View::feet, 0); is("Hoodies", "", View::upper, 0); is("Pants", "Cargo pants 17, type 1", View::legs, 0); is("Glasses", "Aviator", View::face, 0);
    is("Dresses and jumpsuits", "Red dress", View::whole, 0); is("Something new", "x", View::whole, 0); is("", "", View::whole, 0); is("Car parts", "Bumper", View::keep, 0);
    is("Toenails", "Black Gel, toenails", View::feet, 0); is("Fingernails", "Black Gel, short nails", View::hands, 50); is("Rings", "Ring 4", View::hands, 50); is("Bracelets", "Bangle bracelet, right - shape 2, version 1", View::hands, -50);
    is("Watches", "Watch 1", View::hands, 50); is("Gloves", "Gloves", View::hands, 50); is("Other tattoos", "Tattoo, right hand - design 5", View::hands, -50); is("Other tattoos", "Tattoo, left wrist, outer side - design 5", View::hands, 50);
    is("Other tattoos", "Tattoo, left and right hand - design 5", View::hands, 50); is("Other tattoos", "Tattoo, right shoulder - design 5", View::upper, -40);
    is("Other tattoos", "Tattoo, left forearm - design 245", View::upper, 40); is("Other tattoos", "Tattoo, right forearm, outer side - design 2", View::upper, -40);
    is("Other tattoos", "Tattoo, left lower leg, back side - design 7", View::legs, 180); is("Other tattoos", "Tattoo, left leg sleeve - design 7", View::legs, 40);
    is("Other tattoos", "Tattoo, back, whole - design 3", View::upper, 180); is("Other tattoos", "Tattoo, right butt - design 3", View::legs, 180);
    is("Other tattoos", "Tattoo, neck, back side - design 3", View::face, 180); is("Other tattoos", "Tattoo, left and right forearm - design 1", View::upper, 0);
    is("Other tattoos", "Tattoo, left beside the ear, front side - design 1", View::face, 40); is("Other tattoos", "Tattoo, right ribs - design 1", View::upper, -60);
    is("Shop tattoos", "Come Back", View::whole, 0); is("Shop tattoos", "Panther Head", View::whole, 0); is("Other tattoos", "Tattoo, ", View::whole, 0); is("Other tattoos", std::string(4000, 'x'), View::whole, 0);
    if (!g_items) return;
    std::ifstream in(g_items);
    if (!expect(in.good(), "the list of items is there")) return;
    std::string line;
    std::map<std::string, int> tattoos, kinds;
    int all = 0, unknown = 0;
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::istringstream cells(line);
        std::string id, name, tab, kind;
        std::getline(cells, id, '\t'); std::getline(cells, name, '\t'); std::getline(cells, tab, '\t'); std::getline(cells, kind, '\t');
        const Shot s = shot_for(kind, name);
        if (tab == "Tattoos") {
            ++all;
            if (!name.starts_with("Tattoo, ")) { ++unknown; expect(s == Shot{}, "no place in the name: " + name); }
            ++tattoos[std::string(name_of(s.view)) + fmt(" %.0f", std::abs(s.turn))];
        } else ++kinds[name_of(s.view)];
    }
    expect(all == 5275 && unknown == 1026, /* 5273 until the scan brought two more */ fmt("%d tattoos, %d without a place", all, unknown));
    expect(tattoos["whole body 0"] <= 1026 + 13 + 6, fmt("%d tattoos end at the whole body", tattoos["whole body 0"]));
    std::cout << "  tattoos:";
    for (auto& [k, v] : tattoos) std::cout << " " << k << ": " << v << ";";
    std::cout << "\n  other pieces:";
    for (auto& [k, v] : kinds) std::cout << " " << k << ": " << v << ";";
    std::cout << "\n";
}
// ---- what the real game showed ----
// The balcony: a solid railing before her, something low at her left, the house at her right. Nearly the same sides are free as in the log,
// and the upper body comes out as there: from the front, 2.97 m, cost 0.15, hips hidden
const World kBalcony = {{{.36, -9, 0}, {.50, 9, 1.14}}, {{-.7, 2.4, 0}, {.4, 3.3, 1.12}}, {{-1.2, -1.8, 0}, {9, -1.6, 3}}};
struct Part { double left = 9, right = -9, top = 9, low = -9; }; // of the picture
Part part(const Stage& s, View v, double aspect)
{
    Part q;
    for (const V3 p : s.outline(v)) { const Seen a = see(*s.ours(), p, aspect); q = {std::min(q.left, a.x), std::max(q.right, a.x), std::min(q.top, a.y), std::max(q.low, a.y)}; }
    return q;
}
bool too_little(const Player& p) { return std::string_view(p.shown.line).find("Too little room") != std::string_view::npos; }

void balcony()
{
    for (const double from : {.775, .7125}) {
        Stage s;
        s.pose = Pose::Balcony; s.body = kReal; s.world = kBalcony; s.heading = 85;
        Player p(s);
        p.now.free_from = static_cast<float>(from);
        if (!expect(p.open(), "the balcony: opens")) { report(p); return; }
        p.run(2);
        const auto n = p.p->numbers();
        expect(std::abs(n.legs - 1.47) < .02 && std::abs(n.upright - .82) < .01 && std::abs(n.span - .555) < .01, fmt("the pretend balcony has the numbers of the log: legs %.2f, upright %.2f, span %.3f", n.legs, n.upright, n.span));
        for (const View v : {View::upper, View::legs, View::feet, View::face, View::feet, View::whole, View::face}) {
            p.now.shot = {v, 0};
            double nearest = 99;
            bool said = false;
            for (int i = 0; i < 250; ++i) {
                p.tick(16);
                if (v != View::whole) said = said || *p.shown.line || !p.shown.as_wanted;
                if (s.ours() && p.shown.curtain < 1) nearest = std::min(nearest, p.p->numbers().distance);
            }
            const std::string what = fmt("the balcony from %.3f, %s", from, name_of(v));
            if (v == View::whole) { // the railing hides her legs from the front: her upper body then, and never from behind (G2)
                expect(p.live() && s.ours() && p.shown.view == View::upper && !p.shown.as_wanted && std::abs(around(s, *s.ours())) < 10 && std::string_view(p.shown.line).find("Step away") != std::string_view::npos, what + ": her upper body from the front, and why: " + p.shown.line);
                continue;
            }
            if (!expect(p.live() && s.ours() && p.shown.view == v, what + ": there is a picture")) { report(p); return; }
            const Part q = part(s, v, p.now.aspect);
            std::cout << "  " << what << fmt(": side %+.0f, %.2f m, on the way at least %.2f m; %.2f to %.2f across, %.2f to %.2f down\n", around(s, *s.ours()), p.p->numbers().distance, nearest, q.left, q.right, q.top, q.low);
            expect(!said, what + ": it fits, so nothing is said about too little room (P2)");
            expect(outside(s, v, from, down(v), p.now.aspect, p.p->numbers().tight) <= 0, what + ": all of it in the free part");
            expect(nearest > .85, what + fmt(": the camera keeps its distance on the way: %.2f m (P7)", nearest));
            if (v == View::legs) expect(!p.p->numbers().tight && std::abs(around(s, *s.ours()) - 90) < 8, what + ": from her left side like in the log, with nothing cut off, shoes too");
            if (v == View::face) expect((q.top + q.low) / 2 < .43, what + fmt(": her face is not low: %.2f (P3)", (q.top + q.low) / 2));
            if (v == View::legs || v == View::feet) expect((q.right - q.left) / (1 - from) > .70, what + fmt(": near enough to fill %.2f of the free part (P3)", (q.right - q.left) / (1 - from)));
            if (v == View::feet) expect((q.top + q.low) / 2 > .44, what + fmt(": not in the upper half: %.2f (P3)", (q.top + q.low) / 2));
        }
        clean(s, "the balcony");
    }
}

void head_moves()                      // P5
{
    for (const double from : {.775, .7125}) for (const double turned : {0., 70., -70.}) {
        Stage s;
        s.body = kReal;
        s.head_turn = turned;
        Player p(s);
        p.now.free_from = static_cast<float>(from);
        p.now.shot = {View::face, 0};
        expect(p.open(), "opens");
        p.run(3);
        double worst = -9, calm = 0;
        for (int i = 0; i < 600; ++i) { const V3 at = s.ours()->at; p.tick(16); calm = std::max(calm, length(s.ours()->at - at)); worst = std::max(worst, outside(s, View::face, from, 1, p.now.aspect)); }
        expect(worst <= 0 && calm < .002, fmt("she looks %.0f degrees aside: %.3f outside, at most %.4f m a tick", turned, worst, calm));
        // she shifts her weight from one foot to the other and leans over to him
        const auto start = s.now;
        for (int i = 0; i < 900; ++i) {
            const double t = static_cast<double>(s.now - start) / 1000;
            s.head_aside = .13 * std::sin(2 * std::numbers::pi * t / 2.6);
            p.tick(16);
            worst = std::max(worst, outside(s, View::face, from, 1, p.now.aspect));
        }
        expect(worst <= 0, fmt("free from %.3f, she looks %.0f degrees aside and moves her head: at most %.3f outside (P5)", from, turned, worst));
        clean(s, "her head");
    }
}

void companion()                       // P6
{
    struct Where { const char* name; Box box; bool moves; };
    for (const Where& w : {Where{"beside her", {{-.25, -.80, 0}, {.25, -.30, 1.8}, true}, true}, {"before her, at one side", {{.7, .15, 0}, {1.1, .55, 1.8}, true}, true}, {"a wall at one side", {{-.25, -.80, 0}, {.25, -.45, 1.8}}, false}, {"far away", {{-.25, -2.6, 0}, {.25, -2.1, 1.8}, true}, false}, {"a plant beside her", {{-.25, -.80, 0}, {.25, -.30, 1.8}, false, true}, false}}) {
        Stage s;
        s.body = kReal;
        s.world = {w.box};
        Player p(s);
        expect(p.open(), "opens");
        p.run(2);
        const double side = around(s, *s.ours());
        // does he stand in the free part, or half behind the menu?
        bool there = false;
        const V3 he = s.to_world({(w.box.low.x + w.box.high.x) / 2, (w.box.low.y + w.box.high.y) / 2, 1.2}) - s.ours()->at, she = s.to_world({0, 0, 1.2}) - s.ours()->at;
        const double far_off = std::hypot(she.x, she.y), deep = (he.x * she.x + he.y * she.y) / far_off, beside = (he.x * she.y - he.y * she.x) / far_off * far_off / std::max(deep, .1); // to the right of her, as far as it looks from there
        there = deep < far_off + .3 && beside > -.85 && beside < .75; // behind her he may stand
        std::cout << "  somebody " << w.name << fmt(": filmed from %+.0f%s\n", side, there ? ", he is in the picture" : "");
        if (w.moves) expect(std::abs(side) > 20 && std::abs(side) < 80 && !there, std::string(w.name) + fmt(": a side near by where he isn't in the picture: %.0f (P6)", side));
        else expect(std::abs(side) < 5, std::string(w.name) + fmt(": no reason to go anywhere: %.0f", side));
        clean(s, w.name);
    }
    // everywhere else there are walls: then he is in the picture, and that is all right
    Stage s;
    s.body = kReal;
    s.world = {{{-.25, -.80, 0}, {.25, -.30, 1.8}, true}, {{-9, 1.2, 0}, {9, 1.4, 3}}, {{-9, -1.4, 0}, {9, -1.2, 3}}, behind(-1.2)};
    Player p(s);
    expect(p.open() && std::abs(around(s, *s.ours())) < 10 && p.shown.view == View::whole, "only one side is free: she is filmed whole with him beside her");
    const std::size_t lines = p.log.size();
    p.run(20);
    expect(std::none_of(p.log.begin() + static_cast<std::ptrdiff_t>(lines), p.log.end(), [](auto& l) { return l.find("moving there") != l.npos; }), "and it stays like that");
    clean(s, "one side free");
}

void hand_wall()                       // P4
{
    for (const double way : {1., -1.}) {
        Stage s;
        s.body = kReal;
        s.world = {{{-1.4, -9, 0}, {-1.2, 9, 3}}}; // a wall behind her
        Player p(s);
        expect(p.open(), "opens");
        p.run(2);
        const std::size_t lines = p.log.size();
        double farthest = 0, back = 0, nearest = 99, now = 0, longest = 0;
        const auto look = [&] { const double a = around(s, *s.ours()) * way; farthest = std::max(farthest, a); back = std::max(back, farthest - a); nearest = std::min(nearest, p.p->numbers().distance); longest = std::max(longest, blocked_for(s, p, now, 16)); };
        for (int i = 0; i < 190; ++i) { p.now.turn = static_cast<float>(1.6 * way); p.tick(16); look(); } // the key is held for 3 s, 100 degrees a second
        for (int i = 0; i < 190; ++i) { p.tick(16); look(); }
        const double end = around(s, *s.ours()) * way;
        std::cout << fmt("  turned towards the wall: stops at %+.0f, swung back %.1f, nearest %.2f m\n", end * way, back, nearest);
        expect(farthest > 95 && farthest < 160 && back < 2, fmt("it stops at the wall: at %.0f, and swings back %.1f degrees at most (P4)", farthest, back));
        expect(nearest > 1 && longest <= 16, fmt("%.2f m from her at least, blocked for %.0f ms", nearest, longest));
        expect(std::none_of(p.log.begin() + static_cast<std::ptrdiff_t>(lines), p.log.end(), [](auto& l) { return l.find("is looked for") != l.npos; }), "and no other side is looked for");
        for (int i = 0; i < 40; ++i) { p.now.turn = static_cast<float>(-1.6 * way); p.tick(16); }
        p.run(1);
        expect(std::abs(end - around(s, *s.ours()) * way - 64) < 4, "the other way it turns at once");
        clean(s, "a wall behind her");
    }
}

// By hand, up and down and with a quick mouse: it stops at a ceiling and at something low, and never jumps past somebody
void hand_stops()
{
    for (const double slow : {5., 400.}) { // 400: every ray takes long, so there is only one a tick
        for (const View v : {View::whole, View::upper, View::legs, View::feet}) for (const double way : {1., -1.}) {
            Stage s;
            s.body = kReal; s.ray_takes = slow;
            s.world = {{{-9, -9, 2.4}, {9, 9, 2.6}}, {{1.0, -9, 0}, {1.1, 9, .5}}};
            Player p(s);
            p.now.shot = {v, 0};
            if (!expect(p.open(), "opens")) return;
            p.run(2);
            const double before = around(s, *s.ours());
            double now = 0, longest = 0;
            bool dark = false;
            for (int i = 0; i < 390; ++i) { if (i < 90) p.now.tilt = static_cast<float>(.8 * way); p.tick(16); if (!s.ours()) { dark = true; break; } dark = dark || p.shown.curtain > 0; longest = std::max(longest, blocked_for(s, p, now, 16)); }
            expect(!dark && longest <= 100, fmt("%s, tilted by %+.0f with a ray of %.0f us: it stays %s, blocked for %.0f ms", name_of(v), way, slow, dark ? "NOT bright" : "bright", longest));
            if (s.ours()) expect(std::abs(around(s, *s.ours()) - before) < 3, "and at its side");
            clean(s, "tilted");
        }
        for (const int step : {16, 100}) {
            Stage s;
            s.body = kReal; s.ray_takes = slow;
            s.world = {{{-.2, 1.2, 0}, {.2, 1.6, 1.8}, true}};
            Player p(s);
            if (!expect(p.open(), "opens")) return;
            p.run(2, step);
            double farthest = -999, back = 0;
            for (int i = 0; i < 5'000 / step; ++i) { if (i < 1'000 / step) p.now.turn = static_cast<float>(.7 * step); p.tick(step); const double a = around(s, *s.ours()); farthest = std::max(farthest, a); back = std::max(back, farthest - a); }
            expect(farthest > 0 && farthest < 85 && back < 3, fmt("a quick mouse, %d ms a tick, ray %.0f us: it stops before him at %.0f and swings back %.0f", step, slow, farthest, back));
            clean(s, "a quick mouse");
        }
    }
}

// Only one ray a tick: the watch on the way to the camera must leave some for the search
void one_ray()
{
    Stage s;
    s.body = kReal; s.ray_takes = 400;
    Player p(s);
    if (!expect(p.open(), "opens")) return;
    p.run(2);
    for (const bool turning : {false, true}) for (const View v : {View::face, View::feet, View::upper, View::whole}) {
        p.now.shot = {v, 0};
        for (int i = 0; i < 190; ++i) { if (turning) p.now.turn = .5f; p.tick(16); }
        expect(s.most_rays <= 3 && s.rays_this_tick <= 1, "one ray a tick");
        expect(p.live() && p.shown.view == v && p.shown.as_wanted, std::string("with one ray a tick it still changes to: ") + name_of(v));
    }
    clean(s, "one ray a tick");
}

// The hand is filmed where it is from the first moment: it drifted there from her hip for 2 s (seen in the real game)
void hand_at_once()
{
    Stage s;
    s.pose = Pose::Balcony; s.body = kReal; s.heading = 85; // no railing yet: her wrists would be inside it
    Player p(s);
    p.now.drift = 0;
    if (!expect(p.open(), "opens")) return;
    p.run(2);
    for (const float hand : {50.f, -50.f}) {
        p.now.shot = {View::hands, hand};
        std::optional<V3> first;
        double off = 0;
        for (int i = 0; i < 250; ++i) { p.tick(16); if (i > 115) { if (!first) first = s.ours()->at; off = std::max(off, length(s.ours()->at - *first)); } }
        expect(p.shown.view == View::hands && off < .03, fmt("the hand: shown, the camera is there after 1.8 s, and moves %.3f m more", off));
        // and the search has looked from the hand itself
        for (const std::string& l : p.log) if (l.find("too near to something") != l.npos || l.find("too near (") != l.npos) expect(false, "the hand: " + l);
    }
    s.world = kBalcony;
    // quickly from one to the next: never in her face
    std::mt19937 random(5);
    double nearest = 99;
    for (int i = 0; i < 80; ++i) {
        p.now.shot = {kViews[random() % 6], random() % 2 ? 50.f : -50.f};
        for (int k = static_cast<int>(random() % 120) + 5; k > 0; --k) { p.tick(16); if (s.ours() && p.shown.curtain < .7f) for (const V3 q : s.outline(View::whole)) nearest = std::min(nearest, length(q - s.ours()->at)); }
    }
    expect(nearest > .45, fmt("80 quick changes on the balcony: %.2f m from her body at least", nearest));
    clean(s, "the hand on the balcony");
}

// Something low before one shoe: both have to be seen, so it is another side
void both_shoes()
{
    Stage s;
    s.world = {{{.40, .06, 0}, {.60, .40, .35}}};
    Player p(s);
    p.now.shot = {View::feet, 0};
    if (!expect(p.open(), "opens")) return;
    p.run(2);
    const auto seen = [&](V3 eye) { int n = 0; for (const int foot : {2, 3}) n += !s.hit(s.bone(foot) + s.to_world({.14, 0, -.05}) - s.place, eye); return n; };
    expect(seen(s.to_world({2.8, 0, .85})) == 1, "from the front one shoe is hidden");
    expect(p.shown.view == View::feet && seen(s.ours()->at) == 2, fmt("both shoes are seen, from %+.0f", around(s, *s.ours())));
    clean(s, "one shoe hidden");
}

// The line and the menu's word only when the search is over (P2)
void line_at_change()
{
    Stage s;
    Player p(s);
    expect(p.open(), "opens");
    for (const View v : {View::upper, View::legs, View::feet, View::face, View::hands, View::whole}) {
        p.now.shot = {v, 0};
        bool said = false;
        for (int i = 0; i < 100; ++i) { p.tick(16); said = said || *p.shown.line || !p.shown.as_wanted; }
        expect(!said && p.shown.view == v, std::string("nothing is said while it changes to: ") + name_of(v));
    }
    s.world = room(2.2);
    p.run(8);
    p.now.shot = {View::feet, 0};
    p.run(3);
    expect(p.shown.view == View::feet || !p.live() || (too_little(p) && !p.shown.as_wanted), "and when it really doesn't fit, it is said");
    clean(s, "changing views");
}
} // namespace

int main(int argc, char** argv)
{
    std::string only;
    for (int i = 1; i < argc; ++i) if (std::string_view(argv[i]).ends_with(".tsv")) g_items = argv[i]; else only = argv[i];
    return check::run({{"math", math}, {"views", views}, {"framing", framing}, {"by-hand", by_hand}, {"walls", walls}, {"front-first", front_first}, {"fresh-view", fresh_view}, {"changing", changing}, {"rooms", rooms}, {"hands", hands}, {"hand-behind-her", hand_behind_her}, {"through", through}, {"passing", passing}, {"drift", drift}, {"rates", rates}, {"balcony", balcony}, {"head", head_moves}, {"companion", companion}, {"hand-wall", hand_wall}, {"line", line_at_change}, {"shoes", both_shoes}, {"hand-stops", hand_stops}, {"one-ray", one_ray}, {"hand-at-once", hand_at_once}}, only);
}
