#include "stage.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace stage {
using namespace ace::preview;
namespace {
struct Known { int args; bool person; }; // how many cells each native takes, and whether the first two are the person
const std::map<std::uint64_t, Known>& known()
{
    static const std::map<std::uint64_t, Known> k = {
        {used::kCreate, {2, false}}, {used::kCamExists, {1, false}}, {used::kCoord, {4, false}}, {used::kRot, {5, false}}, {used::kFov, {2, false}}, {used::kNear, {2, false}}, {used::kFar, {2, false}},
        {used::kActive, {2, false}}, {used::kShowScript, {6, false}}, {used::kRendering, {1, false}}, {used::kDestroy, {2, false}}, {used::kGameCam, {0, false}}, {used::kCinematic, {0, false}},
        {used::kFirstPerson, {0, false}}, {used::kKeepIdleAway, {1, false}}, {used::kCutscene, {0, false}}, {used::kSwitching, {0, false}}, {used::kMission, {0, false}}, {used::kThread, {0, false}},
        {used::kPed, {0, false}}, {used::kCoords, {3, true}}, {used::kDead, {3, true}}, {used::kInVehicle, {5, true}}, {used::kOffset, {4, true}}, {used::kBoneIndex, {3, true}},
        {used::kBonePlace, {3, true}}, {used::kSpeed, {2, true}}, {used::kGettingIn, {2, true}}, {used::kSwimming, {2, true}}, {used::kUnderWater, {2, true}}, {used::kFalling, {2, true}},
        {used::kFallen, {2, true}}, {used::kJumping, {2, true}}, {used::kClimbing, {2, true}}, {used::kLadder, {2, true}}, {used::kInAir, {2, true}}, {used::kParachute, {2, true}},
        {used::kFighting, {4, true}}, {used::kVisible, {2, true}}, {used::kRay, {8, false}}, {used::kRayAnswer, {6, false}}, {used::kLamp, {7, false}}, {used::kIsPerson, {2, false}}};
    return k;
}
float number(std::uint64_t cell) { return std::bit_cast<float>(static_cast<std::uint32_t>(cell)); }
V3 vec(const std::uint64_t* c) { return {number(c[0]), number(c[0] >> 32), number(c[1])}; }
void give(Call& c, V3 v)
{
    c.returns[0] = std::bit_cast<std::uint32_t>(static_cast<float>(v.x)) | std::uint64_t{std::bit_cast<std::uint32_t>(static_cast<float>(v.y))} << 32;
    c.returns[1] = std::bit_cast<std::uint32_t>(static_cast<float>(v.z));
}
std::string hex(std::uint64_t h) { char t[24]; std::snprintf(t, sizeof t, "%016llX", static_cast<unsigned long long>(h)); return t; }
} // namespace

Stage::Stage() = default;
std::vector<std::uint64_t> Stage::natives() { std::vector<std::uint64_t> out; for (auto& [h, k] : known()) out.push_back(h); return out; }

