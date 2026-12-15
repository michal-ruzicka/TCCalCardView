// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "winutil.h"

#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <mutex>

namespace tccv {

// --- Strings and files ---------------------------------------------------------

std::wstring Widen(const std::string& utf8)
{
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}

std::string Narrow(const std::wstring& wide)
{
    if (wide.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring AnsiToWide(const char* ansi)
{
    if (!ansi || !*ansi) return {};
    const int n = MultiByteToWideChar(CP_ACP, 0, ansi, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_ACP, 0, ansi, -1, w.data(), n);
    return w;
}

namespace {

bool StartsWith(const std::wstring& s, const wchar_t* prefix) { return s.rfind(prefix, 0) == 0; }

// An absolute path in the plain form Total Commander passes: drive or UNC,
// backslashes only, no "." or ".." segments. Such a path keeps its exact
// spelling under the \\?\ prefix (a trailing dot or space, as a NAS may
// serve, would otherwise be trimmed by GetFullPathNameW).
bool IsPlainAbsolute(const std::wstring& p)
{
    const bool drive = p.size() >= 3 && iswalpha(p[0]) && p[1] == L':' && p[2] == L'\\';
    const bool unc = p.size() >= 3 && p[0] == L'\\' && p[1] == L'\\' && p[2] != L'\\' && p[2] != L'?' && p[2] != L'.';
    if ((!drive && !unc) || p.find(L'/') != std::wstring::npos) return false;
    return p.find(L"\\.\\") == std::wstring::npos && p.find(L"\\..\\") == std::wstring::npos &&
           !(p.size() >= 2 && p.compare(p.size() - 2, 2, L"\\.") == 0) &&
           !(p.size() >= 3 && p.compare(p.size() - 3, 3, L"\\..") == 0);
}

}  // namespace

std::wstring ExtendedLengthPath(const std::wstring& path)
{
    // Already in the extended (\\?\) or device (\\.\) namespace.
    if (StartsWith(path, L"\\\\?\\") || StartsWith(path, L"\\\\.\\")) return path;
    std::wstring full = path;
    if (!IsPlainAbsolute(full)) {
        // The prefix turns off Win32 normalisation, so do it here first:
        // the wide GetFullPathNameW has no MAX_PATH limit.
        const DWORD n = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
        if (n == 0) return path;
        full.assign(n, L'\0');
        const DWORD got = GetFullPathNameW(path.c_str(), n, full.data(), nullptr);
        if (got == 0 || got >= n) return path;
        full.resize(got);
    }
    // Short paths stay as they are; every Win32 file API takes them.
    if (full.size() < MAX_PATH - 12) return full;
    if (StartsWith(full, L"\\\\")) return L"\\\\?\\UNC\\" + full.substr(2);   // \\server\share\... (a NAS)
    return L"\\\\?\\" + full;                                           // X:\... (local or mapped)
}

bool ReadFileBytes(const std::wstring& path, size_t maxBytes, std::string& out)
{
    const std::wstring p = ExtendedLengthPath(path);
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart >= 0 && static_cast<uint64_t>(size.QuadPart) <= maxBytes;
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        size_t done = 0;
        while (ok && done < out.size()) {
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(out.size() - done, 1u << 20)), got = 0;
            ok = ReadFile(h, out.data() + done, chunk, &got, nullptr) && got > 0;
            done += got;
        }
    }
    CloseHandle(h);
    return ok;
}

std::wstring FileNameOf(const std::wstring& path)
{
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// --- Settings ------------------------------------------------------------------

namespace {

std::mutex g_iniMutex;
std::wstring g_tcIniDir;   // folder of the INI Total Commander named in ListSetDefaultParams

std::wstring ModuleDir()
{
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&ModuleDir), &self);
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size()));
        if (n == 0) return L".";
        if (n < path.size()) { path.resize(n); break; }
        if (path.size() > 32768) return L".";
        path.resize(path.size() * 2);
    }
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

std::wstring EnvVar(const wchar_t* name)
{
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring v(n, L'\0');
    const DWORD got = GetEnvironmentVariableW(name, v.data(), n);
    v.resize(got < n ? got : 0);
    return v;
}

bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// The same lookup as TCOfficeView: Total Commander's settings folder, then
// %APPDATA%\GHISLER, then the plugin's own folder.
std::wstring ActiveIni()
{
    std::wstring tcDir;
    {
        std::lock_guard<std::mutex> lock(g_iniMutex);
        tcDir = g_tcIniDir;
    }
    if (!tcDir.empty() && Exists(tcDir + L"\\TCCalCardView.ini")) return tcDir + L"\\TCCalCardView.ini";
    const std::wstring appdata = EnvVar(L"APPDATA");
    if (!appdata.empty() && Exists(appdata + L"\\GHISLER\\TCCalCardView.ini")) return appdata + L"\\GHISLER\\TCCalCardView.ini";
    const std::wstring own = ModuleDir() + L"\\TCCalCardView.ini";
    return Exists(own) ? own : std::wstring();
}

std::wstring IniString(const std::wstring& ini, const wchar_t* key)
{
    wchar_t buf[1024] = {};
    GetPrivateProfileStringW(L"TCCalCardView", key, L"", buf, 1024, ini.c_str());
    std::wstring v = buf;
    while (!v.empty() && (v.back() == L' ' || v.back() == L'\t')) v.pop_back();
    while (!v.empty() && (v.front() == L' ' || v.front() == L'\t')) v.erase(v.begin());
    return v;
}

bool Is(const std::wstring& a, const wchar_t* b) { return _wcsicmp(a.c_str(), b) == 0; }

}  // namespace

void SetDefaultIniPath(const char* ansiPath)
{
    std::wstring p = AnsiToWide(ansiPath);
    const size_t slash = p.find_last_of(L"\\/");
    std::lock_guard<std::mutex> lock(g_iniMutex);
    g_tcIniDir = slash == std::wstring::npos ? std::wstring() : p.substr(0, slash);
}

Settings LoadSettings()
{
    Settings s;
    const std::wstring ini = ActiveIni();
    if (ini.empty()) return s;
    std::wstring v = IniString(ini, L"Renderer");
    if (Is(v, L"text")) s.renderer = Settings::Renderer::Text;
    v = IniString(ini, L"Theme");
    if (Is(v, L"auto")) s.theme = Settings::Theme::Auto;
    else if (Is(v, L"light")) s.theme = Settings::Theme::Light;
    else if (Is(v, L"dark")) s.theme = Settings::Theme::Dark;
    v = IniString(ini, L"DateTimeFormat");
    if (Is(v, L"english")) s.dateFormat = Settings::DateFormat::English;
    else if (Is(v, L"system")) s.dateFormat = Settings::DateFormat::System;
    s.legacyCodePage = static_cast<unsigned>(GetPrivateProfileIntW(L"TCCalCardView", L"LegacyCodePage", 0, ini.c_str()));
    const UINT mb = GetPrivateProfileIntW(L"TCCalCardView", L"MaxFileSizeMB", 32, ini.c_str());
    if (mb >= 1 && mb <= 1024) s.maxFileBytes = static_cast<size_t>(mb) << 20;
    s.showDetails = GetPrivateProfileIntW(L"TCCalCardView", L"ShowDetails", 1, ini.c_str()) != 0;
    s.userDataFolder = IniString(ini, L"UserDataFolder");
    if (!s.userDataFolder.empty()) {
        // The result's length (with the terminator) is known only after a
        // first call; a fixed buffer would leave a too-long path cut short.
        const DWORD n = ExpandEnvironmentStringsW(s.userDataFolder.c_str(), nullptr, 0);
        if (n > 0 && n <= 32768) {
            std::wstring expanded(n, L'\0');
            const DWORD got = ExpandEnvironmentStringsW(s.userDataFolder.c_str(), expanded.data(), n);
            if (got > 0 && got <= n) {
                expanded.resize(got - 1);
                s.userDataFolder = expanded;
            }
        }
    }
    return s;
}

calcard::ParseOptions MakeParseOptions(const Settings& settings)
{
    calcard::ParseOptions o;
    const unsigned cp = settings.legacyCodePage ? settings.legacyCodePage : GetACP();
    switch (cp) {
    case 1250: o.legacyCharset = calcard::Charset::Windows1250; break;
    case 1251: o.legacyCharset = calcard::Charset::Windows1251; break;
    case 28591: o.legacyCharset = calcard::Charset::Iso8859_1; break;
    case 28592: o.legacyCharset = calcard::Charset::Iso8859_2; break;
    case 28605: o.legacyCharset = calcard::Charset::Iso8859_15; break;
    default: o.legacyCharset = calcard::Charset::Windows1252; break;   // also when the ACP is UTF-8
    }
    return o;
}

