// Ace share codes: what every SaveGarage code has in common. Header only, C++20, standard library only.
//
//   Error, Result       one value or one of SaveGarage's error codes
//   BitWriter/BitReader most significant bit first, with Elias gamma numbers
//   crc32, checksum24   zlib's CRC-32 and the 24-bit checksum of the SG2/SGV2/SGP3 codes
//   crockford, base62, base64url   the three ways a code is written as text
//   RefTable            a value written as its place in an append-only table, or whole when the table lacks it
//
// The layouts follow SaveGarage's docs/outfit-share.md and docs/vehicle-share.md (engine/sharecode2.py). Everything
// read here comes from strangers: every read is bounds-checked and a failed read says so instead of throwing. There are
// no mutable globals, so any number of threads may read at once. Only std::vector/std::string can throw (out of
// memory); the public functions of outfits.hpp and its siblings catch that.
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ace::codes {

// ---------------------------------------------------------------- errors
// The names are SaveGarage's (engine/outfitshare.py, engine/vehicleshare.py), so a report from either tool means the
// same thing. no_memory is Ace's own.
enum class Error : std::uint8_t {
    none,
    share_empty,            // nothing was pasted
    share_too_long,         // more characters than any real code has
    share_not_code,         // no SaveGarage code in the text
    share_outfit_code,      // an outfit code where a car code is expected
    share_version,          // made by a newer version (of the format or of its tables)
    share_checksum,         // a character is wrong or missing
    share_bad_code,         // the checksum is right, the content is not valid
    share_bad_file,         // not a valid share file
    share_too_big,          // the file is over the size or count limit
    share_base_changed,     // a car written as changes from a build that is different here
    share_unknown_model,    // a car model the catalog does not have
    share_unsupported,      // something the format has no place for
    no_memory,
};

// The machine name, for logs: "share_checksum".
constexpr std::string_view error_name(Error e) noexcept {
    switch (e) {
    case Error::none: return "none";
    case Error::share_empty: return "share_empty";
    case Error::share_too_long: return "share_too_long";
    case Error::share_not_code: return "share_not_code";
    case Error::share_outfit_code: return "share_outfit_code";
    case Error::share_version: return "share_version";
    case Error::share_checksum: return "share_checksum";
    case Error::share_bad_code: return "share_bad_code";
    case Error::share_bad_file: return "share_bad_file";
    case Error::share_too_big: return "share_too_big";
    case Error::share_base_changed: return "share_base_changed";
    case Error::share_unknown_model: return "share_unknown_model";
    case Error::share_unsupported: return "share_unsupported";
    case Error::no_memory: return "no_memory";
    }
    return "unknown";
}

// The sentence to show the player.
constexpr std::string_view error_message(Error e) noexcept {
    switch (e) {
    case Error::none: return "";
    case Error::share_empty: return "There is nothing to read yet. Copy a share code, then paste it here.";
    case Error::share_too_long: return "That text is too long to be a share code. Copy only the code and try again.";
    case Error::share_not_code: return "No share code was found. Copy only the code: it starts with SG2-, SGV2- or SGBODY1-.";
    case Error::share_outfit_code: return "This is an outfit code, not a car code. Import it from the outfits page.";
    case Error::share_version: return "This was made with a newer version. Update Ace, then try again.";
    case Error::share_checksum: return "A character in this code is wrong or missing. Copy the whole code again.";
    case Error::share_bad_code: return "This code was copied correctly, but what it contains is not valid, so it was not used.";
    case Error::share_bad_file: return "This file is damaged or is not the right kind of share file.";
    case Error::share_too_big: return "This file is too big or has too many entries.";
    case Error::share_base_changed: return "This code depends on a car build that is different here. Ask for the car as a file instead.";
    case Error::share_unknown_model: return "This code is for a car that Ace does not know yet.";
    case Error::share_unsupported: return "Part of this cannot be put into a share code.";
    case Error::no_memory: return "There was not enough memory to do that. Close something and try again.";
    }
    return "Something went wrong.";
}

// Either a value or an error, never both. value() may only be used when ok().
template <class T>
class [[nodiscard]] Result {
public:
    Result(T value) noexcept(std::is_nothrow_move_constructible_v<T>) : value_(std::move(value)) {}
    Result(Error error) noexcept : error_(error) {}

    bool ok() const noexcept { return value_.has_value(); }
    explicit operator bool() const noexcept { return ok(); }
    Error error() const noexcept { return error_; }
    std::string_view message() const noexcept { return error_message(error_); }
    T& value() & noexcept { return *value_; }
    const T& value() const& noexcept { return *value_; }
    T&& value() && noexcept { return *std::move(value_); }

private:
    std::optional<T> value_;
    Error error_ = Error::none;
};

// ---------------------------------------------------------------- bits
// `count` bits, the first one in the top bit of bytes[0]. The unused low bits of the last byte are 0.
struct Bits {
    std::vector<std::uint8_t> bytes;
    std::size_t count = 0;

    bool operator==(const Bits&) const = default;
};

class BitWriter {
public:
    // The low `width` (0-32) bits of `value`.
    void put(std::uint32_t value, unsigned width) {
        while (width > 0) {
            const unsigned used = bits_.count % 8;
            if (used == 0) bits_.bytes.push_back(0);
            const unsigned take = std::min(width, 8 - used);
            const std::uint32_t part = (value >> (width - take)) & ((1u << take) - 1);
            bits_.bytes.back() |= static_cast<std::uint8_t>(part << (8 - used - take));
            bits_.count += take;
            width -= take;
        }
    }
    // The Elias gamma code of n + 1: one bit for 0, three for 1 and 2, five for 3 to 6... n below 2^32 - 1.
    void gamma(std::uint32_t n) {
        const unsigned length = static_cast<unsigned>(std::bit_width(n + 1));
        put(0, length - 1);
        put(n + 1, length);
    }
    const Bits& bits() const noexcept { return bits_; }
    Bits take() noexcept { return std::exchange(bits_, Bits{}); }

private:
    Bits bits_;
};

// Reads from bits it does not own. Reading past the end gives 0 and turns ok() false for good, so a caller may read a
// few fields and check once, but must check before using a value as a count or an index.
class BitReader {
public:
    explicit BitReader(const Bits& bits) noexcept : bits_(&bits) {}
    explicit BitReader(const Bits&&) = delete;

    std::uint32_t get(unsigned width) noexcept {      // width 0-32
        if (!ok_ || width > left()) {
            ok_ = false;
            return 0;
        }
        std::uint32_t value = 0;
        while (width > 0) {
            const unsigned used = at_ % 8;
            const unsigned take = std::min(width, 8 - used);
            const std::uint32_t part = (bits_->bytes[at_ / 8] >> (8 - used - take)) & ((1u << take) - 1);
            value = (value << take) | part;
            at_ += take;
            width -= take;
        }
        return value;
    }
    std::uint32_t gamma() noexcept {
        unsigned zeros = 0;
        while (get(1) == 0) {
            if (!ok_ || ++zeros > kMaxGammaZeros) {
                ok_ = false;
                return 0;
            }
        }
        const std::uint32_t low = get(zeros);
        return ok_ ? ((1u << zeros) | low) - 1 : 0;
    }
    void fail() noexcept { ok_ = false; }
    bool ok() const noexcept { return ok_; }
    std::size_t at() const noexcept { return at_; }
    std::size_t left() const noexcept { return bits_->count - at_; }

private:
    static constexpr unsigned kMaxGammaZeros = 24;    // SaveGarage's own limit
    const Bits* bits_;
    std::size_t at_ = 0;
    bool ok_ = true;
};

// ---------------------------------------------------------------- checksums
namespace detail {
constexpr std::array<std::uint32_t, 256> make_crc_table() noexcept {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ ((c & 1) != 0 ? 0xedb88320u : 0u);
        table[i] = c;
    }
    return table;
}
inline constexpr std::array<std::uint32_t, 256> kCrcTable = make_crc_table();
}  // namespace detail

