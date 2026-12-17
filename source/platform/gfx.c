/* Grafik ueber Tiny3D (gepatcht: doppelt gepufferte Vertices, 1 MB
 * Befehlspuffer), siehe gfx.h. Videomodus, Viewport, schwarzes erstes Bild und
 * CLAMP-Texturen folgen tests/gfx1080.
 *
 * Zeichenreihenfolge = Aufrufreihenfolge (Maler-Prinzip). Der Tiefenpuffer ist
 * aus (erster Konsolentest): bis dahin bekam jeder Zeichenaufruf ein
 * kleineres z, der Test (LESSOREQUAL) liess also ohnehin jedes Pixel durch, las
 * und schrieb aber je Pixel 8 Byte z, die Haelfte des Speicherverkehrs der RSX.
 * Ohne z duerfen aufeinanderfolgende Quads mit derselben Textur (bzw. alle
 * einfarbigen) in einem Zeichenaufruf landen: das Polygon bleibt offen, bis die
 * Textur oder die Art (Textur/Farbe) wechselt oder 64 Quads voll sind. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>

#include <sysmodule/sysmodule.h>
#include <sysutil/video.h>
#include <pngdec/pngdec.h>
#include <tiny3d.h>

#include "gfx.h"
#include "fs.h"

/* in libtiny3d.a vorhanden, aber nur intern deklariert (commands.h) */
extern void rsxtiny_DepthTestEnable(void *context, u32 enable);
extern void rsxtiny_DepthWriteEnable(void *context, u32 enable);

/* cellVideoOutGetState liefert 0 = aktiv, 1 = aus, 2 = wird vorbereitet.
   PSL1GHTs VIDEO_STATE_ENABLED (1) passt nicht dazu. */
#define VSTATE_ENABLED   0

#define Z_FAR            65000.0f   /* erster Zeichenaufruf eines Bildes */
#define Z_NEAR           1.0f
#define QUADS_PER_CALL   64         /* 256 Vertices = ein Vertex-Batch der RSX */
#define MAX_TILES        512        /* Schutz gegen winzige Kachelbreiten */
#define TEX_MAX_DIM      4096       /* groesste Textur der RSX */
#define TEX_PITCH_ALIGN  64         /* erprobt waren nur Zeilen in 64-Byte-Vielfachen */
#define FONT_ROW_CHARS   16         /* DESIGN.md: 16 Zeichen pro Font-Zeile */

static int g_inited, g_in_frame, g_pngdec_loaded, g_letterbox;
static float g_hz = 60.0f;

static u8 *g_pool;                  /* Texturspeicher (RSX), Bump-Allocator */
static u32 g_pool_size, g_pool_used;

static float g_z;                   /* z des laufenden Zeichenaufrufs */
static float g_off_x, g_off_y;      /* gfx_set_offset (Bildschirmwackeln) */
static int g_poly_open, g_poly_quads, g_poly_tex;   /* offenes Polygon: Quads, texturiert? */
static u32 g_bound_offset;          /* zuletzt gebundene Textur */
static int g_bound_smooth;
static gfx_stats g_stat, g_stat_last; /* Zaehler des laufenden / letzten Bildes */
static int g_blend;                 /* GFX_BLEND_* */

/* ------------------------------------------------------------------ video */

static const char *res_name(u8 id)
{
	switch (id) {
	case VIDEO_RESOLUTION_1080: return "1080";
	case VIDEO_RESOLUTION_720:  return "720p";
	case VIDEO_RESOLUTION_480:  return "480p";
	case VIDEO_RESOLUTION_576:  return "576p";
	default:                    return "andere";
	}
}

