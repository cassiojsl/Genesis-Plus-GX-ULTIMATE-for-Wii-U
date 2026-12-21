/****************************************************************************
 *  cheevos.c
 *
 *  RetroAchievements for the Wii U: the account (cheevos.h).
 ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cheevos.h"

int cheevos_urlencode(const char *src, char *dst, size_t size)
{
  static const char hex[] = "0123456789ABCDEF";
  size_t n = 0;

  if (!size)
    return -1;
  for (; *src; src++)
  {
    unsigned char c = (unsigned char)*src;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        (c == '-') || (c == '_') || (c == '.') || (c == '~'))
    {
      if (n + 1 >= size)
        return -1;
      dst[n++] = (char)c;
    }
    else
    {
      if (n + 3 >= size)
        return -1;
      dst[n++] = '%';
      dst[n++] = hex[c >> 4];
      dst[n++] = hex[c & 15];
    }
  }
  dst[n] = 0;
  return (int)n;
}

/* where the value of "key" starts (after the colon and the blanks), or NULL.
   Only the keys of the object itself are looked at: those of the objects
   and arrays inside it are skipped */
static const char *json_value(const char *json, const char *key)
{
  size_t klen = strlen(key);
  int depth = 0;
  const char *p = json;

  while (*p)
  {
    if (*p == '"')
    {
      const char *start = ++p;
      while (*p && (*p != '"'))
      {
        if ((*p == '\\') && p[1])
          p++;
        p++;
      }
      if (!*p)
        return NULL;
      p++; /* the closing quote */
      if ((depth == 1) && ((size_t)(p - 1 - start) == klen) && !memcmp(start, key, klen))
      {
        const char *q = p;
        while ((*q == ' ') || (*q == '\t') || (*q == '\r') || (*q == '\n'))
          q++;
        if (*q == ':')
        {
          q++;
          while ((*q == ' ') || (*q == '\t') || (*q == '\r') || (*q == '\n'))
            q++;
          return q;
        }
      }
      continue;
    }
    if ((*p == '{') || (*p == '['))
      depth++;
    else if ((*p == '}') || (*p == ']'))
      depth--;
    p++;
  }
  return NULL;
}

int cheevos_json_string(const char *json, const char *key, char *out, size_t size)
{
  const char *p = json_value(json, key);
  size_t n = 0;

  if (!size)
    return 0;
  out[0] = 0;
  if (!p || (*p != '"'))
    return 0;
  for (p++; *p && (*p != '"'); p++)
  {
    char c = *p;
    if (c == '\\')
    {
      p++;
      switch (*p)
      {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'r': c = '\r'; break;
        case 'b': c = '\b'; break;
        case 'f': c = '\f'; break;
        case 'u':
        {
          /* \uXXXX: ASCII as it is, anything else as '?' */
          unsigned v = 0;
          int i;
          for (i = 1; i <= 4; i++)
          {
            char h = p[i];
            if (!h)
              return 0;
            v = (v << 4) | (unsigned)((h <= '9') ? (h - '0') : ((h | 0x20) - 'a' + 10));
          }
          p += 4;
          c = (v < 0x80) ? (char)v : '?';
          break;
        }
        case 0:
          return 0;
        default:
          c = *p; /* \" \\ \/ */
          break;
      }
    }
    if (n + 1 < size)
      out[n++] = c;
  }
  out[n] = 0;
  return *p == '"';
}

int cheevos_json_true(const char *json, const char *key)
{
  const char *p = json_value(json, key);
  return p && !strncmp(p, "true", 4);
}

#ifdef HW_WUP

#include "shared.h"
#include "wiiu_bridge.h"

const char *cheevos_user_agent(void)
{
  return "GenesisPlusGXUltimate/" WIIU_VERSION " (WiiU)";
}

