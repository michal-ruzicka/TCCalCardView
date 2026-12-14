// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// TCCalCardView - Total Commander Lister plugin for calendar and contact files.
//
// ListLoad reads and parses the file with the portable core (src/core). A
// file the core finds nothing in is declined (null window), so Total
// Commander moves on to the next plugin or its own viewer. Otherwise the
// plugin creates its window and shows the document as an HTML page in
// WebView2 or, when WebView2 is unavailable or Renderer=text is set, as
// plain text in a read-only edit control.
//
// Keyboard: the plugin window keeps the focus after loading, so every
// Lister key (N/P for the next file, 1-7 for the view modes, Esc...) works;
// the plugin scrolls the page itself for the cursor keys. Once the page is
// clicked it has the focus, and from then on only keys with Ctrl or Alt,
// function keys and Esc reach Lister (see webview.cpp).

#include <windows.h>
#include <objbase.h>
#include <wincodec.h>

#include <memory>
#include <string>

#include "document.h"
#include "listplug.h"
#include "webview.h"
#include "winutil.h"

using namespace tccv;

namespace {

HINSTANCE g_instance = nullptr;
constexpr wchar_t kClassName[] = L"TCCalCardViewWindow";
constexpr char kDetectString[] =
    "EXT=\"ICS\" | EXT=\"ICAL\" | EXT=\"ICALENDAR\" | EXT=\"IFB\" | EXT=\"VCS\" | EXT=\"VCF\" | EXT=\"VCARD\" | "
    "EXT=\"EML\" | EXT=\"EMLX\"";   // e-mails are declined in ListLoad unless they carry calendar or contact data

// Page background per scheme, matching --bg in render_html.cpp, so that
// the control does not flash white before a dark page arrives.
constexpr COLORREF kLightBackground = RGB(0xf4, 0xf5, 0xf7);
constexpr COLORREF kDarkBackground = RGB(0x17, 0x19, 0x1d);
constexpr COLORREF kDarkText = RGB(0xe6, 0xe8, 0xeb);

// Spelled out: older SDK headers lack them (Windows 10 1809's WebP decoder).
constexpr GUID kContainerFormatWebp = {0xe094b0e2, 0x67f2, 0x45b3, {0xb0, 0xea, 0x11, 0x53, 0x37, 0xca, 0x7c, 0xf3}};
constexpr GUID kVendorMicrosoftBuiltIn = {0x257a30fd, 0x06b6, 0x462b, {0xae, 0xa4, 0x63, 0xf7, 0x0b, 0x86, 0xe5, 0x33}};

struct Session {
    HWND hwnd = nullptr;
    HWND edit = nullptr;                 // text view (fallback or Renderer=text)
    HFONT font = nullptr;
    HBRUSH darkBrush = nullptr;
    std::unique_ptr<WebView> web;
    Settings settings;
    std::wstring path;
    calcard::Document doc;
    int showFlags = 0;
    bool dark = false;                   // effective scheme of the text view
    std::wstring webViewError;           // why the page view is not available
};

Session* SessionOf(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd)) return nullptr;
    wchar_t cls[64] = {};
    GetClassNameW(hwnd, cls, 64);
    if (wcscmp(cls, kClassName) != 0) return nullptr;
    return reinterpret_cast<Session*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

bool WantsDark(const Session& s)
{
    switch (s.settings.theme) {
    case Settings::Theme::Light: return false;
    case Settings::Theme::Dark: return true;
    case Settings::Theme::Auto: {
        // Windows' app mode: HKCU\...\Themes\Personalize AppsUseLightTheme = 0.
        DWORD light = 1, size = sizeof(light);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
        return light == 0;
    }
    case Settings::Theme::FollowTC: break;
    }
    return (s.showFlags & lcp_darkmode) != 0;
}

// --- Text view ---------------------------------------------------------------------

