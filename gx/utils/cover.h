/*
 *  Game covers of the ROM browser (Wii U): path of a cover file and its
 *  placement in the frame. Plain C, no console headers (host test in
 *  tests/cover_test.c).
 */
#ifndef _COVER_H_
#define _COVER_H_

#include <stddef.h>

/* covers bigger than this (pixels) are not loaded */
#define COVER_MAX_PIXELS (8 * 1024 * 1024)

/* "<base>/covers/<dir>/<rom_name without its last extension>.png";
   returns 1, or 0 if it does not fit in size bytes */
int cover_path(char *out, size_t size, const char *base, const char *dir, const char *rom_name);

/* the same with the extension given (png, jpg, jpeg) */
int cover_path_ext(char *out, size_t size, const char *base, const char *dir, const char *rom_name, const char *ext);

/* width and height of a JPEG from its headers; 1 if found, 0 if not a JPEG or not found */
int cover_jpeg_size(const unsigned char *buf, long len, int *w, int *h);

/* largest rectangle with the image's proportions inside the box, centred
   (the box itself if the image size is unknown) */
void cover_fit(int img_w, int img_h, int box_x, int box_y, int box_w, int box_h,
               int *x, int *y, int *w, int *h);

/* a cover is kept at most this big (twice the frame would be slower for nothing) */
#define COVER_TEX_W 360
#define COVER_TEX_H 396

/* "<base>/covers/.cache/<dir>/<rom_name without extension>.cvc": the decoded,
   scaled cover; returns 1, or 0 if it does not fit in size bytes */
int cover_cache_path(char *out, size_t size, const char *base, const char *dir, const char *rom_name);

/* 1 if a w x h cover may be loaded */
int cover_size_ok(int w, int h);

#endif
