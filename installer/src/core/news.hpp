// New versions on GitHub: what the two lists of releases say, and how much of it this installer believes.
#pragma once
#include <optional>

#include "vise.hpp"

struct AceRelease {
    std::string version, label; // "0.2.0", "4 January 2027"
    std::uint64_t size = 0;
    std::string sha;
};
struct News {
    bool vise_heard = false, ace_heard = false; // there was an answer
    std::optional<ViseVersion> vise;            // the newest one that can be used here
    std::optional<AceRelease> ace;
    std::string ace_page;                       // the newest release of Ace, whether its files can be used here or not
};

// Always these two addresses. Every download address is built from fixed words and a checked version.
extern const char* const kViseNews;
extern const char* const kAceNews;
std::string ace_address(const AceRelease& r);

bool right_version(std::string_view v); // digits and dots only
void read_vise_news(const std::string& answer, News& news); // anything odd is left out, without a word
void read_ace_news(const std::string& answer, const std::string& mine, News& news); // `mine`: the version in this installer

struct AceKind { const char* name; std::uint64_t least, most; };
const std::vector<AceKind>& ace_kinds(); // the seven files
AceBuild open_ace(const Bytes& zip, const AceRelease& r, const AceBuild& mine); // exactly these seven files. Throws in plain words
