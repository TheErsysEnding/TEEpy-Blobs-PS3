/* Grafik: Videomodus (1080p bevorzugt, 720p/XMB-Modus als Rueckfall), Tiny3D,
 * Texturen, Sprites, Rechtecke, Text. Alle Koordinaten im virtuellen
 * 1920x1080-Raum; auf 4:3-Ausgaben mit Balken oben/unten.
 * Zeichenreihenfolge = Aufrufreihenfolge (spaeter gezeichnet liegt oben). */
#ifndef BLOBS_GFX_H
#define BLOBS_GFX_H

#include <ppu-types.h>

#define GFX_W 1920.0f
#define GFX_H 1080.0f

/* Flags fuer gfx_draw */
#define GFX_LINEAR  0x01   /* bilinear filtern (Standard: nearest, fuer Pixel-Art) */
#define GFX_FLIP_X  0x02   /* horizontal spiegeln */

/* Textausrichtung */
#define GFX_ALIGN_LEFT   0
#define GFX_ALIGN_CENTER 1
#define GFX_ALIGN_RIGHT  2

typedef struct {
	u32 offset;          /* RSX-Offset, 0 wenn ungueltig */
	u32 width, height;   /* Texel */
	u32 pitch;           /* Bytes pro Zeile */
} gfx_texture;


/* Videomodus waehlen, Tiny3D (2 MB Vertexpuffer) starten, Viewport setzen,
 * ein schwarzes Bild zeigen, Texturspeicher (tex_mem_bytes) reservieren.
 * Muss vor sys_init() laufen (sys ersetzt danach Tiny3Ds sysutil-Callback).
 * Rueckgabe 0 = ok. */
int gfx_init(u32 tex_mem_bytes);

/* PNG laden (Datei bzw. Speicher) und in den RSX-Texturspeicher kopieren.
 * Rueckgabe 0 = ok; bei Fehler bleibt *out mit offset 0. */
int gfx_load_png_file(const char *path, gfx_texture *out);
int gfx_load_png_mem(const void *data, u32 size, gfx_texture *out);

/* Wie gfx_load_png_file, legt zusaetzlich die Silhouette an: Kopie mit weissen
 * Texeln (Alpha bleibt), zum Einfaerben (z. B. farbiger
 * Rand). Sie entsteht aus dem dekodierten Bild im Hauptspeicher, denn
 * Texturen im Grafikspeicher darf die PPU nicht zuruecklesen (friert echte
 * Hardware ein). Fehlt sie (sil->offset 0), ist die Textur trotzdem gueltig. */
int gfx_load_png_file_sil(const char *path, gfx_texture *out, gfx_texture *sil);

/* Rahmen: gfx_begin_frame loescht und setzt 2D/Blending, gfx_end_frame flippt
 * (wartet auf VSync und verarbeitet dabei die sysutil-Callbacks). */
void gfx_begin_frame(u32 clear_rgba);
void gfx_end_frame(void);

/* Textur-Ausschnitt (sx,sy,sw,sh in Texeln) nach (x,y,w,h) zeichnen, um die
 * Mitte um angle (rad, + = im Uhrzeigersinn) gedreht, mit Farbe/Alpha rgba
 * (0xRRGGBBAA, 0xffffffff = unveraendert) multipliziert. Texturen werden mit
 * CLAMP gesampelt. Ungueltige Texturen (offset 0) werden ignoriert. */
void gfx_draw(const gfx_texture *t, float sx, float sy, float sw, float sh,
	      float x, float y, float w, float h, float angle, u32 rgba, int flags);

/* wie gfx_draw, aber (bx, by, bw, bh) ist ein Teilbild eines Atlas mit 1 Texel Rand (Kante wiederholt); es verhaelt sich wie
 * eine eigene Textur mit CLAMP (gleiche Pixel, auch bei GFX_LINEAR) */
void gfx_draw_in(const gfx_texture *t, float bx, float by, float bw, float bh, float sx, float sy, float sw, float sh,
		 float x, float y, float w, float h, float angle, u32 rgba, int flags);

/* Teilbild eines Atlas, Mitte (cx, cy), halbe Groesse (hw, hh), mit 2x2-Matrix m verformt (siehe gfx.c) */
void gfx_draw_affine(const gfx_texture *t, float bx, float by, float bw, float bh, float sx, float sy, float sw, float sh,
		     float cx, float cy, float hw, float hh, const float *m, u32 rgba, int flags);

/* Ganze Textur, ohne Drehung */
void gfx_draw_simple(const gfx_texture *t, float x, float y, float w, float h, u32 rgba, int flags);

/* Horizontal gekachelt: fuellt [x, x+w) mit Kacheln der Breite tile_w ab
 * Versatz offset (px, wird modulo tile_w genommen). Fuer Boden/Parallaxe. */
void gfx_draw_tiled_x(const gfx_texture *t, float x, float y, float w, float h,
		      float tile_w, float offset, u32 rgba, int flags);

/* Vertikal gekachelt: Kacheln der Hoehe tile_h */
void gfx_draw_tiled_y(const gfx_texture *t, float x, float y, float w, float h,
		      float tile_h, u32 rgba, int flags);

void gfx_rect(float x, float y, float w, float h, u32 rgba);
/* Viereck mit 4 Ecken xy[8] (im Uhrzeigersinn ab oben links), Farbe je Ecke */
void gfx_quad_color(const float *xy, const u32 *rgba);

/* Verschiebt alles danach Gezeichnete um (dx, dy) px (Bildschirmwackeln).
 * gfx_begin_frame() setzt wieder auf (0, 0). */
void gfx_set_offset(float dx, float dy);
void gfx_rect_gradient(float x, float y, float w, float h, u32 top_rgba, u32 bottom_rgba);

/* Mischmodus bis zum naechsten Aufruf bzw. Bildende: GFX_BLEND_ALPHA (Standard) oder GFX_BLEND_ADD (Leuchten) */
#define GFX_BLEND_ALPHA 0
#define GFX_BLEND_ADD   1
void gfx_blend(int mode);

/* Tatsaechliche Ausgabe */
/* Zaehler des zuletzt fertig gezeichneten Bildes (Leistungsanzeige) */
typedef struct {
	u32 quads;     /* Vierecke (Sprites, Rechtecke, Zeichen) */
	u32 calls;     /* Zeichenaufrufe an die RSX (je bis zu 64 Quads) */
	u32 binds;     /* Texturwechsel */
	float area;    /* gefuellte Flaeche in Pixeln (1920x1080-Koordinaten) */
} gfx_stats;
void gfx_frame_stats(gfx_stats *out);

u32 gfx_output_width(void);
u32 gfx_output_height(void);
float gfx_refresh_hz(void);      /* 50 oder 60 */

/* Letztes fertiges Bild als PPM (P6) speichern. Nur direkt nach gfx_end_frame().
 * Auf Hardware ~0,5 s. Rueckgabe 0 = ok. */
int gfx_screenshot(const char *path);
int gfx_screenshot_half(const char *path);

#endif
