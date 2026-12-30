// The test plugin the way the player meets it: the real plugin file in a folder with spaces and accents, in VISE's real
// core. Only keys go in, only the text on the screen comes out. The game below is a second one, written on its own and
// not taken from pretend.cpp, so that one wrong idea about the game does not hide in both.
#include "ace/live/live.hpp"
#include "pretend_defs.hpp" // the layout in memory only
#include <vise.hpp>
#include <vise_natives.hpp>
#include <vise/native_registry.hpp>
#include <vise/offline_core.hpp>
#include <vise/offline_plugin.hpp>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <random>
#include <set>

using namespace ace::swap;
namespace n = ace::live::n;
namespace fs = std::filesystem;
namespace {
constexpr uint32_t kHash[2]{0xD058819F, 0x072B3FF4}, kNineHead = 0xaec9b72f, kNineEyes = 0xf64d90b8, kStripHead = 0xa21ba642, kStripEyes = 0x39c2df7a, kStripHair = 0x9e2dd625;
int failures = 0, checks = 0;
std::string part;

// ---- a small game ----------------------------------------------------------------------------------------------------
struct Node { uint32_t item, slot; int parent; };
struct Save {
    std::map<uint32_t, KitList> outfit[2]; // all 31
    std::array<uint32_t, kPlaces> place[2]{};
    uint32_t active[2]{kWornRecord, kWornRecord}, last[2]{kWornRecord, kWornRecord};
    std::map<int, Node> rows;              // the wardrobe
    std::map<uint32_t, pretend::Def> pieces[2]; // the stored pieces, as they are in the memory of the game
    bool operator==(const Save& o) const
    {
        for (int w = 0; w < 2; ++w) if (outfit[w] != o.outfit[w] || place[w] != o.place[w] || active[w] != o.active[w] || last[w] != o.last[w]) return false;
        return hair() == o.hair() && rows.size() == o.rows.size();
    }
    std::multiset<std::pair<int, uint32_t>> hair() const { std::multiset<std::pair<int, uint32_t>> r; for (auto& [i, x] : rows) if (x.slot == kHairRowSlot) r.insert({x.parent, x.item}); return r; }
};

struct Game {
    Save s;
    KitList body[2];
    int me = 0;                            // 0 Lucia, 1 Jason
    int64_t now = 0;
    bool nobody_brings_it = false; // no outfit has a face, and nobody can be made
    bool faces_in_outfits = true, screen = false, saving = false;
    uint64_t saves = 0, writes = 0;
    std::map<uint64_t, int> answers;       // a native that stops answering after so many calls
    std::function<void(uint64_t)> on_call;

    struct List { KitList kits; bool held = false; int64_t at = 0; };
    struct Ask { std::set<uint32_t> kits; int64_t at; int users; };
    std::map<int32_t, List> lists;
    std::map<uint64_t, Ask> asks;
    std::set<uint32_t> base;               // clothes the game always knows
    std::optional<Save> again;             // read a second time after a load
    int64_t again_at = 0, screen_until = -1, dress_at = -1;
    int32_t dress = 0, next = 1;
    int next_row = 100;
    int hidden = 0; int64_t hidden_at = 0; KitList hidden_kits; uint64_t hidden_model = 0; int made = 0;

    // ---- the pieces. Here every piece that is not one of hers has no textures of its own, only a template with them
    using Memory = pretend::Memory;
    Memory mem;
    uint64_t table = 0, table_at = 0, count_at = 0;
    std::map<uint32_t, uint64_t> listed;   // where the look-up put a piece
    std::map<uint32_t, pretend::Def> first; // came out of a save before anybody else brought it: the game keeps that copy
    static constexpr uint32_t kTop = 0x01010101;
    static pretend::Def piece(uint32_t k, bool whole)
    {
        pretend::Def d;
        d.id = k; d.category = 4;
        d.vers = {{pretend::kBase, 1, k | uint64_t{1} << 40}};
        if (whole) { auto& v = d.vers[0]; v.tex_a = 11; v.tex_b = 12; v.material = 13; v.layer = 14; } else d.link = k ^ kTop;
        return d;
    }
    pretend::Def loaded_piece(uint32_t k) const
    {
        if (known(k)) { const auto i = first.find(k); return i != first.end() ? i->second : piece(k, base.contains(k)); }
        if (known(k ^ kTop) && !first.contains(k ^ kTop)) { pretend::Def t = piece(k, true); t.vers[0].shape = 99; return t; }
        return {};
    }
    uint64_t look_up(uint32_t k)
    {
        const pretend::Def d = loaded_piece(k);
        uint64_t& a = listed[k];
        if (!d.id) return 0;
        if (!a) a = mem.take(0x58);
        if (!(mem.read(a) == d)) mem.write(a, d);
        return a;
    }
    uint64_t place_at(int w, int i) const { return table + (w ? 0u : 1u) * 0x948u + 0x68u + static_cast<unsigned>(i) * 0x58u; } // two characters, sorted: Jason first
    void set_place(int w, int i, uint32_t k, const pretend::Def& d) { s.place[w][static_cast<std::size_t>(i)] = k; if (k) mem.write(place_at(w, i), d); else mem.empty(place_at(w, i)); }
    void remember() // memory and save are the same thing: what a test does to one, the other gets
    {
        for (int w = 0; w < 2; ++w) for (int i = 0; i < kPlaces; ++i) {
            const uint32_t k = s.place[w][static_cast<std::size_t>(i)];
            if (Memory::get<uint32_t>(place_at(w, i)) != k) set_place(w, i, k, s.pieces[w].contains(k) ? s.pieces[w].at(k) : piece(k, true));
        }
        for (int w = 0; w < 2; ++w) { s.pieces[w].clear(); for (int i = 0; i < kPlaces; ++i) if (s.place[w][static_cast<std::size_t>(i)]) { pretend::Def d = mem.read(place_at(w, i)); s.pieces[w][d.id] = d; } }
        std::erase_if(first, [&](auto& f) { return !known(f.first); });
    }
    bool draws(uint32_t k) const { const auto i = first.find(k); return i == first.end() || i->second.vers.at(0).tex_a; }

