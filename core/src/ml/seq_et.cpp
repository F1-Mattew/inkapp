/* seq_et.cpp - see seq_et.h. Inputs of a bucket of T points (convert_seq.py):
 *   x (1, T, 4) features padded with zeros, mask (1, 1, T) 1 on real points,
 *   rev (T2) int64 with the real steps reversed: the backward LSTM starts at
 *   the real end. Output (1, T2, vocab); the first t2 rows are the result. */
#include "seq_et.h"

#include <executorch/extension/module/module.h>
#include <executorch/extension/tensor/tensor.h>

#include <algorithm>
#include <cstdio>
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

/* Why the last call failed, for the app's log (one program at a time). */
static char g_err[160];

static const char *err_name(Error e)
{
	switch (e) {
	case Error::Ok: return "Ok";
	case Error::Internal: return "Internal";
	case Error::InvalidState: return "InvalidState";
	case Error::NotSupported: return "NotSupported";
	case Error::NotImplemented: return "NotImplemented";
	case Error::InvalidArgument: return "InvalidArgument";
	case Error::InvalidType: return "InvalidType";
	case Error::OperatorMissing: return "OperatorMissing";
	case Error::NotFound: return "NotFound";
	case Error::MemoryAllocationFailed: return "MemoryAllocationFailed";
	case Error::AccessFailed: return "AccessFailed";
	case Error::InvalidProgram: return "InvalidProgram";
	case Error::InvalidExternalData: return "InvalidExternalData";
	case Error::OutOfResources: return "OutOfResources";
	case Error::DelegateInvalidCompatibility: return "DelegateInvalidCompatibility";
	case Error::DelegateMemoryAllocationFailed: return "DelegateMemoryAllocationFailed";
	case Error::DelegateInvalidHandle: return "DelegateInvalidHandle";
	default: return "?";
	}
}

static void set_err(const char *what, Error e)
{
	std::snprintf(g_err, sizeof g_err, "%s: error 0x%02x %s", what, (unsigned) e, err_name(e));
}

extern "C" const char *seq_et_error(void) { return g_err; }

struct SeqEt {
	Module           mod;
	std::vector<int> buckets; /* sorted */
	/* INKAPP_ET_LOAD=file reads the program into memory instead of mapping
	 * it (a diagnostic for devices where the mapped program fails). */
	explicit SeqEt(const char *p) : mod(p, load_mode()) {}
	static Module::LoadMode load_mode()
	{
		const char *m = std::getenv("INKAPP_ET_LOAD");
		return m && !std::strcmp(m, "file") ? Module::LoadMode::File : Module::LoadMode::Mmap;
	}
};

extern "C" SeqEt *seq_et_load(const char *path)
{
	auto *e = new (std::nothrow) SeqEt(path);
	if (!e) return nullptr;
	auto names = e->mod.method_names();
	if (!names.ok()) {
		set_err("reading the program", names.error());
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
	std::string method = "forward_" + std::to_string(T);
	Error       le     = e->mod.load_method(method);
	if (le != Error::Ok) {
		set_err(("loading " + method).c_str(), le);
		return nullptr;
	}
	auto r = e->mod.execute(method, in);
	if (!r.ok()) {
		set_err(("running " + method).c_str(), r.error());
		return nullptr;
	}
	if (r->empty() || !(*r)[0].isTensor()) {
		std::snprintf(g_err, sizeof g_err, "%s: no tensor output", method.c_str());
		return nullptr;
	}
	const auto &o = (*r)[0].toTensor();
	if (o.dim() != 3 || o.size(1) != T2 || o.size(2) != vocab) {
		std::snprintf(g_err, sizeof g_err, "%s: output shape %dD, expected (1, %d, %d)", method.c_str(), (int) o.dim(),
		              T2, vocab);
		return nullptr;
	}
	float *lp = (float *) std::malloc(sizeof(float) * (size_t) t2 * (size_t) vocab);
	if (!lp) return nullptr;
	std::memcpy(lp, o.const_data_ptr<float>(), sizeof(float) * (size_t) t2 * (size_t) vocab);
	*tout = t2;
	return lp;
}
