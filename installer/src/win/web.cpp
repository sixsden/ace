#include "web.hpp"

#include <algorithm>
#include <objidl.h>
#include <shlwapi.h>
#include <wrl.h>

// The few interfaces of WebView2 that are needed here, written down by hand after Microsoft's WebView2.h (BSD licence, see licenses/NOTICE.txt),
// because its SDK is not part of Visual Studio. The order of the functions matters. `_Name` marks one that is not used.
#define UNUSED(name) virtual HRESULT STDMETHODCALLTYPE _##name() = 0
#define GONE(name) UNUSED(add_##name); UNUSED(remove_##name)
using Token = std::int64_t;

MIDL_INTERFACE("e562e4f0-d7fa-43ac-8d71-c05150499f00") IWebSettings : IUnknown
{
#define SWITCH(name) virtual HRESULT STDMETHODCALLTYPE get_##name(BOOL*) = 0; virtual HRESULT STDMETHODCALLTYPE put_##name(BOOL) = 0
    SWITCH(IsScriptEnabled); SWITCH(IsWebMessageEnabled); SWITCH(AreDefaultScriptDialogsEnabled); SWITCH(IsStatusBarEnabled); SWITCH(AreDevToolsEnabled);
    SWITCH(AreDefaultContextMenusEnabled); SWITCH(AreHostObjectsAllowed); SWITCH(IsZoomControlEnabled); SWITCH(IsBuiltInErrorPageEnabled);
};
MIDL_INTERFACE("0f99a40c-e962-4207-9e92-e3d542eff849") IWebMessageArgs : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE get_Source(LPWSTR*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_WebMessageAsJson(LPWSTR*) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetWebMessageAsString(LPWSTR*) = 0;
};
MIDL_INTERFACE("97055cd4-512c-4264-8b5f-e3f446cea6a5") IWebRequest : IUnknown { virtual HRESULT STDMETHODCALLTYPE get_Uri(LPWSTR*) = 0; };
MIDL_INTERFACE("453e667f-12c7-49d4-be6d-ddbe7956f57a") IWebRequestArgs : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE get_Request(IWebRequest**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Response(IUnknown**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Response(IUnknown*) = 0;
};
MIDL_INTERFACE("5b495469-e119-438a-9b18-7604f25f2e49") IWebNavigationArgs : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE get_Uri(LPWSTR*) = 0;
    UNUSED(get_IsUserInitiated); UNUSED(get_IsRedirected); UNUSED(get_RequestHeaders); UNUSED(get_Cancel);
    virtual HRESULT STDMETHODCALLTYPE put_Cancel(BOOL) = 0;
};
MIDL_INTERFACE("34acb11c-fc37-4418-9132-f9c21d1eafb9") IWebNewWindowArgs : IUnknown
{
    UNUSED(get_Uri); UNUSED(put_NewWindow); UNUSED(get_NewWindow);
    virtual HRESULT STDMETHODCALLTYPE put_Handled(BOOL) = 0;
};
MIDL_INTERFACE("76eceacb-0462-4d94-ac83-423a6793775e") IWebView : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE get_Settings(IWebSettings**) = 0;
    UNUSED(get_Source);
    virtual HRESULT STDMETHODCALLTYPE Navigate(LPCWSTR) = 0;
    UNUSED(NavigateToString);
    virtual HRESULT STDMETHODCALLTYPE add_NavigationStarting(IUnknown*, Token*) = 0; UNUSED(remove_NavigationStarting);
    GONE(ContentLoading); GONE(SourceChanged); GONE(HistoryChanged); GONE(NavigationCompleted); GONE(FrameNavigationStarting); GONE(FrameNavigationCompleted); GONE(ScriptDialogOpening); GONE(PermissionRequested);
    virtual HRESULT STDMETHODCALLTYPE add_ProcessFailed(IUnknown*, Token*) = 0; UNUSED(remove_ProcessFailed);
    UNUSED(AddScript); UNUSED(RemoveScript); 
    virtual HRESULT STDMETHODCALLTYPE ExecuteScript(LPCWSTR, IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CapturePreview(int, IStream*, IUnknown*) = 0;
    UNUSED(Reload);
    virtual HRESULT STDMETHODCALLTYPE PostWebMessageAsJson(LPCWSTR) = 0;
    UNUSED(PostWebMessageAsString);
    virtual HRESULT STDMETHODCALLTYPE add_WebMessageReceived(IUnknown*, Token*) = 0; UNUSED(remove_WebMessageReceived);
    UNUSED(CallDevToolsProtocolMethod); UNUSED(get_BrowserProcessId); UNUSED(get_CanGoBack); UNUSED(get_CanGoForward); UNUSED(GoBack); UNUSED(GoForward); UNUSED(GetDevToolsProtocolEventReceiver); UNUSED(Stop);
    virtual HRESULT STDMETHODCALLTYPE add_NewWindowRequested(IUnknown*, Token*) = 0; UNUSED(remove_NewWindowRequested);
    GONE(DocumentTitleChanged); UNUSED(get_DocumentTitle); UNUSED(AddHostObjectToScript); UNUSED(RemoveHostObjectFromScript); UNUSED(OpenDevToolsWindow);
    GONE(ContainsFullScreenElementChanged); UNUSED(get_ContainsFullScreenElement);
    virtual HRESULT STDMETHODCALLTYPE add_WebResourceRequested(IUnknown*, Token*) = 0; UNUSED(remove_WebResourceRequested);
    virtual HRESULT STDMETHODCALLTYPE AddWebResourceRequestedFilter(LPCWSTR, int) = 0;
};
MIDL_INTERFACE("4d00c0d1-9434-4eb6-8078-8697a560334f") IWebController : IUnknown
{
    UNUSED(get_IsVisible);
    virtual HRESULT STDMETHODCALLTYPE put_IsVisible(BOOL) = 0;
    UNUSED(get_Bounds);
    virtual HRESULT STDMETHODCALLTYPE put_Bounds(RECT) = 0;
    UNUSED(get_ZoomFactor); UNUSED(put_ZoomFactor); GONE(ZoomFactorChanged); UNUSED(SetBoundsAndZoomFactor);
    virtual HRESULT STDMETHODCALLTYPE MoveFocus(int) = 0;
    GONE(MoveFocusRequested); GONE(GotFocus); GONE(LostFocus); GONE(AcceleratorKeyPressed); UNUSED(get_ParentWindow); UNUSED(put_ParentWindow);
    virtual HRESULT STDMETHODCALLTYPE NotifyParentWindowPositionChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CoreWebView2(IWebView**) = 0;
};
struct WebColor { BYTE a, r, g, b; };
MIDL_INTERFACE("c979903e-d4ca-4228-92eb-47ee3fa96eab") IWebController2 : IWebController
{
    UNUSED(get_DefaultBackgroundColor);
    virtual HRESULT STDMETHODCALLTYPE put_DefaultBackgroundColor(WebColor) = 0;
};
MIDL_INTERFACE("b96d755e-0319-4e92-a296-23436f46a1fc") IWebEnvironment : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE CreateController(HWND, IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateWebResourceResponse(IStream*, int, LPCWSTR, LPCWSTR, IUnknown**) = 0;
};
// What WebView2 calls back. Two kinds: one for finished work, one for events.
MIDL_INTERFACE("4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d") IOnEnvironment : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT, IWebEnvironment*) = 0; };
MIDL_INTERFACE("6c4819f3-c9b7-4260-8127-c9f5bde7f68c") IOnController : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT, IWebController*) = 0; };
MIDL_INTERFACE("697e05e9-3d8f-45fa-96f4-8ffe1ededaf5") IOnPicture : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT) = 0; };
MIDL_INTERFACE("57213f19-00e6-49fa-8e07-898ea01ecbd2") IOnMessage : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(IWebView*, IWebMessageArgs*) = 0; };
MIDL_INTERFACE("ab00b74c-15f1-4646-80e8-e76341d25d71") IOnRequest : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(IWebView*, IWebRequestArgs*) = 0; };
MIDL_INTERFACE("9adbe429-f36d-432b-9ddc-f8881fbd76e3") IOnNavigation : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(IWebView*, IWebNavigationArgs*) = 0; };
MIDL_INTERFACE("d4c185fe-c81c-4989-97af-2d3fa7ab5651") IOnNewWindow : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(IWebView*, IWebNewWindowArgs*) = 0; };
MIDL_INTERFACE("8155a9a4-1474-4a86-8cae-151b0fa6b8ca") IWebFailedArgs : IUnknown { virtual HRESULT STDMETHODCALLTYPE get_ProcessFailedKind(int*) = 0; };
MIDL_INTERFACE("79e0aea4-990b-42d9-aa1d-0fcc2e5bc7f1") IOnProcessFailed : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(IWebView*, IUnknown*) = 0; };

