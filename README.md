# TCCalCardView: a Total Commander Lister Plugin for Calendar Invitations and Contacts

[![Build](https://github.com/michal-ruzicka/TCCalCardView/actions/workflows/build.yml/badge.svg)](https://github.com/michal-ruzicka/TCCalCardView/actions/workflows/build.yml)
[![GitHub Sponsors](https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-ea4aaa?style=flat&logo=githubsponsors&logoColor=white)](https://github.com/sponsors/michal-ruzicka)
[![Ko-fi](https://img.shields.io/badge/Tip-Ko--fi-FF5E5B?style=flat&logo=kofi&logoColor=white)](https://ko-fi.com/michal_ruzicka)
[![Revolut](https://img.shields.io/badge/Pay-Revolut-191C1F?style=flat&logo=revolut&logoColor=white)](https://revolut.me/ruzicka_michal)

TCCalCardView shows calendar and contact files in Total Commander's Lister
(`F3`) and Quick View (`Ctrl+Q`) as a clear, readable page instead of raw
text: a meeting invitation with its time in your own time zone, who is
invited and who has answered, a recurring series in words and as a list
of its dates, a contact card with its photo, an address book with an
index, and the invitations and contact cards inside saved e-mails.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/invitation-dark.png">
  <img src="docs/invitation.png" alt="A meeting invitation: the time in the reader's time zone, the place with a map link, online meeting links, the description, eleven attendees grouped by role with their answers, three reminders and two attachments" width="560">
</picture>

## Why “TCCalCardView“

- **TC** — like its siblings
  [TCOfficeView](https://github.com/michal-ruzicka/TCOfficeView),
  [TCNewPlus](https://github.com/michal-ruzicka/TCNewPlus) and
  [TCResticBrowser](https://github.com/michal-ruzicka/TCResticBrowser),
  the name starts with the host it plugs into: Total Commander.
- **Cal** — calendars: iCalendar and vCalendar files with their events,
  invitations, tasks, journal entries and free/busy information.
- **Card** — vCards: contacts, alone or as a whole address book.
- **View** — it is a read-only viewer, a Lister plugin like TCOfficeView. It
  never changes, imports or sends anything.

The two halves name the two families of files the plugin reads, which
belong together: vCard and vCalendar were created side by side in the 1990s
by the versit consortium, and iCalendar grew out of vCalendar. A name after
one of them alone (`TCICalView`, `TCVCardView`) would leave the other out.

## Supported Formats

| Extensions | Format | Typical source |
|---|---|---|
| `.ics`, `.ical`, `.icalendar` | iCalendar 2.0 (RFC 5545), with invitations, replies and cancellations (RFC 5546) and the RFC 7986 additions | E-mail invitations, calendar exports and subscriptions (Outlook, Google, Apple, Thunderbird) |
| `.ifb` | iCalendar free/busy | Free/busy publishing |
| `.vcs` | vCalendar 1.0 | Older phones, Outlook's “vCalendar format” |
| `.vcf`, `.vcard` | vCard 2.1, 3.0 (RFC 2426) and 4.0 (RFC 6350, with RFC 6474 and RFC 9554) | Contact exports, e-mail attachments, phones |
| `.eml`, `.emlx` | E-mail messages (RFC 5322 / MIME) that carry any of the above | Invitations and contact cards saved from Thunderbird, Outlook and other mail programs; `.emlx` is how Apple Mail stores messages |

An `.eml` or `.emlx` file is shown only when it carries calendar or contact data: as
the `text/calendar` part of an invitation, as an `.ics`, `.vcs` or `.vcf`
attachment, or inside a forwarded message. Its sender, recipients, date
and subject appear above the cards. Any other e-mail is left to the next
Lister plugin or Lister's own viewer, as before.

What is shown:

- **Events and invitations:** what kind of message it is (invitation,
  update, reply, cancellation, counter-proposal, ...), the time in your own
  time zone with the original one next to it, all-day and multi-day events,
  duration, location with a map link, online meeting links, the organizer,
  attendees grouped by role with their answers, reminders, attachments,
  categories, recurrence in words with exceptions and the dates it gives.
- **Tasks and journal entries:** due date, progress, status, priority,
  related tasks.
- **Contacts:** photo or logo (or initials), names and their alternatives,
  organization and title, phones, e-mails, addresses, websites, messaging
  and social profiles, birthday with age, anniversaries and other dates,
  related people, group members (linked to their cards when in the same
  file), notes, and everything else under *Details*.
- **E-mails:** the sender, recipients, date and subject of the message,
  and which of its parts the cards come from.
- **Dates and times** in ISO 8601 by default, `Tue 2027-03-16 14:00`,
  which reads the same in every language; a time in another zone than
  yours carries its UTC offset (`13:00 +00:00`). English or your Windows
  format on request (see [Configuration](#configuration)).
- Texts in any language: UTF-8, UTF-16 and the 8-bit code pages of old
  files and mails (`CHARSET=windows-1250`, quoted-printable, encoded
  e-mail headers, ...).

The [`examples`](examples/README.md) folder holds a sample file for every
format and feature, all of it made up: open them with `F3` to see what the
plugin does. It comes with the plugin, in its installation folder.

## What It Looks Like

The page follows Total Commander's dark mode (or Windows', or a fixed theme;
see [Configuration](#configuration)). Every picture here shows one of the
[example files](examples/README.md), which you can open yourself.

A reply to an invitation, with the attendee's answer and comment:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/reply-dark.png">
  <img src="docs/reply.png" alt="A reply: Bob Sample accepted, with his comment; the time is shown in the reader's zone and in UTC" width="560">
</picture>

A recurring series, described in words and listed date by date (the first
30 dates, in columns), with an added and two cancelled occurrences, and a
single occurrence that was moved, linked from its date:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/recurrence-dark.png">
  <img src="docs/recurrence.png" alt="Recurring events: a weekly stand-up with its exceptions, a moved occurrence, a lunch break every weekday" width="560">
</picture>

A reply saved from a mail program as `.eml`: the message's sender, date and
subject, and the answer it carries:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/email-dark.png">
  <img src="docs/email.png" alt="An e-mail with a reply: from Bob Sample to Alice Example, with the text/calendar part it contains, and below it the accepted invitation" width="560">
</picture>

A task with its due date, progress, assignee and reminder:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/tasks-dark.png">
  <img src="docs/tasks.png" alt="A task in progress: due date, start, 40 % progress, organizer, assignee and a reminder one day before it is due" width="560">
</picture>

A contact card as Apple Contacts exports it, with photo, custom labels,
messaging and social profiles, dates and related people:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/contact-dark.png">
  <img src="docs/contact.png" alt="A contact card: photo, title and organization, nicknames, phonetic name, five phones, three e-mails, two addresses, websites, messaging and social profiles, birthday with age, custom dates, related people and notes" width="560">
</picture>

An address book: an index of all contacts, then a card for each; contacts
without a photo show their initials:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/address-book-dark.png">
  <img src="docs/address-book.png" alt="An address book of twelve contacts: an index of names, then the first two cards with initials instead of photos" width="560">
</picture>

**Project page:** <https://github.com/michal-ruzicka/TCCalCardView> — source
code, releases and issue tracker.

**Binary releases:** <https://github.com/michal-ruzicka/TCCalCardView/releases>

**Support:** If you find this plugin useful, consider supporting its development.

- <https://github.com/sponsors/michal-ruzicka> — GitHub Sponsors (GitHub account needed).

  [![GitHub Sponsors](https://img.shields.io/github/sponsors/michal-ruzicka)](https://github.com/sponsors/michal-ruzicka)

- <https://ko-fi.com/michal_ruzicka> — Buy me a coffee with no specific account needed, card payment is possible.

  [![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/michal_ruzicka)

- <https://revolut.me/ruzicka_michal> — Donate via Revolut, debit/credit card or Apple Pay.

  [![Revolut.Me](Revolut.Me.png)](https://revolut.me/ruzicka_michal)

---

## Installation

The recommended way is the **Total Commander auto-installer:**

1. **Download** `TCCalCardView.vX.Y.Z.zip` from the [**latest release**](https://github.com/michal-ruzicka/TCCalCardView/releases).
2. In Total Commander, **navigate to the ZIP** file and press **Enter**.
3. TC detects the bundled `pluginst.inf` and asks whether to install the
   plugin — **confirm**.
4. Press **F3** or **Ctrl+Q** on an `.ics`, `.vcf` or `.eml` file to
   verify: the [`examples`](examples/README.md) folder, installed with the
   plugin, has one of each.

If you prefer to install manually, unzip the archive into a persistent
folder (for example `C:\Tools\TCCalCardView\`) and add `TCCalCardView.wlx`
(32-bit TC) or `TCCalCardView.wlx64` (64-bit TC) under **Configuration →
Options → Plugins → Lister plugins → Configure → Add**.

### Requirements

- Windows 10 or 11 and Total Commander (32- or 64-bit).
- The **Microsoft Edge WebView2 Runtime** for the page view; see the next
  section. Without it, or when its process fails, the plugin shows the
  same information as plain text.

### What WebView2 Is, and What Gets Installed

WebView2 is Microsoft's component for showing web content inside an
application, built on the same engine as Microsoft Edge. Its runtime is
**part of Windows 11**, was delivered to Windows 10 through Windows Update,
and is also installed by Microsoft 365 / Office; it updates itself together
with Windows. On the rare system without it (some older, LTSC or server
installations), Microsoft offers the
[Evergreen Runtime installer](https://developer.microsoft.com/microsoft-edge/webview2/).

**The plugin installs nothing.** Building it uses Microsoft's *WebView2
SDK*: headers and a small “loader” library, taken from NuGet (the package
repository for .NET and C++ libraries), pinned by checksum. The loader is
compiled into `TCCalCardView.wlx` / `.wlx64`; there is no extra DLL. At run
time it finds the WebView2 Runtime already on the system and starts its
processes (`msedgewebview2.exe`), which show the page and end when Total
Commander does.

The only thing the plugin writes to disk is WebView2's profile folder (a
cache), `%LOCALAPPDATA%\TCCalCardView\WebView2`; see `UserDataFolder` below.
Time zones are converted with what Windows provides as well: its own
time-zone database and ICU (`icu.dll`, part of Windows 10 1903 and later).

### Verifying Releases

Each release ZIP is accompanied by a detached GPG signature file
(`TCCalCardView.vX.Y.Z.zip.asc`). Before installing, verify that the
archive has not been tampered with:

```
gpg --keyserver keys.openpgp.org --recv-keys 489C5EC80FD62BE89E59B4F719C13E8CE0F5DB61
gpg --verify TCCalCardView.vX.Y.Z.zip.asc TCCalCardView.vX.Y.Z.zip
```

The full fingerprint of the signing key is `489C 5EC8 0FD6 2BE8 9E59  B4F7 19C1 3E8C E0F5 DB61`.
Releases are also [reproducible](CONTRIBUTING.md#reproducible-builds): the
same source always builds into the same bytes, so a release can be checked
against a build of its own.

## Usage

Press **F3** (or use Quick View, **Ctrl+Q**) on a supported file. Moving to
another file in the panel shows it in the same Lister window.

- **Cursor keys, Page Up/Down, Home/End and Space** scroll the page, and all
  of Lister's keys work (`N`/`P` for the next or previous file, `Esc`,
  `1`–`7` for the view modes, ...). After you **click into the page**, it
  has the focus: links can then be followed with the keyboard, keys with
  Ctrl or Alt, function keys and Esc still reach Lister, but plain letter
  keys go to the page.
- **Links** (web pages, e-mail addresses, phone numbers) open in your
  default browser, mail program or phone app.
- **Copy** (`Ctrl+C`) and **Select all** (`Ctrl+A`) work on the page;
  **Find** (`F7`, `F3` for the next match) highlights the matches;
  **Print** prints the page.
- **Thumbnails:** in Total Commander's thumbnail view, a vCard (or an
  e-mail carrying one) shows its contact's photo or company logo.
- A file that contains no event, task or contact (or is not one of these
  formats at all), including every e-mail without an invitation or a
  contact card, is left to the next Lister plugin or Lister's own viewer.

## Configuration

The plugin works without any configuration. To change something, copy
`TCCalCardView.sample.ini` from the plugin folder to `TCCalCardView.ini` in
the folder of Total Commander's `wincmd.ini`, in `%APPDATA%\GHISLER`, or in
the plugin folder (the first one found is used), and edit the copy. It is
read again for every file, so changes apply at once; updates of the plugin
never overwrite it.

```ini
[TCCalCardView]
Renderer=webview        ; webview (page) or text
Theme=tc                ; tc (follow Total Commander's dark mode), auto (Windows), light, dark
DateTimeFormat=iso      ; iso ("Tue 2027-03-16 14:00"), english ("Tue, 16 Mar 2027, 14:00") or system (Windows locale)
LegacyCodePage=0        ; code page of undeclared 8-bit text; 0 = the system's
MaxFileSizeMB=32        ; larger files are left to Lister
ShowDetails=1           ; collapsible technical details
;UserDataFolder=%LOCALAPPDATA%\TCCalCardView\WebView2
```

`UserDataFolder` must be on a local disk: WebView2 does not support a
profile on a network share.

## Security and Privacy

Calendar and contact files come from e-mails and downloads: the plugin
treats them as untrusted.

- **Offline.** The plugin never connects anywhere. The page is generated in
  memory and handed to WebView2 directly; WebView2's own processes are
  started with networking cut off (no name can be resolved, every
  connection goes to a proxy that does not exist), with its background
  services, SmartScreen checks, extensions and crash uploads off. Pictures
  referenced by a URL in a file are **not** loaded; only pictures embedded
  in the file are shown.
- **No script.** The page contains no JavaScript and could not run any: the
  plugin turns scripting off for it and the page forbids scripts, frames
  and every external resource. Everything taken from a file is escaped;
  colors and links are checked against strict rules (links only `http`,
  `https`, `mailto` and `tel`), and embedded pictures are shown only when
  their content really is a JPEG, PNG, GIF, WebP or BMP image (thumbnails
  are decoded only by Windows' own decoder for that format). Unicode
  direction overrides are removed, so a file name with one hidden inside
  cannot make `invoice.exe` read as something harmless.
- **Links open only when you click them**, in your default program, never
  inside the plugin. Downloads, pop-up windows and other protocols are
  refused.
- **The parser is the plugin's own**, written for untrusted input with hard
  limits on nesting and size, and tested with sanitizers and a fuzzer. Of
  an e-mail it decodes only the headers it shows and the calendar and
  contact parts; the message text, its HTML and other attachments are
  never decoded.

What lies outside the plugin: the WebView2 Runtime is updated by Windows
(like Edge), and Windows' diagnostic-data settings apply to it as to any
Microsoft component.

## Known Limitations

- Recurring series list their first 30 dates. Rules that repeat more often
  than daily (`FREQ=HOURLY` and finer) and rules with more than four
  `RRULE`/`EXRULE` lines are only described in words.
- Attachments are listed, not opened; pictures behind URLs are not loaded
  (by design, see above).
- `MaxFileSizeMB` (32 MB by default) applies to a whole `.eml`/`.emlx`, so an
  invitation in a message with large attachments is left to Lister unless
  the limit is raised.
- Of an e-mail, only the headers and the calendar and contact parts are
  shown, not the text of the message. Outlook's `.msg` files and its
  `winmail.dat` (TNEF) attachments (a proprietary binary format), mailbox
  files (`.mbox`), LDIF, jCard/jCal and other formats are not read.
- Find cannot tell Lister “not found” in the page view.

## For Developers

Building, testing, the architecture and the release process are described
in [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Licensed under the Apache License 2.0; see [LICENSE.md](LICENSE.md).