/* Muss vor tiny3d_Init() laufen: Tiny3D uebernimmt den dann aktiven Modus. */
static void select_video_mode(void)
{
	static const u8 pref[] = { VIDEO_RESOLUTION_1080, VIDEO_RESOLUTION_720 };
	videoState st;
	unsigned i;

	for (i = 0; i < sizeof(pref); i++) {
		videoResolution res;
		videoConfiguration cfg;
		int tries;

		if (videoGetResolutionAvailability(VIDEO_PRIMARY, pref[i], VIDEO_ASPECT_AUTO, 0) != 1) {
			printf("GFX: %s nicht verfuegbar\n", res_name(pref[i]));
			continue;
		}
		if (videoGetState(VIDEO_PRIMARY, 0, &st) == 0 && st.state == VSTATE_ENABLED &&
		    st.displayMode.resolution == pref[i]) {
			printf("GFX: %s ist bereits aktiv\n", res_name(pref[i]));
			return;
		}
		if (videoGetResolution(pref[i], &res) != 0)
			continue;

		memset(&cfg, 0, sizeof(cfg));
		cfg.resolution = pref[i];
		cfg.format = VIDEO_BUFFER_FORMAT_XRGB;
		cfg.aspect = VIDEO_ASPECT_AUTO;
		cfg.pitch = res.width * 4;

		if (videoConfigure(VIDEO_PRIMARY, &cfg, NULL, 1) != 0) {
			printf("GFX: videoConfigure(%s) fehlgeschlagen\n", res_name(pref[i]));
			continue;
		}
		for (tries = 0; tries < 500; tries++) {   /* max. 5 s */
			if (videoGetState(VIDEO_PRIMARY, 0, &st) == 0 && st.state == VSTATE_ENABLED &&
			    st.displayMode.resolution == pref[i])
				break;
			usleep(10000);
		}
		if (tries == 500) {
			printf("GFX: Umschalten auf %s nicht bestaetigt\n", res_name(pref[i]));
			continue;
		}
		printf("GFX: umgeschaltet auf %s\n", res_name(pref[i]));
		return;
	}
	printf("GFX: behalte XMB-Modus\n");
}

/* refreshRates enthaelt die aktive Rate als Bit; nur reines 50 Hz ist PAL. */
static float detect_hz(void)
{
	videoState st;

	if (videoGetState(VIDEO_PRIMARY, 0, &st) == 0 &&
	    (st.displayMode.refreshRates & VIDEO_REFRESH_50HZ) &&
	    !(st.displayMode.refreshRates & (VIDEO_REFRESH_60HZ | VIDEO_REFRESH_59_94HZ)))
		return 50.0f;
	return 60.0f;
}

/* Spielkoordinaten sind immer 1920x1080. Auf 4:3-Ausgaben wird das 16:9-Bild
   mit Balken oben und unten eingepasst, sonst waere es horizontal gestaucht. */
static void setup_viewport(void)
{
	float w = Video_Resolution.width, h = Video_Resolution.height;
	float sx = w / GFX_W, sy = h / GFX_H, oy = 0.0f;

	g_letterbox = Video_aspect == VIDEO_ASPECT_4_3;
	if (g_letterbox) {
		sy = h * 0.75f / GFX_H;
		oy = h * 0.125f;
	}
	tiny3d_UserViewport(1, 0.0f, oy, sx, sy, sx, sy);
}

/* Vor tiny3d_Init() registriert, laeuft daher NACH tiny3d_Exit(): die RSX ist
   dann schon angehalten. */
static void gfx_cleanup(void)
{
	if (g_pngdec_loaded)
		sysModuleUnload(SYSMODULE_PNGDEC);
	g_pngdec_loaded = 0;
}

int gfx_init(u32 tex_mem_bytes)
{
	if (g_inited)
		return 0;
	atexit(gfx_cleanup);
	select_video_mode();

#ifdef GFX_TILED
	/* gekachelte Bildpuffer (lokaler Tiny3D-Patch, rsxutil.c): auf der Konsole
	   deutlich schneller; nicht in Autotests (deren Bildschirmfotos lesen zeilenweise) */
	{
		extern int tiny3d_tiled;
		tiny3d_tiled = 1;
	}
#endif
	/* 2 MB = 2 x 1 MB, die gepatchte Tiny3D wechselt pro Bild die Haelfte */
	if (tiny3d_Init(2 * 1024 * 1024) != TINY3D_OK) {
		printf("GFX: tiny3d_Init fehlgeschlagen\n");
		return -1;
	}
	g_inited = 1;
	g_hz = detect_hz();
	setup_viewport();
	printf("GFX: Ausgabe %ux%u, %s, %.0f Hz\n", (unsigned)Video_Resolution.width,
	       (unsigned)Video_Resolution.height, g_letterbox ? "4:3 mit Balken" : "16:9", g_hz);

	/* Sofort ein schwarzes Bild zeigen, sonst ist bis zum ersten Flip
	   uninitialisierter Grafikspeicher zu sehen. */
	tiny3d_Clear(0xff000000, TINY3D_CLEAR_ALL);
	tiny3d_Flip();

	/* Ohne PNG-Modul oder Texturspeicher bleiben alle Texturen ungueltig; das
	   Spiel laeuft mit Ersatzgrafik weiter (assets.h), daher kein Abbruch. */
	if (sysModuleLoad(SYSMODULE_PNGDEC) == 0)
		g_pngdec_loaded = 1;
	else
		printf("GFX: PNG-Modul nicht ladbar\n");
	if (tex_mem_bytes) {
		g_pool = tiny3d_AllocTexture(tex_mem_bytes);
		if (g_pool)
			g_pool_size = tex_mem_bytes;
		else
			printf("GFX: %u Bytes Texturspeicher nicht verfuegbar\n", (unsigned)tex_mem_bytes);
	}
	return 0;
}

