// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "icalendar.h"

#include <algorithm>
#include <cstdlib>

namespace calcard {

std::string CalAddress::Display() const
{
    const std::string addr = !email.empty() ? email : uri;
    if (!name.empty() && !addr.empty() && name != addr) return name + " <" + addr + ">";
    return !name.empty() ? name : addr;
}

const TimeZoneDef* Calendar::FindZone(const std::string& tzid) const
{
    for (const auto& z : timeZones)
        if (z.tzid == tzid) return &z;
    const std::string n = NormalizeTzid(tzid);
    for (const auto& z : timeZones)
        if (NormalizeTzid(z.tzid) == n) return &z;
    return nullptr;
}

namespace {

int ToInt(const std::string& s, int fallback)
{
    const std::string t = Trim(s);
    if (t.empty() || t.size() > 9) return fallback;
    char* end = nullptr;
    const long v = std::strtol(t.c_str(), &end, 10);
    return (end && *end == '\0') ? static_cast<int>(v) : fallback;
}

DateTime DateOf(const Property& p)
{
    DateTime dt = ParseDateTime(TextValue(p.value), p.ParamValue("TZID"));
    if (dt.IsValid() && EqualsIgnoreCase(p.ParamValue("VALUE"), "DATE") && !dt.IsDate()) {
        dt.kind = DateTime::Kind::Date;
        dt.t.hour = dt.t.minute = dt.t.second = 0;
        dt.tzid.clear();
    }
    return dt;
}

std::string StripMailto(const std::string& v)
{
    return StartsWithIgnoreCase(v, "mailto:") ? v.substr(7) : v;
}

CalAddress AddressFrom(const Property& p, bool vcal10)
{
    CalAddress a;
    std::string v = Trim(TextValue(p.value));
    a.name = Trim(p.ParamValue("CN"));
    if (vcal10) {
        // "Jane Example <jane@example.com>" or a bare address.
        const size_t lt = v.find('<'), gt = v.rfind('>');
        if (lt != std::string::npos && gt != std::string::npos && gt > lt) {
            if (a.name.empty()) {
                a.name = Trim(v.substr(0, lt));
                if (a.name.size() >= 2 && a.name.front() == '"' && a.name.back() == '"') a.name = a.name.substr(1, a.name.size() - 2);
            }
            v = v.substr(lt + 1, gt - lt - 1);
        }
    }
    if (StartsWithIgnoreCase(v, "mailto:") || (vcal10 && v.find('@') != std::string::npos && v.find(':') == std::string::npos))
        a.email = StripMailto(v);
    else
        a.uri = v;
    a.role = ToUpperAscii(p.ParamValue("ROLE"));
    a.partstat = ToUpperAscii(p.ParamValue("PARTSTAT"));
    a.cutype = ToUpperAscii(p.ParamValue("CUTYPE"));
    a.rsvp = EqualsIgnoreCase(p.ParamValue("RSVP"), "TRUE") || EqualsIgnoreCase(p.ParamValue("RSVP"), "YES");
    auto addrList = [&](const char* name) {
        std::string s;
        if (const Param* prm = p.FindParam(name))
            for (const auto& v2 : prm->values) s += (s.empty() ? "" : ", ") + StripMailto(v2);
        return s;
    };
    a.delegatedTo = addrList("DELEGATED-TO");
    a.delegatedFrom = addrList("DELEGATED-FROM");
    a.member = addrList("MEMBER");
    a.sentBy = StripMailto(p.ParamValue("SENT-BY"));
    a.dir = p.ParamValue("DIR");
    a.language = p.ParamValue("LANGUAGE");
    a.comment = p.ParamValue("X-RESPONSE-COMMENT");
    if (vcal10) {
        // vCalendar 1.0: ROLE=ATTENDEE/OWNER/ORGANIZER/DELEGATE, STATUS=..., EXPECT=FYI/REQUIRE/REQUEST
        const std::string role = a.role;
        if (role == "OWNER" || role == "ORGANIZER") a.role = "CHAIR";
        else if (role == "ATTENDEE" || role.empty()) {
            const std::string expect = ToUpperAscii(p.ParamValue("EXPECT"));
            a.role = expect == "FYI" ? "NON-PARTICIPANT" : expect == "REQUEST" ? "OPT-PARTICIPANT" : "REQ-PARTICIPANT";
        }
        std::string st = ToUpperAscii(p.ParamValue("STATUS"));
        if (st == "NEEDS ACTION" || st == "SENT") st = "NEEDS-ACTION";
        else if (st == "CONFIRMED") st = "ACCEPTED";
        if (a.partstat.empty()) a.partstat = st;
    }
    return a;
}

// vCalendar 1.0 alarms: "runTime;snoozeTime;repeatCount;content[;note]"
Alarm LegacyAlarm(const Property& p)
{
    Alarm a;
    a.action = p.name == "AALARM" ? "AUDIO" : p.name == "DALARM" ? "DISPLAY" : p.name == "MALARM" ? "EMAIL" : "PROCEDURE";
    auto parts = SplitEscaped(p.value, ';');
    parts.resize(5);
    a.at = ParseDateTime(TextValue(parts[0]));
    a.absolute = a.at.IsValid();
    a.repeatInterval = ParseDuration(TextValue(parts[1]));
    a.repeat = ToInt(TextValue(parts[2]), 0);
    if (a.action == "EMAIL") {
        a.recipients.push_back(Trim(TextValue(parts[3])));
        a.description = Trim(TextValue(parts[4]));
    } else {
        a.description = Trim(TextValue(parts[3]));
    }
    return a;
}

Alarm AlarmFrom(const Component& c)
{
    Alarm a;
    a.action = ToUpperAscii(Trim(c.Value("ACTION")));
    if (const Property* t = c.Get("TRIGGER")) {
        if (EqualsIgnoreCase(t->ParamValue("VALUE"), "DATE-TIME")) {
            a.at = ParseDateTime(TextValue(t->value));
            a.absolute = a.at.IsValid();
        } else {
            a.offset = ParseDuration(TextValue(t->value));
            if (!a.offset.valid) {  // some writers omit VALUE=DATE-TIME
                a.at = ParseDateTime(TextValue(t->value));
                a.absolute = a.at.IsValid();
            }
            a.relativeToEnd = EqualsIgnoreCase(t->ParamValue("RELATED"), "END");
        }
    }
    a.repeat = ToInt(c.Value("REPEAT"), 0);
    a.repeatInterval = ParseDuration(c.Value("DURATION"));
    a.description = Trim(TextValue(c.Value("DESCRIPTION")));
    a.summary = Trim(TextValue(c.Value("SUMMARY")));
    for (const Property* at : c.GetAll("ATTENDEE")) a.recipients.push_back(StripMailto(Trim(TextValue(at->value))));
    return a;
}

void ParseDateList(const Property& p, std::vector<DateTime>& out)
{
    const std::string tzid = p.ParamValue("TZID");
    const bool dateOnly = EqualsIgnoreCase(p.ParamValue("VALUE"), "DATE");
    for (const auto& part : SplitEscaped(p.value, ',')) {
        std::string v = Trim(TextValue(part));
        const size_t slash = v.find('/');  // VALUE=PERIOD: keep the start
        if (slash != std::string::npos) v = v.substr(0, slash);
        DateTime dt = ParseDateTime(v, tzid);
        if (dt.IsValid() && dateOnly) dt.kind = DateTime::Kind::Date;
        if (dt.IsValid()) out.push_back(dt);
    }
}

bool ParseIcalGeo(const std::string& v, double& lat, double& lon)
{
    const size_t sep = v.find_first_of(";,");
    if (sep == std::string::npos) return false;
    const std::string a = Trim(v.substr(0, sep)), b = Trim(v.substr(sep + 1));
    char* e1 = nullptr;
    char* e2 = nullptr;
    lat = std::strtod(a.c_str(), &e1);
    lon = std::strtod(b.c_str(), &e2);
    return !a.empty() && !b.empty() && e1 && !*e1 && e2 && !*e2 && lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180;
}

Item ItemFrom(const Component& c, bool vcal10, std::vector<std::string>& warnings)
{
    Item it;
    it.kind = c.name == "VTODO" ? Item::Kind::Todo : c.name == "VJOURNAL" ? Item::Kind::Journal
            : c.name == "VFREEBUSY" ? Item::Kind::FreeBusy : Item::Kind::Event;
    for (const auto& p : c.props) {
        const std::string& n = p.name;
        const std::string text = p.isBinary ? std::string() : Trim(TextValue(p.value));
        if (n == "UID") it.uid = text;
        else if (n == "SUMMARY") it.summary = text;
        else if (n == "DESCRIPTION") it.description = SanitizeText(Unescape(p.value));
        else if (n == "X-ALT-DESC") {
            const std::string fmt = ToLowerAscii(p.ParamValue("FMTTYPE"));
            if (fmt.empty() || fmt == "text/html") it.descriptionFromHtml = HtmlToText(Unescape(p.value));
        }
        else if (n == "LOCATION") it.location = text;
        else if (n == "COMMENT") it.comments.push_back(SanitizeText(Unescape(p.value)));
        else if (n == "STATUS") it.status = ToUpperAscii(text);
        else if (n == "CLASS") it.classification = ToUpperAscii(text);
        else if (n == "TRANSP") {
            const std::string t = ToUpperAscii(text);
            it.transparency = (vcal10 && t == "0") ? "OPAQUE" : (vcal10 && !t.empty() && t != "OPAQUE" && t != "TRANSPARENT") ? "TRANSPARENT" : t;
        }
        else if (n == "URL") it.url = text;
        else if (n == "COLOR") it.color = text;
        else if (n == "CATEGORIES" || n == "RESOURCES") {
            auto& list = n == "CATEGORIES" ? it.categories : it.resources;
            for (auto& v : ListValue(p.value, vcal10 ? ';' : ',')) list.push_back(v);
        }
        else if (n == "CONTACT") it.contacts.push_back(text);
        else if (n == "IMAGE") it.images.push_back(p.isBinary ? "embedded image, " + std::to_string(p.binary.size()) + " bytes" : text);
        else if (n == "REQUEST-STATUS") it.requestStatus.push_back(text);
        else if (n == "PRIORITY") it.priority = ToInt(text, 0);
        else if (n == "SEQUENCE") it.sequence = ToInt(text, -1);
        else if (n == "PERCENT-COMPLETE") it.percentComplete = ToInt(text, -1);
        else if (n == "GEO") it.hasGeo = ParseIcalGeo(text, it.latitude, it.longitude);
        else if (n == "DTSTART") it.start = DateOf(p);
        else if (n == "DTEND") it.end = DateOf(p);
        else if (n == "DUE") it.due = DateOf(p);
        else if (n == "COMPLETED") it.completed = DateOf(p);
        else if (n == "RECURRENCE-ID") { it.recurrenceId = DateOf(p); it.recurrenceRange = ToUpperAscii(p.ParamValue("RANGE")); }
        else if (n == "CREATED" || n == "DCREATED") it.created = DateOf(p);
        else if (n == "LAST-MODIFIED") it.lastModified = DateOf(p);
        else if (n == "DTSTAMP") it.stamp = DateOf(p);
        else if (n == "DURATION") it.duration = ParseDuration(text);
        else if (n == "RRULE" || n == "EXRULE") {
            it.rawRules.push_back(n + ":" + text);
            std::string rule = text;
            if (vcal10 || (!text.empty() && text.find('=') == std::string::npos)) rule = VCal10RuleToRRule(text);
            if (rule.empty()) {
                warnings.push_back("line " + std::to_string(p.line) + ": recurrence rule not understood: " + text);
                rule = text;
            }
            (n == "RRULE" ? it.rrules : it.exrules).push_back(rule);
        }
        else if (n == "RDATE") ParseDateList(p, it.rdates);
        else if (n == "EXDATE") ParseDateList(p, it.exdates);
        else if (n == "ORGANIZER") { it.organizer = AddressFrom(p, vcal10); it.hasOrganizer = true; }
        else if (n == "ATTENDEE") {
            CalAddress a = AddressFrom(p, vcal10);
            if (vcal10 && a.role == "CHAIR" && !it.hasOrganizer) { it.organizer = a; it.hasOrganizer = true; }
            else it.attendees.push_back(std::move(a));
        }
        else if (n == "ATTACH") {
            Attachment at;
            at.mime = ToLowerAscii(p.ParamValue("FMTTYPE"));
            for (const char* key : {"FILENAME", "X-FILENAME", "X-LABEL", "LABEL", "X-APPLE-FILENAME"})
                if (at.filename.empty()) at.filename = p.ParamValue(key);
            if (p.isBinary) { at.embedded = true; at.inlineSize = p.binary.size(); }
            else at.uri = text;
            it.attachments.push_back(std::move(at));
        }
        else if (n == "CONFERENCE" || n == "X-GOOGLE-CONFERENCE") {
            Conference cf;
            cf.uri = text;
            cf.label = p.ParamValue("LABEL");
            if (const Param* f = p.FindParam("FEATURE"))
                for (const auto& v : f->values)
                    for (const auto& piece : SplitEscaped(v, ',')) cf.features.push_back(ToLowerAscii(Trim(piece)));
            it.conferences.push_back(std::move(cf));
        }
        else if (n == "RELATED-TO") {
            std::string type = ToUpperAscii(p.ParamValue("RELTYPE"));
            it.related.emplace_back(type.empty() ? "PARENT" : type, text);
        }
        else if (n == "FREEBUSY") {
            const std::string type = ToUpperAscii(p.ParamValue("FBTYPE"));
            for (const auto& part : SplitEscaped(p.value, ',')) {
                const std::string v = Trim(TextValue(part));
                const size_t slash = v.find('/');
                FreeBusyPeriod fb;
                fb.type = type.empty() ? "BUSY" : type;
                fb.start = ParseDateTime(v.substr(0, slash));
                if (slash != std::string::npos) {
                    const std::string second = v.substr(slash + 1);
                    if (!second.empty() && (second[0] == 'P' || second[0] == '+' || second[0] == '-'))
                        fb.duration = ParseDuration(second);
                    else
                        fb.end = ParseDateTime(second);
                }
                if (fb.start.IsValid()) it.freeBusy.push_back(fb);
            }
        }
        else if (n == "AALARM" || n == "DALARM" || n == "MALARM" || n == "PALARM") it.alarms.push_back(LegacyAlarm(p));
        else {
            std::string v = p.isBinary ? "binary data, " + std::to_string(p.binary.size()) + " bytes" : SanitizeText(Unescape(p.value));
            it.other.emplace_back(n, Ellipsize(v, 2000));
        }
    }
    for (const auto& child : c.children)
        if (child.name == "VALARM") it.alarms.push_back(AlarmFrom(child));
    return it;
}

TimeZoneDef ZoneFrom(const Component& c)
{
    TimeZoneDef z;
    z.tzid = Trim(TextValue(c.Value("TZID")));
    for (const auto& ob : c.children) {
        if (ob.name != "STANDARD" && ob.name != "DAYLIGHT") continue;
        Observance o;
        o.daylight = ob.name == "DAYLIGHT";
        const DateTime start = ParseDateTime(TextValue(ob.Value("DTSTART")));
        if (!start.IsValid()) continue;
        o.start = start.t;
        if (!ParseUtcOffset(ob.Value("TZOFFSETFROM"), o.offsetFrom) || !ParseUtcOffset(ob.Value("TZOFFSETTO"), o.offsetTo))
            continue;
        o.rrule = Trim(ob.Value("RRULE"));
        o.name = Trim(TextValue(ob.Value("TZNAME")));
        for (const Property* rd : ob.GetAll("RDATE")) {
            std::vector<DateTime> dates;
            ParseDateList(*rd, dates);
            for (const auto& d : dates) o.rdates.push_back(d.t);
        }
        z.observances.push_back(std::move(o));
    }
    return z;
}

void ParseLegacyZone(const Component& c, Calendar& cal)
{
    if (const Property* tz = c.Get("TZ")) cal.hasLegacyOffset = ParseUtcOffset(TextValue(tz->value), cal.legacyOffset);
    for (const Property* d : c.GetAll("DAYLIGHT")) {
        // DAYLIGHT:TRUE;+02;19960407T025959;19961027T010000;EST;EDT
        auto parts = SplitEscaped(d->value, ';');
        if (parts.size() < 4 || !EqualsIgnoreCase(Trim(parts[0]), "TRUE")) continue;
        Calendar::LegacyDaylight ld;
        const DateTime from = ParseDateTime(TextValue(parts[2]));
        const DateTime to = ParseDateTime(TextValue(parts[3]));
        if (!ParseUtcOffset(TextValue(parts[1]), ld.offset) || !from.IsValid() || !to.IsValid()) continue;
        ld.from = from.t;
        ld.to = to.t;
        cal.legacyDaylight.push_back(ld);
    }
}

void FillCalendar(const Component& root, Calendar& cal, std::vector<std::string>& warnings)
{
    cal.version = Trim(root.Value("VERSION"));
    cal.vcalendar10 = cal.version == "1.0";
    for (const auto& p : root.props) {
        const std::string& n = p.name;
        const std::string text = p.isBinary ? std::string() : Trim(TextValue(p.value));
        if (n == "VERSION") continue;
        if (n == "PRODID") cal.prodid = text;
        else if (n == "METHOD") cal.method = ToUpperAscii(text);
        else if (n == "CALSCALE") cal.calscale = ToUpperAscii(text);
        else if (n == "X-WR-CALNAME" || n == "NAME") { if (cal.name.empty() || n == "NAME") cal.name = text; }
        else if (n == "X-WR-CALDESC" || n == "DESCRIPTION") cal.description = SanitizeText(Unescape(p.value));
        else if (n == "COLOR" || n == "X-APPLE-CALENDAR-COLOR") cal.color = text;
        else if (n == "X-WR-TIMEZONE") cal.defaultTimeZone = NormalizeTzid(text);
        else if (n == "REFRESH-INTERVAL" || n == "X-PUBLISHED-TTL") cal.refreshInterval = text;
        else if (n == "SOURCE" || n == "URL") cal.sourceUrl = text;
        else if (n == "TZ" || n == "DAYLIGHT") continue;  // vCalendar 1.0, below
        else cal.other.emplace_back(n, Ellipsize(SanitizeText(Unescape(p.value)), 2000));
    }
    if (cal.vcalendar10) ParseLegacyZone(root, cal);
    for (const auto& child : root.children) {
        if (child.name == "VTIMEZONE") cal.timeZones.push_back(ZoneFrom(child));
        else if (child.name == "VEVENT" || child.name == "VTODO" || child.name == "VJOURNAL" || child.name == "VFREEBUSY")
            cal.items.push_back(ItemFrom(child, cal.vcalendar10, warnings));
        else if (child.name != "VALARM")
            warnings.push_back("component " + child.name + " is not shown");
    }
}

}  // namespace

std::vector<Calendar> CalendarsFromComponents(const std::vector<Component>& roots, std::vector<std::string>& warnings)
{
    std::vector<Calendar> out;
    Calendar loose;  // VEVENT & co. written without a VCALENDAR around them
    for (const auto& root : roots) {
        if (root.name == "VCALENDAR") {
            Calendar cal;
            FillCalendar(root, cal, warnings);
            out.push_back(std::move(cal));
        } else if (root.name == "VEVENT" || root.name == "VTODO" || root.name == "VJOURNAL" || root.name == "VFREEBUSY") {
            loose.items.push_back(ItemFrom(root, false, warnings));
        }
    }
    if (!loose.items.empty()) {
        warnings.push_back("calendar items outside of BEGIN:VCALENDAR");
        out.push_back(std::move(loose));
    }
    return out;
}

ResolvedTime ResolveTime(const DateTime& dt, const Calendar& cal, const Environment& env)
{
    ResolvedTime r;
    if (!dt.IsValid()) return r;
    r.valid = true;
    r.wall = dt.t;
    switch (dt.kind) {
        case DateTime::Kind::Date:
            r.dateOnly = true;
            return r;
        case DateTime::Kind::Utc:
            r.hasUtc = true;
            r.utc = ToEpoch(dt.t);
            r.zone = "UTC";
            break;
        case DateTime::Kind::Zoned: {
            r.zone = dt.tzid;
            int offset = 0;
            std::string name;
            const TimeZoneDef* z = cal.FindZone(dt.tzid);
            if (z && z->OffsetAtLocal(dt.t, offset, &name)) {
                r.hasUtc = true;
                r.utc = ToEpoch(dt.t) - offset;
            } else if (env.resolveZone) {
                int64_t utc = 0;
                if (env.resolveZone(dt.tzid, dt.t, utc)) {
                    r.hasUtc = true;
                    r.utc = utc;
                }
            }
            break;
        }
        case DateTime::Kind::Floating:
            if (cal.vcalendar10 && cal.hasLegacyOffset) {
                int offset = cal.legacyOffset;
                const int64_t at = ToEpoch(dt.t);
                for (const auto& d : cal.legacyDaylight)
                    if (at >= ToEpoch(d.from) && at < ToEpoch(d.to)) offset = d.offset;
                r.hasUtc = true;
                r.utc = at - offset;
                r.zone = "UTC" + std::string(offset < 0 ? "-" : "+") + DefaultFormatTime(std::abs(offset) / 3600, std::abs(offset) % 3600 / 60, 0);
            } else {
                r.floating = true;
            }
            break;
        case DateTime::Kind::Invalid:
            break;
    }
    if (r.hasUtc && env.toViewerLocal) r.hasViewer = env.toViewerLocal(r.utc, r.viewer);
    return r;
}

// --- HTML to text ---------------------------------------------------------------

namespace {

bool DecodeEntity(std::string_view s, size_t& i, std::string& out)
{
    // s[i] == '&'
    const size_t semi = s.find(';', i);
    if (semi == std::string_view::npos || semi - i > 10) return false;
    const std::string name(s.substr(i + 1, semi - i - 1));
    char32_t cp = 0;
    if (!name.empty() && name[0] == '#') {
        const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
        const std::string digits = name.substr(hex ? 2 : 1);
        if (digits.empty()) return false;
        char* end = nullptr;
        const unsigned long v = std::strtoul(digits.c_str(), &end, hex ? 16 : 10);
        if (!end || *end) return false;
        cp = static_cast<char32_t>(v > 0x10FFFF ? 0xFFFD : v);
    } else {
        static const struct { const char* n; char32_t cp; } kEntities[] = {
            {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0},
            {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"bull", 0x2022}, {"copy", 0xA9},
            {"reg", 0xAE}, {"euro", 0x20AC}, {"rsquo", 0x2019}, {"lsquo", 0x2018}, {"ldquo", 0x201C}, {"rdquo", 0x201D},
        };
        for (const auto& e : kEntities)
            if (name == e.n) cp = e.cp;
        if (cp == 0) return false;
    }
    if (cp == 0) cp = 0xFFFD;
    AppendUtf8(out, cp == 0xA0 ? U' ' : cp);
    i = semi;
    return true;
}

}  // namespace

std::string HtmlToText(std::string_view html)
{
    std::string out;
    size_t i = 0;
    auto newline = [&] {
        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (!out.empty() && out.back() != '\n') out += '\n';
    };
    while (i < html.size()) {
        const char c = html[i];
        if (c == '<') {
            if (html.substr(i, 4) == "<!--") {
                const size_t e = html.find("-->", i + 4);
                i = e == std::string_view::npos ? html.size() : e + 3;
                continue;
            }
            const size_t e = html.find('>', i);
            if (e == std::string_view::npos) break;
            std::string tag = ToLowerAscii(html.substr(i + 1, e - i - 1));
            const bool closing = !tag.empty() && tag[0] == '/';
            if (closing) tag.erase(0, 1);
            const size_t sp = tag.find_first_of(" \t\r\n/");
            const std::string name = tag.substr(0, sp);
            i = e + 1;
            if (!closing && (name == "style" || name == "script" || name == "head" || name == "title")) {
                const std::string endTag = "</" + name;
                size_t pos = i;
                for (;;) {
                    pos = html.find('<', pos);
                    if (pos == std::string_view::npos || StartsWithIgnoreCase(html.substr(pos), endTag)) break;
                    ++pos;
                }
                if (pos == std::string_view::npos) { i = html.size(); continue; }
                const size_t close = html.find('>', pos);
                i = close == std::string_view::npos ? html.size() : close + 1;
                continue;
            }
            if (name == "br") out += '\n';
            else if (name == "p" || name == "div" || name == "tr" || name == "li" || name == "h1" || name == "h2" ||
                     name == "h3" || name == "h4" || name == "table" || name == "ul" || name == "ol" || name == "blockquote") {
                newline();
                if (!closing && name == "li") out += "\xE2\x80\xA2 ";
            } else if (name == "td" || name == "th") {
                if (!out.empty() && out.back() != '\n') out += '\t';
            }
            continue;
        }
        if (c == '&') {
            if (DecodeEntity(html, i, out)) { ++i; continue; }
        }
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            if (!out.empty() && out.back() != ' ' && out.back() != '\n') out += ' ';
        } else {
            out += c;
        }
        ++i;
    }
    // Collapse runs of blank lines.
    std::string collapsed;
    int newlines = 0;
    for (char ch : out) {
        if (ch == '\n') { if (++newlines > 2) continue; }
        else newlines = 0;
        collapsed += ch;
    }
    return SanitizeText(Trim(collapsed));
}


