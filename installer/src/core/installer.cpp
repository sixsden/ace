#include "installer.hpp"

#include <algorithm>
#include <future>

namespace {
void still_closed(const Port& port)
{
    const std::vector<std::string> open = open_programs(port);
    if (open.empty())
        return;
    std::string l;
    for (const std::string& o : open)
        l += (l.empty() ? "" : " and ") + o;
    throw Fail(l + (open.size() == 1 ? " is running." : " are running."), "Close " + l + ", then try again. Nothing was changed.");
}

std::string listed(const std::vector<std::string>& l, std::size_t most = 5)
{
    std::string s;
    for (std::size_t i = 0; i < l.size() && i < most; ++i)
        s += (i ? ", " : "") + l[i];
    if (l.size() > most)
        s += " and " + std::to_string(l.size() - most) + " more";
    return s;
}

std::string files(std::size_t n) { return n == 1 ? "1 file" : std::to_string(n) + " files"; }

// VISE writes its saved cars in a new form since 1.2, and 1.1.0 reads only the first form.
bool newer_garage(const std::wstring& plugins)
{
    Json j;
    try {
        const std::wstring f = plugins / L"vise-menu-garage.json";
        return disk::is_file(f) && Json::parse(disk::read_text(f), j) && j["version"].num() > 1;
    } catch (const Fail&) {
        return false;
    }
}

const char* verb(const AceState& a) { return a.what == AceState::none || a.what == AceState::partly ? "Install" : "Update"; }
const char* verb(const ViseState& v) { return v.usable() || v.what == ViseState::too_old ? "Update" : "Install"; }
std::string in_title(const Seen& s, const Choice& c) // the page puts its button together the same way
{
    const std::string a = verb(s.ace), v = verb(s.vise);
    return !c.vise ? a + " Ace" : !c.ace ? v + " VISE" : a == v ? a + " Ace and VISE" : a + " Ace, " + lower(v) + " VISE";
}
}

std::string size_text(std::uint64_t bytes)
{
    const std::uint64_t tenths = (bytes * 10 + (1u << 19)) >> 20;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " MB";
}

const ViseVersion* Installer::version(std::string_view v) const
{
    const auto it = std::ranges::find_if(versions, [&](const ViseVersion& x) { return x.version == v; });
    return it == versions.end() ? nullptr : &*it;
}

Seen Installer::look(const Port& port) const
{
    Seen s;
    s.port = port;
    s.receipt = read_receipt(places.data, port);
    if (s.receipt.vise_by_us && disk::checksum(port.folder / L".vise-install-manifest.json") != s.receipt.vise_list)
        s.receipt.vise_by_us = false; // the folder was made anew, or VISE's own installer was here since
    s.ace = look_at_ace(port, build, s.receipt);
    s.vise = look_at_vise(port, build, s.ace.plugins);
    s.open = open_programs(port);
    return s;
}

News Installer::ask_news() const
{
    News n;
    if (!ask)
        return n;
    const auto answer = [this](const char* address) -> std::optional<std::string> {
        try {
            return ask(address);
        } catch (const std::exception&) { // no internet, or no answer: what is built in is enough
            return std::nullopt;
        }
    };
    auto vise = std::async(std::launch::async, answer, kViseNews);
    const std::optional<std::string> ace = answer(kAceNews), other = vise.get();
    if ((n.vise_heard = other.has_value()))
        read_vise_news(*other, n);
    if ((n.ace_heard = ace.has_value()))
        read_ace_news(*ace, build.version, n);
    return n;
}

bool Installer::take(const News& n)
{
    bool changed = false;
    if (n.vise && compare_versions(n.vise->version, newest()->version) > 0) {
        versions.push_back(*n.vise);
        changed = true;
    }
    if (n.ace && compare_versions(n.ace->version, ace_online ? ace_online->version : build.version) > 0) {
        ace_online = n.ace;
        changed = true;
    }
    if (compare_versions(n.ace_page, build.version) > 0)
        newer_installer = n.ace_page;
    return changed;
}

