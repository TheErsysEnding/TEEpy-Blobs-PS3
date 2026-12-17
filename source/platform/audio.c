/*
 * Soundeffekte: eigener Mixer auf PSL1GHT libaudio (siehe audio.h).
 *
 * Ablauf wie in PSL1GHTs samples/audio/audiosync: Port oeffnen (2 Kanaele,
 * 8 Bloecke a 256 Float-Samples = 5,33 ms bei 48 kHz), Puffer nullen,
 * Notify-Event-Queue setzen, Port starten. Ein eigener PPU-Thread wartet auf
 * das Block-Ereignis und haelt LEAD_BLOCKS Bloecke vor dem Lesezeiger der
 * Hardware gefuellt.
 *
 * Gruppen (ein neuer Sound der Gruppe blendet den vorigen in einem
 * Block aus, z. B. die Stimmen der Stufenkarten) und Dauerschleifen (Sturm,
 * Feuer) mit weich gleitender Lautstaerke.
 *
 * Der Hauptthread schickt Befehle (abspielen, Schleife, alles stoppen) ueber einen
 * lock-freien Ring mit genau einem Schreiber (Hauptthread) und einem Leser
 * (Mixer). Er blockiert dadurch nie; ist der Ring voll, faellt ein Sound aus.
 * Die Stimmen gehoeren allein dem Mixer-Thread.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <audio/audio.h>
#include <sys/event_queue.h>
#include <sys/file.h>
#include <sys/thread.h>
#include <sysmodule/sysmodule.h>

#include "audio.h"
#include "fs.h"
#include "ima_adpcm.h"
#ifdef TEE_LIVE
#include "tee_live/tee_live.h"   /* TEE Live (13.11.): gemischte Bloecke an Stream und AVI-Aufnahme */
#endif

#define OUT_RATE      48000
#define OUT_CH        AUDIO_PORT_2CH
#define BLOCK_FLOATS  (OUT_CH * AUDIO_BLOCK_SAMPLES)

/* Vorlauf in Bloecken (je 5,33 ms): so lange darf der Mixer-Thread
   ausgebremst werden, ohne dass es knackt. 3 Bloecke = 16 ms Puffer bei
   16..21 ms Verzoegerung vom audio_play() bis zum Lautsprecher. */
#define LEAD_BLOCKS   3

/* Knapp ueber dem Hauptthread (SYS_PROCESS_PARAM 1001, kleiner = wichtiger):
   ein langer Frame (Screenshot, PNG laden) darf den Ton nicht aushungern. */
#define MIXER_PRIO    1000
#define MIXER_STACK   (64 * 1024)

/* Wartezeit auf das Block-Ereignis; bestimmt, wie schnell der Thread das
   Beenden-Flag sieht, falls einmal keine Ereignisse kommen. */
#define EVENT_TIMEOUT_US 20000
#define LV2_ETIMEDOUT    0x8001000Bu

#define CMD_RING      64   /* Zweierpotenz: freilaufende Indizes */

/* Summen ueber 1 werden weich begrenzt: bis zum Knie linear, darueber
   asymptotisch gegen 1 (stetige Steigung am Knie, kein hartes Clipping). */
#define SOFT_KNEE     0.75f

/* Obergrenze pro Sound: schuetzt vor riesigen Allokationen durch kaputte
   oder versehentlich ausgetauschte Dateien. */
#define MAX_SOUND_SECONDS 120

/* PPU: Speicherzugriffe vor/nach dem Ringindex ordnen (Compiler und CPU) */
#define mem_barrier() __asm__ volatile("lwsync" ::: "memory")

typedef struct {
	s16 *pcm;       /* 48 kHz, bei Stereo verschraenkt L,R */
	u32 frames;     /* Samples pro Kanal */
	u32 channels;   /* 1 oder 2 */
} sound;

typedef struct {
	const sound *snd;   /* NULL = frei */
	u32 pos;            /* naechster Frame */
	float gl, gr;       /* Lautstaerke je Seite, inkl. 1/32768 */
	u32 serial;         /* Startreihenfolge, fuer "aelteste ersetzen" */
	u8 group;           /* 0 = keine Gruppe */
	u8 stopping;        /* im naechsten Block ausblenden, dann frei */
	u8 prio;            /* 1 = wichtiger Hinweis-Ton (audio_play_prio): kein normaler Ton ersetzt ihn */
	u8 music;           /* Musik-Stimme (audio_play_music) - in den Musik-Puffer, eigener Regler */
} voice;

/* Dauerschleife: wechselt der Sound, wird erst ausgeblendet, dann neu begonnen */
typedef struct {
	const sound *snd;   /* laeuft (NULL = still) */
	const sound *want;  /* soll laufen */
	u32 pos;
	float gain, target; /* 0..1, gleitet mit LOOP_RAMP je Block */
} loop_voice;

enum { CMD_PLAY = 0, CMD_STOP_ALL, CMD_LOOP, CMD_STREAM,   /* STREAM arg = Stream-ID + 1 (0 = aus), gl = Ziel */
       CMD_STOP_GROUP };                                  /* arg = Gruppe - ihre Stimmen blenden weich aus (audio_stop_group) */

typedef struct {
	u8 type;
	u8 arg;             /* PLAY: Gruppe, LOOP: Kanal */
	u8 prio;            /* PLAY: Bit 0 = Vorrang (audio_play_prio), Bit 1 = Musik (audio_play_music) */
	const sound *snd;
	float gl, gr;       /* LOOP: gl = Ziel-Lautstaerke 0..1 */
} command;

/* Schleifen gleiten in ~0,4 s von 0 auf 1 (187,5 Bloecke je s) */
#define LOOP_RAMP     (1.0f / 75.0f)

/* Ressourcen, die audio_shutdown() wieder freigeben muss */
enum {
	HAVE_MODULE = 1 << 0,   /* SYSMODULE_AUDIO von uns geladen */
	HAVE_LIB    = 1 << 1,
	HAVE_QUEUE  = 1 << 2,
	HAVE_PORT   = 1 << 3,
	HAVE_NOTIFY = 1 << 4,
	HAVE_START  = 1 << 5,
	HAVE_THREAD = 1 << 6,
	HAVE_STREAMER = 1 << 7   /* Lese-Thread der Musik-Streams */
};

