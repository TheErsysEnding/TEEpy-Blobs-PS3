/* Dateizugriff direkt ueber die lv2-Systemaufrufe aus <sys/file.h> (inline, keine
 * Bibliothek, kein PRX). Die cellFs-Stubs (sysFs*) stehen in libsysfs.a, die das
 * Makefile nicht linkt; newlibs stdio bringt keine Verzeichnistypen und kein fsync.
 *
 * Umbenennen: newlibs rename() landet ueber lv2-crt0 -> __librt_rename_r ebenfalls
 * bei lv2-Syscall 812 (sys_fs_rename), fsync() bei Syscall 820. Ob 812 eine
 * vorhandene Zieldatei ersetzt, ist nicht zugesichert (RPCS3 lehnt es mit EEXIST
 * ab), daher der Rueckfall "Ziel loeschen, dann umbenennen" in replace_file().
 *
 * fs_write_file_async: ein Schreib-Thread mit niedriger Prioritaet und ein
 * Briefkasten mit ASYNC_JOBS Plaetzen unter einem lv2-Mutex. Der Thread kopiert
 * einen Auftrag heraus und schreibt ausserhalb der Sperre; der Hauptthread
 * wartet nur, wenn der Briefkasten mit anderen Pfaden voll ist oder ein Auftrag
 * nicht hineinpasst (> ASYNC_MAX). fs_write_file_async_ref nutzt
 * denselben Thread, kopiert aber nichts und wartet nie (sysMutexTryLock). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/file.h>
#include <sys/mutex.h>   /* vor cond.h: die bindet ppu-lv2.h nicht selbst ein */
#include <sys/cond.h>
#include <sys/thread.h>

#include "fs.h"

#define FS_PATH_MAX   1024
#define FS_MAX_FILE   (32u * 1024 * 1024)   /* Schutz vor unsinnigen malloc-Groessen */
#define FS_TYPE_DIR   1                     /* sysFSDirent.d_type (wie DT_DIR/DT_REG) */
#define FS_TYPE_REG   2
#define FS_MODE_DIR   0040000               /* sysFSStat.st_mode */
#define FS_MODE_REG   0100000
#define FS_MODE_MASK  0170000

/* save.dat und progress.dat (Missionen) belegen je einen Platz, der dritte gehoert
   dem HASHLOG-Protokoll (fs_write_file_async_ref): so wartet der Hauptthread nie */
#define ASYNC_JOBS    3
#define ASYNC_MAX     16384                 /* Bytes je Auftrag (save.dat < 256, laufendes Spiel *.sav < 9 KB) */
#define ASYNC_PRIO    1500                  /* hinter Hauptthread (1001) und Mixer (1000) */
#define ASYNC_STACK   (64 * 1024)           /* printf in fs_write_file_atomic braucht einige KB */

static int tmp_path(const char *path, char *buf, int len)
{
	int n = snprintf(buf, len, "%s.tmp", path);
	return n > 0 && n < len ? 0 : -1;
}

static int read_all(const char *path, void **data, u32 *size)
{
	sysFSStat st;
	s32 fd;
	u8 *buf;
	u64 done = 0, got;

	if (sysLv2FsOpen(path, SYS_O_RDONLY, &fd, 0, NULL, 0) != 0)
		return -1;
	if (sysLv2FsFStat(fd, &st) != 0 || st.st_size > FS_MAX_FILE ||
	    !(buf = malloc(st.st_size + 1))) {
		sysLv2FsClose(fd);
		return -1;
	}
	/* read darf weniger liefern als verlangt */
	while (done < st.st_size) {
		if (sysLv2FsRead(fd, buf + done, st.st_size - done, &got) != 0 || got == 0)
			break;
		done += got;
	}
	sysLv2FsClose(fd);
	if (done != st.st_size) {
		printf("FS: %s nur teilweise lesbar\n", path);
		free(buf);
		return -1;
	}
	buf[done] = 0;
	*data = buf;
	*size = (u32)done;
	return 0;
}

