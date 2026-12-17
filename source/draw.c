/* TEEpy Blobs - Zeichen-Helfer (siehe draw.h) */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "draw.h"
#include "platform/gfx.h"
#include "platform/sys.h"

static gfx_texture tex_atlas, tex_font, tex_nebula, tex_qr[2];

const u32 g_level_col[LEVELS] = {
	0x36D6FFFF, 0x3C7BFFFF, 0x9B5CFFFF, 0xFF5CD1FF, 0xFF3B3BFF, 0xFF8A1FFF,
	0xFFD21FFF, 0x7CFF4FFF, 0xF0F0FFFF, 0xFFC640FF, 0xFFFFFFFF
};

int draw_init(void)
{
	char p[512];
	int rc = 0;

	rc |= gfx_load_png_file(sys_path(p, sizeof(p), "gfx/atlas.png"), &tex_atlas);
	rc |= gfx_load_png_file(sys_path(p, sizeof(p), "gfx/font.png"), &tex_font);
	rc |= gfx_load_png_file(sys_path(p, sizeof(p), "gfx/nebula.png"), &tex_nebula);
	rc |= gfx_load_png_file(sys_path(p, sizeof(p), "gfx/qr_donate.png"), &tex_qr[0]);
	rc |= gfx_load_png_file(sys_path(p, sizeof(p), "gfx/qr_links.png"), &tex_qr[1]);
	return rc;
}

/* ------------------------------------------------------------------ Farben */

u32 rgba_a(u32 c, float a)
{
	float al = (c & 0xff) * a;

	if (al < 0.0f) al = 0.0f;
	if (al > 255.0f) al = 255.0f;
	return (c & 0xffffff00u) | (u32)(al + 0.5f);
}

u32 rgba_mix(u32 a, u32 b, float t)
{
	u32 out = 0;
	int s;

	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;
	for (s = 0; s < 32; s += 8) {
		float x = (a >> s & 0xff), y = (b >> s & 0xff);
		out |= (u32)(x + (y - x) * t + 0.5f) << s;
	}
	return out;
}

u32 hsv_rgba(float h, float s, float v, float a)
{
	float r, g, b, f, p, q, tt;
	int i;

	h = h - floorf(h);
	i = (int)(h * 6.0f);
	f = h * 6.0f - i;
	p = v * (1 - s);
	q = v * (1 - f * s);
	tt = v * (1 - (1 - f) * s);
	switch (i % 6) {
	case 0: r = v; g = tt; b = p; break;
	case 1: r = q; g = v; b = p; break;
	case 2: r = p; g = v; b = tt; break;
	case 3: r = p; g = q; b = v; break;
	case 4: r = tt; g = p; b = v; break;
	default: r = v; g = p; b = q; break;
	}
	return (u32)(r * 255) << 24 | (u32)(g * 255) << 16 | (u32)(b * 255) << 8 | (u32)(a * 255);
}

u32 level_color(int level, float t)
{
	if (level >= TOP_LEVEL)
		return hsv_rgba(t * 0.25f, 0.55f, 1.0f, 1.0f);
	if (level < 0)
		level = 0;
	return g_level_col[level];
}

/* ------------------------------------------------------------------ Sprites */

void spr(int id, float cx, float cy, float w, float h, float angle, u32 rgba)
{
	const atlas_rect *r = &atlas_rects[id];

	gfx_draw_in(&tex_atlas, r->x, r->y, r->w, r->h, r->x, r->y, r->w, r->h, cx - w * 0.5f, cy - h * 0.5f, w, h, angle, rgba,
		    GFX_LINEAR);
}

void spr_part(int id, float u0, float v0, float u1, float v1, float x, float y, float w, float h, u32 rgba)
{
	const atlas_rect *r = &atlas_rects[id];

	gfx_draw_in(&tex_atlas, r->x, r->y, r->w, r->h, r->x + u0 * r->w, r->y + v0 * r->h, (u1 - u0) * r->w, (v1 - v0) * r->h,
		    x, y, w, h, 0.0f, rgba, GFX_LINEAR);
}

