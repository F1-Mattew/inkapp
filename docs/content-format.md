# Writing courses

Courses are plain UTF-8 text files in `apps/math/content/courses/`. Each course has its own folder:

```
apps/math/content/courses/school-courses/
  course.txt                  the outline: units and lessons, in order
  signed-numbers.lesson       one file per lesson
  signed-numbers-ex1.lesson
  ...
```

Run `make check` after every change. Errors look like `apps/math/content/courses/x/foo.lesson:42: choice needs exactly one correct option '- [x]'`.

Run `make preview` to render every card into `build/preview/` (as first shown, and with everything revealed). It warns when a card is too tall for the screen.

## course.txt

```
id: my-course          # unique, no spaces; used in save files: never change it
kind: short                     # short = one idea per lesson; full (default) = theory and many exercises;
                                # check = tries the app on the tablet, no maths (debug version)
order: 1                        # optional: courses are listed by increasing order (0 if left out)
title: My course
subtitle: One line shown under the title

unit: 1. Warm-up
lesson: signs.lesson
lesson: squares.lesson

unit: 2. Reading formulas
lesson: sigma.lesson
```

The home screen lists the short courses first, then the full ones, each by `order:`, then in alphabetical order of their folder names. At the end of a course, **Next course** opens the next one of the same kind: this is how *From Zero to Linear Regression* leads to *From curves to neural networks*. The `check` course has a button at the top instead, in the [debug version](debug.md) only: nothing done in it counts for the reviews, the levels or "Continue".

The order of the lessons is the order of this file: do not put numbers in the names of the lesson files, so that a chapter can be added in the middle.

### The order of the full courses

The two full courses are read one after the other, `school-courses`, then `to-neural-networks`. A chapter (a lesson and its exercise sets, `x`, `x-ex1`, `x-ex2`) uses only what the chapters before it taught. `tests/run_notions.sh`, part of `make test`, checks it with the list in `tests/notions.txt`: each line gives a notion, the chapter that teaches it, and an expression that finds it. When you add a chapter that teaches something new, add a line. To name a thing before its chapter ("this is called *backpropagation*"), write it in *italics*: the test does not count it. A `see:` of a full course can only point to an earlier chapter.

## Lesson files

A lesson has a header, then items. Each item starts with `== kind`.

```
id: signs                        # unique in the course, no spaces; never change it
title: Plus, minus and order of operations
summary: The sign rules used everywhere later
minutes: 6

== read
title: Why start here?
First paragraph. Lines that follow are joined into the same paragraph.

A blank line starts a new paragraph.
- A line starting with "- " is a bullet point.

== choice
q: What is $(-4) \times (-5)$?
- [ ] $-20$
- [x] $20$
- [ ] $-9$
hint: Both numbers are negative.
why: Same signs give a positive result.
```

Lines starting with `#` are comments.

### Linking to a full course

A lesson of a short course names the lesson of a full course that covers its topic in depth (the tests require it):

```
id: signs
title: Plus, minus and order of operations
see: school-courses/signed-numbers     # course-id/lesson-id
```

In the app, a **Course** button then appears at the top of every card of that lesson, and a **Too hard? Full course** button appears after a missed exercise. Both open the course screen on that lesson. The course screen shows **Back to: ...**, which returns to the exact card that was left.

The exercise sets of a full course use the same field to name the lesson of their own chapter. The buttons then read **Lesson** and **Stuck? Read the lesson**.

An item can point somewhere more precise than its lesson with its own `see:` line, right after `== kind`. `make check` reports a `see:` that names no existing lesson. A translation must have the same `see:` lines as the English file.

### Item kinds

| Kind | What the learner does | Required fields |
|------|-----------------------|-----------------|
| `read` | Reads an explanation card. | text or `figure:` |
| `steps` | Reads a worked example. The steps appear one by one. | `- step` lines |
| `choice` | Picks one answer. They get a second chance with a hint, then see the answer. | `q:`, 2 to 6 options, exactly one `- [x]` |
| `number` | Types a number on a keypad. They get 3 tries. | `q:`, `answer:` |
| `write` | Works it out on paper, reveals the solution step by step, then says whether they got it. | `q:`, `solution:` with `- step` lines |

| `play` | Moves things in an interactive view and looks. No question, no score. | `q:`, `lab:` |
| `lab` | Solves an interactive problem, different each time. They get 3 tries, then see the answer. "Another one" gives a new problem at their level. | `q:`, `lab:` |
| `ask` | Tries something (in an interactive view if there is a `lab:`), then says what they saw. No right answer, no score; the answer goes to `data/attempts.log`. | `q:`, 2 or 3 short options, all `- [ ]` |

### Labs