    Game()
    {
        table_at = mem.take(8); count_at = mem.take(8); table = mem.take(2 * 0x948);
        Memory::put(table_at, table); Memory::put(count_at, uint16_t{2}); Memory::put(table, kHash[1]); Memory::put(table + 0x948, kHash[0]);
        for (int w = 0; w < 2; ++w) {
            for (uint32_t slot : ace::live::record_slots()) s.outfit[w][slot] = {};
            const Person& own = own_look(static_cast<Who>(w));
            KitList look = kits(own.face);
            for (auto* l : {&own.hair, &own.body}) for (Kit k : kits(*l)) look.push_back(k);
            for (uint32_t slot : {kBaseLook, 0x2750d0b2u, 0x13cbed55u, 0xa714bf1au}) s.outfit[w][slot] = look;
            const uint32_t c = 0xC1070000u + static_cast<uint32_t>(w) * 0x100;
            for (uint32_t i = 0; i < 0x40; ++i) base.insert(c + i);
            s.outfit[w][kWornRecord] = {{c + 1}, {c + 2}, {c + 3, 0x1e2f0834}};
            s.outfit[w][0xfefd631d] = {{c + 4}, {c + 5}};
        }
        s.active[0] = 0xfefd631d;          // one of her saved outfits is on
        s.rows = {{1, {0x48C58E62, 1, 0}}, {2, {0x4F31C2D3, 2, 1}}, {3, {0x350BCC77, 0x3DABBFA7, 2}}, {4, {0xF31883A7, 9, 3}}, {5, {0x02b84ee7, kHairRowSlot, 3}}, {6, {0x9999, 0x1EEEB258, 3}}, {7, {0x9001, 0x701, 3}},
                  {12, {0x4F31C2D3, 3, 1}}, {13, {0x350BCC77, 0x3DABBFA7, 12}}, {14, {0x28B9713F, 9, 13}}, {15, {0x02b84ee8, kHairRowSlot, 13}}};
        dress_all();
    }
    void dress_all() { for (int w = 0; w < 2; ++w) { body[w] = s.outfit[w][kBaseLook]; for (Kit k : s.outfit[w][s.active[w]]) if (std::none_of(body[w].begin(), body[w].end(), [&](Kit x) { return x.id == k.id; })) body[w].push_back(k); std::erase_if(body[w], [&](Kit k) { return !draws(k.id); }); } }
    bool wears(uint32_t k) const { return std::any_of(body[me].begin(), body[me].end(), [&](Kit x) { return x.id == k; }); }
    int heads() const { int c = 0; for (Kit k : body[me]) c += role_of(static_cast<Who>(me), k.id) == Role::Head; return c; }
    bool known(uint32_t k) const
    {
        if (base.contains(k)) return true;
        for (Who w : {Who::Lucia, Who::Jason}) if (is_own(w, k) || (!people_with_kit(w, k).empty() && !needs_place(w, k))) return true;
        for (auto& p : s.place) if (std::find(p.begin(), p.end(), k) != p.end()) return true;
        for (auto& [id, a] : asks) if (now - a.at > 350 && a.kits.contains(k)) return true;
        for (auto& [id, l] : lists) if (l.held && std::any_of(l.kits.begin(), l.kits.end(), [&](Kit x) { return x.id == k; })) return true;
        return hidden && std::any_of(hidden_kits.begin(), hidden_kits.end(), [&](Kit x) { return x.id == k; });
    }
    void start_save() { saving = true; ++saves; }
    void load(const Save& from, bool restart)
    {
        remember();
        std::set<uint32_t> had; // the game knows them already: their copies stay
        if (!restart) for (auto& p : s.place) for (uint32_t k : p) if (k) had.insert(k);
        lists.clear(); asks.clear(); hidden = 0; hidden_kits.clear(); dress_at = -1; saving = false;
        if (restart) { saves = 0; for (auto& p : s.place) p = {}; }
        Save cut = from;
        const auto old = std::exchange(s.place[0], from.place[0]); s.place[0] = old; // outfits first, places after
        for (auto& o : cut.outfit) for (auto& [slot, l] : o) std::erase_if(l, [&](Kit k) { return !known(k.id); });
        for (int w = 0; w < 2; ++w) for (auto& [k, d] : cut.pieces[w]) d.link = 0; // the save has no link
        s = cut;
        if (restart) first.clear();
        for (int w = 0; w < 2; ++w) for (int i = 0; i < kPlaces; ++i) if (const uint32_t k = s.place[w][static_cast<std::size_t>(i)]; k && s.pieces[w].contains(k)) {
            const pretend::Def d = s.pieces[w].at(k);
            set_place(w, i, k, d);
            if (!had.contains(k) && !base.contains(k)) first.try_emplace(k, d);
        }
        remember();
        again = from; again_at = now + 11'000;
        screen = true; screen_until = now + 2'500;
        dress_all();
    }
    void travel() { screen = true; screen_until = now + 2'000; } // a loading screen, but no save was loaded
    void step(int64_t ms)
    {
        now += ms;
        if (screen && now >= screen_until) screen = false;
        if (again && now >= again_at) { for (int w = 0; w < 2; ++w) for (auto& [slot, l] : again->outfit[w]) { std::erase_if(l, [&](Kit k) { return !known(k.id); }); s.outfit[w][slot] = l; } dress_all(); again.reset(); }
        if (dress_at >= 0 && now >= dress_at) { dress_at = -1; if (lists.contains(dress)) { body[me] = lists[dress].kits; std::erase_if(body[me], [&](Kit k) { return !draws(k.id); }); } }
        remember();
    }
    static const std::vector<const Person*>& of(uint64_t model)
    {
        static std::map<uint64_t, std::vector<const Person*>> all;
        if (all.empty()) for (auto& p : people()) if (p.model_key) all[p.model_key].push_back(&p);
        return all[model];
    }
    static int32_t handle(int w, uint32_t slot) { int i = 0; for (uint32_t x : ace::live::record_slots()) { if (x == slot) return (0x4000 + w) << 16 | (i + 1); ++i; } return -1; }
    KitList* list(int32_t c)
    {
        if (c >> 16 == 0x4000 || c >> 16 == 0x4001) { const auto i = static_cast<std::size_t>((c & 0xFFFF) - 1); return i < 31 ? &s.outfit[c >> 16 & 1][ace::live::record_slots()[i]] : nullptr; }
        const auto i = lists.find(c); return i == lists.end() ? nullptr : &i->second.kits;
    }
    void row_out(int id, void* to) const
    {
        uint32_t b[32]{};
        const Node& x = s.rows.at(id);
        b[0] = static_cast<uint32_t>(id); b[2] = 0x55; b[4] = x.item; if (x.parent) { b[5] = static_cast<uint32_t>(x.parent); b[7] = 0x55; } b[9] = x.slot; b[12] = 1;
        for (auto& [i, y] : s.rows) b[14] += y.parent == id;
        std::memcpy(to, b, sizeof b);
    }
    bool call(uint64_t h, const uint64_t* a, uint64_t* r)
    {
        if (on_call) on_call(h);
        if (const auto i = answers.find(h); i != answers.end() && i->second-- <= 0) return false;
        const auto u = [&](int i) { return static_cast<uint32_t>(a[i]); };
        const auto at = [&](int i) { return reinterpret_cast<void*>(static_cast<uintptr_t>(a[i])); };
        const int w = a[0] == kHash[1] ? 1 : 0;
        switch (h) {
        case n::kPlayerCharacter: r[0] = kHash[me]; break;
        case n::kPlayerPed: r[0] = 0x77; r[1] = 1u + static_cast<unsigned>(me); break;
        case n::kSaving: r[0] = saving; break;
        case n::kSaveCount: r[0] = saves; break;
        case n::kLoadingScreen: r[0] = screen; break;
        case n::kAutosaveQueued: case n::kFadedOut: case n::kFadingOut: case n::kCutscene: case n::kSwitching: case n::kMission: case n::kInVehicle: case n::kDead: break;
        case n::kThread: r[0] = 9; break;
        case n::kCoords: break;
        case n::kNewList: r[0] = static_cast<uint32_t>(0x50000000 + next); lists[0x50000000 + next++] = {}; break;
        case n::kReleaseList: lists.erase(static_cast<int32_t>(u(0))); break;
        case n::kInsert: { KitList* l = list(static_cast<int32_t>(u(0))); const Kit k{u(1), static_cast<uint32_t>(a[1] >> 32)}; if (l && known(k.id) && std::none_of(l->begin(), l->end(), [&](Kit x) { return x.id == k.id; })) { l->push_back(k); r[0] = 1; } break; }
        case n::kTakeOut: if (KitList* l = list(static_cast<int32_t>(u(0)))) r[0] = std::erase_if(*l, [&](Kit k) { return k.id == u(1); }) > 0; break;
        case n::kListItem: if (KitList* l = list(static_cast<int32_t>(u(0))); l && u(1) < l->size()) r[0] = uint64_t{(*l)[u(1)].state} << 32 | (*l)[u(1)].id; break;
        case n::kCopyPed: if (KitList* l = list(static_cast<int32_t>(u(2)))) { *l = a[0] == 0x77 ? body[me] : hidden_kits; r[0] = 1; } break;
        case n::kLoadList: if (const auto i = lists.find(static_cast<int32_t>(u(0))); i != lists.end()) { i->second.held = true; i->second.at = now; r[0] = 1; } break;
        case n::kAppearance: if (const auto i = lists.find(static_cast<int32_t>(u(0))); i != lists.end() && i->second.held) { r[0] = 0xAAAA; r[1] = u(0); } break;
        case n::kModelOutfit: {
            const auto& who = of(a[0]);
            const uint32_t i = u(1) - 0xB000;
            if (who.empty() || i > 14 || i % 7 == 1) break; // some are refused
            const uint64_t id = a[0] ^ u(1);
            Ask& x = asks.try_emplace(id, Ask{{}, now, 0}).first->second;
            ++x.users;
            const Person& p = *who[(i + 3) % who.size()];
            for (auto* l : {&p.face, &p.hair, &p.body, &p.outfit}) for (Kit k : kits(*l)) if ((faces_in_outfits && !nobody_brings_it) || group_of(p.who, k.id) != Group::Face) x.kits.insert(k.id);
            r[0] = id; r[1] = 0xBB;
            break;
        }
        case n::kRequestLoaded:
            if (a[0] == 0xAAAA) { const auto i = lists.find(static_cast<int32_t>(a[1])); r[0] = i != lists.end() && now - i->second.at > 200; }
            else { const auto i = asks.find(a[0]); r[0] = i != asks.end() && now - i->second.at > 350; }
            break;
        case n::kReleaseRequest: if (const auto i = asks.find(a[0]); i != asks.end() && !--i->second.users) asks.erase(i); break;
        case n::kApply: ++writes; if (a[2] == 0xAAAA) { dress = static_cast<int32_t>(a[3]); dress_at = now + 250; r[0] = 1; } break;
        case n::kGetActive: r[0] = u(1) ? s.last[w] : s.active[w]; break;
        case n::kSetActive: ++writes; (u(2) ? s.last : s.active)[w] = u(1); break;
        case n::kRecordHandle: r[0] = static_cast<uint32_t>(handle(w, u(1))); break;
        case n::kCopyToRecord: { ++writes; KitList* l = list(static_cast<int32_t>(u(1))); if (l && !l->empty()) { KitList k = *l; std::erase_if(k, [&](Kit x) { return !known(x.id); }); s.outfit[w][u(2)] = k; r[0] = 1; } break; }
        case n::kGetStored: r[0] = s.place[w][u(1)]; break;
        case n::kStore: ++writes; remember(); if (u(2) < kPlaces && known(u(1)) && std::find(s.place[w].begin(), s.place[w].end(), u(1)) == s.place[w].end()) { set_place(w, static_cast<int>(u(2)), u(1), loaded_piece(u(1))); r[0] = 1; } break;
        case n::kClearStored: ++writes; set_place(w, static_cast<int>(u(1)), 0, {}); remember(); break;
        case n::kInventoryOf: r[0] = 5; break;
        case n::kGuidOfItem: { const uint64_t g[2]{13, 0x55}; std::memcpy(at(4), g, 16); r[0] = 1; break; }
        case n::kGetRow: { const int id = *static_cast<int*>(at(1)); if (s.rows.contains(id)) { row_out(id, at(2)); r[0] = 1; } break; }
        case n::kGetChild: { const int id = *static_cast<int*>(at(1)); uint32_t i = 0; for (auto& [c, x] : s.rows) if (x.parent == id && i++ == u(2)) { row_out(c, at(3)); r[0] = 1; break; } break; }
        case n::kRemoveRow: ++writes; r[0] = s.rows.erase(*static_cast<int*>(at(1))); break;
        case n::kWardrobeAdd: ++writes; s.rows[next_row++] = {u(2), u(3), me ? 13 : 3}; r[0] = 1; break;
        case n::kSpawn: hidden = 1; ++made; hidden_at = now; hidden_model = a[0]; { const auto& who = of(a[0]); const Person& p = *who[static_cast<std::size_t>(made) % who.size()]; hidden_kits = kits(p.face); for (Kit k : kits(p.hair)) hidden_kits.push_back(k); } r[0] = 1; break;
        case n::kSpawnResult: r[0] = !hidden || nobody_brings_it ? 0 : now - hidden_at > 300 ? 2 : 1; r[1] = 0x99; r[2] = 1; break;
        case n::kExists: r[0] = a[0] == 0x77 || hidden; break;
        case n::kDeletePed: std::memset(at(0), 0, 16); [[fallthrough]]; // cleared: that is how the game says yes
        case n::kDeleteLater: hidden = 0; hidden_kits.clear(); break;
        case n::kSpawnRelease: case n::kFreeze: case n::kVisible: case n::kNoCollision: case n::kInvincible: break;
        default: return false;
        }
        return true;
    }
};
Game* G = nullptr;

vise_status_t native(void* hash, vise::core::NativeCallContext& c) noexcept
{
    uint64_t a[16]{}, r[4]{};
    for (uint32_t i = 0; i < std::min(c.arg_count, 16u); ++i) a[i] = c.arg_u64(i);
    if (!G->call(*static_cast<const uint64_t*>(hash), a, r)) return VISE_ERR_UNAVAILABLE;
    for (std::size_t i = 0; i < 4; ++i) c.set_return_u64(r[i], i);
    return VISE_OK;
}
const void* __fastcall outfit_list(uint64_t model)
{
    static uint32_t rows[15 * 8];
    static struct { uint32_t a = 0, count = 15; const void* rows = nullptr; } list;
    list.count = Game::of(model).empty() ? 0 : 15;
    for (uint32_t i = 0; i < 15; ++i) rows[i * 8] = 0xB000 + i;
    list.rows = rows;
    return &list;
}
const void* __fastcall look_up(uint8_t, uint32_t kit) { return reinterpret_cast<const void*>(static_cast<uintptr_t>(G->look_up(kit))); }
void quiet(void*, vise_log_level_t, vise_str_view_t) noexcept {}

// ---- the player ------------------------------------------------------------------------------------------------------
struct Words { std::string text; bool selected; float px; };
std::vector<Words> screen_now;
void VISE_CALL rect(void*, float, float, float, float, float, float, float, float, float) {}
void VISE_CALL words(void*, float, float, vise_str_view_t s, float px, int32_t weight, float, float, float, float, int32_t) { screen_now.push_back({std::string(s.data, s.len), weight == 1 && px == 16.f, px}); }

fs::path home, source;
int (*held)() = nullptr;

struct Player {
    Game g;
    fs::path folder;
    vise::core::NativeRegistry registry;
    std::unique_ptr<OfflineModule> module;
    std::unique_ptr<vise::offline::Core> core;
    std::unique_ptr<vise::offline::Core::Plugin> plugin;
    bool other_version = false;
    explicit Player(const char* name, bool unknown_version = false) : other_version(unknown_version)
    {
        part = name;
        G = &g;
        folder = home / name;
        fs::create_directories(folder);
        fs::copy_file(source, folder / "ace-facetest.asi");
        static const uint64_t all[] = {n::kNewList, n::kReleaseList, n::kInsert, n::kTakeOut, n::kCopyPed, n::kAppearance, n::kRequestLoaded, n::kReleaseRequest, n::kListItem, n::kLoadList, n::kModelOutfit, n::kApply,
            n::kCopyToRecord, n::kRecordHandle, n::kGetActive, n::kSetActive, n::kGetStored, n::kStore, n::kClearStored, n::kInventoryOf, n::kGuidOfItem, n::kGetRow, n::kGetChild, n::kRemoveRow, n::kWardrobeAdd, n::kPlayerPed,
            n::kPlayerCharacter, n::kSaving, n::kAutosaveQueued, n::kSaveCount, n::kLoadingScreen, n::kFadedOut, n::kFadingOut, n::kCutscene, n::kSwitching, n::kMission, n::kInVehicle, n::kDead, n::kSpawn, n::kSpawnResult,
            n::kSpawnRelease, n::kThread, n::kExists, n::kCoords, n::kFreeze, n::kVisible, n::kNoCollision, n::kInvincible, n::kDeletePed, n::kDeleteLater};
        for (const uint64_t& h : all) registry.register_native(h, native, const_cast<uint64_t*>(&h));
        registry.register_native(vise::natives::PAD::DISABLE_CONTROL_ACTION, [](void*, vise::core::NativeCallContext&) noexcept -> vise_status_t { return VISE_OK; });
        start();
    }
    ~Player() { quit(); }
    void start()
    {
        module = std::make_unique<OfflineModule>(folder / "ace-facetest.asi");
        core = std::make_unique<vise::offline::Core>(quiet, nullptr, true);
        core->set_native_registry(&registry);
        plugin = std::make_unique<vise::offline::Core::Plugin>(*core);
        if (vise::offline::start_offline_plugin(*module, *plugin).error != vise::offline::PluginLoadError::none) { std::cout << "FAILED the plugin does not start\n"; std::exit(1); }
        const auto hook = reinterpret_cast<void (*)(void*)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW((folder / "ace-facetest.asi").c_str()), "ace_test_outfits")));
        hook(reinterpret_cast<void*>(&outfit_list));
        const auto memory = reinterpret_cast<void (*)(void*, void*, void*)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW((folder / "ace-facetest.asi").c_str()), "ace_test_memory")));
        const auto at = [](uint64_t a) { return reinterpret_cast<void*>(static_cast<uintptr_t>(a)); };
        if (!other_version) memory(at(g.table_at), at(g.count_at), reinterpret_cast<void*>(&look_up));
    }
    void quit() { if (plugin) plugin->stop(); plugin.reset(); core.reset(); module.reset(); }
    void restart(const Save& s) { quit(); g.load(s, true); start(); }

    void wait(double seconds) { for (int i = 0; i < static_cast<int>(seconds * 20); ++i) { g.step(50); core->dispatch(0.05); } g.remember(); }
    std::string see()
    {
        screen_now.clear();
        vise_draw_api_v1 d{};
        d.size = sizeof d; d.viewport_width = 1920; d.viewport_height = 1080; d.draw_rect = rect; d.draw_text_px = words;
        core->dispatch_hud(&d);
        std::string all;
        for (auto& w : screen_now) all += w.text + " ";
        return all;
    }
    bool sees(const std::string& t) { return see().find(t) != std::string::npos; }
    bool window() { return sees("face test"); }
    void key(uint32_t vk) { core->dispatch_key(vk, true); core->dispatch_key(vk, false); wait(0.1); }
    void open() { if (!window()) key(VK_HOME); }
    void close() { if (window()) key(VK_HOME); }
    std::string selected() { see(); for (auto& w : screen_now) if (w.selected) return w.text; return {}; }
    void choose(const char* what)
    {
        open();
        for (int i = 0; i < 8 && selected().find(what) == std::string::npos; ++i) key(VK_DOWN);
        if (selected().find(what) == std::string::npos) return expect(false, std::string("there is no choice ") + what);
        key(VK_RETURN);
    }
    bool until(const char* t, double seconds) { for (double i = 0; i < seconds; i += 0.5) { if (sees(t)) return true; wait(0.5); } return sees(t); }
    bool stored() { wait(60); return sees("Not saved yet. Save the game"); } // and nobody saves
    void save() { g.start_save(); wait(1); g.saving = false; wait(3); } // in the pause menu
    void expect(bool good, const std::string& what)
    {
        ++checks;
        if (good) return;
        ++failures;
        std::cout << "FAILED " << part << ": " << what << "\n       on the screen: " << see().substr(0, 900) << "\n";
    }
    std::string log() const { std::ifstream in(folder / "ace-facetest.log"); return {std::istreambuf_iterator<char>(in), {}}; }
    void ready() { wait(1); open(); expect(until("Finished watching", 45), "the watch ends"); }
};
bool lucia_same(const Save& a, const Save& b) { return a.outfit[0] == b.outfit[0] && a.place[0] == b.place[0] && a.active[0] == b.active[0] && a.last[0] == b.last[0] && a.hair() == b.hair(); }
std::size_t count(const std::string& s, const std::string& t) { std::size_t c = 0; for (std::size_t i = 0; (i = s.find(t, i)) != std::string::npos; ++i) ++c; return c; }

