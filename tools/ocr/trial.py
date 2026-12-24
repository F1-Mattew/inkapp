"""How well a ready-made vision model reads our handwriting, before any export.

usage: python3 trial.py read SAMPLES MODEL_DIR [threads] [4bit]
       python3 trial.py score SAMPLES

`read` runs a Hugging Face image-to-text model on every picture of
SAMPLES/truth.tsv (see crops.py) and writes SAMPLES/read-<model>.tsv: file,
seconds, prompt tokens, answer tokens, answer. `score` compares all of them with
the truth: pictures without a mistake, characters right (accents and capitals
count; formulas are compared after tidying their LaTeX).

With `4bit` the weights are rounded like ExecuTorch's 8da4w recipe would: 4 bits
in groups of 32 for the language part, 8 bits per row for the vision part. The
sums stay in fp32, so this shows what the rounding costs, not the speed."""
import collections, csv, glob, os, re, sys, time

SYSTEM = ('You transcribe handwriting. Copy exactly what is written in the image, keeping accents, capitals and punctuation. '
          'Do not translate, correct, explain or add anything. If a word cannot be read, write [?]. '
          'Answer with the transcription only.')
# The app knows what it asks for: the Text and Formula buttons, and the language.
ASK = {
    'fr': 'Transcribe this handwritten French text as plain text, without LaTeX.',
    'en': 'Transcribe this handwritten English text as plain text, without LaTeX.',
    'math': 'Write this handwritten formula in LaTeX between $ signs.',
    'mix': 'Transcribe this handwriting: text as plain text, formulas in LaTeX between $ signs.',
}
# Models trained for one job only know their own prompts: (text, formula).
PROMPTS = {
    'paddleocr_vl': ('OCR:', 'Formula Recognition:'),
    'glm_ocr': ('Text Recognition:', 'Formula Recognition:'),
    'granite_docling': ('<doclang> [<ocr>]', '<doclang> [<formula>]'),
}
MAX_ANSWER = 110  # tokens
KINDS = 'fr', 'en', 'math', 'mix'


def table(path):
    with open(path, encoding='utf-8', newline='') as f:
        return list(csv.reader(f, delimiter='\t', quoting=csv.QUOTE_NONE))


def truths(samples):
    return [r for r in table(os.path.join(samples, 'truth.tsv')) if r[1] in KINDS]


def round_weights(model):
    import torch

    for name, layer in model.named_modules():
        if not isinstance(layer, torch.nn.Linear):
            continue
        w = layer.weight.data
        vision = 'visi' in name or 'visual' in name
        groups = w if vision or w.shape[1] % 32 else w.reshape(-1, 32)
        top = 127 if vision else 7
        step = (groups.abs().amax(1, keepdim=True) / top).clamp(min=1e-9)
        layer.weight = torch.nn.Parameter(((groups / step).round() * step).reshape(w.shape), requires_grad=False)


def read(samples, folder, threads=4, bits=None):
    import torch
    from PIL import Image
    from transformers import AutoModelForImageTextToText, AutoProcessor

    torch.set_num_threads(int(threads))
    model = AutoModelForImageTextToText.from_pretrained(folder, dtype=torch.float32, local_files_only=True).eval()
    processor = AutoProcessor.from_pretrained(folder, local_files_only=True)
    if bits:
        round_weights(model)
    prompts = PROMPTS.get(model.config.model_type)
    name = os.path.basename(os.path.normpath(folder)) + ('-4bit' if bits else '')
    out = os.path.join(samples, f'read-{name}.tsv')
    with open(out, 'w', encoding='utf-8') as f:
        for file, kind, _ in truths(samples):
            image = Image.open(os.path.join(samples, file)).convert('RGB')
            ask = prompts[kind == 'math'] if prompts else ASK[kind]
            talk = [{'role': 'user', 'content': [{'type': 'image', 'image': image}, {'type': 'text', 'text': ask}]}]
            if not prompts:
                talk.insert(0, {'role': 'system', 'content': [{'type': 'text', 'text': SYSTEM}]})
            start = time.time()
            x = processor.apply_chat_template(talk, add_generation_prompt=True, tokenize=True, return_dict=True,
                                              return_tensors='pt', enable_thinking=False)
            with torch.inference_mode():
                y = model.generate(**x, max_new_tokens=MAX_ANSWER, do_sample=False)[0, x['input_ids'].shape[1]:]
            text = processor.decode(y, skip_special_tokens=True).strip().replace('\n', '\\n').replace('\t', ' ')
            f.write(f'{file}\t{time.time() - start:.1f}\t{x["input_ids"].shape[1]}\t{len(y)}\t{text}\n')
            f.flush()
            print(file, text, flush=True)


