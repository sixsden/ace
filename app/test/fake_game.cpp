// A stand-in for the game: VISE's real offline Core drives the real plugin. It scripts mouse and keyboard, reads back
// the text the menu draws, checks that nothing overlaps or sticks out, times the render thread, and takes pictures.
// It proves the menu's own logic. It cannot prove how VODKA, the overlay or the game behave.
#include "harness.hpp"

namespace {
const char* const kTabs[] = {"Clothing", "Patterns", "Hair", "Tattoos", "Nails", "Body", "Other", "People", "Wearing"};
struct Size { int w, h; };
// 31 known pieces for Lucia that go beside the clothes, so none takes the place of another. With the piercings: 32
const char* const kBeside[] = {"0x0273F947", "0x03B4EDFF", "0x03CFAEE5", "0x050A101A", "0x092A9973", "0x00A9327A", "0x0E31CC9F", "0x0F1F8EAD", "0x0FA20E8A", "0x0D3F60B6", "0x15B04DF5", "0x1D02AA31", "0x168E8612", "0x171E9872", "0x1B668B9C", "0x280EF171", "0x1C0A3E3B", "0x313D00A0", "0x3991557A", "0x4394D42D", "0x2FED94F6", "0x4CF9BCAC", "0x32FD7987", "0x332BDE79", "0x5893D237", "0x34B5AF43", "0x66888982", "0x71684DF4", "0x796BDB60", "0x87CBD03D", "0x8F7B1576"};
void enter_hash(Session& s, const char* hash) // by keyboard: into the box, whatever has the focus there, and check it
{
    s.key('A', VISE_KEY_MOD_CTRL);
    s.type(hash);
    s.key(VK_RETURN);
}
std::string soft_line(Session& s, const std::string& begin) // the first text that starts like this
{
    s.frame();
    for (const auto& t : s.soft.texts) if (t.s.starts_with(begin) && t.s.size() > begin.size()) return t.s;
    return {};
}
int count_text(Session& s, const std::string& what) { s.frame(); return static_cast<int>(std::count_if(s.soft.texts.begin(), s.soft.texts.end(), [&](const auto& t) { return t.s == what; })); }
void kind(Session& s, const std::string& what) // it may be behind More
{
    for (int i = 0; i < 6 && !count_text(s, what); ++i) s.click_text("More"), s.frames(3);
    s.click_text(what);
}
int results(Session& s) // the number over the list, -1: none
{
    s.frame();
    for (const auto& t : s.soft.texts)
        if (const auto at = t.s.find(" result"); at != std::string::npos && !t.s.starts_with("Then")) {
            std::string n = t.s.substr(0, at);
            std::erase(n, ',');
            return n.find_first_not_of("0123456789") == std::string::npos ? std::atoi(n.c_str()) : -1;
        }
    return -1;
}
int settled(Session& s) { s.frames(25, 4); return results(s); }
// Colours, filters, the cards with many colours, and the search on all pages: with the real lists, by mouse and by keyboard
void filters(Session& s, const std::filesystem::path& shots)
{
    for (const Size size : {Size{1920, 1080}, {1280, 720}, {3440, 1440}}) {
        const std::string name = std::to_string(size.w) + "x" + std::to_string(size.h), me = name + ", filters: ";
        s.resize(size.w, size.h);
        int bad = 0;
        const auto picture = [&](const char* what) {
            s.point(1120, 20);
            s.frames(10);
            bad += s.crowded(name + " " + what);
            s.shot(shots / ("pages-" + name + "-" + what + ".png"));
        };
        s.click_text("Lucia");
        s.click_text("Clothing");
        const int all = settled(s);
        expect(all == 2924 && !s.shows("Clear all filters"), me + "no filter, no button to clear them");
        s.click_text("Any color");
        expect(s.gets("Pick a color.") && s.shows("Red") && s.shows("Navy") && s.shows("Many colors"), me + "the colours, each with its word");
        picture("colours");
        s.click_text("Red");
        const int red = settled(s);
        expect(red > 0 && red < all && s.shows("Clear all filters") && !s.shows("Pick a color."), me + "red: " + std::to_string(red));
        picture("red");
        s.click_text("Can put on now");
        const int now = settled(s);
        expect(now > 0 && now < red && !s.shows("can't go on now"), me + "that can go on now: " + std::to_string(now));
        s.click_text("Saves for sure");
        const int sure = settled(s);
        expect(sure >= 0 && sure < now, me + "and that save for sure: " + std::to_string(sure));
        kind(s, "Socks");
        expect(settled(s) == 0 && s.shows("Nothing is left") && s.shows("Filters hide it"), me + "nothing left: it says so");
        picture("nothing-left");
        s.click_text("Clear all filters");
        expect(settled(s) == all && !s.shows("Clear all filters"), me + "one press clears them all");
        // which one to take away
        s.click_text("Any color"), s.click_text("Gold"), settled(s);
        kind(s, "Socks"), settled(s);
        if (s.shows("Take away \"Gold\"")) {
            picture("take-one-away");
            s.click_text("Take away \"Gold\"");
            expect(settled(s) > 0, me + "the named filter was the one");
        } else {
            expect(false, me + "no filter is named");
        }
        s.click_text("Clear all filters"), settled(s);

        // one card, many colours
        s.type("backless halterneck mini dress");
        expect(settled(s) > 0 && s.shows(" colors") && s.shows("Color "), me + "a card says how many colours it has");
        picture("family");
        std::string before = soft_line(s, "Color ");
        s.click_text("Next#" + std::to_string(count_text(s, "Next")));
        expect(soft_line(s, "Color ") != before, me + "Next shows another colour: " + before + ", then " + soft_line(s, "Color "));
        s.click_text("Back#" + std::to_string(count_text(s, "Back")));
        expect(soft_line(s, "Color ") == before, me + "and Back the one before");

        // the search looks everywhere
        s.click_text("Tattoos");
        s.type("gold");
        const int gold = settled(s);
        expect(gold > 0 && s.shows("Everything") && s.shows("Hair ") && s.shows("Tattoos ") && s.shows("Body "), me + "a search looks on all pages: " + std::to_string(gold));
        picture("search-everything");
        for (const auto& t : s.soft.texts) if (t.s.starts_with("Clothing ")) { s.click_text(std::string(t.s)); break; }
        const int part = settled(s);
        expect(part > 0 && part < gold, me + "one page of them: " + std::to_string(part));
        s.click_text("Clear all filters");
        expect(settled(s) == gold && s.shows("gold"), me + "cleared: the words stay");
        s.click_text("Clothing");
        s.type("zzzz bikini");
        expect(settled(s) > 0 && s.shows("Nothing has all these words. These are the closest"), me + "nothing fits: the closest, and a line that says so");
        picture("closest");
        // an empty list keeps the keyboard at the search: Enter must not switch the character
        s.click_text("Lucia"), s.click_text("Clothing"), s.click_text("Clothing");
        s.type("bikini");
        const int hers = settled(s);
        s.click_text("Clothing");
        s.type("zzzz");
        expect(settled(s) == 0 && s.shows("Esc clears the search"), me + "nothing is called zzzz");
        s.key(VK_RETURN), s.frames(3), s.key(VK_RETURN), s.frames(3), s.key(VK_RETURN);
        s.key(VK_ESCAPE), settled(s);
        s.type("bikini");
        expect(settled(s) == hers, me + "Enter on an empty list: still Lucia's list, and still typing");
        // after the mouse the arrow keys and Enter are on the cards
        s.click_text("Hair"), settled(s), s.click_text("Hair"), settled(s);
        s.key(VK_RIGHT), s.key(VK_RETURN);
        expect(s.gets("Putting things on isn't connected yet."), me + "a click on a tab, an arrow, Enter: a card");
        // the panel beside the list has the whole name, however long it is
        for (const auto& [id, whole] : {std::pair{"05040263", "Racer jacket (Blacked-out biker costume), style 0, color 2, variant 1"}, {"43ef2ffa", "Mullet, straight (shoulder length), style 5, fringe 2, variant 2"}, {"b01fda7c", "Costume Party / Colossus costume piece (underwear or bikini bottom)"}}) {
            s.click_text("Clothing"), s.click_text("Clothing");
            s.type(id), settled(s);
            std::string panel;
            for (const auto& t : s.soft.texts) if (t.x > static_cast<float>(size.w) * .5f - static_cast<float>(size.h) * 16 / 18 + static_cast<float>(size.h) * 780 / 900) panel += t.s + ' ';
            expect(panel.find(whole) != std::string::npos, me + "a long name is whole: " + panel.substr(0, 90));
            picture((std::string("long-name-") + id).c_str());
        }
        // the words go along, the open page comes first, and People are named
        s.click_text("Clothing"), s.click_text("Clothing");
        s.type("mandy"), settled(s);
        picture("people-hint");
        std::string people;
        for (const auto& t : s.soft.texts) if (t.s.find("Open People") != std::string::npos) people = t.s;
        expect(!people.empty() && s.click_text(people) && settled(s) > 0 && s.shows("Mandy") && s.shows("mandy"), me + "a person's name: one press to People, " + people);
        s.click_text("Clothing"), s.click_text("Clothing");
        s.click_text("Body");
        expect(settled(s) > 0 && s.shows("Heads") && s.shows("Eyes"), me + "the body page");
        s.click_text("Clothing");
        settled(s);
        expect(bad == 0, me + "nothing overlaps");
    }
    // by keyboard alone
    s.resize(1920, 1080);
    s.click_text("Clothing");
    const int all = settled(s);
    const std::string me = "filters by keyboard: ";
    expect(s.tab_to("Can put on now"), me + "Tab reaches the row");
    s.key(VK_RETURN);
    expect(settled(s) < all && s.tab_to("Any color"), me + "Enter switches one on");
    s.key(VK_RETURN);
    expect(s.gets("Pick a color.") && s.tab_to("Blue"), me + "Tab reaches a colour");
    s.key(VK_RETURN);
    const int blue = settled(s);
    expect(blue > 0 && s.shows("Blue"), me + "Enter picks it");
    expect(s.tab_to("Can put on now"), me + "back to the row"); // the colour is just before it
    s.key(VK_TAB, VISE_KEY_MOD_SHIFT), s.key(VK_RETURN);
    expect(s.gets("Pick a color."), me + "the colours open again");
    s.key(VK_ESCAPE);
    expect(!s.shows("Pick a color.") && results(s) == blue, me + "Escape closes them, and the menu stays");
    expect(s.tab_to("Clear all filters"), me + "Tab reaches Clear");
    s.key(VK_RETURN);
    expect(settled(s) == all, me + "and Enter clears");
}
// The hash in the panel, and "Copy hash". The clipboard is the test's own (plugin.cpp), never the one of Windows
void hashes(Session& s, const std::filesystem::path& shots)
{
    void (*busy)(int) = nullptr;
    s.find(busy, "ace_test_clipboard_busy");
    struct Seen { std::string who, tab, about, hash; bool search_only = false; };
    std::vector<Seen> seen;
    for (const Size size : {Size{1920, 1080}, {1280, 720}}) {
        const std::string name = std::to_string(size.w) + "x" + std::to_string(size.h), me = name + ", hash: ";
        s.resize(size.w, size.h);
        int bad = 0;
        const auto fits = [&](const std::string& what, bool shot = false) {
            s.point(1120, 20), s.frames(8);
            bad += s.crowded(name + " " + what);
            if (shot) s.shot(shots / ("hash-" + name + "-" + what + ".png"));
        };
        for (const char* who : {"Jason", "Lucia"})
            for (const char* tab : {"Clothing", "Hair", "Tattoos", "Body", "Other", "People"}) {
                const std::string there = me + who + ", " + tab + ": ";
                s.click_text(who), s.click_text(tab), s.click_text(tab), settled(s);
                int moved = 0;
                std::string last;
                const auto note = [&] { // what is copied is what the panel shows, and the panel shows another one after every step
                    s.frames(6);
                    const std::string hash = s.panel_hash();
                    moved += hash.size() == 10 && hash != last;
                    last = hash;
                    seen.push_back({who, tab, s.about_piece(), hash, s.hash_row().find("for Ace's search only") != std::string::npos});
                };
                note();
                s.click(140, 475), s.key(VK_RIGHT), note(); // from the second card on by keyboard
                s.key(VK_RIGHT), note();
                s.key(VK_DOWN), note();
                s.key(VK_NEXT), settled(s), note();
                expect(moved == 5, there + "another card, another hash: " + std::to_string(moved) + " of 5");
                expect(s.hash_row().starts_with(!strcmp(tab, "People") ? "Face hash 0x" : "Hash 0x"), there + "what it is called: " + s.hash_row());
                s.set_clipboard("before");
                s.click_text("Copy hash");
                expect(s.gets("Copied " + last + ".") && s.copied() == last, there + "copied by mouse: " + s.copied());
                fits(std::string(tab) + "-" + who, true);
            }
        expect(bad == 0, me + "nothing overlaps on any page");

        // a card with many colours: the chosen one counts
        s.click_text("Lucia"), s.click_text("Clothing"), s.click_text("Clothing");
        s.type("backless halterneck mini dress"), settled(s);
        const std::string first = s.panel_hash();
        seen.push_back({"Lucia", "Clothing", s.about_piece(), first});
        s.click_text("Next#" + std::to_string(count_text(s, "Next"))), s.frames(6);
        const std::string second = s.panel_hash();
        seen.push_back({"Lucia", "Clothing", s.about_piece(), second});
        expect(first.size() == 10 && second.size() == 10 && first != second, me + "another color, another hash: " + first + ", " + second);
        s.click_text("Copy hash");
        expect(s.gets("Copied " + second + ".") && s.copied() == second, me + "the one of the color is copied");
        fits("colors", true);

        // Custom hash has no part for eyes: only the search takes that one
        s.click_text("Body"), s.click_text("Body"), settled(s), s.click_text("Eyes"), settled(s);
        expect(s.hash_row().find("for Ace's search only") != std::string::npos, me + "eyes: " + s.hash_row());
        s.click_text("Copy hash");
        expect(s.gets("Paste it in Ace's search. Custom hash can't put it on.") && s.copied() == s.panel_hash(), me + "and the line at the bottom says so too");
        fits("eyes", true);

        // by keyboard alone: Enter on a card is still the big button, and Copy hash comes after it and Undo
        s.click_text("Clothing"), s.click_text("Clothing"), settled(s);
        s.click(140, 475), s.key(VK_RIGHT), s.frames(6);
        const std::string wanted = s.panel_hash();
        s.set_clipboard("before");
        s.key(VK_RETURN);
        expect(s.gets("Putting things on isn't connected yet.") && std::string(s.copied()) == "before", me + "Enter on a card: the big button, nothing copied");
        s.key(VK_TAB);
        const bool by_tab = s.tab_to("Copy hash");
        s.key(VK_RETURN);
        expect(by_tab && s.gets("Copied " + wanted + ".") && s.copied() == wanted, me + "by Tab and Enter: " + s.copied());
        fits("keyboard", true);
        s.key(VK_UP);
        expect(s.focused("Not connected yet"), me + "Up: back on the big button"); // Undo can't be used in this build
        s.set_clipboard("before");
        s.key(VK_DOWN), s.key(VK_SPACE);
        expect(s.gets("Copied " + wanted + ".") && s.copied() == wanted, me + "Down and Space do the same");
        // another program holds the clipboard
        busy(1), s.set_clipboard("before");
        s.key(VK_RETURN);
        expect(s.gets("Nothing was copied: another program is using the clipboard. Try again.") && std::string(s.copied()) == "before" && !s.shows("Copied 0x"), me + "clipboard busy: it says so");
        fits("busy", true);
        busy(0);
        s.key(VK_RETURN);
        expect(s.gets("Copied " + wanted + ".") && s.copied() == wanted, me + "and once more, when it is free again");

        // where there is none
        s.click_text("Clothing"), s.type("zzzz"), settled(s);
        expect(s.shows("Nothing found") && s.hash_row().empty(), me + "nothing found: no hash");
        s.key(VK_ESCAPE);
        s.click_text("Wearing"), s.frames(10), expect(s.hash_row().empty(), me + "Wearing: no hash");
        s.click_text("Body"), s.click_text("Sliders"), s.frames(10);
        expect(s.hash_row().empty() && !s.shows("Copy hash"), me + "sliders: no hash");
        // Custom hash
        s.click_text("People"), s.click_text("Custom hash"), s.frames(10);
        s.click(300, 403), s.key('A', VISE_KEY_MOD_CTRL), s.key(VK_DELETE);
        expect(s.hash_row().empty(), me + "Custom hash, nothing checked: none");
        enter_hash(s, "0x809a989f");
        expect(s.gets("1 of 21") && s.hash_row() == "Hash 0x809A989F Copy hash", me + "Custom hash: the checked one: " + s.hash_row());
        s.click_text("Next#2"), s.frames(6); // the first one is for the slot
        expect(s.hash_row().find("as version 2 of 21 ") != std::string::npos, me + "another version is said beside it: " + s.hash_row());
        s.click_text("Copy hash");
        expect(s.gets("Copied 0x809A989F.") && s.shows("then pick version 2 of 21") && std::string(s.copied()) == "0x809A989F", me + "and only the plain hash is copied");
        fits("custom-version", true);
        s.click(300, 403), enter_hash(s, "0x12345678");
        expect(s.gets("Unknown hash") && s.panel_hash() == "0x12345678", me + "an unknown one too");
        s.click(300, 403), enter_hash(s, "0x00274F50"), s.gets("0x00274F50");
        fits("custom-long");
        for (const char* no : {"0xca9e0ac5", "0xe6334935", "hello there"}) s.click(300, 403), enter_hash(s, no), s.frames(12), expect(s.hash_row().empty(), me + "nothing for " + no);
        for (const char* id : {"05040263", "43ef2ffa", "b01fda7c"}) { // the longest names
            s.click_text("Clothing"), s.click_text("Clothing"), s.type(id), settled(s);
            fits(std::string("long-") + id, true);
        }
        expect(bad == 0, me + "nothing overlaps");
    }
    // Every hash that was shown, pasted into the search: the panel says the same things again. So it was the one of the chosen card
    s.resize(1920, 1080);
    int same = 0, checked = 0;
    for (const Seen& one : seen) {
        s.click_text(one.who), s.click_text(one.tab), s.click_text(one.tab), s.frames(2);
        s.set_clipboard(one.hash.c_str());
        s.click(300, 360), s.key('V', VISE_KEY_MOD_CTRL), s.frames(6), settled(s);
        bool ok = s.about_piece() == one.about && s.panel_hash() == one.hash;
        if (!ok && one.tab == "People") { // two entries can have one face: the whole person, and only the face
            s.click(140, 475);
            for (int i = 1; !ok && i < results(s); ++i) s.key(VK_RIGHT), s.frames(6), ok = s.about_piece() == one.about && s.panel_hash() == one.hash;
        }
        if (!ok) std::printf("     %s %s %s\n       was: %s\n       now: %s\n", one.who.c_str(), one.tab.c_str(), one.hash.c_str(), one.about.c_str(), s.about_piece().c_str());
        same += ok;
        s.click_text(one.who), s.click_text("People"), s.click_text("Custom hash"), s.frames(2);
        s.click(300, 403), s.key('A', VISE_KEY_MOD_CTRL), s.key('V', VISE_KEY_MOD_CTRL), s.frames(6), s.key(VK_RETURN), s.frames(10);
        bool known = false;
        for (int i = 0; i < 60 && !known; ++i) s.frames(1), known = s.panel_hash() == one.hash; // no answer, or "can't go on here": none
        if (known == one.search_only) std::printf("     Custom hash and the panel don't agree about %s (%s, %s): %s\n", one.hash.c_str(), one.who.c_str(), one.tab.c_str(), s.about_piece().c_str());
        checked += known != one.search_only;
    }
    expect(same == static_cast<int>(seen.size()), "pasted into the search, each finds its own card: " + std::to_string(same) + " of " + std::to_string(seen.size()));
    expect(checked == static_cast<int>(seen.size()), "pasted into Custom hash, it takes all but those the panel names: " + std::to_string(checked) + " of " + std::to_string(seen.size()));
}
// The time of every single frame on the drawing thread while somebody opens pages, turns them and types
void quick(Session& s)
{
    LARGE_INTEGER rate, from, to;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&from);
    const ULONG64 ticks = __rdtsc();
    Sleep(200);
    QueryPerformanceCounter(&to);
    const double ms_a_cycle = static_cast<double>(to.QuadPart - from.QuadPart) / static_cast<double>(rate.QuadPart) * 1e3 / static_cast<double>(__rdtsc() - ticks);
    for (const Size size : {Size{1920, 1080}, {3440, 1440}}) {
        s.resize(size.w, size.h);
        for (const char* what : {"opening a page", "turning pages", "typing a letter", "changing colors"}) {
            std::vector<double> clock, work; // by the clock, and the thread's own work: this PC is also busy with other things
            s.click_text("Lucia"), s.click_text("Clothing"), s.frames(40, 4);
            const auto frame = [&](std::uint32_t key) {
                s.tick(16);
                s.soft.begin();
                LARGE_INTEGER a, b;
                ULONG64 c0 = 0, c1 = 0;
                QueryThreadCycleTime(GetCurrentThread(), &c0);
                QueryPerformanceCounter(&a);
                if (key) s.core.dispatch_key(key, true), s.core.dispatch_key(key, false);
                s.core.dispatch_hud(&s.soft.table);
                QueryPerformanceCounter(&b);
                QueryThreadCycleTime(GetCurrentThread(), &c1);
                s.soft.end();
                work.push_back(static_cast<double>(c1 - c0) * ms_a_cycle);
                clock.push_back(static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(rate.QuadPart) * 1e3);
                Sleep(8);
            };
            const std::string_view job = what;
            if (job == "opening a page") {
                for (int round = 0; round < 6; ++round)
                    for (const char* tab : {"Hair", "Tattoos", "Body", "Other", "Clothing"}) {
                        float x = 0, y = 0;
                        s.frame();
                        for (const auto& t : s.soft.texts) if (t.s == tab) { x = t.x + t.w * .5f, y = t.y + t.h * .5f; break; }
                        s.mouse_message(WM_MOUSEMOVE, static_cast<int>(x) - s.mx, static_cast<int>(y) - s.my, 0);
                        s.mx = static_cast<int>(x), s.my = static_cast<int>(y);
                        s.mouse_message(WM_LBUTTONDOWN, 0, 0, 0), frame(0), s.mouse_message(WM_LBUTTONUP, 0, 0, 0);
                        for (int i = 0; i < 12; ++i) frame(0);
                    }
            } else if (job == "turning pages") {
                for (int i = 0; i < 120; ++i) frame(VK_NEXT), frame(0), frame(0);
            } else if (job == "typing a letter") {
                for (int round = 0; round < 12; ++round) {
                    for (const char c : {'B', 'L', 'U', 'E', ' ', 'J', 'A', 'C', 'K', 'E', 'T'}) frame(static_cast<std::uint32_t>(c)), frame(0), frame(0);
                    for (int i = 0; i < 11; ++i) frame(VK_BACK), frame(0);
                }
            } else {
                s.type("tee"), s.frames(20, 4);
                s.tab_to("Next");
                for (int i = 0; i < 150; ++i) frame(VK_RETURN), frame(0);
            }
            const auto tell = [&](std::vector<double>& t) {
                double sum = 0;
                for (const double one : t) sum += one;
                std::sort(t.begin(), t.end());
                return sum / static_cast<double>(t.size());
            };
            const double average = tell(work), by_clock = tell(clock);
            std::printf("time %dx%d %s: %zu frames, own work average %.2f ms, 99%% %.2f, longest %.2f; by the clock %.2f, %.2f, %.2f\n", size.w, size.h, what, work.size(), average, work[work.size() * 99 / 100], work.back(), by_clock, clock[clock.size() * 99 / 100], clock.back());
            expect(average < 2 && work.back() < 10, std::string(what) + ": under 2 ms on average, no frame over 10 ms");
        }
    }
    s.resize(1920, 1080);
}
// A folder with spaces and other letters; damaged and swapped files; unloading and switching while the lists load.
void odd_folders(SoftDraw& soft, const std::filesystem::path& real)
{
    const std::filesystem::path bin = real.parent_path(), odd = bin / "no-data" / L"Ace M\u00FCll \u0416 \u65E5\u672C & (1)";
    const auto fill = [&](const wchar_t* items, const wchar_t* hashes, std::uintmax_t cut) {
        std::filesystem::create_directories(odd);
        const auto replace = std::filesystem::copy_options::overwrite_existing;
        std::filesystem::copy_file(real, odd / "ace-lists.asi", replace);
        std::filesystem::copy_file(bin / items, odd / "ace-items.bin", replace);
        std::filesystem::copy_file(bin / hashes, odd / "ace-hash.bin", replace);
        if (cut) std::filesystem::resize_file(odd / "ace-items.bin", cut);
    };
    soft.size(1920, 1080);
    const struct { const wchar_t *items, *hashes; std::uintmax_t cut; const char* want; } cases[] = {
        {L"ace-items.bin", L"ace-hash.bin", 0, "2Hype Boyz"}, {L"ace-hash.bin", L"ace-items.bin", 0, "ace-items.bin is damaged"},
        {L"ace-items.bin", L"ace-items.bin", 0, "ace-hash.bin is damaged"}, {L"ace-items.bin", L"ace-hash.bin", 2000000, "ace-items.bin is damaged"}};
    for (const auto& c : cases) {
        fill(c.items, c.hashes, c.cut);
        Session s(soft, odd / "ace-lists.asi");
        s.open();
        expect(s.ok && s.gets(c.want), std::string("a folder with spaces and other letters: ") + c.want);
        expect(s.crowded(c.want) == 0, "nothing overlaps there");
        s.plugin.stop();
    }
    fill(L"ace-items.bin", L"ace-hash.bin", 0);
    int right = 0, stopped = 0;
    for (int round = 0; round < 24; ++round) {
        Session s(soft, odd / "ace-lists.asi");
        if (!s.ok) break;
        s.core.dispatch_key(VK_HOME, true), s.core.dispatch_key(VK_HOME, false);
        s.mx = soft.w / 2, s.my = soft.h / 2;
        s.frame();
        for (int i = 0; i < 500 && !s.blocking(); ++i) Sleep(1); // from here on Ace has the mouse
        for (int i = 0; i < round / 2; ++i) s.click_text(i % 2 ? "Jason" : "Lucia"), s.click_text(kTabs[i % 6]), s.type("biker");
        if (round % 2) { // stay: the last choice wins
            s.click_text("Lucia"), s.click_text("Hair"), s.click_text("Clothing"), s.click_text("Clothing");
            right += s.gets("2,924 results, 17,501 pieces");
        }
        s.plugin.stop();
        stopped += soft.canvases.empty();
    }
    expect(right == 12 && stopped == 24, "switching and unloading while the lists load: " + std::to_string(stopped) + " of 24 stopped, " + std::to_string(right) + " of 12 show the last choice");
    std::error_code gone;
    std::filesystem::remove_all(odd, gone);
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 5 && argc != 6) return std::puts("fake_game <ace-demo.asi> <ace-empty.asi> <ace-lists.asi> <folder for pictures> [demo, wearing, empty, pages, hash, real, walk or files]"), 2;
    const std::wstring only = argc > 5 ? argv[5] : L""; // each part takes one to three minutes
    const auto part = [&](const wchar_t* name) { return only.empty() || only == name; };
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
    const std::filesystem::path demo = argv[1], empty = argv[2], real = argv[3], shots = argv[4];
    std::filesystem::create_directories(shots);
    const HMODULE switches = LoadLibraryW((demo.parent_path() / "vise_core.dll").c_str());
    fake_flags = switches ? reinterpret_cast<int (*)(int*)>(reinterpret_cast<void*>(GetProcAddress(switches, "fake_flags"))) : nullptr;
    if (!fake_flags) return std::puts("the fake vise_core.dll is missing"), 2;
    if (!LoadLibraryW((demo.parent_path() / "ViceHook.dll").c_str())) return std::puts("the fake ViceHook.dll is missing"), 2;
    SoftDraw soft;
    soft.size(1920, 1080);

    if (part(L"demo")) {
        Session s(soft, demo);
        expect(s.ok, "the demo plugin starts");
        if (!s.ok) return 1;

        // ---- opening, closing, and giving the controls back ----
        s.frames(5);
        expect(soft.calls == 0 && soft.canvases.empty() && held == 0 && flags() == 0, "closed: draws nothing, makes no canvas, holds nothing back");
        expect(!s.mouse_message(WM_MOUSEMOVE, 5, 5, 0) && !s.mouse_message(WM_LBUTTONDOWN, 0, 0, 0), "closed: the mouse belongs to the game");
        s.open();
        expect(s.shows("Clothing") && s.blocking() && flags() == 3 && held > 0, "Home opens it and holds the game's input back");
        expect(s.mouse_message(WM_MOUSEMOVE, 0, 0, 0) && s.mouse_message(WM_RBUTTONDOWN, 0, 0, 0) && !s.mouse_message(WM_RBUTTONUP, 0, 0, 0), "open: presses are kept, releases still reach the game");
        s.frames(40, 8);
        expect(soft.canvases.size() >= 5 && soft.canvases.size() <= 9, "canvases in use: " + std::to_string(soft.canvases.size()));
        s.focus(0);
        s.frames(40, 8);
        expect(!s.blocking() && flags() == 0 && !s.mouse_message(WM_LBUTTONDOWN, 0, 0, 0), "another window in front: everything is given back");
        s.focus(1);
        s.frames(40, 8);
        expect(s.blocking() && flags() == 3, "back in front: held again");
        Sleep(2300); // no frame and no tick, as after a crash inside a callback
        expect(!s.blocking() && flags() == 0, "the plugin stopped being called: everything is given back without a tick");
        s.frames(40, 8);
        expect(s.blocking(), "called again: held again");
        s.close();
        s.frames(3);
        expect(soft.calls == 0 && soft.canvases.empty() && flags() == 0 && !s.blocking(), "Home closes it: no canvas and no flag is left");
        const int before = held;
        s.frames(5);
        expect(held == before, "closed: no more calls to the game");
        s.core.dispatch_key(VK_HOME, true, VISE_KEY_MOD_REPEAT);
        s.frame();
        expect(soft.calls == 0, "holding Home does not flicker");
        s.open();
        s.key(VK_ESCAPE);
        s.frames(3);
        expect(soft.calls == 0, "Escape closes it");
        s.open();
        s.core.dispatch_key(VK_ESCAPE, true);
        s.frames(3);
        const int still = held;
        s.frame();
        expect(soft.calls == 0 && held > still && flags() == 3, "Escape still down after closing: the game does not see it");
        s.core.dispatch_key(VK_ESCAPE, false);
        s.frames(3);
        const int after = held;
        s.frames(3);
        expect(held == after && flags() == 0, "Escape released: everything is given back");
        s.open();
        s.core.dispatch_key(VK_ESCAPE, true);
        s.frames(3);
        Sleep(1200);
        s.frames(2);
        expect(flags() == 0, "the release of Escape got lost: given back after a second");
        s.core.dispatch_key(VK_ESCAPE, false);

        // ---- no key that Ace takes reaches the game (a call came in while Ace was open, and the up arrow answers calls) ----
        const auto vicehook = [&](const char* f) { return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), f)); };
        const auto vh_tick = reinterpret_cast<void (*)()>(vicehook("fake_vh_tick"));
        const auto vh_block = reinterpret_cast<std::uint32_t (*)(int*)>(vicehook("fake_vh_block"));
        int owners = 0;
        s.frames(3); vh_tick();
        expect(vh_block(&owners) == 0 && owners == 0, "closed: polled keys belong to the game");
        s.open(); s.holds_mouse(); s.frame();
        expect(vh_block(&owners) == 1, "open: polled keys are blocked, and the mouse is left to Ace's own hook");
        vh_tick(); // the runtime clears its block before Ace's tick comes
        expect(vh_block(&owners) == 1 && owners == 1, "and also between the clearing and Ace's tick");
        std::set<std::pair<std::int32_t, std::uint32_t>> seen;
        last_controls = &seen; s.frame(); last_controls = nullptr;
        bool phone = true;
        for (const char* name : {"INPUT_PHONE", "INPUT_SCRIPT_PAD_UP", "INPUT_FRONTEND_UP", "INPUT_GAME_MENU_UP", "INPUT_CELLPHONE_CANCEL", "INPUT_SCRIPT_PAD_DOWN", "INPUT_SCRIPT_RDOWN", "INPUT_SWITCH_CHARACTER", "INPUT_MAP"})
            for (const std::int32_t group : {0, 2}) phone = phone && seen.contains({group, vise::game::joaat32(name)});
        expect(phone, "every name under which the game and its scripts read these keys is off, in both groups");
        s.core.dispatch_key(VK_UP, true); s.frame();
        s.core.dispatch_key(VK_HOME, true); s.core.dispatch_key(VK_HOME, false); s.frames(3); vh_tick();
        expect(soft.calls == 0 && flags() == 3 && vh_block(&owners) == 1, "closed with the up arrow still down: the game does not see it");
        s.core.dispatch_key(VK_UP, false); s.frames(3); vh_tick();
        expect(flags() == 0 && vh_block(&owners) == 0 && owners == 0, "released: everything is given back");
        s.open(); s.holds_mouse();
        s.focus(0); s.frames(40, 8);
        const std::string empty_box = soft.all_text();
        s.core.dispatch_key('Q', true); s.core.dispatch_key('Q', false); s.focus(1); s.frames(40, 8);
        expect(soft.all_text() == empty_box, "while Ace holds nothing back it takes no key either");
        s.close(); s.core.dispatch_key(VK_HOME, false); s.frames(3); vh_tick();
        expect(flags() == 0 && vh_block(&owners) == 0 && owners == 0, "closed: nothing is left");

        // ---- typing ----
        char text[64];
        const auto dead = [&](wchar_t accent, wchar_t letter) { s.dead(accent, letter, text, 64); return std::string(text); };
        expect(dead(L'\u00B4', L'e') == "\xC3\xA9" && dead(L'^', L'a') == "\xC3\xA2" && dead(L'~', L' ') == "~" && dead(L'`', L'x') == "`x", "accent keys join the next letter");
        const auto typed = [&](std::uint32_t vk, std::uint32_t mods, int caps, HKL layout) { s.typed(vk, mods, caps, layout, text, 64); return std::string(text); };
        std::vector<HKL> layouts(32);
        layouts.resize(static_cast<std::size_t>(GetKeyboardLayoutList(32, layouts.data())));
        std::string kinds;
        for (const HKL l : layouts) { // the ones this PC has
            const std::string plain = typed('A', 0, 0, l), shifted = typed('A', VISE_KEY_MOD_SHIFT, 0, l), caps = typed('A', 0, 1, l);
            char id[32];
            std::snprintf(id, sizeof id, " %08llx:", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(l) & 0xFFFFFFFF));
            kinds += id + plain + shifted + caps;
            expect(!plain.empty() && typed('A', VISE_KEY_MOD_CTRL, 0, l).empty() && typed(VK_F5, 0, 0, l).empty() && typed(VK_RETURN, 0, 0, l).empty(), "layout types letters, not shortcuts");
        }
        std::printf("     layouts%s\n", kinds.c_str());

        // ---- using it ----
        s.open();
        expect(s.gets("Adorn Bomber Jacket"), "the list is there");
        expect(s.shows("5 of 23 used"), "storage places are shown");
        s.type("Badges jungle");
        expect(s.gets("1 result") || s.shows("results"), "typing starts a search");
        s.frames(20);
        expect(s.shows("Badges Jungle Jacket") && !s.shows("Adorn"), "the search narrows the list");
        s.key(VK_RETURN);
        s.key(VK_RETURN);
        expect(s.gets("is on.") && s.gets("Take off"), "Enter goes to the list, Enter again puts it on");
        s.key('Z', VISE_KEY_MOD_CTRL);
        expect(s.gets("the last change is undone"), "Ctrl+Z undoes it");
        s.click(300, 360);
        s.key('A', VISE_KEY_MOD_CTRL);
        s.key(VK_BACK);
        s.frames(20);
        expect(s.gets("Adorn Bomber Jacket"), "Ctrl+A and Backspace clear the search");
        s.type("zzzz");
        s.frames(10);
        expect(s.gets("Nothing found"), "no result says so");
        s.click_text("Clothing");
        expect(s.gets("Adorn Bomber Jacket") && !s.shows("zzzz"), "clicking the open tab starts it over");

        s.click_text("Shoes");
        s.frames(20);
        expect(!s.shows("Adorn Bomber Jacket"), "a kind filters the list");
        s.click_text("All");
        expect(s.gets("Adorn Bomber Jacket"), "All shows everything again");
        s.key(VK_TAB), s.key(VK_TAB, VISE_KEY_MOD_SHIFT); // the focus is on the kinds; go to the grid
        s.click(100, 470);
        for (int i = 0; i < 3; ++i) s.key(VK_DOWN);
        expect(s.gets("2 of "), "the arrow keys turn the page");
        s.key(VK_PRIOR);
        expect(s.gets("1 of ") && !s.shows("2 of "), "Page Up turns back");
        s.point(400, 550);
        s.mouse_message(WM_MOUSEWHEEL, 0, 0, -120);
        expect(s.gets("2 of "), "the wheel turns the page");

        // every stop can be reached with Tab: press Enter on each and look at what answers
        s.close();
        s.open(); // starts in the grid
        for (int i = 0; i < 60 && !s.shows("Paste a code first"); ++i) {
            s.key(VK_TAB);
            if (i > 1) s.key(VK_RETURN); // the big button and Undo come first: leave them alone
        }
        expect(s.shows("Paste a code first"), "Tab and Enter alone reach the last button");
        s.click_text("Clothing");
        s.gets("Adorn Bomber Jacket");
        s.frames(60); // the walk may have started a change; let it end

        s.click_text("Copy outfit code");
        expect(s.gets("a made-up code was copied") && std::string(s.copied()) == "DEMO-NOT-A-REAL-CODE", "copy puts the code on the clipboard, then says so");
        expect(!s.shows("Copy car code"), "no button for cars");
        s.click_text("Paste an Ace, SaveGarage or NPC code");
        s.set_clipboard("hello\r\nthere");
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        s.key(VK_RETURN);
        expect(s.gets("That isn't a SaveGarage code"), "a wrong code is refused");
        s.key('A', VISE_KEY_MOD_CTRL);
        s.set_clipboard("SG2-J-DEMO");
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        s.key(VK_RETURN);
        expect(s.gets("Press the arrow again to use it"), "a code is described before it is used");
        s.click(1048, 854);
        expect(s.gets("Demo: the outfit is on."), "the second press uses it");
        s.click(1048, 854);
        expect(s.gets("Paste a code first"), "an empty line explains itself");
        s.set_clipboard(std::string(20000, 'x').c_str());
        s.click_text("Paste an Ace, SaveGarage or NPC code");
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        expect(soft.all_text().size() < 6000, "a huge paste is cut and only its end is drawn");
        s.key('A', VISE_KEY_MOD_CTRL), s.key(VK_DELETE);

        // people
        s.click_text("Lucia");
        s.click_text("People");
        expect(s.gets("Become this person") && s.shows("herself"), "the people page");
        expect(!s.shows("Redraw hair and body"), "no redraw button without the look that needs it");
        s.click_text("Become this person");
        expect(s.gets("Change again") && !s.shows("Don't pick up hats"), "a look goes on, and with room there is no warning about hats");
        s.click_text("Put back her own look");
        expect(s.gets("Lucia looks like") && s.gets("herself"), "and comes off");
        for (const char* t : {"Face and make-up", "Hair", "Body and skin", "Clothes"}) {
            s.frame();
            for (std::size_t i = soft.texts.size(); i-- > 0;) // the last one: "Hair" is also a tab
                if (soft.texts[i].s == t) {
                    s.click(soft.texts[i].x / s.k() + 10, soft.texts[i].y / s.k() + 8);
                    break;
                }
        }
        s.click(900, 620);
        expect(s.gets("Tick at least one thing"), "nothing ticked: explained, nothing sent");
        s.close();
        s.open();
        s.click_text("Lucia");
        s.click_text("People");
        s.type("vicki");
        s.frames(20);
        expect(s.shows("Vicki") && !s.shows("Alicia"), "people can be searched");
        expect(s.gets(", only ") && s.shows("Become this person"), "a look that needs too many places: the number says so");
        s.click(900, 620);
        expect(s.gets("Demo: not enough room."), "and the action says why, not the menu: it knows what can make room");
        s.close();
        s.open();
        s.click_text("Lucia");
        s.click_text("People");
        s.frames(20);
        for (const char c : {'V', 'I', 'C', 'K', 'I'}) s.core.dispatch_key(static_cast<std::uint32_t>(c), true);
        for (int i = 0; i < 100 && (soft.all_text().find("Vicki") == std::string::npos || soft.all_text().find("Alicia") != std::string::npos); ++i) s.frame(8, false);
        s.core.dispatch_key(VK_RETURN, true), s.frame(0, false), s.core.dispatch_key(VK_RETURN, true), s.frame(0, false); // no tick yet: nobody has counted the places
        expect(s.gets("Demo: not enough room.") && !s.shows("Change again"), "pressed before the places were counted: refused all the same");

        // NPC codes: what goes on is ticked by group and by piece
        s.close();
        s.open();
        s.click_text("Lucia");
        s.click_text("People");
        s.frames(20);
        s.set_clipboard("");
        s.click_text("Paste NPC code");
        expect(s.gets("Copy an NPC code first"), "an empty clipboard is explained");
        s.set_clipboard("npc.1=demo|look:1,=12345678:12345678\r\nnpc.7=demo|look:1,=12345678:12345678");
        s.click_text("Paste NPC code");
        expect(s.gets("Demo hostess") && s.shows("Next code (1 of 2)") && s.shows("Head, eyes and teeth") && s.shows("Put on"), "one press pastes the code and shows what is in it");
        expect(s.shows("Face  2 of 2") && s.shows("Hair  1 of 1") && s.shows("Body  13 of 13") && s.shows("Clothes  10 of 10"), "how many of each group are ticked");
        expect(s.shows("needs up to 7 storage places, 4 are free") && s.shows("1 can't go on. Body piece 3: Ace doesn't know this piece."), "the places it needs, and what can't go on");
        s.shot(shots / "1920x1080-npc-code.png");
        s.click_text("Head, eyes and teeth");
        s.frames(3);
        expect(s.shows("Face  1 of 2") && s.shows("needs up to 5 storage places"), "one piece is left out, and the places follow");
        s.click_text("Body  13 of 13");
        s.frames(3);
        expect(s.shows("Body  0 of 13"), "a whole group is left out");
        s.click_text("Body  0 of 13");
        s.frames(3);
        expect(s.shows("Body  13 of 13"), "and is back");
        s.click_text("Body  13 of 13");
        s.click_text("More");
        s.frames(3);
        expect(s.shows("2 of 2") && s.shows("Garment 23") && !s.shows("Hairstyle"), "the other pieces are on the next page");
        s.click_text("Next code (1 of 2)");
        s.frames(3);
        expect(s.shows("NPC code 7") && s.shows("Play as Jason to use the code."), "the other code says why it can't go on");
        s.shot(shots / "1920x1080-npc-code-refused.png");
        s.click_text("Put on");
        s.frames(10);
        expect(s.shows("NPC code 7"), "and its button does nothing");
        s.click_text("Next code (2 of 2)");
        s.frames(3);
        expect(s.shows("Face  1 of 2") && s.shows("Body  0 of 13"), "the ticks of the first code are as they were");
        s.click_text("Put on");
        expect(s.gets("Demo: code 1 is on without 17 pieces."), "only what is ticked goes on");
        s.click_text("Custom hash");
        s.click(300, 403), s.key('A', VISE_KEY_MOD_CTRL), s.key('V', VISE_KEY_MOD_CTRL);
        expect(s.gets("Demo hostess"), "in the hash box it means the same");
        s.click_text("Stop");
        expect(s.gets("Nothing was changed."), "Stop changes nothing");
        s.click_text("Custom hash");
        s.click(300, 403), s.key('A', VISE_KEY_MOD_CTRL), s.key(VK_DELETE);
        s.click(300, 819), s.key('A', VISE_KEY_MOD_CTRL), s.key(VK_DELETE);

        // a question that can wait
        s.click_text("Clothing");
        s.click_text("Paste an Ace, SaveGarage or NPC code");
        s.key('A', VISE_KEY_MOD_CTRL);
        s.set_clipboard("SG2-J-DEMO-OFFER");
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        s.click_text("Jason");
        s.click(1048, 854), s.gets("Press the arrow again to use it"), s.click(1048, 854);
        expect(s.gets("After this load") && s.shows("Put back on") && s.shows("Leave it off"), "an offer takes the place of the list");
        s.shot(shots / "1920x1080-offer.png");
        s.key(VK_ESCAPE);
        expect(s.shows("Clothing") && !s.shows("After this load"), "Escape leaves it for later, and the menu stays open");
        s.close();
        s.core.dispatch_key(VK_HOME, true), s.core.dispatch_key(VK_HOME, false);
        s.mx = soft.w / 2, s.my = soft.h / 2;
        s.frames(3), s.key(VK_RETURN);
        s.frames(60, 8);
        expect(s.shows("After this load") && !s.shows("Demo: the hat"), "it comes back when the menu is opened again, and an Enter that was still going down answers nothing");
        s.click_text("Put back on");
        expect(s.gets("Demo: the hat is back on.") && !s.shows("After this load"), "one press answers it");

        // an id that is on no page
        s.click_text("Clothing");
        s.type("0x809a989f");
        expect(s.gets("Nothing found") && s.gets("Open in Custom hash"), "an id that no page has: a way to the hash page");
        s.shot(shots / "1920x1080-id-not-here.png");
        s.click_text("Lucia");
        s.gets("Open in Custom hash");
        s.click_text("Open in Custom hash");
        const bool checked = s.gets("Body piercings") && s.gets("1 of 21") && s.gets("0x809A989F");
        expect(checked, "it is typed and checked there at once" + (checked ? "" : ". The screen: " + soft.all_text()));
        s.click(300, 403), s.key('A', VISE_KEY_MOD_CTRL), s.key(VK_DELETE);

        // custom hashes. The checking is real, putting them on is the demo's
        s.close();
        s.open();
        s.click_text("Lucia");
        s.click_text("People");
        s.click_text("Custom hash");
        expect(s.gets("Paste a hash, a number or a name") && !s.shows("Alicia"), "the custom hash page");
        s.click(900, 625);
        expect(s.gets("Paste a hash and press Check first."), "nothing checked: the button says what to do");
        s.type("0x809a989f");
        s.click_text("Check");
        expect(s.gets("Body piercings") && s.gets("1 of 21") && s.shows("0x809A989F"), "a known hash: name and versions");
        s.shot(shots / "1920x1080-hash-known.png");
        s.click_text("Beard") ? expect(false, "Lucia has no beard") : expect(true, "Lucia has no beard");
        s.click_text("Put on");
        expect(s.gets("Demo: the hash is on.") && s.gets("On now") && s.shows("Take off"), "a hash goes on by mouse");
        s.click_text("Take off");
        expect(s.gets("Demo: the hash is off.") && !s.shows("On now"), "and comes off");
        s.click_text("Undo");
        expect(s.gets("the last change is undone") && s.gets("On now"), "Undo works for hashes");
        s.click(300, 403);
        enter_hash(s, "0x12345678");
        expect(s.gets("Unknown hash") && s.shows("I know it may not work."), "an unknown hash asks first");
        s.click(900, 625);
        expect(s.gets("Pick where it goes first.") || s.gets("first."), "and nothing happens before that");
        s.click_text("Tattoo");
        s.frames(10);
        s.click(900, 625);
        expect(s.gets("Tick \"Put it on anyway"), "a part alone is not enough");
        s.click_text("Put it on anyway. I know it may not work.");
        s.frames(5);
        s.shot(shots / "1920x1080-hash-unknown.png");
        s.click_text("Put on");
        expect(s.gets("Demo: the hash is on.") && s.gets("On now (2)"), "ticked: it goes on");
        s.click(300, 403);
        enter_hash(s, "0xca9e0ac5");
        expect(s.gets("Ace never puts it on") && !s.shows("I know it may not work."), "a child's piece can't be ticked");
        s.click(300, 403);
        enter_hash(s, "hello there");
        s.frames(10);
        s.click(300, 403);
        s.key('A', VISE_KEY_MOD_CTRL);
        s.set_clipboard("SG2-J-DEMO");
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        s.key(VK_RETURN);
        expect(s.gets("This is a SaveGarage code, not a hash"), "a SaveGarage code in the hash box is explained");
        s.click_text("Paste an Ace, SaveGarage or NPC code");
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        s.key(VK_RETURN);
        expect(s.gets("Press the arrow again to use it"), "the code box still takes codes");
        s.key('A', VISE_KEY_MOD_CTRL), s.key(VK_DELETE);

        // the same by keyboard only, up to 32
        s.close();
        s.open();
        s.click_text("Lucia");
        s.click_text("People");
        s.click_text("Put back her own look");
        s.frames(20);
        s.click_text("Custom hash");
        s.point(1120, 20);
        s.set_clipboard("0x809a989f");
        s.key(VK_TAB); // away from the box: Ctrl+V finds it again
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        s.key(VK_RETURN);
        expect(s.gets("1 of 21"), "Ctrl+V anywhere on the page pastes into the box");
        s.key(VK_RETURN);
        expect(s.gets("On now"), "Enter checks, Enter again puts it on");
        int on = 1;
        for (const char* h : kBeside) {
            s.key(VK_TAB, VISE_KEY_MOD_SHIFT); // off the big button: typing starts in the box from anywhere
            enter_hash(s, h);
            s.gets(std::string("0x") + (h + 2));
            s.frames(6);
            s.key(VK_RETURN);
            on += s.gets("On now (" + std::to_string(on + 1) + ")");
        }
        expect(on == 32, "by keyboard: hashes on: " + std::to_string(on));
        expect(s.crowded("32 hashes") == 0, "32 hashes: nothing overlaps");
        s.shot(shots / "1920x1080-hash-32.png");
        s.key(VK_NEXT);
        expect(s.gets("2 of "), "Page Down turns the list of hashes");
        s.key(VK_PRIOR);
        for (int i = 0; i < 40 && !s.shows("the hash is off"); ++i) { // back from the big button to the rows
            s.key(VK_TAB, VISE_KEY_MOD_SHIFT);
            bool row = false;
            s.frame();
            row = i >= 1;
            if (row) s.key(VK_RETURN);
            s.frames(3);
        }
        int off = 1;
        for (int i = 0; i < 31; ++i) {
            const int left = 31 - i;
            const std::string now = left > 1 ? "On now (" + std::to_string(left) + ")" : "On now";
            if (!s.gets(now)) break;
            s.key(VK_RETURN);
            s.frames(6);
            ++off;
        }
        expect(off == 32 && !s.shows("On now"), "Enter again and again takes all of them off: " + std::to_string(off));
        s.click_text("Jason");
        s.frames(20);
        expect(s.shows("Beard"), "Jason has the beard");

        // versions and people that lack a part
        s.close();
        s.open();
        s.click_text("Clothing");
        s.type("coat with versions");
        expect(s.gets("Version 1 of 3") && s.shows("Should save"), "a piece with versions, and the label Should save");
        s.click_text("Next#2"); // the first one is the pager's
        s.frames(10);
        expect(s.gets("Version 2 of 3: open"), "the next version");
        s.click_text("Put on");
        expect(s.gets("is on.") && s.gets("Take off"), "the picked version goes on");
        s.click_text("Next#2");
        expect(s.gets("Version 3 of 3") && s.gets("Change version"), "another version of what is on");
        expect(s.crowded("versions") == 0, "versions: nothing overlaps");
        s.click_text("People");
        s.click_text("Lucia");
        s.type("face only");
        expect(s.gets("Body and skin: not in this look") && s.gets("Clothes: not in this look"), "a look without a body says so");

        // body
        s.click_text("Jason");
        s.click_text("Body");
        s.click_text("Sliders");
        s.click_text("Next");
        expect(s.gets("2 of 2") && s.shows("Breasts: spacing"), "all 35 sliders, on two pages");
        s.click_text("Back");
        s.click(268, 392); // the middle of a track
        s.key(VK_RIGHT);
        s.frames(5);
        expect(s.shows("Weight: belly"), "sliders move");

        // skin tone and eye color: squares and dots, by mouse, wheel and keys
        s.click_text("Colors");
        s.frames(5);
        expect(s.shows("Skin tone") && s.shows("Eye color") && s.shows("Normal tone (5)") && s.shows("It is on") && s.shows("0x55A08B23"), "Colors opens with what is on");
        s.click(148, 467); // the second one in the second row
        s.frames(3);
        expect(s.shows("Skin tone 13") && s.shows("Should save") && s.shows("Put on") && s.shows("Copy hash"), "a click chooses a skin tone, and nothing more");
        s.click(148, 467), s.click(148, 467);
        expect(s.gets("Demo: the skin tone is on.") && s.gets("It is on"), "a double click puts it on");
        s.key(VK_RIGHT), s.key(VK_DOWN), s.key(VK_LEFT), s.key(VK_LEFT), s.key(VK_UP);
        s.frames(3);
        expect(s.shows("Skin tone 12") && s.shows("Put on"), "the arrow keys move");
        s.key(VK_RETURN);
        s.frames(40);
        expect(s.gets("It is on"), "Enter puts it on");
        s.key(VK_UP), s.key(VK_UP);
        s.frames(3);
        expect(s.shows("Normal tone (5)") && s.gets("Put on"), "up to the normal one");
        s.key(VK_RETURN);
        s.frames(40);
        expect(s.gets("It is on"), "and the normal one goes on");
        for (int i = 0; i < 6; ++i) s.key(VK_DOWN);
        s.frames(3);
        expect(s.shows("Honey") && s.shows("needs 1") + s.shows("5 used, this needs 1") > 0 && !s.shows("Copy hash"), "down into the eyes");
        s.key(VK_RETURN);
        expect(s.gets("Demo: the eyes have another color.") && s.gets("It is on"), "Enter puts the eyes on");
        s.point(422, 689), s.mouse_message(WM_MOUSEWHEEL, 0, 0, -120);
        s.frames(3);
        expect(s.shows("Brown"), "the wheel goes to the next one");
        s.click(422, 689);
        s.frames(3);
        expect(s.shows("Should save") && s.shows("Blue") && s.shows("Another color stays"), "a click picks a color");
        s.click_text("Put on");
        expect(s.gets("It is on"), "and the big button");
        s.key('Z', VISE_KEY_MOD_CTRL);
        s.frames(20);
        expect(s.gets("Put on"), "Undo takes it back");
        s.click(72, 409);
        s.frames(3);
        expect(s.shows("Demo: this one is made") && s.shows("Can't put on"), "one that is not for this body says so");
        s.click_text("Put on");
        s.frames(30);
        expect(!s.shows("Demo: the skin tone is on."), "and does not go on");
        s.click_text("Pieces");
        s.click_text("Colors");
        s.key(VK_TAB);
        s.frames(3);
        expect(s.shows("Normal eyes") || s.shows("Honey"), "Tab goes from the skin to the eyes");
        s.close();

        // ---- the pictures, and the crowding check ----
        for (const Size size : {Size{1920, 1080}, {1280, 720}, {3440, 1440}, {2560, 1440}, {3840, 2160}, {1920, 1200}, {1366, 768}, {5120, 1440}, {5120, 2880}}) {
            const std::string name = std::to_string(size.w) + "x" + std::to_string(size.h);
            const bool pictures = size.w == 1920 && size.h == 1080 || size.w == 1280 || size.w == 3440;
            soft.night = true;
            s.close();
            soft.size(size.w, size.h);
            s.open();
            int bad = 0;
            for (const char* tab : kTabs) {
                s.click_text(tab);
                s.point(1120, 20);
                s.frames(25);
                bad += s.crowded(name + " " + tab);
                if (pictures) s.shot(shots / (name + "-" + tab + ".png"));
            }
            s.click_text("Body"), s.click_text("Sliders");
            s.point(1120, 20);
            s.frames(25);
            bad += s.crowded(name + " Sliders");
            if (pictures) s.shot(shots / (name + "-Sliders.png"));
            s.click_text("Colors");
            s.click(335, 583); // darker, not on
            s.point(1120, 20);
            s.frames(25);
            bad += s.crowded(name + " Colors");
            if (pictures || size.w == 2560) s.shot(shots / (name + "-Colors.png"));
            s.click(180, 689); // eyes nobody has looked at yet
            s.point(1120, 20);
            s.frames(25);
            bad += s.crowded(name + " Colors, eyes");
            if (pictures || size.w == 2560) s.shot(shots / (name + "-Colors-eyes.png"));
            s.click(422, 689);
            s.point(1120, 20);
            s.frames(25);
            bad += s.crowded(name + " Colors, blue eyes");
            if (pictures) s.shot(shots / (name + "-Colors-blue.png"));
            s.click_text("Lucia");
            s.click_text("People");
            s.gets("Become this person");
            s.click_text("Become this person");
            s.gets("Change again");
            s.point(1120, 20);
            bad += s.crowded(name + " People, look on");
            if (pictures) s.shot(shots / (name + "-People-on.png"));
            s.click_text("Put back her own look");
            s.click_text("Custom hash");
            s.type("0x12345678");
            s.key(VK_RETURN);
            s.gets("Unknown hash");
            s.click_text("Clothing#2"); // the chip, not the tab
            s.frames(10);
            s.point(1120, 20);
            bad += s.crowded(name + " Custom hash, unknown");
            if (pictures) s.shot(shots / (name + "-hash-unknown-clothing.png"));
            s.click(300, 403);
            enter_hash(s, "0x809a989f");
            s.gets("1 of 21");
            s.click_text("Put on");
            s.gets("On now");
            s.point(1120, 20);
            bad += s.crowded(name + " Custom hash, on");
            if (pictures) s.shot(shots / (name + "-hash-on.png"));
            s.click_text("Take off");
            s.gets("the hash is off");
            s.click_text("Jason");
            expect(bad == 0, name + ": nothing overlaps, sticks out or covers the character");
            if (!pictures && size.w > 2000) s.shot(shots / (name + "-People.png"));
        }
        s.resize(1920, 1080);
        soft.night = false;
        s.click_text("Clothing");
        s.click(300, 360);
        s.type("jacket");
        s.shot(shots / "1920x1080-day-search.png");
        s.key(VK_RETURN), s.key(VK_RIGHT), s.key(VK_RIGHT);
        s.shot(shots / "1920x1080-day-keyboard.png");
        s.click_text("Body");
        s.click_text("Sliders");
        s.click_text("Next");
        s.shot(shots / "1920x1080-day-Sliders-2.png");
        s.close();
        soft.refuse_canvases = true;
        s.open();
        s.click_text("Clothing");
        s.shot(shots / "1920x1080-day-no-canvases.png");
        expect(soft.canvases.empty() && s.crowded("no canvases") == 0, "without canvases everything is still there in plain text");
        s.close();
        soft.refuse_canvases = false;
        soft.night = true;
        expect(soft.clip_errors == 0, "clip rectangles are always closed");

        // ---- time on the render thread ----
        const double us_a_cycle = [] { // the cycle counter runs at a fixed rate; find it
            LARGE_INTEGER rate, a, b;
            QueryPerformanceFrequency(&rate);
            QueryPerformanceCounter(&a);
            const ULONG64 c = __rdtsc();
            Sleep(200);
            QueryPerformanceCounter(&b);
            return static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(rate.QuadPart) * 1e6 / static_cast<double>(__rdtsc() - c);
        }();
        for (const Size size : {Size{1920, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}})
            for (const char* tab : {"Clothing", "People"}) {
                soft.size(size.w, size.h);
                s.open();
                s.click_text(tab);
                s.frames(60, 8);
                double average = 0, worst = 0;
                s.time(&average, &worst);
                std::uint32_t first = 0, last = 0;
                const double paint0 = s.art(&first);
                soft.flush_seconds = 0;
                soft.bytes = 0;
                std::vector<double> took, cpu;
                const auto start = std::chrono::steady_clock::now();
                LARGE_INTEGER rate, a, b;
                QueryPerformanceFrequency(&rate);
                constexpr int n = 240;
                for (int i = 0; i < n; ++i) {
                    s.core.dispatch(1.0 / 60);
                    soft.begin();
                    ULONG64 c0 = 0, c1 = 0;
                    QueryThreadCycleTime(GetCurrentThread(), &c0);
                    QueryPerformanceCounter(&a);
                    s.core.dispatch_hud(&soft.table);
                    QueryPerformanceCounter(&b);
                    QueryThreadCycleTime(GetCurrentThread(), &c1);
                    soft.end();
                    cpu.push_back(static_cast<double>(c1 - c0) * us_a_cycle);
                    took.push_back(static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(rate.QuadPart) * 1e6);
                    std::this_thread::sleep_until(start + std::chrono::microseconds(16667 * (i + 1)));
                }
                const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                const double paint1 = s.art(&last);
                const double paint = (paint1 - paint0) / std::max(1u, last - first) * 1e3;
                std::sort(took.begin(), took.end());
                std::sort(cpu.begin(), cpu.end());
                double busy = 0;
                for (const double t : cpu) busy += t;
                double sum = 0;
                for (const double t : took) sum += t;
                std::printf("time %4dx%-4d %-8s own work average %4.0f us, 99%% %4.0f us, worst %4.0f us; by the clock %4.0f, %4.0f, %4.0f; VISE's own copy %3.0f us; art %4.1f a second, %.1f ms each on its thread; %zu calls, %.1f MB a second\n",
                            size.w, size.h, tab, busy / n, cpu[n * 99 / 100], cpu.back(), sum / n, took[n * 99 / 100], took.back(), soft.flush_seconds / n * 1e6, (last - first) / wall, paint, soft.calls, static_cast<double>(soft.bytes) / wall / 1e6);
                // Judged by the thread's own work: by the clock it also waits whenever this PC is busy with something else.
                expect(cpu[n * 99 / 100] < 1000, "under 1 ms of work a frame, in 99 of 100 frames");
                s.close();
            }
        {
            LARGE_INTEGER rate, a, b;
            QueryPerformanceFrequency(&rate);
            s.frames(5);
            QueryPerformanceCounter(&a);
            for (int i = 0; i < 100000; ++i) s.core.dispatch_hud(&soft.table);
            QueryPerformanceCounter(&b);
            std::uint32_t f0 = 0, f1 = 0;
            s.art(&f0);
            Sleep(300);
            s.art(&f1);
            std::printf("time closed: %.3f us a frame, VISE's dispatch included\n", static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(rate.QuadPart) / 100000 * 1e6);
            expect(f0 == f1, "closed: the art thread sleeps");
        }

        soft.size(1920, 1080);
        s.open();
        const ULONGLONG opened = GetTickCount64(); // on a busy PC the art thread may come late
        while ((soft.canvases.empty() || flags() != 3) && GetTickCount64() - opened < 8000) s.frame(8);
        std::printf("     first canvas and flags after %llu ms\n", GetTickCount64() - opened);
        expect(!soft.canvases.empty() && flags() == 3, "open again, now unload it like this");
        s.plugin.stop();
        expect(soft.canvases.empty() && flags() == 0, "unloading while open: canvases and flags are gone");
    }

    // ---- the tab "Wearing": everything the character has on ----
    if (part(L"wearing")) {
        Session s(soft, demo);
        soft.size(1920, 1080);
        s.open();
        for (const bool mouse : {true, false}) {
            const std::string me = mouse ? "Wearing, by mouse: " : "Wearing, by keyboard: ";
            const auto find = [&](const char* what) { // by keyboard: up to the search box again, as the ring shows it
                if (mouse) s.click(300, 360); else expect(s.tab_to_search(), me + "Tab reaches the search box");
                s.key('A', VISE_KEY_MOD_CTRL);
                if (*what) s.type(what); else s.key(VK_DELETE);
                s.frames(5);
            };
            const auto says = [&](const char* what) { s.frames(3); std::string all = soft.all_text(); std::replace(all.begin(), all.end(), '\n', ' '); return all.find(what) != std::string::npos; }; // also over the end of a line
            const auto press = [&](const char* button) { if (mouse) s.click_text(button); else s.key(VK_RETURN), s.key(VK_RETURN); s.frames(5); };
            const auto undo = [&] { if (mouse) { s.frame(); const std::string all = soft.all_text(); const auto at = all.find("Undo: "); s.click_text(at == std::string::npos ? "Undo" : all.substr(at, all.find('\n', at) - at)); } else s.key('Z', VISE_KEY_MOD_CTRL); s.frames(5); };
            s.click_text("Wearing");
            expect(s.gets("Denim jacket - Blue") && s.shows(" things on") && s.shows("Clothing (") && s.shows("Hair and face (") && s.shows("Tattoos (") && s.shows("Body (") && s.shows("Unknown ("), me + "everything in five groups, with how many");
            expect(s.shows("This is read from the game, whoever put it on"), me + "and where that comes from");
            find("denim");
            expect(s.gets("1 thing on") && s.lit("Take off"), me + "a jacket can come off");
            press("Take off");
            expect(s.gets("Demo: it is off."), me + "it is off");
            find("");
            expect(s.gets("Slim jeans - Black") && !s.shows("Denim jacket"), me + "and gone from the list");
            undo();
            expect(s.gets("Denim jacket - Blue"), me + "Undo brings it back");
            find("0x12340077");
            expect(s.gets("1 thing on") && says("Ace doesn't know what it is."), me + "an unknown piece is found by its hash");
            find("no such thing");
            expect(s.gets("Nothing found"), me + "a search without a result says so");
            find("head");
            expect(s.gets("Stays on") && !s.lit("Stays on") && says("Pick another person in People."), me + "the head stays on, with the way to change it");
            press("Stays on");
            find("");
            expect(s.gets("Denim jacket - Blue"), me + "pressing it is safe");
            for (const bool yes : {false, true}) {
                if (mouse) s.click_text("Take off all clothes");
                else expect(s.tab_to("Take off all clothes"), me + "Tab reaches the button"), s.key(VK_RETURN);
                expect(s.gets("One question first") && s.shows("Underwear stays on."), me + "all clothes: one question");
                Sleep(400), s.frame();
                if (mouse) s.click_text(yes ? "Go on" : "Stop"); else s.key(yes ? VK_RETURN : VK_ESCAPE);
                expect(s.gets(yes ? "Demo: all clothes are off." : "Nothing was changed.") && s.shows("Denim jacket") != yes && s.shows("Underwear"), me + (yes ? "Go on: all off, underwear stays" : "Stop: all still on"));
            }
            expect(s.gets("Clothing (1)"), me + "only the underwear is left there");
            s.click_text("Wearing");
            undo();
            expect(s.gets("Denim jacket - Blue"), me + "one Undo brings all of it back");
            const auto group = [&](const std::string& name) { s.frame(); for (const auto& t : soft.texts) if (t.s.starts_with(name + " (")) return s.click_text(t.s); return false; };
            expect(group("Body") && s.gets("Hands") && !s.shows("Denim jacket"), me + "one group alone");
            s.click_text("All");
            expect(s.gets("Denim jacket - Blue") && !s.shows("Straw hat"), me + "and all again, without what is not on");
            expect(group("Not on") && s.gets("Straw hat") && s.shows("2 stored") && !s.shows("Denim jacket") && s.shows("On the wheel") && !s.shows("Change pattern"), me + "what is stored and not on");
            s.shot(shots / (mouse ? "1920x1080-not-on-mouse.png" : "1920x1080-not-on.png"));
            if (mouse) s.click_text("Free its place"); else s.key(VK_RETURN); // the focus is on the card already
            expect(s.gets("Demo: it is off.") && s.gets("1 stored"), me + "one place is free");
            undo();
            expect(s.gets("2 stored"), me + "and Undo stores it again");
            if (mouse) s.click_text("Free all places");
            else expect(s.tab_to("Free all places"), me + "Tab reaches that button"), s.key(VK_RETURN);
            expect(s.gets("One question first"), me + "all places: one question");
            Sleep(400), s.frame();
            if (mouse) s.click_text("Go on"); else s.key(VK_RETURN);
            expect(s.gets("Demo: the places are free.") && s.gets("Nothing here") && says("storage places is on, or in an outfit."), me + "all free");
            s.click_text("Wearing");
            undo();
            s.click_text("All");
            expect(s.gets("Denim jacket - Blue"), me + "back to everything");
        }
        s.close();
        s.plugin.stop();
    }

    // ---- nothing connected: no button may claim that something was done ----
    if (part(L"empty")) {
        Session s(soft, empty);
        expect(s.ok, "the empty plugin starts");
        if (!s.ok) return 1;
        soft.size(1920, 1080);
        s.open();
        expect(s.shows("This version only shows the menu") && !s.shows("Load a save"), "the empty build doesn't promise that loading a save helps");
        expect(s.gets("Clothing isn't connected yet") && !s.shows("DEMO"), "an empty page says so");
        s.shot(shots / "1920x1080-not-connected.png");
        int bad = 0;
        std::string all;
        for (const char* tab : kTabs) {
            s.click_text(tab);
            s.frames(20);
            bad += s.crowded(std::string("empty ") + tab);
            for (int stop = 1; stop < 30; ++stop) { // Enter on everything that Tab reaches from here
                s.click_text(tab);
                for (int i = 0; i < stop; ++i) s.key(VK_TAB);
                s.key(VK_RETURN);
                s.frames(4);
                all += soft.all_text();
            }
        }
        expect(bad == 0, "empty: nothing overlaps");
        s.click_text("Body");
        s.click_text("Sliders");
        s.click(268, 392);
        expect(s.gets("The body sliders aren't connected yet. Nothing was changed."), "sliders");
        s.click_text("Colors");
        expect(s.gets("Colors aren't connected yet"), "colors");
        for (const auto& [button, answer] : {std::pair{"Copy outfit code", "Outfit codes aren't connected yet. Nothing was copied."}, {"Copy body code", "Body codes aren't connected yet. Nothing was copied."}}) {
            s.click_text(button);
            expect(s.gets(answer), button);
        }
        s.click(300, 819);
        s.set_clipboard("SG2-J-DEMO");
        s.key('V', VISE_KEY_MOD_CTRL);
        s.frames(10);
        s.key(VK_RETURN);
        expect(s.gets("Reading codes isn't connected yet. Nothing was changed."), "import");
        s.shot(shots / "1920x1080-not-connected-Sliders.png");
        const auto count = [&](std::string_view w) { int n = 0; for (std::size_t at = 0; (at = all.find(w, at)) != std::string::npos; ++at) ++n; return n; };
        std::printf("     seen: %d x \"Nothing was copied.\", %d x \"Nothing was changed.\"\n", count("Nothing was copied."), count("Nothing was changed."));
        expect(count("Nothing was copied.") > 0 && count("copied.") == count("Nothing was copied.") && count("changed.") == count("Nothing was changed.") && !count(" is on.") && !count("undone") && !count("Working..."),
               "Tab and Enter on everything: no message claims a change");
        s.close();
        s.plugin.stop();
        expect(soft.canvases.empty() && flags() == 0, "unloaded");
    }
    // ---- the real lists, with no action connected: ace-lists.asi, a build that can only look ----
    if (part(L"pages")) {
        Session s(soft, real);
        expect(s.ok, "the real plugin starts");
        if (!s.ok) return 1;
        s.open();
        s.gets("2Hype Boyz");
        filters(s, shots);
        quick(s);
        s.close();
        s.plugin.stop();
    }
    if (part(L"hash")) {
        {
            Session s(soft, real);
            expect(s.ok, "the real plugin starts");
            if (!s.ok) return 1;
            s.open();
            s.gets("2Hype Boyz");
            hashes(s, shots);
            s.close();
            s.plugin.stop();
        }
        Session s(soft, demo); // invented things have no hash. Only the one that was typed is real
        soft.size(1920, 1080);
        s.open();
        for (const char* tab : {"Clothing", "Hair", "Tattoos", "People", "Wearing"}) {
            s.click_text(tab), s.click_text(tab), s.frames(25);
            expect(!s.about_piece().empty() && s.hash_row().empty() && !s.shows("Copy hash"), std::string("the demo, ") + tab + ": no hash");
        }
        int none = 0, cards = 0;
        for (; cards < 30; ++cards) s.key(VK_RIGHT), s.frames(2), none += s.hash_row().empty(); // sliders are among them
        expect(none == cards, "the demo's list of what is on: none either");
        s.click_text("Lucia"), s.click_text("People"), s.click_text("Custom hash"), s.frames(5);
        s.type("0x809a989f"), s.key(VK_RETURN), s.gets("1 of 21"), s.click_text("Put on"), s.gets("On now");
        s.click_text("Wearing"), s.click(300, 360), s.type("809a989f"), s.frames(20);
        expect(s.gets("1 thing on") && s.panel_hash() == "0x809A989F", "a custom hash that is on: " + s.hash_row());
        // while an action runs and with a question open nothing is in the way
        s.click_text("Jason"), s.click_text("Wearing"), s.frames(10), s.click_text("Take off all clothes");
        expect(s.gets("One question first") && s.hash_row().empty(), "a question: no hash beside it");
        s.key(VK_ESCAPE);
        s.close();
        s.plugin.stop();
    }
    if (part(L"real") || part(L"walk")) {
        LARGE_INTEGER rate, a, b;
        QueryPerformanceFrequency(&rate);
        Session s(soft, real);
        expect(s.ok, "the real plugin starts");
        if (!s.ok) return 1;
        soft.size(1920, 1080);
        s.core.dispatch_key(VK_HOME, true);
        s.core.dispatch_key(VK_HOME, false);
        QueryPerformanceCounter(&a);
        while (soft.all_text().find("2Hype Boyz") == std::string::npos) {
            s.frame(1);
            QueryPerformanceCounter(&b);
            if (b.QuadPart - a.QuadPart > rate.QuadPart * 10) break;
        }
        QueryPerformanceCounter(&b);
        std::printf("time from pressing Home the first time to the list: %.0f ms\n", static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(rate.QuadPart) * 1e3);
        s.close();
        s.open();
        expect(s.gets("2Hype Boyz") && !s.shows("DEMO") && s.shows("Jackets"), "the real clothes");
        if (part(L"real"))
        for (const Size size : {Size{1920, 1080}, {1280, 720}, {3440, 1440}}) {
            const std::string name = "real-" + std::to_string(size.w) + "x" + std::to_string(size.h);
            s.close();
            soft.size(size.w, size.h);
            s.open();
            int bad = 0;
            for (const char* who : {"Jason", "Lucia"}) {
                s.click_text(who);
                for (const char* tab : {"Clothing", "Hair", "Tattoos", "Body", "Other", "People"}) {
                    s.click_text(tab);
                    s.point(1120, 20);
                    s.frames(25);
                    bad += s.crowded(name + " " + tab);
                    s.shot(shots / (name + "-" + tab + (who[0] == 'J' ? "" : "-Lucia") + ".png"));
                    if (size.w != 1920) continue;
                    for (int page = 0; page < 12; ++page) { // long names, versions, every kind of label
                        s.key(VK_NEXT);
                        for (int i = 0; i < 3; ++i) s.key(VK_RIGHT);
                        s.frames(8);
                        bad += s.crowded(name + " " + tab + " further on");
                    }
                }
            }
            s.click_text("Clothing");
            s.type("biker jacket");
            s.frames(25);
            bad += s.crowded(name + " search");
            s.shot(shots / (name + "-search.png"));
            s.click_text("People");
            s.click_text("Custom hash");
            s.type("0x809a989f");
            s.key(VK_RETURN);
            expect(s.gets("1 of 21"), name + ": hashes are checked for real");
            bad += s.crowded(name + " hash");
            s.shot(shots / (name + "-hash.png"));
            s.click(300, 403);
            enter_hash(s, "0x00274F50");
            s.gets("0x00274F50");
            s.frames(10);
            bad += s.crowded(name + " hash, everything at once");
            s.shot(shots / (name + "-hash-long.png"));
            expect(bad == 0, name + ": nothing overlaps");
        }
        s.resize(1920, 1080);
        s.click_text("Lucia");
        s.click_text("Clothing");
        s.type("0xca9e0ac5");
        expect(s.gets("Nothing found") && s.gets("Custom hash"), "a child's piece is on no list; an id that is not there leads to the hash page");
        s.click_text("Clothing");
        s.gets("2Hype Boyz");
        const auto cut = [&] { // kinds that the end of the row cuts off
            s.frame();
            int n = 0;
            for (const auto& t : soft.texts)
                for (const char* kind : {"Tops", "Shirts", "Sweatshirts", "Hoodies", "Jackets", "Dresses", "Coveralls", "Pants", "Shorts", "Skirts", "Leggings", "Bras", "Underwear", "Swimsuits", "Shoes", "Socks", "Hats", "Helmets", "Masks", "Glasses"})
                    if (t.s == kind && t.x < t.clip[2] && t.x + t.w > t.clip[2] + 1)
                        ++n, std::printf("     cut off: %s\n", kind);
            return n;
        };
        expect(cut() == 0 && s.shows("Tops"), "a kind is shown whole or not at all");
        s.click_text("More");
        expect(cut() == 0, "also after More");
        s.point(1120, 20);
        s.shot(shots / "real-1920x1080-more-kinds.png");
        expect(s.crowded("more kinds") == 0, "More shows the other kinds");
        s.click_text("Shoes");
        s.frames(20);
        expect(!s.shows("2Hype Boyz") && s.shows("330 results, 2,421 pieces"), "a kind from further on filters the list");
        for (int i = 0; i < 4 && !s.shows("Outfits"); ++i) s.click_text("More");
        s.click_text("Outfits"); // most of these are names of menus. Since the scan no other kind has a whole page without a way
        s.frames(20);
        s.key(VK_TAB), s.key(VK_TAB, VISE_KEY_MOD_SHIFT);
        for (int i = 0; i < 700 && !s.shows("These can't go on now"); ++i) { s.point(400, 550); s.mouse_message(WM_MOUSEWHEEL, 0, 0, -120); s.frames(2); }
        expect(s.gets("These can't go on now. Each one says why") && s.shows("Ace can't put this on."), "the last pages are grey, and each card says why");
        s.shot(shots / "real-1920x1080-last-section.png");
        std::string all;
        if (part(L"walk"))
        for (const char* tab : {"Clothing", "Hair", "Tattoos", "People", "Custom hash", "Body", "Other", "Sliders", "Colors"})
            for (int stop = 1; stop < 45; ++stop) { // Enter on everything that Tab reaches from here
                const bool hash = !strcmp(tab, "Custom hash");
                const bool sliders = !strcmp(tab, "Sliders") || !strcmp(tab, "Colors");
                s.click_text(hash ? "People" : sliders ? "Body" : tab);
                if (sliders) s.click_text(tab);
                if (hash) {
                    s.click_text(tab);
                    enter_hash(s, stop % 2 ? "0x809a989f" : "0x12345678");
                    s.frames(8);
                }
                for (int i = 0; i < stop; ++i) s.key(VK_TAB);
                s.key(VK_RETURN);
                s.frames(4);
                all += soft.all_text();
            }
        const auto count = [&](std::string_view w) { int n = 0; for (std::size_t at = 0; (at = all.find(w, at)) != std::string::npos; ++at) ++n; return n; };
        std::printf("     seen: %d x \"Nothing was copied.\", %d x \"Nothing was changed.\"\n", count("Nothing was copied."), count("Nothing was changed."));
        if (part(L"walk")) expect(count("Nothing was changed.") > 0 && count("copied.") == count("Nothing was copied.") && count("changed.") == count("Nothing was changed.") && !count(" is on.") && !count("undone") && !count("Working...") && !count("DEMO"),
               "real lists: no message claims a change");
        s.click_text("People");
        s.click_text("Custom hash");
        enter_hash(s, "0x809a989f");
        s.gets("1 of 21");
        s.click(900, 625);
        expect(s.gets("Putting custom hashes on isn't connected yet. Nothing was changed."), "a hash says plainly that it isn't connected");
        s.shot(shots / "real-1920x1080-hash-refused.png");
        s.click_text("Clothing");
        expect(!s.shows("Putting custom hashes on isn't connected yet."), "the message about hashes goes away with the page");
        s.click_text("People");
        s.click_text("Custom hash");
        s.click(300, 403);
        enter_hash(s, "0xe6334935");
        expect(s.gets("This is a car part. It cannot be worn.") && !s.shows("Put it on anyway") && s.shows("This one can't go on."), "a car part: no \"Put it on anyway\"");
        expect(s.crowded("a car part") == 0, "a car part: nothing overlaps");
        s.shot(shots / "real-1920x1080-hash-car-part.png");
        s.click_text("Clothing");
        s.gets("2Hype Boyz");
        s.frames(20);
        expect(!s.shows("isn't connected yet. Nothing was changed."), "another page doesn't keep the message about hashes");
        s.click(140, 475); // the first card
        s.key(VK_RETURN);
        expect(s.gets("Putting things on isn't connected yet. Nothing was changed."), "putting on says so too");
        s.shot(shots / "real-1920x1080-refused.png");
        s.close();
        s.plugin.stop();
        expect(soft.canvases.empty() && flags() == 0, "unloaded");
    }
    if (part(L"files")) { // ace.asi itself has no hooks for the test, so it is only started, ticked while closed, and stopped
        Session s(soft, real.parent_path() / "ace.asi");
        s.frames(5);
        expect(s.started_ok && soft.calls == 0, "ace.asi itself starts and draws nothing while closed");
        s.plugin.stop();
    }
    // ---- ace.asi with missing data files ----
    if (part(L"files")) {
        const std::filesystem::path alone = real.parent_path() / "no-data";
        std::filesystem::create_directories(alone);
        std::filesystem::copy_file(real, alone / "ace-lists.asi", std::filesystem::copy_options::overwrite_existing);
        Session s(soft, alone / "ace-lists.asi");
        soft.size(1920, 1080);
        s.open();
        expect(s.ok && s.gets("Ace can't show this list") && s.gets("ace-items.bin is missing"), "missing data: the page says which file");
        expect(s.crowded("missing data") == 0, "missing data: nothing overlaps");
        s.shot(shots / "real-1920x1080-no-data.png");
        s.click_text("People");
        expect(s.gets("Become this person") || s.gets("Not connected yet"), "missing data: people are still there");
        s.click_text("Custom hash");
        expect(s.gets("Ace can't check hashes"), "missing data: hashes say so");
        s.plugin.stop();
    }
    if (part(L"files")) odd_folders(soft, real);
    // ---- the off switch in ace.ini ----
    if (part(L"files")) {
        const std::filesystem::path ini = demo.parent_path() / "ace.ini", kept = demo.parent_path() / "ace.ini.kept";
        std::filesystem::copy_file(ini, kept, std::filesystem::copy_options::overwrite_existing);
        std::ofstream(ini) << "art = off\nopen_key = 35\n";
        {
            Session s(soft, demo);
            s.core.dispatch_key(VK_HOME, true);
            s.frames(3);
            expect(s.ok && soft.calls == 0, "open_key: Home no longer opens it");
            s.core.dispatch_key(VK_END, true);
            s.frames(60, 8);
            std::uint32_t painted = 0;
            s.art(&painted);
            expect(s.shows("Adorn Bomber Jacket") && painted == 0 && soft.canvases.size() <= 3, "art = off: no moving letters are painted, the menu works");
            s.shot(shots / "1920x1080-art-off.png");
            s.plugin.stop();
        }
        std::filesystem::rename(kept, ini);
    }
    expect(crash_in_log().empty(), "no callback crashed " + crash_in_log());
    std::printf("%d failures\n", failures);
    return failures != 0;
}