static void nine(int id, float x, float y, float w, float h, u32 rgba)
{
	const float cu = 36.0f / 128.0f;   /* Ecke im Teilbild */
	float c = 30.0f;

	if (w < 2 * c) c = w * 0.5f;
	if (h < 2 * c) c = h * 0.5f;
	spr_part(id, 0, 0, cu, cu, x, y, c, c, rgba);
	spr_part(id, cu, 0, 1 - cu, cu, x + c, y, w - 2 * c, c, rgba);
	spr_part(id, 1 - cu, 0, 1, cu, x + w - c, y, c, c, rgba);
	spr_part(id, 0, cu, cu, 1 - cu, x, y + c, c, h - 2 * c, rgba);
	spr_part(id, cu, cu, 1 - cu, 1 - cu, x + c, y + c, w - 2 * c, h - 2 * c, rgba);
	spr_part(id, 1 - cu, cu, 1, 1 - cu, x + w - c, y + c, c, h - 2 * c, rgba);
	spr_part(id, 0, 1 - cu, cu, 1, x, y + h - c, c, c, rgba);
	spr_part(id, cu, 1 - cu, 1 - cu, 1, x + c, y + h - c, w - 2 * c, c, rgba);
	spr_part(id, 1 - cu, 1 - cu, 1, 1, x + w - c, y + h - c, c, c, rgba);
}

void panel(float x, float y, float w, float h, u32 rgba)
{
	nine(A_PANEL, x, y, w, h, rgba);
}

void panel_edge(float x, float y, float w, float h, u32 rgba)
{
	nine(A_PANEL_EDGE, x, y, w, h, rgba);
}

void neon_line(float x0, float y0, float x1, float y1, float width, u32 glow, u32 core)
{
	float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);
	float mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f;

	if (len < 0.5f)
		return;
	spr(A_LINE_GLOW, mx, my, len, width, a, glow);
	spr(A_DOT, x0, y0, width * 0.75f, width * 0.75f, 0, rgba_a(glow, 0.5f));
	spr(A_DOT, x1, y1, width * 0.75f, width * 0.75f, 0, rgba_a(glow, 0.5f));
	if (core & 0xff)
		spr(A_LINE_CORE, mx, my, len + width * 0.08f, width * 0.16f, a, core);
}

/* ------------------------------------------------------------------ Schrift */

static const font_glyph *glyph(unsigned cp)
{
	int lo = 0, hi = FONT_GLYPHS - 1;

	while (lo <= hi) {
		int m = (lo + hi) / 2;

		if (font_glyphs[m].cp == cp)
			return &font_glyphs[m];
		if (font_glyphs[m].cp < cp)
			lo = m + 1;
		else
			hi = m - 1;
	}
	return cp != '?' ? glyph('?') : NULL;
}

static unsigned utf8_next(const char **s)
{
	const unsigned char *p = (const unsigned char *)*s;
	unsigned cp = p[0];
	int n, i;

	if (cp < 0x80) { *s += 1; return cp; }
	if ((cp & 0xe0) == 0xc0) { n = 1; cp &= 0x1f; }
	else if ((cp & 0xf0) == 0xe0) { n = 2; cp &= 0x0f; }
	else if ((cp & 0xf8) == 0xf0) { n = 3; cp &= 0x07; }
	else { *s += 1; return '?'; }
	for (i = 1; i <= n; i++) {
		if ((p[i] & 0xc0) != 0x80) { *s += i; return '?'; }
		cp = (cp << 6) | (p[i] & 0x3f);
	}
	*s += n + 1;
	return cp;
}

float text_width(float size, const char *s)
{
	float w = 0.0f, best = 0.0f, k = size / FONT_PX;

	while (s && *s) {
		unsigned cp = utf8_next(&s);
		const font_glyph *g;

		if (cp == '\n') {
			if (w > best) best = w;
			w = 0.0f;
			continue;
		}
		g = glyph(cp);
		if (g)
			w += g->adv * k;
	}
	return w > best ? w : best;
}

float fit_size(float size, float maxw, const char *s)
{
	float w = text_width(size, s);

	return maxw > 0.0f && w > maxw ? size * maxw / w : size;
}

