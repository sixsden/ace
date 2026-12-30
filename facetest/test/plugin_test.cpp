// The real plugin file, loaded by VISE's real core, with the pretend game under it: keys, window, log, start and end.
#include "pretend.hpp"
#include "text.hpp"
#include <vise.hpp>
#include <vise_natives.hpp>
#include <vise/native_registry.hpp>
#include <vise/offline_core.hpp>
#include <vise/offline_plugin.hpp>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace pretend;
namespace fs = std::filesystem;
namespace {
World* W = nullptr;
int failures = 0;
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
    if (!W->call(x)) return VISE_ERR_UNAVAILABLE;
    for (std::size_t i = 0; i < 4; ++i) c.set_return_u64(x.returns[i], i);
    return VISE_OK;
}
const void* __fastcall outfit_list(uint64_t model) // as the game keeps it: number at +4, rows of 0x20 bytes at +8
{
    static uint32_t rows[512 * 8];
    static struct { uint32_t a = 0, n = 0; const void* rows = nullptr; } list;
    uint32_t ids[512];
    list.n = static_cast<uint32_t>(std::max(0, W->outfits(model, ids, 512)));
    for (uint32_t i = 0; i < list.n; ++i) rows[i * 8] = ids[i];
    list.rows = rows;
    return &list;
}

