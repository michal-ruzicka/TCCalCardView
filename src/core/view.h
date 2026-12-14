// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// A presentation model between the document and its renderers: what is
// shown, in which order, with which labels. Building it once keeps the HTML
// view and the plain-text fallback telling the same story.

#ifndef TCCV_CORE_VIEW_H
#define TCCV_CORE_VIEW_H

#include <string>
#include <vector>

#include "document.h"

namespace calcard {

enum class Tone { Neutral, Info, Ok, Warn, Bad };

struct Span {
    enum class Style { Normal, Strong, Muted, Code };
    std::string text;
    std::string href;      // only http(s), mailto, tel or a #fragment
    Style style = Style::Normal;
    Tone tone = Tone::Neutral;
};

struct Line {
    std::vector<Span> spans;
};

struct Field {
    std::string label;
    std::vector<Line> lines;
    bool preformatted = false;   // keep line breaks and spacing (descriptions, notes)
    bool columns = false;        // short lines that may flow into columns (dates of a series)
};

struct Badge {
    std::string text;
    Tone tone = Tone::Neutral;
};

struct Section {
    std::string heading;
    std::string summary;         // e.g. "3 accepted, 1 declined"
    std::vector<Field> fields;
    bool collapsed = false;      // rendered as a closed <details>
};

struct Card {
    enum class Kind { Event, Todo, Journal, FreeBusy, Contact, Message };
    Kind kind = Kind::Event;
    std::string anchor;          // id for in-page links
    std::string title;
    std::vector<std::string> subtitles;
    std::vector<Badge> badges;
    std::string accentColor;     // validated CSS color, or ""
    std::string pictureDataUri;  // contact photo, already validated
    std::string initials;        // avatar placeholder
    std::vector<Field> fields;
    std::vector<Section> sections;
};

struct Banner {
    std::string text;
    std::string detail;
    Tone tone = Tone::Info;
};

struct View {
    std::string heading;
    std::string subheading;
    std::vector<Banner> banners;
    std::vector<std::pair<std::string, std::string>> index;  // anchor, name (large address books)
    std::vector<Card> cards;
    std::vector<Field> details;  // file-level technical details
    std::vector<std::string> warnings;
};

View BuildView(const Document& doc, const Environment& env);

// Shared by both renderers.
bool IsSafeHref(const std::string& href);

}  // namespace calcard

#endif  // TCCV_CORE_VIEW_H
