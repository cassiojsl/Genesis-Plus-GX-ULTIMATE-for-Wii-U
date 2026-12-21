/*
 * file_load.c
 * 
 *  File loading support
 *
 *  Copyright Eke-Eke (2008-2021)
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
#include "file_load.h"
#include "gui.h"
#include "history.h"
#include "filesel.h"
#include "file_slot.h"
#include "pico32x.h"
#ifdef HW_WUP
#include "cheevos.h"
#endif
#include "romext.h"

#include <errno.h>
#include <sys/stat.h>
#include <iso9660.h>
#ifdef HW_WUP
#include "wiiu_bridge.h"
#include "browsedev.h"
#endif
#ifdef HW_RVL
#include <di/di.h>
#else
#include <ogc/dvd.h>
#endif

char rom_filename[256];

/* device root directories */
#ifdef HW_RVL
#ifdef HW_WUP
static const char rootdir[TYPE_RECENT][10] = {"sd:/","usb:/","dvd:/"};

/* the place of the ROM browser, 0 until the device button moves it, else
   TYPE_SD + 1 or TYPE_USB + 1: one for all the systems, or one for each one
   (config.l_per_system) */
static int browse_device[FILETYPE_MAX + 1];

/* where the place of a system is kept: its own, or the shared one */
static int browse_slot(int type)
{
  if (type >= FILETYPE_MAX) type -= FILETYPE_MAX;  /* Choose Folder of a system */
  if (config.l_per_system && (type >= 0) && (type < FILETYPE_MAX))
    return type;
  return FILETYPE_MAX;
}

int browse_device_get(int type)
{
  int slot;
  if (!bd_is_cycling(config.l_device))
    return bd_start(config.l_device);
  slot = browse_slot(type);
  if (!browse_device[slot])
  {
    /* SD + USB: the place used last time (config.l_place, or the one of the
       system), the USB drive only if it can be read now */
    int place = (slot < FILETYPE_MAX) ? config.l_place_sys[slot] : config.l_place;
    browse_device[slot] = TYPE_SD + 1;
    if ((place == TYPE_USB) && wiiu_usb_mount())
      browse_device[slot] = TYPE_USB + 1;
  }
  return browse_device[slot] - 1;
}

void browse_device_set(int type, int device)
{
  int slot = browse_slot(type);
  if ((device != TYPE_SD) && (device != TYPE_USB))
    return;
  browse_device[slot] = device + 1;
  if (slot < FILETYPE_MAX)
    config.l_place_sys[slot] = device;  /* saved with the settings */
  else
    config.l_place = device;
}

void browse_device_reset(void)
{
  memset(browse_device, 0, sizeof(browse_device));
}

/* the saves folder: on the SD card, or on the FAT32 USB drive with the Saves
   Device setting on USB (s_device 1). If the drive is not there the SD card is used. */
static int usb_saves_state = 0;  /* 0 not tried, 1 ready, 2 not available */

void saves_base_reset(void)
{
  usb_saves_state = 0;
}

const char *saves_base(void)
{
  static const char *const dirs[] = {"", "/wiiu", "/wiiu/apps", DEFAULT_PATH, DEFAULT_PATH "/saves",
                                     DEFAULT_PATH "/saves/md", DEFAULT_PATH "/saves/ms", DEFAULT_PATH "/saves/gg",
                                     DEFAULT_PATH "/saves/sg", DEFAULT_PATH "/saves/32x", DEFAULT_PATH "/saves/cd"};
  if (config.s_device != 1)
    return DEFAULT_PATH;

  if (usb_saves_state == 0)
  {
    if (wiiu_usb_mount())
    {
      unsigned int i;
      char path[MAXPATHLEN];
      for (i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++)
      {
        snprintf(path, sizeof(path), "usb:%s", dirs[i]);
        if (path[strlen(path) - 1] != '/' && dirs[i][0])
          mkdir(path, S_IRWXU);
      }
      usb_saves_state = 1;
    }
    else
      usb_saves_state = 2;
  }
  return (usb_saves_state == 1) ? "usb:" DEFAULT_PATH : DEFAULT_PATH;
}
#else
static const char rootdir[TYPE_RECENT][10] = {"sd:/","usb:/","dvd:/"};
#endif
#else
static const char rootdir[TYPE_RECENT][10] = {"/","dvd:/"};
#endif

