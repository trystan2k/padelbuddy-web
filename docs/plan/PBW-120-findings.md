# PBW-120 findings ledger

| #   | Finding                                                                         | Scope    | Status                                                               |
| --- | ------------------------------------------------------------------------------- | -------- | -------------------------------------------------------------------- |
| 1   | Hold progress never animates (`ui_host.cpp`)                                    | required | fixed, test `hold progress animates from the first frame of a press` |
| 2   | No operator confirmation after same-link uncertainty recovery (`presenter.cpp`) | required | fixed, two view/controller tests                                     |
| 3   | Stale `LinkError` tears down current session (`remote_controller.cpp`)          | required | fixed, two controller tests                                          |

## Copilot round

| #   | Comment                                                     | Scope   | Status                                                                                                 |
| --- | ----------------------------------------------------------- | ------- | ------------------------------------------------------------------------------------------------------ |
| 4   | Python preflight accepts 3.9 though wheels are CPython 3.13 | related | fixed, guard test                                                                                      |
| 5   | README says auto-accept on by default                       | related | fixed (docs), doc test                                                                                 |
| 6   | `file(DOWNLOAD)` runs on every configure                    | related | dismissed as inaccurate (CMake skips a hash-matching file); extracted and locked in with offline tests |
| 7   | Stale font converter reused after package file changes      | related | fixed, installer tests                                                                                 |

## Copilot round 2

| #   | Comment                                                                | Scope    | Status                                            |
| --- | ---------------------------------------------------------------------- | -------- | ------------------------------------------------- |
| 8   | Pairing success accepted after the 120 s deadline before the next tick | required | fixed, failing-first tests                        |
| 9   | Pairing callbacks lack attempt identity                                | required | fixed, pairing ID on start call and events, tests |
