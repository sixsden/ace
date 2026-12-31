// Which code is it? One plain sentence for each.
#include "internal.hpp"
#include <utility>

namespace ace::share {
using namespace detail;
namespace {
char low(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool letter(char c) noexcept { c = low(c); return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }

struct Mark { std::size_t at; Is is; };
// "SG2-", "sgv 2 -", "SGBODY1-" ...: where codes may start, in the order of the text
std::vector<Mark> marks(std::string_view s)
{
    std::vector<Mark> out;
    for (std::size_t i = 0; i + 2 < s.size(); ++i) {
        if (low(s[i]) != 's' || low(s[i + 1]) != 'g' || (i && letter(s[i - 1]) && s[i - 1] != '_')) continue;
        std::size_t n = i + 2;
        std::string word;
        const auto blank = [&] { while (n < s.size() && (s[n] == ' ' || s[n] == '\t')) ++n; };
        while (n < s.size() && word.size() < 5 && low(s[n]) >= 'a' && low(s[n]) <= 'z') word += low(s[n++]);
        blank();
        const std::size_t digits = n;
        while (n < s.size() && n - digits < 3 && s[n] >= '0' && s[n] <= '9') ++n;
        if (n == digits) { if (word == "body") out.push_back({i, Is::Body}); continue; }
        blank();
        if (n >= s.size() || !(s[n] == '-' || (word == "t" && s[n] == '.') || static_cast<unsigned char>(s[n]) >= 0x80)) { if (word == "body") out.push_back({i, Is::Body}); continue; }
        if (word.empty()) out.push_back({i, Is::Outfit});
        else if (word == "v") out.push_back({i, Is::Car});
        else if (word == "body") out.push_back({i, Is::Body});
        else if (word == "p" || word == "t") out.push_back({i, Is::Other});
    }
    return out;
}
std::string_view broken(Is is, codes::Error e) noexcept
{
    using E = codes::Error;
    if (e == E::no_memory) return kNoMemory;
    if (e == E::share_version) return "This code was made for a newer version. This Ace can't read it.";
    if (e == E::share_too_long) return "That is too long for a code. Copy only the code and try again.";
    if (e == E::share_unknown_model || e == E::share_base_changed) return "This is a car code for a car Ace does not know. Cars are not in Ace yet.";
    switch (is) {
    case Is::Outfit: return e == E::share_bad_code ? "This outfit code is complete, but what is in it is not a valid outfit." : "This outfit code is damaged. Copy the whole code and paste it again.";
    case Is::Body: return "This body code is damaged. Copy the whole code and paste it again.";
    default: return "This car code is damaged. Cars are not in Ace yet.";
    }
}

// a car code has to be the whole text for codes/, so cut it out of a message: up to the next blank, without what chats add
codes::Result<codes::Car> read_car(std::string_view text, std::size_t at)
{
    auto whole = codes::read_car_code(text);
    if (whole.ok()) return whole;
    std::string_view s = text.substr(at);
    std::size_t end = 0;
    while (end < s.size() && (letter(s[end]) || s[end] == '-')) ++end;
    s = s.substr(0, end);
    while (!s.empty() && (s.back() == '_' || s.back() == '-')) s.remove_suffix(1);
    auto cut = codes::read_car_code(s);
    return cut.ok() ? std::move(cut) : cut.error() != codes::Error::share_not_code ? std::move(cut) : std::move(whole);
}

std::string car_sentence(const codes::CarSummary& c)
{
    std::string s = "Car code: " + (c.known_model ? c.model : "a car Ace has no name for") + (c.police ? ", police" : "");
    if (!c.plate.empty()) s += ", plate " + c.plate;
    return s + ", " + count(static_cast<int>(c.parts), "part", "parts") + ". Cars are not in Ace yet.";
}

Found look(const hash::Table& t, std::string_view text)
{
    Found f;
    if (std::all_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) <= ' '; })) { f.sentence = "There is nothing to read yet. Copy a code first."; return f; }
    if (f.npcs = read_npcs(text); !f.npcs.empty()) { // before the hashes: a line of them has many
        std::erase_if(f.npcs, [](const NpcCode& n) { return n.pieces.empty(); });
        f.is = f.npcs.empty() ? Is::Broken : Is::Npc;
        f.sentence = f.npcs.empty() ? "There are no pieces in this NPC code. Copy the whole line and paste it again."
                   : f.npcs.size() == 1 ? "NPC code, " + count(static_cast<int>(f.npcs[0].pieces.size()), "piece", "pieces") + '.' : std::to_string(f.npcs.size()) + " NPC codes.";
        return f;
    }
    const auto found = marks(text.substr(0, std::min<std::size_t>(text.size(), 200'000)));
    Is first = Is::Nothing;
    codes::Error why = codes::Error::none;
    const auto failed = [&](Is is, codes::Error e) { if (first == Is::Nothing) { first = is; why = e; } };
    bool tried[8]{};                        // the readers look for their code in the whole text: once each
    for (const Mark& m : found) {
        if (std::exchange(tried[static_cast<int>(m.is)], true)) continue;
        if (m.is == Is::Outfit) {
            if (auto r = codes::read_outfit_code(text); r.ok()) {
                f.is = Is::Outfit;
                f.outfit = std::move(r).value();
                f.sentence = std::string("Outfit code for ") + name_of(from_codes(f.outfit.character)) + ", " + count(static_cast<int>(f.outfit.garments.size()), "piece", "pieces") + '.';
                return f;
            } else failed(m.is, r.error());
        } else if (m.is == Is::Body) {
            if (auto r = codes::read_body_code(text); r.ok()) {
                f.is = Is::Body;
                f.body = r.value();
                f.sentence = "Body code, " + count(static_cast<int>(f.body.count()), "slider", "sliders") + ". It works for Lucia and Jason.";
                return f;
            } else failed(m.is, r.error());
        } else if (m.is == Is::Car) {
            if (auto r = read_car(text, m.at); r.ok()) {
                auto sum = codes::summarize_car(r.value());
                if (!sum.ok()) { failed(m.is, sum.error()); continue; }
                f.is = Is::Car;
                f.car = std::move(sum).value();
                f.sentence = car_sentence(f.car);
                return f;
            } else failed(m.is, r.error());
        } else if (first == Is::Nothing) first = Is::Other;
    }
    if (first == Is::Other) { f.is = Is::Other; f.sentence = "This is a Save Garage Studio code. Ace can't use those."; return f; }
    if (first != Is::Nothing) { f.is = Is::Broken; f.error = why; f.sentence = broken(first, why); return f; }

    // a name is only a hash when the lists know it, or every word would be one
    const hash::Parsed line = t.ready() ? t.parse_line(text) : hash::Parsed{}, one = line.hash ? line : hash::parse(text);
    if (one.hash && (one.how == hash::How::Line || one.how == hash::How::Hex || t.known(Who::Lucia, one.hash).known)) {
        f.is = Is::Hash;
        f.sentence = "This is a hash, not a code. Use it in the Custom hash section.";
        return f;
    }
    f.sentence = "There is no code in this. Ace reads codes that start with SG2-, SGBODY1- or npc.";
    return f;
}
} // namespace

Found look_at(const hash::Table& table, std::string_view pasted) noexcept
{
    try { return look(table, pasted); } catch (...) { Found f; f.is = Is::Broken; f.error = codes::Error::no_memory; return f; }
}

} // namespace ace::share
