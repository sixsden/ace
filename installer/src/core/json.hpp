// Just enough JSON: settings files of launchers, VISE's lists, our own receipts, and the talk with the page.
#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

class Json {
public:
    enum Kind { null, boolean, number, text, array, object };
    using Member = std::pair<std::string, Json>;

    Json() = default;
    Json(bool b) : kind_(boolean), b_(b) {}
    Json(int n) : kind_(number), n_(n) {}
    Json(double n) : kind_(number), n_(n) {}
    Json(std::size_t n) : kind_(number), n_(static_cast<double>(n)) {}
    Json(const char* s) : kind_(text), s_(s) {}
    Json(std::string s) : kind_(text), s_(std::move(s)) {}
    Json(const std::vector<std::string>& l) : kind_(array)
    {
        for (const std::string& s : l)
            items_.emplace_back(s);
    }
    static Json list() { Json j; j.kind_ = array; return j; }
    static Json make() { Json j; j.kind_ = object; return j; }

    Kind kind() const { return kind_; }
    bool is(Kind k) const { return kind_ == k; }
    bool yes(bool other = false) const { return kind_ == boolean ? b_ : other; }
    double num(double other = 0) const { return kind_ == number ? n_ : other; }
    const std::string& str() const { static const std::string none; return kind_ == text ? s_ : none; }
    const std::vector<Json>& items() const { return items_; }
    const std::vector<Member>& members() const { return members_; }

    const Json& operator[](std::string_view key) const // a missing one is null
    {
        static const Json none;
        for (const Member& m : members_)
            if (m.first == key)
                return m.second;
        return none;
    }
    Json& set(std::string key, Json value)
    {
        kind_ = object;
        for (Member& m : members_)
            if (m.first == key) {
                m.second = std::move(value);
                return *this;
            }
        members_.emplace_back(std::move(key), std::move(value));
        return *this;
    }
    Json& add(Json value)
    {
        kind_ = array;
        items_.push_back(std::move(value));
        return *this;
    }

    static bool parse(std::string_view text, Json& out); // false when it is broken
    std::string dump(int indent = -1) const;

private:
    void write(std::string& out, int indent, int depth) const;
    Kind kind_ = null;
    bool b_ = false;
    double n_ = 0;
    std::string s_;
    std::vector<Json> items_;
    std::vector<Member> members_;
};
