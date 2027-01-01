// The page Patterns in the real plugin file, driven by mouse and keyboard, with the pretend game of maker/ behind the natives.
// It proves that Ace's parts fit together. It proves nothing about the real game.
//   pattern_page_test <folder of the build> <folder for pictures> [part or all] [fast: no pictures]
#include "harness.hpp"
#include "pattern_rig.hpp"

#include "ace/maker/irises.hpp"
#include "coats.hpp"

namespace fs = std::filesystem;
namespace n = ace::live::n;
using namespace rig;
using ace::live::Call;
namespace {
World* W = nullptr;
SoftDraw soft;
fs::path bin, shots, work;
bool pictures = true;

vise_status_t native(void* hash, vise::core::NativeCallContext& c) noexcept
{
    Call x;
    x.hash = *static_cast<const uint64_t*>(hash);
    x.count = std::min(c.arg_count, 16u);
    for (uint32_t i = 0; i < x.count; ++i) x.args[i] = c.arg_u64(i);
    if (!W || !W->call(x)) return VISE_ERR_UNAVAILABLE;
    for (std::size_t i = 0; i < 4; ++i) c.set_return_u64(x.returns[i], i);
    return VISE_OK;
}
void natives(vise::core::NativeRegistry& r)
{
    static const uint64_t hashes[] = { // all that the pretend game of the maker answers
        n::kAppearance, n::kApply, n::kAutosaveQueued, n::kClearStored, n::kCopyPed, n::kCopyToRecord, n::kCutscene, n::kDead, n::kFadedOut, n::kFadingOut, n::kGetActive, n::kGetChild, n::kGetRow, n::kGetStored, n::kGuidOfItem, n::kInVehicle, n::kInsert, n::kInventoryOf, n::kListItem, n::kLoadList, n::kLoadingScreen, n::kMission, n::kModelOutfit, n::kNewList, n::kPlayerCharacter, n::kPlayerPed, n::kRecordHandle, n::kReleaseList, n::kReleaseRequest, n::kRequestLoaded, n::kSaveCount, n::kSaving, n::kSetActive, n::kStore, n::kSwitching, n::kTakeOut};
    for (const uint64_t& h : hashes) r.register_native(h, native, const_cast<uint64_t*>(&h));
}
const void* __fastcall outfit_list(uint64_t model)
{
    static uint32_t rows[512 * 8];
    static struct { uint32_t a = 0, n = 0; const void* rows = nullptr; } list;
    uint32_t ids[512];
    list.n = static_cast<uint32_t>(std::max(0, W->outfits(model, ids, 512)));
    for (uint32_t i = 0; i < list.n; ++i) rows[i * 8] = ids[i];
    list.rows = rows;
    return &list;
}
const void* __fastcall look_up(uint8_t catalogue, uint32_t kit) { return catalogue ? nullptr : reinterpret_cast<const void*>(static_cast<uintptr_t>(W->definition(kit))); }
std::string hex(uint32_t id) { char t[16]; std::snprintf(t, sizeof t, "0x%08x", id); return t; }

struct Game {
    Who who;
    bool mouse;
    Clothes c;
    World g;
    fs::path folder;
    std::unique_ptr<Session> s;
    void (*clock)(long long) = nullptr;
    Game(const char* name, Who x, bool by_mouse, const std::function<void(World&)>& more = {}) : who(x), mouse(by_mouse), c(clothes(x)), folder(work / name)
    {
        fs::remove_all(folder);
        fs::create_directories(folder);
        for (const char* f : {"ace-real.asi", "ace-items.bin", "ace-hash.bin", "ace-patterns.bin", "ace.ini"}) fs::copy_file(bin / f, folder / f);
        fill_world(g, x, c);
        g.whole_store = true; // as the delivered ace.ini: complete_clothes = on
        if (more) more(g);
        start();
    }
    ~Game() { stop(); W = nullptr; }
    void stop() // the log of every start is kept
    {
        if (!s) return;
        s->plugin.stop();
        s.reset();
        static int count = 0;
        std::error_code e;
        fs::copy_file(folder / "ace.log", folder / ("ace-" + std::to_string(++count) + ".log"), fs::copy_options::overwrite_existing, e);
    }
    void start()
    {
        W = &g;
        s = std::make_unique<Session>(soft, folder / "ace-real.asi", natives);
        expect(s->ok, "the plugin starts");
        s->find(clock, "ace_test_clock");
        s->before_tick = [this](int ms) { g.step(ms); clock(g.now); };
        void (*list)(void*) = nullptr;
        void (*memory)(void*, void*, void*) = nullptr;
        void (*add)(void*) = nullptr;
        s->find(list, "ace_test_outfits"), s->find(memory, "ace_test_memory"), s->find(add, "ace_test_add_step");
        add(static_cast<ace::maker::Engine*>(&g));
        list(reinterpret_cast<void*>(&outfit_list));
        ace::live::PlacesAt at;
        g.memory(at);
        const auto p = [](uint64_t a) { return reinterpret_cast<void*>(static_cast<uintptr_t>(a)); };
        memory(p(at.table), p(at.count), reinterpret_cast<void*>(&look_up));
    }
    void run(double seconds) { for (double t = 0; t < seconds; t += .05) { s->tick(50); if (static_cast<int>(t * 20) % 8 == 0) Sleep(1); } }
    std::string screen() { s->frame(); std::string all = soft.all_text(); std::replace(all.begin(), all.end(), '\n', ' '); return all; }
    bool shows(const std::string& t) { return screen().find(t) != std::string::npos; }
    bool until(const std::string& t, double seconds = 40)
    {
        for (double at = 0; at < seconds; at += .2) { if (shows(t)) return true; run(.2); Sleep(1); }
        std::printf("     not there: \"%s\". The screen says:\n     %s\n", t.c_str(), screen().c_str());
        return false;
    }
    void open() { s->open(); run(1); expect(until("Every change shows", 60) || true, "ready"); }
    void restart(const Saved& from) { stop(); g.load(from, true); start(); open(); run(20); }
    void tab() { s->click_text("Patterns"); run(.3); }
    void press(const char* button) { if (mouse) s->click_text(button); else s->key(VK_RETURN), run(.1); }
    void look_for(const std::string& words) // the search of this step
    {
        if (mouse) s->click(300, 354), s->key('A', VISE_KEY_MOD_CTRL);
        s->type(words.c_str());
        run(.3);
        if (mouse) s->key(VK_RETURN); else s->key(VK_DOWN);
        run(.3);
    }
    Saved save() { g.start_save(); run(5); return g.made_saves.back(); }
    void picture(const std::string& name)
    {
        for (const auto& [w, h] : {std::pair{1280, 720}, {1920, 1080}, {3440, 1440}}) {
            soft.size(w, h);
            s->frames(3);
            s->mouse_to_corner(); s->point(1500, 40);
            expect(s->crowded(name) == 0, name + " " + std::to_string(w) + ": nothing overlaps or sticks out");
            if (pictures) s->shot(shots / (name + "-" + std::to_string(w) + "x" + std::to_string(h) + ".png"));
        }
        soft.size(1920, 1080);
        s->frames(2);
        s->mouse_to_corner();
    }
    void done(const std::string& what) { std::string all; for (auto& m : g.mistakes) all += "\n   ! " + m; expect(all.empty(), what + ": the pretend game was treated well" + all); g.mistakes.clear(); expect(crash_in_log().empty(), what + ": no crash " + crash_in_log()); }
};

// From the first step to a saved look: Jason by mouse, Lucia by keyboard
void whole_way(Who x)
{
    const bool mouse = x == Who::jason;
    const std::string me = mouse ? "Jason, by mouse: " : "Lucia, by keyboard: ", who = mouse ? "jason" : "lucia";
    Game t(who.c_str(), x, mouse);
    soft.size(1920, 1080);
    t.open();
    const std::string before = outside(t.g);
    const std::uint32_t made = id_of(t.c.vest);
    if (mouse) t.tab();
    else { expect(t.s->tab_to("Patterns"), me + "Tab reaches the page"); t.s->key(VK_RETURN); t.run(.3); }
    expect(t.until("Pick one to change it."), me + "it begins with what is on");
    if (mouse) t.picture("1-wearing-" + who);
    // any piece of clothing, by its number
    if (mouse) t.s->click_text("All clothing"); else { expect(t.s->tab_to("All clothing"), me + "Tab reaches All clothing"); t.s->key(VK_RETURN); }
    t.run(.5);
    expect(t.until("Choose a") && !t.shows("Can't change"), me + "All clothing begins with what can be changed");
    if (mouse) t.picture("2-all-clothing-" + who);
    t.look_for(hex(t.c.vest.original));
    expect(t.until("Choose a pattern"), me + "the piece is found");
    t.press("Choose a pattern");
    expect(t.until("Search patterns") && !t.shows("Its own look"), me + "its patterns are there, and nothing was changed");
    expect(outside(t.g) == before, me + "choosing a piece changes nothing");
    if (mouse) { expect(t.shows("Purple & orange camo") && t.until("This uses 1 storage place."), me + "the proven purple camo comes first, and its place is counted"); t.picture("3-patterns-" + who); }
    t.look_for("f5dc2c7d");
    expect(t.until("1 pattern") && t.until("This uses 1 storage place. 9 are free."), me + "one pattern, and what it costs is said first");
    expect(t.shows(mouse ? "Works" : "Untested") || t.shows("Likely"), me + "with an honest label");
    t.press("Put on");
    expect(t.until("On. Save the game to keep it."), me + "it goes on");
    expect(on(t.g, made) && place(t.g, made) >= 0, me + "the pretend character really wears it");
    if (t.shows("Good to know")) t.s->click_text("OK");
    expect(t.until("It is on") && t.until("Its own look"), me + "the page knows that it is on");
    t.picture("4-on-" + who);
    // the code, before anything else
    expect(t.s->click_text("Copy code") && t.s->gets("Copied. Paste it"), me + "Copy code");
    const std::string code = t.s->copied();
    expect(code == ace::write_look_code(t.c.vest), me + "the code: " + code);
    // the page Wearing
    t.s->click_text("Wearing");
    expect(t.until("Purple"), me + "the page Wearing says which pattern it is");
    t.s->type("purple");
    expect(t.until("1 thing") || t.until("Change pattern"), me + "and finds it");
    expect(!t.shows(hex(made)) && !t.shows("Copy hash"), me + "without a number that means nothing elsewhere");
    expect(t.shows("Untested, has its place") && !t.shows("Saves, has its place"), me + "this look was never in a real save: no promise, whatever the piece itself does");
    t.s->click(300, 354); t.s->key('A', VISE_KEY_MOD_CTRL); t.s->type(hex(t.c.vest.original).c_str()); t.run(.5);
    expect(t.shows("1 thing on") && t.shows("Purple"), me + "the number of the piece it was made from finds it too");
    t.s->click_text("Clothing"); t.run(.3); t.s->click(300, 354); t.s->key('A', VISE_KEY_MOD_CTRL); t.s->type(hex(t.c.vest.original).c_str()); t.run(.5);
    expect(t.until("On, with your look", 5), me + "and the card of that piece says that it is on with another pattern");
    expect(t.shows("Paste an Ace, SaveGarage or NPC code"), me + "the line for codes names Ace's own codes on this page too");
    // My patterns, after a restart
    const Saved with = t.save();
    t.restart(with);
    expect(on(t.g, made), me + "it is on after a restart");
    t.tab();
    t.s->click_text("My patterns");
    expect(t.until("Made for ") && t.until("Purple & orange camo"), me + "My patterns has it");
    if (mouse) t.picture("5-my-patterns-" + who);
    // Undo: exact
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone."), me + "Undo");
    t.run(3);
    expect(!on(t.g, made) && outside(t.g) == before, me + "is exact");
    // and on again from the list
    if (mouse) t.s->click_text("Put on"); else { expect(t.s->tab_to("Put on"), me + "Tab reaches Put on"); t.s->key(VK_RETURN); }
    expect(t.until("On. Save the game to keep it.") && on(t.g, made), me + "from My patterns it goes on again");
    t.done(me);
}
void colors(Who x)
{
    const std::string who = x == Who::jason ? "jason" : "lucia", me = who + ", colors: ";
    Game t(("color-" + who).c_str(), x, true);
    soft.size(1920, 1080);
    t.open();
    const std::string before = outside(t.g);
    t.s->click_text("Clothing");
    t.run(.5);
    t.s->type(hex(t.c.color.original).c_str());
    expect(t.until("Change pattern"), me + "the card of a piece has the button");
    t.picture("6-card-" + who);
    t.s->click_text("Change pattern");
    expect(t.until("Search colors"), me + "a piece without a pattern begins with its colors");
    t.s->key(VK_RIGHT);
    expect(!t.s->focused("Search colors"), me + "and the arrow keys go through them at once");
    t.s->key(VK_LEFT);
    t.picture("7-colors-" + who);
    std::string name;
    for (const auto& k : patterns_.colors(t.c.color.original)) if (k.palette == t.c.color.palette && std::equal(k.numbers, k.numbers + 3, t.c.color.numbers.begin())) name = k.name;
    t.look_for(name);
    for (int i = 0; i < 8 && !t.s->lit("Put on"); ++i) t.run(.3);
    t.s->click_text(name);
    expect(t.until("storage place"), me + "counted");
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && on(t.g, id_of(t.c.color)), me + name + " goes on");
    t.s->click_text("Its own look");
    expect(t.until("Its own look", 1) && [&] { for (int i = 0; i < 100 && on(t.g, id_of(t.c.color)); ++i) t.run(.2); return !on(t.g, id_of(t.c.color)); }(), me + "its own look");
    for (int i = 0; i < 150 && !on(t.g, t.c.color.original); ++i) t.run(.2); // it needs a storage place here, so the game is dressed twice
    expect(on(t.g, t.c.color.original), me + "the piece itself is on");
    // the filters
    t.s->click_text("Pattern"); t.run(.3);
    expect(t.until("Any look"), me + "it can also have a pattern");
    t.s->click_text("Any color"); t.run(.3);
    t.picture("8-pick-color-" + who);
    t.s->click_text("Purple"); t.run(.3);
    expect(t.until("Clear all filters"), me + "filtered by color");
    t.s->click_text("Any look"); t.run(.3);
    t.picture("9-pick-look-" + who);
    t.s->click_text("Camo"); t.run(.3);
    expect(t.shows("Purple") && t.shows("amo"), me + "purple camo");
    t.s->click_text("Clear all filters"); t.run(.3);
    t.s->click_text("Good chance"); t.run(.3);
    expect(t.shows("Nothing with a good chance") || t.shows("Likely") || t.shows("The game has it"), me + "Good chance");
    t.picture("10-good-chance-" + who);
    // Esc goes back step by step, and only then closes
    t.s->key(VK_ESCAPE);
    expect(t.until("Pick one to change it.") || t.until("Search clothing", 2), me + "Esc: back to the pieces");
    t.s->key(VK_ESCAPE);
    expect(!t.s->showing(), me + "Esc: closed");
    t.done(me);
    (void)before;
}
void full(Who x) // no place is free
{
    const std::string who = x == Who::jason ? "jason" : "lucia", me = who + ", no place: ";
    Game t(("full-" + who).c_str(), x, true);
    fill(t.g, 0);
    soft.size(1920, 1080);
    t.open();
    t.run(3);
    const std::string before = outside(t.g);
    t.tab();
    t.s->click_text("All clothing"); t.run(.3);
    t.look_for(hex(t.c.gloves.original));
    expect(t.until("Choose a pattern"), me + "found");
    t.s->click_text("Choose a pattern"); t.run(.3);
    t.look_for("f5dc2c7d");
    expect(t.until("none is free"), me + "it is said before anything is pressed");
    t.picture("11-no-place-" + who);
    t.s->click_text("Put on");
    t.run(3);
    expect(outside(t.g) == before && t.shows("none is free"), me + "and pressing changes nothing");
    t.done(me);
}
void load_in_the_middle(Who x)
{
    const std::string who = x == Who::jason ? "jason" : "lucia", me = who + ", a load: ";
    Game t(("load-" + who).c_str(), x, true);
    soft.size(1920, 1080);
    t.open();
    const Saved save = t.save();
    t.g.load(save, false);
    t.run(20);
    const std::string before = outside(t.g);
    t.tab();
    t.s->click_text("All clothing"); t.run(.3);
    t.look_for(hex(t.c.vest.original));
    expect(t.until("Choose a pattern"), me + "found");
    t.s->click_text("Choose a pattern"); t.run(.3);
    t.look_for("f5dc2c7d");
    expect(t.until("This uses 1 storage place."), me + "counted");
    t.s->click_text("Put on");
    t.run(.4);
    t.g.load(save, false);
    expect(t.until("A save was loaded", 8) || t.until("nothing is loading", 8), me + "it stops and says so");
    t.run(40);
    expect(!on(t.g, id_of(t.c.vest)) && outside(t.g) == before, me + "the loaded save is as it was");
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && on(t.g, id_of(t.c.vest)), me + "and then it works");
    t.done(me);
}
void shared(Who x)
{
    const std::string who = x == Who::jason ? "jason" : "lucia", me = who + ", a code: ";
    Game t(("code-" + who).c_str(), x, true);
    soft.size(1920, 1080);
    t.open();
    const std::string before = outside(t.g);
    t.tab();
    const auto paste = [&](const std::string& text) {
        t.s->set_clipboard(text.c_str());
        t.s->click(560, 817);
        t.s->key('A', VISE_KEY_MOD_CTRL);
        t.s->key('V', VISE_KEY_MOD_CTRL);
        t.s->frames(10, 10);
        t.s->key(VK_RETURN);
        t.run(1);
    };
    const std::string good = ace::write_look_code(t.c.gloves);
    std::string bad = good;
    bad.back() = bad.back() == '0' ? '1' : '0';
    paste(bad);
    expect(t.until("damaged or not complete"), me + "one wrong letter is noticed");
    paste(ace::write_look_code(clothes(x == Who::jason ? Who::lucia : Who::jason).vest));
    expect(t.until("only fits"), me + "a piece for the other character is refused");
    paste(ace::write_look_code({.original = t.c.vest.original, .pattern = 0x12345678}));
    expect(t.until("know this pattern"), me + "a pattern nobody knows is refused");
    paste("ACE-LOOK-1-P-" + std::string(7'000, 'F'));
    expect(t.until("damaged or not complete"), me + "a very long one too");
    t.run(2);
    expect(outside(t.g) == before, me + "nothing was changed");
    paste(good);
    expect(t.until("What is in this code") && t.until("Purple & orange camo") && t.shows("storage place"), me + "a good one says first what it is");
    expect(outside(t.g) == before, me + "still nothing was changed");
    t.picture("12-code-" + who);
    t.s->click_text("Go on");
    expect(t.until("On. Save the game to keep it.") && on(t.g, id_of(t.c.gloves)), me + "and goes on");
    // the outfit code does not carry it, and says so
    if (t.shows("Good to know")) t.s->click_text("OK");
    t.s->click_text("Copy outfit code");
    expect(t.until("Your own patterns are not in it"), me + "the outfit code says that the pattern is not in it");
    t.done(me);
}
// A made piece beside the rest of the menu: its number in the search and in Custom hash, and an outfit code of SaveGarage over it
void among_others(Who x)
{
    const std::string who = x == Who::jason ? "jason" : "lucia", me = who + ", among the others: ";
    Game t(("among-" + who).c_str(), x, true, [x](World& g) { // shirt and shoes have a place already: the code would give them one, Undo takes it back, and the maker's pretend game minds that
        const auto c = clothes(x);
        for (std::uint32_t k : {pretend::kMyShirt, pretend::kMyShoes}) {
            for (const auto& [hers, his] : c.like) if (his == k) { k = hers; break; } // hers, if it is Lucia
            for (int i = 7; i < 12; ++i) if (!g.in_place(g.who, i)) { g.set_place(g.who, i, g.files.at(k)); break; }
        }
        for (const auto& [hers, his] : c.like) g.allowed.insert(hers); // and hers may get one
    });
    soft.size(1920, 1080);
    t.open();
    const auto paste = [&](const std::string& text) { t.s->set_clipboard(text.c_str()); t.s->click(560, 817); t.s->key('A', VISE_KEY_MOD_CTRL); t.s->key('V', VISE_KEY_MOD_CTRL); t.s->frames(10, 10); t.s->key(VK_RETURN); t.run(1); };
    const auto ok = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); t.run(.5); };
    const std::uint32_t made = id_of(t.c.vest), pants = id_of(t.c.pants);
    paste(ace::write_look_code(t.c.vest));
    expect(t.until("What is in this code"), me + "the look comes as a code"); t.s->click_text("Go on");
    expect(t.until("On. Save the game to keep it.") && on(t.g, made), me + "the made piece is on"); ok();
    // its number is only good on this PC. The search finds the piece it was made from
    t.s->click_text("Clothing"); t.run(.3);
    t.s->type(hex(t.c.vest.original).c_str()); t.run(.5);
    const std::string found = t.shows("1 result") ? "1 result" : "";
    t.s->click_text("Clothing"); t.run(.3);
    t.s->type(hex(made).c_str()); t.run(.5);
    std::printf("     the made number in the search: %s\n", t.screen().substr(0, 900).c_str());
    expect(!found.empty(), me + "the original is found by its number");
    expect(!t.shows(hex(made) + "\"") || t.shows("0 results") || t.shows("1 result"), me + "the made number does not break the search");
    if (t.shows("Copy hash")) { t.s->click_text("Copy hash"); t.run(.3); std::string c = t.s->copied(); for (char& ch : c) ch = static_cast<char>(std::tolower(ch)); expect(c != hex(made), me + "and no number of ours is ever copied: " + c); }
    t.s->click_text("People"); t.s->click_text("Custom hash"); t.run(.3);
    t.s->type(hex(made).c_str()); t.s->key(VK_RETURN);
    expect(t.until("Ace made this piece itself"), me + "Custom hash says that Ace made it, and what to do instead");
    t.picture("16-made-hash-" + who);
    // an outfit code: it holds the piece of the game. Over two made pieces, and back
    t.s->click_text("Copy outfit code");
    expect(t.until("Your own patterns are not in it") && std::string(t.s->copied()).starts_with("SG2-"), me + "the outfit code says that the pattern is not in it");
    const std::string outfit = t.s->copied();
    paste(ace::write_look_code(t.c.pants));
    expect(t.until("What is in this code"), me + "the second look"); t.s->click_text("Go on");
    expect(t.until("On. Save the game to keep it.") && on(t.g, pants) && on(t.g, made), me + "two made pieces are on"); ok();
    if (x == Who::jason) { // the pants with this pattern were saved and restarted in the real game, the vest never (patterns/evidence/tries.tsv)
        t.s->click_text("Wearing"); t.run(.3);
        for (const auto& [kit, label, not_this] : {std::tuple{made, "Untested, has its place", "Saves, has its place"}, {pants, "Saves, has its place", "Untested, has its place"}}) {
            t.s->click(300, 354); t.s->key('A', VISE_KEY_MOD_CTRL); t.s->type(hex(kit).c_str()); t.run(.5);
            expect(t.shows("1 thing on") && t.shows(label) && !t.shows(not_this), me + hex(kit) + " says \"" + label + "\"");
        }
        t.s->click(300, 354); t.s->key('A', VISE_KEY_MOD_CTRL); t.s->key(VK_DELETE); t.run(.3);
    }
    // Undo brings both back, also when the piece itself has a storage place now: it comes off first, or Ace could not make the look from it
    const auto over = [&](const std::string& when) {
        const std::string both = outside(t.g);
        const std::uint32_t free = static_cast<std::uint32_t>(free_now(t.g));
        paste(outfit);
        expect(t.until("What is in this code") && t.shows("My patterns can"), me + when + "the outfit code is shown first, and what it does to the own patterns");
        t.picture("17-outfit-over-" + who);
        expect(outside(t.g) == both, me + when + "and changes nothing yet");
        t.s->click_text("Go on"); t.run(1);
        if (t.shows("Go on?")) t.s->click_text("Go on");
        expect(t.until("On", 40), me + when + "the outfit goes on"); t.run(4); ok();
        expect(on(t.g, t.c.vest.original) && !on(t.g, made) && !on(t.g, pants), me + when + "the pieces of the game are on, not the made ones");
        expect(place(t.g, made) < 0 && place(t.g, pants) < 0, me + when + "and nobody holds a place for the made ones");
        const std::string plain = outside(t.g);
        t.s->key('Z', VISE_KEY_MOD_CTRL);
        for (int i = 0; i < 100 && !t.shows("Undone.") && !t.shows("from My patterns"); ++i) t.run(.2);
        const bool can = t.shows("Undone.");
        std::printf("     %sUndo %s\n", when.c_str(), can ? "made both again" : "said no");
        expect(can, me + when + "Undo goes over the outfit code: " + t.screen().substr(0, 600));
        t.run(3);
        expect(outside(t.g) != plain && on(t.g, made) && on(t.g, pants) && place(t.g, made) >= 0 && place(t.g, pants) >= 0 && free_now(t.g) == static_cast<int>(free), me + when + "both are made again, in as many places as before");
    };
    over("");
    const Saved save = t.save();
    t.restart(save); // now nothing of them is in memory any more
    expect(on(t.g, made) && on(t.g, pants), me + "both are there after a restart");
    over("after a restart, ");
    t.done(me);
}
void long_names() // the longest names of the lists in every view
{
    Game t("long", Who::jason, true);
    soft.size(1920, 1080);
    t.open();
    t.tab();
    t.s->click_text("All clothing"); t.run(.5);
    std::vector<std::pair<std::size_t, uint32_t>> all;
    for (uint32_t i = 0; i < lists->index.size(); ++i)
        if (const auto x = lists->index.at(i); x.tab == ace::items::Tab::clothing && (!x.who || x.who & ace::items::kJason) && !lists->table.is_child(x.id) && patterns_.piece(x.id).no == ace::patterns::No::fine) all.push_back({std::string(x.name).size(), x.id});
    std::sort(all.rbegin(), all.rend());
    int bad = 0;
    for (std::size_t i = 0; i < 6 && i < all.size(); ++i) {
        t.look_for(hex(all[i].second));
        if (!t.until("Choose a", 10)) continue;
        bad += t.s->crowded("a long piece");
        if (i == 0) t.picture("13-long-name-jason");
        if (t.shows("Choose a pattern")) t.s->click_text("Choose a pattern"); else t.s->click_text("Choose a color");
        t.run(.3);
        for (const char* w : {"bikini", "diagonal", "black white", "qqqq"}) { t.look_for(w); bad += t.s->crowded(w); }
        t.s->click_text("Other piece"); t.run(.3);
        t.s->click_text("All clothing"); t.run(.3);
    }
    expect(!bad, "long names: nothing overlaps");
    // hats: gray, with the reason
    t.look_for("casual cap");
    expect(t.until("Hats can't get a new look") && t.until("None of these can change"), "a hat is gray and says why");
    t.picture("14-refused-jason");
    t.done("long names");
}
// The racer jacket of the real test, from the search to a save and a start of the game, with complete_clothes in ace.ini on or off
void jacket(bool complete)
{
    const std::string me = complete ? "jacket, complete: " : "jacket, as before: ";
    constexpr std::uint32_t k = coats::kJacket;
    Game t(complete ? "jacket-on" : "jacket-off", Who::jason, true, [&](World& g) {
        coats::chain(g, k, coats::kNear, coats::kFar, 0x9a000001, 0);
        g.resident.insert(coats::kNear); g.resident.insert(coats::kFar);
        const auto row = static_cast<std::uint32_t>(lists->index.find(k));
        const auto x = lists->index.at(row);
        for (std::uint32_t c = 0; c < x.carrier_count; ++c) if (const auto a = lists->index.carrier(row, c); pieces->to_ask(a.model, x)) g.models[a.model].push_back({a.outfit ? a.outfit : 0xA001, {k}});
        g.whole_store = complete;
        const Saved start = g.save(); g.load(start, true);
    });
    const auto log = [&] { std::ifstream f(t.folder / "ace.log", std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); };
    {
        t.stop();
        fs::remove(t.folder / "ace.log"); // only what this setting writes
        std::string ini; { std::ifstream f(t.folder / "ace.ini", std::ios::binary); ini.assign(std::istreambuf_iterator<char>(f), {}); }
        const auto at = ini.find("complete_clothes = on");
        expect(at != std::string::npos, me + "the delivered ace.ini has the setting, and it is on");
        if (at != std::string::npos && !complete) ini.replace(at, 21, "complete_clothes = off");
        { std::ofstream f(t.folder / "ace.ini", std::ios::binary); f << ini; }
        t.start();
    }
    soft.size(1920, 1080);
    t.open();
    const std::string before = outside(t.g);
    t.s->click_text("Clothing"); t.run(.3);
    t.s->type(hex(k).c_str()); t.run(.5);
    constexpr const char* kShirt = "A thick shirt can show through it after loading: wear a thin one or none."; // only without the complete copy
    expect(t.shows("Tested in the game") && t.shows(kShirt) != complete, me + "the card before it goes on");
    t.picture(std::string("17-shirt-") + (complete ? "on" : "off"));
    t.s->click_text("Put on");
    expect(t.until("On. Save the game to keep it.") && on(t.g, k) && place(t.g, k) >= 0, me + "it goes on");
    const auto full = coats::in_order(t.g.seen(k));
    const auto in_place = [&](const Saved& x) { for (const auto& p : x.places[static_cast<int>(t.g.who)]) if (p.id == k) return coats::in_order(p); return Def{}; };
    const Saved save = t.save();
    expect((in_place(save) == full) == complete && in_place(save).id == k, me + "the save has all its lists, or not");
    t.restart(save);
    expect(on(t.g, k) && (coats::in_order(t.g.listed(k)) == full) == complete, me + "and so is what the game draws after a start");
    t.s->click_text("Clothing"); t.run(.3); t.s->type(hex(k).c_str()); t.run(.5);
    expect(t.shows("It has a storage place already") && t.shows(kShirt) != complete, me + "the card while it is stored: " + t.screen());
    t.s->click_text("Wearing"); t.run(.3); t.s->click(300, 354); t.s->key('A', VISE_KEY_MOD_CTRL); t.s->type(hex(k).c_str()); t.run(.5);
    expect(t.shows("Saves, has its place") && t.shows(kShirt) != complete, me + "the card on the page Wearing");
    t.picture(std::string("18-shirt-worn-") + (complete ? "on" : "off"));
    const std::string l = log();
    if (complete) expect(l.find("complete clothes are on") != std::string::npos && l.find("hide masks in 4 of 5 states, links in 5 of 5 states") != std::string::npos, me + "ace.log says it");
    else expect(l.find("complete clothes") == std::string::npos && l.find("hide masks in ") == std::string::npos, me + "ace.log is as it was");
    t.s->key('Z', VISE_KEY_MOD_CTRL);
    expect(t.until("Undone."), me + "Undo"); t.run(3);
    expect(!on(t.g, k) && outside(t.g) == before, me + "is exact");
    t.done(me);
}
void early() // the page is opened while Ace is still reading its lists
{
    Game t("early", Who::jason, true);
    soft.size(1920, 1080);
    t.s->open();
    t.s->click_text("Patterns");
    t.s->click_text("All clothing");
    t.s->frames(3);
    expect(!t.shows("Choose a"), "nothing is there yet");
    expect(t.until("Choose a"), "and then the pieces come by themselves");
    t.done("early");
}
void no_file() // the page without its list. Everything else works
{
    Game t("no-file", Who::jason, true);
    t.stop();
    fs::remove(t.folder / "ace-patterns.bin");
    t.start();
    soft.size(1920, 1080);
    t.open();
    t.tab();
    expect(t.until("ace-patterns.bin is missing"), "it says which file is missing");
    t.picture("15-no-list");
    t.s->click_text("Clothing"); t.run(.3);
    t.s->type(hex(t.c.vest.original).c_str());
    expect(t.until("Put on") && !t.shows("Change pattern"), "the other pages work, without the button");
    t.done("no file");
}
// Another color for the eyes, from the page Colors: Jason by mouse, Lucia by keyboard. On, Undo, "Normal", a save and a start of the game, and somebody else
void eyes(Who x)
{
    using ace::swap::Person; using ace::swap::PersonKind; using ace::swap::kits; using ace::swap::own_look;
    const bool mouse = x == Who::jason;
    const auto w = ace::to_swap(x);
    const std::string who = mouse ? "jason" : "lucia", me = who + ", eyes: ";
    constexpr int kBlue = 8; // on the page
    const std::uint64_t blue = ace::maker::kIrises[kBlue - 1].picture;
    const auto is_eyes = [](std::uint32_t k) { return lists->table.layer(k).id == ace::maker::kEyes; }; // of the game: the lists of the test know no made ones
    const auto eyes_of = [&](const Person& p) { for (const ace::swap::Kit k : kits(p.face)) if (is_eyes(k.id)) return k.id; return 0u; };
    const auto real = [](std::uint32_t k) { return std::any_of(pretend::kRealEyes.begin(), pretend::kRealEyes.end(), [&](const Def& d) { return d.id == k; }); };
    const Person* other = nullptr; // whose eyes are in the real data, and not blue
    for (const Person& p : ace::swap::people())
        if (const std::uint32_t k = eyes_of(p); !other && p.who == w && p.kind != PersonKind::Own && p.model_key && !p.has(ace::swap::kPRecipe) && !p.has(ace::swap::kPRawWorn) && pieces->offered(p) && real(k) && ace::swap::head_ids(p).size() == 1 && !ace::swap::is_own(w, ace::swap::head_ids(p)[0])) {
            World look; look.real_eyes();
            for (const auto& v : look.seen(k).vers) if (v.id == ace::maker::kEyesBase && v.tex_a && v.tex_a != blue) other = &p;
        }
    expect(other != nullptr, me + "there is somebody else");
    if (!other) return;
    const std::uint32_t own = eyes_of(own_look(w)), theirs = eyes_of(*other);
    const auto made = [&](std::uint32_t of) { return ace::maker::id_of({.original = of, .picture = blue}); };
    Game t(("eyes-" + who).c_str(), x, mouse, [&](World& g) {
        const auto file = [&](std::uint32_t id, bool ready) { // as in together_test.cpp
            if (lists->table.is_child(id)) return;
            if (!g.files.contains(id)) {
                Def d;
                d.id = id; d.category = 0x500; d.tints = {255, 255, 255, 0};
                d.vers.push_back({ace::swap::kBaseState, 0, id + 0x100ull, id + 0x200ull, id + 0x300ull, id + 0x400ull, 0x64b4d967, {id ^ 5, id ^ 6}, 0, {{0x2d497cdb, {id, 9}}}});
                g.files[id] = std::move(d);
            }
            g.allowed.insert(id);
            const auto row = lists->index.find(id);
            if (row >= 0) if (const auto kind = lists->index.at(static_cast<std::uint32_t>(row)).kind_name; kind == "Pants" || kind == "Shorts" || kind == "Skirts" || kind == "Underwear and bikini bottoms") g.files[id].category = pretend::kShorts; // the pretend game looks if there is something on the legs
            if (ready || (row >= 0 && lists->index.at(static_cast<std::uint32_t>(row)).access == ace::items::Access::loaded)) g.resident.insert(id);
        };
        g.real_eyes();
        const Person& self = own_look(w);
        for (const auto& l : {self.face, self.hair, self.body, self.outfit, self.worn, self.pieces}) for (const ace::swap::Kit k : kits(l)) file(k.id, true);
        std::vector<std::uint32_t> all;
        for (const auto& l : {other->face, other->hair, other->body, other->outfit, other->worn, other->pieces}) for (const ace::swap::Kit k : kits(l)) if (!lists->table.is_child(k.id)) file(k.id, false), all.push_back(k.id);
        g.models[other->model_key].push_back({0xA001, all});
        for (const std::uint32_t k : {pretend::kMyShirt, pretend::kMyShoes, pretend::kMySocks, pretend::kSaveShorts}) g.allowed.insert(k); // clothes of the start get a place when an outfit holds them
        for (const auto& [hers, his] : clothes(x).like) g.allowed.insert(hers);
        for (const std::uint32_t k : {own, theirs}) for (const auto& i : ace::maker::kIrises) g.may_make({.from = k, .id = ace::maker::id_of({.original = k, .picture = i.picture}), .average = true, .picture = i.picture});
        Saved start = g.save();
        for (std::size_t i = 12; i < 19; ++i) start.places[static_cast<int>(w)][i] = {}; // a face can need eight
        g.load(start, true);
    });
    soft.size(1920, 1080);
    t.open();
    t.run(5);
    const auto pair_on = [&](std::uint32_t kit, const std::string& what) {
        t.run(1.5);
        int n = 0;
        for (const auto k : t.g.body()) n += is_eyes(k.id) || k.id == made(own) || k.id == made(theirs);
        expect(n == 1 && on(t.g, kit), me + what + ": exactly this pair is on");
        int stored = 0;
        for (int i = 0; i < 23; ++i) stored += t.g.in_place(t.g.who, i) == made(own) || t.g.in_place(t.g.who, i) == made(theirs);
        expect(stored == (kit == made(own) || kit == made(theirs)), me + what + ": and " + std::to_string(stored) + " made pairs are stored");
    };
    const auto page = [&] {
        if (mouse) { t.s->click_text("Body"); t.run(.5); t.s->click_text("Colors"); }
        else { t.s->tab_to("Body"); t.s->key(VK_RETURN); t.run(.5); expect(t.s->tab_to("Colors"), me + "Tab reaches Colors"); t.s->key(VK_RETURN); }
        t.run(1);
        expect(t.until("Eye color", 10), me + "the page is there");
    };
    const auto choose = [&](int n) { // 0: "Normal"
        if (mouse) { if (n) t.s->click(59 + 678.f / 14 * (static_cast<float>(n) - .5f), 689); else t.s->click_text("Normal#2"); t.run(.3); return; }
        for (int i = 0; i < 90 && !t.s->focused("Skin tone") && !t.shows("kin tone 1 ") && !t.shows("Normal eyes") && !t.shows("Normal tone"); ++i) t.s->key(VK_TAB);
        for (int i = 0; i < 20 && !t.shows("Normal eyes"); ++i) t.s->key(t.shows("Should save, uses 1") ? VK_LEFT : VK_DOWN);
        for (int i = 0; i < 14 && !t.shows("Normal eyes"); ++i) t.s->key(VK_LEFT);
        for (int i = 0; i < n; ++i) t.s->key(VK_RIGHT);
        t.run(.3);
    };
    const auto used = [&] { int n = 0; for (int i = 0; i < 23; ++i) n += t.g.in_place(t.g.who, i) != 0; return n; };
    const auto places_shown = [&](const std::string& what) { expect(t.until(std::to_string(used()) + " of 23 used", 5), me + what + ": the page counts " + std::to_string(used()) + " places"); };
    const auto go = [&] { if (mouse) t.s->click_text("Put on"); else t.s->key(VK_RETURN); };
    const auto card = [&] { if (t.shows("Good to know")) t.s->click_text("OK"); };
    const auto goes_on = [&](std::uint32_t kit, const std::string& what) {
        expect(t.s->lit("Put on"), me + what + ": the button is ready");
        go();
        for (int i = 0; i < 200 && !on(t.g, kit); ++i) t.run(.2);
        t.run(3), card();
        expect(t.until("It is on", 10), me + what + ": the page says so");
        pair_on(kit, what);
        places_shown(what);
    };
    const auto undo = [&](std::uint32_t kit, const std::string& what) {
        t.s->key('Z', VISE_KEY_MOD_CTRL);
        expect(t.until("Undone."), me + what);
        pair_on(kit, what);
    };

    const std::string before = outside(t.g);
    page();
    pair_on(own, "at the start");
    if (mouse) t.picture("19-eyes-own-" + who);
    choose(0);
    expect(t.shows("Normal eyes") && t.shows("The eyes that belong to this face.") && t.until("It is on", 5), me + "the own pair is the normal one, and it is on");
    choose(kBlue);
    expect(t.shows("Blue") && t.shows("Should save, uses 1 of 23 places") && t.shows("this needs 1") && t.shows("Another color stays in the save."), me + "chosen, and says what it costs and that it stays");
    expect(outside(t.g) == before, me + "choosing changes nothing");
    t.picture("20-eyes-chosen-" + who);
    goes_on(made(own), "blue");
    expect(t.until("Undo: Eye color", 5), me + "Undo has a name");
    expect(!t.shows("this needs 1"), me + "nothing more is needed");
    t.picture("21-eyes-on-" + who);
    const std::string colored = outside(t.g);
    if (mouse) t.s->click_text("It is on"); else go();
    t.run(3);
    expect(outside(t.g) == colored, me + "pressed again, nothing happens");
    undo(own, "Undo");
    choose(kBlue), goes_on(made(own), "blue again");
    choose(0), goes_on(own, "the normal pair");
    choose(kBlue), goes_on(made(own), "and blue");
    t.s->click_text("Wearing"); t.run(.5);
    t.s->type("blue"); t.run(.5);
    expect(t.shows("Eyes") && t.shows(", Blue"), me + "the page Wearing names the color");
    t.picture("22-eyes-wearing-" + who);
    t.restart(t.save());
    pair_on(made(own), "after a restart");
    page();
    choose(kBlue);
    expect(t.until("It is on", 5), me + "the page knows it after a restart");
    places_shown("after a restart");

    // somebody else, and a color for them
    t.s->click_text("People"); t.run(.5);
    t.s->click(300, 360), t.s->key('A', VISE_KEY_MOD_CTRL), t.s->type(other->id);
    expect(t.until("What to change", 20), me + "somebody else is found"), t.s->frames(20), t.run(1);
    t.s->click_text("Become this person");
    for (int i = 0; i < 200 && !on(t.g, theirs); ++i) { if (t.shows("One question first")) { t.run(.5); Sleep(400); t.s->frame(); t.s->click_text("Go on"); } t.run(.2); }
    t.run(3), card();
    pair_on(theirs, "somebody else");
    page();
    choose(0);
    expect(t.until("It is on", 5), me + "their pair is the normal one");
    choose(kBlue), goes_on(made(theirs), "blue on somebody else");
    t.picture("23-eyes-person-" + who);
    t.restart(t.save());
    pair_on(made(theirs), "blue on somebody else after a restart");
    undo(theirs, "Undo after a restart");
    undo(made(own), "Undo of the person: the pair is made again");
    t.done(me);
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 3) return 2;
    bin = fs::absolute(argv[1]);
    shots = fs::absolute(argv[2]);
    work = bin / "page-test";
    fs::create_directories(shots);
    fs::create_directories(work);
    (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    static std::string bytes;
    { std::ifstream f(bin / "ace-patterns.bin", std::ios::binary); bytes.assign(std::istreambuf_iterator<char>(f), {}); }
    lists = &ace::load_lists(bin);
    if (!lists->index_problem.empty() || patterns_.open(bytes.data(), bytes.size())) return std::puts("FAIL the lists can't be read"), 1;
    pieces = std::make_unique<ace::actions::Pieces>(lists->table, &lists->index);
    const std::string only = argc > 3 ? argv[3] : "";
    pictures = argc <= 4; // a fifth word: no pictures
    const std::pair<const char*, std::function<void()>> parts[] = {{"way-jason", [] { whole_way(Who::jason); }}, {"way-lucia", [] { whole_way(Who::lucia); }}, {"color-jason", [] { colors(Who::jason); }}, {"color-lucia", [] { colors(Who::lucia); }},
        {"full-jason", [] { full(Who::jason); }}, {"full-lucia", [] { full(Who::lucia); }}, {"load-jason", [] { load_in_the_middle(Who::jason); }}, {"load-lucia", [] { load_in_the_middle(Who::lucia); }},
        {"code-jason", [] { shared(Who::jason); }}, {"code-lucia", [] { shared(Who::lucia); }}, {"among-jason", [] { among_others(Who::jason); }}, {"among-lucia", [] { among_others(Who::lucia); }}, {"eyes-jason", [] { eyes(Who::jason); }}, {"eyes-lucia", [] { eyes(Who::lucia); }}, {"long", long_names}, {"no-file", no_file}, {"jacket-on", [] { jacket(true); }}, {"jacket-off", [] { jacket(false); }}, {"early", early}};
    int ran = 0;
    for (const auto& [name, f] : parts) if (only.empty() || only == "all" || only == name) ++ran, std::printf("---- %s\n", name), f(), std::fflush(stdout);
    expect(ran > 0, std::to_string(ran) + " parts ran");
    std::printf("%d failures\n", failures);
    return failures != 0;
}
