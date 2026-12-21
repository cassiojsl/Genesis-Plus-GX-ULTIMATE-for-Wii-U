/****************************************************************************
 *  gx_video.c
 *
 *  Genesis Plus GX video & rendering support
 *
 *  Copyright Eke-Eke (2007-2026), based on original work from Softdev (2006)
 *
 *  Modified 2026 by VrepliroidV: auto crop of black borders (config.autocrop),
 *  see gx/utils/autocrop.h. The game quad is drawn with immediate texture
 *  coordinates so that only the visible part of the frame is shown. With the
 *  FPS counter, the automatic 68k overclock in use (main and Mega CD sub 68k)
 *  is shown under it.
 *
 *  Redistribution and use of this code or any derivative works are permitted
 *  provided that the following conditions are met:
 *
 *   - Redistributions may not be sold, nor may they be used in a commercial
 *     product or activity.
 *
 *   - Redistributions that are modified from the original source must include the
 *     complete source code, including the source code for all components used by a
 *     binary built from the modified sources. However, as a special exception, the
 *     source code distributed need not include anything that is normally distributed
 *     (in either source or binary form) with the major components (compiler, kernel,
 *     and so on) of the operating system on which the executable runs, unless that
 *     component itself accompanies the executable.
 *
 *   - Redistributions must reproduce the above copyright notice, this list of
 *     conditions and the following disclaimer in the documentation and/or other
 *     materials provided with the distribution.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 *  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 *  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 *  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 *  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 *  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *  POSSIBILITY OF SUCH DAMAGE.
 *
 ****************************************************************************************/

/****************************************************************************
 *  Genesis Plus GX ULTIMATE - Wii U port
 *
 *  gx_video.h and font.h of the Wii port with SDL2: the menu is drawn in the
 *  640x480 screen of the Wii (stretched to the 1280x720 of the Wii U, on the
 *  TV and the GamePad), the game picture comes from the same RGB565 bitmap
 *  in 4x4 tiles that the line renderer writes for the Wii (CUSTOM_BLITTER).
 *
 *  Bezels, auto crop and the sharp scaler follow gx_video.c (autocrop.c and
 *  bezel.c are shared); gamma is applied to the picture; the trap filter
 *  (VI hardware) has no equivalent.
 ****************************************************************************/

/* SDL first: on the Wii U its headers bring wut's BOOL, not the one of libogc */
#define BOOL wut_BOOL
#define DCFlushRange wut_DCFlushRange
#define DCStoreRange wut_DCStoreRange
#define DCInvalidateRange wut_DCInvalidateRange
#define ICInvalidateRange wut_ICInvalidateRange
#define DCZeroRange wut_DCZeroRange
#define DCTouchRange wut_DCTouchRange
#define DCFlushRangeNoSync wut_DCFlushRangeNoSync
#define DCStoreRangeNoSync wut_DCStoreRangeNoSync
#define ICBlockInvalidate wut_ICBlockInvalidate
#include <SDL.h>
#include <SDL_syswm.h>
#include <SDL_ttf.h>
#include <SDL_image.h>
#undef BOOL
#undef DCFlushRange
#undef DCStoreRange
#undef DCInvalidateRange
#undef ICInvalidateRange
#undef DCZeroRange
#undef DCTouchRange
#undef DCFlushRangeNoSync
#undef DCStoreRangeNoSync
#undef ICBlockInvalidate

#include "shared.h"
#include "font.h"
#include "md_ntsc.h"
#include "sms_ntsc.h"
#include "gx_input.h"
#include <math.h>
#include "wiiu_bridge.h"

#include "Crosshair_p1_png.h"
#include "Crosshair_p2_png.h"
#include "CD_access_off_png.h"
#include "CD_access_on_png.h"
#include "CD_ready_off_png.h"
#include "CD_ready_on_png.h"
#include "Bezel_default_png.h"
#include "autocrop.h"
#include "bezel.h"
#include "cover.h"
#include "coverindex.h"
#include "cheevos.h"
#include <sys/stat.h>
#include <dirent.h>
#include <coreinit/thread.h>
#include <coreinit/core.h>
#include <coreinit/semaphore.h>
#include <coreinit/mutex.h>
#include <coreinit/memdefaultheap.h>
#include "mplus1p_ttf.h"

#define SCREEN_W 1280
#define SCREEN_H 720
/* the widest game picture: 40 cells, the widescreen columns (WIDE_COLUMNS_MAX)
   and the borders, after the NTSC filter (2 pixels out for each pixel in) */
#define MAX_VWIDTH 1088

/* the menu screen of the Wii */
static GXRModeObj menu_mode;
GXRModeObj *vmode = &menu_mode;

u32 gc_pal = 0;
u32 videoSync = 0;

sms_ntsc_t *sms_ntsc;
md_ntsc_t *md_ntsc;

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_mutex *render_lock;

/* game picture */
static SDL_Texture *screen_tex;
static int screen_w, screen_h;      /* texture size */
static int vwidth, vheight;         /* picture size in the bitmap */
int wiiu_vsync;                     /* the game picture waits for the vertical blank */
static struct { int w, h, x, y, h40; } vp = { 320, 224, 0, 0, 1 }; /* viewport of the picture shown */
static u16 *untiled;                /* the bitmap without its tiles */
static int screen_ready;

/* on-screen display */
static int osd;
static gx_texture *crosshair[2];
static gx_texture *cd_leds[2][2];
static char msg[64];
static u64 starttime;
static u32 frameCount;

/* a texture of the menu: the SDL texture, and its pixels for gxTextureRound */
typedef struct
{
  SDL_Texture *tex;
  SDL_Surface *surf;
  int scale;            /* pixels of the image per menu pixel (HD art: 2) */
} wiiu_tex;

#define LOCK()   SDL_LockMutex(render_lock)
#define UNLOCK() SDL_UnlockMutex(render_lock)

/****************************************************************************
 * Events: the system asks the app to close (power button...)
 ****************************************************************************/

static void pump_events(void)
{
  SDL_Event ev;
  while (SDL_PollEvent(&ev))
  {
    if (ev.type == SDL_QUIT)
    {
      shutdown();
      SDL_Quit();
      exit(0);
    }
  }
}

/****************************************************************************
 * Textures
 ****************************************************************************/

static wiiu_tex *tex_of(gx_texture *t)
{
  return t ? (wiiu_tex *)t->data : NULL;
}

/* size of a PNG in memory: up to its IEND chunk */
static size_t png_size(const u8 *p)
{
  size_t off = 8;
  if (memcmp(p, "\x89PNG", 4)) return 0;
  for (;;)
  {
    u32 len = (p[off] << 24) | (p[off + 1] << 16) | (p[off + 2] << 8) | p[off + 3];
    int end = !memcmp(p + off + 4, "IEND", 4);
    off += 12 + len;
    if (end || (off > (32 << 20))) break;
  }
  return off;
}

/* HD menu art: a PNG with the density of 144 dpi (pHYs chunk, 5669 pixels per
   metre) is drawn at half its size in menu pixels, 288 dpi at a third...;
   without the chunk it is an image of the Wii, one pixel per menu pixel.
   The 640x480 layout of the menus does not change. */
static int png_hd_scale(const u8 *p)
{
  size_t off = 8;
  if (memcmp(p, "\x89PNG", 4)) return 1;
  while (off < (32 << 20))
  {
    u32 len = (p[off] << 24) | (p[off + 1] << 16) | (p[off + 2] << 8) | p[off + 3];
    if (!memcmp(p + off + 4, "IDAT", 4) || !memcmp(p + off + 4, "IEND", 4)) break;
    if (!memcmp(p + off + 4, "pHYs", 4) && (len >= 9) && (p[off + 16] == 1))
    {
      u32 ppu = (p[off + 8] << 24) | (p[off + 9] << 16) | (p[off + 10] << 8) | p[off + 11];
      int scale = (int)((ppu + 1417) / 2835);   /* 72 dpi = 2835 per metre */
      return ((scale >= 1) && (scale <= 4)) ? scale : 1;
    }
    off += 12 + len;
  }
  return 1;
}

static gx_texture *texture_from_surface_scaled(SDL_Surface *s, int scale)
{
  gx_texture *texture;
  wiiu_tex *t;
  SDL_Surface *rgba;

  if (!s) return NULL;
  rgba = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
  SDL_FreeSurface(s);
  if (!rgba) return NULL;

  texture = (gx_texture *)calloc(1, sizeof(gx_texture));
  t = (wiiu_tex *)calloc(1, sizeof(wiiu_tex));
  if (!texture || !t)
  {
    free(texture);
    free(t);
    SDL_FreeSurface(rgba);
    return NULL;
  }

  LOCK();
  t->surf = rgba;
  t->scale = scale;
  t->tex = SDL_CreateTextureFromSurface(renderer, rgba);
  if (t->tex)
  {
    SDL_SetTextureBlendMode(t->tex, SDL_BLENDMODE_BLEND);
    /* the menu art is drawn at x1.5 of its 640x480 size: smoothed, not as blocks */
    SDL_SetTextureScaleMode(t->tex, SDL_ScaleModeLinear);
  }
  UNLOCK();

  texture->data = (u8 *)t;
  texture->width = rgba->w / scale;
  texture->height = rgba->h / scale;
  texture->format = GX_TF_RGBA8;
  return texture;
}

static gx_texture *texture_from_surface(SDL_Surface *s)
{
  return texture_from_surface_scaled(s, 1);
}

gx_texture *gxTextureOpenPNG(const u8 *png_data, FILE *png_file)
{
  SDL_RWops *rw = NULL;
  u8 *buf = NULL;
  int scale = 1;

  if (png_file)
  {
    long size;
    fseek(png_file, 0, SEEK_END);
    size = ftell(png_file);
    fseek(png_file, 0, SEEK_SET);
    if (size <= 0) return NULL;
    buf = (u8 *)malloc(size);
    if (!buf) return NULL;
    if (fread(buf, 1, size, png_file) != (size_t)size)
    {
      free(buf);
      return NULL;
    }
    rw = SDL_RWFromConstMem(buf, size);
  }
  else if (png_data)
  {
    size_t size = png_size(png_data);
    if (!size) return NULL;
    scale = png_hd_scale(png_data);
    rw = SDL_RWFromConstMem(png_data, size);
  }

  if (!rw)
  {
    free(buf);
    return NULL;
  }

  {
    gx_texture *t = texture_from_surface_scaled(IMG_LoadPNG_RW(rw), scale);
    SDL_RWclose(rw);
    free(buf);
    return t;
  }
}

/* a surface scaled down to fit in max_w x max_h (area average, keeps the
   proportions); the surface itself if it is already smaller. Frees s. */
static SDL_Surface *surface_fit_down(SDL_Surface *s, int max_w, int max_h)
{
  SDL_Surface *src, *dst;
  int nw, nh, x, y;

  if (!s) return NULL;
  if ((s->w <= max_w) && (s->h <= max_h)) return s;

  src = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
  SDL_FreeSurface(s);
  if (!src) return NULL;

  if ((long)src->w * max_h >= (long)max_w * src->h)
  {
    nw = max_w;
    nh = (int)(((long)max_w * src->h) / src->w);
  }
  else
  {
    nh = max_h;
    nw = (int)(((long)max_h * src->w) / src->h);
  }
  if (nw < 1) nw = 1;
  if (nh < 1) nh = 1;

  dst = SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, SDL_PIXELFORMAT_RGBA32);
  if (!dst)
  {
    SDL_FreeSurface(src);
    return NULL;
  }

  for (y = 0; y < nh; y++)
  {
    int y0 = (int)((long)y * src->h / nh);
    int y1 = (int)((long)(y + 1) * src->h / nh);
    if (y1 <= y0) y1 = y0 + 1;
    for (x = 0; x < nw; x++)
    {
      int x0 = (int)((long)x * src->w / nw);
      int x1 = (int)((long)(x + 1) * src->w / nw);
      unsigned long sum[4] = {0, 0, 0, 0};
      int n = 0, sx, sy, c;
      if (x1 <= x0) x1 = x0 + 1;
      for (sy = y0; sy < y1; sy++)
      {
        const u8 *p = (const u8 *)src->pixels + sy * src->pitch + x0 * 4;
        for (sx = x0; sx < x1; sx++, p += 4, n++)
          for (c = 0; c < 4; c++) sum[c] += p[c];
      }
      {
        u8 *q = (u8 *)dst->pixels + y * dst->pitch + x * 4;
        for (c = 0; c < 4; c++) q[c] = (u8)(sum[c] / n);
      }
    }
  }
  SDL_FreeSurface(src);
  return dst;
}

/* a cover file (PNG or JPEG, SDL_image) of any type and size up to
   COVER_MAX_PIXELS, as an RGBA surface scaled down to COVER_TEX_W x COVER_TEX_H
   at most; the size is read from the header before decoding */
static SDL_Surface *cover_decode_file(FILE *png_file)
{
  long size;
  u8 *buf;
  SDL_RWops *rw;
  SDL_Surface *s, *rgba;
  int w, h, is_jpeg;

  if (!png_file) return NULL;
  fseek(png_file, 0, SEEK_END);
  size = ftell(png_file);
  fseek(png_file, 0, SEEK_SET);
  if ((size < 33) || (size > (4 * 1024 * 1024))) return NULL;

  buf = (u8 *)malloc(size);
  if (!buf) return NULL;
  if (fread(buf, 1, size, png_file) != (size_t)size)
  {
    free(buf);
    return NULL;
  }

  if (!memcmp(buf, "\x89PNG\r\n\x1a\n", 8))
  {
    /* PNG: IHDR holds width and height (big endian) at 16 and 20 */
    is_jpeg = 0;
    w = (int)(((u32)buf[16] << 24) | (buf[17] << 16) | (buf[18] << 8) | buf[19]);
    h = (int)(((u32)buf[20] << 24) | (buf[21] << 16) | (buf[22] << 8) | buf[23]);
  }
  else if (cover_jpeg_size(buf, size, &w, &h))
  {
    is_jpeg = 1;
  }
  else
  {
    free(buf);
    return NULL;
  }
  if (!cover_size_ok(w, h))
  {
    free(buf);
    return NULL;
  }

  rw = SDL_RWFromConstMem(buf, size);
  if (!rw)
  {
    free(buf);
    return NULL;
  }
  s = surface_fit_down(is_jpeg ? IMG_LoadJPG_RW(rw) : IMG_LoadPNG_RW(rw), COVER_TEX_W, COVER_TEX_H);
  SDL_RWclose(rw);
  free(buf);
  if (!s) return NULL;
  if (s->format->format == SDL_PIXELFORMAT_RGBA32) return s;
  rgba = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
  SDL_FreeSurface(s);
  return rgba;
}

