#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>
"""Generates the example e-mail messages in examples/email/.

Each message wraps example calendar or contact files the way a mail
program sends them, so the e-mail support can be tried and tested: an
invitation sent as a text/calendar alternative and again as an .ics
attachment, a reply with base64 and encoded-word headers, a forwarded
cancellation inside message/rfc822 next to a windows-1250 calendar with an
RFC 2231 file name, a contact card attachment, and a counter-proposal as
Apple Mail stores it (.emlx). All people, addresses
and events are fictional, like every other example.

The output is deterministic: fixed boundaries, dates and identifiers.

    python3 src/tools/make_example_emails.py        (from any directory)
"""
import base64
import os
import quopri

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
EXAMPLES = os.path.join(ROOT, "examples")


def example(path):
    with open(os.path.join(EXAMPLES, path), "rb") as f:
        return f.read()


def b64(data):
    s = base64.b64encode(data).decode("ascii")
    return "\r\n".join(s[i:i + 76] for i in range(0, len(s), 76)).encode("ascii")


def qp(data):
    return quopri.encodestring(data.replace(b"\r\n", b"\n")).replace(b"\n", b"\r\n")


def crlf(text):
    return text.replace("\r\n", "\n").replace("\n", "\r\n").encode("utf-8")


def write(name, parts):
    data = b"".join(p if isinstance(p, bytes) else crlf(p) for p in parts)
    os.makedirs(os.path.join(EXAMPLES, "email"), exist_ok=True)
    with open(os.path.join(EXAMPLES, "email", name), "wb") as f:
        f.write(data)


def invitation():
    ics = example("icalendar/01-meeting-invitation.ics")
    write("01-invitation.eml", [
        "From: Alice Example <alice@example.com>\n"
        "To: Bob Sample <bob@example.com>, Carol Placeholder <carol@example.org>\n"
        "Subject: =?UTF-8?Q?Invitation:_Quarterly_planning_=E2=80=93_Project_Lighthouse?=\n"
        "Date: Wed, 10 Feb 2027 09:30:12 +0100\n"
        "Message-ID: <invitation-0001@mail.example.com>\n"
        "MIME-Version: 1.0\n"
        "Content-Type: multipart/mixed;\n"
        " boundary=\"------------mixed-0001\"\n"
        "\n"
        "This is a multi-part message in MIME format.\n"
        "--------------mixed-0001\n"
        "Content-Type: multipart/alternative;\n"
        " boundary=\"------------alt-0001\"\n"
        "\n"
        "--------------alt-0001\n"
        "Content-Type: text/plain; charset=UTF-8; format=flowed\n"
        "Content-Transfer-Encoding: 7bit\n"
        "\n"
        "You have been invited to an event.\n"
        "\n"
        "Title: Quarterly planning: Project Lighthouse\n"
        "When: Tuesday, 16 March 2027, 14:00-15:30\n"
        "\n"
        "--------------alt-0001\n"
        "Content-Type: text/calendar; charset=UTF-8; method=REQUEST\n"
        "Content-Transfer-Encoding: 8bit\n"
        "\n",
        ics,
        "\n--------------alt-0001--\n"
        "\n"
        "--------------mixed-0001\n"
        "Content-Type: application/ics; name=\"invite.ics\"\n"
        "Content-Disposition: attachment; filename=\"invite.ics\"\n"
        "Content-Transfer-Encoding: base64\n"
        "\n",
        b64(ics),
        "\n\n--------------mixed-0001--\n",
    ])


