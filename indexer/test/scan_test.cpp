// The whole scan against the pretend game. "scan_test <part> <folder>" runs one part, so that parts can run side by side
#include "pretend.hpp"
#include "scan.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>

using namespace pretend;
namespace fs = std::filesystem;
namespace {
int failures = 0, checks = 0;
fs::path root;
void expect(bool good, const std::string& what, bool loud = true)
{
    ++checks;
    failures += !good;
    if (!good || loud) std::cout << (good ? "ok     " : "FAILED ") << what << "\n";
}
std::vector<std::string> lines_of(const fs::path& p, char kind)
{
    std::vector<std::string> out;
    std::ifstream in(p, std::ios::binary);
    for (std::string l; std::getline(in, l);) if (!l.empty() && l[0] == kind && l.ends_with(" .")) out.push_back(l.substr(0, l.size() - 2));
    return out;
}
std::vector<uint32_t> ids_in(const std::string& line, int from)
{
    std::istringstream in(line);
    std::vector<uint32_t> out;
    std::string w;
    for (int i = 0; in >> w; ++i) if (i >= from) out.push_back(static_cast<uint32_t>(std::stoul(w, nullptr, 16)));
    return out;
}

uint32_t word_in(const std::string& line, int at)
{
    std::istringstream in(line);
    std::string w;
    for (int i = 0; i <= at; ++i) in >> w;
    return static_cast<uint32_t>(std::stoul(w, nullptr, 16));
}

struct Run { // one start of the game with the plugin
    World& world;
    fs::path folder;
    std::unique_ptr<Store> store;
    std::unique_ptr<Scan> scan;
    std::string log;
    bool frozen = false;
    Limits limits;
    Run(World& w, fs::path f, Limits l = {}) : world(w), folder(std::move(f)), limits(l)
    {
        store = std::make_unique<Store>(folder, "test-1");
        scan = std::make_unique<Scan>(world, *store, world.data(), limits, [this](const std::string& s) { log += s + "\n"; }, "");
    }
    void tick(int ms = 16) { world.step(ms); if (frozen) world.freeze(true); scan->tick(world.now); if (frozen) world.freeze(false); }
    bool until_idle(int64_t ms = 3'600'000, int each = 16) { for (const int64_t end = world.now + ms; world.now < end;) { tick(each); if (scan->idle() && !scan->held_requests()) { tick(300); return true; } } return false; }
    void quick() { scan->press(Action::Quick); tick(); until_idle(); }
    void full() { scan->press(Action::Full); tick(); until_idle(); }
    std::string text() { tick(300); std::string s; const View v = scan->view(); s = v.status + "\n" + v.progress + "\n"; for (auto& l : v.lines) s += l.text + "\n"; return s; }
    bool says(const char* s) { return text().find(s) != std::string::npos; }
};

std::set<uint32_t> held_homes(const World& w) // a child's piece is in it
{
    std::set<uint32_t> out;
    for (auto& [id, h] : w.homes) for (const uint32_t p : h.pieces) if (std::ranges::find(w.kids, p) != w.kids.end() || (w.pieces.contains(p) && for_a_child(w.pieces.at(p).tags))) out.insert(id);
    return out;
}
// Everything there has to be in the files exactly as the game holds it, and nothing that must not be there
void check_files(const World& w, const fs::path& folder, const std::string& what, const std::set<uint32_t>& without = {})
{
    std::map<uint32_t, std::string> got;
    bool twice_same = true;
    for (auto& l : lines_of(folder / "pieces.txt", 'P')) { const auto id = word_in(l, 2); twice_same = twice_same && !got.contains(id); got[id] = l; }
    const auto closed = w.forbidden(), held = held_homes(w);
    std::set<uint32_t> want, never;
    for (auto& [id, h] : w.homes) if (!closed.contains(id) && !held.contains(id) && !without.contains(id)) for (const uint32_t p : h.pieces) if (w.pieces.contains(p)) want.insert(p);
    for (auto& [id, p] : w.pieces) if (for_a_child(p.tags) || std::ranges::find(w.kids, id) != w.kids.end()) never.insert(id);
    std::size_t missing = 0, wrong = 0, bad = 0;
    for (const uint32_t id : want) if (!got.contains(id)) ++missing; else if (got[id] != to_text(0, w.pieces.at(id))) ++wrong;
    for (auto& [id, _] : got) bad += never.contains(id);
    expect(!missing && !wrong && !bad && twice_same, what + ": " + std::to_string(want.size()) + " pieces, missing " + std::to_string(missing) + ", wrong " + std::to_string(wrong) + ", of children " + std::to_string(bad), true);
    std::map<uint32_t, std::vector<uint32_t>> homes;
    std::set<std::string> outfits, ended;
    for (auto& l : lines_of(folder / "wardrobes.txt", 'W')) homes[word_in(l, 1)] = [&] { auto v = ids_in(l.substr(0, 11) + l.substr(12), 2); return v; }();
    for (auto& l : lines_of(folder / "wardrobes.txt", 'O')) outfits.insert(l);
    std::size_t bad_homes = 0, bad_outfits = 0;
    for (auto& [id, h] : w.homes) {
        if (closed.contains(id) || held.contains(id)) { bad_homes += homes.contains(id); continue; }
        if (without.contains(id)) continue;
        bad_homes += !homes.contains(id) || homes[id] != h.pieces;
        for (auto& o : h.outfits) bad_outfits += !outfits.contains("O " + hex(id) + " " + to_text(o));
    }
    expect(!bad_homes && !bad_outfits, what + ": wardrobes and outfits, wrong " + std::to_string(bad_homes) + " and " + std::to_string(bad_outfits), true);
}
void check_game(World& w, const std::string& what, bool loud = true, int kept = 0) // kept: so many may stay with the game
{
    std::string all;
    for (auto& m : w.mistakes) all += "\n        " + m;
    expect(w.mistakes.empty() && w.open_requests() <= kept && w.requests == w.released + w.thrown_away + w.open_requests() && w.most_at_once <= 2 + kept, what + ": " + std::to_string(w.requests) + " requests, each given back once, at most " + std::to_string(w.most_at_once) + " at a time" + all, loud);
}
fs::path fresh(const std::string& name) { const fs::path p = root / name; fs::remove_all(p); return p; }

void part_whole()
{
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        World w;
        w.random(seed, 60, 12);
        w.build();
        Run r(w, fresh("whole" + std::to_string(seed)));
        r.frozen = seed % 2; // the game's memory can't be written while the plugin works
        expect(!r.scan->view().menu[1].on, "before the quick test there is no full scan", false);
        r.scan->press(Action::Full); r.tick();
        expect(r.scan->idle() && !w.requests, "and pressing it does nothing", false);
        r.quick();
        expect(r.store->quick == "good" && r.says("went as expected"), "quick test: " + r.scan->view().status);
        if (r.store->quick != "good") std::cout << r.log;
        const int after_quick = w.requests;
        r.full();
        expect(r.says("Finished") && w.requests > after_quick, "full scan: " + r.scan->view().status);
        check_game(w, "seed " + std::to_string(seed));
        check_files(w, r.folder, "seed " + std::to_string(seed));
        const auto closed = w.forbidden();
        for (auto& [home, times] : w.asked) expect(!closed.contains(home) && times <= 2, "asked once, and once in the quick test", false);
        expect(r.says("Of your 2 pieces the game showed 1: red hat") && r.says("home-made pants") && r.says("made them with an editor") && r.says(" people, so these can still be in the game"), "the named pieces");
        std::size_t news = 0;
        for (auto& l : lines_of(r.folder / "pieces.txt", 'P')) { const auto d = w.data(); news += !d.is_known(word_in(l, 2)); }
        expect(r.log.find(", new " + std::to_string(news) + ",") != std::string::npos, "counts what nobody knew: " + std::to_string(news));
        for (const uint32_t h : held_homes(w)) if (!closed.contains(h)) expect(r.store->held.contains(h), "a child's piece: held back and named", false);
        const int before = w.requests;
        r.full();
        expect(w.requests == before, "a second scan asks for nothing again");
    }
}

