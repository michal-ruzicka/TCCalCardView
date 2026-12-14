// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// The "content line" layer shared by iCalendar (RFC 5545), vCalendar 1.0 and
// vCard 2.1 / 3.0 / 4.0 (RFC 2425, RFC 6350): line unfolding, property
// names, parameters, value transfer encodings and BEGIN/END nesting.
//
// The result is a tree of components with decoded (UTF-8) but still
// *escaped* text values; the format-specific layers (vcard.cpp,
// icalendar.cpp) know which properties are compound and unescape them.

#ifndef TCCV_CORE_CONTENTLINE_H
#define TCCV_CORE_CONTENTLINE_H

#include <string>
#include <string_view>
#include <vector>

#include "text.h"

namespace calcard {

struct Param {
    std::string name;                  // upper-case
    std::vector<std::string> values;   // unquoted, RFC 6868 ^-escapes decoded
};

struct Property {
    std::string group;                 // "item1" in "item1.TEL", as written
    std::string name;                  // upper-case
    std::vector<Param> params;
    std::string value;                 // UTF-8 text, escapes still in place
    std::string binary;                // decoded bytes for ENCODING=B / BASE64
    bool isBinary = false;
    int line = 0;                      // 1-based physical line of the property

    const Param* FindParam(std::string_view name) const;
    // First value of a parameter, or "" if absent.
    std::string ParamValue(std::string_view name) const;
    // True if any TYPE value (also vCard 2.1 bare parameters such as
    // "TEL;HOME;VOICE:") equals `type`, case-insensitively. TYPE values
    // written as one comma list inside quotes are split.
    bool HasType(std::string_view type) const;
    // All TYPE values, lower-case, de-duplicated, in order of appearance.
    std::vector<std::string> Types() const;
};

struct Component {
    std::string name;                  // upper-case, e.g. VCALENDAR, VEVENT, VCARD
    std::vector<Property> props;
    std::vector<Component> children;
    int line = 0;

    const Property* Get(std::string_view name) const;
    std::vector<const Property*> GetAll(std::string_view name) const;
    // The value of the first property called `name`, or "".
    std::string Value(std::string_view name) const;
};

struct ParseOptions {
    // Charset for 8-bit text that is neither declared (CHARSET=) nor
    // well-formed UTF-8. The Windows plugin passes the system ANSI code page.
    Charset legacyCharset = Charset::Windows1252;
    // Hard limits against hostile input.
    size_t maxDepth = 16;
    size_t maxProperties = 1000000;
    size_t maxWarnings = 50;
};

struct ParseResult {
    std::vector<Component> roots;      // top-level BEGIN:...END blocks
    std::vector<std::string> warnings; // human-readable, with line numbers
};

ParseResult ParseContentLines(std::string_view fileBytes, const ParseOptions& options);

// --- Value helpers --------------------------------------------------------

// Splits a raw (still escaped) value at every `sep` not preceded by a
// backslash. Each part is still escaped.
std::vector<std::string> SplitEscaped(std::string_view raw, char sep);

// Resolves backslash escapes: \n \N -> LF, \, \; \: \\ -> the character
// itself. Unknown escapes keep the character after the backslash.
std::string Unescape(std::string_view raw);

// Unescape + SanitizeText, the usual treatment of a TEXT value.
std::string TextValue(std::string_view raw);

// Splits a list value (CATEGORIES, NICKNAME, ...) at unescaped `sep` and
// unescapes each non-empty, trimmed item.
std::vector<std::string> ListValue(std::string_view raw, char sep = ',');

}  // namespace calcard

#endif  // TCCV_CORE_CONTENTLINE_H
