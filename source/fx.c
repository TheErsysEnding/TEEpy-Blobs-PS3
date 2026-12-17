/* TEEpy Blobs - Effekte (siehe fx.h) */
#include <math.h>
#include <string.h>

#include "draw.h"
#include "fx.h"
#include "platform/gfx.h"

#define MAX_PARTS 900
#define MAX_RINGS 24
#define MAX_TEXTS 24

typedef struct {
	float x, y, vx, vy, life, max, size, rot, vrot;
	u32 col;
	u8 kind;   /* 0 Funke (Stern), 1 Punkt */
} part;

typedef struct { float x, y, r0, r1, t, dur; u32 col; } fring;
typedef struct { float x, y, t; float size; u32 col; int tag; char s[24]; } ftext;

static part parts[MAX_PARTS];
static int nparts;
static fring rings[MAX_RINGS];
static ftext texts[MAX_TEXTS];
static float shake, shake_t, flash_a;
static u32 flash_col = 0xFFFFFFFF;
static int shake_on = 1;
static u32 rng = 777u;

static float rnd(void)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (rng >> 8) * (1.0f / 16777216.0f);
}

void fx_reset(void)
{
	nparts = 0;
	memset(rings, 0, sizeof(rings));
	memset(texts, 0, sizeof(texts));
	shake = flash_a = 0.0f;
}

int fx_count(void)
{
	return nparts;
}

static part *add_part(void)
{
	if (nparts >= MAX_PARTS) {
		/* aeltesten ueberschreiben (am wenigsten Restleben) */
		int i, best = 0;
		for (i = 1; i < 64; i++)
			if (parts[i].life < parts[best].life)
				best = i;
		return &parts[best];
	}
	return &parts[nparts++];
}

void fx_burst(float x, float y, u32 col, int count, float speed, float size)
{
	int i;

	for (i = 0; i < count; i++) {
		part *p = add_part();
		float a = rnd() * 6.2831853f, v = speed * (0.35f + rnd() * 0.85f);

		p->x = x;
		p->y = y;
		p->vx = cosf(a) * v;
		p->vy = sinf(a) * v - speed * 0.25f;
		p->max = p->life = 0.45f + rnd() * 0.6f;
		p->size = size * (0.5f + rnd() * 0.9f);
		p->rot = rnd() * 6.28f;
		p->vrot = (rnd() - 0.5f) * 8.0f;
		p->col = rgba_mix(col, 0xFFFFFFFF, rnd() * 0.45f);
		p->kind = (i % 3 == 0) ? 1 : 0;
	}
}

void fx_spark(float x, float y, u32 col, float size, float life)
{
	part *p = add_part();

	p->x = x;
	p->y = y;
	p->vx = (rnd() - 0.5f) * 30.0f;
	p->vy = -20.0f - rnd() * 40.0f;
	p->max = p->life = life;
	p->size = size;
	p->rot = rnd() * 6.28f;
	p->vrot = (rnd() - 0.5f) * 2.0f;
	p->col = col;
	p->kind = 0;
}

void fx_ring(float x, float y, float r0, float r1, u32 col, float dur)
{
	int i, best = 0;

	for (i = 0; i < MAX_RINGS; i++) {
		if (rings[i].t >= rings[i].dur) { best = i; break; }
		if (rings[i].t / rings[i].dur > rings[best].t / rings[best].dur) best = i;
	}
	rings[best].x = x;
	rings[best].y = y;
	rings[best].r0 = r0;
	rings[best].r1 = r1;
	rings[best].t = 0.0f;
	rings[best].dur = dur;
	rings[best].col = col;
}

void fx_text(float x, float y, const char *s, u32 col, float size)
{
	fx_text_tag(x, y, s, col, size, 0);
}

void fx_text_tag(float x, float y, const char *s, u32 col, float size, int tag)
{
	int i, best = -1;

	if (tag > 0)
		for (i = 0; i < MAX_TEXTS; i++)
			if (texts[i].t > 0.0f && texts[i].tag == tag)
				best = i;
	for (i = 0; best < 0 && i < MAX_TEXTS; i++)
		if (texts[i].t <= 0.0f)
			best = i;
	if (best < 0)
		for (best = 0, i = 1; i < MAX_TEXTS; i++)
			if (texts[i].t < texts[best].t)
				best = i;
	texts[best].tag = tag;
	texts[best].x = x;
	texts[best].y = y;
	texts[best].t = 1.3f;
	texts[best].size = size;
	texts[best].col = col;
	strncpy(texts[best].s, s, sizeof(texts[best].s) - 1);
	texts[best].s[sizeof(texts[best].s) - 1] = 0;
}