// One piece, read while another thread takes it away, or adds others, at every single step of the read
void read_against_the_other_thread()
{
    int cases = 0, wrong = 0, right = 0;
    for (uint32_t seed = 31; seed <= 33; ++seed) for (const bool take_away : {true, false}) {
        World w;
        w.random(seed, 50, 12);
        w.build();
        w.load_ms = w.gone_ms = 0;
        std::vector<uint32_t> out; // not loaded, with a piece only they have
        for (auto& [id, h] : w.homes) if (!h.resident) out.push_back(id);
        Reader reader(w);
        for (std::size_t n = 0; n + 8 < out.size() && n < 6; ++n) for (int when = 1; when < 80; ++when) {
            const uint32_t home = out[n];
            w.ambient(home, true); w.step(0);
            int at = 0;
            bool done = false;
            for (const uint32_t id : w.homes.at(home).pieces) if (!done && w.pieces.contains(id)) {
                w.read_every = 1;
                w.on_read = [&](World& x) {
                    if (done || ++at != when) return;
                    done = true;
                    if (take_away) x.ambient(home, false); else for (std::size_t i = 1; i <= 8; ++i) x.ambient(out[n + i], true);
                    x.step(0);
                };
                Piece p;
                const Got g = reader.piece(0, id, p);
                w.on_read = nullptr;
                ++cases;
                right += g == Got::Yes;
                wrong += g == Got::Yes && !(p == w.pieces.at(id));
            }
            if (!(take_away && done)) w.ambient(home, false);
            if (!take_away && done) for (std::size_t i = 1; i <= 8; ++i) w.ambient(out[n + i], false);
            w.step(0);
        }
    }
    expect(cases > 1000 && right > 100 && !wrong, "a piece read while it goes or the list grows, at every step: " + std::to_string(cases) + " times, " + std::to_string(right) + " read, wrong " + std::to_string(wrong));
}