int cheevos_login(const char *user, const char *password, char *msg, size_t msg_size)
{
  char u[3 * CHEEVOS_USER_MAX], pw[3 * CHEEVOS_PASSWORD_MAX];
  char post[sizeof(u) + sizeof(pw) + 32];
  char token[CHEEVOS_TOKEN_MAX], name[CHEEVOS_USER_MAX];
  unsigned char *data = NULL;
  size_t len = 0;
  int code;

  msg[0] = 0;
  if (!user[0] || !password[0])
  {
    snprintf(msg, msg_size, "User name and password needed");
    return 0;
  }
  if ((cheevos_urlencode(user, u, sizeof(u)) < 0) || (cheevos_urlencode(password, pw, sizeof(pw)) < 0))
  {
    snprintf(msg, msg_size, "User name or password too long");
    return 0;
  }
  snprintf(post, sizeof(post), "r=login2&u=%s&p=%s", u, pw);

  code = wiiu_net_post(CHEEVOS_SERVER, post, cheevos_user_agent(), &data, &len, 64 * 1024);

  /* the password stays in memory no longer than needed */
  memset(pw, 0, sizeof(pw));
  memset(post, 0, sizeof(post));

  if (code < 0)
  {
    snprintf(msg, msg_size, "No connection: %s", wiiu_net_error());
    free(data);
    return 0;
  }

  if (data && cheevos_json_true((const char *)data, "Success") &&
      cheevos_json_string((const char *)data, "Token", token, sizeof(token)) && token[0])
  {
    /* the name as the server writes it (its upper and lower case) */
    if (!cheevos_json_string((const char *)data, "User", name, sizeof(name)) || !name[0])
      snprintf(name, sizeof(name), "%s", user);
    memset(config.cheevos_user, 0, sizeof(config.cheevos_user));
    memset(config.cheevos_token, 0, sizeof(config.cheevos_token));
    snprintf(config.cheevos_user, sizeof(config.cheevos_user), "%s", name);
    snprintf(config.cheevos_token, sizeof(config.cheevos_token), "%s", token);
    snprintf(msg, msg_size, "Logged in as %s", config.cheevos_user);
    free(data);
    return 1;
  }

  /* the server says why ("Invalid username/password." ...) */
  if (!data || !cheevos_json_string((const char *)data, "Error", msg, msg_size) || !msg[0])
    snprintf(msg, msg_size, "Login failed (HTTP %d)", code);
  free(data);
  return 0;
}

void cheevos_logout(void)
{
  memset(config.cheevos_user, 0, sizeof(config.cheevos_user));
  memset(config.cheevos_token, 0, sizeof(config.cheevos_token));
}

/****************************************************************************
 * The achievements while playing (rc_client of rcheevos)
 *
 * rcheevos is built with RC_NO_THREADS: only the main thread calls it. Its
 * HTTP requests run on threads of their own (wiiu_net_post); the main
 * thread hands their answers to rcheevos (cheevos_frame, cheevos_idle).
 ****************************************************************************/

#include "rc_client.h"
#include "rc_consoles.h"
#include "gui.h"
#include "font.h"
#include "rhash/md5.h"

/* PicoDrive (picodrive/platform/libretro/libretro.c): the 68k RAM and the 32X
   SDRAM of a 32X game */
extern void *gx_32x_ram(int which, unsigned int *size);

static rc_client_t *client;
static void *main_thread;
static int console;          /* RC_CONSOLE_* of the game, 0 none */
static char game_path[MAXPATHLEN];
static int logging_in;       /* a token login is on its way */

/* ---------------------------------------------------------------------------
 * HTTP requests
 * ------------------------------------------------------------------------- */

#define REQ_MAX     16    /* waiting or running */
#define REQ_RUNNING 3     /* at the same time */

enum { CV_REQ_FREE = 0, CV_REQ_WAITING, CV_REQ_RUNNING, CV_REQ_DONE };

typedef struct
{
  volatile int state;
  void *thread;
  char *url;
  char *post;            /* NULL: GET */
  int note;              /* the badge of this notification (-1: a request of rcheevos) */
  unsigned note_serial;  /* the notification it was asked for */
  rc_client_server_callback_t callback;
  void *callback_data;
  int code;              /* HTTP status, -1 no connection */
  unsigned char *data;
  size_t len;
} req_t;

static req_t reqs[REQ_MAX];
static char user_agent[128];

static void *req_thread(void *arg)
{
  req_t *r = (req_t *)arg;
  r->code = wiiu_net_post(r->url, r->post, user_agent, &r->data, &r->len, 4 * 1024 * 1024);
  /* the answer is written before it is said to be done */
  __sync_synchronize();
  r->state = CV_REQ_DONE;
  return NULL;
}

static int req_count(int state)
{
  int i, n = 0;
  for (i = 0; i < REQ_MAX; i++)
    if (reqs[i].state == state)
      n++;
  return n;
}

static void req_free(req_t *r)
{
  free(r->url);
  free(r->post);
  free(r->data);
  memset(r, 0, sizeof(*r));
}

/* starts the waiting requests that can run now */
static void req_start_waiting(void)
{
  int i;
  for (i = 0; i < REQ_MAX; i++)
  {
    req_t *r = &reqs[i];
    if (r->state != CV_REQ_WAITING)
      continue;
    if (req_count(CV_REQ_RUNNING) >= REQ_RUNNING)
      return;
    r->state = CV_REQ_RUNNING;
    if (wiiu_thread_create(&r->thread, req_thread, r) < 0)
    {
      /* no thread: answered as a failed connection (rcheevos tries again) */
      r->thread = NULL;
      r->code = -1;
      r->state = CV_REQ_DONE;
    }
  }
}

