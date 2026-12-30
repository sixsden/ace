#include "data.hpp"
namespace ace::index {
namespace {
#include "../generated/index_data.inc"
}
Data real_data() { return {kModels, kKnown, kKidPieces, kNamed, kQuickRows, kBlank}; }
} // namespace ace::index
