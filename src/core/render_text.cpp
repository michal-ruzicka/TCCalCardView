// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// The plain-text view: shown by the plugin when WebView2 is not available,
// and handy for diffs and tests.

#include <algorithm>

#include "document.h"
#include "text.h"
#include "view.h"

namespace calcard {

namespace {

std::string LineText(const Line& l)
{
    std::string s;
    for (const auto& sp : l.spans) {
        s += sp.text;
        // Show where a link goes when its text does not say it.
        if (!sp.href.empty() && sp.href[0] != '#' && sp.href != sp.text && sp.href != "mailto:" + sp.text &&
            sp.href.rfind("tel:", 0) != 0)
            s += " <" + sp.href + ">";
    }
    return s;
}

// Display width of UTF-8 text, counting code points (good enough for labels).
size_t Width(const std::string& s)
{
    size_t n = 0;
    for (char c : s)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n;
    return n;
}

void Fields(std::string& out, const std::vector<Field>& fields, const std::string& indent)
{
    size_t width = 0;
    for (const auto& f : fields) width = std::max(width, Width(f.label));
    width = std::min<size_t>(width, 22);
    for (const auto& f : fields) {
        if (f.label.empty()) {
            for (const auto& l : f.lines) out += indent + LineText(l) + "\n";
            continue;
        }
        std::string label = f.label + ":";
        const std::string pad(width + 2 > Width(label) ? width + 2 - Width(label) : 1, ' ');
        bool first = true;
        for (const auto& l : f.lines) {
            out += indent + (first ? label + pad : std::string(width + 2, ' ')) + LineText(l) + "\n";
            first = false;
        }
        if (f.lines.empty()) out += indent + label + "\n";
    }
}

}  // namespace

std::string RenderText(const Document& doc, const Environment& env)
{
    const View v = BuildView(doc, env);
    std::string out;
    if (!v.heading.empty()) out += v.heading + "\n" + std::string(std::min<size_t>(v.heading.size(), 60), '=') + "\n";
    if (!v.subheading.empty()) out += v.subheading + "\n";
    if (!out.empty()) out += "\n";
    for (const auto& b : v.banners) out += "*** " + b.text + (b.detail.empty() ? "" : ": " + b.detail) + " ***\n\n";
    for (const auto& c : v.cards) {
        out += c.title + "\n";
        for (const auto& s : c.subtitles) out += "  " + s + "\n";
        if (!c.badges.empty()) {
            std::string b;
            for (const auto& x : c.badges) b += (b.empty() ? "" : "] [") + x.text;
            out += "  [" + b + "]\n";
        }
        Fields(out, c.fields, "  ");
        for (const auto& s : c.sections) {
            out += "\n  " + s.heading + (s.summary.empty() ? "" : " - " + s.summary) + "\n";
            Fields(out, s.fields, "    ");
        }
        out += "\n" + std::string(60, '-') + "\n\n";
    }
    if (v.cards.empty()) out += "The file contains no events, tasks or contacts.\n\n";
    out += "File details\n";
    Fields(out, v.details, "  ");
    for (const auto& w : v.warnings) out += "  note: " + w + "\n";
    return StripBidiControls(out);   // the page itself uses none
}

}  // namespace calcard
