// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Entry point of the core: bytes of a file in, a document model out.

#ifndef TCCV_CORE_DOCUMENT_H
#define TCCV_CORE_DOCUMENT_H

#include <string>
#include <string_view>
#include <vector>

#include "icalendar.h"
#include "vcard.h"

namespace calcard {

struct Document {
    std::vector<Calendar> calendars;
    std::vector<Contact> contacts;
    std::vector<std::string> warnings;
    std::string format;                 // "iCalendar 2.0", "vCard 3.0", "vCard 2.1, 3.0", ...

    bool Empty() const;
    // The first embedded contact photo (or logo), for thumbnails; null if none.
    const Media* FirstPicture() const;
};

Document ParseDocument(std::string_view fileBytes, const ParseOptions& options = {});

}  // namespace calcard

#endif  // TCCV_CORE_DOCUMENT_H