void gfx_frame_stats(gfx_stats *out)
{
	if (out)
		*out = g_stat_last;
}

u32 gfx_output_width(void)
{
	return g_inited ? Video_Resolution.width : 0;
}

u32 gfx_output_height(void)
{
	return g_inited ? Video_Resolution.height : 0;
}

float gfx_refresh_hz(void)
{
	return g_hz;
}

/* --------------------------------------------------------------- textures */

/* Legt w x h Texel (A8R8G8B8, Zeilenabstand src_pitch) aus dem Hauptspeicher
   im Texturspeicher ab. Der liegt im Grafikspeicher der RSX, und dorthin wird
   nur geschrieben (ganze Zeilen per memcpy). Zuruecklesen durch die PPU friert
   eine echte PS3 ein (erster Konsolentest), in RPCS3 faellt es nicht auf.
   Zeilen auf 64 Byte ausgerichtet: so wie in tests/gfx1080 erprobt, auch fuer
   ungerade Breiten wie 17 Texel. */
static int upload_texture(const u8 *px, u32 w, u32 h, u32 src_pitch, gfx_texture *out)
{
	u32 pitch = (w * 4 + TEX_PITCH_ALIGN - 1) & ~(u32)(TEX_PITCH_ALIGN - 1);
	u32 need = (pitch * h + 127) & ~127u;   /* naechste Textur auf 128 Byte */
	u8 *dst;
	u32 y;

	if (need > g_pool_size - g_pool_used) {
		printf("GFX: Texturspeicher voll (%ux%u)\n", (unsigned)w, (unsigned)h);
		return -1;
	}
	dst = g_pool + g_pool_used;
	for (y = 0; y < h; y++)
		memcpy(dst + y * pitch, px + y * src_pitch, w * 4);
	out->offset = tiny3d_TextureOffset(dst);
	if (!out->offset) {
		printf("GFX: kein RSX-Offset fuer Textur\n");
		return -1;
	}
	out->width = w;
	out->height = h;
	out->pitch = pitch;
	g_pool_used += need;
	return 0;
}

/* sil != NULL: zusaetzlich die Silhouette (Alpha des Bildes, Farbe weiss) aus
   demselben dekodierten Bild im Hauptspeicher */
static int load_png_mem(const void *data, u32 size, gfx_texture *out, gfx_texture *sil)
{
	pngData p;
	u32 x, y;
	s32 rc;

	if (sil)
		memset(sil, 0, sizeof(*sil));
	if (!out)
		return -1;
	memset(out, 0, sizeof(*out));
	if (!data || size == 0 || !g_pngdec_loaded || !g_pool)
		return -1;

	memset(&p, 0, sizeof(p));
	rc = pngLoadFromBuffer(data, size, &p);
	if (rc != 0 || !p.bmp_out || p.width == 0 || p.height == 0 ||
	    p.width > TEX_MAX_DIM || p.height > TEX_MAX_DIM || p.pitch < p.width * 4) {
		printf("GFX: PNG-Dekodierung fehlgeschlagen (0x%08x, %ux%u)\n",
		       (unsigned)rc, (unsigned)p.width, (unsigned)p.height);
		free(p.bmp_out);
		return -1;
	}
	if (upload_texture(p.bmp_out, p.width, p.height, p.pitch, out) != 0) {
		memset(out, 0, sizeof(*out));
		free(p.bmp_out);
		return -1;
	}
	if (sil) {
		/* A8R8G8B8, big endian: Byte 0 ist Alpha. Die Textur ist schon
		   hochgeladen, das Bild darf also direkt umgefaerbt werden. */
		for (y = 0; y < p.height; y++) {
			u8 *row = (u8 *)p.bmp_out + y * p.pitch;

			for (x = 0; x < p.width; x++)
				row[4 * x + 1] = row[4 * x + 2] = row[4 * x + 3] = 0xff;
		}
		if (upload_texture(p.bmp_out, p.width, p.height, p.pitch, sil) != 0)
			memset(sil, 0, sizeof(*sil));   /* fehlt sie: Mehrspieler ohne Rand */
	}
	free(p.bmp_out);
	return 0;
}

int gfx_load_png_mem(const void *data, u32 size, gfx_texture *out)
{
	return load_png_mem(data, size, out, NULL);
}

