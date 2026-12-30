// Puts the pieces together: one object the window, the command line and the tests all use.
#pragma once
#include <atomic>

#include "news.hpp"

struct Choice {
    bool out = false;    // false: put in, true: take out
    bool ace = false, vise = false;
    bool memory = false; // with out: also what Ace remembered
    bool unknown = false; // with out: also Ace files of an unknown version
    bool back = false;    // VISE goes back to the version Ace was tried with
    std::string ace_version, vise_version; // the ones the player was shown. Empty: the newest
};

struct Seen { // everything known about one port at this moment
    Port port;
    Receipt receipt;
    AceState ace;
    ViseState vise;
    std::vector<std::string> open; // programs of the port that run
};

struct AceOffer {
    std::string version, label;
    bool online = false;     // not in this installer
    std::uint64_t size = 0;  // to download
};

struct Plan {
    Job job;
    std::string title;                // "Install Ace and VISE"
    std::vector<std::string> says;    // what the player should know
    std::vector<std::string> warns;   // the same, but it matters more
    std::optional<ViseVersion> fetch;    // VISE has to be downloaded first; its files are not in `job` yet
    std::optional<AceRelease> fetch_ace; // the same with Ace
    const AceBuild* ace = nullptr;       // the build that goes in
    bool own_settings = false;           // ace.ini is the player's and stays
    std::size_t fresh = 0, replaced = 0, removed = 0;
};

struct Result {
    bool ok = false, nothing = false;
    std::string title;
    std::vector<std::string> done, next, stays, problems;
    std::string error, error_next;
    std::string use_inside; // Ace could not be downloaded, but this version is in the installer
    bool again = true;      // trying the same once more makes sense
    bool taken_back = true;
    std::wstring backup;
};

class Installer {
public:
    Places places;
    AceBuild build;                      // the Ace in this installer. The installer has the same version
    std::optional<AceRelease> ace_online; // a newer one on GitHub
    std::string newer_installer;         // its version, "" when this is the newest one
    std::vector<ViseVersion> versions = vise_versions(); // tests put a made-up one here
    Data vise_inside;   // the official ZIP, if this build carries it
    std::function<std::string(const std::string& address)> ask; // a list of releases. Tests answer themselves
    std::function<Bytes(const std::string& name, const std::string& address, std::uint64_t size, const Progress& progress, const std::atomic<bool>& stop)> download;
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false); // set to cancel a download

    News ask_news() const;    // takes a few seconds and never fails. Touches nothing, so another thread may do it
    bool take(const News& n); // true when there is something new

    Seen look(const Port& port) const;
    const ViseVersion* offered(const Seen& s, const std::string& want = {}) const; // null: nothing better than what is there
    const ViseVersion* way_back(const Seen& s) const; // null: there is nothing to go back from
    bool no_list(const Seen& s) const; // there is, but without VISE's list of its files nobody knows what has to go
    std::optional<AceOffer> ace_offered(const Seen& s, const std::string& want = {}) const;
    bool tick_vise(const Seen& s, const ViseVersion* v) const; // ticked by itself?
    bool tick_ace(const Seen& s, const std::optional<AceOffer>& a) const;
    std::string about(const Seen& s, const ViseVersion& v) const; // was Ace tried with it?
    bool have_zip(const ViseVersion& v) const; // no download needed
    const ViseVersion& use_zip(const Bytes& zip); // the player picked a downloaded file
    Plan plan(const Seen& s, const Choice& c) const;
    Result run(const Port& port, const Choice& c, const Progress& progress);

    Json row(const Seen& s) const;    // for the list of ports
    Json detail(const Seen& s, const std::string& vise = {}) const; // for the page of one port. `vise`: a version the player picked
    static Json show(const Plan& p);
    static Json show(const Result& r);
    std::vector<std::wstring> save_by_hand(const std::wstring& folder) const; // Ace's files and a short how-to, for people without the window

private:
    ViseBundle bundle_of(const ViseVersion& v) const;
    void get_ace(const AceRelease& r, const Progress& progress);
    void get_vise(const ViseVersion& v, const Progress& progress);
    const ViseVersion* newest() const;
    const ViseVersion* tried() const;
    std::map<std::string, Data> zips_; // version -> picked or downloaded ZIP
    std::optional<AceBuild> ace_new_;  // downloaded and checked
    void count(Plan& p) const;
    const ViseVersion* version(std::string_view v) const;
};

std::string size_text(std::uint64_t bytes); // "18.2 MB"
