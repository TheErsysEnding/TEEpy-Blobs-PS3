/* TEEpy Blobs - Spiel-Kern (siehe game.h).
 *
 * Physik: je Bild SUBSTEPS Teilschritte; je Teilschritt Schwerkraft, Bewegung,
 * dann ITERS Durchgaenge Kollisionen (Kugel-Kugel mit Impuls und Lagekorrektur,
 * Kugel-Wand als Halbebenen, Kugel-Stift). Waende sind Halbebenen: eine Kugel
 * kann nie durch eine Wand "durchrutschen", auch nicht beim schnellen Wachsen.
 * Zwei beruehrende Kugeln gleicher Stufe verschmelzen zur naechsten Stufe. */
#include <math.h>
#include <string.h>

#include "game.h"

#define SUBSTEPS     8
#define ITERS        3
/* gleiche Stufen verschmelzen schon bei so viel Abstand (gezeichnet sind die Kugeln 1,5 % groesser) */
#define MERGE_SLOP(rr) (2.0f + 0.025f * (rr))
#define GRAVITY      2600.0f
#define RESTITUTION  0.05f      /* sofortiger Anteil beim Aufprall: fast keiner (Wackelpudding schluckt den Stoss) */
#define WALL_REST    0.06f
/* Federn (natuerlich): der Abprall waechst weich mit der Aufprallstaerke (BOUNCE_LO..BOUNCE_HI px/s) und haengt
   von der Groesse ab - kleine, leichte Kugeln huepfen deutlich, grosse schwere landen eher dumpf */
#define BOUNCE_LO    150.0f
#define BOUNCE_HI    700.0f
/* Gesamt-Abprall (der Teil ueber RESTITUTION kommt verzoegert, siehe store_rebound) */
#define BALL_BOUNCE(rmin) (0.5f - 0.0014f * (rmin))    /* L0 auf etwas Grossem 0,46, zwei Regenbogen 0,22 */
#define WALL_BOUNCE(r)    (0.42f - 0.0013f * (r))
#define PEG_BOUNCE(r)     (0.55f - 0.001f * (r))
#define MERGE_PUSH   380.0f     /* Schubs fuer die Nachbarn einer neuen Kugel */
#define FRICTION     0.08f
#define AIR_DRAG     0.35f      /* je s */
#define AIM_SPEED    1150.0f    /* px/s bei vollem Ausschlag */
#define DROP_COOLDOWN 0.42f
#define DROP_VY      260.0f
#define DANGER_MIN_AGE 1.6f
#define DANGER_WARN  0.5f
#define DANGER_OVER  3.2f
#define COMBO_TIME   1.35f
#define MEGA_POINTS  3000
#define CHARGE_MAX   3

const float g_radius[LEVELS] = { 30, 40, 52, 64, 78, 94, 112, 132, 154, 176, 200 };
const int g_merge_points[LEVELS] = { 0, 10, 25, 50, 90, 150, 240, 360, 520, 750, 1050 };

/*                    name                                   goal          tgt  time drops  s2     s3    top   bot   h    skew grav spawn pegs */
const stage_def g_endless_modes[ENDLESS_MODES] = {
	{ { "Normal", "Normal" },                                G_ENDLESS,     0,   0,   0,    0,     0,  860, 720, 720,   0, 1.0f, 4, 0, { { 0 } }, 0 },
	{ { "Leicht", "Easy" },                                  G_ENDLESS,     0,   0,   0,    0,     0,  980, 840, 740,   0, 1.0f, 3, 0, { { 0 } }, 0 },
	{ { "Eng", "Narrow" },                                   G_ENDLESS,     0,   0,   0,    0,     0,  680, 560, 600,   0, 1.0f, 4, 0, { { 0 } }, 0 },
	{ { "Ohne Limit", "No Limit" },                          G_ENDLESS,     0,   0,   0,    0,     0,  860, 720, 520,   0, 1.0f, 4, 0, { { 0 } }, 1 },
};
#define WALL_R 12.0f      /* Ohne Limit: Dicke der Wandstuecke (gezeichnete Neonlinie) */

const stage_def g_stages[STAGES] = {
	{ { "Erste Tropfen", "First Drops" },                    G_LEVEL,       5,   0,   0, 1200,  2200,  860, 720, 720,   0, 1.0f, 3, 0, { { 0 } } },
	{ { "Punktejagd", "Point Hunt" },                        G_SCORE,    4000,   0,   0,   60,    45,  860, 720, 720,   0, 1.0f, 4, 0, { { 0 } } },
	{ { "Schmaler Becher", "Narrow Cup" },                   G_LEVEL,       6,   0,   0, 2600,  4200,  640, 560, 760,   0, 1.0f, 3, 0, { { 0 } } },
	{ { "Mondschwerkraft", "Moon Gravity" },                 G_LEVEL,       7,   0,   0, 5000,  8000,  860, 720, 720,   0, 0.42f, 4, 0, { { 0 } } },
	{ { "Breite Schale", "Wide Bowl" },                      G_SCORE,    9000,   0,   0,   90,    70, 1080, 600, 560,   0, 1.0f, 4, 0, { { 0 } } },
	{ { "Hindernisse", "Bumpers" },                          G_LEVEL,       7,   0,   0, 5000,  8000,  860, 720, 720,   0, 1.0f, 4, 3,
	  { { -190, 250, 30 }, { 190, 250, 30 }, { 0, 420, 26 } } },
	{ { "Zeitdruck", "Rush Hour" },                          G_TIME_SCORE, 6000, 90,  0, 8000, 10500,  860, 720, 720,   0, 1.0f, 4, 0, { { 0 } } },
	{ { "Schiefe Welt", "Tilted World" },                    G_LEVEL,       8,   0,   0, 9000, 14000,  860, 640, 720, 170, 1.0f, 4, 0, { { 0 } } },
	{ { "Sparsam", "Thrifty" },                              G_DROPS_LEVEL, 8,   0,  70, 9000, 12000,  860, 720, 720,   0, 1.0f, 4, 0, { { 0 } } },
	{ { "Regenbogen", "Rainbow" },                           G_LEVEL,      10,   0,   0, 30000, 45000, 860, 720, 720,   0, 1.0f, 4, 0, { { 0 } } },
};

/* ----------------------------------------------------------------- Zufall */

uint32_t game_rand(game *g)
{
	uint32_t x = g->rng ? g->rng : 0x9E3779B9u;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	g->rng = x;
	return x;
}