static u32 a_have;
static int a_ready;
static u32 a_port;
static audioPortConfig a_cfg;
static sys_event_queue_t a_queue;
static sys_ipc_key_t a_key;
static sys_ppu_thread_t a_thread;
static volatile int a_quit;
static volatile float a_master = 1.0f;
static volatile float a_music = 1.0f;   /* Regler fuer Kanal 0 und Musik-Stimmen (nicht von "Soundeffekte Aus" betroffen) */

static sound a_sounds[AUDIO_MAX_SOUNDS];
static int a_sound_count;

static command a_cmds[CMD_RING];
/* nur Hauptthread: zuletzt geschickte Schleifen (audio_loop schickt nur Aenderungen) */
static int a_loop_id[AUDIO_MAX_LOOPS] = { -1, -1, -1 };   /* Kanal 0 Musik, 1-2 weitere Dauerschleifen */
static float a_loop_vol[AUDIO_MAX_LOOPS];
static volatile u32 a_cmd_head;   /* schreibt nur der Hauptthread */
static volatile u32 a_cmd_tail;   /* schreibt nur der Mixer */

/* nur Mixer-Thread */
static voice a_voices[AUDIO_MAX_VOICES];
static loop_voice a_loops[AUDIO_MAX_LOOPS];
static u32 a_serial;
static float a_mix_master, a_mix_music;

/* ------------------------------------------------- Musik-Streams
   Lese-Thread (Schreiber) -> Ring -> Mixer (Leser), lock-frei wie der Befehls-Ring. Der Mixer bestimmt, was laeuft: nach dem
   Ausblenden schickt er einen Auftrag (Stream, Start-Sample, neue Generation); der Lese-Thread leert dann den Ring, liest ab
   dieser Stelle und meldet die Generation als bereit. Bis Daten da sind, mischt der Mixer nichts und blendet nicht ein (kein
   Knacken, auch beim Weitermachen mitten im Stueck). Zu leerer Ring: Rest des Blocks still (gezaehlt, Log). */
#define STREAM_RING     (1u << 17)   /* Samples (mono s16) = 2,73 s, 256 KB */
#define STREAM_CHUNK    16384u       /* Samples je Lesen = 32 KB, 0,34 s */
#define STREAM_POLL_US  10000        /* Lese-Thread schaut alle 10 ms nach */
#define STREAMER_PRIO   1100         /* hinter Hauptthread (1001) und Mixer (1000), vor fs (1500); der Ring (2,7 s) ueberbrueckt Wartezeiten */
#define STREAMER_STACK  (16 * 1024)

/* die langen Stuecke liegen als IMA ADPCM 4:1 vor (ima_adpcm.h, WAV 0x11, 1024-Byte-Bloecke); der Lese-Thread
   liest bis zu STREAM_IMA_BLOCKS Bloecke und dekodiert sie selbst (nie der Haupt- oder Mixer-Thread). PCM-WAV geht weiter. */
#define STREAM_IMA_BLOCKS (STREAM_CHUNK / IMA_SPB)   /* 8 Bloecke = 8 KB lesen, 16328 Samples */

typedef struct {
	char path[256];
	u32 data_off;   /* Byte-Anfang der Samples */
	u32 frames;     /* Samples (mono) = Schleifenlaenge */
	u8 ima;         /* 1 = IMA ADPCM (Bloecke zu IMA_BLOCK_ALIGN Bytes, IMA_SPB Samples) */
} stream_info;

/* nur Mixer-Thread */
typedef struct {
	int cur, want;          /* Stream-ID, -1 = still */
	float gain, target;
	u32 gen;                /* Generation des laufenden Auftrags */
	u32 p0, rd;             /* Start-Sample des Auftrags, seitdem verbraucht */
} stream_voice;

static stream_info a_streams[AUDIO_MAX_STREAMS];
static volatile u32 a_stream_count;    /* schreibt nur der Hauptthread (vor dem ersten Auftrag) */
static stream_voice a_sv = { -1, -1, 0.0f, 0.0f, 0, 0, 0 };
static int a_sv_sid = -1;              /* nur Hauptthread: zuletzt geschickt (audio_music_stream schickt nur Aenderungen) */
static float a_sv_vol;
static s16 a_ring[STREAM_RING];
static volatile s32 s_req_sid = -1;    /* Auftrag: schreibt nur der Mixer (erst Inhalt, dann s_req_gen) */
static volatile u32 s_req_pos, s_req_gen;
static volatile u32 s_ready_gen, s_wr;   /* schreibt nur der Lese-Thread (erst s_wr = 0, dann s_ready_gen) */
static volatile u32 s_rd;                /* schreibt nur der Mixer: verbraucht (gibt Platz frei) */
static volatile u32 s_underruns;
static volatile int s_quit;
static sys_ppu_thread_t s_thread;

static float clampf(float v, float lo, float hi)
{
	return v > lo ? (v < hi ? v : hi) : lo;   /* NaN -> lo */
}

/* ------------------------------------------------------------------ Mixer */

/* Freie Stimme, sonst die aelteste, die der neue Ton ersetzen darf: ein normaler Ton nie eine
   Vorrang-Stimme (wichtige Hinweise sollen nicht von vielen kurzen Toenen abgeschnitten werden);
   ein Vorrang-Ton ersetzt zuerst die aelteste normale Stimme. Keine passende: der Ton entfaellt. */
static void start_voice(const sound *s, float gl, float gr, u8 group, u8 prio, u8 music)
{
	voice *best = NULL;
	int i;

	/* der vorige Sound der Gruppe blendet aus. Einer, der noch nie gemischt wurde (pos 0: in derselben
	   Befehlsfolge vor diesem gestartet), wird gleich frei - sonst belegten k Toene einer Gruppe in einem Block k Stimmen und
	   verdraengten fremde; er war noch nicht zu hoeren, es knackt also nichts */
	if (group)
		for (i = 0; i < AUDIO_MAX_VOICES; i++)
			if (a_voices[i].snd && a_voices[i].group == group) {
				if (a_voices[i].pos == 0)
					a_voices[i].snd = NULL;
				else
					a_voices[i].stopping = 1;
			}
	for (i = 0; i < AUDIO_MAX_VOICES; i++) {
		voice *v = &a_voices[i];

		if (!v->snd) {
			best = v;
			break;
		}
		if (v->prio > prio)
			continue;
		if (!best || v->prio < best->prio || (v->prio == best->prio && (s32)(v->serial - best->serial) < 0))
			best = v;
	}
	if (!best)
		return;
	best->snd = s;
	best->pos = 0;
	best->gl = gl;
	best->gr = gr;
	best->serial = a_serial++;
	best->group = group;
	best->stopping = 0;
	best->prio = prio;
	best->music = music;
}

