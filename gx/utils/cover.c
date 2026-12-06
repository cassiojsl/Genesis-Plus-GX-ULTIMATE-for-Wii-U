#include <stdio.h>
#include <string.h>
#include "cover.h"

int cover_path(char *out, size_t size, const char *base, const char *dir, const char *rom_name)
{
  const char *dot = strrchr(rom_name, '.');
  const char *slash = strrchr(rom_name, '/');
  int len = (int)strlen(rom_name);
  int n;

  /* drop the extension (only a dot inside the file name) */
  if (dot && (!slash || dot > slash) && (dot != rom_name))
    len = (int)(dot - rom_name);

  n = snprintf(out, size, "%s/covers/%s/%.*s.png", base, dir, len, rom_name);
  if (n < 0 || (size_t)n >= size)
  {
    if (size) out[0] = 0;
    return 0;
  }
  return 1;
}

void cover_fit(int img_w, int img_h, int box_x, int box_y, int box_w, int box_h,
               int *x, int *y, int *w, int *h)
{
  long fw, fh;

  if (img_w <= 0 || img_h <= 0)
  {
    *x = box_x; *y = box_y; *w = box_w; *h = box_h;
    return;
  }

  /* compare img_w/img_h with box_w/box_h without floats */
  if ((long)img_w * box_h >= (long)box_w * img_h)
  {
    fw = box_w;
    fh = ((long)box_w * img_h) / img_w;
  }
  else
  {
    fh = box_h;
    fw = ((long)box_h * img_w) / img_h;
  }
  if (fw < 1) fw = 1;
  if (fh < 1) fh = 1;

  *w = (int)fw;
  *h = (int)fh;
  *x = box_x + (box_w - *w) / 2;
  *y = box_y + (box_h - *h) / 2;
}

int cover_size_ok(int w, int h)
{
  if (w <= 0 || h <= 0) return 0;
  return ((long)w * (long)h <= COVER_MAX_PIXELS) ? 1 : 0;
}
