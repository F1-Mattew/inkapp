"""The network of a line model: training, the .seq file of the app, and measuring with the C code of the
device. Two convolutions, two bidirectional LSTM layers, CTC (docs/recognition.md)."""
import collections, difflib, math, os, random, struct, subprocess, sys, time
import numpy as np
import torch
import torch.nn as nn
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
WORK = os.path.join(ROOT, 'build', 'train')
sys.path.insert(0, HERE)
import data, ink


class Net(nn.Module):
    def __init__(self, vocab, hidden=160, layers=2, conv=(64, 128), chars=True):
        super().__init__()
        self.vocab, self.chars = list(vocab), chars  # chars: one token per character; else LaTeX tokens
        self.c1 = nn.Conv1d(ink.NFEAT, conv[0], 3, padding=1)
        self.c2 = nn.Conv1d(conv[0], conv[1], 3, stride=2, padding=1)
        self.rnn = nn.LSTM(conv[1], hidden, num_layers=layers, bidirectional=True, batch_first=True)
        self.out = nn.Linear(2 * hidden, len(self.vocab) + 1)  # token 0: the blank of CTC

    def forward(self, x):  # (lines, points, features) -> (lines, half the points, tokens), log-probabilities
        h = torch.relu(self.c1(x.transpose(1, 2)))
        h = torch.relu(self.c2(h)).transpose(1, 2)
        return self.out(self.rnn(h)[0]).log_softmax(-1)

    def ids(self, label):
        """Token numbers of a label, or None if the model cannot write it."""
        if not hasattr(self, 'index'):
            self.index = {t: i + 1 for i, t in enumerate(self.vocab)}
        y = [self.index.get(t) for t in (label if self.chars else data.tokenize(label))]
        return None if None in y or not y else y


def vocabulary(labels, chars=True, at_least=20):
    c = collections.Counter(t for l in labels for t in (l if chars else data.tokenize(l)))
    return sorted(t for t, n in c.items() if n >= at_least)


# ---- training ------------------------------------------------------------------------------------

def out_len(t):
    return (t - 1) // 2 + 1


def augment(x):
    """Another slant, rotation and size, and a little noise."""
    a, sh = np.radians(np.random.uniform(-8, 8)), np.random.uniform(-0.35, 0.35)
    sx, sy = np.exp(np.random.uniform(-0.25, 0.25)), np.exp(np.random.uniform(-0.15, 0.15))
    m = np.array([[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]]) @ np.array([[sx, sh], [0, sy]])
    x = x.astype(np.float32)
    x[:, :2] = x[:, :2] @ m.T.astype(np.float32)
    x[:, 3] *= m[1, 1]
    x[:, [0, 1, 3]] += np.random.normal(0, 0.01, (len(x), 3)).astype(np.float32)
    return x


def batches(net, samples, points):
    """Lines of about the same length together, at most so many points in a batch, in a random order."""
    use = []
    for x, label in samples:
        y = net.ids(label)
        # CTC needs a step per token, and one more between two equal ones
        if y and out_len(len(x)) >= len(y) + sum(a == b for a, b in zip(y, y[1:])) and len(x) <= 1500:
            use.append((x, y))
    use.sort(key=lambda s: len(s[0]) + random.random() * 8)
    out, cur = [], []
    for s in use:
        if cur and len(s[0]) * (len(cur) + 1) > points:
            out.append(cur); cur = []
        cur.append(s)
    out.append(cur)
    random.shuffle(out)
    return out


