// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// E-mail messages: headers, MIME structure and the calendar parts in them.

#include <string>

#include "check.h"
#include "document.h"
#include "mime.h"

using namespace calcard;

namespace {

const char* kEvent =
    "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:a@example.com\r\nDTSTAMP:20270101T000000Z\r\n"
    "DTSTART:20270102T100000Z\r\nSUMMARY:Example\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";

}  // namespace

TEST(MimeEncodedWords)
{
    CHECK_EQ(DecodeHeaderText("=?UTF-8?Q?Caf=C3=A9_au_lait?=", Charset::Windows1252), std::string("Café au lait"));
    CHECK_EQ(DecodeHeaderText("=?utf-8?B?Q2Fmw6k=?=", Charset::Windows1252), std::string("Café"));
    // White space between two encoded words disappears, around them it stays.
    CHECK_EQ(DecodeHeaderText("Re: =?UTF-8?Q?a?= =?UTF-8?Q?b?= c", Charset::Windows1252), std::string("Re: ab c"));
    CHECK_EQ(DecodeHeaderText("=?ISO-8859-2?Q?P=F8=EDklad?=", Charset::Windows1252), std::string("Příklad"));
    // RFC 2231 language tag.
    CHECK_EQ(DecodeHeaderText("=?UTF-8*en?Q?Hello?=", Charset::Windows1252), std::string("Hello"));
    // Unknown charsets, bad encodings and unfinished words stay as written.
    CHECK_EQ(DecodeHeaderText("=?x-unknown?Q?abc?=", Charset::Windows1252), std::string("=?x-unknown?Q?abc?="));
    CHECK_EQ(DecodeHeaderText("=?UTF-8?X?abc?=", Charset::Windows1252), std::string("=?UTF-8?X?abc?="));
    CHECK_EQ(DecodeHeaderText("=?UTF-8?Q?abc", Charset::Windows1252), std::string("=?UTF-8?Q?abc"));
    // Raw 8-bit text: UTF-8 if it is, the fallback otherwise.
    CHECK_EQ(DecodeHeaderText("Caf\xC3\xA9", Charset::Windows1250), std::string("Café"));
    CHECK_EQ(DecodeHeaderText("\x8A" "ef", Charset::Windows1250), std::string("Šef"));
    // Folding and control characters.
    CHECK_EQ(DecodeHeaderText(" a\r\n\t b \x01 c ", Charset::Windows1252), std::string("a b c"));
}

TEST(MimeParameters)
{
    const std::string ct = "text/calendar; charset=\"utf-8\"; method=REQUEST; name=\"in\\\"vite.ics\"";
    CHECK_EQ(MediaType(ct), std::string("text/calendar"));
    CHECK_EQ(MediaType("  Multipart/Mixed ;boundary=x"), std::string("multipart/mixed"));
    CHECK_EQ(HeaderParameter(ct, "method", Charset::UsAscii), std::string("REQUEST"));
    CHECK_EQ(HeaderParameter(ct, "name", Charset::UsAscii), std::string("in\"vite.ics"));
    CHECK_EQ(HeaderParameter(ct, "missing", Charset::UsAscii), std::string());
    // RFC 2231: charset, percent-encoding and continuations in any order.
    CHECK_EQ(HeaderParameter("attachment; filename*=UTF-8''porada-t%C3%BDmu.ics", "filename", Charset::UsAscii),
             std::string("porada-týmu.ics"));
    CHECK_EQ(HeaderParameter("attachment; filename*1=\"part.ics\"; filename*0*=UTF-8'en'%C3%A9t%C3%A9-", "filename",
                             Charset::UsAscii),
             std::string("été-part.ics"));
    // Encoded words in a quoted value, as some mail programs write them.
    CHECK_EQ(HeaderParameter("application/ics; name=\"=?UTF-8?Q?Sch=C3=BCtze.ics?=\"", "name", Charset::UsAscii),
             std::string("Schütze.ics"));
}