static int req_add(const char *url, const char *post, int note, unsigned note_serial,
                   rc_client_server_callback_t callback, void *callback_data)
{
  int i;

  /* the network is set up by the main thread, before the first request */
  if (!wiiu_net_init())
  {
    if (callback)
    {
      rc_api_server_response_t response;
      memset(&response, 0, sizeof(response));
      response.body = "";
      response.http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
      callback(&response, callback_data);
    }
    return 0;
  }

  for (i = 0; i < REQ_MAX; i++)
  {
    req_t *r = &reqs[i];
    if (r->state != CV_REQ_FREE)
      continue;
    r->url = strdup(url);
    r->post = post ? strdup(post) : NULL;
    if (!r->url || (post && !r->post))
    {
      req_free(r);
      break;
    }
    r->note = note;
    r->note_serial = note_serial;
    r->callback = callback;
    r->callback_data = callback_data;
    r->state = CV_REQ_WAITING;
    req_start_waiting();
    return 1;
  }

  /* too many: rcheevos tries again later */
  if (callback)
  {
    rc_api_server_response_t response;
    memset(&response, 0, sizeof(response));
    response.body = "";
    response.http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
    callback(&response, callback_data);
  }
  return 0;
}

static void note_badge(int note, unsigned serial, const unsigned char *data, size_t len);

/* the badges of the list of achievements: note LIST_NOTE + its row */
#define LIST_NOTE 1000
static void list_badge(int row, unsigned serial, const unsigned char *data, size_t len);

/* the answers that came: to rcheevos (or to the notifications) */
static void req_poll(void)
{
  int i;
  for (i = 0; i < REQ_MAX; i++)
  {
    req_t *r = &reqs[i];
    if (r->state != CV_REQ_DONE)
      continue;
    __sync_synchronize();
    if (r->thread)
      wiiu_thread_join(r->thread, NULL);
    r->thread = NULL;

    if (r->callback)
    {
      rc_api_server_response_t response;
      rc_client_server_callback_t callback = r->callback;
      void *callback_data = r->callback_data;
      memset(&response, 0, sizeof(response));
      response.body = r->data ? (const char *)r->data : "";
      response.body_length = r->data ? r->len : 0;
      response.http_status_code = (r->code < 0) ? RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR : r->code;
      /* the slot is free again before rcheevos asks for more */
      r->callback = NULL;
      r->state = CV_REQ_RUNNING; /* kept while the callback reads the answer */
      callback(&response, callback_data);
    }
    else if ((r->note >= LIST_NOTE) && (r->code == 200) && r->data)
    {
      list_badge(r->note - LIST_NOTE, r->note_serial, r->data, r->len);
    }
    else if ((r->note >= 0) && (r->code == 200) && r->data)
    {
      note_badge(r->note, r->note_serial, r->data, r->len);
    }
    req_free(r);
  }
  req_start_waiting();
}

static void RC_CCONV server_call(const rc_api_request_t *request, rc_client_server_callback_t callback,
                                 void *callback_data, rc_client_t *c)
{
  (void)c;
  req_add(request->url, request->post_data, -1, 0, callback, callback_data);
}

/* ---------------------------------------------------------------------------
 * Notifications over the game
 * ------------------------------------------------------------------------- */

#define NOTE_MAX  8
#define NOTE_TIME 4000000   /* microseconds on screen */

typedef struct
{
  int used;
  unsigned serial;
  char title[64];
  char text[96];
  gx_texture *badge;
  int badge_wanted;     /* a badge is on its way: the note waits for it, at most NOTE_WAIT */
  uint64_t queued;      /* when it was added */
  uint64_t shown;       /* when it came on screen, 0 not yet */
} note_t;

#define NOTE_WAIT 1500000   /* longest wait for the badge */

static note_t notes[NOTE_MAX];   /* notes[0] is on screen */
static unsigned note_serial;

static void note_clear(note_t *n)
{
  if (n->badge)
    gxTextureClose(&n->badge);
  memset(n, 0, sizeof(*n));
}

static void note_pop(void)
{
  note_clear(&notes[0]);
  memmove(&notes[0], &notes[1], sizeof(notes[0]) * (NOTE_MAX - 1));
  memset(&notes[NOTE_MAX - 1], 0, sizeof(notes[0]));
}

/* adds a notification (badge_url NULL: none) */
static void notify(const char *title, const char *text, const char *badge_url)
{
  int i;

  if (!config.cheevos_notify)
    return;
  for (i = 0; i < NOTE_MAX; i++)
    if (!notes[i].used)
      break;
  if (i == NOTE_MAX)
  {
    /* full: the oldest one waiting gives its place */
    note_clear(&notes[1]);
    memmove(&notes[1], &notes[2], sizeof(notes[0]) * (NOTE_MAX - 2));
    memset(&notes[NOTE_MAX - 1], 0, sizeof(notes[0]));
    i = NOTE_MAX - 1;
  }

  notes[i].used = 1;
  notes[i].serial = ++note_serial;
  snprintf(notes[i].title, sizeof(notes[i].title), "%s", title ? title : "");
  snprintf(notes[i].text, sizeof(notes[i].text), "%s", text ? text : "");
  notes[i].queued = wiiu_time_us();
  if (badge_url && badge_url[0])
    notes[i].badge_wanted = req_add(badge_url, NULL, i, notes[i].serial, NULL, NULL);
}

