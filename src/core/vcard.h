// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// vCard 2.1, 3.0 (RFC 2426) and 4.0 (RFC 6350) contacts.

#ifndef TCCV_CORE_VCARD_H
#define TCCV_CORE_VCARD_H

#include <string>
#include <vector>

#include "contentline.h"

namespace calcard {

struct Media {
    std::string mime;        // sniffed from the bytes for embedded data
    std::string data;        // embedded bytes (never fetched from a URI)
    std::string uri;         // external reference, shown but not loaded
    bool Embedded() const { return !data.empty(); }
};

struct Labeled {
    std::string value;                 // display text
    std::string uri;                   // link target, if any (mailto:, tel:, https:)
    std::vector<std::string> types;    // lower-case: home, work, cell, voice, ...
    std::string label;                 // Apple X-ABLabel or LABEL parameter
    int pref = 0;                      // 1 = most preferred; 0 = not stated
};

struct Address {
    std::vector<std::string> types;
    std::string label;                 // custom label (X-ABLabel)
    int pref = 0;
    std::string poBox, extended, street, locality, region, postalCode, country;
    std::string formatted;             // LABEL parameter (4.0) or LABEL property (2.1/3.0)
    std::string geo;                   // GEO parameter
};

struct PartialDate {
    bool valid = false;
    int year = 0, month = 0, day = 0;  // 0 = not given ("--0412" has no year)
    bool hasTime = false;
    int hour = 0, minute = 0;
    std::string text;                  // VALUE=text, or anything unparsable
};

struct Contact {
    std::string version;               // "2.1", "3.0", "4.0"
    std::string kind;                  // individual, group, org, location (4.0 KIND / X-ADDRESSBOOKSERVER-KIND)
    std::string formattedName;         // FN
    std::vector<std::string> alternativeNames;  // further FN values (other languages, ALTID)
    std::string family, given, additional, prefix, suffix;  // N
    std::vector<std::string> nicknames;
    std::string phoneticFamily, phoneticGiven;              // X-PHONETIC-* / SORT-AS hints
    Media photo, logo, sound;
    PartialDate birthday, anniversary;
    std::string birthPlace, deathPlace;
    PartialDate deathDate;
    std::string gender;                // "female", "male", ... plus identity text
    std::string pronouns;              // PRONOUNS (RFC 9554)
    std::vector<Address> addresses;
    std::vector<Labeled> phones, emails, ims, urls, languages, related, members, socialProfiles, calendarUris, keys;
    std::vector<Labeled> dates;        // X-ABDATE and similar custom dates
    std::string timeZone;
    bool hasGeo = false;
    double latitude = 0, longitude = 0;
    std::vector<std::string> titles, roles;
    std::vector<std::string> organization;  // name, then units
    std::vector<std::string> categories;
    std::vector<std::string> notes;
    std::string uid, rev, prodid, source, sortString, mailer, classification;
    std::vector<std::pair<std::string, std::string>> other;  // unknown / X- properties

    // The best name to show: FN, else N, else ORG, else an e-mail address.
    std::string DisplayName() const;
    // Initials for a placeholder avatar.
    std::string Initials() const;
};

std::vector<Contact> ContactsFromComponents(const std::vector<Component>& roots, std::vector<std::string>& warnings);

// "image/jpeg" etc. from magic bytes; "" if not a supported raster image.
std::string SniffImageMime(const std::string& bytes);

// Parses a vCard date ("1985-04-12", "19850412", "--0412", "--04-12",
// "1985-04-12T10:22:00Z", VALUE=text).
PartialDate ParsePartialDate(const Property& p);

}  // namespace calcard

#endif  // TCCV_CORE_VCARD_H
