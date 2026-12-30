// Small helpers for the tests: named parts, so that slow ones can run one by one
#pragma once
#include <chrono>
#include <cstdio>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace check {
inline int failures = 0, checks = 0, printed = 0;
inline std::string part;
inline bool first = false; // stop at the first failure: for the script that breaks the code
inline bool expect(bool good, const std::string& what)
{
    ++checks;
    if (good) return true;
    ++failures;
    if (printed++ < 40) std::cout << "FAILED " << part << ": " << what << "\n";
    return false;
}
using Parts = std::vector<std::pair<std::string, std::function<void()>>>;
inline int run(const Parts& parts, std::string only) // "+": all, and stop at the first failure. "+name": one part
{
    if (only.starts_with("+")) { first = true; only.erase(0, 1); }
    std::cout << std::unitbuf;         // a crash must not swallow what was said before it
    bool any = false;
    for (auto& [name, f] : parts) {
        if (!only.empty() && only != name) continue;
        any = true;
        part = name;
        const int before = failures, count = checks;
        const auto start = std::chrono::steady_clock::now();
        f();
        std::cout << (failures == before ? "ok     " : "FAILED ") << name << ", " << checks - count << " checks, " << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s" << std::endl;
        if (failures && first) return 1;
    }
    if (!any) { std::cout << "no such part: " << only << "\n"; return 2; }
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
template <class... A> std::string fmt(const char* f, A... a) { char t[400]; std::snprintf(t, sizeof t, f, a...); return t; }
} // namespace check