/* a badge was downloaded: to the notification that asked for it, if it is
   still there (the notes move up the list as they are shown) */
static void note_badge(int note, unsigned serial, const unsigned char *data, size_t len)
{
  int i;
  (void)note;
  (void)len;
  for (i = 0; i < NOTE_MAX; i++)
  {
    if (notes[i].used && (notes[i].serial == serial))
    {
      if (!notes[i].badge)
        notes[i].badge = gxTextureOpenPNG(data, NULL);
      notes[i].badge_wanted = 0;
      return;
    }
  }
}

void cheevos_draw(void)
{
  note_t *n = &notes[0];
  uint64_t now;
  const int bw = 42, bh = 56;  /* the badge (square on the TV: the game view is stretched 4:3 to 16:9) */
  int x = 12, y = 480 - 12 - 72, w = 400, h = 72, tx;

  if (!n->used || !config.cheevos_notify)
    return;

  now = wiiu_time_us();
  if (!n->shown)
  {
    /* the badge on its way: a little wait for it */
    if (n->badge_wanted && !n->badge && ((now - n->queued) < NOTE_WAIT))
      return;
    n->shown = now;
  }
  if ((now - n->shown) >= NOTE_TIME)
  {
    note_pop();
    return;
  }

  gxDrawRectangle(x, y, w, h, 210, (GXColor){0x10, 0x10, 0x18, 0xff});
  gxDrawRectangle(x, y, 3, h, 255, (GXColor){0xff, 0xc0, 0x20, 0xff});
  tx = x + 12;
  if (n->badge)
  {
    gxDrawTexture(n->badge, x + 10, y + (h - bh) / 2, bw, bh, 255);
    tx = x + 10 + bw + 10;
  }
  FONT_write(n->title, 18, tx, y + 28, x + w - 8 - tx, (GXColor){0xff, 0xd0, 0x40, 0xff});
  FONT_write(n->text, 16, tx, y + 56, x + w - 8 - tx, (GXColor){0xff, 0xff, 0xff, 0xff});
}

/* ---------------------------------------------------------------------------
 * Memory of the game, as RetroAchievements numbers it (rc_consoles.h): the
 * 16-bit RAM as a little-endian computer keeps it (the bytes of each word
 * swapped: RetroArch on a PC), the 8-bit RAM as it is
 * ------------------------------------------------------------------------- */

/* the achievements the server adds as warnings ("Unknown Emulator": the
   emulator is not one RetroAchievements knows), with ids from this one
   (RC_CLIENT_ACHIEVEMENT_WARNING_ID of rc_client.c): not shown */
#define CHEEVOS_WARNING_ID 101000001u

static int peek(uint32_t a)
{
  switch (console)
  {
    case RC_CONSOLE_MEGA_DRIVE:
      if (a < 0x10000)
        return work_ram[a ^ 1];
      if (a < 0x20000)
        return sram.on ? sram.sram[a - 0x10000] : 0;
      return -1;

    case RC_CONSOLE_SEGA_CD:
      if (a < 0x10000)
        return work_ram[a ^ 1];
      if (a < 0x90000)
        return scd.prg_ram[(a - 0x10000) ^ 1];
      if (a < 0xB0000)
        return 0; /* Word RAM: not read (as Genesis Plus GX in RetroArch) */
      return -1;

    case RC_CONSOLE_SEGA_32X:
    {
      unsigned int size = 0;
      uint8 *m;
      if (a < 0x10000)
      {
        m = (uint8 *)gx_32x_ram(0, &size);
        return (m && (a < size)) ? m[a ^ 1] : 0;
      }
      if (a < 0x50000)
      {
        m = (uint8 *)gx_32x_ram(1, &size);
        return (m && ((a - 0x10000) < size)) ? m[(a - 0x10000) ^ 1] : 0;
      }
      if (a < 0x60000)
        return 0; /* backup RAM of the cartridge: not read */
      return -1;
    }

    case RC_CONSOLE_MASTER_SYSTEM:
    case RC_CONSOLE_GAME_GEAR:
      if (a < 0x2000)
        return work_ram[a];
      if (a < 0xA000)
      {
        /* the RAM of the cartridge: on board (after the 8 KB of the console)
           or the backup RAM */
        int onboard = sms_cart_ram_size();
        if (onboard > 0)
          return ((int)(a - 0x2000) < onboard) ? work_ram[a] : 0;
        return sram.on ? sram.sram[a - 0x2000] : 0;
      }
      return -1;

    case RC_CONSOLE_SG1000:
      if (a < 0x2000)
        return work_ram[a];
      if (a < 0x6000)
        return 0;
      return -1;
  }
  return -1;
}