/* Ueber fs_read_file + pngLoadFromBuffer statt pngLoadFromFile: dieselbe
   Fehlerbehandlung wie fuer alle Dateien, und der Speicherweg ist erprobt. */
int gfx_load_png_file_sil(const char *path, gfx_texture *out, gfx_texture *sil)
{
	void *data;
	u32 size;
	int rc;

	if (sil)
		memset(sil, 0, sizeof(*sil));
	if (!out)
		return -1;
	memset(out, 0, sizeof(*out));
	if (!path || fs_read_file(path, &data, &size) != 0) {
		printf("GFX: %s fehlt\n", path ? path : "(null)");
		return -1;
	}
	rc = load_png_mem(data, size, out, sil);
	free(data);
	if (rc != 0)
		printf("GFX: %s nicht ladbar\n", path);
	return rc;
}

int gfx_load_png_file(const char *path, gfx_texture *out)
{
	return gfx_load_png_file_sil(path, out, NULL);
}

/* ------------------------------------------------------------------ frame */

void gfx_begin_frame(u32 clear_rgba)
{
	if (!g_inited)
		return;
	/* Tiny3D erwartet 0xAARRGGBB */
	tiny3d_Clear((clear_rgba >> 8) | (clear_rgba << 24), TINY3D_CLEAR_COLOR);
	/* tiny3d_Clear schaltet den Tiefentest wieder an (und Alphatest und Blending
	   ab): in jedem Bild neu setzen. Ohne Tiefentest braucht es auch kein z-Loeschen. */
	rsxtiny_DepthTestEnable(tiny3d_Get_GCM_Context(), 0);
	rsxtiny_DepthWriteEnable(tiny3d_Get_GCM_Context(), 0);
	tiny3d_AlphaTest(1, 0x08, TINY3D_ALPHA_FUNC_GEQUAL);
	tiny3d_BlendFunc(1, TINY3D_BLEND_FUNC_SRC_RGB_SRC_ALPHA | TINY3D_BLEND_FUNC_SRC_ALPHA_SRC_ALPHA,
			 TINY3D_BLEND_FUNC_DST_RGB_ONE_MINUS_SRC_ALPHA | TINY3D_BLEND_FUNC_DST_ALPHA_ZERO,
			 TINY3D_BLEND_RGB_FUNC_ADD | TINY3D_BLEND_ALPHA_FUNC_ADD);
	tiny3d_Project2D();
	g_blend = GFX_BLEND_ALPHA;
	g_stat_last = g_stat;
	memset(&g_stat, 0, sizeof(g_stat));
	g_z = Z_FAR;
	g_poly_open = 0;
	g_bound_offset = 0;
	g_off_x = g_off_y = 0.0f;
	g_in_frame = 1;
}

/* Wirkt in vtx() und color_quad(): so verschieben sich alle Zeichenwege
   (Sprites, gedrehte Sprites, Kacheln, Text, Rechtecke, Verlaeufe) gleich. */
void gfx_set_offset(float dx, float dy)
{
	/* NaN/Inf wuerden jedes weitere Quad dieses Bildes verschwinden lassen */
	g_off_x = fabsf(dx) < GFX_W ? dx : 0.0f;
	g_off_y = fabsf(dy) < GFX_H ? dy : 0.0f;
}

/* Nichts zu tun: kein Bild offen, leere Flaeche oder ganz durchsichtig */
static int skip(float w, float h, u32 rgba)
{
	return !g_in_frame || !(w > 0.0f) || !(h > 0.0f) || (rgba & 0xff) == 0;
}

static int tex_ok(const gfx_texture *t)
{
	return t && t->offset && t->width && t->height;
}

/* Zeichnet die gesammelten Quads (ein Zeichenaufruf der RSX) */
static void close_poly(void)
{
	if (g_poly_open) {
		tiny3d_End();
		g_poly_open = 0;
		g_stat.calls++;
	}
}

/* CLAMP statt Tiny3Ds Standard REPEAT: sonst mischt der lineare Filter an den
   Raendern Texel der gegenueberliegenden Seite hinein. Jede Bindung leert den
   Texturcache der RSX, daher nur bei Wechsel. Nie bei offenem Polygon aufrufen. */
static void bind(const gfx_texture *t, int flags)
{
	int smooth = (flags & GFX_LINEAR) ? TEXTURE_LINEAR : TEXTURE_NEAREST;

	if (t->offset == g_bound_offset && smooth == g_bound_smooth)
		return;
	close_poly();   /* die offenen Quads zeichnet tiny3d_End noch mit der alten Textur */
	tiny3d_SetTextureWrap(0, t->offset, t->width, t->height, t->pitch,
			      TINY3D_TEX_FORMAT_A8R8G8B8, TEXTWRAP_CLAMP, TEXTWRAP_CLAMP, smooth);
	g_stat.binds++;
	g_bound_offset = t->offset;
	g_bound_smooth = smooth;
}

