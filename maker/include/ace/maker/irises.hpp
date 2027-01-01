// The pictures of an iris the game has: 14, counted in Ace's scan of the running game (2,110 pairs of eyes, 1,062 shapes of an eyeball).
// A pair of eyes is an eyeball made for one head, and one of these. So a pair with another color is the same piece with another picture.
#pragma once
#include <cstdint>
#include <iterator>

namespace ace::maker {
struct Iris { uint64_t picture; const char* name; uint32_t rgb; }; // as it looks in the game, on Lucia in the sun
inline constexpr uint32_t kEyes = 0xea24b45e; // the layer of eyes
inline constexpr Iris kIrises[] = {
    {0x307eedd0f1687fbc, "Honey", 0xA0713A}, // 703 pieces
    {0x047a0ccd9ec53d59, "Brown", 0x8A5A34}, // 585 pieces
    {0x794f6d1c8c269f94, "Cocoa", 0x5E3A1E}, // 377 pieces
    {0xbee188857a5fbf11, "Amber", 0xC08D4C}, // 288 pieces
    {0x429453b7a2eb9980, "Bronze", 0x7A5430}, // 50 pieces
    {0x39e23c8d94a8e2a1, "Ice", 0x9CC0CC}, // 37 pieces
    {0x1955d5c1bb8a433b, "Steel", 0x7E9490}, // 18 pieces
    {0xf4840ef42714d070, "Blue", 0x4F7FA8}, // 18 pieces
    {0x242b967b64e4e425, "Sage", 0xA3B3A4}, // 12 pieces
    {0x8bd44f831a9c0af5, "Dark", 0x4A2F1C}, // 10 pieces
    {0x306fbb5e62012af7, "Copper", 0x844F26}, // 5 pieces
    {0xacfb3becebe4ffa9, "Green", 0x4E8062}, // 3 pieces
    {0x8328e89d3833a52b, "Gray", 0x9A9C92}, // 2 pieces
    {0x84a890b1c4906038, "Slate", 0x8A9BAE}, // 2 pieces
};
constexpr const Iris* iris(uint64_t picture) { for (const Iris& i : kIrises) if (i.picture == picture) return &i; return nullptr; }
} // namespace ace::maker
