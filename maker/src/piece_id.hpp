#pragma once
#include "ace/maker/maker.hpp"
#include <string>

namespace ace::maker {
std::array<uint8_t, 32> sha256(const std::string& text);
} // namespace ace::maker
