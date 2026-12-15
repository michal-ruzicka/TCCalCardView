// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "webview.h"

#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <atomic>
#include <tuple>
#include <utility>
#include <vector>

#include "WebView2.h"
#include "view.h"
#include "winutil.h"

namespace tccv {

namespace {

// --- Minimal COM plumbing (no WRL, so the plugin builds with any toolchain) --------

template <typename T>
class Com {
public:
    Com() = default;
    Com(const Com& o) : p_(o.p_) { if (p_) p_->AddRef(); }
    Com& operator=(const Com& o) { Com(o).Swap(*this); return *this; }
    ~Com() { Reset(); }
    void Reset() { if (p_) { p_->Release(); p_ = nullptr; } }
    void Swap(Com& o) { std::swap(p_, o.p_); }
    T** Put() { Reset(); return &p_; }
    T* Get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    static Com From(T* raw) { Com c; c.p_ = raw; if (raw) raw->AddRef(); return c; }
    template <typename U>
    Com<U> As(const IID& iid) const
    {
        Com<U> out;
        if (p_) p_->QueryInterface(iid, reinterpret_cast<void**>(out.Put()));
        return out;
    }

private:
    T* p_ = nullptr;
};

template <typename M> struct InvokeArgs;
template <typename C, typename... A>
struct InvokeArgs<HRESULT (STDMETHODCALLTYPE C::*)(A...)> { using type = std::tuple<A...>; };

template <typename I, typename F, typename Args = typename InvokeArgs<decltype(&I::Invoke)>::type>
class Handler;

template <typename I, typename F, typename... A>
class Handler<I, F, std::tuple<A...>> final : public I {
public:
    Handler(const IID& iid, F f) : iid_(iid), f_(std::move(f)) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG r = --refs_;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, iid_)) {
            *ppv = static_cast<I*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { return f_(a...); }

private:
    const IID& iid_;
    F f_;
    std::atomic<ULONG> refs_{1};
};

// A handler owned by the returned Com; the callee AddRefs what it keeps.
template <typename I, typename F>
Com<I> MakeHandler(const IID& iid, F f)
{
    Com<I> c;
    *c.Put() = new Handler<I, F>(iid, std::move(f));
    return c;
}

std::wstring TakeString(LPWSTR s)
{
    std::wstring r = s ? s : L"";
    if (s) CoTaskMemFree(s);
    return r;
}

// The page lives under a reserved name (RFC 2606 .invalid) that no DNS
// server resolves; every request is answered from memory or refused.
constexpr wchar_t kOrigin[] = L"https://tccalcardview.invalid/";
constexpr wchar_t kHeaders[] =
    L"Content-Type: text/html; charset=utf-8\r\n"
    L"Cache-Control: no-store\r\n"
    L"X-Content-Type-Options: nosniff\r\n"
    L"Referrer-Policy: no-referrer\r\n"
    L"Content-Security-Policy: default-src 'none'; img-src data:; style-src 'unsafe-inline'; "
    L"base-uri 'none'; form-action 'none'; frame-ancestors 'none'";

bool OpenExternally(const std::wstring& uri)
{
    const std::string u = Narrow(uri);
    if (u.empty() || u[0] == '#' || !calcard::IsSafeHref(u)) return false;
    ShellExecuteW(nullptr, L"open", uri.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return true;
}

// Decodes the JSON string ExecuteScript returns ("\"text\"", or "null").
std::wstring JsonString(const wchar_t* json)
{
    std::wstring out;
    if (!json || *json != L'"') return out;
    for (const wchar_t* p = json + 1; *p && *p != L'"'; ++p) {
        if (*p != L'\\') { out += *p; continue; }
        switch (*++p) {
        case L'n': out += L'\n'; break;
        case L'r': out += L'\r'; break;
        case L't': out += L'\t'; break;
        case L'b': out += L'\b'; break;
        case L'f': out += L'\f'; break;
        case L'u': {
            unsigned v = 0;
            int i = 0;
            for (; i < 4 && iswxdigit(p[1]); ++i) {
                const wchar_t h = towlower(*++p);
                v = v * 16 + static_cast<unsigned>(h <= L'9' ? h - L'0' : h - L'a' + 10);
            }
            if (i == 4) out += static_cast<wchar_t>(v);   // surrogates pair up as UTF-16 units
            break;
        }
        case 0: return out;
        default: out += *p; break;
        }
    }
    return out;
}

void SetClipboardText(HWND owner, std::wstring text)
{
    if (text.empty() || !OpenClipboard(owner)) return;
    // Windows line ends, so that every target pastes the lines apart.
    std::wstring crlf;
    for (wchar_t c : text) {
        if (c == L'\n') crlf += L'\r';
        if (c != L'\r') crlf += c;
    }
    EmptyClipboard();
    const size_t bytes = (crlf.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* dst = GlobalLock(mem)) {
            memcpy(dst, crlf.c_str(), bytes);
            GlobalUnlock(mem);
            if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

std::wstring DefaultUserDataFolder()
{
    PWSTR local = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)) && local)
        dir = std::wstring(local) + L"\\TCCalCardView\\WebView2";
    if (local) CoTaskMemFree(local);
    return dir;
}

// --- Offline browser -----------------------------------------------------------------

// The page needs nothing from the network, so the browser processes get
// none: every host name resolves to "not found" and every connection goes
// to a proxy that does not exist, which covers literal IP addresses and the
// browser's own background traffic (component updates, safe browsing and
// the like) as well as anything a page could request. The switches are
// standard Chromium ones that WebView2 passes through.
constexpr wchar_t kOfflineArguments[] =
    L"--host-resolver-rules=\"MAP * ~NOTFOUND\" "
    L"--proxy-server=\"http://127.0.0.1:9\" --proxy-bypass-list=\"<-loopback>\" "
    L"--disable-background-networking --disable-component-update --disable-sync --no-pings "
    L"--disable-domain-reliability --disable-client-side-phishing-detection";

wchar_t* CoString(const wchar_t* s)
{
    const size_t bytes = (wcslen(s) + 1) * sizeof(wchar_t);
    auto* out = static_cast<wchar_t*>(CoTaskMemAlloc(bytes));
    if (out) memcpy(out, s, bytes);
    return out;
}

// What the SDK's WRL-based CoreWebView2EnvironmentOptions class does, with
// fixed values: offline arguments, no single sign-on with the Windows
// account, crash dumps kept on this machine instead of being uploaded,
// no browser extensions.
class EnvironmentOptions final : public ICoreWebView2EnvironmentOptions,
                                 public ICoreWebView2EnvironmentOptions3,
                                 public ICoreWebView2EnvironmentOptions6 {
public:
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG r = --refs_;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ICoreWebView2EnvironmentOptions))
            *ppv = static_cast<ICoreWebView2EnvironmentOptions*>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2EnvironmentOptions3))
            *ppv = static_cast<ICoreWebView2EnvironmentOptions3*>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2EnvironmentOptions6))
            *ppv = static_cast<ICoreWebView2EnvironmentOptions6*>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments(LPWSTR* value) override { return Out(value, kOfflineArguments); }
    HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments(LPCWSTR) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_Language(LPWSTR* value) override { return Out(value, L""); }
    HRESULT STDMETHODCALLTYPE put_Language(LPCWSTR) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion(LPWSTR* value) override
    {
        // The oldest runtime that works: every newer interface is optional
        // (queried at run time), so any release since WebView2's first does.
        // (The SDK's own header would say its build, but needs WRL.)
        return Out(value, L"86.0.616.0");
    }
    HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion(LPCWSTR) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL* value) override { return Out(value, FALSE); }
    HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_IsCustomCrashReportingEnabled(BOOL* value) override { return Out(value, TRUE); }
    HRESULT STDMETHODCALLTYPE put_IsCustomCrashReportingEnabled(BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_AreBrowserExtensionsEnabled(BOOL* value) override { return Out(value, FALSE); }
    HRESULT STDMETHODCALLTYPE put_AreBrowserExtensionsEnabled(BOOL) override { return E_NOTIMPL; }

private:
    static HRESULT Out(LPWSTR* p, const wchar_t* s)
    {
        if (!p) return E_POINTER;
        *p = CoString(s);
        return *p ? S_OK : E_OUTOFMEMORY;
    }
    static HRESULT Out(BOOL* p, BOOL v)
    {
        if (!p) return E_POINTER;
        *p = v;
        return S_OK;
    }
    std::atomic<ULONG> refs_{1};
};

