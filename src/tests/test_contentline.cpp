// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "check.h"
#include "contentline.h"

using namespace calcard;

namespace {
ParseResult Parse(const std::string& s, Charset legacy = Charset::Windows1252)
{
    ParseOptions o;
    o.legacyCharset = legacy;
    return ParseContentLines(s, o);
}
}  // namespace

TEST(UnfoldingAndLineEndings)
{
    // CRLF, LF and lone CR all end lines; space and tab continue them.
    const auto r = Parse("BEGIN:VCARD\r\nNOTE:one\r\n  two\n\tthree\rFN:X\nEND:VCARD");
    CHECK(r.warnings.empty());
    CHECK_EQ(r.roots.size(), size_t(1));
    CHECK_EQ(r.roots[0].Value("NOTE"), std::string("one twothree"));
    CHECK_EQ(r.roots[0].Value("FN"), std::string("X"));
}

TEST(FoldInsideMultibyteCharacter)
{
    const auto r = Parse("BEGIN:VEVENT\r\nSUMMARY:\xC5\r\n \xBD" "ena\r\nEND:VEVENT\r\n");
    CHECK_EQ(r.roots[0].Value("SUMMARY"), std::string("Žena"));
}

TEST(GroupsParamsAndQuotes)
{
    const auto r = Parse("BEGIN:VCARD\r\nitem1.TEL;type=CELL;TYPE=\"voice,pref\";X-A=\"a:b;c\":+1 555\r\nEND:VCARD\r\n");
    const Property* p = r.roots[0].Get("TEL");
    CHECK(p != nullptr);
    if (!p) return;
    CHECK_EQ(p->group, std::string("item1"));
    CHECK(p->HasType("cell"));
    CHECK(p->HasType("PREF"));
    CHECK_EQ(p->Types().size(), size_t(3));
    CHECK_EQ(p->ParamValue("X-A"), std::string("a:b;c"));
    CHECK_EQ(p->value, std::string("+1 555"));
}

TEST(CaretEncodingRfc6868)
{
    const auto r = Parse("BEGIN:VCARD\r\nADR;LABEL=\"a^nb ^'q^' ^^\":;;x;;;;\r\nEND:VCARD\r\n");
    CHECK_EQ(r.roots[0].Get("ADR")->ParamValue("LABEL"), std::string("a\nb \"q\" ^"));
}

TEST(VCard21BareParamsAndQuotedPrintable)
{
    const auto r = Parse(
        "BEGIN:VCARD\r\nVERSION:2.1\r\nTEL;WORK;VOICE:1\r\n"
        "N;CHARSET=WINDOWS-1250;QUOTED-PRINTABLE:P=F8=ED=\r\nkladov=E1;=8Eofie\r\n"
        "NOTE;ENCODING=QUOTED-PRINTABLE:line1=0D=0A=\r\nline2\r\nEND:VCARD\r\n");
    CHECK(r.warnings.empty());
    const Component& c = r.roots[0];
    CHECK(c.Get("TEL")->HasType("work"));
    CHECK(c.Get("TEL")->HasType("voice"));
    CHECK_EQ(c.Value("N"), std::string("Příkladová;Žofie"));
    CHECK_EQ(c.Value("NOTE"), std::string("line1\r\nline2"));
}

TEST(Base64Blocks)
{
    // vCard 2.1 style: unindented continuation lines ending with a blank line.
    const auto r = Parse("BEGIN:VCARD\r\nPHOTO;JPEG;BASE64:SGVs\r\nbG8s\r\nIHdvcmxk\r\n\r\nFN:A\r\nEND:VCARD\r\n");
    CHECK(r.warnings.empty());
    const Property* p = r.roots[0].Get("PHOTO");
    CHECK(p && p->isBinary);
    if (p) CHECK_EQ(p->binary, std::string("Hello, world"));
    CHECK_EQ(r.roots[0].Value("FN"), std::string("A"));
    // vCard 3.0 style: folded, ENCODING=b.
    const auto r3 = Parse("BEGIN:VCARD\r\nPHOTO;ENCODING=b;TYPE=JPEG:SGVs\r\n bG8=\r\nEND:VCARD\r\n");
    CHECK_EQ(r3.roots[0].Get("PHOTO")->binary, std::string("Hello"));
    // Broken base64 is kept as text with a warning.
    const auto bad = Parse("BEGIN:VCARD\r\nKEY;ENCODING=b:not*base64\r\nEND:VCARD\r\n");
    CHECK_EQ(bad.warnings.size(), size_t(1));
    CHECK(!bad.roots[0].Get("KEY")->isBinary);
}

TEST(CharsetsPerValue)
{
    // Undeclared 8-bit text falls back to the legacy charset; declared text wins.
    const auto r = Parse("BEGIN:VEVENT\r\nSUMMARY:\x8Elu\x9D\r\nLOCATION;CHARSET=ISO-8859-2:\xAElu\xBB\r\nEND:VEVENT\r\n",
                         Charset::Windows1250);
    CHECK_EQ(r.roots[0].Value("SUMMARY"), std::string("Žluť"));
    CHECK_EQ(r.roots[0].Value("LOCATION"), std::string("Žluť"));
}

TEST(NestingAndRecovery)
{
    const auto r = Parse(
        "garbage line\r\nX:outside\r\nBEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nBEGIN:VALARM\r\nACTION:DISPLAY\r\n"
        "END:VEVENT\r\nEND:VCALENDAR\r\nEND:VTODO\r\nBEGIN:VCARD\r\nFN:open\r\n");
    CHECK_EQ(r.roots.size(), size_t(2));
    CHECK_EQ(r.roots[0].children.size(), size_t(1));
    CHECK_EQ(r.roots[0].children[0].children.size(), size_t(1));  // VALARM closed implicitly
    CHECK_EQ(r.roots[1].Value("FN"), std::string("open"));
    CHECK_EQ(r.warnings.size(), size_t(5));
}

TEST(DepthLimit)
{
    std::string s;
    for (int i = 0; i < 40; ++i) s += "BEGIN:X\r\n";
    s += "P:deep\r\n";
    for (int i = 0; i < 40; ++i) s += "END:X\r\n";
    ParseOptions o;
    o.maxDepth = 8;
    const auto r = ParseContentLines(s, o);
    CHECK_EQ(r.roots.size(), size_t(1));
    size_t depth = 0;
    const Component* c = &r.roots[0];
    while (!c->children.empty()) { c = &c->children[0]; ++depth; }
    CHECK_EQ(depth, size_t(7));
}

TEST(WarningsAreCapped)
{
    std::string s;
    for (int i = 0; i < 500; ++i) s += "junk\r\n";
    const auto r = Parse(s);
    CHECK_EQ(r.warnings.size(), size_t(51));
}

TEST(ValueHelpers)
{
    const auto parts = SplitEscaped("a\\;b;c,d", ';');
    CHECK_EQ(parts.size(), size_t(2));
    CHECK_EQ(parts[0], std::string("a\\;b"));
    CHECK_EQ(Unescape("x\\,y\\;z\\\\w\\nv\\Nu"), std::string("x,y;z\\w\nv\nu"));
    const auto list = ListValue("one, two\\,half ,,three");
    CHECK_EQ(list.size(), size_t(3));
    CHECK_EQ(list[1], std::string("two,half"));
}
