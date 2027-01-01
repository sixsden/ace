// Slow work that is neither drawing nor the game's: searching the catalog, checking a hash, and the clipboard. One thread, newest
// question first; the menu shows the old answer until the new one is there.
#pragma once

#include "model.hpp"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace ace {

inline constexpr int kAcross = 3, kDown = 3, kCards = kAcross * kDown; // on one page

struct Browse {
    Query query;
    int page = 0;
    bool operator==(const Browse&) const = default;
};
struct Shown {
    Browse of;                      // the question this answers
    bool connected = false;
    std::string problem;            // why the list can't be shown
    HashPage hash;                  // for the people page
    std::vector<Kind> kinds;
    int total = 0;
    Found found;                    // without the items
    std::vector<Item> cards;        // up to kCards
    std::vector<std::vector<Item>> families; // for each card everything with its shape. Empty: it is alone
    Saves sliders = Saves::untested;
    std::shared_ptr<const std::vector<Item>> tones; // for the body page: the skin tones. Null on the others
};

class Loader {
public:
    void start(std::filesystem::path folder);
    void stop();

    // Render thread
    void look_up(const Browse& what);
    std::shared_ptr<const Shown> shown() const; // null until the first answer
    void check_hash(const HashQuestion& question);
    std::shared_ptr<const HashAnswer> hash_answer() const; // the newest one, null until the first
    void paste_into(int field);                 // reads the clipboard
    void copy(std::string text, std::string say_when_done);
    // Moves out what has arrived. `field` is the one given to paste_into.
    bool pasted(int& field, std::string& text);
    bool copied(bool& ok, std::string& say);

private:
    void run();

    std::filesystem::path folder_;
    std::thread thread_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    bool quit_ = false, asked_ = false;
    Browse ask_;
    std::shared_ptr<const Shown> shown_;
    std::optional<HashQuestion> hash_ask_;
    std::shared_ptr<const HashAnswer> hash_answer_;
    int paste_field_ = -1, pasted_field_ = -1;
    std::string pasted_, copy_, copy_say_, copied_say_;
    bool copy_wanted_ = false, copy_done_ = false, copy_ok_ = false;
};

// The clipboard as UTF-8. The test replaces both, so that it never touches the real one.
extern bool (*read_clipboard)(std::string& text);
extern bool (*write_clipboard)(const std::string& text);

} // namespace ace
