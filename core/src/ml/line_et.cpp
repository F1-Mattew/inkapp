/* line_et.cpp - see line_et.h, and tools/executorch/convert_line.py for the
 * methods of a program. */
#include "line_et.h"

#include <executorch/extension/module/module.h>
#include <executorch/extension/tensor/tensor.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

using executorch::extension::from_blob;
using executorch::extension::Module;
using executorch::runtime::Error;
using executorch::runtime::EValue;

static char g_err[160];

static bool fail(const std::string &what, const char *why)
{
	std::snprintf(g_err, sizeof g_err, "%s: %s", what.c_str(), why);
	return false;
}

struct Grid { /* rows x cols */
	int                rows = 0, cols = 0;
	std::vector<float> v;
	Grid() = default;
	Grid(int r, int c) : rows(r), cols(c), v((size_t) r * (size_t) c) {}
	float *row(int r) { return v.data() + (size_t) r * (size_t) cols; }
};

struct LineEt {
	Module                    mod;
	RFrame                    frame {};
	std::vector<std::string>  chars;
	std::vector<const char *> tokens;
	int                       layers = 0, steps = 0; /* LSTM, 0 without */
	explicit LineEt(const char *p) : mod(p, Module::LoadMode::Mmap) {}

	/* Runs a method on 2-D grids (the picture: 4-D) and copies its outputs. */
	bool run(const std::string &name, std::vector<Grid *> in, bool picture, std::vector<Grid> &out)
	{
		std::vector<executorch::extension::TensorPtr> keep;
		std::vector<EValue>                           args;
		for (Grid *g : in) {
			keep.push_back(picture ? from_blob(g->v.data(), { 1, 1, g->rows, g->cols }) : from_blob(g->v.data(), { g->rows, g->cols }));
			args.emplace_back(keep.back());
		}
		auto r = mod.execute(name, args);
		if (!r.ok()) return fail("running " + name, executorch::runtime::to_string(r.error()));
		out.clear();
		for (const auto &e : *r) {
			if (!e.isTensor() || e.toTensor().dim() != 2) return fail(name, "unexpected output");
			const auto &t = e.toTensor();
			out.emplace_back((int) t.size(0), (int) t.size(1));
			std::memcpy(out.back().v.data(), t.const_data_ptr<float>(), out.back().v.size() * sizeof(float));
		}
		return !out.empty() || fail(name, "no output");
	}

	/* y through a method that takes `steps` rows at a time; state: h and c,
	 * handed from one call to the next (LSTM), or none. */
	bool in_steps(const std::string &name, Grid &y, bool backward, std::vector<Grid> state, Grid &z)
	{
		std::vector<Grid> out;
		for (int at = 0; at < y.rows; at += steps) {
			Grid part(steps, y.cols);
			int  n = std::min(steps, y.rows - at);
			for (int i = 0; i < n; i++) std::memcpy(part.row(i), y.row(backward ? y.rows - 1 - at - i : at + i), (size_t) y.cols * sizeof(float));
			std::vector<Grid *> in = { &part };
			for (Grid &s : state) in.push_back(&s);
			if (!run(name, in, false, out)) return false;
			if (out.size() != 1 + state.size() || out[0].rows != steps) return fail(name, "unexpected output");
			if (z.rows == 0) z = Grid(y.rows, out[0].cols);
			for (int i = 0; i < n; i++) std::memcpy(z.row(backward ? y.rows - 1 - at - i : at + i), out[0].row(i), (size_t) z.cols * sizeof(float));
			for (size_t k = 0; k < state.size(); k++) state[k] = std::move(out[1 + k]);
		}
		return true;
	}

