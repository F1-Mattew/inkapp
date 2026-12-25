# convert_line.py - turn ready-made readers of handwritten lines into ExecuTorch programs (.pte)
# for the XNNPACK backend, and prove they compute the same as the originals.
#
#   python convert_line.py ppocr DIR line.pte      PP-OCRv6 small (Apache 2.0)
#   python convert_line.py pylaia DIR line-fr.pte  PyLaia RIMES or IAM (MIT)
#   a fourth argument, WEIGHTS.pt: the same network trained on one person's hand (tools/personal)
#
# DIR holds the files of the Hugging Face repository:
#   PaddlePaddle/PP-OCRv6_small_rec_safetensors   config.json model.safetensors inference.yml
#   Teklia/pylaia-rimes, Teklia/pylaia-iam        weights.ckpt syms.txt
# Needs: torch, executorch, transformers (ppocr), pyyaml.
#
# Both networks read the picture of one line and give, per step, the log-probability of every
# character of ALPHABET (0 is the CTC blank): the same table for all, so that the app can add
# up what they think. PP-OCRv6 knows 18,709 characters; only the rows of ours are kept.
#
# Methods of a program (core/src/ml/line_et.cpp):
#   alphabet  int64 code points of characters 1..V-1
#   shape     int64: height, widest picture, grey columns to add on the right, margin above and
#             below and stretch (both in %), then LSTM layers, size and steps per call (or 0, 0, 0)
#   forward   (1, 1, height, W) picture, 0 = paper, 1 = ink -> (steps, V); W is a multiple of 8
# or, for a network with an LSTM, instead of forward:
#   conv      (1, 1, height, W) picture -> (steps, C)
#   lstm_<layer>_<direction>   (K, C) input, (1, H) h, (1, H) c -> (K, H) output, h, c
#   out       (K, 2H) -> (K, V)
# K steps at a time with the state handed on: any length, exactly, without padding.
import os, re, sys

import torch
import torch.nn as nn
import torch.nn.functional as F

ALPHABET = [chr(c) for c in range(32, 127)] + list("àâäçéèêëîïôöùûüÿœæÀÂÇÉÈÊËÎÏÔÙÛÜŒ°«»€")
MAX_WIDTH, STEPS = 2048, 16
NEVER = -40.0  # bias of a character the network does not know
# How to draw the line: tuned on 104 French and 135 English lines (docs/recognition.md)
PPOCR_SHAPE = [48, MAX_WIDTH, 80, 0, 120, 0, 0, 0]
PYLAIA_SHAPE = [128, MAX_WIDTH, 0, 4, 100, 3, 256, STEPS]


def keep_rows(layer, symbols):
    """The output layer with one row per character of ALPHABET, blank first."""
    out = nn.Linear(layer.in_features, len(ALPHABET) + 1)
    rows = [0] + [symbols.index(c) if c in symbols else -1 for c in ALPHABET]
    with torch.no_grad():
        for i, k in enumerate(rows):
            out.weight[i] = layer.weight[k] if k >= 0 else 0
            out.bias[i] = layer.bias[k] if k >= 0 else NEVER
    return out


class PPOCR(nn.Module):
    def __init__(s, folder):
        super().__init__()
        import yaml
        from transformers import PPOCRV6SmallRecForTextRecognition as Model
        net = Model.from_pretrained(folder, dtype=torch.float32, attn_implementation="eager").eval()
        with open(os.path.join(folder, "inference.yml"), encoding="utf-8") as f:
            known = yaml.safe_load(f)["PostProcess"]["character_dict"]
        s.body, s.head = net.model, net.head.encoder
        s.out = keep_rows(net.head.head, [""] + [str(c) for c in known] + [" "])

    def forward(s, x):
        y = s.body((1 - 2 * x).repeat(1, 3, 1, 1)).last_hidden_state
        y = s.head(y).last_hidden_state
        return torch.log_softmax(s.out(y), -1).squeeze(0)