# What the models put around their answer.
WRAP = re.compile(r'<\|[^|]*\|>|</?(?:doclang|text|formula|math|p)\b[^>]*>|<!\[CDATA\[|\]\]>')


def tidy_text(t):
    t = WRAP.sub('', t).replace('\\n', ' ').replace('$', '').replace('’', "'")
    t = re.sub(r'\\(?:text|mathrm|textrm)\s*\{([^{}]*)\}', r'\1', t).replace('\\ ', ' ')
    return re.sub(r" ([.,;:!?)'])", r'\1', re.sub(r'\s+', ' ', t)).strip()


SAME = [(r'\\n(?![a-z])', ''), (r'\\(?:text|mathrm|mathbf|mathit|operatorname|boldsymbol)\s*\{([^{}]*)\}', r'\1'),
        (r'\\(?:left|right|big|Big|displaystyle|quad|[,;! ])(?![a-z])', ''), (r'\\[dt]frac', r'\\frac'),
        (r'\\(?:lvert|rvert|vert|mid)\b', '|'), (r'\\bar\b', r'\\overline'), (r'\\varepsilon', r'\\epsilon'),
        (r'\\triangle', r'\\Delta'), (r'\\ast\b', '*'), (r'\\[\[\]()]|[\s$]', ''), (r'\{([A-Za-z0-9*])\}', r'\1')]


def tidy_formula(t):
    t = WRAP.sub('', t)
    for a, b in SAME:
        t = re.sub(a, b, t)
    return t


def edits(a, b):
    row = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        last, row[0] = row[0], i
        for j, y in enumerate(b, 1):
            last, row[j] = row[j], min(row[j] + 1, row[j - 1] + 1, last + (x != y))
    return row[-1]


def score(samples):
    truth = {r[0]: r[1:] for r in truths(samples)}
    print(f'{"model":14}' + ''.join(f'{k:>14}' for k in KINDS) + '   seconds')
    for path in sorted(glob.glob(os.path.join(samples, 'read-*.tsv'))):
        sums, seconds = collections.defaultdict(lambda: [0, 0, 0, 0]), []
        for file, s, _, _, answer in table(path):
            if file not in truth:
                continue
            kind, text = truth[file]
            tidy = tidy_formula if '$' in text else tidy_text
            a, b = tidy(text), tidy(answer)
            wrong = min(edits(a, b), len(a))
            sums[kind] = [u + v for u, v in zip(sums[kind], (1, a == b, len(a) - wrong, len(a)))]
            seconds.append(float(s))
        cells = (f'{sums[k][1]}/{sums[k][0]} {100 * sums[k][2] / sums[k][3]:3.0f}%' if k in sums else '-' for k in KINDS)
        print(f'{os.path.basename(path)[5:-4]:14}' + ''.join(f'{c:>14}' for c in cells) + f'{sorted(seconds)[len(seconds) // 2]:10.1f}')


if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] not in ('read', 'score'):
        sys.exit(__doc__)
    {'read': read, 'score': score}[sys.argv[1]](*sys.argv[2:])
