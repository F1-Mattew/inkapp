import torch, sys
sys.argv = ["x", "static"]
exec(open("export_seq.py").read().split("m = Seq()")[0])
from executorch.backends.xnnpack.quantizer.xnnpack_quantizer import XNNPACKQuantizer, get_symmetric_quantization_config
from torchao.quantization.pt2e.quantize_pt2e import prepare_pt2e, convert_pt2e
m = Seq().eval(); x = torch.randn(1, 200, 4)
q = XNNPACKQuantizer().set_global(get_symmetric_quantization_config(is_per_channel=True, is_dynamic=True))
gm = torch.export.export(m, (x,)).module()
gm = prepare_pt2e(gm, q); gm(x); gm = convert_pt2e(gm)
ep = export(gm, (x,))
edge = to_edge_transform_and_lower(ep, partitioner=[XnnpackPartitioner()])
prog = edge.to_executorch(); open("seq_int8dyn.pte", "wb").write(prog.buffer); print("seq_int8dyn.pte", len(prog.buffer), "bytes")
