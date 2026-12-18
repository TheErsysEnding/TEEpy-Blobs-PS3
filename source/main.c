/* TEEpy Blobs - PS3-Homebrew (PSL1GHT + Tiny3D), 1920x1080, 60 Bilder/s.
 *
 * Kugeln mit Gesichtern fallen in einen leuchtenden Becher; zwei gleiche
 * verschmelzen zur naechsten Stufe. Endlos-Modus (Rekord) und 10 Level mit
 * Zielen und Sternen. Bildschirme: Titel (mit Demo), Level-Auswahl,
 * Einstellungen, Anleitung, Spiel (Pause, Ende).
 *
 * AUTOTEST=<s> (make AUTOTEST=120 pkg): Rundgang durch alle Bildschirme mit
 * Bildschirmfotos (USRDIR/shot_*.ppm, nur RPCS3), dann spielt der Bot und
 * schreibt Leistungszeilen ("PERF ...") bis "AUTOTEST FERTIG". */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw.h"
#include "lang_gen.h"
#include "fx.h"
#include "game.h"
#include "platform/audio.h"
#include "platform/fs.h"
#include "platform/gfx.h"
#include "platform/input.h"
#include "platform/sys.h"
#include "save.h"

#define VERSION "1.0.0"
#define TEX_POOL (32 * 1024 * 1024)

#define L(id) (g_str[S.lang < LANG_COUNT ? S.lang : 1][id])

enum { SC_TITLE = 0, SC_STAGES, SC_SETTINGS, SC_HELP, SC_GAME, SC_MODE, SC_SPLASH, SC_LANG };
enum { OV_NONE = 0, OV_PAUSE, OV_END };

static save_data S;
static game G, D;            /* Spiel, Titel-Demo */
static float T;              /* Laufzeit in s */
static float dt_frame = 1.0f / 60.0f;
static int screen = SC_SPLASH, next_screen = -1;
static float splash_t;
static int sel_mode;   /* Schwierigkeitsauswahl: Position in g_mode_order */
/* Reihenfolge auf dem Bildschirm: Leicht, Normal, Eng, Ohne Limit */
static const int g_mode_order[ENDLESS_MODES] = { EM_EASY, EM_NORMAL, EM_NARROW, EM_NOLIMIT };
static const int g_mode_name[ENDLESS_MODES] = { S_MODE_NORMAL, S_MODE_EASY, S_MODE_NARROW, S_MODE_NOLIMIT };
static const int g_mode_desc[ENDLESS_MODES] = { S_DESC_NORMAL, S_DESC_EASY, S_DESC_NARROW, S_DESC_NOLIMIT };
static const u32 g_mode_col[ENDLESS_MODES] = { 0x6FE8FFFF, 0x7CFF4FFF, 0xFF8A1FFF, 0xFF5CD1FF };
static float fade = 1.0f;    /* 1 = schwarz */
static int sel_title, sel_stage, sel_set, sel_ov;
static int overlay;
static float overlay_t;
static int cur_stage = -1;   /* -1 Endlos */
/* Weiterspielen: je Modus ein Speicherplatz (0 Endlos, 1 Level-Modus) */
static int sv_have[2], sv_stage = -1, confirm_new;
static long sv_score[2];
static float autosave_t, toast_t;
static char toast_msg[64];
static unsigned char sv_buf[GAME_SAVE_MAX];
static int new_record, record_shown, confirm_reset;
static long best_before;
static float demo_think, warn_t;
static int quit_req;
static int stars_shown;
static float star_t;

/* Ton */
static int snd_drop = -1, snd_land = -1, snd_merge[LEVELS], snd_mega = -1, snd_combo = -1, snd_move = -1, snd_ok = -1,
	   snd_back = -1, snd_warn = -1, snd_over = -1, snd_win = -1, snd_star = -1, snd_quake = -1, snd_swap = -1,
	   snd_bolt = -1, snd_power = -1, snd_record = -1;
/* Musik (a cappella, tools/make_audio.py): Schleifen fuer Menue, Endlos, Level; Jingles Sieg und Spielende */
static int mus_menu = -1, mus_game = -1, mus_level = -1;

/* Leistung */
static float perf_cpu_ms, perf_cpu_max, perf_frame_max;
static float perf_acc_cpu, perf_acc_frame;
static int perf_n;
static u64 last_flip_us;

#ifdef AUTOTEST_SECONDS
static float at_t;
static int at_stage;
static float at_perf_t;
static int at_frames_slow, at_frames, at_burst, at_sv_balls;
static long at_sv_score;
static float at_sv_x;
#endif

/* ------------------------------------------------------------------ Hilfen */

static void play(int id, float vol)
{
	if (id >= 0)
		audio_play(id, vol, 0.0f);
}

static void play_pan(int id, float vol, float x)
{
	if (id >= 0)
		audio_play(id, vol, (x - 960.0f) / 1200.0f);
}

static void apply_settings(void)
{
	audio_set_master(S.sfx / 10.0f);
	audio_set_music_master(S.music / 10.0f * 0.8f);
	input_rumble_enable(S.rumble);
	fx_shake_enable(S.shake);
}

static void go(int sc)
{
	next_screen = sc;
}

static float ease_out_back(float x)
{
	const float c1 = 1.70158f, c3 = c1 + 1.0f;

	if (x <= 0.0f) return 0.0f;
	if (x >= 1.0f) return 1.0f;
	return 1.0f + c3 * powf(x - 1.0f, 3.0f) + c1 * powf(x - 1.0f, 2.0f);
}

static void fmt_num(char *buf, int cap, long v)
{
	/* 1234567 -> 1.234.567 (Deutsch) bzw. 1,234,567 */
	char tmp[32];
	int n, i, j = 0, k;

	snprintf(tmp, sizeof(tmp), "%ld", v < 0 ? 0 : v);
	n = (int)strlen(tmp);
	for (i = 0; i < n && j < cap - 2; i++) {
		buf[j++] = tmp[i];
		k = n - 1 - i;
		if (k > 0 && k % 3 == 0)
			buf[j++] = g_lang_sep[S.lang < LANG_COUNT ? S.lang : 1];
	}
	buf[j] = 0;
}

static void ui_ball(int level, float x, float y, float r, float alpha, int glow)
{
	ball_look b;

	memset(&b, 0, sizeof(b));
	b.x = x;
	b.y = y;
	b.r = r;
	b.level = level;
	b.look_x = x + sinf(T * 0.7f + level) * 200.0f;
	b.look_y = y + 150.0f;
	b.alpha = alpha;
	b.blink = fmodf(T + level * 0.77f, 4.3f) < 0.12f;
	b.sq_uy = 1.0f;
	b.id = (float)level;
	if (glow) {
		gfx_blend(GFX_BLEND_ADD);
		draw_ball_glow(&b, T, 0.9f * alpha);
		gfx_blend(GFX_BLEND_ALPHA);
	}
	draw_ball(&b, T);
}

/* Glas-Panel mit leuchtendem Rand */
static void glass(float x, float y, float w, float h, u32 edge, float a)
{
	panel(x, y, w, h, rgba_a(0x0C1030FF, 0.72f * a));
	gfx_blend(GFX_BLEND_ADD);
	panel_edge(x, y, w, h, rgba_a(edge, 0.55f * a));
	gfx_blend(GFX_BLEND_ALPHA);
}

/* Menue-Liste: Zeilen mit leuchtender Auswahl */
static void menu_list(const char *const *items, int n, int sel, float cx, float y, float w, float row_h, float a)
{
	int i;

	for (i = 0; i < n; i++) {
		float ry = y + i * row_h;
		int on = i == sel;

		if (on) {
			float pulse = 0.75f + 0.25f * sinf(T * 5.0f);
			panel(cx - w / 2, ry, w, row_h - 12, rgba_a(0x2A3C9AFF, 0.85f * a));
			gfx_blend(GFX_BLEND_ADD);
			panel_edge(cx - w / 2, ry, w, row_h - 12, rgba_a(0x6FE8FFFF, pulse * a));
			spr(A_GLOW, cx - w / 2 + 40, ry + (row_h - 12) / 2, 90, 90, 0, rgba_a(0x6FE8FFFF, 0.6f * pulse * a));
			gfx_blend(GFX_BLEND_ALPHA);
			float fs = fit_size(56, w - 70, items[i]);
			text_glow(cx, ry + (row_h - 12) / 2 - fs * 0.54f, fs, items[i], rgba_a(0xFFFFFFFF, a), rgba_a(0x6FE8FFFF, a), ALIGN_C);
		} else {
			float fs = fit_size(50, w - 70, items[i]);
			text(cx, ry + (row_h - 12) / 2 - fs * 0.54f, fs, items[i], rgba_a(0xB8C4F0FF, a), ALIGN_C);
		}
	}
}

/* ------------------------------------------------------------------ Laden */

static int load_snd(const char *name)
{
	char p[512], rel[96];

	snprintf(rel, sizeof(rel), "sfx/%s.wav", name);
	return audio_load_wav(sys_path(p, sizeof(p), rel));
}

static void load_sounds(void)
{
	char p[512], n[32];
	int i;

	snd_drop = load_snd("drop");
	snd_land = load_snd("land");
	for (i = 0; i < LEVELS; i++) {
		snprintf(n, sizeof(n), "merge%d", i);
		snd_merge[i] = load_snd(n);
	}
	snd_mega = load_snd("mega");
	snd_combo = load_snd("combo");
	snd_move = load_snd("move");
	snd_ok = load_snd("ok");
	snd_back = load_snd("back");
	snd_warn = load_snd("warn");
	snd_over = audio_load_wav(sys_path(p, sizeof(p), "music/over.wav"));
	snd_win = audio_load_wav(sys_path(p, sizeof(p), "music/win.wav"));
	snd_star = load_snd("star");
	snd_quake = load_snd("quake");
	snd_swap = load_snd("swap");
	snd_bolt = load_snd("bolt");
	snd_power = load_snd("power");
	snd_record = load_snd("record");
	mus_menu = audio_load_wav(sys_path(p, sizeof(p), "music/menu.wav"));
	mus_game = audio_load_wav(sys_path(p, sizeof(p), "music/game.wav"));
	mus_level = audio_load_wav(sys_path(p, sizeof(p), "music/level.wav"));
}

/* ------------------------------------------------------------------ Spiel: Ereignisse */

static const char *power_name(int pw)
{
	switch (pw) {
	case PW_SWAP: return L(S_SWAP);
	case PW_BOLT: return L(S_ZAP);
	default:      return L(S_QUAKE);
	}
}

static void start_game(int stage)
{
	cur_stage = stage;
	game_init(&G, stage, (u32)sys_time_us() ^ 0xA5A5u);
	fx_reset();
	overlay = OV_NONE;
	overlay_t = 0.0f;
	new_record = record_shown = 0;
	best_before = cur_stage < 0 ? (long)S.best_mode[ENDLESS_MODE(cur_stage)] : 0;
	warn_t = 0.0f;
	stars_shown = 0;
	star_t = 0.0f;
	autosave_t = 0.0f;
	S.games++;
}

static const char *sv_file(int slot)
{
	return slot ? "level.sav" : "endless.sav";
}

