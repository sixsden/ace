// No lists either: every page says that it is not connected.
#include "../src/model.hpp"

namespace ace {
namespace {
class NoCatalog final : public Catalog {
    bool connected(Page) const override { return false; }
    std::vector<Kind> kinds(Page, Who) override { return {}; }
    Found search(const Query&) override { return {}; }
    std::optional<Item> item(ItemId) override { return std::nullopt; }
};
} // namespace
std::unique_ptr<Catalog> connect_catalog(const std::filesystem::path&) { return std::make_unique<NoCatalog>(); }
} // namespace ace
