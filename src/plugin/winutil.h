// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Small Win32 helpers shared by the plugin's source files: string
// conversion, file reading, settings and the Windows Environment for the core.

#ifndef TCCV_PLUGIN_WINUTIL_H
#define TCCV_PLUGIN_WINUTIL_H

#include <windows.h>

#include <string>

#include "document.h"

namespace tccv {

std::wstring Widen(const std::string& utf8);
std::string Narrow(const std::wstring& wide);
std::wstring AnsiToWide(const char* ansi);

// The path in a form every Win32 file API opens at any length: made
// absolute and, from MAX_PATH - 12 characters on, given the \\?\ (or
// \\?\UNC\ for \\server\share) prefix. Total Commander passes long paths
// without it and leaves adding it to the plugin.
std::wstring ExtendedLengthPath(const std::wstring& path);

// Reads a whole file up to maxBytes. False when it cannot be read or is
// larger: the plugin then declines the file.
bool ReadFileBytes(const std::wstring& path, size_t maxBytes, std::string& out);

std::wstring FileNameOf(const std::wstring& path);

// Settings from TCCalCardView.ini, [TCCalCardView] section. Re-read on every load,
// so a change applies to the next file without restarting Total Commander.
struct Settings {
    enum class Renderer { WebView, Text };
    enum class Theme { FollowTC, Auto, Light, Dark };
    Renderer renderer = Renderer::WebView;
    Theme theme = Theme::FollowTC;
    enum class DateFormat { Iso, English, System };
    DateFormat dateFormat = DateFormat::Iso;   // DateTimeFormat=iso|english|system
    unsigned legacyCodePage = 0;            // 0 = the system ANSI code page
    size_t maxFileBytes = 32u << 20;
    bool showDetails = true;
    std::wstring userDataFolder;            // empty = %LOCALAPPDATA%\TCCalCardView\WebView2
};

// Called from ListSetDefaultParams with the path of TC's plugin INI.
void SetDefaultIniPath(const char* ansiPath);
Settings LoadSettings();

// The core's Environment on Windows: zones through the Windows time-zone
// database (Windows zone names) and ICU from icu.dll (IANA names, Windows
// 10 1903 and later), the viewer's local time, and date formatting.
calcard::Environment MakeWindowsEnvironment(const Settings& settings);
calcard::ParseOptions MakeParseOptions(const Settings& settings);

}  // namespace tccv

#endif  // TCCV_PLUGIN_WINUTIL_H
