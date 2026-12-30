// Two real threads: one adds and removes pieces in the order of writes of 03E4A090 and 03E4A410 and holds the lock as they do, the
// other reads with the plugin's own Reader. Written by a checker of this plugin. "race_test <seconds>"
#include "tables.hpp"
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
#include <deque>
using namespace ace::index;
static constexpr uint32_t G = 16384;
static uint8_t list0[0x60]; static uint8_t* items; static uint8_t* table; static uint64_t pieces_ptr;
alignas(8) static uint64_t lock_word = 0xffffffff00000000ull;
template<class T> static void W(uint8_t* p, T v) { *reinterpret_cast<volatile T*>(p) = v; std::atomic_signal_fence(std::memory_order_seq_cst); }
template<class T> static T R(const uint8_t* p) { return *reinterpret_cast<const volatile T*>(p); }
struct Mem final : Game {
    Tables t; Mem() { t.pieces = (uint64_t)&pieces_ptr; t.piece_lock = (uint64_t)&lock_word; t.image = 1; t.image_end = 2; }
    const Tables& tables() const override { return t; }
    bool read(uint64_t at, void* to, uint32_t n) override { __try { std::memcpy(to, (void*)at, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
    uint64_t outfit_list(uint64_t) override { return 0; }
    double now_us() override { return 0; }
    bool call(Call&) override { return false; }
};
static uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }
static bool kid(uint32_t id) { return id % 4 == 0; }
static uint32_t ntags(uint32_t id) { return 1 + mix(id) % 6; }
static void truth(uint32_t id, Piece& p) {
    p = {}; p.id = id; p.link = mix(id + 1); p.category = mix(id + 2); p.palette = mix(id + 3); p.number = mix(id + 4);
    for (uint32_t i = 0; i < ntags(id); ++i) { Tag t; t.key = i ? 0x80000000u + i : kPedType; for (uint32_t k = 0; k < 1 + (id + i) % 3; ++k) t.values.push_back(i ? mix(id * 31 + i * 7 + k) : kid(id) ? kKid : 0x1c2b2213u); p.tags.push_back(t); }
    p.versions.resize(1 + id % 2); for (uint32_t i = 0; i < p.versions.size(); ++i) { auto& v = p.versions[i]; v.id = mix(id * 5 + i); v.color = mix(id * 7 + i); v.layer = mix(id * 11 + i); for (auto& f : v.files) f = mix(id * 13 + i); }
}
static uint8_t* tagblock(const std::vector<Tag>& t) { if (t.empty()) return nullptr; auto* a = (uint8_t*)calloc(t.size(), 0x18); for (size_t i = 0; i < t.size(); ++i) { uint8_t* e = a + 0x18 * i; W(e, t[i].key); W<uint32_t>(e + 8, (uint32_t)t[i].values.size()); W<uint32_t>(e + 12, (uint32_t)t[i].values.size()); auto* v = (uint32_t*)malloc(4 * t[i].values.size()); memcpy(v, t[i].values.data(), 4 * t[i].values.size()); W(e + 16, (uint64_t)v); } return a; }
static uint32_t slot_of(uint32_t id, bool add) { for (uint32_t g = (id >> 7) & (G - 1);; g = (g + 1) & (G - 1)) { uint8_t* q = table + g * 0xD0; for (uint32_t k = 0; k < 16; ++k) { if (add ? (q[k] & 0x80) : (q[k] == (id & 0x7F) && R<uint32_t>(q + 16 + 12 * k) == id)) return g * 16 + k; } if (!add) { for (uint32_t k = 0; k < 16; ++k) if (q[k] == 0x80) return ~0u; } } }
static std::atomic<uint64_t> moves{0};
struct Held { Held() { W<uint64_t>((uint8_t*)&lock_word, 0x0000123400000001ull); } ~Held() { W<uint64_t>((uint8_t*)&lock_word, 0xffffffff00000000ull); } };
static void add(uint32_t id) { Held held; // 03E4A090: mark, id, place, references, count + 1, then the copy
    Piece p; truth(id, p);
    const uint32_t s = slot_of(id, true); uint8_t* q = table + (s / 16) * 0xD0; const uint32_t k = s % 16, n = R<uint32_t>(list0 + 0xC);
    W<uint8_t>(q + k, id & 0x7F); W(q + 16 + 12 * k, id); W(q + 20 + 12 * k, n); W<uint16_t>(q + 24 + 12 * k, 1); W(list0 + 0xC, n + 1);
    uint8_t* it = items + 0x58 * uint64_t(n);
    W(it, id); W(it + 4, p.link); W<uint64_t>(it + 8, 0); W<uint64_t>(it + 16, 0);
    auto* st = (uint8_t*)calloc(p.versions.size(), 0xB8);
    for (size_t i = 0; i < p.versions.size(); ++i) { W(st + 0xB8 * i, p.versions[i].id); W(st + 0xB8 * i + 4, p.versions[i].color); W(st + 0xB8 * i + 0x40, p.versions[i].layer); for (int f = 0; f < 4; ++f) W(st + 0xB8 * i + 8 + 8 * f, p.versions[i].files[f]); }
    W(it + 16, (uint64_t)st); W<uint32_t>(it + 8, (uint32_t)p.versions.size()); W<uint32_t>(it + 12, (uint32_t)p.versions.size());
    W(it + 0x18, p.category); W(it + 0x1C, p.palette); W<uint32_t>(it + 0x20, 0); W(it + 0x24, p.number);
    uint8_t* tb = tagblock(p.tags); W(it + 0x30, (uint64_t)tb); W<uint32_t>(it + 0x38, (uint32_t)(p.tags.size() * 0x10001)); W<uint64_t>(it + 0x48, 0); W<uint32_t>(it + 0x50, 0);
}
static void free_tags(uint8_t* a, uint32_t n) { for (uint32_t i = 0; i < n; ++i) { W<uint32_t>(a + 0x18 * i + 0xC, 0); free((void*)R<uint64_t>(a + 0x18 * i + 16)); W<uint32_t>(a + 0x18 * i + 8, 0); W<uint64_t>(a + 0x18 * i + 16, 0); } free(a); }
static std::atomic<int> stall{0}; // for the still picture: stop in the middle of a move
static std::atomic<bool> stopped{false}, resume{false};
static void drop(uint32_t id) { Held held; ++moves; // 03E4A410
    const uint32_t s = slot_of(id, false); uint8_t* q = table + (s / 16) * 0xD0; uint32_t k = s % 16; const uint32_t place = R<uint32_t>(q + 20 + 12 * k);
    uint32_t used = 0; while (used < 16 && !(q[used] & 0x80)) ++used;
    if (used < 16 && k != used - 1) { const uint32_t l = used - 1; W<uint8_t>(q + k, q[l]); W(q + 24 + 12 * k, R<uint32_t>(q + 24 + 12 * l)); W(q + 16 + 12 * k, R<uint64_t>(q + 16 + 12 * l)); k = l; }
    W<uint8_t>(q + k, 0x80);
    const uint32_t last = R<uint32_t>(list0 + 0xC) - 1; uint8_t *a = items + 0x58 * uint64_t(place), *b = items + 0x58 * uint64_t(last);
    if (place != last) {
        const uint32_t s2 = slot_of(R<uint32_t>(b), false); W(table + (s2 / 16) * 0xD0 + 20 + 12 * (s2 % 16), place);          // 03E4A85E
        W(a, R<uint64_t>(b));                                                                                                  // 03E4A890 id and template
        void* old = (void*)R<uint64_t>(a + 16); W<uint32_t>(a + 12, 0); free(old); W<uint64_t>(a + 8, R<uint64_t>(b + 8)); W(a + 16, R<uint64_t>(b + 16)); W<uint64_t>(b + 8, 0); W<uint64_t>(b + 16, 0); // 055682B0
        W(a + 0x18, R<uint64_t>(b + 0x18)); W(a + 0x20, R<uint64_t>(b + 0x20));                                                // 03E4A89E
        if (stall.load() == 1) { stopped = true; while (!resume) Sleep(0); stall = 0; }
        if (R<uint16_t>(a + 0x3A)) free_tags((uint8_t*)R<uint64_t>(a + 0x30), R<uint16_t>(a + 0x3A));                           // 03E4A8C0
        W(a + 0x30, R<uint64_t>(b + 0x30)); W(a + 0x38, R<uint32_t>(b + 0x38)); W<uint64_t>(b + 0x30, 0); W<uint32_t>(b + 0x38, 0); // 03E4A904
    } else { free((void*)R<uint64_t>(b + 16)); W<uint32_t>(b + 12, 0); if (R<uint16_t>(b + 0x3A)) free_tags((uint8_t*)R<uint64_t>(b + 0x30), R<uint16_t>(b + 0x3A)); W<uint32_t>(b + 0x38, 0); }
    W(list0 + 0xC, last);
}
int main(int argc, char** argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0); int failed = 0; const int seconds = argc > 1 ? atoi(argv[1]) : 20;
    items = (uint8_t*)calloc(60000, 0x58); table = (uint8_t*)malloc(G * 0xD0); for (uint32_t g = 0; g < G; ++g) memset(table + g * 0xD0, 0x80, 16);
    pieces_ptr = (uint64_t)list0; W<uint32_t>(list0 + 8, 60000); W<uint64_t>(list0 + 16, (uint64_t)items); W<uint32_t>(list0 + 0x18, G); W<uint64_t>(list0 + 0x20, (uint64_t)table); list0[0x28] = 1;
    uint32_t next = 1000; for (int i = 0; i < 20000; ++i) add(mix(next++));
    Mem mem; Reader reader(mem);
    { // the still picture: the last piece is for a child, the one that goes is not
        uint32_t a, b; do a = mix(next++); while (kid(a)); add(a); do b = mix(next++); while (!kid(b)); add(b);
        stall = 1; std::thread t([&] { drop(a); }); while (!stopped) Sleep(0);
        Piece got, want; truth(b, want); const Got g = reader.piece(0, b, got);
        failed += g != Got::Moved;
        printf("%s stopped in the middle of a move, with the lock held: answer %d\n", g == Got::Moved ? "ok    " : "FAILED", static_cast<int>(g));
        resume = true; t.join(); drop(b);
    }
    std::atomic<bool> end{false}; std::atomic<uint32_t> lo{0}, hi{0};
    std::vector<uint32_t> ring(1 << 20);
    std::thread worker([&] { // wardrobe A goes while wardrobe B, at the end of the list, is there
        uint32_t w = 0; auto put = [&](int n) { const uint32_t from = w; for (int i = 0; i < n; ++i) { ring[w++ & 0xFFFFF] = mix(next); add(mix(next++)); } return from; };
        uint32_t a = put(60);
        while (!end) { if (w % 256 < 60) Sleep(0); const uint32_t b = put(60); lo = b; hi = w; for (uint32_t i = a; i < b; ++i) drop(ring[i & 0xFFFFF]); a = b; }
    });
    uint64_t yes = 0, wrong = 0, moved = 0, no = 0, bad = 0, kidlost = 0; const auto until = GetTickCount64() + 1000ull * seconds;
    while (GetTickCount64() < until) {
        const uint32_t l = lo, h = hi; if (l >= h) continue;
        for (uint32_t i = l; i < h; ++i) { const uint32_t id = ring[i & 0xFFFFF]; Piece got, want; const Got g = reader.piece(0, id, got); if (g == Got::Moved) ++moved; else if (g == Got::No) ++no; else if (g == Got::Bad) ++bad; else { ++yes; truth(id, want); if (!(got == want)) { ++wrong; kidlost += for_a_child(want.tags) && !for_a_child(got.tags); } } }
    }
    end = true; worker.join();
    failed += wrong || yes < 1000 || moves.load() < 1000;
    printf("%s two threads, %d s: read %llu, wrong %llu (a child's mark lost in %llu), noticed as moved %llu, odd %llu, not there %llu, moves %llu\n", wrong || yes < 1000 ? "FAILED" : "ok    ", seconds, yes, wrong, kidlost, moved, bad, no, moves.load());
    printf("race: %d failures\n", failed);
    return failed != 0;
}