void ShowText(Session& s)
{
    std::string text = calcard::RenderText(s.doc, MakeWindowsEnvironment(s.settings));
    if (!s.webViewError.empty()) text = Narrow(s.webViewError) + "\n\n" + text;
    std::wstring w;
    for (wchar_t c : Widen(text)) {
        if (c == L'\n') w += L'\r';
        w += c;
    }
    if (!s.edit) {
        s.edit = CreateWindowExW(0, L"EDIT", L"",
                                 WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY |
                                     ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL,
                                 0, 0, 0, 0, s.hwnd, nullptr, g_instance, nullptr);
        // The text view aligns labels in columns: a monospaced font.
        s.font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        SendMessageW(s.edit, WM_SETFONT, reinterpret_cast<WPARAM>(s.font), TRUE);
        SendMessageW(s.edit, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);
        RECT rc{};
        GetClientRect(s.hwnd, &rc);
        MoveWindow(s.edit, 0, 0, rc.right, rc.bottom, TRUE);
    }
    s.dark = WantsDark(s);
    SetWindowTextW(s.edit, w.c_str());
    InvalidateRect(s.edit, nullptr, TRUE);
}

void FindInText(Session& s, const std::wstring& term, int flags)
{
    if (!s.edit || term.empty()) return;
    const int len = GetWindowTextLengthW(s.edit);
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(s.edit, text.data(), len + 1);
    text.resize(static_cast<size_t>(len));
    std::wstring hay = text, needle = term;
    if (!(flags & lcs_matchcase)) {
        CharLowerBuffW(hay.data(), static_cast<DWORD>(hay.size()));
        CharLowerBuffW(needle.data(), static_cast<DWORD>(needle.size()));
    }
    DWORD selStart = 0, selEnd = 0;
    SendMessageW(s.edit, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), reinterpret_cast<LPARAM>(&selEnd));
    const bool back = (flags & lcs_backwards) != 0;
    auto isWord = [](wchar_t c) { return IsCharAlphaNumericW(c) || c == L'_'; };
    auto wholeAt = [&](size_t at) {
        if (!(flags & lcs_wholewords)) return true;
        return (at == 0 || !isWord(hay[at - 1])) && (at + needle.size() >= hay.size() || !isWord(hay[at + needle.size()]));
    };
    size_t at = std::wstring::npos;
    if (!back) {
        for (size_t from = (flags & lcs_findfirst) ? 0 : selEnd; (at = hay.find(needle, from)) != std::wstring::npos; from = at + 1)
            if (wholeAt(at)) break;
    } else {
        size_t from = (flags & lcs_findfirst) ? hay.size() : (selStart ? selStart - 1 : std::wstring::npos);
        while (from != std::wstring::npos && (at = hay.rfind(needle, from)) != std::wstring::npos) {
            if (wholeAt(at)) break;
            from = at ? at - 1 : std::wstring::npos;
            at = std::wstring::npos;
        }
    }
    if (at == std::wstring::npos) return;
    SendMessageW(s.edit, EM_SETSEL, at, at + needle.size());
    SendMessageW(s.edit, EM_SCROLLCARET, 0, 0);
}

// --- Page view ---------------------------------------------------------------------

void ShowPage(Session& s)
{
    const bool dark = WantsDark(s);
    calcard::RenderOptions o;
    o.title = Narrow(FileNameOf(s.path));
    o.showDetails = s.settings.showDetails;
    o.theme = s.settings.theme == Settings::Theme::Auto ? calcard::RenderOptions::Theme::Auto
              : dark                                     ? calcard::RenderOptions::Theme::Dark
                                                         : calcard::RenderOptions::Theme::Light;
    const WebView::Scheme scheme = s.settings.theme == Settings::Theme::Auto ? WebView::Scheme::Auto
                                   : dark                                     ? WebView::Scheme::Dark
                                                                              : WebView::Scheme::Light;
    s.web->Show(calcard::RenderHtml(s.doc, MakeWindowsEnvironment(s.settings), o), scheme,
                dark ? kDarkBackground : kLightBackground);
}

void Show(Session& s)
{
    if (s.web) ShowPage(s);
    else ShowText(s);
}

void StartPageView(Session& s)
{
    HWND hwnd = s.hwnd;
    s.web = std::make_unique<WebView>(hwnd, s.settings.userDataFolder, [hwnd](HRESULT hr) {
        // Runs later, from the WebView2 callbacks: find the session again.
        Session* session = SessionOf(hwnd);
        if (!session || !session->web) return;
        wchar_t msg[200];
        swprintf_s(msg, L"[TCCalCardView: the page view needs the Microsoft Edge WebView2 Runtime, which could not be "
                        L"started (error 0x%08lX). Showing the text view.]",
                   static_cast<unsigned long>(hr));
        session->webViewError = msg;
        // Destroyed later: this callback may run inside the control's own code.
        PostMessageW(hwnd, WM_APP, 0, 0);
    });
    ShowPage(s);
}