void fx_shake(float amount)
{
	if (shake_on && amount > shake)
		shake = amount;
}

void fx_shake_enable(int on)
{
	shake_on = on;
	if (!on)
		shake = 0.0f;
}

void fx_flash(u32 col, float alpha)
{
	flash_col = col;
	if (alpha > flash_a)
		flash_a = alpha;
}

void fx_offset(float *dx, float *dy)
{
	if (shake > 0.2f) {
		*dx = sinf(shake_t * 63.0f) * shake;
		*dy = cosf(shake_t * 51.0f) * shake * 0.7f;
	} else {
		*dx = *dy = 0.0f;
	}
}

void fx_update(float dt)
{
	int i;

	shake_t += dt;
	shake *= expf(-dt * 7.0f);
	flash_a -= dt * 2.2f;
	if (flash_a < 0.0f)
		flash_a = 0.0f;
	for (i = 0; i < nparts;) {
		part *p = &parts[i];

		p->life -= dt;
		if (p->life <= 0.0f) {
			parts[i] = parts[--nparts];
			continue;
		}
		p->vy += 520.0f * dt;
		p->vx *= 1.0f - 1.6f * dt;
		p->vy *= 1.0f - 1.6f * dt;
		p->x += p->vx * dt;
		p->y += p->vy * dt;
		p->rot += p->vrot * dt;
		i++;
	}
	for (i = 0; i < MAX_RINGS; i++)
		if (rings[i].t < rings[i].dur)
			rings[i].t += dt;
	for (i = 0; i < MAX_TEXTS; i++)
		if (texts[i].t > 0.0f)
			texts[i].t -= dt;
}

void fx_draw(void)
{
	int i;

	gfx_blend(GFX_BLEND_ADD);
	for (i = 0; i < MAX_RINGS; i++) {
		fring *r = &rings[i];
		float k, rad;

		if (r->t >= r->dur)
			continue;
		k = r->t / r->dur;
		rad = r->r0 + (r->r1 - r->r0) * (1.0f - (1.0f - k) * (1.0f - k));
		spr(A_RING, r->x, r->y, rad * 2.3f, rad * 2.3f, 0.0f, rgba_a(r->col, (1.0f - k) * 0.9f));
	}
	for (i = 0; i < nparts; i++) {
		part *p = &parts[i];
		float k = p->life / p->max, s = p->size * (0.4f + 0.6f * k);
		u32 c = rgba_a(p->col, k > 0.7f ? 1.0f : k / 0.7f);

		if (p->kind == 0)
			spr(A_SPARK, p->x, p->y, s * 2.0f, s * 2.0f, p->rot, c);
		else
			spr(A_DOT, p->x, p->y, s, s, 0.0f, c);
	}
	gfx_blend(GFX_BLEND_ALPHA);
}

void fx_draw_texts(void)
{
	int i;

	for (i = 0; i < MAX_TEXTS; i++) {
		ftext *t = &texts[i];
		float k, a, s, y;

		if (t->t <= 0.0f)
			continue;
		k = 1.0f - t->t / 1.3f;
		a = k < 0.7f ? 1.0f : (1.0f - k) / 0.3f;
		s = t->size * (k < 0.12f ? 0.6f + k / 0.12f * 0.5f : 1.1f - (k - 0.12f) * 0.12f);
		y = t->y - 30.0f - k * 90.0f;
		text_glow(t->x, y - s * 0.5f, s, t->s, rgba_a(0xFFFFFFFF, a), rgba_a(t->col, a), ALIGN_C);
	}
}

void fx_draw_flash(void)
{
	if (flash_a > 0.0f) {
		gfx_blend(GFX_BLEND_ADD);
		gfx_rect(-40, -40, GFX_W + 80, GFX_H + 80, rgba_a(flash_col, flash_a));
		gfx_blend(GFX_BLEND_ALPHA);
	}
}
