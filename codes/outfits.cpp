// Ace share codes: outfits. See outfits.hpp. Mirrors SaveGarage's engine/outfitshare.py and engine/sharecode2.py.
#include "outfits.hpp"

#include <charconv>

namespace ace::codes {
namespace {

#include "generated/outfit_tables.inc"
#include "generated/outfit_digits.inc"

constexpr OutfitTables kTables{
    {outfit_garments_values, outfit_garments_order},
    {outfit_states_values, outfit_states_order},
    {outfit_labels_values, outfit_labels_order},
    outfit_sets,
};

// Runs a function that may run out of memory and turns that into an error.
template <class F>
auto guarded(F&& work) noexcept -> decltype(work()) {
    try {
        return work();
    } catch (...) {
        return Error::no_memory;
    }
}

// ---------------------------------------------------------------- UTF-8
struct Decoded {
    char32_t c = 0;
    std::uint8_t size = 1;             // bytes used, 1 to 4
    bool valid = false;
};

// The character at `at` (inside the text). Damaged bytes give U+FFFD for the longest start of a character there, as
// Python and browsers do.
Decoded decode_utf8(std::string_view s, std::size_t at) noexcept {
    const auto byte = [&](std::size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0u; };
    const unsigned lead = byte(at);
    if (lead < 0x80) return {lead, 1, true};
    unsigned extra = 0, low = 0x80, high = 0xbf;       // the first following byte's range
    char32_t c = 0;
    if (lead >= 0xc2 && lead <= 0xdf) {
        extra = 1;
        c = lead & 0x1f;
    } else if (lead >= 0xe0 && lead <= 0xef) {
        extra = 2;
        c = lead & 0x0f;
        if (lead == 0xe0) low = 0xa0;
        if (lead == 0xed) high = 0x9f;                 // no surrogates
    } else if (lead >= 0xf0 && lead <= 0xf4) {
        extra = 3;
        c = lead & 0x07;
        if (lead == 0xf0) low = 0x90;
        if (lead == 0xf4) high = 0x8f;
    } else {
        return {U'\ufffd', 1, false};
    }
    for (unsigned i = 1; i <= extra; ++i) {
        const unsigned next = byte(at + i);
        if (next < low || next > high) return {U'\ufffd', static_cast<std::uint8_t>(i), false};
        c = (c << 6) | (next & 0x3f);
        low = 0x80;
        high = 0xbf;
    }
    return {c, static_cast<std::uint8_t>(extra + 1), true};
}

void append_utf8(std::string& out, char32_t c) {
    const auto put = [&](char32_t b) { out += static_cast<char>(static_cast<unsigned char>(b)); };
    if (c < 0x80) {
        put(c);
    } else if (c < 0x800) {
        put(0xc0 | (c >> 6));
        put(0x80 | (c & 0x3f));
    } else if (c < 0x10000) {
        put(0xe0 | (c >> 12));
        put(0x80 | ((c >> 6) & 0x3f));
        put(0x80 | (c & 0x3f));
    } else {
        put(0xf0 | (c >> 18));
        put(0x80 | ((c >> 12) & 0x3f));
        put(0x80 | ((c >> 6) & 0x3f));
        put(0x80 | (c & 0x3f));
    }
}

// ---------------------------------------------------------------- what a chat does to a code
constexpr bool is_space(char32_t c) noexcept {
    return c == ' ' || (c >= '\t' && c <= '\r') || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) ||
           c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
constexpr bool is_invisible(char32_t c) noexcept {
    return c == 0xad || (c >= 0x200b && c <= 0x200d) || c == 0x2060 || c == 0xfeff;
}
constexpr bool is_dash(char32_t c) noexcept {
    return (c >= 0x2010 && c <= 0x2015) || c == 0x2212 || c == 0xfe58 || c == 0xfe63 || c == 0xff0d;
}
constexpr bool is_ascii_letter(char32_t c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
constexpr bool is_code_char(char32_t c) noexcept {
    return is_ascii_letter(c) || (c >= '0' && c <= '9') || c == '_' || c == '-';
}
// SaveGarage's patterns ignore case the Unicode way: these four count as i, i, s and k.
constexpr bool is_letter(char32_t c) noexcept {
    return is_ascii_letter(c) || c == 0x130 || c == 0x131 || c == 0x17f || c == 0x212a;
}
constexpr bool is_s(char32_t c) noexcept { return c == 'S' || c == 's' || c == 0x17f; }
constexpr bool is_g(char32_t c) noexcept { return c == 'G' || c == 'g'; }
constexpr bool is_wrapping(char32_t c) noexcept {       // quotes and markdown around a code
    return c < 0x80 && std::string_view("`'\"<>*_|~").find(static_cast<char>(c)) != std::string_view::npos;
}
int digit_value(char32_t c) noexcept {
    if (c < 0x80) return c >= '0' && c <= '9' ? static_cast<int>(c - '0') : -1;
    const auto after = std::upper_bound(std::begin(outfit_digit_zeros), std::end(outfit_digit_zeros), c);
    const char32_t zero = *(after - 1);                 // the first entry is '0', below c
    return c - zero < 10 ? static_cast<int>(c - zero) : -1;
}

// "SG", 1 to 3 digits, "-", a letter, "-".
struct Head {
    unsigned version = 0;
    char32_t letter = 0;
    std::u32string_view digits;
    std::size_t end = 0;               // the place after it
};
std::optional<Head> match_head(std::u32string_view t, std::size_t at, bool spaces) noexcept {
    Head head;
    const auto skip = [&] {
        while (spaces && at < t.size() && is_space(t[at])) ++at;
    };
    const auto dash = [&] {
        skip();
        return at < t.size() && t[at++] == '-';
    };
    if (t.size() - at < 2 || !is_s(t[at]) || !is_g(t[at + 1])) return std::nullopt;
    at += 2;
    skip();
    const std::size_t first = at;
    while (at < t.size() && at - first < 3 && digit_value(t[at]) >= 0)
        head.version = head.version * 10 + static_cast<unsigned>(digit_value(t[at++]));
    if (at == first) return std::nullopt;
    head.digits = t.substr(first, at - first);
    if (!dash()) return std::nullopt;
    skip();
    if (at == t.size() || !is_letter(t[at])) return std::nullopt;
    head.letter = t[at++];
    if (!dash()) return std::nullopt;
    head.end = at;
    return head;
}

Result<FoundCode> find_code(std::string_view pasted) {
    if (pasted.size() > 4 * kMaxOutfitPaste) return Error::share_too_long;
    std::u32string t;
    std::size_t length = 0;
    for (std::size_t at = 0; at < pasted.size();) {
        const Decoded d = decode_utf8(pasted, at);
        at += d.size;
        if (++length > kMaxOutfitPaste) return Error::share_too_long;
        if (!is_invisible(d.c)) t += is_dash(d.c) ? U'-' : d.c;
    }

    std::optional<Head> head;
    for (std::size_t at = 0; at < t.size() && !head; ++at) {
        const bool inside_word = at > 0 && (is_letter(t[at - 1]) || is_code_char(t[at - 1]) || t[at - 1] == '/');
        if (!inside_word) head = match_head(t, at, true);
    }
    FoundCode found;
    if (!head) {                                        // the whole text, for the error it gets, or __code__
        std::erase_if(t, is_space);
        std::u32string_view rest = t;
        while (!rest.empty() && is_wrapping(rest.front())) rest.remove_prefix(1);
        while (!rest.empty() && is_wrapping(rest.back())) rest.remove_suffix(1);
        if (rest.empty()) return Error::share_empty;
        if (rest.size() > kMaxOutfitCode) return Error::share_too_long;
        for (const char32_t c : rest) append_utf8(found.text, c);
        found.ends.push_back(static_cast<std::uint16_t>(found.text.size()));
        return found;
    }

    found.text = "SG";
    for (const char32_t c : head->digits) append_utf8(found.text, c);
    found.text += '-';
    append_utf8(found.text, head->letter);
    found.text += '-';
    const std::size_t head_bytes = found.text.size();
    const std::size_t head_length = 5 + head->digits.size();
    // The code's characters and the spaces inside it, up to anything else. After each piece the code may end, there or
    // before the underscores of __markdown__.
    std::array<bool, kMaxOutfitCode + 1> seen{};
    const auto add = [&](std::size_t size) {
        if (head_length + size > kMaxOutfitCode || seen[size]) return;
        seen[size] = true;
        found.ends.push_back(static_cast<std::uint16_t>(head_bytes + size));
    };
    std::size_t size = 0, without_underscores = 0;
    for (std::size_t at = head->end; size <= kMaxOutfitCode;) {
        while (at < t.size() && is_space(t[at])) ++at;
        const std::size_t first = at;
        for (; at < t.size() && is_code_char(t[at]); ++at) {
            found.text += static_cast<char>(t[at]);
            ++size;
            if (t[at] != '_') without_underscores = size;
        }
        if (at == first) break;
        add(size);
        add(without_underscores);
    }
    if (found.ends.empty()) {
        if (size > 0) return Error::share_too_long;
        found.ends.push_back(static_cast<std::uint16_t>(head_bytes));
    }
    found.text.resize(*std::max_element(found.ends.begin(), found.ends.end()));
    return found;
}

// ---------------------------------------------------------------- the outfit
bool is_valid(const Outfit& o) noexcept {
    if (o.character != Character::lucia && o.character != Character::jason) return false;
    if (o.flag > kMaxOutfitFlag || o.garments.size() > kMaxOutfitGarments) return false;
    if (o.garments.empty() ? o.flag != 0 : o.label == 0) return false;
    for (std::size_t i = 0; i < o.garments.size(); ++i) {   // at most 60
        if (o.garments[i].item == 0 || o.garments[i].state == 0) return false;
        for (std::size_t k = 0; k < i; ++k)
            if (o.garments[k].item == o.garments[i].item) return false;
    }
    return true;
}

constexpr std::string_view sg1_head(Character c) noexcept { return c == Character::lucia ? "SG1L" : "SG1J"; }
constexpr std::string_view sg2_head(Character c) noexcept { return c == Character::lucia ? "SG2L" : "SG2J"; }

// The fields of an SG2 code, written with table set `set` (0 for set 1).
Bits write_fields(const Outfit& o, const OutfitTables& tables, std::size_t set) {
    const OutfitTables::Set counts = tables.set(set);
    BitWriter out;
    out.gamma(static_cast<std::uint32_t>(set));
    out.put(o.label != 0, 1);
    out.put(o.flag != 0, 1);
    if (o.label != 0) put_ref(out, tables.labels, counts.labels, o.label);
    if (o.flag != 0) out.put(o.flag, 10);
    std::vector<std::uint32_t> states;                  // each once, in the order they are first worn
    std::vector<std::uint32_t> worn;
    for (const Garment& g : o.garments) {
        const auto it = std::find(states.begin(), states.end(), g.state);
        worn.push_back(static_cast<std::uint32_t>(it - states.begin()));
        if (it == states.end()) states.push_back(g.state);
    }
    out.gamma(static_cast<std::uint32_t>(states.size()));
    for (const std::uint32_t s : states) put_ref(out, tables.states, counts.states, s);
    out.put(static_cast<std::uint32_t>(o.garments.size()), 6);
    const unsigned width = states.empty() ? 0 : static_cast<unsigned>(std::bit_width(states.size() - 1));
    for (std::size_t i = 0; i < o.garments.size(); ++i) {
        put_ref(out, tables.garments, counts.garments, o.garments[i].item);
        out.put(worn[i], width);
    }
    return out.take();
}

Result<std::string> write_code(const Outfit& o, const OutfitTables& tables) {
    if (!is_valid(o)) return Error::share_bad_code;
    std::optional<Bits> best;
    for (std::size_t set = 0; set < tables.set_count(); ++set) {
        Bits bits = write_fields(o, tables, set);
        if (!best || bits.count < best->count) best = std::move(bits);
    }
    if (!best) return Error::share_bad_code;
    return (o.character == Character::lucia ? "SG2-L-" : "SG2-J-") + to_crockford(sg2_head(o.character), *best);
}

bool starts_with_bits(const Bits& all, const Bits& start) noexcept {
    if (start.count > all.count) return false;
    const std::size_t whole = start.count / 8;
    if (!std::equal(start.bytes.begin(), start.bytes.begin() + static_cast<std::ptrdiff_t>(whole), all.bytes.begin()))
        return false;
    const unsigned rest = start.count % 8;
    return rest == 0 || ((all.bytes[whole] ^ start.bytes[whole]) >> (8 - rest)) == 0;
}

Result<Outfit> read_sg2(Character character, std::string_view data, const OutfitTables& tables) {
    Bits bits;
    if (!from_crockford(sg2_head(character), data, bits)) return Error::share_checksum;
    BitReader in(bits);
    const std::size_t set = in.gamma();
    if (!in.ok()) return Error::share_bad_code;
    if (set >= tables.set_count()) return Error::share_version;
    const OutfitTables::Set counts = tables.set(set);
    Outfit o;
    o.character = character;
    const bool has_label = in.get(1) != 0, has_flag = in.get(1) != 0;
    if (has_label) o.label = get_ref(in, tables.labels, counts.labels);
    if (has_flag) o.flag = in.get(10);
    const std::uint32_t state_count = in.gamma();
    if (!in.ok() || state_count > kMaxOutfitGarments) return Error::share_bad_code;
    std::vector<std::uint32_t> states;
    for (std::uint32_t i = 0; i < state_count; ++i) states.push_back(get_ref(in, tables.states, counts.states));
    const std::uint32_t garment_count = in.get(6);
    if (!in.ok() || garment_count > kMaxOutfitGarments) return Error::share_bad_code;
    const unsigned width = states.empty() ? 0 : static_cast<unsigned>(std::bit_width(states.size() - 1));
    for (std::uint32_t i = 0; i < garment_count; ++i) {
        const std::uint32_t item = get_ref(in, tables.garments, counts.garments);
        const std::uint32_t state = in.get(width);
        if (!in.ok() || state >= states.size()) return Error::share_bad_code;
        o.garments.push_back({item, states[state]});
    }
    if ((has_label && o.label == 0) || (has_flag && o.flag == 0) || !is_valid(o)) return Error::share_bad_code;
    // Only the one way of writing it, then fewer zero bits than a character holds.
    const Bits again = write_fields(o, tables, set);
    if (again.count != in.at() || !starts_with_bits(bits, again)) return Error::share_bad_code;
    if (in.left() >= 5 || in.get(static_cast<unsigned>(in.left())) != 0) return Error::share_bad_code;
    return o;
}

constexpr std::uint32_t big_endian32(const std::uint8_t* b) noexcept {
    return (std::uint32_t{b[0]} << 24) | (std::uint32_t{b[1]} << 16) | (std::uint32_t{b[2]} << 8) | b[3];
}

Result<Outfit> read_sg1(Character character, std::string_view data) {
    Bits body;
    if (!from_base64url(data, body.bytes) || body.bytes.size() < 4) return Error::share_checksum;
    const std::uint32_t want = big_endian32(body.bytes.data() + body.bytes.size() - 4);
    body.bytes.resize(body.bytes.size() - 4);
    body.count = body.bytes.size() * 8;
    Crc32 crc;
    crc.add(sg1_head(character));
    crc.add(body.bytes);
    if (crc.value() != want) return Error::share_checksum;

    BitReader in(body);
    Outfit o;
    o.character = character;
    o.label = in.get(32);
    o.flag = in.get(16);
    const std::uint32_t state_count = in.get(8);
    if (!in.ok() || state_count > kMaxOutfitGarments) return Error::share_bad_code;
    std::vector<std::uint32_t> states;
    for (std::uint32_t i = 0; i < state_count; ++i) states.push_back(in.get(32));
    const std::uint32_t garment_count = in.get(8);
    if (!in.ok() || garment_count > kMaxOutfitGarments) return Error::share_bad_code;
    for (std::uint32_t i = 0; i < garment_count; ++i) {
        const std::uint32_t item = in.get(32), state = in.get(8);
        if (!in.ok() || state >= states.size()) return Error::share_bad_code;
        o.garments.push_back({item, states[state]});
    }
    if (in.left() != 0 || !is_valid(o)) return Error::share_bad_code;
    return o;
}

// For every length, whether that many first characters have a checksum that adds up. One pass, so a message with a
// thousand words after the code costs no more than the code.
std::vector<bool> sg2_sums(Character character, std::string_view data) {
    std::vector<bool> fits(data.size() + 1);
    constexpr std::size_t kSkip = kChecksumBits / 8;
    BitWriter all;
    Crc32 crc;                                          // of the head and the whole bytes so far
    crc.add(sg2_head(character));
    std::size_t done = kSkip;
    for (std::size_t i = 0; i < data.size(); ++i) {
        if (data[i] == '-') {
            fits[i + 1] = fits[i];
            continue;
        }
        const int digit = crockford_digit(data[i]);
        if (digit < 0) break;
        all.put(static_cast<std::uint32_t>(digit), 5);
        const Bits& bits = all.bits();
        if (bits.count <= kChecksumBits) continue;
        for (; done < bits.count / 8; ++done) crc.add(bits.bytes[done]);
        Crc32 last = crc;
        if (bits.count % 8 != 0) last.add(bits.bytes[done]);
        fits[i + 1] = finish_checksum24(last, bits.count - kChecksumBits) == big_endian32(bits.bytes.data()) >> 8;
    }
    return fits;
}

std::vector<bool> sg1_sums(Character character, std::string_view data) {
    std::vector<bool> fits(data.size() + 1);
    std::vector<std::uint8_t> bytes;
    Crc32 crc;                                          // of the head and all bytes but the last four
    crc.add(sg1_head(character));
    std::size_t done = 0;
    std::uint32_t held = 0;
    unsigned bits = 0;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const int digit = base64url_digit(data[i]);
        if (digit < 0) break;
        held = (held << 6) | static_cast<std::uint32_t>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>(held >> bits));
            held &= (1u << bits) - 1;
        }
        if (bits == 6 || held != 0 || bytes.size() < 4) continue;
        for (; done + 4 < bytes.size(); ++done) crc.add(bytes[done]);
        fits[i + 1] = crc.value() == big_endian32(bytes.data() + done);
    }
    return fits;
}

