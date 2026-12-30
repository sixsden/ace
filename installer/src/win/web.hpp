// A small WebView2 host: one page, served from memory, nothing else can be opened in it.
#pragma once
#include <functional>
#include <string>

#include "../core/base.hpp"

struct Page {
    std::function<Data(const std::string& name)> file;       // "index.html" -> its bytes, null when there is none
    std::function<void(const std::string& message)> message; // JSON from the page
    std::function<void()> ready;                             // the first page is on its way
    std::function<void(const std::string& why)> failed;      // no WebView2, or it stopped
};

std::wstring web_runtime();                                   // folder of the installed WebView2, "" when there is none
void web_open(HWND window, const std::wstring& data, Page page);
void web_send(const std::string& json);                       // to the page; from the window's thread
void web_fit(HWND window);
void web_moved();
void web_focus();
void web_picture(const std::wstring& png, std::function<void(bool)> done); // for the tests
void web_run(const std::wstring& script);                    // for the tests
void web_close();
