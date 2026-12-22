# export_seq2.py - export the math.seq-shaped recognizer to ExecuTorch so that it
#  (1) accepts several stroke lengths: one method per length bucket, weights shared;
#  (2) gives XNNPACK few, large subgraphs: the LSTM is written out by hand with
#      ops XNNPACK supports (linear, slice, view, cat, sigmoid, tanh), instead of
#      nn.LSTM's decomposition (split + squeeze per step, which XNNPACK can't take).
# Numerics match nn.LSTM (gate order i, f, g, o); checked against it below.
# Usage: python export_seq2.py [buckets...]   e.g. 64 128 256 512
import sys, torch, torch.nn as nn
from torch.export import export
from executorch.exir import to_edge_transform_and_lower
from executorch.backends.xnnpack.partition.xnnpack_partitioner import XnnpackPartitioner

class Seq(nn.Module):  # reference: same layers as math.seq
    def __init__(s, nfeat=4, c1=64, c2=128, H=160, layers=2, nvocab=222):
        super().__init__()
        s.c1 = nn.Conv1d(nfeat, c1, 3, padding=1); s.c2 = nn.Conv1d(c1, c2, 3, stride=2, padding=1)
        s.lstm = nn.LSTM(c2, H, layers, batch_first=True, bidirectional=True); s.out = nn.Linear(2 * H, nvocab)
    def forward(s, x):
        y = torch.relu(s.c1(x.transpose(1, 2))); y = torch.relu(s.c2(y)).transpose(1, 2)
        y, _ = s.lstm(y)
        return torch.log_softmax(s.out(y), -1)

class SeqUnrolled(nn.Module):
    """Same weights as Seq, LSTM written as explicit steps."""
    def __init__(s, ref: Seq):
        super().__init__()
        s.c1, s.c2, s.out = ref.c1, ref.c2, ref.out
        L = ref.lstm; s.H = L.hidden_size; s.layers = L.num_layers
        s.wih, s.whh, s.b = nn.ParameterList(), nn.ParameterList(), nn.ParameterList()
        for l in range(s.layers):
            for sfx in ("", "_reverse"):
                s.wih.append(getattr(L, f"weight_ih_l{l}{sfx}"))
                s.whh.append(getattr(L, f"weight_hh_l{l}{sfx}"))
                s.b.append(nn.Parameter(getattr(L, f"bias_ih_l{l}{sfx}") + getattr(L, f"bias_hh_l{l}{sfx}")))

    def direction(s, xp, whh, reverse):
        # xp: T x 4H (input projection for all steps, computed in one matmul)
        T, H = xp.shape[0], s.H
        h = xp.new_zeros(1, H); c = xp.new_zeros(1, H); outs = [None] * T
        steps = range(T - 1, -1, -1) if reverse else range(T)
        for t in steps:
            g = xp[t:t + 1] + torch.nn.functional.linear(h, whh)
            i = torch.sigmoid(g[:, 0:H]); f = torch.sigmoid(g[:, H:2 * H])
            gg = torch.tanh(g[:, 2 * H:3 * H]); o = torch.sigmoid(g[:, 3 * H:4 * H])
            c = f * c + i * gg; h = o * torch.tanh(c); outs[t] = h
        return torch.cat(outs, 0)                     # T x H

    def forward(s, x):
        y = torch.relu(s.c1(x.transpose(1, 2))); y = torch.relu(s.c2(y)).transpose(1, 2)
        y = y.reshape(y.shape[1], y.shape[2])         # T x C
        for l in range(s.layers):
            fw = s.direction(torch.nn.functional.linear(y, s.wih[2 * l], s.b[2 * l]), s.whh[2 * l], False)
            bw = s.direction(torch.nn.functional.linear(y, s.wih[2 * l + 1], s.b[2 * l + 1]), s.whh[2 * l + 1], True)
            y = torch.cat([fw, bw], 1)
        return torch.log_softmax(s.out(y), -1).reshape(1, y.shape[0], -1)

torch.manual_seed(0)
ref = Seq().eval(); m = SeqUnrolled(ref).eval()
with torch.no_grad():
    x = torch.randn(1, 64, 4); d = (ref(x) - m(x)).abs().max().item()
print(f"max |nn.LSTM - unrolled| = {d:.2e}"); assert d < 1e-4

buckets = [int(a) for a in sys.argv[1:]] or [64, 128, 256, 512]
eps = {f"forward_{T}": export(m, (torch.randn(1, T, 4),)) for T in buckets}
edge = to_edge_transform_and_lower(eps, partitioner=[XnnpackPartitioner()])
for name in eps:
    ops = {}
    for n in edge.exported_program(name).graph_module.graph.nodes:
        if n.op == "call_function": ops[str(n.target)] = ops.get(str(n.target), 0) + 1
    left = {k: v for k, v in ops.items() if "delegate" not in k and "getitem" not in k}
    print(f"{name}: delegate calls {ops.get('executorch_call_delegate', 0)}, ops outside XNNPACK {left}")
prog = edge.to_executorch()
out = "seq_buckets.pte"; open(out, "wb").write(prog.buffer); print(out, len(prog.buffer), "bytes")
torch.save(ref.state_dict(), "seq_ref_weights.pt")
