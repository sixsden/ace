// Ace's own files: what is there, what would be written, what would be removed.
#pragma once
#include <map>

#include "engine.hpp"
#include "ports.hpp"

struct AceFile {
    std::wstring name;
    Data data;
    std::string sha;
};
struct AceBuild { // what this installer carries
    std::string version;   // "0.1.0"
    std::string label;     // "30 December 2026"
    bool preview = true;
    std::vector<AceFile> files;
    std::map<std::string, std::string> known; // checksum of a file of an earlier build -> its name
    const AceFile* file(std::wstring_view name) const;
};

// What the installer wrote down about a port. One file for each port folder.
struct Receipt {
    bool found = false, broken = false;
    std::string when, label, version;       // of the Ace that was put in
    std::map<std::string, std::string> ace; // name -> checksum
    std::vector<std::wstring> made;         // folders that were not there before
    bool vise_by_us = false;
    std::string vise_list; // checksum of the list of VISE files this installer wrote
    std::string left;      // the VISE the player went back from: it is not offered by itself again
};
std::wstring receipt_file(const std::wstring& data, const Port& port);
Receipt read_receipt(const std::wstring& data, const Port& port);

struct AceState {
    enum What { none, current, older, other, partly, newer } what = none; // compared with the build that is asked about
    std::string version;       // "" when it can't be told
    bool off = false;          // ace.asi lies in plugins\.disabled
    bool by_hand = false;      // here, but not put in by this installer
    std::wstring plugins;      // full path of the plugin folder
    bool settings_changed = false; // ace.ini is the player's own
    bool memory = false;       // ace-files or ace.log are there
    std::vector<std::string> unknown; // files with an Ace name and unknown content
    std::vector<std::string> others;  // ace-* files of test tools
};

// The plugin folder can be moved in vise.ini.
std::wstring plugin_folder(const Port& port);
AceState look_at_ace(const Port& port, const AceBuild& build, const Receipt& receipt);

void plan_ace_in(Job& job, const Port& port, const AceBuild& build, const AceState& state, const Receipt& receipt, std::vector<std::string>& says);
struct AceOut { bool memory = false, unknown = false; };
void plan_ace_out(Job& job, const Port& port, const AceBuild& build, const AceState& state, const Receipt& receipt, AceOut options, std::vector<std::string>& says);