// --- Recurring series -------------------------------------------------------------

int64_t OccurrenceKey(const DateTime& dt, const Calendar& cal, const Environment& env)
{
    const ResolvedTime r = ResolveTime(dt, cal, env);
    if (r.hasUtc && !r.dateOnly) return r.utc;
    return ToEpoch(dt.t);
}

Occurrences ExpandOccurrences(const Item& item, const Calendar& cal, const Environment& env, size_t show,
                              long* budget)
{
    constexpr size_t kCountLimit = 1000;
    Occurrences out;
    const DateTime& start = item.start.IsValid() ? item.start : item.due;
    if (!start.IsValid() || (item.rrules.empty() && item.rdates.empty())) return out;
    // Each rule is bounded on its own; a handful is all real files use.
    if (item.rrules.size() + item.exrules.size() > 4) return out;

    // UNTIL is compared in UTC when both sides can be resolved (a UTC
    // UNTIL against a zoned DTSTART is the usual case).
    auto afterUntil = [&](const CivilTime& c, const DateTime& until) {
        DateTime cand = start;
        cand.t = c;
        if (until.IsDate()) {
            CivilTime u = until.t;
            u.hour = 23, u.minute = 59, u.second = 59;
            return ToEpoch(c) > ToEpoch(u);
        }
        const ResolvedTime rc = ResolveTime(cand, cal, env), ru = ResolveTime(until, cal, env);
        if (rc.hasUtc && ru.hasUtc) return rc.utc > ru.utc;
        return ToEpoch(c) > ToEpoch(until.t);
    };
    auto expand = [&](const std::string& rule, std::vector<CivilTime>& times, bool& complete) {
        const Expansion e = ExpandRRule(rule, start.t, start.IsDate(), kCountLimit, afterUntil, budget);
        if (!e.supported) return false;
        times.insert(times.end(), e.times.begin(), e.times.end());
        complete = complete && e.complete;
        return true;
    };

    bool complete = true;
    std::vector<CivilTime> times;
    for (const auto& rule : item.rrules)
        if (!expand(rule, times, complete)) return out;
    if (item.rrules.empty()) times.push_back(start.t);   // RDATEs alone add to DTSTART

    struct Keyed {
        int64_t key;
        Occurrences::Entry entry;
    };
    std::vector<Keyed> all;
    for (const auto& t : times) {
        DateTime d = start;
        d.t = t;
        all.push_back({OccurrenceKey(d, cal, env), {d, false}});
    }
    for (const auto& r : item.rdates) all.push_back({OccurrenceKey(r, cal, env), {r, true}});

    // Exclusions: EXDATE values (a date excludes that whole day of a timed
    // series) and EXRULE expansions.
    std::vector<int64_t> exKeys;
    std::vector<int64_t> exDays;
    for (const auto& x : item.exdates) {
        if (x.IsDate() && !start.IsDate()) exDays.push_back(DaysFromCivil(x.t.year, x.t.month, x.t.day));
        else exKeys.push_back(OccurrenceKey(x, cal, env));
    }
    for (const auto& rule : item.exrules) {
        std::vector<CivilTime> ex;
        bool ignored = true;
        if (!expand(rule, ex, ignored)) return out;
        for (const auto& t : ex) {
            DateTime d = start;
            d.t = t;
            exKeys.push_back(OccurrenceKey(d, cal, env));
        }
    }
    std::sort(exKeys.begin(), exKeys.end());
    std::sort(exDays.begin(), exDays.end());
    all.erase(std::remove_if(all.begin(), all.end(), [&](const Keyed& k) {
                  const CivilTime& t = k.entry.start.t;
                  return std::binary_search(exKeys.begin(), exKeys.end(), k.key) ||
                         std::binary_search(exDays.begin(), exDays.end(), DaysFromCivil(t.year, t.month, t.day));
              }),
              all.end());
    std::stable_sort(all.begin(), all.end(), [](const Keyed& a, const Keyed& b) { return a.key < b.key; });
    all.erase(std::unique(all.begin(), all.end(), [](const Keyed& a, const Keyed& b) { return a.key == b.key; }),
              all.end());

    out.available = true;
    out.complete = complete;
    if (complete) out.total = all.size();
    for (size_t i = 0; i < all.size() && i < show; ++i) out.list.push_back(all[i].entry);
    return out;
}

}  // namespace calcard