def train(net, rounds, get, lr, points=16000, save=os.path.join(WORK, 'last.pt')):
    """Show get(0), get(1)... to the network, each a list of (features, label). Returns the loss of each
    100 batches. The learning rate climbs during the first 5 %, then goes down to zero."""
    torch.set_flush_denormal(True)  # tiny LSTM gradients otherwise slow the processor down many times
    dev = 'cuda' if torch.cuda.is_available() else 'cpu'
    net.to(dev).train()
    opt, ctc = torch.optim.AdamW(net.parameters(), lr=lr, weight_decay=1e-4), nn.CTCLoss(zero_infinity=True)
    curve, last, t0 = [], [], time.time()
    os.makedirs(WORK, exist_ok=True)
    for r in range(rounds):
        todo = batches(net, get(r), points)
        for i, batch in enumerate(todo):
            done = (r + i / len(todo)) / rounds
            for g in opt.param_groups:
                g['lr'] = lr * min(done / 0.05 + 0.04, (1 + math.cos(math.pi * done)) / 2)
            xs = [augment(x) for x, _ in batch]
            X = np.zeros((len(xs), max(map(len, xs)), ink.NFEAT), np.float32)
            for k, x in enumerate(xs):
                X[k, :len(x)] = x
            lp = net(torch.from_numpy(X).to(dev)).transpose(0, 1)
            loss = ctc(lp, torch.tensor([t for _, y in batch for t in y]), torch.tensor([out_len(len(x)) for x in xs]),
                       torch.tensor([len(y) for _, y in batch]))
            opt.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step()
            last.append(loss.item())
            if len(last) == 100:
                curve.append(sum(last) / 100); last = []
                print(f'\rround {r + 1}/{rounds}, {100 * (i + 1) // len(todo)} %, loss {curve[-1]:.3f}, '
                      f'{(time.time() - t0) / 60:.0f} min', end='', flush=True)
        torch.save(net.cpu().state_dict(), save)
        net.to(dev)
    net.cpu().eval()
    return curve


# ---- the .seq file: int8 weights, read by core/src/recog/seq.c -----------------------------------
# little endian: "MBSQ", u32 version=1 nfeat hidden layers c1 c2 ntokens flags(1: characters); the tokens but
# the blank, u8 length + UTF-8; then each matrix as f32 scale[rows], i8 data[rows*cols] and f32 bias[rows]:
# conv1 (c1 x 3*nfeat), conv2 (c2 x 3*c1); for each layer, forward then backward: W_ih (4H x in, no bias),
# W_hh (4H x H; its bias is the sum of both); the output layer (ntokens x 2H).

def matrices(net):
    """(weight name, shape in the file, bias names) in the order of the file."""
    for c in (net.c1, net.c2):
        yield ('c1' if c is net.c1 else 'c2') + '.weight', (c.out_channels, 3 * c.in_channels), ['c1.bias' if c is net.c1 else 'c2.bias']
    H = net.rnn.hidden_size
    for l in range(net.rnn.num_layers):
        for d in ('', '_reverse'):
            yield f'rnn.weight_ih_l{l}{d}', (4 * H, 2 * H if l else net.rnn.input_size), []
            yield f'rnn.weight_hh_l{l}{d}', (4 * H, H), [f'rnn.bias_ih_l{l}{d}', f'rnn.bias_hh_l{l}{d}']
    yield 'out.weight', (net.out.out_features, 2 * H), ['out.bias']


def save_seq(net, path):
    """Write path, and path.golden: a test ink with its features and what the int8 model answers, which
    tests/test_main.c compares with the C code."""
    sd = {k: v.numpy().copy() for k, v in net.state_dict().items()}
    with open(path, 'wb') as f:
        f.write(b'MBSQ' + struct.pack('<8I', 1, ink.NFEAT, net.rnn.hidden_size, net.rnn.num_layers, net.c1.out_channels,
                                      net.c2.out_channels, len(net.vocab) + 1, net.chars))
        for t in net.vocab:
            f.write(bytes([len(t.encode())]) + t.encode())
        for name, shape, bias in matrices(net):
            conv = name[0] == 'c'
            w = (sd[name].transpose(0, 2, 1) if conv else sd[name]).reshape(shape)
            scale = np.abs(w.astype(np.float64)).max(1) / 127
            scale[scale == 0] = 1
            q = np.clip(np.round(w / scale[:, None]), -127, 127).astype(np.int8)
            scale = scale.astype('<f4')
            f.write(scale.tobytes() + q.tobytes())
            if bias:
                f.write(sum(sd[b] for b in bias).astype('<f4').tobytes())
            w = scale[:, None] * q.astype(np.float32)
            sd[name] = w.reshape(shape[0], 3, -1).transpose(0, 2, 1) if conv else w
    small = Net(net.vocab, net.rnn.hidden_size, net.rnn.num_layers, (net.c1.out_channels, net.c2.out_channels))
    small.load_state_dict({k: torch.from_numpy(v.copy()) for k, v in sd.items()})
    t = np.linspace(0, 2 * np.pi, 40)
    test = [np.stack([100 + 30 * np.cos(t), 100 + 40 * np.sin(t)], 1), [[150, 60], [160, 140]], [[170, 100], [200, 100], [230, 98]], [[250, 70]]]
    test = [np.asarray(s, np.float32) for s in test]
    x = ink.features(test)
    with torch.no_grad():
        y = small.eval()(torch.from_numpy(x)[None])[0].numpy()
    with open(path + '.golden', 'wb') as f:
        f.write(struct.pack('<i', len(test)) + b''.join(struct.pack('<i', len(s)) + s.astype('<f4').tobytes() for s in test))
        for a in (x, y):
            f.write(struct.pack('<ii', *a.shape) + a.astype('<f4').tobytes())