static void run_commands(void)
{
	u32 head = a_cmd_head;

	mem_barrier();   /* Eintraege erst nach dem Index lesen */
	while (a_cmd_tail != head) {
		const command *c = &a_cmds[a_cmd_tail % CMD_RING];

		if (c->type == CMD_PLAY && c->snd) {
			start_voice(c->snd, c->gl, c->gr, c->arg, c->prio & 1u, (c->prio >> 1) & 1u);
		} else if (c->type == CMD_LOOP && c->arg < AUDIO_MAX_LOOPS) {
			a_loops[c->arg].want = c->snd;
			a_loops[c->arg].target = c->snd ? clampf(c->gl, 0.0f, 1.0f) : 0.0f;
		} else if (c->type == CMD_STREAM) {
			a_sv.want = (int)c->arg - 1;
			a_sv.target = a_sv.want >= 0 ? clampf(c->gl, 0.0f, 1.0f) : 0.0f;
		} else if (c->type == CMD_STOP_GROUP && c->arg) {   /* wie der Gruppen-Wechsel in start_voice, ohne neuen Ton */
			int i;

			for (i = 0; i < AUDIO_MAX_VOICES; i++)
				if (a_voices[i].snd && a_voices[i].group == c->arg) {
					if (a_voices[i].pos == 0)
						a_voices[i].snd = NULL;
					else
						a_voices[i].stopping = 1;
				}
		} else if (c->type == CMD_STOP_ALL) {
			memset(a_voices, 0, sizeof(a_voices));
			memset(a_loops, 0, sizeof(a_loops));
			a_sv.want = -1;      /* Stream sofort aus (naechster Block merkt die Stelle und schickt "aus") */
			a_sv.target = 0.0f;
			a_sv.gain = 0.0f;
		}
		mem_barrier();   /* Eintrag fertig gelesen, bevor der Platz frei wird */
		a_cmd_tail = a_cmd_tail + 1;
	}
}

static float soft_clip(float x)
{
	float a = x < 0.0f ? -x : x, d;

	if (a <= SOFT_KNEE)
		return x;
	d = (a - SOFT_KNEE) * (1.0f / (1.0f - SOFT_KNEE));
	a = SOFT_KNEE + (1.0f - SOFT_KNEE) * d / (1.0f + d);
	return x < 0.0f ? -a : a;
}

/* Eine Dauerschleife in den Block mischen. Die Lautstaerke gleitet ueber den
   Block von gain zum neuen Wert; laeuft der falsche Sound, erst auf 0 und
   dann den gewuenschten von vorn. */
static void mix_loop(loop_voice *l, float *mix)
{
	const float scale = 1.0f / 32768.0f;
	const sound *s;
	float g0 = l->gain, g1, dg;
	u32 k;

	if (l->snd != l->want) {
		if (!l->snd || g0 <= 0.0f) {
			/* still: jetzt umschalten und einblenden */
			l->snd = l->want;
			l->pos = 0;
			l->gain = g0 = 0.0f;
			if (!l->snd)
				return;
			g1 = l->target < LOOP_RAMP ? l->target : LOOP_RAMP;
		} else {
			g1 = g0 > LOOP_RAMP ? g0 - LOOP_RAMP : 0.0f;   /* alter Sound blendet aus */
		}
	} else {
		float d = l->target - g0;

		if (!l->snd)
			return;
		/* angehalten (audio_loop mit id und Lautstaerke 0, z. B. XMB, Sieg-Jingle) - die Stelle bleibt, kein Mischen */
		if (g0 <= 0.0f && l->target <= 0.0f)
			return;
		g1 = g0 + (d > LOOP_RAMP ? LOOP_RAMP : d < -LOOP_RAMP ? -LOOP_RAMP : d);
	}
	s = l->snd;
	if (s->frames == 0) {
		l->snd = NULL;
		l->gain = 0.0f;
		return;
	}
	dg = (g1 - g0) * (1.0f / AUDIO_BLOCK_SAMPLES);
	for (k = 0; k < AUDIO_BLOCK_SAMPLES; k++, g0 += dg) {
		float gg = g0 * scale;

		if (s->channels == 1) {
			float x = s->pcm[l->pos] * gg;
			mix[2 * k] += x;
			mix[2 * k + 1] += x;
		} else {
			mix[2 * k] += s->pcm[2 * l->pos] * gg;
			mix[2 * k + 1] += s->pcm[2 * l->pos + 1] * gg;
		}
		if (++l->pos >= s->frames)
			l->pos = 0;
	}
	l->gain = g1;
}

/* neuen Auftrag an den Lese-Thread (nur Mixer) */
static void stream_request(stream_voice *v, int sid, u32 pos)
{
	v->p0 = pos;
	v->rd = 0;
	s_rd = 0;
	s_req_sid = sid;
	s_req_pos = pos;
	mem_barrier();   /* Inhalt vor der Generation */
	v->gen = s_req_gen + 1;
	s_req_gen = v->gen;
}

