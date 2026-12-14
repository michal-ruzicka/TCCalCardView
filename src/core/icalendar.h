// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// iCalendar (RFC 5545, with the RFC 5546 iTIP methods and the RFC 7986
// extensions) and vCalendar 1.0 calendars: events, to-dos, journal entries
// and free/busy information.

#ifndef TCCV_CORE_ICALENDAR_H
#define TCCV_CORE_ICALENDAR_H

#include <string>
#include <vector>

#include "contentline.h"
#include "datetime.h"

namespace calcard {

struct CalAddress {
    std::string name;          // CN
    std::string email;         // from a mailto: value
    std::string uri;           // the raw value when it is not mailto:
    std::string role;          // CHAIR, REQ-PARTICIPANT, OPT-PARTICIPANT, NON-PARTICIPANT
    std::string partstat;      // NEEDS-ACTION, ACCEPTED, DECLINED, TENTATIVE, DELEGATED, ...
    std::string cutype;        // INDIVIDUAL, GROUP, RESOURCE, ROOM, UNKNOWN
    bool rsvp = false;
    std::string delegatedTo, delegatedFrom, sentBy, member, dir, language;
    std::string comment;       // X-RESPONSE-COMMENT and similar
    std::string Display() const;  // "Name <mail>" / mail / uri
};

struct Alarm {
    std::string action;        // DISPLAY, AUDIO, EMAIL, PROCEDURE (1.0: AALARM -> AUDIO ...)
    bool relativeToEnd = false;
    bool absolute = false;
    Duration offset;           // relative trigger
    DateTime at;               // absolute trigger
    int repeat = 0;
    Duration repeatInterval;
    std::string description, summary;
    std::vector<std::string> recipients;
};

struct Attachment {
    std::string uri;           // external link
    std::string filename;      // FILENAME / X-FILENAME / X-LABEL / LABEL
    std::string mime;          // FMTTYPE
    size_t inlineSize = 0;     // decoded size of embedded data
    bool embedded = false;
};

struct Conference {
    std::string uri, label;
    std::vector<std::string> features;
};

struct FreeBusyPeriod {
    std::string type;          // FREE, BUSY, BUSY-UNAVAILABLE, BUSY-TENTATIVE
    DateTime start, end;
    Duration duration;
};

struct Item {
    enum class Kind { Event, Todo, Journal, FreeBusy };
    Kind kind = Kind::Event;
    std::string uid, summary, description, descriptionFromHtml, location, status, classification, transparency;
    std::string url, color, recurrenceRange;
    std::vector<std::string> comments, categories, resources, contacts, images, requestStatus;
    int priority = 0;          // 0 = undefined, 1 highest .. 9 lowest
    int sequence = -1;         // -1 = not present
    int percentComplete = -1;  // -1 = not present
    bool hasGeo = false;
    double latitude = 0, longitude = 0;
    DateTime start, end, due, completed, recurrenceId, created, lastModified, stamp;
    Duration duration;
    std::vector<std::string> rrules, exrules;      // RFC 5545 form (vCalendar 1.0 converted)
    std::vector<std::string> rawRules;             // as written, for the details view
    std::vector<DateTime> rdates, exdates;
    std::vector<FreeBusyPeriod> freeBusy;
    bool hasOrganizer = false;
    CalAddress organizer;
    std::vector<CalAddress> attendees;
    std::vector<Alarm> alarms;
    std::vector<Attachment> attachments;
    std::vector<Conference> conferences;
    std::vector<std::pair<std::string, std::string>> related;  // RELTYPE, UID
    std::vector<std::pair<std::string, std::string>> other;    // unknown / X- properties
};

struct Calendar {
    bool vcalendar10 = false;  // VERSION:1.0
    std::string version, prodid, method, calscale;
    std::string name, description, color, defaultTimeZone, refreshInterval, sourceUrl;
    std::vector<TimeZoneDef> timeZones;
    bool hasLegacyOffset = false;                  // vCalendar 1.0 TZ:
    int legacyOffset = 0;
    struct LegacyDaylight { CivilTime from, to; int offset = 0; };
    std::vector<LegacyDaylight> legacyDaylight;    // vCalendar 1.0 DAYLIGHT:
    std::vector<Item> items;
    std::vector<std::pair<std::string, std::string>> other;

    const TimeZoneDef* FindZone(const std::string& tzid) const;
};

std::vector<Calendar> CalendarsFromComponents(const std::vector<Component>& roots, std::vector<std::string>& warnings);

// A date-time resolved for display.
struct ResolvedTime {
    bool valid = false;
    bool dateOnly = false;
    bool floating = false;         // no zone: same wall time everywhere
    bool hasUtc = false;
    int64_t utc = 0;
    CivilTime wall;                // as written in the file (its own zone)
    std::string zone;              // zone label as written ("Europe/Prague", "UTC", "")
    bool hasViewer = false;
    CivilTime viewer;              // the viewer's local wall time
};

ResolvedTime ResolveTime(const DateTime& dt, const Calendar& cal, const Environment& env);

// The dates of a recurring item: its RRULEs expanded, its RDATEs added and
// its EXDATEs and EXRULEs taken away, in order. Counting stops at 1000
// occurrences; `total` is set only when the series ends before that.
struct Occurrences {
    bool available = false;        // false: not recurring, or a rule that is not expanded
    bool complete = false;         // the list below is the whole series
    size_t total = 0;              // number of occurrences, when complete
    struct Entry {
        DateTime start;
        bool added = false;        // from RDATE
    };
    std::vector<Entry> list;       // the first `show` occurrences
};
// `budget` is shared by all series of one document (see ExpandRRule).
Occurrences ExpandOccurrences(const Item& item, const Calendar& cal, const Environment& env, size_t show,
                              long* budget = nullptr);

// A value to compare occurrences by: UTC seconds when the time can be
// resolved, the wall-clock time otherwise.
int64_t OccurrenceKey(const DateTime& dt, const Calendar& cal, const Environment& env);

// Plain text from an HTML fragment (Outlook's X-ALT-DESC): drops tags,
// <style>/<script>/<head> content and comments, turns block ends and <br>
// into line breaks and decodes the common entities.
std::string HtmlToText(std::string_view html);

}  // namespace calcard

#endif  // TCCV_CORE_ICALENDAR_H
