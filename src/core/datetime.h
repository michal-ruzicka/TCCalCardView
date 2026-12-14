// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Dates, times, durations, time zones and recurrence rules.
//
// Everything that needs the operating system (the viewer's own time zone,
// IANA / Windows zone names a file does not define, locale-aware
// formatting) goes through the hooks in `Environment`, which the Windows
// plugin fills from Win32 and ICU and the tests fill with fixed values.

#ifndef TCCV_CORE_DATETIME_H
#define TCCV_CORE_DATETIME_H

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace calcard {

struct CivilTime {
    int year = 0, month = 0, day = 0;   // month 1..12, day 1..31
    int hour = 0, minute = 0, second = 0;
};

// Days since 1970-01-01 of a proleptic Gregorian date, and back.
int64_t DaysFromCivil(int y, int m, int d);
void CivilFromDays(int64_t days, int& y, int& m, int& d);
// 0 = Sunday ... 6 = Saturday.
int Weekday(int y, int m, int d);
int DaysInMonth(int y, int m);
// Seconds since the epoch of a civil time taken as UTC, and back.
int64_t ToEpoch(const CivilTime& t);
CivilTime FromEpoch(int64_t seconds);

struct DateTime {
    enum class Kind { Invalid, Date, Floating, Utc, Zoned };
    Kind kind = Kind::Invalid;
    CivilTime t;
    std::string tzid;                    // for Zoned
    bool IsValid() const { return kind != Kind::Invalid; }
    bool IsDate() const { return kind == Kind::Date; }
};

// Parses DATE ("20270302", "2027-03-02") and DATE-TIME ("20270302T140000",
// "...Z", "2027-03-02T14:00:00Z", with or without seconds). A non-empty
// `tzid` turns a non-UTC date-time into Kind::Zoned.
DateTime ParseDateTime(std::string_view value, std::string_view tzid = {});

struct Duration {
    bool valid = false;
    bool negative = false;
    int64_t seconds = 0;                 // absolute value
};

// RFC 5545 duration ("P1W", "-PT15M", "P1DT2H30M"); vCalendar 1.0 also
// writes "PT15M". Years and months (ISO 8601) are rejected.
Duration ParseDuration(std::string_view value);

// UTC offset "+0100", "-05:30", "+01" -> seconds; false if malformed.
bool ParseUtcOffset(std::string_view value, int& seconds);

// --- Time zones ---------------------------------------------------------------

struct Observance {
    bool daylight = false;
    CivilTime start;                     // local time, in the offsetFrom zone
    int offsetFrom = 0, offsetTo = 0;    // seconds east of UTC
    std::string rrule;
    std::vector<CivilTime> rdates;
    std::string name;                    // TZNAME
};

struct TimeZoneDef {
    std::string tzid;
    std::vector<Observance> observances;
    // UTC offset in effect at a local wall-clock time. False if the
    // definition has no usable observance.
    bool OffsetAtLocal(const CivilTime& local, int& offset, std::string* name = nullptr) const;
};

// --- Environment (platform hooks) ---------------------------------------------

struct Environment {
    // Converts a wall-clock time in a zone the file does not define
    // (an IANA id like "Europe/Prague" or a Windows name like
    // "Central Europe Standard Time") to UTC seconds.
    std::function<bool(const std::string& tzid, const CivilTime& local, int64_t& utc)> resolveZone;
    // Converts UTC seconds to the viewer's local wall-clock time.
    std::function<bool(int64_t utc, CivilTime& local)> toViewerLocal;
    // Formats a date ("Tuesday, 2 March 2027") and a time ("14:00").
    std::function<std::string(int y, int m, int d)> formatDate;
    std::function<std::string(int h, int m, int s)> formatTime;
    // ISO 8601 style throughout: a space between date and time instead of
    // ", ", UTC offsets on times outside the reader's zone, and dates
    // without a year as "--03-16" (set by IsoDates()).
    bool iso = false;
    // Current time in UTC seconds (for "in 3 days" style hints); 0 = unknown.
    int64_t nowUtc = 0;
};

// An Environment without any platform knowledge: English formatting, no
// zone database, viewer time = UTC is *not* assumed (toViewerLocal empty).
Environment PortableEnvironment();

// ISO 8601 dates and times, "Tue 2027-03-16" and "14:00", read the same
// in every language; the weekday is English, like the rest of the page.
// Seconds are shown only when they are not zero: events are not planned
// to the second, but time stamps (DTSTAMP, LAST-MODIFIED) keep theirs.
// IsoDates() switches an Environment to them, and the view then adds the
// UTC offset ("+01:00 Europe/Prague") to times shown in a zone other than
// the reader's.
std::string IsoFormatDate(int y, int m, int d);
std::string IsoOffset(int64_t seconds);   // "+01:00", "-05:30"
void IsoDates(Environment& env);

std::string DefaultFormatDate(int y, int m, int d);
std::string DefaultFormatTime(int h, int m, int s);

// Strips legacy prefixes such as "/mozilla.org/20050126_1/Europe/Prague"
// or "/softwarestudio.org/Tzfile/Europe/Prague" from a TZID.
std::string NormalizeTzid(std::string_view tzid);

// --- Recurrence -----------------------------------------------------------------

// A human-readable English description of an RFC 5545 RRULE value, such as
// "Every 2 weeks on Monday and Wednesday, 10 times". Parts it does not
// understand are appended verbatim, so nothing is silently lost.
std::string DescribeRRule(std::string_view rrule, const Environment& env);

// Converts a vCalendar 1.0 rule ("W1 MO WE #10", "MP1 1+ FR 20271231T000000Z")
// to the RFC 5545 form; returns "" if it cannot.
std::string VCal10RuleToRRule(std::string_view rule);

// Expands an RFC 5545 RRULE (FREQ=DAILY, WEEKLY, MONTHLY or YEARLY with any
// BYxxx parts, INTERVAL, COUNT, UNTIL, BYSETPOS, WKST) from `start`, a
// wall-clock time in the event's own zone (or a date when dateOnly). The
// result is in order and begins with `start`, which RFC 5545 counts as the
// first occurrence. At most `limit` occurrences are produced, and the work
// is bounded however the rule is written: `complete` is false when the
// rule goes on (or the bound was reached) after the last one returned.
//
// `afterUntil(candidate, until)` decides whether a candidate lies after
// UNTIL; the caller knows the zones. Without it, wall-clock times are
// compared (a date UNTIL includes its whole day).
//
// Each call checks at most 50,000 days; `budget`, when given, is a
// further allowance shared between calls (one document) and is reduced
// by what this call used.
struct Expansion {
    bool supported = false;        // false: FREQ missing, sub-daily or malformed
    bool complete = false;
    std::vector<CivilTime> times;
};
Expansion ExpandRRule(std::string_view rrule, const CivilTime& start, bool dateOnly, size_t limit,
                      const std::function<bool(const CivilTime&, const DateTime&)>& afterUntil = nullptr,
                      long* budget = nullptr);

const char* WeekdayName(int wd);         // 0 = Sunday
const char* MonthName(int m);            // 1..12

}  // namespace calcard

#endif  // TCCV_CORE_DATETIME_H
