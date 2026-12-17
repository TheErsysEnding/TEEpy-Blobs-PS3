/* TEEpy Blobs - Zeichen-Helfer: Atlas-Sprites, Neon-Linien, Leuchtschrift, Kugeln, Hintergrund. */
#ifndef BLOBS_DRAW_H
#define BLOBS_DRAW_H

#include <ppu-types.h>

#include "assets_gen.h"
#include "game.h"

#define ALIGN_L 0
#define ALIGN_C 1
#define ALIGN_R 2

/* Farben der Stufen 0xRRGGBBAA (Stufe 10 = Regenbogen, Farbe wechselt) */
extern const u32 g_level_col[LEVELS];
u32 level_color(int level, float t);

int draw_init(void);   /* Texturen laden; 0 = ok */

u32 rgba_a(u32 rgba, float a);           /* Alpha multiplizieren */
u32 rgba_mix(u32 a, u32 b, float t);
u32 hsv_rgba(float h, float s, float v, float a);

/* Sprite aus dem Atlas, Mitte (cx, cy) */
void spr(int id, float cx, float cy, float w, float h, float angle, u32 rgba);
/* Sprite-Ausschnitt (u0..u1, v0..v1 in 0..1 des Teilbilds) */
void spr_part(int id, float u0, float v0, float u1, float v1, float x, float y, float w, float h, u32 rgba);
/* Abgerundete Flaeche (9-Teilung) */
void panel(float x, float y, float w, float h, u32 rgba);
void panel_edge(float x, float y, float w, float h, u32 rgba);
/* Neonlinie von (x0,y0) nach (x1,y1); width = Breite des Leuchtens; additiv zeichnen */
void neon_line(float x0, float y0, float x1, float y1, float width, u32 glow, u32 core);

/* Schrift: size = Pixelhoehe der Schrift (FONT_PX bei 1:1); y = Oberkante */
float text_width(float size, const char *s);
/* Schriftgroesse, damit s hoechstens maxw breit ist (lange Uebersetzungen) */
float fit_size(float size, float maxw, const char *s);
void text(float x, float y, float size, const char *s, u32 rgba, int align);
/* Leuchtschrift: erst weiches Leuchten (additiv), dann der Kern */
void text_glow(float x, float y, float size, const char *s, u32 core, u32 glow, int align);
/* Leuchtschrift, jeder Buchstabe huepft (Titel) */
void text_wave(float x, float y, float size, const char *s, float t, int align);

/* Kugel mit Gesicht. look_x/y: wohin die Augen schauen. mood: 0 Laecheln, 1 Grinsen, 2 "Oh", 3 Sorge */
typedef struct {
	float x, y, r;
	int level;
	float angle, squash;
	float sq_ux, sq_uy;     /* Richtung des Stauchens (Mitte -> Beruehrstelle) */
	float vx, vy;           /* Tempo: schnelle Kugeln werden in Flugrichtung gestreckt */
	float id;               /* Phase fuers Atmen */
	float txx, txy, tyy;    /* Druck der Nachbarn (game.h), plattet die Kugel im Liegen */
	float shx, shy;
	float look_x, look_y;
	int mood;
	int blink;
	float alpha;
} ball_look;
void draw_ball_glow(const ball_look *b, float t, float strength);
void draw_ball(const ball_look *b, float t);
void ball_look_from(ball_look *o, const ball *b, const game *g, float t, int danger);

/* Hintergrund: Verlauf, Nebel, Gitter, funkelnde Sterne */
void draw_background(float t, float bright);

/* QR-Code (0 Spenden, 1 Linktree), Mitte (cx, cy), Kantenlaenge size, scharf (ohne Filter) */
void draw_qr(int which, float cx, float cy, float size, float alpha);

/* Tasten-Symbol + Text; Rueckgabe: Breite */
enum { BTN_X, BTN_O, BTN_SQ, BTN_TRI, BTN_START, BTN_SELECT, BTN_R1, BTN_L1, BTN_STICK, BTN_DPAD };
float button_hint(float x, float y, int btn, const char *label, float size, u32 rgba);

#endif