// ---- README.md from top to bottom ------------------------------------------------------------------------------------
void readme(bool faces_in_outfits)
{
    Player p(faces_in_outfits ? "as in the readme" : "as in the readme, faces only on people");
    p.g.faces_in_outfits = faces_in_outfits;
    const Save first = p.g.s;
    const KitList looks = p.g.body[0];
    p.ready();
    p.choose("Check faces");
    p.expect(p.until("did not load. Nothing was changed.", 2000), "check faces ends");
    p.expect(p.g.writes == 0 && p.g.s == first, "check faces changes nothing");
    p.choose("Nine1Nine");
    p.expect(p.until("Now save the game", 400), "Nine1Nine is on");
    p.expect(p.g.wears(kNineHead) && p.g.wears(kNineEyes) && p.g.heads() == 1, "her face, one head");
    p.expect(p.g.wears(0xC1070004) && p.g.wears(0xC1070005), "the clothes stay");
    p.choose("Undo");
    p.expect(p.stored(), "undo without saving first");
    p.wait(1);
    p.expect(lucia_same(p.g.s, first), "every list is as at the start");
    p.expect(p.g.body[0].size() == looks.size() && p.g.heads() == 1 && !p.g.wears(kNineHead), "she looks as at the start");
    p.choose("strip club");
    p.expect(p.stored(), "the strip club dancer is on");
    // Esc is blocked while the window is open: somebody who has never seen this must be told
    p.expect(held() && p.sees("Press Home to close this window"), "says how to get to the pause menu");
    p.close();
    p.expect(!held() && !p.window(), "Home gives the keyboard back");
    p.save();
    p.open();
    p.expect(p.sees("The game has saved"), "says that the game has saved");
    p.close();
    p.wait(120);
    p.choose("Read the look");
    p.expect(p.sees("is complete"), "complete after two minutes");
    const Save saved = p.g.s;
    p.restart(saved);
    p.wait(4); p.open();
    p.expect(p.sees("watches for 30 seconds"), "watches after the start");
    p.expect(p.until("Pieces were missing until second", 45), "says that pieces were missing for a while");
    p.expect(!p.sees("Still missing") && lucia_same(p.g.s, saved), "changes nothing while watching");
    p.choose("Read the look");
    p.expect(p.sees("is complete"), "the look is complete");
    p.g.load(saved, false);
    p.wait(35);
    p.choose("Read the look");
    p.expect(p.sees("is complete"), "and after the second load");
    p.g.s.active[0] = kWornRecord; p.g.s.outfit[0][kWornRecord] = {{0xC1070010}, {0xC1070011}}; p.g.dress_all(); // another shirt
    p.g.me = 1; p.wait(5); p.g.me = 0; p.wait(5);
    p.expect(p.g.wears(kStripHead), "still her face");
    p.choose("Undo");
    p.expect(p.until("Now save the game", 400), "undo after the restart");
    p.expect(p.sees("Undo takes that back too"), "says that the new shirt goes");
    p.close(); p.save(); p.open();
    p.expect(p.sees("The game has saved"), "the save of the undo");
    const Save back = p.g.s;
    p.expect(lucia_same(back, first), "Lucia is back");
    p.expect(back.outfit[1] == first.outfit[1] && back.place[1] == first.place[1], "Jason was never touched");
    p.restart(back);
    p.ready();
    p.expect(lucia_same(p.g.s, first) && !p.sees("DON'T SAVE") && !p.sees("stopped in the middle"), "and after the restart, without a warning");
    p.quit();
    // what the log has to say
    const std::string log = p.log();
    const auto has = [&](const std::string& t) { return log.find(t) != std::string::npos; };
    p.start();
    const std::string by = faces_in_outfits ? " LOADS head with outfit 0000b0" : " LOADS head with hidden person"; // no outfit has Nine1Nine 5 in this game
    p.expect(has("RESULT s_f_y_aa_dancernine1nine_00_face5 LOADS head with hidden person") && has("RESULT s_f_x_pg_stripclubdancers_00_face10" + by), "log: what brought the heads");
    p.expect(count(log, "39c2df7a") > 8 && count(log, "9e2dd625") > 8 && has("=a21ba642") && has("=aec9b72f"), "log: eyes, hair and places");
    p.expect(count(log, "saves counted ") >= 8, "log: the save count at every started and written");
    p.expect(has("second 0, Lucia") && has("second 1, Lucia") && has("second 29, Lucia") && has("missing from what Ace left"), "log: every second after a load");
    p.expect(has("---- read the look ----"), "log: the body after two minutes");
    p.expect(has("remove barber row 02b84ee7") && has("put back barber row 02b84ee7"), "log: the barber row");
    wchar_t user[256]; DWORD size = 256; GetUserNameW(user, &size);
    const std::string name = fs::path(user).string();
    for (auto& f : fs::directory_iterator(p.folder)) if (f.path().extension() != ".asi") {
        std::ifstream in(f.path()); const std::string t{std::istreambuf_iterator<char>(in), {}};
        p.expect(t.find(":\\") == std::string::npos && t.find("Users") == std::string::npos && (name.size() < 3 || t.find(name) == std::string::npos), "nothing private in " + f.path().filename().string());
    }
}

