// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "check.h"
#include "text.h"

using namespace calcard;

TEST(CharsetNames)
{
    CHECK(CharsetFromName("windows-1250") == Charset::Windows1250);
    CHECK(CharsetFromName("CP1250") == Charset::Windows1250);
    CHECK(CharsetFromName(" ISO-8859-2 ") == Charset::Iso8859_2);
    CHECK(CharsetFromName("latin1") == Charset::Iso8859_1);
    CHECK(CharsetFromName("utf8") == Charset::Utf8);
    CHECK(CharsetFromName("KOI8-R") == Charset::Unknown);
}

TEST(LegacyCharsetsDecode)
{
    // "Žluťoučký" in windows-1250 and ISO-8859-2.
    CHECK_EQ(ToUtf8("\x8Elu\x9Dou\xE8k\xFD", Charset::Windows1250), std::string("Žluťoučký"));
    CHECK_EQ(ToUtf8("\xAElu\xBBou\xE8k\xFD", Charset::Iso8859_2), std::string("Žluťoučký"));
    CHECK_EQ(ToUtf8("caf\xE9", Charset::Iso8859_1), std::string("café"));
    CHECK_EQ(ToUtf8("\x80", Charset::Windows1252), std::string("€"));
    CHECK_EQ(ToUtf8("\x81", Charset::Windows1252), std::string("\xEF\xBF\xBD"));  // undefined in cp1252
    CHECK_EQ(ToUtf8("\xC1", Charset::UsAscii), std::string("\xEF\xBF\xBD"));
}

TEST(Utf8Validation)
{
    CHECK(IsValidUtf8("plain"));
    CHECK(IsValidUtf8("Příliš 🐴"));
    CHECK(!IsValidUtf8("\xC0\xAF"));          // overlong
    CHECK(!IsValidUtf8("\xED\xA0\x80"));      // surrogate
    CHECK(!IsValidUtf8("\xF4\x90\x80\x80"));  // > U+10FFFF
    CHECK(!IsValidUtf8("\xE2\x82"));          // truncated
    CHECK_EQ(ToUtf8("a\xFF" "b", Charset::Utf8), std::string("a\xEF\xBF\xBD" "b"));
    CHECK_EQ(ToUtf8Guess("Příliš", Charset::Windows1250), std::string("Příliš"));
    CHECK_EQ(ToUtf8Guess("P\xF8\xEDli\x9A", Charset::Windows1250), std::string("Příliš"));
}

TEST(FileEncodings)
{
    CHECK_EQ(NormalizeFileEncoding("\xEF\xBB\xBF" "BEGIN"), std::string("BEGIN"));
    const std::string le("\xFF\xFE" "B\0E\0\x0D\x01", 8);  // "BEč" in UTF-16 LE with BOM
    CHECK_EQ(NormalizeFileEncoding(le), std::string("BEč"));
    const std::string be("\xFE\xFF\0B\0E", 6);
    CHECK_EQ(NormalizeFileEncoding(be), std::string("BE"));
    const std::string noBom("B\0E\0G\0", 6);
    CHECK_EQ(NormalizeFileEncoding(noBom), std::string("BEG"));
    const std::string pair("\xFF\xFE\x3D\xD8\x34\xDC", 6);  // U+1F434 as a surrogate pair
    CHECK_EQ(NormalizeFileEncoding(pair), std::string("🐴"));
    const std::string lone("\xFF\xFE\x3D\xD8", 4);  // lone high surrogate
    CHECK_EQ(NormalizeFileEncoding(lone), std::string("\xEF\xBF\xBD"));
}

TEST(QuotedPrintable)
{
    CHECK_EQ(DecodeQuotedPrintable("Caf=C3=A9"), std::string("Café"));
    CHECK_EQ(DecodeQuotedPrintable("soft=\r\nbreak"), std::string("softbreak"));
    CHECK_EQ(DecodeQuotedPrintable("soft=  \nbreak"), std::string("softbreak"));
    CHECK_EQ(DecodeQuotedPrintable("bad=G1 end="), std::string("bad=G1 end"));
    CHECK_EQ(DecodeQuotedPrintable("=0D=0A"), std::string("\r\n"));
}

TEST(Base64)
{
    std::string out;
    CHECK(DecodeBase64("SGVs\r\n bG8=", out));
    CHECK_EQ(out, std::string("Hello"));
    CHECK(DecodeBase64("SGVsbG8", out));  // missing padding
    CHECK_EQ(out, std::string("Hello"));
    CHECK(!DecodeBase64("SGV*bG8=", out));
    CHECK(!DecodeBase64("SG==Vs", out));  // data after padding
    CHECK_EQ(EncodeBase64("Hello"), std::string("SGVsbG8="));
    CHECK_EQ(EncodeBase64(""), std::string(""));
    CHECK_EQ(EncodeBase64("ab"), std::string("YWI="));
}

TEST(TextHelpers)
{
    CHECK_EQ(SanitizeText("a\r\nb\x01" "c\td"), std::string("a\nb c\td"));
    CHECK_EQ(Ellipsize("Příliš", 2), std::string("P\xE2\x80\xA6"));  // never splits "ř"
    CHECK_EQ(Trim("  x \t"), std::string("x"));
    CHECK(EqualsIgnoreCase("Begin", "BEGIN"));
    CHECK(StartsWithIgnoreCase("MAILTO:a@b", "mailto:"));
}