V3 Stage::to_world(V3 p) const
{
    const double a = heading * kRad;
    return place + V3{p.x * std::cos(a) - p.y * std::sin(a), p.x * std::sin(a) + p.y * std::cos(a), p.z};
}
V3 Stage::bone(int which) const // 1.78 m: head bone at 1.60, pelvis at 0.96, ankles at 0.10
{
    if (which > 3) {                   // the wrists of hanging arms, or on the railing
        const double y = which == 4 ? 1 : -1;
        if (pose == Pose::Leaning || pose == Pose::Balcony) return to_world(V3{.42, .10 * y, 1.10} * body);
        return bone(1) + (to_world(V3{.05, .26 * y, -.05} * body) - place);
    }
    const double b = breath * std::sin(static_cast<double>(now) / 4000 * 2 * 3.14159265);
    V3 p;
    switch (pose) {
    case Pose::Standing: p = which == 0 ? V3{.02, 0, 1.60 + b} : which == 1 ? V3{0, 0, .96} : V3{0, which == 2 ? .11 : -.11, .10}; break;
    case Pose::Leaning: p = which == 0 ? V3{.24, .02, 1.49 + b} : which == 1 ? V3{-.04, 0, .93} : which == 2 ? V3{-.12, .12, .10} : V3{.10, -.12, .12}; break;
    case Pose::Balcony: p = which == 0 ? V3{.25, .02, 1.565 + b} : which == 1 ? V3{-.12, 0, 1.04} : which == 2 ? V3{.02, .035, .10} : V3{-.25, -.035, .10}; break;
    case Pose::Sitting: p = which == 0 ? V3{.05, 0, 1.13 + b} : which == 1 ? V3{0, 0, .50} : V3{.42, which == 2 ? .12 : -.12, .10}; break;
    case Pose::Lying: p = which == 0 ? V3{.75, 0, .15 + b} : which == 1 ? V3{.1, 0, .13} : V3{-.75, which == 2 ? .1 : -.1, .10}; break;
    case Pose::Crouching: p = which == 0 ? V3{.2, 0, 1.05 + b} : which == 1 ? V3{-.1, 0, .50} : V3{0, which == 2 ? .12 : -.12, .10}; break;
    }
    if (which == 0) p.y += head_aside / body;
    return to_world(p * body);
}
std::vector<V3> Stage::outline(View part, bool right_hand) const
{
    std::vector<V3> out;
    // round the bones, so it follows every pose. In her own directions: x ahead, y left
    const auto at = [&](V3 bone_place, V3 off) { out.push_back(bone_place + (to_world(off * body) - place)); };
    const auto ring = [&](V3 middle, double z, double wide, double deep) { for (int i = 0; i < 16; ++i) { const double a = i * 22.5 * kRad; at(middle, {deep * std::cos(a), wide * std::sin(a), z}); } };
    if (part == View::hands) { const V3 h = bone(right_hand ? 5 : 4); ring(h, .06, .035, .035); ring(h, -.06, .05, .04); ring(h, -.17, .04, .05); return out; } // cuff, palm, finger tips
    const V3 head = bone(0), pelvis = bone(1), feet[2] = {bone(2), bone(3)}, up = head - pelvis;
    if (part == View::whole || part == View::upper || part == View::face) {
        ring(head, .18, .06, .06); ring(head, .05, .10, .12); ring(head, -.08, .09, .11); // head and hair
        if (head_turn != 0) at(head, {.14 * std::cos(head_turn * kRad), .14 * std::sin(head_turn * kRad), 0}); // the tip of her nose
    }
    if (part == View::whole || part == View::upper) { ring(pelvis + up * .69, 0, .23, .13); ring(pelvis + up * .3, 0, .27, .15); ring(pelvis, -.03, .25, .16); }  // shoulders, elbows, belt
    if (part == View::whole || part == View::legs) { ring(pelvis, -.03, .20, .15); ring((pelvis * 2 + feet[0] + feet[1]) * .25, 0, .16, .11); }
    if (part == View::whole || part == View::legs || part == View::feet) for (const V3 f : feet) for (const V3 p : {V3{-.09, 0, -.1}, V3{.19, 0, -.1}, V3{.17, .08, -.1}, V3{.17, -.08, -.1}, V3{0, .08, 0}, V3{0, -.08, 0}, V3{-.05, 0, .2}}) at(f, p);
    return out;
}

std::optional<double> Stage::hit(V3 a, V3 b, const Box** what) const
{
    const auto local = [&](V3 w) { const V3 d = w - place; const double h = -heading * kRad; return V3{d.x * std::cos(h) - d.y * std::sin(h), d.x * std::sin(h) + d.y * std::cos(h), d.z}; };
    const V3 p = local(a), q = local(b);
    std::optional<double> best;
    const auto test = [&](const Box& box) {
        double t0 = 0, t1 = 1;
        const double from[] = {p.x, p.y, p.z}, to[] = {q.x, q.y, q.z}, low[] = {box.low.x, box.low.y, box.low.z}, high[] = {box.high.x, box.high.y, box.high.z};
        for (int i = 0; i < 3; ++i) {
            const double d = to[i] - from[i];
            if (std::abs(d) < 1e-9) { if (from[i] < low[i] || from[i] > high[i]) return; continue; }
            const double u = (low[i] - from[i]) / d, v = (high[i] - from[i]) / d;
            t0 = std::max(t0, std::min(u, v));
            t1 = std::min(t1, std::max(u, v));
            if (t0 > t1) return;
        }
        if (!best || t0 < *best) { best = t0; if (what) *what = &box; }
    };
    static const Box ground{{-500, -500, -1}, {500, 500, 0}};
    test(ground);
    for (const Box& box : world) test(box);
    return best;
}

const Camera* Stage::ours() const { const auto it = cams_.find(showing_); return it == cams_.end() || it->second.game ? nullptr : &it->second; }
int Stage::cameras_left() const { return static_cast<int>(std::count_if(cams_.begin(), cams_.end(), [](auto& c) { return !c.second.game; })); }
int Stage::own_left() const { return static_cast<int>(std::count_if(cams_.begin(), cams_.end(), [&](auto& c) { return !c.second.game && c.second.owner == thread; })); }
bool Stage::clean(std::string* why) const
{
    std::string w;
    if (script_) w += "script cameras are still shown; ";
    if (ours()) w += "our camera has the picture; ";
    if (cameras_left()) w += "a camera is left; ";
    if (idle_kept_away) w += "the idle camera is still kept away; ";
    if (why) *why = w;
    return w.empty();
}

