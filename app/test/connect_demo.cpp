// DEMO. Stands in for the real catalog and actions so that the menu can be tested and photographed.
// Nothing here touches a game. The names come from demo-items.tsv; places, looks and codes are invented.
// Custom hashes are checked for real, with ace-hash.bin; only putting them on is invented.
#include "../src/lists.hpp"

#include <algorithm>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <sstream>

namespace ace {
namespace {
struct Lists2 : Lists {
    explicit Lists2(const std::filesystem::path& folder)
    {
        if (index.open((folder / "ace-items.bin").c_str()) != items::Error::none) index_problem = "Demo: ace-items.bin can't be read.";
        if (table.open((folder / "ace-hash.bin").c_str()) != hash::FileError::None) table_problem = "Demo: ace-hash.bin can't be read.";
    }
};
const Lists2& demo_lists(const std::filesystem::path& folder)
{
    static const Lists2 lists(folder);
    return lists;
}
struct Row { Page page; Who who; Item item; std::string kind; };
const std::vector<Row>& rows(const std::filesystem::path& folder)
{
    static std::vector<Row> all;
    static std::once_flag once;
    std::call_once(once, [&] {
        std::ifstream in(folder / "demo-items.tsv");
        for (std::string line; std::getline(in, line);) {
            if (line.empty() || line[0] == '#')
                continue;
            std::stringstream cells(line);
            std::string page, who, label, kind, shape, name;
            std::getline(cells, page, '\t'), std::getline(cells, who, '\t'), std::getline(cells, label, '\t');
            std::getline(cells, kind, '\t'), std::getline(cells, shape, '\t'), std::getline(cells, name, '\t');
            const Saves saves = static_cast<Saves>(std::stoi(label));
            all.push_back({page == "3" ? Page::people : static_cast<Page>(std::stoi(page)), who == "L" ? Who::lucia : Who::jason,
                           {.id = all.size() + 1, .name = name, .shape = shape, .saves = saves, .offers_redraw = name == "Vicki"}, kind});
        }
        all.push_back({Page::clothing, Who::jason, {.id = all.size() + 1, .name = "Coat that can't be saved (demo entry)", .shape = "jacket", .saves = Saves::cannot}, "Jackets"});
        all.push_back({Page::clothing, Who::jason, {.id = all.size() + 1, .name = "Coat with versions (demo entry)", .shape = "jacket", .saves = Saves::should,
                       .versions = {{11, "normal"}, {12, "open"}, {13, ""}}}, "Jackets"});
        all.push_back({Page::people, Who::lucia, {.id = all.size() + 1, .name = "Face only (demo entry)", .shape = "person", .note = "Demo note.",
                       .has = {.body = false, .clothes = false}}, ""});
    });
    return all;
}
const std::vector<Item>& demo_tones(const std::filesystem::path& folder) // their ids come after the rows
{
    static constexpr struct { std::uint32_t kit, rgb; } all[] = {
#include "../src/skin_tones.inc"
    };
    static std::vector<Item> out;
    static std::once_flag once;
    std::call_once(once, [&] {
        for (const auto& t : all) {
            const std::size_t n = out.size();
            out.push_back({.id = rows(folder).size() + 1 + n, .name = "Skin tone " + std::to_string(n + 1), .shape = "drop", .saves = n == 1 ? Saves::itself : n == 40 ? Saves::uses_place : Saves::should, .rgb = t.rgb, .hash = t.kit});
        }
        out[0].saves = Saves::no_way;
        out[0].why = out[0].note = "Demo: this one is made for another body.";
    });
    return out;
}
std::string lower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c += 32;
    return s;
}

class DemoCatalog final : public Catalog {
public:
    explicit DemoCatalog(const std::filesystem::path& folder) : rows_(rows(folder)), lists_(demo_lists(folder)), tones_(demo_tones(folder)) {}
    bool connected(Page page) const override { return page <= Page::tattoos || page == Page::people; }
    std::vector<Kind> kinds(Page page, Who who) override
    {
        std::vector<Kind> out;
        for (const Row& r : rows_)
            if (r.page == page && r.who == who && std::none_of(out.begin(), out.end(), [&](const Kind& k) { return k.name == r.kind; }))
                out.push_back({r.kind});
        return out;
    }
    Found search(const Query& q) override
    {
        const std::vector<Kind> all = kinds(q.page, q.who);
        std::vector<std::string> words;
        std::stringstream in(lower(q.words));
        for (std::string w; in >> w;) words.push_back(w);
        Found out;
        for (const Row& r : rows_) {
            if (r.page != q.page)
                continue;
            const std::string name = lower(r.item.name);
            if (!std::all_of(words.begin(), words.end(), [&](const std::string& w) { return name.find(w) != std::string::npos; }))
                continue;
            if (r.who != q.who)
                out.on_other += !words.empty();
            else if (q.kind < 0 || r.kind == all[static_cast<std::size_t>(q.kind)].name)
                out.items.push_back(r.item.id);
        }
        out.pieces = out.items.size();
        return out;
    }
    std::optional<Item> item(ItemId id) override
    {
        if (!id || id > rows_.size()) return std::nullopt;
        return rows_[id - 1].item;
    }
    HashPage hash_page() override { return ace::hash_page(lists_); }
    HashAnswer check_hash(const HashQuestion& q) override { return ace::check_hash(lists_, q); }
    std::vector<Item> skin_tones(Who) override { return tones_; }
    Saves sliders_label() const override { return Saves::itself; }

private:
    const std::vector<Row>& rows_;
    const Lists2& lists_;
    const std::vector<Item>& tones_;
};

// What the invented characters have on by themselves
std::shared_ptr<const Wearing> demo_wearing(Who who)
{
    static constexpr struct { const char *name, *shape; WearGroup group; Saves saves; const char *label, *note, *why; std::uint32_t hash; } all[] = {
        {"Denim jacket - Blue", "jacket", WearGroup::clothing, Saves::itself, "Saves", "Not put on from Ace's lists.", "", 0x00000101},
        {"Slim jeans - Black", "pants", WearGroup::clothing, Saves::should, "Should save", "Not put on from Ace's lists.", "", 0x00000102},
        {"Steel watch", "watch", WearGroup::clothing, Saves::uses_place, "Saves, has its place", "Not put on from Ace's lists. It is in a saved outfit too.", "", 0x00000103},
        {"Rider boots (demo entry)", "shoe", WearGroup::clothing, Saves::cannot, "Stored, but not complete", "It may not show after the next start of the game. Not put on from Ace's lists.", "", 0x00000104},
        {"Underwear", "briefs", WearGroup::clothing, Saves::itself, "Saves", "Underwear stays on. Pick another one in Clothing. Not put on from Ace's lists.", "Underwear stays on. Pick another one in Clothing.", 0x00000105},
        {"Induction Cut", "hair", WearGroup::face, Saves::itself, "Saves", "Pick another haircut in Hair.", "Pick another haircut in Hair.", 0x00000106},
        {"Brows", "brows", WearGroup::face, Saves::itself, "Saves", "Brows can't be left out. Pick others in Hair.", "Brows can't be left out. Pick others in Hair.", 0x00000107},
        {"Tattoo, right upper arm", "ink", WearGroup::tattoos, Saves::untested, "Untested, has its place", "It comes with this look.", "", 0x00000108},
        {"Head", "person", WearGroup::body, Saves::itself, "Saves", "The head can't come off. Pick another person in People.", "The head can't come off. Pick another person in People.", 0x00000109},
        {"Hands", "person", WearGroup::body, Saves::itself, "Saves", "Hands can't come off. Pick another person in People.", "Hands can't come off. Pick another person in People.", 0x0000010A},
        {"0x12340077", "ink", WearGroup::unknown, Saves::untested, "Untested", "Not put on from Ace's lists. Ace doesn't know what it is.", "", 0x12340077}};
    auto out = std::make_shared<Wearing>();
    out->screen = who == Who::jason;
    for (const auto& a : all)
        out->pieces.push_back({.item = {.id = a.hash | 1ull << 40, .name = a.name, .shape = a.shape, .saves = a.saves, .note = a.note}, .hash = a.hash, .group = a.group, .label = a.label, .off = !*a.why, .why = a.why});
    for (const std::uint32_t h : {0x00000201u, 0x00000202u})
        out->spare.push_back({.piece = {.item = {.id = h | 1ull << 40, .name = h & 1 ? "Straw hat" : "Round glasses", .shape = h & 1 ? "cap" : "glasses", .saves = Saves::uses_place, .note = "Not on now. The game keeps it for the items menu, and it uses 1 storage place."}, .hash = h, .label = "On the wheel", .shows = false, .off = true}, .wheel = true});
    return out;
}

class DemoActions final : public Actions {
public:
    explicit DemoActions(const std::filesystem::path& folder) : rows_(rows(folder)), lists_(demo_lists(folder)), tones_(demo_tones(folder))
    {
        now_.ready = true;
        now_.playing = Who::jason;
        for (Look& l : now_.look) {
            l.known = true;
            static constexpr int part[8] = {60, 35, 80, 50, 70, 45, 25, 90};
            static constexpr int steps[kSliders] = {21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 21, 6, 5, 6, 10, 6, 11, 11, 11, 21, 11, 11, 11};
            for (std::size_t i = 0; i < kSliders; ++i)
                l.sliders[i] = static_cast<std::int8_t>(((steps[i] - 1) * part[i % 8] + 50) / 100);
        }
        for (const Who who : {Who::jason, Who::lucia}) mine(who).wearing = demo_wearing(who);
        now_.look[0].colours = {true, 0x55a08b23, 0x55a08b23, true, true, true, 0x242b967b64e4e425, 1, {}};
        now_.look[1].colours = {true, 0, 0, true, true, true, 0, 1, {}};
        for (const int i : {0, 1, 10, 11, 12}) now_.look[0].places[static_cast<std::size_t>(i)] = true;
        for (const int i : {0, 1}) now_.look[1].places[static_cast<std::size_t>(i)] = true;
    }
    bool connected(Feature f) const override { return f != Feature::export_car; } // one missing on purpose, to see how that looks
    void read(Status& s) override
    {
        s = now_;
        s.can_undo = !undo_.empty();
        for (Look& l : s.look) { // what Ace put on comes on top
            auto all = std::make_shared<Wearing>(*l.wearing);
            const auto add = [&](Item item, std::uint32_t hash, WearGroup group) {
                item.note = "Put on with Ace.";
                item.versions.clear();
                all->pieces.insert(std::find_if(all->pieces.begin(), all->pieces.end(), [&](const WornPiece& p) { return p.group > group; }), {.item = item, .hash = hash, .group = group, .label = "Untested", .by_ace = true, .off = true});
            };
            for (const Worn& w : l.worn) {
                const Row& r = rows_[w.item - 1];
                add(r.item, static_cast<std::uint32_t>(r.item.id), r.page == Page::hair ? WearGroup::face : r.page == Page::tattoos ? WearGroup::tattoos : WearGroup::clothing);
            }
            for (const HashOn& h : l.hashes) add({.id = h.pick.hash | 1ull << 40, .name = h.name, .shape = "ink", .hash = h.pick.hash}, h.pick.hash, WearGroup::unknown);
            l.wearing = std::move(all);
        }
    }
    int places_needed(Who who, ItemId item, const SwapChoice& choice) override
    {
        if (item > rows_.size())
            return tones_[item - rows_.size() - 1].saves == Saves::uses_place && mine(who).colours.tone != tones_[item - rows_.size() - 1].hash ? 1 : 0;
        const Row& r = rows_[item - 1];
        if (r.page == Page::people)
            return choice.clothes ? static_cast<int>(item % 6) + (r.item.offers_redraw ? 30 : 1) : 0;
        const auto& worn = mine(who).worn;
        return r.item.saves == Saves::uses_place && std::none_of(worn.begin(), worn.end(), [&](const Worn& w) { return w.item == item; }) ? 1 : 0;
    }
    int places_needed(Who who, const HashPick& pick) override
    {
        const auto& on = mine(who).hashes;
        return pick.anyway && std::none_of(on.begin(), on.end(), [&](const HashOn& h) { return h.pick.hash == pick.hash; }) ? 1 : 0;
    }
    Reply put_on(Who who, ItemId item, std::uint32_t version) override
    {
        const int need = places_needed(who, item, {});
        return later("Loading it...", [this, who, item, version, need] {
            keep(who);
            Look& l = mine(who);
            const std::string& kind = rows_[item - 1].kind;
            std::erase_if(l.worn, [&](const Worn& w) { return rows_[w.item - 1].kind == kind; });
            l.worn.push_back({item, version});
            take_places(l, need);
            return Reply{Reply::How::done, "Demo: " + rows_[item - 1].item.name + " is on.", {}};
        });
    }
    Reply take_off(Who who, ItemId item) override
    {
        keep(who);
        std::erase_if(mine(who).worn, [&](const Worn& w) { return w.item == item; });
        return {Reply::How::done, "Demo: taken off.", {}};
    }
    Reply swap(Who who, ItemId person, const SwapChoice& choice) override
    {
        const int need = places_needed(who, person, choice), free = static_cast<int>(kPlaces - static_cast<std::size_t>(std::count(mine(who).places.begin(), mine(who).places.end(), true)));
        if (need > free) return {Reply::How::failed, "Demo: not enough room. Nothing was changed.", {}};
        return later("Loading the look...", [this, who, person, need] {
            keep(who);
            Look& l = mine(who);
            l.person = person;
            l.person_name = rows_[person - 1].item.name;
            l.colours.tone = l.colours.normal_tone = 0x20410793;
            l.colours.iris = 0, l.colours.normal_eyes = true;
            take_places(l, need);
            return Reply{Reply::How::done, "Demo: the look is on.", {}};
        });
    }
    Reply put_on_hash(Who who, const HashPick& pick) override
    {
        const int need = places_needed(who, pick);
        return later("Loading it...", [this, who, pick, need] {
            Look& l = mine(who);
            std::vector<hash::Entry> list; // which ones make room is the hash library's rule
            for (const HashOn& h : l.hashes) list.push_back(to_entry(h.pick));
            if (!hash::add(list, to_entry(pick)))
                return Reply{Reply::How::failed, "Demo: 32 hashes are on already. Take one off first.", {}};
            keep(who);
            std::erase_if(l.hashes, [&](const HashOn& h) { return h.pick.hash == pick.hash || std::none_of(list.begin(), list.end(), [&](const hash::Entry& e) { return e.kit == h.pick.hash; }); });
            const HashAnswer known = ace::check_hash(lists_, {who, hash::hex(pick.hash)});
            std::string name = known.name.empty() ? hash::hex(pick.hash) : known.name;
            for (const Choice& v : known.versions)
                if (v.id == pick.version && v.id != swap::kBaseState && !v.name.empty()) name += ", " + v.name;
            l.hashes.push_back({pick, name});
            take_places(l, need);
            return Reply{Reply::How::done, "Demo: the hash is on.", {}};
        });
    }
    Reply take_off_hash(Who who, std::uint32_t hash) override
    {
        keep(who);
        std::erase_if(mine(who).hashes, [&](const HashOn& h) { return h.pick.hash == hash; });
        return {Reply::How::done, "Demo: the hash is off.", {}};
    }
    Reply take_off_any(Who who, std::uint32_t hash) override
    {
        keep(who);
        Look& l = mine(who);
        std::erase_if(l.worn, [&](const Worn& w) { return w.item == hash; });
        std::erase_if(l.hashes, [&](const HashOn& h) { return h.pick.hash == hash; });
        auto left = std::make_shared<Wearing>(*l.wearing);
        std::erase_if(left->pieces, [&](const WornPiece& p) { return p.hash == hash; });
        std::erase_if(left->spare, [&](const SparePiece& s) { return s.piece.hash == hash; });
        l.wearing = std::move(left);
        return {Reply::How::done, "Demo: it is off.", {}};
    }
    Reply spare_off(Who who) override
    {
        yes_.reset();
        return later("One moment...", [this, who] {
            if (!yes_)
                return Reply{Reply::How::asking, "Demo: this frees all places of things that are not on.", {}};
            if (!*yes_)
                return Reply{Reply::How::failed, "Stopped. Nothing was changed.", {}};
            keep(who);
            Look& l = mine(who);
            auto left = std::make_shared<Wearing>(*l.wearing);
            std::erase_if(left->spare, [&](const SparePiece& s) { return s.piece.off; });
            l.wearing = std::move(left);
            return Reply{Reply::How::done, "Demo: the places are free.", {}};
        });
    }
    Reply clothes_off(Who who) override
    {
        yes_.reset();
        return later("One moment...", [this, who] {
            if (!yes_)
                return Reply{Reply::How::asking, "Demo: this takes off all clothes. Underwear stays on.", {}};
            if (!*yes_)
                return Reply{Reply::How::failed, "Stopped. Nothing was changed.", {}};
            keep(who);
            Look& l = mine(who);
            std::erase_if(l.worn, [&](const Worn& w) { return rows_[w.item - 1].page == Page::clothing; });
            auto left = std::make_shared<Wearing>(*l.wearing);
            std::erase_if(left->pieces, [&](const WornPiece& p) { return p.off && p.group == WearGroup::clothing; });
            l.wearing = std::move(left);
            return Reply{Reply::How::done, "Demo: all clothes are off.", {}};
        });
    }
    void answer(bool yes) override { yes_ = yes; }
    Reply own_look(Who who) override
    {
        keep(who);
        mine(who).person.reset();
        mine(who).hashes.clear();
        return {Reply::How::done, "Demo: the own look is back.", {}};
    }
    Reply piercings_out(Who) override { return {Reply::How::done, "Demo: face piercings are out. Hair, make-up and tattoos stay.", {}}; }
    Reply redraw(Who) override { return {Reply::How::done, "Demo: hair and body are drawn again.", {}}; }
    Reply skin_tone(Who who, std::uint32_t kit) override
    {
        return later("One moment...", [this, who, kit] {
            keep(who);
            Look& l = mine(who);
            l.colours.tone = kit ? kit : l.colours.normal_tone;
            take_places(l, kit == tones_[40].hash);
            return Reply{Reply::How::done, "Demo: the skin tone is on.", {}};
        });
    }
    Reply eye_colour(Who who, std::uint64_t picture) override
    {
        return later("One moment...", [this, who, picture] {
            keep(who);
            Look& l = mine(who);
            l.colours.iris = picture ? picture : who == Who::jason ? 0x242b967b64e4e425 : 0;
            l.colours.normal_eyes = !picture;
            take_places(l, picture ? l.colours.eye_places : 0);
            l.colours.eye_places = !picture;
            return Reply{Reply::How::done, "Demo: the eyes have another color.", {}};
        });
    }
    Reply set_slider(Who who, int slider, int step) override
    {
        mine(who).sliders[static_cast<std::size_t>(slider)] = static_cast<std::int8_t>(step);
        return {Reply::How::done, {}, {}};
    }
    Reply undo() override
    {
        if (undo_.empty()) return {Reply::How::failed, "There is nothing to undo.", {}};
        mine(undo_.back().first) = undo_.back().second;
        undo_.pop_back();
        return {Reply::How::done, "Demo: the last change is undone.", {}};
    }
    Reply check_code(Who, std::string_view text) override
    {
        if (text.find("npc.") != std::string_view::npos) {
            Reply r{Reply::How::done, "2 NPC codes.", {}};
            CodeNpc one{"Demo hostess", {}, {{0, "Head, eyes and teeth", {1, 2, 3}, Saves::untested, 2, {}}, {0, "Make-up", {4}, Saves::should, 0, {}}, {1, "Hairstyle", {5}, Saves::untested, 1, {}}}, 4};
            for (std::uint32_t i = 0; i < 24; ++i) one.parts.push_back({i < 14 ? 2 : 3, (i < 14 ? "Body piece " : "Garment ") + std::to_string(i), {10 + i}, i % 2 ? Saves::itself : Saves::untested, i % 6 == 0, i == 3 ? "Ace doesn't know this piece." : ""});
            r.npcs = {one, {"NPC code 7", "This NPC is made for Jason's body. Play as Jason to use the code.", {}, 4}};
            return r;
        }
        if (text.find("SG2-") == std::string_view::npos)
            return {Reply::How::failed, "That isn't a SaveGarage code. They start with SG.", {}};
        return {Reply::How::done, "Demo: this would be an outfit code.", {}};
    }
    Reply give_back(Who who, bool yes) override
    {
        mine(who).offer.clear();
        return {Reply::How::done, yes ? "Demo: the hat is back on." : "Demo: it stays off.", {}};
    }
    Reply import_code(Who who, std::string_view text, bool, const CodeChoice& choice) override
    {
        if (text.find("npc.") != std::string_view::npos) return {Reply::How::done, "Demo: code " + std::to_string(choice.which + 1) + " is on without " + std::to_string(choice.without.size()) + " pieces.", {}};
        if (text.find("OFFER") != std::string_view::npos) mine(who).offer = "Demo: a hat was on when Ace saw this look last. It is still stored. Put it back on?"; // as after a load
        return {Reply::How::done, "Demo: the outfit is on.", {}};
    }
    Reply export_code(Who, CodeKind) override { return {Reply::How::done, "Demo: a made-up code was copied.", "DEMO-NOT-A-REAL-CODE"}; }
    Reply go_on(double seconds) override
    {
        if ((wait_ -= seconds) > 0) return {Reply::How::working, text_, {}};
        return ending_();
    }

private:
    Look& mine(Who w) { return now_.look[static_cast<std::size_t>(w)]; }
    void keep(Who w) { undo_.emplace_back(w, mine(w)); }
    static void take_places(Look& l, int n)
    {
        for (int i = 11; i >= 0 && n > 0; --i)
            if (!l.places[static_cast<std::size_t>(i)]) l.places[static_cast<std::size_t>(i)] = true, --n;
    }
    Reply later(std::string text, std::function<Reply()> ending)
    {
        wait_ = .3;
        text_ = text;
        ending_ = std::move(ending);
        return {Reply::How::working, std::move(text), {}};
    }
    const std::vector<Row>& rows_;
    const Lists2& lists_;
    const std::vector<Item>& tones_;
    Status now_;
    std::vector<std::pair<Who, Look>> undo_;
    std::string text_;
    std::function<Reply()> ending_;
    std::optional<bool> yes_;
    double wait_ = 0;
};
} // namespace

const bool kDemo = true;
std::unique_ptr<Catalog> connect_catalog(const std::filesystem::path& folder) { return std::make_unique<DemoCatalog>(folder); }
std::unique_ptr<Actions> connect_actions(const vise_host_api_v1*, const std::filesystem::path& folder, const ActionOptions&) { return std::make_unique<DemoActions>(folder); }
} // namespace ace
