/****************************************************************************
 *  coverdl.c
 *
 *  Wii U: Options > Menu > Download Covers.
 *
 *  For each system, the games without a cover in the last folder the ROM
 *  browser used, or in the folder chosen for the system (Choose Folder: the
 *  ROM browser picks it, covers/folders.ini keeps it), two levels of
 *  subfolders, get the box
 *  art of the libretro-thumbnails repository of the system on GitHub, saved as
 *  covers/<system>/<game>.png. The box art is first downloaded straight by the
 *  name of the file (a No-Intro name is the name of its box art). Only for the
 *  games not found that way, the list of the box arts comes from the GitHub
 *  API (two requests per system, 60 an hour without an account; kept in
 *  covers/.cache/<system>.idx for when GitHub refuses), and which box art is
 *  the one of a game is chosen in gx/utils/covermatch.c. Every download and
 *  its result go to covers/download.log.
 ****************************************************************************/

#ifdef HW_WUP

#include "shared.h"
#include "gui.h"
#include "font.h"
#include "file_load.h"
#include "cover.h"
#include "covermatch.h"
#include "coverdl.h"
#include "filesel.h"
#include "wiiu_bridge.h"

#include <dirent.h>
#include <sys/stat.h>
#include <ctype.h>
#include <stdarg.h>
#include <time.h>

#define CD_MAX_GAMES  4000         /* games looked at for a system */
#define CD_MAX_INDEX  (8 << 20)    /* answer of the GitHub API */
#define CD_MAX_IMAGE  (16 << 20)   /* a box art */
#define CD_SCAN_DEPTH 2            /* subfolders of the last folder */

typedef struct
{
  const char *dir;   /* covers/<dir> */
  const char *name;  /* shown */
  const char *repo;  /* github.com/libretro-thumbnails/<repo> */
  const char *exts;  /* game files, " ext " */
} cd_system;

static const cd_system systems[FILETYPE_MAX] =
{
  {"md",  "Mega Drive",    "Sega_-_Mega_Drive_-_Genesis",     " md gen smd bin zip "},
  {"cd",  "Mega CD",       "Sega_-_Mega-CD_-_Sega_CD",        " cue chd iso "},
  {"ms",  "Master System", "Sega_-_Master_System_-_Mark_III", " sms zip "},
  {"gg",  "Game Gear",     "Sega_-_Game_Gear",                " gg zip "},
  {"sg",  "SG-1000",       "Sega_-_SG-1000",                  " sg sc zip "},
  {"32x", "32X",           "Sega_-_32X",                      " 32x zip "}
};

typedef struct
{
  char **items;
  int count, size;
} strlist;

static int list_add(strlist *l, const char *s)
{
  if (l->count == l->size)
  {
    int size = l->size ? (l->size * 2) : 256;
    char **items = realloc(l->items, size * sizeof(char *));
    if (!items) return 0;
    l->items = items;
    l->size = size;
  }
  if (!(l->items[l->count] = strdup(s))) return 0;
  l->count++;
  return 1;
}

static void list_free(strlist *l)
{
  int i;
  for (i = 0; i < l->count; i++) free(l->items[i]);
  free(l->items);
  memset(l, 0, sizeof(*l));
}

/* the message box is 316 pixels wide: a longer text ends with "..." */
static void fit_text(char *s, int size)
{
  size_t n = strlen(s);
  if (FONT_getWidth(s, size) <= 296) return;
  while (n > 3)
  {
    n--;
    strcpy(s + n, "...");
    if (FONT_getWidth(s, size) <= 296) return;
  }
}

static int cancelled(void)
{
  return (m_input.keys & PAD_BUTTON_B) != 0;
}

/* covers/download.log: what was looked for and why it failed */
static FILE *dl_log_file;
static char dl_first_error[160];

static void dl_log(const char *fmt, ...)
{
  va_list ap;
  if (!dl_log_file) return;
  va_start(ap, fmt);
  vfprintf(dl_log_file, fmt, ap);
  va_end(ap);
  fputc('\n', dl_log_file);
  fflush(dl_log_file);
}

