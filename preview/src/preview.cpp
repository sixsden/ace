// The states, what ends them, and giving the camera back
#include "framing.hpp"
#include "used.hpp"
#include <array>
#include <charconv>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <limits>
#include <vector>

namespace ace::preview {
namespace {
using live::Handle; using live::Vec3;
constexpr double kNearCut = .10;      // metres
constexpr double kInf = std::numeric_limits<double>::infinity();

enum class State { Off, Check, Look, Open, Live, Back, Wait, GivenUp };
constexpr const char* kStates[] = {"off", "check", "look", "open", "live", "back", "wait", "given up"};

enum class Why { Fine, Closed, Quiet, Scene, Mission, Vehicle, Sitting, Water, Moving, Fight, Unseen, FirstPerson, OtherCamera, NoRoom, Unknown, GivenUp };
struct Text { const char* line; const char* log; };
constexpr Text kWhy[] = {
    {"", "nothing"}, {"", "closed"}, {"", "loading, switching, dead or another person"}, {"The preview comes back after this scene.", "a cutscene"},
    {"There is no preview during a mission.", "a mission"}, {"Get out of the vehicle to see the preview.", "a vehicle"}, {"Stand up to see the preview.", "not standing"},
    {"Get out of the water to see the preview.", "water"}, {"Stand still to see the preview.", "moving, falling or climbing"}, {"There is no preview during a fight.", "a fight"},
    {"Load your save again to see the preview.", "the game says that she is invisible"},
    {"Switch to third person to see the preview.", "first person view"}, {"Another camera is on. The preview starts when it is free.", "another camera has the picture"},
    {"There is no room for the camera here.", "no free side"}, {"The preview is off right now. The menu works as usual.", "the game does not answer"},
    {"The preview is off right now. The menu works as usual.", "it did not work, no more tries until the menu is opened again"}};
constexpr const char* kStuck = "Another camera is on. Is the picture stuck? Close this menu and open it again.";
constexpr const char* kReady = "Getting the camera ready.";
constexpr const char* kTooLittle[] = {"Not everything can be shown here. Step away from walls and railings.", "Too little room here to show the upper body. Take a few steps.", "Too little room here to show the legs. Take a few steps.",
    "Too little room here to show the shoes. Take a few steps.", "Too little room here to show the face. Take a few steps.", "Too little room here to show the hands. Take a few steps."}; // by the view that was wanted
const Text& text(Why w) { return kWhy[static_cast<std::size_t>(w)]; }

// What the game is asked. The first six every tick while the camera is on, the others every 100 ms in turns
enum Ask { Cutscene, Switching, InVehicle, GettingIn, Dead, InAir, kFast, Mission = kFast, Swimming, UnderWater, Falling, Fallen, Jumping, Climbing, Ladder, Parachute, Fighting, Visible, kAsks };
struct Flag {
    bool value = false, known = false;
    int missed = 0;
    std::int64_t due = 0;
};

constexpr const char* kAskNames[kAsks] = {"cutscene", "switching", "in a vehicle", "getting in", "dead", "in the air", "mission", "swimming", "under water", "falling", "fallen", "jumping", "climbing", "ladder", "parachute", "fighting", "visible"};

constexpr const char* kFromTheSide = "No better view here. Step away from walls and railings.";

// Her clothes and her face are on her front: up to 45 degrees beside it is nearly as good, from the side is poor, and from behind only when nothing else is left.
// For legs, shoes and hands the side is as good as it was. Counted from the wanted side, so what is to be seen from behind is filmed from behind
struct Side { double turn, front, low; };
constexpr Side kSides[] = {{0, 0, 0}, {15, .09, .09}, {-15, .09, .09}, {30, .12, .12}, {-30, .12, .12}, {45, .25, .22}, {-45, .25, .22}, {60, .8, .35}, {-60, .8, .35}, {75, 1.1, .5}, {-75, 1.1, .5},
    {90, 1.5, .7}, {-90, 1.5, .7}, {125, 3.5, 2.2}, {-125, 3.5, 2.2}, {160, 4.2, 2.8}, {-160, 4.2, 2.8}};
constexpr bool has_front(View v) { return v == View::whole || v == View::upper || v == View::face; }
constexpr double kWayCost[] = {0, .15, .6}; // by Way
constexpr double kCrowd = .4, kBeside = .2; // what it costs when somebody stands beside her in the picture, and how far beside the view that is looked for
struct Try { std::size_t side; Way way; double cost; };
std::vector<Try> tries_for(View v)     // every side and every way to film it, the best ones first
{
    std::vector<Try> out;
    for (const Way way : {Way::normal, Way::raised, Way::tight}) if (has_way(v, way)) for (std::size_t i = 0; i < std::size(kSides); ++i) out.push_back({i, way, (has_front(v) ? kSides[i].front : kSides[i].low) + kWayCost[static_cast<int>(way)]});
    std::stable_sort(out.begin(), out.end(), [](const Try& a, const Try& b) { return a.cost < b.cost; });
    return out;
}
constexpr std::size_t kViews = static_cast<std::size_t>(View::keep);
const std::vector<Try>& tries(View v)
{
    static const std::array<std::vector<Try>, kViews> all = [] { std::array<std::vector<Try>, kViews> a; for (std::size_t i = 0; i < a.size(); ++i) a[i] = tries_for(static_cast<View>(i)); return a; }();
    return all[static_cast<std::size_t>(v)];
}
enum { Head, Chest, Hips, Feet, OtherFoot, Hand, kPoints }; // the view of the feet looks at each one, the others between them
constexpr double kMiss[kViews][kPoints] = {{4.5, 1.5, .8, .8, 0, 0}, {4.5, 2, .15, 0, 0, 0}, {0, .3, 2, 2, 0, 0}, {0, 0, .3, 2.5, 2.5, 0}, {5, .3, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 4}}; // what it costs when a point is hidden, by view
std::optional<View> smaller(View v)    // never the face instead of shoes or pants: that would only puzzle the player
{
    if (v == View::whole || v == View::hands) return View::upper;
    if (v == View::upper) return View::face;
    return std::nullopt;
}

// What it costs to show less than was wanted. Her upper body from the front says more about an outfit than all of her from the side or from behind, and even her face more than her back
constexpr double price_of_less(View from) { return from == View::whole ? .5 : from == View::upper ? 2.6 : 10; }

struct Found { View view = View::whole; Way way = Way::normal; double side = 0, room = kInf, cost = 0; Fit fit; unsigned hidden = 0; double price = 0; double worth() const { return cost + price; } }; // side: degrees in the world. price: more than 0 = a smaller view than wanted
struct Search {
    bool on = false;
    View view = View::whole;
    double middle = 0;                 // the wanted side
    std::size_t next = 0;              // in tries(view)
    double price = 0;                  // of a smaller view than wanted
    int point = -1;                    // -1: the way to the camera
    Found now;
    std::optional<Found> best;
};
enum class Step { Running, Found, Nothing };

struct Body { V3 at, head, pelvis, feet, apart; double low = 0; bool good = false; }; // feet: the middle of both; apart: from the right to the left one; low: the lowest foot
bool finite(V3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
V3 wide(Vec3 v) { return {v.x, v.y, v.z}; }
Vec3 narrow(V3 v) { return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)}; }
} // namespace

struct Preview::Impl {
    live::Natives& n;
    Options o;
    Now in;
    bool called = false, ever = false, crashed = false;

    // time
    std::int64_t ms = 0;
    double dt = 0;
    std::int64_t gap = 0;

    // the state
    State state = State::Off;
    Why why = Why::Fine;
    std::int64_t opened_at = 0, not_before = 0, next_ask = 0, good_since = -1;
    bool given_up = false;
    int fails = 0, lost = 0;
    bool bad_type[2]{};
    bool works[2]{};                   // this camera type has had the picture once, so it is never to blame again
    std::array<std::int64_t, 4> moved_thread{-100'000, -100'000, -100'000, -100'000};

    // what has to be given back
    std::int32_t cam = 0;              // 0 = none
    std::int32_t cam_thread = 0;
    int cam_loads = 0;
    Handle cam_ped;
    int type = 0;
    bool shown = false, seen = false;  // the game was told to show script cameras; it has said that ours is showing
    bool not_told = false;             // hands off: the game was never told to stop showing script cameras
    bool stop_again = false;           // telling it to stop got no answer
    bool idle_held = false, noted = false;
    bool owed = false, rescued = false; // somebody has to have the picture before the note goes
    bool after_scene = false, theirs = false; // theirs: the game said plainly that another camera had the picture
    std::int32_t probe = 0, probe_thread = 0; // our camera, kept while `theirs`: when it shows again, the other one is gone
    std::int64_t probe_since = -1;
    bool told_stuck = false, may_take = false, was_show = false; // the player has read that he can close and open the menu, and has done it
    std::int64_t script_left_at = -100'000; // our camera could not be switched off, because another script runs
    std::int64_t back_since = 0, told_at = 0;
    struct Left { std::int32_t cam, thread; };
    std::array<Left, 4> left{};
    int left_count = 0;
    std::int64_t next_left = 0;

    // what the game says
    std::optional<std::int32_t> thread;
    int thread_missed = 0, ped_missed = 0, speed_missed = 0, ours_missed = 0, place_missed = 0, bones_missed = 0, ray_missed = 0, front_missed = 0, not_ours = 0;
    Handle ped;
    std::array<Flag, kAsks> flags{};
    double speed = 0;
    V3 stood;                          // where she was a moment ago, and how fast she has moved since: for when the game's own answer is nonsense
    std::int64_t stood_at = -1;
    std::optional<double> walked;
    Body body;
    std::array<std::int32_t, 4> bone{-1, -1, -1, -1};
    std::array<std::int32_t, 2> hand_bone{-1, -1};
    std::optional<V3> hand;            // the one that is wanted, if the game says where it is
    int held = 0;                      // the one that is followed: 1 left, 2 right, 0 none
    std::int64_t bones_at = -10'000, bones_bad = -1, fast_since = -1, low_since = -1, front_off = -1, unseen_since = -1;
    double legs = 0, upright = 0, span = 0;
    bool standing = false;
    bool bent = false;                 // she leans on something