// --- Where the browser processes start -----------------------------------------------

// Every process inherits its parent's current directory, and Total
// Commander keeps its own on the active panel's folder: the folder of the
// file being viewed. WebView2 starts its browser process from inside
// CreateCoreWebView2EnvironmentWithOptions, and that process starts the
// sandboxed page (renderer) processes, so all of them would work in that
// folder for as long as Total Commander runs. The page stayed blank when
// that folder was on a NAS share mapped as a drive; a sandboxed process
// runs with a restricted token and may be unable to use a network or
// beyond-MAX_PATH folder at all. It also pins the folder
// for the browser's lifetime (it cannot be removed, and a USB stick it is
// on cannot be ejected) and puts it on the DLL search path of the browser.
//
// So the environment is created with the current directory set to the
// system folder, which is local, short, readable at low integrity and
// writable only by administrators, and Total Commander's own is restored
// as soon as the browser has started. Nothing in the WebView2 sandbox or
// its security settings is relaxed for this.
std::wstring CurrentDirectory()
{
    const DWORD n = GetCurrentDirectoryW(0, nullptr);
    if (n == 0) return {};
    std::wstring dir(n, L'\0');
    const DWORD got = GetCurrentDirectoryW(n, dir.data());
    dir.resize(got < n ? got : 0);
    return dir;
}

