// Every state and every way out, every native failing, the watchdogs. After each of them nothing may be left behind
#include "check.hpp"
#include "stage.hpp"
#include <windows.h>
#include <algorithm>

using namespace stage;
using namespace ace::preview;
using check::expect; using check::fmt;
namespace {
bool g_all = false;
int g_seeds = 150;
void report(const Player& p) { const std::size_t most = g_all ? 400 : 22; if (check::printed < 6) for (std::size_t i = p.log.size() > most ? p.log.size() - most : 0; i < p.log.size(); ++i) std::cout << "    " << p.log[i] << "\n"; }
bool good(bool ok, const Player& p, const std::string& what) { if (!expect(ok, what)) report(p); return ok; }
void treated(const Stage& s, const std::string& what) { for (const auto& m : s.mistakes) expect(false, what + ": the game was treated wrongly: " + m); }
bool line_is(const Player& p, const char* text) { return std::string_view(p.shown.line) == text; }
const char* const kReadyLine = "Getting the camera ready.";
const char* const kStuckLine = "Another camera is on. Is the picture stuck? Close this menu and open it again.";
const char* const kOffLine = "The preview is off right now. The menu works as usual.";
// The menu is closed: a tick later the game's camera has the picture, and after a moment nothing at all is left
void closed(Stage& s, Player& p, const std::string& what)
{
    p.now.show = false;
    p.tick(16);
    std::string why;
    good(!s.script_cameras(), p, what + ": closing gives the camera back in that tick");
    p.run(3);
    (void)s.clean(&why), good(s.clean() && p.in("off") && p.note.empty() && p.shown.curtain == 0 && !*p.shown.line, p, what + ": afterwards nothing is left: " + why + p.p->numbers().state + " note '" + p.note + "'");
    const int calls = s.all_calls;
    p.run(1);
    good(s.all_calls == calls, p, what + ": and closed it asks the game nothing");
}

void opening()
{
    Stage s;
    Player p(s);
    p.run(1);
    expect(s.all_calls == 0 && p.in("off"), "closed: no native at all");
    expect(p.now.lamps == 1'600, "the standard for the lamps, from the real game");
    p.now.lamps = 200;
    p.now.show = true;
    const auto start = s.now;
    p.until([&] { return p.shown.curtain > 0; }, 3);
    const auto dark = s.now - start;
    p.until([&] { return p.live(); }, 5);
    const auto live = s.now - start;
    good(p.live() && s.ours() && s.ours()->near_clip == .1f, p, "it opens, and the camera has the picture");
    expect(p.shown.curtain == 1, "it is still dark at that moment");
    expect(line_is(p, kReadyLine) || line_is(p, ""), "and no other line stands there");
    p.until([&] { return p.shown.curtain == 0; }, 2);
    std::cout << "  first opening: dark after " << dark << " ms, picture on after " << live << ", bright after " << s.now - start << "\n";
    expect(dark < 500 && live < 1'100 && s.now - start < 1'400, "the first one is as quick as the next ones");
    expect(p.shown.on && line_is(p, "") && !p.note.empty() && s.lamps.size() == 2, "shown, two lamps, and the note says so");
    expect(s.lamp_power.size() == 2 && s.lamp_power[0] == 200 && s.lamp_power[1] == 90, "as strong as was asked for");
    p.now.lamps = 1'600; p.tick(16); expect(s.lamp_power.size() == 2 && s.lamp_power[0] == 1'600 && s.lamp_power[1] == 720, "and stronger");
    p.now.lamps = 0; p.tick(16); expect(s.lamps.empty(), "lamps off"); p.now.lamps = 200;
    p.run(10);
    std::cout << "  natives a tick: at most " << s.most_calls << ", rays at most " << s.most_rays << "\n";
    expect(s.most_calls <= 60 && s.most_rays <= 3, "not too many natives in a tick");
    closed(s, p, "from live");
    p.now.show = true;
    const auto again = s.now;
    p.until([&] { return p.live() && p.shown.curtain == 0; }, 5);
    std::cout << "  the next opening: bright after " << s.now - again << " ms\n";
    expect(s.now - again < 1'400, "the next one is quicker");
    closed(s, p, "the second time");
    treated(s, "opening");
}

// The menu is closed, or something happens, after every single tick from the opening on
using Event = std::function<void(Stage&, Player&)>;
void every_moment()
{
    struct Case { const char* name; Event event; bool closes; const char* line; };
    const Case cases[] = {
        {"closed", [](Stage&, Player& p) { p.now.show = false; }, true, ""},
        {"dead", [](Stage& s, Player&) { s.dead = true; }, false, ""},
        {"cutscene", [](Stage& s, Player&) { s.cutscene = true; }, false, "The preview comes back after this scene."},
        {"switching", [](Stage& s, Player&) { s.switching = true; }, false, ""},
        {"vehicle", [](Stage& s, Player&) { s.getting_in = true; }, false, "Get out of the vehicle to see the preview."},
        {"load", [](Stage& s, Player&) { s.load(); }, false, ""},
        {"a load nobody saw", [](Stage& s, Player&) { s.number_again = true; s.load_unseen(); }, false, nullptr},
        {"another person", [](Stage& s, Player&) { s.ped = {0x9000, 1}; }, false, nullptr},
        {"another script", [](Stage& s, Player&) { s.thread = 99; }, false, nullptr},
        {"not called any more", nullptr, true, ""},
        {"unloaded, and a new Ace", [](Stage&, Player& p) { p.fresh(); p.now.show = false; }, true, ""},
        {"ticks stop for 4 s", [](Stage& s, Player&) { s.step(4'000); }, false, nullptr},
        {"ticks stop, then closed", [](Stage& s, Player& p) { s.step(4'000); p.now.show = false; }, true, ""},
    };
    for (const Case& c : cases) {
        int moments = 0, on = 0;
        for (int after = 1; after < 360; after += after < 90 ? 1 : 7) { // 1.4 s: everything up to the camera being on. Then the long dark of the first one, and on into the glide
            Stage s;
            Player p(s);
            p.now.shot = {View::upper, 0};
            p.now.show = true;
            for (int i = 0; i < after; ++i) p.tick(16);
            const std::string what = fmt("%s after %d ticks (%s)", c.name, after, p.p->numbers().state);
            const bool had = s.script_cameras();
            on += had;
            ++moments;
            if (c.event) { c.event(s, p); p.tick(16); }
            else { s.step(16); s.begin_tick(); p.p->end_of_tick(s.now); p.p->end_of_tick(s.now); p.now.show = false; }
            const std::string_view name = c.name;
            // a new Ace first has to see that nobody has the picture; after a load that nobody saw the old number is not touched
            if (name == "another person" || name == "ticks stop for 4 s") {}
            else if (name == "a load nobody saw" || name == "unloaded, and a new Ace") p.run(2.2);
            if (name != "another person" && name != "ticks stop for 4 s") good(!s.script_cameras() || (name == "another script" && p.log.back().find("script 99") != std::string::npos) || (s.cutscene && !s.ours() && s.cameras_left() <= 1) || (name == "a load nobody saw" && !p.in("back") && s.ours()), p, what + ": the camera is given back");
            if (c.line && !(name == "load")) { p.run(.5); good(line_is(p, c.line), p, what + ": the line: " + p.shown.line); }
            // it is over: she stands there again
            s.dead = s.cutscene = s.switching = s.getting_in = false;
            if (!c.closes) {
                good(p.until([&] { return p.live() && p.shown.curtain == 0; }, 12), p, what + ": it starts again by itself");
                p.now.show = false;
                if (name == "another script") { p.tick(16); s.thread = 71; } // the first script runs again: only it can remove its camera
            }
            for (int i = 0; i < 300; ++i) p.tick(16);
            std::string why;
            (void)s.clean(&why), good(s.clean() && p.in("off") && p.note.empty(), p, what + ": in the end nothing is left: " + why + p.p->numbers().state);
            treated(s, what);
        }
        std::cout << "  " << c.name << ": " << moments << " moments, " << on << " with the camera on\n";
    }
}

void reasons()
{
    struct Case { const char* name; std::function<void(Stage&, bool)> set; const char* line; int within; };
    const char* still = "Stand still to see the preview.";
    const Case cases[] = {
        {"cutscene", [](Stage& s, bool on) { s.cutscene = on; }, "The preview comes back after this scene.", 16}, {"switching", [](Stage& s, bool on) { s.switching = on; }, "", 16},
        {"mission", [](Stage& s, bool on) { s.mission = on; }, "There is no preview during a mission.", 130}, {"vehicle", [](Stage& s, bool on) { s.vehicle = on; s.pose = on ? Pose::Sitting : Pose::Standing; }, "Get out of the vehicle to see the preview.", 16},
        {"getting in", [](Stage& s, bool on) { s.getting_in = on; }, "Get out of the vehicle to see the preview.", 16}, {"sitting", [](Stage& s, bool on) { s.pose = on ? Pose::Sitting : Pose::Standing; }, "Stand up to see the preview.", 340},
        {"lying", [](Stage& s, bool on) { s.pose = on ? Pose::Lying : Pose::Standing; }, "Stand up to see the preview.", 340}, {"crouching", [](Stage& s, bool on) { s.pose = on ? Pose::Crouching : Pose::Standing; }, "Stand up to see the preview.", 340},
        {"swimming", [](Stage& s, bool on) { s.swimming = on; s.pose = on ? Pose::Lying : Pose::Standing; }, "Get out of the water to see the preview.", 130},
        {"under water", [](Stage& s, bool on) { s.under_water = on; }, "Get out of the water to see the preview.", 130}, {"falling", [](Stage& s, bool on) { s.falling = on; }, still, 130},
        {"fallen", [](Stage& s, bool on) { s.fallen = on; s.pose = on ? Pose::Lying : Pose::Standing; }, still, 130}, {"jumping", [](Stage& s, bool on) { s.jumping = on; }, still, 130}, {"climbing", [](Stage& s, bool on) { s.climbing = on; }, still, 130},
        {"ladder", [](Stage& s, bool on) { s.ladder = on; }, still, 130}, {"in the air", [](Stage& s, bool on) { s.in_air = on; }, still, 16}, {"parachute", [](Stage& s, bool on) { s.parachute = on; }, still, 130},
        {"walking", [](Stage& s, bool on) { s.speed = on ? 1.4f : 0; }, still, 340}, {"dead", [](Stage& s, bool on) { s.dead = on; }, "", 16}, {"a fight", [](Stage& s, bool on) { s.fighting = on; }, "There is no preview during a fight.", 130},
        {"invisible", [](Stage& s, bool on) { s.invisible = on; }, "Load your save again to see the preview.", 1'130},
        {"a load", [](Stage& s, bool on) { if (on) s.load(); }, "", 16}};
    for (const Case& c : cases) {
        { // while she is filmed
            Stage s;
            Player p(s);
            if (!good(p.open(), p, std::string(c.name) + ": opens")) continue;
            p.run(1);
            c.set(s, true);
            const auto start = s.now;
            const auto kept = [&] { return s.ours() || (s.script_cameras() && !s.cutscene); }; // a cutscene has the picture itself, whatever we switched on: hands off
            p.until([&] { return !kept(); }, 3);
            good(!kept() && s.now - start <= c.within + 16, p, fmt("%s: the game's camera is back after %d ms", c.name, static_cast<int>(s.now - start)));
            expect(p.shown.curtain == 0, std::string(c.name) + ": and nothing is dark");
            p.run(.2);
            good(line_is(p, c.line), p, std::string(c.name) + ": says: " + p.shown.line);
            p.run(5);
            if (std::string_view(c.name) != "a load") good(!kept() && line_is(p, c.line), p, std::string(c.name) + ": and stays away");
            c.set(s, false);
            good(p.until([&] { return p.live() && p.shown.curtain == 0; }, 12), p, std::string(c.name) + ": over: it starts by itself");
            closed(s, p, c.name);
            treated(s, c.name);
        }
        { // already so when the menu is opened
            Stage s;
            Player p(s);
            c.set(s, true);
            p.now.show = true;
            float dark = 0;
            for (int i = 0; i < 60; ++i) { p.tick(16); dark = std::max(dark, p.shown.curtain); }
            good(!s.calls.contains(used::kCreate) && dark == 0 && line_is(p, c.line), p, std::string(c.name) + ": opened then: no camera, no dark, and the line: " + p.shown.line);
            c.set(s, false);
            good(p.until([&] { return p.live() && p.shown.curtain == 0; }, 12), p, std::string(c.name) + ": over: it starts");
            closed(s, p, std::string(c.name) + " before");
            treated(s, c.name);
        }
    }
    // things that are asked only before the camera is on
    for (const bool person : {true, false}) {
        Stage s;
        Player p(s);
        (person ? s.first_person : s.game_script_camera) = true;
        p.now.show = true;
        p.run(1.5);
        good(!s.calls.contains(used::kCreate) && line_is(p, person ? "Switch to third person to see the preview." : "Another camera is on. The preview starts when it is free."), p, std::string("before the start: ") + p.shown.line);
        if (person) { p.now.first_person = true; expect(p.until([&] { return p.live(); }, 5), "the test plugin may film her in first person"); p.now.first_person = false; }
        s.first_person = s.game_script_camera = false;
        expect(p.until([&] { return p.live(); }, 5), "over: it starts");
        closed(s, p, "before the start");
        treated(s, "before the start");
    }
    { // another save, but the same script and the same number, now a camera of the game's own
        Stage s;
        s.number_again = true;
        Player p(s);
        p.open();
        s.finish_loading();
        s.thread -= 13;
        s.ped = {0x1000, 0x7};
        s.loaded_at = -10'000;
        p.run(3);
        treated(s, "another save, the same number");
    }
    { // short twitches do no harm, and the border between leaning and sitting does not flicker
        Stage s;
        Player p(s);
        s.pose = Pose::Leaning;
        good(p.open(), p, "leaning is filmed");
        const int before = p.p->numbers().releases;
        for (int i = 0; i < 10; ++i) { s.pose = Pose::Sitting; s.speed = 1; p.run(.2); s.pose = Pose::Leaning; s.speed = 0; p.run(.3); }
        good(p.live() && p.p->numbers().releases == before, p, "0.2 s of something else: she stays in the picture");
        closed(s, p, "leaning");
        treated(s, "leaning");
    }
    { // she comes to a stop just after the menu was opened: no line flashes
        Stage s;
        Player p(s);
        s.speed = 3;
        p.now.show = true;
        bool said = false;
        for (int i = 0; i < 15; ++i) { p.tick(16); said = said || *p.shown.line; }
        s.speed = 0;
        for (int i = 0; i < 100; ++i) { p.tick(16); said = said || (*p.shown.line && !line_is(p, kReadyLine)); }
        expect(!said, "coming to a stop: no line flashes up");
        treated(s, "stopping");
    }
}

void taken() // somebody else takes the picture
{
    { // a cutscene: it keeps it, and afterwards the game has its own camera
        Stage s;
        Player p(s);
        p.open();
        s.cutscene = true;
        p.run(6);
        good(s.picture() == Picture::Scene && !s.ours() && s.cameras_left() <= 1, p, "the cutscene keeps the picture"); // ours waits behind it: when it shows again, nobody has followed the scene
        p.now.show = false;
        p.run(3);
        s.cutscene = false;
        p.run(.5);
        good(s.picture() == Picture::Game, p, "half a second after it the game's camera is there");
        p.run(3.5);
        std::string why;
        (void)s.clean(&why), good(s.clean() && s.picture() == Picture::Game && p.note.empty() && p.in("off"), p, "after it the game's camera is there: " + why);
        treated(s, "a cutscene");
    }
    // One of the scripts' cameras follows a scene at once, or after a moment without anybody, and lasts. Then the game ends it, or only takes it away
    for (const int gap : {0, 1, 5, 12, 18}) for (const int lasts : {30, 60, 90, 120, 180, 900}) for (const bool open : {true, false}) for (const bool tidy : {true, false}) {
        const std::string what = fmt("a camera of the game %d ms after a scene, for %d ms, menu %s, %s", gap * 16, lasts * 16, open ? "open" : "closed", tidy ? "tidy" : "script cameras left on");
        Stage s;
        Player p(s);
        p.open();
        s.cutscene = true;
        p.run(3);
        p.now.show = open;
        p.run(1);
        if (!gap) s.game_script_camera = true;
        s.cutscene = false;
        for (int i = 0; i < gap; ++i) p.tick(16);
        s.game_script_camera = true;
        for (int i = 0; i < lasts; ++i) p.tick(16);
        good(s.picture() == Picture::GameScript && s.script_cameras() && s.mistakes.empty(), p, what + ": it is left alone");
        if (tidy) s.end_game_camera(); else s.game_script_camera = false;
        p.run(1);
        good(s.picture() == Picture::Game || p.live() || s.ours(), p, what + ": a second after it somebody has the picture");
        if (open) good(p.until([&] { return p.live() && p.shown.curtain == 0; }, 6), p, what + ": and the preview comes back");
        closed(s, p, what);
        treated(s, what);
    }
    { // a scene can take our camera away with it: then the still picture ends by time, as before
        Stage s;
        Player p(s);
        p.open();
        s.cutscene = true;
        p.run(3);
        p.now.show = false;
        s.faults = {{used::kRendering, Bad::Zero, s.calls[used::kRendering], 0}, {used::kCamExists, Bad::Zero, s.calls[used::kCamExists], 0}};
        s.cutscene = false;
        p.run(5);
        good(s.picture() == Picture::Game && !s.script_cameras(), p, "our camera is gone with the scene: the game has its picture");
    }
    { // a camera of the game's own scripts
        Stage s;
        Player p(s);
        p.open();
        s.game_script_camera = true;
        p.run(.1);
        good(!p.live() && line_is(p, "Another camera is on. The preview starts when it is free."), p, std::string("a camera of the game: ") + p.shown.line);
        s.end_game_camera();
        good(p.until([&] { return p.live(); }, 6), p, "it is gone: the preview comes back");
        closed(s, p, "a camera of the game");
        treated(s, "a camera of the game");
    }
    for (const bool open : {true, false}) for (const int seconds : {1, 8, 11, 30, 120}) for (const bool tidy : {true, false}) { // the same for longer. tidy: the game switches script cameras off afterwards
        const std::string what = fmt("a camera of the game for %d s, menu %s, %s", seconds, open ? "open" : "closed", tidy ? "tidy" : "script cameras left on");
        Stage s;
        Player p(s);
        p.open();
        s.game_script_camera = true;
        p.run(.1);
        p.now.show = open;
        p.run(seconds);
        good(s.picture() == Picture::GameScript && s.script_cameras() && !p.note.empty(), p, what + ": it is left alone, and the note stays");
        if (open) good(line_is(p, seconds >= 11 ? kStuckLine : "Another camera is on. The preview starts when it is free."), p, what + ": says: " + p.shown.line);
        if (tidy) s.end_game_camera(); else s.game_script_camera = false;
        p.run(1);
        good(s.picture() == Picture::Game || p.live() || s.ours(), p, what + ": a second after it somebody has the picture");
        if (open) good(p.until([&] { return p.live() && p.shown.curtain == 0; }, 6), p, what + ": and the preview comes back");
        closed(s, p, what);
        treated(s, what);
    }
    { // it is not gone, but the picture is stuck and nothing says so: only the player can tell, by opening the menu again
        Stage s;
        Player p(s);
        p.open();
        s.faults = {{used::kRendering, Bad::Zero, s.calls[used::kRendering], 0}};
        p.run(9);
        good(s.script_cameras() && !line_is(p, kStuckLine), p, "stuck for 9 s: nothing is done");
        p.now.show = false; p.run(30); p.now.show = true; p.run(.5);
        good(s.script_cameras() && line_is(p, kStuckLine), p, std::string("the menu was opened again, but nobody had told him to: only the line: ") + p.shown.line);
        p.now.show = false; p.run(.2); p.now.show = true; p.run(.2);
        good(!s.script_cameras() && s.picture() == Picture::Game, p, "he has read it, closed the menu and opened it: the game has its picture");
        s.faults.clear();
        good(p.until([&] { return p.live(); }, 6), p, "and the preview comes back");
        closed(s, p, "stuck");
    }
    { // the game's own camera takes the picture back while script cameras are still switched on
        Stage s;
        Player p(s);
        p.open();
        s.game_took_back = true;
        p.run(.1);
        good(!s.script_cameras() && s.cameras_left() == 0, p, "the game took the picture back: script cameras are switched off, nothing is left");
        p.now.show = false;
        p.run(1);
        s.game_took_back = false;
        p.run(1);
        good(s.picture() == Picture::Game && s.clean() && p.note.empty(), p, "and when it lets go, the game still has the picture");
        treated(s, "the game took the picture back");
    }
    { // another camera comes in the first moments of ours: that says nothing about the type of ours
        Stage s;
        Player p(s);
        p.now.show = true;
        for (int i = 0; i < 2; ++i) {
            p.until([&] { return s.ours() != nullptr; }, 8);
            p.run(.1);
            s.game_script_camera = true;
            p.run(.6);
            s.end_game_camera();
        }
        good(p.until([&] { return p.live(); }, 12) && s.ours() && s.ours()->type == used::kCameraTypes[0] && !p.in("given up"), p, "disturbed twice while it starts: the same camera type is tried again, and works");
        closed(s, p, "disturbed while it starts");
        treated(s, "disturbed while it starts");
    }
    { // the idle camera after 30 s without input: twice again, then it gives up until the menu is opened again
        Stage s;
        Player p(s);
        s.idle_after = 30'000;
        p.now.show = true;
        int took = 0;
        bool before = false;
        for (int i = 0; i < 8'000 && !p.in("given up"); ++i) {
            p.tick(16);
            if (s.idle && !before) ++took;
            before = s.idle;
            if (s.idle && i % 100 == 99) { s.idle = false; s.idle_after = s.now + 5'000; } // it ends by itself, and comes again 5 s later
        }
        good(p.in("given up") && line_is(p, "The preview is off right now. The menu works as usual.") && took == 3, p, fmt("the idle camera took the picture %d times", took));
        s.idle = false; s.idle_after = 0;
        const int calls = s.all_calls;
        p.run(5);
        expect(s.all_calls == calls, "given up: it asks nothing any more");
        closed(s, p, "given up");
        good(p.open(), p, "opened again: it tries again");
        closed(s, p, "after giving up");
        treated(s, "the idle camera");
    }
    { // it has just begun when the menu is closed: it belongs to no script, so script cameras are switched off at once
        Stage s;
        Player p(s);
        p.open();
        s.idle_after = 1;
        s.step(16);
        expect(s.idle, "the idle camera has the picture");
        p.now.show = false;
        p.tick(16);
        good(!s.script_cameras(), p, "closed while the idle camera has the picture: script cameras are off in the same tick");
        s.idle = false; s.idle_after = 0;
        closed(s, p, "closed while the idle camera has the picture");
        treated(s, "closed while the idle camera has the picture");
    }
    { // the same, kept away
        Stage s;
        Player p(s);
        s.idle_after = 30'000;
        p.now.hold_idle = true;
        p.open();
        p.run(100);
        good(p.live() && s.idle_kept_away && p.note.find("idle") != p.note.npos, p, "kept away: she stays in the picture");
        p.now.hold_idle = false; p.tick(16);
        expect(!s.idle_kept_away, "and let go on request");
        p.now.hold_idle = true; p.tick(16);
        closed(s, p, "the idle camera kept away");
        treated(s, "the idle camera kept away");
    }
}

void camera_types()
{
    for (const int refuse : {1, 2}) {
        Stage s;
        s.refuse_type = refuse;
        Player p(s);
        p.now.show = true;
        p.until([&] { return p.live() || p.in("given up"); }, 12);
        if (refuse == 1) good(p.live() && s.ours() && s.ours()->type == used::kCameraTypes[1], p, "the first type does not show: the second one does");
        else good(p.in("given up") && line_is(p, "The preview is off right now. The menu works as usual.") && s.calls[used::kCreate] == 2 && !s.script_cameras(), p, "neither shows: it gives up after two");
        closed(s, p, "camera types");
        treated(s, "camera types");
    }
    Stage s;                           // the game's script changes all the time
    Player p(s);
    p.now.show = true;
    int changes = 0;
    while (changes < 12 && !p.in("given up")) { p.until([&] { return s.script_cameras() || p.in("given up"); }, 6); ++s.thread; ++changes; p.run(.1); }
    good(p.in("given up") && changes == 4 && line_is(p, kOffLine), p, fmt("a new script all the time: given up after %d changes", changes));
    p.now.show = false;
    p.run(4);
    expect(!s.script_cameras() && p.note.empty(), "and nothing is shown any more");
    treated(s, "scripts change");
}

// VISE borrows another script: the first camera can be neither switched off nor removed until that one runs again
void other_script()
{
    for (const bool oldest : {false, true}) for (const bool returns : {false, true}) {
        const std::string what = fmt("another script, the %s camera wins, the first script %s", oldest ? "older" : "newer", returns ? "comes back" : "stays away");
        Stage s;
        s.oldest_wins = oldest;
        Player p(s);
        p.open();
        s.thread = 99;
        p.run(1.5);
        good(!s.script_cameras() && s.cameras_left() == 1, p, what + ": first of all it waits");
        if (returns) { s.thread = 71; p.run(.6); expect(s.cameras_left() <= 1 && !s.own_left() == !s.script_cameras(), what + ": the old camera is gone"); }
        p.run(12);
        if (returns || !oldest) good(p.live(), p, what + ": it goes on");
        else good(p.in("given up") && !s.script_cameras() && s.calls[used::kCreate] >= 3, p, what + ": it can't work, and it gives up");
        good(std::none_of(p.log.begin(), p.log.end(), [](auto& l) { return l.find("FFE1773D") != l.npos; }), p, what + ": the type of the camera is not blamed");
        p.now.show = false;
        p.run(1);
        s.thread = 71;
        p.run(3);
        if (!returns) { s.thread = 99; p.run(1); }
        std::string why;
        (void)s.clean(&why), good(s.clean() && p.note.empty(), p, what + ": in the end nothing is left: " + why);
        treated(s, what);
    }
}

// The same in the first moments of the very first camera: nobody has seen yet whether its type works
void other_script_early()
{
    Stage s;
    s.oldest_wins = true;
    Player p(s);
    p.now.show = true;
    p.until([&] { return s.script_cameras(); }, 3);
    s.thread = 99;
    p.run(14);
    s.thread = 71;
    good(p.until([&] { return p.live(); }, 12) || p.in("given up"), p, "another script right at the start: it comes to an end");
    good(std::none_of(p.log.begin(), p.log.end(), [](auto& l) { return l.find("FFE1773D") != l.npos; }), p, "and the type of the camera is not blamed");
    treated(s, "another script right at the start");
}

// The ticks stood still and nobody has noticed a load: the count of loads is as before. Is it still our camera?
void pauses()
{
    enum { Same, Load, Person, Script };
    for (const int kind : {Same, Load, Person, Script}) {
        const std::string what = std::string("a pause of 6 s, ") + (kind == Same ? "nothing happened" : kind == Load ? "a load" : kind == Person ? "a load, the same script" : "a load, the same person");
        Stage s;
        s.number_again = true;
        Player p(s);
        p.open();
        p.run(1);
        const int before = p.p->numbers().releases;
        p.blind = true;
        if (kind == Same) s.now += 6'000;
        else s.load_unseen();
        if (kind == Person) s.thread -= 13;
        if (kind == Script) s.ped = {0x1000, 0x7};
        const auto start = s.now;
        p.tick(16);
        if (kind == Same) { good(p.live() && p.p->numbers().releases == before, p, what + ": it goes on"); closed(s, p, what); continue; }
        good(!p.live() && std::any_of(p.log.begin(), p.log.end(), [](auto& l) { return l.find("from before") != l.npos; }), p, what + ": the old camera number is not used any more");
        p.until([&] { return !s.script_cameras() || s.ours(); }, 20);
        good(s.now - start < 2'600, p, what + fmt(": the picture hung for %d ms", static_cast<int>(s.now - start)));
        if (kind == Script) { const auto now = s.thread; s.thread = 71; p.run(1); s.thread = now; } // the number must be forgotten for good
        good(p.until([&] { return p.live(); }, 12), p, what + ": it starts again");
        p.now.show = false;
        p.run(3);
        good(!s.script_cameras() && !s.own_left() && p.note.empty(), p, what + ": closed, nothing of it is on");
        treated(s, what);
    }
}

// What fails while she is filmed, for good. Each has a watch of its own
void lost_for_good()
{
    { // the rays
        Stage s;
        Player p(s);
        p.now.drift = 0;
        p.open();
        p.run(8);                      // everything has come to rest
        s.faults = {{used::kRay, Bad::Silent, s.calls[used::kRay], 0}};
        p.run(.5);
        good(!s.script_cameras() && line_is(p, kOffLine), p, std::string("no ray answers any more: over within half a second, not when something seems to stand there: ") + p.shown.line);
        treated(s, "no ray");
    }
    { // a ray that is never finished is no free way
        Stage s;
        s.ray_status = 1;
        Player p(s);
        p.now.show = true;
        p.run(6);
        good(!s.calls.contains(used::kCreate) && *p.shown.line, p, "rays that are never finished: no camera, and a line");
        treated(s, "an unfinished ray");
    }
    { // the place of the camera
        Stage s;
        Player p(s);
        p.open();
        p.run(1);
        s.faults = {{used::kCoord, Bad::Silent, s.calls[used::kCoord], 0}};
        for (int i = 0; i < 40; ++i) { p.now.turn = 3; p.tick(16); }
        good(p.p->numbers().releases >= 1, p, "the camera can't be placed any more: given back");
        p.run(10);
        good(!s.script_cameras() && line_is(p, kOffLine), p, std::string("and after three tries it is off: ") + p.shown.line);
        treated(s, "no place");
    }
    { // she can't be seen: never opened, and never an empty spot for long
        Stage s;
        s.invisible = true;
        Player p(s);
        p.now.show = true;
        p.run(3);
        good(!s.calls.contains(used::kCreate) && p.p->numbers().seen == 0, p, "invisible: no camera");
        p.now.unseen = true;
        good(p.until([&] { return p.live(); }, 8), p, "the test plugin may film her all the same");
        p.now.unseen = false;
        p.run(1.3);
        good(!s.script_cameras(), p, "and without that wish it is over");
        s.invisible = false;
        good(p.until([&] { return p.live(); }, 8), p, "visible: it starts");
        s.invisible = true; p.run(.5); s.invisible = false; p.run(.5);
        good(p.live(), p, "gone for half a second while she is dressed: the picture stays");
        closed(s, p, "invisible");
        treated(s, "invisible");
    }
}

// While a save is loading the game is asked nothing: neither with the menu open all the time, nor when it is opened just then
void loading()
{
    for (const bool filmed : {true, false}) {
        const std::string what = filmed ? "a load while she is filmed" : "the menu is opened during a load";
        Stage s;
        Player p(s);
        if (filmed) { p.open(); s.load(); }
        else { p.run(.5); s.load(); p.run(.1); p.now.show = true; }
        p.run(.2);
        const int calls = s.all_calls;
        p.run(1.5);
        good(s.loading && s.all_calls == calls, p, what + fmt(": %d questions in 1.5 s", s.all_calls - calls));
        good(p.until([&] { return p.live(); }, 14), p, what + ": afterwards it starts");
        closed(s, p, what);
        treated(s, what);
    }
}

// tick() is not reached any more, only end_of_tick(). Everything has to come to an end all the same
void not_called()
{
    for (const int kind : {0, 1, 2}) {
        const std::string what = std::string("only end_of_tick(), ") + (kind == 0 ? "a cutscene that ends" : kind == 1 ? "another script for a while" : "a camera of the game that ends");
        Stage s;
        Player p(s);
        p.open();
        (kind == 0 ? s.cutscene : kind == 2 ? s.game_script_camera : s.vehicle) = kind != 1;
        if (kind == 1) s.thread = 99;
        for (int i = 0; i < 3'750; ++i) { // 60 s
            s.step(16); s.begin_tick();
            p.p->end_of_tick(s.now);
            if (i == 125) { s.cutscene = s.game_script_camera = false; s.thread = 71; }
        }
        std::string why;
        (void)s.clean(&why), good(s.clean() && p.note.empty() && p.in("off") && s.picture() == Picture::Game, p, what + ": nothing is left: " + why);
        treated(s, what);
    }
}

// Every native does not answer, or answers nonsense, once and for good, from the first, a middle and a late call on, and then works again
void failing()
{
    std::vector<std::uint64_t> all;
    std::map<std::uint64_t, int> made;
    {
        Stage s;
        Player p(s);
        p.now.hold_idle = true;
        p.open();
        p.run(3);
        p.now.show = false;
        p.run(1);
        made = s.calls;
        for (auto& [h, n] : s.calls) all.push_back(h);
    }
    int runs = 0, never = 0, longest = 0;
    for (const std::uint64_t h : all) for (const Bad how : {Bad::Silent, Bad::Zero, Bad::One, Bad::Junk}) for (const int count : {1, 3, 0}) for (const int part : {0, 1, 2, 3, 4}) {
        Stage s;
        Player p(s);
        p.keep_log = true;
        const int from = part == 0 ? 0 : part == 1 ? 1 : part == 4 ? std::max(0, made[h] - 2) : made[h] * (part - 1) / 3;
        s.faults = {{h, how, from, count}};
        p.now.hold_idle = true;
        p.now.show = true;
        const std::string what = fmt("%016llX %s x%d from call %d", static_cast<unsigned long long>(h), how == Bad::Silent ? "silent" : how == Bad::Zero ? "0" : how == Bad::One ? "1" : "nonsense", count, from);
        ++runs;
        p.run(count ? 6 : 20);
        if (!count) never += !p.live();
        static constexpr std::uint64_t asked[] = {used::kCutscene, used::kSwitching, used::kMission, used::kInVehicle, used::kGettingIn, used::kDead, used::kInAir, used::kSwimming, used::kUnderWater, used::kFalling,
            used::kFallen, used::kJumping, used::kClimbing, used::kLadder, used::kParachute, used::kFighting, used::kSpeed, used::kPed, used::kCoords, used::kBonePlace, used::kThread, used::kRendering, used::kRay, used::kRayAnswer};
        if (!count && how == Bad::Silent && std::find(std::begin(asked), std::end(asked), h) != std::end(asked)) good(!p.live() && !s.script_cameras(), p, what + ": what Ace can't know any more ends the preview");
        if (count && how == Bad::Silent && !(h == used::kShowScript)) {
            if (p.in("given up")) { p.now.show = false; p.run(.5); p.now.show = true; } // three tries, then not before the menu is opened again
            good(p.until([&] { return p.live(); }, 12), p, what + ": it recovers");
        }
        // nobody is left in the dark, and there is no line about something that isn't so
        expect(p.live() || p.shown.curtain == 0 || p.in("open"), what + ": not dark for ever");
        // closing: the camera goes back at once, unless the very native that does it is mute
        p.now.show = false;
        p.tick(16);
        p.run(1);
        const bool can = !(h == used::kShowScript && !count);
        if (can) good(!s.script_cameras() || h == used::kRendering || h == used::kCamExists, p, what + ": the camera is given back");
        p.run(4);
        if (h == used::kRendering && how != Bad::Silent && s.script_cameras()) { // it says for good that somebody else has the picture: hands off until the player says that it is stuck
            for (const double seconds : {11., .2, .2, .2}) { p.now.show = !p.now.show; p.run(seconds); }
            p.now.show = false;
            p.run(.2);
        }
        if (can) good(!s.script_cameras(), p, what + ": the camera is given back in the end");
        s.faults.clear();              // the game answers again
        const auto start = s.now;
        std::string why;
        p.until([&] { return s.clean() && p.note.empty(); }, 6);
        if (how == Bad::Silent) longest = std::max(longest, static_cast<int>(s.now - start));
        // a native that said yes and did nothing can't be noticed: a camera object may stay, but it shows nothing
        const bool lied = how != Bad::Silent;
        good(!s.script_cameras() || (lied && h == used::kShowScript), p, what + ": answers again: nothing is shown: " + (s.clean(&why), why));
        if (!lied) (void)s.clean(&why), good(s.clean() && p.note.empty(), p, what + ": answers again: nothing is left: " + why + " note '" + p.note + "'");
        for (const auto& m : s.mistakes) if (!(h == used::kActive && m.find("switched on") != m.npos) && !(lied && (m.find("isn't there") != m.npos || m.find("two cameras") != m.npos || m.find("old or wrong person") != m.npos || m.find("destroyed while") != m.npos || m.find("wrong time") != m.npos || m.find("another script") != m.npos || (h == used::kPed && m.find("wrong arguments") != m.npos))) && !(h == used::kShowScript && lied)) expect(false, what + ": the game was treated wrongly: " + m);
    }
    std::cout << "  " << all.size() << " natives, " << runs << " runs, " << never << " of them without a preview, after a silent one clean again within " << longest << " ms\n";
}

// A crash, as in the real thing: an error in the middle of a native, out through everything, and a guard round the tick
constexpr DWORD kCrash = 0xE0ACE001;
bool guarded_tick(Player* p) // what the plugin does: whatever ends the tick, the camera goes back. No objects in here
{
    __try {
        __try { p->shown = p->p->tick(p->now); }
        __finally { if (AbnormalTermination()) p->p->give_back(); }
    } __except (GetExceptionCode() == kCrash ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return true; }
    return false;
}
void crashes()
{
    int crashed = 0, on = 0;
    for (int at = 1; at < 12'000; at += at < 400 ? 3 : 29) {
        Stage s;
        Player p(s);
        p.now.show = p.now.hold_idle = true;
        int calls = 0;
        bool boom = false;
        s.watch = [&](std::uint64_t) { if (!boom && ++calls == at) { boom = true; RaiseException(kCrash, 0, 0, nullptr); } };
        bool out = false, had = false;
        for (int i = 0; i < 400 && !out; ++i) {
            s.step(16);
            s.begin_tick();
            p.now.ms = s.now; p.now.calm = true; p.now.loads = s.loads; p.now.who = s.who;
            had = s.script_cameras();
            out = guarded_tick(&p);
        }
        if (!out) break;
        ++crashed;
        on += had;
        const std::string what = fmt("a crash in native call %d", at);
        good(!s.script_cameras() && !s.cameras_left() && !s.idle_kept_away, p, what + ": the camera is back in the same tick");
        // VISE never ticks that Ace again. A new one settles the rest
        p.fresh();
        p.now.show = false;
        p.run(3);
        std::string why;
        (void)s.clean(&why), good(s.clean() && p.note.empty(), p, what + ": and a new Ace finds nothing on: " + why + p.note);
        treated(s, what);
    }
    expect(crashed > 200 && on > 100, fmt("%d crashes, %d with the camera on", crashed, on));
    std::cout << "  " << crashed << " crashes, " << on << " with the camera on\n";
    // somebody else has the picture when it crashes. The plugin then ticks only settle_after_crash()
    for (const int kind : {0, 1, 2, 3, 4, 5}) {
        const std::string what = std::string("a crash while ") + (kind == 0 ? "a cutscene" : kind == 4 ? "a camera of the game that came in the same tick" : kind == 5 ? "the idle camera" : kind == 1 ? "a camera of the game" : kind == 2 ? "the game's own camera" : "a cutscene that has just ended") + (kind == 3 ? ": nobody has the picture" : " has the picture");
        Stage s;
        Player p(s);
        p.open();
        (kind == 1 || kind == 4 ? s.game_script_camera : kind == 2 ? s.game_took_back : kind == 5 ? s.idle : s.cutscene) = true;
        if (kind < 4) p.run(kind == 2 ? .02 : 1);
        else { s.step(16); s.begin_tick(); }
        if (kind == 3) { s.cutscene = false; p.run(.5); }
        p.p->give_back();
        const bool owes = p.p->owes(), stays = kind < 2 || kind == 4;
        if (stays) good(owes, p, what + ": it knows that somebody has to look again");
        if (!stays) { s.step(16); good(!s.script_cameras(), p, what + ": switched off in the same tick"); }
        bool done = false;
        for (int i = 0; i < 1'000 && owes; ++i) { s.step(16); s.begin_tick(); done = p.p->settle_after_crash(s.now); if (i == 300) { expect(!stays || (!done && s.script_cameras()), what + ": left alone as long as it lasts"); s.cutscene = s.game_script_camera = false; } }
        s.game_took_back = s.idle = false;
        s.step(16);
        std::string why;
        (void)s.clean(&why), good((done || !owes) && s.picture() == Picture::Game && s.clean(), p, what + ": afterwards the game has its picture: " + why);
        treated(s, what);
    }
    // the plugin is gone without any guard, and a new one comes: with the menu open or closed, in a cutscene, after a load
    for (const char* then : {"closed", "open", "cutscene", "load"}) {
        Stage s;
        Player p(s);
        p.now.hold_idle = true;
        p.open();
        expect(p.note.find("cam=") != p.note.npos, "the note is written");
        const std::string kind = then;
        p.fresh();
        p.now.hold_idle = false;
        p.now.show = kind == "open";
        if (kind == "cutscene") s.cutscene = true;
        if (kind == "load") s.load_unseen();
        p.tick(16);
        if (kind == "closed") good(!s.script_cameras() && !s.cameras_left(), p, "a new Ace gives the camera back in its first tick");
        p.run(3);
        s.cutscene = false;
        p.run(3);
        std::string why;
        if (kind == "open") good(p.live() && s.cameras_left() == 1, p, "a new Ace with the menu open: one camera, its own");
        else (void)s.clean(&why), good(s.clean() && p.note.empty(), p, "a new Ace, " + kind + ": nothing is left: " + why);
        p.now.show = false;
        p.run(3);
        (void)s.clean(&why), good(s.clean() && p.note.empty(), p, "a new Ace, " + kind + ", closed: nothing is left: " + why);
        treated(s, "a new Ace, " + kind);
    }
    for (const char* note : {"x", "cam=", "cam=99999999999999 thread=-", "cam=-5 thread=3", "cam=7 thread=71", "\xff\xfe idle"}) {
        Stage s;
        Player p(s);
        p.note = note;
        p.run(3);
        good(p.note.empty() && p.in("off") && s.clean(), p, std::string("a strange note is dealt with: ") + note);
        treated(s, "a strange note");
    }
}

void dressing() // Ace puts something on her: the bones may say nothing for a while
{
    for (const int ms : {300, 1'500, 2'300, 6'000}) {
        Stage s;
        Player p(s);
        p.open();
        p.run(3);
        p.now.drift = 0;
        p.run(1);
        const V3 at = s.ours()->at;
        s.dressing = Dressing{s.now, s.now + ms};
        double moved = 0;
        const auto end = s.now + ms;
        while (s.now < end) { p.tick(16); if (s.ours()) moved = std::max(moved, length(s.ours()->at - at)); }
        if (ms < 2'500) good(p.live() && moved < .05, p, fmt("%d ms without bones: the camera holds its place, %.3f m", ms, moved));
        else good(!s.script_cameras() && line_is(p, "The preview is off right now. The menu works as usual."), p, std::string("6 s without bones: given back, and it says: ") + p.shown.line);
        good(p.until([&] { return p.live(); }, 6), p, "and it goes on");
        closed(s, p, "dressing");
        treated(s, "dressing");
    }
    Stage s;                           // she is put somewhere else
    Player p(s);
    p.open();
    s.place = s.place + V3{40, -3, 2};
    p.tick(16);
    good(p.live() && s.ours() && length(s.ours()->at - s.place) < 7, p, "she stands somewhere else at once: the camera too");
    closed(s, p, "moved");
    treated(s, "moved");
}

void black_first() // the first camera of a game: dark until the game says that it shows ours, whether that takes 27 ms as in the real game or longer
{
    for (const int late : {0, 27, 150, 350}) {
        Stage s;
        s.shows_after = late;
        Player p(s);
        p.now.show = true;
        std::int64_t on = 0, bright = 0;
        bool early = false;
        while (s.now < 8'000 && !bright) {
            p.tick(16);
            if (s.script_cameras() && !on) on = s.now;
            if (on && !s.ours()) early = early || p.shown.curtain < 1;
            if (on && p.shown.curtain == 0) bright = s.now;
        }
        good(!early && bright && bright - on < 1'000, p, fmt("the first camera, shown after %d ms: dark until then, bright after %d", late, static_cast<int>(bright - on)));
        treated(s, "the first camera");
    }
    Stage s;                           // the game never shows it: never bright
    s.shows_after = 1'000'000;
    Player p(s);
    p.now.show = true;
    bool bright = false;
    while (s.now < 8'000) { p.tick(16); bright = bright || p.shown.on || (s.script_cameras() && p.shown.curtain < 1); }
    good(!bright && !s.script_cameras(), p, "the game never shows our camera: it never gets bright, and it is given back");
    treated(s, "never shown");
}

void nonsense_speed() // P1
{
    { // while she is filmed, for five seconds, as:13
        Stage s;
        Player p(s);
        good(p.open(), p, "opens");
        p.run(2);
        const int before = p.p->numbers().releases;
        s.speed_nonsense_until = s.now + 5'000;
        bool always = true;
        for (int i = 0; i < 400; ++i) { p.tick(16); always = always && s.ours() && !*p.shown.line; }
        good(always && p.p->numbers().releases == before, p, "a speed of 1e9 while she stands: she stays in the picture");
        // and it doesn't hide that she really walks
        s.speed_nonsense_until = s.now + 5'000;
        const auto start = s.now;
        for (int i = 0; i < 100 && s.script_cameras(); ++i) { s.place = s.place + V3{.0224, 0, 0}; p.tick(16); }
        good(!s.script_cameras() && s.now - start < 900 && line_is(p, "Stand still to see the preview."), p, fmt("she walks and the speed is nonsense: over after %d ms", static_cast<int>(s.now - start)));
        good(p.until([&] { return p.live(); }, 4) && s.now < s.speed_nonsense_until + 1'000, p, "she stands again: it comes back");
        closed(s, p, "nonsense");
        treated(s, "nonsense");
    }
    { // what the real game had answered: the numbers of the log are the bits of these speeds. She shifts her feet a little
        constexpr std::uint32_t log[] = {1026935680, 1063998208, 1053457152, 1012954496, 1000881280};
        Stage s;
        Player p(s);
        good(p.open(), p, "opens");
        p.run(1);
        bool always = true;
        for (const std::uint32_t bits : log) for (int i = 0; i < 60; ++i) {
            s.speed = std::bit_cast<float>(bits);
            if (s.speed > .45f && i >= 12) s.speed = .1f; // the fast one is one step of 0.2 s
            p.tick(16);
            always = always && s.ours() && !*p.shown.line;
        }
        good(always, p, "the speeds of the log, 0.04, 0.92, 0.40, 0.01 and 0.005 m/s: she stays in the picture");
        s.speed = .4f; p.run(2);
        good(p.live(), p, "0.4 m/s is standing");
        s.speed = .5f; p.run(.5);
        good(!s.script_cameras(), p, "0.5 m/s is walking");
        s.speed = 0;
        closed(s, p, "the speeds of the log");
        treated(s, "the speeds of the log");
    }
    { // already so when the menu is opened
        Stage s;
        s.speed_nonsense_until = 5'000;
        Player p(s);
        p.now.show = true;
        bool said = false;
        good(p.until([&] { said = said || *p.shown.line; return p.live(); }, 2) && !said, p, "a speed of 1e9 at the start: it opens all the same");
        closed(s, p, "nonsense at the start");
        treated(s, "nonsense at the start");
    }
}

void long_game() // anything, in any order, for hours. More seeds: state_test long-game 3000
{
    int opened = 0;
    std::uint32_t r = 7;
    const auto pick = [&](int n) { r = r * 1664525u + 1013904223u; return static_cast<int>((r >> 8) % static_cast<std::uint32_t>(n)); };
    for (int seed = 1; seed <= g_seeds; ++seed) {
        r = static_cast<std::uint32_t>(seed) * 7919u;
        Stage s;
        s.number_again = pick(2) == 0;
        s.idle_after = pick(3) ? 0 : 30'000;
        Player p(s);
        p.now.hold_idle = pick(4) == 0;
        const std::string what = fmt("seed %d", seed);
        for (int i = 0; i < 400; ++i) {
            switch (pick(24)) {
            case 0: case 1: case 2: p.now.show = true; break;
            case 3: p.now.show = false; break;
            case 4: s.cutscene = !s.cutscene; break;
            case 5: s.vehicle = !s.vehicle; break;
            case 6: s.pose = static_cast<Pose>(pick(6)); break;
            case 7: s.pose = Pose::Standing; s.vehicle = s.cutscene = s.swimming = s.dead = s.switching = s.in_air = false; s.speed = 0; break;
            case 8: s.speed = static_cast<float>(pick(3)); break;
            case 9: if (!s.loading) s.load(); break;
            case 10: if (!s.loading && pick(3) == 0) s.load_unseen(); break;
            case 11: ++s.thread; break;
            case 12: p.now.shot = {static_cast<View>(pick(7)), static_cast<float>(pick(8) * 45 - 180)}; break;
            case 13: p.now.turn = static_cast<float>(pick(400) - 200); break;
            case 14: p.now.zoom = static_cast<float>(pick(9) - 4); p.now.tilt = static_cast<float>(pick(60) - 30); break;
            case 15: s.dead = !s.dead; break;
            case 16: s.switching = !s.switching; if (!s.switching) s.who = pick(2) ? ace::swap::Who::Lucia : ace::swap::Who::Jason; break;
            case 17: s.idle = false; break;
            case 18: s.world = pick(2) ? std::vector<Box>{{{.5 + pick(3), -9, 0}, {4, 9, 3}}, {{-9, .5 + pick(3), 0}, {9, 5, 3}}} : std::vector<Box>{}; break;
            case 19: p.fresh(); break;
            case 20: s.step(200 + 1'000 * pick(5)); break;
            case 21: if (pick(3) == 0) { s.invisible = !s.invisible; break; } if (pick(3) == 0) { p.now.through = !p.now.through; break; } s.dressing = Dressing{s.now, s.now + 500 * pick(8)}; break;
            case 22: s.faults = {{used::kRendering, Bad::Silent, s.calls[used::kRendering], pick(5) + 1}}; break;
            default: s.pose = Pose::Standing; s.vehicle = s.cutscene = s.dead = s.switching = s.invisible = false; s.speed = 0; break;
            }
            p.run(.05 * pick(40), pick(3) ? 16 : 45);
            opened += p.live();
            if (s.cutscene && !s.mistakes.empty()) break;
        }
        p.now.show = false;
        s.cutscene = s.idle = false; s.idle_after = 0;
        p.run(8);
        std::string why;
        s.clean(&why);
        good(!s.script_cameras() && !s.ours() && !s.own_left() && !s.idle_kept_away && p.note.empty() && p.in("off"), p, what + ": nothing is left: " + why + p.p->numbers().state + p.note); // what a script made that is gone can't be removed
        treated(s, what);
        if (!s.mistakes.empty()) report(p);
        if (check::failures > 12) return;
    }
    std::cout << "  seen live " << opened << " times\n";
    expect(opened > 1'000, "she was filmed often enough for that to mean something");
}

void slow_game() // a game in which the natives take long: Ace asks less, and the preview still works
{
    for (const bool everything : {false, true}) {
        Stage s;
        s.ray_takes = 400;
        if (everything) s.call_takes = 150;
        Player p(s);
        p.now.shot = {View::upper, 0};
        good(p.open(), p, "slow natives: it opens");
        p.run(5);
        s.most_rays = 0; s.most_calls = 0;
        p.now.shot = {View::legs, 90};
        s.world = {{{.6, -9, 0}, {.8, 9, 3}}};
        p.run(5);
        good(p.live() && s.most_rays == 1, p, fmt("slow natives: one ray a tick, %d", s.most_rays));
        const auto has = [&](const char* t) { return std::any_of(p.log.begin(), p.log.end(), [&](auto& l) { return l.find(t) != l.npos; }); };
        good(has("rays took more than") && (!everything || has("half speed")), p, "and the log says so");
        s.vehicle = true;
        p.tick(16);
        good(!s.script_cameras(), p, "getting into a car still ends it at once");
        s.vehicle = false;
        closed(s, p, "slow natives");
        treated(s, "slow natives");
    }
}

void time_spent()
{
    Stage s;
    Player p(s);
    p.keep_log = false;
    p.open();
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    double sum = 0, worst = 0;
    std::vector<double> all;
    for (int i = 0; i < 20'000; ++i) {
        s.step(16); s.begin_tick();
        p.now.ms = s.now;
        p.now.turn = i % 700 < 60 ? 2.f : 0.f;
        if (i % 500 == 0) p.now.shot = {static_cast<View>(i / 500 % 5), 0};
        QueryPerformanceCounter(&a);
        p.p->tick(p.now);
        p.p->end_of_tick(s.now);
        QueryPerformanceCounter(&b);
        const double us = static_cast<double>(b.QuadPart - a.QuadPart) * 1e6 / static_cast<double>(f.QuadPart);
        sum += us; worst = std::max(worst, us); all.push_back(us);
    }
    std::sort(all.begin(), all.end());
    std::cout << fmt("  Ace's own time and the pretend game's natives: average %.1f us, 99.9 %% below %.1f us, longest %.1f us\n", sum / 20'000, all[19'980], worst);
    expect(sum / 20'000 < 50 && all[19'980] < 1'000, "below 0.05 ms a tick on average");
    expect(p.live(), "still filming");
}
} // namespace

int main(int argc, char** argv)
{
    if (argc > 2) { g_seeds = std::max(1, std::atoi(argv[2])); g_all = true; }
    return check::run({{"opening", opening}, {"reasons", reasons}, {"taken", taken}, {"types", camera_types}, {"other-script", other_script}, {"other-script-early", other_script_early}, {"pauses", pauses}, {"lost", lost_for_good}, {"loading", loading}, {"not-called", not_called}, {"every-moment", every_moment}, {"failing", failing}, {"crashes", crashes}, {"dressing", dressing},
        {"black-first", black_first}, {"speed", nonsense_speed}, {"long-game", long_game}, {"slow", slow_game}, {"time", time_spent}}, argc > 1 ? argv[1] : "");
}
