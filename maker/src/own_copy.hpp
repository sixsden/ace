// A piece in memory of our own, laid out like the game's. The game's add step makes a deep copy of it (03E4A090 -> 05449DE0 -> 0544A0E0),
// so it only has to live during that call: the save loader does the same with a copy of its own (027CBDA0)
#pragma once
#include "tables.hpp"
#include <memory>

namespace ace::maker {
class OwnCopy {
public:
    OwnCopy(const Piece& p, const Addresses& kinds);
    uint64_t at() const { return at_; }
private:
    uint8_t* take(std::size_t bytes);
    void tags(uint8_t* where, const std::vector<Tag>& l);
    template <std::size_t N> void rows(uint8_t* where, const std::vector<Row<N>>& l);
    std::vector<std::unique_ptr<uint64_t[]>> blocks_;
    uint64_t at_ = 0;
};
} // namespace ace::maker