/* a cover image (PNG or JPEG) as a JPEG (quality 90) in dst, scaled down to fit
   in a cover when it is bigger. Transparency is put over black. 1 if the file
   was written. */
int gxCoverSaveJpg(FILE *in, const char *dst)
{
  SDL_Surface *s = cover_decode_file(in), *rgb;
  int x, y, ok = 0;

  if (!s) return 0;
  rgb = SDL_CreateRGBSurfaceWithFormat(0, s->w, s->h, 24, SDL_PIXELFORMAT_RGB24);
  if (rgb)
  {
    for (y = 0; y < s->h; y++)
    {
      const u8 *p = (const u8 *)s->pixels + y * s->pitch;
      u8 *q = (u8 *)rgb->pixels + y * rgb->pitch;
      for (x = 0; x < s->w; x++, p += 4, q += 3)
      {
        q[0] = (u8)((p[0] * p[3]) / 255);
        q[1] = (u8)((p[1] * p[3]) / 255);
        q[2] = (u8)((p[2] * p[3]) / 255);
      }
    }
    ok = (IMG_SaveJPG(rgb, dst, 90) == 0);
    SDL_FreeSurface(rgb);
  }
  SDL_FreeSurface(s);
  if (!ok) remove(dst);
  return ok;
}

/* game cover (file) as a texture; src_w and src_h are its size */
gx_texture *gxTextureOpenCover(FILE *png_file, int *src_w, int *src_h)
{
  SDL_Surface *s = cover_decode_file(png_file);
  int w, h;

  if (!s) return NULL;
  w = s->w;
  h = s->h;
  {
    gx_texture *t = texture_from_surface(s);
    if (t)
    {
      if (src_w) *src_w = w;
      if (src_h) *src_h = h;
    }
    return t;
  }
}

/* Cover loading in a thread, so that the browser does not stop while a cover
   is decoded: the latest request is the one loaded, and its surface is turned
   into a texture by gxCoverPoll in the thread of the menu. */

/* cache of a decoded cover (covers/.cache/<system>/<game>.cvc): "GXCV", size
   and time of the cover file, width, height (u32 each), then RGBA rows */
static SDL_Surface *cover_cache_read(const char *path, u32 src_size, u32 src_mtime)
{
  u32 hdr[5];
  SDL_Surface *s;
  FILE *f = fopen(path, "rb");
  int y;

  if (!f) return NULL;
  if ((fread(hdr, 4, 5, f) != 5) || memcmp(&hdr[0], "GXCV", 4) || (hdr[1] != src_size) || (hdr[2] != src_mtime) ||
      (hdr[3] == 0) || (hdr[4] == 0) || (hdr[3] > COVER_TEX_W) || (hdr[4] > COVER_TEX_H))
  {
    fclose(f);
    return NULL;
  }
  s = SDL_CreateRGBSurfaceWithFormat(0, (int)hdr[3], (int)hdr[4], 32, SDL_PIXELFORMAT_RGBA32);
  for (y = 0; s && (y < s->h); y++)
  {
    if (fread((u8 *)s->pixels + y * s->pitch, 4, s->w, f) != (size_t)s->w)
    {
      SDL_FreeSurface(s);
      s = NULL;
    }
  }
  fclose(f);
  return s;
}

static void cover_cache_write(const char *dir, const char *path, SDL_Surface *s, u32 src_size, u32 src_mtime)
{
  char sub[MAXPATHLEN];
  u32 hdr[5];
  FILE *f;
  int y, ok = 1;

  snprintf(sub, sizeof(sub), "%s/covers/.cache", DEFAULT_PATH);
  mkdir(sub, S_IRWXU);
  snprintf(sub, sizeof(sub), "%s/covers/.cache/%s", DEFAULT_PATH, dir);
  mkdir(sub, S_IRWXU);
  f = fopen(path, "wb");
  if (!f) return;
  memcpy(&hdr[0], "GXCV", 4);
  hdr[1] = src_size;
  hdr[2] = src_mtime;
  hdr[3] = (u32)s->w;
  hdr[4] = (u32)s->h;
  if (fwrite(hdr, 4, 5, f) != 5) ok = 0;
  for (y = 0; ok && (y < s->h); y++)
    if (fwrite((u8 *)s->pixels + y * s->pitch, 4, s->w, f) != (size_t)s->w) ok = 0;
  fclose(f);
  if (!ok) remove(path);
}

/* covers/<system>/<game>.png, .jpg or .jpeg */
static const char *const cover_ext[3] = {"png", "jpg", "jpeg"};

/* The covers that exist, read once for each covers folder: the browser asks
   for every game it passes, and asking the card or the drive each time was
   slow. On a FAT drive a name that is not there makes it read the whole
   folder, and it waits for the thread that is reading a cover. The index is
   read again when the browser opens (gxCoverIndexReset) and after the
   covers are downloaded. */
#define COVER_DIRS 8

static struct
{
  char dir[8];       /* "md", "cd", ... */
  int built;
  cover_index ix;
} cover_dirs[COVER_DIRS];

static cover_index *cover_index_of(const char *dir)
{
  char path[MAXPATHLEN];
  DIR *d;
  struct dirent *e;
  int i, slot = -1;

  for (i = 0; i < COVER_DIRS; i++)
  {
    if (cover_dirs[i].built && !strcmp(cover_dirs[i].dir, dir)) return &cover_dirs[i].ix;
    if (!cover_dirs[i].built && (slot < 0)) slot = i;
  }
  if ((slot < 0) || (strlen(dir) >= sizeof(cover_dirs[slot].dir))) return NULL;

  strcpy(cover_dirs[slot].dir, dir);
  cover_index_init(&cover_dirs[slot].ix);
  cover_dirs[slot].built = 1;  /* also when the folder is not there: not asked again */
  snprintf(path, sizeof(path), "%s/covers/%s", DEFAULT_PATH, dir);
  d = opendir(path);
  if (d)
  {
    while ((e = readdir(d)))
      if (e->d_name[0] != '.')
        cover_index_add(&cover_dirs[slot].ix, e->d_name);
    closedir(d);
  }
  wiiu_log("covers %s: %d in the folder", dir, cover_dirs[slot].ix.count);
  return &cover_dirs[slot].ix;
}

int gxCoverExists(const char *dir, const char *rom_name)
{
  cover_index *ix = cover_index_of(dir);
  return ix ? cover_index_has(ix, rom_name) : 0;
}

/* set when the covers on the card change: the cover thread drops the covers it has in memory */
static volatile int cover_ram_flush;

void gxCoverIndexReset(void)
{
  int i;
  cover_ram_flush = 1;  /* the covers in memory may be old */
  for (i = 0; i < COVER_DIRS; i++)
  {
    if (cover_dirs[i].built) cover_index_free(&cover_dirs[i].ix);
    cover_dirs[i].built = 0;
  }
}

/* the surface of a cover: from the cache, or decoded (and cached) */
static SDL_Surface *cover_load(const char *dir, const char *rom_name)
{
  char path[MAXPATHLEN], cache[MAXPATHLEN];
  struct stat st;
  SDL_Surface *s = NULL;
  FILE *f = NULL;
  int i;

  for (i = 0; !f && (i < 3); i++)
  {
    if (!cover_path_ext(path, sizeof(path), DEFAULT_PATH, dir, rom_name, cover_ext[i])) return NULL;
    f = fopen(path, "rb");
  }
  if (!f) return NULL;
  cache[0] = 0;
  if (!fstat(fileno(f), &st) && cover_cache_path(cache, sizeof(cache), DEFAULT_PATH, dir, rom_name))
    s = cover_cache_read(cache, (u32)st.st_size, (u32)st.st_mtime);
  if (!s)
  {
    s = cover_decode_file(f);
    if (s && cache[0])
      cover_cache_write(dir, cache, s, (u32)st.st_size, (u32)st.st_mtime);
  }
  fclose(f);
  return s;
}

static OSThread cover_thread_obj __attribute__((aligned(16)));
static uint8_t *cover_stack;
static OSSemaphore cover_go;
static OSMutex cover_mtx;
static int cover_state;                  /* 0 not made, 1 thread running, -1 no thread */
#define COVER_STACK (512 * 1024)

static int cover_req_id, cover_req_pending;
static char cover_req_dir[8], cover_req_rom[MAXPATHLEN];
static char cover_req_path[MAXPATHLEN];  /* an image file: set, the dir and the rom are not used */
static int cover_res_id, cover_res_ready;
static SDL_Surface *cover_res_surf;

/* any image file (Set Cover, to see it before it is picked): not cached */
static SDL_Surface *cover_load_path(const char *path)
{
  FILE *f = fopen(path, "rb");
  SDL_Surface *s;

  if (!f) return NULL;
  s = cover_decode_file(f);
  fclose(f);
  return s;
}

/* The last covers in memory (only the cover thread touches them): going back
   to a game seen a moment ago needs no card read and no decoding. Each entry
   is an RGBA surface of its own; the menu gets a copy. */
#define COVER_RAM 16
typedef struct
{
  char dir[8];
  char rom[MAXPATHLEN];
  SDL_Surface *s;
  u32 used;
} cover_ram_t;

static cover_ram_t cover_ram[COVER_RAM];
static u32 cover_ram_tick;

static void cover_ram_clear(void)
{
  int i;
  for (i = 0; i < COVER_RAM; i++)
  {
    if (cover_ram[i].s) SDL_FreeSurface(cover_ram[i].s);
    cover_ram[i].s = NULL;
  }
}

static cover_ram_t *cover_ram_find(const char *dir, const char *rom)
{
  int i;
  for (i = 0; i < COVER_RAM; i++)
    if (cover_ram[i].s && !strcmp(cover_ram[i].dir, dir) && !strcmp(cover_ram[i].rom, rom))
      return &cover_ram[i];
  return NULL;
}

static void cover_ram_put(const char *dir, const char *rom, SDL_Surface *s)
{
  cover_ram_t *e = NULL;
  SDL_Surface *copy;
  int i;

  if (!s || (strlen(dir) >= sizeof(e->dir)) || (strlen(rom) >= sizeof(e->rom))) return;
  copy = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
  if (!copy) return;
  /* the entry of the same game, a free one, or the oldest */
  e = cover_ram_find(dir, rom);
  for (i = 0; !e && (i < COVER_RAM); i++)
    if (!cover_ram[i].s) e = &cover_ram[i];
  if (!e)
  {
    e = &cover_ram[0];
    for (i = 1; i < COVER_RAM; i++)
      if (cover_ram[i].used < e->used) e = &cover_ram[i];
  }
  if (e->s) SDL_FreeSurface(e->s);
  strcpy(e->dir, dir);
  strcpy(e->rom, rom);
  e->s = copy;
  e->used = ++cover_ram_tick;
}

/* the cover of a game: from memory (a copy), or from the card (and kept) */
static SDL_Surface *cover_load_ram(const char *dir, const char *rom)
{
  cover_ram_t *e;
  SDL_Surface *s;

  if (cover_ram_flush)
  {
    cover_ram_flush = 0;
    cover_ram_clear();
  }
  e = cover_ram_find(dir, rom);
  if (e)
  {
    e->used = ++cover_ram_tick;
    return SDL_ConvertSurfaceFormat(e->s, SDL_PIXELFORMAT_RGBA32, 0);
  }
  s = cover_load(dir, rom);
  cover_ram_put(dir, rom, s);
  return s;
}

/* the games next to the one selected, loaded while the thread has nothing else
   to do: stepping to them shows the cover at once */
#define COVER_PRE 2
static char cover_pre_dir[8];
static char cover_pre_rom[COVER_PRE][MAXPATHLEN];
static int cover_pre_n;

static void cover_prefetch_work(void)
{
  char dir[8], rom[COVER_PRE][MAXPATHLEN];
  int i, n;

  OSLockMutex(&cover_mtx);
  n = cover_pre_n;
  cover_pre_n = 0;
  memcpy(dir, cover_pre_dir, sizeof(dir));
  memcpy(rom, cover_pre_rom, sizeof(rom));
  OSUnlockMutex(&cover_mtx);

  for (i = 0; i < n; i++)
  {
    SDL_Surface *s;
    /* a new request is waiting: it goes first */
    if (cover_req_pending) break;
    if (cover_ram_flush)
    {
      cover_ram_flush = 0;
      cover_ram_clear();
    }
    if (cover_ram_find(dir, rom[i])) continue;
    s = cover_load(dir, rom[i]);
    cover_ram_put(dir, rom[i], s);
    if (s) SDL_FreeSurface(s);
  }
}

void gxCoverPrefetch(const char *dir, const char *rom_a, const char *rom_b)
{
  if (cover_state != 1) return;
  OSLockMutex(&cover_mtx);
  snprintf(cover_pre_dir, sizeof(cover_pre_dir), "%s", dir);
  cover_pre_n = 0;
  if (rom_a && rom_a[0]) snprintf(cover_pre_rom[cover_pre_n++], MAXPATHLEN, "%s", rom_a);
  if (rom_b && rom_b[0]) snprintf(cover_pre_rom[cover_pre_n++], MAXPATHLEN, "%s", rom_b);
  OSUnlockMutex(&cover_mtx);
  OSSignalSemaphore(&cover_go);
}