/* Zufall nur fuer die Anzeige (Blinzeln): eigener Hash, damit Grafik nie den Spiel-Zufall (naechste Kugeln) verschiebt -
   sonst liefe ein geladenes Spiel anders weiter */
static float vis_rand(uint32_t k)
{
	k ^= k >> 16;
	k *= 0x7feb352du;
	k ^= k >> 15;
	k *= 0x846ca68bu;
	k ^= k >> 16;
	return (k >> 8) * (1.0f / 16777216.0f);
}

float game_randf(game *g)
{
	return (game_rand(g) >> 8) * (1.0f / 16777216.0f);
}

static int spawn_level(game *g)
{
	/* kleine Kugeln haeufiger */
	static const int w[5] = { 30, 27, 21, 13, 9 };
	int max = g->st->max_spawn, total = 0, i, r;

	if (max > 4)
		max = 4;
	for (i = 0; i <= max; i++)
		total += w[i];
	r = (int)(game_rand(g) % (uint32_t)total);
	for (i = 0; i <= max; i++) {
		if (r < w[i])
			return i;
		r -= w[i];
	}
	return 0;
}

/* ----------------------------------------------------------------- Aufbau */

static void set_plane(game *g, int i, float ax, float ay, float bx, float by, int right)
{
	float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy), nx, ny;

	if (right) {
		nx = dy / l;
		ny = -dx / l;
	} else {
		nx = -dy / l;
		ny = dx / l;
	}
	g->pl_nx[i] = nx;
	g->pl_ny[i] = ny;
	g->pl_d[i] = nx * ax + ny * ay;
}

void game_init(game *g, int stage, uint32_t seed)
{
	int mode = stage < 0 && stage >= ENDLESS_STAGE(ENDLESS_MODES - 1) ? ENDLESS_MODE(stage) : EM_NORMAL;
	const stage_def *st = stage >= 0 && stage < STAGES ? &g_stages[stage] : &g_endless_modes[mode];
	int i;

	memset(g, 0, sizeof(*g));
	g->st = st;
	g->stage = stage >= 0 && stage < STAGES ? stage : ENDLESS_STAGE(mode);
	g->rng = seed ? seed : 1u;
	g->cx = 960.0f;
	g->floor_y = 1028.0f;
	g->rim_y = g->floor_y - st->height;
	g->danger_y = g->rim_y + 6.0f;
	g->drop_y = g->rim_y - 118.0f;
	if (g->drop_y < 150.0f)
		g->drop_y = 150.0f;
	g->nolimit = st->nolimit;
	if (g->nolimit) {
		/* keine rote Linie; die Kugel kommt ganz oben, gebaut wird bis an den oberen Bildrand */
		g->danger_y = -100000.0f;
		g->drop_y = 118.0f;
	}
	g->lt_x = g->cx - st->top_w * 0.5f;
	g->rt_x = g->cx + st->top_w * 0.5f;
	g->lb_x = g->cx + st->skew - st->bot_w * 0.5f;
	g->rb_x = g->cx + st->skew + st->bot_w * 0.5f;
	g->grav = GRAVITY * st->gravity;
	/* Boden: Normale nach oben */
	g->pl_nx[0] = 0.0f;
	g->pl_ny[0] = -1.0f;
	g->pl_d[0] = -g->floor_y;
	set_plane(g, 1, g->lb_x, g->floor_y, g->lt_x, g->rim_y, 0);
	set_plane(g, 2, g->rb_x, g->floor_y, g->rt_x, g->rim_y, 1);
	{
		const float o = 12.0f;   /* Wandstuecke auf der gezeichneten Neonlinie (draw_bucket) */
		float s[3][4] = {
			{ g->lb_x - o, g->floor_y + o, g->lt_x - o, g->rim_y - 14.0f },
			{ g->lb_x - o, g->floor_y + o, g->rb_x + o, g->floor_y + o },
			{ g->rb_x + o, g->floor_y + o, g->rt_x + o, g->rim_y - 14.0f } };
		memcpy(g->seg, s, sizeof(s));
	}
	g->npegs = st->npegs;
	for (i = 0; i < st->npegs; i++) {
		g->pegs[i].x = g->cx + st->pegs[i].x;
		g->pegs[i].y = g->floor_y - st->pegs[i].y;
		g->pegs[i].r = st->pegs[i].r;
	}
	g->aim_x = g->cx;
	g->cur = spawn_level(g);
	g->next = spawn_level(g);
	g->cur_pop = 1.0f;
	g->charges[PW_SWAP] = 2;
	g->charges[PW_BOLT] = 1;
	g->charges[PW_QUAKE] = 1;
	g->state = GS_PLAY;
	g->best_level = -1;
	g->last_drop_t = -10.0f;
	g->bot_x = g->cx;
}

static void emit(game *g, int type, float x, float y, int level, int value)
{
	game_event *e;

	if (g->nev >= MAX_EVENTS)
		return;
	e = &g->ev[g->nev++];
	e->type = type;
	e->x = x;
	e->y = y;
	e->level = level;
	e->value = value;
}

static ball *new_ball(game *g, float x, float y, int level)
{
	int i;

	for (i = 0; i < MAX_BALLS; i++) {
		ball *b = &g->balls[i];

		if (!b->alive) {
			memset(b, 0, sizeof(*b));
			b->alive = 1;
			b->x = x;
			b->y = y;
			b->level = level;
			b->r = b->r_target = g_radius[level];
			b->id = ++g->next_id;
			b->blink = 1.0f + vis_rand((uint32_t)b->id * 7u + 1u) * 4.0f;
			b->sq_uy = 1.0f;
			return b;
		}
	}
	return NULL;
}

int game_ball_count(const game *g)
{
	int i, n = 0;

	for (i = 0; i < MAX_BALLS; i++)
		n += g->balls[i].alive;
	return n;
}

/* Grenzen der gehaltenen Kugel (Becherrand) */
static void aim_limits(const game *g, float r, float *lo, float *hi)
{
	*lo = g->lt_x + r + 2.0f;
	*hi = g->rt_x - r - 2.0f;
	if (*lo > *hi)
		*lo = *hi = (g->lt_x + g->rt_x) * 0.5f;
}

/* ----------------------------------------------------------------- Physik */

static void contact_spin(ball *b, float tvx, float tvy, float nx, float ny)
{
	/* Tangentialgeschwindigkeit -> Drehung (nur Anzeige) */
	float vt = tvx * -ny + tvy * nx;
	float target = -vt / b->r;

	b->spin += (target - b->spin) * 0.15f;
}

