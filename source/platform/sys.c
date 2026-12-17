/* System: eigener sysutil-Callback, Zeit, Basisverzeichnis (siehe sys.h). */
#include <stdio.h>
#include <string.h>

#include <sysutil/sysutil.h>
#include <lv2/systime.h>
#include <sys/systime.h>
#include <lv2/syscalls.h>
#include <ppu-lv2.h>

#include "sys.h"
#include "fs.h"

/* APP_ID kommt aus dem Makefile (TITLE_ID des Pakets) */
#ifndef APP_ID
#define APP_ID "TEEB00001"
#endif
#define SYS_DEFAULT_DIR "/dev_hdd0/game/" APP_ID "/USRDIR"

static volatile int g_quit, g_menu_open;
static char g_base[512] = SYS_DEFAULT_DIR;

/* Ersetzt Tiny3Ds Callback, der bei "Spiel beenden" direkt exit(0) aus
   tiny3d_Flip() heraus aufruft. Hier werden nur Flags gesetzt; die Hauptschleife
   endet geordnet (Spielstand sichern, Audio stoppen). Aufgerufen wird er nur aus
   sysUtilCheckCallback() in gfx_end_frame(), also im Hauptthread. */
static void sysutil_cb(u64 status, u64 param, void *userdata)
{
	switch (status) {
	case SYSUTIL_EXIT_GAME:  g_quit = 1; break;
	case SYSUTIL_MENU_OPEN:  g_menu_open = 1; break;
	case SYSUTIL_MENU_CLOSE: g_menu_open = 0; break;
	}
}

/* argv[0] = ".../USRDIR/EBOOT.BIN" -> ".../USRDIR". Fehlt argv[0] oder gibt es
   das Verzeichnis nicht, gilt der Installationsort des Pakets. */
static void init_base_dir(int argc, const char *argv[])
{
	const char *arg = argc > 0 && argv ? argv[0] : NULL;
	const char *slash = arg && arg[0] == '/' ? strrchr(arg, '/') : NULL;
	char dir[sizeof(g_base)];
	size_t len;

	if (!slash || slash == arg)
		return;
	len = (size_t)(slash - arg);
	if (len >= sizeof(dir))
		return;
	memcpy(dir, arg, len);
	dir[len] = 0;
	if (!fs_exists(dir)) {
		printf("SYS: %s nicht gefunden, nutze %s\n", dir, SYS_DEFAULT_DIR);
		return;
	}
	memcpy(g_base, dir, len + 1);
}

void sys_init(int argc, const char *argv[])
{
	init_base_dir(argc, argv);
	printf("SYS: Basisverzeichnis %s\n", g_base);

	sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT3);
	if (sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT3, sysutil_cb, NULL) != 0)
		printf("SYS: sysutil-Callback nicht registrierbar, XMB-Beenden wirkungslos\n");
}

int sys_quit_requested(void)
{
	return g_quit;
}

int sys_menu_open(void)
{
	return g_menu_open;
}

u64 sys_time_us(void)
{
	return (u64)sysGetSystemTime();
}

const char *sys_base_dir(void)
{
	return g_base;
}

char *sys_path(char *buf, int buflen, const char *rel)
{
	int n;

	if (!buf || buflen <= 0)
		return buf;
	if (!rel)
		rel = "";
	while (*rel == '/')
		rel++;
	n = snprintf(buf, buflen, "%s/%s", g_base, rel);
	/* Ein abgeschnittener Pfad zeigte womoeglich auf eine andere Datei: lieber
	   leer, dann schlaegt der Dateizugriff sauber fehl. */
	if (n < 0 || n >= buflen)
		buf[0] = 0;
	return buf;
}

/* Tage seit 1970-01-01 -> Datum (proleptisch gregorianisch, H. Hinnant "civil_from_days") */
static void civil_from_days(s64 z, int *y, int *m, int *d)
{
	s64 era, doe, yoe, doy, mp;

	z += 719468;
	era = (z >= 0 ? z : z - 146096) / 146097;
	doe = z - era * 146097;
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	mp = (5 * doy + 2) / 153;
	*d = (int)(doy - (153 * mp + 2) / 5 + 1);
	*m = (int)(mp < 10 ? mp + 3 : mp - 9);
	*y = (int)(yoe + era * 400 + (*m <= 2));
}

int sys_local_time(int *year, int *month, int *mday, int *minutes)
{
	u64 sec = 0, nsec = 0;
	s32 tz = 0, dst = 0;
	s64 t, days, rem;
	int y, m, d;

	if (sysGetCurrentTime(&sec, &nsec) != 0 || sec == 0)
		return -1;
	if (sysUtilGetSystemParamInt(SYSUTIL_SYSTEMPARAM_ID_TIMEZONE, &tz) != 0)
		tz = 0;
	if (sysUtilGetSystemParamInt(SYSUTIL_SYSTEMPARAM_ID_SUMMERTIME, &dst) != 0)
		dst = 0;
	if (tz < -24 * 60 || tz > 24 * 60)
		tz = 0;
	t = (s64)sec + (s64)tz * 60 + (dst ? 3600 : 0);
	days = t / 86400;
	rem = t % 86400;
	if (rem < 0) {
		rem += 86400;
		days--;
	}
	civil_from_days(days, &y, &m, &d);
	if (year)
		*year = y;
	if (month)
		*month = m;
	if (mday)
		*mday = d;
	if (minutes)
		*minutes = (int)(rem / 60);
	return 0;
}

/* sys_memory_info_t { total_user_memory, available_user_memory } */
int sys_user_memory(u32 *total, u32 *avail)
{
	struct { u32 total, avail; } info __attribute__((aligned(8)));
	s32 rc;

	memset(&info, 0, sizeof(info));
	lv2syscall1(SYSCALL_MEMORY_GET_USER_MEMORY_SIZE, (u64)(uintptr_t)&info);
	rc = (s32)p1;
	if (rc != 0)
		return rc;
	if (total)
		*total = info.total;
	if (avail)
		*avail = info.avail;
	return 0;
}
