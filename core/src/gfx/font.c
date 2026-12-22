/* font.c - see font.h */
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../third_party/stb/stb_truetype.h"
#pragma GCC diagnostic pop

#include "font.h"
#include "../util/utf8.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *FONT_FILES[FONT_COUNT] = {
	"LiberationSerif-Regular.ttf", "LiberationSerif-Italic.ttf", "LiberationSerif-Bold.ttf",
	"DejaVuSans.ttf",              "DejaVuSans-Bold.ttf",
};

typedef struct {
	unsigned char *data;
	stbtt_fontinfo info;
	bool           loaded;
} Font;

static Font g_fonts[FONT_COUNT];

/* ---- glyph cache ------------------------------------------------------ */

typedef struct {
	uint32_t cp;
	uint16_t px;
	uint8_t  style; /* style actually used (after fallback) | 0x80 when occupied */
	uint8_t  req;   /* requested style */
	int16_t  xoff, yoff, w, h;
	float    advance;
	uint8_t *bitmap;
} Glyph;

#define CACHE_SIZE 4096 /* power of two */
static Glyph g_cache[CACHE_SIZE];
static int   g_cache_used;

static void cache_clear(void)
{
	for (int i = 0; i < CACHE_SIZE; i++) {
		free(g_cache[i].bitmap);
		memset(&g_cache[i], 0, sizeof g_cache[i]);
	}
	g_cache_used = 0;
}

bool fonts_init(const char *dir)
{
	bool ok = true;
	for (int i = 0; i < FONT_COUNT; i++) {
		char *path = path_join(dir, FONT_FILES[i]);
		size_t len;
		g_fonts[i].data = (unsigned char *) file_read_all(path, &len);
		if (!g_fonts[i].data || !stbtt_InitFont(&g_fonts[i].info, g_fonts[i].data, stbtt_GetFontOffsetForIndex(g_fonts[i].data, 0))) {
			LOG_ERR("cannot load font %s", path);
			ok = false;
		} else {
			g_fonts[i].loaded = true;
		}
		free(path);
	}
	return ok;
}

void fonts_shutdown(void)
{
	cache_clear();
	for (int i = 0; i < FONT_COUNT; i++) {
		free(g_fonts[i].data);
		memset(&g_fonts[i], 0, sizeof g_fonts[i]);
	}
}

static FontStyle resolve(FontStyle s, uint32_t cp)
{
	if (g_fonts[s].loaded && stbtt_FindGlyphIndex(&g_fonts[s].info, (int) cp)) return s;
	FontStyle fb = (s == FONT_SERIF_BOLD || s == FONT_SANS_BOLD) ? FONT_SANS_BOLD : FONT_SANS;
	if (g_fonts[fb].loaded && stbtt_FindGlyphIndex(&g_fonts[fb].info, (int) cp)) return fb;
	return s;
}

bool font_has_glyph(FontStyle s, uint32_t cp) { return g_fonts[s].loaded && stbtt_FindGlyphIndex(&g_fonts[s].info, (int) cp) != 0; }

