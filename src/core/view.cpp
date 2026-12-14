// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "view.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <map>

namespace calcard {

bool IsSafeHref(const std::string& href)
{
    if (href.empty()) return false;
    if (href[0] == '#') return true;
    for (const char* scheme : {"http://", "https://", "mailto:", "tel:"})
        if (StartsWithIgnoreCase(href, scheme)) {
            // No whitespace or control characters: they would only ever be
            // there to confuse the eye or the browser.
            for (char c : href)
                if (static_cast<unsigned char>(c) <= 0x20 || c == 0x7F) return false;
            return true;
        }
    return false;
}

namespace {

// --- Small builders ---------------------------------------------------------------

Span Text(std::string t, Span::Style st = Span::Style::Normal, Tone tone = Tone::Neutral)
{
    Span s;
    s.text = std::move(t);
    s.style = st;
    s.tone = tone;
    return s;
}

Span Link(std::string t, std::string href)
{
    Span s;
    s.text = std::move(t);
    if (IsSafeHref(href)) s.href = std::move(href);
    return s;
}

Line LineOf(std::vector<Span> spans)
{
    Line l;
    l.spans = std::move(spans);
    return l;
}

Field FieldOf(std::string label, std::vector<Line> lines, bool pre = false)
{
    Field f;
    f.label = std::move(label);
    f.lines = std::move(lines);
    f.preformatted = pre;
    return f;
}

Field TextField(std::string label, const std::string& value)
{
    return FieldOf(std::move(label), {LineOf({Text(value)})});
}

// Splits text into lines and turns http(s) URLs into links.
std::vector<Line> RichText(const std::string& text)
{
    std::vector<Line> lines;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string l = text.substr(pos, end - pos);
        Line line;
        size_t i = 0;
        const std::string lower = ToLowerAscii(l);
        while (i < l.size()) {
            size_t a = std::min(lower.find("https://", i), lower.find("http://", i));
            if (a == std::string::npos) {
                line.spans.push_back(Text(l.substr(i)));
                break;
            }
            if (a > i) line.spans.push_back(Text(l.substr(i, a - i)));
            size_t e = a;
            while (e < l.size() && static_cast<unsigned char>(l[e]) > 0x20 && l[e] != '<' && l[e] != '>' && l[e] != '"') ++e;
            // Trailing punctuation belongs to the sentence, not the URL.
            while (e > a && (l[e - 1] == '.' || l[e - 1] == ',' || l[e - 1] == ')' || l[e - 1] == ';' || l[e - 1] == ':')) --e;
            const std::string url = l.substr(a, e - a);
            line.spans.push_back(Link(url, url));
            i = e;
        }
        lines.push_back(std::move(line));
        if (end == text.size()) break;
        pos = end + 1;
    }
    // Trim trailing empty lines.
    while (!lines.empty() && (lines.back().spans.empty() || (lines.back().spans.size() == 1 && Trim(lines.back().spans[0].text).empty())))
        lines.pop_back();
    return lines;
}

std::string Capitalize(std::string s)
{
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

std::string Lower(const std::string& s) { return ToLowerAscii(s); }

// Accepts CSS3 color names and #rgb / #rrggbb only.
std::string SafeColor(const std::string& c)
{
    const std::string v = Trim(c);
    if (v.empty() || v.size() > 32) return "";
    if (v[0] == '#') {
        if (v.size() != 4 && v.size() != 7) return "";
        for (size_t i = 1; i < v.size(); ++i)
            if (!std::isxdigit(static_cast<unsigned char>(v[i]))) return "";
        return v;
    }
    for (char ch : v)
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) return "";
    return Lower(v);
}

std::string FormatNumber(double v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.6f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

Line MapLine(double lat, double lon)
{
    const std::string la = FormatNumber(lat), lo = FormatNumber(lon);
    return LineOf({Text(la + ", " + lo + "  "),
                   Link("map", "https://www.openstreetmap.org/?mlat=" + la + "&mlon=" + lo + "#map=16/" + la + "/" + lo)});
}

std::string DurationText(int64_t seconds)
{
    if (seconds <= 0) return "0 min";
    const int64_t w = seconds / 604800, d = seconds % 604800 / 86400, h = seconds % 86400 / 3600, m = seconds % 3600 / 60;
    std::string s;
    auto add = [&](int64_t n, const char* unit) {
        if (n > 0) s += (s.empty() ? "" : " ") + std::to_string(n) + " " + unit;
    };
    if (w > 0 && d == 0 && h == 0 && m == 0) add(w, w == 1 ? "week" : "weeks");
    else { add(w * 7 + d, (w * 7 + d) == 1 ? "day" : "days"); add(h, "h"); add(m, "min"); }
    if (s.empty()) s = std::to_string(seconds) + " s";
    return s;
}

// --- Time presentation -------------------------------------------------------------

struct TimeText {
    std::string primary;     // what the viewer sees first
    std::string secondary;   // the original zone, when it differs
};

std::string Fdate(const Environment& env, const CivilTime& t)
{
    return env.formatDate ? env.formatDate(t.year, t.month, t.day) : DefaultFormatDate(t.year, t.month, t.day);
}

std::string Ftime(const Environment& env, const CivilTime& t)
{
    return env.formatTime ? env.formatTime(t.hour, t.minute, t.second) : DefaultFormatTime(t.hour, t.minute, t.second);
}

std::string Fdatetime(const Environment& env, const CivilTime& t)
{
    return Fdate(env, t) + (env.iso ? " " : ", ") + Ftime(env, t);
}

// The en dash of a range: closed up between single terms ("14:00–15:30"),
// spaced when the ends have several words ("Mon 2027-05-17 – Wed 2027-05-19").
std::string RangeDash(const std::string& start, const std::string& end)
{
    const bool spaced = start.find(' ') != std::string::npos || end.find(' ') != std::string::npos;
    return spaced ? " \xE2\x80\x93 " : "\xE2\x80\x93";
}

bool SameDay(const CivilTime& a, const CivilTime& b) { return a.year == b.year && a.month == b.month && a.day == b.day; }

std::string ZoneLabel(const ResolvedTime& r)
{
    return r.zone.empty() ? std::string() : " " + r.zone;
}

// What follows a time shown in `frame` (the viewer's or the file's own).
// Times in the viewer's own zone need nothing: that is the reader's time.
// A time in the file's zone gets the zone name, and in ISO style also its
// UTC offset when the instant is known ("+01:00 Europe/Prague"; "UTC"
// adds nothing to "+00:00"). The file's frame is shown as a second line
// only when it differs from the viewer's, or alone when the time cannot be
// converted, so the offset appears exactly where the zone is not local.
std::string ZoneSuffix(const Environment& env, const ResolvedTime& r, const CivilTime& shown, bool viewerFrame)
{
    if (viewerFrame) return std::string();
    if (!env.iso) return ZoneLabel(r);
    std::string s;
    if (r.hasUtc) s = " " + IsoOffset(ToEpoch(shown) - r.utc);
    if (!(r.hasUtc && r.zone == "UTC")) s += ZoneLabel(r);
    return s;
}

// One instant: "Tue, 2 Mar 2027, 14:00"
TimeText InstantText(const DateTime& dt, const Calendar& cal, const Environment& env)
{
    TimeText out;
    const ResolvedTime r = ResolveTime(dt, cal, env);
    if (!r.valid) return out;
    if (r.dateOnly) { out.primary = Fdate(env, r.wall); return out; }
    if (r.hasViewer) {
        out.primary = Fdatetime(env, r.viewer) + ZoneSuffix(env, r, r.viewer, true);
        if (ToEpoch(r.viewer) != ToEpoch(r.wall))
            out.secondary = Fdatetime(env, r.wall) + ZoneSuffix(env, r, r.wall, false);
        return out;
    }
    out.primary = Fdatetime(env, r.wall) + ZoneSuffix(env, r, r.wall, false);
    if (r.floating) out.secondary = "floating time: the same clock time in every time zone";
    else if (!r.hasUtc && !r.zone.empty()) out.secondary = "time zone " + r.zone + " is not known; shown as written";
    return out;
}

// A span of time: start, end (or duration).
TimeText RangeText(const DateTime& start, const DateTime& endIn, const Duration& dur, const Calendar& cal, const Environment& env)
{
    TimeText out;
    const ResolvedTime rs = ResolveTime(start, cal, env);
    if (!rs.valid) return out;
    if (rs.dateOnly) {
        // All-day: DTEND is exclusive.
        int64_t lastDay = DaysFromCivil(rs.wall.year, rs.wall.month, rs.wall.day);
        if (endIn.IsValid()) lastDay = DaysFromCivil(endIn.t.year, endIn.t.month, endIn.t.day) - 1;
        else if (dur.valid && dur.seconds >= 86400) lastDay += dur.seconds / 86400 - 1;
        const int64_t firstDay = DaysFromCivil(rs.wall.year, rs.wall.month, rs.wall.day);
        if (lastDay <= firstDay) {
            out.primary = Fdate(env, rs.wall) + " (all day)";
        } else {
            CivilTime e;
            CivilFromDays(lastDay, e.year, e.month, e.day);
            const std::string from = Fdate(env, rs.wall), to = Fdate(env, e);
            out.primary = from + RangeDash(from, to) + to + " (" + std::to_string(lastDay - firstDay + 1) + " days)";
        }
        return out;
    }
    // Timed: work out the end in the same frame as the start.
    ResolvedTime re;
    if (endIn.IsValid()) re = ResolveTime(endIn, cal, env);
    int64_t lengthSeconds = -1;
    if (re.valid && rs.hasUtc && re.hasUtc) lengthSeconds = re.utc - rs.utc;
    else if (re.valid && !re.dateOnly) lengthSeconds = ToEpoch(re.wall) - ToEpoch(rs.wall);
    else if (dur.valid) lengthSeconds = dur.negative ? 0 : dur.seconds;

    auto frame = [&](bool viewer, const ResolvedTime& r) { return viewer ? r.viewer : r.wall; };
    const bool viewer = rs.hasViewer;
    const CivilTime s = frame(viewer, rs);
    // ISO puts the offset right after the times it belongs to; English
    // style keeps the zone name last, after the duration.
    const std::string suffix = ZoneSuffix(env, rs, s, viewer);
    std::string text = Fdatetime(env, s);
    if (lengthSeconds > 0) {
        const CivilTime e = FromEpoch(ToEpoch(s) + lengthSeconds);
        // On one day the dash joins two times; otherwise two date-times.
        text += SameDay(s, e) ? RangeDash(Ftime(env, s), Ftime(env, e)) + Ftime(env, e)
                              : RangeDash(text, Fdatetime(env, e)) + Fdatetime(env, e);
        if (env.iso) text += suffix;
        text += " (" + DurationText(lengthSeconds) + ")";
        if (!env.iso) text += suffix;
    } else {
        text += suffix;
    }
    out.primary = text;
    if (viewer) {
        if (ToEpoch(rs.viewer) != ToEpoch(rs.wall)) {
            std::string orig = Fdatetime(env, rs.wall);
            if (lengthSeconds > 0) {
                const CivilTime e = FromEpoch(ToEpoch(rs.wall) + lengthSeconds);
                orig += SameDay(rs.wall, e) ? RangeDash(Ftime(env, rs.wall), Ftime(env, e)) + Ftime(env, e)
                                            : RangeDash(orig, Fdatetime(env, e)) + Fdatetime(env, e);
            }
            out.secondary = orig + ZoneSuffix(env, rs, rs.wall, false);
        }
    } else if (rs.floating) {
        out.secondary = "floating time: the same clock time in every time zone";
    } else if (!rs.hasUtc && !rs.zone.empty()) {
        out.secondary = "time zone " + rs.zone + " is not known; shown as written";
    }
    return out;
}

void AddTimeField(std::vector<Field>& fields, const std::string& label, const TimeText& t)
{
    if (t.primary.empty()) return;
    Field f;
    f.label = label;
    f.lines.push_back(LineOf({Text(t.primary, Span::Style::Strong)}));
    if (!t.secondary.empty()) f.lines.push_back(LineOf({Text(t.secondary, Span::Style::Muted)}));
    fields.push_back(std::move(f));
}

// --- Calendar items -----------------------------------------------------------------

const char* PartstatText(const std::string& p)
{
    if (p == "ACCEPTED") return "accepted";
    if (p == "DECLINED") return "declined";
    if (p == "TENTATIVE") return "tentative";
    if (p == "DELEGATED") return "delegated";
    if (p == "COMPLETED") return "completed";
    if (p == "IN-PROCESS") return "in progress";
    if (p == "NEEDS-ACTION" || p.empty()) return "no answer yet";
    return nullptr;
}

Tone PartstatTone(const std::string& p)
{
    if (p == "ACCEPTED" || p == "COMPLETED") return Tone::Ok;
    if (p == "DECLINED") return Tone::Bad;
    if (p == "TENTATIVE" || p == "DELEGATED") return Tone::Warn;
    return Tone::Neutral;
}

std::string RoleText(const std::string& role)
{
    if (role == "CHAIR") return "Chair";
    if (role == "OPT-PARTICIPANT") return "Optional";
    if (role == "NON-PARTICIPANT") return "For information";
    if (role == "REQ-PARTICIPANT" || role.empty()) return "Required";
    return Capitalize(Lower(role));
}

std::string CutypeText(const std::string& c)
{
    if (c == "ROOM") return "room";
    if (c == "RESOURCE") return "resource";
    if (c == "GROUP") return "group";
    return "";
}

std::vector<Span> PersonSpans(const CalAddress& a)
{
    std::vector<Span> s;
    if (!a.name.empty()) s.push_back(Text(a.name, Span::Style::Strong));
    if (!a.email.empty()) {
        if (!s.empty()) s.push_back(Text(" "));
        s.push_back(Link(a.email, "mailto:" + a.email));
    } else if (!a.uri.empty()) {
        if (!s.empty()) s.push_back(Text(" "));
        s.push_back(Link(a.uri, a.uri));
    }
    if (s.empty()) s.push_back(Text("(unnamed)", Span::Style::Muted));
    return s;
}

Line AttendeeLine(const CalAddress& a)
{
    std::vector<Span> s = PersonSpans(a);
    const char* ps = PartstatText(a.partstat);
    s.push_back(Text("  "));
    s.push_back(Text(ps ? ps : Lower(a.partstat), Span::Style::Normal, PartstatTone(a.partstat)));
    std::vector<std::string> notes;
    const std::string cu = CutypeText(a.cutype);
    if (!cu.empty()) notes.push_back(cu);
    if (a.rsvp && (a.partstat.empty() || a.partstat == "NEEDS-ACTION")) notes.push_back("reply requested");
    if (!a.delegatedTo.empty()) notes.push_back("delegated to " + a.delegatedTo);
    if (!a.delegatedFrom.empty()) notes.push_back("delegated by " + a.delegatedFrom);
    if (!a.sentBy.empty()) notes.push_back("sent by " + a.sentBy);
    if (!a.member.empty()) notes.push_back("member of " + a.member);
    if (!notes.empty()) {
        std::string n;
        for (const auto& x : notes) n += (n.empty() ? "" : ", ") + x;
        s.push_back(Text("  (" + n + ")", Span::Style::Muted));
    }
    if (!a.comment.empty()) s.push_back(Text("  \xE2\x80\x9C" + a.comment + "\xE2\x80\x9D", Span::Style::Muted));
    return LineOf(std::move(s));
}

std::string AlarmText(const Alarm& a, const Item& it, const Calendar& cal, const Environment& env)
{
    std::string when;
    if (a.absolute) {
        when = InstantText(a.at, cal, env).primary;
    } else if (a.offset.valid) {
        const std::string anchor = a.relativeToEnd ? (it.kind == Item::Kind::Todo ? "due" : "end") : "start";
        if (a.offset.seconds == 0) when = "at " + anchor;
        else when = DurationText(a.offset.seconds) + (a.offset.negative ? " before " : " after ") + anchor;
    } else {
        when = "(no trigger)";
    }
    std::string action = a.action.empty() ? "reminder" : Lower(a.action);
    if (action == "display") action = "notification";
    else if (action == "audio") action = "sound";
    else if (action == "email") action = "e-mail";
    std::string s = Capitalize(when) + " \xE2\x80\x94 " + action;
    if (!a.summary.empty()) s += ": " + a.summary;
    if (!a.description.empty() && a.description != a.summary && a.description != "Reminder" && a.description != "This is an event reminder")
        s += (a.summary.empty() ? ": " : " \xE2\x80\x94 ") + Ellipsize(a.description, 200);
    else if (!a.description.empty() && a.summary.empty() && action == "notification")
        s += ": " + a.description;
    if (a.repeat > 0)
        s += ", repeated " + std::to_string(a.repeat) + "\xC3\x97" + (a.repeatInterval.valid ? " every " + DurationText(a.repeatInterval.seconds) : "");
    if (!a.recipients.empty()) {
        std::string r;
        for (const auto& x : a.recipients) r += (r.empty() ? "" : ", ") + (StartsWithIgnoreCase(x, "mailto:") ? x.substr(7) : x);
        s += " (to " + r + ")";
    }
    return s;
}


std::string KindNoun(Item::Kind k)
{
    switch (k) {
        case Item::Kind::Event: return "event";
        case Item::Kind::Todo: return "task";
        case Item::Kind::Journal: return "journal entry";
        case Item::Kind::FreeBusy: return "free/busy information";
    }
    return "item";
}

void AddStatusBadges(const Item& it, Card& card)
{
    const std::string& st = it.status;
    if (st == "CANCELLED") card.badges.push_back({"Cancelled", Tone::Bad});
    else if (st == "TENTATIVE") card.badges.push_back({"Tentative", Tone::Warn});
    else if (st == "CONFIRMED") card.badges.push_back({"Confirmed", Tone::Ok});
    else if (st == "NEEDS-ACTION" || st == "NEEDS ACTION") card.badges.push_back({"Needs action", Tone::Info});
    else if (st == "IN-PROCESS") card.badges.push_back({"In progress", Tone::Info});
    else if (st == "COMPLETED") card.badges.push_back({"Completed", Tone::Ok});
    else if (st == "DRAFT") card.badges.push_back({"Draft", Tone::Neutral});
    else if (st == "FINAL") card.badges.push_back({"Final", Tone::Neutral});
    else if (!st.empty()) card.badges.push_back({Capitalize(Lower(st)), Tone::Neutral});

    if (!it.rrules.empty() || !it.rdates.empty()) card.badges.push_back({"Recurring", Tone::Info});
    if (it.recurrenceId.IsValid()) card.badges.push_back({"Changed occurrence", Tone::Warn});
    if (it.classification == "PRIVATE") card.badges.push_back({"Private", Tone::Warn});
    else if (it.classification == "CONFIDENTIAL") card.badges.push_back({"Confidential", Tone::Warn});
    if (it.transparency == "TRANSPARENT" && it.kind == Item::Kind::Event) card.badges.push_back({"Shown as free", Tone::Neutral});
    if (it.priority >= 1 && it.priority <= 4) card.badges.push_back({"High priority", Tone::Warn});
    else if (it.priority == 5) card.badges.push_back({"Medium priority", Tone::Neutral});
    else if (it.priority >= 6 && it.priority <= 9) card.badges.push_back({"Low priority", Tone::Neutral});
}

std::string DateListText(const std::vector<DateTime>& dates, const Calendar& cal, const Environment& env)
{
    std::string s;
    size_t n = 0;
    for (const auto& d : dates) {
        if (++n > 20) { s += ", \xE2\x80\xA6 (" + std::to_string(dates.size()) + " in total)"; break; }
        s += (s.empty() ? "" : "; ") + InstantText(d, cal, env).primary;
    }
    return s;
}

std::string FormatStamp(const DateTime& d, const Calendar& cal, const Environment& env)
{
    const TimeText t = InstantText(d, cal, env);
    return t.primary;
}

// Items of the same calendar that change one occurrence of a series
// (RECURRENCE-ID), with the number of their card, by UID.
using Overrides = std::map<std::string, std::vector<std::pair<const Item*, size_t>>>;

// How many occurrences a series lists, and how many series in one file are
// expanded at all (each expansion is bounded, but a file may hold many).
constexpr size_t kShownOccurrences = 30;
constexpr size_t kExpandedSeries = 50;
constexpr long kDocumentDayBudget = 1000000;   // days checked, all series together

Section OccurrenceSection(const Item& it, const Calendar& cal, const Environment& env, const Overrides& overrides,
                          long* budget)
{
    Section s;
    const Occurrences occ = ExpandOccurrences(it, cal, env, kShownOccurrences, budget);
    if (!occ.available || occ.list.size() < 2) return s;
    s.heading = "Dates";
    if (occ.complete) {
        s.summary = std::to_string(occ.total) + (occ.total == 1 ? " occurrence" : " occurrences");
        if (occ.total > occ.list.size()) s.summary += ", the first " + std::to_string(occ.list.size()) + " shown";
    } else {
        s.summary = "the first " + std::to_string(occ.list.size()) + " shown";
    }
    // Occurrences changed by another item in the file.
    std::vector<std::pair<int64_t, std::pair<const Item*, size_t>>> changed;
    auto o = overrides.find(it.uid);
    if (o != overrides.end())
        for (const auto& [item, index] : o->second) changed.push_back({OccurrenceKey(item->recurrenceId, cal, env), {item, index}});

    Field f;
    f.columns = true;
    for (const auto& e : occ.list) {
        std::vector<Span> spans;
        spans.push_back(Text(InstantText(e.start, cal, env).primary));
        if (e.added) spans.push_back(Text("  added", Span::Style::Muted));
        const int64_t key = OccurrenceKey(e.start, cal, env);
        for (const auto& [k, ref] : changed) {
            if (k != key) continue;
            const Item& c = *ref.first;
            const std::string anchor = "#item" + std::to_string(ref.second);
            if (ToUpperAscii(c.status) == "CANCELLED") {
                spans.push_back(Text("  ", Span::Style::Muted));
                spans.push_back(Link("cancelled", anchor));
            } else if (c.start.IsValid() && OccurrenceKey(c.start, cal, env) != key) {
                spans.push_back(Text("  \xE2\x86\x92 ", Span::Style::Muted));
                spans.push_back(Link("moved to " + InstantText(c.start, cal, env).primary, anchor));
            } else {
                spans.push_back(Text("  ", Span::Style::Muted));
                spans.push_back(Link("changed", anchor));
            }
            break;
        }
        f.lines.push_back(LineOf(std::move(spans)));
    }
    if (!occ.complete || occ.total > occ.list.size()) f.lines.push_back(LineOf({Text("\xE2\x80\xA6", Span::Style::Muted)}));
    s.fields.push_back(std::move(f));
    return s;
}

Card ItemCard(const Item& it, const Calendar& cal, const Environment& env, size_t index, const Overrides& overrides,
              long* budget)
{
    Card card;
    card.anchor = "item" + std::to_string(index);
    card.kind = it.kind == Item::Kind::Todo ? Card::Kind::Todo : it.kind == Item::Kind::Journal ? Card::Kind::Journal
              : it.kind == Item::Kind::FreeBusy ? Card::Kind::FreeBusy : Card::Kind::Event;
    card.title = !it.summary.empty() ? it.summary
               : it.kind == Item::Kind::FreeBusy ? "Free/busy information" : "(no title)";
    if (it.kind == Item::Kind::Todo) card.subtitles.push_back("Task");
    else if (it.kind == Item::Kind::Journal) card.subtitles.push_back("Journal entry");
    card.accentColor = SafeColor(it.color);
    AddStatusBadges(it, card);

    auto& f = card.fields;
    switch (it.kind) {
        case Item::Kind::Event:
            AddTimeField(f, "When", RangeText(it.start, it.end, it.duration, cal, env));
            break;
        case Item::Kind::Todo:
            AddTimeField(f, "Due", InstantText(it.due, cal, env));
            AddTimeField(f, "Starts", InstantText(it.start, cal, env));
            if (!it.due.IsValid() && it.duration.valid) f.push_back(TextField("Duration", DurationText(it.duration.seconds)));
            AddTimeField(f, "Completed", InstantText(it.completed, cal, env));
            if (it.percentComplete >= 0) f.push_back(TextField("Progress", std::to_string(std::min(it.percentComplete, 100)) + " %"));
            break;
        case Item::Kind::Journal:
            AddTimeField(f, "Date", InstantText(it.start, cal, env));
            break;
        case Item::Kind::FreeBusy:
            AddTimeField(f, "Period", RangeText(it.start, it.end, it.duration, cal, env));
            break;
    }

    if (!it.rrules.empty() || !it.rdates.empty() || !it.exdates.empty() || !it.exrules.empty()) {
        Field r;
        r.label = "Repeats";
        for (const auto& rule : it.rrules) r.lines.push_back(LineOf({Text(DescribeRRule(rule, env))}));
        for (const auto& rule : it.exrules) r.lines.push_back(LineOf({Text("Except: " + DescribeRRule(rule, env))}));
        if (!it.rdates.empty()) r.lines.push_back(LineOf({Text("Also on: " + DateListText(it.rdates, cal, env))}));
        if (!it.exdates.empty()) r.lines.push_back(LineOf({Text("Except on: " + DateListText(it.exdates, cal, env), Span::Style::Normal, Tone::Neutral)}));
        f.push_back(std::move(r));
    }
    if (it.recurrenceId.IsValid()) {
        std::string t = "This changes the occurrence on " + InstantText(it.recurrenceId, cal, env).primary;
        if (it.recurrenceRange == "THISANDFUTURE") t += " and all later ones";
        f.push_back(TextField("Occurrence", t));
    }
    if (!it.location.empty() || it.hasGeo) {
        Field loc = FieldOf("Where", RichText(it.location));
        if (it.hasGeo) loc.lines.push_back(MapLine(it.latitude, it.longitude));
        f.push_back(std::move(loc));
    }
    if (!it.conferences.empty()) {
        Field c;
        c.label = "Online meeting";
        for (const auto& cf : it.conferences) {
            std::vector<Span> spans;
            const std::string label = cf.label.empty() ? cf.uri : cf.label;
            spans.push_back(Link(label, cf.uri));
            if (!cf.label.empty() && !IsSafeHref(cf.uri)) spans.push_back(Text("  " + cf.uri, Span::Style::Code));
            if (!cf.features.empty()) {
                std::string fs;
                for (const auto& x : cf.features) fs += (fs.empty() ? "" : ", ") + x;
                spans.push_back(Text("  (" + fs + ")", Span::Style::Muted));
            }
            c.lines.push_back(LineOf(std::move(spans)));
        }
        f.push_back(std::move(c));
    }
    if (it.hasOrganizer) {
        std::vector<Span> s = PersonSpans(it.organizer);
        if (!it.organizer.sentBy.empty()) s.push_back(Text("  (sent by " + it.organizer.sentBy + ")", Span::Style::Muted));
        f.push_back(FieldOf("Organizer", {LineOf(std::move(s))}));
    }
    if (!it.url.empty()) f.push_back(FieldOf("Link", {LineOf({Link(it.url, it.url)})}));
    if (!it.categories.empty()) {
        std::string c;
        for (const auto& x : it.categories) c += (c.empty() ? "" : ", ") + x;
        f.push_back(TextField("Categories", c));
    }
    if (!it.resources.empty()) {
        std::string c;
        for (const auto& x : it.resources) c += (c.empty() ? "" : ", ") + x;
        f.push_back(TextField("Resources", c));
    }
    for (const auto& c : it.contacts) f.push_back(FieldOf("Contact", RichText(c)));

    if (budget && !it.recurrenceId.IsValid() && (!it.rrules.empty() || !it.rdates.empty())) {
        Section dates = OccurrenceSection(it, cal, env, overrides, budget);
        if (!dates.fields.empty()) card.sections.push_back(std::move(dates));
    }

    // Description: plain text preferred; Outlook's HTML variant as a fallback.
    const std::string& desc = !Trim(it.description).empty() ? it.description : it.descriptionFromHtml;
    if (!Trim(desc).empty()) {
        Section s;
        s.heading = "Description";
        s.fields.push_back(FieldOf("", RichText(desc), true));
        card.sections.push_back(std::move(s));
    }

    if (!it.attendees.empty()) {
        Section s;
        s.heading = "Attendees (" + std::to_string(it.attendees.size()) + ")";
        std::map<std::string, int> counts;
        for (const auto& a : it.attendees) counts[PartstatText(a.partstat) ? PartstatText(a.partstat) : Lower(a.partstat)]++;
        for (const char* key : {"accepted", "tentative", "declined", "delegated", "no answer yet"}) {
            auto c = counts.find(key);
            if (c != counts.end()) s.summary += (s.summary.empty() ? "" : ", ") + std::to_string(c->second) + " " + key;
        }
        for (const char* role : {"CHAIR", "REQ-PARTICIPANT", "OPT-PARTICIPANT", "NON-PARTICIPANT", "*"}) {
            Field group;
            for (const auto& a : it.attendees) {
                const std::string r = a.role.empty() ? "REQ-PARTICIPANT" : a.role;
                const bool known = r == "CHAIR" || r == "REQ-PARTICIPANT" || r == "OPT-PARTICIPANT" || r == "NON-PARTICIPANT";
                if (std::string(role) == "*" ? known : r != role) continue;
                if (group.label.empty()) group.label = RoleText(r);
                group.lines.push_back(AttendeeLine(a));
            }
            if (!group.lines.empty()) s.fields.push_back(std::move(group));
        }
        card.sections.push_back(std::move(s));
    }

    if (it.kind == Item::Kind::FreeBusy && !it.freeBusy.empty()) {
        Section s;
        s.heading = "Busy times";
        for (const auto& fb : it.freeBusy) {
            const TimeText t = RangeText(fb.start, fb.end, fb.duration, cal, env);
            std::string type = fb.type == "BUSY" ? "busy" : fb.type == "FREE" ? "free"
                             : fb.type == "BUSY-TENTATIVE" ? "tentative" : fb.type == "BUSY-UNAVAILABLE" ? "unavailable" : Lower(fb.type);
            const Tone tone = fb.type == "FREE" ? Tone::Ok : fb.type == "BUSY-TENTATIVE" ? Tone::Warn : Tone::Bad;
            s.fields.push_back(FieldOf("", {LineOf({Text(t.primary), Text("  " + type, Span::Style::Normal, tone)})}));
        }
        card.sections.push_back(std::move(s));
    }

    if (!it.alarms.empty()) {
        Section s;
        s.heading = "Reminders";
        Field fl;
        for (const auto& a : it.alarms) fl.lines.push_back(LineOf({Text(AlarmText(a, it, cal, env))}));
        s.fields.push_back(std::move(fl));
        card.sections.push_back(std::move(s));
    }

    if (!it.attachments.empty()) {
        Section s;
        s.heading = "Attachments";
        Field fl;
        for (const auto& a : it.attachments) {
            std::vector<Span> spans;
            if (a.embedded) {
                spans.push_back(Text(a.filename.empty() ? "embedded file" : a.filename, Span::Style::Strong));
                const std::string size = a.inlineSize < 1024 ? std::to_string(a.inlineSize) + " bytes"
                                                             : std::to_string((a.inlineSize + 1023) / 1024) + " KB";
                spans.push_back(Text("  (" + (a.mime.empty() ? std::string() : a.mime + ", ") + size + ", embedded in the file)",
                                     Span::Style::Muted));
            } else {
                spans.push_back(Link(a.filename.empty() ? a.uri : a.filename, a.uri));
                if (!a.filename.empty() && !IsSafeHref(a.uri)) spans.push_back(Text("  " + a.uri, Span::Style::Code));
                if (!a.mime.empty()) spans.push_back(Text("  (" + a.mime + ")", Span::Style::Muted));
            }
            fl.lines.push_back(LineOf(std::move(spans)));
        }
        s.fields.push_back(std::move(fl));
        card.sections.push_back(std::move(s));
    }

    if (!it.comments.empty()) {
        Section s;
        s.heading = "Comments";
        for (const auto& c : it.comments) s.fields.push_back(FieldOf("", RichText(c), true));
        card.sections.push_back(std::move(s));
    }

    Section d;
    d.heading = "Details";
    d.collapsed = true;
    if (!it.uid.empty()) d.fields.push_back(FieldOf("UID", {LineOf({Text(it.uid, Span::Style::Code)})}));
    if (it.sequence >= 0) d.fields.push_back(TextField("Revision", std::to_string(it.sequence)));
    if (it.created.IsValid()) d.fields.push_back(TextField("Created", FormatStamp(it.created, cal, env)));
    if (it.lastModified.IsValid()) d.fields.push_back(TextField("Last modified", FormatStamp(it.lastModified, cal, env)));
    if (it.stamp.IsValid()) d.fields.push_back(TextField("Time stamp", FormatStamp(it.stamp, cal, env)));
    if (it.priority > 0) d.fields.push_back(TextField("Priority", std::to_string(it.priority) + " (1 = highest, 9 = lowest)"));
    for (const auto& r : it.related) d.fields.push_back(FieldOf("Related (" + Lower(r.first) + ")", {LineOf({Text(r.second, Span::Style::Code)})}));
    for (const auto& r : it.requestStatus) d.fields.push_back(TextField("Request status", r));
    for (const auto& r : it.rawRules) d.fields.push_back(FieldOf("Rule as written", {LineOf({Text(r, Span::Style::Code)})}));
    for (const auto& im : it.images) d.fields.push_back(FieldOf("Image", {LineOf({Link(im, im)})}));
    for (const auto& o : it.other) d.fields.push_back(FieldOf(o.first, RichText(o.second), true));
    if (!d.fields.empty()) card.sections.push_back(std::move(d));
    return card;
}

std::vector<Banner> MethodBanners(const Calendar& cal)
{
    std::vector<Banner> out;
    const Item* first = cal.items.empty() ? nullptr : &cal.items.front();
    const std::string noun = first ? KindNoun(first->kind) : "event";
    const std::string& m = cal.method;
    Banner b;
    if (m == "REQUEST") {
        b.text = (first && first->sequence > 0) ? "Updated invitation" : "Invitation";
        if (first && first->hasOrganizer) b.detail = first->organizer.Display() + " invites you to this " + noun + ".";
    } else if (m == "CANCEL") {
        b.text = "Cancellation";
        b.detail = "The organizer has cancelled this " + noun + ".";
        b.tone = Tone::Bad;
    } else if (m == "REPLY") {
        b.text = "Reply";
        if (first && !first->attendees.empty()) {
            const CalAddress& a = first->attendees.front();
            const char* ps = PartstatText(a.partstat);
            b.detail = a.Display() + " " + (ps ? std::string(ps == std::string("no answer yet") ? "has not decided yet" : ps) : Lower(a.partstat)) + ".";
            b.tone = PartstatTone(a.partstat) == Tone::Neutral ? Tone::Info : PartstatTone(a.partstat);
        }
    } else if (m == "COUNTER") {
        b.text = "Counter-proposal";
        b.detail = (first && !first->attendees.empty() ? first->attendees.front().Display() : std::string("An attendee")) +
                   " proposes the changes shown below.";
        b.tone = Tone::Warn;
    } else if (m == "DECLINECOUNTER") {
        b.text = "Counter-proposal declined";
        b.tone = Tone::Warn;
    } else if (m == "ADD") {
        b.text = "Additional occurrences";
        b.detail = "New occurrences of an existing recurring " + noun + ".";
    } else if (m == "REFRESH") {
        b.text = "Request for the latest version";
        b.detail = "An attendee asks the organizer to send the " + noun + " again.";
    } else if (m == "PUBLISH" || m.empty()) {
        return out;
    } else {
        b.text = "Method: " + m;
    }
    out.push_back(std::move(b));
    return out;
}

// --- Contacts --------------------------------------------------------------------

std::string TypeWord(const std::string& t)
{
    static const std::map<std::string, std::string> kWords = {
        {"home", "Home"}, {"work", "Work"}, {"cell", "Mobile"}, {"mobile", "Mobile"}, {"fax", "Fax"},
        {"pager", "Pager"}, {"text", "Text"}, {"video", "Video"}, {"textphone", "Textphone"}, {"main", "Main"},
        {"iphone", "iPhone"}, {"other", "Other"}, {"car", "Car"}, {"isdn", "ISDN"}, {"bbs", "BBS"},
        {"modem", "Modem"}, {"msg", "Messages"}, {"pcs", "PCS"}, {"dom", "Domestic"}, {"intl", "International"},
        {"postal", "Postal"}, {"parcel", "Parcel"}, {"voice", "Voice"}, {"personal", "Personal"},
        {"school", "School"}, {"assistant", "Assistant"}, {"company", "Company"}, {"callback", "Callback"},
    };
    auto it = kWords.find(t);
    if (it != kWords.end()) return it->second;
    std::string s = t;
    if (StartsWithIgnoreCase(s, "x-")) s = s.substr(2);
    return Capitalize(s);
}

std::string NiceLabel(const std::string& label)
{
    static const std::map<std::string, std::string> kLabels = {
        {"homepage", "Home page"}, {"xmpp", "XMPP"}, {"sip", "SIP"}, {"aim", "AIM"}, {"icq", "ICQ"}, {"msn", "MSN"},
        {"qq", "QQ"}, {"irc", "IRC"}, {"skype", "Skype"}, {"jabber", "Jabber"}, {"twitter", "Twitter"},
        {"linkedin", "LinkedIn"}, {"facebook", "Facebook"}, {"mastodon", "Mastodon"}, {"gadugadu", "Gadu-Gadu"},
        {"google-talk", "Google Talk"}, {"yahoo", "Yahoo"}, {"matrix", "Matrix"}, {"groupwise", "GroupWise"},
        {"skype-username", "Skype"}, {"mainphone", "Main"}, {"workfax", "Work fax"}, {"homefax", "Home fax"},
    };
    auto it = kLabels.find(ToLowerAscii(label));
    return it != kLabels.end() ? it->second : Capitalize(label);
}

std::string LabelFor(const std::vector<std::string>& types, const std::string& label, const std::string& fallback)
{
    if (!label.empty()) return NiceLabel(label);
    std::vector<std::string> words;
    for (const auto& t : types)
        if (!(t == "voice" && types.size() > 1)) words.push_back(TypeWord(t));
    if (words.empty()) return fallback;
    std::string s;
    for (const auto& w : words) s += (s.empty() ? "" : " \xC2\xB7 ") + w;
    return s;
}

void AddLabeled(std::vector<Field>& fields, const std::vector<Labeled>& items, const std::string& fallback)
{
    for (const auto& l : items) {
        std::vector<Span> spans;
        spans.push_back(l.uri.empty() || !IsSafeHref(l.uri) ? Text(l.value) : Link(l.value, l.uri));
        if (l.pref == 1 && items.size() > 1) spans.push_back(Text("  preferred", Span::Style::Muted));
        fields.push_back(FieldOf(LabelFor(l.types, l.label, fallback), {LineOf(std::move(spans))}));
    }
}

std::string PartialDateText(const PartialDate& d, const Environment& env, bool withAge);

// Custom dates (X-ABDATE) arrive normalized as YYYY-MM-DD or --MM-DD; they
// are shown like the birthday. Anything else is shown as it is.
std::string CustomDateText(const std::string& v, const Environment& env)
{
    auto digits = [&v](size_t at, size_t n) {
        int r = 0;
        for (size_t i = at; i < at + n; ++i) {
            if (i >= v.size() || !std::isdigit(static_cast<unsigned char>(v[i]))) return -1;
            r = r * 10 + (v[i] - '0');
        }
        return r;
    };
    PartialDate d;
    if (v.size() == 10 && v[4] == '-' && v[7] == '-') d.year = digits(0, 4), d.month = digits(5, 2), d.day = digits(8, 2);
    else if (v.size() == 7 && v[0] == '-' && v[1] == '-' && v[4] == '-') d.month = digits(2, 2), d.day = digits(5, 2);
    else return v;
    if (d.year < 0 || d.month < 1 || d.month > 12 || d.day < 1 || d.day > 31) return v;
    d.valid = true;
    return PartialDateText(d, env, false);
}

std::string PartialDateText(const PartialDate& d, const Environment& env, bool withAge)
{
    if (!d.valid) return "";
    if (!d.text.empty()) return d.text;
    std::string s;
    if (d.year > 0 && d.month > 0 && d.day > 0) {
        s = env.formatDate ? env.formatDate(d.year, d.month, d.day) : DefaultFormatDate(d.year, d.month, d.day);
        if (withAge && env.nowUtc != 0) {
            const CivilTime now = FromEpoch(env.nowUtc);
            int age = now.year - d.year - ((now.month < d.month || (now.month == d.month && now.day < d.day)) ? 1 : 0);
            if (age >= 0 && age < 150) s += " (age " + std::to_string(age) + ")";
        }
    } else if (env.iso && (d.month > 0 || d.day > 0)) {
        // ISO 8601 / RFC 6350 reduced forms: --MM-DD, YYYY-MM, ---DD.
        char buf[16];
        if (d.month > 0 && d.day > 0) std::snprintf(buf, sizeof buf, "--%02d-%02d", d.month, d.day);
        else if (d.year > 0 && d.month > 0) std::snprintf(buf, sizeof buf, "%04d-%02d", d.year, d.month);
        else if (d.month > 0) std::snprintf(buf, sizeof buf, "--%02d", d.month);
        else std::snprintf(buf, sizeof buf, "---%02d", d.day);
        s = buf;
    } else if (d.month > 0 && d.day > 0) {
        s = std::to_string(d.day) + " " + MonthName(d.month);
    } else if (d.year > 0 && d.month > 0) {
        s = std::string(MonthName(d.month)) + " " + std::to_string(d.year);
    } else if (d.year > 0) {
        s = std::to_string(d.year);
    } else if (d.day > 0) {
        s = "day " + std::to_string(d.day);
    }
    if (d.hasTime) s += (env.iso ? " " : ", ") + (env.formatTime ? env.formatTime(d.hour, d.minute, 0) : DefaultFormatTime(d.hour, d.minute, 0));
    return s;
}

std::vector<Line> AddressLines(const Address& a)
{
    std::string text;
    auto add = [&](const std::string& s) {
        if (!Trim(s).empty()) text += (text.empty() ? "" : "\n") + s;
    };
    add(a.extended);
    add(a.street);
    if (!a.poBox.empty()) add("P.O. Box " + a.poBox);
    std::string cityLine = a.postalCode;
    if (!a.locality.empty()) cityLine += (cityLine.empty() ? "" : " ") + a.locality;
    add(cityLine);
    add(a.region);
    add(a.country);
    if (text.empty()) text = a.formatted;
    std::vector<Line> lines = RichText(text);
    if (!a.geo.empty()) {
        double lat = 0, lon = 0;
        std::string g = a.geo;
        if (StartsWithIgnoreCase(g, "geo:")) g = g.substr(4);
        const size_t comma = g.find(',');
        if (comma != std::string::npos) {
            char* e1 = nullptr;
            char* e2 = nullptr;
            const std::string la = g.substr(0, comma), lo = g.substr(comma + 1);
            lat = std::strtod(la.c_str(), &e1);
            lon = std::strtod(lo.c_str(), &e2);
            if (e1 && !*e1 && e2 && (!*e2 || *e2 == ';') && std::fabs(lat) <= 90 && std::fabs(lon) <= 180) lines.push_back(MapLine(lat, lon));
        }
    }
    return lines;
}

// UID -> (anchor, name) of the contacts in the same file, so that group
// members and related people link to their cards.
using UidIndex = std::map<std::string, std::pair<std::string, std::string>>;

std::string UidKey(std::string v)
{
    v = ToLowerAscii(Trim(v));
    if (v.rfind("urn:uuid:", 0) == 0) v = v.substr(9);
    return v;
}

// A bare UID (the urn:uuid: prefix is already gone) says nothing to a reader.
bool LooksLikeUuid(const std::string& v)
{
    if (v.size() != 36) return false;
    for (size_t i = 0; i < v.size(); ++i) {
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? v[i] != '-' : !std::isxdigit(static_cast<unsigned char>(v[i]))) return false;
    }
    return true;
}

Span PersonRef(const Labeled& l, const UidIndex& uids)
{
    auto it = uids.find(UidKey(l.value));
    if (it != uids.end()) return Link(it->second.second, "#" + it->second.first);
    if (l.uri.empty() && LooksLikeUuid(l.value))
        return Text("a contact not in this file (" + l.value.substr(0, 8) + "\xE2\x80\xA6)", Span::Style::Muted);
    return l.uri.empty() ? Text(l.value) : Link(l.value, l.uri);
}

Card ContactCard(const Contact& c, const Environment& env, size_t index, const UidIndex& uids)
{
    Card card;
    card.kind = Card::Kind::Contact;
    card.anchor = "contact" + std::to_string(index);
    card.title = c.DisplayName();
    card.initials = c.Initials();
    const Media& pic = c.photo.Embedded() ? c.photo : c.logo;
    if (pic.Embedded() && !pic.mime.empty()) card.pictureDataUri = "data:" + pic.mime + ";base64," + EncodeBase64(pic.data);

    std::string job;
    for (const auto& t : c.titles) job += (job.empty() ? "" : ", ") + t;
    for (const auto& r : c.roles) job += (job.empty() ? "" : ", ") + r;
    if (!job.empty()) card.subtitles.push_back(job);
    if (!c.organization.empty()) {
        std::string org;
        for (const auto& o : c.organization) if (!o.empty()) org += (org.empty() ? "" : " \xC2\xB7 ") + o;
        if (!org.empty() && org != card.title) card.subtitles.push_back(org);
    }
    if (!c.nicknames.empty()) {
        std::string n;
        for (const auto& x : c.nicknames) n += (n.empty() ? "" : ", ") + ("\xE2\x80\x9C" + x + "\xE2\x80\x9D");
        card.subtitles.push_back(n);
    }
    for (const auto& alt : c.alternativeNames) card.subtitles.push_back("also " + alt);
    if (!c.phoneticGiven.empty() || !c.phoneticFamily.empty())
        card.subtitles.push_back("pronounced " + Trim(c.phoneticGiven + " " + c.phoneticFamily));

    if (c.kind == "group") card.badges.push_back({"Group", Tone::Info});
    else if (c.kind == "org") card.badges.push_back({"Organization", Tone::Info});
    else if (c.kind == "location") card.badges.push_back({"Location", Tone::Info});
    else if (!c.kind.empty() && c.kind != "individual") card.badges.push_back({Capitalize(c.kind), Tone::Info});
    for (const auto& cat : c.categories) card.badges.push_back({cat, Tone::Neutral});

    auto& f = card.fields;
    AddLabeled(f, c.phones, "Phone");
    AddLabeled(f, c.emails, "E-mail");
    for (const auto& a : c.addresses) {
        std::string label = LabelFor(a.types, a.label, "Address");
        if (label != "Address") label += " address";
        Field fl = FieldOf(label, AddressLines(a), true);
        if (a.pref == 1 && c.addresses.size() > 1) fl.lines.push_back(LineOf({Text("preferred", Span::Style::Muted)}));
        f.push_back(std::move(fl));
    }
    AddLabeled(f, c.urls, "Website");
    for (const auto& im : c.ims) {
        std::vector<Span> spans{Text(im.value)};
        f.push_back(FieldOf(im.label.empty() ? "Messaging" : NiceLabel(im.label), {LineOf(std::move(spans))}));
    }
    for (const auto& sp : c.socialProfiles) {
        std::vector<Span> spans{sp.uri.empty() ? Text(sp.value) : Link(sp.value, sp.uri)};
        f.push_back(FieldOf(sp.label.empty() ? "Profile" : NiceLabel(sp.label), {LineOf(std::move(spans))}));
    }
    if (c.birthday.valid) f.push_back(TextField("Birthday", PartialDateText(c.birthday, env, !c.deathDate.valid)));
    if (!c.birthPlace.empty()) f.push_back(TextField("Place of birth", c.birthPlace));
    if (c.anniversary.valid) f.push_back(TextField("Anniversary", PartialDateText(c.anniversary, env, false)));
    if (c.deathDate.valid) f.push_back(TextField("Died", PartialDateText(c.deathDate, env, false)));
    if (!c.deathPlace.empty()) f.push_back(TextField("Place of death", c.deathPlace));
    for (const auto& d : c.dates)
        f.push_back(TextField(d.label.empty() ? "Date" : Capitalize(d.label), CustomDateText(d.value, env)));
    if (!c.gender.empty()) f.push_back(TextField("Gender", c.gender));
    if (!c.pronouns.empty()) f.push_back(TextField("Pronouns", c.pronouns));
    for (const auto& r : c.related) {
        std::vector<Span> spans{PersonRef(r, uids)};
        f.push_back(FieldOf(r.label.empty() ? "Related" : Capitalize(r.label), {LineOf(std::move(spans))}));
    }
    if (!c.members.empty()) {
        Field m;
        m.label = "Members";
        for (const auto& x : c.members) m.lines.push_back(LineOf({PersonRef(x, uids)}));
        f.push_back(std::move(m));
    }
    if (!c.languages.empty()) {
        std::string s;
        for (const auto& l : c.languages) s += (s.empty() ? "" : ", ") + l.value;
        f.push_back(TextField("Languages", s));
    }
    if (!c.timeZone.empty()) f.push_back(TextField("Time zone", c.timeZone));
    if (c.hasGeo) f.push_back(FieldOf("Location", {MapLine(c.latitude, c.longitude)}));
    for (const auto& cu : c.calendarUris) f.push_back(FieldOf(Capitalize(cu.label), {LineOf({cu.uri.empty() ? Text(cu.value) : Link(cu.value, cu.uri)})}));

    if (!c.notes.empty()) {
        Section s;
        s.heading = "Notes";
        for (const auto& n : c.notes) s.fields.push_back(FieldOf("", RichText(n), true));
        card.sections.push_back(std::move(s));
    }

    Section d;
    d.heading = "Details";
    d.collapsed = true;
    if (!c.version.empty()) d.fields.push_back(TextField("vCard version", c.version));
    if (!c.uid.empty()) d.fields.push_back(FieldOf("UID", {LineOf({Text(c.uid, Span::Style::Code)})}));
    if (!c.rev.empty()) d.fields.push_back(TextField("Revision", c.rev));
    if (!c.prodid.empty()) d.fields.push_back(TextField("Written by", c.prodid));
    if (!c.mailer.empty()) d.fields.push_back(TextField("Mailer", c.mailer));
    if (!c.source.empty()) d.fields.push_back(FieldOf("Source", {LineOf({Link(c.source, c.source)})}));
    if (!c.sortString.empty()) d.fields.push_back(TextField("Sort as", c.sortString));
    if (!c.classification.empty()) d.fields.push_back(TextField("Class", c.classification));
    if (!c.photo.uri.empty()) d.fields.push_back(FieldOf("Photo (not loaded)", {LineOf({Text(c.photo.uri, Span::Style::Code)})}));
    if (!c.logo.uri.empty()) d.fields.push_back(FieldOf("Logo (not loaded)", {LineOf({Text(c.logo.uri, Span::Style::Code)})}));
    if (c.photo.Embedded() && c.logo.Embedded()) d.fields.push_back(TextField("Logo", "embedded, " + std::to_string(c.logo.data.size()) + " bytes (the photo is shown)"));
    if (c.sound.Embedded()) d.fields.push_back(TextField("Sound", "embedded, " + std::to_string(c.sound.data.size()) + " bytes"));
    else if (!c.sound.uri.empty()) d.fields.push_back(FieldOf("Sound", {LineOf({Text(c.sound.uri, Span::Style::Code)})}));
    for (const auto& k : c.keys) d.fields.push_back(FieldOf("Key", {LineOf({k.uri.empty() ? Text(k.value) : Link(k.value, k.uri)})}));
    for (const auto& o : c.other) d.fields.push_back(FieldOf(o.first, RichText(o.second), true));
    if (!d.fields.empty()) card.sections.push_back(std::move(d));
    return card;
}

std::string SizeText(size_t n)
{
    return n < 1024 ? std::to_string(n) + " bytes" : std::to_string((n + 1023) / 1024) + " KB";
}

// The e-mail an invitation arrived in: who sent it to whom, when, and
// which of its parts the cards below come from.
Card MessageCard(const Message& m, const Environment& env)
{
    Card card;
    card.kind = Card::Kind::Message;
    card.anchor = "message";
    card.title = m.subject.empty() ? "(no subject)" : m.subject;
    card.subtitles.push_back("E-mail message");
    auto& f = card.fields;
    if (!m.from.empty()) f.push_back(TextField("From", m.from));
    if (!m.sender.empty() && m.sender != m.from) f.push_back(TextField("Sent by", m.sender));
    if (!m.replyTo.empty() && m.replyTo != m.from) f.push_back(TextField("Reply to", m.replyTo));
    if (!m.to.empty()) f.push_back(TextField("To", m.to));
    if (!m.cc.empty()) f.push_back(TextField("Cc", m.cc));
    static const Calendar kNoCalendar;
    // In the reader's time; the UTC line InstantText would add says nothing here.
    const TimeText date{m.date.IsValid() ? InstantText(m.date, kNoCalendar, env).primary : m.dateText, {}};
    AddTimeField(f, "Date", date);

    Field parts;
    parts.label = "Contains";
    for (const auto& p : m.parts) {
        std::vector<Span> spans;
        spans.push_back(Text(p.fileName.empty() ? p.contentType : p.fileName, Span::Style::Strong));
        std::string info = p.fileName.empty() ? std::string() : p.contentType + ", ";
        if (!p.method.empty()) info += "method " + p.method + ", ";
        info += SizeText(p.size);
        spans.push_back(Text("  (" + info + ")", Span::Style::Muted));
        parts.lines.push_back(LineOf(std::move(spans)));
    }
    if (m.otherAttachments)
        parts.lines.push_back(LineOf({Text(std::to_string(m.otherAttachments) +
                                               (m.otherAttachments == 1 ? " other attachment" : " other attachments") +
                                               ", not shown",
                                           Span::Style::Muted)}));
    if (!parts.lines.empty()) f.push_back(std::move(parts));
    return card;
}

}  // namespace

