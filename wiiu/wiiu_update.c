/****************************************************************************
 *  Genesis Plus GX ULTIMATE - Wii U
 *
 *  Update from the GitHub releases (as WiiUStation does).
 *
 *  Asks the GitHub API for the latest release of the Wii U port, compares
 *  its tag (wiiu-v1.2.3) with this build's version (wiiu_app_version) and
 *  downloads the release's .wuhb to the data folder. The download runs in a
 *  thread so the menu can show its progress. The running app's file is
 *  locked while its bundle is mounted, so the new file takes its place when
 *  the app closes (wiiu_update_finish, from wiiu_exit): the bundle is
 *  unmounted through Aroma's RPX loader, the file is replaced and the app is
 *  started again.
 ****************************************************************************/

#include <SDL.h>
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <coreinit/dynload.h>

#include "wiiu_bridge.h"
#include "wiiu_update.h"
#include "cacert_pem.h"

#define UPDATE_API  "https://api.github.com/repos/cassiojsl/Genesis-Plus-GX-ULTIMATE-for-Wii-U/releases/latest"
#define SD_ROOT     "fs:/vol/external01"
#define DATA_DIR    SD_ROOT "/wiiu/apps/genplusultimate"   /* DEFAULT_PATH (gx/osd.h) */
#define STAGED      DATA_DIR "/update.bin"   /* a .bin: the Wii U Menu does not list it */
#define DEFAULT_APP "wiiu/apps/genplus_wiiu.wuhb"


/* the certificates built in, as wiiu_net.c does */
static void set_ca(CURL *c)
{
  static struct curl_blob ca;
  ca.data = (void *)cacert_pem;
  ca.len = cacert_pem_size;
  ca.flags = CURL_BLOB_NOCOPY;
  curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &ca);
  curl_easy_setopt(c, CURLOPT_CAPATH, NULL);
  curl_easy_setopt(c, CURLOPT_CAINFO, NULL);
}

/****************************************************************************
 * The release information
 ****************************************************************************/

/* the string value of "key": "..." from position from, escapes decoded */
static int json_str(const char *from, const char *key, char *out, size_t n)
{
  char pat[64];
  const char *p;
  size_t o = 0;

  out[0] = 0;
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  p = strstr(from, pat);
  if (!p) return 0;
  p = strchr(p + strlen(pat), ':');
  if (!p) return 0;
  p++;
  while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
  if (*p != '"') return 0;
  p++;
  while (*p && *p != '"' && o + 4 < n)
  {
    if ((unsigned char)*p >= 0x80)
    {
      /* UTF-8: the menu font has no more than ASCII here; dashes and
         quotes become their ASCII look, anything else a ? */
      const unsigned char *u = (const unsigned char *)p;
      if (u[0] == 0xE2 && u[1] == 0x80 && (u[2] == 0x93 || u[2] == 0x94)) out[o++] = '-';
      else if (u[0] == 0xE2 && u[1] == 0x80 && (u[2] == 0x98 || u[2] == 0x99)) out[o++] = '\'';
      else if (u[0] == 0xE2 && u[1] == 0x80 && (u[2] == 0x9C || u[2] == 0x9D)) out[o++] = '"';
      else out[o++] = '?';
      p++;
      while (((unsigned char)*p & 0xC0) == 0x80) p++;   /* the rest of the character */
      continue;
    }
    if (*p != '\\') { out[o++] = *p++; continue; }
    p++;
    switch (*p)
    {
      case 'n': out[o++] = '\n'; p++; break;
      case 'r': p++; break;
      case 't': out[o++] = ' '; p++; break;
      case 'u':
      {
        unsigned u = 0;
        int i;
        for (i = 1; i <= 4 && p[i]; i++)
          u = u * 16 + (unsigned)((p[i] <= '9' ? p[i] - '0' : (p[i] | 32) - 'a' + 10) & 15);
        p += 5;
        if (u < 0x80) out[o++] = (char)u;
        else if (u == 0x2013 || u == 0x2014) out[o++] = '-';
        else if (u == 0x2018 || u == 0x2019) out[o++] = '\'';
        else if (u == 0x201C || u == 0x201D) out[o++] = '"';
        else out[o++] = '?';
        break;
      }
      default: if (*p) out[o++] = *p++; break;
    }
  }
  out[o] = 0;
  return 1;
}