/* Federkonstante des Wabbelns: kleine Kugeln zittern schnell (~6 Hz), grosse schwabbeln langsamer (~2,5 Hz) */
static float jelly_k(const ball *b)
{
	float k = 700.0f * 60.0f / (b->r_target + 1.0f);

	if (k < 240.0f) k = 240.0f;
	if (k > 1500.0f) k = 1500.0f;
	return k;
}

/* Wackelpudding: Stoss mit vn px/s, (ux, uy) zeigt von der Kugelmitte zur Beruehrstelle.
   Die Kugel bekommt einen Stauch-Impuls in diese Richtung und wabbelt danach nach (Feder in update_visual). */
static void squash_hit(ball *b, float vn, float ux, float uy)
{
	float s;

	if (vn < 120.0f)
		return;
	s = vn / 2400.0f;
	if (s > 0.28f)
		s = 0.28f;
	/* staerkerer Stoss als der laufende: neue Richtung */
	if (s > b->squash * 1.2f || b->squash < 0.02f) {
		b->sq_ux = ux;
		b->sq_uy = uy;
	}
	b->squash_v += s * sqrtf(jelly_k(b)) * 1.15f;
	if (vn > 420.0f)
		b->impact = 0.28f;
}

/* Kontakt-Stoss dv (px/s) in Richtung (ux, uy) (Mitte -> Beruehrstelle) fuer die Druck-Verformung merken */
static void press(ball *b, float dv, float ux, float uy)
{
	b->pxx += dv * ux * ux;
	b->pxy += dv * ux * uy;
	b->pyy += dv * uy * uy;
	b->psx += dv * ux;
	b->psy += dv * uy;
}

/* Verzoegerter Rueckstoss: dv px/s weg von der Beruehrstelle (ux, uy), nach einer Viertel-Schwingung des Wabbelns -
   dann ist die Kugel am plattesten und federt heraus */
static void store_rebound(ball *b, float dv, float ux, float uy)
{
	if (dv > 650.0f)
		dv = 650.0f;
	if (dv <= 20.0f || dv < b->reb_v)
		return;
	b->reb_v = dv;
	b->reb_ux = ux;
	b->reb_uy = uy;
	b->reb_t = 1.5708f / sqrtf(jelly_k(b)) * 0.9f;
}

static float bounce_of(float vn, float soft, float hard)
{
	float t = (vn - BOUNCE_LO) / (BOUNCE_HI - BOUNCE_LO);

	if (t <= 0.0f)
		return soft;
	if (t >= 1.0f)
		return hard;
	return soft + (hard - soft) * t * t * (3.0f - 2.0f * t);
}

/* Aufprall melden (Ton): erster Aufprall immer, danach nur kraeftige Abpraller */
static void land_check(game *g, ball *b, float vn)
{
	if (vn > 180.0f) {
		if (!b->landed || (vn > 650.0f && b->land_cd <= 0.0f)) {
			b->landed = 1;
			b->land_cd = 0.18f;
			emit(g, EV_LAND, b->x, b->y + b->r, b->level, (int)vn);
		}
	} else if (b->age > 0.3f) {
		b->landed = 1;
	}
}

/* Ohne Limit: Abstand zum Wandstueck i; *nx, *ny = Richtung Stueck -> Kugel. Rueckgabe Eindringtiefe (> 0 = Beruehrung) */
static float seg_pen(const game *g, const ball *b, int i, float *nx, float *ny)
{
	const float *s = g->seg[i];
	float ex = s[2] - s[0], ey = s[3] - s[1], l2 = ex * ex + ey * ey;
	float t = ((b->x - s[0]) * ex + (b->y - s[1]) * ey) / l2, dx, dy, d2, rr = b->r + WALL_R, d;

	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;
	dx = b->x - (s[0] + ex * t);
	dy = b->y - (s[1] + ey * t);
	d2 = dx * dx + dy * dy;
	if (d2 >= rr * rr || d2 < 1e-6f)
		return 0.0f;
	d = sqrtf(d2);
	*nx = dx / d;
	*ny = dy / d;
	return rr - d;
}

static void collide_planes(game *g, ball *b)
{
	int i;

	for (i = 0; i < 3; i++) {
		float nx, ny, pen;

		if (g->nolimit) {
			pen = seg_pen(g, b, i, &nx, &ny);
		} else {
			nx = g->pl_nx[i];
			ny = g->pl_ny[i];
			pen = b->r - (nx * b->x + ny * b->y - g->pl_d[i]);
		}
		if (pen > 0.0f) {
			float vn = b->vx * nx + b->vy * ny;

			b->x += nx * pen;
			b->y += ny * pen;
			if (vn < 0.0f) {
				float e = bounce_of(-vn, WALL_REST, WALL_BOUNCE(b->r));

				land_check(g, b, -vn);
				squash_hit(b, -vn, -nx, -ny);
				press(b, -(1.0f + e) * vn, -nx, -ny);
				b->vx -= (1.0f + WALL_REST) * vn * nx;
				b->vy -= (1.0f + WALL_REST) * vn * ny;
				store_rebound(b, (e - WALL_REST) * -vn, -nx, -ny);
			}
			/* Reibung entlang der Wand */
			{
				float tx = -ny, ty = nx, vt = b->vx * tx + b->vy * ty;
				b->vx -= vt * tx * 0.012f;
				b->vy -= vt * ty * 0.012f;
				contact_spin(b, b->vx, b->vy, nx, ny);
			}
		}
	}
	for (i = 0; i < g->npegs; i++) {
		const peg *p = &g->pegs[i];
		float dx = b->x - p->x, dy = b->y - p->y, d2 = dx * dx + dy * dy, rr = b->r + p->r;

		if (d2 < rr * rr && d2 > 1e-6f) {
			float d = sqrtf(d2), nx = dx / d, ny = dy / d, vn = b->vx * nx + b->vy * ny;

			b->x += nx * (rr - d);
			b->y += ny * (rr - d);
			if (vn < 0.0f) {
				float e = bounce_of(-vn, WALL_REST, PEG_BOUNCE(b->r));

				land_check(g, b, -vn);
				squash_hit(b, -vn, -nx, -ny);
				press(b, -(1.0f + e) * vn, -nx, -ny);
				b->vx -= (1.0f + WALL_REST) * vn * nx;
				b->vy -= (1.0f + WALL_REST) * vn * ny;
				store_rebound(b, (e - WALL_REST) * -vn, -nx, -ny);
			}
		}
	}
}

typedef struct { short a, b; } pair;

