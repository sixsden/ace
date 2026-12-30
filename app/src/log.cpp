#include "log.hpp"

#include <windows.h>

#include <cstdio>

namespace ace {

std::string without_folders(std::string_view text)
{
    std::string out;
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    const auto ends = [](char c) { return c == '"' || c == '\'' || c == '\n' || c == '<' || c == '>' || c == '|' || c == ';'; };
    for (std::size_t i = 0; i < text.size();) {
        const bool drive = i + 2 < text.size() && letter(text[i]) && text[i + 1] == ':' && (text[i + 2] == '\\' || text[i + 2] == '/') && (!i || !letter(text[i - 1]));
        const bool share = i + 2 < text.size() && text[i] == '\\' && text[i + 1] == '\\';
        if (!drive && !share) {
            out += text[i++];
            continue;
        }
        std::size_t end = i, last = i; // folders may have blanks in them: everything up to the last slash goes
        for (; end < text.size() && !ends(text[end]); ++end)
            if (text[end] == '\\' || text[end] == '/')
                last = end;
        out += "...";
        i = last;
        if (text.find_first_of("\\/", i + 1) == std::string_view::npos || i + 1 >= end) { // a folder alone ends in its own name: drop that too when nothing like a file follows
            const std::string_view name = text.substr(i, end - i);
            if (name.find('.') == std::string_view::npos)
                i = end;
        }
    }
    return out;
}

Log::~Log()
{
    if (file_)
        CloseHandle(file_);
}
void Log::open(std::filesystem::path file, std::size_t limit)
{
    std::lock_guard lock(mutex_);
    name_ = std::move(file);
    limit_ = limit;
    start_file();
}
void Log::start_file()
{
    const HANDLE h = CreateFileW(name_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    file_ = h == INVALID_HANDLE_VALUE ? nullptr : h;
    LARGE_INTEGER size{};
    size_ = file_ && GetFileSizeEx(file_, &size) ? static_cast<std::size_t>(size.QuadPart) : 0;
}
void Log::put(std::string_view line)
{
    if (!file_)
        return;
    if (size_ + line.size() > limit_) { // the older half stays in ace-old.log
        CloseHandle(file_);
        file_ = nullptr;
        const std::filesystem::path old = name_.parent_path() / (name_.stem().wstring() + L"-old" + name_.extension().wstring());
        const bool moved = MoveFileExW(name_.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
        start_file();
        if (!file_ || !moved) { // it can't be moved: better no more log than one without an end
            if (file_)
                CloseHandle(file_);
            file_ = nullptr;
            return;
        }
    }
    DWORD written = 0;
    if (WriteFile(file_, line.data(), static_cast<DWORD>(line.size()), &written, nullptr))
        size_ += written;
}
void Log::write(std::string_view text)
{
    std::lock_guard lock(mutex_);
    write_locked(text);
}
void Log::write_after_crash(std::string_view text) noexcept
{
    if (const std::unique_lock lock(mutex_, std::try_to_lock); lock)
        try { write_locked(text); } catch (...) {}
}
void Log::write_locked(std::string_view text)
{
    std::string line = without_folders(text.substr(0, 1000));
    for (char& c : line)
        if (static_cast<unsigned char>(c) < 0x20)
            c = ' ';
    if (line == last_) { // the same again and again would push out what matters
        ++repeated_;
        return;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    char when[32];
    std::snprintf(when, sizeof when, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    if (repeated_)
        put(std::string(when) + "(the line above came " + std::to_string(repeated_) + " more times)\r\n");
    repeated_ = 0;
    last_ = line;
    put(when + line + "\r\n");
}

} // namespace ace
