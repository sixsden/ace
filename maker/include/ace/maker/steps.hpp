// The calls of README.md in order, so that no page has to know them: a made piece needs a storage place, nobody in the game wears it, and the
// Session can neither load it nor give its place to something else. Clothes on, clothes off and Undo go through here when there is a maker.
//
//   Steps steps(session, maker, table, index);                     // after both, destroyed before them, script tick only
//   every script tick:   session.tick(now); maker.tick(now); steps.tick();
//   a button:            steps.look(who, choices);           // a new pattern or color. Show steps.count(who, choices).text first
//                        steps.put_on(who, picks);           // any piece, instead of session.put_on
//                        steps.take_off(who, kits); steps.undo(who);
//   until it has ended:  steps.reply();                      // as Session::reply(). Asking: session.answer(yes)
#pragma once
#include "ace/actions/session.hpp"
#include "ace/maker/maker.hpp"

namespace ace::maker {
class Steps {
public:
    Steps(actions::Session& session, Maker& maker, const hash::Table& table, const items::Index& index) : session_(session), maker_(maker), table_(table), index_(index) {}
    ~Steps() { if (told_) session_.others_done(); }
    Steps(const Steps&) = delete;
    Steps& operator=(const Steps&) = delete;
    Count count(Who who, const std::vector<Choice>& choices); // as Maker::count(), and knows that a look that is on now can give its place
    actions::Reply look(Who who, std::vector<Choice> choices, uint32_t version = 0);
    actions::Reply put_on(Who who, std::vector<actions::Pick> picks);
    actions::Reply take_off(Who who, std::vector<uint32_t> kits);
    actions::Reply undo(Who who);
    std::vector<uint32_t> idle(Who who);              // made pieces nobody uses and nobody waits for: their places can be emptied. Not one that a load took off while the Session still asks about it or puts it back
    void tick();
    bool busy() const { return stage_ != Stage::Idle; }
    actions::Reply reply() const { return busy() && session_.reply().how == actions::How::Asking ? session_.reply() : reply_; }

private:
    // Off: made pieces that will be replaced come off first, when their places are needed. Free: their places are emptied. Back: something went wrong after that.
    // Own, OwnFree: before Undo the piece itself comes off, because it has a storage place and nothing can be made from it there
    enum class Stage : uint8_t { Idle, Off, Free, Make, On, Undo, Back, Clean, Own, OwnFree };
    std::vector<uint32_t> replaced(Who who, const std::vector<hash::Entry>& by, bool bare, int& places);
    Count count(Who who, const std::vector<Choice>& choices, std::vector<uint32_t>& off);
    actions::Reply start(Who who);
    actions::Reply no(std::string why) { return reply_ = {actions::How::Failed, std::move(why), {}}; }
    void go(Stage stage);
    void done(actions::Reply r);
    void failed(std::string why);
    void clean(bool all = true);        // false: only what this action has made, because nothing else was changed

    actions::Session& session_;
    Maker& maker_;
    const hash::Table& table_;
    const items::Index& index_;
    Stage stage_ = Stage::Idle;
    Who who_ = Who::Lucia;
    std::vector<Choice> choices_;
    std::vector<actions::Pick> picks_;
    std::vector<uint32_t> off_;
    std::vector<uint32_t> had_;         // made pieces that had a place before this action
    uint32_t version_ = 0;
    bool told_ = false;                 // the Session asks this one if there is more to come
    int loads_ = 0;                     // another save: nothing of this belongs to it, and its Undo is not ours
    std::vector<uint32_t> in_its_place(Who who) const; // of choices_: the pieces themselves that are on and have a storage place
    bool own_off_ = false;              // Undo: that is done, and is still a step of its own
    bool off_done_ = false;             // made pieces came off for this: when it fails they go on again
    actions::Reply reply_;
};
} // namespace ace::maker