Result<Outfit> read_code(std::string_view pasted, const OutfitTables& tables) {
    const Result<FoundCode> result = find_code(pasted);
    if (!result) return result.error();
    const FoundCode& found = result.value();

    std::u32string start;                               // enough for the head
    std::vector<std::size_t> offsets;
    for (std::size_t at = 0; at < found.text.size() && start.size() < 8;) {
        const Decoded d = decode_utf8(found.text, at);
        at += d.size;
        start += d.c;
        offsets.push_back(at);
    }
    const auto head = match_head(start, 0, false);
    if (!head) return Error::share_not_code;
    if (head->version != 1 && head->version != 2) return Error::share_version;
    Character character = Character::lucia;
    if (head->letter == 'J' || head->letter == 'j') {
        character = Character::jason;
    } else if (head->letter != 'L' && head->letter != 'l') {
        return Error::share_bad_code;
    }
    const std::size_t skip = offsets[head->end - 1];
    const std::string_view data = std::string_view(found.text).substr(skip);
    const std::vector<bool> fits = head->version == 1 ? sg1_sums(character, data) : sg2_sums(character, data);
    for (const std::uint16_t end : found.ends) {
        if (!fits[end - skip]) continue;
        const std::string_view code = data.substr(0, end - skip);
        return head->version == 1 ? read_sg1(character, code) : read_sg2(character, code, tables);
    }
    return Error::share_checksum;
}

