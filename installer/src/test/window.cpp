// The window's own commands without a window: search, port, plan, run.
//   window <a copy of a port> <a second copy> <folder for settings> <the official VISE-Runner-Bundle ZIP of the newest version>
// The first copy has an older VISE and Ace. It is updated and then cleaned; the second one is only cleaned. Both have to end the same.
#define wWinMain not_started
#include "../win/main.cpp"
#undef wWinMain

namespace {
int bad = 0;
void ok(bool b, const std::string& t) { std::printf("%s %s\n", b ? "ok  " : "FAIL", t.c_str()); bad += !b; }
using Files = std::map<std::string, std::string>;
void walk(const std::wstring& at, const std::string& rel, Files& f)
{
    for (const disk::Entry& e : disk::list(at))
        if (e.folder)
            f[rel + narrow(e.name) + "/"] = "folder", walk(at / e.name, rel + narrow(e.name) + "/", f);
        else
            f[rel + narrow(e.name)] = disk::checksum(at / e.name);
}
Files files(const std::wstring& at) { Files f; walk(at, "", f); return f; }
std::string folder;
Json ask(const std::string& cmd, const char* choice = nullptr)
{
    Json q = Json::make(), c;
    q.set("cmd", cmd).set("folder", folder);
    if (choice)
        Json::parse(choice, c), q.set("choice", c);
    try {
        return answer(cmd, q);
    } catch (const Fail& e) {
        return Json::make().set("FAILED", std::string(e.what()) + " | " + e.next);
    }
}
Json show(const char* title, const Json& j) { std::printf("---- %s\n%s\n", title, j.dump().substr(0, 2500).c_str()); return j; }
}