static uint32_t RC_CCONV read_memory(uint32_t address, uint8_t *buffer, uint32_t num_bytes, rc_client_t *c)
{
  uint32_t i;
  (void)c;
  for (i = 0; i < num_bytes; i++)
  {
    int v = peek(address + i);
    if (v < 0)
      break;
    buffer[i] = (uint8_t)v;
  }
  return i;
}

/* ---------------------------------------------------------------------------
 * Events of rcheevos
 * ------------------------------------------------------------------------- */

static void RC_CCONV event_handler(const rc_client_event_t *event, rc_client_t *c)
{
  char text[96];
  (void)c;

  switch (event->type)
  {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
    {
      const rc_client_achievement_t *a = event->achievement;
      if (a->id >= CHEEVOS_WARNING_ID)
        break;
      snprintf(text, sizeof(text), "%s (%u)", a->description ? a->description : "", (unsigned)a->points);
      notify(a->title, text, a->badge_url);
      break;
    }

    case RC_CLIENT_EVENT_GAME_COMPLETED:
    {
      const rc_client_game_t *g = rc_client_get_game_info(client);
      notify("Game mastered!", g ? g->title : "", g ? g->badge_url : NULL);
      break;
    }

    case RC_CLIENT_EVENT_SUBSET_COMPLETED:
      notify("Subset completed!", event->subset ? event->subset->title : "", NULL);
      break;

    case RC_CLIENT_EVENT_SERVER_ERROR:
      snprintf(text, sizeof(text), "%s", (event->server_error && event->server_error->error_message) ?
               event->server_error->error_message : "Server error");
      notify("RetroAchievements", text, NULL);
      break;

    case RC_CLIENT_EVENT_DISCONNECTED:
      notify("RetroAchievements", "No connection: unlocks kept to send later", NULL);
      break;

    case RC_CLIENT_EVENT_RECONNECTED:
      notify("RetroAchievements", "Connected: the unlocks were sent", NULL);
      break;

    default:
      /* leaderboards and indicators: hardcore only, not used */
      break;
  }
}

/* ---------------------------------------------------------------------------
 * Login and game
 * ------------------------------------------------------------------------- */

static void RC_CCONV login_done(int result, const char *error_message, rc_client_t *c, void *userdata)
{
  (void)c;
  (void)userdata;
  logging_in = 0;
  if (result == RC_OK)
    return;
  notify("RetroAchievements login failed", error_message ? error_message : "", NULL);
  if (result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN || result == RC_ACCESS_DENIED)
  {
    /* the token is no longer valid: log in again from the menu */
    cheevos_logout();
    config.cheevos_enable = 0;
  }
}

static void RC_CCONV game_loaded(int result, const char *error_message, rc_client_t *c, void *userdata)
{
  char text[96];
  const rc_client_game_t *g;
  (void)userdata;

  if (result == RC_NO_GAME_LOADED)
  {
    notify("RetroAchievements", "This game has no achievements", NULL);
    return;
  }
  if (result != RC_OK)
  {
    notify("RetroAchievements", error_message ? error_message : "The game could not be loaded", NULL);
    return;
  }

  g = rc_client_get_game_info(c);
  if (!rc_client_has_achievements(c))
  {
    notify(g ? g->title : "RetroAchievements", "No achievements for this game yet", g ? g->badge_url : NULL);
    return;
  }
  {
    rc_client_user_game_summary_t summary;
    rc_client_get_user_game_summary(c, &summary);
    snprintf(text, sizeof(text), "%u of %u achievements unlocked",
             (unsigned)summary.num_unlocked_achievements, (unsigned)summary.num_core_achievements);
  }
  notify(g ? g->title : "RetroAchievements", text, g ? g->badge_url : NULL);
}

static int active(void)
{
  return client && config.cheevos_enable && CHEEVOS_LOGGED_IN();
}

static void login(void)
{
  if (!active() || logging_in)
    return;
  {
    const rc_client_user_t *u = rc_client_get_user_info(client);
    if (u && !strcmp(u->username, config.cheevos_user))
      return; /* logged in already */
  }
  logging_in = 1;
  rc_client_begin_login_with_token(client, config.cheevos_user, config.cheevos_token, login_done, NULL);
}

void cheevos_init(void)
{
  char clause[64];

  main_thread = wiiu_thread_self();
  client = rc_client_create(read_memory, server_call);
  if (!client)
    return;
  rc_client_set_event_handler(client, event_handler);
#ifdef CHEEVOS_TEST_HOST
  /* test build: the test server (cheevos.h) */
  rc_client_set_host(client, CHEEVOS_TEST_HOST);
  rc_api_set_image_host(CHEEVOS_TEST_HOST);
#endif
  rc_client_set_hardcore_enabled(client, 0); /* softcore only for now */
  rc_client_set_unofficial_enabled(client, config.cheevos_unofficial);

  clause[0] = 0;
  rc_client_get_user_agent_clause(client, clause, sizeof(clause));
  snprintf(user_agent, sizeof(user_agent), "%s %s", cheevos_user_agent(), clause);

  login();
}

