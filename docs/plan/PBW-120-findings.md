# PBW-120 findings ledger

| #   | Finding                                                                         | Scope    | Status                                                               |
| --- | ------------------------------------------------------------------------------- | -------- | -------------------------------------------------------------------- |
| 1   | Hold progress never animates (`ui_host.cpp`)                                    | required | fixed, test `hold progress animates from the first frame of a press` |
| 2   | No operator confirmation after same-link uncertainty recovery (`presenter.cpp`) | required | fixed, two view/controller tests                                     |
| 3   | Stale `LinkError` tears down current session (`remote_controller.cpp`)          | required | fixed, two controller tests                                          |