static void toast(const char *msg)
{
	strncpy(toast_msg, msg, sizeof(toast_msg) - 1);
	toast_msg[sizeof(toast_msg) - 1] = 0;
	toast_t = 2.5f;
}

/* Speicherplaetze von der Platte lesen (Titel/Level-Auswahl zeigen "Fortsetzen") */
static void refresh_saves(void)
{
	char p[512];
	int slot;

	for (slot = 0; slot < 2; slot++) {
		void *data = NULL;
		u32 size = 0;
		int stage = -1;
		long score = 0;

		sv_have[slot] = 0;
		if (fs_read_file(sys_path(p, sizeof(p), sv_file(slot)), &data, &size) == 0) {
			if (game_save_info(data, size, &stage, &score, NULL) == 0 && (slot ? stage >= 0 : stage < 0)) {
				sv_have[slot] = 1;
				sv_score[slot] = score;
				if (slot)
					sv_stage = stage;
			}
			free(data);
		}
	}
}

/* Laufendes Spiel sichern (im Hintergrund, blockiert kein Bild) */
static void save_current(void)
{
	char p[512];
	int n, slot = cur_stage >= 0;

	if (G.state != GS_PLAY)
		return;
	n = game_save(&G, sv_buf, sizeof(sv_buf));
	if (n > 0 && fs_write_file_async(sys_path(p, sizeof(p), sv_file(slot)), sv_buf, (u32)n) == 0) {
		sv_have[slot] = 1;
		sv_score[slot] = G.score;
		if (slot)
			sv_stage = cur_stage;
	}
	autosave_t = 0.0f;
}

static void delete_save(int slot)
{
	char p[512];

	if (sv_have[slot] || fs_exists(sys_path(p, sizeof(p), sv_file(slot))))
		fs_remove(sys_path(p, sizeof(p), sv_file(slot)));
	sv_have[slot] = 0;
	if (slot)
		sv_stage = -1;
}

/* Gespeichertes Spiel laden; es startet pausiert ("Weiter") */
static int resume_game(int slot)
{
	char p[512];
	void *data = NULL;
	u32 size = 0;
	int ok;

	fs_flush();   /* ein gerade erst eingereichtes Sichern zuerst schreiben */
	if (fs_read_file(sys_path(p, sizeof(p), sv_file(slot)), &data, &size) != 0) {
		toast(L(S_NO_SAVE));
		sv_have[slot] = 0;
		return -1;
	}
	ok = game_load(&G, data, size) == 0 && (slot ? G.stage >= 0 : G.stage < 0);
	free(data);
	if (!ok) {
		delete_save(slot);
		toast(L(S_SAVE_DAMAGED));
		return -1;
	}
	cur_stage = G.stage;
	fx_reset();
	overlay = OV_PAUSE;
	sel_ov = 0;
	overlay_t = 0.0f;
	new_record = record_shown = 0;
	best_before = cur_stage < 0 ? (long)S.best_mode[ENDLESS_MODE(cur_stage)] : 0;
	warn_t = autosave_t = 0.0f;
	stars_shown = 0;
	star_t = 0.0f;
	toast(L(S_GAME_LOADED));
	return 0;
}

static void handle_events(game *g, int sound)
{
	int i;
	char buf[48], num[24];

	for (i = 0; i < g->nev; i++) {
		const game_event *e = &g->ev[i];
		u32 col = level_color(e->level, T);

		switch (e->type) {
		case EV_DROP:
			if (sound) play_pan(snd_drop, 0.5f, e->x);
			break;
		case EV_LAND: {
			float v = e->value / 1600.0f;
			if (v > 1.0f) v = 1.0f;
			if (sound) play_pan(snd_land, 0.25f + 0.5f * v, e->x);
			fx_burst(e->x, e->y, 0xA0C8FFFF, 4 + e->level, 160.0f, 10.0f);
			if (sound && e->level >= 6)
				input_rumble(0.15f + 0.05f * (e->level - 6), 0.08f);
			break;
		}
		case EV_MERGE: {
			float r = g_radius[e->level];
			if (sound) play_pan(snd_merge[e->level], 0.75f, e->x);
			fx_burst(e->x, e->y, col, 14 + e->level * 4, 300.0f + e->level * 45.0f, 16.0f + e->level * 2.0f);
			fx_ring(e->x, e->y, r * 0.4f, r * 1.7f, col, 0.5f);
			if (e->level >= 6)
				fx_ring(e->x, e->y, r * 0.8f, r * 2.6f, 0xFFFFFFFF, 0.7f);
			fmt_num(num, sizeof(num), e->value);
			snprintf(buf, sizeof(buf), "+%s", num);
			fx_text(e->x, e->y, buf, col, 40.0f + e->level * 4.0f);
			if (e->level >= 6) fx_shake(3.0f * (e->level - 5));
			if (e->level >= 8) fx_flash(col, 0.12f + 0.04f * (e->level - 8));
			if (sound && e->level >= 5) input_rumble(0.25f + 0.09f * (e->level - 5), 0.12f + 0.03f * (e->level - 5));
			break;
		}
		case EV_MEGA:
			if (sound) play(snd_mega, 1.0f);
			fx_burst(e->x, e->y, 0xFFFFFFFF, 60, 900.0f, 34.0f);
			fx_burst(e->x, e->y, 0xFF5CD1FF, 40, 700.0f, 28.0f);
			fx_burst(e->x, e->y, 0x36D6FFFF, 40, 700.0f, 28.0f);
			fx_ring(e->x, e->y, 60, 700, 0xFFFFFFFF, 1.0f);
			fx_ring(e->x, e->y, 40, 450, 0xFFD21FFF, 0.8f);
			fx_flash(0xFFFFFFFF, 0.7f);
			fx_shake(26.0f);
			fmt_num(num, sizeof(num), e->value);
			snprintf(buf, sizeof(buf), "MEGA! +%s", num);
			fx_text(e->x, e->y - 40, buf, 0xFFD21FFF, 96.0f);
			if (sound) input_rumble(1.0f, 0.7f);
			break;
		case EV_COMBO:
			snprintf(buf, sizeof(buf), L(S_COMBO_POP), e->level);
			fx_text_tag(e->x, e->y - 70, buf, 0xFFD21FFF, 50.0f + e->level * 4.0f, 1);
			if (sound && e->level >= 3) play(snd_combo, 0.6f);
			break;
		case EV_POWER:
			if (e->level < 0) {
				if (sound) play(snd_bolt, 0.8f);
				fx_flash(0x6FE8FFFF, 0.35f);
				fx_shake(10.0f);
				if (sound) input_rumble(0.6f, 0.25f);
			} else {
				if (sound) play(snd_power, 0.7f);
				snprintf(buf, sizeof(buf), "+1 %s", power_name(e->level));
				fx_text(e->x, e->y - 110, buf, 0x6FE8FFFF, 44.0f);
			}
			break;
		case EV_BOLT_HIT:
			fx_burst(e->x, e->y, 0x6FE8FFFF, 16, 420.0f, 18.0f);
			fx_ring(e->x, e->y, 10, 90, 0x6FE8FFFF, 0.35f);
			break;
		case EV_SWAP:
			if (sound) play(snd_swap, 0.7f);
			fx_burst(e->x, e->y, col, 16, 260.0f, 14.0f);
			break;
		case EV_QUAKE:
			if (sound) play(snd_quake, 0.9f);
			fx_shake(28.0f);
			if (sound) input_rumble(0.85f, 0.55f);
			break;
		case EV_WARN:
			if (sound) play(snd_warn, 0.6f);
			break;
		case EV_NO_CHARGE:
			if (sound) play(snd_back, 0.5f);
			break;
		case EV_OVER:
			if (sound && snd_over >= 0) audio_play_music(snd_over, 1.0f);
			if (sound) input_rumble(0.5f, 0.4f);
			break;
		case EV_WON:
			if (sound && snd_win >= 0) audio_play_music(snd_win, 1.0f);
			fx_flash(0xFFD21FFF, 0.3f);
			break;
		}
	}
}

/* Funkeln an grossen Kugeln */
/* Zufall nur fuer Effekte (nie der Spiel-Zufall: der bestimmt die naechsten Kugeln und muss beim Weiterspielen gleich bleiben) */
static float fx_rand(void)
{
	static u32 x = 0x1234567u;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return (x >> 8) * (1.0f / 16777216.0f);
}

static void ambient_sparkles(game *g)
{
	int i;

	for (i = 0; i < MAX_BALLS; i++) {
		const ball *b = &g->balls[i];
		float p;

		if (!b->alive || b->level < 8)
			continue;
		p = b->level == TOP_LEVEL ? 0.35f : b->level == 9 ? 0.22f : 0.08f;
		if (fx_rand() < p) {
			float a = fx_rand() * 6.2831853f, d = b->r * (0.6f + fx_rand() * 0.55f);
			u32 c = b->level == TOP_LEVEL ? hsv_rgba(fx_rand(), 0.5f, 1.0f, 1.0f) : b->level == 9 ? 0xFFE08AFF : 0xFFFFFFFF;
			fx_spark(b->x + cosf(a) * d, b->y + sinf(a) * d, c, 10.0f + fx_rand() * 16.0f, 0.5f + fx_rand() * 0.6f);
		}
	}
}

/* ------------------------------------------------------------------ Spiel: Zeichnen */

static void draw_bucket(const game *g, float alpha)
{
	float xy[8];
	u32 c[4];
	u32 glow = hsv_rgba(0.53f + 0.07f * sinf(T * 0.6f), 0.7f, 1.0f, 1.0f);
	u32 core = rgba_a(0xEFFBFFFF, 0.9f * alpha);
	float o = 12.0f;
	int i;

	/* Glas */
	xy[0] = g->lt_x; xy[1] = g->rim_y;
	xy[2] = g->rt_x; xy[3] = g->rim_y;
	xy[4] = g->rb_x; xy[5] = g->floor_y;
	xy[6] = g->lb_x; xy[7] = g->floor_y;
	c[0] = c[1] = rgba_a(0x2A3C8AFF, 0.16f * alpha);
	c[2] = c[3] = rgba_a(0x1A2050FF, 0.42f * alpha);
	gfx_quad_color(xy, c);

	gfx_blend(GFX_BLEND_ADD);
	/* Gefahrenlinie */
	{
		float k = g->danger_t > 0.0f ? (0.5f + 0.5f * sinf(T * 14.0f)) : 0.0f;
		u32 dc = rgba_mix(0xFF4A6AFF, 0xFF2030FF, k);
		float a = (0.22f + 0.7f * (g->danger_t > 0.0f ? (0.4f + 0.6f * k) : 0.0f)) * alpha;
		float x;

		for (x = g->lt_x + 10.0f; x < g->rt_x - 30.0f; x += 46.0f)
			neon_line(x, g->danger_y, x + 24.0f, g->danger_y, 22.0f, rgba_a(dc, a), rgba_a(0xFFFFFFFF, a * 0.6f));
	}
	/* Waende */
	for (i = 0; i < 2; i++) {
		float w = i == 0 ? 70.0f : 30.0f;
		u32 gc = rgba_a(glow, (i == 0 ? 0.45f : 0.8f) * alpha);
		u32 cc = i == 0 ? 0 : core;

		neon_line(g->lt_x - o, g->rim_y - 14, g->lb_x - o, g->floor_y + o, w, gc, cc);
		neon_line(g->lb_x - o, g->floor_y + o, g->rb_x + o, g->floor_y + o, w, gc, cc);
		neon_line(g->rb_x + o, g->floor_y + o, g->rt_x + o, g->rim_y - 14, w, gc, cc);
	}
	spr(A_DOT, g->lt_x - o, g->rim_y - 14, 60, 60, 0, rgba_a(0xFFFFFFFF, 0.9f * alpha));
	spr(A_DOT, g->rt_x + o, g->rim_y - 14, 60, 60, 0, rgba_a(0xFFFFFFFF, 0.9f * alpha));
	gfx_blend(GFX_BLEND_ALPHA);

	/* Stifte */
	for (i = 0; i < g->npegs; i++) {
		const peg *p = &g->pegs[i];
		gfx_blend(GFX_BLEND_ADD);
		spr(A_GLOW, p->x, p->y, p->r * 5.0f, p->r * 5.0f, 0, rgba_a(0xFF5CD1FF, 0.5f * alpha));
		gfx_blend(GFX_BLEND_ALPHA);
		spr(A_BODY, p->x, p->y, p->r * 2.03f, p->r * 2.03f, 0, rgba_a(0x6A5A8AFF, alpha));
		spr(A_SHINE, p->x, p->y, p->r * 2.03f, p->r * 2.03f, 0, rgba_a(0xFFFFFFFF, 0.8f * alpha));
		gfx_blend(GFX_BLEND_ADD);
		spr(A_RING, p->x, p->y, p->r * 2.6f, p->r * 2.6f, 0, rgba_a(0xFF5CD1FF, 0.9f * alpha));
		gfx_blend(GFX_BLEND_ALPHA);
	}
}