def load_seq(path):
    """The network of a .seq file, to go on training it."""
    d = open(path, 'rb').read()
    assert d[:4] == b'MBSQ', path
    version, nfeat, hidden, layers, c1, c2, n, chars = struct.unpack_from('<8I', d, 4)
    pos, vocab = 36, []
    for _ in range(n - 1):
        vocab.append(d[pos + 1:pos + 1 + d[pos]].decode()); pos += 1 + d[pos]
    net = Net(vocab, hidden, layers, (c1, c2), bool(chars & 1))
    sd = {}

    def take(kind, *shape):
        nonlocal pos
        a = np.frombuffer(d, kind, math.prod(shape), pos).reshape(shape); pos += a.nbytes
        return a
    for name, shape, bias in matrices(net):
        w = take('<f4', shape[0], 1) * take(np.int8, *shape).astype(np.float32)
        sd[name] = w.reshape(shape[0], 3, -1).transpose(0, 2, 1) if name[0] == 'c' else w
        if bias:
            sd[bias[0]] = take('<f4', shape[0]).copy()
            sd.update({b: np.zeros(shape[0], np.float32) for b in bias[1:]})
    assert pos == len(d), path
    net.load_state_dict({k: torch.from_numpy(np.ascontiguousarray(v)) for k, v in sd.items()})
    return net.eval()


# ---- measuring -----------------------------------------------------------------------------------

def read_lines(seq, samples, lexicons=()):
    """What the C code of the app reads: samples [(truth, strokes)] -> [(truth, read)]."""
    os.makedirs(WORK, exist_ok=True)
    tool, n = os.path.join(WORK, 'eval_seq'), min(os.cpu_count(), len(samples))
    src = os.path.join(ROOT, 'core', 'src')
    util = [os.path.join(src, 'util', f) for f in sorted(os.listdir(os.path.join(src, 'util'))) if f.endswith('.c')]
    subprocess.run(['cc', '-O2', '-std=c11', '-D_GNU_SOURCE', '-o', tool, os.path.join(HERE, 'eval_seq.c'),
                    os.path.join(src, 'recog', 'seq.c'), os.path.join(src, 'recog', 'ctc.c'), *util, '-lm'], check=True)
    jobs = []
    for k in range(n):
        path = f'{tool}.{k}'
        with open(path, 'wb') as f:
            for truth, st in samples[k::n]:
                f.write(struct.pack('<i', len(truth.encode())) + truth.encode() + struct.pack('<i', len(st)))
                f.write(b''.join(struct.pack('<i', len(s)) + np.asarray(s, '<f4').tobytes() for s in st))
        jobs.append(subprocess.Popen([tool, seq, path, *lexicons], stdout=subprocess.PIPE, encoding='utf-8'))
    out = [None] * len(samples)
    for k, j in enumerate(jobs):
        out[k::n] = [tuple(l.split('\t')) for l in j.communicate()[0].splitlines()]
        assert j.returncode == 0
    return out


def edits(a, b):
    d = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        p, d[0] = d[0], i
        for j, y in enumerate(b, 1):
            p, d[j] = d[j], min(d[j] + 1, d[j - 1] + 1, p + (x != y))
    return d[-1]


def score(read):
    """(lines exactly right, characters right), in %"""
    return (100 * sum(a == b for a, b in read) / len(read),
            100 - 100 * sum(edits(a, b) for a, b in read) / sum(len(a) for a, _ in read))


def confusions(read):
    """Counter of (written, read instead), the letters to work on next."""
    c = collections.Counter()
    for a, b in read:
        for op, i, j, k, l in difflib.SequenceMatcher(None, a, b, False).get_opcodes():
            if op != 'equal' and max(j - i, l - k) <= 3:
                c[a[i:j], b[k:l]] += 1
    return c
