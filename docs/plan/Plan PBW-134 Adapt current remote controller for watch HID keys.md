# Plan PBW-134 – Adapt current remote controller for watch HID keys

Branch: `feature/PBW-134-adapt-remote-controller-for-watch-hid-keys`
Depends on: PBW-117 (Done), PBW-118 (Done). Contract: `watch/contracts/hid-v2.json` (A/Q/B/W by `event.code`).

## Approach (minimal, backward compatible)

- Binding keeps its string `key` form; add optional per-action `code` (`KeyA`…) stored alongside it. Stored configs without `code` keep working: match by `code` when the binding has one, else by `key` (existing normalization).
- Keyboard add keys score immediately (no 600 ms buffer). Media-button path (`use-media-buttons-remote`) keeps its buffer and double-press revert untouched.
- Guards live in `useInputHandler.onKeyDown` only: `repeat`, `isComposing`, modifiers, editable targets, open dialog (`[role="dialog"][data-open]`/`aria-modal`), `document.hidden`, no document focus. On-screen controls unaffected.
- Legacy aliases, defaults, Clear, Reset Defaults unchanged.
- "Use watch keys" button: draft-only preset A→add-team-1, Q→revert-team-1, B→add-team-2, W→revert-team-2 (by `code`), cancels listening, replaces existing bindings; Save persists, Cancel discards.
- Modal width 40rem → 47.5rem (design: 760 px, centered), footer one row.

## Acceptance criteria → evidence

| AC                                                                | Implementation                                                                                      | Tests                                                                                                             |
| ----------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| Pencil first, reviewed                                            | `docs/design/padelbuddyweb.pen` (4 frames), approved                                                | commit `6eb49f6`                                                                                                  |
| Use watch keys button (en/es/pt, a11y, draft only)                | `RemoteConfigurationModal.tsx`, `.module.css`, locales                                              | Vitest component: preset, draft-only, Cancel discards, Clear/Reset unchanged, accessible name; locale parity test |
| Record `code` + `key`, match by code with key fallback            | `keyboard-aliases.ts`, `remote-controller-config.ts`, `remote-controller-storage.ts`, modal capture | Vitest: capture stores both, code match on other layout, old config fallback, storage round trip + sanitize       |
| A/Q/B/W assignable by Listening                                   | modal capture uses `event.code`                                                                     | Vitest + Playwright capture                                                                                       |
| repeat / IME / modifiers / editable / dialog / hidden never score | `use-input-handler.tsx`                                                                             | Vitest per guard                                                                                                  |
| Immediate add, double press = 2 points; media unchanged           | `use-input-handler.tsx`                                                                             | Vitest; media hook tests untouched/green                                                                          |
| Regression: aliases, defaults, reset, media                       | –                                                                                                   | existing + new alias regression tests                                                                             |
| One press = one action via same use cases                         | unchanged callbacks                                                                                 | Playwright A/Q/B/W scoring, all browsers                                                                          |

## Units

1. **Input path**: bindings with `code`, storage, matching, handler guards, immediate add. Vitest.
2. **Modal**: "Use watch keys" button, capture by code, i18n es/en/pt, CSS width, Vitest + Playwright (capture + scoring A/Q/B/W).
