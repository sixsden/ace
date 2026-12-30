// The results: four text files in a folder beside the plugin. Every line ends with " ." - a line without it was cut off by a crash
// and does not count. What each line means: README.md
#pragma once
#include "tables.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace ace::index {
std::string to_text(uint8_t catalogue, const Piece& p); // "P ..." as in README.md, without the end
std::string to_text(const Outfit& o);                   // "<id> <piece>[/<state>] ..."

class Store {
public:
    enum File { Models, Pieces, Wardrobes, Progress };
    explicit Store(std::filesystem::path folder, std::string build); // reads what an earlier run left
    bool add(File f, const std::string& lines);     // each with its end. false: could not be written, and nothing more will be
    bool fresh();                                   // models.txt is made anew each time, beside the old one
    bool complete_models();                         // it is whole: now it takes the place of the old one
    bool ok() const { return ok_; }
    bool foreign() const { return foreign_; }       // the files are from another game version

    static uint64_t key(uint8_t catalogue, uint32_t id) { return (uint64_t{catalogue} << 32) | id; }
    std::unordered_set<uint64_t> pieces;            // written in full
    std::unordered_set<uint32_t> finished;          // wardrobes written in full
    std::set<uint32_t> lost;                        // asked for when the game closed without a word
    std::map<uint32_t, int> crashes;                // and how often, until it was read
    std::map<uint32_t, std::set<uint32_t>> gaps;    // wardrobe -> pieces it names that never came
    std::map<uint32_t, int> times;                  // how often a wardrobe was read to the end
    std::size_t missing() const;                    // different pieces that never came
    // pieces seen, but not as something to wear: K for a child, N only in a left-out wardrobe, C part of one, X named and not given
    std::unordered_map<uint32_t, uint8_t> outside;
    bool note(char kind, uint32_t id);              // false: this was known
    std::map<uint32_t, std::string> failed, held;   // and why
    std::string quick;                              // good, odd, bad, or nothing yet
    bool complete = false;
private:
    std::filesystem::path path(File f) const;
    void close_gaps();
    std::filesystem::path folder_;
    std::ofstream out_[4];
    bool ok_ = true, foreign_ = false;
};
} // namespace ace::index