std::wstring g_savedDirectory;    // Total Commander's, while the browser starts
std::wstring g_launchDirectory;   // the one set for the browser

void EnterLaunchDirectory()
{
    wchar_t system[MAX_PATH] = {};
    const UINT n = GetSystemDirectoryW(system, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    std::wstring saved = CurrentDirectory();
    if (saved.empty() || !SetCurrentDirectoryW(system)) return;
    g_savedDirectory = std::move(saved);
    g_launchDirectory = system;
}

void LeaveLaunchDirectory()
{
    if (g_launchDirectory.empty()) return;
    // Total Commander may have moved on to another folder meanwhile (the
    // creation completes from its message loop); then that one stays.
    if (_wcsicmp(CurrentDirectory().c_str(), g_launchDirectory.c_str()) == 0)
        SetCurrentDirectoryW(g_savedDirectory.c_str());   // as Total Commander set it
    g_savedDirectory.clear();
    g_launchDirectory.clear();
}

// --- One environment (browser process group) per Total Commander process -----------

enum class EnvState { Idle, Creating, Ready, Failed };
EnvState g_envState = EnvState::Idle;
HRESULT g_envError = S_OK;
Com<ICoreWebView2Environment> g_env;
std::vector<std::function<void(HRESULT)>> g_envWaiting;

void WithEnvironment(const std::wstring& userDataFolder, std::function<void(HRESULT)> then)
{
    if (g_envState == EnvState::Ready) return then(S_OK);
    if (g_envState == EnvState::Failed) return then(g_envError);
    g_envWaiting.push_back(std::move(then));
    if (g_envState == EnvState::Creating) return;

    // WebView2 needs a single-threaded apartment on the UI thread. Total
    // Commander's main thread normally has one already (S_FALSE, or
    // RPC_E_CHANGED_MODE if it chose otherwise; both are left alone).
    static bool comInitialized = false;
    if (!comInitialized) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        comInitialized = true;
    }
    g_envState = EnvState::Creating;
    const std::wstring folder = userDataFolder.empty() ? DefaultUserDataFolder() : userDataFolder;
    if (!folder.empty()) SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
    auto done = MakeHandler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
        [](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            LeaveLaunchDirectory();
            if (SUCCEEDED(hr) && env) {
                g_env = Com<ICoreWebView2Environment>::From(env);
                g_envState = EnvState::Ready;
            } else {
                g_envError = FAILED(hr) ? hr : E_FAIL;
                g_envState = EnvState::Failed;
            }
            auto waiting = std::move(g_envWaiting);
            g_envWaiting.clear();
            for (auto& w : waiting) w(g_envState == EnvState::Ready ? S_OK : g_envError);
            return S_OK;
        });
    Com<ICoreWebView2EnvironmentOptions> options;
    *options.Put() = new EnvironmentOptions();
    EnterLaunchDirectory();
    const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, folder.empty() ? nullptr : folder.c_str(),
                                                                options.Get(), done.Get());
    if (FAILED(hr)) {
        // No runtime installed, or it cannot start: answered right away.
        LeaveLaunchDirectory();
        g_envState = EnvState::Failed;
        g_envError = hr;
        auto waiting = std::move(g_envWaiting);
        g_envWaiting.clear();
        for (auto& w : waiting) w(hr);
    }
}

