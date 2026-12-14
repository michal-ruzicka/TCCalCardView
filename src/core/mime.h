// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// E-mail messages (RFC 5322 / MIME, the .eml files of Thunderbird, Outlook
// "Save as" and most other mail programs, and Apple Mail's .emlx): finds
// the calendar and contact data a message carries, so the usual parsers
// can show it.
//
// Only what is needed for that is read: the headers shown to the reader,
// the MIME structure, and the bodies of parts that hold iCalendar,
// vCalendar or vCard data. Everything else (text, HTML, other attachments)
// is skipped without being decoded.

#ifndef TCCV_CORE_MIME_H
#define TCCV_CORE_MIME_H

#include <string>
#include <string_view>
#include <vector>

#include "contentline.h"
#include "datetime.h"

namespace calcard {

struct MessagePart {
    std::string contentType;       // lower case, "text/calendar"
    std::string fileName;          // decoded, may be empty
    std::string method;            // the iTIP method parameter of text/calendar
    std::string charset;           // the charset parameter, as written
    size_t size = 0;               // decoded bytes
    std::string data;              // transfer encoding removed; still in `charset`
};

struct Message {
    // Header values, decoded (RFC 2047) to UTF-8 and sanitized.
    std::string subject, from, sender, replyTo, to, cc, dateText, messageId;
    DateTime date;                 // Kind::Utc when the Date header parses
    std::vector<MessagePart> parts;   // calendar and contact data, duplicates removed
    size_t otherAttachments = 0;   // parts with a file name that are not shown
    std::vector<std::string> warnings;
};

// Whether `bytes` look like a mail message rather than a calendar or
// contact file: a header block with at least one of the usual fields
// (From, Date, Subject, MIME-Version, Content-Type, Received, ...), and
// not a BEGIN: line first.
bool LooksLikeMessage(std::string_view bytes);

Message ParseMessage(std::string_view bytes, const ParseOptions& options);

// --- Helpers, exposed for tests -------------------------------------------

// RFC 2047 encoded words ("=?UTF-8?Q?Caf=C3=A9?="), with raw 8-bit text
// decoded as UTF-8 or `fallback`.
std::string DecodeHeaderText(std::string_view raw, Charset fallback);

// Apple Mail's .emlx (and .partial.emlx): the message inside, without the
// byte count before it and the property list after it. Other input is
// returned unchanged.
std::string_view UnwrapEmlx(std::string_view bytes);

// RFC 5322 date ("Tue, 16 Mar 2027 14:00:00 +0100", obsolete zones and
// two-digit years included) to UTC seconds.
bool ParseMailDate(std::string_view text, int64_t& utc);

// "text/calendar; method=REQUEST; name=\"x.ics\"": the lower-case type and
// one parameter, with RFC 2231 continuations and charsets resolved.
std::string HeaderParameter(std::string_view headerValue, std::string_view name, Charset fallback);
std::string MediaType(std::string_view headerValue);

}  // namespace calcard

#endif  // TCCV_CORE_MIME_H