int fs_read_file(const char *path, void **data, u32 *size)
{
	char tmp[FS_PATH_MAX];

	if (!data || !size)
		return -1;
	*data = NULL;
	*size = 0;
	if (!path)
		return -1;
	if (read_all(path, data, size) == 0)
		return 0;
	/* Rest eines unterbrochenen fs_write_file_atomic(): das Ziel wurde schon
	   geloescht, die vollstaendige .tmp aber noch nicht umbenannt. */
	if (!fs_exists(path) && tmp_path(path, tmp, sizeof(tmp)) == 0 &&
	    read_all(tmp, data, size) == 0) {
		/* Sofort zur richtigen Datei machen: das naechste fs_write_file_atomic()
		   wuerde die .tmp sonst als Erstes leeren, bevor die neuen Daten sicher sind. */
		if (sysLv2FsRename(tmp, path) == 0)
			printf("FS: %s fehlte, aus %s wiederhergestellt\n", path, tmp);
		else
			printf("FS: %s fehlt, nutze %s\n", path, tmp);
		return 0;
	}
	return -1;
}

static int replace_file(const char *tmp, const char *path)
{
	s32 rc = sysLv2FsRename(tmp, path);

	if (rc == 0)
		return 0;
	/* Faellt genau zwischen Loeschen und Umbenennen der Strom aus, bleibt nur
	   die vollstaendige .tmp; fs_read_file() liest dann diese. */
	if (fs_exists(path) && sysLv2FsUnlink(path) == 0 && (rc = sysLv2FsRename(tmp, path)) == 0)
		return 0;
	printf("FS: Umbenennen %s -> %s fehlgeschlagen (0x%08x)\n", tmp, path, (unsigned)rc);
	return -1;
}

int fs_write_file_atomic(const char *path, const void *data, u32 size)
{
	char tmp[FS_PATH_MAX];
	s32 fd, rc, sync_rc, close_rc;
	u64 done = 0, put;

	if (!path || (!data && size) || tmp_path(path, tmp, sizeof(tmp)) != 0)
		return -1;
	rc = sysLv2FsOpen(tmp, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, 0666, NULL, 0);
	if (rc != 0) {
		printf("FS: %s nicht schreibbar (0x%08x)\n", tmp, (unsigned)rc);
		return -1;
	}
	while (done < size) {
		if (sysLv2FsWrite(fd, (const u8 *)data + done, size - done, &put) != 0 || put == 0)
			break;
		done += put;
	}
	/* Erst auf den Datentraeger, dann umbenennen: sonst koennte nach einem
	   Stromausfall der neue Name auf unvollstaendige Daten zeigen. */
	sync_rc = sysLv2FsFsync(fd);
	close_rc = sysLv2FsClose(fd);
	if (done != size || close_rc != 0) {
		printf("FS: Schreiben von %s fehlgeschlagen\n", tmp);
		sysLv2FsUnlink(tmp);
		return -1;
	}
	if (sync_rc != 0)
		printf("FS: fsync(%s) fehlgeschlagen (0x%08x), fahre fort\n", tmp, (unsigned)sync_rc);
	return replace_file(tmp, path);
}

static int ascii_lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static int ascii_casecmp(const char *a, const char *b)
{
	while (*a && ascii_lower((u8)*a) == ascii_lower((u8)*b)) {
		a++;
		b++;
	}
	return ascii_lower((u8)*a) - ascii_lower((u8)*b);
}

/* Alphabetisch ohne Gross/Klein; bei Gleichstand entscheidet strcmp, damit die
   Reihenfolge stabil ist. */
static int name_cmp(const char *a, const char *b)
{
	int c = ascii_casecmp(a, b);
	return c ? c : strcmp(a, b);
}

