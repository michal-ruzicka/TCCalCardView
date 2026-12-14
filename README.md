# TCCalCardView: a Total Commander Lister Plugin for Calendar Invitations and Contacts

TCCalCardView shows iCalendar (`.ics`), vCalendar (`.vcs`) and vCard (`.vcf`)
files in Total Commander's Lister (`F3`) and Quick View (`Ctrl+Q`) as a
readable page instead of raw text.

*Work in progress: the parsers and the HTML view exist; the Windows plugin
around them follows.*

## Why "TCCalCardView"

- **TC** — like its siblings TCOfficeView, TCNewPlus and TCResticBrowser, the
  name starts with the host it plugs into: Total Commander.
- **Cal** — calendars: iCalendar and vCalendar files with their events,
  invitations, tasks, journal entries and free/busy information.
- **Card** — vCards: contacts, alone or as a whole address book.
- **View** — it is a read-only viewer, a Lister plugin like TCOfficeView. It
  never changes, imports or sends anything.

The two halves name the two families of files the plugin reads, which
belong together: vCard and vCalendar were created side by side in the 1990s
by the versit consortium, and iCalendar grew out of vCalendar. A name after
one of them alone (`TCICalView`, `TCVCardView`) would leave the other out.
An earlier working name, TCPimView (after *personal information
management*), was dropped because "TCPimView" reads as "TCP" at a glance.

## License

Licensed under the Apache License 2.0; see [LICENSE.md](LICENSE.md).
