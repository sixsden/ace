// The outfit side of the share codes on the command line, for test/outfit_diff.py. Reads one request a line from stdin
// and prints one line for each. Texts and files are hex, so a line break in one is no problem.
//
//   find <hex>                      -> ok <hex of the text> <end>...
//   read <hex>                      -> ok <outfit>
//   write <outfit>                  -> ok <code>
//   file <hex>                      -> ok <outfit> | <outfit> ...
//   save <outfit> | <outfit> ...    -> ok <hex>
//   grow <hash,...> <hash,...> <hash,...>  -> ok, and read/write use one more table set, with these garments, states and
//                                      labels at the end of the tables ("-" for none)
//   shrink                          -> ok, and they use the built-in tables again
//   crockford|base62 <head> <bits>  -> ok <text>          (bits as 0s and 1s, "-" for none)
//   crockford?|base62? <head> <hex> -> ok <bits>
//   base64? <hex>                   -> ok <hex>
//   crc32 <hex>                     -> ok <8 hex>
//   errors                          -> ok <name>=<message>|...
//
// An <outfit> is: lucia|jason <label> <flag> <item>:<state>,... <name hex> <item>=<name hex>,...   ("-" for none, "!"
// for a null name). A refusal prints the error's name. "?" is a request this tool doesn't understand.
#include <cstdio>
#include <iostream>
#include <memory>
#include <sstream>

#include <fcntl.h>
#include <io.h>

#include "outfits.hpp"

namespace {
using namespace ace::codes;

std::string to_hex(std::string_view bytes) {
    std::string out;
    for (const char c : bytes) {
        out += "0123456789abcdef"[(static_cast<unsigned char>(c)) >> 4];
        out += "0123456789abcdef"[c & 15];
    }
    return out.empty() ? "-" : out;
}
std::string from_hex(std::string_view hex) {
    std::string out;
    if (hex == "-") return out;
    const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) out += static_cast<char>(digit(hex[i]) * 16 + digit(hex[i + 1]));
    return out;
}
std::uint32_t number(const std::string& text, int base) { return static_cast<std::uint32_t>(std::stoul(text, nullptr, base)); }
std::string hash(std::uint32_t v) {
    char text[9];
    std::snprintf(text, sizeof text, "%08x", v);
    return text;
}

std::string show(const FileOutfit& f) {
    std::string out = f.outfit.character == Character::lucia ? "lucia " : "jason ";
    out += hash(f.outfit.label) + ' ' + std::to_string(f.outfit.flag) + ' ';
    for (const Garment& g : f.outfit.garments) out += hash(g.item) + ':' + hash(g.state) + ',';
    if (f.outfit.garments.empty()) out += '-';
    out += ' ' + to_hex(f.name) + ' ';
    for (const PieceName& p : f.pieces) out += hash(p.item) + '=' + (p.name ? to_hex(*p.name) : "!") + ',';
    if (f.pieces.empty()) out += '-';
    return out;
}
FileOutfit parse(std::istream& in) {
    FileOutfit f;
    std::string who, label, garments, name, pieces, one;
    in >> who >> label >> f.outfit.flag >> garments >> name >> pieces;
    f.outfit.character = who == "lucia" ? Character::lucia : who == "jason" ? Character::jason : static_cast<Character>(7);
    f.outfit.label = number(label, 16);
    f.name = from_hex(name);
    if (garments != "-")
        for (std::istringstream list(garments); std::getline(list, one, ',');)
            f.outfit.garments.push_back({number(one.substr(0, 8), 16), number(one.substr(9), 16)});
    if (pieces != "-")
        for (std::istringstream list(pieces); std::getline(list, one, ',');)
            f.pieces.push_back({number(one.substr(0, 8), 16),
                                one.substr(9) == "!" ? std::nullopt : std::optional(from_hex(one.substr(9)))});
    return f;
}

// Tables with one more table set, as a later SaveGarage would have.
struct Grown {
    std::vector<std::uint32_t> values[3], sets;
    std::vector<std::uint16_t> order[3];
    OutfitTables tables;

