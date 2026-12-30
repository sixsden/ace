// Answers diff_test.py, one line for each line. Lists are "kit.state,kit.state" in hex, texts are hex bytes.
//   share_tool.exe ace-hash.bin ace-items.bin
#include "../src/internal.hpp"
#include "common.hpp"
#include <iostream>
#include <sstream>

namespace {
Who who_of(const std::string& s) { return s == "jason" ? Who::Jason : Who::Lucia; }
u32 num(const std::string& s) { return static_cast<u32>(std::strtoul(s.c_str(), nullptr, 16)); }
KitList kits(const std::string& s)
{
    KitList l;
    std::stringstream in(s == "-" ? "" : s);
    for (std::string x; std::getline(in, x, ',');) l.push_back({num(x.substr(0, 8)), num(x.substr(9))});
    return l;
}
std::string text(const KitList& l)
{
    std::string s;
    char b[24];
    for (const Kit k : l) { std::snprintf(b, sizeof b, "%s%08x.%08x", s.empty() ? "" : ",", k.id, k.state); s += b; }
    return s.empty() ? "-" : s;
}
std::string bytes(const std::string& h)
{
    std::string s;
    for (std::size_t i = 0; i + 1 < h.size(); i += 2) s += static_cast<char>(num(h.substr(i, 2)));
    return s;
}
std::string hexed(const std::string& s) { std::string o; char b[4]; for (unsigned char c : s) { std::snprintf(b, sizeof b, "%02x", c); o += b; } return o.empty() ? "-" : o; }
} // namespace

int main(int argc, char** argv)
{
    Data d;
    if (!d.open(argc, argv)) return 2;
    std::ios::sync_with_stdio(false);
    for (std::string line; std::getline(std::cin, line);) {
        std::stringstream in(line);
        std::string cmd, a, b, c, e;
        in >> cmd >> a >> b >> c >> e;
        std::ostringstream out;
        if (cmd == "kind") {            // who kit: SaveGarage's clothes and look bits, and what Ace makes of the piece
            const Who w = who_of(a);
            const auto g = detail::garment(num(b));
            out << bool(g.bits & detail::of(w, detail::kClothesL)) << ' ' << bool(g.bits & detail::of(w, detail::kLookL)) << ' ' << static_cast<int>(detail::kind_of(d.lists, w, num(b), {})) << ' ' << std::hex << detail::slot_of(g);
        } else if (cmd == "outfit") {   // who worn code
            const State now = character(who_of(a), kits(b));
            codes::Outfit o{to_codes(now.who), kPlainOutfit, 0, {}};
            for (Kit k : kits(c)) o.garments.push_back({k.id, k.state});
            const auto p = plan_outfit(d.lists, now, o, {.unknown_too = true});
            out << static_cast<int>(p.can) << ' ' << text(p.can == Can::No ? now.find(swap::kWornRecord)->kits : p.change.after.find(swap::kWornRecord)->kits) << ' ';
            for (const auto& x : p.pieces) out << static_cast<int>(x.why) << (x.fate == Fate::GoesOn ? "+" : "-") << ',';
            out << ' ' << hexed(p.preview) << ' ' << text(p.change.carry);
        } else if (cmd == "export") {   // who worn
            const auto x = export_outfit(d.lists, character(who_of(a), kits(b)));
            out << (x.done ? x.code : "-") << ' ' << x.left_out.size();
        } else if (cmd == "body") {     // who look code: the look after the code, after a reset, and the code read back
            State now = character(who_of(a), {});
            now.records[0].kits = kits(b);
            const auto r = codes::read_body_code(c);
            const auto run = [&](const BodyPlan& p) { return text(p.can == Can::Yes ? p.change.after.records[0].kits : p.can == Can::Nothing ? now.records[0].kits : KitList{}); };
            out << (r.ok() ? run(plan_body(d.lists, now, r.value())) : "error") << ' ' << run(plan_body_reset(d.lists, now)) << ' ' << [&] { const auto x = export_body(now); return x.done ? x.code : std::string("-"); }();
        } else if (cmd == "slider") {   // who look slider step
            State now = character(who_of(a), {});
            now.records[0].kits = kits(b);
            const auto p = plan_slider(d.lists, now, static_cast<std::size_t>(std::atoi(c.c_str())), std::atoi(e.c_str()));
            out << text(p.can == Can::Yes ? p.change.after.records[0].kits : p.can == Can::Nothing ? now.records[0].kits : KitList{});
        } else if (cmd == "fit") {      // label flag slotflag labels
            codes::Outfit o{codes::Character::lucia, num(a), num(b), {{1, 1}}};
            std::vector<u32> labels;
            for (Kit k : kits(e)) labels.push_back(k.id);
            const auto f = fit(o, labels, num(c));
            out << std::hex << f.label << ' ' << f.flag << ' ' << f.label_changed << ' ' << f.flag_changed;
        } else if (cmd == "look") {     // text
            const auto f = look_at(d.table, bytes(a));
            KitList l;
            for (auto g : f.outfit.garments) l.push_back({g.item, g.state});
            out << static_cast<int>(f.is) << ' ' << text(l) << ' ' << hexed(f.sentence);
        } else out << "?";
        std::cout << out.str() << '\n' << std::flush;
    }
}
