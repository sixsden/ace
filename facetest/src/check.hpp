// "Check faces": can the game load these people's faces? Asks for their outfits, looks what came, lets go again.
// Changes nothing on the character and nothing in the save.
#pragma once
#include "ace/live/live.hpp"

namespace ace::facetest {
using live::Live; using swap::Person; using swap::Who;

struct Subject { Who who; const char* id; bool main; }; // main: the two dancers, tried much longer
std::span<const Subject> check_list();

struct CheckLimits { // milliseconds, tries
    int64_t request = 10'000, main_outfits = 150'000, outfits = 15'000, main_hidden = 90'000, hidden = 15'000;
    int outfit_count = 40, main_outfit_count = 400, hidden_tries = 3, main_hidden_tries = 40;
};

class Checker {
public:
    struct Result { const Person* person; bool main; enum { Loads, Part, Already, No } what; std::string text; };
    Checker(Live& live, std::function<void(const std::string&)> log, CheckLimits limits = {}) : live_(live), log_(std::move(log)), limits_(limits) {}
    void start(int64_t now);
    void stop();
    void tick(int64_t now);
    bool running() const { return running_; }
    int done() const { return static_cast<int>(results_.size()); }
    int total() const { return static_cast<int>(check_list().size()); }
    std::string doing() const;                 // one line for the panel
    const std::vector<Result>& results() const { return results_; }
    std::string summary() const;
private:
    struct Piece { uint32_t id; std::string word; bool head, face, before, got; };
    void begin(int64_t now);
    void next_way(int64_t now);
    std::string measure();                     // which pieces are there now that were not before
    void finish();
    bool complete() const;
    bool head() const;
    Live& live_;
    std::function<void(const std::string&)> log_;
    CheckLimits limits_;
    bool running_ = false, paused_ = false;
    std::vector<Result> results_;
    const Subject* subject_ = nullptr;
    const Person* person_ = nullptr;
    std::vector<Piece> pieces_;
    std::vector<uint32_t> other_heads_;        // of the other people of this model: an outfit may bring theirs
    std::vector<Live::Way> outfits_;
    std::size_t at_ = 0;
    bool time_up_ = false;
    int listed_ = 0, asked_ = 0, refused_ = 0, late_ = 0, tries_ = 0, request_ = 0;
    int64_t since_ = 0, asked_at_ = 0, began_ = 0;
    bool hidden_ = false;
    std::string head_from_;
};

} // namespace ace::facetest
