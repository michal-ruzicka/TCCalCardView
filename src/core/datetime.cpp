// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "datetime.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "text.h"

namespace calcard {

// --- Civil calendar (Howard Hinnant's algorithms) -----------------------------

int64_t DaysFromCivil(int y, int m, int d)
{
    const int64_t yy = static_cast<int64_t>(y) - (m <= 2 ? 1 : 0);
    const int64_t era = (yy >= 0 ? yy : yy - 399) / 400;
    const int64_t yoe = yy - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void CivilFromDays(int64_t z, int& y, int& m, int& d)
{
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yoe + era * 400 + (m <= 2 ? 1 : 0));
}

int Weekday(int y, int m, int d)
{
    const int64_t days = DaysFromCivil(y, m, d);
    return static_cast<int>(((days + 4) % 7 + 7) % 7);  // 1970-01-01 was a Thursday
}

int DaysInMonth(int y, int m)
{
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return kDays[m - 1];
}

int64_t ToEpoch(const CivilTime& t)
{
    return DaysFromCivil(t.year, t.month, t.day) * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
}

CivilTime FromEpoch(int64_t s)
{
    CivilTime t;
    int64_t days = s / 86400;
    int64_t rem = s % 86400;
    if (rem < 0) { rem += 86400; --days; }
    CivilFromDays(days, t.year, t.month, t.day);
    t.hour = static_cast<int>(rem / 3600);
    t.minute = static_cast<int>(rem % 3600 / 60);
    t.second = static_cast<int>(rem % 60);
    return t;
}

const char* WeekdayName(int wd)
{
    static const char* kNames[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    return (wd >= 0 && wd < 7) ? kNames[wd] : "?";
}

const char* MonthName(int m)
{
    static const char* kNames[] = {"January", "February", "March", "April", "May", "June", "July",
                                   "August", "September", "October", "November", "December"};
    return (m >= 1 && m <= 12) ? kNames[m - 1] : "?";
}

// --- Parsing ------------------------------------------------------------------

namespace {

bool Digits(std::string_view s, size_t pos, size_t n, int& out)
{
    if (pos + n > s.size()) return false;
    int v = 0;
    for (size_t i = pos; i < pos + n; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + (s[i] - '0');
    }
    out = v;
    return true;
}

bool ValidCivil(const CivilTime& t)
{
    return t.year >= 1 && t.year <= 9999 && t.month >= 1 && t.month <= 12 && t.day >= 1 &&
           t.day <= DaysInMonth(t.year, t.month) && t.hour >= 0 && t.hour <= 24 && t.minute >= 0 &&
           t.minute <= 59 && t.second >= 0 && t.second <= 60;
}

}  // namespace

DateTime ParseDateTime(std::string_view value, std::string_view tzid)
{
    DateTime dt;
    std::string s;
    for (char c : TrimView(value))
        if (c != '-' && c != ':') s += c;  // extended -> basic format
    // An offset written after the time ("...T140000+0100") was flattened too;
    // recover it from the original text below.
    CivilTime t;
    if (!Digits(s, 0, 4, t.year) || !Digits(s, 4, 2, t.month) || !Digits(s, 6, 2, t.day)) return dt;
    if (s.size() == 8) {
        if (!ValidCivil(t)) return dt;
        dt.kind = DateTime::Kind::Date;
        dt.t = t;
        return dt;
    }
    if (s[8] != 'T' && s[8] != 't') return dt;
    if (!Digits(s, 9, 2, t.hour) || !Digits(s, 11, 2, t.minute)) return dt;
    size_t p = 13;
    if (Digits(s, 13, 2, t.second)) p = 15;
    if (p < s.size() && (s[p] == '.' || s[p] == ',')) {  // fractional seconds
        ++p;
        while (p < s.size() && s[p] >= '0' && s[p] <= '9') ++p;
    }
    if (!ValidCivil(t)) return dt;
    if (t.hour == 24) {  // 24:00 means the end of the day
        if (t.minute != 0 || t.second != 0) return dt;
        t = FromEpoch(ToEpoch(CivilTime{t.year, t.month, t.day, 0, 0, 0}) + 86400);
    }
    if (t.second == 60) t.second = 59;  // leap second: close enough for display
    const std::string_view rest = std::string_view(s).substr(p);
    if (rest == "Z" || rest == "z") {
        dt.kind = DateTime::Kind::Utc;
    } else if (!rest.empty() && (rest[0] == '+' || rest[0] == '-')) {
        int off = 0;
        if (!ParseUtcOffset(rest, off)) return dt;
        t = FromEpoch(ToEpoch(t) - off);
        dt.kind = DateTime::Kind::Utc;
    } else if (rest.empty()) {
        const std::string z = NormalizeTzid(tzid);
        dt.kind = z.empty() ? DateTime::Kind::Floating : DateTime::Kind::Zoned;
        dt.tzid = z;
    } else {
        return dt;
    }
    dt.t = t;
    return dt;
}

Duration ParseDuration(std::string_view value)
{
    Duration d;
    std::string_view s = TrimView(value);
    size_t i = 0;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) d.negative = s[i++] == '-';
    if (i >= s.size() || (s[i] != 'P' && s[i] != 'p')) return d;
    ++i;
    bool inTime = false, any = false;
    int64_t total = 0;
    while (i < s.size()) {
        if (s[i] == 'T' || s[i] == 't') { inTime = true; ++i; continue; }
        int64_t n = 0;
        size_t start = i;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - start < 9) n = n * 10 + (s[i++] - '0');
        if (i == start || i >= s.size()) return Duration{};
        const char u = static_cast<char>(s[i] & ~0x20);
        ++i;
        if (!inTime && u == 'W') total += n * 7 * 86400;
        else if (!inTime && u == 'D') total += n * 86400;
        else if (inTime && u == 'H') total += n * 3600;
        else if (inTime && u == 'M') total += n * 60;
        else if (inTime && u == 'S') total += n;
        else return Duration{};
        any = true;
    }
    if (!any) return Duration{};
    d.valid = true;
    d.seconds = total;
    return d;
}

