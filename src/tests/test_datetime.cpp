// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include <cstdio>

#include "check.h"
#include "datetime.h"

using namespace calcard;

TEST(CivilCalendar)
{
    CHECK_EQ(DaysFromCivil(1970, 1, 1), int64_t(0));
    CHECK_EQ(DaysFromCivil(2000, 3, 1), int64_t(11017));
    int y, m, d;
    CivilFromDays(-1, y, m, d);
    CHECK(y == 1969 && m == 12 && d == 31);
    CHECK_EQ(Weekday(1970, 1, 1), 4);   // Thursday
    CHECK_EQ(Weekday(1969, 12, 27), 6); // Saturday
    CHECK_EQ(Weekday(2027, 3, 16), 2);  // Tuesday
    CHECK_EQ(DaysInMonth(2028, 2), 29);
    CHECK_EQ(DaysInMonth(2100, 2), 28);
    const CivilTime t{2027, 3, 16, 13, 5, 9};
    const CivilTime back = FromEpoch(ToEpoch(t));
    CHECK(back.year == 2027 && back.month == 3 && back.day == 16 && back.hour == 13 && back.minute == 5 && back.second == 9);
}

TEST(DateTimeParsing)
{
    DateTime d = ParseDateTime("20270316");
    CHECK(d.kind == DateTime::Kind::Date);
    d = ParseDateTime("20270316T140000Z");
    CHECK(d.kind == DateTime::Kind::Utc && d.t.hour == 14);
    d = ParseDateTime("20270316T1400", "Europe/Prague");
    CHECK(d.kind == DateTime::Kind::Zoned && d.tzid == "Europe/Prague" && d.t.minute == 0);
    d = ParseDateTime("2027-03-16T14:00:00");
    CHECK(d.kind == DateTime::Kind::Floating);
    d = ParseDateTime("20270316T140000+0100");
    CHECK(d.kind == DateTime::Kind::Utc && d.t.hour == 13);
    d = ParseDateTime("20271231T240000Z");
    CHECK(d.IsValid() && d.t.year == 2028 && d.t.month == 1 && d.t.day == 1 && d.t.hour == 0);
    d = ParseDateTime("20270316T140000.123Z");
    CHECK(d.kind == DateTime::Kind::Utc);
    CHECK(!ParseDateTime("20270230").IsValid());
    CHECK(!ParseDateTime("20271316T000000").IsValid());
    CHECK(!ParseDateTime("2027031").IsValid());
    CHECK(!ParseDateTime("20270316T14000X").IsValid());
    CHECK(!ParseDateTime("").IsValid());
}

TEST(Durations)
{
    Duration d = ParseDuration("-PT15M");
    CHECK(d.valid && d.negative && d.seconds == 900);
    d = ParseDuration("P1W");
    CHECK(d.valid && d.seconds == 604800);
    d = ParseDuration("P1DT2H30M5S");
    CHECK(d.valid && d.seconds == 86400 + 9000 + 5);
    CHECK(!ParseDuration("P1Y").valid);
    CHECK(!ParseDuration("PT").valid);
    CHECK(!ParseDuration("1H").valid);
    CHECK(!ParseDuration("P5").valid);
}

TEST(UtcOffsets)
{
    int s = 0;
    CHECK(ParseUtcOffset("+0100", s) && s == 3600);
    CHECK(ParseUtcOffset("-05:30", s) && s == -19800);
    CHECK(ParseUtcOffset("+01", s) && s == 3600);
    CHECK(ParseUtcOffset("+023015", s) && s == 9015);
    CHECK(!ParseUtcOffset("0100", s));
    CHECK(!ParseUtcOffset("+2500", s));
}

TEST(TzidNormalization)
{
    CHECK_EQ(NormalizeTzid("/mozilla.org/20050126_1/Europe/Prague"), std::string("Europe/Prague"));
    CHECK_EQ(NormalizeTzid("/softwarestudio.org/Tzfile/America/New_York"), std::string("America/New_York"));
    CHECK_EQ(NormalizeTzid("\"Central Europe Standard Time\""), std::string("Central Europe Standard Time"));
}

