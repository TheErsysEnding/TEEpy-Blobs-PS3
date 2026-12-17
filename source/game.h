/* TEEpy Blobs - Spiel-Kern: Becher, Kugeln, Physik, Verschmelzen, Punkte, Ziele.
 * Reines C99 ohne PS3-Abhaengigkeiten (laeuft auch im PC-Test tests/sim_test.c).
 * Koordinaten in Bildschirm-Pixeln (1920x1080), y nach unten. */
#ifndef BLOBS_GAME_H
#define BLOBS_GAME_H

#include <stdint.h>

#define LEVELS      11
#define TOP_LEVEL   (LEVELS - 1)    /* Regenbogen */
#define MAX_BALLS   160
#define MAX_EVENTS  96
#define MAX_PEGS    4
#define STAGES      10

enum { PW_SWAP = 0, PW_BOLT, PW_QUAKE, PW_COUNT };

/* Ziel eines Levels */
enum {
	G_ENDLESS = 0,   /* Endlos: kein Ziel, nur Bestwert */
	G_LEVEL,         /* Kugel der Stufe target erreichen */
	G_SCORE,         /* target Punkte erreichen */
	G_TIME_SCORE,    /* in time_limit Sekunden target Punkte */
	G_DROPS_LEVEL    /* mit drop_limit Kugeln Stufe target erreichen */
};

typedef struct { float x, y, r; } peg;

typedef struct {
	const char *name[2];      /* Deutsch, Englisch */
	int goal, target;
	int time_limit, drop_limit;
	int star2, star3;         /* Punkte fuer den 2. und 3. Stern */
	float top_w, bot_w, height, skew;   /* Innenmasse des Bechers; skew verschiebt den Boden */
	float gravity;            /* 1 = normal */
	int max_spawn;            /* hoechste Stufe der neuen Kugeln */
	int npegs;
	peg pegs[MAX_PEGS];       /* relativ: x zur Bechermitte, y ueber dem Boden */
	int nolimit;              /* "Ohne Limit": keine rote Linie, Waende enden am Rand; verloren erst, wenn eine Kugel aus dem Bild faellt */
} stage_def;

/* Endlos-Modus in vier Schwierigkeiten; im Spiel als stage = -1 - Modus (-1 Normal wie bisher, -2 Leicht, -3 Eng, -4 Ohne Limit) */
enum { EM_NORMAL = 0, EM_EASY, EM_NARROW, EM_NOLIMIT, ENDLESS_MODES };
#define ENDLESS_STAGE(mode) (-1 - (mode))
#define ENDLESS_MODE(stage) (-1 - (stage))

extern const stage_def g_stages[STAGES];
extern const stage_def g_endless_modes[ENDLESS_MODES];
extern const float g_radius[LEVELS];
extern const int g_merge_points[LEVELS];

typedef struct {
	float x, y, vx, vy;
	float r, r_target;
	int level, alive, id;
	float age;          /* s seit Erscheinen */
	float angle, spin;  /* Anzeige: Drehung (Gesicht neigt sich) */
	float squash, squash_v;   /* Anzeige: Stauchen beim Aufprall (Feder, wabbelt nach; < 0 = gestreckt) */
	float sq_ux, sq_uy;       /* Richtung des Stauchens (Mitte -> Beruehrstelle) */
	float impact;             /* s "Oh!"-Gesicht nach einem kraeftigen Stoss */
	float land_cd;            /* s bis zum naechsten Aufprall-Ton */
	/* Druck (Wackelpudding im Liegen): Summe der Kontakt-Stoesse dieses Bildes als Tensor u*u^T und Vektor u
	   (u = Mitte -> Beruehrstelle), gemessen in "Gewichten"; t* folgt dem Druck federnd (wabbelt nach) */
	float pxx, pxy, pyy, psx, psy;
	float txx, txy, tyy, tvxx, tvxy, tvyy, shx, shy;
	/* weicher Abprall: der Rueckstoss (reb_v px/s weg von der Beruehrstelle reb_u*) kommt erst nach reb_t s,
	   wenn sich der gestauchte Wackelpudding wieder entspannt - kein harter Flummi-Abprall */
	float reb_v, reb_ux, reb_uy, reb_t;
	float happy;        /* s Grinsen nach dem Entstehen */
	float blink;        /* s bis zum naechsten Blinzeln (negativ = blinzelt gerade) */
	int landed;         /* erster Aufprall schon gemeldet */
	int merged;         /* in diesem Teilschritt schon verschmolzen */
	int from_drop;      /* vom Spieler fallen gelassen (Anzeige "Ui!") */
} ball;

