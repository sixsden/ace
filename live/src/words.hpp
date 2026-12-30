#pragma once
#include "ace/swap/swap.hpp"
#include <cstdio>

namespace ace::live {
inline std::string hex(uint32_t v) { char b[12]; std::snprintf(b, sizeof b, "%08x", v); return b; }
inline const char* name_of(swap::Who w) { return w == swap::Who::Lucia ? "Lucia" : "Jason"; }
} // namespace ace::live
