/* TEEpy Blobs - Effekte: Funken, Ringe, schwebende Texte, Wackeln, Blitz (alles additiv). */
#ifndef BLOBS_FX_H
#define BLOBS_FX_H

#include <ppu-types.h>

void fx_reset(void);
void fx_update(float dt);
void fx_draw(void);         /* Funken, Ringe (additiv) */
void fx_draw_texts(void);   /* schwebende Texte (ueber allem) */

/* Funkenregen: count Funken mit Farbe col, Tempo speed (px/s) */
void fx_burst(float x, float y, u32 col, int count, float speed, float size);
void fx_ring(float x, float y, float r0, float r1, u32 col, float dur);
void fx_spark(float x, float y, u32 col, float size, float life);   /* einzelnes Funkeln */
void fx_text(float x, float y, const char *s, u32 col, float size);
/* wie fx_text; ein laufender Text mit derselben Marke (> 0) wird ersetzt (Kombo-Meldungen) */
void fx_text_tag(float x, float y, const char *s, u32 col, float size, int tag);
void fx_shake(float amount);
void fx_flash(u32 col, float alpha);
void fx_shake_enable(int on);

/* aktueller Versatz durch Wackeln */
void fx_offset(float *dx, float *dy);
void fx_draw_flash(void);
int fx_count(void);

#endif
