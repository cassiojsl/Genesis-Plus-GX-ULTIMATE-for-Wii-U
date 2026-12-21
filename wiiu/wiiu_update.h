/****************************************************************************
 *  Genesis Plus GX ULTIMATE - Wii U
 *
 *  Update from the GitHub releases (wiiu_update.c)
 ****************************************************************************/

#ifndef _WIIU_UPDATE_H_
#define _WIIU_UPDATE_H_

#include <stddef.h>

/* this build's version, WIIU_VERSION (gx/main.c) */
const char *wiiu_app_version(void);

/* 1 newer version available, 0 up to date, -1 error (message in err) */
int wiiu_update_check(char *tag, size_t tn, char *err, size_t en);
const char *wiiu_update_tag(void);    /* the release found by the last check */
const char *wiiu_update_notes(void);  /* its text ("" when none) */

/* the download, in a thread: wiiu_update_progress gives 1 running,
   2 downloaded, -1 failed (wiiu_update_error), 3 cancelled */
int wiiu_update_start(void);
int wiiu_update_progress(float *frac);
void wiiu_update_cancel(void);
const char *wiiu_update_error(void);

/* a check in the background when the app starts: the newer version, or NULL */
void wiiu_update_check_background(void);
const char *wiiu_update_available(void);

/* the downloaded version takes the app's place when it closes (wiiu_exit) */
void wiiu_update_install_on_exit(void);
int wiiu_update_finish(void);
void wiiu_update_cleanup(void);

#endif