/* Laenge ohne suffix, oder -1 wenn name nicht auf suffix endet (Gross/Klein egal) */
static int strip_suffix(const char *name, int len, const char *suffix)
{
	const char *s = suffix ? suffix : "";
	int sl = (int)strlen(s);

	if (sl > len || ascii_casecmp(name + len - sl, s) != 0)
		return -1;
	return len - sl;
}

/* d_type 0 (unbekannt, manche Dateisysteme) ueber stat nachschlagen */
static int entry_type(const char *dir, const sysFSDirent *e)
{
	char path[FS_PATH_MAX];
	sysFSStat st;
	int n;

	if (e->d_type == FS_TYPE_DIR || e->d_type == FS_TYPE_REG)
		return e->d_type;
	n = snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
	if (n <= 0 || n >= (int)sizeof(path) || sysLv2FsStat(path, &st) != 0)
		return 0;
	switch (st.st_mode & FS_MODE_MASK) {
	case FS_MODE_DIR: return FS_TYPE_DIR;
	case FS_MODE_REG: return FS_TYPE_REG;
	default:          return 0;
	}
}

/* Sortiert einfuegen; ist die Liste voll, fallen die alphabetisch letzten heraus
   (so bleiben bei zu vielen Eintraegen immer die ersten max_names). */
static int insert_sorted(char names[][FS_MAX_NAME], int count, int max, const char *name, int len)
{
	char buf[FS_MAX_NAME];
	int pos = 0;

	memcpy(buf, name, len);
	buf[len] = 0;
	while (pos < count && name_cmp(names[pos], buf) <= 0)
		pos++;
	if (pos >= max)
		return count;
	if (count == max)
		count--;
	memmove(names[pos + 1], names[pos], (size_t)(count - pos) * FS_MAX_NAME);
	memcpy(names[pos], buf, len + 1);
	return count + 1;
}

int fs_list(const char *dir, int want_dirs, const char *suffix,
	    char names[][FS_MAX_NAME], int max_names)
{
	sysFSDirent e;
	s32 fd;
	u64 nread;
	int count = 0;

	if (!dir || !names || max_names < 0)
		return -1;
	if (sysLv2FsOpenDir(dir, &fd) != 0)
		return -1;
	while (sysLv2FsReadDir(fd, &e, &nread) == 0 && nread > 0) {
		int len, type;

		e.d_name[sizeof(e.d_name) - 1] = 0;
		len = (int)strlen(e.d_name);
		/* "." und ".." sowie versteckte Dateien, z. B. die "._name.png"-Reste,
		   die macOS auf FAT-Sticks anlegt und die keine gueltigen PNGs sind */
		if (len == 0 || e.d_name[0] == '.')
			continue;
		type = entry_type(dir, &e);
		if (want_dirs) {
			if (type != FS_TYPE_DIR)
				continue;
		} else {
			/* Suffix nur pruefen; der Name bleibt vollstaendig (siehe fs.h) */
			if (type != FS_TYPE_REG || strip_suffix(e.d_name, len, suffix) <= 0)
				continue;
		}
		if (len >= FS_MAX_NAME) {
			printf("FS: Name zu lang, uebersprungen: %s/%s\n", dir, e.d_name);
			continue;
		}
		count = insert_sorted(names, count, max_names, e.d_name, len);
	}
	sysLv2FsCloseDir(fd);
	return count;
}

int fs_exists(const char *path)
{
	sysFSStat st;

	return path && sysLv2FsStat(path, &st) == 0;
}

int fs_remove(const char *path)
{
	return path && sysLv2FsUnlink(path) == 0 ? 0 : -1;
}

long long fs_mtime(const char *path)
{
	sysFSStat st;

	if (!path || sysLv2FsStat(path, &st) != 0)
		return -1;
	return (long long)st.st_mtime;
}