`lab:` names the interactive view and `level:` (1 if left out) how hard the problem is. The numbers change every time, so `q:`, `hint:` and `why:` must be true for all of them.

```
== lab place
q: Put your curve on the dashed one.
lab: match-curve
level: 2
hint: Place the lowest (or highest) point first.
why: At $x = h + 1$ the square is $1$, so the curve is at $k + a$.
```

| Lab | The learner | Levels |
|---|---|---|
| `area` | cuts a rectangle in four to multiply two brackets (exploring: the square of side $a + b$ and its pieces) | 1: $(x + b)(x + d)$; 2: any two brackets, with minus signs |
| `sum` | unrolls a sum, one cell per value of $i$ (exploring: columns that change beside columns that do not) | 1: the substitution is written; 2: it is not, and $i$ may start elsewhere than at 1; 3: with the rules, from $\sum x_i$ |
| `machine` | follows a number through machines in a row (exploring: changes `x`, `a` and `b`) | 1: forwards and backwards; 2: finds the two hidden numbers; 3: the same machines in both orders |
| `match-line` | puts $y = mx + p$ on the dashed line | 1: slopes in halves; 2: in quarters; 3: through two points, shown only once checked |
| `rate` | works out the average rate between two points of a curve (exploring: drags both) | 1: types the two changes and the rate; 2: places the second point for a given rate |
| `match-curve` | puts $y = a f(x - h) + k$ on the dashed curve | 1: `h` and `k`; 2: `a` too; 3: another curve, shown only once checked |
| `growth` | puts $y = a b^x$ on the dashed curve | 1: `b`; 2: `a` too; 3: through two points, shown only once checked |
| `logs` | types logarithms (exploring: walks along the powers of a base) | 1: with a ruler of powers; 2: from the logs of `A` and `B` only |
| `frequencies` | finds what is in the bag from as many draws as they like | 1: two colours; 2: three |
| `cases` | counts the outcomes of two dice | 1: their sum, table filled in; 2: sum, largest or distance, odd dice, empty table |
| `balance` | puts the support at the mean | 1: equal weights, the beam tilts; 2: probabilities, it does not; 3: only the table |
| `spread` | types the mean and the spread of some values (exploring: moves four values) | 1: four values, square by square; 2: five values, down to the standard deviation |
| `bell` | finds the centre and the width of a bell | 1: on the dashed curve; 2: from 400 draws |
| `bell-area` | links edges and areas under a bell (exploring: drags both edges) | 1: places the edges for 68, 95 or 99.7%; 2: types three areas |
| `combine` | reaches a point with `s u + t v` | 1: whole numbers; 2: halves; 3: from the numbers, the path shows only once checked |
| `dot` | links the dot product to the picture (exploring: drags both arrows, with the shadow) | 1: types the two products and their sum; 2: both lengths and the cosine too; 3: drags `v` to reach a given product |
| `projection` | finds the point of a line closest to `v` | 1: drags it; 2: types `u.v`, `u.u`, `t` and the point |
| `matrix-grid` | drags the images of `i` and `j` | 1: turns, flips, stretches; 2: any small matrix; 3: from the numbers, the grid shows only once checked |
| `matrix-point` | puts the point where the matrix sends it | 1: with the two arrows drawn; 2: from the numbers |
| `compose` | types the product of two matrices (exploring: two moves out of six, in both orders) | 1: simple moves, with pictures; 2: any small matrices, `AB` or `BA` |
| `determinant` | links the determinant to an area (exploring: drags `i` and `j`) | 1: types `ad`, `bc` and the difference; 2: drags `j` to reach a given determinant; 3: the determinant of a product |
| `inverse` | goes back to where a point came from | 1: reads it in the moved grid; 2: types the inverse, determinant 1 or -1; 3: any determinant |
| `eigen` | finds an arrow that the matrix does not turn | 1: the image is drawn; 2: it shows only once checked; 3: types the sum, the product and the two eigenvalues |
| `layer` | types `Wx`, `Wx + b`, then the ReLU (exploring: shifts the moved grid) | 1: two inputs; 2: three |
| `secant` | fills three cells (exploring: drags B towards A) | 1: two rates, then the slope; 2: the rate as a formula in h |
| `tangent` | turns a line until it touches the curve at A | 1: a parabola; 2: a cubic |
| `slope-curve` | taps the curve of the slopes among four (exploring: drags the point along f) | 1: one or two flat places; 2: three, or a flat place without a turn |
| `rules` | fills the derivative (exploring: grows a rectangle u × v) | 1: a cubic; 2: x², ln x and 1/x at a point; 3: a product |
| `chain` | fills values, slopes and their product (exploring: a small step passed on) | 1: two functions; 2: three |
| `minimum` | finds the lowest point (exploring: a curve with two hollows) | 1: from the curve of f′; 2: a parabola by computing; 3: a cubic |
| `partial` | fills the partial derivatives (exploring: two slices through a map) | 1: a formula in x and y, then the gradient; 2: a loss with two examples |
| `gradient-arrow` | turns the arrow uphill (exploring: drags the point) | 1: round hills; 2: stretched ones; 3: a hill and a basin |
| `directional` | turns the direction d until the slope along it is the one asked | 1: the gradient is drawn; 2: only the map; 3: three cells |
| `jacobian` | fills the four slopes (exploring: a square and its bent image) | 1: at a point; 2: of a layer; 3: estimates F(p + h) |
| `steepest` | taps the point where the slope is steepest | 1: one hill; 2: a hill and a basin |
| `fit-line` | places a model on the map (w, b), or lowers its loss | 1: from its line; 2: types the errors and the loss; 3: without seeing the map |
| `descent-step` | puts the point where the next step lands | 1: the slope is given; 2: only the formula; 3: two steps ahead |
| `descent-rate` | chooses the learning rate | 1: the steps follow; 2: they show only once checked; 3: a long valley, two variables |
| `batch` | types two steps, each on two examples (exploring: size of the batch and learning rate) | one |
| `momentum` | types two steps with a memory, or chooses `β` | 1: two steps; 2: ends in the marked zone of a long valley |
| `adam` | types the first step of Adam (exploring: Adam beside plain descent) | 1: from the slope to the new weight; 2: two weights, plain step and Adam step |
| `graph-forward` | types the values of a small network, left to right (exploring: changes `w` and `b`) | 1: `L = (wx + b - t)^2`; 2: two weights and a ReLU |
| `graph-backward` | types the slopes, right to left (exploring: changes `w` and `b`) | 1: the first slope is given; 2: none is; 3: two weights and a ReLU |
| `graph-mistake` | taps the first wrong slope | 1: one weight and a bias; 2: two weights and a ReLU |
| `neuron` | sets `w` and `b` of one neuron with two inputs | 1: parts black and white points; 2: types where the border meets the axes |
| `relu` | reads the neurons in a broken line (exploring: adds two of them up) | 1: one; 2: two |
| `softmax` | types probabilities and slopes (exploring: three scores and the temperature) | 1: from the exponentials; 2: `p - y`, then the new score |
| `train` | chooses the size of a small network, trained on the spot (exploring: neurons, learning rate, steps, data) | one |
| `overfit` | chooses the degree of a fitted curve (exploring: the degree and the penalty on the coefficients) | 1: both errors shown; 2: the points that judge it hidden |
| `convolution` | types the empty cells of the result (exploring: drags the window) | 1: two cells, weights 0 and 1, the window is shown; 2: four cells, negative weights, no window |
| `which-kernel` | finds which of eight kernels gave the result (exploring: tries them) | 1: simple shapes; 2: shapes with a hole or bars |
| `pooling` | types the four numbers left | 1: the largest of each block; 2: the mean |