const ViseVersion* Installer::newest() const
{
    const auto it = std::ranges::max_element(versions, [](const ViseVersion& a, const ViseVersion& b) { return compare_versions(a.version, b.version) < 0; });
    return it == versions.end() ? nullptr : &*it;
}

const ViseVersion* Installer::tried() const
{
    const ViseVersion* out = nullptr; // the newest of them
    for (const ViseVersion& v : versions)
        if (v.tried && (!out || compare_versions(v.version, out->version) > 0))
            out = &v;
    return out;
}

const ViseVersion* Installer::offered(const Seen& s, const std::string& want) const
{
    const ViseVersion* v = want.empty() ? newest() : version(want);
    if (!v)
        return nullptr;
    const int there = s.vise.what == ViseState::none || s.vise.version.empty() ? -1 : compare_versions(s.vise.version, v->version);
    if (s.vise.usable())
        return there < 0 && !s.vise.version.empty() ? v : nullptr;
    return there > 0 ? version(s.vise.version) : v; // the same version again, to repair it
}

const ViseVersion* Installer::way_back(const Seen& s) const
{
    const ViseVersion* v = tried();
    return v && s.vise.usable() && s.vise.record.found && compare_versions(s.vise.version, v->version) > 0 ? v : nullptr;
}

bool Installer::no_list(const Seen& s) const
{
    return tried() && s.vise.usable() && !s.vise.record.found && compare_versions(s.vise.version, tried()->version) > 0;
}

std::optional<AceOffer> Installer::ace_offered(const Seen& s, const std::string& want) const
{
    AceOffer a{build.version, build.label};
    if (ace_online && (want.empty() || want == ace_online->version))
        a = {ace_online->version, ace_online->label, true, ace_online->size};
    if ((!want.empty() && want != a.version) || compare_versions(s.ace.version, a.version) > 0)
        return std::nullopt;
    return a;
}

bool Installer::tick_vise(const Seen& s, const ViseVersion* v) const
{
    if (s.vise.what != ViseState::none && s.vise.version.empty()) // it may be newer
        return false;
    const bool stays = s.vise.usable() && !s.receipt.left.empty() && compare_versions(s.vise.version, s.receipt.left) < 0; // the player went back from that one
    return v && !(stays && compare_versions(v->version, s.receipt.left) <= 0);
}

bool Installer::tick_ace(const Seen& s, const std::optional<AceOffer>& a) const
{
    if (!a || s.ace.what == AceState::other) // an unknown one may be newer
        return false;
    return (s.ace.what != AceState::current && s.ace.what != AceState::newer) || s.ace.off || compare_versions(a->version, s.ace.version) > 0;
}

std::string Installer::about(const Seen& s, const ViseVersion& v) const
{
    const ViseVersion* t = tried();
    const bool unknown = s.vise.what != ViseState::none && s.vise.version.empty();
    const std::string first = unknown ? "The one that is here may be newer. " : "";
    if (!t)
        return first + "This is the version Ace was tried with.";
    if (v.online && !v.tried)
        return first + "Newer than this installer knows. Ace was tried with " + t->version + ", not with this one.";
    const std::string but = v.tried ? "This is the version Ace was tried with." : "Ace was tried with " + t->version + "; this one should load it too.";
    if (unknown)
        return first + but;
    const Port& port = s.port;
    if ((port.kind == "lmb" || port.kind == "tequila" || port.kind == "darner") && compare_versions(v.version, "1.2.0") >= 0)
        return "It repairs crashes with " + port.name + ". " + but;
    return (&v == newest() && !v.tried ? "Newest version. " : "") + but;
}

bool Installer::have_zip(const ViseVersion& v) const
{
    return zips_.contains(v.version) || (vise_inside && sha256(*vise_inside) == v.sha);
}

const ViseVersion& Installer::use_zip(const Bytes& zip)
{
    const ViseBundle b = open_vise(zip, versions);
    zips_[b.version] = std::make_shared<const Bytes>(zip);
    return *version(b.version);
}