/* Musik-Stream in den Block mischen - gleiche Lautstaerke-Regeln wie mix_loop (Kanal Musik) */
static void mix_stream(stream_voice *v, float *mix)
{
	const float scale = 1.0f / 32768.0f;
	float g0 = v->gain, g1, dg;
	u32 k, n, avail;

	if (v->cur != v->want) {
		if (v->cur < 0 || g0 <= 0.0f) {
			/* still: umschalten, Auftrag schicken; eingeblendet wird, sobald Daten da sind. jedes neue Stueck
			   beginnt bei 0:00 (keine gemerkten Stellen) */
			v->cur = v->want;
			v->gain = 0.0f;
			stream_request(v, v->cur, 0);
			return;
		}
		g1 = g0 > LOOP_RAMP ? g0 - LOOP_RAMP : 0.0f;   /* altes Stueck blendet aus */
	} else {
		float d = v->target - g0;

		if (v->cur < 0)
			return;
		if (g0 <= 0.0f && v->target <= 0.0f)
			return;   /* angehalten (XMB, Sieg-Jingle): die Stelle bleibt, nichts verbraucht */
		g1 = g0 + (d > LOOP_RAMP ? LOOP_RAMP : d < -LOOP_RAMP ? -LOOP_RAMP : d);
	}
	if (s_ready_gen != v->gen)
		return;   /* Lese-Thread hat den Auftrag noch nicht: warten (nur am Anfang, g0 = 0) */
	mem_barrier();
	avail = s_wr - v->rd;
	if (avail > STREAM_RING)
		avail = 0;
	if (avail == 0 && g0 <= 0.0f)
		return;   /* noch keine Daten: nicht einblenden */
	n = avail < AUDIO_BLOCK_SAMPLES ? avail : AUDIO_BLOCK_SAMPLES;
	if (n < AUDIO_BLOCK_SAMPLES)
		s_underruns = s_underruns + 1;
	dg = (g1 - g0) * (1.0f / AUDIO_BLOCK_SAMPLES);
	mem_barrier();   /* Ring-Inhalt erst nach s_wr lesen */
	for (k = 0; k < n; k++, g0 += dg) {
		float x = a_ring[(v->rd + k) & (STREAM_RING - 1)] * (g0 * scale);

		mix[2 * k] += x;
		mix[2 * k + 1] += x;
	}
	mem_barrier();   /* fertig gelesen, bevor der Platz frei wird */
	v->rd += n;
	s_rd = v->rd;
	v->gain = g1;
}

/* Einen Block (256 Frames, Stereo, Float) nach out mischen */
static void mix_block(float *out)
{
	static float mix[BLOCK_FLOATS], mus[BLOCK_FLOATS];   /* statisch: schont den 64-KB-Stack; mus = Musik */
	float m = a_mix_master, target = a_master;
	float dm = (target - m) * (1.0f / AUDIO_BLOCK_SAMPLES);
	float mm = a_mix_music, target_m = a_music;
	float dmm = (target_m - mm) * (1.0f / AUDIO_BLOCK_SAMPLES);
	u32 i, k;

	memset(mix, 0, sizeof(mix));
	memset(mus, 0, sizeof(mus));
	for (i = 0; i < AUDIO_MAX_VOICES; i++) {
		voice *v = &a_voices[i];
		const sound *s = v->snd;
		float *const dst = v->music ? mus : mix;
		u32 n;

		if (!s)
			continue;
		n = s->frames - v->pos;
		if (n > AUDIO_BLOCK_SAMPLES)
			n = AUDIO_BLOCK_SAMPLES;
		if (v->stopping) {
			/* ueber diesen Block linear auf 0, dann frei (kein Knacken) */
			const float step = 1.0f / AUDIO_BLOCK_SAMPLES;
			for (k = 0; k < n; k++) {
				float f = 1.0f - k * step;
				if (s->channels == 1) {
					float x = s->pcm[v->pos + k];
					dst[2 * k] += x * v->gl * f;
					dst[2 * k + 1] += x * v->gr * f;
				} else {
					dst[2 * k] += s->pcm[2 * (v->pos + k)] * v->gl * f;
					dst[2 * k + 1] += s->pcm[2 * (v->pos + k) + 1] * v->gr * f;
				}
			}
			v->snd = NULL;
			continue;
		}
		if (s->channels == 1) {
			const s16 *p = s->pcm + v->pos;
			for (k = 0; k < n; k++) {
				float x = p[k];
				dst[2 * k] += x * v->gl;
				dst[2 * k + 1] += x * v->gr;
			}
		} else {
			const s16 *p = s->pcm + 2 * v->pos;
			for (k = 0; k < n; k++) {
				dst[2 * k] += p[2 * k] * v->gl;
				dst[2 * k + 1] += p[2 * k + 1] * v->gr;
			}
		}
		v->pos += n;
		if (v->pos >= s->frames)
			v->snd = NULL;
	}
	for (i = 0; i < AUDIO_MAX_LOOPS; i++)
		mix_loop(&a_loops[i], i == AUDIO_LOOP_MUSIC ? mus : mix);
	mix_stream(&a_sv, mus);
	/* Master ueber den Block rampen: sprunghafte Aenderungen knacken sonst. Musik mit eigenem Regler */
	for (k = 0; k < AUDIO_BLOCK_SAMPLES; k++, m += dm, mm += dmm) {
		out[2 * k] = soft_clip(mix[2 * k] * m + mus[2 * k] * mm);
		out[2 * k + 1] = soft_clip(mix[2 * k + 1] * m + mus[2 * k + 1] * mm);
	}
	a_mix_master = target;
	a_mix_music = target_m;
}

/* Haelt die Bloecke r+1 .. r+LEAD_BLOCKS gefuellt (r = Block, den die
   Hardware gerade liest). Pro Ereignis ist das normalerweise genau ein Block.
   Schon gespielte Bloecke werden genullt: faellt der Thread doch einmal
   zurueck, spielt die Hardware Stille statt alter Daten (Brummen/Echo). */
static void mixer_thread(void *arg)
{
	const u32 nb = (u32)a_cfg.numBlocks;
	volatile u64 *read_index = (volatile u64 *)(u64)a_cfg.readIndex;
	float *base = (float *)(u64)a_cfg.audioDataStart;
	u32 last = (u32)(*read_index % nb);
	u32 next = (last + 1) % nb;

	(void)arg;
	a_mix_master = a_master;
	a_mix_music = a_music;
	while (!a_quit) {
		sys_event_t ev;
		s32 ret = sysEventQueueReceive(a_queue, &ev, EVENT_TIMEOUT_US);
		u32 r, ahead;

		if (ret != 0 && (u32)ret != LV2_ETIMEDOUT)
			usleep(1000);   /* Queue kaputt: nicht im Kreis drehen */
		run_commands();

		r = (u32)(*read_index % nb);
		for (; last != r; last = (last + 1) % nb)
			memset(base + last * BLOCK_FLOATS, 0, BLOCK_FLOATS * sizeof(float));

		/* Die Hardware hat uns ueberholt (oder eine ganze Runde verpasst):
		   neu direkt hinter dem Lesezeiger aufsetzen. */
		ahead = (next + nb - r) % nb;
		if (ahead == 0 || ahead > LEAD_BLOCKS + 1)
			next = (r + 1) % nb;
		while ((next + nb - r) % nb <= LEAD_BLOCKS) {
			mix_block(base + next * BLOCK_FLOATS);
#ifdef TEE_LIVE
			/* TEE Live (13.11.): derselbe Block fuer Browser-Ton und AVI - er klingt nach (next - r) Bloecken zu je 5333 us
			   (256 Samples bei 48 kHz); ohne Zuschauer und Aufnahme kehrt der Baustein sofort zurueck */
			tee_live_audio(base + next * BLOCK_FLOATS, AUDIO_BLOCK_SAMPLES,
				       tee_live_now_us() + (uint64_t)((next + nb - r) % nb) * 5333u);
#endif
			next = (next + 1) % nb;
		}
	}
	sysThreadExit(0);
}