static void do_merge(game *g, ball *a, ball *b)
{
	float ma = a->r_target * a->r_target, mb = b->r_target * b->r_target, m = ma + mb;
	float x = (a->x * ma + b->x * mb) / m, y = (a->y * ma + b->y * mb) / m;
	float vx = (a->vx * ma + b->vx * mb) / m, vy = (a->vy * ma + b->vy * mb) / m;
	int level = a->level;
	float mult;
	int pts;

	a->alive = b->alive = 0;
	if (g->combo_t > 0.0f)
		g->combo++;
	else
		g->combo = 1;
	g->combo_t = COMBO_TIME;
	mult = 1.0f + 0.5f * (g->combo - 1);
	if (mult > 5.0f)
		mult = 5.0f;
	g->merges++;

	if (level >= TOP_LEVEL) {
		/* zwei Regenbogen: beide verschwinden mit grossem Knall */
		pts = (int)(MEGA_POINTS * mult);
		g->score += pts;
		emit(g, EV_MEGA, x, y, level, pts);
		for (level = 0; level < PW_COUNT; level++)
			if (g->charges[level] < CHARGE_MAX) {
				g->charges[level]++;
				emit(g, EV_POWER, x, y, level, 0);
			}
		return;
	}
	{
		ball *n = new_ball(g, x, y, level + 1);

		pts = (int)(g_merge_points[level + 1] * mult);
		g->score += pts;
		if (n) {
			n->vx = vx * 0.5f;
			n->vy = vy * 0.5f - 60.0f;
			n->r = (a->r > b->r ? a->r : b->r);
			n->age = 0.6f;          /* zaehlt nicht als frisch gefallen */
			n->landed = 1;
			n->happy = 1.4f;
			n->squash = -0.12f;     /* ploppt auf und wabbelt */
			n->squash_v = -0.13f * sqrtf(jelly_k(n));
			n->sq_ux = 0.0f;
			n->sq_uy = 1.0f;
			/* Nachbarn bekommen einen Schubs (nach aussen, etwas nach oben) */
			{
				int k;
				float reach = n->r_target + 90.0f, push = MERGE_PUSH * (0.6f + 0.06f * level);

				for (k = 0; k < MAX_BALLS; k++) {
					ball *o = &g->balls[k];
					float dx, dy, d2, d;

					if (!o->alive || o == n)
						continue;
					dx = o->x - x;
					dy = o->y - y;
					d2 = dx * dx + dy * dy;
					if (d2 > (reach + o->r) * (reach + o->r) || d2 < 1e-4f)
						continue;
					d = sqrtf(d2);
					{
						float k2 = push * (1.0f - d / (reach + o->r)) * sqrtf(n->r_target / (o->r + 1.0f));
						if (k2 > 900.0f) k2 = 900.0f;
						o->vx += dx / d * k2;
						o->vy += dy / d * k2 - k2 * 0.35f;
						squash_hit(o, k2 * 1.2f, -dx / d, -dy / d);
					}
				}
			}
		}
		if (level + 1 > g->best_level)
			g->best_level = level + 1;
		emit(g, EV_MERGE, x, y, level + 1, pts);
		if (g->combo >= 2)
			emit(g, EV_COMBO, x, y, g->combo, 0);
		/* Power-ups fuer grosse Kugeln */
		{
			int pw = -1;

			if (level + 1 == 7)
				pw = PW_SWAP;
			else if (level + 1 == 8)
				pw = PW_QUAKE;
			else if (level + 1 >= 9)
				pw = PW_BOLT;
			if (pw >= 0 && g->charges[pw] < CHARGE_MAX) {
				g->charges[pw]++;
				emit(g, EV_POWER, x, y, pw, 0);
			}
		}
	}
}