static void dl_error(const char *what)
{
  if (!dl_first_error[0]) snprintf(dl_first_error, sizeof(dl_first_error), "%s", what);
}

/****************************************************************************
 * The games without a cover
 ****************************************************************************/

static const char *file_ext(const char *name)
{
  const char *dot = strrchr(name, '.');
  return dot ? dot + 1 : "";
}

static int ext_ok(const char *name, const char *exts)
{
  char e[8];
  const char *ext = file_ext(name);
  int i;
  size_t n = strlen(ext);
  if (!n || (n > 4)) return 0;
  e[0] = ' ';
  for (i = 0; i < (int)n; i++) e[i + 1] = tolower((unsigned char)ext[i]);
  e[n + 1] = ' ';
  e[n + 2] = 0;
  return strstr(exts, e) != NULL;
}

/* games[] are full paths; the file name is after the last / */
static const char *base_name(const char *path)
{
  const char *s = strrchr(path, '/');
  return s ? s + 1 : path;
}

static int already_listed(const strlist *games, const char *name)
{
  int i;
  for (i = 0; i < games->count; i++)
    if (!strcmp(base_name(games->items[i]), name)) return 1;
  return 0;
}

/* a zip can be a game of any cartridge system: when the folders of two
   systems are the same, a zip with a cover in one system is a game of that
   system, not looked for in the others */
static int has_cover(const cd_system *sys, const char *name)
{
  int t;
  if (gxCoverExists(sys->dir, name)) return 1;
  if (strcasecmp(file_ext(name), "zip")) return 0;
  for (t = 0; t < FILETYPE_MAX; t++)
    if (gxCoverExists(systems[t].dir, name)) return 1;
  return 0;
}

static void scan_dir(const char *path, int depth, const cd_system *sys, strlist *games)
{
  DIR *dir = opendir(path);
  struct dirent *e;
  char full[MAXPATHLEN];

  if (!dir) return;
  while ((e = readdir(dir)) && (games->count < CD_MAX_GAMES))
  {
    size_t len = strlen(path);
    if (e->d_name[0] == '.') continue;
    snprintf(full, sizeof(full), "%s%s%s", path, (len && (path[len - 1] == '/')) ? "" : "/", e->d_name);
    if (e->d_type == DT_DIR)
    {
      if (depth > 0) scan_dir(full, depth - 1, sys, games);
    }
    else if (ext_ok(e->d_name, sys->exts) &&
             !has_cover(sys, e->d_name) &&
             !already_listed(games, e->d_name))
    {
      list_add(games, full);
    }
  }
  closedir(dir);
}

/* "sd:/", "usb:/": the whole card or drive, with the games of other consoles
   and anything else in the same formats (cue, chd, zip): not looked at */
static int is_root(const char *dir)
{
  const char *colon = strchr(dir, ':');
  const char *p = colon ? colon + 1 : dir;
  while (*p == '/') p++;
  return *p == 0;
}

/****************************************************************************
 * The title in the game's header
 ****************************************************************************/

static int read_start(const char *path, unsigned char *buf, size_t size)
{
  FILE *f = fopen(path, "rb");
  size_t n;
  if (!f) return 0;
  n = fread(buf, 1, size, f);
  fclose(f);
  return (int)n;
}

