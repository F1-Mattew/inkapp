# Writing courses

Courses are plain UTF-8 text files in `content/courses/`. Each course has its own folder:

```
content/courses/road-to-regression/
  course.txt          the outline: units and lessons, in order
  01-signs.lesson     one file per lesson
  02-squares.lesson
  ...
```

Run `make check` after every change. Errors look like `content/courses/x/03-foo.lesson:42: choice needs exactly one correct option '- [x]'`.

Run `make preview` to render every card into `build/preview/` (as first shown, and with everything revealed). It warns when a card is too tall for the screen.

## course.txt

```
id: road-to-regression          # unique, no spaces; used in save files: never change it
title: From Zero to Linear Regression
subtitle: One line shown under the title

unit: 1. Warm-up
lesson: 01-signs.lesson
lesson: 02-squares.lesson

unit: 2. Reading formulas
lesson: 05-sigma.lesson
```

Courses are listed in alphabetical order of their folder names.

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

### Item kinds

| Kind | What the learner does | Required fields |
|------|-----------------------|-----------------|
| `read` | Reads an explanation card. | text or `figure:` |
| `steps` | Reads a worked example. The steps appear one by one. | `- step` lines |
| `choice` | Picks one answer. They get a second chance with a hint, then see the answer. | `q:`, 2 to 6 options, exactly one `- [x]` |
| `number` | Types a number on a keypad. They get 3 tries. | `q:`, `answer:` |
| `write` | Works it out on paper, reveals the solution step by step, then says whether they got it. | `q:`, `solution:` with `- step` lines |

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
  point 3 6 mean point           # highlighted point with a label
  vline 3 label                  # dashed guides
  hline 6 label
  height 420                     # pixels at 300 dpi (150..1000)
```

Each figure command is indented by two spaces under `figure:`.

## Writing good lessons

See [pedagogy.md](pedagogy.md). In short:

- Use 5 to 12 items per lesson, about 5 to 10 minutes in total.
- Alternate: explain one idea, then practise it right away. Never put two explanation cards in a row without a reason.
- Give a worked example (`steps`) before asking for the same skill (`write`).
- Hints form a ladder: the first one points to the idea, the last one almost gives the answer.
- Always write a `why:`. It is where most of the learning happens.
- Keep cards short enough to leave room to write. `make preview` tells you when a card is too tall.
- Use one running story per course. This course uses a shop that tracks its advertising and sales.
- The repository is in English. Translations will live in their own course folders.
