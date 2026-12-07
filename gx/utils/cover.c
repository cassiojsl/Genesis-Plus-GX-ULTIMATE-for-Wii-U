#include <stdio.h>
#include <string.h>
#include "cover.h"

int cover_path_ext(char *out, size_t size, const char *base, const char *dir, const char *rom_name, const char *ext)
{
  const char *dot = strrchr(rom_name, '.');
  const char *slash = strrchr(rom_name, '/');
  int len = (int)strlen(rom_name);
  int n;

  /* drop the extension (only a dot inside the file name) */
  if (dot && (!slash || dot > slash) && (dot != rom_name))
    len = (int)(dot - rom_name);

  n = snprintf(out, size, "%s/covers/%s/%.*s.%s", base, dir, len, rom_name, ext);
  if (n < 0 || (size_t)n >= size)
  {
    if (size) out[0] = 0;
    return 0;
  }
  return 1;
}

int cover_cache_path(char *out, size_t size, const char *base, const char *dir, const char *rom_name)
{
  const char *dot = strrchr(rom_name, '.');
  const char *slash = strrchr(rom_name, '/');
  int len = (int)strlen(rom_name);
  int n;

  if (dot && (!slash || dot > slash) && (dot != rom_name))
    len = (int)(dot - rom_name);

  n = snprintf(out, size, "%s/covers/.cache/%s/%.*s.cvc", base, dir, len, rom_name);
  if (n < 0 || (size_t)n >= size)
  {
    if (size) out[0] = 0;
    return 0;
  }
  return 1;
}

int cover_path(char *out, size_t size, const char *base, const char *dir, const char *rom_name)
{
  return cover_path_ext(out, size, base, dir, rom_name, "png");
}

int cover_jpeg_size(const unsigned char *buf, long len, int *w, int *h)
{
  long i = 2;

  if (len < 4 || buf[0] != 0xFF || buf[1] != 0xD8)
    return 0;

  /* walk the segments up to a start of frame (SOF0..SOF15, but not DHT, JPG, DAC) */
  while (i + 4 <= len)
  {
    int marker, seglen;
    if (buf[i] != 0xFF) { i++; continue; }
    marker = buf[i + 1];
    if (marker == 0xFF) { i++; continue; }
    if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7))
    {
      i += 2;
      continue;
    }
    seglen = (buf[i + 2] << 8) | buf[i + 3];
    if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC)
    {
      if (i + 9 > len || seglen < 8) return 0;
      *h = (buf[i + 5] << 8) | buf[i + 6];
      *w = (buf[i + 7] << 8) | buf[i + 8];
      return (*w > 0 && *h > 0);
    }
    if (marker == 0xDA) return 0; /* image data before any frame header */
    i += 2 + seglen;
  }
  return 0;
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