static void physics_step(game *g, float h)
{
	static pair merges[MAX_BALLS];
	int nm = 0, i, j, it;
	float drag = 1.0f - AIR_DRAG * h;

	for (i = 0; i < MAX_BALLS; i++) {
		ball *b = &g->balls[i];

		if (!b->alive)
			continue;
		b->merged = 0;
		/* verzoegerter Rueckstoss: der Wackelpudding stoesst sich ab */
		if (b->reb_v > 0.0f) {
			b->reb_t -= h;
			if (b->reb_t <= 0.0f) {
				/* nur wenn sie noch aufliegt (nicht schon wegfliegt) */
				if (b->vx * b->reb_ux + b->vy * b->reb_uy > -80.0f) {
					b->vx -= b->reb_ux * b->reb_v;
					b->vy -= b->reb_uy * b->reb_v;
				}
				b->reb_v = 0.0f;
			}
		}
		b->vy += g->grav * h;
		b->vx *= drag;
		b->vy *= drag;
		b->x += b->vx * h;
		b->y += b->vy * h;
		/* Wachsen nach dem Verschmelzen */
		if (b->r < b->r_target) {
			b->r += (b->r_target - b->r) * (h * 14.0f);
			if (b->r_target - b->r < 0.3f)
				b->r = b->r_target;
		}
	}
	for (it = 0; it < ITERS; it++) {
		for (i = 0; i < MAX_BALLS; i++) {
			ball *a = &g->balls[i];

			if (!a->alive)
				continue;
			for (j = i + 1; j < MAX_BALLS; j++) {
				ball *b = &g->balls[j];
				float dx, dy, d2, rr, d, nx, ny, pen, ma, mb, im, rel;

				if (!b->alive)
					continue;
				dx = b->x - a->x;
				dy = b->y - a->y;
				rr = a->r + b->r;
				if (a->level == b->level) {
					float rs = rr + MERGE_SLOP(rr);

					if (dx < rs && dx > -rs && dy < rs && dy > -rs && dx * dx + dy * dy < rs * rs &&
					    !a->merged && !b->merged && g->state == GS_PLAY && nm < MAX_BALLS) {
						a->merged = b->merged = 1;
						merges[nm].a = (short)i;
						merges[nm].b = (short)j;
						nm++;
						continue;
					}
				}
				if (dx > rr || dx < -rr || dy > rr || dy < -rr)
					continue;
				d2 = dx * dx + dy * dy;
				if (d2 >= rr * rr)
					continue;
				if (0) {
					a->merged = b->merged = 1;
					merges[nm].a = (short)i;
					merges[nm].b = (short)j;
					nm++;
					continue;
				}
				if (d2 < 1e-6f) {
					dx = 0.01f;
					dy = -0.01f;
					d2 = 2e-4f;
				}
				d = sqrtf(d2);
				nx = dx / d;
				ny = dy / d;
				pen = rr - d;
				ma = a->r * a->r;
				mb = b->r * b->r;
				im = 1.0f / ma + 1.0f / mb;
				{
					float ca = pen * 0.8f * (mb / (ma + mb)), cb = pen * 0.8f * (ma / (ma + mb));
					a->x -= nx * ca;
					a->y -= ny * ca;
					b->x += nx * cb;
					b->y += ny * cb;
				}
				rel = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
				if (rel < 0.0f) {
					float e = bounce_of(-rel, RESTITUTION, BALL_BOUNCE(a->r < b->r ? a->r : b->r));
					float jn = -(1.0f + RESTITUTION) * rel / im, jx = (e - RESTITUTION) * -rel / im;
					float tx = -ny, ty = nx, vt, jt;

					/* der federnde Rest kommt verzoegert (weicher Abprall), nur fuer die aufprallende Kugel -
					   die getroffene (z. B. unten im Stapel) bekommt nur den sanften Anteil */
					if (a->vx * nx + a->vy * ny > -(b->vx * nx + b->vy * ny))
						store_rebound(a, jx / ma, nx, ny);
					else
						store_rebound(b, jx / mb, -nx, -ny);

					press(a, jn / ma, nx, ny);
					press(b, jn / mb, -nx, -ny);
					a->vx -= nx * jn / ma;
					a->vy -= ny * jn / ma;
					b->vx += nx * jn / mb;
					b->vy += ny * jn / mb;
					vt = (b->vx - a->vx) * tx + (b->vy - a->vy) * ty;
					jt = -vt * FRICTION / im;
					a->vx -= tx * jt / ma;
					a->vy -= ty * jt / ma;
					b->vx += tx * jt / mb;
					b->vy += ty * jt / mb;
					/* beide stauchen sich, die leichtere staerker */
					squash_hit(a, -rel * 2.0f * mb / (ma + mb), nx, ny);
					squash_hit(b, -rel * 2.0f * ma / (ma + mb), -nx, -ny);
					if (-rel > 180.0f) {
						/* nur die obere (fallende) Kugel meldet den Aufprall */
						land_check(g, ny > 0 ? a : b, -rel);
					}
				}
				contact_spin(a, a->vx - b->vx, a->vy - b->vy, nx, ny);
				contact_spin(b, b->vx - a->vx, b->vy - a->vy, -nx, -ny);
			}
		}
		for (i = 0; i < MAX_BALLS; i++)
			if (g->balls[i].alive)
				collide_planes(g, &g->balls[i]);
	}
	for (i = 0; i < nm; i++) {
		ball *a = &g->balls[merges[i].a], *b = &g->balls[merges[i].b];

		if (a->alive && b->alive)
			do_merge(g, a, b);
	}
	/* Notbremse: nichts darf aus dem Bild fliegen */
	for (i = 0; i < MAX_BALLS; i++) {
		ball *b = &g->balls[i];

		if (!b->alive)
			continue;
		if (b->y < -600.0f) {
			b->y = -600.0f;
			if (b->vy < 0.0f)
				b->vy = 0.0f;
		}
		if (!(b->x == b->x) || !(b->y == b->y)) {   /* NaN */
			b->x = g->cx;
			b->y = g->rim_y;
			b->vx = b->vy = 0.0f;
		}
	}
}

/* ----------------------------------------------------------------- Power-ups */

static void use_power(game *g, int pw)
{
	int i;

	if (g->charges[pw] <= 0) {
		emit(g, EV_NO_CHARGE, g->aim_x, g->drop_y, pw, 0);
		return;
	}
	if (pw == PW_SWAP) {
		int t;

		if (g->cur == g->next || g->cooldown > 0.0f) {
			emit(g, EV_NO_CHARGE, g->aim_x, g->drop_y, pw, 0);
			return;
		}
		t = g->cur;
		g->cur = g->next;
		g->next = t;
		g->cur_pop = 0.3f;
		g->charges[pw]--;
		emit(g, EV_SWAP, g->aim_x, g->drop_y, g->cur, 0);
		return;
	}
	if (pw == PW_QUAKE) {
		if (game_ball_count(g) == 0) {
			emit(g, EV_NO_CHARGE, g->aim_x, g->drop_y, pw, 0);
			return;
		}
		g->charges[pw]--;
		for (i = 0; i < MAX_BALLS; i++) {
			ball *b = &g->balls[i];

			if (!b->alive)
				continue;
			b->vy -= 900.0f + game_randf(g) * 700.0f;
			b->vx += (game_randf(g) - 0.5f) * 700.0f;
			b->spin += (game_randf(g) - 0.5f) * 8.0f;
		}
		g->quake_grace = 2.8f;
		g->danger_t = 0.0f;
		emit(g, EV_QUAKE, g->cx, g->floor_y, 0, 0);
		return;
	}
	if (pw == PW_BOLT) {
		/* die zwei kleinsten Sorten, die im Becher liegen, verschwinden */
		int lo = LEVELS, hit = 0;

		for (i = 0; i < MAX_BALLS; i++)
			if (g->balls[i].alive && g->balls[i].level < lo)
				lo = g->balls[i].level;
		if (lo == LEVELS) {
			emit(g, EV_NO_CHARGE, g->aim_x, g->drop_y, pw, 0);
			return;
		}
		g->charges[pw]--;
		for (i = 0; i < MAX_BALLS; i++) {
			ball *b = &g->balls[i];

			if (b->alive && b->level <= lo + 1 && b->level < TOP_LEVEL - 2) {
				b->alive = 0;
				hit++;
				emit(g, EV_BOLT_HIT, b->x, b->y, b->level, 0);
			}
		}
		g->danger_t = 0.0f;
		emit(g, EV_POWER, g->cx, g->rim_y, -1, hit);   /* level -1: Blitz ausgeloest */
	}
}

/* ----------------------------------------------------------------- Ziele */