    // her, smoothed
    std::array<Spring, 16> soft{};
    double front = 0;                  // degrees, where she looks
    double tall = 1;

    // the picture
    Shot wish, used, waiting;          // wish: what the menu wants. used: what the search was asked for. waiting: a wish that has to rest first
    std::int64_t waiting_since = 0;
    std::uint32_t about = 0, about_used = 0, about_waiting = 0; // the same for what the player is looking at (Now::about)
    bool fresh = false;                // it is something else now: what he turned and zoomed by hand ends with the next place
    View view = View::whole;
    Way way = Way::normal;
    double worth = 0;                  // what the place the camera is at has cost, 0 = just as wanted
    Screen screen;
    Fit framed;
    struct { View view = View::keep; Way way = Way::normal; double tall = 0, room = 0; Size size{}; Screen screen; } framed_for;
    struct { View view = View::keep; V3 place; } aimed_at;
    double full = 0;                   // the distance at the normal lens
    Spring turn, up, far, lens, px, py, tx, ty, tz; // turn and up: degrees
    Spring hand_turn, hand_up, hand_near;           // by hand, on top. hand_near: the logarithm of the distance
    Spring drift_gain;
    double drift_time = 0, drift_most = 0, pace = 2.6;
    double taken_room = kInf;          // how much room there is at the side the camera is on its way to
    double limit = kInf, slack = 0;    // no farther from her than this. slack: still on the way there
    std::int64_t rest_from = 0, drift_checked = -100'000;
    int drift_ray = 0;
    bool by_hand = false;
    float curtain = 0;
    int cut = 0;                       // 1: getting dark, 2: dark
    std::int64_t cut_at = 0, made_at = -1, live_at = 0;
    V3 eye, eye_told;
    Aim look, look_told;
    double lens_told = 0, near_told = 0, far_told = 0;

    // rays
    Search search;
    bool search_forced = false;        // the side she is filmed from is no good any more
    bool search_cut = false;           // and something stands before the camera: go there in the dark, not in one jump
    bool search_again = false;         // only a look whether the wanted side is free again
    int again_good = 0;
    std::int64_t again_at = 0;
    bool through = false;
    std::vector<double> path;
    Found next;
    bool travelling = false;           // `next` is found, the way round her is being looked at
    int rays = 0, turn_of = 0;
    bool few = false;                  // only one ray in this tick
    int share = 0;                     // whose turn it is then
    double hand_wants = 0, hand_tilts = 0; // by hand, and not looked at yet
    Handle ray_thing;                  // the person or thing that the last ray has hit, not the world
    Found going;                       // where the camera is on its way to
    bool frozen = false;               // it stands still until it is dark
    double free_side = 0;              // turned by hand: the last side with room
    int slow_score = 0;
    bool slow_rays = false, half_speed = false;
    std::int64_t blocked_since = -1, hidden_since[2]{-1, -1}, searched_at = -100'000, moved_at = -100'000;
    unsigned accepted = 0;
    double swing_told = 0;