namespace {
TimeZoneDef Prague()
{
    TimeZoneDef z;
    z.tzid = "Europe/Prague";
    Observance dst;
    dst.daylight = true;
    dst.start = {1981, 3, 29, 2, 0, 0};
    dst.offsetFrom = 3600;
    dst.offsetTo = 7200;
    dst.rrule = "FREQ=YEARLY;BYMONTH=3;BYDAY=-1SU";
    dst.name = "CEST";
    Observance std;
    std.start = {1996, 10, 27, 3, 0, 0};
    std.offsetFrom = 7200;
    std.offsetTo = 3600;
    std.rrule = "FREQ=YEARLY;BYMONTH=10;BYDAY=-1SU";
    std.name = "CET";
    z.observances = {dst, std};
    return z;
}
}  // namespace

TEST(VTimezoneEvaluation)
{
    const TimeZoneDef z = Prague();
    int off = 0;
    std::string name;
    CHECK(z.OffsetAtLocal({2027, 1, 15, 12, 0, 0}, off, &name) && off == 3600 && name == "CET");
    CHECK(z.OffsetAtLocal({2027, 7, 1, 12, 0, 0}, off, &name) && off == 7200 && name == "CEST");
    // 2027: DST starts on Sunday 28 March, ends on Sunday 31 October.
    CHECK(z.OffsetAtLocal({2027, 3, 28, 1, 59, 0}, off) && off == 3600);
    CHECK(z.OffsetAtLocal({2027, 3, 28, 3, 0, 0}, off) && off == 7200);
    CHECK(z.OffsetAtLocal({2027, 10, 31, 2, 30, 0}, off) && off == 7200);
    CHECK(z.OffsetAtLocal({2027, 10, 31, 3, 0, 0}, off) && off == 3600);
    // Before every onset: the standard offset.
    CHECK(z.OffsetAtLocal({1970, 6, 1, 0, 0, 0}, off) && off == 3600);
}

TEST(VTimezoneRuleVariants)
{
    // Old US rule written with BYMONTHDAY + BYDAY, and an UNTIL that ended it.
    TimeZoneDef z;
    Observance dst;
    dst.daylight = true;
    dst.start = {1987, 4, 5, 2, 0, 0};
    dst.offsetFrom = -18000;
    dst.offsetTo = -14400;
    dst.rrule = "FREQ=YEARLY;BYMONTH=4;BYMONTHDAY=1,2,3,4,5,6,7;BYDAY=SU;UNTIL=20060402T070000Z";
    Observance dst2 = dst;
    dst2.start = {2007, 3, 11, 2, 0, 0};
    dst2.rrule = "FREQ=YEARLY;BYMONTH=3;BYDAY=2SU";
    Observance st;
    st.start = {2007, 11, 4, 2, 0, 0};
    st.offsetFrom = -14400;
    st.offsetTo = -18000;
    st.rrule = "FREQ=YEARLY;BYMONTH=11;BYDAY=1SU";
    z.observances = {dst, dst2, st};
    int off = 0;
    CHECK(z.OffsetAtLocal({2027, 3, 20, 12, 0, 0}, off) && off == -14400);
    CHECK(z.OffsetAtLocal({2027, 3, 1, 12, 0, 0}, off) && off == -18000);
    CHECK(z.OffsetAtLocal({2005, 4, 10, 12, 0, 0}, off) && off == -14400);
    // Observance with RDATEs instead of a rule.
    TimeZoneDef r;
    Observance o;
    o.start = {2020, 1, 1, 0, 0, 0};
    o.offsetFrom = 0;
    o.offsetTo = 3600;
    o.rdates = {{2027, 5, 1, 0, 0, 0}};
    Observance o2 = o;
    o2.offsetTo = 0;
    o2.offsetFrom = 3600;
    o2.start = {2020, 1, 1, 0, 0, 0};
    o2.rdates = {{2027, 6, 1, 0, 0, 0}};
    r.observances = {o, o2};
    CHECK(r.OffsetAtLocal({2027, 5, 15, 0, 0, 0}, off) && off == 3600);
    CHECK(r.OffsetAtLocal({2027, 6, 15, 0, 0, 0}, off) && off == 0);
}