void draw_qr(int which, float cx, float cy, float size, float alpha)
{
	if (which < 0 || which > 1)
		return;
	gfx_draw_simple(&tex_qr[which], cx - size * 0.5f, cy - size * 0.5f, size, size, rgba_a(0xFFFFFFFF, alpha), 0);
}

static void text_pass(float x, float y, float size, const char *s, u32 rgba, int align, int glow_layer)
{
	float k = size / FONT_PX, x0 = x, line_h = (FONT_ASC + FONT_DESC) * k * 1.05f;
	const char *line = s;

	while (line && *line) {
		const char *p = line;
		float w = 0.0f, pen;

		/* Breite dieser Zeile */
		while (*p && *p != '\n') {
			const font_glyph *g = glyph(utf8_next(&p));
			if (g) w += g->adv * k;
		}
		pen = align == ALIGN_C ? x0 - w * 0.5f : align == ALIGN_R ? x0 - w : x0;
		p = line;
		while (*p && *p != '\n') {
			const font_glyph *g = glyph(utf8_next(&p));

			if (!g)
				continue;
			if (g->w > 0)
				gfx_draw(&tex_font, g->x, g->y + (glow_layer ? FONT_GLOW_DY : 0), g->w, g->h, pen + g->xo * k, y + g->yo * k,
					 g->w * k, g->h * k, 0.0f, rgba, GFX_LINEAR);
			pen += g->adv * k;
		}
		line = *p == '\n' ? p + 1 : p;
		y += line_h;
	}
}

void text(float x, float y, float size, const char *s, u32 rgba, int align)
{
	/* leichter Schatten fuer Lesbarkeit */
	text_pass(x + size * 0.04f, y + size * 0.05f, size, s, rgba_a(0x00000000u | 0x90u, (rgba & 0xff) / 255.0f), align, 0);
	text_pass(x, y, size, s, rgba, align, 0);
}

void text_glow(float x, float y, float size, const char *s, u32 core, u32 glow, int align)
{
	gfx_blend(GFX_BLEND_ADD);
	text_pass(x, y, size, s, glow, align, 1);
	gfx_blend(GFX_BLEND_ALPHA);
	text_pass(x, y, size, s, core, align, 0);
}

void text_wave(float x, float y, float size, const char *s, float t, int align)
{
	float k = size / FONT_PX, w = text_width(size, s), pen;
	const char *p;
	int i, pass;

	pen = align == ALIGN_C ? x - w * 0.5f : align == ALIGN_R ? x - w : x;
	for (pass = 0; pass < 2; pass++) {
		float px = pen;

		gfx_blend(pass == 0 ? GFX_BLEND_ADD : GFX_BLEND_ALPHA);
		p = s;
		i = 0;
		while (*p) {
			const font_glyph *g = glyph(utf8_next(&p));
			float dy = sinf(t * 3.2f + i * 0.55f) * size * 0.08f;
			u32 col = hsv_rgba(t * 0.08f + i * 0.07f, 0.65f, 1.0f, 1.0f);

			if (!g)
				continue;
			if (g->w > 0) {
				if (pass == 0) {
					gfx_draw(&tex_font, g->x, g->y + FONT_GLOW_DY, g->w, g->h, px + g->xo * k - size * 0.04f,
						 y + dy + g->yo * k - size * 0.04f, g->w * k * 1.08f, g->h * k * 1.08f, 0.0f, col, GFX_LINEAR);
				} else {
					gfx_draw(&tex_font, g->x, g->y, g->w, g->h, px + g->xo * k + size * 0.035f, y + dy + g->yo * k + size * 0.05f,
						 g->w * k, g->h * k, 0.0f, 0x10061Cc0, GFX_LINEAR);
					gfx_draw(&tex_font, g->x, g->y, g->w, g->h, px + g->xo * k, y + dy + g->yo * k, g->w * k, g->h * k, 0.0f,
						 rgba_mix(0xFFFFFFFF, col, 0.25f), GFX_LINEAR);
				}
			}
			px += g->adv * k;
			i++;
		}
	}
	gfx_blend(GFX_BLEND_ALPHA);
}

/* ------------------------------------------------------------------ Kugeln */