class PyLaia(nn.Module):
    """The network of the reference, with nn.LSTM."""
    def __init__(s, folder):
        super().__init__()
        weights = load_weights(os.path.join(folder, "weights.ckpt"))
        with open(os.path.join(folder, "syms.txt"), encoding="utf-8") as f:
            symbols = [line.rsplit(" ", 1)[0] for line in f.read().split("\n") if line]
        symbols = [" " if c == "<space>" else c for c in symbols]
        layers, n = [], 1
        for features, pool in ((12, True), (24, True), (48, False), (48, True)):
            layers += [nn.Conv2d(n, features, 3, padding=1, bias=False), nn.BatchNorm2d(features), nn.LeakyReLU()]
            layers += [nn.MaxPool2d(2)] if pool else []
            n = features
        s.cnn = nn.Sequential(*layers)
        s.rnn = nn.LSTM(n * 16, 256, 3, bidirectional=True, batch_first=True)
        out = nn.Linear(512, len(symbols))
        state = {**{"cnn." + k: v for k, v in s.cnn.state_dict().items()},
                 **{"rnn." + k: v for k, v in s.rnn.state_dict().items()},
                 **{"out." + k: v for k, v in out.state_dict().items()}}
        if len(weights) != len(state):  # convolutions with a bias
            sys.exit(f"{folder}: {len(weights)} tensors, expected {len(state)}")
        for (name, have), w in zip(list(state.items()), weights):
            if have.shape != w.shape:
                sys.exit(f"{folder}: {name} is {tuple(w.shape)}, expected {tuple(have.shape)}")
            state[name] = w
        s.cnn.load_state_dict({k[4:]: v for k, v in state.items() if k.startswith("cnn.")})
        s.rnn.load_state_dict({k[4:]: v for k, v in state.items() if k.startswith("rnn.")})
        out.load_state_dict({k[4:]: v for k, v in state.items() if k.startswith("out.")})
        s.out = keep_rows(out, symbols)

    def forward(s, x):
        y = s.cnn(x).permute(0, 3, 1, 2).flatten(2)
        return torch.log_softmax(s.out(s.rnn(y)[0]), -1).squeeze(0)


def load_weights(path):
    """The tensors of a checkpoint. The other classes it names become empty stand-ins: none of
    the file's own code runs."""
    allowed = []
    while True:
        try:
            with torch.serialization.safe_globals(allowed):
                return list(torch.load(path, map_location="cpu", weights_only=True)["state_dict"].values())
        except Exception as e:
            name = re.search(r"Unsupported global: GLOBAL (\S+)", str(e))
            if not name or name[1].split(".")[0] not in ("jsonargparse", "laia", "pytorch_lightning"):
                raise
            allowed.append((type(f"Unused{len(allowed)}", (), {"__init__": lambda s, *a, **k: None,
                                                               "__setstate__": lambda s, x: None}), name[1]))


class Conv(nn.Module):
    def __init__(s, net):
        super().__init__()
        s.cnn = net.cnn

    def forward(s, x):
        return s.cnn(x).squeeze(0).permute(2, 0, 1).flatten(1)


class Lstm(nn.Module):
    """STEPS steps of one layer in one direction, written out: XNNPACK takes them whole."""
    def __init__(s, rnn, layer, direction):
        super().__init__()
        end = f"_l{layer}" + ("_reverse" if direction else "")
        s.wih, s.whh = getattr(rnn, "weight_ih" + end), getattr(rnn, "weight_hh" + end)
        s.b = nn.Parameter(getattr(rnn, "bias_ih" + end) + getattr(rnn, "bias_hh" + end))
        s.size = rnn.hidden_size

    def forward(s, x, h, c):
        g, n, ys = F.linear(x, s.wih, s.b), s.size, []
        for t in range(STEPS):
            a = g[t:t + 1] + F.linear(h, s.whh)
            i, f, o = torch.sigmoid(a[:, :n]), torch.sigmoid(a[:, n:2 * n]), torch.sigmoid(a[:, 3 * n:])
            c = f * c + i * torch.tanh(a[:, 2 * n:3 * n])
            h = o * torch.tanh(c)
            ys.append(h)
        return torch.cat(ys), h, c


class Out(nn.Module):
    def __init__(s, net):
        super().__init__()
        s.out = net.out

    def forward(s, y):
        return torch.log_softmax(s.out(y), -1)


