/* System: sysutil-Callback (Beenden ueber XMB, XMB offen/zu), Zeit, Basisverzeichnis. */
#ifndef BLOBS_SYS_H
#define BLOBS_SYS_H

#include <ppu-types.h>

/* Nach gfx_init() aufrufen: ersetzt Tiny3Ds Callback in Slot 3 (der bei
 * "Spiel beenden" sofort exit(0) aufrufen wuerde) durch einen eigenen, der nur
 * Flags setzt. Ermittelt das Basisverzeichnis aus argv[0]
 * (".../USRDIR/EBOOT.BIN" -> ".../USRDIR"). */
void sys_init(int argc, const char *argv[]);

int sys_quit_requested(void);   /* "Spiel beenden" im XMB gewaehlt */
int sys_menu_open(void);        /* XMB-Overlay ist offen */

u64 sys_time_us(void);          /* monotone Systemzeit in Mikrosekunden */

const char *sys_base_dir(void); /* ohne abschliessenden '/' */

/* Ortszeit der PS3 (sysGetCurrentTime + Zeitzone/Sommerzeit aus den Systemparametern). Rueckgabe 0 = ok;
   sonst bleiben die Werte unveraendert */
int sys_local_time(int *year, int *month, int *mday, int *minutes);

/* Benutzer-Speicher der PS3 (lv2 sys_memory_get_user_memory_size, Syscall 352) in Bytes - nur fuers Log.
   Rueckgabe 0 = ok; sonst bleiben die Werte unveraendert */
int sys_user_memory(u32 *total, u32 *avail);

/* Setzt "<basis>/<rel>" in buf zusammen. Rueckgabe buf. */
char *sys_path(char *buf, int buflen, const char *rel);


#endif