/* Vor jedem Quad. Das Polygon wird erst hier geoeffnet: ein tiny3d_End() ohne
   Vertices laesst Tiny3D im Zustand "Polygon offen", und jedes weitere
   tiny3d_SetPolygon() dieses Bildes waere wirkungslos. Texturierte und
   einfarbige Quads haben verschiedene Vertexformate (Shader): nie gemischt. */
static void quad_slot(int textured)
{
	if (g_poly_open && (g_poly_quads == QUADS_PER_CALL || g_poly_tex != textured))
		close_poly();
	if (!g_poly_open) {
		tiny3d_SetPolygon(TINY3D_QUADS);
		g_poly_open = 1;
		g_poly_quads = 0;
		g_poly_tex = textured;
	}
	g_poly_quads++;
	g_stat.quads++;
}

/* Flaeche eines Quads auf dem Bildschirm (sichtbarer Teil), fuer die
   Leistungsanzeige: Summe / (1920x1080) = wie oft jedes Pixel gefuellt wird */
static void count_area(float x, float y, float w, float h)
{
	float x0 = x < 0.0f ? 0.0f : x, y0 = y < 0.0f ? 0.0f : y;
	float x1 = x + w > GFX_W ? GFX_W : x + w, y1 = y + h > GFX_H ? GFX_H : y + h;

	if (x1 > x0 && y1 > y0)
		g_stat.area += (x1 - x0) * (y1 - y0);
}

/* Ende eines gfx_*-Aufrufs. Das Polygon bleibt offen: der naechste Aufruf mit
   derselben Textur haengt seine Quads an (siehe Kopf der Datei). */
static void draw_done(void)
{
}

static void vtx(float x, float y, u32 rgba, float u, float v)
{
	tiny3d_VertexPos(x + g_off_x, y + g_off_y, g_z);
	tiny3d_VertexColor(rgba);
	tiny3d_VertexTexture(u, v);
}

static void tex_quad(float x, float y, float w, float h,
		     float u0, float v0, float u1, float v1, u32 rgba)
{
	quad_slot(1);
	count_area(x + g_off_x, y + g_off_y, w, h);
	vtx(x, y, rgba, u0, v0);
	vtx(x + w, y, rgba, u1, v0);
	vtx(x + w, y + h, rgba, u1, v1);
	vtx(x, y + h, rgba, u0, v1);
}

static void color_quad(float x, float y, float w, float h, u32 top, u32 bottom)
{
	x += g_off_x;
	y += g_off_y;
	quad_slot(0);
	count_area(x, y, w, h);
	tiny3d_VertexPos(x, y, g_z);         tiny3d_VertexColor(top);
	tiny3d_VertexPos(x + w, y, g_z);     tiny3d_VertexColor(top);
	tiny3d_VertexPos(x + w, y + h, g_z); tiny3d_VertexColor(bottom);
	tiny3d_VertexPos(x, y + h, g_z);     tiny3d_VertexColor(bottom);
}

void gfx_end_frame(void)
{
	if (!g_inited)
		return;
	/* tiny3d_Clear fuellt auch die 4:3-Balken mit der Hintergrundfarbe, und was
	   ueber 0..1080 hinausragt, landete darin: zuletzt schwarz uebermalen. */
	if (g_in_frame && g_letterbox) {
		g_off_x = g_off_y = 0.0f;   /* Balken decken genau den Rand ab, auch beim Wackeln */
		color_quad(-16.0f, -400.0f, GFX_W + 32.0f, 400.0f, 0x000000ff, 0x000000ff);
		color_quad(-16.0f, GFX_H, GFX_W + 32.0f, 400.0f, 0x000000ff, 0x000000ff);
	}
	close_poly();
	g_in_frame = 0;
	tiny3d_Flip();   /* wartet auf VSync, verarbeitet die sysutil-Callbacks */
}

/* ------------------------------------------------------------------ blend */

/* Additiv (Leuchten, Funken): Farbe * Alpha wird zum Hintergrund addiert, nie dunkler.
   Ein Wechsel schliesst das offene Polygon (die Quads davor zeichnen noch im alten Modus). */