static int header_title(const char *path, char *out, size_t size)
{
  unsigned char buf[0x400];
  const char *ext = file_ext(path);
  int n;

  /* zip and chd are compressed, smd is interleaved */
  if (!strcasecmp(ext, "zip") || !strcasecmp(ext, "chd") || !strcasecmp(ext, "smd")) return 0;

  if (!strcasecmp(ext, "cue"))
  {
    /* the first track: FILE "name.bin" BINARY */
    char cue[2048], track[MAXPATHLEN];
    char *p, *q;
    n = read_start(path, (unsigned char *)cue, sizeof(cue) - 1);
    if (n <= 0) return 0;
    cue[n] = 0;
    p = strstr(cue, "FILE");
    if (!p || !(p = strchr(p, '"')) || !(q = strchr(p + 1, '"'))) return 0;
    *q = 0;
    snprintf(track, sizeof(track), "%.*s%s", (int)(base_name(path) - path), path, p + 1);
    n = read_start(track, buf, sizeof(buf));
  }
  else
  {
    n = read_start(path, buf, sizeof(buf));
  }
  return (n > 0) && cm_header_title(buf, n, out, size);
}

/****************************************************************************
 * The box arts of a system
 ****************************************************************************/

/* a JSON string (p after its opening quote) to UTF-8; returns the character
   after the closing quote */
static const char *json_string(const char *p, char *out, size_t size)
{
  size_t n = 0;
  while (*p && (*p != '"'))
  {
    unsigned long c = (unsigned char)*p++;
    if (c == '\\')
    {
      c = (unsigned char)*p++;
      switch (c)
      {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'r': c = '\r'; break;
        case 'b': c = '\b'; break;
        case 'f': c = '\f'; break;
        case 'u':
        {
          char hex[5] = {0};
          strncpy(hex, p, 4);
          c = strtoul(hex, NULL, 16);
          p += strlen(hex);
          if ((c >= 0xD800) && (c < 0xDC00) && (p[0] == '\\') && (p[1] == 'u'))
          {
            unsigned long lo;
            strncpy(hex, p + 2, 4);
            lo = strtoul(hex, NULL, 16);
            if ((lo >= 0xDC00) && (lo < 0xE000))
            {
              c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
              p += 6;
            }
          }
          break;
        }
        case 0: p--; c = 0; break;
        default: break; /* \" \\ \/ */
      }
      if (c >= 0x80)
      {
        char u[4];
        int k, len;
        if (c < 0x800) { u[0] = 0xC0 | (c >> 6); u[1] = 0x80 | (c & 0x3F); len = 2; }
        else if (c < 0x10000) { u[0] = 0xE0 | (c >> 12); u[1] = 0x80 | ((c >> 6) & 0x3F); u[2] = 0x80 | (c & 0x3F); len = 3; }
        else { u[0] = 0xF0 | (c >> 18); u[1] = 0x80 | ((c >> 12) & 0x3F); u[2] = 0x80 | ((c >> 6) & 0x3F); u[3] = 0x80 | (c & 0x3F); len = 4; }
        for (k = 0; k < len; k++) if (n + 1 < size) out[n++] = u[k];
        continue;
      }
    }
    if (c && (n + 1 < size)) out[n++] = (char)c;
  }
  out[n] = 0;
  return (*p == '"') ? p + 1 : p;
}

/* the next "key": "value" of a JSON text */
static const char *json_next(const char *p, const char *key, char *out, size_t size)
{
  char pat[32];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  while ((p = strstr(p, pat)))
  {
    p += strlen(pat);
    while (isspace((unsigned char)*p)) p++;
    if (*p != ':') continue;
    p++;
    while (isspace((unsigned char)*p)) p++;
    if (*p != '"') continue;
    return json_string(p + 1, out, size);
  }
  return NULL;
}

static void index_path(char *out, size_t size, const cd_system *sys)
{
  snprintf(out, size, "%s/covers/.cache/%s.idx", DEFAULT_PATH, sys->dir);
}

static void index_save(const cd_system *sys, const strlist *names)
{
  char path[MAXPATHLEN];
  FILE *f;
  int i;
  snprintf(path, sizeof(path), "%s/covers/.cache", DEFAULT_PATH);
  mkdir(path, 0777);
  index_path(path, sizeof(path), sys);
  if (!(f = fopen(path, "wb"))) return;
  for (i = 0; i < names->count; i++) fprintf(f, "%s\n", names->items[i]);
  fclose(f);
}