ViseBundle Installer::bundle_of(const ViseVersion& v) const
{
    const auto z = zips_.find(v.version);
    return open_vise(z != zips_.end() ? *z->second : *vise_inside, versions);
}

void Installer::count(Plan& p) const
{
    for (const Op& o : p.job.ops)
        if (o.kind == Op::remove)
            ++p.removed;
        else if (o.sha != o.before)
            ++(o.before.empty() ? p.fresh : p.replaced);
}

Plan Installer::plan(const Seen& s, const Choice& c) const
{
    Plan p;
    p.job.folder = s.port.folder;
    if (!c.ace && !c.vise)
        throw Fail("Nothing is chosen.");
    if (!s.port.supported && !c.out)
        throw Fail(s.port.name + " is not supported.", "Ace needs a port that loads VISE through xinput1_4.dll.");
    if (s.receipt.broken)
        p.says.push_back("The installer's own note about this port is damaged. It goes by the files instead.");
    if (c.out) {
        p.title = std::string("Remove ") + (c.ace && c.vise ? "Ace and VISE" : c.ace ? "Ace" : "VISE");
        if (c.ace) {
            plan_ace_out(p.job, s.port, build, s.ace, s.receipt, {c.memory, c.unknown}, p.says);
            if (s.ace.what != AceState::none)
                p.warns.push_back("Clothes that are already in a save stay in that save.");
        }
        if (c.vise) {
            plan_vise_out(p.job, s.port, s.vise, s.receipt, p.says);
            if (!s.vise.mods.empty())
                p.warns.push_back("These stop working without VISE: " + listed(s.vise.mods) + ".");
            if (!c.ace && s.ace.what != AceState::none)
                p.warns.push_back("Ace does not run without VISE.");
        }
    } else {
        p.title = in_title(s, c);
        if (c.vise) {
            const ViseVersion* v = c.back ? way_back(s) : offered(s, c.vise_version);
            if (c.back) {
                if (!v && no_list(s))
                    throw Fail("This VISE has no usable list of its files, so I can't tell which of them have to go.", "Going back is only possible with VISE's own installer.");
                if (!v)
                    throw Fail("There is no newer VISE here to go back from.");
                p.title = "Go back to VISE " + v->version;
                p.says.push_back("Your settings and other mods stay.");
                if (newer_garage(s.ace.plugins))
                    p.warns.push_back("Cars you saved in VISE's menu with the newer version do not show in " + v->version + ", and it can't save new ones while that file is there. The file stays and works again after an update.");
            } else if (!v && !c.vise_version.empty() && !version(c.vise_version))
                throw Fail("VISE " + c.vise_version + " is not offered any more.", "Press Back and choose again.");
            else if (!v && s.vise.usable())
                throw Fail("VISE " + s.vise.version + " is already here and stays as it is.");
            else if (!v)
                throw Fail("VISE " + s.vise.version + " needs a repair, but this installer does not know that version.", "Repair it with VISE's own installer.");
            if (s.vise.what != ViseState::none && s.vise.version.empty())
                p.warns.push_back("I can't tell which version of VISE is here. It may be newer than " + v->version + ". It will be replaced, and copies are kept.");
            if (have_zip(*v))
                plan_vise_in(p.job, s.port, bundle_of(*v), s.vise, p.says, c.back);
            else
                p.fetch = *v;
        } else {
            if (s.vise.what == ViseState::none)
                p.warns.push_back("VISE is missing. Ace does not run without it.");
            else if (!s.vise.usable())
                p.warns.push_back("VISE needs a repair or an update. Ace does not run until then.");
        }
        if (!c.vise && s.vise.usable() && s.vise.version.empty())
            p.warns.push_back("I can't tell which version of VISE is here. Ace needs VISE 1.0.0 or newer.");
        if (c.ace) {
            const std::optional<AceOffer> a = ace_offered(s, c.ace_version);
            if (!a && compare_versions(s.ace.version, c.ace_version.empty() ? build.version : c.ace_version) > 0)
                throw Fail("Ace " + s.ace.version + " is already here. It is newer than this one, so it stays.");
            if (!a)
                throw Fail("Ace " + c.ace_version + " is not offered any more.", "Press Back and choose again.");
            if (s.ace.what == AceState::other)
                p.warns.push_back("The Ace here is a version I don't know. It may be newer than this one. It will be replaced, and a copy is kept.");
            if (a->online && !(ace_new_ && ace_new_->version == a->version))
                p.fetch_ace = ace_online;
            else {
                p.ace = a->online ? &*ace_new_ : &build;
                const AceState now = look_at_ace(s.port, *p.ace, s.receipt);
                p.own_settings = now.settings_changed;
                plan_ace_in(p.job, s.port, *p.ace, now, s.receipt, p.says);
            }
        }
        if (!s.port.tested && c.ace)
            p.warns.push_back("Ace was not tested with this port yet.");
    }
    p.job.title = p.title + " - " + s.port.name;
    count(p);
    return p;
}

