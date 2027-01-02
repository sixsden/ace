// The whole chain: the real plugin file, loaded by VISE's real offline Core, driven by mouse and keyboard, with the pretend
// game of the face test behind the natives. Enter on a card really changes the pretend character, and a pretend save keeps it.
// It proves that Ace's parts fit together. It proves nothing about the real game.
#include "harness.hpp"
#include "../src/log.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#define private public // only to fill the pretend game's storage places
#include "pretend.hpp"
#undef private
#include "ace/actions/session.hpp"
#include "ace/share/share.hpp"
#include "../../share/test/npc_codes.hpp"
#include "body.hpp"
#include "stage.hpp" // the pretend game for the camera, from preview/

namespace fs = std::filesystem;
using namespace pretend;
namespace {
World* W = nullptr;
stage::Stage* C = nullptr;      // the same game's cameras, bones and walls
int64_t gives_back_until = 0;   // a load began while she was filmed: until then the camera may be given back
SoftDraw soft;
fs::path bin, shots, work;      // work: where each part gets its own copy of the plugin
// The live picture: `on` films in every part as the player would see it. `off` is preview = off in ace.ini. `blind` is a game that knows no
// cameras and changes its script thread all the time: the picture gives up, and says so in one line
enum class Film { on, off, blind } film = Film::on;
ace::hash::Table table;
ace::items::Index items_index;

double game_ms = 0;             // what the pretend game itself took: not Ace's time
std::vector<float> own_ms;      // Ace's own time in every script tick
double now_ms() // of this thread's work only: waiting for other programs on a busy PC does not count
{
    const auto read = [] { ULONG64 c = 0; QueryThreadCycleTime(GetCurrentThread(), &c); return static_cast<double>(c); };
    static const double a_ms = [&] { // cycles in a millisecond, the best of some tries
        double most = 0;
        for (int i = 0; i < 20; ++i) {
            const auto t = std::chrono::steady_clock::now();
            const double c = read();
            while (std::chrono::steady_clock::now() - t < std::chrono::milliseconds(2)) {}
            most = std::max(most, (read() - c) / 2);
        }
        return most;
    }();
    return read() / a_ms;
}
struct Theirs { double began = now_ms(); ~Theirs() { game_ms += now_ms() - began; } };

vise_status_t native(void* hash, vise::core::NativeCallContext& c) noexcept
{
    const Theirs t;
    Call x;
    x.hash = *static_cast<const uint64_t*>(hash);
    x.count = std::min(c.arg_count, 16u);
    for (uint32_t i = 0; i < x.count; ++i) x.args[i] = c.arg_u64(i);
    static const std::set<uint64_t> cameras = [] {
        std::set<uint64_t> all;
        for (uint64_t h : stage::Stage::natives()) all.insert(h);
        for (uint64_t h : {n::kPlayerPed, n::kCoords, n::kThread, n::kCutscene, n::kSwitching, n::kMission, n::kInVehicle, n::kDead}) all.erase(h); // both know these: the stricter one answers
        return all;
    }();
    // World wants nothing asked while the game loads. The camera is the one exception: to give it back Ace has to know whether its own script runs and
    // whether a cutscene has the picture. Two harmless questions, only when she was filmed as the load began, and only in its first half second.
    if (C && W->loading && W->now < gives_back_until && (x.hash == n::kThread || x.hash == n::kCutscene)) return C->call(x) ? VISE_OK : VISE_ERR_UNAVAILABLE;
    if (cameras.contains(x.hash) || (C && x.hash == n::kCoords && Handle{x.args[0], x.args[1]} == C->ped) ? !C || !C->call(x) : !W->call(x)) return VISE_ERR_UNAVAILABLE;
    for (std::size_t i = 0; i < 4; ++i) c.set_return_u64(x.returns[i], i);
    return VISE_OK;
}
const void* __fastcall outfit_list(uint64_t model) // as the game keeps it: number at +4, rows of 0x20 bytes at +8
{
    const Theirs t;
    static uint32_t rows[512 * 8];
    static struct { uint32_t a = 0, n = 0; const void* rows = nullptr; } list;
    uint32_t ids[512];
    list.n = static_cast<uint32_t>(std::max(0, W->outfits(model, ids, 512)));
    for (uint32_t i = 0; i < list.n; ++i) rows[i * 8] = ids[i];
    list.rows = rows;
    return &list;
}
const void* __fastcall look_up(uint8_t catalogue, uint32_t kit) { const Theirs t; return catalogue ? nullptr : reinterpret_cast<const void*>(static_cast<uintptr_t>(W->definition(kit))); }

void natives(vise::core::NativeRegistry& r)
{
    static const uint64_t hashes[] = {n::kNewList, n::kReleaseList, n::kInsert, n::kTakeOut, n::kCopyPed, n::kAppearance, n::kRequestLoaded, n::kReleaseRequest, n::kListItem, n::kLoadList,
        n::kModelOutfit, n::kApply, n::kCopyToRecord, n::kRecordHandle, n::kGetActive, n::kSetActive, n::kGetStored, n::kStore, n::kClearStored, n::kInventoryOf, n::kGuidOfItem, n::kGetRow,
        n::kGetChild, n::kRemoveRow, n::kWardrobeAdd, n::kPlayerPed, n::kPlayerCharacter, n::kSaving, n::kAutosaveQueued, n::kSaveCount, n::kLoadingScreen, n::kFadedOut, n::kFadingOut,
        n::kCutscene, n::kSwitching, n::kMission, n::kInVehicle, n::kDead, n::kSpawn, n::kSpawnResult, n::kSpawnRelease, n::kThread, n::kExists, n::kCoords, n::kFreeze, n::kVisible,
        n::kNoCollision, n::kInvincible, n::kDeletePed, n::kDeleteLater};
    for (const uint64_t& h : hashes) r.register_native(h, native, const_cast<uint64_t*>(&h));
    if (!C) return;
    static const std::vector<uint64_t> cameras = [] { auto all = stage::Stage::natives(); std::erase_if(all, [](uint64_t h) { return std::find(std::begin(hashes), std::end(hashes), h) != std::end(hashes); }); return all; }();
    for (const uint64_t& h : cameras) r.register_native(h, native, const_cast<uint64_t*>(&h));
}

bool has(const KitList& l, uint32_t k) { return std::any_of(l.begin(), l.end(), [&](Kit x) { return x.id == k; }); }
bool alike(const State& a, const State& b) // the order inside a list may differ
{
    return a.places == b.places && a.active == b.active && a.last == b.last && std::all_of(a.records.begin(), a.records.end(), [&](const Record& r) { const Record* o = b.find(r.slot); return o && same_set(o->kits, r.kits); });
}
bool saved_with(const Saved& s, Who w, uint32_t kit) { for (auto& [slot, l] : s.records[static_cast<int>(w)]) if (has(l, kit)) return true; return false; }
std::string hex(uint32_t id) { char t[16]; std::snprintf(t, sizeof t, "0x%08x", id); return t; }

// extras: clothes beside shoes that need a storage place (watches). Before these were hats, but those the game keeps itself: caps
struct Clothes { std::vector<uint32_t> extras, shoes, hair, ink, caps; } clothes[2];
void find_pieces() // some that a person of the pretend game brings and that need a place
{
    for (Who w : {Who::Lucia, Who::Jason}) {
        World g;
        ace::actions::Session s(g, table, &items_index, {.folder = work / "pick", .disk_thread = false});
        const uint8_t bit = w == Who::Lucia ? ace::items::kLucia : ace::items::kJason;
        Clothes& c = clothes[static_cast<int>(w)];
        for (uint32_t i = 0; i < items_index.size(); ++i) {
            const auto it = items_index.at(i);
            if ((it.who && !(it.who & bit)) || table.is_child(it.id) || is_own(w, it.id) || g.known(it.id) || it.access > ace::items::Access::can_ask) continue; // not what only somebody with a child's piece wears
            const auto from = people_with_kit(w, it.id);
            if (std::none_of(from.begin(), from.end(), [](auto* p) { return p->model_key != 0; })) continue;
            const auto p = s.pick(w, it.id);
            if (p.ok() && !p.ask_game && ace::hash::worn_place(&items_index, table, it.id) == 0 && it.label != ace::items::Label::cannot && c.caps.size() < 3) c.caps.push_back(it.id);
            if (!p.ok() || ace::hash::place_need(&items_index, table, w, it.id) != ace::hash::Need::Yes || it.label == ace::items::Label::cannot) continue;
            const auto slot = table.slot_name(p.entry.slot);
            auto* l = p.entry.part == ace::hash::Part::Piece && it.kind_name == "Watches" && p.entry.slot ? &c.extras : p.entry.part == ace::hash::Part::Piece && slot == "Shoes" ? &c.shoes : p.entry.part == ace::hash::Part::Hair ? &c.hair
                    : (p.entry.part == ace::hash::Part::Overlay || p.entry.part == ace::hash::Part::Tattoo) && it.tab == ace::items::Tab::tattoos ? &c.ink : nullptr;
            if (l && it.label == ace::items::Label::uses_place) l->insert(l->begin(), it.id); // first the ones with a tested label
            else if (l && l->size() < 6) l->push_back(it.id);
        }
        std::printf("     %s: %zu watches, %zu shoes, %zu hair, %zu tattoos, %zu hats\n", w == Who::Lucia ? "Lucia" : "Jason", c.extras.size(), c.shoes.size(), c.hair.size(), c.ink.size(), c.caps.size());
    }
}

struct Game {
    World g;
    std::unique_ptr<stage::Stage> cam; // null: this game knows no cameras
    std::function<void()> watch_tick;  // after every tick
    void (*clock)(long long) = nullptr;
    fs::path folder;
    std::unique_ptr<Session> s;
    State first;
    double tick_from = 0, theirs = 0;

