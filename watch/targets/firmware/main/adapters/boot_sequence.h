#pragma once

#include "adapters/kv_store.h"
#include "application/remote_controller.h"

namespace padel::firmware {

// One init step per method, in the order BootSequence calls them. The ESP layer maps them
// to NVS, the BSP, touch and the PMIC; host tests use a recording fake.
class BootDeps {
 public:
  virtual ~BootDeps() = default;
  virtual void initLogging() = 0;
  // Opens the settings partition. Failed is non-fatal: settings stay session-only.
  virtual KvOpenStatus openStorage() = 0;
  // I2C bus, display and LVGL port. false: no UI is possible.
  virtual bool initDisplay() = 0;
  virtual bool initTouch() = 0;
  virtual bool probePmic() = 0;
  // Build the UI host over the started controller; the first frame is `startup`.
  virtual void showUi() = 0;
  virtual void logFault(const char* code) = 0;
};

// The link's init runs inside controller.start(). Boot tells the transport beforehand
// whether it may come up: after a touch failure it must not, and reports the code instead.
class BootTransport {
 public:
  virtual ~BootTransport() = default;
  virtual void failInit(const char* code) = 0;
};

struct BootReport {
  enum class Outcome : std::uint8_t {
    Ui,    // the shared UI is up (possibly on hwfail or with degraded parts)
    NoUi,  // display failed: serial and USB only, never armed, no transport
  };
  Outcome outcome = Outcome::Ui;
  KvOpenStatus storage = KvOpenStatus::Ready;
  bool touchOk = true;
  bool pmicOk = true;
};

// Contract order: logging, storage, display, touch, PMIC, controller start (settings load
// and sanitize, then the transport init or its failure), UI. Nothing here can arm the watch.
class BootSequence {
 public:
  // `controller` must be built over `transport`'s HidTransport face.
  static BootReport run(BootDeps& deps, application::RemoteController& controller, BootTransport& transport);
};

}  // namespace padel::firmware