void Installer::get_ace(const AceRelease& r, const Progress& progress)
{
    if (!download)
        throw Fail("Ace can't be downloaded here.");
    const Bytes zip = download("Ace", ace_address(r), r.size, progress, *stop);
    if (zip.size() != r.size || sha256(zip) != r.sha)
        throw Fail("The downloaded Ace file is not the one it should be. It was thrown away, and nothing was changed.");
    progress("Unpacking Ace", 0, 1);
    try {
        ace_new_ = open_ace(zip, r, build);
    } catch (const Fail&) {
        ace_online.reset(); // the one in this installer is offered from now on
        throw;
    }
}

void Installer::get_vise(const ViseVersion& v, const Progress& progress)
{
    if (!download)
        throw Fail("VISE can't be downloaded here.");
    const Bytes zip = download("VISE", vise_address(v), v.size, progress, *stop);
    if (zip.size() != v.size || sha256(zip) != v.sha)
        throw Fail("The downloaded VISE file is not the one it should be. It was thrown away, and nothing was changed.", "Try again later, or download it yourself and choose the ZIP here.");
    progress("Unpacking VISE", 0, 1);
    try {
        use_zip(zip);
    } catch (const Fail& f) {
        if (!v.online)
            throw;
        std::erase_if(versions, [&](const ViseVersion& x) { return x.version == v.version; }); // the one before it is offered from now on
        throw Fail(f.what(), "Nothing was changed. Press Back: another version is offered there.");
    }
}

