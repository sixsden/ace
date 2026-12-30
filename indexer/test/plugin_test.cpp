// The real plugin file, loaded by VISE's real core, with the pretend game under it: its own reads, keys, window, files, start and end.
#include "pretend.hpp"
#include "scan.hpp"
#include <vise.hpp>
#include <vise_natives.hpp>
#include <vise/native_registry.hpp>
#include <vise/offline_core.hpp>
#include <vise/offline_plugin.hpp>
#include <windows.h>
#include <fstream>
#include <iostream>

using namespace pretend;
namespace fs = std::filesystem;
namespace {
World* W = nullptr;
int failures = 0, others = 0;
constexpr int kWide = 1280, kHigh = 720;
HDC dc;
void* bits;
std::string drawn;

vise_status_t native(void* hash, vise::core::NativeCallContext& c) noexcept
{
    Call x;
    x.hash = *static_cast<const uint64_t*>(hash);
    x.count = std::min(c.arg_count, 16u);
    for (uint32_t i = 0; i < x.count; ++i) x.args[i] = c.arg_u64(i);
    if (!W->native(x)) return VISE_ERR_UNAVAILABLE;
    for (std::size_t i = 0; i < 4; ++i) c.set_return_u64(x.returns[i], i);
    return VISE_OK;
}
const void* __fastcall outfit_list(uint64_t model) { return reinterpret_cast<const void*>(static_cast<uintptr_t>(W->outfit_list(model))); }
COLORREF rgb(float r, float g, float b, float a) { const auto m = [a](float c) { return static_cast<int>((c * a + .35f * (1 - a)) * 255); }; return RGB(m(r), m(g), m(b)); }
void VISE_CALL rect(void*, float x, float y, float w, float h, float r, float g, float b, float a, float round)
{
    const auto br = CreateSolidBrush(rgb(r, g, b, a));
    const auto o = SelectObject(dc, br), p = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, int(x), int(y), int(x + w), int(y + h), int(round * 2), int(round * 2));
    SelectObject(dc, o); SelectObject(dc, p); DeleteObject(br);
}
void VISE_CALL text(void*, float x, float y, vise_str_view_t s, float px, int32_t weight, float r, float g, float b, float a, int32_t)
{
    drawn.append(s.data, s.len).push_back('\n');
    const auto f = CreateFontW(-int(px), 0, 0, 0, weight == 2 ? 700 : weight ? 600 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    const auto o = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, rgb(r, g, b, a));
    TextOutA(dc, int(x), int(y), s.data, int(s.len));
    SIZE size{};
    GetTextExtentPoint32A(dc, s.data, int(s.len), &size);
    if (x + static_cast<float>(size.cx) > 800.f || y + static_cast<float>(size.cy) > kHigh) { std::cout << "FAILED text runs out of the window: " << std::string(s.data, s.len) << "\n"; ++failures; }
    SelectObject(dc, o); DeleteObject(f);
}
void quiet(void*, vise_log_level_t, vise_str_view_t) noexcept {}
void expect(bool good, const std::string& what) { std::cout << (good ? "ok     " : "FAILED ") << what << "\n"; failures += !good; }
} // namespace

extern "C" __declspec(dllexport) void ace_test_data(Data* d, Limits* l) { *d = W->data(); l->gone_ms = 500; }