// --- Time zones -----------------------------------------------------------------

namespace {

constexpr int64_t kEpochAsFileTime = 116444736000000000LL;   // 1970-01-01 in 100 ns since 1601

bool ToSystemTime(const calcard::CivilTime& t, SYSTEMTIME& st)
{
    if (t.year < 1601 || t.year > 30827) return false;
    st = {};
    st.wYear = static_cast<WORD>(t.year);
    st.wMonth = static_cast<WORD>(t.month);
    st.wDay = static_cast<WORD>(t.day);
    st.wHour = static_cast<WORD>(t.hour);
    st.wMinute = static_cast<WORD>(t.minute);
    st.wSecond = static_cast<WORD>(t.second);
    return true;
}

bool SystemTimeToEpoch(const SYSTEMTIME& st, int64_t& utc)
{
    FILETIME ft{};
    if (!SystemTimeToFileTime(&st, &ft)) return false;
    const int64_t v = (static_cast<int64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    utc = (v - kEpochAsFileTime) / 10000000;
    return true;
}

// Windows' own zones, by their registry key name ("W. Europe Standard Time").
bool FindWindowsZone(const std::wstring& name, DYNAMIC_TIME_ZONE_INFORMATION& out)
{
    for (DWORD i = 0;; ++i) {
        DYNAMIC_TIME_ZONE_INFORMATION z{};
        if (EnumDynamicTimeZoneInformation(i, &z) != ERROR_SUCCESS) return false;
        if (_wcsicmp(z.TimeZoneKeyName, name.c_str()) == 0) {
            out = z;
            return true;
        }
    }
}

// ICU as shipped with Windows 10 1903+ in System32\icu.dll; loaded on
// demand, and only from System32.
struct Icu {
    using UCalendar = void;
    using UErrorCode = int;
    using UDate = double;
    UCalendar*(__cdecl* open)(const wchar_t*, int32_t, const char*, int, UErrorCode*) = nullptr;
    void(__cdecl* close)(UCalendar*) = nullptr;
    void(__cdecl* setDateTime)(UCalendar*, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, UErrorCode*) = nullptr;
    void(__cdecl* set)(UCalendar*, int, int32_t) = nullptr;
    UDate(__cdecl* getMillis)(const UCalendar*, UErrorCode*) = nullptr;
    int32_t(__cdecl* canonicalId)(const wchar_t*, int32_t, wchar_t*, int32_t, int8_t*, UErrorCode*) = nullptr;
    int32_t(__cdecl* windowsToIana)(const wchar_t*, int32_t, const char*, wchar_t*, int32_t, UErrorCode*) = nullptr;
    bool ok = false;

    static const Icu& Get()
    {
        static const Icu icu = [] {
            Icu i;
            HMODULE m = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!m) return i;
            auto load = [m](auto& fn, const char* name) {
                fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(reinterpret_cast<void*>(GetProcAddress(m, name)));
                return fn != nullptr;
            };
            i.ok = load(i.open, "ucal_open") && load(i.close, "ucal_close") && load(i.setDateTime, "ucal_setDateTime") &&
                   load(i.set, "ucal_set") && load(i.getMillis, "ucal_getMillis") &&
                   load(i.canonicalId, "ucal_getCanonicalTimeZoneID") &&
                   load(i.windowsToIana, "ucal_getTimeZoneIDForWindowsID");
            return i;
        }();
        return icu;
    }

    // ucal_open silently falls back to GMT for an unknown zone, so the id is
    // checked against ICU's zone list first.
    bool Resolve(const std::wstring& zone, const calcard::CivilTime& t, int64_t& utc) const
    {
        if (!ok || zone.empty() || zone.size() > 100) return false;
        UErrorCode status = 0;
        wchar_t canonical[128] = {};
        int8_t isSystem = 0;
        canonicalId(zone.c_str(), static_cast<int32_t>(zone.size()), canonical, 128, &isSystem, &status);
        if (status > 0 || !isSystem) return false;
        UCalendar* cal = open(zone.c_str(), static_cast<int32_t>(zone.size()), nullptr, 1 /* UCAL_GREGORIAN */, &status);
        if (status > 0 || !cal) return false;
        setDateTime(cal, t.year, t.month - 1, t.day, t.hour, t.minute, t.second, &status);
        set(cal, 14 /* UCAL_MILLISECOND */, 0);
        const UDate ms = getMillis(cal, &status);
        close(cal);
        if (status > 0) return false;
        utc = static_cast<int64_t>(ms / 1000.0);
        return true;
    }

    std::wstring FromWindows(const std::wstring& windowsName) const
    {
        if (!ok || windowsName.size() > 100) return {};
        UErrorCode status = 0;
        wchar_t id[128] = {};
        const int32_t n = windowsToIana(windowsName.c_str(), static_cast<int32_t>(windowsName.size()), "001", id, 128, &status);
        return status > 0 || n <= 0 || n >= 128 ? std::wstring() : std::wstring(id, static_cast<size_t>(n));
    }
};

bool ResolveZone(const std::string& tzid, const calcard::CivilTime& t, int64_t& utc)
{
    const std::wstring zone = Widen(tzid);
    SYSTEMTIME local{};
    if (!ToSystemTime(t, local)) return false;
    // A Windows zone name, as Outlook writes them: Windows' own rules.
    DYNAMIC_TIME_ZONE_INFORMATION dtzi{};
    if (FindWindowsZone(zone, dtzi)) {
        SYSTEMTIME st{};
        if (TzSpecificLocalTimeToSystemTimeEx(&dtzi, &local, &st)) return SystemTimeToEpoch(st, utc);
    }
    // An IANA name through ICU, or a Windows name ICU knows but this
    // system's registry does not.
    const Icu& icu = Icu::Get();
    if (icu.Resolve(zone, t, utc)) return true;
    const std::wstring iana = icu.FromWindows(zone);
    return !iana.empty() && icu.Resolve(iana, t, utc);
}

bool ToViewerLocal(int64_t utc, calcard::CivilTime& out)
{
    if (utc < -11644473600LL || utc > 910692730085LL) return false;   // FILETIME range
    const int64_t v = utc * 10000000 + kEpochAsFileTime;
    FILETIME ft{static_cast<DWORD>(v & 0xFFFFFFFF), static_cast<DWORD>(v >> 32)};
    SYSTEMTIME st{}, local{};
    DYNAMIC_TIME_ZONE_INFORMATION dtzi{};
    if (!FileTimeToSystemTime(&ft, &st)) return false;
    if (GetDynamicTimeZoneInformation(&dtzi) == TIME_ZONE_ID_INVALID) return false;
    if (!SystemTimeToTzSpecificLocalTimeEx(&dtzi, &st, &local)) return false;
    out = {local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute, local.wSecond};
    return true;
}

std::string FormatDateSystem(int y, int m, int d)
{
    SYSTEMTIME st{};
    if (!ToSystemTime({y, m, d, 0, 0, 0}, st)) return calcard::DefaultFormatDate(y, m, d);
    wchar_t buf[128] = {};
    if (!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &st, nullptr, buf, 128, nullptr))
        return calcard::DefaultFormatDate(y, m, d);
    return Narrow(buf);
}

