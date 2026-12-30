// Shared by the tests: both lists, checks, and a character to change.
#pragma once
#include "ace/share/share.hpp"
#include "checks.hpp"          // hash/test: CHECK, read_file
#include <cstring>
#include <random>
using namespace ace;
using namespace ace::share;
using u32 = std::uint32_t;

struct Data {
    hash::Table table;
    items::Index index;
    share::Lists lists{table, &index};
    bool open(int argc, char** argv)
    {
        if (argc < 3) { std::puts("give ace-hash.bin and ace-items.bin"); return false; }
        const auto w = [](const char* s) { return std::wstring(s, s + std::strlen(s)); };
        return table.open(w(argv[1]).c_str()) == hash::FileError::None && index.open(w(argv[2]).c_str()) == items::Error::none;
    }
};
inline KitList own_kits(Who who)
{
    KitList l;
    const swap::Person& own = swap::own_look(who);
    for (auto* x : {&own.face, &own.body, &own.hair}) for (Kit k : swap::kits(*x)) l.push_back(k);
    return l;
}
// a character as the game has it: three look outfits, the outfit worn, a saved one
inline State character(Who who, KitList worn, KitList saved = {})
{
    State s;
    s.who = who;
    const KitList look = own_kits(who);
    s.records = {{0xa714bf1a, look}, {0x2750d0b2, look}, {swap::kBaseLook, look}, {swap::kWornRecord, std::move(worn)}, {0xfefd631d, std::move(saved)}};
    s.places[0] = 0x55555551; s.places[1] = 0x55555552; s.places[22] = 0x55555553;
    return s;
}
