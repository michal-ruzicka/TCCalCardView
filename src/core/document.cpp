// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "document.h"

#include <set>

namespace calcard {

bool Document::Empty() const
{
    if (!contacts.empty()) return false;
    for (const auto& c : calendars)
        if (!c.items.empty()) return false;
    return true;
}

const Media* Document::FirstPicture() const
{
    for (const auto& c : contacts) {
        if (c.photo.Embedded() && !c.photo.mime.empty()) return &c.photo;
        if (c.logo.Embedded() && !c.logo.mime.empty()) return &c.logo;
    }
    return nullptr;
}

namespace {

void ParseInto(Document& doc, std::string_view bytes, const ParseOptions& options, const std::string& label)
{
    ParseResult pr = ParseContentLines(bytes, options);
    std::vector<Calendar> calendars = CalendarsFromComponents(pr.roots, pr.warnings);
    std::vector<Contact> contacts = ContactsFromComponents(pr.roots, pr.warnings);
    for (auto& w : pr.warnings) doc.warnings.push_back(label.empty() ? std::move(w) : label + ": " + w);
    for (auto& c : calendars) doc.calendars.push_back(std::move(c));
    for (auto& c : contacts) doc.contacts.push_back(std::move(c));
}

}  // namespace

Document ParseDocument(std::string_view fileBytes, const ParseOptions& options)
{
    Document doc;
    if (LooksLikeMessage(fileBytes)) {
        doc.isMessage = true;
        doc.message = ParseMessage(fileBytes, options);
        doc.warnings = doc.message.warnings;
        for (const auto& part : doc.message.parts) {
            // The part's charset is what undeclared 8-bit text is in.
            ParseOptions o = options;
            const Charset cs = CharsetFromName(part.charset);
            if (cs != Charset::Unknown) o.legacyCharset = cs;
            ParseInto(doc, part.data, o, part.fileName.empty() ? part.contentType : part.fileName);
        }
    } else {
        ParseInto(doc, fileBytes, options, "");
    }

    // "iCalendar 2.0", "vCalendar 1.0", "vCard 3.0", or a mix in one file.
    std::set<std::string> formats;
    for (const auto& c : doc.calendars)
        formats.insert(c.vcalendar10 ? "vCalendar 1.0" : "iCalendar " + (c.version.empty() ? std::string("(no version)") : c.version));
    std::set<std::string> cardVersions;
    for (const auto& c : doc.contacts) cardVersions.insert(c.version.empty() ? "(no version)" : c.version);
    if (!cardVersions.empty()) {
        std::string s = "vCard ";
        bool first = true;
        for (const auto& v : cardVersions) { s += (first ? "" : ", ") + v; first = false; }
        formats.insert(s);
    }
    for (const auto& f : formats) doc.format += (doc.format.empty() ? "" : " + ") + f;
    if (doc.isMessage) doc.format = "E-mail message" + (doc.format.empty() ? std::string() : " with " + doc.format);
    else if (doc.format.empty()) doc.format = "unknown";
    return doc;
}

}  // namespace calcard