// ---------------------------------------------------------------- the file
constexpr std::string_view kFormat = "save-garage-outfits";
constexpr std::string_view kOldFormat = "save-garage-outfit";   // the Outfit editor's export of SaveGarage 1.51.0

// The members of an object that have one of `names`: where each value is, 0 for none. The last of a repeated key counts,
// as in Python. False when there is a member with another name.
template <std::size_t N>
bool members(const json::Document& doc, std::uint32_t object, const std::array<std::string_view, N>& names,
             std::array<std::uint32_t, N>& found) noexcept {
    bool only_these = true;
    std::uint32_t at = object + 1;
    for (std::uint32_t i = 0; i < doc.nodes[object].count; ++i) {
        const auto name = std::find(names.begin(), names.end(), doc.text_of(at));
        if (name == names.end()) {
            only_these = false;
        } else {
            found[static_cast<std::size_t>(name - names.begin())] = at + 1;
        }
        at = doc.nodes[at + 1].next;
    }
    return only_these;
}

std::optional<std::uint32_t> hex8(const json::Document& doc, std::uint32_t node) noexcept {
    if (doc.nodes[node].kind != json::Kind::string) return std::nullopt;
    const std::string_view text = doc.text_of(node);
    std::uint32_t value = 0;
    if (text.size() != 8) return std::nullopt;
    const auto [end, error] = std::from_chars(text.data(), text.data() + 8, value, 16);
    if (error != std::errc{} || end != text.data() + 8) return std::nullopt;
    return value;
}