static void cover_work(void)
{
  int id;
  char dir[8], rom[MAXPATHLEN], path[MAXPATHLEN];
  SDL_Surface *s;

  OSLockMutex(&cover_mtx);
  if (!cover_req_pending)
  {
    OSUnlockMutex(&cover_mtx);
    return;
  }
  cover_req_pending = 0;
  id = cover_req_id;
  memcpy(dir, cover_req_dir, sizeof(dir));
  memcpy(rom, cover_req_rom, sizeof(rom));
  memcpy(path, cover_req_path, sizeof(path));
  OSUnlockMutex(&cover_mtx);

  s = path[0] ? cover_load_path(path) : cover_load_ram(dir, rom);

  OSLockMutex(&cover_mtx);
  if (cover_res_surf) SDL_FreeSurface(cover_res_surf);
  cover_res_surf = s;
  cover_res_id = id;
  cover_res_ready = 1;
  OSUnlockMutex(&cover_mtx);
}

static volatile int cover_quit;

static int cover_thread_main(int argc, void *argv)
{
  (void)argc; (void)argv;
  for (;;)
  {
    OSWaitSemaphore(&cover_go);
    if (cover_quit) break;
    cover_work();
    cover_prefetch_work();
  }
  return 0;
}

/* the thread ends before the app does (it may be reading the SD card) */
static void cover_thread_stop(void)
{
  int ret;
  if (cover_state != 1) return;
  cover_quit = 1;
  OSSignalSemaphore(&cover_go);
  OSJoinThread(&cover_thread_obj, &ret);
  MEMFreeToDefaultHeap(cover_stack);
  cover_stack = NULL;
  cover_ram_clear();
  if (cover_res_surf)
  {
    SDL_FreeSurface(cover_res_surf);
    cover_res_surf = NULL;
  }
  cover_state = -1;  /* no new thread: covers are then loaded in the menu */
}

static void cover_request(int id, const char *dir, const char *rom_name, const char *path)
{
  if (cover_state == 0)
  {
    int main_core = (int)OSGetCoreId(), core = (main_core == 2) ? 1 : 2;
    OSThreadAttributes affinity = (core == 1) ? OS_THREAD_ATTRIB_AFFINITY_CPU1 : OS_THREAD_ATTRIB_AFFINITY_CPU2;

    cover_state = -1;
    OSInitMutex(&cover_mtx);
    OSInitSemaphore(&cover_go, 0);
    cover_stack = (uint8_t *)MEMAllocFromDefaultHeapEx(COVER_STACK, 16);
    if (cover_stack && OSCreateThread(&cover_thread_obj, cover_thread_main, 0, NULL,
                                      cover_stack + COVER_STACK, COVER_STACK, 18, affinity))
    {
      OSResumeThread(&cover_thread_obj);
      cover_state = 1;
    }
    wiiu_log("covers: %s", (cover_state == 1) ? "loaded in a thread" : "no thread, loaded in the menu");
  }

  OSLockMutex(&cover_mtx);
  cover_req_id = id;
  cover_req_pending = 1;
  snprintf(cover_req_dir, sizeof(cover_req_dir), "%s", dir);
  snprintf(cover_req_rom, sizeof(cover_req_rom), "%s", rom_name);
  snprintf(cover_req_path, sizeof(cover_req_path), "%s", path);
  OSUnlockMutex(&cover_mtx);

  if (cover_state == 1)
    OSSignalSemaphore(&cover_go);
  else
    cover_work();
}

void gxCoverRequest(int id, const char *dir, const char *rom_name)
{
  cover_request(id, dir, rom_name, "");
}

void gxCoverRequestPath(int id, const char *path)
{
  cover_request(id, "", "", path);
}

/* 0: nothing new, 1: *tex is the cover of request *id, 2: request *id has no
   usable cover */
int gxCoverPoll(int *id, gx_texture **tex, int *w, int *h)
{
  SDL_Surface *s;
  int rid;

  if (cover_state == 0) return 0;
  OSLockMutex(&cover_mtx);
  if (!cover_res_ready)
  {
    OSUnlockMutex(&cover_mtx);
    return 0;
  }
  cover_res_ready = 0;
  s = cover_res_surf;
  cover_res_surf = NULL;
  rid = cover_res_id;
  OSUnlockMutex(&cover_mtx);

  *id = rid;
  if (!s) return 2;
  *w = s->w;
  *h = s->h;
  *tex = texture_from_surface(s);
  return (*tex) ? 1 : 2;
}

void gxTextureWritePNG(gx_texture *texture, FILE *png_file)
{
  (void)texture;
  (void)png_file;
}

/* rounded (disc label) texture: transparent outside the radius r and inside the hole */
void gxTextureRound(gx_texture *texture, int w, int h, float r, float hole)
{
  wiiu_tex *t = tex_of(texture);
  int x, y;
  float sx, sy;

  if (!t || !t->surf || !w || !h) return;

  sx = (float)w / t->surf->w;
  sy = (float)h / t->surf->h;

  SDL_LockSurface(t->surf);
  for (y = 0; y < t->surf->h; y++)
  {
    float dy = (y + 0.5f) * sy - h * 0.5f;
    u8 *row = (u8 *)t->surf->pixels + y * t->surf->pitch;
    for (x = 0; x < t->surf->w; x++)
    {
      float dx = (x + 0.5f) * sx - w * 0.5f;
      float d = sqrtf(dx * dx + dy * dy);
      float a = r - d + 0.5f;
      float b = d - hole + 0.5f;
      u8 *alpha = row + x * 4 + 3; /* RGBA32: alpha is the 4th byte */
      if (b < a) a = b;
      if (a >= 1.0f) continue;
      *alpha = (a <= 0.0f) ? 0 : (u8)(*alpha * a);
    }
  }
  SDL_UnlockSurface(t->surf);

  LOCK();
  if (t->tex) SDL_DestroyTexture(t->tex);
  t->tex = SDL_CreateTextureFromSurface(renderer, t->surf);
  if (t->tex)
  {
    SDL_SetTextureBlendMode(t->tex, SDL_BLENDMODE_BLEND);
    /* the menu art is drawn at x1.5 of its 640x480 size: smoothed, not as blocks */
    SDL_SetTextureScaleMode(t->tex, SDL_ScaleModeLinear);
  }
  UNLOCK();
}

void gxTextureClose(gx_texture **p_texture)
{
  gx_texture *texture = *p_texture;
  if (texture)
  {
    wiiu_tex *t = tex_of(texture);
    if (t)
    {
      LOCK();
      if (t->tex) SDL_DestroyTexture(t->tex);
      UNLOCK();
      if (t->surf) SDL_FreeSurface(t->surf);
      free(t);
    }
    free(texture);
    *p_texture = NULL;
  }
}

/****************************************************************************
 * Drawing (640x480 menu coordinates)
 *
 * Widescreen menu (WIIU_WIDE_MENU): the 640x480 screen of the Wii is drawn
 * at its own proportions in the middle of the 16:9 picture (854x480, x1.5),
 * and what covers its whole width (backgrounds, banners, dimming) is drawn
 * to the edges: tiles repeat, banners repeat one period of their grid.
 * The game picture keeps its own scaling (the whole 16:9 picture, as the
 * aspect settings of the emulator say).
 ****************************************************************************/

#ifndef WIIU_WIDE_MENU
#define WIIU_WIDE_MENU 1
#endif

#define MENU_FULL_W   854                     /* 1280 / 1.5 */
/* even, so that every edge falls on a whole screen pixel at x1.5 (pieces
   of banners that touch would show a gap or overlap otherwise) */
#define MENU_OX       106
#define BANNER_PERIOD 36                      /* the grid of the banners */
#define BANNER_EDGE   72                      /* their ends, with the corners of the frame */
#define TOP_BANNER_H     108                  /* the top banner (Banner_top.png) */
#define TOP_BANNER_SPLIT 396                  /* a grid line before its curve */

static int view_ox;      /* where the 640 wide Wii screen starts */
static int anchor_dx;    /* moves what is at a side of the Wii screen to that side of the picture */
static int view_w;       /* the whole width, in the same units */

static void set_menu_view(void)
{
#if WIIU_WIDE_MENU
  view_ox = MENU_OX;
  view_w = MENU_FULL_W;
  SDL_RenderSetScale(renderer, (float)SCREEN_H / 480.0f, (float)SCREEN_H / 480.0f);
#else
  view_ox = 0;
  view_w = 640;
  SDL_RenderSetScale(renderer, (float)SCREEN_W / 640.0f, (float)SCREEN_H / 480.0f);
#endif
}

static void set_game_view(void)
{
  anchor_dx = 0;
  view_ox = 0;
  view_w = 640;
  SDL_RenderSetScale(renderer, (float)SCREEN_W / 640.0f, (float)SCREEN_H / 480.0f);
}

/* menu position (0..1 across the screen) to the 640x480 Wii screen */
void wiiu_menu_point(float fx, float fy, float *x, float *y)
{
#if WIIU_WIDE_MENU
  *x = fx * ((float)SCREEN_W * 480.0f / (float)SCREEN_H) - MENU_OX;
#else
  *x = fx * 640.0f;
#endif
  *y = fy * 480.0f;
}

/* the side (-1 left, 0 centered, 1 right) what is drawn next belongs to */
void wiiu_set_anchor(int side)
{
  anchor_dx = side * view_ox;
}

int wiiu_anchor_dx(int side)
{
#if WIIU_WIDE_MENU
  return side * MENU_OX;
#else
  (void)side;
  return 0;
#endif
}

/* covers the whole width of the Wii screen */
#define FULL_WIDTH(x, w) (((x) <= 0) && ((x) + (w) >= 640))

void gxDrawRectangle(s32 x, s32 y, s32 w, s32 h, u8 alpha, GXColor color)
{
  SDL_Rect r = { x + view_ox + anchor_dx, y, w, h };
  if (FULL_WIDTH(x, w)) { r.x = 0; r.w = view_w; }
  LOCK();
  SDL_SetRenderDrawBlendMode(renderer, (alpha == 255) ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, alpha);
  SDL_RenderFillRect(renderer, &r);
  UNLOCK();
}

/* one piece [sx, sx+sw) of a banner (in 640 menu units) at x */
static void banner_piece(wiiu_tex *t, gx_texture *texture, int bw, int sx, int sw, int x, int y, int h)
{
  SDL_Rect src, dst;
  /* in pixels of the image, which are more than menu pixels with HD art */
  int iw = t->surf ? t->surf->w : texture->width;
  src.x = (sx * iw) / bw;
  src.w = ((sx + sw) * iw) / bw - src.x;
  src.y = 0;
  src.h = t->surf ? t->surf->h : texture->height;
  dst.x = x; dst.y = y; dst.w = sw; dst.h = h;
  if (src.w > 0) SDL_RenderCopy(renderer, t->tex, &src, &dst);
}

void gxDrawTexture(gx_texture *texture, s32 x, s32 y, s32 w, s32 h, u8 alpha)
{
  wiiu_tex *t = tex_of(texture);
  SDL_Rect r = { x + view_ox + anchor_dx, y, w, h };
  if (!t || !t->tex) return;
  LOCK();
  SDL_SetTextureAlphaMod(t->tex, alpha);

  if (view_ox && FULL_WIDTH(x, w) && (w == 640) && (texture->height == TOP_BANNER_H))
  {
    /* the top banner: its curve goes down to the logo, which is at the right
       of the picture (wiiu_set_anchor): the part from the curve on moves
       right with it, the part before it stays at the left, the grid of the
       flat part before the curve fills between them */
    int right_x = TOP_BANNER_SPLIT + 2 * MENU_OX;
    int end_x = view_w - BANNER_EDGE;
    int dx;

    banner_piece(t, texture, w, 0, TOP_BANNER_SPLIT, 0, r.y, r.h);
    for (dx = TOP_BANNER_SPLIT; dx < right_x; dx += BANNER_PERIOD)
    {
      int pw = (dx + BANNER_PERIOD > right_x) ? (right_x - dx) : BANNER_PERIOD;
      banner_piece(t, texture, w, TOP_BANNER_SPLIT - BANNER_PERIOD, pw, dx, r.y, r.h);
    }
    banner_piece(t, texture, w, TOP_BANNER_SPLIT, w - BANNER_EDGE - TOP_BANNER_SPLIT, right_x, r.y, r.h);
    for (dx = right_x + w - BANNER_EDGE - TOP_BANNER_SPLIT; dx < end_x; dx += BANNER_PERIOD)
    {
      int pw = (dx + BANNER_PERIOD > end_x) ? (end_x - dx) : BANNER_PERIOD;
      banner_piece(t, texture, w, w - BANNER_EDGE - BANNER_PERIOD, pw, dx, r.y, r.h);
    }
    banner_piece(t, texture, w, w - BANNER_EDGE, BANNER_EDGE, end_x, r.y, r.h);
  }
  else if (view_ox && FULL_WIDTH(x, w) && (w > 2 * BANNER_EDGE))
  {
    /* a banner across the screen: its middle in place, its ends (the
       corners of the frame) at the edges of the 16:9 picture, and periods
       of its grid, taken next to each end, between them */
    int mid_l = BANNER_EDGE;                                  /* grid line */
    int mid_r = ((w - BANNER_EDGE + BANNER_PERIOD - 1) / BANNER_PERIOD) * BANNER_PERIOD;
    int dx;

    banner_piece(t, texture, w, mid_l, mid_r - mid_l, r.x + mid_l, r.y, r.h);

    /* the pieces touch without overlapping: the shadows are translucent,
       drawn twice they would show darker */
    for (dx = r.x + mid_l - BANNER_PERIOD; dx + BANNER_PERIOD > BANNER_EDGE; dx -= BANNER_PERIOD)
    {
      int cut = (dx < BANNER_EDGE) ? (BANNER_EDGE - dx) : 0;
      banner_piece(t, texture, w, mid_l + cut, BANNER_PERIOD - cut, dx + cut, r.y, r.h);
    }
    banner_piece(t, texture, w, 0, BANNER_EDGE, 0, r.y, r.h);

    for (dx = r.x + mid_r; dx < view_w - BANNER_EDGE; dx += BANNER_PERIOD)
    {
      int pw = BANNER_PERIOD;
      if (dx + pw > view_w - BANNER_EDGE) pw = view_w - BANNER_EDGE - dx;
      banner_piece(t, texture, w, mid_r - BANNER_PERIOD, pw, dx, r.y, r.h);
    }
    banner_piece(t, texture, w, w - BANNER_EDGE, BANNER_EDGE, view_w - BANNER_EDGE, r.y, r.h);
  }
  else
  {
    SDL_RenderCopy(renderer, t->tex, NULL, &r);
  }
  UNLOCK();
}