/* "wiiu-v1.2.3" or "1.2.3" -> 1002003; -1 if it isn't a release number */
static long vnum(const char *v)
{
  int a = 0, b = 0, c = 0;
  while (*v && (*v < '0' || *v > '9')) v++;
  if (sscanf(v, "%d.%d.%d", &a, &b, &c) < 2) return -1;
  return a * 1000000L + b * 1000L + c;
}

static char latestTag[32], latestUrl[512], latestBody[4096];

const char *wiiu_update_notes(void) { return latestBody; }
const char *wiiu_update_tag(void) { return latestTag; }

/* 1 newer version available, 0 up to date, -1 error (message in err) */
int wiiu_update_check(char *tag, size_t tn, char *err, size_t en)
{
  unsigned char *data = NULL;
  size_t len = 0;
  const char *p;
  int code;
  long have, want;

  latestTag[0] = latestUrl[0] = latestBody[0] = 0;
  tag[0] = err[0] = 0;
  code = wiiu_net_get(UPDATE_API, &data, &len, 256 * 1024);
  if (code != 200 || !data)
  {
    if (code == 404)
      snprintf(err, en, "No release has been published yet.");
    else if (code < 0)
      snprintf(err, en, "Could not reach GitHub (%s).", wiiu_net_error());
    else
      snprintf(err, en, "GitHub answered %d.", code);
    free(data);
    return -1;
  }

  json_str((const char *)data, "tag_name", latestTag, sizeof(latestTag));
  json_str((const char *)data, "body", latestBody, sizeof(latestBody));
  {
    /* GitHub adds "**Full Changelog**: <url>" at the end: not shown */
    char *fc = strstr(latestBody, "Full Changelog");
    size_t l;
    if (fc)
    {
      while (fc > latestBody && fc[-1] == '*') fc--;
      *fc = 0;
    }
    l = strlen(latestBody);
    while (l > 0 && (latestBody[l - 1] == '\n' || latestBody[l - 1] == ' ')) latestBody[--l] = 0;
  }

  /* the first asset whose download URL ends in .wuhb */
  p = (const char *)data;
  while ((p = strstr(p, "\"browser_download_url\"")) != NULL)
  {
    char url[512];
    if (json_str(p, "browser_download_url", url, sizeof(url)))
    {
      size_t l = strlen(url);
      if (l > 5 && !strcasecmp(url + l - 5, ".wuhb"))
      {
        snprintf(latestUrl, sizeof(latestUrl), "%s", url);
        break;
      }
    }
    p++;
  }
  free(data);

  snprintf(tag, tn, "%s", latestTag);
  if (!latestTag[0] || !latestUrl[0])
  {
    snprintf(err, en, "The latest release has no .wuhb file.");
    return -1;
  }
  have = vnum(wiiu_app_version());
  want = vnum(latestTag);
  if (want < 0)
  {
    snprintf(err, en, "Could not read the release version.");
    return -1;
  }
  return (have < 0 || want > have) ? 1 : 0;
}

/****************************************************************************
 * The download
 ****************************************************************************/

static volatile int dlState;    /* 0 idle, 1 running, 2 done, -1 failed, 3 cancelled */
static volatile int dlCancel;
static volatile double dlNow, dlTotal;
static char dlErr[160];

static long file_size(const char *p)
{
  struct stat st;
  return stat(p, &st) == 0 ? (long)st.st_size : -1;
}

static size_t file_write_cb(void *p, size_t sz, size_t n, void *ud)
{
  return fwrite(p, sz, n, (FILE *)ud);
}

static int progress_cb(void *ud, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un)
{
  (void)ud; (void)ut; (void)un;
  dlTotal = (double)total;
  dlNow = (double)now;
  return dlCancel ? 1 : 0;   /* nonzero stops the transfer */
}

static void fail(const char *msg)
{
  snprintf(dlErr, sizeof(dlErr), "%s", msg);
  dlState = -1;
}