void gfx_blend(int mode)
{
	if (!g_in_frame || mode == g_blend)
		return;
	close_poly();
	if (mode == GFX_BLEND_ADD)
		tiny3d_BlendFunc(1, TINY3D_BLEND_FUNC_SRC_RGB_SRC_ALPHA | TINY3D_BLEND_FUNC_SRC_ALPHA_SRC_ALPHA,
				 TINY3D_BLEND_FUNC_DST_RGB_ONE | TINY3D_BLEND_FUNC_DST_ALPHA_ONE,
				 TINY3D_BLEND_RGB_FUNC_ADD | TINY3D_BLEND_ALPHA_FUNC_ADD);
	else
		tiny3d_BlendFunc(1, TINY3D_BLEND_FUNC_SRC_RGB_SRC_ALPHA | TINY3D_BLEND_FUNC_SRC_ALPHA_SRC_ALPHA,
				 TINY3D_BLEND_FUNC_DST_RGB_ONE_MINUS_SRC_ALPHA | TINY3D_BLEND_FUNC_DST_ALPHA_ZERO,
				 TINY3D_BLEND_RGB_FUNC_ADD | TINY3D_BLEND_ALPHA_FUNC_ADD);
	g_blend = mode;
}

/* ---------------------------------------------------------------- drawing */

/* Ecke (dx,dy) relativ zur Mitte, gedreht. y zeigt nach unten, daher dreht ein
   positiver Winkel im Uhrzeigersinn. */
static void rot_vtx(float cx, float cy, float dx, float dy, float c, float s,
		    u32 rgba, float u, float v)
{
	vtx(cx + dx * c - dy * s, cy + dx * s + dy * c, rgba, u, v);
}

/* (bx, by, bw, bh) = Teilbild eines Atlas, das sich wie eine eigene Textur verhalten soll - der Halbtexel-Einzug bei GFX_LINEAR
   entfaellt an seinen Kanten (dort liegt im Atlas 1 Texel Rand mit dem Kanten-Texel = CLAMP der Einzeltextur) */
static void draw_in(const gfx_texture *t, float bx, float by, float bw, float bh, float sx, float sy, float sw, float sh,
		    float x, float y, float w, float h, float angle, u32 rgba, int flags);

void gfx_draw(const gfx_texture *t, float sx, float sy, float sw, float sh,
	      float x, float y, float w, float h, float angle, u32 rgba, int flags)
{
	if (!tex_ok(t))
		return;
	draw_in(t, 0.0f, 0.0f, (float)t->width, (float)t->height, sx, sy, sw, sh, x, y, w, h, angle, rgba, flags);
}

void gfx_draw_in(const gfx_texture *t, float bx, float by, float bw, float bh, float sx, float sy, float sw, float sh,
		 float x, float y, float w, float h, float angle, u32 rgba, int flags)
{
	draw_in(t, bx, by, bw, bh, sx, sy, sw, sh, x, y, w, h, angle, rgba, flags);
}

static void draw_in(const gfx_texture *t, float bx, float by, float bw, float bh, float sx, float sy, float sw, float sh,
		    float x, float y, float w, float h, float angle, u32 rgba, int flags)
{
	float u0, v0, u1, v1;

	if (!tex_ok(t) || skip(w, h, rgba))
		return;
	/* Exakte Texelkanten: Pixelmitten liegen immer innerhalb des Ausschnitts,
	   an den Texturraendern greift CLAMP. */
	u0 = sx / t->width;
	u1 = (sx + sw) / t->width;
	v0 = sy / t->height;
	v1 = (sy + sh) / t->height;
	if (flags & GFX_LINEAR) {
		/* Bilinear liest einen halben Texel ueber den Ausschnitt hinaus: bei
		   Teilausschnitten (Animationsframes) bluete sonst der Nachbarframe ein.
		   An den Texturraendern regelt das CLAMP. */
		if (sx > bx)           u0 += 0.5f / t->width;
		if (sx + sw < bx + bw)  u1 -= 0.5f / t->width;
		if (sy > by)           v0 += 0.5f / t->height;
		if (sy + sh < by + bh)  v1 -= 0.5f / t->height;
	}
	if (flags & GFX_FLIP_X) {
		float tmp = u0;
		u0 = u1;
		u1 = tmp;
	}
	bind(t, flags);
	if (angle == 0.0f) {
		tex_quad(x, y, w, h, u0, v0, u1, v1, rgba);
	} else {
		/* auf der CPU drehen: spart eine Matrix (und deren Upload) je Sprite */
		float c = cosf(angle), s = sinf(angle);
		float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh;

		quad_slot(1);
		g_stat.area += w * h;
		rot_vtx(cx, cy, -hw, -hh, c, s, rgba, u0, v0);
		rot_vtx(cx, cy,  hw, -hh, c, s, rgba, u1, v0);
		rot_vtx(cx, cy,  hw,  hh, c, s, rgba, u1, v1);
		rot_vtx(cx, cy, -hw,  hh, c, s, rgba, u0, v1);
	}
	draw_done();
}

