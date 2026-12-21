/****************************************************************************
 *  cheevos.h
 *
 *  RetroAchievements (retroachievements.org) for the Wii U: the account.
 *  Only softcore for now: an emulator that RetroAchievements has not
 *  approved cannot unlock hardcore achievements.
 *
 *  The login sends the user name and the password once; the server answers
 *  with a token, kept in config.ini (config.cheevos_user / cheevos_token)
 *  in place of the password.
 ****************************************************************************/

#ifndef _CHEEVOS_H_
#define _CHEEVOS_H_

#include <stddef.h>

/* the server of RetroAchievements. A test build (-DCHEEVOS_TEST_HOST=
   "http://127.0.0.1:8080") talks to a server of its own instead: never in a
   release. */
#ifdef CHEEVOS_TEST_HOST
#define CHEEVOS_SERVER CHEEVOS_TEST_HOST "/dorequest.php"
#else
#define CHEEVOS_SERVER "https://retroachievements.org/dorequest.php"
#endif

/* longest password typed on the keyboard (with the final 0) */
#define CHEEVOS_PASSWORD_MAX 256

/* src with every byte but letters, digits and -_.~ written as %XX (form
   fields): the length of dst, or -1 when dst (size bytes) is too small */
int cheevos_urlencode(const char *src, char *dst, size_t size);

/* the text of "key" in the JSON object json, unescaped, in out (size bytes):
   1 found, 0 not there (or not a string) */
int cheevos_json_string(const char *json, const char *key, char *out, size_t size);

/* 1 when "key" of the JSON object json is true */
int cheevos_json_true(const char *json, const char *key);

#ifdef HW_WUP
/* the User-Agent of the requests to RetroAchievements */
const char *cheevos_user_agent(void);

/* logs in: 1 with config.cheevos_user and config.cheevos_token set, 0 with
   why in msg (msg_size bytes) */
int cheevos_login(const char *user, const char *password, char *msg, size_t msg_size);

/* forgets the account (the token stays valid on the server until a new one) */
void cheevos_logout(void);

/* The achievements while playing (rcheevos, rc_client). All of them are
   called from the main thread only. */

/* at start, after the settings: logs in with the token kept */
void cheevos_init(void);
/* at exit */
void cheevos_shutdown(void);
/* the settings changed in the menu (account, ON/OFF, unofficial) */
void cheevos_settings_changed(void);
/* the file of the game just loaded (file_load.c) */
void cheevos_set_game_path(const char *path);
/* a game starts (reloadrom, before the cheats change its ROM) */
void cheevos_game_start(void);
/* the game was reset, or a state was loaded */
void cheevos_reset(void);
/* after each frame of the game */
void cheevos_frame(void);
/* in the menus, at each picture: the answers of the server */
void cheevos_idle(void);
/* over the game picture (wiiu_video.c, 640x480 coordinates) */
void cheevos_draw(void);

/* a game with achievements is loaded */
int cheevos_has_list(void);
/* set by L3 while playing: the list in place of the menu */
extern int cheevos_list_requested;
/* the screen with the achievements of the game (in the menus) */
void cheevos_list_screen(void);
#endif

#endif /* _CHEEVOS_H_ */