void cheevos_shutdown(void)
{
  int i;
  if (!client)
    return;
  rc_client_unload_game(client);
  /* the requests still on their way end before the app */
  for (i = 0; i < REQ_MAX; i++)
  {
    if (reqs[i].thread)
      wiiu_thread_join(reqs[i].thread, NULL);
    reqs[i].thread = NULL;
    req_free(&reqs[i]);
  }
  rc_client_destroy(client);
  client = NULL;
  for (i = 0; i < NOTE_MAX; i++)
    note_clear(&notes[i]);
}

void cheevos_settings_changed(void)
{
  if (!client)
    return;
  rc_client_set_unofficial_enabled(client, config.cheevos_unofficial);
  if (!config.cheevos_enable || !CHEEVOS_LOGGED_IN())
  {
    rc_client_unload_game(client);
    console = 0;
    {
      const rc_client_user_t *u = rc_client_get_user_info(client);
      if (u && (!CHEEVOS_LOGGED_IN() || strcmp(u->username, config.cheevos_user)))
        rc_client_logout(client);
    }
    return;
  }
  login();
}

void cheevos_set_game_path(const char *path)
{
  snprintf(game_path, sizeof(game_path), "%s", path ? path : "");
}

#if defined(USE_LIBCHDR)
/* Sega CD in a CHD file: MD5 of the first 512 bytes of sector 0 of track 1
   (the 2048-byte data of the sector, after the 16-byte header of a raw one) */
static int chd_hash(char hash[33])
{
  static const char hex[] = "0123456789abcdef";
  md5_state_t md5;
  md5_byte_t digest[16];
  unsigned int offset = cdd.toc.tracks[0].offset;
  int hunkbytes = cdd.chd.hunkbytes;
  uint8 *hunk;
  unsigned int pos;
  int i;

  if (hunkbytes <= 0)
    return 0;
  pos = (offset % hunkbytes) + ((cdd.sectorSize == 2048) ? 0 : 16);
  if (pos + 512 > (unsigned int)hunkbytes)
    return 0;
  hunk = (uint8 *)malloc(hunkbytes);
  if (!hunk)
    return 0;
  if (chd_read(cdd.chd.file, offset / hunkbytes, hunk) != CHDERR_NONE ||
      memcmp(hunk + pos, "SEGADISCSYSTEM  ", 16))
  {
    free(hunk);
    return 0;
  }
  md5_init(&md5);
  md5_append(&md5, hunk + pos, 512);
  md5_finish(&md5, digest);
  free(hunk);
  for (i = 0; i < 16; i++)
  {
    hash[i * 2] = hex[digest[i] >> 4];
    hash[i * 2 + 1] = hex[digest[i] & 15];
  }
  hash[32] = 0;
  return 1;
}
#endif

void cheevos_game_start(void)
{
  const uint8_t *data = NULL;
  size_t size = 0;

  if (!client)
    return;
  rc_client_unload_game(client);
  console = 0;
  if (!active())
    return;
  login();

  if (pico32x_active)
  {
    /* the file (PicoDrive has its own copy of the ROM) */
    console = RC_CONSOLE_SEGA_32X;
  }
  else if (system_hw == SYSTEM_MCD)
  {
    /* the disc: its first track, read by rcheevos (cue, iso, bin) */
    console = RC_CONSOLE_SEGA_CD;
#if defined(USE_LIBCHDR)
    if (cdd.chd.file)
    {
      /* CHD: rcheevos cannot read it, the hash is made here from the disc
         as the emulator opened it (as rcheevos does for Sega CD: the first
         512 bytes of sector 0 of the first track, volume and ROM headers) */
      char hash[33];
      if (!chd_hash(hash))
      {
        notify("RetroAchievements", "Could not read the CHD disc", NULL);
        console = 0;
        return;
      }
      rc_client_begin_load_game(client, hash, game_loaded, NULL);
      return;
    }
#endif
  }
  else
  {
    /* a cartridge: the ROM as loaded (without a copier header) */
    if ((system_hw & SYSTEM_PBC) == SYSTEM_MD)
      console = RC_CONSOLE_MEGA_DRIVE;
    else if ((system_hw == SYSTEM_GG) || (system_hw == SYSTEM_GGMS))
      console = RC_CONSOLE_GAME_GEAR;
    else if (system_hw <= SYSTEM_SGII_RAM_EXT)
      console = RC_CONSOLE_SG1000;
    else
      console = RC_CONSOLE_MASTER_SYSTEM;
    data = cart.rom;
    size = cart.romsize;
  }

  rc_client_begin_identify_and_load_game(client, console, game_path, data, size, game_loaded, NULL);
}

