#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "covermatch.h"

void cm_thumb_name(const char *name, char *out, size_t size)
{
  size_t i = 0;
  if (!size) return;
  for (; *name && (i + 1 < size); name++)
    out[i++] = strchr("&*/:`<>?\\|\"", *name) ? '_' : *name;
  out[i] = 0;
}

static int lower(int c)
{
  return ((c >= 'A') && (c <= 'Z')) ? (c - 'A' + 'a') : c;
}

void cm_title_key(const char *name, int has_ext, char *out, size_t size)
{
  char title[512];
  size_t len = strlen(name), i, n = 0;
  int depth = 0;

  if (!size) return;
  out[0] = 0;

  /* no extension */
  if (has_ext)
  {
    const char *dot = strrchr(name, '.');
    if (dot && (dot != name)) len = (size_t)(dot - name);
  }

  /* no (...) and [...] */
  for (i = 0; (i < len) && (n + 1 < sizeof(title)); i++)
  {
    char c = name[i];
    if ((c == '(') || (c == '[')) depth++;
    else if (((c == ')') || (c == ']')) && depth) depth--;
    else if (!depth) title[n++] = c;
  }
  title[n] = 0;

  /* "Title, The" is "The Title" */
  while (n && (title[n - 1] == ' ')) title[--n] = 0;
  {
    char *the = NULL, *p = title;
    while ((p = strstr(p, ", The")) != NULL)
    {
      if ((p[5] == 0) || (p[5] == ' '))
        the = p;
      p++;
    }
    if (the)
    {
      char tmp[sizeof(title) + 8];
      *the = 0;
      snprintf(tmp, sizeof(tmp), "The %s%s", title, the + 5);
      strncpy(title, tmp, sizeof(title) - 1);
      title[sizeof(title) - 1] = 0;
    }
  }

  /* lowercase letters and digits */
  n = 0;
  for (i = 0; title[i] && (n + 1 < size); i++)
  {
    int c = lower((unsigned char)title[i]);
    if (((c >= 'a') && (c <= 'z')) || ((c >= '0') && (c <= '9')))
      out[n++] = (char)c;
  }
  out[n] = 0;
}

static int copy_title(const unsigned char *p, char *out, size_t size)
{
  size_t i, n = 0;
  int space = 0;
  for (i = 0; (i < 48) && (n + 1 < size); i++)
  {
    int c = p[i];
    if ((c < 0x20) || (c > 0x7e)) c = ' ';
    if (c == ' ')
    {
      space = 1;
      continue;
    }
    if (space && n) out[n++] = ' ';
    space = 0;
    if (n + 1 < size) out[n++] = (char)c;
  }
  out[n] = 0;
  return n > 0;
}

int cm_header_title(const unsigned char *buf, size_t len, char *out, size_t size)
{
  size_t base;

  if (!size) return 0;
  out[0] = 0;

  if ((len >= 0x180) && !memcmp(buf + 0x100, "SEGA", 4))
    base = 0;                     /* cartridge */
  else if ((len >= 0x180) && !memcmp(buf, "SEGADISCSYSTEM", 14))
    base = 0;                     /* CD image, 2048 byte sectors */
  else if ((len >= 0x190) && !memcmp(buf + 0x10, "SEGADISCSYSTEM", 14))
    base = 0x10;                  /* CD image, 2352 byte sectors */
  else
    return 0;

  /* overseas title (0x150), else domestic (0x120) */
  if (copy_title(buf + base + 0x150, out, size)) return 1;
  return copy_title(buf + base + 0x120, out, size);
}

/* region of a name, from its tags: GoodTools (U) (E) (J) (B) (W) (JU)...,
   No-Intro (USA) (Europe) (Japan) (Brazil) (World) (USA, Europe)... */
#define R_USA    1
#define R_EUROPE 2
#define R_JAPAN  4
#define R_BRAZIL 8
#define R_WORLD  16

static int regions(const char *name)
{
  int r = 0;
  const char *p = name;

  if (strstr(name, "USA")) r |= R_USA;
  if (strstr(name, "Europe")) r |= R_EUROPE;
  if (strstr(name, "Japan")) r |= R_JAPAN;
  if (strstr(name, "Brazil")) r |= R_BRAZIL;
  if (strstr(name, "World")) r |= R_WORLD;

  /* short tags: (U) (E) (J) (B) (W) and combinations as (JUE) */
  while ((p = strchr(p, '(')) != NULL)
  {
    const char *q = p + 1;
    int t = 0, ok = 1;
    while (*q && (*q != ')'))
    {
      switch (*q)
      {
        case 'U': t |= R_USA; break;
        case 'E': t |= R_EUROPE; break;
        case 'J': t |= R_JAPAN; break;
        case 'B': t |= R_BRAZIL; break;
        case 'W': t |= R_WORLD; break;
        default:  ok = 0; break;
      }
      q++;
    }
    if (ok && (*q == ')') && (q - p > 1) && (q - p <= 4)) r |= t;
    p++;
  }
  return r;
}

/* how good a box art is for a game: the region of the game, else USA,
   World, Europe, Brazil, Japan; a release before a beta or a demo */
static int score(const char *cand, int want)
{
  int r = regions(cand), s = 0;

  if (want && (r & want)) s += 100;
  if (r & R_USA) s += 40;
  else if (r & R_WORLD) s += 38;
  else if (r & R_EUROPE) s += 30;
  else if (r & R_BRAZIL) s += 25;
  else if (r & R_JAPAN) s += 10;

  if (strstr(cand, "(Beta") || strstr(cand, "(Proto") || strstr(cand, "(Demo") ||
      strstr(cand, "(Sample") || strstr(cand, "(Pirate") || strstr(cand, "(Unl") ||
      strstr(cand, "(Program") || strstr(cand, "(Kiosk"))
    s -= 80;
  return s;
}

static int best_by_key(const char *key, int want, const char *const *names,
                       const char *const *keys, int n)
{
  int i, best = -1, best_s = 0;
  size_t best_len = 0;

  if (!key[0]) return -1;
  for (i = 0; i < n; i++)
  {
    if (strcmp(keys[i], key)) continue;
    {
      int s = score(names[i], want);
      size_t l = strlen(names[i]);
      if ((best < 0) || (s > best_s) || ((s == best_s) && (l < best_len)))
      {
        best = i;
        best_s = s;
        best_len = l;
      }
    }
  }
  return best;
}

int cm_match(const char *rom_name, const char *header_title,
             const char *const *names, const char *const *keys, int n)
{
  char base[512], thumb[512], key[256];
  const char *dot = strrchr(rom_name, '.');
  size_t len = (dot && (dot != rom_name)) ? (size_t)(dot - rom_name) : strlen(rom_name);
  int i, want;

  if (len >= sizeof(base)) len = sizeof(base) - 1;
  memcpy(base, rom_name, len);
  base[len] = 0;

  /* the No-Intro name */
  cm_thumb_name(base, thumb, sizeof(thumb));
  for (i = 0; i < n; i++)
    if (!strcmp(names[i], thumb)) return i;
  for (i = 0; i < n; i++)
    if (!strcasecmp(names[i], thumb)) return i;

  /* the same title, without the tags */
  want = regions(base);
  cm_title_key(base, 0, key, sizeof(key));
  i = best_by_key(key, want, names, keys, n);
  if (i >= 0) return i;

  /* the title in the header of the game */
  if (header_title && header_title[0])
  {
    cm_title_key(header_title, 0, key, sizeof(key));
    i = best_by_key(key, want, names, keys, n);
  }
  return i;
}
