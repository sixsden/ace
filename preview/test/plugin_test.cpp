// The real plugin file, loaded by VISE's real core, with the pretend game under it: keys, window, log, refusing, crashes, unloading.
// Each case gets its own copy of the file in its own folder: build\run\<case>. Pictures go to build\pictures.
#include "check.hpp"
#include "stage.hpp"
#include <vise.hpp>
#include <vise_natives.hpp>
#include <vise/native_registry.hpp>
#include <vise/offline_core.hpp>
#include <vise/offline_plugin.hpp>
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace stage;
using check::expect; using check::fmt;
namespace fs = std::filesystem;
namespace n = ace::live::n;
namespace {
fs::path g_asi, g_pictures, g_run;
Stage* S = nullptr;
int held_controls = 0;

// ---- a screen that can be looked at ----
int W = 1920, H = 1080;
HDC dc;
HBITMAP bitmap;
std::uint32_t* pixels;
std::string drawn;
float widest_text = 0;                 // how far to the right a text of the menu goes, in shares of the solid part
void screen_size(int w, int h)
{
    W = w; H = h;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const HBITMAP next = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    SelectObject(dc, next);
    if (bitmap) DeleteObject(bitmap);
    bitmap = next;
    pixels = static_cast<std::uint32_t*>(bits);
}
void blend(int x, int y, float r, float g, float b, float a)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    std::uint32_t& p = pixels[y * W + x];
    const auto mix = [a](std::uint32_t old, float c) { return static_cast<std::uint32_t>(std::clamp(static_cast<float>(old & 255) * (1 - a) + c * 255 * a, 0.f, 255.f)); };
    p = mix(p >> 16, r) << 16 | mix(p >> 8, g) << 8 | mix(p, b);
}
void VISE_CALL gradient(void*, float x, float y, float w, float h, float r0, float g0, float b0, float a0, float r1, float g1, float b1, float a1, std::int32_t direction)
{
    for (int j = std::max(0, int(y)); j < std::min(H, int(y + h)); ++j) for (int i = std::max(0, int(x)); i < std::min(W, int(x + w)); ++i) {
        const float t = direction == VISE_GRADIENT_HORIZONTAL ? (static_cast<float>(i) - x) / w : (static_cast<float>(j) - y) / h;
        blend(i, j, r0 + (r1 - r0) * t, g0 + (g1 - g0) * t, b0 + (b1 - b0) * t, a0 + (a1 - a0) * t);
    }
}
void VISE_CALL rect(void*, float x, float y, float w, float h, float r, float g, float b, float a, float) { gradient(nullptr, x, y, w, h, r, g, b, a, r, g, b, a, VISE_GRADIENT_HORIZONTAL); }
void VISE_CALL text(void*, float x, float y, vise_str_view_t s, float px, std::int32_t weight, float r, float g, float b, float, std::int32_t)
{
    drawn.append(s.data, s.len).push_back('\n');
    const auto f = CreateFontW(-int(px), 0, 0, 0, weight == 2 ? 700 : weight ? 600 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    const auto o = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(int(r * 255), int(g * 255), int(b * 255)));
    TextOutA(dc, int(x), int(y), s.data, int(s.len));
    SIZE size{};
    GetTextExtentPoint32A(dc, s.data, int(s.len), &size);
    const float k = std::min(static_cast<float>(W) / 1600, static_cast<float>(H) / 900), left = (static_cast<float>(W) - 1600 * k) / 2;
    widest_text = std::max(widest_text, (x + static_cast<float>(size.cx) - left) / (1040 * k));
    if (y + static_cast<float>(size.cy) > static_cast<float>(H)) expect(false, "a text runs out of the screen: " + std::string(s.data, s.len));
    SelectObject(dc, o);
    DeleteObject(f);
}
vise_draw_api_v1 table()
{
    vise_draw_api_v1 d{};
    d.size = sizeof d;
    d.viewport_width = static_cast<float>(W); d.viewport_height = static_cast<float>(H);
    d.draw_rect = rect; d.draw_rect_gradient = gradient; d.draw_text_px = text;
    return d;
}

