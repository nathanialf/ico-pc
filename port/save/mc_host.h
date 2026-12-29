/*
 * port/save/mc_host.h
 *
 * Controls of the host memory card (mc_host.c): libmc over a folder.
 */
#ifndef ICO_SAVE_MC_HOST_H
#define ICO_SAVE_MC_HOST_H

/* The card folder (port 0): PATH/BESCES-50760ico/ holds the European
   disc's files, PATH/BISCPS-11003ico/ the
   Japanese disc's, PATH/BISCPS-56001ico/ the Korean disc's, and one for
   each other disc (BISCPS-55001ico, BISCCS-40005ico, BASCUS-97113ico,
   BISCUS-97113ico: the directory the game names, port/core/region.h mc_save_dir).
   Call before sceMcInit; without it sceMcInit asks ico_host_saves_dir
   (host_config.h: saves= in ico-pc.ini, else <pref dir>/memcard; PC port:
   on the August 2001 preview the folder beside it, <that>-preview, whose
   BASCUS-97113ico is the preview's own, not the North American disc's). The
   folder is created by the game's first Mkdir, never before. */
void ico_mc_host_set_root(const char *dir);
const char *ico_mc_host_root(void);
/* A port's card folder (0 as ico_mc_host_set_root). Port 1 holds a card only
   when it has a folder: NULL or "" leaves it empty, the original behaviour.
   Setting either port before sceMcInit stops sceMcInit reading the config
   for both (saves=, saves2=). */
void ico_mc_host_set_port_root(int port, const char *dir);
const char *ico_mc_host_port_root(int port);
/* Options > Gameplay > Second memory card changed (host_config.h
   ico_host_set_second_card): port 1's folder is asked again
   (ico_host_saves2_dir, the preview's folder beside it as sceMcInit does).
   A folder that differs is put in at once: port 1 answers "new card" once
   (as at the start) and the game's next save or load screen, which reads
   both ports each time it opens, offers both cards; an empty one takes the
   card out (its files stay). Before sceMcInit nothing changes (sceMcInit
   reads it). 1 when port 1 changed, else 0. Logs the change. */
int ico_mc_host_second_card_changed(void);
/* 1 while a request has been issued and its sceMcSync has not returned it */
int ico_mc_host_pending(void);

/* The card's size as sceMcGetInfo reports free space: 1 KB clusters */
#define ICO_MC_HOST_CLUSTERS 8000
#endif /* ICO_SAVE_MC_HOST_H */