static int download_thread(void *ud)
{
  FILE *f;
  CURL *c;
  CURLcode rc;
  long code = 0, got;
  char cerr[CURL_ERROR_SIZE] = "";
  char magic[4] = "";
  int wok, magicOk;
  (void)ud;

  dlErr[0] = 0;
  mkdir(DATA_DIR, 0777);
  remove(STAGED);
  f = fopen(STAGED, "wb");
  if (!f) { fail("Could not write to the SD card."); return 0; }
  c = curl_easy_init();
  if (!c) { fclose(f); remove(STAGED); fail("Could not start the download."); return 0; }

  curl_easy_setopt(c, CURLOPT_URL, latestUrl);
  set_ca(c);
  curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
  curl_easy_setopt(c, CURLOPT_USERAGENT, "GenesisPlusGX-WiiU-updater");
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, file_write_cb);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
  curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progress_cb);
  curl_easy_setopt(c, CURLOPT_MAXFILESIZE, 64L * 1024 * 1024);
  curl_easy_setopt(c, CURLOPT_ERRORBUFFER, cerr);
  curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);   /* give up after 60 s without data */
  curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
  rc = curl_easy_perform(c);
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
  curl_easy_cleanup(c);
  wok = fflush(f) == 0;
  fclose(f);
  got = file_size(STAGED);

  if (dlCancel)
  {
    remove(STAGED);
    dlState = 3;
    return 0;
  }
  if (rc != CURLE_OK || code != 200)
  {
    remove(STAGED);
    if (rc != CURLE_OK)
      snprintf(dlErr, sizeof(dlErr), "Download error %d: %s", (int)rc, cerr[0] ? cerr : curl_easy_strerror(rc));
    else
      snprintf(dlErr, sizeof(dlErr), "The server answered %ld.", code);
    dlState = -1;
    return 0;
  }

  /* a .wuhb starts with "WUHB": an error page served with 200 is not installed */
  f = fopen(STAGED, "rb");
  magicOk = f && fread(magic, 1, 4, f) == 4 && !memcmp(magic, "WUHB", 4);
  if (f) fclose(f);
  if (!wok || got < 1024 * 1024 || !magicOk)
  {
    remove(STAGED);
    snprintf(dlErr, sizeof(dlErr), "The downloaded file is incomplete (%ld bytes).", got);
    dlState = -1;
    return 0;
  }
  dlState = 2;
  return 0;
}

const char *wiiu_update_error(void) { return dlErr; }

void wiiu_update_cancel(void) { if (dlState == 1) dlCancel = 1; }

int wiiu_update_start(void)
{
  SDL_Thread *t;
  if (!latestUrl[0] || dlState == 1) return 0;
  if (!wiiu_net_init()) { fail("No network connection."); return 0; }
  dlCancel = 0;
  dlNow = dlTotal = 0;
  dlState = 1;
  /* curl with TLS needs a large stack */
  t = SDL_CreateThreadWithStackSize(download_thread, "update", 256 * 1024, NULL);
  if (!t) { fail("Could not start the download."); return 0; }
  SDL_DetachThread(t);
  return 1;
}

/* 1 running, 2 downloaded, -1 failed, 3 cancelled; *frac = 0..1 */
int wiiu_update_progress(float *frac)
{
  *frac = dlTotal > 0 ? (float)(dlNow / dlTotal) : 0;
  return dlState;
}

/****************************************************************************
 * A check in the background when the app starts
 ****************************************************************************/

static volatile int bgState;   /* 0 not started, 1 checking, 2 newer, 3 current or error */
static char bgTag[32];

static int bg_thread(void *ud)
{
  char tag[32], err[128];
  int r;
  (void)ud;
  r = wiiu_update_check(tag, sizeof(tag), err, sizeof(err));
  if (r == 1) snprintf(bgTag, sizeof(bgTag), "%s", tag);
  bgState = (r == 1) ? 2 : 3;
  return 0;
}

void wiiu_update_check_background(void)
{
  SDL_Thread *t;
  if (bgState) return;
  bgState = 1;
  t = SDL_CreateThreadWithStackSize(bg_thread, "updchk", 256 * 1024, NULL);
  if (!t) { bgState = 3; return; }
  SDL_DetachThread(t);
}

