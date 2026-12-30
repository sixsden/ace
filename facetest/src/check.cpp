#include "check.hpp"
#include "text.hpp"
#include <algorithm>

namespace ace::facetest {
using namespace ace::swap;

// The two dancers, then a few of every kind in the people data, for both characters.
std::span<const Subject> check_list()
{
    static constexpr Subject list[] = {
        {Who::Lucia, "s_f_y_aa_dancernine1nine_00_face5", true}, {Who::Lucia, "s_f_x_pg_stripclubdancers_00_face10", true},
        {Who::Lucia, "mandy", false}, {Who::Lucia, "vicki", false}, {Who::Lucia, "andrea", false},          // hand made
        {Who::Jason, "hitman", false}, {Who::Jason, "bledar", false},
        {Who::Lucia, "ali", false}, {Who::Lucia, "rita", false},                                              // cast
        {Who::Jason, "abe_gonzales", false}, {Who::Jason, "vinny_capsik", false},
        {Who::Lucia, "a_f_x_aa_activewear_casual_mixed_low_00", false}, {Who::Lucia, "ped_4e7b3eb2", false},  // people on the street
        {Who::Lucia, "s_f_x_kc_policeambient_00", false}, {Who::Lucia, "ped_7cce97d2", false},
        {Who::Jason, "a_m_x_aa_activewear_casual_mixed_low_00", false}, {Who::Jason, "ped_50b334f0", false},
        {Who::Jason, "s_m_x_kl_policeboat_00", false}, {Who::Jason, "joey", false},
        {Who::Lucia, "g_f_y_pttyoungins_01_hair2", false}, {Who::Jason, "g_m_y_pttyoungins_01_hair9", false}, // one model, several hairstyles
        {Who::Lucia, "cm_k12", false}, {Who::Lucia, "cm_k11", false},                                         // from the library
    };
    return list;
}

void Checker::start(int64_t now)
{
    if (running_) return;
    results_.clear();
    running_ = true;
    paused_ = false;
    subject_ = nullptr;
    log_("---- check faces: " + std::to_string(total()) + " people ----");
    begin(now);
}
void Checker::stop()
{
    if (!running_) return;
    if (request_) live_.release(request_);
    request_ = 0;
    running_ = false;
    log_("check faces: stopped. " + summary());
}

bool Checker::complete() const { return std::all_of(pieces_.begin(), pieces_.end(), [&](const Piece& p) { return p.before || p.got || (!p.face && !subject_->main); }); }
bool Checker::head() const { return std::any_of(pieces_.begin(), pieces_.end(), [](const Piece& p) { return p.head && (p.before || p.got); }); }

void Checker::begin(int64_t now)
{
    const auto list = check_list();
    subject_ = subject_ ? subject_ + 1 : list.data();
    if (subject_ == list.data() + list.size()) { running_ = false; log_("check faces: finished. " + summary()); return; }
    pieces_.clear(); outfits_.clear(); other_heads_.clear();
    at_ = 0; asked_ = refused_ = late_ = tries_ = 0; hidden_ = time_up_ = false; head_from_.clear();
    since_ = began_ = now;
    person_ = find_person(subject_->who, subject_->id);
    if (!person_) { log_(std::string(subject_->id) + ": not in the people data"); results_.push_back({nullptr, subject_->main, Result::No, std::string(subject_->id) + ": not in Ace's list"}); return begin(now); }
    std::string before;
    for (bool face : {true, false}) for (Kit k : kits(face ? person_->face : person_->hair)) {
        const bool there = live_.loaded(k);
        const std::string word = kit_word(person_->who, k.id);
        pieces_.push_back({k.id, word, face && role_of(person_->who, k.id) == Role::Head, face, there, false});
        if (there) before += " " + word + " " + hex(k.id);
    }
    for (const Person& p : people()) if (p.who == person_->who && p.model_key == person_->model_key && &p != person_) for (uint32_t h : head_ids(p))
        if (std::none_of(pieces_.begin(), pieces_.end(), [&](const Piece& x) { return x.id == h; }) && std::find(other_heads_.begin(), other_heads_.end(), h) == other_heads_.end() && !live_.loaded({h})) other_heads_.push_back(h);
    const int cap = subject_->main ? limits_.main_outfit_count : limits_.outfit_count;
    for (auto w : live_.ways(*person_)) if (!w.hidden && static_cast<int>(outfits_.size()) < cap) outfits_.push_back(w);
    listed_ = live_.listed(*person_);
    log_(std::string(person_->id) + " (" + person_->name + "), model " + hex64(person_->model_key) + ": " + (listed_ < 0 ? "outfits can't be read" : std::to_string(listed_) + " outfits listed") +
         "; already loaded:" + (before.empty() ? " nothing" : before));
}

std::string Checker::measure()
{
    std::string s;
    for (auto& p : pieces_) if (!p.before && live_.loaded({p.id})) { p.got = true; s += " " + p.word + " " + hex(p.id); }
    if (s.empty()) s = " nothing of this face";
    std::string others;
    for (uint32_t h : other_heads_) if (live_.loaded({h})) others += " " + hex(h);
    if (!others.empty()) s += "; heads of others:" + others;
    return s;
}

void Checker::next_way(int64_t now)
{
    if (!hidden_) {
        const bool late = now - since_ > (subject_->main ? limits_.main_outfits : limits_.outfits);
        while (!complete() && !late && at_ < outfits_.size()) {
            const auto way = outfits_[at_++];
            request_ = live_.ask(*person_, way);
            asked_at_ = now;
            ++asked_;
            if (request_) return;
            ++refused_;
        }
        time_up_ = !complete() && at_ < outfits_.size(); // then "no head" says nothing about the others
        if (complete() || head() || !live_.hidden_allowed()) return finish();
        hidden_ = true;
        since_ = now;
        log_(std::string(person_->id) + ": no head after " + std::to_string(asked_) + " outfits (" + std::to_string(refused_) + " refused, " + std::to_string(late_) + " too slow" + (time_up_ ? ", time was up" : "") + "). Now with hidden people");
    }
    const bool late = now - since_ > (subject_->main ? limits_.main_hidden : limits_.hidden);
    if (head() || late || !live_.hidden_allowed() || tries_ >= (subject_->main ? limits_.main_hidden_tries : limits_.hidden_tries)) return finish();
    ++tries_;
    asked_at_ = now;
    request_ = live_.ask(*person_, {0, true});
    if (!request_) finish();
}

void Checker::finish()
{
    std::string missing;
    for (auto& p : pieces_) if (!p.before && !p.got) missing += " " + p.word + " " + hex(p.id);
    const bool before = std::any_of(pieces_.begin(), pieces_.end(), [](const Piece& p) { return p.head && p.before; });
    Result r{person_, subject_->main, Result::No, person_->name};
    if (!head()) { r.what = Result::No; r.text += ": the face did not load"; }
    else if (before) { r.what = Result::Already; r.text += ": was loaded already"; }
    else { r.what = missing.empty() ? Result::Loads : Result::Part; r.text += (missing.empty() ? ": the face loads, " : ": the head loads, but not everything, ") + head_from_; }
    log_("RESULT " + std::string(person_->id) + (r.what == Result::Loads ? " LOADS" : r.what == Result::Part ? " PART" : r.what == Result::Already ? " ALREADY LOADED" : " NO HEAD") +
         (head_from_.empty() ? "" : " head with " + head_from_) + "; " + std::to_string(asked_) + " of " + std::to_string(listed_) + " outfits asked" + (time_up_ ? " (time was up)" : "") + ", " + std::to_string(refused_) + " refused, " + std::to_string(late_) + " too slow, " +
         std::to_string(tries_) + " hidden people; not loaded:" + (missing.empty() ? " nothing" : missing));
    results_.push_back(std::move(r));
}

void Checker::tick(int64_t now)
{
    if (!running_) return;
    if (!live_.usable()) { // loading, a car, a cutscene: let go and go on later with the same outfit
        if (request_) { live_.release(request_); request_ = 0; if (!hidden_ && at_) { --at_; --asked_; } }
        if (!paused_) { paused_ = true; log_("check faces: waiting"); }
        return;
    }
    if (paused_) { paused_ = false; since_ = now; log_("check faces: going on"); }
    if (request_) {
        const Poll p = live_.poll(request_);
        const int64_t limit = hidden_ ? 40'000 : limits_.request;
        if (p == Poll::Waiting && now - asked_at_ <= limit) return;
        const std::string way = hidden_ ? "hidden person " + std::to_string(tries_) : "outfit " + hex(outfits_[at_ - 1].outfit);
        const bool had = head();
        if (p == Poll::Ready) {
            const std::string got = measure();
            log_("  " + way + ": " + std::to_string(now - asked_at_) + " ms," + got);
            if (head() && !had) head_from_ = way;
        } else {
            if (p == Poll::Waiting) ++late_;
            if (!hidden_ || p == Poll::Waiting) log_("  " + way + ": " + (p == Poll::Waiting ? "too slow" : "no answer"));
        }
        live_.release(request_);
        request_ = 0;
        return; // one step a tick
    }
    if (live_.somebody_hidden()) return; // still being removed: what they wear would look loaded
    const std::size_t had = results_.size();
    next_way(now);
    if (results_.size() != had) begin(now);
}

std::string Checker::doing() const
{
    if (!running_ || !person_) return {};
    if (paused_) return "Waiting. Stand on the street, on foot.";
    return std::to_string(done() + 1) + " of " + std::to_string(total()) + ": " + person_->name +
           (hidden_ ? ", hidden person " + std::to_string(tries_) : ", outfit " + std::to_string(asked_) + " of " + std::to_string(outfits_.size()));
}
std::string Checker::summary() const
{
    int good = 0, part = 0, already = 0, no = 0;
    for (auto& r : results_) ++(r.what == Result::Loads ? good : r.what == Result::Part ? part : r.what == Result::Already ? already : no);
    std::string s = std::to_string(good) + " faces load";
    if (part) s += ", " + std::to_string(part) + " only in part";
    if (already) s += ", " + std::to_string(already) + " were loaded already";
    return s + ", " + std::to_string(no) + " did not load. Nothing was changed.";
}

} // namespace ace::facetest
