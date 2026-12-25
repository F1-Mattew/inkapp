# Ready-made vision models for handwriting

Can a small image-to-text model that somebody else trained read our notes
better than the 1.1 MB networks of [recognition.md](recognition.md)? This page
holds the comparison made on 24 December 2026, before any export to the Kobo.

In short: **yes for text, no for short formulas, and none of these large models
is usable on the Kobo.** GLM-OCR reads 33 of 48 real English lines without a
mistake but does not fit; our text model reads 3. Two much smaller networks that
only read lines, voting with our word lists, read 20. **Reading has to happen on
the Kobo, so the app takes those two.**

## Pictures

`tools/ocr/crops.py` cuts the pages of the apps' `.ink` files into blocks, draws
each one black on white at its size on the Kobo, and lists them in `truth.tsv`,
to be filled in by hand:

    python3 tools/ocr/crops.py tools/ocr/samples NOTE.ink...

`tools/ocr/samples/` is ignored by git: it is somebody's handwriting.

The comparison used two sets:

| Set | Pictures | Where from |
|---|---|---|
| Mixed | 12 French, 10 English, 9 formulas, 5 text with a formula | 3 pictures are real Kobo ink. The rest: scans of paper (CREMMA Wikipedia) for French, other tablets' pen strokes drawn like Kobo ink for the others (BRUSH, IAM-OnDB, MathWriting) |
| English | 48 lines, one per writer | BRUSH, IAM-OnDB and IAMonDo, drawn like Kobo ink |

**Three real Kobo pictures are not enough to decide.** Ten pictures per kind can
move by 10 points or more: GLM-OCR and PaddleOCR-VL are close, and only real
notes can separate them. The gap with our own text model is far larger than
that. French is only measured on scans of paper and two Kobo pictures.

## Results

Pictures without any mistake, then characters right. Accents, capitals and
punctuation count. No training, no correction with a word list. Models trained
for reading got their own prompts, the others the strict one of `trial.py`
(SmolVLM2 an earlier wording of it, without the kind of picture).

| Model (parameters, licence) | French | English | Formulas | Text + formula |
|---|---|---|---|---|
| **GLM-OCR** (1.1 B, MIT) | **3/12, 94%** | **7/10, 96%** | 5/9, 93% | **0/5, 82%** |
| PaddleOCR-VL 1.6 (0.96 B, Apache 2.0) | 1/12, 87% | 6/10, 94% | **7/9, 99%** | 0/5, 71% |
| Qwen3.5 0.8B (Apache 2.0) | 2/12, 92% | 5/10, 95% | 1/9, 74% | 0/5, 47% |
| Granite-Docling v2 500M (Apache 2.0) | 2/12, 89% | 4/10, 95% | 5/9, 89% | 0/5, 55% |
| Surya OCR 2.5 (0.7 B, OpenRAIL) | 0/12, 87% | 5/10, 95% | 0/9, 79% | 1/5, 76% |
| LFM2.5-VL 450M (LFM licence) | 0/12, 72% | 2/10, 82% | 5/9, 84% | 0/5, 58% |
| SmolVLM2 500M (Apache 2.0) | 0/12, 63% | 2/10, 77% | 4/9, 76% | 0/5, 58% |
| Ours, from the strokes (1.1 MB each) | - | 0/10, 81% | 6/9, 97% | - |

On the 48 English lines:

| Model | Lines without a mistake | Characters right |
|---|---|---|
| GLM-OCR | 33 (69%) | 93% |
| GLM-OCR, weights rounded to 4 and 8 bits | 32 (67%) | 93% |
| PaddleOCR-VL 1.6 | 27 (56%) | 94% |
| Qwen3.5 0.8B | 22 (46%) | 92% |
| **PP-OCRv6 small + PyLaia IAM, with our word lists** | **20 (42%)** | **93%** |
| LFM2.5-VL 450M | 16 (33%) | 86% |
| PP-OCRv6 small alone, with our word lists | 11 (23%) | 90% |
| Ours, from the strokes | 3 (6%) | 74% |

The two rows with PP-OCRv6 and ours are helped by the word lists of the app; the
large models are not. Six of the 48 lines were also in the set that tuned the pair.
On 240 other lines it reads 41% without a mistake, so this changes little. PP-OCRv6 small has 5.2 M weights and PyLaia 5.3 M, against 450 to
1,100 M for the others.

Our formula model learned from MathWriting, the set the formulas come from, so
this test flatters it. It still costs a thousandth of the others.

### What goes wrong

- **Letters that look alike.** On the Kobo pictures nearly every model reads
  "pente" as "punte": nothing but knowing French words fixes that. Our word
  lists do.
- **Text with a formula** never comes out exactly right with GLM-OCR: one symbol
  is off (± for +, ≤ for ⊆) or a word is.
- **Repeated letters** ("LLL MMM NNN") sometimes give an empty answer.
- **Inventions** are rare but real: one line out of 48 came back in Georgian.
  Anything that uses such a model must check the alphabet of the answer.
- Crossings-out were not tested.

## Rounding the weights

`trial.py read ... 4bit` rounds the weights as ExecuTorch's `8da4w` recipe does:
4 bits in groups of 32 for the language part. The vision part stays at 8 bits,
since it sees the accents and exponents. GLM-OCR keeps its accuracy: French 95%
of characters (94% before), English 91% (96%), formulas 92% (93%), mixed 84%
(82%), and 32 of the 48 lines instead of 33. The sums were still done in fp32, so
the 8-bit activations of the real recipe remain to be checked.

## What it would cost

Multiplications per picture come from the size of the pictures and of the
models. Seconds on the Kobo are **estimates, not measurements**: our own network
reaches 1 to 2 billion multiplications a second there, in fp32 on one core, and
int8 on both cores is assumed to be 3.5 times faster. The Kobo has about 680 MB
free.

| Model | Work per picture | On the Kobo | Memory for the weights, 4-bit text and 8-bit vision |
|---|---|---|---|
| GLM-OCR | 485 billion | 70 to 140 s | 810 MB: does not fit |
| Qwen3.5 0.8B | 194 billion | 30 to 55 s | 520 MB: tight |
| LFM2.5-VL 450M | 130 billion | 20 to 40 s | 320 MB |
| PP-OCRv6 small + PyLaia | 3 to 4 billion | about 2 s | 34 MB, not rounded |
| Ours | under 1 billion | 0.2 s (measured) | 1 MB |

Half a minute per line is too slow to use, whatever the model reads. A computer
beside the Kobo could run GLM-OCR, but the notes must be readable without one. So
the pair of small readers is the choice: as good as Qwen3.5 0.8B on these lines,
about fifteen times faster by these estimates.

Formulas stay with our own model.

## Running it again

    pip install torch torchvision transformers pillow
    hf download zai-org/GLM-OCR --local-dir models/glm
    python3 tools/ocr/trial.py read tools/ocr/samples models/glm
    python3 tools/ocr/trial.py score tools/ocr/samples

`trial.py` asks for text or for a formula, as the two buttons of the app do. On
two cores of a cloud machine GLM-OCR takes 5 to 8 s per picture in fp32, with
about 6 GB of memory.
