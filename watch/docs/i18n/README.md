# Starter localization catalogs (v1.7)

These UTF-8 catalogs mirror the normative minimum wording inventory in PRD §5.6 and architecture §18.3. They are specification inputs, not production-generated LVGL tables. Import into the repository's catalog path, review copy, extend for all additional approved screens, validate placeholder/glyph coverage, and generate static tables. The language preference remains independent from the protocol. Spanish is default/fallback. See architecture §13.5 for reason-code mapping.

Approved v1.4 copy uses neutral team action templates, consistent Spanish mando/Tie-break terminology, shorter unlock wording, and dedicated mode/session/capability/diagnostic/settings percentage keys. `settings.sound` was removed (audio deferred). `match.set_history` is reused for the Settings row and screen title. `startup.hardware_error_code` takes a safe local diagnostic `{code}`; never log session codes. `settings.percent` is distinct from battery formatting.

Version 1.5 reuses the unchanged 131-key catalogs: `settings.mode_switch_uncertain` is the verification dialog title with `common.cancel` / `common.confirm`; stale or missing history uses only `sync.stale`; mode preference write failure uses `settings.save_failed`. No new translation keys are needed.

Version 1.6 keeps all 131 keys unchanged. The full-screen mode preference save error reuses `settings.save_failed` as title and `common.retry` as the persistence-only retry action; see PRD §5.7 and architecture §10.5/§13.4.

Version 1.7 preserves all 131 prior entries and adds 18 localized keys for Automatic preference, effective connection, native/PWA instructions, native discovery and permission/authentication states (149 keys per locale). These keys are normative minimum wording; final layout and any additional wording require coordinated updates in both specifications and all three catalogs.
