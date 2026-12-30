#include "net.hpp"

#include <shlwapi.h>
#include <winhttp.h>

bool fetch_allows_this_pc = false;

namespace {
struct Web {
    HINTERNET h = nullptr;
    explicit Web(HINTERNET x = nullptr) : h(x) {}
    ~Web() { reset(nullptr); }
    void reset(HINTERNET x)
    {
        if (h)
            WinHttpCloseHandle(h);
        h = x;
    }
    Web(const Web&) = delete;
    Web& operator=(const Web&) = delete;
};
struct No { DWORD error, status; }; // no connection (error), or the page says no (status)

bool this_pc(std::wstring_view host) { return fetch_allows_this_pc && host == L"127.0.0.1"; }
bool allowed(const std::wstring& host) // GitHub hands its files out from hosts of its own
{
    const std::wstring h = lower(host);
    return h == L"github.com" || h.ends_with(L".github.com") || h.ends_with(L".githubusercontent.com") || this_pc(h);
}

struct Question {
    Web session, to, ask;

    // Every move to another address is looked at here, not by Windows.
    void open(std::wstring url, int patience)
    {
        session.reset(WinHttpOpen(L"Ace-Installer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
        if (!session.h)
            throw No{GetLastError(), 0};
        WinHttpSetTimeouts(session.h, patience, patience, patience, patience);
        for (int moves = 0; moves < 6; ++moves) {
            wchar_t host[256] = {}, path[4096] = {}, more[4096] = {};
            URL_COMPONENTS u{sizeof u};
            u.lpszHostName = host;
            u.dwHostNameLength = 256;
            u.lpszUrlPath = path;
            u.dwUrlPathLength = 4096;
            u.lpszExtraInfo = more;
            u.dwExtraInfoLength = 4096;
            if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u))
                throw Fail("The address is not a web address.");
            const bool test = this_pc(host);
            if (u.nScheme != INTERNET_SCHEME_HTTPS && !test)
                throw Fail("The address is not a safe https address.");
            if (!allowed(host))
                throw Fail("The address leads away from GitHub, so nothing was downloaded.");
            ask.reset(nullptr);
            to.reset(WinHttpConnect(session.h, host, u.nPort, 0));
            if (!to.h)
                throw No{GetLastError(), 0};
            ask.reset(WinHttpOpenRequest(to.h, L"GET", (std::wstring(path) + more).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, test ? 0 : WINHTTP_FLAG_SECURE));
            if (!ask.h)
                throw No{GetLastError(), 0};
            DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, no = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
            if (!WinHttpSetOption(ask.h, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never) || !WinHttpSetOption(ask.h, WINHTTP_OPTION_DISABLE_FEATURE, &no, sizeof no))
                throw No{GetLastError(), 0};
            if (!WinHttpSendRequest(ask.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(ask.h, nullptr))
                throw No{GetLastError(), 0};
            DWORD status = 0, n = sizeof status;
            WinHttpQueryHeaders(ask.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &n, nullptr);
            if (status == 200)
                return;
            wchar_t next[8192] = {}, whole[8192] = {};
            n = sizeof next;
            if (status < 301 || status > 308 || !WinHttpQueryHeaders(ask.h, WINHTTP_QUERY_LOCATION, nullptr, next, &n, nullptr))
                throw No{0, status};
            DWORD size = 8192;
            if (!UrlCombineW(url.c_str(), next, whole, &size, 0))
                url = whole;
            else
                throw No{0, status};
        }
        throw No{0, 310};
    }
    // What has arrived so far. WinHttpReadData alone waits until the whole buffer is full, however slow the other side is.
    bool some(void* to_here, std::size_t room, DWORD& got)
    {
        DWORD there = 0;
        got = 0;
        return WinHttpQueryDataAvailable(ask.h, &there) && (!there || WinHttpReadData(ask.h, to_here, std::min(there, static_cast<DWORD>(room)), &got));
    }
};

std::string by_hand(const std::string& name)
{
    return name == "VISE" ? "Look if the internet works and try again. Or press Back: 'See the page' has the ZIP, and 'I have the ZIP' takes it." : "Look if the internet works and try again.";
}
}

Bytes fetch(const std::string& name, const std::string& address, std::uint64_t size, const Progress& progress, const std::atomic<bool>& stop)
{
    const auto fail = [&](const No& no) {
        if (stop)
            throw Fail("Stopped. Nothing was changed.");
        if (no.status)
            throw Fail("The " + name + " page does not have this file right now (answer " + std::to_string(no.status) + ").", by_hand(name));
        if (no.error == ERROR_WINHTTP_SECURE_FAILURE)
            throw Fail("The connection to the " + name + " page is not safe, so nothing was downloaded.", "Check the date and time of this PC and try again.");
        throw Fail(name + " could not be downloaded.", by_hand(name) + " (" + std::to_string(no.error) + ")");
    };
    const std::string step = "Downloading " + name;
    progress(step, 0, static_cast<std::size_t>(size));
    Question q;
    Bytes out;
    try {
        q.open(wide(address), 15000);
        out.reserve(static_cast<std::size_t>(size));
        std::vector<std::uint8_t> part(1 << 16);
        for (;;) {
            if (stop)
                throw No{0, 0};
            DWORD got = 0;
            if (!q.some(part.data(), part.size(), got))
                throw No{GetLastError(), 0};
            if (!got)
                break;
            if (out.size() + got > size)
                throw Fail("The downloaded file is larger than " + name + " is. It was thrown away.", by_hand(name));
            out.insert(out.end(), part.begin(), part.begin() + got);
            progress(step, out.size(), static_cast<std::size_t>(size));
        }
    } catch (const No& no) {
        fail(no);
    }
    if (out.size() != size)
        throw Fail("The download stopped too early.", by_hand(name));
    return out;
}

std::string fetch_text(const std::string& address, std::size_t most)
{
    const ULONGLONG until = GetTickCount64() + 12000;
    Question q;
    std::string out;
    try {
        q.open(wide(address), 5000);
        std::vector<char> part(1 << 16);
        for (;;) {
            DWORD got = 0;
            if (!q.some(part.data(), part.size(), got))
                throw No{GetLastError(), 0};
            if (!got)
                return out;
            if (out.size() + got > most || GetTickCount64() > until)
                throw Fail("The answer is too long.");
            out.append(part.data(), got);
        }
    } catch (const No& no) {
        throw Fail("No answer (" + std::to_string(no.status ? no.status : no.error) + ").");
    }
}