def run(call, methods, x):
    """What core/src/ml/line_et.cpp does; call(name, *inputs) -> outputs."""
    if "forward" in methods:
        return call("forward", x)[0]
    y = call("conv", x)[0]
    for layer in range(3):
        halves = []
        for direction in range(2):
            h = c = torch.zeros(1, 256)
            z, parts = y.flip(0) if direction else y, []
            for at in range(0, len(z), STEPS):
                part = z[at:at + STEPS]
                o, h, c = call(f"lstm_{layer}_{direction}", F.pad(part, (0, 0, 0, STEPS - len(part))), h, c)
                parts.append(o[:len(part)].clone())
                h, c = h.clone(), c.clone()
            z = torch.cat(parts)
            halves.append(z.flip(0) if direction else z)
        y = torch.cat(halves, 1)
    parts = []
    for at in range(0, len(y), STEPS):
        part = y[at:at + STEPS]
        parts.append(call("out", F.pad(part, (0, 0, 0, STEPS - len(part))))[0][:len(part)].clone())
    return torch.cat(parts)


def check(name, a, b, limit):
    d = float((a.exp() - b.exp()).abs().max())
    print(f"  {name}: largest difference of a probability {d:.1e} (limit {limit:.0e})")
    if d >= limit or not torch.equal(a.argmax(1), b.argmax(1)):
        sys.exit("FAILED")


def main():
    if len(sys.argv) not in (4, 5) or sys.argv[1] not in ("ppocr", "pylaia"):
        sys.exit("usage: convert_line.py ppocr|pylaia DIR OUT.pte [WEIGHTS.pt]")
    kind, folder, path = sys.argv[1:4]
    from executorch.backends.xnnpack.partition.xnnpack_partitioner import XnnpackPartitioner
    from executorch.exir import to_edge_transform_and_lower
    from executorch.runtime import Runtime
    from torch.export import Dim, export

    net = (PPOCR if kind == "ppocr" else PyLaia)(folder).eval()
    if len(sys.argv) == 5:
        net.load_state_dict(torch.load(sys.argv[4], weights_only=True))
    shape = PPOCR_SHAPE if kind == "ppocr" else PYLAIA_SHAPE
    height = shape[0]
    wide = {3: 8 * Dim("eighths", min=4, max=MAX_WIDTH // 8)}
    x = torch.zeros(1, 1, height, 512)
    if kind == "ppocr":
        methods = {"forward": (net, (x,), (wide,))}
    else:
        methods = {"conv": (Conv(net), (x,), (wide,))}
        for layer in range(3):
            for direction in range(2):
                size = 512 if layer else 768
                example = (torch.zeros(STEPS, size), torch.zeros(1, 256), torch.zeros(1, 256))
                methods[f"lstm_{layer}_{direction}"] = (Lstm(net.rnn, layer, direction), example, None)
        methods["out"] = (Out(net), (torch.zeros(STEPS, 512),), None)
    programs = {n: export(m.eval(), a, dynamic_shapes=d) for n, (m, a, d) in methods.items()}
    edge = to_edge_transform_and_lower(programs, partitioner=[XnnpackPartitioner()], constant_methods={
        "alphabet": torch.tensor([ord(c) for c in ALPHABET]), "shape": torch.tensor(shape)})
    for name in programs:
        ops = [getattr(n.target, "__name__", str(n.target)) for n in edge.exported_program(name).graph.nodes
               if n.op == "call_function"]
        outside = sorted({o for o in ops if "delegate" not in o and "getitem" not in o})
        print(f"  {name}: {sum('delegate' in o for o in ops)} XNNPACK calls; outside: {', '.join(outside) or 'nothing'}")
    with open(path, "wb") as f:
        f.write(edge.to_executorch().buffer)
    print(f"{path}: {os.path.getsize(path)} bytes")

    program = Runtime.get().load_program(path)
    loaded = {n: program.load_method(n) for n in programs}
    torch.manual_seed(1)
    for width in (64, 512, 1000):
        x = F.interpolate((torch.rand(1, 1, height // 8, width // 8) > 0.7).float(), (height, width))
        with torch.no_grad():
            a = net(x)
        check(f"width {width}", a, run(lambda n, *v: loaded[n].execute(list(v)), methods, x), 2e-3)


if __name__ == "__main__":
    main()