static float held_prev_x = 960.0f;

static void draw_world(game *g, int show_held, float alpha)
{
	ball_look looks[MAX_BALLS];
	int n = 0, i, danger = g->danger_t > 0.25f;
	ball_look held;
	float held_r = g_radius[g->cur] * ease_out_back(g->cur_pop);

	draw_bucket(g, alpha);

	for (i = 0; i < MAX_BALLS; i++)
		if (g->balls[i].alive) {
			ball_look_from(&looks[n], &g->balls[i], g, T, danger);
			looks[n].alpha = alpha;
			n++;
		}
	memset(&held, 0, sizeof(held));
	held.x = g->aim_x;
	held.y = g->drop_y + sinf(T * 3.0f) * 6.0f;   /* wippt */
	held.r = held_r;
	held.sq_uy = 1.0f;
	held.id = 7.0f;
	held.squash = 0.035f * sinf(T * 6.0f);
	held.vx = (g->aim_x - held_prev_x) * 60.0f;   /* zieht beim Schieben in die Laenge */
	held_prev_x = g->aim_x;
	held.level = g->cur;
	held.look_x = g->aim_x + sinf(T * 1.3f) * 80.0f;
	held.look_y = g->floor_y;
	held.alpha = alpha;
	held.blink = fmodf(T, 3.7f) < 0.12f;

	gfx_blend(GFX_BLEND_ADD);
	/* Zielhilfe: wandernde Punkte bis zur Landestelle */
	if (show_held && g->state == GS_PLAY && held_r > 2.0f) {
		float land = game_aim_land_y(g), y;
		u32 c = level_color(g->cur, T);

		for (y = g->drop_y + held_r + fmodf(T * 70.0f, 34.0f); y < land; y += 34.0f)
			spr(A_DOT, g->aim_x, y, 16, 16, 0, rgba_a(c, 0.55f * alpha));
		spr(A_RING, g->aim_x, land, held_r * 2.1f, held_r * 0.5f, 0, rgba_a(c, 0.35f * alpha));
	}
	for (i = 0; i < n; i++)
		draw_ball_glow(&looks[i], T, 1.0f);
	if (show_held && g->state == GS_PLAY && held_r > 2.0f)
		draw_ball_glow(&held, T, 1.0f);
	gfx_blend(GFX_BLEND_ALPHA);

	for (i = 0; i < n; i++)
		draw_ball(&looks[i], T);
	if (show_held && g->state == GS_PLAY && held_r > 2.0f)
		draw_ball(&held, T);
}

static void stage_goal_text(int st, char *buf, int cap)
{
	const stage_def *d = &g_stages[st];
	char n[24];

	fmt_num(n, sizeof(n), d->target);
	switch (d->goal) {
	case G_LEVEL: snprintf(buf, cap, "%s", L(S_REACH)); break;
	case G_SCORE: snprintf(buf, cap, L(S_POINTS_FMT), n); break;
	case G_TIME_SCORE: snprintf(buf, cap, L(S_POINTS_IN_TIME), n, d->time_limit); break;
	case G_DROPS_LEVEL: snprintf(buf, cap, L(S_WITH_DROPS), d->drop_limit); break;
	default: buf[0] = 0; break;
	}
}

static void draw_hud(game *g)
{
	char buf[96], num[32];
	float x = 48, w = 404, y;
	int i;

	/* links: Logo, Punkte */
	text_wave(x + w / 2, 40, 74, "TEEpy Blobs", T, ALIGN_C);
	glass(x, 150, w, 250, 0x6FE8FFFF, 1.0f);
	text(x + w / 2, 172, fit_size(38, w - 30, L(S_SCORE)), L(S_SCORE), 0x9FB4E8FF, ALIGN_C);
	fmt_num(num, sizeof(num), g->score);
	/* TEE 17.12.: die Punktzahl war zu grell - weicher Kern, gedaempftes Leuchten */
	text_glow(x + w / 2, 218, fit_size(96, w - 30, num), num, 0xDDEBFFFF, rgba_a(0x4FB8E8FF, 0.42f), ALIGN_C);
	if (cur_stage < 0) {
		long rec = (long)S.best_mode[ENDLESS_MODE(cur_stage)], best = rec > g->score ? rec : g->score;
		fmt_num(num, sizeof(num), best);
		snprintf(buf, sizeof(buf), L(S_BEST_FMT), num);
	} else {
		snprintf(buf, sizeof(buf), L(S_STAGE_BEST), "");
		fmt_num(num, sizeof(num), (long)S.stage_best[cur_stage]);
		snprintf(buf, sizeof(buf), L(S_STAGE_BEST), num);
	}
	text(x + w / 2, 336, fit_size(40, w - 30, buf), buf, 0xFFD86AFF, ALIGN_C);
	if (cur_stage < 0) {
		/* Endlos: Schwierigkeit als Schild */
		int m = ENDLESS_MODE(cur_stage);
		glass(x, 420, w, 76, g_mode_col[m], 1.0f);
		text_glow(x + w / 2, 432, fit_size(46, w - 40, L(g_mode_name[m])), L(g_mode_name[m]), 0xFFFFFFFF, rgba_a(g_mode_col[m], 0.6f), ALIGN_C);
	}

	/* Level-Ziel */
	y = 430;
	if (cur_stage >= 0) {
		const stage_def *d = &g_stages[cur_stage];
		float h = 300;

		glass(x, y, w, h, 0xFF5CD1FF, 1.0f);
		snprintf(buf, sizeof(buf), "Level %d", cur_stage + 1);
		text(x + w / 2, y + 18, 36, buf, 0xFFB8EAFF, ALIGN_C);
		text_glow(x + w / 2, y + 58, fit_size(48, w - 30, L(S_STAGE_0 + cur_stage)), L(S_STAGE_0 + cur_stage), 0xFFFFFFFF, 0xFF5CD1FF, ALIGN_C);
		stage_goal_text(cur_stage, buf, sizeof(buf));
		text(x + w / 2, y + 122, fit_size(40, w - 30, buf), buf, 0xD8E0FFFF, ALIGN_C);
		if (d->goal == G_LEVEL || d->goal == G_DROPS_LEVEL) {
			ui_ball(d->target, x + w / 2, y + 222, 46, 1.0f, 1);
		} else {
			/* Fortschrittsbalken */
			float k = (float)g->score / d->target;
			if (k > 1.0f) k = 1.0f;
			panel(x + 40, y + 222, w - 80, 34, 0x1A2050FF);
			if (k > 0.02f) {
				panel(x + 40, y + 222, (w - 80) * k, 34, 0xFF5CD1FF);
				gfx_blend(GFX_BLEND_ADD);
				panel(x + 40, y + 222, (w - 80) * k, 34, rgba_a(0xFFFFFFFF, 0.2f + 0.1f * sinf(T * 4)));
				gfx_blend(GFX_BLEND_ALPHA);
			}
		}
		if (d->goal == G_TIME_SCORE) {
			int left = (int)ceilf(d->time_limit - g->time);
			if (left < 0) left = 0;
			snprintf(buf, sizeof(buf), L(S_TIME_FMT), left);
			text_glow(x + w / 2, y + h + 20, 56, buf, left <= 10 ? 0xFF8A8AFF : 0xFFFFFFFF, left <= 10 ? 0xFF3B3BFF : 0x6FE8FFFF, ALIGN_C);
		} else if (d->goal == G_DROPS_LEVEL) {
			int left = d->drop_limit - g->drops;
			if (left < 0) left = 0;
			snprintf(buf, sizeof(buf), L(S_DROPS_LEFT), left);
			text_glow(x + w / 2, y + h + 20, 56, buf, left <= 5 ? 0xFF8A8AFF : 0xFFFFFFFF, left <= 5 ? 0xFF3B3BFF : 0x6FE8FFFF, ALIGN_C);
		}
	}

	/* Kombo */
	if (g->combo >= 2 && g->combo_t > 0.0f) {
		float k = g->combo_t / 1.35f, s = 64 + 10 * sinf(T * 12);
		snprintf(buf, sizeof(buf), L(S_COMBO_FMT), g->combo);
		text_glow(x + w / 2, cur_stage >= 0 ? 830 : 540, fit_size(s, w - 20, buf), buf, rgba_a(0xFFFFFFFF, k), rgba_a(0xFFD21FFF, k), ALIGN_C);
	}

	/* Steuerung unten links */
	y = 960;
	button_hint(x + 10, y, BTN_STICK, L(S_AIM), fit_size(32, 140, L(S_AIM)), 0xC8D0F0FF);
	button_hint(x + 210, y, BTN_X, L(S_DROP), fit_size(32, 140, L(S_DROP)), 0xC8D0F0FF);
	button_hint(x + 10, y + 54, BTN_START, L(S_PAUSE), 32, 0xC8D0F0FF);

	/* rechts: naechste Kugel */
	x = 1468;
	glass(x, 40, w, 300, 0xFFD21FFF, 1.0f);
	text(x + w / 2, 60, fit_size(38, w - 30, L(S_NEXT)), L(S_NEXT), 0xFFE7A0FF, ALIGN_C);
	{
		float r = g_radius[g->next];
		if (r > 100) r = 100;
		ui_ball(g->next, x + w / 2, 210, r, 1.0f, 1);
	}

	/* Entwicklung */
	glass(x, 370, w, 250, 0x9B5CFFFF, 1.0f);
	text(x + w / 2, 386, fit_size(34, w - 30, L(S_EVOLUTION)), L(S_EVOLUTION), 0xD8C4FFFF, ALIGN_C);
	for (i = 0; i < LEVELS; i++) {
		int row = i < 6 ? 0 : 1, col = row ? i - 6 : i;
		float bx = x + (row ? 72 : 42) + col * 64, by = 470 + row * 84;
		float r = 18 + i * 1.6f;
		int reached = i <= g->best_level || i <= 4;

		ui_ball(i, bx, by, r, reached ? 1.0f : 0.28f, reached && i >= 5);
	}

	/* Power-ups */
	glass(x, 650, w, 300, 0x7CFF4FFF, 1.0f);
	text(x + w / 2, 666, 34, "POWER-UPS", 0xC8FFB0FF, ALIGN_C);
	{
		static const int btn[PW_COUNT] = { BTN_SQ, BTN_TRI, BTN_R1 };
		static const int icon[PW_COUNT] = { A_ICON_SWAP, A_ICON_BOLT, A_ICON_QUAKE };
		static const u32 col[PW_COUNT] = { 0xFF69F8FF, 0x6FE8FFFF, 0xFFD21FFF };

		for (i = 0; i < PW_COUNT; i++) {
			float ry = 724 + i * 72;
			int k, have = g->charges[i] > 0;
			u32 tc = have ? 0xFFFFFFFF : 0x7880A0FF;

			gfx_blend(GFX_BLEND_ADD);
			if (have)
				spr(A_GLOW, x + 56, ry + 22, 90, 90, 0, rgba_a(col[i], 0.5f));
			gfx_blend(GFX_BLEND_ALPHA);
			spr(icon[i], x + 56, ry + 22, 52, 52, 0, have ? col[i] : 0x60688AFF);
			text(x + 98, ry, fit_size(38, 165, power_name(i)), power_name(i), tc, ALIGN_L);
			button_hint(x + 270, ry - 2, btn[i], NULL, 36, tc);
			for (k = 0; k < 3; k++)
				spr(A_DISC, x + 350 + k * 18, ry + 22, 13, 13, 0, k < g->charges[i] ? col[i] : 0x343A5AFF);
		}
	}
}

