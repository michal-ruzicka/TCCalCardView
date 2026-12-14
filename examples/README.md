# Examples

Sample files for every format TCCalCardView reads. Open them in Total Commander
with `F3` or `Ctrl+Q` to see what the plugin makes of each feature. They are
also test input: the test suite checks that every file here parses without a
single warning and renders safely.

**All data is made up.** People, companies, places and events are invented.
Domains are the ones RFC 2606 reserves for examples (`example.com`,
`example.org`, `example.net`), phone numbers come from ranges reserved for
fiction (`+1 202 555 01xx`, and the UK Ofcom drama ranges `+44 20 7946 0xxx`
and `+44 7700 900xxx`), and the "photos" are geometric figures drawn by
[`src/tools/make_example_images.py`](https://github.com/michal-ruzicka/TCCalCardView/blob/main/src/tools/make_example_images.py).
Map coordinates are arbitrary.

The files keep their exact bytes: most use CRLF line endings as the
standards require, and some are deliberately written in windows-1250 or
UTF-16 (see `.gitattributes`). Edit them with an editor that leaves line
endings and encodings alone.

## iCalendar (`.ics`, `.ifb`) — RFC 5545, RFC 5546, RFC 7986

| File | Demonstrates |
|---|---|
| [`01-meeting-invitation.ics`](icalendar/01-meeting-invitation.ics) | `METHOD:REQUEST` with a full `VTIMEZONE`; organizer with `SENT-BY`; eleven attendees covering every `ROLE`, `CUTYPE` and event `PARTSTAT`, `RSVP`, delegation (`DELEGATED-TO` / `-FROM`) and a response comment; location with `GEO`; `CONFERENCE` links (video and dial-in) with `FEATURE` and `LABEL`; a multi-line description with a link and every escape (`\,` `\;` `\\` `\n`); a linked and an embedded (base64) `ATTACH`; three alarms (display, audio with `REPEAT`, e-mail at an absolute time); `PRIORITY`, `CLASS`, `TRANSP`, `STATUS`, `CATEGORIES`, `RESOURCES`, `URL`, `COLOR`, `COMMENT` |
| [`02-invitation-reply.ics`](icalendar/02-invitation-reply.ics) | `METHOD:REPLY`: an attendee accepts, with a comment and `REQUEST-STATUS` |
| [`03-cancellation.ics`](icalendar/03-cancellation.ics) | `METHOD:CANCEL`, `STATUS:CANCELLED`, an IANA zone the file does not define |
| [`04-counter-proposal.ics`](icalendar/04-counter-proposal.ics) | `METHOD:COUNTER`: an attendee proposes another time |
| [`05-declined-counter-proposal.ics`](icalendar/05-declined-counter-proposal.ics) | `METHOD:DECLINECOUNTER` |
| [`06-additional-occurrence.ics`](icalendar/06-additional-occurrence.ics) | `METHOD:ADD` |
| [`07-refresh-request.ics`](icalendar/07-refresh-request.ics) | `METHOD:REFRESH` |
| [`08-recurring-series.ics`](icalendar/08-recurring-series.ics) | Recurrence rules in words and their dates: weekly on several days with `UNTIL`, `EXDATE` and `RDATE`; an overridden occurrence (`RECURRENCE-ID`); every weekday; the last workday of the month (`BYSETPOS`); the second Tuesday with `COUNT`; several month days including the last one; every two weeks; yearly on a date and on the n-th weekday; every three months; several times a day (`BYHOUR`); `BYWEEKNO` |
| [`09-dates-and-time-zones.ics`](icalendar/09-dates-and-time-zones.ics) | All-day and multi-day events, `DURATION` in days and weeks, UTC, floating time, zones not defined in the file (IANA `America/New_York` and the Windows name `Tokyo Standard Time`), an event across midnight, extended ISO 8601 and `24:00`, the old Mozilla `TZID` prefix |
| [`10-tasks.ics`](icalendar/10-tasks.ics) | `VTODO`: due date, start, `PERCENT-COMPLETE`, every `STATUS`, priorities, completion, `RELATED-TO` parent and children, an alarm before the due date, a recurring task |
| [`11-journal.ics`](icalendar/11-journal.ics) | `VJOURNAL`: a final and a draft entry, several `DESCRIPTION`s, `CLASS:CONFIDENTIAL` |
| [`12-published-calendar.ics`](icalendar/12-published-calendar.ics) | `METHOD:PUBLISH` subscription: RFC 7986 `NAME`, `DESCRIPTION`, `COLOR`, `REFRESH-INTERVAL`, `SOURCE`, `IMAGE`, `CONFERENCE`; per-event colors |
| [`13-outlook-style.ics`](icalendar/13-outlook-style.ics) | What Outlook writes: a Windows zone name in `VTIMEZONE`, the description only as HTML in `X-ALT-DESC`, `X-MICROSOFT-CDO-*` properties, a monthly rule |
| [`14-international-text.ics`](icalendar/14-international-text.ics) | Czech, Japanese, Hebrew and Greek text, an emoji, a line folded in the middle of a UTF-8 character, `LANGUAGE` and `ALTREP` parameters, RFC 6868 `^'` escapes in a parameter |
| [`15-free-busy.ifb`](icalendar/15-free-busy.ifb) | `VFREEBUSY` with every `FBTYPE`, periods given by end time and by duration |

## vCalendar 1.0 (`.vcs`)

| File | Demonstrates |
|---|---|
| [`01-vcalendar-1.0.vcs`](vcalendar/01-vcalendar-1.0.vcs) | `TZ` and `DAYLIGHT` instead of time zones; a quoted-printable UTF-8 description with soft line breaks; 1.0-style attendees (`ROLE=OWNER`, `STATUS=NEEDS ACTION`, `EXPECT`, `Name <mail>` values); all four alarm types (`AALARM`, `DALARM`, `MALARM`, `PALARM`); `CATEGORIES` separated by `;`; `TRANSP:0`; `DCREATED`; every rule type (`D`, `W`, `MP`, `MD` with `LD`, `YM`, `YD`) with counts, end dates and the default duration; tasks |
| [`02-legacy-8bit-charset.vcs`](vcalendar/02-legacy-8bit-charset.vcs) | A file in windows-1250: one property declares `CHARSET`, the others rely on the system code page |

## vCard (`.vcf`) — vCard 2.1, RFC 2426, RFC 6350, RFC 6474, RFC 9554

| File | Demonstrates |
|---|---|
| [`01-vcard-2.1.vcf`](vcard/01-vcard-2.1.vcf) | vCard 2.1 as old phones and Outlook write it: bare parameters (`TEL;WORK;VOICE`), quoted-printable names in windows-1250 and addresses in UTF-8 with soft line breaks, `LABEL`, a JPEG `PHOTO` in an indented base64 block, a second card with an unindented GIF block, `GEO`, `TZ`, `BDAY`, `MAILER`, custom `X-` properties |
| [`02-vcard-3.0.vcf`](vcard/02-vcard-3.0.vcf) | vCard 3.0 as Apple Contacts writes it: `item1.` groups with `X-ABLabel` (standard `_$!<...>!$_` and custom labels), every phone type, two addresses with `LABEL`, `IMPP` and `X-AIM`, `X-SOCIALPROFILE`, custom dates and related names, phonetic names, nicknames, categories, an embedded PGP `KEY`; a company card with a `LOGO`; a group (`X-ADDRESSBOOKSERVER-KIND`) whose member links to the first card |
| [`03-vcard-4.0.vcf`](vcard/03-vcard-4.0.vcf) | vCard 4.0: `ALTID`/`LANGUAGE` alternative names, `SORT-AS`, a `data:` URI photo, `BDAY` without a year, `ANNIVERSARY` with a time, `GENDER`, `PRONOUNS`, `BIRTHPLACE`, `LANG` with `PREF`, `tel:` URIs with an extension, `IMPP`, an `ADR` with `LABEL` and `GEO` parameters, `SOCIALPROFILE`, `RELATED` (URI and text), `CALURI`, `FBURL`, `CALADRURI`, `KEY`, `SOURCE`, `CLIENTPIDMAP`; `KIND:group` with `MEMBER`s, `KIND:org` with a GIF logo, `KIND:location`; `DEATHDATE` and `DEATHPLACE` |
| [`04-address-book.vcf`](vcard/04-address-book.vcf) | An exported address book: twelve short cards of all three versions in one file, listed in an index at the top |
| [`05-utf16-export.vcf`](vcard/05-utf16-export.vcf) | A vCard saved as UTF-16 LE with a byte order mark |

## E-mail messages (`.eml`, `.emlx`) — RFC 5322, MIME (RFC 2045–2047, RFC 2231)

Generated by [`src/tools/make_example_emails.py`](https://github.com/michal-ruzicka/TCCalCardView/blob/main/src/tools/make_example_emails.py)
from the files above.

| File | Demonstrates |
|---|---|
| [`01-invitation.eml`](email/01-invitation.eml) | An invitation sent twice in one message, as the `text/calendar` alternative (`method=REQUEST`, 8-bit) and as a base64 `invite.ics` attachment: shown once; a UTF-8 encoded-word subject |
| [`02-reply.eml`](email/02-reply.eml) | A reply in `multipart/alternative` with plain text, HTML and a base64 `text/calendar` (`method=REPLY`); a base64 encoded-word subject, quoted display names, a folded `Received` header |
| [`03-forwarded-cancellation.eml`](email/03-forwarded-cancellation.eml) | A cancellation inside a forwarded `message/rfc822`, quoted-printable; next to it a Czech event in windows-1250 with an RFC 2231 UTF-8 file name, and a PDF attachment that is counted, not shown; an ISO-8859-2 subject, a comment in the `Date` header |
| [`04-contact-card.eml`](email/04-contact-card.eml) | A vCard 3.0 attachment with photos (the thumbnail comes from it); a negative UTC offset in `Date` |
| [`05-apple-mail.emlx`](email/05-apple-mail.emlx) | Apple Mail's `.emlx`: the byte count before the message (LF line ends) and the property list after it; a counter-proposal (`method=COUNTER`) attached as `counter.ics` |
