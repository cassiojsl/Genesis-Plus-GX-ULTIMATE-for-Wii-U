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

  assert(cover_path_ext(buf, sizeof(buf), "/a", "md", "Sonic.gen", "jpg") == 1);
  assert(!strcmp(buf, "/a/covers/md/Sonic.jpg"));
  {
    /* SOI, APP0 (len 4), SOF0: height 300, width 200 */
    const unsigned char j[] = {0xFF,0xD8, 0xFF,0xE0,0x00,0x04,0x00,0x00,
                               0xFF,0xC0,0x00,0x11,0x08,0x01,0x2C,0x00,0xC8,0x03};
    int jw = 0, jh = 0;
    assert(cover_jpeg_size(j, sizeof(j), &jw, &jh) == 1 && jw == 200 && jh == 300);
    assert(cover_jpeg_size(j, 5, &jw, &jh) == 0);
    assert(cover_jpeg_size((const unsigned char *)"\x89PNG....", 8, &jw, &jh) == 0);
  }

  assert(cover_cache_path(buf, sizeof(buf), "/a", "md", "Sonic.gen") == 1);
  assert(!strcmp(buf, "/a/covers/.cache/md/Sonic.cvc"));

  cover_fit(300, 300, 387, 140, 170, 234, &x, &y, &w, &h);
  assert(w == 170 && h == 170 && x == 387 && y == 172);
  cover_fit(100, 200, 0, 0, 170, 234, &x, &y, &w, &h);
  assert(w == 117 && h == 234);
  cover_fit(0, 0, 5, 6, 170, 234, &x, &y, &w, &h);
  assert(x == 5 && y == 6 && w == 170 && h == 234);

  assert(cover_size_ok(1920, 1080) == 1);
  assert(cover_size_ok(2048, 2048) == 0);
  assert(cover_size_ok(4000, 3000) == 0);
  assert(cover_size_ok(0, 5) == 0);

  printf("cover_test: all passed\n");
  return 0;
}
