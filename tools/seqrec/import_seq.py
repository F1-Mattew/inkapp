"""Read a .seq model back into a PyTorch checkpoint, to go on training it
(train_ctc.py --init): the float weights are not in the repository.

usage: python3 import_seq.py MODEL.seq DIR      writes DIR/model.pt and DIR/vocab.txt
The layout is the one of export_seq.py."""
import os, struct, sys
import numpy as np
import torch
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from train_ctc import Net


def main():
    path, out = sys.argv[1:3]
    d = open(path, 'rb').read()
    assert d[:4] == b'MBSQ'
    version, nfeat, H, L, c1, c2, nv, flags = struct.unpack_from('<8I', d, 4)
    assert version == 1
    pos = 36
    vocab = []
    for _ in range(nv - 1):
        n = d[pos]
        vocab.append(d[pos + 1:pos + 1 + n].decode('utf-8'))
        pos += 1 + n

    def mat(rows, cols, bias):
        nonlocal pos
        s = np.frombuffer(d, '<f4', rows, pos); pos += 4 * rows
        q = np.frombuffer(d, np.int8, rows * cols, pos).reshape(rows, cols); pos += rows * cols
        w, b = s[:, None] * q.astype(np.float32), None
        if bias:
            b = np.frombuffer(d, '<f4', rows, pos).copy(); pos += 4 * rows
        return w, b

    sd = {}
    for name, rows, inp in (('c1', c1, nfeat), ('c2', c2, c1)):
        w, b = mat(rows, inp * 3, True)
        sd[name + '.weight'], sd[name + '.bias'] = w.reshape(rows, 3, inp).transpose(0, 2, 1).copy(), b
    for l in range(L):
        for sfx in ('', '_reverse'):
            sd[f'rnn.weight_ih_l{l}{sfx}'], _ = mat(4 * H, c2 if l == 0 else 2 * H, False)
            sd[f'rnn.weight_hh_l{l}{sfx}'], b = mat(4 * H, H, True)
            sd[f'rnn.bias_ih_l{l}{sfx}'], sd[f'rnn.bias_hh_l{l}{sfx}'] = b, np.zeros_like(b)
    sd['out.weight'], sd['out.bias'] = mat(nv, 2 * H, True)
    assert pos == len(d)
    net = Net(nfeat, nv, H, L)
    net.load_state_dict({k: torch.from_numpy(np.ascontiguousarray(v)) for k, v in sd.items()})
    os.makedirs(out, exist_ok=True)
    torch.save({'net': net.state_dict(), 'step': 0, 'epoch': 0, 'hidden': H, 'layers': L, 'nfeat': nfeat,
                'chars': bool(flags & 1)}, os.path.join(out, 'model.pt'))
    with open(os.path.join(out, 'vocab.txt'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(vocab) + '\n')
    print(path, nv, 'tokens, hidden', H)


if __name__ == '__main__':
    main()
