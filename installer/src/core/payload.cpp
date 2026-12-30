#include "payload.hpp"

#include <compressapi.h>
#include <cstring>

Data Payload::file(std::string_view name) const
{
    for (const auto& [n, d] : files)
        if (n == name)
            return d;
    return nullptr;
}

Bytes pack(const Json& info, const std::vector<std::pair<std::string, Bytes>>& files)
{
    Json j = info, l = Json::list();
    Bytes all;
    for (const auto& [name, data] : files) {
        l.add(Json::make().set("name", name).set("size", data.size()).set("sha256", sha256(data)));
        all.insert(all.end(), data.begin(), data.end());
    }
    j.set("files", l);
    const std::string head = j.dump();
    COMPRESSOR_HANDLE c = nullptr;
    if (!CreateCompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &c))
        throw Fail("Packing does not work on this Windows.");
    DWORD block = 1u << 26;
    SetCompressorInformation(c, COMPRESS_INFORMATION_CLASS_BLOCK_SIZE, &block, sizeof block);
    SIZE_T n = 0;
    Compress(c, all.data(), all.size(), nullptr, 0, &n);
    Bytes packed(n);
    const BOOL ok = Compress(c, all.data(), all.size(), packed.data(), packed.size(), &n);
    CloseCompressor(c);
    if (!ok)
        throw Fail("Packing did not work.");
    packed.resize(n);
    Bytes out(12 + head.size());
    const std::uint32_t h = static_cast<std::uint32_t>(head.size());
    const std::uint64_t size = all.size();
    std::memcpy(out.data(), &h, 4);
    std::memcpy(out.data() + 4, &size, 8);
    std::memcpy(out.data() + 12, head.data(), head.size());
    out.insert(out.end(), packed.begin(), packed.end());
    return out;
}

Payload unpack(const void* data, std::size_t size)
{
    const auto bad = [] { throw Fail("This installer is damaged.", "Get the file again."); };
    const auto* p = static_cast<const std::uint8_t*>(data);
    std::uint32_t head = 0;
    std::uint64_t whole = 0;
    if (size < 12)
        bad();
    std::memcpy(&head, p, 4);
    std::memcpy(&whole, p + 4, 8);
    if (head > size - 12 || whole > (1ull << 30))
        bad();
    Payload out;
    if (!Json::parse({reinterpret_cast<const char*>(p + 12), head}, out.info))
        bad();
    Bytes all(static_cast<std::size_t>(whole));
    DECOMPRESSOR_HANDLE d = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &d))
        throw Fail("This Windows can't unpack the installer.", "Windows 10 or newer is needed.");
    SIZE_T n = 0;
    const BOOL ok = Decompress(d, p + 12 + head, size - 12 - head, all.data(), all.size(), &n);
    CloseDecompressor(d);
    if (!ok || n != all.size())
        bad();
    std::size_t at = 0;
    for (const Json& f : out.info["files"].items()) {
        const auto s = static_cast<std::size_t>(f["size"].num());
        if (s > all.size() - at)
            bad();
        auto b = std::make_shared<const Bytes>(all.begin() + static_cast<std::ptrdiff_t>(at), all.begin() + static_cast<std::ptrdiff_t>(at + s));
        if (sha256(*b) != f["sha256"].str())
            bad();
        out.files.emplace_back(f["name"].str(), std::move(b));
        at += s;
    }
    return out;
}

AceBuild ace_build(const Payload& p)
{
    AceBuild b;
    b.version = p.info["version"].str();
    b.label = p.info["label"].str();
    b.preview = p.info["preview"].yes(true);
    for (const auto& [name, data] : p.files)
        b.files.push_back({wide(name), data, sha256(*data)});
    for (const Json::Member& m : p.info["known"].members())
        b.known[m.first] = m.second.str();
    return b;
}
