// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Character-set and transfer-encoding helpers shared by every parser.
//
// Everything here is portable C++17 without any platform API: the parsers run
// on untrusted files inside Total Commander's process, and the same code is
// unit-tested and fuzzed on Linux (see CONTRIBUTING.md).

#ifndef TCCV_CORE_TEXT_H
#define TCCV_CORE_TEXT_H

#include <cstdint>
#include <string>
#include <string_view>

namespace calcard {

enum class Charset {
    Utf8,
    Windows1250,
    Windows1251,
    Windows1252,
    Iso8859_1,
    Iso8859_2,
    Iso8859_15,
    UsAscii,
    Unknown,
};

// Maps a CHARSET parameter value or code page name ("windows-1250", "cp1250",
// "ISO-8859-2", "latin2", "UTF-8", ...) to a Charset; Unknown if not supported.
Charset CharsetFromName(std::string_view name);

// The canonical name of a supported charset, for diagnostics.
const char* CharsetName(Charset cs);

// True if `bytes` is well-formed UTF-8 (no overlongs, no surrogates, <= U+10FFFF).
bool IsValidUtf8(std::string_view bytes);

// Converts `bytes` in `cs` to UTF-8. Ill-formed UTF-8 sequences and
// undefined code points become U+FFFD. Unknown is treated as Windows-1252.
std::string ToUtf8(std::string_view bytes, Charset cs);

// Decodes text whose charset is not declared: UTF-8 if well-formed, otherwise
// `fallback`.
std::string ToUtf8Guess(std::string_view bytes, Charset fallback);

// Converts a whole file to UTF-8 bytes if it is UTF-16 (BOM, or a NUL pattern
// typical of BEGIN:... written as UTF-16) and strips a UTF-8 BOM. Other input
// is returned unchanged: legacy 8-bit text is decoded later, per value, where
// a CHARSET parameter may say what it is.
std::string NormalizeFileEncoding(std::string_view bytes);

// Appends the UTF-8 encoding of code point `cp` (U+FFFD for invalid ones).
void AppendUtf8(std::string& out, char32_t cp);

// Decodes RFC 2045 quoted-printable (soft line breaks "=\r\n" / "=\n"
// included). Malformed escapes are kept literally.
std::string DecodeQuotedPrintable(std::string_view in);

// Decodes base64, ignoring whitespace; tolerates missing padding. Returns
// false on any other non-alphabet character.
bool DecodeBase64(std::string_view in, std::string& out);

std::string EncodeBase64(std::string_view in);

// ASCII-only case helpers (property and parameter names are ASCII).
std::string ToUpperAscii(std::string_view s);
std::string ToLowerAscii(std::string_view s);
bool EqualsIgnoreCase(std::string_view a, std::string_view b);
bool StartsWithIgnoreCase(std::string_view s, std::string_view prefix);

std::string_view TrimView(std::string_view s);
std::string Trim(std::string_view s);

// Removes C0 control characters other than TAB and LF from decoded text: CR
// is dropped (CRLF becomes LF), the others become a space.
std::string SanitizeText(std::string_view utf8);

// Removes the Unicode bidirectional embedding, override and isolate
// controls (U+202A-U+202E, U+2066-U+2069) from UTF-8 text. In a viewer
// they only serve to make text read other than it is stored, e.g. an
// attachment "report<RLO>fdp.exe" shown as "reportexe.pdf". Right-to-left
// scripts need none of them; the plain marks (LRM, RLM, ALM) stay.
std::string StripBidiControls(std::string_view utf8);

// Shortens UTF-8 text to at most `maxBytes` bytes without splitting a code
// point; appends an ellipsis when shortened.
std::string Ellipsize(std::string_view utf8, size_t maxBytes);

}  // namespace calcard

#endif  // TCCV_CORE_TEXT_H