TEST(MimeDates)
{
    int64_t utc = 0;
    CHECK(ParseMailDate("Tue, 16 Mar 2027 14:00:00 +0100", utc));
    CHECK_EQ(utc, ToEpoch({2027, 3, 16, 13, 0, 0}));
    CHECK(ParseMailDate("16 Mar 2027 14:00 -0530 (comment)", utc));
    CHECK_EQ(utc, ToEpoch({2027, 3, 16, 19, 30, 0}));
    CHECK(ParseMailDate("Fri, 5 Mar 27 09:15:00 EST", utc));
    CHECK_EQ(utc, ToEpoch({2027, 3, 5, 14, 15, 0}));
    CHECK(ParseMailDate("Mon,  1 Mar 2027 12:02:44 GMT", utc));
    CHECK_EQ(utc, ToEpoch({2027, 3, 1, 12, 2, 44}));
    CHECK(ParseMailDate("1 Jan 99 00:00 +0000", utc));
    CHECK_EQ(utc, ToEpoch({1999, 1, 1, 0, 0, 0}));
    CHECK(!ParseMailDate("31 Feb 2027 10:00 +0000", utc));
    CHECK(!ParseMailDate("yesterday", utc));
    CHECK(!ParseMailDate("1 Foo 2027 10:00 +0000", utc));
    CHECK(!ParseMailDate("1 Jan 2027 25:00 +0000", utc));
    CHECK(!ParseMailDate("1 Jan 2027 10:00 +0099", utc));
}

TEST(MimeDetection)
{
    CHECK(LooksLikeMessage("From: a@example.com\r\nSubject: x\r\n\r\nbody"));
    CHECK(LooksLikeMessage("\xEF\xBB\xBFReturn-Path: <a@example.com>\nX-Other: 1\n\n"));
    CHECK(LooksLikeMessage("From - Mon Mar 01 12:00:00 2027\r\nX-Mozilla-Status: 0001\r\n\r\n"));
    CHECK(!LooksLikeMessage(kEvent));
    CHECK(!LooksLikeMessage("  begin:vcard\r\nVERSION:3.0\r\nEND:VCARD\r\n"));
    CHECK(!LooksLikeMessage("X-Unknown: 1\r\n\r\n"));          // no field a message has
    CHECK(!LooksLikeMessage("hello world\nFrom: a\n"));          // first line is not a field
    CHECK(!LooksLikeMessage(""));
}

TEST(MimeEmlx)
{
    const std::string msg = "From: a@example.com\n\nbody\n";
    const std::string emlx = std::to_string(msg.size()) + "      \n" + msg + "<?xml version=\"1.0\"?><plist/>\n";
    CHECK_EQ(std::string(UnwrapEmlx(emlx)), msg);
    CHECK(LooksLikeMessage(emlx));
    // A count past the end keeps what there is; CRLF after the count works.
    CHECK_EQ(std::string(UnwrapEmlx("999\r\nFrom: a\n")), std::string("From: a\n"));
    // Not an .emlx: returned as it is.
    CHECK_EQ(std::string(UnwrapEmlx("12 apples\n")), std::string("12 apples\n"));
    CHECK_EQ(std::string(UnwrapEmlx("12345")), std::string("12345"));
    CHECK_EQ(std::string(UnwrapEmlx("123456789012345\nx")), std::string("123456789012345\nx"));
    CHECK_EQ(std::string(UnwrapEmlx("BEGIN:VCALENDAR\n")), std::string("BEGIN:VCALENDAR\n"));
}

