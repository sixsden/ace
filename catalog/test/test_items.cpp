// Checks items.cpp against what build_items.py wrote. Run: test_items <folder with ace-items.bin, ace-items.tsv, queries.tsv>
#include "../items.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <tuple>
#include <vector>

using namespace ace::items;
namespace {
int failed = 0;
void check(bool ok, const std::string& what) {
    if (!ok && ++failed <= 20) std::printf("FAILED: %s\n", what.c_str());
}
std::string hex(std::uint64_t v, int digits) {
    char s[24];
    std::snprintf(s, sizeof s, "%0*llx", digits, static_cast<unsigned long long>(v));
    return s;
}
std::uint32_t crc(const std::uint8_t* p, std::size_t n) {
    std::uint32_t c = ~0u;
    for (std::size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    }
    return ~c;
}
std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out(1);
    for (const char c : s) if (c == '\t') out.emplace_back(); else out.back() += c;
    return out;
}
std::vector<std::uint8_t> bytes_of(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
double ms_since(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }

// the row as build_items.py writes it
std::string row(const Index& index, std::uint32_t n) {
    const Item i = index.at(n);
    std::string s = hex(i.id, 8);
    const auto add = [&](std::string_view t) { (s += '\t') += t; };
    add(i.name);
    add(index.tab_name(i.tab));
    add(i.kind_name);
    add(std::array{"unknown", "jason", "lucia", "both"}[i.who]);
    add(std::array{"unknown", "tag", "made for"}[static_cast<int>(i.fit)]);
    add(i.label_text);
    add(i.reason);
    add(std::array{"no", "yes", "maybe"}[static_cast<int>(i.place)]);
    add(std::array{"game", "described", "wearer", "shape", "code"}[static_cast<int>(i.name_from)]);
    add(hex(i.slot, 8));
    add(i.states_known ? "" : "?");
    for (std::uint32_t k = 0; k < i.state_count; ++k) (s += k ? "," : "") += hex(i.states[k], 8);
    add(i.loaded ? "loaded" : "");
    add("");
    for (std::uint32_t k = 0; k < i.carrier_count; ++k) {
        const Carrier c = index.carrier(n, k);
        (((((s += k ? "," : "") += hex(c.model, 16)) += ':') += c.model_name) += ':') +=
            c.outfit_is == OutfitIs::known ? hex(c.outfit, 8) : c.outfit_is == OutfitIs::first ? "first" : "";
        (s += ':') += c.person;
    }
    add(i.color);
    add(i.family ? std::to_string(i.family) : "");
    add(i.probably ? "probably" : "");
    add(i.big_body ? "big" : "");
    add(i.animal ? "animal" : "");
    add(std::array{"loaded", "can ask", "may not ask", "nothing known"}[static_cast<int>(i.access)]);
    for (const std::uint8_t who : {i.known_from, i.not_listed_for}) add(std::array{"", "jason", "lucia"}[who]);
    return s;
}

// reads everything there is; with the address checker on, any step outside the file stops the test
std::size_t read_all(const Index& index) {
    std::size_t sum = 0;
    for (std::uint32_t n = 0; n < index.size(); ++n) sum += row(index, n).size();
    for (std::uint32_t k = 0; k < index.kind_count(); ++k) sum += index.kind(k).name.size() + index.kind(k).one.size();
    for (std::uint32_t c = 0; c < index.color_count(); ++c) sum += index.color(c).size();
    for (std::uint32_t f = 0; f < 9000; ++f) for (std::uint32_t k = 0, all = index.family_size(f); k < all; ++k) sum += index.at(static_cast<std::uint32_t>(index.family_member(f, k))).name.size();
    std::uint32_t page[8];
    for (const char* q : {"", "shirt", "a", "1", "91ad10a3"}) sum += index.search({.words = q}, page, 8) + index.search({.words = q, .color = 3, .access = 3, .hidden = true}, page, 8);
    return sum;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::filesystem::path folder = argv[1];
    Index index;
    check(index.size() == 0 && index.at(0).id == 0 && index.find(1) < 0 && index.search({}, nullptr, 0) == 0 && index.kind(0).count == 0, "an index that is not open is empty");
    check(index.open(L"no such file") == Error::no_file, "a missing file");
    auto t = std::chrono::steady_clock::now();
    const Error e = index.open((folder / "ace-items.bin").c_str());
    std::printf("open: %s, %.1f ms\n", text(e), ms_since(t));
    if (e != Error::none) return 1;

    // every row
    std::ifstream rows(folder / "ace-items.tsv", std::ios::binary);
    std::string line;
    std::getline(rows, line);
    std::uint32_t n = 0;
    for (; std::getline(rows, line); ++n) {
        check(n < index.size() && row(index, n) == line, "row " + line.substr(0, 60));
        check(index.find(static_cast<std::uint32_t>(std::strtoul(line.c_str(), nullptr, 16))) == n, "find " + line.substr(0, 8));
    }
    check(n == index.size(), "number of rows");
    std::printf("rows compared: %u\n", n);
    check(index.at(n).id == 0 && index.at(~0u).id == 0 && index.carrier(n, 0).model == 0 && index.carrier(0, 9999).model == 0 && index.find(0) == -1, "out of range");
    std::uint32_t in_kinds = 0;
    for (std::uint32_t k = 0; k < index.kind_count(); ++k) in_kinds += index.kind(k).count;
    check(in_kinds == n, "the kinds hold every item once");

    // searches, whole and in pages
    std::ifstream queries(folder / "queries.tsv", std::ios::binary);
    std::uint32_t asked = 0;
    for (; std::getline(queries, line); ++asked) {
        const auto f = split(line);
        const Query q{f[0], std::atoi(f[1].c_str()), std::atoi(f[2].c_str()), std::atoi(f[4].c_str()), static_cast<std::uint8_t>(std::atoi(f[3].c_str())),
                      std::atoi(f[5].c_str()), static_cast<std::uint8_t>(std::atoi(f[6].c_str())), f[7] == "1", f[8] == "1", f[9] == "1"};
        std::vector<std::uint32_t> all(index.size()), page(777);
        const std::uint32_t total = index.search(q, all.data(), index.size());
        std::string ids;
        for (std::uint32_t i = 0; i < total; ++i) (ids += i ? " " : "") += hex(index.at(all[i]).id, 8);
        check(total == std::strtoul(f[10].c_str(), nullptr, 10) && hex(crc(reinterpret_cast<const std::uint8_t*>(ids.data()), ids.size()), 8) == f[11], "search " + line + " got " + std::to_string(total));
        for (std::uint32_t skip = 0; skip < total; skip += 777) {
            check(index.search(q, page.data(), 777, skip) == total, "total of a page");
            check(std::equal(page.begin(), page.begin() + std::min(777u, total - skip), all.begin() + skip), "page " + line);
        }
    }
    check(asked > 400, "number of searches");
    std::printf("searches compared: %u\n", asked);
    check(index.search({.words = "\xC3"}, nullptr, 0) == 0 && index.search({.words = "\xFF\xFE\x80"}, nullptr, 0) == 0, "broken UTF-8");

    // pieces tested in the real game
    struct { std::uint32_t id; Label label; Place place; const char* reason; } const tests[] = {
        {0x91ad10a3, Label::uses_place, Place::yes, "game_test_place"}, {0x67d2d61f, Label::untested, Place::yes, "gone_without_place"},
        {0x4c919e47, Label::uses_place, Place::yes, "game_test_place"}, {0xdaf10136, Label::saves, Place::no, "game_test_free"}, {0x00eaf759, Label::uses_place, Place::yes, "game_test_place"},
        // the second test
        {0x8af697f2, Label::uses_place, Place::yes, "game_test_place"}, {0xb70bb068, Label::uses_place, Place::yes, "game_test_place"}, {0xb5d23a86, Label::uses_place, Place::yes, "game_test_place"},
        {0x59ba7f9e, Label::uses_place, Place::yes, "game_test_place"}, {0x806b7d17, Label::uses_place, Place::yes, "game_test_place"}, {0x2d338191, Label::uses_place, Place::yes, "game_test_place"},
        {0xd70d5a5d, Label::uses_place, Place::yes, "game_test_place"}, {0xe267b179, Label::uses_place, Place::yes, "game_test_place"}, {0x54798ef3, Label::uses_place, Place::yes, "game_test_place"},
        {0xf66a1dc0, Label::uses_place, Place::yes, "game_test_place"}, {0x984bb406, Label::uses_place, Place::yes, "game_test_place"}, {0x50b569b4, Label::uses_place, Place::yes, "game_test_place"},
        {0xec17d8c8, Label::uses_place, Place::yes, "game_test_place"}, {0x91b55e7a, Label::uses_place, Place::yes, "game_test_place"}, {0xb5d42292, Label::uses_place, Place::yes, "game_test_place"},
        {0x1b4b890a, Label::uses_place, Place::yes, "game_test_place"}, {0x20d3a366, Label::uses_place, Place::yes, "game_test_place"}, {0x09002d44, Label::saves, Place::no, "game_test_free"},
        {0xcb2d9dcc, Label::saves, Place::no, "game_test_free"}, {0x02b84ee7, Label::saves, Place::no, "own_piece_tested"}, {0x00635cf8, Label::untested, Place::unknown, "off_after_load"},
        {0x3efa68a5, Label::untested, Place::unknown, "mark_not_loaded"}, {0x01f714f7, Label::untested, Place::unknown, "own_outfit"}, {0xf5434f36, Label::should_save, Place::no, "own_piece"}, {0x6afb626b, Label::should_save, Place::no, "own_piece"}};
    for (const auto& g : tests) {
        const std::int64_t at = index.find(g.id);
        const Item i = index.at(static_cast<std::uint32_t>(at));
        // nobody in the list wears the vein tattoo or her own ponytail
        check(at >= 0 && i.label == g.label && i.place == g.place && i.reason == g.reason && (i.carrier_count || g.id == 0x1b4b890a || g.id == 0x02b84ee7), "game test " + hex(g.id, 8));
        std::printf("  %08x %.*s: %.*s. %.*s\n", g.id, int(i.name.size()), i.name.data(), int(i.label_text.size()), i.label_text.data(), int(i.reason_text.size()), i.reason_text.data());
    }
    // "Should save": the three groups in which every checked piece stayed, and nothing else
    std::uint32_t should = 0, no_child = 0;
    for (std::uint32_t k = 0; k < index.size(); ++k) {
        const Item i = index.at(k);
        const bool group = i.reason == "item_list" || i.reason == "own_piece" || i.reason == "always_loaded";
        check(group == (i.label == Label::should_save) && (!group || (i.place == Place::no && i.loaded)), "should save " + hex(i.id, 8));
        should += group;
        for (std::uint32_t c = 0; c < i.carrier_count; ++c) no_child += index.carrier(k, c).model_name == "cs_phil_jr";
    }
    check(should > 6000 && no_child == 0, "number of \"Should save\", and no child as a carrier");
    std::printf("should save: %u\n", should);
    const auto police = static_cast<std::uint32_t>(index.find(0x4efa7dce));       // the outfit from VISE's own example
    check(index.carrier(police, 0).outfit == 0xDC7E739B && index.carrier(police, 0).model == 0x9A48388B0AD1E29F && index.carrier(police, 0).outfit_name == "outfit_02", "known outfit first");

    // No working names of the sources, and nothing on a list its own name contradicts
    std::uint32_t working = 0, other_list = 0;
    for (std::uint32_t k = 0; k < index.size(); ++k) {
        const Item i = index.at(k);
        const auto has = [&](std::string_view s) { return i.name.find(s) != std::string_view::npos; };
        const bool bad = has("garment_") || has("Kit Piece") || has("unknown /") || has("other /") || has("Tattoo / ") || has(" pack ");
        const bool odd = (has("toenails") || has("Toenails") || has(" Gel")) != 0 && i.tab == Tab::hair && i.kind_name == "Eyebrows";
        const bool lost = i.name.starts_with("Hoop piercing") ? i.kind_name != "Piercings and earrings" : i.name.starts_with("Flip-flops") ? i.kind_name != "Shoes" :
                          i.name.starts_with("Rectangle glasses") ? i.kind_name != "Glasses" : i.name.starts_with("Necktie") || i.name.starts_with("Sailor tie") ? i.kind_name != "Accessories" : false;
        if (bad || odd || lost) std::printf("     %08x \"%.*s\" in %.*s\n", i.id, int(i.name.size()), i.name.data(), int(i.kind_name.size()), i.kind_name.data());
        working += bad;
        other_list += odd || lost;
    }
    check(!working && !other_list, "plain names, each on the list its name belongs to");
    for (const std::uint32_t toe : {0x299e5342u, 0x3fb391e1u, 0x87dc3486u, 0xc5853363u, 0xfe41a91eu}) {
        const Item i = index.at(static_cast<std::uint32_t>(index.find(toe)));
        check(i.tab == Tab::nails && i.kind_name == "Toenails" && i.label == Label::untested, "toenail polish is no eyebrow, and was never seen in a save");
    }

    // Nails: every one of Lucia's is found by "polish", also those for the toes. No color the game's tag names is lost, and no promise for the salon's polish
    {
        std::vector<std::uint32_t> found(index.size());
        const auto toes_of = [&](const char* words, std::uint32_t& all) {
            all = index.search({.words = words, .tab = static_cast<int>(Tab::nails), .who = kLucia}, found.data(), index.size());
            return static_cast<std::uint32_t>(std::count_if(found.begin(), found.begin() + all, [&](std::uint32_t n) { return index.at(n).kind_name == "Toenails"; }));
        };
        std::uint32_t all = 0, red = 0, salon = 0, wrong = 0;
        for (const char* words : {"nail polish", "polish", "nails"}) { const std::uint32_t toes = toes_of(words, all); check(all == 430 && toes == 51, std::string("all nails for \"") + words + "\": " + std::to_string(all) + ", " + std::to_string(toes) + " for toes"); }
        const std::uint32_t red_toes = toes_of("red toenails", red);
        check(red_toes == red && red_toes >= 7 && toes_of("red polish", all) == red_toes, "\"red polish\" finds all red toenails");
        const Item pink = index.at(static_cast<std::uint32_t>(index.find(0x834946ec)));
        check(pink.color == "pink" && pink.name.starts_with("Pink polish") && index.search({.words = "834946ec", .color = pink.color_no}, found.data(), index.size()) == 1, "834946ec is pink, as the game's tag says");
        for (std::uint32_t k = 0; k < index.size(); ++k) if (const Item i = index.at(k); i.tab == Tab::nails) {
            salon += i.reason == "salon_polish";
            wrong += i.label == Label::should_save || (i.reason == "salon_polish" && (i.label != Label::untested || i.place != Place::no));
        }
        check(salon == 115 && !wrong, "115 salon polishes say Untested and take no storage place, and no nail piece says Should save");
    }

    // Pieces with known names: found by code and by a word, on the right list
    struct { const char* code; const char* words; const char* kind; std::uint8_t who; const char* in_name; } const named[] = {
        {"4c919e47", "racer jacket", "Jackets and coats", kJason, "Racer"}, {"ed014ea6", "spider hoodie", "Hoodies", kJason, "Hoodie"}, {"f743d19b", "cross pants", "Pants", kJason, "jeans"},
        {"1b4b890a", "vein left arm", "Other tattoos", 3, "left arm"}, {"f66a1dc0", "stomach spider", "Other tattoos", 3, "chest or belly"}, {"984bb406", "right arm tattoo", "Other tattoos", 3, "right arm"},
        {"50b569b4", "spider hanging", "Other tattoos", 3, "torso"}, {"cb2d9dcc", "left leg flower tiger", "Other tattoos", 3, "left leg"}, {"ec17d8c8", "right leg flower", "Other tattoos", 3, "right leg"},
        {"d70d5a5d", "bow face", "Other tattoos", 3, "left cheek"}, {"e267b179", "crazy face", "Other tattoos", 3, "face"}};
    std::vector<std::uint32_t> found(index.size());
    const auto finds = [&](const Query& q, std::uint32_t id) {
        const std::uint32_t total = index.search(q, found.data(), index.size());
        return std::any_of(found.begin(), found.begin() + total, [&](std::uint32_t k) { return index.at(k).id == id; });
    };
    for (const auto& c : named) {
        const auto id = static_cast<std::uint32_t>(std::strtoul(c.code, nullptr, 16));
        const std::int64_t at = index.find(id);
        const Item i = index.at(static_cast<std::uint32_t>(at));
        check(at >= 0 && i.kind_name == c.kind && i.who == c.who && i.name.find(c.in_name) != std::string_view::npos && !i.probably, std::string("named piece ") + c.code);
        check(finds({.words = c.code}, id) && finds({.words = c.words}, id) && finds({.words = c.words, .kind = i.kind, .who = kLucia}, id) == (c.who != kJason), std::string("search for ") + c.words);
    }
    for (const std::uint32_t id : {0x1b4b890au, 0xf66a1dc0u, 0x984bb406u, 0x50b569b4u, 0xd70d5a5du, 0xe267b179u}) check(index.at(static_cast<std::uint32_t>(index.find(id))).reason == "game_test_place", "a tattoo that stayed in its place " + hex(id, 8));
    check(index.at(static_cast<std::uint32_t>(index.find(0xcb2d9dcc))).reason == "game_test_free" && index.at(static_cast<std::uint32_t>(index.find(0xec17d8c8))).label == Label::uses_place, "the other two");

    // Nothing of a child, and no bare body
    for (const std::uint32_t id : {0x10db4714u, 0x20b35510u, 0x4b6daa84u, 0x4b7b8cddu, 0x0d30b509u, 0x25fd1f01u, 0x9ba31d3du, 0xf934e9f8u, 0xca9e0ac5u}) check(index.find(id) < 0, "a child's piece is not listed " + hex(id, 8));
    for (const char* list : {"left-out.tsv", "left-out-body.tsv"}) {
        std::ifstream ids(folder / list, std::ios::binary);
        std::getline(ids, line);
        std::uint32_t count = 0;
        for (; std::getline(ids, line); ++count) check(index.find(static_cast<std::uint32_t>(std::strtoul(line.c_str(), nullptr, 16))) < 0, std::string(list) + " " + line.substr(0, 8));
        check(count > 75, list);
    }
    for (const std::uint32_t id : {0xfae2aa5fu, 0x5043d2d9u, 0xb6fd1d3cu, 0x4c9d5577u}) check(index.find(id) < 0, "cross pants without a definition");

    // The best hit first: the piece's own name before its group, that before a wearer's name, a whole word before letters inside one (search.py)
    const auto first = [&](const Query& q) { std::uint32_t at = 0; return index.search(q, &at, 1) ? index.at(at) : Item{}; };
    check(first({.words = "cross pants"}).id == 0xf743d19b, "the cross pants come first, though Ace can't bring them in yet");
    check(first({.words = "f743d19b"}).id == 0xf743d19b, "a code comes first");
    for (const auto& [words, kind, in_name] : {std::tuple{"neck tattoo", "Other tattoos", "neck"}, {"face tattoo", "Other tattoos", "face"}, {"wing tattoo", "Shop tattoos", "Wings"}, {"scar", "Skin details", "Scars"}, {"red dress", "Dresses and jumpsuits", "Red"},
                                               {"bikini", "Bras and bikini tops", "Bikini"}, {"police uniform", "Shirts", "Police"}, {"ear", "Headphones", "ear"}, {"grey sweatpants", "Pants", "Gray"}, {"gold teeth", "Grills", "Gold"}, {"bulletproof vest", "Body armor", "vest"},
                                               {"fur coat", "Jackets and coats", "Fur"}, {"purple hair", "Hair colors", "Lilac"}, {"stockings", "T-shirts and tops", "Tights"}, {"jumper", "T-shirts and tops", "Sweatshirt"},
                                               {"bald", "Hairstyles", "Buzz"}, {"tie", "Accessories", "ie"}, {"beard", "Beards", "eard"}, {"chest hair", "Body hair", "hest"}, {"nurse", "T-shirts and tops", "Scrubs"}}) {
        const Item i = first({.words = words});
        check(i.id && i.kind_name == kind && i.name.find(in_name) != std::string_view::npos, std::string("first hit for ") + words + ": " + std::string(i.name) + " in " + std::string(i.kind_name));
    }
    for (const char* q : {"tattoo", "hoodie", "red", "mandy"}) { // within the same points, what Ace can bring in comes first; the points of one word never go down
        const std::uint32_t total = index.search({.words = q}, found.data(), index.size());
        std::uint32_t changes = 0;
        for (std::uint32_t k = 1; k < total; ++k) changes += (index.at(found[k]).access <= Access::can_ask) && (index.at(found[k - 1]).access > Access::can_ask);
        check(total > 5 && changes < 12, std::string("ready pieces first: ") + q + " " + std::to_string(changes));
    }
    // nothing has every word: only when asked, and then what the last word names
    for (const auto& [words, kind] : {std::pair{"belly piercing", "Piercings and earrings"}, {"red lipstick", "Make-up"}, {"high heels", "Shoes"}, {"zzzz hats", "Hats and caps"}, {"hats zzzz", "Hats and caps"}, {"jaket", "Jackets and coats"}, {"grey hodie", "Hoodies"}, {"hoodei", "Hoodies"}, {"snekers", "Shoes"}})
        check(!index.search({.words = words}, nullptr, 0) && first({.words = words, .closest = true}).kind_name == kind, std::string("closest to ") + words);
    check(!index.search({.words = "zzzz", .closest = true}, nullptr, 0) && !index.search({.words = "zzzz qqqq", .closest = true}, nullptr, 0), "nothing is closest to nonsense");

    { // whole words before the beginnings of longer ones
        const std::uint32_t whole = index.search({.words = "scar", .whole = true}, found.data(), index.size()), total = index.search({.words = "scar"}, found.data(), index.size());
        std::uint32_t late = 0;
        for (std::uint32_t k = 0; k < whole; ++k) late += index.at(found[k]).name.find("Scarlet") != std::string_view::npos || index.at(found[k]).name.find("carf") != std::string_view::npos;
        check(whole > 2 && whole < total && !late, "scar: the scars, then the scarves");
    }
    for (std::uint32_t k = 0; k < index.size(); ++k) {
        const Item i = index.at(k);
        check(i.name.find("young)") == std::string_view::npos && i.name.find("olour") == std::string_view::npos && (i.name_from == NameFrom::game || (i.name.find("grey") == std::string_view::npos && i.name.find("Grey") == std::string_view::npos)), "one spelling, and nobody is called young " + hex(i.id, 8));
    }

    // The new kinds, the models, the colors and the ways to load
    std::uint32_t by_save = 0, animals = 0, hidden_kinds = 0, in_family = 0, two_colors = 0;
    const std::uint32_t everything = index.search({}, nullptr, 0), with_hidden = index.search({.hidden = true}, nullptr, 0);
    for (std::uint32_t k = 0; k < index.kind_count(); ++k) {
        const Kind kind = index.kind(k);
        hidden_kinds += kind.hidden;
        check(kind.hidden == (kind.name == "Animal parts") && index.search({.kind = static_cast<int>(k)}, nullptr, 0) == (kind.hidden ? 0 : kind.count) &&
              index.search({.kind = static_cast<int>(k), .hidden = true}, nullptr, 0) == kind.count, "kind " + std::string(kind.name));
        check(kind.name != "Chest hair", "body hair is one kind");
    }
    for (std::uint32_t k = 0; k < index.size(); ++k) {
        const Item i = index.at(k);
        animals += i.animal;
        check(i.animal == (i.kind_name == "Animal parts") && (!i.animal || !i.who), "animal parts are nobody's " + hex(i.id, 8));
        by_save += i.loaded && i.access != Access::loaded;
        check((i.access != Access::loaded || i.loaded) && (i.access != Access::nothing || !i.carrier_count) && index.color(i.color_no) == i.color && i.color.empty() == !i.color_no, "access and color " + hex(i.id, 8));
        if (!i.family) continue;
        ++in_family;
        bool here = false, color = false;
        for (std::uint32_t f = 0; f < index.family_size(i.family) && !(here && color); ++f) {
            const Item other = index.at(static_cast<std::uint32_t>(index.family_member(i.family, f)));
            check(other.kind == i.kind && other.family == i.family, "one model, one kind " + hex(i.id, 8));
            here = here || other.id == i.id;
            color = color || (other.color_no && i.color_no && other.color_no != i.color_no);
        }
        check(here && index.family_size(i.family) > 1, "a piece is in its own family");
        two_colors += color;
    }
    // loaded in the scan only because the loaded save had them stored: nothing Ace could count on
    check(by_save > 20 && by_save < 46, "pieces only a save brought: " + std::to_string(by_save));
    { const Item i = index.at(static_cast<std::uint32_t>(index.find(0xf743d19b))); check(i.loaded && i.access == Access::nothing, "only the save brought it f743d19b"); }
    // the scan found grown people who wear these. That says nothing about saving: the labels come from the saves and the game tests
    for (const auto& [id, label, reason] : {std::tuple{0x50b569b4u, Label::uses_place, "game_test_place"}, {0xed014ea6u, Label::untested, "needs_place"}, {0xf66a1dc0u, Label::uses_place, "game_test_place"}, {0x984bb406u, Label::uses_place, "game_test_place"},
                                            {0xec17d8c8u, Label::uses_place, "game_test_place"}, {0xd70d5a5du, Label::uses_place, "game_test_place"}, {0xe267b179u, Label::uses_place, "game_test_place"}}) {
        const Item i = index.at(static_cast<std::uint32_t>(index.find(id)));
        check(i.access == Access::can_ask && index.carrier(static_cast<std::uint32_t>(index.find(id)), 0).outfit && i.label == label && i.reason == reason, "somebody can bring it, and its label is the known one " + hex(id, 8));
    }
    // in every look the game gives Lucia, and not to be seen: actions/ would take it for a bra and leave her without one
    for (const std::uint32_t id : {0x49400ca6u, 0x5f6891a8u}) check(index.at(static_cast<std::uint32_t>(index.find(id))).kind_name == "Unsorted", "no bra " + hex(id, 8));
    // colors of other hair: not among the hair colors, and body hair's not on the hair page (there it would take the hair color away)
    for (const auto& [id, kind, word] : {std::tuple{0x018ec847u, "Beard and brow colors", "Brow color"}, {0x42770a48u, "Beard and brow colors", "Beard color"}, {0x72c83830u, "Eyelashes", "Eyelash color"}, {0x00bd7c4du, "Body hair colors", "Body hair color"}}) {
        const Item i = index.at(static_cast<std::uint32_t>(index.find(id)));
        check(i.kind_name == kind && i.name.starts_with(word), "whose color " + hex(id, 8));
    }
    for (std::uint32_t k = 0; k < index.size(); ++k)
        if (const Item i = index.at(k); i.name.find("ody hair color") != std::string::npos || i.name.find("eg hair color") != std::string::npos) check(i.tab == Tab::body, "body hair's color is on the body page " + hex(i.id, 8));
    // the ids that fit a garment's file name by chance keep their own kind and get no name from it
    { // what the player should be told about whose piece it is
        const Item both = index.at(static_cast<std::uint32_t>(index.find(0x048030be))), worn = index.at(static_cast<std::uint32_t>(index.find(0x0677760e)));
        check(worn.who == 3 && worn.not_listed_for == kLucia && worn.fit == Fit::tag_only, "a man's shirt women wear");
        std::uint32_t from[3] = {};
        for (std::uint32_t k = 0; k < index.size(); ++k) ++from[index.at(k).known_from];
        check(from[kJason] > 100 && from[kLucia] > 100 && from[kJason] + from[kLucia] > 1100 && both.id == 0x048030be, "known from one, fits both");
    }
    for (const std::uint32_t id : {0x0bf63645u, 0x282feeb8u}) { const Item i = index.at(static_cast<std::uint32_t>(index.find(id))); check(i.animal && i.name.starts_with("Animal body"), "no watch " + hex(id, 8)); }
    check(hidden_kinds == 1 && animals > 2000 && with_hidden == index.size() && everything == index.size() - animals, "animals are in no normal list");
    check(!finds({.words = "animal body"}, 0) && index.search({.words = "animal body"}, nullptr, 0) < 200 && index.search({.words = "animal body", .hidden = true}, nullptr, 0) > 500, "a search does not find animals unless asked");
    check(index.family_size(0) == 0 && index.family_member(0, 0) == -1 && index.family_size(~0u) == 0 && index.family_member(1, 1u << 30) == -1 && index.color(999).empty(), "families and colors out of range");
    std::uint32_t by_color = 0, by_access = 0;
    for (std::uint32_t c = 0; c < index.color_count(); ++c) by_color += index.search({.color = static_cast<int>(c)}, nullptr, 0);
    for (int a = 0; a < 4; ++a) by_access += index.search({.access = static_cast<std::uint8_t>(1 << a)}, nullptr, 0);
    check(by_color == everything && by_access == everything && in_family > 40000 && two_colors > 10000, "every piece has one color entry and one way");
    std::printf("animals: %u, in a family: %u, with another color beside it: %u\n", animals, in_family, two_colors);

    // damaged files: cut short, changed, and changed with a checksum that fits again
    const auto good = bytes_of(folder / "ace-items.bin");
    const auto refused = [&](const std::vector<std::uint8_t>& b, const char* what) { Index x; check(x.open(b.data(), b.size()) != Error::none && !x.ready() && !x.size(), what); };
    std::mt19937 random(7);
    for (std::size_t size : {std::size_t{0}, std::size_t{7}, std::size_t{8}, std::size_t{23}, std::size_t{175}, std::size_t{176}, good.size() / 2, good.size() - 1})
        refused({good.begin(), good.begin() + size}, "a file cut short");
    auto longer = good;
    longer.push_back(0);
    refused(longer, "a file with something added");
    for (int i = 0; i < 40; ++i) {
        auto b = good;
        b[random() % b.size()] ^= static_cast<std::uint8_t>(1u << random() % 8);
        refused(b, "one bit changed");
    }
    int kept = 0, dropped = 0;
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 150;
    for (int i = 0; i < rounds; ++i) {
        auto b = good;
        std::uint32_t at[19], count[19];
        for (int s = 0; s < 19; ++s) { std::memcpy(at + s, b.data() + 24 + 8 * s, 4); std::memcpy(count + s, b.data() + 28 + 8 * s, 4); }
        const int s = i % 20;
        const std::uint32_t start = s == 19 ? 24 : at[s], end = s == 19 ? 176 : s == 18 ? static_cast<std::uint32_t>(b.size()) : at[s + 1];
        for (int k = 0; k < 3; ++k) b[start + random() % (end - start)] = static_cast<std::uint8_t>(random());
        const std::uint32_t c = crc(b.data() + 24, b.size() - 24);
        std::memcpy(b.data() + 16, &c, 4);
        Index x;
        if (x.open(b.data(), b.size()) == Error::none) { ++kept; check(read_all(x) > 0, "reading a changed file"); } else ++dropped;
    }
    std::printf("changed files with a fitting checksum: %d refused, %d opened and read to the end\n", dropped, kept);

    // speed
    for (const char* q : {"", "a", "biker jacket", "mandy shoes", "zzzz"}) {
        std::uint32_t page[50], total = 0;
        t = std::chrono::steady_clock::now();
        for (int i = 0; i < 50; ++i) total = index.search({.words = q}, page, 50);
        std::printf("  search \"%s\": %u found, %.3f ms\n", q, total, ms_since(t) / 50);
    }
    std::printf(failed ? "%d CHECKS FAILED\n" : "all checks passed\n", failed);
    return failed != 0;
}
