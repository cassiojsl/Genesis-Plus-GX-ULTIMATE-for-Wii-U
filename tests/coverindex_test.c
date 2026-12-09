#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "cover.h"
#include "coverindex.h"

int main(void)
{
  cover_index ix;
  char path[256];
  int i;

  cover_index_init(&ix);
  assert(!cover_index_has(&ix, "Sonic.gen"));            /* empty */

  assert(cover_index_add(&ix, "Sonic The Hedgehog (USA, Europe).png") == 1);
  assert(cover_index_add(&ix, "Streets of Rage 2 (USA).JPG") == 1);
  assert(cover_index_add(&ix, "Columns (World).jpeg") == 1);
  assert(cover_index_add(&ix, "Game v1.1.png") == 1);
  assert(cover_index_add(&ix, "readme.txt") == 0);       /* not a cover */
  assert(cover_index_add(&ix, "noextension") == 0);
  assert(cover_index_add(&ix, ".png") == 0);

  assert(cover_index_has(&ix, "Sonic The Hedgehog (USA, Europe).md") == 1);
  assert(cover_index_has(&ix, "sonic the hedgehog (usa, europe).bin") == 1);   /* FAT: no case */
  assert(cover_index_has(&ix, "Streets of Rage 2 (USA).gen") == 1);            /* .JPG */
  assert(cover_index_has(&ix, "Columns (World).zip") == 1);                    /* .jpeg */
  assert(cover_index_has(&ix, "Sonic 2.md") == 0);
  assert(cover_index_has(&ix, "Sonic The Hedgehog.md") == 0);                  /* not a prefix match */
  assert(cover_index_has(&ix, "Game v1.1.cue") == 1);                          /* dot in the name */
  assert(cover_index_has(&ix, "Sonic The Hedgehog (USA, Europe)") == 1);       /* no extension: the folder of a game */

  /* the same name as the one cover_path_ext makes (the cover file of a game) */
  assert(cover_path(path, sizeof(path), "/a", "md", "Game v1.1.cue") == 1);
  assert(!strcmp(path, "/a/covers/md/Game v1.1.png"));

  /* added after a search: sorted again */
  assert(cover_index_add(&ix, "Zaxxon.png") == 1);
  assert(cover_index_has(&ix, "Zaxxon.sms") == 1);

  /* many names */
  for (i = 0; i < 3000; i++)
  {
    char name[64];
    snprintf(name, sizeof(name), "Game %04d.png", i);
    assert(cover_index_add(&ix, name) == 1);
  }
  assert(cover_index_has(&ix, "Game 2999.md") == 1);
  assert(cover_index_has(&ix, "Game 3000.md") == 0);

  cover_index_free(&ix);
  assert(!cover_index_has(&ix, "Sonic The Hedgehog (USA, Europe).md"));
  printf("coverindex_test ok\n");
  return 0;
}
