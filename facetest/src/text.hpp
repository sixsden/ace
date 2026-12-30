#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace ace::facetest {
inline std::string hex(uint32_t v) { char b[12]; std::snprintf(b, sizeof b, "%08x", v); return b; }
inline std::string hex64(uint64_t v) { char b[20]; std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v)); return b; }
inline std::vector<std::string> wrap(const std::string& s, std::size_t width) // whole words
{
    std::vector<std::string> out;
    std::string line;
    for (std::size_t at = 0; at < s.size();) {
        const std::size_t space = s.find(' ', at);
        const std::string word = s.substr(at, space == std::string::npos ? space : space - at);
        if (!line.empty() && line.size() + 1 + word.size() > width) { out.push_back(line); line.clear(); }
        line += (line.empty() ? "" : " ") + word;
        at = space == std::string::npos ? s.size() : space + 1;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}
} // namespace ace::facetest
