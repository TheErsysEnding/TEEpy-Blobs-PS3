/* PC-Test Spielstand: spielen, speichern, laden, beide Spiele mit gleichen Eingaben weiterlaufen lassen -
 * sie muessen bitgleich bleiben. Dazu kaputte Staende (Pruefsumme) und Groessen.
 * gcc -O2 -std=c99 -Isource tests/save_test.c source/game.c -lm -o build-test/save_test */
#include <stdio.h>
#include <string.h>
#include "game.h"

static game a, b;

static int same(const game *x, const game *y)
{
	int i;
	if (x->score != y->score || x->cur != y->cur || x->next != y->next || x->rng != y->rng || x->drops != y->drops)
		return 0;
	for (i = 0; i < MAX_BALLS; i++) {
		const ball *p = &x->balls[i], *q = &y->balls[i];
		if (p->alive != q->alive) return 0;
		if (p->alive && (p->x != q->x || p->y != q->y || p->vx != q->vx || p->level != q->level)) return 0;
	}
	return 1;
}

int main(void)
{
	static unsigned char buf[GAME_SAVE_MAX];
	game_input in;
	float think = 0, think2;
	int f, n, stage, balls, fails = 0;
	long score;

	for (stage = -1; stage < STAGES; stage += 3) {
		game_init(&a, stage, 4242u + stage);
		for (f = 0; f < 60 * 40 && a.state == GS_PLAY; f++) {
			game_bot(&a, &in, 1.0f / 60, &think);
			game_update(&a, 1.0f / 60, &in);
		}
		n = game_save(&a, buf, sizeof(buf));
		if (n <= 0 || game_load(&b, buf, n) != 0) { printf("stage %d: speichern/laden fehlgeschlagen\n", stage); fails++; continue; }
		game_save_info(buf, n, &stage, &score, &balls);
		b.bot_x = a.bot_x;
		think2 = think;
		for (f = 0; f < 60 * 20; f++) {
			game_input i1, i2;
			game_bot(&a, &i1, 1.0f / 60, &think);
			game_bot(&b, &i2, 1.0f / 60, &think2);
			game_update(&a, 1.0f / 60, &i1);
			game_update(&b, 1.0f / 60, &i2);
			if (!same(&a, &b)) { printf("stage %d: weicht nach %d Bildern ab\n", stage, f); fails++; break; }
		}
		printf("stage %d: %d Bytes, %d Kugeln, %ld Punkte -> nach Laden 20 s %s\n", stage, n, balls, score,
		       f == 60 * 20 ? "bitgleich" : "ABWEICHUNG");
	}
	/* kaputte Staende */
	game_init(&a, -1, 1);
	n = game_save(&a, buf, sizeof(buf));
	buf[n / 2] ^= 0x40;
	if (game_load(&b, buf, n) == 0) { printf("kaputter Stand wurde geladen!\n"); fails++; }
	if (game_load(&b, buf, n - 1) == 0) { printf("abgeschnittener Stand wurde geladen!\n"); fails++; }
	if (game_save(&a, buf, 10) != 0) { printf("zu kleiner Puffer nicht erkannt\n"); fails++; }
	printf("GAME_SAVE_MAX %d, Ergebnis: %s\n", (int)GAME_SAVE_MAX, fails ? "FEHLER" : "alles ok");
	return fails != 0;
}
