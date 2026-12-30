// The body sliders on the command line, for test/body_diff.py. Reads one request a line from stdin and prints one line
// for each. Texts are hex, so a line break in one is no problem.
//
//   strict|paste <hex>        -> ok <body>
//   write <body>              -> ok <code>
//   read <kits>               -> ok <body> <unlisted> <repeated>
//   shape <who> <kits> <pick> -> ok <kits> placed|unplaced
//   exact <who> <kits> <body> -> the same, for exactly this body
//   snap <layer> <amount>     -> ok <kit> <tenths> exact|snapped
//   sliders                   -> ok <layer>=<name>=<kit>:<tenths>,...;|...
//   errors                    -> ok <name>=<message>|...
//
// A <body> or <pick> is <layer>=<kit>,... (kit 00000000: neutral) and <kits> is <kit>:<state>,... ("-" for none). A
// refusal prints the error's name. "?" is a request this tool doesn't understand.
#include <cstdio>
#include <iostream>
#include <sstream>

#include <fcntl.h>
#include <io.h>

#include "body.hpp"

namespace {
using namespace ace::codes;

std::string from_hex(std::string_view hex) {
    std::string out;
    if (hex == "-") return out;
    const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) out += static_cast<char>(digit(hex[i]) * 16 + digit(hex[i + 1]));
    return out;
}
std::uint32_t number(const std::string& text) { return static_cast<std::uint32_t>(std::stoul(text, nullptr, 16)); }
std::string hash(std::uint32_t v) {
    char text[9];
    std::snprintf(text, sizeof text, "%08x", v);
    return text;
}

// "<8 hex>?<8 hex>,..." as pairs
std::vector<Garment> pairs(const std::string& text) {
    std::vector<Garment> out;
    std::string one;
    if (text != "-")
        for (std::istringstream list(text); std::getline(list, one, ',');) out.push_back({number(one.substr(0, 8)), number(one.substr(9))});
    return out;
}
std::string show(std::span<const Garment> kits) {
    std::string out;
    for (const Garment& g : kits) out += hash(g.item) + ':' + hash(g.state) + ',';
    return out.empty() ? "-" : out;
}
std::string show(const BodyShape& shape) {
    std::string out;
    for (std::size_t i = 0; i < kBodySliders; ++i)
        if (shape.kit(i) != 0) out += hash(body_sliders()[i].layer) + '=' + hash(shape.kit(i)) + ',';
    return out.empty() ? "-" : out;
}
template <class T>
Error fill(T& to, const std::string& text) {
    for (const Garment& g : pairs(text))
        if (const Error e = to.set(g.item, g.state); e != Error::none) return e;
    return Error::none;
}
template <class T, class F>
std::string answer(const Result<T>& result, F&& text) {
    return result ? "ok " + text(result.value()) : std::string(error_name(result.error()));
}

std::string reply(const std::string& line) {
    std::istringstream in(line);
    std::string what, a, b, c;
    in >> what >> a >> b >> c;
    const auto body = [](const BodyShape& s) { return show(s); };
    if (what == "strict") return answer(read_body_code_strict(from_hex(a)), body);
    if (what == "paste") return answer(read_body_code(from_hex(a)), body);
    if (what == "write") {
        BodyShape shape;
        if (const Error e = fill(shape, a); e != Error::none) return std::string(error_name(e));
        return answer(write_body_code(shape), [](const std::string& s) { return s; });
    }
    if (what == "read") {
        const BodyReading r = read_body_sliders(pairs(a));
        std::size_t shown = 0;
        for (std::size_t i = 0; i < kBodySliders; ++i) shown += r.shape.tenths(i).has_value();
        if (shown != r.shape.count()) return "count";
        return "ok " + show(r.shape) + ' ' + std::to_string(r.unlisted) + ' ' + std::to_string(r.repeated);
    }
    if (what == "shape" || what == "exact") {
        BodyPick pick;
        BodyShape shape;
        const Error e = what == "shape" ? fill(pick, c) : fill(shape, c);
        if (e != Error::none) return std::string(error_name(e));
        if (what == "exact") pick = BodyPick(shape);
        return answer(apply_body_pick(a == "lucia" ? Character::lucia : Character::jason, pairs(b), pick),
                      [](const BodyEdit& edit) { return show(edit.kits) + (edit.placed ? " placed" : " unplaced"); });
    }
    if (what == "snap")
        return answer(nearest_body_step(number(a), std::stod(b)), [](const NearestStep& s) {
            return hash(s.kit) + ' ' + std::to_string(s.tenths) + (s.snapped ? " snapped" : " exact");
        });
    if (what == "sliders") {
        std::string out = "ok ";
        for (const BodySlider& s : body_sliders()) {
            out.append(hash(s.layer)).append("=").append(s.name).append("=");
            for (const BodyStep& step : s.steps) out += hash(step.kit) + ':' + std::to_string(step.tenths) + ',';
            out += '|';
        }
        return out;
    }
    if (what == "errors") {
        std::string out = "ok ";
        for (int e = 0; e <= static_cast<int>(Error::no_memory); ++e)
            out.append(error_name(static_cast<Error>(e))).append("=").append(body_error_message(static_cast<Error>(e))).append("|");
        return out;
    }
    return "?";
}
}  // namespace

int main() {
    _setmode(_fileno(stdout), _O_BINARY);
    for (std::string line; std::getline(std::cin, line);) std::cout << reply(line) << std::endl;
    return 0;
}
