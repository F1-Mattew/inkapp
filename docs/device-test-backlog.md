# Device test backlog

Things that can only be checked on the Kobo, collected so that one test
session covers many of them. Each item says what to do and what the trace
(`.adds/inkapp-trace/trace.log`) or the logs should show. Remove an item
once a session has confirmed it; add the date to `research/DEVICE-FACTS.md`.

Before a session: install the packages, eject, then follow the list. After
it: close inkapp, wait a few seconds, plug the cable in.

## Waiting for a session

| # | Area | What to do | What should happen |
|---|---|---|---|
| 1 | Start from NickelMenu | Tap the inkapp button, choose **inkapp**; keep the stylus near the glass while the list appears. | White flash, then the list; no shadow of the menu. Trace: `input: N event(s) from before our first frame dropped`, no `not grabbed` lines after `app start`. |
| 2 | Tap feedback | Tap an app card, and the close button. | The card or ✕ turns black at once, before the next screen. Trace: a `present … fast` right after the `ev pen-down`. |
| 3 | Closing with the stylus near | Tap ✕, keep the stylus hovering, tap again within a second. | Nickel's home screen comes back at once and ignores the second tap; Nickel answers normally once the stylus has moved away (2 s at most). Trace: `waited N ms … before giving the panel back`, no `not grabbed` before `input released`. |
| 4 | Handwriting with ExecuTorch | In Math Workbook, write a few answers of different lengths (a digit, an equation, a sentence). | Results as good as before. `mathbook.log`: `recognition: … points, N ms`, no `ExecuTorch run failed`. Expect roughly 30 ms for a short answer, 100–250 ms for a long one (part 10). |
| 5 | Sleep inside an app | In an app, press the power button, wait, wake the Kobo. | The app comes back, not Nickel's sleep screen or home screen. Trace: `suspended of N s`, then the app's frame. |
| 6 | Auto-sleep inside an app | Leave an app untouched for 5 minutes. | The app steps aside before Nickel sleeps, and comes back on the next touch after wake. |
| 7 | Cable during Math Workbook | Plug the cable while Math Workbook is open, ideally just after writing (recognition running). | Math Workbook quits within a second, Nickel's USB dialog shows; every file reads back on the computer. |
| 8 | Recording | NickelMenu → **Math Workbook (record)**, use it briefly, quit. | A new session in `.adds/mathbook/data/sessions/` that `tests/replay.sh` replays without differences. |
| 9 | NickelMenu entries | Restart the Kobo, open the inkapp button. | Only **inkapp**, **Math Workbook (record)** and **ML compare**; the button is named inkapp. |
| 10 | Repository clean-up | Use Échecs and the list after the clean-up PR is installed. | Same behaviour; texts now in English (the clean-up translates the user interface). |

## Watch for

- `crash` lines in the trace (the first test's Échecs segfault has not come back since the crash handler was added).
- `PM: Device 14000000.hwtcon failed to suspend: error -1` in `kernel` lines (seen during the fourth test, cause unknown).
- `screen guard: restoring …` with a large area: Nickel drew over an app (a sync error notice did in the sixth test); the guard put the app back.
