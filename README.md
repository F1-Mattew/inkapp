# InkApp: Math Workbook for Kobo

A maths exercise book for Kobo e-readers, written in native C. Short lessons, instant feedback and spaced review, with **scratch paper for the Kobo stylus right under every question**. You no longer have to hide the exercise to find room to write.

<p align="center">
  <img src="docs/screenshots/home.png" width="30%" alt="Home screen">
  <img src="docs/screenshots/ink.png" width="30%" alt="A question with handwritten scratch work">
  <img src="docs/screenshots/figure.png" width="30%" alt="An explanation card with a plot">
</p>

The first course, **From Zero to Linear Regression**, starts with sign rules and goes step by step through squares, Σ notation, derivatives, least squares, variance and covariance, up to a full regression done by hand. It has 19 lessons and 180 cards and exercises.

The second course, **Full courses: lessons and exercises**, takes each topic of the first one from the start, in a school format: a lesson (definitions, rules, worked methods), then two sets of exercises (direct application, then practice and problems). It has 14 chapters and 42 lessons; 11 chapters are adapted from the free textbooks of the French maths teachers' association [Sésamath](https://manuel.sesamath.net) (CC BY-SA). When an exercise of the regression course is too hard, the **Course** button (and a button shown after a mistake) opens the chapter on that topic, with a button to come back to the exact card.

## What it does

- **The question stays on screen.** It sits in a panel at the top, and the rest of the screen is dot-grid paper. You can fold the question to one line to get even more room.
- **A real notebook.** It works like the Kobo Advanced Notebook: five pens (ballpoint, fountain, calligraphy, brush, highlighter) in five sizes and the notebook colours, a whole-stroke or precise eraser (also on the stylus eraser end), the highlighter on the stylus button, a lasso to move, resize or delete, clean shapes (draw, then hold the pen still), scribble to erase, undo and redo, clear page, and up to 20 pages per exercise. Your work is saved for each exercise.
- **Handwriting to maths or text.** Double-tap your writing with a finger (or lasso it), then tap *Formula* or *Text*. It becomes a typeset formula (digits, letters, operators, powers, indices, fractions, roots, sums and integrals) or plain text in French or English (print letters, accents included, with word lists). The recognisers are our own, small and fully offline (see [docs/recognition.md](docs/recognition.md)).
- **Learning by doing**, with mechanics from apps that work well (see [docs/pedagogy.md](docs/pedagogy.md)):
  - bite-sized lessons that alternate explanations and practice,
  - worked examples revealed one step at a time,
  - immediate feedback, a ladder of hints, and a second chance before the answer is shown,
  - stars for each lesson, and a daily streak,
  - spaced review (Leitner boxes): mistakes come back tomorrow, and correct answers come back later and later.
- **English and French.** The EN / FR buttons on the home screen switch the whole app and the course. During a lesson, one tap shows the current card in the other language, without translating everything. Translations are plain files next to the English ones (see [docs/content-format.md](docs/content-format.md#translations)).
- **Exercise types:** multiple choice, numeric answers on a big keypad (`7/2`, `3,5` and `-0.4` all work), and "work it out on paper, then compare with the solution" for derivations.
- **Proper maths typesetting.** A built-in TeX-like engine renders fractions, sums, roots, hats and bars. Small plots show curves, tangents, scatter plots, regression lines and residuals.
- **Made for e-ink.** It is black and white, has no animations, and uses large tap targets. It refreshes only the pixels that changed, with a clean full refresh from time to time to remove ghosting.
- **Runs on top of the Kobo interface.** It saves what Nickel shows, takes over the screen and touch input, and puts everything back when you quit. Nickel never restarts.

## Adding courses

Courses are plain text files. You don't need to write any code to add one:

```
== number
q: Solve $-4(7 - 2a) = 0$.
answer: 7/2
hint: The factor $-4$ is not zero, so the bracket must be.
why: $7 - 2a = 0$ gives $a = 3.5$.
```

See [docs/content-format.md](docs/content-format.md). `make check` validates every file and reports errors as `file:line: message`.

## Building

```sh
git clone --recursive https://github.com/F1-Mattew/inkapp.git
cd inkapp
make test        # unit tests, content check, simulator tour (desktop, no Kobo needed)
make kobo        # cross-compile for Kobo with Zig
make package     # build/kobo/mathbook/, ready to copy to the device
```

For details, see [docs/building.md](docs/building.md) and [docs/installing.md](docs/installing.md). To record a session on the Kobo and replay it on your computer, see [docs/recording.md](docs/recording.md). To see everything that happened on the device (the apps and Nickel, in one timeline), see [docs/tracing.md](docs/tracing.md).

## Supported devices

The app is developed for the **Kobo Libra Colour** (1264×1680, 300 dpi, Kobo Stylus 2). The screen size, rotation and touch quirks come from FBInk, so other recent Kobo models should work. On devices without a stylus (for example the Clara Colour), you write with your finger.

## Project layout

```
core/                 the shared InkApp core, for every app
  src/util            memory, strings, files, time, logging, UTF-8
  src/gfx             canvas, fonts, TeX-like formula engine, rich text
  src/ui              e-ink widget kit
  src/ink             strokes, eraser, undo/redo, ink files
  src/recog           handwriting recognition (formulas and text)
  src/platform        kobo/ (FBInk + evdev), sim/ (headless simulator), session recorder
  assets/fonts        fonts
  models              recognition models and word lists
apps/math/            Math Workbook
  src/app             screens (home, course, lesson, summary)
  src/content         course and lesson parser
  src/learn           progress, stars, spaced review
  src/expr            expression evaluator
  content/courses     courses (plain text)
  packaging           the launcher script installed on the Kobo
apps/chess/           Échecs: two players, or against a bot of six levels
  src                 the interface (chess.c) and the engine (moteur.c)
  tests               engine tests: move generation (perft) and tactics
apps/launcher/        "Mes apps": the app list, and inkapp.sh, which runs the chosen app
docs/                 documentation; docs/research/ holds the platform research and device measurements
tests/                unit tests, simulator tours (Math Workbook, Échecs, launcher) and session replay
tools/                recogniser training, device probes (tools/probe), ExecuTorch: model converter and armv7 runtime build (tools/executorch, docs/ml.md)
```

The design is explained in [docs/architecture.md](docs/architecture.md). This repository is **InkApp**: a shared core and apps built on it. Apps include only core headers, and `make core` builds the core alone to keep it that way. The plan is in [docs/research/REPO-STRUCTURE.md](docs/research/REPO-STRUCTURE.md).

## Contributing

Contributions are welcome, especially new courses. Read [CONTRIBUTING.md](CONTRIBUTING.md) first.

## License

GPL-3.0-or-later (the app links [FBInk](https://github.com/NiLuJe/FBInk), which is GPL-3.0). The fonts keep their own licenses: see [core/assets/fonts/LICENSES.md](core/assets/fonts/LICENSES.md). The full courses in `apps/math/content/courses/school-courses/` are under CC BY-SA 2.0 France, like the Sésamath textbooks they are adapted from: see [their LICENSE.md](apps/math/content/courses/school-courses/LICENSE.md).