// The game stops in the middle of a move, for as long as it likes. Both reads see the same half-moved piece: only the lock tells
void read_in_the_middle_of_a_move()
{
    int cases = 0, right = 0, wrong = 0, children = 0, stuck = 0;
    for (uint32_t seed = 41; seed <= 43; ++seed) {
        World w;
        w.random(seed, 50, 12);
        w.build();
        Reader reader(w);
        std::mt19937 r(seed);
        for (int when = 0; when < 60; ++when) for (const int length : {1, 2, 5, 11, 23, 60, 100'000}) {
            const uint32_t target = w.in_list().back(); // the last one is the one that gets moved
            uint32_t goes = 0;
            int at = 0, begun = 0;
            const auto begin = [&](World& x) { const auto all = x.in_list(); while (!goes) if (const uint32_t id = all[r() % all.size()]; id != target && x.begin_move(id)) goes = id; begun = at; };
            if (!when) begin(w);
            w.read_every = 1;
            w.on_read = [&](World& x) { ++at; if (!goes && at == when) begin(x); else if (goes && at == begun + length) x.end_move(); };
            Piece p;
            const Got g = reader.piece(0, target, p);
            w.on_read = nullptr;
            ++cases;
            right += g == Got::Yes;
            if (g == Got::Yes && !(p == w.pieces.at(target))) { ++wrong; children += for_a_child(w.pieces.at(target).tags) != for_a_child(p.tags); }
            stuck += !when && length == 100'000 && g != Got::Moved;
            w.end_move();
            if (goes) w.add_back(goes);
        }
    }
    expect(cases > 800 && right > 100 && !wrong && !stuck, "a piece read while the game stops in the middle of moving it: " + std::to_string(cases) + " times, " + std::to_string(right) + " read, wrong " + std::to_string(wrong) + ", a child's mark wrong " + std::to_string(children) + ", believed while the lock was held " + std::to_string(stuck));
}

void part_churn()
{
    read_against_the_other_thread();
    read_in_the_middle_of_a_move();
    for (uint32_t seed = 11; seed <= 15; ++seed) {
        World w;
        w.random(seed, 50, 12);
        w.build();
        // other threads: wardrobes of other people come and go in the middle of a read, whenever
        std::mt19937 r(seed);
        std::map<uint32_t, int> mine;
        std::vector<uint32_t> ids;
        for (auto& [id, h] : w.homes) ids.push_back(id);
        w.on_read = [&](World& x) {
            const uint32_t id = ids[r() % ids.size()];
            if (mine[id]) { x.ambient(id, false); mine[id] = 0; } else { x.ambient(id, true); mine[id] = 1; }
            x.step(0);
        };
        w.load_ms = 0; w.gone_ms = 0;
        w.read_every = seed % 2 ? 397 : 1511;
        Run run(w, fresh("churn" + std::to_string(seed)));
        run.quick();
        if (run.store->quick != "good" && run.store->quick != "odd") { run.quick(); }
        run.full();
        for (int i = 0; i < 4 && run.store->failed.size(); ++i) run.full();
        w.on_read = nullptr;
        run.until_idle();
        std::cout << "       " << run.scan->view().status << "\n";
        check_game(w, "moving lists " + std::to_string(seed));
        check_files(w, run.folder, "moving lists " + std::to_string(seed));
    }
    for (uint32_t seed = 21; seed <= 24; ++seed) { // half-changed tables: a number is wrong for the time of a few reads
        World w;
        w.random(seed, 40, 10);
        w.build();
        std::mt19937 r(seed);
        uint64_t at = 0; uint32_t was = 0;
        int pause = 0;
        w.settle = [&] { if (at) { w.poke(at, was); at = 0; } };
        w.on_read = [&](World& x) {
            if (!at && pause++ % 8) return;
            if (at) { x.poke(at, was); at = 0; return; }
            const uint64_t list = x.list_of(0);
            const uint64_t places[]{list + 0x0C, list + 0x08, list + 0x18, list + 0x10, list + 0x20, x.tables().residents, x.tables().residents + 8, x.tables().outfits, list + 0x28};
            at = places[r() % std::size(places)];
            was = x.peek(at);
            x.poke(at, r() % 3 ? static_cast<uint32_t>(r()) : 0);
        };
        w.read_every = 211;
        Run run(w, fresh("half" + std::to_string(seed)));
        run.frozen = true;
        for (int i = 0; i < 12 && run.store->quick != "good" && run.store->quick != "odd"; ++i) run.quick();
        for (int i = 0; i < 25 && !(run.store->complete && run.store->failed.empty() && run.store->lost.empty()); ++i) run.full();
        w.settle();
        w.on_read = nullptr;
        std::cout << "       " << run.scan->view().status << "\n";
        check_game(w, "half-changed tables " + std::to_string(seed));
        // a loaded wardrobe or a piece can be missed when a table was wrong at that moment: what is written has to be right
        std::size_t wrong = 0, all = 0;
        for (auto& l : lines_of(run.folder / "pieces.txt", 'P')) { ++all; const auto id = word_in(l, 2); wrong += !w.pieces.contains(id) || l != to_text(0, w.pieces.at(id)); }
        expect(all > 100 && !wrong, "half-changed tables " + std::to_string(seed) + ": " + std::to_string(all) + " pieces written, wrong " + std::to_string(wrong));
    }
}

void part_natives()
{
    std::vector<uint64_t> all(std::begin(kQuestions), std::end(kQuestions));
    all.insert(all.end(), std::begin(kActions), std::end(kActions));
    for (const uint64_t hash : all) for (const Bad how : {Bad::Silent, Bad::No}) for (const int when : {0, 40, 400}) {
        World w;
        w.random(5, 40, 8);
        w.build();
        const std::string name = hex(hash, 16) + (how == Bad::Silent ? " silent" : " says no") + " from tick " + std::to_string(when);
        Run r(w, fresh("natives"));
        r.quick();
        r.scan->press(Action::Full);
        for (int i = 0; i < when; ++i) r.tick();
        w.bad[hash] = how;
        for (int i = 0; i < 70; ++i) r.tick(); // for a second the last answer still counts
        const int before = w.requests;
        for (int i = 0; i < 4000; ++i) r.tick();
        if (how == Bad::Silent && hash != n::kReleaseRequest && hash != n::kAutosaveQueued) expect(w.requests == before, name + ": no more requests", false);
        if (how == Bad::Silent && hash == n::kReleaseRequest) expect(w.open_requests() <= 2, name + ": not one more while two can't be given back", false);
        w.bad.clear();
        r.until_idle();
        for (int i = 0; i < 3 && !(r.store->complete && r.store->failed.empty() && r.store->lost.empty()); ++i) r.full();
        // when nobody can say whether a save was loaded, a request is not given back: it could be somebody else's by now
        const bool doubt = hash == n::kPlayerPed || hash == n::kPlayerCharacter || hash == n::kLoadingScreen || hash == n::kFadedOut || hash == n::kFadingOut;
        check_game(w, name, false, doubt && r.log.find("are not given back") != std::string::npos ? 2 : 0);
        const std::string problem = std::to_string(w.requests) + " " + r.scan->view().status;
        std::size_t missing = 0;
        const auto closed = w.forbidden(), held = held_homes(w);
        for (auto& [id, h] : w.homes) missing += !closed.contains(id) && !held.contains(id) && !r.store->finished.contains(id);
        expect(!missing, name + ": complete in the end, missing " + std::to_string(missing) + " " + problem, false);
    }
    expect(true, std::to_string(all.size() * 6) + " cases of natives that fail");
}

void part_trouble()
{
    { // refused, never finished, empty, unknown pieces
        World w;
        w.random(7, 90, 10);
        std::vector<uint32_t> open;
        w.build();
        const auto closed = w.forbidden(), held = held_homes(w);
        const auto d = w.data();
        std::set<uint32_t> quick;
        for (auto& q : d.quick) for (auto& p : w.people) if (p.key == q.model) quick.insert(p.home);
        for (auto& p : w.people) if (!closed.contains(p.home) && !held.contains(p.home) && !w.homes.at(p.home).resident && !quick.contains(p.home) && std::ranges::find(open, p.home) == open.end()) open.push_back(p.home);
        w.refuse = {open[2], open[9]};
        w.never_ready = {open[5]};
        w.never_gone = {open[7], open[8]};
        w.homes.at(open[12]).pieces.push_back(0x0BADBAD1);  // in the wardrobe, not in the list of pieces
        w.homes.at(open[14]).pieces.assign(6, 0x0BADBAD2);
        Run r(w, fresh("trouble"));
        r.quick();
        r.full();
        expect(r.store->failed.size() == 4 && r.store->failed.contains(open[2]) && r.store->failed.contains(open[5]) && r.store->failed.contains(open[9]) && r.store->failed.contains(open[14]), "four that can't be read are named: " + r.scan->view().status);
        for (auto& [id, why] : r.store->failed) std::cout << "       " << hex(id) << " " << why << "\n";
        expect(lines_of(r.folder / "wardrobes.txt", 'X').size() == 2 && w.asked[open[12]] == 2, "a piece the game's list lacks is written down as missing, and its wardrobe was read a second time");
        expect(w.asked[open[2]] > 2 && r.log.find("again, one at a time: 4 skipped wardrobes and 1 with missing pieces") != std::string::npos, "the skipped ones get their second try by themselves");
        expect(r.says("Try the skipped") || r.scan->view().menu[1].text.find("skipped") != std::string::npos, "and can be tried again");
        w.refuse.clear(); w.never_ready.clear();
        w.homes.at(open[14]).pieces.assign(1, w.homes.at(open[3]).pieces[0]);
        const auto most = std::exchange(w.most_at_once, 0);
        r.full();
        expect(r.store->failed.empty() && w.most_at_once == 1, "tried again, one at a time: " + r.scan->view().status);
        w.most_at_once = most;
        check_game(w, "refused and never finished");
        const auto finished = r.store->finished;
        expect(r.store->missing() == 1 && r.says("but 1 piece did not come"), "the window says what did not come: " + r.scan->view().status);
        const Store again(r.folder, "test-1");
        expect(again.finished == finished && !finished.empty(), "a wardrobe with a missing piece still counts as read after a restart");
        // one piece's line is gone from the middle, and with it the wardrobes that need it are open again
        std::ifstream in(r.folder / "pieces.txt", std::ios::binary);
        std::string all((std::istreambuf_iterator<char>(in)), {});
        in.close();
        const uint32_t gone = w.homes.at(open[3]).pieces[1];
        const auto at = all.find("P 0 " + [&] { char b[12]; std::snprintf(b, sizeof b, "%x", gone); return std::string(b); }() + " ");
        if (at != std::string::npos) all.erase(at, all.find('\n', at) + 1 - at);
        const fs::path copy = fresh("hole");
        fs::create_directories(copy);
        std::ofstream(copy / "pieces.txt", std::ios::binary) << all;
        fs::copy_file(r.folder / "wardrobes.txt", copy / "wardrobes.txt");
        const Store hole(copy, "test-1");
        expect(at != std::string::npos && !hole.finished.contains(open[3]) && hole.finished.size() < finished.size(), "a lost piece opens its wardrobe again");
    }
    { // everything is refused: five and stop
        World w;
        w.random(8, 40, 8);
        w.build();
        Run r(w, fresh("refused"));
        r.quick();
        for (auto& [id, h] : w.homes) w.refuse.insert(id);
        r.full();
        expect(r.store->failed.size() == 5 && r.says("5 wardrobes in a row"), "all refused: it stops after five");
        w.refuse.clear();
        r.full(); r.full();
        check_files(w, r.folder, "and goes on later");
        check_game(w, "all refused");
    }
    { // the game keeps everything that was loaded: the list fills up
        World w;
        w.random(9, 120, 12);
        w.build();
        for (auto& [id, h] : w.homes) w.never_gone.insert(id);
        Limits l;
        l.growth = 300; l.gone_ms = 200;
        Run r(w, fresh("full"), l);
        const uint32_t start = w.loaded_pieces();
        r.quick();
        expect(r.store->quick == "odd", "wardrobes that stay loaded: the quick test says so");
        r.full();
        expect(r.says("getting full") && w.loaded_pieces() < start + 300 + 60, "the list may not grow without end: from " + std::to_string(start) + " to " + std::to_string(w.loaded_pieces()));
        check_game(w, "full list");
        for (int i = 0; i < 30 && !r.store->complete; ++i) { // the player starts the game again, each time
            World again;
            again.random(9, 120, 12);
            again.build();
            again.never_gone = w.never_gone;
            Run next(again, r.folder, l);
            next.full();
            r.store->complete = next.store->complete;
            check_game(again, "after a restart", false);
        }
        check_files(w, r.folder, "full list, over several starts");
    }
    { // tables that are not what we think: nothing may be asked for
        int refused = 0, cases = 0;
        for (int what = 0; what < 9; ++what) {
            World w;
            w.random(10, 30, 8);
            w.build();
            Run r(w, fresh("strange"));
            const uint64_t list = w.list_of(0), places[]{w.tables().residents, w.tables().residents + 8, w.tables().pieces, w.tables().lists, list + 0x0C, list + 0x10, list + 0x18, list + 0x20, w.tables().residents + 4};
            w.poke(places[what], 0x7654321);
            r.quick();
            ++cases;
            const bool quiet = !w.requests && (r.says("look different") || r.says("too busy"));
            if (!quiet) std::cout << "       case " << what << ": " << r.scan->view().status << " requests " << w.requests << "\n";
            refused += quiet;
        }
        expect(refused == cases, "strange tables: nothing is asked for in " + std::to_string(refused) + " of " + std::to_string(cases));
    }
    { // a child's wardrobe can't be read: then nobody knows what to leave out
        World w;
        w.random(12, 40, 8);
        w.build();
        for (auto& p : w.people) if (p.use == Use::Child) { const uint64_t l = w.outfit_list(p.key); w.poke(l - 8, 0x01020304); break; } // the two answers about it differ now
        Run r(w, fresh("child"));
        r.quick();
        expect(!w.requests && r.says("Nothing was asked for"), "a child's wardrobe that can't be told apart: nothing is asked for");
    }
    { // another plugin, a full disk
        World w;
        w.random(13, 30, 8);
        w.build();
        Run r(w, fresh("other"));
        r.quick();
        r.scan->press(Action::Full);
        for (int i = 0; i < 60; ++i) r.tick();
        r.scan->block("Another plugin.");
        r.until_idle();
        const int before = w.requests;
        r.full();
        expect(w.requests == before && r.says("Another plugin."), "another plugin: stops and stays stopped");
        check_game(w, "another plugin");
        const fs::path file = fresh("nofolder");
        fs::create_directories(file.parent_path());
        std::ofstream(file) << "x";
        Run n(w, file);
        n.quick();
        expect(w.requests == before && n.says("can't write"), "no place to write: nothing is asked for");
        fs::remove(file);
        Store other(fresh("version"), "game-A");
        Store same(root / "version", "game-B");
        expect(same.foreign(), "files of another game version are noticed");
    }
}

void part_pause()
{
    for (const uint64_t hash : {n::kCutscene, n::kMission, n::kInVehicle, n::kDead, n::kSaving, n::kAutosaveQueued, n::kLoadingScreen, n::kFadedOut, n::kFadingOut, n::kSwitching}) {
        const bool save = hash == n::kSaving || hash == n::kAutosaveQueued;
        const bool hard = hash == n::kLoadingScreen || hash == n::kFadedOut || hash == n::kFadingOut || hash == n::kSwitching;
        for (const int when : {3, 60, 63, 66, 69, 72, 75, 150}) {
            World w;
            w.random(15, 40, 8);
            w.build();
            Run r(w, fresh("pause"));
            r.quick();
            r.scan->press(Action::Full);
            for (int i = 0; i < when; ++i) r.tick();
            w.flags[hash] = true;
            const int held = w.open_requests(), back = w.released;
            r.tick();
            const int asked = w.requests;
            const uint64_t reads = w.reads;
            for (int i = 0; i < (hash == n::kAutosaveQueued ? 1000 : 2000); ++i) r.tick(); // half a minute
            if (save) expect(w.open_requests() == held && w.released == back, hex(hash, 16) + " from tick " + std::to_string(when) + ": what is open stays open", false);
            expect(w.requests == asked, hex(hash, 16) + " from tick " + std::to_string(when) + ": nothing new is asked for", false);
            if (hard || save) expect(w.reads == reads, hex(hash, 16) + ": and nothing is read", false);
            else expect(!w.open_requests() || when == 3, hex(hash, 16) + ": what was asked for is read and given back", false);
            expect(r.says("goes on by itself") || r.scan->idle(), hex(hash, 16) + " from tick " + std::to_string(when) + ": it says why it waits", false);
            w.flags[hash] = false;
            r.until_idle();
            check_game(w, hex(hash, 16) + " tick " + std::to_string(when), false, hash == n::kLoadingScreen || hash == n::kFadedOut ? 2 : 0);
            expect(r.store->complete && r.store->failed.empty(), hex(hash, 16) + " tick " + std::to_string(when) + ": goes on by itself to the end: " + r.scan->view().status, false);
        }
    }
    { // an autosave that is queued and never comes
        World w;
        w.random(15, 40, 8);
        w.build();
        w.flags[n::kAutosaveQueued] = true;
        Run r(w, fresh("queued"));
        r.quick(); r.full();
        expect(r.store->complete, "an autosave that is queued and never comes doesn't stop the scan for good");
        check_game(w, "queued for good");
    }
    expect(true, "80 pauses");
}

void part_stop(int part) // stop, end or crash at every step, and go on
{
    std::size_t skipped = 0;
    int cases = 0;
    for (int when = part; when < 420; when += 4) {
        for (const int how : {0, 1, 2}) { // 0 stop, 1 the plugin goes, 2 the game crashes
            const fs::path folder = fresh("stop" + std::to_string(part));
            ++cases;
            const std::string name = std::string(how == 0 ? "stop" : how == 1 ? "end" : "crash") + " at tick " + std::to_string(when);
            const auto world = [] { auto w = std::make_unique<World>(); w->random(17, 36, 8); w->build(); return w; };
            auto w = world();
            {
                Run r(*w, folder);
                r.limits.budget_us = 700;
                r.quick();
                r.scan->press(Action::Full);
                for (int i = 0; i < when; ++i) r.tick();
                if (how == 0) {
                    r.scan->press(Action::Stop);
                    r.until_idle();
                    check_game(*w, name, false);
                    if (when) expect(!r.store->complete ? r.says("Stopped") || r.says("Finished") : true, name + ": says so", false);
                } else if (how == 1) {
                    r.scan->shut();
                    expect(w->mistakes.empty() && w->requests - w->released <= 2, name + ": at most two are still held", false);
                } else if (when % 8 == part % 8) { // the crash cuts the last line in two
                    r.store.reset(new Store(root / ("unused" + std::to_string(part)), "test-1"));
                    for (const char* f : {"pieces.txt", "wardrobes.txt"}) { std::error_code e; const auto size = fs::file_size(folder / f, e); if (!e && size > 40) fs::resize_file(folder / f, size - 17, e); }
                }
            }
            auto w2 = world();
            Run r(*w2, folder);
            skipped += r.store->lost.size();
            if (how != 2) expect(r.store->lost.empty(), name + ": nothing is taken for a crash", false);
            else expect(r.store->lost.size() <= 2, name + ": at most two are skipped", false);
            const auto lost = r.store->lost;
            if (!lost.empty()) expect(r.says("skips"), name + ": and named", false);
            bool early = false;
            w2->on_ask = [&](World&, uint32_t id) { early |= lost.contains(id) && r.log.find("again, one at a time") == std::string::npos; };
            r.full();
            expect(!early, name + ": skipped at first", false);
            for (const uint32_t id : lost) expect(r.store->finished.contains(id) || r.store->held.contains(id), name + ": and tried again at the end, by itself", false);
            check_game(*w2, name + ", second start", false);
            const int before = failures;
            const auto closed = w2->forbidden(), held = held_homes(*w2);
            std::map<uint32_t, std::string> got;
            for (auto& l : lines_of(folder / "pieces.txt", 'P')) got[word_in(l, 2)] = l;
            std::size_t missing = 0;
            for (auto& [id, h] : w2->homes) if (!closed.contains(id) && !held.contains(id)) {
                missing += !r.store->finished.contains(id);
                for (const uint32_t p : h.pieces) missing += got[p] != to_text(0, w2->pieces.at(p));
            }
            expect(!missing, name + ": complete after the second start, missing " + std::to_string(missing) + " " + r.scan->view().status, false);
            if (failures > before + 3) { std::cout << r.log; return; }
        }
    }
    expect(true, std::to_string(cases) + " stops, ends and crashes, skipped after crashes " + std::to_string(skipped));
}

// A save is loaded in the middle of the scan, and a passer-by of the new game wears what Ace had just asked for
void part_load()
{
    enum How { Fade, Cut, Flash, Silent, Gap, FadeWhileSaving };
    constexpr const char* names[]{"the screen fades out first", "the loading screen comes at once", "no sign at all but another player", "VISE has no natives for a while", "the ticks stop for a while", "it fades while the game saves"};
    int stolen = 0, kept = 0;
    for (const How how : {Fade, Cut, Flash, Silent, Gap, FadeWhileSaving}) {
        int cases = 0, before = failures, most = 0;
        for (uint32_t seed = 1; seed <= 3; ++seed) for (int after = 0; after < 26; ++after) { // still loading, being read, being given back
            World w;
            w.random(seed, 40, 10);
            w.build();
            Run r(w, fresh("load"));
            r.quick();
            r.scan->press(Action::Full);
            for (int i = 0; i < 500 && w.open().empty(); ++i) r.tick();
            for (int i = 0; i < after; ++i) r.tick();
            const std::string name = std::string(names[how]) + ", seed " + std::to_string(seed) + ", " + std::to_string(after) + " ticks later";
            auto taken = w.open();
            if (how == FadeWhileSaving) { w.flags[n::kSaving] = true; r.tick(); taken = w.open(); }
            if (how == Fade || how == FadeWhileSaving) { w.flags[n::kFadingOut] = true; r.tick(); r.tick(); w.flags[n::kFadingOut] = false; w.flags[n::kFadedOut] = true; r.tick(); }
            if (how == Fade) expect(w.open().empty(), name + ": given back before the load", false);
            most = std::max(most, w.open_requests());
            w.load_a_save();
            for (const uint64_t q : taken) w.street(q);
            w.step(200);
            if (how == Fade || how == Cut || how == FadeWhileSaving) { w.flags[n::kLoadingScreen] = true; for (int i = 0; i < 60; ++i) r.tick(); w.flags.clear(); }
            if (how == Silent) { w.step(5000); r.scan->no_answer(); }
            if (how == Gap) r.tick(9000);
            r.until_idle();
            for (const uint64_t q : taken) { stolen += w.street_has(q) != 1; Wardrobe h; Reader reader(w); stolen += reader.wardrobe(static_cast<uint32_t>(q >> 32), h) != Got::Yes; }
            check_game(w, name, false);
            expect(r.store->complete && r.store->failed.empty() && r.store->lost.empty(), name + ": it goes on to the end: " + r.scan->view().status, false);
            kept += w.open_requests();
            ++cases;
            if (failures > before + 3) { std::cout << r.log; return; }
        }
        expect(failures == before, std::string(names[how]) + ": " + std::to_string(cases) + " times, still asked for when the save was loaded: at most " + std::to_string(most));
    }
    expect(!stolen && !kept, "nobody else lost a wardrobe: " + std::to_string(stolen));
    { // the loading screen comes and goes and nothing is thrown away: each time two stay loaded, and that has an end
        World w;
        w.random(4, 200, 8);
        w.build();
        Run r(w, fresh("often"));
        r.quick();
        r.scan->press(Action::Full);
        for (int n = 0; n < 40 && !(r.scan->idle() && n); ++n) {
            for (int i = 0; i < 75; ++i) r.tick();
            for (int i = 0; i < 500 && !r.scan->held_requests() && !(r.scan->idle() && i > 2); ++i) r.tick();
            w.flags[n::kLoadingScreen] = true; r.tick(); r.tick(); w.flags.clear();
        }
        r.until_idle();
        expect(w.open_requests() <= 12 && w.mistakes.empty() && r.says("loaded too often"), "requests that are not given back have an end: " + std::to_string(w.open_requests()) + ", " + r.scan->view().status);
    }
    { // the player stops the scan while the game saves: given back after the save
        World w;
        w.random(5, 40, 10);
        w.build();
        Run r(w, fresh("stopsave"));
        r.quick();
        r.scan->press(Action::Full);
        for (int i = 0; i < 500 && w.open().empty(); ++i) r.tick();
        r.tick();
        w.flags[n::kSaving] = true;
        r.tick();
        r.scan->press(Action::Stop);
        const int open = w.open_requests();
        for (int i = 0; i < 100; ++i) r.tick();
        expect(open > 0 && w.open_requests() == open && !r.scan->idle(), "stopped while the game saves: nothing is given back yet");
        w.flags.clear();
        r.until_idle();
        check_game(w, "stopped while the game saves");
    }
}

void part_look()
{
    { // wardrobes that must be left out are loaded by the game at every moment of the first look
        int wrong = 0, late = 0, cases = 0, unread = 0;
        for (uint32_t seed = 1; seed <= 5; ++seed) for (int when = 1, over = 0; !over; ++when) { // up to the first request
            World w;
            w.random(seed, 60, 12);
            w.build();
            w.load_ms = when % 3 ? 48 : 0;
            const auto closed = w.forbidden();
            std::set<uint32_t> fine; // what somebody Ace may ask for has, too
            for (auto& [id, h] : w.homes) if (!closed.contains(id)) fine.insert(h.pieces.begin(), h.pieces.end());
            Limits l;
            l.budget_us = 12;
            Run r(w, fresh("late"), l);
            r.scan->press(Action::Quick);
            for (int i = 0; i < when; ++i) r.tick();
            const auto looked = [&] { return r.log.find("loaded pieces looked at, new") != std::string::npos; }; // the list is read to its end
            const bool looking = !looked();
            for (const uint32_t id : closed) if (!w.homes.at(id).resident) w.ambient(id, true);
            for (int i = 0; i < 20'000 && !looked() && !r.scan->idle(); ++i) r.tick();
            unread += !looked();
            cases += looking;
            over = !looking || when > 3000;
            for (auto& p : lines_of(r.folder / "pieces.txt", 'P')) if (word_in(p, 1) == 0 && !fine.contains(word_in(p, 2))) ++wrong;
            late += r.says("too busy");
        }
        expect(cases > 300 && !wrong && !late && !unread, "left-out wardrobes that come during the first look: " + std::to_string(cases) + " moments, pieces of theirs written as something to wear " + std::to_string(wrong) + ", too busy " + std::to_string(late) + ", not finished " + std::to_string(unread));
    }
    { // stopped or closed in the first look: the list of people from before stays
        int bad = 0, cases = 0;
        for (const Action what : {Action::Quick, Action::Full}) for (int when = 1; when < 60; ++when) for (const int how : {0, 1, 2}) {
            World w;
            w.random(3, 40, 8);
            w.build();
            const fs::path folder = fresh("models");
            Limits l;
            l.budget_us = 60;
            { Run r(w, folder, l); r.quick(); }
            const auto before = lines_of(folder / "models.txt", 'M');
            Run r(w, folder, l);
            r.scan->press(what);
            for (int i = 0; i < when; ++i) r.tick();
            if (how == 0) { r.scan->press(Action::Stop); r.tick(); }
            else if (how == 1) { w.flags[n::kCutscene] = false; w.flags[n::kLoadingScreen] = true; r.tick(); } // it starts anew after this
            ++cases;
            bad += before.empty() || lines_of(folder / "models.txt", 'M') != before || lines_of(folder / "models.txt", 'Z').size() != 1;
            w.flags.clear();
        }
        expect(!bad, "the first look ends early " + std::to_string(cases) + " times: the list of people stays whole, except " + std::to_string(bad));
    }
    { // named pieces that are in the game, but not where Ace may read them
        for (const int where : {0, 1, 2, 3, 4}) {
            int64_t second = 0;
            World w;
            w.random(6, 60, 10);
            const uint32_t pants = 0x12345678;
            Piece p = w.pieces.begin()->second;
            p.id = pants; p.tags.clear(); p.link = 0;
            const auto closed = w.forbidden(), held = held_homes(w);
            std::vector<uint32_t> open;
            for (auto& [id, h] : w.homes) if (!closed.contains(id) && !held.contains(id) && !h.resident) open.push_back(id);
            if (where == 0) for (auto& [id, h] : w.homes) if (closed.contains(id)) { h.resident = true; h.pieces.push_back(pants); w.pieces[pants] = p; break; }
            if (where == 1) w.homes.at(open.back()).pieces.push_back(pants);  // named, never given
            if (where == 2) { w.homes.at(open.back()).pieces.push_back(pants); w.on_ask = [&w, p, home = open.back()](World& x, uint32_t id) { if (id == home && x.asked[id] == 2) w.pieces[pants] = p; }; } // it only comes the second time
            if (where == 4) { // and then 0.9 s after the wardrobe
                w.homes.at(open.back()).pieces.push_back(pants);
                w.on_ask = [&second, home = open.back()](World& x, uint32_t id) { if (id == home && x.asked[id] == 2) second = x.now; };
                w.read_every = 5;
                w.on_read = [&second, p](World& x) { if (second && x.now - second > 900) { second = 0; x.come_late(p); } };
            }
            w.build();
            Run r(w, fresh("named"));
            r.quick(); r.full();
            const std::string all = r.text();
            const char* names[]{"with somebody who is left out", "named by a wardrobe, never given", "given only the second time", "nowhere", "given the second time, but late"};
            const bool seen = all.find("In the game, but Ace could not read them: home-made pants.") != std::string::npos, found = all.find("the game showed 2: red hat, home-made pants") != std::string::npos, no = all.find("Not seen: home-made pants.") != std::string::npos && all.find("Or somebody made them with an editor.") != std::string::npos;
            expect(r.store->complete && seen == (where < 2) && found == (where == 2 || where == 4) && no == (where == 3), std::string("a named piece ") + names[where] + ": the window says so");
            if (where == 0) { // an ordinary piece: another wardrobe that has it stays free
                bool n = false, k = false;
                for (auto& l : lines_of(r.folder / "pieces.txt", 'N')) n |= word_in(l, 1) == pants;
                for (auto& l : lines_of(r.folder / "pieces.txt", 'K')) k |= word_in(l, 1) == pants;
                expect(n && !k, "in the files it is not marked as made for a child");
            }
            expect((all.find("1 piece did not come") != std::string::npos) == (where == 1), "and what did not come at all");
            const Store again(r.folder, "test-1");
            expect(again.outside.contains(pants) == (where != 3) && again.missing() == (where == 1) && again.finished == r.store->finished, "and it is the same after a restart");
        }
    }
    { // pieces whose template is not loaded: nothing on them says for whom they are, but our list knows the template as a child's
        World w;
        w.random(8, 60, 10);
        const auto closed = w.forbidden(), held = held_homes(w);
        uint32_t home = 0;
        for (auto& [id, h] : w.homes) if (!closed.contains(id) && !held.contains(id) && !h.resident) home = id;
        Piece p = w.pieces.begin()->second;
        p.id = 0x0BADF00D; p.link = 0x0C41D000; p.tags.clear();
        w.pieces[p.id] = p;
        w.kids.push_back(p.link);
        w.homes.at(home).pieces.push_back(p.id);
        w.build();
        Run r(w, fresh("template"));
        r.quick(); r.full();
        bool listed = false;
        for (auto& l : lines_of(r.folder / "pieces.txt", 'P')) listed |= word_in(l, 2) == p.id;
        expect(r.store->complete && r.store->held.contains(home) && !listed, "a piece made from a child's template that is not loaded: its wardrobe is held back");
        expect(r.log.find("outfits in the game's list now: ") != std::string::npos && r.log.find("room for outfits: at the start ") != std::string::npos && r.log.find(", most seen ") != std::string::npos, "the log has the room of the list of outfits");
    }
    for (const int kind : {0, 1, 2, 3}) { // a placeholder tagged for a child: empty, with a shape, with a template, empty but not on our list
        World w;
        w.random(8, 60, 10);
        const auto closed = w.forbidden(), held = held_homes(w);
        uint32_t home = 0;
        for (auto& [id, h] : w.homes) if (!closed.contains(id) && !held.contains(id) && !h.resident) home = id;
        const std::vector<uint32_t> others = w.homes.at(home).pieces;
        Piece p;
        p.id = 0x0BADF00D; p.tags = {{kPedType, {kInfant}}}; p.versions.push_back({}); p.versions[0].id = 0x44e21c90;
        if (kind == 1) p.versions[0].files[0] = 0x123456789ull;
        if (kind == 2) p.link = w.pieces.begin()->first;
        w.pieces[p.id] = p;
        w.kids.push_back(p.id);
        if (kind != 3) w.blank = {p.id};
        w.homes.at(home).pieces.push_back(p.id);
        w.build();
        Run r(w, fresh("blank"));
        r.quick(); r.full();
        std::set<uint32_t> listed;
        for (auto& l : lines_of(r.folder / "pieces.txt", 'P')) listed.insert(word_in(l, 2));
        const bool all = std::ranges::all_of(others, [&](uint32_t x) { return !w.pieces.contains(x) || listed.contains(x); });
        const char* names[]{"empty: the wardrobe is read", "with a shape: held back", "with a template: held back", "not on our list: held back"};
        expect(r.store->complete && !listed.contains(p.id) && r.store->held.contains(home) == (kind != 0) && (kind != 0 || all), std::string("a placeholder tagged for a child, never listed, ") + names[kind]);
        check_game(w, "a placeholder", false);
    }
    { // one wardrobe closes the game each time
        const fs::path folder = fresh("crash");
        uint32_t evil = 0;
        int starts = 0, times = 0;
        std::string last;
        for (; starts < 8; ++starts) {
            World w;
            w.random(7, 40, 8);
            w.build();
            bool down = false;
            if (!evil) { const auto closed = w.forbidden(), held = held_homes(w); const auto d = w.data(); for (auto& p : w.people) if (!closed.contains(p.home) && !held.contains(p.home) && !w.homes.at(p.home).resident && std::ranges::none_of(d.quick, [&](auto& q) { return std::ranges::find(w.people, q.model, &Person::key)->home == p.home; })) evil = p.home; }
            w.on_ask = [&](World&, uint32_t id) { if (id == evil) { down = true; ++times; } };
            Run r(w, folder);
            if (r.store->quick.empty()) r.quick();
            r.scan->press(Action::Full);
            for (int i = 0; i < 40'000 && !down; ++i) { r.tick(); if (r.scan->idle() && !r.scan->held_requests()) break; }
            if (down) continue;
            last = r.text();
            check_game(w, "a wardrobe that closes the game", false);
            break;
        }
        expect(times == 2 && starts == 2 && last.find("1 wardrobe could not be read") != std::string::npos && last.find(hex(evil)) != std::string::npos, "a wardrobe that closes the game is tried twice, then left alone and named: " + std::to_string(times) + " times, " + std::to_string(starts) + " restarts: " + last.substr(0, 90));
    }
}

void part_many() // as many as the real game has
{
    World w;
    w.random(31, 2400, 16);
    w.load_ms = 260;
    w.build();
    w.real_clock = true;
    Run r(w, fresh("many"));
    r.quick();
    r.scan->press(Action::Full);
    double sum = 0, worst = 0;
    int ticks = 0;
    const int64_t begin = w.now;
    std::string half;
    for (; !(r.scan->idle() && ticks > 5); ++ticks) {
        w.step(16);
        const auto a = std::chrono::steady_clock::now();
        r.scan->tick(w.now);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
        sum += ms; worst = std::max(worst, ms);
        if (half.empty() && r.scan->view().progress.find("Time left") != std::string::npos) half = r.scan->view().progress;
        if (ticks > 2'000'000) break;
    }
    r.tick(300);
    expect(r.store->complete, r.scan->view().status);
    check_game(w, "many");
    check_files(w, r.folder, "many");
    uint64_t bytes = 0;
    for (auto& f : fs::directory_iterator(r.folder)) bytes += f.file_size();
    std::cout << "       " << ticks << " ticks, " << (w.now - begin) / 1000 << " s of game time, first guess \"" << half << "\", files " << bytes / 1'000'000 << " MB\n";
    char t[120];
    std::snprintf(t, sizeof t, "own work %.3f ms a tick on average, longest %.1f ms", sum / ticks, worst);
    expect(sum / ticks < 1, t);
}

void part_data(const fs::path& spec) // real pieces: laid out in memory, read back, written. make_defs.py compares with the drawing data
{
    World w;
    std::ifstream in(spec);
    std::string word;
    const auto num = [&] { in >> word; return std::stoull(word, nullptr, 16); };
    const auto n32 = [&] { return static_cast<uint32_t>(num()); };
    const auto tags = [&] { std::vector<Tag> t(num()); for (auto& x : t) { x.key = n32(); x.values.resize(num()); for (auto& v : x.values) v = n32(); } return t; };
    while (in >> word) {
        Piece p;
        p.id = static_cast<uint32_t>(std::stoull(word, nullptr, 16));
        p.link = n32(); p.category = n32(); p.palette = n32();
        for (auto& b : p.bytes) b = static_cast<uint8_t>(num());
        p.number = n32(); p.tags = tags(); p.second = tags();
        p.versions.resize(num());
        for (auto& v : p.versions) {
            v.id = n32(); v.color = n32(); for (auto& f : v.files) f = num(); v.layer = n32();
            v.links.resize(num()); for (auto& x : v.links) x = n32();
            v.masks.resize(num()); for (auto& m : v.masks) { m.key = n32(); for (auto& x : m.data) x = n32(); }
            v.own.resize(num()); for (auto& m : v.own) { m.key = n32(); for (auto& x : m.data) x = n32(); }
            v.more.resize(num()); for (auto& m : v.more) { m.key = n32(); for (auto& x : m.data) x = n32(); }
            v.tags = tags();
        }
        w.pieces.emplace(p.id, std::move(p));
    }
    uint32_t home = 0x1000;
    for (auto at = w.pieces.begin(); at != w.pieces.end();) {
        Home h;
        h.id = ++home;
        for (int i = 0; i < 40 && at != w.pieces.end(); ++i, ++at) h.pieces.push_back(at->first);
        h.outfits.push_back({home + 0x10000, {{h.pieces[0], 0x44e21c90}}});
        Person p; p.key = home * 0x100000001ull; p.home = home; p.name = "p";
        w.people.push_back(p);
        w.homes.emplace(home, std::move(h));
    }
    w.homes.begin()->second.resident = true;
    w.build();
    Run r(w, fresh("data"));
    r.quick();
    r.full();
    expect(r.store->complete && r.store->failed.empty(), r.scan->view().status);
    check_game(w, "real pieces");
    check_files(w, r.folder, "real pieces");
}
} // namespace

int main(int argc, char** argv)
{
    std::cout << std::unitbuf;
    if (argc < 3) return 2;
    const std::string part = argv[1];
    root = argv[2];
    fs::create_directories(root);
    if (part == "whole") part_whole();
    else if (part == "churn") part_churn();
    else if (part == "natives") part_natives();
    else if (part == "trouble") part_trouble();
    else if (part == "pause") part_pause();
    else if (part.starts_with("stop")) part_stop(part[4] - '0');
    else if (part == "load") part_load();
    else if (part == "look") part_look();
    else if (part == "many") part_many();
    else if (part == "data" && argc > 3) part_data(argv[3]);
    else return 2;
    std::cout << part << ": " << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