bool Load(Session& s, const std::wstring& path)
{
    std::string bytes;
    if (!ReadFileBytes(path, s.settings.maxFileBytes, bytes)) return false;
    calcard::Document doc = calcard::ParseDocument(bytes, MakeParseOptions(s.settings));
    if (doc.Empty()) return false;
    s.doc = std::move(doc);
    s.path = path;
    return true;
}

// --- Window ------------------------------------------------------------------------

void ScrollKey(Session& s, WPARAM vk)
{
    const bool ctrl = GetKeyState(VK_CONTROL) < 0;
    WebView::ScrollKind how;
    switch (vk) {
    case VK_UP: how = WebView::ScrollKind::LineUp; break;
    case VK_DOWN: how = WebView::ScrollKind::LineDown; break;
    case VK_PRIOR: how = WebView::ScrollKind::PageUp; break;
    case VK_NEXT:
    case VK_SPACE: how = WebView::ScrollKind::PageDown; break;
    case VK_HOME: how = WebView::ScrollKind::Top; break;
    case VK_END: how = WebView::ScrollKind::Bottom; break;
    case VK_LEFT: how = WebView::ScrollKind::Left; break;
    case VK_RIGHT: how = WebView::ScrollKind::Right; break;
    default: return;
    }
    (void)ctrl;
    s.web->Scroll(how);
}

bool IsScrollKey(WPARAM vk)
{
    return vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR || vk == VK_NEXT || vk == VK_HOME || vk == VK_END ||
           vk == VK_LEFT || vk == VK_RIGHT || vk == VK_SPACE;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    Session* s = reinterpret_cast<Session*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_SIZE:
        if (s && s->web) s->web->Resize();
        if (s && s->edit) MoveWindow(s->edit, 0, 0, LOWORD(lp), HIWORD(lp), TRUE);
        return 0;
    case WM_SETFOCUS:
        if (s && s->edit) SetFocus(s->edit);
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        // Cursor keys scroll the page; everything else belongs to Lister.
        if (s && s->web && msg == WM_KEYDOWN && IsScrollKey(wp) && GetKeyState(VK_MENU) >= 0 &&
            GetKeyState(VK_CONTROL) >= 0) {
            ScrollKey(*s, wp);
            return 0;
        }
        PostMessageW(GetParent(hwnd), msg, wp, lp);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS;
    case WM_CTLCOLORSTATIC:
        if (s && s->dark) {
            if (!s->darkBrush) s->darkBrush = CreateSolidBrush(kDarkBackground);
            SetTextColor(reinterpret_cast<HDC>(wp), kDarkText);
            SetBkColor(reinterpret_cast<HDC>(wp), kDarkBackground);
            return reinterpret_cast<LRESULT>(s->darkBrush);
        }
        break;
    case WM_ERASEBKGND:
        if (s) {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            HBRUSH b = CreateSolidBrush(WantsDark(*s) ? kDarkBackground : kLightBackground);
            FillRect(reinterpret_cast<HDC>(wp), &rc, b);
            DeleteObject(b);
            return 1;
        }
        break;
    case WM_APP:   // WebView2 failed: switch to the text view
        if (s && s->web) {
            s->web.reset();
            ShowText(*s);
            if (GetFocus() == hwnd) SetFocus(s->edit);
        }
        return 0;
    default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void RegisterWindowClass()
{
    static bool registered = false;
    if (registered) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    registered = RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

void Destroy(Session* s)
{
    if (!s) return;
    s->web.reset();
    if (s->hwnd) {
        SetWindowLongPtrW(s->hwnd, GWLP_USERDATA, 0);
        DestroyWindow(s->hwnd);
    }
    if (s->font) DeleteObject(s->font);
    if (s->darkBrush) DeleteObject(s->darkBrush);
    delete s;
}

// --- Thumbnails --------------------------------------------------------------------

// The container format the core sniffed (SniffImageMime). The picture is
// decoded only by Windows' own decoder for that format: letting WIC pick
// by content would hand untrusted bytes to any third-party codec installed
// on the machine.
const GUID* ContainerFormat(const std::string& mime)
{
    if (mime == "image/jpeg") return &GUID_ContainerFormatJpeg;
    if (mime == "image/png") return &GUID_ContainerFormatPng;
    if (mime == "image/gif") return &GUID_ContainerFormatGif;
    if (mime == "image/bmp") return &GUID_ContainerFormatBmp;
    if (mime == "image/webp") return &kContainerFormatWebp;
    return nullptr;
}

HBITMAP DecodeThumbnail(const std::string& bytes, const std::string& mime, int width, int height)
{
    const GUID* format = ContainerFormat(mime);
    if (!format || bytes.empty() || bytes.size() > 0x7FFFFFFF || width <= 0 || height <= 0) return nullptr;
    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    HBITMAP result = nullptr;
    UINT w = 0, h = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                   reinterpret_cast<void**>(&factory))) &&
        SUCCEEDED(factory->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data())),
                                               static_cast<DWORD>(bytes.size()))) &&
        SUCCEEDED(factory->CreateDecoder(*format, &kVendorMicrosoftBuiltIn, &decoder)) &&
        SUCCEEDED(decoder->Initialize(stream, WICDecodeMetadataCacheOnDemand)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w > 0 && h > 0) {
        // Fit into width x height, keeping the aspect ratio; never enlarge.
        double scale = std::min(static_cast<double>(width) / w, static_cast<double>(height) / h);
        if (scale > 1) scale = 1;
        const UINT tw = std::max(1u, static_cast<UINT>(w * scale)), th = std::max(1u, static_cast<UINT>(h * scale));
        if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
            SUCCEEDED(scaler->Initialize(frame, tw, th, WICBitmapInterpolationModeFant)) &&
            SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
            SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0,
                                            WICBitmapPaletteTypeCustom))) {
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = static_cast<LONG>(tw);
            bi.bmiHeader.biHeight = -static_cast<LONG>(th);   // top-down
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            result = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (result && FAILED(converter->CopyPixels(nullptr, tw * 4, tw * th * 4, static_cast<BYTE*>(bits)))) {
                DeleteObject(result);
                result = nullptr;
            }
        }
    }
    if (converter) converter->Release();
    if (scaler) scaler->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    return result;
}

}  // namespace