void gxDrawTextureRotate(gx_texture *texture, s32 x, s32 y, s32 w, s32 h, f32 angle, u8 alpha)
{
  wiiu_tex *t = tex_of(texture);
  SDL_Rect r = { x + view_ox + anchor_dx, y, w, h };
  if (!t || !t->tex) return;
  LOCK();
  SDL_SetTextureAlphaMod(t->tex, alpha);
  SDL_RenderCopyEx(renderer, t->tex, NULL, &r, angle, NULL, SDL_FLIP_NONE);
  UNLOCK();
}

void gxDrawTextureRepeat(gx_texture *texture, s32 x, s32 y, s32 w, s32 h, u8 alpha)
{
  wiiu_tex *t = tex_of(texture);
  int tx, ty, x0, w0;
  if (!t || !t->tex || !texture->width || !texture->height) return;

  /* tiles across the screen go to the edges, in step with the Wii screen */
  x0 = x + view_ox;
  w0 = w;
  if (FULL_WIDTH(x, w) && view_ox)
  {
    int n = (view_ox + texture->width - 1) / texture->width;
    x0 -= n * texture->width;
    w0 = view_w - x0;
  }

  LOCK();
  SDL_SetTextureAlphaMod(t->tex, alpha);
  for (ty = 0; ty < h; ty += texture->height)
  {
    for (tx = 0; tx < w0; tx += texture->width)
    {
      int sc = t->scale ? t->scale : 1;
      SDL_Rect src = { 0, 0, texture->width * sc, texture->height * sc };
      SDL_Rect dst = { x0 + tx, y + ty, texture->width, texture->height };
      if (tx + dst.w > w0) { dst.w = w0 - tx; src.w = dst.w * sc; }
      if (ty + dst.h > h) { dst.h = h - ty; src.h = dst.h * sc; }
      SDL_RenderCopy(renderer, t->tex, &src, &dst);
    }
  }
  UNLOCK();
}

/****************************************************************************
 * Back from the config menu of Aroma (WiiUPluginLoaderBackend)
 *
 * That menu opens inside GX2SwapScanBuffers, so inside SDL_RenderPresent:
 * the picture is shown again only once it is closed. It draws with OSScreen
 * and, when it closes, puts back only part of the display set-up. In the
 * menus of the app (swap interval 0: they keep their own pace) the picture
 * then came out scrambled until HOME (while playing, swap interval 1, it
 * did not). SDL has the same trouble when the app gets the foreground back
 * and sets the swap interval 0 again then; here the scan buffers that SDL
 * set (kept by the wrappers: -Wl,--wrap in Makefile.wiiu) and the swap
 * interval are set again when showing a picture took that long.
 ****************************************************************************/

#include <gx2/display.h>
#include <gx2/swap.h>
#include <gx2/event.h>

extern void __real_GX2SetTVBuffer(void *buffer, uint32_t size, GX2TVRenderMode mode,
                                  GX2SurfaceFormat format, GX2BufferingMode buffering);
extern void __real_GX2SetDRCBuffer(void *buffer, uint32_t size, GX2DrcRenderMode mode,
                                   GX2SurfaceFormat format, GX2BufferingMode buffering);

static struct
{
  int set;
  void *buffer;
  uint32_t size;
  int mode, format, buffering;
} scan_tv, scan_drc;

void __wrap_GX2SetTVBuffer(void *buffer, uint32_t size, GX2TVRenderMode mode,
                           GX2SurfaceFormat format, GX2BufferingMode buffering)
{
  scan_tv.set = 1;
  scan_tv.buffer = buffer;
  scan_tv.size = size;
  scan_tv.mode = mode;
  scan_tv.format = format;
  scan_tv.buffering = buffering;
  __real_GX2SetTVBuffer(buffer, size, mode, format, buffering);
}

void __wrap_GX2SetDRCBuffer(void *buffer, uint32_t size, GX2DrcRenderMode mode,
                            GX2SurfaceFormat format, GX2BufferingMode buffering)
{
  scan_drc.set = 1;
  scan_drc.buffer = buffer;
  scan_drc.size = size;
  scan_drc.mode = mode;
  scan_drc.format = format;
  scan_drc.buffering = buffering;
  __real_GX2SetDRCBuffer(buffer, size, mode, format, buffering);
}

/* the picture is shown; when that took long (a menu was open in it), the
   display is set up again for the next ones */
static void present(void)
{
  uint64_t start = wiiu_time_us();

  SDL_RenderPresent(renderer);
  if ((wiiu_time_us() - start) > 250000)
  {
    GX2DrawDone();
    if (scan_tv.set)
      __real_GX2SetTVBuffer(scan_tv.buffer, scan_tv.size, (GX2TVRenderMode)scan_tv.mode,
                            (GX2SurfaceFormat)scan_tv.format, (GX2BufferingMode)scan_tv.buffering);
    if (scan_drc.set)
      __real_GX2SetDRCBuffer(scan_drc.buffer, scan_drc.size, (GX2DrcRenderMode)scan_drc.mode,
                             (GX2SurfaceFormat)scan_drc.format, (GX2BufferingMode)scan_drc.buffering);
    /* as SDL does when it gets the foreground back */
    GX2SetSwapInterval(GX2GetSwapInterval());
  }
}

void gxClearScreen(GXColor color)
{
  gxDrawRectangle(0, 0, vmode->fbWidth, vmode->efbHeight, 255, color);
}

/* the menus draw a frame, then show it: 60 Hz, as the Wii video */
void gxSetScreen(void)
{
  /* menus: the sound output is closed while nothing plays (wiiu_asnd.c) */
  extern void wiiu_asnd_idle(void);
  wiiu_asnd_idle();
  VIDEO_WaitVSync();
  LOCK();
  present();
  UNLOCK();
  pump_events();
  gx_input_UpdateMenu();

  /* RetroAchievements: the answers of the server while in the menus */
  cheevos_idle();
}

/****************************************************************************
 * Software keyboard of the Wii U (SDL draws it when the picture is shown,
 * and gets the controllers from wiiu_wpad_scan and wiiu_drc_scan)
 ****************************************************************************/

static int keyboard_buttons_held(void)
{
  int chan;
  if (wiiu_drc()->connected && wiiu_drc()->held)
    return 1;
  for (chan = 0; chan < 4; chan++)
    if (wiiu_wpad(chan)->connected && wiiu_wpad(chan)->held)
      return 1;
  return 0;
}

static void keyboard_frame(void (*redraw)(void))
{
  wiiu_wpad_scan();
  wiiu_drc_scan();
  if (redraw)
    redraw();
  else
    gxClearScreen((GXColor)BLACK);
  VIDEO_WaitVSync();
  LOCK();
  SDL_RenderPresent(renderer);
  UNLOCK();
}

/* frames until the keyboard is gone (its closing animation), 2 s at most */
static void keyboard_wait_hidden(void (*redraw)(void))
{
  int i;
  for (i = 0; (i < 120) && SDL_IsScreenKeyboardShown(window); i++)
  {
    keyboard_frame(redraw);
    /* the keyboard moves on in the events of SDL (WIIU_SWKBD_Calc) */
    SDL_PumpEvents();
  }
}

int wiiu_keyboard(const char *hint, const char *initial, int password, char *out, int size,
                  void (*redraw)(void))
{
  SDL_Event ev;
  int len = 0, done = -1, wait, shown = 0, frames = 0;

  if (!out || (size <= 0))
    return 0;
  out[0] = 0;

  /* the end of the typing comes as a window manager event */
  SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
  SDL_EventState(SDL_TEXTINPUT, SDL_ENABLE);
  pump_events();

  /* a keyboard closed just before (the user name, then the password) is
     still going away: the system does not open another one until it is
     gone, and the typing would wait for it for ever */
  keyboard_wait_hidden(redraw);

  SDL_WiiUSetSWKBDShowWordSuggestions(SDL_FALSE);
  SDL_WiiUSetSWKBDHintText(hint);
  SDL_WiiUSetSWKBDInitialText(initial);
  if (password)
    SDL_WiiUSetSWKBDPasswordMode(SDL_WIIU_SWKBD_PASSWORD_MODE_FADE);
  SDL_StartTextInput();

  while (done < 0)
  {
    keyboard_frame(redraw);

    /* the keyboard never came, or went away without OK nor Cancel: as
       cancelled, the menu does not stay waiting for it */
    if (SDL_IsScreenKeyboardShown(window))
      shown = 1;
    else if (shown || (++frames > 120))
      break;

    while (SDL_PollEvent(&ev))
    {
      switch (ev.type)
      {
        case SDL_QUIT:
          shutdown();
          SDL_Quit();
          exit(0);

        case SDL_TEXTINPUT:
        {
          /* the text comes in pieces, between OK_START and OK_FINISH */
          int n = (int)strlen(ev.text.text);
          if (len + n < size)
          {
            memcpy(out + len, ev.text.text, n);
            len += n;
            out[len] = 0;
          }
          break;
        }

        case SDL_SYSWMEVENT:
          if (ev.syswm.msg && (ev.syswm.msg->subsystem == SDL_SYSWM_WIIU))
          {
            unsigned event = ev.syswm.msg->msg.wiiu.event;
            if (event == SDL_WIIU_SYSWM_SWKBD_OK_START_EVENT)
            {
              len = 0;
              out[0] = 0;
            }
            else if (event == SDL_WIIU_SYSWM_SWKBD_OK_FINISH_EVENT)
              done = 1;
            else if (event == SDL_WIIU_SYSWM_SWKBD_CANCEL_EVENT)
              done = 0;
          }
          break;
      }
    }
  }

  SDL_StopTextInput();
  /* gone before the next one (or the menu) */
  keyboard_wait_hidden(redraw);
  SDL_EventState(SDL_SYSWMEVENT, SDL_DISABLE);
  if (done < 0)
    done = 0;

  /* the button that closed the keyboard (A, B) must not act in the menu:
     wait for it to be released (one second at most) */
  for (wait = 0; (wait < 60) && keyboard_buttons_held(); wait++)
    keyboard_frame(redraw);

  if (!done)
    out[0] = 0;
  return done;
}

/****************************************************************************
 * Game picture
 ****************************************************************************/

/* Same scaling as gxSetAspectRatio of the Wii port: xscale is half the
   width in Wii video pixels (640), yscale a quarter of the height (480) */
static void aspect_ratio(int *xscale, int *yscale)
{
  *yscale = (vp.h + (2 * vp.y)) / 2;

  if (config.aspect)
  {
    if (vdp_pal && (!gc_pal || config.render))
      *yscale = *yscale * VI_MAX_HEIGHT_NTSC / VI_MAX_HEIGHT_PAL;
    else if (!vdp_pal && gc_pal && !config.render)
      *yscale = *yscale * VI_MAX_HEIGHT_PAL / VI_MAX_HEIGHT_NTSC;

    if ((config.overscan & 2) && !pico32x_active)
    {
      if (vp.h40)
        *xscale = (system_clock == MCLOCK_NTSC) ? 350 : 354;
      else
        *xscale = (system_clock == MCLOCK_NTSC) ? 357 : 361;
    }
    else
    {
      if ((system_hw == SYSTEM_GG) && !config.gg_extra)
        *xscale = 202;
      else
        *xscale = (system_clock == MCLOCK_NTSC) ? 322 : 325;
    }

    /* the Wii U picture is always 16:9: ORIGINAL keeps the game at 4:3 */
    *xscale = (*xscale * 3) / 4;

    /* widescreen (Genesis Plus GX Wide): the extra columns on each side of
       a 40-cell picture make it wider, with the same pixel shape; 10 columns
       fill about 16:9 */
    if (vp.h40 && config.h40_extra_columns && !pico32x_active)
      *xscale = (*xscale * (320 + config.h40_extra_columns * 8)) / 320;

    /* 32X: the picture has no border lines (224 or 240 lines), so it would
       leave black bands above and below; as on a TV and in RetroArch it fills
       the 4:3 (480 units), like the Mega Drive with its border */
    if (pico32x_active && (config.aspect == 1))
      *yscale = 120;

    /* PIXEL PERFECT (the ORIGINAL 16:9 setting of the Wii): every pixel of
       the game the same whole number of pixels of the 1280x720 screen. In
       640x480 units, a screen pixel is 1/2 across and 2/3 down; xscale and
       yscale are half the width and a quarter of the height. */
    if (config.aspect == 2)
    {
      int w = vwidth, h = vheight, n;
      if ((w <= 0) || (h <= 0))
      {
        w = vp.w + 2 * vp.x;
        h = vp.h + 2 * vp.y;
      }
      n = SCREEN_W / w;
      if (SCREEN_H / h < n) n = SCREEN_H / h;
      if (n < 1) n = 1;
      *xscale = (w * n) / 4;
      *yscale = (h * n) / 6;
    }
  }
  else
  {
    *xscale = vp.w + (2 * vp.x);

    if (!(vp.h40) && !pico32x_active)
      *xscale = (*xscale * 320) / 256;

    if ((system_hw == SYSTEM_GG) && !config.gg_extra)
    {
      if (!(config.overscan & 1)) *yscale = 112;
      if (!(config.overscan & 2)) *xscale = 320;
    }

    if (gc_pal && !config.render)
      *yscale = *yscale * VI_MAX_HEIGHT_PAL / VI_MAX_HEIGHT_NTSC;

    *xscale += config.xscale;
    *yscale += config.yscale;
  }
}

