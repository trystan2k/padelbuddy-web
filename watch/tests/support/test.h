#pragma once

// Tiny self-registering test harness: no external dependency, runs offline.

#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace padel::testing {

struct Case {
  std::string name;
  std::function<void()> body;
};

inline std::vector<Case>& cases() {
  static std::vector<Case> all;
  return all;
}

inline int& failures() {
  static int count = 0;
  return count;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> body) { cases().push_back({name, std::move(body)}); }
};

inline void report(bool ok, const char* expr, const char* file, int line, const std::string& detail = {}) {
  if (!ok) {
    ++failures();
    std::fprintf(stderr, "  FAIL %s:%d: %s %s\n", file, line, expr, detail.c_str());
  }
}

template <typename A, typename B>
void reportEq(const A& a, const B& b, const char* ea, const char* eb, const char* file, int line) {
  if (!(a == b)) {
    ++failures();
    std::ostringstream os;
    os << "(" << ea << " == " << eb << ")";
    std::fprintf(stderr, "  FAIL %s:%d: %s\n", file, line, os.str().c_str());
  }
}

inline int runAll() {
  int failedCases = 0;
  for (const auto& c : cases()) {
    const int before = failures();
    c.body();
    const bool ok = failures() == before;
    std::printf("%s %s\n", ok ? "[ ok ]" : "[FAIL]", c.name.c_str());
    failedCases += ok ? 0 : 1;
  }
  std::printf("%zu case(s), %d failed\n", cases().size(), failedCases);
  return failedCases == 0 ? 0 : 1;
}

}  // namespace padel::testing

#define PADEL_CONCAT2(a, b) a##b
#define PADEL_CONCAT(a, b) PADEL_CONCAT2(a, b)
#define TEST(name)                                                                       \
  static void PADEL_CONCAT(test_, __LINE__)();                                           \
  static ::padel::testing::Registrar PADEL_CONCAT(reg_, __LINE__)(name, PADEL_CONCAT(test_, __LINE__)); \
  static void PADEL_CONCAT(test_, __LINE__)()
#define CHECK(expr) ::padel::testing::report((expr), #expr, __FILE__, __LINE__)
#define CHECK_EQ(a, b) ::padel::testing::reportEq((a), (b), #a, #b, __FILE__, __LINE__)
#define TEST_MAIN() \
  int main() { return ::padel::testing::runAll(); }