// CRC-32 (zlib, PNG) a piece at a time. value() does not end it, so the checksum of every prefix is one pass.
class Crc32 {
public:
    constexpr void add(std::uint8_t byte) noexcept { state_ = (state_ >> 8) ^ detail::kCrcTable[(state_ ^ byte) & 0xff]; }
    constexpr void add(std::span<const std::uint8_t> bytes) noexcept {
        for (const std::uint8_t b : bytes) add(b);
    }
    constexpr void add(std::string_view text) noexcept {
        for (const char c : text) add(static_cast<std::uint8_t>(c));
    }
    constexpr std::uint32_t value() const noexcept { return ~state_; }

private:
    std::uint32_t state_ = 0xffffffffu;
};

inline constexpr unsigned kChecksumBits = 24;
inline constexpr std::size_t kMaxCodeBits = 0xffff;   // the checksum covers the number of bits as a 16-bit number

// The checksum of the short codes: the low 24 bits of the CRC-32 of the head's letters ("SG2L", "SGV2"), the bits as
// zero-padded bytes, and their number, big-endian.
constexpr std::uint32_t finish_checksum24(Crc32 crc, std::size_t count) noexcept {
    crc.add(static_cast<std::uint8_t>(count >> 8));
    crc.add(static_cast<std::uint8_t>(count));
    return crc.value() & ((1u << kChecksumBits) - 1);
}
inline std::uint32_t checksum24(std::string_view head, const Bits& bits) noexcept {
    Crc32 crc;
    crc.add(head);
    crc.add(bits.bytes);
    return finish_checksum24(crc, bits.count);
}