int fs_mkdir(const char *path)
{
	s32 rc;

	if (!path)
		return -1;
	if (fs_exists(path))
		return 0;
	rc = sysLv2FsMkdir(path, 0755);
	if (rc != 0 && !fs_exists(path)) {
		printf("FS: Verzeichnis %s nicht anlegbar (0x%08x)\n", path, (unsigned)rc);
		return -1;
	}
	return 0;
}

/* ------------------------------------------------------ Schreib-Thread */

typedef struct {
	int used;
	u32 serial;              /* Einlieferung: der aelteste Auftrag geht zuerst */
	u32 size;
	char path[FS_PATH_MAX];
	const u8 *ref;           /* != NULL: Daten beim Aufrufer (fs_write_file_async_ref) */
	u8 data[ASYNC_MAX];
} fs_job;

/* Was writer_release() wieder abbauen muss */
enum {
	W_MUTEX  = 1 << 0,
	W_WORK   = 1 << 1,
	W_DONE   = 1 << 2,
	W_THREAD = 1 << 3
};

static u32 w_have;
static int w_failed;                 /* Thread nicht startbar: nur noch direkt schreiben */
static sys_mutex_t w_mutex;
static sys_cond_t w_work, w_done;    /* Auftrag eingeliefert / einer geschrieben */
static sys_ppu_thread_t w_thread;
static int w_quit, w_busy;           /* nur unter w_mutex */
static u32 w_serial;
static fs_job w_jobs[ASYNC_JOBS];    /* nur unter w_mutex */
static fs_job w_current;             /* gehoert dem Schreib-Thread */

static fs_job *oldest_job(void)
{
	fs_job *best = NULL;
	int i;

	for (i = 0; i < ASYNC_JOBS; i++)
		if (w_jobs[i].used && (!best || (s32)(w_jobs[i].serial - best->serial) < 0))
			best = &w_jobs[i];
	return best;
}

/* Platz fuer path: ein wartender Auftrag desselben Pfads (wird ersetzt, nur der
   neueste Stand zaehlt) oder ein freier Platz; NULL = voll */
static fs_job *job_slot(const char *path)
{
	fs_job *free_slot = NULL;
	int i;

	for (i = 0; i < ASYNC_JOBS; i++) {
		if (!w_jobs[i].used) {
			if (!free_slot)
				free_slot = &w_jobs[i];
		} else if (strcmp(w_jobs[i].path, path) == 0) {
			return &w_jobs[i];
		}
	}
	return free_slot;
}

/* Arbeitet alle Auftraege ab und endet erst, wenn danach w_quit gesetzt ist:
   fs_flush() verliert so nichts. */
static void writer_thread(void *arg)
{
	(void)arg;
	sysMutexLock(w_mutex, 0);
	for (;;) {
		fs_job *j = oldest_job();

		if (!j) {
			if (w_quit)
				break;
			sysCondWait(w_work, 0);
			continue;
		}
		/* herauskopieren: der Platz ist sofort wieder frei */
		memcpy(w_current.path, j->path, sizeof(j->path));
		w_current.ref = j->ref;
		if (!j->ref)
			memcpy(w_current.data, j->data, j->size);
		w_current.size = j->size;
		j->used = 0;
		w_busy = 1;
		sysMutexUnlock(w_mutex);
		fs_write_file_atomic(w_current.path, w_current.ref ? w_current.ref : w_current.data,
				     w_current.size);   /* meldet Fehler selbst */
		sysMutexLock(w_mutex, 0);
		w_busy = 0;
		sysCondSignal(w_done);
	}
	sysMutexUnlock(w_mutex);
	sysThreadExit(0);
}

static void writer_release(void)
{
	if (w_have & W_THREAD) {
		u64 rv;

		sysMutexLock(w_mutex, 0);
		w_quit = 1;
		sysCondSignal(w_work);
		sysMutexUnlock(w_mutex);
		sysThreadJoin(w_thread, &rv);
	}
	if (w_have & W_DONE)
		sysCondDestroy(w_done);
	if (w_have & W_WORK)
		sysCondDestroy(w_work);
	if (w_have & W_MUTEX)
		sysMutexDestroy(w_mutex);
	w_have = 0;
}