TEST(RecurrenceDescriptions)
{
    const Environment env = PortableEnvironment();
    CHECK_EQ(DescribeRRule("FREQ=WEEKLY;BYDAY=MO,WE,FR", env), std::string("Weekly on Monday, Wednesday and Friday"));
    CHECK_EQ(DescribeRRule("FREQ=DAILY;BYDAY=MO,TU,WE,TH,FR", env), std::string("Every weekday"));
    CHECK_EQ(DescribeRRule("FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR", env), std::string("Weekly on weekdays"));
    CHECK_EQ(DescribeRRule("FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1", env), std::string("Monthly on the last weekday"));
    CHECK_EQ(DescribeRRule("FREQ=MONTHLY;BYDAY=2TU;COUNT=10", env), std::string("Monthly on the second Tuesday, 10 times"));
    CHECK_EQ(DescribeRRule("FREQ=MONTHLY;BYMONTHDAY=1,15,-1", env), std::string("Monthly on the 1st, the 15th and the last day"));
    CHECK_EQ(DescribeRRule("FREQ=YEARLY;BYMONTH=7;BYMONTHDAY=4", env), std::string("Yearly on 4 July"));
    CHECK_EQ(DescribeRRule("FREQ=YEARLY;BYMONTH=11;BYDAY=4TH", env), std::string("Yearly on the fourth Thursday of November"));
    CHECK_EQ(DescribeRRule("FREQ=WEEKLY;INTERVAL=2;BYDAY=TH;UNTIL=20271231", env),
             std::string("Every 2 weeks on Thursday, until Fri, 31 Dec 2027"));
    CHECK_EQ(DescribeRRule("FREQ=DAILY;COUNT=1", env), std::string("Daily, once"));
    CHECK_EQ(DescribeRRule("FREQ=MONTHLY;BYDAY=-2FR", env), std::string("Monthly on the 2nd-to-last Friday"));
    CHECK_EQ(DescribeRRule("FREQ=YEARLY;BYYEARDAY=1,-1", env), std::string("Yearly on the 1st and the last day of the year"));
    CHECK_EQ(DescribeRRule("FREQ=DAILY;BYHOUR=9,17;BYMINUTE=30", env), std::string("Daily at 09:30 and 17:30"));
    CHECK_EQ(DescribeRRule("FREQ=MONTHLY;RSCALE=HEBREW;SKIP=FORWARD", env),
             std::string("Monthly [RSCALE=HEBREW; SKIP=FORWARD]"));
    CHECK_CONTAINS(DescribeRRule("FREQ=FORTNIGHTLY", env), "FORTNIGHTLY");
}

TEST(VCalendar10Rules)
{
    CHECK_EQ(VCal10RuleToRRule("W1 TU TH #10"), std::string("FREQ=WEEKLY;BYDAY=TU,TH;COUNT=10"));
    CHECK_EQ(VCal10RuleToRRule("MP1 1+ FR #0"), std::string("FREQ=MONTHLY;BYDAY=1FR"));
    CHECK_EQ(VCal10RuleToRRule("MP2 1+ 1- MO"), std::string("FREQ=MONTHLY;INTERVAL=2;BYDAY=1MO,-1MO;COUNT=2"));
    CHECK_EQ(VCal10RuleToRRule("MD1 1 LD 20271231T000000"), std::string("FREQ=MONTHLY;BYMONTHDAY=1,-1;UNTIL=20271231T000000"));
    CHECK_EQ(VCal10RuleToRRule("YM6 6 12 #4"), std::string("FREQ=YEARLY;INTERVAL=6;BYMONTH=6,12;COUNT=4"));
    CHECK_EQ(VCal10RuleToRRule("YD1 1 182"), std::string("FREQ=YEARLY;BYYEARDAY=1,182;COUNT=2"));
    CHECK_EQ(VCal10RuleToRRule("D1 0800 1200 #5"), std::string("FREQ=DAILY;BYHOUR=8,12;COUNT=5"));
    CHECK_EQ(VCal10RuleToRRule("W1 MO$ #0"), std::string("FREQ=WEEKLY;BYDAY=MO"));
    CHECK_EQ(VCal10RuleToRRule("Q1"), std::string(""));
    CHECK_EQ(VCal10RuleToRRule("W1 XX"), std::string(""));
}

namespace {
// "YYYY-MM-DD" (or "YYYY-MM-DD HH:MM") of each expanded occurrence.
std::string Expand(const char* rule, const char* start, size_t limit = 50, bool* complete = nullptr)
{
    const DateTime s = ParseDateTime(start);
    const Expansion e = ExpandRRule(rule, s.t, s.IsDate(), limit);
    if (complete) *complete = e.complete;
    if (!e.supported) return "unsupported";
    std::string out;
    char buf[32];
    for (const auto& t : e.times) {
        if (s.IsDate() || (t.hour == s.t.hour && t.minute == s.t.minute))
            std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", t.year, t.month, t.day);
        else
            std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", t.year, t.month, t.day, t.hour, t.minute);
        out += (out.empty() ? "" : " ") + std::string(buf);
    }
    return out;
}
}  // namespace

