#include "json.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>

namespace {
struct Reader {
    std::string_view s;
    std::size_t at = 0;
    int depth = 0;

    void blank()
    {
        while (at < s.size() && (s[at] == ' ' || s[at] == '\t' || s[at] == '\r' || s[at] == '\n'))
            ++at;
    }
    bool word(std::string_view w)
    {
        if (s.substr(at, w.size()) != w)
            return false;
        at += w.size();
        return true;
    }
    bool hex(std::uint32_t& v)
    {
        if (at + 4 > s.size())
            return false;
        v = 0;
        const auto r = std::from_chars(s.data() + at, s.data() + at + 4, v, 16);
        at += 4;
        return r.ptr == s.data() + at;
    }
    static void utf8(std::string& o, std::uint32_t c)
    {
        if (c < 0x80)
            o += static_cast<char>(c);
        else if (c < 0x800)
            (o += static_cast<char>(0xC0 | c >> 6)) += static_cast<char>(0x80 | (c & 63));
        else if (c < 0x10000)
            ((o += static_cast<char>(0xE0 | c >> 12)) += static_cast<char>(0x80 | (c >> 6 & 63))) += static_cast<char>(0x80 | (c & 63));
        else
            (((o += static_cast<char>(0xF0 | c >> 18)) += static_cast<char>(0x80 | (c >> 12 & 63))) += static_cast<char>(0x80 | (c >> 6 & 63))) += static_cast<char>(0x80 | (c & 63));
    }
    bool string(std::string& o)
    {
        if (at >= s.size() || s[at] != '"')
            return false;
        for (++at; at < s.size();) {
            const char c = s[at++];
            if (c == '"')
                return true;
            if (static_cast<unsigned char>(c) < 32)
                return false;
            if (c != '\\') {
                o += c;
                continue;
            }
            if (at >= s.size())
                return false;
            const char e = s[at++];
            std::uint32_t v = 0, w = 0;
            switch (e) {
            case '"': case '\\': case '/': o += e; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 'u':
                if (!hex(v))
                    return false;
                if (v >= 0xD800 && v < 0xDC00) {
                    if (!word("\\u") || !hex(w) || w < 0xDC00 || w > 0xDFFF)
                        return false;
                    v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00);
                } else if (v >= 0xDC00 && v < 0xE000)
                    return false;
                utf8(o, v);
                break;
            default: return false;
            }
        }
        return false;
    }
    bool value(Json& out)
    {
        blank();
        if (at >= s.size() || ++depth > 64)
            return false;
        bool ok = true;
        const char c = s[at];
        if (c == '{') {
            out = Json::make();
            ++at;
            blank();
            if (at < s.size() && s[at] == '}')
                ++at;
            else
                for (;;) {
                    std::string key;
                    Json v;
                    blank();
                    if (!string(key))
                        return false;
                    blank();
                    if (!word(":") || !value(v))
                        return false;
                    out.set(std::move(key), std::move(v));
                    blank();
                    if (word("}"))
                        break;
                    if (!word(","))
                        return false;
                }
        } else if (c == '[') {
            out = Json::list();
            ++at;
            blank();
            if (at < s.size() && s[at] == ']')
                ++at;
            else
                for (;;) {
                    Json v;
                    if (!value(v))
                        return false;
                    out.add(std::move(v));
                    blank();
                    if (word("]"))
                        break;
                    if (!word(","))
                        return false;
                }
        } else if (c == '"') {
            std::string t;
            ok = string(t);
            out = Json(std::move(t));
        } else if (word("true"))
            out = Json(true);
        else if (word("false"))
            out = Json(false);
        else if (word("null"))
            out = Json();
        else {
            double n = 0;
            const auto r = std::from_chars(s.data() + at, s.data() + s.size(), n);
            ok = r.ec == std::errc() && r.ptr != s.data() + at;
            at = static_cast<std::size_t>(r.ptr - s.data());
            out = Json(n);
        }
        --depth;
        return ok;
    }
};

void quote(std::string& o, const std::string& s)
{
    o += '"';
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\')
            (o += '\\') += c;
        else if (c == '\n')
            o += "\\n";
        else if (c == '\r')
            o += "\\r";
        else if (c == '\t')
            o += "\\t";
        else if (u < 32)
            ((o += "\\u00") += "0123456789abcdef"[u >> 4]) += "0123456789abcdef"[u & 15];
        else
            o += c;
    }
    o += '"';
}
}

bool Json::parse(std::string_view text, Json& out)
{
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    Reader r{text};
    if (!r.value(out)) {
        out = Json();
        return false;
    }
    r.blank();
    if (r.at != text.size()) {
        out = Json();
        return false;
    }
    return true;
}

void Json::write(std::string& out, int indent, int depth) const
{
    const auto line = [&](int d) {
        if (indent >= 0) {
            out += '\n';
            out.append(static_cast<std::size_t>(indent * d), ' ');
        }
    };
    switch (kind_) {
    case null: out += "null"; break;
    case boolean: out += b_ ? "true" : "false"; break;
    case number: {
        char b[40];
        const auto r = n_ == std::floor(n_) && std::fabs(n_) < 1e15 ? std::to_chars(b, b + sizeof b, static_cast<long long>(n_)) : std::to_chars(b, b + sizeof b, n_);
        out.append(b, r.ptr);
        break;
    }
    case text: quote(out, s_); break;
    case array:
        out += '[';
        for (std::size_t i = 0; i < items_.size(); ++i) {
            if (i)
                out += ',';
            line(depth + 1);
            items_[i].write(out, indent, depth + 1);
        }
        if (!items_.empty())
            line(depth);
        out += ']';
        break;
    case object:
        out += '{';
        for (std::size_t i = 0; i < members_.size(); ++i) {
            if (i)
                out += ',';
            line(depth + 1);
            quote(out, members_[i].first);
            out += indent >= 0 ? ": " : ":";
            members_[i].second.write(out, indent, depth + 1);
        }
        if (!members_.empty())
            line(depth);
        out += '}';
        break;
    }
}

std::string Json::dump(int indent) const
{
    std::string out;
    write(out, indent, 0);
    return out;
}