enum { EV_DROP = 0, EV_LAND, EV_MERGE, EV_MEGA, EV_COMBO, EV_POWER, EV_BOLT_HIT, EV_SWAP, EV_QUAKE, EV_WARN,
       EV_OVER, EV_WON, EV_NO_CHARGE };
typedef struct {
	int type;
	float x, y;
	int level;     /* MERGE: neue Stufe; POWER: PW_*; COMBO: Kombo-Zaehler */
	int value;     /* Punkte bzw. Staerke */
} game_event;

typedef struct {
	float move;              /* -1..1 Zielen */
	int drop, swap, bolt, quake;
} game_input;

enum { GS_PLAY = 0, GS_OVER, GS_WON };

typedef struct {
	/* Becher (fuer das Zeichnen) */
	float cx, rim_y, floor_y, danger_y, drop_y;
	float lt_x, rt_x, lb_x, rb_x;   /* innen: oben links/rechts, unten links/rechts */
	float grav;
	int npegs;
	peg pegs[MAX_PEGS];             /* absolut */
	int nolimit;                    /* Ohne Limit: Waende als Stuecke mit runder Oberkante (seg), Aus-dem-Bild = verloren */
	int fell;                       /* Spiel endete, weil eine Kugel aus dem Bild fiel */
	float seg[3][4];                /* Ohne Limit: links, Boden, rechts (x0, y0, x1, y1), Dicke WALL_R */
	float pl_nx[3], pl_ny[3], pl_d[3];   /* Ebenen: Boden, links, rechts (Normale nach innen) */

	const stage_def *st;
	int stage;              /* -1 = Endlos */
	ball balls[MAX_BALLS];
	int next_id;

	float aim_x;
	int cur, next;          /* Stufe der gehaltenen und der naechsten Kugel */
	float cooldown;         /* bis zur naechsten Kugel */
	float cur_pop;          /* 0..1 Erscheinen der gehaltenen Kugel */

	long score;
	int combo;
	float combo_t;
	int best_level;
	int drops, merges;
	float time;
	float danger_t, quake_grace;
	int warned;
	int state;
	float end_t;            /* s seit Spielende */
	int stars;
	float last_drop_t;
	int charges[PW_COUNT];

	game_event ev[MAX_EVENTS];
	int nev;
	uint32_t rng;
	float bot_x;            /* Ziel des Bots */
} game;

/* stage: 0..STAGES-1, Endlos: ENDLESS_STAGE(Modus) */
void game_init(game *g, int stage, uint32_t seed);
void game_update(game *g, float dt, const game_input *in);
int game_ball_count(const game *g);
/* Wo landet die gehaltene Kugel? (Zielhilfe: y der Mitte beim Aufsetzen) */
float game_aim_land_y(const game *g);
/* Laufendes Spiel speichern/laden (Weiterspielen): Becher-Inhalt, Punkte, naechste Kugeln, Power-ups, Zufall.
   game_save_size: Bytes fuer g; game_save schreibt hoechstens cap Bytes (Rueckgabe Laenge, 0 = zu klein).
   game_load: 0 = ok (Pruefsumme, Version und Werte geprueft), sonst bleibt g unveraendert. */
#define GAME_SAVE_MAX (96 + MAX_BALLS * 60)
int game_save(const game *g, unsigned char *buf, int cap);
int game_load(game *g, const unsigned char *buf, int size);
/* Kopf eines Spielstands lesen, ohne zu laden (Titel: "Fortsetzen - 12.345 Punkte"); 0 = gueltig */
int game_save_info(const unsigned char *buf, int size, int *stage, long *score, int *balls);

/* Bot (Titelbild, Autotest): Eingabe fuer dieses Bild */
void game_bot(game *g, game_input *in, float dt, float *think);
uint32_t game_rand(game *g);
float game_randf(game *g);   /* 0..1 */

#endif
