// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

#include <cstring>

#include "check.h"

int main(int argc, char** argv)
{
    // An optional argument runs only the tests whose name contains it.
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const auto& t : check::Registry()) {
        if (filter && !std::strstr(t.name, filter)) continue;
        const int before = check::Failures();
        t.fn();
        ++run;
        if (check::Failures() != before) std::cerr << "  in test " << t.name << "\n";
    }
    std::cout << run << " tests, " << check::Failures() << " failed checks\n";
    return check::Failures() == 0 ? 0 : 1;
}