static int index_load(const cd_system *sys, strlist *names)
{
  char path[MAXPATHLEN], line[512];
  FILE *f;
  index_path(path, sizeof(path), sys);
  if (!(f = fopen(path, "rb"))) return 0;
  while (fgets(line, sizeof(line), f))
  {
    line[strcspn(line, "\r\n")] = 0;
    if (line[0]) list_add(names, line);
  }
  fclose(f);
  return names->count > 0;
}

/* 1 with the list, 0 if GitHub refused (the hourly limit), -1 other errors */
static int index_fetch(const cd_system *sys, strlist *names)
{
  char url[256], path[512], sha[64];
  unsigned char *data;
  size_t len;
  const char *p;
  int code;

  /* the root of the repository, for the Named_Boxarts folder */
  snprintf(url, sizeof(url), "https://api.github.com/repos/libretro-thumbnails/%s/git/trees/HEAD", sys->repo);
  code = wiiu_net_get(url, &data, &len, CD_MAX_INDEX);
  if (code != 200)
  {
    dl_log("  list %s: %s", url, wiiu_net_error());
    dl_error(wiiu_net_error());
    free(data);
    return ((code == 403) || (code == 429)) ? 0 : -1;
  }
  sha[0] = 0;
  p = (const char *)data;
  while ((p = json_next(p, "path", path, sizeof(path))))
  {
    if (!strcmp(path, "Named_Boxarts"))
    {
      json_next(p, "sha", sha, sizeof(sha));
      break;
    }
  }
  free(data);
  if (!sha[0])
  {
    dl_log("  list %s: no Named_Boxarts folder (%u bytes)", url, (unsigned)len);
    dl_error("list of covers: no Named_Boxarts");
    return -1;
  }

  /* the box arts */
  snprintf(url, sizeof(url), "https://api.github.com/repos/libretro-thumbnails/%s/git/trees/%s", sys->repo, sha);
  code = wiiu_net_get(url, &data, &len, CD_MAX_INDEX);
  if (code != 200)
  {
    dl_log("  list %s: %s", url, wiiu_net_error());
    dl_error(wiiu_net_error());
    free(data);
    return ((code == 403) || (code == 429)) ? 0 : -1;
  }
  p = (const char *)data;
  while ((p = json_next(p, "path", path, sizeof(path))))
  {
    size_t n = strlen(path);
    if ((n > 4) && !strcasecmp(path + n - 4, ".png"))
    {
      path[n - 4] = 0;
      list_add(names, path);
    }
  }
  free(data);
  dl_log("  list: %d covers (%u bytes)", names->count, (unsigned)len);
  return (names->count > 0) ? 1 : -1;
}

/****************************************************************************
 * A box art
 ****************************************************************************/

static void url_file(char *out, size_t size, const cd_system *sys, const char *file)
{
  static const char hex[] = "0123456789ABCDEF";
  size_t n = (size_t)snprintf(out, size, "https://raw.githubusercontent.com/libretro-thumbnails/%s/HEAD/Named_Boxarts/", sys->repo);
  for (; *file && (n + 4 < size); file++)
  {
    unsigned char c = (unsigned char)*file;
    if (isalnum(c) || (c == '-') || (c == '_') || (c == '.') || (c == '~'))
    {
      out[n++] = c;
    }
    else
    {
      out[n++] = '%';
      out[n++] = hex[c >> 4];
      out[n++] = hex[c & 15];
    }
  }
  out[n] = 0;
}

static int is_png(const unsigned char *d, size_t len)
{
  return (len > 8) && !memcmp(d, "\x89PNG\r\n\x1a\n", 8);
}