void cheevos_reset(void)
{
  if (client && rc_client_is_game_loaded(client))
    rc_client_reset(client);
}

int cheevos_list_requested;

/* L3 pressed (GamePad, Pro Controller): the list */
static void l3_check(void)
{
  static int was;
  int now = wiiu_l3_held();
  if (now && !was && cheevos_has_list())
  {
    cheevos_list_requested = 1;
    ConfigRequested = 1;
  }
  was = now;
}

void cheevos_frame(void)
{
  if (!client)
    return;
  l3_check();
  req_poll();
  if (console && rc_client_is_processing_required(client))
    rc_client_do_frame(client);
  else
    rc_client_idle(client);
}

void cheevos_idle(void)
{
  static uint64_t last;
  uint64_t now;

  /* the message box redraws the menu from its own thread */
  if (!client || (wiiu_thread_self() != main_thread))
    return;
  req_poll();
  now = wiiu_time_us();
  if ((now - last) >= 1000000)
  {
    last = now;
    rc_client_idle(client);
  }
}

/* ---------------------------------------------------------------------------
 * The achievements of the game: a list with their badges (L3 while playing,
 * or "View Achievements" in the RetroAchievements page)
 * ------------------------------------------------------------------------- */

#define LIST_ROWS  4      /* rows on screen */
#define LIST_Y     112
#define LIST_H     78

typedef struct
{
  const rc_client_achievement_t *a;
  gx_texture *badge;
  int asked;
} list_row_t;

static list_row_t *rows;
static int row_count;
static unsigned list_serial;

int cheevos_has_list(void)
{
  return client && console && rc_client_is_game_loaded(client) && rc_client_has_achievements(client);
}

static void list_badge(int row, unsigned serial, const unsigned char *data, size_t len)
{
  (void)len;
  if (!rows || (serial != list_serial) || (row < 0) || (row >= row_count) || rows[row].badge)
    return;
  rows[row].badge = gxTextureOpenPNG(data, NULL);
}

static void list_draw(int top, int sel, const char *head1, const char *head2)
{
  static gx_texture *bg, *banner;
  const GXColor yellow = {0xff, 0xd0, 0x40, 0xff}, white = {0xff, 0xff, 0xff, 0xff};
  const GXColor grey = {0xa0, 0xa0, 0xa8, 0xff}, dark = {0x10, 0x10, 0x18, 0xff};
  const int bw = 60, bh = 60;  /* the badge: the menu is drawn with the same scale across and down, so square */
  int i;

  if (!bg)
    bg = gxTextureOpenPNG(Bg_layer_png, 0);
  if (!banner)
    banner = gxTextureOpenPNG(Banner_top_png, 0);
  gxClearScreen((GXColor){0x20, 0x20, 0x28, 0xff});
  if (bg)
    gxDrawTextureRepeat(bg, 0, 0, 640, 480, 255);
  if (banner)
    gxDrawTexture(banner, 0, 0, 640, 108, 255);
  FONT_write((char *)head1, 26, 10, 52, 620, white);
  FONT_write((char *)head2, 19, 12, 88, 616, yellow);

  for (i = 0; i < LIST_ROWS; i++)
  {
    int n = top + i;
    int y = LIST_Y + i * LIST_H;
    list_row_t *r;
    int tx = 26 + bw + 12;
    int unlocked;
    char pts[16];
    if (n >= row_count)
      break;
    r = &rows[n];
    unlocked = r->a->unlocked != RC_CLIENT_ACHIEVEMENT_UNLOCKED_NONE;

    /* the badge: unlocked in colour, locked in grey (both from the server) */
    if (!r->asked)
    {
      const char *url = unlocked ? r->a->badge_url : r->a->badge_locked_url;
      r->asked = 1;
      if (url && url[0])
        req_add(url, NULL, LIST_NOTE + n, list_serial, NULL, NULL);
    }

    gxDrawRectangle(16, y, 608, LIST_H - 6, (n == sel) ? 235 : 170, dark);
    if (n == sel)
      gxDrawRectangle(16, y, 4, LIST_H - 6, 255, yellow);
    if (r->badge)
      gxDrawTexture(r->badge, 26, y + (LIST_H - 6 - bh) / 2, bw, bh, unlocked ? 255 : 160);
    else
      gxDrawRectangle(26, y + (LIST_H - 6 - bh) / 2, bw, bh, 120, (GXColor){0x50, 0x50, 0x58, 0xff});

    snprintf(pts, sizeof(pts), "%u pts", (unsigned)r->a->points);
    FONT_alignRight(pts, 18, 612, y + 28, unlocked ? yellow : grey);
    FONT_write((char *)r->a->title, 22, tx, y + 28, 530 - tx, unlocked ? yellow : white);
    {
      /* the description stops before the progress bar, when there is one */
      int dx = (!unlocked && r->a->measured_progress[0]) ? 504 : 612;
      FONT_write((char *)r->a->description, 18, tx, y + 58, dx - tx - 4, grey);
    }

    /* progress (as "35/100") with a bar, for the locked ones that count */
    if (!unlocked && r->a->measured_progress[0])
    {
      int bx = 512, bwid = 100, by = y + 44;
      int fill = (int)(bwid * r->a->measured_percent / 100.0f);
      if (fill < 0) fill = 0;
      if (fill > bwid) fill = bwid;
      gxDrawRectangle(bx, by, bwid, 6, 200, (GXColor){0x40, 0x40, 0x48, 0xff});
      gxDrawRectangle(bx, by, fill, 6, 255, yellow);
      FONT_alignRight((char *)r->a->measured_progress, 15, 612, by + 22, grey);
    }
  }

  if (top > 0)
    FONT_writeCenter("^", 18, 300, 340, LIST_Y - 4, white);
  if (top + LIST_ROWS < row_count)
    FONT_writeCenter("v", 18, 300, 340, LIST_Y + LIST_ROWS * LIST_H + 8, white);
  FONT_write("B / L3: Back", 16, 16, 472, 300, grey);
  gxSetScreen();
}

