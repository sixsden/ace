// The files inside the program: a small list in JSON, then everything packed together.
#pragma once
#include "installer.hpp"

struct Payload {
    Json info; // {"version", "label", "preview", "files": [{"name", "size", "sha256"}], ...}
    std::vector<std::pair<std::string, Data>> files;
    Data file(std::string_view name) const; // null when it is not there
};
Bytes pack(const Json& info, const std::vector<std::pair<std::string, Bytes>>& files);
Payload unpack(const void* data, std::size_t size); // checks every file
AceBuild ace_build(const Payload& p);