void ball_look_from(ball_look *o, const ball *b, const game *g, float t, int danger)
{
	(void)t;
	o->x = b->x;
	o->y = b->y;
	o->r = b->r;
	o->level = b->level;
	o->angle = b->angle;
	o->squash = b->squash;
	o->sq_ux = b->sq_ux;
	o->sq_uy = b->sq_uy;
	o->vx = b->vx;
	o->vy = b->vy;
	o->id = (float)b->id;
	o->txx = b->txx;
	o->txy = b->txy;
	o->tyy = b->tyy;
	o->shx = b->shx;
	o->shy = b->shy;
	if (g->state == GS_PLAY) {
		o->look_x = g->aim_x;
		o->look_y = g->drop_y;
	} else {
		o->look_x = g->cx;
		o->look_y = g->rim_y - 400.0f;
	}
	o->blink = b->blink < 0.0f;
	o->alpha = 1.0f;
	if (b->happy > 0.0f)
		o->mood = 1;
	else if (danger && b->y - b->r < g->danger_y + 160.0f)
		o->mood = 3;
	else if (b->impact > 0.0f || b->vy > 650.0f || (b->from_drop && b->age < 0.25f))
		o->mood = 2;
	else
		o->mood = 0;
	if (g->state == GS_OVER)
		o->mood = 3;
}

void draw_ball_glow(const ball_look *b, float t, float strength)
{
	u32 c = level_color(b->level, t + b->x * 0.001f);
	float pulse = 0.85f + 0.15f * sinf(t * 2.6f + b->x * 0.01f + b->level);
	float s = b->r * 2.0f * (b->level >= 8 ? 2.6f : 2.25f) * (1.0f + 0.25f * fabsf(b->squash));

	spr(A_GLOW, b->x, b->y, s, s, 0.0f, rgba_a(c, 0.55f * pulse * strength * b->alpha));
}

/* --- 2x2-Matrizen fuer das Verformen ---------------------------------- */

/* Stauchen um a entlang u (Laenge 1): entlang u Faktor 1-a, quer dazu 1+a (Flaeche bleibt fast gleich) */
static void mat_axis(float *m, float ux, float uy, float a)
{
	m[0] = 1.0f + a - 2.0f * a * ux * ux;
	m[1] = -2.0f * a * ux * uy;
	m[2] = m[1];
	m[3] = 1.0f + a - 2.0f * a * uy * uy;
}

static void mat_mul(float *o, const float *a, const float *b)
{
	float r[4];

	r[0] = a[0] * b[0] + a[1] * b[2];
	r[1] = a[0] * b[1] + a[1] * b[3];
	r[2] = a[2] * b[0] + a[3] * b[2];
	r[3] = a[2] * b[1] + a[3] * b[3];
	memcpy(o, r, sizeof(r));
}

static void mat_rot(float *m, float a)
{
	float c = cosf(a), s = sinf(a);

	m[0] = c; m[1] = -s;
	m[2] = s; m[3] = c;
}

static void spr_affine(int id, float cx, float cy, float w, float h, const float *m, u32 rgba)
{
	const atlas_rect *r = &atlas_rects[id];

	gfx_draw_affine(&tex_atlas, r->x, r->y, r->w, r->h, r->x, r->y, r->w, r->h, cx, cy, w * 0.5f, h * 0.5f, m, rgba, GFX_LINEAR);
}

