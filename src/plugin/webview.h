// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Hosts the rendered page in WebView2, the Chromium-based web control that
// Windows ships (the "Evergreen" runtime). The control is created
// asynchronously; until it is ready, the latest page is kept and shown as
// soon as it can be.
//
// Security model: the page is static HTML served from memory under a
// reserved, never-resolving host name; script is disabled, every other
// request gets 403, every navigation away from the page is cancelled, and
// only user-clicked http(s), mailto and tel links are handed to the shell.

#ifndef TCCV_PLUGIN_WEBVIEW_H
#define TCCV_PLUGIN_WEBVIEW_H

#include <windows.h>

#include <functional>
#include <memory>
#include <string>

namespace tccv {

class WebView {
public:
    enum class Scheme { Auto, Light, Dark };
    enum class ScrollKind { LineUp, LineDown, PageUp, PageDown, Top, Bottom, Left, Right };

    // Starts creating the control as a child of host. onFailed runs (on the
    // UI thread), with a sentence saying why, if WebView2 cannot be started
    // (e.g. the runtime is missing) or one of its processes needed for the
    // page fails later; the caller then falls back to the text view.
    WebView(HWND host, const std::wstring& userDataFolder, std::function<void(const std::wstring&)> onFailed);
    ~WebView();
    WebView(const WebView&) = delete;
    WebView& operator=(const WebView&) = delete;

    void Show(std::string html, Scheme scheme, COLORREF background);
    void Resize();
    void Focus();
    void Copy();
    void SelectAll();
    void Scroll(ScrollKind how);
    void Find(const std::wstring& term, bool first, bool matchCase, bool wholeWords, bool backwards);
    void Print();

    struct Core;

private:
    std::shared_ptr<Core> core_;
};

}  // namespace tccv

#endif  // TCCV_PLUGIN_WEBVIEW_H
