// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Entry point of the core: bytes of a file in, a document model out, and
// the document rendered as HTML (for WebView2) or plain text (fallback).

#ifndef TCCV_CORE_DOCUMENT_H
#define TCCV_CORE_DOCUMENT_H

#include <string>
#include <string_view>
#include <vector>

#include "icalendar.h"
#include "mime.h"
#include "vcard.h"

namespace calcard {

struct Document {
    std::vector<Calendar> calendars;
    std::vector<Contact> contacts;
    std::vector<std::string> warnings;
    std::string format;                 // "iCalendar 2.0", "vCard 3.0", "vCard 2.1, 3.0", ...
    // Set when the file is an e-mail message (.eml): its headers and the
    // parts the calendars and contacts above came from.
    bool isMessage = false;
    Message message;

    bool Empty() const;
    // The first embedded contact photo (or logo), for thumbnails; null if none.
    const Media* FirstPicture() const;
};

// Reads a calendar or contact file, or an e-mail message carrying them.
Document ParseDocument(std::string_view fileBytes, const ParseOptions& options = {});

struct RenderOptions {
    enum class Theme { Auto, Light, Dark };
    Theme theme = Theme::Auto;          // Auto follows prefers-color-scheme
    std::string title;                  // document <title>, usually the file name
    bool showDetails = true;            // collapsible technical details
};

std::string RenderHtml(const Document& doc, const Environment& env, const RenderOptions& options);
std::string RenderText(const Document& doc, const Environment& env);

}  // namespace calcard

#endif  // TCCV_CORE_DOCUMENT_H
