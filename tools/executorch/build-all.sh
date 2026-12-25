#!/bin/sh
# Everything "make package ML=executorch" needs, from nothing: the programs
# (.pte) of the recogniser and of the readers of text, then the runtime with
# the operators they use. The release workflow runs it; docs/executorch.md
# explains the steps.
#
#   tools/executorch/build-all.sh OUT_DIR
#
# Makes OUT_DIR/pte (with the licences), OUT_DIR/executorch (sources) and OUT_DIR/et (runtime).
# Needs: cmake, ninja, git, curl, and Python 3.12 with requirements.txt.
set -e
cd "$(dirname "$0")/../.."
HERE=$PWD
mkdir -p "$1/pte" "$1/hf"
OUT=$(cd "$1" && pwd)
PY=${PYTHON:-python3}
EXECUTORCH=98f16d5

# fetch REPOSITORY COMMIT FILE...: from Hugging Face, at a fixed version
fetch() {
	repo=$1 commit=$2
	shift 2
	mkdir -p "$OUT/hf/$repo"
	for f in "$@"; do
		curl -fsSL --retry 3 -o "$OUT/hf/$repo/$f" "https://huggingface.co/$repo/resolve/$commit/$f"
	done
}
fetch PaddlePaddle/PP-OCRv6_small_rec_safetensors fe049fb103f57443fe8840c54ed06b702f3c1de5 config.json model.safetensors inference.yml
fetch Teklia/pylaia-rimes 270d9e1d4ccfa1047a4e617f2af3df40f3074fed weights.ckpt syms.txt
fetch Teklia/pylaia-iam 9c22c3e4ae7e8455a7fb7c6784a7c372c47270db weights.ckpt syms.txt

for m in math text; do $PY tools/executorch/convert_seq.py core/models/$m.seq "$OUT/pte/$m.pte"; done
$PY tools/executorch/convert_line.py ppocr "$OUT/hf/PaddlePaddle/PP-OCRv6_small_rec_safetensors" "$OUT/pte/line.pte"
$PY tools/executorch/convert_line.py pylaia "$OUT/hf/Teklia/pylaia-rimes" "$OUT/pte/line-fr.pte"
$PY tools/executorch/convert_line.py pylaia "$OUT/hf/Teklia/pylaia-iam" "$OUT/pte/line-en.pte"

if [ ! -d "$OUT/executorch/.git" ]; then
	git clone --filter=blob:none --no-checkout https://github.com/pytorch/executorch.git "$OUT/executorch"
	git -C "$OUT/executorch" checkout -q "$EXECUTORCH"
	git -C "$OUT/executorch" submodule update --init --recursive --depth 1 --jobs 4
fi

# The licences of what ends up in the app and its models: they travel with it
{
	echo "mathlab-bin contains ExecuTorch and the libraries below. line.pte is made from"
	echo "PP-OCRv6 small (PaddlePaddle, Apache 2.0), line-fr.pte and line-en.pte from PyLaia"
	echo "RIMES and IAM (Teklia, MIT); see LICENSES.md."
	cd "$OUT/executorch"
	for l in LICENSE backends/xnnpack/third-party/XNNPACK/LICENSE backends/xnnpack/third-party/pthreadpool/LICENSE \
		backends/xnnpack/third-party/cpuinfo/LICENSE backends/xnnpack/third-party/FP16/LICENSE \
		backends/xnnpack/third-party/FXdiv/LICENSE third-party/flatbuffers/LICENSE third-party/flatcc/LICENSE; do
		printf '\n==== %s\n\n' "$l"
		cat "$l"
	done
} > "$OUT/pte/LICENSES-executorch.txt"
cd "$HERE"

tools/executorch/build-runtime.sh "$OUT/executorch" "$OUT/et" "$OUT/pte/math.pte" "$OUT/pte/line.pte" "$OUT/pte/line-fr.pte"
