/****************************************************************************
 *  cheevos.c
 *
 *  RetroAchievements for the Wii U: the account (cheevos.h).
 ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cheevos.h"

int cheevos_urlencode(const char *src, char *dst, size_t size)
{
  static const char hex[] = "0123456789ABCDEF";
  size_t n = 0;

  if (!size)
    return -1;
  for (; *src; src++)
  {
    unsigned char c = (unsigned char)*src;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        (c == '-') || (c == '_') || (c == '.') || (c == '~'))
    {
      if (n + 1 >= size)
        return -1;
      dst[n++] = (char)c;
    }
    else
    {
      if (n + 3 >= size)
        return -1;
      dst[n++] = '%';
      dst[n++] = hex[c >> 4];
      dst[n++] = hex[c & 15];
    }
  }
  dst[n] = 0;
  return (int)n;
}

/* where the value of "key" starts (after the colon and the blanks), or NULL.
   Only the keys of the object itself are looked at: those of the objects
   and arrays inside it are skipped */
static const char *json_value(const char *json, const char *key)
{
  size_t klen = strlen(key);
  int depth = 0;
  const char *p = json;

  while (*p)
  {
    if (*p == '"')
    {
      const char *start = ++p;
      while (*p && (*p != '"'))
      {
        if ((*p == '\\') && p[1])
          p++;
        p++;
      }
      if (!*p)
        return NULL;
      p++; /* the closing quote */
      if ((depth == 1) && ((size_t)(p - 1 - start) == klen) && !memcmp(start, key, klen))
      {
        const char *q = p;
        while ((*q == ' ') || (*q == '\t') || (*q == '\r') || (*q == '\n'))
          q++;
        if (*q == ':')
        {
          q++;
          while ((*q == ' ') || (*q == '\t') || (*q == '\r') || (*q == '\n'))
            q++;
          return q;
        }
      }
      continue;
    }
    if ((*p == '{') || (*p == '['))
      depth++;
    else if ((*p == '}') || (*p == ']'))
      depth--;
    p++;
  }
  return NULL;
}

int cheevos_json_string(const char *json, const char *key, char *out, size_t size)
{
  const char *p = json_value(json, key);
  size_t n = 0;

  if (!size)
    return 0;
  out[0] = 0;
  if (!p || (*p != '"'))
    return 0;
  for (p++; *p && (*p != '"'); p++)
  {
    char c = *p;
    if (c == '\\')
    {
      p++;
      switch (*p)
      {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'r': c = '\r'; break;
        case 'b': c = '\b'; break;
        case 'f': c = '\f'; break;
        case 'u':
        {
          /* \uXXXX: ASCII as it is, anything else as '?' */
          unsigned v = 0;
          int i;
          for (i = 1; i <= 4; i++)
          {
            char h = p[i];
            if (!h)
              return 0;
            v = (v << 4) | (unsigned)((h <= '9') ? (h - '0') : ((h | 0x20) - 'a' + 10));
          }
          p += 4;
          c = (v < 0x80) ? (char)v : '?';
          break;
        }
        case 0:
          return 0;
        default:
          c = *p; /* \" \\ \/ */
          break;
      }
    }
    if (n + 1 < size)
      out[n++] = c;
  }
  out[n] = 0;
  return *p == '"';
}

int cheevos_json_true(const char *json, const char *key)
{
  const char *p = json_value(json, key);
  return p && !strncmp(p, "true", 4);
}

#ifdef HW_WUP

#include "shared.h"
#include "wiiu_bridge.h"

const char *cheevos_user_agent(void)
{
  return "GenesisPlusGXUltimate/" WIIU_VERSION " (WiiU)";
}

int cheevos_login(const char *user, const char *password, char *msg, size_t msg_size)
{
  char u[3 * CHEEVOS_USER_MAX], pw[3 * CHEEVOS_PASSWORD_MAX];
  char post[sizeof(u) + sizeof(pw) + 32];
  char token[CHEEVOS_TOKEN_MAX], name[CHEEVOS_USER_MAX];
  unsigned char *data = NULL;
  size_t len = 0;
  int code;

  msg[0] = 0;
  if (!user[0] || !password[0])
  {
    snprintf(msg, msg_size, "User name and password needed");
    return 0;
  }
  if ((cheevos_urlencode(user, u, sizeof(u)) < 0) || (cheevos_urlencode(password, pw, sizeof(pw)) < 0))
  {
    snprintf(msg, msg_size, "User name or password too long");
    return 0;
  }
  snprintf(post, sizeof(post), "r=login2&u=%s&p=%s", u, pw);

  code = wiiu_net_post(CHEEVOS_SERVER, post, cheevos_user_agent(), &data, &len, 64 * 1024);

  /* the password stays in memory no longer than needed */
  memset(pw, 0, sizeof(pw));
  memset(post, 0, sizeof(post));

  if (code < 0)
  {
    snprintf(msg, msg_size, "No connection: %s", wiiu_net_error());
    free(data);
    return 0;
  }

  if (data && cheevos_json_true((const char *)data, "Success") &&
      cheevos_json_string((const char *)data, "Token", token, sizeof(token)) && token[0])
  {
    /* the name as the server writes it (its upper and lower case) */
    if (!cheevos_json_string((const char *)data, "User", name, sizeof(name)) || !name[0])
      snprintf(name, sizeof(name), "%s", user);
    memset(config.cheevos_user, 0, sizeof(config.cheevos_user));
    memset(config.cheevos_token, 0, sizeof(config.cheevos_token));
    snprintf(config.cheevos_user, sizeof(config.cheevos_user), "%s", name);
    snprintf(config.cheevos_token, sizeof(config.cheevos_token), "%s", token);
    snprintf(msg, msg_size, "Logged in as %s", config.cheevos_user);
    free(data);
    return 1;
  }

  /* the server says why ("Invalid username/password." ...) */
  if (!data || !cheevos_json_string((const char *)data, "Error", msg, msg_size) || !msg[0])
    snprintf(msg, msg_size, "Login failed (HTTP %d)", code);
  free(data);
  return 0;
}

void cheevos_logout(void)
{
  memset(config.cheevos_user, 0, sizeof(config.cheevos_user));
  memset(config.cheevos_token, 0, sizeof(config.cheevos_token));
}

#endif /* HW_WUP */