/* DVD interface */
#ifdef HW_RVL
static DISC_INTERFACE* dvd = (DISC_INTERFACE*) &__io_wiidvd;
#else
static DISC_INTERFACE* dvd = (DISC_INTERFACE*) &__io_gcdvd;
#endif

/* current directory */
static char *fileDir;

/* current device */
static int deviceType = -1;

/* Wii U, Set Cover: the list has the folders and the images only */
static int image_filter = 0;

void SetImageFilter(int on)
{
  image_filter = on;
}

static int is_image(const char *name)
{
  const char *dot = strrchr(name, '.');
  return dot && (!strcasecmp(dot, ".png") || !strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg"));
}

/* current file type */
static int fileType = -1;

#ifdef HW_WUP
/* the system of the list being read (FILETYPE_*), -1 for every file (System
   ROM selection): only its game files are shown with Show All Files OFF */
static int listType = -1;
#endif

/* DVD interface status flags */
static u8 dvdInited = 0;
static u8 dvdMounted = 0;

/***************************************************************************
 * MountDVD
 *
 * return 0 on error, 1 on success
 ***************************************************************************/ 
static int MountDVD(void)
{
  GUI_MsgBoxOpen("Information", "Mounting DVD ...",1);

  /* initialize DVD interface if needed */
  if (!dvdInited)
  {
#ifdef HW_RVL
    DI_Init();
#else
    DVD_Init();

#endif
    dvdInited = 1;
  }    

  /* check if DVD is already mounted */
  if (dvdMounted)
  {
		/* unmount DVD */
    ISO9660_Unmount("dvd:");
    dvdMounted = 0;
  }

#ifdef HW_RVL
  /* on Wii, disc presence can be checked before attempting to mount it */
  if(!dvd->isInserted())
  {
    GUI_WaitPrompt("Error","No Disc inserted !");
    return 0;
  }
#endif

  /* mount DVD */
  if(!ISO9660_Mount("dvd",dvd))
  {
#ifndef HW_RVL
    /* on Gamecube, disc presence can only be checked after attempting to mount it */
    if(!dvd->isInserted(dvd))
    {
      GUI_WaitPrompt("Error","No Disc inserted !");
      return 0;
    }
#endif
    GUI_WaitPrompt("Error","Disc can not be read !");
    return 0;
  }

  /* DVD is mounted */
  dvdMounted = 1;

  GUI_MsgBoxClose();
  return 1;
}

/***************************************************************************
 * FileSortCallback (thanks to Marty Disibio)
 *
 * Quick sort callback to sort file entries with the following order:
 *   .
 *   ..
 *   <dirs>
 *   <files>
 ***************************************************************************/ 
static int FileSortCallback(const void *f1, const void *f2)
{
  /* Special case for implicit directories */
  if(((FILEENTRIES *)f1)->filename[0] == '.' || ((FILEENTRIES *)f2)->filename[0] == '.')
  {
    if(strcmp(((FILEENTRIES *)f1)->filename, ".") == 0) { return -1; }
    if(strcmp(((FILEENTRIES *)f2)->filename, ".") == 0) { return 1; }
    if(strcmp(((FILEENTRIES *)f1)->filename, "..") == 0) { return -1; }
    if(strcmp(((FILEENTRIES *)f2)->filename, "..") == 0) { return 1; }
  }
  
  /* If one is a file and one is a directory the directory is first. */
  if(((FILEENTRIES *)f1)->flags && !((FILEENTRIES *)f2)->flags) return -1;
  if(!((FILEENTRIES *)f1)->flags  && ((FILEENTRIES *)f2)->flags) return 1;
  
  return strcasecmp(((FILEENTRIES *)f1)->filename, ((FILEENTRIES *)f2)->filename);
}

/***************************************************************************
 * UpdateDirectory
 *
 * Update current browser directory
 * return zero if going up while in root
 * when going up, return previous dir name
 ***************************************************************************/ 
int UpdateDirectory(bool go_up, char *dirname)
{
  /* go up to parent directory */
  if (go_up)
  {
    int size=0;
    char temp[MAXPATHLEN];

    /* determine last folder name length */
    strcpy(temp, fileDir);
    char *test= strtok(temp,"/");
    while (test != NULL)
    {
      size = strlen(test);
      strcpy(dirname,test);
      test = strtok(NULL,"/");
    }

    /* check if we already are at root directory */
    size = strlen(fileDir) - size - 1;
    if (!size) return 0;

    /* remove last folder from path */
    fileDir[size] = 0;
  }
  else
  {
    /* by default, simply append folder name */
    strncat(fileDir, (const char *)dirname, MAXPATHLEN - strlen(fileDir) - 2);
    strcat(fileDir, "/");
  }

  return 1;
}

/***************************************************************************
 * ParseDirectory
 *
 * List files into one directory
 ***************************************************************************/ 
int ParseDirectory(void)
{
  int nbfiles = 0;

  /* open directory */
  DIR *dir = opendir(fileDir);
  if (dir == NULL)
  {
    return -1;
  }

  struct dirent *entry = NULL;

  /* list entries */
  do
  {
    errno = 0;
    /* next entry */
    entry = readdir(dir);
    if (entry == NULL)
    {
      continue;
    }

    /* Set Cover: only folders and images */
    if (image_filter && (entry->d_type != DT_DIR) && !is_image(entry->d_name))
    {
      continue;
    }

    /* filter entries */
#ifdef HW_WUP
    if (!image_filter && (entry->d_type != DT_DIR) && config.game_files_only && (listType >= 0) &&
        !romext_match(listType, entry->d_name))
    {
      continue;
    }
#endif
    if ((entry->d_name[0] != '.') 
       && strncasecmp(".wav", &entry->d_name[strlen(entry->d_name) - 4], 4) 
       && strncasecmp(".ogg", &entry->d_name[strlen(entry->d_name) - 4], 4) 
       && strncasecmp(".mp3", &entry->d_name[strlen(entry->d_name) - 4], 4))
    {
      memset(&filelist[nbfiles], 0, sizeof (FILEENTRIES));
      sprintf(filelist[nbfiles].filename,"%s",entry->d_name);
      if (entry->d_type == DT_DIR)
      {
        filelist[nbfiles].flags = 1;
      }
      nbfiles++;
    }
  }
  while ((entry != NULL || errno == EOVERFLOW) && (nbfiles < MAXFILES));

  /* close directory */
  closedir(dir);

  /* Sort the file list */
  qsort(filelist, nbfiles, sizeof(FILEENTRIES), FileSortCallback);

  return nbfiles;
}

/****************************************************************************
 * LoadFile
 *
 * This function will load a game file into the ROM buffer.
 * This functions return the actual size of data copied into the buffer
 *
 ****************************************************************************/ 
int LoadFile(int selection) 
{
  int size, cd_mode1, filetype;
  char filename[MAXPATHLEN];

  /* file path */
  char *filepath = (deviceType == TYPE_RECENT) ? history.entries[recent_index(selection)].filepath : fileDir;

  /* full filename */
  sprintf(filename, "%s%s", filepath, filelist[selection].filename);

  /* DVD hot swap  */
#ifndef HW_WUP
  if (!strncmp(filepath, rootdir[TYPE_DVD], strlen(rootdir[TYPE_DVD])))
  {
    /* Check if file is still accessible */
    struct stat filestat;
    if(stat(filename, &filestat) != 0)
    {
      /* If not, try to mount DVD */
      if (!MountDVD()) return 0;
    }
  }
#endif

  /* open message box */
  GUI_MsgBoxOpen("Information", "Loading game...", 1);

  /* Sega 32X game (from the 32X list, a .32x file, a Mega CD 32X disc or a
     recent 32X game): PicoDrive runs it (gx/pico32x.c). Not while the virtual
     CD tray of a Mega CD game is open: the disc goes into that game. */
  if ((deviceType == TYPE_RECENT) ? (history.entries[recent_index(selection)].filetype == FILETYPE_32X)
                                  : ((fileType == FILETYPE_32X) ||
                                     (!((system_hw == SYSTEM_MCD) && (cdd.status == CD_OPEN)) && pico32x_is_32x_file(filename))))
  {
    /* auto-save the game being left */
    slot_autosave(config.s_default,config.s_device);

    if (!pico32x_load(filename))
    {
      GUI_MsgBoxClose();
      GUI_WaitPrompt("Error", pico32x_last_error()[0] ? pico32x_last_error() : "Unable to load 32X game");
      return 0;
    }

#ifdef HW_WUP
    cheevos_set_game_path(filename);
#endif

    /* game basename (for screenshot & save files) */
    sprintf(rom_filename,"32x/%s",filelist[selection].filename);
    int i = strlen(rom_filename) - 1;
    while ((i > 0) && (rom_filename[i] != '.')) i--;
    if (i > 0) rom_filename[i] = 0;

    history_add_file(filepath, filelist[selection].filename, FILETYPE_32X);
    if (deviceType == TYPE_RECENT) deviceType = -1;
    GUI_MsgBoxClose();
    return 1;
  }

  /* no cartridge or CD game loaded */
  size = cd_mode1 = 0;

  /* check if virtual CD tray was open */
  if ((system_hw == SYSTEM_MCD) && (cdd.status == CD_OPEN))
  {
    /* swap CD image file in (without changing region, system,...) */
    size = cdd_load(filename, (char *)(cdc.ram));

    /* check if a cartridge is currently loaded  */
    if (scd.cartridge.boot)
    {
      /* CD Mode 1 */
      cd_mode1 = size;
    }
    else
    {
      /* update game informations from CD image file header */
      getrominfo((char *)(cdc.ram));
    }
  }

  /* no CD image file loaded */
  if (!size)
  {
    /* close CD tray to force system reset */
    cdd.status = NO_DISC;

    /* load game file */
    size = load_rom(filename);
  }

  if (size > 0)
  {
#ifdef HW_WUP
    /* RetroAchievements: the file (not the CD of a cartridge in Mode 1) */
    if (!cd_mode1)
      cheevos_set_game_path(filename);
#endif

    /* do not update game basename if a CD was loaded with a cartridge (Mode 1) */
    if (cd_mode1)
    {
      /* add CD image file to history list */
      filetype = 1;
    }
    else
    {
      /* auto-save previous game state */
      slot_autosave(config.s_default,config.s_device);

      /* a 32X game was running: PicoDrive is not needed any more */
      pico32x_unload();

      /* update game basename (for screenshot, save & cheat files) */
      if (romtype & SYSTEM_SMS)
      {
        /* Master System ROM file */
        filetype = 2;
        sprintf(rom_filename,"ms/%s",filelist[selection].filename);
      }
      else if (romtype & SYSTEM_GG)
      {
        /* Game Gear ROM file */
        filetype = 3;
        sprintf(rom_filename,"gg/%s",filelist[selection].filename);
      }
      else if (romtype == SYSTEM_SG)
      {
        /* SG-1000 ROM file */
        filetype = 4;
        sprintf(rom_filename,"sg/%s",filelist[selection].filename);
      }
      else if (romtype == SYSTEM_MCD)
      {
        /* CD image file */
        filetype = 1;
        sprintf(rom_filename,"cd/%s",filelist[selection].filename);
      }
      else
      {
        /* by default, Genesis ROM file */
        filetype = 0;
        sprintf(rom_filename,"md/%s",filelist[selection].filename);
      }

      /* remove file extension */
      int i = strlen(rom_filename) - 1;
      while ((i > 0) && (rom_filename[i] != '.')) i--;
      if (i > 0) rom_filename[i] = 0;
    }

    /* add/move the file to the top of the history. */
    history_add_file(filepath, filelist[selection].filename, filetype);

    /* recent file list may have changed */
    if (deviceType == TYPE_RECENT) deviceType = -1;

    /* close message box */
    GUI_MsgBoxClose();

    /* valid image has been loaded */
    return 1;
  }

  GUI_WaitPrompt("Error", "Unable to load game");
  return 0;
}

/****************************************************************************
 * OpenDir
 *
 * Function to open a directory and load ROM file list.
 ****************************************************************************/ 

/* the recent games shown are the ones that can be started: a game of the USB
   drive is not in the list while the ROM Load Device is SD only, and is back
   when USB is on again. recent_map: the line of the list -> the history entry */
static int recent_map[NUM_HISTORY_ENTRIES];

int recent_index(int selection)
{
  return ((selection >= 0) && (selection < NUM_HISTORY_ENTRIES)) ? recent_map[selection] : selection;
}

static int recent_usable(const char *filepath)
{
#ifdef HW_WUP
  if (!strncmp(filepath, "usb:", 4))
    return (config.l_device == TYPE_USB) || (config.l_device == TYPE_MODE_ALL);
#endif
  return 1;
}

int OpenDirectory(int device, int type)
{
  int max = 0;

  if (device == TYPE_RECENT)
  {
    /* fetch history list */
    int i;
    for(i=0; i < NUM_HISTORY_ENTRIES; i++)
    {
      if(history.entries[i].filepath[0] > 0)
      {
        if (!recent_usable(history.entries[i].filepath))
          continue;
        recent_map[max] = i;
        filelist[max].flags = 0;
        strncpy(filelist[max].filename,history.entries[i].filename, MAXJOLIET-1);
        filelist[max].filename[MAXJOLIET-1] = '\0';
        max++;
      }
      else
      {
        /* Found the end of the list. */
        break;
      }
    }
  }
  else
  {
#ifdef HW_WUP
    /* USB drive: mounted when first needed, FAT12/16/32 only */
    if (device == TYPE_USB)
    {
      if (!wiiu_usb_mount())
      {
        GUI_WaitPrompt("USB", (wiiu_usb_last_error() == 2) ? "USB drive is not FAT32 (Wii U format not supported)" :
                                                              "No FAT32 USB drive found");
        return 0;
      }
    }
#endif

    /* only DVD hot swap is supported */
#ifdef HW_WUP
    if (0)
#else
    if (device == TYPE_DVD)
#endif
    {
      /* try to access root directory */
      DIR *dir = opendir(rootdir[TYPE_DVD]);
      if (dir == NULL)
      {
        /* mount DVD */
        if (!MountDVD()) return 0;
        deviceType = -1;
      }
      else
      {
        closedir(dir);
      }
    }

#ifdef HW_WUP
    listType = (type < FILETYPE_MAX) ? type : -1;
#endif

    /* System ROM selection */
    if (type >= FILETYPE_MAX)
    {
      /* allocate temporary directory */
      fileDir = malloc(MAXPATHLEN);
      if (!fileDir)
      {
        GUI_WaitPrompt("Error","Unable to allocate memory !");
        return 0;
      }

      /* extract System ROM directory */
      strcpy(fileDir, CONFIG_SYS_ROM(type-FILETYPE_MAX));
      int i = strlen(fileDir) - 1;
      while (fileDir[i] != '/')
        i--;
      fileDir[i+1] = 0;
    }
    else
    {
      /* parse last ROM type directory on selected device */
      fileDir = CONFIG_LASTDIR(type, device);
    }
    
    max = ParseDirectory();
    if (max <= 0)
    {
      /* parse root directory */
      strcpy(fileDir, rootdir[device]);
      max = ParseDirectory();
      if (max < 0)
      {
        GUI_WaitPrompt("Error","Unable to open directory !");
        return 0;
      }
      deviceType = -1;
    }
  }

  if (max == 0)
  {
    GUI_WaitPrompt("Error","No files found !");
    return 0;
  }

  /* check if device or file type has changed */
  if ((device != deviceType) || (type != fileType))
  {
    /* reset device type */
    deviceType = device;

    /* make sure we are not selecting System ROM file */
    if (type < FILETYPE_MAX)
    {
      /* reset file type */
      fileType = type;

      /* reset File selector */
      ClearSelector(max);
    }
  }
  else if (type < FILETYPE_MAX)
  {
    /* same system and device: the list is read again, and it may not be the
       folder that was left (Back from the root opens the folder where the
       climb started), so the selection is kept only if it is still in it */
    UpdateSelector(max);
  }

  return max;
}

char *GetCurrentDirectory(void)
{
  return fileDir;
}