/* ------------------------------------------------------------------ Bildschirme */

enum { TI_CONTINUE, TI_ENDLESS, TI_LEVELS, TI_SETTINGS, TI_HELP, TI_QUIT };

/* Eintraege des Titelmenues (mit Spielstand zuerst "Fortsetzen") */
static int title_items(int *ids)
{
	int n = 0;

	if (sv_have[0])
		ids[n++] = TI_CONTINUE;
	ids[n++] = TI_ENDLESS;
	ids[n++] = TI_LEVELS;
	ids[n++] = TI_SETTINGS;
	ids[n++] = TI_HELP;
	ids[n++] = TI_QUIT;
	return n;
}

static void title_update(u32 pr)
{
	int ids[6], n = title_items(ids);

	if (sel_title >= n)
		sel_title = 0;
	if (pr & IN_UP) { sel_title = (sel_title + n - 1) % n; confirm_new = 0; play(snd_move, 0.5f); }
	if (pr & IN_DOWN) { sel_title = (sel_title + 1) % n; confirm_new = 0; play(snd_move, 0.5f); }
	if (pr & IN_CROSS) {
		switch (ids[sel_title]) {
		case TI_CONTINUE:
			play(snd_ok, 0.7f);
			if (resume_game(0) == 0)
				go(SC_GAME);
			break;
		case TI_ENDLESS:
			play(snd_ok, 0.7f);
			confirm_new = 0;
			for (sel_mode = 0; sel_mode < ENDLESS_MODES - 1 && g_mode_order[sel_mode] != S.last_mode; sel_mode++)
				;
			go(SC_MODE);
			break;
		case TI_LEVELS: play(snd_ok, 0.7f); go(SC_STAGES); break;
		case TI_SETTINGS: play(snd_ok, 0.7f); go(SC_SETTINGS); sel_set = 0; confirm_reset = 0; break;
		case TI_HELP: play(snd_ok, 0.7f); go(SC_HELP); break;
		case TI_QUIT: play(snd_ok, 0.7f); quit_req = 1; break;
		}
	}
	if (pr & IN_CIRCLE)
		confirm_new = 0;
}

static void title_draw(void)
{
	const char *items[6];
	char buf[64], num[24], cont[64];
	int ids[6], n = title_items(ids), i;
	float rh = n > 5 ? 88.0f : 100.0f, y0 = 340.0f;

	fmt_num(num, sizeof(num), sv_score[0]);
	snprintf(cont, sizeof(cont), L(S_CONTINUE_FMT), num);
	for (i = 0; i < n; i++) {
		switch (ids[i]) {
		case TI_CONTINUE: items[i] = cont; break;
		case TI_ENDLESS:
			items[i] = !sv_have[0] ? L(S_ENDLESS) : L(S_NEW_ENDLESS);
			break;
		case TI_LEVELS: items[i] = L(S_LEVEL_MODE); break;
		case TI_SETTINGS: items[i] = L(S_SETTINGS); break;
		case TI_HELP: items[i] = L(S_HELP); break;
		default: items[i] = L(S_QUIT); break;
		}
	}

	gfx_set_offset(400, 0);
	draw_world(&D, 0, 0.85f);
	fx_draw();
	gfx_set_offset(0, 0);

	text_wave(560, 90, 150, "TEEpy Blobs", T, ALIGN_C);
	text(560, 270, fit_size(40, 900, L(S_TAGLINE)), L(S_TAGLINE), 0xC8D4FFFF, ALIGN_C);
	glass(220, y0, 680, n * rh + 40, 0x6FE8FFFF, 1.0f);
	menu_list(items, n, sel_title, 560, y0 + 24, 620, rh, 1.0f);
	{
		u32 b = 0;
		for (i = 0; i < ENDLESS_MODES; i++)
			if (S.best_mode[i] > b)
				b = S.best_mode[i];
		fmt_num(num, sizeof(num), (long)b);
	}
	snprintf(buf, sizeof(buf), L(S_BEST_FMT), num);
	text_glow(560, y0 + n * rh + 70, 48, buf, 0xFFE7A0FF, 0xFFC640FF, ALIGN_C);
	button_hint(60, 1010, BTN_X, L(S_SELECT), 30, 0xA8B4E0FF);
	/* links unten in der Menue-Spalte (rechts steht der Demo-Becher) */
	text_glow(880, 1012, 32, "linktr.ee/theersysending", 0xE8F0FFFF, rgba_a(0xFF5CD1FF, 0.5f), ALIGN_R);
	text(880, 974, 24, "v" VERSION, 0x7080B0FF, ALIGN_R);
}

/* ------------------------------------------------------------------ Startbildschirm (bei jedem Start) */

#define SPLASH_SKIP 1.2f    /* so lange laesst er sich nicht wegdruecken */
#define SPLASH_AUTO 12.0f   /* danach geht es von selbst weiter */

/* ------------------------------------------------------------------ Sprache waehlen (erster Start) */

#define LANG_COLS 3

/* Pfeile bewegen die Auswahl, der Bildschirm wechselt sofort in die markierte Sprache; X speichert die Wahl */
static void lang_update(u32 pr)
{
	int i = S.lang < LANG_COUNT ? S.lang : 1, rows = (LANG_COUNT + LANG_COLS - 1) / LANG_COLS, old = i;

	if (next_screen >= 0)
		return;
	if (pr & IN_LEFT) i = (i % LANG_COLS) ? i - 1 : i + LANG_COLS - 1;
	if (pr & IN_RIGHT) i = (i % LANG_COLS) != LANG_COLS - 1 ? i + 1 : i - (LANG_COLS - 1);
	if (pr & IN_UP) i = (i - LANG_COLS + rows * LANG_COLS) % (rows * LANG_COLS);
	if (pr & IN_DOWN) i = (i + LANG_COLS) % (rows * LANG_COLS);
	if (i >= LANG_COUNT)
		i = old;
	if (i != old) {
		S.lang = (u8)i;
		play(snd_move, 0.5f);
	}
	if (pr & (IN_CROSS | IN_START)) {
		S.lang_chosen = 1;
		save_write(&S);
		play(snd_ok, 0.7f);
		splash_t = 0.0f;
		go(SC_SPLASH);
	}
}

static void lang_draw(void)
{
	float cw = 480, ch = 118, gx = 40, gy = 30, x0 = (1920 - (LANG_COLS * cw + (LANG_COLS - 1) * gx)) / 2, y0 = 250;
	int i, sel = S.lang < LANG_COUNT ? S.lang : 1;

	text_wave(960, 34, 100, "TEEpy Blobs", T, ALIGN_C);
	text_glow(960, 150, fit_size(64, 1500, L(S_LANGUAGE)), L(S_LANGUAGE), 0xFFFFFFFF, rgba_a(0x6FE8FFFF, 0.6f), ALIGN_C);
	for (i = 0; i < LANG_COUNT; i++) {
		float x = x0 + (i % LANG_COLS) * (cw + gx), y = y0 + (i / LANG_COLS) * (ch + gy);
		int on = i == sel;
		float pulse = 0.7f + 0.3f * sinf(T * 5.0f);

		panel(x, y, cw, ch, rgba_a(on ? 0x2A3C9AFF : 0x101642FF, 0.88f));
		gfx_blend(GFX_BLEND_ADD);
		panel_edge(x, y, cw, ch, rgba_a(on ? 0x6FE8FFFF : 0x5060B0FF, on ? pulse : 0.4f));
		if (on)
			spr(A_GLOW, x + cw / 2, y + ch / 2, cw * 1.4f, ch * 2.2f, 0, rgba_a(0x6FE8FFFF, 0.18f * pulse));
		gfx_blend(GFX_BLEND_ALPHA);
		if (on)
			text_glow(x + cw / 2, y + ch / 2 - 33, fit_size(60, cw - 40, g_lang_name[i]), g_lang_name[i], 0xFFFFFFFF,
				  rgba_a(0x6FE8FFFF, 0.6f), ALIGN_C);
		else
			text(x + cw / 2, y + ch / 2 - 29, fit_size(52, cw - 40, g_lang_name[i]), g_lang_name[i], 0xB8C4F0FF, ALIGN_C);
	}
	button_hint(60, 1010, BTN_DPAD, "", 32, 0xA8B4E0FF);
	button_hint(160, 1010, BTN_X, L(S_SELECT), 32, 0xA8B4E0FF);
}

static void splash_update(u32 pr)
{
	splash_t += dt_frame;
	if (next_screen >= 0)
		return;
	if ((splash_t > SPLASH_SKIP && (pr & (IN_CROSS | IN_START | IN_CIRCLE))) || splash_t > SPLASH_AUTO) {
		play(snd_ok, 0.6f);
		go(SC_TITLE);
	}
}

