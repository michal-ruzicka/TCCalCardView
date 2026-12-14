// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "check.h"
#include "document.h"

using namespace calcard;

namespace {
const char kZone[] =
    "BEGIN:VTIMEZONE\r\nTZID:Europe/Prague\r\n"
    "BEGIN:DAYLIGHT\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\nDTSTART:19810329T020000\r\n"
    "RRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=-1SU\r\nEND:DAYLIGHT\r\n"
    "BEGIN:STANDARD\r\nTZOFFSETFROM:+0200\r\nTZOFFSETTO:+0100\r\nDTSTART:19961027T030000\r\n"
    "RRULE:FREQ=YEARLY;BYMONTH=10;BYDAY=-1SU\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n";

Calendar Cal(const std::string& body, const char* version = "2.0")
{
    const Document d = ParseDocument(std::string("BEGIN:VCALENDAR\r\nVERSION:") + version + "\r\n" + body + "END:VCALENDAR\r\n");
    return d.calendars.empty() ? Calendar{} : d.calendars.front();
}

Environment Viewer(int offsetSeconds)
{
    Environment env = PortableEnvironment();
    env.toViewerLocal = [offsetSeconds](int64_t utc, CivilTime& local) {
        local = FromEpoch(utc + offsetSeconds);
        return true;
    };
    return env;
}
}  // namespace

TEST(EventBasics)
{
    const Calendar c = Cal(std::string("METHOD:REQUEST\r\n") + kZone +
        "BEGIN:VEVENT\r\nUID:1\r\nSUMMARY:Plan\\, review\r\nDTSTART;TZID=Europe/Prague:20270701T100000\r\n"
        "DTEND;TZID=Europe/Prague:20270701T113000\r\nORGANIZER;CN=Alice:mailto:a@example.com\r\n"
        "ATTENDEE;CN=Bob;ROLE=OPT-PARTICIPANT;PARTSTAT=TENTATIVE;RSVP=TRUE:MAILTO:b@example.com\r\n"
        "GEO:49.5;15.5\r\nCATEGORIES:A,B\r\nCATEGORIES:C\r\nPRIORITY:1\r\nSEQUENCE:2\r\nEND:VEVENT\r\n");
    CHECK_EQ(c.method, std::string("REQUEST"));
    CHECK_EQ(c.items.size(), size_t(1));
    const Item& e = c.items[0];
    CHECK_EQ(e.summary, std::string("Plan, review"));
    CHECK_EQ(e.organizer.email, std::string("a@example.com"));
    CHECK_EQ(e.attendees[0].email, std::string("b@example.com"));
    CHECK(e.attendees[0].rsvp);
    CHECK_EQ(e.attendees[0].role, std::string("OPT-PARTICIPANT"));
    CHECK_EQ(e.categories.size(), size_t(3));
    CHECK(e.hasGeo && e.latitude == 49.5);
    CHECK_EQ(e.sequence, 2);
    const ResolvedTime r = ResolveTime(e.start, c, Viewer(0));
    CHECK(r.hasUtc && r.hasViewer && r.viewer.hour == 8);  // CEST = UTC+2
}

TEST(ZonesFromTheEnvironment)
{
    const Calendar c = Cal("BEGIN:VEVENT\r\nDTSTART;TZID=America/New_York:20270614T100000\r\nEND:VEVENT\r\n");
    Environment env = Viewer(3600);
    ResolvedTime r = ResolveTime(c.items[0].start, c, env);
    CHECK(!r.hasUtc && r.zone == "America/New_York");
    env.resolveZone = [](const std::string& tzid, const CivilTime& t, int64_t& utc) {
        if (tzid != "America/New_York") return false;
        utc = ToEpoch(t) + 4 * 3600;
        return true;
    };
    r = ResolveTime(c.items[0].start, c, env);
    CHECK(r.hasUtc && r.viewer.hour == 15);
}

TEST(FloatingAndDates)
{
    const Calendar c = Cal("BEGIN:VEVENT\r\nDTSTART:20270611T063000\r\nEND:VEVENT\r\n"
                           "BEGIN:VEVENT\r\nDTSTART;VALUE=DATE:20270405\r\nEND:VEVENT\r\n");
    const ResolvedTime f = ResolveTime(c.items[0].start, c, Viewer(7200));
    CHECK(f.floating && !f.hasViewer && f.wall.hour == 6);
    CHECK(ResolveTime(c.items[1].start, c, Viewer(0)).dateOnly);
}