Result Installer::run(const Port& port, const Choice& c, const Progress& progress)
{
    Result r;
    try {
        if (const Recovered before = recover(places.data); before.found && !before.ok)
            throw Fail(before.text, "Close everything that uses the port's folder and start the installer again.");
        still_closed(port);
        Seen s = look(port);
        Plan p = plan(s, c);
        r.title = p.title;
        if (p.fetch || p.fetch_ace) {
            *stop = false;
            if (p.fetch_ace)
                try {
                    get_ace(*p.fetch_ace, progress);
                } catch (const Fail& f) {
                    if (*stop)
                        throw;
                    r.again = ace_online.has_value();
                    if (s.ace.what == AceState::current)
                        throw Fail(f.what(), "Ace " + build.version + " is already here and stays as it is.");
                    if (!ace_offered(s, build.version))
                        throw;
                    r.use_inside = build.version;
                    throw Fail(f.what(), "Nothing was changed. Ace " + build.version + " is inside this installer and needs no internet.");
                }
            if (p.fetch)
                try {
                    get_vise(*p.fetch, progress);
                } catch (const Fail&) {
                    r.again = version(p.fetch->version) != nullptr;
                    throw;
                }
            s = look(port);
            p = plan(s, c);
        }

        const std::wstring note = receipt_file(places.data, port);
        // a VISE that was there before and was only repaired stays someone else's: its folders are not ours
        const bool vise_now = c.vise && !c.out && s.vise.what == ViseState::none, vise_ours = vise_now || (s.receipt.vise_by_us && !(c.vise && c.out));
        const std::string left = c.vise ? c.back ? s.vise.version : std::string() : s.receipt.left;
        const auto add_receipt = [&](Job& job) {
            Json ace = Json::make(), made = Json::list();
            if (p.ace) {
                for (const AceFile& f : p.ace->files)
                    if (!(same(f.name, L"ace.ini") && p.own_settings))
                        ace.set(narrow(f.name), f.sha);
            } else if (!c.ace)
                for (const auto& [n, sha] : s.receipt.ace)
                    ace.set(n, sha);
            const bool any_ace = !ace.members().empty();
            if (!any_ace && !vise_ours && left.empty()) {
                job.remove(note, "record");
                return;
            }
            for (const std::wstring& m : s.receipt.made)
                if (disk::is_folder(m))
                    made.add(narrow(m));
            for (const std::wstring& m : job.made)
                made.add(narrow(m));
            Json j = Json::make();
            j.set("schema", "ace.installer.receipt.v1").set("folder", narrow(port.folder)).set("port", port.name).set("when", now_text());
            j.set("label", p.ace ? p.ace->label : s.receipt.label).set("version", p.ace ? p.ace->version : any_ace ? s.receipt.version : std::string()).set("left", left).set("ace", ace).set("made", made).set("vise", vise_ours);
            const Op* list = job.find(port.folder / L".vise-install-manifest.json");
            j.set("viseList", !vise_ours ? std::string() : list && list->kind == Op::write ? list->sha : s.receipt.vise_list);
            job.write(note, j.dump(1), "record");
        };

        r.nothing = !p.job.changes();
        if (r.nothing && !(p.ace && (s.ace.by_hand || s.receipt.version != p.ace->version))) {
            r.ok = true;
            r.done.push_back(c.out ? "There was nothing to remove." : "Everything was already in place. Nothing had to change.");
        } else {
            const Outcome o = ::run(p.job, places.data, [&] { still_closed(port); }, progress, add_receipt);
            r.ok = o.ok;
            r.taken_back = o.taken_back;
            r.problems = o.problems;
            r.backup = o.backup;
            if (!o.ok) {
                r.error = o.error;
                r.error_next = o.next;
                return r;
            }
            const auto n = [&](const char* group, Op::Kind kind) { return static_cast<std::size_t>(std::ranges::count_if(p.job.ops, [&](const Op& x) { return x.group == group && x.kind == kind; })); };
            if (r.nothing)
                r.done.push_back("Ace was already in place. The installer knows it now.");
            else if (!c.out) {
                if (c.vise) {
                    const std::string now = look(port).vise.version, n_files = " " + files(n("VISE", Op::write)) + " written.";
                    r.done.push_back(s.vise.version.empty() || s.vise.version == now ? "VISE " + now + " is in." + n_files : "VISE " + s.vise.version + " is now " + now + "." + n_files);
                }
                if (c.ace) {
                    const std::string now = p.ace->version, n_files = files(n("Ace", Op::write));
                    r.done.push_back(s.ace.what == AceState::none                               ? "Ace " + now + " is in. " + n_files + " written."
                            : !n("Ace", Op::write)                                              ? "Ace was already up to date."
                            : s.ace.version.empty() || s.ace.version == now ? "Ace is now " + now + ". " + n_files + " replaced."
                                                                                                : "Ace " + s.ace.version + " is now " + now + ". " + n_files + " replaced.");
                }
            } else {
                if (c.ace)
                    r.done.push_back(look(port).ace.what != AceState::none ? "Not all of Ace is gone. " + files(n("Ace", Op::remove)) + " removed. To remove the rest, tick: Also Ace files I do not know." : n("Ace", Op::remove) ? "Ace is gone. " + files(n("Ace", Op::remove)) + " removed." : "There were no files of Ace to remove.");
                if (n("memory", Op::remove))
                    r.done.push_back("What Ace remembered is gone too. " + files(n("memory", Op::remove)) + ".");
                if (c.vise)
                    r.done.push_back("VISE is gone. " + files(n("VISE", Op::remove)) + " removed.");
            }
        }
        r.stays = p.says;
        if (c.back)
            r.stays.insert(r.stays.end(), p.warns.begin(), p.warns.end());
        const Seen after = look(port);
        if (!c.out) {
            if (after.ace.what != AceState::none && after.vise.what == ViseState::on)
                r.next.push_back("Start " + port.name + ". Press Home in the game to open Ace.");
            else if (after.vise.what == ViseState::off)
                r.next.push_back("VISE is switched off, so Ace does not start yet. In the port's folder, rename the file xinput1_4.dll.off to xinput1_4.dll.");
            else if (after.ace.what != AceState::none)
                r.next.push_back("VISE is still missing or damaged. Ace does not run without it.");
            else if (after.vise.what == ViseState::on)
                r.next.push_back("Start " + port.name + " as usual. VISE loads by itself.");
            if (!port.tested && c.ace)
                r.next.push_back("Ace was not tested with this port yet. If the game does not start, remove Ace here again.");
        } else if (c.ace && s.ace.what != AceState::none)
            r.stays.insert(r.stays.begin(), "Clothes that are already in a save stay in that save.");
    } catch (const Crash&) {
        throw;
    } catch (const Fail& f) {
        r.ok = false;
        r.error = f.what();
        r.error_next = f.next;
    } catch (const std::exception& e) {
        r.ok = false;
        r.error = std::string("Something unexpected happened: ") + e.what();
        r.error_next = "Try again.";
    }
    return r;
}

