# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [v1.0.1] – 2026-12-21

### Changed

- Built with Visual Studio 2026 Build Tools 18.13.1 and against the
  WebView2 SDK 1.0.4402.50, whose loader is part of the plugin. The
  oldest WebView2 Runtime it works with is unchanged.

### Fixed

- **Files on long paths (260 characters and more) on a network share**
  opened through a `\\server\share` path: the long-path prefix is now
  added in its UNC form too, and paths are normalised before it is added.
- **The page view stayed blank for files on a network drive** (such as a
  NAS share mapped as `N:\`). WebView2's processes inherited Total
  Commander's current folder, which is the folder of the file being
  viewed; they now start from the system folder instead. This also stops
  them from keeping that folder in use (it could not be deleted, nor a
  USB drive ejected, until Total Commander was closed).
- **A failed WebView2 process no longer leaves a blank page:** when the
  page's process cannot start, crashes or hangs, or the browser process
  exits, the text view is shown with a line saying what happened (with
  WebView2's reason and exit code), and the next file starts WebView2
  afresh.

## [v1.0.0] – 2026-12-14

First public release.

### Added

- **Lister and Quick View show iCalendar (`.ics`, `.ifb`),
  vCalendar 1.0 (`.vcs`) and vCard 2.1/3.0/4.0 (`.vcf`) files as a page:**
  invitations and replies with times in your own time zone, attendees and
  their answers, recurrence in words and its first 30 dates (moved and
  cancelled occurrences linked to their own cards), reminders,
  attachments, tasks, journal entries, free/busy, and contact cards with
  photos, an index for address books and links between group members.
- **E-mail messages (`.eml`, and Apple Mail's `.emlx`)** that carry an
  invitation or a contact card: the calendar and contact parts are found
  in any MIME structure (also in forwarded messages and attachments, in
  any transfer encoding and charset) and shown below the message's
  sender, recipients, date and subject. Other e-mails are left to the
  next plugin.
- **Offline, script-free page view** in the WebView2 Runtime that Windows
  provides, with a plain-text view when it is missing (or `Renderer=text`).
- **Lister commands:** copy, select all, find, print, dark mode, thumbnails
  of contact photos.
- **Settings** in `TCCalCardView.ini` (see `TCCalCardView.sample.ini`).
- **ISO 8601 dates by default:** `Tue 2027-03-16 14:00` reads the same in
  every language (only the weekday is a word, in English like the rest of
  the page); a time in another zone than yours adds its UTC offset and
  zone, `13:00 +00:00` or `08:00 -05:00 America/New_York`;
  `DateTimeFormat=english` or `system` switch to English or the Windows
  locale.
- **Examples** of every supported format and feature, all fictional, in
  `examples/`, also in the release ZIP and so in the plugin's folder.

[v1.0.1]: https://github.com/michal-ruzicka/TCCalCardView/compare/v1.0.0...v1.0.1
[v1.0.0]: https://github.com/michal-ruzicka/TCCalCardView/releases/tag/v1.0.0
