/* Soundeffekte: eigener kleiner Mixer auf PSL1GHT libaudio (2 Kanaele, 48 kHz,
 * Float-Bloecke a 256 Samples), eigener PPU-Thread. Kein GPL-Code (kein
 * ps3soundlib). Faellt audio_init() aus, laufen alle anderen Funktionen still
 * weiter (das Spiel bleibt spielbar). */
#ifndef BLOBS_AUDIO_H
#define BLOBS_AUDIO_H

#define AUDIO_MAX_SOUNDS 192  /* Plaetze fuer geladene Sounds (je 16 Byte) */
#define AUDIO_MAX_VOICES 8
#define AUDIO_MAX_LOOPS  3    /* Dauerschleifen zusaetzlich zu den Stimmen; Kanal 0 = Musik (eigener Regler) */
#define AUDIO_LOOP_MUSIC 0

int audio_init(void);                 /* 0 = ok */
void audio_shutdown(void);            /* Thread beenden, Port schliessen; mehrfach aufrufbar */

/* WAV (PCM 16 bit, mono oder stereo, 48000 Hz; andere Raten werden beim Laden
 * einfach linear umgerechnet). Rueckgabe: Sound-ID >= 0, oder -1. */
int audio_load_wav(const char *path);

/* Spielt eine Sound-ID ab. volume 0..1, pan -1 (links) .. +1 (rechts).
 * Sind alle Stimmen belegt, wird die aelteste ersetzt. */
void audio_play(int id, float volume, float pan);

/* Wie audio_play; group > 0: laeuft noch ein Sound derselben Gruppe, wird er
 * sofort weich ausgeblendet (~5 ms). Fuer Stimmen, die sich nicht ueberlagern
 * sollen (Stufenkarten beim schnellen Blaettern). */
void audio_play_group(int id, float volume, float pan, int group);

/* alle laufenden Toene der Gruppe group (> 0) weich ausblenden (~5 ms), ohne einen neuen zu starten */
void audio_stop_group(int group);

/* Wie audio_play, aber mit Vorrang (wichtige Hinweise): sind alle Stimmen belegt, ersetzt er die aelteste normale;
 * ein normaler Ton ersetzt nie eine Vorrang-Stimme. */
void audio_play_prio(int id, float volume, float pan);

/* Gruppe und Vorrang zugleich */
void audio_play_group_prio(int id, float volume, float pan, int group);

/* Dauerschleife auf Kanal slot (0..AUDIO_MAX_LOOPS-1). id < 0 = aus (beim
 * naechsten Start von vorn). id >= 0 mit volume 0 = angehalten:
 * gleitet auf 0, die Stelle bleibt, danach wird nicht gemischt; mit volume > 0
 * geht es dort weiter. Die Lautstaerke gleitet weich (~0,4 s von 0 auf 1); ein
 * anderer Sound wird erst aus-, dann eingeblendet. Darf jedes Bild aufgerufen
 * werden (nur Aenderungen gehen an den Mixer). Die WAV-Datei muss nahtlos loopen.
 * Kanal AUDIO_LOOP_MUSIC laeuft ueber den Musik-Regler (audio_set_music_master). */
void audio_loop(int slot, int id, float volume);

/* einmaliges Musikstueck (Jingle) mit Vorrang ueber den Musik-Regler, Mitte */
void audio_play_music(int id, float volume);

/* Lange Musikstuecke von der Platte streamen (statt im RAM). Ein eigener Lese-Thread fuellt einen Ring (2,7 s), der Mixer
 * liest daraus; der Hauptthread wartet nie. Nur WAV mono, 48 kHz, PCM 16 bit oder IMA ADPCM (ima_adpcm.h). audio_stream_add
 * liest nur den Kopf; ein neues Stueck beginnt immer bei 0:00. Rueckgabe Stream-ID >= 0 oder -1. */
#define AUDIO_MAX_STREAMS 16
int audio_stream_add(const char *path);
/* Musik-Stream auf dem Musik-Regler (Ersatz fuer audio_loop(AUDIO_LOOP_MUSIC, ...)), gleiche Regeln: sid < 0 = aus (gleitet
 * aus), volume 0 = angehalten (Stelle bleibt), Wechsel = erst aus-, dann einblenden. Darf jedes Bild aufgerufen werden. */
void audio_music_stream(int sid, float volume);
float audio_stream_seconds(int sid);     /* Laenge in s (0 = unbekannt) */
unsigned audio_stream_underruns(void);   /* Bloecke, in denen der Ring zu leer war (Log) */

void audio_set_master(float volume);  /* 0..1, Effekte + Kanaele 1..2 ("Soundeffekte Aus" = 0) */
void audio_set_music_master(float volume);  /* 0..1, Musik (eigener Regler, "Soundeffekte Aus" laesst ihn) */
float audio_sound_seconds(int id);    /* Laenge einer Sound-ID in s (0 = unbekannt) - Ducken der Musik */
void audio_stop_all(void);

#endif