// Something breaks in the middle of the write, and an autosave catches the half look.
void broken()
{
    const auto break_it = [](Player& p) {
        p.ready();
        int copies = 0;
        p.g.on_call = [&p, copies](uint64_t h) mutable { if (h == n::kCopyToRecord && ++copies == 3) p.g.answers[h] = 0; }; // two outfits are new, the others old, and no way back
        p.choose("strip club");
        p.expect(p.until("DON'T SAVE", 400), "a large Don't save");
        p.g.on_call = nullptr; p.g.answers.clear();
    };
    {
        Player p("broken");
        const Save good = p.g.s;
        break_it(p);
        p.close();
        p.expect(p.sees("DON'T SAVE") && !held(), "it stays when the window is closed, and the player can move");
        p.wait(200);
        p.expect(p.sees("DON'T SAVE"), "and after minutes");
        p.g.me = 1; p.wait(10); p.g.me = 0; p.wait(3);
        p.expect(p.sees("DON'T SAVE"), "and after a switch to Jason");
        p.g.travel(); p.wait(60);
        p.expect(p.sees("DON'T SAVE"), "and after a loading screen without a load");
        const Save half = p.g.s;
        p.expect(!lucia_same(half, good), "the look is half changed in this test");
        p.g.load(half, false); p.wait(60);
        p.expect(p.sees("DON'T SAVE"), "and when the save that was loaded has the half look in it");
        p.restart(half); p.wait(60);
        p.expect(p.sees("DON'T SAVE"), "and after the game was started again");
        p.open();
        p.expect(p.sees("Load an older save, or press Undo"), "and it says what to do then");
        const Save shown = p.g.s;
        p.choose("Nine1Nine"); p.wait(20);
        p.expect(lucia_same(p.g.s, shown), "nobody can be put on over it");
        p.close();
        p.g.load(good, false); p.wait(60);
        p.expect(!p.sees("DON'T SAVE"), "after loading the good save it goes");
        p.open();
        p.choose("strip club");
        p.expect(p.until("Now save the game", 400), "and the test can go on");
        p.choose("Undo");
        p.expect(p.stored() && lucia_same(p.g.s, good), "with a good Undo");
    }
    {
        Player p("broken, then a new start with the good save");
        const Save good = p.g.s;
        break_it(p);
        p.restart(good); p.ready();
        p.expect(!p.sees("DON'T SAVE") && !p.sees("stopped in the middle"), "no warning is left over");
    }
    {
        Player p("crash in the middle");
        const Save good = p.g.s;
        p.ready();
        Save caught;
        int copies = 0;
        p.g.on_call = [&](uint64_t h) { if (h == n::kCopyToRecord && ++copies == 3) { caught = p.g.s; p.g.answers[n::kStore] = p.g.answers[n::kClearStored] = 0; } };
        p.choose("Nine1Nine");
        p.until("Now save the game", 400);
        p.g.on_call = nullptr; p.g.answers.clear();
        p.quit(); // the journal of a game that crashed ends here
        { std::ofstream f(p.folder / "ace-facetest-journal.txt", std::ios::trunc); f << "Lucia started\n"; }
        p.g.load(caught, true); p.start(); p.wait(60);
        p.expect(p.sees("DON'T SAVE"), "the half look of a crash is noticed after the start");
        p.open(); p.choose("Undo");
        p.expect(p.until("Now save the game", 400), "and Undo is allowed: the text offers it");
        p.expect(lucia_same(p.g.s, good), "and mends it");
        p.expect(!p.sees("DON'T SAVE"), "then it goes");
    }
}

