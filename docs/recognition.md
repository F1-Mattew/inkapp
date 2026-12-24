# Handwriting recognition

Double-tap handwriting on the scratch paper with a finger, or circle it with the lasso: it is selected, with **Formula**, **Text**, **Delete** and **Done** above it. **Formula** replaces the strokes with the same formula, typeset. **Text** replaces them with plain text, one line of text per line of writing (see "Text" below). It is one undo step, so **Undo** brings the handwriting back. A converted formula moves, resizes and erases like any other ink.

<img src="screenshots/convert.png" width="40%" alt="The quadratic formula, handwritten then converted">

This picture was made with the symbol engine. The line model, used today when the models are installed, misreads this same sample: it drops the ± and stops the root after b². See [Accuracy](#accuracy).

## Why our own engine

The Kobo Advanced Notebook converts with MyScript (`libiink.so` and its language files). That engine is proprietary and licensed to Kobo, so we cannot ship or call it. Open engines such as [Seshat](https://github.com/falvaro/seshat) (C++, GPL) or the large "ink to LaTeX" research models need a desktop-class runtime. So the app has its own engines, in plain C, offline:

- **Line models** (`core/src/recog/seq.c`, `lines.c`), used when `core/models/` is installed. A small neural network reads a whole line of strokes at once, so there is no fragile "cut into symbols first" step. One model for formulas, one for French and English text.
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
| French and English phrases with accents (2,000), separate letters, exactly right | 17% | 88% |
| the same, characters right | 75% | 99% |
| the same phrases, letters mostly joined, exactly right | | 77% (10% before the model learnt joined letters) |
| the same, characters right | | 97% |
| the older 300-phrase text test, exactly right | 37% | 92% |

The phrases are built from held-out handwritten letters and words of the word lists, so real notes (names, symbols, hurried writing) will score lower. On a PC one formula takes about 50 ms; the Kobo's ARM CPU is slower, and the app logs the time of each conversion (`recognition: N strokes, N points, N ms`).

The joined letters are drawn by a script, not by people, so true cursive writing still reads worse than separate letters: leaving clear loops in e and l helps.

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

PyTorch (from PyPI) on a CPU is enough: about 3 hours for formulas and 1.5 hours for text on 4 cores. Data is not in the repository.

```sh
T=tools/seqrec; MW=/path/to/mathwriting-2024; D=/path/to/crohme
# formulas: MathWriting (storage.googleapis.com/mathwriting_data/mathwriting-2024.tgz)
for s in train synthetic valid test; do python3 $T/convert_mathwriting.py $MW $s /tmp/$s.npz; done
python3 $T/train_ctc.py --data /tmp/train.npz,/tmp/synthetic.npz --valid /tmp/valid.npz --out /tmp/math1 --epochs 3
python3 $T/convert_crohme.py /tmp/crohme.npz $D/TrainINKML_2013 $D/MatricesTrain2014
python3 $T/train_ctc.py --init /tmp/math1/model.pt --data /tmp/crohme.npz,/tmp/crohme.npz,/tmp/crohme.npz,/tmp/train.npz \
    --valid /tmp/valid.npz --out /tmp/math2 --epochs 0.25 --lr 3e-4
python3 $T/export_seq.py /tmp/math2 core/models/math.seq        # also writes core/models/math.seq.golden
# text: glyphs, then synthetic lines (LEX holds fr.txt and en.txt, one word per line)
python3 $T/glyphs.py /tmp/glyphs.pkl $D $MW
python3 $T/synth_text.py /tmp/glyphs.pkl $LEX /tmp/text_train.npz 300000 1 train
python3 $T/synth_text.py /tmp/glyphs.pkl $LEX /tmp/text_valid.npz 2000 8 train
python3 $T/train_ctc.py --chars --data /tmp/text_train.npz --valid /tmp/text_valid.npz --out /tmp/text1 --epochs 3
python3 $T/export_seq.py /tmp/text1 core/models/text.seq
# or go on from the model in the repository, with new lines (how joined letters were added)
python3 $T/import_seq.py core/models/text.seq /tmp/text0
python3 $T/train_ctc.py --chars --init /tmp/text0/model.pt --data /tmp/text_train.npz --valid /tmp/text_valid.npz \
    --out /tmp/text1 --epochs 1 --lr 1e-3
# word lists, after a change in the courses
python3 $T/lexicon.py apps/math/content/courses core/models
# measure with the C code of the device
cc -O2 -D_GNU_SOURCE -o /tmp/eval_seq $T/eval_seq.c core/src/recog/seq.c core/src/util/*.c -lm
python3 $T/mw_eval.py $MW /tmp/mw_test.bin 1000
/tmp/eval_seq math core/models/math.seq /tmp/mw_test.bin | python3 tools/recog/score.py 20
python3 $T/synth_text.py /tmp/glyphs.pkl $LEX /tmp/text_eval.npz 2000 9 eval /tmp/text_eval.bin 0   # 0.7: joined letters
/tmp/eval_seq text core/models/text.seq /tmp/text_eval.bin core/models/lexicon-fr.txt core/models/lexicon-en.txt
```

If you change the preprocessing, change `tools/seqrec/ink.py` and `seq_features` together: `make test` compares them through the `.golden` files.
