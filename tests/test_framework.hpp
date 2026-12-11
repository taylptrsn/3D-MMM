#pragma once
// Minimal single-header test framework for 3D-MMM.
// No external dependencies; compile any test_*.cpp as one translation unit.
// All diagnostics go to std::cerr so tests can silence std::cout (the library
// prints a lot through it).
#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <exception>

namespace tinytest {

struct TestCase {
  std::string name;
  void (*fn)();
};

inline std::vector<TestCase> &registry() {
  static std::vector<TestCase> r;
  return r;
}
inline int &failCount() {
  static int f = 0;
  return f;
}
inline int &checkCount() {
  static int c = 0;
  return c;
}
inline int &currentFailures() {
  static int f = 0;
  return f;
}

struct Registrar {
  Registrar(const char *name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline int runAll() {
  int failedTests = 0;
  for (size_t i = 0; i < registry().size(); ++i) {
    currentFailures() = failCount();
    std::cerr << "[ RUN ] " << registry()[i].name << std::endl;
    try {
      registry()[i].fn();
    } catch (const std::exception &e) {
      ++failCount();
      std::cerr << "  UNCAUGHT EXCEPTION: " << e.what() << std::endl;
    } catch (...) {
      ++failCount();
      std::cerr << "  UNCAUGHT NON-STANDARD EXCEPTION" << std::endl;
    }
    if (failCount() == currentFailures()) {
      std::cerr << "[  OK ] " << registry()[i].name << std::endl;
    } else {
      ++failedTests;
      std::cerr << "[ FAIL ] " << registry()[i].name << std::endl;
    }
  }
  std::cerr << "\n" << (checkCount() - failedTests * 0) << " checks run, "
            << failCount() << " check(s) failed in " << failedTests
            << " of " << registry().size() << " test(s)." << std::endl;
  return failedTests;
}

} // namespace tinytest

#define TEST_CASE(name)                                                        \
  static void tinytest_body_##name();                                          \
  static tinytest::Registrar tinytest_reg_##name(#name, tinytest_body_##name); \
  static void tinytest_body_##name()

#define CHECK_TRUE(expr)                                                       \
  do {                                                                         \
    ++tinytest::checkCount();                                                  \
    if (!(expr)) {                                                             \
      ++tinytest::failCount();                                                 \
      std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << ": expected "   \
                << #expr << " to be true" << std::endl;                        \
    }                                                                          \
  } while (0)

#define CHECK_FALSE(expr)                                                      \
  do {                                                                         \
    ++tinytest::checkCount();                                                  \
    if ((expr)) {                                                              \
      ++tinytest::failCount();                                                 \
      std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << ": expected "   \
                << #expr << " to be false" << std::endl;                       \
    }                                                                          \
  } while (0)

#define CHECK_EQ(a, b)                                                         \
  do {                                                                         \
    ++tinytest::checkCount();                                                  \
    auto tinytest_a = (a);                                                     \
    auto tinytest_b = (b);                                                     \
    if (!(tinytest_a == tinytest_b)) {                                         \
      ++tinytest::failCount();                                                 \
      std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << ": " << #a      \
                << " == " << #b << std::endl;                                  \
    }                                                                          \
  } while (0)

#define CHECK_CLOSE(a, b, eps)                                                 \
  do {                                                                         \
    ++tinytest::checkCount();                                                  \
    double tinytest_a = (a);                                                   \
    double tinytest_b = (b);                                                   \
    if (std::fabs(tinytest_a - tinytest_b) > (eps)) {                          \
      ++tinytest::failCount();                                                 \
      std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << ": " << #a      \
                << " ~= " << #b << " (got " << tinytest_a << " vs "            \
                << tinytest_b << ", eps " << (eps) << ")" << std::endl;        \
    }                                                                          \
  } while (0)

#define CHECK_THROWS(expr)                                                     \
  do {                                                                         \
    ++tinytest::checkCount();                                                  \
    bool tinytest_t = false;                                                   \
    try {                                                                      \
      expr;                                                                    \
    } catch (...) {                                                            \
      tinytest_t = true;                                                       \
    }                                                                          \
    if (!tinytest_t) {                                                         \
      ++tinytest::failCount();                                                 \
      std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << ": expected "   \
                << #expr << " to throw" << std::endl;                          \
    }                                                                          \
  } while (0)

#define RUN_ALL_TESTS() (::tinytest::runAll())
