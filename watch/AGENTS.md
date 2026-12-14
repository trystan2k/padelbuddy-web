## UI design (WP-15 hand-off, input to WP-04)

- The approved watch UI is in `docs/design/`. Read `docs/design/ui-spec.md` before creating or changing any LVGL screen.
- Take every colour, size, radius, font and timing from `docs/design/design-tokens.json`. Never hard-code them.
- Every screen state has a fixture name, such as `p1530`, `waiting` or `saveFailed`. Its reference images are
  `docs/design/screens/{es,en,pt}/<fixture>.png`, rendered at 2× of 410 × 502.
  Give simulator fixtures and screenshot tests the same names, and compare simulator output with the matching image.
- All user-facing text comes from `src/ui/i18n/catalogs/*.json`. Never write UI strings in code.
- `docs/design/reference/Watch.dc.html` is a web prototype. Use it to see behaviour and which catalog key
  each label uses. Do not port its code.
- If the design and the PRD or ARCHITECTURE disagree, the documents win. Report the conflict instead of guessing.
