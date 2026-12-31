#include "under.hpp"
#include "history.hpp"
#include <algorithm>

namespace ace::actions {
using swap::Poll;

int Session::Under::request_wearer(Who who, Kit piece, int attempt)
{
    if (table.is_child(piece.id)) return 0;
    Cursor& c = cursors_[piece.id];
    if (attempt == 0) {
        c = {};
        std::set<std::uint64_t> once;
        const Who other = who == Who::Lucia ? Who::Jason : Who::Lucia;
        for (const Who w : {who, other}) for (const swap::Person* p : swap::people_with_kit(w, piece.id)) if (p->model_key && pieces.offered(*p) && c.from.size() < 12 && once.insert(p->model_key).second) c.from.push_back({p, 0});
        if (const std::int64_t row = index && index->ready() ? index->find(piece.id) : -1; row >= 0) {
            const items::Item item = index->at(static_cast<std::uint32_t>(row));
            std::vector<From> sure, first;
            for (std::uint32_t n = 0; n < item.carrier_count && n < Pieces::kCarriers && sure.size() + first.size() < 24; ++n) {
                const items::Carrier a = index->carrier(static_cast<std::uint32_t>(row), n);
                const swap::Person* p = pieces.to_ask(a.model, item);
                if (!p) continue; // Ace never asks for a model it does not know to be an adult, nor for the head of somebody who is on no page
                if (a.outfit_is == items::OutfitIs::known && a.outfit) sure.push_back({p, a.outfit});
                if (once.insert(a.model).second) first.push_back({p, 0}); // also when an outfit is known: the game lists its others itself, should it refuse this one
            }
            c.from.insert(c.from.begin(), sure.begin(), sure.end()); // an outfit that has brought the piece comes first
            c.from.insert(c.from.end(), first.begin(), first.end());
        }
    }
    // Who has brought it before does it again. Only then the others: many share a hairstyle in the lists, and few of them really bring it
    while (c.again >= 0) { if (const int r = live.ask_bringer(piece.id, c.again)) { ++c.again; return r; } c.again = -1; }
    for (int refused = 0; c.at < c.from.size();) {
        const From& f = c.from[c.at];
        if (!c.open) { c.ways = f.outfit ? std::vector<live::Live::Way>{{f.outfit, false}} : live.ways(*f.person); c.way = 0; c.open = true; }
        while (c.way < c.ways.size()) {
            if (const int r = live.ask(*f.person, c.ways[c.way++])) return r;
            if (++refused == 100) return 0;
        }
        ++c.at;
        c.open = false;
    }
    return 0;
}

void Session::Loader::check()
{
    missing.clear();
    for (const Kit k : want_) if (!game.loaded(k)) missing.push_back(k);
}
void Session::Loader::start(Who who, const KitList& kits, const State& current, const std::vector<std::uint32_t>& losing, std::int64_t now)
{
    not_held.clear();
    who_ = who; want_ = kits; since_ = now;
    sources_.clear(); loose_.clear();
    check();
    for (const Kit k : missing) sources_.push_back({k, 0});
    // "always there" says the game's own mark, and one such piece of clothing was not: somebody is asked for it all the same
    const auto unsure = [&](std::uint32_t k) { const std::int64_t row = game.index && game.index->ready() && !game.table.is_own(who, k) ? game.index->find(k) : -1; if (row < 0) return false; const items::Item i = game.index->at(static_cast<std::uint32_t>(row)); return i.reason == "always_loaded" && i.tab == items::Tab::clothing; };
    const auto lost = [&](std::uint32_t k) { return (holds(losing, k) || std::find(current.places.begin(), current.places.end(), k) == current.places.end()) && (hash::place_need(game.index, game.table, who, k) != hash::Need::No || unsure(k)); };
    for (const Kit k : kits) if (!holds(missing, k.id) && !holds(loose_, k.id) && !held(k.id) && lost(k.id)) { loose_.push_back(k.id); sources_.push_back({k, 0}); }
    first_loose_ = loose_;
}
Session::Loader::Is Session::Loader::tick(std::int64_t now)
{
    check();
    const auto lacks = [&](std::uint32_t k) { return holds(missing, k); };
    const bool late = now - since_ > kAll;
    for (std::size_t i = 0; i < loading_.size() && !(missing.empty() && loose_.empty());) {
        const Poll p = game.poll(loading_[i].request);
        if (p == Poll::Waiting && now - loading_[i].since <= kRequest && !late) { ++i; continue; }
        check();
        Held h{loading_[i].request, {}};
        for (const std::uint32_t k : loading_[i].lacked) if (!lacks(k)) h.pieces.push_back(k);
        const Source s = loading_[i].source;
        loading_.erase(loading_.begin() + static_cast<std::ptrdiff_t>(i));
        const bool loose = holds(loose_, s.piece.id);
        if (loose && p == Poll::Ready && !holds(h.pieces, s.piece.id)) h.pieces.push_back(s.piece.id); // loaded for it: this one may be what holds it
        if (p == Poll::Ready && !h.pieces.empty()) game.came_with(h.request, h.pieces);
        if (p == Poll::Ready && !h.pieces.empty()) held_.push_back(std::move(h)); // a model can have a hundred outfits: keep only what helps
        else { game.release(h.request); check(); }
        if (lacks(s.piece.id) ? s.attempt + 1 < kAttempts : loose && s.attempt + 1 < kLoose) sources_.push_back({s.piece, s.attempt + 1});
        else std::erase(loose_, s.piece.id);
    }
    if (missing.empty() && (loose_.empty() || late)) {
        for (auto& l : loading_) held_.push_back({l.request, std::move(l.lacked)});
        loading_.clear();
        return ready();
    }
    if (!late) {
        while (loading_.size() < kAtOnce && !sources_.empty()) {
            const Source s = sources_.front(); sources_.pop_front();
            if (!lacks(s.piece.id) && !holds(loose_, s.piece.id)) continue;
            if (const int r = game.request_wearer(who_, s.piece, s.attempt)) {
                Loading l{r, now, s, {}};
                for (const Kit k : missing) l.lacked.push_back(k.id);
                loading_.push_back(std::move(l));
            } else std::erase(loose_, s.piece.id); // nobody to ask: what is on the character afterwards decides
        }
        if (!loading_.empty()) return Is::Busy;
        if (missing.empty()) return ready();
    }
    stop();
    return Is::Failed;
}
void Session::Loader::stop()
{
    for (const auto& l : loading_) game.release(l.request);
    loading_.clear(); sources_.clear();
}
void Session::Loader::trim(const std::set<std::uint32_t>& on)
{
    std::erase_if(held_, [&](const Held& h) {
        if (std::any_of(h.pieces.begin(), h.pieces.end(), [&](std::uint32_t k) { return on.contains(k); })) return false;
        game.release(h.request);
        return true;
    });
}
void Session::Loader::release_all() { stop(); trim({}); }

} // namespace ace::actions
