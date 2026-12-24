# Device test backlog

Things that can only be checked on the Kobo, collected so that one test
session covers many of them. Each item says what to do and what the trace
(`.adds/inkapp-trace/trace.log`) or the logs should show. Remove an item
once a session has confirmed it; add the date to `research/DEVICE-FACTS.md`.

Before a session: install the packages, eject, then follow the list. After
it: close inkapp, wait a few seconds, plug the cable in.

## The guided part

Math Lab's home screen has a **Check the tablet** button (*Tester la tablette*):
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

The longer check of 23 December (29 cards, "good but too long") covered items
2–6, 10, 11, 13–15, 18–23, 25 and 27–31. The learner's only complaint was
about complex graphs that move: 13, 22, 27, 29 and 31 are open again. The others
stay in the list until the answers themselves have been read.

## Waiting for a session

| # | Area | What to do | What should happen |
|---|---|---|---|
| 1 | Start from NickelMenu | Tap the inkapp button, choose **inkapp**; keep the stylus near the glass while the list appears. | White flash, then the list; no shadow of the menu. Trace: `input: N event(s) from before our first frame dropped`, no `not grabbed` lines after `app start`. |
| 2 | Tap feedback | Tap an app card, and the close button. | The card or ✕ turns black at once, before the next screen. Trace: a `present … fast` right after the `ev pen-down`. |
| 3 | Closing with the stylus near | Tap ✕, keep the stylus hovering, tap again within a second. | Nickel's home screen comes back at once and ignores the second tap; Nickel answers normally once the stylus has moved away (2 s at most). Trace: `waited N ms … before giving the panel back`, no `not grabbed` before `input released`. |
| 4 | Handwriting with ExecuTorch | In Math Lab, write a few answers of different lengths (a digit, an equation, a sentence). | Results as good as before. `mathlab.log`: `recognition: … points, N ms`, no `ExecuTorch run failed`. Expect roughly 30 ms for a short answer, 100–250 ms for a long one (part 10). |
| 5 | Sleep inside an app | In an app, press the power button, wait, wake the Kobo. | The app comes back, not Nickel's sleep screen or home screen. Trace: `suspended of N s`, then the app's frame. |
| 6 | Auto-sleep inside an app | Leave an app untouched for 5 minutes. | The app steps aside before Nickel sleeps, and comes back on the next touch after wake. |
| 7 | Cable during Math Lab | Plug the cable while Math Lab is open, ideally just after writing (recognition running). | Math Lab quits within a second, Nickel's USB dialog shows; every file reads back on the computer. |
| 8 | Recording | NickelMenu → **Math Lab (record)**, use it briefly, quit. | A new session in `.adds/mathlab/data/sessions/` that `tests/replay.sh` replays without differences. |
| 9 | NickelMenu entries | Restart the Kobo, open the inkapp button. | Only **inkapp**, **Math Lab (record)** and **ML compare**; the button is named inkapp. |
| 10 | Repository clean-up | Use Chess and the list after the clean-up PR is installed. | Same behaviour; texts now in English (the clean-up translates the user interface). |
| 11 | Math Lab beside Math Workbook | Install `mathlab/` and `inkapp/`, leave `.adds/mathbook/` alone, open Math Lab, then **Math Workbook (archive)**. | Math Lab opens with the stars of the full courses already there (`launch.log`: `progress imported from Math Workbook`); the archive opens as before, its own progress unchanged. |
| 12 | NickelMenu entry for recordings | Point **Math Lab (record)** and **ML compare** at `.adds/mathlab/`. | Both start from the new folder. |
| 13 | Dragging in Math Lab | **From curves to neural networks**, first card of the first three lessons: drag the handles slowly, then fast, with the stylus and with a finger. In the fourth, tap − and + quickly. | The view follows about 4 times a second, whole, in black and white, and is clean once the pen lifts; nothing outside the view flickers. Trace: `present … fast` lines at least 260 ms apart; note the time between `ev pen-move` and `present`. If it lags, the −/+ buttons must feel instant. |
| 14 | Handles under the pen | Grab the two handles of **Two handles** when they are close together, and the tip of a gradient arrow. | The nearest one follows and does not jump under the pen. If it is hard to grab, note which. |
| 15 | Redirect after three misses | In **Move a curve**, miss an exercise three times, tap **Too hard? Full course**, then **Back to: …**. | The chapter is outlined in the full course; the way back finds the same card with its answer shown. |
| 16 | Levels too easy or too hard | Do the short lessons once. | `attempts.log` in `.adds/mathlab/data/` has a line per check; read together after the session to tune the levels. |
| 17 | Exercise back to its lesson | In **Full course 2: maths for neural networks**, miss an exercise of a set, tap **Stuck? Read the lesson**, then **Back to: …**. | The lesson of the same chapter is outlined; the way back finds the same card. |
| 18 | Typing in cells | In **Backpropagation: who is to blame?**, fill in the slopes: tap a cell, type, **Next**. Leave one wrong and check. | The framed cell is easy to hit with a finger and with the stylus; each digit shows at once; only the wrong cell is crossed out. |
| 19 | Dragging the convolution window | In **How a network sees: convolution**, second card, drag the grey window across the picture. | The window jumps from cell to cell with the pen and the framed result follows; greys stay readable after the pen lifts. |
| 20 | Many draws | In **Chance, drawn and counted**, first card, tap **+** beside `n` up to 5000. | Each step shows within about a quarter of a second, and the curve is readable. Trace: time between `ev pen-down` and `present`. |
| 21 | Small steps under the pen | Drag the support in **The centre and the spread** (steps of 0.1) and the two edges in **The bell curve**. | Any value can be reached with the pen alone; if not, note how far off and whether −/+ is enough. |
| 22 | Dense grids | In **Areas, and the way back**, sixth card, and **A layer is a move of space**, first card, drag the point. | The slanted grid follows without lagging behind the pen, and its lines are clean once the pen lifts. If the greys leave marks, note which card. |
| 23 | Two handles on one line | In **Do two arrows agree?**, first and ninth cards, move both points, also when they are close. | The nearest one follows; the grey shadow stays visible under the arrow. |
| 24 | A point that slides along a curve | In **The curve of the slopes**, first card, drag the point along `f`. | Both halves follow the pen; the line in the lower half has no gaps after a fast drag. |
| 25 | Picking one drawing among four | In **The curve of the slopes**, third card, tap the four small curves. | Each can be told apart at reading distance and is easy to hit with a finger. |
| 26 | A handle close to a small drawing | In **Slopes that multiply**, first card, drag the handle over the black segment, with `h` at its smallest. | The segment stays visible above the hand and does not vanish at the smallest step. |
| 27 | Curved grids | In **Seen from close, everything is a matrix**, first card, drag the square. | The dashed shape can be told from the plain one; the redraw keeps up (compare with 22). |
| 28 | A network trained at each tap | In **Train a real network**, first card, set `n` = 8 and `k` = 3000, then tap − and + beside `η`. | Each tap shows its result within about half a second. Trace: time between `ev pen-down` and `present`. If it is slower, the largest `n` or `k` has to come down. |
| 29 | Two pictures of one model | In **A model is a point on a map**, first card, drag the point on the map, then do the sixth card with the pen on the line. | Line and map follow together; the grey error segments leave no marks. |
| 30 | Long paths in grey valleys | In **A ball with a memory**, first and sixth cards, tap through the values of `β` and `η`. | The white path can be told from the black one, and the steps can be counted. |
| 31 | Greys in the network's answer | In **Train a real network**, first card, and **What a neuron draws**, first card. | Black points, white points and the small frames stay readable on the grey side. |

## Watch for

- `crash` lines in the trace (the first test's chess segfault has not come back since the crash handler was added).
- `PM: Device 14000000.hwtcon failed to suspend: error -1` in `kernel` lines (seen during the fourth test, cause unknown).
- `screen guard: restoring …` with a large area: Nickel drew over an app (a sync error notice did in the sixth test); the guard put the app back.
