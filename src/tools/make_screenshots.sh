#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>
#
# Regenerates the README screenshots in docs/: selected example files
# rendered by calcardrender (the same HTML the plugin gives WebView2) and
# photographed by headless Chromium (the engine WebView2 is built on), in
# the light and the dark theme, at twice the CSS pixel size for sharp
# display on high-DPI screens.
#
# Usage, from the repository root, after building calcardrender:
#   src/tools/make_screenshots.sh [path/to/calcardrender] [chromium]
#
# The viewer's time zone is fixed (UTC+1) and so is "today" (2027-02-10),
# so the pictures do not depend on where or when they are taken. Dates use
# the plugin's default format, ISO 8601.

set -eu
RENDER=${1:-build/linux/calcardrender}
CHROMIUM=${2:-chromium}
OUT=docs
WORK=build/screenshots
mkdir -p "$OUT" "$WORK"

# name  example file  height in CSS pixels
shot() {
    name=$1 file=$2 height=$3
    for theme in light dark; do
        suffix=$([ "$theme" = dark ] && echo -dark || true)
        "$RENDER" --theme "$theme" --utc-offset +0100 --now 2027-02-10 --date-format iso "examples/$file" > "$WORK/$name$suffix.html"
        # Chromium writes the screenshot relative to its working directory,
        # and keeps its throw-away profile under build/ as well.
        "$CHROMIUM" --headless=new --disable-gpu --hide-scrollbars --force-device-scale-factor=2 \
            --user-data-dir="$WORK/profile" --window-size=800,"$height" \
            --screenshot="$OUT/$name$suffix.png" "file://$PWD/$WORK/$name$suffix.html" >/dev/null 2>&1
        echo "$OUT/$name$suffix.png"
    done
}

# Heights end in the gap between two cards.
shot invitation        icalendar/01-meeting-invitation.ics 1440
shot reply             icalendar/02-invitation-reply.ics   420
shot recurrence        icalendar/08-recurring-series.ics   875
shot email             email/02-reply.eml                  600
shot tasks             icalendar/10-tasks.ics              594
shot contact           vcard/02-vcard-3.0.vcf              1150
shot address-book      vcard/04-address-book.vcf           620