def reply():
    ics = example("icalendar/02-invitation-reply.ics")
    subject = base64.b64encode("Accepted: Quarterly planning – Project Lighthouse".encode("utf-8")).decode("ascii")
    write("02-reply.eml", [
        "Received: from mail.example.net (mail.example.net [192.0.2.25])\n"
        "\tby mx.example.com with ESMTPS; Thu, 11 Feb 2027 10:15:40 +0100\n"
        "From: \"Sample, Bob\" <bob@example.com>\n"
        "To: \"Example, Alice\" <alice@example.com>\n"
        "Subject: =?utf-8?B?" + subject + "?=\n"
        "Date: Thu, 11 Feb 2027 09:15:31 +0000\n"
        "Message-ID: <reply-0002@mail.example.net>\n"
        "Accept-Language: en-US\n"
        "Content-Language: en-US\n"
        "MIME-Version: 1.0\n"
        "Content-Type: multipart/alternative;\n"
        "\tboundary=\"_000_reply0002_\"\n"
        "\n"
        "--_000_reply0002_\n"
        "Content-Type: text/plain; charset=\"us-ascii\"\n"
        "Content-Transfer-Encoding: quoted-printable\n"
        "\n"
        "Looking forward to it. I will bring the budget figures.\n"
        "\n"
        "--_000_reply0002_\n"
        "Content-Type: text/html; charset=\"us-ascii\"\n"
        "Content-Transfer-Encoding: quoted-printable\n"
        "\n"
        "<html><body><p>Looking forward to it. I will bring the budget figures.</p></body></html>\n"
        "\n"
        "--_000_reply0002_\n"
        "Content-Type: text/calendar; charset=\"utf-8\"; method=REPLY\n"
        "Content-Transfer-Encoding: base64\n"
        "\n",
        b64(ics),
        "\n\n--_000_reply0002_--\n",
    ])


# A Czech team meeting, written in windows-1250 the way older mail
# programs send it: 8-bit text that only the part's charset explains.
CZECH_EVENT = """BEGIN:VCALENDAR
VERSION:2.0
PRODID:-//Example Corp.//Example Calendar 4.2//EN
METHOD:PUBLISH
BEGIN:VEVENT
UID:porada-0003@calendar.example.com
DTSTAMP:20270301T080000Z
SUMMARY:Porada týmu – náhradní termín
DTSTART:20270308T090000Z
DTEND:20270308T100000Z
LOCATION:Zasedačka „Sever“\\, Ukázková 12\\, Příkladov
DESCRIPTION:Náhradní termín za zrušený oběd. Káva a čaj zajištěny.
END:VEVENT
END:VCALENDAR
"""


def forwarded_cancellation():
    cancel = example("icalendar/03-cancellation.ics")
    inner = [
        "From: Mallory Fictional <mallory@example.org>\n"
        "To: Bob Sample <bob@example.com>, Carol Placeholder <carol@example.org>\n"
        "Subject: Cancelled: Team lunch at the Sample Bistro\n"
        "Date: Mon, 1 Mar 2027 11:15:00 +0100\n"
        "Message-ID: <cancel-0003@mail.example.org>\n"
        "MIME-Version: 1.0\n"
        "Content-Type: multipart/alternative; boundary=\"inner-0003\"\n"
        "\n"
        "--inner-0003\n"
        "Content-Type: text/plain; charset=us-ascii\n"
        "\n"
        "The bistro is closed for renovation. We will find another date.\n"
        "--inner-0003\n"
        "Content-Type: text/calendar; charset=us-ascii; method=CANCEL\n"
        "Content-Transfer-Encoding: quoted-printable\n"
        "\n",
        qp(cancel),
        "\n--inner-0003--\n",
    ]
    czech = CZECH_EVENT.replace("\n", "\r\n").encode("cp1250")
    write("03-forwarded-cancellation.eml", [
        "From: Bob Sample <bob@example.com>\n"
        "To: Dave Fictional <dave@example.net>\n"
        "Subject: =?ISO-8859-2?Q?Fwd:_Cancelled:_Team_lunch,_n=E1hradn=ED_term=EDn?=\n"
        "Date: Mon, 1 Mar 2027 12:02:44 +0100 (CET)\n"
        "Message-ID: <forward-0003@mail.example.com>\n"
        "MIME-Version: 1.0\n"
        "Content-Type: multipart/mixed; boundary=\"outer-0003\"\n"
        "\n"
        "--outer-0003\n"
        "Content-Type: text/plain; charset=utf-8\n"
        "\n"
        "Dave, the lunch is off; the replacement meeting is attached.\n"
        "--outer-0003\n"
        "Content-Type: message/rfc822\n"
        "Content-Disposition: inline\n"
        "\n",
        *inner,
        "--outer-0003\n"
        "Content-Type: text/calendar; charset=windows-1250\n"
        "Content-Transfer-Encoding: quoted-printable\n"
        "Content-Disposition: attachment;\n"
        " filename*=UTF-8''porada-t%C3%BDmu.ics\n"
        "\n",
        qp(czech),
        "\n--outer-0003\n"
        "Content-Type: application/pdf; name=\"menu.pdf\"\n"
        "Content-Disposition: attachment; filename=\"menu.pdf\"\n"
        "Content-Transfer-Encoding: base64\n"
        "\n",
        b64(b"%PDF-1.4\n% Not a real document: a placeholder for the example.\n%%EOF\n"),
        "\n--outer-0003--\n",
    ])