static int writer_fail(const char *what, s32 rc)
{
	printf("FS: %s fehlgeschlagen (0x%08x), Speichern ohne eigenen Thread\n", what, (unsigned)rc);
	writer_release();
	w_failed = 1;
	return 0;
}

/* Startet den Thread beim ersten Auftrag (auch wieder nach fs_flush).
   Rueckgabe 1 = laeuft. */
static int writer_start(void)
{
	sys_mutex_attr_t ma;
	sys_cond_attr_t ca;
	s32 rc;
	int i;

	if (w_have & W_THREAD)
		return 1;
	if (w_failed)
		return 0;
	memset(&ma, 0, sizeof(ma));
	memset(&ca, 0, sizeof(ca));
	sysMutexAttrInitialize(ma);
	sysCondAttrInitialize(ca);
	w_quit = w_busy = 0;
	for (i = 0; i < ASYNC_JOBS; i++)
		w_jobs[i].used = 0;
	if ((rc = sysMutexCreate(&w_mutex, &ma)) != 0)
		return writer_fail("sysMutexCreate", rc);
	w_have |= W_MUTEX;
	if ((rc = sysCondCreate(&w_work, w_mutex, &ca)) != 0)
		return writer_fail("sysCondCreate", rc);
	w_have |= W_WORK;
	if ((rc = sysCondCreate(&w_done, w_mutex, &ca)) != 0)
		return writer_fail("sysCondCreate", rc);
	w_have |= W_DONE;
	if ((rc = sysThreadCreate(&w_thread, writer_thread, NULL, ASYNC_PRIO, ASYNC_STACK,
				  THREAD_JOINABLE, "blobs_fs")) != 0)
		return writer_fail("sysThreadCreate", rc);
	w_have |= W_THREAD;
	return 1;
}

int fs_write_file_async(const char *path, const void *data, u32 size)
{
	fs_job *j;
	size_t len;
	int rc = 0;

	if (!path || (!data && size) || (len = strlen(path)) >= FS_PATH_MAX)
		return -1;
	if (!writer_start())
		return fs_write_file_atomic(path, data, size);

	sysMutexLock(w_mutex, 0);
	if (size > ASYNC_MAX) {
		/* passt nicht in den Briefkasten: erst alles Wartende schreiben lassen,
		   dann hier, unter der Sperre (sonst schriebe der Thread womoeglich
		   gleichzeitig dieselbe .tmp) */
		while (w_busy || oldest_job())
			sysCondWait(w_done, 0);
		rc = fs_write_file_atomic(path, data, size);
	} else {
		while (!(j = job_slot(path)))
			sysCondWait(w_done, 0);
		if (!j->used) {
			j->used = 1;
			j->serial = w_serial++;
			memcpy(j->path, path, len + 1);
		}
		j->ref = NULL;
		if (size)
			memcpy(j->data, data, size);
		j->size = size;
		sysCondSignal(w_work);
	}
	sysMutexUnlock(w_mutex);
	return rc;
}

int fs_write_file_async_ref(const char *path, const void *data, u32 size)
{
	fs_job *j;
	size_t len;

	if (!path || (!data && size) || (len = strlen(path)) >= FS_PATH_MAX)
		return -1;
	/* ohne Thread nie synchron schreiben: das hielte das Bild auf */
	if (!writer_start())
		return -1;
	if (sysMutexTryLock(w_mutex) != 0)
		return 1;
	j = job_slot(path);
	if (j) {
		if (!j->used) {
			j->used = 1;
			j->serial = w_serial++;
			memcpy(j->path, path, len + 1);
		}
		j->ref = (const u8 *)data;
		j->size = size;
		sysCondSignal(w_work);
	}
	sysMutexUnlock(w_mutex);
	return j ? 0 : 1;
}

void fs_flush(void)
{
	writer_release();
}
