// Finds the ports on this PC. Only looks, never writes. What is known about each port is in RESEARCH.md.
#pragma once
#include "base.hpp"

struct Port {
    std::wstring root;     // the package the player knows, for example ...\larp-more-better
    std::wstring folder;   // where the game program loads xinput1_4.dll: VISE and Ace go here
    std::wstring exe;      // name of the game program
    std::string name;      // "VODKA"
    std::string kind;      // short name for rules, "vodka"
    std::string found_by;  // "VODKA's own settings"
    bool tested = false;   // Ace was tried on this one
    bool supported = true;
    std::vector<std::string> notes; // plain sentences the player should read
    std::vector<std::wstring> launchers;     // programs that may lie somewhere else
    std::vector<std::wstring> also_runs_in;  // other folders this port starts programs from
    bool shared_root = false; // root is a folder such as Downloads: other programs there have nothing to do with the port
    bool by_hand = false;
};

// Where to look. Tests fill it with made-up folders.
struct Places {
    std::wstring data;    // the installer's own folder
    std::wstring local, roaming, user;
    std::vector<std::wstring> shelves; // folders whose children are looked at: Desktop, Downloads, X:\Games ...
    std::vector<std::wstring> only;    // when filled: nothing else is looked at
    bool running = true;  // also look at running programs
    static Places of_this_pc();
};

// What is in this folder? Also understands bin, plugins and the like inside a port. Empty when it is no port.
std::vector<Port> ports_in(const std::wstring& folder);
// For "Add a folder": says in plain words why it is no port. Accepts an unknown game program after a second look.
Port port_by_hand(const std::wstring& folder);

struct Added { std::wstring folder; };
std::vector<std::wstring> added_folders(const Places& p);
void remember_folder(const Places& p, const std::wstring& folder, bool keep);

std::vector<Port> find_ports(const Places& p);
std::vector<std::string> looked_at(const Places& p); // for the help page

struct Running { std::wstring exe, path; DWORD id; };
std::vector<Running> running_programs();
std::vector<std::string> open_programs(const Port& port); // programs of this port that run now
