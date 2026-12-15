# PWA watch remote — design handoff (slice 04, PBW-117)

Covers REACT-03/04/09, IPAD-UI-08, UI-01–06, I18N-06/08; WP-15; T-25/34/42. Design source: `docs/design/padelbuddyweb.pen`, new frames at canvas y = 4100 (en), 4970 (es), 5840 (pt). Scoring frames are not redesigned: the only additions are one status chip in the top bar and one popover.

## 1. Design decisions

| #   | Decision                                                                                | Why                                                                                                                                                                                                                                                                            |
| --- | --------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 1   | Name: **Watch remote** / Mando del reloj / Controle do relógio                          | Setup already has a legacy "Remote Controller" (media buttons). A distinct name avoids confusing the opt-in with the default legacy control. The popover also states it is separate. **Needs product confirmation** (PRD proposed `remote.remote_control` = "Remote control"). |
| 2   | Entry point and status = chip in the top bar, left of the clock                         | Visible without opening anything (REACT-03). Opens the popover.                                                                                                                                                                                                                |
| 3   | Setup steps are PWA-only (Settings › Bluetooth, keep match on screen, confirm on watch) | No native/GATT copy mixed in (slice 13 owns it).                                                                                                                                                                                                                               |
| 4   | App never claims to detect the watch                                                    | Popover says the switch only enables the keys. No "connected" state exists in the PWA.                                                                                                                                                                                         |
| 5   | Always starts Off; turns Off on leaving screen, app switch, page hide, reload           | REACT-03/04; Off-by-focus-loss shows a notice, never silently.                                                                                                                                                                                                                 |
| 6   | Touch scoring is never disabled                                                         | Status lines say touch still works.                                                                                                                                                                                                                                            |

## 2. Frames (names carry the locale suffix `(en)`, `(es)`, `(pt)`)

| State                                                                               | Frame                                                 |
| ----------------------------------------------------------------------------------- | ----------------------------------------------------- |
| Off, panel closed                                                                   | `Game Screen – Watch Remote Off`                      |
| Off, popover open: switch, setup steps, offline note, honesty note, separation note | `Game Screen – Watch Remote Panel Off`                |
| On, popover open: switch, key map (A/Q/B/W), offline note                           | `Game Screen – Watch Remote Panel On`                 |
| On, panel closed: persistent indicator                                              | `Game Screen – Watch Remote On`                       |
| Paused by a dialog (over the side-change modal)                                     | `Game Screen – Watch Remote Paused by Dialog`         |
| Turned off by focus loss / page hide                                                | `Game Screen – Watch Remote Turned Off on Focus Loss` |
| No eligible match: switch disabled, reason shown                                    | `Game Screen – Watch Remote Unavailable`              |

## 3. Guard state matrix (all three locales)

| Context                                                     | Chip                                                                       | Behavior                                        | Frame                        |
| ----------------------------------------------------------- | -------------------------------------------------------------------------- | ----------------------------------------------- | ---------------------------- |
| Eligible, switch off                                        | Off · keyboard icon, neutral                                               | keys ignored                                    | Off / Panel Off              |
| Eligible, switch on                                         | On · check icon, green                                                     | A/Q/B/W score once per unmodified press         | On / Panel On                |
| Dialog open (side change, help, history)                    | Paused · pause icon, amber, toast with reason                              | keys ignored, switch stays on, resumes on close | Paused by Dialog             |
| Text editor focused / IME composing / modified key / repeat | Paused (same as dialog, reason "while you edit text" copy reserved)        | ignored                                         | reuse Paused chip            |
| Focus lost, page hidden, app switch, reload, leave screen   | Off + toast; re-enable is explicit                                         | turned off                                      | Turned Off on Focus Loss     |
| No eligible match                                           | Not available · ban icon, switch disabled, reason text                     | no listener                                     | Unavailable                  |
| Finished match on end screen                                | Remote is off (end screen is not the scoring screen; leaving turns it off) | n/a                                             | no chip on `Game End Screen` |

The "editing text" reason copy is not drawn as its own frame: the toast is identical to the dialog toast with the reason string below. Add it when slice 06 wires the editor guard.

## 4. Offline handoff

Popover note: works offline with Bluetooth only, turns off on leave/switch/reload. Setup steps 1–3 are the hand-off between iPad Settings, the PWA and the watch's own "Open the PWA and check the score" screen (`verifyPwa`). The PWA gives no readiness signal.

## 5. Accessibility and non-color cues

| Element             | Role / accessible name                                                              | Non-color cue                                                      |
| ------------------- | ----------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| Chip                | `button`, name = `{name}, {state}`, `aria-haspopup="dialog"`                        | icon (keyboard / check / pause / ban) + state word                 |
| Popover             | `dialog`, labelled by title, focus moves in, Esc / Close returns focus to chip      | title + close button                                               |
| Switch              | `role="switch"`, `aria-checked`, `aria-disabled` + `aria-describedby` = status line | On/Off word beside it, knob glyph (check / x / ban), knob position |
| Status line, toasts | `role="status"` (polite); focus-loss notice announced once                          | icon + sentence                                                    |
| Key rows            | list; each item "Key A: add point, {team name}"                                     | keycap letter, plus/minus glyph, team name text (not color only)   |
| Touch targets       | chip 60 px, close 44 px, switch row ≥ 56 px                                         |                                                                    |
| Dynamic Type        | popover grows vertically (max-height with scroll), chip text wraps to two lines     |                                                                    |

## 6. Copy (new React keys, `remote.*`; names are data-free, team names come from the match)