static void splash_draw(void)
{
	static const char *const url[2] = { "linktr.ee/theersysending", "bero-host.de/spenden/x8atfjdyolqr" };
	int k;

	text_wave(960, 36, 130, "TEEpy Blobs", T, ALIGN_C);
	text(960, 196, fit_size(42, 1500, L(S_FREE_GAME)), L(S_FREE_GAME), 0xC8D4FFFF, ALIGN_C);
	for (k = 0; k < 2; k++) {
		float w = 580, h = 620, x = k ? 1010 : 330, y = 280;
		u32 col = k ? 0xFFD21FFF : 0xFF5CD1FF;
		const char *title = k ? L(S_SUPPORT) : L(S_MORE_FROM);
		float pulse = 0.85f + 0.15f * sinf(T * 3.0f + k);

		glass(x, y, w, h, col, 1.0f);
		text_glow(x + w / 2, y + 26, fit_size(48, w - 50, title), title, 0xFFFFFFFF, rgba_a(col, 0.6f), ALIGN_C);
		gfx_blend(GFX_BLEND_ADD);
		spr(A_GLOW, x + w / 2, y + 290, 520, 520, 0, rgba_a(col, 0.28f * pulse));
		gfx_blend(GFX_BLEND_ALPHA);
		panel(x + w / 2 - 168, y + 122, 336, 336, 0xFFFFFFFF);
		draw_qr(k ? 0 : 1, x + w / 2, y + 290, 296, 1.0f);   /* 1:1 (8 px je Modul), scharf */
		text_glow(x + w / 2, y + 500, fit_size(36, w - 40, url[k]), url[k], 0xF0F4FFFF, rgba_a(col, 0.45f), ALIGN_C);
	}
	text(960, 926, fit_size(38, 1500, L(S_SCAN)), L(S_SCAN), 0xA8B4E0FF, ALIGN_C);
	if (splash_t > SPLASH_SKIP) {
		float a = splash_t - SPLASH_SKIP < 0.3f ? (splash_t - SPLASH_SKIP) / 0.3f : 1.0f;
		float wbtn = 50 + text_width(36, L(S_GO_ON)) + 10;
		button_hint(960 - wbtn / 2, 994, BTN_X, L(S_GO_ON), 36, rgba_a(0xE8F0FFFF, a));
	}
}

/* ------------------------------------------------------------------ Endlos: Schwierigkeit waehlen */

/* kleiner Becher als Vorschau (Neonlinien), unten Mitte (cx, fy), Massstab k */
static void mini_bucket(const stage_def *st, float cx, float fy, float k, u32 col, float t)
{
	float tw = st->top_w * k * 0.5f, bw = st->bot_w * k * 0.5f, ry = fy - st->height * k;
	int i;

	gfx_blend(GFX_BLEND_ADD);
	neon_line(cx - tw, ry, cx - bw, fy, 22, rgba_a(col, 0.8f), 0xEFFBFFE0);
	neon_line(cx - bw, fy, cx + bw, fy, 22, rgba_a(col, 0.8f), 0xEFFBFFE0);
	neon_line(cx + bw, fy, cx + tw, ry, 22, rgba_a(col, 0.8f), 0xEFFBFFE0);
	if (!st->nolimit) {
		float x;
		for (x = cx - tw + 6; x < cx + tw - 14; x += 22)
			neon_line(x, ry + 4, x + 10, ry + 4, 10, rgba_a(0xFF4A6AFF, 0.7f), 0);
	}
	gfx_blend(GFX_BLEND_ALPHA);
	/* ein paar Kugeln; bei Ohne Limit ein Turm ueber den Rand */
	for (i = 0; i < (st->nolimit ? 7 : 4); i++) {
		static const float px[7] = { -0.55f, 0.1f, 0.6f, -0.2f, 0.35f, 0.05f, -0.1f };
		static const float py[7] = { 0.18f, 0.2f, 0.16f, 0.5f, 0.52f, 0.9f, 1.25f };
		static const int lv[7] = { 3, 5, 2, 4, 1, 3, 2 };
		float r = g_radius[lv[i]] * k * 1.1f;

		ui_ball(lv[i], cx + px[i] * bw, fy - r - py[i] * st->height * k * 0.6f + sinf(t * 2.0f + i) * 2.0f, r, 1.0f, 0);
	}
}

static void mode_update(u32 pr)
{
	if (pr & IN_LEFT) { sel_mode = (sel_mode + ENDLESS_MODES - 1) % ENDLESS_MODES; confirm_new = 0; play(snd_move, 0.5f); }
	if (pr & IN_RIGHT) { sel_mode = (sel_mode + 1) % ENDLESS_MODES; confirm_new = 0; play(snd_move, 0.5f); }
	if (pr & IN_CIRCLE) { play(snd_back, 0.6f); confirm_new = 0; go(SC_TITLE); }
	if (pr & IN_CROSS) {
		int m = g_mode_order[sel_mode];

		if (sv_have[0] && !confirm_new) {   /* ein neues Spiel ersetzt den gespeicherten Stand: erst nachfragen */
			confirm_new = 1;
			play(snd_warn, 0.5f);
			return;
		}
		play(snd_ok, 0.7f);
		confirm_new = 0;
		delete_save(0);
		S.last_mode = (u8)m;
		start_game(ENDLESS_STAGE(m));
		go(SC_GAME);
	}
}

static void mode_draw(void)
{
	float cw = 410, ch = 680, gap = 32, x0 = (1920 - (4 * cw + 3 * gap)) / 2, y0 = 190;
	char buf[96], num[24];
	int i;

	text_glow(960, 46, fit_size(96, 1500, L(S_DIFFICULTY)), L(S_DIFFICULTY), 0xFFFFFFFF, 0x6FE8FFFF, ALIGN_C);
	for (i = 0; i < ENDLESS_MODES; i++) {
		int m = g_mode_order[i], on = i == sel_mode;
		const stage_def *st = &g_endless_modes[m];
		float x = x0 + i * (cw + gap), pulse = 0.7f + 0.3f * sinf(T * 5.0f);
		u32 col = g_mode_col[m];

		panel(x, y0, cw, ch, rgba_a(on ? 0x24307EFF : 0x101642FF, 0.88f));
		gfx_blend(GFX_BLEND_ADD);
		panel_edge(x, y0, cw, ch, rgba_a(on ? col : 0x5060B0FF, on ? pulse : 0.45f));
		if (on)
			spr(A_GLOW, x + cw / 2, y0 + ch / 2, cw * 1.6f, ch * 1.3f, 0, rgba_a(col, 0.16f * pulse));
		gfx_blend(GFX_BLEND_ALPHA);
		text_glow(x + cw / 2, y0 + 22, fit_size(62, cw - 36, L(g_mode_name[m])), L(g_mode_name[m]), 0xFFFFFFFF,
			  rgba_a(col, 0.65f), ALIGN_C);
		mini_bucket(st, x + cw / 2, y0 + 360, 0.3f, col, T);
		text(x + cw / 2, y0 + 400, fit_size(32, cw - 40, L(g_mode_desc[m])), L(g_mode_desc[m]), 0xD8E0FFFF, ALIGN_C);
		if (on && confirm_new) {
			text(x + cw / 2, y0 + ch - 76, fit_size(32, cw - 30, L(S_SURE)), L(S_SURE), 0xFF8A8AFF, ALIGN_C);
		} else {
			fmt_num(num, sizeof(num), (long)S.best_mode[m]);
			snprintf(buf, sizeof(buf), L(S_BEST_FMT), num);
			text_glow(x + cw / 2, y0 + ch - 76, fit_size(38, cw - 30, buf), buf, 0xFFE7A0FF, rgba_a(0xFFC640FF, 0.5f), ALIGN_C);
		}
	}
	button_hint(60, 1010, BTN_X, L(S_PLAY), 32, 0xA8B4E0FF);
	button_hint(330, 1010, BTN_O, L(S_BACK), 32, 0xA8B4E0FF);
}

static void stages_update(u32 pr)
{
	if (pr & IN_LEFT) { sel_stage = (sel_stage + STAGES - 1) % STAGES; play(snd_move, 0.5f); }
	if (pr & IN_RIGHT) { sel_stage = (sel_stage + 1) % STAGES; play(snd_move, 0.5f); }
	if (pr & (IN_UP | IN_DOWN)) { sel_stage = (sel_stage + 5) % STAGES; play(snd_move, 0.5f); }
	if (pr & IN_CIRCLE) { play(snd_back, 0.6f); go(SC_TITLE); }
	if (pr & IN_CROSS) {
		if (sv_have[1] && sv_stage == sel_stage) {
			play(snd_ok, 0.7f);
			if (resume_game(1) == 0)
				go(SC_GAME);
		} else if (sel_stage < S.unlocked) {
			play(snd_ok, 0.7f);
			start_game(sel_stage);
			go(SC_GAME);
		} else {
			play(snd_back, 0.6f);
		}
	}
}

static void stages_draw(void)
{
	int i, k;
	char buf[96];
	float cw = 316, ch = 380, gap = 34, x0 = (1920 - (5 * cw + 4 * gap)) / 2;

	text_glow(960, 50, 96, L(S_LEVEL_MODE), 0xFFFFFFFF, 0xFF5CD1FF, ALIGN_C);
	for (i = 0; i < STAGES; i++) {
		float x = x0 + (i % 5) * (cw + gap), y = 200 + (i / 5) * (ch + 40);
		int on = i == sel_stage, locked = i >= S.unlocked;
		float pulse = 0.7f + 0.3f * sinf(T * 5.0f);
		const stage_def *d = &g_stages[i];

		panel(x, y, cw, ch, rgba_a(on ? 0x24307EFF : 0x101642FF, 0.88f));
		gfx_blend(GFX_BLEND_ADD);
		panel_edge(x, y, cw, ch, rgba_a(on ? 0xFF5CD1FF : 0x5060B0FF, on ? pulse : 0.45f));
		if (on)
			spr(A_GLOW, x + cw / 2, y + ch / 2, cw * 1.6f, ch * 1.4f, 0, rgba_a(0xFF5CD1FF, 0.18f * pulse));
		gfx_blend(GFX_BLEND_ALPHA);
		snprintf(buf, sizeof(buf), "%d", i + 1);
		text_glow(x + cw / 2, y + 14, 84, buf, locked ? 0x8088A8FF : 0xFFFFFFFF, locked ? 0x40486AFF : 0x6FE8FFFF, ALIGN_C);
		text(x + cw / 2, y + 112, fit_size(36, cw - 24, L(S_STAGE_0 + i)), L(S_STAGE_0 + i), locked ? 0x8088A8FF : 0xFFFFFFFF, ALIGN_C);
		if (locked) {
			spr(A_LOCK, x + cw / 2, y + 250, 90, 90, 0, 0x8088A8FF);
		} else if (sv_have[1] && sv_stage == i) {
			/* gespeichertes Spiel dieses Levels */
			char num[24];
			fmt_num(num, sizeof(num), sv_score[1]);
			text_glow(x + cw / 2, y + 170, 40, L(S_SAVED), 0xFFFFFFFF, 0x7CFF4FFF, ALIGN_C);
			snprintf(buf, sizeof(buf), L(S_POINTS_FMT), num);
			text(x + cw / 2, y + 226, 34, buf, 0xC8FFB0FF, ALIGN_C);
			text(x + cw / 2, y + 300, 30, L(S_X_CONTINUE), 0xC8D0F0FF, ALIGN_C);
		} else {
			stage_goal_text(i, buf, sizeof(buf));
			text(x + cw / 2, y + 168, fit_size(30, cw - 24, buf), buf, 0xC8D0F0FF, ALIGN_C);
			if (d->goal == G_LEVEL || d->goal == G_DROPS_LEVEL)
				ui_ball(d->target, x + cw / 2, y + 258, 40, 1.0f, on);
			for (k = 0; k < 3; k++) {
				int got = k < S.stars[i];
				gfx_blend(GFX_BLEND_ADD);
				if (got) spr(A_GLOW, x + cw / 2 + (k - 1) * 66, y + 336, 80, 80, 0, rgba_a(0xFFD21FFF, 0.5f));
				gfx_blend(GFX_BLEND_ALPHA);
				spr(got ? A_STAR : A_STAR_OUT, x + cw / 2 + (k - 1) * 66, y + 336, 54, 54, 0, got ? 0xFFD21FFF : 0x5A6290FF);
			}
		}
	}
	button_hint(60, 1010, BTN_X, L(S_PLAY), 32, 0xA8B4E0FF);
	button_hint(330, 1010, BTN_O, L(S_BACK), 32, 0xA8B4E0FF);
}

