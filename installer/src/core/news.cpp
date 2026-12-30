#include "news.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "zip.hpp"

const char* const kViseNews = "https://api.github.com/repos/letilav0/VISE/releases?per_page=10"; // about 170 KB
const char* const kAceNews = "https://api.github.com/repos/sixsden/ace/releases?per_page=10";

namespace {
constexpr double kMB = 1 << 20;

struct Found {
    std::string version, day, sha;
    std::uint64_t size = 0; // 0: its file can't be used
};

std::string first_number(std::string_view v) { return std::string(v.substr(0, v.find('.'))); }

std::string day_of(const std::string& t) // "2026-12-30T01:16:47Z" -> "30 December 2026"
{
    static const char* const months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    if (t.size() < 11 || t[4] != '-' || t[7] != '-' || t[10] != 'T')
        return {};
    for (const int i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (t[static_cast<std::size_t>(i)] < '0' || t[static_cast<std::size_t>(i)] > '9')
            return {};
    const int month = std::stoi(t.substr(5, 2)), day = std::stoi(t.substr(8, 2));
    return month < 1 || month > 12 || day < 1 || day > 31 ? std::string() : std::to_string(day) + " " + months[month - 1] + " " + t.substr(0, 4);
}

std::vector<Found> releases(const std::string& answer, const std::string& before, const std::string& after, double least)
{
    std::vector<Found> out;
    Json all;
    if (!Json::parse(answer, all) || !all.is(Json::array))
        return out;
    for (const Json& r : all.items()) {
        const auto no = [&](const char* key) { return r[key].is(Json::boolean) && !r[key].yes(); };
        const std::string& tag = r["tag_name"].str();
        Found f;
        if (!no("draft") || !no("prerelease") || !tag.starts_with('v') || !right_version(f.version = tag.substr(1)))
            continue;
        f.day = day_of(r["published_at"].str());
        int files = 0;
        for (const Json& a : r["assets"].items()) {
            if (a["name"].str() != before + f.version + after || ++files > 1)
                continue;
            const double size = a["size"].num();
            const std::string& digest = a["digest"].str();
            if (a["state"].str() != "uploaded" || size != std::floor(size) || size < least || size > 64 * kMB || !digest.starts_with("sha256:") || !is_sha256(digest.substr(7)))
                continue;
            f.size = static_cast<std::uint64_t>(size);
            f.sha = digest.substr(7);
        }
        if (files > 1)
            f.size = 0;
        out.push_back(std::move(f));
    }
    std::ranges::sort(out, [](const Found& a, const Found& b) { return compare_versions(a.version, b.version) > 0; });
    return out;
}

bool is_plugin(const Bytes& b) // a DLL for 64-bit Windows
{
    const auto at = [&](std::size_t i, int n) { std::uint32_t v = 0; while (n--) v = v << 8 | b[i + static_cast<std::size_t>(n)]; return v; };
    if (b.size() < 0x200 || at(0, 2) != 0x5A4D)
        return false;
    const std::size_t pe = at(0x3C, 4);
    return pe <= b.size() - 0x40 && at(pe, 4) == 0x4550 && at(pe + 4, 2) == 0x8664 && (at(pe + 22, 2) & 0x2002) == 0x2002 && at(pe + 24, 2) == 0x20B;
}
}

std::string ace_address(const AceRelease& r) { return "https://github.com/sixsden/ace/releases/download/v" + r.version + "/Ace-" + r.version + ".zip"; }

bool right_version(std::string_view v)
{
    int parts = 0;
    for (;; ++parts) {
        const std::size_t n = std::min(v.find('.'), v.size());
        if (!n || n > 5 || (n > 1 && v[0] == '0') || v.substr(0, n).find_first_not_of("0123456789") != v.npos)
            return false;
        if (n == v.size())
            break;
        v.remove_prefix(n + 1);
    }
    return parts >= 1 && parts <= 3;
}

void read_vise_news(const std::string& answer, News& news)
{
    for (const Found& f : releases(answer, "VISE-Runner-Bundle-", "-windows-x64.zip", kMB))
        if (f.size && first_number(f.version) == "1") {
            news.vise = ViseVersion{f.version, f.size, f.sha, false, true};
            return;
        }
}

void read_ace_news(const std::string& answer, const std::string& mine, News& news)
{
    for (const Found& f : releases(answer, "Ace-", ".zip", kMB / 2)) {
        if (news.ace_page.empty())
            news.ace_page = f.version;
        if (f.size && first_number(f.version) == first_number(mine)) {
            news.ace = AceRelease{f.version, f.day, f.size, f.sha};
            return;
        }
    }
}

const std::vector<AceKind>& ace_kinds()
{
    static const std::vector<AceKind> all = {{"ace-LICENSE.txt", 1000, 1 << 20}, {"ace-NOTICE.txt", 100, 1 << 20}, {"ace-hash.bin", 1000, 64 << 20}, {"ace-items.bin", 1000, 64 << 20}, {"ace-patterns.bin", 1000, 64 << 20}, {"ace.asi", 10000, 32 << 20}, {"ace.ini", 1, 1 << 16}};
    return all;
}

AceBuild open_ace(const Bytes& zip, const AceRelease& r, const AceBuild& mine)
{
    const auto bad = [&](const std::string& why) { throw Fail("The file of Ace " + r.version + " is not right: " + why + ". It was thrown away, and nothing was changed."); };
    std::vector<ZipFile> files;
    try {
        files = unzip(zip);
    } catch (const Fail&) {
        bad("it is damaged or was made to do harm");
    }
    if (files.size() != ace_kinds().size())
        bad("it has " + std::to_string(files.size()) + " files, and Ace has " + std::to_string(ace_kinds().size()));
    AceBuild b;
    b.version = r.version;
    b.label = r.label;
    b.preview = false;
    b.known = mine.known;
    for (const AceFile& f : mine.files)
        b.known[f.sha] = narrow(f.name);
    for (const AceKind& k : ace_kinds()) {
        const auto f = std::ranges::find(files, std::string(k.name), &ZipFile::name);
        if (f == files.end())
            bad(std::string(k.name) + " is missing");
        if (f->data->size() < k.least || f->data->size() > k.most)
            bad(std::string(k.name) + " has a size that makes no sense");
        if (std::string_view(k.name) == "ace.asi" && !is_plugin(*f->data))
            bad("ace.asi is not a plugin for 64-bit Windows");
        b.files.push_back({wide(k.name), f->data, sha256(*f->data)});
    }
    return b;
}
