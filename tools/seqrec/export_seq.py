"""Write a trained line model (train_ctc.py) as an int8 .seq file for core/src/recog/seq.c.

usage: python3 export_seq.py DIR OUT.seq
DIR holds model.pt and vocab.txt. Also writes OUT.seq.golden: the features
of a test ink and the log-probabilities the quantised model gives, that
tests/test_main.c compares with the C code.

File layout (little endian):
  "MBSQ" u32 version=1 nfeat hidden layers c1 c2 nvocab flags(1=characters)
  nvocab-1 tokens: u8 length + UTF-8 bytes (token 0 is the CTC blank)
  then each weight matrix as f32 scale[rows] + i8 data[rows*cols], followed
  by f32 bias[rows]: conv1 (c1 x nfeat*3), conv2 (c2 x c1*3), for each layer
  forward then backward LSTM: W_ih (4H x in), W_hh (4H x H, bias = b_ih + b_hh
  written after W_hh), then the output layer (nvocab x 2H).
"""
import os, struct, sys
import numpy as np
import torch
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ink
from train_ctc import Net


def quant(w):
    w = w.reshape(w.shape[0], -1).astype(np.float64)
    s = np.abs(w).max(1) / 127.0
    s[s == 0] = 1.0
    q = np.clip(np.round(w / s[:, None]), -127, 127).astype(np.int8)
    return s.astype(np.float32), q


def put(f, w, b):
    s, q = quant(w)
    f.write(s.astype('<f4').tobytes()); f.write(q.tobytes())
    if b is not None:
        f.write(np.asarray(b, '<f4').tobytes())
    return (s[:, None] * q.astype(np.float32)).reshape(w.shape)


def main():
    d, out = sys.argv[1:3]
    st = torch.load(os.path.join(d, 'model.pt'))
    vocab = [l.rstrip('\n') for l in open(os.path.join(d, 'vocab.txt'), encoding='utf-8')]
    vocab = [v if v else ' ' for v in vocab][:len(vocab)]
    nv = len(vocab) + 1
    net = Net(st['nfeat'], nv, st['hidden'], st['layers'])
    net.load_state_dict(st['net'])
    sd = {k: v.numpy() for k, v in net.state_dict().items()}
    H, L = st['hidden'], st['layers']
    c1, c2 = sd['c1.weight'].shape[0], sd['c2.weight'].shape[0]
    deq = {}
    with open(out, 'wb') as f:
        f.write(b'MBSQ' + struct.pack('<8I', 1, st['nfeat'], H, L, c1, c2, nv, 1 if st.get('chars') else 0))
        for v in vocab:
            b = v.encode('utf-8')
            f.write(struct.pack('<B', len(b)) + b)
        # conv weights (out, in, k) -> rows=out, cols laid out as [k][in]
        for name in ('c1', 'c2'):
            w = sd[name + '.weight'].transpose(0, 2, 1).copy()
            deq[name] = put(f, w, sd[name + '.bias']).transpose(0, 2, 1)
        for l in range(L):
            for sfx in ('', '_reverse'):
                k = f'rnn.weight_ih_l{l}{sfx}'
                deq[k] = put(f, sd[k], None)
                k2 = f'rnn.weight_hh_l{l}{sfx}'
                deq[k2] = put(f, sd[k2], sd[f'rnn.bias_ih_l{l}{sfx}'] + sd[f'rnn.bias_hh_l{l}{sfx}'])
        deq['out'] = put(f, sd['out.weight'], sd['out.bias'])
    # golden: quantised weights in the float model, on a fixed ink
    qsd = dict(net.state_dict())
    for name in ('c1', 'c2'):
        qsd[name + '.weight'] = torch.from_numpy(deq[name].astype(np.float32))
    for k, v in deq.items():
        if k.startswith('rnn.'):
            qsd[k] = torch.from_numpy(v.astype(np.float32))
    qsd['out.weight'] = torch.from_numpy(deq['out'].astype(np.float32))
    net.load_state_dict(qsd)
    net.eval()
    t = np.linspace(0, 2 * np.pi, 40)
    strokes = [np.stack([100 + 30 * np.cos(t), 100 + 40 * np.sin(t)], 1),
               np.array([[150, 60], [160, 140]]), np.array([[170, 100], [200, 100], [230, 98]]),
               np.array([[250.0, 70.0]])]
    strokes = [np.asarray(s, np.float32).astype(np.float64) for s in strokes]
    feat = ink.features(strokes)
    with torch.no_grad():
        lp = net(torch.from_numpy(feat)[None])[0].numpy()
    with open(out + '.golden', 'wb') as f:
        f.write(struct.pack('<i', len(strokes)))
        for s in strokes:
            f.write(struct.pack('<i', len(s)) + np.asarray(s, '<f4').tobytes())
        f.write(struct.pack('<ii', *feat.shape) + feat.astype('<f4').tobytes())
        f.write(struct.pack('<ii', *lp.shape) + lp.astype('<f4').tobytes())
    print(out, os.path.getsize(out), 'bytes, vocab', nv)


if __name__ == '__main__':
    main()