    Grown(const OutfitTables& base, const std::vector<std::uint32_t> (&added)[3]) {
        const RefTable* from[3] = {&base.garments, &base.states, &base.labels};
        RefTable* to[3] = {&tables.garments, &tables.states, &tables.labels};
        sets.assign(base.sets.begin(), base.sets.end());
        for (int t = 0; t < 3; ++t) {
            values[t].assign(from[t]->values.begin(), from[t]->values.end());
            values[t].insert(values[t].end(), added[t].begin(), added[t].end());
            for (std::size_t i = 0; i < values[t].size(); ++i) order[t].push_back(static_cast<std::uint16_t>(i));
            std::sort(order[t].begin(), order[t].end(), [&](auto a, auto b) { return values[t][a] < values[t][b]; });
            *to[t] = {values[t], order[t]};
            sets.push_back(static_cast<std::uint32_t>(values[t].size()));
        }
        tables.sets = sets;
    }
};

Bits to_bits(const std::string& text) {
    BitWriter out;
    for (const char c : text)
        if (c != '-') out.put(c == '1', 1);
    return out.take();
}
std::string from_bits(const Bits& bits) {
    std::string out;
    BitReader in(bits);
    while (in.left() > 0) out += in.get(1) != 0 ? '1' : '0';
    return out.empty() ? "-" : out;
}

template <class T, class F>
std::string answer(const Result<T>& result, F&& text) {
    return result ? "ok " + text(result.value()) : std::string(error_name(result.error()));
}

std::string reply(const std::string& line, std::unique_ptr<Grown>& grown) {
    std::istringstream in(line);
    std::string what, a, b;
    in >> what;
    const OutfitTables& tables = grown ? grown->tables : outfit_tables();
    if (what == "find") {
        in >> a;
        return answer(find_outfit_code(from_hex(a)), [](const FoundCode& f) {
            std::string out = to_hex(f.text);
            for (const auto end : f.ends) out += ' ' + std::to_string(end);
            return out;
        });
    }
    if (what == "read") {
        in >> a;
        return answer(read_outfit_code(from_hex(a), tables), [](const Outfit& o) { return show({o, {}, {}}); });
    }
    if (what == "write") return answer(write_outfit_code(parse(in).outfit, tables), [](const std::string& s) { return s; });
    if (what == "file") {
        in >> a;
        return answer(read_outfit_file(from_hex(a)), [](const std::vector<FileOutfit>& all) {
            std::string out;
            for (const FileOutfit& f : all) out += (out.empty() ? "" : " | ") + show(f);
            return out;
        });
    }
    if (what == "save") {
        std::vector<FileOutfit> all;
        in >> std::ws;
        while (in.peek() != EOF) {
            all.push_back(parse(in));
            in >> a >> std::ws;
        }
        return answer(write_outfit_file(all), [](const std::string& s) { return to_hex(s); });
    }
    if (what == "grow") {
        std::vector<std::uint32_t> added[3];
        for (auto& list : added) {
            in >> a;
            if (a == "-") continue;
            for (std::istringstream values(a); std::getline(values, b, ',');) list.push_back(number(b, 16));
        }
        grown = std::make_unique<Grown>(tables, added);
        return "ok";
    }
    if (what == "shrink") {
        grown.reset();
        return "ok";
    }
    if (what == "crockford" || what == "base62") {
        in >> a >> b;
        return "ok " + (what == "base62" ? to_base62(a, to_bits(b)) : to_crockford(a, to_bits(b)));
    }
    if (what == "crockford?" || what == "base62?") {
        in >> a >> b;
        Bits bits;
        const std::string data = from_hex(b);
        const bool ok = what == "base62?" ? from_base62(a, data, bits) : from_crockford(a, data, bits);
        return ok ? "ok " + from_bits(bits) : "share_checksum";
    }
    if (what == "base64?") {
        in >> a;
        std::vector<std::uint8_t> bytes;
        if (!from_base64url(from_hex(a), bytes)) return "share_checksum";
        return "ok " + to_hex({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    }
    if (what == "crc32") {
        in >> a;
        Crc32 crc;
        crc.add(from_hex(a));
        return "ok " + hash(crc.value());
    }
    if (what == "errors") {
        std::string out = "ok ";
        for (int e = 0; e <= static_cast<int>(Error::no_memory); ++e)
            out.append(error_name(static_cast<Error>(e))).append("=").append(error_message(static_cast<Error>(e))).append("|");
        return out;
    }
    return "?";
}
}  // namespace

int main() {
    _setmode(_fileno(stdout), _O_BINARY);
    std::unique_ptr<Grown> grown;
    for (std::string line; std::getline(std::cin, line);) std::cout << reply(line, grown) << std::endl;
    return 0;
}
