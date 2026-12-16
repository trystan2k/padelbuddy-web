#include "adapters/boot_sequence.h"

#include "adapters/fault_codes.h"

namespace padel::firmware {

BootReport BootSequence::run(BootDeps& deps, application::RemoteController& controller,
                             BootTransport& transport) {
  BootReport report;
  deps.initLogging();

  report.storage = deps.openStorage();
  if (report.storage != KvOpenStatus::Ready) {
    deps.logFault(fault::kStorage);
  }

  if (!deps.initDisplay()) {
    deps.logFault(fault::kDisplayInit);
    report.outcome = BootReport::Outcome::NoUi;
    return report;  // no controller start, no transport, never armed
  }
  report.touchOk = deps.initTouch();
  if (!report.touchOk) {
    deps.logFault(fault::kTouchInit);
  }
  report.pmicOk = deps.probePmic();
  if (!report.pmicOk) {
    deps.logFault(fault::kPmic);
    controller.onBattery(std::nullopt);
  }

  if (!report.touchOk) {
    transport.failInit(fault::kTouchInit);  // start() then shows hwfail, disarmed
  }
  controller.start();  // loads and sanitizes settings, then runs the transport init
  deps.showUi();
  return report;
}

}  // namespace padel::firmware