// ---------------------------------------------------------------- text
inline constexpr std::string_view kCrockford = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
inline constexpr std::string_view kBase62 = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
inline constexpr std::string_view kBase64Url = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

namespace detail {
constexpr std::array<std::int8_t, 256> make_digits(std::string_view alphabet, bool typed) noexcept {
    std::array<std::int8_t, 256> digits{};
    digits.fill(-1);
    for (std::size_t i = 0; i < alphabet.size(); ++i) {
        const auto c = static_cast<unsigned char>(alphabet[i]);
        digits[c] = static_cast<std::int8_t>(i);
        if (typed && c >= 'A') digits[c + 32] = static_cast<std::int8_t>(i);
    }
    if (typed) {                                      // letters people mix up with digits
        for (const char c : {'O', 'o'}) digits[static_cast<unsigned char>(c)] = 0;
        for (const char c : {'I', 'i', 'L', 'l'}) digits[static_cast<unsigned char>(c)] = 1;
    }
    return digits;
}
inline constexpr auto kCrockfordDigits = make_digits(kCrockford, true);
inline constexpr auto kBase62Digits = make_digits(kBase62, false);
inline constexpr auto kBase64UrlDigits = make_digits(kBase64Url, false);
}  // namespace detail

// A character's value, or -1.
constexpr int crockford_digit(char c) noexcept { return detail::kCrockfordDigits[static_cast<unsigned char>(c)]; }
constexpr int base62_digit(char c) noexcept { return detail::kBase62Digits[static_cast<unsigned char>(c)]; }
constexpr int base64url_digit(char c) noexcept { return detail::kBase64UrlDigits[static_cast<unsigned char>(c)]; }

// Crockford's base32 (outfit and preset codes): the checksum, the bits and zero bits to a whole character, in groups of
// five with a dash between. Empty when there are more than kMaxCodeBits bits.
inline std::string to_crockford(std::string_view head, const Bits& fields) {
    const std::size_t pad = (5 - (kChecksumBits + fields.count) % 5) % 5;
    if (fields.count + pad > kMaxCodeBits) return {};
    Bits padded = fields;
    padded.count += pad;
    padded.bytes.resize((padded.count + 7) / 8);
    BitWriter all;
    all.put(checksum24(head, padded), kChecksumBits);
    for (const std::uint8_t b : padded.bytes) all.put(b, 8);
    const Bits& bits = all.bits();
    BitReader reader(bits);
    std::string text;
    for (std::size_t i = 0; i < (kChecksumBits + padded.count) / 5; ++i) {
        if (i != 0 && i % 5 == 0) text += '-';
        text += kCrockford[reader.get(5)];
    }
    return text;
}

// The bits of a code's data (dashes ignored), its padding included. False when a character is not Crockford's or the
// checksum is wrong.
inline bool from_crockford(std::string_view head, std::string_view data, Bits& out) {
    BitWriter all;
    for (const char c : data) {
        if (c == '-') continue;
        const int digit = crockford_digit(c);
        if (digit < 0 || all.bits().count > kChecksumBits + kMaxCodeBits) return false;
        all.put(static_cast<std::uint32_t>(digit), 5);
    }
    Bits bits = all.take();
    if (bits.count <= kChecksumBits || bits.count - kChecksumBits > kMaxCodeBits) return false;
    const std::uint32_t want = (std::uint32_t{bits.bytes[0]} << 16) | (std::uint32_t{bits.bytes[1]} << 8) | bits.bytes[2];
    bits.bytes.erase(bits.bytes.begin(), bits.bytes.begin() + kChecksumBits / 8);
    bits.count -= kChecksumBits;
    if (checksum24(head, bits) != want) return false;
    out = std::move(bits);
    return true;
}