/* 1 saved, 0 not on GitHub, -1 error, -2 stopped with B */
static int download_cover(const cd_system *sys, const char *thumb, const char *rom_name)
{
  char url[1024], file[512], path[MAXPATHLEN];
  unsigned char *data;
  size_t len;
  FILE *f;
  int code, ok;

  snprintf(file, sizeof(file), "%s.png", thumb);
  url_file(url, sizeof(url), sys, file);
  code = wiiu_net_get(url, &data, &len, CD_MAX_IMAGE);
  if ((code != 200) && cancelled())
  {
    free(data);
    return -2;
  }

  /* a link of git: its text is the name of the box art it is the same as */
  if ((code == 200) && !is_png(data, len) && (len < 400) && !memchr(data, 0, len))
  {
    char target[400];
    size_t n = len;
    memcpy(target, data, n);
    while (n && isspace((unsigned char)target[n - 1])) n--;
    target[n] = 0;
    free(data);
    url_file(url, sizeof(url), sys, base_name(target));
    code = wiiu_net_get(url, &data, &len, CD_MAX_IMAGE);
    if ((code != 200) && cancelled())
    {
      free(data);
      return -2;
    }
  }

  if ((code != 200) || !is_png(data, len))
  {
    if (code == 200)
    {
      dl_log("  %s: not a PNG (%u bytes)", url, (unsigned)len);
      dl_error("the answer is not a PNG");
    }
    else if (code != 404)
    {
      dl_log("  %s: %s", url, wiiu_net_error());
      dl_error(wiiu_net_error());
    }
    else
    {
      dl_log("  %s: not found", url);
    }
    free(data);
    return (code == 404) ? 0 : -1;
  }

  if (!cover_path_ext(path, sizeof(path), DEFAULT_PATH, sys->dir, rom_name, "png"))
  {
    dl_log("  path too long for %s", rom_name);
    dl_error("path of the cover too long");
    free(data);
    return -1;
  }
  ok = 0;
  if ((f = fopen(path, "wb")))
  {
    ok = (fwrite(data, 1, len, f) == len);
    if (fclose(f)) ok = 0;
    if (!ok) remove(path);
  }
  free(data);
  if (ok)
  {
    dl_log("  saved %s (%u bytes)", path, (unsigned)len);
  }
  else
  {
    dl_log("  cannot write %s", path);
    dl_error("cannot write the cover file");
  }
  return ok ? 1 : -1;
}

/****************************************************************************
 * Options > Menu > Download Covers
 ****************************************************************************/

/* the cover of a game file by its name: "<name without extension>.png" */
static void file_thumb(const char *rom, char *thumb, size_t size)
{
  char name[512];
  const char *dot = strrchr(rom, '.');
  snprintf(name, sizeof(name), "%.*s", dot ? (int)(dot - rom) : (int)strlen(rom), rom);
  cm_thumb_name(name, thumb, size);
}

static void progress(int i, int n, const char *rom)
{
  char msg[128];
  snprintf(msg, sizeof(msg), "(%d/%d) %s", i, n, rom);
  if (strlen(msg) > 60) strcpy(msg + 57, "...");
  fit_text(msg, 18);
  GUI_MsgBoxUpdate(NULL, msg);
}

/* Download All: only is CD_ALL, else the system to download */
#define CD_ALL (-1)

/* The folder to look in for each system (Choose Folder): covers/folders.ini,
   a line "<covers dir>=<folder>" for each one; none: the last folder of the
   ROM browser */
static char cover_folder[FILETYPE_MAX][MAXPATHLEN];
static int folders_loaded;

static void folders_load(void)
{
  char path[MAXPATHLEN], line[MAXPATHLEN + 16];
  FILE *f;

  if (folders_loaded) return;
  folders_loaded = 1;
  snprintf(path, sizeof(path), "%s/covers/folders.ini", DEFAULT_PATH);
  if (!(f = fopen(path, "r"))) return;
  while (fgets(line, sizeof(line), f))
  {
    char *eq = strchr(line, '=');
    size_t n;
    int t;

    if (!eq) continue;
    *eq++ = 0;
    n = strlen(eq);
    while (n && ((eq[n - 1] == '\n') || (eq[n - 1] == '\r'))) eq[--n] = 0;
    for (t = 0; t < FILETYPE_MAX; t++)
      if (!strcmp(line, systems[t].dir))
        snprintf(cover_folder[t], sizeof(cover_folder[t]), "%s", eq);
  }
  fclose(f);
}

