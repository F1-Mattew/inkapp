# Device test backlog

Things that can only be checked on the Kobo, collected so that one test
session covers many of them. Each item says what to do and what the trace
(`.adds/inkapp-trace/trace.log`) or the logs should show. Remove an item
once a session has confirmed it; add the date to `research/DEVICE-FACTS.md`.

Before a session: install the packages, eject, turn on **Debug mode**
in the inkapp list ([debug.md](debug.md)), then follow the list. After
it: close inkapp, wait a few seconds, plug the cable in.

## The guided part

In the debug version, Math Lab's home screen has a **Check the tablet** button (*Tester la tablette*):
one short lesson, five cards, about three minutes. A card gives one thing to
try, then a tap says what was seen. The answers go to `data/attempts.log` and
are shown at the end.

Keep it that short: it only holds what changed since the last session. Replace
its cards after each one; the rest waits in the list below, for normal use.

| Card | What it checks |
|---|---|
| `whole` | Dragging over greys: no missing piece, no old curve left (item 13) |
| `pace` | One frame every 260 ms instead of 110: does it still follow (13) |
| `dots` | The busiest view while it moves: readable in black and white (31) |
| `lifted` | The greys come back clean once the pen lifts (22) |
| `worst` | The graph the learner found worst |

The longer check of 23 December (29 cards, "good but too long") confirmed items
5, 15, 18–21, 23, 27, 28 and 30, which are gone from the list
(`research/DEVICE-FACTS.md`, part 14). Items 4, 14 and 25 went wrong and wait
for a fix; 13, 22, 29 and 31 wait for a look at the new moving graphs. Items 2,
3, 10 and 11 were not really tried.

## Waiting for a session

