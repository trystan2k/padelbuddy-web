# PBW-121 findings ledger

| #   | Finding                                                                            | Scope    | Status                                                            |
| --- | ---------------------------------------------------------------------------------- | -------- | ----------------------------------------------------------------- |
| 1   | SaveFailed toast overwrote persistent Uncertain feedback (`remote_controller.cpp`) | required | fixed, test in `settings_test.cpp` (failed pick and changeLocale) |
| 2   | Held list row/button fired on release after dim/sleep (`ui_host.cpp`)              | related  | fixed, view test held row -> dim/sleep -> release                 |
| 3   | Settings store counted only successful writes                                      | optional | fixed, save-attempts counter asserted                             |
| 4   | `en` mid-send locale test second change was a no-op                                | optional | fixed, pre-switch to a different locale                           |
