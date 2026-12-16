#pragma once

#include <atomic>
#include <cmath>
#include <exception>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace rox_test
{

struct TestCase
{
    const char* name;
    void (*fn)();
};

namespace detail
{

inline std::vector<TestCase>& registry()
{
    static std::vector<TestCase> tests;
    return tests;
}

inline std::mutex& outputMutex()
{
    static std::mutex mtx;
    return mtx;
}

inline std::atomic<int>& currentTestFailures()
{
    static std::atomic<int> failures{0};
    return failures;
}

struct Registrar
{
    Registrar(const char* name, void (*fn)())
    {
        registry().push_back(TestCase{name, fn});
    }
};

template <typename T, typename = void>
struct IsStreamable : std::false_type
{
};

template <typename T>
struct IsStreamable<T, std::void_t<decltype(std::declval<std::ostream&>() << std::declval<const T&>())>>
    : std::true_type
{
};

template <typename T>
std::string formatValue(const T& value)
{
    std::ostringstream oss;
    if constexpr (std::is_same_v<T, std::nullptr_t>)
    {
        oss << "nullptr";
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        oss << (value ? "true" : "false");
    }
    else if constexpr (std::is_enum_v<T>)
    {
        oss << static_cast<std::underlying_type_t<T>>(value);
    }
    else if constexpr (IsStreamable<T>::value)
    {
        oss << value;
    }
    else
    {
        oss << "<unprintable>";
    }
    return oss.str();
}

inline void reportFailure(const char* file, int line, const std::string& message)
{
    currentTestFailures().fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(outputMutex());
    std::cerr << "  [FAIL] " << file << ":" << line << ": " << message << "\n";
}

inline void expectBool(bool cond, bool expected, const char* expr, const char* file, int line)
{
    if (cond != expected)
    {
        std::ostringstream oss;
        oss << "expected (" << expr << ") to be " << (expected ? "true" : "false");
        reportFailure(file, line, oss.str());
    }
}

template <typename A, typename B>
void expectEq(const A& a, const B& b, const char* exprA, const char* exprB, const char* file, int line)
{
    if (!(a == b))
    {
        std::ostringstream oss;
        oss << "expected (" << exprA << ") == (" << exprB << "), got ["
            << formatValue(a) << "] vs [" << formatValue(b) << "]";
        reportFailure(file, line, oss.str());
    }
}

template <typename A, typename B>
void expectNe(const A& a, const B& b, const char* exprA, const char* exprB, const char* file, int line)
{
    if (!(a != b))
    {
        std::ostringstream oss;
        oss << "expected (" << exprA << ") != (" << exprB << "), both were ["
            << formatValue(a) << "]";
        reportFailure(file, line, oss.str());
    }
}

inline void expectNear(
    double a,
    double b,
    double eps,
    const char* exprA,
    const char* exprB,
    const char* exprEps,
    const char* file,
    int line)
{
    const bool anyNan = std::isnan(a) || std::isnan(b) || std::isnan(eps);
    const double diff = std::fabs(a - b);
    if (anyNan || !(diff <= eps))
    {
        std::ostringstream oss;
        oss << "expected |" << exprA << " - " << exprB << "| <= " << exprEps
            << ", got |" << a << " - " << b << "| = " << diff << " (eps=" << eps << ")";
        reportFailure(file, line, oss.str());
    }
}

inline int runAllTests()
{
    const auto& tests = registry();
    int failedTests = 0;

    for (const TestCase& tc : tests)
    {
        currentTestFailures().store(0, std::memory_order_relaxed);
        try
        {
            tc.fn();
        }
        catch (const std::exception& e)
        {
            reportFailure(__FILE__, __LINE__, std::string("unhandled std::exception: ") + e.what());
        }
        catch (...)
        {
            reportFailure(__FILE__, __LINE__, "unhandled non-std exception");
        }
        const int failures = currentTestFailures().load(std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(outputMutex());
        if (failures == 0)
        {
            std::cout << "[PASS] " << tc.name << "\n" << std::flush;
        }
        else
        {
            ++failedTests;
            std::cerr << "[FAIL] " << tc.name << " (" << failures << " assertion failure(s))\n";
        }
    }

    std::lock_guard<std::mutex> lock(outputMutex());
    std::cout << "Summary: " << (static_cast<int>(tests.size()) - failedTests)
              << "/" << tests.size() << " tests passed.\n" << std::flush;
    return failedTests == 0 ? 0 : 1;
}

} // namespace detail
} // namespace rox_test

#define ROX_TEST(name)                                                              \
    static void rox_test_fn_##name();                                               \
    static const ::rox_test::detail::Registrar rox_test_reg_##name(                 \
        #name, &rox_test_fn_##name);                                                \
    static void rox_test_fn_##name()

#define ROX_EXPECT_TRUE(cond)                                                       \
    ::rox_test::detail::expectBool(static_cast<bool>(cond), true, #cond, __FILE__, __LINE__)

#define ROX_EXPECT_FALSE(cond)                                                      \
    ::rox_test::detail::expectBool(static_cast<bool>(cond), false, #cond, __FILE__, __LINE__)

#define ROX_EXPECT_EQ(a, b)                                                         \
    ::rox_test::detail::expectEq((a), (b), #a, #b, __FILE__, __LINE__)

#define ROX_EXPECT_NE(a, b)                                                         \
    ::rox_test::detail::expectNe((a), (b), #a, #b, __FILE__, __LINE__)

#define ROX_EXPECT_NEAR(a, b, eps)                                                  \
    ::rox_test::detail::expectNear(                                                 \
        static_cast<double>(a),                                                     \
        static_cast<double>(b),                                                     \
        static_cast<double>(eps),                                                   \
        #a,                                                                         \
        #b,                                                                         \
        #eps,                                                                       \
        __FILE__,                                                                   \
        __LINE__)

#define ROX_RUN_ALL_TESTS() ::rox_test::detail::runAllTests()