std::string FormatTimeSystem(int h, int m, int s)
{
    SYSTEMTIME st{};
    st.wYear = 2000;
    st.wMonth = 1;
    st.wDay = 1;
    st.wHour = static_cast<WORD>(h);
    st.wMinute = static_cast<WORD>(m);
    st.wSecond = static_cast<WORD>(s);
    wchar_t buf[64] = {};
    if (!GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, s ? 0 : TIME_NOSECONDS, &st, nullptr, buf, 64))
        return calcard::DefaultFormatTime(h, m, s);
    return Narrow(buf);
}

}  // namespace

calcard::Environment MakeWindowsEnvironment(const Settings& settings)
{
    calcard::Environment env = calcard::PortableEnvironment();
    env.resolveZone = ResolveZone;
    env.toViewerLocal = ToViewerLocal;
    switch (settings.dateFormat) {
        case Settings::DateFormat::Iso: calcard::IsoDates(env); break;
        case Settings::DateFormat::English: break;   // PortableEnvironment's own
        case Settings::DateFormat::System:
            env.formatDate = FormatDateSystem;
            env.formatTime = FormatTimeSystem;
            break;
    }
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    env.nowUtc = ((static_cast<int64_t>(now.dwHighDateTime) << 32 | now.dwLowDateTime) - kEpochAsFileTime) / 10000000;
    return env;
}

}  // namespace tccv
