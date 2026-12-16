// The keyboard report descriptor must describe exactly the 8-byte hid_v2 report.

#include <cstddef>
#include <cstdint>

#include "adapters/keyboard_report_map.h"
#include "hid_v2_fixtures.h"
#include "support/test.h"

using namespace padel;
using namespace padel::testing;

namespace {

struct Summary {
  std::size_t inputBits = 0;
  std::size_t outputBits = 0;
  int reportIds = 0;
  std::uint8_t reportId = 0;
  bool wellFormed = true;
  int collections = 0;
  int endCollections = 0;
  std::uint32_t keyLogicalMax = 0;
};

// Walks the short items of the descriptor, tracking the global Report Size / Count.
Summary summarize() {
  Summary s;
  std::size_t size = 0;
  std::size_t count = 0;
  std::uint32_t logicalMax = 0;
  const std::uint8_t* p = firmware::kKeyboardReportMap;
  const std::uint8_t* const end = p + sizeof(firmware::kKeyboardReportMap);
  while (p < end) {
    const std::uint8_t prefix = *p++;
    const std::size_t dataLen = (prefix & 0x03u) == 3 ? 4 : (prefix & 0x03u);
    if (static_cast<std::size_t>(end - p) < dataLen) {
      s.wellFormed = false;
      break;
    }
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < dataLen; ++i) {
      value |= static_cast<std::uint32_t>(p[i]) << (8 * i);
    }
    p += dataLen;
    switch (prefix & 0xFC) {
      case 0x74: size = value; break;            // Report Size
      case 0x94: count = value; break;           // Report Count
      case 0x84: ++s.reportIds; s.reportId = static_cast<std::uint8_t>(value); break;
      case 0x24: logicalMax = value; break;      // Logical Maximum
      case 0x80: s.inputBits += size * count; s.keyLogicalMax = logicalMax; break;   // Input
      case 0x90: s.outputBits += size * count; break;  // Output
      case 0xA0: ++s.collections; break;
      case 0xC0: ++s.endCollections; break;
      default: break;
    }
  }
  return s;
}

}  // namespace

TEST("report map is one keyboard collection with report id 1") {
  const Summary s = summarize();
  CHECK(s.wellFormed);
  CHECK_EQ(s.collections, 1);
  CHECK_EQ(s.endCollections, 1);
  CHECK_EQ(s.reportIds, 1);
  CHECK_EQ(s.reportId, firmware::kKeyboardReportId);
  CHECK_EQ(firmware::kKeyboardReportMap[0], 0x05);  // Usage Page (Generic Desktop)
  CHECK_EQ(firmware::kKeyboardReportMap[1], 0x01);
  CHECK_EQ(firmware::kKeyboardReportMap[2], 0x09);  // Usage (Keyboard)
  CHECK_EQ(firmware::kKeyboardReportMap[3], 0x06);
  CHECK_EQ(firmware::kKeyboardReportMap[sizeof(firmware::kKeyboardReportMap) - 1], 0xC0);
}

TEST("input report is exactly the 8 bytes of a hid_v2 report; output is one LED byte") {
  const Summary s = summarize();
  CHECK_EQ(s.inputBits, hid_v2::kReportLength * 8);
  CHECK_EQ(s.outputBits, 8u);
}

TEST("every hid_v2 usage fits the key array range") {
  const Summary s = summarize();
  for (const auto& fixture : hid_v2::kFixtures) {
    CHECK(fixture.usage <= s.keyLogicalMax);
    CHECK_EQ(fixture.downReport[2], fixture.usage);
    CHECK_EQ(fixture.downReport[0], 0);  // no modifiers
  }
}

TEST_MAIN()
