// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "check.h"
#include "document.h"
#include "text.h"
#include "view.h"

using namespace calcard;

namespace {
Environment Env()
{
    Environment env = PortableEnvironment();
    env.toViewerLocal = [](int64_t utc, CivilTime& local) {
        local = FromEpoch(utc + 3600);
        return true;
    };
    env.nowUtc = ToEpoch({2027, 2, 10, 0, 0, 0});
    return env;
}
}  // namespace

TEST(HtmlEscapesEverything)
{
    const Document d = ParseDocument(
        "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nSUMMARY:<script>alert(1)</script>\r\n"
        "LOCATION:\"><img src=x onerror=alert(1)>\r\nURL:javascript:alert(1)\r\nCOLOR:red;background:url(x)\r\n"
        "DESCRIPTION:see https://example.com/a?b=1&c=<2> and javascript:alert(1)\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
    const std::string html = RenderHtml(d, Env(), RenderOptions{});
    CHECK_NOT_CONTAINS(html, "<script");
    CHECK_NOT_CONTAINS(html, "<img src=x");
    CHECK_NOT_CONTAINS(html, "href=\"javascript");
    CHECK_NOT_CONTAINS(html, "url(x)");
    CHECK_CONTAINS(html, "&lt;script&gt;alert(1)&lt;/script&gt;");
    CHECK_CONTAINS(html, "href=\"https://example.com/a?b=1&amp;c=\"");
    CHECK_CONTAINS(html, "Content-Security-Policy");
    CHECK_CONTAINS(html, "default-src 'none'");
}

TEST(BidiControlsAreRemoved)
{
    // U+202E (RLO) would show "invoice<RLO>fdp.exe" as "invoiceexe.pdf";
    // U+2067 (RLI) is one of the isolates. RLM (U+200F) is harmless and stays.
    const Document d = ParseDocument(
        "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nSUMMARY:invoice\xE2\x80\xAE" "fdp.exe\r\n"
        "LOCATION:a\xE2\x81\xA7" "b\xE2\x80\x8F" "c\r\n"
        "ATTACH:https://example.com/x\xE2\x80\xAE" "fdp.exe\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
    for (const std::string& out : {RenderHtml(d, Env(), RenderOptions{}), RenderText(d, Env())}) {
        CHECK_NOT_CONTAINS(out, "\xE2\x80\xAE");
        CHECK_NOT_CONTAINS(out, "\xE2\x81\xA7");
        CHECK_CONTAINS(out, "invoicefdp.exe");
        CHECK_CONTAINS(out, "https://example.com/xfdp.exe");
        CHECK_CONTAINS(out, "ab\xE2\x80\x8F" "c");
    }
    CHECK_EQ(StripBidiControls("\xE2\x80\xAA" "x\xE2\x81\xA9\xE2\x80\xA9" "y\xE2"), std::string("x\xE2\x80\xA9" "y\xE2"));
}

TEST(SafeHrefs)
{
    CHECK(IsSafeHref("https://example.com"));
    CHECK(IsSafeHref("MAILTO:a@example.com"));
    CHECK(IsSafeHref("tel:+15550100"));
    CHECK(IsSafeHref("#contact3"));
    CHECK(!IsSafeHref("javascript:alert(1)"));
    CHECK(!IsSafeHref("file:///C:/Windows"));
    CHECK(!IsSafeHref("data:text/html,x"));
    CHECK(!IsSafeHref("https://exa mple.com"));
    CHECK(!IsSafeHref(""));
}

TEST(ThemesAndPictures)
{
    const std::string png = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC";
    const Document d = ParseDocument("BEGIN:VCARD\r\nVERSION:3.0\r\nFN:Pic\r\nPHOTO;ENCODING=b:" + png + "\r\nEND:VCARD\r\n");
    RenderOptions o;
    o.theme = RenderOptions::Theme::Dark;
    const std::string html = RenderHtml(d, Env(), o);
    CHECK_CONTAINS(html, "class=\"theme-dark\"");
    CHECK_CONTAINS(html, "src=\"data:image/png;base64,");
    CHECK(d.FirstPicture() != nullptr);
    o.theme = RenderOptions::Theme::Auto;
    CHECK_CONTAINS(RenderHtml(d, Env(), o), "class=\"theme-auto\"");
}

TEST(InvitationView)
{
    const Document d = ParseDocument(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nMETHOD:REQUEST\r\nBEGIN:VEVENT\r\nSUMMARY:Sync\r\nSEQUENCE:1\r\n"
        "DTSTART:20270301T090000Z\r\nDURATION:PT1H\r\nORGANIZER;CN=Alice:mailto:a@example.com\r\n"
        "ATTENDEE;PARTSTAT=ACCEPTED:mailto:b@example.com\r\nATTENDEE:mailto:c@example.com\r\n"
        "END:VEVENT\r\nEND:VCALENDAR\r\n");
    const View v = BuildView(d, Env());
    CHECK_EQ(v.banners.size(), size_t(1));
    CHECK_EQ(v.banners[0].text, std::string("Updated invitation"));
    const std::string text = RenderText(d, Env());
    CHECK_CONTAINS(text, "Mon, 1 Mar 2027, 10:00\xE2\x80\x93" "11:00 (1 h)");
    CHECK_CONTAINS(text, "09:00\xE2\x80\x93" "10:00 UTC");
    CHECK_CONTAINS(text, "Attendees (2) - 1 accepted, 1 no answer yet");
}

TEST(MethodBanners)
{
    auto banner = [](const char* method, const char* attendee) {
        const Document d = ParseDocument(std::string("BEGIN:VCALENDAR\r\nMETHOD:") + method +
                                         "\r\nBEGIN:VEVENT\r\nSUMMARY:x\r\n" + attendee + "END:VEVENT\r\nEND:VCALENDAR\r\n");
        const View v = BuildView(d, PortableEnvironment());
        return v.banners.empty() ? std::string() : v.banners[0].text + " / " + v.banners[0].detail;
    };
    CHECK_EQ(banner("CANCEL", ""), std::string("Cancellation / The organizer has cancelled this event."));
    CHECK_EQ(banner("REPLY", "ATTENDEE;CN=Bob;PARTSTAT=DECLINED:mailto:b@example.com\r\n"),
             std::string("Reply / Bob <b@example.com> declined."));
    CHECK_CONTAINS(banner("COUNTER", ""), "Counter-proposal");
    CHECK_CONTAINS(banner("DECLINECOUNTER", ""), "declined");
    CHECK_CONTAINS(banner("ADD", ""), "Additional occurrences");
    CHECK_CONTAINS(banner("REFRESH", ""), "latest version");
    CHECK_EQ(banner("PUBLISH", ""), std::string());
}

TEST(ContactViewLinksMembers)
{
    const Document d = ParseDocument(
        "BEGIN:VCARD\r\nVERSION:4.0\r\nUID:urn:uuid:AAA\r\nFN:Alice\r\nEND:VCARD\r\n"
        "BEGIN:VCARD\r\nVERSION:4.0\r\nKIND:group\r\nFN:Team\r\nMEMBER:urn:uuid:aaa\r\nEND:VCARD\r\n");
    const std::string html = RenderHtml(d, Env(), RenderOptions{});
    CHECK_CONTAINS(html, "<a href=\"#contact1\">Alice</a>");
    // A member that is not in the file is described, not shown as a bare UID.
    const Document other = ParseDocument(
        "BEGIN:VCARD\r\nVERSION:4.0\r\nKIND:group\r\nFN:Team\r\n"
        "MEMBER:urn:uuid:7c4b2e9a-1f3d-4a6b-8e0c-5d9f2a1b3c4d\r\nEND:VCARD\r\n");
    CHECK_CONTAINS(RenderText(other, Env()), "a contact not in this file (7c4b2e9a\xE2\x80\xA6)");
}

TEST(EmptyDocument)
{
    const Document d = ParseDocument("hello");
    CHECK(d.Empty());
    CHECK_CONTAINS(RenderText(d, Env()), "no events, tasks or contacts");
}