int wmain(int argc, wchar_t** argv)
{
    std::cout << std::unitbuf;
    if (argc != 3) return 2;
    const fs::path pictures = argv[2], plugin = argv[1], results = plugin.parent_path() / "ace-index", log_file = plugin.parent_path() / "ace-index.log";
    fs::create_directories(pictures);
    fs::remove_all(results);
    fs::remove(log_file);
    dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), kWide, -kHigh, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    SelectObject(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0));
    vise_draw_api_v1 draw{};
    draw.size = sizeof draw; draw.viewport_width = kWide; draw.viewport_height = kHigh; draw.draw_rect = rect; draw.draw_text_px = text;

    World world;
    W = &world;
    world.random(42, 90, 12);
    world.build();
    std::vector<uint64_t> hashes(std::begin(kQuestions), std::end(kQuestions));
    hashes.insert(hashes.end(), std::begin(kActions), std::end(kActions));
    vise::core::NativeRegistry registry;
    for (const uint64_t& h : hashes) registry.register_native(h, native, const_cast<uint64_t*>(&h));
    registry.register_native(vise::natives::PAD::DISABLE_CONTROL_ACTION, [](void*, vise::core::NativeCallContext&) noexcept -> vise_status_t { ++others; return VISE_OK; });

    const auto picture = [&](vise::offline::Core& core, const char* name) {
        const RECT all{0, 0, kWide, kHigh};
        const auto br = CreateSolidBrush(RGB(89, 89, 89));
        FillRect(dc, &all, br); DeleteObject(br);
        core.dispatch_hud(&draw); GdiFlush();
        BITMAPFILEHEADER fh{0x4D42, DWORD(sizeof(fh) + sizeof(BITMAPINFOHEADER) + kWide * kHigh * 4), 0, 0, DWORD(sizeof(fh) + sizeof(BITMAPINFOHEADER))};
        std::ofstream out(pictures / name, std::ios::binary);
        out.write(reinterpret_cast<const char*>(&fh), sizeof fh);
        out.write(reinterpret_cast<const char*>(&bi.bmiHeader), sizeof(BITMAPINFOHEADER));
        out.write(static_cast<const char*>(bits), kWide * kHigh * 4);
    };
    for (int start = 0; start < 2; ++start) { // the second start finds what the first one left
        OfflineModule module{plugin};
        vise::offline::Core core(quiet, nullptr, true);
        core.set_native_registry(&registry);
        vise::offline::Core::Plugin session(core);
        const auto started = vise::offline::start_offline_plugin(module, session);
        expect(started.error == vise::offline::PluginLoadError::none, "the plugin starts");
        if (started.error != vise::offline::PluginLoadError::none) return 1;
        const auto hook = reinterpret_cast<void (*)(const Tables*, void*)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(plugin.c_str()), "ace_test_game")));
        if (!hook) { expect(false, "test hook"); return 1; }
        hook(&world.tables(), reinterpret_cast<void*>(&outfit_list));
        int row = 0;
        const auto run = [&](double seconds) { for (int i = 0; i < static_cast<int>(seconds * 60); ++i) { world.step(16); world.freeze(true); core.dispatch(0.016); world.freeze(false); } };
        const auto shows = [&](const char* s) { drawn.clear(); core.dispatch_hud(&draw); std::string all = drawn; std::replace(all.begin(), all.end(), '\n', ' '); return all.find(s) != std::string::npos; };
        const auto until = [&](const char* s, double seconds) { for (double t = 0; t < seconds; t += 0.25) { if (shows(s)) return true; run(0.25); } return shows(s); };
        const auto press = [&](int target) { while (row != target) { core.dispatch_key(VK_DOWN, true); row = (row + 1) % 4; } core.dispatch_key(VK_RETURN, true); run(0.1); };
        run(1);
        drawn.clear(); core.dispatch_hud(&draw);
        expect(drawn.empty() && !world.open_requests(), "closed: draws nothing, does nothing");
        const uint64_t calls = world.calls;
        run(1);
        expect(world.calls == calls, "and asks the game nothing while it is idle");
        core.dispatch_key(VK_HOME, true); run(0.3);
        if (!start) {
            expect(shows("then choose 1") && others > 0, "Home opens the window");
            picture(core, "1-start.bmp");
            press(1); run(1);
            expect(!world.requests, "no full scan before the quick test");
            press(0);
            expect(shows("Quick test: wardrobe") || shows("Reading"), "the quick test runs");
            picture(core, "2-quick.bmp");
            expect(until("went as expected", 60), "and goes well");
            picture(core, "3-quick-done.bmp");
            press(1);
            expect(until("Time left", 60), "the scan says how long it takes");
            picture(core, "4-scan.bmp");
            core.dispatch_key(VK_HOME, true); run(0.3);
            expect(shows("Ace reads the game's clothes") && !shows("Quick test"), "closed: one line, and it goes on");
            picture(core, "5-closed.bmp");
            const int before = world.requests;
            run(2);
            expect(world.requests > before, "really");
            world.flags[n::kCutscene] = true; run(3);
            core.dispatch_key(VK_HOME, true); run(0.3);
            expect(shows("A cutscene is on. It goes on by itself."), "waits in a cutscene");
            picture(core, "6-waiting.bmp");
            world.flags[n::kCutscene] = false; run(0.5);
            press(2);
            expect(until("Stopped.", 20) && !world.open_requests(), "3 stops it, and everything was given back");
            picture(core, "7-stopped.bmp");
        } else {
            expect(shows("then choose 2"), "after a new start the quick test still counts");
            press(1);
            expect(until("Finished.", 200), "the second start brings the scan to its end");
            expect(shows("Of your 2 pieces the game showed 1") && shows("home-made pants"), "with the named pieces");
            picture(core, "8-finished.bmp");
        }
        core.dispatch_key(VK_HOME, true); run(0.2);
        session.stop();
    }
    std::string all;
    for (auto& m : world.mistakes) all += "\n        " + m;
    expect(world.mistakes.empty() && !world.open_requests() && world.requests == world.released, std::to_string(world.requests) + " requests, each given back once" + all);
    std::size_t good = 0, wrong = 0;
    std::ifstream in(results / "pieces.txt", std::ios::binary);
    for (std::string l; std::getline(in, l);) if (l[0] == 'P') { const auto at = l.find(' ', 4); const auto id = static_cast<uint32_t>(std::stoul(l.substr(4, at - 4), nullptr, 16)); (world.pieces.contains(id) && l == to_text(0, world.pieces.at(id)) + " ." ? good : wrong)++; }
    expect(good > 200 && !wrong, "read with the plugin's own guarded reads: " + std::to_string(good) + " pieces, wrong " + std::to_string(wrong));
    std::ifstream l(log_file);
    const std::string log((std::istreambuf_iterator<char>(l)), {});
    expect(log.find("NOT USABLE: this is not the game version") != std::string::npos || log.find("NOT USABLE: the game") != std::string::npos, "in a program that is not the game it says so");
    expect(log.find("QUICK ") != std::string::npos && log.find("own work: ") != std::string::npos, "the log has the quick test and the plugin's own work");
    std::cout << failures << " failures\n";
    return failures != 0;
}
