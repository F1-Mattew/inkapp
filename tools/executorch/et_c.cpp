#include "et_c.h"
#include <executorch/extension/module/module.h>
#include <executorch/extension/tensor/tensor.h>
#include <cstring>
#include <vector>
using executorch::extension::Module;
using executorch::extension::from_blob;
struct EtModel { Module mod; explicit EtModel(const char *p) : mod(p, Module::LoadMode::Mmap) {} };
extern "C" EtModel *et_load(const char *path) {
	auto *m = new (std::nothrow) EtModel(path);
	if (!m) return nullptr;
	if (m->mod.load() != executorch::runtime::Error::Ok) { delete m; return nullptr; }
	return m;
}
extern "C" int et_load_method(EtModel *m, const char *method) {
	return m->mod.load_method(method) == executorch::runtime::Error::Ok ? 0 : -1;
}
extern "C" long et_run_method(EtModel *m, const char *method, const float *in, const int32_t *dims,
                              int ndim, float *out, size_t cap, int32_t *odims, int *ondim) {
	std::vector<executorch::aten::SizesType> sizes(dims, dims + ndim);
	auto t = from_blob(const_cast<float *>(in), sizes);
	auto r = m->mod.execute(method, t);
	if (!r.ok() || r->empty() || !(*r)[0].isTensor()) return -1;
	const auto &o = (*r)[0].toTensor();
	size_t n = (size_t) o.numel();
	if (n > cap) return -1;
	std::memcpy(out, o.const_data_ptr<float>(), n * sizeof(float));
	*ondim = (int) o.dim();
	for (int i = 0; i < o.dim(); i++) odims[i] = (int32_t) o.size(i);
	return (long) n;
}
extern "C" long et_run(EtModel *m, const float *in, const int32_t *dims, int ndim,
                       float *out, size_t cap, int32_t *odims, int *ondim) {
	return et_run_method(m, "forward", in, dims, ndim, out, cap, odims, ondim);
}
extern "C" void et_free(EtModel *m) { delete m; }