// A display name: at most 100 characters, no control characters, no < or >.
bool is_name(std::string_view text) noexcept {
    std::size_t length = 0;
    for (const char c : text) {
        const auto b = static_cast<unsigned char>(c);
        if (b < 0x20 || b == 0x7f || b == '<' || b == '>') return false;
        length += (b & 0xc0) != 0x80;
    }
    return length <= kMaxDisplayName;
}

struct OutfitNodes {                                    // where an outfit's fields are, 0 for none
    std::uint32_t character = 0, label = 0, flag = 0, garments = 0, name = 0, pieces = 0;
};

bool read_file_outfit(const json::Document& doc, const OutfitNodes& at, FileOutfit& out) {
    using json::Kind;
    if (at.character == 0 || at.label == 0 || at.garments == 0) return false;
    if (doc.is_string(at.character, "lucia")) {
        out.outfit.character = Character::lucia;
    } else if (doc.is_string(at.character, "jason")) {
        out.outfit.character = Character::jason;
    } else {
        return false;
    }
    const auto label = hex8(doc, at.label);
    if (!label) return false;
    out.outfit.label = *label;
    if (at.flag != 0) {
        const auto flag = doc.small_integer(at.flag);
        if (!flag) return false;
        out.outfit.flag = *flag;                        // its limit is checked by is_valid
    }
    const json::Node& garments = doc.nodes[at.garments];
    if (garments.kind != Kind::array || garments.count > kMaxOutfitGarments) return false;
    std::uint32_t pair = at.garments + 1;
    for (std::uint32_t i = 0; i < garments.count; ++i) {
        if (doc.nodes[pair].kind != Kind::array || doc.nodes[pair].count != 2) return false;
        const auto item = hex8(doc, pair + 1);
        const auto state = item ? hex8(doc, pair + 2) : std::nullopt;
        if (!state) return false;
        out.outfit.garments.push_back({*item, *state});
        pair = doc.nodes[pair].next;
    }
    if (!is_valid(out.outfit)) return false;

    if (at.name != 0 && doc.nodes[at.name].kind != Kind::null) {
        if (doc.nodes[at.name].kind != Kind::string || !is_name(doc.text_of(at.name))) return false;
        out.name = doc.text_of(at.name);
    }
    if (at.pieces == 0 || doc.nodes[at.pieces].kind == Kind::null) return true;
    if (doc.nodes[at.pieces].kind != Kind::object) return false;
    // Each key as it is written, once, with its last value; then the keys that differ only in case together, the same way.
    std::vector<std::pair<std::string_view, std::uint32_t>> written;
    std::uint32_t key = at.pieces + 1;
    for (std::uint32_t i = 0; i < doc.nodes[at.pieces].count; ++i) {
        const std::string_view text = doc.text_of(key);
        const auto known = std::find_if(written.begin(), written.end(), [&](const auto& w) { return w.first == text; });
        if (known != written.end()) {
            known->second = key;
        } else if (written.size() == kMaxOutfitGarments) {
            return false;
        } else {
            written.emplace_back(text, key);
        }
        key = doc.nodes[key + 1].next;
    }
    for (const auto& [text, node] : written) {
        const auto item = hex8(doc, node);
        if (!item || std::none_of(out.outfit.garments.begin(), out.outfit.garments.end(),
                                  [&](const Garment& g) { return g.item == *item; }))
            return false;
        PieceName piece{*item, std::nullopt};
        if (doc.nodes[node + 1].kind == Kind::string) {
            if (!is_name(doc.text_of(node + 1))) return false;
            piece.name = std::string(doc.text_of(node + 1));
        } else if (doc.nodes[node + 1].kind != Kind::null) {
            return false;
        }
        const auto known = std::find_if(out.pieces.begin(), out.pieces.end(),
                                        [&](const PieceName& p) { return p.item == piece.item; });
        if (known != out.pieces.end()) {
            known->name = std::move(piece.name);
        } else {
            out.pieces.push_back(std::move(piece));
        }
    }
    return true;
}