void draw_ball(const ball_look *b, float t)
{
	float r = b->r, M[4], A[4], R[4], MR[4], S[4];
	float cx = b->x, cy = b->y, size = r * 2.03f;
	float tilt = 0.32f * sinf(b->angle);
	float sp = sqrtf(b->vx * b->vx + b->vy * b->vy);
	float ux = b->sq_ux, uy = b->sq_uy, ul = sqrtf(ux * ux + uy * uy);
	u32 col = level_color(b->level, t + b->x * 0.001f);
	u32 white = rgba_a(0xFFFFFFFF, b->alpha);
	int i, mouth;

	/* Stauchen nach Stoessen (wabbelt), Strecken im Flug, leichtes Atmen */
	if (ul < 0.5f) { ux = 0.0f; uy = 1.0f; } else { ux /= ul; uy /= ul; }
	mat_axis(M, ux, uy, b->squash);
	if (sp > 250.0f) {
		float st = (sp - 300.0f) / 6500.0f;
		if (st > 0.12f) st = 0.12f;
		mat_axis(A, b->vx / sp, b->vy / sp, -st);
		mat_mul(M, M, A);
	}
	/* Druck im Liegen: entlang der Kontakte platt, quer dazu breiter (Flaeche bleibt) */
	{
		const float c = 0.08f;
		float dxx = 0.5f * (b->txx - b->tyy), dxy = b->txy, m = c * sqrtf(dxx * dxx + dxy * dxy), f = 1.0f;

		if (m > 0.17f)
			f = 0.17f / m;
		A[0] = 1.0f - c * f * dxx;
		A[1] = -c * f * dxy;
		A[2] = A[1];
		A[3] = 1.0f + c * f * dxx;
		mat_mul(M, M, A);
		/* die Kugel sinkt zur tragenden Seite, statt ueber dem Boden zu schweben */
		cx += b->shx * r * c * f * 0.5f;
		cy += b->shy * r * c * f * 0.5f;
	}
	mat_axis(A, 0.0f, 1.0f, 0.016f * sinf(t * 2.4f + b->id * 1.7f));
	mat_mul(M, M, A);
	/* gestaucht: Mitte rueckt zur Beruehrstelle, die Kugel bleibt dort "kleben" */
	if (b->squash > 0.0f) {
		cx += ux * r * b->squash * 0.85f;
		cy += uy * r * b->squash * 0.85f;
	}
	mat_rot(R, tilt);
	mat_mul(MR, M, R);

#define FACE(dx, dy, ox, oy) do { float _x = (dx) * r, _y = (dy) * r, _rx = _x * R[0] + _y * R[1], _ry = _x * R[2] + _y * R[3]; \
	ox = cx + M[0] * _rx + M[1] * _ry; oy = cy + M[2] * _rx + M[3] * _ry; } while (0)

	if (b->level >= TOP_LEVEL) {
		float RB[4], MB[4];
		mat_rot(RB, t * 0.6f);
		mat_mul(MB, M, RB);
		spr_affine(A_RAINBOW, cx, cy, size, size, MB, white);
	} else {
		spr_affine(A_BODY, cx, cy, size, size, M, rgba_a(col, b->alpha));
	}
	spr_affine(A_SHINE, cx, cy, size, size, M, rgba_a(0xFFFFFFFF, b->alpha * (b->level == 8 ? 0.6f : 0.9f)));

	/* Augen; die Pupillen schwingen der Bewegung etwas hinterher */
	for (i = -1; i <= 1; i += 2) {
		float ex, ey, er = r * 0.3f;

		FACE(i * 0.34f, -0.12f, ex, ey);
		if (b->blink) {
			float L[4];
			S[0] = 1.0f; S[1] = 0.0f; S[2] = 0.0f; S[3] = 0.17f;
			mat_mul(L, MR, S);
			spr_affine(A_EYE, ex, ey + er * 0.2f, er * 2.0f, er * 2.0f, L, rgba_a(0x140E1CFF, b->alpha));
		} else {
			float lx = b->look_x - ex, ly = b->look_y - ey, l = sqrtf(lx * lx + ly * ly) + 1e-3f;
			float pr = r * 0.16f, off = r * 0.11f;
			float px = lx / l * off - b->vx * r * 0.00004f, py = ly / l * off - b->vy * r * 0.00004f;
			float pl = sqrtf(px * px + py * py);

			if (pl > r * 0.13f) {
				px *= r * 0.13f / pl;
				py *= r * 0.13f / pl;
			}
			spr_affine(A_EYE, ex, ey, er * 2.0f, er * 2.0f, M, white);
			spr_affine(A_PUPIL, ex + M[0] * px + M[1] * py, ey + M[2] * px + M[3] * py, pr * 2.0f, pr * 2.0f, M, white);
		}
	}
	/* Mund */
	switch (b->mood) {
	case 1: mouth = A_MOUTH_GRIN; break;
	case 2: mouth = A_MOUTH_OH; break;
	case 3: mouth = A_MOUTH_WORRY; break;
	default: mouth = (b->level == 2 || b->level == 8) ? A_MOUTH_CAT : A_MOUTH_SMILE; break;
	}
	{
		float mx, my;
		float mw = r * (b->mood == 1 ? 0.62f : 0.5f), mh = mw * 0.625f;

		FACE(0.0f, b->mood == 1 ? 0.36f : 0.32f, mx, my);
		spr_affine(mouth, mx, my, mw, mh, MR, white);
		if (b->mood == 1 || b->level == 3 || b->level == 8) {
			for (i = -1; i <= 1; i += 2) {
				float bx, by;
				FACE(i * 0.55f, 0.2f, bx, by);
				spr_affine(A_BLUSH, bx, by, r * 0.34f, r * 0.17f, MR, rgba_a(0xFFFFFFFF, b->alpha * 0.75f));
			}
		}
	}
