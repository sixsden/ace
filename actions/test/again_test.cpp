// The same person again right after Undo, for everybody on the People page. The pretend game refused about one in seven the second time.
#include "rig.hpp"

void again(Who w, std::size_t slice, std::size_t slices)
{
    std::vector<const Person*> all;
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own) all.push_back(&p);
    int on = 0, twice = 0;
    std::map<std::string, std::string> never; // who can't go on at all, and what Ace says
    for (std::size_t i = slice; i < all.size(); i += slices) {
        const std::string id(all[i]->id);
        Rig r("again-" + std::string(w == Who::Lucia ? "lucia" : "jason") + std::to_string(i), [&](World& g) { g.who = w; });
        r.settle();
        if (!r.s->offered(*all[i])) continue;
        const State first = r.now();
        const auto go = [&] { if (r.s->become(w, id).how != How::Working) return false; if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); } return r.s->reply().how == How::Done; };
        if (!go()) { never[id] = r.s->reply().text; for (const auto& l : r.log) if (l.find("wrong after") != std::string::npos || l.find("would not show") != std::string::npos || l.find("outfit ") == 0 || l.find("job: outfit") != std::string::npos || l.find("store") != std::string::npos || l.find("oops") != std::string::npos) never[id] += "\n      | " + l.substr(0, 300); continue; }
        ++on;
        const State look = r.now();
        r.s->undo(w); r.finish();
        r.alike_now(first, id + ": Undo is exact");
        const bool good = go();
        twice += good;
        r.expect(good, id + ": a second time, right after Undo: " + r.s->reply().text);
        if (good) r.alike_now(look, id + ": the second time as the first");
    }
    std::lock_guard l(out);
    std::cout << (w == Who::Lucia ? "Lucia" : "Jason") << ", slice " << slice << ": " << on << " people on, " << twice << " of them a second time\n";
    for (const auto& [id, why] : never) std::cout << "  never on: " << id << ": " << why << "\n";
}
