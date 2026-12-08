#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "covermatch.h"

static const char *names[] = {
  "Knuckles' Chaotix (Europe)",
  "Knuckles' Chaotix (Japan, USA) (En)",
  "Knuckles' Chaotix (Japan, USA) (En) (Beta) (1994-12-07)",
  "Sonic The Hedgehog (USA, Europe)",
  "Sonic The Hedgehog (Japan, Korea)",
  "Amazing Spider-Man, The - Web of Fire (USA)",
  "Mighty Morphin Power Rangers - The Fighting Edition (USA)",
  "Doom (Europe)",
  "Doom (Japan, USA) (En)",
  "Street Fighter II' - Special Champion Edition (Europe)",
  "Street Fighter II' - Special Champion Edition (USA)",
  "Batman & Robin (USA)",
};
#define N (int)(sizeof(names) / sizeof(names[0]))

int main(void)
{
  char keys_buf[N][256], buf[256];
  const char *keys[N];
  unsigned char hdr[0x200];
  int i;

  for (i = 0; i < N; i++)
  {
    cm_title_key(names[i], 0, keys_buf[i], sizeof(keys_buf[i]));
    keys[i] = keys_buf[i];
  }

  /* thumbnail names */
  cm_thumb_name("Batman & Robin (USA)", buf, sizeof(buf));
  assert(!strcmp(buf, "Batman _ Robin (USA)"));

  /* title keys */
  cm_title_key("Sonic The Hedgehog (W) (REV00) [!].md", 1, buf, sizeof(buf));
  assert(!strcmp(buf, "sonicthehedgehog"));
  cm_title_key("Amazing Spider-Man, The - Web of Fire (USA)", 0, buf, sizeof(buf));
  assert(!strcmp(buf, "theamazingspidermanwebof" "fire"));

  /* No-Intro names */
  assert(cm_match("Knuckles' Chaotix (Europe).32x", NULL, names, keys, N) == 0);
  assert(cm_match("Batman & Robin (USA).md", NULL, names, keys, N) == 11);
  assert(cm_match("doom (europe).32x", NULL, names, keys, N) == 7);

  /* GoodTools names: the title, the region of the file */
  assert(cm_match("Knuckles' Chaotix (JU) [!].32x", NULL, names, keys, N) == 1);
  assert(cm_match("Knuckles' Chaotix (E) [!].32x", NULL, names, keys, N) == 0);
  assert(cm_match("Sonic The Hedgehog (W) (REV00) [!].md", NULL, names, keys, N) == 3);
  assert(cm_match("Doom.32x", NULL, names, keys, N) == 8);
  assert(cm_match("Street Fighter II' - Special Champion Edition (U) [!].bin", NULL, names, keys, N) == 10);
  assert(cm_match("Spider-Man.32x", NULL, names, keys, N) == -1);

  /* the title in the header */
  memset(hdr, ' ', sizeof(hdr));
  memcpy(hdr + 0x100, "SEGA 32X", 8);
  memcpy(hdr + 0x150, "SONIC THE               HEDGEHOG", 32);
  assert(cm_header_title(hdr, sizeof(hdr), buf, sizeof(buf)) == 1);
  assert(!strcmp(buf, "SONIC THE HEDGEHOG"));
  assert(cm_match("sonic1.bin", buf, names, keys, N) == 3);
  memset(hdr, 0, sizeof(hdr));
  memcpy(hdr + 0x10, "SEGADISCSYSTEM", 14);
  memcpy(hdr + 0x10 + 0x120, "DOOM", 4);
  assert(cm_header_title(hdr, sizeof(hdr), buf, sizeof(buf)) == 1);
  assert(!strcmp(buf, "DOOM"));
  memset(hdr, 0, sizeof(hdr));
  assert(cm_header_title(hdr, sizeof(hdr), buf, sizeof(buf)) == 0);

  printf("covermatch_test: all passed\n");
  return 0;
}
