// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// The HTML view. The page is self-contained and static: no script, no
// external resource, pictures only as data: URIs. Its Content-Security-Policy
// says so too, so even a mistake here cannot make the browser load or run
// anything (the plugin sends the same policy as an HTTP header).

#include "document.h"
#include "text.h"
#include "view.h"

namespace calcard {

namespace {

const char kCsp[] =
    "default-src 'none'; img-src data:; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'";

const char kStyle[] = R"CSS(
:root {
  --bg: #f4f5f7; --card: #ffffff; --fg: #1d2026; --muted: #5f6672; --line: #e2e5ea;
  --accent: #2f6fdf; --link: #1f5fc8; --code: #eef0f3;
  --ok: #1d7a3e; --ok-bg: #e3f4e8; --warn: #8a5a00; --warn-bg: #fdf1d6;
  --bad: #b3261e; --bad-bg: #fbe5e3; --info: #1f5fc8; --info-bg: #e5eefc; --neutral-bg: #eceef2;
  color-scheme: light;
}
@media (prefers-color-scheme: dark) {
  :root.theme-auto {
    --bg: #17191d; --card: #212429; --fg: #e6e8eb; --muted: #9aa2ae; --line: #33373e;
    --accent: #6ea1ff; --link: #8cb4ff; --code: #2b2f36;
    --ok: #7fd49a; --ok-bg: #1d3526; --warn: #f2c66d; --warn-bg: #3a2f17;
    --bad: #ff9a90; --bad-bg: #42211f; --info: #8cb4ff; --info-bg: #1e2b44; --neutral-bg: #2c3037;
    color-scheme: dark;
  }
}
:root.theme-dark {
  --bg: #17191d; --card: #212429; --fg: #e6e8eb; --muted: #9aa2ae; --line: #33373e;
  --accent: #6ea1ff; --link: #8cb4ff; --code: #2b2f36;
  --ok: #7fd49a; --ok-bg: #1d3526; --warn: #f2c66d; --warn-bg: #3a2f17;
  --bad: #ff9a90; --bad-bg: #42211f; --info: #8cb4ff; --info-bg: #1e2b44; --neutral-bg: #2c3037;
  color-scheme: dark;
}
* { box-sizing: border-box; }
html { background: var(--bg); }
body { margin: 0; padding: 20px 16px 40px; color: var(--fg);
       font: 14px/1.45 "Segoe UI Variable Text", "Segoe UI", system-ui, sans-serif; }
main { max-width: 860px; margin: 0 auto; }
a { color: var(--link); text-decoration: none; }
a:hover { text-decoration: underline; }
h1 { font-size: 22px; font-weight: 600; margin: 0 0 2px; }
.doc-head { margin: 0 4px 14px; }
.doc-head .sub { color: var(--muted); margin: 0; white-space: pre-line; }
.banner { border-left: 4px solid var(--info); background: var(--info-bg); border-radius: 6px;
          padding: 10px 14px; margin: 0 0 14px; }
.banner strong { display: block; font-size: 15px; }
.banner.tone-ok { border-color: var(--ok); background: var(--ok-bg); }
.banner.tone-warn { border-color: var(--warn); background: var(--warn-bg); }
.banner.tone-bad { border-color: var(--bad); background: var(--bad-bg); }
nav.index { columns: 3 180px; background: var(--card); border: 1px solid var(--line); border-radius: 8px;
            padding: 10px 14px; margin: 0 0 14px; }
nav.index a { display: block; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
article.card { background: var(--card); border: 1px solid var(--line); border-left: 4px solid var(--accent);
               border-radius: 8px; padding: 16px 18px; margin: 0 0 14px; }
article.kind-contact, article.kind-message { border-left-color: var(--line); }
.card-head { display: flex; gap: 16px; align-items: center; margin-bottom: 10px; }
.avatar { flex: 0 0 auto; width: 72px; height: 72px; border-radius: 50%; object-fit: cover;
          background: var(--accent); color: #fff; display: flex; align-items: center; justify-content: center;
          font-size: 26px; font-weight: 600; letter-spacing: 1px; }
h2 { font-size: 19px; font-weight: 600; margin: 0; overflow-wrap: anywhere; }
.subtitle { color: var(--muted); margin: 2px 0 0; overflow-wrap: anywhere; }
.badges { margin-top: 6px; display: flex; flex-wrap: wrap; gap: 6px; }
.badge { font-size: 12px; padding: 1px 9px; border-radius: 10px; background: var(--neutral-bg); }
.tone-ok.badge, span.tone-ok { color: var(--ok); } .badge.tone-ok { background: var(--ok-bg); }
.badge.tone-warn { background: var(--warn-bg); color: var(--warn); } span.tone-warn { color: var(--warn); }
.badge.tone-bad { background: var(--bad-bg); color: var(--bad); } span.tone-bad { color: var(--bad); }
.badge.tone-info { background: var(--info-bg); color: var(--info); } span.tone-info { color: var(--info); }
dl { display: grid; grid-template-columns: minmax(90px, max-content) 1fr; gap: 6px 18px; margin: 8px 0 0; }
dt { color: var(--muted); }
dd { margin: 0; min-width: 0; overflow-wrap: anywhere; }
.block { grid-column: 1 / -1; overflow-wrap: anywhere; }
.pre .line { white-space: pre-wrap; }
.cols { columns: 15em auto; column-gap: 24px; }
.cols .line { break-inside: avoid; }
.line { min-height: 1.45em; }
.muted { color: var(--muted); }
code, .code { font-family: "Cascadia Mono", Consolas, monospace; font-size: 12.5px; background: var(--code);
              padding: 0 4px; border-radius: 3px; }
section, details.section { border-top: 1px solid var(--line); margin-top: 12px; padding-top: 10px; }
h3, details.section > summary { font-size: 13px; font-weight: 600; text-transform: uppercase; letter-spacing: .4px;
                                color: var(--muted); margin: 0; }
details > summary { cursor: pointer; }
h3 .summary, summary .summary { text-transform: none; letter-spacing: 0; font-weight: 400; margin-left: 8px; }
details.file { margin-top: 20px; color: var(--muted); }
details.file > summary { font-size: 13px; }
details.file ul { margin: 6px 0 0; padding-left: 20px; }
@media print {
  html, body { background: #fff; }
  article.card { break-inside: avoid; }
  details { display: block; }
}
)CSS";

void Escape(std::string& out, const std::string& s)
{
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += c;
        }
    }
}

const char* ToneClass(Tone t)
{
    switch (t) {
        case Tone::Ok: return "tone-ok";
        case Tone::Warn: return "tone-warn";
        case Tone::Bad: return "tone-bad";
        case Tone::Info: return "tone-info";
        case Tone::Neutral: break;
    }
    return "";
}

void RenderSpan(std::string& out, const Span& s)
{
    std::string cls;
    if (s.style == Span::Style::Muted) cls = "muted";
    else if (s.style == Span::Style::Code) cls = "code";
    if (s.tone != Tone::Neutral) cls += std::string(cls.empty() ? "" : " ") + ToneClass(s.tone);
    const bool strong = s.style == Span::Style::Strong;
    if (strong) out += "<strong>";
    if (!s.href.empty() && IsSafeHref(s.href)) {
        out += "<a href=\"";
        Escape(out, s.href);
        out += "\"";
        if (s.href[0] != '#') {
            out += " title=\"";
            Escape(out, s.href);
            out += "\"";
        }
        if (!cls.empty()) out += " class=\"" + cls + "\"";
        out += ">";
        Escape(out, s.text);
        out += "</a>";
    } else if (!cls.empty()) {
        out += "<span class=\"" + cls + "\">";
        Escape(out, s.text);
        out += "</span>";
    } else {
        Escape(out, s.text);
    }
    if (strong) out += "</strong>";
}

void RenderLines(std::string& out, const std::vector<Line>& lines)
{
    for (const auto& l : lines) {
        out += "<div class=\"line\">";
        for (const auto& s : l.spans) RenderSpan(out, s);
        out += "</div>";
    }
}

void RenderFields(std::string& out, const std::vector<Field>& fields)
{
    if (fields.empty()) return;
    out += "<dl>";
    for (const auto& f : fields) {
        const std::string pre = f.preformatted ? " pre" : f.columns ? " cols" : "";
        if (f.label.empty()) {
            out += "<div class=\"block" + pre + "\">";
            RenderLines(out, f.lines);
            out += "</div>";
            continue;
        }
        out += "<dt>";
        Escape(out, f.label);
        out += "</dt><dd class=\"" + pre.substr(pre.empty() ? 0 : 1) + "\">";
        RenderLines(out, f.lines);
        out += "</dd>";
    }
    out += "</dl>";
}

void RenderSection(std::string& out, const Section& s)
{
    if (s.collapsed) {
        out += "<details class=\"section\"><summary>";
        Escape(out, s.heading);
        if (!s.summary.empty()) { out += "<span class=\"summary\">"; Escape(out, s.summary); out += "</span>"; }
        out += "</summary>";
        RenderFields(out, s.fields);
        out += "</details>";
        return;
    }
    out += "<section><h3>";
    Escape(out, s.heading);
    if (!s.summary.empty()) { out += "<span class=\"summary\">"; Escape(out, s.summary); out += "</span>"; }
    out += "</h3>";
    RenderFields(out, s.fields);
    out += "</section>";
}

const char* KindClass(Card::Kind k)
{
    switch (k) {
        case Card::Kind::Event: return "kind-event";
        case Card::Kind::Todo: return "kind-todo";
        case Card::Kind::Journal: return "kind-journal";
        case Card::Kind::FreeBusy: return "kind-freebusy";
        case Card::Kind::Contact: return "kind-contact";
        case Card::Kind::Message: return "kind-message";
    }
    return "";
}

void RenderCard(std::string& out, const Card& c)
{
    out += "<article class=\"card ";
    out += KindClass(c.kind);
    out += "\" id=\"";
    Escape(out, c.anchor);
    out += "\"";
    if (!c.accentColor.empty()) {
        out += " style=\"--accent: ";
        Escape(out, c.accentColor);  // validated by the view; escaped anyway
        out += "\"";
    }
    out += "><div class=\"card-head\">";
    if (c.kind == Card::Kind::Contact) {
        if (!c.pictureDataUri.empty() && c.pictureDataUri.rfind("data:image/", 0) == 0) {
            out += "<img class=\"avatar\" alt=\"\" src=\"";
            Escape(out, c.pictureDataUri);
            out += "\">";
        } else {
            out += "<div class=\"avatar\" aria-hidden=\"true\">";
            Escape(out, c.initials);
            out += "</div>";
        }
    }
    out += "<div><h2>";
    Escape(out, c.title);
    out += "</h2>";
    for (const auto& s : c.subtitles) {
        out += "<p class=\"subtitle\">";
        Escape(out, s);
        out += "</p>";
    }
    if (!c.badges.empty()) {
        out += "<div class=\"badges\">";
        for (const auto& b : c.badges) {
            out += "<span class=\"badge ";
            out += ToneClass(b.tone);
            out += "\">";
            Escape(out, b.text);
            out += "</span>";
        }
        out += "</div>";
    }
    out += "</div></div>";
    RenderFields(out, c.fields);
    for (const auto& s : c.sections) RenderSection(out, s);
    out += "</article>\n";
}

}  // namespace

