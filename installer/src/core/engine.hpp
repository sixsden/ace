// Changes a port's folder in one go: either everything is done, or everything is as it was.
//
//  1. look     nothing runs, nothing is locked, no links lead out of the folder, every file is still what the plan saw, room on the disk
//  2. copy     each file that will be replaced or removed goes to the backups first, with a list
//  3. write    the new files are written beside their places under temporary names, and read again
//  4. swap     old file aside, new file in, one after the other
//  5. check    every new file is read once more; only then the old ones go
// A mistake in 1 to 5 takes everything back. pending.json lets the next start do the same after a power cut.
#pragma once
#include "base.hpp"
#include "json.hpp"

struct Port;

struct Op {
    enum Kind { write, remove } kind = write;
    std::wstring path;   // full path
    Data data;           // for write
    std::string sha;     // of data
    std::string before;  // checksum the plan saw, "" when the file was not there
    std::string group;   // "Ace", "VISE", "back" (an older file returns), "memory", "record"
};

struct Job {
    std::string title;                     // for the backup list
    std::wstring folder;                   // the port's folder: nothing outside it is changed, except records in `data`
    std::vector<Op> ops;
    std::vector<std::wstring> want_folders; // made if missing
    std::vector<std::wstring> prune;       // removed at the end when empty
    std::vector<std::wstring> made;        // filled while running: folders that were not there before

    Op* find(const std::wstring& path);
    void write(const std::wstring& path, Data data, std::string group);
    void write(const std::wstring& path, std::string_view text, std::string group);
    void remove(const std::wstring& path, std::string group);
    bool changes() const;
};

struct Progress {
    std::function<void(const std::string& step, std::size_t done, std::size_t all)> tell; // may be empty
    void operator()(const std::string& step, std::size_t done, std::size_t all) const
    {
        if (tell)
            tell(step, done, all);
    }
};

struct Outcome {
    bool ok = false;
    std::string error, next;     // when not ok
    bool taken_back = true;      // when not ok: the folder is as it was
    std::vector<std::string> problems; // things that could not be put back, or left-over temporary files
    std::wstring backup;         // folder with the copies, empty when nothing had to be copied
    std::size_t written = 0, removed = 0;
};

// `data` is the installer's own folder; `still_closed` throws when the game or its launcher runs.
// `add_receipt` may add one more file, when job.made is known; it is written together with everything else.
Outcome run(Job& job, const std::wstring& data, const std::function<void()>& still_closed, const Progress& progress,
    const std::function<void(Job&)>& add_receipt = {});

// After a power cut or a crash: takes a half done job back, or finishes one that only had to tidy up.
// Returns what was done in words, empty when there was nothing.
struct Recovered {
    bool found = false, ok = true;
    std::string text;
    std::wstring folder;
};
Recovered recover(const std::wstring& data);

// No link on the way from `root` down to `path`. Throws.
void no_links(const std::wstring& root, const std::wstring& path);
