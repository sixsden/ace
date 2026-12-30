#include "complete.hpp"
#include <algorithm>
#include <cstring>

namespace ace::maker {
namespace {
constexpr uint32_t kExtrasAt = 0x28, kMasksAt = 0x58, kMoreAt = 0x88, kTagsAt = 0xA0; // where a list begins in a version: its first byte says that it is sorted
template <class T> bool sorted(const std::vector<T>& l) { return std::is_sorted(l.begin(), l.end(), [](const T& a, const T& b) { return a.key < b.key; }); } // the game looks things up by halves (03E49210)
template <class T> bool empty_entry(const std::vector<T>& l) { return std::any_of(l.begin(), l.end(), [](const T& e) { return !e.key; }); }
} // namespace

const Version* version(const Piece& p, uint32_t id) { for (auto& v : p.versions) if (v.id == id) return &v; return nullptr; }
bool odd(const std::vector<Extra>& l) { return std::any_of(l.begin(), l.end(), [](const Extra& e) { return e.kind == 255; }); }

bool complete(Version& v, const std::vector<Piece>& from, std::size_t at, bool own, Gain& added)
{
    const Version was = v;
    std::vector<Tag> tags = v.tags;
    bool extras_done = !v.extras.empty();
    for (std::size_t i = at; i < from.size(); ++i) if (const Version* x = version(from[i], v.id)) {
        const auto take = [&](auto& to, const auto& list, uint32_t where) { if (to.empty() && !list.empty()) { to = list; if (where) std::memcpy(v.raw.bytes.data() + where, x->raw.bytes.data() + where, 8); } };
        for (std::size_t f = 0; f < 4; ++f) if (!v.files[f]) v.files[f] = x->files[f];
        if (!v.layer) v.layer = x->layer;
        if (own && !was.color && x->color) v.color = x->color; // of these the farthest one counts, and today's way does the same
        if (!extras_done && !x->extras.empty()) { // the first list that is not empty, whatever is in it
            extras_done = true;
            if (odd(x->extras)) ++added.left_out; else take(v.extras, x->extras, kExtrasAt);
        }
        take(v.links, x->links, 0);
        take(v.masks, x->masks, kMasksAt);
        take(v.more, x->more, kMoreAt);
        if (tags.empty() && !x->tags.empty()) std::memcpy(v.raw.bytes.data() + kTagsAt, x->raw.bytes.data() + kTagsAt, 8);
        for (auto& t : x->tags) if (std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    }
    if (!sorted(was.tags)) return false;
    std::stable_sort(tags.begin(), tags.end(), [](const Tag& a, const Tag& b) { return a.key < b.key; }); // of two with one key the nearer one stays first
    v.tags = std::move(tags);
    added.masks += v.masks != was.masks;
    added.links += v.links != was.links;
    added.other += v.extras != was.extras || v.more != was.more || v.tags != was.tags;
    return sorted(v.extras) && sorted(v.masks) && sorted(v.more) && !empty_entry(v.masks) && !empty_entry(v.tags);
}
} // namespace ace::maker
