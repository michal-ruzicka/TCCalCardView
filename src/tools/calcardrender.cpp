// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// calcardrender - renders a calendar or contact file the way the plugin does,
// as HTML or plain text, on any platform. A development tool: it lets the
// parsers and the view be tried, diffed and tested without Windows.
//
//   calcardrender [--text] [--theme auto|light|dark] [--legacy-charset NAME]
//             [--utc-offset +HHMM] [--now YYYY-MM-DD] [--date-format english|iso] FILE
//
// Dates are English ("Tue, 16 Mar 2027, 14:00") unless --date-format iso
// asks for the plugin's default ("Tue 2027-03-16 14:00:00 +01:00").
//
// Without --utc-offset the viewer's time zone is the process's own (TZ),
// and zones a file does not define are looked up in the system zoneinfo
// (POSIX only). With it, a fixed offset is used and no lookup happens,
// which makes the output reproducible.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "../core/document.h"

namespace {

int Usage()
{
    std::cerr << "usage: calcardrender [--text] [--theme auto|light|dark] [--legacy-charset NAME]\n"
                 "                 [--utc-offset +HHMM] [--now YYYY-MM-DD] [--date-format english|iso] FILE\n";
    return 2;
}

#ifndef _WIN32
// Looks a zone up in the system zoneinfo by switching TZ for one mktime().
bool ResolveWithZoneinfo(const std::string& tzid, const calcard::CivilTime& t, int64_t& utc)
{
    if (tzid.empty() || tzid.find("..") != std::string::npos || tzid[0] == '/' || tzid.find(' ') != std::string::npos)
        return false;
    const std::string path = "/usr/share/zoneinfo/" + tzid;
    if (FILE* f = std::fopen(path.c_str(), "rb")) std::fclose(f);
    else return false;
    const char* old = std::getenv("TZ");
    const std::string saved = old ? old : "";
    setenv("TZ", tzid.c_str(), 1);
    tzset();
    std::tm tm{};
    tm.tm_year = t.year - 1900;
    tm.tm_mon = t.month - 1;
    tm.tm_mday = t.day;
    tm.tm_hour = t.hour;
    tm.tm_min = t.minute;
    tm.tm_sec = t.second;
    tm.tm_isdst = -1;
    const std::time_t r = mktime(&tm);
    if (old) setenv("TZ", saved.c_str(), 1);
    else unsetenv("TZ");
    tzset();
    if (r == static_cast<std::time_t>(-1)) return false;
    utc = static_cast<int64_t>(r);
    return true;
}
#endif

}  // namespace

int main(int argc, char** argv)
{
    bool text = false;
    calcard::RenderOptions ro;
    calcard::ParseOptions po;
    bool fixedOffset = false;
    int offset = 0;
    int64_t now = 0;
    bool iso = false;
    const char* file = nullptr;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (a == "--text") text = true;
        else if (a == "--theme") {
            const char* v = next();
            if (!v) return Usage();
            ro.theme = std::strcmp(v, "light") == 0 ? calcard::RenderOptions::Theme::Light
                     : std::strcmp(v, "dark") == 0 ? calcard::RenderOptions::Theme::Dark : calcard::RenderOptions::Theme::Auto;
        } else if (a == "--legacy-charset") {
            const char* v = next();
            if (!v || calcard::CharsetFromName(v) == calcard::Charset::Unknown) return Usage();
            po.legacyCharset = calcard::CharsetFromName(v);
        } else if (a == "--utc-offset") {
            const char* v = next();
            if (!v || !calcard::ParseUtcOffset(v, offset)) return Usage();
            fixedOffset = true;
        } else if (a == "--date-format") {
            const char* v = next();
            if (!v || (std::strcmp(v, "english") != 0 && std::strcmp(v, "iso") != 0)) return Usage();
            iso = std::strcmp(v, "iso") == 0;
        } else if (a == "--now") {
            const char* v = next();
            const calcard::DateTime d = v ? calcard::ParseDateTime(v) : calcard::DateTime{};
            if (!d.IsValid()) return Usage();
            now = calcard::ToEpoch(d.t);
        } else if (!a.empty() && a[0] == '-') {
            return Usage();
        } else if (!file) {
            file = argv[i];
        } else {
            return Usage();
        }
    }
    if (!file) return Usage();

    std::ifstream in(file, std::ios::binary);
    if (!in) {
        std::cerr << "calcardrender: cannot open " << file << "\n";
        return 1;
    }
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    calcard::Environment env = calcard::PortableEnvironment();
    env.nowUtc = now;
    if (iso) calcard::IsoDates(env);
    if (fixedOffset) {
        env.toViewerLocal = [offset](int64_t utc, calcard::CivilTime& local) {
            local = calcard::FromEpoch(utc + offset);
            return true;
        };
    } else {
#ifndef _WIN32
        env.resolveZone = ResolveWithZoneinfo;
        env.toViewerLocal = [](int64_t utc, calcard::CivilTime& local) {
            const std::time_t t = static_cast<std::time_t>(utc);
            std::tm tm{};
            if (!localtime_r(&t, &tm)) return false;
            local = {tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec};
            return true;
        };
#endif
    }

    const calcard::Document doc = calcard::ParseDocument(bytes, po);
    const char* slash = std::strrchr(file, '/');
    ro.title = slash ? slash + 1 : file;
    std::cout << (text ? calcard::RenderText(doc, env) : calcard::RenderHtml(doc, env, ro));
    return doc.Empty() ? 3 : 0;
}
