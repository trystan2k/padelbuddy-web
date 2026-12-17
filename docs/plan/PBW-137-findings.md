# PBW-137 findings ledger

| #   | Sev   | Finding                                                                                               | Scope     | Status                                          |
| --- | ----- | ----------------------------------------------------------------------------------------------------- | --------- | ----------------------------------------------- |
| 1   | minor | Stale capacitor-swift-pm 8.3.1 pin in xcshareddata Package.resolved                                   | related   | fixed (file removed)                            |
| 2   | minor | Release builds unverified                                                                             | required  | fixed (assembleRelease + xcodebuild Release OK) |
| 3   | minor | sync-ios-version.mjs regex only first CURRENT_PROJECT_VERSION; MARKETING_VERSION stale (pre-existing) | unrelated | observed                                        |
| 4   | nit   | mobile:build:android hardcodes build-tools 36.1.0                                                     | optional  | observed                                        |
