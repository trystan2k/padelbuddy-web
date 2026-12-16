# PBW-119 findings ledger

| #   | Finding                                                              | Scope    | Status                                                      |
| --- | -------------------------------------------------------------------- | -------- | ----------------------------------------------------------- |
| 1   | Closing the fixture `page` broke fixture teardown/screenshot (minor) | required | fixed: test uses its own pages; `afterEach` restores online |