Result<std::vector<FileOutfit>> read_file(std::string_view bytes) {
    using json::Kind;
    constexpr std::string_view kMark = "\xef\xbb\xbf";  // the byte order mark some editors put in front
    if (bytes.size() > kMaxOutfitFile) return Error::share_too_big;
    if (!json::valid_utf8(bytes)) return Error::share_bad_file;
    while (bytes.starts_with(kMark)) bytes.remove_prefix(kMark.size());
    json::Document doc;
    if (!json::parse(bytes, doc) || doc.nodes[0].kind != Kind::object) return Error::share_bad_file;

    enum { kFormatAt, kVersionAt, kOutfitsAt, kCharacterAt, kSlotAt, kLabelAt, kLabelNameAt, kFlagAt, kKitsAt, kCount };
    constexpr std::array<std::string_view, kCount> kNames{"format", "version",   "outfits", "character", "slot",
                                                          "label",  "labelName", "flag",    "kits"};
    std::array<std::uint32_t, kCount> at{};
    const bool only_known = members(doc, 0, kNames, at);
    const bool old = at[kFormatAt] != 0 && doc.is_string(at[kFormatAt], kOldFormat);
    if (!old && (at[kFormatAt] == 0 || !doc.is_string(at[kFormatAt], kFormat))) return Error::share_bad_file;
    if (at[kVersionAt] == 0 || !doc.equals_one(at[kVersionAt])) return Error::share_version;
    if (!only_known) return Error::share_bad_file;

    std::vector<FileOutfit> outfits;
    if (old) {                                          // one outfit, its fields at the top
        if (at[kOutfitsAt] != 0) return Error::share_bad_file;
        OutfitNodes nodes{at[kCharacterAt], at[kLabelAt], at[kFlagAt], at[kKitsAt], 0, 0};
        if (at[kLabelNameAt] != 0 && doc.nodes[at[kLabelNameAt]].kind == Kind::string) nodes.name = at[kLabelNameAt];
        if (!read_file_outfit(doc, nodes, outfits.emplace_back())) return Error::share_bad_file;
        return outfits;
    }
    if (std::any_of(at.begin() + kCharacterAt, at.end(), [](std::uint32_t n) { return n != 0; }))
        return Error::share_bad_file;
    const std::uint32_t list = at[kOutfitsAt];
    if (list == 0 || doc.nodes[list].kind != Kind::array || doc.nodes[list].count == 0) return Error::share_bad_file;
    if (doc.nodes[list].count > kMaxFileOutfits) return Error::share_too_big;
    std::uint32_t object = list + 1;
    for (std::uint32_t i = 0; i < doc.nodes[list].count; ++i) {
        constexpr std::array<std::string_view, 6> kFields{"character", "label", "flag", "kits", "name", "pieces"};
        std::array<std::uint32_t, 6> f{};
        if (doc.nodes[object].kind != Kind::object || !members(doc, object, kFields, f)) return Error::share_bad_file;
        if (!read_file_outfit(doc, {f[0], f[1], f[2], f[3], f[4], f[5]}, outfits.emplace_back()))
            return Error::share_bad_file;
        object = doc.nodes[object].next;
    }
    return outfits;
}

