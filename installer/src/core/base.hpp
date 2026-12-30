// Small things everything else uses: text, files, checksums. Every change on the disk goes through this file.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using Bytes = std::vector<std::uint8_t>;
using Data = std::shared_ptr<const Bytes>;

// Something went wrong, in words a player understands. `next` says what to do now.
struct Fail : std::runtime_error {
    Fail(std::string what, std::string to_do = {}) : std::runtime_error(what), next(std::move(to_do)) {}
    std::string next;
};
// Only for tests: the program "dies" here, nothing after it runs.
struct Crash {};

std::string narrow(std::wstring_view s);  // UTF-16 to UTF-8
std::wstring wide(std::string_view s);    // UTF-8 to UTF-16
std::wstring lower(std::wstring_view s);  // the way Windows compares file names
std::string lower(std::string_view s);    // ASCII only
bool same(std::wstring_view a, std::wstring_view b); // equal without upper and lower case
bool like(std::wstring_view name, std::wstring_view pattern); // * and ?, without upper and lower case
std::vector<std::string> split_lines(std::string_view text);
std::string trim(std::string_view s);
int compare_versions(std::string_view a, std::string_view b); // -1, 0, 1

std::wstring operator/(const std::wstring& folder, std::wstring_view name);
std::wstring parent_of(const std::wstring& path);
std::wstring leaf_of(const std::wstring& path);
bool inside(const std::wstring& path, const std::wstring& folder); // the same folder counts
std::wstring clean_path(std::wstring_view raw); // full path, no quotes, no trailing backslash; empty when it is no path
std::wstring real_path(const std::wstring& path); // links resolved; empty when it is not there

std::string sha256(const void* data, std::size_t size);
inline std::string sha256(const Bytes& b) { return sha256(b.data(), b.size()); }
bool is_sha256(std::string_view s);

namespace disk {
// Tests can let any step fail. Called before the step with what it is and the file.
enum class Step { write, rename, remove, make_folder, attributes };
extern std::function<void(Step, const std::wstring&)> before_step;

struct Entry {
    std::wstring name;
    bool folder = false, link = false;
    std::uint64_t size = 0;
};
DWORD attributes(const std::wstring& path); // INVALID_FILE_ATTRIBUTES when it is not there
bool exists(const std::wstring& path);
bool is_file(const std::wstring& path);
bool is_folder(const std::wstring& path);
bool is_link(const std::wstring& path); // a symbolic link or junction
std::uint64_t size_of(const std::wstring& path);
std::vector<Entry> list(const std::wstring& folder); // empty when it can't be read
Bytes read(const std::wstring& path, std::uint64_t most = 512ull << 20);
std::string read_text(const std::wstring& path, std::uint64_t most = 16u << 20); // without a byte order mark
std::string checksum(const std::wstring& path); // "" when it is not there
std::wstring version_text(const std::wstring& path, const wchar_t* key); // from the file's own information
std::uint64_t free_space(const std::wstring& folder);

void write_new(const std::wstring& path, const void* data, std::size_t size); // the file must not be there yet
void replace_text(const std::wstring& path, const std::string& text); // our own small files: temporary name, then swap
void rename(const std::wstring& from, const std::wstring& to); // `to` must not be there
void remove(const std::wstring& path); // also read-only ones; missing is fine
void set_attributes(const std::wstring& path, DWORD attributes);
std::vector<std::wstring> make_folders(const std::wstring& folder); // what had to be made, outer ones first
bool remove_if_empty(const std::wstring& folder);
std::string who_uses(const std::wstring& path); // names of programs that have the file open
[[noreturn]] void fail(const char* doing, const std::wstring& path, DWORD error);
}

std::string now_text();   // 2026-12-30 17:05
std::string now_utc();    // 2026-12-30T17:05:12Z
std::wstring now_stamp(); // 20261230-170512