/* where the game picture is drawn, in menu coordinates */
static SDL_Rect game_rect(void)
{
  SDL_Rect r;
  int xscale, yscale;
  aspect_ratio(&xscale, &yscale);
  r.w = xscale * 2;
  r.h = yscale * 4;
  r.x = 320 + config.xshift - xscale;
  r.y = 240 + config.yshift - yscale * 2;
  return r;
}

/* Gamma Correction of the video menu (VI hardware on the Wii): a table of
   the 65536 RGB565 colors, made again when the setting changes */
static u16 *gamma_lut;
static float gamma_lut_value = 1.0f;

static int gamma_update(void)
{
  float g = config.gamma;
  if ((g > 0.99f) && (g < 1.01f))
    return 0;
  if (!gamma_lut)
  {
    gamma_lut = (u16 *)malloc(65536 * sizeof(u16));
    if (!gamma_lut) return 0;
    gamma_lut_value = 0.0f;
  }
  if (g != gamma_lut_value)
  {
    u8 c5[32], c6[64];
    int i;
    for (i = 0; i < 32; i++) c5[i] = (u8)(powf(i / 31.0f, 1.0f / g) * 31.0f + 0.5f);
    for (i = 0; i < 64; i++) c6[i] = (u8)(powf(i / 63.0f, 1.0f / g) * 63.0f + 0.5f);
    for (i = 0; i < 65536; i++)
      gamma_lut[i] = (c5[i >> 11] << 11) | (c6[(i >> 5) & 63] << 5) | c5[i & 31];
    gamma_lut_value = g;
  }
  return 1;
}

/* the bitmap, from its 4x4 tiles of RGB565 pixels to lines */
static void untile(void)
{
  int x, y, tiles = vwidth >> 2;
  const u16 *in = (const u16 *)bitmap.data;
  for (y = 0; y < vheight; y++)
  {
    u16 *out = untiled + y * vwidth;
    const u16 *row = in + ((y >> 2) * tiles * 16) + ((y & 3) << 2);
    for (x = 0; x < tiles; x++)
    {
      out[0] = row[0];
      out[1] = row[1];
      out[2] = row[2];
      out[3] = row[3];
      out += 4;
      row += 16;
    }
  }

  if (gamma_update())
  {
    u16 *p = untiled;
    int n = vwidth * vheight;
    while (n--)
    {
      *p = gamma_lut[*p];
      p++;
    }
  }
}

/* the texture of the game picture: RGB565 as the bitmap if the renderer
   takes it, else 32 bits (converted when the picture is copied) */
static Uint32 screen_fmt;
static u32 *screen_conv;

static void screen_format(void)
{
  SDL_RendererInfo info;
  Uint32 want[] = { SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_ARGB8888, SDL_PIXELFORMAT_ABGR8888, SDL_PIXELFORMAT_RGBA8888, SDL_PIXELFORMAT_BGRA8888 };
  unsigned i, j;

  if (screen_fmt) return;
  screen_fmt = SDL_PIXELFORMAT_ARGB8888;
  if (SDL_GetRendererInfo(renderer, &info) == 0)
  {
    wiiu_log("renderer %s, %d texture formats", info.name, (int)info.num_texture_formats);
    for (i = 0; i < sizeof(want) / sizeof(want[0]); i++)
    {
      for (j = 0; j < info.num_texture_formats; j++)
      {
        if (info.texture_formats[j] == want[i])
        {
          screen_fmt = want[i];
          wiiu_log("game texture format: %s", SDL_GetPixelFormatName(screen_fmt));
          return;
        }
      }
    }
  }
  wiiu_log("game texture format: no match, %s", SDL_GetPixelFormatName(screen_fmt));
}

/* the picture (RGB565, untiled) to the texture */
static void screen_upload(void)
{
  int n = vwidth * vheight, i;

  if (screen_fmt == SDL_PIXELFORMAT_RGB565)
  {
    SDL_UpdateTexture(screen_tex, NULL, untiled, vwidth * 2);
    return;
  }
  if (!screen_conv)
    screen_conv = (u32 *)malloc(MAX_VWIDTH * 576 * sizeof(u32));
  if (!screen_conv) return;

  for (i = 0; i < n; i++)
  {
    u32 c = untiled[i];
    u32 r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    switch (screen_fmt)
    {
      case SDL_PIXELFORMAT_ABGR8888: screen_conv[i] = 0xff000000 | (b << 16) | (g << 8) | r; break;
      case SDL_PIXELFORMAT_RGBA8888: screen_conv[i] = (r << 24) | (g << 16) | (b << 8) | 0xff; break;
      case SDL_PIXELFORMAT_BGRA8888: screen_conv[i] = (b << 24) | (g << 16) | (r << 8) | 0xff; break;
      default:                       screen_conv[i] = 0xff000000 | (r << 16) | (g << 8) | b; break;
    }
  }
  SDL_UpdateTexture(screen_tex, NULL, screen_conv, vwidth * 4);
}

/* config.bilinear on the Wii U: OFF (sharp pixels), ON (smooth), SHARP (whole
   number enlargement, then smoothed: every pixel the same, not too soft) */
#define FILTER_BILINEAR 1
#define FILTER_SHARP    2

