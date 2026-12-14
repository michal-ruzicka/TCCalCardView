// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "check.h"
#include "document.h"

using namespace calcard;

namespace {
Contact One(const std::string& body)
{
    const Document d = ParseDocument("BEGIN:VCARD\r\n" + body + "END:VCARD\r\n");
    return d.contacts.empty() ? Contact{} : d.contacts.front();
}
}  // namespace

TEST(NamesAndOrganization)
{
    const Contact c = One("VERSION:4.0\r\nFN:Dr. Jane Q. Example\r\nFN;LANGUAGE=cs:Jana Příkladová\r\n"
                          "N:Example;Jane;Quinn,Q.;Dr.;Jr.\r\nORG:Example Corp.;R\\;D;Lab 2\r\nNICKNAME:JJ,Janie\r\n");
    CHECK_EQ(c.DisplayName(), std::string("Dr. Jane Q. Example"));
    CHECK_EQ(c.family, std::string("Example"));
    CHECK_EQ(c.additional, std::string("Quinn Q."));
    CHECK_EQ(c.organization.size(), size_t(3));
    CHECK_EQ(c.organization[1], std::string("R;D"));
    CHECK_EQ(c.nicknames.size(), size_t(2));
    CHECK_EQ(c.alternativeNames.size(), size_t(1));
    CHECK_EQ(c.alternativeNames[0], std::string("Jana Příkladová (cs)"));
    CHECK_EQ(c.Initials(), std::string("JE"));
}

TEST(DisplayNameFallbacks)
{
    CHECK_EQ(One("VERSION:2.1\r\nN:Doe;John;;;\r\n").DisplayName(), std::string("John Doe"));
    CHECK_EQ(One("VERSION:2.1\r\nORG:Acme Example\r\n").DisplayName(), std::string("Acme Example"));
    CHECK_EQ(One("VERSION:2.1\r\nEMAIL:x@example.com\r\n").DisplayName(), std::string("x@example.com"));
    CHECK_EQ(One("VERSION:2.1\r\n").DisplayName(), std::string("(no name)"));
    CHECK_EQ(One("VERSION:4.0\r\nFN:Žofie Ukázková\r\n").Initials(), std::string("ŽU"));
}

TEST(PhonesEmailsAndPreference)
{
    const Contact c = One("VERSION:3.0\r\nFN:A\r\nTEL;TYPE=work:1\r\nTEL;TYPE=cell,pref:2\r\n"
                          "TEL;VALUE=uri;PREF=1:tel:+1-202-555-0110;ext=7\r\nEMAIL;TYPE=INTERNET:a@example.com\r\n"
                          "EMAIL:mailto:b@example.com\r\n");
    CHECK_EQ(c.phones.size(), size_t(3));
    CHECK_EQ(c.phones[0].value, std::string("2"));               // TYPE=pref -> first
    CHECK_EQ(c.phones[1].value, std::string("+1-202-555-0110 ext. 7"));
    CHECK_EQ(c.phones[1].uri, std::string("tel:+1-202-555-0110"));
    CHECK_EQ(c.phones[0].types.size(), size_t(1));               // "pref" is not a shown type
    CHECK_EQ(c.emails[0].types.size(), size_t(0));               // nor is "internet"
    CHECK_EQ(c.emails[1].value, std::string("b@example.com"));
    CHECK_EQ(c.emails[1].uri, std::string("mailto:b@example.com"));
}

TEST(AppleGroupsAndLabels)
{
    const Contact c = One("VERSION:3.0\r\nFN:A\r\nitem1.TEL:1\r\nitem1.X-ABLabel:_$!<Mobile>!$_\r\n"
                          "ITEM2.URL:https://example.com\r\nitem2.X-ABLabel:Blog\r\n"
                          "item3.X-ABDATE:2010-06-12\r\nitem3.X-ABLabel:_$!<Anniversary>!$_\r\n");
    CHECK_EQ(c.phones[0].label, std::string("Mobile"));
    CHECK_EQ(c.urls[0].label, std::string("Blog"));
    CHECK_EQ(c.dates.size(), size_t(1));
    CHECK_EQ(c.dates[0].value, std::string("2010-06-12"));
}

TEST(Addresses)
{
    const Contact c = One("VERSION:3.0\r\nFN:A\r\nADR;TYPE=home:;Flat 3;1 Lane\\nBack door;Town;Region;12345;Land\r\n"
                          "LABEL;TYPE=home:1 Lane\\nTown\r\nLABEL;TYPE=work:Elsewhere 5\r\n");
    CHECK_EQ(c.addresses.size(), size_t(2));
    CHECK_EQ(c.addresses[0].street, std::string("1 Lane\nBack door"));
    CHECK_EQ(c.addresses[0].formatted, std::string("1 Lane\nTown"));
    CHECK_EQ(c.addresses[1].formatted, std::string("Elsewhere 5"));
    const Contact v4 = One("VERSION:4.0\r\nFN:A\r\nADR;LABEL=\"Line 1\\nLine 2\";GEO=\"geo:1,2\":;;S;;;;\r\n");
    CHECK_EQ(v4.addresses[0].formatted, std::string("Line 1\nLine 2"));
    CHECK_EQ(v4.addresses[0].label, std::string(""));
    CHECK_EQ(v4.addresses[0].geo, std::string("geo:1,2"));
}

