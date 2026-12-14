// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Every file under examples/ must parse without a single warning and render
// safely; a few carry expectations about what they demonstrate.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

#include "check.h"
#include "document.h"
#include "view.h"

using namespace calcard;
namespace fs = std::filesystem;

namespace {

std::map<std::string, std::string> LoadExamples()
{
    std::map<std::string, std::string> files;
    for (const auto& e : fs::recursive_directory_iterator(TCCV_EXAMPLES_DIR)) {
        if (!e.is_regular_file()) continue;
        const std::string ext = e.path().extension().string();
        if (ext != ".ics" && ext != ".ifb" && ext != ".vcs" && ext != ".vcf" && ext != ".eml" &&
            ext != ".emlx")
            continue;
        std::ifstream in(e.path(), std::ios::binary);
        files[fs::relative(e.path(), TCCV_EXAMPLES_DIR).generic_string()] =
            std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    return files;
}

Environment Env()
{
    Environment env = PortableEnvironment();
    env.toViewerLocal = [](int64_t utc, CivilTime& local) {
        local = FromEpoch(utc + 3600);
        return true;
    };
    return env;
}

Document Load(const std::string& name)
{
    static const auto files = LoadExamples();
    auto it = files.find(name);
    if (it == files.end()) {
        check::Fail(__FILE__, __LINE__, "missing example " + name);
        return Document{};
    }
    ParseOptions o;
    o.legacyCharset = Charset::Windows1250;
    return ParseDocument(it->second, o);
}

}  // namespace

TEST(AllExamplesParseCleanly)
{
    const auto files = LoadExamples();
    CHECK(files.size() >= 20);
    for (const auto& [name, bytes] : files) {
        ParseOptions o;
        o.legacyCharset = Charset::Windows1250;
        const Document d = ParseDocument(bytes, o);
        if (!d.warnings.empty()) check::Fail(__FILE__, __LINE__, name + ": " + d.warnings.front());
        if (d.Empty()) check::Fail(__FILE__, __LINE__, name + " is empty");
        const std::string html = RenderHtml(d, Env(), RenderOptions{});
        if (html.find("<script") != std::string::npos) check::Fail(__FILE__, __LINE__, name + " renders a script tag");
        if (html.find("\xEF\xBF\xBD") != std::string::npos) check::Fail(__FILE__, __LINE__, name + " has U+FFFD");
        for (size_t at = html.find("href=\""); at != std::string::npos; at = html.find("href=\"", at + 1)) {
            const std::string href = html.substr(at + 6, html.find('"', at + 6) - at - 6);
            const bool ok = href[0] == '#' || href.rfind("https://", 0) == 0 || href.rfind("http://", 0) == 0 ||
                            href.rfind("mailto:", 0) == 0 || href.rfind("tel:", 0) == 0;
            if (!ok) check::Fail(__FILE__, __LINE__, name + ": unexpected link " + href);
        }
    }
}

TEST(ExampleInvitation)
{
    const Document d = Load("icalendar/01-meeting-invitation.ics");
    CHECK_EQ(d.calendars.at(0).items.at(0).attendees.size(), size_t(11));
    CHECK_EQ(d.calendars.at(0).items.at(0).alarms.size(), size_t(3));
    const std::string text = RenderText(d, Env());
    CHECK_CONTAINS(text, "*** Invitation");
    CHECK_CONTAINS(text, "Tue, 16 Mar 2027, 14:00\xE2\x80\x93" "15:30 (1 h 30 min)");
    CHECK_CONTAINS(text, "C:\\Projects\\Lighthouse");
    CHECK_CONTAINS(text, "agenda.txt  (text/plain, 64 bytes, embedded in the file)");
}

TEST(ExampleRecurrence)
{
    const std::string text = RenderText(Load("icalendar/08-recurring-series.ics"), Env());
    CHECK_CONTAINS(text, "Weekly on Monday, Wednesday and Friday, until Fri, 31 Dec 2027");
    CHECK_CONTAINS(text, "Except on: Mon, 29 Mar 2027, 08:15; Fri, 2 Apr 2027, 08:15");
    CHECK_CONTAINS(text, "This changes the occurrence on Wed, 13 Jan 2027, 09:15");
    // The series listed date by date: 52 weeks x 3 days, one RDATE added,
    // two EXDATEs taken away, the moved occurrence linked to its card.
    CHECK_CONTAINS(text, "Dates - 155 occurrences, the first 30 shown");
    CHECK_CONTAINS(text, "Wed, 13 Jan 2027, 09:15  \xE2\x86\x92 moved to Tue, 12 Jan 2027, 11:00");
    CHECK_CONTAINS(text, "Fri, 12 Mar 2027, 09:15\n    \xE2\x80\xA6");
    const std::string html = RenderHtml(Load("icalendar/08-recurring-series.ics"), Env(), RenderOptions{});
    CHECK_CONTAINS(html, "<a href=\"#item2\">moved to Tue, 12 Jan 2027, 11:00</a>");
    CHECK_CONTAINS(text, "Monthly on the last weekday");
}

TEST(ExampleInternationalText)
{
    const Document d = Load("icalendar/14-international-text.ics");
    const Item& e = d.calendars.at(0).items.at(0);
    CHECK_EQ(e.summary, std::string("Porada v Horním Příkladově – žluťoučký kůň úpěl ďábelské ódy 🐴"));
    CHECK_EQ(e.organizer.name, std::string("Příkladová, Žofie"));
    CHECK_EQ(e.attendees.at(1).name, std::string("Kateřina \"Katka\" Vzorová"));
    CHECK_EQ(e.categories.size(), size_t(3));
}

TEST(ExampleLegacyCharsets)
{
    const Document v = Load("vcalendar/02-legacy-8bit-charset.vcs");
    CHECK_EQ(v.calendars.at(0).items.at(0).summary, std::string("Schůzka výboru zahrádkářů"));
    CHECK_EQ(v.calendars.at(0).items.at(0).location, std::string("Klubovna, Ukázková 3, Dolní Příkladov"));
    const Document c = Load("vcard/01-vcard-2.1.vcf");
    CHECK_EQ(c.contacts.at(0).DisplayName(), std::string("Ing. Žofie Příkladová"));
    CHECK(c.contacts.at(0).photo.mime == "image/jpeg");
    CHECK(c.contacts.at(1).photo.mime == "image/gif");
    CHECK_EQ(c.contacts.at(0).addresses.at(0).locality, std::string("Horní Příkladov"));
    const Document u = Load("vcard/05-utf16-export.vcf");
    CHECK_EQ(u.contacts.at(0).DisplayName(), std::string("Šárka Ukázková"));
}

TEST(ExampleVCardVersions)
{
    const Document c3 = Load("vcard/02-vcard-3.0.vcf");
    CHECK_EQ(c3.contacts.size(), size_t(3));
    CHECK_EQ(c3.contacts.at(0).phones.at(4).label, std::string("Holiday cottage"));
    CHECK_CONTAINS(RenderText(c3, Env()), "Joined the company: Sun, 1 Sep 2019");
    CHECK(c3.contacts.at(1).logo.mime == "image/png");
    const Document c4 = Load("vcard/03-vcard-4.0.vcf");
    CHECK_EQ(c4.contacts.size(), size_t(5));
    CHECK_EQ(c4.contacts.at(1).kind, std::string("group"));
    CHECK(c4.contacts.at(0).photo.mime == "image/png");
    const View v = BuildView(Load("vcard/04-address-book.vcf"), Env());
    CHECK_EQ(v.index.size(), size_t(12));
}

TEST(ExampleVCalendar10)
{
    const Document d = Load("vcalendar/01-vcalendar-1.0.vcs");
    const Calendar& cal = d.calendars.at(0);
    CHECK(cal.vcalendar10);
    CHECK_EQ(cal.items.size(), size_t(8));
    CHECK_EQ(cal.items.at(0).alarms.size(), size_t(4));
    CHECK_EQ(cal.items.at(0).description, std::string("Program:\n1. New colleagues\n2. Café machine budget\n3. Miscellaneous"));
}

// DateTimeFormat=iso, the plugin's default: numbers, with only the weekday
// in words, and a UTC offset only where the zone is not the reader's.
TEST(ExamplesInIsoDates)
{
    Environment env = Env();
    IsoDates(env);
    const std::string reply = RenderText(Load("icalendar/02-invitation-reply.ics"), env);
    CHECK_CONTAINS(reply, "When:      Tue 2027-03-16 14:00\xE2\x80\x93" "15:30 (1 h 30 min)\n");
    CHECK_CONTAINS(reply, "Tue 2027-03-16 13:00\xE2\x80\x93" "14:30 +00:00\n");
    const std::string series = RenderText(Load("icalendar/08-recurring-series.ics"), env);
    CHECK_CONTAINS(series, "until Fri 2027-12-31");
    CHECK_CONTAINS(series, "Wed 2027-01-13 09:15  \xE2\x86\x92 moved to Tue 2027-01-12 11:00\n");
    CHECK_CONTAINS(series, "When:    Fri 2027-01-29 (all day)");
    const std::string card = RenderText(Load("vcard/03-vcard-4.0.vcf"), env);
    CHECK_CONTAINS(card, "Birthday:              --04-12");
    CHECK_CONTAINS(card, "Anniversary:           Sat 2009-08-08 14:30");
    CHECK_CONTAINS(card, "circa 1800");   // free text stays as written
    const std::string v3 = RenderText(Load("vcard/02-vcard-3.0.vcf"), env);
    CHECK_CONTAINS(v3, "Birthday:           Wed 1984-02-29");
}

TEST(ExampleEmails)
{
    const Document inv = Load("email/01-invitation.eml");
    CHECK(inv.isMessage);
    CHECK_EQ(inv.calendars.size(), size_t(1));        // sent twice, shown once
    CHECK_EQ(inv.message.parts.size(), size_t(1));
    std::string text = RenderText(inv, Env());
    CHECK_CONTAINS(text, "Invitation: Quarterly planning \xE2\x80\x93 Project Lighthouse\n  E-mail message");
    CHECK_CONTAINS(text, "Date:     Wed, 10 Feb 2027, 09:30:12\n");
    CHECK_CONTAINS(text, "Contains: text/calendar  (method REQUEST, 4 KB)");
    CHECK_CONTAINS(text, "*** Invitation: Alice Example");

    text = RenderText(Load("email/02-reply.eml"), Env());
    CHECK_CONTAINS(text, "From:     \"Sample, Bob\" <bob@example.com>");
    CHECK_CONTAINS(text, "Bob Sample bob@example.com  accepted");

    const Document fwd = Load("email/03-forwarded-cancellation.eml");
    CHECK_EQ(fwd.calendars.size(), size_t(2));
    CHECK_EQ(fwd.message.otherAttachments, size_t(1));
    text = RenderText(fwd, Env());
    CHECK_CONTAINS(text, "Fwd: Cancelled: Team lunch, n\xC3\xA1hradn\xC3\xAD term\xC3\xADn");
    CHECK_CONTAINS(text, "porada-t\xC3\xBDmu.ics  (text/calendar, 413 bytes)");
    CHECK_CONTAINS(text, "Porada t\xC3\xBDmu \xE2\x80\x93 n\xC3\xA1hradn\xC3\xAD term\xC3\xADn");
    CHECK_CONTAINS(text, "1 other attachment, not shown");
    CHECK_CONTAINS(text, "[Cancelled]");

    const Document card = Load("email/04-contact-card.eml");
    CHECK_EQ(card.contacts.size(), size_t(3));
    CHECK(card.FirstPicture() != nullptr);
    text = RenderText(card, Env());
    CHECK_CONTAINS(text, "Date:     Fri, 12 Feb 2027, 22:40\n");
    CHECK_CONTAINS(text, "Alice Example.vcf  (text/vcard, 5 KB)");
    const std::string html = RenderHtml(card, Env(), RenderOptions{});
    CHECK_CONTAINS(html, "<article class=\"card kind-message\" id=\"message\">");

    // Apple Mail's .emlx: the property list after the message is not part of it.
    const Document apple = Load("email/05-apple-mail.emlx");
    CHECK(apple.isMessage);
    CHECK_EQ(apple.calendars.size(), size_t(1));
    text = RenderText(apple, Env());
    CHECK_CONTAINS(text, "*** Counter-proposal: Carol Placeholder");
    CHECK_CONTAINS(text, "Contains: counter.ics  (text/calendar, method COUNTER, 562 bytes)");
    CHECK(text.find("plist") == std::string::npos);
}
