// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "mime.h"

#include <algorithm>
#include <cstdint>
#include <cctype>
#include <map>
#include <set>

#include "text.h"

namespace calcard {

namespace {

// Hard limits against hostile messages, on top of ParseOptions::maxDepth.
constexpr size_t kMaxHeaders = 10000;
constexpr size_t kMaxEntities = 2000;
constexpr size_t kMaxParameters = 1000;
constexpr size_t kMaxEncodedWord = 4096;

struct Header {
    std::string name;    // lower case
    std::string value;   // unfolded, raw
};

bool IsWsp(char c) { return c == ' ' || c == '\t'; }

bool IsFieldName(std::string_view s)
{
    if (s.empty()) return false;
    for (char c : s)
        if (static_cast<unsigned char>(c) <= 32 || static_cast<unsigned char>(c) >= 127 || c == ':') return false;
    return true;
}

// Splits an entity into its header fields and returns where the body
// starts (bytes.size() if there is none).
size_t SplitHeaders(std::string_view bytes, std::vector<Header>& out)
{
    size_t pos = 0;
    while (pos < bytes.size()) {
        size_t nl = bytes.find('\n', pos);
        const size_t next = nl == std::string_view::npos ? bytes.size() : nl + 1;
        std::string_view line = bytes.substr(pos, (nl == std::string_view::npos ? bytes.size() : nl) - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) return next;                        // end of the header block
        if (IsWsp(line.front())) {
            if (!out.empty()) out.back().value.append(line.data(), line.size());   // folded
        } else {
            const size_t colon = line.find(':');
            if (colon != std::string_view::npos && IsFieldName(TrimView(line.substr(0, colon)))) {
                if (out.size() >= kMaxHeaders) return bytes.size();
                out.push_back({ToLowerAscii(TrimView(line.substr(0, colon))), std::string(line.substr(colon + 1))});
            }
            // Anything else in a header block is ignored.
        }
        pos = next;
    }
    return bytes.size();
}

const std::string* Find(const std::vector<Header>& h, std::string_view name)
{
    for (const auto& x : h)
        if (x.name == name) return &x.value;
    return nullptr;
}

int Hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string PercentDecode(std::string_view s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const int a = Hex(s[i + 1]), b = Hex(s[i + 2]);
            if (a >= 0 && b >= 0) {
                out += static_cast<char>(a * 16 + b);
                i += 2;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

// One encoded word starting at `i` ("=?charset?B?...?="); false if there is
// none there or its charset is not supported (it is then kept as text).
bool TryEncodedWord(std::string_view raw, size_t i, std::string& decoded, size_t& end)
{
    const size_t q1 = raw.find('?', i + 2);
    if (q1 == std::string_view::npos || q1 - i > 80 || q1 + 3 > raw.size() || raw[q1 + 2] != '?') return false;
    std::string_view charset = raw.substr(i + 2, q1 - i - 2);
    const size_t star = charset.find('*');                 // RFC 2231 language tag
    if (star != std::string_view::npos) charset = charset.substr(0, star);
    const char enc = static_cast<char>(std::toupper(static_cast<unsigned char>(raw[q1 + 1])));
    const size_t start = q1 + 3;
    const size_t q2 = raw.find("?=", start);
    if (q2 == std::string_view::npos || q2 - start > kMaxEncodedWord) return false;
    const Charset cs = CharsetFromName(charset);
    if (cs == Charset::Unknown) return false;
    const std::string_view text = raw.substr(start, q2 - start);
    std::string bytes;
    if (enc == 'B') {
        if (!DecodeBase64(text, bytes)) return false;
    } else if (enc == 'Q') {
        for (size_t k = 0; k < text.size(); ++k) {
            if (text[k] == '_') bytes += ' ';
            else if (text[k] == '=' && k + 2 < text.size() && Hex(text[k + 1]) >= 0 && Hex(text[k + 2]) >= 0) {
                bytes += static_cast<char>(Hex(text[k + 1]) * 16 + Hex(text[k + 2]));
                k += 2;
            } else {
                bytes += text[k];
            }
        }
    } else {
        return false;
    }
    decoded = ToUtf8(bytes, cs);
    end = q2 + 2;
    return true;
}

struct Param {
    std::string name, value;
};

std::vector<Param> SplitParameters(std::string_view v)
{
    std::vector<Param> out;
    size_t i = v.find(';');
    while (i != std::string_view::npos && i < v.size() && out.size() < kMaxParameters) {
        while (i < v.size() && (v[i] == ';' || IsWsp(v[i]) || v[i] == '\r' || v[i] == '\n')) ++i;
        if (i >= v.size()) break;
        size_t eq = i;
        while (eq < v.size() && v[eq] != '=' && v[eq] != ';') ++eq;
        Param p;
        p.name = ToLowerAscii(TrimView(v.substr(i, eq - i)));
        i = eq;
        if (i < v.size() && v[i] == '=') {
            ++i;
            while (i < v.size() && IsWsp(v[i])) ++i;
            if (i < v.size() && v[i] == '"') {
                ++i;
                while (i < v.size() && v[i] != '"') {
                    if (v[i] == '\\' && i + 1 < v.size()) ++i;
                    p.value += v[i++];
                }
                if (i < v.size()) ++i;                   // closing quote
                while (i < v.size() && v[i] != ';') ++i;
            } else {
                size_t e = i;
                while (e < v.size() && v[e] != ';') ++e;
                p.value = Trim(v.substr(i, e - i));
                i = e;
            }
        }
        if (!p.name.empty()) out.push_back(std::move(p));
    }
    return out;
}

bool IsCalendarData(const std::string& type, const std::string& fileName)
{
    static const char* kTypes[] = {"text/calendar", "text/x-vcalendar", "application/ics", "application/x-ics",
                                   "text/vcard", "text/x-vcard", "text/directory", "application/vcard"};
    for (const char* t : kTypes)
        if (type == t) return true;
    const size_t dot = fileName.rfind('.');
    if (dot == std::string::npos) return false;
    const std::string ext = ToLowerAscii(fileName.substr(dot + 1));
    return ext == "ics" || ext == "ical" || ext == "icalendar" || ext == "ifb" || ext == "vcs" || ext == "vcf" ||
           ext == "vcard";
}

std::string TransferDecode(std::string_view body, const std::vector<Header>& h, std::vector<std::string>& warnings,
                           const std::string& what)
{
    const std::string* cte = Find(h, "content-transfer-encoding");
    const std::string enc = cte ? ToLowerAscii(TrimView(*cte)) : std::string();
    if (enc == "base64") {
        std::string out;
        if (!DecodeBase64(body, out)) warnings.push_back(what + ": the base64 data is damaged; it was decoded as far as possible");
        return out;
    }
    if (enc == "quoted-printable") return DecodeQuotedPrintable(body);
    return std::string(body);
}

// Delimiter lines of a multipart body start at the beginning of a line.
size_t FindDelimiter(std::string_view body, std::string_view delim, size_t from)
{
    while (from <= body.size()) {
        const size_t p = body.find(delim, from);
        if (p == std::string_view::npos) return p;
        if (p == 0 || body[p - 1] == '\n') return p;
        from = p + 1;
    }
    return std::string_view::npos;
}

std::vector<std::string_view> SplitMultipart(std::string_view body, const std::string& boundary)
{
    std::vector<std::string_view> parts;
    const std::string delim = "--" + boundary;
    size_t p = FindDelimiter(body, delim, 0);
    while (p != std::string_view::npos && parts.size() < kMaxEntities) {
        if (body.compare(p + delim.size(), 2, "--") == 0) break;   // close delimiter
        const size_t eol = body.find('\n', p);
        if (eol == std::string_view::npos) break;
        const size_t start = eol + 1;
        const size_t q = FindDelimiter(body, delim, start);
        size_t end = q == std::string_view::npos ? body.size() : q;
        if (q != std::string_view::npos) {
            // The line break before a delimiter belongs to the delimiter.
            if (end > start && body[end - 1] == '\n') --end;
            if (end > start && body[end - 1] == '\r') --end;
        }
        parts.push_back(body.substr(start, end - start));
        p = q;
    }
    return parts;
}

class Walker {
public:
    Walker(Message& m, const ParseOptions& o) : m_(m), opt_(o) {}

    void Walk(std::string_view entity, size_t depth, bool top)
    {
        if (++entities_ > kMaxEntities) {
            if (entities_ == kMaxEntities + 1) m_.warnings.push_back("the message has too many parts; the rest were skipped");
            return;
        }
        std::vector<Header> h;
        const size_t bodyAt = SplitHeaders(entity, h);
        const std::string_view body = entity.substr(std::min(bodyAt, entity.size()));
        if (top) ReadEnvelope(h);

        const std::string* ctp = Find(h, "content-type");
        const std::string ct = ctp ? *ctp : std::string("text/plain");
        const std::string type = MediaType(ct);
        if (type.rfind("multipart/", 0) == 0) {
            if (depth >= opt_.maxDepth) return TooDeep();
            const std::string boundary = HeaderParameter(ct, "boundary", Charset::UsAscii);
            if (boundary.empty() || boundary.size() > 200) {
                m_.warnings.push_back("a multipart part has no usable boundary; it was skipped");
                return;
            }
            for (auto part : SplitMultipart(body, boundary)) Walk(part, depth + 1, false);
            return;
        }
        if (type == "message/rfc822" || type == "message/global") {
            // A forwarded message: look for invitations inside it too.
            if (depth >= opt_.maxDepth) return TooDeep();
            const std::string inner = TransferDecode(body, h, m_.warnings, "a forwarded message");
            Walk(inner, depth + 1, false);
            return;
        }

        const std::string* cd = Find(h, "content-disposition");
        std::string fileName = cd ? HeaderParameter(*cd, "filename", opt_.legacyCharset) : std::string();
        if (fileName.empty()) fileName = HeaderParameter(ct, "name", opt_.legacyCharset);
        if (!IsCalendarData(type, fileName)) {
            if (!fileName.empty() || (cd && StartsWithIgnoreCase(TrimView(*cd), "attachment"))) ++m_.otherAttachments;
            return;
        }
        MessagePart part;
        part.contentType = type;
        part.fileName = fileName;
        part.method = ToUpperAscii(HeaderParameter(ct, "method", Charset::UsAscii));
        part.charset = HeaderParameter(ct, "charset", Charset::UsAscii);
        part.data = TransferDecode(body, h, m_.warnings, fileName.empty() ? type : fileName);
        part.size = part.data.size();

        // Mail programs often send one invitation twice: as the
        // text/calendar alternative and as an .ics attachment.
        std::string key;
        key.reserve(part.data.size());
        for (char c : part.data)
            if (c != '\r') key += c;
        while (!key.empty() && std::isspace(static_cast<unsigned char>(key.back()))) key.pop_back();
        if (!seen_.insert(std::move(key)).second) return;
        m_.parts.push_back(std::move(part));
    }

private:
    void TooDeep() { m_.warnings.push_back("the message is nested too deeply; the inner parts were skipped"); }

    void ReadEnvelope(const std::vector<Header>& h)
    {
        auto get = [&](const char* name, std::string& out) {
            if (const std::string* v = Find(h, name)) out = DecodeHeaderText(*v, opt_.legacyCharset);
        };
        get("subject", m_.subject);
        get("from", m_.from);
        get("sender", m_.sender);
        get("reply-to", m_.replyTo);
        get("to", m_.to);
        get("cc", m_.cc);
        get("date", m_.dateText);
        get("message-id", m_.messageId);
        int64_t utc = 0;
        if (!m_.dateText.empty() && ParseMailDate(m_.dateText, utc)) {
            m_.date.kind = DateTime::Kind::Utc;
            m_.date.t = FromEpoch(utc);
        }
    }

    Message& m_;
    const ParseOptions& opt_;
    size_t entities_ = 0;
    std::set<std::string> seen_;
};

}  // namespace

std::string_view UnwrapEmlx(std::string_view bytes)
{
    // Apple Mail's .emlx: the message length in bytes on a line of its
    // own, the message, then an XML property list with the mail flags.
    size_t i = 0;
    while (i < bytes.size() && i < 12 && bytes[i] >= '0' && bytes[i] <= '9') ++i;
    if (i == 0 || i >= 12) return bytes;
    size_t eol = i;
    while (eol < bytes.size() && (bytes[eol] == ' ' || bytes[eol] == '\t' || bytes[eol] == '\r')) ++eol;
    if (eol >= bytes.size() || bytes[eol] != '\n') return bytes;
    uint64_t length = 0;
    for (size_t k = 0; k < i; ++k) length = length * 10 + static_cast<uint64_t>(bytes[k] - '0');
    const std::string_view rest = bytes.substr(eol + 1);
    // A length past the end (a truncated file) keeps what there is.
    return rest.substr(0, static_cast<size_t>(std::min<uint64_t>(length, rest.size())));
}

namespace {

std::string_view SkipPreamble(std::string_view bytes)
{
    if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) bytes.remove_prefix(3);
    bytes = UnwrapEmlx(bytes);
    // An mbox "From " separator line, as some programs save it.
    if (bytes.size() > 5 && bytes.compare(0, 5, "From ") == 0) {
        const size_t nl = bytes.find('\n');
        bytes.remove_prefix(nl == std::string_view::npos ? bytes.size() : nl + 1);
    }
    return bytes;
}

}  // namespace

std::string MediaType(std::string_view headerValue)
{
    const size_t semi = headerValue.find(';');
    return ToLowerAscii(TrimView(headerValue.substr(0, semi)));
}

std::string HeaderParameter(std::string_view headerValue, std::string_view name, Charset fallback)
{
    std::string plain;
    bool havePlain = false;
    std::map<int, std::pair<bool, std::string>> segments;   // RFC 2231: index -> (encoded, text)
    for (const auto& p : SplitParameters(headerValue)) {
        if (p.name == name) {
            plain = p.value;
            havePlain = true;
            continue;
        }
        if (p.name.size() <= name.size() || p.name.compare(0, name.size(), name) != 0 || p.name[name.size()] != '*')
            continue;
        std::string rest = p.name.substr(name.size() + 1);
        bool encoded = false;
        if (!rest.empty() && rest.back() == '*') { encoded = true; rest.pop_back(); }
        int index = 0;
        if (rest.empty()) encoded = true;                    // name*=charset''text
        else {
            if (rest.size() > 3 || !std::all_of(rest.begin(), rest.end(), [](char c) { return c >= '0' && c <= '9'; }))
                continue;
            index = std::stoi(rest);
        }
        segments[index] = {encoded, p.value};
    }
    if (!segments.empty()) {
        std::string bytes, charset;
        bool first = true;
        for (const auto& [index, seg] : segments) {
            std::string text = seg.second;
            if (seg.first && first && index == 0) {
                // charset'language'text
                const size_t a = text.find('\'');
                const size_t b = a == std::string::npos ? a : text.find('\'', a + 1);
                if (b != std::string::npos) {
                    charset = text.substr(0, a);
                    text = text.substr(b + 1);
                }
            }
            bytes += seg.first ? PercentDecode(text) : text;
            first = false;
        }
        const Charset cs = CharsetFromName(charset);
        return SanitizeText(cs != Charset::Unknown ? ToUtf8(bytes, cs) : ToUtf8Guess(bytes, fallback));
    }
    if (!havePlain) return std::string();
    // Some mailers (Outlook among them) put encoded words in quoted values.
    return DecodeHeaderText(plain, fallback);
}

std::string DecodeHeaderText(std::string_view raw, Charset fallback)
{
    std::string out, plain, ws;
    bool prevEncoded = false;
    auto flushPlain = [&] {
        if (!plain.empty()) out += ToUtf8Guess(plain, fallback);
        plain.clear();
    };
    size_t i = 0;
    while (i < raw.size()) {
        const char c = raw[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ws += ' ';
            ++i;
            continue;
        }
        std::string decoded;
        size_t end = 0;
        if (c == '=' && i + 1 < raw.size() && raw[i + 1] == '?' && TryEncodedWord(raw, i, decoded, end)) {
            // White space between two encoded words is not part of the text.
            if (!prevEncoded) plain += ws;
            ws.clear();
            flushPlain();
            out += decoded;
            prevEncoded = true;
            i = end;
            continue;
        }
        plain += ws;
        ws.clear();
        plain += c;
        prevEncoded = false;
        ++i;
    }
    flushPlain();
    // Collapse runs of spaces left by unfolding.
    std::string clean = SanitizeText(out), collapsed;
    for (char ch : clean) {
        if ((ch == ' ' || ch == '\n' || ch == '\t') && (collapsed.empty() || collapsed.back() == ' ')) continue;
        collapsed += (ch == '\n' || ch == '\t') ? ' ' : ch;
    }
    return Trim(collapsed);
}

bool ParseMailDate(std::string_view text, int64_t& utc)
{
    // Drop comments, then read the tokens.
    std::string s;
    int depth = 0;
    for (char c : text) {
        if (c == '(') { ++depth; continue; }
        if (c == ')' && depth > 0) { --depth; continue; }
        if (depth == 0) s += (c == ',' ? ' ' : c);
    }
    std::vector<std::string> tok;
    size_t i = 0;
    while (i < s.size() && tok.size() < 16) {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        size_t e = i;
        while (e < s.size() && !std::isspace(static_cast<unsigned char>(s[e]))) ++e;
        if (e > i) tok.push_back(s.substr(i, e - i));
        i = e;
    }
    size_t k = 0;
    if (k < tok.size() && std::isalpha(static_cast<unsigned char>(tok[k][0]))) ++k;   // day name
    if (tok.size() < k + 4) return false;
    auto number = [](const std::string& t, int& out) {
        if (t.empty() || t.size() > 4 || !std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return false;
        out = std::stoi(t);
        return true;
    };
    static const char* kMonths[] = {"jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"};
    CivilTime t;
    if (!number(tok[k], t.day)) return false;
    const std::string mon = ToLowerAscii(tok[k + 1].substr(0, 3));
    t.month = 0;
    for (int m = 0; m < 12; ++m)
        if (mon == kMonths[m]) t.month = m + 1;
    if (!number(tok[k + 2], t.year) || t.month == 0) return false;
    if (tok[k + 2].size() <= 2) t.year += t.year < 50 ? 2000 : 1900;
    else if (tok[k + 2].size() == 3) t.year += 1900;
    const std::string& hms = tok[k + 3];
    int h = 0, mi = 0, se = 0;
    const size_t c1 = hms.find(':');
    if (c1 == std::string::npos) return false;
    const size_t c2 = hms.find(':', c1 + 1);
    if (!number(hms.substr(0, c1), h) || !number(hms.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1), mi))
        return false;
    if (c2 != std::string::npos && !number(hms.substr(c2 + 1), se)) return false;
    t.hour = h, t.minute = mi, t.second = se;
    if (t.day < 1 || t.day > DaysInMonth(t.year, t.month) || h > 23 || mi > 59 || se > 60 || t.year > 9999) return false;
    if (t.second == 60) t.second = 59;

    int offset = 0;
    if (tok.size() > k + 4) {
        const std::string z = tok[k + 4];
        if ((z[0] == '+' || z[0] == '-') && z.size() == 5) {
            int v = 0;
            if (!number(z.substr(1), v) || v % 100 > 59) return false;
            offset = (v / 100 * 3600 + v % 100 * 60) * (z[0] == '-' ? -1 : 1);
        } else {
            static const std::pair<const char*, int> kZones[] = {{"UT", 0}, {"GMT", 0}, {"Z", 0}, {"EST", -5}, {"EDT", -4},
                                                                 {"CST", -6}, {"CDT", -5}, {"MST", -7}, {"MDT", -6},
                                                                 {"PST", -8}, {"PDT", -7}};
            for (const auto& [name, hours] : kZones)
                if (EqualsIgnoreCase(z, name)) offset = hours * 3600;
            // Other (military, unknown) zones count as UTC, as RFC 5322 says.
        }
    }
    utc = ToEpoch(t) - offset;
    return true;
}

bool LooksLikeMessage(std::string_view bytes)
{
    bytes = SkipPreamble(bytes);
    std::string_view head = bytes.substr(0, std::min<size_t>(bytes.size(), 256 * 1024));
    size_t lead = 0;
    while (lead < head.size() && std::isspace(static_cast<unsigned char>(head[lead]))) ++lead;
    if (StartsWithIgnoreCase(head.substr(lead), "BEGIN:")) return false;
    // The very first line has to be a header field.
    const size_t colon = head.find(':');
    const size_t nl = head.find('\n');
    if (colon == std::string_view::npos || (nl != std::string_view::npos && nl < colon) ||
        !IsFieldName(head.substr(0, colon)))
        return false;
    std::vector<Header> h;
    SplitHeaders(head, h);
    static const char* kKnown[] = {"from", "date", "subject", "mime-version", "content-type", "received",
                                   "return-path", "message-id", "to", "x-mozilla-status"};
    for (const auto& x : h)
        for (const char* k : kKnown)
            if (x.name == k) return true;
    return false;
}

Message ParseMessage(std::string_view bytes, const ParseOptions& options)
{
    Message m;
    Walker w(m, options);
    w.Walk(SkipPreamble(bytes), 0, true);
    return m;
}

}  // namespace calcard