// A save with a damaged look, and another game version
void not_complete()
{
    for (const bool strip : {true, false}) {
        Player p(strip ? "a save from before the fix, strip" : "a save from before the fix, nine");
        const uint32_t eyes = strip ? kStripEyes : kNineEyes, head = strip ? kStripHead : kNineHead;
        const Save good = p.g.s;
        p.ready();
        p.choose(strip ? "strip club" : "Nine1Nine"); p.expect(p.until("Now save the game", 400), "on");
        p.expect(p.sees("Every stored piece is complete"), "says that every stored piece is complete");
        p.close(); p.save();
        Save whole = p.g.s, old = whole;
        p.expect(whole.pieces[0].at(eyes).vers[0].tex_a == 11 && whole.pieces[0].at(eyes).vers[0].material == 13 && whole.pieces[0].at(eyes).vers[0].layer == 14, "the eyes in the save are complete");
        { auto& v = old.pieces[0].at(eyes).vers[0]; v.tex_a = v.tex_b = v.material = 0; v.layer = 0; }
        p.quit(); p.g.load(whole, true); for (int i = 0; i < 600; ++i) p.g.step(50); // without Ace at all, for half a minute
        p.expect(p.g.wears(eyes) && p.g.wears(head), "after a restart without Ace the face is complete");
        p.restart(old); p.wait(4);
        p.expect(!p.g.wears(eyes), "the old save has no eyes to show");
        p.ready(); p.wait(60);
        p.expect(p.g.wears(eyes) && p.sees("The eyes in this save were not complete. Ace has stored them again in full."), "Ace stores them again, and says so");
        p.close(); p.save();
        const Save mended = p.g.s;
        p.quit(); p.g.load(mended, true); for (int i = 0; i < 600; ++i) p.g.step(50);
        p.expect(p.g.wears(eyes) && p.g.wears(head), "and that save is complete without Ace too");
        p.start(); p.ready();
        p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, good), "with a good Undo");
        p.close(); p.save(); p.restart(old); p.wait(3); // the way in the README: Undo first
        p.ready(); p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, good), "Undo from the old save");
    }
    {
        Player p("another game version", true);
        const Save good = p.g.s;
        p.ready();
        p.choose("strip club"); p.expect(p.until("Ace can't check in this game version if", 400), "a face is not stored when Ace can't check it"); p.wait(20);
        p.expect(lucia_same(p.g.s, good) && p.g.heads() == 1 && !p.g.wears(kStripHead), "and nothing was changed");
        p.choose("Read the look"); p.expect(p.sees("Everything is in the log"), "reading still works");
    }
}