bool ParseUtcOffset(std::string_view value, int& seconds)
{
    std::string s;
    for (char c : TrimView(value))
        if (c != ':') s += c;
    if (s.size() < 3 || (s[0] != '+' && s[0] != '-')) return false;
    int h = 0, m = 0, sec = 0;
    if (!Digits(s, 1, 2, h)) return false;
    if (s.size() >= 5 && !Digits(s, 3, 2, m)) return false;
    if (s.size() >= 7 && !Digits(s, 5, 2, sec)) return false;
    if (s.size() != 3 && s.size() != 5 && s.size() != 7) return false;
    if (h > 23 || m > 59 || sec > 59) return false;
    seconds = (h * 3600 + m * 60 + sec) * (s[0] == '-' ? -1 : 1);
    return true;
}

std::string NormalizeTzid(std::string_view tzid)
{
    std::string z = Trim(tzid);
    if (z.size() >= 2 && z.front() == '"' && z.back() == '"') z = z.substr(1, z.size() - 2);
    if (!z.empty() && z[0] == '/') {
        static const char* kRegions[] = {"Africa/", "America/", "Antarctica/", "Arctic/", "Asia/", "Atlantic/",
                                         "Australia/", "Europe/", "Indian/", "Pacific/", "Etc/"};
        for (const char* r : kRegions) {
            const size_t at = z.find(r);
            if (at != std::string::npos) return z.substr(at);
        }
        const size_t last = z.rfind('/');
        if (last != std::string::npos && last + 1 < z.size()) return z.substr(last + 1);
    }
    return z;
}

// --- Rules (shared by VTIMEZONE evaluation and the description) ---------------

namespace {

struct RulePart {
    std::string key, value;
};

std::vector<RulePart> SplitRule(std::string_view rrule)
{
    std::vector<RulePart> out;
    size_t pos = 0;
    while (pos <= rrule.size()) {
        size_t end = rrule.find(';', pos);
        if (end == std::string_view::npos) end = rrule.size();
        std::string_view part = TrimView(rrule.substr(pos, end - pos));
        if (!part.empty()) {
            const size_t eq = part.find('=');
            RulePart rp;
            rp.key = ToUpperAscii(TrimView(part.substr(0, eq)));
            if (eq != std::string_view::npos) rp.value = Trim(part.substr(eq + 1));
            out.push_back(std::move(rp));
        }
        pos = end + 1;
    }
    return out;
}

std::vector<std::string> SplitComma(std::string_view v)
{
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= v.size()) {
        size_t end = v.find(',', pos);
        if (end == std::string_view::npos) end = v.size();
        std::string item = Trim(v.substr(pos, end - pos));
        if (!item.empty()) out.push_back(item);
        pos = end + 1;
    }
    return out;
}

