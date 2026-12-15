# Plan PBW-117 — Approve PWA remote controls and HID watch states

HITL design-approval slice (watch slice 04). No production code. Deliverables: Pencil frames, design handoff, watch fixture review. Approval = user review of the frames.

| Acceptance criterion                                                                                      | Evidence                                                                                                                                                           |
| --------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Approve Pencil opt-in, visible status, guarded states and offline handoff against existing scoring frames | 21 frames in `docs/design/padelbuddyweb.pen` (7 states × es/en/pt, derived from `Game Screen` `VSRKf` and `Game Screen – Side Change Modal` `bVXVy`); handoff §2–4 |
| Verify accessible labels, non-color cues, three locales, score-free watch copy                            | Handoff §5 (VoiceOver/non-color table), §6 (copy deltas, 3 locales), §7 (watch fixture review: 149-key parity, placeholders match, HID fixtures show no score)     |
| Retain approved stacked layout                                                                            | Handoff §7: watch layout untouched; iPad scoring frames unchanged, only a status chip and a popover are added                                                      |

Test-plan item: enumerate three locales and all guard states → handoff §3 matrix.
Manual item: Pencil review, VoiceOver labels, non-color cues, PWA-only instructions → user review pending.

Decision flagged for product: name `Watch remote` (distinct from the Setup `Remote Controller`) instead of PRD proposal `Remote control`.