/* Teilbild (bx..bh) mit Ausschnitt (sx..sh), Mitte (cx, cy), halbe Groesse (hw, hh), danach mit der 2x2-Matrix
   m = { m00, m01, m10, m11 } verformt (Ecke = Mitte + m * (+-hw, +-hh)): Stauchen/Strecken in jede Richtung,
   ohne die Textur zu drehen (das Licht der Kugeln bleibt oben links). */
void gfx_draw_affine(const gfx_texture *t, float bx, float by, float bw, float bh, float sx, float sy, float sw, float sh,
		     float cx, float cy, float hw, float hh, const float *m, u32 rgba, int flags)
{
	float u0, v0, u1, v1, ax, ay, bx2, by2;

	if (!tex_ok(t) || skip(hw, hh, rgba))
		return;
	u0 = sx / t->width;
	u1 = (sx + sw) / t->width;
	v0 = sy / t->height;
	v1 = (sy + sh) / t->height;
	if (flags & GFX_LINEAR) {
		if (sx > bx)           u0 += 0.5f / t->width;
		if (sx + sw < bx + bw)  u1 -= 0.5f / t->width;
		if (sy > by)           v0 += 0.5f / t->height;
		if (sy + sh < by + bh)  v1 -= 0.5f / t->height;
	}
	bind(t, flags);
	quad_slot(1);
	/* Spalten der Matrix mal halbe Groesse */
	ax = m[0] * hw;
	ay = m[2] * hw;
	bx2 = m[1] * hh;
	by2 = m[3] * hh;
	g_stat.area += 4.0f * hw * hh;
	vtx(cx - ax - bx2, cy - ay - by2, rgba, u0, v0);
	vtx(cx + ax - bx2, cy + ay - by2, rgba, u1, v0);
	vtx(cx + ax + bx2, cy + ay + by2, rgba, u1, v1);
	vtx(cx - ax + bx2, cy - ay + by2, rgba, u0, v1);
	draw_done();
}

void gfx_draw_simple(const gfx_texture *t, float x, float y, float w, float h, u32 rgba, int flags)
{
	if (tex_ok(t))
		gfx_draw(t, 0.0f, 0.0f, t->width, t->height, x, y, w, h, 0.0f, rgba, flags);
}

/* Mit CLAMP wiederholt die RSX nicht selbst: jede Kachel ist ein eigenes Quad,
   angeschnittene Kacheln bekommen einen passenden Teil-UV-Bereich. */
void gfx_draw_tiled_x(const gfx_texture *t, float x, float y, float w, float h,
		      float tile_w, float offset, u32 rgba, int flags)
{
	float o, end = x + w;
	int i;

	if (!tex_ok(t) || skip(w, h, rgba) || !(tile_w > 0.0f) || w / tile_w > MAX_TILES)
		return;
	o = fmodf(offset, tile_w);
	if (o < 0.0f)
		o += tile_w;
	if (!(o >= 0.0f && o < tile_w))   /* NaN/Inf im Versatz */
		o = 0.0f;
	bind(t, flags);
	for (i = 0; i <= MAX_TILES + 1; i++) {
		float tx = x - o + i * tile_w;   /* Kachelanfang, ohne Rundungsfehler aufzusummieren */
		float a = tx > x ? tx : x;
		float b = tx + tile_w < end ? tx + tile_w : end;
		float ua, ub;

		if (a >= end)
			break;
		if (b <= a)
			continue;
		ua = (a - tx) / tile_w;
		ub = (b - tx) / tile_w;
		if (flags & GFX_FLIP_X) {
			ua = 1.0f - ua;
			ub = 1.0f - ub;
		}
		tex_quad(a, y, b - a, h, ua, 0.0f, ub, 1.0f, rgba);
	}
	draw_done();
}

void gfx_draw_tiled_y(const gfx_texture *t, float x, float y, float w, float h,
		      float tile_h, u32 rgba, int flags)
{
	float u0 = 0.0f, u1 = 1.0f, end = y + h;
	int i;

	if (!tex_ok(t) || skip(w, h, rgba) || !(tile_h > 0.0f) || h / tile_h > MAX_TILES)
		return;
	if (flags & GFX_FLIP_X) {
		u0 = 1.0f;
		u1 = 0.0f;
	}
	bind(t, flags);
	for (i = 0; i <= MAX_TILES; i++) {
		float ty = y + i * tile_h;
		float b = ty + tile_h < end ? ty + tile_h : end;

		if (!(ty < end))
			break;
		tex_quad(x, ty, w, b - ty, u0, 0.0f, u1, (b - ty) / tile_h, rgba);
	}
	draw_done();
}

