#include "base.hpp"

#include <algorithm>
#include <bcrypt.h>
#include <restartmanager.h>

std::string narrow(std::wstring_view s)
{
    if (s.empty())
        return {};
    std::string out(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr)), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}

std::wstring wide(std::string_view s)
{
    if (s.empty())
        return {};
    std::wstring out(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()));
    return out;
}

std::wstring lower(std::wstring_view s)
{
    if (s.empty())
        return {};
    std::wstring out(s.size(), 0);
    LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr, 0);
    return out;
}

std::string lower(std::string_view s)
{
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c + 32);
    return out;
}

bool same(std::wstring_view a, std::wstring_view b)
{
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

bool like(std::wstring_view name, std::wstring_view pattern)
{
    const std::wstring n = lower(name), p = lower(pattern);
    std::size_t i = 0, j = 0, star = std::wstring::npos, mark = 0;
    while (i < n.size()) {
        if (j < p.size() && (p[j] == L'?' || p[j] == n[i]))
            ++i, ++j;
        else if (j < p.size() && p[j] == L'*')
            star = j++, mark = i;
        else if (star != std::wstring::npos)
            j = star + 1, i = ++mark;
        else
            return false;
    }
    while (j < p.size() && p[j] == L'*')
        ++j;
    return j == p.size();
}

std::vector<std::string> split_lines(std::string_view text)
{
    std::vector<std::string> out;
    std::size_t at = 0;
    while (at <= text.size()) {
        std::size_t end = text.find('\n', at);
        if (end == std::string_view::npos)
            end = text.size();
        std::string_view line = text.substr(at, end - at);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        out.emplace_back(line);
        at = end + 1;
    }
    return out;
}

std::string trim(std::string_view s)
{
    const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && blank(s.front()))
        s.remove_prefix(1);
    while (!s.empty() && blank(s.back()))
        s.remove_suffix(1);
    return std::string(s);
}