const char *wiiu_update_available(void)
{
  return (bgState == 2) ? bgTag : NULL;
}

/****************************************************************************
 * Installing, as the app closes
 ****************************************************************************/

static int installPending;
void wiiu_update_install_on_exit(void) { installPending = 1; }

typedef int (*rl_fn0)(void);
typedef int (*rl_path)(const char *);
typedef int (*rl_buf)(char *, uint32_t);
typedef int (*rl_ver)(uint32_t *);
static OSDynLoad_Module rlMod;

static void *rl_find(const char *name)
{
  void *f = NULL;
  if (!rlMod && OSDynLoad_Acquire("homebrew_rpx_loader", &rlMod) != OS_DYNLOAD_OK)
  {
    rlMod = NULL;
    return NULL;
  }
  if (OSDynLoad_FindExport(rlMod, OS_DYNLOAD_EXPORT_FUNC, name, &f) != OS_DYNLOAD_OK)
    return NULL;
  return f;
}

/* the running app's file, relative to the SD card ("wiiu/apps/...") */
static int running_path(char *out, size_t n)
{
  rl_ver ver = (rl_ver)rl_find("RL_GetVersion");
  rl_buf get = (rl_buf)rl_find("RL_GetPathOfRunningExecutable");
  uint32_t v = 0;
  size_t l;
  if (!ver || ver(&v) != 0 || v < 2 || !get) return 0;
  if (get(out, (uint32_t)n) != 0 || !out[0]) return 0;
  while (out[0] == '/') memmove(out, out + 1, strlen(out));
  l = strlen(out);
  return l > 5 && !strcasecmp(out + l - 5, ".wuhb");
}

/* the new file in the old one's place (the old one is put back on failure) */
static int replace_file(const char *tmp, const char *path)
{
  char old[600];
  if (rename(tmp, path) == 0) return 1;
  if (file_size(path) < 0) return 0;
  snprintf(old, sizeof(old), "%s.old", path);
  remove(old);
  if (rename(path, old) != 0) return 0;
  if (rename(tmp, path) == 0) { remove(old); return 1; }
  rename(old, path);
  return 0;
}

/* writes src over dst in place: works on a file that can't be replaced */
static int overwrite_file(const char *src, const char *dst)
{
  static char buf[64 * 1024];
  FILE *in, *out;
  size_t n;
  long total = 0;
  int ok = 1;

  in = fopen(src, "rb");
  if (!in) return 0;
  out = fopen(dst, "r+b");
  if (!out) { fclose(in); return 0; }
  while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
  {
    if (fwrite(buf, 1, n, out) != n) { ok = 0; break; }
    total += (long)n;
  }
  fclose(in);
  if (fflush(out) != 0) ok = 0;
  if (ok && ftruncate(fileno(out), total) != 0) ok = 0;
  fclose(out);
  return ok && file_size(dst) == total;
}

/* 1 = the new version is in place and is being started */
int wiiu_update_finish(void)
{
  char rel[256] = "", full[400];
  rl_fn0 unmount;
  rl_path launch;
  int ok;

  if (!installPending) return 0;
  installPending = 0;
  if (file_size(STAGED) < 1024 * 1024) return 0;
  if (!running_path(rel, sizeof(rel)))
    snprintf(rel, sizeof(rel), "%s", DEFAULT_APP);
  snprintf(full, sizeof(full), "%s/%s", SD_ROOT, rel);

  unmount = (rl_fn0)rl_find("RL_UnmountCurrentRunningBundle");
  if (unmount) unmount();     /* frees the file */
  ok = replace_file(STAGED, full);
  if (!ok) ok = overwrite_file(STAGED, full) && remove(STAGED) == 0;
  if (!ok) return 0;

  launch = (rl_path)rl_find("RL_LaunchHomebrew");
  return launch && launch(rel) == 0;
}

/* on start: leftovers of an update that was not installed */
void wiiu_update_cleanup(void)
{
  char rel[256] = "", p[400];
  if (!running_path(rel, sizeof(rel)))
    snprintf(rel, sizeof(rel), "%s", DEFAULT_APP);
  snprintf(p, sizeof(p), "%s/%s.old", SD_ROOT, rel);
  remove(p);
  remove(STAGED);
}