// The place of a piece is empty in the save, the lists have it: Ace loads it with somebody who has it and stores it again
void place_lost_its_piece()
{
    for (const uint32_t piece : {kStripEyes, kStripHead}) {
        Player p(piece == kStripEyes ? "the place of the eyes is empty" : "the place of the head is empty");
        p.ready();
        const Save lucia = p.g.s;
        p.choose("strip club"); p.expect(p.until("Now save the game", 400), "on"); p.close(); p.save();
        const Save good = p.g.s;
        Save s = good;
        for (uint32_t& k : s.place[0]) if (k == piece) k = 0;
        p.restart(s); p.ready();
        p.expect(p.sees("not complete. Ace has stored") && p.sees("again in full. Save the game to keep this.") && !p.sees("DON'T SAVE"), "it is mended and said");
        p.expect(p.g.wears(piece) && lucia_same(p.g.s, good), "on her, and every outfit and place as it was");
        p.close(); p.save();
        const Save mended = p.g.s;
        p.quit(); p.g.load(mended, true); for (int i = 0; i < 600; ++i) p.g.step(50);
        p.expect(p.g.wears(piece), "also in the next start without Ace");
        p.start(); p.ready(); p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, lucia), "and Undo is exact");
        p.quit();
    }
}

void gone_for_good()
{
    { // the eyes count as much as the head
        Player p("the stored eyes are gone");
        p.ready();
        p.choose("strip club"); p.expect(p.until("Now save the game", 400), "on"); p.close(); p.save();
        Save s = p.g.s;
        for (uint32_t& k : s.place[0]) if (k == kStripEyes) k = 0;
        p.g.nobody_brings_it = true;
        p.restart(s); p.ready();
        p.expect(p.sees("The eyes in this save are not complete, so they can't show. Press Undo and save. Close the game and start it again. Then put the look on.") && p.sees("DON'T SAVE"), "missing eyes are told, large");
        p.quit();
    }
    Player p("the stored face is gone");
    p.ready();
    p.choose("strip club"); p.expect(p.until("Now save the game", 400), "on"); p.close(); p.save();
    Save s = p.g.s;
    for (uint32_t& k : s.place[0]) if (k == kStripHead) k = 0;
    p.g.nobody_brings_it = true;
    p.restart(s); p.ready();
    p.expect(p.sees("The head in this save is not complete, so it can't show. Press Undo and save.") && p.sees("DON'T SAVE"), "a missing head is told, large");
    p.wait(60); p.close();
    p.expect(p.sees("Load an older save, or press Undo"), "and what to do when it never comes");
    p.quit();
    { std::ofstream f(p.folder / "ace-facetest-journal.txt", std::ios::app); f << "Lucia started\n"; }
    p.g.load(s, true); p.start(); p.wait(100);
    p.expect(p.sees("Load an older save, or press Undo"), "after a crash it is a large Don't save, with an end to the waiting");
}

