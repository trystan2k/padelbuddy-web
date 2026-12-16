# PBW-122 findings ledger

| #   | Finding                                                                                 | Scope    | Status                                                                    |
| --- | --------------------------------------------------------------------------------------- | -------- | ------------------------------------------------------------------------- |
| 1   | E-LCD02 panel fault disarmed once but allowed re-arm with a dark panel (`app_main.cpp`) | related  | fixed: `hardwareFault` latches InitFailed; test in `panel_power_test.cpp` |
| 2   | PR artifacts recorded the merge SHA, not the PR head (`ci.yml`, `package.py`)           | related  | fixed: `git_head_sha`, artifact named by head; `test_package.py`          |
| 3   | E-NV01 doc omitted the degraded (storage open failed) case (`firmware-flash.md`)        | related  | fixed in docs                                                             |
| 4   | Panel brightness applied before first LVGL frame (`boot_sequence.cpp`)                  | optional | observed                                                                  |
| 5   | First boot over vendor image may not yield NO_FREE_PAGES (`esp_kv_store.cpp`)           | optional | observed: lab checklist row added (NOT RUN)                               |
| 6   | Missing battery logged as E-PM01 like a PMIC fault (`esp_boot_deps.cpp`)                | optional | observed, documented                                                      |

Note: `docs/agents/completion-first.md` is absent in this checkout; scope was classified from the plan and acceptance criteria.