#define SET_ROWS 7
static void settings_update(u32 pr, u32 rep)
{
	int d = 0;

	if (rep & IN_UP) { sel_set = (sel_set + SET_ROWS - 1) % SET_ROWS; confirm_reset = 0; play(snd_move, 0.5f); }
	if (rep & IN_DOWN) { sel_set = (sel_set + 1) % SET_ROWS; confirm_reset = 0; play(snd_move, 0.5f); }
	if (rep & IN_LEFT) d = -1;
	if (rep & IN_RIGHT) d = 1;
	if ((pr & IN_CROSS) && sel_set >= 2 && sel_set <= 4) d = 1;
	if (d) {
		switch (sel_set) {
		case 0: { int v = S.music + d; if (v >= 0 && v <= 10) S.music = (u8)v; break; }
		case 1: { int v = S.sfx + d; if (v >= 0 && v <= 10) S.sfx = (u8)v; break; }
		case 2: S.rumble = !S.rumble; if (S.rumble) { apply_settings(); input_rumble(0.6f, 0.25f); } break;
		case 3: S.shake = !S.shake; break;
		case 4: S.lang = (u8)((S.lang + d + LANG_COUNT) % LANG_COUNT); S.lang_chosen = 1; break;
		}
		if (sel_set <= 4) {
			apply_settings();
			play(snd_move, 0.6f);
		}
	}
	if (pr & IN_CROSS) {
		if (sel_set == 5) {
			if (!confirm_reset) {
				confirm_reset = 1;
				play(snd_warn, 0.5f);
			} else {
				u8 m = S.music, s = S.sfx, r = S.rumble, sh = S.shake, l = S.lang, lc = S.lang_chosen;
				save_defaults(&S);
				S.music = m; S.sfx = s; S.rumble = r; S.shake = sh; S.lang = l; S.lang_chosen = lc;
				save_write(&S);
				confirm_reset = 0;
				play(snd_bolt, 0.6f);
			}
		} else if (sel_set == 6) {
			save_write(&S);
			play(snd_back, 0.6f);
			go(SC_TITLE);
		}
	}
	if (pr & IN_CIRCLE) {
		save_write(&S);
		play(snd_back, 0.6f);
		go(SC_TITLE);
	}
}

static void slider(float x, float y, float w, int v, int on)
{
	int i;

	for (i = 0; i < 10; i++) {
		u32 c = i < v ? (on ? 0x6FE8FFFF : 0x4FA8D0FF) : 0x252C5AFF;
		panel(x + i * (w / 10), y, w / 10 - 8, 40, c);
	}
}

static void settings_draw(void)
{
	const char *names[SET_ROWS];
	char buf[64];
	float x = 410, w = 1100, y0 = 200, rh = 104;
	int i;

	names[0] = L(S_MUSIC);
	names[1] = L(S_SFX);
	names[2] = L(S_VIBRATION);
	names[3] = L(S_SHAKE);
	names[4] = L(S_LANGUAGE);
	names[5] = L(S_RESET_PROGRESS);
	names[6] = L(S_BACK);
	text_glow(960, 50, 96, L(S_SETTINGS), 0xFFFFFFFF, 0x6FE8FFFF, ALIGN_C);
	glass(x - 30, y0 - 24, w + 60, SET_ROWS * rh + 36, 0x6FE8FFFF, 1.0f);
	for (i = 0; i < SET_ROWS; i++) {
		float y = y0 + i * rh;
		int on = i == sel_set;

		if (on) {
			panel(x, y, w, rh - 14, rgba_a(0x2A3C9AFF, 0.85f));
			gfx_blend(GFX_BLEND_ADD);
			panel_edge(x, y, w, rh - 14, rgba_a(0x6FE8FFFF, 0.7f + 0.3f * sinf(T * 5)));
			gfx_blend(GFX_BLEND_ALPHA);
		}
		text(x + 40, y + 16, fit_size(50, 540, names[i]), names[i], on ? 0xFFFFFFFF : 0xB8C4F0FF, ALIGN_L);
		switch (i) {
		case 0: slider(x + 600, y + 24, 440, S.music, on); break;
		case 1: slider(x + 600, y + 24, 440, S.sfx, on); break;
		case 2: case 3:
			text(x + w - 40, y + 16, 50, (i == 2 ? S.rumble : S.shake) ? L(S_ON) : L(S_OFF),
			     on ? 0x6FE8FFFF : 0xB8C4F0FF, ALIGN_R);
			break;
		case 4:
			text(x + w - 40, y + 16, 50, g_lang_name[S.lang < LANG_COUNT ? S.lang : 1], on ? 0x6FE8FFFF : 0xB8C4F0FF, ALIGN_R);
			break;
		case 5:
			if (confirm_reset && on) {
				snprintf(buf, sizeof(buf), "%s", L(S_SURE));
				text(x + w - 40, y + 16, 46, buf, 0xFF8A8AFF, ALIGN_R);
			}
			break;
		}
	}
	button_hint(60, 1010, BTN_DPAD, L(S_CHANGE), 32, 0xA8B4E0FF);
	button_hint(330, 1010, BTN_O, L(S_BACK), 32, 0xA8B4E0FF);
}

static void help_update(u32 pr)
{
	if (pr & (IN_CIRCLE | IN_CROSS)) {
		play(snd_back, 0.6f);
		S.seen_help = 1;
		go(SC_TITLE);
	}
}

static void help_draw(void)
{
	int i;
	float x = 220;

	text_glow(960, 40, 96, L(S_HELP), 0xFFFFFFFF, 0x7CFF4FFF, ALIGN_C);
	glass(140, 170, 1640, 790, 0x7CFF4FFF, 1.0f);
	text(x, 200, fit_size(46, 1480, L(S_HELP1)), L(S_HELP1), 0xE0E6FFFF, ALIGN_L);
	for (i = 0; i < LEVELS; i++) {
		float bx = 260 + i * 140 + (i > 0 ? i * 2.0f : 0), r = 22 + i * 3.6f;
		ui_ball(i, bx, 440, r, 1.0f, 1);
		if (i < LEVELS - 1)
			text(bx + 70, 418, 44, "›", 0x9FB4E8FF, ALIGN_C);
	}
	text(x, 560, fit_size(46, 1480, L(S_HELP2)), L(S_HELP2), 0xE0E6FFFF, ALIGN_L);
	button_hint(x, 720, BTN_SQ, L(S_SWAP_HELP), 40, 0xFFFFFFFF);
	button_hint(x, 790, BTN_TRI, L(S_ZAP_HELP), 40, 0xFFFFFFFF);
	button_hint(x, 860, BTN_R1, L(S_QUAKE_HELP), 40, 0xFFFFFFFF);
	text(1740, 900, fit_size(34, 420, L(S_BIG_POWERUPS)), L(S_BIG_POWERUPS), 0xC8FFB0FF, ALIGN_R);
	text_glow(1880, 1012, 30, "linktr.ee/theersysending", 0xE8F0FFFF, rgba_a(0xFF5CD1FF, 0.5f), ALIGN_R);
	button_hint(60, 1010, BTN_O, L(S_BACK), 32, 0xA8B4E0FF);
}

/* Spielende auswerten (einmal) */
static void game_finished(void)
{
	delete_save(cur_stage >= 0);   /* ein beendetes Spiel kann man nicht fortsetzen */
	if (cur_stage < 0) {
		int m = ENDLESS_MODE(cur_stage);

		if (G.score > (long)S.best_mode[m]) {
			S.best_mode[m] = (u32)G.score;
			new_record = 1;
		}
	} else {
		if (G.score > (long)S.stage_best[cur_stage])
			S.stage_best[cur_stage] = (u32)G.score;
		if (G.state == GS_WON) {
			if (G.stars > S.stars[cur_stage])
				S.stars[cur_stage] = (u8)G.stars;
			if (cur_stage + 2 > S.unlocked && cur_stage + 1 < STAGES)
				S.unlocked = (u8)(cur_stage + 2);
		}
	}
	save_write(&S);
}

static int end_items(const char **items)
{
	if (cur_stage < 0) {
		items[0] = L(S_PLAY_AGAIN);
		items[1] = L(S_MAIN_MENU);
		return 2;
	}
	if (G.state == GS_WON && cur_stage + 1 < STAGES) {
		items[0] = L(S_NEXT_LEVEL);
		items[1] = L(S_RETRY);
		items[2] = L(S_LEVEL_SELECT);
		return 3;
	}
	items[0] = L(S_RETRY);
	items[1] = L(S_LEVEL_SELECT);
	return 2;
}

