// Answers questions of diff_test.py on stdin, one per line, so both programs can be compared. Texts travel as hex.
#include "ace/hash/hash.hpp"
#include <cstdio>
#include <iostream>
#include <sstream>

using namespace ace::hash;
namespace {
std::string h8(std::uint32_t v) { char b[12]; std::snprintf(b, sizeof b, "%08x", v); return b; }
std::uint32_t num(const std::string& s) { return static_cast<std::uint32_t>(std::stoul(s, nullptr, 16)); }
std::string bytes(const std::string& s) { std::string o; if (s != "-") for (std::size_t i = 0; i + 1 < s.size(); i += 2) o += static_cast<char>(std::stoi(s.substr(i, 2), nullptr, 16)); return o; }
KitList kits(const std::string& s) { KitList l; std::istringstream in(s); std::string t; while (std::getline(in, t, ',')) if (t.size() == 17) l.push_back({num(t.substr(0, 8)), num(t.substr(9))}); return l; }
std::string show(const KitList& l) { std::string o; for (Kit k : l) o += h8(k.id) + "." + h8(k.state) + ","; return o + ";"; }
std::string slot_text(std::uint32_t s) { return s ? h8(s) : "-"; }
std::vector<std::string> split(const std::string& s, char c) { std::vector<std::string> v; std::istringstream in(s); std::string t; while (std::getline(in, t, c)) v.push_back(t); return v; }

std::string line(const Check& c)
{
    if (c.verdict == Verdict::BadRequest) return "bad_request";
    if (c.verdict == Verdict::Bad) return "bad";
    std::string o = std::to_string(static_cast<int>(c.verdict)) + "|" + h8(c.hash) + "|" + std::to_string(static_cast<int>(c.how)) + "|" + std::string(c.name) + "|";
    o += std::to_string(static_cast<int>(c.known.what)) + "|" + std::to_string(c.known.parts) + "|" + std::to_string(c.known.body) + "|";
    o += std::string(c.drawing_data ? "1" : "0") + (c.worn ? "1" : "0") + (c.version_code ? "1" : "0") + "|";
    for (auto s : c.versions) o += h8(s) + ",";
    o += "|" + (c.where.found ? h8(c.where.category) + "/" + std::string(c.where.label) + "/" + std::to_string(static_cast<int>(c.where.part)) + "/" + slot_text(c.where.slot) : "-");
    return o + "|" + slot_text(c.line_state) + "|" + slot_text(c.slot);
}
std::uint32_t crc(const std::string& s)
{
    std::uint32_t c = ~0u;
    for (char x : s) { c ^= static_cast<std::uint8_t>(x); for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); }
    return ~c;
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    static Table t;
    if (argc < 2 || t.open(argv[1]) != FileError::None) { std::puts("no table"); return 1; }
    std::ios::sync_with_stdio(false);
    std::string l, out;
    while (std::getline(std::cin, l)) {
        while (!l.empty() && l.back() == '\r') l.pop_back();
        const auto a = split(l, ' ');
        if (a.empty()) continue;
        const Who w = a.size() > 1 && a[1] == "jason" ? Who::Jason : Who::Lucia;
        out.clear();
        if (a[0] == "C") { // check
            const Check c = t.check(w, static_cast<Part>(std::stoi(a[2])), bytes(a[4]), num(a[3]));
            out = line(c) + "|" + (c.child ? "child " : c.bare ? "bare " : "") + std::to_string(static_cast<int>(c.go_part)) + "/" + slot_text(c.go_slot);
        } else if (a[0] == "A") { // one piece: check for every part of both (a CRC each) and the single functions
            const std::uint32_t k = num(a[1]), slot = num(a[2]);
            for (const Who who : {Who::Lucia, Who::Jason}) {
                for (int p = 0; p < 9; ++p) out += h8(crc(line(t.check(who, static_cast<Part>(p), "0x" + a[1], slot)))) + " ";
                int fits = 0;
                for (int p = 0; p < 8; ++p) fits |= t.fits(who, k, static_cast<Part>(p)) << p;
                out += std::to_string(fits) + "/" + std::to_string(static_cast<int>(t.group(who, k))) + "/" + (t.is_head(who, k) ? "h" : "") + (t.is_own(who, k) ? "o" : "") + " ";
            }
            out += std::string(t.is_version(k) ? "v" : "-") + (t.is_child(k) ? "c" : "-") + (t.is_bare(Who::Lucia, k) ? "b" : "-") + (t.is_bare(Who::Jason, k) ? "b" : "-");
        } else if (a[0] == "P") { // parse and from_line
            const Parsed p = parse(bytes(a[1])), q = t.parse_line(bytes(a[1]));
            out = (p.hash ? h8(p.hash) + std::to_string(static_cast<int>(p.how)) : "-") + " " + (q.hash ? h8(q.hash) + "/" + slot_text(q.state) : "-");
        } else if (a[0] == "E" || a[0] == "L") {
            std::vector<Wanted> want; std::vector<std::string> texts; texts.reserve(64);
            for (auto& e : split(a.size() > 2 ? a[2] : "", ';')) {
                const auto f = split(e, ',');
                texts.push_back(bytes(f[1]));
                want.push_back({static_cast<Part>(std::stoi(f[0])), texts.back(), f[2] == "-" ? std::optional<std::uint32_t>{} : num(f[2]), f[3] == "-" ? std::optional<std::uint32_t>{} : num(f[3]), f[4] == "1"});
            }
            const Picked p = entries(t, w, want);
            out = "e" + std::to_string(static_cast<int>(p.error)) + " ";
            if (p.error != Error::None) out += h8(p.hash) + " " + std::to_string(static_cast<int>(p.what));
            for (auto& e : p.list) out += std::to_string(static_cast<int>(e.part)) + "," + h8(e.kit) + "," + slot_text(e.slot) + "," + slot_text(e.state) + "," + (e.anyway ? "1" : "0") + ";";
            if (p.error == Error::None && check_entries(t, w, p.list) != Error::None) out += " NOT THE SAME TWICE";
            if (a[0] == "L" && p.error == Error::None) { // look list, worn list, earlier hashes, bare, look kits for hashes_out, parts
                std::vector<Remembered> earlier;
                for (auto& e : split(a[5], ';')) { const auto f = split(e, ','); if (f.size() == 3) earlier.push_back({num(f[0]), static_cast<Part>(std::stoi(f[1])), f[2] == "-" ? 0 : num(f[2])}); }
                const KitList look = kits(a[3]), on = kits(a[4]), mine = kits(a[7]);
                KitList r, o, x, y;
                const bool bare = a[6] == "1";
                if (!record(t, w, look, p.list, earlier, r) || !worn(t, w, on, p.list, earlier, bare, o)) return 2;
                const int parts = std::stoi(a[8]);
                if (!hashes_out(t, look, earlier, mine, parts, a[9] == "1", false, x) || !hashes_out(t, on, earlier, mine, parts, a[9] == "1", true, y)) return 2;
                out += " " + show(r) + " " + show(o) + " " + (face_ok(t, w, r) ? "f" : "-") + " " + show(x) + " " + show(y);
                // Ace's way back: everything that was just put on goes, and both lists are as before
                std::vector<Remembered> now = earlier, off;
                for (auto& e : p.list) { if (!remember(now, e, bare) || !remember(off, e, bare)) return 2; }
                if (!record(t, w, look, p.list, now, r) || !worn(t, w, on, p.list, now, bare, o)) return 2;
                if (!take_out(t, w, r, &look, off, now, false, x) || !take_out(t, w, o, &on, off, now, true, y)) return 2;
                out += std::string(" ") + (x == look ? "same" : "LOOK:" + show(r) + show(x)) + " " + (y == on ? "same" : "WORN:" + show(o) + show(y));
            }
        } else if (a[0] == "T") { // the texts the page shows
            for (int p = 0; p < 9; ++p) out += std::string(t.part_name(static_cast<Part>(p))) + "|";
            for (int p = 1; p < 18; ++p) out += std::string(t.what_name(static_cast<What>(p))) + "|";
            for (std::uint32_t i = 0; i < t.slot_count(); ++i) out += h8(t.slot(i).id) + "=" + std::string(t.slot(i).name) + "|";
            for (std::uint32_t i = 0; i < t.piercing_count(); ++i) out += h8(t.piercing(i).state) + "=" + std::string(t.piercing(i).name) + "|";
        } else if (a[0] == "S") {
            out = std::to_string(t.size());
        }
        out += '\n';
        std::fwrite(out.data(), 1, out.size(), stdout);
    }
    return 0;
}
