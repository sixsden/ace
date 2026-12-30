#include "store.hpp"
#include <charconv>
#include <sstream>

namespace ace::index {
namespace {
constexpr const char* kNames[]{"models.txt", "pieces.txt", "wardrobes.txt", "progress.txt"};
void put(std::string& s, uint64_t v) { char b[20]; const auto r = std::to_chars(b, b + sizeof b, v, 16); s.append(b, r.ptr); }
void put(std::string& s, const std::vector<Tag>& tags) // key:value,value;key:value  or -
{
    if (tags.empty()) { s += '-'; return; }
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (i) s += ';';
        put(s, tags[i].key);
        for (std::size_t k = 0; k < tags[i].values.size(); ++k) { s += k ? ',' : ':'; put(s, tags[i].values[k]); }
    }
}
template <std::size_t N> void put(std::string& s, const std::vector<Row<N>>& rows)
{
    if (rows.empty()) { s += '-'; return; }
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i) s += ';';
        put(s, rows[i].key);
        for (std::size_t k = 0; k < N; ++k) { s += k ? ',' : ':'; put(s, rows[i].data[k]); }
    }
}
uint32_t number(std::string_view w) { uint32_t v = 0; std::from_chars(w.data(), w.data() + w.size(), v, 16); return v; }
} // namespace

std::string to_text(uint8_t catalogue, const Piece& p)
{
    std::string s = "P ";
    s.reserve(256 + 256 * p.versions.size());
    const auto word = [&](uint64_t v) { put(s, v); s += ' '; };
    word(catalogue); word(p.id); word(p.link); word(p.category); word(p.palette);
    for (const uint8_t b : p.bytes) word(b);
    word(p.number);
    put(s, p.tags); s += ' ';
    put(s, p.second); s += ' ';
    put(s, p.versions.size());
    for (auto& v : p.versions) {
        s += ' ';
        word(v.id); word(v.color);
        for (const uint64_t f : v.files) word(f);
        word(v.layer);
        if (v.extras.empty()) s += '-';
        for (std::size_t i = 0; i < v.extras.size(); ++i) { if (i) s += ';'; put(s, v.extras[i].key); for (std::size_t k = 0; k < 3; ++k) { s += k ? ',' : ':'; put(s, v.extras[i].object[k]); } }
        s += ' ';
        if (v.links.empty()) s += '-';
        for (std::size_t i = 0; i < v.links.size(); ++i) { if (i) s += ','; put(s, v.links[i]); }
        s += ' ';
        put(s, v.masks); s += ' ';
        put(s, v.own); s += ' ';
        put(s, v.more); s += ' ';
        put(s, v.tags);
    }
    return s;
}
std::string to_text(const Outfit& o)
{
    std::string s;
    put(s, o.id);
    for (auto& p : o.pieces) { s += ' '; put(s, p.piece); if (p.state != 0x44e21c90) { s += '/'; put(s, p.state); } }
    return s;
}

std::filesystem::path Store::path(File f) const { return folder_ / kNames[f]; }

bool Store::note(char kind, uint32_t id)
{
    const auto bit = static_cast<uint8_t>(kind == 'K' ? 1 : kind == 'N' ? 2 : kind == 'C' ? 4 : 8);
    uint8_t& had = outside[id];
    if (had & bit) return false;
    had |= bit;
    return true;
}
void Store::close_gaps() // what came later with another wardrobe is no gap any more
{
    for (auto& [_, want] : gaps) std::erase_if(want, [&](uint32_t p) { return pieces.contains(key(0, p)); });
    std::erase_if(gaps, [](auto& g) { return g.second.empty(); });
}
std::size_t Store::missing() const
{
    std::set<uint32_t> all;
    for (auto& [_, want] : gaps) for (const uint32_t p : want) if (!pieces.contains(key(0, p))) all.insert(p);
    return all.size();
}