int wmain(int n, wchar_t** a)
try {
    SetConsoleOutputCP(CP_UTF8);
    if (n != 5)
        return 2;
    const std::wstring one = clean_path(a[1]), two = clean_path(a[2]), env = clean_path(a[3]);
    if (one.find(L"\\installer\\sandbox\\") == one.npos || two.find(L"\\installer\\sandbox\\") == two.npos)
        return 2; // never a real port
    for (const auto& [k, v] : {std::pair{L"LOCALAPPDATA", L"local"}, {L"APPDATA", L"roaming"}, {L"USERPROFILE", L"user"}, {L"TEMP", L"temp"}, {L"TMP", L"temp"}}) {
        disk::make_folders(env / v);
        SetEnvironmentVariableW(k, (env / v).c_str());
    }
    g_only = one;
    set_up_core();
    if (!inside(g_core.places.data, env)) {
        ok(false, "the user folder is the sandbox");
        return 3;
    }
    const Bytes zip = disk::read(clean_path(a[4]));
    const ViseBundle bundle = open_vise(zip, vise_versions());
    std::string asked;
    int say = 0; // 0: no internet, 1: the right file, 2: a wrong one of the right size
    g_core.download = [&](const std::string& name, const std::string& address, std::uint64_t size, const Progress&, const std::atomic<bool>&) -> Bytes {
        asked = address;
        if (!say)
            throw Fail(name + " could not be downloaded.", "Look if the internet works.");
        return say == 1 ? zip : Bytes(static_cast<std::size_t>(size), 7);
    };
    g_core.ask = [](const std::string&) -> std::string { throw Fail("No answer."); };
    ok(!g_core.take(g_core.ask_news()), "no internet: nothing changes");

    const Files before = files(one);
    ok(before == files(two), "both copies are the same");
    const Json found = show("search", ask("search"));
    for (const Json& p : found["ports"].items())
        folder = p["folder"].str();
    const Json p = show("port", ask("port"));
    const std::string old = p["viseVersion"].str();
    ok(p["offer"]["version"].str() == bundle.version && p["viseTick"].yes() && p["viseUpdate"].yes(), "VISE " + bundle.version + " is offered for " + old);
    const char* vise = R"({"vise":true})";
    ok(show("plan", ask("plan", vise))["fetch"]["version"].str() == bundle.version, "it would be downloaded");
    for (say = 0; say < 3; say += 2) {
        const Json r = show(say ? "run: a wrong file arrives" : "run: no internet", ask("run", vise));
        ok(!r["ok"].yes() && r["takenBack"].yes() && files(one) == before, "nothing was changed");
    }
    say = 1;
    ok(show("run: update VISE", ask("run", vise))["ok"].yes() && asked.ends_with("/v" + bundle.version + "/VISE-Runner-Bundle-" + bundle.version + "-windows-x64.zip"), "VISE is updated");
    const Files with = files(one);
    std::size_t same_files = 0, added = 0;
    for (const auto& [name, sha] : before) {
        if (!with.contains(name))
            ok(false, "gone after the update: " + name);
        else if (with.at(name) != sha && !bundle.files.contains(name) && name != ".vise-install-manifest.json")
            ok(false, "changed, and not a file of VISE: " + name);
        same_files += with.contains(name) && with.at(name) == sha;
    }
    std::size_t written = 0;
    for (const auto& [name, sha] : with)
        written += name != ".vise-install-manifest.json" && (!before.contains(name) || before.at(name) != sha);
    if (old == "1.1.0" && bundle.version == "1.2.2")
        ok(written == 22, "22 files are different between VISE 1.1.0 and 1.2.2, and " + std::to_string(written) + " were written");
    for (const auto& [name, sha] : with)
        if (!before.contains(name))
            std::printf("     new: %s\n", name.c_str()), ++added;
    std::printf("     %zu as before, %zu new\n", same_files, added);
    std::size_t right = 0, wrong = 0;
    for (const auto& [name, data] : bundle.files)
        if (with.contains(name) && name != "vise.ini" && !name.starts_with("mods/") && name != "README.md")
            ++(with.at(name) == sha256(*data) ? right : wrong);
    std::printf("     %zu files are the official ones, %zu are not\n", right, wrong);
    ok(right > 100 && !wrong, "every file of VISE is the official one");
    const Json after = show("port after", ask("port"));
    ok(after["viseVersion"].str() == bundle.version && after["vise"].str() == p["vise"].str() && !after["viseUpdate"].yes() && after["ace"].str() == p["ace"].str(), "the port says so");
    ok(after["back"]["version"].str() == "1.1.0", "the way back is offered");
    const char* back = R"({"vise":true,"back":true})";
    ok(show("plan: go back", ask("plan", back))["fetch"]["version"].str() == "1.1.0", "going back would download 1.1.0");
    for (say = 0; say < 3; ++say) {
        const Json r = ask("run", back);
        ok(!r["ok"].yes() && files(one) == with, std::string("going back, ") + (!say ? "no internet" : say == 1 ? "another VISE arrives" : "a wrong file arrives") + ": refused, nothing changed: " + r["error"].str());
    }
    const char* out = R"({"out":true,"ace":true,"vise":true})";
    ok(show("run: remove Ace and VISE", ask("run", out))["ok"].yes(), "Ace and VISE are removed");
    g_only = two;
    set_up_core();
    const Json other = ask("search");
    for (const Json& q : other["ports"].items())
        folder = q["folder"].str();
    ok(ask("run", out)["ok"].yes(), "removed from the second copy, which was never updated");
    const Files x = files(one), y = files(two);
    for (const auto& [name, sha] : x)
        if (!y.contains(name) || y.at(name) != sha)
            std::printf("     only after the update, or different: %s\n", name.c_str());
    for (const auto& [name, sha] : y)
        if (!x.contains(name))
            std::printf("     missing after the update: %s\n", name.c_str());
    ok(x == y, "both copies end the same, file by file");
    ok(!x.contains("vise_core.dll") && !x.contains("plugins/ace.asi") && !x.contains("xinput1_4_orig.dll") && x.at("xinput1_4.dll") == before.at("xinput1_4_orig.dll"), "the loader from before VISE is back, and nothing of VISE is left");
    for (const auto& [name, sha] : before)
        if (!x.contains(name) && !bundle.files.contains(name) && !name.starts_with("plugins/ace"))
            std::printf("     gone, and not in the new VISE: %s\n", name.c_str());
    std::printf("%d failures\n", bad);
    return bad != 0;
} catch (const Fail& e) {
    std::printf("stopped: %s %s\n", e.what(), e.next.c_str());
    return 1;
}