    // time spent
    double sum_us = 0, worst_us = 0;
    std::uint64_t ticks = 0;
    std::array<std::int64_t, 3> long_ticks{-100'000, -100'000, -100'000};
    std::int64_t next_detail = 0;
    int releases = 0, releases_at_open = 0;
    const char* missing = "";           // what did not answer, for the log

    Impl(live::Natives& natives, Options options) : n(natives), o(std::move(options)) { path.reserve(8); }

    // ---- small things ----
    double clock() const { return o.clock ? o.clock() : std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void say(const char* format, ...) noexcept
    {
        if (!o.log || crashed) return;
        char line[500];
        va_list list;
        va_start(list, format);
        std::vsnprintf(line, sizeof line, format, list);
        va_end(list);
        try { o.log(line); } catch (...) {}
    }
    void note(const std::string& what) noexcept { if (what.empty() && !noted) return; noted = !what.empty(); try { if (o.write_note) o.write_note(what); } catch (...) {} }
    void go(State to)
    {
        if (to == state) return;
        say("state %s -> %s%s%s%s%s", kStates[static_cast<int>(state)], kStates[static_cast<int>(to)], to == State::Wait ? ": " : "", to == State::Wait ? text(why).log : "", to == State::Wait && why == Why::Unknown ? ", " : "", to == State::Wait && why == Why::Unknown ? missing : "");
        state = to;
    }
    bool camera_on() const { return cam != 0 || shown; }

    // ---- giving back: the only way out ----
    void stop_showing()
    {
        told_at = ms;
        stop_again = !n.tell(used::kShowScript, false, false, std::int32_t{0}, true, false, std::int32_t{0});
        if (!stop_again) shown = not_told = false;
    }
    void remove(std::int32_t number)   // only from the script that made it
    {
        const auto there = n.ask<bool>(used::kCamExists, number);
        if (there && !*there) return;
        n.tell(used::kActive, number, false);
        if (!n.tell(used::kDestroy, number, false)) keep_for_later(number);
    }
    void keep_for_later(std::int32_t number)
    {
        if (left_count == static_cast<int>(left.size())) { for (int i = 1; i < left_count; ++i) left[i - 1] = left[i]; --left_count; }
        left[left_count++] = {number, cam_thread};
    }
    // `number_good` false: a save was loaded since, so the number may be somebody else's camera now
    void release(Why because, bool number_good = true)
    {
        why = because;
        curtain = 0;
        cut = 0;
        search.on = false;
        if (idle_held && n.tell(used::kKeepIdleAway, false)) idle_held = false;
        if (!camera_on()) return go(State::Back);
        ++releases;
        theirs = told_stuck = may_take = false;
        probe = 0;
        const char* who_had = "it was not on yet";
        if (shown) {
            const auto ours = number_good ? n.ask<bool>(used::kRendering, cam) : std::nullopt;
            const bool scene = n.ask<bool>(used::kCutscene).value_or(flags[Cutscene].value);
            theirs = ours && !*ours; // a scene too: one of the scripts' cameras can follow it at once
            who_had = ours ? *ours ? "ours" : scene ? "a cutscene" : "not ours" : "no answer";
            if (number_good && (ours.value_or(false) || (!scene && (!ours || !seen || n.ask<bool>(used::kCinematic).value_or(false))))) stop_showing(); // the idle camera is none of the scripts' cameras: when it ends, ours must not be waited for
            else not_told = true;            // somebody else may have the picture: hands off, and look after it in Back
            theirs = theirs && not_told;
            shown = false;             // without an answer settle() goes on telling it
        }
        const bool same = thread && *thread == cam_thread;
        say("camera %d given back: %s. The picture had: %s%s%s", cam, text(because).log, who_had, stop_again ? ". No answer, it is told again" : "", !number_good ? ". Its number is not used any more" : same ? "" : ". Another script is running, it is removed later");
        if (number_good && cam) {
            if (theirs) { probe = cam; probe_thread = cam_thread; probe_since = -1; } // it stays switched on behind the other camera
            else if (same && !stop_again) remove(cam);
            else { keep_for_later(cam); if (!same) script_left_at = ms; } // while it still has the picture it stays
        }
        cam = 0;
        made_at = -1;
        owed = true;
        if (!number_good) theirs = false;
        rescued = after_scene = false;
        back_since = ms;
        go(State::Back);
    }
    void read_note()
    {
        std::string old;
        try { if (o.read_note) old = o.read_note(); } catch (...) {}
        if (old.empty()) return;
        std::int32_t number = 0, script = 0;
        const auto value = [&](const char* name, std::int32_t& out) { if (const auto at = old.find(name); at != old.npos) std::from_chars(old.data() + at + std::char_traits<char>::length(name), old.data() + old.size(), out); };
        value("cam=", number);
        value("thread=", script);
        say("an earlier Ace left the camera on (%s): it is given back now", old.c_str());
        if (number > 0) {
            cam_thread = script;
            const auto t = n.ask<std::int32_t>(used::kThread);
            const auto shows = n.ask<bool>(used::kRendering, number), scene = n.ask<bool>(used::kCutscene), game = n.ask<bool>(used::kGameCam);
            if (t && *t == script && in.calm && shows && !*shows && scene && !*scene && game && !*game && n.ask<bool>(used::kCamExists, number).value_or(false)) { // it is still there, and another camera has the picture
                theirs = not_told = true;
                probe = number;
                probe_thread = script;
                cam_loads = in.loads;
            } else keep_for_later(number);
            if (t && *t == script && in.calm && n.ask<bool>(used::kCamExists, number).value_or(true) && n.ask<bool>(used::kRendering, number).value_or(!n.ask<bool>(used::kCutscene).value_or(true))) stop_showing(); // surely ours, and it has the picture: at once
        }
        idle_held = old.find("idle") != old.npos;
        owed = noted = true;
        rescued = false;
        back_since = ms - 2'000;       // nobody else can do it: don't wait
        ++releases;
        go(State::Back);
    }
    void drop_probe()                  // the camera that was kept behind another one
    {
        if (!probe) return;
        if (const auto t = n.ask<std::int32_t>(used::kThread)) thread = *t; else thread.reset(); // it can have changed while the other camera was on: only the script that made ours may remove it
        cam_thread = probe_thread;
        if (thread && *thread == probe_thread) remove(probe); else keep_for_later(probe);
        probe = 0;
    }
    // Another camera had the picture. Time alone never ends that: a scene of the game's own scripts can be long. True: it is over
    bool other_is_gone()
    {
        if (probe && n.ask<bool>(used::kRendering, probe).value_or(false)) {
            if (probe_since < 0) probe_since = ms;
            if (ms - probe_since < 300) return false;
            say("the other camera is gone, ours shows again: script cameras are switched off");
            return true;
        }
        probe_since = -1;
        if (!may_take) return false;
        say("the player has opened the menu again, because the picture is stuck: script cameras are switched off");
        return true;
    }
    // Somebody must have the picture again. True when nothing is owed any more
    bool settle()
    {
        if (idle_held && n.tell(used::kKeepIdleAway, false)) idle_held = false;
        if (stop_again || owed) {
            if (in.loads != cam_loads) { theirs = false; probe = 0; } // a load ends every camera, and the number is worth nothing
            if (!in.calm) { back_since = std::max(back_since, ms - 1'000); return false; } // a load: look again when it is over
            const auto scene = n.ask<bool>(used::kCutscene);
            if (scene.value_or(flags[Cutscene].value)) { flags[Cutscene].value = after_scene = true; back_since = ms; return false; } // it keeps the picture. Look again afterwards
            flags[Cutscene].value = false;
            if (stop_again) { stop_showing(); if (stop_again) return false; back_since = ms; }
            const bool game = n.ask<bool>(used::kGameCam).value_or(false), somebody = game || n.ask<bool>(used::kCinematic).value_or(false);
            if (somebody && not_told) { stop_showing(); if (stop_again) return false; } // takes nothing from anybody, and nobody else would do it later
            if (!somebody && not_told && theirs) {
                if (other_is_gone()) { // after a scene the player sees a still picture until script cameras are off
                    theirs = false;
                    back_since = ms;
                    stop_showing();
                    return false;
                }
                if (!after_scene || n.ask<bool>(used::kCamExists, probe).value_or(false)) return false; // without our camera nothing would say when the other one is gone
            }
            if (somebody) { say("the game has its picture back after %lld ms", static_cast<long long>(ms - back_since)); owed = false; }
            else if (!not_told && !rescued && ms - back_since < 2'000) { // it was told to stop, and still nobody has the picture: tell it again
                if (ms - told_at >= 250) { stop_showing(); told_at = ms; }
                return false;
            }
            else if (ms - back_since < 2'000) return false;
            else if (!rescued) { say("nobody has the picture: script cameras are switched off once more"); stop_showing(); rescued = true; back_since = ms; return false; }
            else { say("the game does not say who has the picture"); owed = false; }
        }
        if (idle_held) return false;
        theirs = false;
        drop_probe();
        note("");
        return true;
    }
    void remove_left()
    {
        if (!left_count || ms < next_left || stop_again) return; // not while it may still have the picture
        next_left = ms + 250;
        if (const auto t = n.ask<std::int32_t>(used::kThread)) thread = *t; else return;
        for (int i = 0; i < left_count;) {
            if (left[i].thread != *thread) { ++i; continue; }
            const auto there = n.ask<bool>(used::kCamExists, left[i].cam);
            if (!there) { ++i; continue; }
            if (*there) { n.tell(used::kActive, left[i].cam, false); if (!n.tell(used::kDestroy, left[i].cam, false)) { ++i; continue; } say("camera %d removed", left[i].cam); }
            left[i] = left[--left_count];
        }
    }

    // ---- what the game says ----
    std::optional<bool> ask_flag(int which)
    {
        static constexpr std::uint64_t hashes[kAsks] = {used::kCutscene, used::kSwitching, used::kInVehicle, used::kGettingIn, used::kDead, used::kInAir, used::kMission, used::kSwimming,
            used::kUnderWater, used::kFalling, used::kFallen, used::kJumping, used::kClimbing, used::kLadder, used::kParachute, used::kFighting, used::kVisible};
        const std::uint64_t h = hashes[which];
        switch (which) {
        case Cutscene: case Switching: case Mission: return n.ask<bool>(h);
        case InVehicle: return n.ask<bool>(h, ped, false, false, false);
        case Dead: return n.ask<bool>(h, ped, false);
        case Fighting: return n.ask<bool>(h, ped, Handle{});
        default: return n.ask<bool>(h, ped);
        }
    }
    void ask_flags(bool all)
    {
        for (int i = 0; i < kAsks; ++i) {
            Flag& f = flags[i];
            if (!all && i >= kFast && ms < f.due) continue;
            f.due = all ? ms + 50 + 10 * i : ms + (half_speed ? 200 : 100);
            if (const auto v = ask_flag(i)) { f.value = *v; f.known = true; f.missed = 0; }
            else if (++f.missed >= 3) { f.known = false; missing = kAskNames[i]; } // until then the last answer counts
        }
    }
    // The person, the place, the speed and the bones. False: the game does not answer
    bool ask_body()
    {
        const auto p = n.ask<Handle>(used::kPed);
        if (!p) { if (++ped_missed >= 3) { missing = "the player's person"; return false; } }
        else { ped_missed = 0; if (!(*p == ped)) { ped = *p; flags = {}; bone = {-1, -1, -1, -1}; hand_bone = {-1, -1}; body = {}; bones_at = -10'000; stood_at = -1; } }
        if (!ped.valid()) return true;
        // the bits by hand: live/'s ask<float> took them for a whole number before, and 0.04 m/s became 1026935680 (seen in the real game)
        const auto bits = n.ask<std::uint32_t>(used::kSpeed, ped);
        const auto v = bits ? std::optional(std::bit_cast<float>(*bits)) : std::nullopt;
        Body b;
        const auto at = n.ask<Vec3>(used::kCoords, ped, true);
        b.good = at && finite(wide(*at)) && (at->x != 0 || at->y != 0 || at->z != 0);
        if (b.good) b.at = wide(*at);
        if (b.good && (stood_at < 0 || ms - stood_at > 2'000)) { stood = b.at; stood_at = ms; walked.reset(); }
        else if (b.good && ms - stood_at >= 250) { walked = length(b.at - stood) * 1000 / static_cast<double>(ms - stood_at); stood = b.at; stood_at = ms; }
        if (v && std::isfinite(*v) && std::abs(*v) <= 100) { speed = *v; speed_missed = 0; }
        else if (v && std::isfinite(*v) && b.good) { speed = walked.value_or(99); speed_missed = 0; } // no answer that makes sense. How far she has moved says it too
        else if (++speed_missed >= 3) { missing = "speed"; return false; }
        if (ms - bones_at >= 1'000 || !body.good) {
            bones_at = ms;
            for (int i = 0; i < 4; ++i) if (const auto index = n.ask<std::int32_t>(used::kBoneIndex, ped, used::kBones[i])) bone[i] = *index;
            hand_bone = {-1, -1};
        }
        V3 q[4];
        for (int i = 0; i < 4 && b.good; ++i) {
            if (bone[i] < 0) { b.good = false; break; }
            const auto where = n.ask<Vec3>(used::kBonePlace, ped, bone[i]);
            b.good = where && finite(wide(*where)) && (where->x != 0 || where->y != 0 || where->z != 0) && length(wide(*where) - b.at) < 2.5;
            if (b.good) q[i] = wide(*where);
        }
        if (b.good) { b.head = q[0]; b.pelvis = q[1]; b.feet = (q[2] + q[3]) * .5; b.apart = q[2] - q[3]; b.low = std::min(q[2].z, q[3].z); b.good = length(b.head - b.pelvis) > .2; }
        if (b.good) {
            body = b;
            bones_bad = -1;
            bones_missed = 0;
            span = length(b.head - b.pelvis);
            legs = (b.pelvis.z - b.low) / span;
            upright = (b.head.z - b.pelvis.z) / span;
            ask_hand();
        } else { body.good = false; ++bones_missed; if (bones_bad < 0) bones_bad = ms; }
        return true;
    }
    void ask_hand()                    // only for its own view. Without an answer the place beside her hip has to do
    {
        const Shot& s = wish.view == View::hands ? wish : used;
        hand.reset();
        if (s.view != View::hands && view != View::hands) return;
        const int which = s.turn < 0;
        if (hand_bone[which] < 0) hand_bone[which] = n.ask<std::int32_t>(used::kBoneIndex, ped, used::kHands[which]).value_or(-1);
        if (hand_bone[which] < 0) return;
        const auto where = n.ask<Vec3>(used::kBonePlace, ped, hand_bone[which]);
        if (where && finite(wide(*where)) && (where->x != 0 || where->y != 0 || where->z != 0) && length(wide(*where) - body.at) < 2.5) hand = wide(*where);
    }
    bool ask_front()                   // the way she looks
    {
        const auto ahead = n.ask<Vec3>(used::kOffset, ped, Vec3{0, 1, 0});
        if (!ahead || !body.good) return false;
        const V3 d = wide(*ahead) - body.at;
        if (!finite(d) || std::hypot(d.x, d.y) < .3) return false;
        const double now = std::atan2(d.y, d.x) / kRad;
        if (state != State::Live && state != State::Open) { front = now; return true; }
        if (std::abs(wrap(now - front)) <= 25) front_off = -1; // breathing and small steps don't swing the camera
        else if (front_off < 0) front_off = ms;
        else if (ms - front_off >= 500) { say("she has turned: %.0f degrees", wrap(now - front)); front = now; front_off = -1; if (state == State::Live) start_search(used.view, front + used.turn, false); }
        return true;
    }
    // Why she can't be filmed right now. `on`: the camera is on, so short twitches don't count
    Why trouble(bool on, bool answered)
    {
        const auto is = [&](int i) { return flags[i].known && flags[i].value; };
        if (answered && !ped.valid()) return Why::Quiet;
        if (is(Cutscene)) return Why::Scene;
        if (is(Switching) || is(Dead)) return Why::Quiet;
        if (is(Mission)) return Why::Mission;
        if (is(InVehicle) || is(GettingIn)) return Why::Vehicle;
        if (is(Swimming) || is(UnderWater)) return Why::Water;
        for (const int i : {InAir, Falling, Fallen, Jumping, Climbing, Ladder, Parachute}) if (is(i)) return Why::Moving;
        if (is(Fighting)) return Why::Fight;
        if (!answered || !std::all_of(flags.begin(), flags.end(), [](const Flag& f) { return f.known; })) return Why::Unknown;
        const auto lasts = [&](bool now, std::int64_t& since, int least = 300) { if (!now) since = -1; else if (since < 0) since = ms; return now && (!on || ms - since >= least); };
        if (lasts(!flags[Visible].value && !in.unseen, unseen_since, 1'000)) return Why::Unseen; // she may be getting dressed: a second
        if (lasts(speed > .45, fast_since)) return Why::Moving;
        if (body.good) {
            if (!on) standing = legs >= 1.10 && upright >= .35;
            if (lasts(on ? legs < .95 || upright < .25 : !standing, low_since)) return Why::Sitting;
        } else if (on ? ms - bones_bad >= 2'500 : bones_missed >= 3 || !span) { missing = "place or bones"; return Why::Unknown; } // she may be getting dressed: hold the picture for a while
        return Why::Fine;
    }

    // ---- her, smoothed ----
    void follow(bool at_once)
    {
        const double k = std::clamp(span / .64, .85, 1.6);
        const V3 beside = body.pelvis + away(front + ((wish.view == View::hands ? wish : used).turn < 0 ? -90 : 90), 0) * (.26 * k) + V3{0, 0, -.05};
        const V3 hold = hand.value_or(beside);
        const double now[16] = {body.head.x, body.head.y, body.head.z, body.pelvis.x, body.pelvis.y, body.pelvis.z, body.feet.x, body.feet.y, body.feet.z, body.low, k, body.apart.x, body.apart.y, hold.x, hold.y, hold.z};
        const bool jumped = body.good && length(body.pelvis - V3{soft[3].x, soft[4].x, soft[5].x}) >= 1;
        if (body.good) {               // another hand, or none before: at once where it is. The search must not look from her hip, and `tx` moves the picture there smoothly
            const int which = !hand ? 0 : (wish.view == View::hands ? wish : used).turn < 0 ? 2 : 1;
            if (which && which != held) for (std::size_t i = 13; i < 16; ++i) soft[i].set(now[i]);
            held = which;
        }
        for (std::size_t i = 0; i < soft.size(); ++i) {
            if (body.good && (i != 10 || at_once || std::abs(now[i] - soft[i].goal) > .03)) soft[i].goal = now[i]; // her size: breathing must not move the camera in and out
            if (at_once || jumped) soft[i].set(soft[i].goal); else soft[i].step(2.5, dt);
        }
        hold_head();
        tall = soft[10].x;
        if (const V3 back = head() - pelvis(); length(back) > .2) bent = back.z / length(back) < (bent ? .95 : .92); // standing it is .98 to 1, leaning on the balcony .73 to .87
        if (jumped && !at_once) { aim_at_goal(true); compose(); }
    }
    void hold_head()                   // near by, her head leaves the picture when the camera follows it late: never more than 2 cm behind
    {
        if (view != View::face || !body.good) return;
        const V3 late = head() - body.head;
        if (const double far_off = length(late); far_off > .02) { const V3 at = body.head + late * (.02 / far_off); soft[0].x = at.x; soft[1].x = at.y; soft[2].x = at.z; }
    }
    V3 head() const { return {soft[0].x, soft[1].x, soft[2].x}; }
    V3 pelvis() const { return {soft[3].x, soft[4].x, soft[5].x}; }
    V3 feet() const { return {soft[6].x, soft[7].x, soft[8].x}; }
    double floor() const { return soft[9].x - .10 * tall; }
    V3 middle(View v, Way w) const { return middle(v) + V3{0, 0, size_of(v, w).lift * tall}; }
    V3 middle(View v) const            // of the view, on her
    {
        const V3 h = head(), p = pelvis(), f = feet();
        V3 m;
        switch (v) {
        case View::upper: m = (h + p) * .5; m.z += .05 * tall; break;
        case View::legs: m = (p + f) * .5; break;
        case View::feet: m = f; m.z += .12 * tall; break;
        case View::face: m = h; m.z += .02 * tall; break;
        case View::hands: m = {soft[13].x, soft[14].x, soft[15].x - .05 * tall}; break; // the bone is at the wrist
        default: m = (h + p + f) * (1. / 3); m.z = (soft[9].x + h.z + .18 * tall) / 2;
        }
        return m;
    }
    Size size_for(View v, Way w, double degrees) const // seen from that side. Two shoes are wider apart from one side than from the other
    {
        Size s = size_of(v, w);
        if (bent) {
            if (v == View::face) s.sink = -.35; // her head hangs a little
            if (v == View::legs) s.sink = .4;
            if (v == View::feet) s.sink = .6;
            if (v == View::legs || v == View::feet) { outline(s, v, w, degrees); return s; }
        }
        if (v != View::feet) return s;
        const double less = w == Way::tight ? .92 : 1;
        const auto half = [&](double side) { // the farthest corner of a shoe from the middle, seen from there: 0.09 m behind the ankle to 0.19 m before it, 0.08 m to each side
            const double c = std::cos(side * kRad), r = std::sin(side * kRad), f = std::cos(front * kRad), g = std::sin(front * kRad);
            const double foot = std::abs(-r * soft[11].x + c * soft[12].x) / 2 / tall, along = -r * f + c * g, across = r * g + c * f;
            return foot + .19 * std::abs(along) + .08 * std::abs(across) + .02;
        };
        s.wide = std::round(std::clamp(2 * half(degrees) * less, .34, .80) * 50) / 50;
        s.deep = std::round(std::clamp(2 * half(degrees + 90) * less, .34, .80) * 50) / 50;
        return s;
    }
    // Leaning, one foot stands far behind the other. A box round both is mostly empty, and the camera would stay far away: so the real corners
    void outline(Size& s, View v, Way w, double degrees) const
    {
        const V3 m = middle(v, w), apart{soft[11].x / 2, soft[12].x / 2, 0};
        const auto add = [&](V3 bone, double ahead, double left, double up) {
            const V3 d = (bone - m) * (1 / tall) + away(front, 0) * ahead + away(front + 90, 0) * left + V3{0, 0, up};
            const double c = std::cos(degrees * kRad), r = std::sin(degrees * kRad);
            const auto even = [](double x) { return std::round(x * 50) / 50; }; // breathing must not count as a change
            s.cloud[static_cast<std::size_t>(s.points++)] = {even(d.x * c + d.y * r), even(-d.x * r + d.y * c), even(d.z)};
        };
        for (const V3 foot : {feet() + apart, feet() - apart}) {
            if (v == View::legs && w == Way::tight) { for (const double x : {-.1, .1}) for (const double y : {-.1, .1}) add(foot, x, y, .2); continue; }
            add(foot, .21, 0, -.12); add(foot, -.11, 0, -.12);
            for (const double y : {-.1, .1}) { add(foot, .18, y, -.12); add(foot, 0, y, -.12); }
            if (v == View::feet) for (const double x : {-.09, .04}) add(foot, x, 0, w == Way::tight ? .08 : .23);
        }
        if (v == View::legs) for (const double x : {-.18, .18}) for (const double y : {-.19, .19}) add(pelvis(), x, y, w == Way::tight ? .06 : .03);
    }
    V3 point(int which, View v) const
    {
        const V3 h = head(), p = pelvis();
        if (v == View::feet && (which == Feet || which == OtherFoot)) return feet() + V3{soft[11].x, soft[12].x, 0} * (which == Feet ? .5 : -.5) + away(front, 0) * (.14 * tall) - V3{0, 0, .05 * tall}; // the toes
        return which == Head ? h : which == Chest ? p + (h - p) * .55 : which == Hips ? p : which == Hand ? middle(View::hands) : feet();
    }

    // ---- rays ----
    // How far the way is free, kInf = all of it. Nothing: the game does not say
    std::optional<double> ray(V3 from, V3 to)
    {
        --rays;
        struct alignas(16) Cell { std::uint64_t v[2]{}; } hit, end, normal, thing;
        const double start = clock();
        std::optional<double> out;
        ray_thing = {};
        const auto id = n.ask<std::int32_t>(used::kRay, narrow(from), narrow(to), std::int32_t{-1}, ped, std::int32_t{7});
        if (id && *id > 0) {
            const auto status = n.ask<std::uint32_t>(used::kRayAnswer, *id, &hit.v[0], &end.v[0], &normal.v[0], &thing.v[0], false);
            const double whole = length(to - from);
            if (status && *status == 2) {
                if (!(hit.v[0] & 0xFF)) out = kInf;
                else {
                    const V3 where{std::bit_cast<float>(static_cast<std::uint32_t>(end.v[0])), std::bit_cast<float>(static_cast<std::uint32_t>(end.v[0] >> 32)), std::bit_cast<float>(static_cast<std::uint32_t>(end.v[1]))};
                    const double d = finite(where) ? length(where - from) : 0;
                    out = d <= whole + .1 ? std::min(d, whole) : 0; // a hit at no real place counts as right here
                    ray_thing = {thing.v[0], thing.v[1]};
                }
            }
        }
        ray_missed = out ? 0 : ray_missed + 1;
        slow_score = std::max(0, slow_score - 1) + (clock() - start > 300 ? 20 : 0);
        if (!slow_rays && slow_score > 40) { slow_rays = true; say("three rays took more than 0.3 ms each: one a tick from now on"); }
        return out;
    }

    void start_search(View v, double middle_side, bool forced, bool again = false)
    {
        search = {};
        search.on = true;
        search.view = v;
        search.middle = middle_side;
        search_forced = forced;
        search_cut = false;
        search_again = again;
        travelling = false;
        if (!again) { searched_at = ms; again_good = 0; }
        path.clear();
    }
    Step search_step()
    {
        while (rays > 0) {
            Search& s = search;
            if (in.through) {          // whatever stands there is cut away
                const Size size = size_for(s.view, Way::normal, s.middle);
                s.on = false;
                next = {s.view, Way::normal, s.middle, kInf, 0, fit(size, tall, screen_for(s.view, Way::normal), kLens), 0, 0.};
                return Step::Found;
            }
            const std::vector<Try>& list = tries(s.view);
            const auto too_much = [&](double cost) { return (s.best && cost + s.price >= s.best->worth()) || (search_again && cost + s.price + .08 >= worth); };
            if (s.next == list.size() || too_much(list[s.next].cost)) {
                const auto other = smaller(s.view);
                const double price = s.price + price_of_less(s.view);
                if (!other || (s.best && price >= s.best->worth()) || (search_again && price + .08 >= worth)) {
                    s.on = false;
                    if (!s.best) return Step::Nothing;
                    next = *s.best;
                    return Step::Found;
                }
                s.view = *other; s.next = 0; s.point = -1; s.price = price;
                continue;
            }
            const Try& t = list[s.next];
            const V3 from = middle(s.view, t.way);
            const double degrees = s.middle + kSides[t.side].turn;
            const Size size = size_for(s.view, t.way, degrees);
            const Screen part = screen_for(s.view, t.way);
            static constexpr const char* ways[] = {"", " from higher up", " cut tighter"};
            const bool tell = o.detail && !search_again;
            const auto skip = [&](const char* what) { if (tell) say("  %s%s, side %+.0f: %s", name_of(s.view), ways[static_cast<int>(t.way)], kSides[t.side].turn, what); ++s.next; s.point = -1; };
            if (s.point < 0 && s.view == View::hands && std::abs(wrap(degrees - front - (used.turn < 0 ? -90 : 90))) > 100) { skip("her body would be in the way"); continue; } // the rays ignore her
            if (s.point < 0) {
                const Fit normal = fit(size, tall, part, kLens);
                const auto free = ray(from, from + away(degrees, size.down) * (normal.distance * 1.1 + kBehind));
                const double room = !free ? 0 : *free - kBehind;
                const auto f = normal.distance <= room ? std::optional(normal) : fit_into(size, tall, part, room);
                if (!f || f->distance < kNearest) { skip(free ? "no room" : "no answer from the ray"); continue; }
                s.now = {s.view, t.way, degrees, room, t.cost + (f->lens - kLens) * .03, *f, 0, s.price};
                s.point = 0;
                if (too_much(s.now.cost)) skip("another one is better");
                continue;
            }
            for (; s.point < kPoints && kMiss[static_cast<int>(s.view)][s.point] <= 0; ++s.point) {}
            if (s.point < kPoints) {
                const V3 a = point(s.point, s.view), b = from + away(degrees, size.down) * s.now.fit.distance;
                const auto free = ray(a, b);
                if (!free || !std::isinf(*free)) { s.now.cost += kMiss[static_cast<int>(s.view)][s.point]; s.now.hidden |= 1u << s.point; }
                ++s.point;
                if (too_much(s.now.cost)) skip("another one is better");
                continue;
            }
            if (s.point < kPoints + 2 && (s.view == View::whole || s.view == View::upper || s.view == View::legs)) { // does somebody stand beside her, or before her to one side?
                const V3 eye_there = from + away(degrees, size.down) * s.now.fit.distance, spot = point(Chest, s.view) + away(degrees + 90, 0) * ((size.wide / 2 + kBeside) * (s.point == kPoints ? tall : -tall));
                const auto free = ray(eye_there, spot + (spot - eye_there) * (.15 / length(spot - eye_there)));
                ++s.point;
                if (!free || std::isinf(*free) || !ray_thing.valid() || !n.ask<bool>(used::kIsPerson, ray_thing).value_or(false)) continue; // a plant or a lamp is nobody
                s.point = kPoints + 2;
                s.now.cost += kCrowd;
                if (too_much(s.now.cost)) skip("another one is better, somebody stands beside her here");
                continue;
            }
            if (tell) say("  %s%s, side %+.0f: cost %.2f, distance %.2f, lens %.0f, hidden points %u", name_of(s.view), ways[static_cast<int>(t.way)], kSides[t.side].turn, s.now.cost, s.now.fit.distance, s.now.fit.lens, s.now.hidden);
            s.best = s.now;
            ++s.next;
            s.point = -1;
        }
        return Step::Running;
    }

    // ---- framing ----
    Screen screen_for(View v, Way w) const { Screen s = screen; if (v == View::upper || v == View::face) s.down = 1; s.from = std::max(0., s.from - size_of(v, w).over); return s; }
    void read_screen()
    {
        const auto good = [](float v, float low, float high, double other) { return std::isfinite(v) && v >= low && v <= high ? static_cast<double>(v) : other; };
        screen = {good(in.free_from, 0, .95f, .775), good(in.free_down, .4f, 1, .8), good(in.aspect, .5f, 8, 16. / 9)};
    }
    bool arriving() const { return !by_hand && std::abs(turn.goal - turn.x) > 3; }
    double as_whole(double room) const { return room * std::exp(-std::min(0., hand_near.goal)); } // zoomed in by hand, she is nearer than the view needs
    void frame()                       // only when something it depends on has changed
    {
        const Screen s = screen_for(view, way);
        const double free_way = arriving() ? taken_room : limit, room = std::isinf(free_way) ? 1e9 : std::floor(as_whole(free_way) * 50) / 50;
        const Size size = size_for(view, way, turn.goal + hand_turn.goal);
        if (framed_for.view == view && framed_for.way == way && framed_for.size == size && std::abs(framed_for.tall - tall) < .002 && framed_for.room == room && framed_for.screen == s) return;
        framed_for = {view, way, tall, room, size, s};
        full = fit(size, tall, s, kLens).distance;
        framed = fit_into(size, tall, s, room).value_or(fit(size, tall, s, size.widest));
    }
    void aim_at_goal(bool at_once)
    {
        frame();
        const V3 m = middle(view, way);
        if (view == View::face && aimed_at.view == view && !at_once) { const V3 d = m - aimed_at.place; tx.x += d.x; ty.x += d.y; tz.x += d.z; } // her head has moved: the camera with it. The springs are for changing the view
        aimed_at = {view, m};
        Spring* springs[] = {&far, &lens, &px, &py, &tx, &ty, &tz};
        const double goals[] = {framed.distance, framed.lens, framed.x, framed.y, m.x, m.y, m.z};
        for (int i = 0; i < 7; ++i) { springs[i]->goal = goals[i]; if (at_once) springs[i]->set(goals[i]); }
    }
    double swing() const { return drift_gain.x * drift_most * std::sin(2 * std::numbers::pi * drift_time / 26); }
    void stop_drift()                  // what it has turned stays, so nothing swings back
    {
        const double s = swing(), z = drift_gain.x * .015 * std::sin(2 * std::numbers::pi * drift_time / 34);
        hand_turn.x += s; hand_turn.goal += s;
        swing_told += s;               // she was not turned by that: guard() must not take it for a movement
        far.x *= std::exp(z);          // not into his own zoom: that one stays, and would add up
        drift_gain.set(0);
        drift_time = 0;
    }
    double side_now() const { return turn.x + hand_turn.x + swing(); }
    double up_now() const { return up.x + hand_up.x; }
    double near_now() const { return hand_near.x + drift_gain.x * .015 * std::sin(2 * std::numbers::pi * drift_time / 34); }
    V3 target() const
    {
        V3 t{tx.x, ty.x, tz.x};
        if (view == View::whole && hand_near.x < 0) t = t + (head() - t) * std::clamp((1 - std::exp(hand_near.x)) / .6, 0., 1.); // the wheel must not end at her belt
        return t;
    }
    double clear_up(V3 t, double degrees, double d) const // never into the ground
    {
        const double lowest = std::asin(std::clamp((floor() + .15 - t.z) / d, -.9, .9)) / kRad;
        return std::clamp(degrees, std::min(std::max(-10., lowest), 35.), 35.);
    }
    void compose()
    {
        const V3 t = target();
        const double d = std::max(kNearest * .75, std::min(far.x * std::exp(near_now()), limit + slack));
        const V3 back = away(side_now(), clear_up(t, up_now(), d)) * d;
        eye = t + back;
        look = aim(back, px.x, py.x, lens.x, screen.aspect);
    }
    bool place(bool all)               // false: the game did not take it
    {
        const Vec3 at = narrow(eye);
        bool good = true;
        if (all || length(eye - eye_told) >= .0005) { if (n.tell(used::kCoord, cam, at, true)) eye_told = eye; else good = false; }
        if (all || std::abs(look.pitch - look_told.pitch) >= .01 * kRad || std::abs(std::remainder(look.yaw - look_told.yaw, 2 * std::numbers::pi)) >= .01 * kRad) {
            if (n.tell(used::kRot, cam, Vec3{static_cast<float>(look.pitch), 0, static_cast<float>(look.yaw)}, std::int32_t{2}, true)) look_told = look; else good = false;
        }
        if (all || std::abs(lens.x - lens_told) >= .01) { if (n.tell(used::kFov, cam, static_cast<float>(lens.x))) lens_told = lens.x; else good = false; }
        const double deep = length(target() - eye) / std::sqrt(1 + std::pow(px.x * std::tan(lens.x * kRad / 2) * screen.aspect, 2) + std::pow(py.x * std::tan(lens.x * kRad / 2), 2)); // how far she is, straight ahead: that is how the cuts are measured
        const double near_to = in.through ? std::max(kNearCut, deep - .9) : kNearCut, far_to = in.far_cut ? deep + 2.5 : 0;
        if (all || near_to == kNearCut ? near_to != near_told : std::abs(near_to - near_told) >= .02) if (n.tell(used::kNear, cam, static_cast<float>(near_to))) near_told = near_to; // these two are no reason to stop
        if (std::abs(far_to - far_told) >= .02) if (n.tell(used::kFar, cam, static_cast<float>(far_to > 0 ? far_to : 5'000))) far_told = far_to;
        return good;
    }
    void light()
    {
        const float strength = std::isfinite(in.lamps) ? std::clamp(in.lamps, 0.f, 3'000.f) : 0;
        if (strength <= 0) return;
        const V3 t = target();
        const auto lamp = [&](double turned, double far_off, double higher, int r, int g, int b, float power) {
            const double a = side_now() * kRad + turned;
            n.tell(used::kLamp, narrow(t + V3{far_off * std::cos(a), far_off * std::sin(a), higher}), std::int32_t{r}, std::int32_t{g}, std::int32_t{b}, 6.f, power);
        };
        lamp(.5, 1.6, .7, 255, 244, 230, strength); // the places and colours are VANTA's
        lamp(-.9, 1.8, .15, 214, 224, 255, strength * .45f);
    }
    void take(const Found& f, bool at_once)  // film her from there
    {
        stop_drift();
        turn.x += hand_turn.x; turn.v += hand_turn.v; hand_turn.set(0);
        up.x += hand_up.x; up.v += hand_up.v; hand_up.set(0);
        hand_wants = hand_tilts = 0;
        const double here = std::min(far.x * std::exp(hand_near.x), limit + slack);
        if (fresh) { far.x *= std::exp(hand_near.x); hand_near.set(0); } // else he stays as near as he has zoomed
        fresh = false;
        turn.x = wrap(turn.x - f.side) + f.side; // the short way round
        turn.goal = f.side;
        view = f.view;
        way = f.way;
        worth = f.worth();
        up.goal = size_of(view, way).down;
        hold_head();
        accepted = f.hidden;
        taken_room = f.room;
        if (at_once || !search_forced) { limit = f.room; slack = at_once || std::isinf(limit) ? 0 : std::max(0., here - limit); } // else it stays near her until it is past what is in the way
        search_forced = search_cut = frozen = false;
        going = f;
        free_side = f.side;
        again_good = 0;
        again_at = ms + 3'000;
        framed_for.view = View::keep;
        by_hand = false;
        pace = 5.5;
        blocked_since = hidden_since[0] = hidden_since[1] = -1;
        if (at_once) { turn.set(turn.goal); up.set(up.goal); }
        aim_at_goal(at_once);
        zoom_to(hand_near.goal);
        if (at_once) hand_near.set(hand_near.goal);
        say("%s%s from side %+.0f: distance %.2f, lens %.0f, cost %.2f, hidden points %u%s", name_of(view), way == Way::tight ? ", cut tighter," : "", wrap(f.side - front), framed.distance, framed.lens, f.cost, f.hidden, at_once ? "" : ", moving there");
    }

    // ---- the states ----
    void start()                       // the menu was opened
    {
        opened_at = ms;
        fails = lost = 0;
        bad_type[0] = bad_type[1] = given_up = false;
        moved_thread.fill(-100'000);
        not_before = next_ask = 0;
        why = Why::Fine;
        releases_at_open = releases;
        if (in.shot.view != View::keep) wish = in.shot; else wish = {};
        waiting = wish;
        about = about_waiting = in.about;
        fresh = false;
        go(State::Wait);
    }
    void read_wish()                   // a new choice counts when it has rested for 0.3 s
    {
        Shot s = in.shot;
        std::uint32_t what = in.about;
        if (s.view == View::keep || static_cast<unsigned>(s.view) > static_cast<unsigned>(View::keep)) { s = waiting; what = about_waiting; }
        if (!std::isfinite(s.turn)) s.turn = 0;
        if (!(s == waiting) || what != about_waiting) { waiting = s; about_waiting = what; waiting_since = ms; }
        if (state != State::Live || ms - waiting_since >= 300) { wish = waiting; about = about_waiting; }
    }
    void wait()
    {
        if (ms < next_ask) return;
        next_ask = ms + 100;
        if (!in.calm || !in.who) { why = Why::Quiet; return; }
        const bool answered = ask_body();
        if (ped.valid()) ask_flags(true);
        Why now = trouble(false, answered);
        if (now == Why::Fine) now = at_start();
        if (now != Why::Fine) { why = now; return; }
        if (ms < not_before) return;
        good_since = ms;
        if (why != Why::NoRoom && why != Why::Unknown) why = Why::Fine; // these two may be so again in a moment: their line stays till then
        go(State::Check);
    }
    Why at_start()                     // asked only before the camera is on
    {
        const auto first_person = n.ask<bool>(used::kFirstPerson);
        if (!in.first_person && first_person.value_or(false)) return Why::FirstPerson;
        const auto game_has_it = n.ask<bool>(used::kGameCam);
        if (!game_has_it || (!first_person && !in.first_person)) { missing = "who has the picture"; return Why::Unknown; }
        return *game_has_it ? Why::Fine : Why::OtherCamera;
    }
    void check(bool answered)
    {
        const Why now = trouble(false, answered);
        if (now != Why::Fine) { why = now; next_ask = ms + 100; return go(State::Wait); }
        if (ms - good_since < 300 || !body.good) return;
        if (waits_for_script()) return;
        if (const Why more = at_start(); more != Why::Fine) { why = more; next_ask = ms + 100; return go(State::Wait); }
        if (!ask_front()) { if (++front_missed >= 3) { why = Why::Unknown; next_ask = ms + 100; go(State::Wait); } return; }
        front_missed = 0;
        follow(true);
        used = wish;
        about_used = about;
        say("she stands: legs %.2f, upright %.2f, span %.3f m, at %.2f %.2f %.2f, looks %.0f degrees", legs, upright, span, body.at.x, body.at.y, body.at.z, front);
        start_search(used.view, front + used.turn, false);
        go(State::Look);
        look_step();
    }
    // Our last camera belongs to another script and is still switched on. With two of them nobody knows which one the game shows
    bool waits_for_script() const { return left_count > 0 && ms - script_left_at < 3'000; }
    void look_step()
    {
        switch (search_step()) {
        case Step::Running: return;
        case Step::Nothing:
            why = ray_missed >= 3 ? Why::Unknown : Why::NoRoom;
            not_before = ms + 2'000;
            next_ask = ms + 100;
            return go(State::Wait);
        case Step::Found:
            why = Why::Fine;
            fresh = true;
            drift_gain.set(0);
            through = in.through;
            take(next, true);
            pace = 2.6;
            made_at = -1;
            go(State::Open);
        }
    }
    bool make_camera()
    {
        type = bad_type[0] ? 1 : 0;
        if (!thread) return false;     // a camera that nobody could remove again
        for (int i = 0; i < left_count; ++i) if (left[i].thread == *thread) return false; // the last one could not be removed yet: never a second one
        const auto number = n.ask<std::int32_t>(used::kCreate, used::kCameraTypes[type], false);
        if (!number || *number <= 0) return false;
        cam = *number;                 // from here on there is something to give back
        cam_thread = *thread;
        cam_loads = in.loads;
        cam_ped = ped;
        shown = seen = false;
        if (const auto there = n.ask<bool>(used::kCamExists, cam); !there.value_or(false)) { if (!there) keep_for_later(cam); cam = 0; return false; }
        far.x = std::min(far.goal * 1.10, limit); // the glide of the opening ends at the goal
        if (framed.lens <= kLens) turn.x = turn.goal + 6; // not where there is little room
        near_told = far_told = 0;
        compose();
        if (!place(true)) return false;
        if (!n.tell(used::kActive, cam, true)) return false;
        note("cam=" + std::to_string(cam) + " thread=" + std::to_string(cam_thread)); // before the picture changes: a crash can come at any time
        shown = true;                  // before the call, for the same reason
        if (!n.tell(used::kShowScript, true, false, std::int32_t{0}, true, false, std::int32_t{0})) return false;
        made_at = ms;
        say("camera %d is on, type %08X, script %d, at %.2f %.2f %.2f", cam, used::kCameraTypes[type], cam_thread, eye.x, eye.y, eye.z);
        return true;
    }
    void failed(bool wrong_type)
    {
        ++fails;
        const bool other = seen || left_count > 0; // it did show, or an older camera of another script is still on: the type is not to blame
        if (wrong_type && !other && !works[type]) bad_type[type] = true;
        if (fails >= 3 || (bad_type[0] && bad_type[1])) given_up = true;
        say("the camera did not start (%d)%s", fails, given_up ? ". No more tries" : "");
        release(given_up ? Why::GivenUp : seen ? Why::OtherCamera : Why::Fine);
        not_before = ms + (other ? 2'000 : 300);
    }
    void open()
    {
        if (made_at < 0) {
            curtain = std::min(1.f, curtain + static_cast<float>(dt / .15));
            follow(false);
            if (curtain < 1) return;
            aim_at_goal(true);
            if (!make_camera()) failed(false);
            else light();
            return;
        }
        curtain = 1;
        moved_at = ms;                 // whatever is in the way now was there before
        const auto ours = n.ask<bool>(used::kRendering, cam);
        if (ours && *ours && !seen) { seen = works[type] = true; say("the game shows our camera after %lld ms", static_cast<long long>(ms - made_at)); }
        follow(false);
        aim_at_goal(false);
        guard();
        if (search_forced && search.on) { why = Why::NoRoom; release(Why::NoRoom); not_before = ms + 2'000; return; } // something came in between just now
        compose();
        if (!keep_placed()) return;
        light();
        if (ms - made_at < 400) return;
        if (!ours) { if (++ours_missed >= 3) { ours_missed = 0; failed(false); } return; } // counted, or it would get dark again and again
        ours_missed = 0;
        if (!*ours) return failed(true);
        live_at = ms;
        rest_from = ms + 4'000 - 2'500;
        not_ours = 0;
        moved_at = ms;
        go(State::Live);
    }
    bool keep_placed()
    {
        if (place(false)) { place_missed = 0; return true; }
        if (++place_missed < 3) return true;
        place_missed = 0;
        release(Why::Unknown);
        return false;
    }
    bool may_go(double by, double tilted) // by hand it goes as far as there is room for the view, and stops there
    {
        const V3 from = target();
        const auto air = [](double v) { return v > 0 ? 4. : v < 0 ? -4. : 0.; }; // or an edge of the wall is in the picture
        const double side = turn.goal + hand_turn.goal + by, want = full * std::exp(hand_near.goal);
        const auto free = ray(from, from + away(side + air(by), clear_up(from, up.goal + hand_up.goal + tilted + air(tilted), want)) * (want + kBehind));
        if (!free || std::isinf(*free)) return true;
        const double room = *free - kBehind;
        return room >= limit || (room >= kNearest && fit_into(size_for(view, way, side), tall, screen_for(view, way), as_whole(room)).has_value());
    }
    void zoom_to(double near) { hand_near.goal = std::clamp(near, std::log(kNearest / std::max(far.goal, kNearest)), std::log(1.25)); }
    void by_hand_now(bool may_look)
    {
        const auto good = [](float v, double most) { return std::isfinite(v) ? std::clamp(static_cast<double>(v), -most, most) : 0.; };
        const double t = good(in.turn, 360), u = good(in.tilt, 90), z = good(in.zoom, 20);
        if (t != 0 || u != 0 || z != 0) {
            if (drift_gain.x != 0) stop_drift();
            rest_from = ms + 6'000 - 2'500;
            if (t != 0 || u != 0) by_hand = true;
            zoom_to(hand_near.goal + z * std::log(.88));
            hand_wants = std::clamp(hand_wants + t, -360., 360.);
            hand_tilts += u;
        }
        hand_tilts = std::clamp(up.goal + hand_up.goal + hand_tilts, -10., 35.) - up.goal - hand_up.goal;
        const auto go_there = [&](double by, double tilted) { hand_turn.goal += by; hand_up.goal += tilted; hand_wants -= by; hand_tilts -= tilted; };
        if (in.through) return go_there(hand_wants, hand_tilts);
        if (!may_look) return;         // later: nothing is lost
        while (rays > (few ? 0 : 1) && (hand_wants != 0 || hand_tilts != 0)) { // in small steps, or a quick mouse jumps past somebody. The last ray is for guard()
            const double by = std::clamp(hand_wants, -15., 15.), tilted = std::clamp(hand_tilts, -15., 15.);
            if (may_go(by, tilted)) go_there(by, tilted);
            else if (by != 0 && tilted != 0) hand_tilts = 0; // along the wall, but not up or down there. The turn is looked at next
            else hand_wants = hand_tilts = 0;
        }
    }
    void drift()
    {
        const double most = std::isfinite(in.drift) ? std::clamp(static_cast<double>(in.drift), 0., 6.) : 0;
        const bool may = most > 0 && (!search.on || search_again) && !cut && ms - rest_from >= 2'500 && std::isinf(limit) && (drift_gain.goal == 0 || most == drift_most);
        if (!may) { if (drift_gain.x != 0) stop_drift(); return; }
        if (drift_gain.goal == 0) {    // the ends of the way first
            if (ms - drift_checked < 5'000 || rays <= 0 || blocked_since >= 0) return;
            const V3 t = target();
            const double d = far.x * std::exp(hand_near.x) * 1.02 + kBehind;
            const auto free = in.through ? std::optional(kInf) : ray(t, t + away(side_now() + (drift_ray ? most + 2 : -most - 2), clear_up(t, up_now(), d)) * d);
            if (!free || !std::isinf(*free)) { drift_ray = 0; drift_checked = ms; return; }
            if (drift_ray++ == 0) return;
            drift_ray = 0;
            drift_gain.goal = 1;
            drift_most = most;
            drift_time = 0;
        }
        drift_gain.step(.4, dt);
        drift_time += dt;
    }
    // Is something between her and the camera? One ray a tick
    void guard()
    {
        if (in.through) { limit = kInf; slack = 0; blocked_since = hidden_since[0] = hidden_since[1] = -1; return; }
        if (rays <= 0 || frozen) return;
        const double side = turn.x + hand_turn.x;
        if (std::abs(side - swing_told) > 1) { swing_told = side; moved_at = ms; }
        const V3 t = target();
        const int turn_now = turn_of++ % 4;
        if (turn_now % 2) {            // the head and the chest
            const int which = turn_now == 1 ? Head : Chest;
            std::int64_t& since = hidden_since[which];
            const V3 a = point(which, view);
            const auto free = ray(a, eye);
            if (!free || std::isinf(*free) || (accepted & 1u << which) || by_hand || kMiss[static_cast<int>(view)][which] < 1) since = -1;
            else if (since < 0) since = ms;
            else if (ms - since >= 2'000 && ms - searched_at >= 3'000 && (!search.on || search_again) && blocked_since < 0) { say("something hides her %s: another side is looked for", which == Head ? "head" : "chest"); start_search(used.view, front + used.turn, false); }
            return;
        }
        const double want = std::max(full * std::exp(hand_near.goal), std::min(far.x * std::exp(hand_near.x), limit + slack)), long_way = want + kBehind;
        const auto free = ray(t, t + away(side_now(), clear_up(t, up_now(), want)) * long_way);
        if (!free && ray_missed < 3) return;
        const double room = !free ? 0 : *free - kBehind;
        const double here = std::min(far.x * std::exp(near_now()), limit + slack);
        if (room >= here - .02) free_side = side;
        if (room >= here - .02) {      // free. Go back out slowly, and only as far as there is room
            blocked_since = -1;
            if (std::isinf(limit)) { if (room < want) limit = room; return; }
            limit = std::min(limit + std::max(.8, 2.5 * (std::min(room, want) - limit)) * std::max(dt * 2, .02), room);
            if (limit >= want) limit = kInf;
            return;
        }
        if (blocked_since < 0) blocked_since = ms;
        const bool moving = ms - moved_at < 500; // the camera is being turned into it. Else it came by itself
        if (!moving && ms - blocked_since < 1'500) return; // somebody walks through, or a car drives past
        const bool fits = room >= kNearest && fit_into(size_for(view, way, turn.goal + hand_turn.goal), tall, screen_for(view, way), as_whole(room) * 1.08).has_value();
        if (fits && (moving || here - room < .3)) { free_side = side; slack = 0; limit = room; return; } // a little tighter than wanted is better than turning
        if (!moving) {                 // it stays there. The picture stands still until another place is found, and goes there in the dark
            if (!search.on || !search_forced) { say("something stays between her and the camera (%.2f m): another place is looked for", room); start_search(used.view, by_hand ? side_now() : front + used.turn, true); search_cut = true; }
            return;
        }
        if (arriving() && !cut && room < std::max(kNearest, .6 * std::min(framed.distance, here))) { // it would pass right before her
            say("on its way the camera would come too near (%.2f m): the picture goes dark for a moment", room);
            search.on = travelling = false;
            path.clear();
            next = going;
            cut = 1;
            frozen = true;
            return;
        }
        if (by_hand) {                 // turned into it by hand: it stops there, and doesn't look for another side
            hand_turn.goal = free_side - turn.goal;
            limit = std::min(limit, std::max(room, kNearest * .75));
            slack = 0;
            return;
        }
        slack = 0;
        limit = std::min(limit, std::max(room, kNearest * .75));
        if (arriving()) return;        // on its way out of there
        if (!search.on || !search_forced) { say("too near to something (%.2f m): another side is looked for", room); start_search(used.view, by_hand ? side_now() : front + used.turn, true); }
    }
    void look_again()                  // is the wanted side free by now?
    {
        if (search.on || travelling || cut || by_hand || in.through || worth <= .08 || blocked_since >= 0 || ms < again_at) return;
        start_search(used.view, front + used.turn, false, true);
        again_at = ms + 2'000;
    }
    void live()
    {
        const auto ours = n.ask<bool>(used::kRendering, cam);
        if (!ours) { if (++ours_missed >= 3) return release(Why::Unknown); }
        else {
            ours_missed = 0;
            not_ours = *ours ? 0 : not_ours + 1;
            if (not_ours >= 2) {
                ++lost;
                say("another camera took the picture (%d)", lost);
                if (lost >= 3) given_up = true;
                release(given_up ? Why::GivenUp : Why::OtherCamera);
                not_before = ms + 2'000;
                return;
            }
        }
        if (in.hold_idle != idle_held && n.tell(used::kKeepIdleAway, in.hold_idle)) {
            idle_held = in.hold_idle;
            note("cam=" + std::to_string(cam) + " thread=" + std::to_string(cam_thread) + (idle_held ? " idle" : ""));
        }
        if (!ask_front()) { if (++front_missed >= 3 && body.good) return release(Why::Unknown); } else front_missed = 0;
        follow(false);
        // One ray a tick: guard, hand and search take turns, or the first one would take it for ever and no view would ever change
        const auto needs = [&](int who) { return who == 0 || (who == 1 ? hand_wants != 0 || hand_tilts != 0 || in.turn != 0 || in.tilt != 0 : (search.on || travelling || asks_new()) && !cut); };
        if (few) do share = (share + 1) % 3; while (!needs(share));
        by_hand_now(!few || share == 1);
        if (asks_new() && !cut) {
            const bool moved = by_hand || hand_near.goal != 0;
            fresh = fresh || about_used != about;
            about_used = about;
            if (!(used == wish) || (fresh && moved)) { used = wish; start_search(used.view, front + used.turn, false); rest_from = std::max(rest_from, ms); }
            else fresh = false;
        }
        if (through != in.through) { through = in.through; if (!cut) start_search(used.view, by_hand ? side_now() : front + used.turn, false); }
        if (!few || share == 0) guard();
        look_again();
        if (ray_missed >= 9) return release(Why::Unknown);
        if (search.on && !cut) switch (search_step()) {
            case Step::Running: break;
            case Step::Nothing:
                if (search_again) { again_good = 0; break; }
                if (search_forced) { release(ray_missed >= 3 ? Why::Unknown : Why::NoRoom); not_before = ms + 2'000; return; }
                say("no free side for this view: the old one stays");
                if (fresh) { hand_near.goal = 0; fresh = false; }
                if (view != used.view) { worth = 100; again_at = ms + 2'000; } // look again now and then
                break;
            case Step::Found: {
                if (search_again) {    // twice in a row, or the next passer-by would send it back at once
                    search_again = false;
                    if (++again_good < 2) break;
                    say("a better place is free again");
                }
                if (search_cut) { cut = 1; say("the picture goes dark for a moment"); break; }
                const double by = wrap(next.side - turn.x - hand_turn.x), steps = std::min(8., std::ceil(std::max(std::abs(by) / 30, length(middle(next.view, next.way) - target()) / .3)));
                path.clear();
                for (int i = 1; i < static_cast<int>(steps); ++i) path.push_back(i / steps);
                travelling = true;
            }
        }
        if (travelling && !cut) travel();
        if (cut) darken();
        else curtain = std::max(0.f, curtain - static_cast<float>(dt / .35));
        if (cut != 2 && !frozen) {
            aim_at_goal(false);
            for (Spring* s : {&turn, &up, &far, &px, &py, &tx, &ty, &tz}) s->step(pace, dt);
            lens.step(blocked_since >= 0 ? 18 : pace, dt);
            lens.x = std::clamp(lens.x, kLens, kWidestTight);
            for (Spring* s : {&hand_turn, &hand_up, &hand_near}) s->step(18, dt);
            slack *= std::exp(-pace * dt);
            if (pace < 5 && ms - live_at > 2'500) pace = 5.5;
        }
        drift();
        compose();
        if (!keep_placed()) return;
        light();
    }
    void travel()                      // is the way round her free? If not, the picture goes dark for a moment
    {
        // side, height, distance and what she is looked at go there in step, so these are the places the camera will pass
        const double side = turn.x + hand_turn.x, here = std::min(far.x * std::exp(hand_near.x), limit + slack);
        while (!path.empty() && rays > 0) {
            const double k = path.back(), high = up_now() + (size_of(next.view, next.way).down - up_now()) * k, d = here + ((fresh ? 1 : std::exp(std::min(0., hand_near.goal))) * next.fit.distance - here) * k + kBehind;
            const V3 t = target() + (middle(next.view, next.way) - target()) * k;
            const auto free = in.through ? std::optional(kInf) : ray(t, t + away(side + wrap(next.side - side) * k, clear_up(t, high, d)) * d);
            path.pop_back();
            if (!free || !std::isinf(*free)) { cut = 1; say("the way to the new side is blocked: the picture goes dark for a moment"); return; }
        }
        if (!path.empty()) return;
        travelling = false;
        take(next, false);
    }
    void darken()
    {
        if (cut == 1) {
            curtain = std::min(1.f, curtain + static_cast<float>(dt / .15));
            if (curtain < 1) return;
            travelling = false;
            path.clear();
            take(next, true);
            cut = 2;
            cut_at = ms;
        } else if (ms - cut_at >= 100) cut = 0;
    }

    Shown step()
    {
        few = slow_rays || half_speed;
        rays = few ? 1 : 3;
        read_screen();
        if (!ever) { ever = true; read_note(); }
        if (in.show && !was_show && told_stuck) may_take = true;
        was_show = in.show;
        if (state == State::Off && !in.show) { remove_left(); if (idle_held) settle(); return {}; }

        if (camera_on()) {             // is it still our camera, our script and our person?
            if (const auto t = n.ask<std::int32_t>(used::kThread)) {
                thread_missed = 0;
                if (thread && *t != *thread) {
                    moved_thread = {moved_thread[1], moved_thread[2], moved_thread[3], ms};
                    if (ms - moved_thread[0] < 30'000) given_up = true;
                    say("the game's script changed: %d -> %d", *thread, *t);
                }
                thread = *t;
            } else ++thread_missed;
            bool good = in.loads == cam_loads;
            if (good && gap >= 1'500) { // the ticks stood still. Was there a load nobody has told about?
                const auto p = n.ask<Handle>(used::kPed);
                good = in.calm && thread && *thread == cam_thread && p && *p == cam_ped && n.ask<bool>(used::kCamExists, cam).value_or(false);
                say("no tick for %lld ms: the camera is %s", static_cast<long long>(gap), good ? "still ours" : "from before");
            }
            if (!good) { left_count = 0; release(in.show ? Why::Quiet : Why::Closed, false); }
            else if (!in.show) release(Why::Closed);
            else if (!in.calm || !in.who) release(Why::Quiet);
            else if (thread_missed >= 3) release(Why::Unknown);
            else if (thread && *thread != cam_thread) release(given_up ? Why::GivenUp : Why::Quiet);
        } else if (in.calm && in.show && state != State::Off && state != State::Back && state != State::GivenUp) {
            if (const auto t = n.ask<std::int32_t>(used::kThread)) { thread = *t; thread_missed = 0; }
            else if (++thread_missed >= 3) thread.reset();
        }
        if (!in.calm) left_count = 0;  // a load is going on: what was made before it is gone, and its numbers mean nothing
        remove_left();

        if (state == State::Back) {
            if (!in.show) why = Why::Closed;
            if (!settle()) {
                if (in.show && flags[Cutscene].value && in.calm) why = Why::Scene;
                if (in.show && theirs && ms - back_since >= 10'000) told_stuck = true;
                return {false, 0, shown_line()};
            }
            travelling = false;
            if (!in.show) go(State::Off);
            else if (why == Why::Closed) start();
            else go(given_up ? State::GivenUp : State::Wait);
            next_ask = 0;
        }
        if (!in.show) { search.on = false; curtain = 0; made_at = -1; go(State::Off); return {}; }
        if (state == State::Off) start();
        read_wish();

        const bool busy = state == State::Check || state == State::Look || state == State::Open || state == State::Live;
        if (busy) {
            Why now = Why::Quiet;
            bool answered = true, over = true; // over: a load, or somebody else is played now
            if (in.calm && in.who) {
                const Handle before = ped;
                answered = ask_body();
                const bool same = ped == before;
                over = !same;
                if (ped.valid()) ask_flags(!same);
                now = !same ? Why::Quiet : trouble(state == State::Look || state == State::Open || state == State::Live, answered);
            }
            if ((state != State::Check || over) && now != Why::Fine) { release(now); if (!owed) { next_ask = ms + 100; go(State::Wait); } return {false, 0, shown_line()}; }
            if (state == State::Check) check(answered);
            else if (state == State::Look) look_step();
            else if (state == State::Open) open();
            else live();
        } else if (state == State::Wait) wait();
        if (state == State::Wait && given_up) go(State::GivenUp);
        detail();
        return {seen && shown, curtain, shown_line(), view, view == used.view || (state == State::Live && still_looking())};
    }
    bool asks_new() const { return !(used == wish) || about_used != about; }
    // Everybody can see that it is no good view, and the player can do something about it
    bool from_a_poor_side() const { return !by_hand && !through && std::abs(wrap(turn.goal - front - used.turn)) > (has_front(view) ? 50 : 100); }
    bool still_looking() const { return (search.on && !search_again) || travelling || cut == 1 || asks_new() || !(waiting == wish) || about_waiting != about; } // what is shown now says nothing about the view that was asked for
    const char* shown_line() const
    {
        if (!in.show) return "";
        if (state == State::Live) return used.view >= View::keep || still_looking() ? "" : view != used.view ? kTooLittle[static_cast<std::size_t>(used.view)] : from_a_poor_side() ? kFromTheSide : "";
        if (state == State::Open) return made_at >= 0 && ms - made_at >= 700 ? kReady : ""; // only when the dark lasts
        if (state == State::Check && ms - good_since >= 700 && waits_for_script()) return kReady;
        if (state == State::Back && told_stuck && theirs) return kStuck;
        if (state == State::GivenUp) return text(Why::GivenUp).line;
        return ms - opened_at < 400 && why != Why::Fine && releases_at_open == releases ? "" : text(why).line; // she may still be coming to a stop
    }
    void detail()
    {
        if (!o.detail || ms < next_detail || (state != State::Live && state != State::Wait)) return;
        next_detail = ms + 1'000;
        if (state == State::Wait) say("waiting (%s%s%s): legs %.2f, upright %.2f, span %.3f, speed %.2f", text(why).log, why == Why::Unknown ? ", " : "", why == Why::Unknown ? missing : "", legs, upright, span, speed);
        else say("%s: camera at %.2f %.2f %.2f, distance %.2f, lens %.1f, side %+.0f, legs %.2f, upright %.2f, span %.3f, speed %.2f, free way %.2f", name_of(view), eye.x, eye.y, eye.z, length(eye - target()), lens.x, wrap(side_now() - front), legs, upright, span, speed, std::isinf(limit) ? 99. : limit);
    }

    Shown tick(const Now& now) noexcept
    {
        const double start_time = clock();
        gap = ever && now.ms > ms ? now.ms - ms : 0;
        dt = static_cast<double>(std::min<std::int64_t>(gap, 100)) / 1000;
        in = now;
        ms = now.ms;
        Shown out;
        try { out = step(); }
        catch (...) { given_up = true; try { release(Why::GivenUp); } catch (...) {} out = {}; }
        const double us = clock() - start_time;
        if (state != State::Off) { sum_us += us; ++ticks; worst_us = std::max(worst_us, us); }
        if (us > 2'000 && camera_on()) {
            say("slow tick: %.2f ms, %s", us / 1000, kStates[static_cast<int>(state)]);
            long_ticks = {long_ticks[1], long_ticks[2], ms};
            if (!half_speed && ms - long_ticks[0] < 10'000) { half_speed = true; say("three slow ticks in 10 s: rays and slow questions at half speed from now on"); }
        }
        return out;
    }
};

Preview::Preview(live::Natives& natives, Options options) : i_(std::make_unique<Impl>(natives, std::move(options))) {}
Preview::~Preview() = default;
Shown Preview::tick(const Now& now) noexcept
{
    i_->called = true;
    return i_->tick(now);
}
void Preview::end_of_tick(std::int64_t ms) noexcept
{
    if (!i_->called && i_->ever) { Now closing = i_->in; closing.show = false; closing.ms = std::max(ms, i_->ms); i_->tick(closing); }
    i_->called = false;
}
bool Preview::owes() const noexcept { return i_->stop_again || i_->idle_held || (i_->owed && i_->not_told); }
bool Preview::settle_after_crash(std::int64_t ms) noexcept
{
    Now closing = i_->in;              // whether the game is loading nobody can say any more: no camera number is used, only the switch
    closing.show = false; closing.calm = true; closing.ms = std::max(ms, i_->ms);
    i_->left_count = 0;
    if (i_->probe) if (const auto t = i_->n.ask<std::int32_t>(used::kThread); !t || *t != i_->probe_thread) i_->probe = 0;
    i_->tick(closing);
    return i_->state == State::Off && !i_->owed && !i_->idle_held;
}
void Preview::give_back() noexcept
{
    i_->crashed = true;                // the log may be what went wrong
    try {
        if (i_->camera_on() || i_->idle_held) {
            const bool sure = i_->shown;
            i_->release(Why::Closed);
            if (sure && !i_->stop_again && !i_->idle_held && i_->n.ask<bool>(used::kGameCam).value_or(false)) i_->note("");
        }
        // Hands were kept off until now. Whoever has the picture keeps it, but where nobody can lose anything it is switched off here
        if (i_->owed && i_->not_told && !i_->n.ask<bool>(used::kCutscene).value_or(true)
            && (!i_->theirs || i_->n.ask<bool>(used::kGameCam).value_or(false) || (i_->probe && i_->n.ask<bool>(used::kRendering, i_->probe).value_or(false)))) {
            i_->stop_showing();
            if (!i_->stop_again) i_->drop_probe();
        }
    } catch (...) {}
    i_->crashed = false;
}
Numbers Preview::numbers() const noexcept
{
    const Impl& i = *i_;
    return {kStates[static_cast<int>(i.state)], i.view, i.cam, i.eye.x, i.eye.y, i.eye.z, length(i.eye - i.target()), i.lens.x, wrap(i.side_now() - i.front), i.way == Way::tight, i.near_told, i.flags[Visible].known ? i.flags[Visible].value : -1, i.legs, i.upright, i.span,
            i.ticks ? i.sum_us / static_cast<double>(i.ticks) : 0, i.worst_us, i.releases};
}

} // namespace ace::preview