// The browser process exited: its environment cannot create controls any
// more, so the next view creates a new one.
void ForgetEnvironment()
{
    if (g_envState != EnvState::Ready) return;
    g_env.Reset();
    g_envState = EnvState::Idle;
}

std::wstring DescribeProcessFailure(ICoreWebView2ProcessFailedEventArgs* args, COREWEBVIEW2_PROCESS_FAILED_KIND kind)
{
    std::wstring why = kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ? L"the WebView2 browser process "
                                                                                       : L"the WebView2 page process ";
    COREWEBVIEW2_PROCESS_FAILED_REASON reason = COREWEBVIEW2_PROCESS_FAILED_REASON_UNEXPECTED;
    int exitCode = 0;
    bool detailed = false;
    Com<ICoreWebView2ProcessFailedEventArgs> a = Com<ICoreWebView2ProcessFailedEventArgs>::From(args);
    if (auto a2 = a.As<ICoreWebView2ProcessFailedEventArgs2>(IID_ICoreWebView2ProcessFailedEventArgs2))
        detailed = SUCCEEDED(a2->get_Reason(&reason)) && SUCCEEDED(a2->get_ExitCode(&exitCode));
    if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE) return why + L"stopped responding";
    switch (reason) {
    case COREWEBVIEW2_PROCESS_FAILED_REASON_LAUNCH_FAILED: why += L"could not be started"; break;
    case COREWEBVIEW2_PROCESS_FAILED_REASON_CRASHED: why += L"crashed"; break;
    case COREWEBVIEW2_PROCESS_FAILED_REASON_OUT_OF_MEMORY: why += L"ran out of memory"; break;
    case COREWEBVIEW2_PROCESS_FAILED_REASON_TERMINATED: why += L"was terminated"; break;
    default: why += L"exited"; break;
    }
    if (detailed) {
        wchar_t code[64];
        swprintf_s(code, L" (reason %d, exit code 0x%08X)", static_cast<int>(reason), static_cast<unsigned>(exitCode));
        why += code;
    }
    return why;
}

}  // namespace

// --- The control -----------------------------------------------------------------

struct WebView::Core {
    HWND host = nullptr;
    bool closed = false;
    std::function<void(const std::wstring&)> onFailed;
    Com<ICoreWebView2Controller> controller;
    Com<ICoreWebView2> webview;
    std::string html;            // the page being shown (or waiting to be shown)
    std::wstring url;            // its address, unique per load
    unsigned serial = 0;
    bool pending = false;        // html set before the control was ready
    Scheme scheme = Scheme::Auto;
    COLORREF background = RGB(244, 245, 247);
    std::wstring lastFind;

    void Fail(const std::wstring& why)
    {
        if (closed) return;
        if (onFailed) {
            auto f = std::move(onFailed);
            onFailed = nullptr;
            f(why);
        }
    }

