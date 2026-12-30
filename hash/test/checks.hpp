#pragma once
#include "ace/hash/hash.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>

inline int g_checks = 0, g_failed = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_failed; if (g_failed < 40) std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

inline std::vector<std::uint8_t> read_file(const wchar_t* path)
{
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