void append_hex8(std::string& out, std::uint32_t value) {
    out += '"';
    for (int shift = 28; shift >= 0; shift -= 4) out += "0123456789abcdef"[(value >> shift) & 15];
    out += '"';
}
void append_quoted(std::string& out, std::string_view text) {
    out += '"';
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {   // read_file refuses it: it only has to stay JSON
            out += "\\u00";
            out += "0123456789abcdef"[(c >> 4) & 15];
            out += "0123456789abcdef"[c & 15];
        } else {
            out += c;
        }
    }
    out += '"';
}

// The text Python's json.dumps(indent=2, ensure_ascii=False) gives.
Result<std::string> write_file(std::span<const FileOutfit> outfits) {
    if (outfits.empty()) return Error::share_bad_file;
    if (outfits.size() > kMaxFileOutfits) return Error::share_too_big;
    std::string out = "{\n  \"format\": \"";
    out += kFormat;
    out += "\",\n  \"version\": 1,\n  \"outfits\": [";
    for (std::size_t i = 0; i < outfits.size(); ++i) {
        const FileOutfit& f = outfits[i];
        if (f.outfit.character != Character::lucia && f.outfit.character != Character::jason) return Error::share_bad_file;
        out += i == 0 ? "\n    {\n      \"character\": " : ",\n    {\n      \"character\": ";
        out += f.outfit.character == Character::lucia ? "\"lucia\"" : "\"jason\"";
        out += ",\n      \"label\": ";
        append_hex8(out, f.outfit.label);
        out += ",\n      \"flag\": " + std::to_string(f.outfit.flag) + ",\n      \"kits\": [";
        for (std::size_t k = 0; k < f.outfit.garments.size() && out.size() <= kMaxOutfitFile; ++k) {
            out += k == 0 ? "\n        [\n          " : ",\n        [\n          ";
            append_hex8(out, f.outfit.garments[k].item);
            out += ",\n          ";
            append_hex8(out, f.outfit.garments[k].state);
            out += "\n        ]";
        }
        out += f.outfit.garments.empty() ? "]" : "\n      ]";
        if (!f.name.empty()) {
            out += ",\n      \"name\": ";
            append_quoted(out, f.name);
        }
        if (!f.pieces.empty()) {
            out += ",\n      \"pieces\": {";
            for (std::size_t k = 0; k < f.pieces.size() && out.size() <= kMaxOutfitFile; ++k) {
                out += k == 0 ? "\n        " : ",\n        ";
                append_hex8(out, f.pieces[k].item);
                out += ": ";
                if (f.pieces[k].name) {
                    append_quoted(out, *f.pieces[k].name);
                } else {
                    out += "null";
                }
            }
            out += "\n      }";
        }
        out += "\n    }";
        if (out.size() > kMaxOutfitFile) return Error::share_too_big;
    }
    out += "\n  ]\n}";
    const auto read = read_file(out);                   // never a file this library would not read back
    if (!read) return read.error();
    return out;
}

}  // namespace