TEST(Dates)
{
    Contact c = One("VERSION:4.0\r\nFN:A\r\nBDAY:--0412\r\nANNIVERSARY:20090808T1430-0500\r\n");
    CHECK(c.birthday.valid && c.birthday.year == 0 && c.birthday.month == 4 && c.birthday.day == 12);
    CHECK(c.anniversary.valid && c.anniversary.year == 2009 && c.anniversary.hasTime);
    c = One("VERSION:4.0\r\nFN:A\r\nBDAY;VALUE=text:circa 1800\r\nDEATHDATE:1871\r\n");
    CHECK_EQ(c.birthday.text, std::string("circa 1800"));
    CHECK(c.deathDate.year == 1871 && c.deathDate.month == 0);
    c = One("VERSION:3.0\r\nFN:A\r\nBDAY:1985-04-12\r\n");
    CHECK(c.birthday.year == 1985 && c.birthday.day == 12);
    c = One("VERSION:3.0\r\nFN:A\r\nBDAY:not a date\r\n");
    CHECK_EQ(c.birthday.text, std::string("not a date"));
}

TEST(PhotosAreSniffedNotTrusted)
{
    // A PNG declared as JPEG is shown as PNG; text pretending to be an image is dropped.
    const std::string png = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC";
    Contact c = One("VERSION:3.0\r\nFN:A\r\nPHOTO;ENCODING=b;TYPE=JPEG:" + png + "\r\n");
    CHECK_EQ(c.photo.mime, std::string("image/png"));
    CHECK(c.photo.Embedded());
    c = One("VERSION:4.0\r\nFN:A\r\nPHOTO:data:image/jpeg;base64,PHNjcmlwdD5hbGVydCgxKTwvc2NyaXB0Pg==\r\n");
    CHECK(!c.photo.Embedded());
    c = One("VERSION:4.0\r\nFN:A\r\nPHOTO:https://example.com/a.jpg\r\n");
    CHECK_EQ(c.photo.uri, std::string("https://example.com/a.jpg"));
    CHECK(!c.photo.Embedded());
    CHECK_EQ(SniffImageMime(std::string("GIF89a....", 10)), std::string("image/gif"));
    CHECK_EQ(SniffImageMime("\xFF\xD8\xFF\xE0"), std::string("image/jpeg"));
    CHECK_EQ(SniffImageMime("<svg"), std::string(""));
}

TEST(KindsMembersAndOther)
{
    const Contact g = One("VERSION:4.0\r\nKIND:group\r\nFN:G\r\nMEMBER:urn:uuid:abc\r\nMEMBER:mailto:x@example.com\r\n"
                          "X-CUSTOM:value\r\nGENDER:F;she/her\r\nPRONOUNS:she/her\r\nTZ:-05:00\r\nGEO:geo:1.5,-2.25\r\n");
    CHECK_EQ(g.kind, std::string("group"));
    CHECK_EQ(g.members.size(), size_t(2));
    CHECK_EQ(g.members[0].value, std::string("abc"));
    CHECK_EQ(g.members[1].uri, std::string("mailto:x@example.com"));
    CHECK_EQ(g.other.size(), size_t(1));
    CHECK_EQ(g.gender, std::string("female (she/her)"));
    CHECK_EQ(g.pronouns, std::string("she/her"));
    CHECK_EQ(g.timeZone, std::string("UTC-05:00"));
    CHECK(g.hasGeo && g.latitude == 1.5 && g.longitude == -2.25);
    const Contact o = One("VERSION:3.0\r\nFN:Co\r\nX-ABShowAs:COMPANY\r\nGEO:10;20\r\n");
    CHECK_EQ(o.kind, std::string("org"));
    CHECK(o.hasGeo && o.latitude == 10 && o.longitude == 20);
}

TEST(MissingFnWarns)
{
    const Document d = ParseDocument("BEGIN:VCARD\r\nVERSION:3.0\r\nN:Doe;John\r\nEND:VCARD\r\n");
    CHECK_EQ(d.warnings.size(), size_t(1));
    const Document d21 = ParseDocument("BEGIN:VCARD\r\nVERSION:2.1\r\nN:Doe;John\r\nEND:VCARD\r\n");
    CHECK(d21.warnings.empty());
}