Json Installer::row(const Seen& s) const
{
    static const char* const ace[] = {"No Ace yet", "Ace is in", "Older Ace", "Ace, unknown version", "Ace is not complete", "Ace is in"};
    static const char* const ace_key[] = {"none", "current", "older", "other", "partly", "newer"};
    static const char* const vise_key[] = {"none", "on", "off", "old", "damaged"};
    const std::optional<AceOffer> a = ace_offered(s);
    const ViseVersion* n = offered(s);
    const bool ace_update = s.port.supported && tick_ace(s, a) && !s.ace.off && s.ace.what != AceState::none && s.ace.what != AceState::partly, vise_update = s.port.supported && n && s.vise.usable();
    Json j = Json::make();
    j.set("folder", narrow(s.port.folder)).set("root", narrow(s.port.root)).set("name", s.port.name).set("exe", narrow(s.port.exe)).set("tested", s.port.tested).set("supported", s.port.supported);
    j.set("byHand", s.port.by_hand).set("foundBy", s.port.found_by).set("notes", s.port.notes).set("open", s.open);
    std::string v = s.vise.what == ViseState::none ? "no VISE yet" : "VISE" + (s.vise.version.empty() ? "" : " " + s.vise.version);
    if (s.vise.what == ViseState::off)
        v += ", switched off";
    if (s.vise.what == ViseState::too_old)
        v += ", too old";
    if (s.vise.what == ViseState::damaged)
        v += ", damaged";
    if (vise_update)
        v += ", update to " + n->version;
    std::string t = ace[s.ace.what];
    if (ace_update)
        t = (s.ace.version.empty() ? std::string("Older Ace") : "Ace " + s.ace.version) + (s.ace.version == a->version ? ", update ready" : ", update to " + a->version);
    j.set("aceText", s.port.supported || s.ace.what != AceState::none ? t + (s.ace.off ? ", switched off" : "") : "Not supported");
    j.set("ace", ace_key[s.ace.what]).set("viseText", v).set("vise", vise_key[s.vise.what]).set("aceUpdate", ace_update).set("viseUpdate", vise_update);
    return j;
}