int WeekdayFromCode(std::string_view code)
{
    static const char* kCodes[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    for (int i = 0; i < 7; ++i)
        if (EqualsIgnoreCase(code, kCodes[i])) return i;
    return -1;
}

// "-1SU" -> ordinal -1, weekday 0; "MO" -> ordinal 0, weekday 1.
bool ParseByDay(std::string_view s, int& ordinal, int& weekday)
{
    if (s.size() < 2) return false;
    weekday = WeekdayFromCode(s.substr(s.size() - 2));
    if (weekday < 0) return false;
    std::string_view num = s.substr(0, s.size() - 2);
    ordinal = 0;
    if (num.empty()) return true;
    const std::string n(num);
    char* end = nullptr;
    const long v = std::strtol(n.c_str(), &end, 10);
    if (!end || *end != '\0' || v == 0 || v < -53 || v > 53) return false;
    ordinal = static_cast<int>(v);
    return true;
}

bool ParseInt(std::string_view s, int& out)
{
    const std::string n = Trim(s);
    if (n.empty() || n.size() > 9) return false;
    char* end = nullptr;
    const long v = std::strtol(n.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    out = static_cast<int>(v);
    return true;
}

// Day of month of the `ordinal`-th `weekday` in y-m (ordinal < 0 counts from
// the end); 0 if there is none.
int NthWeekdayOfMonth(int y, int m, int ordinal, int weekday)
{
    const int dim = DaysInMonth(y, m);
    if (ordinal > 0) {
        const int first = Weekday(y, m, 1);
        const int d = 1 + (weekday - first + 7) % 7 + (ordinal - 1) * 7;
        return d <= dim ? d : 0;
    }
    const int last = Weekday(y, m, dim);
    const int d = dim - (last - weekday + 7) % 7 + (ordinal + 1) * 7;
    return d >= 1 ? d : 0;
}

// The onsets of a VTIMEZONE observance in `year`, as local times in the
// zone before the transition. Handles the yearly rules real zone data uses.
void OnsetsInYear(const Observance& o, int year, std::vector<CivilTime>& out)
{
    const CivilTime& s = o.start;
    if (year < s.year) return;
    auto push = [&](int y, int m, int d) {
        CivilTime t{y, m, d, s.hour, s.minute, s.second};
        if (ToEpoch(t) >= ToEpoch(s)) out.push_back(t);
    };
    for (const auto& r : o.rdates)
        if (r.year == year) out.push_back(r);
    if (o.rrule.empty()) {
        if (s.year == year) out.push_back(s);
        return;
    }
    std::string freq;
    std::vector<int> months, monthDays;
    std::vector<std::pair<int, int>> days;  // ordinal, weekday
    int64_t until = INT64_MAX;
    int count = 0;
    for (const auto& p : SplitRule(o.rrule)) {
        if (p.key == "FREQ") freq = ToUpperAscii(p.value);
        else if (p.key == "BYMONTH") {
            for (const auto& v : SplitComma(p.value)) { int n; if (ParseInt(v, n) && n >= 1 && n <= 12) months.push_back(n); }
        } else if (p.key == "BYMONTHDAY") {
            for (const auto& v : SplitComma(p.value)) { int n; if (ParseInt(v, n) && n != 0 && n >= -31 && n <= 31) monthDays.push_back(n); }
        } else if (p.key == "BYDAY") {
            for (const auto& v : SplitComma(p.value)) { int o2, w; if (ParseByDay(v, o2, w)) days.emplace_back(o2, w); }
        } else if (p.key == "UNTIL") {
            const DateTime u = ParseDateTime(p.value);
            if (u.IsValid()) until = ToEpoch(u.t) + (u.IsDate() ? 86399 : 0);
        } else if (p.key == "COUNT") {
            ParseInt(p.value, count);
        }
    }
    if (freq != "YEARLY") {  // never seen in real zone data; treat as one-off
        if (s.year == year) out.push_back(s);
        return;
    }
    if (count > 0 && year - s.year >= count) return;
    if (months.empty()) months.push_back(s.month);
    const size_t before = out.size();
    for (int m : months) {
        if (!days.empty() && !monthDays.empty()) {
            // e.g. BYMONTHDAY=8,9,10,11,12,13,14;BYDAY=SU: the second Sunday
            for (int md : monthDays) {
                const int d = md > 0 ? md : DaysInMonth(year, m) + md + 1;
                if (d < 1 || d > DaysInMonth(year, m)) continue;
                for (const auto& dw : days)
                    if (Weekday(year, m, d) == dw.second) push(year, m, d);
            }
        } else if (!days.empty()) {
            for (const auto& dw : days) {
                if (dw.first == 0) continue;
                const int d = NthWeekdayOfMonth(year, m, dw.first, dw.second);
                if (d > 0) push(year, m, d);
            }
        } else if (!monthDays.empty()) {
            for (int md : monthDays) {
                const int d = md > 0 ? md : DaysInMonth(year, m) + md + 1;
                if (d >= 1 && d <= DaysInMonth(year, m)) push(year, m, d);
            }
        } else if (s.day <= DaysInMonth(year, m)) {
            push(year, m, s.day);
        }
    }
    // UNTIL is in UTC; compare against the onset in UTC.
    out.erase(std::remove_if(out.begin() + static_cast<std::ptrdiff_t>(before), out.end(),
                             [&](const CivilTime& t) { return ToEpoch(t) - o.offsetFrom > until; }),
              out.end());
}

}  // namespace

bool TimeZoneDef::OffsetAtLocal(const CivilTime& local, int& offset, std::string* name) const
{
    const int64_t at = ToEpoch(local);
    const Observance* best = nullptr;
    int64_t bestOnset = INT64_MIN;
    for (const auto& o : observances) {
        std::vector<CivilTime> onsets;
        for (int y = std::max(o.start.year, local.year - 1); y <= local.year; ++y) OnsetsInYear(o, y, onsets);
        // A zone rule that started long ago and has no onset in these two
        // years (an UNTIL in the past, a one-off) still counts from its start.
        if (onsets.empty() && ToEpoch(o.start) <= at) onsets.push_back(o.start);
        for (const auto& t : onsets) {
            const int64_t e = ToEpoch(t);
            if (e <= at && e > bestOnset) { bestOnset = e; best = &o; }
        }
    }
    if (!best) {
        // Before every onset: the offset in force before the earliest one.
        for (const auto& o : observances)
            if (!best || ToEpoch(o.start) < ToEpoch(best->start)) best = &o;
        if (!best) return false;
        offset = best->offsetFrom;
        if (name) name->clear();
        return true;
    }
    offset = best->offsetTo;
    if (name) *name = best->name;
    return true;
}

// --- Environment ----------------------------------------------------------------

std::string DefaultFormatDate(int y, int m, int d)
{
    static const char* kWd[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* kMo[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (m < 1 || m > 12) return "?";
    std::string s = kWd[Weekday(y, m, d)];
    s += ", " + std::to_string(d) + " " + kMo[m - 1] + " " + std::to_string(y);
    return s;
}

std::string DefaultFormatTime(int h, int m, int s)
{
    char buf[16];
    auto two = [](int v, char* p) { p[0] = static_cast<char>('0' + v / 10 % 10); p[1] = static_cast<char>('0' + v % 10); };
    two(h, buf);
    buf[2] = ':';
    two(m, buf + 3);
    if (s != 0) {
        buf[5] = ':';
        two(s, buf + 6);
        buf[8] = 0;
    } else {
        buf[5] = 0;
    }
    return buf;
}

std::string IsoFormatDate(int y, int m, int d)
{
    static const char* kWd[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    if (m < 1 || m > 12 || d < 1 || d > 31) return "?";
    char buf[32];
    std::snprintf(buf, sizeof buf, "%s %04d-%02d-%02d", kWd[Weekday(y, m, d)], y, m, d);
    return buf;
}

std::string IsoFormatTime(int h, int m, int s)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d:%02d", h, m, s);
    return buf;
}

std::string IsoOffset(int64_t seconds)
{
    const char sign = seconds < 0 ? '-' : '+';
    const int64_t a = seconds < 0 ? -seconds : seconds;
    char buf[16];
    std::snprintf(buf, sizeof buf, "%c%02d:%02d", sign, static_cast<int>(a / 3600 % 100), static_cast<int>(a / 60 % 60));
    return buf;
}

void IsoDates(Environment& env)
{
    env.formatDate = IsoFormatDate;
    env.formatTime = IsoFormatTime;
    env.iso = true;
}

Environment PortableEnvironment()
{
    Environment env;
    env.formatDate = DefaultFormatDate;
    env.formatTime = DefaultFormatTime;
    return env;
}

// --- Recurrence description -----------------------------------------------------

namespace {

std::string OrdinalSuffix(int n)
{
    const int a = std::abs(n);
    const char* suf = "th";
    if (a % 100 < 11 || a % 100 > 13) {
        if (a % 10 == 1) suf = "st";
        else if (a % 10 == 2) suf = "nd";
        else if (a % 10 == 3) suf = "rd";
    }
    return std::to_string(a) + suf;
}

// "first", "second", ..., "last", "second-to-last"
std::string OrdinalWord(int n)
{
    static const char* kWords[] = {"", "first", "second", "third", "fourth", "fifth"};
    if (n >= 1 && n <= 5) return kWords[n];
    if (n == -1) return "last";
    if (n < -1) return OrdinalSuffix(-n) + "-to-last";
    return OrdinalSuffix(n);
}

// Ordinal of a day number that may count from the end ("-1" -> "last day").
std::string DayOrdinal(int n)
{
    if (n == -1) return "the last day";
    if (n < -1) return "the " + OrdinalSuffix(-n) + "-to-last day";
    return "the " + OrdinalSuffix(n);
}

std::string JoinList(const std::vector<std::string>& items, const char* conj = "and")
{
    std::string s;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) s += (i + 1 == items.size()) ? std::string(" ") + conj + " " : ", ";
        s += items[i];
    }
    return s;
}

std::string Plural(int n, const char* one, const char* many)
{
    return n == 1 ? one : std::to_string(n) + " " + many;
}

}  // namespace

std::string DescribeRRule(std::string_view rrule, const Environment& env)
{
    const auto parts = SplitRule(rrule);
    std::string freq;
    int interval = 1, count = 0, setpos = 0;
    std::vector<std::pair<int, int>> byDay;
    std::vector<int> byMonth, byMonthDay, byYearDay, byWeekNo, byHour, byMinute, bySetPos;
    std::string until, extra;
    bool badDay = false;
    for (const auto& p : parts) {
        if (p.key == "FREQ") freq = ToUpperAscii(p.value);
        else if (p.key == "INTERVAL") { if (!ParseInt(p.value, interval) || interval < 1) interval = 1; }
        else if (p.key == "COUNT") ParseInt(p.value, count);
        else if (p.key == "UNTIL") {
            const DateTime u = ParseDateTime(p.value);
            until = u.IsValid() ? (env.formatDate ? env.formatDate(u.t.year, u.t.month, u.t.day)
                                                  : DefaultFormatDate(u.t.year, u.t.month, u.t.day))
                                : p.value;
        } else if (p.key == "BYDAY") {
            for (const auto& v : SplitComma(p.value)) {
                int o, w;
                if (ParseByDay(v, o, w)) byDay.emplace_back(o, w);
                else badDay = true;
            }
        } else if (p.key == "BYMONTH" || p.key == "BYMONTHDAY" || p.key == "BYYEARDAY" || p.key == "BYWEEKNO" ||
                   p.key == "BYHOUR" || p.key == "BYMINUTE" || p.key == "BYSETPOS") {
            auto& vec = p.key == "BYMONTH" ? byMonth : p.key == "BYMONTHDAY" ? byMonthDay
                      : p.key == "BYYEARDAY" ? byYearDay : p.key == "BYWEEKNO" ? byWeekNo
                      : p.key == "BYHOUR" ? byHour : p.key == "BYMINUTE" ? byMinute : bySetPos;
            for (const auto& v : SplitComma(p.value)) { int n; if (ParseInt(v, n)) vec.push_back(n); }
        } else if (p.key == "WKST" || p.key == "BYSECOND") {
            // no visible effect worth describing
        } else {
            extra += (extra.empty() ? "" : "; ") + p.key + (p.value.empty() ? "" : "=" + p.value);
        }
    }
    if (bySetPos.size() == 1) setpos = bySetPos.front();

    std::string s;
    const bool weekdaysOnly = byDay.size() == 5 && [&] {
        int mask = 0;
        for (const auto& d : byDay) if (d.first == 0) mask |= 1 << d.second;
        return mask == 0x3E;
    }();
    if (freq == "DAILY") s = interval == 1 ? (weekdaysOnly ? "Every weekday" : "Daily") : "Every " + Plural(interval, "day", "days");
    else if (freq == "WEEKLY") s = interval == 1 ? "Weekly" : "Every " + Plural(interval, "week", "weeks");
    else if (freq == "MONTHLY") s = interval == 1 ? "Monthly" : "Every " + Plural(interval, "month", "months");
    else if (freq == "YEARLY") s = interval == 1 ? "Yearly" : "Every " + Plural(interval, "year", "years");
    else if (freq == "HOURLY") s = interval == 1 ? "Hourly" : "Every " + Plural(interval, "hour", "hours");
    else if (freq == "MINUTELY") s = interval == 1 ? "Every minute" : "Every " + Plural(interval, "minute", "minutes");
    else if (freq == "SECONDLY") s = interval == 1 ? "Every second" : "Every " + Plural(interval, "second", "seconds");
    else return "Repeats (" + std::string(TrimView(rrule)) + ")";

    std::vector<std::string> monthNames;
    for (int m : byMonth) monthNames.push_back(MonthName(m));

    if (!byDay.empty() && !(freq == "DAILY" && weekdaysOnly)) {
        std::vector<std::string> plain, ordered;
        for (const auto& d : byDay) {
            if (d.first == 0) plain.push_back(WeekdayName(d.second));
            else ordered.push_back("the " + OrdinalWord(d.first) + " " + WeekdayName(d.second));
        }
        if (!plain.empty()) {
            if (setpos != 0) {
                s += " on the " + OrdinalWord(setpos) + " " +
                     (weekdaysOnly ? std::string("weekday") : JoinList(plain, "or"));
            } else if (freq == "MONTHLY" || freq == "YEARLY") {
                s += " on every " + JoinList(plain, "and");
            } else {
                s += weekdaysOnly ? " on weekdays" : " on " + JoinList(plain);
            }
        }
        if (!ordered.empty()) s += (plain.empty() ? " on " : " and ") + JoinList(ordered);
        if (!monthNames.empty() && freq == "YEARLY") s += " of " + JoinList(monthNames, "or");
    }
    if (!byMonthDay.empty()) {
        std::vector<std::string> days;
        for (int d : byMonthDay) days.push_back(DayOrdinal(d));
        if (freq == "YEARLY" && byDay.empty() && monthNames.size() == 1 && byMonthDay.size() == 1 && byMonthDay[0] > 0)
            s += " on " + std::to_string(byMonthDay[0]) + " " + monthNames[0];
        else
            s += " on " + JoinList(days) + (freq == "YEARLY" && byDay.empty() && !monthNames.empty() ? " of " + JoinList(monthNames, "and") : "");
        if (byMonthDay.size() == 1 && byMonthDay[0] > 0 && byDay.empty() && freq == "MONTHLY") s += " day";
    }
    if (!monthNames.empty() && byDay.empty() && byMonthDay.empty()) s += " in " + JoinList(monthNames);
    if (!monthNames.empty() && freq != "YEARLY" && !(byDay.empty() && byMonthDay.empty())) s += " in " + JoinList(monthNames);
    if (!byYearDay.empty()) {
        std::vector<std::string> days;
        for (int d : byYearDay) days.push_back(DayOrdinal(d));
        s += " on " + JoinList(days) + " of the year";
    }
    if (!byWeekNo.empty()) {
        std::vector<std::string> weeks;
        for (int w : byWeekNo) weeks.push_back(std::to_string(w));
        s += std::string(" in week") + (weeks.size() > 1 ? "s " : " ") + JoinList(weeks);
    }
    if (setpos != 0 && byDay.empty()) s += " (occurrence " + std::to_string(setpos) + " of each period)";
    if (bySetPos.size() > 1) {
        std::vector<std::string> pos;
        for (int p : bySetPos) pos.push_back(std::to_string(p));
        s += " (occurrences " + JoinList(pos) + " of each period)";
    }
    if (!byHour.empty()) {
        std::vector<std::string> times;
        const std::vector<int> mins = byMinute.empty() ? std::vector<int>{-1} : byMinute;
        for (int h : byHour)
            for (int m : mins)
                if (times.size() < 12)
                    times.push_back(m < 0 ? std::to_string(h) + " h"
                                          : (env.formatTime ? env.formatTime(h, m, 0) : DefaultFormatTime(h, m, 0)));
        s += " at " + JoinList(times);
    } else if (!byMinute.empty()) {
        std::vector<std::string> mins;
        for (int m : byMinute) mins.push_back(std::to_string(m));
        s += " at minute " + JoinList(mins);
    }
    if (badDay) s += " (some BYDAY values were not understood)";
    if (count > 0) s += ", " + Plural(count, "once", "times");
    if (!until.empty()) s += ", until " + until;
    if (!extra.empty()) s += " [" + extra + "]";
    return s;
}

// --- vCalendar 1.0 rules ---------------------------------------------------------

std::string VCal10RuleToRRule(std::string_view rule)
{
    std::vector<std::string> tok;
    {
        size_t pos = 0;
        const std::string r = Trim(rule);
        while (pos < r.size()) {
            while (pos < r.size() && r[pos] == ' ') ++pos;
            size_t e = pos;
            while (e < r.size() && r[e] != ' ') ++e;
            if (e > pos) tok.push_back(r.substr(pos, e - pos));
            pos = e;
        }
    }
    if (tok.empty()) return "";
    std::string head = ToUpperAscii(tok[0]);
    std::string freq;
    size_t numAt = 0;
    if (head.rfind("MP", 0) == 0) { freq = "MONTHLY"; numAt = 2; }
    else if (head.rfind("MD", 0) == 0) { freq = "MONTHLY"; numAt = 2; }
    else if (head.rfind("YM", 0) == 0) { freq = "YEARLY"; numAt = 2; }
    else if (head.rfind("YD", 0) == 0) { freq = "YEARLY"; numAt = 2; }
    else if (head.rfind("D", 0) == 0) { freq = "DAILY"; numAt = 1; }
    else if (head.rfind("W", 0) == 0) { freq = "WEEKLY"; numAt = 1; }
    else return "";
    int interval = 1;
    if (!ParseInt(head.substr(numAt), interval) || interval < 1) return "";
    const std::string kind = head.substr(0, numAt);

    std::string out = "FREQ=" + freq;
    if (interval != 1) out += ";INTERVAL=" + std::to_string(interval);
    std::vector<std::string> weekdays, occurrences, numbers, hours, minutes;
    std::string count = "2", until;  // vCalendar 1.0 default duration is #2
    for (size_t i = 1; i < tok.size(); ++i) {
        std::string t = ToUpperAscii(tok[i]);
        while (!t.empty() && t.back() == '$') t.pop_back();  // "$" marks a modifier as optional
        if (t.empty()) continue;
        if (t[0] == '#') {
            count = t.substr(1);
            until.clear();
        } else if (t.size() >= 8 && t[0] >= '0' && t[0] <= '9' && (t.size() == 8 || t[8] == 'T')) {
            until = t;
            count.clear();
        } else if (WeekdayFromCode(t) >= 0 && t.size() == 2) {
            weekdays.push_back(t);
        } else if (kind == "MP" && (t.back() == '+' || t.back() == '-')) {
            occurrences.push_back((t.back() == '-' ? "-" : "") + t.substr(0, t.size() - 1));
        } else if (t == "LD") {
            numbers.push_back("-1");
        } else if (kind == "D" && t.size() == 4) {
            hours.push_back(std::to_string(std::atoi(t.substr(0, 2).c_str())));
            minutes.push_back(std::to_string(std::atoi(t.substr(2, 2).c_str())));
        } else {
            const bool fromEnd = t.back() == '-';
            if (t.back() == '+' || t.back() == '-') t.pop_back();
            int n;
            if (!ParseInt(t, n)) return "";
            numbers.push_back((fromEnd ? "-" : "") + std::to_string(n));
        }
    }
    auto join = [](const std::vector<std::string>& v) {
        std::string s;
        for (const auto& x : v) s += (s.empty() ? "" : ",") + x;
        return s;
    };
    if (kind == "W" && !weekdays.empty()) out += ";BYDAY=" + join(weekdays);
    if (kind == "MP") {
        std::vector<std::string> byday;
        const std::vector<std::string> occ = occurrences.empty() ? std::vector<std::string>{"1"} : occurrences;
        for (const auto& o : occ)
            for (const auto& w : weekdays) byday.push_back(o + w);
        if (!byday.empty()) out += ";BYDAY=" + join(byday);
    }
    if (kind == "MD" && !numbers.empty()) out += ";BYMONTHDAY=" + join(numbers);
    if (kind == "YM" && !numbers.empty()) out += ";BYMONTH=" + join(numbers);
    if (kind == "YD" && !numbers.empty()) out += ";BYYEARDAY=" + join(numbers);
    if (kind == "D" && !hours.empty()) {
        out += ";BYHOUR=" + join(hours);
        // vCalendar lists whole times; keep the minutes only when they agree.
        bool same = true;
        for (const auto& m : minutes) same = same && m == minutes.front();
        if (same && minutes.front() != "0") out += ";BYMINUTE=" + minutes.front();
    }
    if (!until.empty()) out += ";UNTIL=" + until;
    else if (!count.empty() && count != "0") out += ";COUNT=" + count;
    return out;
}

// --- Recurrence expansion -----------------------------------------------------------

namespace {

struct Rule {
    enum class Freq { None, Daily, Weekly, Monthly, Yearly } freq = Freq::None;
    int interval = 1;
    int count = 0;
    bool hasUntil = false;
    DateTime until;
    int wkst = 1;                                   // Monday
    std::vector<std::pair<int, int>> byDay;         // (ordinal, weekday 0 = Sunday)
    std::vector<int> byMonth, byMonthDay, byYearDay, byWeekNo, byHour, byMinute, bySecond, bySetPos;
};

bool ParseRule(std::string_view text, Rule& r)
{
    auto ints = [](const std::string& v, std::vector<int>& out, int lo, int hi, bool noZero) {
        for (const auto& x : SplitComma(v)) {
            int n = 0;
            if (!ParseInt(x, n) || n < lo || n > hi || (noZero && n == 0)) return false;
            out.push_back(n);
        }
        return true;
    };
    for (const auto& p : SplitRule(text)) {
        bool ok = true;
        if (p.key == "FREQ") {
            const std::string f = ToUpperAscii(p.value);
            r.freq = f == "DAILY" ? Rule::Freq::Daily : f == "WEEKLY" ? Rule::Freq::Weekly
                   : f == "MONTHLY" ? Rule::Freq::Monthly : f == "YEARLY" ? Rule::Freq::Yearly : Rule::Freq::None;
            ok = r.freq != Rule::Freq::None;   // SECONDLY, MINUTELY, HOURLY: not expanded
        } else if (p.key == "INTERVAL") ok = ParseInt(p.value, r.interval) && r.interval >= 1 && r.interval <= 10000;
        else if (p.key == "COUNT") ok = ParseInt(p.value, r.count) && r.count >= 1;
        else if (p.key == "UNTIL") { r.until = ParseDateTime(p.value); ok = r.hasUntil = r.until.IsValid(); }
        else if (p.key == "WKST") ok = (r.wkst = WeekdayFromCode(p.value)) >= 0;
        else if (p.key == "BYDAY") {
            for (const auto& v : SplitComma(p.value)) {
                int o = 0, w = 0;
                if (!ParseByDay(v, o, w)) return false;
                r.byDay.emplace_back(o, w);
            }
        }
        else if (p.key == "BYMONTH") ok = ints(p.value, r.byMonth, 1, 12, true);
        else if (p.key == "BYMONTHDAY") ok = ints(p.value, r.byMonthDay, -31, 31, true);
        else if (p.key == "BYYEARDAY") ok = ints(p.value, r.byYearDay, -366, 366, true);
        else if (p.key == "BYWEEKNO") ok = ints(p.value, r.byWeekNo, -53, 53, true);
        else if (p.key == "BYHOUR") ok = ints(p.value, r.byHour, 0, 23, false);
        else if (p.key == "BYMINUTE") ok = ints(p.value, r.byMinute, 0, 59, false);
        else if (p.key == "BYSECOND") ok = ints(p.value, r.bySecond, 0, 60, false);
        else if (p.key == "BYSETPOS") ok = ints(p.value, r.bySetPos, -366, 366, true);
        else ok = p.key.rfind("X-", 0) == 0;     // an unknown part could change the meaning
        if (!ok) return false;
    }
    return r.freq != Rule::Freq::None;
}

bool Has(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// First day of week 1 of `year` (RFC 5545: the first week with at least
// four days of the year, weeks starting on `wkst`).
int64_t WeekOneStart(int year, int wkst)
{
    const int64_t jan1 = DaysFromCivil(year, 1, 1);
    const int back = (Weekday(year, 1, 1) - wkst + 7) % 7;
    return back <= 3 ? jan1 - back : jan1 + (7 - back);
}

// Whether `day` (in `year`) is in one of the weeks of BYWEEKNO.
bool InWeeks(int64_t day, int year, const Rule& r)
{
    int64_t w1 = WeekOneStart(year, r.wkst), next = WeekOneStart(year + 1, r.wkst);
    int y = year;
    if (day < w1) { --y; next = w1; w1 = WeekOneStart(y, r.wkst); }
    else if (day >= next) { ++y; w1 = next; next = WeekOneStart(y + 1, r.wkst); }
    const int weeks = static_cast<int>((next - w1) / 7);
    const int wk = static_cast<int>((day - w1) / 7) + 1;
    return Has(r.byWeekNo, wk) || Has(r.byWeekNo, wk - weeks - 1);
}

// Whether a day of the current period matches every BYxxx day filter.
// `ordinalInMonth` says where BYDAY ordinals count from (MONTHLY, or YEARLY
// with BYMONTH) and `ordinalInYear` the yearly case; otherwise they are
// ignored, as RFC 5545 says for WEEKLY and DAILY.
bool DayMatches(int y, int m, int d, const Rule& r, bool ordinalInMonth, bool ordinalInYear)
{
    if (!r.byMonth.empty() && !Has(r.byMonth, m)) return false;
    const int64_t day = DaysFromCivil(y, m, d);
    if (!r.byWeekNo.empty() && !InWeeks(day, y, r)) return false;
    if (!r.byYearDay.empty()) {
        const int yd = static_cast<int>(day - DaysFromCivil(y, 1, 1)) + 1;
        const int len = static_cast<int>(DaysFromCivil(y + 1, 1, 1) - DaysFromCivil(y, 1, 1));
        if (!Has(r.byYearDay, yd) && !Has(r.byYearDay, yd - len - 1)) return false;
    }
    if (!r.byMonthDay.empty()) {
        const int len = DaysInMonth(y, m);
        if (!Has(r.byMonthDay, d) && !Has(r.byMonthDay, d - len - 1)) return false;
    }
    if (!r.byDay.empty()) {
        const int wd = Weekday(y, m, d);
        bool any = false;
        for (const auto& [ord, w] : r.byDay) {
            if (w != wd) continue;
            if (ord == 0 || (!ordinalInMonth && !ordinalInYear)) { any = true; break; }
            int nth, total;
            if (ordinalInMonth) {
                nth = (d - 1) / 7 + 1;
                total = nth + (DaysInMonth(y, m) - d) / 7;
            } else {
                const int yd = static_cast<int>(day - DaysFromCivil(y, 1, 1));
                const int len = static_cast<int>(DaysFromCivil(y + 1, 1, 1) - DaysFromCivil(y, 1, 1));
                nth = yd / 7 + 1;
                total = nth + (len - 1 - yd) / 7;
            }
            if (ord == nth || ord == nth - total - 1) { any = true; break; }
        }
        if (!any) return false;
    }
    return true;
}

}  // namespace

Expansion ExpandRRule(std::string_view rrule, const CivilTime& start, bool dateOnly, size_t limit,
                      const std::function<bool(const CivilTime&, const DateTime&)>& afterUntil,
                      long* sharedBudget)
{
    Expansion out;
    Rule r;
    if (!ParseRule(rrule, r) || limit == 0) return out;
    out.supported = true;
    using F = Rule::Freq;

    // Parts the rule leaves out come from DTSTART (RFC 5545, 3.3.10).
    if (r.byWeekNo.empty() && r.byYearDay.empty() && r.byMonthDay.empty() && r.byDay.empty()) {
        if (r.freq == F::Yearly) {
            if (r.byMonth.empty()) r.byMonth.push_back(start.month);
            r.byMonthDay.push_back(start.day);
        } else if (r.freq == F::Monthly) {
            r.byMonthDay.push_back(start.day);
        } else if (r.freq == F::Weekly) {
            r.byDay.emplace_back(0, Weekday(start.year, start.month, start.day));
        }
    }
    std::vector<int> hours = r.byHour, minutes = r.byMinute, seconds = r.bySecond;
    if (dateOnly) hours = {0}, minutes = {0}, seconds = {0};
    if (hours.empty()) hours.push_back(start.hour);
    if (minutes.empty()) minutes.push_back(start.minute);
    if (seconds.empty()) seconds.push_back(start.second);
    for (auto* v : {&hours, &minutes, &seconds}) {
        std::sort(v->begin(), v->end());
        v->erase(std::unique(v->begin(), v->end()), v->end());
    }
    if (hours.size() * minutes.size() * seconds.size() > 100) { out.supported = false; return out; }

    auto pastUntil = [&](const CivilTime& t) {
        if (!r.hasUntil) return false;
        if (afterUntil) return afterUntil(t, r.until);
        CivilTime u = r.until.t;
        if (r.until.IsDate()) u.hour = 23, u.minute = 59, u.second = 59;
        return ToEpoch(t) > ToEpoch(u);
    };

    // DTSTART is the first occurrence, whether or not it matches the rule.
    out.times.push_back(start);
    const int64_t startKey = ToEpoch(start);
    size_t produced = 1;
    const size_t countLimit = r.count > 0 ? static_cast<size_t>(r.count) : SIZE_MAX;
    if (produced >= countLimit) { out.complete = true; return out; }

    // Bounds: no year past 9999, and a budget of day checks, so that a rule
    // that never matches (BYMONTH=2;BYMONTHDAY=30) cannot keep it busy.
    const long allowed = sharedBudget ? std::min(50000L, std::max(0L, *sharedBudget)) : 50000L;
    long budget = allowed;
    struct Charge {
        long* shared;
        const long& left;
        long allowed;
        ~Charge() { if (shared) *shared -= allowed - std::max(0L, left); }
    } charge{sharedBudget, budget, allowed};
    const int64_t startDay = DaysFromCivil(start.year, start.month, start.day);
    std::vector<CivilTime> candidates;
    for (int64_t k = 0;; ++k) {
        // The days of period k.
        int64_t first = 0, last = 0;
        bool inMonth = false, inYear = false;
        switch (r.freq) {
            case F::Daily: first = last = startDay + k * r.interval; break;
            case F::Weekly: {
                const int64_t wk = startDay - (Weekday(start.year, start.month, start.day) - r.wkst + 7) % 7;
                first = wk + 7 * k * r.interval;
                last = first + 6;
                break;
            }
            case F::Monthly: {
                const int64_t idx = static_cast<int64_t>(start.year) * 12 + (start.month - 1) + k * r.interval;
                const int y = static_cast<int>(idx / 12), m = static_cast<int>(idx % 12) + 1;
                if (y > 9999) { out.complete = false; return out; }
                first = DaysFromCivil(y, m, 1);
                last = first + DaysInMonth(y, m) - 1;
                inMonth = true;
                break;
            }
            case F::Yearly: {
                const int64_t y = start.year + k * r.interval;
                if (y > 9999) { out.complete = false; return out; }
                first = DaysFromCivil(static_cast<int>(y), 1, 1);
                last = DaysFromCivil(static_cast<int>(y) + 1, 1, 1) - 1;
                inMonth = !r.byMonth.empty() && r.byWeekNo.empty();
                inYear = r.byMonth.empty() && r.byWeekNo.empty();
                break;
            }
            case F::None: return out;
        }
        if (first > DaysFromCivil(9999, 12, 31)) return out;

        candidates.clear();
        for (int64_t day = first; day <= last; ++day) {
            if (--budget < 0) return out;          // incomplete
            CivilTime c;
            CivilFromDays(day, c.year, c.month, c.day);
            if (!r.byMonth.empty() && !Has(r.byMonth, c.month)) {
                day += DaysInMonth(c.year, c.month) - c.day;   // skip the rest of the month
                continue;
            }
            if (!DayMatches(c.year, c.month, c.day, r, inMonth, inYear)) continue;
            for (int h : hours)
                for (int mi : minutes)
                    for (int s : seconds) {
                        c.hour = h, c.minute = mi, c.second = s;
                        candidates.push_back(c);
                    }
        }
        if (!r.bySetPos.empty() && !candidates.empty()) {
            std::vector<CivilTime> picked;
            const int n = static_cast<int>(candidates.size());
            for (int pos : r.bySetPos) {
                const int i = pos > 0 ? pos - 1 : n + pos;
                if (i >= 0 && i < n) picked.push_back(candidates[static_cast<size_t>(i)]);
            }
            std::sort(picked.begin(), picked.end(),
                      [](const CivilTime& a, const CivilTime& b) { return ToEpoch(a) < ToEpoch(b); });
            picked.erase(std::unique(picked.begin(), picked.end(),
                                     [](const CivilTime& a, const CivilTime& b) { return ToEpoch(a) == ToEpoch(b); }),
                         picked.end());
            candidates.swap(picked);
        }
        for (const auto& c : candidates) {
            const int64_t key = ToEpoch(c);
            if (key <= startKey) continue;
            if (pastUntil(c)) { out.complete = true; return out; }
            if (out.times.size() >= limit) return out;   // more to come
            out.times.push_back(c);
            if (++produced >= countLimit) { out.complete = true; return out; }
        }
    }
}

}  // namespace calcard