static void folders_save(void)
{
  char path[MAXPATHLEN];
  FILE *f;
  int t;

  snprintf(path, sizeof(path), "%s/covers/folders.ini", DEFAULT_PATH);
  if (!(f = fopen(path, "w"))) return;
  for (t = 0; t < FILETYPE_MAX; t++)
    if (cover_folder[t][0])
      fprintf(f, "%s=%s\n", systems[t].dir, cover_folder[t]);
  fclose(f);
}

/* "Folder: " and the end of a path that is too long for the window */
static void folder_text(char *out, size_t size, const char *path)
{
  const char *p = path;

  snprintf(out, size, "Folder: %s", p);
  while (*p && (FONT_getWidth(out, 16) > 340))
  {
    p++;
    snprintf(out, size, "Folder: ...%s", p);
  }
}

/* ROM Folders, one system: pick the folder the games are in (the ROM
   browser, X on the folder), or go back to the last folder of the ROM
   browser. B leaves. */
static void folder_window(gui_menu *parent, int type)
{
  char title[64], infos[256];
  char *items[2] = {"Choose Folder...", "Reset Folder"};
  int r;

  snprintf(title, sizeof(title), "%s: ROM Folder", systems[type].name);
  for (;;)
  {
    if (cover_folder[type][0])
      folder_text(infos, sizeof(infos), cover_folder[type]);
    else
      snprintf(infos, sizeof(infos), "Folder: last one of the ROM browser");

    r = GUI_OptionWindow(parent, title, infos, items, 2);
    if (r == 0)
    {
      char dir[MAXPATHLEN];
      int picked;

      GUI_DeleteMenu(parent);
      picked = FolderSelector(type, dir, sizeof(dir));
      GUI_InitMenu(parent);
      if (picked)
      {
        snprintf(cover_folder[type], sizeof(cover_folder[type]), "%s", dir);
        folders_save();
      }
    }
    else if (r == 1)
    {
      cover_folder[type][0] = 0;
      folders_save();
    }
    else
    {
      return;
    }
  }
}

/* Which system, two windows of four buttons (the option window has room
   for four): "More..." for the others, and Back from the second one. With
   folders, each button says if the system has a folder of its own (CUSTOM)
   or uses the last one of the ROM browser (AUTO). Returns the system, or -2
   for B. */
static int choose_system(gui_menu *parent, int folders)
{
  static const int type[2][3] = {{FILETYPE_MD, FILETYPE_CD, FILETYPE_MS},
                                 {FILETYPE_GG, FILETYPE_SG, FILETYPE_32X}};
  char text[2][3][48];
  char *items[2][4];
  char *title = folders ? "ROM Folders" : "Download Covers";
  int page = 0, i, j, r;

  for (i = 0; i < 2; i++)
  {
    for (j = 0; j < 3; j++)
    {
      const cd_system *sys = &systems[type[i][j]];
      if (folders)
        snprintf(text[i][j], sizeof(text[i][j]), "%s: %s", sys->name, cover_folder[type[i][j]][0] ? "CUSTOM" : "AUTO");
      else
        snprintf(text[i][j], sizeof(text[i][j]), "%s", sys->name);
      items[i][j] = text[i][j];
    }
  }
  items[0][3] = "More...";
  items[1][3] = "Back";

  for (;;)
  {
    r = GUI_OptionWindow(parent, title, "", items[page], 4);
    if (r < 0)
    {
      if (!page) return -2;
      page = 0;
    }
    else if (r < 3)
    {
      return type[page][r];
    }
    else
    {
      page = !page;
    }
  }
}

/* Download Covers: all the consoles, one of them, or the folders of the
   games of each one. Returns 1 to download (only is the system or CD_ALL),
   0 for B. */
