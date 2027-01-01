#include "loader.hpp"

#include "input.hpp"

#include <windows.h>

#include <cstring>
#include <exception>

namespace ace {
namespace {
bool open_clipboard()
{
    for (int i = 0; i < 10; ++i, Sleep(10)) // another program may hold it for a moment
        if (OpenClipboard(nullptr))
            return true;
    return false;
}
bool windows_read(std::string& text)
{
    if (!open_clipboard())
        return false;
    bool ok = false;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT))
        if (const auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text = narrow(std::wstring_view(chars, wcsnlen(chars, std::min<std::size_t>(GlobalSize(data) / 2, 65536))));
            GlobalUnlock(data);
            ok = true;
        }
    CloseClipboard();
    return ok;
}
bool windows_write(const std::string& text)
{
    const std::wstring chars = wide(text);
    const std::size_t bytes = (chars.size() + 1) * sizeof(wchar_t);
    const HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!data)
        return false;
    if (void* to = GlobalLock(data)) {
        std::memcpy(to, chars.c_str(), bytes);
        GlobalUnlock(data);
        if (open_clipboard()) {
            EmptyClipboard();
            const bool ok = SetClipboardData(CF_UNICODETEXT, data) != nullptr;
            CloseClipboard();
            if (ok)
                return true; // the clipboard owns the memory now
        }
    }
    GlobalFree(data);
    return false;
}
} // namespace
bool (*read_clipboard)(std::string&) = windows_read;
bool (*write_clipboard)(const std::string&) = windows_write;

void Loader::start(std::filesystem::path folder)
{
    folder_ = std::move(folder);
    thread_ = std::thread([this] { run(); });
}
void Loader::stop()
{
    if (!thread_.joinable())
        return;
    {
        std::lock_guard lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
}
void Loader::look_up(const Browse& what)
{
    {
        std::lock_guard lock(mutex_);
        if (ask_ == what && (asked_ || shown_))
            return;
        ask_ = what;
        asked_ = true;
    }
    wake_.notify_all();
}
std::shared_ptr<const Shown> Loader::shown() const
{
    std::lock_guard lock(mutex_);
    return shown_;
}
void Loader::check_hash(const HashQuestion& question)
{
    {
        std::lock_guard lock(mutex_);
        hash_ask_ = question;
    }
    wake_.notify_all();
}
std::shared_ptr<const HashAnswer> Loader::hash_answer() const
{
    std::lock_guard lock(mutex_);
    return hash_answer_;
}
void Loader::paste_into(int field)
{
    {
        std::lock_guard lock(mutex_);
        paste_field_ = field;
    }
    wake_.notify_all();
}
void Loader::copy(std::string text, std::string say_when_done)
{
    {
        std::lock_guard lock(mutex_);
        copy_ = std::move(text);
        copy_say_ = std::move(say_when_done);
        copy_wanted_ = true;
    }
    wake_.notify_all();
}
bool Loader::pasted(int& field, std::string& text)
{
    std::lock_guard lock(mutex_);
    if (pasted_field_ < 0)
        return false;
    field = std::exchange(pasted_field_, -1);
    text = std::move(pasted_);
    return true;
}
bool Loader::copied(bool& ok, std::string& say)
{
    std::lock_guard lock(mutex_);
    if (!std::exchange(copy_done_, false))
        return false;
    ok = copy_ok_;
    say = std::move(copied_say_);
    return true;
}

void Loader::run()
{
    std::unique_ptr<Catalog> catalog; // made at the first question, so that starting the game is not slowed down
    Query last_query;
    Found about;
    std::vector<ItemId> items;
    std::vector<Kind> kinds;
    std::array<std::shared_ptr<const std::vector<Item>>, 2> tones; // by Who
    bool have = false;
    std::shared_ptr<const Shown> before; // the last page goes away on this thread: with all its colours it can be thousands of texts
    std::unique_lock lock(mutex_);
    while (true) {
        wake_.wait(lock, [this] { return quit_ || asked_ || hash_ask_ || paste_field_ >= 0 || copy_wanted_; });
        if (quit_)
            return;
        if (copy_wanted_) {
            copy_wanted_ = false;
            const std::string text = std::move(copy_), say = std::move(copy_say_);
            lock.unlock();
            const bool ok = write_clipboard(text);
            lock.lock();
            copy_done_ = true;
            copy_ok_ = ok;
            copied_say_ = say;
            continue;
        }
        if (paste_field_ >= 0) {
            const int field = std::exchange(paste_field_, -1);
            lock.unlock();
            std::string text;
            if (!read_clipboard(text))
                text.clear();
            lock.lock();
            pasted_field_ = field;
            pasted_ = std::move(text);
            continue;
        }
        if (hash_ask_) {
            const HashQuestion question = std::move(*hash_ask_);
            hash_ask_.reset();
            lock.unlock();
            auto answer = std::make_shared<HashAnswer>();
            try {
                if (!catalog)
                    catalog = connect_catalog(folder_);
                *answer = catalog->check_hash(question);
            } catch (const std::exception&) {
                *answer = {};
                answer->says = "Something went wrong inside Ace. Try again.";
            }
            answer->of = question;
            lock.lock();
            hash_answer_ = std::move(answer);
            continue;
        }
        asked_ = false;
        const Browse ask = ask_;
        lock.unlock();
        auto out = std::make_shared<Shown>();
        out->of = ask;
        try {
            if (!catalog)
                catalog = connect_catalog(folder_);
            out->connected = catalog->connected(ask.query.page);
            out->sliders = catalog->sliders_label();
            if (ask.query.page == Page::people)
                out->hash = catalog->hash_page();
            if (out->connected)
                out->problem = catalog->problem(ask.query.page);
            if (ask.query.page == Page::body && out->problem.empty()) {
                auto& mine = tones[static_cast<std::size_t>(ask.query.who)];
                if (!mine)
                    mine = std::make_shared<const std::vector<Item>>(catalog->skin_tones(ask.query.who));
                out->tones = mine;
            }
            if (out->connected && out->problem.empty()) {
                if (!have || !(last_query == ask.query)) {
                    have = false;
                    kinds = catalog->kinds(ask.query.page, ask.query.who);
                    about = catalog->search(ask.query);
                    items = std::exchange(about.items, {});
                    last_query = ask.query;
                    have = true;
                }
                out->kinds = kinds;
                out->total = static_cast<int>(items.size());
                out->found = about;
                const std::size_t first = static_cast<std::size_t>(std::max(0, ask.page)) * kCards;
                const auto read = [&](ItemId id) {
                    auto item = catalog->item(id);
                    return item ? std::move(*item) : Item{.id = id, .name = "This item can't be read", .shape = "tee"};
                };
                for (std::size_t i = first; i < items.size() && i < first + kCards; ++i) {
                    out->cards.push_back(read(items[i]));
                    std::vector<Item>& family = out->families.emplace_back();
                    for (const ItemId id : catalog->family(ask.query, items[i]))
                        family.push_back(read(id));
                }
            }
        } catch (const std::exception&) {
            *out = {};
            out->of = ask;
            out->connected = true;
            out->problem = "Something went wrong inside Ace. Restart the game to try again.";
        }
        before.reset();
        lock.lock();
        before = std::exchange(shown_, std::move(out));
    }
}

} // namespace ace