    void Fail(HRESULT hr)
    {
        wchar_t why[160];
        swprintf_s(why, L"it needs the Microsoft Edge WebView2 Runtime, which could not be started (error 0x%08lX)",
                   static_cast<unsigned long>(hr));
        Fail(std::wstring(why));
    }

    void ApplyAppearance()
    {
        if (!controller) return;
        if (auto c2 = controller.As<ICoreWebView2Controller2>(IID_ICoreWebView2Controller2)) {
            COREWEBVIEW2_COLOR color{255, GetRValue(background), GetGValue(background), GetBValue(background)};
            c2->put_DefaultBackgroundColor(color);
        }
        if (auto w13 = webview.As<ICoreWebView2_13>(IID_ICoreWebView2_13)) {
            Com<ICoreWebView2Profile> profile;
            if (SUCCEEDED(w13->get_Profile(profile.Put())) && profile)
                profile->put_PreferredColorScheme(scheme == Scheme::Dark    ? COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK
                                                  : scheme == Scheme::Light ? COREWEBVIEW2_PREFERRED_COLOR_SCHEME_LIGHT
                                                                            : COREWEBVIEW2_PREFERRED_COLOR_SCHEME_AUTO);
        }
    }

    void Navigate()
    {
        if (!webview) {
            pending = true;
            return;
        }
        pending = false;
        url = std::wstring(kOrigin) + L"document.html?n=" + std::to_wstring(++serial);
        ApplyAppearance();
        webview->Navigate(url.c_str());
    }

    void Resize()
    {
        if (!controller) return;
        RECT rc{};
        GetClientRect(host, &rc);
        controller->put_Bounds(rc);
    }

    void Script(const wchar_t* js, std::function<void(const wchar_t*)> then = nullptr)
    {
        if (!webview) return;
        auto h = MakeHandler<ICoreWebView2ExecuteScriptCompletedHandler>(
            IID_ICoreWebView2ExecuteScriptCompletedHandler, [then](HRESULT hr, LPCWSTR result) -> HRESULT {
                if (then && SUCCEEDED(hr)) then(result);
                return S_OK;
            });
        webview->ExecuteScript(js, h.Get());
    }

    void Configure();
};

void WebView::Core::Configure()
{
    Com<ICoreWebView2Settings> settings;
    if (SUCCEEDED(webview->get_Settings(settings.Put())) && settings) {
        // The page needs no script; injected ExecuteScript calls (scroll,
        // copy, select all) still run, as the WebView2 API documents.
        settings->put_IsScriptEnabled(FALSE);
        settings->put_IsWebMessageEnabled(FALSE);
        settings->put_AreDefaultScriptDialogsEnabled(FALSE);
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_IsBuiltInErrorPageEnabled(FALSE);
        settings->put_IsStatusBarEnabled(TRUE);       // shows a link's target on hover
        settings->put_IsZoomControlEnabled(TRUE);
        if (auto s3 = settings.As<ICoreWebView2Settings3>(IID_ICoreWebView2Settings3))
            s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);   // F5, Ctrl+F, Ctrl+P... belong to Lister
        if (auto s4 = settings.As<ICoreWebView2Settings4>(IID_ICoreWebView2Settings4)) {
            s4->put_IsGeneralAutofillEnabled(FALSE);
            s4->put_IsPasswordAutosaveEnabled(FALSE);
        }
        if (auto s6 = settings.As<ICoreWebView2Settings6>(IID_ICoreWebView2Settings6))
            s6->put_IsSwipeNavigationEnabled(FALSE);
        // SmartScreen would send addresses to Microsoft; the page has no
        // links to check before they are clicked, and those open outside.
        if (auto s8 = settings.As<ICoreWebView2Settings8>(IID_ICoreWebView2Settings8))
            s8->put_IsReputationCheckingRequired(FALSE);
    }
    if (auto c4 = controller.As<ICoreWebView2Controller4>(IID_ICoreWebView2Controller4))
        c4->put_AllowExternalDrop(FALSE);
}

