// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "text.h"

#include <cstring>

namespace calcard {

#include "charset_tables.inc"

namespace {

char AsciiUpper(char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; }
char AsciiLower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

const char16_t* UpperHalf(Charset cs)
{
    switch (cs) {
        case Charset::Windows1250: return kWindows1250;
        case Charset::Windows1251: return kWindows1251;
        case Charset::Iso8859_2:   return kIso8859_2;
        case Charset::Iso8859_15:  return kIso8859_15;
        case Charset::Windows1252:
        case Charset::Unknown:     return kWindows1252;
        default:                   return nullptr;
    }
}

// Decodes one UTF-8 sequence at s[i]; returns its length, or 0 if ill-formed.
size_t DecodeUtf8At(std::string_view s, size_t i, char32_t& cp)
{
    const auto b0 = static_cast<unsigned char>(s[i]);
    if (b0 < 0x80) { cp = b0; return 1; }
    size_t len;
    char32_t min;
    if (b0 >= 0xC2 && b0 <= 0xDF) { len = 2; cp = b0 & 0x1F; min = 0x80; }
    else if (b0 >= 0xE0 && b0 <= 0xEF) { len = 3; cp = b0 & 0x0F; min = 0x800; }
    else if (b0 >= 0xF0 && b0 <= 0xF4) { len = 4; cp = b0 & 0x07; min = 0x10000; }
    else return 0;
    if (i + len > s.size()) return 0;
    for (size_t k = 1; k < len; ++k) {
        const auto b = static_cast<unsigned char>(s[i + k]);
        if ((b & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (b & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return len;
}

int HexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

std::string Utf16ToUtf8(std::string_view bytes, bool bigEndian)
{
    std::string out;
    out.reserve(bytes.size() / 2);
    for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
        const auto lo = static_cast<unsigned char>(bytes[i + (bigEndian ? 1 : 0)]);
        const auto hi = static_cast<unsigned char>(bytes[i + (bigEndian ? 0 : 1)]);
        char32_t u = static_cast<char32_t>(hi << 8 | lo);
        if (u >= 0xD800 && u <= 0xDBFF && i + 3 < bytes.size()) {
            const auto lo2 = static_cast<unsigned char>(bytes[i + 2 + (bigEndian ? 1 : 0)]);
            const auto hi2 = static_cast<unsigned char>(bytes[i + 2 + (bigEndian ? 0 : 1)]);
            const char32_t u2 = static_cast<char32_t>(hi2 << 8 | lo2);
            if (u2 >= 0xDC00 && u2 <= 0xDFFF) {
                AppendUtf8(out, 0x10000 + ((u - 0xD800) << 10) + (u2 - 0xDC00));
                i += 2;
                continue;
            }
        }
        AppendUtf8(out, u);  // lone surrogates become U+FFFD inside AppendUtf8
    }
    return out;
}

}  // namespace

Charset CharsetFromName(std::string_view rawName)
{
    std::string n;
    for (char c : TrimView(rawName))
        if (c != '-' && c != '_' && c != ' ') n += AsciiLower(c);
    if (n == "utf8") return Charset::Utf8;
    if (n == "usascii" || n == "ascii") return Charset::UsAscii;
    if (n == "windows1250" || n == "cp1250" || n == "xcp1250") return Charset::Windows1250;
    if (n == "windows1251" || n == "cp1251" || n == "xcp1251") return Charset::Windows1251;
    if (n == "windows1252" || n == "cp1252" || n == "xcp1252") return Charset::Windows1252;
    if (n == "iso88591" || n == "latin1" || n == "l1") return Charset::Iso8859_1;
    if (n == "iso88592" || n == "latin2" || n == "l2") return Charset::Iso8859_2;
    if (n == "iso885915" || n == "latin9") return Charset::Iso8859_15;
    return Charset::Unknown;
}

const char* CharsetName(Charset cs)
{
    switch (cs) {
        case Charset::Utf8:        return "UTF-8";
        case Charset::Windows1250: return "windows-1250";
        case Charset::Windows1251: return "windows-1251";
        case Charset::Windows1252: return "windows-1252";
        case Charset::Iso8859_1:   return "ISO-8859-1";
        case Charset::Iso8859_2:   return "ISO-8859-2";
        case Charset::Iso8859_15:  return "ISO-8859-15";
        case Charset::UsAscii:     return "US-ASCII";
        case Charset::Unknown:     break;
    }
    return "unknown";
}

void AppendUtf8(std::string& out, char32_t cp)
{
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

bool IsValidUtf8(std::string_view s)
{
    for (size_t i = 0; i < s.size();) {
        char32_t cp;
        const size_t n = DecodeUtf8At(s, i, cp);
        if (n == 0) return false;
        i += n;
    }
    return true;
}

std::string ToUtf8(std::string_view bytes, Charset cs)
{
    std::string out;
    out.reserve(bytes.size() + bytes.size() / 4);
    if (cs == Charset::Utf8) {
        for (size_t i = 0; i < bytes.size();) {
            char32_t cp;
            const size_t n = DecodeUtf8At(bytes, i, cp);
            if (n == 0) { AppendUtf8(out, 0xFFFD); ++i; continue; }
            out.append(bytes.substr(i, n));
            i += n;
        }
        return out;
    }
    const char16_t* table = UpperHalf(cs);
    for (char ch : bytes) {
        const auto b = static_cast<unsigned char>(ch);
        if (b < 0x80) out += ch;
        else if (cs == Charset::Iso8859_1) AppendUtf8(out, b);
        else if (cs == Charset::UsAscii || !table) AppendUtf8(out, 0xFFFD);
        else AppendUtf8(out, table[b - 0x80]);
    }
    return out;
}

std::string ToUtf8Guess(std::string_view bytes, Charset fallback)
{
    if (IsValidUtf8(bytes)) return std::string(bytes);
    return ToUtf8(bytes, fallback == Charset::Utf8 ? Charset::Windows1252 : fallback);
}

std::string NormalizeFileEncoding(std::string_view b)
{
    auto at = [&](size_t i) { return static_cast<unsigned char>(b[i]); };
    if (b.size() >= 3 && at(0) == 0xEF && at(1) == 0xBB && at(2) == 0xBF) return std::string(b.substr(3));
    if (b.size() >= 2 && at(0) == 0xFF && at(1) == 0xFE) return Utf16ToUtf8(b.substr(2), false);
    if (b.size() >= 2 && at(0) == 0xFE && at(1) == 0xFF) return Utf16ToUtf8(b.substr(2), true);
    // BOM-less UTF-16: every file we accept starts with ASCII "BEGIN:" (after
    // optional blank lines), so a NUL in every other one of the first bytes
    // gives the byte order away.
    if (b.size() >= 4) {
        if (at(0) != 0 && at(1) == 0 && at(2) != 0 && at(3) == 0) return Utf16ToUtf8(b, false);
        if (at(0) == 0 && at(1) != 0 && at(2) == 0 && at(3) != 0) return Utf16ToUtf8(b, true);
    }
    return std::string(b);
}

std::string DecodeQuotedPrintable(std::string_view in)
{
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (c != '=') { out += c; continue; }
        // Soft line break: "=" followed by optional trailing whitespace and EOL.
        size_t j = i + 1;
        while (j < in.size() && (in[j] == ' ' || in[j] == '\t')) ++j;
        if (j < in.size() && (in[j] == '\r' || in[j] == '\n')) {
            if (in[j] == '\r' && j + 1 < in.size() && in[j + 1] == '\n') ++j;
            i = j;
            continue;
        }
        if (j == in.size()) { i = j; continue; }  // "=" at the very end
        if (i + 2 < in.size()) {
            const int hi = HexValue(in[i + 1]);
            const int lo = HexValue(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += static_cast<char>(hi << 4 | lo);
                i += 2;
                continue;
            }
        }
        out += c;  // malformed escape: keep it literally
    }
    return out;
}

bool DecodeBase64(std::string_view in, std::string& out)
{
    out.clear();
    out.reserve(in.size() * 3 / 4);
    uint32_t acc = 0;
    int bits = 0;
    bool padding = false;
    for (char c : in) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+' || c == '-') v = 62;  // '-' / '_': base64url, seen in the wild
        else if (c == '/' || c == '_') v = 63;
        else if (c == '=') { padding = true; continue; }
        else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        else return false;
        if (padding) return false;  // data after padding
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((acc >> bits) & 0xFF);
        }
    }
    return true;
}

std::string EncodeBase64(std::string_view in)
{
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        const uint32_t v = static_cast<uint32_t>(static_cast<unsigned char>(in[i])) << 16 |
                           static_cast<uint32_t>(static_cast<unsigned char>(in[i + 1])) << 8 |
                           static_cast<unsigned char>(in[i + 2]);
        out += kAlphabet[v >> 18];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += kAlphabet[v & 63];
    }
    if (i < in.size()) {
        uint32_t v = static_cast<uint32_t>(static_cast<unsigned char>(in[i])) << 16;
        if (i + 1 < in.size()) v |= static_cast<uint32_t>(static_cast<unsigned char>(in[i + 1])) << 8;
        out += kAlphabet[v >> 18];
        out += kAlphabet[(v >> 12) & 63];
        out += (i + 1 < in.size()) ? kAlphabet[(v >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

std::string ToUpperAscii(std::string_view s)
{
    std::string r(s);
    for (char& c : r) c = AsciiUpper(c);
    return r;
}

std::string ToLowerAscii(std::string_view s)
{
    std::string r(s);
    for (char& c : r) c = AsciiLower(c);
    return r;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (AsciiUpper(a[i]) != AsciiUpper(b[i])) return false;
    return true;
}

bool StartsWithIgnoreCase(std::string_view s, std::string_view prefix)
{
    return s.size() >= prefix.size() && EqualsIgnoreCase(s.substr(0, prefix.size()), prefix);
}

std::string_view TrimView(std::string_view s)
{
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

std::string Trim(std::string_view s) { return std::string(TrimView(s)); }

std::string SanitizeText(std::string_view s)
{
    // C0 controls other than TAB and LF carry no meaning in calendar or
    // contact text; CR is dropped (CRLF -> LF), the rest become spaces. DEL
    // and the C1 range are left to the renderer's escaping.
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        const auto b = static_cast<unsigned char>(c);
        if (b == '\r') continue;
        if (b < 0x20 && b != '\t' && b != '\n') out += ' ';
        else out += c;
    }
    return out;
}

std::string StripBidiControls(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (i + 2 < s.size() && static_cast<unsigned char>(s[i]) == 0xE2) {
            const auto b1 = static_cast<unsigned char>(s[i + 1]), b2 = static_cast<unsigned char>(s[i + 2]);
            if ((b1 == 0x80 && b2 >= 0xAA && b2 <= 0xAE) || (b1 == 0x81 && b2 >= 0xA6 && b2 <= 0xA9)) {
                i += 2;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

std::string Ellipsize(std::string_view s, size_t maxBytes)
{
    if (s.size() <= maxBytes) return std::string(s);
    size_t cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
    return std::string(s.substr(0, cut)) + "\xE2\x80\xA6";
}

}  // namespace calcard
