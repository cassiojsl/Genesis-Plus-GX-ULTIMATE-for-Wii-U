/*
 *  filesel.c
 * 
 *  File Browser
 *
 *  Copyright Eke-Eke (2009-2014)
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

#include "shared.h"
#include "filesel.h"
#include "font.h"
#include "gui.h"
#include "file_load.h"
#include "history.h"
#include "cover.h"
#ifdef HW_WUP
#include "wiiu_bridge.h"
#include "browsedev.h"
#include "Key_Y_wii_png.h"
#include "Key_X_wii_png.h"
#include <sys/stat.h>
#endif

#define BG_COLOR_1 {0x49,0x49,0x49,0xff}
#define BG_COLOR_2 {0x66,0x66,0x66,0xff}

#define SCROLL_SPEED 10

#include "Browser_dir_png.h"
#include "Snap_empty_png.h"
#include "Cart_md_png.h"
#include "Cart_ms_png.h"
#include "Cart_gg_png.h"
#include "Cart_sg_png.h"
#include "Cart_32x_png.h"
#include "Cart_cd_png.h"
#include "Disc_cd_png.h"

FILEENTRIES filelist[MAXFILES];

static int offset        = 0;
static int selection     = 0;
static int maxfiles      = 0;
static int string_offset = 0;
static char prev_folder[MAXJOLIET];

/* Back goes up one folder at a time, to the root and out: the folder to open
   next time is the one where the climb started, not the root */
static char back_start_dir[MAXPATHLEN];
static int back_streak = 0;
static void selector_cb(void);

/*****************************************************************************/
/*  GUI Buttons data                                                         */
/*****************************************************************************/
static butn_data arrow_up_data =
{
  {NULL,NULL},
  {Button_up_png,Button_up_over_png}
};

static butn_data arrow_down_data =
{
  {NULL,NULL},
  {Button_down_png,Button_down_over_png}
};

/*****************************************************************************/
/*  GUI Arrows button                                                        */
/*****************************************************************************/

static gui_butn arrow_up = {&arrow_up_data,BUTTON_VISIBLE|BUTTON_ACTIVE|BUTTON_OVER_SFX,{0,0,0,0},14,76,360,32};
static gui_butn arrow_down = {&arrow_down_data,BUTTON_VISIBLE|BUTTON_ACTIVE|BUTTON_OVER_SFX,{0,0,0,0},14,368,360,32};

/*****************************************************************************/
/*  GUI helpers                                                              */
/*****************************************************************************/
static gui_item action_cancel =
{
  NULL,Key_B_png,"","Back",10,422,28,28
};

static gui_item action_select =
{
  NULL,Key_A_png,"","Load file",602,422,28,28
};

/*****************************************************************************/
/*  GUI Background images                                                    */
/*****************************************************************************/
static gui_image bg_filesel[16] =
{
  {NULL,Bg_layer_png,IMAGE_VISIBLE|IMAGE_REPEAT,0,0,640,480,255},
  {NULL,Bg_overlay_png,IMAGE_VISIBLE|IMAGE_REPEAT,0,0,640,480,255},
  {NULL,Banner_top_png,IMAGE_VISIBLE,0,0,640,108,255},
  {NULL,Banner_bottom_png,IMAGE_VISIBLE,0,380,640,100,255},
  {NULL,Main_logo_png,IMAGE_VISIBLE,466,32,152,60,255},
  {NULL,Frame_s1_png,IMAGE_VISIBLE,8,70,372,336,152},
  {NULL,Frame_s2_png,0,384,264,248,140,152},
  {NULL,Snap_empty_png,IMAGE_VISIBLE,424,148,160,112,255},
  {NULL,NULL,0,424,148,160,112,255},
  {NULL,NULL,0,388,147,240,152,255},
  {NULL,NULL,0,412,126,200,200,255},
  {NULL,NULL,0,392,118,232,148,255},
  {NULL,NULL,0,414,116,184,188,255},
  {NULL,NULL,0,416,144,180,228,255},
  {NULL,NULL,0,386,137,248,176,255},
  {NULL,NULL,0,388,112,240,264,255}   /* game cover (covers/<system>/<game>.png), replaces the label and screenshot */
};

/* Cover frame (portrait), bg_filesel[COVER_IMG] */
#define COVER_IMG 15
#define COVER_X 388
#define COVER_Y 112
#define COVER_W 240
#define COVER_H 264

/* the cover is loaded when the selection has stayed still this many frames,
   so scrolling through the list is not slowed down by the decoding */
#define COVER_DELAY 5
static int cover_wait = 0;
static char cover_wait_dir[8];
static char cover_wait_name[MAXPATHLEN];
static int cover_on = 0;

#ifdef HW_WUP
/* the device button (Y): SD / USB, only in the "SD + USB" setting */
static int device_btn = 0;
static gx_texture *key_y = NULL;  /* the Y icon, same style as the B and A ones */
static gx_texture *key_x = NULL;  /* the X icon, Choose Folder */
static int sel_type = -1;         /* the system of the browser that is open (-1: recent games) */

/* Download Covers, Choose Folder: the browser picks the folder it shows (X,
   or A on a file) instead of loading a game; FileSelector returns -2. Y
   still changes the device. */
static int pick_folder = 0;

static const char *place_name(int device)
{
  return (device == TYPE_USB) ? "USB" : "SD";
}

/* moves the browser to the other place (SD or USB), then reopens the last
   folder of the system there; returns 1 if the list changed */
static int device_switch(int type, u32 *max)
{
  int cur = browse_device_get(type);
  int next = bd_next(config.l_device, cur);
  int n;

  /* the USB drive: mounted now, FAT12/16/32 only */
  if ((next == TYPE_USB) && !wiiu_usb_mount())
  {
    GUI_WaitPrompt("USB", (wiiu_usb_last_error() == 2) ? "USB drive is not FAT32 (Wii U format not supported)" :
                                                          "No FAT32 USB drive found");
    return 0;
  }

  n = OpenDirectory(next, type);
  if (n <= 0)
  {
    /* nothing to show there (OpenDirectory told why): stay where we were */
    n = OpenDirectory(cur, type);
    *max = (n > 0) ? n : 0;
    return 0;
  }
  browse_device_set(type, next);
  *max = n;
  return 1;
}
#endif

/* Screenshot area (bg_filesel[7] and [8]): the label of the cartridge, smaller
   on the 32X one */
#define SNAP_X 424
#define SNAP_Y 148
#define SNAP_W 160
#define SNAP_H 112
#define SNAP_32X_X (386 + 46)
#define SNAP_32X_Y (137 + 16)
#define SNAP_32X_W 150
#define SNAP_32X_H 100