static void check_goal(game *g)
{
	const stage_def *st = g->st;
	int won = 0, lost = 0;

	switch (st->goal) {
	case G_LEVEL:
		won = g->best_level >= st->target;
		break;
	case G_SCORE:
		won = g->score >= st->target;
		break;
	case G_TIME_SCORE:
		if (g->time >= st->time_limit) {
			won = g->score >= st->target;
			lost = !won;
		}
		break;
	case G_DROPS_LEVEL:
		won = g->best_level >= st->target;
		/* letzte Kugel gefallen und 3 s Ruhe: geschafft oder nicht */
		if (!won && g->drops >= st->drop_limit && g->time - g->last_drop_t > 3.0f)
			lost = 1;
		break;
	default:
		break;
	}
	if (won) {
		g->state = GS_WON;
		g->end_t = 0.0f;
		g->stars = 1;
		if (st->goal == G_SCORE) {
			/* weniger Kugeln = mehr Sterne */
			if (g->drops <= st->star2) g->stars++;
			if (g->drops <= st->star3) g->stars++;
		} else {
			if (g->score >= st->star2) g->stars++;
			if (g->score >= st->star3) g->stars++;
		}
		emit(g, EV_WON, g->cx, g->rim_y, g->stars, 0);
	} else if (lost) {
		g->state = GS_OVER;
		g->end_t = 0.0f;
		emit(g, EV_OVER, g->cx, g->rim_y, 0, 0);
	}
}

/* ----------------------------------------------------------------- Bild */

static void update_visual(game *g, ball *b, float dt)
{
	/* Stauchen: gedaempfte Feder */
	/* weiche Feder mit wenig Daempfung: wabbelt 2-3 Mal nach */
	/* weiche Feder mit wenig Daempfung: wabbelt laenger nach */
	{
		float k = jelly_k(b);

		/* gedaempfte Feder (Daempfungsgrad ~0,25): 2-3 kurze Nachschwinger, dann Ruhe */
		b->squash_v += (-b->squash * k - b->squash_v * 0.5f * sqrtf(k)) * dt;
	}
	b->squash += b->squash_v * dt;
	if (b->squash > 0.28f) { b->squash = 0.28f; if (b->squash_v > 0.0f) b->squash_v = 0.0f; }
	if (b->squash < -0.22f) { b->squash = -0.22f; if (b->squash_v < 0.0f) b->squash_v = 0.0f; }
	/* Druck dieses Bildes in Gewichten (1 = traegt sich selbst); die Verformung folgt federnd */
	{
		float k = 1.0f / (g->grav * dt + 1e-3f), txx = b->pxx * k, txy = b->pxy * k, tyy = b->pyy * k;
		float tr = txx + tyy;

		if (tr > 6.0f) {   /* hohe Stapel: nicht noch platter */
			txx *= 6.0f / tr;
			txy *= 6.0f / tr;
			tyy *= 6.0f / tr;
		}
		b->tvxx += ((txx - b->txx) * 260.0f - b->tvxx * 16.0f) * dt;
		b->tvxy += ((txy - b->txy) * 260.0f - b->tvxy * 16.0f) * dt;
		b->tvyy += ((tyy - b->tyy) * 260.0f - b->tvyy * 16.0f) * dt;
		b->txx += b->tvxx * dt;
		b->txy += b->tvxy * dt;
		b->tyy += b->tvyy * dt;
		b->shx += (b->psx * k - b->shx) * 0.2f;
		b->shy += (b->psy * k - b->shy) * 0.2f;
		b->pxx = b->pxy = b->pyy = b->psx = b->psy = 0.0f;
	}
	if (b->impact > 0.0f) b->impact -= dt;
	if (b->land_cd > 0.0f) b->land_cd -= dt;
	b->angle += b->spin * dt;
	if (b->angle > 6.2831853f) b->angle -= 6.2831853f;
	if (b->angle < -6.2831853f) b->angle += 6.2831853f;
	b->spin *= 1.0f - 1.5f * dt;
	if (b->happy > 0.0f)
		b->happy -= dt;
	b->blink -= dt;
	if (b->blink < -0.13f)
		b->blink = 1.5f + vis_rand((uint32_t)b->id * 131u + (uint32_t)(b->age * 60.0f)) * 4.5f;
}

void game_update(game *g, float dt, const game_input *in)
{
	float h;
	int s, i;

	g->nev = 0;
	if (dt > 0.05f)
		dt = 0.05f;
	g->time += g->state == GS_PLAY ? dt : 0.0f;
	if (g->state != GS_PLAY)
		g->end_t += dt;

	/* Spieler */
	if (g->state == GS_PLAY && in) {
		float r = g_radius[g->cur], lo, hi;

		g->aim_x += in->move * AIM_SPEED * dt;
		aim_limits(g, r, &lo, &hi);
		if (g->aim_x < lo) g->aim_x = lo;
		if (g->aim_x > hi) g->aim_x = hi;
		if (in->swap) use_power(g, PW_SWAP);
		if (in->bolt) use_power(g, PW_BOLT);
		if (in->quake) use_power(g, PW_QUAKE);
		if (in->drop && g->cooldown <= 0.0f &&
		    !(g->st->goal == G_DROPS_LEVEL && g->drops >= g->st->drop_limit)) {
			ball *b = new_ball(g, g->aim_x, g->drop_y, g->cur);

			if (b) {
				b->vy = DROP_VY;
				b->from_drop = 1;
				g->drops++;
				g->last_drop_t = g->time;
				emit(g, EV_DROP, b->x, b->y, b->level, 0);
				g->cur = g->next;
				g->next = spawn_level(g);
				g->cooldown = DROP_COOLDOWN;
				g->cur_pop = 0.0f;
			}
		}
	}
	if (g->cooldown > 0.0f)
		g->cooldown -= dt;
	if (g->cooldown <= 0.0f && g->cur_pop < 1.0f) {
		g->cur_pop += dt * 6.0f;
		if (g->cur_pop > 1.0f)
			g->cur_pop = 1.0f;
	}
	if (g->combo_t > 0.0f) {
		g->combo_t -= dt;
		if (g->combo_t <= 0.0f)
			g->combo = 0;
	}

	/* Physik */
	h = dt / SUBSTEPS;
	for (s = 0; s < SUBSTEPS; s++)
		physics_step(g, h);

	for (i = 0; i < MAX_BALLS; i++) {
		ball *b = &g->balls[i];

		if (!b->alive)
			continue;
		b->age += dt;
		update_visual(g, b, dt);
	}

	/* Ohne Limit: verloren, sobald eine Kugel aus dem Bild faellt (unten) oder oben hinaus waechst */
	if (g->state == GS_PLAY && g->nolimit) {
		for (i = 0; i < MAX_BALLS; i++) {
			const ball *b = &g->balls[i];

			if (b->alive && (b->y - b->r > 1100.0f || b->x < -260.0f || b->x > 2180.0f || (b->age > DANGER_MIN_AGE && b->y < -40.0f))) {
				g->state = GS_OVER;
				g->end_t = 0.0f;
				g->fell = 1;
				emit(g, EV_OVER, b->x < 0.0f ? 40.0f : b->x > 1920.0f ? 1880.0f : b->x, b->y > 1080.0f ? 1040.0f : 40.0f, 0, 1);
				break;
			}
		}
	}
	/* Gefahrenlinie */
	if (g->state == GS_PLAY && !g->nolimit) {
		int over = 0;

		if (g->quake_grace > 0.0f) {
			g->quake_grace -= dt;
		} else {
			for (i = 0; i < MAX_BALLS; i++) {
				const ball *b = &g->balls[i];

				if (b->alive && b->age > DANGER_MIN_AGE && b->y - b->r < g->danger_y && b->vy > -300.0f && b->vy < 300.0f) {
					over = 1;
					break;
				}
			}
		}
		if (over) {
			g->danger_t += dt;
			if (g->danger_t > DANGER_WARN && !g->warned) {
				g->warned = 1;
				emit(g, EV_WARN, g->cx, g->danger_y, 0, 0);
			}
			if (g->danger_t > DANGER_OVER) {
				g->state = GS_OVER;
				g->end_t = 0.0f;
				emit(g, EV_OVER, g->cx, g->danger_y, 0, 0);
			}
		} else {
			g->danger_t -= dt * 2.0f;
			if (g->danger_t < 0.0f) {
				g->danger_t = 0.0f;
				g->warned = 0;
			}
		}
	}
	if (g->state == GS_PLAY && g->st->goal != G_ENDLESS)
		check_goal(g);
}