// Base 62 (car codes): a 1 bit, the checksum and the bits as one big number, so the length is exact. The work grows with
// the square of the length, which is why both ways stop at kMaxCodeBits (about 11,000 characters, a few milliseconds).
inline std::string to_base62(std::string_view head, const Bits& fields) {
    if (fields.count > kMaxCodeBits) return {};
    // The number, least significant 32 bits first.
    const std::size_t total = 1 + kChecksumBits + fields.count;
    std::vector<std::uint32_t> number((total + 31) / 32);
    std::size_t place = total;
    const auto push = [&](std::uint32_t value, unsigned width) {
        for (unsigned i = width; i-- > 0;) {
            --place;
            number[place / 32] |= ((value >> i) & 1u) << (place % 32);
        }
    };
    push(1, 1);
    push(checksum24(head, fields), kChecksumBits);
    BitReader reader(fields);
    for (std::size_t i = 0; i < fields.count; ++i) push(reader.get(1), 1);

    constexpr std::uint32_t kStep = 62u * 62 * 62 * 62 * 62;
    std::string text;                                 // backwards
    while (!number.empty()) {
        std::uint64_t rest = 0;
        for (std::size_t i = number.size(); i-- > 0;) {
            rest = (rest << 32) | number[i];
            number[i] = static_cast<std::uint32_t>(rest / kStep);
            rest %= kStep;
        }
        while (!number.empty() && number.back() == 0) number.pop_back();
        for (int k = 0; k < 5 && (rest != 0 || !number.empty()); ++k) {
            text += kBase62[static_cast<std::size_t>(rest % 62)];
            rest /= 62;
        }
    }
    std::reverse(text.begin(), text.end());
    return text;
}

inline bool from_base62(std::string_view head, std::string_view data, Bits& out) {
    if (data.empty() || data.front() == '0' || data.size() > (kMaxCodeBits + kChecksumBits + 1) / 5) return false;
    std::vector<std::uint32_t> number;
    for (std::size_t at = 0; at < data.size();) {
        std::uint32_t value = 0, scale = 1;
        for (int k = 0; k < 5 && at < data.size(); ++k, ++at) {
            const int digit = base62_digit(data[at]);
            if (digit < 0) return false;
            value = value * 62 + static_cast<std::uint32_t>(digit);
            scale *= 62;
        }
        std::uint64_t carry = value;
        for (std::uint32_t& limb : number) {
            carry += std::uint64_t{limb} * scale;
            limb = static_cast<std::uint32_t>(carry);
            carry >>= 32;
        }
        if (carry != 0) number.push_back(static_cast<std::uint32_t>(carry));
    }
    if (number.empty()) return false;
    const std::size_t total = number.size() * 32 - static_cast<std::size_t>(std::countl_zero(number.back()));
    if (total <= 1 + kChecksumBits || total - 1 - kChecksumBits > kMaxCodeBits) return false;
    std::size_t place = total - 1;                    // past the leading 1
    const auto pull = [&] {
        --place;
        return (number[place / 32] >> (place % 32)) & 1u;
    };
    std::uint32_t want = 0;
    for (unsigned i = 0; i < kChecksumBits; ++i) want = (want << 1) | pull();
    BitWriter fields;
    while (place > 0) fields.put(pull(), 1);
    if (checksum24(head, fields.bits()) != want) return false;
    out = fields.take();
    return true;
}

// Base64url without padding (the old SG1 and SGV1 codes). Only the one way of writing the bytes is read.
inline bool from_base64url(std::string_view data, std::vector<std::uint8_t>& out) {
    if (data.size() % 4 == 1) return false;
    out.clear();
    out.reserve(data.size() * 3 / 4);
    std::uint32_t held = 0;
    unsigned bits = 0;
    for (const char c : data) {
        const int digit = base64url_digit(c);
        if (digit < 0) return false;
        held = (held << 6) | static_cast<std::uint32_t>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>(held >> bits));
            held &= (1u << bits) - 1;
        }
    }
    return held == 0;
}

// ---------------------------------------------------------------- tables
// An append-only table: `values`, each once, and `order`, the places sorted by value (tools/make_tables.py writes both).
// A table set says how many of the first entries a code may use, so every function takes that count.
struct RefTable {
    std::span<const std::uint32_t> values;
    std::span<const std::uint16_t> order;

    // The value's place among the first `count` entries.
    std::optional<std::uint32_t> find(std::uint32_t value, std::uint32_t count) const noexcept {
        const auto it = std::lower_bound(order.begin(), order.end(), value,
                                         [this](std::uint16_t place, std::uint32_t v) { return values[place] < v; });
        if (it == order.end() || values[*it] != value || *it >= count) return std::nullopt;
        return *it;
    }
};

// A value as its place in the first `count` entries, or as the place `count` and its 32 bits.
inline void put_ref(BitWriter& out, const RefTable& table, std::uint32_t count, std::uint32_t value) {
    const unsigned width = static_cast<unsigned>(std::bit_width(count));
    if (const auto place = table.find(value, count)) {
        out.put(*place, width);
    } else {
        out.put(count, width);
        out.put(value, 32);
    }
}
inline std::uint32_t get_ref(BitReader& in, const RefTable& table, std::uint32_t count) noexcept {
    const std::uint32_t place = in.get(static_cast<unsigned>(std::bit_width(count)));
    if (!in.ok()) return 0;
    if (place == count) return in.get(32);
    if (place > count || place >= table.values.size()) {
        in.fail();
        return 0;
    }
    return table.values[place];
}

}  // namespace ace::codes
