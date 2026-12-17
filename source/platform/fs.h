/* Dateizugriff (PS3-Pfade wie /dev_hdd0/game/SKYF00001/USRDIR/...). */
#ifndef BLOBS_FS_H
#define BLOBS_FS_H

#include <ppu-types.h>

#define FS_MAX_NAME 64

/* Liest die ganze Datei in einen malloc-Puffer (+1 Byte, NUL-terminiert, damit
 * Textdateien direkt als String nutzbar sind). Rueckgabe 0 = ok; Aufrufer gibt
 * *data mit free() frei. */
int fs_read_file(const char *path, void **data, u32 *size);

/* Schreibt atomar: erst "<path>.tmp", dann umbenennen. Ein Stromausfall hinterlaesst
 * damit entweder die alte oder die neue Datei, nie eine halbe. Rueckgabe 0 = ok. */
int fs_write_file_atomic(const char *path, const void *data, u32 size);

/* Wie fs_write_file_atomic, aber in einem eigenen Thread mit niedriger
 * Prioritaet, damit langsame Festplattenzugriffe kein Bild verzoegern. Die
 * Daten (max. 16 KB) werden sofort kopiert; kommt ein neuer Auftrag fuer
 * denselben Pfad, bevor der alte geschrieben ist, gilt nur der neue.
 * Rueckgabe 0 = angenommen. Faellt der Thread aus, wird synchron geschrieben. */
int fs_write_file_async(const char *path, const void *data, u32 size);

/* Fuer wachsende Protokolle, im selben
 * Schreib-Thread: data wird NICHT kopiert (keine 4-KB-Grenze), muss bis zum
 * Schreiben gueltig bleiben, und der Aufrufer darf nur hinten anhaengen
 * (geschrieben werden die ersten size Bytes). Wartet nie: ist der Briefkasten
 * gerade gesperrt oder voll, Rueckgabe 1 (im naechsten Bild nochmal).
 * 0 = angenommen, -1 = Fehler (ohne Schreib-Thread wird nichts geschrieben). */
int fs_write_file_async_ref(const char *path, const void *data, u32 size);

/* Verzeichnis anlegen; ist es schon da, ist das kein Fehler. Rueckgabe 0 = ok. */
int fs_mkdir(const char *path);

/* Wartet, bis alle Auftraege geschrieben sind, und beendet den Thread
 * (vor dem Programmende aufrufen). Mehrfach aufrufbar. */
void fs_flush(void);

/* Listet Eintraege in dir, alphabetisch sortiert, ohne "." und "..".
 * want_dirs != 0: nur Unterverzeichnisse; sonst nur Dateien, deren Name auf
 * suffix endet (z. B. ".png", Gross/Klein egal). names erhaelt die Namen genau
 * so, wie sie auf dem Datentraeger stehen (bei Dateien MIT Suffix: die
 * PS3-Festplatte unterscheidet Gross/Klein, "a.PNG" ist nicht "a.png").
 * Rueckgabe: Anzahl (max max_names), -1 bei Fehler. */
int fs_list(const char *dir, int want_dirs, const char *suffix,
	    char names[][FS_MAX_NAME], int max_names);

int fs_exists(const char *path);

/* Datei loeschen. Rueckgabe 0 = ok. */
int fs_remove(const char *path);

/* Aenderungszeit (s seit 1970), -1 bei Fehler */
long long fs_mtime(const char *path);

#endif
