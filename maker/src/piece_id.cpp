#include "piece_id.hpp"
#include "text.hpp"
#include <bit>
#include <cstring>

namespace ace::maker {
std::array<uint8_t, 32> sha256(const std::string& text)
{
    static constexpr uint32_t k[64]{
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    std::array<uint32_t, 8> h{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string m = text + '\x80';
    while (m.size() % 64 != 56) m += '\0';
    const uint64_t bits = uint64_t{text.size()} * 8;
    for (int i = 56; i >= 0; i -= 8) m += static_cast<char>(bits >> i & 0xFF);
    for (std::size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[64];
        for (std::size_t i = 0; i < 16; ++i) { w[i] = 0; for (std::size_t b = 0; b < 4; ++b) w[i] = w[i] << 8 | static_cast<uint8_t>(m[at + i * 4 + b]); }
        for (std::size_t i = 16; i < 64; ++i) w[i] = w[i - 16] + w[i - 7] + (std::rotr(w[i - 15], 7) ^ std::rotr(w[i - 15], 18) ^ w[i - 15] >> 3) + (std::rotr(w[i - 2], 17) ^ std::rotr(w[i - 2], 19) ^ w[i - 2] >> 10);
        auto s = h;
        for (std::size_t i = 0; i < 64; ++i) {
            const uint32_t a = s[7] + (std::rotr(s[4], 6) ^ std::rotr(s[4], 11) ^ std::rotr(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
            const uint32_t b = (std::rotr(s[0], 2) ^ std::rotr(s[0], 13) ^ std::rotr(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
            s = {a + b, s[0], s[1], s[2], s[3] + a, s[4], s[5], s[6]};
        }
        for (std::size_t i = 0; i < 8; ++i) h[i] += s[i];
    }
    std::array<uint8_t, 32> out;
    for (std::size_t i = 0; i < 32; ++i) out[i] = static_cast<uint8_t>(h[i / 4] >> (24 - 8 * (i % 4)));
    return out;
}
uint32_t id_of(const Choice& c)
{
    if (!c.original || (c.pattern != 0) + (c.palette != 0) + (c.picture != 0) == 0 || (c.picture && (c.pattern || c.palette || c.test))) return 0;
    if (c.picture) {
        const auto d = sha256("ace-piece-3|" + hex(c.original) + "|" + hex(c.picture, 16));
        uint32_t id = 0;
        std::memcpy(&id, d.data(), 4);
        return id;
    }
    std::string s = std::string("ace-piece-") + (c.test == 1 ? "1|" : "2|") + hex(c.original) + "|" + hex(c.pattern) + "|" + hex(c.palette);
    for (uint8_t n : c.palette ? c.numbers : std::array<uint8_t, 3>{}) s += "|" + std::to_string(n);
    const auto d = sha256(s + (c.test == 1 ? "|0" : c.test == 2 ? "|-|0" : "|00000000|0"));
    uint32_t id = 0;
    std::memcpy(&id, d.data(), 4);
    return id;
}
} // namespace ace::maker