// ---------------------------------------------------------------- the API
const OutfitTables& outfit_tables() noexcept { return kTables; }

Result<FoundCode> find_outfit_code(std::string_view pasted) noexcept {
    return guarded([&] { return find_code(pasted); });
}
Result<Outfit> read_outfit_code(std::string_view pasted) noexcept { return read_outfit_code(pasted, kTables); }
Result<Outfit> read_outfit_code(std::string_view pasted, const OutfitTables& tables) noexcept {
    return guarded([&] { return read_code(pasted, tables); });
}
Result<std::string> write_outfit_code(const Outfit& outfit) noexcept { return write_outfit_code(outfit, kTables); }
Result<std::string> write_outfit_code(const Outfit& outfit, const OutfitTables& tables) noexcept {
    return guarded([&] { return write_code(outfit, tables); });
}
Result<std::vector<FileOutfit>> read_outfit_file(std::string_view bytes) noexcept {
    return guarded([&] { return read_file(bytes); });
}
Result<std::string> write_outfit_file(std::span<const FileOutfit> outfits) noexcept {
    return guarded([&] { return write_file(outfits); });
}

// ---------------------------------------------------------------- JSON
namespace json {
namespace {

constexpr std::size_t kMaxDepth = 2997;                 // where Python 3.12's reader gives up; ours only keeps a list
constexpr std::size_t kMaxIntegerDigits = 4300;         // Python's limit for an integer

int hex_digit(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

class Parser {
public:
    Parser(std::string_view source, Document& out) : s_(source), doc_(out) {}

    bool run() {
        std::vector<std::uint32_t> open;                // the arrays and objects around the current place
        for (;;) {
            // A value.
            skip_spaces();
            const char c = peek();
            if (c == '{' || c == '[') {
                const bool object = c == '{';
                if (open.size() == kMaxDepth) return false;
                open.push_back(add(object ? Kind::object : Kind::array));
                ++at_;
                skip_spaces();
                if (peek() != (object ? '}' : ']')) {
                    if (object && !key()) return false;
                    continue;
                }
                ++at_;
                close(open);
            } else if (!scalar(c)) {
                return false;
            }
            // What follows it: the end of what is around it, or the next value.
            for (;;) {
                skip_spaces();
                if (open.empty()) return at_ == s_.size();
                Node& around = doc_.nodes[open.back()];
                ++around.count;
                const bool object = around.kind == Kind::object;
                const char next = peek();
                if (next == ',') {
                    ++at_;
                    skip_spaces();
                    if (object && !key()) return false;
                    break;
                }
                if (next != (object ? '}' : ']')) return false;
                ++at_;
                close(open);
            }
        }
    }

private:
    char peek() const noexcept { return at_ < s_.size() ? s_[at_] : '\0'; }   // a real NUL is never valid either
    void skip_spaces() noexcept {
        while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) ++at_;
    }
    std::uint32_t add(Kind kind) {
        const auto index = static_cast<std::uint32_t>(doc_.nodes.size());
        Node node;
        node.kind = kind;
        node.next = index + 1;
        doc_.nodes.push_back(node);
        return index;
    }
    void close(std::vector<std::uint32_t>& open) noexcept {
        doc_.nodes[open.back()].next = static_cast<std::uint32_t>(doc_.nodes.size());
        open.pop_back();
    }
    bool key() {
        if (peek() != '"' || !string()) return false;
        skip_spaces();
        if (peek() != ':') return false;
        ++at_;
        return true;
    }
    bool scalar(char c) {
        if (c == '"') return string();
        if (c == '-' || is_digit(c)) return number();
        if (word("null")) {
            add(Kind::null);
        } else if (word("true")) {
            doc_.nodes[add(Kind::boolean)].truth = true;
        } else if (word("false")) {
            add(Kind::boolean);
        } else {
            return false;
        }
        return true;
    }
    bool word(std::string_view text) noexcept {
        if (s_.substr(at_, text.size()) != text) return false;
        at_ += text.size();
        return true;
    }
    std::size_t digits() noexcept {
        const std::size_t first = at_;
        while (is_digit(peek())) ++at_;
        return at_ - first;
    }
    bool number() {
        const std::size_t first = at_;
        if (peek() == '-') ++at_;
        const bool zero = peek() == '0';
        const std::size_t whole = digits();
        if (whole == 0 || (zero && whole > 1)) return false;
        Kind kind = Kind::integer;
        if (peek() == '.') {
            ++at_;
            kind = Kind::real;
            if (digits() == 0) return false;
        }
        if (peek() == 'e' || peek() == 'E') {
            ++at_;
            kind = Kind::real;
            if (peek() == '+' || peek() == '-') ++at_;
            if (digits() == 0) return false;
        }
        if (kind == Kind::integer && whole > kMaxIntegerDigits) return false;
        Node& node = doc_.nodes[add(kind)];
        node.text_at = static_cast<std::uint32_t>(doc_.text.size());
        node.text_size = static_cast<std::uint32_t>(at_ - first);
        doc_.text += s_.substr(first, at_ - first);
        return true;
    }
    int unicode_escape() noexcept {                     // the four digits after \u, or -1
        if (s_.size() - at_ < 4) return -1;
        int value = 0;
        for (int i = 0; i < 4; ++i) {
            const int digit = hex_digit(s_[at_ + static_cast<std::size_t>(i)]);
            if (digit < 0) return -1;
            value = value * 16 + digit;
        }
        at_ += 4;
        return value;
    }
    bool string() {
        ++at_;                                          // the opening quote
        const std::size_t start = doc_.text.size();
        for (;;) {
            if (at_ == s_.size()) return false;
            const char c = s_[at_++];
            if (c == '"') break;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') {
                doc_.text += c;
                continue;
            }
            if (at_ == s_.size()) return false;
            switch (s_[at_++]) {
            case '"': doc_.text += '"'; break;
            case '\\': doc_.text += '\\'; break;
            case '/': doc_.text += '/'; break;
            case 'b': doc_.text += '\b'; break;
            case 'f': doc_.text += '\f'; break;
            case 'n': doc_.text += '\n'; break;
            case 'r': doc_.text += '\r'; break;
            case 't': doc_.text += '\t'; break;
            case 'u': {
                const int unit = unicode_escape();
                if (unit < 0) return false;
                auto code = static_cast<char32_t>(unit);
                if (code >= 0xd800 && code <= 0xdbff && s_.substr(at_, 2) == "\\u") {
                    const std::size_t back = at_;
                    at_ += 2;
                    const int low = unicode_escape();
                    if (low < 0) return false;
                    if (low >= 0xdc00 && low <= 0xdfff) {
                        code = 0x10000 + ((code - 0xd800) << 10) + static_cast<char32_t>(low - 0xdc00);
                    } else {
                        at_ = back;                     // a character of its own: read it next
                    }
                }
                append_utf8(doc_.text, code >= 0xd800 && code <= 0xdfff ? U'\ufffd' : code);
                break;
            }
            default: return false;
            }
        }
        Node& node = doc_.nodes[add(Kind::string)];
        node.text_at = static_cast<std::uint32_t>(start);
        node.text_size = static_cast<std::uint32_t>(doc_.text.size() - start);
        return true;
    }