// The examples of RFC 5545, section 3.8.5.3.
TEST(ExpandRfc5545Examples)
{
    bool complete = false;
    CHECK_EQ(Expand("FREQ=DAILY;COUNT=10", "19970902T090000", 50, &complete),
             std::string("1997-09-02 1997-09-03 1997-09-04 1997-09-05 1997-09-06 1997-09-07 1997-09-08 1997-09-09 1997-09-10 1997-09-11"));
    CHECK(complete);
    CHECK_EQ(Expand("FREQ=DAILY;INTERVAL=2", "19970902T090000", 5, &complete),
             std::string("1997-09-02 1997-09-04 1997-09-06 1997-09-08 1997-09-10"));
    CHECK(!complete);
    CHECK_EQ(Expand("FREQ=WEEKLY;UNTIL=19971007T000000Z;WKST=SU;BYDAY=TU,TH", "19970902T090000", 50, &complete),
             std::string("1997-09-02 1997-09-04 1997-09-09 1997-09-11 1997-09-16 1997-09-18 1997-09-23 1997-09-25 1997-09-30 1997-10-02"));
    CHECK(complete);
    CHECK_EQ(Expand("FREQ=MONTHLY;COUNT=10;BYDAY=1FR", "19970905T090000"),
             std::string("1997-09-05 1997-10-03 1997-11-07 1997-12-05 1998-01-02 1998-02-06 1998-03-06 1998-04-03 1998-05-01 1998-06-05"));
    CHECK_EQ(Expand("FREQ=MONTHLY;BYMONTHDAY=-3", "19970928T090000", 4),
             std::string("1997-09-28 1997-10-29 1997-11-28 1997-12-29"));
    CHECK_EQ(Expand("FREQ=MONTHLY;COUNT=6;BYDAY=-2MO", "19970922T090000"),
             std::string("1997-09-22 1997-10-20 1997-11-17 1997-12-22 1998-01-19 1998-02-16"));
    CHECK_EQ(Expand("FREQ=YEARLY;COUNT=10;BYMONTH=6,7", "19970610T090000"),
             std::string("1997-06-10 1997-07-10 1998-06-10 1998-07-10 1999-06-10 1999-07-10 2000-06-10 2000-07-10 2001-06-10 2001-07-10"));
    CHECK_EQ(Expand("FREQ=YEARLY;BYDAY=20MO", "19970519T090000", 3), std::string("1997-05-19 1998-05-18 1999-05-17"));
    CHECK_EQ(Expand("FREQ=YEARLY;BYWEEKNO=20;BYDAY=MO", "19970512T090000", 3), std::string("1997-05-12 1998-05-11 1999-05-17"));
    CHECK_EQ(Expand("FREQ=YEARLY;BYMONTH=3;BYDAY=TH", "19970313T090000", 4), std::string("1997-03-13 1997-03-20 1997-03-27 1998-03-05"));
    CHECK_EQ(Expand("FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1", "19970930T090000", 7),
             std::string("1997-09-30 1997-10-31 1997-11-28 1997-12-31 1998-01-30 1998-02-27 1998-03-31"));
    CHECK_EQ(Expand("FREQ=MONTHLY;BYDAY=FR;BYMONTHDAY=13", "19970902T090000", 6),
             std::string("1997-09-02 1998-02-13 1998-03-13 1998-11-13 1999-08-13 2000-10-13"));
    CHECK_EQ(Expand("FREQ=MONTHLY;BYDAY=SA;BYMONTHDAY=7,8,9,10,11,12,13", "19970913T090000", 4),
             std::string("1997-09-13 1997-10-11 1997-11-08 1997-12-13"));
    CHECK_EQ(Expand("FREQ=YEARLY;INTERVAL=4;BYMONTH=11;BYDAY=TU;BYMONTHDAY=2,3,4,5,6,7,8", "19961105T090000", 3),
             std::string("1996-11-05 2000-11-07 2004-11-02"));
    CHECK_EQ(Expand("FREQ=MONTHLY;COUNT=3;BYDAY=TU,WE,TH;BYSETPOS=3", "19970904T090000"),
             std::string("1997-09-04 1997-10-07 1997-11-06"));
    // WKST changes which days fall into the same week.
    CHECK_EQ(Expand("FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=MO", "19970805T090000"),
             std::string("1997-08-05 1997-08-10 1997-08-19 1997-08-24"));
    CHECK_EQ(Expand("FREQ=WEEKLY;INTERVAL=2;COUNT=4;BYDAY=TU,SU;WKST=SU", "19970805T090000"),
             std::string("1997-08-05 1997-08-17 1997-08-19 1997-08-31"));
    // Invalid dates are skipped, not moved: the 31st only in long months.
    CHECK_EQ(Expand("FREQ=MONTHLY;BYMONTHDAY=15,30;COUNT=5", "20070115T090000"),
             std::string("2007-01-15 2007-01-30 2007-02-15 2007-03-15 2007-03-30"));
}