static int download_window(gui_menu *parent, int *only)
{
  char *items[3] = {"Download All", "Download by System...", "ROM Folders..."};
  int r, type;

  for (;;)
  {
    r = GUI_OptionWindow(parent, "Download Covers", "", items, 3);
    if (r < 0) return 0;
    if (r == 0)
    {
      *only = CD_ALL;
      return 1;
    }
    if (r == 1)
    {
      type = choose_system(parent, 0);
      if (type != -2)
      {
        *only = type;
        return 1;
      }
    }
    else
    {
      while ((type = choose_system(parent, 1)) != -2)
        folder_window(parent, type);
    }
  }
}

void coverdl_run(gui_menu *parent)
{
  int type, saved = 0, missing = 0, errors = 0, limit = 0, stop = 0, total = 0, folders = 0;
  int only;
  char title[64], msg[128], path[MAXPATHLEN];
  time_t now;

  folders_load();
  if (!download_window(parent, &only))
    return;

  snprintf(path, sizeof(path), "%s/covers/download.log", DEFAULT_PATH);
  dl_log_file = fopen(path, "w");
  dl_first_error[0] = 0;
  now = time(NULL);
  dl_log("Download Covers (%s), console clock %s", (only == CD_ALL) ? "all consoles" : systems[only].name,
         asctime(localtime(&now)));

  GUI_MsgBoxOpen("Download Covers", "Connecting...", 1);
  if (!wiiu_net_init())
  {
    dl_log("no network connection");
    if (dl_log_file) fclose(dl_log_file);
    dl_log_file = NULL;
    GUI_WaitPrompt("Download Covers", "No network connection");
    return;
  }
  if (config.l_device != TYPE_SD)
  {
    wiiu_usb_mount();
  }
  else
  {
    /* a folder on the USB drive (Choose Folder) */
    for (type = 0; type < FILETYPE_MAX; type++)
      if (!strncmp(cover_folder[type], "usb:", 4))
      {
        wiiu_usb_mount();
        break;
      }
  }

  /* B stops it: between the games, and a transfer in course */
  GUI_MsgBoxHint("B: Cancel");
  wiiu_net_set_cancel(cancelled);

  for (type = 0; (type < FILETYPE_MAX) && !stop; type++)
  {
    const cd_system *sys = &systems[type];
    strlist games = {0}, names = {0};
    char **keys = NULL;
    int device, i, got, left;

    if ((only != CD_ALL) && (type != only)) continue;

    snprintf(title, sizeof(title), "Covers: %s", sys->name);
    GUI_MsgBoxUpdate(title, "Looking for games...");

    if (cover_folder[type][0])
    {
      /* the folder chosen for the system (Choose Folder) */
      scan_dir(cover_folder[type], CD_SCAN_DEPTH, sys, &games);
      folders++;
      dl_log("%s: %d games without a cover (folder \"%s\")", sys->name, games.count, cover_folder[type]);
    }
    else
    {
      /* the last folder of the system on the SD card and on the USB drive */
      for (device = TYPE_SD; device <= TYPE_USB; device++)
      {
        const char *dir = CONFIG_LASTDIR(type, device);
        if (dir[0] && !is_root(dir))
        {
          scan_dir(dir, CD_SCAN_DEPTH, sys, &games);
          folders++;
        }
      }
      dl_log("%s: %d games without a cover (folders \"%s\", \"%s\"; the root of a device is not looked at)",
             sys->name, games.count, CONFIG_LASTDIR(type, TYPE_SD), CONFIG_LASTDIR(type, TYPE_USB));
    }
    if (!games.count) continue;
    total += games.count;

    /* 1. straight by the file name: a No-Intro name is the name of its
       cover, no list needed */
    left = 0;
    for (i = 0; i < games.count; i++)
    {
      const char *rom = base_name(games.items[i]);
      char thumb[512];
      int r;

      if (cancelled())
      {
        stop = 1;
        break;
      }
      progress(i + 1, games.count, rom);

      file_thumb(rom, thumb, sizeof(thumb));
      dl_log("%s: %s", rom, thumb);
      r = download_cover(sys, thumb, rom);
      if (r == -2)
      {
        stop = 1;
        break;
      }
      if (r == 0)
      {
        left++;  /* looked for again in the list */
        continue;
      }
      if (r > 0) saved++;
      else errors++;
      free(games.items[i]);
      games.items[i] = NULL;
    }

    /* 2. the others (GoodTools names, a name of their own): the list of the
       covers, compared by title and by the title in the game's header */
    if (left && !stop)
    {
      GUI_MsgBoxUpdate(title, "Getting the list of covers...");
      got = index_fetch(sys, &names);
      if (cancelled())
      {
        stop = 1;
        list_free(&names);
      }
      else if (got > 0)
      {
        index_save(sys, &names);
      }
      else
      {
        if (!got) limit = 1;
        list_free(&names);
        if (index_load(sys, &names))
          dl_log("  list: %d covers saved before", names.count);
        else
          dl_log("  no list of the covers: %d games not found", left);
      }

      if (stop)
      {
        /* nothing more */
      }
      else if (names.count && (keys = malloc(names.count * sizeof(char *))))
      {
        int n = 0;
        for (i = 0; i < names.count; i++)
        {
          char key[256];
          cm_title_key(names.items[i], 0, key, sizeof(key));
          keys[i] = strdup(key);
          if (!keys[i]) keys[i] = strdup("");
        }

        for (i = 0; (i < games.count) && !stop; i++)
        {
          const char *rom;
          char header[64], thumb[512];
          int m, r;

          if (!games.items[i]) continue;
          if (cancelled())
          {
            stop = 1;
            break;
          }
          rom = base_name(games.items[i]);
          progress(++n, left, rom);

          m = cm_match(rom, header_title(games.items[i], header, sizeof(header)) ? header : NULL,
                       (const char *const *)names.items, (const char *const *)keys, names.count);
          file_thumb(rom, thumb, sizeof(thumb));
          if ((m < 0) || !strcmp(names.items[m], thumb))
          {
            dl_log("%s: no cover with this name or title", rom);
            missing++;
            continue;
          }
          dl_log("%s: %s", rom, names.items[m]);
          r = download_cover(sys, names.items[m], rom);
          if (r == -2)
          {
            stop = 1;
            break;
          }
          if (r > 0) saved++;
          else if (r == 0) missing++;
          else errors++;
        }

        for (i = 0; i < names.count; i++) free(keys[i]);
        free(keys);
      }
      else
      {
        missing += left;
      }
    }

    list_free(&names);
    list_free(&games);
  }

  wiiu_net_set_cancel(NULL);
  GUI_MsgBoxHint("");
  gxCoverIndexReset();  /* the covers that were saved show in the browser */
  dl_log("saved %d, not found %d, errors %d%s", saved, missing, errors, stop ? ", stopped" : "");
  if (dl_log_file) fclose(dl_log_file);
  dl_log_file = NULL;

  if (!total && !stop)
  {
    GUI_WaitPrompt("Download Covers", folders ? "All the games have a cover" :
                   (only == CD_ALL) ? "Load a game of each system first" : "Load a game of this system first");
    return;
  }
  if (errors)
    snprintf(msg, sizeof(msg), "Saved %d, not found %d, errors %d", saved, missing, errors);
  else
    snprintf(msg, sizeof(msg), "Saved %d, not found %d", saved, missing);
  if (limit && !saved)
    strcpy(msg, "Limit reached, try later");
  fit_text(msg, 18);
  GUI_WaitPrompt(stop ? "Download Covers: Stopped" : "Download Covers", msg);

  /* the reason of the errors (the details are in covers/download.log) */
  if (errors && dl_first_error[0])
  {
    snprintf(msg, sizeof(msg), "%.100s", dl_first_error);
    fit_text(msg, 18);
    GUI_WaitPrompt("Download Covers: Error", msg);
  }
}

#endif