static void screen_texture(void)
{
  screen_format();
  if (screen_tex && (screen_w == vwidth) && (screen_h == vheight))
  {
    SDL_SetTextureScaleMode(screen_tex, (config.bilinear == FILTER_BILINEAR) ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    return;
  }
  if (screen_tex) SDL_DestroyTexture(screen_tex);
  screen_tex = SDL_CreateTexture(renderer, screen_fmt, SDL_TEXTUREACCESS_STREAMING, vwidth, vheight);
  screen_w = vwidth;
  screen_h = vheight;
  wiiu_log("game texture %dx%d: %s", vwidth, vheight, screen_tex ? "ok" : SDL_GetError());
  if (screen_tex)
  {
    SDL_SetTextureBlendMode(screen_tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(screen_tex, (config.bilinear == FILTER_BILINEAR) ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
  }
}

/****************************************************************************
 * Auto crop, bezels and sharp scaling: the rules of gx_video.c of the Wii
 * port (autocrop.c and bezel.c are the same), drawn with SDL2.
 ****************************************************************************/

#define LEFT_BLANK_FRAMES 10
#define BEZEL_FOLDER      DEFAULT_PATH "/bezels"
#define SHARP_MAX         2048

static autocrop_state autocrop;
static int autocrop_mode = AUTOCROP_OFF;
static int crop_border[AUTOCROP_SIDES];
static int left_blank_frames;

static bezel_image bezel;
static SDL_Texture *bezel_tex;
static char bezel_path[MAXPATHLEN];               /* the file tried last */
static const char *bezel_places[] = { "", "sd:" }; /* default device first */

static SDL_Texture *sharp_tex;
static int sharp_tex_w, sharp_tex_h;

/* the visible part of the frame (0..1) and where it was drawn last, in the
   640x480 units of the game picture */
static f32 tex_u0 = 0.0f, tex_u1 = 1.0f, tex_v0 = 0.0f, tex_v1 = 1.0f;
static f32 pic_x = 0.0f, pic_y = 0.0f, pic_w = 640.0f, pic_h = 480.0f;

static int crop_scale(void)
{
  return (config.render && interlaced) ? 2 : 1;
}

/* The borders Genesis Plus GX draws around the picture (see gx_video.c) */
static void crop_border_get(int border[AUTOCROP_SIDES])
{
  int x = 0, y = 0, left = 0;
  int source = bitmap.viewport.w + 2 * bitmap.viewport.x;

  memset(border, 0, sizeof(int) * AUTOCROP_SIDES);
  if (pico32x_active || (source <= 0))
  {
    left_blank_frames = 0;
    return;
  }

  if (bitmap.viewport.x > 0) x = bitmap.viewport.x;
  if (bitmap.viewport.y > 0) y = bitmap.viewport.y;
  border[AUTOCROP_TOP] = border[AUTOCROP_BOTTOM] = y;

  if ((system_hw == SYSTEM_GG) && !config.gg_extra)
  {
    if (bitmap.viewport.x > 0)
      x += 48;
    if ((bitmap.viewport.y > 0) && (bitmap.viewport.h > 144))
    {
      border[AUTOCROP_TOP] += (bitmap.viewport.h - 144) / 2;
      border[AUTOCROP_BOTTOM] += bitmap.viewport.h - 144 - (bitmap.viewport.h - 144) / 2;
    }
    left_blank_frames = 0;
  }
  else if ((reg[0] & 0x20) && (system_hw >= SYSTEM_MARKIII))
  {
    if (left_blank_frames < LEFT_BLANK_FRAMES)
      left_blank_frames++;
    if (left_blank_frames >= LEFT_BLANK_FRAMES)
      left = 8;
  }
  else
  {
    left_blank_frames = 0;
  }

  border[AUTOCROP_LEFT] = ((x + left) * (int)vwidth) / source;
  border[AUTOCROP_RIGHT] = (x * (int)vwidth) / source;
}

/* once a frame, before it is drawn. On the Wii U the Auto Crop cuts exactly
   the borders around the game picture (the overscan borders, the blank
   column of the Master System, the Game Gear screen) and nothing inside it:
   the frame is not measured for black bars, so what the game draws is always
   shown. */
static void crop_update(void)
{
  if (config.autocrop != autocrop_mode)
  {
    autocrop_mode = config.autocrop;
    autocrop_reset_tracking(&autocrop);
  }
  if (autocrop_mode != AUTOCROP_OFF)
  {
    int border[AUTOCROP_SIDES];
    crop_border_get(border);
    if (memcmp(border, crop_border, sizeof(crop_border)))
    {
      memcpy(crop_border, border, sizeof(crop_border));
      autocrop_reset_tracking(&autocrop);
    }
  }
}

void gx_video_AutoCropReset(void)
{
  autocrop_reset_tracking(&autocrop);
}

/* The learned layouts are kept next to the game's backup RAM, as <game>.autocrop */
void gx_video_AutoCropLoad(void)
{
  char filename[MAXPATHLEN];
  autocrop_reset(&autocrop);
  autocrop_mode = config.autocrop;
  memset(crop_border, 0, sizeof(crop_border));
  left_blank_frames = 0;
  if (rom_filename[0])
  {
    snprintf(filename, sizeof(filename), "%s/saves/%s.autocrop", SAVES_BASE, rom_filename);
    autocrop_load_layouts(&autocrop, filename);
  }
}

void gx_video_AutoCropSave(void)
{
  char filename[MAXPATHLEN];
  if (autocrop.layouts_changed && rom_filename[0])
  {
    snprintf(filename, sizeof(filename), "%s/saves/%s.autocrop", SAVES_BASE, rom_filename);
    autocrop_save_layouts(&autocrop, filename);
  }
}

/* Bezels: a PNG of /genplusultimate/bezels (or the built-in one) over the
   whole picture; the game fills its transparent window, or is in front of
   it at its usual size when it has none. */
static int bezel_find(const char *name, char *path)
{
  struct stat st;
  unsigned int i;
  for (i = 0; i < sizeof(bezel_places) / sizeof(bezel_places[0]); i++)
  {
    snprintf(path, MAXPATHLEN, "%s%s/%s", bezel_places[i], BEZEL_FOLDER, name);
    if ((stat(path, &st) == 0) && !S_ISDIR(st.st_mode))
      return 1;
  }
  path[0] = 0;
  return 0;
}

static int bezel_file(char *path)
{
  char name[256 + 8];
  path[0] = 0;
  if (!config.bezel[0])
    return 0;
  /* Widescreen Hack: the wider picture goes past the hole of the bezel, so
     a Mega Drive or Sega CD game has no bezel while it is on */
  if (config.h40_extra_columns && (system_hw & SYSTEM_MD) && (system_hw != SYSTEM_PBC) && !pico32x_active)
    return 0;
  if (!strcmp(config.bezel, BEZEL_DEFAULT))
  {
    strcpy(path, BEZEL_DEFAULT);
    return 1;
  }
  if (strcmp(config.bezel, BEZEL_AUTO))
    return bezel_find(config.bezel, path);
  if (rom_filename[0])
  {
    snprintf(name, sizeof(name), "%s.png", rom_filename);
    if (bezel_find(name, path))
      return 1;
  }
  if (bezel_find("default.png", path))
    return 1;
  strcpy(path, BEZEL_DEFAULT);
  return 1;
}

/* bezel.c reads its PNGs with this (the decoder of the menu textures):
   RGBA, 8 bits, rows one after the other, malloc'd */
int wiiu_png_rgba(const char *path, const void *data, unsigned int size,
                  unsigned char **pixels, int *w, int *h)
{
  SDL_Surface *src, *rgba;
  int y;

  *pixels = NULL;
  src = path ? IMG_Load(path) : IMG_Load_RW(SDL_RWFromConstMem(data, (int)size), 1);
  if (!src)
  {
    wiiu_log("bezel PNG: %s", IMG_GetError());
    return 0;
  }
  rgba = SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_RGBA32, 0);
  SDL_FreeSurface(src);
  if (!rgba) return 0;

  *pixels = (unsigned char *)malloc((size_t)rgba->w * rgba->h * 4);
  if (*pixels)
  {
    for (y = 0; y < rgba->h; y++)
      memcpy(*pixels + (size_t)y * rgba->w * 4, (u8 *)rgba->pixels + y * rgba->pitch, rgba->w * 4);
    *w = rgba->w;
    *h = rgba->h;
  }
  SDL_FreeSurface(rgba);
  return *pixels != NULL;
}

/* the bezel texture of bezel.c (GX RGBA8: 4x4 tiles of AR then GB) to SDL */
static SDL_Texture *bezel_texture(const bezel_image *b)
{
  SDL_Surface *s;
  SDL_Texture *t;
  int x, y, tiles = b->tex_width >> 2;
  if (!b->texture || (b->width <= 0) || (b->height <= 0))
    return NULL;
  s = SDL_CreateRGBSurfaceWithFormat(0, b->width, b->height, 32, SDL_PIXELFORMAT_RGBA32);
  if (!s) return NULL;
  for (y = 0; y < b->height; y++)
  {
    u8 *row = (u8 *)s->pixels + y * s->pitch;
    for (x = 0; x < b->width; x++)
    {
      const u8 *tile = (const u8 *)b->texture + (((y >> 2) * tiles + (x >> 2)) << 6);
      int p = (((y & 3) << 2) | (x & 3)) << 1;
      row[x * 4 + 0] = tile[p + 1];
      row[x * 4 + 1] = tile[32 + p];
      row[x * 4 + 2] = tile[32 + p + 1];
      row[x * 4 + 3] = tile[p];
    }
  }
  t = SDL_CreateTextureFromSurface(renderer, s);
  SDL_FreeSurface(s);
  if (t)
  {
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
  }
  return t;
}

static void bezel_update(void)
{
  char path[MAXPATHLEN];
  int ok;
  if (!bezel_file(path))
  {
    if (bezel_tex) SDL_DestroyTexture(bezel_tex);
    bezel_tex = NULL;
    bezel_free(&bezel);
    bezel_path[0] = 0;
    return;
  }
  if (!strcmp(path, bezel_path))
    return; /* loaded already (or not a PNG) */

  snprintf(bezel_path, sizeof(bezel_path), "%s", path);
  if (bezel_tex) SDL_DestroyTexture(bezel_tex);
  bezel_tex = NULL;
  wiiu_log("bezel load %s", path);
  ok = !strcmp(path, BEZEL_DEFAULT) ?
       bezel_load_memory(&bezel, Bezel_default_png, Bezel_default_png_size, 640, 480) :
       bezel_load(&bezel, path, 640, 480);
  wiiu_log("bezel loaded: %d", ok);
  if (ok)
  {
    LOCK();
    bezel_tex = bezel_texture(&bezel);
    UNLOCK();
    wiiu_log("bezel texture: %s", bezel_tex ? "ok" : SDL_GetError());
  }
}

int gx_video_BezelList(char (*names)[BEZEL_NAME_MAX], int max)
{
  char dir[MAXPATHLEN];
  unsigned int i;
  int count = 0;
  for (i = 0; i < sizeof(bezel_places) / sizeof(bezel_places[0]); i++)
  {
    snprintf(dir, sizeof(dir), "%s%s", bezel_places[i], BEZEL_FOLDER);
    count = bezel_list(dir, names, count, max);
  }
  return count;
}

/* Sharp scaling (no bilinear filter, picture cropped or in a bezel): the
   crop enlarged by whole numbers with nearest sampling, then smoothed to its
   size, so that every pixel looks the same */
static int sharp_copy(const SDL_Rect *src, const SDL_Rect *dst)
{
  int nx, ny;
  SDL_Rect big;
  if (!SDL_RenderTargetSupported(renderer) || (src->w <= 0) || (src->h <= 0))
    return 0;
  nx = (int)ceilf((f32)dst->w / src->w - 0.01f);
  ny = (int)ceilf((f32)dst->h / src->h - 0.01f);
  if (nx < 1) nx = 1;
  if (ny < 1) ny = 1;
  while ((nx > 1) && (src->w * nx > SHARP_MAX)) nx--;
  while ((ny > 1) && (src->h * ny > SHARP_MAX)) ny--;
  if ((src->w * nx == dst->w) && (src->h * ny == dst->h))
    return 0; /* already even */

  big.x = 0; big.y = 0; big.w = src->w * nx; big.h = src->h * ny;
  if (!sharp_tex || (sharp_tex_w < big.w) || (sharp_tex_h < big.h))
  {
    if (sharp_tex) SDL_DestroyTexture(sharp_tex);
    sharp_tex_w = (big.w > 1024) ? SHARP_MAX : 1024;
    sharp_tex_h = (big.h > 1024) ? SHARP_MAX : 1024;
    sharp_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, sharp_tex_w, sharp_tex_h);
    if (!sharp_tex) return 0;
    SDL_SetTextureScaleMode(sharp_tex, SDL_ScaleModeLinear);
  }

  SDL_SetRenderTarget(renderer, sharp_tex);
  SDL_SetTextureScaleMode(screen_tex, SDL_ScaleModeNearest);
  SDL_SetTextureAlphaMod(screen_tex, 255);
  SDL_RenderCopy(renderer, screen_tex, src, &big);
  SDL_SetRenderTarget(renderer, NULL);
  SDL_RenderSetScale(renderer, 1.0f, 1.0f);
  SDL_RenderCopy(renderer, sharp_tex, &big, dst);
  return 1;
}

/* Scanlines (Video > Scanlines): a dark line between two lines of the game,
   drawn over the picture. The pattern has two rows per line of the game,
   clear then dark, stretched smoothly over the picture: a line of the game
   is a number of screen lines that is not whole (240 lines on 1080 is 4.5),
   and hard lines would then be of uneven sizes. */
#define SCAN_TEX_W 8
static SDL_Texture *scan_tex;
static int scan_lines;

static void draw_scanlines(int lines, const SDL_Rect *dst, u8 alpha)
{
  if ((lines <= 0) || (dst->w <= 0) || (dst->h <= 0)) return;

  if (!scan_tex || (scan_lines != lines))
  {
    Uint32 *px = malloc(SCAN_TEX_W * lines * 2 * sizeof(Uint32));
    int x, y;
    if (scan_tex) SDL_DestroyTexture(scan_tex);
    scan_tex = NULL;
    if (!px) return;
    scan_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, SCAN_TEX_W, lines * 2);
    if (!scan_tex)
    {
      free(px);
      return;
    }
    for (y = 0; y < lines * 2; y++)
      for (x = 0; x < SCAN_TEX_W; x++)
        px[y * SCAN_TEX_W + x] = (y & 1) ? 0xFF000000 : 0x00000000;
    SDL_UpdateTexture(scan_tex, NULL, px, SCAN_TEX_W * sizeof(Uint32));
    free(px);
    SDL_SetTextureBlendMode(scan_tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(scan_tex, SDL_ScaleModeLinear);
    scan_lines = lines;
  }

  /* 25%, 50%, 75% */
  SDL_SetTextureAlphaMod(scan_tex, (Uint8)((config.scanlines * 64 * alpha) / 255));
  SDL_RenderCopy(renderer, scan_tex, NULL, dst);
}

static void draw_game(u8 alpha)
{
  const f32 sx = (f32)SCREEN_W / 640.0f, sy = (f32)SCREEN_H / 480.0f;
  SDL_Rect area, src, dst;
  f32 xsize = 1.0f, ysize = 1.0f, cx, cy, dw, dh;
  int hole, cropped, sharp;

  /* PIXEL PERFECT: whole numbers of screen pixels, so no Auto Crop scaling
     and no smoothing */
  const int perfect = (config.aspect == 2);
  const int ac = perfect ? AUTOCROP_OFF : autocrop_mode;

  if (!screen_tex || !screen_ready) return;

  hole = bezel_tex && bezel.hole_w;
  area = game_rect();
  if (hole)
  {
    area.x = bezel.hole_x; area.y = bezel.hole_y;
    area.w = bezel.hole_w; area.h = bezel.hole_h;
  }
  if (bezel_tex || (area.w < 640) || (area.h < 480) || (ac != AUTOCROP_OFF))
    gxDrawRectangle(0, 0, 640, 480, 255, (GXColor)BLACK);

  /* visible part of the frame and its size (auto crop) */
  tex_u0 = tex_v0 = 0.0f;
  tex_u1 = tex_v1 = 1.0f;
  if ((ac != AUTOCROP_OFF) && (area.w > 0) && (area.h > 0))
  {
    f32 xroom = hole ? 1.0f : 640.0f / area.w;
    f32 yroom = hole ? 1.0f : 480.0f / area.h;
    autocrop_view_border(&autocrop, ac, vwidth, vheight / crop_scale(), crop_border, xroom, yroom,
                         &tex_u0, &tex_u1, &tex_v0, &tex_v1, &xsize, &ysize);
  }
  cropped = !((tex_u0 == 0.0f) && (tex_u1 == 1.0f) && (tex_v0 == 0.0f) && (tex_v1 == 1.0f));

  src.x = (int)(tex_u0 * vwidth + 0.5f);
  src.y = (int)(tex_v0 * vheight + 0.5f);
  src.w = (int)(tex_u1 * vwidth + 0.5f) - src.x;
  src.h = (int)(tex_v1 * vheight + 0.5f) - src.y;
  if ((src.w <= 0) || (src.h <= 0)) return;

  /* in screen pixels */
  cx = (area.x + area.w * 0.5f) * sx;
  cy = (area.y + area.h * 0.5f) * sy;
  dw = area.w * sx * xsize;
  dh = area.h * sy * ysize;
  if (cropped && (config.autocrop_scale == AUTOCROP_SCALE_INTEGER))
  {
    int nx = (int)(dw / src.w + 0.01f), ny = (int)(dh / src.h + 0.01f);
    if (nx < 1) nx = 1;
    if (ny < 1) ny = 1;
    dw = (f32)(src.w * nx);
    dh = (f32)(src.h * ny);
  }
  dst.x = (int)(cx - dw * 0.5f + 0.5f);
  dst.y = (int)(cy - dh * 0.5f + 0.5f);
  dst.w = (int)(dw + 0.5f);
  dst.h = (int)(dh + 0.5f);

  pic_x = dst.x / sx; pic_y = dst.y / sy;
  pic_w = dst.w / sx; pic_h = dst.h / sy;

  LOCK();
  SDL_RenderSetScale(renderer, 1.0f, 1.0f);
  if (bezel_tex && !hole)
  {
    SDL_SetTextureAlphaMod(bezel_tex, alpha);
    SDL_RenderCopy(renderer, bezel_tex, NULL, NULL); /* background */
  }

  /* the sharp scaling: always with SHARP, with OFF when the picture is cropped
     or in a bezel; never with ON (smooth) or in PIXEL PERFECT */
  sharp = (config.bilinear == FILTER_SHARP) || (!config.bilinear && (cropped || bezel_tex));
  if (perfect || (config.bilinear == FILTER_BILINEAR) || !sharp || !sharp_copy(&src, &dst))
  {
    SDL_SetTextureScaleMode(screen_tex, ((config.bilinear == FILTER_BILINEAR) && !perfect) ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    SDL_SetTextureAlphaMod(screen_tex, alpha);
    SDL_RenderCopy(renderer, screen_tex, &src, &dst);
  }
  else
  {
    SDL_SetTextureScaleMode(screen_tex, SDL_ScaleModeNearest);
  }

  if (config.scanlines)
    draw_scanlines(src.h / crop_scale(), &dst, alpha);  /* interlaced: the lines of a field */

  if (bezel_tex && hole)
  {
    SDL_SetTextureAlphaMod(bezel_tex, alpha);
    SDL_RenderCopy(renderer, bezel_tex, NULL, NULL); /* around the game */
  }
  SDL_RenderSetScale(renderer, sx, sy);
  UNLOCK();
}

/* the game picture behind the menu: as in the game */
void gxDrawScreenshot(u8 alpha)
{
  LOCK();
  set_game_view();
  draw_game(alpha);
  set_menu_view();
  UNLOCK();
}

/* the game picture as a PNG (save state previews, snapshots) */
void gxSaveScreenshot(char *filename)
{
  SDL_Surface *s, *rgb;
  int w = bitmap.viewport.w + 2 * bitmap.viewport.x;
  int h = bitmap.viewport.h + 2 * bitmap.viewport.y;
  if (!untiled || !screen_ready || !vwidth || !vheight) return;
  if (w > vwidth) w = vwidth;
  if (h > vheight) h = vheight;
  s = SDL_CreateRGBSurfaceWithFormatFrom(untiled, w, h, 16, vwidth * 2, SDL_PIXELFORMAT_RGB565);
  if (!s) return;
  rgb = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGB24, 0);
  SDL_FreeSurface(s);
  if (rgb)
  {
    IMG_SavePNG(rgb, filename);
    SDL_FreeSurface(rgb);
  }
}

/* frame pixel (borders included) to the picture as drawn (auto crop too) */
static void screen_point(int px, int py, int clamp, int *x, int *y)
{
  f32 u = (f32)px / (bitmap.viewport.w + 2 * bitmap.viewport.x);
  f32 v = (f32)py / (bitmap.viewport.h + 2 * bitmap.viewport.y);
  if (clamp)
  {
    if (u < tex_u0) u = tex_u0; else if (u > tex_u1) u = tex_u1;
    if (v < tex_v0) v = tex_v0; else if (v > tex_v1) v = tex_v1;
  }
  *x = (int)(pic_x + ((u - tex_u0) / (tex_u1 - tex_u0)) * pic_w);
  *y = (int)(pic_y + ((v - tex_v0) / (tex_v1 - tex_v0)) * pic_h);
}

/* screen position (0..1 across the picture) to the frame (lightguns) */
void gx_video_MapPointer(f32 fx, f32 fy, int *x, int *y)
{
  f32 qx = (fx * 640.0f - pic_x) / pic_w;
  f32 qy = (fy * 480.0f - pic_y) / pic_h;
  f32 u = tex_u0 + qx * (tex_u1 - tex_u0);
  f32 v = tex_v0 + qy * (tex_v1 - tex_v0);
  *x = (int)(u * (bitmap.viewport.w + 2 * bitmap.viewport.x)) - bitmap.viewport.x;
  *y = (int)(v * (bitmap.viewport.h + 2 * bitmap.viewport.y)) - bitmap.viewport.y;
}

static void draw_crosshair(gx_texture *texture, int x, int y)
{
  int w = texture->width, h = texture->height;
  if (config.aspect & 2) w = (w * 3) / 4;
  screen_point(x + bitmap.viewport.x, y + bitmap.viewport.y, 0, &x, &y);
  gxDrawTexture(texture, x - w / 2, y - h / 2, w, h, 255);
}

static void draw_cd_leds(gx_texture *l, gx_texture *r)
{
  int w = l->width, h = l->height, xl, xr, y;
  if (config.aspect & 2) w = (w * 3) / 4;
  screen_point(bitmap.viewport.x, bitmap.viewport.y + bitmap.viewport.h - 4, 1, &xl, &y);
  screen_point(bitmap.viewport.x + bitmap.viewport.w, bitmap.viewport.y + bitmap.viewport.h - 4, 1, &xr, &y);
  xl += 8;
  xr -= 8 + w;
  y -= h;
  gxDrawTexture(l, xl, y, w, h, 255);
  gxDrawTexture(r, xr, y, w, h, 255);
}

/* Emulation mode -> Menu mode */
void gx_video_Stop(void)
{
  /* the menus keep their own pace (VIDEO_WaitVSync) */
  wiiu_vsync = 0;
  LOCK();
  SDL_RenderSetVSync(renderer, 0);
  UNLOCK();
  if (sms_ntsc) free(sms_ntsc);
  if (md_ntsc) free(md_ntsc);
  sms_ntsc = NULL;
  md_ntsc = NULL;

  gxTextureClose(&crosshair[0]);
  gxTextureClose(&crosshair[1]);
  gxTextureClose(&cd_leds[0][0]);
  gxTextureClose(&cd_leds[0][1]);
  gxTextureClose(&cd_leds[1][0]);
  gxTextureClose(&cd_leds[1][1]);

  gxClearScreen((GXColor)BLACK);
  gxDrawScreenshot(0xff);
  gxSetScreen();
}

/* the NTSC filter tables of the current setting */
static void ntsc_setup(void)
{
  if (config.ntsc)
  {
    if (!sms_ntsc) sms_ntsc = (sms_ntsc_t *)memalign(32, sizeof(sms_ntsc_t));
    if (!md_ntsc)  md_ntsc  = (md_ntsc_t *)memalign(32, sizeof(md_ntsc_t));

    switch (config.ntsc)
    {
      case 1:
        sms_ntsc_init(sms_ntsc, &sms_ntsc_composite);
        md_ntsc_init(md_ntsc, &md_ntsc_composite);
        break;
      case 2:
        sms_ntsc_init(sms_ntsc, &sms_ntsc_svideo);
        md_ntsc_init(md_ntsc, &md_ntsc_svideo);
        break;
      case 3:
        sms_ntsc_init(sms_ntsc, &sms_ntsc_rgb);
        md_ntsc_init(md_ntsc, &md_ntsc_rgb);
        break;
      case 4:
      {
        md_ntsc_setup_t ntsc_custom = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        ntsc_custom.sharpness  = config.ntsc_sharpness;
        ntsc_custom.resolution = config.ntsc_resolution;
        ntsc_custom.artifacts  = config.ntsc_artifacts;
        ntsc_custom.fringing   = config.ntsc_fringing;
        ntsc_custom.bleed      = config.ntsc_bleed;
        sms_ntsc_init(sms_ntsc, (sms_ntsc_setup_t *)&ntsc_custom);
        md_ntsc_init(md_ntsc, &ntsc_custom);
        break;
      }
    }
  }
}

/* the width of the borders of the picture (Borders: H ONLY, FULL) */
static void viewport_x_set(void)
{
  if ((system_hw == SYSTEM_GG) && !config.gg_extra)
    bitmap.viewport.x = (config.overscan & 2) ? 14 : -48;
  else
    bitmap.viewport.x = (config.overscan & 2) * 7;
}

/* Menu mode -> Emulation mode */
void gx_video_Start(void)
{
  int i, player = 0;
  wiiu_log("gx_video_Start");
  wiiu_home_menu(0);

  gc_pal = ((config.tv_mode == 1) || ((config.tv_mode == 2) && vdp_pal)) ? 1 : 0;

  viewport_x_set();

  bitmap.viewport.changed = 3;

  /* NTSC filter */
  ntsc_setup();

  wiiu_log("ntsc done");
  osd = config.fps;
  memset(msg, 0, sizeof(msg));

  /* lightgun cursors */
  for (i = 0; i < MAX_DEVICES; i++)
  {
    if ((input.dev[i] == DEVICE_LIGHTGUN) || (input.dev[i] == DEVICE_SMASH))
    {
      if (config.input[player].device >= 0)
      {
        if ((i == 0) || ((i == 4) && (input.system[1] != SYSTEM_LIGHTPHASER) && (input.system[1] != SYSTEM_SMASH)))
        {
          if (config.gun_cursor[0])
          {
            crosshair[0] = gxTextureOpenPNG(Crosshair_p1_png, 0);
            osd = 1;
          }
        }
        else if (config.gun_cursor[1])
        {
          crosshair[1] = gxTextureOpenPNG(Crosshair_p2_png, 0);
          osd = 1;
        }
      }
    }
    if (input.dev[i] != NO_DEVICE)
      player++;
  }

  /* CD leds */
  if ((system_hw == SYSTEM_MCD) && config.cd_leds)
  {
    cd_leds[0][0] = gxTextureOpenPNG(CD_access_off_png, 0);
    cd_leds[0][1] = gxTextureOpenPNG(CD_access_on_png, 0);
    cd_leds[1][0] = gxTextureOpenPNG(CD_ready_off_png, 0);
    cd_leds[1][1] = gxTextureOpenPNG(CD_ready_on_png, 0);
    osd = 1;
  }

  /* bezel of the game */
  wiiu_log("bezel_update (%s)", config.bezel);
  bezel_update();

  wiiu_log("gx_video_Start done");
  /* VSYNC (AUTO, ON): the picture is shown at the vertical blank of the TV,
     without tearing, when the game runs at its rate (not a 50 Hz game on the
     60 Hz picture of the Wii U); else the sound sets the speed */
  wiiu_vsync = config.vsync && (gc_pal == vdp_pal);
  LOCK();
  SDL_RenderSetVSync(renderer, wiiu_vsync);
  UNLOCK();
  wiiu_log("VSYNC %s", wiiu_vsync ? "on" : "off");
  videoSync = 0;
  frameCount = 0;
  starttime = wiiu_time_us();
}

/* the picture of the frame just emulated: taken from the bitmap before the
   next frame is emulated (on another core, see run_frames in gx/main.c),
   then shown while that frame runs */
static int captured;
static u8 cap_cd_mode;
static int cap_fps_x;

void wiiu_video_capture(void)
{
  static int logged;
  if (logged < 3)
    wiiu_log("video frame %d (%dx%d)", ++logged, vwidth, vheight);

  if (bitmap.viewport.changed & 1)
  {
    vwidth = bitmap.viewport.w + (2 * bitmap.viewport.x);
    vheight = bitmap.viewport.h + (2 * bitmap.viewport.y);

    if (config.render && interlaced)
      vheight = vheight << 1;

    if (config.ntsc && !pico32x_active)
    {
      vwidth = (reg[12] & 1) ? MD_NTSC_OUT_WIDTH(vwidth) : SMS_NTSC_OUT_WIDTH(vwidth);
      vwidth = (vwidth >> 2) << 2;
    }

    if (vwidth > MAX_VWIDTH) vwidth = MAX_VWIDTH;
    if (vheight > 576) vheight = 576;
    bitmap.viewport.changed &= ~1;

    /* new frame size: forget the current crop (learned layouts are kept) */
    autocrop_reset_tracking(&autocrop);
  }

  /* what the drawing reads while the next frame changes it */
  vp.w = bitmap.viewport.w;
  vp.h = bitmap.viewport.h;
  vp.x = bitmap.viewport.x;
  vp.y = bitmap.viewport.y;
  vp.h40 = reg[12] & 1;
  cap_cd_mode = (system_hw == SYSTEM_MCD) ? scd.regs[0x06 >> 1].byte.h : 0;
  cap_fps_x = (bitmap.viewport.x > 0) ? (24 + bitmap.viewport.x) : 24;

  if ((vwidth > 0) && (vheight > 0))
  {
    crop_update();
    untile();
    captured = 1;
  }

  /* interlaced mode change */
  if (bitmap.viewport.changed & 4)
  {
    if (!config.render && config.vsync && (gc_pal == vdp_pal))
      audio_set_rate(snd.sample_rate, get_framerate());
    bitmap.viewport.changed &= ~4;
  }
}

/* Gamma Correction menu: the picture behind it is the texture of the last
   frame, made again with the new setting (a new frame does it in the game) */
void wiiu_video_gamma_refresh(void)
{
  if (!captured || (vwidth <= 0) || (vheight <= 0))
    return;
  LOCK();
  untile();
  screen_texture();
  if (screen_tex)
    screen_upload();
  UNLOCK();
}

/* The windows of the Video Settings (NTSC Filter and its adjustments,
   Borders): these settings are applied while the game draws its
   lines, so the picture behind the menu is made again by running one frame of
   the game with the new setting, then the game goes back to where it was
   (state saved before and loaded after) */
void wiiu_video_frame_refresh(void)
{
  unsigned char *buf;

  if (!captured || pico32x_active || !system_hw || (vwidth <= 0) || (vheight <= 0))
    return;

  buf = (unsigned char *)malloc(STATE_SIZE);
  if (!buf)
    return;

  if (state_save(buf) > 0)
  {
    ntsc_setup();
    viewport_x_set();
    bitmap.viewport.changed |= 3;

    if (system_hw == SYSTEM_MCD)
      system_frame_scd(0);
    else if ((system_hw & SYSTEM_PBC) == SYSTEM_MD)
      system_frame_gen(0);
    else
      system_frame_sms(0);

    wiiu_video_capture();
    state_load(buf);
    bitmap.viewport.changed |= 1;

    LOCK();
    screen_texture();
    if (screen_tex)
      screen_upload();
    UNLOCK();
  }

  free(buf);
}

/* Auto Crop window: the borders cut are worked out again with the new mode */
void wiiu_video_crop_refresh(void)
{
  if (!captured)
    return;
  LOCK();
  crop_update();
  UNLOCK();
}

void wiiu_video_present(void)
{
  if (captured && (vwidth > 0) && (vheight > 0))
  {
    LOCK();
    set_game_view();
    screen_texture();
    if (screen_tex)
      screen_upload();
    screen_ready = 1;

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    UNLOCK();

    draw_game(0xff);

    if (osd)
    {
      if (crosshair[0])
      {
        if ((input.system[0] == SYSTEM_LIGHTPHASER) || (input.system[0] == SYSTEM_SMASH))
          draw_crosshair(crosshair[0], input.analog[0][0], input.analog[0][1]);
        else
          draw_crosshair(crosshair[0], input.analog[4][0], input.analog[4][1]);
      }
      if (crosshair[1])
      {
        if ((input.system[1] == SYSTEM_LIGHTPHASER) || (input.system[1] == SYSTEM_SMASH))
          draw_crosshair(crosshair[1], input.analog[4][0], input.analog[4][1]);
        else
          draw_crosshair(crosshair[1], input.analog[5][0], input.analog[5][1]);
      }

      if (cd_leds[1][1])
        draw_cd_leds(cd_leds[1][(cap_cd_mode >> 1) & 1], cd_leds[0][cap_cd_mode & 1]);

      if (config.fps)
      {
        u64 now = wiiu_time_us();
        u32 delta = (u32)(now - starttime);
        frameCount++;
        if (delta > 1000000)
        {
          sprintf(msg, "%3.2f FPS", (float)frameCount * 1000000.0 / (float)delta);
          frameCount = 0;
          starttime = now;
        }
        FONT_write(msg, 20, cap_fps_x, 40, 640, (GXColor)WHITE);
      }
    }

    /* RetroAchievements: unlocks and messages */
    cheevos_draw();

    LOCK();
    present();
    set_menu_view();
    UNLOCK();
  }

  pump_events();
}

int gx_video_Update(int status)
{
  if (status & VIDEO_UPDATE)
  {
    wiiu_video_capture();
    wiiu_video_present();
  }
  return status & ~(VIDEO_WAIT | VIDEO_UPDATE);
}

void gx_video_Init(void)
{
  memset(&menu_mode, 0, sizeof(menu_mode));
  menu_mode.fbWidth = 640;
  menu_mode.efbHeight = 480;
  menu_mode.xfbHeight = 480;
  menu_mode.viWidth = 640;
  menu_mode.viHeight = 480;
  menu_mode.viTVMode = VI_TVMODE_NTSC_INT;

  SDL_SetHint(SDL_HINT_RENDER_VSYNC, "0");
  SDL_Init(SDL_INIT_VIDEO);
  window = SDL_CreateWindow("Genesis Plus GX ULTIMATE", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, SCREEN_W, SCREEN_H, 0);
  renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
  if (!renderer) renderer = SDL_CreateRenderer(window, -1, 0);
  render_lock = SDL_CreateMutex();

  /* the 640x480 menu screen of the Wii in the 16:9 picture */
  set_menu_view();

  untiled = (u16 *)calloc(MAX_VWIDTH * 576, sizeof(u16));

  IMG_Init(IMG_INIT_PNG);
  FONT_Init();

  gxClearScreen((GXColor)BLACK);
  LOCK();
  present();
  UNLOCK();
}

static void cover_thread_stop(void);

void gx_video_Shutdown(void)
{
  cover_thread_stop();
  FONT_Shutdown();
}

/****************************************************************************
 * Fonts: the system font of the Wii U (font.h of the Wii port)
 *
 * FONT_write draws a line with its bottom at y, "size" pixels high in the
 * 480 lines of the menu screen, as the IPL font of the Wii is drawn.
 ****************************************************************************/

#define MAX_SIZES 16

typedef struct
{
  int size;               /* height in menu pixels */
  TTF_Font *font;
  SDL_Texture *glyph[256];
  int gw[256], gh[256];   /* glyph texture size (screen pixels) */
  int adv[256];           /* advance, in menu pixels */
} font_cache;

static font_cache fonts[MAX_SIZES];
static const void *font_data;
static uint32_t font_bytes;
static float font_scale = (float)SCREEN_H / 480.0f;   /* screen pixels per menu pixel, vertically */

/* letters spaced a little, as those of the IPL font */
#define FONT_TRACKING 0.08f

/* M+ 1p Medium (SIL Open Font License, wiiu/fonts, Latin characters only):
   a free gothic font close to the IPL font of the GameCube and Wii, which is
   in their ROM and cannot be read on the Wii U nor shipped. The Wii U
   system font is the fallback. */
int FONT_Init(void)
{
  if (TTF_Init() < 0) return 0;
  font_data = mplus1p_ttf;
  font_bytes = mplus1p_ttf_size;
  if (font_bytes) return 1;
  return wiiu_system_font(&font_data, &font_bytes);
}

void FONT_Shutdown(void)
{
  int i, c;
  for (i = 0; i < MAX_SIZES; i++)
  {
    for (c = 0; c < 256; c++)
      if (fonts[i].glyph[c]) SDL_DestroyTexture(fonts[i].glyph[c]);
    if (fonts[i].font) TTF_CloseFont(fonts[i].font);
  }
  memset(fonts, 0, sizeof(fonts));
}

static font_cache *font_get(int size)
{
  int i, pt;
  font_cache *f = NULL;

  for (i = 0; i < MAX_SIZES; i++)
  {
    if (fonts[i].font && (fonts[i].size == size))
      return &fonts[i];
    if (!fonts[i].font && !f)
      f = &fonts[i];
  }
  if (!f || !font_data) return NULL;

  /* the whole line height (ascent + descent) is the size, on the screen */
  pt = (int)(size * font_scale);
  f->font = TTF_OpenFontRW(SDL_RWFromConstMem(font_data, font_bytes), 1, pt);
  if (f->font && TTF_FontHeight(f->font) > 0)
  {
    int pt2 = (pt * pt) / TTF_FontHeight(f->font);
    if (pt2 != pt)
    {
      TTF_CloseFont(f->font);
      f->font = TTF_OpenFontRW(SDL_RWFromConstMem(font_data, font_bytes), 1, pt2);
    }
  }
  if (!f->font) return NULL;
  f->size = size;
  return f;
}

/* Latin-1 character of the Wii font */
static int glyph_load(font_cache *f, u8 c)
{
  if (!f->adv[c])
  {
    int minx, maxx, miny, maxy, advance = 0;
    if (TTF_GlyphMetrics(f->font, c, &minx, &maxx, &miny, &maxy, &advance) == 0)
      f->adv[c] = (int)(advance / font_scale + f->size * FONT_TRACKING + 0.5f);
    if (f->adv[c] <= 0) f->adv[c] = 1;
    /* spaces as wide as in the IPL font: the menus leave room for button
       icons with them ("Press    to continue.") */
    if ((c == ' ') && (f->adv[c] < (f->size * 40) / 100))
      f->adv[c] = (f->size * 40) / 100;
    if (c > ' ')
    {
      SDL_Color white = { 255, 255, 255, 255 };
      SDL_Surface *s = TTF_RenderGlyph_Blended(f->font, c, white);
      if (s)
      {
        LOCK();
        f->glyph[c] = SDL_CreateTextureFromSurface(renderer, s);
        UNLOCK();
        f->gw[c] = s->w;
        f->gh[c] = s->h;
        SDL_FreeSurface(s);
      }
    }
  }
  return f->adv[c];
}

static int char_width(font_cache *f, u8 c)
{
  return f ? glyph_load(f, c) : (c ? 1 : 0);
}

static void draw_char(font_cache *f, u8 c, int x, int y, GXColor color)
{
  SDL_Rect r;
  glyph_load(f, c);
  if (!f->glyph[c]) return;
  r.x = x + view_ox + anchor_dx;
  r.y = y - f->size;
  r.w = (int)(f->gw[c] / font_scale + 0.5f);
  r.h = (int)(f->gh[c] / font_scale + 0.5f);
  LOCK();
  SDL_SetTextureColorMod(f->glyph[c], color.r, color.g, color.b);
  SDL_SetTextureAlphaMod(f->glyph[c], color.a);
  SDL_RenderCopy(renderer, f->glyph[c], NULL, &r);
  UNLOCK();
}

int FONT_getWidth(char *string, int size)
{
  font_cache *f = font_get(size);
  int w = 0;
  while (*string && (*string != '\n'))
    w += char_width(f, (u8)*string++);
  return w;
}

int FONT_write(char *string, int size, int x, int y, int max_width, GXColor color)
{
  font_cache *f = font_get(size);
  int ox = x;
  if (!f) return 0;
  while (*string)
  {
    if (*string == '\n')
    {
      x = ox;
      y += size;
    }
    else
    {
      int w = char_width(f, (u8)*string);
      if ((x + w) > (ox + max_width)) return strlen(string);
      draw_char(f, (u8)*string, x, y, color);
      x += w;
    }
    string++;
  }
  return 0;
}

int FONT_writeCenter(char *string, int size, int x1, int x2, int y, GXColor color)
{
  font_cache *f = font_get(size);
  int x, w = FONT_getWidth(string, size);
  if (!f) return 0;
  if ((x1 + w) > x2) w = x2 - x1;
  x = x1 + (x2 - x1 - w) / 2;
  while (*string && (*string != '\n'))
  {
    int cw = char_width(f, (u8)*string);
    if ((x + cw) > x2) return strlen(string);
    draw_char(f, (u8)*string, x, y, color);
    x += cw;
    string++;
  }
  if (*string == '\n')
    return FONT_writeCenter(string + 1, size, x1, x2, y + size, color);
  return 0;
}

int FONT_alignRight(char *string, int size, int x, int y, GXColor color)
{
  font_cache *f = font_get(size);
  int ox = x, w = FONT_getWidth(string, size);
  if (!f) return 0;
  x -= w;
  while (*string && (*string != '\n'))
  {
    int cw = char_width(f, (u8)*string);
    if ((x + cw) > ox) return strlen(string);
    draw_char(f, (u8)*string, x, y, color);
    x += cw;
    string++;
  }
  if (*string == '\n')
    return FONT_alignRight(string + 1, size, ox, y + size, color);
  return 0;
}

/****************************************************************************
 * NTSC filters: the blitters of the Wii port (RGB565 in 4x4 tiles)
 ****************************************************************************/

typedef unsigned short sms_ntsc_out_t;
typedef unsigned short md_ntsc_out_t;

void sms_ntsc_blit( sms_ntsc_t const* ntsc, SMS_NTSC_IN_T const* table, unsigned char* input,
                    int in_width, int vline)
{
  int const chunk_count = in_width / sms_ntsc_in_chunk;

  /* handle extra 0, 1, or 2 pixels by placing them at beginning of row */
  int const in_extra = in_width - chunk_count * sms_ntsc_in_chunk;
  unsigned const extra2 = (unsigned) -(in_extra >> 1 & 1); /* (unsigned) -1 = ~0 */
  unsigned const extra1 = (unsigned) -(in_extra & 1) | extra2;

  /* use palette entry 0 for unused pixels */
  SMS_NTSC_IN_T border = table[0];

  SMS_NTSC_BEGIN_ROW( ntsc, border,
      (SMS_NTSC_ADJ_IN( table[input[0]] )) & extra2,
      (SMS_NTSC_ADJ_IN( table[input[extra2 & 1]] )) & extra1 );

  /* directly fill the RGB565 texture */
  /* one tile is 32 byte = 4x4 pixels */
  /* tiles are stored continuously in texture memory */
  in_width = SMS_NTSC_OUT_WIDTH(in_width) / 4;
  int offset = ((in_width * 32) * (vline / 4)) + ((vline & 3) * 8);
  sms_ntsc_out_t* __restrict__ line_out  = (sms_ntsc_out_t*)(bitmap.data + offset);
  offset = 0;

  int n;
  input += in_extra;

  for ( n = chunk_count; n; --n )
  {
    /* order of input and output pixels must not be altered */
    SMS_NTSC_COLOR_IN( 0, ntsc, SMS_NTSC_ADJ_IN( table[*input++] ) );
    SMS_NTSC_RGB_OUT( 0, line_out[offset++] );
    if ((offset % 4) == 0) offset += 12;
    SMS_NTSC_RGB_OUT( 1, line_out[offset++] );
    if ((offset % 4) == 0) offset += 12;
    
    SMS_NTSC_COLOR_IN( 1, ntsc, SMS_NTSC_ADJ_IN( table[*input++] ) );
    SMS_NTSC_RGB_OUT( 2, line_out[offset++] );
    if ((offset % 4) == 0) offset += 12;
    SMS_NTSC_RGB_OUT( 3, line_out[offset++] );
    if ((offset % 4) == 0) offset += 12;
      
    SMS_NTSC_COLOR_IN( 2, ntsc, SMS_NTSC_ADJ_IN( table[*input++] ) );
    SMS_NTSC_RGB_OUT( 4, line_out[offset++] );
    if ((offset % 4) == 0) offset += 12;
    SMS_NTSC_RGB_OUT( 5, line_out[offset++] );
    if ((offset % 4) == 0) offset += 12;
    SMS_NTSC_RGB_OUT( 6, line_out[offset++] );
    if ((offset % 4) == 0) offset += 12;
  }

  /* finish final pixels */
  SMS_NTSC_COLOR_IN( 0, ntsc, border );
  SMS_NTSC_RGB_OUT( 0, line_out[offset++] );
  if ((offset % 4) == 0) offset += 12;
  SMS_NTSC_RGB_OUT( 1, line_out[offset++] );
  if ((offset % 4) == 0) offset += 12;

  SMS_NTSC_COLOR_IN( 1, ntsc, border );
  SMS_NTSC_RGB_OUT( 2, line_out[offset++] );
  if ((offset % 4) == 0) offset += 12;
  SMS_NTSC_RGB_OUT( 3, line_out[offset++] );
  if ((offset % 4) == 0) offset += 12;

  SMS_NTSC_COLOR_IN( 2, ntsc, border );
  SMS_NTSC_RGB_OUT( 4, line_out[offset++] );
  if ((offset % 4) == 0) offset += 12;
  SMS_NTSC_RGB_OUT( 5, line_out[offset++] );
  if ((offset % 4) == 0) offset += 12;
  SMS_NTSC_RGB_OUT( 6, line_out[offset++] );
  if ((offset % 4) == 0) offset += 12;
}

void md_ntsc_blit( md_ntsc_t const* ntsc, MD_NTSC_IN_T const* table, unsigned char* input,
                   int in_width, int vline)
{
  int const chunk_count = in_width / md_ntsc_in_chunk - 1;

  /* use palette entry 0 for unused pixels */
  MD_NTSC_IN_T border = table[0];

  MD_NTSC_BEGIN_ROW( ntsc, border,
        MD_NTSC_ADJ_IN( table[*input++] ),
        MD_NTSC_ADJ_IN( table[*input++] ),
        MD_NTSC_ADJ_IN( table[*input++] ) );

  /* directly fill the RGB565 texture */
  /* one tile is 32 byte = 4x4 pixels */
  /* tiles are stored continuously in texture memory */
  in_width = MD_NTSC_OUT_WIDTH(in_width) >> 2;
  int offset = ((in_width << 5) * (vline >> 2)) + ((vline & 3) * 8);
  md_ntsc_out_t* __restrict__ line_out  = (md_ntsc_out_t*)(bitmap.data + offset);

  int n;

  for ( n = chunk_count; n; --n )
  {
    /* order of input and output pixels must not be altered */
    MD_NTSC_COLOR_IN( 0, ntsc, MD_NTSC_ADJ_IN( table[*input++] ) );
    MD_NTSC_RGB_OUT( 0, *line_out++ );
    MD_NTSC_RGB_OUT( 1, *line_out++ );

    MD_NTSC_COLOR_IN( 1, ntsc, MD_NTSC_ADJ_IN( table[*input++] ) );
    MD_NTSC_RGB_OUT( 2, *line_out++ );
    MD_NTSC_RGB_OUT( 3, *line_out++ );

    line_out += 12;

    MD_NTSC_COLOR_IN( 2, ntsc, MD_NTSC_ADJ_IN( table[*input++] ) );
    MD_NTSC_RGB_OUT( 4, *line_out++ );
    MD_NTSC_RGB_OUT( 5, *line_out++ );

    MD_NTSC_COLOR_IN( 3, ntsc, MD_NTSC_ADJ_IN( table[*input++] ) );
    MD_NTSC_RGB_OUT( 6, *line_out++ );
    MD_NTSC_RGB_OUT( 7, *line_out++ );

    line_out += 12;
  }

  /* finish final pixels */
  MD_NTSC_COLOR_IN( 0, ntsc, MD_NTSC_ADJ_IN( table[*input++] ) );
  MD_NTSC_RGB_OUT( 0, *line_out++ );
  MD_NTSC_RGB_OUT( 1, *line_out++ );

  MD_NTSC_COLOR_IN( 1, ntsc, border );
  MD_NTSC_RGB_OUT( 2, *line_out++ );
  MD_NTSC_RGB_OUT( 3, *line_out++ );

  line_out += 12;

  MD_NTSC_COLOR_IN( 2, ntsc, border );
  MD_NTSC_RGB_OUT( 4, *line_out++ );
  MD_NTSC_RGB_OUT( 5, *line_out++ );

  MD_NTSC_COLOR_IN( 3, ntsc, border );
  MD_NTSC_RGB_OUT( 6, *line_out++ );
  MD_NTSC_RGB_OUT( 7, *line_out++ );
}