/* Sega CD: a disc (bg_filesel[10], drawn over the screenshot) with the
   screenshot round as its label, a blank disc under it (bg_filesel[7]) */
#define DISC_X 412          /* Disc_cd.png and Cart_cd.png, 200x200 */
#define DISC_Y 126
#define DISC_SIZE 200
#define DISC_CX (DISC_X + 96)
#define DISC_CY (DISC_Y + 96)
#define CD_LABEL_R 88       /* the screenshot's circle */
#define CD_HOLE_R 9         /* the hole in the middle */
#define SNAP_CD_H (2 * CD_LABEL_R)
#define SNAP_CD_W 252       /* 10:7, as the cartridge labels */

static void set_snap_area(int type)
{
  const u8 *empty = (type == FILETYPE_CD) ? Disc_cd_png : Snap_empty_png;

  if (type == FILETYPE_CD)
  {
    bg_filesel[7].x = DISC_X;
    bg_filesel[7].y = DISC_Y;
    bg_filesel[7].w = DISC_SIZE;
    bg_filesel[7].h = DISC_SIZE;
    bg_filesel[8].x = DISC_CX - SNAP_CD_W / 2;
    bg_filesel[8].y = DISC_CY - SNAP_CD_H / 2;
    bg_filesel[8].w = SNAP_CD_W;
    bg_filesel[8].h = SNAP_CD_H;
  }
  else
  {
    int i;
    for (i = 7; i <= 8; i++)
    {
      bg_filesel[i].x = (type == FILETYPE_32X) ? SNAP_32X_X : SNAP_X;
      bg_filesel[i].y = (type == FILETYPE_32X) ? SNAP_32X_Y : SNAP_Y;
      bg_filesel[i].w = (type == FILETYPE_32X) ? SNAP_32X_W : SNAP_W;
      bg_filesel[i].h = (type == FILETYPE_32X) ? SNAP_32X_H : SNAP_H;
    }
  }

  /* no screenshot: TV noise, a blank disc for the Sega CD (the texture is
     changed here once the menu shows it, else when the menu opens) */
  if (bg_filesel[7].texture && (bg_filesel[7].data != empty))
  {
    gxTextureClose(&bg_filesel[7].texture);
    bg_filesel[7].texture = gxTextureOpenPNG(empty, 0);
  }
  bg_filesel[7].data = empty;
}

/* Cover of a game: covers/<system>/<game>.png (or .jpg, .jpeg), shown in its own frame
   with its proportions. The texture is padded to 4x4 tiles with transparent
   pixels, the frame is scaled the same so the padding stays out of sight.
   Returns 1 if a cover is shown. */
static void cover_hide(void)
{
  gxTextureClose(&bg_filesel[COVER_IMG].texture);
  bg_filesel[COVER_IMG].state &= ~IMAGE_VISIBLE;
  cover_on = 0;
}

/* the cover texture is shown in its frame with its proportions */
static void cover_install(gx_texture *tex, int src_w, int src_h)
{
  int x, y, w, h;

  gxTextureClose(&bg_filesel[COVER_IMG].texture);
  cover_fit(src_w, src_h, COVER_X, COVER_Y, COVER_W, COVER_H, &x, &y, &w, &h);
  bg_filesel[COVER_IMG].texture = tex;
  bg_filesel[COVER_IMG].x = x;
  bg_filesel[COVER_IMG].y = y;
  bg_filesel[COVER_IMG].w = (w * tex->width + src_w - 1) / src_w;
  bg_filesel[COVER_IMG].h = (h * tex->height + src_h - 1) / src_h;
  bg_filesel[COVER_IMG].state |= IMAGE_VISIBLE;
  cover_on = 1;
}

#ifndef HW_WUP
static const char *cover_ext[3] = {"png", "jpg", "jpeg"};

/* Wii: the cover is loaded here, in the menu */
static int cover_show(const char *dir, const char *rom_name)
{
  char path[MAXPATHLEN];
  int i, src_w = 0, src_h = 0;
  FILE *f = NULL;
  gx_texture *tex;

  for (i = 0; !f && (i < 3); i++)
  {
    if (!cover_path_ext(path, sizeof(path), DEFAULT_PATH, dir, rom_name, cover_ext[i]))
      return 0;
    f = fopen(path, "rb");
  }
  if (!f)
    return 0;
  tex = gxTextureOpenCover(f, &src_w, &src_h);
  fclose(f);
  if (!tex)
    return 0;
  cover_install(tex, src_w, src_h);
  return 1;
}
#endif

/* the cartridge (disc) label and the screenshot are hidden while a cover shows */
static int labels_hidden = 0;
static int cover_serial = 0;       /* changes with each selection: tells a late cover from a current one */
static int cover_skip_sel = -1;    /* a game whose cover could not be loaded */

static void cover_hide_labels(void)
{
  int k;
  gxTextureClose(&bg_filesel[8].texture);
  bg_filesel[8].state &= ~IMAGE_VISIBLE;
  bg_filesel[7].state &= ~IMAGE_VISIBLE;
  for (k = 0; k < FILETYPE_MAX; k++)
    bg_filesel[9 + k].state &= ~IMAGE_VISIBLE;
  labels_hidden = 1;
}

static const u8 *Cart_png[FILETYPE_MAX] =
{
  Cart_md_png,
  Cart_cd_png,
  Cart_ms_png,
  Cart_gg_png,
  Cart_sg_png,
  Cart_32x_png
};

static const char *Cart_dir[FILETYPE_MAX] =
{
  "md",
  "cd",
  "ms",
  "gg",
  "sg",
  "32x"
};

#ifdef HW_WUP
/* Set Cover (X on a game): the browser lists the folders and the images, the
   one picked is copied as the cover of the game. The folder of the games and
   the place in its list are kept to go back to. */
static int image_mode = 0;
#ifdef HW_WUP
/* the buttons in the middle of the bottom row (Device, Custom Cover, Use this
   folder), where they were drawn: to touch them */
static int foot_count = 0;
static int foot_x0[2], foot_x1[2], foot_key[2];
#endif
static int cover_btn_ok = 0;                  /* a browser of a system: X sets a cover */
static char image_rom_dir[MAXPATHLEN];        /* the folder of the games */
static char image_last_dir[2][MAXPATHLEN];    /* where an image was last picked, on the SD card and on the USB drive */
static char image_game[MAXPATHLEN];           /* file name of the game */
static int image_ctype;                       /* its system */
static int image_sel, image_off;              /* its place in the list */

/* "sd:/", "usb:/": Back cancels there */
static int dir_is_root(const char *dir)
{
  int size = (int)strlen(dir);
  return !((size > 1) && (dir[size - 2] != ':'));
}