/* Beliebiges Viereck (Ecken im Uhrzeigersinn: oben links, oben rechts, unten rechts, unten links), Farbe je Ecke */
void gfx_quad_color(const float *xy, const u32 *rgba)
{
	int i;

	if (!g_in_frame)
		return;
	quad_slot(0);
	for (i = 0; i < 4; i++) {
		tiny3d_VertexPos(xy[2 * i] + g_off_x, xy[2 * i + 1] + g_off_y, g_z);
		tiny3d_VertexColor(rgba[i]);
	}
	draw_done();
}

void gfx_rect(float x, float y, float w, float h, u32 rgba)
{
	if (skip(w, h, rgba))
		return;
	color_quad(x, y, w, h, rgba, rgba);
	draw_done();
}

void gfx_rect_gradient(float x, float y, float w, float h, u32 top_rgba, u32 bottom_rgba)
{
	if (skip(w, h, top_rgba | bottom_rgba))
		return;
	color_quad(x, y, w, h, top_rgba, bottom_rgba);
	draw_done();
}

/* ------------------------------------------------------------- screenshot */

/* Speichert das zuletzt fertig gerenderte Bild als PPM. Nur direkt nach
   gfx_end_frame(): dessen waitFlip() hat bestaetigt, dass das vorige Bild fertig
   ist, und genau dieser Puffer ist Video_buffer[Video_currentBuffer], bis das
   naechste Bild hineinrendert. Auf Hardware langsam (~0,5 s): die PPU liest
   RSX-Speicher nur mit ~16 MB/s. */
/* Wie gfx_screenshot, aber jedes zweite Pixel (halbe Aufloesung, fuer Bildserien im Autotest) */
int gfx_screenshot_half(const char *path)
{
	static u8 row[960 * 3];
	const u8 *fb;
	u32 x, y, w, h;
	FILE *f;
	int ok = 1;

	if (!g_inited || !path)
		return -1;
	w = Video_Resolution.width / 2;
	h = Video_Resolution.height / 2;
	if (w > 960)
		return -1;
	fb = (const u8 *)Video_buffer[Video_currentBuffer];
	f = fopen(path, "wb");
	if (!f)
		return -1;
	fprintf(f, "P6\n%u %u\n255\n", (unsigned)w, (unsigned)h);
	for (y = 0; y < h && ok; y++) {
		const u8 *src = fb + (2 * y) * Video_pitch;

		for (x = 0; x < w; x++) {
			row[x * 3 + 0] = src[x * 8 + 1];
			row[x * 3 + 1] = src[x * 8 + 2];
			row[x * 3 + 2] = src[x * 8 + 3];
		}
		ok = fwrite(row, 3, w, f) == w;
	}
	fclose(f);
	return ok ? 0 : -1;
}

int gfx_screenshot(const char *path)
{
	static u8 row[1920 * 3];
	const u8 *fb;
	u32 x, y, w, h;
	FILE *f;
	int ok = 1;

	if (!g_inited || !path)
		return -1;
#ifdef GFX_TILED
	/* gekachelte Bildpuffer liegen nicht zeilenweise im Speicher (Autotests
	   werden deshalb ohne Kacheln gebaut) */
	printf("GFX: Screenshot im Kachel-Test nicht moeglich\n");
	return -1;
#endif
	w = Video_Resolution.width;
	h = Video_Resolution.height;
	if (w > 1920)
		return -1;
	fb = (const u8 *)Video_buffer[Video_currentBuffer];
	f = fopen(path, "wb");
	if (!f) {
		printf("GFX: Screenshot %s nicht schreibbar\n", path);
		return -1;
	}
	if (fprintf(f, "P6\n%u %u\n255\n", (unsigned)w, (unsigned)h) < 0)
		ok = 0;
	for (y = 0; y < h && ok; y++) {
		const u8 *src = fb + y * Video_pitch;

		for (x = 0; x < w; x++) {   /* XRGB, big endian */
			row[x * 3 + 0] = src[x * 4 + 1];
			row[x * 3 + 1] = src[x * 4 + 2];
			row[x * 3 + 2] = src[x * 4 + 3];
		}
		ok = fwrite(row, 3, w, f) == w;
	}
	if (fclose(f) != 0)
		ok = 0;
	if (!ok) {
		printf("GFX: Screenshot %s unvollstaendig\n", path);
		return -1;
	}
	printf("GFX: Screenshot gespeichert: %s\n", path);
	return 0;
}