float game_aim_land_y(const game *g)
{
	float r = g_radius[g->cur], best = g->floor_y - r;
	int i;

	/* Boden unter x (schraege Waende: Boden reicht von lb_x bis rb_x) */
	for (i = 0; i < MAX_BALLS; i++) {
		const ball *b = &g->balls[i];
		float dx, rr, y;

		if (!b->alive)
			continue;
		dx = g->aim_x - b->x;
		rr = r + b->r;
		if (dx >= rr || dx <= -rr)
			continue;
		y = b->y - sqrtf(rr * rr - dx * dx);
		if (y < best)
			best = y;
	}
	for (i = 0; i < g->npegs; i++) {
		const peg *p = &g->pegs[i];
		float dx = g->aim_x - p->x, rr = r + p->r, y;

		if (dx >= rr || dx <= -rr)
			continue;
		y = p->y - sqrtf(rr * rr - dx * dx);
		if (y < best)
			best = y;
	}
	if (best < g->drop_y)
		best = g->drop_y;
	return best;
}

/* ----------------------------------------------------------------- Bot */

void game_bot(game *g, game_input *in, float dt, float *think)
{
	float lo, hi, target_x = g->bot_x;
	int i;

	memset(in, 0, sizeof(*in));
	if (g->state != GS_PLAY)
		return;
	*think -= dt;
	if (*think <= 0.0f && g->cooldown <= 0.0f) {
		/* naechste gleiche Kugel, die oben liegt; sonst neben die kleinste */
		float best_y = 1e9f;
		int found = 0;

		for (i = 0; i < MAX_BALLS; i++) {
			const ball *b = &g->balls[i];

			if (b->alive && b->level == g->cur && b->age > 0.8f && b->y < best_y) {
				best_y = b->y;
				target_x = b->x + (game_randf(g) - 0.5f) * 10.0f;
				found = 1;
			}
		}
		if (!found)
			target_x = g->cx + (game_randf(g) - 0.5f) * (g->rt_x - g->lt_x) * 0.85f;
		*think = 0.35f + game_randf(g) * 0.5f;
	}
	aim_limits(g, g_radius[g->cur], &lo, &hi);
	if (target_x < lo) target_x = lo;
	if (target_x > hi) target_x = hi;
	g->bot_x = target_x;
	{
		float d = target_x - g->aim_x;

		in->move = d / 60.0f;
		if (in->move > 1.0f) in->move = 1.0f;
		if (in->move < -1.0f) in->move = -1.0f;
		/* wie ein Spieler: erst abwerfen, wenn sich die Kugeln beruhigt haben (hoechstens 2,5 s warten) */
		int calm = 1;

		for (i = 0; i < MAX_BALLS; i++) {
			const ball *b = &g->balls[i];
			if (b->alive && b->vx * b->vx + b->vy * b->vy > 260.0f * 260.0f) {
				calm = 0;
				break;
			}
		}
		if (d < 4.0f && d > -4.0f && *think < 0.25f && g->cooldown <= 0.0f && (calm || *think < -2.5f))
			in->drop = 1;
	}
}

/* ----------------------------------------------------------------- Spielstand (Weiterspielen) */

#define GSAVE_MAGIC   0x54424753u   /* "TBGS" */
#define GSAVE_VERSION 1u

typedef struct {
	uint32_t magic, version, size, crc;   /* crc ueber alles ab stage */
	int32_t stage, cur, next, nballs, next_id;
	int32_t charges[PW_COUNT];
	int32_t score, drops, merges, best_level;
	float time, aim_x, last_drop_t;
	float cooldown, cur_pop, combo_t, danger_t, quake_grace;
	int32_t combo, warned;
	uint32_t rng;
} gsave_head;

typedef struct {
	float x, y, vx, vy, r, angle, spin, age;
	float reb_v, reb_ux, reb_uy, reb_t;   /* verzoegerter Rueckstoss gehoert zur Physik */
	int16_t level, slot;                  /* slot: Platz im Feld - gleiche Reihenfolge der Kollisionen nach dem Laden */
	int32_t id;
} gsave_ball;