| # | Area | What to do | What should happen |
|---|---|---|---|
| 1 | Start from NickelMenu | Tap the inkapp button, choose **inkapp**; keep the stylus near the glass while the list appears. | White flash, then the list; no shadow of the menu. Trace: `input: N event(s) from before our first frame dropped`, no `not grabbed` lines after `app start`. |
| 2 | Tap feedback | Tap an app card, and the close button. | The card or ✕ turns black at once, before the next screen. Trace: a `present … fast` right after the `ev pen-down`. |
| 3 | Closing with the stylus near | Tap ✕, keep the stylus hovering, tap again within a second. | Nickel's home screen comes back at once and ignores the second tap; Nickel answers normally once the stylus has moved away (2 s at most). Trace: `waited N ms … before giving the panel back`, no `not grabbed` before `input released`. |
| 4 | Handwriting with ExecuTorch | **23 Dec: a sentence came out wrong, a formula had one mistake.** In Math Lab, write a few answers of different lengths (a digit, an equation, a sentence). | Results as good as before. `mathlab.log`: `recognition: … points, N ms`, no `ExecuTorch run failed`. Expect roughly 30 ms for a short answer, 100–250 ms for a long one (part 10). |
| 6 | Auto-sleep inside an app | Leave an app untouched for 5 minutes. | The app steps aside before Nickel sleeps, and comes back on the next touch after wake. |
| 7 | Cable during Math Lab | Plug the cable while Math Lab is open, ideally just after writing (recognition running). | Math Lab quits within a second, Nickel's USB dialog shows; every file reads back on the computer. |
| 8 | Recording | Debug mode → **Math Lab (record)**, use it briefly, quit. | A new session in `.adds/mathlab/data/sessions/` that `tests/replay.sh` replays without differences. |
| 9 | NickelMenu entries | Restart the Kobo, open the inkapp button. | Only **inkapp** and **Sync**; the button is named inkapp. |
| 10 | Repository clean-up | Use Chess and the list after the clean-up PR is installed. | Same behaviour; texts now in English (the clean-up translates the user interface). |
| 11 | Math Lab beside Math Workbook | Install `mathlab/` and `inkapp/`, leave `.adds/mathbook/` alone, open Math Lab, then **Math Workbook (archive)**. | Math Lab opens with the stars of the full courses already there (`launch.log`: `progress imported from Math Workbook`); the archive opens as before, its own progress unchanged. |
| 12 | Normal and debug versions | Open **inkapp**, then Math Lab; close; turn on **Debug mode**, the same again, then **ML compare**; turn it off and close inkapp. | Normal: no **Check the tablet**, `trace.log` does not grow. The switch moves at once and the list comes back without Nickel's screen in between. Debug: the list says **inkapp debug**, the button is there, the trace grows; ML compare gives the list back at once and writes `data/ml-compare.txt` about three minutes later. Off again: Nickel's home screen comes back intact and the trace has stopped. |
| 13 | Dragging in Math Lab | **From curves to neural networks**, first card of the first three lessons: drag the handles slowly, then fast, with the stylus and with a finger. In the fourth, tap − and + quickly. | The view follows about 4 times a second, whole, in black and white, and is clean once the pen lifts; nothing outside the view flickers. Trace: `present … fast` lines at least 260 ms apart; note the time between `ev pen-move` and `present`. If it lags, the −/+ buttons must feel instant. |
| 14 | Handles under the pen | **23 Dec: with two edges together, the other one came.** Grab the two handles of **Two handles** when they are close together, and the tip of a gradient arrow. | The nearest one follows and does not jump under the pen. If it is hard to grab, note which. |
| 16 | Levels too easy or too hard | Do the short lessons once. | `attempts.log` in `.adds/mathlab/data/` has a line per check; read together after the session to tune the levels. |
| 17 | Exercise back to its lesson | In **Full course 2: maths for neural networks**, miss an exercise of a set, tap **Stuck? Read the lesson**, then **Back to: …**. | The lesson of the same chapter is outlined; the way back finds the same card. |
| 22 | Dense grids | In **Areas, and the way back**, sixth card, and **A layer is a move of space**, first card, drag the point. | The slanted grid follows without lagging behind the pen, and its lines are clean once the pen lifts. If the greys leave marks, note which card. |
| 24 | A point that slides along a curve | In **The curve of the slopes**, first card, drag the point along `f`. | Both halves follow the pen; the line in the lower half has no gaps after a fast drag. |
| 25 | Picking one drawing among four | **23 Dec: hard to see.** In **The curve of the slopes**, third card, tap the four small curves. | Each can be told apart at reading distance and is easy to hit with a finger. |
| 26 | A handle close to a small drawing | In **Slopes that multiply**, first card, drag the handle over the black segment, with `h` at its smallest. | The segment stays visible above the hand and does not vanish at the smallest step. |
| 29 | Two pictures of one model | In **A model is a point on a map**, first card, drag the point on the map, then do the sixth card with the pen on the line. | Line and map follow together; the grey error segments leave no marks. |
| 31 | Greys in the network's answer | In **Train a real network**, first card, and **What a neuron draws**, first card. | Black points, white points and the small frames stay readable on the grey side. |
| 32 | The readers of pictures: speed and quality | In a notebook, write five or six ordinary sentences, one per line, in French then in English. Circle each with the lasso, tap **Text**. | "Reading…" shows at once. The log has two lines per line of text, `recognition: reader 0` and `reader 1`, with the time: about 2 s in all is expected. Note what was written and what was read. |
| 33 | Sync, step by step | Open Sync from the Kobo menu. Look at a version, download it, leave for a book or Math Lab, come back, pause, continue, then install. Plug a USB cable in during another download. | Nothing starts without a tap. The percentage goes on after leaving, and starts again from where it stopped after a pause, a cable or a sleep. After installing, Sync opens again on the new version. |

## Watch for

- `crash` lines in the trace (the first test's chess segfault has not come back since the crash handler was added).
- `PM: Device 14000000.hwtcon failed to suspend: error -1` in `kernel` lines (seen during the fourth test, cause unknown).
- `screen guard: restoring …` with a large area: Nickel drew over an app (a sync error notice did in the sixth test); the guard put the app back.
