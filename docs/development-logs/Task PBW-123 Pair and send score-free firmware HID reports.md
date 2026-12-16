---
title: PBW-123 Pair and send score-free firmware HID reports
type: development-log
permalink: docs/development-logs/task-pbw-123-pair-and-send-score-free-firmware-hid-reports
---

# Development Log: PBW-123

## Metadata

- Task ID: PBW-123
- Date (UTC): 2026-12-16
- Project: PadelBuddy Web (watch firmware, slice 10 of 20)
- Branch: feature/PBW-123-pair-score-free-hid-reports
- Commits: 0638ad4 plan, fbe39f1 U1, 30a6b2f U2, 621c996 U3, df567e4 modeHidOnly, a6791ff review fixes

## Objective

- Replace the unavailable HID stub in the ESP32-S3 firmware with a real BLE HID keyboard: explicit timed pairing and forget, restricted bonded reconnect, four distinct reports releasing to neutral, no retry or auto-rearm on link loss, HID-only settings.

## Implementation Summary

- U1: portable `BleHidTransport` over a `BleHidDriver` port (single in-flight report, no queue, epoch/attempt stamping, 1/2/4/8 s reconnect backoff then E-HID01, unknown-host rejection, safe report trace), `DriverBondStore`, one-way `PeerId`.
- U2: Bluedroid/esp_hidd driver (`Padel Remote-XXXX`, Just Works + LE Secure Connections bonding, report map with Report ID 1, separate sender task), `app_main` wiring, sdkconfig, docs.
- U3: report-trace tests against shared hid_v2 vectors in three locales; HID-only sanitization tests.
- `modeHidOnly` Control mode page and fixture (32 fixtures x 3 locales).
- Review fixes: orphan-bond purge, 5 s reconnect security deadline, per-connection flag reset on GATTS connect, connection-generation on sends plus in-flight timeout, uniform PeerId, no heap in BT callbacks.

## Files Changed

- watch/targets/firmware/main/adapters/ (ble_hid_driver.h, ble_hid_transport._, driver_bond_store.h, peer_id._, esp_ble_hid_driver.*, keyboard_report_map.h, fault_codes.h)
- watch/targets/firmware/main/{app_main.cpp,CMakeLists.txt}, sdkconfig.defaults
- watch/src/{core/remote_state.h,ui/presenter,ui/screens} (Mode page)
- watch/tests/** (transport, rig, fake driver, report map, HID-only, view, manifests)
- watch/docs/{firmware-flash,toolchain-handoff,simulator-setup}.md, watch/README.md
- docs/plan/ (plan, findings ledger), this log

## Key Decisions

- Pairing is Just Works (no passkey UI); documented, no first-pairing MITM protection.
- Restricted reconnect = non-discoverable advertising + bonded-only gate (iPad uses RPA, controller whitelist unsuitable).
- Bond store reads the stack bond list; settings partition untouched; forget removes only the bond.
- `modeHidOnly` delivered as a read-only page; Automatic/Synchronized disabled; no new persistence (PBW-132 owns the picker).

## Validation Performed

- ctest host-debug: 129/129 (transport 38 cases; 7 new cases fail with fixes disabled).
- Clean `tools/firmware/build.sh` on ESP-IDF v5.5.5: pass, app image 1,347,600 bytes.
- Independent code review: 2 major, 3 minor, 3 nit; all fixed. Screenshot diffs for modeHidOnly within tolerance in es/en/pt.
- `pnpm complete-check`: see PR / final report.

## Risks and Follow-ups

- Hardware NOT RUN: pairing, reconnect, iPad subscribe timing, auth vs bond-list address match, orphan-bond removal timing, 5 s deadline, sender-task block on lost CONF, heap/stack with BLE (slice 11).
- Driver changes are compile-checked only; tests cover transport/fake radio.
