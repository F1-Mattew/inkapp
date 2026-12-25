# Pedagogy: what we borrowed and why

The app reuses mechanics from popular maths and language apps that are backed by learning research, and adapts them to e-ink and a stylus.

| Mechanic | Seen in | How it works here |
|----------|---------|-------------------|
| Bite-sized lessons | Duolingo, Brilliant | 5 to 12 cards, 5 to 10 minutes, with one idea per card. |
| Learning by doing | Brilliant | Each explanation is followed right away by an exercise on the same idea. |
| Touch the idea first | Brilliant, 3Blue1Brown | A short lesson opens on a `play` card: move the thing and see what follows, before any rule is stated. |
| Problems that never run out | Khan Academy | `lab` cards make a new problem each time. "Another one" gives one more, at the learner's level. |
| Levels that follow the learner | Duolingo, Math Academy | Each lab has 2 or 3 levels. Two problems in a row solved at the first try open the next one, two misses in a row go back. Later levels take the picture away and leave the numbers. |
| Worked examples, revealed step by step | Math Academy, textbooks | `steps` cards show one step per tap, so the learner can predict the next step before seeing it. |
| Immediate feedback with an explanation | Khan Academy, Brilliant | Right or wrong, the `why:` is shown at once. |
| Hint ladders | Khan Academy | Hints go from a nudge to almost the answer. Using one means the answer does not count as a first-try success. |
| Second chance | Duolingo | A wrong choice is crossed out, a hint appears, and the learner tries again. The answer is shown after the second miss (third for numbers). |
| Self-explanation and comparison | Classic study methods | `write` exercises: solve on paper, reveal the solution one step at a time, then say honestly whether you got it. |
| Mastery stars | Khan Academy, Duolingo | 3 stars when at least 90% of the exercises are right the first time, 2 stars from 60%, otherwise 1 star. The best result is kept. |
| Spaced repetition | Anki (Leitner boxes) | Every exercise enters a box. A right answer moves it up (review in 1, 3, 7, 16 or 35 days), and a mistake sends it back to tomorrow. "Review" on the home screen gathers up to 10 due exercises from all lessons, mixed together. |
| Streak | Duolingo | Shown quietly on the home screen. It counts consecutive days with practice. |
| A running story | Brilliant | Concepts are anchored in one concrete situation. |

## Two sides

- **One idea at a time** (`kind: short`): a lesson takes one idea and makes you use it, with figures, a worked example and applied exercises. It is quick, but one exercise can mix several skills. The plan of a short lesson: explore, the rule, a first problem to move, a worked example, a mistake to spot (Sam's), an application to a neuron or a model, then a problem without the picture.
- **The full courses** (`kind: full`): one chapter per topic, in the format of a school textbook. Each chapter has a lesson (definitions, rules, worked methods, a few checks) and two sets of exercises: set 1 applies one rule at a time, set 2 mixes them in longer exercises and problems. A learner can also do only the lesson of a chapter.

Every short lesson names its chapter with `see:`. When an exercise is too hard, the learner goes to the chapter, practises, and comes back to the same card. This is what keeps the short side short without leaving anyone stuck. In the full courses, a missed exercise leads back to the lesson of its chapter in the same way.

The short side has two courses, read one after the other:

- *From Zero to Linear Regression* (`road-to-regression`): the algebra, the derivatives and the statistics behind one line. Its last lesson, *From the line to the neuron*, shows that the line is already a small model to train.
- *From curves to neural networks* (`ideas`): the same ideas made general, up to training a network. Its lessons say where they pick up something from the first course.

When a rule is stated, say where it comes from: a drawing, three terms written out, or a check with numbers. A lesson that only states its rules sends the learner away with nothing to rebuild them from.

There are two full courses, and the second one carries on where the first one stops:

- *Full course 1: from numbers to statistics* (`school-courses`): signed numbers, fractions and percentages, powers, expanding, equations, functions and intervals, lines, systems, second degree, the mean, the sum sign, sequences and limits, the derivative at a point, derivative functions, variations, probability, expectation, variance, covariance, least squares.
- *Full course 2: maths for neural networks* (`to-neural-networks`): functions and composition, transformations, exponentials and logarithms, the normal distribution, distances and angles, vectors and matrices, the chain rule, several variables and the gradient, the Jacobian, gradient descent, eigenvectors, batches with momentum and Adam, networks and backpropagation, softmax and cross-entropy, training and generalising, convolutional networks.

A chapter uses only what the chapters before it taught. This is checked by a test (`tests/run_notions.sh`, see [content-format.md](content-format.md)), because it is easy to break when a chapter is added or moved.

The chapters of `to-neural-networks` were written for this app. Six chapters of `school-courses` are adapted from the free textbooks of [Sésamath](https://manuel.sesamath.net), an association of French maths teachers (CC BY-SA): their lessons, worked methods and exercises, so that the sequence follows what real teachers use in class. The other chapters were written for this app (the licence file lists them). The derivative, variations, expectation and variance chapters followed the Sésamath 1re S textbook for a while, but its exact licence could not be confirmed (it was published with Magnard), so they are back to our own lessons. Sources and licence: [apps/math/content/courses/school-courses/LICENSE.md](../apps/math/content/courses/school-courses/LICENSE.md).

OpenStax textbooks were considered for the later chapters but not used: their terms forbid feeding the books into AI tools without written permission. Yvan Monka's site [maths-et-tiques.fr](https://maths-et-tiques.fr/) is "all rights reserved", so it is only linked, never copied.

## Why paper matters

On a phone, maths apps limit you to taps. On a Kobo with a stylus you can do the real work: expanding, differentiating, filling in a table. So the question stays visible above a large writing area, and the work is saved for each exercise. Reviews start on a blank page, because seeing your old work would spoil the point of recalling it.

## What we avoid

- **Timers and lives.** They create stress and push learners to guess.
- **Animations.** They are useless on e-ink and cause flashing.
- **Long walls of text.** Cards must leave room for the paper.
- **Locked content.** All lessons are open. The app suggests the next lesson but never blocks you.

## Sources

- How Brilliant teaches maths: https://brilliant.org/resources/choosing-brilliant/how-brilliant-teaches-math/
- Duolingo, developing the Math course: https://blog.duolingo.com/developing-math
- Notes on Math Academy (mastery, spaced repetition, worked examples): https://notes.andymatuschak.org/Math_Academy
- Stanford, research on mastery-based practice software (2026): https://news.stanford.edu/stories/2026/01/online-mastery-math-practice-software-educational-impact-research
