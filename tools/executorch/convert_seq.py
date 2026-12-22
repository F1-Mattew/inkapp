# convert_seq.py - turn a .seq line model (core/models/*.seq, read by core/src/recog/seq.c)
# into an ExecuTorch program (.pte) for the XNNPACK backend, and prove it computes the same.
#
#   python convert_seq.py core/models/math.seq math.pte [buckets...]   (default 64 128 256 512)
#
# The .pte has one method per length bucket, "forward_<T>", weights shared. Inputs:
#   x    (1, T, 4) float   the features, zero-padded after the n real points
#   mask (1, 1, T) float   1 for the n real points, 0 after: zeroes the padded steps after
#                          the first convolution, so both convolutions see what seq.c sees
#   rev  (T2,)     int64   T2 = (T-1)//2+1; rev[s] = t2-1-s for s < t2 = (n-1)//2+1, else s:
#                          the backward LSTM reads the real steps from the real end
# Output: (1, T2, V) log-probabilities; rows 0..t2-1 are the result, the rest is padding.
# With these, padding changes nothing: the real rows equal seq.c's up to float rounding.
#
# Checks done here (the script stops if one fails):
#   1. weights: PyTorch (nn.LSTM) on the golden features gives the golden log-probabilities
#      (the reference that seq.c is tested against, tests/test_main.c: < 2e-3)
#   2. the exported form (unrolled, masked) equals nn.LSTM on the real rows, padded or not
#   3. the ExecuTorch runtime on the .pte equals the golden log-probabilities, same greedy tokens
import struct, sys
import numpy as np
import torch, torch.nn as nn
import torch.nn.functional as F


def read_seq(path):
    b = open(path, "rb").read()
    assert b[:4] == b"MBSQ", "not a .seq model"
    ver, nfeat, H, L, c1, c2, V, flags = struct.unpack("<8I", b[4:36])
    assert ver == 1
    p, tok = 36, [""]
    for _ in range(1, V):
        n = b[p]; tok.append(b[p + 1:p + 1 + n].decode()); p += 1 + n

    def mat(rows, cols, bias):
        nonlocal p
        scale = np.frombuffer(b, "<f4", rows, p); p += 4 * rows
        q = np.frombuffer(b, "i1", rows * cols, p).reshape(rows, cols); p += rows * cols
        w = q.astype(np.float32) * scale[:, None]
        bv = None
        if bias:
            bv = np.frombuffer(b, "<f4", rows, p).copy(); p += 4 * rows
        return w, bv

    m = dict(nfeat=nfeat, H=H, L=L, c1=c1, c2=c2, V=V, flags=flags, tok=tok)
    m["conv1"] = mat(c1, nfeat * 3, True)
    m["conv2"] = mat(c2, c1 * 3, True)
    m["lstm"] = []
    for l in range(L):
        inp = 2 * H if l else c2
        for d in range(2):
            wih, _ = mat(4 * H, inp, False)
            whh, bhh = mat(4 * H, H, True)
            m["lstm"].append((wih, whh, bhh))
    m["out"] = mat(V, 2 * H, True)
    assert p == len(b), "trailing bytes: unknown layout"
    return m


class Seq(nn.Module):
    """Reference network, same layers and math as seq.c."""
    def __init__(s, m):
        super().__init__()
        H = m["H"]
        s.c1 = nn.Conv1d(m["nfeat"], m["c1"], 3, padding=1)
        s.c2 = nn.Conv1d(m["c1"], m["c2"], 3, stride=2, padding=1)
        s.lstm = nn.LSTM(m["c2"], H, m["L"], batch_first=True, bidirectional=True)
        s.out = nn.Linear(2 * H, m["V"])
        with torch.no_grad():
            for conv, (w, bv), cin in ((s.c1, m["conv1"], m["nfeat"]), (s.c2, m["conv2"], m["c1"])):
                # seq.c's window is [k][in]: W[o][k*in + i] = torch weight[o, i, k]
                conv.weight.copy_(torch.from_numpy(w.reshape(-1, 3, cin).transpose(0, 2, 1).copy()))
                conv.bias.copy_(torch.from_numpy(bv))
            for l in range(m["L"]):
                for d, sfx in enumerate(("", "_reverse")):
                    wih, whh, bhh = m["lstm"][2 * l + d]
                    getattr(s.lstm, f"weight_ih_l{l}{sfx}").copy_(torch.from_numpy(wih))
                    getattr(s.lstm, f"weight_hh_l{l}{sfx}").copy_(torch.from_numpy(whh))
                    getattr(s.lstm, f"bias_ih_l{l}{sfx}").zero_()
                    getattr(s.lstm, f"bias_hh_l{l}{sfx}").copy_(torch.from_numpy(bhh))
            s.out.weight.copy_(torch.from_numpy(m["out"][0])); s.out.bias.copy_(torch.from_numpy(m["out"][1]))

    def forward(s, x):
        y = torch.relu(s.c1(x.transpose(1, 2))); y = torch.relu(s.c2(y)).transpose(1, 2)
        y, _ = s.lstm(y)
        return torch.log_softmax(s.out(y), -1)