/* ------------------------------------------------------------ Init/Ende */

static void release(void)
{
	if (a_have & HAVE_STREAMER) {   /* Lese-Thread zuerst (schaut alle 10 ms nach dem Flag) */
		u64 rv;
		s_quit = 1;
		sysThreadJoin(s_thread, &rv);
	}
	if (a_have & HAVE_THREAD) {
		u64 rv;
		a_quit = 1;
		sysThreadJoin(a_thread, &rv);
	}
	if (a_have & HAVE_START)
		audioPortStop(a_port);
	if (a_have & HAVE_NOTIFY)
		audioRemoveNotifyEventQueue(a_key);
	if (a_have & HAVE_PORT)
		audioPortClose(a_port);
	if (a_have & HAVE_QUEUE)
		sysEventQueueDestroy(a_queue, 0);
	if (a_have & HAVE_LIB)
		audioQuit();
	if (a_have & HAVE_MODULE)
		sysModuleUnload(SYSMODULE_AUDIO);
	a_have = 0;
}

static int fail(const char *what, s32 ret)
{
	printf("AUDIO: %s fehlgeschlagen (0x%08x), Spiel laeuft ohne Ton\n", what, (unsigned)ret);
	release();
	return -1;
}

int audio_init(void)
{
	audioPortParam param;
	s32 ret;

	if (a_ready)
		return 0;

	/* libaudio ist ein PRX. Meist ist es schon geladen; sonst selbst laden
	   (Fehler hier nicht fatal, audioInit() entscheidet). */
	if (sysModuleIsLoaded(SYSMODULE_AUDIO) != SYSMODULE_LOADED) {
		if (sysModuleLoad(SYSMODULE_AUDIO) == 0)
			a_have |= HAVE_MODULE;
		else
			printf("AUDIO: Audiomodul nicht ladbar, versuche es trotzdem\n");
	}
	if ((ret = audioInit()) != 0)
		return fail("audioInit", ret);
	a_have |= HAVE_LIB;

	memset(&param, 0, sizeof(param));
	param.numChannels = AUDIO_PORT_2CH;
	param.numBlocks = AUDIO_BLOCK_8;
	param.attrib = AUDIO_PORT_INITLEVEL;
	param.level = 1.0f;
	if ((ret = audioPortOpen(&param, &a_port)) != 0)
		return fail("audioPortOpen", ret);
	a_have |= HAVE_PORT;

	if ((ret = audioGetPortConfig(a_port, &a_cfg)) != 0)
		return fail("audioGetPortConfig", ret);
	if (a_cfg.channelCount != OUT_CH || a_cfg.numBlocks < LEAD_BLOCKS + 2 ||
	    !a_cfg.readIndex || !a_cfg.audioDataStart)
		return fail("Portkonfiguration", 0);

	/* Vor dem Start nullen: sonst spielt die Hardware (und RPCS3) als erstes
	   den alten Inhalt des Puffers ab. */
	memset((void *)(u64)a_cfg.audioDataStart, 0,
	       (size_t)a_cfg.numBlocks * BLOCK_FLOATS * sizeof(float));

	if ((ret = audioCreateNotifyEventQueue(&a_queue, &a_key)) != 0)
		return fail("audioCreateNotifyEventQueue", ret);
	a_have |= HAVE_QUEUE;
	if ((ret = audioSetNotifyEventQueue(a_key)) != 0)
		return fail("audioSetNotifyEventQueue", ret);
	a_have |= HAVE_NOTIFY;
	sysEventQueueDrain(a_queue);

	a_cmd_head = a_cmd_tail = 0;
	memset(a_voices, 0, sizeof(a_voices));
	a_quit = 0;

	if ((ret = audioPortStart(a_port)) != 0)
		return fail("audioPortStart", ret);
	a_have |= HAVE_START;

	if ((ret = sysThreadCreate(&a_thread, mixer_thread, NULL, MIXER_PRIO, MIXER_STACK,
				   THREAD_JOINABLE, "blobs_audio")) != 0)
		return fail("sysThreadCreate", ret);
	a_have |= HAVE_THREAD;

	a_ready = 1;
	printf("AUDIO: bereit (%u Bloecke, Vorlauf %d = %.1f ms)\n", (unsigned)a_cfg.numBlocks,
	       LEAD_BLOCKS, LEAD_BLOCKS * AUDIO_BLOCK_SAMPLES * 1000.0f / OUT_RATE);
	return 0;
}

void audio_shutdown(void)
{
	int i;

	a_ready = 0;
	release();   /* beendet zuerst den Thread: danach nutzt niemand mehr die Sounds */
	for (i = 0; i < a_sound_count; i++)
		free(a_sounds[i].pcm);
	memset(a_sounds, 0, sizeof(a_sounds));
	a_sound_count = 0;
}

/* ------------------------------------------------------------ Befehle */

/* Rueckgabe 1 = eingereiht, 0 = Ring voll (verworfen) */
static int push_cmd(u8 type, u8 arg, const sound *snd, float gl, float gr, u8 prio)
{
	u32 head = a_cmd_head;
	command *c;

	if (head - a_cmd_tail >= CMD_RING)
		return 0;     /* Mixer haengt: Sound verwerfen statt zu warten */
	mem_barrier();    /* Platz erst beschreiben, nachdem tail gelesen ist */
	c = &a_cmds[head % CMD_RING];
	c->type = type;
	c->arg = arg;
	c->prio = prio;
	c->snd = snd;
	c->gl = gl;
	c->gr = gr;
	mem_barrier();    /* Eintrag vollstaendig, bevor der Mixer ihn sieht */
	a_cmd_head = head + 1;
	return 1;
}