static void game_screen_update(u32 pr, u32 held)
{
	game_input in;
	float dt = dt_frame;

	memset(&in, 0, sizeof(in));
	if (overlay == OV_PAUSE) {
		static const int n = 3;
		if (pr & IN_UP) { sel_ov = (sel_ov + n - 1) % n; play(snd_move, 0.5f); }
		if (pr & IN_DOWN) { sel_ov = (sel_ov + 1) % n; play(snd_move, 0.5f); }
		if (pr & (IN_START | IN_CIRCLE)) { overlay = OV_NONE; play(snd_back, 0.5f); }
		if (pr & IN_CROSS) {
			play(snd_ok, 0.6f);
			if (sel_ov == 0) overlay = OV_NONE;
			else if (sel_ov == 1) { delete_save(cur_stage >= 0); start_game(cur_stage); }
			else {
				/* Speichern & Beenden */
				save_current();
				fs_flush();
				toast(L(S_SAVED));
				go(cur_stage < 0 ? SC_TITLE : SC_STAGES);
			}
		}
		return;
	}
	if (G.state == GS_PLAY) {
		float m = input_stick_x();
		if (held & IN_LEFT) m = m < -0.0f ? m : -1.0f;
		if (held & IN_RIGHT) m = m > 0.0f ? m : 1.0f;
		/* Steuerkreuz kurz angetippt: fein, gehalten: schnell */
		in.move = m;
		in.drop = (pr & IN_CROSS) != 0;
		in.swap = (pr & IN_SQUARE) != 0;
		in.bolt = (pr & IN_TRIANGLE) != 0;
		in.quake = (pr & (IN_R1 | IN_L1)) != 0;
		if (pr & IN_START) {
			overlay = OV_PAUSE;
			sel_ov = 0;
			play(snd_ok, 0.5f);
			save_current();   /* beim Pausieren gleich sichern */
			return;
		}
		/* automatisch sichern (Stromausfall, Absturz) */
		autosave_t += dt;
		if (autosave_t >= 20.0f)
			save_current();
	}
#ifdef AUTOTEST_SECONDS
	game_bot(&G, &in, dt, &demo_think);
	if (G.nolimit) {
		/* Fotostrecke "Ohne Limit": zufaellig abwerfen, damit ein Turm ueber den Rand waechst */
		static float tx = 960.0f, tt = 0.0f;
		float d;

		tt -= dt;
		if (tt <= 0.0f) {
			tx = G.lt_x + 80.0f + fx_rand() * (G.rt_x - G.lt_x - 160.0f);
			tt = 0.5f;
		}
		d = tx - G.aim_x;
		in.move = d / 60.0f > 1.0f ? 1.0f : d / 60.0f < -1.0f ? -1.0f : d / 60.0f;
		in.drop = d < 6.0f && d > -6.0f && G.cooldown <= 0.0f;
		in.quake = in.bolt = 0;
	}
	if (G.drops % 37 == 36 && G.charges[PW_QUAKE] > 0 && G.cooldown > 0.3f) in.quake = 1;
	if (G.drops % 53 == 52 && G.charges[PW_BOLT] > 0 && G.cooldown > 0.3f) in.bolt = 1;
#endif
	game_update(&G, dt, &in);
	handle_events(&G, 1);
	ambient_sparkles(&G);

	/* Warnton wiederholen */
	if (G.state == GS_PLAY && G.danger_t > 0.5f) {
		warn_t -= dt;
		if (warn_t <= 0.0f) {
			play(snd_warn, 0.45f);
			warn_t = 0.55f;
			input_rumble(0.3f, 0.1f);
		}
	} else {
		warn_t = 0.0f;
	}
	/* Rekord geknackt */
	if (cur_stage < 0 && !record_shown && best_before > 0 && G.score > best_before) {
		record_shown = 1;
		play(snd_record, 0.8f);
		fx_text(960, 520, L(S_NEW_RECORD), 0xFFD21FFF, 84.0f);
	}
	if (G.state != GS_PLAY && overlay == OV_NONE && G.end_t > 1.3f) {
		overlay = OV_END;
		overlay_t = 0.0f;
		sel_ov = 0;
		game_finished();
	}
	if (overlay == OV_END) {
		const char *items[3];
		int n = end_items(items);

		overlay_t += dt;
		if (G.state == GS_WON && stars_shown < G.stars) {
			star_t += dt;
			if (star_t > 0.45f) {
				star_t = 0.0f;
				stars_shown++;
				play(snd_star, 0.8f);
			}
		}
		if (overlay_t < 0.6f)
			return;
		if (pr & IN_UP) { sel_ov = (sel_ov + n - 1) % n; play(snd_move, 0.5f); }
		if (pr & IN_DOWN) { sel_ov = (sel_ov + 1) % n; play(snd_move, 0.5f); }
		if (pr & IN_CROSS) {
			play(snd_ok, 0.6f);
			if (cur_stage < 0) {
				if (sel_ov == 0) start_game(cur_stage); else go(SC_TITLE);
			} else if (n == 3) {
				if (sel_ov == 0) { sel_stage = cur_stage + 1; start_game(cur_stage + 1); }
				else if (sel_ov == 1) start_game(cur_stage);
				else go(SC_STAGES);
			} else {
				if (sel_ov == 0) start_game(cur_stage); else go(SC_STAGES);
			}
		}
		if (pr & IN_CIRCLE) { play(snd_back, 0.5f); go(cur_stage < 0 ? SC_TITLE : SC_STAGES); }
	}
}

static void game_screen_draw(void)
{
	float dx, dy;

	fx_offset(&dx, &dy);
	gfx_set_offset(dx, dy);
	draw_world(&G, 1, 1.0f);
	fx_draw();
	gfx_set_offset(0, 0);
	draw_hud(&G);
	gfx_set_offset(dx, dy);
	fx_draw_texts();
	gfx_set_offset(0, 0);

	if (G.state == GS_PLAY && G.danger_t > 0.5f) {
		float k = 0.5f + 0.5f * sinf(T * 10.0f);
		text_glow(960, G.danger_y - 150, 64, L(S_WARNING), rgba_a(0xFFFFFFFF, 0.6f + 0.4f * k),
			  rgba_a(0xFF3B3BFF, 0.6f + 0.4f * k), ALIGN_C);
	}

	if (overlay == OV_PAUSE) {
		const char *items[3];

		items[0] = L(S_RESUME);
		items[1] = L(S_RESTART);
		items[2] = L(S_SAVE_QUIT);
		gfx_rect(0, 0, GFX_W, GFX_H, 0x05061480);
		glass(610, 290, 700, 500, 0x6FE8FFFF, 1.0f);
		text_glow(960, 320, fit_size(90, 640, L(S_PAUSE)), L(S_PAUSE), 0xFFFFFFFF, 0x6FE8FFFF, ALIGN_C);
		menu_list(items, 3, sel_ov, 960, 460, 600, 100, 1.0f);
	} else if (overlay == OV_END) {
		const char *items[3];
		int n = end_items(items), k;
		float a = overlay_t * 3.0f;
		char buf[64], num[24];
		const char *title;
		u32 tc;

		if (a > 1.0f) a = 1.0f;
		if (G.state == GS_WON) { title = L(S_CLEARED); tc = 0xFFD21FFF; }
		else if (cur_stage < 0) { title = L(S_GAME_OVER); tc = 0xFF5CD1FF; }
		else { title = L(S_NOT_CLEARED); tc = 0xFF5C5CFF; }
		gfx_rect(0, 0, GFX_W, GFX_H, rgba_a(0x050614C0, a));
		glass(560, 170, 800, 760, tc, a);
		text_glow(960, 200, fit_size(100, 740, title), title, rgba_a(0xFFFFFFFF, a), rgba_a(tc, a), ALIGN_C);
		fmt_num(num, sizeof(num), G.score);
		snprintf(buf, sizeof(buf), L(S_POINTS_FMT), num);
		text_glow(960, 330, fit_size(72, 740, buf), buf, rgba_a(0xEAF4FFFF, a), rgba_a(0x4FB8E8FF, 0.45f * a), ALIGN_C);
		if (G.state == GS_WON) {
			for (k = 0; k < 3; k++) {
				int got = k < stars_shown;
				float s = got ? 120.0f * ease_out_back(k == stars_shown - 1 ? star_t / 0.3f + 0.3f : 1.0f) : 110.0f;
				gfx_blend(GFX_BLEND_ADD);
				if (got) spr(A_GLOW, 960 + (k - 1) * 150, 500, 220, 220, 0, rgba_a(0xFFD21FFF, 0.6f * a));
				gfx_blend(GFX_BLEND_ALPHA);
				spr(got ? A_STAR : A_STAR_OUT, 960 + (k - 1) * 150, 500, s, s, 0, rgba_a(got ? 0xFFD21FFF : 0x5A6290FF, a));
			}
		} else if (cur_stage < 0) {
			fmt_num(num, sizeof(num), (long)S.best_mode[ENDLESS_MODE(cur_stage)]);
			if (G.fell)
				text(960, 410, fit_size(40, 740, L(S_FELL_OUT)), L(S_FELL_OUT), rgba_a(0xFF9AC8FF, a), ALIGN_C);
			if (new_record)
				text_glow(960, 455, fit_size(64, 740, L(S_NEW_RECORD)), L(S_NEW_RECORD), rgba_a(0xFFFFFFFF, a), rgba_a(0xFFD21FFF, a), ALIGN_C);
			else {
				snprintf(buf, sizeof(buf), L(S_BEST_FMT), num);
				text(960, 460, 52, buf, rgba_a(0xFFE7A0FF, a), ALIGN_C);
			}
			if (G.best_level >= 0) {
				text(960, 540, 40, L(S_BIGGEST), rgba_a(0xC8D0F0FF, a), ALIGN_C);
				ui_ball(G.best_level, 960, 640, 50, a, 1);
			}
		} else {
			text(960, 470, 46, L(S_TRY_AGAIN), rgba_a(0xE0E6FFFF, a), ALIGN_C);
		}
		menu_list(items, n, sel_ov, 960, 930 - n * 96 - 20 + (n == 2 ? 10 : 0), 600, 96, a);
	}
}

/* ------------------------------------------------------------------ Hauptschleife */

static void update_demo(void)
{
	game_input in;

	game_bot(&D, &in, dt_frame, &demo_think);
	game_update(&D, dt_frame, &in);
	handle_events(&D, 0);
	ambient_sparkles(&D);
	if (D.state != GS_PLAY && D.end_t > 2.0f)
		game_init(&D, -1, game_rand(&D));
}

/* Welche Musik laeuft: Menue, Endlos oder Level; bei Pause leiser, am Spielende (Jingle) fast still */
static void update_music(void)
{
	int id = mus_menu;
	float vol = 1.0f;

	if (screen == SC_GAME && (next_screen < 0 || next_screen == SC_GAME)) {
		id = cur_stage < 0 ? mus_game : mus_level;
		if (overlay == OV_PAUSE)
			vol = 0.45f;
		else if (G.state != GS_PLAY)
			vol = G.end_t < 3.5f ? 0.08f : 0.4f;
	}
	if (id >= 0)
		audio_loop(AUDIO_LOOP_MUSIC, id, vol);
}

static void update(void)
{
	u32 pr = input_pressed(), held = input_held(), rep = input_repeat();

	T += dt_frame;
	fx_update(dt_frame);
	if (toast_t > 0.0f)
		toast_t -= dt_frame;
	if (next_screen >= 0) {
		/* Ueberblenden: erst schwarz, dann wechseln */
		fade += dt_frame * 5.0f;
		if (fade >= 1.0f) {
			fade = 1.0f;
			if (next_screen != SC_GAME)
				fx_reset();
			if (next_screen == SC_TITLE || next_screen == SC_STAGES) {
				game_init(&D, -1, (u32)sys_time_us());
				confirm_new = 0;
			}
			screen = next_screen;
			next_screen = -1;
		}
		pr = rep = 0;
	} else if (fade > 0.0f) {
		fade -= dt_frame * 4.0f;
		if (fade < 0.0f)
			fade = 0.0f;
	}
	update_music();
	switch (screen) {
	case SC_LANG: lang_update(rep); break;
	case SC_SPLASH: splash_update(pr); break;
	case SC_MODE: mode_update(rep); break;
	case SC_TITLE: update_demo(); title_update(pr); break;
	case SC_STAGES: stages_update(rep); break;
	case SC_SETTINGS: settings_update(pr, rep); break;
	case SC_HELP: help_update(pr); break;
	case SC_GAME: game_screen_update(pr, held); break;
	}
}

static void draw_perf(void)
{
	char buf[128];

	snprintf(buf, sizeof(buf), "CPU %.1f ms (max %.1f)  Bild max %.1f ms  Kugeln %d  Funken %d  %.0f Hz",
		 perf_cpu_ms, perf_cpu_max, perf_frame_max, game_ball_count(screen == SC_GAME ? &G : &D), fx_count(),
		 gfx_refresh_hz());
	panel(20, 20, text_width(30, buf) + 40, 56, 0x000000C0);
	text(40, 30, 30, buf, 0x7CFF4FFF, ALIGN_L);
}