/* the device of a folder, and the root of a device */
static int dir_device(const char *dir)
{
  return !strncmp(dir, "usb:", 4) ? TYPE_USB : TYPE_SD;
}

static const char *device_root(int device)
{
  return (device == TYPE_USB) ? "usb:/" : "sd:/";
}

/* X: the images, from where one was last picked on the SD card or from the
   root of the SD card */
static void image_enter(gui_menu *m, int type)
{
  char *dir = GetCurrentDirectory();
  int device;
  const char *root;

  snprintf(image_rom_dir, sizeof(image_rom_dir), "%s", dir);
  snprintf(image_game, sizeof(image_game), "%s", filelist[selection].filename);
  image_ctype = type;
  image_sel = selection;
  image_off = offset;

  /* the covers are on the SD card (the USB drive is only read): start there,
     Y goes to the USB drive */
  device = TYPE_SD;
  root = device_root(device);

  SetImageFilter(1);
  snprintf(dir, MAXPATHLEN, "%s", image_last_dir[device][0] ? image_last_dir[device] : root);
  maxfiles = ParseDirectory();
  if (maxfiles < 0)
  {
    snprintf(dir, MAXPATHLEN, "%s", root);
    maxfiles = ParseDirectory();
  }
  if (maxfiles < 0)
  {
    /* nothing to browse: back to the games */
    SetImageFilter(0);
    snprintf(dir, MAXPATHLEN, "%s", image_rom_dir);
    maxfiles = ParseDirectory();
    if (maxfiles < 0) maxfiles = 0;
    return;
  }

  selection = offset = 0;
  image_mode = 1;
  strcpy(m->title, "Choose Cover Image");
  cover_hide();
  cover_hide_labels();
}

/* back to the games, in the folder and the place of the game */
static void image_leave(gui_menu *m)
{
  char *dir = GetCurrentDirectory();

  snprintf(image_last_dir[dir_device(dir)], MAXPATHLEN, "%s", dir);
  SetImageFilter(0);
  snprintf(dir, MAXPATHLEN, "%s", image_rom_dir);
  maxfiles = ParseDirectory();
  if (maxfiles < 0) maxfiles = 0;
  if (image_sel < maxfiles)
  {
    selection = image_sel;
    offset = image_off;
  }
  else
  {
    selection = offset = 0;
  }
  image_mode = 0;
  strcpy(m->title, "Game Selection");
  cover_hide();
  strcpy(m->helpers[0]->comment, dir_is_root(dir) ? "Exit" : "Back");
}

/* Y while the images are listed: the other device (SD card or USB drive), in
   the folder where an image was last picked there, or its root. Returns 1 if
   the list changed. */
static int image_switch_device(void)
{
  char *dir = GetCurrentDirectory();
  int cur = dir_device(dir), next = (cur == TYPE_USB) ? TYPE_SD : TYPE_USB;

  /* the USB drive: mounted now, FAT12/16/32 only */
  if ((next == TYPE_USB) && !wiiu_usb_mount())
  {
    GUI_WaitPrompt("USB", (wiiu_usb_last_error() == 2) ? "USB drive is not FAT32 (Wii U format not supported)" :
                                                          "No FAT32 USB drive found");
    return 0;
  }

  snprintf(image_last_dir[cur], MAXPATHLEN, "%s", dir);
  snprintf(dir, MAXPATHLEN, "%s", image_last_dir[next][0] ? image_last_dir[next] : device_root(next));
  maxfiles = ParseDirectory();
  if (maxfiles < 0)
  {
    snprintf(dir, MAXPATHLEN, "%s", device_root(next));
    maxfiles = ParseDirectory();
  }
  if (maxfiles < 0)
  {
    /* nothing there: stay where we were */
    snprintf(dir, MAXPATHLEN, "%s", image_last_dir[cur]);
    maxfiles = ParseDirectory();
    if (maxfiles < 0) maxfiles = 0;
    return 0;
  }

  selection = offset = 0;
  return 1;
}

/* the image as the cover of the game: covers/<system>/<game>.png (or .jpg),
   and the other kinds the game had are removed. Returns 1 if it was done. */
static int cover_set(const char *src, const char *sys_dir, const char *rom_name)
{
  static const char *const exts[3] = {"png", "jpg", "jpeg"};
  char dst[MAXPATHLEN], tmp[MAXPATHLEN];
  FILE *in;
  gx_texture *tex;
  int w = 0, h = 0, i, ok = 0;

  GUI_MsgBoxOpen("Set Custom Cover", "Saving...", 1);

  /* only an image that the browser can show is kept */
  in = fopen(src, "rb");
  tex = in ? gxTextureOpenCover(in, &w, &h) : NULL;
  if (!tex)
  {
    if (in) fclose(in);
    GUI_MsgBoxClose();
    GUI_WaitPrompt("Set Custom Cover", "Not a PNG or JPG image of up to 2 megapixels (4 MB)");
    return 0;
  }
  gxTextureClose(&tex);
  (void)w;
  (void)h;
  fseek(in, 0, SEEK_SET);

  snprintf(tmp, sizeof(tmp), "%s/covers", DEFAULT_PATH);
  mkdir(tmp, S_IRWXU);
  snprintf(tmp, sizeof(tmp), "%s/covers/%s", DEFAULT_PATH, sys_dir);
  mkdir(tmp, S_IRWXU);

  /* always a JPEG, scaled down if it is bigger than a cover needs */
  if (cover_path_ext(dst, sizeof(dst), DEFAULT_PATH, sys_dir, rom_name, "jpg"))
    ok = gxCoverSaveJpg(in, dst);

  /* the cover was saved: the other kinds the game had would be shown before it */
  for (i = 0; ok && (i < 3); i++)
    if (cover_path_ext(tmp, sizeof(tmp), DEFAULT_PATH, sys_dir, rom_name, exts[i]) && strcmp(tmp, dst))
      remove(tmp);
  fclose(in);

  gxCoverIndexReset();
  GUI_MsgBoxClose();
  if (!ok)
    GUI_WaitPrompt("Set Custom Cover", "Cannot save the cover");
  return ok;
}
#endif

static gui_image dir_icon;
static gui_image bar_over;

/*****************************************************************************/
/*  GUI Descriptor                                                           */
/*****************************************************************************/
static gui_menu menu_selector =
{
  "Game Selection",
  -1,-1,
  0,0,16,0,
  NULL,
  NULL,
  bg_filesel,
  {&action_cancel, &action_select},
  {&arrow_up,&arrow_down},
  selector_cb
};