WebView::WebView(HWND host, const std::wstring& userDataFolder, std::function<void(const std::wstring&)> onFailed)
    : core_(std::make_shared<Core>())
{
    core_->host = host;
    core_->onFailed = std::move(onFailed);
    std::weak_ptr<Core> weak = core_;

    WithEnvironment(userDataFolder, [weak](HRESULT hr) {
        auto core = weak.lock();
        if (!core || core->closed) return;
        if (FAILED(hr)) return core->Fail(hr);
        auto created = MakeHandler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
            [weak](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                auto c = weak.lock();
                if (!c || c->closed) {
                    if (controller) controller->Close();
                    return S_OK;
                }
                if (FAILED(result) || !controller) {
                    c->Fail(FAILED(result) ? result : E_FAIL);
                    return S_OK;
                }
                c->controller = Com<ICoreWebView2Controller>::From(controller);
                if (FAILED(controller->get_CoreWebView2(c->webview.Put())) || !c->webview) {
                    c->Fail(E_NOINTERFACE);
                    return S_OK;
                }
                c->Configure();
                EventRegistrationToken token{};
                ICoreWebView2* wv = c->webview.Get();

                // Serve the page from memory; refuse everything else.
                wv->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
                wv->add_WebResourceRequested(
                    MakeHandler<ICoreWebView2WebResourceRequestedEventHandler>(
                        IID_ICoreWebView2WebResourceRequestedEventHandler,
                        [weak](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                            auto self = weak.lock();
                            Com<ICoreWebView2WebResourceRequest> request;
                            LPWSTR uri = nullptr;
                            if (!self || !g_env || FAILED(args->get_Request(request.Put())) || !request) return S_OK;
                            request->get_Uri(&uri);
                            const bool ours = TakeString(uri) == self->url;
                            Com<IStream> body;
                            if (ours)
                                *body.Put() = SHCreateMemStream(reinterpret_cast<const BYTE*>(self->html.data()),
                                                                static_cast<UINT>(self->html.size()));
                            Com<ICoreWebView2WebResourceResponse> response;
                            g_env->CreateWebResourceResponse(body.Get(), ours ? 200 : 403, ours ? L"OK" : L"Forbidden",
                                                             ours ? kHeaders : L"", response.Put());
                            if (response) args->put_Response(response.Get());
                            return S_OK;
                        })
                        .Get(),
                    &token);

                // Stay on the page; a clicked link opens in the user's own browser or mail client.
                wv->add_NavigationStarting(
                    MakeHandler<ICoreWebView2NavigationStartingEventHandler>(
                        IID_ICoreWebView2NavigationStartingEventHandler,
                        [weak](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                            auto self = weak.lock();
                            LPWSTR raw = nullptr;
                            args->get_Uri(&raw);
                            const std::wstring uri = TakeString(raw);
                            if (self && uri == self->url) return S_OK;
                            args->put_Cancel(TRUE);
                            BOOL user = FALSE;
                            args->get_IsUserInitiated(&user);
                            if (user) OpenExternally(uri);
                            return S_OK;
                        })
                        .Get(),
                    &token);
                wv->add_NewWindowRequested(
                    MakeHandler<ICoreWebView2NewWindowRequestedEventHandler>(
                        IID_ICoreWebView2NewWindowRequestedEventHandler,
                        [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                            args->put_Handled(TRUE);
                            BOOL user = FALSE;
                            LPWSTR raw = nullptr;
                            args->get_IsUserInitiated(&user);
                            args->get_Uri(&raw);
                            const std::wstring uri = TakeString(raw);
                            if (user) OpenExternally(uri);
                            return S_OK;
                        })
                        .Get(),
                    &token);
                if (auto w4 = c->webview.As<ICoreWebView2_4>(IID_ICoreWebView2_4))
                    w4->add_DownloadStarting(MakeHandler<ICoreWebView2DownloadStartingEventHandler>(
                                                 IID_ICoreWebView2DownloadStartingEventHandler,
                                                 [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT {
                                                     args->put_Cancel(TRUE);
                                                     return S_OK;
                                                 })
                                                 .Get(),
                                             &token);
                if (auto w18 = c->webview.As<ICoreWebView2_18>(IID_ICoreWebView2_18))
                    w18->add_LaunchingExternalUriScheme(
                        MakeHandler<ICoreWebView2LaunchingExternalUriSchemeEventHandler>(
                            IID_ICoreWebView2LaunchingExternalUriSchemeEventHandler,
                            [](ICoreWebView2*, ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) -> HRESULT {
                                args->put_Cancel(TRUE);
                                return S_OK;
                            })
                            .Get(),
                        &token);
                // A process the page needs has gone: say so instead of
                // leaving a blank page. A dead browser takes the
                // environment with it; the next view starts a new one.
                wv->add_ProcessFailed(
                    MakeHandler<ICoreWebView2ProcessFailedEventHandler>(
                        IID_ICoreWebView2ProcessFailedEventHandler,
                        [weak](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                            COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
                            if (!args || FAILED(args->get_ProcessFailedKind(&kind))) return S_OK;
                            if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED) ForgetEnvironment();
                            if (kind != COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED &&
                                kind != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED &&
                                kind != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE)
                                return S_OK;   // GPU, utility and the like are restarted by WebView2
                            if (auto self = weak.lock()) self->Fail(DescribeProcessFailure(args, kind));
                            return S_OK;
                        })
                        .Get(),
                    &token);
                wv->add_PermissionRequested(
                    MakeHandler<ICoreWebView2PermissionRequestedEventHandler>(
                        IID_ICoreWebView2PermissionRequestedEventHandler,
                        [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
                            args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                            return S_OK;
                        })
                        .Get(),
                    &token);

                // Lister's keys (Esc, F-keys, Alt and Ctrl shortcuts) go to Lister even
                // when the page has the focus; copy and select all stay in the page.
                controller->add_AcceleratorKeyPressed(
                    MakeHandler<ICoreWebView2AcceleratorKeyPressedEventHandler>(
                        IID_ICoreWebView2AcceleratorKeyPressedEventHandler,
                        [weak](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
                            auto self = weak.lock();
                            if (!self) return S_OK;
                            COREWEBVIEW2_KEY_EVENT_KIND kind{};
                            UINT vk = 0;
                            INT lparam = 0;
                            args->get_KeyEventKind(&kind);
                            args->get_VirtualKey(&vk);
                            args->get_KeyEventLParam(&lparam);
                            const bool ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0;
                            const bool keep = (ctrl && !alt && (vk == 'C' || vk == 'A' || vk == VK_INSERT)) ||
                                              vk == VK_TAB || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU;
                            if (keep) return S_OK;
                            args->put_Handled(TRUE);
                            const bool down = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN ||
                                              kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
                            if (down)
                                PostMessageW(GetParent(self->host),
                                             kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN ? WM_SYSKEYDOWN : WM_KEYDOWN,
                                             vk, static_cast<LPARAM>(lparam));
                            return S_OK;
                        })
                        .Get(),
                    &token);
                // Tabbing out of the page returns the focus to the plugin window.
                controller->add_MoveFocusRequested(
                    MakeHandler<ICoreWebView2MoveFocusRequestedEventHandler>(
                        IID_ICoreWebView2MoveFocusRequestedEventHandler,
                        [weak](ICoreWebView2Controller*, ICoreWebView2MoveFocusRequestedEventArgs* args) -> HRESULT {
                            if (auto self = weak.lock()) SetFocus(self->host);
                            args->put_Handled(TRUE);
                            return S_OK;
                        })
                        .Get(),
                    &token);

                c->Resize();
                controller->put_IsVisible(TRUE);
                if (c->pending) c->Navigate();
                return S_OK;
            });
        const HRESULT hr2 = g_env->CreateCoreWebView2Controller(core->host, created.Get());
        if (FAILED(hr2)) core->Fail(hr2);
    });
}