void cheevos_list_screen(void)
{
  rc_client_achievement_list_t *list;
  rc_client_user_game_summary_t sum;
  const rc_client_game_t *g;
  char head1[96], head2[96];
  int i, j, sel = 0, top = 0, l3_was = 1;

  cheevos_list_requested = 0;
  if (!cheevos_has_list())
    return;

  list = rc_client_create_achievement_list(client,
           config.cheevos_unofficial ? RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE_AND_UNOFFICIAL
                                     : RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE,
           RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_PROGRESS);
  if (!list)
    return;

  /* the buckets in order (recently unlocked, almost there, locked, ...) in one list */
  row_count = 0;
  for (i = 0; i < (int)list->num_buckets; i++)
    row_count += list->buckets[i].num_achievements;   /* at most: the warnings are left out below */
  rows = (list_row_t *)calloc(row_count ? row_count : 1, sizeof(list_row_t));
  if (!rows)
  {
    rc_client_destroy_achievement_list(list);
    return;
  }
  row_count = 0;
  for (i = 0; i < (int)list->num_buckets; i++)
    for (j = 0; j < (int)list->buckets[i].num_achievements; j++)
      if (list->buckets[i].achievements[j]->id < CHEEVOS_WARNING_ID)
        rows[row_count++].a = list->buckets[i].achievements[j];
  list_serial++;

  g = rc_client_get_game_info(client);
  rc_client_get_user_game_summary(client, &sum);
  snprintf(head1, sizeof(head1), "%.80s", (g && g->title) ? g->title : "Achievements");
  snprintf(head2, sizeof(head2), "%u of %u achievements  -  %u of %u points (softcore)",
           (unsigned)sum.num_unlocked_achievements, (unsigned)sum.num_core_achievements,
           (unsigned)sum.points_unlocked, (unsigned)sum.points_core);

  while (1)
  {
    u16 p;
    int l3;

    list_draw(top, sel, head1, head2);
    p = m_input.keys;

    /* L3 again (once released since the screen opened) closes it */
    l3 = wiiu_l3_held();
    if (l3 && !l3_was)
    {
      while (wiiu_l3_held())
        gxSetScreen();
      break;
    }
    l3_was = l3;

    /* B or HOME (PAD_TRIGGER_Z in the menus) closes it */
    if (p & (PAD_BUTTON_B | PAD_TRIGGER_Z))
      break;
    if (p & PAD_BUTTON_UP)
      sel = (sel > 0) ? sel - 1 : row_count - 1;
    else if (p & PAD_BUTTON_DOWN)
      sel = (sel < row_count - 1) ? sel + 1 : 0;
    else if (p & PAD_BUTTON_LEFT)
      sel = (sel > LIST_ROWS) ? sel - LIST_ROWS : 0;
    else if (p & PAD_BUTTON_RIGHT)
      sel = (sel + LIST_ROWS < row_count) ? sel + LIST_ROWS : row_count - 1;
    if (sel < 0)
      sel = 0;
    if (sel < top)
      top = sel;
    if (sel >= top + LIST_ROWS)
      top = sel - LIST_ROWS + 1;
  }

  /* the badges asked and not yet come are dropped by the serial */
  list_serial++;
  for (i = 0; i < row_count; i++)
    if (rows[i].badge)
      gxTextureClose(&rows[i].badge);
  free(rows);
  rows = NULL;
  row_count = 0;
  rc_client_destroy_achievement_list(list);
}

#endif /* HW_WUP */
