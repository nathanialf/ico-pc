/*
 * port/platform/ratecard_env.h
 *
 * The rate card's results file for the renderer (port/render/rd_ratecard.h):
 * logs/ratecard.txt beside the activity file and the version its key holds,
 * exported as ICO_RATECARD_FILE and ICO_RATECARD_VERSION at the start, the
 * start-up self-tests' record checks.txt as ICO_CHECKS_FILE
 * (port/render/rd_check_record.h, keyed by the same version) in the user
 * folder beside config.toml, not in logs: a player who empties the logs
 * folder keeps the verdicts, and the next start does not run every
 * self-test again (issue 253); one an older version left in logs is removed
 * (diag_host.c, right after the attempts' marks), and ICO_RATECARD_SKIP
 * (its words) when the run before ended badly (a crash, an ANR, a signal
 * other than 9, a device loss, a GPU hang, the watchdog: the end as the
 * cull's step classed it): no card on that start.  The record
 * apart, nothing is read or written here; the file is the renderer's (the attempts' marks read its
 * "measuring" as the card's end, vu_zero_mark_ratecard_measuring).
 */
#ifndef ICO_PLATFORM_RATECARD_ENV_H
#define ICO_PLATFORM_RATECARD_ENV_H

/* the user folder without a trailing separator, before ratecard_env_begin
   (window_host.c); NULL or "" none known: the record stays beside the
   activity file */
void ratecard_env_user_dir(const char *dir);
void ratecard_env_begin(const char *activityPath, const char *version);

#endif
