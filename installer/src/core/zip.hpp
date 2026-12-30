// Reads a ZIP from memory. Anything odd in it (paths that lead out, links, wrong checksums) is refused as a whole.
#pragma once
#include "base.hpp"

struct ZipFile {
    std::string name; // always with /
    Data data;
};
std::vector<ZipFile> unzip(const Bytes& zip);
bool safe_name(std::string_view name); // relative, no .., no drive, no device names, no odd characters
bool inflate(const std::uint8_t* in, std::size_t n, std::uint8_t* out, std::size_t size); // must fill `out` exactly