static void selector_cb(void)
{
  int i;
  char text[MAXPATHLEN];
  int yoffset = 108;

  /* Draw browser array */
  gxDrawRectangle(15, 108, 358, 26, 127, (GXColor)BG_COLOR_1);
  gxDrawRectangle(15, 134, 358, 26, 127, (GXColor)BG_COLOR_2);
  gxDrawRectangle(15, 160, 358, 26, 127, (GXColor)BG_COLOR_1);
  gxDrawRectangle(15, 186, 358, 26, 127, (GXColor)BG_COLOR_2);
  gxDrawRectangle(15, 212, 358, 26, 127, (GXColor)BG_COLOR_1);
  gxDrawRectangle(15, 238, 358, 26, 127, (GXColor)BG_COLOR_2);
  gxDrawRectangle(15, 264, 358, 26, 127, (GXColor)BG_COLOR_1);
  gxDrawRectangle(15, 290, 358, 26, 127, (GXColor)BG_COLOR_2);
  gxDrawRectangle(15, 316, 358, 26, 127, (GXColor)BG_COLOR_1);
  gxDrawRectangle(15, 342, 358, 26, 127, (GXColor)BG_COLOR_2);

  /* Draw Files list */
  for (i = offset; (i < (offset + 10)) && (i < maxfiles); i++)
  {
    if (i == selection)
    {
      /* selection bar */
      gxDrawTexture(bar_over.texture,bar_over.x,yoffset+bar_over.y,bar_over.w,bar_over.h,255);

      /* scrolling text */
      if ((string_offset/SCROLL_SPEED) >= strlen(filelist[i].filename))
      {
        string_offset = 0;
      }

      if (string_offset)
      {
        sprintf(text,"%s ",filelist[i].filename+string_offset/SCROLL_SPEED);
        strncat(text, filelist[i].filename, string_offset/SCROLL_SPEED);
      }
      else
      {
        strcpy(text, filelist[i].filename);
      }

      /* print text */
      if (filelist[i].flags)
      {
        /* directory icon */
        gxDrawTexture(dir_icon.texture,dir_icon.x,yoffset+dir_icon.y,dir_icon.w,dir_icon.h,255);
        if (FONT_write(text,18,dir_icon.x+dir_icon.w+6,yoffset+22,bar_over.w-dir_icon.w-26,(GXColor)WHITE))
        {
          /* text scrolling */
          string_offset ++;
        }
      }
      else
      {
        if (FONT_write(text,18,26,yoffset+22,bar_over.w-20,(GXColor)WHITE))
        {
          /* text scrolling */
          string_offset ++;
        }
      }
    }
    else
    {
      if (filelist[i].flags)
      {
        /* directory icon */
        gxDrawTexture(dir_icon.texture,dir_icon.x,yoffset+dir_icon.y,dir_icon.w,dir_icon.h,255);
        FONT_write(filelist[i].filename,18,dir_icon.x+dir_icon.w+6,yoffset+22,bar_over.w-dir_icon.w-26,(GXColor)WHITE);
      }
      else
      {
        FONT_write(filelist[i].filename,18,26,yoffset+22,bar_over.w-20,(GXColor)WHITE);
      }
    }

    yoffset += 26;
  }

#ifdef HW_WUP
  /* the buttons of the bottom row, between Back (left) and the A button
     (right): the device (Y), and X for Choose Folder or Set Cover. In the
     middle of the screen, and not over the texts of Back and A. */
  {
    struct { gx_texture **key; const u8 *png; char text[40]; } btn[2];
    int n = 0, i, total = 0, x;
    int lo = action_cancel.x + action_cancel.w + 6 + FONT_getWidth(action_cancel.comment, 16) + 16;
    int hi = action_select.x - 6 - FONT_getWidth(action_select.comment, 16) - 16;

    if (image_mode)
    {
      /* the images are on the SD card or on the USB drive */
      btn[n].key = &key_y;
      btn[n].png = Key_Y_wii_png;
      sprintf(btn[n].text, "Device [%s]", place_name(dir_device(GetCurrentDirectory())));
      n++;
    }
    else if (device_btn)
    {
      btn[n].key = &key_y;
      btn[n].png = Key_Y_wii_png;
      sprintf(btn[n].text, "Device [%s]", place_name(browse_device_get(sel_type)));
      n++;
    }
    if (pick_folder)
    {
      btn[n].key = &key_x;
      btn[n].png = Key_X_wii_png;
      strcpy(btn[n].text, "Use this folder");
      n++;
    }
    else if (cover_btn_ok && !image_mode && (maxfiles > 0) && !filelist[selection].flags)
    {
      btn[n].key = &key_x;
      btn[n].png = Key_X_wii_png;
      strcpy(btn[n].text, "Custom Cover");
      n++;
    }

    for (i = 0; i < n; i++)
      total += 34 + FONT_getWidth(btn[i].text, 16) + ((i > 0) ? 20 : 0);

    /* too wide for the room: the device button keeps only its name, [SD] or [USB] */
    if ((n > 1) && (total > hi - lo) && !strncmp(btn[0].text, "Device [", 8))
    {
      memmove(btn[0].text, btn[0].text + 7, strlen(btn[0].text + 7) + 1);
      total = 0;
      for (i = 0; i < n; i++)
        total += 34 + FONT_getWidth(btn[i].text, 16) + ((i > 0) ? 20 : 0);
    }

    /* in the middle of the screen, or in the middle of the room that Back and A leave */
    x = 320 - total / 2;
    if ((x < lo) || (x + total > hi))
      x = lo + ((hi - lo) - total) / 2;
    if (x < lo) x = lo;

    foot_count = 0;
    for (i = 0; i < n; i++)
    {
      if (i > 0) x += 20;
      foot_x0[foot_count] = x;
      foot_x1[foot_count] = x + 34 + FONT_getWidth(btn[i].text, 16);
      foot_key[foot_count++] = (btn[i].key == &key_y) ? FOOT_Y : FOOT_X;
      if (!*btn[i].key)
        *btn[i].key = gxTextureOpenPNG(btn[i].png, 0);
      if (*btn[i].key)
        gxDrawTexture(*btn[i].key, x, 422, 28, 28, 255);
      FONT_write(btn[i].text, 16, x + 34, 422 + (28 - 16) / 2 + 16, 640, (GXColor)WHITE);
      x += 34 + FONT_getWidth(btn[i].text, 16);
    }
  }
#endif
}  
  

/****************************************************************************
 * FileSelector
 *
 * Browse directories and select a file from the file listing
 * return ROM size
 *
 ****************************************************************************/ 