namespace {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

ComPtr<IWebEnvironment> g_environment;
ComPtr<IWebController> g_controller;
ComPtr<IWebView> g_view;
Page g_page;
constexpr const wchar_t* kHome = L"https://ace.invalid/"; // .invalid can never exist on the internet

std::wstring take(LPWSTR s)
{
    std::wstring r = s ? s : L"";
    CoTaskMemFree(s);
    return r;
}

void fit_to(HWND window)
{
    RECT r;
    GetClientRect(window, &r);
    if (g_controller)
        g_controller->put_Bounds(r);
}

HRESULT answer(IWebRequestArgs* args)
{
    ComPtr<IWebRequest> request;
    LPWSTR uri = nullptr;
    if (FAILED(args->get_Request(&request)) || FAILED(request->get_Uri(&uri)))
        return S_OK;
    std::wstring url = take(uri);
    url = url.substr(0, url.find_first_of(L"?#"));
    Data d;
    std::string name;
    if (url.starts_with(kHome)) {
        name = narrow(url.substr(std::wstring_view(kHome).size()));
        if (name.empty())
            name = "index.html";
        d = g_page.file(name);
    }
    const auto ends = [&](std::string_view t) { return name.ends_with(t); };
    const std::wstring type = ends(".html") ? L"text/html; charset=utf-8" : ends(".css") ? L"text/css; charset=utf-8" : ends(".js") ? L"text/javascript; charset=utf-8" : ends(".ttf") ? L"font/ttf" : L"text/plain; charset=utf-8";
    ComPtr<IStream> body;
    if (d)
        body.Attach(SHCreateMemStream(d->data(), static_cast<UINT>(d->size())));
    ComPtr<IUnknown> response;
    const std::wstring heads = L"Content-Type: " + type + L"\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; font-src 'self'; connect-src 'self'; img-src data:; base-uri 'none'; form-action 'none'";
    if (SUCCEEDED(g_environment->CreateWebResourceResponse(body.Get(), d ? 200 : 404, d ? L"OK" : L"Not found", heads.c_str(), &response)))
        args->put_Response(response.Get());
    return S_OK;
}

void set_up(HWND window)
{
    ComPtr<IWebSettings> s;
    if (SUCCEEDED(g_view->get_Settings(&s))) {
        s->put_AreDefaultScriptDialogsEnabled(FALSE);
        s->put_IsStatusBarEnabled(FALSE);
        s->put_AreDevToolsEnabled(FALSE);
        s->put_AreDefaultContextMenusEnabled(FALSE);
        s->put_AreHostObjectsAllowed(FALSE);
        s->put_IsZoomControlEnabled(FALSE);
        s->put_IsBuiltInErrorPageEnabled(FALSE);
    }
    ComPtr<IWebController2> c2;
    if (SUCCEEDED(g_controller.As(&c2)))
        c2->put_DefaultBackgroundColor({255, 0, 0, 0});
    Token t;
    g_view->add_WebMessageReceived(Callback<IOnMessage>([](IWebView*, IWebMessageArgs* a) {
        LPWSTR from = nullptr, text = nullptr;
        if (SUCCEEDED(a->get_Source(&from)) && take(from).starts_with(kHome) && SUCCEEDED(a->TryGetWebMessageAsString(&text)))
            g_page.message(narrow(take(text)));
        return S_OK;
    }).Get(), &t);
    g_view->AddWebResourceRequestedFilter(L"*", 0);
    g_view->add_WebResourceRequested(Callback<IOnRequest>([](IWebView*, IWebRequestArgs* a) { return answer(a); }).Get(), &t);
    g_view->add_NavigationStarting(Callback<IOnNavigation>([](IWebView*, IWebNavigationArgs* a) {
        LPWSTR uri = nullptr;
        if (FAILED(a->get_Uri(&uri)) || take(uri) != kHome)
            a->put_Cancel(TRUE);
        return S_OK;
    }).Get(), &t);
    g_view->add_NewWindowRequested(Callback<IOnNewWindow>([](IWebView*, IWebNewWindowArgs* a) { return a->put_Handled(TRUE); }).Get(), &t);
    g_view->add_ProcessFailed(Callback<IOnProcessFailed>([](IWebView*, IUnknown* a) {
        int kind = 0;
        if (a && SUCCEEDED(static_cast<IWebFailedArgs*>(a)->get_ProcessFailedKind(&kind)) && kind > 1)
            return S_OK; // 0 the browser is gone, 1 the page is gone. The rest repairs itself
        g_page.failed("The part of Windows that draws this window stopped.");
        return S_OK;
    }).Get(), &t);
    fit_to(window);
    g_controller->put_IsVisible(TRUE);
    g_view->Navigate(kHome);
    g_page.ready();
}

std::wstring newest_in(const std::wstring& folder) // <folder>\<version>\EBWebView\x64\EmbeddedBrowserWebView.dll
{
    std::wstring best;
    std::string best_v;
    for (const disk::Entry& e : disk::list(folder)) {
        const std::string v = narrow(e.name);
        if (!e.folder || v.empty() || v.find_first_not_of("0123456789.") != v.npos || !disk::is_file(folder / e.name / L"EBWebView\\x64\\EmbeddedBrowserWebView.dll"))
            continue;
        const auto number = [](const std::string& s) { return std::strtol(s.c_str(), nullptr, 10); };
        if (best.empty() || number(v) > number(best_v) || (number(v) == number(best_v) && v.size() >= best_v.size() && v > best_v)) {
            best = folder / e.name;
            best_v = v;
        }
    }
    return best;
}
std::wstring variable(const wchar_t* name)
{
    wchar_t b[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(name, b, MAX_PATH);
    return n && n < MAX_PATH ? b : L"";
}
}

std::wstring web_runtime()
{
    for (const wchar_t* root : {L"ProgramFiles(x86)", L"ProgramFiles", L"LOCALAPPDATA"})
        if (const std::wstring r = variable(root); !r.empty())
            if (const std::wstring f = newest_in(r / L"Microsoft\\EdgeWebView\\Application"); !f.empty())
                return f;
    for (const HKEY root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) { // only read
        wchar_t b[MAX_PATH] = {};
        DWORD n = sizeof b;
        const wchar_t* key = root == HKEY_LOCAL_MACHINE ? L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" : L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
        if (RegGetValueW(root, key, L"EBWebView", RRF_RT_REG_SZ, nullptr, b, &n) == ERROR_SUCCESS && disk::is_file(std::wstring(b) / L"EBWebView\\x64\\EmbeddedBrowserWebView.dll"))
            return b;
    }
    return newest_in(variable(L"SystemRoot") / L"System32\\Microsoft-Edge-WebView").empty() ? (disk::is_file(variable(L"SystemRoot") / L"System32\\Microsoft-Edge-WebView\\EBWebView\\x64\\EmbeddedBrowserWebView.dll") ? variable(L"SystemRoot") / L"System32\\Microsoft-Edge-WebView" : L"")
                                                                                            : newest_in(variable(L"SystemRoot") / L"System32\\Microsoft-Edge-WebView");
}

void web_open(HWND window, const std::wstring& data, Page page)
{
    g_page = std::move(page);
    const std::wstring runtime = web_runtime();
    const HMODULE dll = runtime.empty() ? nullptr : LoadLibraryExW((runtime / L"EBWebView\\x64\\EmbeddedBrowserWebView.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    // The same entry Microsoft's own loader uses. It is not documented; OpenWebView2Loader describes it.
    using Create = HRESULT(STDMETHODCALLTYPE*)(bool, int, PCWSTR, IUnknown*, IUnknown*);
    const auto create = dll ? reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dll, "CreateWebViewEnvironmentWithOptionsInternal"))) : nullptr;
    if (!create)
        return g_page.failed("");
    const HRESULT hr = create(true, 0, data.c_str(), nullptr, Callback<IOnEnvironment>([window](HRESULT r, IWebEnvironment* e) {
        if (FAILED(r) || !e) {
            g_page.failed("");
            return S_OK;
        }
        g_environment = e;
        const HRESULT made = e->CreateController(window, Callback<IOnController>([window](HRESULT r2, IWebController* c) {
            if (FAILED(r2) || !c || FAILED(c->get_CoreWebView2(&g_view))) {
                g_page.failed("");
                return S_OK;
            }
            g_controller = c;
            set_up(window);
            return S_OK;
        }).Get());
        if (FAILED(made))
            g_page.failed("");
        return S_OK;
    }).Get());
    if (FAILED(hr))
        g_page.failed("");
}

void web_send(const std::string& json)
{
    if (g_view)
        g_view->PostWebMessageAsJson(wide(json).c_str());
}
void web_fit(HWND window) { fit_to(window); }
void web_moved()
{
    if (g_controller)
        g_controller->NotifyParentWindowPositionChanged();
}
void web_focus()
{
    if (g_controller)
        g_controller->MoveFocus(0);
}
void web_picture(const std::wstring& png, std::function<void(bool)> done)
{
    ComPtr<IStream> file;
    if (!g_view || FAILED(SHCreateStreamOnFileEx(png.c_str(), STGM_CREATE | STGM_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &file)))
        return done(false);
    g_view->CapturePreview(0, file.Get(), Callback<IOnPicture>([file, done](HRESULT r) {
        file->Commit(0);
        done(SUCCEEDED(r));
        return S_OK;
    }).Get());
}
void web_run(const std::wstring& script)
{
    if (g_view)
        g_view->ExecuteScript(script.c_str(), nullptr);
}
void web_close()
{
    if (g_controller)
        g_controller->Close();
    g_view.Reset();
    g_controller.Reset();
    g_environment.Reset();
}