void Stage::update() // who has the picture, from the next frame on
{
    showing_ = 0;
    if (cutscene) picture_ = Picture::Scene;
    else if (game_took_back) picture_ = Picture::Game;
    else if (game_script_camera) picture_ = Picture::GameScript;
    else if (idle) picture_ = Picture::Idle;
    else if (script_ && now - script_since_ < shows_after) picture_ = Picture::Game;
    else if (script_) {
        for (auto& [id, c] : cams_) if (c.active && !c.game && !(refuse_type && (refuse_type == 2 || c.type == used::kCameraTypes[0])) && !(oldest_wins && showing_)) showing_ = id;
        if (showing_ && !once_) { once_ = true; shown_at_ = now; }
        picture_ = showing_ ? Picture::Script : Picture::Nobody;
    } else picture_ = Picture::Game;
}
void Stage::step(int ms)
{
    now += ms;
    if (idle_after && !idle_kept_away && now - input_at_ >= idle_after && !cutscene) idle = true;
    if (idle_kept_away) { idle = false; input_at_ = now; }
    if (loading && now - loaded_at >= 2'500) finish_loading();
    update();
}
void Stage::begin_tick()
{
    most_calls = std::max(most_calls, tick_calls);
    most_rays = std::max(most_rays, rays_this_tick);
    tick_calls = rays_this_tick = lamps_this_tick = 0;
    lamps.clear();
    lamp_power.clear();
}
void Stage::load()
{
    loading = true;
    loaded_at = now;
}
void Stage::finish_loading()
{
    loading = false;
    ++loads;
    script_ = false;                   // a guess: a load ends that too
    std::int32_t old = 0;
    for (auto& [id, c] : cams_) if (!c.game) old = id;
    cams_.clear();
    thread += 13;
    ped = {ped.lo + 0x100, 0x9};
    if (number_again && old) cams_[old] = {.type = 1, .owner = thread, .game = true, .loads = loads};
    loaded_at = now;
}
void Stage::load_unseen()
{
    const bool kept = script_;
    finish_loading();
    script_ = kept;                    // the worse case: nobody has switched it off
    now += 6'000;
}

Camera* Stage::mine(const Call& c, const char* what)
{
    const auto it = cams_.find(static_cast<std::int32_t>(c.args[0]));
    if (it == cams_.end()) { mistake(std::string("a camera that isn't there: ") + what); return nullptr; }
    if (it->second.game) { mistake(std::string("a camera of the game: ") + what); return nullptr; }
    if (it->second.owner != thread) { mistake(std::string("a camera from another script: ") + what); return nullptr; }
    return &it->second;
}

bool Stage::call(Call& c)
{
    const int nth = calls[c.hash]++;
    ++all_calls;
    ++tick_calls;
    clock += c.hash == used::kRay ? ray_takes : call_takes;
    if (watch) watch(c.hash);
    const auto k = known().find(c.hash);
    if (k == known().end()) { mistake("a native that is not on the list: " + hex(c.hash)); return false; }
    if (static_cast<int>(c.count) != k->second.args) mistake("wrong number of arguments: " + hex(c.hash));
    if (k->second.person && !(Handle{c.args[0], c.args[1]} == ped)) mistake("an old or wrong person: " + hex(c.hash));
    std::fill(std::begin(c.returns), std::end(c.returns), 0);
    const auto finite = [&](V3 v, const char* what) {
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) || length(v - place) > 15) { mistake(std::string("a place that makes no sense: ") + what); return false; }
        return true;
    };
    for (const Fault& f : faults) if (f.hash == c.hash && nth >= f.from && (!f.count || nth < f.from + f.count)) switch (f.how) {
        case Bad::None: break;
        case Bad::Silent: return false;
        case Bad::Zero: return true;
        case Bad::One: c.returns[0] = 1; return true;
        case Bad::Junk: c.returns[0] = 0x7FC00000FFC00001; c.returns[1] = 0x7F800000; return true;
    }
    if (loading) { // while the game loads, most things say nothing useful
        if (c.hash == used::kPed) return true;
    }
    const auto yes = [&](bool b) { c.returns[0] = b; return true; };
    switch (c.hash) {
    case used::kThread: c.returns[0] = static_cast<std::uint32_t>(thread); return true;
    case used::kPed: c.returns[0] = ped.lo; c.returns[1] = ped.hi; return true;
    case used::kCutscene: return yes(cutscene);
    case used::kSwitching: return yes(switching);
    case used::kMission: return yes(mission);
    case used::kInVehicle: return yes(vehicle);
    case used::kGettingIn: return yes(getting_in);
    case used::kDead: return yes(dead);
    case used::kSwimming: return yes(swimming);
    case used::kUnderWater: return yes(under_water);
    case used::kFalling: return yes(falling);
    case used::kFallen: return yes(fallen);
    case used::kJumping: return yes(jumping);
    case used::kClimbing: return yes(climbing);
    case used::kLadder: return yes(ladder);
    case used::kInAir: return yes(in_air);
    case used::kParachute: return yes(parachute);
    case used::kFighting: if (c.args[2] || c.args[3]) mistake("fighting: a second person"); return yes(fighting);
    case used::kFirstPerson: return yes(first_person);
    case used::kVisible: return yes(!invisible);
    case used::kSpeed: if (now < speed_nonsense_until) { c.returns[0] = std::bit_cast<std::uint32_t>(1.0e9f + static_cast<float>(now % 64) * 1.0e6f); return true; } c.returns[0] = std::bit_cast<std::uint32_t>(speed); return true;
    case used::kCoords: give(c, to_world({0, 0, 1.0 * body})); return true;
    case used::kOffset: { const V3 o = vec(c.args + 2); give(c, to_world(V3{o.y, -o.x, o.z + 1.0 * body})); return true; } // the game's y is her front
    case used::kBoneIndex: {
        const auto id = static_cast<std::int32_t>(c.args[2]);
        const auto at = std::find(std::begin(used::kBones), std::end(used::kBones), id);
        if (id == used::kHands[0] || id == used::kHands[1]) { c.returns[0] = no_hands ? 0xFFFFFFFF : id == used::kHands[0] ? 44 : 45; return true; }
        c.returns[0] = at == std::end(used::kBones) ? 0xFFFFFFFF : static_cast<std::uint32_t>(40 + (at - std::begin(used::kBones)));
        return true;
    }
    case used::kBonePlace: {
        const int i = static_cast<std::int32_t>(c.args[2]) - 40;
        if (i < 0 || i > 5) { mistake("a bone that isn't there"); return true; }
        if (dressing && now >= dressing->from && now < dressing->until) return true; // 0/0/0
        give(c, bone(i));
        return true;
    }
    // ---- cameras ----
    case used::kCreate: {
        if (c.args[1]) mistake("a camera made active at once");
        const auto type = static_cast<std::uint32_t>(c.args[0]);
        if (type != used::kCameraTypes[0] && type != used::kCameraTypes[1]) mistake("an unknown camera type");
        cams_[next_] = {.type = type, .owner = thread, .loads = loads};
        c.returns[0] = static_cast<std::uint32_t>(next_++);
        if (own_left() > 1) mistake("two cameras at once");
        return true;
    }
    case used::kCamExists: return yes(cams_.contains(static_cast<std::int32_t>(c.args[0])));
    case used::kRendering: return yes(showing_ && showing_ == static_cast<std::int32_t>(c.args[0]));
    case used::kCoord: { const V3 v = vec(c.args + 1); if (auto* m = mine(c, "coord")) if (finite(v, "camera")) m->at = v; if (!c.args[3]) mistake("coord without its last argument"); return true; }
    case used::kRot: {
        const V3 v = vec(c.args + 1);
        if (!std::isfinite(v.x + v.y + v.z) || std::abs(v.x) > 1.6 || v.y != 0 || std::abs(v.z) > 3.1416) mistake("a turn that makes no sense");
        if (static_cast<int>(c.args[3]) != 2 || !c.args[4]) mistake("turn: wrong order");
        if (auto* m = mine(c, "turn")) m->turn = v;
        return true;
    }
    case used::kFov: { const float f = number(c.args[1]); if (!(f >= 31.9f && f <= 55.1f)) mistake("a lens out of its limits"); if (auto* m = mine(c, "lens")) m->lens = f; return true; }
    case used::kNear: if (auto* m = mine(c, "near")) m->near_clip = number(c.args[1]); return true;
    case used::kFar: if (auto* m = mine(c, "far")) m->far_clip = number(c.args[1]); return true;
    case used::kActive: if (auto* m = mine(c, "active")) m->active = c.args[1] != 0; return true;
    case used::kDestroy: if (auto* m = mine(c, "destroy")) { if (m->active) mistake("a camera destroyed while it was switched on"); if (script_ && showing_ == static_cast<std::int32_t>(c.args[0])) mistake("a camera destroyed while it has the picture"); cams_.erase(static_cast<std::int32_t>(c.args[0])); if (showing_ == static_cast<std::int32_t>(c.args[0])) showing_ = 0; } return true;
    case used::kShowScript: {
        if (c.args[1] || c.args[2] || !c.args[3] || c.args[4] || c.args[5]) mistake("script cameras: wrong arguments");
        if (!c.args[0]) { if (cutscene) mistake("the picture was taken from a cutscene"); if (game_script_camera) mistake("the picture was taken from a camera of the game"); }
        else if (cutscene || switching || dead || loading || vehicle) mistake("the camera was switched on at a wrong time");
        if (c.args[0] && !script_) script_since_ = now;
        script_ = c.args[0] != 0;
        return true;
    }
    case used::kGameCam: return yes(picture_ == Picture::Game);
    case used::kCinematic: return yes(picture_ == Picture::Idle);
    case used::kKeepIdleAway: idle_kept_away = c.args[0] != 0; return true;
    // ---- rays and lamps ----
    case used::kRay: {
        ++rays_this_tick;
        const V3 a = vec(c.args), b = vec(c.args + 2);
        if (!finite(a, "ray") || !finite(b, "ray")) return true;
        if (c.args[4] != 0xFFFFFFFF || !(Handle{c.args[5], c.args[6]} == ped) || c.args[7] != 7) mistake("ray: wrong arguments");
        rays_.clear();
        { Ray r{.a = a, .b = b}; const Box* what = nullptr; r.t = hit(a, b, &what); if (what) r.person = what->person, r.thing = what->thing; rays_[next_ray_] = r; }
        c.returns[0] = static_cast<std::uint32_t>(next_ray_++);
        return true;
    }
    case used::kRayAnswer: {
        const auto it = rays_.find(static_cast<std::int32_t>(c.args[0]));
        if (it == rays_.end()) { mistake("an answer for a ray that isn't there"); return true; }
        for (int i = 1; i <= 4; ++i) if (!c.args[i] || c.args[i] % 16) { mistake("a ray's buffer is not aligned"); return true; }
        const auto& [t, from, to, person, thing] = it->second;
        std::uint64_t cell[2] = {0xABCDEF00u | (t ? 1u : 0u), 0x1234}; // only the low byte counts
        std::memcpy(reinterpret_cast<void*>(static_cast<std::uintptr_t>(c.args[1])), cell, 16);
        const V3 end = t ? from + (to - from) * *t : V3{};
        Call v;
        give(v, end);
        std::memcpy(reinterpret_cast<void*>(static_cast<std::uintptr_t>(c.args[2])), v.returns, 16);
        const std::uint64_t who_is_it[2] = {t && person ? 0x2000u : t && thing ? 0x3000u : 0u, t && (person || thing) ? 0x7u : 0u}; // the world has no number
        std::memcpy(reinterpret_cast<void*>(static_cast<std::uintptr_t>(c.args[4])), who_is_it, 16);
        c.returns[0] = ray_status;
        return true;
    }
    case used::kIsPerson: if (c.args[1] != 7 || (c.args[0] != 0x2000 && c.args[0] != 0x3000)) mistake("is it a person: nobody has that number"); return yes(c.args[0] == 0x2000);
    case used::kLamp: {
        if (++lamps_this_tick > 2) mistake("more than two lamps in a tick");
        const V3 at = vec(c.args);
        if (!finite(at, "lamp")) return true;
        lamps.push_back(at);
        lamp_power.push_back(std::bit_cast<float>(static_cast<std::uint32_t>(c.args[c.count - 1])));
        return true;
    }
    default: return false;
    }
}

void Player::fresh()
{
    Options o;
    o.log = [this](const std::string& t) { if (keep_log) log.push_back(std::to_string(s.now) + " " + t); };
    o.read_note = [this] { return note; };
    o.write_note = [this](const std::string& t) { note = t; };
    o.clock = [this] { return s.clock; };
    o.detail = true;
    p = std::make_unique<Preview>(s, std::move(o));
}
void Player::tick(int ms)
{
    s.step(ms);
    s.begin_tick();
    now.ms = s.now;
    now.calm = !s.loading && s.now - s.loaded_at >= 1'000;
    if (!blind) now.loads = s.loads; else now.calm = true;
    now.who = s.loading ? std::nullopt : std::optional(s.who);
    shown = p->tick(now);
    p->end_of_tick(s.now);
    now.turn = now.tilt = now.zoom = 0;
}
} // namespace stage