std::string RenderHtml(const Document& doc, const Environment& env, const RenderOptions& options)
{
    const View v = BuildView(doc, env);
    std::string out;
    out.reserve(16384);
    const char* theme = options.theme == RenderOptions::Theme::Light ? "theme-light"
                      : options.theme == RenderOptions::Theme::Dark ? "theme-dark" : "theme-auto";
    out += "<!DOCTYPE html>\n<html lang=\"en\" class=\"";
    out += theme;
    out += "\"><head><meta charset=\"utf-8\">\n<meta http-equiv=\"Content-Security-Policy\" content=\"";
    out += kCsp;
    out += "\">\n<meta name=\"color-scheme\" content=\"light dark\">\n<meta name=\"referrer\" content=\"no-referrer\">\n<title>";
    Escape(out, options.title.empty() ? (v.heading.empty() ? std::string("TCCalCardView") : v.heading) : options.title);
    out += "</title>\n<style>";
    out += kStyle;
    out += "</style></head>\n<body><main>\n";

    if (!v.heading.empty() || !v.subheading.empty()) {
        out += "<header class=\"doc-head\">";
        if (!v.heading.empty()) { out += "<h1>"; Escape(out, v.heading); out += "</h1>"; }
        if (!v.subheading.empty()) { out += "<p class=\"sub\">"; Escape(out, v.subheading); out += "</p>"; }
        out += "</header>\n";
    }
    for (const auto& b : v.banners) {
        out += "<div class=\"banner ";
        out += ToneClass(b.tone);
        out += "\"><strong>";
        Escape(out, b.text);
        out += "</strong>";
        if (!b.detail.empty()) { out += "<span>"; Escape(out, b.detail); out += "</span>"; }
        out += "</div>\n";
    }
    if (!v.index.empty()) {
        out += "<nav class=\"index\">";
        for (const auto& [anchor, name] : v.index) {
            out += "<a href=\"#";
            Escape(out, anchor);
            out += "\">";
            Escape(out, name);
            out += "</a>";
        }
        out += "</nav>\n";
    }
    for (const auto& c : v.cards) RenderCard(out, c);
    if (v.cards.empty()) out += "<p class=\"muted\">The file contains no events, tasks or contacts.</p>\n";

    if (options.showDetails) {
        out += "<details class=\"file\"><summary>File details";
        if (!v.warnings.empty()) out += " \xC2\xB7 " + std::to_string(v.warnings.size()) + " parser note" + (v.warnings.size() == 1 ? "" : "s");
        out += "</summary>";
        RenderFields(out, v.details);
        if (!v.warnings.empty()) {
            out += "<ul>";
            for (const auto& w : v.warnings) { out += "<li>"; Escape(out, w); out += "</li>"; }
            out += "</ul>";
        }
        out += "</details>\n";
    }
    out += "</main></body></html>\n";
    return StripBidiControls(out);   // the page itself uses none
}

}  // namespace calcard