void wrong_moments()
{
    {
        Player p("undo in another save");
        const Save good = p.g.s;
        Save other = good; // another save of hers: same face, other clothes, a hat on the wheel
        other.outfit[0][kWornRecord] = {{0xC1070020}, {0xC1070021}}; other.active[0] = kWornRecord;
        other.place[0][12] = 0xC1070030; other.place[0][11] = 0xC1070031;
        p.ready();
        p.choose("Nine1Nine"); p.expect(p.until("Now save the game", 400), "on"); p.wait(30);
        p.g.load(other, false); p.wait(40);
        const auto w = p.g.writes;
        p.expect(!p.sees("Still missing") && !p.sees("Missing"), "nothing red after the load");
        p.choose("Read the look"); p.expect(!p.sees("Missing from"), "nor when it is read");
        p.choose("Undo"); p.wait(60);
        p.expect(!p.sees("Still missing"), "no talk of missing pieces in a save without that look");
        p.expect(p.g.writes == w && lucia_same(p.g.s, other), "Undo does not touch a save it does not belong to");
        p.expect(p.sees("nothing to undo"), "and says so");
    }
    {
        Player p("undo, but the save still has the dancer");
        const Save good = p.g.s;
        p.ready();
        p.choose("strip club"); p.expect(p.until("Now save the game", 400), "on"); p.close(); p.save();
        const Save dancer = p.g.s;
        p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, good), "undone");
        p.save(); // an autosave, and the player thinks that was enough
        p.restart(dancer); p.ready();
        p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, good), "Undo works again for the old save");
        p.close(); p.save(); p.restart(p.g.s); p.ready();
        p.expect(p.sees("This is the look from before the test"), "and the last restart confirms it");
        p.choose("Undo"); p.expect(p.sees("nothing to undo"), "nothing more to undo");
    }
    {
        Player p("the first face is not her own");
        const Person& q = *find_person(Who::Lucia, "ali"); // a save with somebody else's face in it already
        KitList look;
        for (auto* l : {&q.face, &q.hair}) for (Kit k : kits(*l)) { look.push_back(k); p.g.base.insert(k.id); }
        for (Kit k : kits(own_look(Who::Lucia).body)) look.push_back(k);
        for (uint32_t slot : {kBaseLook, 0x2750d0b2u, 0x13cbed55u, 0xa714bf1au}) p.g.s.outfit[0][slot] = look;
        p.g.dress_all();
        const Save good = p.g.s;
        p.ready();
        p.choose("Nine1Nine"); p.expect(p.until("Now save the game", 400), "on");
        p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, good), "undone");
        p.choose("strip club");
        p.expect(p.stored(), "the second one can be put on too");
        p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, good), "and undone");
    }
    {
        Player p("the disk is full");
        const Save good = p.g.s;
        fs::create_directories(p.folder / "ace-facetest-lucia-after.txt.new"); // cannot be written
        p.ready();
        p.choose("Nine1Nine"); p.wait(60);
        p.expect(lucia_same(p.g.s, good) && p.g.heads() == 1 && !p.g.wears(kNineHead), "without the files for Undo nothing is put on");
        p.expect(p.sees("Nothing was changed") && p.sees("Undo"), "and it says why");
        fs::remove(p.folder / "ace-facetest-lucia-after.txt.new");
        p.choose("Nine1Nine"); p.expect(p.until("Now save the game", 400), "it works when there is room again");
        p.choose("Undo"); p.expect(p.stored() && lucia_same(p.g.s, good), "and can be undone");
    }
    {
        Player p("too few places");
        for (std::size_t i = 0; i < kPlaces; ++i) if (i != 5 && i != 7 && i != 9 && i != 15) { p.g.s.place[0][i] = 0xC1070020u + static_cast<uint32_t>(i); p.g.s.outfit[0][0xfd375f91].push_back({0xC1070020u + static_cast<uint32_t>(i)}); }
        const Save good = p.g.s;
        p.ready();
        p.choose("Nine1Nine");
        p.wait(20);
        const bool asked = p.sees("Go on?");
        if (asked) {
            p.expect(p.selected().find("Stop") != std::string::npos, "Enter pressed twice by mistake does not say yes");
            p.key(VK_RETURN); p.wait(5);
        }
        p.expect(p.sees("Nothing was changed") || p.sees("Not enough room"), "stopped or refused");
        p.expect(lucia_same(p.g.s, good), "nothing has changed");
    }
    {
        Player p("VANTA comes later"); // V sorts before a: vanta.asi is loaded after this plugin
        const Save good = p.g.s;
        fs::copy_file(home / "vise_core.dll", p.folder / "vanta.asi");
        const HMODULE vanta = LoadLibraryW((p.folder / "vanta.asi").c_str());
        p.ready();
        p.choose("Nine1Nine"); p.wait(20);
        p.expect(p.sees("VANTA is on") && p.g.writes == 0 && p.g.s == good, "refuses beside VANTA");
        FreeLibrary(vanta);
    }
    {
        Player p("the natives go away");
        p.ready();
        p.expect(held() != 0, "the window holds the keyboard");
        p.core->set_native_registry(nullptr);
        p.close();
        p.expect(!held() && !p.window(), "the keyboard comes back even then");
    }
}