int compare_versions(std::string_view a, std::string_view b)
{
    const auto next = [](std::string_view& s) {
        int n = 0;
        while (!s.empty() && s.front() >= '0' && s.front() <= '9' && n < 100000) {
            n = n * 10 + (s.front() - '0');
            s.remove_prefix(1);
        }
        while (!s.empty() && s.front() != '.')
            s.remove_prefix(1);
        if (!s.empty())
            s.remove_prefix(1);
        return n;
    };
    for (int i = 0; i < 4; ++i) {
        const int x = next(a), y = next(b);
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

std::wstring operator/(const std::wstring& folder, std::wstring_view name)
{
    std::wstring out = folder;
    if (!out.empty() && out.back() != L'\\')
        out += L'\\';
    for (wchar_t c : name)
        out += c == L'/' ? L'\\' : c;
    return out;
}

std::wstring parent_of(const std::wstring& path)
{
    const std::size_t cut = path.find_last_of(L'\\');
    if (cut == std::wstring::npos || cut + 1 == path.size())
        return {};
    return path.substr(0, cut == 2 ? 3 : cut); // C:\ keeps its backslash
}

std::wstring leaf_of(const std::wstring& path)
{
    const std::size_t cut = path.find_last_of(L'\\');
    return cut == std::wstring::npos ? path : path.substr(cut + 1);
}

bool inside(const std::wstring& path, const std::wstring& folder)
{
    if (folder.empty() || path.size() < folder.size() || !same(std::wstring_view(path).substr(0, folder.size()), folder))
        return false;
    return path.size() == folder.size() || folder.back() == L'\\' || path[folder.size()] == L'\\';
}

std::wstring clean_path(std::wstring_view raw)
{
    std::wstring s(raw);
    while (!s.empty() && (s.front() == L'"' || s.front() == L' ' || s.front() == L'\''))
        s.erase(s.begin());
    while (!s.empty() && (s.back() == L'"' || s.back() == L' ' || s.back() == L'\'' || s.back() == L'\r' || s.back() == L'\n'))
        s.pop_back();
    if (s.starts_with(L"\\\\?\\"))
        s.erase(0, 4);
    for (wchar_t& c : s)
        if (c == L'/')
            c = L'\\';
    const bool drive = s.size() >= 3 && s[1] == L':' && s[2] == L'\\' && ((s[0] | 32) >= L'a' && (s[0] | 32) <= L'z');
    if (!drive && !s.starts_with(L"\\\\"))
        return {};
    wchar_t* leaf = nullptr;
    std::wstring full(GetFullPathNameW(s.c_str(), 0, nullptr, nullptr), 0);
    if (full.empty())
        return {};
    full.resize(GetFullPathNameW(s.c_str(), static_cast<DWORD>(full.size()), full.data(), &leaf));
    while (full.size() > 3 && full.back() == L'\\')
        full.pop_back();
    return full;
}

// Long paths and names with dots at the end only work in this form.
static std::wstring raw(const std::wstring& path)
{
    if (path.starts_with(L"\\\\?\\"))
        return path;
    if (path.starts_with(L"\\\\"))
        return L"\\\\?\\UNC" + path.substr(1);
    return L"\\\\?\\" + path;
}

struct Handle {
    HANDLE h;
    explicit Handle(HANDLE handle) : h(handle) {}
    ~Handle() { close(); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    bool ok() const { return h && h != INVALID_HANDLE_VALUE; }
    void close()
    {
        if (ok())
            CloseHandle(h);
        h = nullptr;
    }
};

std::wstring real_path(const std::wstring& path)
{
    const Handle f(CreateFileW(raw(path).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (!f.ok())
        return {};
    std::wstring out(32768, 0);
    const DWORD n = GetFinalPathNameByHandleW(f.h, out.data(), static_cast<DWORD>(out.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!n || n >= out.size())
        return {};
    out.resize(n);
    if (out.starts_with(L"\\\\?\\UNC\\"))
        return L"\\" + out.substr(7);
    if (out.starts_with(L"\\\\?\\"))
        out.erase(0, 4);
    while (out.size() > 3 && out.back() == L'\\')
        out.pop_back();
    return out;
}

std::string sha256(const void* data, std::size_t size)
{
    BCRYPT_HASH_HANDLE h = nullptr;
    UCHAR d[32];
    if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, nullptr, 0, nullptr, 0, 0) < 0)
        throw Fail("Windows could not make a checksum.");
    const auto* p = static_cast<const UCHAR*>(data);
    while (size) {
        const ULONG n = static_cast<ULONG>(std::min<std::size_t>(size, 1u << 30));
        BCryptHashData(h, const_cast<PUCHAR>(p), n, 0);
        p += n;
        size -= n;
    }
    BCryptFinishHash(h, d, sizeof d, 0);
    BCryptDestroyHash(h);
    std::string out;
    for (UCHAR c : d) {
        out += "0123456789abcdef"[c >> 4];
        out += "0123456789abcdef"[c & 15];
    }
    return out;
}

bool is_sha256(std::string_view s)
{
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

namespace disk {

std::function<void(Step, const std::wstring&)> before_step;

static void step(Step s, const std::wstring& path)
{
    if (before_step)
        before_step(s, path);
}

void fail(const char* doing, const std::wstring& path, DWORD error)
{
    const std::string file = narrow(path), why = std::string(doing) + " did not work: " + file;
    switch (error) {
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
    case ERROR_USER_MAPPED_FILE: {
        const std::string who = who_uses(path);
        throw Fail("Another program is using this file: " + file, who.empty() ? "Close the game, its launcher and mod tools, then try again." : "Close " + who + ", then try again.");
    }
    case ERROR_ACCESS_DENIED:
    case ERROR_WRITE_PROTECT:
    case ERROR_PRIVILEGE_NOT_HELD:
        throw Fail("Windows does not allow it: " + file, "Look if a virus scanner blocked it, or if the port is in a protected folder such as Program Files. A folder like C:\\Games works better.");
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL:
    case ERROR_DISK_QUOTA_EXCEEDED:
        throw Fail("The disk is full.", "Make some room on drive " + file.substr(0, 2) + ", then try again.");
    default:
        throw Fail(why, "Try again. Windows calls it error " + std::to_string(error) + ".");
    }
}

DWORD attributes(const std::wstring& path) { return path.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(raw(path).c_str()); }
bool exists(const std::wstring& path) { return attributes(path) != INVALID_FILE_ATTRIBUTES; }
bool is_file(const std::wstring& path)
{
    const DWORD a = attributes(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool is_folder(const std::wstring& path)
{
    const DWORD a = attributes(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool link_data(const WIN32_FIND_DATAW& f)
{
    // Files that OneDrive keeps online carry the same flag, but they are no links.
    return (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && (f.dwReserved0 == IO_REPARSE_TAG_SYMLINK || f.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
}

bool is_link(const std::wstring& path)
{
    const DWORD a = attributes(path);
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
    WIN32_FIND_DATAW f;
    const HANDLE h = FindFirstFileW(raw(path).c_str(), &f);
    if (h == INVALID_HANDLE_VALUE)
        return true;
    FindClose(h);
    return link_data(f);
}

std::uint64_t size_of(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(raw(path).c_str(), GetFileExInfoStandard, &d))
        return 0;
    return static_cast<std::uint64_t>(d.nFileSizeHigh) << 32 | d.nFileSizeLow;
}

std::vector<Entry> list(const std::wstring& folder)
{
    std::vector<Entry> out;
    WIN32_FIND_DATAW f;
    const HANDLE h = FindFirstFileExW(raw(folder / L"*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do {
        const std::wstring_view n = f.cFileName;
        if (n == L"." || n == L"..")
            continue;
        out.push_back({std::wstring(n), (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, link_data(f), static_cast<std::uint64_t>(f.nFileSizeHigh) << 32 | f.nFileSizeLow});
    } while (FindNextFileW(h, &f));
    FindClose(h);
    std::ranges::sort(out, [](const Entry& a, const Entry& b) { return CompareStringOrdinal(a.name.c_str(), -1, b.name.c_str(), -1, TRUE) == CSTR_LESS_THAN; });
    return out;
}

Bytes read(const std::wstring& path, std::uint64_t most)
{
    const Handle f(CreateFileW(raw(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!f.ok())
        fail("Reading", path, GetLastError());
    LARGE_INTEGER size;
    if (!GetFileSizeEx(f.h, &size))
        fail("Reading", path, GetLastError());
    if (static_cast<std::uint64_t>(size.QuadPart) > most)
        throw Fail("This file is larger than it should be: " + narrow(path));
    Bytes out(static_cast<std::size_t>(size.QuadPart));
    std::size_t at = 0;
    while (at < out.size()) {
        DWORD n = 0;
        if (!ReadFile(f.h, out.data() + at, static_cast<DWORD>(std::min<std::size_t>(out.size() - at, 1u << 24)), &n, nullptr))
            fail("Reading", path, GetLastError());
        if (!n)
            break;
        at += n;
    }
    out.resize(at);
    return out;
}

std::string read_text(const std::wstring& path, std::uint64_t most)
{
    const Bytes b = read(path, most);
    std::string s(b.begin(), b.end());
    if (s.starts_with("\xEF\xBB\xBF"))
        s.erase(0, 3);
    return s;
}

std::string checksum(const std::wstring& path) { return is_file(path) ? sha256(read(path, 4ull << 30)) : std::string(); }

std::wstring version_text(const std::wstring& path, const wchar_t* key)
{
    DWORD none = 0;
    std::vector<std::uint8_t> d(GetFileVersionInfoSizeW(path.c_str(), &none));
    if (d.empty() || !GetFileVersionInfoW(path.c_str(), 0, static_cast<DWORD>(d.size()), d.data()))
        return {};
    struct Lang { WORD language, page; }* lang = nullptr;
    UINT n = 0;
    if (!VerQueryValueW(d.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&lang), &n) || n < sizeof(Lang))
        return {};
    wchar_t name[80];
    swprintf_s(name, L"\\StringFileInfo\\%04x%04x\\%s", lang->language, lang->page, key);
    wchar_t* text = nullptr;
    if (!VerQueryValueW(d.data(), name, reinterpret_cast<void**>(&text), &n) || !n)
        return {};
    return text;
}

std::uint64_t free_space(const std::wstring& folder)
{
    std::wstring at = folder;
    while (!at.empty() && !is_folder(at))
        at = parent_of(at);
    ULARGE_INTEGER n{};
    return GetDiskFreeSpaceExW(raw(at).c_str(), &n, nullptr, nullptr) ? n.QuadPart : ~0ull;
}

void write_new(const std::wstring& path, const void* data, std::size_t size)
{
    step(Step::write, path);
    Handle f(CreateFileW(raw(path).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!f.ok())
        fail("Writing", path, GetLastError());
    const auto* p = static_cast<const std::uint8_t*>(data);
    DWORD error = 0;
    while (size && !error) {
        DWORD n = 0;
        if (!WriteFile(f.h, p, static_cast<DWORD>(std::min<std::size_t>(size, 1u << 24)), &n, nullptr))
            error = GetLastError();
        else if (!n)
            error = ERROR_DISK_FULL;
        p += n;
        size -= n;
    }
    if (!error && !FlushFileBuffers(f.h))
        error = GetLastError();
    f.close();
    if (error) {
        DeleteFileW(raw(path).c_str());
        fail("Writing", path, error);
    }
}

void replace_text(const std::wstring& path, const std::string& text)
{
    make_folders(parent_of(path));
    const std::wstring temp = path + L".new";
    if (exists(temp))
        remove(temp);
    write_new(temp, text.data(), text.size());
    step(Step::rename, path);
    if (!MoveFileExW(raw(temp).c_str(), raw(path).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD error = GetLastError();
        DeleteFileW(raw(temp).c_str());
        fail("Writing", path, error);
    }
}

void rename(const std::wstring& from, const std::wstring& to)
{
    step(Step::rename, from);
    if (!MoveFileExW(raw(from).c_str(), raw(to).c_str(), MOVEFILE_WRITE_THROUGH))
        fail("Swapping", from, GetLastError());
}

void remove(const std::wstring& path)
{
    const DWORD a = attributes(path);
    if (a == INVALID_FILE_ATTRIBUTES)
        return;
    step(Step::remove, path);
    if (a & FILE_ATTRIBUTE_READONLY)
        SetFileAttributesW(raw(path).c_str(), a & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    if (!DeleteFileW(raw(path).c_str())) {
        const DWORD error = GetLastError();
        if (a & FILE_ATTRIBUTE_READONLY)
            SetFileAttributesW(raw(path).c_str(), a);
        fail("Removing", path, error);
    }
}

void set_attributes(const std::wstring& path, DWORD a)
{
    step(Step::attributes, path);
    if (!SetFileAttributesW(raw(path).c_str(), a))
        fail("Changing", path, GetLastError());
}

std::vector<std::wstring> make_folders(const std::wstring& folder)
{
    std::vector<std::wstring> missing, made;
    for (std::wstring at = folder; !at.empty() && !is_folder(at); at = parent_of(at)) {
        if (exists(at))
            throw Fail("There is a file where a folder should be: " + narrow(at), "Move that file somewhere else, then try again.");
        missing.push_back(at);
    }
    try {
        for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
            step(Step::make_folder, *it);
            if (!CreateDirectoryW(raw(*it).c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
                fail("Making a folder", *it, GetLastError());
            made.push_back(*it);
        }
    } catch (const Crash&) {
        throw;
    } catch (...) {
        for (auto it = made.rbegin(); it != made.rend(); ++it)
            RemoveDirectoryW(raw(*it).c_str());
        throw;
    }
    return made;
}

bool remove_if_empty(const std::wstring& folder)
{
    if (!is_folder(folder) || is_link(folder) || !list(folder).empty())
        return false;
    step(Step::remove, folder);
    return RemoveDirectoryW(raw(folder).c_str()) != 0;
}

std::string who_uses(const std::wstring& path)
{
    DWORD session = 0;
    wchar_t key[CCH_RM_SESSION_KEY + 1] = {};
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS)
        return {};
    std::string out;
    const wchar_t* files[] = {path.c_str()};
    if (RmRegisterResources(session, 1, files, 0, nullptr, 0, nullptr) == ERROR_SUCCESS) {
        UINT need = 0, n = 8;
        DWORD reason = 0;
        std::vector<RM_PROCESS_INFO> found(n);
        if (RmGetList(session, &need, &n, found.data(), &reason) == ERROR_SUCCESS)
            for (UINT i = 0; i < n; ++i)
                if (found[i].Process.dwProcessId != GetCurrentProcessId())
                    out += (out.empty() ? "" : ", ") + narrow(found[i].strAppName);
    }
    RmEndSession(session);
    return out;
}

} // namespace disk

static std::wstring stamp(const SYSTEMTIME& t, const wchar_t* format)
{
    wchar_t s[40];
    swprintf_s(s, format, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return s;
}
std::string now_text()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    return narrow(stamp(t, L"%04d-%02d-%02d %02d:%02d"));
}
std::string now_utc()
{
    SYSTEMTIME t;
    GetSystemTime(&t);
    return narrow(stamp(t, L"%04d-%02d-%02dT%02d:%02d:%02dZ"));
}
std::wstring now_stamp()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    return stamp(t, L"%04d%02d%02d-%02d%02d%02d");
}
