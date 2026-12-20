"""Train the line recogniser: conv front end + BiLSTM + CTC (PyTorch, CPU is fine).

usage: python3 train_ctc.py --data a.npz[,b.npz] --valid v.npz --out dir [--hidden 160]
The vocabulary is written to <out>/vocab.txt, checkpoints to <out>/model.pt.
"""
import argparse, math, os, random, sys, time
import numpy as np
import torch
import torch.nn as nn
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tokens


class Net(nn.Module):
    def __init__(self, nfeat, nout, hidden=160, layers=2, conv=128):
        super().__init__()
        self.c1 = nn.Conv1d(nfeat, 64, 3, padding=1)
        self.c2 = nn.Conv1d(64, conv, 3, stride=2, padding=1)
        self.rnn = nn.LSTM(conv, hidden, num_layers=layers, bidirectional=True, batch_first=True)
        self.out = nn.Linear(2 * hidden, nout)

    def forward(self, x):  # x (B,T,F) -> (B,T',V) log-probs
        h = torch.relu(self.c1(x.transpose(1, 2)))
        h = torch.relu(self.c2(h)).transpose(1, 2)
        return self.out(self.rnn(h)[0]).log_softmax(-1)


def out_len(t):
    return (t - 1) // 2 + 1


class Data:
    def __init__(self, paths, vocab=None, min_count=50, keep=None, chars=False):
        feats, lens, labels = [], [], []
        for p in paths:
            d = np.load(p, allow_pickle=True)
            feats.append(d['feats']); lens.append(d['lens']); labels.extend(d['labels'])
        self.feats = np.concatenate(feats)
        lens = np.concatenate(lens)
        self.off = np.concatenate([[0], np.cumsum(lens)])[:-1]
        self.lens = lens
        toks = [list(l) if chars else tokens.tokenize(l) for l in labels]
        if vocab is None:
            from collections import Counter
            c = Counter(t for ts in toks for t in ts)
            vocab = sorted(k for k, v in c.items() if v >= min_count)
        self.vocab = vocab
        idx = {t: i + 1 for i, t in enumerate(vocab)}  # 0 = blank
        self.items = []
        for i, ts in enumerate(toks):
            if not ts or any(t not in idx for t in ts):
                continue
            if keep and not keep(ts):
                continue
            y = [idx[t] for t in ts]
            rep = sum(1 for a, b in zip(y, y[1:]) if a == b)
            if out_len(lens[i]) < len(y) + rep or lens[i] > 1500:
                continue
            self.items.append((i, y))
        print(f'{len(self.items)} of {len(toks)} samples usable', flush=True)

    def x(self, i):
        return self.feats[self.off[i]:self.off[i] + self.lens[i]].astype(np.float32)

    def batches(self, max_points, shuffle=True):
        order = sorted(range(len(self.items)), key=lambda k: self.lens[self.items[k][0]] + random.random() * 8)
        out, cur, mx = [], [], 0
        for k in order:
            n = self.lens[self.items[k][0]]
            if cur and max(mx, n) * (len(cur) + 1) > max_points:
                out.append(cur); cur, mx = [], 0
            cur.append(k); mx = max(mx, n)
        if cur:
            out.append(cur)
        if shuffle:
            random.shuffle(out)
        return out


def augment(x):
    """Random slant/rotation/scale of the pen movements."""
    a = np.radians(np.random.uniform(-8, 8))
    sh = np.random.uniform(-0.35, 0.35)
    sx = np.exp(np.random.uniform(-0.25, 0.25))
    sy = np.exp(np.random.uniform(-0.15, 0.15))
    m = np.array([[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]]) @ np.array([[sx, sh], [0, sy]])
    x = x.copy()
    x[:, :2] = x[:, :2] @ m.T.astype(np.float32)
    x[:, 3] *= m[1, 1]
    x[:, [0, 1, 3]] += np.random.normal(0, 0.01, (len(x), 3)).astype(np.float32)
    return x


def collate(ds, ks, aug):
    xs = [ds.x(ds.items[k][0]) for k in ks]
    if aug:
        xs = [augment(x) for x in xs]
    T = max(len(x) for x in xs)
    X = np.zeros((len(xs), T, xs[0].shape[1]), np.float32)
    for j, x in enumerate(xs):
        X[j, :len(x)] = x
    ys = [ds.items[k][1] for k in ks]
    return (torch.from_numpy(X), torch.tensor([out_len(len(x)) for x in xs]),
            torch.tensor([t for y in ys for t in y]), torch.tensor([len(y) for y in ys]), ys)


def greedy(lp, n):
    best = lp.argmax(-1).tolist()[:n]
    out, prev = [], 0
    for b in best:
        if b != prev and b != 0:
            out.append(b)
        prev = b
    return out


