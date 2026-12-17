/* TEEpy Blobs - Spielstand (siehe save.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sysutil/sysutil.h>

#include "platform/fs.h"
#include "platform/sys.h"
#include "save.h"
#include "lang_gen.h"

/* Version 1 (bis 17.12.): ein Endlos-Rekord, Sprache 0/1 */
typedef struct {
	u32 magic, version;
	u32 best_endless;
	u32 stage_best[STAGES];
	u8 stars[STAGES];
	u8 unlocked, music, sfx, rumble, shake, lang, seen_help;
	u8 pad[3];
	u32 games;
	u32 crc;
} save_v1;

static u32 crc32(const void *data, u32 n)
{
	const u8 *p = data;
	u32 c = 0xFFFFFFFFu, i;
	int k;

	for (i = 0; i < n; i++) {
		c ^= p[i];
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

void save_defaults(save_data *s)
{
	s32 lang = 4;

	memset(s, 0, sizeof(*s));
	s->magic = SAVE_MAGIC;
	s->version = SAVE_VERSION;
	s->unlocked = 1;
	s->music = 7;
	s->sfx = 8;
	s->rumble = 1;
	s->shake = 1;
	/* Systemsprache der PS3 -> Spielsprache (Index tools/strings.py); unbekannt: Englisch */
	if (sysUtilGetSystemParamInt(SYSUTIL_SYSTEMPARAM_ID_LANG, &lang) != 0)
		lang = 1;
	switch (lang) {
	case 4:  s->lang = 0; break;   /* Deutsch */
	case 3:  s->lang = 2; break;   /* Spanisch */
	case 2:  s->lang = 3; break;   /* Franzoesisch */
	case 5:  s->lang = 4; break;   /* Italienisch */
	case 7: case 17: s->lang = 5; break;   /* Portugiesisch (PT, BR) */
	case 16: s->lang = 6; break;   /* Polnisch */
	case 19: s->lang = 7; break;   /* Tuerkisch */
	case 6:  s->lang = 8; break;   /* Niederlaendisch */
	case 13: s->lang = 9; break;   /* Schwedisch */
	case 8:  s->lang = 10; break;  /* Russisch */
	default: s->lang = 1; break;   /* Englisch */
	}
	s->last_mode = EM_NORMAL;
}

void save_load(save_data *s)
{
	char p[512];
	void *data = NULL;
	u32 size = 0;

	save_defaults(s);
	if (fs_read_file(sys_path(p, sizeof(p), "save.dat"), &data, &size) != 0) {
		printf("SAVE: kein Spielstand, neu\n");
		return;
	}
	if (size == sizeof(save_v1)) {
		/* Version 1 uebernehmen */
		save_v1 o;

		memcpy(&o, data, sizeof(o));
		if (o.magic == SAVE_MAGIC && o.version == 1u && o.crc == crc32(&o, (u32)(sizeof(o) - sizeof(o.crc)))) {
			s->best_mode[EM_NORMAL] = o.best_endless;
			memcpy(s->stage_best, o.stage_best, sizeof(s->stage_best));
			memcpy(s->stars, o.stars, sizeof(s->stars));
			s->unlocked = o.unlocked < 1 ? 1 : o.unlocked > STAGES ? STAGES : o.unlocked;
			s->music = o.music > 10 ? 7 : o.music;
			s->sfx = o.sfx > 10 ? 8 : o.sfx;
			s->rumble = o.rumble;
			s->shake = o.shake;
			s->lang = o.lang > 1 ? 0 : o.lang;
			s->seen_help = o.seen_help;
			s->games = o.games;
			printf("SAVE: Version 1 uebernommen, Rekord %u\n", (unsigned)o.best_endless);
		} else {
			printf("SAVE: Spielstand v1 ungueltig, neu\n");
		}
	} else if (size == sizeof(save_data)) {
		save_data t;

		memcpy(&t, data, sizeof(t));
		if (t.magic == SAVE_MAGIC && t.version == SAVE_VERSION &&
		    t.crc == crc32(&t, (u32)(sizeof(t) - sizeof(t.crc)))) {
			*s = t;
			if (s->unlocked < 1) s->unlocked = 1;
			if (s->unlocked > STAGES) s->unlocked = STAGES;
			if (s->music > 10) s->music = 10;
			if (s->sfx > 10) s->sfx = 10;
			if (s->lang >= LANG_COUNT) s->lang = 1;
			if (s->last_mode >= ENDLESS_MODES) s->last_mode = EM_NORMAL;
			printf("SAVE: geladen, Rekord %u, %u Level frei\n", (unsigned)s->best_mode[EM_NORMAL], (unsigned)s->unlocked);
		} else {
			printf("SAVE: Spielstand ungueltig, neu\n");
		}
	} else {
		printf("SAVE: falsche Groesse %u, neu\n", (unsigned)size);
	}
	free(data);
}

void save_write(save_data *s)
{
	char p[512];

	s->magic = SAVE_MAGIC;
	s->version = SAVE_VERSION;
	s->crc = crc32(s, (u32)(sizeof(*s) - sizeof(s->crc)));
	if (fs_write_file_async(sys_path(p, sizeof(p), "save.dat"), s, sizeof(*s)) != 0)
		printf("SAVE: Schreiben fehlgeschlagen\n");
}