int FileSelector(int type)
{
  short p;
  int i;
  int old = -1;
  char fname[MAXPATHLEN];
  FILE *snap;
  gui_menu *m = &menu_selector;

  int has_cover = 0;
  int offset_ = -1;
  int selection_ = -1;
  int maxfiles_ = -1;

#ifdef HW_RVL
  int x,y;
  gui_butn *button;
#endif

#ifdef HW_WUP
  sel_type = type;
  /* the device button is for the browsers of a system, in the settings that switch places */
  device_btn = (type >= 0) && (type < FILETYPE_MAX) && bd_is_cycling(config.l_device);
  cover_btn_ok = (type >= 0) && (type < FILETYPE_MAX) && !pick_folder;
  image_mode = 0;
  SetImageFilter(0);
#endif

  /* Background overlay */
  if (config.bg_overlay)
  {
    bg_filesel[1].state |= IMAGE_VISIBLE;
  }
  else
  {
    bg_filesel[1].state &= ~IMAGE_VISIBLE;
  }

  /* Hide all cartridge labels */
  for (i=0; i<FILETYPE_MAX; i++)
  {
    bg_filesel[9+i].data = NULL;
    bg_filesel[9+i].state  &= ~IMAGE_VISIBLE;
  }
  set_snap_area(-1);
  bg_filesel[COVER_IMG].texture = NULL;  /* closed with the menu */
  bg_filesel[COVER_IMG].state &= ~IMAGE_VISIBLE;
  cover_on = 0;
  cover_wait = 0;
  back_streak = 0;
  labels_hidden = 0;
  /* a cover shown the last time hid the TV noise (or the blank disc): back */
  bg_filesel[7].state |= IMAGE_VISIBLE;
  cover_skip_sel = -1;
  cover_serial++;
#ifdef HW_WUP
  gxCoverIndexReset();  /* the covers that exist, read again */
#endif

  /* System ROM selection */
  if (type >= FILETYPE_MAX)
  {
    /* Save current ROM browser */
    offset_ = offset;
    maxfiles_ = maxfiles;
    selection_ = selection;

    /* Initialize ROM browser */
    maxfiles = ParseDirectory();
    selection = offset = 0;
    while (selection < maxfiles)
    {
      if (strstr(CONFIG_SYS_ROM(type-FILETYPE_MAX), filelist[selection].filename))
      {
        offset = selection;
        while ((offset > (maxfiles - 10)) && (offset > 0))
        {
          offset--;
        }
        break;
      }
      selection++;
    }

    /* By default, select first file in directory if ROM is not found */
    if (selection >= maxfiles)
    {
      selection = 0;
    }

    /* Set menu title and cartridge label type */
    switch (type - FILETYPE_MAX)
    {
      case 0:
      {
        strcpy(m->title,"Sega CD (USA) BIOS Selection");
        type = FILETYPE_MD;
        break;
      }

      case 1:
      {
        strcpy(m->title,"Mega CD (PAL) BIOS Selection");
        type = FILETYPE_MD;
        break;
      }

      case 2:
      {
        strcpy(m->title,"Mega CD (JAP) BIOS Selection");
        type = FILETYPE_MD;
        break;
      }

      case 3:
      {
        strcpy(m->title,"Mega Drive/Genesis BootROM Selection");
        type = FILETYPE_MD;
        break;
      }

      case 4:
      {
        strcpy(m->title,"Master System (USA) BootROM Selection");
        type = FILETYPE_MS;
        break;
      }

      case 5:
      {
        strcpy(m->title,"Master System (PAL) BootROM Selection");
        type = FILETYPE_MS;
        break;
      }

      case 6:
      {
        strcpy(m->title,"Master System (JAP) BootROM Selection");
        type = FILETYPE_MS;
        break;
      }

      case 7:
      {
        strcpy(m->title,"Game Gear BootROM Selection");
        type = FILETYPE_GG;
        break;
      }

      case 8:
      {
        strcpy(m->title,"Game Genie ROM Selection");
        type = FILETYPE_MD;
        break;
      }

      case 9:
      {
        strcpy(m->title,"Action Replay (Pro) ROM Selection");
        type = FILETYPE_MD;
        break;
      }

      case 10:
      {
        strcpy(m->title,"Sonic & Knuckles ROM Selection");
        type = FILETYPE_MD;
        break;
      }

      case 11:
      {
        strcpy(m->title,"Sonic 2 & Knuckles ROM Selection");
        type = FILETYPE_MD;
        break;
      }

      case 12:
      {
        strcpy(m->title,"32X 68000 BIOS Selection");
        type = FILETYPE_32X;
        break;
      }

      case 13:
      {
        strcpy(m->title,"32X Master SH-2 BIOS Selection");
        type = FILETYPE_32X;
        break;
      }

      case 14:
      {
        strcpy(m->title,"32X Slave SH-2 BIOS Selection");
        type = FILETYPE_32X;
        break;
      }
    }
  }
  else
  {
    /* reset menu title */
    strcpy(m->title, "Game Selection");
#ifdef HW_WUP
    if (pick_folder)
      strcpy(m->title, "Choose Cover Folder");
#endif
  }

  /* Set default helper for Back button */
  strcpy(m->helpers[0]->comment, "Exit");

  /* Check if we are not browsing recent file list */
  if (type >= 0)
  {
    /* Select cartridge type */
    bg_filesel[9 + type].data = Cart_png[type];
    bg_filesel[9 + type].state |= IMAGE_VISIBLE;
    set_snap_area(type);

    /* Get current directory */
    char *dir = GetCurrentDirectory();

    /* Get current directory name length */
    int size = strlen(dir);

    /* Check if we are not in Root directory */
    if (size > 1)
    {
      if (dir[size - 2] != ':')
      {
        /* Update helper for Back button */
        strcpy(m->helpers[0]->comment, "Back");
      }
    }

    /* Initialize directory icon */
    dir_icon.texture = gxTextureOpenPNG(Browser_dir_png,0);
    dir_icon.w = dir_icon.texture->width;
    dir_icon.h = dir_icon.texture->height;
    dir_icon.x = 26;
    dir_icon.y = (26 - dir_icon.h)/2;
  }

  /* Initialize selection bar */
  bar_over.texture = gxTextureOpenPNG(Overlay_bar_png,0);
  bar_over.w = bar_over.texture->width;
  bar_over.h = bar_over.texture->height;
  bar_over.x = 16;
  bar_over.y = (26 - bar_over.h)/2;

  /* Initialize Menu */
  GUI_InitMenu(m);
  string_offset = 0;

  while (1)
  {
#ifdef HW_WUP
    /* Set Cover: the image under the bar, in the frame of the cover */
    if (image_mode && (old != selection))
    {
      old = selection;
      string_offset = 0;
      cover_wait = 0;
      cover_serial++;
      if ((maxfiles > 0) && !filelist[selection].flags)
      {
        char path[MAXPATHLEN];
        snprintf(path, sizeof(path), "%s%s", GetCurrentDirectory(), filelist[selection].filename);
        gxCoverRequestPath(cover_serial, path);
      }
      else
      {
        cover_hide();
      }
    }
    else
#endif
    /* ROM file snapshot/database */
    if (old != selection)
    {
      /* close any screenshot texture first */
      gxTextureClose(&bg_filesel[8].texture);
      bg_filesel[8].state &= ~IMAGE_VISIBLE;

      /* a game with a cover shows only the cover (the one of the game before
         stays until the new one is loaded); the others show the label and the
         screenshot */
      has_cover = 0;
#ifdef HW_WUP
      if (!filelist[selection].flags && (cover_skip_sel != selection))
      {
        int ct = (type < 0) ? history.entries[recent_index(selection)].filetype : type;
        has_cover = gxCoverExists(Cart_dir[ct], filelist[selection].filename);
      }
#endif
      if (!has_cover && (cover_on || labels_hidden))
      {
        /* a cover hid the label and the TV noise: show them again */
        if (cover_on)
          cover_hide();
        labels_hidden = 0;
        bg_filesel[7].state |= IMAGE_VISIBLE;
        if (type >= 0) bg_filesel[9 + type].state |= IMAGE_VISIBLE;
      }

      old = selection;
      string_offset = 0;
      cover_wait = 0;
      cover_serial++;

      if (!filelist[selection].flags)
      {
        int ctype = type;

        /* recent game list -> variable game types */
        if (type < 0)
        {
          /* check if game type has changed */
          type = history.entries[recent_index(selection)].filetype;
          if (!(bg_filesel[9 + type].state & IMAGE_VISIBLE))
          {
            /* hide all cartridge labels */
            for (i=0; i<FILETYPE_MAX; i++)
            {
              gxTextureClose(&bg_filesel[9 + i].texture);
              bg_filesel[9 + i].state &= ~IMAGE_VISIBLE;
            }

            /* open cartridge label texture */
            bg_filesel[9 + type].texture = gxTextureOpenPNG(Cart_png[type],0);

            /* show selected cartridge label */
            bg_filesel[9 + type].state |= IMAGE_VISIBLE;
            set_snap_area(type);
          }

          /* default screenshot file path */
          sprintf(fname,"%s/snaps/%s/%s", DEFAULT_PATH, Cart_dir[type], filelist[selection].filename);

          /* restore recent type flag */
          ctype = history.entries[recent_index(selection)].filetype;
          type = -1;
        }
        else
        {
          /*  default screenshot file path */
          sprintf(fname,"%s/snaps/%s/%s", DEFAULT_PATH, Cart_dir[type], filelist[selection].filename);
        }

        /* remove original file extension */
        i = strlen(fname) - 1;
        while ((i > 0) && (fname[i] != '.')) i--;
        if (i > 0) fname[i] = 0;

        /* add PNG file extension */
        strcat(fname, ".png");

        /* try to load screenshot file */
        snap = has_cover ? NULL : fopen(fname, "rb");
        if (snap)
        {
          bg_filesel[8].texture = gxTextureOpenPNG(0,snap);
          if (bg_filesel[8].texture)
          {
            /* Sega CD game: the screenshot is the round label of the disc */
            if (bg_filesel[7].data == Disc_cd_png)
            {
              gxTextureRound(bg_filesel[8].texture, bg_filesel[8].w, bg_filesel[8].h, CD_LABEL_R, CD_HOLE_R);
            }
            bg_filesel[8].state |= IMAGE_VISIBLE;
          }
          fclose(snap);
        }

        /* cover: requested a moment after the selection stops (cover_wait) */
        if (has_cover)
          cover_hide_labels();
#ifdef HW_WUP
        if (has_cover)
#endif
        {
          strcpy(cover_wait_dir, Cart_dir[ctype]);
          strncpy(cover_wait_name, filelist[selection].filename, MAXPATHLEN - 1);
          cover_wait_name[MAXPATHLEN - 1] = 0;
          cover_wait = COVER_DELAY;
        }
      }
    }

    /* the selection has stayed on a game: its cover */
    if ((cover_wait > 0) && (--cover_wait == 0))
    {
#ifdef HW_WUP
      gxCoverRequest(cover_serial, cover_wait_dir, cover_wait_name);
      /* the games next to it, ready for the next step (not in the recent list,
         where the games are of any system) */
      if (type >= 0)
      {
        const char *pre[2] = {NULL, NULL};
        int k, n = 0;
        for (k = 0; k < 2; k++)
        {
          int i = selection + (k ? -1 : 1);
          if ((i >= 0) && (i < maxfiles) && !filelist[i].flags && gxCoverExists(Cart_dir[type], filelist[i].filename))
            pre[n++] = filelist[i].filename;
        }
        if (n) gxCoverPrefetch(cover_wait_dir, pre[0], pre[1]);
      }
#else
      if (cover_show(cover_wait_dir, cover_wait_name))
        cover_hide_labels();
#endif
    }

#ifdef HW_WUP
    /* a cover loaded in the meantime */
    {
      int rid, rw = 0, rh = 0;
      gx_texture *rtex = NULL;
      int r = gxCoverPoll(&rid, &rtex, &rw, &rh);
      if (r && (rid == cover_serial))
      {
        if (r == 1)
        {
          cover_install(rtex, rw, rh);
          cover_hide_labels();
        }
#ifdef HW_WUP
        else if (image_mode)
        {
          /* Set Cover: not an image the browser can show */
          cover_hide();
        }
#endif
        else
        {
          /* no usable cover: the label and the screenshot, as for a game without one */
          cover_skip_sel = selection;
          old = -1;
        }
      }
      else if (r == 1)
      {
        gxTextureClose(&rtex);
      }
    }
#endif

#ifdef HW_WUP
    /* Set Cover: Back cancels at the root of the device */
    if (image_mode)
      strcpy(m->helpers[0]->comment, dir_is_root(GetCurrentDirectory()) ? "Cancel" : "Back");
#endif

    /* update Action button helper */
    if (m->selected != -1)
    {
      /* out of focus */
      strcpy(action_select.comment,"");
    }
    else if (filelist[selection].flags)
    {
      /* this is a directory */
      strcpy(action_select.comment,"Open Directory");
    }
    else
    {
      /* this is a ROM file */
#ifdef HW_WUP
      if (image_mode)
      {
        /* Set Cover: this image */
        strcpy(action_select.comment,"Custom Cover");
      }
      else
#endif
      if (offset_ != -1)
      {
        /* System ROM browser */
        strcpy(action_select.comment,"Select File");
      }
      else
      {
        /* Normal ROM browser */
        strcpy(action_select.comment,"Load File");
      }
    }
 
    /* Draw menu*/
    GUI_DrawMenu(m);

#ifdef HW_RVL
    if (Shutdown)
    {
      gxTextureClose(&bar_over.texture);
      gxTextureClose(&dir_icon.texture);
      gxTextureClose(&w_pointer);
      GUI_DeleteMenu(m);
      GUI_FadeOut();
      shutdown();
      SYS_ResetSystem(SYS_POWEROFF, 0, 0);
    }
    else if (m_input.ir.valid)
    {
      /* get cursor position */
      x = m_input.ir.x;
      y = m_input.ir.y;

      /* draw wiimote pointer */
      GUI_DrawPointer(x, y);

      /* ensure we are in the selectable area */
      if ((x < 380) && (y >= 108) && (y <= 368))
      {
        /* find selected item */
        selection = (y - 108) / 26;
        if (selection > 9) selection = 9;
        selection += offset;
        if (selection >= maxfiles) selection = old;

        /* reset selection */
        m->selected = -1;
      }
      else
      {
        /* disable selection */
        m->selected = m->max_buttons + 2;

        /* find selected button */
        for (i=0; i<2; i++)
        {
          button = m->arrows[i];
          if (button)
          {
            if (button->state & BUTTON_VISIBLE)
            {
              if ((x>=button->x)&&(x<=(button->x+button->w))&&(y>=button->y)&&(y<=(button->y+button->h)))
              {
                m->selected = m->max_buttons + i;
                break;
              }
            }
          }
        }
      }
    }
    else
    {
      /* reset selection */
      m->selected = -1;
    }
#endif

    /* copy EFB to XFB */
    gxSetScreen();

    p = m_input.keys;
    GUI_PlayerInput(&p);

#ifdef HW_WUP
    /* a tap with the touch screen on a key of the bottom row is that key */
    if ((p & PAD_BUTTON_A) && m_input.ir.valid && wiiu_pointer_is_touch() && (m->selected == (m->max_buttons + 2)))
    {
      int f = GUI_FooterHit(m, x, y);
      for (i = 0; !f && (i < foot_count); i++)
        if ((x >= (foot_x0[i] - 10)) && (x <= (foot_x1[i] + 10)) && (y >= 412) && (y <= 460))
          f = foot_key[i];
      if (f == FOOT_A)
        m->selected = -1;
      else if (f)
      {
        p &= ~PAD_BUTTON_A;
        p |= (f == FOOT_B) ? PAD_BUTTON_B : ((f == FOOT_X) ? PAD_BUTTON_X : PAD_BUTTON_Y);
      }
    }
#endif

    /* highlight next item */
    if (p & PAD_BUTTON_DOWN)
    {
      selection++;
      if (selection >= maxfiles)
        selection = offset = 0;
      else if (selection >= (offset + 10))
        offset++;
    }

    /* highlight previous item */
    else if (p & PAD_BUTTON_UP)
    {
      selection--;
      if (selection < 0)
      {
        selection = maxfiles - 1;
        offset = maxfiles - 10;
        if (offset < 0) offset = 0;
      }
      else if (selection < offset)
        offset --;
    }

    /* go back one page */
    else if (p & (PAD_TRIGGER_L | PAD_BUTTON_LEFT)) 
    {
      if (maxfiles >= 10)
      {
        selection -= 10;
        if (selection < 0)
        {
          /* first page */
          selection = offset = 0;
        }
        else if (selection < offset)
        {
          /* previous page */
          offset -= 10;
          if (offset < 0) offset = 0;
        }
      }
    }

    /* go forward one page */
    else if (p & (PAD_TRIGGER_R | PAD_BUTTON_RIGHT))
    {
      if (maxfiles >= 10)
      {
        selection += 10;
        if (selection > maxfiles - 1)
        {
          /* last page */
          selection = maxfiles - 1;
          offset = maxfiles - 10;
        }
        else if (selection >= (offset + 10))
        {
          /* next page */
          offset += 10;
          if (offset > (maxfiles - 10)) offset = maxfiles - 10;
        }
      }
    }

#ifdef HW_WUP
    /* Set Cover: HOME, or Back at the root of the device, goes back to the games */
    else if (image_mode && ((p & PAD_TRIGGER_Z) || ((p & PAD_BUTTON_B) && dir_is_root(GetCurrentDirectory()))))
    {
      image_leave(m);
      old = -1;
    }
#endif

    /* quit */
    else if (p & PAD_TRIGGER_Z)
    {
      /* System ROM selection */
      if (offset_ != -1)
      {
        /* restore current ROM browser */
        offset = offset_;
        maxfiles = maxfiles_;
        selection = selection_;
      }

      gxTextureClose(&bar_over.texture);
      gxTextureClose(&dir_icon.texture);
      GUI_DeleteMenu(m);
      return -1;
    }

#ifdef HW_WUP
    /* Choose Folder: the folder being shown */
    else if (pick_folder && (p & PAD_BUTTON_X))
    {
      gxTextureClose(&bar_over.texture);
      gxTextureClose(&dir_icon.texture);
      GUI_DeleteMenu(m);
      return -2;
    }
#endif

#ifdef HW_WUP
    /* Set Cover: X on a game picks an image for it */
    else if (cover_btn_ok && !image_mode && (p & PAD_BUTTON_X) && (maxfiles > 0) && !filelist[selection].flags)
    {
      image_enter(m, type);
      old = -1;
    }
    /* Set Cover: Y changes the device of the images */
    else if (image_mode && (p & PAD_BUTTON_Y))
    {
      string_offset = 0;
      image_switch_device();
      old = -1;
    }
#endif

#ifdef HW_WUP
    /* change device (USB and SD + USB settings) */
    else if ((p & PAD_BUTTON_Y) && device_btn && !image_mode && (offset_ == -1))
    {
      u32 max = 0;
      string_offset = 0;
      back_streak = 0;
      if (device_switch(type, &max))
      {
        /* new list: the last folder of this system on that device */
        maxfiles = max;
        selection = offset = 0;
        old = -1;
        {
          /* Back button: up one directory, or exit from the root */
          char *dir = GetCurrentDirectory();
          int size = strlen(dir);
          strcpy(m->helpers[0]->comment, ((size > 1) && (dir[size - 2] != ':')) ? "Back" : "Exit");
        }
      }
      else if (max)
      {
        /* back on the same list (the folder is reloaded) */
        maxfiles = max;
        selection = offset = 0;
        old = -1;
      }
    }
#endif

#ifdef HW_WUP
    /* Set Cover: the image under the bar is the cover of the game */
    else if (image_mode && (p & PAD_BUTTON_A) && (maxfiles > 0) && !filelist[selection].flags)
    {
      char src[MAXPATHLEN];
      snprintf(src, sizeof(src), "%s%s", GetCurrentDirectory(), filelist[selection].filename);
      if (cover_set(src, Cart_dir[image_ctype], image_game))
      {
        cover_skip_sel = -1;
        image_leave(m);
      }
      old = -1;
    }
#endif

    /* previous directory */
    else if (p & PAD_BUTTON_B)
    {
      string_offset = 0;

      /* recent ROM list */
      if (type < 0)
      {
        /* exit */
        gxTextureClose(&bar_over.texture);
        gxTextureClose(&dir_icon.texture);
        GUI_DeleteMenu(m);
        return -1;
      }

      /* the first Back of a climb: this is the folder to remember */
#ifdef HW_WUP
      if (!back_streak && (offset_ == -1) && !image_mode)
#else
      if (!back_streak && (offset_ == -1))
#endif
      {
        strncpy(back_start_dir, GetCurrentDirectory(), MAXPATHLEN - 1);
        back_start_dir[MAXPATHLEN - 1] = 0;
        back_streak = 1;
      }

      /* update browser directory (and get current folder)*/
      if (UpdateDirectory(1, prev_folder))
      {
        /* get directory entries */
        maxfiles = ParseDirectory();

        /* Get current directory */
        char *dir = GetCurrentDirectory();

        /* current directory name length */
        int size = strlen(dir);

        /* Adjust helper for back button */
        if ((size > 1) && (dir[size - 2] != ':'))
        {
          /* Back button goes up one directory */
          strcpy(m->helpers[0]->comment, "Back");
        }
        else
        {
          /* Back button exits from root directory */
          strcpy(m->helpers[0]->comment, "Exit");
        }

        /* clear selection by default */
        selection = offset = 0;
        old = -1;

        /* select previous directory */
        for (i=0; i<maxfiles; i++)
        {
          if ((filelist[i].flags) && !strcmp(prev_folder,filelist[i].filename))
          {
            selection = i;
            while (i  >= (offset + 10))
            {
              offset += 10;
              if (offset > (maxfiles - 10)) offset = maxfiles - 10;
            }
            break;
          }
        }
      }
      else
      {
        /* leaving from the root after going up: the folder to open next
           time is where the climb started */
        if (back_streak && (offset_ == -1) && back_start_dir[0])
        {
          strcpy(GetCurrentDirectory(), back_start_dir);

          /* the selection was in the list of the root: the folder opens at its top */
          selection = offset = 0;
        }
        back_streak = 0;

        /* System ROM selection */
        if (offset_ != -1)
        {
          /* restore current ROM browser */
          offset = offset_;
          maxfiles = maxfiles_;
          selection = selection_;
        }

        /* Exit */
        gxTextureClose(&bar_over.texture);
        gxTextureClose(&dir_icon.texture);
        GUI_DeleteMenu(m);
        return -1;
      }
    }

    /* open selected file or directory */
    else if (p & PAD_BUTTON_A)
    {
      string_offset = 0;
      back_streak = 0;

      /* ensure we are in focus area */
      if (m->selected < m->max_buttons)
      {
        if (filelist[selection].flags)
        {
          /* get new directory */
          UpdateDirectory(0, filelist[selection].filename);

          /* get directory entries */
          maxfiles = ParseDirectory();

          /* clear selection by default */
          selection = offset = 0;
          old = -1;
        }
        else
        {
          int ret;

#ifdef HW_WUP
          /* Choose Folder: a file of the folder picks it */
          if (pick_folder)
          {
            gxTextureClose(&bar_over.texture);
            gxTextureClose(&dir_icon.texture);
            GUI_DeleteMenu(m);
            return -2;
          }
#endif

          /* System ROM selection */
          if (offset_ != -1)
          {
            /* return ROM file index */
            ret = selection;

            /* restore current ROM browser */
            offset = offset_;
            maxfiles = maxfiles_;
            selection = selection_;
          }
          else
          {
            /* load ROM file from device then return ROM size (zero if an error occured) */
            ret = LoadFile(selection);
#ifdef HW_WUP
            /* the folder of the game is saved now, so the browser opens there
               the next time even if the emulator is not closed properly */
            if (ret > 0)
              config_save();
#endif
          }

          /* exit menu */
          gxTextureClose(&bar_over.texture);
          gxTextureClose(&dir_icon.texture);
          GUI_DeleteMenu(m);
          return ret;
        }
      }

#ifdef HW_RVL
      /* arrow buttons selected */
      else if (m->selected == m->max_buttons)
      {
        /* up arrow */
        selection--;
        if (selection < 0)
        {
          selection = maxfiles - 1;
          offset = selection - 10 + 1;
        }
        if (selection < offset) offset -= 10;
        if (offset < 0) offset = 0;
      }
      else if (m->selected == (m->max_buttons+1))
      {
        /* down arrow */
        selection++;
        if (selection == maxfiles)
          selection = offset = 0;
        if ((selection - offset) >= 10)
          offset += 10;
      }
#endif
    }
  }
}