def edit(a, b):
    d = list(range(len(b) + 1))
    for i in range(1, len(a) + 1):
        p, d[0] = d[0], i
        for j in range(1, len(b) + 1):
            p, d[j] = d[j], min(d[j] + 1, d[j - 1] + 1, p + (a[i - 1] != b[j - 1]))
    return d[len(b)]


def evaluate(net, ds, n=3000):
    net.eval()
    errs = tot = exact = cnt = 0
    ks = list(range(min(n, len(ds.items))))
    with torch.no_grad():
        for s in range(0, len(ks), 64):
            X, L, _, _, ys = collate(ds, ks[s:s + 64], False)
            lp = net(X)
            for j, y in enumerate(ys):
                h = greedy(lp[j], L[j])
                e = edit(h, y)
                errs += e; tot += len(y); exact += e == 0; cnt += 1
    net.train()
    return errs / tot, exact / cnt


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', required=True)
    ap.add_argument('--valid', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--hidden', type=int, default=160)
    ap.add_argument('--layers', type=int, default=2)
    ap.add_argument('--epochs', type=float, default=6)
    ap.add_argument('--lr', type=float, default=2e-3)
    ap.add_argument('--points', type=int, default=16000)
    ap.add_argument('--resume', action='store_true')
    ap.add_argument('--chars', action='store_true', help='text: one token per character')
    ap.add_argument('--threads', type=int, default=4)
    ap.add_argument('--init', help='start from this model.pt (fine-tuning; keeps its vocabulary)')
    a = ap.parse_args()
    torch.set_num_threads(a.threads)
    torch.set_flush_denormal(True)  # tiny LSTM gradients otherwise slow the CPU down many times
    os.makedirs(a.out, exist_ok=True)
    vocab = None
    if a.init:
        vocab = [l.rstrip('\n') for l in open(os.path.join(os.path.dirname(a.init), 'vocab.txt'), encoding='utf-8')]
        vocab = [v if v else ' ' for v in vocab]
    tr = Data(a.data.split(','), vocab=vocab, min_count=20 if a.chars else 50, chars=a.chars)
    va = Data([a.valid], vocab=tr.vocab, chars=a.chars)
    with open(os.path.join(a.out, 'vocab.txt'), 'w') as f:
        f.write('\n'.join(tr.vocab) + '\n')
    nfeat = tr.feats.shape[1]
    net = Net(nfeat, len(tr.vocab) + 1, a.hidden, a.layers)
    print('params', sum(p.numel() for p in net.parameters()), flush=True)
    if a.init:
        net.load_state_dict(torch.load(a.init)['net'])
    opt = torch.optim.AdamW(net.parameters(), lr=a.lr, weight_decay=1e-4)
    ctc = nn.CTCLoss(blank=0, zero_infinity=True)
    nb = len(tr.batches(a.points, False))
    total = int(nb * a.epochs)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, a.lr, total_steps=total, pct_start=0.05)
    step, ep = 0, 0
    ck = os.path.join(a.out, 'model.pt')
    if a.resume and os.path.exists(ck):
        st = torch.load(ck)
        net.load_state_dict(st['net']); opt.load_state_dict(st['opt']); sched.load_state_dict(st['sched'])
        step, ep = st['step'], st['epoch']
    t0 = time.time()
    while step < total:
        run = 0.0
        for bi, ks in enumerate(tr.batches(a.points)):
            if step >= total:
                break
            X, L, Y, YL, _ = collate(tr, ks, True)
            lp = net(X).transpose(0, 1)
            loss = ctc(lp, Y, L, YL)
            opt.zero_grad(); loss.backward()
            nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step(); sched.step(); step += 1
            run += loss.item()
            if step % 200 == 0:
                print(f'step {step}/{total} ep {ep} loss {run / 200:.3f} {time.time() - t0:.0f}s', flush=True)
                run = 0.0
            if step % 2000 == 0:
                cer, ex = evaluate(net, va, 1000)
                print(f'  valid CER {cer:.4f} exact {ex:.3f}', flush=True)
                torch.save({'net': net.state_dict(), 'opt': opt.state_dict(), 'sched': sched.state_dict(),
                            'step': step, 'epoch': ep, 'hidden': a.hidden, 'layers': a.layers, 'nfeat': nfeat,
                            'chars': a.chars}, ck)
        ep += 1
    cer, ex = evaluate(net, va, len(va.items))
    print(f'final valid CER {cer:.4f} exact {ex:.3f}', flush=True)
    torch.save({'net': net.state_dict(), 'step': step, 'epoch': ep, 'hidden': a.hidden,
                'layers': a.layers, 'nfeat': nfeat, 'chars': a.chars}, ck)


if __name__ == '__main__':
    main()
