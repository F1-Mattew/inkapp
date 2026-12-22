/* seq_et.cpp - see seq_et.h. Inputs of a bucket of T points (convert_seq.py):
 *   x (1, T, 4) features padded with zeros, mask (1, 1, T) 1 on real points,
 *   rev (T2) int64 with the real steps reversed: the backward LSTM starts at
 *   the real end. Output (1, T2, vocab); the first t2 rows are the result. */
#include "seq_et.h"

#include <executorch/extension/module/module.h>
#include <executorch/extension/tensor/tensor.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

using executorch::aten::ScalarType;
using executorch::extension::from_blob;
using executorch::extension::Module;
using executorch::runtime::Error;
using executorch::runtime::EValue;

struct SeqEt {
	Module           mod;
	std::vector<int> buckets; /* sorted */
	explicit SeqEt(const char *p) : mod(p, Module::LoadMode::Mmap) {}
};

extern "C" SeqEt *seq_et_load(const char *path)
{
	auto *e = new (std::nothrow) SeqEt(path);
	if (!e) return nullptr;
	auto names = e->mod.method_names();
	if (!names.ok()) {
		delete e;
		return nullptr;
	}
	for (const auto &name : *names) {
		if (name.rfind("forward_", 0) != 0) continue;
		int t = std::atoi(name.c_str() + 8);
		if (t > 0) e->buckets.push_back(t);
	}
	std::sort(e->buckets.begin(), e->buckets.end());
	if (e->buckets.empty()) {
		delete e;
		return nullptr;
	}
	return e;
}

extern "C" void seq_et_free(SeqEt *e) { delete e; }

extern "C" int seq_et_max_points(const SeqEt *e) { return e->buckets.back(); }

extern "C" float *seq_et_run(SeqEt *e, const float *feat, int n, int vocab, int *tout)
{
	*tout = 0;
	if (n <= 0) return nullptr;
	auto it = std::lower_bound(e->buckets.begin(), e->buckets.end(), n);
	if (it == e->buckets.end()) return nullptr;
	int T = *it, T2 = (T - 1) / 2 + 1, t2 = (n - 1) / 2 + 1;

	std::vector<float>   x((size_t) T * 4, 0.0f), mask((size_t) T, 0.0f);
	std::vector<int64_t> rev((size_t) T2);
	std::memcpy(x.data(), feat, sizeof(float) * 4 * (size_t) n);
	std::fill(mask.begin(), mask.begin() + n, 1.0f);
	for (int s = 0; s < T2; s++) rev[(size_t) s] = s < t2 ? t2 - 1 - s : s;

	auto tx = from_blob(x.data(), { 1, T, 4 });
	auto tm = from_blob(mask.data(), { 1, 1, T });
	auto tr = from_blob(rev.data(), { T2 }, ScalarType::Long);
	std::vector<EValue> in = { EValue(tx), EValue(tm), EValue(tr) };
	auto r = e->mod.execute("forward_" + std::to_string(T), in);
	if (!r.ok() || r->empty() || !(*r)[0].isTensor()) return nullptr;
	const auto &o = (*r)[0].toTensor();
	if (o.dim() != 3 || o.size(1) != T2 || o.size(2) != vocab) return nullptr;
	float *lp = (float *) std::malloc(sizeof(float) * (size_t) t2 * (size_t) vocab);
	if (!lp) return nullptr;
	std::memcpy(lp, o.const_data_ptr<float>(), sizeof(float) * (size_t) t2 * (size_t) vocab);
	*tout = t2;
	return lp;
}