Store::Store(std::filesystem::path folder, std::string build) : folder_(std::move(folder))
{
    std::error_code e;
    std::filesystem::create_directories(folder_, e);
    const auto whole_lines = [&](File f, auto&& use) {
        std::ifstream in(path(f), std::ios::binary);
        for (std::string line; std::getline(in, line);) if (!in.eof() && line.size() > 2 && line.ends_with(" .")) use(std::string_view(line).substr(0, line.size() - 2));
    };
    const auto word = [](std::string_view s, int i) { // words are cut by one space
        for (; i > 0; --i) { const auto at = s.find(' '); if (at == std::string_view::npos) return std::string_view{}; s.remove_prefix(at + 1); }
        return s.substr(0, s.find(' '));
    };
    const auto rest = [](std::string_view s, int i) {
        for (; i > 0; --i) { const auto at = s.find(' '); if (at == std::string_view::npos) return std::string{}; s.remove_prefix(at + 1); }
        return std::string(s);
    };
    pieces.reserve(150'000);
    std::map<uint32_t, bool> open;
    whole_lines(Progress, [&](std::string_view s) {
        const auto what = word(s, 0);
        const uint32_t id = number(word(s, 1));
        if (what == "begin") { foreign_ |= word(s, 1) != build; for (auto& [w, _] : open) { lost.insert(w); ++crashes[w]; } open.clear(); }
        else if (what == "ask") { open[id] = true; lost.erase(id); }
        else if (what == "done") { open.erase(id); failed.erase(id); crashes.erase(id); }
        else if (what == "fail") { open.erase(id); failed[id] = rest(s, 2); }
        else if (what == "held") { open.erase(id); held[id] = rest(s, 2); }
        else if (what == "again") { lost.clear(); failed.clear(); complete = false; }
        else if (what == "drop") open.erase(id);
        else if (what == "end") open.clear();
        else if (what == "quick") quick = std::string(word(s, 1));
        else if (what == "complete") complete = true;
    });
    for (auto& [w, _] : open) { lost.insert(w); ++crashes[w]; }
    for (auto& [w, n] : crashes) if (n > 1) lost.insert(w);
    whole_lines(Pieces, [&](std::string_view s) {
        if (word(s, 0) == "P") pieces.insert(key(static_cast<uint8_t>(number(word(s, 1))), number(word(s, 2))));
        else if (word(s, 0) == "K" || word(s, 0) == "N") note(s[0], number(word(s, 1)));
    });
    // Finished is what has its end and every piece it names: each file can have lost its last lines on its own
    std::map<uint32_t, std::set<uint32_t>> wanting;
    whole_lines(Wardrobes, [&](std::string_view s) {
        const auto what = word(s, 0);
        const uint32_t id = number(word(s, 1));
        if (what == "E") { finished.insert(id); ++times[id]; }
        else if (what == "C") { std::istringstream in(rest(s, 2)); for (std::string w; in >> w;) note('C', number(w)); }
        else if (what == "X") { const uint32_t p = number(word(s, 2)); note('X', p); gaps[id].insert(p); if (const auto at = wanting.find(id); at != wanting.end()) at->second.erase(p); }
        else if (what == "W") {
            auto& want = wanting[id];
            want.clear();
            gaps.erase(id);
            std::istringstream in(rest(s, 3));
            for (std::string w; in >> w;) if (const uint32_t p = number(w); !pieces.contains(key(0, p))) want.insert(p);
        }
    });
    for (auto& [w, want] : wanting) if (!want.empty()) finished.erase(w);
    for (const uint32_t w : finished) { lost.erase(w); failed.erase(w); crashes.erase(w); }
    close_gaps();
    for (const File f : {Pieces, Wardrobes, Progress}) {
        bool cut = false; // a line the crash cut off: end it, or the next one would hang on it
        if (std::ifstream in(path(f), std::ios::binary | std::ios::ate); in && in.tellg() > 0) { in.seekg(-1, std::ios::end); cut = in.get() != '\n'; }
        out_[f].open(path(f), std::ios::binary | std::ios::app);
        if (cut) out_[f] << '\n' << std::flush;
        ok_ = ok_ && out_[f].good();
    }
    if (!foreign_) add(Progress, "begin " + build + " .\n");
}

bool Store::add(File f, const std::string& lines)
{
    if (!ok_) return false;
    out_[f] << lines << std::flush; // handed to Windows at once: it stays when the game crashes
    return ok_ = out_[f].good();
}
bool Store::fresh()
{
    if (!ok_) return false;
    out_[Models].close();
    out_[Models].clear();
    out_[Models].open(folder_ / "models.new", std::ios::binary | std::ios::trunc);
    return ok_ = out_[Models].good();
}
bool Store::complete_models()
{
    if (!add(Models, "Z .\n")) return false;
    out_[Models].close();
    std::error_code e;
    std::filesystem::rename(folder_ / "models.new", path(Models), e);
    return ok_ = !e;
}
} // namespace ace::index
