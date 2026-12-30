#include "ace/live/copies.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>

namespace ace::live {
using namespace ace::swap;
namespace {
std::string hex(uint32_t v) { char b[12]; std::snprintf(b, sizeof b, "%08x", v); return b; }
std::string list(const KitList& l) { std::string s; for (Kit k : l) s += " " + hex(k.id) + ":" + hex(k.state); return s; }
uint32_t sum(const std::string& s) { uint32_t h = 2166136261u; for (unsigned char c : s) h = (h ^ c) * 16777619u; return h; }

std::string text_of(const LookCopy& c)
{
    const State& s = c.state;
    std::string t = std::string("ace-look 1 ") + (s.who == Who::Lucia ? "lucia" : "jason") + "\nactive " + hex(s.active) + " " + hex(s.last) + "\nplaces";
    for (uint32_t p : s.places) t += " " + hex(p);
    t += "\nrows";
    for (uint32_t r : s.hair_rows) t += " " + hex(r);
    for (auto& r : s.records) t += "\nrecord " + hex(r.slot) + (r.readable ? " 1" : " 0") + list(r.kits);
    return t + "\nbody" + list(c.body) + "\n";
}
bool number(const std::string& w, uint32_t& v)
{
    if (w.size() != 8 || w.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
    v = static_cast<uint32_t>(std::stoul(w, nullptr, 16));
    return true;
}
bool numbers(std::istringstream& in, std::vector<uint32_t>& out)
{
    for (std::string w; in >> w;) { uint32_t v; if (!number(w, v)) return false; out.push_back(v); }
    return true;
}
bool kits_from(std::istringstream& in, KitList& out)
{
    for (std::string w; in >> w;) {
        Kit k;
        if (w.size() != 17 || w[8] != ':' || !number(w.substr(0, 8), k.id) || !number(w.substr(9), k.state)) return false;
        out.push_back(k);
    }
    return true;
}
} // namespace

bool save_look(const std::filesystem::path& file, const LookCopy& look)
{
    try {
        const std::string t = text_of(look);
        std::filesystem::path beside = file;
        beside += ".new";
        {
            std::ofstream out(beside, std::ios::binary | std::ios::trunc);
            out << t << "end " << hex(sum(t)) << "\n";
            out.flush();
            if (!out) return false;
        }
        const auto back = load_look(beside);
        if (!back || text_of(*back) != t) return false;
        std::filesystem::rename(beside, file); // replaces an old one in one go
        return true;
    } catch (...) { return false; }
}

std::optional<LookCopy> load_look(const std::filesystem::path& file)
{
    try {
        std::ifstream in(file, std::ios::binary);
        if (!in) return std::nullopt;
        std::string all((std::istreambuf_iterator<char>(in)), {});
        const auto end = all.rfind("end ");
        if (end == std::string::npos || all.substr(end) != "end " + hex(sum(all.substr(0, end))) + "\n") return std::nullopt;
        LookCopy c;
        std::istringstream lines(all.substr(0, end));
        std::string line;
        bool first = true, places = false, active = false, body = false;
        while (std::getline(lines, line)) {
            std::istringstream words(line);
            std::string what;
            words >> what;
            if (first) {
                std::string version, who;
                words >> version >> who;
                if (what != "ace-look" || version != "1" || (who != "lucia" && who != "jason")) return std::nullopt;
                c.state.who = who == "lucia" ? Who::Lucia : Who::Jason;
                first = false;
            } else if (what == "active" || what == "places" || what == "rows") {
                std::vector<uint32_t> v;
                if (!numbers(words, v)) return std::nullopt;
                if (what == "rows") c.state.hair_rows = v;
                else if (what == "active") { if (v.size() != 2) return std::nullopt; c.state.active = v[0]; c.state.last = v[1]; active = true; }
                else { if (v.size() != c.state.places.size()) return std::nullopt; std::copy(v.begin(), v.end(), c.state.places.begin()); places = true; }
            } else if (what == "record") {
                std::string slot, readable;
                words >> slot >> readable;
                Record r;
                if (!number(slot, r.slot) || (readable != "0" && readable != "1") || !kits_from(words, r.kits)) return std::nullopt;
                r.readable = readable == "1";
                c.state.records.push_back(std::move(r));
            } else if (what == "body") {
                if (!kits_from(words, c.body)) return std::nullopt;
                body = true;
            } else return std::nullopt;
        }
        if (!places || !active || !body || c.state.records.empty()) return std::nullopt;
        return c;
    } catch (...) { return std::nullopt; }
}

} // namespace ace::live
