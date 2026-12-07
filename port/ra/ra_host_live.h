/*
 * port/ra/ra_host_live.h
 *
 * The program's wiring of RetroAchievements (ra_host_live.c, ico_pc only).
 */
#ifndef ICO_PORT_RA_HOST_LIVE_H
#define ICO_PORT_RA_HOST_LIVE_H

#ifdef __cplusplus
extern "C" {
#endif

/* ico_ra_host_start with the program's own environment: ico_gs_peek, the
   user folder (ico_host_pref_dir), the package label, the mounted disc's
   hash, the popup.  main_host.c, once the disc is mounted. */
void ico_ra_host_live_start(void);

#ifdef __cplusplus
}
#endif

#endif
