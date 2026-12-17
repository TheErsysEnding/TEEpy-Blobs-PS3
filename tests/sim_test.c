/* PC-Test des Spiel-Kerns: Bot spielt, Pruefungen, Schnappschuesse fuer tests/render_snap.py
 * gcc -O2 -std=c99 -Isource tests/sim_test.c source/game.c -lm -o build-test/sim_test */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "game.h"

static void snap(const game *g, const char *path)
{
	FILE *f = fopen(path, "w");
	int i;
	if (!f) return;
	fprintf(f, "B %f %f %f %f %f %f %f %f\n", g->lt_x, g->rt_x, g->lb_x, g->rb_x, g->rim_y, g->floor_y, g->danger_y, g->aim_x);
	for (i = 0; i < g->npegs; i++)
		fprintf(f, "P %f %f %f\n", g->pegs[i].x, g->pegs[i].y, g->pegs[i].r);
	for (i = 0; i < MAX_BALLS; i++)
		if (g->balls[i].alive)
			fprintf(f, "%d %f %f %f\n", g->balls[i].level, g->balls[i].x, g->balls[i].y, g->balls[i].r);
	fclose(f);
}

int main(int argc, char **argv)
{
	int stage = argc > 1 ? atoi(argv[1]) : -1;
	unsigned seed = argc > 2 ? (unsigned)atoi(argv[2]) : 7;
	int frames = argc > 3 ? atoi(argv[3]) : 60 * 600;
	static game g;
	game_input in;
	float think = 0;
	int f, i, merges = 0, megas = 0, bad = 0, maxn = 0;
	float maxpen = 0, maxv = 0, maxwall = 0;
	char path[128];

	game_init(&g, stage, seed);
	for (f = 0; f < frames; f++) {
		game_bot(&g, &in, 1.0f / 60, &think);
		game_update(&g, 1.0f / 60, &in);
		for (i = 0; i < g.nev; i++) {
			if (g.ev[i].type == EV_MERGE) merges++;
			if (g.ev[i].type == EV_MEGA) megas++;
		}
		/* Pruefungen */
		{
			int n = 0, a, b;
			for (a = 0; a < MAX_BALLS; a++) {
				const ball *p = &g.balls[a];
				float v;
				if (!p->alive) continue;
				n++;
				if (p->x != p->x || p->y != p->y) { bad++; printf("NaN f%d\n", f); }
				v = sqrtf(p->vx * p->vx + p->vy * p->vy);
				if (v > maxv) maxv = v;
				if (!g.nolimit && (p->y > g.floor_y - p->r + 3 || g.pl_nx[1] * p->x + g.pl_ny[1] * p->y - g.pl_d[1] < p->r - 6 || g.pl_nx[2] * p->x + g.pl_ny[2] * p->y - g.pl_d[2] < p->r - 6)) { float d0 = p->y - (g.floor_y - p->r), d1 = p->r - (g.pl_nx[1] * p->x + g.pl_ny[1] * p->y - g.pl_d[1]), d2 = p->r - (g.pl_nx[2] * p->x + g.pl_ny[2] * p->y - g.pl_d[2]);
					float dm = d0 > d1 ? d0 : d1; if (d2 > dm) dm = d2;
					if (dm > maxwall) maxwall = dm;
					if (bad < 5) printf("ausserhalb f%d lv%d x%.0f y%.0f tief %.1f\n", f, p->level, p->x, p->y, dm); bad++; }
				for (b = a + 1; b < MAX_BALLS; b++) {
					const ball *q = &g.balls[b];
					float dx, dy, pen;
					if (!q->alive || q->level == p->level) continue;
					dx = q->x - p->x; dy = q->y - p->y;
					pen = p->r + q->r - sqrtf(dx * dx + dy * dy);
					if (pen > maxpen && p->age > 1 && q->age > 1) maxpen = pen;
				}
			}
			if (n > maxn) maxn = n;
		}
		if (f % 600 == 0) {
			snprintf(path, sizeof(path), "build-test/snap_%d_%05d.txt", stage, f);
			snap(&g, path);
		}
		if (g.state != GS_PLAY) {
			if (g.end_t > 0.01f) break;
		}
	}
	snprintf(path, sizeof(path), "build-test/snap_%d_end.txt", stage);
	snap(&g, path);
	printf("stage %d seed %u: %s%s nach %.1f s, Punkte %ld, beste Stufe %d, Kugeln max %d, Merges %d, Mega %d, Drops %d, Sterne %d\n",
	       stage, seed, g.state == GS_OVER ? "VERLOREN" : g.state == GS_WON ? "GESCHAFFT" : "laeuft", g.fell ? " (rausgefallen)" : "", g.time, g.score, g.best_level,
	       maxn, merges, megas, g.drops, g.stars);
	printf("  max. Ueberlappung (fremde Stufen, alt) %.1f px, max. Tempo %.0f px/s, Fehler %d, tiefste Wand %.1f px\n", maxpen, maxv, bad, maxwall);
	return bad ? 1 : 0;
}