class SeqMasked(nn.Module):
    """Same weights; LSTM written as explicit steps (ops XNNPACK takes whole), padding-proof."""
    def __init__(s, ref):
        super().__init__()
        s.c1, s.c2, s.out = ref.c1, ref.c2, ref.out
        L = ref.lstm; s.H = L.hidden_size; s.layers = L.num_layers
        s.wih, s.whh, s.b = nn.ParameterList(), nn.ParameterList(), nn.ParameterList()
        for l in range(s.layers):
            for sfx in ("", "_reverse"):
                s.wih.append(getattr(L, f"weight_ih_l{l}{sfx}"))
                s.whh.append(getattr(L, f"weight_hh_l{l}{sfx}"))
                s.b.append(nn.Parameter(getattr(L, f"bias_ih_l{l}{sfx}") + getattr(L, f"bias_hh_l{l}{sfx}")))

    def run(s, xp, whh):  # recurrence forward in time over xp (T x 4H)
        H = s.H; h = xp.new_zeros(1, H); c = xp.new_zeros(1, H); outs = []
        for t in range(xp.shape[0]):
            g = xp[t:t + 1] + F.linear(h, whh)
            i = torch.sigmoid(g[:, 0:H]); f = torch.sigmoid(g[:, H:2 * H])
            gg = torch.tanh(g[:, 2 * H:3 * H]); o = torch.sigmoid(g[:, 3 * H:4 * H])
            c = f * c + i * gg; h = o * torch.tanh(c); outs.append(h)
        return torch.cat(outs, 0)

    def forward(s, x, mask, rev):
        y = torch.relu(s.c1(x.transpose(1, 2))) * mask
        y = torch.relu(s.c2(y)).transpose(1, 2)
        y = y.reshape(y.shape[1], y.shape[2])
        for l in range(s.layers):
            fw = s.run(F.linear(y, s.wih[2 * l], s.b[2 * l]), s.whh[2 * l])
            xb = torch.index_select(F.linear(y, s.wih[2 * l + 1], s.b[2 * l + 1]), 0, rev)
            bw = torch.index_select(s.run(xb, s.whh[2 * l + 1]), 0, rev)
            y = torch.cat([fw, bw], 1)
        return torch.log_softmax(s.out(y), -1).reshape(1, y.shape[0], -1)


def inputs(feat, T):
    """Pad n x 4 features to bucket T; returns (x, mask, rev, t2)."""
    n = feat.shape[0]; T2 = (T - 1) // 2 + 1; t2 = (n - 1) // 2 + 1
    x = torch.zeros(1, T, 4); x[0, :n] = torch.from_numpy(feat)
    mask = torch.zeros(1, 1, T); mask[0, 0, :n] = 1
    rev = torch.arange(T2); rev[:t2] = torch.arange(t2 - 1, -1, -1)
    return x, mask, rev, t2


def read_golden(path):
    b = open(path, "rb").read(); p = 0
    ns = struct.unpack_from("<i", b, p)[0]; p += 4
    for _ in range(ns):
        n = struct.unpack_from("<i", b, p)[0]; p += 4 + n * 8  # RPoint: x, y floats
    n, k = struct.unpack_from("<ii", b, p); p += 8
    feat = np.frombuffer(b, "<f4", n * k, p).reshape(n, k).copy(); p += 4 * n * k
    t, v = struct.unpack_from("<ii", b, p); p += 8
    lp = np.frombuffer(b, "<f4", t * v, p).reshape(t, v).copy()
    return feat, lp


def check(name, d, limit):
    print(f"  {name}: max difference {d:.2e} (limit {limit:.0e}) {'ok' if d < limit else 'FAILED'}")
    if d >= limit: sys.exit(1)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    buckets = [int(a) for a in sys.argv[3:]] or [64, 128, 256, 512]
    m = read_seq(src)
    print(f"{src}: H={m['H']} layers={m['L']} conv {m['c1']}/{m['c2']} vocab {m['V']}")
    ref = Seq(m).eval(); net = SeqMasked(ref).eval()
    feat, glp = read_golden(src + ".golden")
    n = feat.shape[0]
    print(f"golden: {n} points -> {glp.shape[0]} steps")
    with torch.no_grad():
        r = ref(torch.from_numpy(feat)[None])[0].numpy()
        check("1. PyTorch vs golden", np.abs(r - glp).max(), 2e-3)
        for T in sorted({b for b in buckets if b >= n} | {n}):
            x, mask, rev, t2 = inputs(feat, T)
            o = net(x, mask, rev)[0, :t2].numpy()
            check(f"2. exported form, length {T}, vs nn.LSTM", np.abs(o - r).max(), 1e-4)

    from torch.export import export
    from executorch.exir import to_edge_transform_and_lower
    from executorch.backends.xnnpack.partition.xnnpack_partitioner import XnnpackPartitioner
    eps = {}
    for T in buckets:
        x, mask, rev, _ = inputs(np.zeros((T, 4), np.float32), T)
        eps[f"forward_{T}"] = export(net, (x, mask, rev))
    edge = to_edge_transform_and_lower(eps, partitioner=[XnnpackPartitioner()])
    for name in eps:
        ops = {}
        for node in edge.exported_program(name).graph_module.graph.nodes:
            if node.op == "call_function":
                k = getattr(node.target, "__name__", str(node.target))
                ops[k] = ops.get(k, 0) + 1
        calls = sum(v for k, v in ops.items() if "call_delegate" in k)
        print(f"  {name}: {calls} XNNPACK calls; outside: "
              + ", ".join(f"{k} x{v}" for k, v in ops.items() if "call_delegate" not in k and "getitem" not in k))
    prog = edge.to_executorch()
    open(dst, "wb").write(prog.buffer)
    print(f"{dst}: {len(prog.buffer)} bytes")

    from executorch.runtime import Runtime
    pr = Runtime.get().load_program(dst)
    T = min(b for b in buckets if b >= n)
    x, mask, rev, t2 = inputs(feat, T)
    o = pr.load_method(f"forward_{T}").execute([x, mask, rev])[0][0, :t2].numpy()
    check(f"3. ExecuTorch runtime (bucket {T}) vs golden", np.abs(o - glp).max(), 2e-3)
    same = (o.argmax(1) == glp.argmax(1)).all()
    print(f"  greedy tokens identical: {same}")
    if not same: sys.exit(1)


if __name__ == "__main__":
    main()