	bool read(Grid &picture, Grid &lp)
	{
		std::vector<Grid> out;
		if (!layers) {
			if (!run("forward", { &picture }, true, out)) return false;
			lp = std::move(out[0]);
			return true;
		}
		if (!run("conv", { &picture }, true, out)) return false;
		Grid y = std::move(out[0]);
		for (int l = 0; l < layers; l++) {
			Grid half[2];
			for (int d = 0; d < 2; d++) {
				std::string name = "lstm_" + std::to_string(l) + "_" + std::to_string(d);
				if (!in_steps(name, y, d == 1, { Grid(1, hidden), Grid(1, hidden) }, half[d])) return false;
			}
			y = Grid(half[0].rows, 2 * half[0].cols);
			for (int i = 0; i < y.rows; i++)
				for (int d = 0; d < 2; d++)
					std::memcpy(y.row(i) + d * half[d].cols, half[d].row(i), (size_t) half[d].cols * sizeof(float));
		}
		return in_steps("out", y, false, {}, lp);
	}
	int hidden = 0;

	bool ints(const char *name, std::vector<int64_t> &v)
	{
		auto r = mod.execute(name);
		if (!r.ok()) return fail(name, executorch::runtime::to_string(r.error()));
		if (r->size() != 1 || !(*r)[0].isTensor()) return fail(name, "not a list");
		const auto &t = (*r)[0].toTensor();
		if (t.scalar_type() != executorch::aten::ScalarType::Long) return fail(name, "not integers");
		v.assign(t.const_data_ptr<int64_t>(), t.const_data_ptr<int64_t>() + t.numel());
		return true;
	}

	bool describe()
	{
		std::vector<int64_t> a, s;
		if (!ints("alphabet", a) || !ints("shape", s)) return false;
		if (s.size() != 8) return fail("shape", "another version of convert_line.py");
		frame  = { (int) s[0], (int) s[1], (int) s[2], (float) s[3] / 100, (float) s[4] / 100 };
		layers = (int) s[5], hidden = (int) s[6], steps = (int) s[7];
		if (frame.height <= 0 || frame.max_width <= frame.grey || (layers && (hidden <= 0 || steps <= 0))) return fail("shape", "bad numbers");
		chars.emplace_back();
		for (int64_t cp : a) { /* Latin and a few signs: at most 3 bytes */
			std::string u;
			if (cp < 0x80) u += (char) cp;
			else if (cp < 0x800) u += (char) (0xC0 | (cp >> 6)), u += (char) (0x80 | (cp & 63));
			else u += (char) (0xE0 | (cp >> 12)), u += (char) (0x80 | ((cp >> 6) & 63)), u += (char) (0x80 | (cp & 63));
			chars.push_back(u);
		}
		for (const auto &c : chars) tokens.push_back(c.c_str());
		return true;
	}
};

extern "C" LineEt *line_et_load(const char *path)
{
	g_err[0] = 0;
	auto *e  = new (std::nothrow) LineEt(path);
	if (e && !e->describe()) {
		delete e;
		return nullptr;
	}
	return e;
}

extern "C" void               line_et_free(LineEt *e) { delete e; }
extern "C" const RFrame      *line_et_frame(const LineEt *e) { return &e->frame; }
extern "C" int                line_et_vocab(const LineEt *e) { return (int) e->tokens.size(); }
extern "C" const char *const *line_et_tokens(const LineEt *e) { return e->tokens.data(); }
extern "C" const char        *line_et_error(void) { return g_err; }

extern "C" float *line_et_run(LineEt *e, const float *picture, int width, int *steps)
{
	*steps = 0;
	Grid x(e->frame.height, width), lp;
	std::memcpy(x.v.data(), picture, x.v.size() * sizeof(float));
	if (!e->read(x, lp)) return nullptr;
	if (lp.cols != line_et_vocab(e)) {
		fail("output", "not one column per character");
		return nullptr;
	}
	auto *out = (float *) std::malloc(lp.v.size() * sizeof(float));
	if (!out) return nullptr;
	std::memcpy(out, lp.v.data(), lp.v.size() * sizeof(float));
	*steps = lp.rows;
	return out;
}