static void play_cmd(int id, float volume, float pan, int group, u8 prio)
{
	if (!a_ready || id < 0 || id >= a_sound_count || group < 0 || group > 255)
		return;
	volume = clampf(volume, 0.0f, 1.0f) * (1.0f / 32768.0f);
	if (volume <= 0.0f)
		return;
	/* Balance: Mitte = beide Seiten voll, zur Seite hin wird die andere leiser */
	pan = clampf(pan, -1.0f, 1.0f);
	push_cmd(CMD_PLAY, (u8)group, &a_sounds[id], volume * (pan > 0.0f ? 1.0f - pan : 1.0f),
		 volume * (pan < 0.0f ? 1.0f + pan : 1.0f), prio);
}

void audio_play_group(int id, float volume, float pan, int group)
{
	play_cmd(id, volume, pan, group, 0);
}

/* alle Toene der Gruppe group (> 0) blenden weich aus (~5 ms) - ein Ton mit Lautstaerke 0 wird gar nicht erst gestartet
   (play_cmd), taugt also nicht zum Abschneiden */
void audio_stop_group(int group)
{
	if (a_ready && group > 0 && group <= 255)
		push_cmd(CMD_STOP_GROUP, (u8)group, NULL, 0.0f, 0.0f, 0);
}

void audio_play(int id, float volume, float pan)
{
	play_cmd(id, volume, pan, 0, 0);
}

void audio_play_prio(int id, float volume, float pan)
{
	play_cmd(id, volume, pan, 0, 1);
}

void audio_play_music(int id, float volume)
{
	play_cmd(id, volume, 0.0f, 0, 3);   /* Vorrang + Musik-Puffer */
}

void audio_play_group_prio(int id, float volume, float pan, int group)
{
	play_cmd(id, volume, pan, group, 1);
}

void audio_loop(int slot, int id, float volume)
{
	const sound *snd;
	float v;

	if (!a_ready || slot < 0 || slot >= AUDIO_MAX_LOOPS)
		return;
	if (id >= a_sound_count)
		id = -1;
	v = clampf(volume, 0.0f, 1.0f);
	if (id < 0) {
		v = 0.0f;
	} else if (v <= 0.0f) {
		v = 0.0f;   /* angehalten - der Sound bleibt gewaehlt, die Stelle bleibt (Mixer mischt nicht) */
	}
	/* nur Aenderungen schicken: main.c ruft das jedes Bild auf */
	if (id == a_loop_id[slot] && v - a_loop_vol[slot] < 0.01f && a_loop_vol[slot] - v < 0.01f)
		return;
	snd = id >= 0 ? &a_sounds[id] : NULL;
	/* Ring voll: gilt als nicht gesendet, der naechste Aufruf versucht es erneut */
	if (push_cmd(CMD_LOOP, (u8)slot, snd, v, 0.0f, 0)) {
		a_loop_id[slot] = id;
		a_loop_vol[slot] = v;
	}
}

void audio_set_master(float volume)
{
	a_master = clampf(volume, 0.0f, 1.0f);
}

void audio_set_music_master(float volume)
{
	a_music = clampf(volume, 0.0f, 1.0f);
}

float audio_sound_seconds(int id)
{
	if (id < 0 || id >= a_sound_count || !a_sounds[id].frames)
		return 0.0f;
	return (float)a_sounds[id].frames / (float)OUT_RATE;
}

void audio_stop_all(void)
{
	int i;

	if (a_ready && push_cmd(CMD_STOP_ALL, 0, NULL, 0.0f, 0.0f, 0)) {
		for (i = 0; i < AUDIO_MAX_LOOPS; i++) {
			a_loop_id[i] = -1;
			a_loop_vol[i] = 0.0f;
		}
		a_sv_sid = -1;
		a_sv_vol = 0.0f;
	}
}

/* ------------------------------------------------- Musik-Streams (Lese-Thread + API) */

/* Liest ganz (read darf weniger liefern); 0 = ok */
static int stream_read(s32 fd, u8 *dst, u64 len)
{
	u64 done = 0, got;

	while (done < len) {
		if (sysLv2FsRead(fd, dst + done, len - done, &got) != 0 || got == 0)
			return -1;
		done += got;
	}
	return 0;
}

static void streamer_thread(void *arg)
{
	static u8 raw[STREAM_CHUNK * 2];
	static s16 dec[STREAM_IMA_BLOCKS * IMA_SPB];   /* dekodierte Bloecke (32 KB) */
	u32 gen = 0, wr = 0, fpos = 0;
	s32 fd = -1;
	int sid = -1, seek = 1, errs = 0;

	(void)arg;
	while (!s_quit) {
		u32 g = s_req_gen;

		if (g != gen) {
			int nsid;

			mem_barrier();   /* Auftrag erst nach der Generation lesen */
			nsid = (int)s_req_sid;
			if (nsid != sid || fd < 0) {
				if (fd >= 0)
					sysLv2FsClose(fd);
				fd = -1;
				sid = nsid;
				if (sid >= 0 && sid < (int)a_stream_count &&
				    sysLv2FsOpen(a_streams[sid].path, SYS_O_RDONLY, &fd, 0, NULL, 0) != 0) {
					printf("AUDIO: Musik-Stream %s nicht lesbar\n", a_streams[sid].path);
					fd = -1;
				}
			}
			fpos = sid >= 0 && fd >= 0 && a_streams[sid].frames ? s_req_pos % a_streams[sid].frames : 0;
			seek = 1;
			wr = 0;
			gen = g;
			s_wr = 0;
			mem_barrier();   /* leerer Ring vor der Bereit-Meldung */
			s_ready_gen = g;
		}
		if (fd >= 0) {
			const stream_info *si = &a_streams[sid];
			u32 used = wr - s_rd, n, k;

			if (used <= STREAM_RING && STREAM_RING - used >= STREAM_CHUNK) {
				u64 at;

				if (si->ima) {   /* ganze Bloecke lesen, hier dekodieren, vorne bis fpos ueberspringen */
					u32 b0, nblk, skip;

					n = ima_adpcm_plan(fpos, si->frames, IMA_SPB, STREAM_IMA_BLOCKS, &b0, &nblk, &skip);
					if ((seek && sysLv2FsLSeek64(fd, (u64)si->data_off + (u64)IMA_BLOCK_ALIGN * b0, 0, &at) != 0) ||
					    stream_read(fd, raw, (u64)IMA_BLOCK_ALIGN * nblk) != 0) {
						if (errs++ < 3)
							printf("AUDIO: Musik-Stream %s: Lesefehler bei Sample %u\n", si->path, (unsigned)fpos);
						seek = 1;
						usleep(STREAM_POLL_US * 10);
						continue;
					}
					seek = skip + n != nblk * IMA_SPB;   /* Ende nicht an der Blockgrenze (nur am Stueck-Ende): neu suchen */
					for (k = 0; k < nblk; k++)
						ima_adpcm_decode_block(raw + IMA_BLOCK_ALIGN * k, IMA_BLOCK_ALIGN, dec + IMA_SPB * k);
					for (k = 0; k < n; k++)
						a_ring[(wr + k) & (STREAM_RING - 1)] = dec[skip + k];
				} else {
					n = si->frames - fpos;
					if (n > STREAM_CHUNK)
						n = STREAM_CHUNK;
					if ((seek && sysLv2FsLSeek64(fd, (u64)si->data_off + 2ull * fpos, 0, &at) != 0) ||
					    stream_read(fd, raw, 2ull * n) != 0) {
						if (errs++ < 3)
							printf("AUDIO: Musik-Stream %s: Lesefehler bei Sample %u\n", si->path, (unsigned)fpos);
						seek = 1;
						usleep(STREAM_POLL_US * 10);
						continue;
					}
					seek = 0;
					for (k = 0; k < n; k++)   /* WAV little endian -> s16 */
						a_ring[(wr + k) & (STREAM_RING - 1)] = (s16)(raw[2 * k] | (raw[2 * k + 1] << 8));
				}
				mem_barrier();   /* Daten vor dem Zeiger */
				wr += n;
				if (s_req_gen == gen)
					s_wr = wr;
				fpos += n;
				if (fpos >= si->frames) {   /* nahtlose Schleife: wieder ab Sample 0 */
					fpos = 0;
					seek = 1;
				}
				continue;   /* gleich weiter fuellen */
			}
		}
		usleep(STREAM_POLL_US);
	}
	if (fd >= 0)
		sysLv2FsClose(fd);
	sysThreadExit(0);
}