    std::string_view s_;
    Document& doc_;
    std::size_t at_ = 0;
};

}  // namespace

bool parse(std::string_view source, Document& out) {
    out.nodes.clear();
    out.text.clear();
    return source.size() <= 0xffffffffu && Parser(source, out).run();
}

bool valid_utf8(std::string_view bytes) noexcept {
    for (std::size_t at = 0; at < bytes.size();) {
        const Decoded d = decode_utf8(bytes, at);
        if (!d.valid) return false;
        at += d.size;
    }
    return true;
}

std::optional<std::uint32_t> Document::small_integer(std::uint32_t node) const noexcept {
    if (nodes[node].kind != Kind::integer) return std::nullopt;
    const std::string_view digits = text_of(node);
    if (digits == "-0") return 0;
    if (digits.front() == '-' || digits.size() > 9) return std::nullopt;
    std::uint32_t value = 0;
    for (const char c : digits) value = value * 10 + static_cast<std::uint32_t>(c - '0');
    return value;
}

bool Document::equals_one(std::uint32_t node) const noexcept {
    const std::string_view written = text_of(node);
    switch (nodes[node].kind) {
    case Kind::boolean: return nodes[node].truth;
    case Kind::integer: return written == "1";
    case Kind::real: {
        double value = 0;
        const auto [end, error] = std::from_chars(written.data(), written.data() + written.size(), value);
        return error == std::errc{} && value == 1.0;
    }
    default: return false;
    }
}

}  // namespace json
}  // namespace ace::codes
