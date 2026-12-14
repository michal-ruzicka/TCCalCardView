// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// A minimal test harness: no third-party test framework to pin, build or
// trust. Tests register themselves; CHECK records a failure and carries on.

#ifndef TCCV_TESTS_CHECK_H
#define TCCV_TESTS_CHECK_H

#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace check {

struct Test {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Test>& Registry()
{
    static std::vector<Test> tests;
    return tests;
}

inline int& Failures()
{
    static int failures = 0;
    return failures;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { Registry().push_back({name, std::move(fn)}); }
};

inline void Fail(const char* file, int line, const std::string& what)
{
    ++Failures();
    std::cerr << file << ":" << line << ": FAILED: " << what << "\n";
}

template <typename A, typename B>
void Equal(const char* file, int line, const char* expr, const A& a, const B& b)
{
    if (!(a == b)) {
        std::cerr << file << ":" << line << ": FAILED: " << expr << "\n    actual:   " << a << "\n    expected: " << b << "\n";
        ++Failures();
    }
}

}  // namespace check

#define TCCV_CAT2(a, b) a##b
#define TCCV_CAT(a, b) TCCV_CAT2(a, b)
#define TEST(name)                                                                     \
    static void name();                                                                \
    static check::Registrar TCCV_CAT(registrar_, name)(#name, name);                    \
    static void name()
#define CHECK(cond) \
    do { if (!(cond)) check::Fail(__FILE__, __LINE__, #cond); } while (0)
#define CHECK_EQ(a, b) check::Equal(__FILE__, __LINE__, #a " == " #b, (a), (b))
#define CHECK_CONTAINS(hay, needle)                                                                  \
    do {                                                                                             \
        const std::string tcpv_h = (hay), tcpv_n = (needle);                                         \
        if (tcpv_h.find(tcpv_n) == std::string::npos)                                                \
            check::Fail(__FILE__, __LINE__, std::string(#hay " contains \"") + tcpv_n + "\"");        \
    } while (0)
#define CHECK_NOT_CONTAINS(hay, needle)                                                              \
    do {                                                                                             \
        const std::string tcpv_h = (hay), tcpv_n = (needle);                                         \
        if (tcpv_h.find(tcpv_n) != std::string::npos)                                                \
            check::Fail(__FILE__, __LINE__, std::string(#hay " does not contain \"") + tcpv_n + "\"");\
    } while (0)

#endif  // TCCV_TESTS_CHECK_H
