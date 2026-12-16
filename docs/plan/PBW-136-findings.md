# PBW-136 findings ledger

| #   | Finding                                                                                                                                    | Scope    | Status                                                  |
| --- | ------------------------------------------------------------------------------------------------------------------------------------------ | -------- | ------------------------------------------------------- |
| 1   | 8.4.3 was released after the upstream fix but does not contain it                                                                          | required | fixed, bumped to 8.7.1 instead of a patch inside `~8.4` |
| 2   | `mobile:sync` rewrote five tracked generated native files last synced at app 2.18.0 and Capacitor 8.3.1                                    | related  | left out of this fix; recorded for the next mobile sync |
| 3   | Capacitor 8.7.0 ships a Critical native bridge security fix (GHSA-7h4g-wwcm-g79w) that installed `@capacitor/ios` and `android` 8.4.3 lack | related  | out of scope; raised for a separate decision            |