void ClearSelector(u32 max)
{
  maxfiles = max;
  offset = 0;
  selection = 0;
}

void UpdateSelector(u32 max)
{
  maxfiles = max;
  if ((selection >= maxfiles) || (offset >= maxfiles) || (selection < offset))
  {
    offset = 0;
    selection = 0;
  }
}

#ifdef HW_WUP
/****************************************************************************
 * FolderSelector
 *
 * Download Covers, Choose Folder: the browser of a system, but it picks the
 * folder it shows (X, or A on a file) instead of loading a game. out is the
 * folder, "sd:/Sega CD/". The last folder of the system, where the ROM
 * browser opens, is left as it was. Returns 1 if a folder was picked.
 ****************************************************************************/
int FolderSelector(int type, char *out, size_t size)
{
  char keep[2][MAXPATHLEN];
  int dev, picked = 0;

  for (dev = TYPE_SD; dev <= TYPE_USB; dev++)
    snprintf(keep[dev], MAXPATHLEN, "%s", CONFIG_LASTDIR(type, dev));

  if (OpenDirectory(browse_device_get(type), type))
  {
    pick_folder = 1;
    if (FileSelector(type) == -2)
    {
      snprintf(out, size, "%s", GetCurrentDirectory());
      picked = 1;
    }
    pick_folder = 0;
  }

  for (dev = TYPE_SD; dev <= TYPE_USB; dev++)
    snprintf(CONFIG_LASTDIR(type, dev), MAXPATHLEN, "%s", keep[dev]);

  return picked;
}
#endif