    Game(const char* name, Who who, const std::function<void(World&)>& set = {}, const char* ini = nullptr, const wchar_t* beside = nullptr) : folder(work / name)
    {
        fs::remove_all(folder);
        fs::create_directories(folder);
        fs::copy_file(bin / "ace-real.asi", folder / "ace-real.asi");
        for (const char* f : {"ace-items.bin", "ace-hash.bin", "ace-patterns.bin", "ace.ini"}) fs::copy_file(bin / f, folder / f);
        if (ini) std::ofstream(folder / "ace.ini") << ini;
        if (film == Film::off) std::ofstream(folder / "ace.ini", std::ios::app) << "\npreview = off\n";
        if (film != Film::blind) { // off too: that no camera is asked for is part of the test
            cam = std::make_unique<stage::Stage>();
            g.threads = {41};          // a camera belongs to one script. With another one every tick there is no picture: that is `blind`
        }
        if (beside) std::ofstream(folder / beside) << "only a file with this name";
        g.who = who;
        g.gives_back = false; // the strict game: a piece that was stored incomplete is not mended by loading it again
        for (Who x : {Who::Lucia, Who::Jason}) for (uint32_t slot : ace::live::record_slots()) (void)g.record(x, slot); // in the real game every outfit had a list
        for (Who x : {Who::Lucia, Who::Jason}) { // both start in shoes that the game has stored
            const uint32_t worn = clothes[static_cast<int>(x)].shoes.at(3);
            g.record(x, kWornRecord).push_back({worn});
            g.chars[static_cast<int>(x)].places[5] = worn;
            g.bodies[static_cast<int>(x)].push_back({worn});
        }
        if (set) set(g);
        g.real_pieces();
        first = g.state(who);
        start();
    }
    ~Game() { if (s) s->plugin.stop(); s.reset(); W = nullptr; C = nullptr; SetEnvironmentVariableW(L"ACE_PREVIEW", nullptr); }
    // Seen in the real game: the hat, glasses or headphones somebody wears stand in place 0, 1 or 22 and in
    // no outfit. A load takes them off, and leaves them there. The same as in actions/test/rig.hpp
    static int game_place(uint32_t k) { return k == 0x66666666 ? 1 : ace::hash::worn_place(&items_index, table, k); }
    void the_game_reacts()
    {
        auto& places = g.chars[static_cast<int>(g.who)].places;
        for (Kit k : g.bodies[static_cast<int>(g.who)]) if (const int i = game_place(k.id); i >= 0 && std::find(places.begin(), places.end(), k.id) == places.end()) {
            places[static_cast<std::size_t>(i)] = k.id;
            if (g.templates) g.set_stored_def(g.who, i, g.catalogue_def(k.id)); else g.sync_places();
        }
    }
    void step(int ms)                  // both halves of the game tell the same story
    {
        g.step(ms);
        the_game_reacts();
        if (!cam) return;
        cam->cutscene = g.cutscene, cam->mission = g.mission, cam->vehicle = g.vehicle, cam->dead = g.dead, cam->switching = g.now < g.switching_until;
        if (g.loading && !cam->loading) gives_back_until = cam->script_cameras() ? g.now + 500 : 0, cam->load();
        if (cam->loading) { if (g.loading) cam->loaded_at = cam->now + ms; else cam->finish_loading(); }
        Call who;
        who.hash = n::kPlayerPed;
        (void)g.call(who);
        cam->ped = {who.returns[0], who.returns[1]}, cam->thread = 41;
        cam->step(ms), cam->begin_tick();
        clock(cam->now);
    }
    void start()
    {
        W = &g, C = cam.get();
        s = std::make_unique<Session>(soft, folder / "ace-real.asi", natives);
        expect(s->ok, "the plugin starts");
        s->find(clock, "ace_test_clock");
        s->before_tick = [this](int ms) { step(ms); tick_from = now_ms(), theirs = game_ms; };
        s->after_tick = [this] {
            own_ms.push_back(static_cast<float>(now_ms() - tick_from - (game_ms - theirs)));
            if (watch_tick) watch_tick();
            if (own_ms.back() < 1) return;
            SYSTEMTIME t;
            GetLocalTime(&t);
            std::printf("     slow tick: %.2f ms at %02d:%02d:%02d.%03d\n", own_ms.back(), t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        };
        void (*lists)(void*) = nullptr;
        void (*memory)(void*, void*, void*) = nullptr;
        s->find(lists, "ace_test_outfits"), s->find(memory, "ace_test_memory");
        lists(reinterpret_cast<void*>(&outfit_list));
        ace::live::PlacesAt at;
        g.memory(at);
        const auto p = [](uint64_t a) { return reinterpret_cast<void*>(static_cast<uintptr_t>(a)); };
        memory(p(at.table), p(at.count), reinterpret_cast<void*>(&look_up));
    }
    void stop() { s->plugin.stop(); s.reset(); }
    void run(double seconds) { for (double t = 0; t < seconds; t += .033) { s->tick(33); if (static_cast<int>(t * 30) % 8 == 0) Sleep(1); } }
    std::string screen() { s->frame(); return soft.all_text(); }
    bool reads(const std::string& t) { s->frame(); return std::any_of(soft.texts.begin(), soft.texts.end(), [&](const auto& x) { return x.s == t; }); } // exactly this, as on a button
    bool shows(const std::string& t) // also over the end of a line
    {
        std::string all = screen();
        std::replace(all.begin(), all.end(), '\n', ' ');
        return all.find(t) != std::string::npos;
    }
    bool until(const std::string& t, double seconds = 90)
    {
        for (double at = 0; at < seconds; at += .165) {
            if (shows(t)) return true;
            run(.165);
            Sleep(1);
        }
        std::printf("     not there: \"%s\". The screen says:\n", t.c_str());
        for (const auto& x : soft.texts) std::printf("%s | ", x.s.c_str());
        std::puts("");
        return false;
    }
    bool quiet_until(const std::string& t, double seconds) { for (double at = 0; at < seconds; at += .165) { if (shows(t)) return true; run(.165); } return false; }
    void open() { s->open(); run(1); }
    void look(double seconds) { for (double at = 0; at < seconds; at += .099) (void)screen(), run(.099); } // as run, but the menu is drawn all the time
    void save() { g.start_save(); run(3); }
    void restart(const Saved& from) // another process: no camera and no note of the last one is left
    {
        stop();
        SetEnvironmentVariableW(L"ACE_PREVIEW", nullptr);
        if (cam) { auto old = std::exchange(cam, std::make_unique<stage::Stage>()); cam->mistakes = old->mistakes; }
        g.load(from, true);
        start();
    }
    State now() const { return g.state(g.who); }
    bool on(uint32_t kit) const { return has(g.body(), kit) && [&] { for (auto& r : now().records) if (has(r.kits, kit)) return true; return false; }(); }
    void search(const char* tab, const std::string& what, bool mouse)
    {
        s->click_text(tab);
        if (mouse) s->click(300, 360);
        s->type(what.c_str());
        until("1 result", 20);
    }
    void done(const std::string& what)
    {
        std::string all;
        for (auto& m : g.mistakes) all += "\n   ! " + m;
        if (cam) for (auto& m : cam->mistakes) all += "\n   ! camera: " + m;
        if (film == Film::off && cam && cam->calls.contains(stage::used::kCreate)) all += "\n   ! a camera with preview = off";
        expect(all.empty(), what + ": the pretend game was treated well" + all);
        g.mistakes.clear();
        if (cam) cam->mistakes.clear();
    }
    std::string log() { std::ifstream in(folder / "ace.log", std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
};

void enter_hash(Session& s, const std::string& hash)
{
    s.key('A', VISE_KEY_MOD_CTRL);
    s.type(hash.c_str());
    s.key(VK_RETURN);
}
void picture(Game& t, const std::string& name, bool closed = false) // at the three sizes, and nothing may overlap
{
    for (const auto& [w, h] : {std::pair{1280, 720}, {1920, 1080}, {3440, 1440}}) {
        soft.size(w, h);
        t.s->frames(3);
        if (!closed) { t.s->mouse_to_corner(); t.s->point(1500, 40); expect(t.s->crowded(name) == 0, name + " " + std::to_string(w) + ": nothing overlaps or sticks out"); }
        t.s->shot(shots / ("chain-" + name + "-" + std::to_string(w) + "x" + std::to_string(h) + ".png"));
    }
    soft.size(1920, 1080);
    t.s->frames(2);
    if (!closed) t.s->mouse_to_corner();
}

// ---- everything the menu can do, for one character: Lucia by keyboard, Jason by mouse -----------------------------------------
void whole_way(Who w)
{
    const bool mouse = w == Who::Jason;
    const std::string me = mouse ? "Jason, by mouse: " : "Lucia, by keyboard: ", name = mouse ? "Jason" : "Lucia";
    std::printf("---- %s\n", me.c_str());
    Game t(mouse ? "jason" : "lucia", w);
    const Clothes& c = clothes[static_cast<int>(w)];
    soft.size(1920, 1080);
    t.open();
    expect(t.until("storage places free on " + name, 60), me + "it reads who is played and what is stored");
    expect(t.until("Every change shows on your character right away.", 60), me + "and is ready");
    if (!mouse) picture(t, "start");
    const auto put = [&](const char* button) { if (mouse) t.s->click_text(button); else t.s->key(VK_RETURN), t.s->key(VK_RETURN); };
    const auto undo = [&] { if (mouse) { const std::string all = t.screen(); const auto at = all.find("Undo: "); expect(at != std::string::npos, me + "Undo says what it takes back"); t.s->click_text(all.substr(at, all.find('\n', at) - at)); } else t.s->key('Z', VISE_KEY_MOD_CTRL); };

    // clothes, hair, tattoo: on, saved, off again
    std::vector<State> before;
    const auto piece = [&](const char* tab, uint32_t kit) {
        before.push_back(t.now());
        t.search(tab, hex(kit), mouse);
        const bool tested = items_index.at(static_cast<uint32_t>(items_index.find(kit))).label == ace::items::Label::uses_place;
        expect(t.until(tested ? "Saves, uses 1 place" : "It needs a storage place", 20) && t.shows("Untested") != tested, me + tab + ": it says that it needs a place");
        const auto places = t.now().places;
        put("Put on");
        expect(t.until("On. Save the game to keep it."), me + tab + ": it goes on");
        if (t.shows("Good to know")) t.s->click_text("OK"); // advice that does not fit the bottom bar
        expect(t.on(kit), me + tab + ": the pretend character really wears it");
        const State now = t.now();
        expect(std::count(places.begin(), places.end(), 0u) - std::count(now.places.begin(), now.places.end(), 0u) == 1, me + tab + ": one more place is used");
        expect(t.until("Take off", 20) && t.until(tested ? "Saves, has its place" : "It has a storage place already. This", 20) && t.shows("Not in a save yet"), me + tab + ": the menu knows it, counts its place, and says that it is not saved");
        t.save();
        expect(t.until("Saved.", 20) && saved_with(t.g.last_save, w, kit) && !t.shows("Not in a save yet"), me + tab + ": the pretend save has it, and Ace says so");
        t.done(tab);
    };
    piece("Clothing", c.extras[0]);
    if (!mouse) picture(t, "watch-on");
    undo();
    expect(t.until("Undone.") && alike(t.now(), before.back()), me + "Undo gives exactly the look before");
    before.pop_back();
    piece("Clothing", c.shoes[0]);
    if (mouse) t.s->click_text("Take off"); else t.s->key(VK_RETURN);
    expect(t.until("Off. Save the game") && !t.on(c.shoes[0]) && alike(t.now(), before.back()), me + "taking it off brings the old one back");
    undo();
    expect(t.until("Undone.") && t.on(c.shoes[0]), me + "Undo of taking off");
    piece("Hair", c.hair[0]);
    piece("Tattoos", c.ink[0]);

    // custom hash
    before.push_back(t.now());
    t.s->click_text("People");
    t.s->click_text("Custom hash");
    t.s->frames(5);
    if (mouse) { t.s->type(hex(c.extras[1]).c_str()); t.s->click_text("Check"); }
    else enter_hash(*t.s, hex(c.extras[1]));
    expect(t.until("This is the right part for it.", 20) && t.until("Put on", 20), me + "a hash is checked");
    t.s->frames(5);
    if (mouse) t.s->click_text("Put on"); else t.s->key(VK_RETURN);
    expect(t.until("On. Save the game to keep it.") && t.on(c.extras[1]) && t.until("On now", 10) && t.shows("Take off"), me + "a custom hash goes on");
    if (!mouse) picture(t, "hash-on");
    t.save();
    expect(t.until("Saved.", 20) && saved_with(t.g.last_save, w, c.extras[1]), me + "and is in the save");

    // a slider
    before.push_back(t.now());
    t.s->click_text("Body");
    t.s->click_text("Sliders");
    t.s->frames(5);
    bool moved = false;
    for (int i = 0; i < 18 && !moved; ++i) { // some amounts nobody in the pretend game brings
        const float x = 40 + 19 + static_cast<float>(i % 2) * 356 + 138, y = 282 + 92 + static_cast<float>(i / 2) * 39 + 18;
        const State was = t.now();
        t.s->click(x + 120, y);
        if (!mouse) t.s->key(VK_RIGHT);
        for (int n = 0; n < 400 && !moved && !t.shows("Couldn't load"); ++n) { moved = t.shows("is set. Save the game"); t.run(.165); Sleep(1); }
        if (!moved) { expect(alike(t.now(), was), me + "a slider that can't be loaded changes nothing"); continue; }
        const auto look = [](const State& s) { for (auto& r : s.records) if (r.slot == kBaseLook) return r.kits; return KitList{}; };
        uint32_t kit = 0;
        for (Kit k : look(t.now())) if (!has(look(was), k.id)) kit = k.id;
        bool slider = false;
        for (const auto& one : ace::codes::body_sliders()) for (const auto& step : one.steps) slider = slider || step.kit == kit;
        expect(slider && t.on(kit), me + "a slider is on the pretend character: " + hex(kit));
        t.save();
        expect(t.until("Saved.", 20) && saved_with(t.g.last_save, w, kit), me + "and in the save");
    }
    expect(moved, me + "a slider moves");
    if (!mouse) picture(t, "slider");
    t.done("slider");

    // codes, out and in
    t.s->click_text("Copy body code");
    expect(t.until("Copied. Body code", 20) && std::string(t.s->copied()).starts_with("SGBODY1-"), me + "the body as a code");
    const std::string body = t.s->copied();
    t.s->click_text("Copy outfit code");
    expect(t.until("Copied. Outfit code for " + name, 20) && std::string(t.s->copied()).starts_with("SG2-"), me + "the outfit as a code");
    const std::string outfit = t.s->copied();
    expect(!t.shows("Copy car code"), me + "no button for cars");
    const State dressed = t.now();
    const auto paste = [&](const std::string& code) {
        if (mouse) t.s->click_text("Paste an Ace, SaveGarage or NPC code"); else t.s->click(300, 819);
        t.s->key('A', VISE_KEY_MOD_CTRL);
        t.s->set_clipboard(code.c_str());
        t.s->key('V', VISE_KEY_MOD_CTRL);
        t.s->frames(10);
        if (mouse) t.s->click(1048, 854); else t.s->key(VK_RETURN);
    };
    // everything back to the first look, one step at a time, and the save follows
    for (int i = 0; !before.empty(); ++i) {
        undo();
        expect(t.until("Undone.") && alike(t.now(), before.back()), me + "undo, step " + std::to_string(i + 1));
        before.pop_back();
        t.s->click_text("Clothing");
    }
    expect(alike(t.now(), t.first), me + "everything undone is the very first look");
    expect(t.until("Undo", 10) && !t.shows("Undo: "), me + "and there is nothing left to undo");
    paste(outfit);
    expect(t.until("What is in this code", 20) && t.shows("Outfit for " + name) && t.shows("Nothing has changed yet.") && alike(t.now(), t.first), me + "a pasted code is shown first and changes nothing");
    if (!mouse) picture(t, "code");
    if (mouse) t.s->click_text("Stop"); else t.s->key(VK_ESCAPE), t.s->key(VK_ESCAPE);
    expect(!t.shows("What is in this code") && alike(t.now(), t.first), me + "Stop: nothing happens");
    if (!t.shows("Paste an Ace, SaveGarage or NPC code")) t.s->click(300, 819), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->key(VK_DELETE);
    paste(outfit);
    t.until("What is in this code", 20);
    if (mouse) t.s->click_text("Go on"); else t.s->key(VK_RETURN);
    expect(t.until("On. Save the game to keep it."), me + "the code goes on");
    expect(t.on(c.shoes[0]) && t.on(c.extras[1]) && !t.on(c.hair[0]), me + "with the clothes of the code, and nothing else");
    t.save();
    expect(t.until("Saved.", 20) && saved_with(t.g.last_save, w, c.extras[1]), me + "the outfit is in the save");
    paste(body);
    expect(t.until("What is in this code", 20) && t.shows("Body with"), me + "a body code is shown first");
    if (mouse) t.s->click_text("Go on"); else t.s->key(VK_RETURN);
    expect(t.until("On. Save the game to keep it.") || t.shows("Couldn't load"), me + "the body code goes on");
    t.done("codes");
    paste("SG2-J-DEMO");
    expect(t.until("damaged", 20), me + "a broken code is explained");
    (void)dressed;
    const std::string log = t.log();
    expect(log.find(outfit) == std::string::npos && log.find(body) == std::string::npos && log.find("SG2-") == std::string::npos, me + "no code is in the log");
    t.s->close();
}

// ---- a hat: on the person only, no storage place, off after every load. The menu has to say so everywhere ------------------------------
void hat(Who w)
{
    const bool mouse = w == Who::Jason;
    const std::string me = mouse ? "a hat, Jason, by mouse: " : "a hat, Lucia, by keyboard: ", name = mouse ? "Jason" : "Lucia";
    std::printf("---- %s\n", me.c_str());
    const uint32_t cap = clothes[static_cast<int>(w)].caps.at(0), shoes = clothes[static_cast<int>(w)].shoes[0];
    Game t(mouse ? "hat-jason" : "hat-lucia", w);
    soft.size(1920, 1080);
    const auto put = [&] { if (mouse) t.s->click_text("Put on"); else t.s->key(VK_RETURN), t.s->key(VK_RETURN); };
    const auto places = [&] { const auto p = t.now().places; return std::count(p.begin() + 2, p.begin() + 22, 0u); };
    const auto listed = [&] { for (auto& r : t.now().records) if (has(r.kits, cap)) return true; return false; };
    t.open();
    t.until("Every change shows on your character right away.", 60);
    t.search("Clothing", hex(cap), mouse);
    expect(t.until("Off after loading", 20) && t.shows("After loading, put it on again in the items menu. It uses no storage place."), me + "the card and the panel say it before the button is pressed");
    expect(!t.shows("needs 1"), me + "and no number of places");
    if (!mouse) picture(t, "hat");
    const auto idle = [&] { const std::string all = t.screen(); const auto at = all.find(" not on"); return at == std::string::npos ? 0 : std::atoi(all.c_str() + all.find_last_of(" \n", at - 1) + 1); }; // the pretend game has some others stored
    const auto free = places();
    const int others = idle();
    put();
    expect(t.until("On. Save the game to keep it.") && has(t.g.body(), cap) && !listed(), me + "it goes on, and into no outfit");
    expect(t.now().places[0] == cap && places() == free, me + "in the game's own place, and no storage place is used");
    expect(t.shows("on again in the items menu"), me + "the message says what to do after a load");
    if (t.shows("Good to know")) t.s->click_text("OK");
    t.save();
    expect(t.until("Saved.", 20) && t.g.last_save.places[static_cast<int>(w)][0] == cap, me + "the pretend save has it in its place");
    // Wearing
    t.s->click_text("Wearing"), t.s->frames(3);
    if (mouse) t.s->click(300, 360);
    t.s->type(hex(cap).c_str());
    expect(t.until("1 thing on", 20) && t.until("Off after loading", 10) && t.shows("After loading, put it on again in the items menu.") && t.s->lit("Take off"), me + "Wearing says it, and can take it off");
    expect(!t.shows("Not put on from Ace's lists."), me + "with no wrong word about who put it on");
    expect(!t.shows("Saves, has its place") && idle() == others, me + "and nothing speaks of a storage place of its own");
    if (!mouse) picture(t, "wearing-hat");
    if (mouse) t.s->click_text("Take off"); else t.s->key(VK_RETURN), t.s->key(VK_RETURN);
    expect(t.until("Off.", 30) && !has(t.g.body(), cap) && t.now().places[0] == cap, me + "it is off, and still in the items menu");
    if (t.shows("Good to know")) { expect(t.shows("Still in the items menu"), me + "and that is said"); t.s->click_text("OK"); }
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.") && has(t.g.body(), cap), me + "Undo puts it on again");
    if (t.shows("Good to know")) t.s->click_text("OK");
    // as a code
    t.s->click_text("Copy outfit code");
    expect(t.until("Copied. Outfit code for " + name, 20), me + "the outfit as a code");
    const std::string code = t.s->copied();
    const auto read = ace::codes::read_outfit_code(code);
    expect(read.ok() && std::any_of(read.value().garments.begin(), read.value().garments.end(), [&](const auto& g) { return g.item == cap; }), me + "with the hat in it");
    // after a start
    const State saved = t.now();
    t.restart(t.g.last_save), t.run(45);
    expect(!has(t.g.body(), cap) && alike(t.now(), saved), me + "after a start the pretend game has it off, and still in its place, as the real one");
    t.open(), t.until("Every change shows", 60);
    expect(!t.shows("DON'T SAVE") && !t.shows("After this load") && idle() == others, me + "that is no alarm, and no stored piece that waits for something");
    t.search("Clothing", hex(cap), mouse);
    expect(t.until("Put on", 20) && t.s->lit("Put on") && t.shows("Off after loading"), me + "it can go on again");
    // the hash page
    t.s->click_text("People"), t.s->click_text("Custom hash"), t.s->frames(5);
    enter_hash(*t.s, hex(cap));
    expect(t.until("Off after loading", 20) && t.shows("After loading, put it on again in the items menu."), me + "the hash page says it too");
    // the code back in
    t.s->click(300, 819);
    t.s->key('A', VISE_KEY_MOD_CTRL), t.s->set_clipboard(code.c_str()), t.s->key('V', VISE_KEY_MOD_CTRL), t.s->frames(10), t.s->key(VK_RETURN);
    expect(t.until("What is in this code", 20) && t.shows("comes off at every load") && t.shows("After loading, put this on again in the items menu:"), me + "a code says it before it goes on");
    if (!mouse) picture(t, "code-hat");
    if (mouse) t.s->click_text("Go on"); else t.s->key(VK_RETURN);
    expect(t.until("On. Save the game to keep it.") && has(t.g.body(), cap) && !listed() && places() == free, me + "the code puts it on, and uses no place for it");
    if (t.shows("Good to know")) t.s->click_text("OK");
    // other clothes leave it on, and Undo of them too
    t.search("Clothing", hex(shoes), mouse);
    put();
    expect(t.until("On. Save the game to keep it.") && t.on(shoes) && has(t.g.body(), cap), me + "other shoes: the hat stays on");
    if (t.shows("Good to know")) t.s->click_text("OK");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.") && !t.on(shoes) && has(t.g.body(), cap), me + "and Undo of the shoes leaves it on");
    if (t.shows("Good to know")) t.s->click_text("OK");
    t.s->click_text("Clothing");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.") && !has(t.g.body(), cap), me + "Undo of the code: it is off");
    // the log alone tells what happened, and knows nobody
    const std::string log = t.log();
    for (const char* must : {"opened", "asked: ", "before: places", "changed: place 0: ", "on the person: +", "on the person: -", "after: places 0=", "done: "}) expect(log.find(must) != std::string::npos, me + "ace.log has \"" + must + "\"");
    expect(log.find("other character: ") == std::string::npos && log.find("hair list: ") == std::string::npos, me + "and names nothing that has not changed");
    expect(log.find("Users") == std::string::npos && log.find("SG2-") == std::string::npos, me + "and no folder and no code");
    t.done("hat");
}

// ---- the wheel: a hat that is stored and not on. Its place can be freed, saved that way, and Undo stores it again ------------------------
void wheel(Who w)
{
    const bool mouse = w == Who::Jason;
    const std::string me = mouse ? "the wheel, Jason, by mouse: " : "the wheel, Lucia, by keyboard: ";
    std::printf("---- %s\n", me.c_str());
    const auto& caps = clothes[static_cast<int>(w)].caps;
    const uint32_t cap = caps.at(0), second = caps.at(1);
    const int at = static_cast<int>(w);
    Game t(mouse ? "wheel-jason" : "wheel-lucia", w, [&](World& g) { for (const uint32_t k : {cap, second}) g.pinned.insert(k); g.chars[at].places[2] = cap; g.chars[at].places[3] = second; });
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    t.s->click_text("Wearing"), t.s->frames(3);
    const State first = t.now();
    expect(t.until("2 on the wheel", 20) && !t.shows("for Undo or outfits"), me + "the label under the bar says what fills the places");
    const auto filter = [&] { t.s->frame(); for (const auto& x : soft.texts) if (x.s.starts_with("Not on (")) return t.s->click_text(x.s); return false; };
    expect(filter() && t.until("On the wheel", 10) && t.shows("it uses 1 storage place"), me + "Wearing lists them");
    picture(t, mouse ? "wheel-jason" : "wheel-lucia");
    t.s->type(hex(cap).c_str());
    expect(t.until("1 stored", 10), me + "found by its hash");
    if (mouse) t.s->click_text("Free its place"); else t.s->key(VK_RETURN), t.s->key(VK_RETURN);
    expect(t.until("One question first", 60) && t.shows("This frees the storage place of") && alike(t.now(), first), me + "one question, and nothing has changed yet");
    t.run(1); Sleep(400); t.s->frame();
    if (mouse) t.s->click_text("Go on"); else t.s->key(VK_RETURN);
    expect(t.until("1 storage place is free now", 60) && t.now().places[2] == 0 && t.now().places[3] == second, me + "that place is free, the other one is not");
    expect(t.until("1 on the wheel", 10), me + "the label follows");
    if (t.shows("Good to know")) t.s->click_text("OK");
    t.save();
    expect(t.g.last_save.places[at][2] == 0, me + "and the save has it free");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.") && alike(t.now(), first), me + "Undo stores it again, where it was");
    t.done("wheel");
}

int count_in(const std::string& all, std::string_view what) { int n = 0; for (std::size_t at = all.find(what); at != std::string::npos; at = all.find(what, at + 1)) ++n; return n; }
// ---- what the check of the menu found. Each part fails on the code from before -----------------------------
void menu_found()
{
    std::printf("---- a hat without a known layer, typing again, an unknown hash, another save\n");
    constexpr uint32_t kCap = 0xed843525, kStranger = 0x12345678; // the first card under Hats for Jason: Ace's list has no layer for it
    expect(!table.layer(kCap).id, "the list still has no layer for that cap");
    const uint32_t boots = clothes[1].shoes[0], other = clothes[1].shoes[1], hair = clothes[1].hair[0];
    Game t("found", Who::Jason, [&](World& g) { for (uint32_t k : {kCap, kStranger, boots, other}) g.pinned.insert(k); });
    soft.size(1920, 1080);
    const auto card = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    t.open();
    t.until("Every change shows on your character right away.", 60);
    t.search("Clothing", hex(kCap), true);
    expect(t.until("Off after loading", 20) && !t.shows("Should save") && !t.shows("stay in the save"), "the cap does not promise that it stays in the save");
    t.g.body().push_back({kCap}); // picked in the items menu
    t.run(4);
    expect(t.until("It is on already.", 20) && t.shows("The Wearing page can take it off."), "the card of a hat that is on says where it comes off");
    picture(t, "hat-on-already");
    expect(t.reads("It is on") && !t.reads("Put on") && !t.reads("Change version") && !t.s->lit("It is on"), "and its button says so, instead of offering to put it on");
    t.s->click_text("Next#2"), t.s->frames(3); // the first one turns the page
    expect(t.reads("Change version") && t.s->lit("Change version"), "another version of it can still be chosen");
    t.s->click_text("Back#2"), t.s->frames(3);
    const int asked = count_in(t.log(), "asked: ");
    t.s->click_text("It is on"); t.run(1); t.s->key(VK_RETURN); t.s->key(VK_RETURN); t.run(2);
    expect(count_in(t.log(), "asked: ") == asked && has(t.g.body(), kCap) && t.shows("It is on already. The Wearing page can take it off."), "pressing it changes nothing and says who can take the hat off");
    std::erase_if(t.g.body(), [&](Kit k) { return k.id == kCap; });
    // typing on the page after a click on something else
    t.search("Clothing", hex(boots), true);
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && t.on(boots), "boots go on"), card();
    t.s->type(hex(other).c_str());
    expect(t.until("1 result", 20) && !t.shows(hex(boots) + hex(other)), "typing on a page starts a new search");
    // "Saved." is about the save it was said for
    t.save();
    const Saved old = t.g.last_save;
    t.search("Hair", hex(hair), true);
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && t.on(hair), "hair goes on"), card();
    t.save();
    expect(t.until("Saved.", 20), "and is saved");
    t.s->close();
    t.g.load(old, false), t.run(30);
    expect(!t.on(hair) && !t.shows("Saved."), "the older save is loaded: nothing says Saved.");
    t.open();
    expect(!t.shows("Saved."), "in the menu too");
    t.until("Every change shows", 60);
    // a hash Ace knows, and then one it doesn't
    t.s->click_text("People"), t.s->click_text("Custom hash"), t.s->frames(5);
    enter_hash(*t.s, hex(kStranger));
    expect(t.until("Pick the part yourself.", 20), "an unknown hash alone: the player picks the part");
    enter_hash(*t.s, hex(boots));
    expect(t.until("This is the right part for it.", 20), "a hash that Ace knows");
    enter_hash(*t.s, hex(kStranger));
    expect(t.until("Pick the part yourself.", 20) && !t.s->lit("Put on"), "the unknown one does not take over the slot of the boots");
    picture(t, "hash-unknown-after-known");
    expect(t.on(boots) && !t.on(kStranger), "and the boots are still on");
    // three pieces lose their places before the save: what to do comes first, so that long names can't push it out of the box or the line
    for (const auto& [tab, k] : {std::pair{"Hair", hair}, {"Clothing", clothes[1].extras[0]}}) {
        t.search(tab, hex(k), true);
        t.s->click_text("Put on");
        expect(t.until("On. Save the game to keep it.") && t.on(k), std::string(tab) + ": one more goes on"), card();
    }
    t.s->close();
    for (auto& p : t.g.chars[1].places) if (p == hair || p == boots || p == clothes[1].extras[0]) p = 0;
    t.g.sync_places();
    t.run(2), t.save();
    expect(t.until("Not everything is saved. Take these off, put them on again and save once more: ", 20) && t.shows("Hairstyle (worn by Guardia (M)), Sneakers"), "the closed box says what to do before it names them, and only the end of the names is cut");
    picture(t, "lost-closed", true);
    t.open();
    expect(t.shows("Not everything is saved. Take these off, put them on again and save once more: "), "and so does the line in the menu");
    picture(t, "lost-open");
    t.done("found");
}

// ---- a person, a restart with its second load, and another save -------------------------------------------------------------------
void person_and_restart(const char* id, uint32_t head, uint32_t eyes, bool mouse)
{
    const std::string me = std::string(id) + (mouse ? ", mouse: " : ", keyboard: ");
    std::printf("---- %s\n", me.c_str());
    Game t("person", Who::Lucia, [](World& g) { g.eyes_fall = true; }); // a load that takes even whole eyes off: Ace has to put them back
    soft.size(1920, 1080);
    t.save();
    const Saved plain = t.g.last_save;
    t.open();
    t.until("Every change shows on your character right away.", 60);
    t.search("People", id, mouse);
    if (mouse) t.s->click_text("Become this person"); else t.s->key(VK_RETURN), t.s->key(VK_RETURN);
    const bool asks = t.quiet_until("One question first", 20);
    if (asks) { t.run(.5); t.s->frame(); t.s->click_text("Go on"); }
    expect(t.until("Save the game to keep it.", 200), me + "becomes this person");
    if (t.shows("Good to know")) { if (mouse) picture(t, "good-to-know"); t.s->key(VK_RETURN); }
    expect(t.on(head) && t.on(eyes), me + "head and eyes are on the pretend character");
    expect(t.until("Change again", 10) && t.shows("Lucia looks like"), me + "the menu knows who it is");
    if (mouse) picture(t, "person");
    t.save();
    expect(t.until("Saved.", 20), me + "saved, and every stored piece is complete");
    const State look = t.now();
    const Saved saved = t.g.last_save;
    t.done("person");

    // the game starts again, loads twice, and the second load loses the eyes. The menu stays closed
    t.restart(saved);
    bool lost = false, waited = false, told = false;
    for (int i = 0; i < 1500; ++i) {
        t.s->tick(33); if (i % 8 == 0) Sleep(1);
        lost = lost || (t.g.now > 0 && !alike(t.now(), look));
        if (i % 6 == 0) { const std::string all = t.screen(); told = told || all.find("Ace put them back") != std::string::npos; waited = waited || all.find("Wait before you save") != std::string::npos; told = told || all.find("Ace put it back") != std::string::npos || all.find("Ace has put back") != std::string::npos; if (waited && mouse && !told && all.find("Wait before you save") != std::string::npos) { static bool once = false; if (!once) { once = true; picture(t, "closed-wait", true); } } }
    }
    expect(lost && alike(t.now(), look), me + "after the restart Ace puts the eyes back by itself, with the menu closed");
    expect(waited && told, me + "and the closed menu says to wait before saving, then that it is done");
    t.open();
    expect(t.until("Every change shows", 60) || t.shows("Not in a save yet"), me + "ready again");
    t.s->click_text("People");
    expect(t.until("Take piercings out", 10) && t.until("Undo: ", 10), me + "Undo still knows what was done before the restart");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.", 200) && alike(t.now(), t.first), me + "and gives exactly the look from before");

    // the wrong save: one from before Ace did anything
    t.g.load(saved, false); t.run(45);
    expect(alike(t.now(), look), me + "the save with the look, loaded again");
    t.g.load(plain, false); t.run(45);
    expect(alike(t.now(), t.first) && !t.shows("Undo: ") && !t.shows("DON'T SAVE"), me + "another save without it: nothing is claimed, nothing is changed, nothing to undo");
    // put back the own look
    t.g.load(saved, false); t.run(45);
    t.s->click_text("People");
    t.s->click_text("People");
    t.until("Lucia looks like " + std::string(mouse ? " Strip" : " Dancer"), 20);
    t.s->click_text("Put back her own look");
    expect(t.until("own look is back", 200) && !t.on(head), me + "the own look comes back");
    t.done("restart");
    t.s->close();
}

// ---- a face alone: whose it is, on the page and on the card, also after a restart ------------------------------------------------
void face_alone()
{
    std::printf("---- a face alone\n");
    Game t("face-alone", Who::Lucia);
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    expect(t.until("Lucia", 5), "ready");
    t.search("People", "s_f_y_aa_dancernine1nine_00_face5", true);
    t.s->click(800, 462); // "What to change": not the hair
    t.s->click_text("Become this person");
    if (t.quiet_until("One question first", 20)) { t.run(.5); t.s->frame(); t.s->click_text("Go on"); }
    expect(t.until("Save the game to keep it.", 200) && t.on(0xaec9b72f), "the face is on");
    if (t.shows("Good to know")) t.s->key(VK_RETURN);
    const auto says = [&](const std::string& when) {
        expect(t.until("Lucia has the face of", 20) && !t.shows("someone Ace can't name") && t.shows("Dancer"), when + "the page says whose face it is");
        expect(t.shows("The face is on") && t.shows("Change again"), when + "and the card is marked");
    };
    says("");
    picture(t, "face-alone");
    t.save();
    t.restart(t.g.last_save), t.run(45);
    t.open(), t.until("Every change shows", 60);
    t.search("People", "s_f_y_aa_dancernine1nine_00_face5", true);
    says("after a restart: ");
    t.done("face-alone");
}

// ---- the tab "Wearing", with the real plugin: Lucia by keyboard, Jason by mouse ------------------------------------------------
constexpr uint32_t kStrange = 0x12340077, kUnder[2][2] = {{0xf5434f36, 0x39d4343a}, {0x6afb626b, 0}}; // Lucia's underwear, Jason's
uint32_t shop(Who w, std::string_view kind, int nth = 0) // the game has it loaded, and no person wears it
{
    const int bit = w == Who::Lucia ? ace::items::kLucia : ace::items::kJason;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        if (it.kind_name == kind && it.loaded && it.who == bit && !table.is_child(it.id) && it.name.find("Nudist") == std::string_view::npos && it.name.find("Story Piece") == std::string_view::npos && people_with_kit(w, it.id).empty() && nth-- == 0) return it.id;
    }
    return 0;
}
void wear(World& g, Who w, uint32_t k) { g.pinned.insert(k); g.record(w, kWornRecord).push_back({k}); g.bodies[static_cast<int>(w)].push_back({k}); }
struct Tab { // the tab, used by mouse or by keyboard
    Game& t;
    bool mouse;
    std::string me;
    void find(const std::string& what)
    {
        t.s->click_text("Wearing"), t.s->frames(3);
        if (mouse) t.s->click(300, 360);
        t.s->key('A', VISE_KEY_MOD_CTRL);
        if (what.empty()) t.s->key(VK_DELETE); else t.s->type(what.c_str());
        t.run(1);
    }
    void press(const char* button) { if (mouse) t.s->click_text(button); else t.s->key(VK_RETURN), t.s->key(VK_RETURN); }
    void card() { if (t.shows("Good to know")) t.s->click_text("OK"); }
    void undo()
    {
        if (mouse) { const std::string all = t.screen(); const auto at = all.find("Undo: "); expect(at != std::string::npos, me + "Undo says what it takes back"); if (at != std::string::npos) t.s->click_text(all.substr(at, all.find('\n', at) - at)); }
        else t.s->key('Z', VISE_KEY_MOD_CTRL);
    }
    bool off(uint32_t kit, const std::string& what) // found by its hash, taken off, and nothing else goes with it but what is said
    {
        const State was = t.now();
        find(hex(kit));
        expect(t.until("1 thing on", 20) && t.until("Take off", 20) && t.s->lit("Take off"), me + what + ": it is listed, and can come off");
        press("Take off");
        for (int i = 0; i < 600 && !t.shows("Off. Save the game to keep it that way.") && !t.shows("One question first"); ++i) t.run(.165);
        if (t.shows("One question first")) { Sleep(400); t.s->frame(); if (mouse) t.s->click_text("Go on"); else t.s->key(VK_RETURN); }
        const bool said = t.until("Off. Save the game to keep it that way.", 100);
        expect(said && !has(t.g.body(), kit) && !t.on(kit), me + what + ": it is off");
        card();
        for (const auto& r : was.records) for (Kit k : r.kits) if (k.id != kit && has(t.g.body(), k.id) == false && has(was.find(kWornRecord)->kits, k.id) && r.slot == kWornRecord) expect(false, me + what + ": something else has gone too: " + hex(k.id));
        return said;
    }
    bool open()
    {
        t.open();
        const bool ready = t.until("Every change shows on your character right away.", 90) || t.shows("Not in a save yet");
        card();
        t.s->click_text("Wearing");
        return ready && t.until("things on", 20);
    }
    void whole(uint32_t kit, const std::string& what) // off, saved, started again, still off, and Undo
    {
        const State was = t.now();
        if (!off(kit, what)) return;
        t.save();
        expect(t.until("Saved.", 20) && !saved_with(t.g.last_save, t.g.who, kit), me + what + ": the pretend save is without it");
        const State now = t.now();
        t.restart(t.g.last_save); t.run(45);
        expect(alike(t.now(), now) && !has(t.g.body(), kit), me + what + ": still off after a start of the game");
        expect(open() && !t.shows("DON'T SAVE"), me + what + ": the list is back, and no alarm");
        undo();
        expect(t.until("Undone.", 200) && alike(t.now(), was) && has(t.g.body(), kit), me + what + ": Undo brings back exactly what was there");
        card();
        t.done(what);
    }
};
void wearing(Who w)
{
    const bool mouse = w == Who::Jason;
    const std::string me = mouse ? "Wearing, Jason, by mouse: " : "Wearing, Lucia, by keyboard: ", name = mouse ? "Jason" : "Lucia";
    const char* person = mouse ? "billy" : "s_f_y_aa_dancernine1nine_00_face5";
    std::printf("---- %s\n", me.c_str());
    const uint32_t top = shop(w, "T-shirts and tops"), trousers = shop(w, "Pants"), watch = shop(w, "Watches");
    const Clothes& c = clothes[static_cast<int>(w)];
    const auto dress = [&](World& g) { for (uint32_t k : kUnder[static_cast<int>(w)]) if (k) g.pinned.insert(k); for (uint32_t k : {top, trousers, watch, kStrange}) wear(g, w, k); };
    {
        Game t(mouse ? "wearing-jason" : "wearing-lucia", w, dress);
        Tab tab{t, mouse, me};
        soft.size(1920, 1080);
        expect(tab.open(), me + "the list is there");
        // everything on the character is in it, by its hash. Sliders in the middle are the only thing left out
        std::set<uint32_t> steps;
        for (const auto& one : ace::codes::body_sliders()) for (const auto& step : one.steps) steps.insert(step.kit);
        int missing = 0;
        for (Kit k : KitList(t.g.body())) if (!steps.contains(k.id)) { tab.find(hex(k.id)); if (!t.shows("1 thing on")) ++missing, std::printf("     not listed: %s\n", hex(k.id).c_str()); }
        expect(missing == 0, me + "every piece on the character is listed once: " + std::to_string(t.g.body().size()));
        uint32_t head = 0;
        for (Kit k : t.g.body()) if (ace::swap::role_of(w, k.id) == ace::swap::Role::Head) head = k.id;
        tab.find(hex(watch));
        expect(t.until("Not put on from Ace's lists.", 10), me + "a watch from the shop: no claim about who put it on");
        tab.find(hex(head));
        const int writes = t.g.writes;
        expect(t.until("Stays on", 10) && !t.s->lit("Stays on") && t.shows("Pick another person in People."), me + "the head stays, and it says what to do");
        tab.press("Stays on"), t.run(3);
        expect(t.g.writes == writes && alike(t.now(), t.first), me + "pressing it changes nothing");
        tab.find("");
        expect(t.shows("Worn by ") && !t.shows("(worn by"), me + "the wearer is on a line of its own");
        picture(t, "wearing-" + name);

        tab.whole(watch, "a watch from the shop");
        tab.whole(kStrange, "an unknown piece");
        tab.whole(trousers, "trousers");
        // Ace's own things: what was there before comes back
        for (const auto& [page, kit] : {std::pair{"Clothing", c.extras[0]}, {"Tattoos", c.ink[0]}, {"Hair", c.hair[0]}}) {
            const State was = t.now();
            t.search(page, hex(kit), mouse);
            tab.press("Put on");
            expect(t.until("On. Save the game to keep it.") && t.on(kit), me + page + ": Ace puts it on");
            tab.card();
            t.save(), t.until("Saved.", 20);
            tab.find(hex(kit));
            expect(t.until("Put on with Ace.", 20), me + page + ": the list knows who put it on");
            if (tab.off(kit, std::string(page) + ", Ace's own")) {
                expect(alike(t.now(), was), me + page + ": the look from before is back, and the place is free");
                tab.undo();
                expect(t.until("Undone.", 100) && t.on(kit), me + page + ": Undo puts it on again");
                tab.off(kit, std::string(page) + ", once more");
                t.save(), t.until("Saved.", 20);
                t.restart(t.g.last_save); t.run(45);
                expect(alike(t.now(), was), me + page + ": still off after a start of the game");
                expect(tab.open(), me + page + ": the list is back");
            }
            t.done(page);
        }
        // all clothes
        const State before = t.now();
        for (const bool yes : {false, true}) {
            tab.find("");
            if (mouse) t.s->click_text("Take off all clothes"); else expect(t.s->tab_to("Take off all clothes"), me + "Tab reaches the button"), t.s->key(VK_RETURN);
            expect(t.until("One question first", 60) && t.shows("This takes off all clothes. Underwear stays on"), me + "all clothes: one question");
            Sleep(400), t.s->frame();
            if (!yes && !mouse) picture(t, "wearing-question"), Sleep(400), t.s->frame();
            if (mouse) t.s->click_text(yes ? "Go on" : "Stop"); else t.s->key(yes ? VK_RETURN : VK_ESCAPE);
            if (!yes) expect(t.until("Nothing was changed.", 20) && alike(t.now(), before), me + "Stop: all still on");
        }
        expect(t.until("Off. Save the game to keep it that way.", 200), me + "Go on: all clothes are off");
        tab.card();
        for (uint32_t k : {top, trousers, watch}) expect(!t.on(k), me + "off: " + hex(k));
        for (uint32_t k : kUnder[static_cast<int>(w)]) if (k) expect(t.on(k), me + "underwear is on: " + hex(k));
        t.save(), t.until("Saved.", 20);
        const State bare = t.now();
        t.restart(t.g.last_save); t.run(45);
        expect(alike(t.now(), bare), me + "all clothes: still so after a start of the game");
        expect(tab.open(), me + "all clothes: the list is back");
        tab.undo();
        expect(t.until("Undone.", 200) && alike(t.now(), before), me + "one Undo brings all of it back");
        tab.card();
        t.done("all clothes");
        // a person: what she brought is known as hers, and can go
        t.search("People", person, mouse);
        tab.press("Become this person");
        if (t.quiet_until("One question first", 20)) { Sleep(400); t.s->frame(); t.s->click_text("Go on"); }
        expect(t.until("Save the game to keep it.", 200), me + "becomes a person");
        tab.card();
        t.save(), t.until("Saved.", 20);
        uint32_t lashes = 0, hair = 0;
        for (Kit k : t.g.body()) { const auto r = ace::swap::role_of(w, k.id); if (r == ace::swap::Role::Hair && !hair) hair = k.id; if (r == ace::swap::Role::Lashes && !lashes) lashes = k.id; if (r == ace::swap::Role::Head) head = k.id; }
        tab.find(hex(head));
        expect(t.until("Take off", 10) && t.shows("It comes with this look."), me + "the head of the person says where it is from");
        {
            const State face = t.now();
            tab.press("Take off");
            expect(t.until("own face is back. Save the game to keep it.", 200) && !has(t.g.body(), head), me + "it never comes off alone: the whole own face is back");
            const auto heads = std::count_if(t.g.body().begin(), t.g.body().end(), [&](Kit k) { return ace::swap::role_of(w, k.id) == ace::swap::Role::Head; });
            expect(heads == 1, me + "with one head");
            tab.card();
            tab.undo();
            expect(t.until("Undone.", 200) && alike(t.now(), face), me + "Undo gives exactly the person's face again");
            tab.card();
            t.done("the head");
        }
        if (hair) tab.whole(hair, "the person's hair");
        if (lashes) tab.whole(lashes, "the person's lashes");
        expect(hair || lashes, me + "the person has something that can go");
        // the character who isn't played: only to look at
        t.s->click_text(mouse ? "Lucia" : "Jason");
        t.s->click_text("Wearing");
        expect(t.until(std::string("Play as ") + (mouse ? "Lucia" : "Jason") + " to change this", 20), me + "the other one: only to look at");
        t.s->click_text(name);
        // nothing readable
        t.s->click_text("Wearing"), t.until("things on", 20);
        t.g.break_native(n::kListItem, Bad::Silent);
        expect(t.until("Ace can't read this right now", 30) && !t.shows("things on") && !t.shows("Clothing (") && !t.s->lit("Take off"), me + "nothing readable: it says so, with no old list and no numbers");
        if (!mouse) picture(t, "wearing-unreadable");
        t.g.mend();
        expect(t.until("things on", 60), me + "and it comes back");
        t.g.mistakes.clear(); // reading while the game does not answer
        t.s->close();
    }
    {
        Game t("wearing-60", w, [&](World& g) { dress(g); for (uint32_t i = 0; i < 60; ++i) { const uint32_t ring = i % 3 ? 0 : shop(w, "Rings", static_cast<int>(i / 3)); wear(g, w, ring ? ring : 0x40000001u + i * 0x111); } g.more_rows(2'500); });
        Tab tab{t, mouse, me};
        expect(tab.open(), me + "60 pieces more: the list is there");
        const std::string all = t.screen();
        const auto at = all.find(" things on");
        const int count = at == std::string::npos ? 0 : std::atoi(all.c_str() + all.rfind('\n', at) + 1);
        expect(count >= 64, me + "all of them are counted: " + std::to_string(count));
        std::size_t from = own_ms.size();
        t.run(10);
        std::vector<float> mine(own_ms.begin() + static_cast<std::ptrdiff_t>(from), own_ms.end());
        std::sort(mine.begin(), mine.end());
        std::printf("     %d things on: half of the ticks under %.3f ms, 99%% under %.3f, longest %.2f\n", count, mine[mine.size() / 2], mine[mine.size() * 99 / 100], mine.back());
        expect(mine[mine.size() * 99 / 100] < 1, me + "60 pieces: 99 of 100 ticks under a millisecond");
        tab.find(hex(0x40000001u + 58 * 0x111));
        expect(t.shows("1 thing on"), me + "the last of them is found");
        tab.find("");
        for (int i = 0; i < 12; ++i) t.s->key(VK_NEXT);
        expect(t.s->crowded("wearing-60") == 0, me + "the last page fits");
        tab.whole(0x40000001u + 1 * 0x111, "one of 60");
    }
}

// ---- a stored piece that isn't complete: Undo goes back over it, by key and by mouse. And what is greyed out while Ace is blocked --
Saved without_textures(Saved s, uint32_t kit) { for (auto& l : s.defs) for (auto& d : l) if (d.id == kit) for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0; return s; }
void over_a_broken_one(bool mouse)
{
    constexpr uint32_t eyes = 0x39c2df7a;
    const std::string me = std::string("eyes that are not complete, ") + (mouse ? "by mouse: " : "by key: ");
    std::printf("---- %s\n", me.c_str());
    Game t(mouse ? "broken-mouse" : "broken-key", Who::Lucia, [](World& g) { g.eyes_fall = false; });
    Tab tab{t, mouse, me};
    soft.size(1920, 1080);
    tab.open();
    t.search("People", "s_f_x_pg_stripclubdancers_00_face10", mouse);
    tab.press("Become this person");
    if (t.quiet_until("One question first", 20)) { Sleep(400); t.s->frame(); t.s->click_text("Go on"); }
    expect(t.until("Save the game to keep it.", 200) && t.on(eyes), me + "becomes the person");
    tab.card();
    t.save(), t.until("Saved.", 20);
    const Saved good = t.g.last_save;
    t.restart(without_textures(good, eyes)); t.run(75);
    expect(!has(t.g.body(), eyes), me + "after a start nobody can see them");
    expect(t.until("DON'T SAVE", 60), me + "and Ace says so");
    t.open(); t.run(2);
    tab.find(hex(eyes));
    expect(t.until("Stored, but not complete", 20) && t.shows("Stays on") && t.shows("It comes with this look."), me + "the list says that they are not complete, and where they are from");
    if (!mouse) picture(t, "wearing-not-complete");
    // the damage came with the save. Ace itself works, so the button is red, and what goes on now goes with the same Undo
    t.search("Clothing", hex(clothes[0].extras[0]), mouse);
    expect(t.until("Put on", 20) && t.s->lit("Put on"), me + "Put on can be used");
    if (mouse) {
        tab.press("Put on");
        expect(t.until("On. Save the game to keep it.", 60) && t.on(clothes[0].extras[0]) && t.shows("DON'T SAVE"), me + "a watch goes on, and the warning stays");
        tab.card();
    }
    tab.undo();
    expect(t.until("Undone.", 200) && alike(t.now(), t.first), me + "Undo goes back over it, to exactly the look from before");
    tab.card();
    t.save(); t.run(5);
    expect(!t.shows("DON'T SAVE") && !saved_with(t.g.last_save, Who::Lucia, eyes), me + "saved, the alarm is over");
    t.restart(t.g.last_save); t.run(45);
    expect(alike(t.now(), t.first) && !t.shows("DON'T SAVE"), me + "her own look after a start");
    t.done("broken");
}

// ---- the files of dist\, as a player gets them. No hooks: started, run with a game behind it and with the menu closed, stopped -----
// old: a copy of the folder a player has now, with an older Ace in it. The seven files go over it. without: this file is missing
void as_delivered(const fs::path& dist, const fs::path& old = {}, const char* without = nullptr)
{
    std::printf("---- dist, %s\n", without ? without : old.empty() ? "an empty folder" : "over an older Ace");
    const fs::path folder = work / "dist"; // a copy, or ace.log would end up in dist
    fs::remove_all(folder);
    fs::create_directories(folder);
    if (!old.empty()) fs::copy(old, folder, fs::copy_options::recursive);
    const std::string log_before = [&] { std::ifstream in(folder / "ace.log", std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); }();
    for (const char* f : {"ace.asi", "ace.ini", "ace-items.bin", "ace-hash.bin", "ace-patterns.bin", "ace-NOTICE.txt", "ace-LICENSE.txt"}) {
        std::error_code none;
        expect(fs::copy_file(dist / f, folder / f, fs::copy_options::overwrite_existing, none), std::string("dist has ") + f);
    }
    if (without) fs::remove(folder / without);
    const auto bytes = [](const fs::path& f) { std::ifstream in(f, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); };
    for (const char* f : {"ace.asi", "ace.ini", "ace-items.bin", "ace-hash.bin", "ace-patterns.bin"}) expect(bytes(dist / f) == bytes(bin / f), std::string(f) + " in dist is the one that was built and tested");
    expect(bytes(dist / "ace.asi").find("ace_test_") == std::string::npos, "it has no hooks of the tests");
    World g;
    g.real_pieces();
    const State first = g.state(g.who);
    W = &g;
    {
        Session s(soft, folder / "ace.asi", natives);
        expect(s.started_ok, "it starts");
        s.before_tick = [&](int ms) { g.step(ms); };
        for (int i = 0; i < 2'000 && s.started_ok; ++i) { s.tick(33); if (i % 4 == 0) { soft.begin(); s.core.dispatch_hud(&soft.table); soft.end(); } if (i % 8 == 0) Sleep(1); }
        s.plugin.stop();
    }
    W = nullptr;
    expect(g.writes == 0 && alike(g.state(g.who), first), "a minute of the pretend game later nothing was changed");
    const std::string log = bytes(folder / "ace.log");
    const bool goes_on = !log_before.empty() && log.starts_with(log_before);
    const std::string mine = goes_on ? log.substr(log_before.size()) : log;
    expect(mine.find("======== Ace ") != std::string::npos && mine.find("ends") != std::string::npos, "its log has a start and an end");
    expect(mine.find("ERROR") == std::string::npos && mine.find("DON'T SAVE") == std::string::npos, "and nothing bad between them");
    if (without) expect(!fs::exists(folder / without), "the missing file is still missing"), std::printf("the log about it: %s\n", [&] { const auto at = mine.find("patterns"); return at == std::string::npos ? std::string("nothing") : mine.substr(at, mine.find('\n', at) - at); }().c_str());
}

// ---- questions, Don't save, wait -------------------------------------------------------------------------------------------------
void warnings()
{
    std::printf("---- questions and warnings\n");
    const Clothes& c = clothes[0];
    {
        Game t("question", Who::Lucia, [](World& g) { // no place left
            for (uint32_t i = 2; i < 22; ++i) if (!g.chars[0].places[i]) { g.chars[0].places[i] = 0x5a000000 + i * 0x101; if (ace::live::record_slots()[i] != kWornRecord) g.record(Who::Lucia, ace::live::record_slots()[i]).push_back({0x5a000000 + i * 0x101}); }
        });
        soft.size(1920, 1080);
        t.open();
        t.until("Every change shows on your character right away.", 60);
        t.search("Clothing", hex(c.extras[0]), false);
        expect(t.until("needs 1, only 0 free", 20) && t.s->lit("Put on"), "no place left: the number says so, and the button still works");
        t.s->key(VK_RETURN); t.s->key(VK_RETURN);
        expect(t.until("One question first", 60) && t.shows("No storage place is free: your outfits or another tool use them.") && !t.shows("Take something off first") && alike(t.now(), t.first), "no place left: Ace asks, and says who has the places");
        picture(t, "full"); Sleep(400); t.s->frame();
        t.s->key(VK_ESCAPE);
        expect(t.until("Nothing was changed.", 20) && alike(t.now(), t.first), "and Escape changes nothing");
        t.search("Hair", hex(c.hair[0]), false);
        t.s->key(VK_RETURN); t.s->key(VK_RETURN);
        expect(t.until("Not enough room to save this: it needs 1 storage place, and none is free. Your outfits or another tool use the others. Nothing was changed.", 60) && alike(t.now(), t.first), "hair is refused, for the true reason");
        // a code may still go on after a question
        const ace::codes::Outfit o{ace::codes::Character::lucia, 0xcbe62f7c, 0, {{c.extras[0], 0x4aa8a5e5}}};
        (void)o;
        ace::codes::Outfit made = o;
        made.garments[0].state = Kit{c.extras[0]}.state;
        const auto code = ace::codes::write_outfit_code(made);
        const auto paste = [&] { t.s->click(300, 819); t.s->key('A', VISE_KEY_MOD_CTRL); t.s->set_clipboard(code.value().c_str()); t.s->key('V', VISE_KEY_MOD_CTRL); t.s->frames(10); t.s->key(VK_RETURN); t.until("What is in this code", 20); t.s->key(VK_RETURN); };
        paste();
        expect(t.until("One question first", 60) && t.shows("will not stay"), "what can't be saved is asked first");
        picture(t, "question");
        const int writes = t.g.writes;
        t.run(1);
        t.s->click_text("Clothing"); t.s->click_text("Jason"); t.s->click_text("Copy outfit code"); t.s->key('Z', VISE_KEY_MOD_CTRL); t.s->type("abc");
        expect(t.shows("One question first") && t.g.writes == writes, "nothing else can be used while the question is open");
        t.s->click_text("Stop");
        expect(t.until("Nothing was changed.", 20) && !t.shows("One question first") && alike(t.now(), t.first), "Stop by mouse: nothing was changed");
        paste(); t.until("One question first", 60); t.run(1); Sleep(400); t.s->frame(); // like a person who reads it
       
        t.s->key(VK_ESCAPE);
        expect(t.until("Nothing was changed.", 20) && alike(t.now(), t.first), "Stop with Escape");
        paste(); t.until("One question first", 60); t.run(1); Sleep(400); t.s->frame(); // like a person who reads it
       
        t.s->key(VK_TAB); t.s->key(VK_RETURN);
        expect(t.until("Nothing was changed.", 20) && alike(t.now(), t.first), "Stop with Tab and Enter");
        paste(); t.until("One question first", 60); t.run(1); Sleep(400); t.s->frame(); // like a person who reads it
       
        t.s->close(); t.run(2);
        expect(alike(t.now(), t.first), "closing the menu is a Stop too");
        t.open();
        paste(); t.until("One question first", 60); t.run(1); Sleep(400); t.s->frame(); // like a person who reads it
       
        t.s->key(VK_RETURN);
        expect(t.until("Gone after the next load", 60) && has(t.g.body(), c.extras[0]), "Go on with Enter: it is on, and Ace says again that it won't stay");
        t.run(60);
        expect(has(t.g.body(), c.extras[0]), "and it is still on a minute later");
        t.s->frames(5), t.s->click_text("Wearing");
        expect(t.until("Won't stay (1)", 20) && t.s->click_text("Won't stay (1)") && t.until("1 thing on", 10), "Wearing shows what won't stay with one press");
        picture(t, "wont-stay");
        t.done("question");
    }
    {
        Game t("dontsave", Who::Lucia);
        t.open();
        t.until("Every change shows on your character right away.", 60);
        t.save();
        const Saved good = t.g.last_save;
        t.search("Clothing", hex(c.extras[0]), false);
        t.g.watch = [&](uint64_t h) { if (h == n::kCopyToRecord) t.g.break_native(n::kGetActive, Bad::Silent); };
        t.s->key(VK_RETURN); t.s->key(VK_RETURN);
        expect(t.until("DON'T SAVE", 200), "a write that breaks: DON'T SAVE");
        t.run(3);
        picture(t, "dont-save");
        expect(t.shows("The storage places can't be read right now") && !t.shows("Load a save to see"), "a save is loaded: nobody is told to load one");
        t.g.watch = nullptr; t.g.mend();
        t.s->close(); t.run(20);
        expect(t.shows("DON'T SAVE") && !t.shows("Clothing"), "it stays with the menu closed");
        picture(t, "closed-dont-save", true);
        t.open();
        t.search("Clothing", hex(c.extras[1]), false);
        const int writes = t.g.writes;
        expect(t.until("Put on", 20) && !t.s->lit("Put on"), "Put on is grey");
        t.s->key(VK_RETURN); t.s->key(VK_RETURN); t.run(5);
        expect(t.g.writes == writes, "nothing new starts until then");
        t.s->click_text("Wearing");
        expect(t.until("things on", 20) && !t.s->lit("Take off"), "Take off is grey too");
        t.s->click_text("Take off all clothes"); t.run(5);
        expect(t.g.writes == writes && !t.shows("One question first"), "and so is all clothes");
        t.s->close();
        t.restart(t.g.save()); t.run(45);
        // The watch went on whole before the write broke, and the save has it whole. Then there is no damage to warn about
        const State now = t.now();
        const bool whole = t.on(c.extras[0]) && saved_with(t.g.save(), Who::Lucia, c.extras[0]) && std::count(now.places.begin(), now.places.end(), c.extras[0]) == 1;
        expect(alike(t.now(), t.first) || whole || t.shows("DON'T SAVE"), "a restart with the broken save does not forget it");
        t.g.load(good, false); t.run(60);
        expect(!t.shows("DON'T SAVE") && alike(t.now(), t.first), "loading the good save ends it");
        t.done("don't save");
    }
    {
        Game t("longtext", Who::Lucia, [](World& g) { g.eyes_fall = true; }); // the pieces of a look are gone after a load, and nothing brings them any more
        t.open();
        t.until("Every change shows on your character right away.", 60);
        t.search("People", "s_f_y_aa_dancernine1nine_00_face5", false);
        t.s->key(VK_RETURN); t.s->key(VK_RETURN);
        t.until("Save the game to keep it.", 200);
        t.save();
        const Saved saved = t.g.last_save;
        t.restart(saved);
        t.g.break_native(n::kCopyToRecord, Bad::Silent); // Ace can't put them back
        expect(t.until("DON'T SAVE", 400) && t.shows("Missing from Lucia's look"), "what can't be put back after a load: Don't save, with the names");
        picture(t, "closed-long", true);
        t.open(); t.run(1);
        picture(t, "long");
        t.done("long text");
    }
    {
        Game t("redraw", Who::Lucia);
        t.open();
        t.until("Every change shows on your character right away.", 60);
        t.search("People", "vicki", false);
        t.s->click_text("Vicki"), t.s->frames(5);
        expect(t.until("needs 24, only 18 free", 10), "all of Vicki needs more places than there are: the button says so");
        t.s->click_text("Clothes"), t.s->click_text("Body and skin"), t.s->frames(10);
        t.until("Become this person", 10), t.s->click_text("Become this person");
        if (t.quiet_until("One question first", 10)) { Sleep(400); t.s->frame(); t.s->click_text("Go on"); }
        t.until("Save the game to keep it.", 200);
        if (t.shows("Good to know")) t.s->key(VK_RETURN);
        t.until("Redraw hair and body", 20);
        const int before = t.g.writes;
        t.s->click_text("Redraw hair and body");
        expect(t.until("Drawing hair and body again is not in Ace yet. Nothing was changed.", 10) && t.g.writes == before, "drawing again: not in Ace yet, said plainly");
        t.done("redraw");
    }
    {
        Game t("noface", Who::Lucia, [](World& g) { g.heads = World::Heads::OnlyOnPeople; });
        t.open();
        t.until("Every change shows on your character right away.", 60);
        t.search("People", "s_f_y_aa_dancernine1nine_00_face5", false);
        t.s->key(VK_RETURN); t.s->key(VK_RETURN);
        expect(t.until("Couldn't load the face of Dancer Nine1Nine", 400) && alike(t.now(), t.first) && t.g.made == 0, "a face that no outfit brings: said plainly, nothing changed, and no hidden person was made");
        t.s->shot(shots / "chain-no-face-1920x1080.png");
        expect(t.s->crowded("no face") == 0, "the sentence fits");
        // credits
        t.s->click_text("Credits");
        expect(t.shows("Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)") && t.shows("KLVS and Z-ROX") && t.shows("Boyley1996") && t.shows("not the official one"), "the credits, as the notices ask");
        picture(t, "credits");
        t.s->key(VK_RETURN);
        expect(!t.shows("KLVS and Z-ROX"), "Enter closes them");
        // no dead tabs, and nothing behind the last one
        for (const char* tab : {"Cars", "Guns", "Money", "Progress"}) expect(!t.shows(tab), std::string("no tab ") + tab);
        t.s->click_text("Wearing");
        expect(t.until("things on", 20), "the last tab opens");
        const float last = (static_cast<float>(t.s->mx) - (static_cast<float>(t.s->soft.w) - 1600 * t.s->k()) * .5f) / t.s->k();
        for (float x = last + 55; x < 756; x += 9) {
            t.s->click(x, 312);
            expect(t.shows("things on") && !t.shows("This page comes later."), "a click past the last tab hits nothing, at " + std::to_string(static_cast<int>(x)));
        }
        const int writes = t.g.writes;
        t.g.mission = true; t.run(2);
        t.search("Clothing", hex(c.extras[0]), true);
        t.s->click_text("Put on");
        expect(t.until("mission", 10) && t.g.writes == writes, "in a mission: refused, with the reason");
        t.g.mission = false; t.run(2);
        t.done("no face");
    }
}

// ---- the game loads a save and leaves off clothes that it still has stored ------------------------------------------------------------
// The two NPC codes the player pasted, from the clipboard to the pretend character, the save and back
void npc_codes()
{
    const auto a = ace::share::read_npcs(kNpcHostess)[0].pieces, b = ace::share::read_npcs(kNpcTourist)[0].pieces;
    const std::string both = std::string(kNpcHostess) + "\r\n" + kNpcTourist;
    Game t("npc-codes", Who::Lucia, [&](World& g) { for (auto* l : {&a, &b}) for (uint32_t k : *l) if (!g.known(k)) g.pinned.insert(k); });
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    const std::string me = "npc codes: ";
    const auto on = [&](uint32_t k) { return t.on(k); };
    const auto put_on = [&](const std::string& what) {
        t.s->click_text("Put on");
        for (int i = 0; i < 6; ++i) { t.until("Save the game to keep it.", 60); if (!t.shows("One question first")) break; Sleep(400); t.s->frame(); t.s->click_text("Go on"); t.run(1); }
        expect(t.until("On. Save the game to keep it."), me + what + " goes on");
        if (t.shows("Good to know")) t.s->key(VK_RETURN);
    };
    t.s->click_text("People");
    t.s->set_clipboard(both.c_str());
    t.s->click_text("Paste NPC code");
    expect(t.until("Next code (1 of 2)", 20) && t.shows("JOH Hostess (look 4)") && t.shows("Nothing has changed yet.") && alike(t.now(), t.first), me + "both are read, and nothing changes");
    picture(t, "npc-code");
    t.s->click_text("More"); t.s->frames(3);
    picture(t, "npc-code-2");
    t.s->click_text("Back"); t.s->frames(3);
    put_on("the first one");
    expect(std::all_of(a.begin(), a.end(), on), me + "with every piece of it");
    t.save();
    expect(t.until("Saved.", 20) && std::all_of(a.begin(), a.end(), [&](uint32_t k) { return saved_with(t.g.last_save, Who::Lucia, k); }), me + "and in the save");
    { const std::string all = t.screen(); const auto at = all.find("Undo: "); expect(at != std::string::npos, me + "Undo says what it takes back"); t.s->click_text("Undo: NPC code"); }
    expect(t.until("Undone.") && alike(t.now(), t.first), me + "one Undo takes it all off");
    // the second one, without its clothes and the piercing
    t.s->click_text("People");
    t.s->click_text("Paste NPC code");
    expect(t.until("Next code (1 of 2)", 20), me + "again");
    t.s->click_text("Next code (1 of 2)"); t.s->frames(3);
    expect(t.shows("Tourist Hipster Swim (F)"), me + "the second one");
    picture(t, "npc-code-other");
    t.s->click_text("Multi piercing");
    { const std::string all = t.screen(); const auto at = all.find("Clothes  "); t.s->click_text(all.substr(at, all.find('\n', at) - at).c_str()); }
    t.s->frames(3);
    expect(t.shows("Clothes  0 of"), me + "clothes are off");
    put_on("the second one");
    const std::vector<uint32_t> out{0xda8ec39a, 0x5ccb4186, 0xbba7bea1, 0x6ea53df4, 0xf08fd066, 0x232c9932, 0xdcb7da30};
    for (uint32_t k : b) expect(on(k) == (std::find(out.begin(), out.end(), k) == out.end()), me + hex(k) + (on(k) ? " is on" : " is off"));
    expect(on(0x12040710) && t.on(clothes[0].shoes.at(3)), me + "her own clothes stay");
    { const std::string all = t.screen(); const auto at = all.find("Undo: "); expect(at != std::string::npos, me + "Undo says what it takes back"); t.s->click_text("Undo: NPC code"); }
    expect(t.until("Undone.") && alike(t.now(), t.first), me + "Undo");
    t.done("npc codes");
    expect(t.log().find("1B5CB616:864B03AE") == std::string::npos && t.log().find("Users") == std::string::npos, me + "the code is not in the log");
}
// Seen in the real game: an autosave between the two steps of a code. Its note came after the card with the advice, and the headline turned into "This did not work"
void npc_headline()
{
    const auto b = ace::share::read_npcs(kNpcTourist)[0].pieces;
    Game t("npc-headline", Who::Lucia, [&](World& g) { for (uint32_t k : b) if (!g.known(k)) g.pinned.insert(k); });
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    const std::string me = "npc headline: ";
    t.s->set_clipboard(kNpcTourist);
    t.s->click_text("People");
    t.s->click_text("Paste NPC code");
    expect(t.until("Tick what you want, then press Put on.", 20), me + "read");
    t.s->click_text("Put on");
    bool card = false, note = false, wrong = false;
    double next = 1, stop = -1;
    for (double at = 0; at < 200 && (stop < 0 || at < stop); at += .165) {
        t.run(.165);
        if (t.shows("One question first")) { Sleep(400); t.s->frame(); t.s->click_text("Go on"); }
        if (stop < 0 && at > next) { t.g.start_save(); next = at + 1; } // one of them falls between the steps
        card = card || t.shows("Good to know");
        note = note || t.shows("The game saved in the middle of this change.");
        wrong = wrong || t.shows("This did not work");
        if (stop < 0 && card) stop = at + 5;
    }
    expect(card && note, me + "the advice" + (card ? "" : " is not there") + ", and the note about the save" + (note ? "" : " is not there"));
    expect(!wrong && t.shows("Good to know"), me + "the headline stays what it was");
    t.s->key(VK_RETURN);
    t.done("npc headline");
}
void offer(bool mouse)
{
    const std::string me = mouse ? "offer, by mouse: " : "offer, by keyboard: ";
    std::printf("---- %s\n", me.c_str());
    const Who w = mouse ? Who::Jason : Who::Lucia;
    const uint32_t watch = clothes[static_cast<int>(w)].extras[0];
    Game t(mouse ? "offer-jason" : "offer-lucia", w);
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    t.search("Clothing", hex(watch), mouse);
    if (mouse) t.s->click_text("Put on"); else t.s->key(VK_RETURN), t.s->key(VK_RETURN);
    t.until("Save the game to keep it.", 200);
    if (t.shows("Good to know")) t.s->key(VK_RETURN);
    t.save();
    t.until("Saved.", 20);
    Saved without = t.g.last_save;
    for (auto& [slot, kits] : without.records[static_cast<int>(w)]) std::erase_if(kits, [&](Kit k) { return k.id == watch; });
    for (const bool yes : {true, false}) { // a no is remembered: the same save would not ask again
        t.restart(without); t.run(45);
        t.open();
        expect(t.until("After this load", 60) && t.shows("Put it back on?") && t.shows("Put back on") && t.shows("Leave it off") && !t.on(watch), me + "the menu asks");
        if (yes) {
            picture(t, "offer"); Sleep(400); t.s->frame();
            t.s->key(VK_ESCAPE); t.run(2);
            expect(!t.shows("After this load") && t.shows("Copy outfit code"), me + "Escape: not now, and the menu goes on");
            t.s->click_text("Hair"), t.s->click_text("Clothing"), t.run(2);
            expect(!t.shows("After this load"), me + "it does not come again while the menu is open");
            t.s->close(), t.open();
            expect(t.until("After this load", 20), me + "opened again: it asks again");
        }
        Sleep(400); t.s->frame();
        if (mouse) t.s->click_text(yes ? "Put back on" : "Leave it off"); else { if (!yes) t.s->key(VK_TAB); t.s->key(VK_RETURN); }
        if (!yes) expect(t.until("It stays off.", 20) && !t.shows("After this load") && !t.on(watch), me + "no: it stays off");
        else expect(t.until("Back on: ", 90) && t.on(watch) && !t.shows("After this load"), me + "yes: it is on again");
        t.run(20);
        expect(t.on(watch) == yes && !t.shows("DON'T SAVE"), me + "and that stays so");
        t.done("offer");
    }
    t.restart(without); t.run(45);
    t.open(); t.run(5);
    expect(!t.shows("After this load") && !t.on(watch), me + "the same save again: the answer was no, so it does not ask");
    t.s->close();
}

// ---- a save that has lost the face: clothes come off all the same, and the menu says what is wrong -----------------------------------
void lost_face()
{
    std::printf("---- a save without a face\n");
    const uint32_t watch = clothes[1].extras[0];
    Game t("lost-face", Who::Jason, [&](World& g) {
        for (uint32_t slot : ace::live::record_slots()) std::erase_if(g.record(Who::Jason, slot), [](Kit k) { return ace::swap::role_of(Who::Jason, k.id) == ace::swap::Role::Head; });
        std::erase_if(g.bodies[1], [](Kit k) { return ace::swap::role_of(Who::Jason, k.id) == ace::swap::Role::Head; });
        wear(g, Who::Jason, watch);
    });
    soft.size(1920, 1080);
    t.open();
    t.s->click_text("Wearing");
    expect(t.until("The face of this look is missing from the save.", 90) && t.shows("Pick a person in People, or put his own look back."), "it says that the face is missing, and what helps");
    picture(t, "lost-face");
    t.s->click(300, 360); t.s->type(hex(watch).c_str());
    expect(t.until("1 thing on", 20) && t.until("Take off", 20), "the watch is listed");
    t.s->click_text("Take off");
    if (t.quiet_until("One question first", 5)) { Sleep(400); t.s->frame(); t.s->click_text("Go on"); }
    expect(t.until("Off. Save the game to keep it that way.", 100) && !t.on(watch), "and comes off");
    t.done("lost face");
}

// ---- jeans that no list knows a way to: only the running game can say whether it has them ready. And body hair, from its card ------------
void ready_or_not()
{
    std::printf("---- asking the game first, and body hair\n");
    constexpr uint32_t kJeans = 0xf743d19b, kShaved = 0x9092f625;
    for (const bool ready : {false, true}) {
        Game t(ready ? "ready" : "not-ready", Who::Jason, [&](World& g) { g.pinned.insert(kShaved); if (ready) g.pinned.insert(kJeans); });
        soft.size(1920, 1080);
        t.open();
        expect(t.until("Every change shows on your character right away.", 90), "it is ready");
        t.search("Clothing", hex(kJeans), true);
        expect(t.until(ready ? "The game has it ready just now." : "Ace can't put this on. It knows no way to load it.", 20) && t.shows("Ace can't put this on. It knows no way to load it.") != ready && t.shows("These can't go on now") != ready, "the card and the line below say what the game says");
        const State before = t.now();
        expect(t.shows("Can't put on") != ready, "the label promises nothing while it can't go on");
        picture(t, ready ? "ready-now" : "cant-put-on");
        t.s->click_text("Put on");
        expect(ready ? t.until("On. Save the game to keep it.") && t.on(kJeans) : t.until(": Ace can't put this on. It knows no way to load it.") && alike(t.now(), before), ready ? "and it goes on" : "and it can't go on");
        t.done("jeans");
        if (!ready) continue;
        const State dressed = t.now();
        t.search("Hair", hex(kShaved), true);
        expect(t.until("Ace puts it on as a piece of the outfit. Not tested yet.", 20) && t.shows("Untested"), "body hair says that nobody tested it");
        for (const auto& [now, says] : {std::pair{&t.g.mission, "Not during a mission."}, {&t.g.vehicle, "Get out of the vehicle first."}, {&t.g.dead, "Wait until you are back on your feet."}}) {
            expect(t.s->lit("Put on"), "Put on is red");
            *now = true; t.run(1);
            expect(t.until(says, 20) && !t.s->lit("Put on"), std::string("but not now: ") + says);
            *now = false; t.run(1);
            expect(t.until("storage places free on", 20) && !t.quiet_until(says, .1), "and it is over");
            for (int i = 0; i < 60 && !t.s->lit("Put on"); ++i) t.run(.2);
        }
        t.s->click_text("Put on");
        expect(t.until("On. Save the game to keep it.") && t.on(kShaved) && t.on(kJeans), "body hair goes on, and the clothes stay");
        picture(t, "body-hair");
        t.s->key('Z', VISE_KEY_MOD_CTRL);
        expect(t.until("Undone.") && alike(t.now(), dressed), "Undo gives exactly the look before");
        t.done("body hair");
    }
}

// ---- two colours of one card, the pages Body and Other, and a card that is grey ---------------------------------------------------------
void new_pages()
{
    std::printf("---- colours of a card, Body and Other\n");
    const auto fits = [&](const ace::items::Item& i) { return i.who == ace::items::kLucia && i.loaded && !i.probably && !table.is_child(i.id) && !is_own(Who::Lucia, i.id) && i.name_from != ace::items::NameFrom::code; };
    std::map<uint32_t, std::vector<uint32_t>> families;
    uint32_t nails = 0, other = 0, stranger = 0;
    {
        World g;
        ace::actions::Session rules(g, table, &items_index, {.folder = work / "pick", .disk_thread = false});
        for (uint32_t row = 0; row < items_index.size(); ++row) {
            const auto i = items_index.at(row);
            const auto p = rules.pick(Who::Lucia, i.id);
            if (i.kind_name == "Heads" && !p.ok() && !p.never && p.problem != ace::actions::Pieces::kOffLimits && !stranger && !table.is_child(i.id) && i.who == ace::items::kLucia) stranger = i.id;
            // shoes, not hats: the game keeps a hat on the person and in no outfit, and "One is on" only knows the outfits
            if (i.family && i.kind_name == "Shoes" && !(i.who && !(i.who & ace::items::kLucia))) families[i.family].push_back(fits(i) && p.ok() && !p.ask_game ? i.id : 0);
            if (!fits(i) || !p.ok() || p.ask_game) continue;
            if (i.kind_name == "Fingernails" && !nails) nails = i.id;
            if (i.tab == ace::items::Tab::other && !other) other = i.id;
        }
    }
    uint32_t a = 0, b = 0;
    for (const auto& [family, ids] : families) if (ids.size() == 2 && ids[0] && ids[1] && !a) a = ids[0], b = ids[1];
    expect(a && b && nails && other && stranger, "pieces to try: " + hex(a) + " " + hex(b) + " " + hex(nails) + " " + hex(other) + " " + hex(stranger));
    if (!a || !nails || !other || !stranger) return;
    Game t("pages", Who::Lucia, [&](World& g) { for (uint32_t k : {a, b, nails, other, 0x2bed3f5au, 0xe267b179u}) g.pinned.insert(k); });
    soft.size(1920, 1080);
    t.open();
    expect(t.until("Every change shows on your character right away.", 90), "it is ready");
    expect(t.shows("A controller does not work in Ace.") && t.shows("kept free for the game"), "the keys, and why not all places are free, are said once");
    const auto card = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    const auto last = [&](const char* what) { t.s->frame(); return t.s->click_text(std::string(what) + "#" + std::to_string(std::count_if(soft.texts.begin(), soft.texts.end(), [&](const auto& x) { return x.s == what; }))); };
    t.search("Clothing", hex(a), true);
    expect(t.until("2 colors", 10) || t.shows("2 styles"), "one card for both");
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && t.on(a), "the first goes on"), card();
    const State first = t.now();
    expect(last("Next") && t.until("One is on", 10) && t.shows("Put on"), "the second is chosen, and the card says that one is on");
    picture(t, "one-is-on");
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && t.on(b) && !t.on(a), "the second takes its place"), card();
    t.s->click_text("Clothing"), t.s->frames(5);
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.") && alike(t.now(), first), "Undo brings the first back");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    t.run(3);
    expect(t.until("Undone.") && alike(t.now(), t.first), "and once more the look from before");
    for (const auto& [tab, kit] : {std::pair{"Nails", nails}, {"Other", other}}) {
        t.search(tab, hex(kit), true);
        t.s->click_text("Put on");
        const bool salon = items_index.at(static_cast<std::uint32_t>(items_index.find(kit))).reason == "salon_polish"; // nobody has tested it: Ace has to say so
        expect(t.until(salon ? "One nail polish stayed after a restart in our test, so check this after loading:" : "On. Save the game to keep it.") && has(t.g.body(), kit), std::string(tab) + ": a piece goes on from its card"), card();
        t.save();
        expect(t.until(salon ? "Saved, except " : "Saved.", 20) && saved_with(t.g.last_save, Who::Lucia, kit), std::string(tab) + ": and is in the pretend save");
        picture(t, std::string("page-") + tab);
        t.s->key('Z', VISE_KEY_MOD_CTRL);
        expect(t.until("Undone.") && alike(t.now(), t.first), std::string(tab) + ": Undo gives exactly the look before");
    }
    { // the menu is closed, the player saves, and opens it again to see if it worked
        const char* hint = "A controller does not work in Ace.";
        t.s->close(); t.save(); t.run(12); t.open();
        expect(t.shows("Saved. If that was the autosave") && !t.shows(hint), "opened after a save: it says that it is saved");
        t.search("Other", hex(other), true);
        t.s->click_text("Put on");
        expect(t.until("On. Save the game to keep it."), "something new goes on"), card();
        t.s->close(); t.run(1); t.open();
        expect(!t.shows("Saved. If that was") && t.shows(hint), "opened after a change that is not saved: no old \"Saved.\"");
        t.s->key('Z', VISE_KEY_MOD_CTRL);
        expect(t.until("Undone.") && alike(t.now(), t.first), "and it is undone");
    }
    { // a hash hash/ doesn't know, but Ace's own list does: the card of it puts it on without a question, so the hash page does too
        t.s->click_text("People"), t.s->click_text("Custom hash"), t.s->frames(5);
        enter_hash(*t.s, "e267b179");
        expect(t.until("This is the right part for it.", 20) && !t.shows("Put it on anyway") && !t.shows("can't check"), "a listed face tattoo: one answer, and nothing to tick");
        t.s->frames(5), t.s->click_text("Put on");
        expect(t.until("On. Save the game to keep it.") && has(t.g.body(), 0xe267b179), "and it goes on"), card();
        t.s->key('Z', VISE_KEY_MOD_CTRL);
        expect(t.until("Undone.") && alike(t.now(), t.first), "and off");
    }
    // a piercing over the own look: "Take piercings out" works there too
    t.search("Hair", "2bed3f5a", true);
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && has(t.g.body(), 0x2bed3f5a), "a nose stud goes on"), card();
    t.s->click_text("People"), t.s->frames(20);
    expect(t.shows(" results"), "People is not empty because of what was typed on another page");
    t.s->click_text("Take piercings out");
    for (int i = 0; i < 60 && has(t.g.body(), 0x2bed3f5a); ++i) t.run(.5), t.s->frame();
    expect(!has(t.g.body(), 0x2bed3f5a), "and Take piercings out takes it out"), t.run(3);
    t.s->key('Z', VISE_KEY_MOD_CTRL), t.run(6);
    t.s->key('Z', VISE_KEY_MOD_CTRL), t.run(6);
    expect(alike(t.now(), t.first), "two times Undo: the look before");
    t.search("Body", hex(stranger), true);
    expect(t.until("Ace knows nobody with this head", 20) && t.shows("can't go on now") && !t.s->lit("Put on"), "a head that nobody has: grey, the button too, and it says why");
    { // and one that only somebody has who is on no page: the same on its card and on the hash page, where the tick was once enough to get this face
        constexpr const char* kSays = "Only people who are not on the People page have this head."; // Shanese's
        const int before = t.g.writes;
        t.search("Body", "78ad46a8", true);
        expect(t.until(kSays, 20) && t.shows("can't go on now") && !t.s->lit("Put on"), "Shanese's head: grey, and it says why");
        t.s->click_text("People"), t.s->click_text("Custom hash"), t.s->frames(5);
        enter_hash(*t.s, "78ad46a8");
        expect(t.until(kSays, 20) && !t.shows("Put it on anyway") && !t.shows("Untested") && !t.s->lit("Put on"), "Custom hash says the same, and has no tick");
        t.s->click_text("Put on"), t.run(3);
        expect(t.g.writes == before && !has(t.g.body(), 0x78ad46a8) && alike(t.now(), t.first), "and it does not go on");
        t.search("Body", hex(stranger), true);
        t.until("Ace knows nobody with this head", 20);
    }
    picture(t, "grey");
    const int writes = t.g.writes;
    t.s->click_text("Put on"), t.run(3);
    expect(t.g.writes == writes && alike(t.now(), t.first), "and pressing the button changes nothing");
    t.done("pages");
}

// ---- the live picture beside the menu, with real actions going on under it ----------------------------------------------------------------
// "Copy hash" on Wearing: whoever put it on, in whatever version, and somebody else who pastes it. The clipboard is the test's own
void copy_hash()
{
    std::printf("---- the hash of what is on\n");
    const Who w = Who::Lucia;
    constexpr uint32_t child = 0xca9e0ac5; // known only from child models
    uint32_t many = 0;
    std::vector<uint32_t> order; // of the versions, as the cards have them: the normal one first
    for (uint32_t row = 0; row < items_index.size(); ++row) {
        const auto i = items_index.at(row);
        const auto v = table.versions(i.id);
        if (many || v.size() < 3 || i.who != ace::items::kLucia || i.tab != ace::items::Tab::clothing || !i.loaded || table.is_child(i.id) || is_own(w, i.id)) continue;
        order.assign(i.states, i.states + i.state_count);
        const auto base = std::find(order.begin(), order.end(), ace::swap::kBaseState);
        if (order.size() != v.size() || base == order.end() || std::equal(order.begin(), order.end(), v.begin())) continue; // one that the two lists have in another order
        std::rotate(order.begin(), base, base + 1);
        many = i.id;
    }
    const uint32_t watch = shop(w, "Watches");
    expect(many && table.is_child(child), "pieces to try: " + hex(many) + " " + hex(child));
    if (!many) return;
    const std::size_t at = 1;
    const uint32_t state = order[at];
    Game t("copy-hash", w, [&](World& g) {
        for (uint32_t k : kUnder[static_cast<int>(w)]) if (k) g.pinned.insert(k);
        for (uint32_t k : {watch, kStrange, child}) wear(g, w, k);
        g.pinned.insert(many), g.record(w, kWornRecord).push_back({many, state}), g.bodies[static_cast<int>(w)].push_back({many, state});
    });
    void (*busy)(int) = nullptr;
    t.s->find(busy, "ace_test_clipboard_busy");
    const auto big = [](uint32_t id) { return ace::hash::hex(id); };
    for (const bool mouse : {true, false}) {
        const std::string me = mouse ? "Copy hash, by mouse: " : "Copy hash, by keyboard: ";
        Tab tab{t, mouse, me};
        expect(tab.open(), me + "the list is there");
        const auto copy = [&](uint32_t kit, const std::string& what) {
            tab.find(hex(kit));
            t.s->set_clipboard("before");
            const int writes = t.g.writes;
            if (mouse) t.s->click_text("Copy hash"); else expect(t.s->tab_to("Copy hash"), me + "Tab reaches it"), t.s->key(VK_RETURN);
            expect(t.until("Copied " + big(kit) + ".", 10) && t.s->copied() == big(kit) && t.s->panel_hash() == big(kit) && t.g.writes == writes, me + what + ": " + t.s->copied());
        };
        copy(watch, "a watch from the shop");
        expect(t.s->hash_row() == "Hash " + big(watch) + " Copy hash", me + "with no word about versions: " + t.s->hash_row());
        copy(kStrange, "a piece Ace doesn't know");
        if (mouse) picture(t, "copy-hash-unknown");
        uint32_t head = 0;
        for (Kit k : t.g.body()) if (ace::swap::role_of(w, k.id) == ace::swap::Role::Head) head = k.id;
        copy(head, "her head, which stays on");
        copy(many, "a piece in another version");
        const std::string version = "version " + std::to_string(at + 1) + " of " + std::to_string(table.versions(many).size());
        expect(t.s->hash_row().find("as " + version) != std::string::npos && t.shows("Paste it in Custom hash, then pick " + version + "."), me + "the version is said, in the panel and below: " + t.s->hash_row());
        if (mouse) picture(t, "copy-hash-version");
        // the one who pastes it: the bare hash starts with the normal version, and that number is the worn one
        t.s->click_text("People"), t.s->click_text("Custom hash"), t.run(1);
        t.s->click(300, 403), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->key('V', VISE_KEY_MOD_CTRL), t.s->frames(8), t.s->key(VK_RETURN);
        const auto stepper = [&] { t.s->frame(); for (const auto& x : soft.texts) if (x.s.find(" of " + std::to_string(table.versions(many).size()) + ": ") != std::string::npos) return x.s; return std::string(); };
        expect(t.until("1 of " + std::to_string(table.versions(many).size()) + ": ", 10) && t.s->panel_hash() == big(many) && t.s->hash_row().find("version") == std::string::npos, me + "pasted into Custom hash: " + stepper());
        const auto steppers = std::count_if(soft.texts.begin(), soft.texts.end(), [](const auto& x) { return x.s == "Next"; }); // the last one is for the version
        for (std::size_t i = 0; i < at; ++i) t.s->click_text("Next#" + std::to_string(steppers)), t.s->frames(3);
        expect(stepper().find(std::to_string(at + 1) + " of ") != std::string::npos && stepper().find(big(state)) != std::string::npos, me + "and there it is the worn one: " + stepper());
        tab.find(hex(child));
        expect(t.shows("1 thing on") && t.s->hash_row().empty(), me + "a child's piece: nothing to copy");
        // the big button still comes first, and an open list follows what happens
        tab.find(hex(watch));
        t.s->set_clipboard("before");
        busy(1);
        if (mouse) t.s->click_text("Copy hash"); else (void)t.s->tab_to("Copy hash"), t.s->key(VK_RETURN);
        expect(t.until("Nothing was copied: another program is using the clipboard. Try again.", 10) && std::string(t.s->copied()) == "before", me + "clipboard busy: it says so");
        busy(0);
        tab.off(watch, "the watch");
        expect(std::string(t.s->copied()) == "before", me + "taking off copies nothing");
        if (mouse) picture(t, "copy-hash-off");
        tab.undo();
        expect(t.until("Undone.", 200) && has(t.g.body(), watch), me + "Undo");
        tab.card();
        t.done(me);
        t.s->close();
    }
}
struct Watch { // what the player sees of her, tick by tick
    Game& t;
    int lost = 0, ticks = 0;
    double jump = 0, way = 0;          // the longest step of the camera, and all of them together, in metres
    std::optional<stage::V3> last;
    explicit Watch(Game& game) : t(game) { t.watch_tick = [this] { tick(); }; }
    ~Watch() { t.watch_tick = nullptr; }
    void tick()
    {
        ++ticks;
        Sleep(2);                      // the files for Undo are written on a thread, in real time
        const stage::Camera* c = t.cam ? t.cam->ours() : nullptr; // film=blind: this game knows no cameras
        if (!c) { ++lost, last.reset(); return; }
        if (last) { const double d = length(c->at - *last); jump = std::max(jump, d), way += d; }
        last = c->at;
    }
};
struct Way { std::vector<std::pair<uint64_t, int64_t>> writes; int64_t ends = 0; State after; }; // of one action: what was written into the game, and when
Way one_action(const char* name, bool crowd) // hair goes on. crowd: she flickers and her bones say nothing for a while, as when the game dresses somebody
{
    const uint32_t hair = clothes[0].hair[0];
    const bool filmed = film == Film::on;
    const std::string me = std::string(name) + ": ";
    Game t(name, Who::Lucia);
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    expect(t.quiet_until("Drag Lucia to turn. Scroll to zoom.", 12) == filmed, me + (filmed ? "she is filmed, and one line says what the mouse does" : "nobody is filmed, and nothing talks about it"));
    t.look(3);
    if (filmed) expect(t.cam->ours() && count_in(t.log(), "whole body from side") == 1 && !count_in(t.log(), "upper body from side"), me + "at first she is seen whole, whatever card is chosen");
    if (filmed && !crowd) picture(t, "film-start");
    t.search("Hair", hex(hair), false);
    bool untrue = false;
    for (int i = 0; i < 40; ++i) t.look(.099), untrue = untrue || t.shows("Too little room") || t.shows("Step away from");
    if (filmed) expect(!untrue, me + "no line says that there is too little room while the camera is on its way");
    if (filmed) expect(count_in(t.log(), "face from side") == 1, me + "another card, hair: the camera goes to her face");
    Way out;
    Watch seen(t);
    const int64_t from = t.g.now;
    t.g.watch = [&](uint64_t h) {
        if (!is_write(h)) return;
        if (out.writes.empty() && crowd && t.cam) t.cam->dressing = stage::Dressing{t.cam->now, t.cam->now + 2'000}, t.cam->invisible = true;
        out.writes.push_back({h, t.g.now - from});
    };
    t.s->key(VK_RETURN); t.s->key(VK_RETURN);
    t.s->key(VK_RIGHT); // the player goes on while Ace works
    expect(t.until("On. Save the game to keep it.") && t.on(hair), me + "Put on works");
    out.ends = t.g.now - from;
    t.g.watch = nullptr;
    if (t.cam) t.cam->invisible = false;
    if (filmed) {
        std::printf("     %s%d ticks, the longest step of the camera %.3f m, all steps %.2f m\n", me.c_str(), seen.ticks, seen.jump, seen.way);
        expect(!seen.lost && seen.jump < .02 && seen.way < .5, me + "and the camera stays on her, calm, all the time: " + std::to_string(seen.lost) + " ticks without it");
        t.look(4);
        expect(!seen.lost && t.cam->ours(), me + "and afterwards");
    }
    t.save();
    expect(t.until("Saved.", 20) && saved_with(t.g.last_save, Who::Lucia, hair), me + "a save with her in the picture has the hair");
    out.after = t.now();
    t.done(name);
    return out;
}
void filmed(bool crowd)
{
    std::printf("---- the live picture\n");
    { // the same action with and without the picture: the same writes at the same time
        const Way a = one_action(crowd ? "film-dressing" : "film", crowd);
        const Film was = std::exchange(film, Film::off);
        const Way b = one_action(crowd ? "film-dressing-off" : "film-off", crowd);
        film = was;
        bool same = a.writes.size() == b.writes.size() && !a.writes.empty();
        int64_t apart = std::abs(a.ends - b.ends);
        for (std::size_t i = 0; same && i < a.writes.size(); ++i) same = a.writes[i].first == b.writes[i].first, apart = std::max(apart, std::abs(a.writes[i].second - b.writes[i].second));
        std::printf("     %zu writes, at most %lld ms apart, %lld ms in all\n", a.writes.size(), static_cast<long long>(apart), static_cast<long long>(a.ends));
        expect(same && alike(a.after, b.after) && apart <= 200, "the picture changes nothing about an action, and doesn't hold it up"); // the files for Undo are written on a thread: that is worth some ticks
    }
}
void film_closed()
{
    if (film != Film::on) return;
    std::printf("---- the live picture, the menu closed in the middle of an action\n");
    const uint32_t hair = clothes[0].hair[0];
    // Closed in the middle of an action. Before anything is stored that has always meant Cancel, and afterwards it goes on to its end
    for (const bool late : {false, true})
        for (const bool with : {true, false}) {
            const std::string me = std::string("closed ") + (late ? "after" : "before") + " the piece was stored, " + (with ? "with" : "without") + " the picture: ";
            film = with ? Film::on : Film::off;
            {
                Game t((std::string("film-close") + (late ? "-late" : "") + (with ? "" : "-off")).c_str(), Who::Lucia);
                t.open();
                t.until("Every change shows on your character right away.", 60);
                if (with) t.until("Drag Lucia to turn", 20);
                const State before = t.now();
                t.search("Hair", hex(hair), false);
                t.look(3);
                bool wrote = false;
                t.g.watch = [&](uint64_t h) { wrote = wrote || (late ? h == n::kCopyToRecord : is_write(h)); };
                t.s->key(VK_RETURN); t.s->key(VK_RETURN);
                for (int i = 0; i < 3'000 && !wrote; ++i) t.s->tick(33), Sleep(i % 8 == 0), i % 3 ? void() : t.s->frame(0, false);
                expect(wrote && !t.cam->ours() == !with, me + "in the middle of an action");
                t.s->core.dispatch_key(VK_HOME, true);
                t.s->tick(33);
                expect(!t.cam->script_cameras(), me + "Home: the game has its camera in the next tick, whatever Ace is doing");
                for (int i = 0; i < 40; ++i) t.run(.5), Sleep(10);
                std::string why;
                const bool clean = t.cam->clean(&why);
                expect(clean, me + "nothing of the picture is left: " + why);
                expect(late ? t.on(hair) : alike(t.now(), before), me + (late ? "the action ends all the same" : "the old look is back"));
                t.save(); t.run(5);
                expect(saved_with(t.g.last_save, Who::Lucia, hair) == late, me + (late ? "the save has it" : "the save has nothing of it"));
                t.done(me);
            }
            film = Film::on;
        }
}
void film_line()
{
    if (film != Film::on) return;
    std::printf("---- no picture, but a line\n");
    const uint32_t hair = clothes[0].hair[0];
    { // no picture: the line, and Put on as ever
        Game t("film-line", Who::Lucia);
        t.cam->pose = stage::Pose::Sitting;
        t.open();
        expect(t.until("Stand up to see the preview.", 60) && !t.shows("Drag Lucia"), "she sits: one line says so, and no hint about the mouse");
        picture(t, "film-line");
        t.until("Every change shows on your character right away.", 60);
        t.search("Hair", hex(hair), false);
        t.until("Put on", 20), t.run(.5);
        t.s->key(VK_RETURN); t.s->key(VK_RETURN);
        expect(t.until("On. Save the game to keep it.") && t.on(hair), "Put on works without a picture");
        t.done("line");
    }
}

// ---- Ace itself crashes ---------------------------------------------------------------------------------------------------------------
void crashing()
{
    std::printf("---- a crash of Ace\n");
    const uint32_t hair = clothes[0].hair[0];
    int nth = 0;                       // the file of a crashed Ace stays in use, so each gets its own folder
    struct Place { int where; const char* name; bool action, warned; };
    for (const Place& p : {Place{1, "while drawing", false, false}, Place{1, "while drawing, in the middle of an action", true, false}, Place{4, "while drawing, with a lock in the hand", false, false}, Place{2, "in a key", false, false},
                           Place{3, "in the tick", false, false}, Place{3, "in the tick, in the middle of an action", true, false}, Place{1, "while drawing, after DON'T SAVE", false, true}}) {
        const std::string me = std::string("a crash ") + p.name + ": ";
        {
            const std::string folder = "crash-" + std::to_string(nth++);
            Game t(folder.c_str(), Who::Lucia);
            void (*crash)(int) = nullptr;
            t.s->find(crash, "ace_test_crash");
            soft.size(1920, 1080);
            t.open();
            t.until("Every change shows on your character right away.", 60);
            if (film == Film::on) t.until("Drag Lucia to turn", 20);
            bool wrote = false;
            if (p.action || p.warned) {
                t.search("Hair", hex(hair), false);
                t.until("Put on", 20), t.run(.5);
                t.g.watch = [&](uint64_t h) { wrote = wrote || is_write(h); if (p.warned && h == n::kCopyToRecord) t.g.break_native(n::kGetActive, Bad::Silent); };
                t.s->key(VK_RETURN); t.s->key(VK_RETURN);
                if (p.warned) expect(t.until("DON'T SAVE", 200), me + "there was a warning before");
                else { for (int i = 0; i < 3'000 && !wrote; ++i) t.s->tick(33), Sleep(i % 8 == 0); expect(wrote && !t.on(hair), me + "an action is half done"); }
            }
            const std::string before = crash_in_log();
            crash(p.where);
            if (p.where == 2) t.s->core.dispatch_key(VK_DOWN, true); else if (p.where == 3) t.s->tick(33); else t.s->frame(0, false);
            t.s->tick(33);
            expect(!t.cam || !t.cam->script_cameras(), me + "the camera is back in the next tick");
            const int writes = t.g.writes, held_now = held;
            t.run(1);
            const bool unsafe = p.action || p.warned;
            expect(t.shows(unsafe ? "DON'T SAVE. Ace has stopped working." : "Ace has stopped working and is off.") && t.shows("To use Ace again, close the game and start it again.") && t.shows("Your character may be only half changed. Load your last save.") == unsafe && !t.shows("Clothing"),
                   me + "the menu is gone, and a plain line says that Ace is off" + (unsafe ? ", and not to save" : ""));
            if (p.where == 1 && !p.warned) t.s->shot(shots / (std::string("chain-crash") + (p.action ? "-dont-save" : "") + "-1920x1080.png"));
            t.s->focus(1);
            t.run(20);
            expect(t.g.writes == writes && held - held_now < 60 && flags() == 0, me + "Ace does nothing more, and the game has its controls");
            t.s->core.dispatch_key(VK_HOME, true); t.s->frame();
            expect(soft.calls == 0, me + "Home takes the line away");
            t.s->core.dispatch_key(VK_HOME, true, VISE_KEY_MOD_REPEAT); t.s->frame();
            expect(soft.calls == 0, me + "holding it changes nothing");
            t.s->core.dispatch_key(VK_HOME, true); t.s->frame();
            expect(t.shows("Ace has stopped working"), me + "and brings it back");
            std::string why;
            const bool clean = !t.cam || t.cam->clean(&why);
            expect(clean, me + "nothing of the picture is left on: " + why);
            expect(before.empty() && log_text.find("faulted") == std::string::npos && log_text.find("Ace has crashed ") != std::string::npos && log_text.find("ace-real.asi+") != std::string::npos, me + "vise.log says what happened, and where: " + crash_in_log());
            expect((t.log().find("Ace has crashed ") != std::string::npos), me + "so does ace.log");
            t.g.mistakes.clear(); // natives that were silenced
            const auto start = std::chrono::steady_clock::now();
            t.stop();
            expect(std::chrono::steady_clock::now() - start < std::chrono::seconds(3), me + "the end does not hang");
        }
        log_text.clear();              // this one was meant
    }
    { // the line itself crashes too: then VISE takes Ace out, and that is all
        Game t("crash-twice", Who::Lucia);
        void (*crash)(int) = nullptr;
        t.s->find(crash, "ace_test_crash");
        t.open();
        crash(1), t.s->frame(0, false), t.run(1);
        crash(5), t.s->frame(0, false), t.run(1);
        expect(log_text.find("faulted") != std::string::npos && (!t.cam || !t.cam->script_cameras()) && flags() == 0, "a second crash: VISE takes Ace out, and nothing stays on");
        log_text.clear();
    }
}

// ---- another plugin that changes clothes ---------------------------------------------------------------------------------------------
void not_alone()
{
    std::printf("---- not alone\n");
    for (const auto& [file, name] : {std::pair{L"vanta.asi", "VANTA is here too"}, {L"VantaTrainer.asi", "VANTA is here too"}, {L"ace-facetest.asi", "Ace's face test is here too"}, {L"ace-savetest.asi", "Ace's save test is here too"}}) {
        Game t("beside", Who::Lucia, {}, nullptr, file);
        soft.size(1920, 1080);
        t.open();
        expect(t.until(name, 30) && t.until("storage places free on Lucia", 60) && t.shows("Ace only looks"), std::string(name) + ": it says so, and still shows the look");
        if (std::wstring_view(file) == L"vanta.asi") picture(t, "vanta");
        for (const char* tab : {"Clothing", "Hair", "Tattoos", "Body", "Nails", "Other", "People"}) {
            t.s->click_text(tab);
            t.run(.5);
            for (int stop = 0; stop < 34; ++stop) { t.s->key(VK_TAB); if (stop % 2) t.s->key(VK_RETURN); t.run(.2); }
        }
        t.s->click_text("Lucia");
        t.search("Clothing", hex(clothes[0].extras[0]), true);
        expect(!t.s->lit("Put on"), std::string(name) + ": Put on is grey");
        expect(t.s->click_text("Put on") && t.until("changes nothing until it is gone. Take it", 10), std::string(name) + ": Put on is refused with the reason");
        t.run(3);
        t.search("People", "s_f_y_aa_dancernine1nine_00_face5", true);
        expect(t.s->click_text("Become this person"), std::string(name) + ": a person is tried too");
        t.run(5);
        t.s->click_text("Custom hash"), t.s->frames(5);
        enter_hash(*t.s, hex(clothes[0].extras[1]));
        t.until("This is the right part for it.", 20), t.s->frames(5);
        expect(t.s->click_text("Put on"), std::string(name) + ": a custom hash too");
        t.run(3);
        t.s->click_text("Body"), t.s->click_text("Sliders"), t.s->frames(5);
        t.s->click(40 + 19 + 138 + 120, 282 + 92 + 18); // a slider
        t.run(3);
        ace::codes::Outfit code{ace::codes::Character::lucia, 0xcbe62f7c, 0, {{clothes[0].extras[0], Kit{clothes[0].extras[0]}.state}}};
        t.s->click(300, 819);
        t.s->set_clipboard(ace::codes::write_outfit_code(code).value().c_str());
        t.s->key('V', VISE_KEY_MOD_CTRL), t.s->frames(10), t.s->key(VK_RETURN);
        expect(t.until("What is in this code", 20), std::string(name) + ": a code can still be read");
        t.s->key(VK_RETURN);
        t.run(20);
        expect(t.g.writes == 0 && alike(t.now(), t.first) && t.g.made == 0, std::string(name) + ": nothing was changed, whatever was pressed");
        expect(t.log().find("here too") != std::string::npos, "and the log says why");
        t.done(name);
    }
    { // it comes while Ace is running
        Game t("late", Who::Lucia);
        t.open();
        t.until("Every change shows on your character right away.", 60);
        std::ofstream(t.folder / "vanta.asi") << "x";
        t.run(3);
        const int writes = t.g.writes;
        t.search("Clothing", hex(clothes[0].extras[0]), true);
        expect(t.s->click_text("Put on"), "Put on is pressed");
        t.run(5);
        expect(t.shows("VANTA is here too") && t.g.writes == writes, "VANTA comes later: Ace stops changing things");
        t.done("late");
    }
}

void files_and_log()
{
    std::printf("---- files and log\n");
    {
        Game t("files", Who::Lucia, {}, "open_key = 36\nhidden_people = on\n");
        t.run(5);
        expect(t.log().find("hidden people are allowed") != std::string::npos, "the switch in ace.ini is read");
        t.stop();
        std::set<std::wstring> found;
        for (const auto& f : fs::directory_iterator(t.folder)) found.insert(f.path().filename().wstring());
        expect(found == std::set<std::wstring>{L"ace-real.asi", L"ace-items.bin", L"ace-hash.bin", L"ace-patterns.bin", L"ace.ini", L"ace.log", L"ace-files"}, "beside the plugin: only ace.log and the folder ace-files are new");
        const std::string log = t.log();
        expect(log.find(":\\") == std::string::npos && log.find("Users") == std::string::npos, "no folder of this PC is in the log");
        expect(log.find("======== Ace ") != std::string::npos && log.find("game build") != std::string::npos && log.find("ends") != std::string::npos, "version, game build, start and end are");
        t.start(); // for the destructor
    }
    const fs::path file = work / "limit.log", old = work / "limit-old.log";
    fs::remove(file), fs::remove(old);
    {
        ace::Log log;
        log.open(file, 20'000);
        for (int i = 0; i < 5'000; ++i) log.write("line " + std::to_string(i));
        for (int i = 0; i < 5'000; ++i) log.write("the same");
        log.write("last");
    }
    std::ifstream in(file, std::ios::binary);
    const std::string all{std::istreambuf_iterator<char>(in), {}};
    expect(fs::file_size(file) <= 20'000 && fs::file_size(old) <= 20'000 && all.find("last") != std::string::npos && all.find("4999 more times") != std::string::npos, "the log never grows over its limit, and repeats are counted");
    expect(ace::without_folders("not written: \"C:\\Users\\Some Body\\GTA\\ace-files\\x.txt\" (disk full)") == "not written: \"...\\x.txt\" (disk full)" && ace::without_folders("ratio 1:2, 12:30:11") == "ratio 1:2, 12:30:11", "folders are cut out of a line: " + ace::without_folders("C:\\Users\\Some Body\\x.txt"));
}

// A crash of the test program itself says where: module + offset, for the linker's map file
LONG WINAPI crashed(EXCEPTION_POINTERS* e)
{
    void* at[24]{};
    std::printf("CRASH %08lx in thread %lu\n", e->ExceptionRecord->ExceptionCode, GetCurrentThreadId());
    at[0] = e->ExceptionRecord->ExceptionAddress;
    CaptureStackBackTrace(0, 22, at + 1, nullptr);
    for (void* a : at) {
        HMODULE m = nullptr;
        char name[MAX_PATH]{};
        if (!a || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(a), &m)) continue;
        GetModuleFileNameA(m, name, MAX_PATH);
        const char* file = std::strrchr(name, '\\');
        std::printf("  %s+%llx\n", file ? file + 1 : name, static_cast<unsigned long long>(static_cast<char*>(a) - reinterpret_cast<char*>(m)));
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
// ---- the player's own tattoos and another face, from the first press to the loaded save ---------------------------------------
void own_tattoos(Who w)
{
    const std::string me = w == Who::Lucia ? "own tattoos, Lucia: " : "own tattoos, Jason: ";
    std::printf("---- %s\n", me.c_str());
    // two that her list has under the face by Save Garage's table, one on the arm, one on the face
    std::vector<uint32_t> on{0xcb2d9dcc, 0xec17d8c8};
    uint32_t cheek = 0;
    const ace::actions::Pieces rules(table, &items_index);
    for (const std::string_view name : {"Tattoo, left forearm", "Tattoo, left cheek"}) for (uint32_t i = 0; i < items_index.size(); ++i)
        if (const auto it = items_index.at(i); it.kind_name == "Other tattoos" && it.name.starts_with(name) && !table.is_own(w, it.id) && rules.pick(w, it.id).ok()) { on.push_back(it.id); if (name.ends_with("cheek")) cheek = it.id; break; }
    expect(on.size() == 4 && cheek, me + "found the tattoos to try");
    const char* person = w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : "a_m_m_acebeverlysands_01";
    for (const auto& p : people()) if (w == Who::Jason && p.who == w && p.face.count && p.model_key && p.kind == ace::swap::PersonKind::People && !p.has(ace::swap::kPRecipe) && rules.offered(p)) { person = p.id; break; }
    Game t(w == Who::Lucia ? "own-tattoos-lucia" : "own-tattoos-jason", w, [&](World& g) { for (const uint32_t k : on) g.pinned.insert(k); });
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    for (const uint32_t k : on) {
        t.search("Tattoos", hex(k), true);
        t.s->click_text("Put on");
        if (t.quiet_until("One question first", 2)) { t.run(.5); t.s->frame(); t.s->click_text("Go on"); }
        expect(t.until("On. Save the game to keep it.") && t.on(k), me + hex(k) + " goes on");
    }
    t.save(), t.until("Saved.", 20);
    const State before = t.now();
    t.search("People", person, true);
    for (const char* tick : {"Body and skin", "Clothes"}) t.s->click_text(tick), t.s->frames(3); // the face and the hair are left
    for (const bool yes : {false, true}) {
        t.s->click_text("Become this person");
        expect(t.until("One question first", 60) && t.shows("This also takes off Tattoo, left cheek") && t.shows("Undo brings it back.") && !t.shows("forearm"), me + "it asks about the one on the cheek, and about no other");
        if (!yes) picture(t, w == Who::Lucia ? "own-tattoo-lucia" : "own-tattoo-jason");
        t.run(.5), Sleep(400), t.s->frame(), t.s->click_text(yes ? "Go on" : "Stop"); // a new card takes no press at once
        if (!yes) expect(t.until("Nothing was changed.", 20) && alike(t.now(), before), me + "Stop: nothing was changed");
    }
    expect(t.until("Save the game to keep it.", 200), me + "becomes the person, face and hair");
    if (t.shows("Good to know")) t.s->key(VK_RETURN);
    for (const uint32_t k : on) expect(t.on(k) == (k != cheek), me + hex(k) + (k == cheek ? " went, as it said" : " is still on"));
    t.save();
    expect(t.until("Saved.", 20), me + "saved");
    const State look = t.now();
    t.restart(t.g.last_save); t.run(45);
    expect(alike(t.now(), look), me + "and all of it is there after a start of the game");
    t.open();
    t.s->click_text("People");
    expect(t.until("Undo: ", 60), me + "Undo is there");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.", 200) && alike(t.now(), before), me + "and gives exactly the look from before, with the cheek");
    t.done("own-tattoos");
}

// The page Nails: fingers and toes, colors, two lengths on one card, and what goes on the pretend Lucia really is there after a load
void nails_page()
{
    std::printf("---- nails\n");
    constexpr uint32_t natural = 0x70dae552, gel = 0x66dfcb73, gel_short = 0x76730b25, toes = 0x3817d577; // Black Gel, medium and short; pink toenails
    Game t("nails", Who::Lucia, [&](World& g) { for (uint32_t k : {natural, gel, gel_short, toes}) g.pinned.insert(k); for (const uint32_t slot : look_records(g.state(Who::Lucia))) if (auto& l = g.record(Who::Lucia, slot); !has(l, natural)) l.push_back({natural}); if (!has(g.body(), natural)) g.body().push_back({natural}); });
    soft.size(1920, 1080);
    t.run(20), t.open();
    const auto card = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    expect(t.until("Every change shows on your character right away.", 90), "it is ready");
    const auto view = [&](const char* name, std::initializer_list<const char*> clicks) { for (const char* c : clicks) t.s->click_text(c), t.s->frames(6), t.run(.3); t.s->frames(10); picture(t, std::string("nails-") + name); };
    view("all", {"Nails"});
    expect(t.shows("Fingernails") && t.shows("Toenails"), "both lists are there");
    view("fingers", {"Fingernails"});
    view("toes", {"Toenails"});
    t.search("Nails", "black gel", true);
    t.s->frames(10), picture(t, "nails-black-gel");
    expect(t.shows("Black Gel, short nails") || t.shows("Black Gel, medium nails"), "the length is in the name");
    expect(t.shows("Gloves hide them."), "and that gloves hide them");
    t.search("Nails", "french", true);
    expect(t.shows("French Manicure"), "the designs are found by their words");
    t.search("Nails", "animal print", true);
    t.s->frames(10), picture(t, "nails-animal-print");
    expect(t.shows("Tiger"), "and by their family");
    t.search("Nails", "0x9f19614c", true);
    t.s->frames(10), picture(t, "nails-one-color");
    t.search("Nails", hex(gel), true);
    t.s->click_text("Put on");
    expect(t.until("so check this after loading: Black Gel, medium nails.", 40) && !t.shows("be gone after") && t.on(gel) && t.on(natural), "salon polish on the fingers, natural toes, and no promise that it saves"), card();
    picture(t, "nails-on");
    t.search("Nails", hex(toes), true);
    expect(t.shows("Closed shoes and socks hide them."), "that shoes hide them is on the card");
    t.s->click_text("Put on");
    expect(t.until("so check this after loading: Black Gel, medium nails.", 40) && t.on(toes) && t.on(gel) && !t.on(natural), "toes on, the fingers stay"), card();
    picture(t, "nails-toes-on");
    const State look = t.now();
    t.save();
    expect(t.until("Saved, except Black Gel, medium nails.", 20) && t.shows("so check after loading.") && !t.shows("be gone after"), "saved, and the salon polish is named: one stayed, and that is no promise");
    t.restart(t.g.last_save), t.run(45);
    expect(alike(t.now(), look) && has(t.g.body(), gel) && has(t.g.body(), toes), "both are there after a start of the game");
    t.open();
    t.search("Nails", hex(toes), true);
    t.s->frames(20), t.run(1);
    t.s->click_text("Take off");
    t.run(4);
    expect(!t.on(toes) && t.on(natural) && t.on(gel), "taken off: the natural toenails are back, the fingers stay");
    t.done("nails");
}

// What a card says is true (LABEL-1, G3, FACE-1): a test in the game beats the storage place, nothing sends the player to the page
// Wearing for a piece that stays on there, and only the face is said to be somebody's when only the face is
void true_words(Who w)
{
    const bool her = w == Who::Lucia;
    const std::string me = her ? "true words, Lucia: " : "true words, Jason: ", name = her ? "Lucia" : "Jason";
    std::printf("---- %s\n", me.c_str());
    constexpr uint32_t kOffOnce = 0x00635cf8; // stored and complete, and off after a restart of the real game
    const uint32_t cap = clothes[static_cast<int>(w)].caps.at(0);
    constexpr uint32_t kGloves = 0x0546f11a, kMark = 0x00ba910b; // Ace knows no way to load these
    const uint32_t kMasks = her ? 0x00225026 : 0x00160ebe;
    Game t(her ? "words-lucia" : "words-jason", w, [&](World& g) { for (const uint32_t k : {kOffOnce, cap, kGloves, kMark, kMasks}) g.pinned.insert(k); });
    soft.size(1920, 1080);
    t.open();
    t.until("Every change shows on your character right away.", 60);
    const auto button = [&](const char* what) { return t.reads(what) ? t.s->lit(what) ? 2 : 1 : 0; }; // 0: another word, 1: dull, 2: it can be pressed
    const auto ok = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); t.look(1); };
    const auto one = [&](const char* tab, uint32_t kit, const char* found) {
        t.s->click_text(tab), t.s->click(300, 360), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->type(hex(kit).c_str());
        const bool there = t.quiet_until(found, 8);
        t.look(.6);
        return there;
    };
    const auto by_hash = [&](uint32_t kit) { t.s->click_text("People"), t.s->click_text("Custom hash"), t.s->frames(5), enter_hash(*t.s, hex(kit)), t.look(1.5); return t.s->about_piece(); };
    // LABEL-1
    expect(one("Tattoos", kOffOnce, "1 result"), me + "the tattoo of the test is in the list");
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.", 60) && t.on(kOffOnce), me + "it goes on");
    ok();
    const auto honest = [](const std::string& text) { return text.find("not tested in the game yet") == std::string::npos && text.find("off after a restart") != std::string::npos; };
    std::string text = t.s->about_piece();
    std::replace(text.begin(), text.end(), '\n', ' ');
    expect(honest(text), me + "LABEL-1, the card once it is stored: " + text);
    picture(t, her ? "words-tattoo-lucia" : "words-tattoo-jason");
    text = by_hash(kOffOnce);
    std::replace(text.begin(), text.end(), '\n', ' ');
    expect(honest(text) || text.find("It is on already.") != std::string::npos, me + "LABEL-1, the page Custom hash: " + text);
    // LAST-2: a piece that only goes on while the game has it ready. LAST-3: one that may look wrong after a reload
    for (const auto& [tab, kit, says] : her ? std::vector<std::tuple<const char*, uint32_t, const char*>>{{"Clothing", kGloves, "Without a storage place it was gone after a reload."}, {"Clothing", kMasks, "It has its storage place. It may look wrong after a reload."}}
                                            : std::vector<std::tuple<const char*, uint32_t, const char*>>{{"Tattoos", kMark, "it may be gone after a restart. Not tested yet."}, {"Clothing", kMasks, "It has its storage place. It may look wrong after a reload."}}) {
        expect(one(tab, kit, "1 result"), me + "LAST-2, " + hex(kit) + ": in the list");
        t.s->click_text("Put on");
        if (t.quiet_until("One question first", 2)) t.run(.5), Sleep(400), t.s->frame(), t.s->click_text("Go on");
        expect(t.until("Save the game to keep it.", 60) && t.on(kit), me + "LAST-2, " + hex(kit) + ": it goes on");
        ok(), (void)one(tab, kit, "1 result");
        text = t.s->about_piece();
        std::replace(text.begin(), text.end(), '\n', ' ');
        const auto places = t.now().places;
        expect(std::find(places.begin(), places.end(), kit) != places.end(), me + "LAST-2, " + hex(kit) + ": it has a storage place");
        expect(text.find(says) != std::string::npos && text.find("can't put this on") == std::string::npos && text.find("It needs a storage place") == std::string::npos, me + "LAST-2, " + hex(kit) + ", the card once it is stored: " + text);
    }
    // G3-1 and G3-3: everything that is on, and what the page Wearing does with it
    int own = 0;
    for (const Kit k : KitList(t.g.body())) {
        const int64_t row = items_index.find(k.id);
        if (row < 0) continue;
        const auto tab = items_index.at(static_cast<uint32_t>(row)).tab;
        if (!one(tab == ace::items::Tab::clothing ? "Clothing" : tab == ace::items::Tab::hair ? "Hair" : tab == ace::items::Tab::tattoos ? "Tattoos" : tab == ace::items::Tab::body ? "Body" : tab == ace::items::Tab::nails ? "Nails" : "Other", k.id, "1 result")) continue;
        text = t.s->about_piece();
        std::replace(text.begin(), text.end(), '\n', ' ');
        const bool sends = text.find("The Wearing page can take it off") != std::string::npos, is_on = button("It is on") == 1, ours = button("Take off") == 2;
        expect(is_on || ours, me + "G3-3, " + hex(k.id) + ": the card knows that it is on: " + text);
        expect(text.find("Can't put on") == std::string::npos, me + "G3-3, " + hex(k.id) + ": and does not say that it can't: " + text);
        if (!one("Wearing", k.id, "1 thing on")) continue;
        const bool can = button("Take off") == 2;
        if (is_on) expect(sends ? can : !can || text.find("It is on already.") == std::string::npos, me + "G3-1, " + hex(k.id) + ": the card sends to the page Wearing just when that can take it off: " + text);
        own += is_on && !can;
    }
    expect(own >= 10, me + "G3-1: the body's own pieces were looked at: " + std::to_string(own));
    for (const Kit k : KitList(t.g.body())) if (role_of(w, k.id) == Role::Eyes) {
        expect(one("Body", k.id, "1 result") && t.shows("Eyes can't come off."), me + "G3-1: the card of the eyes says why they stay");
        picture(t, her ? "words-eyes-lucia" : "words-eyes-jason");
        t.s->click_text("It is on"), t.look(.5);
        expect(!t.shows("The Wearing page can take it off"), me + "G3-1: and so does the line below");
    }
    // G3-2: a hat out of the items menu
    (void)by_hash(cap);
    expect(button("Put on") == 2, me + "G3-2: a hat that is off can go on by its hash");
    t.g.body().push_back({cap}), t.run(3);
    text = by_hash(cap);
    expect(button("It is on") == 1 && button("Put on") == 0 && text.find("It is on already.") != std::string::npos, me + "G3-2: the page Custom hash knows that the hat is on: " + text);
    picture(t, her ? "words-hat-lucia" : "words-hat-jason");
    std::erase_if(t.g.body(), [&](Kit k) { return k.id == cap; }), t.run(3);
    (void)by_hash(cap);
    expect(button("Put on") == 2, me + "G3-2: and that it is off again");
    // FACE-1
    if (her) {
        t.search("People", "cm_k6", true), t.look(1);
        t.s->click_text("Hair#2"), t.look(.5); // the tick, not the tab
        t.s->click_text("Become this person");
        if (t.quiet_until("One question first", 20)) t.run(.5), Sleep(400), t.s->frame(), t.s->click_text("Go on");
        const bool went = t.until("Save the game to keep it.", 200);
        ok(), t.look(2);
        int styles = 0;
        for (const Kit k : t.g.body()) styles += role_of(w, k.id) == Role::Hair;
        expect(went && styles, me + "FACE-1: another face with her own hair");
        expect(t.shows("has the face of") && !t.shows("looks like") && t.shows("The face is on"), me + "FACE-1: and the page says only that");
        picture(t, "words-face-lucia");
    }
    t.done("true-words");
}

// The real menu draws all of a long question and all of a long note, up to the last word
void long_texts(Who w)
{
    const std::string me = w == Who::Lucia ? "long texts, Lucia: " : "long texts, Jason: ";
    std::printf("---- %s\n", me.c_str());
    Game t(w == Who::Lucia ? "long-lucia" : "long-jason", w, [&](World& g) { // three places are left. With none Ace asks nothing: the head has to have one
        for (std::size_t i = 2; i < 22; ++i) if (auto& p = g.chars[static_cast<int>(w)].places[i]; !p && i % 7) p = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u;
    });
    t.run(40);                 // until the game has loaded its outfits
    const State before = t.now();
    for (const auto& [wide, high] : {std::pair{1920, 1080}, {1280, 720}}) {
        const std::string at = me + std::to_string(high) + ": ";
        t.open();
        for (const char* person : w == Who::Lucia ? std::vector{"cecilia_richardson", "cellerica_lauren", "nicole"} : std::vector{"amb_race_organizer", "beau_carson", "gustavo_herrera"}) {
            soft.size(wide, high), t.s->frames(2), t.s->mouse_to_corner();
            t.search("People", person, true);
            t.s->click_text("Become this person");
            expect(t.until("One question first", 60) && t.shows("not stay") && t.shows("be gone after the next load.") && t.shows("Go on?"), at + "all of the question about " + person + " is there");
            if (high == 720) picture(t, std::string("long-question-") + person);
            t.run(.5), Sleep(400), t.s->frame(), t.s->click_text("Stop");
            expect(t.until("Nothing was changed.", 20) && alike(t.now(), before), at + "Stop: nothing was changed");
        }
        soft.size(wide, high), t.s->frames(2), t.s->mouse_to_corner();
        t.s->click_text("People"), t.s->click_text("Custom hash"), t.s->frames(5);
        enter_hash(*t.s, "1b4b890a");
        expect(t.until("Ace can load the same drawing: search for 0x99D0B853.", 20) && t.shows("Its strength may differ."), at + "the look-alike of a piece Ace can't load is there with all of its hash");
        if (high == 720) picture(t, w == Who::Lucia ? "long-note-lucia" : "long-note-jason");
        t.s->key(VK_HOME), t.run(1);
    }
    soft.size(1920, 1080);
    t.done("long-texts");
}

// The page Colors: a skin tone on the own look and on somebody else's, through a save and a restart, and back. Lucia by keyboard, Jason by mouse
constexpr struct { uint32_t kit, rgb; } kTones[] = {
#include "../src/skin_tones.inc"
};
void colors(Who w)
{
    const bool her = w == Who::Lucia;
    const std::string me = her ? "Lucia: " : "Jason: ", name = her ? "lucia" : "jason";
    std::printf("---- skin tone and eye color, %s\n", name.c_str());
    const auto is_tone = [](uint32_t k) { return table.layer(k).id == 0x2b7f9bc8; };
    const auto number_of = [](uint32_t k) { for (int i = 0; i < static_cast<int>(std::size(kTones)); ++i) if (kTones[i].kit == k) return i + 1; return 0; };
    const ace::actions::Pieces rules(table, &items_index);
    const Person* person = nullptr;
    uint32_t theirs = 0;
    std::ptrdiff_t least = 99; // storage places: with more than there are, something is gone after the restart
    const auto places = [&](const Person& p) { std::ptrdiff_t n = 0; for (const auto* l : {&p.face, &p.hair, &p.body}) for (const Kit k : ace::swap::kits(*l)) n += ace::swap::needs_place(w, k.id); return n; };
    for (const auto& p : people()) if (p.who == w && p.model_key && p.kind != ace::swap::PersonKind::Own && !p.has(ace::swap::kPRecipe) && !p.has(ace::swap::kPRawWorn) && rules.offered(p))
        for (const Kit k : ace::swap::kits(p.face)) if (is_tone(k.id) && number_of(k.id) && number_of(k.id) != 12 && number_of(k.id) != 30 && k.id != 0x55a08b23 && places(p) < least) person = &p, theirs = k.id, least = places(p);
    expect(person != nullptr, me + "somebody has a tone that is on the page");
    if (!person) return;
    Game t(("colors-" + name).c_str(), w, [&](World& g) { for (const auto& k : kTones) g.pinned.insert(k.kit); });
    soft.size(1920, 1080);
    t.run(20), t.open();
    expect(t.until("Every change shows on your character right away.", 90), me + "it is ready");
    const auto card = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    const auto page = [&] { t.s->click_text("Body"), t.s->frames(20), t.run(1), t.s->click_text("Colors"), t.s->frames(5), t.run(1); };
    const auto choose = [&](int n) { // a square, 0: "Normal"
        const float x = n ? 59 + static_cast<float>((n - 1) % 11) * 62.4f + 27 : 175, y = n ? 384 + static_cast<float>((n - 1) / 11) * 58 + 25 : 353;
        if (!her) return t.s->click(x, y);
        for (int i = 0; i < 60 && !t.shows("Normal tone"); ++i) t.s->key(VK_LEFT); // to "Normal", and from there
        if (n) for (int i = 0; i < 1 + (n - 1) / 11; ++i) t.s->key(VK_DOWN);
        if (n) for (int i = 0; i < (n - 1) % 11; ++i) t.s->key(VK_RIGHT);
    };
    const auto go = [&] { if (her) t.s->key(VK_RETURN); else t.s->click_text("Put on"); };
    const auto goes_on = [&](const std::string& what) { // with a sentence at the end, whatever else it has to say about the look
        t.s->frames(3), t.run(.6), go();
        for (int i = 0; i < 200 && !t.shows("Good to know") && !t.reads("It is on"); ++i) t.run(.2);
        card();
        expect(t.quiet_until("It is on", 5), me + what + " goes on");
        t.run(1);
    };
    const auto only = [&](uint32_t kit, const std::string& what) {
        const State s = t.now();
        for (const Record& r : s.records) if (r.slot != kWornRecord) { // the clothes: they need not have one
            std::vector<uint32_t> l;
            for (const Kit k : r.kits) if (is_tone(k.id)) l.push_back(k.id);
            if (std::any_of(r.kits.begin(), r.kits.end(), [&](Kit k) { return ace::swap::role_of(w, k.id) == ace::swap::Role::Head; })) expect(kit ? l == std::vector{kit} : l.empty(), me + what + ": outfit " + hex(r.slot) + " has exactly this tone" + (l.empty() ? ", not none" : ", not " + hex(l[0])));
        }
        expect(kit ? has(t.g.body(), kit) : std::none_of(t.g.body().begin(), t.g.body().end(), [&](Kit k) { return is_tone(k.id); }), me + what + ": the character shows it");
    };
    const uint32_t own = her ? 0 : 0x55a08b23;
    t.s->click_text("Body"), t.s->click_text("Colors"), t.s->frames(5), t.run(1); // before the list is there: the arrow keys belong to the colors all the same
    expect(t.until(her ? "Normal tone" : "Normal tone (5)", 10) && t.until("It is on", 10) && t.shows("Eye color"), me + "it opens with what is on");
    if (her) expect(t.shows("Lucia has no extra skin tone."), me + "and says that she has none");
    only(own, "at the start");
    picture(t, "colors-" + name + "-own");
    choose(30);
    t.s->frames(3), t.run(.6);
    expect(t.shows("Skin tone 30") && t.reads("Put on") && t.shows("Copy hash") && t.shows("Untested") && t.shows("this needs 1"), me + "a tone is chosen, and says if it saves: " + t.screen().substr(0, 900));
    expect(alike(t.now(), t.first), me + "choosing changes nothing");
    picture(t, "colors-" + name + "-chosen");
    goes_on("the 30th");
    only(kTones[29].kit, "the 30th");
    expect(t.until("It is on", 10) && t.shows("Undo: Skin tone"), me + "says so, and Undo has its name");
    go();
    expect(her ? t.until("It is on already.", 10) : t.reads("It is on"), me + "once is enough");
    t.save();
    expect(t.until("Saved.", 20), me + "it is saved");
    const State saved = t.now();
    t.restart(t.g.last_save);
    t.run(20), t.open();
    expect(alike(saved, t.now()), me + "after a restart all is as it was saved");
    page();
    expect(t.until("Skin tone 30", 20) && t.until("It is on", 10), me + "and the page opens with it");
    only(kTones[29].kit, "after a restart");
    picture(t, "colors-" + name + "-on");
    choose(0);
    goes_on("the normal one");
    only(own, "normal");
    expect(alike(t.first, t.now()), me + "exactly the look from the start");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.", 60), me + "Undo"), t.run(1), only(kTones[29].kit, "Undo");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    t.run(6), only(own, "Undo twice");
    choose(12), goes_on("one that needs no place");
    only(kTones[11].kit, "one that needs no place");
    expect(!t.shows("this needs"), me + "nothing is needed any more");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    t.run(6), only(own, "Undo again");

    // on somebody else
    t.s->click_text("People"), t.s->click(300, 360), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->type(person->id);
    t.until("What to change", 20), t.s->frames(20), t.run(1);
    t.s->frame();
    t.s->click_text("Become this person");
    if (t.quiet_until("One question first", 3)) { t.run(.5); Sleep(400); t.s->frame(); t.s->click_text("Go on"); }
    expect(t.quiet_until("Undo: " + std::string(person->name).substr(0, 5), 200), me + "somebody else"), t.run(1), card();
    t.run(1), only(theirs, "somebody else");
    const State look = t.now();
    page();
    expect(t.until("Normal tone (" + std::to_string(number_of(theirs)) + ")", 10) && t.shows("belongs to this look"), me + "the normal one is the one of this person");
    choose(12);
    goes_on("another tone on somebody else");
    only(kTones[11].kit, "on somebody else");
    picture(t, "colors-" + name + "-person");
    t.save();
    t.restart(t.g.last_save);
    t.run(20), t.open(), page();
    expect(t.until("Skin tone 12", 20) && t.until("It is on", 10), me + "still on after a restart");
    only(kTones[11].kit, "on somebody else after a restart");
    choose(0);
    goes_on("their own again");
    only(theirs, "their own again");
    expect(alike(look, t.now()), me + "exactly their look");

    if (her) { // Vicki with all her clothes: more pieces than places. This game has no plain underwear ready, and a tone must not be refused for that
        t.s->click_text("People"), t.s->click(300, 360), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->type("vicki");
        t.until("What to change", 20), t.s->frames(20), t.run(1);
        t.s->click_text("Become this person");
        if (t.quiet_until("One question first", 3)) { t.run(.5); Sleep(400); t.s->frame(); t.s->click_text("Go on"); }
        expect(t.quiet_until("Undo: Vicki", 200), me + "Vicki, dressed"), t.run(1), card();
        page(), choose(12);
        goes_on("another tone on Vicki, dressed");
        only(kTones[11].kit, "on Vicki, dressed");
        expect(t.log().find("Couldn't load") == std::string::npos, me + "and nothing was refused");
    }
    t.done("colors-" + name);
}

// "Match body to head": the button on the Body page and beside the name on the People page, and the tick when only the face is taken
void match_body(Who w)
{
    const bool her = w == Who::Lucia;
    const std::string me = her ? "Lucia: " : "Jason: ", name = her ? "lucia" : "jason";
    std::printf("---- match body to head, %s\n", name.c_str());
    // the head of Dancer Nine1Nine; and one of the other skin for Jason
    const uint32_t head = her ? 0x8af697f2 : 0x6169252e, upper = her ? 0x806b7d17 : 0x3cd54088, lower = her ? 0x2d338191 : 0x0eafad52, own[] = {her ? 0x492eee75u : 0xb9bab173u, her ? 0x07d27af3u : 0x25789079u};
    const ace::actions::Pieces rules(table, &items_index);
    const Person* person = nullptr;
    for (const auto& p : people()) if (!person && p.who == w && p.model_key && p.kind == ace::swap::PersonKind::People && !p.has(ace::swap::kPRecipe) && !p.has(ace::swap::kPRawWorn) && rules.offered(p) && has(ace::swap::kits(p.face), head)) person = &p;
    expect(person != nullptr, me + "somebody brings the head");
    if (!person) return;
    Game t(("match-" + name).c_str(), w, [&](World& g) { for (const uint32_t k : {upper, lower}) g.pinned.insert(k); });
    soft.size(1920, 1080);
    t.run(20), t.open();
    const auto card = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    const auto yes = [&] { if (t.quiet_until("One question first", 3)) { t.run(.5); Sleep(400); t.s->frame(); t.s->click_text("Go on"); } };
    const auto by_filters = [&] { t.s->click_text("Body"), t.s->frames(20), t.run(.5), t.s->click_text("Match body to head"); }; // the one beside the filters
    expect(t.until("Every change shows on your character right away.", 90), me + "it is ready");
    // the last text with these words: "Hair" is also a page
    const auto click_tick = [&](const std::string& what) {
        t.s->frame();
        for (std::size_t i = soft.texts.size(); i-- > 0;)
            if (soft.texts[i].s == what) return t.s->click((soft.texts[i].x - (static_cast<float>(soft.w) - 1600 * t.s->k()) * .5f) / t.s->k() + 8, soft.texts[i].y / t.s->k() + 8);
    };
    const auto choose = [&] { // the person, with the face alone
        t.s->click_text("People"), t.s->click(300, 360), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->type(person->id);
        t.until("What to change", 20), t.s->frames(20), t.run(1);
        expect(t.shows(person->name), me + "the person is there");
        for (const char* tick : {"Hair", "Body and skin", "Clothes"}) if (!t.shows(std::string(tick) + ": not in this look")) {
            if (std::string(tick) == "Body and skin") expect(t.shows("Match body to head: no need"), me + "with the body of the person there is nothing to match");
            click_tick(tick);
        }
        expect(!t.shows("Match body to head: "), me + "with the face alone it can be ticked");
    };
    const auto body_page = [&] { t.s->click_text("Body"); t.s->frames(6), t.run(.5); t.s->click_text("Sliders"), t.s->frames(6), t.run(.5); };
    body_page();
    expect(t.shows("The body already matches the head."), me + "with the own head there is nothing to do");
    picture(t, "match-" + name + "-own");
    t.s->click_text("Match body to head"), t.run(3);
    expect(t.on(own[0]) && t.on(own[1]) && !t.shows("Undo: "), me + "and the gray button does nothing");

    // only the face, then the button on the Body page
    choose();
    picture(t, "match-" + name + "-tick");
    t.s->click_text("Become this person"), yes();
    expect(t.until("Save the game to keep it.", 200) && t.on(head) && t.on(own[0]), me + "the face is on, the body as before: the tick is off by default"), card();
    t.run(1), t.s->frames(6);
    picture(t, "match-" + name + "-people");
    t.s->click_text("Body"), t.s->frames(20), t.run(1);
    expect(t.shows("Match body to head") && t.shows("Can put on now"), me + "the button is on the page that Body opens with");
    picture(t, "match-" + name + "-body");
    body_page();
    picture(t, "match-" + name + "-ready");
    expect(her || t.shows("The muscles can look a little different."), me + "says before what will not be the same");
    const State face = t.now();
    if (her) t.s->click_text("Match body to head"); else by_filters();
    expect(t.until("Save the game to keep it.", 100) && t.on(upper) && t.on(lower) && !t.on(own[0]) && !t.on(own[1]), me + "the body has the skin of the head"), card();
    t.run(1), body_page();
    expect(t.shows("The body already matches the head.") && t.shows("Undo: Match body to head"), me + "says so, and Undo has its name");
    picture(t, "match-" + name + "-done");
    const State look = t.now();
    t.save();
    expect(t.until("Saved", 20), me + "saved");
    t.restart(t.g.last_save), t.run(45);
    expect(alike(t.now(), look) && has(t.g.body(), upper) && has(t.g.body(), lower), me + "both are there after a start of the game");
    t.open();
    t.s->click_text("People"), t.until("Undo: ", 60);
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.", 200) && alike(t.now(), face), me + "one Undo gives the skin back and leaves the face");
    t.run(1);
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    t.until("Undone.", 100), t.run(4);
    expect(t.on(own[0]) && !t.on(head), me + "the next one the face");

    // the tick: both in one go
    t.s->close(), t.s->open(), t.run(1); // all ticks as they are for a new start
    choose();
    const State before = t.now();
    click_tick("Match body to head"), t.s->frames(6), t.run(1);
    picture(t, "match-" + name + "-ticked");
    t.s->click_text("Become this person"), yes();
    expect(t.until("Save the game to keep it.", 200) && t.on(head) && t.on(upper) && t.on(lower), me + "with the tick the face and the skin go on together"), card();
    t.run(1);
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.", 200) && alike(t.now(), before), me + "and one Undo takes both off");
    t.done("match body");
}
// "Don't switch characters yet": as long as Ace changes the character, in the menu and with the menu closed. Never longer, and not for a question
void stay_put(Who w)
{
    const std::string name = w == Who::Jason ? "Jason" : "Lucia", me = name + ", don't switch yet: ", title = "Don't switch characters yet";
    std::printf("---- don't switch yet, %s\n", name.c_str());
    Game t(("stay-" + name).c_str(), w);
    const Clothes& c = clothes[static_cast<int>(w)];
    soft.size(1920, 1080);
    t.run(3);
    expect(!t.shows(title), me + "nothing with the menu closed and nothing to do");
    t.open();
    expect(t.until("Every change shows on your character right away.", 60) && !t.shows(title), me + "nothing while the player only looks");
    // from the press of the button to the answer. How long was it on the screen, and was it there at the end?
    const auto wait_for = [&](const std::string& end, const char* what) {
        double seen = 0, before = 0, all = 0;
        bool drawn = false, twice = false, with_question = false;
        for (; all < 60; all += .033) {
            const std::string s = t.screen();
            const bool there = s.find(title) != std::string::npos, question = s.find("One question first") != std::string::npos;
            twice = twice || (there && s.find(title) != s.rfind(title));
            if (question) {
                with_question = with_question || there;
                Sleep(400), t.s->frame(), t.s->click_text("Go on");
            }
            if (s.find(end) != std::string::npos || s.find("nobody has tested if it all saves") != std::string::npos) {
                expect(!there, me + what + ": gone together with the message that it is done");
                break;
            }
            if (there) seen += .033; else if (!seen) before = all;
            if (there && !drawn) drawn = true, picture(t, "stay-" + name + "-" + what);
            t.run(.033);
        }
        std::printf("     %s: %.1f s in all, on the screen after %.2f s for %.1f s\n", what, all, before, seen);
        expect(all < 60, me + what + ": it ends");
        expect(!with_question && !twice, me + what + ": not beside a question, and only once");
        if (all > .3) expect(seen > 0 && before < .3, me + what + ": the player is told, and soon");
        return seen > 0;
    };
    bool any = false;
    const auto ok = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    t.search("Clothing", hex(c.extras[0]), true);
    t.until("Put on", 20), t.s->click_text("Put on");
    any = wait_for("On. Save the game to keep it.", "piece") || any, ok();
    expect(t.on(c.extras[0]), me + "the piece is on");
    t.search("People", w == Who::Lucia ? "s_f_x_pg_stripclubdancers_00_face10" : "Wyman", true);
    t.until("Become this person", 20), t.s->click_text("Become this person");
    any = wait_for("Save the game to keep it.", "person") || any, ok();
    expect(any, me + "it was there at least once with the menu open");
    // the same with the menu closed in the middle: there it matters most, only then can the player switch. Ace takes a change back by itself when
    // the menu is closed before it writes anything; later it goes on to the end, and until then the closed screen has to say it
    int taken_back = 0, went_on = 0, told = 0;
    for (int moment = 0; moment < 10; ++moment) {
        if (!t.shows("Copy outfit code")) t.open();
        ok();
        const std::string before = t.screen();
        if (before.find("Undo: ") != std::string::npos) t.s->key('Z', VISE_KEY_MOD_CTRL), t.run(5), ok();
        t.until("Become this person", 60), (void)0;
        const auto answers = [&] { const std::string l = t.log(); return count_in(l, " done: ") + count_in(l, " failed: "); };
        const auto had = answers();
        t.s->click_text("Become this person"), t.run(.2 * moment);
        if (t.shows("One question first")) { Sleep(400), t.s->frame(), t.s->click_text("Go on"); }
        const bool over = answers() != had;
        t.s->close();
        int silent = 0;
        bool seen = false, back = false, on = false;
        for (int i = 0; i < 1000 && !back && !on && !over; ++i) {
            const std::string s = t.screen();
            back = s.find("Nothing was changed") != std::string::npos;
            on = s.find("Save the game to keep it.") != std::string::npos || s.find("nobody has tested if it all saves") != std::string::npos;
            const bool there = s.find(title) != std::string::npos;
            if ((back || on) && there) expect(false, me + "closed: gone together with the answer");
            if (there && !seen) seen = true, picture(t, "stay-" + name + "-closed", true);
            if (!there && !back && !on) ++silent;
            t.run(.033);
        }
        std::printf("     closed after %.1f s: %s, %s, %d frames without it\n", .2 * moment, over ? "over already" : back ? "taken back" : on ? "went on" : "NO ANSWER", seen ? "told" : "not told", silent);
        expect(over || back || on, me + "closed: it ends with an answer");
        expect(silent <= 2, me + "closed: as long as it works the screen says so");
        taken_back += back, went_on += on, told += seen;
    }
    expect(taken_back + went_on > 0, me + "the menu was closed in the middle at least once");
    t.run(12);
    expect(!t.shows(title), me + "and nothing stays behind");
    t.done("don't switch yet");
}

// The tick "No sunburn" on the People page, from a click to a save and a new start
void no_sunburn(Who w)
{
    const bool her = w == Who::Lucia;
    const std::string me = her ? "Lucia: " : "Jason: ", name = her ? "lucia" : "jason";
    std::printf("---- no sunburn, %s\n", name.c_str());
    const auto burnt = [](const KitList& l) { return static_cast<int>(std::count_if(l.begin(), l.end(), [](Kit k) { return ace::swap::is_sunburn(k.id); })); };
    const ace::actions::Pieces rules(table, &items_index);
    const Person *person = nullptr, *other = nullptr, *pale = nullptr; // bring some; brings none
    for (const auto& p : people()) if (p.who == w && p.kind != ace::swap::PersonKind::Own && p.model_key && !p.has(ace::swap::kPRecipe) && !p.has(ace::swap::kPRawWorn) && rules.offered(p) && p.face.count) {
        if (burnt(ace::swap::kits(p.face))) { if (!person && std::string_view(p.id).substr(0, 6) != "story_") person = &p; else other = &p; }
        else if (!pale && p.hair.count) pale = &p;
    }
    expect(person && other && pale, me + "somebody brings sunburn, somebody else too, and somebody none");
    if (!person || !other || !pale) return;
    std::printf("     %s, %s, %s\n", person->name, other->name, pale->name);
    Game t(("sunburn-" + name).c_str(), w);
    soft.size(1920, 1080);
    t.run(20), t.open();
    const auto card = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    const auto yes = [&] { if (t.quiet_until("One question first", 3)) { t.run(.5); Sleep(400); t.s->frame(); t.s->click_text("Go on"); } };
    const auto choose = [&](const Person& p) {
        t.s->click_text("People"), t.s->click(300, 360), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->type(p.id);
        t.until("What to change", 20), t.s->frames(20), t.run(1);
        expect(t.shows(p.name), me + p.name + " is there");
    };
    const auto is_on = [&] { return t.until("Save the game to keep it.", 60) || t.shows("On, but nobody has tested if it all saves."); }; // some skin tones are not known to stay
    const auto look = [&] { return t.now().find(ace::swap::kBaseLook)->kits; };
    expect(t.until("Every change shows on your character right away.", 90), me + "it is ready");
    const int own = burnt(look());
    expect(own > 0, me + "the own face has some");

    // off by default: as before
    const State first = t.now();
    choose(*person);
    expect(t.shows("No sunburn") && !t.shows("No sunburn: "), me + "the tick is there and can be used");
    picture(t, "sunburn-" + name + "-tick");
    t.s->click_text("Become this person"), yes();
    expect(is_on() && burnt(t.g.body()) > 0, me + "without the tick the sunburn is on"), card();
    t.run(1), t.s->frames(6);
    const State red = t.now();
    std::set<uint32_t> others; for (Kit k : t.g.body()) if (!ace::swap::is_sunburn(k.id)) others.insert(k.id);

    const auto code = [&] { t.s->set_clipboard("none"), t.s->click_text("Copy outfit code"), t.s->frames(6), t.run(1); return std::string(t.s->copied()); };
    const std::string red_code = code();
    expect(red_code.size() > 10, me + "an outfit code: " + red_code);

    // the same person again, with the tick
    t.s->click_text("No sunburn"), t.s->frames(6), t.run(1);
    picture(t, "sunburn-" + name + "-ticked");
    t.s->click_text("Change again"), yes();
    expect(is_on() && !burnt(t.g.body()) && !burnt(look()), me + "with the tick it is off"), card();
    t.run(1), t.s->frames(6);
    { std::set<uint32_t> l; for (Kit k : t.g.body()) l.insert(k.id); expect(l == others, me + "and everything else is as it was"); }
    expect(code() == red_code, me + "the outfit code is the same without sunburn: " + red_code + " | " + t.s->copied());
    expect(t.shows("No sunburn") && t.now().find(ace::swap::kBaseLook)->kits.size() < red.find(ace::swap::kBaseLook)->kits.size(), me + "the page is still right");
    picture(t, "sunburn-" + name + "-off");

    // the tick after the menu was closed: whoever is on shows how they are on
    const auto ticked = [&] { // the words of a set tick are white
        t.s->mouse_to_corner(), t.s->frames(4), t.s->frame();
        for (const auto& x : soft.texts) if (x.s == "No sunburn") return x.rgb[0] > .99f && x.rgb[1] > .99f && x.rgb[2] > .99f;
        return false;
    };
    const auto reopen = [&](const Person& p) { t.s->close(), t.run(1), t.open(), choose(p); };
    const State pale_now = t.now();
    expect(ticked(), me + "still ticked right after it");
    reopen(*person);
    expect(t.shows("Change again") && ticked(), me + "on without sunburn, menu opened again: the tick is set");
    picture(t, "sunburn-" + name + "-again");
    const auto same_kits = [](State a, const State& b) { a.places = b.places; return alike(a, b); }; // where a piece is stored may differ
    const std::string nothing = "This look is already on. With these ticks there is nothing to change.";
    int presses = 0;
    bool red_again = false;
    do t.s->click_text("Change again"), yes(), ++presses, t.quiet_until(nothing, 40), red_again = red_again || burnt(t.g.body()) || burnt(look()); // the first one still gives the places of the red free
    while (!t.shows(nothing) && presses < 2);
    expect(t.shows(nothing), me + "the same ticks: it says that there is nothing to change, press " + std::to_string(presses));
    expect(!red_again && same_kits(t.now(), pale_now), me + "and the red stays away");
    picture(t, "sunburn-" + name + "-same");
    choose(*other);
    expect(t.shows("No sunburn") && !t.shows("No sunburn: ") && !ticked(), me + "somebody else with sunburn: as the player left it, not ticked");
    choose(*person);
    expect(ticked(), me + "back at the one who is on: set");
    t.s->click_text("No sunburn"), t.s->frames(6), t.run(1);
    expect(!ticked(), me + "the player clears it");
    choose(*other), t.s->click_text("No sunburn"), t.s->frames(6), t.run(1);
    expect(ticked(), me + "ticked for somebody else");
    choose(*person);
    expect(!ticked(), me + "and it stays cleared for the one who is on");
    t.s->click_text("Change again"), yes();
    expect(is_on() && burnt(t.g.body()) > 0, me + "cleared by hand: the red comes back"), card();
    t.run(1), t.s->frames(6);
    expect(!ticked(), me + "and the tick stays clear");
    {
        const KitList l = look();
        std::set<uint32_t> rest, before;
        for (Kit k : l) if (!ace::swap::is_sunburn(k.id)) rest.insert(k.id);
        for (Kit k : red.find(ace::swap::kBaseLook)->kits) if (!ace::swap::is_sunburn(k.id)) before.insert(k.id);
        const auto theirs = ace::swap::kits(person->face);
        expect(rest == before && std::all_of(theirs.begin(), theirs.end(), [&](Kit k) { return !ace::swap::is_sunburn(k.id) || has(l, k.id); }), me + "with all of theirs, and everything else is as it was"); // the own red from before is not theirs: it stays away
    }
    for (int i = 0; i < presses; ++i) { // that one, and the one that only gave places free
        t.s->key('Z', VISE_KEY_MOD_CTRL);
        for (double at = 0; at < 100 && !(i + 1 < presses ? same_kits(t.now(), pale_now) : alike(t.now(), pale_now)); at += .165) t.run(.165);
        t.run(4), card();
    }
    expect(alike(t.now(), pale_now) && !burnt(t.g.body()), me + "Undo: without sunburn again");
    reopen(*person);
    expect(ticked(), me + "opened again: set again");
    const State done = t.now();
    t.save();
    expect(t.until("Saved", 20), me + "saved");
    t.restart(t.g.last_save), t.run(45);
    expect(alike(t.now(), done) && !burnt(t.g.body()), me + "it stays off after a start of the game");
    t.open();
    choose(*pale);
    expect(t.shows("No sunburn: there is none"), me + "nobody has any: the tick is gray and says so");
    picture(t, "sunburn-" + name + "-none");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone.", 200) && alike(t.now(), red), me + "one Undo brings it back");
    t.run(1);
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    t.until("Undone.", 100), t.run(4);
    expect(alike(t.now(), first) && burnt(look()) == own, me + "and the next one the own face");
    t.done("no sunburn");
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    SetUnhandledExceptionFilter(crashed);
    setvbuf(stdout, nullptr, _IONBF, 0);
    for (int i = 1; i < argc; ++i) // may stand anywhere
        if (const std::wstring_view a = argv[i]; a.starts_with(L"film=")) {
            film = a == L"film=off" ? Film::off : a == L"film=blind" ? Film::blind : Film::on;
            for (int j = i--; j + 1 < argc; ++j) argv[j] = argv[j + 1];
            --argc;
        }
    if (argc < 3) return std::puts("chain_test <folder with ace-real.asi and its files> <folder for pictures> [part] [dist folder, for the part dist] [film=on, off or blind]"), 2;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
    bin = argv[1], shots = argv[2];
    const std::wstring only = argc > 3 ? argv[3] : L"";
    work = bin / (film == Film::on ? "chain" : film == Film::off ? "chain-film-off" : "chain-film-blind"); // they can run side by side
    fs::create_directories(shots);
    fs::create_directories(work);
    const HMODULE switches = LoadLibraryW((bin / "vise_core.dll").c_str());
    fake_flags = switches ? reinterpret_cast<int (*)(int*)>(reinterpret_cast<void*>(GetProcAddress(switches, "fake_flags"))) : nullptr;
    if (!fake_flags) return std::puts("the fake vise_core.dll is missing"), 2;
    if (table.open((bin / "ace-hash.bin").c_str()) != ace::hash::FileError::None || items_index.open((bin / "ace-items.bin").c_str()) != ace::items::Error::none) return std::puts("lists not found"), 2;
    soft.size(1920, 1080);
    find_pieces();
    const auto part = [&](const wchar_t* name, auto&& f) { if (only.empty() || only == name) f(); };
    part(L"lucia", [] { whole_way(Who::Lucia); });
    part(L"jason", [] { whole_way(Who::Jason); });
    part(L"hat", [] { hat(Who::Lucia); hat(Who::Jason); });
    part(L"wheel", [] { wheel(Who::Lucia); wheel(Who::Jason); });
    part(L"found", menu_found);
    part(L"nine", [] { person_and_restart("s_f_y_aa_dancernine1nine_00_face5", 0xaec9b72f, 0xf64d90b8, false); });
    part(L"strip", [] { person_and_restart("s_f_x_pg_stripclubdancers_00_face10", 0xa21ba642, 0x39c2df7a, true); });
    part(L"face-alone", face_alone);
    part(L"wearing-lucia", [] { wearing(Who::Lucia); });
    part(L"wearing-jason", [] { wearing(Who::Jason); });
    part(L"broken", [] { over_a_broken_one(false); over_a_broken_one(true); });
    part(L"warnings", warnings);
    part(L"npc-codes", npc_codes);
    part(L"npc-headline", npc_headline);
    part(L"offer", [] { offer(false); offer(true); lost_face(); });
    part(L"ready", ready_or_not);
    part(L"pages", new_pages);
    part(L"nails", nails_page);
    part(L"copy-hash", copy_hash);
    part(L"own-tattoos", [] { own_tattoos(Who::Lucia); own_tattoos(Who::Jason); });
    part(L"long-texts", [] { long_texts(Who::Lucia); long_texts(Who::Jason); });
    part(L"match-body", [] { match_body(Who::Lucia); match_body(Who::Jason); });
    part(L"colors", [] { colors(Who::Lucia); colors(Who::Jason); });
    part(L"stay", [] { stay_put(Who::Lucia); stay_put(Who::Jason); });
    part(L"sunburn", [] { no_sunburn(Who::Lucia); no_sunburn(Who::Jason); });
    part(L"true-words", [] { true_words(Who::Lucia); true_words(Who::Jason); });
    part(L"others", not_alone);
    part(L"files", files_and_log);
    part(L"film", [] { filmed(false); });
    part(L"film-dressing", [] { filmed(true); });
    part(L"film-close", film_closed);
    part(L"film-line", film_line);
    part(L"crash", crashing);
    if (argc > 4 && only == L"dist") {
        as_delivered(argv[4]);
        as_delivered(argv[4], {}, "ace-patterns.bin");
        if (argc > 5 && !std::wstring_view(argv[5]).starts_with(L"film=")) as_delivered(argv[4], argv[5]), as_delivered(argv[4], argv[5], "ace-patterns.bin");
    }
    if (!own_ms.empty()) {
        const auto over = std::count_if(own_ms.begin(), own_ms.end(), [](float t) { return t >= 1; });
        std::sort(own_ms.begin(), own_ms.end());
        const auto at = [](double part) { return own_ms[static_cast<std::size_t>(static_cast<double>(own_ms.size() - 1) * part)]; };
        std::printf("     Ace's own time a tick: half under %.3f ms, 99%% under %.3f, 99.9%% under %.3f, longest %.2f; %td of %zu over 1 ms\n", at(.5), at(.99), at(.999), at(1), over, own_ms.size());
        expect(at(.99) < 1, "99 of 100 ticks take under 1 ms of Ace's own time");
    }
    expect(crash_in_log().empty(), "no callback crashed " + crash_in_log());
    std::printf("%d failures\n", failures);
    return failures != 0;
}