#undef FACE
}

/* ------------------------------------------------------------------ Hintergrund */

#define STARS 110
static float star_x[STARS], star_y[STARS], star_s[STARS], star_f[STARS], star_p[STARS];
static int stars_ready;

static void stars_init(void)
{
	u32 x = 12345u;
	int i;

	for (i = 0; i < STARS; i++) {
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		star_x[i] = (x % 19200) / 10.0f;
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		star_y[i] = (x % 10800) / 10.0f;
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		star_s[i] = 10.0f + (x % 300) / 10.0f;
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		star_f[i] = 0.6f + (x % 200) / 100.0f;
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		star_p[i] = (x % 628) / 100.0f;
	}
	stars_ready = 1;
}

void draw_background(float t, float bright)
{
	int i;
	float off;

	if (!stars_ready)
		stars_init();
	gfx_rect_gradient(0, 0, GFX_W, GFX_H, 0x060A1CFF, 0x140A2CFF);
	gfx_blend(GFX_BLEND_ADD);
	{
		float dx = sinf(t * 0.05f) * 40.0f, dy = cosf(t * 0.04f) * 25.0f;
		gfx_draw_simple(&tex_nebula, -60 + dx, -40 + dy, GFX_W + 120, GFX_H + 80, rgba_a(0xFFFFFFFF, 0.75f * bright), GFX_LINEAR);
	}
	/* Gitter, laeuft langsam nach oben */
	off = fmodf(t * 14.0f, 64.0f);
	for (i = 0; i <= 30; i++)
		gfx_rect(i * 64.0f, 0, 2, GFX_H, rgba_a(0x4C8CFFFF, 0.08f * bright));
	for (i = 0; i <= 18; i++)
		gfx_rect(0, i * 64.0f - off, GFX_W, 2, rgba_a(0x4C8CFFFF, 0.08f * bright));
	/* Sterne */
	for (i = 0; i < STARS; i++) {
		float k = sinf(t * star_f[i] + star_p[i]);
		float a = 0.15f + 0.85f * (k > 0 ? k * k * k * k : 0.0f);
		u32 c = (i % 3 == 0) ? 0x9FE8FFFF : (i % 3 == 1) ? 0xFFFFFFFF : 0xE6B8FFFF;

		spr(A_SPARK, star_x[i], star_y[i], star_s[i], star_s[i], t * 0.3f * (i % 2 ? 1 : -1), rgba_a(c, a * bright));
	}
	gfx_blend(GFX_BLEND_ALPHA);
}

/* ------------------------------------------------------------------ Tasten */

float button_hint(float x, float y, int btn, const char *label, float size, u32 rgba)
{
	static const int ids[] = { A_BTN_CROSS, A_BTN_CIRCLE, A_BTN_SQUARE, A_BTN_TRIANGLE, A_BTN_START, A_BTN_SELECT, A_BTN_R1,
				   A_BTN_L1, A_BTN_STICK, A_BTN_DPAD };
	const atlas_rect *r = &atlas_rects[ids[btn]];
	float h = size * 1.25f, w = h * r->w / r->h;

	spr(ids[btn], x + w * 0.5f, y + size * 0.55f, w, h, 0.0f, rgba_a(0xFFFFFFFF, (rgba & 0xff) / 255.0f));
	if (label && *label) {
		text(x + w + size * 0.3f, y, size, label, rgba, ALIGN_L);
		return w + size * 0.3f + text_width(size, label);
	}
	return w;
}