Json Installer::detail(const Seen& s, const std::string& want) const
{
    Json j = row(s);
    j.set("aceOff", s.ace.off).set("aceByHand", s.ace.by_hand).set("unknown", s.ace.unknown).set("memory", s.ace.memory || s.ace.settings_changed);
    j.set("label", build.label).set("preview", build.preview).set("aceVersion", s.ace.version).set("aceVerb", verb(s.ace));
    const std::optional<AceOffer> a = ace_offered(s);
    if (a)
        j.set("aceOffer", Json::make().set("version", a->version).set("label", a->label).set("online", a->online).set("size", size_text(a->size)).set("inside", a->online && s.ace.what != AceState::current && ace_offered(s, build.version) ? build.version : std::string())); // inside: what goes in when the download fails
    j.set("aceTick", tick_ace(s, a));
    j.set("viseVersion", s.vise.version).set("viseNotes", s.vise.notes).set("mods", s.vise.mods).set("viseList", s.vise.record.found).set("viseVerb", verb(s.vise));
    const auto about_it = [&](const ViseVersion& v, const std::string& first) { return Json::make().set("version", v.version).set("size", size_text(v.size)).set("why", first + about(s, v)).set("tried", v.tried).set("here", have_zip(v)).set("address", vise_address(v)); };
    const ViseVersion* v = offered(s, want);
    if (!v)
        v = offered(s);
    if (v)
        j.set("offer", about_it(*v, s.vise.version == v->version ? "The same version again, to repair it. " : ""));
    else if (s.vise.usable())
        if (const ViseVersion* here = version(s.vise.version))
            j.set("viseWhy", about(s, *here));
    j.set("viseTick", tick_vise(s, v));
    if (const ViseVersion* b = way_back(s))
        j.set("back", about_it(*b, ""));
    else if (no_list(s))
        j.set("noBack", "Going back to VISE " + tried()->version + " is only possible with VISE's own installer: the VISE here has no usable list of its files.");
    return j;
}

Json Installer::show(const Plan& p)
{
    Json j = Json::make(), l = Json::list();
    j.set("title", p.title).set("says", p.says).set("warns", p.warns).set("fresh", p.fresh).set("replaced", p.replaced).set("removed", p.removed);
    for (const Op& o : p.job.ops)
        if (o.kind == Op::remove || o.sha != o.before)
            l.add(Json::make().set("do", o.kind == Op::remove ? "remove" : o.before.empty() ? "new" : "replace").set("file", narrow(o.path.substr(p.job.folder.size() + 1))).set("group", o.group));
    j.set("files", l);
    if (p.fetch)
        j.set("fetch", Json::make().set("version", p.fetch->version).set("size", size_text(p.fetch->size)).set("address", vise_address(*p.fetch)));
    if (p.fetch_ace)
        j.set("fetchAce", Json::make().set("version", p.fetch_ace->version).set("size", size_text(p.fetch_ace->size)).set("address", ace_address(*p.fetch_ace)));
    return j;
}

Json Installer::show(const Result& r)
{
    Json j = Json::make();
    j.set("ok", r.ok).set("nothing", r.nothing).set("title", r.title).set("done", r.done).set("next", r.next).set("stays", r.stays).set("problems", r.problems);
    j.set("error", r.error).set("errorNext", r.error_next).set("useInside", r.use_inside).set("again", r.again).set("takenBack", r.taken_back).set("backup", narrow(r.backup));
    return j;
}

std::vector<std::wstring> Installer::save_by_hand(const std::wstring& folder) const
{
    std::wstring to = folder / L"Ace by hand";
    for (int n = 2; disk::exists(to); ++n)
        to = folder / (L"Ace by hand " + std::to_wstring(n));
    disk::make_folders(to);
    std::vector<std::wstring> out;
    for (const AceFile& f : build.files) {
        disk::write_new(to / f.name, f.data->data(), f.data->size());
        out.push_back(to / f.name);
    }
    const std::string text =
        "Ace by hand\r\n\r\n"
        "1. Close the game and its launcher.\r\n"
        "2. Ace needs VISE. If your port does not have it: https://github.com/letilav0/VISE\r\n"
        "3. Open your port's folder. For VODKA that is the folder with vodka.exe.\r\n"
        "4. Copy all files of this folder, except this text, into the folder plugins there.\r\n"
        "   If there is an older Ace, replace all of its files. Never mix two versions.\r\n"
        "5. Start the game. Home opens Ace.\r\n\r\n"
        "To remove Ace, delete the same files again.\r\n";
    disk::write_new(to / L"HOW TO.txt", text.data(), text.size());
    out.push_back(to / L"HOW TO.txt");
    return out;
}
