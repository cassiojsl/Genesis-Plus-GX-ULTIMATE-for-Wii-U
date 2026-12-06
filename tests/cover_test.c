#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "cover.h"

int main(void)
{
  char buf[256];
  int x, y, w, h;

  assert(cover_path(buf, sizeof(buf), "/a", "md", "Sonic (W) [!].gen") == 1);
  assert(!strcmp(buf, "/a/covers/md/Sonic (W) [!].png"));
  assert(cover_path(buf, sizeof(buf), "/a", "cd", "Game") == 1);
  assert(!strcmp(buf, "/a/covers/cd/Game.png"));
  assert(cover_path(buf, 10, "/a", "md", "Sonic.gen") == 0);

  cover_fit(300, 300, 387, 140, 170, 234, &x, &y, &w, &h);
  assert(w == 170 && h == 170 && x == 387 && y == 172);
  cover_fit(100, 200, 0, 0, 170, 234, &x, &y, &w, &h);
  assert(w == 117 && h == 234);
  cover_fit(0, 0, 5, 6, 170, 234, &x, &y, &w, &h);
  assert(x == 5 && y == 6 && w == 170 && h == 234);

  assert(cover_size_ok(1024, 1024) == 1);
  assert(cover_size_ok(1025, 1024) == 0);
  assert(cover_size_ok(0, 5) == 0);

  printf("cover_test: all passed\n");
  return 0;
}
