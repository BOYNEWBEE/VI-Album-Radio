// Minimal header-only test harness (no external framework needed offline).
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace vitest {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry()
{
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures()
{
    static int value = 0;
    return value;
}

inline int& checks()
{
    static int value = 0;
    return value;
}

inline bool record(bool ok, const char* expr, const char* file, int line, const std::string& extra = {})
{
    ++checks();
    if (!ok) {
        ++failures();
        std::printf("  FAIL %s:%d: %s%s%s\n", file, line, expr, extra.empty() ? "" : " | ",
                    extra.c_str());
    }
    return ok;
}

struct Registrar {
    Registrar(const char* name, void (*fn)())
    {
        registry().push_back({name, fn});
    }
};

} // namespace vitest

#define TEST(name)                                                          \
    static void name();                                                     \
    static ::vitest::Registrar name##_registrar(#name, &name);              \
    static void name()

#define CHECK(expr)                                                          \
    do {                                                                     \
        (void)::vitest::record(static_cast<bool>(expr), #expr, __FILE__, __LINE__); \
    } while (0)

#define CHECK_MSG(expr, msg)                                                 \
    do {                                                                     \
        ::vitest::record(static_cast<bool>(expr), #expr, __FILE__, __LINE__, \
                         std::string(msg));                                  \
    } while (0)

#define CHECK_EQ(a, b)                                                       \
    do {                                                                     \
        const auto _va = (a);                                                \
        const auto _vb = (b);                                                \
        std::ostringstream _oss;                                             \
        _oss << "got " << _va << ", expected " << _vb;                       \
        ::vitest::record(_va == _vb, #a " == " #b, __FILE__, __LINE__, _oss.str()); \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                \
    do {                                                                     \
        const double _va = (a);                                              \
        const double _vb = (b);                                              \
        std::ostringstream _oss;                                             \
        _oss << "got " << _va << ", expected " << _vb << " +-" << (eps);     \
        ::vitest::record(std::abs(_va - _vb) <= (eps), #a " ~= " #b, __FILE__, __LINE__, _oss.str()); \
    } while (0)

#define CHECK_NE(a, b)                                                       \
    do {                                                                     \
        const auto _va = (a);                                                \
        const auto _vb = (b);                                                \
        std::ostringstream _oss;                                             \
        _oss << "both are " << _va;                                          \
        ::vitest::record(_va != _vb, #a " != " #b, __FILE__, __LINE__, _oss.str()); \
    } while (0)

#define TEST_MAIN()                                                          \
    int main()                                                               \
    {                                                                        \
        for (const auto& test : ::vitest::registry()) {                      \
            std::printf("[ RUN      ] %s\n", test.name);                     \
            const int before = ::vitest::failures();                         \
            test.fn();                                                       \
            std::printf("[ %s ] %s\n",                                       \
                        ::vitest::failures() == before ? "       OK" : " FAILED", test.name); \
        }                                                                    \
        std::printf("\n%d test(s), %d check(s), %d failure(s)\n",            \
                    static_cast<int>(::vitest::registry().size()),           \
                    ::vitest::checks(), ::vitest::failures());               \
        return ::vitest::failures() == 0 ? 0 : 1;                            \
    }