int audio_stream_add(const char *path)
{
	u8 head[512];
	stream_info *si;
	sysFSStat st;
	s32 fd, ret;
	u64 got = 0;
	u32 p = 12, n = a_stream_count, rate = 0, ch = 0, bits = 0, fmt = 0, align = 0, spb = 0, fact = 0, dbytes = 0;

	if (!a_ready || !path || n >= AUDIO_MAX_STREAMS || strlen(path) >= sizeof(a_streams[0].path))
		return -1;
	if (sysLv2FsOpen(path, SYS_O_RDONLY, &fd, 0, NULL, 0) != 0)
		return -1;
	if (sysLv2FsFStat(fd, &st) != 0 || sysLv2FsRead(fd, head, sizeof(head), &got) != 0 || got < 44 ||
	    memcmp(head, "RIFF", 4) != 0 || memcmp(head + 8, "WAVE", 4) != 0) {
		sysLv2FsClose(fd);
		printf("AUDIO: %s: kein WAV\n", path);
		return -1;
	}
	sysLv2FsClose(fd);
	si = &a_streams[n];
	memset(si, 0, sizeof(*si));
	/* Bloecke im Kopf durchgehen (little endian) bis "data" */
	while (p + 8 <= got) {
		u32 sz = head[p + 4] | (head[p + 5] << 8) | (head[p + 6] << 16) | ((u32)head[p + 7] << 24);

		if (memcmp(head + p, "fmt ", 4) == 0 && p + 24 <= got) {
			fmt = head[p + 8] | (head[p + 9] << 8);
			ch = head[p + 10] | (head[p + 11] << 8);
			rate = head[p + 12] | (head[p + 13] << 8) | (head[p + 14] << 16) | ((u32)head[p + 15] << 24);
			bits = head[p + 22] | (head[p + 23] << 8);
			align = head[p + 20] | (head[p + 21] << 8);
			if (sz >= 20 && p + 28 <= got)   /* IMA ADPCM - Samples je Block */
				spb = head[p + 26] | (head[p + 27] << 8);
		} else if (memcmp(head + p, "fact", 4) == 0 && p + 12 <= got) {   /* gespielte Samples (IMA ADPCM) */
			fact = head[p + 8] | (head[p + 9] << 8) | (head[p + 10] << 16) | ((u32)head[p + 11] << 24);
		} else if (memcmp(head + p, "data", 4) == 0) {
			u64 avail = st.st_size > p + 8 ? st.st_size - (p + 8) : 0;

			si->data_off = p + 8;
			dbytes = (u32)(sz < avail ? sz : avail);
			si->frames = dbytes / 2;
			break;
		}
		p += 8 + sz + (sz & 1);
	}
	if (fmt == 0x11 && ch == 1 && rate == OUT_RATE && bits == 4 && align == IMA_BLOCK_ALIGN && spb == IMA_SPB && fact &&
	    fact <= dbytes / IMA_BLOCK_ALIGN * IMA_SPB) {   /* IMA ADPCM, Laenge aus "fact", ganze Bloecke vorhanden */
		si->ima = 1;
		si->frames = fact;
	} else if (fmt != 1 || ch != 1 || rate != OUT_RATE || bits != 16) {
		si->frames = 0;
	}
	if (si->frames < STREAM_CHUNK) {
		printf("AUDIO: %s: Stream braucht WAV mono/48 kHz, PCM 16 bit oder IMA ADPCM 1024/2041 (fmt %u, %u Kanaele, %u Hz, %u bit, %u Samples)\n", path,
		       (unsigned)fmt, (unsigned)ch, (unsigned)rate, (unsigned)bits, (unsigned)si->frames);
		return -1;
	}
	strcpy(si->path, path);
	if (!(a_have & HAVE_STREAMER)) {
		s_quit = 0;
		if ((ret = sysThreadCreate(&s_thread, streamer_thread, NULL, STREAMER_PRIO, STREAMER_STACK, THREAD_JOINABLE,
					   "blobs_stream")) != 0) {
			printf("AUDIO: Lese-Thread fuer Musik nicht startbar (0x%08x)\n", (unsigned)ret);
			return -1;
		}
		a_have |= HAVE_STREAMER;
	}
	mem_barrier();   /* Eintrag fertig, bevor er zaehlt */
	a_stream_count = n + 1;
	return (int)n;
}