static Glyph *glyph_get(FontStyle req, int px, uint32_t cp)
{
	uint32_t h = (cp * 2654435761u) ^ ((uint32_t) px * 40503u) ^ ((uint32_t) req * 977u);
	for (int probe = 0; probe < CACHE_SIZE; probe++) {
		Glyph *g = &g_cache[(h + (uint32_t) probe) & (CACHE_SIZE - 1)];
		if (!(g->style & 0x80)) {
			if (g_cache_used > CACHE_SIZE * 3 / 4) {
				cache_clear();
				return glyph_get(req, px, cp);
			}
			FontStyle s   = resolve(req, cp);
			Font     *f   = &g_fonts[s];
			g->cp         = cp;
			g->px         = (uint16_t) px;
			g->req        = (uint8_t) req;
			g->style      = (uint8_t) (0x80 | s);
			if (!f->loaded) return g;
			float scale = stbtt_ScaleForPixelHeight(&f->info, (float) px);
			int   adv, lsb;
			stbtt_GetCodepointHMetrics(&f->info, (int) cp, &adv, &lsb);
			g->advance = adv * scale;
			int x0, y0, x1, y1;
			stbtt_GetCodepointBitmapBox(&f->info, (int) cp, scale, scale, &x0, &y0, &x1, &y1);
			g->xoff = (int16_t) x0;
			g->yoff = (int16_t) y0;
			g->w    = (int16_t) (x1 - x0);
			g->h    = (int16_t) (y1 - y0);
			if (g->w > 0 && g->h > 0) {
				g->bitmap = xmalloc((size_t) g->w * (size_t) g->h);
				stbtt_MakeCodepointBitmap(&f->info, g->bitmap, g->w, g->h, g->w, scale, scale, (int) cp);
			}
			g_cache_used++;
			return g;
		}
		if (g->cp == cp && g->px == px && g->req == req) return g;
	}
	cache_clear();
	return glyph_get(req, px, cp);
}

FontMetrics font_metrics(FontStyle s, int px)
{
	FontMetrics m = { px * 4 / 5, px / 5, px * 6 / 5 };
	Font       *f = &g_fonts[s];
	if (!f->loaded) return m;
	float scale = stbtt_ScaleForPixelHeight(&f->info, (float) px);
	int   a, d, g;
	stbtt_GetFontVMetrics(&f->info, &a, &d, &g);
	m.ascent      = (int) lroundf(a * scale);
	m.descent     = (int) lroundf(-d * scale);
	m.line_height = (int) lroundf((a - d + g) * scale);
	return m;
}

float font_advance(FontStyle s, int px, uint32_t cp) { return glyph_get(s, px, cp)->advance; }

GlyphBounds font_glyph_bounds(FontStyle s, int px, uint32_t cp)
{
	Glyph      *g = glyph_get(s, px, cp);
	GlyphBounds b = { g->xoff, g->yoff, g->xoff + g->w, g->yoff + g->h };
	return b;
}

float text_width(FontStyle s, int px, const char *t)
{
	float w = 0;
	while (*t) w += font_advance(s, px, utf8_next(&t));
	return w;
}

float draw_glyph(Canvas *c, FontStyle s, int px, float x, int baseline, uint32_t cp, uint8_t v)
{
	Glyph *g = glyph_get(s, px, cp);
	if (g->bitmap) canvas_alpha_blit(c, g->bitmap, g->w, g->h, g->w, (int) lroundf(x) + g->xoff, baseline + g->yoff, v);
	return g->advance;
}

float draw_text(Canvas *c, FontStyle s, int px, float x, int baseline, const char *t, uint8_t v)
{
	float x0 = x;
	while (*t) x += draw_glyph(c, s, px, x, baseline, utf8_next(&t), v);
	return x - x0;
}

void draw_text_centered(Canvas *c, FontStyle s, int px, Rect r, const char *t, uint8_t v)
{
	float w = text_width(s, px, t);
	/* Centre on the x-height-ish band: ascent of capitals is about 0.7 px. */
	int baseline = r.y + (r.h + (int) (px * 0.70f)) / 2;
	draw_text(c, s, px, r.x + (r.w - w) / 2.0f, baseline, t, v);
}

char *text_ellipsize(FontStyle s, int px, const char *t, int max_w)
{
	if (text_width(s, px, t) <= max_w) return xstrdup(t);
	float       ell = text_width(s, px, "…");
	float       w   = 0;
	const char *p = t, *cut = t;
	while (*p) {
		const char *q = p;
		float       a = font_advance(s, px, utf8_next(&q));
		if (w + a + ell > max_w) break;
		w += a;
		p   = q;
		cut = p;
	}
	return xasprintf("%.*s…", (int) (cut - t), t);
}
