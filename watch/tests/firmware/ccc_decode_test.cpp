// CCCD write decoding and the subscription set the driver uses to decide a host is usable.

#include "adapters/ccc_decode.h"
#include "support/test.h"

using namespace padel;
using namespace padel::testing;
using firmware::CccChange;

namespace {
CccChange decode(std::uint8_t lo, std::uint8_t hi = 0) {
  const std::uint8_t v[2] = {lo, hi};
  return firmware::decodeCccWrite(v, 2);
}
}  // namespace

TEST("0x0000 is a disable; notifications, indications or both are an enable") {
  CHECK(decode(0x00) == CccChange::Disabled);
  CHECK(decode(0x01) == CccChange::Enabled);  // notifications
  CHECK(decode(0x02) == CccChange::Enabled);  // indications only: still usable to esp_hidd
  CHECK(decode(0x03) == CccChange::Enabled);
}

TEST("reserved bits are ignored") {
  CHECK(decode(0x04) == CccChange::Disabled);
  CHECK(decode(0xFC) == CccChange::Disabled);
  CHECK(decode(0x00, 0xFF) == CccChange::Disabled);
  CHECK(decode(0x05) == CccChange::Enabled);  // bit 0 set, a reserved bit too
}

TEST("a write that is not two bytes is ignored") {
  const std::uint8_t v[3] = {0x01, 0x00, 0x00};
  CHECK(firmware::decodeCccWrite(v, 0) == CccChange::Ignored);
  CHECK(firmware::decodeCccWrite(v, 1) == CccChange::Ignored);
  CHECK(firmware::decodeCccWrite(v, 3) == CccChange::Ignored);
  CHECK(firmware::decodeCccWrite(nullptr, 2) == CccChange::Ignored);
}

TEST("one descriptor switched off does not cancel another that is still on") {
  firmware::SubscriptionSet set;
  CHECK(!set.any());
  set.apply(10, CccChange::Enabled);
  set.apply(12, CccChange::Enabled);
  set.apply(10, CccChange::Enabled);  // a repeat is not counted twice
  CHECK(set.any());
  set.apply(10, CccChange::Disabled);
  CHECK(set.any());
  set.apply(12, CccChange::Disabled);
  CHECK(!set.any());
  set.apply(99, CccChange::Disabled);  // off for a handle never on
  set.apply(7, CccChange::Ignored);
  CHECK(!set.any());
  set.apply(7, CccChange::Enabled);
  set.clear();  // a new connection starts empty
  CHECK(!set.any());
}

TEST_MAIN()