// --- Exports -------------------------------------------------------------------------

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_instance = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

extern "C" {

void __stdcall ListGetDetectString(char* DetectString, int maxlen)
{
    if (!DetectString || maxlen <= 0) return;
    lstrcpynA(DetectString, kDetectString, maxlen);
}

void __stdcall ListSetDefaultParams(ListDefaultParamStruct* dps)
{
    if (dps && dps->size >= static_cast<int>(sizeof(ListDefaultParamStruct))) SetDefaultIniPath(dps->DefaultIniName);
}

HWND __stdcall ListLoadW(HWND ParentWin, wchar_t* FileToLoad, int ShowFlags)
{
    if (!FileToLoad) return nullptr;
    auto s = std::make_unique<Session>();
    s->settings = LoadSettings();
    s->showFlags = ShowFlags;
    if (!Load(*s, FileToLoad)) return nullptr;

    RegisterWindowClass();
    RECT rc{};
    GetClientRect(ParentWin, &rc);
    s->hwnd = CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, rc.right, rc.bottom,
                              ParentWin, nullptr, g_instance, nullptr);
    if (!s->hwnd) return nullptr;
    SetWindowLongPtrW(s->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(s.get()));
    Session* session = s.release();
    if (session->settings.renderer == Settings::Renderer::WebView) StartPageView(*session);
    else ShowText(*session);
    return session->hwnd;
}

HWND __stdcall ListLoad(HWND ParentWin, char* FileToLoad, int ShowFlags)
{
    std::wstring w = AnsiToWide(FileToLoad);
    return w.empty() ? nullptr : ListLoadW(ParentWin, w.data(), ShowFlags);
}