TEST(ExpandEdgeCases)
{
    // Several times a day.
    CHECK_EQ(Expand("FREQ=DAILY;BYHOUR=9,13;COUNT=3", "20270104T090000"),
             std::string("2027-01-04 2027-01-04 13:00 2027-01-05"));
    // All-day events, and 29 February only in leap years.
    CHECK_EQ(Expand("FREQ=YEARLY", "20240229", 3), std::string("2024-02-29 2028-02-29 2032-02-29"));
    // UNTIL as a date includes that day.
    CHECK_EQ(Expand("FREQ=DAILY;UNTIL=20270106", "20270104T090000"), std::string("2027-01-04 2027-01-05 2027-01-06"));
    // DTSTART counts even when the rule would not produce it.
    CHECK_EQ(Expand("FREQ=WEEKLY;BYDAY=FR;COUNT=2", "20270104T090000"), std::string("2027-01-04 2027-01-08"));
    // A rule that never matches ends without hanging; sub-daily rules and
    // malformed ones are not expanded.
    bool complete = true;
    CHECK_EQ(Expand("FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=30", "20270101T090000", 50, &complete), std::string("2027-01-01"));
    CHECK(!complete);
    CHECK_EQ(Expand("FREQ=MONTHLY;BYMONTHDAY=31;BYMONTH=4", "20270101T090000", 50, &complete), std::string("2027-01-01"));
    CHECK_EQ(Expand("FREQ=HOURLY;COUNT=3", "20270101T090000"), std::string("unsupported"));
    CHECK_EQ(Expand("FREQ=DAILY;BYDAY=XX", "20270101T090000"), std::string("unsupported"));
    CHECK_EQ(Expand("FREQ=DAILY;FOO=1", "20270101T090000"), std::string("unsupported"));
    CHECK_EQ(Expand("FREQ=DAILY;BYHOUR=0,1,2,3,4,5,6,7,8,9,10;BYMINUTE=0,5,10,15,20,25,30,35,40,45", "20270101T090000"),
             std::string("unsupported"));
}

TEST(ExpandSharedBudget)
{
    // A shared allowance runs out across calls; what is left is not exceeded.
    const DateTime s = ParseDateTime("20270101T090000");
    long budget = 60000;
    const Expansion a = ExpandRRule("FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=30", s.t, false, 30, nullptr, &budget);
    CHECK(a.supported && !a.complete);
    CHECK_EQ(budget, 10000L);
    const Expansion b = ExpandRRule("FREQ=DAILY", s.t, false, 1000000, nullptr, &budget);
    CHECK(!b.complete);
    CHECK(b.times.size() <= 10001);
    CHECK_EQ(budget, 0L);
}

TEST(IsoDateFormat)
{
    CHECK_EQ(IsoFormatDate(2027, 3, 6), std::string("Sat 2027-03-06"));
    CHECK_EQ(IsoFormatDate(987, 12, 31), std::string("Mon 0987-12-31"));
    CHECK_EQ(IsoFormatTime(9, 5, 0), std::string("09:05:00"));
    CHECK_EQ(IsoOffset(3600), std::string("+01:00"));
    CHECK_EQ(IsoOffset(0), std::string("+00:00"));
    CHECK_EQ(IsoOffset(-(5 * 3600 + 30 * 60)), std::string("-05:30"));
    Environment env = PortableEnvironment();
    CHECK(!env.iso);
    IsoDates(env);
    CHECK(env.iso);
    CHECK_EQ(env.formatDate(2027, 1, 2), std::string("Sat 2027-01-02"));
    CHECK_EQ(env.formatTime(9, 5, 7), std::string("09:05:07"));
}
