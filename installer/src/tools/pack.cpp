// Build tool: packs a folder of files into one resource.
//   pack ace  <dist folder> <label> <preview 0|1> <known-builds.txt> <out>
//   pack page <out> <name=file> ...
#include <algorithm>
#include <cstdio>
#include <fstream>

#include "../core/payload.hpp"
#include "../version.h"

static void save(const std::wstring& path, const Bytes& b)
{
    std::ofstream(path.c_str(), std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

int wmain(int n, wchar_t** a)
try {
    if (n == 7 && std::wstring_view(a[1]) == L"ace") {
        std::vector<std::pair<std::string, Bytes>> files;
        const std::wstring dist = clean_path(a[2]);
        for (const AceKind& need : ace_kinds())
            if (!disk::is_file(dist / wide(need.name)))
                throw Fail(std::string("The dist folder has no ") + need.name);
        for (const disk::Entry& e : disk::list(dist)) {
            if (e.folder || std::ranges::none_of(ace_kinds(), [&](const AceKind& k) { return narrow(e.name) == k.name; }))
                throw Fail("This does not belong into a dist folder: " + narrow(e.name));
            files.emplace_back(narrow(e.name), disk::read(dist / e.name));
        }
        Json known = Json::make();
        for (const std::string& l : split_lines(disk::read_text(clean_path(a[5]))))
            if (l.size() > 66 && is_sha256(l.substr(0, 64)))
                known.set(l.substr(0, 64), trim(l.substr(65)));
        Json info = Json::make();
        info.set("version", ACE_VERSION).set("label", narrow(a[3])).set("preview", std::wstring_view(a[4]) == L"1").set("known", known);
        const Bytes b = pack(info, files);
        unpack(b.data(), b.size());
        save(a[6], b);
        std::printf("Ace: %zu files, %zu KB packed\n", files.size(), b.size() / 1024);
        return 0;
    }
    if (n > 3 && std::wstring_view(a[1]) == L"page") {
        std::vector<std::pair<std::string, Bytes>> files;
        for (int i = 3; i < n; ++i) {
            const std::wstring_view s = a[i];
            const std::size_t cut = s.find(L'=');
            files.emplace_back(narrow(s.substr(0, cut)), disk::read(clean_path(s.substr(cut + 1))));
        }
        const Bytes b = pack(Json::make(), files);
        unpack(b.data(), b.size());
        save(a[2], b);
        std::printf("Page: %zu files, %zu KB packed\n", files.size(), b.size() / 1024);
        return 0;
    }
    std::puts("see pack.cpp");
    return 2;
} catch (const Fail& f) {
    std::printf("%s %s\n", f.what(), f.next.c_str());
    return 1;
}