// ---- the natives ----
vise_status_t native(void* hash, vise::core::NativeCallContext& c) noexcept
{
    Call x;
    x.hash = *static_cast<const std::uint64_t*>(hash);
    x.count = std::min(c.arg_count, 16u);
    for (std::uint32_t i = 0; i < x.count; ++i) x.args[i] = c.arg_u64(i);
    switch (x.hash) {                  // what Live asks to know who is played
    case n::kPlayerCharacter: x.returns[0] = S->loading ? 0 : S->who == ace::swap::Who::Lucia ? 0xD058819F : 0x072B3FF4; break;
    case n::kLoadingScreen: case n::kFadedOut: x.returns[0] = S->loading; break;
    case n::kFadingOut: case n::kListItem: break;
    case vise::natives::PAD::DISABLE_CONTROL_ACTION: ++held_controls; break;
    default: if (!S->call(x)) return VISE_ERR_UNAVAILABLE;
    }
    for (std::size_t i = 0; i < 4; ++i) c.set_return_u64(x.returns[i], i);
    return VISE_OK;
}
void quiet(void*, vise_log_level_t, vise_str_view_t) noexcept {}

// One start of the plugin, in its own folder
struct Game {
    Stage& s;
    fs::path folder, file;
    vise::core::NativeRegistry registry;
    std::unique_ptr<vise::offline::Core> core;
    std::unique_ptr<OfflineModule> module;
    std::unique_ptr<vise::offline::Core::Plugin> plugin;
    bool started = false, drawing = true;
    Game(Stage& stage, const std::string& name, std::initializer_list<const char*> beside = {}) : s(stage), folder(g_run / name), file(folder / "ace-previewtest.asi")
    {
        S = &s;
        std::error_code e;
        fs::remove_all(folder, e);
        fs::create_directories(folder);
        fs::copy_file(g_asi, file);
        for (const char* b : beside) std::ofstream(folder / b) << "x";
        static std::vector<std::uint64_t> all;
        if (all.empty()) {
            all = {n::kPlayerCharacter, n::kLoadingScreen, n::kFadedOut, n::kFadingOut, n::kListItem, vise::natives::PAD::DISABLE_CONTROL_ACTION};
            for (const std::uint64_t h : Stage::natives()) all.push_back(h);
        }
        for (const std::uint64_t& h : all) registry.register_native(h, native, const_cast<std::uint64_t*>(&h));
        core = std::make_unique<vise::offline::Core>(quiet, nullptr, true);
        core->set_native_registry(&registry);
        module = std::make_unique<OfflineModule>(file);
        plugin = std::make_unique<vise::offline::Core::Plugin>(*core);
        started = vise::offline::start_offline_plugin(*module, *plugin).error == vise::offline::PluginLoadError::none;
        expect(started, name + ": the plugin starts");
        focus(1);
    }
    void* hook(const char* name) { return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(file.c_str()), name)); }
    void focus(int on) { if (auto* f = reinterpret_cast<void (*)(int)>(hook("ace_test_focus"))) f(on); else expect(false, "test hook"); }
    void crash_in(int where) { if (auto* f = reinterpret_cast<void (*)(int)>(hook("ace_test_crash"))) f(where); }
    void one(int ms = 16)              // a tick. VISE tells no more than 0.25 s, however long it was
    {
        s.step(ms);
        s.begin_tick();
        if (!clock_) clock_ = reinterpret_cast<void (*)(long long)>(hook("ace_test_clock"));
        clock_(s.now);
        core->dispatch(std::clamp(ms / 1000., .001, .25));
    }
    void draw() { drawn.clear(); const auto d = table(); core->dispatch_hud(&d); }
    void run(double seconds, int ms = 16)
    {
        const auto d = table();
        for (double t = 0; t < seconds * 1000; t += ms) {
            one(ms);
            if (drawing && (skip_++ % 40 == 0)) { drawn.clear(); core->dispatch_hud(&d); } // software drawing is slow. The plugin wants one every 1.5 s of real time
        }
    }
    void press(std::uint32_t vk) { core->dispatch_key(vk, true); core->dispatch_key(vk, false); }
    bool shows(const char* what) { draw(); std::string all = drawn; std::replace(all.begin(), all.end(), '\n', ' '); return all.find(what) != all.npos; }
    bool until(const char* what, double seconds) { for (double t = 0; t < seconds; t += .2) { if (shows(what)) return true; run(.2); } return shows(what); }
    std::string log() { std::ifstream in(folder / "ace-previewtest.log", std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
    bool logged(const char* what) { return log().find(what) != std::string::npos; }
    void stop() { if (plugin) plugin->stop(); plugin.reset(); core.reset(); module.reset(); }
    ~Game() { stop(); }
    void report() { const std::string t = log(); std::cout << "    log: ..." << t.substr(t.size() > 1500 ? t.size() - 1500 : 0) << "\n    drawn: " << drawn << "\n"; }
private:
    int skip_ = 0;
    void (*clock_)(long long) = nullptr;
};
void treated(Stage& s, const std::string& what) { for (const auto& m : s.mistakes) expect(false, what + ": the game was treated wrongly: " + m); }
std::string note() { wchar_t t[128]{}; GetEnvironmentVariableW(L"ACE_PREVIEW", t, 128); std::string s; for (const wchar_t* p = t; *p; ++p) s += static_cast<char>(*p); return s; }

// What the player would see: a grey street, her outline as our camera sees it, and the plugin's window over it
void picture(Game& g, const std::string& name)
{
    std::fill(pixels, pixels + W * H, 0x6C7075u);
    if (const Camera* c = g.s.ours()) {
        const ace::preview::Aim look{c->turn.x, c->turn.z};
        const double aspect = static_cast<double>(W) / H;
        const auto dot = [&](V3 p, int size, float r, float gr, float b) {
            const auto d = ace::preview::project(p - c->at, look, c->lens, aspect);
            if (!d.ahead) return;
            for (int j = -size; j <= size; ++j) for (int i = -size; i <= size; ++i) blend(int(d.x * W) + i, int(d.y * H) + j, r, gr, b, 1);
        };
        for (int i = -40; i <= 40; ++i) for (int j = -40; j <= 40; ++j) dot(g.s.place + V3{i * .25, j * .25, 0}, 0, .55f, .55f, .5f);
        for (const V3 p : g.s.outline(View::whole)) dot(p, 3, 1, .85f, .2f);
        for (int i = 0; i < 4; ++i) dot(g.s.bone(i), 6, .2f, .9f, 1);
    }
    g.draw();
    GdiFlush();
    BITMAPINFOHEADER bi{sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    BITMAPFILEHEADER fh{0x4D42, DWORD(sizeof(fh) + sizeof bi + W * H * 4), 0, 0, DWORD(sizeof(fh) + sizeof bi)};
    std::ofstream out(g_pictures / (name + ".bmp"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(&fh), sizeof fh);
    out.write(reinterpret_cast<const char*>(&bi), sizeof bi);
    out.write(reinterpret_cast<const char*>(pixels), W * H * 4);
}
bool good(bool ok, Game& g, const std::string& what) { if (!expect(ok, what)) g.report(); return ok; }

void keys()
{
    Stage s;
    Game g(s, "keys");
    g.run(3);
    g.draw();
    expect(drawn.empty() && !held_controls && !s.calls.contains(used::kCreate), "closed: draws nothing, holds nothing, no camera");
    g.press('2'); g.press('W'); g.press('K'); g.press('K');
    g.run(.5);
    expect(g.started && !g.logged("crash"), "closed: no other key does anything");
    g.press(VK_HOME);
    g.run(.1);
    good(g.until("Showing: whole body, from the front.", 6), g, "Home: she is shown, whole and from the front");
    expect(held_controls > 0 && s.ours() && note().find("cam=") == 0, "the controls are held, our camera has the picture, the note is written");
    expect(g.shows("It only shows, it changes nothing.") && g.shows("Home"), "the window says what this is");
    g.press('B'); g.run(.1);
    good(g.logged("B: the picture is there "), g, "B writes the time");
    g.run(2);
    picture(g, "whole");
    const auto view = [&](char key, const char* line, const char* name) { g.press(static_cast<std::uint32_t>(key)); g.run(.5); good(g.until(line, 5), g, std::string(1, key) + ": " + line); g.run(2); picture(g, name); };
    view('2', "Showing: upper body, from the front.", "upper"); view('3', "Showing: legs, from the front.", "legs"); view('4', "Showing: feet, from the front.", "feet"); view('5', "Showing: face, from the front.", "face");
    view('5', "Showing: face, from behind.", "face-behind"); view('6', "Showing: left hand.", "left-hand"); view('6', "Showing: right hand.", "right-hand"); view('1', "Showing: whole body, from the front.", "whole-again");
    // turning and zooming
    const V3 at = s.ours()->at;
    g.core->dispatch_key(VK_RIGHT, true); g.run(1); g.core->dispatch_key(VK_RIGHT, false); g.run(1);
    const V3 turned = s.ours()->at;
    expect(length(turned - at) > 5, "Right: turns");
    g.run(1);
    expect(length(s.ours()->at - turned) < .1, "and stops when the key is up");
    g.core->dispatch_key(VK_PRIOR, true); g.run(1); g.core->dispatch_key(VK_PRIOR, false); g.run(1);
    expect(length(s.ours()->at - s.place) < 3.5, "PageUp: nearer");
    picture(g, "zoomed");
    g.core->dispatch_key(VK_UP, true); g.run(.5); g.core->dispatch_key(VK_UP, false); g.run(.5);
    expect(s.ours()->turn.x < -.2, "Up: from higher");
    // the switches
    expect(s.lamps.size() == 2 && g.shows("Lamps: 1600"), "two lamps, 1600");
    g.press('L'); g.run(.1); expect(s.lamps.size() == 2 && g.shows("Lamps: 600"), "L: 600"); g.press('L'); g.run(.1); expect(g.shows("Lamps: 200"), "then 200");
    g.press('L'); g.run(.1); expect(s.lamps.empty() && g.shows("Lamps: off"), "then off"); g.press('L'); g.run(.1); expect(s.lamps.size() == 2, "and on again");
    g.press('I'); g.run(.1); expect(s.idle_kept_away && g.shows("idle camera away: on"), "I: the idle camera is kept away");
    g.press('W'); g.press('C'); g.press('V'); g.run(.5);
    expect(g.shows("Look through walls: on") && g.shows("Cut off the background: on") && g.shows("calls her invisible: on") && s.ours()->near_clip > .3 && s.ours()->far_clip < 100, "W, C and V");
    g.press('W'); g.press('C'); g.press('V'); g.run(.5);
    expect(std::abs(s.ours()->near_clip - .1) < .01 && s.ours()->far_clip > 1000, "and off");
    g.press('D'); g.press('D'); g.press('F'); g.press('P'); g.run(.1);
    expect(g.shows("Slow movement: off") && g.shows("Free part: wider") && g.shows("Also in first person: on"), "D, F and P");
    g.press('1'); g.press('2'); g.press('1'); g.run(3);
    picture(g, "wider");
    // no preview: the line
    s.vehicle = true;
    g.run(.5);
    expect(!s.script_cameras() && g.shows("Get out of the vehicle to see the preview."), "in a car: the game's camera, and the line");
    picture(g, "vehicle");
    s.vehicle = false;
    good(g.until("Showing: whole body", 6), g, "out of it: it starts by itself");
    // Alt-Tab with a key held down
    g.core->dispatch_key(VK_RIGHT, true);
    g.focus(0); g.run(.1);
    expect(!s.script_cameras(), "another window in front: the camera is given back");
    g.focus(1);
    good(g.until("Showing: whole body", 6), g, "and back: it starts again");
    g.run(4);                          // the glide of the opening
    const V3 rest = s.ours()->at;
    g.run(1);
    expect(length(s.ours()->at - rest) < .1, "the key that was down then does not turn for ever");
    // nothing is drawn any more
    g.drawing = false;
    Sleep(1'600);
    g.run(.1);
    expect(!s.script_cameras(), "nothing is drawn for 1.5 s: the camera is given back");
    g.drawing = true;
    good(g.until("Showing: whole body", 6), g, "drawn again: it starts again");
    // a load
    s.load();
    g.run(.1);
    expect(!s.script_cameras() && g.shows("Waiting for the game."), "a load: over");
    good(g.until("Showing: whole body", 14), g, "after it: it starts by itself");
    g.press(VK_HOME);
    g.run(.1);
    expect(!s.script_cameras(), "Home: the camera is given back in the next tick");
    const int before = held_controls;
    g.run(3);
    std::string why;
    const bool clean = s.clean(&why);
    good(clean && note().empty(), g, "closed: nothing is left: " + why);
    g.draw();
    expect(drawn.empty() && held_controls == before, "closed: draws nothing, holds nothing");
    for (const char* line : {"==== started ====", "state look -> open", "camera 3 is on, type 019286A9", "the game shows our camera after", "she stands: legs", "from side", "camera 3 given back: a vehicle", "the game has its picture back after", "slowest", "closed. The preview's time per tick", "Cameras given back:", "switches: lamps 200, slow movement 2, free from 0.775", "lamps 1600", "is she visible: yes"})
        good(g.logged(line), g, std::string("the log has: ") + line);
    treated(s, "keys");
    expect(widest_text < 1, fmt("every text fits on the black part: %.2f", widest_text));
    std::cout << "  log " << g.log().size() / 1024 << " KB\n";
    g.stop();
    std::ifstream in(g.folder / "ace-previewtest.log");
    expect(std::none_of(fs::directory_iterator(g.folder), fs::directory_iterator(), [](auto& f) { return f.path().filename() != "ace-previewtest.log" && f.path().filename() != "ace-previewtest.asi"; }), "it writes no other file");
}

// The game stands still for 6 s, and a save is loaded in that time. VISE says that 0.25 s went by, and nobody counts the load
void pausing()
{
    Stage s;
    s.number_again = true;
    Game g(s, "pause");
    g.run(2);
    g.press(VK_HOME); g.run(.1);
    good(g.until("Showing: whole body", 6), g, "shown");
    s.load_unseen();                   // the script may have the same number again, and so may a camera of the game
    g.draw();
    g.one();
    good(g.logged("from before"), g, "after it the old camera number is not used");
    good(g.until("Showing: whole body", 14), g, "and it starts again");
    g.press(VK_HOME); g.run(3);
    expect(!s.script_cameras() && note().empty(), "closed: nothing is left");
    treated(s, "a pause");
}

void screens()
{
    for (const auto& [w, h, name] : {std::tuple{1920, 1200, "16-10"}, std::tuple{3440, 1440, "21-9"}, std::tuple{5120, 1440, "32-9"}, std::tuple{1280, 720, "small"}}) {
        screen_size(w, h);
        widest_text = 0;
        Stage s;
        s.pose = Pose::Leaning;
        Game g(s, std::string("screen-") + name);
        g.run(2);
        g.press(VK_HOME); g.run(.1);
        good(g.until("Showing: whole body", 6), g, std::string(name) + ": shown");
        g.run(3);
        picture(g, std::string("screen-") + name);
        const double k = std::min(w / 1600., h / 900.), from = ((w - 1600 * k) / 2 + 1240 * k) / w;
        for (const V3 p : s.outline(View::whole)) {
            const auto d = ace::preview::project(p - s.ours()->at, {s.ours()->turn.x, s.ours()->turn.z}, s.ours()->lens, static_cast<double>(w) / h);
            if (!(d.x >= from && d.x <= 1 && d.y >= 0 && d.y <= .8)) { expect(false, fmt("%s: a point outside the free part: %.3f %.3f", name, d.x, d.y)); break; }
        }
        expect(widest_text < 1, std::string(name) + ": the texts fit");
        g.press(VK_HOME); g.run(3);
        expect(s.clean() && note().empty(), std::string(name) + ": closed, nothing is left");
        treated(s, name);
    }
    screen_size(1920, 1080);
}

void refusing()
{
    for (const char* other : {"ace.asi", "ace-facetest.asi", "ace-savetest.asi", "ace-maketest.asi", "ace-index.asi", "vanta.asi", "VantaTrainer.asi", "Ace-Something-New.asi"}) {
        Stage s;
        Game g(s, std::string("beside-") + other, {other});
        g.run(2);
        g.press(VK_HOME);
        held_controls = 0;
        g.run(3);
        expect(g.shows("This test is off, because") && !s.all_calls && !held_controls && g.logged("refused: "), std::string("beside ") + other + ": it does nothing and says so");
        if (std::string_view(other) == "ace.asi") picture(g, "refused");
    }
    // one that comes later
    Stage s;
    Game g(s, "beside-later");
    g.run(2);
    g.press(VK_HOME); g.run(.1);
    good(g.until("Showing: whole body", 6), g, "alone: it works");
    std::ofstream(g.folder / "ace.asi") << "x";
    g.run(4);
    std::string why;
    const bool clean = s.clean(&why);
    good(clean && note().empty() && g.shows("This test is off, because ace.asi"), g, "ace.asi comes later: everything is given back, and it stops: " + why);
    const int calls = s.all_calls;
    g.run(2);
    expect(s.all_calls == calls, "and it asks the game nothing any more");
    treated(s, "beside another");
}

void crashing()
{
    { // on purpose, in the tick
        Stage s;
        Game g(s, "crash-tick");
        g.run(2);
        g.press(VK_HOME); g.run(.1);
        good(g.until("Showing: whole body", 6), g, "shown");
        g.press('K');
        g.run(.1);
        expect(s.ours() != nullptr, "K once: nothing happens");
        g.press('K');
        g.one();
        good(!s.script_cameras() && !s.cameras_left() && !s.idle_kept_away, g, "K twice, a real crash in the tick: the camera is back in the same tick");
        good(g.logged("crash on purpose") && g.logged("CRASH in the tick. The camera was given back"), g, "and the log says so");
        const int calls = s.all_calls;
        g.run(1);
        expect(s.all_calls == calls, "VISE has taken the plugin out");
        treated(s, "a crash in the tick");
    }
    { // in the tick, while a cutscene has the picture
        Stage s;
        Game g(s, "crash-scene");
        g.run(2);
        g.press(VK_HOME); g.run(.1);
        good(g.until("Showing: whole body", 6), g, "shown");
        s.cutscene = true;
        g.run(1);
        g.press('K'); g.press('K');
        g.one();
        good(g.logged("Somebody else has the picture") && s.picture() == Picture::Scene && s.script_cameras(), g, "a crash during a cutscene: it keeps the picture");
        g.run(5);
        expect(s.picture() == Picture::Scene, "and goes on keeping it");
        s.cutscene = false;
        g.run(2.5);                    // it waits 2 s for the game to take the picture itself
        std::string why;
        const bool clean = s.clean(&why);
        good(!s.script_cameras() && s.picture() == Picture::Game && clean && note().empty() && g.logged("after the crash: script cameras are switched off"), g, "the cutscene is over: the game has its picture: " + why);
        const int calls = s.all_calls;
        g.press(VK_HOME); g.press(VK_HOME);
        g.run(2);
        g.draw();
        expect(s.all_calls == calls && drawn.empty(), "and then the test does nothing any more");
        treated(s, "a crash during a cutscene");
    }
    for (const int where : {1, 2}) { // while drawing, and in a key
        const std::string what = where == 1 ? "a crash while drawing" : "a crash in a key";
        Stage s;
        Game g(s, where == 1 ? "crash-drawing" : "crash-key");
        g.run(2);
        g.press(VK_HOME); g.run(.1);
        good(g.until("Showing: whole body", 6), g, "shown");
        g.crash_in(where);
        if (where == 1) g.draw(); else g.press('1');
        g.run(.02);
        good(!s.script_cameras() && !s.cameras_left(), g, what + ": the next tick gives the camera back");
        g.run(3);
        std::string why;
        const bool clean = s.clean(&why);
        good(clean && note().empty() && g.logged("something crashed while drawing or in a key"), g, what + ": nothing is left: " + why);
        g.crash_in(0);
        g.press(VK_HOME); g.run(1); g.press(VK_HOME); g.run(3);
        expect(!s.script_cameras(), what + ": it stays off");
        treated(s, what);
    }
}

void reloading()
{
    Stage s;
    std::string left;
    {
        Game g(s, "reload-1");
        g.run(2);
        g.press(VK_HOME); g.run(.1);
        good(g.until("Showing: whole body", 6), g, "shown");
        g.press('I'); g.run(.1);
        g.stop();
        left = note();
        expect(s.script_cameras() && left.find("cam=") == 0 && left.find("idle") != left.npos, "unloaded with the camera on: natives don't answer there, but the note stays");
    }
    Game g(s, "reload-2");
    g.one();
    g.run(.05);
    good(!s.script_cameras() && !s.cameras_left(), g, "loaded again: the camera is given back at once");
    g.run(3);
    std::string why;
    const bool clean = s.clean(&why);
    good(clean && note().empty(), g, "and nothing is left: " + why);
    g.press(VK_HOME); g.run(.1);
    good(g.until("Showing: whole body", 6), g, "and it works");
    g.stop();
    // the same, but now ace.asi is there: it refuses, and still cleans up
    Game h(s, "reload-3", {"ace.asi"});
    h.run(4);
    const bool clean2 = s.clean(&why);
    good(clean2 && note().empty(), h, "loaded again beside ace.asi: it refuses, but gives the camera back first: " + why);
    treated(s, "loaded again");
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) return 2;
    g_asi = argv[1];
    g_pictures = argv[2];
    g_run = g_asi.parent_path() / "run";
    fs::create_directories(g_pictures);
    SetEnvironmentVariableW(L"ACE_PREVIEW", nullptr);
    dc = CreateCompatibleDC(nullptr);
    screen_size(1920, 1080);
    std::string only;
    if (argc > 3) for (const wchar_t* p = argv[3]; *p; ++p) only += static_cast<char>(*p);
    return check::run({{"keys", keys}, {"screens", screens}, {"pausing", pausing}, {"refusing", refusing}, {"crashing", crashing}, {"reloading", reloading}}, only);
}