def contact():
    card = example("vcard/02-vcard-3.0.vcf")
    write("04-contact-card.eml", [
        "From: Alice Example <alice@example.com>\n"
        "To: Erin Dummy <erin@example.com>\n"
        "Subject: My contact details\n"
        "Date: Fri, 12 Feb 2027 16:40:00 -0500\n"
        "Message-ID: <contact-0004@mail.example.com>\n"
        "MIME-Version: 1.0\n"
        "Content-Type: multipart/mixed; boundary=\"mixed-0004\"\n"
        "\n"
        "--mixed-0004\n"
        "Content-Type: text/plain; charset=utf-8\n"
        "\n"
        "Hi Erin, here are my contact details, as promised.\n"
        "--mixed-0004\n"
        "Content-Type: text/vcard; charset=utf-8; name=\"Alice Example.vcf\"\n"
        "Content-Disposition: attachment; filename=\"Alice Example.vcf\"\n"
        "Content-Transfer-Encoding: base64\n"
        "\n",
        b64(card),
        "\n--mixed-0004--\n",
    ])


def apple_mail():
    """An .emlx: byte count, the message with LF line ends, a property list."""
    ics = example("icalendar/04-counter-proposal.ics")
    message = (
        "From: Carol Placeholder <carol@example.org>\n"
        "To: Alice Example <alice@example.com>\n"
        "Subject: New Time Proposed: Quarterly planning\n"
        "Date: Sat, 13 Feb 2027 08:05:17 -0800\n"
        "Message-Id: <counter-0005@mail.example.org>\n"
        "Mime-Version: 1.0 (1.0)\n"
        "Content-Type: multipart/mixed; boundary=\"Apple-Mail-0005\"\n"
        "\n"
        "--Apple-Mail-0005\n"
        "Content-Transfer-Encoding: 7bit\n"
        "Content-Type: text/plain; charset=us-ascii\n"
        "\n"
        "Could we move it by a day?\n"
        "\n"
        "--Apple-Mail-0005\n"
        "Content-Disposition: attachment; filename=counter.ics\n"
        "Content-Type: text/calendar; method=COUNTER; name=counter.ics; charset=utf-8\n"
        "Content-Transfer-Encoding: base64\n"
        "\n"
    ).encode("utf-8") + b64(ics).replace(b"\r\n", b"\n") + b"\n\n--Apple-Mail-0005--\n"
    plist = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
        '<plist version="1.0">\n<dict>\n'
        '\t<key>date-last-viewed</key>\n\t<integer>1802333117</integer>\n'
        '\t<key>date-received</key>\n\t<integer>1802333117</integer>\n'
        '\t<key>flags</key>\n\t<integer>8590195713</integer>\n'
        '</dict>\n</plist>\n'
    ).encode("utf-8")
    os.makedirs(os.path.join(EXAMPLES, "email"), exist_ok=True)
    with open(os.path.join(EXAMPLES, "email", "05-apple-mail.emlx"), "wb") as f:
        f.write(str(len(message)).encode("ascii") + b"        \n" + message + plist)


if __name__ == "__main__":
    invitation()
    reply()
    forwarded_cancellation()
    contact()
    apple_mail()
