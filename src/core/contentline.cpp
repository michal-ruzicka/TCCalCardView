// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "contentline.h"

#include <utility>

namespace calcard {

// --- Property / Component accessors -----------------------------------------

const Param* Property::FindParam(std::string_view n) const
{
    for (const auto& p : params)
        if (EqualsIgnoreCase(p.name, n)) return &p;
    return nullptr;
}

std::string Property::ParamValue(std::string_view n) const
{
    const Param* p = FindParam(n);
    return (p && !p->values.empty()) ? p->values.front() : std::string();
}

std::vector<std::string> Property::Types() const
{
    std::vector<std::string> out;
    for (const auto& p : params) {
        if (p.name != "TYPE") continue;
        for (const auto& v : p.values) {
            // A quoted "work,voice" arrives as one value; split it here.
            for (const auto& piece : SplitEscaped(v, ',')) {
                std::string t = ToLowerAscii(TrimView(piece));
                if (t.empty()) continue;
                bool dup = false;
                for (const auto& e : out) dup = dup || e == t;
                if (!dup) out.push_back(t);
            }
        }
    }
    return out;
}

bool Property::HasType(std::string_view type) const
{
    for (const auto& t : Types())
        if (EqualsIgnoreCase(t, type)) return true;
    return false;
}

const Property* Component::Get(std::string_view n) const
{
    for (const auto& p : props)
        if (p.name == n) return &p;
    return nullptr;
}

std::vector<const Property*> Component::GetAll(std::string_view n) const
{
    std::vector<const Property*> out;
    for (const auto& p : props)
        if (p.name == n) out.push_back(&p);
    return out;
}

std::string Component::Value(std::string_view n) const
{
    const Property* p = Get(n);
    return p ? p->value : std::string();
}

// --- Value helpers ------------------------------------------------------------

std::vector<std::string> SplitEscaped(std::string_view raw, char sep)
{
    std::vector<std::string> out(1);
    for (size_t i = 0; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c == '\\' && i + 1 < raw.size()) {
            out.back() += c;
            out.back() += raw[++i];
        } else if (c == sep) {
            out.emplace_back();
        } else {
            out.back() += c;
        }
    }
    return out;
}

std::string Unescape(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c != '\\' || i + 1 == raw.size()) { out += c; continue; }
        const char n = raw[++i];
        out += (n == 'n' || n == 'N') ? '\n' : n;
    }
    return out;
}

std::string TextValue(std::string_view raw) { return SanitizeText(Unescape(raw)); }

std::vector<std::string> ListValue(std::string_view raw, char sep)
{
    std::vector<std::string> out;
    for (const auto& part : SplitEscaped(raw, sep)) {
        std::string v = Trim(TextValue(part));
        if (!v.empty()) out.push_back(std::move(v));
    }
    return out;
}

// --- Parser -------------------------------------------------------------------

namespace {

struct LogicalLine {
    std::string text;
    int line = 0;
};

// The part of a raw line before the first ':' outside double quotes: name
// and parameters.
std::string_view HeadOf(std::string_view l)
{
    bool quoted = false;
    for (size_t i = 0; i < l.size(); ++i) {
        if (l[i] == '"') quoted = !quoted;
        else if (l[i] == ':' && !quoted) return l.substr(0, i);
    }
    return l;
}

bool HeadMentions(std::string_view line, std::string_view word)
{
    const std::string head = ToUpperAscii(HeadOf(line));
    return head.find(word) != std::string::npos;
}

bool IsQuotedPrintableLine(std::string_view l) { return HeadMentions(l, "QUOTED-PRINTABLE"); }

bool IsBase64Line(std::string_view l)
{
    const std::string head = ToUpperAscii(HeadOf(l));
    return head.find("BASE64") != std::string::npos || head.find("ENCODING=B") != std::string::npos;
}

// Physical lines -> logical lines: RFC 5545 / 6350 folding, plus the two
// vCard 2.1 habits: quoted-printable soft line breaks ("=" at the end of a
// line continues the value on the next line, which is *not* indented) and
// base64 blocks whose continuation lines are not indented either.
std::vector<LogicalLine> Unfold(std::string_view text)
{
    std::vector<LogicalLine> out;
    bool qpContinues = false;
    bool inBase64 = false;
    size_t pos = 0;
    int lineNo = 0;
    while (pos <= text.size()) {
        size_t end = pos;
        while (end < text.size() && text[end] != '\r' && text[end] != '\n') ++end;
        std::string_view phys = text.substr(pos, end - pos);
        ++lineNo;
        if (end < text.size() && text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n') ++end;
        pos = end + 1;

        if (qpContinues && !out.empty()) {
            out.back().text.append(phys);
        } else if (!phys.empty() && (phys[0] == ' ' || phys[0] == '\t') && !out.empty()) {
            out.back().text.append(phys.substr(1));
        } else if (phys.empty() || TrimView(phys).empty()) {
            inBase64 = false;  // a blank line ends a vCard 2.1 base64 block
            continue;
        } else if (inBase64 && !out.empty() && HeadOf(phys).size() == phys.size()) {
            out.back().text.append(TrimView(phys));  // unindented base64 continuation
        } else {
            out.push_back({std::string(phys), lineNo});
            inBase64 = IsBase64Line(phys);
        }

        // A QP soft line break: drop the "=" so the decoder never sees it.
        qpContinues = false;
        if (!out.empty()) {
            std::string& cur = out.back().text;
            qpContinues = !cur.empty() && cur.back() == '=' && IsQuotedPrintableLine(cur);
            if (qpContinues) cur.pop_back();
        }
        if (end >= text.size()) break;
    }
    return out;
}

// RFC 6868: ^n -> newline, ^^ -> ^, ^' -> "
std::string DecodeCaret(std::string_view v)
{
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '^' && i + 1 < v.size()) {
            const char n = v[i + 1];
            if (n == 'n') { out += '\n'; ++i; continue; }
            if (n == '^') { out += '^'; ++i; continue; }
            if (n == '\'') { out += '"'; ++i; continue; }
        }
        out += v[i];
    }
    return out;
}

