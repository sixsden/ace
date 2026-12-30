#pragma once
#include "ace/swap/swap.hpp"
#include <algorithm>
#include <cstdio>
#include <set>

inline int g_checks = 0, g_failed = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_failed; if (g_failed < 40) std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

using namespace ace::swap;

// a clean save: the character's own look, a shirt and trousers, a hat and glasses in their places
inline State clean(Who who)
{
    State s; s.who = who;
    const Person& own = own_look(who);
    KitList look = kits(own.face);
    for (auto* l : {&own.hair, &own.body}) for (Kit k : kits(*l)) look.push_back(k);
    s.records = {{0x2750d0b2, look}, {kBaseLook, look}, {0x13cbed55, {}}, {kWornRecord, {{0x11111111}, {0x22222222, 0x1e2f0834}}}, {0xfefd631d, {{0x33333333}, {0x44444444}}}};
    s.places[0] = 0x55555551; s.places[1] = 0x55555552; s.places[2] = 0x55555553; s.places[12] = 0x55555554;
    s.hair_rows = {0x07f3877b};
    return s;
}
inline Request want(const char* person, int parts = -1) { Request r; r.person = person; r.parts = parts; return r; }
inline bool in(const KitList& l, uint32_t id) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == id; }); }
inline std::set<uint32_t> heads(Who w, const KitList& l) { std::set<uint32_t> s; for (Kit k : l) if (role_of(w, k.id) == Role::Head) s.insert(k.id); return s; }