static uint32_t gs_crc(const unsigned char *p, int n)
{
	uint32_t c = 0xFFFFFFFFu;
	int i, k;

	for (i = 0; i < n; i++) {
		c ^= p[i];
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

int game_save(const game *g, unsigned char *buf, int cap)
{
	gsave_head h;
	gsave_ball b;
	int i, n = 0, off = (int)sizeof(h);

	memset(&h, 0, sizeof(h));
	for (i = 0; i < MAX_BALLS; i++)
		n += g->balls[i].alive;
	if (cap < (int)sizeof(h) + n * (int)sizeof(b))
		return 0;
	h.magic = GSAVE_MAGIC;
	h.version = GSAVE_VERSION;
	h.size = (uint32_t)(sizeof(h) + n * sizeof(b));
	h.stage = g->stage;
	h.cur = g->cur;
	h.next = g->next;
	h.nballs = n;
	h.next_id = g->next_id;
	for (i = 0; i < PW_COUNT; i++)
		h.charges[i] = g->charges[i];
	h.score = (int32_t)g->score;
	h.drops = g->drops;
	h.merges = g->merges;
	h.best_level = g->best_level;
	h.time = g->time;
	h.aim_x = g->aim_x;
	h.last_drop_t = g->last_drop_t;
	h.cooldown = g->cooldown;
	h.cur_pop = g->cur_pop;
	h.combo_t = g->combo_t;
	h.danger_t = g->danger_t;
	h.quake_grace = g->quake_grace;
	h.combo = g->combo;
	h.warned = g->warned;
	h.rng = g->rng;
	for (i = 0; i < MAX_BALLS; i++) {
		const ball *s = &g->balls[i];

		if (!s->alive)
			continue;
		memset(&b, 0, sizeof(b));
		b.x = s->x; b.y = s->y; b.vx = s->vx; b.vy = s->vy;
		b.r = s->r; b.angle = s->angle; b.spin = s->spin; b.age = s->age;
		b.reb_v = s->reb_v; b.reb_ux = s->reb_ux; b.reb_uy = s->reb_uy; b.reb_t = s->reb_t;
		b.level = (int16_t)s->level;
		b.slot = (int16_t)i;
		b.id = s->id;
		memcpy(buf + off, &b, sizeof(b));
		off += (int)sizeof(b);
	}
	memcpy(buf, &h, sizeof(h));
	h.crc = gs_crc(buf + 16, off - 16);
	memcpy(buf, &h, sizeof(h));
	return off;
}

static int head_ok(const unsigned char *buf, int size, gsave_head *h)
{
	if (!buf || size < (int)sizeof(*h))
		return 0;
	memcpy(h, buf, sizeof(*h));
	if (h->magic != GSAVE_MAGIC || h->version != GSAVE_VERSION || (int)h->size != size)
		return 0;
	if (h->nballs < 0 || h->nballs > MAX_BALLS || size != (int)(sizeof(*h) + h->nballs * sizeof(gsave_ball)))
		return 0;
	if (h->crc != gs_crc(buf + 16, size - 16))
		return 0;
	if (h->stage < ENDLESS_STAGE(ENDLESS_MODES - 1) || h->stage >= STAGES || h->cur < 0 || h->cur > 4 || h->next < 0 || h->next > 4)
		return 0;
	return 1;
}

int game_save_info(const unsigned char *buf, int size, int *stage, long *score, int *balls)
{
	gsave_head h;

	if (!head_ok(buf, size, &h))
		return -1;
	if (stage) *stage = h.stage;
	if (score) *score = h.score;
	if (balls) *balls = h.nballs;
	return 0;
}

static int finite_f(float v)
{
	return v == v && v < 1e7f && v > -1e7f;
}

int game_load(game *g, const unsigned char *buf, int size)
{
	static game t;
	gsave_head h;
	int i;

	if (!head_ok(buf, size, &h))
		return -1;
	game_init(&t, h.stage, h.rng);   /* Becher-Geometrie, Ebenen, Stifte */
	t.cur = h.cur;
	t.next = h.next;
	t.next_id = h.next_id;
	for (i = 0; i < PW_COUNT; i++)
		t.charges[i] = h.charges[i] < 0 ? 0 : h.charges[i] > CHARGE_MAX ? CHARGE_MAX : h.charges[i];
	t.score = h.score < 0 ? 0 : h.score;
	t.drops = h.drops;
	t.merges = h.merges;
	t.best_level = h.best_level < -1 ? -1 : h.best_level > TOP_LEVEL ? TOP_LEVEL : h.best_level;
	t.time = finite_f(h.time) ? h.time : 0.0f;
	t.aim_x = finite_f(h.aim_x) ? h.aim_x : t.cx;
	t.last_drop_t = finite_f(h.last_drop_t) ? h.last_drop_t : t.time - 10.0f;
	t.rng = h.rng ? h.rng : 1u;
	for (i = 0; i < h.nballs; i++) {
		gsave_ball b;
		ball *n;

		memcpy(&b, buf + sizeof(h) + i * sizeof(b), sizeof(b));
		if (b.level < 0 || b.level > TOP_LEVEL || b.slot < 0 || b.slot >= MAX_BALLS || t.balls[b.slot].alive ||
		    !finite_f(b.x) || !finite_f(b.y) || !finite_f(b.vx) || !finite_f(b.vy))
			return -1;
		n = &t.balls[b.slot];
		memset(n, 0, sizeof(*n));
		n->alive = 1;
		n->x = b.x;
		n->y = b.y;
		n->level = b.level;
		n->r_target = g_radius[b.level];
		n->id = b.id;
		n->blink = 1.0f + (float)(b.id % 7) * 0.6f;   /* ohne Zufall: der Zufallsstand bleibt wie gespeichert */
		n->sq_uy = 1.0f;
		n->vx = b.vx;
		n->vy = b.vy;
		n->r = finite_f(b.r) && b.r > 1.0f && b.r <= n->r_target ? b.r : n->r_target;
		n->angle = finite_f(b.angle) ? b.angle : 0.0f;
		n->spin = finite_f(b.spin) ? b.spin : 0.0f;
		n->age = finite_f(b.age) ? b.age : 10.0f;
		n->landed = 1;
		if (finite_f(b.reb_v) && b.reb_v > 0.0f && b.reb_v < 2000.0f) {
			n->reb_v = b.reb_v;
			n->reb_ux = b.reb_ux;
			n->reb_uy = b.reb_uy;
			n->reb_t = b.reb_t;
		}
	}
	t.next_id = h.next_id;
	t.rng = h.rng ? h.rng : 1u;
	t.cooldown = finite_f(h.cooldown) && h.cooldown < 2.0f ? h.cooldown : 0.0f;
	t.cur_pop = finite_f(h.cur_pop) && h.cur_pop >= 0.0f && h.cur_pop <= 1.0f ? h.cur_pop : 1.0f;
	t.combo_t = finite_f(h.combo_t) && h.combo_t < 5.0f ? h.combo_t : 0.0f;
	t.combo = h.combo >= 0 && h.combo < 1000 ? h.combo : 0;
	t.danger_t = finite_f(h.danger_t) && h.danger_t >= 0.0f && h.danger_t < 10.0f ? h.danger_t : 0.0f;
	t.quake_grace = finite_f(h.quake_grace) && h.quake_grace < 10.0f ? h.quake_grace : 0.0f;
	t.warned = h.warned != 0;
	*g = t;
	return 0;
}