| Key                                      | es-ES                                                                                                         | en                                                                                              | pt-BR                                                                                              |
| ---------------------------------------- | ------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------- |
| `remote.name`                            | Mando del reloj                                                                                               | Watch remote                                                                                    | Controle do relógio                                                                                |
| `remote.state.on/off/paused/unavailable` | Activado / Desactivado / En pausa / No disponible                                                             | On / Off / Paused / Not available                                                               | Ativado / Desativado / Pausado / Indisponível                                                      |
| `remote.toggle`                          | Usar mando del reloj                                                                                          | Use watch remote                                                                                | Usar controle do relógio                                                                           |
| `remote.status.off`                      | Desactivado. La puntuación táctil funciona igual.                                                             | Off. Touch scoring works as usual.                                                              | Desativado. A pontuação por toque funciona normalmente.                                            |
| `remote.status.on`                       | Activado. Las teclas del reloj puntúan este partido.                                                          | On. Watch keys score this match.                                                                | Ativado. As teclas do relógio pontuam esta partida.                                                |
| `remote.keys.title`                      | Teclas que envía el reloj                                                                                     | Keys sent by the watch                                                                          | Teclas enviadas pelo relógio                                                                       |
| `remote.keys.add` / `remove`             | Sumar punto / Quitar punto                                                                                    | Add point / Remove point                                                                        | Somar ponto / Remover ponto                                                                        |
| `remote.steps.title`                     | Configura el reloj                                                                                            | Set up the watch                                                                                | Configure o relógio                                                                                |
| `remote.steps.1`                         | Empareja el reloj en Ajustes › Bluetooth del iPad.                                                            | Pair the watch in iPad Settings › Bluetooth.                                                    | Emparelhe o relógio em Ajustes › Bluetooth do iPad.                                                |
| `remote.steps.2`                         | Deja este partido en pantalla y activa el interruptor.                                                        | Keep this match on screen and turn the switch on.                                               | Mantenha esta partida na tela e ative a chave.                                                     |
| `remote.steps.3`                         | En el reloj, confirma que la app muestra el marcador correcto.                                                | On the watch, confirm the app shows the right score.                                            | No relógio, confirme que o app mostra o placar correto.                                            |
| `remote.note.honest`                     | La app no puede saber qué teclado está conectado. El interruptor solo activa las teclas.                      | The app cannot tell which keyboard is connected. The switch only turns the keys on.             | O app não sabe qual teclado está conectado. A chave apenas ativa as teclas.                        |
| `remote.note.offline`                    | Funciona sin conexión, solo con Bluetooth. Se desactiva al salir de esta pantalla, cambiar de app o recargar. | Works offline with Bluetooth only. Turns off when you leave this screen, switch apps or reload. | Funciona offline só com Bluetooth. Desativa ao sair desta tela, trocar de app ou recarregar.       |
| `remote.note.separate`                   | Independiente del mando de la pantalla de configuración.                                                      | Separate from Remote Controller in Setup.                                                       | Independente do controle da tela de configuração.                                                  |
| `remote.guard.dialog`                    | En pausa: cierra el aviso abierto para seguir puntuando con el reloj.                                         | Paused: close the open message to keep scoring with the watch.                                  | Pausado: feche o aviso aberto para continuar pontuando com o relógio.                              |
| `remote.guard.focusLost`                 | El mando del reloj se desactivó porque la app perdió el foco. Actívalo de nuevo para continuar.               | Watch remote turned off because the app lost focus. Turn it on again to continue.               | O controle do relógio foi desativado porque o app perdeu o foco. Ative-o novamente para continuar. |
| `remote.guard.unavailable`               | Inicia o reanuda un partido para usar el mando del reloj.                                                     | Start or resume a match to use the watch remote.                                                | Inicie ou retome uma partida para usar o controle do relógio.                                      |

The key letters A, Q, B, W are identical in all locales. Existing PRD keys `remote.connect_watch`, `remote.scanning`, `remote.open_settings`, `remote.enter_watch_code`, `remote.disconnect`, `remote.handoff_hint` are native-only and stay for slice 13.

## 7. Watch HID states review (score-free, layout retained)

Reviewed `watch/docs/design/ui-spec.md` §8 and PNG fixtures `remoteLocked`, `remote`, `remoteNotSent`, `remoteOff`, `verifyPwa` (es/en/pt samples) against the 410 × 502 actual grid.

- Layout: approved stacked cards unchanged; A round badge / B square badge, purple / amber borders (identity not color alone).
- Score-free: no score, games, sets, +1 or ACK in HID fixtures; strip reads `Remote only · No score` / `Solo mando · Sin marcador` / `Só controle · Sem placar`.
- Status not color-only: every state has icon + words (`Not sent` with ✕, `Disconnected` with Bluetooth-off icon, lock icon on `Hold to unlock`).
- Catalogs: es-ES / en / pt-BR have identical 149 keys and matching `{placeholders}` (checked by script).
- Open item carried from the plan: `watch/AGENTS.md` says images are 2× of 410 × 502; actual PNGs are 410 × 502 (plan wins; match the real pixel grid).
- Not verified here: LVGL rendering and physical legibility (slices 07 and 11).

## 8. Open points for the product owner

1. Confirm the name "Watch remote" (vs "Remote control").
2. Confirm the chip placement in the top bar and popover form factor (vs bottom sheet).
3. Confirm the Esc / Close focus-return and text-editing guard copy.

Hardware results: NOT RUN (design slice).