TEST(MimeStructure)
{
    // Nested multiparts, a transfer encoding, a duplicate, an unrelated
    // attachment and no close delimiter at the end.
    const std::string ev = kEvent;
    const std::string msg =
        "From: a@example.com\r\nSubject: =?UTF-8?Q?Pl=C3=A1n?=\r\nDate: Sat, 2 Jan 2027 10:00:00 +0000\r\n"
        "Content-Type: multipart/mixed; boundary=outer\r\n\r\npreamble\r\n"
        "--outer\r\nContent-Type: multipart/alternative; boundary=\"in ner\"\r\n\r\n"
        "--in ner\r\nContent-Type: text/plain\r\n\r\nhello\r\n"
        "--in ner\r\nContent-Type: text/calendar; method=publish\r\n\r\n" + ev +
        "--in ner--\r\n"
        "--outer\r\nContent-Type: application/octet-stream; name=copy.ics\r\nContent-Transfer-Encoding: base64\r\n\r\n"
        "QkVHSU46VkNBTEVOREFSDQpWRVJTSU9OOjIuMA0KQkVHSU46VkVWRU5UDQpVSUQ6YUBleGFtcGxlLmNvbQ0KRFRTVEFNUDoyMDI3MDEw"
        "MVQwMDAwMDBaDQpEVFNUQVJUOjIwMjcwMTAyVDEwMDAwMFoNClNVTU1BUlk6RXhhbXBsZQ0KRU5EOlZFVkVOVA0KRU5EOlZDQUxFTkRB"
        "Ug0K\r\n"
        "--outer\r\nContent-Type: image/png; name=x.png\r\n\r\n...\r\n"
        "--outer\r\nContent-Type: text/vcard\r\n\r\nBEGIN:VCARD\r\nVERSION:3.0\r\nFN:Erin Dummy\r\nEND:VCARD\r\n";
    const Message m = ParseMessage(msg, ParseOptions{});
    CHECK_EQ(m.subject, std::string("Plán"));
    CHECK(m.date.IsValid());
    CHECK_EQ(m.parts.size(), size_t(2));        // the base64 copy is the same invitation
    if (m.parts.size() == 2) {
        CHECK_EQ(m.parts[0].method, std::string("PUBLISH"));
        CHECK_EQ(m.parts[1].contentType, std::string("text/vcard"));
    }
    CHECK_EQ(m.otherAttachments, size_t(1));
    CHECK(m.warnings.empty());

    const Document d = ParseDocument(msg);
    CHECK(d.isMessage);
    CHECK_EQ(d.calendars.size(), size_t(1));
    CHECK_EQ(d.contacts.size(), size_t(1));
    CHECK_EQ(d.format, std::string("E-mail message with iCalendar 2.0 + vCard 3.0"));
    CHECK(!d.Empty());

    // A message without calendar data is empty (the plugin declines it).
    const Document plain = ParseDocument("From: a@example.com\r\nSubject: hi\r\n\r\nJust text.\r\n");
    CHECK(plain.isMessage && plain.Empty());
    CHECK_EQ(plain.format, std::string("E-mail message"));
    // A single-part message that is itself an invitation.
    const Document single = ParseDocument("From: a@example.com\r\nContent-Type: text/calendar\r\n\r\n" + ev);
    CHECK_EQ(single.calendars.size(), size_t(1));
}

TEST(MimeHostileInput)
{
    // A missing boundary, nesting past the limit and a flood of parts end
    // with warnings, not with a crash or a hang.
    Message m = ParseMessage("From: a\r\nContent-Type: multipart/mixed\r\n\r\n--x\r\n", ParseOptions{});
    CHECK_EQ(m.warnings.size(), size_t(1));

    std::string deep = "From: a\r\n";
    for (int i = 0; i < 40; ++i) deep += "Content-Type: message/rfc822\r\n\r\n";
    deep += "Content-Type: text/calendar\r\n\r\n" + std::string(kEvent);
    m = ParseMessage(deep, ParseOptions{});
    CHECK(m.parts.empty());
    CHECK_EQ(m.warnings.size(), size_t(1));

    std::string many = "From: a\r\nContent-Type: multipart/mixed; boundary=b\r\n\r\n";
    for (int i = 0; i < 5000; ++i) many += "--b\r\nContent-Type: text/plain\r\n\r\nx\r\n";
    m = ParseMessage(many, ParseOptions{});
    CHECK_EQ(m.warnings.size(), size_t(1));

    // Damaged base64 is reported.
    m = ParseMessage("From: a\r\nContent-Type: text/calendar\r\nContent-Transfer-Encoding: base64\r\n\r\n!!!\r\n",
                     ParseOptions{});
    CHECK_EQ(m.warnings.size(), size_t(1));
}
