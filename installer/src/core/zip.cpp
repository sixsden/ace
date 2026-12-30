#include "zip.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <set>

namespace {
constexpr const char* kBad = "This ZIP is damaged or was made to do harm";
constexpr const char* kNext = "Delete it and download it again from the official page.";

struct Bits {
    const std::uint8_t* p;
    const std::uint8_t* end;
    std::uint64_t hold = 0;
    int n = 0;
    bool bad = false;
    void fill()
    {
        while (n <= 56 && p < end) {
            hold |= static_cast<std::uint64_t>(*p++) << n;
            n += 8;
        }
    }
    std::uint32_t take(int k)
    {
        if (n < k)
            fill();
        if (n < k) {
            bad = true;
            return 0;
        }
        const auto v = static_cast<std::uint32_t>(hold & ((1ull << k) - 1));
        hold >>= k;
        n -= k;
        return v;
    }
};

struct Code { // canonical Huffman code
    std::array<std::uint16_t, 16> count{};
    std::array<std::uint16_t, 288> symbol{};
    std::array<std::uint16_t, 1024> quick{}; // length << 12 is too small for 288 symbols: length in the top 4 bits, symbol in the lower 12
    bool make(const std::uint8_t* length, int n)
    {
        count.fill(0);
        quick.fill(0);
        for (int i = 0; i < n; ++i)
            count[length[i]]++;
        count[0] = 0;
        int left = 1;
        for (int l = 1; l < 16; ++l) {
            left = (left << 1) - count[static_cast<std::size_t>(l)];
            if (left < 0)
                return false;
        }
        std::array<std::uint16_t, 16> at{}, code{};
        std::uint32_t c = 0;
        for (std::size_t l = 1; l < 16; ++l) {
            at[l] = static_cast<std::uint16_t>(at[l - 1] + count[l - 1]);
            c = (c + count[l - 1]) << 1;
            code[l] = static_cast<std::uint16_t>(c);
        }
        for (int i = 0; i < n; ++i) {
            const std::size_t l = length[i];
            if (!l)
                continue;
            symbol[at[l]++] = static_cast<std::uint16_t>(i);
            const std::uint32_t v = code[l]++;
            if (l <= 10) {
                std::uint32_t r = 0;
                for (std::size_t b = 0; b < l; ++b)
                    r |= (v >> b & 1) << (l - 1 - b);
                for (; r < 1024; r += 1u << l)
                    quick[r] = static_cast<std::uint16_t>(l << 12 | static_cast<std::size_t>(i));
            }
        }
        return true;
    }
    int read(Bits& b) const
    {
        if (b.n < 15)
            b.fill();
        if (const std::uint16_t q = quick[b.hold & 1023]; q && (q >> 12) <= b.n) {
            b.hold >>= q >> 12;
            b.n -= q >> 12;
            return q & 0xFFF;
        }
        int code = 0, first = 0, index = 0;
        for (std::size_t l = 1; l < 16; ++l) {
            code |= static_cast<int>(b.take(1));
            const int c = count[l];
            if (b.bad)
                return -1;
            if (code - c < first)
                return symbol[static_cast<std::size_t>(index + code - first)];
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return -1;
    }
};

std::uint32_t crc32(const Bytes& b)
{
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = ~0u;
    for (const std::uint8_t x : b)
        c = table[(c ^ x) & 255] ^ (c >> 8);
    return ~c;
}
}

bool inflate(const std::uint8_t* in, std::size_t n, std::uint8_t* out, std::size_t size)
{
    static constexpr std::uint16_t len_base[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr std::uint8_t len_more[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr std::uint16_t dist_base[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr std::uint8_t dist_more[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    Bits b{in, in + n};
    std::size_t at = 0;
    Code lit, dist;
    for (bool last = false; !last;) {
        last = b.take(1) != 0;
        const std::uint32_t type = b.take(2);
        if (b.bad || type == 3)
            return false;
        if (type == 0) {
            b.take(b.n & 7);
            const std::uint32_t len = b.take(16), inv = b.take(16);
            if (b.bad || (len ^ 0xFFFF) != inv || len > size - at)
                return false;
            for (std::uint32_t i = 0; i < len; ++i)
                out[at++] = static_cast<std::uint8_t>(b.take(8));
            if (b.bad)
                return false;
            continue;
        }
        std::uint8_t l[320] = {};
        if (type == 1) {
            for (int i = 0; i < 288; ++i)
                l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            lit.make(l, 288);
            std::fill_n(l, 30, std::uint8_t{5});
            dist.make(l, 30);
        } else {
            static constexpr std::uint8_t order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const int nl = static_cast<int>(b.take(5)) + 257, nd = static_cast<int>(b.take(5)) + 1, nc = static_cast<int>(b.take(4)) + 4;
            if (b.bad || nl > 286 || nd > 30)
                return false;
            for (int i = 0; i < nc; ++i)
                l[order[i]] = static_cast<std::uint8_t>(b.take(3));
            if (!lit.make(l, 19))
                return false;
            std::uint8_t both[320] = {};
            for (int i = 0; i < nl + nd;) {
                const int s = lit.read(b);
                if (s < 0)
                    return false;
                if (s < 16) {
                    both[i++] = static_cast<std::uint8_t>(s);
                    continue;
                }
                std::uint8_t v = 0;
                int times;
                if (s == 16) {
                    if (!i)
                        return false;
                    v = both[i - 1];
                    times = 3 + static_cast<int>(b.take(2));
                } else
                    times = s == 17 ? 3 + static_cast<int>(b.take(3)) : 11 + static_cast<int>(b.take(7));
                if (b.bad || i + times > nl + nd)
                    return false;
                while (times--)
                    both[i++] = v;
            }
            if (!both[256] || !lit.make(both, nl) || !dist.make(both + nl, nd))
                return false;
        }
        for (;;) {
            const int s = lit.read(b);
            if (s < 0)
                return false;
            if (s < 256) {
                if (at >= size)
                    return false;
                out[at++] = static_cast<std::uint8_t>(s);
                continue;
            }
            if (s == 256)
                break;
            if (s > 285)
                return false;
            const std::size_t len = len_base[s - 257] + b.take(len_more[s - 257]);
            const int d = dist.read(b);
            if (d < 0 || d > 29)
                return false;
            const std::size_t back = dist_base[d] + b.take(dist_more[d]);
            if (b.bad || back > at || len > size - at)
                return false;
            for (std::size_t i = 0; i < len; ++i, ++at)
                out[at] = out[at - back];
        }
    }
    return at == size;
}

bool safe_name(std::string_view name)
{
    if (name.empty() || name.size() > 240 || name.front() == '/')
        return false;
    std::size_t at = 0;
    while (at <= name.size()) {
        const std::size_t end = std::min(name.find('/', at), name.size());
        const std::string_view part = name.substr(at, end - at);
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ')
            return false;
        for (const char c : part)
            if (static_cast<unsigned char>(c) < 32 || strchr("\\:*?\"<>|", c))
                return false;
        const std::string stem = lower(part.substr(0, part.find('.')));
        if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" || (stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && stem[3] >= '0' && stem[3] <= '9'))
            return false;
        at = end + 1;
        if (end == name.size())
            break;
    }
    return true;
}

std::vector<ZipFile> unzip(const Bytes& z)
{
    const auto bad = [](const std::string& why) { throw Fail(std::string(kBad) + " (" + why + ").", kNext); };
    const auto u16 = [&](std::size_t i) -> std::uint32_t { return z[i] | z[i + 1] << 8; };
    const auto u32 = [&](std::size_t i) -> std::uint64_t { return u16(i) | static_cast<std::uint64_t>(u16(i + 2)) << 16; };
    if (z.size() < 22)
        bad("too short");
    std::size_t end = z.size() - 22;
    const std::size_t stop = z.size() > 22 + 65535 ? z.size() - 22 - 65535 : 0;
    while (u32(end) != 0x06054b50) {
        if (end == stop)
            bad("no end");
        --end;
    }
    const std::size_t count = u16(end + 10), dir = u32(end + 16), dir_size = u32(end + 12);
    if (count == 0xFFFF || count > 20000 || dir + dir_size > end || u16(end + 4) || u16(end + 8) != count)
        bad("list of files");
    std::vector<ZipFile> out;
    std::set<std::string> seen;
    std::uint64_t total = 0;
    std::size_t at = dir;
    for (std::size_t i = 0; i < count; ++i) {
        if (at + 46 > end || u32(at) != 0x02014b50)
            bad("list of files");
        const std::uint32_t flags = u16(at + 8), method = u16(at + 10), nn = u16(at + 28), ne = u16(at + 30), nc = u16(at + 32), made_by = u16(at + 4) >> 8;
        const std::uint64_t crc = u32(at + 16), packed = u32(at + 20), size = u32(at + 24), attributes = u32(at + 38), local = u32(at + 42);
        if (at + 46 + nn > end)
            bad("list of files");
        std::string name(reinterpret_cast<const char*>(&z[at + 46]), nn);
        at += 46 + nn + ne + nc;
        const bool folder = name.ends_with('/');
        if (!safe_name(folder ? std::string_view(name).substr(0, name.size() - 1) : std::string_view(name)))
            bad("a file name that leads somewhere else");
        if (made_by == 3 && (attributes >> 16 & 0170000) == 0120000)
            bad("a link");
        if (folder)
            continue;
        if (!seen.insert(narrow(lower(wide(name)))).second)
            bad("the same name twice");
        if ((flags & 1) || (method != 0 && method != 8) || size == 0xFFFFFFFF || packed == 0xFFFFFFFF)
            bad("a kind of packing it should not have");
        total += size;
        if (size > (256u << 20) || total > (600u << 20) || (packed ? size / packed > 1100 : size > 0))
            bad("sizes that make no sense");
        if (local + 30 > z.size() || u32(local) != 0x04034b50)
            bad("a file is missing");
        const std::size_t data = local + 30 + u16(local + 26) + u16(local + 28);
        if (u16(local + 26) != nn || data > z.size() || packed > z.size() - data || std::memcmp(&z[local + 30], name.data(), nn) != 0)
            bad("a file is missing");
        Bytes b(static_cast<std::size_t>(size));
        if (method == 0) {
            if (packed != size)
                bad("sizes that make no sense");
            std::copy_n(z.begin() + static_cast<std::ptrdiff_t>(data), size, b.begin());
        } else if (!inflate(z.data() + data, static_cast<std::size_t>(packed), b.data(), b.size()))
            bad("a file can't be unpacked");
        if (crc32(b) != crc)
            bad("a wrong checksum");
        out.push_back({std::move(name), std::make_shared<const Bytes>(std::move(b))});
    }
    return out;
}
