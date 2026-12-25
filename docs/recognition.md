# Handwriting recognition

Double-tap handwriting on the scratch paper with a finger, or circle it with the lasso: it is selected, with **Formula**, **Text**, **Delete** and **Done** above it. **Formula** replaces the strokes with the same formula, typeset. **Text** replaces them with plain text, one line of text per line of writing (see "Text" below). It is one undo step, so **Undo** brings the handwriting back. A converted formula moves, resizes and erases like any other ink.

<img src="screenshots/convert.png" width="40%" alt="The quadratic formula, handwritten then converted">

This picture was made with the symbol engine. The line model, used today when the models are installed, misreads this same sample: it drops the ± and stops the root after b². See [Accuracy](#accuracy).

## Why our own engine

The Kobo Advanced Notebook converts with MyScript (`libiink.so` and its language files). That engine is proprietary and licensed to Kobo, so we cannot ship or call it. Open engines such as [Seshat](https://github.com/falvaro/seshat) (C++, GPL) or the large "ink to LaTeX" research models need a desktop-class runtime. So the app has its own engines, in plain C, offline:

- **Line models** (`core/src/recog/seq.c`, `lines.c`), used when `core/models/` is installed. A small neural network reads a whole line of strokes at once, so there is no fragile "cut into symbols first" step. One model for formulas, one for French and English text.
- **Readers of pictures** (`core/src/ml/line_et.cpp`, `core/src/recog/picture.c`), text only, in builds with ExecuTorch. Two networks other people trained on scans and photos of real handwriting. They replace the text line model when their files are installed.
- **Symbol engine** (`features.c`, `classify.c`, `segment.c`, `layout.c`, `text.c`), compiled into the binary. It is the fallback when the models are missing, or when the formula model writes something the formula engine cannot typeset (a matrix, for example).

## Line models

1. **Preprocessing** (`seq_features`, same code as `tools/seqrec/ink.py`). The writing is scaled by the median stroke size, each stroke is resampled every 0.15 units, and each point becomes 4 numbers: the pen movement (dx, dy), "pen just touched down", and the height against the middle of the line.
2. **Network**: two 1-D convolutions (the second halves the length), two bidirectional LSTM layers of 160 units, and one score per token and per step. About 1.1 M weights, stored as int8 (about 1 MB per model).
3. **Decoding** (CTC):
   - formulas: a beam search that only keeps well-formed LaTeX (every `\frac`, `^`, `_`, `\sqrt`, accent gets its braces), then `sin`, `cos`, `log`... become `\sin`, `\cos`, `\log`. Strokes added afterwards entirely to the left of the rest (an `x =` put in front) are read first, and a 1 or a 7 written from its foot, flag last, is turned round before it is read;
   - text: a beam search over characters that favours words of the word lists (`core/models/lexicon-fr.txt` and `lexicon-en.txt`, 30,000 words each). The lists come from film subtitles; `tools/seqrec/lexicon.py` adds the words of the courses, makes them count as common words, and leaves out vulgar words, so that a badly written word never turns into one. Words of the app's language weigh a little more. Unknown words (names, numbers) are still possible, at a cost.

The formula model is trained on Google's [MathWriting](https://arxiv.org/abs/2404.10690) (230,000 handwritten and 396,000 synthetic expressions), then fine-tuned with CROHME. There is no free French handwriting set with pen strokes, so the text model learns from lines made of real handwritten characters (CROHME and MathWriting), with accents (é è ê ë à â î ï ô ù û ü ç) drawn by the script and words from the word lists. In half of the lines some letters are joined: the pen goes on to the next letter in one stroke, corners are cut and small loops close up as in fast writing, dots and bars may come at the end of the word, and some letters look like others (an e like a c), so that the word list decides.

### Accuracy

Measured on writing the models never saw, against the symbol engine on the same files:

| Test | Symbol engine | Line models |
|---|---|---|
| CROHME expressions held out from training (1,742), exactly right | 34% | 49% |
| of which short ones (8 symbols or fewer) | 52% | 67% |
| MathWriting test set (1,000 expressions), exactly right | 5% | 36% |
| Lines of French and English text (1,000), separate letters, exactly right | 24% | 93% |
| the same, characters right | 81% | 99% |
| Lines with most letters joined (1,000), exactly right | 7% | 85% |
| the same, written fast: corners cut, small loops closed | 6% | 83% |
| **Real lines of English** by 48 people, on other tablets, exactly right | - | **6%** |
| the same, characters right | - | 74% |

The first four lines of text are assembled by a script, from letters written by 51 people who are in no training of the line model and from words of the word lists. **Real writing scores far lower**, as the last two rows show: count on the text model for a short word, not for a sentence. [ocr-models.md](ocr-models.md) compares it with ready-made vision models. On a PC one formula takes about 50 ms; the Kobo's ARM CPU is slower, and the app logs the time of each conversion (`recognition: N strokes, N points, N ms`).

The joined letters are drawn by a script, not by people, so true cursive writing still reads worse than separate letters: leaving clear loops in e and l helps.

## Readers of pictures

The text line model learnt from lines that a script put together from single letters. On lines people really wrote it falls to 7% exactly right. No set of real French lines with pen strokes exists, but networks that read *pictures* of handwriting do, already trained, small enough for the Kobo, and free to use:

| File | Network | Learnt from | Weights |
|---|---|---|---|
| `line.pte` | [PP-OCRv6 small](https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_safetensors) (PaddlePaddle, Apache 2.0), a small convolution + attention network | Print and handwriting in 50 languages | 3.0 M, once its 18,709 characters are cut down to our 131 |
| `line-fr.pte` | [PyLaia RIMES](https://huggingface.co/Teklia/pylaia-rimes) (Teklia, MIT), convolutions + LSTM | French letters written by 1,300 people | 5.3 M |
| `line-en.pte` | [PyLaia IAM](https://huggingface.co/Teklia/pylaia-iam) (Teklia, MIT), the same | English text written by 657 people | 5.3 M |

For each line of writing (`lines.c`):

1. **Drawing** (`recog_picture`). The strokes are drawn as each network likes them: 48 pixels high for PP-OCR, 128 for PyLaia, always with a pen 4% as wide as the line is high, whatever pen was used.
2. **Two opinions.** `line.pte` and the reader of the app's language give their scores for every character at every step.
3. **Vote** (`ctc_agree`). Each network proposes its ten best readings, eight with the word lists and two without. Both score every proposal, the word lists add their word, and the best total wins. They learnt from different people, so they often make different mistakes.

Formulas stay with `math.seq`. Without the files, or without ExecuTorch, text goes to `text.seq` as before.

### Accuracy

Lines real people wrote, by writers who are in no set used to tune the drawing or the vote. English: 240 lines written with a pen on a screen (BRUSH, IAM-OnDB, IAMonDo), drawn by the app's own code. French: 190 lines cut from scans (CREMMA, volunteers who copied Wikipedia: many names and dates), because there are no strokes to be had.

| | English: lines exact | characters | words | French: lines exact | characters | words |
|---|---|---|---|---|---|---|
| `text.seq` | 7% | 72% | 37% | needs strokes | | |
| `line.pte` alone | 32% | 91% | 71% | 5% | 85% | 50% |
| **Both, with the vote** | **41%** | **92%** | **75%** | **9%** | **87%** | **60%** |

So: usable for notes one is ready to correct, not a transcription to trust. A word that is in neither list (a name) is the usual mistake.

To score the binary of the Kobo itself, `make read-lines` builds `tests/read_lines.c`, which prints what it reads on a file of lines, on the Kobo or under `qemu-arm-static`.

## Your own hand

A model of the same name in `models/mine/` is preferred to the one of the app. [tools/personal](../tools/personal/README.md) makes them from annotated pages of one person: it measures every page with a model that never saw it, and keeps an eye on what the model still reads of other people.

## Symbol engine

The fallback engine, compiled into the binary.

1. **Features** (`features.c`). A group of strokes is scaled into a square, keeping its shape. The strokes are resampled at equal distances, and each piece adds to:
   - a 16×16 ink map;
   - four 8×8 maps, one per direction (0°, 45°, 90° and 135°).
   Eight numbers describe what the maps lose: the aspect ratio, the size compared to the rest of the writing, and the number of strokes.
2. **Classifier** (`classify.c`, `model_data.h`). A network with one hidden layer (ReLU) and int8 weights gives the probability of 96 symbols:
   - digits and Latin letters;
   - operators and relations;
   - brackets, √, ∑, ∫, ∞;
   - the common Greek letters;
   - a **junk** class, for groups of strokes that are not one symbol.
3. **Segmentation** (`segment.c`). A symbol is a run of 1 to 4 consecutive strokes. Every run whose strokes are close together is a candidate (`gate.c`). Dynamic programming keeps the split with the best total probability. Because of the junk class, wrong groupings score badly.
4. **Layout** (`layout.c`):
   - fraction bars take what is just above and below them;
   - √ takes what is under it;
   - ∑ and ∫ take their limits;
   - the rest is read left to right. A symbol that is clearly higher or lower than the one before it, and smaller, is a superscript or subscript.

   A small table tells where each symbol sits on its line (x is short, 2 is tall, y goes below the line). A little context fixes ambiguous shapes: an o between digits is a zero, an x between numbers is a times sign, and a lone bar is a one. Letters that spell sin, cos, tan, log, lim, ln or exp become function names.

The result is LaTeX that `gfx/math.c` typesets. On the page it is stored as a stroke of kind `INK_TEXT` that holds the LaTeX and its box.

### Accuracy of the symbol engine

These figures come from CROHME expressions held out from training, written by other people (`tools/recog/eval.c`):

- isolated symbols: about 91% (the errors are mostly shapes that are the same by hand: x and ×, 0 and o, 1 and |, z and 2, c and C);
- layout alone, given the right symbols: about 77% of whole expressions exactly right;
- whole expressions, end to end: about 34% exactly right. Long expressions rarely come out perfect, but short ones (an answer, a power, a fraction) usually do.

Write clearly separated symbols, and make exponents visibly smaller and higher, to get the best results.

### Text with the symbol engine

Without the text model, the text mode uses the same classifier, limited to digits, letters and `. , ! '` (`core/src/recog/text.c`). It then:

- splits the symbols into lines (a symbol that sits below the current line and starts back on the left begins a new one),
- puts a space where the gap between two symbols is wider than about half a letter,
- picks the case of letters that look the same in both cases (c, o, s, v, w, x, z, k, u) from their height against the small letters of the line, and p/P from whether it goes below the baseline,
- reads 0, 1 and 5 inside a word as o, l and s.

It works on **print** handwriting, with separate letters. Joined-up (cursive) writing does not work, because its letters share strokes. It has no accents and no word list (the line model has both).

Accuracy, measured on 300 short phrases built from held-out CROHME letters (`tools/recog/prepare_text_eval.py`, then `tools/recog/eval_text.c`): 88% of characters right, 43% of phrases exactly right. Most errors are letters that look alike (r/n, a/o, l/P).

## Retraining the symbol engine

The weights come from [CROHME](https://www.kaggle.com/datasets/rtatman/handwritten-mathematical-expressions), the competition dataset of handwritten maths: online ink with every symbol labelled. It is licensed CC BY-NC-SA 4.0, so the weights are for non-commercial use. The data is not in the repository. To retrain:

```sh
# 1. download and unpack the dataset (Kaggle) into $D
# 2. symbol samples (2 extra distorted copies of each training expression)
python3 tools/recog/prepare.py /tmp/train.bin train 2 $D/TrainINKML_2013 $D/MatricesTrain2014
python3 tools/recog/prepare.py /tmp/val.bin val 0 $D/TrainINKML_2013 $D/MatricesTrain2014
# 3. features, with the same C code as the device
cc -O2 -o /tmp/dump tools/recog/dump_features.c core/src/recog/features.c core/src/recog/gate.c -lm
/tmp/dump /tmp/train.bin /tmp/train 96 && /tmp/dump /tmp/val.bin /tmp/val 96   # 96 = junk class
# 4. train (numpy only, a few minutes) and write the weights
python3 tools/recog/train.py /tmp/train /tmp/val core/src/recog/model_data.h 14
# 5. measure whole expressions
python3 tools/recog/prepare_eval.py /tmp/eval.bin $D/TrainINKML_2013
cc -O2 -D_GNU_SOURCE -o /tmp/eval tools/recog/eval.c core/src/recog/*.c core/src/util/*.c -lm
/tmp/eval /tmp/eval.bin | python3 tools/recog/score.py 20
/tmp/eval /tmp/eval.bin oracle | python3 tools/recog/score.py 20   # layout only
```

`classes.py` lists the symbols. If you change it, or the features, retrain. `classify.c` checks at compile time that the feature size matches the model.

## Retraining the line models

Everything is in one notebook, [tools/seqrec/train.ipynb](../tools/seqrec/train.ipynb): the data and how it is cleaned, how lines are made, the training, the tests read by the C code of the device, and the log of every try. The cleaned letters are in the repository, so the text model can be trained again from a fresh clone, on an ordinary computer; the formula model needs the original sets (2.9 GB).

If you change the preprocessing, change `tools/seqrec/ink.py` and `seq_features` together: `make test` compares them through the `.golden` files.