TEST(AlarmsAttachmentsAndConferences)
{
    const Calendar c = Cal(
        "BEGIN:VEVENT\r\nATTACH;FMTTYPE=text/plain;ENCODING=BASE64;VALUE=BINARY;X-FILENAME=a.txt:SGVsbG8=\r\n"
        "ATTACH:https://example.com/x.pdf\r\nCONFERENCE;VALUE=URI;FEATURE=AUDIO,VIDEO;LABEL=Join:https://m.example.com\r\n"
        "BEGIN:VALARM\r\nACTION:DISPLAY\r\nTRIGGER;RELATED=END:-PT5M\r\nEND:VALARM\r\n"
        "BEGIN:VALARM\r\nACTION:EMAIL\r\nTRIGGER;VALUE=DATE-TIME:20270101T000000Z\r\nATTENDEE:mailto:x@example.com\r\nEND:VALARM\r\n"
        "END:VEVENT\r\n");
    const Item& e = c.items[0];
    CHECK_EQ(e.attachments.size(), size_t(2));
    CHECK(e.attachments[0].embedded && e.attachments[0].inlineSize == 5 && e.attachments[0].filename == "a.txt");
    CHECK_EQ(e.attachments[1].uri, std::string("https://example.com/x.pdf"));
    CHECK_EQ(e.conferences[0].features.size(), size_t(2));
    CHECK_EQ(e.alarms.size(), size_t(2));
    CHECK(e.alarms[0].relativeToEnd && e.alarms[0].offset.negative && e.alarms[0].offset.seconds == 300);
    CHECK(e.alarms[1].absolute && e.alarms[1].recipients[0] == "x@example.com");
}

TEST(OutlookHtmlDescription)
{
    const Calendar c = Cal(
        "BEGIN:VEVENT\r\nDESCRIPTION:\\n\r\nX-ALT-DESC;FMTTYPE=text/html:<html><head><style>p{}</style></head>"
        "<body><p>Hi &amp; <b>welcome</b></p><ul><li>one</li><li>two</li></ul><script>x()</script>"
        "<!-- c --><p>&#x1F434;&nbsp;end</p></body></html>\r\nEND:VEVENT\r\n");
    CHECK_EQ(c.items[0].descriptionFromHtml, std::string("Hi & welcome\n\xE2\x80\xA2 one\n\xE2\x80\xA2 two\n🐴 end"));
}

TEST(VCalendar10)
{
    const Calendar c = Cal(
        "TZ:+01:00\r\nDAYLIGHT:TRUE;+02;20270328T020000;20271031T030000;CET;CEST\r\n"
        "BEGIN:VEVENT\r\nDTSTART:20270302T090000\r\nDTSTART:20270302T090000\r\nRRULE:W1 TU TH #10\r\n"
        "CATEGORIES:MEETING;BUSINESS\r\nTRANSP:0\r\nATTENDEE;ROLE=OWNER:Nina <n@example.com>\r\n"
        "ATTENDEE;STATUS=NEEDS ACTION;EXPECT=FYI:p@example.org\r\nDALARM:20270302T085000;;;Soon\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nDTSTART:20270702T090000\r\nEND:VEVENT\r\n",
        "1.0");
    CHECK(c.vcalendar10);
    const Item& e = c.items[0];
    CHECK_EQ(e.rrules[0], std::string("FREQ=WEEKLY;BYDAY=TU,TH;COUNT=10"));
    CHECK_EQ(e.categories.size(), size_t(2));
    CHECK_EQ(e.transparency, std::string("OPAQUE"));
    CHECK(e.hasOrganizer && e.organizer.name == "Nina" && e.organizer.email == "n@example.com");
    CHECK_EQ(e.attendees.size(), size_t(1));
    CHECK_EQ(e.attendees[0].partstat, std::string("NEEDS-ACTION"));
    CHECK_EQ(e.attendees[0].role, std::string("NON-PARTICIPANT"));
    CHECK_EQ(e.alarms[0].description, std::string("Soon"));
    // Winter: TZ applies (UTC+1); summer: the DAYLIGHT range (UTC+2).
    CHECK_EQ(ResolveTime(e.start, c, Viewer(0)).viewer.hour, 8);
    CHECK_EQ(ResolveTime(c.items[1].start, c, Viewer(0)).viewer.hour, 7);
}

TEST(FreeBusy)
{
    const Calendar c = Cal("BEGIN:VFREEBUSY\r\nFREEBUSY;FBTYPE=BUSY-TENTATIVE:20270317T100000Z/20270317T110000Z,"
                           "20270318T100000Z/PT1H\r\nEND:VFREEBUSY\r\n");
    const Item& fb = c.items[0];
    CHECK(fb.kind == Item::Kind::FreeBusy);
    CHECK_EQ(fb.freeBusy.size(), size_t(2));
    CHECK(fb.freeBusy[1].duration.valid && fb.freeBusy[1].duration.seconds == 3600);
    CHECK_EQ(fb.freeBusy[0].type, std::string("BUSY-TENTATIVE"));
}

TEST(LooseComponentsAndUnknownOnes)
{
    const Document d = ParseDocument("BEGIN:VEVENT\r\nSUMMARY:alone\r\nEND:VEVENT\r\n"
                                     "BEGIN:VCALENDAR\r\nBEGIN:VAVAILABILITY\r\nEND:VAVAILABILITY\r\nEND:VCALENDAR\r\n");
    CHECK_EQ(d.calendars.size(), size_t(2));
    CHECK_EQ(d.calendars[1].items[0].summary, std::string("alone"));
    CHECK_EQ(d.warnings.size(), size_t(2));
}
