// Only over https, only from GitHub. Sends nothing about the player: the program's name and nothing else.
#pragma once
#include <atomic>

#include "engine.hpp"

// One file, after a click. `name` is for the words the player reads, `size` is the size the file must have.
Bytes fetch(const std::string& name, const std::string& address, std::uint64_t size, const Progress& progress, const std::atomic<bool>& stop);
// A short text. Gives up after a few seconds.
std::string fetch_text(const std::string& address, std::size_t most = 4u << 20);
extern bool fetch_allows_this_pc; // tests only: plain http to 127.0.0.1