// Somebody who presses anything at any time, with loads, switches, saves and loading screens in between.
void anything(unsigned seed)
{
    std::mt19937 dice(seed);
    Player p(("anything " + std::to_string(seed)).c_str());
    p.g.faces_in_outfits = seed % 3 != 0;
    const Save good = p.g.s;
    Save kept = good;
    p.wait(1);
    bool must_warn = false;
    for (int i = 0; i < 70; ++i) {
        const auto what = dice() % 24;
        if (what < 10) p.key(std::array<uint32_t, 5>{VK_DOWN, VK_UP, VK_RETURN, VK_RETURN, VK_HOME}[dice() % 5]);
        else if (what < 15) { p.open(); static const char* all[] = {"Nine1Nine", "strip club", "Undo", "Read"}; const char* c = all[dice() % 4]; if (p.sees(c)) p.choose(c); }
        else if (what == 15) { p.g.me = 1; p.wait(dice() % 4); p.g.me = 0; }
        else if (what == 16) { if (!p.sees("DON'T SAVE")) { p.save(); kept = p.g.s; } }
        else if (what == 17) { p.g.load(dice() % 2 ? good : kept, false); must_warn = false; }
        else if (what == 18) p.g.travel();
        else if (what == 19) p.restart(kept);
        else p.wait(static_cast<double>(dice() % 40));
        must_warn = must_warn || p.sees("DON'T SAVE");
        p.expect(p.g.heads() <= 1, "never two heads");
        if (failures > 20) return;
    }
    for (int i = 0; i < 40 && !(p.sees("Finished") || p.selected().empty()); ++i) p.wait(10);
    p.wait(150);
    p.open();
    if (p.sees("Go on?")) p.choose("Stop");
    p.wait(1);
    if (!p.sees("DON'T SAVE")) { // whatever happened: the four look outfits hold one and the same face
        std::set<uint32_t> faces;
        for (uint32_t slot : {kBaseLook, 0x2750d0b2u, 0x13cbed55u, 0xa714bf1au}) for (Kit k : p.g.s.outfit[0][slot]) if (role_of(Who::Lucia, k.id) == Role::Head) faces.insert(k.id);
        p.expect(faces.size() == 1, "one face in all outfits");
        for (uint32_t k : faces) p.expect(p.g.wears(k), "and it is the one on screen");
        if (faces != std::set<uint32_t>{kNineHead} && faces != std::set<uint32_t>{kStripHead}) p.expect(lucia_same(p.g.s, good), "her own face: then everything is as at the start");
    }
    p.expect(p.g.s.outfit[1] == good.outfit[1] && p.g.s.place[1] == good.place[1], "Jason was never touched");
    p.close();
    p.wait(1);
    p.expect(!p.window() && !held(), "the window can be closed and gives the keyboard back");
}
int run(int argc, wchar_t** argv)
{
    if (argc < 4) return 2; // the plugin, the stand-in for vise_core.dll, a folder. And one part, if only one is wanted, and how many times for "anything"
    source = argv[1];
    // a folder of its own for every run: a virus scanner may still hold the files of the last one
    home = fs::path(argv[3]) / (L"J\u00f6rg M\u00fcller's games " + std::to_wstring(GetCurrentProcessId()));
    std::error_code e;
    fs::remove_all(argv[3], e);
    fs::create_directories(home);
    fs::copy_file(argv[2], home / "vise_core.dll");
    const HMODULE core = LoadLibraryW((home / "vise_core.dll").c_str());
    held = reinterpret_cast<int (*)()>(reinterpret_cast<void*>(GetProcAddress(core, "fake_core_held")));
    if (!held) return 2;
    const std::wstring only = argc > 4 ? argv[4] : L"";
    if (only.empty() || only == L"readme") { readme(true); readme(false); }
    if (only.empty() || only == L"broken") broken();
    if (only.empty() || only == L"wrong") { place_lost_its_piece(); gone_for_good(); wrong_moments(); }
    if (only.empty() || only == L"stored") not_complete();
    if (only.empty() || only == L"anything") for (unsigned i = 1; i <= (argc > 5 ? static_cast<unsigned>(_wtoi(argv[5])) : 12u); ++i) anything(i);
    std::cout << checks << " checks as the player, " << failures << " failures\n";
    if (!failures) fs::remove_all(home, e);
    return failures != 0;
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    try { return run(argc, argv); }
    catch (const std::exception& e) { std::cout << "FAILED " << part << ": stopped with " << e.what() << std::endl; return 1; } // never without a word
}
