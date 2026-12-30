// VISE: what is there, putting it in from its official ZIP, and taking it out by its own list.
// The rules follow VISE's own installer (Install-VISE.cmd, MIT, Copyright (c) 2026 letilav0), so both can work on the same folder.
#pragma once
#include <map>

#include "ace.hpp"

struct ViseVersion {
    std::string version;
    std::uint64_t size = 0;
    std::string sha;
    bool tried = false;  // together with Ace
    bool online = false; // not known when this installer was made: GitHub named it
};
const std::vector<ViseVersion>& vise_versions();
std::string vise_address(const ViseVersion& v);

struct ViseRecord { // VISE's own list of its files
    bool found = false, broken = false;
    std::map<std::string, std::string> files; // relative path with / -> checksum
    std::vector<std::wstring> lists;          // the record files themselves
    std::string orig_sha, orig_action;        // the xinput1_4_orig.dll it kept
    std::string menu;                         // the trainer menu the player chose in VISE's own installer
    std::string version;                      // from the name of the bundle in VISE's list, "" when it is not there
    bool xinput_was_there = false;
    const std::string* sha(std::string_view rel) const;
};
struct ViseState {
    enum What { none, on, off, too_old, damaged } what = none;
    std::string version;            // "" when it can't be told
    ViseRecord record;
    std::vector<std::string> mods;  // other things that need VISE
    std::vector<std::string> notes; // plain sentences
    bool usable() const { return what == on || what == off; }
};
ViseState look_at_vise(const Port& port, const AceBuild& build, const std::wstring& plugins);
bool is_vise_xinput(const Bytes& file);

struct ViseBundle {
    std::string version, name; // name of the folder in the ZIP
    std::map<std::string, Data> files; // only files that are in its list and have the right checksum
    std::string licence;
};
// `zip` has to be one of the known official files. Throws in plain words. One that only GitHub named has to fit this game too.
ViseBundle open_vise(const Bytes& zip, const std::vector<ViseVersion>& known);
ViseBundle read_vise(const Bytes& zip, std::string version); // without the checksum of the ZIP itself

// `back`: an older version takes the place of a newer one, and what only the newer one has goes.
void plan_vise_in(Job& job, const Port& port, const ViseBundle& bundle, const ViseState& state, std::vector<std::string>& says, bool back = false);
void plan_vise_out(Job& job, const Port& port, const ViseState& state, const Receipt& receipt, std::vector<std::string>& says);