In a lab with empty cells, a tap on a cell opens the keypad and **Next** goes to the following one. Once checked, the wrong cells are crossed out and the right ones stay.

In a review, a lab comes back at the level the learner has reached, never below the one in the file. Two problems in a row solved at the first try open the next level, two missed in a row go back one.

### Fields

| Field | Meaning |
|-------|---------|
| `title:` | Optional heading of the card. |
| `q:` or `text:` | The question, or the body of the card. Plain lines after it continue the text. |
| `hint:` | One hint. Repeat it for a ladder of hints, from a gentle nudge to almost the answer. |
| `why:` | Explanation shown after the answer, whether it was right or wrong. |
| `answer:` | For `number`: an expression such as `3.5`, `7/2`, `-18`, `sqrt(2)` or `16.9/18`. |
| `tolerance:` | For `number`: the accepted error. The default is 0.5% of the answer (at least 0.005). |
| `solution:` | Followed by `- step` lines. For `choice` and `number`, the steps are shown after a wrong final answer. |
| `figure:` | A plot. See below. |
| `see:` | The full course for this item, if it differs from the lesson's (see "Linking to a full course"). |

To give an item a stable id (so that saved progress survives reordering), write it after the kind: `== choice sign-of-product`. Otherwise items are numbered 1, 2, 3, ...

An indented line continues the previous field (a choice, a step, a hint):

```
- [x] Each extra thousand of advertising goes with
  about 1.3 thousand more sales
```

## Text and formulas

- `*italic*`, `**bold**`
- `$...$` is an inline formula and `$$...$$` is a formula on its own line, centred.
- `\$` is a literal dollar sign.

Formulas use a LaTeX subset:

| Write | For |
|-------|-----|
| `x^2`, `x_i`, `x_i^2`, `x^{n+1}` | superscripts and subscripts |
| `\frac{a}{b}`, `\sqrt{x}` | fractions, roots |
| `\bar{x}`, `\hat{y}`, `\tilde{x}`, `\vec{v}`, `\dot{x}` | accents (`\overline`, `\widehat` also work) |
| `\sum_{i=1}^{n}`, `\prod`, `\int` | big operators |
| `\left( ... \right)` | parentheses that grow with their content |
| `\alpha` ... `\omega`, `\Delta`, `\Sigma`, ... | Greek letters |
| `\cdot \times \div \pm \le \ge \ne \approx \to \implies \iff \in \partial \infty` | symbols |
| `\ln \log \exp \sin \cos \min \max \Var \Cov \Cor \E` | upright function names (`\operatorname{name}` for others) |
| `\mat{a & b \\ c & d}`, `\mat{x \\ y}` | matrices and column vectors |
| `\text{...}`, `\mathrm{...}`, `\mathbf{...}` | upright text, roman, bold |
| `\boxed{...}` | a framed result |
| `\, \; \quad \qquad` | spaces |
| `f'(a)` | primes |

An unknown command is an error, so typos are caught by `make check`.

## Figures

```
figure:
  axes 0 6 0 10                  # xmin xmax ymin ymax (required)
  xlabel ads x
  ylabel sales y
  curve (x-3)^2 + 1              # y = f(x)
  tangent (x-3)^2 + 1 at 4.5     # tangent line and point
  points 1 3, 2 5, 3 6           # scatter plot
  line 2.1 1.3                   # y = 2.1 + 1.3x
  residuals 2.1 1.3              # dashed gaps from the last points to that line
  squares 2.1 1.3                # a shaded square on each gap: its area is the squared error
  point 3 6 mean point           # highlighted point with a label
  vline 3 label                  # dashed guides
  hline 6 label
  height 420                     # pixels at 300 dpi (150..1000)
```

Each figure command is indented by two spaces under `figure:`. The figure is drawn below the text of the card, wherever it stands in the file: write "the drawing below", not "here is:".

Instead of `axes`, a figure can be a rectangle cut in pieces, for products and small tables:

```
figure:
  boxes 3 2 | 3 2                          # widths of the columns | heights of the rows
  top $a$ | $b$                            # optional: above each column
  left $a$ | $b$                           # optional: left of each row
  cells $a^2$ | *$ab$ | *$ab$ | $b^2$      # row by row; * shades the piece
```

or a number line, with arrows drawn one above the other:

```
figure:
  numberline -7 7
  hop 0 6 $+6$                             # from, to, optional label
  hop 6 -3 $-9$
```

## Translations

The course files are written in English. A translation sits next to the file it translates:

```
apps/math/content/courses/school-courses/
  course.txt
  course.fr.txt          title, subtitle and unit names in French
  powers.lesson
  powers.fr.lesson       the same lesson in French
```

- `course.fr.txt` holds `title:`, `subtitle:` and one `unit:` line per unit, in the same order as `course.txt`. Lessons are not listed again.
- A translated lesson is a full copy of the English file with the words translated. It must keep the same `id:`, the same items in the same order (with the same item ids), the same `[x]` options, the same `lab:` and `level:`, the same number of steps and hints, a `why:` and a `figure:` exactly where the English item has one, and the same answers. Translate figure labels too.
- `make check` compares every translation with its English lesson and names each difference. A translation with an error is not used: the app shows the English lesson instead.
- A lesson without a translation is shown in English.

In the app, the **EN / FR** buttons at the top of the home screen choose the language of the whole app (saved in `data/settings.txt`). During a lesson, the button next to the fold arrow shows the current card in the other language, until the next card. The space kept for the solution is measured in both languages, so switching never covers the paper.

To add a language, add it to `Lang` and `LANG_CODES` in `apps/math/src/content/content.h` and `content.c`, and a table of interface strings in `apps/math/src/app/strings.c`.

## Writing good lessons

See [pedagogy.md](pedagogy.md). In short:

- Use 5 to 12 items per lesson, about 5 to 10 minutes in total.
- Alternate: explain one idea, then practise it right away. Never put two explanation cards in a row without a reason.
- Give a worked example (`steps`) before asking for the same skill (`write`).
- Hints form a ladder: the first one points to the idea, the last one almost gives the answer.
- Always write a `why:`. It is where most of the learning happens.
- Keep cards short enough to leave room to write. `make preview` tells you when a card is too tall.
- Use one running story per course.
- The repository is in English. Translations sit next to the English files (see "Translations" above). When you change an English lesson, change its translation in the same commit.
