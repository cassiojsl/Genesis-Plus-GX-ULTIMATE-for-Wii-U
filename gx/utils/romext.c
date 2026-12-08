/*
 *  Extensions of the game files of each system (see romext.h)
 */
#include <string.h>
#include <ctype.h>
#include "romext.h"

static const char *const romext[ROMEXT_SYSTEMS] =
{
  " md gen smd mdx bin zip ",  /* Mega Drive / Genesis */
  " cue chd iso ",             /* Mega CD: the tracks (bin, wav, ogg) open through their cue */
  " sms zip ",                 /* Master System */
  " gg zip ",                  /* Game Gear */
  " sg sc zip ",               /* SG-1000, SC-3000 */
  " 32x bin zip "              /* 32X */
};

const char *romext_list(int type)
{
  return ((type >= 0) && (type < ROMEXT_SYSTEMS)) ? romext[type] : NULL;
}

int romext_match(int type, const char *name)
{
  char e[8];
  const char *list = romext_list(type);
  const char *dot = name ? strrchr(name, '.') : NULL;
  size_t i, n;

  if (!list || !dot) return 0;
  n = strlen(++dot);
  if (!n || (n > 4)) return 0;
  e[0] = ' ';
  for (i = 0; i < n; i++) e[i + 1] = (char)tolower((unsigned char)dot[i]);
  e[n + 1] = ' ';
  e[n + 2] = 0;
  return strstr(list, e) != NULL;
}