void audio_music_stream(int sid, float volume)
{
	float v;

	if (!a_ready)
		return;
	if (sid >= (int)a_stream_count || sid >= 255)
		sid = -1;
	v = sid >= 0 ? clampf(volume, 0.0f, 1.0f) : 0.0f;
	if (sid == a_sv_sid && v - a_sv_vol < 0.01f && a_sv_vol - v < 0.01f)
		return;
	if (push_cmd(CMD_STREAM, (u8)(sid + 1), NULL, v, 0.0f, 0)) {
		a_sv_sid = sid;
		a_sv_vol = v;
	}
}

float audio_stream_seconds(int sid)
{
	if (sid < 0 || sid >= (int)a_stream_count)
		return 0.0f;
	return (float)a_streams[sid].frames / (float)OUT_RATE;
}

unsigned audio_stream_underruns(void)
{
	return s_underruns;
}


/* --------------------------------------------------------------- WAV */

typedef struct {
	u32 rate, channels, frames;
	const u8 *data;   /* PCM 16 bit little endian */
} wav_info;

static u32 le16(const u8 *p)
{
	return p[0] | (u32)p[1] << 8;
}

static u32 le32(const u8 *p)
{
	return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

/* RIFF-Chunks durchgehen: "fmt " und "data" suchen, alles andere (LIST,
   fact, cue, ...) ueberspringen. Rueckgabe NULL = ok, sonst Fehlertext. */
static const char *parse_wav(const u8 *p, u32 size, wav_info *w)
{
	u32 pos = 12, data_len = 0;
	int have_fmt = 0;

	memset(w, 0, sizeof(*w));
	if (size < 12 || memcmp(p, "RIFF", 4) != 0 || memcmp(p + 8, "WAVE", 4) != 0)
		return "keine RIFF/WAVE-Datei";

	while (pos <= size && size - pos >= 8) {
		const u8 *ck = p + pos;
		u32 len = le32(ck + 4), avail = size - pos - 8;

		if (memcmp(ck, "fmt ", 4) == 0) {
			u32 fmt, bits;

			if (len < 16 || len > avail)
				return "fmt-Chunk defekt";
			fmt = le16(ck + 8);
			/* WAVE_FORMAT_EXTENSIBLE: der SubFormat-GUID beginnt mit dem Formatcode */
			if (fmt == 0xFFFE && len >= 26)
				fmt = le16(ck + 8 + 24);
			w->channels = le16(ck + 10);
			w->rate = le32(ck + 12);
			bits = le16(ck + 22);
			if (fmt != 1 || bits != 16)
				return "nur PCM 16 bit wird unterstuetzt";
			if (w->channels != 1 && w->channels != 2)
				return "nur mono oder stereo";
			if (w->rate < 1000 || w->rate > 192000)
				return "unplausible Abtastrate";
			have_fmt = 1;
		} else if (memcmp(ck, "data", 4) == 0) {
			/* abgeschnittene Datei: die vorhandenen Samples nutzen */
			w->data = ck + 8;
			data_len = len < avail ? len : avail;
		}
		if (len > avail)
			break;
		pos += 8 + len + (len & 1);   /* Chunks sind auf gerade Laengen aufgefuellt */
	}
	if (!have_fmt)
		return "fmt-Chunk fehlt";
	if (!w->data)
		return "data-Chunk fehlt";
	w->frames = data_len / (w->channels * 2);
	if (w->frames == 0)
		return "keine Samples";
	return NULL;
}

/* Nach s16 (Big Endian, 48 kHz) umwandeln; andere Raten linear interpoliert */
static s16 *convert_wav(const wav_info *w, u32 *out_frames)
{
	const u32 ch = w->channels, n = w->frames;
	u64 out_n = ((u64)n * OUT_RATE + w->rate / 2) / w->rate;
	s16 *out;
	u32 i, c;

	if (out_n == 0)
		out_n = 1;
	if (out_n > (u64)OUT_RATE * MAX_SOUND_SECONDS)
		return NULL;
	out = malloc((size_t)out_n * ch * sizeof(s16));
	if (!out)
		return NULL;

	if (w->rate == OUT_RATE) {
		for (i = 0; i < n * ch; i++)
			out[i] = (s16)le16(w->data + 2 * i);
	} else {
		/* Quellposition in 32.32-Festkomma */
		u64 step = ((u64)w->rate << 32) / OUT_RATE, pos = 0;

		for (i = 0; i < out_n; i++, pos += step) {
			u32 k = (u32)(pos >> 32), k1;
			float f = (float)(pos & 0xffffffffu) * (1.0f / 4294967296.0f);

			if (k >= n)
				k = n - 1;
			k1 = k + 1 < n ? k + 1 : k;
			for (c = 0; c < ch; c++) {
				float a = (s16)le16(w->data + 2 * (k * ch + c));
				float b = (s16)le16(w->data + 2 * (k1 * ch + c));
				float v = a + (b - a) * f;   /* liegt zwischen a und b: kein Ueberlauf */
				out[i * ch + c] = (s16)(v < 0.0f ? v - 0.5f : v + 0.5f);
			}
		}
	}
	*out_frames = (u32)out_n;
	return out;
}

int audio_load_wav(const char *path)
{
	void *file = NULL;
	u32 size = 0, frames = 0;
	wav_info w;
	const char *err;
	sound *s;

	if (!path)
		return -1;
	if (a_sound_count >= AUDIO_MAX_SOUNDS) {
		printf("AUDIO: %s: zu viele Sounds (max. %d)\n", path, AUDIO_MAX_SOUNDS);
		return -1;
	}
	if (fs_read_file(path, &file, &size) != 0 || !file) {
		printf("AUDIO: %s nicht lesbar\n", path);
		return -1;
	}
	err = parse_wav(file, size, &w);
	if (err) {
		printf("AUDIO: %s: %s\n", path, err);
		free(file);
		return -1;
	}

	/* Der Mixer greift nur ueber Befehle auf Sounds zu, die nach dem Laden
	   gesendet werden: das Eintragen hier braucht keine Sperre. */
	s = &a_sounds[a_sound_count];
	s->pcm = convert_wav(&w, &frames);
	free(file);
	if (!s->pcm) {
		printf("AUDIO: %s: zu lang oder kein Speicher\n", path);
		return -1;
	}
	s->frames = frames;
	s->channels = w.channels;
	printf("AUDIO: %s: %u Hz %s, %.2f s\n", path, (unsigned)w.rate,
	       w.channels == 1 ? "mono" : "stereo", frames / (float)OUT_RATE);
	return a_sound_count++;
}
