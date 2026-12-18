/* TEEpy Blobs - Spielstand USRDIR/save.dat (Rekord, Sterne, Einstellungen) */
#ifndef BLOBS_SAVE_H
#define BLOBS_SAVE_H

#include <ppu-types.h>

#include "game.h"

#define SAVE_MAGIC   0x54424C42u   /* "TBLB" */
#define SAVE_VERSION 2u            /* v2: Rekord je Endlos-Schwierigkeit, 12 Sprachen (v1 wird beim Laden uebernommen) */

typedef struct {
	u32 magic, version;
	u32 best_mode[ENDLESS_MODES];   /* Endlos-Rekord je Schwierigkeit (EM_*) */
	u32 stage_best[STAGES];
	u8 stars[STAGES];
	u8 unlocked;          /* freigeschaltete Level (1..STAGES) */
	u8 music, sfx;        /* 0..10 */
	u8 rumble, shake;     /* 0/1 */
	u8 lang;              /* Index in tools/strings.py LANGS (0 Deutsch, 1 Englisch, ...) */
	u8 seen_help;
	u8 last_mode;         /* zuletzt gewaehlte Endlos-Schwierigkeit */
	u8 lang_chosen;       /* 1 = Sprache beim ersten Start gewaehlt (sonst fragt das Spiel beim Start) */
	u8 pad[1];
	u32 games;
	u32 crc;
} save_data;

void save_defaults(save_data *s);
void save_load(save_data *s);
void save_write(save_data *s);   /* im Hintergrund */

#endif
