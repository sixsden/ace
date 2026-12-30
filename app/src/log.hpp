// ace.log beside the plugin: enough to find a fault from one play session. Any thread.
// At most two files of 1 MB, ace.log and ace-old.log. No account data, no folders of this PC, no pasted codes.
#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace ace {

class Log {
public:
    Log() = default;
    ~Log();
    Log(const Log&) = delete;
    Log& operator=(const Log&) = delete;
    void open(std::filesystem::path file, std::size_t limit = 1024 * 1024);
    void write(std::string_view text); // one line. Nothing happens when the file can't be written
    void write_after_crash(std::string_view text) noexcept; // never waits: whoever has crashed may have kept the lock

private:
    void start_file();
    void put(std::string_view line);
    void write_locked(std::string_view text);
    void* file_ = nullptr; // a HANDLE
    std::filesystem::path name_;
    std::size_t size_ = 0, limit_ = 0, repeated_ = 0;
    std::string last_;
    std::mutex mutex_;
};
// "C:\Users\somebody\game\ace.asi" becomes "...\ace.asi"
std::string without_folders(std::string_view text);

} // namespace ace
