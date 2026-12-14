// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// libFuzzer target: everything the plugin does with a file's bytes, from
// parsing to both renderers. See CONTRIBUTING.md, "Fuzzing".

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "document.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    const std::string_view bytes(reinterpret_cast<const char*>(data), size);
    calcard::ParseOptions po;
    po.legacyCharset = size > 0 && (data[0] & 1) ? calcard::Charset::Windows1250 : calcard::Charset::Windows1252;
    const calcard::Document doc = calcard::ParseDocument(bytes, po);
    calcard::Environment env = calcard::PortableEnvironment();
    env.nowUtc = 1796000000;
    env.toViewerLocal = [](int64_t utc, calcard::CivilTime& local) {
        local = calcard::FromEpoch(utc + 3600);
        return true;
    };
    env.resolveZone = [](const std::string& tzid, const calcard::CivilTime& t, int64_t& utc) {
        if (tzid != "Europe/Prague") return false;
        utc = calcard::ToEpoch(t) - 3600;
        return true;
    };
    (void)calcard::RenderHtml(doc, env, calcard::RenderOptions{});
    (void)calcard::RenderText(doc, env);
    (void)doc.FirstPicture();
    return 0;
}
