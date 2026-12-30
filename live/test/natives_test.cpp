// How the answer of a native is read, for every type Ace asks for. The rest of live/ is tested with the pretend game of facetest/ and actions/.
#include "ace/live/natives.hpp"
#include <cstdio>

using namespace ace::live;
namespace {
int failures = 0;
void expect(bool good, const char* what) { if (!good) ++failures, std::printf("FAILED %s\n", what); }

struct Game final : Natives {
    uint64_t answer[4]{};
    Call last;
    bool answers = true;
    bool call(Call& c) override { last = c; for (int i = 0; i < 4; ++i) c.returns[i] = answer[i]; return answers; }
    int outfits(uint64_t, uint32_t*, int) override { return -1; }
};
constexpr uint64_t bits(float f) { return std::bit_cast<uint32_t>(f); }
} // namespace

int main()
{
    Game g;
    constexpr uint64_t rubbish = uint64_t{0xDEADBEEF} << 32; // the game leaves old things in the upper half
    for (const float f : {0.044f, 0.f, -1.5f, 1e9f, 3.25f}) {
        g.answer[0] = bits(f) | rubbish;
        const auto is = g.ask<float>(1);
        expect(is && std::bit_cast<uint32_t>(*is) == bits(f), "a float is read by its bits, not as a whole number");
    }
    g.answer[0] = 7 | rubbish;
    expect(g.ask<int32_t>(1) == 7 && g.ask<uint32_t>(1) == 7u, "a whole number");
    g.answer[0] = 0xFFFFFFFF;
    expect(g.ask<int32_t>(1) == -1, "a whole number below zero");
    g.answer[0] = rubbish;
    expect(g.ask<bool>(1) == false, "a bool is only the lower half");
    g.answer[0] = 0x1122334455667788; g.answer[1] = 9;
    expect(g.ask<uint64_t>(1) == 0x1122334455667788u, "a number of 64 bits");
    expect(g.ask<Handle>(1) == Handle{0x1122334455667788, 9}, "a handle");
    g.answer[0] = bits(1.5f) | bits(-2.f) << 32; g.answer[1] = bits(3.f);
    const auto v = g.ask<Vec3>(1);
    expect(v && v->x == 1.5f && v->y == -2.f && v->z == 3.f, "a place");
    (void)g.ask<float>(1, 0.25f, 3, true);
    expect(g.last.count == 3 && g.last.args[0] == bits(.25f) && g.last.args[1] == 3 && g.last.args[2] == 1, "what is sent");
    g.answers = false;
    expect(!g.ask<float>(1) && !g.ask<bool>(1) && !g.ask<Vec3>(1), "no answer is nothing, never 0");
    std::printf("natives_test: %d failures\n", failures);
    return failures != 0;
}
