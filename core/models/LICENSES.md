# Recognition models and word lists

These files are loaded at run time by `core/src/recog/lines.c` (install them in
`models/` beside `mathlab-bin`). Without them the app falls back to the
older symbol engine compiled into the binary.

| File | What | Made from | Licence |
|---|---|---|---|
| `math.seq` | Formula line model (int8, ~1 MB) | [MathWriting](https://github.com/google-research/google-research/tree/master/mathwriting) (Google, 2024): 230k handwritten + 396k synthetic expressions | CC BY-NC-SA 4.0 (data licence; non-commercial use) |
| `text.seq` | Text line model, French + English | Handwritten characters from CROHME (2011-2014) and MathWriting `symbols/`, stitched into lines by `tools/seqrec/lines.py`, accents and joins between letters drawn by the script | CC BY-NC-SA 4.0 |
| `lexicon-fr.txt`, `lexicon-en.txt` | 30,000 most frequent words, with counts | [FrequencyWords](https://github.com/hermitdave/FrequencyWords) (OpenSubtitles 2018), filtered to plain words; changed by `tools/seqrec/lexicon.py`: words of the courses added, vulgar words left out | CC BY-SA 4.0 |

The readers of text that a build with ExecuTorch adds are not in the
repository: `tools/executorch/convert_line.py` makes them from networks other
people trained and gave away.

| File | What | Made from | Licence |
|---|---|---|---|
| `line.pte` | Reader of any Latin line | [PP-OCRv6 small](https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_safetensors) (PaddlePaddle), its output cut down to our letters | Apache 2.0 |
| `line-fr.pte` | Reader of French handwriting | [PyLaia RIMES](https://huggingface.co/Teklia/pylaia-rimes) (Teklia) | MIT |
| `line-en.pte` | Reader of English handwriting | [PyLaia IAM](https://huggingface.co/Teklia/pylaia-iam) (Teklia) | MIT |

`*.seq.golden` files hold a test ink with the features and outputs the
model must give; `tests/test_main.c` checks the C code against them.

`tools/seqrec/letters.npz` and `tests.npz` hold the cleaned characters of CROHME and
MathWriting that `text.seq` learns from: CC BY-NC-SA 4.0 too.

How to rebuild everything: `tools/seqrec/train.ipynb` (line models) and
`docs/recognition.md` (symbol engine).
