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

/* the server of RetroAchievements */
#define CHEEVOS_SERVER "https://retroachievements.org/dorequest.php"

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
#endif

#endif /* _CHEEVOS_H_ */
