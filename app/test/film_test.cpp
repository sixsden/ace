// The real menu with the live picture in it, in VISE's own core, with the pretend game of preview/ under it: a street, walls, a car, cutscenes.
// Real actions under the picture are in chain_test (parts film and crash). The pretend game has its own clock, so nothing waits for real seconds.
//   film_test <folder with ace-real.asi and its files> <folder for its copies> [part]
#define wmain unused_main
#include "plugin_test.cpp" // preview/test: the table of natives, the note, treated()
#undef wmain
#include "soft_draw.hpp"
#include <objbase.h>

namespace {
SoftDraw soft;
struct Ace {
    Stage& s;
    fs::path folder;
    vise::core::NativeRegistry registry;
    std::unique_ptr<vise::offline::Core> core;
    std::unique_ptr<OfflineModule> module;
    std::unique_ptr<vise::offline::Core::Plugin> plugin;
    void (*clock)(long long) = nullptr;
    int shown = 0;
    Ace(Stage& stage, const std::string& name, const char* ini = nullptr) : s(stage), folder(g_run / name)
    {
        S = &s;
        std::error_code e;
        fs::remove_all(folder, e);
        fs::create_directories(folder);
        for (const char* f : {"ace-real.asi", "ace-items.bin", "ace-hash.bin", "ace-patterns.bin", "ace.ini"}) fs::copy_file(g_asi / f, folder / f);
        if (ini) std::ofstream(folder / "ace.ini") << ini;
        static const std::vector<std::uint64_t> all = [] { std::vector<std::uint64_t> a{n::kPlayerCharacter, n::kLoadingScreen, n::kFadedOut, n::kFadingOut, n::kListItem, vise::natives::PAD::DISABLE_CONTROL_ACTION}; for (auto h : Stage::natives()) a.push_back(h); return a; }();
        for (const auto& h : all) registry.register_native(h, native, const_cast<std::uint64_t*>(&h));
        core = std::make_unique<vise::offline::Core>(quiet, nullptr, true);
        core->set_native_registry(&registry);
        module = std::make_unique<OfflineModule>(folder / "ace-real.asi");
        plugin = std::make_unique<vise::offline::Core::Plugin>(*core);
        expect(vise::offline::start_offline_plugin(*module, *plugin).error == vise::offline::PluginLoadError::none, name + ": Ace starts");
        clock = reinterpret_cast<void (*)(long long)>(hook("ace_test_clock"));
        expect(clock, "the hook for the clock");
        reinterpret_cast<void (*)(int)>(hook("ace_test_focus"))(1);
        for (int i = 0; i < 500 && log().find("nobody is played") == std::string::npos && log().find("game build") == std::string::npos; ++i) Sleep(10); // the lists are read on a thread
        Sleep(100);
    }
    ~Ace() { if (plugin) plugin->stop(); SetEnvironmentVariableW(L"ACE_PREVIEW", nullptr); }
    void* hook(const char* f) { return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW((folder / "ace-real.asi").c_str()), f)); }
    void mouse(UINT m, int dx, int dy, int wheel = 0) { reinterpret_cast<int (*)(std::uint32_t, int, int, int)>(hook("ace_test_mouse"))(m, dx, dy, wheel); }
    void frame() { soft.begin(); core->dispatch_hud(&soft.table); soft.end(); drawn = soft.all_text(); std::replace(drawn.begin(), drawn.end(), '\n', ' '); }
    void one(bool draw) { s.step(16); s.begin_tick(); clock(s.now); core->dispatch(.016); if (draw) frame(); }
    void run(double seconds) { for (double t = 0; t < seconds; t += .016) { one(shown % 4 == 0); if (shown++ % 16 == 0) Sleep(1); } }
    template <class F> bool until(F f, double seconds) { for (double t = 0; t < seconds; t += .1) { if (f()) return true; run(.1); } return f(); }
    void press(std::uint32_t vk) { core->dispatch_key(vk, true); core->dispatch_key(vk, false); frame(); Sleep(30); } // the thread of the mouse hook has to notice
    void click_text(const std::string& what) // the first text like that: the tabs come first
    {
        frame();
        const auto t = std::find_if(soft.texts.begin(), soft.texts.end(), [&](const auto& x) { return x.s == what; });
        if (!expect(t != soft.texts.end(), "there is \"" + what + "\"")) return;
        click(static_cast<int>(t->x + t->w * .5f), static_cast<int>(t->y + t->h * .5f));
    }
    void click(int x, int y)
    {
        mouse(WM_MOUSEMOVE, -20000, -20000); run(.1); mouse(WM_MOUSEMOVE, x, y); run(.1);
        mouse(WM_LBUTTONDOWN, 0, 0); run(.05); mouse(WM_LBUTTONUP, 0, 0); run(.1);
    }
    void over_her() { mouse(WM_MOUSEMOVE, 20000, -20000); run(.1); mouse(WM_MOUSEMOVE, -250, 400); run(.1); }
    bool filmed(double seconds = 9) { return until([&] { return s.ours() && s.lamps.size() == 2; }, seconds); }
    bool shows(const char* what) { frame(); return drawn.find(what) != std::string::npos; }
    void shot(const char* name) { for (int i = 0; i < 30; ++i) frame(), Sleep(8); soft.paint = true; frame(); (void)soft.save(g_run / name); soft.paint = false; }
    std::string log() { std::ifstream in(folder / "ace.log", std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
};
double side(Stage& s) { const Camera& c = *s.ours(); return std::remainder(std::atan2(c.at.y - s.place.y, c.at.x - s.place.x) / .017453292519943 - s.heading, 360); }
double free_from() { const double k = std::min(soft.w / 1600., soft.h / 900.); return ((soft.w - 1600 * k) / 2 + 1140 * k) / soft.w; } // app/src/painter.hpp, room::free
void in_the_free_part(Stage& s, const std::string& what)
{
    if (!s.ours()) return void(expect(false, what + ": no camera"));
    double left = 9, right = -9, top = 9, bottom = -9;
    for (const V3 p : s.outline(View::whole)) {
        const auto d = ace::preview::project(p - s.ours()->at, {s.ours()->turn.x, s.ours()->turn.z}, s.ours()->lens, static_cast<double>(soft.w) / soft.h);
        left = std::min(left, d.x), right = std::max(right, d.x), top = std::min(top, d.y), bottom = std::max(bottom, d.y);
    }
    expect(left >= free_from() && right <= 1 && top >= 0 && bottom <= .8, fmt("%s: all of her is beside the menu: %.3f to %.3f from %.3f on, %.3f to %.3f", what.c_str(), left, right, free_from(), top, bottom));
}
void clean(Ace& a, const std::string& what)
{
    std::string why;
    const bool good = a.s.clean(&why);
    expect(good && note().empty(), what + ": nothing is left: " + why + note());
    treated(a.s, what);
}

void whole()
{
    Stage s;
    Ace a(s, "whole");
    a.run(1);
    expect(!s.calls.contains(used::kCreate), "closed: no camera");
    a.press(VK_HOME);
    if (!expect(a.filmed(), "Home: she is filmed")) return void(std::cout << a.log());
    a.run(5);
    in_the_free_part(s, "whole");
    expect(a.shows("to turn. Scroll to zoom."), "the hint is there");
    a.shot("filmed.png");
    const double before = side(s);
    a.mouse(WM_MOUSEMOVE, 700, 0); a.run(.2); a.mouse(WM_LBUTTONDOWN, 0, 0); a.run(.2);
    for (int i = 0; i < 10; ++i) { a.mouse(WM_MOUSEMOVE, -20, 0); a.run(.064); }
    a.mouse(WM_LBUTTONUP, 0, 0); a.run(1);
    expect(std::abs(std::remainder(side(s) - before - 44, 360)) < 8, fmt("a drag turns the camera round her: from %.0f to %.0f", before, side(s)));
    const double turned = side(s);
    a.mouse(WM_MOUSEMOVE, 100, 0); a.run(.5);
    expect(std::abs(std::remainder(side(s) - turned, 360)) < 1, "the button is up: she isn't turned any more");
    const double far_off = length(s.ours()->at - s.place);
    a.mouse(WM_MOUSEWHEEL, 0, 0, 360); a.run(1);
    expect(length(s.ours()->at - s.place) < far_off * .8, "the wheel goes nearer");
    // the same over the menu: that is the menu's
    a.mouse(WM_MOUSEMOVE, -700, -405); a.run(.5); // on the title, where nothing can be pressed
    const V3 at = s.ours()->at;
    a.mouse(WM_MOUSEWHEEL, 0, 0, -360); a.mouse(WM_LBUTTONDOWN, 0, 0); a.run(.1); a.mouse(WM_MOUSEMOVE, 600, 0); a.run(.2); a.mouse(WM_LBUTTONUP, 0, 0); a.run(.5);
    expect(length(s.ours()->at - at) < .2, fmt("a drag or the wheel that begins over the menu leaves her alone: %.3f m", length(s.ours()->at - at)));
    s.vehicle = true; a.run(.3);
    expect(!s.script_cameras() && a.shows("Get out of the vehicle to see the preview.") && !a.shows("Scroll to zoom"), "in a car: the game's camera, and the line in the menu");
    a.shot("line.png");
    s.vehicle = false;
    expect(a.until([&] { return s.ours() != nullptr; }, 4), "out of it: she is back"); a.run(2);
    s.load(); a.run(.1);
    expect(!s.script_cameras(), "a load: over"); expect(a.until([&] { return s.ours() != nullptr; }, 14), "after it she is back"); a.run(2);
    a.press(VK_HOME); a.one(false);
    expect(!s.script_cameras(), "closed: the game has its camera back in the next tick");
    a.run(3); clean(a, "closed");
    a.press(VK_HOME);
    expect(a.filmed(), "opened again: she is filmed"); a.run(2);
    a.press(VK_ESCAPE); a.one(false);
    expect(!s.script_cameras(), "Escape: the same"); a.run(3);
    clean(a, "whole");
}
// Turned and zoomed by hand: that stays for more of the same, and another page or another kind of piece begins with its own view
void by_hand()
{
    Stage s;
    Ace a(s, "by-hand");
    a.run(1); a.press(VK_HOME);
    if (!expect(a.filmed(), "Home: she is filmed")) return void(std::cout << a.log());
    a.run(3);
    const auto far_off = [&] { double d = s.ours() ? 99 : 0; for (int b = 0; b < 4 && s.ours(); ++b) d = std::min(d, length(s.ours()->at - s.bone(b))); return d; }; // from the nearest part of her
    const auto by_hand = [&](int notches) {
        a.over_her();
        a.mouse(WM_LBUTTONDOWN, 0, 0); a.run(.2);
        for (int i = 0; i < 20; ++i) { a.mouse(WM_MOUSEMOVE, -20, 0); a.run(.064); }
        a.mouse(WM_LBUTTONUP, 0, 0); a.run(.3); a.over_her();
        a.mouse(WM_MOUSEWHEEL, 0, 0, 120 * notches); a.run(1.5);
    };
    const auto look_for = [&](const char* word) { for (const char* c = word; *c; ++c) a.press(static_cast<std::uint32_t>(*c)); a.run(2); a.click(200, 600); a.run(5); };
    a.click_text("Hair"); a.run(1); a.click(200, 640); a.run(5);
    const double hair_side = side(s), hair_far = far_off();
    expect(std::abs(hair_side) < 35, fmt("the Hair page films her from the front: %.0f, %.2f m", hair_side, hair_far));
    by_hand(4);
    const double own_side = side(s), own_far = far_off();
    expect(std::abs(std::remainder(own_side - hair_side, 360)) > 40 && own_far < hair_far * .9, fmt("by hand: from %.0f to %.0f, %.2f m to %.2f m", hair_side, own_side, hair_far, own_far));
    a.press(VK_RIGHT); a.run(4);
    expect(std::abs(std::remainder(side(s) - own_side, 360)) < 12 && std::abs(far_off() - own_far) < own_far * .1, fmt("more hair: his own view stays: %.0f, %.2f m", side(s), far_off()));
    a.click_text("Clothing"); a.run(1); a.click(200, 640); a.run(6);
    const double clothes_side = side(s), clothes_far = far_off();
    expect(std::abs(clothes_side) < 35, fmt("another page: from the front again: %.0f, %.2f m", clothes_side, clothes_far));
    const auto away = [&] { a.click(400, 424); for (int i = 0; i < 12; ++i) a.press(VK_BACK); };
    // two kinds that are filmed from the same place: only the page or the kind can tell the camera that it is about something else
    look_for("BEANIE");
    const double hat_far = far_off();
    expect(std::abs(side(s)) < 35 && hat_far < 1.7, fmt("a hat: her face from the front: %.0f, %.2f m", side(s), hat_far));
    by_hand(4);
    expect(std::abs(side(s)) > 40 && far_off() < hat_far * .9, fmt("by hand: %.0f, %.2f m", side(s), far_off()));
    away(); look_for("SUNGLASSES");
    expect(a.shows("lasses") && std::abs(side(s)) < 35 && std::abs(far_off() - hat_far) < hat_far * .1, fmt("glasses after a hat: from the front and at the normal distance again: %.0f, %.2f m", side(s), far_off()));
    away(); look_for("SHOES");
    const double shoes_far = far_off();
    expect(a.log().find("feet from side") != std::string::npos, fmt("another kind: the shoes are filmed: %.0f, %.2f m", side(s), shoes_far));
    by_hand(4);
    const double shoes_own = far_off();
    a.press(VK_RIGHT); a.run(4);
    expect(shoes_own < shoes_far * .9 && std::abs(far_off() - shoes_own) < shoes_own * .1, fmt("more shoes: his own distance stays: %.2f m, then %.2f m, then %.2f m", shoes_far, shoes_own, far_off()));
    away();
    a.click_text("Hair"); a.run(1); a.click(200, 640); a.run(6);
    expect(std::abs(side(s)) < 35 && std::abs(far_off() - hair_far) < hair_far * .15, fmt("back to Hair: the same view as at first: %.0f, %.2f m", side(s), far_off()));
    a.press(VK_HOME); a.run(3); clean(a, "by hand");
}
// The page Colors: a skin tone is looked at on the whole body, eyes on the face
void colors()
{
    Stage s;
    Ace a(s, "colors");
    a.run(1); a.press(VK_HOME);
    if (!expect(a.filmed(), "Home: she is filmed")) return void(std::cout << a.log());
    a.run(3);
    const auto far_off = [&] { return s.ours() ? length(s.ours()->at - s.place) : 0; };
    const double whole_body = far_off();
    a.click_text("Body"); a.run(1); a.click_text("Colors"); a.run(4);
    expect(std::abs(far_off() - whole_body) < .3 && a.shows("Skin tone"), fmt("Colors begins with the whole body: %.2f m, %.2f m", whole_body, far_off()));
    a.click(216, 827); a.run(6); // the third pair of eyes
    expect(a.shows("Cocoa") && far_off() < whole_body * .6 && a.log().find("face from side") != std::string::npos, fmt("eyes: her face: %.2f m", far_off()));
    a.shot("colors-eyes.png");
    a.click(178, 560); a.run(6);
    expect(a.shows("Skin tone 13") && std::abs(far_off() - whole_body) < .3, fmt("a skin tone: the whole body again: %.2f m", far_off()));
    a.shot("colors-tone.png");
    a.press(VK_HOME); a.run(3); clean(a, "colors");
}
// The free part on other screens
void sizes()
{
    for (const auto& [w, h, name] : {std::tuple{1280, 720, "small"}, {1920, 1200, "16-10"}, {3440, 1440, "21-9"}, {5120, 1440, "32-9"}}) {
        soft.size(w, h);
        Stage s;
        Ace a(s, std::string("screen-") + name);
        a.run(1); a.press(VK_HOME);
        expect(a.filmed(), std::string(name) + ": filmed"); a.run(5);
        in_the_free_part(s, name);
        a.shot((std::string("screen-") + name + ".png").c_str());
        a.press(VK_HOME); a.run(3); clean(a, name);
    }
    soft.size(1920, 1080);
}
void crash(Ace& a, int where) { reinterpret_cast<void (*)(int)>(a.hook("ace_test_crash"))(where); }
constexpr DWORD kBoom = 0xE0000ACE;
void crashes()
{
    for (const bool scene : {false, true}) {
        const std::string what = scene ? "a crash of Ace during a cutscene" : "a crash of Ace";
        Stage s;
        Ace a(s, scene ? "crash-scene" : "crash");
        a.run(1); a.press(VK_HOME); expect(a.filmed(), what + ": filmed"); a.run(1);
        if (scene) { s.cutscene = true; a.run(.5); }
        bool boom = false;
        s.watch = [&](std::uint64_t h) { if (!boom && (h == used::kThread || h == used::kCutscene)) { boom = true; RaiseException(kBoom, 0, 0, nullptr); } };
        a.one(false);
        expect(boom, what + ": it happened");
        if (!scene) expect(!s.script_cameras(), what + ": the camera is back in the same tick");
        else { expect(s.picture() == Picture::Scene, what + ": the cutscene keeps the picture"); a.run(1); s.cutscene = false; a.run(3); }
        a.run(1);
        expect(a.shows("DON'T SAVE. Ace has stopped working."), what + ": a plain line says so"); // this pretend game never finishes loading outfits: Ace had asked to wait before saving
        std::string why;
        const bool good = s.clean(&why);
        expect(good, what + ": nothing is left: " + why); treated(s, what);
    }
}
void crash_while_drawing()
{
    for (const int how : {0, 1, 2, 4}) { // the table is broken; in the menu; in a key; with a lock in the hand
        const std::string what = fmt("a crash outside the tick, kind %d", how);
        Stage s;
        Ace a(s, fmt("crash-drawing-%d", how));
        a.run(1); a.press(VK_HOME); expect(a.filmed(), what + ": filmed"); a.run(1);
        if (how == 0) { const auto rect = std::exchange(soft.table.draw_rect, nullptr); a.frame(); soft.table.draw_rect = rect; }
        else { crash(a, how); if (how == 2) a.core->dispatch_key(VK_DOWN, true); else a.frame(); }
        expect(s.script_cameras(), what + ": no native answers there");
        a.one(false);
        expect(!s.script_cameras(), what + ": the next tick gives the camera back");
        expect(a.shows("Ace has stopped working.") && a.shows("Press Home to hide this."), what + ": a plain line says so");
        a.run(3);
        const int held = held_controls;
        a.press(VK_HOME); a.run(1);
        expect(drawn.empty() && held == held_controls && !s.script_cameras(), what + ": Home takes the line away, and Ace stays off");
        clean(a, what);
    }
}
void off()
{
    Stage s;
    Ace a(s, "off", "preview = off\n");
    a.run(.5); a.press(VK_HOME); a.run(6);
    expect(!s.calls.contains(used::kCreate) && !s.script_cameras() && s.lamps.empty(), "preview = off: no camera and no lamps");
    expect(a.shows("Copy outfit code") && !a.shows("Scroll to zoom") && !a.shows("preview") && !a.shows("camera"), "and the menu doesn't talk about it");
    a.press(VK_HOME); a.run(1); clean(a, "off");
}
// An earlier Ace left its camera on: it is given back, also with preview = off
void left_over()
{
    for (const char* ini : {"preview = on\n", "preview = off\n"}) {
        Stage s;
        SetEnvironmentVariableW(L"ACE_PREVIEW", nullptr);
        std::string left;
        {
            Ace a(s, "left-first");
            a.run(1); a.press(VK_HOME); expect(a.filmed(), "filmed"); a.run(1);
            left = note();
        } // taken out while the menu was open: no native answers any more
        expect(s.script_cameras() && !left.empty(), "Ace is gone, its camera is still on");
        SetEnvironmentVariableW(L"ACE_PREVIEW", std::wstring(left.begin(), left.end()).c_str());
        Ace a(s, "left-second", ini);
        a.run(4);
        clean(a, std::string("the next Ace gives it back, ") + ini);
    }
}
std::string thin(const wchar_t* w) { std::string s; for (; *w; ++w) s += static_cast<char>(*w); return s; }
} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) return std::puts("film_test <folder with ace-real.asi and its files> <folder for its copies> [part]"), 2;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
    g_asi = argv[1], g_run = fs::absolute(argv[2]), g_pictures = g_run;
    fs::create_directories(g_run);
    dc = CreateCompatibleDC(nullptr); // plugin_test's own drawing, which is not used here
    soft.size(1920, 1080);
    SetEnvironmentVariableW(L"ACE_PREVIEW", nullptr);
    return check::run({{"whole", whole}, {"by-hand", by_hand}, {"colors", colors}, {"sizes", sizes}, {"crashes", crashes}, {"crash-drawing", crash_while_drawing}, {"off", off}, {"left-over", left_over}}, argc > 3 ? thin(argv[3]) : std::string());
}