int __stdcall ListLoadNextW(HWND, HWND ListWin, wchar_t* FileToLoad, int ShowFlags)
{
    Session* s = SessionOf(ListWin);
    if (!s || !FileToLoad) return LISTPLUGIN_ERROR;
    const Settings previous = s->settings;
    s->settings = LoadSettings();
    s->showFlags = ShowFlags;
    // A changed Renderer= takes effect with the next ListLoad, not here.
    s->settings.renderer = previous.renderer;
    s->settings.userDataFolder = previous.userDataFolder;
    if (!Load(*s, FileToLoad)) return LISTPLUGIN_ERROR;
    Show(*s);
    return LISTPLUGIN_OK;
}

int __stdcall ListLoadNext(HWND ParentWin, HWND ListWin, char* FileToLoad, int ShowFlags)
{
    std::wstring w = AnsiToWide(FileToLoad);
    return w.empty() ? LISTPLUGIN_ERROR : ListLoadNextW(ParentWin, ListWin, w.data(), ShowFlags);
}

void __stdcall ListCloseWindow(HWND ListWin)
{
    if (Session* s = SessionOf(ListWin)) Destroy(s);
    else if (ListWin && IsWindow(ListWin)) DestroyWindow(ListWin);
}

int __stdcall ListSendCommand(HWND ListWin, int Command, int Parameter)
{
    Session* s = SessionOf(ListWin);
    if (!s) return LISTPLUGIN_ERROR;
    switch (Command) {
    case lc_copy:
        if (s->web) s->web->Copy();
        else if (s->edit) SendMessageW(s->edit, WM_COPY, 0, 0);
        return LISTPLUGIN_OK;
    case lc_selectall:
        if (s->web) s->web->SelectAll();
        else if (s->edit) SendMessageW(s->edit, EM_SETSEL, 0, -1);
        return LISTPLUGIN_OK;
    case lc_newparams:
        // Total Commander switched dark mode (or another view option).
        s->showFlags = Parameter;
        Show(*s);
        return LISTPLUGIN_OK;
    default: return LISTPLUGIN_ERROR;
    }
}

int __stdcall ListSearchTextW(HWND ListWin, wchar_t* SearchString, int SearchParameter)
{
    Session* s = SessionOf(ListWin);
    if (!s || !SearchString || !*SearchString) return LISTPLUGIN_ERROR;
    if (s->web)
        s->web->Find(SearchString, (SearchParameter & lcs_findfirst) != 0, (SearchParameter & lcs_matchcase) != 0,
                     (SearchParameter & lcs_wholewords) != 0, (SearchParameter & lcs_backwards) != 0);
    else
        FindInText(*s, SearchString, SearchParameter);
    return LISTPLUGIN_OK;
}

int __stdcall ListSearchText(HWND ListWin, char* SearchString, int SearchParameter)
{
    std::wstring w = AnsiToWide(SearchString);
    return ListSearchTextW(ListWin, w.data(), SearchParameter);
}

int __stdcall ListPrintW(HWND ListWin, wchar_t*, wchar_t*, int, RECT*)
{
    Session* s = SessionOf(ListWin);
    if (!s || !s->web) return LISTPLUGIN_ERROR;   // Lister prints the text itself
    s->web->Print();
    return LISTPLUGIN_OK;
}

int __stdcall ListPrint(HWND ListWin, char*, char*, int, RECT*)
{
    return ListPrintW(ListWin, nullptr, nullptr, 0, nullptr);
}

// Thumbnail view: a contact's photo or logo. Called on a background thread.
HBITMAP __stdcall ListGetPreviewBitmapW(wchar_t* FileToLoad, int width, int height, char*, int)
{
    if (!FileToLoad) return nullptr;
    const Settings settings = LoadSettings();
    std::string bytes;
    if (!ReadFileBytes(FileToLoad, settings.maxFileBytes, bytes)) return nullptr;
    const calcard::Document doc = calcard::ParseDocument(bytes, MakeParseOptions(settings));
    const calcard::Media* picture = doc.FirstPicture();
    if (!picture) return nullptr;
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HBITMAP bmp = DecodeThumbnail(picture->data, picture->mime, width, height);
    if (SUCCEEDED(co)) CoUninitialize();
    return bmp;
}

HBITMAP __stdcall ListGetPreviewBitmap(char* FileToLoad, int width, int height, char* contentbuf, int contentbuflen)
{
    std::wstring w = AnsiToWide(FileToLoad);
    return w.empty() ? nullptr : ListGetPreviewBitmapW(w.data(), width, height, contentbuf, contentbuflen);
}

}  // extern "C"
