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

Document ParseDocument(std::string_view fileBytes, const ParseOptions& options)
{
    Document doc;
    ParseResult pr = ParseContentLines(fileBytes, options);
    doc.warnings = std::move(pr.warnings);
    doc.calendars = CalendarsFromComponents(pr.roots, doc.warnings);
    doc.contacts = ContactsFromComponents(pr.roots, doc.warnings);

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
    if (doc.format.empty()) doc.format = "unknown";
    return doc;
}

}  // namespace calcard