const void* __fastcall look_up(uint8_t catalogue, uint32_t kit) { return catalogue ? nullptr : reinterpret_cast<const void*>(static_cast<uintptr_t>(W->definition(kit))); }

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

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3) return 2;
    const fs::path pictures = argv[2], plugin = argv[1];
    fs::create_directories(pictures);
    for (auto& f : fs::directory_iterator(plugin.parent_path())) if (f.path().filename().wstring().starts_with(L"ace-facetest-") && f.path().extension() == L".txt") fs::remove(f.path());
    fs::remove(plugin.parent_path() / "ace-facetest.log");

    dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), kWide, -kHigh, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    SelectObject(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0));
    vise_draw_api_v1 draw{};
    draw.size = sizeof draw; draw.viewport_width = kWide; draw.viewport_height = kHigh; draw.draw_rect = rect; draw.draw_text_px = text;

    World world;
    W = &world;
    world.real_pieces();
    static const uint64_t hashes[] = {n::kNewList, n::kReleaseList, n::kInsert, n::kTakeOut, n::kCopyPed, n::kAppearance, n::kRequestLoaded, n::kReleaseRequest, n::kListItem, n::kLoadList,
        n::kModelOutfit, n::kApply, n::kCopyToRecord, n::kRecordHandle, n::kGetActive, n::kSetActive, n::kGetStored, n::kStore, n::kClearStored, n::kInventoryOf, n::kGuidOfItem, n::kGetRow,
        n::kGetChild, n::kRemoveRow, n::kWardrobeAdd, n::kPlayerPed, n::kPlayerCharacter, n::kSaving, n::kAutosaveQueued, n::kSaveCount, n::kLoadingScreen, n::kFadedOut, n::kFadingOut,
        n::kCutscene, n::kSwitching, n::kMission, n::kInVehicle, n::kDead, n::kSpawn, n::kSpawnResult, n::kSpawnRelease, n::kThread, n::kExists, n::kCoords, n::kFreeze, n::kVisible,
        n::kNoCollision, n::kInvincible, n::kDeletePed, n::kDeleteLater};
    vise::core::NativeRegistry registry;
    for (const uint64_t& h : hashes) registry.register_native(h, native, const_cast<uint64_t*>(&h));
    registry.register_native(vise::natives::PAD::DISABLE_CONTROL_ACTION, [](void*, vise::core::NativeCallContext&) noexcept -> vise_status_t { return VISE_OK; });

    OfflineModule module{plugin};
    vise::offline::Core core(quiet, nullptr, true);
    core.set_native_registry(&registry);
    vise::offline::Core::Plugin session(core);
    const auto started = vise::offline::start_offline_plugin(module, session);
    expect(started.error == vise::offline::PluginLoadError::none, "the plugin starts");
    if (started.error != vise::offline::PluginLoadError::none) return 1;
    const auto hook = reinterpret_cast<void (*)(void*)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(plugin.c_str()), "ace_test_outfits")));
    if (!hook) { expect(false, "test hook"); return 1; }
    hook(reinterpret_cast<void*>(&outfit_list));
    // the plugin itself looks for the game's memory by its code. This program has no such code: it must refuse, and find nothing
    const auto memory = reinterpret_cast<void (*)(void*, void*, void*)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(plugin.c_str()), "ace_test_memory")));
    if (!memory) { expect(false, "test hook for the memory"); return 1; }
    const auto connect = [&](bool on) {
        ace::live::PlacesAt at;
        world.memory(at);
        const auto p = [](uint64_t a) { return reinterpret_cast<void*>(static_cast<uintptr_t>(a)); };
        memory(on ? p(at.table) : nullptr, on ? p(at.count) : nullptr, on ? reinterpret_cast<void*>(&look_up) : nullptr);
    };

    const auto run = [&](double seconds) { for (int i = 0; i < static_cast<int>(seconds * 30); ++i) { world.step(33); core.dispatch(0.033); } };
    const auto screen = [&] { drawn.clear(); core.dispatch_hud(&draw); return drawn; };
    const auto shows = [&](const char* s) { std::string all = screen(); std::replace(all.begin(), all.end(), '\n', ' '); return all.find(s) != std::string::npos; };
    const auto until = [&](const char* s, double seconds) { for (double t = 0; t < seconds; t += 0.5) { if (shows(s)) return true; run(0.5); } return shows(s); };
    int row = 0;
    const auto press = [&](int target) { while (row != target) { core.dispatch_key(VK_DOWN, true); row = (row + 1) % 6; } core.dispatch_key(VK_RETURN, true); run(0.1); };
    const auto picture = [&](const char* name) {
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
    const auto body_has = [&](uint32_t kit) { return std::any_of(world.body().begin(), world.body().end(), [&](Kit k) { return k.id == kit; }); };

    run(1);
    expect(screen().empty(), "closed: draws nothing");
    core.dispatch_key(VK_RETURN, true); run(0.2);
    expect(world.writes == 0, "closed: Enter does nothing");
    core.dispatch_key(VK_HOME, true); run(3);
    expect(shows("playing as Lucia") && shows("watches for 30 seconds"), "Home opens the window, the watch is running");
    press(1);
    expect(world.writes == 0 && shows("watches for 30 seconds"), "nothing can be started during the watch");
    expect(until("Finished watching", 40), "the watch ends by itself");
    picture("1-start.bmp");

    const State first = world.state(Who::Lucia);
    press(0);
    run(4); picture("2-checking.bmp");
    expect(until("Nothing was changed.", 1200), "check faces comes to an end");
    picture("3-checked.bmp");
    expect(world.writes == 0 && world.state(Who::Lucia) == first, "and has changed nothing");
    expect(world.people_there() == 0 && world.made > 0 && world.made == world.deleted, "hidden people are gone again");

    press(1);
    expect(until("Ace can't check in this game version if", 400) && !body_has(0xaec9b72f) && same(world.state(Who::Lucia), first), "another game version: a face is not stored, and she is as before");
    run(3); picture("3b-other-version.bmp");
    connect(true);
    press(4);
    expect(shows("Every stored piece is complete"), "with the memory found: reading says that the stored pieces are complete");

    press(1);
    expect(until("Now save the game", 400) && body_has(0xaec9b72f) && body_has(0xf64d90b8), "Nine1Nine dancer 5 is on");
    picture("4-on.bmp");
    world.start_save(); run(3);
    expect(shows("The game has saved") && shows("Every stored piece is complete"), "the save is noticed, and what is stored is complete");
    {   // the real guarded reads and writes of the plugin file did that
        bool whole = false;
        for (auto& d : world.last_save.defs[0]) if (d.id == 0xf64d90b8) whole = d.vers.at(0).tex_a && d.vers.at(0).tex_b && d.vers.at(0).material && d.vers.at(0).layer;
        expect(whole, "the eyes in the save have everything they took from their template");
    }
    press(3);
    expect(until("Now save the game", 400) && !body_has(0xaec9b72f), "undo");
    world.start_save(); run(3);
    expect(ace::live::record_slots().size() == 31 && same_set(world.state(Who::Lucia).find(kBaseLook)->kits, first.find(kBaseLook)->kits) && world.state(Who::Lucia).places == first.places, "everything is as before");
    press(2);
    expect(until("Now save the game", 400) && body_has(0xa21ba642) && body_has(0x39c2df7a), "strip club dancer 10 is on");
    world.start_save(); run(3);
    {   // her eyes have nothing of their own: the shape is in the template, the textures in the template's template
        pretend::Def eyes;
        for (auto& d : world.last_save.defs[0]) if (d.id == 0x39c2df7a) eyes = d;
        const auto* v = eyes.find(pretend::kBase);
        expect(v && v->shape == 0x8c39c6c927b0ac12 && v->tex_a == 0x429453b7a2eb9980 && v->tex_b == 0x010a3a958f93af6e && v->material == 0x47118317ed833067 && v->layer == 0xc31870ed, "her eyes in the save are what Save Garage writes");
    }
    press(3);
    expect(until("Now save the game", 400) && !body_has(0xa21ba642), "undo again");
    world.start_save(); run(3);
    press(4);
    expect(shows("Everything is in the log"), "read the look");
    picture("5-read.bmp");

    world.who = Who::Jason; run(2); press(2);
    expect(shows("only fits Lucia"), "Jason: says that she only fits Lucia");
    world.who = Who::Lucia; run(2);

    // the game stops answering in the middle of the write
    world.watch = [&](uint64_t h) { if (h == n::kCopyToRecord) world.break_native(n::kGetActive, Bad::Silent); };
    press(2);
    expect(until("DON'T SAVE", 400), "broken: a large Don't save");
    picture("6-broken.bmp");
    core.dispatch_key(VK_HOME, true); run(60);
    expect(shows("DON'T SAVE") && !shows("face test"), "it stays, also with the window closed");
    world.watch = nullptr; world.mend();
    world.load(world.last_save, false); run(60); // it loads twice, and the watch starts again
    expect(screen().empty(), "after loading the last save it is gone");
    for (auto& m : world.mistakes) expect(false, "the game was treated wrongly: " + m);
    session.stop();

    std::ifstream in(plugin.parent_path() / "ace-facetest.log");
    const std::string log((std::istreambuf_iterator<char>(in)), {});
    expect(log.find("RESULT s_f_y_aa_dancernine1nine_00_face5 LOADS head with") != std::string::npos && log.find("RESULT s_f_x_pg_stripclubdancers_00_face10") != std::string::npos, "the log has the results");
    expect(log.find("filled in") != std::string::npos && log.find("a save is starting") != std::string::npos && log.find("material") != std::string::npos, "and the values of the stored pieces");
    expect(log.find("second 29, Lucia") != std::string::npos && log.find("BROKEN") != std::string::npos, "and the watch, and what broke");
    std::cout << failures << " failures, log " << log.size() / 1024 << " KB\n";
    return failures != 0;
}
