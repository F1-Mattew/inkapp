# Export a model shaped like math.seq (conv1d x2 + 2-layer BiLSTM H=160 + linear 222) to ExecuTorch.
import sys, torch, torch.nn as nn
from torch.export import export, Dim
from executorch.exir import to_edge_transform_and_lower
from executorch.backends.xnnpack.partition.xnnpack_partitioner import XnnpackPartitioner

class Seq(nn.Module):
    def __init__(s, nfeat=4, c1=64, c2=128, H=160, layers=2, nvocab=222):
        super().__init__()
        s.c1 = nn.Conv1d(nfeat, c1, 3, padding=1); s.c2 = nn.Conv1d(c1, c2, 3, stride=2, padding=1)
        s.lstm = nn.LSTM(c2, H, layers, batch_first=True, bidirectional=True); s.out = nn.Linear(2 * H, nvocab)
    def forward(s, x):                       # x: 1 x T x 4
        y = torch.relu(s.c1(x.transpose(1, 2))); y = torch.relu(s.c2(y)).transpose(1, 2)
        y, _ = s.lstm(y)
        return torch.log_softmax(s.out(y), -1)

m = Seq().eval(); x = torch.randn(1, 200, 4)
dyn = sys.argv[1] == "dynamic"
ep = export(m, (x,), dynamic_shapes=({1: Dim("T", min=8, max=2048)},) if dyn else None)
edge = to_edge_transform_and_lower(ep, partitioner=[XnnpackPartitioner()])
g = edge.exported_program().graph_module.graph
ops = {}
for n in g.nodes:
    if n.op == "call_function": ops[str(n.target)] = ops.get(str(n.target), 0) + 1
print("ops left outside XNNPACK:", {k: v for k, v in ops.items() if "delegate" not in k and "getitem" not in k})
print("delegate calls:", ops.get("executorch_call_delegate", 0))
prog = edge.to_executorch()
out = f"seq_{sys.argv[1]}.pte"; open(out, "wb").write(prog.buffer); print(out, len(prog.buffer), "bytes")