bool IsNameChar(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

class Parser {
public:
    Parser(const ParseOptions& o, ParseResult& r) : opt_(o), res_(r) {}

    void Run(std::string_view text)
    {
        for (const auto& ll : Unfold(text)) {
            if (propCount_ >= opt_.maxProperties) {
                Warn(ll.line, "too many properties; the rest of the file is ignored");
                break;
            }
            Line(ll);
        }
        while (!stack_.empty()) {
            Warn(0, "BEGIN:" + stack_.back().name + " is never closed");
            Pop();
        }
    }

private:
    void Warn(int line, const std::string& msg)
    {
        if (res_.warnings.size() < opt_.maxWarnings) {
            res_.warnings.push_back(line > 0 ? "line " + std::to_string(line) + ": " + msg : msg);
        } else if (res_.warnings.size() == opt_.maxWarnings) {
            res_.warnings.push_back("more warnings suppressed");
        }
    }

    void Pop()
    {
        Component c = std::move(stack_.back());
        stack_.pop_back();
        if (stack_.empty()) res_.roots.push_back(std::move(c));
        else stack_.back().children.push_back(std::move(c));
    }

    std::string DecodeParamText(std::string_view v) const
    {
        return SanitizeText(ToUtf8Guess(DecodeCaret(v), opt_.legacyCharset));
    }

    void Line(const LogicalLine& ll)
    {
        const std::string_view l = ll.text;
        Property p;
        p.line = ll.line;

        // Name, with an optional "group." prefix.
        size_t i = 0;
        while (i < l.size() && (IsNameChar(l[i]) || l[i] == '.')) ++i;
        std::string_view fullName = l.substr(0, i);
        if (fullName.empty() || i == l.size() || (l[i] != ':' && l[i] != ';')) {
            Warn(ll.line, "not a property line, ignored");
            return;
        }
        const size_t dot = fullName.rfind('.');
        if (dot != std::string_view::npos) {
            p.group = std::string(fullName.substr(0, dot));
            fullName = fullName.substr(dot + 1);
        }
        if (fullName.empty()) {
            Warn(ll.line, "empty property name, ignored");
            return;
        }
        p.name = ToUpperAscii(fullName);

        // Parameters.
        while (i < l.size() && l[i] == ';') {
            ++i;
            size_t ns = i;
            while (i < l.size() && l[i] != '=' && l[i] != ';' && l[i] != ':') ++i;
            Param prm;
            prm.name = ToUpperAscii(TrimView(l.substr(ns, i - ns)));
            if (i < l.size() && l[i] == '=') {
                ++i;
                for (;;) {
                    std::string v;
                    if (i < l.size() && l[i] == '"') {
                        const size_t q = l.find('"', i + 1);
                        if (q == std::string_view::npos) {
                            Warn(ll.line, "unterminated quoted parameter value");
                            v = std::string(l.substr(i + 1));
                            i = l.size();
                        } else {
                            v = std::string(l.substr(i + 1, q - i - 1));
                            i = q + 1;
                        }
                    } else {
                        const size_t vs = i;
                        while (i < l.size() && l[i] != ',' && l[i] != ';' && l[i] != ':') ++i;
                        v = std::string(l.substr(vs, i - vs));
                    }
                    prm.values.push_back(DecodeParamText(v));
                    if (i < l.size() && l[i] == ',') { ++i; continue; }
                    break;
                }
            } else if (!prm.name.empty()) {
                // vCard 2.1 / vCalendar 1.0 bare parameter: "TEL;HOME;VOICE:".
                const std::string bare = prm.name;
                if (bare == "QUOTED-PRINTABLE" || bare == "BASE64" || bare == "8BIT" || bare == "7BIT" || bare == "B") {
                    prm.name = "ENCODING";
                } else if (CharsetFromName(bare) != Charset::Unknown) {
                    prm.name = "CHARSET";
                } else {
                    prm.name = "TYPE";
                }
                prm.values.push_back(bare);
            }
            if (prm.name.empty()) continue;
            // Merge repeated TYPE parameters into one.
            if (prm.name == "TYPE") {
                bool merged = false;
                for (auto& existing : p.params)
                    if (existing.name == "TYPE") {
                        existing.values.insert(existing.values.end(), prm.values.begin(), prm.values.end());
                        merged = true;
                    }
                if (merged) continue;
            }
            p.params.push_back(std::move(prm));
        }
        if (i >= l.size() || l[i] != ':') {
            Warn(ll.line, "property " + p.name + " has no value, ignored");
            return;
        }
        DecodeValue(p, l.substr(i + 1));

        if (p.name == "BEGIN") {
            const std::string name = ToUpperAscii(Trim(p.value));
            if (name.empty()) { Warn(ll.line, "BEGIN without a name"); return; }
            if (stack_.size() >= opt_.maxDepth) {
                Warn(ll.line, "components nested too deeply; BEGIN:" + name + " is ignored");
                ++ignoredDepth_;
                return;
            }
            Component c;
            c.name = name;
            c.line = ll.line;
            stack_.push_back(std::move(c));
            return;
        }
        if (p.name == "END") {
            const std::string name = ToUpperAscii(Trim(p.value));
            if (ignoredDepth_ > 0) { --ignoredDepth_; return; }
            size_t k = stack_.size();
            while (k > 0 && stack_[k - 1].name != name) --k;
            if (k == 0) {
                Warn(ll.line, "END:" + name + " without a matching BEGIN, ignored");
                return;
            }
            while (stack_.size() > k) {
                Warn(ll.line, "BEGIN:" + stack_.back().name + " closed implicitly by END:" + name);
                Pop();
            }
            Pop();
            return;
        }
        if (ignoredDepth_ > 0) return;
        if (stack_.empty()) {
            Warn(ll.line, "property " + p.name + " outside of any BEGIN/END block, ignored");
            return;
        }
        ++propCount_;
        stack_.back().props.push_back(std::move(p));
    }

    void DecodeValue(Property& p, std::string_view raw) const
    {
        const std::string enc = ToUpperAscii(p.ParamValue("ENCODING"));
        const std::string charsetName = p.ParamValue("CHARSET");
        auto toText = [&](std::string_view bytes) {
            if (!charsetName.empty()) {
                const Charset cs = CharsetFromName(charsetName);
                if (cs != Charset::Unknown) return ToUtf8(bytes, cs);
            }
            return ToUtf8Guess(bytes, opt_.legacyCharset);
        };
        if (enc == "QUOTED-PRINTABLE") {
            p.value = toText(DecodeQuotedPrintable(raw));
            return;
        }
        if (enc == "B" || enc == "BASE64") {
            std::string bin;
            if (DecodeBase64(raw, bin)) {
                p.binary = std::move(bin);
                p.isBinary = true;
                return;
            }
            const_cast<Parser*>(this)->Warn(p.line, "invalid base64 in " + p.name + ", shown as text");
        }
        p.value = toText(raw);
    }

    const ParseOptions& opt_;
    ParseResult& res_;
    std::vector<Component> stack_;
    size_t ignoredDepth_ = 0;
    size_t propCount_ = 0;
};

}  // namespace

ParseResult ParseContentLines(std::string_view fileBytes, const ParseOptions& options)
{
    ParseResult r;
    const std::string text = NormalizeFileEncoding(fileBytes);
    Parser(options, r).Run(text);
    return r;
}

}  // namespace calcard
