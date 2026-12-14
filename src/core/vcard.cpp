// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include "vcard.h"

#include "datetime.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace calcard {

namespace {

// Apple writes standard labels as "_$!<HomePage>!$_".
std::string CleanAppleLabel(const std::string& s)
{
    if (s.size() > 8 && s.compare(0, 4, "_$!<") == 0 && s.compare(s.size() - 4, 4, ">!$_") == 0)
        return s.substr(4, s.size() - 8);
    return s;
}

// Parses "data:image/jpeg;base64,...." into bytes and declared type.
bool ParseDataUri(const std::string& uri, std::string& mime, std::string& bytes)
{
    if (!StartsWithIgnoreCase(uri, "data:")) return false;
    const size_t comma = uri.find(',');
    if (comma == std::string::npos) return false;
    const std::string meta = uri.substr(5, comma - 5);
    const std::string payload = uri.substr(comma + 1);
    const bool b64 = ToLowerAscii(meta).find(";base64") != std::string::npos;
    mime = ToLowerAscii(meta.substr(0, meta.find(';')));
    if (b64) return DecodeBase64(payload, bytes);
    // Percent-encoded data (rare for images, but legal).
    bytes.clear();
    for (size_t i = 0; i < payload.size(); ++i) {
        if (payload[i] == '%' && i + 2 < payload.size()) {
            bytes += static_cast<char>(std::strtol(payload.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            bytes += payload[i];
        }
    }
    return true;
}

Media MediaFrom(const Property& p, bool image)
{
    Media m;
    if (p.isBinary) {
        m.data = p.binary;
    } else {
        const std::string v = Trim(p.value);
        std::string declared, bytes;
        if (ParseDataUri(v, declared, bytes)) {
            m.data = bytes;
            m.mime = declared;
        } else {
            m.uri = v;
        }
    }
    if (m.Embedded()) {
        if (image) {
            m.mime = SniffImageMime(m.data);
            if (m.mime.empty()) m.data.clear();  // not an image we would show: drop it
        } else if (m.mime.empty()) {
            m.mime = ToLowerAscii(p.ParamValue("TYPE"));
        }
    }
    return m;
}

int PrefOf(const Property& p, const std::vector<std::string>& types)
{
    const std::string pv = p.ParamValue("PREF");
    if (!pv.empty()) {
        const int n = std::atoi(pv.c_str());
        if (n >= 1 && n <= 100) return n;
    }
    for (const auto& t : types)
        if (t == "pref") return 1;
    return 0;
}

std::vector<std::string> CleanTypes(const Property& p)
{
    std::vector<std::string> out;
    for (const auto& t : p.Types()) {
        // Transport detail that says nothing to a reader.
        if (t == "pref" || t == "internet" || t == "x400") continue;
        out.push_back(t);
    }
    return out;
}

std::string StripScheme(const std::string& v, const char* scheme)
{
    return StartsWithIgnoreCase(v, scheme) ? v.substr(std::char_traits<char>::length(scheme)) : v;
}

void SortByPref(std::vector<Labeled>& v)
{
    std::stable_sort(v.begin(), v.end(), [](const Labeled& a, const Labeled& b) {
        return (a.pref == 0 ? 101 : a.pref) < (b.pref == 0 ? 101 : b.pref);
    });
}

std::string JoinComponent(const std::string& raw, const char* sep = " ")
{
    std::string out;
    for (const auto& item : ListValue(raw, ','))
        out += (out.empty() ? "" : sep) + item;
    return out;
}

bool ParseGeo(std::string v, double& lat, double& lon)
{
    v = Trim(v);
    if (StartsWithIgnoreCase(v, "geo:")) v = v.substr(4);
    const size_t q = v.find_first_of(";?");  // geo:lat,lon;u=35 or 3.0's lat;lon
    std::string a, b;
    const size_t comma = v.find(',');
    if (comma != std::string::npos && (q == std::string::npos || comma < q)) {
        a = v.substr(0, comma);
        b = v.substr(comma + 1, q == std::string::npos ? std::string::npos : q - comma - 1);
    } else if (q != std::string::npos && v[q] == ';') {
        a = v.substr(0, q);
        b = v.substr(q + 1);
    } else {
        return false;
    }
    char* e1 = nullptr;
    char* e2 = nullptr;
    a = Trim(a);
    b = Trim(b);
    lat = std::strtod(a.c_str(), &e1);
    lon = std::strtod(b.c_str(), &e2);
    if (a.empty() || b.empty() || !e1 || *e1 || !e2 || *e2) return false;
    return lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180;
}

}  // namespace

std::string SniffImageMime(const std::string& b)
{
    auto at = [&](size_t i) { return i < b.size() ? static_cast<unsigned char>(b[i]) : 0; };
    if (at(0) == 0xFF && at(1) == 0xD8 && at(2) == 0xFF) return "image/jpeg";
    if (b.size() >= 8 && b.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0) return "image/png";
    if (b.size() >= 6 && (b.compare(0, 6, "GIF87a") == 0 || b.compare(0, 6, "GIF89a") == 0)) return "image/gif";
    if (b.size() >= 12 && b.compare(0, 4, "RIFF") == 0 && b.compare(8, 4, "WEBP") == 0) return "image/webp";
    if (b.size() >= 26 && at(0) == 'B' && at(1) == 'M') return "image/bmp";
    return "";
}

PartialDate ParsePartialDate(const Property& p)
{
    PartialDate d;
    std::string v = Trim(TextValue(p.value));
    if (v.empty()) return d;
    if (EqualsIgnoreCase(p.ParamValue("VALUE"), "text")) {
        d.valid = true;
        d.text = v;
        return d;
    }
    std::string datePart = v, timePart;
    const size_t t = v.find_first_of("Tt");
    if (t != std::string::npos) {
        datePart = v.substr(0, t);
        timePart = v.substr(t + 1);
    }
    auto num = [](const std::string& s, size_t pos, size_t n, int& out) {
        if (pos + n > s.size()) return false;
        out = 0;
        for (size_t i = pos; i < pos + n; ++i) {
            if (s[i] < '0' || s[i] > '9') return false;
            out = out * 10 + (s[i] - '0');
        }
        return true;
    };
    bool ok = false;
    if (datePart.rfind("---", 0) == 0) {  // ---DD
        ok = datePart.size() == 5 && num(datePart, 3, 2, d.day);
    } else if (datePart.rfind("--", 0) == 0) {  // --MMDD, --MM-DD, --MM
        std::string r;
        for (char c : datePart.substr(2)) if (c != '-') r += c;
        ok = (r.size() == 4 && num(r, 0, 2, d.month) && num(r, 2, 2, d.day)) || (r.size() == 2 && num(r, 0, 2, d.month));
    } else {
        std::string r;
        for (char c : datePart) if (c != '-') r += c;
        if (r.size() == 8) ok = num(r, 0, 4, d.year) && num(r, 4, 2, d.month) && num(r, 6, 2, d.day);
        else if (r.size() == 6) ok = num(r, 0, 4, d.year) && num(r, 4, 2, d.month);
        else if (r.size() == 4) ok = num(r, 0, 4, d.year);
        else if (r.empty() && !timePart.empty()) ok = true;  // time only
    }
    if (ok && (d.month < 0 || d.month > 12 || d.day < 0 || d.day > 31)) ok = false;
    if (ok && !timePart.empty()) {
        std::string r;
        for (char c : timePart) if (c != ':') r += c;
        if (num(r, 0, 2, d.hour) && num(r, 2, 2, d.minute) && d.hour < 24 && d.minute < 60) d.hasTime = true;
    }
    if (!ok) d.text = v;
    d.valid = true;
    return d;
}

std::string Contact::DisplayName() const
{
    if (!formattedName.empty()) return formattedName;
    std::string n;
    for (const std::string* part : {&prefix, &given, &additional, &family, &suffix})
        if (!part->empty()) n += (n.empty() ? "" : " ") + *part;
    if (!n.empty()) return n;
    if (!organization.empty() && !organization.front().empty()) return organization.front();
    if (!nicknames.empty()) return nicknames.front();
    if (!emails.empty()) return emails.front().value;
    if (!phones.empty()) return phones.front().value;
    return "(no name)";
}

std::string Contact::Initials() const
{
    auto firstChar = [](const std::string& s) -> std::string {
        for (size_t i = 0; i < s.size(); ++i) {
            const auto c = static_cast<unsigned char>(s[i]);
            if (c == ' ' || c == '(' || c == '"' || c == '\'') continue;
            size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            std::string r = s.substr(i, n);
            if (r.size() == 1) r = ToUpperAscii(r);
            return r;
        }
        return "";
    };
    if (kind != "org" && (!given.empty() || !family.empty()))
        return firstChar(given) + firstChar(family);
    const std::string dn = DisplayName();
    std::string out = firstChar(dn);
    const size_t sp = dn.find_last_of(' ');
    if (sp != std::string::npos && sp + 1 < dn.size()) out += firstChar(dn.substr(sp + 1));
    return out;
}

std::vector<Contact> ContactsFromComponents(const std::vector<Component>& roots, std::vector<std::string>& warnings)
{
    std::vector<Contact> out;
    for (const auto& comp : roots) {
        if (comp.name != "VCARD") continue;
        Contact c;
        c.version = Trim(comp.Value("VERSION"));

        std::map<std::string, std::string> groupLabels;
        for (const auto& p : comp.props)
            if (p.name == "X-ABLABEL" && !p.group.empty())
                groupLabels[ToLowerAscii(p.group)] = CleanAppleLabel(Trim(TextValue(p.value)));
        auto labelOf = [&](const Property& p) {
            std::string l = p.group.empty() ? std::string() : groupLabels[ToLowerAscii(p.group)];
            if (l.empty()) l = p.ParamValue("LABEL");  // 4.0 allows LABEL on several properties
            return l;
        };
        auto labeled = [&](const Property& p, std::string value, std::string uri) {
            Labeled l;
            l.value = std::move(value);
            l.uri = std::move(uri);
            const auto allTypes = p.Types();
            l.types = CleanTypes(p);
            l.pref = PrefOf(p, allTypes);
            l.label = labelOf(p);
            return l;
        };
        std::vector<std::pair<std::vector<std::string>, std::string>> looseLabels;  // 2.1/3.0 LABEL

        for (const auto& p : comp.props) {
            const std::string& n = p.name;
            const std::string text = p.isBinary ? std::string() : Trim(TextValue(p.value));
            if (n == "VERSION" || n == "X-ABLABEL" || n == "CLIENTPIDMAP" || n == "X-ABADR") continue;
            if (n == "FN") {
                if (c.formattedName.empty()) c.formattedName = text;
                else if (!text.empty()) {
                    const std::string lang = p.ParamValue("LANGUAGE");
                    c.alternativeNames.push_back(lang.empty() ? text : text + " (" + lang + ")");
                }
            }
            else if (n == "N") {
                auto parts = SplitEscaped(p.value, ';');
                parts.resize(5);
                c.family = JoinComponent(parts[0]);
                c.given = JoinComponent(parts[1]);
                c.additional = JoinComponent(parts[2]);
                c.prefix = JoinComponent(parts[3]);
                c.suffix = JoinComponent(parts[4], ", ");
                const std::string sortAs = p.ParamValue("SORT-AS");
                if (!sortAs.empty() && c.sortString.empty()) c.sortString = sortAs;
            }
            else if (n == "NICKNAME") { for (auto& v : ListValue(p.value)) c.nicknames.push_back(v); }
            else if (n == "X-PHONETIC-FIRST-NAME") c.phoneticGiven = text;
            else if (n == "X-PHONETIC-LAST-NAME") c.phoneticFamily = text;
            else if (n == "PHOTO") { if (!c.photo.Embedded() && c.photo.uri.empty()) c.photo = MediaFrom(p, true); }
            else if (n == "LOGO") { if (!c.logo.Embedded() && c.logo.uri.empty()) c.logo = MediaFrom(p, true); }
            else if (n == "SOUND") c.sound = MediaFrom(p, false);
            else if (n == "BDAY") c.birthday = ParsePartialDate(p);
            else if (n == "ANNIVERSARY" || n == "X-ANNIVERSARY" || n == "X-EVOLUTION-ANNIVERSARY" || n == "X-MS-ANNIVERSARY") {
                if (!c.anniversary.valid) c.anniversary = ParsePartialDate(p);
            }
            else if (n == "DEATHDATE") c.deathDate = ParsePartialDate(p);
            else if (n == "BIRTHPLACE") c.birthPlace = text;
            else if (n == "DEATHPLACE") c.deathPlace = text;
            else if (n == "GENDER" || n == "X-GENDER") {
                auto parts = SplitEscaped(p.value, ';');
                std::string sex = ToUpperAscii(Trim(TextValue(parts[0])));
                std::string g = sex == "M" ? "male" : sex == "F" ? "female" : sex == "O" ? "other"
                              : sex == "N" ? "not applicable" : sex == "U" ? "unknown" : Trim(TextValue(parts[0]));
                if (parts.size() > 1) {
                    const std::string identity = Trim(TextValue(parts[1]));
                    if (!identity.empty()) g += g.empty() ? identity : " (" + identity + ")";
                }
                c.gender = g;
            }
            else if (n == "ADR") {
                auto parts = SplitEscaped(p.value, ';');
                parts.resize(7);
                Address a;
                a.types = CleanTypes(p);
                a.pref = PrefOf(p, p.Types());
                // Only a group label names an address; ADR's LABEL parameter is
                // the formatted address itself (vCard 4.0).
                a.label = p.group.empty() ? std::string() : groupLabels[ToLowerAscii(p.group)];
                a.poBox = JoinComponent(parts[0], ", ");
                a.extended = JoinComponent(parts[1], ", ");
                a.street = JoinComponent(parts[2], "\n");
                a.locality = JoinComponent(parts[3], ", ");
                a.region = JoinComponent(parts[4], ", ");
                a.postalCode = JoinComponent(parts[5], ", ");
                a.country = JoinComponent(parts[6], ", ");
                a.formatted = SanitizeText(Unescape(p.ParamValue("LABEL")));
                a.geo = p.ParamValue("GEO");
                c.addresses.push_back(std::move(a));
            }
            else if (n == "LABEL") looseLabels.emplace_back(CleanTypes(p), SanitizeText(Unescape(p.value)));
            else if (n == "TEL") {
                std::string v = text, uri;
                if (StartsWithIgnoreCase(v, "tel:")) {
                    // tel:+1-202-555-0110;ext=102 -> "+1-202-555-0110 ext. 102"
                    v = StripScheme(v, "tel:");
                    const size_t semi = v.find(';');
                    uri = "tel:" + v.substr(0, semi);
                    if (semi != std::string::npos) {
                        const std::string params = ToLowerAscii(v.substr(semi));
                        const size_t ext = params.find(";ext=");
                        std::string number = v.substr(0, semi);
                        if (ext != std::string::npos) {
                            const size_t end = params.find(';', ext + 1);
                            number += " ext. " + v.substr(semi + ext + 5, end == std::string::npos ? std::string::npos : end - ext - 5);
                        }
                        v = number;
                    }
                }
                else {
                    std::string digits;
                    for (char ch : v) if ((ch >= '0' && ch <= '9') || (ch == '+' && digits.empty())) digits += ch;
                    if (!digits.empty()) uri = "tel:" + digits;
                }
                c.phones.push_back(labeled(p, v, uri));
            }
            else if (n == "EMAIL") {
                std::string v = StripScheme(text, "mailto:");
                c.emails.push_back(labeled(p, v, v.find('@') != std::string::npos ? "mailto:" + v : std::string()));
            }
            else if (n == "IMPP") {
                const size_t colon = text.find(':');
                Labeled l = labeled(p, colon != std::string::npos ? text.substr(colon + 1) : text, text);
                if (l.label.empty()) l.label = p.ParamValue("X-SERVICE-TYPE");
                if (l.label.empty() && colon != std::string::npos) l.label = text.substr(0, colon);
                c.ims.push_back(std::move(l));
            }
            else if (n == "X-AIM" || n == "X-ICQ" || n == "X-JABBER" || n == "X-MSN" || n == "X-YAHOO" ||
                     n == "X-SKYPE" || n == "X-SKYPE-USERNAME" || n == "X-GOOGLE-TALK" || n == "X-GADUGADU" ||
                     n == "X-QQ" || n == "X-GROUPWISE" || n == "X-MATRIX") {
                Labeled l = labeled(p, text, "");
                if (l.label.empty()) l.label = ToLowerAscii(n.substr(2));
                c.ims.push_back(std::move(l));
            }
            else if (n == "URL") {
                const bool web = StartsWithIgnoreCase(text, "http://") || StartsWithIgnoreCase(text, "https://");
                c.urls.push_back(labeled(p, text, web ? text : std::string()));
            }
            else if (n == "X-SOCIALPROFILE" || n == "SOCIALPROFILE") {
                Labeled l = labeled(p, text, "");
                if (l.label.empty()) l.label = p.ParamValue("SERVICE-TYPE");
                std::string user = p.ParamValue("X-USER");
                if (user.empty()) user = p.ParamValue("USERNAME");
                if (!user.empty()) l.value = user + (text.empty() ? "" : "  (" + text + ")");
                if (StartsWithIgnoreCase(text, "http://") || StartsWithIgnoreCase(text, "https://")) l.uri = text;
                if (l.label.empty() && !l.types.empty()) l.label = l.types.front();
                c.socialProfiles.push_back(std::move(l));
            }
            else if (n == "LANG") c.languages.push_back(labeled(p, text, ""));
            else if (n == "TZ") {
                int offset = 0;
                c.timeZone = ParseUtcOffset(text, offset) ? "UTC" + text : text;
            }
            else if (n == "PRONOUNS") { if (c.pronouns.empty()) c.pronouns = text; }
            else if (n == "GEO") c.hasGeo = ParseGeo(text, c.latitude, c.longitude);
            else if (n == "TITLE") c.titles.push_back(text);
            else if (n == "ROLE") c.roles.push_back(text);
            else if (n == "ORG") {
                c.organization.clear();
                for (const auto& part : SplitEscaped(p.value, ';')) c.organization.push_back(Trim(TextValue(part)));
                while (!c.organization.empty() && c.organization.back().empty()) c.organization.pop_back();
            }
            else if (n == "CATEGORIES") { for (auto& v : ListValue(p.value)) c.categories.push_back(v); }
            else if (n == "NOTE") c.notes.push_back(SanitizeText(Unescape(p.value)));
            else if (n == "KIND" || n == "X-ADDRESSBOOKSERVER-KIND") c.kind = ToLowerAscii(text);
            else if (n == "X-ABSHOWAS") { if (EqualsIgnoreCase(text, "COMPANY") && c.kind.empty()) c.kind = "org"; }
            else if (n == "MEMBER" || n == "X-ADDRESSBOOKSERVER-MEMBER") {
                std::string v = StripScheme(StripScheme(text, "mailto:"), "urn:uuid:");
                c.members.push_back(labeled(p, v, StartsWithIgnoreCase(text, "mailto:") ? text : std::string()));
            }
            else if (n == "RELATED" || n == "X-ABRELATEDNAMES") {
                std::string v = text;
                std::string uri;
                if (StartsWithIgnoreCase(v, "mailto:")) { uri = v; v = StripScheme(v, "mailto:"); }
                else if (StartsWithIgnoreCase(v, "urn:uuid:")) v = StripScheme(v, "urn:uuid:");
                else if (StartsWithIgnoreCase(v, "http://") || StartsWithIgnoreCase(v, "https://")) uri = v;
                Labeled l = labeled(p, v, uri);
                if (l.label.empty() && !l.types.empty()) l.label = l.types.front();
                c.related.push_back(std::move(l));
            }
            else if (n == "X-ABDATE") {
                const PartialDate d = ParsePartialDate(p);
                Labeled l = labeled(p, text, "");
                if (d.valid && d.text.empty() && d.month > 0) {
                    l.value = (d.year > 0 ? std::to_string(d.year) + "-" : std::string("--")) +
                              (d.month < 10 ? "0" : "") + std::to_string(d.month) + "-" + (d.day < 10 ? "0" : "") + std::to_string(d.day);
                }
                c.dates.push_back(std::move(l));
            }
            else if (n == "FBURL" || n == "CALURI" || n == "CALADRURI") {
                const bool link = StartsWithIgnoreCase(text, "http") || StartsWithIgnoreCase(text, "mailto:");
                Labeled l = labeled(p, StartsWithIgnoreCase(text, "mailto:") ? text.substr(7) : text, link ? text : std::string());
                if (l.label.empty()) l.label = n == "FBURL" ? "free/busy" : n == "CALURI" ? "calendar" : "scheduling";
                c.calendarUris.push_back(std::move(l));
            }
            else if (n == "KEY") {
                Labeled l;
                l.types = CleanTypes(p);
                if (p.isBinary) l.value = "embedded key, " + std::to_string(p.binary.size()) + " bytes";
                else if (StartsWithIgnoreCase(text, "data:")) l.value = "embedded key";
                else { l.value = text; if (StartsWithIgnoreCase(text, "http")) l.uri = text; }
                c.keys.push_back(std::move(l));
            }
            else if (n == "UID") c.uid = text;
            else if (n == "REV") c.rev = text;
            else if (n == "PRODID") c.prodid = text;
            else if (n == "SOURCE") c.source = text;
            else if (n == "SORT-STRING") c.sortString = text;
            else if (n == "MAILER") c.mailer = text;
            else if (n == "CLASS") c.classification = text;
            else {
                std::string v = p.isBinary ? "binary data, " + std::to_string(p.binary.size()) + " bytes"
                                           : SanitizeText(Unescape(p.value));
                if (StartsWithIgnoreCase(v, "data:")) v = "embedded data";
                c.other.emplace_back(p.group.empty() ? n : p.group + "." + n, Ellipsize(v, 2000));
            }
        }

        // vCard 2.1 / 3.0 LABEL properties: attach to the ADR of the same
        // type, or keep as an address of their own.
        for (auto& [types, label] : looseLabels) {
            Address* match = nullptr;
            for (auto& a : c.addresses)
                if (a.formatted.empty() && a.types == types) { match = &a; break; }
            if (!match)
                for (auto& a : c.addresses)
                    if (a.formatted.empty() && types.empty()) { match = &a; break; }
            if (match) match->formatted = label;
            else {
                Address a;
                a.types = types;
                a.formatted = label;
                c.addresses.push_back(std::move(a));
            }
        }
        std::stable_sort(c.addresses.begin(), c.addresses.end(), [](const Address& a, const Address& b) {
            return (a.pref == 0 ? 101 : a.pref) < (b.pref == 0 ? 101 : b.pref);
        });
        for (auto* list : {&c.phones, &c.emails, &c.ims, &c.urls, &c.languages, &c.socialProfiles})
            SortByPref(*list);
        if (c.formattedName.empty() && c.version != "2.1")
            warnings.push_back("contact without FN (required since vCard 3.0)" +
                               (c.DisplayName() != "(no name)" ? ": " + c.DisplayName() : std::string()));
        out.push_back(std::move(c));
    }
    return out;
}

}  // namespace calcard