static void render(void)
{
	gfx_begin_frame(0x000000ff);
	draw_background(T, screen == SC_GAME ? 1.0f : 0.9f);
	switch (screen) {
	case SC_LANG: lang_draw(); break;
	case SC_SPLASH: splash_draw(); break;
	case SC_MODE: mode_draw(); break;
	case SC_TITLE: title_draw(); break;
	case SC_STAGES: stages_draw(); break;
	case SC_SETTINGS: settings_draw(); break;
	case SC_HELP: help_draw(); break;
	case SC_GAME: game_screen_draw(); break;
	}
	fx_draw_flash();
	if (toast_t > 0.0f) {
		float a = toast_t > 0.4f ? 1.0f : toast_t / 0.4f, w = text_width(44, toast_msg) + 80;
		panel(960 - w / 2, 36, w, 76, rgba_a(0x0C1030FF, 0.85f * a));
		gfx_blend(GFX_BLEND_ADD);
		panel_edge(960 - w / 2, 36, w, 76, rgba_a(0x7CFF4FFF, 0.8f * a));
		gfx_blend(GFX_BLEND_ALPHA);
		text_glow(960, 46, 44, toast_msg, rgba_a(0xFFFFFFFF, a), rgba_a(0x7CFF4FFF, a), ALIGN_C);
	}
	if (input_held() & IN_SELECT)
		draw_perf();
	if (fade > 0.0f)
		gfx_rect(0, 0, GFX_W, GFX_H, rgba_a(0x000000FF, fade));
}

#ifdef AUTOTEST_SECONDS
static void at_shot(const char *name)
{
	char p[512], rel[64];

	snprintf(rel, sizeof(rel), "shot_%s.ppm", name);
	gfx_screenshot(sys_path(p, sizeof(p), rel));
}

/* Rundgang: Zeit -> Bildschirm, Fotos; danach spielt der Bot Endlos */
static void autotest_step(void)
{
	at_t += dt_frame;
	at_frames++;
	switch (at_stage) {
	case 0:
		if (at_t > 2.5f && screen == SC_LANG && next_screen < 0) {
			at_shot("language");
			S.lang_chosen = 1;
			save_write(&S);
			go(SC_SPLASH);
		}
		if (at_t > 5.0f) { at_shot("splash"); go(SC_TITLE); at_stage++; }
		break;
	case 1: if (at_t > 8.0f) { at_shot("title"); sel_mode = 1; go(SC_MODE); at_stage++; } break;
	case 2: if (at_t > 10.5f) { at_shot("mode"); go(SC_STAGES); at_stage++; } break;
	case 3: if (at_t > 13.0f) { at_shot("stages"); sel_set = 4; go(SC_SETTINGS); at_stage++; } break;
	case 4: if (at_t > 15.5f) { at_shot("settings"); S.lang = 0; go(SC_TITLE); at_stage++; } break;
	case 5: if (at_t > 18.5f) { at_shot("title_de"); S.lang = 1; go(SC_HELP); at_stage++; } break;
	case 6: if (at_t > 21.0f) { at_shot("help"); start_game(5); go(SC_GAME); at_stage++; } break;
	case 7: if (at_t > 40.0f) { at_shot("stage6"); start_game(ENDLESS_STAGE(EM_NOLIMIT)); at_stage++; } break;
	case 8: {
		/* Foto, sobald der Turm deutlich ueber den Rand ragt (spaetestens bei 100 s) */
		float top = 1e9f;
		int i;
		for (i = 0; i < MAX_BALLS; i++)
			if (G.balls[i].alive && G.balls[i].age > 1.5f && G.balls[i].y - G.balls[i].r < top)
				top = G.balls[i].y - G.balls[i].r;
		if (at_t > 100.0f || (at_t > 55.0f && G.state == GS_PLAY && top < G.rim_y - 220.0f)) {
			printf("AUTOTEST: Ohne Limit Turm %.0f px ueber dem Rand\n", G.rim_y - top);
			at_shot("nolimit");
			start_game(ENDLESS_STAGE(EM_NORMAL));
			at_stage++;
		}
		break;
	}
	case 9:
		/* Bildserie (jedes 2. Bild, halbe Aufloesung) fuer das Animations-GIF */
		if (at_t > 115.0f && at_burst < 90 && (at_frames & 1) == 0) {
			char p[512], rel[64];
			snprintf(rel, sizeof(rel), "anim_%03d.ppm", at_burst++);
			gfx_screenshot_half(sys_path(p, sizeof(p), rel));
		}
		/* Speichertest: "Speichern & Beenden" mitten im Endlos-Spiel */
		if (at_t > 140.0f && G.state == GS_PLAY && overlay == OV_NONE) {
			int i;
			at_shot("endless");
			at_sv_score = G.score;
			at_sv_balls = game_ball_count(&G);
			at_sv_x = 0.0f;
			for (i = 0; i < MAX_BALLS; i++)
				if (G.balls[i].alive)
					at_sv_x += G.balls[i].x + G.balls[i].y;
			save_current();
			fs_flush();
			go(SC_TITLE);
			at_stage++;
		}
		break;
	case 10:
		if (at_t > 143.5f) {
			refresh_saves();   /* von der Platte, wie nach einem Neustart */
			printf("SPEICHERTEST: Titel zeigt Fortsetzen: %s (%ld Punkte)\n", sv_have[0] ? "ja" : "NEIN", sv_score[0]);
			at_shot("title_continue");
			if (resume_game(0) == 0)
				go(SC_GAME);
			at_stage++;
		}
		break;
	case 11:
		if (at_t > 145.5f) {
			int i;
			float sx = 0.0f;
			for (i = 0; i < MAX_BALLS; i++)
				if (G.balls[i].alive)
					sx += G.balls[i].x + G.balls[i].y;
			printf("SPEICHERTEST: vorher %ld Punkte %d Kugeln (Lage %.1f), geladen %ld Punkte %d Kugeln (Lage %.1f) -> %s\n",
			       at_sv_score, at_sv_balls, at_sv_x, G.score, game_ball_count(&G), sx,
			       at_sv_score == G.score && at_sv_balls == game_ball_count(&G) && sx == at_sv_x ? "GLEICH" : "ABWEICHUNG");
			at_shot("resumed");
			overlay = OV_NONE;
			at_stage++;
		}
		break;
	case 12:
		if (at_t < 150.0f)
			break;
		/* Spielende erzwingen (Ende-Bildschirm fotografieren); der Spielstand muss danach weg sein */
		if (G.state == GS_PLAY) { G.state = GS_OVER; G.end_t = 0.0f; }
		if (overlay == OV_END && overlay_t > 1.5f) {
			char p[512];
			fs_flush();
			printf("SPEICHERTEST: nach Spielende Spielstand %s\n", fs_exists(sys_path(p, sizeof(p), "endless.sav")) ? "NOCH DA" : "geloescht");
			at_shot("over");
			start_game(2);
			at_stage++;
		}
		break;
	case 13: if (at_t > 173.0f) { at_shot("narrow"); overlay = OV_PAUSE; sel_ov = 0; at_stage++; } break;
	case 14: if (at_t > 174.0f) { at_shot("pause"); overlay = OV_NONE; at_stage++; } break;
	}
	/* verlorene Spiele waehrend der Fotostrecke gleich neu starten (gleicher Modus) */
	if (at_stage >= 7 && at_stage <= 9 && overlay == OV_END && overlay_t > 2.0f) {
		printf("AUTOTEST: Spiel %d vorbei (%s), %ld Punkte\n", cur_stage, G.fell ? "rausgefallen" : "rote Linie", G.score);
		start_game(cur_stage);
	}
	at_perf_t += dt_frame;
	if (at_perf_t >= 5.0f) {
		printf("PERF t=%.0f s Bildschirm %d: CPU Mittel %.2f ms Spitze %.2f ms, Bildabstand Spitze %.1f ms, langsame Bilder %d/%d, Kugeln %d, Funken %d\n",
		       at_t, screen, perf_n ? perf_acc_cpu / perf_n : 0.0f, perf_cpu_max, perf_frame_max, at_frames_slow, at_frames,
		       game_ball_count(screen == SC_GAME ? &G : &D), fx_count());
		at_perf_t = 0.0f;
		perf_acc_cpu = perf_acc_frame = 0.0f;
		perf_n = 0;
		perf_cpu_max = perf_frame_max = 0.0f;
	}
	if (at_t >= AUTOTEST_SECONDS && at_stage < 100) {
		printf("AUTOTEST FERTIG\n");
		fflush(stdout);
		at_stage = 100;
	}
	if (at_t >= AUTOTEST_SECONDS + 3.0f)
		quit_req = 1;
}
#endif

int main(int argc, const char *argv[])
{
	printf("TEEpy Blobs " VERSION " startet\n");
	if (gfx_init(TEX_POOL) != 0)
		return 1;
	sys_init(argc, argv);
	input_init();
	if (audio_init() != 0)
		printf("Ton nicht verfuegbar\n");
	save_load(&S);
	if (draw_init() != 0)
		printf("Grafik unvollstaendig\n");
	load_sounds();
	apply_settings();
	dt_frame = 1.0f / gfx_refresh_hz();
	game_init(&D, -1, (u32)sys_time_us());
	refresh_saves();
	/* erster Start: erst die Sprache waehlen (vorausgewaehlt die Systemsprache), danach nie wieder */
	screen = S.lang_chosen ? SC_SPLASH : SC_LANG;
	printf("SPRACHE: %s (%s)\n", S.lang_chosen ? "gespeichert, keine Auswahl" : "noch nicht gewaehlt -> Auswahl", g_lang_name[S.lang < LANG_COUNT ? S.lang : 1]);
	last_flip_us = sys_time_us();

	while (!quit_req && !sys_quit_requested()) {
		u64 t0 = sys_time_us(), t1;
		float cpu, frame;

		input_update(sys_menu_open());
		if (!sys_menu_open())
			update();
#ifdef AUTOTEST_SECONDS
		autotest_step();
#endif
		render();
		t1 = sys_time_us();
		gfx_end_frame();
		cpu = (t1 - t0) / 1000.0f;
		frame = (sys_time_us() - last_flip_us) / 1000.0f;
		last_flip_us = sys_time_us();
		perf_cpu_ms = perf_cpu_ms * 0.9f + cpu * 0.1f;
		if (cpu > perf_cpu_max) perf_cpu_max = cpu;
		if (frame > perf_frame_max) perf_frame_max = frame;
		perf_acc_cpu += cpu;
		perf_acc_frame += frame;
		perf_n++;
#ifdef AUTOTEST_SECONDS
		if (frame > 1000.0f / gfx_refresh_hz() * 1.5f) at_frames_slow++;
#else
		/* Spitzenwerte der Anzeige alle 2 s zuruecksetzen */
		if (perf_n >= 120) {
			perf_n = 0;
			perf_cpu_max = perf_frame_max = 0.0f;
		}
#endif
	}
	printf("TEEpy Blobs beendet\n");
	/* Beenden ueber das XMB (oder "Beenden") mitten im Spiel: Stand sichern, damit man weiterspielen kann */
	if (screen == SC_GAME && G.state == GS_PLAY)
		save_current();
	save_write(&S);
	audio_stop_all();
	input_rumble_enable(0);
	fs_flush();
	audio_shutdown();
	return 0;
}
