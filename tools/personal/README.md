# tools/personal: teach the readers one person's hand

The models of the app learnt from other people. A few dozen annotated lines of the owner are enough to make them read that hand better: their symbols are put together again into thousands of new formulas and sentences, mixed with other people's writing so that nothing is forgotten.

| File | What it does |
|---|---|
| `pages.py` | Draws the pages with a number on each stroke, and checks the annotations (format at the top of the file) |
| `synth.py` | Makes formulas and sentences from the owner's own symbols, laid out as on their pages |
| `train.py` | Trains `math.seq` and the two readers of text, and reads every page with a model that never saw it |
| `reader.c` | The drawing, stroke order and vote of the app, for `train.py` |

**The pages, the annotations and the trained models belong to the person who wrote them.** Keep them in the private repository of [Sync](../../docs/sync.md), never here.

## A round of training

```sh
pip install torch transformers pyyaml pyarrow pillow numpy
P=path/to/private-repository; INK=$P/mathlab/ink; A=$P/training/annotations.txt

# 1. annotate the new pages
python3 tools/personal/pages.py sheets $INK build/sheets     # look at them, add lines to $A
python3 tools/personal/pages.py check $INK $A                # what is still in no line

# 2. measure: each page is read by a model trained without it
python3 tools/personal/train.py general MATHWRITING CROHME   # once
python3 tools/personal/train.py math cross $INK $A
python3 tools/personal/train.py ppocr cross $INK $A
python3 tools/personal/train.py pylaia cross $INK $A
python3 tools/personal/train.py text score $INK $A

# 3. keep what wins, trained on every page
python3 tools/personal/train.py math final $INK $A math.seq
python3 tools/personal/train.py ppocr final $INK $A ppocr.pt
```

`train.py` says at its top which files it needs and where to get them. Turn the results into ExecuTorch programs with [`convert_seq.py` and `convert_line.py`](../executorch/README.md).

Look at both figures of step 2: the owner's lines must go up, and *Other people* must not go down much. With so few lines, one or two more or less mean nothing.

## On the Kobo

Put the models in `training/models/` of the private repository, with the names they have in `models/`: `math.seq` and `math.pte`, `line.pte`, `line-fr.pte`. The next **Send** of [Sync](../../docs/sync.md#your-handwriting-models) brings them into `.adds/mathlab/models/mine/`. The app prefers them, an update leaves them alone, and deleting `mine/` goes back to the general models. The log says `math.seq is your own`.