View BuildView(const Document& doc, const Environment& env)
{
    View v;
    v.warnings = doc.warnings;
    if (doc.isMessage) {
        v.cards.push_back(MessageCard(doc.message, env));
        if (doc.Empty())
            v.banners.push_back({"No calendar or contact data",
                                 "This e-mail message carries no invitation, event, task or contact card.", Tone::Info});
    }
    size_t itemIndex = 0;
    size_t events = 0, todos = 0, journals = 0, fb = 0;
    size_t expandedSeries = 0;
    long dayBudget = kDocumentDayBudget;
    for (const auto& cal : doc.calendars) {
        for (auto& b : MethodBanners(cal)) v.banners.push_back(std::move(b));
        if (!cal.name.empty() && v.heading.empty()) v.heading = cal.name;
        if (!cal.description.empty() && v.subheading.empty()) v.subheading = cal.description;
        Overrides overrides;
        for (size_t j = 0; j < cal.items.size(); ++j)
            if (cal.items[j].recurrenceId.IsValid() && !cal.items[j].uid.empty())
                overrides[cal.items[j].uid].push_back({&cal.items[j], itemIndex + j + 1});
        for (const auto& it : cal.items) {
            const bool recurring = !it.rrules.empty() || !it.rdates.empty();
            v.cards.push_back(ItemCard(it, cal, env, ++itemIndex, overrides,
                                     recurring && expandedSeries < kExpandedSeries ? &dayBudget : nullptr));
            if (recurring) ++expandedSeries;
            switch (it.kind) {
                case Item::Kind::Event: ++events; break;
                case Item::Kind::Todo: ++todos; break;
                case Item::Kind::Journal: ++journals; break;
                case Item::Kind::FreeBusy: ++fb; break;
            }
        }
        if (!cal.prodid.empty()) v.details.push_back(TextField("Written by", cal.prodid));
        if (!cal.method.empty()) v.details.push_back(TextField("iTIP method", cal.method));
        if (!cal.calscale.empty() && cal.calscale != "GREGORIAN") v.details.push_back(TextField("Calendar scale", cal.calscale));
        if (!cal.defaultTimeZone.empty()) v.details.push_back(TextField("Calendar time zone", cal.defaultTimeZone));
        if (!cal.refreshInterval.empty()) v.details.push_back(TextField("Refresh interval", cal.refreshInterval));
        if (!cal.sourceUrl.empty()) v.details.push_back(FieldOf("Source", {LineOf({Link(cal.sourceUrl, cal.sourceUrl)})}));
        if (!cal.color.empty()) v.details.push_back(TextField("Calendar color", cal.color));
        if (!cal.timeZones.empty()) {
            std::string z;
            for (const auto& tz : cal.timeZones) z += (z.empty() ? "" : ", ") + tz.tzid;
            v.details.push_back(TextField("Time zones defined", z));
        }
        if (cal.vcalendar10 && cal.hasLegacyOffset)
            v.details.push_back(TextField("Time zone (TZ)", "UTC" + std::string(cal.legacyOffset < 0 ? "-" : "+") +
                                          DefaultFormatTime(std::abs(cal.legacyOffset) / 3600, std::abs(cal.legacyOffset) % 3600 / 60, 0)));
        for (const auto& o : cal.other) v.details.push_back(FieldOf(o.first, RichText(o.second), true));
    }
    if (!doc.calendars.empty() && v.heading.empty() && itemIndex > 1) v.heading = "Calendar";
    if (itemIndex > 1 || (!v.heading.empty() && itemIndex > 0)) {
        std::vector<std::string> parts;
        auto count = [&](size_t n, const char* one, const char* many) {
            if (n) parts.push_back(std::to_string(n) + " " + (n == 1 ? one : many));
        };
        count(events, "event", "events");
        count(todos, "task", "tasks");
        count(journals, "journal entry", "journal entries");
        count(fb, "free/busy block", "free/busy blocks");
        std::string s;
        for (const auto& p : parts) s += (s.empty() ? "" : " \xC2\xB7 ") + p;
        v.subheading = v.subheading.empty() ? s : s + "\n" + v.subheading;
    }

    UidIndex uids;
    for (size_t i = 0; i < doc.contacts.size(); ++i)
        if (!doc.contacts[i].uid.empty())
            uids[UidKey(doc.contacts[i].uid)] = {"contact" + std::to_string(i + 1), doc.contacts[i].DisplayName()};
    size_t contactIndex = 0;
    for (const auto& c : doc.contacts) v.cards.push_back(ContactCard(c, env, ++contactIndex, uids));
    if (doc.contacts.size() > 1) {
        if (v.heading.empty()) v.heading = std::to_string(doc.contacts.size()) + " contacts";
        if (doc.contacts.size() >= 8)
            for (size_t i = 0; i < doc.contacts.size(); ++i)
                v.index.emplace_back("contact" + std::to_string(i + 1), doc.contacts[i].DisplayName());
    }
    v.details.insert(v.details.begin(), TextField("Format", doc.format));
    if (doc.isMessage && !doc.message.messageId.empty())
        v.details.insert(v.details.begin() + 1, TextField("Message-ID", doc.message.messageId));
    return v;
}

}  // namespace calcard
