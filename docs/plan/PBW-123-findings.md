# PBW-123 findings ledger

| #   | Finding                                                    | Scope    | Status                                                   |
| --- | ---------------------------------------------------------- | -------- | -------------------------------------------------------- |
| 1   | Orphan bond after pairing that never reached Secured       | required | fixed: purge in driver and transport; tests              |
| 2   | Unsecured central could hold reconnect forever             | required | fixed: 5 s deadline + backoff; tests; docs corrected     |
| 3   | Per-connection flags reset on async HIDD event             | related  | fixed: GATTS connect                                     |
| 4   | Sender could block forever / stale sends                   | related  | fixed: generation + in-flight timeout; residual lab item |
| 5   | PeerId derivation mismatch risk                            | related  | fixed: single formatter, fail-safe; lab confirm          |
| 6   | Heap allocation in BT callbacks                            | optional | fixed                                                    |
| 7   | Fake newBond semantics                                     | optional | fixed                                                    |
| 8   | Stale app size in docs                                     | related  | fixed                                                    |
| 9   | modeHidOnly page initially missing (implementer deviation) | required | fixed in df567e4                                         |
