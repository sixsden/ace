// Which view fits which piece
#include "ace/preview/preview.hpp"
#include <algorithm>
#include <cctype>
#include <initializer_list>

namespace ace::preview {
namespace {
bool letter(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }
bool has(std::string_view text, std::string_view word) // as a whole word: "ear" is not in "forearm"
{
    for (std::size_t at = text.find(word); at != text.npos; at = text.find(word, at + 1))
        if ((!at || !letter(text[at - 1])) && (at + word.size() == text.size() || !letter(text[at + word.size()]))) return true;
    return false;
}
bool any(std::string_view text, std::initializer_list<std::string_view> words) { return std::any_of(words.begin(), words.end(), [&](auto w) { return has(text, w); }); }

Shot tattoo(std::string_view name) // "Tattoo, left forearm - design 245". The names from the shops say nothing about the place
{
    if (!name.starts_with("tattoo, ")) return {};
    const std::string_view place = name.substr(8, name.find(" - ", 8) - 8);
    const bool left = has(place, "left"), right = has(place, "right"), behind = has(place, "back side");
    const float side = left == right ? 0.f : left ? 1.f : -1.f;
    const auto from = [&](float turn) { return behind ? 180.f : side * turn; };
    if (any(place, {"butt"})) return {View::legs, 180};
    if (has(place, "leg") || any(place, {"thigh", "knee", "hip", "lower body"})) return {View::legs, from(40)}; // before the arms: there are leg sleeves
    if (any(place, {"foot", "ankle", "toes"})) return {View::feet, 0};
    if (any(place, {"hand", "fingers", "wrist"})) return {View::hands, right && !left ? -50.f : 50.f};
    if (any(place, {"forearm", "arm", "sleeve", "elbow", "shoulder"})) return {View::upper, from(40)};
    if (has(place, "neck")) return {View::face, from(60)};
    if (any(place, {"cheek", "jaw", "ear", "temple"})) return {View::face, from(40)};
    if (any(place, {"face", "forehead", "chin", "head", "eyebrow", "lip"})) return {View::face, from(0)};
    if (has(place, "ribs")) return {View::upper, from(60)};
    if (has(place, "back")) return {View::upper, 180};
    if (any(place, {"chest", "belly", "torso", "collarbone", "upper body"})) return {View::upper, from(0)};
    return {};
}
} // namespace

const char* name_of(View view)
{
    static constexpr const char* names[] = {"whole body", "upper body", "legs", "feet", "face", "hand", "as before"};
    return names[static_cast<std::size_t>(view)];
}

Shot shot_for(std::string_view kind, std::string_view full_name)
{
    char small[160];
    const std::size_t n = std::min(full_name.size(), sizeof small);
    std::transform(full_name.begin(), full_name.begin() + static_cast<std::ptrdiff_t>(n), small, [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    const std::string_view name(small, n);
    const auto is = [&](std::initializer_list<std::string_view> kinds) { return std::find(kinds.begin(), kinds.end(), kind) != kinds.end(); };
    if (is({"Other tattoos", "Shop tattoos", "Tattoos"})) return tattoo(name);
    if (is({"Toenails"})) return {View::feet, 0};
    if (is({"Piercings and earrings"}) && (any(name, {"belly", "navel", "nipple", "body piercing"}))) return {View::upper, 0};
    if (is({"T-shirts and tops", "Shirts", "Sweatshirts", "Hoodies", "Jackets and coats", "Vests", "Body armor", "Bras and bikini tops", "Necklaces and chains"})) return {View::upper, 0};
    if (is({"Watches", "Bracelets", "Rings", "Gloves", "Fingernails"})) return {View::hands, has(name, "right") && !has(name, "left") ? -50.f : 50.f}; // one hand from near by, or a ring is 5 pixels wide
    if (is({"Pants", "Shorts", "Skirts", "Leggings", "Underwear and bikini bottoms"})) return {View::legs, 0};
    if (is({"Shoes", "Socks"})) return {View::feet, 0};
    if (is({"Hats and caps", "Helmets", "Masks", "Glasses", "Headphones", "Hairstyles", "Hair colors", "Beards", "Beard and brow colors", "Eyebrows", "Heads", "Eyes",
            "Eyelashes", "Teeth", "Grills", "Make-up", "Piercings and earrings"})) return {View::face, 0};
    if (is({"Animal parts", "Car parts"})) return {View::keep, 0};
    return {}; // the whole body, also for whatever the catalog may bring later
}

} // namespace ace::preview