WebView::~WebView()
{
    core_->closed = true;
    core_->onFailed = nullptr;
    if (core_->controller) core_->controller->Close();
    core_->webview.Reset();
    core_->controller.Reset();
}

void WebView::Show(std::string html, Scheme scheme, COLORREF background)
{
    core_->html = std::move(html);
    core_->scheme = scheme;
    core_->background = background;
    core_->lastFind.clear();
    core_->Navigate();
}

void WebView::Resize() { core_->Resize(); }

void WebView::Focus()
{
    if (core_->controller) core_->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void WebView::Copy()
{
    HWND owner = core_->host;
    core_->Script(L"window.getSelection().toString()",
                  [owner](const wchar_t* json) { SetClipboardText(owner, JsonString(json)); });
}

void WebView::SelectAll() { core_->Script(L"window.getSelection().selectAllChildren(document.body)"); }

void WebView::Scroll(ScrollKind how)
{
    const wchar_t* js = L"";
    switch (how) {
    case ScrollKind::LineUp: js = L"window.scrollBy(0,-40)"; break;
    case ScrollKind::LineDown: js = L"window.scrollBy(0,40)"; break;
    case ScrollKind::PageUp: js = L"window.scrollBy(0,-0.9*window.innerHeight)"; break;
    case ScrollKind::PageDown: js = L"window.scrollBy(0,0.9*window.innerHeight)"; break;
    case ScrollKind::Top: js = L"window.scrollTo(0,0)"; break;
    case ScrollKind::Bottom: js = L"window.scrollTo(0,document.documentElement.scrollHeight)"; break;
    case ScrollKind::Left: js = L"window.scrollBy(-40,0)"; break;
    case ScrollKind::Right: js = L"window.scrollBy(40,0)"; break;
    }
    core_->Script(js);
}

void WebView::Find(const std::wstring& term, bool first, bool matchCase, bool wholeWords, bool backwards)
{
    if (!core_->webview || term.empty()) return;
    auto w28 = core_->webview.As<ICoreWebView2_28>(IID_ICoreWebView2_28);
    auto env15 = g_env.As<ICoreWebView2Environment15>(IID_ICoreWebView2Environment15);
    Com<ICoreWebView2Find> find;
    if (w28 && env15 && SUCCEEDED(w28->get_Find(find.Put())) && find) {
        if (!first && term == core_->lastFind) {
            backwards ? find->FindPrevious() : find->FindNext();
            return;
        }
        Com<ICoreWebView2FindOptions> options;
        if (FAILED(env15->CreateFindOptions(options.Put())) || !options) return;
        options->put_FindTerm(term.c_str());
        options->put_IsCaseSensitive(matchCase ? TRUE : FALSE);
        options->put_ShouldMatchWord(wholeWords ? TRUE : FALSE);
        options->put_ShouldHighlightAllMatches(TRUE);
        options->put_SuppressDefaultFindDialog(TRUE);
        core_->lastFind = term;
        find->Start(options.Get(), MakeHandler<ICoreWebView2FindStartCompletedHandler>(
                                       IID_ICoreWebView2FindStartCompletedHandler, [](HRESULT) -> HRESULT { return S_OK; })
                                       .Get());
        return;
    }
    // Older runtimes: Chromium's window.find(term, caseSensitive, backwards, wrap, wholeWord).
    std::wstring quoted = L"\"";
    for (wchar_t c : term) {
        if (c == L'"' || c == L'\\') quoted += L'\\';
        if (c < 0x20) continue;
        quoted += c;
    }
    quoted += L'"';
    const std::wstring js = L"window.find(" + quoted + (matchCase ? L",true" : L",false") +
                            (backwards ? L",true" : L",false") + L",true" + (wholeWords ? L",true" : L",false") + L")";
    core_->Script(js.c_str());
}

void WebView::Print()
{
    if (auto w16 = core_->webview.As<ICoreWebView2_16>(IID_ICoreWebView2_16))
        w16->ShowPrintUI(COREWEBVIEW2_PRINT_DIALOG_KIND_BROWSER);
}

}  // namespace tccv
